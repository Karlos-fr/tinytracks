/**
 * @file route_geometry_test.cpp
 * @brief Recette sans GPU des positions, directions et longueurs le long des routes du kit R40.
 */
#include "railway/rail_catalog.hpp"
#include "railway/route_geometry.hpp"
#include "require_value.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using tinytracks::railway::RailPoint;
using tinytracks::railway::RouteSampleError;
using tinytracks::railway::TravelDirection;
using tinytracks::testing::requireValue;

/** @brief Tolérance locale, sans quantification de pose. */
constexpr double kLocalTolerance{1e-9};
/** @brief Tolérance en monde, supérieure à la quantification des poses au millionième. */
constexpr double kWorldTolerance{1e-5};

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
 * @brief Compare deux points à une tolérance près.
 * @param first Premier point.
 * @param second Second point.
 * @param tolerance Distance maximale admise.
 * @return Vrai si les points sont proches.
 */
bool near(RailPoint first, RailPoint second, double tolerance) {
    return std::hypot(first.x - second.x, first.z - second.z) <= tolerance;
}

/**
 * @brief Direction unitaire d'un cap, (sin, -cos) de cap * pi / 16.
 * @param heading Cap en pas de 11,25 degrés, quelconque modulo 32.
 * @return Vecteur unitaire X/Z.
 */
