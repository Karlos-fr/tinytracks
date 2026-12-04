/**
 * @file rail_catalog.hpp
 * @brief Définitions du catalogue ferroviaire partagé avec le générateur 3D (rails, routes,
 *        passages à niveau, décors) et déclaration de son lecteur JSON contrôlé.
 */
#pragma once

#include "railway/rail_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Nature d'un tronçon de route : droite ou arc de cercle. */
enum class RouteSegmentKind : std::uint8_t {
    /** @brief Tronçon rectiligne. */
    Line,
    /** @brief Arc de cercle, tangent aux tronçons voisins. */
    Arc,
};

/** @brief Tronçon élémentaire d'une route, décrit dans le repère local de la pièce. */
struct RouteSegment {
    /** @brief Nature du tronçon. */
    RouteSegmentKind kind{RouteSegmentKind::Line};
    /** @brief Longueur parcourue le long de l'axe, en unités de monde. */
    double length{};
    /** @brief Rayon de l'arc en unités de monde, zéro pour une droite. */
    double radius{};
    /** @brief Sens de l'arc : +1 vers la droite (+X pour un départ vers -Z), -1 vers la gauche. */
    int turn{};
};

/** @brief Position et direction de déplacement en un point d'une route. */
struct RouteFrame {
    /** @brief Position horizontale de l'axe de voie. */
    RailPoint point;
    /** @brief Direction de déplacement en radians, horaire depuis -Z (cap 1 = pi/16). */
    double angle{};
};

/**
 * @brief Distance latérale entre l'axe de la voie directe et le boîtier de manœuvre, côté
 *        opposé à la déviation (boîte switch_case de art/prototypes/p203/animate_turnout.py).
 */
inline constexpr double kTurnoutLeverSide = 0.49;
/** @brief Recul du boîtier de manœuvre au-delà de la pointe des lames, le long de la voie. */
inline constexpr double kTurnoutLeverSetback = 0.06;

/**
 * @brief Forme du profil vertical d'une route entre l'altitude de son départ et celle de son
 *        arrivée ; une transition adoucie pourra s'ajouter sans changer l'interface.
 */
enum class VerticalProfile : std::uint8_t {
    /** @brief Altitude proportionnelle à la distance horizontale parcourue (pente constante). */
    Linear,
};

/** @brief Route interne entre deux ports nommés. */
struct CatalogRoute {
    /** @brief Identifiant stable de la route. */
    std::string id{};
    /** @brief Identifiant du port de départ. */
    std::string from{};
    /** @brief Identifiant du port d'arrivée. */
    std::string to{};
    /** @brief État de l'aiguillage requis, ou always. */
    std::string state{};
    /** @brief Position locale du port de départ. */
    RailPoint start{};
    /** @brief Cap de déplacement au départ : cap sortant du port from, plus un demi-tour. */
    unsigned startHeading{};
    /** @brief Altitude locale du port de départ, en plaques relatives à l'entrée de la pièce. */
    Plates startAltitude{};
    /**
     * @brief Dénivelé de from vers to, en plaques (champ catalogue rise_plates, zéro par défaut) ;
     *        égal à l'écart d'altitude des deux ports.
     */
    Plates risePlates{};
    /** @brief Forme du profil vertical entre le départ et l'arrivée. */
    VerticalProfile profile{VerticalProfile::Linear};
    /** @brief Tronçons successifs, de from vers to, dont la somme finit sur le port to. */
    std::vector<RouteSegment> segments{};
};

/** @brief Port local de pièce et son identifiant. */
struct CatalogPort {
    /** @brief Identifiant stable du port. */
    std::string id;
    /** @brief Géométrie locale du port. */
    RailPort geometry;
};

/**
 * @brief Tête de feu tricolore d'un carrefour (P8.A2) : trois lampes tournées vers une arrivée.
 */
