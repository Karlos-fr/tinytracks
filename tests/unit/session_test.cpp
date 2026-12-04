/**
 * @file session_test.cpp
 * @brief Recette sans GPU de la localisation, de la barre d'outils, de la session de jeu, des
 *        gestes de sélection, de déplacement et de copier-coller, du menu Options branché
 *        (Échap, modalité, réglages appliqués, sauvegardés et relus) et du levier des aiguillages.
 */
#include "app/game_session.hpp"
#include "app/render_preferences.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

/**
 * @brief Vérifie une condition de recette.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/** @brief Backend de test mémorisant la dernière image sans créer de fenêtre. */
class FakeRenderer final : public tinytracks::rendering::IRenderer {
public:
    /** @brief Nombre d'images reçues. */
    int draws{};
    /** @brief Dernière image reçue. */
    tinytracks::rendering::RenderFrame last{};
    /** @brief Réglages de rendu actifs annoncés à la session, ou absence. */
    std::optional<tinytracks::rendering::RenderSettings> active;
    /** @brief Nombre d'appels à applyRenderSettings. */
    int applied{};

    /**
     * @brief Mémorise l'image issue de l'orchestration.
     * @param frame Données dont les chaînes intégrées restent valides.
     * @return Aucun (void).
     */
    void draw(const tinytracks::rendering::RenderFrame &frame) override {
        last = frame;
        ++draws;
    }

    /**
     * @brief Mémorise les réglages de rendu demandés par la session.
     * @param settings Ambiance et qualité demandées.
     * @return Aucun (void).
     */
    void applyRenderSettings(const tinytracks::rendering::RenderSettings &settings) override {
        active = settings;
        ++applied;
    }

    /**
     * @brief Annonce les réglages de rendu actifs.
     * @param none Aucun paramètre.
     * @return Réglages mémorisés, ou absence.
     */
    [[nodiscard]] std::optional<tinytracks::rendering::RenderSettings>
    activeRenderSettings() const override {
        return active;
    }
};

/** @brief Stockage en mémoire à réponse différée, comme FileStorage, pour settings.json. */
class MemoryStorage final : public tinytracks::platform::IStorage {
public:
    /**
     * @brief Construit un stockage partageant ses documents avec le test.
     * @param documents Documents par identifiant, empruntés ; ils doivent survivre au stockage.
     * @return Aucun (constructeur).
     */
    explicit MemoryStorage(std::map<std::string, std::string, std::less<>> &documents)
        : documents_(documents) {
    }

    /**
     * @brief Prépare la lecture d'un document.
     * @param key Identifiant du document.
     * @return Acceptation, ou Busy si une réponse attend.
     */
    std::expected<void, tinytracks::platform::ServiceError>
    requestRead(std::string_view key) override {
        if (pending_) {
            return std::unexpected(tinytracks::platform::ServiceError::Busy);
        }
        const auto found = documents_.find(key);
        if (found == documents_.end()) {
            pending_ = tinytracks::platform::ReadResult{
                std::unexpected(tinytracks::platform::ServiceError::NotFound)};
        } else {
            pending_ = tinytracks::platform::ReadResult{found->second};
        }
        return {};
    }

    /**
     * @brief Écrit un document en mémoire.
     * @param request Identifiant et contenu.
     * @return Acceptation, ou Busy si une réponse attend.
     */
    std::expected<void, tinytracks::platform::ServiceError>
    requestWrite(tinytracks::platform::StorageWrite request) override {
        if (pending_) {
            return std::unexpected(tinytracks::platform::ServiceError::Busy);
        }
        documents_.insert_or_assign(std::string(request.key), std::string(request.content));
        pending_ = tinytracks::platform::ReadResult{std::string{}};
        return {};
    }

    /**
     * @brief Transmet la réponse en attente.
     * @param none Aucun paramètre.
     * @return Réponse, ou absence.
     */
    [[nodiscard]] std::optional<tinytracks::platform::ReadResult> poll() override {
        return std::exchange(pending_, std::nullopt);
    }

private:
    /** @brief Documents partagés avec le test. */
    std::map<std::string, std::string, std::less<>> &documents_;
    /** @brief Réponse en attente. */
    std::optional<tinytracks::platform::ReadResult> pending_;
};

/**
 * @brief Vérifie sélection de langue, accents, repli, pluriels et arguments nommés.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCatalogs() {
    using namespace tinytracks::i18n;
    Catalogs catalogs({.english = kEnglish, .french = kFrench, .pseudo = kPseudo});
    catalogs.setLocale(resolveLocale("FR-ca"));
    require(catalogs.format("ui.toolbar.delete", {{"key", "Suppr"}}).value() == "Supprimer (Suppr)",
            "French toolbar template");
    require(catalogs.text("ui.toolbar.copy") == "Copier ({key})" &&
                catalogs.text("ui.toolbar.paste") == "Coller ({key})",
            "French clipboard templates");
    require(catalogs.text("rail.crossing_90") == "Croisement 90°", "French UTF-8");
    require(catalogs.plural("ui.status.trains", 0).value() == "0 train", "French zero");
    require(catalogs.plural("ui.status.trains", 2).value() == "2 trains", "French plural");
    require(catalogs.format("ui.status.trains.one", {}).error() == FormatError::MissingArgument,
            "missing named argument");
    require(catalogs.format("ui.toolbar.rotate", {{"key", "E"}, {"extra", "1"}}).error() ==
                FormatError::ExtraArgument,
            "extra named argument");
    require(catalogs.text("ui.missing") == "ui.missing", "visible missing key");
    Catalogs fallback({.english = kEnglish, .french = {}, .pseudo = kPseudo});
    fallback.setLocale(Locale::French);
    require(fallback.text("ui.toolbar.rotate") == "Rotate (right click, {key}; Shift: 22.5°)",
            "English fallback");
    catalogs.setLocale(resolveLocale("de-DE"));
    require(catalogs.plural("ui.status.trains", 0).value() == "0 trains", "English zero");
    require(catalogs.text("ui.toolbar.delete") == "Delete ({key})", "English toolbar template");
    require(catalogs.text("ui.toolbar.copy") == "Copy ({key})" &&
                catalogs.text("ui.toolbar.paste") == "Paste ({key})",
            "English clipboard templates");
    catalogs.setLocale(resolveLocale("qps-ploc"));
    require(catalogs.text("ui.toolbar.rotate").starts_with("[!!"), "pseudo locale");
    require(catalogs.plural("ui.status.trains", 2)->find('2') != std::string::npos,
            "pseudo parameters");
}

/**
 * @brief Exécute une image de session avec un pointeur et un bouton principal donnés.
 * @param session Session testée.
 * @param raw Entrées brutes, dont le pointeur et le bouton sont modifiés.
 * @param pointer Position du pointeur en pixels logiques.
 * @param down Vrai si le bouton principal est enfoncé.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Vrai si une image a été dessinée.
 */
bool pointerFrame(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw,
                  tinytracks::core::Vec2 pointer, bool down, double seconds = 0.0) {
    raw.pointer = pointer;
    raw.primaryDown = down;
    return session.frame(seconds, raw, {800.0, 600.0}, {});
}

/**
 * @brief Clique sur un point en trois images : survol, appui et relâchement.
 * @param session Session testée.
 * @param raw Entrées brutes réutilisées.
 * @param pointer Position du clic en pixels logiques.
 * @return Aucun (void).
 */
void clickAt(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw,
             tinytracks::core::Vec2 pointer) {
    static_cast<void>(pointerFrame(session, raw, pointer, false));
    static_cast<void>(pointerFrame(session, raw, pointer, true));
    static_cast<void>(pointerFrame(session, raw, pointer, false));
}

/**
 * @brief Vérifie la capture UI, le tap dans le monde et le cycle de vie de l'application.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSession() {
    using tinytracks::platform::RawInput;
    FakeRenderer renderer;
    tinytracks::app::GameSession session(renderer);
    const tinytracks::core::Viewport viewport{800.0, 600.0};
    RawInput raw{};
    require(session.init("en-US"), "session init");
    require(session.frame(1.0 / 60.0, raw, viewport, {}), "first frame");
    require(renderer.last.simulationTicks == 1, "fixed step in session");
    require(renderer.last.scene == tinytracks::rendering::SceneKind::Board &&
                renderer.last.boardHalfExtent == tinytracks::core::FlatBoard::kHalfExtent,
            "bounded board is the default scene");
    require(renderer.last.toolbar.layout.visible && !renderer.last.toolbar.open,
            "toolbar button visible, bar folded");
    require(renderer.last.pieceModels[0] == "rail.straight" &&
                renderer.last.pieceModels[1] == "rail.ramp" &&
                renderer.last.pieceModels[3] == "rail.curve_r40" &&
                renderer.last.pieceModels[4] == "rail.curve_r56" &&
                renderer.last.pieceModels[10] == "rail.turnout_r40_left" &&
                renderer.last.pieceModels[36] == "rail.turnout_three_way_r40" &&
                renderer.last.pieceModels[39] == "rail.crossing_90" &&
                renderer.last.pieceModels[63] == "rail.slip_double_r40_left" &&
                renderer.last.pieceModels[84] == "rail.uncoupler" &&
                renderer.last.pieceModels[92] == "rail.crossing_arcs_r56" &&
                renderer.last.pieceBadges[3] == "R40" && renderer.last.pieceBadges[0].empty() &&
                renderer.last.pieceBadges[22] == "R120" && renderer.last.pieceBadges[36].empty(),
            "tiles name their catalogue models");
    const auto layout = renderer.last.toolbar.layout;
    clickAt(session, raw, layout.buttonCenter);
    require(renderer.last.toolbar.open && !renderer.last.selectedGround,
            "round button captures the pointer");
    clickAt(session, raw, {400.0, 300.0});
    const auto selectedBeforePause = tinytracks::testing::requireValue(
        renderer.last.selectedGround, "world tap selects without placement");
    const int draws = renderer.draws;
    require(!session.frame(5.0, raw, viewport, {false, false, false}) && renderer.draws == draws,
            "paused graphics");
    raw.primaryDown = true;
    raw.pointer = {700.0, 400.0};
    require(session.frame(5.0, raw, viewport, {}) && renderer.last.simulationTicks == 1,
            "resume without catch-up");
    raw.primaryDown = false;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    require(renderer.last.selectedGround &&
                renderer.last.selectedGround->x == selectedBeforePause.x &&
                renderer.last.selectedGround->z == selectedBeforePause.z,
            "no phantom tap after resume");
    require(!session.frame(0.0, raw, viewport, {true, true, true}), "quit request");

    FakeRenderer demoRenderer;
    tinytracks::app::GameSession demo(demoRenderer, tinytracks::rendering::SceneKind::Diorama);
    require(demo.init("en") && demo.frame(0.0, {}, viewport, {}) &&
                demoRenderer.last.scene == tinytracks::rendering::SceneKind::Diorama,
            "diorama remains a distinct demonstration");
}

/**
 * @brief Vérifie le choix de pièce, l'aperçu, le glissement hors tuile et l'info-bulle traduite.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkToolbarInSession() {
    using tinytracks::platform::RawInput;
    using tinytracks::ui::kRotateTile;
    FakeRenderer renderer;
    tinytracks::app::GameSession session(renderer);
    RawInput raw{};
    require(session.init("fr-FR") && pointerFrame(session, raw, {400.0, 300.0}, false),
            "French session");
    const auto layout = renderer.last.toolbar.layout;
    clickAt(session, raw, layout.buttonCenter);
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    require(renderer.last.toolbar.contentAlpha == 1.0, "bar unfolds with real frame time");
    // Glisser depuis une tuile vers le monde n'active pas la pièce et ne touche pas le plateau.
    static_cast<void>(pointerFrame(session, raw, layout.tiles[3].center(), true));
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, true));
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(!renderer.last.toolbar.tiles[3].active && !renderer.last.selectedGround,
            "drag-off neither picks nor taps");
    clickAt(session, raw, layout.tiles[2].center());
    require(renderer.last.toolbar.tiles[2].active && !renderer.last.preview,
            "tile picks the curve without previewing under the bar");
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(renderer.last.preview && renderer.last.preview->type.value == "rail.curve_r40",
            "preview follows the pointer on the board");
    require(!renderer.last.toolbar.tiles[tinytracks::ui::kDeleteTile].enabled,
            "delete greyed without selection");
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, layout.tiles[kRotateTile].center(), false, 1.0 / 60.0));
    }
    require(renderer.last.toolbar.tooltipTarget == tinytracks::ui::TooltipTarget::Tile &&
                renderer.last.toolbar.tooltipTile == kRotateTile &&
                renderer.last.tooltip == "Tourner (clic droit, E ; Maj : 22,5°)",
            "translated tooltip after hovering");
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(pointerFrame(session, raw, layout.tiles[0].center(), false, 1.0 / 60.0));
    }
    require(renderer.last.tooltip == "Droit", "piece tooltip uses the catalogue name");
    // Recliquer sur la pièce tenue la repose.
    clickAt(session, raw, layout.tiles[2].center());
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(!renderer.last.toolbar.tiles[2].active && !renderer.last.preview,
            "clicking the held piece again releases it");
    // Replier la barre d'outils repose aussi la pièce tenue.
    clickAt(session, raw, layout.tiles[0].center());
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(renderer.last.preview && renderer.last.preview->type.value == "rail.straight",
            "straight held again");
    clickAt(session, raw, layout.buttonCenter);
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(!renderer.last.preview && !renderer.last.toolbar.tiles[0].active,
            "folding the toolbar releases the held piece");
}

/** @brief Ressources de test : sert le catalogue réel lu depuis le disque. */
class CatalogResources final : public tinytracks::platform::IResources {
public:
    /**
     * @brief Mémorise le texte du catalogue.
     * @param source Contenu JSON du catalogue ferroviaire.
     * @return Aucun (constructeur).
     */
    explicit CatalogResources(std::string source) : source_(std::move(source)) {
    }

