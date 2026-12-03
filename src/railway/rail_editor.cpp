/**
 * @file rail_editor.cpp
 * @brief Valide les poses interactives avec ports libres et empreintes polygonales.
 */
#include "rail_editor.hpp"

#include "railway/bridges.hpp"
#include "railway/route_geometry.hpp"
#include "railway/supports.hpp"
#include "world/flat_board.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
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
 * @return Vrai si chaque port de first a un homologue de même position, tangente et altitude.
 */
bool samePorts(std::span<const tinytracks::railway::RailPort> first,
               std::span<const tinytracks::railway::RailPort> second) {
    if (first.size() != second.size()) {
        return false;
    }
    return std::ranges::all_of(first, [second](const tinytracks::railway::RailPort &port) {
        return std::ranges::any_of(second, [port](const tinytracks::railway::RailPort &other) {
            return other.heading == port.heading && other.altitude == port.altitude &&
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

/**
 * @brief Distance horizontale autour de l'axe d'une route en deçà de laquelle un échantillon est
 *        réputé sous ou sur une autre empreinte, en unités du monde : demi-largeur conservatrice
 *        des empreintes du catalogue (0,5 pour un droit, un peu plus en courbe).
 */
constexpr double kStackProbeMargin{0.6};

/** @brief Pas horizontal maximal d'échantillonnage des routes en pente, en unités du monde. */
constexpr double kStackProbeStep{0.05};

/** @brief Tolérance de comparaison des séparations verticales, en plaques. */
constexpr double kStackTolerance{1e-9};

/** @brief Intervalle d'altitudes absolues d'une pièce, en plaques éventuellement fractionnaires. */
struct AltitudeRange {
    /** @brief Altitude minimale. */
    double min{std::numeric_limits<double>::infinity()};
    /** @brief Altitude maximale. */
    double max{-std::numeric_limits<double>::infinity()};
};

/**
 * @brief Indique si toutes les routes et tous les ports d'une pièce sont à l'altitude de son
 *        entrée.
 * @param piece Définition validée.
 * @return Vrai pour une pièce plate, dont toute la voie est à l'altitude de sa pose.
 */
bool flatPiece(const tinytracks::railway::CatalogPiece &piece) noexcept {
    return std::ranges::all_of(piece.ports,
                               [](const tinytracks::railway::CatalogPort &port) {
                                   return port.geometry.altitude == 0;
                               }) &&
           std::ranges::all_of(piece.routes, [](const tinytracks::railway::CatalogRoute &route) {
               return route.risePlates == 0;
           });
}

/**
 * @brief Indique si tous les ports d'une pièce restent représentables à une pose.
 * @param piece Définition validée.
 * @param pose Pose étudiée.
 * @return Faux si la pose est invalide, si un port passerait sous le plateau ou au-dessus du
 *         dernier étage autorisé, ou pour une route ou un passage à niveau (P8.A2)
 *         hors du sol.
 */
bool posable(const tinytracks::railway::CatalogPiece &piece, tinytracks::railway::RailPose pose) {
    return tinytracks::railway::validPose(pose) &&
           (!tinytracks::railway::groundOnly(piece) || pose.altitude == 0) &&
           std::ranges::all_of(piece.ports, [pose](const tinytracks::railway::CatalogPort &port) {
               return tinytracks::railway::positionPort(port.geometry, pose).has_value();
           });
}

/**
 * @brief Calcule la distance horizontale d'un point à un polygone.
 * @param polygon Polygone simple d'au moins trois sommets.
 * @param point Point testé.
 * @return Zéro pour un point intérieur ou sur un bord, sinon distance au bord le plus proche.
 */
double polygonDistance(std::span<const tinytracks::railway::RailPoint> polygon,
                       tinytracks::railway::RailPoint point);

/**
 * @brief Calcule l'intervalle d'altitudes d'une pièce au voisinage d'une autre empreinte.
 *
 * Une pièce plate est entièrement à l'altitude de sa pose. Pour une pièce en pente, chaque route
 * est échantillonnée tous les kStackProbeStep au plus ; seuls les échantillons situés à moins de
 * kStackProbeMargin de l'autre empreinte comptent, ce qui donne l'altitude réelle de la voie
 * au-dessus ou au-dessous de la zone de chevauchement. Sans échantillon retenu, toute la pièce
 * compte (repli conservateur).
 * @param piece Définition validée.
 * @param pose Pose valide de l'instance.
 * @param other Empreinte monde de l'autre pièce.
 * @return Intervalle d'altitudes absolues en plaques.
 */
AltitudeRange altitudeNear(const tinytracks::railway::CatalogPiece &piece,
                           tinytracks::railway::RailPose pose,
                           std::span<const tinytracks::railway::RailPoint> other) {
    using namespace tinytracks::railway;
    if (flatPiece(piece)) {
        return {static_cast<double>(pose.altitude), static_cast<double>(pose.altitude)};
    }
    AltitudeRange nearby;
    AltitudeRange whole;
    for (const auto &route : piece.routes) {
        const double length = routeLength(route);
        const auto count =
            std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(length / kStackProbeStep)));
        for (std::size_t index = 0; index <= count; ++index) {
            const double distance =
                length * static_cast<double>(index) / static_cast<double>(count);
            const auto sample = sampleRouteWorld(route, pose, distance, TravelDirection::Forward);
            if (!sample) {
                continue;
            }
            whole.min = std::min(whole.min, sample->altitude);
            whole.max = std::max(whole.max, sample->altitude);
            if (polygonDistance(other, sample->point) <= kStackProbeMargin) {
                nearby.min = std::min(nearby.min, sample->altitude);
                nearby.max = std::max(nearby.max, sample->altitude);
            }
        }
    }
    if (nearby.min <= nearby.max) {
        return nearby;
    }
    if (whole.min <= whole.max) {
        return whole;
    }
    return {static_cast<double>(pose.altitude), static_cast<double>(pose.altitude)};
}

/**
 * @brief Indique si deux intervalles d'altitude sont assez séparés pour se superposer.
 *
 * La séparation exigée est celle de stackSeparationPlates : un étage moins le tablier
 * (kMinStackSeparationPlates) au-dessus d'un viaduc, kBridgeClearancePlates au-dessus d'un rail
 * ponté (enveloppe la plus haute des deux styles), plus le tablier d'une voie supérieure pontée.
 * @param first Intervalle de la première pièce.
 * @param firstBridged Vrai si la première pièce est un rail ponté actif.
 * @param second Intervalle de la seconde pièce.
 * @param secondBridged Vrai si la seconde pièce est un rail ponté actif.
 * @return Vrai si l'une est entièrement au-dessus de l'autre, avec la séparation exigée.
 */
bool stacked(const AltitudeRange &first, bool firstBridged, const AltitudeRange &second,
             bool secondBridged) noexcept {
    using tinytracks::railway::stackSeparationPlates;
    const double secondAbove =
        static_cast<double>(stackSeparationPlates(firstBridged, secondBridged)) - kStackTolerance;
    const double firstAbove =
        static_cast<double>(stackSeparationPlates(secondBridged, firstBridged)) - kStackTolerance;
    return second.min - first.max >= secondAbove || first.min - second.max >= firstAbove;
}

/**
 * @brief Indique si deux pièces posées entrent en conflit : empreintes qui se recouvrent sans
 *        la séparation verticale exigée (stacked).
 * @param first Définition de la première pièce.
 * @param firstRail Première pièce (pose et drapeau « pont »).
 * @param firstPolygon Empreinte monde de la première pièce.
 * @param second Définition de la seconde pièce.
 * @param secondRail Seconde pièce (pose et drapeau « pont »).
 * @param secondPolygon Empreinte monde de la seconde pièce.
 * @return Vrai si la pose est à refuser.
 */
bool conflicts(const tinytracks::railway::CatalogPiece &first,
               const tinytracks::railway::PlacedRail &firstRail,
               std::span<const tinytracks::railway::RailPoint> firstPolygon,
               const tinytracks::railway::CatalogPiece &second,
               const tinytracks::railway::PlacedRail &secondRail,
               std::span<const tinytracks::railway::RailPoint> secondPolygon);

/** @brief Boîte englobante alignée sur les axes d'une empreinte, en unités du monde. */
struct Bounds {
    /** @brief Abscisse minimale. */
    double minX{std::numeric_limits<double>::infinity()};
    /** @brief Ordonnée Z minimale. */
    double minZ{std::numeric_limits<double>::infinity()};
    /** @brief Abscisse maximale. */
    double maxX{-std::numeric_limits<double>::infinity()};
    /** @brief Ordonnée Z maximale. */
    double maxZ{-std::numeric_limits<double>::infinity()};
};

/**
 * @brief Calcule la boîte englobante d'un polygone.
 * @param polygon Sommets en unités du monde.
 * @return Boîte englobante, vide (bornes infinies inversées) pour un polygone vide.
 */
Bounds boundsOf(std::span<const tinytracks::railway::RailPoint> polygon) noexcept {
    Bounds result;
    for (const auto point : polygon) {
        result.minX = std::min(result.minX, point.x);
        result.minZ = std::min(result.minZ, point.z);
        result.maxX = std::max(result.maxX, point.x);
        result.maxZ = std::max(result.maxZ, point.z);
    }
    return result;
}

/**
 * @brief Indique si deux boîtes englobantes se touchent.
 * @param first Première boîte.
 * @param second Seconde boîte.
 * @return Vrai si les boîtes se recouvrent ou se touchent.
 */
bool boundsTouch(const Bounds &first, const Bounds &second) noexcept {
    return first.minX <= second.maxX && second.minX <= first.maxX && first.minZ <= second.maxZ &&
           second.minZ <= first.maxZ;
}

/**
 * @brief Recherche un port local dans la définition d'une pièce.
 * @param piece Définition de la pièce.
 * @param id Identifiant local du port.
 * @return Pointeur non propriétaire vers le port, ou nullptr.
 */
const tinytracks::railway::CatalogPort *findPort(const tinytracks::railway::CatalogPiece &piece,
                                                 std::string_view id) {
    const auto found = std::ranges::find(piece.ports, id, &tinytracks::railway::CatalogPort::id);
    return found == piece.ports.end() ? nullptr : &*found;
}

/**
 * @brief Positionne un port d'une pièce du groupe à sa pose courante.
 * @param catalog Catalogue partagé contenant les ports.
 * @param moved Poses courantes du groupe.
 * @param reference Port à positionner.
 * @return Port absolu, ou absence si l'instance, son type ou le port sont inconnus.
 */
std::optional<tinytracks::railway::RailPort>
positionGroupPort(const tinytracks::railway::RailCatalog &catalog,
                  std::span<const tinytracks::railway::PlacedRail> moved,
                  const tinytracks::railway::PortReference &reference) {
    const auto rail =
        std::ranges::find(moved, reference.rail, &tinytracks::railway::PlacedRail::id);
    if (rail == moved.end()) {
        return std::nullopt;
    }
    const auto *piece = findPiece(catalog, rail->type.value);
    const auto *port = piece == nullptr ? nullptr : findPort(*piece, reference.port);
    if (port == nullptr) {
        return std::nullopt;
    }
    return tinytracks::railway::positionPort(port->geometry, rail->pose);
}

/** @brief Port positionné d'une pièce, avec son appartenance au groupe déplacé. */
struct GroupedPort {
    /** @brief Référence stable du port. */
    tinytracks::railway::PortReference reference;
    /** @brief Port absolu. */
    tinytracks::railway::RailPort geometry;
    /** @brief Vrai si la pièce propriétaire appartient au groupe. */
    bool inGroup{};
};

/**
 * @brief Positionne les ports d'une pièce et les ajoute à la liste des ports de la scène.
 * @param piece Définition de la pièce.
 * @param rail Instance (ou pièce provisoire du groupe) à sa pose.
 * @param inGroup Vrai si la pièce appartient au groupe déplacé ou collé.
 * @param ports Liste complétée sur place.
 * @return Faux si un port ne peut pas être positionné.
 */
bool appendScenePorts(const tinytracks::railway::CatalogPiece &piece,
                      const tinytracks::railway::PlacedRail &rail, bool inGroup,
                      std::vector<GroupedPort> &ports) {
    for (const auto &port : piece.ports) {
        const auto geometry = tinytracks::railway::positionPort(port.geometry, rail.pose);
        if (!geometry) {
            return false;
        }
        ports.push_back({{rail.id, port.id}, *geometry, inGroup});
    }
    return true;
}

/**
 * @brief Répartit les ports positionnés entre ports libres du groupe et ports immobiles.
 *
 * Un port est libre s'il ne rejoint aucun port d'une autre pièce du même côté (groupe ou pièces
 * immobiles) : les raccords entre le groupe et le reste sont ainsi décrochés.
 * @param ports Ports de toutes les pièces de la scène.
 * @param scene Scène complétée sur place (groupFreePorts et restPorts).
 * @return Aucun (void).
 */
void partitionScenePorts(std::span<const GroupedPort> ports,
                         tinytracks::railway::GroupMoveScene &scene) {
    for (const auto &port : ports) {
        const bool linked = std::ranges::any_of(ports, [&port](const GroupedPort &other) {
            return other.inGroup == port.inGroup && other.reference.rail != port.reference.rail &&
                   tinytracks::railway::portsMeet(port.geometry, other.geometry);
        });
        if (port.inGroup) {
            if (!linked) {
                scene.groupFreePorts.push_back(port.reference);
            }
        } else {
            scene.restPorts.push_back({port.reference, port.geometry, !linked});
        }
    }
}

/**
 * @brief Calcule la distance horizontale d'un point à un polygone.
 * @param polygon Polygone simple d'au moins trois sommets.
 * @param point Point testé.
 * @return Zéro pour un point intérieur ou sur un bord, sinon distance au bord le plus proche.
 */
double polygonDistance(std::span<const tinytracks::railway::RailPoint> polygon,
                       tinytracks::railway::RailPoint point) {
    if (polygon.empty()) {
        return std::numeric_limits<double>::infinity();
    }
    if (contains(polygon, point)) {
        return 0.0;
    }
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t index = 0; index < polygon.size(); ++index) {
        const auto a = polygon[index];
        const auto b = polygon[(index + 1) % polygon.size()];
        const double dx = b.x - a.x;
        const double dz = b.z - a.z;
        const double squared = dx * dx + dz * dz;
        double t = 0.0;
        if (squared > 0.0) {
            t = std::clamp(((point.x - a.x) * dx + (point.z - a.z) * dz) / squared, 0.0, 1.0);
        }
        best = std::min(best, std::hypot(point.x - (a.x + t * dx), point.z - (a.z + t * dz)));
    }
    return best;
}

/**
 * @brief Indique si deux pièces posées entrent en conflit : empreintes qui se recouvrent sans
 *        la séparation verticale exigée (stacked).
 * @param first Définition de la première pièce.
 * @param firstRail Première pièce (pose et drapeau « pont »).
 * @param firstPolygon Empreinte monde de la première pièce.
 * @param second Définition de la seconde pièce.
 * @param secondRail Seconde pièce (pose et drapeau « pont »).
 * @param secondPolygon Empreinte monde de la seconde pièce.
 * @return Vrai si la pose est à refuser.
 */
bool conflicts(const tinytracks::railway::CatalogPiece &first,
               const tinytracks::railway::PlacedRail &firstRail,
               std::span<const tinytracks::railway::RailPoint> firstPolygon,
               const tinytracks::railway::CatalogPiece &second,
               const tinytracks::railway::PlacedRail &secondRail,
               std::span<const tinytracks::railway::RailPoint> secondPolygon) {
    const auto firstPose = firstRail.pose;
    const auto secondPose = secondRail.pose;
    const bool firstBridged = tinytracks::railway::bridgeActive(first, firstRail);
    const bool secondBridged = tinytracks::railway::bridgeActive(second, secondRail);
    // Deux pièces plates assez éloignées en altitude ne peuvent pas se gêner : on évite alors le
    // test polygonal, le plus coûteux.
    if (flatPiece(first) && flatPiece(second) &&
        stacked(
            {static_cast<double>(firstPose.altitude), static_cast<double>(firstPose.altitude)},
            firstBridged,
            {static_cast<double>(secondPose.altitude), static_cast<double>(secondPose.altitude)},
            secondBridged)) {
        return false;
    }
    if (!overlaps(firstPolygon, secondPolygon)) {
        return false;
    }
    return !stacked(altitudeNear(first, firstPose, secondPolygon), firstBridged,
                    altitudeNear(second, secondPose, firstPolygon), secondBridged);
}

/**
 * @brief Recherche un conflit entre supports et voies dans un ensemble hypothétique de pièces.
 * @param catalog Catalogue partagé contenant ports, routes et empreintes.
 * @param all Pièces fixes (les fixedCount premières) puis pièces modifiées.
 * @param fixedCount Nombre de pièces fixes en tête de all.
 * @param suppress Filtre des supports retirés, vide pour tout garder.
 * @return Premier conflit trouvé, ou absence.
 */
std::optional<tinytracks::railway::SupportConflict>
supportConflictIn(const tinytracks::railway::RailCatalog &catalog,
                  std::span<const tinytracks::railway::PlacedRail> all, std::size_t fixedCount,
                  const tinytracks::railway::SupportSuppressor &suppress) {
    using namespace tinytracks::railway;
    // Les supports des rails pontés cèdent la place aux piles de leurs ports d'about.
    auto layout = computeBridgeLayout(catalog, all);
    auto &sites = layout.supports;
    if (suppress) {
        std::erase_if(sites, [&suppress](const SupportSite &site) { return suppress(site); });
    }
    if (sites.empty() && layout.abutments.empty()) {
        return std::nullopt;
    }
    std::vector<const CatalogPiece *> pieces;
    std::vector<std::vector<RailPoint>> polygons;
    std::vector<Bounds> boxes;
    pieces.reserve(all.size());
    polygons.reserve(all.size());
    boxes.reserve(all.size());
    for (const auto &rail : all) {
        const auto *piece = findPiece(catalog, rail.type.value);
        pieces.push_back(piece);
        polygons.push_back(piece == nullptr ? std::vector<RailPoint>{}
                                            : worldPolygon(*piece, rail.pose));
        boxes.push_back(boundsOf(polygons.back()));
    }
    for (const auto &site : sites) {
        const bool carriedByChange = std::ranges::any_of(
            site.owners, [fixedCount](std::size_t owner) { return owner >= fixedCount; });
        const auto corners = supportFootprint(site);
        const std::span<const RailPoint> footprint(corners);
        const auto box = boundsOf(footprint);
        // Un support porté par une pièce fixe ne peut gêner qu'une pièce modifiée.
        for (std::size_t index = carriedByChange ? 0 : fixedCount; index < all.size(); ++index) {
            const auto *piece = pieces[index];
            if (piece == nullptr || piece->footprint.size() < 3 ||
                std::ranges::find(site.owners, index) != site.owners.end() ||
                !boundsTouch(box, boxes[index])) {
                continue;
            }
            const auto &pose = all[index].pose;
            if (flatPiece(*piece) && pose.altitude >= site.height) {
                continue;
            }
            if (!overlaps(polygons[index], footprint)) {
                continue;
            }
            // Voie strictement sous le dessus du support : la colonne la traverserait.
            if (altitudeNear(*piece, pose, footprint).min <
                static_cast<double>(site.height) - kStackTolerance) {
                return SupportConflict{site.point, site.height, all[index].id, false};
            }
        }
    }
    // Piles : même règle que les supports, avec l'empreinte du pied de pile et la hauteur
    // A - 3. Elles sont contrôlées contre toutes les pièces, fixes comprises : couper un pont
    // (déplacement d'une partie, suppression) crée une pile sous une pièce restée immobile.
    for (const auto &abutment : layout.abutments) {
        const auto height = pierHeight(abutment.altitude);
        const auto corners = pierFootprint(abutment);
        const std::span<const RailPoint> footprint(corners);
        const auto box = boundsOf(footprint);
        for (std::size_t index = 0; index < all.size(); ++index) {
            const auto *piece = pieces[index];
            if (piece == nullptr || piece->footprint.size() < 3 ||
                std::ranges::find(abutment.owners, index) != abutment.owners.end() ||
                !boundsTouch(box, boxes[index])) {
                continue;
            }
            const auto &pose = all[index].pose;
            if (flatPiece(*piece) && pose.altitude >= height) {
                continue;
            }
            if (overlaps(polygons[index], footprint) &&
                altitudeNear(*piece, pose, footprint).min <
                    static_cast<double>(height) - kStackTolerance) {
                return SupportConflict{abutment.point, height, all[index].id, true};
            }
        }
    }
    return std::nullopt;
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
 * @brief Énumère les ports sans raccord externe proches du pointeur, chacun mesuré à sa hauteur.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste.
 * @param ray Rayon de visée du pointeur.
 * @param radius Rayon de recherche en unités du monde, mesuré dans le plan de chaque port.
 * @return Ports libres triés par distance croissante, puis par ordre de pose et de catalogue.
 */
std::vector<FreePort> findFreePortsAlong(const RailCatalog &catalog, const PlacedRailList &rails,
                                         const RailNetwork &network, const core::Ray &ray,
                                         double radius) {
    std::vector<FreePort> result;
    const auto ground = core::pointAtHeight(ray, 0.0);
    if (!ground || !bounded({ground->x, ground->z}, kPoseLimit) || !std::isfinite(radius) ||
        radius < 0.0) {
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
            const auto aimed =
                core::pointAtHeight(ray, plateHeight(static_cast<double>(geometry->altitude)));
            if (!aimed) {
                continue;
            }
            const double distance =
                std::hypot(geometry->point.x - aimed->x, geometry->point.z - aimed->z);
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
        // Une pièce séparée d'un étage moins le tablier passe dessus ou dessous sans gêne.
        const auto polygon = worldPolygon(*piece, *pose);
        const bool overlapping = std::ranges::any_of(
            rails.rails(), [&catalog, &polygon, piece, &pose](const PlacedRail &rail) {
                const auto *existing = findPiece(catalog, rail.type.value);
                const PlacedRail candidate{{}, {}, *pose, false};
                return existing != nullptr && conflicts(*piece, candidate, polygon, *existing, rail,
                                                        worldPolygon(*existing, rail.pose));
            });
        // Les supports de la variante ne doivent couper aucune voie inférieure, et la variante ne
        // doit traverser aucun support existant.
        const PlacedRail placed{{}, type, *pose, false};
        if (overlapping ||
            findSupportConflict(catalog, rails.rails(), std::span<const PlacedRail>(&placed, 1))) {
            continue;
        }
        accepted.push_back(std::move(placedPorts));
        result.push_back(
            {local.id, {*pose, target.reference.rail}, footprintCenter(*piece, *pose)});
    }
    return result;
}

/**
 * @brief Indique dans quel sens une pièce en pente accrochée à un port libre devrait aller.
 * @param catalog Catalogue partagé contenant les routes.
 * @param rails Liste actuelle des rails posés.
 * @param target Port libre visé.
 * @return +1 pour monter, -1 pour descendre.
 */
int preferredClimb(const RailCatalog &catalog, const PlacedRailList &rails,
                   const FreePort &target) {
    const auto *owner = rails.find(target.reference.rail);
    const auto *piece = owner == nullptr ? nullptr : findPiece(catalog, owner->type.value);
    if (piece != nullptr) {
        for (const auto &route : piece->routes) {
            // Dénivelé parcouru en arrivant sur le port visé par cette route.
            Plates towardPort = 0;
            if (route.to == target.reference.port) {
                towardPort = route.risePlates;
            } else if (route.from == target.reference.port) {
                towardPort = -route.risePlates;
            }
            if (towardPort != 0) {
                return towardPort > 0 ? 1 : -1;
            }
        }
    }
    return target.geometry.altitude > kMinAltitudePlates ? -1 : 1;
}

/**
 * @brief Choisit la variante d'aimantation proposée d'abord, avant tout choix du joueur.
 * @param catalog Catalogue partagé contenant ports et routes.
 * @param rails Liste actuelle des rails posés.
 * @param type Type de la pièce active.
 * @param options Variantes valides du port visé, dans l'ordre de magnetOptions.
 * @param target Port libre visé.
 * @param pointer Point visé dans le plan du port, en unités du monde.
 * @return Index dans options ; zéro pour une liste vide.
 */
std::size_t defaultMagnetVariant(const RailCatalog &catalog, const PlacedRailList &rails,
                                 const core::TypeId &type, std::span<const MagnetOption> options,
                                 const FreePort &target, RailPoint pointer) {
    if (options.empty()) {
        return 0;
    }
    std::vector<double> distances;
    distances.reserve(options.size());
    std::size_t nearest = 0;
    for (std::size_t index = 0; index < options.size(); ++index) {
        const auto center = options[index].center;
        distances.push_back(std::hypot(center.x - pointer.x, center.z - pointer.z));
        if (distances[index] < distances[nearest]) {
            nearest = index;
        }
    }
    const auto *piece = findPiece(catalog, type.value);
    if (piece == nullptr || flatPiece(*piece)) {
        return nearest;
    }
    const int wanted = preferredClimb(catalog, rails, target);
    for (std::size_t index = 0; index < options.size(); ++index) {
        if (distances[index] > distances[nearest] + kVariantTieDistance) {
            continue;
        }
        // Sens de la variante : altitude de ses ports par rapport au port visé.
        std::int64_t climb = 0;
        for (const auto &port : piece->ports) {
            const auto placed = positionPort(port.geometry, options[index].placement.pose);
            if (placed) {
                climb += std::int64_t(placed->altitude) - target.geometry.altitude;
            }
        }
        if ((climb > 0 && wanted > 0) || (climb < 0 && wanted < 0)) {
            return index;
        }
    }
    return nearest;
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
    if (!posable(*piece, desired) || !world::FlatBoard::contains({pivot.x, 0.0, pivot.z})) {
        return std::unexpected(RailEditError::InvalidPose);
    }
    std::optional<PlacementCandidate> best;
    double bestDistance = std::numeric_limits<double>::infinity();
    std::int64_t bestClimb = std::numeric_limits<std::int64_t>::max();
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
                // Une route et un rail ne se raccordent jamais : leur voisinage n'est pas un
                // raccord incompatible.
                if (!raw || raw->gauge != target->gauge) {
                    continue;
                }
                const double distance =
                    std::hypot(raw->point.x - target->point.x, raw->point.z - target->point.z);
                if (distance > kSnapDistance) {
                    continue;
                }
                nearby = true;
                const auto snapped = snapRailPose(local.geometry, *target);
                if (!snapped || snapped->heading != desired.heading) {
                    continue;
                }
                // À distance égale (ports superposés à des altitudes différentes), le raccord qui
                // change le moins l'altitude demandée l'emporte.
                const auto climb = std::abs(std::int64_t(snapped->altitude) - desired.altitude);
                const bool tie = std::abs(distance - bestDistance) <= kJoinTolerance;
                if ((!tie && distance < bestDistance) || (tie && climb < bestClimb)) {
                    best = PlacementCandidate{*snapped, rail.id};
                    bestDistance = distance;
                    bestClimb = climb;
                }
            }
        }
    }
    if (nearby && !best) {
        return std::unexpected(RailEditError::IncompatiblePort);
    }
    PlacementCandidate result = best.value_or(PlacementCandidate{desired, std::nullopt});
    if (!posable(*piece, result.pose)) {
        return std::unexpected(RailEditError::InvalidPose);
    }
    const auto candidate = worldPolygon(*piece, result.pose);
    for (const auto &rail : rails.rails()) {
        if (result.snappedTo == rail.id) {
            continue;
        }
        const auto *existing = findPiece(catalog, rail.type.value);
        const PlacedRail placedCandidate{{}, type, result.pose, false};
        if (existing && conflicts(*piece, placedCandidate, candidate, *existing, rail,
                                  worldPolygon(*existing, rail.pose))) {
            return std::unexpected(RailEditError::Overlap);
        }
    }
    const PlacedRail placed{{}, type, result.pose, false};
    if (findSupportConflict(catalog, rails.rails(), std::span<const PlacedRail>(&placed, 1))) {
        return std::unexpected(RailEditError::SupportConflict);
    }
    return result;
}

