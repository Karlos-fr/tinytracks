/**
 * @file raylib_renderer.cpp
 * @brief Dessine le plateau en rendu « jouet », la barre d'outils animée, ses vignettes et le
 *        compteur de vitesse.
 */
#include "raylib_renderer.hpp"

#include "core/project_info.hpp"
#include "platform/common/keyboard_bindings.hpp"
#include "railway/bridges.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/supports.hpp"
#include "rendering/shadow_fit.hpp"
#include "rendering/weather_look.hpp"
#include "simulation/traffic.hpp"
#include "simulation/train.hpp"
#include "ui/theme.hpp"
#include "ui/tween.hpp"

#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
/** @brief Vrai sur les plateformes à GPU contraint (Android, Web) : qualité Moyenne par défaut. */
constexpr bool kConstrainedDevice = true;
#else
/** @brief Faux sur le bureau : qualité Haute par défaut. */
constexpr bool kConstrainedDevice = false;
#endif

/**
 * @brief Lit une variable d'environnement de développement.
 * @param name Nom de la variable.
 * @return Valeur, ou chaîne vide si la variable est absente.
 */
std::string environmentValue(const char *name) {
#ifdef _MSC_VER
    // MSVC déconseille getenv ; _dupenv_s alloue une copie à libérer.
    char *value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0 || value == nullptr) {
        return {};
    }
    std::string result(value);
    std::free(value);
    return result;
#else
    const char *value = std::getenv(name);
    return value != nullptr ? std::string(value) : std::string();
#endif
}

// La table neutre des codes de touche doit rester identique à l'énumération de Raylib.
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::A) == KEY_A);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Z) == KEY_Z);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Digit0) == KEY_ZERO);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Up) == KEY_UP);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Right) == KEY_RIGHT);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Delete) == KEY_DELETE);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::PageDown) ==
              KEY_PAGE_DOWN);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::F12) == KEY_F12);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Grave) == KEY_GRAVE);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Escape) == KEY_ESCAPE);
static_assert(tinytracks::platform::raylibKeyCode(tinytracks::settings::Key::Alt) == KEY_LEFT_ALT);
static_assert(tinytracks::platform::kKeypadEnterCode == KEY_KP_ENTER);
static_assert(tinytracks::platform::kRightShiftCode == KEY_RIGHT_SHIFT);
static_assert(tinytracks::platform::kRightControlCode == KEY_RIGHT_CONTROL);
static_assert(tinytracks::platform::kRightAltCode == KEY_RIGHT_ALT);

/** @brief Vitesse de convergence du flou et de la grille vers leur cible, en s^-1. */
constexpr float kEasingRate = 6.0F;

/** @brief Opacité du halo miel additif des pièces sélectionnées, de 0 à 1. */
constexpr double kSelectionGlow = 0.22;

/** @brief Intensité maximale du halo sauge des rails que la commande pont changerait. */
constexpr double kBridgeHintGlow = 0.45;

/** @brief Intensité maximale de la lueur rose terre d'une pièce qui refuse une commande. */
constexpr double kRefusalGlow = 0.55;

/** @brief Force du flou de maquette pendant la construction, pour un aperçu lisible. */
constexpr float kBuildingTiltStrength = 0.4F;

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
 * @brief Compose la transformation de DrawModelEx : échelle, rotation autour de Y, translation.
 * @param position Position de l'origine du modèle, en unités du monde.
 * @param angleDegrees Rotation autour de Y, en degrés (convention Raylib).
 * @param scale Échelle selon chaque axe.
 * @return Matrice du monde à appliquer après model.transform.
 */
Matrix placement(Vector3 position, float angleDegrees, Vector3 scale) noexcept {
    return MatrixMultiply(MatrixMultiply(MatrixScale(scale.x, scale.y, scale.z),
                                         MatrixRotateY(angleDegrees * DEG2RAD)),
                          MatrixTranslate(position.x, position.y, position.z));
}

/**
 * @brief Choisit le modèle à dessiner pour une pièce : statique, ou aiguillage posé entre ses
 *        deux positions.
 * @param frame Image contenant la pose des aiguillages.
 * @param models Cache des modèles statiques (voie directe sous l'identifiant du type, voie
 *        déviée sous l'identifiant suivi de kDivergingModelSuffix).
 * @param animator Copies de travail des aiguillages, posées à la demande.
 * @param rail Pièce à dessiner.
 * @param posed Vrai pour une pièce posée ou soulevée dont l'état est connu ; faux pour un aperçu
 *        ou un fantôme de collage, toujours en voie directe.
 * @return Modèle valable jusqu'au prochain appel, ou nullptr si le type n'est pas chargé.
 */
const Model *railModel(const tinytracks::rendering::RenderFrame &frame,
                       const tinytracks::rendering::ResourceCache &models,
                       tinytracks::rendering::TurnoutAnimator &animator,
                       const tinytracks::railway::PlacedRail &rail, bool posed) {
    using tinytracks::rendering::RaylibModel;
    constexpr double kRestTolerance{1e-4};
    const auto *resource = dynamic_cast<const RaylibModel *>(models.get(rail.type.value));
    if (resource == nullptr) {
        return nullptr;
    }
    if (!posed) {
        return &resource->model();
    }
    const auto view =
        std::ranges::find(frame.turnouts, rail.id, &tinytracks::rendering::TurnoutView::rail);
    if (view == frame.turnouts.end() || view->blend <= kRestTolerance) {
        return &resource->model();
    }
    if (view->blend < 1.0 - kRestTolerance) {
        if (const Model *animated = animator.pose(rail.type.value, view->blend)) {
            return animated;
        }
    }
    // Voie déviée au repos, ou repli sans animation : la pose statique la plus proche.
    if (view->blend >= 0.5) {
        const auto *diverging = dynamic_cast<const RaylibModel *>(models.get(
            rail.type.value + std::string(tinytracks::rendering::kDivergingModelSuffix)));
        if (diverging != nullptr) {
            return &diverging->model();
        }
    }
    return &resource->model();
}

/**
 * @brief Donne le modèle de travée ou de panneau d'un rail ponté.
 * @param bridges Modèles du pont du style actif.
 * @param deck Rail ponté, son gabarit et ses ports d'about.
 * @return Modèle à dessiner avec la pose du rail, ou nullptr s'il manque.
 */
const Model *deckModel(const tinytracks::rendering::BridgeModels &bridges,
                       const tinytracks::railway::BridgeDeck &deck) {
    const auto kind = static_cast<std::size_t>(deck.kind);
    const auto panel = static_cast<std::size_t>(
        tinytracks::railway::trussPanel(deck.entryAbutment, deck.exitAbutment));
    return kind < bridges.decks.size() && panel < bridges.decks[kind].size()
               ? bridges.decks[kind][panel]
               : nullptr;
}

/**
 * @brief Dessine les instances ferroviaires, leurs travées de pont, leurs rebonds de pose et
 *        l'aperçu animé.
 *
 * La travée (ou le panneau à treillis) d'un rail ponté se pose exactement avec la pose du rail :
 * elle suit ses rebonds, secousses, clins d'œil et sa surbrillance de sélection.
 * @param frame Image contenant instances, sélection, rebonds, secousses et aperçu.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @param bridges Modèles du pont du style actif.
 * @return Aucun (void).
 */
void drawRails(const tinytracks::rendering::RenderFrame &frame,
               const tinytracks::rendering::ResourceCache &models,
               tinytracks::rendering::TurnoutAnimator &animator,
               tinytracks::rendering::ToyPipeline &painter,
               const tinytracks::rendering::BridgeModels &bridges) {
    using tinytracks::rendering::DrawStyle;
    // Travée de chaque rail, par index dans frame.rails (les travées sont dans l'ordre de la
    // liste, mais l'index est vérifié contre l'identifiant).
    std::vector<const Model *> decks(frame.rails.size(), nullptr);
    for (const auto &deck : frame.bridgeDecks) {
        if (deck.rail < frame.rails.size() && frame.rails[deck.rail].id == deck.id) {
            decks[deck.rail] = deckModel(bridges, deck);
        }
    }
    // Dessine un modèle au pivot (x, z), tourné de angleDegrees et mis à l'échelle autour du
    // centre (centerX, centerZ) : le modèle a son origine au pivot, d'où le décalage du pivot.
    // Sa hauteur est l'altitude de sa pose, en plaques converties en unités de monde. Une rampe
    // est inclinée dans son propre modèle (haut des rails sur le profil linéaire de sa route,
    // port bas au pivot) : elle est dessinée sans rotation supplémentaire.
    // Un aiguillage posé est dessiné à la pose de son mécanisme ; l'aperçu reste en voie directe.
    const auto drawRail = [&frame, &models, &animator, &painter](
                              const tinytracks::railway::PlacedRail &rail, Color tint,
                              float angleDegrees, double x, double z, double scale, double centerX,
                              double centerZ, DrawStyle style, bool posed = true) {
        const Model *model = railModel(frame, models, animator, rail, posed);
        if (model == nullptr) {
            return;
        }
        const Vector3 position{
            static_cast<float>(centerX + (x - centerX) * scale),
            static_cast<float>(tinytracks::railway::plateHeight(rail.pose.altitude)),
            static_cast<float>(centerZ + (z - centerZ) * scale)};
        const auto factor = static_cast<float>(scale);
        painter.drawModel(*model, placement(position, angleDegrees, {factor, factor, factor}), tint,
                          style);
    };
    // Rail et éventuelle travée, avec la même transformation.
    const auto drawDressed =
        [&drawRail, &painter](const tinytracks::railway::PlacedRail &rail, const Model *deck,
                              Color tint, float angleDegrees, double x, double z, double scale,
                              double centerX, double centerZ, DrawStyle style) {
            drawRail(rail, tint, angleDegrees, x, z, scale, centerX, centerZ, style);
            if (deck == nullptr) {
                return;
            }
            const Vector3 position{
                static_cast<float>(centerX + (x - centerX) * scale),
                static_cast<float>(tinytracks::railway::plateHeight(rail.pose.altitude)),
                static_cast<float>(centerZ + (z - centerZ) * scale)};
            const auto factor = static_cast<float>(scale);
            painter.drawModel(*deck, placement(position, angleDegrees, {factor, factor, factor}),
                              tint, style);
        };
    namespace theme = tinytracks::ui::theme;
    // Pulsation lente et légère : le miel de la sélection respire vers le miel pâle.
    const double wave = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * theme::kSelectionPulseHz *
                                             frame.animationSeconds);
    const Color selected =
        mixColor(theme::kHoney, theme::kHoneyLight, theme::kSelectionPulseAmount * wave);
    for (std::size_t railIndex = 0; railIndex < frame.rails.size(); ++railIndex) {
        const auto &rail = frame.rails[railIndex];
        const Model *deck = decks[railIndex];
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
            // additive miel, sans éclairage, qui illumine la pièce (une teinte multiplicative ne
            // peut qu'assombrir).
            const double scale = 1.0 + theme::kWinkScale * wink->amount;
            drawDressed(rail, deck, chosen ? selected : WHITE, angle, x, z, scale, wink->centerX,
                        wink->centerZ, DrawStyle::GroundLit);
            BeginBlendMode(BLEND_ADDITIVE);
            drawDressed(rail, deck, toColor(theme::kHoney, theme::kWinkGlow * wink->amount), angle,
                        x, z, scale, wink->centerX, wink->centerZ, DrawStyle::Flat);
            EndBlendMode();
            continue;
        }
        const double scale = bouncing ? pulse->scale : 1.0;
        const double centerX = bouncing ? pulse->centerX : x;
        const double centerZ = bouncing ? pulse->centerZ : z;
        // Un seul halo additif par pièce, par priorité : rose terre d'un refus qui s'éteint avec
        // la secousse, sauge des rails que la commande pont ou viaduc changerait, miel pulsant
        // de la sélection (la seule teinte multiplicative la rendrait brun foncé sous
        // l'éclairage stylisé). Sous un halo rose ou sauge, la pièce garde sa couleur propre.
        const bool hinted =
            std::ranges::find(frame.bridgeHints, rail.id) != frame.bridgeHints.end();
        const double refusal = shake != frame.shakes.end() ? shake->glow : 0.0;
        const bool honey = chosen && !hinted && refusal <= 0.0;
        drawDressed(rail, deck, honey ? selected : WHITE, angle, x, z, scale, centerX, centerZ,
                    DrawStyle::GroundLit);
        std::optional<Color> halo;
        if (refusal > 0.0) {
            halo = toColor(theme::kRose, kRefusalGlow * refusal);
        } else if (hinted) {
            halo = toColor(theme::kSage, kBridgeHintGlow * (0.6 + 0.4 * wave));
        } else if (chosen) {
            halo = toColor(theme::kHoney, kSelectionGlow * (0.6 + 0.4 * wave));
        }
        if (halo) {
            BeginBlendMode(BLEND_ADDITIVE);
            drawDressed(rail, deck, *halo, angle, x, z, scale, centerX, centerZ, DrawStyle::Flat);
            EndBlendMode();
        }
    }
    if (frame.preview) {
        // Teintes douces de la palette : sauge si la pose est possible, rose terre sinon. La
        // position, l'angle et l'échelle affichés sont animés par la session. L'aperçu est
        // éclairé mais ne projette pas d'ombre, pour rester léger.
        drawRail(*frame.preview,
                 frame.previewAllowed ? toColor(tinytracks::ui::theme::kSage, 0.75)
                                      : toColor(tinytracks::ui::theme::kRose, 0.75),
                 -static_cast<float>(frame.previewAngle * 180.0 / std::numbers::pi), frame.previewX,
                 frame.previewZ, frame.previewScale, frame.previewX + frame.previewCenterOffsetX,
                 frame.previewZ + frame.previewCenterOffsetZ, DrawStyle::LitNoCast, false);
    }
}

/**
 * @brief Dessine la pile d'un support : chaque élément à sa base, tourné selon le cap de la voie.
 *
 * Les éléments ont leur origine au milieu de l'axe de la voie, au bas de l'élément, et suivent
 * la voie le long de Z : le cap se dessine donc comme celui d'un rail (angle Raylib -cap).
 * @param elements Modèles des six éléments du style actif, dans l'ordre de SupportElement ;
 *        un élément absent (nullptr) n'est pas dessiné.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @param height Hauteur du dessus du support, en plaques.
 * @param x Abscisse du centre du support, en unités du monde.
 * @param z Ordonnée Z du centre du support, en unités du monde.
 * @param angleDegrees Rotation autour de Y, en degrés (convention Raylib).
 * @param scale Échelle uniforme (rebond de l'aperçu), 1 au repos.
 * @param tint Teinte multipliée à la couleur des modèles.
 * @param style Style de dessin de la passe.
 * @return Aucun (void).
 */
void drawSupportStack(std::span<const Model *const> elements,
                      tinytracks::rendering::ToyPipeline &painter,
                      tinytracks::railway::Plates height, double x, double z, float angleDegrees,
                      double scale, Color tint, tinytracks::rendering::DrawStyle style) {
    const auto factor = static_cast<float>(scale);
    for (const auto &layer : tinytracks::railway::composeSupport(height)) {
        const auto index = static_cast<std::size_t>(layer.element);
        const Model *model = index < elements.size() ? elements[index] : nullptr;
        if (model == nullptr) {
            continue;
        }
        const Vector3 position{
            static_cast<float>(x),
            static_cast<float>(tinytracks::railway::plateHeight(layer.base) * scale),
            static_cast<float>(z)};
        painter.drawModel(*model, placement(position, angleDegrees, {factor, factor, factor}), tint,
                          style);
    }
}

/**
 * @brief Dessine les supports automatiques du circuit, puis ceux de l'aperçu de pose.
 *
 * Les supports posés projettent une ombre comme les rails. Ceux de l'aperçu prennent sa teinte
 * (sauge ou rose terre) et suivent sa pose animée ; comme lui, ils ne projettent pas d'ombre et
 * ne sont pas dessinés dans la passe d'ombre.
 * @param frame Image contenant supports, aperçu et pose animée de l'aperçu.
 * @param elements Modèles des six éléments du style actif, dans l'ordre de SupportElement.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param shadowPass Vrai pendant la passe d'ombre.
 * @return Aucun (void).
 */
void drawSupports(const tinytracks::rendering::RenderFrame &frame,
                  std::span<const Model *const> elements,
                  tinytracks::rendering::ToyPipeline &painter, bool shadowPass) {
    using tinytracks::rendering::DrawStyle;
    constexpr double kStepDegrees = 360.0 / tinytracks::railway::kHeadingCount;
    if (std::ranges::all_of(elements, [](const Model *model) { return model == nullptr; })) {
        return;
    }
    for (const auto &site : frame.supports) {
        drawSupportStack(elements, painter, site.height, site.point.x, site.point.z,
                         -static_cast<float>(site.heading * kStepDegrees), 1.0, WHITE,
                         DrawStyle::GroundLit);
    }
    if (shadowPass || !frame.preview || frame.previewSupports.empty()) {
        return;
    }
    const Color tint = frame.previewAllowed ? toColor(tinytracks::ui::theme::kSage, 0.75)
                                            : toColor(tinytracks::ui::theme::kRose, 0.75);
    const double centerX = frame.previewX + frame.previewCenterOffsetX;
    const double centerZ = frame.previewZ + frame.previewCenterOffsetZ;
    const double c = std::cos(frame.previewAngle);
    const double s = std::sin(frame.previewAngle);
    for (const auto &site : frame.previewSupports) {
        // Même rotation que rotateRailPoint, d'angle continu : le support suit l'aperçu animé.
        const double x = frame.previewX + site.point.x * c - site.point.z * s;
        const double z = frame.previewZ + site.point.x * s + site.point.z * c;
        const double degrees =
            site.heading * kStepDegrees + frame.previewAngle * 180.0 / std::numbers::pi;
        drawSupportStack(elements, painter, site.height,
                         centerX + (x - centerX) * frame.previewScale,
                         centerZ + (z - centerZ) * frame.previewScale, -static_cast<float>(degrees),
                         frame.previewScale, tint, DrawStyle::LitNoCast);
    }
}

/**
 * @brief Dessine les piles et les extrémités des ports d'about des ponts.
 *
 * La pile est centrée sur le port, orientée selon son cap, pied au plateau ; ses éléments
 * suivent composePier(pierHeight(A)). L'extrémité en bois a son repère au port, pont vers -Z :
 * elle est tournée pour que son +Z local suive la tangente sortante du port (cap - 16).
 * Le treillis n'a pas d'extrémité (models.end est nul) : son montant incliné est dans le panneau.
 * @param frame Image contenant les ports d'about à habiller.
 * @param bridges Modèles du pont du style actif.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @return Aucun (void).
 */
void drawBridgeAbutments(const tinytracks::rendering::RenderFrame &frame,
                         const tinytracks::rendering::BridgeModels &bridges,
                         tinytracks::rendering::ToyPipeline &painter) {
    using tinytracks::rendering::DrawStyle;
    namespace railway = tinytracks::railway;
    constexpr double kStepDegrees = 360.0 / railway::kHeadingCount;
    for (const auto &abutment : frame.bridgeAbutments) {
        const auto x = static_cast<float>(abutment.point.x);
        const auto z = static_cast<float>(abutment.point.z);
        const auto pierAngle = -static_cast<float>(abutment.heading * kStepDegrees);
        for (const auto &layer : railway::composePier(railway::pierHeight(abutment.altitude))) {
            const auto index = static_cast<std::size_t>(layer.element);
            const Model *model = index < bridges.pier.size() ? bridges.pier[index] : nullptr;
            if (model == nullptr) {
                continue;
            }
            const Vector3 position{x, static_cast<float>(railway::plateHeight(layer.base)), z};
            painter.drawModel(*model, placement(position, pierAngle, {1.0F, 1.0F, 1.0F}), WHITE,
                              DrawStyle::GroundLit);
        }
        // Une pile intermédiaire (P6.K) porte le tablier continu : pas d'extrémité de pont.
        if (bridges.end != nullptr && !abutment.intermediate) {
            const unsigned turn =
                (abutment.heading + railway::kHeadingCount / 2) % railway::kHeadingCount;
            const Vector3 position{x, static_cast<float>(railway::plateHeight(abutment.altitude)),
                                   z};
            painter.drawModel(
                *bridges.end,
                placement(position, -static_cast<float>(turn * kStepDegrees), {1.0F, 1.0F, 1.0F}),
                WHITE, DrawStyle::GroundLit);
        }
    }
}

