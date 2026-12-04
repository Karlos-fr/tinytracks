/**
 * @file demo_circuit.hpp
 * @brief Déclare les circuits prêts à jouer : la petite ville (circuit par défaut), la boucle à
 *        trois croisements et les circuits de recette de développement (aiguillages, étage,
 *        rampe, pont, huit, ovales concentriques, courbes, routes).
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Circuit chargé au démarrage de la session (Town par défaut). */
enum class DemoLayout : std::uint8_t {
    /** @brief Boucle de présentation à trois croisements et sa voie de garage. */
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
    /**
     * @brief Huit dont une diagonale monte d'un étage et franchit l'autre sur un pont, à la
     *        manière d'une boucle infinie, réservé au développement.
     */
    InfinityLoop,
    /**
     * @brief Ovale R40 au sol entouré d'un ovale R56 concentrique à un étage, dont le
     *        demi-cercle est est ponté, réservé au développement.
     */
    Concentric,
    /**
     * @brief Six ovales concentriques au sol, de la R40 à la R120, et un cercle de R32, réservé
     *        au développement.
     */
    Curves,
    /**
     * @brief Boucle routière avec rond-point, carrefour à feux et intersection en T autour d'un
     *        ovale R40, réservée au développement (P8.A2).
     */
    Roads,
    /**
     * @brief Petite ville complète (circuit par défaut) : boucle ferrée fermée qui franchit la
     *        rue principale sur un pont et la recroise à un passage à niveau, réseau routier sans
     *        impasse avec rond-point, carrefour à feux, deux arcs et une rocade.
     */
    Town,
    /** @brief Recette de tous les aiguillages du catalogue (N5), réservée au développement. */
    TurnoutFamily,
    /** @brief Recette des aiguillages simples de chaque rayon (N5.1). */
    TurnoutsSimple,
    /** @brief Recette des aiguillages symétriques (N5.2). */
    TurnoutsWye,
    /** @brief Recette des aiguillages courbes (N5.3). */
    TurnoutsCurved,
    /** @brief Recette de l'aiguillage triple (N5.4). */
    TurnoutsThreeWay,
    /** @brief Recette des communications (N5.5). */
    TurnoutsCrossover,
    /** @brief Recette de toutes les pièces de voie complexes (N6). */
    Network,
    /** @brief Recette des traversées-jonctions simples et doubles (N6.1). */
    NetworkSlips,
    /** @brief Recette des communications double et géantes (N6.2). */
    NetworkCrossovers,
    /** @brief Recette des faisceaux de voies et de leurs aiguillages (N6.3). */
    NetworkYard,
    /** @brief Recette des virages compacts et des embranchements (N6.4 et N6.5). */
    NetworkForks,
    /** @brief Recette des croisements droits, en biais, en étoile et courbes (N6.6 et N6.7). */
    NetworkCrossings,
    /** @brief Recette des aiguillages à entraxe réduit (N6.8). */
    NetworkClose,
    /** @brief Ovale des aiguillages avec deux sections de dételage (N6.9). */
    NetworkUncoupler,
};

/** @brief Préfixes des aiguillages de la recette complète N5 (sans les pièces N6). */
inline constexpr std::array<std::string_view, 2> kTurnoutFamilyPrefixes{"rail.turnout_",
                                                                        "rail.crossover_r40"};
/** @brief Préfixe des aiguillages simples (N5.1). */
inline constexpr std::array<std::string_view, 1> kTurnoutsSimplePrefixes{"rail.turnout_r"};
/** @brief Préfixe des aiguillages symétriques (N5.2). */
inline constexpr std::array<std::string_view, 1> kTurnoutsWyePrefixes{"rail.turnout_wye"};
/** @brief Préfixe des aiguillages courbes (N5.3). */
inline constexpr std::array<std::string_view, 1> kTurnoutsCurvedPrefixes{"rail.turnout_curved"};
/** @brief Préfixe de l'aiguillage triple (N5.4). */
inline constexpr std::array<std::string_view, 1> kTurnoutsThreeWayPrefixes{
    "rail.turnout_three_way"};
