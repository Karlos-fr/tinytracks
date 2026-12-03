/**
 * @file rail_catalog.hpp
 * @brief Lecture contrôlée des définitions ferroviaires partagées avec le générateur 3D.
 */
#pragma once

#include "railway/rail_pose.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Catalogue de pièces de voie indépendant du moteur graphique. */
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

/** @brief Tolérance de fermeture des routes sur leurs ports, en unités de monde. */
inline constexpr double kRouteEndTolerance = 1e-8;

/** @brief Route interne entre deux ports nommés. */
struct CatalogRoute {
    /** @brief Identifiant stable de la route. */
    std::string id;
    /** @brief Identifiant du port de départ. */
    std::string from;
    /** @brief Identifiant du port d'arrivée. */
    std::string to;
    /** @brief État de l'aiguillage requis, ou always. */
    std::string state;
    /** @brief Position locale du port de départ. */
    RailPoint start;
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
    std::vector<RouteSegment> segments;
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
    /** @brief Points locaux (X, Z) du trajet, espacés d'au plus kMaxLaneStep. */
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
    /** @brief Clé du catalogue de traduction. */
    std::string nameKey;
    /** @brief Chemin relatif du GLB. */
    std::string modelPath;
    /** @brief GLB animé réservé au futur contrôleur de mouvement. */
    std::string animatedModelPath;
    /** @brief GLB statique de la voie déviée. */
    std::string divergingModelPath;
    /** @brief Chemin relatif de la vignette. */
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
    /** @brief Nœuds mobiles du modèle GLB. */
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

/** @brief Nombre maximal d'ampoules d'un décor lumineux. */
inline constexpr std::size_t kMaxDecorBulbs{128};
/** @brief Hauteur maximale d'un décor, en unités. */
inline constexpr double kMaxDecorHeight{8.0};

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
/** @brief Hauteur maximale d'une lampe de feu tricolore, en unités. */
inline constexpr double kMaxLampHeight{8.0};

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
/** @brief Écart maximal entre deux points d'un trajet de voiture, en unités. */
inline constexpr double kMaxLaneStep{0.3};
/** @brief Nombre maximal de points d'un trajet de voiture. */
inline constexpr std::size_t kMaxLanePoints{1024};

/**
 * @brief Situe le milieu de la voie de droite à un port : à droite de la marche, qui entre dans
 *        la pièce ou en sort.
 * @param port Port local de la pièce.
 * @param inward Vrai pour la voie qui entre dans la pièce, faux pour celle qui en sort.
 * @return Point local (X, Z).
 */
[[nodiscard]] inline RailPoint laneEndpoint(const RailPort &port, bool inward) noexcept {
    const double angle = port.heading * std::numbers::pi / 16.0;
    const double sign = inward ? -1.0 : 1.0;
    const double dx = sign * std::sin(angle);
    const double dz = -sign * std::cos(angle);
    // À droite de la direction (dx, dz) : (-dz, dx).
    return {port.point.x - dz * kLaneOffset, port.point.z + dx * kLaneOffset};
}

/**
 * @brief Lit et contrôle les trajets des voitures d'une route ou d'un passage à niveau (P8.A3).
 * @param piece Pièce dont les ports sont lus ; complétée sur place.
 * @param source Objet JSON de la pièce.
 * @param lights Vrai si la pièce porte des feux tricolores (règle Light permise).
 * @param simple Vrai pour une droite ou un virage, dont les trajets n'ont pas de ligne d'arrêt.
 * @return Aucun (void).
 * @throws std::invalid_argument Si un trajet est incohérent.
 */
inline void readLanes(CatalogPiece &piece, const nlohmann::json &source, bool lights, bool simple) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    const auto &rawLanes = source.at("lanes");
    if (!rawLanes.is_array() || rawLanes.empty() || rawLanes.size() > 64) {
        fail("Invalid lanes");
    }
    const auto findPort = [&piece](const std::string &id) -> const CatalogPort * {
        const auto found = std::ranges::find(piece.ports, id, &CatalogPort::id);
        return found == piece.ports.end() ? nullptr : &*found;
    };
    for (const auto &raw : rawLanes) {
        RoadLane lane;
        lane.from = raw.at("from").get<std::string>();
        lane.to = raw.at("to").get<std::string>();
        const auto *from = findPort(lane.from);
        const auto *to = findPort(lane.to);
        const auto &rawPoints = raw.at("points");
        if (from == nullptr || to == nullptr || from == to || !rawPoints.is_array() ||
            rawPoints.size() < 2 || rawPoints.size() > kMaxLanePoints) {
            fail("Invalid lane ports or points");
        }
        double length = 0.0;
        for (const auto &coords : rawPoints) {
            if (!coords.is_array() || coords.size() != 2) {
                fail("Invalid lane point");
            }
            const RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
            if (!bounded(point, kLocalLimit)) {
                fail("Invalid lane point");
            }
            if (!lane.points.empty()) {
                const double step =
                    std::hypot(point.x - lane.points.back().x, point.z - lane.points.back().z);
                if (step <= 0.0 || step > kMaxLaneStep) {
                    fail("Discontinuous lane");
                }
                length += step;
            }
            lane.points.push_back(point);
        }
        const auto start = laneEndpoint(from->geometry, true);
        const auto end = laneEndpoint(to->geometry, false);
        if (std::hypot(lane.points.front().x - start.x, lane.points.front().z - start.z) > 1e-5 ||
            std::hypot(lane.points.back().x - end.x, lane.points.back().z - end.z) > 1e-5) {
            fail("Lane off the right-hand lane");
        }
        const auto control = raw.at("control").get<std::string>();
        constexpr std::array<std::string_view, 5> kControls{"none", "light", "stop", "yield",
                                                            "crossing"};
        const auto found = std::ranges::find(kControls, control);
        if (found == kControls.end()) {
            fail("Unknown lane control");
        }
        lane.control = static_cast<LaneControl>(found - kControls.begin());
        if (raw.contains("gate")) {
            lane.gate = raw.at("gate").get<double>();
            if (simple || !std::isfinite(lane.gate) || lane.gate <= 0.0 || lane.gate >= length) {
                fail("Invalid lane gate");
            }
        } else if (!simple) {
            fail("Junction lane without gate");
        }
        if (lane.control == LaneControl::Light) {
            lane.axis = raw.at("axis").get<unsigned>();
            if (!lights || lane.axis > 1) {
                fail("Invalid lane light axis");
            }
        } else if (raw.contains("axis")) {
            fail("Lane axis without light");
        }
        piece.lanes.push_back(std::move(lane));
    }
}

