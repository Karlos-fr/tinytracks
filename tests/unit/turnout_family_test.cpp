/**
 * @file turnout_family_test.cpp
 * @brief Recette sans GPU de chaque aiguillage du catalogue (N5, N6) et des croisements N6 :
 *        ports et routes, prolongement par les courbes du même rayon (ou les droits), passage d'un
 *        train sur chaque route dans les deux sens, bascule par le levier et refus sous le train,
 *        collision au cœur des croisements.
 */
#include "core/frame_clock.hpp"
#include "persistence/circuit_file.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/route_geometry.hpp"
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
#include <map>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Nombre maximal de pas d'une conduite de test (une minute de jeu). */
constexpr int kMaxSteps = 3600;
/** @brief Nombre de droits posés au-delà de chaque port, celui du circuit de recette N5. */
constexpr std::size_t kArmLength = railway::kTurnoutFamilyArm;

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
 * @brief Recherche une définition du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant demandé.
 * @return Référence à la définition trouvée.
 */
const railway::CatalogPiece &piece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto *found = railway::findCatalogPiece(catalog, id);
    require(found != nullptr, "piece missing: " + std::string(id));
    return *found;
}

/**
 * @brief Donne le rayon du dernier arc de la route qui aboutit à un port, ou du premier arc de la
 *        pièce si cette route est droite : rayon des courbes qui prolongent naturellement ce port.
 * @param turnout Aiguillage du catalogue.
 * @param port Identifiant du port.
 * @return Rayon en unités.
 */
double continuationRadius(const railway::CatalogPiece &turnout, std::string_view port) {
    std::optional<double> any;
    for (const auto &route : turnout.routes) {
        for (auto segment = route.segments.rbegin(); segment != route.segments.rend(); ++segment) {
            if (segment->kind != railway::RouteSegmentKind::Arc) {
                continue;
            }
            if (route.to == port) {
                return segment->radius;
            }
            if (!any) {
                any = segment->radius;
            }
            break;
        }
    }
    require(any.has_value(), turnout.id + ": turnout without arc");
    return *any;
}

/**
 * @brief Retrouve la courbe du catalogue d'un rayon donné.
 * @param catalog Catalogue réel.
 * @param radius Rayon cherché, en unités.
 * @return Définition de la courbe.
 */
const railway::CatalogPiece &curveOfRadius(const railway::RailCatalog &catalog, double radius) {
    for (const auto &candidate : catalog.pieces) {
        if (candidate.family == "curve" && candidate.id.starts_with("rail.") &&
            std::abs(candidate.routes.front().segments.front().radius - radius) < 1e-9) {
            return candidate;
        }
    }
    throw std::runtime_error("no curve of radius " + std::to_string(radius));
}

/**
 * @brief Indique si une pièce ne comporte aucun arc (croisement droit).
 * @param turnout Pièce du catalogue.
 * @return Vrai si toutes ses routes sont faites de lignes droites.
 */
bool straightOnly(const railway::CatalogPiece &turnout) {
    return std::ranges::none_of(turnout.routes, [](const railway::CatalogRoute &route) {
        return std::ranges::any_of(route.segments, [](const railway::RouteSegment &segment) {
            return segment.kind == railway::RouteSegmentKind::Arc;
        });
    });
}

/**
 * @brief Indique si une pièce relève de la recette N6 d'après les préfixes du circuit réseau.
 * @param candidate Pièce du catalogue.
 * @return Vrai si son identifiant commence par l'un des préfixes N6.
 */
bool isNetworkPiece(const railway::CatalogPiece &candidate) {
    return std::ranges::any_of(railway::kNetworkPrefixes, [&](std::string_view prefix) {
        return candidate.id.starts_with(prefix);
    });
}

