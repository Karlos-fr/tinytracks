/**
 * @file decor.cpp
 * @brief Implémente la géométrie monde des décors lumineux : boîtier de guirlande et ampoules.
 */
#include "railway/decor.hpp"

#include "railway/altitude.hpp"

#include <algorithm>
#include <cmath>

namespace {

/**
 * @brief Recherche une définition par identifiant.
 * @param catalog Catalogue des pièces.
 * @param id Identifiant stable du type.
 * @return Pointeur non propriétaire, ou nullptr si le type est absent.
 */
const tinytracks::railway::CatalogPiece *findPiece(const tinytracks::railway::RailCatalog &catalog,
                                                   std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    return found == catalog.pieces.end() ? nullptr : &*found;
}

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Positionne au sol le boîtier de guirlande d'un décor posé.
 * @param piece Définition du décor.
 * @param pose Pose de l'instance.
 * @return Centre monde du boîtier (X, Z), ou absence pour une pièce qui n'est pas un décor
 *         lumineux.
 */
std::optional<RailPoint> decorSwitchPoint(const CatalogPiece &piece, RailPose pose) {
    if (!isDecor(piece) || piece.bulbs.empty()) {
        return std::nullopt;
    }
    const auto port = positionPort(RailPort{piece.lever, 0, 0, kRailGauge}, pose);
    if (!port) {
        return std::nullopt;
    }
    return port->point;
}

/**
 * @brief Recherche le boîtier de guirlande visé par un rayon de pointeur.
 * @param catalog Catalogue des pièces.
 * @param rails Pièces posées.
 * @param ray Rayon de visée du pointeur.
 * @param radius Rayon de la zone de clic autour de chaque boîtier, en unités du monde.
 * @return Décor visé, le plus proche ; absence si aucun boîtier n'est dans la zone.
 */
std::optional<core::InstanceId> decorSwitchAlong(const RailCatalog &catalog,
                                                 const PlacedRailList &rails, const core::Ray &ray,
                                                 double radius) {
    if (!std::isfinite(radius) || radius <= 0.0) {
        return std::nullopt;
    }
    std::optional<core::InstanceId> best;
    double bestDistance = radius;
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        const auto box = decorSwitchPoint(*piece, rail.pose);
        // Le boîtier est posé au sol de son décor : le rayon est coupé à cette hauteur.
        const auto aimed =
            core::pointAtHeight(ray, plateHeight(static_cast<double>(rail.pose.altitude)));
        if (!box || !aimed) {
            continue;
        }
        const double distance = std::hypot(box->x - aimed->x, box->z - aimed->z);
        if (distance <= bestDistance) {
            best = rail.id;
            bestDistance = distance;
        }
    }
    return best;
}

/**
 * @brief Calcule les positions monde des ampoules d'un décor posé.
 * @param piece Définition du décor.
 * @param pose Pose de l'instance (position, cap et altitude).
 * @return Positions en unités du monde, Y vers le haut ; vide pour une pièce sans ampoule.
 */
std::vector<core::Vec3> decorBulbPositions(const CatalogPiece &piece, RailPose pose) {
    std::vector<core::Vec3> positions;
    positions.reserve(piece.bulbs.size());
    const double originX = static_cast<double>(pose.x) / static_cast<double>(kPoseScale);
    const double originZ = static_cast<double>(pose.z) / static_cast<double>(kPoseScale);
    const double base = plateHeight(static_cast<double>(pose.altitude));
    for (const auto &bulb : piece.bulbs) {
        const auto turned = rotateRailPoint({bulb[0], bulb[2]}, pose.heading);
        positions.push_back({originX + turned.x, base + bulb[1], originZ + turned.z});
    }
    return positions;
}

/**
 * @brief Calcule les positions monde des lumières de nuit d'un décor posé.
 * @param piece Définition du décor.
 * @param pose Pose de l'instance (position, cap et altitude).
 * @return Positions en unités du monde, Y vers le haut ; vide sans lumière de nuit.
 */
std::vector<core::Vec3> decorNightLightPositions(const CatalogPiece &piece, RailPose pose) {
    std::vector<core::Vec3> positions;
    const double originX = static_cast<double>(pose.x) / static_cast<double>(kPoseScale);
    const double originZ = static_cast<double>(pose.z) / static_cast<double>(kPoseScale);
    const double base = plateHeight(static_cast<double>(pose.altitude));
    for (const auto &light : piece.nightLights) {
        const auto turned = rotateRailPoint({light[0], light[2]}, pose.heading);
        positions.push_back({originX + turned.x, base + light[1], originZ + turned.z});
    }
    return positions;
}

} // namespace tinytracks::railway
