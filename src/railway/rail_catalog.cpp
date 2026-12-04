/**
 * @file rail_catalog.cpp
 * @brief Lecteur JSON contrôlé du catalogue ferroviaire : enveloppe, rails, aiguillages,
 *        croisements, routes, passages à niveau et décors.
 */
#include "railway/rail_catalog.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

namespace {

/** @brief Tolérance de fermeture des routes sur leurs ports, en unités de monde. */
constexpr double kRouteEndTolerance = 1e-8;

/** @brief Nombre maximal d'ampoules d'un décor lumineux. */
constexpr std::size_t kMaxDecorBulbs{128};
/** @brief Hauteur maximale d'un décor, en unités. */
constexpr double kMaxDecorHeight{8.0};
/** @brief Hauteur maximale d'une lampe de feu tricolore, en unités. */
constexpr double kMaxLampHeight{8.0};
/** @brief Écart maximal entre deux points d'un trajet de voiture, en unités. */
constexpr double kMaxLaneStep{0.3};
/** @brief Nombre maximal de points d'un trajet de voiture. */
constexpr std::size_t kMaxLanePoints{1024};
/** @brief Nombre maximal de lumières de nuit d'un décor (P8.B2). */
constexpr std::size_t kMaxNightLights{8};
/** @brief Nombre maximal de feux clignotants d'un passage à niveau. */
constexpr std::size_t kMaxWarningLights{8};

/**
 * @brief Situe le milieu de la voie de droite à un port : à droite de la marche, qui entre dans
 *        la pièce ou en sort.
 * @param port Port local de la pièce.
 * @param inward Vrai pour la voie qui entre dans la pièce, faux pour celle qui en sort.
 * @return Point local (X, Z).
 */
[[nodiscard]] RailPoint laneEndpoint(const RailPort &port, bool inward) noexcept {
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
void readLanes(CatalogPiece &piece, const nlohmann::json &source, bool lights, bool simple) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    const auto &rawLanes = source.at("lanes");
    if (!rawLanes.is_array() || rawLanes.empty() || rawLanes.size() > 64) {
        fail("Invalid lanes");
    }
    for (const auto &raw : rawLanes) {
        RoadLane lane;
        lane.from = raw.at("from").get<std::string>();
        lane.to = raw.at("to").get<std::string>();
        const auto *from = findCatalogPort(piece, lane.from);
        const auto *to = findCatalogPort(piece, lane.to);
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

/**
 * @brief Lit un point lumineux local (X, Y, Z) au-dessus du sol.
 * @param raw Tableau JSON de trois nombres.
 * @return Point lu.
 * @throws std::invalid_argument Si le point n'est pas fini, sort de la pièce ou n'est pas au-dessus
 *         du sol jusqu'à kMaxLampHeight.
 */
[[nodiscard]] std::array<double, 3> readLightPoint(const nlohmann::json &raw) {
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
[[nodiscard]] std::vector<ExpectedRoadPort> expectedRoadPorts(const nlohmann::json &geometry) {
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
void readRoadPiece(CatalogPiece &piece, const nlohmann::json &source) {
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
[[nodiscard]] bool validCatalogPath(std::string_view path, CatalogAssetKind kind) {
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
[[nodiscard]] std::optional<Plates> readPlates(const nlohmann::json &object, std::string_view key) {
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
void validateCrossing(const CatalogPiece &piece, const nlohmann::json &geometry) {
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

/** @brief Ports, routes, états et levier d'un aiguillage déduits de sa géométrie. */
struct TurnoutLayout {
    /** @brief Ports attendus dans l'ordre du catalogue, sans altitude. */
    std::vector<CatalogPort> ports;
    /** @brief Routes attendues, tronçons compris ; départ et cap remplis par completeRoutes. */
    std::vector<CatalogRoute> routes;
    /** @brief États du levier dans l'ordre de son tour. */
    std::vector<std::string> states;
    /** @brief Centre local du boîtier de manœuvre, au sol. */
    RailPoint lever;
    /** @brief Vrai pour l'aiguillage triple, dont la troisième pose a son propre modèle. */
    bool threePoses{};
};

/**
 * @brief Décrit un aiguillage à partir de sa géométrie, avec les mêmes règles que turnout_layout
 *        de tools/validate_rail_catalog.py (simple, wye, three_way, curved, crossover).
 * @param geometry Objet JSON « geometry » de l'aiguillage.
 * @param gauge Écartement commun du catalogue, recopié dans les ports.
 * @return Ports, routes, états et levier attendus.
 * @throws std::invalid_argument Si un paramètre manque, sort de son domaine ou si une route ne
 *         tombe pas sur un cap valide.
 */
TurnoutLayout turnoutLayout(const nlohmann::json &geometry, std::uint32_t gauge) {
    const auto fail = [](const char *reason) { throw std::invalid_argument(reason); };
    const auto number = [&](const char *key, double low) {
        const double value = geometry.at(key).get<double>();
        if (!std::isfinite(value) || value < low || value > 64.0) {
            fail("Invalid turnout parameter");
        }
        return value;
    };
    const std::string kind = geometry.value("kind", std::string{"simple"});
    const double radius = number("radius", 1e-9);
    const double toe = number("toe", 1e-9);
    if (number("heel", 1e-9) <= toe || number("frog_half", 1e-9) <= 0.0) {
        fail("Invalid turnout blades");
    }
    const auto steps = geometry.at("angle_steps").get<unsigned>();
    if (steps == 0 || steps > 8) {
        fail("Invalid turnout angle");
    }
    const bool symmetric = kind == "wye" || kind == "three_way";
    int sign = 1;
    if (symmetric) {
        if (geometry.contains("hand")) {
            fail("Symmetric turnout with a hand");
        }
    } else {
        const auto hand = geometry.at("hand").get<std::string>();
        if (hand != "left" && hand != "right") {
            fail("Invalid turnout hand");
        }
        sign = hand == "right" ? 1 : -1;
    }
    const double step = std::numbers::pi / 16.0;
    const auto line = [](double length) {
        return RouteSegment{RouteSegmentKind::Line, length, 0.0, 0};
    };
    const auto arc = [&](double arcRadius, int turn) {
        return RouteSegment{RouteSegmentKind::Arc, arcRadius * steps * step, arcRadius, turn};
    };
    const auto branch = [&](int turn) {
        std::vector<RouteSegment> parts;
        const double lead = number("lead", 0.0);
        const double tail = number("tail", 0.0);
        if (lead > 0) {
            parts.push_back(line(lead));
        }
        parts.push_back(arc(radius, turn));
        if (tail > 0) {
            parts.push_back(line(tail));
        }
        return parts;
    };
    const auto exitPort = [&](std::string id, const std::vector<RouteSegment> &segments,
                              RailPoint start) {
        RouteFrame frame{start, 0.0};
        for (const auto &segment : segments) {
            frame = advanceFrame(frame, segment, segment.length);
        }
        const double raw = frame.angle / step;
        if (std::abs(raw - std::round(raw)) > 1e-9) {
            fail("Turnout route off the heading grid");
        }
        const auto heading = static_cast<unsigned>(
            (static_cast<long long>(std::llround(raw)) % kHeadingCount + kHeadingCount) %
            kHeadingCount);
        return CatalogPort{std::move(id), {frame.point, 0, heading, gauge}};
    };
    const auto route = [](std::string id, std::string from, std::string to, std::string state,
                          std::vector<RouteSegment> segments) {
        CatalogRoute result{std::move(id), std::move(from), std::move(to), std::move(state)};
        result.segments = std::move(segments);
        return result;
    };
    TurnoutLayout layout;
    layout.lever = {-sign * kTurnoutLeverSide, -(toe + kTurnoutLeverSetback)};
    const CatalogPort entry{"entry", {{0.0, 0.0}, 0, 16, gauge}};
    if (kind == "simple") {
        const std::vector direct{line(number("main_length", 1e-9))};
        const auto diverging = branch(sign);
        layout.ports = {entry, exitPort("straight", direct, {}),
                        exitPort("diverging", diverging, {})};
        layout.routes = {route("main", "entry", "straight", "straight", direct),
                         route("branch", "entry", "diverging", "diverging", diverging)};
        layout.states = {"straight", "diverging"};
        if (direct.front().length + 1e-8 < -layout.ports[2].geometry.point.z) {
            fail("Turnout straight route too short");
        }
    } else if (kind == "wye") {
        const auto left = branch(-1);
        const auto right = branch(1);
        layout.ports = {entry, exitPort("left", left, {}), exitPort("right", right, {})};
        // L'état de repos « straight » mène à gauche, « diverging » à droite.
        layout.routes = {route("left", "entry", "left", "straight", left),
                         route("right", "entry", "right", "diverging", right)};
        layout.states = {"straight", "diverging"};
    } else if (kind == "three_way") {
        const std::vector direct{line(number("main_length", 1e-9))};
        const auto left = branch(-1);
        const auto right = branch(1);
        layout.ports = {entry, exitPort("left", left, {}), exitPort("straight", direct, {}),
                        exitPort("right", right, {})};
        layout.routes = {route("left", "entry", "left", "diverging", left),
                         route("main", "entry", "straight", "straight", direct),
                         route("right", "entry", "right", "diverging_right", right)};
        layout.states = {"diverging", "straight", "diverging_right"};
        layout.threePoses = true;
        if (direct.front().length + 1e-8 < -layout.ports[1].geometry.point.z) {
            fail("Turnout straight route too short");
        }
    } else if (kind == "curved") {
        const double inner = number("inner_radius", 1e-9);
        if (inner >= radius || steps != 8) {
            fail("Invalid curved turnout");
        }
        const std::vector outer{arc(radius, sign)};
        const std::vector inside{arc(inner, sign), line(radius - inner)};
        layout.ports = {entry, exitPort("straight", outer, {}), exitPort("diverging", inside, {})};
        layout.routes = {route("main", "entry", "straight", "straight", outer),
                         route("branch", "entry", "diverging", "diverging", inside)};
        layout.states = {"straight", "diverging"};
    } else if (kind == "crossover") {
        const double main = number("main_length", 1e-9);
        const double spacing = number("spacing", 1e-9);
        const double lead = number("lead", 0.0);
        const double tail = number("tail", 0.0);
        const std::vector direct{line(main)};
        std::vector<RouteSegment> cross;
        if (lead > 0) {
            cross.push_back(line(lead));
        }
        cross.push_back(arc(radius, sign));
        if (tail > 0) {
            cross.push_back(line(2.0 * tail));
        }
        cross.push_back(arc(radius, -sign));
        if (lead > 0) {
            cross.push_back(line(lead));
        }
        const RailPoint side{sign * spacing, 0.0};
        layout.ports = {entry, exitPort("straight", direct, {}),
                        CatalogPort{"parallel_entry", {side, 0, 16, gauge}},
                        exitPort("parallel_exit", direct, side)};
        layout.routes = {route("main", "entry", "straight", "straight", direct),
                         route("parallel", "parallel_entry", "parallel_exit", "straight", direct),
                         route("cross", "entry", "parallel_exit", "diverging", cross)};
        layout.states = {"straight", "diverging"};
        const auto end = exitPort("cross", cross, {});
        if (std::hypot(end.geometry.point.x - side.x, end.geometry.point.z + main) > 1e-8 ||
            end.geometry.heading != 0) {
            fail("Crossover diagonal misses the parallel track");
        }
    } else {
        fail("Unknown turnout kind");
    }
    return layout;
}

/** @brief États de levier d'une pièce en réseau (N6), dans l'ordre du tour du levier. */
constexpr std::array<std::string_view, 4> kNetworkStates{"straight", "diverging", "diverging_right",
                                                         "diverging_far"};
/** @brief Nombre maximal de ports d'une pièce en réseau. */
constexpr std::size_t kMaxNetworkPorts{12};
/** @brief Nombre maximal de routes d'une pièce en réseau. */
constexpr std::size_t kMaxNetworkRoutes{16};
/** @brief Nombre maximal de tronçons d'une route de pièce en réseau. */
constexpr std::size_t kMaxNetworkSegments{16};

/**
 * @brief Indique si une géométrie de catalogue décrit une pièce en réseau (N6) : routes données
 *        par leurs tronçons (geometry.paths), comme network_layout de
 *        tools/validate_rail_catalog.py.
 * @param geometry Objet JSON « geometry » d'une pièce.
 * @return Vrai si geometry.kind vaut « network ».
 */
bool isNetworkGeometry(const nlohmann::json &geometry) {
    return geometry.is_object() && geometry.value("kind", std::string{}) == "network";
}

/**
 * @brief Décrit un aiguillage ou un croisement en réseau (N6) : ports lus tels quels, routes
 *        dont les tronçons viennent de geometry.paths (une suite par route, dans l'ordre),
 *        états du levier dans l'ordre de kNetworkStates et levier de geometry.lever. L'arrivée de
 *        chaque route sur son port est contrôlée ensuite par completeRoutes.
 * @param source Objet JSON de la pièce.
 * @param gauge Écartement commun du catalogue, recopié dans les ports.
 * @param turnout Vrai pour un aiguillage (états et levier), faux pour un croisement (always).
 * @return Ports, routes avec leurs tronçons, états et levier attendus.
 * @throws std::invalid_argument Si un champ manque, sort de son domaine ou si un port n'est
 *         touché par aucune route.
 */
TurnoutLayout networkLayout(const nlohmann::json &source, std::uint32_t gauge, bool turnout) {
    const auto fail = [](const char *reason) { throw std::invalid_argument(reason); };
    const auto &geometry = source.at("geometry");
    for (const auto &[key, value] : geometry.items()) {
        if (key != "kind" && key != "paths" && (key != "lever" || !turnout)) {
            fail("Unexpected network geometry field");
        }
    }
    const auto &rawPorts = source.at("ports");
    const auto &rawRoutes = source.at("routes");
    const auto &paths = geometry.at("paths");
    if (!rawPorts.is_array() || rawPorts.size() < 2 || rawPorts.size() > kMaxNetworkPorts ||
        !rawRoutes.is_array() || !paths.is_array() || rawRoutes.size() != paths.size() ||
        rawRoutes.empty() || rawRoutes.size() > kMaxNetworkRoutes) {
        fail("Invalid network ports or routes");
    }
    TurnoutLayout layout;
    for (const auto &raw : rawPorts) {
        if (raw.contains("altitude_plates")) {
            fail("Sloped network piece");
        }
        const auto &coords = raw.at("point");
        const RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
        layout.ports.push_back({raw.at("id").get<std::string>(),
                                {point, 0, raw.at("heading").get<unsigned>(), gauge}});
    }
    std::vector<std::string> used;
    std::vector<std::string> touched;
    for (std::size_t index = 0; index < rawRoutes.size(); ++index) {
        const auto &raw = rawRoutes.at(index);
        CatalogRoute route{raw.at("id").get<std::string>(), raw.at("from").get<std::string>(),
                           raw.at("to").get<std::string>(), raw.at("state").get<std::string>()};
        const auto &segments = paths.at(index);
        if (!segments.is_array() || segments.empty() || segments.size() > kMaxNetworkSegments) {
            fail("Invalid network path");
        }
        for (const auto &segment : segments) {
            const auto kind = segment.at(0).get<std::string>();
            const double size = segment.at(1).get<double>();
            if (!std::isfinite(size) || size <= 0.0 || size > 64.0) {
                fail("Invalid network segment");
            }
            if (kind == "line" && segment.size() == 2) {
                route.segments.push_back({RouteSegmentKind::Line, size, 0.0, 0});
                continue;
            }
            const auto steps = segment.at(2).get<int>();
            const auto turn = segment.at(3).get<int>();
            if (kind != "arc" || segment.size() != 4 || steps < 1 || steps > 8 ||
                (turn != 1 && turn != -1)) {
                fail("Invalid network segment");
            }
            route.segments.push_back(
                {RouteSegmentKind::Arc, size * steps * std::numbers::pi / 16.0, size, turn});
        }
        if (std::ranges::find(used, route.state) == used.end()) {
            used.push_back(route.state);
        }
        touched.push_back(route.from);
        touched.push_back(route.to);
        layout.routes.push_back(std::move(route));
    }
    for (const auto &port : layout.ports) {
        if (std::ranges::find(touched, port.id) == touched.end()) {
            fail("Network port without route");
        }
    }
    if (!turnout) {
        if (used != std::vector<std::string>{"always"} || layout.routes.size() < 2) {
            fail("Invalid network crossing routes");
        }
        return layout;
    }
    for (const auto &state : used) {
        if (std::ranges::find(kNetworkStates, state) == kNetworkStates.end()) {
            fail("Invalid network state");
        }
    }
    for (const auto state : kNetworkStates) {
        if (std::ranges::find(used, state) != used.end()) {
            layout.states.emplace_back(state);
        }
    }
    if (layout.states.size() < 2 || layout.states[0] != "straight" ||
        layout.states[1] != "diverging") {
        fail("Invalid network states");
    }
    const auto &lever = geometry.at("lever");
    layout.lever = {lever.at(0).get<double>(), lever.at(1).get<double>()};
    if (lever.size() != 2 || !bounded(layout.lever, kLocalLimit)) {
        fail("Invalid network lever");
    }
    layout.threePoses =
        std::ranges::find(layout.states, std::string{"diverging_right"}) != layout.states.end();
    return layout;
}

/**
 * @brief Remplit les tronçons de chaque route depuis « geometry » et vérifie leur arrivée.
 * @param piece Pièce dont les ports et routes ont déjà été lus et validés.
 * @param geometry Objet JSON « geometry » de la pièce.
 * @return Aucun (void).
 * @throws std::invalid_argument Si une route ne se referme pas sur son port d'arrivée.
 */
void completeRoutes(CatalogPiece &piece, const nlohmann::json &geometry) {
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
        const auto line = [](double length) {
            return RouteSegment{RouteSegmentKind::Line, length, 0.0, 0};
        };
        const auto arc = [&](double turn) {
            const double radius = geometry.at("radius").get<double>();
            const auto steps = geometry.at("angle_steps").get<unsigned>();
            return RouteSegment{RouteSegmentKind::Arc, radius * steps * step, radius,
                                static_cast<int>(turn)};
        };
        if (piece.family == "turnout") {
            // Tronçons déjà posés par turnoutLayout, comparés ci-dessous à leurs ports.
            if (route.segments.empty()) {
                fail("Turnout route without segments");
            }
        } else if (isNetworkGeometry(geometry)) {
            // Croisement en réseau (N6) : tronçons posés par networkLayout.
            if (route.segments.empty()) {
                fail("Network route without segments");
            }
        } else if (piece.family == "straight" || piece.family == "crossing" ||
                   piece.family == "level_crossing") {
            route.segments.clear();
            route.segments.push_back(line(geometry.at("length").get<double>()));
        } else if (route.from != "entry") {
            fail("Route must start at the entry port");
        } else {
            route.segments.clear();
            route.segments.push_back(arc(1.0));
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
void readLevelCrossing(CatalogPiece &piece, const nlohmann::json &source, std::uint32_t gauge) {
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

} // namespace

/**
 * @brief Décode un catalogue en mémoire en refusant les données dangereuses ou incohérentes.
 * @param text Contenu JSON UTF-8.
 * @return Catalogue valide et non vide.
 * @throws std::invalid_argument Si le contrat du catalogue n'est pas respecté.
 * @throws nlohmann::json::exception Si le JSON est mal formé ou qu'un champ a un mauvais type.
 */
RailCatalog parseRailCatalog(std::string_view text) {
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
        std::optional<TurnoutLayout> layout;
        // Pièce en réseau (N6) : aiguillage ou croisement dont chaque route est décrite.
        const bool network = (piece.family == "turnout" || piece.family == "crossing") &&
                             isNetworkGeometry(source.at("geometry"));
        // Section de dételage (N6.9) : réservée aux droits.
        if (piece.family != "straight" && source.at("geometry").contains("uncoupler")) {
            fail("Uncoupler outside a straight");
        }
        if (piece.family == "turnout") {
            piece.animatedModelPath = source.at("animated_model").get<std::string>();
            piece.divergingModelPath = source.at("diverging_model").get<std::string>();
            layout = network ? networkLayout(source, gauge, true)
                             : turnoutLayout(source.at("geometry"), gauge);
            const bool farPose = std::ranges::find(layout->states, std::string{"diverging_far"}) !=
                                 layout->states.end();
            // Poses supplémentaires : un modèle par état diverging_right ou diverging_far présent.
            if (layout->threePoses != source.contains("diverging_right_model") ||
                farPose != source.contains("diverging_far_model")) {
                fail("Invalid turnout pose models");
            }
            if (layout->threePoses) {
                piece.divergingRightModelPath =
                    source.at("diverging_right_model").get<std::string>();
            }
            if (farPose) {
                piece.divergingFarModelPath = source.at("diverging_far_model").get<std::string>();
            }
            for (const auto *extra :
                 {&piece.divergingRightModelPath, &piece.divergingFarModelPath}) {
                if (!extra->empty() &&
                    (!validCatalogPath(*extra, CatalogAssetKind::Model) ||
                     *extra == piece.modelPath || *extra == piece.animatedModelPath ||
                     *extra == piece.divergingModelPath)) {
                    fail("Invalid turnout pose models");
                }
            }
            if (farPose && piece.divergingFarModelPath == piece.divergingRightModelPath) {
                fail("Invalid turnout pose models");
            }
        } else if (source.contains("animated_model") || source.contains("diverging_model") ||
                   source.contains("diverging_right_model") ||
                   source.contains("diverging_far_model")) {
            fail("Unexpected animation assets for fixed rail");
        }
        if (network && piece.family == "crossing") {
            layout = networkLayout(source, gauge, false);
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
        const std::size_t portCount = layout ? layout->ports.size() : (crossing ? 4U : 2U);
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
        if (layout) {
            // Les ports d'un aiguillage ou d'un réseau sont exactement ceux de sa géométrie.
            for (std::size_t index = 0; index < piece.ports.size(); ++index) {
                const auto &expected = layout->ports[index];
                const auto &actual = piece.ports[index];
                if (actual.id != expected.id ||
                    actual.geometry.heading != expected.geometry.heading ||
                    std::hypot(actual.geometry.point.x - expected.geometry.point.x,
                               actual.geometry.point.z - expected.geometry.point.z) > 1e-8) {
                    fail("Catalog port differs from analytical geometry");
                }
            }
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
            if (piece.states != layout->states || piece.initialState != "straight" ||
                piece.mobileNodes.size() != 4) {
                fail("Invalid turnout states");
            }
        } else if (!piece.states.empty() || !piece.initialState.empty() ||
                   !piece.mobileNodes.empty()) {
            fail("Unexpected states for fixed rail");
        }
        const auto &rawRoutes = source.at("routes");
        const std::size_t routeCount = layout ? layout->routes.size() : (crossing ? 2U : 1U);
        if (!rawRoutes.is_array() || rawRoutes.size() != routeCount) {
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
            if (route.id.empty() || route.from == route.to ||
                findCatalogPort(piece, route.from) == nullptr ||
                findCatalogPort(piece, route.to) == nullptr ||
                (!turnout && route.state != "always")) {
                fail("Invalid route");
            }
            if (layout) {
                // Route décrite par la géométrie : même départ et même état, dans le même ordre ;
                // une arrivée erronée est refusée par completeRoutes (fin de route hors du port).
                const auto &expected = layout->routes[piece.routes.size()];
                if (route.id != expected.id || route.from != expected.from ||
                    route.state != expected.state || route.risePlates != 0) {
                    fail("Invalid route");
                }
                route.segments = expected.segments;
            }
            for (const auto &previous : piece.routes) {
                // Les deux routes permanentes d'un croisement partagent l'état always, les deux
                // voies directes d'une communication l'état straight.
                if (previous.id == route.id ||
                    (!crossing && !turnout && previous.state == route.state)) {
                    fail("Duplicate route");
                }
            }
            piece.routes.push_back(std::move(route));
        }
        // Les ports doivent suivre la trajectoire analytique du catalogue.
        const auto &geometry = source.at("geometry");
        if (crossing) {
            if (!network) {
                validateCrossing(piece, geometry);
            }
            completeRoutes(piece, geometry);
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        if (turnout) {
            piece.lever = layout->lever;
            completeRoutes(piece, geometry);
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        const auto &output = piece.ports.back().geometry;
        double expectedX = 0;
        double expectedZ = 0;
        unsigned expectedHeading = 0;
        if (piece.family == "straight") {
            const double length = geometry.at("length").get<double>();
            if (!std::isfinite(length) || length <= 0 || length > kLocalLimit ||
                piece.ports.back().id != "exit") {
                fail("Invalid straight geometry");
            }
            // Section de dételage (N6.9) : simple drapeau booléen, absent par défaut.
            if (geometry.contains("uncoupler")) {
                piece.uncoupler = geometry.at("uncoupler").get<bool>();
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
            if (piece.ports.back().id != "exit") {
                fail("Invalid curve exit");
            }
        }
        if (output.heading != expectedHeading ||
            std::hypot(output.point.x - expectedX, output.point.z - expectedZ) > 1e-8) {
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
