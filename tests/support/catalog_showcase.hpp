/**
 * @file catalog_showcase.hpp
 * @brief Déclare la chaîne de présentation de cinq pièces, construite depuis le catalogue et
 *        réservée aux tests (éditeur, raccords par ports).
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Échecs possibles lors de la construction de la présentation P2.B. */
enum class CatalogShowcaseError : std::uint8_t {
    /** @brief Une des cinq définitions attendues est absente. */
    MissingPiece,
    /** @brief Un port requis est absent de sa définition. */
    MissingPort,
    /** @brief Les ports du catalogue ne permettent pas un raccord valide. */
    InvalidGeometry,
    /** @brief La liste bornée a refusé une instance calculée. */
    PlacementRejected,
};

/**
 * @brief Assemble cinq pièces du catalogue (droit, courbe R40, deux aiguillages, croisement) en
 *        utilisant uniquement leurs ports catalogue.
 * @param catalog Catalogue validé qui fournit géométrie et identifiants stables.
 * @return Liste de cinq rails raccordés ou erreur de cohérence.
 */
[[nodiscard]] std::expected<PlacedRailList, CatalogShowcaseError>
makeCatalogShowcase(const RailCatalog &catalog);

} // namespace tinytracks::railway