/**
 * @brief Dessine une passe des pièces en main, soulevées et agrandies autour de leur centre.
 * @param frame Image contenant les pièces soulevées, leur hauteur et leur échelle.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param tint Teinte multipliée à la couleur de base des modèles.
 * @param style Éclairée sans ombre portée, ou plate pour une passe additive.
 * @param bridges Modèles du pont du style actif, pour les travées du groupe en main.
 * @return Aucun (void).
 */
void drawLiftedPass(const tinytracks::rendering::RenderFrame &frame,
                    const tinytracks::rendering::ResourceCache &models,
                    tinytracks::rendering::TurnoutAnimator &animator,
                    tinytracks::rendering::ToyPipeline &painter, Color tint,
                    tinytracks::rendering::DrawStyle style,
                    const tinytracks::rendering::BridgeModels &bridges) {
    const double scale = frame.liftScale;
    for (std::size_t liftedIndex = 0; liftedIndex < frame.liftedRails.size(); ++liftedIndex) {
        const auto &lifted = frame.liftedRails[liftedIndex];
        // Un aiguillage déplacé garde sa position ; le fantôme d'un collage part en voie directe.
        const Model *model = railModel(frame, models, animator, lifted.rail, !frame.liftGhost);
        if (model == nullptr) {
            continue;
        }
        // Un groupe déplacé garde son altitude : le soulèvement s'y ajoute.
        const Vector3 position{
            static_cast<float>(frame.liftCenterX + (lifted.x - frame.liftCenterX) * scale),
            static_cast<float>(frame.liftHeight +
                               tinytracks::railway::plateHeight(lifted.rail.pose.altitude)),
            static_cast<float>(frame.liftCenterZ + (lifted.z - frame.liftCenterZ) * scale)};
        const auto factor = static_cast<float>(scale);
        const auto transform =
            placement(position, -static_cast<float>(lifted.angle * 180.0 / std::numbers::pi),
                      {factor, factor, factor});
        painter.drawModel(*model, transform, tint, style);
        // Travée d'un rail ponté du groupe : ses ports d'about sont ceux du groupe seul.
        const auto deck = std::ranges::find(frame.liftedDecks, liftedIndex,
                                            &tinytracks::railway::BridgeDeck::rail);
        if (deck != frame.liftedDecks.end()) {
            if (const Model *dress = deckModel(bridges, *deck)) {
                painter.drawModel(*dress, transform, tint, style);
            }
        }
    }
}

/**
 * @brief Dessine le groupe soulevé : ombre douce au sol puis pièces au-dessus, légèrement
 *        agrandies autour du centre du groupe.
 * @param frame Image contenant les pièces soulevées et leur hauteur.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param bridges Modèles du pont du style actif, pour les travées du groupe en main.
 * @return Aucun (void).
 */
