/**
 * @file application.cpp
 * @brief Branche la session commune sur les lanceurs natifs et Web.
 */
#include "application.hpp"
#include "app/game_session.hpp"
#include "core/project_info.hpp"
#include "platform/common/key_glyphs.hpp"
#include "platform/desktop/window_icon.hpp"
#include "rendering/backend_info.hpp"
#include "rendering/raylib_renderer.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <locale>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

namespace {

/**
 * @brief Détermine la préférence de langue de l'hôte avec un override de développement.
 * @param none Aucun paramètre.
 * @return Identifiant de locale ou anglais de repli.
 */
std::string preferredLocale() {
    if (const char *overrideLocale = std::getenv("TINYTRACKS_LOCALE");
        overrideLocale && *overrideLocale) {
        return overrideLocale;
    }
#ifdef __EMSCRIPTEN__
    const char *locale = emscripten_run_script_string("navigator.language || 'en'");
    return locale ? locale : "en";
#else
    try {
        return std::locale("").name();
    } catch (const std::runtime_error &) {
        return "en";
    }
#endif
}

/**
 * @brief Lit la locomotive de développement demandée par TINYTRACKS_LOCOMOTIVE (N2) : steam pose
 *        le train à vapeur et son tender au premier lancement et par la démonstration ; toute
 *        autre valeur, ou son absence, garde la diesel. Le joueur pose les siennes depuis la
 *        barre d'outils (N3.1).
 * @param none Aucun paramètre.
 * @return Locomotive du train posé automatiquement.
 */
tinytracks::simulation::LocomotiveKind preferredLocomotive() {
    std::string value;
#ifdef _MSC_VER
    // MSVC déconseille getenv ; _dupenv_s alloue une copie à libérer.
    char *copy = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&copy, &size, "TINYTRACKS_LOCOMOTIVE") == 0 && copy != nullptr) {
        value = copy;
        std::free(copy);
    }
#else
    if (const char *raw = std::getenv("TINYTRACKS_LOCOMOTIVE"); raw != nullptr) {
        value = raw;
    }
#endif
    return value == "steam" ? tinytracks::simulation::LocomotiveKind::Steam
                            : tinytracks::simulation::LocomotiveKind::Diesel;
}

/**
 * @brief Lit le circuit de développement demandé par TINYTRACKS_DEMO_CIRCUIT.
 *
 * La valeur turnouts charge l'ovale de recette des aiguillages (P6.A), storey l'ovale posé à un
 * étage au-dessus d'une ligne au sol (P6.C), ramp la boucle qui monte et redescend par dix rampes
 * au-dessus d'une voie au sol (P6.D), bridge la même boucle dont une partie de la section haute
 * est pontée (P6.F), infinity le huit dont une diagonale franchit l'autre sur un pont (P6.G),
 * r56 les deux ovales concentriques R40 au sol et R56 à un étage (P6.H), curves les ovales
 * concentriques de la R40 à la R120 et le cercle de R32 (P6.J), roads la boucle routière à
 * rond-point, feux et stop autour d'un ovale R40 (P8.A2), crossings l'ancienne boucle de
 * présentation à trois croisements, n5 la recette de tous les aiguillages (N5) et n5_simple,
 * n5_wye, n5_curved, n5_three_way ou n5_crossover celle d'une seule variante, n6 la recette des
 * pièces de voie complexes (N6) et n6_slips, n6_crossovers, n6_yard, n6_forks, n6_crossings ou
 * n6_close celle des traversées-jonctions, des communications, des faisceaux, des virages
 * compacts et embranchements, des croisements ou des aiguillages à entraxe réduit N6,
 * n6_uncoupler l'ovale des aiguillages avec deux sections de dételage ; toute autre valeur,
 * ou son absence, charge la petite ville
 * complète (voie fermée avec pont et passage à niveau, routes sans impasse), circuit par défaut.
 * @param none Aucun paramètre.
 * @return Circuit à charger au démarrage.
 */