/**
 * @brief Recherche un support automatique qui couperait une voie inférieure.
 * @param catalog Catalogue partagé contenant ports, routes et empreintes.
 * @param fixed Pièces immobiles, déjà validées.
 * @param changed Pièces posées, déplacées ou collées (identifiants éventuellement provisoires).
 * @param suppress Filtre des supports retirés (piles d'un futur pont), vide pour tout garder.
 * @return Premier conflit trouvé, ou absence si la pose est permise.
 */
std::optional<SupportConflict> findSupportConflict(const RailCatalog &catalog,
                                                   std::span<const PlacedRail> fixed,
                                                   std::span<const PlacedRail> changed,
                                                   const SupportSuppressor &suppress) {
    if (changed.empty()) {
        return std::nullopt;
    }
    std::vector<PlacedRail> all;
    all.reserve(fixed.size() + changed.size());
    all.insert(all.end(), fixed.begin(), fixed.end());
    all.insert(all.end(), changed.begin(), changed.end());
    return supportConflictIn(catalog, all, fixed.size(), suppress);
}

/**
 * @brief Vérifie qu'un changement de drapeau « pont » garde le circuit cohérent.
 * @param catalog Catalogue partagé contenant ports, routes et empreintes.
 * @param fixed Pièces dont le drapeau ne change pas.
 * @param changed Pièces dont le drapeau change, avec leur nouvel état.
 * @return Succès, ou motif du refus.
 */
