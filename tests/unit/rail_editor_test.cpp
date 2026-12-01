/**
 * @file rail_editor_test.cpp
 * @brief Recette sans GPU de l'aimantation, des collisions et de la sélection.
 */
#include "railway/catalog_showcase.hpp"
#include "railway/rail_editor.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

/** @brief Extraction vérifiée des résultats attendus de l'éditeur. */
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
 * @brief Recherche une pièce du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant stable demandé.
 * @return Référence à la pièce trouvée.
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
 * @brief Vérifie pose libre, aimantation, incompatibilité, collision et sélection.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkEditor(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    auto rails = requireValue(railway::makeCatalogShowcase(catalog), "showcase");
    const auto &last = rails.rails().back();
    const auto &lastPiece = piece(catalog, last.type.value);
    const auto target =
        requireValue(railway::positionPort(lastPiece.ports[1].geometry, last.pose), "last output");
    const auto &straight = piece(catalog, "rail.straight_2");
    const auto exact = requireValue(railway::snapRailPose(straight.ports[0].geometry, target),
                                    "exact continuation");
    auto desired = exact;
    desired.x += 200000;
    const auto snapped = requireValue(
        railway::preparePlacement(catalog, rails, core::TypeId{"rail.straight_2"}, desired),
        "near compatible port");
    require(snapped.pose.x == exact.x && snapped.pose.z == exact.z && snapped.snappedTo == last.id,
            "compatible port not snapped");
    desired.heading = (desired.heading + 4) % railway::kHeadingCount;
    require(railway::preparePlacement(catalog, rails, core::TypeId{"rail.straight_2"}, desired)
                    .error() == railway::RailEditError::IncompatiblePort,
            "incompatible nearby port accepted");

    auto overlap = rails.rails().front().pose;
    overlap.x += 500000;
    require(railway::preparePlacement(catalog, rails, core::TypeId{"rail.straight_2"}, overlap)
                    .error() == railway::RailEditError::Overlap,
            "manifest overlap accepted");
    const auto selected = railway::findRailAt(
        catalog, rails,
        {static_cast<double>(rails.rails().front().pose.x) / railway::kPoseScale,
         static_cast<double>(rails.rails().front().pose.z) / railway::kPoseScale - 1.0});
    require(selected == rails.rails().front().id, "rail selection failed");
}

} // namespace

/**
 * @brief Charge le catalogue et exécute la recette métier de P2.C.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si toutes les interactions métier sont conformes.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        checkEditor(tinytracks::railway::parseRailCatalog(source));
        std::cout << "Snap, incompatibility, overlap and selection: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
