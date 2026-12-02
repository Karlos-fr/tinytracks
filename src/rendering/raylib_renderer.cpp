/**
 * @file raylib_renderer.cpp
 * @brief Dessine le plateau, la barre d'outils animée et ses vignettes au moyen de Raylib.
 */
#include "raylib_renderer.hpp"

#include "railway/rail_catalog.hpp"
#include "simulation/train.hpp"
#include "ui/theme.hpp"

#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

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
 * @brief Convertit un rectangle d'interface en rectangle Raylib.
 * @param rect Rectangle en pixels logiques.
 * @return Rectangle Raylib.
 */
Rectangle toRaylib(tinytracks::ui::Rect rect) noexcept {
    return {static_cast<float>(rect.x), static_cast<float>(rect.y), static_cast<float>(rect.width),
            static_cast<float>(rect.height)};
}

/**
 * @brief Convertit une couleur du thème en couleur Raylib, en atténuant son opacité.
 * @param color Couleur RGBA 8 bits du thème.
 * @param alpha Facteur d'opacité supplémentaire, borné à [0, 1].
 * @return Couleur Raylib.
 */
Color toColor(tinytracks::ui::theme::Rgba color, double alpha = 1.0) noexcept {
    const double factor = std::clamp(alpha, 0.0, 1.0);
    return {color.r, color.g, color.b,
            static_cast<unsigned char>(std::lround(static_cast<double>(color.a) * factor))};
}

/**
 * @brief Construit un rectangle de taille donnée centré sur un point.
 * @param center Centre en pixels logiques.
 * @param width Largeur en pixels logiques.
 * @param height Hauteur en pixels logiques.
 * @return Rectangle Raylib centré.
 */
Rectangle centeredRect(Vector2 center, float width, float height) noexcept {
    return {center.x - width * 0.5F, center.y - height * 0.5F, width, height};
}

/**
 * @brief Dessine un rectangle aux coins arrondis d'un rayon exprimé en pixels.
 * @param rect Rectangle à remplir.
 * @param radius Rayon des coins en pixels, réduit si le rectangle est trop petit.
 * @param color Couleur de remplissage.
 * @return Aucun (void).
 */
void fillRounded(Rectangle rect, float radius, Color color) {
    const float shortest = std::min(rect.width, rect.height);
    if (shortest <= 0.0F || color.a == 0) {
        return;
    }
    DrawRectangleRounded(rect, std::min(1.0F, 2.0F * radius / shortest), 24, color);
}

/**
 * @brief Dessine une ombre portée douce sous un rectangle arrondi, en trois couches.
 * @param rect Rectangle qui projette l'ombre.
 * @param radius Rayon des coins en pixels.
 * @param scale Échelle de l'interface, pour le décalage et le flou.
 * @param alpha Opacité globale de l'élément, de 0 à 1.
 * @return Aucun (void).
 */
void drawSoftShadow(Rectangle rect, float radius, float scale, double alpha) {
    namespace theme = tinytracks::ui::theme;
    const float offset = static_cast<float>(theme::kShadowOffset) * scale;
    // Couches de plus en plus larges et transparentes : un flou bon marché, sans shader.
    constexpr std::array<float, 3> kSpread{0.0F, 1.5F, 3.0F};
    constexpr std::array<double, 3> kWeight{0.5, 0.3, 0.2};
    for (std::size_t layer = 0; layer < kSpread.size(); ++layer) {
        const float spread = kSpread[layer] * scale;
        fillRounded({rect.x - spread, rect.y + offset - spread * 0.5F, rect.width + 2.0F * spread,
                     rect.height + 2.0F * spread},
                    radius + spread, toColor(theme::kShadow, alpha * kWeight[layer] * 1.6));
    }
}

/**
 * @brief Dessine une ombre portée douce sous un disque.
 * @param center Centre du disque.
 * @param radius Rayon du disque en pixels.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité globale, de 0 à 1.
 * @return Aucun (void).
 */
void drawSoftCircleShadow(Vector2 center, float radius, float scale, double alpha) {
    namespace theme = tinytracks::ui::theme;
    const float offset = static_cast<float>(theme::kShadowOffset) * scale;
    constexpr std::array<float, 3> kSpread{0.0F, 1.5F, 3.0F};
    constexpr std::array<double, 3> kWeight{0.5, 0.3, 0.2};
    for (std::size_t layer = 0; layer < kSpread.size(); ++layer) {
        DrawCircleV({center.x, center.y + offset}, radius + kSpread[layer] * scale,
                    toColor(theme::kShadow, alpha * kWeight[layer] * 1.6));
    }
}

/**
 * @brief Dessine un triangle quel que soit le sens de ses sommets.
 *
 * Raylib élimine les triangles 2D dans le sens horaire ; dessiner les deux ordres évite d'avoir
 * à raisonner sur l'orientation, un seul des deux étant effectivement rasterisé.
 * @param first Premier sommet.
 * @param second Deuxième sommet.
 * @param third Troisième sommet.
 * @param color Couleur de remplissage.
 * @return Aucun (void).
 */
void fillTriangle(Vector2 first, Vector2 second, Vector2 third, Color color) {
    DrawTriangle(first, second, third, color);
    DrawTriangle(first, third, second, color);
}