void drawLiftedRails(const tinytracks::rendering::RenderFrame &frame,
                     const tinytracks::rendering::ResourceCache &models,
                     tinytracks::rendering::TurnoutAnimator &animator,
                     tinytracks::rendering::ToyPipeline &painter,
                     const tinytracks::rendering::BridgeModels &bridges) {
    namespace theme = tinytracks::ui::theme;
    using tinytracks::rendering::DrawStyle;
    if (frame.liftedRails.empty()) {
        return;
    }
    const double scale = frame.liftScale;
    const double strength = std::clamp(frame.liftHeight / theme::kLiftHeight, 0.0, 1.0);
    // Ombre : le modèle aplati au ras du sol, teinté d'un brun translucide. Une première couche
    // plus large et plus pâle adoucit son bord. Elle marque la hauteur du groupe en main, qui ne
    // projette pas d'ombre dans la carte du soleil.
    // Le sol et la grille sont dessinés en lot différé alors que DrawMesh dessine aussitôt :
    // sans vidage préalable, l'ombre se mélangerait à la couleur de fond au lieu du sol. L'ombre
    // n'écrit pas la profondeur, pour ne masquer ni le sol ni ses propres couches.
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    constexpr std::array<double, 2> kShadowSpread{1.045, 1.0};
    constexpr std::array<double, 2> kShadowWeight{0.45, 0.75};
    for (std::size_t layer = 0; layer < kShadowSpread.size(); ++layer) {
        // Noir translucide : la teinte multiplie la couleur du modèle, seule l'opacité compte.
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
            painter.drawModel(
                resource->model(),
                placement(position, -static_cast<float>(lifted.angle * 180.0 / std::numbers::pi),
                          {factor, 0.01F, factor}),
                shadow, DrawStyle::Flat);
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
    drawLiftedPass(frame, models, animator, painter, tint, DrawStyle::LitNoCast, bridges);
    // Un fantôme reçoit une seconde passe additive de sa teinte : il paraît clair et léger au
    // lieu d'assombrir le bois des traverses.
    if (frame.liftGhost) {
        BeginBlendMode(BLEND_ADDITIVE);
        drawLiftedPass(frame, models, animator, painter,
                       toColor(frame.liftAllowed ? theme::kSage : theme::kRose, theme::kGhostGlow),
                       DrawStyle::Flat, bridges);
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
        const auto discBase = static_cast<float>(hint.y);
        drawGroundDisc(hint.x, hint.z, discBase + 0.05F, radius * 1.55F,
                       toColor(theme::kHoney, alpha * 0.3));
        drawGroundDisc(hint.x, hint.z, discBase + 0.055F, radius, toColor(theme::kHoney, alpha));
        if (hint.magnet) {
            drawGroundDisc(hint.x, hint.z, discBase + 0.06F, radius * 0.45F,
                           toColor(theme::kCreamLight, 0.85));
        }
    }
    // Leviers d'aiguillage : anneau miel au survol, rose terre lors d'un refus. L'anneau entoure
    // le boîtier sans le recouvrir.
    for (const auto &turnout : frame.turnouts) {
        const double amount = std::max(turnout.hover, turnout.refusal);
        if (amount <= 0.0) {
            continue;
        }
        const auto cue = turnout.refusal > 0.0 ? mixColor(theme::kHoney, theme::kRose,
                                                          std::min(1.0, turnout.refusal * 2.0))
                                               : toColor(theme::kHoney);
        const double breathe = 1.0 + 0.06 * wave * turnout.hover;
        const auto radius = static_cast<float>(theme::kLeverCueRadius * breathe);
        const Vector3 center{static_cast<float>(turnout.leverX),
                             static_cast<float>(turnout.leverY) + 0.07F,
                             static_cast<float>(turnout.leverZ)};
        const Color ring{cue.r, cue.g, cue.b,
                         static_cast<unsigned char>(std::lround(230.0 * amount))};
        for (int line = 0; line < 4; ++line) {
            DrawCircle3D(center, radius - 0.011F * static_cast<float>(line), {1.0F, 0.0F, 0.0F},
                         90.0F, ring);
        }
        const Color halo{cue.r, cue.g, cue.b,
                         static_cast<unsigned char>(std::lround(70.0 * amount))};
        DrawCircle3D(center, radius + 0.03F, {1.0F, 0.0F, 0.0F}, 90.0F, halo);
        DrawCircle3D(center, radius + 0.045F, {1.0F, 0.0F, 0.0F}, 90.0F, halo);
    }
    for (const auto &pulse : frame.placementPulses) {
        if (!pulse.ring) {
            continue;
        }
        const double eased = 1.0 - (1.0 - pulse.progress) * (1.0 - pulse.progress);
        const auto radius = static_cast<float>(theme::kPlaceRingRadius * (0.3 + 0.7 * eased));
        const auto color = toColor(theme::kHoney, 0.9 * (1.0 - pulse.progress));
        const Vector3 center{static_cast<float>(pulse.ringX),
                             static_cast<float>(pulse.ringY) + 0.06F,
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
 * @brief Indique si une pièce de matériel roulant est une caisse (ni bogie ni essieu monté).
 * @param model Identifiant du modèle de la pièce.
 * @return Vrai pour une locomotive ou un wagon, qui reçoit une ombre de contact.
 */
bool isVehicleBody(std::string_view model) noexcept {
    return model != tinytracks::simulation::kBogieModelId &&
           model != tinytracks::simulation::kWheelsetModelId;
}

/**
 * @brief Dessine les pièces de matériel roulant : caisse, bogies et essieux montés.
 *
 * Le lacet suit la convention des rails : un cap a se dessine avec l'angle Raylib -a autour de Y.
 * Le tangage d'une pente précède le lacet. Le roulis est appliqué d'abord, autour de l'axe X local : la rotation Raylib d'angle -roulis
 * envoie le haut de la roue vers -Z, l'avant du modèle, donc la roue roule vers l'avant quand le
 * roulis croît.
 * @param frame Image contenant les pièces à dessiner.
 * @param models Cache contenant les modèles loco_diesel, bogie et wheelset.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @return Aucun (void).
 */
void drawRollingStock(const tinytracks::rendering::RenderFrame &frame,
                      const tinytracks::rendering::ResourceCache &models,
                      tinytracks::rendering::ToyPipeline &painter) {
    for (const auto &part : frame.rollingStock) {
        const auto *resource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(
            models.get(std::string(part.model)));
        if (resource == nullptr) {
            continue;
        }
        const float yawDegrees = -static_cast<float>(part.yaw * 180.0 / std::numbers::pi);
        // MatrixRotateX(+tangage) relève l'avant -Z du modèle : (0, 0, -1) devient
        // (0, sin p, -cos p), avant le lacet et la translation.
        const Matrix transform =
            MatrixMultiply(MatrixMultiply(MatrixRotateX(-static_cast<float>(part.roll)),
                                          MatrixRotateX(static_cast<float>(part.pitch))),
                           placement({static_cast<float>(part.x), static_cast<float>(part.y),
                                      static_cast<float>(part.z)},
                                     yawDegrees, {1.0F, 1.0F, 1.0F}));
        painter.drawModel(resource->model(), transform, WHITE,
                          tinytracks::rendering::DrawStyle::VehicleLit);
    }
}

/**
 * @brief Dessine les voitures : carrosserie teintée de la couleur de chaque voiture, puis ses
 *        détails sans teinte ; un modèle absent est ignoré.
 * @param frame Image contenant les voitures.
 * @param models Cache contenant les modèles des voitures.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @return Aucun (void).
 */
void drawCars(const tinytracks::rendering::RenderFrame &frame,
              const tinytracks::rendering::ResourceCache &models,
              tinytracks::rendering::ToyPipeline &painter) {
    for (const auto &car : frame.cars) {
        const float yawDegrees = -static_cast<float>(car.yaw * 180.0 / std::numbers::pi);
        const Matrix transform = placement({car.x, car.y, car.z}, yawDegrees, {1.0F, 1.0F, 1.0F});
        for (const auto &[id, tint] :
             {std::pair{car.body, Color{car.red, car.green, car.blue, 255}},
              std::pair{car.trim, WHITE}}) {
            const auto *resource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(
                models.get(std::string(id)));
            if (resource != nullptr) {
                painter.drawModel(resource->model(), transform, tint,
                                  tinytracks::rendering::DrawStyle::VehicleLit);
            }
        }
    }
}

/**
 * @brief Dessine les ampoules des guirlandes : une petite sphère colorée non éclairée, puis un
 *        halo additif dont l'éclat suit l'intensité de l'ampoule.
 *
 * Seule l'ampoule est dessinée ici ; son rayonnement est un halo doux (drawGlows) et la
 * lumière qu'elle projette est calculée par le shader.
 * @param frame Image contenant les ampoules.
 * @return Aucun (void).
 */
void drawGarlandBulbs(const tinytracks::rendering::RenderFrame &frame) {
    for (const auto &bulb : frame.bulbs) {
        DrawSphereEx({bulb.x, bulb.y, bulb.z}, bulb.radius * 0.8F, 6, 8,
                     Color{bulb.red, bulb.green, bulb.blue, 255});
    }
}

/**
 * @brief Dessine les lisses des passages à niveau : barreau à bandes rouges et blanches, tourné
 *        selon sa direction puis levé autour de son axe.
 * @param frame Image contenant les lisses.
 * @return Aucun (void).
 */
void drawCrossingBarriers(const tinytracks::rendering::RenderFrame &frame) {
    constexpr int kStripes = 7;
    constexpr float kThickness = 0.07F;
    for (const auto &barrier : frame.barriers) {
        const float stripe = barrier.length / static_cast<float>(kStripes);
        rlPushMatrix();
        rlTranslatef(barrier.x, barrier.y, barrier.z);
        rlRotatef(barrier.yawDegrees, 0.0F, 1.0F, 0.0F);
        // La lisse part vers -Z local ; une rotation positive autour de X la lève vers +Y.
        rlRotatef(barrier.raiseDegrees, 1.0F, 0.0F, 0.0F);
        for (int index = 0; index < kStripes; ++index) {
            const Color color =
                index % 2 == 0 ? Color{214, 38, 38, 255} : Color{245, 245, 240, 255};
            DrawCube({0.0F, 0.0F, -(static_cast<float>(index) + 0.5F) * stripe}, kThickness,
                     kThickness, stripe, color);
        }
        rlPopMatrix();
    }
}

/**
 * @brief Dessine les ampoules des lumières de nuit (P8.B2) : petites sphères colorées ; leur
 *        halo doux est dessiné par drawGlows et la lumière qu'elles projettent par le shader
 *        (localLightsFor). Une lumière de rayon nul (source invisible) n'est pas dessinée.
 * @param lights Lumières de l'image.
 * @param nightGlow Part de nuit de l'ambiance, de 0 à 1.
 * @return Aucun (void).
 */
void drawNightLights(std::span<const tinytracks::rendering::NightLight> lights, float nightGlow) {
    using tinytracks::rendering::nightLightLevel;
    std::vector<std::pair<const tinytracks::rendering::NightLight *, float>> lit;
    for (const auto &light : lights) {
        const float level = nightLightLevel(light, nightGlow);
        if (level > 0.02F && light.radius > 0.0F) {
            lit.emplace_back(&light, level);
        }
    }
    if (lit.empty()) {
        return;
    }
    const auto channel = [](std::uint8_t value, float level) {
        return static_cast<unsigned char>(static_cast<float>(value) * (0.35F + 0.65F * level));
    };
    for (const auto &[light, level] : lit) {
        const auto &rgb = light->color;
        DrawSphereEx(
            {static_cast<float>(light->position.x), static_cast<float>(light->position.y),
             static_cast<float>(light->position.z)},
            light->radius, 6, 8,
            Color{channel(rgb[0], level), channel(rgb[1], level), channel(rgb[2], level), 255});
    }
}

/**
 * @brief Dessine le rayonnement des ampoules : un halo doux, dégradé gaussien toujours tourné
 *        vers la caméra, en mélange additif, caché par les objets placés devant (profondeur
 *        lue, pas écrite). Plus large et plus vif la nuit.
 * @param frame Image contenant les ampoules des guirlandes et des feux.
 * @param lights Lumières de nuit de l'image (phares, feux, lanternes).
 * @param camera Caméra de la scène.
 * @param glow Texture du halo (dégradé radial blanc), ou texture vide : rien n'est dessiné.
 * @param night Part de nuit de l'ambiance, de 0 à 1.
 * @return Aucun (void).
 */
void drawGlows(const tinytracks::rendering::RenderFrame &frame,
               std::span<const tinytracks::rendering::NightLight> lights, const Camera3D &camera,
               const Texture2D &glow, float night) {
    if (glow.id == 0) {
        return;
    }
    night = std::clamp(night, 0.0F, 1.0F);
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    const float strength = 0.45F + 0.55F * night;
    for (const auto &bulb : frame.bulbs) {
        const float glowLevel = std::clamp(bulb.glow, 0.0F, 1.0F) * strength;
        if (glowLevel <= 0.01F) {
            continue;
        }
        DrawBillboard(
            camera, glow, {bulb.x, bulb.y, bulb.z}, bulb.radius * (7.0F + 5.0F * night),
            Color{bulb.red, bulb.green, bulb.blue, static_cast<unsigned char>(200.0F * glowLevel)});
    }
    for (const auto &light : lights) {
        const float level = tinytracks::rendering::nightLightLevel(light, night);
        if (level <= 0.02F || light.radius <= 0.0F) {
            continue;
        }
        const auto &rgb = light.color;
        DrawBillboard(
            camera, glow,
            {static_cast<float>(light.position.x), static_cast<float>(light.position.y),
             static_cast<float>(light.position.z)},
            light.radius * (8.0F + 6.0F * night),
            Color{rgb[0], rgb[1], rgb[2], static_cast<unsigned char>(210.0F * level * strength)});
    }
    EndBlendMode();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

/**
 * @brief Dessine la pluie et la neige qui tombent autour du point regardé (P8.B4) : gouttes en
 *        traits fins inclinés par le vent, clapotis en petits cercles qui s'élargissent au sol,
 *        flocons en petits disques doux ; testés en profondeur mais sans l'écrire, après les
 *        objets opaques.
 * @param frame Image donnant les intensités, le temps d'animation et la caméra.
 * @param camera Caméra de la scène.
 * @param flake Texture du flocon (dégradé radial blanc), ou texture vide : pas de neige.
 * @param night Part de nuit de l'ambiance, de 0 à 1 : la pluie est plus discrète la nuit.
 * @return Aucun (void).
 */
void drawWeather(const tinytracks::rendering::RenderFrame &frame, const Camera3D &camera,
                 const Texture2D &flake, float night) {
    namespace rendering = tinytracks::rendering;
    if (frame.rain <= 0.01F && frame.snow <= 0.01F) {
        return;
    }
    // Zone couverte proportionnelle au cadrage : la densité à l'écran reste semblable.
    const double halfWidth = std::clamp(frame.camera.verticalSize * 0.8, 6.0, 40.0);
    const rendering::FallArea area{
        {frame.camera.target.x, 0.0, frame.camera.target.z}, halfWidth, frame.windX, frame.windZ};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    if (frame.rain > 0.01F) {
        // Pluie : traînées fines et inclinées par le vent, plus pâles vers la queue ; chaque goutte
        // a sa vitesse, sa longueur et sa transparence. La nuit, elles se voient moins.
        const float base = std::clamp(170.0F - 80.0F * night, 0.0F, 255.0F);
        for (const auto &drop : rendering::rainDrops(frame.rain, frame.animationSeconds, area)) {
            const Vector3 motion = Vector3Normalize({frame.windX, -drop.speed, frame.windZ});
            const Vector3 top{static_cast<float>(drop.position.x),
                              static_cast<float>(drop.position.y),
                              static_cast<float>(drop.position.z)};
            const Vector3 middle = Vector3Add(top, Vector3Scale(motion, drop.size * 0.55F));
            const Vector3 head = Vector3Add(top, Vector3Scale(motion, drop.size));
            const auto alpha = static_cast<unsigned char>(base * drop.alpha);
            DrawLine3D(top, middle, Color{190, 202, 220, static_cast<unsigned char>(alpha / 3)});
            DrawLine3D(middle, head, Color{206, 216, 232, alpha});
        }
        // Clapotis : un anneau qui s'élargit et s'efface, et trois gouttelettes qui rejaillissent
        // en cloche, juste au-dessus de la chaussée des routes (0,06) et du marquage.
        for (const auto &splash :
             rendering::rainSplashes(frame.rain, frame.animationSeconds, area)) {
            const float age = std::clamp(splash.age, 0.0F, 1.0F);
            // Anneau discret qui s'estompe vite : on devine l'impact sans voir des bulles.
            const float fade = (1.0F - age) * (1.0F - age);
            const auto ring = static_cast<unsigned char>(base * 0.55F * fade);
            const Vector3 at{static_cast<float>(splash.position.x),
                             static_cast<float>(splash.position.y) + 0.075F,
                             static_cast<float>(splash.position.z)};
            DrawCircle3D(at, 0.02F + 0.11F * age, {1.0F, 0.0F, 0.0F}, 90.0F,
                         Color{214, 224, 238, ring});
            if (flake.id == 0 || age > 0.7F) {
                continue;
            }
            for (int droplet = 0; droplet < 3; ++droplet) {
                const float angle = splash.seed * 6.2832F + static_cast<float>(droplet) * 2.094F;
                const float reach = 0.16F * age;
                const float hop = 0.5F * age * (1.0F - age / 0.7F);
                DrawBillboard(
                    camera, flake,
                    {at.x + reach * std::cos(angle), at.y + hop, at.z + reach * std::sin(angle)},
                    0.05F, Color{226, 234, 246, ring});
            }
        }
    }
    if (frame.snow > 0.01F && flake.id != 0) {
        // Neige : flocons doux de tailles variées, les petits plus nombreux, chacun son opacité.
        const float level = 235.0F - 60.0F * night;
        for (const auto &flakePosition :
             rendering::snowFlakes(frame.snow, frame.animationSeconds, area)) {
            DrawBillboard(
                camera, flake,
                {static_cast<float>(flakePosition.position.x),
                 static_cast<float>(flakePosition.position.y),
                 static_cast<float>(flakePosition.position.z)},
                flakePosition.size * 2.6F,
                Color{255, 255, 255, static_cast<unsigned char>(level * flakePosition.alpha)});
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

/**
 * @brief Rassemble les lumières de l'image : feux du train d'après les boîtes des caisses, feux
 *        des voitures et lanternes des lampadaires.
 * @param frame Image contenant le matériel roulant, les voitures et les lampadaires.
 * @param bodyBounds Boîtes englobantes locales des caisses, indexées par identifiant de modèle.
 * @return Lumières de l'image.
 */
std::vector<tinytracks::rendering::NightLight>
collectNightLights(const tinytracks::rendering::RenderFrame &frame,
                   const std::map<std::string, BoundingBox, std::less<>> &bodyBounds) {
    namespace rendering = tinytracks::rendering;
    std::vector<rendering::VehicleBody> bodies;
    for (const auto &part : frame.rollingStock) {
        const auto bounds = bodyBounds.find(part.model);
        if (!isVehicleBody(part.model) || bounds == bodyBounds.end()) {
            continue;
        }
        const BoundingBox &box = bounds->second;
        bodies.push_back({{part.x, part.y, part.z},
                          part.yaw,
                          {box.min.x, box.max.x, box.min.y, box.max.y, box.min.z, box.max.z},
                          part.model == tinytracks::simulation::kLocomotiveModelId});
    }
    auto lights = rendering::trainLights(bodies);
    std::vector<rendering::CarLamps> cars;
    for (const auto &car : frame.cars) {
        cars.push_back(
            {{car.x, car.y, car.z}, car.yaw, car.length, car.tall, car.braking, car.indicator});
    }
    const auto carLamps = rendering::carLights(cars);
    lights.insert(lights.end(), carLamps.begin(), carLamps.end());
    lights.insert(lights.end(), frame.lamps.begin(), frame.lamps.end());
    return lights;
}

/**
 * @brief Calcule les ombres de contact des caisses les plus proches de la cible de la caméra.
 * @param frame Image contenant le matériel roulant.
 * @param bodyBounds Boîtes englobantes locales des caisses, indexées par identifiant de modèle.
 * @param target Cible de la caméra, pour choisir les caisses visibles en priorité.
 * @return Au plus kMaxContactShadows empreintes, de la plus proche à la plus lointaine.
 */
std::vector<tinytracks::rendering::ContactShadow>
collectContactShadows(const tinytracks::rendering::RenderFrame &frame,
                      const std::map<std::string, BoundingBox, std::less<>> &bodyBounds,
                      Vector3 target) {
    std::vector<std::pair<float, tinytracks::rendering::ContactShadow>> found;
    for (const auto &part : frame.rollingStock) {
        const auto bounds = bodyBounds.find(part.model);
        if (!isVehicleBody(part.model) || bounds == bodyBounds.end()) {
            continue;
        }
        const BoundingBox &box = bounds->second;
        // Le cap suit la convention des rails : avant = (sin cap, -cos cap) dans le plan X/Z.
        tinytracks::rendering::ContactShadow contact;
        contact.centerX = static_cast<float>(part.x);
        contact.centerZ = static_cast<float>(part.z);
        contact.baseY = static_cast<float>(part.y);
        contact.forwardX = static_cast<float>(std::sin(part.yaw));
        contact.forwardZ = static_cast<float>(-std::cos(part.yaw));
        contact.halfLength = (box.max.z - box.min.z) * 0.5F * 0.94F;
        contact.halfWidth = (box.max.x - box.min.x) * 0.5F * 0.92F;
        const float dx = contact.centerX - target.x;
        const float dz = contact.centerZ - target.z;
        found.emplace_back(dx * dx + dz * dz, contact);
    }
    std::ranges::sort(found, {}, &std::pair<float, tinytracks::rendering::ContactShadow>::first);
    std::vector<tinytracks::rendering::ContactShadow> result;
    for (const auto &entry : found) {
        if (result.size() == tinytracks::rendering::kMaxContactShadows) {
            break;
        }
        result.push_back(entry.second);
    }
    return result;
}

/**
 * @brief Dessine la grille légère du plateau, affichée seulement en construction.
 * @param halfExtent Demi-côté du plateau, en unités du monde.
 * @param alpha Opacité de la grille, de 0 (cachée) à 1.
 * @return Aucun (void).
 */
void drawConstructionGrid(double halfExtent, float alpha) {
    if (alpha <= 0.01F || halfExtent <= 0.0) {
        return;
    }
    namespace theme = tinytracks::ui::theme;
    constexpr float kSpacing = 2.0F;
    constexpr float kHeight = 0.004F;
    const auto half = static_cast<float>(halfExtent);
    const int lines = static_cast<int>(std::floor(half / kSpacing));
    const Color color = toColor(theme::kCreamLight, 0.32 * static_cast<double>(alpha));
    rlBegin(RL_LINES);
    rlColor4ub(color.r, color.g, color.b, color.a);
    for (int index = -lines; index <= lines; ++index) {
        const float offset = static_cast<float>(index) * kSpacing;
        rlVertex3f(offset, kHeight, -half);
        rlVertex3f(offset, kHeight, half);
        rlVertex3f(-half, kHeight, offset);
        rlVertex3f(half, kHeight, offset);
    }
    rlEnd();
}

/**
 * @brief Dessine le contenu 3D du plateau jouable ou du diorama, sans ouvrir le mode 3D.
 *
 * Appelée deux fois par image avec la chaîne « jouet » : passe d'ombre (projeteurs seulement,
 * sans les repères dessinés en lot) puis passe de scène.
 * @param frame Données de l'image.
 * @param prototype Modèle GPU optionnel du décor de référence.
 * @param models Cache des modèles ferroviaires indexés par leur type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine les modèles.
 * @param shadowPass Vrai pendant la passe d'ombre.
 * @param gridAlpha Opacité de la grille de construction, de 0 à 1.
 * @param supportElements Modèles des éléments de support du style actif, dans l'ordre de
 *        SupportElement ; vide ou nul si les supports ne sont pas disponibles.
 * @param bridges Modèles du pont du style actif (travées, extrémités et piles).
 * @return Aucun (void).
 */
void drawWorldContent(const tinytracks::rendering::RenderFrame &frame, const Model *prototype,
                      const tinytracks::rendering::ResourceCache &models,
                      tinytracks::rendering::TurnoutAnimator &animator,
                      tinytracks::rendering::ToyPipeline &painter, bool shadowPass, float gridAlpha,
                      std::span<const Model *const> supportElements,
                      const tinytracks::rendering::BridgeModels &bridges) {
    // Sauge du plateau provisoire : sous le soleil doré et l'étalonnage chaud, une base un peu
    // plus froide restitue à l'écran la teinte d'avant P5.A au lieu d'un vert-jaune délavé.
    const bool lit = painter.ready();
    const Color boardColor = lit ? Color{164, 190, 162, 255} : Color{184, 202, 158, 255};
    if (frame.scene == tinytracks::rendering::SceneKind::Board) {
        if (!shadowPass) {
            const float side = static_cast<float>(frame.boardHalfExtent * 2.0);
            if (lit) {
                painter.drawGroundPlane({0.0F, -0.03F, 0.0F}, side, side, boardColor);
            } else {
                DrawPlane({0.0F, -0.03F, 0.0F}, {side, side}, boardColor);
            }
            drawConstructionGrid(frame.boardHalfExtent, lit ? gridAlpha : 1.0F);
        }
        drawRails(frame, models, animator, painter, bridges);
        drawSupports(frame, supportElements, painter, shadowPass);
        drawBridgeAbutments(frame, bridges, painter);
        if (!shadowPass) {
            drawLiftedRails(frame, models, animator, painter, bridges);
            drawPlacementCues(frame);
        }
        drawRollingStock(frame, models, painter);
        drawCars(frame, models, painter);
        if (!shadowPass) {
            drawCrossingBarriers(frame);
            drawGarlandBulbs(frame);
        }
    } else {
        if (!shadowPass) {
            if (lit) {
                painter.drawBox({0.0F, -0.22F, 0.0F}, {9.0F, 0.44F, 6.0F}, boardColor);
            } else {
                DrawCube({0.0F, -0.22F, 0.0F}, 9.0F, 0.44F, 6.0F, boardColor);
            }
        }
        if (prototype != nullptr) {
            painter.drawModel(*prototype, MatrixIdentity(), WHITE,
                              tinytracks::rendering::DrawStyle::GroundLit);
        } else if (!shadowPass) {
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
    if (frame.selectedGround && !shadowPass) {
        // Le marqueur flotte juste au-dessus du point touché : au sol, ou sur une voie en hauteur.
        auto marker = toRaylib(*frame.selectedGround);
        marker.y += 0.035F;
        DrawCircle3D(marker, 0.24F, {1.0F, 0.0F, 0.0F}, 90.0F, ORANGE);
    }
}

/**
 * @brief Construit la caméra orthographique Raylib de l'image.
 * @param frame Données de caméra de l'image.
 * @return Caméra 3D orthographique.
 */
Camera3D sceneCamera(const tinytracks::rendering::RenderFrame &frame) noexcept {
    return {toRaylib(frame.camera.position),
            toRaylib(frame.camera.target),
            {0.0F, 1.0F, 0.0F},
            static_cast<float>(frame.camera.verticalSize),
            CAMERA_ORTHOGRAPHIC};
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
 * @brief Dessine l'icône Pont / viaduc : une poutre en treillis trapézoïdale sur son tablier,
 *        portée par deux piles.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawBridgeIcon(Vector2 center, float size, Color color) {
    const float bar = 2.4F * size;
    const auto at = [center, size](float x, float y) {
        return Vector2{center.x + x * size, center.y + y * size};
    };
    // Tablier et deux piles trapues.
    fillRounded(centeredRect(at(0.0F, 4.0F), 32.0F * size, 3.6F * size), 1.6F * size, color);
    for (const float side : {-10.0F, 10.0F}) {
        fillRounded(centeredRect(at(side, 10.5F), 4.6F * size, 10.0F * size), 1.4F * size, color);
    }
    // Treillis : montants inclinés, membrure haute et V de Warren.
    const std::array<Vector2, 7> nodes{at(-15.0F, 3.0F), at(-8.0F, -8.0F), at(-4.0F, 3.0F),
                                       at(0.0F, -8.0F),  at(4.0F, 3.0F),   at(8.0F, -8.0F),
                                       at(15.0F, 3.0F)};
    for (std::size_t index = 0; index + 1 < nodes.size(); ++index) {
        DrawLineEx(nodes[index], nodes[index + 1], bar, color);
    }
    DrawLineEx(nodes[1], nodes[5], bar, color);
    for (const auto &node : nodes) {
        DrawCircleV(node, bar * 0.5F, color);
    }
}

/**
 * @brief Dessine l'icône Voitures : une petite voiture de profil, habitacle et deux roues.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond de la tuile, pour les vitres et les moyeux.
 * @return Aucun (void).
 */
void drawCarIcon(Vector2 center, float size, Color color, Color background) {
    const auto at = [center, size](float x, float y) {
        return Vector2{center.x + x * size, center.y + y * size};
    };
    fillRounded(centeredRect(at(0.0F, 2.5F), 30.0F * size, 9.0F * size), 3.5F * size, color);
    fillRounded(centeredRect(at(-1.0F, -4.0F), 17.0F * size, 8.0F * size), 3.0F * size, color);
    fillRounded(centeredRect(at(-1.0F, -3.5F), 12.5F * size, 4.6F * size), 1.6F * size, background);
    for (const float side : {-8.5F, 8.5F}) {
        DrawCircleV(at(side, 7.5F), 4.4F * size, color);
        DrawCircleV(at(side, 7.5F), 1.8F * size, background);
    }
}

/**
 * @brief Dessine l'icône Annuler ou Rétablir : un arc en demi-cercle terminé par une pointe,
 *        à gauche pour revenir en arrière, à droite pour aller de l'avant.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param forward Vrai pour Rétablir (pointe à droite), faux pour Annuler (pointe à gauche).
 * @return Aucun (void).
 */
void drawHistoryIcon(Vector2 center, float size, Color color, bool forward) {
    const Vector2 hub{center.x, center.y + 3.0F * size};
    const float radius = 8.5F * size;
    const float thickness = 2.6F * size;
    // Demi-cercle supérieur (les angles de Raylib croissent vers le bas de l'écran).
    DrawRing(hub, radius - thickness * 0.5F, radius + thickness * 0.5F, 180.0F, 360.0F, 24, color);
    const float side = forward ? 1.0F : -1.0F;
    // Pointe à l'extrémité choisie, tournée vers le bas ; l'autre bout reçoit un arrondi.
    const Vector2 tip{hub.x + side * radius, hub.y};
    fillTriangle({tip.x - 5.0F * size, tip.y - 0.5F * size},
                 {tip.x + 5.0F * size, tip.y - 0.5F * size}, {tip.x, tip.y + 6.5F * size}, color);
    DrawCircleV({hub.x - side * radius, hub.y}, thickness * 0.5F, color);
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
    if (tile.kind == ToolKind::Bridge) {
        drawBridgeIcon(middle, iconScale,
                       toColor(tile.enabled ? theme::kTextBrown : theme::kDisabled, alpha));
        return;
    }
    if (tile.kind == ToolKind::Car) {
        drawCarIcon(middle, iconScale, toColor(theme::kTextBrown, alpha),
                    toColor(background, alpha));
        return;
    }
    if (tile.kind == ToolKind::Undo || tile.kind == ToolKind::Redo) {
        drawHistoryIcon(middle, iconScale,
                        toColor(tile.enabled ? theme::kTextBrown : theme::kDisabled, alpha),
                        tile.kind == ToolKind::Redo);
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
    const float margin = 4.0F * scale;
    const float radius = 10.0F * scale;
    const Color fill = toColor(theme::kCreamLight, alpha);
    if (view.tooltipBeside) {
        // Bulle à droite d'une variante du menu déroulant, pointe vers la gauche.
        const auto anchorX = static_cast<float>(view.tooltipAnchor.x + view.tooltipOffset);
        const auto anchorY = static_cast<float>(view.tooltipAnchor.y);
        const float bottom =
            std::max(margin, static_cast<float>(GetScreenHeight()) - height - margin);
        const float y = std::clamp(anchorY - height * 0.5F, margin, bottom);
        const Rectangle bubble{std::round(anchorX + tip), std::round(y), std::round(width),
                               std::round(height)};
        drawSoftShadow(bubble, radius, scale * 0.8F, alpha);
        fillRounded(bubble, radius, fill);
        fillTriangle({anchorX + 0.5F, anchorY}, {bubble.x + 1.0F, anchorY + tip},
                     {bubble.x + 1.0F, anchorY - tip}, fill);
        DrawTextEx(font, text.c_str(), {bubble.x + padX, std::round(bubble.y + padY)}, fontSize,
                   0.0F, toColor(theme::kTextBrown, alpha));
        return;
    }
    const auto anchorX = static_cast<float>(view.tooltipAnchor.x);
    const auto anchorY = static_cast<float>(view.tooltipAnchor.y + view.tooltipOffset);
    const float right = std::max(margin, static_cast<float>(GetScreenWidth()) - width - margin);
    const float x = std::clamp(anchorX - width * 0.5F, margin, right);
    const Rectangle bubble{std::round(x), std::round(anchorY + tip), std::round(width),
                           std::round(height)};
    drawSoftShadow(bubble, radius, scale * 0.8F, alpha);
    fillRounded(bubble, radius, fill);
    fillTriangle({anchorX, anchorY + 0.5F}, {anchorX - tip, bubble.y + 1.0F},
                 {anchorX + tip, bubble.y + 1.0F}, fill);
    DrawTextEx(font, text.c_str(), {bubble.x + padX, std::round(bubble.y + padY)}, fontSize, 0.0F,
               toColor(theme::kTextBrown, alpha));
}

/**
 * @brief Recherche la vignette d'une pièce de la palette.
 * @param frame Image contenant les identifiants catalogue des pièces.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param piece Index de la pièce dans la palette.
 * @return Texture non propriétaire, ou nullptr si la pièce ou sa vignette manquent.
 */
const Texture2D *
pieceThumbnail(const tinytracks::rendering::RenderFrame &frame,
               const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
               std::size_t piece) {
    if (piece >= frame.pieceModels.size()) {
        return nullptr;
    }
    const auto found = thumbnails.find(frame.pieceModels[piece]);
    return found == thumbnails.end() ? nullptr : &found->second.texture;
}

/**
 * @brief Dessine l'étiquette de rayon d'une pièce groupée, en pastille en bas à droite de sa
 *        tuile.
 * @param text Étiquette traduite ; rien n'est dessiné si elle est vide.
 * @param tile Rectangle de la tuile à son échelle animée.
 * @param scale Échelle de l'interface multipliée par celle de la tuile.
 * @param font Police de l'interface.
 * @param alpha Opacité, de 0 à 1.
 * @return Aucun (void).
 */
void drawBadge(std::string_view text, Rectangle tile, float scale, const Font &font, double alpha) {
    namespace theme = tinytracks::ui::theme;
    if (text.empty() || alpha <= 0.0) {
        return;
    }
    const std::string label(text);
    const float size =
        std::max(1.0F, std::round(static_cast<float>(theme::kBadgeTextSize) * scale));
    const Vector2 measured = MeasureTextEx(font, label.c_str(), size, 0.0F);
    const float padX = 4.0F * scale;
    const float padY = 1.0F * scale;
    const float inset = 3.0F * scale;
    const Rectangle pill{std::round(tile.x + tile.width - inset - measured.x - 2.0F * padX),
                         std::round(tile.y + tile.height - inset - measured.y - 2.0F * padY),
                         std::round(measured.x + 2.0F * padX),
                         std::round(measured.y + 2.0F * padY)};
    fillRounded(pill, pill.height * 0.5F, toColor(theme::kSageDark, alpha));
    DrawTextEx(font, label.c_str(), {pill.x + padX, pill.y + padY}, size, 0.0F,
               toColor(theme::kCreamLight, alpha));
}

/**
 * @brief Dessine le chevron centré sous une tuile de groupe, qui pivote vers le haut à
 *        l'ouverture du menu.
 * @param tile Rectangle de la tuile à son échelle animée.
 * @param turn Rotation de 0 (pointe en bas) à 1 (pointe en haut), dépassement compris.
 * @param scale Échelle de l'interface multipliée par celle de la tuile.
 * @param alpha Opacité, de 0 à 1.
 * @return Aucun (void).
 */
void drawChevron(Rectangle tile, double turn, float scale, double alpha) {
    namespace theme = tinytracks::ui::theme;
    // Sous la tuile, dans la marge du panneau : la vignette ne le masque jamais.
    const Vector2 center{tile.x + tile.width * 0.5F, tile.y + tile.height + 4.0F * scale};
    const float half = 3.5F * scale;
    const auto angle = static_cast<float>(turn * std::numbers::pi);
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    // Triangle pointe en bas tourné autour de son centre (sens trigonométrique écran).
    const auto rotate = [&](float x, float y) {
        return Vector2{center.x + x * cosine - y * sine, center.y + x * sine + y * cosine};
    };
    fillTriangle(rotate(-half, -half * 0.5F), rotate(half, -half * 0.5F), rotate(0.0F, half * 0.7F),
                 toColor(theme::kSageDark, alpha));
}

/**
 * @brief Dessine le menu déroulant du groupe ouvert : panneau qui s'allonge sous sa tuile et
 *        variantes qui tombent en cascade.
 * @param frame Image contenant la vue de la barre, les pièces et leurs étiquettes.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawFlyout(const tinytracks::rendering::RenderFrame &frame,
                const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
                const Font &font) {
    namespace theme = tinytracks::ui::theme;
    const auto &flyout = frame.toolbar.flyout;
    if (flyout.alpha <= 0.0 || flyout.count == 0 || flyout.panel.height <= 0.0) {
        return;
    }
    const auto scale = static_cast<float>(frame.toolbar.layout.scale);
    const Rectangle panel = toRaylib(flyout.panel);
    const float radius = static_cast<float>(theme::kCornerRadius + theme::kFlyoutPadding) * scale;
    drawSoftShadow(panel, std::min(radius, panel.height * 0.5F), scale, flyout.alpha);
    fillRounded(panel, std::min(radius, panel.height * 0.5F), toColor(theme::kCream, flyout.alpha));
    // Découpe au panneau, élargie pour laisser respirer une tuile grossie par le survol.
    const float spill = 6.0F * scale;
    BeginScissorMode(static_cast<int>(panel.x - spill), static_cast<int>(panel.y - spill),
                     static_cast<int>(std::ceil(panel.width + 2.0F * spill)),
                     static_cast<int>(std::ceil(panel.height + 2.0F * spill)));
    for (const bool front : {false, true}) {
        for (std::size_t index = 0; index < flyout.count; ++index) {
            const auto &item = flyout.items[index];
            const bool raised = item.hovered || item.scale > 1.001;
            if (raised != front || item.alpha <= 0.0) {
                continue;
            }
            tinytracks::ui::ToolbarTileView tile{};
            tile.bounds = item.bounds;
            tile.scale = item.scale;
            tile.lift = item.lift;
            tile.hovered = item.hovered;
            tile.active = item.active;
            tile.piece = item.piece;
            const double alpha = flyout.alpha * item.alpha;
            drawTile(tile, pieceThumbnail(frame, thumbnails, item.piece), scale, alpha);
            const auto center = item.bounds.center();
            const auto side = static_cast<float>(item.bounds.width * item.scale);
            const Rectangle rect = centeredRect(
                {static_cast<float>(center.x), static_cast<float>(center.y - item.lift)}, side,
                side);
            if (item.piece < frame.pieceBadges.size()) {
                drawBadge(frame.pieceBadges[item.piece], rect,
                          scale * static_cast<float>(item.scale), font, alpha);
            }
        }
    }
    EndScissorMode();
}

/**
 * @brief Dessine le panneau dépliable, ses tuiles, son menu déroulant et le bouton rond
 *        par-dessus.
 * @param frame Image contenant la vue de la barre, les identifiants et étiquettes des pièces.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param font Police de l'interface, pour les étiquettes de rayon.
 * @return Aucun (void).
 */
void drawToolbar(const tinytracks::rendering::RenderFrame &frame,
                 const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
                 const Font &font) {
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
                const bool piece = tile.kind == tinytracks::ui::ToolKind::Piece;
                drawTile(tile, piece ? pieceThumbnail(frame, thumbnails, tile.piece) : nullptr,
                         scale, view.contentAlpha);
                if (tile.group) {
                    const auto center = tile.bounds.center();
                    const auto side = static_cast<float>(tile.bounds.width * tile.scale);
                    const Rectangle rect = centeredRect(
                        {static_cast<float>(center.x), static_cast<float>(center.y - tile.lift)},
                        side, side);
                    const float zoom = scale * static_cast<float>(tile.scale);
                    if (tile.piece < frame.pieceBadges.size()) {
                        drawBadge(frame.pieceBadges[tile.piece], rect, zoom, font,
                                  view.contentAlpha);
                    }
                    drawChevron(rect, tile.chevron, zoom, view.contentAlpha);
                }
            }
        }
        EndScissorMode();
    }
    drawFlyout(frame, thumbnails, font);
    const Vector2 center{static_cast<float>(layout.buttonCenter.x),
                         static_cast<float>(layout.buttonCenter.y)};
    const float buttonScale = static_cast<float>(view.buttonScale);
    const float radius = static_cast<float>(layout.buttonRadius) * buttonScale;
    drawSoftCircleShadow(center, radius, scale, 1.0);
    DrawCircleV(center, radius, toColor(view.open ? theme::kSageDark : theme::kSage));
    drawRailIcon(center, scale * buttonScale, toColor(theme::kCreamLight));
}

/** @brief Alignement horizontal d'un libellé dans sa case. */
enum class TextAlign : std::uint8_t {
    /** @brief Aligné à gauche de la case. */
    Left,
    /** @brief Centré dans la case. */
    Center,
};

/**
 * @brief Arrondit une taille de texte de référence à l'échelle de l'interface.
 * @param reference Taille à l'échelle 1, en pixels logiques.
 * @param scale Échelle de l'interface.
 * @return Taille entière en pixels, au moins 1.
 */
float uiTextSize(double reference, float scale) noexcept {
    return std::max(1.0F, std::round(static_cast<float>(reference) * scale));
}

/**
 * @brief Agrandit ou réduit un rectangle d'interface autour de son centre.
 * @param bounds Rectangle au repos, en pixels logiques.
 * @param scale Facteur d'échelle animé (1 au repos).
 * @return Rectangle Raylib mis à l'échelle.
 */
Rectangle scaledAround(tinytracks::ui::Rect bounds, double scale) noexcept {
    const auto center = bounds.center();
    return centeredRect({static_cast<float>(center.x), static_cast<float>(center.y)},
                        static_cast<float>(bounds.width * scale),
                        static_cast<float>(bounds.height * scale));
}

/**
 * @brief Dessine un libellé sur une ligne, réduit si nécessaire pour tenir dans sa case.
 * @param font Police de l'interface.
 * @param text Texte UTF-8 à dessiner ; rien n'est dessiné s'il est vide.
 * @param box Case qui contient le texte, centré verticalement.
 * @param size Taille souhaitée, en pixels.
 * @param minSize Taille minimale acceptée avant débordement.
 * @param color Couleur du texte.
 * @param align Alignement horizontal dans la case.
 * @return Aucun (void).
 */
void drawFittedText(const Font &font, const std::string &text, Rectangle box, float size,
                    float minSize, Color color, TextAlign align) {
    if (text.empty() || color.a == 0) {
        return;
    }
    float fitted = size;
    Vector2 measured = MeasureTextEx(font, text.c_str(), fitted, 0.0F);
    while (measured.x > box.width && fitted > minSize) {
        fitted = std::max(minSize, fitted - 1.0F);
        measured = MeasureTextEx(font, text.c_str(), fitted, 0.0F);
    }
    const float x = align == TextAlign::Center ? box.x + (box.width - measured.x) * 0.5F : box.x;
    const float y = box.y + (box.height - measured.y) * 0.5F;
    DrawTextEx(font, text.c_str(), {std::round(x), std::round(y)}, fitted, 0.0F, color);
}

/**
 * @brief Dessine un message sur une ou deux lignes centrées, coupé entre deux mots.
 * @param font Police de l'interface.
 * @param text Texte UTF-8 du message.
 * @param box Zone du message.
 * @param size Taille souhaitée, en pixels.
 * @param color Couleur du texte.
 * @return Aucun (void).
 */
void drawWrappedText(const Font &font, const std::string &text, Rectangle box, float size,
                     Color color) {
    if (text.empty() || color.a == 0) {
        return;
    }
    if (MeasureTextEx(font, text.c_str(), size, 0.0F).x <= box.width) {
        drawFittedText(font, text, box, size, size, color, TextAlign::Center);
        return;
    }
    // Coupure à l'espace le plus proche du milieu : deux lignes de longueurs voisines.
    const std::size_t middle = text.size() / 2;
    std::size_t cut = std::string::npos;
    for (std::size_t offset = 0; offset < middle; ++offset) {
        if (text[middle + offset] == ' ') {
            cut = middle + offset;
            break;
        }
        if (text[middle - offset] == ' ') {
            cut = middle - offset;
            break;
        }
    }
    if (cut == std::string::npos) {
        drawFittedText(font, text, box, size, size * 0.6F, color, TextAlign::Center);
        return;
    }
    const float lineSize = std::max(1.0F, std::round(size * 0.9F));
    const float half = box.height * 0.5F;
    drawFittedText(font, text.substr(0, cut), {box.x, box.y, box.width, half}, lineSize,
                   lineSize * 0.7F, color, TextAlign::Center);
    drawFittedText(font, text.substr(cut + 1), {box.x, box.y + half, box.width, half}, lineSize,
                   lineSize * 0.7F, color, TextAlign::Center);
}

/**
 * @brief Dessine une icône de section ou d'onglet du menu Options, trait épais aux bouts ronds.
 * @param section Section illustrée (Keys : touche de clavier).
 * @param center Centre de l'icône, en pixels.
 * @param size Côté de l'icône, en pixels.
 * @param ink Couleur du trait.
 * @return Aucun (void).
 */
void drawOptionsIcon(tinytracks::ui::OptionsSection section, Vector2 center, float size,
                     Color ink) {
    using tinytracks::ui::OptionsSection;
    const float r = size * 0.5F;
    const float line = std::max(1.5F, size * 0.11F);
    const auto stroke = [&](Vector2 from, Vector2 to) {
        DrawLineEx(from, to, line, ink);
        DrawCircleV(from, line * 0.5F, ink);
        DrawCircleV(to, line * 0.5F, ink);
    };
    const auto ring = [&](Vector2 at, float radius) {
        DrawRing(at, radius - line * 0.5F, radius + line * 0.5F, 0.0F, 360.0F, 36, ink);
    };
    switch (section) {
    case OptionsSection::Language: {
        // Globe : cercle, méridien en ellipse, équateur et deux parallèles.
        ring(center, r * 0.82F);
        DrawEllipseLines(static_cast<int>(center.x), static_cast<int>(center.y), r * 0.36F,
                         r * 0.82F, ink);
        DrawEllipseLines(static_cast<int>(center.x), static_cast<int>(center.y), r * 0.37F,
                         r * 0.83F, ink);
        stroke({center.x - r * 0.8F, center.y}, {center.x + r * 0.8F, center.y});
        stroke({center.x - r * 0.62F, center.y - r * 0.42F},
               {center.x + r * 0.62F, center.y - r * 0.42F});
        stroke({center.x - r * 0.62F, center.y + r * 0.42F},
               {center.x + r * 0.62F, center.y + r * 0.42F});
        break;
    }
    case OptionsSection::Circuit:
        // Bout de voie : deux rails et trois traverses.
        for (const float dy : {-0.5F, 0.0F, 0.5F}) {
            stroke({center.x - r * 0.75F, center.y + dy * r * 1.2F},
                   {center.x + r * 0.75F, center.y + dy * r * 1.2F});
        }
        stroke({center.x - r * 0.4F, center.y - r * 0.85F},
               {center.x - r * 0.4F, center.y + r * 0.85F});
        stroke({center.x + r * 0.4F, center.y - r * 0.85F},
               {center.x + r * 0.4F, center.y + r * 0.85F});
        break;
    case OptionsSection::Ambience:
        // Soleil : disque et huit rayons.
        DrawCircleV(center, r * 0.4F, ink);
        for (int ray = 0; ray < 8; ++ray) {
            const float angle = static_cast<float>(ray) * std::numbers::pi_v<float> / 4.0F;
            const Vector2 dir{std::cos(angle), std::sin(angle)};
            stroke({center.x + dir.x * r * 0.62F, center.y + dir.y * r * 0.62F},
                   {center.x + dir.x * r * 0.88F, center.y + dir.y * r * 0.88F});
        }
        break;
    case OptionsSection::DayLength:
        // Horloge : cadran et deux aiguilles.
        ring(center, r * 0.82F);
        stroke(center, {center.x, center.y - r * 0.52F});
        stroke(center, {center.x + r * 0.38F, center.y + r * 0.12F});
        break;
    case OptionsSection::Weather:
        // Nuage : trois bosses sur une base arrondie.
        DrawCircleV({center.x - r * 0.38F, center.y + r * 0.12F}, r * 0.36F, ink);
        DrawCircleV({center.x + r * 0.05F, center.y - r * 0.18F}, r * 0.48F, ink);
        DrawCircleV({center.x + r * 0.45F, center.y + r * 0.14F}, r * 0.34F, ink);
        DrawRectangleRounded({center.x - r * 0.72F, center.y + r * 0.05F, r * 1.48F, r * 0.44F},
                             1.0F, 12, ink);
        break;
    case OptionsSection::Quality: {
        // Étincelles : une grande étoile à quatre branches et une petite.
        const auto sparkle = [&](Vector2 at, float radius) {
            DrawTriangle({at.x, at.y - radius}, {at.x - radius * 0.28F, at.y},
                         {at.x + radius * 0.28F, at.y}, ink);
            DrawTriangle({at.x - radius * 0.28F, at.y}, {at.x, at.y + radius},
                         {at.x + radius * 0.28F, at.y}, ink);
            DrawTriangle({at.x - radius, at.y}, {at.x, at.y + radius * 0.28F},
                         {at.x, at.y - radius * 0.28F}, ink);
            DrawTriangle({at.x, at.y - radius * 0.28F}, {at.x, at.y + radius * 0.28F},
                         {at.x + radius, at.y}, ink);
        };
        sparkle({center.x - r * 0.15F, center.y + r * 0.1F}, r * 0.75F);
        sparkle({center.x + r * 0.55F, center.y - r * 0.55F}, r * 0.32F);
        break;
    }
    case OptionsSection::Structures:
        // Pont : tablier et arche.
        stroke({center.x - r * 0.85F, center.y - r * 0.3F},
               {center.x + r * 0.85F, center.y - r * 0.3F});
        DrawRing({center.x, center.y + r * 0.55F}, r * 0.55F - line * 0.5F, r * 0.55F + line * 0.5F,
                 180.0F, 360.0F, 24, ink);
        stroke({center.x - r * 0.85F, center.y - r * 0.3F},
               {center.x - r * 0.85F, center.y + r * 0.6F});
        stroke({center.x + r * 0.85F, center.y - r * 0.3F},
               {center.x + r * 0.85F, center.y + r * 0.6F});
        break;
    case OptionsSection::DepthBlur:
        // Objectif : bague, lentille et reflet.
        ring(center, r * 0.82F);
        DrawCircleV(center, r * 0.42F, ink);
        DrawCircleV({center.x - r * 0.14F, center.y - r * 0.14F}, r * 0.12F,
                    Color{255, 251, 244, ink.a});
        break;
    case OptionsSection::Keys:
        // Touche de clavier : cabochon arrondi et sa lettre.
        DrawRectangleRoundedLinesEx({center.x - r * 0.8F, center.y - r * 0.7F, r * 1.6F, r * 1.4F},
                                    0.4F, 12, line, ink);
        stroke({center.x - r * 0.3F, center.y + r * 0.2F},
               {center.x + r * 0.3F, center.y + r * 0.2F});
        break;
    }
}

/**
 * @brief Donne la couleur du médaillon de l'icône d'une section.
 * @param section Section illustrée.
 * @return Couleur du thème, chaude ou fraîche selon le sujet.
 */
tinytracks::ui::theme::Rgba optionsIconTint(tinytracks::ui::OptionsSection section) noexcept {
    namespace theme = tinytracks::ui::theme;
    using tinytracks::ui::OptionsSection;
    switch (section) {
    case OptionsSection::Language:
        return theme::kSage;
    case OptionsSection::Circuit:
        return theme::kWood;
    case OptionsSection::Ambience:
        return theme::kHoney;
    case OptionsSection::DayLength:
        return theme::kRose;
    case OptionsSection::Weather:
        return theme::kSky;
    case OptionsSection::Quality:
        return theme::kBrass;
    case OptionsSection::Structures:
        return theme::kBrick;
    case OptionsSection::DepthBlur:
        return theme::kSageDark;
    case OptionsSection::Keys:
        break;
    }
    return theme::kSage;
}

/**
 * @brief Dessine l'anneau de focus clavier autour d'un élément du menu.
 * @param rect Élément mis à l'échelle.
 * @param radius Rayon des coins de l'élément, en pixels.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @return Aucun (void).
 */
void drawFocusRing(Rectangle rect, float radius, float scale, double alpha) {
    namespace theme = tinytracks::ui::theme;
    const float gap = 3.0F * scale;
    const Rectangle ring{rect.x - gap, rect.y - gap, rect.width + 2.0F * gap,
                         rect.height + 2.0F * gap};
    const float shortest = std::min(ring.width, ring.height);
    DrawRectangleRoundedLinesEx(ring, std::min(1.0F, 2.0F * (radius + gap) / shortest), 24,
                                2.0F * scale, toColor(theme::kSageDark, alpha));
}

/**
 * @brief Dessine une pastille de choix (langue, ambiance, qualité) du menu Options.
 * @param item Apparence animée de la pastille.
 * @param label Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawOptionsChip(const tinytracks::ui::OptionsItemView &item, const std::string &label,
                     const Font &font, float scale, double alpha, bool keyboardFocus) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    if (item.hovered || item.selected) {
        drawSoftShadow(rect, radius, scale * 0.6F, alpha * (item.selected ? 0.8 : 0.6));
    }
    const auto fill = item.selected  ? theme::kHoneyLight
                      : item.hovered ? theme::kCreamLight
                                     : theme::kCream;
    fillRounded(rect, radius, toColor(fill, alpha));
    const float shortest = std::min(rect.width, rect.height);
    if (item.selected) {
        const float ring = 2.5F * scale;
        DrawRectangleRoundedLinesEx(
            {rect.x + ring * 0.5F, rect.y + ring * 0.5F, rect.width - ring, rect.height - ring},
            1.0F, 24, ring, toColor(theme::kHoney, alpha));
    } else {
        DrawRectangleRoundedLinesEx(rect, std::min(1.0F, 2.0F * radius / shortest), 24,
                                    1.5F * scale, toColor(theme::kWood, alpha * 0.55));
    }
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 8.0F * scale;
    drawFittedText(font, label, {rect.x + pad, rect.y, rect.width - 2.0F * pad, rect.height},
                   uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
                   uiTextSize(theme::kOptionsMinTextSize, scale), toColor(theme::kTextBrown, alpha),
                   TextAlign::Center);
}

/**
 * @brief Dessine une case de touche en forme de touche de clavier, pulsante pendant la capture.
 * @param item Apparence animée de la case.
 * @param label Libellé de la combinaison, du message de capture ou de l'absence de touche.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @param pulse Pulsation de la capture, de 0 à 1.
 * @return Aucun (void).
 */
void drawKeycap(const tinytracks::ui::OptionsItemView &item, const std::string &label,
                const Font &font, float scale, double alpha, bool keyboardFocus, double pulse) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = static_cast<float>(theme::kOptionsChipRadius) * scale;
    const float depth = static_cast<float>(theme::kKeycapDepth) * scale;
    // Socle plus sombre sous la touche ; la touche survolée s'enfonce un peu moins.
    fillRounded(rect, radius, toColor(theme::kWood, alpha * 0.8));
    const Rectangle top{rect.x, rect.y, rect.width, rect.height - depth};
    Color face = toColor(item.hovered ? theme::kCreamLight : theme::kCream, alpha);
    if (item.capturing) {
        face = mixColor(theme::kHoneyLight, theme::kHoney, 0.25 + 0.45 * pulse);
        face.a = static_cast<unsigned char>(std::lround(255.0 * std::clamp(alpha, 0.0, 1.0)));
    }
    fillRounded(top, radius, face);
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const bool unbound = !item.chord && !item.capturing;
    const auto ink = unbound ? theme::kDisabled : theme::kTextBrown;
    const float pad = 6.0F * scale;
    if (item.capturing) {
        // L'invitation est plus longue qu'une touche : elle passe sur deux lignes au besoin.
        drawWrappedText(font, label, {top.x + pad, top.y, top.width - 2.0F * pad, top.height},
                        uiTextSize(theme::kOptionsSectionTextSize, scale), toColor(ink, alpha));
        return;
    }
    drawFittedText(font, label, {top.x + pad, top.y, top.width - 2.0F * pad, top.height},
                   uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
                   uiTextSize(theme::kOptionsMinTextSize, scale), toColor(ink, alpha),
                   TextAlign::Center);
}

/**
 * @brief Dessine le bouton « Réinitialiser les touches » en pilule sauge.
 * @param item Apparence animée du bouton.
 * @param label Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawOptionsButton(const tinytracks::ui::OptionsItemView &item, const std::string &label,
                       const Font &font, float scale, double alpha, bool keyboardFocus) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    drawSoftShadow(rect, radius, scale * 0.7F, alpha * (item.hovered ? 0.9 : 0.6));
    fillRounded(rect, radius, toColor(item.hovered ? theme::kSageDark : theme::kSage, alpha));
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 12.0F * scale;
    drawFittedText(font, label, {rect.x + pad, rect.y, rect.width - 2.0F * pad, rect.height},
                   uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
                   uiTextSize(theme::kOptionsMinTextSize, scale),
                   toColor(theme::kCreamLight, alpha), TextAlign::Center);
}

/**
 * @brief Dessine le bouton rond Fermer, marqué d'une croix aux bouts arrondis.
 * @param item Apparence animée du bouton.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawCloseButton(const tinytracks::ui::OptionsItemView &item, float scale, double alpha,
                     bool keyboardFocus) {
    namespace theme = tinytracks::ui::theme;
    const auto center = item.bounds.center();
    const Vector2 middle{static_cast<float>(center.x), static_cast<float>(center.y)};
    const float radius =
        static_cast<float>(std::min(item.bounds.width, item.bounds.height) * 0.5 * item.scale);
    drawSoftCircleShadow(middle, radius, scale * 0.7F, alpha * 0.7);
    DrawCircleV(middle, radius, toColor(item.hovered ? theme::kRose : theme::kCreamLight, alpha));
    if (item.focused && keyboardFocus) {
        DrawRing(middle, radius + 2.0F * scale, radius + 4.0F * scale, 0.0F, 360.0F, 32,
                 toColor(theme::kSageDark, alpha));
    }
    const float arm = radius * 0.38F;
    const float thick = 3.0F * scale;
    const Color ink = toColor(item.hovered ? theme::kCreamLight : theme::kTextBrown, alpha);
    for (const float sign : {1.0F, -1.0F}) {
        const Vector2 from{middle.x - arm, middle.y - sign * arm};
        const Vector2 to{middle.x + arm, middle.y + sign * arm};
        DrawLineEx(from, to, thick, ink);
        DrawCircleV(from, thick * 0.5F, ink);
        DrawCircleV(to, thick * 0.5F, ink);
    }
}

/**
 * @brief Dessine le plateau des onglets et la pastille miel de l'onglet actif, qui glisse d'un
 *        onglet à l'autre avec un léger rebond.
 * @param view Vue du menu (plateau, pastille animée).
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @return Aucun (void).
 */
void drawOptionsTabBar(const tinytracks::ui::OptionsMenuView &view, float scale, double alpha) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle tray = toRaylib(view.layout.tabBar);
    const float trayRadius = tray.height * 0.5F;
    // Plateau en creux : crème un peu plus sombre, liseré bois discret.
    fillRounded(tray, trayRadius, toColor(theme::kCream, alpha));
    DrawRectangleRoundedLinesEx(tray, 1.0F, 24, 1.5F * scale, toColor(theme::kWood, alpha * 0.45));
    const Rectangle pill = toRaylib(view.tabIndicator);
    const float radius = pill.height * 0.5F;
    drawSoftShadow(pill, radius, scale * 0.6F, alpha * 0.8);
    fillRounded(pill, radius, toColor(theme::kHoneyLight, alpha));
    const float ring = 2.5F * scale;
    DrawRectangleRoundedLinesEx(
        {pill.x + ring * 0.5F, pill.y + ring * 0.5F, pill.width - ring, pill.height - ring}, 1.0F,
        24, ring, toColor(theme::kHoney, alpha));
}

/**
 * @brief Dessine une languette d'onglet : fond au survol, anneau de focus et nom.
 * @param item Apparence animée de la languette.
 * @param label Nom traduit de l'onglet.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawOptionsTab(const tinytracks::ui::OptionsItemView &item, const std::string &label,
                    const Font &font, float scale, double alpha, bool keyboardFocus) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    // L'onglet actif est porté par la pastille miel animée ; les autres s'éclairent au survol.
    if (item.hovered && !item.selected) {
        fillRounded(rect, radius, toColor(theme::kCreamLight, alpha));
    }
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 8.0F * scale;
    const auto ink = item.selected ? theme::kTextBrown : theme::kSageDark;
    // Petite icône devant le nom : rail (Général), soleil (Graphismes), touche (Touches).
    constexpr std::array<tinytracks::ui::OptionsSection, tinytracks::ui::kOptionsTabCount> kIcons{
        tinytracks::ui::OptionsSection::Circuit, tinytracks::ui::OptionsSection::Ambience,
        tinytracks::ui::OptionsSection::Keys};
    const float icon = 15.0F * scale * static_cast<float>(item.scale);
    const Vector2 measured = MeasureTextEx(
        font, label.c_str(),
        uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)), 0.0F);
    const float block = std::min(rect.width - 2.0F * pad, icon + 6.0F * scale + measured.x);
    const float start = rect.x + (rect.width - block) * 0.5F;
    if (item.item.index < kIcons.size()) {
        drawOptionsIcon(kIcons[item.item.index], {start + icon * 0.5F, rect.y + rect.height * 0.5F},
                        icon, toColor(ink, alpha));
    }
    const float textLeft = start + icon + 6.0F * scale;
    drawFittedText(
        font, label, {textLeft, rect.y, rect.x + rect.width - pad - textLeft, rect.height},
        uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
        uiTextSize(theme::kOptionsMinTextSize, scale), toColor(ink, alpha), TextAlign::Left);
}

/**
 * @brief Dessine une ligne de réglage : carte crème, médaillon d'icône qui respire doucement
 *        et libellé ; le contrôle est dessiné ensuite par son élément.
 * @param row Ligne complète.
 * @param label Zone du libellé.
 * @param section Section de la ligne.
 * @param text Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param seconds Temps d'animation, en secondes (respiration du médaillon).
 * @return Aucun (void).
 */
void drawSettingRow(Rectangle row, Rectangle label, tinytracks::ui::OptionsSection section,
                    const std::string &text, const Font &font, float scale, double alpha,
                    double seconds) {
    namespace theme = tinytracks::ui::theme;
    fillRounded(row, 14.0F * scale, toColor(theme::kCreamDeep, alpha));
    const float badge = 17.0F * scale;
    // Chaque médaillon respire avec sa propre phase : le panneau vit sans s'agiter.
    const double phase = static_cast<double>(static_cast<int>(section)) * 0.9;
    const float breath =
        1.0F + 0.04F * static_cast<float>(std::sin(seconds * 2.0 * std::numbers::pi / 3.2 + phase));
    const Vector2 center{row.x + 8.0F * scale + badge, row.y + row.height * 0.5F};
    drawSoftCircleShadow(center, badge * breath, scale * 0.5F, alpha * 0.6);
    DrawCircleV(center, badge * breath, toColor(optionsIconTint(section), alpha));
    drawOptionsIcon(section, center, badge * 1.3F * breath, toColor(theme::kCreamLight, alpha));
    drawFittedText(font, text, label, uiTextSize(theme::kOptionsTextSize, scale),
                   uiTextSize(theme::kOptionsMinTextSize, scale), toColor(theme::kTextBrown, alpha),
                   TextAlign::Left);
}

/**
 * @brief Dessine le champ d'une liste déroulante : pilule crème, valeur courante et chevron
 *        qui pivote quand la liste se déplie.
 * @param item Apparence animée du champ.
 * @param label Valeur courante traduite.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @param turn Déroulé de la liste de ce champ, de 0 à 1 (0 si une autre est dépliée).
 * @return Aucun (void).
 */
void drawDropdownField(const tinytracks::ui::OptionsItemView &item, const std::string &label,
                       const Font &font, float scale, double alpha, bool keyboardFocus,
                       double turn) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    drawSoftShadow(rect, radius, scale * 0.5F, alpha * (item.hovered || item.selected ? 0.9 : 0.5));
    fillRounded(
        rect, radius,
        toColor(item.hovered || item.selected ? theme::kHoneyLight : theme::kCreamLight, alpha));
    const float border = (item.selected ? 2.5F : 1.5F) * scale;
    DrawRectangleRoundedLinesEx(
        {rect.x + border * 0.5F, rect.y + border * 0.5F, rect.width - border, rect.height - border},
        1.0F, 24, border,
        toColor(item.selected ? theme::kHoney : theme::kWood, alpha * (item.selected ? 1.0 : 0.6)));
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 14.0F * scale;
    const float chevronZone = 26.0F * scale;
    drawFittedText(
        font, label,
        {rect.x + pad, rect.y, rect.width - pad - chevronZone - 4.0F * scale, rect.height},
        uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
        uiTextSize(theme::kOptionsMinTextSize, scale), toColor(theme::kTextBrown, alpha),
        TextAlign::Left);
    // Chevron : pointe en bas, retourné (pointe en haut) quand la liste est dépliée.
    const Vector2 tip{rect.x + rect.width - pad - 4.0F * scale, rect.y + rect.height * 0.5F};
    const float arm = 5.0F * scale;
    const float flip = static_cast<float>(1.0 - 2.0 * std::clamp(turn, 0.0, 1.2));
    const Color ink = toColor(theme::kSageDark, alpha);
    const float thick = 2.5F * scale;
    const Vector2 left{tip.x - arm, tip.y - arm * 0.5F * flip};
    const Vector2 right{tip.x + arm, tip.y - arm * 0.5F * flip};
    const Vector2 point{tip.x, tip.y + arm * 0.5F * flip};
    for (const auto &[from, to] : {std::pair{left, point}, std::pair{point, right}}) {
        DrawLineEx(from, to, thick, ink);
        DrawCircleV(from, thick * 0.5F, ink);
        DrawCircleV(to, thick * 0.5F, ink);
    }
}

/**
 * @brief Dessine l'interrupteur du flou de profondeur : piste sauge quand il est allumé, bouton
 *        crème qui glisse avec un ressort et s'étire un peu en chemin.
 * @param item Apparence de l'interrupteur.
 * @param position Position du bouton, de 0 (éteint) à 1 (allumé).
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawSwitch(const tinytracks::ui::OptionsItemView &item, double position, float scale,
                double alpha, bool keyboardFocus) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    const double on = std::clamp(position, 0.0, 1.0);
    Color track = mixColor(theme::kSwitchOff, theme::kSage, on);
    track.a = static_cast<unsigned char>(std::lround(255.0 * std::clamp(alpha, 0.0, 1.0)));
    fillRounded(rect, radius, track);
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float knob = radius - 3.5F * scale;
    const float travel = rect.width - 2.0F * radius;
    // Le bouton s'étire pendant la course (dépassement du ressort compris).
    const float stretch =
        1.0F +
        0.35F * static_cast<float>(std::sin(std::clamp(position, -0.2, 1.2) * std::numbers::pi));
    const float x = rect.x + radius + travel * static_cast<float>(position);
    const Rectangle body{x - knob * stretch, rect.y + radius - knob, 2.0F * knob * stretch,
                         2.0F * knob};
    drawSoftShadow(body, knob, scale * 0.5F, alpha * 0.8);
    fillRounded(body, knob, toColor(theme::kCreamLight, alpha));
}

/**
 * @brief Dessine la piste du sélecteur d'ouvrage et sa pastille miel glissante.
 * @param view Vue du menu (segments et pastille animée).
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @return Aucun (void).
 */
void drawSegmentTrack(const tinytracks::ui::OptionsMenuView &view, float scale, double alpha) {
    namespace theme = tinytracks::ui::theme;
    const auto &first = view.layout.structureChips.front();
    const auto &last = view.layout.structureChips.back();
    const Rectangle track{static_cast<float>(first.x), static_cast<float>(first.y),
                          static_cast<float>(last.x + last.width - first.x),
                          static_cast<float>(first.height)};
    fillRounded(track, track.height * 0.5F, toColor(theme::kCream, alpha));
    DrawRectangleRoundedLinesEx(track, 1.0F, 24, 1.5F * scale, toColor(theme::kWood, alpha * 0.5));
    const float inset = 3.0F * scale;
    const Rectangle pill = toRaylib(view.segmentIndicator);
    const Rectangle inner{pill.x + inset, pill.y + inset, pill.width - 2.0F * inset,
                          pill.height - 2.0F * inset};
    drawSoftShadow(inner, inner.height * 0.5F, scale * 0.5F, alpha * 0.8);
    fillRounded(inner, inner.height * 0.5F, toColor(theme::kHoneyLight, alpha));
    DrawRectangleRoundedLinesEx(inner, 1.0F, 24, 2.0F * scale, toColor(theme::kHoney, alpha));
}

/**
 * @brief Dessine un segment du sélecteur d'ouvrage : libellé seul, la pastille est commune.
 * @param item Apparence animée du segment.
 * @param label Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawSegment(const tinytracks::ui::OptionsItemView &item, const std::string &label,
                 const Font &font, float scale, double alpha, bool keyboardFocus) {
    namespace theme = tinytracks::ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, rect.height * 0.5F, scale, alpha);
    }
    const float pad = 8.0F * scale;
    drawFittedText(
        font, label, {rect.x + pad, rect.y, rect.width - 2.0F * pad, rect.height},
        uiTextSize(theme::kOptionsSectionTextSize, scale * static_cast<float>(item.scale)),
        uiTextSize(theme::kOptionsMinTextSize, scale),
        toColor(item.selected ? theme::kTextBrown : theme::kSageDark, alpha), TextAlign::Center);
}

/**
 * @brief Dessine la liste déroulante dépliée : carte crème qui se déroule depuis son champ avec
 *        un rebond, entrées qui apparaissent en cascade, valeur courante cochée.
 * @param view Vue du menu (liste dépliée, déroulé, entrées en fin de items).
 * @param text Textes traduits, au même rang que les éléments.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @return Aucun (void).
 */
void drawDropdownList(const tinytracks::ui::OptionsMenuView &view,
                      const tinytracks::ui::OptionsMenuText &text, const Font &font, float scale,
                      double alpha) {
    namespace theme = tinytracks::ui::theme;
    if (!view.dropdown) {
        return;
    }
    const auto slot = static_cast<std::size_t>(*view.dropdown);
    const Rectangle list = toRaylib(view.layout.dropdownLists[slot]);
    const Rectangle field = toRaylib(view.layout.dropdownFields[slot]);
    const double progress = std::max(0.0, view.dropdownProgress);
    const auto unfold = static_cast<float>(progress);
    // La liste se déroule depuis le bord collé au champ (dessous ou dessus).
    const bool below = list.y >= field.y;
    const float anchor = below ? list.y : list.y + list.height;
    rlPushMatrix();
    rlTranslatef(0.0F, anchor, 0.0F);
    rlScalef(1.0F, 0.6F + 0.4F * unfold, 1.0F);
    rlTranslatef(0.0F, -anchor, 0.0F);
    const double listAlpha = alpha * std::clamp(progress * 1.6, 0.0, 1.0);
    const float radius = 14.0F * scale;
    drawSoftShadow(list, radius, scale * 1.2F, listAlpha);
    fillRounded(list, radius, toColor(theme::kCreamLight, listAlpha));
    DrawRectangleRoundedLinesEx(list,
                                std::min(1.0F, 2.0F * radius / std::min(list.width, list.height)),
                                24, 1.5F * scale, toColor(theme::kHoney, listAlpha * 0.7));
    std::size_t rank = 0;
    for (std::size_t index = 0; index < view.itemCount; ++index) {
        const auto &entry = view.items[index];
        if (tinytracks::ui::optionsItemBounds(view.layout, entry.item).width <= 0.0 ||
            entry.item.kind == tinytracks::ui::OptionsItemKind::Dropdown) {
            continue;
        }
        const bool isEntry = entry.item.kind == tinytracks::ui::OptionsItemKind::Language ||
                             entry.item.kind == tinytracks::ui::OptionsItemKind::Ambience ||
                             entry.item.kind == tinytracks::ui::OptionsItemKind::DayLength ||
                             entry.item.kind == tinytracks::ui::OptionsItemKind::Weather ||
                             entry.item.kind == tinytracks::ui::OptionsItemKind::Quality;
        if (!isEntry) {
            continue;
        }
        // Cascade : chaque entrée suit la précédente de quelques centièmes de seconde.
        const double cascade =
            std::clamp(progress * 1.8 - static_cast<double>(rank) * 0.12, 0.0, 1.0);
        ++rank;
        const double entryAlpha = listAlpha * cascade;
        Rectangle rect = toRaylib(entry.bounds);
        rect.x += (1.0F - static_cast<float>(cascade)) * 10.0F * scale;
        if (entry.focused || entry.hovered) {
            fillRounded(rect, rect.height * 0.5F, toColor(theme::kHoneyLight, entryAlpha));
        }
        const float pad = 14.0F * scale;
        drawFittedText(font, text.items[index],
                       {rect.x + pad, rect.y, rect.width - 2.0F * pad - 16.0F * scale, rect.height},
                       uiTextSize(theme::kOptionsTextSize, scale),
                       uiTextSize(theme::kOptionsMinTextSize, scale),
                       toColor(entry.selected ? theme::kTextBrown : theme::kSageDark, entryAlpha),
                       TextAlign::Left);
        if (entry.selected) {
            // Coche douce : petit disque miel au bout de la ligne.
            DrawCircleV({rect.x + rect.width - pad, rect.y + rect.height * 0.5F}, 5.0F * scale,
                        toColor(theme::kHoney, entryAlpha));
        }
    }
    rlPopMatrix();
}

/**
 * @brief Dessine le menu Options : voile, panneau crème rebondissant, choix, touches, boutons
 *        et message, selon la disposition et les animations du contrôleur.
 * @param frame Image contenant la vue du menu et ses textes traduits.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawOptionsMenu(const tinytracks::rendering::RenderFrame &frame, const Font &font) {
    namespace theme = tinytracks::ui::theme;
    using tinytracks::ui::OptionsItemKind;
    if (frame.options == nullptr || frame.optionsText == nullptr) {
        return;
    }
    const auto &view = *frame.options;
    const auto &text = *frame.optionsText;
    const auto &layout = view.layout;
    if (!view.visible || !layout.visible || view.alpha <= 0.0) {
        return;
    }
    const double alpha = view.alpha;
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), toColor(theme::kVeil, alpha));
    const auto scale = static_cast<float>(layout.scale);
    const auto center = layout.panel.center();
    // Le panneau grandit autour de son centre avec un léger rebond : toute la géométrie au
    // repos est dessinée sous cette transformation.
    rlPushMatrix();
    rlTranslatef(static_cast<float>(center.x), static_cast<float>(center.y), 0.0F);
    rlScalef(static_cast<float>(view.panelScale), static_cast<float>(view.panelScale), 1.0F);
    rlTranslatef(-static_cast<float>(center.x), -static_cast<float>(center.y), 0.0F);
    const Rectangle panel = toRaylib(view.panel);
    const float panelRadius = static_cast<float>(theme::kOptionsPanelRadius) * scale;
    drawSoftShadow(panel, panelRadius, scale * 1.6F, alpha);
    fillRounded(panel, panelRadius, toColor(theme::kCreamLight, alpha));
    // Liseré miel intérieur : la touche « jouet » du panneau.
    const float inset = 5.0F * scale;
    const Rectangle inner{panel.x + inset, panel.y + inset, panel.width - 2.0F * inset,
                          panel.height - 2.0F * inset};
    DrawRectangleRoundedLinesEx(
        inner, std::min(1.0F, 2.0F * (panelRadius - inset) / std::min(inner.width, inner.height)),
        24, 2.0F * scale, toColor(theme::kHoneyLight, alpha));

    // Titre précédé d'un médaillon sauge à étincelles, qui se balance doucement.
    const Rectangle title = toRaylib(layout.title);
    const float dot = 14.0F * scale;
    const Vector2 badge{title.x + dot, title.y + title.height * 0.5F};
    drawSoftCircleShadow(badge, dot, scale * 0.6F, alpha * 0.7);
    DrawCircleV(badge, dot, toColor(theme::kSage, alpha));
    rlPushMatrix();
    rlTranslatef(badge.x, badge.y, 0.0F);
    rlRotatef(8.0F * static_cast<float>(std::sin(frame.animationSeconds * 1.3)), 0.0F, 0.0F, 1.0F);
    drawOptionsIcon(tinytracks::ui::OptionsSection::Quality, {0.0F, 0.0F}, dot * 1.2F,
                    toColor(theme::kCreamLight, alpha));
    rlPopMatrix();
    drawFittedText(font, text.title,
                   {title.x + 2.0F * dot + 10.0F * scale, title.y,
                    title.width - 2.0F * dot - 10.0F * scale, title.height},
                   uiTextSize(theme::kOptionsTitleTextSize, scale),
                   uiTextSize(theme::kOptionsTextSize, scale), toColor(theme::kTextBrown, alpha),
                   TextAlign::Left);
    drawOptionsTabBar(view, scale, alpha);

    // Contenu de l'onglet actif : fondu et léger glissement après un changement d'onglet.
    const double contentAlpha = alpha * std::clamp(view.contentAlpha, 0.0, 1.0);
    rlPushMatrix();
    rlTranslatef(static_cast<float>(view.contentOffset), 0.0F, 0.0F);
    for (std::size_t index = 0; index < layout.sectionHeaders.size(); ++index) {
        const auto section = static_cast<tinytracks::ui::OptionsSection>(index);
        if (tinytracks::ui::optionsSectionTab(section) != view.tab ||
            layout.sectionRows[index].width <= 0.0) {
            continue;
        }
        drawSettingRow(toRaylib(layout.sectionRows[index]), toRaylib(layout.sectionHeaders[index]),
                       section, text.sections[index], font, scale, contentAlpha,
                       frame.animationSeconds);
    }
    if (view.tab == tinytracks::ui::OptionsTab::Graphics) {
        drawSegmentTrack(view, scale, contentAlpha);
    }
    if (view.tab == tinytracks::ui::OptionsTab::Keys) {
        for (std::size_t index = 0; index < layout.bindingLabels.size(); ++index) {
            drawFittedText(font, text.actions[index], toRaylib(layout.bindingLabels[index]),
                           uiTextSize(theme::kOptionsTextSize, scale),
                           uiTextSize(theme::kOptionsMinTextSize, scale),
                           toColor(theme::kTextBrown, contentAlpha), TextAlign::Left);
        }
    }
    // Deux groupes : le contenu de l'onglet (translaté), puis languettes et Fermer, fixes. Dans
    // chaque groupe, les éléments grossis (survol) passent au-dessus de leurs voisins.
    for (const bool content : {true, false}) {
        if (!content) {
            rlPopMatrix();
        }
        const double groupAlpha = content ? contentAlpha : alpha;
        for (const bool front : {false, true}) {
            for (std::size_t index = 0; index < view.itemCount; ++index) {
                const auto &item = view.items[index];
                if ((item.scale > 1.001) != front ||
                    tinytracks::ui::optionsItemTab(item.item).has_value() != content) {
                    continue;
                }
                const std::string &label = text.items[index];
                switch (item.item.kind) {
                case OptionsItemKind::Tab:
                    drawOptionsTab(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Language:
                case OptionsItemKind::Ambience:
                case OptionsItemKind::DayLength:
                case OptionsItemKind::Weather:
                case OptionsItemKind::Quality:
                    // Entrées de la liste dépliée : dessinées par drawDropdownList.
                    break;
                case OptionsItemKind::Dropdown:
                    drawDropdownField(item, label, font, scale, groupAlpha, view.keyboardFocus,
                                      view.dropdown && static_cast<std::size_t>(*view.dropdown) ==
                                                           item.item.index
                                          ? view.dropdownProgress
                                          : 0.0);
                    break;
                case OptionsItemKind::Structure:
                    drawSegment(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::DepthBlur:
                    drawSwitch(item, view.switchPosition, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Circuit:
                    drawOptionsChip(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Binding:
                    drawKeycap(item, label, font, scale, groupAlpha, view.keyboardFocus,
                               view.capturePulse);
                    break;
                case OptionsItemKind::ResetKeys:
                    drawOptionsButton(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Close:
                    drawCloseButton(item, scale, groupAlpha, view.keyboardFocus);
                    break;
                }
            }
        }
    }
    if (!text.notice.empty() && view.notice.alpha > 0.0) {
        const double noticeAlpha = alpha * view.notice.alpha;
        const Rectangle notice = toRaylib(view.noticeArea);
        fillRounded(notice, notice.height * 0.5F, toColor(theme::kHoneyLight, noticeAlpha));
        const float pad = 14.0F * scale;
        drawWrappedText(font, text.notice,
                        {notice.x + pad, notice.y + 2.0F * scale, notice.width - 2.0F * pad,
                         notice.height - 4.0F * scale},
                        uiTextSize(theme::kOptionsSectionTextSize, scale),
                        toColor(theme::kTextBrown, noticeAlpha));
    }
    drawDropdownList(view, text, font, scale, alpha);
    rlPopMatrix();
}

/**
 * @brief Donne un point du rond de rails de l'écran de chargement, vu en perspective douce.
 * @param center Centre du rond, en pixels.
 * @param radiusX Demi-largeur du rond, en pixels.
 * @param radiusY Demi-hauteur du rond, en pixels.
 * @param angle Position sur le rond, en radians (0 à droite, croissant vers l'avant).
 * @return Point à l'écran.
 */
Vector2 loadingRingPoint(Vector2 center, float radiusX, float radiusY, double angle) noexcept {
    return {center.x + radiusX * static_cast<float>(std::cos(angle)),
            center.y + radiusY * static_cast<float>(std::sin(angle))};
}

/**
 * @brief Dessine la petite locomotive jouet de l'écran de chargement, vue de profil, roues sur
 *        l'origine, tournée vers les x positifs.
 * @param seconds Temps d'animation, en secondes (roues et cahots).
 * @param alpha Opacité, de 0 à 1.
 * @return Aucun (void).
 */
void drawLoadingLocomotive(double seconds, double alpha) {
    namespace theme = tinytracks::ui::theme;
    const float bob = 1.2F * static_cast<float>(std::sin(seconds * 14.0));
    // Caisse : chaudière brique, cabine miel, toit et cheminée chocolat, cerclages laiton.
    DrawRectangleRounded({-12.0F, -27.0F + bob, 38.0F, 17.0F}, 0.6F, 12,
                         toColor(theme::kBrick, alpha));
    DrawRectangle(-2, static_cast<int>(-27.0F + bob), 3, 17, toColor(theme::kBrass, alpha));
    DrawRectangle(11, static_cast<int>(-27.0F + bob), 3, 17, toColor(theme::kBrass, alpha));
    DrawCircleV({4.0F, -27.0F + bob}, 5.0F, toColor(theme::kBrass, alpha));
    DrawRectangleRounded({-29.0F, -39.0F + bob, 21.0F, 29.0F}, 0.25F, 8,
                         toColor(theme::kHoney, alpha));
    DrawRectangleRounded({-24.0F, -35.0F + bob, 11.0F, 10.0F}, 0.4F, 8,
                         toColor(theme::kCreamLight, alpha));
    DrawRectangleRounded({-32.0F, -44.0F + bob, 27.0F, 6.0F}, 0.8F, 8,
                         toColor(theme::kTextBrown, alpha));
    DrawRectangle(15, static_cast<int>(-37.0F + bob), 7, 11, toColor(theme::kTextBrown, alpha));
    DrawRectangleRounded({12.5F, -41.0F + bob, 12.0F, 5.0F}, 0.8F, 8,
                         toColor(theme::kTextBrown, alpha));
    DrawTriangle({26.0F, -12.0F + bob}, {26.0F, -3.0F}, {34.0F, -3.0F},
                 toColor(theme::kTextBrown, alpha));
    // Roues qui tournent : bandage chocolat, moyeu crème, rayon.
    const auto spin = static_cast<float>(seconds * 9.0);
    for (const float x : {-18.0F, 0.0F, 17.0F}) {
        const float radius = x < -10.0F ? 8.5F : 7.0F;
        const Vector2 hub{x, -radius};
        DrawCircleV(hub, radius, toColor(theme::kTextBrown, alpha));
        DrawCircleV(hub, radius * 0.45F, toColor(theme::kCream, alpha));
        DrawLineEx(
            hub, {hub.x + radius * 0.85F * std::cos(spin), hub.y + radius * 0.85F * std::sin(spin)},
            2.0F, toColor(theme::kCream, alpha));
    }
}

/**
 * @brief Dessine l'écran de chargement : fond crème, rond de rails qui se pose pièce par pièce,
 *        train qui tourne en crachant de la vapeur, nom du jeu qui ondule et trois points qui
 *        sautillent ; légère prise de recul pendant le fondu.
 * @param animation État de l'animation.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée (sinon police par défaut de Raylib).
 * @return Aucun (void).
 */
void drawLoadingScreen(const tinytracks::rendering::LoadingAnimation &animation, const Font &font,
                       bool fontReady) {
    namespace theme = tinytracks::ui::theme;
    using tinytracks::rendering::kLoadingSegments;
    const double alpha = animation.overlayAlpha();
    if (alpha <= 0.0) {
        return;
    }
    const auto width = static_cast<float>(GetScreenWidth());
    const auto height = static_cast<float>(GetScreenHeight());
    const double t = animation.elapsed();
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), toColor(theme::kBackground, alpha));
    const float scale =
        std::clamp(height / 600.0F, 0.6F, 2.0F) * (1.0F + 0.08F * static_cast<float>(1.0 - alpha));
    const Vector2 center{width * 0.5F, height * 0.44F};
    // Halo miel qui respire derrière le rond.
    const float glow = 230.0F * scale * (1.0F + 0.04F * static_cast<float>(std::sin(t * 2.0)));
    DrawCircleGradient(center, glow, toColor(theme::kHoneyLight, alpha * 0.9),
                       toColor(theme::kBackground, 0.0));
    const float radiusX = 150.0F * scale;
    const float radiusY = 64.0F * scale;
    DrawEllipse(static_cast<int>(center.x), static_cast<int>(center.y + 6.0F * scale),
                radiusX + 26.0F * scale, radiusY + 14.0F * scale,
                toColor(theme::kShadow, alpha * 0.35));
    // Rond de rails : chaque pièce tombe à sa place avec un rebond quand le chargement avance.
    const double piece = 2.0 * std::numbers::pi / static_cast<double>(kLoadingSegments);
    for (std::size_t segment = 0; segment < kLoadingSegments; ++segment) {
        const double pop = animation.segmentPop(segment);
        if (pop <= 0.0) {
            continue;
        }
        const auto drop =
            static_cast<float>((1.0 - tinytracks::ui::easeOutBack(pop)) * -26.0) * scale;
        const double segmentAlpha = alpha * std::clamp(pop * 3.0, 0.0, 1.0);
        const double start = static_cast<double>(segment) * piece;
        constexpr int kSleepers = 3;
        for (int sleeper = 0; sleeper < kSleepers; ++sleeper) {
            const double angle = start + (static_cast<double>(sleeper) + 0.5) * piece / kSleepers;
            Vector2 inner =
                loadingRingPoint(center, radiusX - 15.0F * scale, radiusY - 7.0F * scale, angle);
            Vector2 outer =
                loadingRingPoint(center, radiusX + 15.0F * scale, radiusY + 7.0F * scale, angle);
            inner.y += drop;
            outer.y += drop;
            DrawLineEx(inner, outer, 6.0F * scale, toColor(theme::kWood, segmentAlpha));
        }
        constexpr int kSteps = 8;
        for (const float offset : {-8.0F, 8.0F}) {
            for (int step = 0; step < kSteps; ++step) {
                const double a0 = start + piece * step / kSteps;
                const double a1 = start + piece * (step + 1) / kSteps;
                Vector2 from = loadingRingPoint(center, radiusX + offset * scale,
                                                radiusY + offset * 0.43F * scale, a0);
                Vector2 to = loadingRingPoint(center, radiusX + offset * scale,
                                              radiusY + offset * 0.43F * scale, a1);
                from.y += drop;
                to.y += drop;
                DrawLineEx(from, to, 3.2F * scale, toColor(theme::kBrassDark, segmentAlpha));
                DrawCircleV(to, 1.6F * scale, toColor(theme::kBrassDark, segmentAlpha));
            }
        }
    }
    // Bouffées de vapeur : elles montent, gonflent et s'effacent.
    for (const auto &puff : animation.puffs()) {
        const double life = puff.age / tinytracks::rendering::kLoadingPuffLifetime;
        const Vector2 base = loadingRingPoint(center, radiusX, radiusY, puff.angle);
        const float facing = std::sin(puff.angle) > 0.0 ? -1.0F : 1.0F;
        const auto grow =
            static_cast<float>(tinytracks::ui::easeOutBack(std::min(1.0, life * 4.0)));
        const float radius = (5.0F + 11.0F * static_cast<float>(life)) * scale * grow;
        const Vector2 at{base.x + facing * 18.0F * scale -
                             static_cast<float>(life) * 22.0F * scale * facing,
                         base.y - (44.0F + 70.0F * static_cast<float>(life)) * scale};
        const double puffAlpha = alpha * 0.9 * std::pow(1.0 - life, 1.5);
        DrawCircleV({at.x + 1.5F * scale, at.y + 2.0F * scale}, radius,
                    toColor(theme::kShadow, puffAlpha * 0.5));
        DrawCircleV(at, radius, toColor(theme::kCreamLight, puffAlpha));
    }
    // Le petit train, un peu plus grand à l'avant du rond, tourné dans son sens de marche.
    {
        const double angle = animation.trainAngle();
        const Vector2 at = loadingRingPoint(center, radiusX, radiusY, angle);
        const float depth = static_cast<float>(std::sin(angle));
        const float facing = depth > 0.0F ? -1.0F : 1.0F;
        const float size = scale * (0.92F + 0.12F * depth);
        DrawEllipse(static_cast<int>(at.x), static_cast<int>(at.y + 2.0F * scale), 46.0F * size,
                    8.0F * size, toColor(theme::kShadow, alpha * 0.8));
        // Le miroir inverse le sens des triangles : sans culling, le train reste visible.
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        rlPushMatrix();
        rlTranslatef(at.x, at.y, 0.0F);
        rlScalef(facing * size * 1.35F, size * 1.35F, 1.0F);
        drawLoadingLocomotive(t, alpha);
        rlPopMatrix();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
    // Nom du jeu : chaque lettre ondule à son tour ; trois points sautillent dessous.
    const std::string_view name = tinytracks::core::projectName();
    const Font &face = fontReady ? font : GetFontDefault();
    const float size = std::round(50.0F * scale);
    float total = 0.0F;
    std::vector<float> advances;
    for (const char letter : name) {
        const char glyph[2] = {letter, '\0'};
        advances.push_back(MeasureTextEx(face, glyph, size, 0.0F).x + 1.0F * scale);
        total += advances.back();
    }
    float x = center.x - total * 0.5F;
    const float baseline = center.y + radiusY + 58.0F * scale;
    for (std::size_t index = 0; index < name.size(); ++index) {
        const char glyph[2] = {name[index], '\0'};
        const float wave =
            5.0F * scale *
            static_cast<float>(std::sin(t * 3.2 - static_cast<double>(index) * 0.55));
        DrawTextEx(face, glyph,
                   {std::round(x + 2.0F * scale), std::round(baseline + wave + 3.0F * scale)}, size,
                   0.0F, toColor(theme::kShadow, alpha));
        DrawTextEx(face, glyph, {std::round(x), std::round(baseline + wave)}, size, 0.0F,
                   toColor(index < 4 ? theme::kSageDark : theme::kBrick, alpha));
        x += advances[index];
    }
    for (int dot = 0; dot < 3; ++dot) {
        const double phase = std::fmod(t * 2.2 - dot * 0.22, 1.0);
        const float hop =
            phase < 0.5 ? static_cast<float>(std::sin(phase * 2.0 * std::numbers::pi)) : 0.0F;
        DrawCircleV({center.x + (static_cast<float>(dot) - 1.0F) * 16.0F * scale,
                     baseline + size + 18.0F * scale - hop * 9.0F * scale},
                    4.5F * scale, toColor(theme::kHoney, alpha));
    }
}

/**
 * @brief Dessine le message bref de stockage des réglages, en pilule crème en haut de l'écran.
 * @param frame Image contenant le texte traduit et son opacité.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawToast(const tinytracks::rendering::RenderFrame &frame, const Font &font) {
    namespace theme = tinytracks::ui::theme;
    if (frame.toast.empty() || frame.toastAlpha <= 0.0) {
        return;
    }
    const auto screenWidth = static_cast<float>(GetScreenWidth());
    const auto screenHeight = static_cast<float>(GetScreenHeight());
    const float scale =
        std::clamp(screenHeight / static_cast<float>(theme::kReferenceHeight),
                   static_cast<float>(theme::kMinScale), static_cast<float>(theme::kMaxScale));
    const std::string message(frame.toast);
    const float size = uiTextSize(theme::kToastTextSize, scale);
    const float pad = 16.0F * scale;
    const float maxWidth = std::max(1.0F, screenWidth - 4.0F * pad);
    const Vector2 measured = MeasureTextEx(font, message.c_str(), size, 0.0F);
    const float width = std::min(measured.x, maxWidth) + 2.0F * pad;
    const float height = measured.y + pad;
    // Glisse de quelques pixels vers le bas en apparaissant.
    const float slide = static_cast<float>(1.0 - frame.toastAlpha) * 8.0F * scale;
    const Rectangle pill{std::round((screenWidth - width) * 0.5F),
                         std::round(static_cast<float>(theme::kMargin) * scale - slide), width,
                         height};
    drawSoftShadow(pill, height * 0.5F, scale, frame.toastAlpha);
    fillRounded(pill, height * 0.5F, toColor(theme::kCreamLight, frame.toastAlpha));
    DrawCircleV({pill.x + pad * 0.6F, pill.y + height * 0.5F}, 4.0F * scale,
                toColor(theme::kRose, frame.toastAlpha));
    drawFittedText(font, message, {pill.x + pad, pill.y, pill.width - 2.0F * pad, height}, size,
                   uiTextSize(theme::kOptionsMinTextSize, scale),
                   toColor(theme::kTextBrown, frame.toastAlpha), TextAlign::Center);
}

/**
 * @brief Point du cadran à un angle et un rayon donnés.
 * @param center Centre du cadran, en pixels.
 * @param angle Angle en radians : 0 en haut, positif dans le sens horaire.
 * @param radius Distance au centre, en pixels.
 * @return Position à l'écran.
 */
Vector2 dialPoint(Vector2 center, double angle, float radius) noexcept {
    return {center.x + radius * static_cast<float>(std::sin(angle)),
            center.y - radius * static_cast<float>(std::cos(angle))};
}

/**
 * @brief Convertit un angle de cadran en degrés Raylib (0 vers la droite, sens horaire).
 * @param angle Angle en radians : 0 en haut, positif dans le sens horaire.
 * @return Angle en degrés attendu par DrawRing.
 */
float ringDegrees(double angle) noexcept {
    return static_cast<float>(angle * 180.0 / std::numbers::pi - 90.0);
}

/**
 * @brief Dessine un trait aux extrémités arrondies, comme une graduation de jouet.
 * @param from Première extrémité.
 * @param to Seconde extrémité.
 * @param thickness Épaisseur en pixels.
 * @param color Couleur du trait.
 * @return Aucun (void).
 */
void drawRoundedLine(Vector2 from, Vector2 to, float thickness, Color color) {
    DrawLineEx(from, to, thickness, color);
    DrawCircleV(from, thickness * 0.5F, color);
    DrawCircleV(to, thickness * 0.5F, color);
}

/**
 * @brief Dessine un texte centré sur un point.
 * @param font Police de l'interface.
 * @param text Texte UTF-8, rien n'est dessiné s'il est vide.
 * @param center Centre du texte, en pixels.
 * @param size Taille en pixels.
 * @param color Couleur du texte.
 * @return Aucun (void).
 */
void drawCenteredText(const Font &font, const std::string &text, Vector2 center, float size,
                      Color color) {
    if (text.empty() || color.a == 0) {
        return;
    }
    const Vector2 measured = MeasureTextEx(font, text.c_str(), size, 0.0F);
    DrawTextEx(font, text.c_str(),
               {std::round(center.x - measured.x * 0.5F), std::round(center.y - measured.y * 0.5F)},
               size, 0.0F, color);
}

/**
 * @brief Dessine le compteur de vitesse façon manomètre de locomotive jouet.
 *
 * Lunette en laiton, cadran crème, zone de marche avant sauge et de marche arrière rose terre,
 * graduations arrondies (une par cran), repère miel de la consigne, aiguille rouge brique sur
 * son moyeu, chiffre en Fredoka et pastille traduite de marche arrière.
 * @param frame Image contenant la vue du compteur et ses textes traduits.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée ; sinon les textes sont omis.
 * @return Aucun (void).
 */
void drawSpeedometer(const tinytracks::rendering::RenderFrame &frame, const Font &font,
                     bool fontReady);

/**
 * @brief Dessine l'heure du monde (P8.B1) : étiquette arrondie en laiton, crème le jour et bleu
 *        nuit la nuit, heure « HH:MM » et pastille de pause quand l'heure est figée.
 * @param frame Image contenant la vue de l'étiquette.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée.
 * @return Aucun (void).
 */
void drawSkyClock(const tinytracks::rendering::RenderFrame &frame, const Font &font,
                  bool fontReady) {
    namespace theme = tinytracks::ui::theme;
    if (frame.skyClock == nullptr || !frame.skyClock->layout.visible) {
        return;
    }
    const auto &view = *frame.skyClock;
    const auto scale = static_cast<float>(view.layout.scale);
    const Rectangle panel = toRaylib(view.layout.panel);
    const float corner = panel.height * 0.5F;
    fillRounded({panel.x, panel.y + 2.5F * scale, panel.width, panel.height}, corner,
                toColor(theme::kShadow));
    fillRounded(panel, corner, toColor(theme::kBrass));
    const float border = 3.0F * scale;
    const Rectangle inner{panel.x + border, panel.y + border, panel.width - 2.0F * border,
                          panel.height - 2.0F * border};
    const Color face = view.night ? Color{44, 58, 104, 255} : toColor(theme::kCreamLight);
    const Color ink = view.night ? toColor(theme::kCreamLight) : toColor(theme::kTextBrown);
    fillRounded(inner, corner - border, face);
    const float shift = view.frozen ? -5.0F * scale : 0.0F;
    if (fontReady) {
        drawCenteredText(font, view.text,
                         {inner.x + inner.width * 0.5F + shift, inner.y + inner.height * 0.5F},
                         uiTextSize(18.0, scale), ink);
    }
    if (view.frozen) {
        // Pastille de pause : l'heure ne tourne pas avec une ambiance figée.
        const Vector2 pip{inner.x + inner.width - 11.0F * scale, inner.y + inner.height * 0.5F};
        for (const float side : {-2.2F, 2.2F}) {
            drawRoundedLine({pip.x + side * scale, pip.y - 4.5F * scale},
                            {pip.x + side * scale, pip.y + 4.5F * scale}, 2.2F * scale,
                            Color{ink.r, ink.g, ink.b, 190});
        }
    }
}

/**
 * @brief Dessine le compteur de vitesse.
 * @param frame Image contenant la vue du compteur.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée.
 * @return Aucun (void).
 */
void drawSpeedometer(const tinytracks::rendering::RenderFrame &frame, const Font &font,
                     bool fontReady) {
    namespace theme = tinytracks::ui::theme;
    namespace ui = tinytracks::ui;
    if (frame.speedometer == nullptr) {
        return;
    }
    const auto &view = *frame.speedometer;
    const auto &layout = view.layout;
    if (!layout.visible || view.alpha <= 0.0 || view.scale <= 0.0) {
        return;
    }
    const double alpha = view.alpha;
    const auto scale = static_cast<float>(layout.scale * view.scale);
    const Vector2 center{static_cast<float>(layout.center.x), static_cast<float>(layout.center.y)};
    const auto radius = static_cast<float>(layout.radius * view.scale);
    const double wobble = view.wobble;

    drawSoftCircleShadow(center, radius, scale, alpha);
    DrawCircleV(center, radius, toColor(theme::kBrass, alpha));
    // Reflet de la lunette en haut à gauche, puis gorge foncée et cadran crème.
    DrawRing(center, radius * 0.9F, radius * 0.985F, 195.0F, 285.0F, 24,
             toColor({255, 228, 170, 255}, alpha * 0.8));
    DrawCircleV(center, radius * 0.9F, toColor(theme::kBrassDark, alpha));
    const float face = radius * 0.85F;
    DrawCircleV(center, face, toColor(theme::kCreamLight, alpha));
    for (const double rivet : {0.25, 0.75, 1.25, 1.75}) {
        const Vector2 at = dialPoint(center, rivet * std::numbers::pi, radius * 0.945F);
        DrawCircleV(at, 1.9F * scale, toColor(theme::kBrassDark, alpha));
        DrawCircleV({at.x - 0.5F * scale, at.y - 0.5F * scale}, 0.8F * scale,
                    toColor(theme::kCreamLight, alpha * 0.8));
    }

    // Zones colorées : sauge en marche avant, rose terre en marche arrière.
    const double sweep = ui::kDialHalfSweep;
    DrawRing(center, face * 0.8F, face * 0.9F, ringDegrees(wobble), ringDegrees(sweep + wobble), 32,
             toColor(theme::kSage, alpha * 0.75));
    DrawRing(center, face * 0.8F, face * 0.9F, ringDegrees(-sweep + wobble), ringDegrees(wobble),
             32, toColor(theme::kRose, alpha * 0.75));

    // Graduations arrondies : une par cran, plus longues tous les deux crans et au zéro.
    const int ticks = std::max(1, view.ticksPerSide);
    for (int index = -ticks; index <= ticks; ++index) {
        const double angle = sweep * index / ticks + wobble;
        const bool zero = index == 0;
        const bool major = zero || index % 2 == 0;
        const float outer = face * 0.9F;
        const float inner = face * (zero ? 0.62F : (major ? 0.7F : 0.78F));
        const float thickness = (zero ? 3.2F : (major ? 2.6F : 1.7F)) * scale;
        drawRoundedLine(dialPoint(center, angle, inner),
                        dialPoint(center, angle, outer - thickness), thickness,
                        toColor(theme::kTextBrown, alpha * (major ? 0.9 : 0.6)));
    }

    // Repère miel de la consigne, sur le pourtour : l'aiguille le rejoint en douceur.
    const double marker = view.targetAngle + wobble;
    constexpr double kMarkerHalf = 0.09;
    fillTriangle(dialPoint(center, marker, face * 0.74F),
                 dialPoint(center, marker - kMarkerHalf, face * 0.99F),
                 dialPoint(center, marker + kMarkerHalf, face * 0.99F),
                 toColor(theme::kHoney, alpha));

    if (fontReady) {
        drawCenteredText(font, std::string(frame.speedText), {center.x, center.y + face * 0.4F},
                         uiTextSize(22.0, scale), toColor(theme::kTextBrown, alpha));
        drawCenteredText(font, std::string(frame.speedUnit), {center.x, center.y + face * 0.67F},
                         uiTextSize(11.0, scale), toColor(theme::kTextBrown, alpha * 0.8));
    }

    // Aiguille rouge brique : ombre décalée, lame effilée, contrepoids et moyeu en laiton.
    const double needle = view.needleAngle + wobble;
    const Vector2 tip = dialPoint(center, needle, face * 0.86F);
    const Vector2 tail = dialPoint(center, needle + std::numbers::pi, face * 0.2F);
    const Vector2 left = dialPoint(center, needle - std::numbers::pi * 0.5, 3.0F * scale);
    const Vector2 right = dialPoint(center, needle + std::numbers::pi * 0.5, 3.0F * scale);
    const Vector2 shadow{1.5F * scale, 2.0F * scale};
    const Color shadowColor = toColor(theme::kShadow, alpha * 0.9);
    fillTriangle(Vector2Add(left, shadow), Vector2Add(right, shadow), Vector2Add(tip, shadow),
                 shadowColor);
    drawRoundedLine(Vector2Add(tail, shadow), Vector2Add(center, shadow), 4.0F * scale,
                    shadowColor);
    const Color brick = toColor(theme::kBrick, alpha);
    fillTriangle(left, right, tip, brick);
    drawRoundedLine(tail, center, 4.0F * scale, brick);
    DrawCircleV(center, 6.5F * scale, toColor(theme::kBrass, alpha));
    DrawCircleV(center, 3.2F * scale, toColor(theme::kBrassDark, alpha));
    DrawCircleV({center.x - 1.8F * scale, center.y - 1.8F * scale}, 1.5F * scale,
                toColor(theme::kCreamLight, alpha * 0.9));

    // Pastille de marche arrière, qui saute sur la lunette en bas à gauche.
    if (fontReady && view.reverseAlpha > 0.0 && !frame.reverseLabel.empty()) {
        const double pop = ui::easeOutBack(view.reverseAlpha);
        const std::string label(frame.reverseLabel);
        const float size = uiTextSize(13.0, scale);
        const Vector2 measured = MeasureTextEx(font, label.c_str(), size, 0.0F);
        const float height = (measured.y + 4.0F * scale) * static_cast<float>(pop);
        const float width =
            std::max(height, (measured.x + 12.0F * scale) * static_cast<float>(pop));
        const Vector2 at = dialPoint(center, -0.75 * std::numbers::pi, radius * 0.98F);
        const double pillAlpha = alpha * std::min(1.0, view.reverseAlpha * 2.0);
        const Rectangle pill = centeredRect(at, width, height);
        drawSoftShadow(pill, height * 0.5F, scale * 0.7F, pillAlpha);
        fillRounded(pill, height * 0.5F, toColor(theme::kRose, pillAlpha));
        if (pop > 0.6) {
            drawCenteredText(font, label, at, size * static_cast<float>(std::min(pop, 1.1)),
                             toColor(theme::kCreamLight, pillAlpha));
        }
    }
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
            presentLoadingStep(0.05 + 0.55 * static_cast<double>(pieceIds_.size()) /
                                          static_cast<double>(catalog.pieces.size()));
            if (std::ranges::any_of(piece.routes, [](const railway::CatalogRoute &route) {
                    return route.risePlates != 0;
                })) {
                slopedPieceIds_.push_back(piece.id);
            }
            if (!piece.divergingModelPath.empty() && !loadTurnoutPose(piece.id, root, piece)) {
                releaseRailModels();
                return false;
            }
        }
    } catch (const std::exception &) {
        releaseRailModels();
        return false;
    }
    return true;
}

/**
 * @brief Charge la voie déviée d'un aiguillage et prépare l'animation de son mécanisme.
 * @param id Identifiant du type, dont la voie directe est déjà dans le cache.
 * @param root Répertoire de l'exécutable et de ses assets.
 * @param piece Définition d'aiguillage du catalogue.
 * @return Vrai si la voie déviée est chargée ; une animation impossible n'est qu'un avertissement
 *         (les poses statiques restent disponibles).
 */
bool RaylibRenderer::loadTurnoutPose(const std::string &id, const std::filesystem::path &root,
                                     const railway::CatalogPiece &piece) {
    const auto path = root / piece.divergingModelPath;
    const std::string key = id + std::string(kDivergingModelSuffix);
    std::error_code fileError;
    if (!std::filesystem::is_regular_file(path, fileError) ||
        !models_.acquire(key, path.string())) {
        return false;
    }
    railModelIds_.push_back(key);
    const auto *straight = dynamic_cast<const RaylibModel *>(models_.get(id));
    const auto *diverging = dynamic_cast<const RaylibModel *>(models_.get(key));
    if (straight == nullptr || diverging == nullptr ||
        !turnouts_.add(id, straight->model(), diverging->model(),
                       (root / piece.modelPath).string())) {
        TraceLog(LOG_WARNING, "TinyTracks: animation de l'aiguillage %s indisponible", id.c_str());
    }
    return true;
}

/**
 * @brief Charge les modèles du matériel roulant : locomotive, wagon, bogie et essieu monté.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Vrai si les quatre modèles sont chargés ; sinon tout le cache ferroviaire est libéré.
 */
bool RaylibRenderer::loadRollingStockModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    for (const auto id : {simulation::kLocomotiveModelId, simulation::kWagonModelId,
                          simulation::kBogieModelId, simulation::kWheelsetModelId}) {
        const auto path = root / "assets/models" / (std::string(id) + ".glb");
        std::error_code fileError;
        if (!std::filesystem::is_regular_file(path, fileError) ||
            !models_.acquire(std::string(id), path.string())) {
            releaseRailModels();
            return false;
        }
        railModelIds_.push_back(std::string(id));
        cacheBodyBounds(std::string(id));
    }
    // Voitures des routes (P8.A3) : facultatives, une voiture sans modèle n'est pas dessinée.
    std::vector<std::string_view> optional;
    for (const auto &car : simulation::kCarModels) {
        optional.push_back(car.body);
        optional.push_back(car.trim);
    }
    {
        for (const auto id : optional) {
            const auto path = root / "assets/models" / (std::string(id) + ".glb");
            std::error_code fileError;
            if (std::filesystem::is_regular_file(path, fileError) &&
                models_.acquire(std::string(id), path.string())) {
                railModelIds_.push_back(std::string(id));
            } else {
                TraceLog(LOG_WARNING, "TinyTracks: modele %s indisponible",
                         std::string(id).c_str());
            }
        }
    }
    return true;
}

/**
 * @brief Donne le préfixe des fichiers et des identifiants de cache d'un style d'ouvrage.
 * @param style Style connu.
 * @return « support_ » pour le bois et laiton, « support_tb_ » pour les briques grises.
 */
std::string_view RaylibRenderer::supportPrefix(settings::StructureStyle style) noexcept {
    return style == settings::StructureStyle::TrixBrix ? "support_tb_" : "support_";
}

/**
 * @brief Charge les éléments de support des deux styles d'ouvrage.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Aucun (void) ; un style incomplet est journalisé et libéré, le bois servant de repli.
 */
void RaylibRenderer::loadSupportModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    for (const auto style : settings::structureStyleChoices()) {
        const auto prefix = std::string(supportPrefix(style));
        std::vector<std::string> loaded;
        bool complete = true;
        for (const auto element : railway::kSupportElements) {
            const auto id = prefix + std::string(railway::supportElementName(element));
            const auto path = root / "assets/models" / (id + ".glb");
            std::error_code fileError;
            if (!std::filesystem::is_regular_file(path, fileError) ||
                !models_.acquire(id, path.string())) {
                complete = false;
                break;
            }
            loaded.push_back(id);
        }
        if (!complete) {
            for (const auto &id : loaded) {
                models_.release(id);
            }
            TraceLog(LOG_WARNING, "TinyTracks: supports %s* indisponibles%s", prefix.c_str(),
                     style == settings::StructureStyle::WoodBrass ? "" : ", repli sur le bois");
            continue;
        }
        railModelIds_.insert(railModelIds_.end(), loaded.begin(), loaded.end());
        supportStylesReady_[static_cast<std::size_t>(style)] = true;
    }
}

/**
 * @brief Résout les modèles des éléments de support du style demandé.
 * @param style Style choisi par le joueur.
 * @return Modèles dans l'ordre de SupportElement ; ceux du bois si le style demandé n'est pas
 *         chargé, tous nuls si aucun style ne l'est.
 */
std::array<const Model *, railway::kSupportElementCount>
RaylibRenderer::supportElements(settings::StructureStyle style) const {
    std::array<const Model *, railway::kSupportElementCount> result{};
    auto chosen = style;
    if (!supportStylesReady_[static_cast<std::size_t>(chosen)]) {
        chosen = settings::StructureStyle::WoodBrass;
    }
    if (!supportStylesReady_[static_cast<std::size_t>(chosen)]) {
        return result;
    }
    const auto prefix = std::string(supportPrefix(chosen));
    for (std::size_t index = 0; index < railway::kSupportElements.size(); ++index) {
        const auto *resource = dynamic_cast<const RaylibModel *>(models_.get(
            prefix + std::string(railway::supportElementName(railway::kSupportElements[index]))));
        result[index] = resource == nullptr ? nullptr : &resource->model();
    }
    return result;
}

/**
 * @brief Énumère les identifiants de cache des modèles du pont d'un style d'ouvrage.
 * @param style Style connu.
 * @return Travées ou panneaux, extrémité (bois) puis éléments de pile.
 */
std::vector<std::string> RaylibRenderer::bridgeModelIds(settings::StructureStyle style) {
    std::vector<std::string> ids;
    const bool truss = style == settings::StructureStyle::TrixBrix;
    const std::string prefix = truss ? "bridge_tb_" : "bridge_";
    for (const auto &deck : railway::kBridgeDeckModels) {
        const std::string_view span = deck.span;
        if (!truss) {
            ids.push_back(prefix + std::string(span));
            continue;
        }
        for (const auto panel : {railway::TrussPanel::Through, railway::TrussPanel::End,
                                 railway::TrussPanel::Exit, railway::TrussPanel::Single}) {
            ids.push_back(prefix + std::string(span) +
                          std::string(railway::trussPanelSuffix(panel)));
        }
    }
    if (!truss) {
        ids.push_back(prefix + "end");
    }
    for (const auto element : railway::kPierElements) {
        ids.push_back(prefix + "pier_" + std::string(railway::pierElementName(element)));
    }
    return ids;
}

/**
 * @brief Charge les modèles du pont des deux styles d'ouvrage.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Aucun (void) ; un style incomplet est journalisé et libéré, le bois servant de repli.
 */
void RaylibRenderer::loadBridgeModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    for (const auto style : settings::structureStyleChoices()) {
        std::vector<std::string> loaded;
        bool complete = true;
        for (const auto &id : bridgeModelIds(style)) {
            const auto path = root / "assets/models" / (id + ".glb");
            std::error_code fileError;
            if (!std::filesystem::is_regular_file(path, fileError) ||
                !models_.acquire(id, path.string())) {
                complete = false;
                TraceLog(LOG_WARNING, "TinyTracks: modele de pont %s.glb indisponible", id.c_str());
                break;
            }
            loaded.push_back(id);
        }
        if (!complete) {
            for (const auto &id : loaded) {
                models_.release(id);
            }
            continue;
        }
        railModelIds_.insert(railModelIds_.end(), loaded.begin(), loaded.end());
        bridgeStylesReady_[static_cast<std::size_t>(style)] = true;
    }
}

