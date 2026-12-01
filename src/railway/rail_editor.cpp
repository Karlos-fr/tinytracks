/**
 * @file rail_editor.cpp
 * @brief Valide les poses interactives avec ports libres et empreintes polygonales.
 */
#include "rail_editor.hpp"

#include "world/flat_board.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {

/** @brief Distance maximale d'aimantation en unités du monde. */
constexpr double kSnapDistance{0.45};

/**
 * @brief Recherche une définition par identifiant.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant stable demandé.
 * @return Pointeur non propriétaire ou nullptr.
 */
const tinytracks::railway::CatalogPiece *findPiece(const tinytracks::railway::RailCatalog &catalog,
                                                   std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    return found == catalog.pieces.end() ? nullptr : &*found;
}

/**
 * @brief Transforme l'empreinte locale d'une pièce dans le monde.
 * @param piece Définition contenant un polygone local.
 * @param pose Pose valide de l'instance.
 * @return Sommets transformés dans leur ordre catalogue.
 */
std::vector<tinytracks::railway::RailPoint>
worldPolygon(const tinytracks::railway::CatalogPiece &piece, tinytracks::railway::RailPose pose) {
    std::vector<tinytracks::railway::RailPoint> result;
    result.reserve(piece.footprint.size());
    for (const auto point : piece.footprint) {
        auto transformed = tinytracks::railway::rotateRailPoint(point, pose.heading);
        transformed.x += static_cast<double>(pose.x) / tinytracks::railway::kPoseScale;
        transformed.z += static_cast<double>(pose.z) / tinytracks::railway::kPoseScale;
        result.push_back(transformed);
    }
    return result;
}

/**
 * @brief Teste l'appartenance à un polygone par parité des intersections.
 * @param polygon Polygone simple contenant au moins trois sommets.
 * @param point Point à tester.
 * @return Vrai pour un point intérieur ou sur un bord.
 */
bool contains(std::span<const tinytracks::railway::RailPoint> polygon,
              tinytracks::railway::RailPoint point) {
    bool inside = false;
    for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const auto a = polygon[i];
        const auto b = polygon[j];
        const double cross = (point.x - a.x) * (b.z - a.z) - (point.z - a.z) * (b.x - a.x);
        if (std::abs(cross) < 1e-9 && point.x >= std::min(a.x, b.x) - 1e-9 &&
            point.x <= std::max(a.x, b.x) + 1e-9 && point.z >= std::min(a.z, b.z) - 1e-9 &&
            point.z <= std::max(a.z, b.z) + 1e-9) {
            return true;
        }
        if ((a.z > point.z) != (b.z > point.z) &&
            point.x < (b.x - a.x) * (point.z - a.z) / (b.z - a.z) + a.x) {
            inside = !inside;
        }
    }
    return inside;
}

/**
 * @brief Détecte une superposition manifeste par segments croisés ou sommets contenus.
 * @param first Première empreinte simple.
 * @param second Seconde empreinte simple.
 * @return Vrai si les intérieurs se recouvrent.
 */
bool overlaps(std::span<const tinytracks::railway::RailPoint> first,
              std::span<const tinytracks::railway::RailPoint> second) {
    for (const auto point : first) {
        if (contains(second, point)) {
            return true;
        }
    }
    for (const auto point : second) {
        if (contains(first, point)) {
            return true;
        }
    }
    for (std::size_t a = 0; a < first.size(); ++a) {
        const auto p = first[a];
        const auto q = first[(a + 1) % first.size()];
        for (std::size_t b = 0; b < second.size(); ++b) {
            const auto r = second[b];
            const auto s = second[(b + 1) % second.size()];
            const auto cross = [](tinytracks::railway::RailPoint u,
                                  tinytracks::railway::RailPoint v) {
                return u.x * v.z - u.z * v.x;
            };
            const tinytracks::railway::RailPoint direction{q.x - p.x, q.z - p.z};
            const tinytracks::railway::RailPoint other{s.x - r.x, s.z - r.z};
            const double denominator = cross(direction, other);
            if (std::abs(denominator) < 1e-9) {
                continue;
            }
            const tinytracks::railway::RailPoint offset{r.x - p.x, r.z - p.z};
            const double t = cross(offset, other) / denominator;
            const double u = cross(offset, direction) / denominator;
            if (t > 1e-6 && t < 1.0 - 1e-6 && u > 1e-6 && u < 1.0 - 1e-6) {
                return true;
            }
        }
    }
    return false;
}