/**
 * @brief Mélange linéairement deux couleurs du thème.
 * @param from Couleur de départ.
 * @param to Couleur d'arrivée.
 * @param amount Proportion de la couleur d'arrivée, bornée à [0, 1].
 * @return Couleur Raylib opaque mélangée.
 */
Color mixColor(tinytracks::ui::theme::Rgba from, tinytracks::ui::theme::Rgba to,
               double amount) noexcept {
    const double t = std::clamp(amount, 0.0, 1.0);
    const auto channel = [t](std::uint8_t a, std::uint8_t b) {
        return static_cast<unsigned char>(std::lround(a + (b - a) * t));
    };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b), 255};
}

/**
 * @brief Dessine les instances ferroviaires, leurs rebonds de pose et l'aperçu animé.
 * @param frame Image contenant instances, sélection, rebonds, secousses et aperçu.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @return Aucun (void).
 */
void drawRails(const tinytracks::rendering::RenderFrame &frame,
               const tinytracks::rendering::ResourceCache &models) {
    // Dessine un modèle au pivot (x, z), tourné de angleDegrees et mis à l'échelle autour du
    // centre (centerX, centerZ) : le modèle a son origine au pivot, d'où le décalage du pivot.
    const auto drawRail = [&models](const tinytracks::railway::PlacedRail &rail, Color tint,
                                    float angleDegrees, double x, double z, double scale,
                                    double centerX, double centerZ) {
        const auto *resource =
            dynamic_cast<const tinytracks::rendering::RaylibModel *>(models.get(rail.type.value));
        if (resource == nullptr) {
            return;
        }
        const Vector3 position{static_cast<float>(centerX + (x - centerX) * scale), 0.0F,
                               static_cast<float>(centerZ + (z - centerZ) * scale)};
        const auto factor = static_cast<float>(scale);
        DrawModelEx(resource->model(), position, {0.0F, 1.0F, 0.0F}, angleDegrees,
                    {factor, factor, factor}, tint);
    };
    namespace theme = tinytracks::ui::theme;
    // Pulsation lente et légère : le miel de la sélection respire vers le miel pâle.
    const double wave = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * theme::kSelectionPulseHz *
                                             frame.animationSeconds);
    const Color selected =
        mixColor(theme::kHoney, theme::kHoneyLight, theme::kSelectionPulseAmount * wave);
    for (const auto &rail : frame.rails) {
        // Une pièce soulevée est dessinée plus loin, à sa pose animée.
        const auto liftedId = [](const tinytracks::rendering::LiftedRail &lifted) {
            return lifted.rail.id;
        };
        // Les identifiants provisoires d'un fantôme de collage ne désignent aucune pièce posée.
        if (!frame.liftGhost &&
            std::ranges::find(frame.liftedRails, rail.id, liftedId) != frame.liftedRails.end()) {
            continue;
        }
        double x =
            static_cast<double>(rail.pose.x) / static_cast<double>(tinytracks::railway::kPoseScale);
        double z =
            static_cast<double>(rail.pose.z) / static_cast<double>(tinytracks::railway::kPoseScale);
        const auto shake =
            std::ranges::find(frame.shakes, rail.id, &tinytracks::rendering::RailShake::rail);
        if (shake != frame.shakes.end()) {
            x += shake->offsetX;
            z += shake->offsetZ;
        }
        const float angle = -static_cast<float>(rail.pose.heading) * 360.0F /
                            static_cast<float>(tinytracks::railway::kHeadingCount);
        const auto pulse = std::ranges::find(frame.placementPulses, rail.id,
                                             &tinytracks::rendering::PlacementPulse::rail);
        const bool bouncing = pulse != frame.placementPulses.end();
        const bool chosen = std::ranges::find(frame.selection, rail.id) != frame.selection.end();
        const auto wink =
            std::ranges::find(frame.winks, rail.id, &tinytracks::rendering::RailWink::rail);
        if (wink != frame.winks.end() && !bouncing) {
            // Clin d'œil de copie : léger gonflement autour du centre, puis une seconde passe
            // additive miel qui illumine la pièce (une teinte multiplicative ne peut qu'assombrir).
            const double scale = 1.0 + theme::kWinkScale * wink->amount;
            drawRail(rail, chosen ? selected : WHITE, angle, x, z, scale, wink->centerX,
                     wink->centerZ);
            BeginBlendMode(BLEND_ADDITIVE);
            drawRail(rail, toColor(theme::kHoney, theme::kWinkGlow * wink->amount), angle, x, z,
                     scale, wink->centerX, wink->centerZ);
            EndBlendMode();
            continue;
        }
        drawRail(rail, chosen ? selected : WHITE, angle, x, z, bouncing ? pulse->scale : 1.0,
                 bouncing ? pulse->centerX : x, bouncing ? pulse->centerZ : z);
    }
    if (frame.preview) {
        // Teintes douces de la palette : sauge si la pose est possible, rose terre sinon. La
        // position, l'angle et l'échelle affichés sont animés par la session.
        drawRail(*frame.preview,
                 frame.previewAllowed ? toColor(tinytracks::ui::theme::kSage, 0.75)
                                      : toColor(tinytracks::ui::theme::kRose, 0.75),
                 -static_cast<float>(frame.previewAngle * 180.0 / std::numbers::pi), frame.previewX,
                 frame.previewZ, frame.previewScale, frame.previewX + frame.previewCenterOffsetX,
                 frame.previewZ + frame.previewCenterOffsetZ);
    }
}