    /**
     * @brief Sert rail_catalog.json et refuse tout autre chemin.
     * @param path Chemin relatif demandé.
     * @return Contenu du catalogue ou erreur NotFound.
     */
    [[nodiscard]] tinytracks::platform::ReadResult read(std::string_view path) override {
        if (path == "rail_catalog.json") {
            return source_;
        }
        return std::unexpected(tinytracks::platform::ServiceError::NotFound);
    }

private:
    /** @brief Contenu JSON du catalogue. */
    std::string source_;
};

/**
 * @brief Projette le centre d'empreinte d'un rail à l'écran avec la caméra initiale.
 * @param camera Caméra identique à celle de la session au démarrage.
 * @param catalog Catalogue réel validé.
 * @param rail Instance posée.
 * @return Position en pixels logiques.
 */
tinytracks::core::Vec2 railPixel(const tinytracks::rendering::CameraController &camera,
                                 const tinytracks::railway::RailCatalog &catalog,
                                 const tinytracks::railway::PlacedRail &rail) {
    const auto found =
        std::ranges::find(catalog.pieces, rail.type.value, &tinytracks::railway::CatalogPiece::id);
    if (found == catalog.pieces.end()) {
        throw std::runtime_error("piece missing");
    }
    const auto center = tinytracks::railway::footprintCenter(*found, rail.pose);
    return tinytracks::testing::requireValue(
        camera.projectGround({center.x, 0.0, center.z}, {800.0, 600.0}), "projected centre");
}

/**
 * @brief Vérifie rectangle de sélection, refus animé sous la locomotive, glissement annulé par
 *        Échap puis glissement posé, dans la session complète avec le vrai catalogue.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkSelectionGestures(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    const auto catalog = railway::parseRailCatalog(source);
    FakeRenderer renderer;
    app::GameSession session(renderer);
    // Recette écrite sur l'ancienne boucle à trois croisements, plus la petite ville par défaut.
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session with the demo circuit");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first frame");
    const std::vector<railway::PlacedRail> initial(renderer.last.rails.begin(),
                                                   renderer.last.rails.end());
    // Le train de démonstration : la locomotive et son premier wagon, sept pièces chacun.
    require(!initial.empty() &&
                renderer.last.rollingStock.size() == 2 * simulation::kTrainPartCount &&
                renderer.last.rollingStock[0].model == simulation::kLocomotiveModelId &&
                renderer.last.rollingStock[simulation::kTrainPartCount].model ==
                    simulation::kWagonModelId,
            "demo circuit, locomotive and first wagon loaded");
    railway::PlacedRailList list;
    for (const auto &rail : initial) {
        (void)testing::requireValue(list.add(rail.type, rail.pose), "mirror rail");
    }
    const auto network = testing::requireValue(railway::buildRailNetwork(catalog, list), "graph");
    // La caméra de la session reste à sa pose initiale : les images de test durent zéro seconde
    // ou ne changent pas la pose souhaitée.
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    const core::Viewport viewport{800.0, 600.0};
    const auto railUnder = [&](core::Vec2 pixel) -> std::optional<core::InstanceId> {
        const auto ground = camera.pickGround(pixel, viewport);
        if (!ground) {
            return std::nullopt;
        }
        return railway::findRailAt(catalog, list, {ground->x, ground->z});
    };
    // Les identifiants de la liste miroir suivent l'ordre de pose : ils égalent ceux de la session.
    std::vector<core::InstanceId> locked;
    // Simulation miroir du train de démonstration, pour viser un rail occupé hors des caisses :
    // un appui sur une caisse soulève le convoi (N3.3) au lieu du rail.
    simulation::Simulation mirror;
    for (const auto &rail : list.rails()) {
        const auto train = simulation::Train::placeOnRail(rail.id, catalog, list, network);
        if (train) {
            locked = train->occupiedRails(catalog, list, network);
            require(mirror.placeTrain(rail.id, catalog, list, network, 1), "mirror train");
            mirror.refreshViews(catalog, list, network);
            break;
        }
    }
    require(!locked.empty(), "rails under the locomotive");
    const auto offVehicles = [&](core::Vec2 pixel) {
        const auto ray = camera.pickRay(pixel, viewport);
        return ray && !mirror.pickVehicle(*ray);
    };

    // Rectangle tracé depuis le sol vide : les pièces dont le centre projeté y tombe.
    const std::array<core::Vec2, 4> corners{core::Vec2{780.0, 585.0}, core::Vec2{400.0, 590.0},
                                            core::Vec2{790.0, 300.0}, core::Vec2{300.0, 585.0}};
    const auto start = std::ranges::find_if(
        corners, [&railUnder](core::Vec2 pixel) { return !railUnder(pixel).has_value(); });
    require(start != corners.end(), "empty ground to start a box");
    const core::Vec2 end{start->x > 400.0 ? start->x - 380.0 : start->x + 380.0, 250.0};
    std::vector<core::InstanceId> expected;
    for (const auto &rail : list.rails()) {
        const auto pixel = railPixel(camera, catalog, rail);
        if (pixel.x >= std::min(start->x, end.x) && pixel.x <= std::max(start->x, end.x) &&
            pixel.y >= std::min(start->y, end.y) && pixel.y <= std::max(start->y, end.y)) {
            expected.push_back(rail.id);
        }
    }
    require(!expected.empty(), "box covers some pieces");
    static_cast<void>(pointerFrame(session, raw, *start, false));
    static_cast<void>(pointerFrame(session, raw, *start, true));
    static_cast<void>(pointerFrame(session, raw, {(start->x + end.x) / 2, start->y}, true));
    static_cast<void>(pointerFrame(session, raw, end, true));
    require(renderer.last.selectionBox && renderer.last.selectionBox->width > 370.0 &&
                renderer.last.liftedRails.empty(),
            "selection box drawn from empty ground");
    static_cast<void>(pointerFrame(session, raw, end, false));
    require(!renderer.last.selectionBox && renderer.last.selection.size() == expected.size() &&
                std::ranges::all_of(expected,
                                    [&renderer](core::InstanceId id) {
                                        return std::ranges::find(renderer.last.selection, id) !=
                                               renderer.last.selection.end();
                                    }),
            "box selects the pieces whose projected centre is inside");
    // La barre lit l'état de l'éditeur au début de l'image : une image de plus pour la tuile.
    static_cast<void>(pointerFrame(session, raw, end, false));
    require(renderer.last.toolbar.tiles[ui::kDeleteTile].enabled,
            "delete available with a selection");

    // Glisser une pièce sous la locomotive : refus animé, rien ne bouge.
    // Point d'un rail occupé visible à côté des caisses : on cherche autour de son centre.
    std::optional<core::Vec2> lockedFound;
    auto lockedRail = list.rails().end();
    for (auto rail = list.rails().begin(); rail != list.rails().end() && !lockedFound; ++rail) {
        if (std::ranges::find(locked, rail->id) == locked.end()) {
            continue;
        }
        const auto center = railPixel(camera, catalog, *rail);
        for (int dx = -60; dx <= 60 && !lockedFound; dx += 4) {
            for (int dy = -60; dy <= 60 && !lockedFound; dy += 4) {
                const core::Vec2 pixel{center.x + dx, center.y + dy};
                if (railUnder(pixel) == rail->id && offVehicles(pixel)) {
                    lockedFound = pixel;
                    lockedRail = rail;
                }
            }
        }
    }
    require(lockedFound.has_value(), "pickable rail under the locomotive");
    const auto lockedPixel = *lockedFound;
    static_cast<void>(pointerFrame(session, raw, lockedPixel, false));
    static_cast<void>(pointerFrame(session, raw, lockedPixel, true));
    static_cast<void>(pointerFrame(session, raw, {lockedPixel.x + 30.0, lockedPixel.y}, true));
    require(renderer.last.liftedRails.empty() && renderer.last.shakes.size() == 1 &&
                renderer.last.shakes.front().rail == lockedRail->id,
            "lifting under the locomotive refused with a shake");
    static_cast<void>(
        pointerFrame(session, raw, {lockedPixel.x + 30.0, lockedPixel.y}, false, 1.0 / 60.0));
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    require(renderer.last.shakes.empty() && renderer.last.rails.size() == initial.size(),
            "shake ends, circuit unchanged");

    // Glisser une pièce libre puis Échap : le groupe revient en douceur, rien ne change.
    const auto freeRail = std::ranges::find_if(list.rails(), [&](const auto &rail) {
        return std::ranges::find(locked, rail.id) == locked.end() &&
               railUnder(railPixel(camera, catalog, rail)) == rail.id &&
               railPixel(camera, catalog, rail).y > 200.0;
    });
    require(freeRail != list.rails().end(), "pickable free rail");
    const auto freePixel = railPixel(camera, catalog, *freeRail);
    static_cast<void>(pointerFrame(session, raw, freePixel, false));
    static_cast<void>(pointerFrame(session, raw, freePixel, true));
    for (int frame = 1; frame <= 20; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, {freePixel.x, freePixel.y + 3.0 * frame}, true, 1.0 / 60.0));
    }
    require(!renderer.last.liftedRails.empty() &&
                renderer.last.liftedRails.front().rail.id == freeRail->id &&
                renderer.last.liftHeight > 0.05 && renderer.last.liftScale > 1.0,
            "free rail lifted and following the pointer");
    raw.cancel = true;
    static_cast<void>(
        pointerFrame(session, raw, {freePixel.x, freePixel.y + 60.0}, true, 1.0 / 60.0));
    raw.cancel = false;
    static_cast<void>(
        pointerFrame(session, raw, {freePixel.x, freePixel.y + 60.0}, false, 1.0 / 60.0));
    for (int frame = 0; frame < 120; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    const auto samePlace = [&initial](std::span<const railway::PlacedRail> rails) {
        return rails.size() == initial.size() &&
               std::ranges::equal(rails, initial, [](const auto &left, const auto &right) {
                   return left.id == right.id && left.pose.x == right.pose.x &&
                          left.pose.z == right.pose.z && left.pose.heading == right.pose.heading;
               });
    };
    require(renderer.last.liftedRails.empty() && samePlace(renderer.last.rails),
            "escape brings the group back, circuit unchanged");

    // Glisser la même pièce d'un demi-pas et la lâcher : elle s'aimante sur ses anciennes voisines
    // et se pose avec rebond et anneau, à la même place et sous le même identifiant.
    static_cast<void>(pointerFrame(session, raw, freePixel, false));
    static_cast<void>(pointerFrame(session, raw, freePixel, true));
    for (int frame = 1; frame <= 10; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, {freePixel.x + 2.0 * frame, freePixel.y}, true, 1.0 / 60.0));
    }
    require(!renderer.last.liftedRails.empty() && renderer.last.liftAllowed,
            "lifted rail magnetized back onto its neighbours");
    static_cast<void>(
        pointerFrame(session, raw, {freePixel.x + 20.0, freePixel.y}, false, 1.0 / 60.0));
    require(renderer.last.liftedRails.empty() && samePlace(renderer.last.rails) &&
                std::ranges::any_of(renderer.last.placementPulses,
                                    [&freeRail](const rendering::PlacementPulse &pulse) {
                                        return pulse.rail == freeRail->id && pulse.ring;
                                    }),
            "released: placed with a bounce and a ring, identifier kept");
}
/**
 * @brief Exécute une image avec une commande clavier ponctuelle de copie ou de collage.
 * @param session Session testée.
 * @param raw Entrées brutes réutilisées ; la commande est relâchée après l'image.
 * @param pointer Position du pointeur en pixels logiques.
 * @param paste Vrai pour Ctrl+V, faux pour Ctrl+C.
 * @return Aucun (void).
 */
