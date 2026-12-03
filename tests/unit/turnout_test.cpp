/**
 * @file turnout_test.cpp
 * @brief Recette sans GPU des aiguillages (P6.A) : bascule et transition, refus sous le train et
 *        pendant le mouvement, routage en pointe et en talon sans modification de l'aiguillage,
 *        locomotive posée sur la branche non commandée, conservation de l'état
 *        lors des éditions, levier cliquable et ovale de recette.
 */
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "editor_helpers.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_editor.hpp"
#include "railway/turnout_board.hpp"
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/**
 * @brief Construit le rayon vertical qui vise un point du sol, comme un pointeur vu de dessus.
 * @param point Point X/Z visé, en unités du monde.
 * @return Rayon vertical descendant passant par ce point.
 */
core::Ray groundRay(railway::RailPoint point) {
    return core::verticalRay({point.x, 0.0, point.z});
}

/** @brief Nombre maximal de pas d'une conduite de test (une minute de jeu). */
constexpr int kMaxSteps = 3600;

/** @brief Circuit complet utilisé par un test : catalogue, rails et graphe reconstruit. */
struct Track {
    /** @brief Catalogue réel des pièces. */
    railway::RailCatalog catalog;
    /** @brief Rails posés. */
    railway::PlacedRailList rails;
    /** @brief Graphe des raccords. */
    railway::RailNetwork network;
};

/** @brief Aiguillage isolé avec trois droits sur chacune de ses trois branches. */
struct Junction {
    /** @brief Circuit complet. */
    Track track;
    /** @brief Aiguillage central. */
    core::InstanceId turnout;
    /** @brief Droits avant la pointe, du plus éloigné au plus proche de l'aiguillage. */
    std::array<core::InstanceId, 3> feeder{};
    /** @brief Droits après la voie directe, du plus proche au plus éloigné. */
    std::array<core::InstanceId, 3> direct{};
    /** @brief Droits après la voie déviée, du plus proche au plus éloigné. */
    std::array<core::InstanceId, 3> siding{};
};

/**
 * @brief Arrête la recette si une propriété est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const std::string &message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Recherche une définition du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant demandé.
 * @return Référence à la définition trouvée.
 */
const railway::CatalogPiece &piece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto found = std::ranges::find(catalog.pieces, id, &railway::CatalogPiece::id);
    if (found == catalog.pieces.end()) {
        throw std::runtime_error("piece missing");
    }
    return *found;
}

/**
 * @brief Charge le catalogue réel depuis un fichier.
 * @param path Chemin du catalogue JSON.
 * @return Catalogue validé.
 */
railway::RailCatalog loadCatalog(const char *path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    return railway::parseRailCatalog(source);
}

/**
 * @brief Pose un droit dont le port indiqué rejoint un port absolu.
 * @param track Circuit modifié.
 * @param port Indice local du port raccordé (0 entry, 1 exit).
 * @param target Port absolu à rejoindre.
 * @return Identifiant et pose du droit posé.
 */
std::pair<core::InstanceId, railway::RailPose> snapStraight(Track &track, std::size_t port,
                                                            railway::RailPort target) {
    const auto &straight = piece(track.catalog, "rail.straight");
    const auto pose =
        requireValue(railway::snapRailPose(straight.ports[port].geometry, target), "snap");
    const auto id = requireValue(track.rails.add(core::TypeId{straight.id}, pose), "add");
    return {id, pose};
}

/**
 * @brief Construit un aiguillage et trois droits sur chacune de ses branches.
 * @param catalog Catalogue réel.
 * @param type Aiguillage gauche ou droit.
 * @param origin Pivot de l'aiguillage (port d'entrée), cap 0.
 * @return Circuit et identifiants des pièces.
 */
