/**
 * @file session_test.cpp
 * @brief Recette sans GPU de la localisation, de la barre d'outils et de la session de jeu.
 */
#include "app/game_session.hpp"
#include "require_value.hpp"

#include <iostream>
#include <stdexcept>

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
} // namespace

/**
 * @brief Exécute les recettes de composition sans dépendance au GPU.
 * @param none Aucun paramètre.
 * @return Zéro en cas de succès.
 */
int main() {
    try {
        checkCatalogs();
        checkSession();
        checkToolbarInSession();
        std::cout << "Catalogs, toolbar capture, application session: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