/**
 * @brief Résout les modèles du pont du style demandé.
 * @param style Style choisi par le joueur.
 * @return Modèles du style ; ceux du bois si le style demandé n'est pas chargé, tous nuls si
 *         aucun style ne l'est.
 */
BridgeModels RaylibRenderer::bridgeModels(settings::StructureStyle style) const {
    BridgeModels result{};
    auto chosen = style;
    if (!bridgeStylesReady_[static_cast<std::size_t>(chosen)]) {
        chosen = settings::StructureStyle::WoodBrass;
    }
    if (!bridgeStylesReady_[static_cast<std::size_t>(chosen)]) {
        return result;
    }
    const auto modelOf = [this](const std::string &id) -> const Model * {
        const auto *resource = dynamic_cast<const RaylibModel *>(models_.get(id));
        return resource == nullptr ? nullptr : &resource->model();
    };
    const bool truss = chosen == settings::StructureStyle::TrixBrix;
    const std::string prefix = truss ? "bridge_tb_" : "bridge_";
    for (std::size_t kind = 0; kind < railway::kBridgeDeckModels.size(); ++kind) {
        for (std::size_t panel = 0; panel < result.decks[kind].size(); ++panel) {
            const auto suffix =
                truss ? railway::trussPanelSuffix(static_cast<railway::TrussPanel>(panel))
                      : std::string_view{};
            result.decks[kind][panel] = modelOf(
                prefix + std::string(railway::kBridgeDeckModels[kind].span) + std::string(suffix));
        }
    }
    result.end = truss ? nullptr : modelOf(prefix + "end");
    for (std::size_t index = 0; index < railway::kPierElements.size(); ++index) {
        result.pier[index] =
            modelOf(prefix + "pier_" +
                    std::string(railway::pierElementName(railway::kPierElements[index])));
    }
    return result;
}