/** @brief Préfixe des communications simples (N5.5). */
inline constexpr std::array<std::string_view, 1> kTurnoutsCrossoverPrefixes{"rail.crossover_r40"};
/** @brief Préfixe des traversées-jonctions (N6.1). */
inline constexpr std::array<std::string_view, 1> kNetworkSlipsPrefixes{"rail.slip_"};
/** @brief Préfixes des communications double et géantes (N6.2). */
inline constexpr std::array<std::string_view, 2> kNetworkCrossoversPrefixes{"rail.crossover_double",
                                                                            "rail.crossover_giant"};
/** @brief Préfixe des faisceaux et des aiguillages de faisceau (N6.3). */
inline constexpr std::array<std::string_view, 1> kNetworkYardPrefixes{"rail.yard_"};
/** @brief Préfixes des virages compacts et des embranchements (N6.4 et N6.5). */
inline constexpr std::array<std::string_view, 3> kNetworkForksPrefixes{
    "rail.compact_curve", "rail.tee_", "rail.double_wye"};
/** @brief Préfixe des croisements, dont le croisement à 90° court du kit initial (N6.6, N6.7). */
inline constexpr std::array<std::string_view, 1> kNetworkCrossingsPrefixes{"rail.crossing_"};
/** @brief Préfixe des aiguillages à entraxe réduit (N6.8). */
inline constexpr std::array<std::string_view, 1> kNetworkClosePrefixes{"rail.close_"};
/** @brief Préfixes de toutes les pièces complexes N6, aiguillages et croisements. */
inline constexpr std::array<std::string_view, 9> kNetworkPrefixes{
    "rail.slip_",      "rail.crossover_double", "rail.crossover_giant",
    "rail.yard_",      "rail.compact_curve",    "rail.tee_",
    "rail.double_wye", "rail.crossing_",        "rail.close_"};

/**
 * @brief Donne les débuts d'identifiants des pièces d'un circuit de recette N5 ou N6.
 * @param layout Circuit de recette de la famille des aiguillages.
 * @return Préfixes retenus (une pièce est retenue si son identifiant commence par l'un d'eux) ;
 *         vide pour un autre circuit.
 */
[[nodiscard]] constexpr std::span<const std::string_view>
turnoutFamilyPrefixes(DemoLayout layout) noexcept {
    switch (layout) {
    case DemoLayout::TurnoutFamily:
        return kTurnoutFamilyPrefixes;
    case DemoLayout::TurnoutsSimple:
        return kTurnoutsSimplePrefixes;
    case DemoLayout::TurnoutsWye:
        return kTurnoutsWyePrefixes;
    case DemoLayout::TurnoutsCurved:
        return kTurnoutsCurvedPrefixes;
    case DemoLayout::TurnoutsThreeWay:
        return kTurnoutsThreeWayPrefixes;
    case DemoLayout::TurnoutsCrossover:
        return kTurnoutsCrossoverPrefixes;
    case DemoLayout::Network:
        return kNetworkPrefixes;
    case DemoLayout::NetworkSlips:
        return kNetworkSlipsPrefixes;
    case DemoLayout::NetworkCrossovers:
        return kNetworkCrossoversPrefixes;
    case DemoLayout::NetworkYard:
        return kNetworkYardPrefixes;
    case DemoLayout::NetworkForks:
        return kNetworkForksPrefixes;
    case DemoLayout::NetworkCrossings:
        return kNetworkCrossingsPrefixes;
    case DemoLayout::NetworkClose:
        return kNetworkClosePrefixes;
    default:
        return {};
    }
}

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
 * @brief Construit la boucle de démonstration et sa voie de garage : 35 droits, 41 courbes R40,
 *        3 croisements et un aiguillage gauche.
 *
 * Une ligne médiane est-ouest porte trois croisements espacés de 10 unités ; la boucle la
 * parcourt une fois d'ouest en est, puis repasse par chaque croisement du sud au nord ou du
 * nord au sud, et se referme sur sa première pièce. Le tracé est centré sur l'origine du
 * plateau : il occupe X de -18 à 18 et Z de -10 à 10 environ. Sur la ligne sud, parcourue
 * vers l'ouest, un aiguillage gauche pris en pointe (état initial : voie directe) ouvre une
 * voie de garage hors de la boucle : une courbe R40 qui la redresse puis 5 droits jusqu'à une
 * extrémité libre, la seule du circuit. Le train y entre en marche avant, s'arrête au bout et en
 * ressort en marche arrière (P6.B). Choisie par la variable TINYTRACKS_DEMO_CIRCUIT=crossings.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40, rail.crossing_90 et
 *        rail.turnout_r40_left.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit l'ovale de recette des aiguillages : un aiguillage gauche et un droit, chacun
 *        avec une voie en impasse.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=turnouts) ; le circuit par défaut
 * est celui de makeTownDemoCircuit. Ligne nord parcourue vers l'est : 3 droits, aiguillage gauche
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
 * @brief Construit l'ovale des aiguillages avec deux sections de dételage (N6.9) : l'une sur la
 *        ligne nord après l'aiguillage gauche, l'autre sur la voie en impasse nord, pour laisser
 *        des wagons en arrêtant le train dessus.
 * @param catalog Catalogue validé contenant aussi rail.uncoupler.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeUncouplerDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit l'ovale des aiguillages dont deux droits (ligne nord, impasse nord) sont
 *        remplacés par une pièce de même longueur.
 * @param catalog Catalogue validé.
 * @param section Type de droit de deux unités posé à ces deux places.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeTurnoutOval(const RailCatalog &catalog, std::string_view section);