/**
 * @brief Vérifie que chaque port de sortie se prolonge par la courbe du même rayon (par un droit
 *        pour un croisement sans arc), dans les deux sens, sans chevaucher la pièce : le port est
 *        un raccord valide du kit.
 * @param catalog Catalogue réel.
 * @param turnout Aiguillage ou croisement contrôlé.
 * @return Aucun (void).
 */
void checkContinuation(const railway::RailCatalog &catalog, const railway::CatalogPiece &turnout) {
    railway::PlacedRailList rails;
    const auto pose = requireValue(railway::makeRailPose({10.0, -10.0}, 0, 0), "pose");
    requireValue(rails.add(core::TypeId{turnout.id}, pose), "turnout");
    for (const auto &port : turnout.ports) {
        if (port.id == "entry") {
            continue;
        }
        const auto target = requireValue(railway::positionPort(port.geometry, pose), "port");
        const auto &curve = straightOnly(turnout)
                                ? piece(catalog, "rail.straight")
                                : curveOfRadius(catalog, continuationRadius(turnout, port.id));
        // Courbe accrochée par son entrée (même sens) puis par sa sortie (sens contraire).
        for (std::size_t local = 0; local < 2; ++local) {
            const auto snapped =
                requireValue(railway::snapRailPose(curve.ports[local].geometry, target), "snap");
            const auto placed =
                railway::preparePlacement(catalog, rails, core::TypeId{curve.id}, snapped);
            require(placed.has_value(), turnout.id + ": " + curve.id + " continues port " +
                                            port.id + (local == 0 ? " forward" : " backward"));
        }
    }
}

/** @brief Aiguillage isolé et droits posés au-delà de chacun de ses ports. */
struct Star {
    /** @brief Rails posés. */
    railway::PlacedRailList rails;
    /** @brief Graphe des raccords. */
    railway::RailNetwork network;
    /** @brief Aiguillage central. */
    core::InstanceId turnout;
    /** @brief Droits de chaque port, du plus proche au plus éloigné de l'aiguillage. */
    std::map<std::string, std::array<core::InstanceId, kArmLength>, std::less<>> arms;
};

/**
 * @brief Construit le circuit de recette N5 réduit à un aiguillage : l'aiguillage et
 *        kTurnoutFamilyArm droits au-delà de chaque port, dont le sens Forward suit les routes.
 * @param catalog Catalogue réel.
 * @param turnout Aiguillage contrôlé.
 * @return Circuit en étoile et bras retrouvés dans l'ordre de pose du circuit de recette.
 */
Star makeStar(const railway::RailCatalog &catalog, const railway::CatalogPiece &turnout) {
    Star star;
    auto built = railway::makeTurnoutFamilyDemoCircuit(catalog, turnout.id);
    require(built.has_value(), turnout.id + ": recipe circuit");
    star.rails = std::move(*built);
    const auto rails = star.rails.rails();
    require(rails.size() == 1 + turnout.ports.size() * kArmLength, "one turnout and its arms");
    // Ordre de pose : bras d'entrée du plus éloigné au plus proche, aiguillage, puis les bras des
    // autres ports du plus proche au plus éloigné.
    std::size_t next = 0;
    for (const auto &port : turnout.ports) {
        auto &arm = star.arms[port.id];
        for (std::size_t index = 0; index < kArmLength; ++index) {
            const std::size_t at = port.id == "entry" ? kArmLength - 1 - index : index;
            arm[at] = rails[next + index].id;
        }
        next += kArmLength;
        if (port.id == "entry") {
            require(rails[next].type.value == turnout.id, "turnout after its entry arm");
            star.turnout = rails[next].id;
            ++next;
        }
    }
    star.network = requireValue(railway::buildRailNetwork(catalog, star.rails), "network");
    require(star.network.externalCount() == turnout.ports.size() * kArmLength,
            turnout.id + ": every port joined");
    return star;
}

