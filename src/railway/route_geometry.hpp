/**
 * @file route_geometry.hpp
 * @brief Déclare le calcul de longueur, position et direction le long des routes du catalogue.
 */
#pragma once

#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>

/** @brief Géométrie de déplacement sur les routes internes des pièces de voie. */
namespace tinytracks::railway {

/** @brief Sens de parcours d'une route. */
enum class TravelDirection : std::uint8_t {
    /** @brief Du port from vers le port to, distance mesurée depuis from. */
    Forward,
    /** @brief Du port to vers le port from, distance mesurée depuis to. */
    Reverse,
};

/** @brief Motif de refus d'un échantillonnage de route. */
enum class RouteSampleError : std::uint8_t {
    /** @brief Distance négative, non finie ou supérieure à la longueur de la route. */
    InvalidDistance,
    /** @brief Route sans tronçon exploitable. */
    InvalidRoute,
    /** @brief Pose non représentable. */
    InvalidPose,
};

/** @brief Position et direction de déplacement en un point d'une route. */
struct RouteSample {
    /** @brief Position horizontale de l'axe de voie, en unités de monde. */
    RailPoint point;
    /** @brief Direction de déplacement en radians, horaire depuis -Z, dans [0, 2 pi). */
    double angle{};
    /** @brief Vecteur unitaire de déplacement, (sin angle, -cos angle). */
    RailPoint direction;
};

/** @brief Dépassement toléré de la distance sur la longueur de la route, ramené à la longueur. */
inline constexpr double kRouteDistanceTolerance = 1e-9;

/**
 * @brief Calcule la longueur totale d'une route.
 * @param route Route du catalogue avec ses tronçons.
 * @return Somme des longueurs des tronçons en unités de monde, zéro sans tronçon.
 */
[[nodiscard]] double routeLength(const CatalogRoute &route) noexcept;

/**
 * @brief Échantillonne une route dans le repère local de sa pièce.
 * @param route Route du catalogue avec ses tronçons.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur] ;
 *        un dépassement inférieur à kRouteDistanceTolerance est ramené à la longueur.
 * @param direction Sens de parcours ; en sens inverse la direction est opposée.
 * @return Position et direction, ou refus si la distance est invalide ou la route vide.
 */
[[nodiscard]] std::expected<RouteSample, RouteSampleError>
sampleRoute(const CatalogRoute &route, double distance, TravelDirection direction) noexcept;

/**
 * @brief Échantillonne une route dans le monde, selon la pose de l'instance.
 * @param route Route du catalogue avec ses tronçons.
 * @param pose Pose du pivot de l'instance qui porte la route.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur].
 * @param direction Sens de parcours.
 * @return Position et direction en monde, ou refus si distance, route ou pose sont invalides.
 */
[[nodiscard]] std::expected<RouteSample, RouteSampleError>
sampleRouteWorld(const CatalogRoute &route, RailPose pose, double distance,
                 TravelDirection direction) noexcept;

} // namespace tinytracks::railway