std::expected<void, BridgeError> checkBridgeChange(const RailCatalog &catalog,
                                                   std::span<const PlacedRail> fixed,
                                                   std::span<const PlacedRail> changed) {
    std::vector<PlacedRail> all;
    all.reserve(fixed.size() + changed.size());
    all.insert(all.end(), fixed.begin(), fixed.end());
    all.insert(all.end(), changed.begin(), changed.end());
    std::vector<const CatalogPiece *> pieces;
    std::vector<std::vector<RailPoint>> polygons;
    pieces.reserve(all.size());
    polygons.reserve(all.size());
    for (const auto &rail : all) {
        const auto *piece = findPiece(catalog, rail.type.value);
        pieces.push_back(piece);
        polygons.push_back(piece == nullptr ? std::vector<RailPoint>{}
                                            : worldPolygon(*piece, rail.pose));
    }
    // Superposition : seule une pièce changée peut créer un défaut (plus de place exigée au-dessus
    // d'un rail ponté).
    for (std::size_t index = fixed.size(); index < all.size(); ++index) {
        if (pieces[index] == nullptr) {
            continue;
        }
        const auto box = boundsOf(polygons[index]);
        for (std::size_t other = 0; other < all.size(); ++other) {
            if (other == index || pieces[other] == nullptr ||
                !boundsTouch(box, boundsOf(polygons[other]))) {
                continue;
            }
            if (conflicts(*pieces[index], all[index], polygons[index], *pieces[other], all[other],
                          polygons[other])) {
                return std::unexpected(BridgeError::Clearance);
            }
        }
    }
    if (const auto conflict = supportConflictIn(catalog, all, fixed.size(), {})) {
        return std::unexpected(conflict->pier ? BridgeError::PierConflict
                                              : BridgeError::SupportConflict);
    }
    return {};
}