/**
 * @brief Vérifie un circuit de recette complet (N5 ou N6) : chaque pièce retenue, tous ses ports
 *        raccordés, aucune empreinte qui en chevauche une autre.
 * @param catalog Catalogue réel.
 * @param layout Circuit de recette contrôlé.
 * @return Nombre d'aiguillages et de croisements posés.
 */
std::size_t checkRecipeCircuit(const railway::RailCatalog &catalog, railway::DemoLayout layout) {
    const auto rails = requireValue(
        railway::makeTurnoutFamilyDemoCircuit(catalog, railway::turnoutFamilyPrefixes(layout)),
        "recipe");
    std::size_t found = 0;
    std::size_t ports = 0;
    for (const auto &rail : rails.rails()) {
        const auto &definition = piece(catalog, rail.type.value);
        if (definition.family == "turnout" || definition.family == "crossing") {
            ++found;
            ports += definition.ports.size();
        }
        // Chaque pièce resterait posable à sa place : aucune ne mord sur une autre.
        auto others = rails;
        require(others.remove(rail.id).has_value(), "remove");
        require(railway::preparePlacement(catalog, others, rail.type, rail.pose).has_value(),
                rail.type.value + ": recipe piece overlaps another one");
    }
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    require(found > 0 && network.externalCount() == ports * kArmLength,
            "recipe circuit holds its pieces with all their arms joined");
    return found;
}

/**
 * @brief Fait avancer la simulation pendant une durée.
 * @param simulation Simulation testée.
 * @param catalog Catalogue réel.
 * @param star Circuit parcouru.
 * @param seconds Durée en secondes.
 * @return Aucun (void).
 */
void wait(simulation::Simulation &simulation, const railway::RailCatalog &catalog, const Star &star,
          double seconds) {
    const int steps = static_cast<int>(std::ceil(seconds / core::FrameClock::kStepSeconds));
    for (int index = 0; index < steps; ++index) {
        simulation.step(catalog, star.rails, star.network);
    }
}

/**
 * @brief Commande un état de l'aiguillage par des clics successifs sur son levier ; sans effet
 *        sur un croisement, dont toutes les routes sont ouvertes.
 * @param simulation Simulation testée.
 * @param catalog Catalogue réel.
 * @param star Circuit.
 * @param turnout Définition de l'aiguillage.
 * @param state État voulu, parmi les états du catalogue.
 * @return Aucun (void).
 */
void command(simulation::Simulation &simulation, const railway::RailCatalog &catalog,
             const Star &star, const railway::CatalogPiece &turnout, std::string_view state) {
    if (!railway::isTurnout(turnout)) {
        return; // Croisement : routes toujours ouvertes, pas de levier.
    }
    for (std::size_t click = 0; click <= turnout.states.size(); ++click) {
        if (simulation.turnouts().routeState(star.turnout, turnout) == state) {
            return;
        }
        require(
            simulation.toggleTurnout(star.turnout, catalog, star.rails, star.network).has_value(),
            turnout.id + ": lever click accepted");
        wait(simulation, catalog, star, railway::kTurnoutTransitionSeconds + 0.05);
    }
    throw std::runtime_error(turnout.id + ": state never reached: " + std::string(state));
}

/**
 * @brief Conduit le train jusqu'à son arrêt et relève les routes de l'aiguillage parcourues.
 * @param simulation Simulation testée.
 * @param catalog Catalogue réel.
 * @param star Circuit parcouru.
 * @param refused Mis à vrai si une bascule tentée sous le train est refusée pour occupation.
 * @return Indices des routes de l'aiguillage parcourues par la locomotive.
 */
