/**
 * @file road.cpp
 * @brief Implémente la géométrie monde des routes : lampes des feux tricolores, centre, lisses et
 *        feux clignotants des passages à niveau.
 */
#include "railway/road.hpp"

#include "railway/altitude.hpp"

#include <array>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

namespace {

/**
 * @brief Place dans le monde un point local (X, Y, Z) d'une pièce posée.
 * @param local Point local, Y au-dessus du sol de la pièce.
 * @param pose Pose de l'instance.
 * @return Point monde.
 */
core::Vec3 placePoint(const std::array<double, 3> &local, RailPose pose) {
    const auto turned = rotateRailPoint({local[0], local[2]}, pose.heading);
    return {static_cast<double>(pose.x) / static_cast<double>(kPoseScale) + turned.x,
            plateHeight(static_cast<double>(pose.altitude)) + local[1],
            static_cast<double>(pose.z) / static_cast<double>(kPoseScale) + turned.z};
}

} // namespace

/**
 * @brief Situe le centre d'un passage à niveau posé.
 * @param piece Définition du passage à niveau.
 * @param pose Pose de l'instance.
 * @return Centre monde (X, Z), ou absence pour une autre pièce.
 */
std::optional<RailPoint> crossingCenter(const CatalogPiece &piece, RailPose pose) {
    if (!isLevelCrossing(piece) || piece.ports.size() < 2) {
        return std::nullopt;
    }
    const auto entry = positionPort(piece.ports[0].geometry, pose);
    const auto exit = positionPort(piece.ports[1].geometry, pose);
    if (!entry || !exit) {
        return std::nullopt;
    }
    return RailPoint{(entry->point.x + exit->point.x) / 2.0,
                     (entry->point.z + exit->point.z) / 2.0};
}

/**
 * @brief Positionne les lisses de barrière d'un passage à niveau posé.
 * @param piece Définition du passage à niveau.
 * @param pose Pose de l'instance.
 * @return Lisses dans l'ordre du catalogue ; vide pour une autre pièce.
 */
std::vector<PlacedBarrier> crossingBarriers(const CatalogPiece &piece, RailPose pose) {
    std::vector<PlacedBarrier> barriers;
    for (const auto &barrier : piece.barriers) {
        barriers.push_back({placePoint(barrier.pivot, pose),
                            (barrier.heading + pose.heading) % kHeadingCount, barrier.length});
    }
    return barriers;
}

/**
 * @brief Positionne les feux clignotants d'un passage à niveau posé.
 * @param piece Définition du passage à niveau.
 * @param pose Pose de l'instance.
 * @return Centres monde des feux, dans l'ordre du catalogue ; vide pour une autre pièce.
 */
std::vector<core::Vec3> crossingLights(const CatalogPiece &piece, RailPose pose) {
    std::vector<core::Vec3> lights;
    for (const auto &light : piece.warningLights) {
        lights.push_back(placePoint(light, pose));
    }
    return lights;
}

/**
 * @brief Calcule les lampes des feux tricolores d'une route posée.
 * @param piece Définition de la route.
 * @param pose Pose de l'instance (position, cap et altitude).
 * @return Lampes, tête par tête dans l'ordre du catalogue, rouge, orange puis vert ; vide pour
 *         une pièce sans feu.
 */
std::vector<RoadLamp> roadLamps(const CatalogPiece &piece, RailPose pose) {
    std::vector<RoadLamp> lamps;
    lamps.reserve(piece.trafficLights.size() * 3);
    const double originX = static_cast<double>(pose.x) / static_cast<double>(kPoseScale);
    const double originZ = static_cast<double>(pose.z) / static_cast<double>(kPoseScale);
    const double base = plateHeight(static_cast<double>(pose.altitude));
    for (const auto &head : piece.trafficLights) {
        for (std::size_t color = 0; color < head.lamps.size(); ++color) {
            const auto &lamp = head.lamps[color];
            const auto turned = rotateRailPoint({lamp[0], lamp[2]}, pose.heading);
            lamps.push_back(
                {{originX + turned.x, base + lamp[1], originZ + turned.z}, head.axis, color});
        }
    }
    return lamps;
}

} // namespace tinytracks::railway