void shortcutFrame(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw,
                   tinytracks::core::Vec2 pointer, bool paste) {
    raw.copy = !paste;
    raw.paste = paste;
    static_cast<void>(pointerFrame(session, raw, pointer, false, 1.0 / 60.0));
    raw.copy = false;
    raw.paste = false;
}

/**
 * @brief Vérifie Copier et Coller dans la session complète : clin d'œil, fantôme qui suit le
 *        pointeur, pose répétée, refus secoué, info-bulles traduites et abandons du fantôme.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkClipboardInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    const auto catalog = railway::parseRailCatalog(source);
    FakeRenderer renderer;
    app::GameSession session(renderer);
    // Recette écrite sur l'ancienne boucle à trois croisements, plus la petite ville par défaut.
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session with the demo circuit");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first frame");
    const std::vector<railway::PlacedRail> initial(renderer.last.rails.begin(),
                                                   renderer.last.rails.end());
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    const core::Viewport viewport{800.0, 600.0};
    railway::PlacedRailList list;
    for (const auto &rail : initial) {
        (void)testing::requireValue(list.add(rail.type, rail.pose), "mirror rail");
    }
    // Pièce choisie : sous son propre centre projeté, la plus basse à l'écran (loin de la barre).
    std::optional<railway::PlacedRail> chosen;
    for (const auto &rail : list.rails()) {
        const auto pixel = railPixel(camera, catalog, rail);
        const auto ground = camera.pickGround(pixel, viewport);
        if (ground && railway::findRailAt(catalog, list, {ground->x, ground->z}) == rail.id &&
            pixel.y > 200.0 && (!chosen || pixel.y > railPixel(camera, catalog, *chosen).y)) {
            chosen = rail;
        }
    }
    const auto source0 = testing::requireValue(chosen, "pickable rail");
    const auto sourcePixel = railPixel(camera, catalog, source0);
    // Ctrl+C sans sélection : rien. Puis sélection d'une pièce et copie avec clin d'œil.
    shortcutFrame(session, raw, sourcePixel, false);
    require(renderer.last.winks.empty(), "nothing to copy without a selection");
    clickAt(session, raw, sourcePixel);
    require(renderer.last.selection.size() == 1 && renderer.last.selection.front() == source0.id,
            "piece selected");
    shortcutFrame(session, raw, sourcePixel, false);
    static_cast<void>(pointerFrame(session, raw, sourcePixel, false, 1.0 / 60.0));
    require(renderer.last.winks.size() == 1 && renderer.last.winks.front().rail == source0.id &&
                renderer.last.winks.front().amount > 0.0,
            "copied piece winks");
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(pointerFrame(session, raw, sourcePixel, false, 1.0 / 60.0));
    }
    require(renderer.last.winks.empty(), "wink is brief");

    // Ctrl+V : fantôme translucide sous le pointeur, qui le suit.
    shortcutFrame(session, raw, {400.0, 300.0}, true);
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    require(renderer.last.liftGhost && renderer.last.liftedRails.size() == 1 &&
                renderer.last.rails.size() == initial.size() &&
                renderer.last.toolbar.tiles[ui::kPasteTile].active,
            "ghost in hand, circuit untouched, paste tile active");
    // Deux emplacements où le fantôme est posable, éloignés l'un de l'autre, sous la barre.
    std::vector<core::Vec2> clear;
    for (double y = 580.0; y >= 160.0 && clear.size() < 2; y -= 40.0) {
        for (double x = 40.0; x <= 760.0 && clear.size() < 2; x += 40.0) {
            static_cast<void>(pointerFrame(session, raw, {x, y}, false));
            if (renderer.last.liftAllowed &&
                (clear.empty() || std::hypot(clear.front().x - x, clear.front().y - y) > 200.0)) {
                clear.push_back({x, y});
            }
        }
    }
    require(clear.size() == 2, "two spots where the ghost can be placed");
    const auto ghostAt = [&renderer] {
        return core::Vec2{renderer.last.liftedRails.front().x, renderer.last.liftedRails.front().z};
    };
    const auto settle = [&](core::Vec2 pixel) {
        for (int frame = 0; frame < 40; ++frame) {
            static_cast<void>(pointerFrame(session, raw, pixel, false, 1.0 / 60.0));
        }
    };
    settle(clear[0]);
    const auto firstSpot = ghostAt();
    settle(clear[1]);
    const auto secondSpot = ghostAt();
    require(std::hypot(secondSpot.x - firstSpot.x, secondSpot.y - firstSpot.y) > 3.0,
            "ghost follows the pointer");

    // Clic : une copie posée avec rebond et anneau ; le fantôme reste en main.
    clickAt(session, raw, clear[1]);
    require(renderer.last.rails.size() == initial.size() + 1 && renderer.last.liftGhost &&
                renderer.last.liftedRails.size() == 1,
            "copy placed, ghost kept for another paste");
    const auto copy = renderer.last.rails.back();
    require(
        copy.type.value == source0.type.value && copy.id != source0.id &&
            std::ranges::none_of(
                initial, [&copy](const railway::PlacedRail &rail) { return rail.id == copy.id; }) &&
            renderer.last.selection.size() == 1 && renderer.last.selection.front() == copy.id,
        "same type, new identifier, copy selected");
    require(std::ranges::any_of(renderer.last.placementPulses,
                                [&copy](const rendering::PlacementPulse &pulse) {
                                    return pulse.rail == copy.id && pulse.ring;
                                }),
            "copy bounces with a ring");
    clickAt(session, raw, clear[0]);
    require(renderer.last.rails.size() == initial.size() + 2, "stamp pastes again");

    // Fantôme posé sur sa pièce d'origine : refus doux, secousse, rien n'est posé.
    static_cast<void>(pointerFrame(session, raw, sourcePixel, false, 1.0 / 60.0));
    require(!renderer.last.liftAllowed, "ghost over the original is refused");
    const auto still = ghostAt();
    clickAt(session, raw, sourcePixel);
    static_cast<void>(pointerFrame(session, raw, sourcePixel, false, 1.0 / 60.0));
    const auto shaken = ghostAt();
    require(renderer.last.rails.size() == initial.size() + 2 && renderer.last.liftGhost &&
                std::hypot(shaken.x - still.x, shaken.y - still.y) > 1e-4,
            "refused paste shakes the ghost and places nothing");
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, sourcePixel, false, 1.0 / 60.0));
    }
    const auto settled = ghostAt();
    require(std::hypot(settled.x - still.x, settled.y - still.y) < 1e-6, "shake settles");

    // Échap repose le fantôme sans toucher à la sélection.
    raw.cancel = true;
    static_cast<void>(pointerFrame(session, raw, clear[0], false, 1.0 / 60.0));
    raw.cancel = false;
    static_cast<void>(pointerFrame(session, raw, clear[0], false, 1.0 / 60.0));
    require(renderer.last.liftedRails.empty() && !renderer.last.liftGhost &&
                renderer.last.selection.size() == 1 &&
                renderer.last.rails.size() == initial.size() + 2,
            "escape drops the ghost");

    // Barre d'outils : info-bulles traduites, tuile Coller qui prend puis repose le fantôme.
    const auto layout = renderer.last.toolbar.layout;
    clickAt(session, raw, layout.buttonCenter);
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, layout.tiles[ui::kCopyTile].center(), false, 1.0 / 60.0));
    }
    require(renderer.last.tooltip == "Copier (Ctrl+C)" &&
                renderer.last.toolbar.tiles[ui::kCopyTile].enabled,
            "translated copy tooltip");
    for (int frame = 0; frame < 10; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, layout.tiles[ui::kPasteTile].center(), false, 1.0 / 60.0));
    }
    require(renderer.last.tooltip == "Coller (Ctrl+V)" &&
                renderer.last.toolbar.tiles[ui::kPasteTile].enabled,
            "translated paste tooltip");
    clickAt(session, raw, layout.tiles[ui::kPasteTile].center());
    require(renderer.last.liftGhost && renderer.last.liftedRails.size() == 1,
            "paste tile takes the ghost in hand");
    clickAt(session, raw, layout.tiles[ui::kPasteTile].center());
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    require(renderer.last.liftedRails.empty() &&
                !renderer.last.toolbar.tiles[ui::kPasteTile].active,
            "clicking paste again drops the ghost");

    // Palette et collage sont exclusifs.
    clickAt(session, raw, layout.tiles[ui::kPasteTile].center());
    clickAt(session, raw, layout.tiles[0].center());
    static_cast<void>(pointerFrame(session, raw, clear[0], false, 1.0 / 60.0));
    require(renderer.last.liftedRails.empty() && renderer.last.preview &&
                renderer.last.toolbar.tiles[0].active,
            "choosing a piece drops the ghost");
    shortcutFrame(session, raw, clear[0], true);
    static_cast<void>(pointerFrame(session, raw, clear[0], false, 1.0 / 60.0));
    require(renderer.last.liftGhost && !renderer.last.preview &&
                !renderer.last.toolbar.tiles[0].active,
            "pasting releases the held piece");
    clickAt(session, raw, layout.buttonCenter);
    static_cast<void>(pointerFrame(session, raw, clear[0], false, 1.0 / 60.0));
    require(renderer.last.liftedRails.empty(), "folding the toolbar drops the ghost");
}

/** @brief Durée d'une image animée de test, en secondes. */
constexpr double kOptionsFrame{1.0 / 60.0};

/**
 * @brief Exécute une image où Échap vient d'être appuyée, puis la relâche.
 * @param session Session testée.
 * @param raw Entrées brutes réutilisées ; Échap est relâchée après l'image.
 * @return Aucun (void).
 */
void escapeFrame(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw) {
    raw.cancel = true;
    raw.pressedKey = tinytracks::settings::KeyChord{tinytracks::settings::Key::Escape, false};
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.cancel = false;
    raw.pressedKey.reset();
}

/**
 * @brief Laisse passer des images animées sans appui, pointeur immobile.
 * @param session Session testée.
 * @param raw Entrées brutes réutilisées.
 * @param count Nombre d'images.
 * @return Aucun (void).
 */
void idleFrames(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw,
                int count) {
    for (int frame = 0; frame < count; ++frame) {
        static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    }
}

/**
 * @brief Vérifie le mode contemplation dans la session (P8.B3) : la touche V y fait entrer sans
 *        en sortir aussitôt, l'interface disparaît, un clic en fait sortir sans agir sur le
 *        plateau ; l'inactivité y fait aussi entrer.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkContemplationInSession() {
    using namespace tinytracks;
    FakeRenderer renderer;
    app::GameSession session(renderer);
    platform::RawInput raw{};
    require(session.init("fr-FR") &&
                pointerFrame(session, raw, {400.0, 300.0}, false, kOptionsFrame),
            "contemplation session");
    require(!renderer.last.contemplation, "normal view at start");
    raw.contemplate = true;
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, kOptionsFrame));
    raw.contemplate = false;
    // Une seconde : le délai de grâce de la touche d'entrée est écoulé.
    idleFrames(session, raw, 60);
    require(renderer.last.contemplation && renderer.last.veil < 1.0F,
            "V enters the contemplation mode, the shot fades in");
    clickAt(session, raw, {400.0, 300.0});
    require(!renderer.last.contemplation && !renderer.last.selectedGround,
            "a click leaves the mode without touching the board");
    // Deux minutes sans geste : le mode démarre seul.
    for (int frame = 0; frame < 125; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0));
    }
    require(renderer.last.contemplation, "idle player enters the contemplation mode");
    static_cast<void>(pointerFrame(session, raw, {460.0, 340.0}, false, kOptionsFrame));
    require(!renderer.last.contemplation, "moving the mouse leaves it");
}

/**
 * @brief Vérifie le train à vapeur de développement (N2.2) : posé automatiquement sur la petite
 *        ville avec son tender et le premier wagon, il est transmis au renderer dans l'ordre
 *        locomotive, essieux, tender puis wagon.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkSteamInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLocomotive(simulation::LocomotiveKind::Steam);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session with the steam train");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first steam frame");
    const auto &parts = renderer.last.rollingStock;
    constexpr std::size_t kSteamParts =
        simulation::kSteamLocomotiveParts + simulation::kTenderPartCount;
    require(parts.size() == kSteamParts + simulation::kTrainPartCount &&
                parts[0].model == simulation::kSteamLocomotiveModelId &&
                parts[simulation::kSteamLocomotiveParts].model == simulation::kTenderModelId &&
                parts[kSteamParts].model == simulation::kWagonModelId,
            "steam locomotive, tender and first wagon drawn");
}

/**
 * @brief Envoie une image avec une commande clavier ponctuelle (Annuler, Rétablir, Tourner,
 *        Échap), puis une image sans elle.
 * @param session Session testée.
 * @param raw Entrées brutes réutilisées.
 * @param pointer Position du pointeur, en pixels logiques.
 * @param command Champ de raw à lever pendant une image (raw.undo, raw.rotate…).
 * @return Aucun (void).
 */
