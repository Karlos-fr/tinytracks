/**
 * @file rail_network.cpp
 * @brief Reconstruit les routes internes et raccords externes réciproques.
 */
#include "rail_network.hpp"

#include <algorithm>

namespace {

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

/** @brief Port absolu accompagné de sa référence stable. */
struct PositionedPort {
    /** @brief Référence sérialisable. */
    tinytracks::railway::PortReference reference;
    /** @brief Géométrie transformée. */
    tinytracks::railway::RailPort geometry;
    /** @brief Nombre de raccords externes trouvés. */
    unsigned connections{};
};

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Compte les raccords entre instances.
 * @param none Aucun paramètre.
 * @return Nombre d'arêtes externes réciproques.
 */
std::size_t RailNetwork::externalCount() const noexcept {
    return static_cast<std::size_t>(
        std::ranges::count(edges, RailEdgeKind::External, &RailEdge::kind));
}

/**
 * @brief Reconstruit toutes les routes et connexions par recherche linéaire des ports.
 * @param catalog Catalogue validé partagé avec les modèles.
 * @param rails Liste actuelle des instances.
 * @return Graphe complet ou erreur d'exclusivité/cohérence.
 */
std::expected<RailNetwork, RailNetworkError> buildRailNetwork(const RailCatalog &catalog,
                                                              const PlacedRailList &rails) {
    RailNetwork result;
    std::vector<PositionedPort> ports;
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            return std::unexpected(RailNetworkError::MissingType);
        }
        for (const auto &port : piece->ports) {
            const auto geometry = positionPort(port.geometry, rail.pose);
            if (!geometry) {
                return std::unexpected(RailNetworkError::InvalidPort);
            }
            ports.push_back({{rail.id, port.id}, *geometry, 0});
        }
        for (const auto &route : piece->routes) {
            result.edges.push_back({{rail.id, route.from},
                                    {rail.id, route.to},
                                    RailEdgeKind::Internal,
                                    route.id,
                                    route.state});
        }
    }
    for (std::size_t first = 0; first < ports.size(); ++first) {
        for (std::size_t second = first + 1; second < ports.size(); ++second) {
            if (ports[first].reference.rail == ports[second].reference.rail ||
                !portsMeet(ports[first].geometry, ports[second].geometry)) {
                continue;
            }
            if (++ports[first].connections > 1 || ++ports[second].connections > 1) {
                return std::unexpected(RailNetworkError::AmbiguousConnection);
            }
            result.edges.push_back(
                {ports[first].reference, ports[second].reference, RailEdgeKind::External, {}, {}});
        }
    }
    return result;
}

} // namespace tinytracks::railway