Junction makeJunction(const railway::RailCatalog &catalog, std::string_view type,
                      railway::RailPoint origin) {
    Junction junction{{catalog, {}, {}}, {}, {}, {}, {}};
    auto &track = junction.track;
    const auto &turnout = piece(catalog, type);
    const auto &straight = piece(catalog, "rail.straight");
    const auto pose = requireValue(railway::makeRailPose(origin, 0, 0), "turnout pose");
    junction.turnout = requireValue(track.rails.add(core::TypeId{turnout.id}, pose), "turnout");
    const auto port = [&](const railway::CatalogPiece &definition, std::size_t index,
                          railway::RailPose at) {
        return requireValue(railway::positionPort(definition.ports[index].geometry, at), "port");
    };
    // Amont : chaque droit rejoint par sa sortie l'entrée de la pièce suivante.
    auto open = port(turnout, 0, pose);
    for (int index = 2; index >= 0; --index) {
        const auto [id, at] = snapStraight(track, 1, open);
        junction.feeder[static_cast<std::size_t>(index)] = id;
        open = port(straight, 0, at);
    }
    for (const auto &[output, ids] :
         {std::pair{1U, &junction.direct}, std::pair{2U, &junction.siding}}) {
        open = port(turnout, output, pose);
        for (auto &id : *ids) {
            const auto [placed, at] = snapStraight(track, 0, open);
            id = placed;
            open = port(straight, 1, at);
        }
    }
    track.network = requireValue(railway::buildRailNetwork(catalog, track.rails), "network");
    require(track.network.externalCount() == 9, "junction must have nine joins");
    return junction;
}

/**
 * @brief Exécute un pas fixe de simulation.
 * @param simulation Simulation testée.
 * @param track Circuit parcouru.
 * @return Aucun (void).
 */
void step(simulation::Simulation &simulation, const Track &track) {
    simulation.step(track.catalog, track.rails, track.network);
}

/**
 * @brief Fait avancer la simulation sans train pendant une durée.
 * @param simulation Simulation testée.
 * @param track Circuit.
 * @param seconds Durée en secondes.
 * @return Aucun (void).
 */
void wait(simulation::Simulation &simulation, const Track &track, double seconds) {
    const int steps = static_cast<int>(std::ceil(seconds / core::FrameClock::kStepSeconds));
    for (int index = 0; index < steps; ++index) {
        step(simulation, track);
    }
}

/**
 * @brief Pose la locomotive et lui donne une consigne de vitesse.
 * @param simulation Simulation testée.
 * @param track Circuit.
 * @param rail Rail qui porte l'arrière de la locomotive, sens Forward de sa route 0.
 * @param notches Crans de consigne : positifs en avant, négatifs en arrière.
 * @return Aucun (void).
 */
void launch(simulation::Simulation &simulation, const Track &track, core::InstanceId rail,
            int notches) {
    require(simulation.placeTrain(rail, track.catalog, track.rails, track.network), "placement");
    for (int index = 0; index < std::abs(notches); ++index) {
        if (notches > 0) {
            simulation.accelerateTrain();
        } else {
            simulation.decelerateTrain();
        }
    }
}

/** @brief Bilan d'une conduite jusqu'à l'arrêt. */
struct Run {
    /** @brief Routes de l'aiguillage parcourues par le centre de la locomotive (indices). */
    std::vector<std::size_t> routes;
    /** @brief Routes de l'aiguillage couvertes à un moment par une partie du train. */
    std::vector<std::size_t> heldRoutes;
    /** @brief Vrai si la position et la pose des lames n'ont jamais changé pendant la conduite. */
    bool stateStable{true};
    /** @brief Vrai si une bascule demandée sous le train a été refusée pour occupation. */
    bool refusedUnderTrain{};
};

/**
 * @brief Conduit le train jusqu'à son arrêt en bout de voie, en observant l'aiguillage.
 * @param simulation Simulation testée.
 * @param junction Aiguillage et ses branches.
 * @return Routes parcourues et couvertes, stabilité de l'aiguillage et refus sous le train.
 */
