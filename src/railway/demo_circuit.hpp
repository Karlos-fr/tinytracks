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
    /** @brief Ovale posé à un étage au-dessus d'une ligne au sol, réservé au développement. */
    Storey,
    /**
     * @brief Boucle qui monte d'un étage par dix rampes, enjambe une voie au sol et redescend,
     *        réservée au développement.
     */
    Ramp,
    /**
     * @brief Boucle des rampes dont une partie de la section haute est pontée au-dessus d'une
     *        voie au sol, réservée au développement.
     */
    Bridge,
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

/**
 * @brief Construit le circuit de recette du relief (P6.C) : un ovale posé à un étage
 *        (kStoreyPlates) qui enjambe une ligne droite au sol.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=storey), en attendant la rampe de
 * P6.D qui créera l'altitude en jeu, et les supports de P6.E (l'ovale flotte encore). Ligne nord
 * de 6 droits de X = -6 à 6 en Z = -5, cap à l'est ; demi-cercle est de 8 courbes R40 ; ligne
 * sud de 6 droits ; demi-cercle ouest. La ligne au sol, 9 droits en X = -1 de Z = 9 à Z = -9,
 * passe sous les deux lignes droites : leurs empreintes se chevauchent avec la séparation d'un
 * étage, supérieure à kMinStackSeparationPlates. Le premier rail est le droit nord-ouest de
 * l'ovale, où la locomotive est posée.
 * @param catalog Catalogue validé contenant rail.straight et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeStoreyDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit le circuit de recette de la rampe (P6.D) : une boucle qui monte d'un étage,
 *        passe au-dessus d'une voie au sol puis redescend.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=ramp) ; chaque raccord en hauteur
 * reçoit son support automatique (P6.E). Ligne nord en Z = -5, cap à l'est, depuis X = -24 :
 * 10 rampes montantes (40 plaques, un étage), 4 droits en hauteur de X = -4 à 4, 10 rampes
 * retournées qui redescendent jusqu'à X = 24 ; demi-cercle est de 8 courbes R40 ; ligne sud de
 * 24 droits au sol en Z = 5 ; demi-cercle ouest. Une voie en impasse de 6 droits au sol, en X = 1
 * de Z = -11 à Z = 1, passe sous la section en hauteur entre les supports de X = 0 et X = 2. Le
 * premier rail est la première rampe, où la locomotive est posée. Le tracé occupe X de -29 à 29
 * et Z de -11 à 10 environ.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeRampDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit le circuit de recette du pont (P6.F) : la boucle des rampes dont une partie de
 *        la section haute est pontée au-dessus d'une voie au sol.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=bridge). Même tracé que
 * makeRampDemoCircuit, mais la voie au sol en impasse est en X = 0, sous un raccord de la section
 * haute où un support de viaduc la couperait. Les trois premiers droits en hauteur (X de -4 à 2,
 * 40 plaques) forment une portée : aucun support sous ses raccords, une pile de 37 plaques à
 * chaque port d'about (X = -4, contre la dernière rampe montante, et X = 2, contre le dernier
 * droit resté en viaduc). Le premier rail est la première rampe, où la locomotive est posée.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeBridgeDemoCircuit(const RailCatalog &catalog);

} // namespace tinytracks::railway