/** @brief Nombre maximal de lumières de nuit d'un décor (P8.B2). */
inline constexpr std::size_t kMaxNightLights{8};
/** @brief Nombre maximal de feux clignotants d'un passage à niveau. */
inline constexpr std::size_t kMaxWarningLights{8};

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

/**
 * @brief Lit un point lumineux local (X, Y, Z) au-dessus du sol.
 * @param raw Tableau JSON de trois nombres.
 * @return Point lu.
 * @throws std::invalid_argument Si le point n'est pas fini, sort de la pièce ou n'est pas au-dessus
 *         du sol jusqu'à kMaxLampHeight.
 */
[[nodiscard]] inline std::array<double, 3> readLightPoint(const nlohmann::json &raw) {
    if (!raw.is_array() || raw.size() != 3) {
        throw std::invalid_argument("Invalid light point");
    }
    const std::array<double, 3> point{raw.at(0).get<double>(), raw.at(1).get<double>(),
                                      raw.at(2).get<double>()};
    if (!bounded({point[0], point[2]}, kLocalLimit) || !std::isfinite(point[1]) ||
        point[1] <= 0.0 || point[1] > kMaxLampHeight) {
        throw std::invalid_argument("Invalid light point");
    }
    return point;
}

/** @brief Port attendu d'une route, déduit de sa forme. */
struct ExpectedRoadPort {
    /** @brief Identifiant stable du port. */
    std::string_view id;
    /** @brief Abscisse locale, en unités. */
    double x{};
    /** @brief Ordonnée Z locale, en unités. */
    double z{};
    /** @brief Tangente sortante en pas de 11,25 degrés. */
    unsigned heading{};
};

/**
 * @brief Calcule les ports d'une route selon la forme déclarée dans sa géométrie : droite et
 *        virage (entry, exit), carrefour et rond-point (entry, exit, west, east), intersection en
 *        T (entry, exit, east).
 * @param geometry Objet JSON « geometry » de la pièce (shape, width, length ou radius et
 *        angle_steps).
 * @return Ports attendus dans l'ordre stable du catalogue.
 * @throws std::invalid_argument Si la forme, la largeur ou les dimensions sont invalides.
 */
[[nodiscard]] inline std::vector<ExpectedRoadPort>
expectedRoadPorts(const nlohmann::json &geometry) {
    const auto shape = geometry.at("shape").get<std::string>();
    const double width = geometry.at("width").get<double>();
    if (width != kRoadWidth) {
        throw std::invalid_argument("Invalid road width");
    }
    if (shape == "curve") {
        const double radius = geometry.at("radius").get<double>();
        const auto steps = geometry.at("angle_steps").get<unsigned>();
        if (!std::isfinite(radius) || radius <= kRoadWidth / 2 || radius > 64 || steps == 0 ||
            steps > 8) {
            throw std::invalid_argument("Invalid road curve");
        }
        const double angle = steps * std::numbers::pi / 16.0;
        return {{"entry", 0.0, 0.0, 16},
                {"exit", radius * (1.0 - std::cos(angle)), -radius * std::sin(angle), steps}};
    }
    const double length = geometry.at("length").get<double>();
    if (!std::isfinite(length) || length < kRoadWidth || length > 64) {
        throw std::invalid_argument("Invalid road length");
    }
    std::vector<ExpectedRoadPort> ports{{"entry", 0.0, 0.0, 16}, {"exit", 0.0, -length, 0}};
    if (shape == "straight") {
        return ports;
    }
    if (shape != "cross" && shape != "tee" && shape != "roundabout") {
        throw std::invalid_argument("Unknown road shape");
    }
    if (shape != "tee") {
        ports.push_back({"west", -length / 2, -length / 2, 24});
    }
    ports.push_back({"east", length / 2, -length / 2, 8});
    return ports;
}

