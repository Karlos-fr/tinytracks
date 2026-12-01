/**
 * @file scene_probe.cpp
 * @brief Affiche un plateau, un rail et un cube-locomotive avec Raylib.
 */

#include <raylib.h>

#include <array>
#include <cstdio>
#include <string_view>

namespace {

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

} // namespace

/**
 * @brief Affiche la scène ou exécute la recette automatique sur une image.
 * @param argc Nombre d'arguments de commande.
 * @param argv Arguments, dont l'option facultative --verify.
 * @return Zéro si le lancement ou la vérification réussit, un en cas d'échec.
 */
int main(int argc, char** argv) {
    const bool verification = argc == 2 && std::string_view{argv[1]} == "--verify";
    InitWindow(640, 480, "TinyTracks");
    if (!IsWindowReady()) {
        return 1;
    }

    const Camera3D camera{{3.0F, 3.0F, 4.0F}, {0.0F, 0.65F, 0.0F}, {0.0F, 1.0F, 0.0F},
                          4.5F, CAMERA_ORTHOGRAPHIC};
    SetTargetFPS(60);
    bool success = !verification;
    bool touchWasDown = false;
    bool orangeLocomotive = false;
    while (!WindowShouldClose()) {
        const bool touchIsDown = GetTouchPointCount() > 0;
        if (!verification && touchIsDown && !touchWasDown) {
            orangeLocomotive = !orangeLocomotive;
            TraceLog(LOG_INFO, "TinyTracks : contact tactile, cube %s.",
                     orangeLocomotive ? "orange" : "bleu");
        }
        touchWasDown = touchIsDown;

        BeginDrawing();
        drawScene(camera, orangeLocomotive ? ORANGE : BLUE);
        if (verification) {
            success = verifyFrame();
        }
        EndDrawing();
        if (verification) {
            break;
        }
    }

    CloseWindow();
    return success ? 0 : 1;
}