std::vector<std::size_t> drive(simulation::Simulation &simulation,
                               const railway::RailCatalog &catalog, const Star &star,
                               bool &refused) {
    std::vector<std::size_t> routes;
    for (int index = 0; index < kMaxSteps; ++index) {
        simulation.step(catalog, star.rails, star.network);
        const auto *train = simulation.train();
        require(train != nullptr, "train lost");
        if (train->cursor().rail == star.turnout &&
            std::ranges::find(routes, train->cursor().route) == routes.end()) {
            routes.push_back(train->cursor().route);
            const auto attempt =
                simulation.toggleTurnout(star.turnout, catalog, star.rails, star.network);
            refused = !attempt && attempt.error() == railway::TurnoutSwitchError::Occupied;
        }
        if (train->speed() == 0.0 && train->targetSpeed() == 0.0) {
            return routes;
        }
    }
    throw std::runtime_error("train never stopped");
}

/**
 * @brief Fait passer un train sur chaque route de l'aiguillage, en pointe puis en talon (ou dans
 *        l'autre sens), après avoir commandé l'état de la route au levier ; pour un croisement,
 *        sur chaque route sans levier.
 * @param catalog Catalogue réel.
 * @param turnout Aiguillage ou croisement contrôlé.
 * @return Nombre de passages réussis.
 */
std::size_t checkRoutes(const railway::RailCatalog &catalog, const railway::CatalogPiece &turnout) {
    std::size_t passages = 0;
    for (std::size_t index = 0; index < turnout.routes.size(); ++index) {
        const auto &route = turnout.routes[index];
        for (const bool forward : {true, false}) {
            auto star = makeStar(catalog, turnout);
            simulation::Simulation simulation;
            command(simulation, catalog, star, turnout, route.state);
            const auto &from = star.arms.at(route.from);
            const auto &to = star.arms.at(route.to);
            const auto start = forward ? from.back() : to[1];
            require(simulation.placeTrain(start, catalog, star.rails, star.network),
                    turnout.id + " route " + route.id + ": placement");
            for (int notch = 0; notch < 4; ++notch) {
                if (forward) {
                    simulation.accelerateTrain();
                } else {
                    simulation.decelerateTrain();
                }
            }
            bool refused = false;
            const auto routes = drive(simulation, catalog, star, refused);
            const std::string label =
                turnout.id + " route " + route.id + (forward ? " forward" : " backward");
            require(routes == std::vector<std::size_t>{index}, label + ": follows the route");
            require(simulation.train()->cursor().rail == (forward ? to.back() : from.back()),
                    label + ": reaches the far end of the branch");
            if (railway::isTurnout(turnout)) {
                require(refused, label + ": lever refused under the train");
                require(simulation.turnouts().routeState(star.turnout, turnout) == route.state,
                        label + ": state unchanged by the train");
            }
            ++passages;
        }
    }
    return passages;
}

/**
 * @brief Vérifie que les clics successifs font le tour des états dans l'ordre du catalogue,
 *        avec transition des lames et refus pendant le mouvement.
 * @param catalog Catalogue réel.
 * @param turnout Aiguillage contrôlé.
 * @return Aucun (void).
 */
void checkCycle(const railway::RailCatalog &catalog, const railway::CatalogPiece &turnout) {
    auto star = makeStar(catalog, turnout);
    simulation::Simulation simulation;
    const auto &board = simulation.turnouts();
    const auto states = turnout.states;
    const auto initial = std::ranges::find(states, turnout.initialState);
    require(initial != states.end(), turnout.id + ": initial state listed");
    auto expected = static_cast<std::size_t>(initial - states.begin());
    require(board.routeState(star.turnout, turnout) == states[expected], "starts initial");
    for (std::size_t click = 0; click < states.size(); ++click) {
        expected = (expected + 1) % states.size();
        require(
            simulation.toggleTurnout(star.turnout, catalog, star.rails, star.network).has_value() &&
                board.routeState(star.turnout, turnout) == states[expected] &&
                board.moving(star.turnout),
            turnout.id + ": click moves to the next state");
        const auto during =
            simulation.toggleTurnout(star.turnout, catalog, star.rails, star.network);
        require(!during && during.error() == railway::TurnoutSwitchError::Moving,
                turnout.id + ": click ignored while the blades move");
        wait(simulation, catalog, star, railway::kTurnoutTransitionSeconds + 0.05);
        require(!board.moving(star.turnout), turnout.id + ": blades settle");
    }
    require(board.routeState(star.turnout, turnout) == turnout.initialState,
            turnout.id + ": the lever goes round all its states");
    const auto lever = railway::turnoutLeverPoint(turnout, {});
    require(lever.has_value() && lever->z < 0.0 && lever->z > -1.0 && std::abs(lever->x) > 0.3,
            turnout.id + ": lever beside the blade tips");
}

