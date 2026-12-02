/**
 * @file raylib_renderer.cpp
 * @brief Dessine le premier plateau navigable et le menu au moyen de Raylib.
 */
#include "raylib_renderer.hpp"

#include "railway/rail_catalog.hpp"
#include "simulation/train.hpp"

#include <raylib.h>
#include <raymath.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <string>
#include <system_error>

namespace {

/**
 * @brief Convertit un vecteur monde vers le type local à Raylib.
 * @param vector Coordonnées dans le repère Y vertical.
 * @return Vecteur Raylib.
 */
Vector3 toRaylib(tinytracks::core::Vec3 vector) noexcept {
    return {static_cast<float>(vector.x), static_cast<float>(vector.y),
            static_cast<float>(vector.z)};
}

/**
 * @brief Convertit un rectangle de layout en rectangle Raylib.
 * @param rect Rectangle en pixels logiques.
 * @return Rectangle Raylib.
 */
Rectangle toRaylib(tinytracks::ui::Rect rect) noexcept {
    return {static_cast<float>(rect.x), static_cast<float>(rect.y), static_cast<float>(rect.width),
            static_cast<float>(rect.height)};
}

/**
 * @brief Dessine un texte UTF-8 centré en réduisant sa taille si le layout l'exige.
 * @param text Texte traduit.
 * @param bounds Rectangle réservé au libellé.
 * @param nominalSize Taille nominale en pixels.
 * @param color Couleur du texte.
 * @return Aucun (void).
 */
void drawLabel(std::string_view text, tinytracks::ui::Rect bounds, double nominalSize,
               Color color) {
    const std::string owned(text);
    int size = std::max(8, static_cast<int>(nominalSize));
    while (size > 8 && MeasureText(owned.c_str(), size) > bounds.width - 6.0) {
        --size;
    }
    const int width = MeasureText(owned.c_str(), size);
    DrawText(owned.c_str(), static_cast<int>(bounds.x + (bounds.width - width) * 0.5),
             static_cast<int>(bounds.y + (bounds.height - size) * 0.5), size, color);
}

/**
 * @brief Dessine un bouton du menu avec son libellé traduit.
 * @param bounds Rectangle interactif du bouton.
 * @param text Texte traduit.
 * @param size Taille nominale du texte.
 * @param background Couleur de fond reflétant l'état du bouton.
 * @return Aucun (void).
 */
void drawButton(tinytracks::ui::Rect bounds, std::string_view text, double size,
                Color background = Color{235, 231, 217, 255}) {
    DrawRectangleRounded(toRaylib(bounds), 0.22F, 8, background);
    drawLabel(text, bounds, size, Color{51, 65, 66, 255});
}

/**
 * @brief Dessine les instances ferroviaires avec leurs poses quantifiées.
 * @param frame Image contenant instances, sélection et aperçu.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @return Aucun (void).
 */
void drawRails(const tinytracks::rendering::RenderFrame &frame,
               const tinytracks::rendering::ResourceCache &models) {
    const auto drawRail = [&models](const tinytracks::railway::PlacedRail &rail, Color tint) {
        const auto *resource =
            dynamic_cast<const tinytracks::rendering::RaylibModel *>(models.get(rail.type.value));
        if (resource == nullptr) {
            return;
        }
        const Vector3 position{
            static_cast<float>(rail.pose.x) / static_cast<float>(tinytracks::railway::kPoseScale),
            0.0F,
            static_cast<float>(rail.pose.z) / static_cast<float>(tinytracks::railway::kPoseScale)};
        const float angle = -static_cast<float>(rail.pose.heading) * 360.0F /
                            static_cast<float>(tinytracks::railway::kHeadingCount);
        DrawModelEx(resource->model(), position, {0.0F, 1.0F, 0.0F}, angle, {1.0F, 1.0F, 1.0F},
                    tint);
    };
    for (const auto &rail : frame.rails) {
        drawRail(rail, frame.selectedRail == rail.id ? Color{255, 210, 80, 255} : WHITE);
    }
    if (frame.preview) {
        drawRail(*frame.preview,
                 frame.previewAllowed ? Color{120, 255, 150, 180} : Color{255, 90, 90, 180});
    }
}

/**
 * @brief Dessine les pièces de matériel roulant : caisse, bogies et essieux montés.
 *
 * Le lacet suit la convention des rails : un cap a se dessine avec l'angle Raylib -a autour de Y.
 * Le roulis est appliqué d'abord, dans model.transform, autour de l'axe X local : la rotation
 * Raylib d'angle -roulis envoie le haut de la roue vers -Z, l'avant du modèle, donc la roue roule
 * vers l'avant quand le roulis croît. DrawModelEx ne gère qu'un axe, d'où cette composition.
 * @param frame Image contenant les pièces à dessiner.
 * @param models Cache contenant les modèles loco_diesel, bogie et wheelset.
 * @return Aucun (void).
 */
void drawRollingStock(const tinytracks::rendering::RenderFrame &frame,
                      const tinytracks::rendering::ResourceCache &models) {
    for (const auto &part : frame.rollingStock) {
        const auto *resource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(
            models.get(std::string(part.model)));
        if (resource == nullptr) {
            continue;
        }
        // Copie superficielle : les handles GPU restent possédés par le cache.
        Model model = resource->model();
        model.transform =
            MatrixMultiply(model.transform, MatrixRotateX(-static_cast<float>(part.roll)));
        const float yawDegrees = -static_cast<float>(part.yaw * 180.0 / std::numbers::pi);
        DrawModelEx(
            model,
            {static_cast<float>(part.x), static_cast<float>(part.y), static_cast<float>(part.z)},
            {0.0F, 1.0F, 0.0F}, yawDegrees, {1.0F, 1.0F, 1.0F}, WHITE);
    }
}

/**
 * @brief Dessine le plateau jouable ou le diorama graphique demandé.
 * @param frame Données de caméra et sélection de contrôle.
 * @param prototype Modèle GPU optionnel du décor de référence.
 * @param models Cache des modèles ferroviaires indexés par leur type.
 * @return Aucun (void).
 */
void drawWorldScene(const tinytracks::rendering::RenderFrame &frame, const Model *prototype,
                    const tinytracks::rendering::ResourceCache &models) {
    const Camera3D camera{toRaylib(frame.camera.position),
                          toRaylib(frame.camera.target),
                          {0.0F, 1.0F, 0.0F},
                          static_cast<float>(frame.camera.verticalSize),
                          CAMERA_ORTHOGRAPHIC};
    BeginMode3D(camera);
    if (frame.scene == tinytracks::rendering::SceneKind::Board) {
        const float side = static_cast<float>(frame.boardHalfExtent * 2.0);
        DrawPlane({0.0F, -0.03F, 0.0F}, {side, side}, Color{184, 202, 158, 255});
        DrawGrid(static_cast<int>(frame.boardHalfExtent), 2.0F);
        drawRails(frame, models);
        drawRollingStock(frame, models);
    } else {
        DrawCube({0.0F, -0.22F, 0.0F}, 9.0F, 0.44F, 6.0F, Color{184, 202, 158, 255});
        if (prototype != nullptr) {
            DrawModel(*prototype, {0.0F, 0.0F, 0.0F}, 1.0F, WHITE);
        } else {
            for (int index = -8; index <= 8; ++index) {
                DrawCube({static_cast<float>(index) * 0.45F, 0.08F, 0.0F}, 0.23F, 0.16F, 1.02F,
                         Color{154, 111, 79, 255});
            }
            DrawCube({0.0F, 0.20F, -0.35F}, 8.0F, 0.10F, 0.09F, DARKGRAY);
            DrawCube({0.0F, 0.20F, 0.35F}, 8.0F, 0.10F, 0.09F, DARKGRAY);
            DrawCube({0.0F, 0.50F, 0.0F}, 1.7F, 0.30F, 0.82F, Color{67, 82, 91, 255});
            DrawCylinderEx({-0.18F, 0.94F, 0.0F}, {0.77F, 0.94F, 0.0F}, 0.30F, 0.30F, 16,
                           Color{202, 91, 72, 255});
            DrawCube({-0.55F, 0.93F, 0.0F}, 0.65F, 0.83F, 0.72F, Color{202, 91, 72, 255});
            DrawCube({-0.55F, 1.43F, 0.0F}, 0.80F, 0.16F, 0.88F, Color{67, 82, 91, 255});
            DrawCylinder({0.48F, 1.23F, 0.0F}, 0.12F, 0.10F, 0.43F, 12, DARKGRAY);
            DrawCylinder({2.4F, 0.0F, 1.8F}, 0.15F, 0.15F, 0.65F, 8, BROWN);
            DrawCylinder({2.4F, 0.40F, 1.8F}, 0.0F, 0.75F, 1.35F, 10, Color{75, 135, 95, 255});
            DrawCylinder({2.4F, 1.08F, 1.8F}, 0.0F, 0.52F, 1.06F, 10, Color{96, 156, 112, 255});
        }
    }
    if (frame.selectedGround) {
        auto marker = toRaylib(*frame.selectedGround);
        marker.y = 0.035F;
        DrawCircle3D(marker, 0.24F, {1.0F, 0.0F, 0.0F}, 90.0F, ORANGE);
    }
    EndMode3D();
    if (frame.selectedGround) {
        const Vector2 screen = GetWorldToScreen(toRaylib(*frame.selectedGround), camera);
        DrawCircleLines(static_cast<int>(screen.x), static_cast<int>(screen.y), 12.0F, ORANGE);
    }
}

/**
 * @brief Dessine les widgets du socle selon leur layout commun.
 * @param frame Données de menu, textes et valeur du zoom.
 * @return Aucun (void).
 */
void drawMenu(const tinytracks::rendering::RenderFrame &frame) {
    const auto &menu = frame.menu;
    if (!menu.visible) {
        return;
    }
    DrawRectangleRounded(toRaylib(menu.panel), 0.08F, 8, Color{65, 87, 85, 245});
    drawLabel(frame.title, menu.title, menu.textSize * 1.15, RAYWHITE);
    drawButton(menu.language, frame.language, menu.textSize);
    drawButton(menu.recenter, frame.recenter, menu.textSize);
    drawButton(menu.orbit, frame.orbit, menu.textSize);
    drawLabel(frame.zoomLabel, menu.zoomLabel, menu.textSize, RAYWHITE);
    const auto track = toRaylib(menu.zoomTrack);
    DrawRectangleRounded(
        {track.x, track.y + track.height * 0.38F, track.width, track.height * 0.24F}, 0.9F, 8,
        Color{166, 188, 167, 255});
    DrawCircleV({track.x + track.width * static_cast<float>(frame.zoomFraction),
                 track.y + track.height * 0.5F},
                track.height * 0.32F, Color{242, 206, 132, 255});
    if (menu.editorVisible) {
        drawLabel(frame.paletteLabel, menu.paletteTitle, menu.textSize * 0.85, RAYWHITE);
        for (std::size_t index = 0; index < menu.pieces.size(); ++index) {
            const Color background =
                frame.activePiece == index ? Color{242, 206, 132, 255} : Color{235, 231, 217, 255};
            drawButton(menu.pieces[index], frame.pieceLabels[index], menu.textSize * 0.78,
                       background);
        }
        drawButton(menu.rotatePiece, frame.rotatePieceLabel, menu.textSize * 0.82);
        drawButton(menu.deletePiece, frame.deletePieceLabel, menu.textSize * 0.82,
                   frame.selectedRail ? Color{242, 206, 132, 255} : Color{190, 190, 180, 255});
    }
}

/**
 * @brief Dessine la ligne d'état et le rappel des touches de la locomotive, en bas à droite.
 * @param frame Textes traduits de l'image.
 * @return Aucun (void).
 */
void drawTrainStatus(const tinytracks::rendering::RenderFrame &frame) {
    constexpr int kMargin = 12;
    constexpr int kSize = 18;
    const std::string status(frame.trainStatus);
    const std::string help(frame.trainHelp);
    const int bottom = GetScreenHeight() - kMargin;
    const int right = GetScreenWidth() - kMargin;
    const Color color{51, 65, 66, 255};
    DrawText(help.c_str(), right - MeasureText(help.c_str(), kSize - 4), bottom - (kSize - 4),
             kSize - 4, color);
    DrawText(status.c_str(), right - MeasureText(status.c_str(), kSize),
             bottom - (kSize - 4) - kSize - 4, kSize, color);
}

} // namespace