/**
 * @brief Recherche le rail le plus haut dont l'empreinte contient un point du plateau ; à
 *        hauteur de voie égale, le dernier posé.
 * @param catalog Catalogue partagé contenant les empreintes locales.
 * @param rails Liste actuelle des rails posés.
 * @param point Point X/Z en unités du monde.
 * @return Identifiant de l'instance sélectionnée ou absence.
 */
std::optional<core::InstanceId> findRailAt(const RailCatalog &catalog, const PlacedRailList &rails,
                                           RailPoint point) {
    if (!std::isfinite(point.x) || !std::isfinite(point.z)) {
        return std::nullopt;
    }
    const auto hit = pickRail(catalog, rails, core::verticalRay({point.x, 0.0, point.z}));
    if (!hit) {
        return std::nullopt;
    }
    return hit->rail;
}

/**
 * @brief Calcule la hauteur de la voie d'une pièce posée à l'aplomb d'un point.
 * @param piece Définition validée.
 * @param pose Pose valide de l'instance.
 * @param point Point X/Z en unités du monde.
 * @return Hauteur Y de l'axe de voie en unités du monde.
 */
double trackHeightAt(const CatalogPiece &piece, RailPose pose, RailPoint point) {
    const double base = plateHeight(static_cast<double>(pose.altitude));
    if (flatPiece(piece)) {
        return base;
    }
    double best = std::numeric_limits<double>::infinity();
    double height = base;
    for (const auto &route : piece.routes) {
        const double length = routeLength(route);
        const auto count =
            std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(length / kStackProbeStep)));
        for (std::size_t index = 0; index <= count; ++index) {
            const double distance =
                length * static_cast<double>(index) / static_cast<double>(count);
            const auto sample = sampleRouteWorld(route, pose, distance, TravelDirection::Forward);
            if (!sample) {
                continue;
            }
            const double gap = std::hypot(sample->point.x - point.x, sample->point.z - point.z);
            if (gap < best) {
                best = gap;
                height = plateHeight(sample->altitude);
            }
        }
    }
    return height;
}