/**
 * @brief Lit et contrôle une pièce de route (P8.A2) : ports au sol conformes à sa forme, d'écart
 *        kRoadGauge, ni route ferroviaire ni état, feux tricolores réservés au carrefour.
 * @param piece Pièce dont l'identité et les chemins sont lus ; complétée sur place.
 * @param source Objet JSON de la pièce.
 * @return Aucun (void).
 * @throws std::invalid_argument Si la définition est incohérente.
 */
inline void readRoadPiece(CatalogPiece &piece, const nlohmann::json &source) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    if (!source.at("routes").empty() || !source.at("mobile_nodes").empty() ||
        source.contains("states") || source.contains("initial_state") ||
        source.contains("lights")) {
        fail("Road with routes, states or garland");
    }
    const auto &geometry = source.at("geometry");
    const auto expected = expectedRoadPorts(geometry);
    const auto &rawPorts = source.at("ports");
    if (!rawPorts.is_array() || rawPorts.size() != expected.size()) {
        fail("Invalid road port count");
    }
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &raw = rawPorts.at(index);
        const auto &coords = raw.at("point");
        if (!coords.is_array() || coords.size() != 2 || raw.contains("altitude_plates")) {
            fail("Invalid road port");
        }
        const RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
        const auto heading = raw.at("heading").get<unsigned>();
        const auto id = raw.at("id").get<std::string>();
        if (id != expected[index].id || heading != expected[index].heading ||
            !bounded(point, kLocalLimit) ||
            std::hypot(point.x - expected[index].x, point.z - expected[index].z) > 1e-8) {
            fail("Road port differs from its shape");
        }
        piece.ports.push_back({id, {point, 0, heading, kRoadGauge}});
    }
    const auto shape = geometry.at("shape").get<std::string>();
    readLanes(piece, source, shape == "cross", shape == "straight" || shape == "curve");
    const bool lights = geometry.at("shape").get<std::string>() == "cross";
    if (!lights) {
        if (source.contains("traffic_lights")) {
            fail("Traffic lights are reserved to crossroads");
        }
        return;
    }
    const auto &rawHeads = source.at("traffic_lights");
    if (!rawHeads.is_array() || rawHeads.size() != 4) {
        fail("Invalid traffic lights");
    }
    std::array<unsigned, 2> perAxis{};
    for (const auto &rawHead : rawHeads) {
        TrafficHead head;
        head.axis = rawHead.at("axis").get<unsigned>();
        const auto &rawLamps = rawHead.at("lamps");
        if (head.axis > 1 || rawHead.size() != 2 || !rawLamps.is_array() || rawLamps.size() != 3) {
            fail("Invalid traffic head");
        }
        ++perAxis[head.axis];
        for (std::size_t lamp = 0; lamp < 3; ++lamp) {
            const auto &raw = rawLamps.at(lamp);
            if (!raw.is_array() || raw.size() != 3) {
                fail("Invalid traffic lamp");
            }
            head.lamps[lamp] = {raw.at(0).get<double>(), raw.at(1).get<double>(),
                                raw.at(2).get<double>()};
            const auto &position = head.lamps[lamp];
            if (!bounded({position[0], position[2]}, kLocalLimit) || !std::isfinite(position[1]) ||
                position[1] <= 0.0 || position[1] > kMaxLampHeight) {
                fail("Invalid traffic lamp");
            }
        }
        // Rouge en haut, orange au milieu, vert en bas.
        if (!(head.lamps[0][1] > head.lamps[1][1] && head.lamps[1][1] > head.lamps[2][1])) {
            fail("Traffic lamps out of order");
        }
        piece.trafficLights.push_back(head);
    }
    if (perAxis[0] != 2 || perAxis[1] != 2) {
        fail("Traffic lights must alternate two axes");
    }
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

/** @brief Types de ressources autorisées dans le catalogue. */
enum class CatalogAssetKind : std::uint8_t {
    /** @brief Modèle GLB du dossier des modèles. */
    Model,
    /** @brief Aperçu PNG du dossier des miniatures. */
    Thumbnail,
};

/**
 * @brief Vérifie que le chemin d'une ressource reste dans son dossier d'assets.
 * @param path Chemin issu du catalogue.
 * @param kind Type qui détermine le dossier et l'extension attendus.
 * @return Vrai pour un chemin canonique sans traversée.
 */
