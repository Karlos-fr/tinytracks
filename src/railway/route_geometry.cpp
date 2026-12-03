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
 * @brief Construit un échantillon cohérent depuis une position, un angle et un profil vertical.
 * @param point Position horizontale.
 * @param angle Direction de déplacement en radians.
 * @param altitude Altitude de l'axe en plaques.
 * @param grade Pente dans le sens de parcours, en unités de monde par unité horizontale.
 * @return Échantillon avec angle normalisé, vecteur unitaire, hauteur et tangage associés.
 */
tinytracks::railway::RouteSample makeSample(tinytracks::railway::RailPoint point, double angle,
                                            double altitude, double grade) noexcept {
    const double normalized = normalizeAngle(angle);
    return {point,
            normalized,
            {std::sin(normalized), -std::cos(normalized)},
            altitude,
            tinytracks::railway::plateHeight(altitude),
            grade,
            std::atan(grade)};
}

} // namespace

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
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
 * @brief Calcule l'altitude d'une route selon son profil vertical.
 * @param route Route du catalogue avec ses tronçons, son altitude de départ et son dénivelé.
 * @param forward Distance horizontale depuis le port from, bornée à [0, longueur] par la fonction.
 * @return Altitude locale en plaques (relative à l'entrée de la pièce), fractionnaire en pente ;
 *         l'altitude de départ pour une route vide.
 */
double routeAltitude(const CatalogRoute &route, double forward) noexcept {
    const double length = routeLength(route);
    if (route.risePlates == 0 || !std::isfinite(length) || length <= 0 || !std::isfinite(forward)) {
        return route.startAltitude;
    }
    const double ratio = std::clamp(forward / length, 0.0, 1.0);
    switch (route.profile) {
    case VerticalProfile::Linear:
        break;
    }
    return route.startAltitude + route.risePlates * ratio;
}

/**
 * @brief Calcule la pente d'une route, de from vers to.
 * @param route Route du catalogue.
 * @return Dénivelé en unités de monde par unité horizontale, zéro pour une route vide ou plate.
 */
double routeGrade(const CatalogRoute &route) noexcept {
    const double length = routeLength(route);
    if (route.risePlates == 0 || !std::isfinite(length) || length <= 0) {
        return 0.0;
    }
    return plateHeight(route.risePlates) / length;
}

/**
 * @brief Échantillonne une route dans le repère local de sa pièce.
 * @param route Route du catalogue avec ses tronçons.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur] ;
 *        un dépassement inférieur à kRouteDistanceTolerance est ramené à la longueur.
 * @param direction Sens de parcours ; en sens inverse la direction et la pente sont opposées.
 * @return Position 3D locale et direction, ou refus si la distance est invalide ou la route vide.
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
    const double altitude = routeAltitude(route, remaining);
    const double grade = reverse ? -routeGrade(route) : routeGrade(route);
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
    return makeSample(frame.point, reverse ? frame.angle + std::numbers::pi : frame.angle, altitude,
                      grade);
}

/**
 * @brief Échantillonne une route dans le monde, selon la pose de l'instance.
 * @param route Route du catalogue avec ses tronçons.
 * @param pose Pose du pivot de l'instance qui porte la route.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur].
 * @param direction Sens de parcours.
 * @return Position 3D et direction en monde (altitude de la pose ajoutée au profil), ou refus si
 *         distance, route ou pose sont invalides.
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
    return makeSample(point, local->angle + pose.heading * (std::numbers::pi / 16.0),
                      pose.altitude + local->altitude, local->grade);
}

} // namespace tinytracks::railway
