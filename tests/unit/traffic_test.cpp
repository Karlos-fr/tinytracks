/**
 * @file traffic_test.cpp
 * @brief Recette sans GPU des voitures (P8.A3) : graphe des trajets et demi-tours, trafic
 *        automatique, circulation longue sans collision ni blocage, feu rouge, stop, passage à
 *        niveau fermé, ajout et retrait à la main, reconstruction du graphe.
 */
#include "railway/demo_circuit.hpp"
#include "require_value.hpp"
#include "simulation/traffic.hpp"
#include "world/traffic_light.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

/** @brief Extraction vérifiée des résultats attendus. */
using tinytracks::testing::requireValue;

/** @brief Pas de simulation de la recette, en secondes. */
constexpr double kStep{1.0 / 30.0};

/**
 * @brief Arrête la recette si une propriété est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Construit une pose à partir de coordonnées en unités.
 * @param x Abscisse du pivot.
 * @param z Ordonnée au sol du pivot.
 * @param heading Cap en pas de 11,25 degrés.
 * @return Pose quantifiée au sol.
 */
tinytracks::railway::RailPose pose(double x, double z, unsigned heading) {
    return {static_cast<std::int64_t>(std::llround(x * tinytracks::railway::kPoseScale)),
            static_cast<std::int64_t>(std::llround(z * tinytracks::railway::kPoseScale)), 0,
            heading};
}

/**
 * @brief Compte les trajets de demi-tour du graphe.
 * @param traffic Circulation synchronisée.
 * @return Nombre de demi-tours.
 */
std::size_t uTurnCount(const tinytracks::simulation::Traffic &traffic) {
    return static_cast<std::size_t>(
        std::ranges::count(traffic.lanes(), tinytracks::simulation::kUTurnLane,
                           &tinytracks::simulation::TrafficLane::source));
}

/**
 * @brief Indique si une voiture a l'avant au-delà de la ligne d'arrêt de son trajet.
 * @param traffic Circulation.
 * @param car Voiture.
 * @return Vrai si elle est engagée dans le croisement de son trajet.
 */
bool engaged(const tinytracks::simulation::Traffic &traffic,
             const tinytracks::simulation::TrafficCar &car) {
    const auto &lane = traffic.lanes()[car.lane];
    return lane.gate >= 0.0 &&
           car.distance + tinytracks::simulation::kCarModels[car.model].length / 2.0 >= lane.gate;
}

/**
 * @brief Vérifie le graphe du circuit de recette, le trafic automatique et une longue
 *        circulation : aucune collision, aucune voiture bloquée.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDemo(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeRoadsDemoCircuit(catalog), "roads circuit");
    simulation::Traffic traffic;
    require(traffic.sync(catalog, rails.rails()) && !traffic.sync(catalog, rails.rails()),
            "graph built once");
    require(
        std::ranges::all_of(traffic.lanes(),
                            [](const simulation::TrafficLane &lane) { return !lane.next.empty(); }),
        "every lane continues");
    // Impasses : bras est du rond-point, impasse ouest, impasse nord du carrefour, branche du T,
    // route au sud du second passage à niveau.
    require(uTurnCount(traffic) == 5, "a U-turn at each dead end");
    const auto added = traffic.populate();
    require(added >= 6 && added == traffic.cars().size() && traffic.populate() == 0,
            "automatic traffic fills the roads once");
    std::vector<double> travelled(traffic.cars().size(), 0.0);
    double closest = 1e9;
    double seconds = 0.0;
    std::vector<railway::RailPoint> before(traffic.cars().size());
    // Les deux passages à niveau se ferment 10 s par minute, comme au passage du train.
    std::vector<core::InstanceId> crossings;
    for (const auto &rail : rails.rails()) {
        if (rail.type.value == "rail.level_crossing") {
            crossings.push_back(rail.id);
        }
    }
    require(crossings.size() == 2, "two level crossings in the circuit");
    for (int step = 0; step < 30 * 180; ++step) {
        for (std::size_t index = 0; index < traffic.cars().size(); ++index) {
            before[index] =
                traffic.pointAt(traffic.cars()[index].lane, traffic.cars()[index].distance);
        }
        seconds += kStep;
        const bool closed = std::fmod(seconds, 60.0) >= 20.0 && std::fmod(seconds, 60.0) < 30.0;
        traffic.step(kStep, seconds,
                     closed ? std::span<const core::InstanceId>(crossings)
                            : std::span<const core::InstanceId>());
        for (std::size_t index = 0; index < traffic.cars().size(); ++index) {
            const auto now =
                traffic.pointAt(traffic.cars()[index].lane, traffic.cars()[index].distance);
            travelled[index] += std::hypot(now.x - before[index].x, now.z - before[index].z);
        }
        const auto views = traffic.views();
        for (std::size_t first = 0; first < views.size(); ++first) {
            for (std::size_t second = first + 1; second < views.size(); ++second) {
                closest = std::min(closest, std::hypot(views[first].x - views[second].x,
                                                       views[first].z - views[second].z));
            }
        }
    }
    require(closest > 0.6, "no two cars run into each other");
    require(std::ranges::all_of(travelled, [](double distance) { return distance > 30.0; }),
            "no car stays stuck for three minutes");
}

/**
 * @brief Fait rouler une voiture seule jusqu'à une condition ou une durée maximale.
 * @param traffic Circulation contenant la voiture.
 * @param seconds Durée maximale, en secondes.
 * @param lightSeconds Temps du cycle des feux, fixé pendant l'essai.
 * @param closed Passages à niveau fermés.
 * @return Aucun (void).
 */