[[nodiscard]] inline bool validCatalogPath(std::string_view path, CatalogAssetKind kind) {
    const bool model = kind == CatalogAssetKind::Model;
    const std::string_view prefix = model ? "assets/models/" : "assets/thumbnails/";
    const std::string_view extension = model ? ".glb" : ".png";
    if (!path.starts_with(prefix) || !path.ends_with(extension) ||
        path.size() <= prefix.size() + extension.size()) {
        return false;
    }
    const auto name = path.substr(prefix.size(), path.size() - prefix.size() - extension.size());
    for (const char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Lit un champ facultatif d'altitude relative en plaques (zéro s'il est absent).
 * @param object Objet JSON d'un port ou d'une route.
 * @param key Nom du champ, altitude_plates ou rise_plates.
 * @return Valeur entière dans [-kMaxPieceRisePlates, kMaxPieceRisePlates], ou absence si le champ
 *         n'est pas un entier JSON (réel, booléen, texte) ou sort de cet intervalle.
 */
[[nodiscard]] inline std::optional<Plates> readPlates(const nlohmann::json &object,
                                                      std::string_view key) {
    const auto found = object.find(key);
    if (found == object.end()) {
        return Plates{0};
    }
    if (!found->is_number_integer()) {
        return std::nullopt;
    }
    // Un entier non signé est lu comme tel : sa conversion en int64 pourrait déborder.
    if (found->is_number_unsigned()) {
        const auto value = found->get<std::uint64_t>();
        return value <= static_cast<std::uint64_t>(kMaxPieceRisePlates)
                   ? std::optional<Plates>{static_cast<Plates>(value)}
                   : std::nullopt;
    }
    const auto value = found->get<std::int64_t>();
    return validRelativeAltitude(value) ? std::optional<Plates>{static_cast<Plates>(value)}
                                        : std::nullopt;
}

/**
 * @brief Vérifie un croisement à 90° : deux voies droites de même longueur coupées en leur milieu.
 * @param piece Pièce dont les ports et routes ont déjà été lus.
 * @param geometry Objet JSON « geometry » de la pièce, contenant sa longueur.
 * @return Aucun (void).
 * @throws std::invalid_argument Si la longueur, les ports ou les routes sont incohérents.
 */
inline void validateCrossing(const CatalogPiece &piece, const nlohmann::json &geometry) {
    const double length = geometry.at("length").get<double>();
    if (!std::isfinite(length) || length <= 0 || length > kLocalLimit) {
        throw std::invalid_argument("Invalid crossing length");
    }
    /** @brief Port attendu, dans l'ordre stable du catalogue. */
    struct ExpectedPort {
        /** @brief Identifiant attendu. */
        std::string_view id;
        /** @brief Abscisse locale attendue. */
        double x;
        /** @brief Ordonnée locale attendue. */
        double z;
        /** @brief Tangente sortante attendue en pas de 11,25 degrés. */
        unsigned heading;
    };
    const std::array<ExpectedPort, 4> expected{{{"entry", 0.0, 0.0, 16},
                                                {"exit", 0.0, -length, 0},
                                                {"west", -length / 2, -length / 2, 24},
                                                {"east", length / 2, -length / 2, 8}}};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &port = piece.ports[index];
        if (port.id != expected[index].id || port.geometry.heading != expected[index].heading ||
            std::hypot(port.geometry.point.x - expected[index].x,
                       port.geometry.point.z - expected[index].z) > 1e-8) {
            throw std::invalid_argument("Catalog port differs from crossing geometry");
        }
    }
    const auto &main = piece.routes[0];
    const auto &cross = piece.routes[1];
    if (main.from != "entry" || main.to != "exit" || cross.from != "west" || cross.to != "east") {
        throw std::invalid_argument("Invalid crossing routes");
    }
}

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
                                                        std::string_view id) {
    for (const auto &port : piece.ports) {
        if (port.id == id) {
            return &port;
        }
    }
    return nullptr;
}

/**
 * @brief Remplit les tronçons de chaque route depuis « geometry » et vérifie leur arrivée.
 * @param piece Pièce dont les ports et routes ont déjà été lus et validés.
 * @param geometry Objet JSON « geometry » de la pièce.
 * @return Aucun (void).
 * @throws std::invalid_argument Si une route ne se referme pas sur son port d'arrivée.
 */