void commandFrame(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw,
                  tinytracks::core::Vec2 pointer, bool &command) {
    command = true;
    static_cast<void>(pointerFrame(session, raw, pointer, false));
    command = false;
    static_cast<void>(pointerFrame(session, raw, pointer, false));
}

/**
 * @brief Vérifie la pose d'un véhicule depuis le groupe « Matériel roulant » (N3.1) dans la
 *        session : tuile et menu déroulant, fantôme sur la voie, sens retourné par Tourner, pose,
 *        Annuler, Rétablir et Échap.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkRollingStockInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    const auto catalog = railway::parseRailCatalog(source);
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session for the rolling stock");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first stock frame");
    const std::size_t initialParts = renderer.last.rollingStock.size();
    require(initialParts == 2 * simulation::kTrainPartCount && !renderer.last.activeStock.empty(),
            "demo train, active");
    const auto layout = renderer.last.toolbar.layout;
    clickAt(session, raw, layout.buttonCenter);
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    // La tuile du groupe prend la diesel en main et déroule les autres véhicules.
    constexpr std::size_t kStockTile = ui::kPieceTileCount - 1;
    clickAt(session, raw, layout.tiles[kStockTile].center());
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, layout.tiles[kStockTile].center(), false, 1.0 / 60.0));
    }
    require(renderer.last.toolbar.tiles[kStockTile].active &&
                renderer.last.toolbar.flyout.count == ui::kStockPaletteSize &&
                renderer.last.pieceModels[ui::kRailPaletteSize] == "stock.diesel" &&
                renderer.last.pieceModels[ui::kRailPaletteSize + 3] == "stock.wagon_tank",
            "stock tile holds the diesel and shows the six vehicles");
    const auto flyout = ui::makeFlyoutLayout(layout, kStockTile);
    clickAt(session, raw, flyout.items[3].center());
    require(renderer.last.toolbar.tiles[kStockTile].active, "tank wagon held");
    // Un rail libre du circuit, loin de la barre : le fantôme y est sauge.
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    railway::PlacedRailList list;
    for (const auto &rail : renderer.last.rails) {
        (void)testing::requireValue(list.add(rail.type, rail.pose), "mirror rail");
    }
    std::optional<core::Vec2> spot;
    for (const auto &rail : list.rails()) {
        const auto pixel = railPixel(camera, catalog, rail);
        if (pixel.y < 120.0 || pixel.x < 20.0 || pixel.x > 780.0 || pixel.y > 590.0) {
            continue;
        }
        static_cast<void>(pointerFrame(session, raw, pixel, false));
        if (!renderer.last.vehicleGhost.empty() && renderer.last.vehicleGhostAllowed) {
            spot = pixel;
            break;
        }
    }
    const auto target = testing::requireValue(spot, "free track for the tank wagon");
    require(renderer.last.vehicleGhost.size() == simulation::kTrainPartCount &&
                renderer.last.vehicleGhost.front().model == simulation::kTankWagonModelId,
            "sage ghost of the tank wagon on the track");
    // Tourner retourne le fantôme d'un demi-tour.
    const double yaw = renderer.last.vehicleGhost.front().yaw;
    commandFrame(session, raw, target, raw.rotate);
    const double turned =
        std::remainder(renderer.last.vehicleGhost.front().yaw - yaw, 2.0 * std::numbers::pi);
    require(std::abs(std::abs(turned) - std::numbers::pi) < 1e-6, "rotate turns the ghost");
    clickAt(session, raw, target);
    require(renderer.last.rollingStock.size() == initialParts + simulation::kTrainPartCount,
            "tank wagon placed");
    commandFrame(session, raw, target, raw.undo);
    require(renderer.last.rollingStock.size() == initialParts, "undo removes the placed wagon");
    commandFrame(session, raw, target, raw.redo);
    require(renderer.last.rollingStock.size() == initialParts + simulation::kTrainPartCount,
            "redo places it again");
    // Le même point est désormais occupé : le fantôme glisse jusqu'à une place libre, attelée.
    static_cast<void>(pointerFrame(session, raw, {target.x + 1.0, target.y}, false));
    static_cast<void>(pointerFrame(session, raw, target, false));
    require(!renderer.last.vehicleGhost.empty() && renderer.last.vehicleGhostAllowed,
            "ghost aimed at a placed wagon slides to a free coupled slot");
    commandFrame(session, raw, target, raw.cancel);
    require(renderer.last.vehicleGhost.empty() && !renderer.last.toolbar.tiles[kStockTile].active,
            "escape puts the wagon down");
}

/**
 * @brief Vérifie les manœuvres dans la session (N3.3) : clic entre deux tampons pour dételer,
 *        clic sur une caisse puis Supprimer, glissement d'un convoi soulevé, et Annuler pour
 *        chacun.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkShuntingInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session for shunting");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first shunting frame");
    constexpr std::size_t kParts = simulation::kTrainPartCount;
    require(renderer.last.rollingStock.size() == 2 * kParts &&
                renderer.last.activeStock.size() == 2 * kParts,
            "demo train of two vehicles, active");
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    const core::Viewport viewport{800.0, 600.0};
    // Pixel d'un point d'une caisse, à mi-hauteur.
    const auto pixelOf = [&](double x, double y, double z) {
        return testing::requireValue(camera.projectPoint({x, y + 0.6, z}, viewport),
                                     "projected body");
    };
    // Le train roule jusqu'à être entièrement visible loin des bords, puis s'arrête.
    const auto inView = [&](const core::VehicleInstance &part) {
        const auto pixel = camera.projectPoint({part.x, part.y + 0.6, part.z}, viewport);
        return pixel && pixel->x > 120.0 && pixel->x < 680.0 && pixel->y > 160.0 &&
               pixel->y < 540.0;
    };
    commandFrame(session, raw, {400.0, 300.0}, raw.trainAccelerate);
    bool visible = false;
    for (int frame = 0; frame < 6000 && !visible; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
        visible =
            inView(renderer.last.rollingStock[0]) && inView(renderer.last.rollingStock[kParts]);
    }
    require(visible, "demo train comes into view");
    commandFrame(session, raw, {400.0, 300.0}, raw.trainStop);
    for (int frame = 0; frame < 120; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    const auto loco = renderer.last.rollingStock[0];
    const auto wagon = renderer.last.rollingStock[kParts];
    const auto joint =
        pixelOf((loco.x + wagon.x) * 0.5, (loco.y + wagon.y) * 0.5, (loco.z + wagon.z) * 0.5);
    // Clic entre les tampons : le wagon est dételé, le train actif n'a plus que la locomotive.
    clickAt(session, raw, joint);
    require(renderer.last.rollingStock.size() == 2 * kParts &&
                renderer.last.activeStock.size() == kParts,
            "click between the buffers uncouples the wagon");
    commandFrame(session, raw, {400.0, 300.0}, raw.undo);
    require(renderer.last.activeStock.size() == 2 * kParts, "undo couples it back");
    // Clic sur le wagon : il est choisi (halo miel) ; Supprimer le retire, Annuler le rend.
    clickAt(session, raw, pixelOf(wagon.x, wagon.y, wagon.z));
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(!renderer.last.selectedStock.empty(), "a vehicle chosen");
    require(renderer.last.selectedStock.size() == kParts &&
                renderer.last.selectedStock.front().model == simulation::kWagonModelId,
            "wagon chosen");
    require(renderer.last.toolbar.tiles[ui::kDeleteTile].enabled, "delete available");
    commandFrame(session, raw, {400.0, 300.0}, raw.remove);
    require(renderer.last.rollingStock.size() == kParts && renderer.last.selectedStock.empty(),
            "delete removes the chosen wagon");
    commandFrame(session, raw, {400.0, 300.0}, raw.undo);
    require(renderer.last.rollingStock.size() == 2 * kParts, "undo gives the wagon back");
    // Appuyer sur la locomotive puis glisser : tout le convoi est soulevé et suit le pointeur.
    const auto grab = pixelOf(loco.x, loco.y, loco.z);
    static_cast<void>(pointerFrame(session, raw, grab, false));
    static_cast<void>(pointerFrame(session, raw, grab, true));
    static_cast<void>(pointerFrame(session, raw, {grab.x + 40.0, grab.y}, true));
    require(renderer.last.rollingStock.empty() && renderer.last.vehicleGhost.size() == 2 * kParts,
            "the whole train is lifted as a ghost");
    static_cast<void>(pointerFrame(session, raw, {grab.x + 40.0, grab.y}, false));
    require(renderer.last.rollingStock.size() == 2 * kParts && renderer.last.vehicleGhost.empty(),
            "released: placed or returned, never lost");
    const bool moved = std::abs(renderer.last.rollingStock[0].x - loco.x) > 1e-6 ||
                       std::abs(renderer.last.rollingStock[0].z - loco.z) > 1e-6;
    if (moved) {
        commandFrame(session, raw, {400.0, 300.0}, raw.undo);
        require(std::abs(renderer.last.rollingStock[0].x - loco.x) < 1e-6 &&
                    std::abs(renderer.last.rollingStock[0].z - loco.z) < 1e-6,
                "undo puts the lifted train back");
    }
}

/**
 * @brief Vérifie plusieurs trains et le train actif dans la session (N3.4) : une locomotive
 *        posée devient active et reçoit les touches pendant que l'autre train reste à l'arrêt ;
 *        un clic sur l'autre train le rend actif (halo, compteur) sans arrêter le premier.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkActiveTrainInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    const auto catalog = railway::parseRailCatalog(source);
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session for two trains");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first two-train frame");
    constexpr std::size_t kParts = simulation::kTrainPartCount;
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    const core::Viewport viewport{800.0, 600.0};
    const auto pixelOf = [&](const core::VehicleInstance &part) {
        return camera.projectPoint({part.x, part.y + 0.6, part.z}, viewport);
    };
    const auto inView = [&](const core::VehicleInstance &part) {
        const auto pixel = pixelOf(part);
        return pixel && pixel->x > 120.0 && pixel->x < 680.0 && pixel->y > 160.0 &&
               pixel->y < 540.0;
    };
    // Le train de démonstration roule jusqu'à être visible, puis s'arrête.
    commandFrame(session, raw, {400.0, 300.0}, raw.trainAccelerate);
    bool visible = false;
    for (int frame = 0; frame < 6000 && !visible; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
        visible =
            inView(renderer.last.rollingStock[0]) && inView(renderer.last.rollingStock[kParts]);
    }
    require(visible, "demo train in view");
    commandFrame(session, raw, {400.0, 300.0}, raw.trainStop);
    for (int frame = 0; frame < 120; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    const auto first = renderer.last.rollingStock[0];
    const auto firstPixel = testing::requireValue(pixelOf(first), "first train pixel");
    // Une vapeur posée loin du premier train devient le train actif.
    const auto layout = renderer.last.toolbar.layout;
    clickAt(session, raw, layout.buttonCenter);
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    constexpr std::size_t kStockTile = ui::kPieceTileCount - 1;
    clickAt(session, raw, layout.tiles[kStockTile].center());
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, layout.tiles[kStockTile].center(), false, 1.0 / 60.0));
    }
    clickAt(session, raw, ui::makeFlyoutLayout(layout, kStockTile).items[1].center());
    railway::PlacedRailList list;
    for (const auto &rail : renderer.last.rails) {
        (void)testing::requireValue(list.add(rail.type, rail.pose), "mirror rail");
    }
    // Une place où la vapeur reste seule : une pose qui s'attelle au premier train est annulée
    // et la place suivante est essayée.
    const std::size_t steamParts = simulation::vehiclePartCount(simulation::VehicleKind::Steam);
    bool alone = false;
    for (const auto &rail : list.rails()) {
        const auto pixel = railPixel(camera, catalog, rail);
        if (pixel.y < 120.0 || pixel.x < 20.0 || pixel.x > 780.0 || pixel.y > 590.0) {
            continue;
        }
        static_cast<void>(pointerFrame(session, raw, pixel, false));
        if (renderer.last.vehicleGhost.empty() || !renderer.last.vehicleGhostAllowed) {
            continue;
        }
        clickAt(session, raw, pixel);
        static_cast<void>(pointerFrame(session, raw, pixel, false));
        if (renderer.last.activeStock.size() == steamParts) {
            alone = true;
            break;
        }
        commandFrame(session, raw, pixel, raw.undo);
    }
    require(alone, "free track for the steam locomotive");
    commandFrame(session, raw, {400.0, 300.0}, raw.cancel);
    require(renderer.last.rollingStock.size() > 2 * kParts, "steam locomotive placed");
    require(!renderer.last.activeStock.empty() &&
                renderer.last.activeStock.front().model == simulation::kSteamLocomotiveModelId,
            "the placed steam locomotive is the active train");
    require(renderer.last.activeStock.size() ==
                simulation::vehiclePartCount(simulation::VehicleKind::Steam),
            "the steam locomotive stands alone");
    // Les touches conduisent la vapeur ; le premier train reste à l'arrêt.
    // Un seul cran (1 u/s) et peu de temps : la vapeur reste loin du premier train (au contact,
    // elle s'y atteleraient, voir N3.3).
    commandFrame(session, raw, {400.0, 300.0}, raw.trainAccelerate);
    for (int frame = 0; frame < 45; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    require(std::abs(renderer.last.rollingStock[0].x - first.x) < 1e-9 &&
                std::abs(renderer.last.rollingStock[0].z - first.z) < 1e-9,
            "the first train stays still");
    require(renderer.last.speedText != "0", "keys drive the active steam train");
    // Un clic sur le premier train le rend actif ; la vapeur garde sa vitesse.
    clickAt(session, raw, firstPixel);
    const auto steamBefore = renderer.last.activeStock.empty()
                                 ? core::VehicleInstance{}
                                 : renderer.last.rollingStock[2 * kParts];
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    require(renderer.last.activeStock.size() == 2 * kParts &&
                renderer.last.activeStock.front().model == simulation::kLocomotiveModelId &&
                renderer.last.speedText == "0",
            "click makes the first train active, speedometer follows it");
    const auto steamAfter = renderer.last.rollingStock[2 * kParts];
    require(std::hypot(steamAfter.x - steamBefore.x, steamAfter.z - steamBefore.z) > 0.25,
            "the steam train keeps running");
}

/**
 * @brief Compte les pièces déraillées de la dernière image.
 * @param frame Dernière image reçue.
 * @return Nombre de pièces marquées derailed.
 */
