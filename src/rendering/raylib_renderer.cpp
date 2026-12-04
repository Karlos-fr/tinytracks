/**
 * @file raylib_renderer.cpp
 * @brief Possède la fenêtre Raylib : chargement des ressources (modèles, police, vignettes,
 *        shaders), entrées, et orchestration de chaque image (scène « jouet », interface 2D,
 *        écran de chargement).
 */
#include "rendering/raylib_renderer.hpp"

#include "platform/common/keyboard_bindings.hpp"
#include "rendering/asset_files.hpp"
#include "rendering/draw_effects.hpp"
#include "rendering/draw_helpers.hpp"
#include "rendering/draw_interface.hpp"
#include "rendering/shadow_fit.hpp"
#include "simulation/traffic.hpp"
#include "simulation/train.hpp"
#include "ui/theme.hpp"
#include "world/trees.hpp"

#include <raylib.h>
#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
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

/** @brief Force du flou de maquette pendant la construction, pour un aperçu lisible. */
constexpr float kBuildingTiltStrength = 0.4F;

/**
 * @brief Construit la caméra orthographique Raylib de l'image.
 * @param frame Données de caméra de l'image.
 * @return Caméra 3D orthographique.
 */
Camera3D sceneCamera(const tinytracks::rendering::RenderFrame &frame) noexcept {
    using tinytracks::rendering::drawing::toRaylib;
    return {toRaylib(frame.camera.position),
            toRaylib(frame.camera.target),
            {0.0F, 1.0F, 0.0F},
            static_cast<float>(frame.camera.verticalSize),
            CAMERA_ORTHOGRAPHIC};
}

/**
 * @brief Cadre une boîte englobante sous une caméra orthographique de trois-quarts.
 * @param box Boîte englobante du modèle, en unités du monde.
 * @param yaw Azimut de l'observateur autour de Y, en radians.
 * @param pitch Inclinaison de l'observateur au-dessus du sol, en radians.
 * @return Caméra orthographique centrée sur la projection de la boîte, dont fovy est la hauteur
 *         visible en unités du monde, avec une petite marge.
 */