/**
 * @brief Recherche la pièce posée la plus proche de la caméra le long d'un rayon de visée.
 * @param catalog Catalogue partagé contenant empreintes et routes.
 * @param rails Liste actuelle des rails posés.
 * @param ray Rayon de visée du pointeur.
 * @return Pièce touchée et point touché, ou absence.
 */
std::optional<RailHit> pickRail(const RailCatalog &catalog, const PlacedRailList &rails,
                                const core::Ray &ray) {
    // Itérations de point fixe sur une pente : l'écart est multiplié à chaque pas par la pente
    // (au plus 25 %) fois le décalage horizontal par unité de hauteur du rayon (cotangente de
    // l'inclinaison, au plus 2,1) ; six pas suffisent largement.
    constexpr int kSlopeIterations{6};
    std::optional<RailHit> found;
    for (auto rail = rails.rails().rbegin(); rail != rails.rails().rend(); ++rail) {
        const auto *piece = findPiece(catalog, rail->type.value);
        if (piece == nullptr) {
            continue;
        }
        auto point =
            core::pointAtHeight(ray, plateHeight(static_cast<double>(rail->pose.altitude)));
        if (point && !flatPiece(*piece)) {
            for (int step = 0; step < kSlopeIterations && point; ++step) {
                point = core::pointAtHeight(
                    ray, trackHeightAt(*piece, rail->pose, {point->x, point->z}));
            }
        }
        // Parcours du plus récent au plus ancien : seule une pièce strictement plus haute (plus
        // proche de la caméra) remplace la précédente, la plus récente l'emporte à égalité.
        if (point && contains(worldPolygon(*piece, rail->pose), {point->x, point->z}) &&
            (!found || point->y > found->point.y + 1e-9)) {
            found = RailHit{rail->id, *point};
        }
    }
    return found;
}