/**
 * @brief Libère les modèles ferroviaires et leurs descripteurs de cache.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::releaseRailModels() noexcept {
    turnouts_.release();
    for (const auto &id : railModelIds_) {
        models_.release(id);
    }
    railModelIds_.clear();
    supportStylesReady_.fill(false);
    bridgeStylesReady_.fill(false);
    pieceIds_.clear();
    slopedPieceIds_.clear();
    bodyBounds_.clear();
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
    // Vue de profil des pièces en pente : observateur à l'est de la voie (qui monte vers -Z),
    // tourné de 25 degrés vers son pied, et plus bas que les autres vignettes.
    constexpr float kSlopedYaw = 65.0F * DEG2RAD;
    constexpr float kSlopedPitch = 0.42F;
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
        // Une pièce en pente est vue de profil, un peu de face et de plus bas : sa montée se lit
        // d'un coup d'œil et la distingue du droit.
        const bool sloped = std::ranges::find(slopedPieceIds_, id) != slopedPieceIds_.end();
        const Camera3D camera = sloped ? frameBox(box, kSlopedYaw, kSlopedPitch).camera
                                       : frameBox(box, bestYaw + kYawOffset, kPitch).camera;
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
 * @brief Lit les réglages de développement : TINYTRACKS_AMBIENCE (afternoon, morning,
 *        evening), TINYTRACKS_RENDER_QUALITY (high, medium, low) et TINYTRACKS_FRAME_STATS=1.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::readDevelopmentOverrides() {
#ifndef __EMSCRIPTEN__
    if (const auto preset = parseAmbiencePreset(environmentValue("TINYTRACKS_AMBIENCE"))) {
        renderSettings_.ambience = *preset;
    }
    if (const auto quality = parseRenderQuality(environmentValue("TINYTRACKS_RENDER_QUALITY"))) {
        renderSettings_.quality = *quality;
    }
    frameStats_ = environmentValue("TINYTRACKS_FRAME_STATS") == "1";
#endif
}

/**
 * @brief Mémorise la boîte englobante locale d'une caisse pour son ombre de contact.
 * @param id Identifiant du modèle dans le cache.
 * @return Aucun (void).
 */