inline void completeRoutes(CatalogPiece &piece, const nlohmann::json &geometry) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    const double step = std::numbers::pi / 16.0;
    for (auto &route : piece.routes) {
        const auto *from = findCatalogPort(piece, route.from);
        const auto *to = findCatalogPort(piece, route.to);
        if (from == nullptr || to == nullptr) {
            throw std::invalid_argument("Route port missing");
        }
        route.start = from->geometry.point;
        route.startHeading = (from->geometry.heading + kHeadingCount / 2) % kHeadingCount;
        route.startAltitude = from->geometry.altitude;
        if (std::int64_t(to->geometry.altitude) - from->geometry.altitude != route.risePlates) {
            fail("Route rise differs from its port altitudes");
        }
        route.segments.clear();
        const auto line = [](double length) {
            return RouteSegment{RouteSegmentKind::Line, length, 0.0, 0};
        };
        const auto arc = [&](double turn) {
            const double radius = geometry.at("radius").get<double>();
            const auto steps = geometry.at("angle_steps").get<unsigned>();
            return RouteSegment{RouteSegmentKind::Arc, radius * steps * step, radius,
                                static_cast<int>(turn)};
        };
        if (piece.family == "straight" || piece.family == "crossing" ||
            piece.family == "level_crossing") {
            route.segments.push_back(line(geometry.at("length").get<double>()));
        } else if (route.from != "entry") {
            fail("Route must start at the entry port");
        } else if (piece.family == "curve") {
            route.segments.push_back(arc(1.0));
        } else if (route.state == "straight") {
            route.segments.push_back(line(geometry.at("main_length").get<double>()));
        } else {
            const double turn = geometry.at("hand").get<std::string>() == "right" ? 1.0 : -1.0;
            const double lead = geometry.at("lead").get<double>();
            const double tail = geometry.at("tail").get<double>();
            if (lead > 0) {
                route.segments.push_back(line(lead));
            }
            route.segments.push_back(arc(turn));
            if (tail > 0) {
                route.segments.push_back(line(tail));
            }
        }
        RouteFrame frame{route.start, route.startHeading * step};
        double horizontal = 0.0;
        for (const auto &segment : route.segments) {
            if (!std::isfinite(segment.length) || segment.length <= 0 ||
                segment.length > kLocalLimit) {
                fail("Invalid route segment");
            }
            frame = advanceFrame(frame, segment, segment.length);
            horizontal += segment.length;
        }
        // La pente se mesure sur la longueur horizontale, celle que parcourt le train.
        if (std::abs(plateHeight(route.risePlates)) > kMaxRouteGrade * horizontal + 1e-12) {
            fail("Route grade too steep");
        }
        const double target = to->geometry.heading * step;
        if (std::hypot(frame.point.x - to->geometry.point.x, frame.point.z - to->geometry.point.z) >
                kRouteEndTolerance ||
            std::hypot(std::sin(frame.angle) - std::sin(target),
                       std::cos(frame.angle) - std::cos(target)) > kRouteEndTolerance) {
            fail("Route end differs from its destination port");
        }
    }
}

/**
 * @brief Lit et contrôle un passage à niveau (P8.A2) : voie droite entry → exit de length, au
 *        sol, d'écart gauge ; route de road_length qui la croise au milieu (ports west et east
 *        d'écart kRoadGauge) ; une route ferroviaire entry → exit ; deux lisses et des feux.
 * @param piece Pièce dont l'identité et les chemins sont lus ; complétée sur place.
 * @param source Objet JSON de la pièce.
 * @param gauge Écartement ferroviaire du catalogue, en millièmes d'unité.
 * @return Aucun (void).
 * @throws std::invalid_argument Si la définition est incohérente.
 */
inline void readLevelCrossing(CatalogPiece &piece, const nlohmann::json &source,
                              std::uint32_t gauge) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    if (!source.at("mobile_nodes").empty() || source.contains("states") ||
        source.contains("initial_state") || source.contains("lights") ||
        source.contains("traffic_lights")) {
        fail("Level crossing with states or lights");
    }
    const auto &geometry = source.at("geometry");
    const double length = geometry.at("length").get<double>();
    const double road = geometry.at("road_length").get<double>();
    if (geometry.size() != 3 || geometry.at("width").get<double>() != kRoadWidth ||
        !std::isfinite(length) || !std::isfinite(road) || length < kRoadWidth || length > 64 ||
        road < kRoadWidth || road > 64) {
        fail("Invalid level crossing geometry");
    }
    const std::array<ExpectedRoadPort, 4> expected{{{"entry", 0.0, 0.0, 16},
                                                    {"exit", 0.0, -length, 0},
                                                    {"west", -road / 2, -length / 2, 24},
                                                    {"east", road / 2, -length / 2, 8}}};
    const auto &rawPorts = source.at("ports");
    if (!rawPorts.is_array() || rawPorts.size() != expected.size()) {
        fail("Invalid level crossing port count");
    }
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &raw = rawPorts.at(index);
        const auto &coords = raw.at("point");
        if (!coords.is_array() || coords.size() != 2 || raw.contains("altitude_plates")) {
            fail("Invalid level crossing port");
        }
        const RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
        if (raw.at("id").get<std::string>() != expected[index].id ||
            raw.at("heading").get<unsigned>() != expected[index].heading ||
            std::hypot(point.x - expected[index].x, point.z - expected[index].z) > 1e-8) {
            fail("Level crossing port differs from its geometry");
        }
        // Les ports de la voie ferrée gardent l'écart du catalogue, ceux de la route kRoadGauge.
        piece.ports.push_back(
            {std::string(expected[index].id),
             {point, 0, expected[index].heading, index < 2 ? gauge : kRoadGauge}});
    }
    const auto &rawRoutes = source.at("routes");
    if (!rawRoutes.is_array() || rawRoutes.size() != 1) {
        fail("Invalid level crossing route");
    }
    const auto &rawRoute = rawRoutes.at(0);
    if (rawRoute.size() != 4 || rawRoute.at("from") != "entry" || rawRoute.at("to") != "exit" ||
        rawRoute.at("state") != "always" || rawRoute.at("id").get<std::string>().empty()) {
        fail("Invalid level crossing route");
    }
    piece.routes.push_back({rawRoute.at("id").get<std::string>(), "entry", "exit", "always"});
    completeRoutes(piece, geometry);
    readLanes(piece, source, false, false);
    const auto &rawBarriers = source.at("barriers");
    if (!rawBarriers.is_array() || rawBarriers.size() != 2) {
        fail("A level crossing has two barriers");
    }
    for (const auto &raw : rawBarriers) {
        CrossingBarrier barrier{readLightPoint(raw.at("pivot")), raw.at("heading").get<unsigned>(),
                                raw.at("length").get<double>()};
        if (raw.size() != 3 || barrier.heading >= kHeadingCount || !std::isfinite(barrier.length) ||
            barrier.length <= 0.0 || barrier.length > kRoadWidth) {
            fail("Invalid barrier");
        }
        piece.barriers.push_back(barrier);
    }
    const auto &rawLights = source.at("warning_lights");
    if (!rawLights.is_array() || rawLights.empty() || rawLights.size() > kMaxWarningLights) {
        fail("Invalid warning lights");
    }
    for (const auto &raw : rawLights) {
        piece.warningLights.push_back(readLightPoint(raw));
    }
}