/**
 * @brief Fige la scène du déplacement d'un groupe : poses d'origine, reste du circuit et ports.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param group Identifiants des pièces déplacées, sans doublon.
 * @return Scène, ou absence si le groupe est vide, contient un doublon, un identifiant inconnu
 *         ou une pièce de type inconnu.
 */
std::optional<GroupMoveScene> makeGroupMoveScene(const RailCatalog &catalog,
                                                 const PlacedRailList &rails,
                                                 std::span<const core::InstanceId> group) {
    if (group.empty()) {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < group.size(); ++index) {
        const auto later = group.subspan(index + 1);
        if (rails.find(group[index]) == nullptr ||
            std::ranges::find(later, group[index]) != later.end()) {
            return std::nullopt;
        }
    }
    GroupMoveScene scene;
    std::vector<GroupedPort> ports;
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            return std::nullopt;
        }
        const bool inGroup = std::ranges::find(group, rail.id) != group.end();
        if (inGroup) {
            scene.group.push_back(rail);
        } else {
            scene.rest.push_back(rail);
            scene.restPolygons.push_back(worldPolygon(*piece, rail.pose));
        }
        if (!appendScenePorts(*piece, rail, inGroup, ports)) {
            return std::nullopt;
        }
    }
    partitionScenePorts(ports, scene);
    return scene;
}