/** @brief Écart libre entre deux aiguillages voisins du circuit de recette, en unités. */
inline constexpr double kTurnoutFamilyGap{3.0};
/** @brief Nombre de droits posés au-delà de chaque port d'un aiguillage de recette. */
inline constexpr std::size_t kTurnoutFamilyArm{4};

/**
 * @brief Construit le circuit de recette de la famille des aiguillages (N5) : chaque aiguillage du
 *        catalogue retenu, cap 0, avec kTurnoutFamilyArm droits au-delà de chacun de ses ports.
 *
 * Les étoiles sont rangées par rangées centrées sur le plateau, de l'ouest à l'est puis vers le sud, à
 * kTurnoutFamilyGap unités l'une de l'autre d'après l'encombrement de leurs rails.
 *
 * Réservé au développement (TINYTRACKS_DEMO_CIRCUIT=n5, n5_simple, n5_wye, n5_curved,
 * n5_three_way, n5_crossover, n6, n6_slips, n6_crossovers, n6_yard, n6_forks, n6_crossings ou n6_close) ; les croisements retenus (N6) sont posés de la
 * même façon. Pour chaque aiguillage, les droits de l'entrée sont posés en
 * premier, du plus éloigné au plus proche, puis l'aiguillage, puis les droits des autres ports :
 * la locomotive est posée sur le bras d'entrée du premier aiguillage, face à lui. Chaque route
 * se parcourt d'un bout de bras à l'autre, dans les deux sens.
 * @param catalog Catalogue validé contenant rail.straight et les aiguillages.
 * @param prefixes Débuts des identifiants retenus (par exemple « rail.turnout_r ») parmi les
 *        aiguillages et les croisements ; un préfixe vide retient toutes ces pièces.
 * @return Liste des rails raccordés, ou motif d'échec (MissingPiece si aucune pièce retenue,
 *         PlacementRejected si les étoiles débordent du plateau).
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeTurnoutFamilyDemoCircuit(const RailCatalog &catalog,
                             std::span<const std::string_view> prefixes);

/**
 * @brief Construit le circuit de recette d'un seul préfixe d'identifiant (une pièce, ou une
 *        variante), comme makeTurnoutFamilyDemoCircuit.
 * @param catalog Catalogue validé contenant rail.straight et les pièces retenues.
 * @param prefix Début des identifiants retenus, vide pour tous les aiguillages et croisements.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] inline std::expected<PlacedRailList, DemoCircuitError>
makeTurnoutFamilyDemoCircuit(const RailCatalog &catalog, std::string_view prefix) {
    return makeTurnoutFamilyDemoCircuit(catalog, std::span<const std::string_view>(&prefix, 1));
}

/**
 * @brief Construit le circuit de recette du relief (P6.C) : un ovale posé à un étage
 *        (kStoreyPlates) qui enjambe une ligne droite au sol.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=storey) ; l'ovale en hauteur repose
 * sur ses supports automatiques. Ligne nord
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

/**
 * @brief Construit le huit de recette du relief (P6.G), à la manière d'une boucle infinie : une
 *        branche au sol et une branche qui monte d'un étage, franchit la première sur un pont à
 *        leur croisement puis redescend.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=infinity). Les deux branches de
 * 46 unités se croisent à angle droit à l'origine du plateau : la branche au sol en X = 0, la
 * branche haute en Z = 0. Départ à l'extrémité sud de la branche au sol (Z = 23), cap au nord :
 * 23 droits au sol ; boucle nord-est, tournant à droite, de trois quarts de cercle (4 courbes
 * R40 chacun) séparés par un côté de 9 droits vers l'est (Z = -28) et un de 9 droits vers le sud
 * (X = 28) ; branche haute vers l'ouest : 10 rampes montantes (40 plaques, un étage), 3 droits en
 * hauteur centrés sur l'origine, 10 rampes retournées qui redescendent ; boucle sud-ouest,
 * symétrique et tournant à gauche, qui referme le huit sur le premier droit. Soit 106 pièces :
 * 62 droits, 20 rampes et 24 courbes, sans extrémité libre. Le huit s'étend selon la diagonale
 * nord-est / sud-ouest (X et Z de -28 à 28), que la caméra initiale montre à l'horizontale.
 *
 * Les 3 droits en hauteur forment une portée pontée de 6 unités au-dessus de la branche au sol,
 * avec une pile de 37 plaques à chaque about (X = -3 et X = 3), contre le haut de chaque rampe,
 * à 3 unités de la voie du dessous. La voie au sol n'est pas pontée : la séparation exigée sous
 * le pont est kMinStackSeparationPlates (38 plaques), couverte par l'étage de 40 plaques ;
 * kBridgeClearancePlates (45) ne s'applique qu'à une voie posée au-dessus d'un rail ponté. Le
 * premier rail est le premier droit au sol, où la locomotive est posée.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeInfinityLoopDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit le circuit de recette de la courbe R56 (P6.H) : deux ovales concentriques,
 *        R56 à un étage autour de R40 au sol, à 2 unités d'entraxe.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=r56). Ovale extérieur, posé en
 * premier à kStoreyPlates : ligne nord de 6 droits de X = -6 à 6 en Z = -7, cap à l'est ;
 * demi-cercle est de 8 courbes R56 (rayon 7, centre en X = 6) ; ligne sud de 6 droits en Z = 7 ;
 * demi-cercle ouest de 8 courbes R56. Ovale intérieur au sol, même centre : lignes en Z = -5 et
 * Z = 5, demi-cercles de 8 courbes R40 (rayon 5). Les huit courbes du demi-cercle est de l'ovale
 * extérieur forment une portée pontée, avec une pile de 37 plaques à chaque about (X = 6,
 * Z = ±7) ; le reste de l'ovale repose sur ses supports automatiques. Soit 56 pièces : 24 droits,
 * 16 courbes R40 et 16 courbes R56. Le premier rail est le droit nord-ouest de l'ovale
 * extérieur, où la locomotive est posée.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40 et rail.curve_r56.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeConcentricDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit le circuit de recette des courbes TrixBrix (P6.J) : six ovales concentriques
 *        au sol, R120 à R40 de l'extérieur vers l'intérieur, et un cercle de seize R32 à l'est.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=curves). Chaque ovale a deux lignes
 * de 6 droits de X = -6 à 6, en Z = ±rayon, et deux demi-cercles centrés en X = ±6 : 8 courbes
 * de 22,5° (R40, R56) ou 16 courbes de 11,25° (R72, R88, R104, R120). Les rayons de 5 à 15
 * unités, espacés de 2, donnent des voies parallèles à 2 unités d'entraxe. Le cercle de R32
 * (rayon 4) est centré en X = 30, Z = 0. Soit 248 pièces : 72 droits, 16 R32, 16 R40, 16 R56 et
 * 32 de chacune des R72 à R120. Le premier rail est le droit nord-ouest de l'ovale R120, où la
 * locomotive est posée.
 * @param catalog Catalogue validé contenant rail.straight et les sept courbes.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeCurvesDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit le circuit de recette des routes (P8.A2) : une boucle routière fermée autour
 *        d'un ovale ferroviaire R40.
 *
 * Réservé au développement (variable TINYTRACKS_DEMO_CIRCUIT=roads). L'ovale R40 (côtés de X = -3
 * à 5, en Z = -3 et 7, faits chacun d'un droit et d'un passage à niveau centré en X = 2) porte la
 * locomotive. Une route descend du bras sud du carrefour à feux et franchit les deux passages à
 * niveau, jusqu'à une impasse en Z = 10. La boucle routière part de l'entrée du
 * rond-point en (-16, 8) vers le nord : rond-point, droite, virage vers l'est en (-10, -14), deux
 * droites, carrefour à feux, droite, virage vers le sud en (16, -8), intersection en T dont la
 * branche stop regarde l'intérieur, deux droites, virage vers l'ouest en (10, 14), cinq droites
 * et virage vers le nord qui rejoint le rond-point. Deux impasses d'une droite prolongent les
 * bras extérieurs du rond-point (ouest) et du carrefour (nord). Quatre lampadaires (P8.B2) dans
 * les coins libres. Soit 20 pièces ferroviaires (dont les deux passages à niveau), 22 routes et
 * 4 lampadaires.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40, rail.level_crossing
 *        et les routes.
 * @return Liste des pièces raccordées, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeRoadsDemoCircuit(const RailCatalog &catalog);

/**
 * @brief Construit la petite ville de démonstration : un circuit complet et cohérent, voie
 *        fermée, routes sans impasse, pont ferroviaire au-dessus de la rue principale.
 *
 * Voie (70 pièces) : ovale dont les longues lignes vont du nord au sud, en X = -8 et X = 8, de
 * Z = -25 à 25, et dont chaque extrémité fait un demi-tour de 4 courbes R40, 3 droits et
 * 4 courbes R40. La ligne ouest, parcourue vers le nord, monte d'un étage par 10 rampes (Z de 23
 * à 3), passe 3 droits en hauteur pontés au-dessus de la rue principale (Z de 3 à -3, une pile à
 * chaque about) et redescend par 10 rampes. La ligne est porte en Z = 0 un passage à niveau
 * entre deux fois 11 droits. Le premier rail, au sud de la ligne ouest, porte la locomotive.
 *
 * Routes (aucune extrémité libre) : la rue principale, en Z = 0, va du rond-point (centre
 * X = -25) au carrefour à feux (centre X = 23) : 6 droites passant sous le pont, le passage à
 * niveau, 2 droites. Un arc nord relie les bras nord du rond-point et du carrefour (6 droites,
 * quart de tour de 4 courbes R56, 9 droites en Z = -37, quart de tour de 4 courbes R40,
 * 7 droites), un arc sud symétrique leurs bras sud. Une rocade relie le bras est du carrefour
 * au bras ouest du rond-point par le nord : virage, 8 droites en X = 33, quart de tour R56,
 * 14 droites en Z = -45, quart de tour R56, 8 droites en X = -37, virage. Les deux
 * quarts de tour R56 compensent la différence de taille entre le rond-point (12 unités) et le
 * carrefour (8 unités), pour que tout reste sur des droites entières. Six lampadaires bordent la
 * rue principale et les arcs.
 *
 * Arbres (N4.6, 83 en tout, graines fixes) : bois de bouleaux et de chênes et verger de douze
 * fruitiers à l'intérieur de l'ovale, sapins, chênes et pins parasols aux abords du rond-point,
 * alignements de peupliers le long de la rocade (bords extérieurs est et nord, entre le
 * rond-point et la rocade ouest), bosquets entre l'ovale et le carrefour, au sud de l'arc sud et
 * à l'est du carrefour. Aucun ne touche une chaussée, une voie ou une pile, et les abords du pont
 * restent dégagés ; chacun est validé par preparePlacement comme une pose du joueur.
 * @param catalog Catalogue validé contenant les rails droits, rampes, courbes R40, le passage à
 *        niveau, les routes, le rond-point, le carrefour à feux, le lampadaire et les arbres.
 * @return Liste des pièces raccordées, ou motif d'échec.
 */
[[nodiscard]] std::expected<PlacedRailList, DemoCircuitError>
makeTownDemoCircuit(const RailCatalog &catalog);

} // namespace tinytracks::railway