struct TrafficHead {
    /**
     * @brief Axe de circulation commandé : 0 pour les arrivées entry et exit, 1 pour west et
     *        east ; les deux axes ont le vert à tour de rôle.
     */
    unsigned axis{};
    /**
     * @brief Centres locaux (X, Y, Z) des lampes rouge, orange et verte, en unités, Y vers le haut
     *        depuis le sol.
     */
    std::array<std::array<double, 3>, 3> lamps{};
};

/** @brief Règle de la ligne d'arrêt d'un trajet de voiture (P8.A3). */
enum class LaneControl : std::uint8_t {
    /** @brief Pas de règle : la ligne ne sert qu'à réserver le croisement. */
    None,
    /** @brief Feu tricolore de l'axe du trajet. */
    Light,
    /** @brief Stop : arrêt complet, puis passage si le croisement est libre. */
    Stop,
    /** @brief Cédez-le-passage : passage si le croisement est libre. */
    Yield,
    /** @brief Passage à niveau : arrêt tant que les barrières ne sont pas levées. */
    Crossing,
};

/**
 * @brief Trajet d'une voiture sur une route (P8.A3) : milieu de la voie de droite, d'un port à
 *        un autre, avec sa ligne d'arrêt éventuelle.
 */
struct RoadLane {
    /** @brief Port d'entrée du trajet. */
    std::string from;
    /** @brief Port de sortie du trajet. */
    std::string to;
    /** @brief Points locaux (X, Z) du trajet, en unités, espacés d'au plus 0,3 unité. */
    std::vector<RailPoint> points;
    /**
     * @brief Distance de la ligne d'arrêt depuis le départ, en unités, ou valeur négative sans
     *        ligne ; au-delà, la voiture est dans le croisement.
     */
    double gate{-1.0};
    /** @brief Règle de la ligne d'arrêt. */
    LaneControl control{LaneControl::None};
    /** @brief Axe du feu tricolore pour la règle Light, 0 ou 1. */
    unsigned axis{};
};

/** @brief Lisse de demi-barrière d'un passage à niveau (P8.A2), dessinée et animée par le jeu. */
struct CrossingBarrier {
    /** @brief Axe de rotation local (X, Y, Z) au poteau, en unités, Y vers le haut. */
    std::array<double, 3> pivot{};
    /** @brief Direction de la lisse baissée, en pas de 11,25 degrés (0 vers -Z). */
    unsigned heading{};
    /** @brief Longueur de la lisse, en unités. */
    double length{};
};