Camera3D frameBox(const BoundingBox &box, float yaw, float pitch) {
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
    return {Vector3Add(target, Vector3Scale(toViewer, 50.0F)), target, up, extent,
            CAMERA_ORTHOGRAPHIC};
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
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
 * @brief Lit le catalogue distribué et prépare la liste des pièces à charger par étapes.
 * @param none Aucun paramètre.
 * @return Vrai si le catalogue est lisible et valide.
 */
bool RaylibRenderer::readRailCatalog() {
    loadingPieces_.clear();
    loadingIndex_ = 0;
    const auto source = readAsset(assetRoot_ / "assets/rail_catalog.json");
    if (!source) {
        return false;
    }
    try {
        loadingPieces_ = railway::parseRailCatalog(*source).pieces;
    } catch (const std::exception &) {
        return false;
    }
    return !loadingPieces_.empty();
}

/**
 * @brief Charge le modèle d'une pièce du catalogue et, pour un aiguillage, ses autres poses.
 * @param piece Définition du catalogue.
 * @return Vrai si la pièce possède un modèle utilisable ; sinon tout le cache ferroviaire est
 *         libéré.
 */
bool RaylibRenderer::loadRailModel(const railway::CatalogPiece &piece) {
    const auto path = assetRoot_ / piece.modelPath;
    if (!assetExists(path) || !models_.acquire(piece.id, path.string())) {
        releaseRailModels();
        return false;
    }
    railModelIds_.push_back(piece.id);
    pieceIds_.push_back(piece.id);
    if (std::ranges::any_of(piece.routes, [](const railway::CatalogRoute &route) {
            return route.risePlates != 0;
        })) {
        slopedPieceIds_.push_back(piece.id);
    }
    if (!piece.divergingModelPath.empty() && !loadTurnoutPose(piece.id, assetRoot_, piece)) {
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
    if (!assetExists(path) || !models_.acquire(key, path.string())) {
        return false;
    }
    railModelIds_.push_back(key);
    // Troisième pose de l'aiguillage triple (position droite), chargée de la même façon.
    const Model *right = nullptr;
    if (!piece.divergingRightModelPath.empty()) {
        const auto rightPath = root / piece.divergingRightModelPath;
        const std::string rightKey = id + std::string(kDivergingRightModelSuffix);
        if (!assetExists(rightPath) || !models_.acquire(rightKey, rightPath.string())) {
            return false;
        }
        railModelIds_.push_back(rightKey);
        right = drawing::findModel(models_, rightKey);
        if (right == nullptr) {
            return false;
        }
    }
    // Quatrième pose d'une pièce en réseau (N6, position diverging_far), chargée de même.
    const Model *fourth = nullptr;
    if (!piece.divergingFarModelPath.empty()) {
        const auto farPath = root / piece.divergingFarModelPath;
        const std::string farKey = id + std::string(kDivergingFarModelSuffix);
        if (!assetExists(farPath) || !models_.acquire(farKey, farPath.string())) {
            return false;
        }
        railModelIds_.push_back(farKey);
        fourth = drawing::findModel(models_, farKey);
        if (fourth == nullptr) {
            return false;
        }
    }
    const Model *straight = drawing::findModel(models_, id);
    const Model *diverging = drawing::findModel(models_, key);
    if (straight == nullptr || diverging == nullptr ||
        !turnouts_.add(id, *straight, *diverging, (root / piece.modelPath).string(), right,
                       fourth)) {
        TraceLog(LOG_WARNING, "TinyTracks: animation de l'aiguillage %s indisponible", id.c_str());
    }
    return true;
}

/**
 * @brief Charge les modèles du matériel roulant : locomotive, wagon, bogie et essieu monté ; puis
 *        la vapeur (N2), les wagons de N3.2 et les voitures des routes (P8.A3), facultatifs.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Vrai si les quatre modèles du matériel roulant sont chargés ; sinon tout le cache
 *         ferroviaire est libéré.
 */
bool RaylibRenderer::loadRollingStockModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    for (const auto id : {simulation::kLocomotiveModelId, simulation::kWagonModelId,
                          simulation::kBogieModelId, simulation::kWheelsetModelId}) {
        const auto path = root / "assets/models" / (std::string(id) + ".glb");
        if (!assetExists(path) || !models_.acquire(std::string(id), path.string())) {
            releaseRailModels();
            return false;
        }
        railModelIds_.push_back(std::string(id));
        cacheBodyBounds(std::string(id));
    }
    // Vapeur (N2) et voitures des routes (P8.A3) : facultatives, une pièce sans modèle n'est pas
    // dessinée.
    std::vector<std::string_view> optional(simulation::kSteamModelIds.begin(),
                                           simulation::kSteamModelIds.end());
    // Wagons de N3.2 (citerne, tombereau, voiture), facultatifs comme la vapeur.
    optional.insert(optional.end(), simulation::kExtraWagonModelIds.begin(),
                    simulation::kExtraWagonModelIds.end());
    for (const auto &car : simulation::kCarModels) {
        optional.push_back(car.body);
        optional.push_back(car.trim);
    }
    for (const auto id : optional) {
        const auto path = root / "assets/models" / (std::string(id) + ".glb");
        if (assetExists(path) && models_.acquire(std::string(id), path.string())) {
            railModelIds_.push_back(std::string(id));
            cacheBodyBounds(std::string(id));
        } else {
            TraceLog(LOG_WARNING, "TinyTracks: modele %s indisponible", std::string(id).c_str());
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
            if (!assetExists(path) || !models_.acquire(id, path.string())) {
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
        result[index] = drawing::findModel(
            models_,
            prefix + std::string(railway::supportElementName(railway::kSupportElements[index])));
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
            if (!assetExists(path) || !models_.acquire(id, path.string())) {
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
    const auto modelOf = [this](const std::string &id) { return drawing::findModel(models_, id); };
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
 * @brief Charge les parties des arbres (N4.2) et le tapis de feuilles, facultatifs : un arbre
 *        sans modèle est dessiné par l'aperçu de son essence.
 * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
 * @return Aucun (void).
 */
void RaylibRenderer::loadTreeModels(std::string_view applicationDirectory) {
    const std::filesystem::path root(applicationDirectory);
    const auto acquire = [this, &root](const std::string &id) -> const Model * {
        const auto path = root / "assets/models" / (id + ".glb");
        if (!assetExists(path) || !models_.acquire(id, path.string())) {
            return nullptr;
        }
        railModelIds_.push_back(id);
        return drawing::findModel(models_, id);
    };
    treeModels_ = {};
    int missing = 0;
    for (const auto species : world::treeSpeciesList()) {
        const auto speciesIndex = static_cast<std::size_t>(species);
        for (std::size_t variant = 0; variant < world::kTreeVariantCount; ++variant) {
            auto &models = treeModels_.variants[speciesIndex][variant];
            for (std::size_t part = 0; part < world::kTreePartCount; ++part) {
                const auto kind = static_cast<world::TreePart>(part);
                models.parts[part] = acquire(world::treeModelId(species, variant, kind));
                // Fleurs et fruits n'existent que pour le fruitier et le buisson.
                const bool expected =
                    world::treeTraits(species).flowering ||
                    (kind != world::TreePart::Blossom && kind != world::TreePart::Fruit);
                missing += expected && models.parts[part] == nullptr ? 1 : 0;
            }
            // Centre et portée du feuillage : les parties qui disparaissent s'y rassemblent.
            if (const Model *leaves =
                    models.parts[static_cast<std::size_t>(world::TreePart::Leaves)]) {
                const BoundingBox box = GetModelBoundingBox(*leaves);
                models.crown = {(box.min.x + box.max.x) * 0.5F, (box.min.y + box.max.y) * 0.5F,
                                (box.min.z + box.max.z) * 0.5F};
                models.reach = std::max({std::abs(box.min.x), std::abs(box.max.x),
                                         std::abs(box.min.z), std::abs(box.max.z), 0.3F});
            }
        }
    }
    treeModels_.carpet = acquire(std::string(world::kLeafCarpetModelId));
    if (missing > 0 || treeModels_.carpet == nullptr) {
        TraceLog(LOG_WARNING, "TinyTracks: %d parties d'arbres indisponibles", missing);
    }
}

/**
 * @brief Résout une fois, après le chargement, les modèles des supports et du pont de chaque
 *        style (N1.1) : l'image n'assemble plus de noms ni ne cherche dans le cache.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::cacheStructureModels() {
    for (const auto style : settings::structureStyleChoices()) {
        const auto index = static_cast<std::size_t>(style);
        if (index < supportCache_.size()) {
            supportCache_[index] = supportElements(style);
            bridgeCache_[index] = bridgeModels(style);
        }
    }
}

/**
 * @brief Prépare la version palette (N1.2) de chaque modèle chargé dans le cache : une primitive
 *        par envoi devient un envoi par modèle. Un modèle impossible à fusionner reste dessiné
 *        primitive par primitive.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::preparePalettes() {
    int prepared = 0;
    const auto prepare = [this, &prepared](std::string_view id) {
        if (const Model *model = drawing::findModel(models_, id)) {
            prepared += pipeline_.preparePalette(*model) ? 1 : 0;
        }
    };
    for (const auto &id : railModelIds_) {
        prepare(id);
    }
    if (prototypeReady_) {
        prepare("prototype.pastel");
    }
    TraceLog(LOG_INFO, "TinyTracks: %d modeles en palette sur %d", prepared,
             static_cast<int>(railModelIds_.size()) + (prototypeReady_ ? 1 : 0));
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
    supportCache_ = {};
    bridgeCache_ = {};
    treeModels_ = {};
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
    if (!assetExists(path)) {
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
 * @brief Charge le logo détouré de l'écran de chargement, avec ses mipmaps pour une réduction
 *        douce ; son absence laisse le titre en texte.
 * @param none Aucun paramètre.
 * @return Vrai si la texture du logo est prête.
 */
bool RaylibRenderer::loadLogo() {
    const auto path = assetRoot_ / "assets/branding/logo_wordmark.png";
    if (!assetExists(path)) {
        return false;
    }
    logoTexture_ = LoadTexture(path.string().c_str());
    if (logoTexture_.id == 0) {
        logoTexture_ = {};
        return false;
    }
    GenTextureMipmaps(&logoTexture_);
    SetTextureFilter(logoTexture_, TEXTURE_FILTER_TRILINEAR);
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
        const Model *found = drawing::findModel(models_, id);
        if (found == nullptr) {
            return false;
        }
        const Model &model = *found;
        const BoundingBox box = GetModelBoundingBox(model);
        // On cherche l'azimut qui remplit le mieux la vignette carrée (pièce dans l'axe de la
        // tuile), puis on le décale un peu pour une pose de trois-quarts plus vivante.
        float bestYaw = 0.0F;
        float bestSize = frameBox(box, 0.0F, kPitch).fovy;
        for (int step = 1; step < 72; ++step) {
            const float yaw = static_cast<float>(step) * 2.5F * DEG2RAD;
            const float size = frameBox(box, yaw, kPitch).fovy;
            if (size < bestSize * 0.999F) {
                bestYaw = yaw;
                bestSize = size;
            }
        }
        // Une pièce en pente est vue de profil, un peu de face et de plus bas : sa montée se lit
        // d'un coup d'œil et la distingue du droit.
        const bool sloped = std::ranges::find(slopedPieceIds_, id) != slopedPieceIds_.end();
        const Camera3D camera = sloped ? frameBox(box, kSlopedYaw, kSlopedPitch)
                                       : frameBox(box, bestYaw + kYawOffset, kPitch);
        const RenderTexture2D texture = LoadRenderTexture(kThumbnailSize, kThumbnailSize);
        if (!IsRenderTextureValid(texture)) {
            return false;
        }
        auto &stored = thumbnails_.emplace(id, texture).first->second;
        BeginTextureMode(stored);
        // Fond transparent teinté crème : le filtrage des bords tend vers le fond des tuiles.
        ClearBackground(drawing::toColor(ui::theme::kCreamLight, 0.0));
        BeginMode3D(camera);
        DrawModel(model, {0.0F, 0.0F, 0.0F}, 1.0F, WHITE);
        EndMode3D();
        EndTextureMode();
        GenTextureMipmaps(&stored.texture);
        SetTextureFilter(stored.texture, TEXTURE_FILTER_TRILINEAR);
    }
    renderVehicleThumbnails();
    return true;
}

/**
 * @brief Rend une vignette 3D transparente de chaque véhicule du groupe « Matériel roulant »
 *        (N3.1), composé de ses pièces sur une voie droite et vu de trois-quarts.
 *
 * Un véhicule dont un modèle manque (modèle facultatif absent) n'a pas de vignette : sa tuile
 * reste lisible par son info-bulle.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::renderVehicleThumbnails() {
    constexpr int kThumbnailSize = 256;
    // Trois-quarts avant, assez haut pour lire la caisse et ses roues.
    constexpr float kYaw = 0.78F;
    constexpr float kPitch = 0.5F;
    for (const auto kind : simulation::kVehicleKinds) {
        const auto parts = simulation::showcaseParts(kind);
        std::vector<std::pair<const Model *, Matrix>> placed;
        BoundingBox box{{1e9F, 0.0F, 1e9F}, {-1e9F, -1e9F, -1e9F}};
        for (const auto &part : parts) {
            const Model *model = drawing::findModel(models_, part.model);
            if (model == nullptr) {
                placed.clear();
                break;
            }
            const Vector3 position{static_cast<float>(part.x), static_cast<float>(part.y),
                                   static_cast<float>(part.z)};
            // Mêmes conventions que le dessin du matériel roulant : roulis, puis cap Raylib -a.
            const Matrix transform =
                MatrixMultiply(MatrixMultiply(MatrixRotateX(-static_cast<float>(part.roll)),
                                              MatrixRotateY(-static_cast<float>(part.yaw))),
                               MatrixTranslate(position.x, position.y, position.z));
            placed.emplace_back(model, transform);
            if (simulation::isBodyModel(part.model)) {
                const BoundingBox local = GetModelBoundingBox(*model);
                box.min = Vector3Min(box.min, Vector3Add(local.min, position));
                box.max = Vector3Max(box.max, Vector3Add(local.max, position));
            }
        }
        if (placed.empty() || box.max.x < box.min.x) {
            continue;
        }
        box.min.y = 0.0F;
        const Camera3D camera = frameBox(box, kYaw, kPitch);
        const RenderTexture2D texture = LoadRenderTexture(kThumbnailSize, kThumbnailSize);
        if (!IsRenderTextureValid(texture)) {
            continue;
        }
        auto &stored =
            thumbnails_.emplace(std::string(simulation::vehicleKey(kind)), texture).first->second;
        BeginTextureMode(stored);
        ClearBackground(drawing::toColor(ui::theme::kCreamLight, 0.0));
        BeginMode3D(camera);
        for (const auto &[model, transform] : placed) {
            // Copie superficielle : seuls les maillages partagés sont dessinés, à leur place.
            Model posed = *model;
            posed.transform = MatrixMultiply(model->transform, transform);
            DrawModel(posed, {0.0F, 0.0F, 0.0F}, 1.0F, WHITE);
        }
        EndMode3D();
        EndTextureMode();
        GenTextureMipmaps(&stored.texture);
        SetTextureFilter(stored.texture, TEXTURE_FILTER_TRILINEAR);
    }
}

/**
 * @brief Libère la police, le logo et les vignettes de l'interface ; à appeler avant
 *        CloseWindow.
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
    if (logoTexture_.id != 0) {
        UnloadTexture(logoTexture_);
        logoTexture_ = {};
    }
}

/**
 * @brief Lit les réglages de développement : TINYTRACKS_AMBIENCE (afternoon, morning,
 *        evening, night, cycle), TINYTRACKS_RENDER_QUALITY (high, medium, low),
 *        TINYTRACKS_FRAME_STATS=1 et TINYTRACKS_SHADOW_CACHE=0.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibRenderer::readDevelopmentOverrides() {
    // Sous le Web, ces variables viennent des paramètres d'URL (platforms/web/game_shell.html).
    if (const auto preset = parseAmbiencePreset(environmentValue("TINYTRACKS_AMBIENCE"))) {
        renderSettings_.ambience = *preset;
    }
    if (const auto quality = parseRenderQuality(environmentValue("TINYTRACKS_RENDER_QUALITY"))) {
        renderSettings_.quality = *quality;
    }
    frameStats_ = environmentValue("TINYTRACKS_FRAME_STATS") == "1";
    // Comparaisons de recette (N1.6) : TINYTRACKS_SHADOW_CACHE=0 redessine la carte à chaque image.
    shadowCaching_ = environmentValue("TINYTRACKS_SHADOW_CACHE") != "0";
}

/**
 * @brief Mémorise la boîte englobante locale d'une caisse pour son ombre de contact.
 * @param id Identifiant du modèle dans le cache.
 * @return Aucun (void).
 */
void RaylibRenderer::cacheBodyBounds(const std::string &id) {
    const Model *model = drawing::findModel(models_, id);
    if (model != nullptr && drawing::isVehicleBody(id)) {
        bodyBounds_.insert_or_assign(id, GetModelBoundingBox(*model));
    }
}

/**
 * @brief Initialise la fenêtre ou le canevas de la plateforme.
 * @param none Aucun paramètre.
 * @return Vrai si Raylib est prêt.
 */
bool RaylibRenderer::open() {
    if (open_ && !loadingPending()) {
        return IsWindowReady();
    }
    if (!open_ && !openWindow()) {
        return false;
    }
    while (loadingPending()) {
        if (!continueLoading()) {
            return false;
        }
    }
    return open_;
}

/**
 * @brief Ouvre la fenêtre et charge la police, puis prépare le chargement par étapes.
 * @param none Aucun paramètre.
 * @return Vrai si la fenêtre et la police sont prêtes.
 */
bool RaylibRenderer::openWindow() {
    if (open_) {
        return IsWindowReady();
    }
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
#endif
#ifdef __EMSCRIPTEN__
    // Sous le Web, chaque ligne du journal passe par la console du navigateur : les milliers de
    // lignes du chargement des modèles ralentissent le démarrage.
    SetTraceLogLevel(LOG_WARNING);
#endif
#ifdef __ANDROID__
    // Taille nulle : Raylib prend tout l'écran. Une taille fixe 960 × 600 garderait son rapport
    // 1,6 et laisserait des bandes latérales sur un écran plus allongé (20:9, 16:9).
    InitWindow(0, 0, "TinyTracks");
#else
    InitWindow(960, 600, "TinyTracks");
#endif
    open_ = IsWindowReady();
    if (!open_) {
        return false;
    }
    SetExitKey(KEY_NULL);
    assetRoot_ = assetRoot();
    // La police d'abord : l'écran de chargement s'affiche pendant tout le reste.
    if (!loadFont(assetRoot_.string())) {
        TraceLog(LOG_ERROR, "TinyTracks: police de l'interface indisponible");
        close();
        return false;
    }
    // Le logo est facultatif : sans lui, l'écran de chargement écrit le nom du jeu.
    if (!loadLogo()) {
        TraceLog(LOG_WARNING, "TinyTracks: logo de l'ecran de chargement indisponible");
    }
#ifndef __EMSCRIPTEN__
    // La mesure du temps par image exige une boucle non bridée.
    SetTargetFPS(frameStats_ ? 0 : 60);
#endif
    loadStage_ = LoadStage::Prototype;
    presentLoadingStep(0.02);
    return true;
}

/**
 * @brief Indique si des étapes du chargement restent à exécuter.
 * @param none Aucun paramètre.
 * @return Vrai tant que le chargement n'est pas terminé.
 */
bool RaylibRenderer::loadingPending() const noexcept {
    return open_ && loadStage_ != LoadStage::Done;
}

/**
 * @brief Abandonne le chargement après l'absence d'une ressource indispensable.
 * @param message Message du journal, sans accents (sortie console).
 * @return Toujours faux, pour être renvoyé par continueLoading.
 */
bool RaylibRenderer::failLoading(const char *message) {
    TraceLog(LOG_ERROR, "TinyTracks: %s", message);
    loadStage_ = LoadStage::Done;
    close();
    return false;
}

/**
 * @brief Exécute une tranche du chargement et présente une image de l'écran de chargement.
 *
 * Les modèles des pièces sont chargés par lots tant que la tranche ne dépasse pas son budget de
 * temps : sous le Web, chaque tranche rend la main au navigateur, qui affiche l'image (la boucle
 * bloquante d'avant N7.2 ne montrait rien).
 * @param none Aucun paramètre.
 * @return Faux si une ressource indispensable manque ; la fenêtre est alors fermée.
 */
bool RaylibRenderer::continueLoading() {
    // Budget d'une tranche, en secondes : environ deux images à 60 Hz.
    constexpr double kSliceSeconds = 0.03;
    switch (loadStage_) {
    case LoadStage::Prototype: {
        // Le prototype original est facultatif pendant la recette du socle.
        const auto asset = assetRoot_ / "assets/models/pastel.glb";
        if (assetExists(asset)) {
            prototypeReady_ = models_.acquire("prototype.pastel", asset.string()).has_value();
            if (!prototypeReady_) {
                TraceLog(LOG_WARNING, "TinyTracks: impossible de charger le prototype GLB");
            }
        }
        if (!readRailCatalog()) {
            return failLoading("catalogue GLB ferroviaire indisponible");
        }
        loadStage_ = LoadStage::Rails;
        presentLoadingStep(0.05);
        return true;
    }
    case LoadStage::Rails: {
        const double start = GetTime();
        while (loadingIndex_ < loadingPieces_.size()) {
            if (!loadRailModel(loadingPieces_[loadingIndex_])) {
                return failLoading("catalogue GLB ferroviaire indisponible");
            }
            ++loadingIndex_;
            if (GetTime() - start > kSliceSeconds) {
                break;
            }
        }
        const double share = static_cast<double>(loadingIndex_) /
                             static_cast<double>(std::max<std::size_t>(loadingPieces_.size(), 1));
        if (loadingIndex_ >= loadingPieces_.size()) {
            loadingPieces_.clear();
            loadStage_ = LoadStage::RollingStock;
        }
        presentLoadingStep(0.05 + 0.55 * share);
        return true;
    }
    case LoadStage::RollingStock:
        if (!loadRollingStockModels(assetRoot_.string())) {
            return failLoading("modeles du materiel roulant indisponibles");
        }
        loadStage_ = LoadStage::Structures;
        presentLoadingStep(0.7);
        return true;
    case LoadStage::Structures:
        // Les supports ne sont pas indispensables : sans eux, les voies restent jouables.
        loadSupportModels(assetRoot_.string());
        // Le pont non plus : sans ses modèles, les rails pontés restent dessinés nus.
        loadBridgeModels(assetRoot_.string());
        loadStage_ = LoadStage::Trees;
        presentLoadingStep(0.76);
        return true;
    case LoadStage::Trees:
        // Les arbres non plus : sans leurs parties, chacun est dessiné par son aperçu.
        loadTreeModels(assetRoot_.string());
        cacheStructureModels();
        loadStage_ = LoadStage::Thumbnails;
        presentLoadingStep(0.82);
        return true;
    case LoadStage::Thumbnails:
        if (!renderThumbnails()) {
            return failLoading("vignettes des pieces impossibles a creer");
        }
        if (!renderSettingsChosen_) {
            renderSettings_ = defaultRenderSettings(kConstrainedDevice);
        }
        readDevelopmentOverrides();
        createGlowTexture();
        loadStage_ = LoadStage::Pipeline;
        presentLoadingStep(0.9);
        return true;
    case LoadStage::Pipeline:
        // Sans shaders, le jeu reste jouable avec le rendu plat de Raylib.
        if (!pipeline_.load(assetRoot_ / "assets/shaders", renderSettings_)) {
            TraceLog(LOG_WARNING, "TinyTracks: rendu jouet indisponible, rendu plat de repli");
        } else {
            preparePalettes();
            pipeline_.setShadowCaching(shadowCaching_);
        }
        loadStage_ = LoadStage::Done;
        presentLoadingStep(1.0);
        // L'écran reste par-dessus les premières images du plateau, puis s'efface en fondu.
        loading_.finish();
        // Repère stable pour les recettes automatisées (Xvfb, logcat) : fin du chargement.
        TraceLog(LOG_INFO, "TinyTracks: loading complete (%.2f s)", GetTime());
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        SetWindowMinSize(320, 240);
#endif
#ifndef __EMSCRIPTEN__
        SetTargetFPS(frameStats_ ? 0 : 60);
#endif
        return true;
    case LoadStage::Done:
        return true;
    }
    return true;
}

/**
 * @brief Crée la texture de dégradé radial gaussien blanc, transparent sur les bords et filtré
 *        bilinéairement, qui sert aux halos des ampoules, aux flocons et aux gouttelettes, puis
 *        la texture des bouffées de la vapeur (N2.4).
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
    // Bouffée : disque plein au cœur, bord fondu en douceur, plus clair en haut qu'en bas pour
    // paraître gonflé et éclairé par le ciel.
    Image puff = GenImageColor(kSize, kSize, BLANK);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float dx = (static_cast<float>(x) + 0.5F) / (kSize * 0.5F) - 1.0F;
            const float dy = (static_cast<float>(y) + 0.5F) / (kSize * 0.5F) - 1.0F;
            const float t = std::clamp((1.0F - std::sqrt(dx * dx + dy * dy)) / 0.6F, 0.0F, 1.0F);
            const float alpha = t * t * (3.0F - 2.0F * t);
            const auto light =
                static_cast<unsigned char>(255.0F * (0.8F + 0.2F * (1.0F - dy) / 2.0F));
            ImageDrawPixel(&puff, x, y,
                           Color{light, light, light, static_cast<unsigned char>(alpha * 255.0F)});
        }
    }
    smokeTexture_ = LoadTextureFromImage(puff);
    UnloadImage(puff);
    if (smokeTexture_.id != 0) {
        SetTextureFilter(smokeTexture_, TEXTURE_FILTER_BILINEAR);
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
        if (smokeTexture_.id != 0) {
            UnloadTexture(smokeTexture_);
            smokeTexture_ = {};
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
        loadStage_ = LoadStage::Done;
        loadingPieces_.clear();
    }
}

/**
 * @brief Change les réglages de rendu choisis dans le menu Options.
 * @param settings Ambiance, niveau de qualité et flou de profondeur à appliquer, y compris avant
 *        open().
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
 * @brief Consulte les réglages de rendu actifs pour la session.
 * @param none Aucun paramètre.
 * @return Ambiance, niveau de qualité et flou de profondeur actifs.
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
    raw.seconds = GetTime();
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
#if defined(__ANDROID__)
    // Bouton Retour d'Android : même effet qu'Échap (N7.3).
    keys.escape = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK);
#else
    keys.escape = IsKeyPressed(KEY_ESCAPE);
#endif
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
                 "qualite %d, MSAA %d, ombres %d, instances %llu, modeles ecartes %llu, "
                 "ombre reprise %llu, lumieres ecartees %llu",
                 statsFrames_, statsSeconds_, 1000.0 * statsSeconds_ / statsFrames_,
                 1000.0 * statsShortest_, 1000.0 * statsLongest_, GetRenderWidth(),
                 GetRenderHeight(), static_cast<int>(renderSettings_.quality),
                 pipeline_.activeMsaaSamples(), pipeline_.shadowMapSize(),
                 static_cast<unsigned long long>(pipeline_.instancesDrawn()),
                 static_cast<unsigned long long>(pipeline_.modelsCulled()),
                 static_cast<unsigned long long>(pipeline_.shadowReuses()),
                 static_cast<unsigned long long>(pipeline_.lightsSkipped()));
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
    const auto styleIndex =
        std::min(static_cast<std::size_t>(frame.structureStyle), supportCache_.size() - 1);
    const auto &supports = supportCache_[styleIndex];
    const auto &bridges = bridgeCache_[styleIndex];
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
    const auto contacts = drawing::collectContactShadows(
        frame, bodyBounds_, drawing::toRaylib(frame.camera.target), scratch_);
    pipeline_.beginFrame(width, height, camera, frustum, contacts);
    if (pipeline_.beginShadowPass()) {
        drawing::drawWorldContent(frame, prototype, models_, turnouts_, pipeline_, true, gridAlpha_,
                                  supports, bridges, treeModels_, scratch_);
        pipeline_.endShadowPass();
    }
    // Fond hors du plateau teinté par l'heure : crème le jour, bleu nuit la nuit.
    const auto &tint = pipeline_.ambience().backgroundTint;
    const Color base = drawing::toColor(ui::theme::kBackground);
    const auto shade = [](unsigned char channel, float factor) {
        return static_cast<unsigned char>(
            std::clamp(static_cast<float>(channel) * factor, 0.0F, 255.0F));
    };
    // Lumières de nuit (P8.B2) : phares et lanternes éclairent la scène dans le shader ; les
    // plus proches du point regardé sont retenues.
    const auto lights = drawing::collectNightLights(frame, bodyBounds_, scratch_);
    const float night = pipeline_.ambience().nightGlow;
    localLightsInto(lights, night, frame.camera.target, kMaxLocalLights, scratch_.rankedLights,
                    scratch_.localLights);
    pipeline_.setLocalLights(scratch_.localLights);
    updateSnowTracks(frame);
    pipeline_.beginScenePass(
        Color{shade(base.r, tint.r), shade(base.g, tint.g), shade(base.b, tint.b), base.a});
    drawing::drawWorldContent(frame, prototype, models_, turnouts_, pipeline_, false, gridAlpha_,
                              supports, bridges, treeModels_, scratch_);
    // Ampoules, puis leurs halos doux, après tous les objets opaques de la scène.
    const auto &volume = pipeline_.passVolume();
    drawing::drawNightLights(lights, night, volume);
    // Fumée de la vapeur (N2.4) avant les halos : un phare derrière une bouffée reste visible.
    drawing::drawSmoke(frame, camera, smokeTexture_, night, scratch_, volume);
    drawing::drawGlows(frame, lights, camera, glowTexture_, night, volume);
    drawing::drawWeather(frame, camera, glowTexture_, night, scratch_, volume);
    pipeline_.endScenePass();
    pipeline_.preparePostProcess(tiltStrength_);
}

/**
 * @brief Dessine la scène par la chaîne « jouet » (ou en rendu plat de repli), puis l'interface
 *        2D nette par-dessus : marqueur, rectangle de sélection, barre d'outils, compteur de
 *        vitesse, horloge du ciel, info-bulle, menu Options, message bref et écran de chargement ;
 *        en contemplation, seulement le voile du fondu et l'écran de chargement.
 * @param frame Données de présentation de l'image.
 * @return Aucun (void).
 */
void RaylibRenderer::draw(const RenderFrame &frame) {
    if (!open_ || !IsWindowReady()) {
        return;
    }
    updateFrameStatistics();
    updateEasing(frame);
    const Model *prototype =
        prototypeReady_ ? drawing::findModel(models_, "prototype.pastel") : nullptr;
    if (pipeline_.ready()) {
        // Passes hors écran avant l'image : carte d'ombre puis scène MSAA résolue.
        drawToyWorld(frame, prototype);
    }
    BeginDrawing();
    ClearBackground(drawing::toColor(ui::theme::kBackground));
    const Camera3D camera = sceneCamera(frame);
    if (pipeline_.ready()) {
        // Composition étalonnée de la scène floutée hors de la bande nette.
        pipeline_.composite();
    } else {
        BeginMode3D(camera);
        const auto styleIndex =
            std::min(static_cast<std::size_t>(frame.structureStyle), supportCache_.size() - 1);
        drawing::drawWorldContent(frame, prototype, models_, turnouts_, pipeline_, false, 1.0F,
                                  supportCache_[styleIndex], bridgeCache_[styleIndex], treeModels_,
                                  scratch_);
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
        const Vector2 screen = GetWorldToScreen(drawing::toRaylib(*frame.selectedGround), camera);
        DrawCircleLines(static_cast<int>(screen.x), static_cast<int>(screen.y), 12.0F, ORANGE);
    }
    drawing::drawSelectionBox(frame);
    drawing::drawToolbar(frame, thumbnails_, font_);
    // Sous le menu Options : son voile le couvre pendant que le cadran s'efface.
    drawing::drawSpeedometer(frame, font_, fontReady_);
    drawing::drawSkyClock(frame, font_, fontReady_);
    if (fontReady_) {
        drawing::drawTooltip(frame, font_);
        // Le menu Options passe par-dessus tout le jeu, le message bref par-dessus lui.
        drawing::drawOptionsMenu(frame, font_);
        drawing::drawToast(frame, font_);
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
    ClearBackground(drawing::toColor(ui::theme::kBackground));
    drawing::drawLoadingScreen(loading_, font_, fontReady_, logoTexture_);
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
    drawing::drawLoadingScreen(loading_, font_, fontReady_, logoTexture_);
}

} // namespace tinytracks::rendering