/**
 * @brief Fige la scène du collage d'un groupe : tout le circuit est immobile.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés, entièrement immobile.
 * @param group Pièces à coller, à leurs poses de référence, d'identifiants provisoires.
 * @return Scène, ou absence si le groupe est vide, contient un identifiant nul ou en double, une
 *         pose invalide ou une pièce de type inconnu.
 */
std::optional<GroupMoveScene> makeGroupPasteScene(const RailCatalog &catalog,
                                                  const PlacedRailList &rails,
                                                  std::span<const PlacedRail> group) {
    if (group.empty()) {
        return std::nullopt;
    }
    GroupMoveScene scene;
    std::vector<GroupedPort> ports;
    for (std::size_t index = 0; index < group.size(); ++index) {
        const auto &rail = group[index];
        const auto later = group.subspan(index + 1);
        const auto *piece = findPiece(catalog, rail.type.value);
        if (!rail.id.valid() || piece == nullptr ||
            std::ranges::find(later, rail.id, &PlacedRail::id) != later.end() ||
            !appendScenePorts(*piece, rail, true, ports)) {
            return std::nullopt;
        }
        scene.group.push_back(rail);
    }
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr || !appendScenePorts(*piece, rail, false, ports)) {
            return std::nullopt;
        }
        scene.rest.push_back(rail);
        scene.restPolygons.push_back(worldPolygon(*piece, rail.pose));
    }
    partitionScenePorts(ports, scene);
    return scene;
}

/**
 * @brief Applique une transformation rigide à un groupe : rotation autour d'un point puis
 *        translation qui amène ce point sur une destination.
 * @param group Pièces à transformer (identifiants et types conservés).
 * @param from Centre de la rotation, en unités du monde.
 * @param to Position finale du centre de rotation, en unités du monde.
 * @param steps Rotation horaire en pas de 11,25 degrés, dans [0, kHeadingCount[.
 * @return Pièces transformées dans le même ordre, ou absence si une pose n'est pas représentable.
 */
std::optional<std::vector<PlacedRail>>
transformGroup(std::span<const PlacedRail> group, RailPoint from, RailPoint to, unsigned steps) {
    if (steps >= kHeadingCount || !bounded(from, kPoseLimit) || !bounded(to, kPoseLimit)) {
        return std::nullopt;
    }
    std::vector<PlacedRail> result;
    result.reserve(group.size());
    for (const auto &rail : group) {
        if (!validPose(rail.pose)) {
            return std::nullopt;
        }
        // Même rotation que celle des points d'une pièce : le groupe reste rigide.
        const RailPoint offset{static_cast<double>(rail.pose.x) / kPoseScale - from.x,
                               static_cast<double>(rail.pose.z) / kPoseScale - from.z};
        const auto turned = rotateRailPoint(offset, steps);
        const auto pose = makeRailPose({to.x + turned.x, to.z + turned.z}, rail.pose.altitude,
                                       (rail.pose.heading + steps) % kHeadingCount);
        if (!pose) {
            return std::nullopt;
        }
        result.push_back({rail.id, rail.type, *pose, rail.bridged});
    }
    return result;
}

