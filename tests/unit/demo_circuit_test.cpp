/**
 * @file demo_circuit_test.cpp
 * @brief Recette sans GPU du circuit de démonstration et du huit avec pont (P6.G) : composition,
 *        fermeture, ouvrages, conflits et tours de train.
 */
#include "railway/bridges.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "require_value.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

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

/**
 * @brief Vérifie le huit de recette du relief : composition, raccords, portée pontée et piles,
 *        absence de conflit, puis plusieurs tours de train sur le pont et sous le pont.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkInfinityLoop(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails =
        requireValue(railway::makeInfinityLoopDemoCircuit(catalog), "infinity loop circuit");
    require(rails.size() == 106 && countType(rails, "rail.straight") == 62 &&
                countType(rails, "rail.ramp") == 20 && countType(rails, "rail.curve_r40") == 24,
            "unexpected infinity loop composition");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    // 212 ports, tous raccordés deux à deux : aucune extrémité libre.
    require(network.externalCount() == 106, "infinity loop has a free end");
    require(network.edges.size() == 2 * 106, "unexpected infinity loop route count");

    // Altitudes : du plateau à un étage, la section haute étant faite des trois droits pontés.
    railway::Plates highest{0};
    std::size_t highFlat = 0;
    for (const auto &rail : rails.rails()) {
        highest = std::max(highest, rail.pose.altitude);
        if (rail.type.value == "rail.straight" && rail.pose.altitude == railway::kStoreyPlates) {
            ++highFlat;
            require(rail.bridged, "a high straight is not bridged");
        } else {
            require(!rail.bridged, "only the high straights are bridged");
        }
    }
    require(highest == railway::kStoreyPlates && highFlat == 3, "one storey, three high straights");

    // Portée pontée : trois droits, une pile de 37 plaques à chaque about, sur la branche haute
    // (Z = 0) à 3 unités de l'origine où passe la branche au sol (X = 0).
    const auto layout = railway::computeBridgeLayout(catalog, rails.rails());
    require(layout.spanCount == 1 && layout.decks.size() == 3 && layout.abutments.size() == 2,
            "one three-rail span over the crossing");
    for (const auto &abutment : layout.abutments) {
        require(abutment.altitude == railway::kStoreyPlates &&
                    railway::pierHeight(abutment.altitude) == 37 &&
                    std::abs(abutment.point.z) < 1e-6 &&
                    std::abs(std::abs(abutment.point.x) - 3.0) < 1e-6,
                "piers on the high branch, 3 units from the crossing");
    }
    require(railway::stackSeparationPlates(false, true) <= railway::kStoreyPlates,
            "the storey clears the ground track under the bridge");

    // Aucun conflit : ni support ni pile sur la voie au sol, et chaque pièce se reposerait à
    // l'identique avec les contrôles de l'éditeur (superposition, supports).
    require(!railway::findSupportConflict(catalog, {}, rails.rails()),
            "a support or a pier cuts a track");
    for (const auto &rail : rails.rails()) {
        auto others = rails;
        require(others.remove(rail.id).has_value(), "remove infinity rail");
        const auto again = requireValue(
            railway::preparePlacement(catalog, others, rail.type, rail.pose), "infinity again");
        // Les poses sont quantifiées au millionième d'unité : après les courbes, l'aimantation fine
        // peut décaler une pièce de quelques millionièmes, sous kJoinTolerance.
        const auto drift = std::hypot(static_cast<double>(again.pose.x - rail.pose.x),
                                      static_cast<double>(again.pose.z - rail.pose.z));
        require(again.pose.altitude == rail.pose.altitude &&
                    again.pose.heading == rail.pose.heading &&
                    drift < railway::kJoinTolerance * static_cast<double>(railway::kPoseScale),
                "infinity loop pose changed");
    }
    // Le pont lui-même est admis par la commande pont (séparation, piles).
    std::vector<railway::PlacedRail> fixed;
    std::vector<railway::PlacedRail> deck;
    for (const auto &rail : rails.rails()) {
        (rail.bridged ? deck : fixed).push_back(rail);
    }
    require(railway::checkBridgeChange(catalog, fixed, deck).has_value(),
            "the bridge command accepts the span");

    // Tours de train à vitesse maximale : montée, pont, descente, passage sous le pont.
    const double ramp = 2.0;
    const double lap = 62 * 2.0 + 20 * ramp + 24 * 5.0 * std::numbers::pi / 8;
    auto train = requireValue(
        simulation::Train::placeOnRail(rails.rails().front().id, catalog, rails, network),
        "infinity train placement");
    for (int press = 0; press < 20; ++press) {
        train.accelerate();
    }
    const double maxPitch = std::atan(0.1);
    const double dt = 1.0 / 60.0;
    const int steps = static_cast<int>(3.2 * lap / simulation::kTrainMaxSpeed / dt);
    int overPasses = 0;
    int underPasses = 0;
    bool wasOver = false;
    bool wasUnder = false;
    bool climbed = false;
    bool descended = false;
    double topY = 0.0;
    double previousY = 0.0;
    for (int step = 0; step < steps; ++step) {
        require(train.step(dt, catalog, rails, network), "train left the infinity loop");
        if (step > 240) {
            require(train.speed() == simulation::kTrainMaxSpeed, "train stopped on the eight");
        }
        const auto parts =
            requireValue(train.vehicleInstances(catalog, rails, network), "infinity parts");
        const auto &body = parts[0];
        topY = std::max(topY, body.y);
        require(body.y > -1e-9 && body.y < 2.0 + 1e-9, "train outside the storey range");
        require(std::abs(body.pitch) < maxPitch + 1e-6, "pitch steeper than the ramp");
        // Tangage cohérent avec la variation de hauteur d'un pas à l'autre ; il peut s'annuler
        // dans le pas où les deux bogies atteignent le palier.
        if (step > 0 && body.y > previousY + 1e-6) {
            require(body.pitch >= 0.0, "climbing while pitching down");
            climbed = climbed || body.pitch > maxPitch - 1e-3;
        }
        if (step > 0 && body.y < previousY - 1e-6) {
            require(body.pitch <= 0.0, "descending while pitching up");
            descended = descended || body.pitch < -maxPitch + 1e-3;
        }
        if (std::abs(body.y - previousY) <= 1e-9 && step > 0 &&
            (body.y < 1e-9 || body.y > 2.0 - 1e-9)) {
            require(std::abs(body.pitch) < 1e-9, "flat track with a pitched body");
        }
        previousY = body.y;
        // Passages à l'aplomb du croisement : sur le pont (étage) ou dessous (plateau).
        const bool atCrossing = std::hypot(body.x, body.z) < 0.25;
        const bool over = atCrossing && std::abs(body.y - 2.0) < 1e-9;
        const bool under = atCrossing && std::abs(body.y) < 1e-9;
        overPasses += over && !wasOver ? 1 : 0;
        underPasses += under && !wasUnder ? 1 : 0;
        wasOver = over;
        wasUnder = under;
    }
    require(std::abs(topY - 2.0) < 1e-9, "train reaches the storey");
    require(climbed && descended, "train pitches at the ramp grade both ways");
    require(overPasses >= 3 && underPasses >= 3, "train crosses over and under the bridge");
    require(train.odometer() > 3.0 * lap, "train did not complete three laps");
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
        checkInfinityLoop(catalog);
        std::cout << "Infinity loop: 106 pieces, bridged span, train over and under: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