/**
 * @brief Vérifie que chaque position du levier survit à l'enregistrement puis au chargement, et
 *        qu'une position étrangère à la pièce (diverging_right hors aiguillage triple) est
 *        refusée.
 * @param catalog Catalogue réel.
 * @param turnout Aiguillage contrôlé.
 * @return Aucun (void).
 */
void checkPersistence(const railway::RailCatalog &catalog, const railway::CatalogPiece &turnout) {
    const auto star = makeStar(catalog, turnout);
    for (const auto &state : turnout.states) {
        const auto position = railway::parseTurnoutState(state);
        require(position.has_value(), turnout.id + ": known state");
        railway::TurnoutBoard board;
        board.restore(star.turnout, *position);
        const auto text =
            persistence::serializeCircuit(persistence::captureCircuit(star.rails, board, nullptr));
        const auto file = requireValue(persistence::parseCircuit(text), "parse");
        const auto restored = persistence::restoreCircuit(file, catalog);
        require(restored.has_value(), turnout.id + ": saved circuit restored");
        const auto saved = std::ranges::find_if(restored->turnouts, [&](const auto &entry) {
            const auto *rail = restored->rails.find(entry.first);
            return rail != nullptr && rail->type.value == turnout.id;
        });
        const auto loaded =
            saved == restored->turnouts.end() ? railway::TurnoutPosition::Straight : saved->second;
        require(loaded == *position, turnout.id + ": lever position saved as " + state);
    }
    // Toute position absente de la pièce est refusée au chargement (troisième ou quatrième).
    for (const auto foreign :
         {railway::TurnoutPosition::DivergingRight, railway::TurnoutPosition::DivergingFar}) {
        if (std::ranges::find(turnout.states, railway::turnoutStateName(foreign)) !=
            turnout.states.end()) {
            continue;
        }
        railway::TurnoutBoard board;
        board.restore(star.turnout, foreign);
        const auto text =
            persistence::serializeCircuit(persistence::captureCircuit(star.rails, board, nullptr));
        const auto file = requireValue(persistence::parseCircuit(text), "parse");
        require(!persistence::restoreCircuit(file, catalog).has_value(),
                turnout.id + ": foreign position refused");
    }
}

/**
 * @brief Vérifie la collision au cœur d'un croisement : pour chaque route retenue, une voiture
 *        garée au milieu de cette route est percutée par un train lancé sur la première route ;
 *        les deux déraillent.
 * @param catalog Catalogue réel.
 * @param crossing Croisement (toutes ses routes après la première) ou traversée-jonction (sa
 *        seule route « cross », ouverte en même temps que la voie directe).
 * @return Nombre de collisions constatées.
 */