void RaylibRenderer::cacheBodyBounds(const std::string &id) {
    const auto *resource = dynamic_cast<const RaylibModel *>(models_.get(id));
    if (resource != nullptr && isVehicleBody(id)) {
        bodyBounds_.insert_or_assign(id, GetModelBoundingBox(resource->model()));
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
        // La police d'abord : l'écran de chargement s'affiche pendant tout le reste.
        if (!loadFont(GetApplicationDirectory())) {
            TraceLog(LOG_ERROR, "TinyTracks: police de l'interface indisponible");
            close();
            return false;
        }
        presentLoadingStep(0.02);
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
        presentLoadingStep(0.7);
        // Les supports ne sont pas indispensables : sans eux, les voies restent jouables.
        loadSupportModels(GetApplicationDirectory());
        presentLoadingStep(0.76);
        // Le pont non plus : sans ses modèles, les rails pontés restent dessinés nus.
        loadBridgeModels(GetApplicationDirectory());
        presentLoadingStep(0.82);
        if (!renderThumbnails()) {
            TraceLog(LOG_ERROR, "TinyTracks: vignettes des pieces impossibles a creer");
            close();
            return false;
        }
        if (!renderSettingsChosen_) {
            renderSettings_ = defaultRenderSettings(kConstrainedDevice);
        }
        readDevelopmentOverrides();
        createGlowTexture();
        presentLoadingStep(0.9);
        // Sans shaders, le jeu reste jouable avec le rendu plat de Raylib.
        if (!pipeline_.load(std::filesystem::path(GetApplicationDirectory()) / "assets/shaders",
                            renderSettings_)) {
            TraceLog(LOG_WARNING, "TinyTracks: rendu jouet indisponible, rendu plat de repli");
        }
        presentLoadingStep(1.0);
        // L'écran reste par-dessus les premières images du plateau, puis s'efface en fondu.
        loading_.finish();
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        SetWindowMinSize(320, 240);
#endif
#ifndef __EMSCRIPTEN__
        // La mesure du temps par image exige une boucle non bridée.
        SetTargetFPS(frameStats_ ? 0 : 60);
#endif
    }
    return open_;
}