Run drive(simulation::Simulation &simulation, const Junction &junction) {
    Run run;
    const auto &track = junction.track;
    const auto &board = simulation.turnouts();
    const auto position = board.position(junction.turnout);
    const double blend = board.blend(junction.turnout);
    for (int index = 0; index < kMaxSteps; ++index) {
        step(simulation, track);
        const auto &train = simulation.train();
        require(train.has_value(), "train lost");
        for (const auto &held : train->heldRoutes()) {
            if (held.rail == junction.turnout &&
                std::ranges::find(run.heldRoutes, held.route) == run.heldRoutes.end()) {
                run.heldRoutes.push_back(held.route);
            }
        }
        run.stateStable = run.stateStable && board.position(junction.turnout) == position &&
                          board.blend(junction.turnout) == blend;
        if (train->cursor().rail == junction.turnout &&
            std::ranges::find(run.routes, train->cursor().route) == run.routes.end()) {
            run.routes.push_back(train->cursor().route);
            const auto refused = simulation.toggleTurnout(junction.turnout, track.catalog,
                                                          track.rails, track.network);
            run.refusedUnderTrain =
                !refused && refused.error() == railway::TurnoutSwitchError::Occupied;
        }
        if (train->speed() == 0.0 && train->targetSpeed() == 0.0) {
            return run;
        }
    }
    throw std::runtime_error("train never stopped");
}

/**
 * @brief Vérifie la courbe de course : extrémités, accélération puis rebond sous la butée.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkTravelCurve() {
    using railway::turnoutTravel;
    require(turnoutTravel(0.0) == 0.0 && turnoutTravel(1.0) == 1.0, "travel ends");
    require(turnoutTravel(-1.0) == 0.0 && turnoutTravel(2.0) == 1.0, "travel clamps");
    double previous = 0.0;
    double lowest = 1.0;
    for (int index = 1; index < 1000; ++index) {
        const double progress = index / 1000.0;
        const double travel = turnoutTravel(progress);
        require(travel >= 0.0 && travel <= 1.0, "travel never passes the stop");
        if (progress < railway::kTurnoutSnapFraction) {
            require(travel >= previous, "travel accelerates monotonically to the stop");
        } else {
            lowest = std::min(lowest, travel);
        }
        previous = travel;
    }
    require(lowest < 1.0 && lowest >= 1.0 - railway::kTurnoutReboundAmount - 1e-9,
            "small rebound after the stop");
}

/**
 * @brief Vérifie bascule, transition, refus pendant le mouvement et erreurs typées.
 * @param catalog Catalogue réel.
 * @param type Aiguillage gauche ou droit.
 * @return Aucun (void).
 */
void checkToggle(const railway::RailCatalog &catalog, std::string_view type) {
    auto junction = makeJunction(catalog, type, {0.0, 0.0});
    const auto &track = junction.track;
    simulation::Simulation simulation;
    const auto &board = simulation.turnouts();
    const auto turnout = junction.turnout;
    require(board.position(turnout) == railway::TurnoutPosition::Straight &&
                board.blend(turnout) == 0.0 && !board.moving(turnout),
            "turnout starts on its initial state");
    const auto first = simulation.toggleTurnout(turnout, track.catalog, track.rails, track.network);
    require(first && *first == railway::TurnoutPosition::Diverging &&
                board.position(turnout) == railway::TurnoutPosition::Diverging &&
                board.moving(turnout),
            "first toggle commands the diverging route");
    const auto during =
        simulation.toggleTurnout(turnout, track.catalog, track.rails, track.network);
    require(!during && during.error() == railway::TurnoutSwitchError::Moving &&
                board.position(turnout) == railway::TurnoutPosition::Diverging,
            "input refused while the blades move");
    step(simulation, track);
    const double early = board.blend(turnout);
    require(early > 0.0 && early < 0.5, "blades start moving");
    wait(simulation, track, railway::kTurnoutTransitionSeconds + 0.05);
    require(!board.moving(turnout) && board.blend(turnout) == 1.0, "transition ends on the stop");
    const auto back = simulation.toggleTurnout(turnout, track.catalog, track.rails, track.network);
    require(back && *back == railway::TurnoutPosition::Straight, "second toggle returns");
    wait(simulation, track, railway::kTurnoutTransitionSeconds + 0.05);
    require(board.blend(turnout) == 0.0 && board.states().empty(),
            "settled initial state is forgotten");
    const auto fixed =
        simulation.toggleTurnout(junction.feeder[0], track.catalog, track.rails, track.network);
    require(!fixed && fixed.error() == railway::TurnoutSwitchError::NotTurnout,
            "a straight is not a turnout");
    const auto unknown =
        simulation.toggleTurnout(core::InstanceId{999}, track.catalog, track.rails, track.network);
    require(!unknown && unknown.error() == railway::TurnoutSwitchError::UnknownRail,
            "unknown rail refused");
}