/** @brief Définition de pièce de voie, sans propriété GPU. */
struct CatalogPiece {
    /** @brief Identifiant stable de la pièce. */
    std::string id;
    /** @brief Famille de pièce. */
    std::string family;
    /** @brief Clé de traduction du nom affiché (champ JSON name_key), égale à l'identifiant. */
    std::string nameKey;
    /** @brief Chemin relatif du GLB (champ JSON model), sous assets/models/. */
    std::string modelPath;
    /**
     * @brief GLB animé d'un aiguillage (champ JSON animated_model) : lu et validé, mais le jeu ne
     *        le charge pas ; le rendu bascule entre les modèles statiques droit et dévié.
     */
    std::string animatedModelPath;
    /** @brief GLB statique d'un aiguillage en voie déviée (champ JSON diverging_model). */
    std::string divergingModelPath;
    /**
     * @brief GLB statique de la troisième pose d'un aiguillage triple, position droite (champ
     *        JSON diverging_right_model) ; vide pour les aiguillages à deux positions.
     */
    std::string divergingRightModelPath;
    /**
     * @brief GLB statique de la quatrième pose d'une pièce en réseau (N6, champ JSON
     *        diverging_far_model, état diverging_far) ; vide sans cet état.
     */
    std::string divergingFarModelPath;
    /**
     * @brief Vrai pour une section de dételage (N6.9, champ geometry.uncoupler d'une droite) :
     *        les attelages arrêtés au-dessus sont défaits.
     */
    bool uncoupler{};
    /** @brief Chemin relatif de la vignette PNG (champ JSON thumbnail), sous assets/thumbnails/. */
    std::string thumbnailPath;
    /** @brief Ports nommés dans leur ordre stable. */
    std::vector<CatalogPort> ports;
    /** @brief Routes autorisées selon l'état. */
    std::vector<CatalogRoute> routes;
    /** @brief Contour horizontal conservateur de la pièce. */
    std::vector<RailPoint> footprint;
    /** @brief États possibles, vide pour une pièce fixe. */
    std::vector<std::string> states;
    /** @brief État initial, vide pour une pièce fixe. */
    std::string initialState;
    /**
     * @brief Nœuds mobiles du GLB animé d'un aiguillage (champ JSON mobile_nodes, quatre
     *        attendus) : lus et validés, mais jamais lus par le jeu.
     */
    std::vector<std::string> mobileNodes;
    /**
     * @brief Centre local du boîtier de manœuvre d'un aiguillage, au sol ; origine pour une
     *        pièce fixe. Dérivé de geometry.hand et geometry.toe comme dans animate_turnout.py.
     *        Pour un décor lumineux, centre du boîtier de guirlande (lights.switch).
     */
    RailPoint lever;
    /**
     * @brief Ampoules d'un décor lumineux (famille decor) : positions locales (X, Y, Z) en
     *        unités, Y vers le haut depuis le sol, dans l'ordre de la guirlande ; vide sinon.
     */
    std::vector<std::array<double, 3>> bulbs;
    /** @brief Feux tricolores d'une route (famille road, carrefour) ; vide sinon. */
    std::vector<TrafficHead> trafficLights;
    /** @brief Lisses de barrière d'un passage à niveau ; vide sinon. */
    std::vector<CrossingBarrier> barriers;
    /**
     * @brief Feux clignotants rouges d'un passage à niveau : centres locaux (X, Y, Z), par paires
     *        qui s'allument en alternance ; vide sinon.
     */
    std::vector<std::array<double, 3>> warningLights;
    /** @brief Trajets des voitures d'une route ou d'un passage à niveau (P8.A3) ; vide sinon. */
    std::vector<RoadLane> lanes;
    /**
     * @brief Lumières de nuit d'un décor (P8.B2, lanterne d'un lampadaire) : centres locaux
     *        (X, Y, Z) en unités, allumés au crépuscule ; vide sinon.
     */
    std::vector<std::array<double, 3>> nightLights;
};

/**
 * @brief Indique si une pièce du catalogue est un décor : sans port ni route, posée et éditée
 *        comme un rail mais jamais parcourue par un train.
 * @param piece Définition validée.
 * @return Vrai pour la famille decor.
 */
[[nodiscard]] inline bool isDecor(const CatalogPiece &piece) noexcept {
    return piece.family == "decor";
}

/**
 * @brief Écartement des ports de route (P8.A2), en millièmes d'unité : la largeur de 4 unités de
 *        la chaussée. Différent de kRailGauge, il empêche tout raccord entre une route et un rail.
 */
inline constexpr std::uint32_t kRoadGauge{4000};
/** @brief Largeur de chaussée des routes, en unités. */
inline constexpr double kRoadWidth{4.0};

/**
 * @brief Indique si une pièce du catalogue est une route (P8.A2) : des ports qui ne se raccordent
 *        qu'à d'autres routes, aucune route ferroviaire, toujours au sol.
 * @param piece Définition validée.
 * @return Vrai pour la famille road.
 */
[[nodiscard]] inline bool isRoad(const CatalogPiece &piece) noexcept {
    return piece.family == "road";
}

/** @brief Distance de l'axe de la chaussée au milieu de la voie de droite, en unités. */
inline constexpr double kLaneOffset{1.0};

/**
 * @brief Indique si une pièce est un passage à niveau (P8.A2) : une voie ferrée droite que
 *        croise une route, aux ports réservés aux routes.
 * @param piece Définition validée.
 * @return Vrai pour la famille level_crossing.
 */
