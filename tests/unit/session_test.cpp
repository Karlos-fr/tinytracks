/**
 * @file session_test.cpp
 * @brief Recette sans GPU de la localisation, du menu et de la composition applicative.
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
    require(catalogs.text("ui.menu.language") == "Langue : français", "French UTF-8");
    require(catalogs.plural("ui.status.trains", 0).value() == "0 train", "French zero");
    require(catalogs.plural("ui.status.trains", 2).value() == "2 trains", "French plural");
    require(catalogs.format("ui.status.trains.one", {}).error() == FormatError::MissingArgument,
            "missing named argument");
    require(catalogs.format("ui.menu.title", {{"extra", "1"}}).error() ==
                FormatError::ExtraArgument,
            "extra named argument");
    require(catalogs.text("ui.missing") == "ui.missing", "visible missing key");
    Catalogs fallback({.english = kEnglish, .french = {}, .pseudo = kPseudo});
    fallback.setLocale(Locale::French);
    require(fallback.text("ui.menu.language") == "Language: English", "English fallback");
    catalogs.setLocale(resolveLocale("de-DE"));
    require(catalogs.plural("ui.status.trains", 0).value() == "0 trains", "English zero");
    catalogs.setLocale(resolveLocale("qps-ploc"));
    require(catalogs.text("ui.menu.title").starts_with("[!!"), "pseudo locale");
    require(catalogs.plural("ui.status.trains", 2)->find('2') != std::string::npos,
            "pseudo parameters");
}

/**
 * @brief Vérifie la capture UI, la bascule à chaud et le cycle de vie de l'application.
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
    const auto menu = renderer.last.menu;
    raw.pointer = {menu.language.x + 5.0, menu.language.y + 5.0};
    raw.primaryDown = true;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    raw.primaryDown = false;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    require(renderer.last.language == "Langue : français" && !renderer.last.selectedGround,
            "language button captures pointer");
    raw.pointer = {menu.zoomTrack.x + 1.0, menu.zoomTrack.y + 1.0};
    raw.primaryDown = true;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    raw.pointer.x = menu.zoomTrack.x + menu.zoomTrack.width + 100.0;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    raw.primaryDown = false;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    require(renderer.last.zoomFraction > 0.99 && !renderer.last.selectedGround,
            "slider retains capture outside panel");
    raw.pointer = {400.0, 300.0};
    raw.primaryDown = true;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
    raw.primaryDown = false;
    static_cast<void>(session.frame(0.0, raw, viewport, {}));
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
    const auto small = tinytracks::ui::makeMenuLayout({240.0, 160.0});
    require(small.visible && small.panel.x + small.panel.width < 240.0 &&
                small.panel.y + small.panel.height < 160.0,
            "responsive small viewport");

    FakeRenderer demoRenderer;
    tinytracks::app::GameSession demo(demoRenderer, tinytracks::rendering::SceneKind::Diorama);
    require(demo.init("en") && demo.frame(0.0, {}, viewport, {}) &&
                demoRenderer.last.scene == tinytracks::rendering::SceneKind::Diorama,
            "diorama remains a distinct demonstration");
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
        std::cout << "Catalogs, UI capture, application session: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