std::size_t derailedParts(const tinytracks::rendering::RenderFrame &frame) {
    return static_cast<std::size_t>(
        std::ranges::count_if(frame.rollingStock, [](const auto &part) { return part.derailed; }));
}

/**
 * @brief Vérifie le déraillement dans la session (N3.6) : une vapeur lancée à pleine vitesse
 *        heurte le train de démonstration, les véhicules déraillent avec un message ; Annuler
 *        revient avant le choc, trains arrêtés ; Rétablir rend l'accident, dont les véhicules
 *        se reposent au sol.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkDerailmentInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    const auto catalog = railway::parseRailCatalog(source);
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session for the crash");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first crash frame");
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    // Une vapeur posée seule sur la voie devient le train actif.
    const auto layout = renderer.last.toolbar.layout;
    clickAt(session, raw, layout.buttonCenter);
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    constexpr std::size_t kStockTile = ui::kPieceTileCount - 1;
    clickAt(session, raw, layout.tiles[kStockTile].center());
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(
            pointerFrame(session, raw, layout.tiles[kStockTile].center(), false, 1.0 / 60.0));
    }
    clickAt(session, raw, ui::makeFlyoutLayout(layout, kStockTile).items[1].center());
    railway::PlacedRailList list;
    for (const auto &rail : renderer.last.rails) {
        (void)testing::requireValue(list.add(rail.type, rail.pose), "mirror rail");
    }
    const std::size_t steamParts = simulation::vehiclePartCount(simulation::VehicleKind::Steam);
    bool alone = false;
    for (const auto &rail : list.rails()) {
        const auto pixel = railPixel(camera, catalog, rail);
        if (pixel.y < 120.0 || pixel.x < 20.0 || pixel.x > 780.0 || pixel.y > 590.0) {
            continue;
        }
        static_cast<void>(pointerFrame(session, raw, pixel, false));
        if (renderer.last.vehicleGhost.empty() || !renderer.last.vehicleGhostAllowed) {
            continue;
        }
        clickAt(session, raw, pixel);
        static_cast<void>(pointerFrame(session, raw, pixel, false));
        if (renderer.last.activeStock.size() == steamParts) {
            alone = true;
            break;
        }
        commandFrame(session, raw, pixel, raw.undo);
    }
    require(alone, "free track for the steam locomotive");
    commandFrame(session, raw, {400.0, 300.0}, raw.cancel);
    const std::size_t parts = renderer.last.rollingStock.size();
    // Pleine vitesse : la vapeur finit par heurter le train de démonstration, ou par quitter la
    // voie au bout d'une impasse.
    for (int notch = 0; notch < 8; ++notch) {
        commandFrame(session, raw, {400.0, 300.0}, raw.trainAccelerate);
    }
    bool crashed = false;
    for (int frame = 0; frame < 60 * 120 && !crashed; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
        crashed = derailedParts(renderer.last) > 0;
    }
    require(crashed && renderer.last.toast.find("Déraillement") != std::string_view::npos,
            "full speed ends in a derailment, with a message");
    const std::size_t wrecked = derailedParts(renderer.last);
    // Annuler : avant le choc, tout sur la voie, trains arrêtés.
    commandFrame(session, raw, {400.0, 300.0}, raw.undo);
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    require(derailedParts(renderer.last) == 0 && renderer.last.rollingStock.size() == parts &&
                renderer.last.speedText == "0",
            "undo goes back before the crash, trains stopped");
    // Rétablir : l'accident revient.
    commandFrame(session, raw, {400.0, 300.0}, raw.redo);
    require(derailedParts(renderer.last) == wrecked, "redo brings the crash back");
    // Les véhicules déraillés se reposent au sol et y restent.
    for (int frame = 0; frame < 60 * 15; ++frame) {
        static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, 1.0 / 60.0));
    }
    require(
        derailedParts(renderer.last) == wrecked &&
            std::ranges::all_of(renderer.last.rollingStock,
                                [](const auto &part) { return !part.derailed || part.y >= 0.0; }),
        "derailed vehicles rest on the ground");
}

/**
 * @brief Cherche le libellé composé d'un élément du menu dans la dernière image.
 * @param frame Dernière image reçue, menu visible.
 * @param item Élément recherché.
 * @return Libellé de l'élément, vide s'il est absent.
 */
std::string optionsItemLabel(const tinytracks::rendering::RenderFrame &frame,
                             tinytracks::ui::OptionsItem item) {
    if (frame.options == nullptr || frame.optionsText == nullptr) {
        return {};
    }
    for (std::size_t index = 0; index < frame.options->itemCount; ++index) {
        if (frame.options->items[index].item == item) {
            return frame.optionsText->items[index];
        }
    }
    return {};
}