/**
 * @brief Dessine une passe des pièces en main, soulevées et agrandies autour de leur centre.
 * @param frame Image contenant les pièces soulevées, leur hauteur et leur échelle.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param tint Teinte multipliée aux textures des modèles.
 * @return Aucun (void).
 */
void drawLiftedPass(const tinytracks::rendering::RenderFrame &frame,
                    const tinytracks::rendering::ResourceCache &models, Color tint) {
    const double scale = frame.liftScale;
    for (const auto &lifted : frame.liftedRails) {
        const auto *resource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(
            models.get(lifted.rail.type.value));
        if (resource == nullptr) {
            continue;
        }
        const Vector3 position{
            static_cast<float>(frame.liftCenterX + (lifted.x - frame.liftCenterX) * scale),
            static_cast<float>(frame.liftHeight),
            static_cast<float>(frame.liftCenterZ + (lifted.z - frame.liftCenterZ) * scale)};
        const auto factor = static_cast<float>(scale);
        DrawModelEx(resource->model(), position, {0.0F, 1.0F, 0.0F},
                    -static_cast<float>(lifted.angle * 180.0 / std::numbers::pi),
                    {factor, factor, factor}, tint);
    }
}

/**
 * @brief Dessine le groupe soulevé : ombre douce au sol puis pièces au-dessus, légèrement
 *        agrandies autour du centre du groupe.
 * @param frame Image contenant les pièces soulevées et leur hauteur.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @return Aucun (void).
 */