/**
 * @brief Énumère les paires proches entre un port libre du groupe et un port libre immobile de
 *        même altitude.
 * @param catalog Catalogue partagé contenant les ports.
 * @param scene Scène figée du déplacement.
 * @param moved Poses courantes du groupe, dans l'ordre de scene.group.
 * @param radius Écart maximal entre les deux ports, en unités du monde.
 * @return Paires triées par écart croissant, puis par ordre du groupe et de la liste.
 */
std::vector<GroupSnap> groupSnaps(const RailCatalog &catalog, const GroupMoveScene &scene,
                                  std::span<const PlacedRail> moved, double radius) {
    std::vector<GroupSnap> result;
    if (!std::isfinite(radius) || radius < 0.0) {
        return result;
    }
    for (const auto &reference : scene.groupFreePorts) {
        const auto geometry = positionGroupPort(catalog, moved, reference);
        if (!geometry) {
            continue;
        }
        for (const auto &port : scene.restPorts) {
            // Un déplacement de groupe garde son altitude : seul un port au même niveau convient.
            if (!port.free || port.geometry.altitude != geometry->altitude) {
                continue;
            }
            const double distance = std::hypot(port.geometry.point.x - geometry->point.x,
                                               port.geometry.point.z - geometry->point.z);
            if (distance <= radius) {
                result.push_back({reference, {port.reference, port.geometry, distance}});
            }
        }
    }
    std::ranges::stable_sort(result, {},
                             [](const GroupSnap &snap) { return snap.target.distance; });
    return result;
}

/**
 * @brief Déplace et tourne rigidement un groupe pour qu'un de ses ports rejoigne un port visé.
 * @param catalog Catalogue partagé contenant les ports.
 * @param moved Poses courantes du groupe.
 * @param groupPort Port du groupe à raccorder.
 * @param target Port absolu visé.
 * @return Poses aimantées, ou absence si le raccord est impossible.
 */
std::optional<std::vector<PlacedRail>> snapGroup(const RailCatalog &catalog,
                                                 std::span<const PlacedRail> moved,
                                                 const PortReference &groupPort, RailPort target) {
    const auto rail = std::ranges::find(moved, groupPort.rail, &PlacedRail::id);
    if (rail == moved.end()) {
        return std::nullopt;
    }
    const auto *piece = findPiece(catalog, rail->type.value);
    const auto *port = piece == nullptr ? nullptr : findPort(*piece, groupPort.port);
    if (port == nullptr) {
        return std::nullopt;
    }
    const auto snapped = snapRailPose(port->geometry, target);
    if (!snapped || snapped->altitude != rail->pose.altitude) {
        return std::nullopt;
    }
    // Rotation autour du pivot de la pièce raccordée, puis translation de ce pivot sur sa pose
    // aimantée : la pièce reçoit exactement la pose de snapRailPose.
    const unsigned steps = (snapped->heading + kHeadingCount - rail->pose.heading) % kHeadingCount;
    const RailPoint from{static_cast<double>(rail->pose.x) / kPoseScale,
                         static_cast<double>(rail->pose.z) / kPoseScale};
    const RailPoint to{static_cast<double>(snapped->x) / kPoseScale,
                       static_cast<double>(snapped->z) / kPoseScale};
    return transformGroup(moved, from, to, steps);
}

/**
 * @brief Indique si un groupe peut être posé à ses poses courantes.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param scene Scène figée du déplacement.
 * @param moved Poses courantes du groupe, dans l'ordre de scene.group.
 * @return Vrai si la pose du groupe est autorisée.
 */
bool groupPlacementValid(const RailCatalog &catalog, const GroupMoveScene &scene,
                         std::span<const PlacedRail> moved) {
    if (moved.size() != scene.group.size() || scene.rest.size() != scene.restPolygons.size()) {
        return false;
    }
    // Raccords externes du groupe : chaque port libre rencontre au plus un port immobile libre.
    // Les paires (pièce du groupe, pièce immobile) raccordées sont mémorisées pour le test de
    // chevauchement, comme preparePlacement le fait pour la pièce visée.
    std::vector<std::pair<core::InstanceId, core::InstanceId>> joined;
    for (const auto &reference : scene.groupFreePorts) {
        const auto geometry = positionGroupPort(catalog, moved, reference);
        if (!geometry) {
            return false;
        }
        unsigned meetings = 0;
        for (const auto &port : scene.restPorts) {
            if (!portsMeet(*geometry, port.geometry)) {
                continue;
            }
            if (!port.free || ++meetings > 1) {
                return false;
            }
            joined.emplace_back(reference.rail, port.reference.rail);
        }
    }
    for (const auto &rail : moved) {
        const core::Vec3 pivot{static_cast<double>(rail.pose.x) / kPoseScale, 0.0,
                               static_cast<double>(rail.pose.z) / kPoseScale};
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr || !posable(*piece, rail.pose) || !world::FlatBoard::contains(pivot)) {
            return false;
        }
        const auto polygon = worldPolygon(*piece, rail.pose);
        const auto box = boundsOf(polygon);
        for (std::size_t index = 0; index < scene.rest.size(); ++index) {
            const auto &otherPolygon = scene.restPolygons[index];
            const auto &other = scene.rest[index];
            const std::pair link{rail.id, other.id};
            if (!boundsTouch(box, boundsOf(otherPolygon)) ||
                std::ranges::find(joined, link) != joined.end()) {
                continue;
            }
            const auto *otherPiece = findPiece(catalog, other.type.value);
            if (otherPiece == nullptr ||
                conflicts(*piece, rail, polygon, *otherPiece, other, otherPolygon)) {
                return false;
            }
        }
    }
    // Supports du groupe sur le reste du circuit, et groupe à travers les supports immobiles.
    return !findSupportConflict(catalog, scene.rest, moved);
}

} // namespace tinytracks::railway