/**
 * @brief Vérifie les correspondances entre réglages du joueur et préréglages du rendu.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkRenderPreferences() {
    using namespace tinytracks;
    using rendering::AmbiencePreset;
    using rendering::RenderQuality;
    using settings::Ambience;
    using settings::GraphicsQuality;
    static_assert(app::toAmbiencePreset(Ambience::Evening) == AmbiencePreset::LateDay);
    require(app::toAmbiencePreset(Ambience::GoldenAfternoon) == AmbiencePreset::GoldenAfternoon &&
                app::toAmbiencePreset(Ambience::SoftMorning) == AmbiencePreset::SoftMorning &&
                app::toAmbiencePreset(Ambience::Evening) == AmbiencePreset::LateDay,
            "ambience to preset");
    for (const auto ambience : settings::ambienceChoices()) {
        require(app::toSettingsAmbience(app::toAmbiencePreset(ambience)) == ambience,
                "ambience round trip");
    }
    for (const auto quality : settings::qualityChoices()) {
        require(app::toGraphicsQuality(app::toRenderQuality(quality)) == quality,
                "quality round trip");
    }
    require(app::toRenderQuality(GraphicsQuality::Low) == RenderQuality::Low &&
                app::toRenderQuality(GraphicsQuality::Medium) == RenderQuality::Medium &&
                app::toRenderQuality(GraphicsQuality::High) == RenderQuality::High,
            "quality names match");
    settings::Settings chosen;
    chosen.ambience = Ambience::Evening;
    chosen.quality = GraphicsQuality::Medium;
    const auto render = app::toRenderSettings(chosen);
    require(render.ambience == AmbiencePreset::LateDay && render.quality == RenderQuality::Medium,
            "settings to render settings");
    require(render.depthBlur, "depth blur forwarded on");
    chosen.depthBlur = false;
    require(!app::toRenderSettings(chosen).depthBlur, "disabled depth blur forwarded");
}

/**
 * @brief Vérifie le menu Options dans la session : règle d'Échap, modalité, choix appliqués au
 *        rendu et à la langue, réaffectation et info-bulles qui suivent la touche et la
 *        disposition du clavier.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkOptionsInSession() {
    using namespace tinytracks;
    using platform::RawInput;
    using settings::Action;
    using settings::Key;
    using settings::KeyChord;
    FakeRenderer renderer;
    renderer.active = rendering::RenderSettings{rendering::AmbiencePreset::SoftMorning,
                                                rendering::RenderQuality::Medium};
    app::GameSession session(renderer);
    // Clavier AZERTY simulé : la position du Q américain porte la lettre A.
    session.setKeyGlyphProvider([](Key key) -> std::optional<std::string> {
        if (key == Key::Q) {
            return std::string("A");
        }
        return std::nullopt;
    });
    RawInput raw{};
    require(session.init("en-US") &&
                pointerFrame(session, raw, {400.0, 300.0}, false, kOptionsFrame),
            "options session");
    require(session.settings().ambience == settings::Ambience::SoftMorning &&
                session.settings().quality == settings::GraphicsQuality::Medium &&
                renderer.applied == 0,
            "platform render defaults adopted without a settings file");
    require(renderer.last.options == nullptr && !session.optionsOpen(), "menu closed at start");

    escapeFrame(session, raw);
    require(session.optionsOpen() && renderer.last.options != nullptr &&
                renderer.last.optionsText != nullptr,
            "escape without a tool opens the menu, not closed in the same frame");
    idleFrames(session, raw, 30);
    require(renderer.last.options->progress == 1.0 &&
                renderer.last.optionsText->sections[3] == "Keys" &&
                !renderer.last.optionsText->title.empty(),
            "menu fully open with translated texts");
    const auto layout = renderer.last.options->layout;

    // Menu modal : un clic dans le panneau, hors des éléments, n'atteint pas le plateau.
    const auto drawn = renderer.last.options->panel;
    clickAt(session, raw, {drawn.x + 4.0, drawn.y + drawn.height - 4.0});
    require(!renderer.last.selectedGround && session.optionsOpen(),
            "modal menu keeps the pointer from the board");

    // Onglet Graphismes : ambiance, qualité et flou appliqués aussitôt au rendu.
    clickAt(session, raw, layout.tabs[1].center());
    require(renderer.last.options->tab == ui::OptionsTab::Graphics, "graphics tab clicked");
    clickAt(session, raw, layout.dropdownFields[1].center());
    clickAt(session, raw, layout.dropdownEntries[1][3].center());
    require(session.settings().ambience == settings::Ambience::Evening && renderer.active &&
                renderer.active->ambience == rendering::AmbiencePreset::LateDay &&
                renderer.applied == 1,
            "evening ambience applied as late day");
    clickAt(session, raw, layout.dropdownFields[5].center());
    clickAt(session, raw, layout.dropdownEntries[5][2].center());
    require(renderer.active->quality == rendering::RenderQuality::Low && renderer.applied == 2,
            "low quality applied");
    require(renderer.active->depthBlur, "depth blur on by default");
    clickAt(session, raw, layout.depthBlurSwitch.center());
    require(!session.settings().depthBlur && !renderer.active->depthBlur &&
                renderer.active->quality == rendering::RenderQuality::Low && renderer.applied == 3,
            "depth blur disabled immediately, quality kept");
    clickAt(session, raw, layout.tabs[0].center());
    clickAt(session, raw, layout.dropdownFields[0].center());
    clickAt(session, raw, layout.dropdownEntries[0][1].center());
    require(session.settings().language == settings::LanguagePreference::French &&
                renderer.last.optionsText->sections[3] == "Touches" && renderer.applied == 3,
            "language switched without touching the renderer");
    clickAt(session, raw, layout.tabs[2].center());

    const ui::OptionsItem rotateSlot{ui::OptionsItemKind::Binding, 0, 0};
    require(optionsItemLabel(renderer.last, rotateSlot) == "E", "default rotate key label");
    clickAt(session, raw, layout.bindingSlots[0][0].center());
    require(renderer.last.options->capturing == rotateSlot, "slot waits for a key");
    raw.pressedKey = KeyChord{Key::Q, false};
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.pressedKey.reset();
    require(session.settings().bindings.chords(Action::Rotate)[0] == KeyChord{Key::Q, false},
            "rotate rebound to the Q position");
    require(optionsItemLabel(renderer.last, rotateSlot) == "A",
            "key label follows the keyboard layout");

    escapeFrame(session, raw);
    require(!session.optionsOpen(), "escape closes the open menu");
    idleFrames(session, raw, 30);
    require(renderer.last.options == nullptr, "closing animation finished");

    // L'info-bulle de Tourner affiche la nouvelle touche, selon la disposition.
    const auto toolbar = renderer.last.toolbar.layout;
    clickAt(session, raw, toolbar.buttonCenter);
    raw.pointer = toolbar.tiles[ui::kRotateTile].center();
    idleFrames(session, raw, 40);
    require(renderer.last.tooltip == "Tourner (clic droit, A ; Maj : 22,5°)",
            "rotate tooltip follows the rebinding");

    // Échap avec une pièce en main annule l'outil sans ouvrir le menu.
    clickAt(session, raw, toolbar.tiles[1].center());
    require(renderer.last.toolbar.tiles[1].active, "piece in hand");
    raw.pointer = {400.0, 300.0};
    escapeFrame(session, raw);
    // La barre affiche l'état de l'éditeur à l'image suivante.
    idleFrames(session, raw, 1);
    require(!renderer.last.toolbar.tiles[1].active && !session.optionsOpen(),
            "escape cancels the tool first");
    escapeFrame(session, raw);
    require(session.optionsOpen(), "second escape opens the menu");
    require(renderer.last.options != nullptr && renderer.last.options->tab == ui::OptionsTab::Keys,
            "options tab remembered during the session");
}

/**
 * @brief Vérifie dans la session le levier des aiguillages de l'ovale de recette : survol, clic
 *        bref qui bascule sans sélectionner, clic ailleurs sur la pièce qui la sélectionne, et
 *        clic ignoré pendant la transition.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkTurnoutLeverInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    const auto catalog = railway::parseRailCatalog(source);
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLayout(railway::DemoLayout::Turnouts);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session with the turnout oval");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {10.0, 590.0}, false), "first frame");
    require(renderer.last.turnouts.size() == 2, "two turnouts described to the renderer");
    const auto first = renderer.last.turnouts.front();
    require(first.blend == 0.0 && first.hover == 0.0, "turnout starts straight, not hovered");
    const auto turnoutRail =
        std::ranges::find(renderer.last.rails, first.rail, &railway::PlacedRail::id);
    require(turnoutRail != renderer.last.rails.end(), "turnout rail drawn");
    const auto &definition =
        *std::ranges::find(catalog.pieces, turnoutRail->type.value, &railway::CatalogPiece::id);
    rendering::CameraController camera;
    camera.setTargetBounds(core::FlatBoard::kHalfExtent);
    const core::Viewport viewport{800.0, 600.0};
    const auto leverPixel = testing::requireValue(
        camera.projectGround({first.leverX, 0.0, first.leverZ}, viewport), "lever on screen");
    const auto center = railway::footprintCenter(definition, turnoutRail->pose);
    const auto centerPixel = testing::requireValue(
        camera.projectGround({center.x, 0.0, center.z}, viewport), "turnout on screen");
    require(std::hypot(leverPixel.x - centerPixel.x, leverPixel.y - centerPixel.y) > 30.0,
            "lever and piece centre are distinct targets");
    const auto blendOf = [&renderer](core::InstanceId rail) {
        const auto found =
            std::ranges::find(renderer.last.turnouts, rail, &rendering::TurnoutView::rail);
        return found == renderer.last.turnouts.end() ? -1.0 : found->blend;
    };
    // Survol : le levier s'illumine en douceur.
    static_cast<void>(pointerFrame(session, raw, leverPixel, false, 0.2));
    const auto hovered =
        std::ranges::find(renderer.last.turnouts, first.rail, &rendering::TurnoutView::rail);
    require(hovered != renderer.last.turnouts.end() && hovered->hover > 0.5,
            "hovered lever is highlighted");
    // Clic bref sur le levier : bascule, aucune sélection.
    clickAt(session, raw, leverPixel);
    require(renderer.last.selection.empty() && !renderer.last.selectedGround,
            "lever click neither selects the piece nor leaves a picking marker");
    static_cast<void>(pointerFrame(session, raw, leverPixel, false, 0.1));
    const double midway = blendOf(first.rail);
    require(midway > 0.0 && midway < 1.0, "blades are moving");
    // Un second clic pendant la transition est ignoré, avec un tremblement rose terre.
    clickAt(session, raw, leverPixel);
    const auto refused =
        std::ranges::find(renderer.last.turnouts, first.rail, &rendering::TurnoutView::rail);
    require(refused != renderer.last.turnouts.end() && refused->refusal > 0.0,
            "click during the transition is refused visibly");
    for (int index = 0; index < 5; ++index) {
        static_cast<void>(pointerFrame(session, raw, {10.0, 590.0}, false, 0.1));
    }
    require(blendOf(first.rail) == 1.0, "turnout settles on the diverging route");
    const auto settled =
        std::ranges::find(renderer.last.turnouts, first.rail, &rendering::TurnoutView::rail);
    require(settled != renderer.last.turnouts.end() && settled->hover == 0.0 &&
                settled->refusal == 0.0,
            "highlight fades once the pointer leaves the lever");
    // Clic sur le corps de la pièce : sélection, sans bascule.
    clickAt(session, raw, centerPixel);
    require(renderer.last.selection.size() == 1 && renderer.last.selection.front() == first.rail,
            "click on the piece selects it");
    static_cast<void>(pointerFrame(session, raw, {10.0, 590.0}, false, 0.3));
    require(blendOf(first.rail) == 1.0, "selection leaves the turnout alone");
    // Maj + clic sur le levier : la sélection reste prioritaire (ajout ou retrait).
    raw.fine = true;
    clickAt(session, raw, leverPixel);
    raw.fine = false;
    static_cast<void>(pointerFrame(session, raw, {10.0, 590.0}, false, 0.3));
    require(blendOf(first.rail) == 1.0, "shift-click on the lever edits the selection only");
}

/**
 * @brief Vérifie la lecture au démarrage, l'écriture à la fermeture du menu et de la session,
 *        et le repli avec message sur un fichier illisible.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSettingsPersistence() {
    using namespace tinytracks;
    using platform::RawInput;
    std::map<std::string, std::string, std::less<>> documents;
    const auto makeServices = [&documents] {
        platform::HostServices services;
        services.storage = std::make_unique<MemoryStorage>(documents);
        return services;
    };
    {
        FakeRenderer renderer;
        app::GameSession session(renderer);
        RawInput raw{};
        require(session.init("fr-FR", makeServices()) &&
                    pointerFrame(session, raw, {400.0, 300.0}, false, kOptionsFrame),
                "session with storage");
        require(renderer.last.toast.empty(), "missing settings file is not an error");
        escapeFrame(session, raw);
        idleFrames(session, raw, 30);
        const auto layout = renderer.last.options->layout;
        clickAt(session, raw, layout.tabs[1].center());
        clickAt(session, raw, layout.dropdownFields[1].center());
        clickAt(session, raw, layout.dropdownEntries[1][3].center());
        require(!documents.contains("settings"), "nothing written while the menu is open");
        escapeFrame(session, raw);
        require(documents.contains("settings") &&
                    documents.at("settings").find("\"evening\"") != std::string::npos,
                "settings written when the menu closes");
        idleFrames(session, raw, 30);
        escapeFrame(session, raw);
        idleFrames(session, raw, 30);
        clickAt(session, raw, layout.dropdownFields[5].center());
        clickAt(session, raw, layout.dropdownEntries[5][2].center());
        clickAt(session, raw, layout.depthBlurSwitch.center());
        session.shutdown();
        require(documents.at("settings").find("\"low\"") != std::string::npos &&
                    documents.at("settings").find("\"depth_blur\": false") != std::string::npos,
                "pending settings written at shutdown");
    }
    {
        FakeRenderer renderer;
        app::GameSession session(renderer);
        RawInput raw{};
        require(session.init("fr-FR", makeServices()) &&
                    pointerFrame(session, raw, {400.0, 300.0}, false, kOptionsFrame),
                "second session");
        require(session.settings().ambience == settings::Ambience::Evening &&
                    session.settings().quality == settings::GraphicsQuality::Low &&
                    renderer.active &&
                    renderer.active->ambience == rendering::AmbiencePreset::LateDay &&
                    renderer.active->quality == rendering::RenderQuality::Low &&
                    !session.settings().depthBlur && !renderer.active->depthBlur,
                "saved settings loaded and applied at start");
    }
    {
        documents.insert_or_assign("settings", "{ broken");
        FakeRenderer renderer;
        app::GameSession session(renderer);
        RawInput raw{};
        require(session.init("fr-FR", makeServices()), "session with a broken file");
        idleFrames(session, raw, 10);
        require(!renderer.last.toast.empty() && renderer.last.toastAlpha > 0.0 &&
                    session.settings() == settings::Settings{},
                "unreadable settings: defaults and a gentle warning");
    }
}

/**
 * @brief Recette en session de la section Circuit (P7.A) : enregistrer, vider, recharger à
 *        l'identique, refuser un fichier corrompu sans toucher au circuit, retrouver la
 *        démonstration et signaler l'absence de sauvegarde.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkCircuitInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    std::map<std::string, std::string, std::less<>> documents;
    FakeRenderer renderer;
    app::GameSession session(renderer);
    // Recette écrite sur l'ancienne boucle à trois croisements (80 pièces), plus la petite ville.
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    services.storage = std::make_unique<MemoryStorage>(documents);
    require(session.init("fr-FR", std::move(services)), "session with storage");
    platform::RawInput raw{};
    idleFrames(session, raw, 3);
    const std::vector<railway::PlacedRail> initial(renderer.last.rails.begin(),
                                                   renderer.last.rails.end());
    require(initial.size() == 80, "demo circuit at start");
    // Échap ouvre, ferme puis rouvre le menu : aucun appui n'est perdu après une fermeture.
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    require(!session.optionsOpen(), "escape closes the menu");
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    require(session.optionsOpen(), "escape reopens the menu after closing it");
    const auto layout = renderer.last.options->layout;
    const auto press = [&](ui::CircuitCommand command, int clicks) {
        for (int click = 0; click < clicks; ++click) {
            clickAt(session, raw,
                    layout.circuitButtons[static_cast<std::size_t>(command)].center());
        }
        idleFrames(session, raw, 3);
    };
    const auto notice = [&renderer]() { return renderer.last.optionsText->notice; };

    // Enregistrer : un document versionné dans le stockage, distinct des réglages.
    press(ui::CircuitCommand::Save, 1);
    require(documents.contains("circuit") &&
                documents["circuit"].find("\"format_version\": 1") != std::string::npos &&
                notice() == "Circuit enregistré.",
            "circuit saved");
    // Toute la flotte est gardée (N3.7) : le train de démonstration, dans le champ fleet.
    const std::string saved = documents["circuit"];
    require(saved.find("\"fleet\"") != std::string::npos &&
                saved.find("\"kind\": \"diesel\"") != std::string::npos,
            "fleet saved with the circuit");
    // Circuit vide : un seul clic ne fait qu'armer, le second vide le plateau.
    press(ui::CircuitCommand::Empty, 1);
    require(renderer.last.rails.size() == 80, "one click does not clear the board");
    press(ui::CircuitCommand::Empty, 1);
    require(renderer.last.rails.empty() && renderer.last.rollingStock.empty() &&
                notice() == "Plateau vidé.",
            "second click clears the board, no train");
    // Charger : le circuit revient à l'identique, train compris.
    press(ui::CircuitCommand::Load, 2);
    require(renderer.last.rails.size() == initial.size() && notice() == "Circuit chargé." &&
                !renderer.last.rollingStock.empty(),
            "saved circuit loaded");
    for (std::size_t index = 0; index < initial.size(); ++index) {
        const auto &before = initial[index];
        const auto &after = renderer.last.rails[index];
        require(before.type.value == after.type.value && before.pose.x == after.pose.x &&
                    before.pose.z == after.pose.z && before.pose.heading == after.pose.heading,
                "loaded rail identical");
    }
    // Fichier corrompu : refusé, la partie en cours reste intacte.
    press(ui::CircuitCommand::Empty, 2);
    documents["circuit"] = "{ broken";
    press(ui::CircuitCommand::Load, 2);
    require(renderer.last.rails.empty() &&
                notice() == "Le circuit enregistré est illisible : rien n\u2019a changé.",
            "corrupt save refused without touching the board");
    // Flotte invalide (type de véhicule inconnu) : refusée de même, rien n'est chargé.
    {
        const std::string diesel = "\"kind\": \"diesel\"";
        std::string invalid = saved;
        invalid.replace(invalid.find(diesel), diesel.size(), "\"kind\": \"rocket\"");
        documents["circuit"] = invalid;
    }
    press(ui::CircuitCommand::Load, 2);
    require(renderer.last.rails.empty() && renderer.last.rollingStock.empty() &&
                notice() == "Le circuit enregistré est illisible : rien n’a changé.",
            "invalid fleet refused without touching the board");
    // Démonstration, puis absence de sauvegarde.
    press(ui::CircuitCommand::Demo, 2);
    require(renderer.last.rails.size() == 80 && notice() == "Circuit de démonstration rechargé.",
            "demo circuit restored");
    documents.erase("circuit");
    press(ui::CircuitCommand::Load, 2);
    require(renderer.last.rails.size() == 80 &&
                notice() == "Aucun circuit enregistré pour l\u2019instant.",
            "missing save reported, circuit kept");

    // Annuler et Rétablir (P7.B) : Ctrl+Z revient au plateau vidé d'avant la démonstration,
    // Ctrl+Y y retourne et le train est reposé ; la tuile Annuler fait de même.
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    require(!session.optionsOpen(), "menu closed before undoing");
    const auto shortcut = [&](bool redo) {
        raw.undo = !redo;
        raw.redo = redo;
        idleFrames(session, raw, 1);
        raw.undo = false;
        raw.redo = false;
        idleFrames(session, raw, 2);
    };
    shortcut(false);
    require(renderer.last.rails.empty() && renderer.last.rollingStock.empty(),
            "ctrl+z undoes the demo reload");
    shortcut(true);
    require(renderer.last.rails.size() == 80 && !renderer.last.rollingStock.empty(),
            "ctrl+y redoes it and the train is placed again");
    const auto bar = renderer.last.toolbar.layout;
    clickAt(session, raw, bar.buttonCenter);
    idleFrames(session, raw, 30);
    require(renderer.last.toolbar.tiles[ui::kUndoTile].enabled &&
                !renderer.last.toolbar.tiles[ui::kRedoTile].enabled,
            "undo tile enabled, redo tile greyed");
    clickAt(session, raw, bar.tiles[ui::kUndoTile].center());
    idleFrames(session, raw, 2);
    require(renderer.last.rails.empty() && renderer.last.toolbar.tiles[ui::kRedoTile].enabled,
            "undo tile undoes, redo becomes available");
}

/**
 * @brief Retrouve la pose de caméra transmise au renderer (cible, azimut, inclinaison, zoom).
 * @param view Vue orthographique de la dernière image.
 * @return Pose équivalente, pour reprojeter des points comme le renderer.
 */