/**
 * @brief Vérifie la prise en pointe sur les deux branches, dans le sens de l'état commandé.
 * @param catalog Catalogue réel.
 * @param type Aiguillage gauche ou droit.
 * @return Aucun (void).
 */
void checkFacing(const railway::RailCatalog &catalog, std::string_view type) {
    for (const bool diverging : {false, true}) {
        auto junction = makeJunction(catalog, type, {4.0, -6.0});
        const auto &track = junction.track;
        simulation::Simulation simulation;
        if (diverging) {
            require(simulation
                        .toggleTurnout(junction.turnout, track.catalog, track.rails, track.network)
                        .has_value(),
                    "toggle before the train");
            wait(simulation, track, railway::kTurnoutTransitionSeconds + 0.05);
        }
        launch(simulation, track, junction.feeder[0], 4);
        const auto run = drive(simulation, junction);
        const std::size_t expectedRoute = diverging ? 1 : 0;
        const auto expectedEnd = diverging ? junction.siding[2] : junction.direct[2];
        const std::string label = std::string(type) + (diverging ? " diverging" : " straight");
        require(run.routes == std::vector<std::size_t>{expectedRoute},
                label + ": facing train follows the commanded route");
        require(simulation.train()->cursor().rail == expectedEnd,
                label + ": train ends on the commanded branch");
        require(run.refusedUnderTrain, label + ": toggle refused under the train");
        require(simulation.turnouts().position(junction.turnout) ==
                    (diverging ? railway::TurnoutPosition::Diverging
                               : railway::TurnoutPosition::Straight),
                label + ": facing passage never trails the turnout");
    }
}

/**
 * @brief Vérifie la prise en talon depuis chaque branche, alignée ou non : le train passe par la
 *        branche d'où il vient, sans jamais modifier l'aiguillage ni s'arrêter.
 * @param catalog Catalogue réel.
 * @param type Aiguillage gauche ou droit.
 * @return Aucun (void).
 */
void checkTrailing(const railway::RailCatalog &catalog, std::string_view type) {
    /** @brief Cas de prise en talon. */
    struct Case {
        /** @brief Vrai si le train vient de la voie déviée. */
        bool fromSiding;
        /** @brief Position commandée avant l'arrivée du train. */
        railway::TurnoutPosition before;
    };
    using railway::TurnoutPosition;
    for (const auto &trial :
         {Case{false, TurnoutPosition::Straight}, Case{false, TurnoutPosition::Diverging},
          Case{true, TurnoutPosition::Straight}, Case{true, TurnoutPosition::Diverging}}) {
        auto junction = makeJunction(catalog, type, {-6.0, 8.0});
        const auto &track = junction.track;
        simulation::Simulation simulation;
        if (trial.before == TurnoutPosition::Diverging) {
            require(simulation
                        .toggleTurnout(junction.turnout, track.catalog, track.rails, track.network)
                        .has_value(),
                    "set before the train");
            wait(simulation, track, railway::kTurnoutTransitionSeconds + 0.05);
        }
        // Le train part de la deuxième pièce de la branche et recule vers l'aiguillage.
        const auto start = trial.fromSiding ? junction.siding[1] : junction.direct[1];
        launch(simulation, track, start, -4);
        const auto run = drive(simulation, junction);
        const std::size_t branch = trial.fromSiding ? 1U : 0U;
        const auto aligned =
            trial.fromSiding ? TurnoutPosition::Diverging : TurnoutPosition::Straight;
        const std::string label = std::string(type) +
                                  (trial.fromSiding ? " from siding" : " from direct") +
                                  (trial.before == aligned ? " aligned" : " not aligned");
        require(run.routes == std::vector<std::size_t>{branch},
                label + ": trailing train follows the branch it comes from");
        require(run.heldRoutes == std::vector<std::size_t>{branch},
                label + ": every part of the train stays on that branch");
        require(run.stateStable && simulation.turnouts().position(junction.turnout) == trial.before,
                label + ": turnout neither switched nor animated");
        require(simulation.train()->cursor().rail == junction.feeder[0],
                label + ": train leaves through the entry to the free end without stopping");
    }
}

