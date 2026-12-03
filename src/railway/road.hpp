/**
 * @file road.hpp
 * @brief Déclare la géométrie monde des routes (P8.A2) : position des lampes des feux tricolores
 *        d'un carrefour posé, centre, lisses et feux clignotants d'un passage à niveau posé.
 */
#pragma once

#include "core/geometry.hpp"
#include "railway/rail_catalog.hpp"

#include <cstddef>
#include <optional>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Lampe d'un feu tricolore positionnée dans le monde. */
struct RoadLamp {
    /** @brief Centre de la lampe en unités du monde, Y vers le haut. */
    core::Vec3 position;
    /** @brief Axe de circulation commandé par la tête du feu, 0 ou 1. */
    unsigned axis{};
    /** @brief Rang de la lampe dans sa tête : 0 rouge, 1 orange, 2 vert. */
    std::size_t color{};
};

/**
 * @brief Calcule les lampes des feux tricolores d'une route posée.
 * @param piece Définition de la route.
 * @param pose Pose de l'instance (position, cap et altitude).
 * @return Lampes, tête par tête dans l'ordre du catalogue, rouge, orange puis vert ; vide pour
 *         une pièce sans feu.
 */
[[nodiscard]] std::vector<RoadLamp> roadLamps(const CatalogPiece &piece, RailPose pose);

/** @brief Lisse de barrière d'un passage à niveau positionnée dans le monde. */
struct PlacedBarrier {
    /** @brief Axe de rotation au poteau, en unités du monde, Y vers le haut. */
    core::Vec3 pivot;
    /** @brief Direction monde de la lisse baissée, en pas de 11,25 degrés (0 vers -Z). */
    unsigned heading{};
    /** @brief Longueur de la lisse, en unités. */
    double length{};
};

/**
 * @brief Situe le centre d'un passage à niveau posé : milieu de sa voie ferrée, au croisement
 *        de la route.
 * @param piece Définition du passage à niveau.
 * @param pose Pose de l'instance.
 * @return Centre monde (X, Z), ou absence pour une autre pièce.
 */
[[nodiscard]] std::optional<RailPoint> crossingCenter(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Positionne les lisses de barrière d'un passage à niveau posé.
 * @param piece Définition du passage à niveau.
 * @param pose Pose de l'instance.
 * @return Lisses dans l'ordre du catalogue ; vide pour une autre pièce.
 */
[[nodiscard]] std::vector<PlacedBarrier> crossingBarriers(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Positionne les feux clignotants d'un passage à niveau posé.
 * @param piece Définition du passage à niveau.
 * @param pose Pose de l'instance.
 * @return Centres monde des feux, dans l'ordre du catalogue ; vide pour une autre pièce.
 */
[[nodiscard]] std::vector<core::Vec3> crossingLights(const CatalogPiece &piece, RailPose pose);

} // namespace tinytracks::railway