tinytracks::railway::DemoLayout preferredDemoLayout() {
    const char *value = std::getenv("TINYTRACKS_DEMO_CIRCUIT");
    if (value != nullptr && std::string_view(value) == "turnouts") {
        return tinytracks::railway::DemoLayout::Turnouts;
    }
    if (value != nullptr && std::string_view(value) == "storey") {
        return tinytracks::railway::DemoLayout::Storey;
    }
    if (value != nullptr && std::string_view(value) == "ramp") {
        return tinytracks::railway::DemoLayout::Ramp;
    }
    if (value != nullptr && std::string_view(value) == "bridge") {
        return tinytracks::railway::DemoLayout::Bridge;
    }
    if (value != nullptr && std::string_view(value) == "infinity") {
        return tinytracks::railway::DemoLayout::InfinityLoop;
    }
    if (value != nullptr && std::string_view(value) == "r56") {
        return tinytracks::railway::DemoLayout::Concentric;
    }
    if (value != nullptr && std::string_view(value) == "curves") {
        return tinytracks::railway::DemoLayout::Curves;
    }
    if (value != nullptr && std::string_view(value) == "roads") {
        return tinytracks::railway::DemoLayout::Roads;
    }
    if (value != nullptr && std::string_view(value) == "crossings") {
        return tinytracks::railway::DemoLayout::Crossings;
    }
    using tinytracks::railway::DemoLayout;
    constexpr std::array<std::pair<std::string_view, DemoLayout>, 14> kTurnoutLayouts{
        {{"n5", DemoLayout::TurnoutFamily},
         {"n5_simple", DemoLayout::TurnoutsSimple},
         {"n5_wye", DemoLayout::TurnoutsWye},
         {"n5_curved", DemoLayout::TurnoutsCurved},
         {"n5_three_way", DemoLayout::TurnoutsThreeWay},
         {"n5_crossover", DemoLayout::TurnoutsCrossover},
         {"n6", DemoLayout::Network},
         {"n6_slips", DemoLayout::NetworkSlips},
         {"n6_crossovers", DemoLayout::NetworkCrossovers},
         {"n6_yard", DemoLayout::NetworkYard},
         {"n6_forks", DemoLayout::NetworkForks},
         {"n6_crossings", DemoLayout::NetworkCrossings},
         {"n6_close", DemoLayout::NetworkClose},
         {"n6_uncoupler", DemoLayout::NetworkUncoupler}}};
    for (const auto &[name, layout] : kTurnoutLayouts) {
        if (value != nullptr && std::string_view(value) == name) {
            return layout;
        }
    }
    return tinytracks::railway::DemoLayout::Town;
}

#ifdef __EMSCRIPTEN__
/** @brief État CPU conservé durant toute la vie du module Web. */
struct WebSession {
    /**
     * @brief Prépare la session CPU pour la scène demandée sans ouvrir la fenêtre.
     * @param scene Plateau jouable normal ou diorama graphique de démonstration.
     * @return Aucun (constructeur).
     */
    explicit WebSession(tinytracks::rendering::SceneKind scene) : game(renderer, scene) {
    }

    /** @brief Backend de la fenêtre. */
    tinytracks::rendering::RaylibRenderer renderer;
    /** @brief Session indépendante du contexte GPU. */
    tinytracks::app::GameSession game;
    /** @brief Contexte perdu et rendu interdit. */
    bool lost{};
    /** @brief Reconstruction de la fenêtre demandée. */
    bool restore{};
};

/**
 * @brief Enregistre la perte ou la restauration du contexte sans dessiner dans le callback.
 * @param eventType Type d'événement WebGL.
 * @param event Données inutilisées de l'événement.
 * @param data Pointeur non nul vers la session Web.
 * @return Vrai pour autoriser la restauration du contexte.
 */
EM_BOOL webContextEvent(int eventType, const void *event, void *data) {
    static_cast<void>(event);
    auto &session = *static_cast<WebSession *>(data);
    session.lost = eventType == EMSCRIPTEN_EVENT_WEBGLCONTEXTLOST;
    session.restore = !session.lost;
    return EM_TRUE;
}

/**
 * @brief Exécute une image à la demande du navigateur, sans boucle bloquante.
 * @param data Pointeur non nul vers la session Web conservée par le module.
 * @return Aucun (void).
 */