/** @brief Implémentation de la fenêtre et du renderer Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Ferme la fenêtre détenue avant la destruction du backend.
 * @param none Aucun paramètre.
 * @return Aucun (destructeur).
 */
RaylibRenderer::~RaylibRenderer() {
    close();
}

/**
 * @brief Charge les modèles statiques indiqués par le catalogue distribué.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Vrai si chaque définition du petit catalogue possède un modèle utilisable.
 */
bool RaylibRenderer::loadRailModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    std::ifstream stream(root / "assets/rail_catalog.json", std::ios::binary);
    if (!stream.good()) {
        return false;
    }
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    try {
        const auto catalog = railway::parseRailCatalog(source);
        for (const auto &piece : catalog.pieces) {
            const auto path = root / piece.modelPath;
            std::error_code fileError;
            if (!std::filesystem::is_regular_file(path, fileError) ||
                !models_.acquire(piece.id, path.string())) {
                releaseRailModels();
                return false;
            }
            railModelIds_.push_back(piece.id);
        }
    } catch (const std::exception &) {
        releaseRailModels();
        return false;
    }
    return true;
}

/**
 * @brief Charge les modèles du matériel roulant : locomotive, bogie et essieu monté.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Vrai si les trois modèles sont chargés ; sinon tout le cache ferroviaire est libéré.
 */