void drawLiftedRails(const tinytracks::rendering::RenderFrame &frame,
                     const tinytracks::rendering::ResourceCache &models) {
    namespace theme = tinytracks::ui::theme;
    if (frame.liftedRails.empty()) {
        return;
    }
    const double scale = frame.liftScale;
    const double strength = std::clamp(frame.liftHeight / theme::kLiftHeight, 0.0, 1.0);
    // Ombre : le modèle aplati au ras du sol, teinté d'un brun translucide. Une première couche
    // plus large et plus pâle adoucit son bord.
    // Le sol et la grille sont dessinés en lot différé alors que DrawModelEx dessine aussitôt :
    // sans vidage préalable, l'ombre se mélangerait à la couleur de fond au lieu du sol. L'ombre
    // n'écrit pas la profondeur, pour ne masquer ni le sol ni ses propres couches.
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    constexpr std::array<double, 2> kShadowSpread{1.045, 1.0};
    constexpr std::array<double, 2> kShadowWeight{0.45, 0.75};
    for (std::size_t layer = 0; layer < kShadowSpread.size(); ++layer) {
        // Noir translucide : la teinte multiplie la texture du modèle, seule l'opacité compte.
        const auto opacity = static_cast<unsigned char>(
            std::lround(255.0 * theme::kLiftShadowAlpha * kShadowWeight[layer] * strength));
        const Color shadow{0, 0, 0, opacity};
        const double spread = scale * kShadowSpread[layer];
        for (const auto &lifted : frame.liftedRails) {
            const auto *resource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(
                models.get(lifted.rail.type.value));
            if (resource == nullptr) {
                continue;
            }
            const Vector3 position{
                static_cast<float>(frame.liftCenterX + (lifted.x - frame.liftCenterX) * spread),
                0.012F + 0.002F * static_cast<float>(layer),
                static_cast<float>(frame.liftCenterZ + (lifted.z - frame.liftCenterZ) * spread)};
            const auto factor = static_cast<float>(spread);
            DrawModelEx(resource->model(), position, {0.0F, 1.0F, 0.0F},
                        -static_cast<float>(lifted.angle * 180.0 / std::numbers::pi),
                        {factor, 0.01F, factor}, shadow);
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Groupe déplacé : miel s'il peut être posé ; fantôme de collage : sauge translucide, comme
    // l'aperçu d'une pièce de la palette. Rose terre dans les deux cas sinon.
    Color tint = frame.liftAllowed ? toColor(theme::kHoney) : toColor(theme::kRose);
    if (frame.liftGhost) {
        tint = toColor(frame.liftAllowed ? theme::kSage : theme::kRose, theme::kGhostAlpha);
    }
    // Un fantôme reçoit une seconde passe additive de sa teinte : il paraît clair et léger au
    // lieu d'assombrir le bois des traverses.
    const std::size_t passes = frame.liftGhost ? 2 : 1;
    for (std::size_t pass = 0; pass < passes; ++pass) {
        if (pass == 1) {
            BeginBlendMode(BLEND_ADDITIVE);
            tint = toColor(frame.liftAllowed ? theme::kSage : theme::kRose, theme::kGhostGlow);
        }
        drawLiftedPass(frame, models, tint);
    }
    if (passes > 1) {
        EndBlendMode();
    }
}

/**
 * @brief Dessine le rectangle de sélection : remplissage miel très transparent, bord arrondi.
 * @param frame Image contenant le rectangle en pixels logiques.
 * @return Aucun (void).
 */
void drawSelectionBox(const tinytracks::rendering::RenderFrame &frame) {
    namespace theme = tinytracks::ui::theme;
    if (!frame.selectionBox || frame.selectionBox->width < 1.0 ||
        frame.selectionBox->height < 1.0) {
        return;
    }
    const Rectangle rect = toRaylib(*frame.selectionBox);
    const double layoutScale = frame.toolbar.layout.scale;
    const auto scale = static_cast<float>(layoutScale > 0.0 ? layoutScale : 1.0);
    const float radius = static_cast<float>(theme::kSelectionBoxRadius) * scale;
    fillRounded(rect, radius, toColor(theme::kHoney, theme::kSelectionBoxFill));
    const float shortest = std::min(rect.width, rect.height);
    DrawRectangleRoundedLinesEx(rect, std::min(1.0F, 2.0F * radius / shortest), 24,
                                static_cast<float>(theme::kSelectionBoxBorder) * scale,
                                toColor(theme::kHoney, 0.9));
}

/**
 * @brief Dessine un disque horizontal plat posé juste au-dessus du sol.
 * @param x Abscisse du centre, en unités du monde.
 * @param z Ordonnée Z du centre, en unités du monde.
 * @param height Hauteur du disque au-dessus du sol, en unités du monde.
 * @param radius Rayon du disque, en unités du monde.
 * @param color Couleur de remplissage, éventuellement translucide.
 * @return Aucun (void).
 */
void drawGroundDisc(double x, double z, float height, float radius, Color color) {
    if (radius <= 0.0F || color.a == 0) {
        return;
    }
    DrawCylinder({static_cast<float>(x), height, static_cast<float>(z)}, radius, radius, 0.004F, 28,
                 color);
}

/**
 * @brief Signale les ports libres proches par des disques miel pulsants et dessine les anneaux
 *        du « clac » des pièces récemment posées.
 * @param frame Image contenant les ports signalés, les rebonds et le temps d'animation.
 * @return Aucun (void).
 */
void drawPlacementCues(const tinytracks::rendering::RenderFrame &frame) {
    namespace theme = tinytracks::ui::theme;
    const double wave =
        std::sin(2.0 * std::numbers::pi * theme::kPortPulseHz * frame.animationSeconds);
    // Les disques sont dessinés par-dessus les rails : un port libre reste visible même lorsque
    // l'extrémité de la voie le recouvre en partie.
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    for (const auto &hint : frame.portHints) {
        const double base = hint.magnet ? theme::kPortMagnetRadius : theme::kPortHintRadius;
        const auto radius = static_cast<float>(base * (1.0 + theme::kPortPulseAmplitude * wave));
        const double alpha = hint.magnet ? 0.9 + 0.1 * wave : 0.55 + 0.2 * wave;
        drawGroundDisc(hint.x, hint.z, 0.05F, radius * 1.55F, toColor(theme::kHoney, alpha * 0.3));
        drawGroundDisc(hint.x, hint.z, 0.055F, radius, toColor(theme::kHoney, alpha));
        if (hint.magnet) {
            drawGroundDisc(hint.x, hint.z, 0.06F, radius * 0.45F,
                           toColor(theme::kCreamLight, 0.85));
        }
    }
    for (const auto &pulse : frame.placementPulses) {
        if (!pulse.ring) {
            continue;
        }
        const double eased = 1.0 - (1.0 - pulse.progress) * (1.0 - pulse.progress);
        const auto radius = static_cast<float>(theme::kPlaceRingRadius * (0.3 + 0.7 * eased));
        const auto color = toColor(theme::kHoney, 0.9 * (1.0 - pulse.progress));
        const Vector3 center{static_cast<float>(pulse.ringX), 0.06F,
                             static_cast<float>(pulse.ringZ)};
        for (int ring = 0; ring < 4; ++ring) {
            DrawCircle3D(center, radius - 0.012F * static_cast<float>(ring), {1.0F, 0.0F, 0.0F},
                         90.0F, color);
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthTest();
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
        drawLiftedRails(frame, models);
        drawPlacementCues(frame);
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
 * @brief Dessine l'icône du bouton rond : un petit tronçon de voie stylisé (rails et traverses).
 * @param center Centre du bouton.
 * @param size Échelle d'affichage du bouton (échelle d'interface × animation).
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawRailIcon(Vector2 center, float size, Color color) {
    const float tieWidth = 4.0F * size;
    const float tieHeight = 20.0F * size;
    for (const float offset : {-9.0F, 0.0F, 9.0F}) {
        fillRounded(centeredRect({center.x + offset * size, center.y}, tieWidth, tieHeight),
                    tieWidth * 0.5F, color);
    }
    const float railLength = 28.0F * size;
    const float railThickness = 3.6F * size;
    for (const float offset : {-5.5F, 5.5F}) {
        fillRounded(centeredRect({center.x, center.y + offset * size}, railLength, railThickness),
                    railThickness * 0.5F, color);
    }
}

/**
 * @brief Dessine une flèche circulaire tournant dans le sens horaire.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawRotateIcon(Vector2 center, float size, Color color) {
    const float radius = 10.0F * size;
    const float thickness = 3.6F * size;
    constexpr float kStart = 20.0F;
    constexpr float kEnd = 290.0F;
    DrawRing(center, radius - thickness * 0.5F, radius + thickness * 0.5F, kStart, kEnd, 40, color);
    DrawCircleV({center.x + radius * std::cos(kStart * DEG2RAD),
                 center.y + radius * std::sin(kStart * DEG2RAD)},
                thickness * 0.5F, color);
    // Pointe de flèche à l'extrémité de l'arc, orientée selon la tangente (sens horaire à l'écran).
    const float angle = kEnd * DEG2RAD;
    const Vector2 radial{std::cos(angle), std::sin(angle)};
    const Vector2 tangent{-radial.y, radial.x};
    const Vector2 base{center.x + radial.x * radius, center.y + radial.y * radius};
    const float head = 6.5F * size;
    const float length = 7.0F * size;
    fillTriangle({base.x + radial.x * head, base.y + radial.y * head},
                 {base.x - radial.x * head, base.y - radial.y * head},
                 {base.x + tangent.x * length, base.y + tangent.y * length}, color);
}

/**
 * @brief Dessine une petite corbeille aux formes arrondies.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond, utilisée pour creuser les rainures du corps.
 * @return Aucun (void).
 */
void drawTrashIcon(Vector2 center, float size, Color color, Color background) {
    const Rectangle body =
        centeredRect({center.x, center.y + 3.5F * size}, 17.0F * size, 19.0F * size);
    fillRounded(body, 4.0F * size, color);
    fillRounded(centeredRect({center.x, center.y - 8.5F * size}, 24.0F * size, 4.0F * size),
                2.0F * size, color);
    fillRounded(centeredRect({center.x, center.y - 11.5F * size}, 9.0F * size, 5.0F * size),
                2.0F * size, color);
    for (const float offset : {-4.0F, 0.0F, 4.0F}) {
        fillRounded(centeredRect({center.x + offset * size, center.y + 4.0F * size}, 2.0F * size,
                                 11.0F * size),
                    1.0F * size, background);
    }
}

/**
 * @brief Dessine une feuille arrondie à bord épais : contour d'encre et intérieur du fond.
 * @param sheet Rectangle extérieur de la feuille, en pixels.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur du contour.
 * @param background Couleur de l'intérieur, qui masque ce qui est dessous.
 * @return Aucun (void).
 */
void drawIconSheet(Rectangle sheet, float size, Color color, Color background) {
    const float border = 3.0F * size;
    fillRounded(sheet, 3.5F * size, color);
    fillRounded({sheet.x + border, sheet.y + border, sheet.width - 2.0F * border,
                 sheet.height - 2.0F * border},
                1.5F * size, background);
}

/**
 * @brief Dessine l'icône Copier : deux feuilles décalées, la seconde portant deux lignes.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond, utilisée pour évider les feuilles.
 * @return Aucun (void).
 */
void drawCopyIcon(Vector2 center, float size, Color color, Color background) {
    drawIconSheet(
        centeredRect({center.x - 4.5F * size, center.y - 4.5F * size}, 15.0F * size, 18.0F * size),
        size, color, background);
    const Vector2 front{center.x + 4.5F * size, center.y + 4.5F * size};
    drawIconSheet(centeredRect(front, 15.0F * size, 18.0F * size), size, color, background);
    for (const float offset : {-2.5F, 2.5F}) {
        fillRounded(centeredRect({front.x, front.y + offset * size}, 7.0F * size, 2.2F * size),
                    1.1F * size, color);
    }
}

/**
 * @brief Dessine l'icône Coller : une planchette à pince portant une flèche vers le bas.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond, utilisée pour évider la planchette.
 * @return Aucun (void).
 */
void drawPasteIcon(Vector2 center, float size, Color color, Color background) {
    drawIconSheet(centeredRect({center.x, center.y + 2.0F * size}, 21.0F * size, 24.0F * size),
                  size, color, background);
    // Pince : une barrette pleine à cheval sur le bord supérieur, évidée en son milieu.
    const Rectangle clip =
        centeredRect({center.x, center.y - 10.0F * size}, 11.0F * size, 6.0F * size);
    fillRounded(clip, 2.5F * size, color);
    fillRounded(centeredRect({center.x, center.y - 10.5F * size}, 4.0F * size, 2.0F * size),
                1.0F * size, background);
    // Flèche vers le bas : la copie se dépose sur le plateau.
    const float shaft = 2.6F * size;
    fillRounded(centeredRect({center.x, center.y + 0.5F * size}, shaft, 8.0F * size), shaft * 0.5F,
                color);
    fillTriangle({center.x - 5.0F * size, center.y + 3.5F * size},
                 {center.x + 5.0F * size, center.y + 3.5F * size},
                 {center.x, center.y + 9.0F * size}, color);
}

/**
 * @brief Dessine une tuile de la barre : fond, anneau actif et contenu (vignette ou icône).
 * @param tile Apparence animée de la tuile.
 * @param thumbnail Vignette de la pièce, ou nullptr pour une commande.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu du panneau, de 0 à 1.
 * @return Aucun (void).
 */
void drawTile(const tinytracks::ui::ToolbarTileView &tile, const Texture2D *thumbnail, float scale,
              double alpha) {
    namespace theme = tinytracks::ui::theme;
    using tinytracks::ui::ToolKind;
    const auto center = tile.bounds.center();
    const float zoom = static_cast<float>(tile.scale);
    const Vector2 middle{static_cast<float>(center.x), static_cast<float>(center.y - tile.lift)};
    const float side = static_cast<float>(tile.bounds.width) * zoom;
    const Rectangle rect = centeredRect(middle, side, side);
    const float radius = static_cast<float>(theme::kCornerRadius) * scale * zoom;
    if (tile.hovered || tile.active) {
        drawSoftShadow(rect, radius, scale * 0.7F, alpha);
    }
    const auto background = tile.active ? theme::kHoneyLight : theme::kCreamLight;
    fillRounded(rect, radius, toColor(background, alpha));
    if (tile.active) {
        const float ring = 3.0F * scale;
        DrawRectangleRoundedLinesEx(
            {rect.x + ring * 0.5F, rect.y + ring * 0.5F, rect.width - ring, rect.height - ring},
            std::min(1.0F, 2.0F * radius / side), 24, ring, toColor(theme::kHoney, alpha));
    }
    const float iconScale = scale * zoom;
    if (tile.kind == ToolKind::Piece) {
        if (thumbnail != nullptr) {
            const float inner = side * 0.86F;
            const auto width = static_cast<float>(thumbnail->width);
            const auto height = static_cast<float>(thumbnail->height);
            // Les RenderTexture sont stockées à l'envers : hauteur source négative.
            DrawTexturePro(*thumbnail, {0.0F, 0.0F, width, -height},
                           centeredRect(middle, inner, inner), {0.0F, 0.0F}, 0.0F,
                           toColor({255, 255, 255, 255}, alpha));
        }
        return;
    }
    if (tile.kind == ToolKind::Rotate) {
        drawRotateIcon(middle, iconScale, toColor(theme::kTextBrown, alpha));
        return;
    }
    if (tile.kind == ToolKind::Copy || tile.kind == ToolKind::Paste) {
        const auto ink = tile.enabled ? theme::kTextBrown : theme::kDisabled;
        if (tile.kind == ToolKind::Copy) {
            drawCopyIcon(middle, iconScale, toColor(ink, alpha), toColor(background, alpha));
        } else {
            drawPasteIcon(middle, iconScale, toColor(ink, alpha), toColor(background, alpha));
        }
        return;
    }
    const auto ink = !tile.enabled  ? theme::kDisabled
                     : tile.hovered ? theme::kRose
                                    : theme::kTextBrown;
    drawTrashIcon(middle, iconScale, toColor(ink, alpha), toColor(background, alpha));
}

/**
 * @brief Dessine l'info-bulle traduite sous l'élément survolé, avec sa pointe.
 * @param frame Image contenant la vue de la barre et le texte traduit.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawTooltip(const tinytracks::rendering::RenderFrame &frame, const Font &font) {
    namespace theme = tinytracks::ui::theme;
    const auto &view = frame.toolbar;
    if (view.tooltipAlpha <= 0.0 || frame.tooltip.empty()) {
        return;
    }
    const auto scale = static_cast<float>(view.layout.scale);
    const double alpha = view.tooltipAlpha;
    const std::string text(frame.tooltip);
    const float fontSize = std::round(static_cast<float>(theme::kTooltipTextSize) * scale);
    const Vector2 measured = MeasureTextEx(font, text.c_str(), fontSize, 0.0F);
    const float padX = 12.0F * scale;
    const float padY = 6.0F * scale;
    const float tip = 7.0F * scale;
    const float width = measured.x + 2.0F * padX;
    const float height = measured.y + 2.0F * padY;
    const auto anchorX = static_cast<float>(view.tooltipAnchor.x);
    const auto anchorY = static_cast<float>(view.tooltipAnchor.y + view.tooltipOffset);
    const float margin = 4.0F * scale;
    const float right = std::max(margin, static_cast<float>(GetScreenWidth()) - width - margin);
    const float x = std::clamp(anchorX - width * 0.5F, margin, right);
    const Rectangle bubble{std::round(x), std::round(anchorY + tip), std::round(width),
                           std::round(height)};
    const float radius = 10.0F * scale;
    drawSoftShadow(bubble, radius, scale * 0.8F, alpha);
    const Color fill = toColor(theme::kCreamLight, alpha);
    fillRounded(bubble, radius, fill);
    fillTriangle({anchorX, anchorY + 0.5F}, {anchorX - tip, bubble.y + 1.0F},
                 {anchorX + tip, bubble.y + 1.0F}, fill);
    DrawTextEx(font, text.c_str(), {bubble.x + padX, std::round(bubble.y + padY)}, fontSize, 0.0F,
               toColor(theme::kTextBrown, alpha));
}

/**
 * @brief Dessine le panneau dépliable, ses tuiles et le bouton rond par-dessus.
 * @param frame Image contenant la vue de la barre et les identifiants des pièces.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @return Aucun (void).
 */
void drawToolbar(const tinytracks::rendering::RenderFrame &frame,
                 const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails) {
    namespace theme = tinytracks::ui::theme;
    const auto &view = frame.toolbar;
    const auto &layout = view.layout;
    if (!layout.visible) {
        return;
    }
    const auto scale = static_cast<float>(layout.scale);
    if (view.panelAlpha > 0.0) {
        const Rectangle panel = toRaylib(view.panel);
        // Pilule : l'extrémité gauche est concentrique au bouton rond.
        const float radius = panel.height * 0.5F;
        drawSoftShadow(panel, radius, scale, view.panelAlpha);
        fillRounded(panel, radius, toColor(theme::kCream, view.panelAlpha));
    }
    if (view.contentAlpha > 0.0) {
        // Découpe horizontale seulement : une tuile grossie peut dépasser en hauteur.
        BeginScissorMode(static_cast<int>(view.panel.x), 0,
                         static_cast<int>(std::ceil(view.panel.width)), GetScreenHeight());
        for (const auto &bounds : {layout.separator, layout.clipboardSeparator}) {
            const Rectangle separator = toRaylib(bounds);
            fillRounded(separator, separator.width * 0.5F,
                        toColor(theme::kWood, view.contentAlpha * 0.7));
        }
        // Les tuiles survolées sont dessinées en dernier pour passer au-dessus de leurs voisines.
        for (const bool front : {false, true}) {
            for (std::size_t index = 0; index < view.tiles.size(); ++index) {
                const auto &tile = view.tiles[index];
                const bool raised = tile.hovered || tile.scale > 1.001;
                if (raised != front) {
                    continue;
                }
                const Texture2D *thumbnail = nullptr;
                if (index < frame.pieceModels.size()) {
                    const auto found = thumbnails.find(frame.pieceModels[index]);
                    if (found != thumbnails.end()) {
                        thumbnail = &found->second.texture;
                    }
                }
                drawTile(tile, thumbnail, scale, view.contentAlpha);
            }
        }
        EndScissorMode();
    }
    const Vector2 center{static_cast<float>(layout.buttonCenter.x),
                         static_cast<float>(layout.buttonCenter.y)};
    const float buttonScale = static_cast<float>(view.buttonScale);
    const float radius = static_cast<float>(layout.buttonRadius) * buttonScale;
    drawSoftCircleShadow(center, radius, scale, 1.0);
    DrawCircleV(center, radius, toColor(view.open ? theme::kSageDark : theme::kSage));
    drawRailIcon(center, scale * buttonScale, toColor(theme::kCreamLight));
}

/** @brief Cadrage d'une vignette : caméra orthographique ajustée à la boîte d'une pièce. */
struct ThumbnailShot {
    /** @brief Caméra orthographique dont fovy est la hauteur visible, en unités du monde. */
    Camera3D camera{};
};

/**
 * @brief Cadre une boîte englobante sous une caméra orthographique de trois-quarts.
 * @param box Boîte englobante du modèle, en unités du monde.
 * @param yaw Azimut de l'observateur autour de Y, en radians.
 * @param pitch Inclinaison de l'observateur au-dessus du sol, en radians.
 * @return Caméra centrée sur la projection de la boîte, avec une petite marge.
 */
ThumbnailShot frameBox(const BoundingBox &box, float yaw, float pitch) {
    const Vector3 toViewer{std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                           std::cos(pitch) * std::cos(yaw)};
    const Vector3 forward = Vector3Negate(toViewer);
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, {0.0F, 1.0F, 0.0F}));
    const Vector3 up = Vector3CrossProduct(right, forward);
    const Vector3 middle = Vector3Scale(Vector3Add(box.min, box.max), 0.5F);
    // Étendue de la boîte projetée sur les axes de l'écran.
    float minU = 0.0F;
    float maxU = 0.0F;
    float minV = 0.0F;
    float maxV = 0.0F;
    for (int corner = 0; corner < 8; ++corner) {
        const Vector3 point{(corner & 1) != 0 ? box.max.x : box.min.x,
                            (corner & 2) != 0 ? box.max.y : box.min.y,
                            (corner & 4) != 0 ? box.max.z : box.min.z};
        const Vector3 offset = Vector3Subtract(point, middle);
        const float u = Vector3DotProduct(offset, right);
        const float v = Vector3DotProduct(offset, up);
        minU = std::min(minU, u);
        maxU = std::max(maxU, u);
        minV = std::min(minV, v);
        maxV = std::max(maxV, v);
    }
    const Vector3 target = Vector3Add(middle, Vector3Add(Vector3Scale(right, (minU + maxU) * 0.5F),
                                                         Vector3Scale(up, (minV + maxV) * 0.5F)));
    const float extent = std::max(0.01F, std::max(maxU - minU, maxV - minV) * 1.06F);
    return {Camera3D{Vector3Add(target, Vector3Scale(toViewer, 50.0F)), target, up, extent,
                     CAMERA_ORTHOGRAPHIC}};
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
            pieceIds_.push_back(piece.id);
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
    pieceIds_.clear();
}

/**
 * @brief Charge la police Fredoka de l'interface avec les glyphes français et anglais.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Vrai si la police est chargée et possède son atlas de glyphes.
 */
bool RaylibRenderer::loadFont(std::string_view applicationDirectory) {
    const auto path = std::filesystem::path(applicationDirectory) / "assets/fonts/fredoka.ttf";
    std::error_code fileError;
    if (!std::filesystem::is_regular_file(path, fileError)) {
        return false;
    }
    // ASCII, Latin-1 et Latin étendu A, plus la ponctuation typographique française usuelle.
    std::vector<int> codepoints;
    const auto addRange = [&codepoints](int first, int last) {
        for (int codepoint = first; codepoint <= last; ++codepoint) {
            codepoints.push_back(codepoint);
        }
    };
    addRange(0x20, 0x7E);
    addRange(0xA0, 0xFF);
    addRange(0x100, 0x17F);
    for (const int extra : {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x20AC}) {
        codepoints.push_back(extra);
    }
    constexpr int kAtlasSize = 64;
    font_ = LoadFontEx(path.string().c_str(), kAtlasSize, codepoints.data(),
                       static_cast<int>(codepoints.size()));
    if (font_.texture.id == 0 || font_.glyphCount <= 0 || font_.glyphs == nullptr) {
        UnloadFont(font_);
        font_ = {};
        return false;
    }
    SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
    fontReady_ = true;
    return true;
}

/**
 * @brief Rend une vignette 3D transparente de chaque pièce du catalogue chargée.
 * @param none Aucun paramètre.
 * @return Vrai si toutes les vignettes ont été créées.
 */
bool RaylibRenderer::renderThumbnails() {
    constexpr int kThumbnailSize = 256;
    // Inclinaison de trois-quarts assez haute pour distinguer courbes et aiguillages.
    constexpr float kPitch = 0.95F;
    // Décalage d'azimut appliqué au meilleur cadrage, en radians.
    constexpr float kYawOffset = 12.0F * DEG2RAD;
    for (const auto &id : pieceIds_) {
        const auto *resource = dynamic_cast<const RaylibModel *>(models_.get(id));
        if (resource == nullptr) {
            return false;
        }
        const Model &model = resource->model();
        const BoundingBox box = GetModelBoundingBox(model);
        // On cherche l'azimut qui remplit le mieux la vignette carrée (pièce dans l'axe de la
        // tuile), puis on le décale un peu pour une pose de trois-quarts plus vivante.
        float bestYaw = 0.0F;
        float bestSize = frameBox(box, 0.0F, kPitch).camera.fovy;
        for (int step = 1; step < 72; ++step) {
            const float yaw = static_cast<float>(step) * 2.5F * DEG2RAD;
            const float size = frameBox(box, yaw, kPitch).camera.fovy;
            if (size < bestSize * 0.999F) {
                bestYaw = yaw;
                bestSize = size;
            }
        }
        const Camera3D camera = frameBox(box, bestYaw + kYawOffset, kPitch).camera;
        const RenderTexture2D texture = LoadRenderTexture(kThumbnailSize, kThumbnailSize);
        if (!IsRenderTextureValid(texture)) {
            return false;
        }
        auto &stored = thumbnails_.emplace(id, texture).first->second;
        BeginTextureMode(stored);
        // Fond transparent teinté crème : le filtrage des bords tend vers le fond des tuiles.
        ClearBackground(toColor(ui::theme::kCreamLight, 0.0));
        BeginMode3D(camera);
        DrawModel(model, {0.0F, 0.0F, 0.0F}, 1.0F, WHITE);
        EndMode3D();
        EndTextureMode();
        GenTextureMipmaps(&stored.texture);
        SetTextureFilter(stored.texture, TEXTURE_FILTER_TRILINEAR);
    }
    return true;
}

/**
 * @brief Libère la police et les vignettes de l'interface ; à appeler avant CloseWindow.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::releaseInterface() noexcept {
    for (const auto &entry : thumbnails_) {
        UnloadRenderTexture(entry.second);
    }
    thumbnails_.clear();
    if (fontReady_) {
        UnloadFont(font_);
        font_ = {};
        fontReady_ = false;
    }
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
        if (!loadFont(GetApplicationDirectory())) {
            TraceLog(LOG_ERROR, "TinyTracks: police de l'interface indisponible");
            close();
            return false;
        }
        if (!renderThumbnails()) {
            TraceLog(LOG_ERROR, "TinyTracks: vignettes des pieces impossibles a creer");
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
        releaseInterface();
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
    raw.fine = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    raw.remove = IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE);
    const bool control = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    raw.copy = control && IsKeyPressed(KEY_C);
    raw.paste = control && IsKeyPressed(KEY_V);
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
    ClearBackground(toColor(ui::theme::kBackground));
    const auto *resource = prototypeReady_
                               ? dynamic_cast<const RaylibModel *>(models_.get("prototype.pastel"))
                               : nullptr;
    drawWorldScene(frame, resource ? &resource->model() : nullptr, models_);
    drawSelectionBox(frame);
    drawToolbar(frame, thumbnails_);
    if (fontReady_) {
        drawTooltip(frame, font_);
    }
    EndDrawing();
}

} // namespace tinytracks::rendering