void frameWeb(void *data) {
    auto &session = *static_cast<WebSession *>(data);
    EmscriptenVisibilityChangeEvent visibility{};
    const bool hidden =
        emscripten_get_visibility_status(&visibility) == EMSCRIPTEN_RESULT_SUCCESS &&
        visibility.hidden;
    if (session.lost || hidden) {
        static_cast<void>(session.game.frame(0.0, {}, {}, {false, !session.lost, false}));
        return;
    }
    if (session.restore) {
        session.restore = false;
        static_cast<void>(session.game.frame(0.0, {}, {}, {false, false, false}));
        // Même reconstruction de fenêtre que la sonde P0.07 : close libère modèles, textures et
        // pipeline du contexte perdu, openWindow puis les tranches de chargement les recréent.
        session.renderer.close();
        if (!session.renderer.openWindow()) {
            session.game.shutdown();
            emscripten_cancel_main_loop();
            return;
        }
    }
    // Chargement découpé (N7.2) : une tranche par image, le navigateur affiche l'écran de
    // chargement entre deux tranches.
    if (session.renderer.loadingPending()) {
        if (!session.renderer.continueLoading()) {
            session.game.shutdown();
            emscripten_cancel_main_loop();
            return;
        }
        if (!session.renderer.loadingPending()) {
            // Instant de fin du chargement, depuis l'ouverture de la page, lu par la recette.
            emscripten_run_script("Module['tinytracksLoadedMs'] = performance.now();");
        }
        return;
    }
    // Les touches suivent les affectations courantes, éventuellement modifiées à l'image passée.
    session.renderer.setKeyBindings(session.game.settings().bindings);
    static_cast<void>(session.game.frame(session.renderer.frameSeconds(),
                                         session.renderer.sampleInput(),
                                         session.renderer.viewport(), {true, true, false}));
}
#endif

} // namespace

/** @brief Orchestration de l'application. */
namespace tinytracks::app {

/**
 * @brief Vérifie la liaison du socle sans créer de contexte graphique.
 * @param none Aucun paramètre.
 * @return Code de sortie du processus.
 */
int runLinkProbe() {
    const auto backend = rendering::graphicsBackend();
    std::cout << core::projectName() << " | " << backend << '\n';
    return backend == "Unsupported graphics profile" ? EXIT_FAILURE : EXIT_SUCCESS;
}

/**
 * @brief Lance la session native ou enregistre la boucle Web.
 * @param scene Plateau jouable normal ou diorama graphique de démonstration.
 * @return Code de démarrage ou de fermeture native.
 */
int runApplication(rendering::SceneKind scene) {
#ifdef __EMSCRIPTEN__
    auto session = std::make_unique<WebSession>(scene);
    session->game.setKeyGlyphProvider(platform::makeKeyGlyphProvider());
    session->game.setDemoLayout(preferredDemoLayout());
    session->game.setDemoLocomotive(preferredLocomotive());
    session->renderer.setScene(scene);
    if (!session->renderer.openWindow() ||
        !session->game.init(preferredLocale(), platform::makeHostServices())) {
        return EXIT_FAILURE;
    }
    emscripten_set_webglcontextlost_callback("#canvas", session.get(), EM_FALSE, webContextEvent);
    emscripten_set_webglcontextrestored_callback("#canvas", session.get(), EM_FALSE,
                                                 webContextEvent);
    emscripten_set_main_loop_arg(frameWeb, session.release(), 0, false);
#else
    rendering::RaylibRenderer renderer;
    renderer.setScene(scene);
    // Fenêtre d'abord, pour lui donner son icône avant le chargement par étapes qu'open() achève.
    if (!renderer.openWindow()) {
        return EXIT_FAILURE;
    }
    static_cast<void>(platform::applyWindowIcon());
    if (!renderer.open()) {
        // Fenêtre fermée pendant le chargement : sortie normale.
        return renderer.loadingCancelled() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    GameSession game(renderer, scene);
    game.setKeyGlyphProvider(platform::makeKeyGlyphProvider());
    game.setDemoLayout(preferredDemoLayout());
    game.setDemoLocomotive(preferredLocomotive());
    if (!game.init(preferredLocale(), platform::makeHostServices())) {
        return EXIT_FAILURE;
    }
    while (!renderer.shouldClose()) {
        const auto lifecycle = renderer.lifecycle();
        // Les touches suivent les affectations courantes, éventuellement modifiées à l'image passée.
        renderer.setKeyBindings(game.settings().bindings);
        if (!game.frame(renderer.frameSeconds(), renderer.sampleInput(), renderer.viewport(),
                        lifecycle)) {
            renderer.idle();
        }
    }
    game.shutdown();
#endif
    return EXIT_SUCCESS;
}

} // namespace tinytracks::app