RailPoint headingVector(unsigned heading) {
    const double angle = (heading % 32U) * (std::numbers::pi / 16.0);
    return {std::sin(angle), -std::cos(angle)};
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
 * @brief Recherche une route d'une pièce par identifiant.
 * @param definition Pièce du catalogue.
 * @param id Identifiant de la route.
 * @return Référence à la route trouvée.
 */
const tinytracks::railway::CatalogRoute &route(const tinytracks::railway::CatalogPiece &definition,
                                               std::string_view id) {
    const auto found =
        std::ranges::find(definition.routes, id, &tinytracks::railway::CatalogRoute::id);
    if (found == definition.routes.end()) {
        throw std::runtime_error("route missing");
    }
    return *found;
}

/**
 * @brief Vérifie départ, arrivée et directions de chaque route, dans les deux sens.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkRoutesMeetPorts(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::railway;
    for (const auto &definition : catalog.pieces) {
        for (const auto &path : definition.routes) {
            const auto &from = findCatalogPort(definition, path.from)->geometry;
            const auto &to = findCatalogPort(definition, path.to)->geometry;
            const double length = routeLength(path);
            require(length > 0, "empty route");
            // La direction de déplacement est opposée à la tangente sortante du port de départ.
            const auto start =
                requireValue(sampleRoute(path, 0, TravelDirection::Forward), "start");
            require(near(start.point, from.point, kLocalTolerance), "route start off its port");
            require(near(start.direction, headingVector(from.heading + 16), kLocalTolerance),
                    "route start direction");
            const auto end =
                requireValue(sampleRoute(path, length, TravelDirection::Forward), "end");
            require(near(end.point, to.point, kLocalTolerance), "route end off its port");
            require(near(end.direction, headingVector(to.heading), kLocalTolerance),
                    "route end direction");
            const auto backStart =
                requireValue(sampleRoute(path, 0, TravelDirection::Reverse), "reverse start");
            require(near(backStart.point, to.point, kLocalTolerance), "reverse start off port");
            require(near(backStart.direction, headingVector(to.heading + 16), kLocalTolerance),
                    "reverse start direction");
            const auto backEnd =
                requireValue(sampleRoute(path, length, TravelDirection::Reverse), "reverse end");
            require(near(backEnd.point, from.point, kLocalTolerance), "reverse end off port");
            require(near(backEnd.direction, headingVector(from.heading), kLocalTolerance),
                    "reverse end direction");
        }
    }
}

/**
 * @brief Vérifie les longueurs analytiques de toutes les routes du kit.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkLengths(const tinytracks::railway::RailCatalog &catalog) {
    using tinytracks::railway::routeLength;
    constexpr double kArc = 5.0 * std::numbers::pi / 8.0;
    constexpr double kLead = 0.3;
    constexpr double kTail = 1.9337833292163826;
    const auto equal = [](double a, double b) { return std::abs(a - b) < kLocalTolerance; };
    require(equal(routeLength(route(piece(catalog, "rail.straight"), "main")), 2.0),
            "straight length");
    require(equal(routeLength(route(piece(catalog, "rail.curve_r40"), "main")), kArc),
            "curve length");
    for (const auto id : {"rail.turnout_r40_left", "rail.turnout_r40_right"}) {
        require(equal(routeLength(route(piece(catalog, id), "main")), 4.0), "turnout main length");
        require(equal(routeLength(route(piece(catalog, id), "branch")), kLead + kArc + kTail),
                "turnout branch length");
    }
    const auto &crossing = piece(catalog, "rail.crossing_90");
    require(equal(routeLength(route(crossing, "main")), 2.0) &&
                equal(routeLength(route(crossing, "cross")), 2.0),
            "crossing lengths");
}

/**
 * @brief Pose seize courbes en cercle et vérifie la continuité en monde à chaque raccord.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkClosedCircle(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto &curve = piece(catalog, "rail.curve_r40");
    const auto &path = route(curve, "main");
    const double length = railway::routeLength(path);
    std::vector<railway::RailPose> poses;
    auto pose = requireValue(railway::makeRailPose({-30.0, 0.0}, 0, 0), "circle start");
    for (int index = 0; index < 16; ++index) {
        poses.push_back(pose);
        const auto output =
            requireValue(railway::positionPort(curve.ports[1].geometry, pose), "curve output");
        pose = requireValue(railway::snapRailPose(curve.ports[0].geometry, output), "next curve");
    }
    double total = 0;
    for (std::size_t index = 0; index < poses.size(); ++index) {
        const auto &next = poses[(index + 1) % poses.size()];
        const auto end = requireValue(
            railway::sampleRouteWorld(path, poses[index], length, TravelDirection::Forward), "end");
        const auto start = requireValue(
            railway::sampleRouteWorld(path, next, 0, TravelDirection::Forward), "next start");
        require(near(end.point, start.point, kWorldTolerance), "circle position discontinuity");
        require(near(end.direction, start.direction, kWorldTolerance),
                "circle direction discontinuity");
        total += length;
    }
    require(std::abs(total - 2.0 * std::numbers::pi * 5.0) < kLocalTolerance,
            "circle length differs from 2 pi r");
}

/**
 * @brief Vérifie que l'échantillon inverse à d est l'échantillon direct à longueur - d, retourné.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkReverse(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::railway;
    const std::array<const CatalogRoute *, 5> routes{
        &route(piece(catalog, "rail.straight"), "main"),
        &route(piece(catalog, "rail.curve_r40"), "main"),
        &route(piece(catalog, "rail.turnout_r40_left"), "branch"),
        &route(piece(catalog, "rail.turnout_r40_right"), "branch"),
        &route(piece(catalog, "rail.crossing_90"), "cross")};
    for (const auto *path : routes) {
        const double length = routeLength(*path);
        for (const double fraction : {0.0, 0.1, 0.25, 0.5, 0.77, 1.0}) {
            const double distance = fraction * length;
            const auto reverse =
                requireValue(sampleRoute(*path, distance, TravelDirection::Reverse), "reverse");
            const auto forward = requireValue(
                sampleRoute(*path, length - distance, TravelDirection::Forward), "forward");
            require(near(reverse.point, forward.point, kLocalTolerance), "reverse position");
            require(near(reverse.direction, {-forward.direction.x, -forward.direction.z},
                         kLocalTolerance),
                    "reverse direction");
        }
    }
}

/**
 * @brief Vérifie le point milieu de la courbe et le côté de la branche gauche.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkArcShape(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::railway;
    const auto &curve = route(piece(catalog, "rail.curve_r40"), "main");
    const auto middle = requireValue(
        sampleRoute(curve, routeLength(curve) / 2, TravelDirection::Forward), "curve middle");
    // La courbe tourne vers +X : son centre est en (5, 0).
    require(std::abs(std::hypot(middle.point.x - 5.0, middle.point.z) - 5.0) < kLocalTolerance,
            "curve middle is not on the radius-5 circle");
    require(
        near(middle.point,
             {5.0 * (1 - std::cos(std::numbers::pi / 16)), -5.0 * std::sin(std::numbers::pi / 16)},
             kLocalTolerance),
        "curve middle position");
    // Au point milieu, la direction est tournée de la moitié de l'angle total (1 pas).
    require(near(middle.direction, headingVector(1), kLocalTolerance), "curve middle direction");
    const auto &left = route(piece(catalog, "rail.turnout_r40_left"), "branch");
    const auto &right = route(piece(catalog, "rail.turnout_r40_right"), "branch");
    // Au tiers de la branche, après la droite d'entrée, la déviation est du bon côté.
    const auto leftSample = requireValue(sampleRoute(left, 1.0, TravelDirection::Forward), "left");
    const auto rightSample =
        requireValue(sampleRoute(right, 1.0, TravelDirection::Forward), "right");
    require(leftSample.point.x < 0 && rightSample.point.x > 0 &&
                std::abs(leftSample.point.x + rightSample.point.x) < kLocalTolerance &&
                std::abs(leftSample.point.z - rightSample.point.z) < kLocalTolerance,
            "branches are not mirrored");
}

/**
 * @brief Vérifie le contrat des cas invalides : distance, route vide et pose.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkInvalidCases(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::railway;
    const auto &path = route(piece(catalog, "rail.straight"), "main");
    const auto expectError = [&](double distance, RouteSampleError error, const char *message) {
        for (const auto direction : {TravelDirection::Forward, TravelDirection::Reverse}) {
            const auto result = sampleRoute(path, distance, direction);
            require(!result && result.error() == error, message);
        }
    };
    constexpr auto kInvalid = RouteSampleError::InvalidDistance;
    expectError(-0.001, kInvalid, "negative distance accepted");
    expectError(std::numeric_limits<double>::quiet_NaN(), kInvalid, "NaN distance accepted");
    expectError(std::numeric_limits<double>::infinity(), kInvalid, "infinite distance accepted");
    expectError(2.001, kInvalid, "distance beyond the end accepted");
    // Un dépassement d'arrondi infime est ramené à l'extrémité.
    const auto clamped = requireValue(sampleRoute(path, 2.0 + 1e-12, TravelDirection::Forward),
                                      "rounding overshoot");
    require(near(clamped.point, {0.0, -2.0}, kLocalTolerance), "overshoot not clamped");
    const CatalogRoute empty;
    const auto none = sampleRoute(empty, 0, TravelDirection::Forward);
    require(!none && none.error() == RouteSampleError::InvalidRoute, "empty route accepted");
    const auto badPose =
        sampleRouteWorld(path, RailPose{0, 0, 0, 32}, 1.0, TravelDirection::Forward);
    require(!badPose && badPose.error() == RouteSampleError::InvalidPose, "invalid pose accepted");
    const auto badWorld =
        sampleRouteWorld(path, RailPose{0, 0, 0, 0}, -1.0, TravelDirection::Forward);
    require(!badWorld && badWorld.error() == RouteSampleError::InvalidDistance,
            "negative world distance accepted");
}

/**
 * @brief Vérifie une rotation cardinale exacte et un cap oblique en monde.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkWorldPose(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::railway;
    const auto &path = route(piece(catalog, "rail.straight"), "main");
    // Cap 8 : le droit part de (10, 5) vers +X.
    const auto pose = requireValue(makeRailPose({10.0, 5.0}, 0, 8), "pose");
    const auto sample =
        requireValue(sampleRouteWorld(path, pose, 1.5, TravelDirection::Forward), "world");
    require(near(sample.point, {11.5, 5.0}, kLocalTolerance), "world position");
    require(near(sample.direction, {1.0, 0.0}, kLocalTolerance), "world direction");
    require(std::abs(sample.angle - std::numbers::pi / 2) < kLocalTolerance, "world angle");
}

/**
 * @brief Vérifie que le parseur refuse une route qui ne tombe plus sur son port d'arrivée.
 * @param source Contenu du catalogue réel.
 * @return Aucun (void).
 */
void checkParserRejectsBrokenRoute(const std::string &source) {
    auto json = nlohmann::json::parse(source);
    json["pieces"][2]["routes"][1]["to"] = "straight";
    try {
        static_cast<void>(tinytracks::railway::parseRailCatalog(json.dump()));
    } catch (const std::invalid_argument &error) {
        require(std::string_view{error.what()}.starts_with("Route end"),
                "route mismatch rejected for another reason");
        return;
    }
    throw std::runtime_error("route ending on the wrong port accepted");
}

} // namespace

/**
 * @brief Charge le catalogue réel et exécute toutes les vérifications de géométrie de route.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si toutes les propriétés sont vérifiées.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkRoutesMeetPorts(catalog);
        checkLengths(catalog);
        checkClosedCircle(catalog);
        checkReverse(catalog);
        checkArcShape(catalog);
        checkInvalidCases(catalog);
        checkWorldPose(catalog);
        checkParserRejectsBrokenRoute(source);
        std::cout << "Route geometry: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