std::size_t checkCrossingCollisions(const railway::RailCatalog &catalog,
                                    const railway::CatalogPiece &crossing) {
    std::size_t collisions = 0;
    const auto &main = crossing.routes.front();
    for (std::size_t index = 1; index < crossing.routes.size(); ++index) {
        if (railway::isTurnout(crossing) &&
            (crossing.routes[index].id != "cross" || crossing.routes[index].state != main.state)) {
            continue;
        }
        const auto star = makeStar(catalog, crossing);
        simulation::Simulation simulation;
        const auto &route = crossing.routes[index];
        const std::string label = crossing.id + " route " + route.id;
        require(simulation
                    .placeVehicles({{{}, simulation::VehicleKind::Coach}},
                                   {star.turnout, index, railway::TravelDirection::Forward,
                                    railway::routeLength(route) / 2.0},
                                   catalog, star.rails, star.network)
                    .has_value(),
                label + ": coach parked across the crossing");
        require(simulation
                    .placeVehicles(
                        {{{}, simulation::VehicleKind::Diesel}},
                        {star.arms.at(main.from)[1], 0, railway::TravelDirection::Forward, 1.0},
                        catalog, star.rails, star.network)
                    .has_value(),
                label + ": diesel on the main route");
        for (int notch = 0; notch < 4; ++notch) {
            simulation.accelerateTrain();
        }
        static_cast<void>(simulation.takeEvents());
        bool derailed = false;
        for (int step = 0; step < kMaxSteps && !derailed; ++step) {
            simulation.step(catalog, star.rails, star.network);
            derailed = std::ranges::count(simulation.takeEvents(),
                                          simulation::SimulationEvent::Derailed) > 0;
        }
        require(derailed && simulation.trains().empty(), label + ": collision derails both");
        ++collisions;
    }
    return collisions;
}

/**
 * @brief Vérifie qu'un circuit enregistré puis rechargé garde toutes ses pièces, dans l'ordre,
 *        avec leurs types et leurs poses (pièces complexes N6 et sections de dételage).
 * @param catalog Catalogue réel.
 * @param rails Circuit enregistré.
 * @param label Nom du circuit pour le diagnostic.
 * @return Nombre de pièces rechargées.
 */
std::size_t checkSaveReload(const railway::RailCatalog &catalog,
                            const railway::PlacedRailList &rails, const std::string &label) {
    railway::TurnoutBoard board;
    const auto text =
        persistence::serializeCircuit(persistence::captureCircuit(rails, board, nullptr));
    const auto file = requireValue(persistence::parseCircuit(text), "parse");
    const auto restored = persistence::restoreCircuit(file, catalog);
    require(restored.has_value(), label + ": saved circuit restored");
    const auto before = rails.rails();
    const auto after = restored->rails.rails();
    require(before.size() == after.size(), label + ": every piece reloaded");
    for (std::size_t index = 0; index < before.size(); ++index) {
        require(before[index].type.value == after[index].type.value &&
                    before[index].pose.x == after[index].pose.x &&
                    before[index].pose.z == after[index].pose.z &&
                    before[index].pose.heading == after[index].pose.heading,
                label + ": piece reloaded in place: " + before[index].type.value);
    }
    requireValue(railway::buildRailNetwork(catalog, restored->rails), "reloaded network");
    return after.size();
}

/**
 * @brief Vérifie l'entraxe réduit (N6.8) : une voiture garée juste au-delà de chaque sortie
 *        parallèle d'un aiguillage à entraxe réduit ne gêne pas un train qui passe sur la voie
 *        directe (aucun déraillement, le train va jusqu'au bout de son bras).
 * @param catalog Catalogue réel.
 * @return Nombre de croisements de trains vérifiés.
 */
