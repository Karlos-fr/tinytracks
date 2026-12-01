/**
 * @file scene_probe.cpp
 * @brief Affiche un plateau, un rail et un cube-locomotive avec Raylib.
 */

#include <raylib.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string_view>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

namespace {

/**
 * @brief Caméra orthographique fixe de la scène de recette.
 */
constexpr Camera3D kSceneCamera{{3.0F, 3.0F, 4.0F}, {0.0F, 0.65F, 0.0F}, {0.0F, 1.0F, 0.0F},
                                4.5F, CAMERA_ORTHOGRAPHIC};

/**
 * @brief Dessine la scène commune avec X/Z au sol et Y vers le haut.
 * @param camera Caméra utilisée pour la projection orthographique.
 * @param locomotiveColor Couleur courante du cube-locomotive.
 * @return Aucun (void).
 */
void drawScene(const Camera3D& camera, Color locomotiveColor) {
    ClearBackground(RAYWHITE);
    BeginMode3D(camera);
    DrawCube({0.0F, -0.15F, 0.0F}, 5.0F, 0.3F, 3.0F, BEIGE);
    for (const float side : std::array{-0.33F, 0.33F}) {
        DrawCube({0.0F, 0.15F, side}, 4.0F, 0.12F, 0.10F, DARKGRAY);
    }
    DrawCube({0.0F, 0.65F, 0.0F}, 0.85F, 0.85F, 0.85F, locomotiveColor);
    EndMode3D();
}

/**
 * @brief Vérifie la couleur du cube au centre du framebuffer de la fenêtre.
 * @param none Aucun paramètre.
 * @return Vrai si le pixel central affiche le cube.
 */
bool verifyFrame() {
    const Image image = LoadImageFromScreen();
    if (!IsImageValid(image)) {
        std::puts("Lecture du framebuffer impossible.");
        return false;
    }
    const Color pixel = GetImageColor(image, image.width / 2, image.height / 2);
    UnloadImage(image);
    std::printf("Centre du framebuffer : RGB %u %u %u.\n",
                static_cast<unsigned>(pixel.r), static_cast<unsigned>(pixel.g),
                static_cast<unsigned>(pixel.b));
    return pixel.r < 15 && pixel.g > 100 && pixel.g < 140 && pixel.b > 220;
}

/**
 * @brief Gère la fenêtre, le son et les interactions de la scène commune.
 */
class Scene {
public:
    /**
     * @brief Ouvre la fenêtre ou initialise le canevas fourni par l'hôte.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    Scene() {
        InitWindow(640, 480, "TinyTracks");
    }

    /**
     * @brief Libère les ressources audio puis la fenêtre de la scène.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~Scene() {
        if (IsSoundValid(sound_)) {
            UnloadSound(sound_);
        }
        if (IsAudioDeviceReady()) {
            CloseAudioDevice();
        }
        if (IsWindowReady()) {
            CloseWindow();
        }
    }

    /**
     * @brief Interdit le partage de la fenêtre et du son.
     * @param other Scène dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    Scene(const Scene& other) = delete;

    /**
     * @brief Interdit le transfert des ressources par affectation de copie.
     * @param other Scène dont l'affectation est interdite.
     * @return Référence à la scène, si l'opération était disponible.
     */
    Scene& operator=(const Scene& other) = delete;

    /**
     * @brief Traite une pression et affiche une image de la scène.
     * @param verification Demande la mesure du pixel de référence à la place des entrées.
     * @return Vrai si l'image a été affichée et, si demandé, vérifiée.
     */
    bool frame(bool verification) {
#ifndef __EMSCRIPTEN__
        if (!verification) {
            updateInput();
        }
#endif
        BeginDrawing();
        drawScene(kSceneCamera, orangeLocomotive_ ? ORANGE : BLUE);
        const bool success = !verification || verifyFrame();
        EndDrawing();
        return success;
    }

