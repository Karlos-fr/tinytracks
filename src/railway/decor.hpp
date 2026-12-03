/**
 * @file decor.hpp
 * @brief Déclare la géométrie monde des décors lumineux (P8.A1) : boîtier de guirlande visé par
 *        le pointeur et positions des ampoules d'un décor posé.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <optional>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Rayon de la zone de clic autour du boîtier de guirlande, en unités du monde. */
inline constexpr double kDecorSwitchPickRadius{0.3};

/**
 * @brief Positionne au sol le boîtier de guirlande d'un décor posé.
 * @param piece Définition du décor.
 * @param pose Pose de l'instance.
 * @return Centre monde du boîtier (X, Z), ou absence pour une pièce qui n'est pas un décor
 *         lumineux.
 */
[[nodiscard]] std::optional<RailPoint> decorSwitchPoint(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Recherche le boîtier de guirlande visé par un rayon de pointeur, chacun à la hauteur de
 *        son décor.
 * @param catalog Catalogue des pièces.
 * @param rails Pièces posées.
 * @param ray Rayon de visée du pointeur.
 * @param radius Rayon de la zone de clic autour de chaque boîtier, en unités du monde.
 * @return Décor visé, le plus proche ; absence si aucun boîtier n'est dans la zone.
 */
[[nodiscard]] std::optional<core::InstanceId> decorSwitchAlong(const RailCatalog &catalog,
                                                               const PlacedRailList &rails,
                                                               const core::Ray &ray, double radius);

/**
 * @brief Calcule les positions monde des ampoules d'un décor posé, dans l'ordre de la guirlande.
 * @param piece Définition du décor.
 * @param pose Pose de l'instance (position, cap et altitude).
 * @return Positions en unités du monde, Y vers le haut ; vide pour une pièce sans ampoule.
 */
[[nodiscard]] std::vector<core::Vec3> decorBulbPositions(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Calcule les positions monde des lumières de nuit d'un décor posé (P8.B2, lanterne).
 * @param piece Définition du décor.
 * @param pose Pose de l'instance (position, cap et altitude).
 * @return Positions en unités du monde, Y vers le haut ; vide pour un décor sans lumière de nuit.
 */
[[nodiscard]] std::vector<core::Vec3> decorNightLightPositions(const CatalogPiece &piece,
                                                               RailPose pose);

} // namespace tinytracks::railway