std::size_t checkCloseSpacing(const railway::RailCatalog &catalog) {
    std::size_t passes = 0;
    for (const auto &close : catalog.pieces) {
        if (!close.id.starts_with("rail.close_")) {
            continue;
        }
        for (const auto &port : close.ports) {
            if (port.id == "entry" || port.id == "straight" || port.id == "parallel_entry") {
                continue;
            }
            const auto star = makeStar(catalog, close);
            simulation::Simulation simulation;
            const std::string label = close.id + " beside " + port.id;
            require(simulation
                        .placeVehicles(
                            {{{}, simulation::VehicleKind::Coach}},
                            {star.arms.at(port.id)[0], 0, railway::TravelDirection::Forward, 1.0},
                            catalog, star.rails, star.network)
                        .has_value(),
                    label + ": coach parked on the close track");
            require(simulation
                        .placeVehicles(
                            {{{}, simulation::VehicleKind::Diesel}},
                            {star.arms.at("entry")[1], 0, railway::TravelDirection::Forward, 1.0},
                            catalog, star.rails, star.network)
                        .has_value(),
                    label + ": diesel on the main track");
            for (int notch = 0; notch < 4; ++notch) {
                simulation.accelerateTrain();
            }
            static_cast<void>(simulation.takeEvents());
            bool stopped = false;
            for (int step = 0; step < kMaxSteps && !stopped; ++step) {
                simulation.step(catalog, star.rails, star.network);
                require(std::ranges::count(simulation.takeEvents(),
                                           simulation::SimulationEvent::Derailed) == 0,
                        label + ": no collision between close tracks");
                const auto *train = simulation.train();
                stopped = train != nullptr && train->speed() == 0.0 && step > 0;
            }
            require(stopped && simulation.trains().size() == 2 &&
                        simulation.train()->cursor().rail == star.arms.at("straight").back(),
                    label + ": the train passes the parked coach");
            ++passes;
        }
    }
    return passes;
}