bool RaylibRenderer::loadRollingStockModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    for (const auto id : {simulation::kLocomotiveModelId, simulation::kBogieModelId,
                          simulation::kWheelsetModelId}) {
        const auto path = root / "assets/models" / (std::string(id) + ".glb");
        std::error_code fileError;
        if (!std::filesystem::is_regular_file(path, fileError) ||
            !models_.acquire(std::string(id), path.string())) {
            releaseRailModels();
            return false;
        }
        railModelIds_.push_back(std::string(id));
    }
    return true;
}

/**
 * @brief Libère les modèles ferroviaires et leurs descripteurs de cache.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::releaseRailModels() noexcept {
    for (const auto &id : railModelIds_) {
        models_.release(id);
    }
    railModelIds_.clear();
}

/**
 * @brief Initialise la fenêtre ou le canevas de la plateforme.
 * @param none Aucun paramètre.
 * @return Vrai si Raylib est prêt.
 */
bool RaylibRenderer::open() {
    if (open_) {
        return IsWindowReady();
    }
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
#endif
    InitWindow(960, 600, "TinyTracks");
    open_ = IsWindowReady();
    if (open_) {
        SetExitKey(KEY_NULL);
        // Le prototype original est facultatif pendant la recette du socle.
        const std::filesystem::path asset =
            std::filesystem::path(GetApplicationDirectory()) / "assets/models/pastel.glb";
        std::error_code fileError;
        if (std::filesystem::is_regular_file(asset, fileError)) {
            prototypeReady_ = models_.acquire("prototype.pastel", asset.string()).has_value();
            if (!prototypeReady_) {
                TraceLog(LOG_WARNING, "TinyTracks: impossible de charger le prototype GLB");
            }
        }
        if (!loadRailModels(GetApplicationDirectory())) {
            TraceLog(LOG_ERROR, "TinyTracks: catalogue GLB ferroviaire indisponible");
            close();
            return false;
        }
        if (!loadRollingStockModels(GetApplicationDirectory())) {
            TraceLog(LOG_ERROR, "TinyTracks: modeles du materiel roulant indisponibles");
            close();
            return false;
        }
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        SetWindowMinSize(320, 240);
#endif
#ifndef __EMSCRIPTEN__
        SetTargetFPS(60);
#endif
    }
    return open_;
}