[[nodiscard]] inline bool isLevelCrossing(const CatalogPiece &piece) noexcept {
    return piece.family == "level_crossing";
}

/**
 * @brief Indique si une pièce ne peut être posée qu'au sol : routes et passages à niveau.
 * @param piece Définition validée.
 * @return Vrai si la pièce porte une chaussée.
 */
[[nodiscard]] inline bool groundOnly(const CatalogPiece &piece) noexcept {
    return isRoad(piece) || isLevelCrossing(piece);
}

/** @brief Ensemble de pièces valides chargées depuis le JSON. */
struct RailCatalog {
    /** @brief Définitions indexables par leur identifiant. */
    std::vector<CatalogPiece> pieces;
    /** @brief Écartement en millièmes d'unité. */
    std::uint32_t gauge{};
    /** @brief Largeur des traverses en unités de monde. */
    double sleeperWidth{};
};

/**
 * @brief Fait avancer un repère de route sur un tronçon, sans contrôle de domaine.
 * @param frame Position et direction au début du tronçon.
 * @param segment Tronçon parcouru, avec rayon non nul pour un arc.
 * @param distance Longueur parcourue sur le tronçon, entre zéro et sa longueur.
 * @return Position et direction après la distance parcourue.
 */
[[nodiscard]] inline RouteFrame advanceFrame(RouteFrame frame, const RouteSegment &segment,
                                             double distance) noexcept {
    if (segment.kind == RouteSegmentKind::Line) {
        return {{frame.point.x + distance * std::sin(frame.angle),
                 frame.point.z - distance * std::cos(frame.angle)},
                frame.angle};
    }
    // Le centre est du côté du virage ; la position se déduit de l'angle final autour de lui.
    const double turn = segment.turn;
    const double next = frame.angle + turn * distance / segment.radius;
    const double centerX = frame.point.x + turn * segment.radius * std::cos(frame.angle);
    const double centerZ = frame.point.z + turn * segment.radius * std::sin(frame.angle);
    return {{centerX - turn * segment.radius * std::cos(next),
             centerZ - turn * segment.radius * std::sin(next)},
            next};
}

/**
 * @brief Recherche un port d'une pièce par son identifiant.
 * @param piece Pièce dont les ports ont été lus.
 * @param id Identifiant local du port.
 * @return Pointeur non propriétaire vers le port, ou nullptr s'il n'existe pas.
 */
[[nodiscard]] inline const CatalogPort *findCatalogPort(const CatalogPiece &piece,
                                                        std::string_view id) noexcept {
    const auto port = std::ranges::find(piece.ports, id, &CatalogPort::id);
    return port == piece.ports.end() ? nullptr : &*port;
}

/**
 * @brief Recherche une définition du catalogue par son identifiant stable.
 * @param catalog Catalogue validé, parcouru linéairement.
 * @param id Identifiant exact de la définition, par exemple « rail.straight ».
 * @return Pointeur non propriétaire vers la définition, valide tant que le catalogue n'est pas
 *         modifié, ou nullptr si l'identifiant est inconnu.
 */
[[nodiscard]] inline const CatalogPiece *findCatalogPiece(const RailCatalog &catalog,
                                                          std::string_view id) noexcept {
    const auto piece = std::ranges::find(catalog.pieces, id, &CatalogPiece::id);
    return piece == catalog.pieces.end() ? nullptr : &*piece;
}

/**
 * @brief Décode un catalogue en mémoire en refusant les données dangereuses ou incohérentes.
 * @param text Contenu JSON UTF-8.
 * @return Catalogue valide et non vide.
 * @throws std::invalid_argument Si le contrat du catalogue n'est pas respecté.
 * @throws nlohmann::json::exception Si le JSON est mal formé ou qu'un champ a un mauvais type.
 */
[[nodiscard]] RailCatalog parseRailCatalog(std::string_view text);

} // namespace tinytracks::railway