/**
 * @brief Décode un catalogue en mémoire en refusant les données dangereuses ou incohérentes.
 * @param text Contenu JSON UTF-8.
 * @return Catalogue valide ; lève std::invalid_argument pour un contrat invalide.
 */
[[nodiscard]] inline RailCatalog parseRailCatalog(std::string_view text) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    const auto document = nlohmann::json::parse(text.begin(), text.end());
    if (!document.is_object() || document.value("schema_version", 0) != 1 ||
        !document.contains("defaults") || !document.at("defaults").is_object() ||
        !document.contains("pieces") || !document.at("pieces").is_array()) {
        fail("Invalid catalog envelope");
    }
    const auto &defaults = document.at("defaults");
    const auto gauge = defaults.at("gauge").get<std::uint32_t>();
    const auto width = defaults.at("sleeper_width").get<double>();
    if (gauge != kRailGauge || !std::isfinite(width) || width <= 0 || width > 2) {
        fail("Invalid catalog gauge or width");
    }
    RailCatalog catalog{{}, gauge, width};
    for (const auto &source : document.at("pieces")) {
        if (!source.is_object() || catalog.pieces.size() >= 512) {
            fail("Invalid piece or catalog too large");
        }
        CatalogPiece piece;
        piece.id = source.at("id").get<std::string>();
        piece.family = source.at("family").get<std::string>();
        piece.nameKey = source.at("name_key").get<std::string>();
        piece.modelPath = source.at("model").get<std::string>();
        piece.thumbnailPath = source.at("thumbnail").get<std::string>();
        if (piece.family == "turnout") {
            piece.animatedModelPath = source.at("animated_model").get<std::string>();
            piece.divergingModelPath = source.at("diverging_model").get<std::string>();
        } else if (source.contains("animated_model") || source.contains("diverging_model")) {
            fail("Unexpected animation assets for fixed rail");
        }
        const bool turnout = piece.family == "turnout";
        const bool crossing = piece.family == "crossing";
        const bool decor = piece.family == "decor";
        const bool road = isRoad(piece);
        const bool levelCrossing = isLevelCrossing(piece);
        if (piece.id.empty() || piece.nameKey != piece.id ||
            (piece.family != "straight" && piece.family != "curve" && !turnout && !crossing &&
             !decor && !road && !levelCrossing) ||
            piece.id.starts_with("decor.") != decor || piece.id.starts_with("road.") != road ||
            !validCatalogPath(piece.modelPath, CatalogAssetKind::Model) ||
            !validCatalogPath(piece.thumbnailPath, CatalogAssetKind::Thumbnail) ||
            (piece.family == "turnout" &&
             (!validCatalogPath(piece.animatedModelPath, CatalogAssetKind::Model) ||
              !validCatalogPath(piece.divergingModelPath, CatalogAssetKind::Model) ||
              piece.modelPath == piece.animatedModelPath ||
              piece.modelPath == piece.divergingModelPath ||
              piece.animatedModelPath == piece.divergingModelPath))) {
            fail("Invalid piece identity or paths");
        }
        for (const auto &other : catalog.pieces) {
            if (other.id == piece.id) {
                fail("Duplicate piece id");
            }
        }
        const auto readFootprint = [&]() {
            const auto &rawFootprint = source.at("footprint");
            if (!rawFootprint.is_array() || rawFootprint.size() < 3 || rawFootprint.size() > 64) {
                fail("Invalid footprint");
            }
            for (const auto &coords : rawFootprint) {
                if (!coords.is_array() || coords.size() != 2) {
                    fail("Invalid footprint vertex");
                }
                RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
                if (!bounded(point, kLocalLimit)) {
                    fail("Invalid footprint coordinate");
                }
                piece.footprint.push_back(point);
            }
        };
        if (!road && source.contains("traffic_lights")) {
            fail("Traffic lights are reserved to roads");
        }
        if (road) {
            readFootprint();
            readRoadPiece(piece, source);
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        if (!levelCrossing && source.contains("lanes")) {
            fail("Lanes are reserved to roads");
        }
        if (!levelCrossing && (source.contains("barriers") || source.contains("warning_lights"))) {
            fail("Barriers are reserved to level crossings");
        }
        if (levelCrossing) {
            readFootprint();
            readLevelCrossing(piece, source, gauge);
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        if (decor) {
            // Décor : ni port ni route ni état ; une hauteur, des ampoules et un boîtier.
            if (!source.at("ports").empty() || !source.at("routes").empty() ||
                !source.at("mobile_nodes").empty() || source.contains("states") ||
                source.contains("initial_state")) {
                fail("Decor with ports, routes or states");
            }
            readFootprint();
            const double height = source.at("geometry").at("height").get<double>();
            if (!std::isfinite(height) || height <= 0.0 || height > kMaxDecorHeight) {
                fail("Invalid decor height");
            }
            // Lumières de nuit facultatives (P8.B2) : lanterne d'un lampadaire.
            if (source.contains("night_lights")) {
                const auto &rawNight = source.at("night_lights");
                if (!rawNight.is_array() || rawNight.empty() || rawNight.size() > kMaxNightLights) {
                    fail("Invalid night lights");
                }
                for (const auto &raw : rawNight) {
                    const auto light = readLightPoint(raw);
                    if (light[1] > height) {
                        fail("Night light above the decor");
                    }
                    piece.nightLights.push_back(light);
                }
            }
            // Guirlande facultative : ampoules et boîtier (P8.A1).
            if (!source.contains("lights")) {
                catalog.pieces.push_back(std::move(piece));
                continue;
            }
            const auto &lights = source.at("lights");
            const auto &rawBulbs = lights.at("bulbs");
            const auto &rawSwitch = lights.at("switch");
            if (!rawBulbs.is_array() || rawBulbs.empty() || rawBulbs.size() > kMaxDecorBulbs ||
                !rawSwitch.is_array() || rawSwitch.size() != 2) {
                fail("Invalid decor lights");
            }
            for (const auto &raw : rawBulbs) {
                if (!raw.is_array() || raw.size() != 3) {
                    fail("Invalid bulb");
                }
                const std::array<double, 3> bulb{raw.at(0).get<double>(), raw.at(1).get<double>(),
                                                 raw.at(2).get<double>()};
                if (!bounded({bulb[0], bulb[2]}, kLocalLimit) || !std::isfinite(bulb[1]) ||
                    bulb[1] < 0.0 || bulb[1] > height) {
                    fail("Invalid bulb");
                }
                piece.bulbs.push_back(bulb);
            }
            piece.lever = {rawSwitch.at(0).get<double>(), rawSwitch.at(1).get<double>()};
            if (!bounded(piece.lever, kLocalLimit)) {
                fail("Invalid decor switch");
            }
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        if (source.contains("lights")) {
            fail("Lights are reserved to decors");
        }
        const auto &rawPorts = source.at("ports");
        const std::size_t portCount = turnout ? 3U : (crossing ? 4U : 2U);
        if (!rawPorts.is_array() || rawPorts.size() != portCount) {
            fail("Invalid port count");
        }
        for (const auto &raw : rawPorts) {
            const auto &coords = raw.at("point");
            if (!coords.is_array() || coords.size() != 2) {
                fail("Invalid port coordinates");
            }
            const RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
            const auto heading = raw.at("heading").get<unsigned>();
            const auto id = raw.at("id").get<std::string>();
            const auto altitude = readPlates(raw, "altitude_plates");
            if (!bounded(point, kLocalLimit) || heading >= kHeadingCount || id.empty() ||
                !altitude) {
                fail("Invalid port");
            }
            for (const auto &previous : piece.ports) {
                if (previous.id == id) {
                    fail("Duplicate port id");
                }
            }
            piece.ports.push_back({id, {point, *altitude, heading, gauge}});
        }
        if (piece.ports.front().id != "entry" || piece.ports.front().geometry.point.x != 0 ||
            piece.ports.front().geometry.point.z != 0 ||
            piece.ports.front().geometry.heading != 16 ||
            piece.ports.front().geometry.altitude != 0) {
            fail("Invalid entry port");
        }
        // Aiguillages et croisements restent à plat : leurs routes partagent ou croisent la même
        // voie, qui ne peut pas porter deux profils différents.
        if ((turnout || crossing) && std::ranges::any_of(piece.ports, [](const CatalogPort &port) {
                return port.geometry.altitude != 0;
            })) {
            fail("Sloped turnout or crossing");
        }
        readFootprint();
        if (source.contains("states")) {
            piece.states = source.at("states").get<std::vector<std::string>>();
        }
        piece.initialState = source.value("initial_state", std::string{});
        piece.mobileNodes = source.at("mobile_nodes").get<std::vector<std::string>>();
        if (piece.family == "turnout") {
            if (piece.states != std::vector<std::string>{"straight", "diverging"} ||
                piece.initialState != "straight" || piece.mobileNodes.size() != 4) {
                fail("Invalid turnout states");
            }
        } else if (!piece.states.empty() || !piece.initialState.empty() ||
                   !piece.mobileNodes.empty()) {
            fail("Unexpected states for fixed rail");
        }
        const auto &rawRoutes = source.at("routes");
        if (!rawRoutes.is_array() || rawRoutes.size() != (turnout || crossing ? 2U : 1U)) {
            fail("Invalid route count");
        }
        for (const auto &raw : rawRoutes) {
            CatalogRoute route{raw.at("id").get<std::string>(), raw.at("from").get<std::string>(),
                               raw.at("to").get<std::string>(), raw.at("state").get<std::string>()};
            const auto rise = readPlates(raw, "rise_plates");
            if (!rise) {
                fail("Invalid route rise");
            }
            route.risePlates = *rise;
            const auto hasPort = [&](const std::string &id) {
                for (const auto &port : piece.ports) {
                    if (port.id == id) {
                        return true;
                    }
                }
                return false;
            };
            if (route.id.empty() || route.from == route.to || !hasPort(route.from) ||
                !hasPort(route.to) ||
                (piece.family == "turnout"
                     ? (route.state != "straight" && route.state != "diverging")
                     : route.state != "always")) {
                fail("Invalid route");
            }
            for (const auto &previous : piece.routes) {
                // Les deux routes permanentes d'un croisement partagent l'état always.
                if (previous.id == route.id || (!crossing && previous.state == route.state)) {
                    fail("Duplicate route");
                }
            }
            piece.routes.push_back(std::move(route));
        }
        // Les ports doivent suivre la trajectoire analytique du catalogue.
        const auto &geometry = source.at("geometry");
        if (crossing) {
            validateCrossing(piece, geometry);
            completeRoutes(piece, geometry);
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        const auto &output = piece.ports.back().geometry;
        double expectedX = 0;
        double expectedZ = 0;
        unsigned expectedHeading = 0;
        // +1 pour une déviation vers +X (aiguillage droit), -1 pour un aiguillage gauche.
        double handSign = 1.0;
        if (piece.family == "straight") {
            const double length = geometry.at("length").get<double>();
            if (!std::isfinite(length) || length <= 0 || length > kLocalLimit ||
                piece.ports.back().id != "exit") {
                fail("Invalid straight geometry");
            }
            expectedZ = -length;
        } else {
            const double radius = geometry.at("radius").get<double>();
            const auto steps = geometry.at("angle_steps").get<unsigned>();
            if (!std::isfinite(radius) || radius <= 0 || radius > 64 || steps == 0 || steps > 8) {
                fail("Invalid curved geometry");
            }
            const double angle = steps * std::numbers::pi / 16.0;
            expectedX = radius * (1.0 - std::cos(angle));
            expectedZ = -radius * std::sin(angle);
            expectedHeading = steps;
            if (turnout) {
                const auto hand = geometry.at("hand").get<std::string>();
                if (hand != "left" && hand != "right") {
                    fail("Invalid turnout hand");
                }
                handSign = hand == "right" ? 1.0 : -1.0;
                if (hand == "left") {
                    expectedHeading = kHeadingCount - steps;
                }
                const double lead = geometry.at("lead").get<double>();
                const double tail = geometry.at("tail").get<double>();
                const double length = geometry.at("main_length").get<double>();
                if (!std::isfinite(lead) || !std::isfinite(tail) || !std::isfinite(length) ||
                    lead < 0 || tail < 0 || length <= 0 || piece.ports[1].id != "straight" ||
                    piece.ports[1].geometry.heading != 0 ||
                    std::abs(piece.ports[1].geometry.point.x) > 1e-8 ||
                    std::abs(piece.ports[1].geometry.point.z + length) > 1e-8) {
                    fail("Invalid turnout straight route");
                }
                expectedX += tail * std::sin(angle);
                expectedZ -= lead + tail * std::cos(angle);
                if (length + expectedZ < -1e-8 || piece.ports.back().id != "diverging") {
                    fail("Invalid turnout diverging route");
                }
                const double toe = geometry.at("toe").get<double>();
                if (!std::isfinite(toe) || toe <= 0 || toe >= length) {
                    fail("Invalid turnout toe");
                }
                // Le boîtier est du côté opposé à la déviation, juste après la pointe des lames.
                piece.lever = {-handSign * kTurnoutLeverSide, -(toe + kTurnoutLeverSetback)};
            } else if (piece.ports.back().id != "exit") {
                fail("Invalid curve exit");
            }
        }
        if (output.heading != expectedHeading ||
            std::hypot(output.point.x - handSign * expectedX, output.point.z - expectedZ) > 1e-8) {
            fail("Catalog port differs from analytical geometry");
        }
        completeRoutes(piece, geometry);
        catalog.pieces.push_back(std::move(piece));
    }
    if (catalog.pieces.empty()) {
        fail("Empty catalog");
    }
    return catalog;
}

} // namespace tinytracks::railway