/**
 * @brief Ferme la fenêtre et les ressources du socle.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::close() noexcept {
    if (open_) {
        // Détruire les ressources GPU AVANT le contexte Raylib.
        releaseRailModels();
        models_.release("prototype.pastel");
        prototypeReady_ = false;
        CloseWindow();
        open_ = false;
    }
}

/**
 * @brief Consulte la demande de fermeture native.
 * @param none Aucun paramètre.
 * @return Vrai si la boucle native doit s'arrêter.
 */
bool RaylibRenderer::shouldClose() const noexcept {
#ifndef __EMSCRIPTEN__
    return !open_ || WindowShouldClose();
#else
    return !open_;
#endif
}

/**
 * @brief Consulte la disponibilité et le focus de Raylib.
 * @param none Aucun paramètre.
 * @return Échantillon de cycle de vie.
 */
platform::LifecycleSample RaylibRenderer::lifecycle() const noexcept {
    const bool ready = open_ && IsWindowReady();
    return {ready && IsWindowFocused() && !IsWindowMinimized(), ready, false};
}

/**
 * @brief Retourne les dimensions logiques de la fenêtre.
 * @param none Aucun paramètre.
 * @return Viewport en pixels logiques.
 */
core::Viewport RaylibRenderer::viewport() const noexcept {
    return {static_cast<double>(GetScreenWidth()), static_cast<double>(GetScreenHeight())};
}

