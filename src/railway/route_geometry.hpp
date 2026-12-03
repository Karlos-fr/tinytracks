/**
 * @file route_geometry.hpp
 * @brief Déclare le calcul de longueur, position et direction le long des routes du catalogue.
 */
#pragma once

#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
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

/**
 * @brief Position 3D et direction de déplacement en un point d'une route.
 *
 * Les distances le long d'une route sont mesurées sur sa projection horizontale : une pente ne
 * change ni la longueur parcourue ni la vitesse du train, exprimées en unités horizontales.
 */
struct RouteSample {
    /** @brief Position horizontale de l'axe de voie, en unités de monde. */
    RailPoint point;
    /** @brief Direction de déplacement horizontale en radians, horaire depuis -Z, dans [0, 2 pi). */
    double angle{};
    /** @brief Vecteur unitaire horizontal de déplacement, (sin angle, -cos angle). */
    RailPoint direction;
    /**
     * @brief Altitude logique de l'axe en plaques, fractionnaire le long d'une pente : relative à
     *        l'entrée de la pièce en local, absolue en monde.
     */
    double altitude{};
    /** @brief Hauteur Y de l'axe (dessous des traverses), en unités de monde. */
    double y{};
    /**
     * @brief Pente dans le sens de parcours : dY par unité horizontale parcourue, positive en
     *        montée ; la tangente 3D non normalisée est (direction.x, grade, direction.z).
     */
    double grade{};
    /** @brief Angle de tangage en radians, atan(grade), positif quand la voie monte. */
    double pitch{};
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
 * @brief Calcule l'altitude d'une route selon son profil vertical.
 * @param route Route du catalogue avec ses tronçons, son altitude de départ et son dénivelé.
 * @param forward Distance horizontale depuis le port from, bornée à [0, longueur] par la fonction.
 * @return Altitude locale en plaques (relative à l'entrée de la pièce), fractionnaire en pente ;
 *         l'altitude de départ pour une route vide.
 */
[[nodiscard]] double routeAltitude(const CatalogRoute &route, double forward) noexcept;

/**
 * @brief Calcule la pente d'une route, de from vers to.
 * @param route Route du catalogue.
 * @return Dénivelé en unités de monde par unité horizontale, zéro pour une route vide ou plate.
 */
[[nodiscard]] double routeGrade(const CatalogRoute &route) noexcept;

/**
 * @brief Échantillonne une route dans le repère local de sa pièce.
 * @param route Route du catalogue avec ses tronçons.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur] ;
 *        un dépassement inférieur à kRouteDistanceTolerance est ramené à la longueur.
 * @param direction Sens de parcours ; en sens inverse la direction et la pente sont opposées.
 * @return Position 3D locale et direction, ou refus si la distance est invalide ou la route vide.
 */
[[nodiscard]] std::expected<RouteSample, RouteSampleError>
sampleRoute(const CatalogRoute &route, double distance, TravelDirection direction) noexcept;

/**
 * @brief Échantillonne une route dans le monde, selon la pose de l'instance.
 * @param route Route du catalogue avec ses tronçons.
 * @param pose Pose du pivot de l'instance qui porte la route.
 * @param distance Distance parcourue depuis le départ du sens choisi, dans [0, longueur].
 * @param direction Sens de parcours.
 * @return Position 3D et direction en monde (altitude de la pose ajoutée au profil), ou refus si
 *         distance, route ou pose sont invalides.
 */
[[nodiscard]] std::expected<RouteSample, RouteSampleError>
sampleRouteWorld(const CatalogRoute &route, RailPose pose, double distance,
                 TravelDirection direction) noexcept;

} // namespace tinytracks::railway