    /**
     * @brief Applique une pression et émet le signal sonore de la scène.
     * @param touch Vrai pour un contact tactile, faux pour un clic souris.
     * @return Aucun (void).
     */
    void press(bool touch) {
        orangeLocomotive_ = !orangeLocomotive_;
        TraceLog(LOG_INFO, "TinyTracks : %s, cube %s.",
                 touch ? "contact tactile" : "clic souris", orangeLocomotive_ ? "orange" : "bleu");
        playSignal();
    }

private:
    /**
     * @brief Traite le début d'un contact tactile ou un clic principal.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateInput() {
        const bool touchIsDown = GetTouchPointCount() > 0;
        const bool touchPressed = touchIsDown && !touchWasDown_;
        const bool mousePressed = !touchIsDown && !touchWasDown_ &&
                                  IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        touchWasDown_ = touchIsDown;
        if (touchPressed || mousePressed) {
            press(touchPressed);
        }
    }

    /**
     * @brief Initialise l'audio au premier geste et joue une note originale.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void playSignal() {
        if (!audioRequested_) {
            audioRequested_ = true;
            InitAudioDevice();
            if (IsAudioDeviceReady()) {
                constexpr unsigned kSampleRate = 24000;
                std::array<std::int16_t, kSampleRate / 4> samples{};
                for (std::size_t i = 0; i < samples.size(); ++i) {
                    const double progress = static_cast<double>(i) / samples.size();
                    const double phase = 2.0 * std::numbers::pi * 660.0 * i / kSampleRate;
                    const double envelope = std::sin(std::numbers::pi * progress);
                    samples[i] = static_cast<std::int16_t>(9000.0 * envelope * std::sin(phase));
                }
                const Wave wave{static_cast<unsigned>(samples.size()), kSampleRate, 16, 1,
                                samples.data()};
                sound_ = LoadSoundFromWave(wave);
            }
        }
        if (IsSoundValid(sound_)) {
            PlaySound(sound_);
        }
    }

    /** @brief Son court chargé à la première interaction. */
    Sound sound_{};

    /** @brief Indique si l'initialisation audio a déjà été tentée. */
    bool audioRequested_{false};

    /** @brief Présence d'un contact tactile à l'image précédente. */
    bool touchWasDown_{false};

    /** @brief Vrai lorsque le cube affiche la variante orange. */
    bool orangeLocomotive_{false};
};

#ifdef __EMSCRIPTEN__
/**
 * @brief Réagit au bouton principal dans l'événement autorisant l'audio Web.
 * @param eventType Type d'événement fourni par Emscripten.
 * @param event Événement souris non nul du canevas.
 * @param data Pointeur non nul vers la scène du module Web.
 * @return Faux pour laisser le navigateur traiter le clic normalement.
 */
EM_BOOL clickWeb(int eventType, const EmscriptenMouseEvent* event, void* data) {
    if (eventType == EMSCRIPTEN_EVENT_MOUSEDOWN && event->button == 0) {
        static_cast<Scene*>(data)->press(false);
    }
    return EM_FALSE;
}

/**
 * @brief Joue le signal au relâchement du doigt, qui autorise l'audio Web.
 * @param eventType Type d'événement fourni par Emscripten.
 * @param event Événement tactile non nul du canevas.
 * @param data Pointeur non nul vers la scène du module Web.
 * @return Vrai pour empêcher le clic synthétique associé au contact.
 */
EM_BOOL touchWeb(int eventType, const EmscriptenTouchEvent* event, void* data) {
    if (eventType == EMSCRIPTEN_EVENT_TOUCHEND && event->numTouches > 0) {
        static_cast<Scene*>(data)->press(true);
    }
    return EM_TRUE;
}

/**
 * @brief Affiche une image à la demande du navigateur.
 * @param data Pointeur non nul vers la scène dont la durée de vie suit celle du module Web.
 * @return Aucun (void).
 */
void frameWeb(void* data) {
    // Sur Web, WindowShouldClose() appelle emscripten_sleep et exigerait Asyncify.
    static_cast<Scene*>(data)->frame(false);
}
#endif

} // namespace

/**
 * @brief Affiche la scène ou exécute la recette automatique sur une image.
 * @param argc Nombre d'arguments de commande.
 * @param argv Arguments, dont l'option facultative --verify.
 * @return Zéro si le lancement ou la vérification réussit, un en cas d'échec.
 */
int main(int argc, char** argv) {
#ifdef __EMSCRIPTEN__
    static_cast<void>(argc);
    static_cast<void>(argv);
    auto scene = std::make_unique<Scene>();
    if (!IsWindowReady()) {
        return 1;
    }
    // Capturer le geste lui-même : une pression brève peut tomber entre deux images.
    emscripten_set_mousedown_callback("#canvas", scene.get(), EM_FALSE, clickWeb);
    emscripten_set_touchend_callback("#canvas", scene.get(), EM_FALSE, touchWeb);
    // La page libère la mémoire du module quand elle ferme le canevas.
    emscripten_set_main_loop_arg(frameWeb, scene.release(), 0, false);
    return 0;
#else
    const bool verification = argc == 2 && std::string_view{argv[1]} == "--verify";
    Scene scene;
    if (!IsWindowReady()) {
        return 1;
    }

    SetTargetFPS(60);
    while (!WindowShouldClose()) {
        const bool success = scene.frame(verification);
        if (verification) {
            return success ? 0 : 1;
        }
    }
    return verification ? 1 : 0;
#endif
}