/**
 * @brief Indique si un port existant est déjà raccordé à une autre instance.
 * @param catalog Catalogue des définitions.
 * @param rails Liste actuelle.
 * @param owner Instance propriétaire du port.
 * @param port Port absolu testé.
 * @return Vrai si un autre port le rejoint exactement.
 */
bool occupied(const tinytracks::railway::RailCatalog &catalog,
              const tinytracks::railway::PlacedRailList &rails, tinytracks::core::InstanceId owner,
              tinytracks::railway::RailPort port) {
    for (const auto &other : rails.rails()) {
        if (other.id == owner) {
            continue;
        }
        const auto *piece = findPiece(catalog, other.type.value);
        if (piece == nullptr) {
            continue;
        }
        for (const auto &candidate : piece->ports) {
            const auto positioned =
                tinytracks::railway::positionPort(candidate.geometry, other.pose);
            if (positioned && tinytracks::railway::portsMeet(port, *positioned)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Valide une pose et l'aimante au port libre compatible le plus proche.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param type Identifiant du type à prévisualiser.
 * @param desired Pose libre demandée par le pointeur et la rotation courante.
 * @return Pose finale autorisée ou motif de refus.
 */
std::expected<PlacementCandidate, RailEditError> preparePlacement(const RailCatalog &catalog,
                                                                  const PlacedRailList &rails,
                                                                  const core::TypeId &type,
                                                                  RailPose desired) {
    const auto *piece = findPiece(catalog, type.value);
    if (piece == nullptr) {
        return std::unexpected(RailEditError::UnknownType);
    }
    const RailPoint pivot{static_cast<double>(desired.x) / kPoseScale,
                          static_cast<double>(desired.z) / kPoseScale};
    if (!validPose(desired) || !world::FlatBoard::contains({pivot.x, 0.0, pivot.z})) {
        return std::unexpected(RailEditError::InvalidPose);
    }
    std::optional<PlacementCandidate> best;
    double bestDistance = std::numeric_limits<double>::infinity();
    bool nearby = false;
    for (const auto &rail : rails.rails()) {
        const auto *existing = findPiece(catalog, rail.type.value);
        if (existing == nullptr) {
            continue;
        }
        for (const auto &targetLocal : existing->ports) {
            const auto target = positionPort(targetLocal.geometry, rail.pose);
            if (!target || occupied(catalog, rails, rail.id, *target)) {
                continue;
            }
            for (const auto &local : piece->ports) {
                const auto raw = positionPort(local.geometry, desired);
                if (!raw) {
                    continue;
                }
                const double distance =
                    std::hypot(raw->point.x - target->point.x, raw->point.z - target->point.z);
                if (distance > kSnapDistance) {
                    continue;
                }
                nearby = true;
                const auto snapped = snapRailPose(local.geometry, *target);
                if (snapped && snapped->heading == desired.heading && distance < bestDistance) {
                    best = PlacementCandidate{*snapped, rail.id};
                    bestDistance = distance;
                }
            }
        }
    }
    if (nearby && !best) {
        return std::unexpected(RailEditError::IncompatiblePort);
    }
    PlacementCandidate result = best.value_or(PlacementCandidate{desired, std::nullopt});
    const auto candidate = worldPolygon(*piece, result.pose);
    for (const auto &rail : rails.rails()) {
        if (result.snappedTo == rail.id) {
            continue;
        }
        const auto *existing = findPiece(catalog, rail.type.value);
        if (existing && overlaps(candidate, worldPolygon(*existing, rail.pose))) {
            return std::unexpected(RailEditError::Overlap);
        }
    }
    return result;
}

/**
 * @brief Recherche le dernier rail dont l'empreinte contient un point du plateau.
 * @param catalog Catalogue partagé contenant les empreintes locales.
 * @param rails Liste actuelle des rails posés.
 * @param point Point X/Z en unités du monde.
 * @return Identifiant de l'instance sélectionnée ou absence.
 */
std::optional<core::InstanceId> findRailAt(const RailCatalog &catalog, const PlacedRailList &rails,
                                           RailPoint point) {
    for (auto rail = rails.rails().rbegin(); rail != rails.rails().rend(); ++rail) {
        const auto *piece = findPiece(catalog, rail->type.value);
        if (piece && contains(worldPolygon(*piece, rail->pose), point)) {
            return rail->id;
        }
    }
    return std::nullopt;
}

} // namespace tinytracks::railway