void runFor(tinytracks::simulation::Traffic &traffic, double seconds, double lightSeconds,
            std::span<const tinytracks::core::InstanceId> closed) {
    for (double elapsed = 0.0; elapsed < seconds; elapsed += kStep) {
        traffic.step(kStep, lightSeconds, closed);
    }
}

/**
 * @brief Vérifie le feu rouge : une voiture s'arrête avant la ligne, repart au vert.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkLight(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    static_cast<void>(requireValue(list.add(core::TypeId{"road.straight"}, pose(0, 8, 0)), "r"));
    static_cast<void>(requireValue(list.add(core::TypeId{"road.straight"}, pose(0, 4, 0)), "r"));
    static_cast<void>(
        requireValue(list.add(core::TypeId{"road.cross_lights"}, pose(0, 0, 0)), "cross"));
    simulation::Traffic traffic;
    static_cast<void>(traffic.sync(catalog, list.rails()));
    require(traffic.addCarAt(1.0, 7.0), "car on the approach");
    // Axe 0 au rouge à 12 s du cycle ; la ligne d'effet du feu est en Z = -0,8.
    require(world::trafficLightColor(0, 12.0) == world::TrafficColor::Red, "red phase");
    runFor(traffic, 8.0, 12.0, {});
    const auto &waiting = traffic.cars().front();
    require(!engaged(traffic, waiting) && waiting.speed < 0.05 &&
                traffic.pointAt(waiting.lane, waiting.distance).z > -0.8 &&
                traffic.pointAt(waiting.lane, waiting.distance).z < 1.0,
            "car waits before the stop line at red");
    require(waiting.braking && traffic.views().front().braking,
            "brake lights on while waiting at the red light");
    // Clignotant : le sens du virage du trajet du carrefour, avant la ligne.
    const auto &crossing = traffic.lanes()[waiting.lane].gate >= 0.0
                               ? traffic.lanes()[waiting.lane]
                               : traffic.lanes()[waiting.next];
    require(traffic.views().front().indicator == crossing.turn,
            "indicator shows the turn at the crossroads");
    // Au carrefour à feux, quatre trajets à droite, quatre tout droit, quatre à gauche.
    int right = 0;
    int straight = 0;
    int left = 0;
    for (const auto &lane : traffic.lanes()) {
        if (lane.gate >= 0.0) {
            right += lane.turn > 0 ? 1 : 0;
            straight += lane.turn == 0 ? 1 : 0;
            left += lane.turn < 0 ? 1 : 0;
        }
    }
    require(right == 4 && straight == 4 && left == 4, "crossroads turns");
    const std::vector<railway::RailPoint> north{{0.0, 0.0}, {0.0, -1.0}, {0.0, -2.0}};
    const std::vector<railway::RailPoint> toEast{{0.0, 0.0}, {0.0, -1.0}, {1.0, -2.0}, {2.0, -2.0}};
    const std::vector<railway::RailPoint> toWest{
        {0.0, 0.0}, {0.0, -1.0}, {-1.0, -2.0}, {-2.0, -2.0}};
    require(simulation::laneTurn(north) == 0 && simulation::laneTurn(toEast) == 1 &&
                simulation::laneTurn(toWest) == -1,
            "north then east is a right turn");
    runFor(traffic, 3.0, 1.0, {});
    require(traffic.pointAt(traffic.cars().front().lane, traffic.cars().front().distance).z < -2.0,
            "car crosses at green");
}

/**
 * @brief Vérifie le stop : arrêt complet d'au moins kStopSignSeconds, puis passage.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkStop(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    const auto tee = requireValue(list.add(core::TypeId{"road.tee_stop"}, pose(0, 0, 0)), "tee");
    static_cast<void>(requireValue(list.add(core::TypeId{"road.straight"}, pose(4, -4, 8)), "r"));
    simulation::Traffic traffic;
    static_cast<void>(traffic.sync(catalog, list.rails()));
    // Voie qui revient vers le T, au sud de l'axe de la branche (Z = -5).
    require(traffic.addCarAt(7.0, -5.0), "car on the branch");
    double stopped = 0.0;
    bool passed = false;
    for (double elapsed = 0.0; elapsed < 10.0 && !passed; elapsed += kStep) {
        traffic.step(kStep, 0.0, {});
        const auto &car = traffic.cars().front();
        if (car.speed < 0.05) {
            stopped += kStep;
        }
        passed = traffic.lanes()[car.lane].piece == tee && engaged(traffic, car);
    }
    require(passed && stopped >= simulation::kStopSignSeconds - 0.05,
            "full stop at the stop sign, then the car goes");
}

/**
 * @brief Vérifie le passage à niveau : arrêt devant les barrières baissées, passage levées.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCrossing(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    static_cast<void>(requireValue(list.add(core::TypeId{"road.straight"}, pose(-7, -3, 8)), "r"));
    const auto crossing =
        requireValue(list.add(core::TypeId{"rail.level_crossing"}, pose(0, 0, 0)), "crossing");
    simulation::Traffic traffic;
    static_cast<void>(traffic.sync(catalog, list.rails()));
    require(traffic.addCarAt(-6.0, -2.0), "car towards the crossing");
    const std::array closed{crossing};
    runFor(traffic, 6.0, 0.0, closed);
    const auto &car = traffic.cars().front();
    require(!engaged(traffic, car) && car.speed < 0.05 &&
                traffic.pointAt(car.lane, car.distance).x < -2.0,
            "car waits before the lowered barrier");
    runFor(traffic, 3.0, 0.0, {});
    require(traffic.pointAt(traffic.cars().front().lane, traffic.cars().front().distance).x > 0.0,
            "car crosses once the barriers are up");
}

/**
 * @brief Vérifie l'ajout et le retrait à la main, le demi-tour d'une route isolée et la
 *        reconstruction du graphe.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkEditing(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    static_cast<void>(requireValue(list.add(core::TypeId{"road.straight"}, pose(0, 0, 0)), "r"));
    simulation::Traffic traffic;
    static_cast<void>(traffic.sync(catalog, list.rails()));
    require(uTurnCount(traffic) == 2, "a lone road has a U-turn at each end");
    require(traffic.addCarAt(1.0, -2.0) && !traffic.addCarAt(1.2, -2.1) &&
                !traffic.addCarAt(10.0, -2.0) && traffic.cars().size() == 1 &&
                traffic.cars().front().manual,
            "a car is added on the road only, with room around it");
    double travelled = 0.0;
    auto previous = traffic.pointAt(traffic.cars().front().lane, traffic.cars().front().distance);
    for (double elapsed = 0.0; elapsed < 20.0; elapsed += kStep) {
        traffic.step(kStep, 0.0, {});
        const auto now =
            traffic.pointAt(traffic.cars().front().lane, traffic.cars().front().distance);
        travelled += std::hypot(now.x - previous.x, now.z - previous.z);
        previous = now;
        require(std::abs(now.x) <= 2.0 && now.z <= 1.01 && now.z >= -5.01,
                "the car stays on the road and its U-turns");
    }
    require(travelled > 20.0, "the car shuttles along the lone road");
    const auto view = traffic.views().front();
    require(traffic.removeCarAt(view.x, view.z) && traffic.cars().empty(), "car removed");

    // Trafic automatique : une voiture retirée n'est pas remplacée ; un graphe reconstruit garde
    // les voitures des pièces restantes.
    auto demo = requireValue(railway::makeRoadsDemoCircuit(catalog), "roads circuit");
    simulation::Traffic town;
    static_cast<void>(town.sync(catalog, demo.rails()));
    const auto count = town.populate();
    const auto first = town.views().front();
    require(town.removeCarAt(first.x, first.z) && town.populate() == 0 &&
                town.cars().size() == count - 1,
            "a removed automatic car is not replaced");
    // Dernière route posée (les lampadaires, posés après, n'ont pas de trajet).
    const auto lastRoad = std::ranges::find_if(
        demo.rails().rbegin(), demo.rails().rend(),
        [](const railway::PlacedRail &rail) { return rail.type.value.starts_with("road."); });
    require(lastRoad != demo.rails().rend(), "a road in the circuit");
    const auto last = lastRoad->id;
    const auto onLast = std::ranges::count_if(town.cars(), [&](const simulation::TrafficCar &car) {
        return town.lanes()[car.lane].piece == last;
    });
    require(demo.remove(last).has_value(), "road removed");
    require(town.sync(catalog, demo.rails()) &&
                town.cars().size() == count - 1 - static_cast<std::size_t>(onLast),
            "cars of the remaining roads are kept");
}

/**
 * @brief Vérifie la circulation dans la petite ville par défaut : aucune impasse ni demi-tour,
 *        chaque trajet continue, et trois minutes sans blocage, passage à niveau compris.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkTown(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeTownDemoCircuit(catalog), "town circuit");
    simulation::Traffic town;
    require(town.sync(catalog, rails.rails()), "town lane graph");
    require(uTurnCount(town) == 0, "no dead end in the town");
    require(
        std::ranges::all_of(town.lanes(),
                            [](const simulation::TrafficLane &lane) { return !lane.next.empty(); }),
        "every town lane continues");
    require(town.populate() >= 10, "the town fills with cars");
    std::vector<core::InstanceId> crossing;
    for (const auto &rail : rails.rails()) {
        if (rail.type.value == "rail.level_crossing") {
            crossing.push_back(rail.id);
        }
    }
    double travelled = 0.0;
    for (int step = 0; step < 30 * 180; ++step) {
        const double seconds = step * kStep;
        // Le passage à niveau se ferme 10 s par minute, comme au passage du train.
        const bool closed = std::fmod(seconds, 60.0) < 10.0;
        town.step(kStep, seconds,
                  closed ? std::span<const core::InstanceId>(crossing)
                         : std::span<const core::InstanceId>{});
        for (const auto &car : town.cars()) {
            travelled += car.speed * kStep;
        }
    }
    require(travelled > 0.4 * static_cast<double>(town.cars().size()) * 180.0 *
                            simulation::kCarCruiseSpeed * 0.5,
            "town traffic keeps flowing");
}

/**
 * @brief Vérifie les vitesses naturelles : rapides en ligne droite, plus lentes selon le rayon,
 *        tempérament propre à chaque conducteur, bus plus posé, voitures lancées sur les droites.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSpeeds(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    // Arc de rayon 3 : racine(1,8 × 3) ≈ 2,32 unités par seconde.
    std::vector<railway::RailPoint> arc;
    for (int step = 0; step <= 40; ++step) {
        const double angle = step * 0.04;
        arc.push_back({3.0 * std::cos(angle), 3.0 * std::sin(angle)});
    }
    require(std::abs(simulation::laneSpeedLimit(arc) - std::sqrt(1.8 * 3.0)) < 0.05,
            "curve speed follows its radius");
    const std::vector<railway::RailPoint> line{{0.0, 0.0}, {2.0, 0.0}, {4.0, 0.0}, {6.0, 0.0}};
    require(simulation::laneSpeedLimit(line) == simulation::kCarCruiseSpeed,
            "full speed on a straight");
    double low = 2.0;
    double high = 0.0;
    for (std::uint64_t id = 1; id <= 200; ++id) {
        const double factor = simulation::driverTemperament(id, 0);
        low = std::min(low, factor);
        high = std::max(high, factor);
        require(factor == simulation::driverTemperament(id, 0), "stable temperament");
    }
    require(low < 0.92 && high > 1.08 && low >= 0.88 - 1e-9 && high <= 1.12 + 1e-9,
            "drivers differ by up to twelve percent");
    require(std::abs(simulation::driverTemperament(7, simulation::kCarModels.size() - 1) -
                     simulation::driverTemperament(7, 0) * simulation::kBusSpeedFactor) < 1e-12,
            "the bus is calmer");
    // Sur le circuit des routes : droites rapides, rond-point et virages serrés plus lents.
    const auto rails = requireValue(railway::makeRoadsDemoCircuit(catalog), "roads circuit");
    simulation::Traffic traffic;
    static_cast<void>(traffic.sync(catalog, rails.rails()));
    double slowest = simulation::kCarCruiseSpeed;
    std::size_t straights = 0;
    for (const auto &lane : traffic.lanes()) {
        slowest = std::min(slowest, lane.speedLimit);
        straights += lane.speedLimit == simulation::kCarCruiseSpeed ? 1U : 0U;
    }
    require(straights > 0 && slowest < 0.5 * simulation::kCarCruiseSpeed,
            "the road network mixes fast straights and slow bends");
    static_cast<void>(traffic.populate());
    double fastest = 0.0;
    for (int step = 0; step < 30 * 20; ++step) {
        traffic.step(kStep, 0.0, {});
        for (const auto &car : traffic.cars()) {
            fastest = std::max(fastest, car.speed);
        }
    }
    require(fastest > 0.85 * simulation::kCarCruiseSpeed, "cars get up to speed on straights");
}

} // namespace

/**
 * @brief Exécute la recette des voitures.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue réel en premier argument.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkDemo(catalog);
        checkLight(catalog);
        checkStop(catalog);
        checkCrossing(catalog);
        checkEditing(catalog);
        checkSpeeds(catalog);
        checkTown(catalog);
        std::cout << "Traffic: lane graph, U-turns, automatic traffic, three minutes without "
                     "collision or jam, red light, stop sign, level crossing, add, remove, "
                     "rebuild: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