/**
 * @brief Retourne le delta de la dernière image.
 * @param none Aucun paramètre.
 * @return Durée en secondes.
 */
double RaylibRenderer::frameSeconds() const noexcept {
    return GetFrameTime();
}

/**
 * @brief Échantillonne les entrées Raylib en données communes.
 * @param none Aucun paramètre.
 * @return État brut des entrées.
 */
platform::RawInput RaylibRenderer::sampleInput() const noexcept {
    platform::RawInput raw{};
    raw.touchCount = GetTouchPointCount();
    const Vector2 position = raw.touchCount > 0 ? GetTouchPosition(0) : GetMousePosition();
    raw.pointer = {position.x, position.y};
    if (raw.touchCount > 1) {
        const Vector2 second = GetTouchPosition(1);
        raw.secondTouch = {second.x, second.y};
    }
    raw.primaryDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    raw.panDown = IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
    raw.orbitDown = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    raw.wheel = GetMouseWheelMove();
    raw.recenter = IsKeyPressed(KEY_R);
    raw.cancel = IsKeyPressed(KEY_ESCAPE);
    raw.rotate = IsKeyPressed(KEY_E);
    raw.remove = IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE);
    // Conduite au clavier seulement ; la répétition permet de monter la consigne en continu.
    raw.trainAccelerate = IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP);
    raw.trainDecelerate = IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN);
    raw.trainStop = IsKeyPressed(KEY_SPACE);
    return raw;
}

/**
 * @brief Traite les événements natifs pendant une suspension sans dessiner.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::idle() noexcept {
#ifndef __EMSCRIPTEN__
    PollInputEvents();
    WaitTime(0.01);
#endif
}

/**
 * @brief Dessine le plateau provisoire puis les widgets en surimpression.
 * @param frame Données de présentation de l'image.
 * @return Aucun (void).
 */
void RaylibRenderer::draw(const RenderFrame &frame) {
    if (!open_ || !IsWindowReady()) {
        return;
    }
    BeginDrawing();
    ClearBackground(Color{232, 235, 220, 255});
    const auto *resource = prototypeReady_
                               ? dynamic_cast<const RaylibModel *>(models_.get("prototype.pastel"))
                               : nullptr;
    drawWorldScene(frame, resource ? &resource->model() : nullptr, models_);
    drawMenu(frame);
    if (frame.scene == SceneKind::Board) {
        drawTrainStatus(frame);
    }
    EndDrawing();
}

} // namespace tinytracks::rendering
