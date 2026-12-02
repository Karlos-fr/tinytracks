/**
 * @file demo_circuit_test.cpp
 * @brief Recette sans GPU du circuit de démonstration : composition, fermeture et tours de train.
 */
#include "railway/demo_circuit.hpp"
#include "railway/rail_network.hpp"
#include "require_value.hpp"
#include "simulation/train.hpp"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <stdexcept>
#include <string>

namespace {

/** @brief Extraction vérifiée des résultats attendus. */
using tinytracks::testing::requireValue;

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
 * @brief Compte les instances d'un type donné.
 * @param rails Liste à parcourir.
 * @param type Identifiant de type recherché.
 * @return Nombre d'instances de ce type.
 */
std::size_t countType(const tinytracks::railway::PlacedRailList &rails, const char *type) {
    std::size_t count = 0;
    for (const auto &rail : rails.rails()) {
        count += rail.type.value == type ? 1U : 0U;
    }
    return count;
}

} // namespace

/**
 * @brief Construit le circuit, vérifie qu'il est fermé et y fait rouler un train.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si le circuit et la circulation sont conformes.
 */
int main(int argc, char **argv) {
    try {
        using namespace tinytracks;
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = railway::parseRailCatalog(source);
        const auto rails = requireValue(railway::makeDemoCircuit(catalog), "demo circuit");
        require(rails.size() == 75 && countType(rails, "rail.straight") == 32 &&
                    countType(rails, "rail.curve_r40") == 40 &&
                    countType(rails, "rail.crossing_90") == 3,
                "unexpected demo circuit composition");
        const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
        // 156 ports, tous raccordés deux à deux : aucune extrémité libre.
        require(network.externalCount() == 78, "demo circuit has a free end");
        require(network.edges.size() == 78 + 78, "unexpected route count");

        // Longueur d'un tour : droits, courbes, et chaque croisement traversé deux fois.
        const double lap = 32 * 2.0 + 40 * 5.0 * std::numbers::pi / 8 + 3 * 2 * 2.0;
        auto train = requireValue(
            simulation::Train::placeOnRail(rails.rails().front().id, catalog, rails, network),
            "train placement");
        for (int press = 0; press < 20; ++press) {
            train.accelerate();
        }
        const double dt = 1.0 / 60.0;
        const int steps = static_cast<int>(2.5 * lap / simulation::kTrainMaxSpeed / dt);
        for (int step = 0; step < steps; ++step) {
            require(train.step(dt, catalog, rails, network), "train left the demo circuit");
            if (step > 240) {
                require(train.speed() == simulation::kTrainMaxSpeed, "train stopped on the loop");
            }
        }
        require(train.odometer() > 2.0 * lap, "train did not complete two laps");
        std::cout << "Demo circuit: 75 pieces, closed loop, train laps: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