tinytracks::rendering::CameraPose poseOf(const tinytracks::rendering::CameraView &view) {
    const double dx = view.position.x - view.target.x;
    const double dz = view.position.z - view.target.z;
    return {view.target, std::atan2(dx, dz), std::atan2(view.position.y, std::hypot(dx, dz)),
            view.verticalSize};
}

/**
 * @brief Envoie une image où une touche vient d'être appuyée, puis la relâche.
 * @param session Session testée.
 * @param raw Entrées brutes réutilisées ; la touche est relâchée après l'image.
 * @param chord Touche appuyée, avec l'état de Ctrl.
 * @return Aucun (void).
 */
void keyFrame(tinytracks::app::GameSession &session, tinytracks::platform::RawInput &raw,
              tinytracks::settings::KeyChord chord) {
    raw.pressedKey = chord;
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.pressedKey.reset();
}

/**
 * @brief Vérifie les fonctions de caméra dans la session (N8) : vue d'ensemble par la touche
 *        Début et par le bouton de la colonne, glissement sans coupure, reprise en main.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkCameraInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    FakeRenderer renderer;
    app::GameSession session(renderer);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "camera session");
    platform::RawInput raw{};
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 2);
    const double before = renderer.last.camera.verticalSize;
    const auto *bar = renderer.last.cameraBar;
    require(bar != nullptr && bar->layout.visible, "camera column drawn");
    // Début : vue d'ensemble en glissant, jamais d'un coup.
    keyFrame(session, raw, {settings::Key::Home, false});
    const double first = renderer.last.camera.verticalSize;
    idleFrames(session, raw, 70);
    const auto overview = poseOf(renderer.last.camera);
    require(first != overview.size && std::abs(first - before) < std::abs(overview.size - before),
            "overview glides from the current view");
    require(std::abs(overview.pitch - rendering::kOverviewPitch) < 1e-6 &&
                std::abs(std::remainder(overview.yaw, std::numbers::pi / 2.0)) < 1e-6,
            "overview from above, aligned on a quarter turn");
    rendering::CameraController check;
    check.setPose(overview);
    for (const auto &rail : renderer.last.rails) {
        const auto pixel = testing::requireValue(
            check.projectGround({static_cast<double>(rail.pose.x) / railway::kPoseScale, 0.0,
                                 static_cast<double>(rail.pose.z) / railway::kPoseScale},
                                {800.0, 600.0}),
            "projected piece");
        require(pixel.x >= 0.0 && pixel.x <= 800.0 && pixel.y >= 0.0 && pixel.y <= 600.0,
                "every piece inside the overview");
    }
    // R : retour à la vue de référence.
    raw.pressedKey = settings::KeyChord{settings::Key::R, false};
    raw.recenter = true;
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.recenter = false;
    raw.pressedKey.reset();
    idleFrames(session, raw, 90);
    require(std::abs(renderer.last.camera.verticalSize - 12.0) < 1e-3, "recentred view");
    const auto button =
        renderer.last.cameraBar->layout.buttons[ui::cameraButtonIndex(ui::CameraButton::Overview)];
    clickAt(session, raw, button.center());
    require(!renderer.last.selectedGround, "camera button keeps the click from the board");
    // Molette pendant un glissement : le joueur reprend la main, la caméra ne repart pas.
    idleFrames(session, raw, 10);
    raw.wheel = 1.0;
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false, kOptionsFrame));
    raw.wheel = 0.0;
    const double stopped = renderer.last.camera.verticalSize;
    idleFrames(session, raw, 90);
    require(std::abs(renderer.last.camera.verticalSize - overview.size) > 0.5 &&
                renderer.last.camera.verticalSize < stopped,
            "wheel during the glide takes the camera back");
    // Caméra embarquée (N8.2) : sans véhicule choisi, le bouton monte sur la tête du train actif.
    raw.pressedKey = settings::KeyChord{settings::Key::R, false};
    raw.recenter = true;
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.recenter = false;
    raw.pressedKey.reset();
    idleFrames(session, raw, 90);
    const auto reference = poseOf(renderer.last.camera);
    const auto onboard =
        renderer.last.cameraBar->layout.buttons[ui::cameraButtonIndex(ui::CameraButton::Onboard)];
    clickAt(session, raw, onboard.center());
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 70);
    const auto riding = poseOf(renderer.last.camera);
    require(std::abs(riding.pitch - rendering::kOnboardPitch) < 1e-6 &&
                std::abs(riding.size - rendering::kOnboardSize) < 1e-6,
            "onboard camera rides low behind the cab");
    require(
        renderer.last.cameraBar->buttons[ui::cameraButtonIndex(ui::CameraButton::Onboard)].active,
        "onboard button shown active");
    rendering::CameraController ride;
    ride.setPose(riding);
    const auto lead = renderer.last.rollingStock.front();
    const auto cab = testing::requireValue(
        ride.projectPoint({lead.x, lead.y + 0.4, lead.z}, {800.0, 600.0}), "cab on screen");
    require(std::abs(cab.x - 400.0) < 120.0 && cab.y > 250.0 && cab.y < 600.0,
            "the train is in front of the onboard camera");
    // Le train roule : la caméra le suit, il reste au même endroit de l'écran.
    commandFrame(session, raw, raw.pointer, raw.trainAccelerate);
    commandFrame(session, raw, raw.pointer, raw.trainAccelerate);
    idleFrames(session, raw, 120);
    const auto &moved = renderer.last.rollingStock.front();
    rendering::CameraController follow;
    follow.setPose(poseOf(renderer.last.camera));
    const auto still = testing::requireValue(
        follow.projectPoint({moved.x, moved.y + 0.4, moved.z}, {800.0, 600.0}), "cab still");
    require(std::hypot(moved.x - lead.x, moved.z - lead.z) > 0.5 &&
                std::abs(still.x - cab.x) < 2.0 && std::abs(still.y - cab.y) < 2.0,
            "the onboard camera rides along with the train");
    commandFrame(session, raw, raw.pointer, raw.trainStop);
    // Échap : retour en glissant à la vue d'avant, sans ouvrir le menu.
    escapeFrame(session, raw);
    require(!session.optionsOpen(), "escape leaves the camera before opening the menu");
    idleFrames(session, raw, 70);
    const auto back = poseOf(renderer.last.camera);
    require(std::abs(back.size - reference.size) < 1e-6 &&
                std::abs(back.pitch - reference.pitch) < 1e-6,
            "escape glides back to the previous view");
    // Un nouvel appui passe au véhicule suivant : après la tête du train, une voiture.
    clickAt(session, raw, onboard.center());
    idleFrames(session, raw, 10);
    clickAt(session, raw, onboard.center());
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 70);
    require(std::abs(poseOf(renderer.last.camera).pitch - rendering::kOnboardPitch) < 1e-6 &&
                !renderer.last.cars.empty(),
            "second press rides a car");
    // Clic sur une voiture vue d'ensemble : elle est choisie, le bouton y fait monter.
    keyFrame(session, raw, {settings::Key::Home, false});
    idleFrames(session, raw, 70);
    rendering::CameraController above;
    above.setPose(poseOf(renderer.last.camera));
    const core::Viewport screen{800.0, 600.0};
    std::optional<rendering::CarDraw> other;
    core::Vec2 otherPixel{};
    for (const auto &car : renderer.last.cars) {
        const auto pixel = above.projectPoint({car.x, car.y, car.z}, screen);
        if (pixel && pixel->x > 60.0 && pixel->x < 670.0 && pixel->y > 140.0 && pixel->y < 520.0) {
            other = car;
            otherPixel = *pixel;
            break;
        }
    }
    const auto chosen = testing::requireValue(other, "another car on screen");
    clickAt(session, raw, otherPixel);
    require(renderer.last.toast.find("Voiture choisie") != std::string_view::npos,
            "clicking a car chooses it");
    clickAt(session, raw, onboard.center());
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 70);
    rendering::CameraController onChosen;
    onChosen.setPose(poseOf(renderer.last.camera));
    bool ahead = false;
    for (const auto &car : renderer.last.cars) {
        const auto pixel = onChosen.projectPoint({car.x, car.y + 0.3, car.z}, screen);
        ahead = ahead || (car.red == chosen.red && car.green == chosen.green &&
                          car.blue == chosen.blue && pixel && std::abs(pixel->x - 400.0) < 60.0 &&
                          pixel->y > 260.0 && pixel->y < 600.0);
    }
    require(ahead, "the onboard camera rides the chosen car");
    escapeFrame(session, raw);
    idleFrames(session, raw, 70);
    // Poursuite (N8.3) : le train actif reste au centre, rotation et zoom libres.
    const auto chaseButton =
        renderer.last.cameraBar->layout.buttons[ui::cameraButtonIndex(ui::CameraButton::Chase)];
    clickAt(session, raw, chaseButton.center());
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 70);
    const auto chasing = poseOf(renderer.last.camera);
    require(std::abs(chasing.pitch - rendering::kChasePitch) < 1e-6 &&
                std::abs(chasing.size - rendering::kChaseSize) < 1e-6,
            "chase view from afar");
    const auto centred = [&] {
        rendering::CameraController check;
        check.setPose(poseOf(renderer.last.camera));
        const auto &part = renderer.last.rollingStock.front();
        const auto pixel = testing::requireValue(
            check.projectPoint({part.x, part.y + 0.4, part.z}, screen), "chased train");
        return std::abs(pixel.x - 400.0) < 2.0 && std::abs(pixel.y - 300.0) < 2.0;
    };
    require(centred(), "chased train at the centre");
    commandFrame(session, raw, raw.pointer, raw.trainAccelerate);
    raw.wheel = 1.0;
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.wheel = 0.0;
    idleFrames(session, raw, 90);
    require(centred() && poseOf(renderer.last.camera).size < rendering::kChaseSize - 1.0,
            "zoom stays free while the moving train is followed");
    commandFrame(session, raw, raw.pointer, raw.trainStop);
    escapeFrame(session, raw);
    idleFrames(session, raw, 70);
    require(std::abs(poseOf(renderer.last.camera).pitch - rendering::kChasePitch) > 0.1,
            "escape leaves the chase");
    // Retour en douceur (N8.4) : Échap après la vue d'ensemble, puis double-clic dans le vide.
    raw.pressedKey = settings::KeyChord{settings::Key::R, false};
    raw.recenter = true;
    static_cast<void>(pointerFrame(session, raw, raw.pointer, false, kOptionsFrame));
    raw.recenter = false;
    raw.pressedKey.reset();
    idleFrames(session, raw, 90);
    keyFrame(session, raw, {settings::Key::Home, false});
    idleFrames(session, raw, 70);
    escapeFrame(session, raw);
    require(!session.optionsOpen(), "escape returns before opening the menu");
    const double halfway = renderer.last.camera.verticalSize;
    idleFrames(session, raw, 70);
    require(std::abs(renderer.last.camera.verticalSize - 12.0) < 1e-6 &&
                std::abs(halfway - 12.0) > 0.1,
            "escape glides back to the view before the overview");
    escapeFrame(session, raw);
    require(session.optionsOpen(), "second escape opens the menu");
    escapeFrame(session, raw);
    idleFrames(session, raw, 40);
    require(!session.optionsOpen(), "menu closed again");
    keyFrame(session, raw, {settings::Key::Home, false});
    idleFrames(session, raw, 70);
    const core::Vec2 nothing{400.0, 12.0};
    clickAt(session, raw, nothing);
    clickAt(session, raw, nothing);
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 70);
    require(std::abs(renderer.last.camera.verticalSize - 12.0) < 1e-6,
            "double click in the void glides back to the previous view");

    // Zoom vers le pointeur (N8.6) : molette hors du centre, le point visé reste sous le
    // pointeur à chaque image ; pincement : le milieu des deux doigts reste fixe.
    const auto groundUnder = [&renderer](core::Vec2 pixel) {
        rendering::CameraController shown;
        shown.setPose(poseOf(renderer.last.camera));
        return testing::requireValue(shown.pickGround(pixel, {800.0, 600.0}),
                                     "ground under the pixel");
    };
    raw.pointer = {600.0, 200.0};
    idleFrames(session, raw, 2);
    const auto aimed = groundUnder(raw.pointer);
    raw.wheel = 2.0;
    idleFrames(session, raw, 1);
    raw.wheel = 0.0;
    for (int frame = 0; frame < 40; ++frame) {
        idleFrames(session, raw, 1);
        const auto under = groundUnder(raw.pointer);
        require(std::abs(under.x - aimed.x) < 1e-6 && std::abs(under.z - aimed.z) < 1e-6,
                "wheel zoom keeps the aimed point under the pointer");
    }
    require(renderer.last.camera.verticalSize < 11.0, "wheel zoomed in");
    // Le zoom à la molette achève son lissage avant le pincement mesuré.
    idleFrames(session, raw, 200);
    const core::Vec2 middle{250.0, 380.0};
    const auto pinched = groundUnder(middle);
    const double sizeBefore = renderer.last.camera.verticalSize;
    raw.touchCount = 2;
    for (int frame = 0; frame <= 20; ++frame) {
        const double spread = 40.0 + 4.0 * frame;
        raw.pointer = {middle.x - spread, middle.y};
        raw.secondTouch = {middle.x + spread, middle.y};
        idleFrames(session, raw, 1);
    }
    raw.touchCount = 0;
    raw.pointer = middle;
    idleFrames(session, raw, 60);
    const auto kept = groundUnder(middle);
    require(renderer.last.camera.verticalSize < sizeBefore - 1.0 &&
                std::abs(kept.x - pinched.x) < 1e-6 && std::abs(kept.z - pinched.z) < 1e-6,
            "pinch zooms toward the middle of the fingers");
}

/**
 * @brief Vérifie les points de vue mémorisés dans la session (N8.5) : Ctrl+chiffre et appui
 *        long enregistrent, chiffre et clic reviennent en glissant, emplacement vide signalé,
 *        sauvegarde avec le circuit, oubli au plateau vidé et retour au chargement.
 * @param catalogPath Chemin du catalogue ferroviaire réel.
 * @return Aucun (void).
 */