/**
 * @brief Crée la texture des halos lumineux : dégradé radial gaussien blanc, transparent sur
 *        les bords, filtré bilinéairement.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::createGlowTexture() {
    constexpr int kSize = 64;
    Image image = GenImageColor(kSize, kSize, BLANK);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float dx = (static_cast<float>(x) + 0.5F) / (kSize * 0.5F) - 1.0F;
            const float dy = (static_cast<float>(y) + 0.5F) / (kSize * 0.5F) - 1.0F;
            const float r2 = dx * dx + dy * dy;
            // Cœur gaussien et queue douce, nul au bord du carré.
            const float edge = std::clamp((1.0F - r2) * 4.0F, 0.0F, 1.0F);
            const float alpha =
                (0.75F * std::exp(-r2 * 9.0F) + 0.25F * std::exp(-r2 * 2.5F)) * edge;
            ImageDrawPixel(&image, x, y,
                           Color{255, 255, 255, static_cast<unsigned char>(alpha * 255.0F)});
        }
    }
    glowTexture_ = LoadTextureFromImage(image);
    UnloadImage(image);
    if (glowTexture_.id != 0) {
        SetTextureFilter(glowTexture_, TEXTURE_FILTER_BILINEAR);
    }
}

/**
 * @brief Tient à jour la texture des traces dans la neige.
 * @param frame Image donnant la carte, les lignes modifiées et l'état des traces.
 * @return Aucun (void).
 */
