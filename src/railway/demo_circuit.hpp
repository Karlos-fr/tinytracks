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

/** @brief Circuit chargé au démarrage de la session. */
enum class DemoLayout : std::uint8_t {
    /** @brief Boucle de présentation à trois croisements (circuit par défaut). */
    Crossings,
    /** @brief Ovale de recette des aiguillages, réservé au développement. */
    Turnouts,
};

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

/**
 * @brief Construit l'ovale de recette des aiguillages : un aiguillage gauche et un droit, chacun
 *        avec une voie en impasse.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=turnouts) ; le circuit par défaut
 * reste celui de makeDemoCircuit. Ligne nord parcourue vers l'est : 3 droits, aiguillage gauche
 * pris en pointe, 3 droits ; demi-cercle est ; ligne sud vers l'ouest : 2 droits, aiguillage
 * droit pris en talon (entré par sa voie directe), 4 droits ; demi-cercle ouest. Chaque voie
 * déviée est redressée par une courbe R40 puis prolongée par 3 droits vers l'est, à l'extérieur
 * de l'ovale. Le tracé occupe X de -13 à 13 et Z de -7 à 7 environ. Le premier rail est le droit
 * nord-ouest : la locomotive y est posée cap à l'est, à 2,5 unités de la pointe de l'aiguillage
 * gauche, assez loin pour qu'il reste manœuvrable.
 * @param catalog Catalogue validé contenant droits, courbes R40 et les deux aiguillages.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeTurnoutDemoCircuit(const RailCatalog &catalog);

} // namespace tinytracks::railway
