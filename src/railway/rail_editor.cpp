/**
 * @file rail_editor.cpp
 * @brief Valide les poses interactives avec ports libres et empreintes polygonales.
 */
#include "rail_editor.hpp"

#include "world/flat_board.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {

/**
 * @brief Distance maximale de l'aimantation fine de repli, en unités du monde.
 *
 * Elle mesure l'écart entre un port de la pièce à la pose demandée et un port libre ; elle ne
 * s'applique que si l'aimantation intelligente (kMagnetRadius autour du pointeur) n'a rien
 * trouvé de valide.
 */
constexpr double kSnapDistance{0.45};

/**
 * @brief Indique si un port figure dans une arête externe du graphe.
 * @param network Graphe reconstruit depuis la liste courante.
 * @param rail Instance propriétaire du port.
 * @param port Identifiant local du port dans sa définition.
 * @return Vrai si le port est déjà raccordé à une autre instance.
 */
bool externallyLinked(const tinytracks::railway::RailNetwork &network,
                      tinytracks::core::InstanceId rail, std::string_view port) {
    const auto matches = [rail, port](const tinytracks::railway::PortReference &reference) {
        return reference.rail == rail && reference.port == port;
    };
    return std::ranges::any_of(
        network.edges, [&matches](const tinytracks::railway::RailEdge &edge) {
            return edge.kind == tinytracks::railway::RailEdgeKind::External &&
                   (matches(edge.first) || matches(edge.second));
        });
}

/**
 * @brief Compare deux ensembles de ports absolus, sans tenir compte de leur ordre.
 * @param first Ports absolus d'une première variante.
 * @param second Ports absolus d'une seconde variante de la même pièce.
 * @return Vrai si chaque port de first a un homologue de même position et même tangente.
 */
bool samePorts(std::span<const tinytracks::railway::RailPort> first,
               std::span<const tinytracks::railway::RailPort> second) {
    if (first.size() != second.size()) {
        return false;
    }
    return std::ranges::all_of(first, [second](const tinytracks::railway::RailPort &port) {
        return std::ranges::any_of(second, [port](const tinytracks::railway::RailPort &other) {
            return other.heading == port.heading && other.level == port.level &&
                   std::hypot(other.point.x - port.point.x, other.point.z - port.point.z) <=
                       tinytracks::railway::kJoinTolerance;
        });
    });
}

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
 * @brief Calcule le centre approximatif (moyenne des sommets) de l'empreinte d'une pièce posée.
 * @param piece Définition contenant l'empreinte locale.
 * @param pose Pose valide de l'instance.
 * @return Centre X/Z en unités du monde ; le pivot si l'empreinte est vide.
 */
RailPoint footprintCenter(const CatalogPiece &piece, RailPose pose) {
    const auto polygon = worldPolygon(piece, pose);
    if (polygon.empty()) {
        return {static_cast<double>(pose.x) / kPoseScale, static_cast<double>(pose.z) / kPoseScale};
    }
    RailPoint sum;
    for (const auto point : polygon) {
        sum.x += point.x;
        sum.z += point.z;
    }
    const auto count = static_cast<double>(polygon.size());
    return {sum.x / count, sum.z / count};
}

/**
 * @brief Énumère les ports sans raccord externe situés dans un rayon autour d'un point.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste ; un port qui y figure dans une arête
 *        externe est considéré comme raccordé.
 * @param point Point X/Z du pointeur, en unités du monde.
 * @param radius Rayon de recherche en unités du monde.
 * @return Ports libres triés par distance croissante, puis par ordre de pose et de catalogue.
 */