/**
 * @brief Vérifie qu'un faisceau se prolonge sur la grille (N6.3) : à 2 unités d'entraxe, sa
 *        première voie (x = ±2), puis la voie d'un aiguillage de faisceau posé sur la diagonale
 *        (x = ±4) et celle d'une courbe R40 inverse au bout (x = ±6), toutes parallèles à la voie
 *        directe et posables sans chevauchement.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkYardLadder(const railway::RailCatalog &catalog) {
    const auto &curve = piece(catalog, "rail.curve_r40");
    for (const auto &[hand, sign] : {std::pair<std::string, double>{"left", -1.0},
                                     std::pair<std::string, double>{"right", 1.0}}) {
        const auto &yard = piece(catalog, "rail.yard_r40_" + hand);
        const auto &ladder = piece(catalog, "rail.yard_turnout_r40_" + hand);
        const auto label = yard.id + ": ";
        railway::PlacedRailList rails;
        const auto origin = requireValue(railway::makeRailPose({0.0, 0.0}, 0, 0), "pose");
        requireValue(rails.add(core::TypeId{yard.id}, origin), "yard");
        const auto parallel = [&](const railway::RailPort &port, double x) {
            return port.heading == 0 && std::abs(port.point.x - x) < 1e-3;
        };
        const auto first = requireValue(
            railway::positionPort(railway::findCatalogPort(yard, "track_exit")->geometry, origin),
            "track");
        require(parallel(first, 2.0 * sign), label + "first yard track at 2 units");
        const auto diagonal = requireValue(
            railway::positionPort(railway::findCatalogPort(yard, "ladder_exit")->geometry, origin),
            "ladder");
        const auto at = requireValue(railway::snapRailPose(ladder.ports[0].geometry, diagonal),
                                     "snap yard turnout");
        require(railway::preparePlacement(catalog, rails, core::TypeId{ladder.id}, at).has_value(),
                label + "yard turnout continues the ladder");
        requireValue(rails.add(core::TypeId{ladder.id}, at), "yard turnout");
        const auto branch = requireValue(
            railway::positionPort(railway::findCatalogPort(ladder, "diverging")->geometry, at),
            "branch");
        require(parallel(branch, 4.0 * sign), label + "yard turnout track at 4 units");
        const auto end = requireValue(
            railway::positionPort(railway::findCatalogPort(ladder, "straight")->geometry, at),
            "end");
        bool closed = false;
        for (std::size_t local = 0; local < 2; ++local) {
            const auto snapped =
                requireValue(railway::snapRailPose(curve.ports[local].geometry, end), "snap");
            const auto far = requireValue(
                railway::positionPort(curve.ports[1 - local].geometry, snapped), "far");
            if (far.heading == 0) {
                require(
                    parallel(far, 6.0 * sign) &&
                        railway::preparePlacement(catalog, rails, core::TypeId{curve.id}, snapped)
                            .has_value(),
                    label + "closing curve track at 6 units");
                closed = true;
            }
        }
        require(closed, label + "ladder closed by an R40 curve");
    }
}

} // namespace

/**
 * @brief Exécute la recette des aiguillages et croisements du catalogue, en entier ou par
 *        partie : « n5 » (aiguillages N5) ou « n6 » (pièces complexes N6), pour que CTest les
 *        exécute en parallèle sous son délai.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue ferroviaire réel, puis partie facultative (n5 ou n6).
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2 || argc == 3, "usage: catalog path [n5|n6]");
        const std::string_view part = argc == 3 ? argv[2] : "";
        require(part.empty() || part == "n5" || part == "n6", "part must be n5 or n6");
        const bool n5 = part != "n6";
        const bool n6 = part != "n5";
        const auto catalog = loadCatalog(argv[1]);
        std::size_t turnouts = 0;
        std::size_t passages = 0;
        std::size_t crossed = 0;
        std::size_t collisions = 0;
        std::size_t closePasses = 0;
        std::size_t saved = 0;
        for (const auto &turnout : catalog.pieces) {
            if (turnout.family != "turnout" || (isNetworkPiece(turnout) ? !n6 : !n5)) {
                continue;
            }
            require(railway::isTurnout(turnout), turnout.id + ": commandable turnout");
            checkContinuation(catalog, turnout);
            checkCycle(catalog, turnout);
            passages += checkRoutes(catalog, turnout);
            checkPersistence(catalog, turnout);
            // Traversées-jonctions : la voie croisée, ouverte avec la voie directe, la coupe.
            if (isNetworkPiece(turnout)) {
                collisions += checkCrossingCollisions(catalog, turnout);
            }
            ++turnouts;
        }
        std::size_t recipe = 0;
        if (n5) {
            recipe += checkRecipeCircuit(catalog, railway::DemoLayout::TurnoutFamily);
        }
        if (n6) {
            // Croisements N6 (N6.6, N6.7) : prolongement, passages sur chaque route, collisions.
            for (const auto &crossing : catalog.pieces) {
                if (crossing.family != "crossing" || !isNetworkPiece(crossing)) {
                    continue;
                }
                checkContinuation(catalog, crossing);
                passages += checkRoutes(catalog, crossing);
                collisions += checkCrossingCollisions(catalog, crossing);
                ++crossed;
            }
            checkYardLadder(catalog);
            closePasses = checkCloseSpacing(catalog);
            require(closePasses == 6, "close spacing: every parallel exit checked");
            recipe += checkRecipeCircuit(catalog, railway::DemoLayout::Network);
            // Enregistrement et chargement du circuit de recette N6 et de l'ovale à dételeurs.
            saved += checkSaveReload(catalog,
                                     requireValue(railway::makeTurnoutFamilyDemoCircuit(
                                                      catalog, railway::turnoutFamilyPrefixes(
                                                                   railway::DemoLayout::Network)),
                                                  "recipe"),
                                     "n6");
            saved += checkSaveReload(
                catalog, requireValue(railway::makeUncouplerDemoCircuit(catalog), "uncoupler"),
                "n6_uncoupler");
        }
        // Recettes N5 et N6 : chaque aiguillage retenu figure dans la sienne, avec les croisements
        // de la recette N6 (N6.6 et N6.7).
        require(recipe == turnouts + crossed, "recipe circuits hold every turnout");
        std::cout << "Turnout family " << (part.empty() ? "n5+n6" : part) << ": " << turnouts
                  << " turnouts, " << crossed << " crossings, " << passages << " train passages, "
                  << collisions << " crossing collisions, " << closePasses
                  << " passes beside close tracks, " << saved
                  << " pieces saved and reloaded, continuation, lever cycle, saved positions, "
                     "recipe circuit: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