void checkCameraViewsInSession(const char *catalogPath) {
    using namespace tinytracks;
    std::ifstream stream(catalogPath, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    std::map<std::string, std::string, std::less<>> documents;
    FakeRenderer renderer;
    app::GameSession session(renderer);
    session.setDemoLayout(railway::DemoLayout::Crossings);
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    services.storage = std::make_unique<MemoryStorage>(documents);
    require(session.init("fr-FR", std::move(services)), "views session");
    platform::RawInput raw{};
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 2);
    const auto viewButton = [&renderer](int slot) {
        return renderer.last.cameraBar->buttons[ui::cameraButtonIndex(ui::CameraButton::View1) +
                                                static_cast<std::size_t>(slot - 1)];
    };
    require(!viewButton(1).marked && !viewButton(4).marked, "no saved view at start");
    // Vue rapprochée, enregistrée par Ctrl+1.
    raw.wheel = 2.0;
    idleFrames(session, raw, 1);
    raw.wheel = 0.0;
    idleFrames(session, raw, 90);
    const auto saved = poseOf(renderer.last.camera);
    keyFrame(session, raw, {settings::Key::Digit1, true});
    idleFrames(session, raw, 2);
    require(viewButton(1).marked && !viewButton(2).marked &&
                renderer.last.toast.find("enregistr") != std::string_view::npos,
            "ctrl+1 saves the current view");
    // Vue d'ensemble, puis 1 : retour en glissant, jamais d'un coup.
    keyFrame(session, raw, {settings::Key::Home, false});
    idleFrames(session, raw, 70);
    const double far = renderer.last.camera.verticalSize;
    keyFrame(session, raw, {settings::Key::Digit1, false});
    const double first = renderer.last.camera.verticalSize;
    require(std::abs(first - saved.size) > 0.1 &&
                std::abs(first - far) < std::abs(far - saved.size),
            "recall glides from the current view");
    idleFrames(session, raw, 70);
    const auto back = poseOf(renderer.last.camera);
    require(std::abs(back.size - saved.size) < 1e-6 &&
                std::abs(back.target.x - saved.target.x) < 1e-6 &&
                std::abs(back.target.z - saved.target.z) < 1e-6 &&
                std::abs(back.yaw - saved.yaw) < 1e-6,
            "recall reaches the saved view");
    // Échap rend la vue d'avant le rappel (la vue d'ensemble).
    escapeFrame(session, raw);
    idleFrames(session, raw, 70);
    require(!session.optionsOpen() && std::abs(renderer.last.camera.verticalSize - far) < 1e-6,
            "escape goes back to the view before the recall");
    // Emplacement vide : message, la caméra ne bouge pas.
    keyFrame(session, raw, {settings::Key::Digit3, false});
    idleFrames(session, raw, 2);
    require(renderer.last.toast.find("vide") != std::string_view::npos &&
                std::abs(renderer.last.camera.verticalSize - far) < 1e-6,
            "empty view reported, camera kept");
    // Appui long sur le bouton 2 : enregistre la vue d'ensemble sans y revenir.
    const auto second = viewButton(2).bounds.center();
    static_cast<void>(pointerFrame(session, raw, second, false, 1.0 / 60.0));
    for (int frame = 0; frame < 50; ++frame) {
        static_cast<void>(pointerFrame(session, raw, second, true, 1.0 / 60.0));
    }
    static_cast<void>(pointerFrame(session, raw, second, false, 1.0 / 60.0));
    require(viewButton(2).marked, "long press saves view 2");
    // Clic sur le bouton 1 : retour à la vue rapprochée.
    clickAt(session, raw, viewButton(1).bounds.center());
    raw.pointer = {400.0, 300.0};
    idleFrames(session, raw, 70);
    require(std::abs(renderer.last.camera.verticalSize - saved.size) < 1e-6,
            "clicking view 1 recalls it");

    // Sauvegarde avec le circuit, champ facultatif, format inchangé.
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    require(session.optionsOpen(), "menu open for the circuit section");
    const auto layout = renderer.last.options->layout;
    const auto press = [&](ui::CircuitCommand command, int clicks) {
        for (int click = 0; click < clicks; ++click) {
            clickAt(session, raw,
                    layout.circuitButtons[static_cast<std::size_t>(command)].center());
        }
        idleFrames(session, raw, 3);
    };
    press(ui::CircuitCommand::Save, 1);
    const std::string file = documents["circuit"];
    require(file.find("\"format_version\": 1") != std::string::npos &&
                file.find("\"camera_views\"") != std::string::npos &&
                file.find("\"slot\": 2") != std::string::npos &&
                file.find("\"slot\": 3") == std::string::npos,
            "views saved with the circuit");
    press(ui::CircuitCommand::Empty, 2);
    require(!viewButton(1).marked && !viewButton(2).marked, "emptied board forgets the views");
    press(ui::CircuitCommand::Load, 2);
    require(viewButton(1).marked && viewButton(2).marked && !viewButton(3).marked,
            "loaded circuit brings its views back");
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    require(!session.optionsOpen(), "menu closed after loading");
    keyFrame(session, raw, {settings::Key::Digit1, false});
    idleFrames(session, raw, 70);
    require(std::abs(renderer.last.camera.verticalSize - saved.size) < 1e-6,
            "loaded view 1 recalled");
    // Vue invalide dans le fichier : refusée, la partie et ses vues restent intactes.
    std::string invalid = file;
    const std::string slot = "\"slot\": 2";
    invalid.replace(invalid.find(slot), slot.size(), "\"slot\": 9");
    documents["circuit"] = invalid;
    // Le premier Échap rend la vue d'avant le rappel, le second ouvre le menu.
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    escapeFrame(session, raw);
    idleFrames(session, raw, 30);
    require(session.optionsOpen(), "menu open again");
    press(ui::CircuitCommand::Empty, 2);
    press(ui::CircuitCommand::Load, 2);
    require(renderer.last.rails.empty() && !viewButton(1).marked,
            "invalid view refused without touching the board");
}

} // namespace

/**
 * @brief Exécute les recettes de composition sans dépendance au GPU.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue ferroviaire réel en premier argument.
 * @return Zéro en cas de succès.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        checkCatalogs();
        checkSession();
        checkToolbarInSession();
        checkSelectionGestures(argv[1]);
        checkClipboardInSession(argv[1]);
        checkTurnoutLeverInSession(argv[1]);
        checkRenderPreferences();
        checkOptionsInSession();
        checkSettingsPersistence();
        checkContemplationInSession();
        checkSteamInSession(argv[1]);
        checkRollingStockInSession(argv[1]);
        checkShuntingInSession(argv[1]);
        checkActiveTrainInSession(argv[1]);
        checkDerailmentInSession(argv[1]);
        checkCameraInSession(argv[1]);
        checkCameraViewsInSession(argv[1]);
        checkCircuitInSession(argv[1]);
        std::cout << "Catalogs, toolbar capture, application session, selection gestures, "
                     "copy-paste, turnout lever, options menu, settings and circuit save: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