/**
 * @brief Vérifie une locomotive posée sur la branche non commandée : l'aiguillage ne change pas
 *        et le train quitte la pièce par sa propre branche, dans les deux sens.
 * @param catalog Catalogue réel.
 * @param type Aiguillage gauche ou droit.
 * @return Aucun (void).
 */
void checkPlacedOnTurnout(const railway::RailCatalog &catalog, std::string_view type) {
    for (const int notches : {4, -4}) {
        auto junction = makeJunction(catalog, type, {2.0, -3.0});
        const auto &track = junction.track;
        simulation::Simulation simulation;
        require(
            simulation.toggleTurnout(junction.turnout, track.catalog, track.rails, track.network)
                .has_value(),
            "diverging before placement");
        wait(simulation, track, railway::kTurnoutTransitionSeconds + 0.05);
        // La pose prend la route 0 (voie directe) alors que l'aiguillage est dévié.
        launch(simulation, track, junction.turnout, notches);
        const auto held = simulation.train()->heldRoutes();
        const auto onTurnout =
            std::ranges::find(held, junction.turnout, &simulation::OccupiedRoute::rail);
        require(onTurnout != held.end() && onTurnout->route == 0,
                std::string(type) + ": placed train holds the direct branch");
        const auto run = drive(simulation, junction);
        const std::string label = std::string(type) + (notches > 0 ? " forward" : " backward");
        require(run.heldRoutes == std::vector<std::size_t>{0},
                label + ": placed train keeps its branch until it leaves the piece");
        require(run.stateStable && simulation.turnouts().position(junction.turnout) ==
                                       railway::TurnoutPosition::Diverging,
                label + ": placement never changes the turnout");
        require(simulation.train()->cursor().rail ==
                    (notches > 0 ? junction.direct[2] : junction.feeder[0]),
                label + ": train leaves through its own branch");
    }
}