void RaylibRenderer::updateSnowTracks(const RenderFrame &frame) {
    const auto *map = frame.snowTracks;
    if (map == nullptr) {
        pipeline_.setSnowTracks(0U, 1.0F);
        return;
    }
    constexpr int kSide = static_cast<int>(kSnowTrackResolution);
    const auto texels = map->texels();
    if (snowTracksTexture_.id == 0) {
        // LoadTextureFromImage copie les texels sans les modifier.
        Image image{const_cast<std::uint8_t *>(texels.data()), kSide, kSide, 1,
                    PIXELFORMAT_UNCOMPRESSED_GRAYSCALE};
        snowTracksTexture_ = LoadTextureFromImage(image);
        if (snowTracksTexture_.id != 0) {
            SetTextureFilter(snowTracksTexture_, TEXTURE_FILTER_BILINEAR);
            SetTextureWrap(snowTracksTexture_, TEXTURE_WRAP_CLAMP);
        }
    } else if (frame.snowTrackRows.count > 0) {
        const std::size_t first = std::min(frame.snowTrackRows.first, kSnowTrackResolution - 1);
        const std::size_t count = std::min(frame.snowTrackRows.count, kSnowTrackResolution - first);
        UpdateTextureRec(snowTracksTexture_,
                         Rectangle{0.0F, static_cast<float>(first), static_cast<float>(kSide),
                                   static_cast<float>(count)},
                         texels.data() + first * kSnowTrackResolution);
    }
    pipeline_.setSnowTracks(frame.snowTracksOn ? snowTracksTexture_.id : 0U,
                            static_cast<float>(map->halfExtent()));
}

/**
 * @brief Ferme la fenêtre et les ressources du socle.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::close() noexcept {
    if (open_) {
        // Détruire les ressources GPU AVANT le contexte Raylib.
        pipeline_.release();
        if (glowTexture_.id != 0) {
            UnloadTexture(glowTexture_);
            glowTexture_ = {};
        }
        if (snowTracksTexture_.id != 0) {
            UnloadTexture(snowTracksTexture_);
            snowTracksTexture_ = {};
        }
        releaseInterface();
        releaseRailModels();
        models_.release("prototype.pastel");
        prototypeReady_ = false;
        CloseWindow();
        open_ = false;
    }
}

/**
 * @brief Change l'ambiance et la qualité du rendu choisies dans le menu Options.
 * @param settings Ambiance et niveau de qualité à appliquer, y compris avant open().
 * @return Aucun (void).
 */
void RaylibRenderer::applyRenderSettings(const RenderSettings &settings) {
    renderSettings_ = settings;
    renderSettingsChosen_ = true;
    if (pipeline_.ready()) {
        pipeline_.applySettings(settings);
    }
}

/**
 * @brief Consulte les réglages de rendu actifs.
 * @param none Aucun paramètre.
 * @return Ambiance et niveau de qualité.
 */
const RenderSettings &RaylibRenderer::renderSettings() const noexcept {
    return renderSettings_;
}

/**
 * @brief Consulte les réglages de rendu actifs pour la session.
 * @param none Aucun paramètre.
 * @return Ambiance et niveau de qualité actifs.
 */
std::optional<RenderSettings> RaylibRenderer::activeRenderSettings() const {
    return renderSettings_;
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
    // Le dessin est suspendu tant que la fenêtre n'existe pas : aucune entrée à lire.
    if (!open_) {
        return {};
    }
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
    // Touches réaffectables : l'état de chaque touche connue est relu, puis traduit selon les
    // affectations ; la répétition automatique fait monter la consigne de vitesse en continu.
    platform::KeyboardSample keys;
    for (std::size_t index = 0; index < settings::kKeyCount; ++index) {
        const int code = platform::kRaylibKeyCodes[index];
        keys.pressed.set(index, IsKeyPressed(code));
        keys.repeated.set(index, IsKeyPressedRepeat(code));
    }
    keys.control = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    keys.shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    keys.escape = IsKeyPressed(KEY_ESCAPE);
    platform::applyKeyboard(bindings_, keys, raw);
    // Première touche connue de la file de l'image, pour la navigation et la capture du menu.
    for (int code = GetKeyPressed(); code != KEY_NULL; code = GetKeyPressed()) {
        if (const auto key = platform::keyFromRaylibCode(code)) {
            raw.pressedKey = settings::KeyChord{*key, keys.control};
            break;
        }
    }
    return raw;
}

/**
 * @brief Installe les affectations du clavier utilisées par sampleInput.
 * @param bindings Affectations courantes du joueur, copiées.
 * @return Aucun (void).
 */
void RaylibRenderer::setKeyBindings(const settings::KeyBindings &bindings) noexcept {
    bindings_ = bindings;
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
 * @brief Fait évoluer en douceur la force du flou et l'opacité de la grille.
 * @param frame Données de présentation, dont l'état de construction.
 * @return Aucun (void).
 */
void RaylibRenderer::updateEasing(const RenderFrame &frame) {
    // Construction : barre ouverte, pièce en main ou sélection au rectangle. Le flou de maquette
    // est alors réduit pour garder l'aperçu lisible jusqu'aux bords, et la grille apparaît.
    const bool building = frame.toolbar.open || frame.preview.has_value() ||
                          !frame.liftedRails.empty() || frame.selectionBox.has_value();
    const float seconds = std::clamp(GetFrameTime(), 0.0F, 0.1F);
    const float weight = 1.0F - std::exp(-kEasingRate * seconds);
    tiltStrength_ += ((building ? kBuildingTiltStrength : 1.0F) - tiltStrength_) * weight;
    gridAlpha_ += ((building ? 1.0F : 0.0F) - gridAlpha_) * weight;
}

/**
 * @brief Journalise toutes les cinq secondes le temps moyen par image si demandé.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::updateFrameStatistics() {
    if (!frameStats_) {
        return;
    }
    const double seconds = GetFrameTime();
    if (seconds <= 0.0) {
        return;
    }
    if (statsFrames_ == 0) {
        statsShortest_ = seconds;
        statsLongest_ = seconds;
    }
    statsSeconds_ += seconds;
    ++statsFrames_;
    statsShortest_ = std::min(statsShortest_, seconds);
    statsLongest_ = std::max(statsLongest_, seconds);
    if (statsSeconds_ >= 5.0) {
        TraceLog(LOG_INFO,
                 "TinyTracks: %d images en %.2f s, moyenne %.3f ms (min %.3f, max %.3f), %dx%d, "
                 "qualite %d, MSAA %d, ombres %d",
                 statsFrames_, statsSeconds_, 1000.0 * statsSeconds_ / statsFrames_,
                 1000.0 * statsShortest_, 1000.0 * statsLongest_, GetRenderWidth(),
                 GetRenderHeight(), static_cast<int>(renderSettings_.quality),
                 pipeline_.activeMsaaSamples(), pipeline_.shadowMapSize());
        statsSeconds_ = 0.0;
        statsFrames_ = 0;
    }
}

/**
 * @brief Dessine la scène 3D par la chaîne « jouet » : ombre, scène MSAA, flou de maquette.
 * @param frame Données de présentation de l'image.
 * @param prototype Modèle du diorama, ou nullptr.
 * @return Aucun (void).
 */
void RaylibRenderer::drawToyWorld(const RenderFrame &frame, const Model *prototype) {
    if (frame.ambience) {
        pipeline_.setAmbience(*frame.ambience);
    }
    const auto supports = supportElements(frame.structureStyle);
    const auto bridges = bridgeModels(frame.structureStyle);
    const Camera3D camera = sceneCamera(frame);
    const int width = std::max(GetRenderWidth(), 1);
    const int height = std::max(GetRenderHeight(), 1);
    // Boîte de tout ce qui peut projeter une ombre : plateau entier, ou socle du diorama.
    const bool board = frame.scene == SceneKind::Board;
    const double half = board ? std::max(frame.boardHalfExtent, 1.0) : 5.0;
    ShadowFitInput fit;
    fit.camera = frame.camera;
    fit.aspect = static_cast<double>(width) / static_cast<double>(height);
    fit.towardSun = sunDirection(pipeline_.ambience());
    fit.receiverTop = 1.6;
    fit.sceneMin = {-half, -0.5, board ? -half : -4.0};
    fit.sceneMax = {half, 3.0, board ? half : 4.0};
    fit.mapSize = std::max(pipeline_.shadowMapSize(), 2);
    const auto frustum = fitShadowFrustum(fit);
    const auto contacts = collectContactShadows(frame, bodyBounds_, toRaylib(frame.camera.target));
    pipeline_.beginFrame(width, height, camera, frustum, contacts);
    if (pipeline_.beginShadowPass()) {
        drawWorldContent(frame, prototype, models_, turnouts_, pipeline_, true, gridAlpha_,
                         supports, bridges);
        pipeline_.endShadowPass();
    }
    // Fond hors du plateau teinté par l'heure : crème le jour, bleu nuit la nuit.
    const auto &tint = pipeline_.ambience().backgroundTint;
    const Color base = toColor(ui::theme::kBackground);
    const auto shade = [](unsigned char channel, float factor) {
        return static_cast<unsigned char>(
            std::clamp(static_cast<float>(channel) * factor, 0.0F, 255.0F));
    };
    // Lumières de nuit (P8.B2) : phares et lanternes éclairent la scène dans le shader ; les
    // plus proches du point regardé sont retenues.
    const auto lights = collectNightLights(frame, bodyBounds_);
    const float night = pipeline_.ambience().nightGlow;
    pipeline_.setLocalLights(localLightsFor(lights, night, frame.camera.target, kMaxLocalLights));
    updateSnowTracks(frame);
    pipeline_.beginScenePass(
        Color{shade(base.r, tint.r), shade(base.g, tint.g), shade(base.b, tint.b), base.a});
    drawWorldContent(frame, prototype, models_, turnouts_, pipeline_, false, gridAlpha_, supports,
                     bridges);
    // Ampoules, puis leurs halos doux, après tous les objets opaques de la scène.
    drawNightLights(lights, night);
    drawGlows(frame, lights, camera, glowTexture_, night);
    drawWeather(frame, camera, glowTexture_, night);
    pipeline_.endScenePass();
    pipeline_.preparePostProcess(tiltStrength_);
}

/**
 * @brief Dessine la scène par la chaîne « jouet », puis l'interface nette par-dessus.
 * @param frame Données de présentation de l'image.
 * @return Aucun (void).
 */
void RaylibRenderer::draw(const RenderFrame &frame) {
    if (!open_ || !IsWindowReady()) {
        return;
    }
    updateFrameStatistics();
    updateEasing(frame);
    const auto *resource = prototypeReady_
                               ? dynamic_cast<const RaylibModel *>(models_.get("prototype.pastel"))
                               : nullptr;
    const Model *prototype = resource ? &resource->model() : nullptr;
    if (pipeline_.ready()) {
        // Passes hors écran avant l'image : carte d'ombre puis scène MSAA résolue.
        drawToyWorld(frame, prototype);
    }
    BeginDrawing();
    ClearBackground(toColor(ui::theme::kBackground));
    const Camera3D camera = sceneCamera(frame);
    if (pipeline_.ready()) {
        // Composition étalonnée de la scène floutée hors de la bande nette.
        pipeline_.composite();
    } else {
        BeginMode3D(camera);
        drawWorldContent(frame, prototype, models_, turnouts_, pipeline_, false, 1.0F,
                         supportElements(frame.structureStyle), bridgeModels(frame.structureStyle));
        EndMode3D();
    }
    // Mode contemplation (P8.B3) : ni interface ni marqueur, seulement le voile des fondus.
    if (frame.contemplation) {
        const auto alpha = static_cast<unsigned char>(std::clamp(frame.veil, 0.0F, 1.0F) * 255.0F);
        if (alpha > 0) {
            DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Color{30, 26, 42, alpha});
        }
        drawLoadingOverlay();
        EndDrawing();
        return;
    }
    // Interface 2D par-dessus le post-traitement : jamais floutée ni étalonnée.
    if (frame.selectedGround) {
        const Vector2 screen = GetWorldToScreen(toRaylib(*frame.selectedGround), camera);
        DrawCircleLines(static_cast<int>(screen.x), static_cast<int>(screen.y), 12.0F, ORANGE);
    }
    drawSelectionBox(frame);
    drawToolbar(frame, thumbnails_, font_);
    // Sous le menu Options : son voile le couvre pendant que le cadran s'efface.
    drawSpeedometer(frame, font_, fontReady_);
    drawSkyClock(frame, font_, fontReady_);
    if (fontReady_) {
        drawTooltip(frame, font_);
        // Le menu Options passe par-dessus tout le jeu, le message de stockage par-dessus lui.
        drawOptionsMenu(frame, font_);
        drawToast(frame, font_);
    }
    drawLoadingOverlay();
    EndDrawing();
}

/**
 * @brief Affiche une image de l'écran de chargement entre deux étapes du chargement.
 * @param progress Part chargée, de 0 à 1.
 * @return Aucun (void).
 */
void RaylibRenderer::presentLoadingStep(double progress) {
    loading_.setProgress(progress);
    loading_.update(GetFrameTime());
    BeginDrawing();
    ClearBackground(toColor(ui::theme::kBackground));
    drawLoadingScreen(loading_, font_, fontReady_);
    EndDrawing();
}

/**
 * @brief Fait avancer et dessine l'écran de chargement par-dessus le plateau, jusqu'à la fin de
 *        son fondu.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::drawLoadingOverlay() {
    if (!loading_.active()) {
        return;
    }
    loading_.update(GetFrameTime());
    drawLoadingScreen(loading_, font_, fontReady_);
}

} // namespace tinytracks::rendering
