/**
 * @file rail_network_test.cpp
 * @brief Recette sans GPU d'un ovale fermé et d'une dérivation raccordée.
 */
#include "railway/rail_network.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

/** @brief Extraction vérifiée des résultats attendus du graphe. */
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
 * @brief Recherche une définition du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant demandé.
 * @return Référence à la définition trouvée.
 */
const tinytracks::railway::CatalogPiece &piece(const tinytracks::railway::RailCatalog &catalog,
                                               std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    if (found == catalog.pieces.end()) {
        throw std::runtime_error("piece missing");
    }
    return *found;
}

/**
 * @brief Ajoute huit courbes de 45 degrés et vérifie leur fermeture réciproque.
 * @param catalog Catalogue réel.
 * @param rails Liste recevant l'ovale circulaire.
 * @return Aucun (void).
 */
void addClosedLoop(const tinytracks::railway::RailCatalog &catalog,
                   tinytracks::railway::PlacedRailList &rails) {
    using namespace tinytracks;
    const auto &curve = piece(catalog, "rail.curve_r72_45");
    auto pose = requireValue(railway::makeRailPose({-12.0, 0.0}, 0, 0), "loop start");
    const auto firstEntry =
        requireValue(railway::positionPort(curve.ports[0].geometry, pose), "first entry");
    for (int index = 0; index < 8; ++index) {
        require(rails.add(core::TypeId{curve.id}, pose).has_value(), "curve add");
        const auto output =
            requireValue(railway::positionPort(curve.ports[1].geometry, pose), "curve output");
        if (index == 7) {
            require(railway::portsMeet(output, firstEntry), "loop not closed");
        } else {
            pose =
                requireValue(railway::snapRailPose(curve.ports[0].geometry, output), "next curve");
        }
    }
}

/**
 * @brief Ajoute un aiguillage et deux branches raccordées à ses sorties.
 * @param catalog Catalogue réel.
 * @param rails Liste recevant la dérivation séparée.
 * @return Aucun (void).
 */
void addBranch(const tinytracks::railway::RailCatalog &catalog,
               tinytracks::railway::PlacedRailList &rails) {
    using namespace tinytracks;
    const auto &turnout = piece(catalog, "rail.turnout_r40_right");
    const auto &straight = piece(catalog, "rail.straight_2");
    const auto turnoutPose = requireValue(railway::makeRailPose({10.0, 4.0}, 0, 0), "turnout");
    require(rails.add(core::TypeId{turnout.id}, turnoutPose).has_value(), "turnout add");
    for (std::size_t port : {std::size_t{1}, std::size_t{2}}) {
        const auto target = requireValue(
            railway::positionPort(turnout.ports[port].geometry, turnoutPose), "branch target");
        const auto pose =
            requireValue(railway::snapRailPose(straight.ports[0].geometry, target), "branch snap");
        require(rails.add(core::TypeId{straight.id}, pose).has_value(), "branch rail add");
    }
}

} // namespace

/**
 * @brief Construit l'ovale et la dérivation puis vérifie toutes leurs arêtes.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si le graphe est complet et exclusif.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        tinytracks::railway::PlacedRailList rails;
        addClosedLoop(catalog, rails);
        addBranch(catalog, rails);
        const auto network =
            requireValue(tinytracks::railway::buildRailNetwork(catalog, rails), "network build");
        require(rails.size() == 11 && network.externalCount() == 10,
                "missing or duplicate external connection");
        require(network.edges.size() == 22, "internal routes missing");
        std::cout << "Closed loop and turnout branch network: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