std::vector<FreePort> findFreePorts(const RailCatalog &catalog, const PlacedRailList &rails,
                                    const RailNetwork &network, RailPoint point, double radius) {
    std::vector<FreePort> result;
    if (!bounded(point, kPoseLimit) || !std::isfinite(radius) || radius < 0.0) {
        return result;
    }
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        for (const auto &port : piece->ports) {
            const auto geometry = positionPort(port.geometry, rail.pose);
            if (!geometry) {
                continue;
            }
            const double distance =
                std::hypot(geometry->point.x - point.x, geometry->point.z - point.z);
            if (distance <= radius && !externallyLinked(network, rail.id, port.id)) {
                result.push_back({{rail.id, port.id}, *geometry, distance});
            }
        }
    }
    // Tri stable : à distance égale, l'ordre de pose puis celui du catalogue départagent.
    std::ranges::stable_sort(result, {}, &FreePort::distance);
    return result;
}

/**
 * @brief Énumère les raccords valides d'un type de pièce sur un port libre.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste.
 * @param type Identifiant du type de la pièce active.
 * @param target Port libre visé.
 * @return Variantes valides dans l'ordre du catalogue, éventuellement vide.
 */
std::vector<MagnetOption> magnetOptions(const RailCatalog &catalog, const PlacedRailList &rails,
                                        const RailNetwork &network, const core::TypeId &type,
                                        const FreePort &target) {
    std::vector<MagnetOption> result;
    std::vector<std::vector<RailPort>> accepted;
    const auto *piece = findPiece(catalog, type.value);
    if (piece == nullptr) {
        return result;
    }
    for (const auto &local : piece->ports) {
        const auto pose = snapRailPose(local.geometry, target.geometry);
        if (!pose) {
            continue;
        }
        const core::Vec3 pivot{static_cast<double>(pose->x) / kPoseScale, 0.0,
                               static_cast<double>(pose->z) / kPoseScale};
        if (!world::FlatBoard::contains(pivot)) {
            continue;
        }
        // Chaque port de la variante doit rencontrer au plus un port, lui-même encore libre :
        // sinon le graphe reconstruit après la pose serait ambigu.
        std::vector<RailPort> placedPorts;
        bool valid = true;
        for (const auto &own : piece->ports) {
            const auto absolute = positionPort(own.geometry, *pose);
            if (!absolute) {
                valid = false;
                break;
            }
            placedPorts.push_back(*absolute);
            unsigned meetings = 0;
            for (const auto &rail : rails.rails()) {
                const auto *existing = findPiece(catalog, rail.type.value);
                if (existing == nullptr) {
                    continue;
                }
                for (const auto &port : existing->ports) {
                    const auto other = positionPort(port.geometry, rail.pose);
                    if (!other || !portsMeet(*absolute, *other)) {
                        continue;
                    }
                    ++meetings;
                    valid = valid && !externallyLinked(network, rail.id, port.id);
                }
            }
            valid = valid && meetings <= 1;
        }
        // Une pièce symétrique (droit, croisement) donne plusieurs variantes identiques : une
        // seule est gardée pour que le défilement change toujours quelque chose de visible.
        if (!valid || std::ranges::any_of(accepted, [&placedPorts](const auto &ports) {
                return samePorts(placedPorts, ports);
            })) {
            continue;
        }
        // Les empreintes s'arrêtent avant les ports : une pièce raccordée ne chevauche pas sa
        // voisine. On teste donc toutes les pièces, ce qui écarte aussi une variante repliée sur
        // la pièce visée (un droit raccordé à rebours sur un aiguillage, par exemple).
        const auto polygon = worldPolygon(*piece, *pose);
        const bool overlapping =
            std::ranges::any_of(rails.rails(), [&catalog, &polygon](const PlacedRail &rail) {
                const auto *existing = findPiece(catalog, rail.type.value);
                return existing != nullptr && overlaps(polygon, worldPolygon(*existing, rail.pose));
            });
        if (overlapping) {
            continue;
        }
        accepted.push_back(std::move(placedPorts));
        result.push_back(
            {local.id, {*pose, target.reference.rail}, footprintCenter(*piece, *pose)});
    }
    return result;
}

/**
 * @brief Valide une pose et l'aimante au port libre compatible le plus proche.
 *
 * Repli de l'aimantation intelligente : voir la déclaration dans rail_editor.hpp.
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
