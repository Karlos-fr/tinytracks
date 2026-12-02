/**
 * @file demo_circuit.hpp
 * @brief Déclare le circuit de démonstration : une boucle qui se recoupe par trois croisements.
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/** @brief Échecs possibles lors de la construction du circuit de démonstration. */
enum class DemoCircuitError : std::uint8_t {
    /** @brief Une pièce ou un port attendu est absent du catalogue. */
    MissingPiece,
    /** @brief Une pose calculée est invalide ou un raccord est impossible. */
    InvalidGeometry,
    /** @brief La liste bornée a refusé une instance calculée. */
    PlacementRejected,
    /** @brief Le tracé ne retrouve pas un croisement déjà posé ou ne se referme pas. */
    NotClosed,
};

/**
 * @brief Construit la boucle de démonstration : 32 droits, 40 courbes R40 et 3 croisements.
 *
 * Une ligne médiane est-ouest porte trois croisements espacés de 10 unités ; la boucle la
 * parcourt une fois d'ouest en est, puis repasse par chaque croisement du sud au nord ou du
 * nord au sud, et se referme sur sa première pièce. Le tracé est centré sur l'origine du
 * plateau : il occupe X de -18 à 18 et Z de -10 à 10 environ.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40 et rail.crossing_90.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeDemoCircuit(const RailCatalog &catalog);

} // namespace tinytracks::railway