/**
 * @brief Vérifie le refus sous le train : tampon avant, bogie avant, tampon arrière, marge et
 *        portée de la transition, en avant comme en arrière.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkOccupancy(const railway::RailCatalog &catalog) {
    auto junction = makeJunction(catalog, "rail.turnout_r40_right", {0.0, 0.0});
    const auto &track = junction.track;
    const auto toggle = [&](simulation::Simulation &simulation) {
        return simulation.toggleTurnout(junction.turnout, track.catalog, track.rails,
                                        track.network);
    };
    // Arrière de la locomotive au début de feeder[0] : avant à 3,5 de l'arrière, l'entrée de
    // l'aiguillage est à 6 ; train arrêté, la marge de 0,5 laisse l'aiguillage libre.
    {
        simulation::Simulation simulation;
        launch(simulation, track, junction.feeder[0], 0);
        require(toggle(simulation).has_value(), "train far enough: toggle accepted");
    }
    // Train posé sur feeder[2] : le tampon avant et le bogie avant sont sur l'aiguillage.
    {
        simulation::Simulation simulation;
        launch(simulation, track, junction.feeder[2], 0);
        const auto refused = toggle(simulation);
        require(!refused && refused.error() == railway::TurnoutSwitchError::Occupied,
                "front bogie on the turnout: refused");
    }
    // Train qui avance lentement depuis feeder[1] (avant à 5,5) : arrêté dans la marge de 0,5.
    {
        simulation::Simulation simulation;
        launch(simulation, track, junction.feeder[1], 1);
        bool inside = false;
        for (int index = 0; index < kMaxSteps && !inside; ++index) {
            step(simulation, track);
            const double gap = 6.0 - (5.5 + simulation.train()->odometer());
            inside = gap < 0.4 && gap > 0.2;
        }
        simulation.stopTrain();
        for (int index = 0; index < 60; ++index) {
            step(simulation, track);
        }
        const double gap = 6.0 - (5.5 + simulation.train()->odometer());
        require(inside && gap > 0.0 && gap < simulation::kTurnoutClearance &&
                    simulation.train()->speed() == 0.0,
                "train stopped within the clearance");
        const auto refused = toggle(simulation);
        require(!refused && refused.error() == railway::TurnoutSwitchError::Occupied,
                "front buffer within the clearance: refused");
    }
    // Train lancé vers l'aiguillage : la portée pendant la transition s'ajoute devant lui.
    {
        simulation::Simulation simulation;
        launch(simulation, track, junction.feeder[0], 8);
        bool refusedAhead = false;
        for (int index = 0; index < kMaxSteps && !refusedAhead; ++index) {
            step(simulation, track);
            const auto &train = *simulation.train();
            const double front = train.odometer() + 3.5;
            const double gap = 6.0 - front;
            const double reach =
                simulation::kTurnoutClearance + train.speed() * railway::kTurnoutTransitionSeconds;
            // Juste au-delà de la marge fixe mais dans la portée : seule la vitesse protège.
            if (gap > simulation::kTurnoutClearance + 0.05 && gap < reach - 0.05) {
                const auto refused = toggle(simulation);
                require(!refused && refused.error() == railway::TurnoutSwitchError::Occupied,
                        "moving train reaches the turnout before the blades settle: refused");
                refusedAhead = true;
            }
        }
        require(refusedAhead, "speed reach observed");
    }
    // Train qui a franchi l'aiguillage : seul son tampon arrière, puis son bogie arrière, y sont.
    {
        simulation::Simulation simulation;
        launch(simulation, track, junction.feeder[2], 1);
        bool rearBuffer = false;
        bool cleared = false;
        for (int index = 0; index < kMaxSteps && !cleared; ++index) {
            step(simulation, track);
            const auto &train = *simulation.train();
            // Centre initial à 4 + 1,75 ; la sortie de la voie directe est à 6 + 4 = 10.
            const double center = 5.75 + train.odometer();
            if (!rearBuffer && center > 10.0 + simulation::kTrainBogieOffset + 0.02 &&
                center < 10.0 + simulation::kTrainHalfLength - 0.02) {
                const auto refused = toggle(simulation);
                require(!refused && refused.error() == railway::TurnoutSwitchError::Occupied,
                        "rear buffer still on the turnout: refused");
                rearBuffer = true;
            }
            if (center >
                10.0 + simulation::kTrainHalfLength + simulation::kTurnoutClearance + 0.05) {
                require(toggle(simulation).has_value(), "train cleared: toggle accepted");
                cleared = true;
            }
        }
        require(rearBuffer && cleared, "rear passage observed");
    }
    // Marche arrière vers l'aiguillage depuis la voie directe : la portée est derrière.
    {
        simulation::Simulation simulation;
        launch(simulation, track, junction.direct[1], -8);
        bool refusedBehind = false;
        for (int index = 0; index < kMaxSteps && !refusedBehind; ++index) {
            step(simulation, track);
            const auto &train = *simulation.train();
            // Arrière initial à 10 + 2 = 12 de l'entrée ; la sortie directe est à 10.
            const double rear = 12.0 - train.odometer();
            const double gap = rear - 10.0;
            const double reach =
                simulation::kTurnoutClearance - train.speed() * railway::kTurnoutTransitionSeconds;
            if (gap > simulation::kTurnoutClearance + 0.05 && gap < reach - 0.05) {
                const auto refused = toggle(simulation);
                require(!refused && refused.error() == railway::TurnoutSwitchError::Occupied,
                        "reversing train reaches the turnout: refused");
                refusedBehind = true;
            }
        }
        require(refusedBehind, "reverse reach observed");
    }
}

/**
 * @brief Vérifie l'état lors des éditions : un déplacement le conserve, un collage repart de
 *        l'état initial, une suppression l'oublie.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkEditing(const railway::RailCatalog &catalog) {
    auto junction = makeJunction(catalog, "rail.turnout_r40_left", {0.0, 0.0});
    editor::EditorController editor;
    require(editor.load(catalog, junction.track.rails), "editor load");
    railway::TurnoutBoard board;
    const auto turnout = junction.turnout;
    require(board.toggle(turnout, editor.catalog(), editor.railList(), {}).has_value(), "toggle");
    board.advance(1.0);
    // Déplacement : on saisit l'aiguillage au centre de son empreinte et on le pose ailleurs.
    const auto &definition = piece(catalog, "rail.turnout_r40_left");
    const auto center = railway::footprintCenter(definition, editor.railList().find(turnout)->pose);
    editor.selectRails(std::array{turnout}, false);
    require(tinytracks::testing::liftAt(editor, center, {}).has_value(), "lift the turnout");
    tinytracks::testing::dragTo(editor, {center.x + 12.0, center.z + 12.0});
    require(editor.commitMove({}) == editor::MoveOutcome::Placed, "turnout moved");
    const auto *moved = editor.railList().find(turnout);
    require(moved != nullptr && moved->pose.x != junction.track.rails.find(turnout)->pose.x,
            "same instance at a new pose");
    board.retain(editor.railList());
    require(board.position(turnout) == railway::TurnoutPosition::Diverging &&
                board.blend(turnout) == 1.0,
            "moved turnout keeps its position");
    // Copier-coller : la copie est une nouvelle instance, en voie directe.
    require(editor.copySelection(), "copy");
    const auto movedCenter = railway::footprintCenter(definition, moved->pose);
    require(editor.beginPaste({movedCenter.x - 20.0, movedCenter.z}), "paste");
    tinytracks::testing::dragTo(editor, {movedCenter.x - 20.0, movedCenter.z});
    require(editor.commitPaste(), "paste committed");
    const auto copy = editor.selection().front();
    require(copy != turnout && editor.railList().find(copy) != nullptr, "copy placed");
    board.retain(editor.railList());
    require(board.position(copy) == railway::TurnoutPosition::Straight &&
                board.blend(copy) == 0.0 &&
                board.position(turnout) == railway::TurnoutPosition::Diverging,
            "pasted turnout starts on the catalog initial state");
    // Suppression : l'état de l'instance disparue est oublié.
    editor.cancelPaste();
    editor.selectRails(std::array{turnout}, false);
    require(editor.removeSelected(), "remove");
    board.retain(editor.railList());
    require(board.states().empty(), "removed turnout forgotten");
}

/**
 * @brief Vérifie la zone de clic du levier contre la sélection de la pièce, aiguillages gauche
 *        et droit, à toutes les orientations cardinales.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkLever(const railway::RailCatalog &catalog) {
    for (const auto *type : {"rail.turnout_r40_left", "rail.turnout_r40_right"}) {
        const auto &definition = piece(catalog, type);
        const bool right = std::string_view(type).ends_with("right");
        // Le boîtier est du côté opposé à la déviation, un peu après la pointe des lames.
        require((right ? definition.lever.x < 0.0 : definition.lever.x > 0.0) &&
                    definition.lever.z < 0.0 && definition.lever.z > -1.0,
                std::string(type) + ": lever beside the blade tips, opposite the branch");
        for (const unsigned heading : {0U, 8U, 16U, 24U}) {
            railway::PlacedRailList rails;
            const auto pose = requireValue(railway::makeRailPose({3.0, -2.0}, 0, heading), "pose");
            const auto id = requireValue(rails.add(core::TypeId{definition.id}, pose), "add");
            const auto lever = requireValue(railway::turnoutLeverPoint(definition, pose), "lever");
            require(railway::turnoutLeverAlong(catalog, rails, groundRay(lever)) == id,
                    "click on the lever");
            require(railway::turnoutLeverAlong(catalog, rails,
                                               groundRay({lever.x + 0.3, lever.z - 0.2})) == id,
                    "generous lever zone");
            const auto center = railway::footprintCenter(definition, pose);
            require(!railway::turnoutLeverAlong(catalog, rails, groundRay(center)) &&
                        railway::findRailAt(catalog, rails, center) == id,
                    "click on the piece selects it instead");
            require(railway::turnoutLeverAlong(catalog, rails, groundRay(center), 5.0) == id,
                    "a wider zone (zoomed-out camera) reaches the lever");
        }
    }
    // Deux aiguillages proches : le levier le plus proche gagne ; une pièce fixe n'a pas de levier.
    railway::PlacedRailList rails;
    const auto &right = piece(catalog, "rail.turnout_r40_right");
    const auto firstPose = requireValue(railway::makeRailPose({0.0, 0.0}, 0, 0), "first");
    const auto secondPose = requireValue(railway::makeRailPose({-1.2, 0.0}, 0, 0), "second");
    const auto first = requireValue(rails.add(core::TypeId{right.id}, firstPose), "first add");
    const auto second = requireValue(rails.add(core::TypeId{right.id}, secondPose), "second add");
    const auto firstLever = requireValue(railway::turnoutLeverPoint(right, firstPose), "lever 1");
    const auto secondLever = requireValue(railway::turnoutLeverPoint(right, secondPose), "lever 2");
    require(railway::turnoutLeverAlong(catalog, rails, groundRay(firstLever), 2.0) == first &&
                railway::turnoutLeverAlong(catalog, rails, groundRay(secondLever), 2.0) == second,
            "nearest lever wins");
    require(!railway::turnoutLeverPoint(piece(catalog, "rail.straight"), firstPose),
            "fixed rail has no lever");
}

/**
 * @brief Vérifie l'ovale de recette : raccords, et circulation sur les deux voies en impasse.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDemoOval(const railway::RailCatalog &catalog) {
    Track track{catalog,
                requireValue(railway::makeTurnoutDemoCircuit(catalog), "turnout demo circuit"),
                {}};
    track.network = requireValue(railway::buildRailNetwork(catalog, track.rails), "demo graph");
    std::vector<core::InstanceId> turnouts;
    for (const auto &rail : track.rails.rails()) {
        if (rail.type.value.starts_with("rail.turnout")) {
            turnouts.push_back(rail.id);
        }
    }
    require(turnouts.size() == 2, "one left and one right turnout");
    // 30 pièces de l'ovale fermé (30 raccords) et 2 x 4 pièces d'impasse (8 raccords).
    require(track.rails.size() == 38 && track.network.externalCount() == 38,
            "closed oval with two dead-end sidings");
    simulation::Simulation simulation;
    // Aiguillage nord (gauche, pris en pointe) dévié : le train finit dans l'impasse nord.
    require(simulation.toggleTurnout(turnouts[0], catalog, track.rails, track.network).has_value(),
            "north turnout set");
    wait(simulation, track, railway::kTurnoutTransitionSeconds + 0.05);
    launch(simulation, track, track.rails.rails().front().id, 6);
    bool stopped = false;
    for (int index = 0; index < kMaxSteps && !stopped; ++index) {
        step(simulation, track);
        stopped = simulation.train()->speed() == 0.0 && simulation.train()->targetSpeed() == 0.0;
    }
    const auto spur = simulation.train()->cursor().rail;
    // Les quatre pièces de l'impasse nord suivent les 30 pièces de l'ovale.
    require(stopped && spur == track.rails.rails()[33].id,
            "train buffers at the end of the north siding");
}

} // namespace

/**
 * @brief Exécute la recette des aiguillages.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue ferroviaire réel en premier argument.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto catalog = loadCatalog(argv[1]);
        checkTravelCurve();
        for (const auto *type : {"rail.turnout_r40_left", "rail.turnout_r40_right"}) {
            checkToggle(catalog, type);
            checkFacing(catalog, type);
            checkTrailing(catalog, type);
            checkPlacedOnTurnout(catalog, type);
        }
        checkOccupancy(catalog);
        checkEditing(catalog);
        checkLever(catalog);
        checkDemoOval(catalog);
        std::cout << "Turnouts: toggle, transition, occupancy, facing and trailing routes, "
                     "placement on a turnout, editing, lever and demo oval: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
