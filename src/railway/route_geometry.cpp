/**
 * @file route_geometry.cpp
 * @brief Implémente longueur, position et direction le long des routes du catalogue.
 */
#include "railway/route_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace {

/** @brief Tour complet en radians. */
constexpr double kFullTurn = 2.0 * std::numbers::pi;

/**
 * @brief Ramène un angle dans [0, 2 pi).
 * @param angle Angle en radians.
 * @return Angle équivalent dans [0, 2 pi).
 */
double normalizeAngle(double angle) noexcept {
    double result = std::fmod(angle, kFullTurn);
    if (result < 0) {
        result += kFullTurn;
    }
    // Un angle négatif infime peut arrondir à un tour complet.
    return result >= kFullTurn ? 0.0 : result;
}

/**
 * @brief Construit un échantillon cohérent depuis une position et un angle.
 * @param point Position horizontale.
 * @param angle Direction de déplacement en radians.
 * @return Échantillon avec angle normalisé et vecteur unitaire associé.
 */
tinytracks::railway::RouteSample makeSample(tinytracks::railway::RailPoint point,
                                            double angle) noexcept {
    const double normalized = normalizeAngle(angle);
    return {point, normalized, {std::sin(normalized), -std::cos(normalized)}};
}

} // namespace

/** @brief Géométrie de déplacement sur les routes internes des pièces de voie. */
namespace tinytracks::railway {

/**
 * @brief Calcule la longueur totale d'une route.
 * @param route Route du catalogue avec ses tronçons.
 * @return Somme des longueurs des tronçons en unités de monde, zéro sans tronçon.
 */
double routeLength(const CatalogRoute &route) noexcept {
    double total = 0.0;
    for (const auto &segment : route.segments) {
        total += segment.length;
    }
    return total;
}

/**
 * @brief Échantillonne une route dans le repère local de sa pièce.
 * @param route Route du catalogue avec ses tronçons.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur] ;
 *        un dépassement inférieur à kRouteDistanceTolerance est ramené à la longueur.
 * @param direction Sens de parcours ; en sens inverse la direction est opposée.
 * @return Position et direction, ou refus si la distance est invalide ou la route vide.
 */
std::expected<RouteSample, RouteSampleError> sampleRoute(const CatalogRoute &route, double distance,
                                                         TravelDirection direction) noexcept {
    const double length = routeLength(route);
    if (route.segments.empty() || !std::isfinite(length) || length <= 0) {
        return std::unexpected(RouteSampleError::InvalidRoute);
    }
    if (!std::isfinite(distance) || distance < 0 || distance > length + kRouteDistanceTolerance) {
        return std::unexpected(RouteSampleError::InvalidDistance);
    }
    // En sens inverse, on lit la route vers l'avant à la distance complémentaire.
    const bool reverse = direction == TravelDirection::Reverse;
    double remaining = std::min(reverse ? length - distance : distance, length);
    constexpr double kHeadingStep = std::numbers::pi / 16.0;
    RouteFrame frame{route.start, route.startHeading * kHeadingStep};
    for (std::size_t index = 0; index < route.segments.size(); ++index) {
        const auto &segment = route.segments[index];
        const bool last = index + 1 == route.segments.size();
        // Le dernier tronçon absorbe l'arrondi cumulé de la somme des longueurs.
        if (remaining <= segment.length || last) {
            frame = advanceFrame(frame, segment, std::min(remaining, segment.length));
            break;
        }
        frame = advanceFrame(frame, segment, segment.length);
        remaining -= segment.length;
    }
    return makeSample(frame.point, reverse ? frame.angle + std::numbers::pi : frame.angle);
}

/**
 * @brief Échantillonne une route dans le monde, selon la pose de l'instance.
 * @param route Route du catalogue avec ses tronçons.
 * @param pose Pose du pivot de l'instance qui porte la route.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur].
 * @param direction Sens de parcours.
 * @return Position et direction en monde, ou refus si distance, route ou pose sont invalides.
 */
std::expected<RouteSample, RouteSampleError> sampleRouteWorld(const CatalogRoute &route,
                                                              RailPose pose, double distance,
                                                              TravelDirection direction) noexcept {
    if (!validPose(pose)) {
        return std::unexpected(RouteSampleError::InvalidPose);
    }
    const auto local = sampleRoute(route, distance, direction);
    if (!local) {
        return local;
    }
    auto point = rotateRailPoint(local->point, pose.heading);
    point.x += static_cast<double>(pose.x) / kPoseScale;
    point.z += static_cast<double>(pose.z) / kPoseScale;
    // La rotation d'une pose est un cap entier : elle ajoute heading * pi / 16 à la direction.
    return makeSample(point, local->angle + pose.heading * (std::numbers::pi / 16.0));
}

} // namespace tinytracks::railway
