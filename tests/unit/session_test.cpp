/**
 * @file session_test.cpp
 * @brief Recette sans GPU de la localisation, de la barre d'outils, de la session de jeu et
 *        des gestes de sélection, de déplacement et de copier-coller.
 */
#include "app/game_session.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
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

    /**
     * @brief Mémorise l'image issue de l'orchestration.
     * @param frame Données dont les chaînes intégrées restent valides.
     * @return Aucun (void).
     */
    void draw(const tinytracks::rendering::RenderFrame &frame) override {
        last = frame;
        ++draws;
    }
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
    require(catalogs.text("ui.toolbar.delete") == "Supprimer (Suppr)", "French toolbar text");
    require(catalogs.text("ui.toolbar.copy") == "Copier (Ctrl+C)" &&
                catalogs.text("ui.toolbar.paste") == "Coller (Ctrl+V)",
            "French clipboard texts");
    require(catalogs.text("rail.crossing_90") == "Croisement 90°", "French UTF-8");
    require(catalogs.plural("ui.status.trains", 0).value() == "0 train", "French zero");
    require(catalogs.plural("ui.status.trains", 2).value() == "2 trains", "French plural");
    require(catalogs.format("ui.status.trains.one", {}).error() == FormatError::MissingArgument,
            "missing named argument");
    require(catalogs.format("ui.toolbar.rotate", {{"extra", "1"}}).error() ==
                FormatError::ExtraArgument,
            "extra named argument");
    require(catalogs.text("ui.missing") == "ui.missing", "visible missing key");
    Catalogs fallback({.english = kEnglish, .french = {}, .pseudo = kPseudo});
    fallback.setLocale(Locale::French);
    require(fallback.text("ui.toolbar.rotate") == "Rotate (right click, E; Shift: 22.5°)",
            "English fallback");
    catalogs.setLocale(resolveLocale("de-DE"));
    require(catalogs.plural("ui.status.trains", 0).value() == "0 trains", "English zero");
    require(catalogs.text("ui.toolbar.delete") == "Delete (Del)", "English toolbar text");
    require(catalogs.text("ui.toolbar.copy") == "Copy (Ctrl+C)" &&
                catalogs.text("ui.toolbar.paste") == "Paste (Ctrl+V)",
            "English clipboard texts");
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
                renderer.last.boardHalfExtent == tinytracks::world::FlatBoard::kHalfExtent,
            "bounded board is the default scene");
    require(renderer.last.toolbar.layout.visible && !renderer.last.toolbar.open,
            "toolbar button visible, bar folded");
    require(renderer.last.pieceModels[0] == "rail.straight" &&
                renderer.last.pieceModels[4] == "rail.crossing_90",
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
    static_cast<void>(pointerFrame(session, raw, layout.tiles[2].center(), true));
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, true));
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(!renderer.last.toolbar.tiles[2].active && !renderer.last.selectedGround,
            "drag-off neither picks nor taps");
    clickAt(session, raw, layout.tiles[1].center());
    require(renderer.last.toolbar.tiles[1].active && !renderer.last.preview,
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
    clickAt(session, raw, layout.tiles[1].center());
    static_cast<void>(pointerFrame(session, raw, {400.0, 300.0}, false));
    require(!renderer.last.toolbar.tiles[1].active && !renderer.last.preview,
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
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session with the demo circuit");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first frame");
    const std::vector<railway::PlacedRail> initial(renderer.last.rails.begin(),
                                                   renderer.last.rails.end());
    require(!initial.empty() && renderer.last.rollingStock.size() == simulation::kTrainPartCount,
            "demo circuit and locomotive loaded");
    railway::PlacedRailList list;
    for (const auto &rail : initial) {
        (void)testing::requireValue(list.add(rail.type, rail.pose), "mirror rail");
    }
    const auto network = testing::requireValue(railway::buildRailNetwork(catalog, list), "graph");
    // La caméra de la session reste à sa pose initiale : les images de test durent zéro seconde
    // ou ne changent pas la pose souhaitée.
    rendering::CameraController camera;
    camera.setTargetBounds(world::FlatBoard::kHalfExtent);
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
    for (const auto &rail : list.rails()) {
        const auto train = simulation::Train::placeOnRail(rail.id, catalog, list, network);
        if (train) {
            locked = train->occupiedRails(catalog, list, network);
            break;
        }
    }
    require(!locked.empty(), "rails under the locomotive");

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
    const auto lockedRail = std::ranges::find_if(list.rails(), [&](const auto &rail) {
        return std::ranges::find(locked, rail.id) != locked.end() &&
               railUnder(railPixel(camera, catalog, rail)) == rail.id;
    });
    require(lockedRail != list.rails().end(), "pickable rail under the locomotive");
    const auto lockedPixel = railPixel(camera, catalog, *lockedRail);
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
    platform::HostServices services;
    services.resources = std::make_unique<CatalogResources>(source);
    require(session.init("fr-FR", std::move(services)), "session with the demo circuit");
    platform::RawInput raw{};
    require(pointerFrame(session, raw, {400.0, 300.0}, false), "first frame");
    const std::vector<railway::PlacedRail> initial(renderer.last.rails.begin(),
                                                   renderer.last.rails.end());
    rendering::CameraController camera;
    camera.setTargetBounds(world::FlatBoard::kHalfExtent);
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
        std::cout << "Catalogs, toolbar capture, application session, selection gestures, "
                     "copy-paste: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
