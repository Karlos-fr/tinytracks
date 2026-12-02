/**
 * @file supports.cpp
 * @brief Implémente la composition des piles de support et le placement d'un support sous chaque
 *        raccord en hauteur.
 */
#include "railway/supports.hpp"

#include "railway/rail_catalog.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace {

/** @brief Port positionné d'une pièce, candidat à un support. */
struct ElevatedPort {
    /** @brief Port absolu dans le monde. */
    tinytracks::railway::RailPort geometry;
    /** @brief Référence stable du port. */
    tinytracks::railway::PortReference reference;
    /** @brief Index de la pièce propriétaire dans la liste donnée. */
    std::size_t owner{};
};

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

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Donne le suffixe stable du fichier GLB d'un élément.
 * @param element Élément connu.
 * @return Suffixe ASCII, vide si l'élément est inconnu.
 */
std::string_view supportElementName(SupportElement element) noexcept {
    switch (element) {
    case SupportElement::Foot:
        return "foot";
    case SupportElement::ColumnStorey:
        return "column_storey";
    case SupportElement::Column:
        return "column";
    case SupportElement::Shim:
        return "shim";
    case SupportElement::Cap:
        return "cap";
    case SupportElement::Block:
        return "block";
    }
    return {};
}

/**
 * @brief Compose la pile d'un support de hauteur donnée, du bas vers le haut.
 * @param height Hauteur du dessus du support, en plaques.
 * @return Éléments ordonnés du bas vers le haut, vide si height <= 0.
 */
std::vector<SupportLayer> composeSupport(Plates height) {
    std::vector<SupportLayer> layers;
    if (height <= 0) {
        return layers;
    }
    // Pile basse : pas de place pour un pied et une traverse (2 + 2 plaques).
    if (height <= 3) {
        for (Plates base = 0; base < height; ++base) {
            layers.push_back({SupportElement::Block, base});
        }
        return layers;
    }
    layers.push_back({SupportElement::Foot, 0});
    const Plates rest = height - 4;
    Plates base = supportElementPlates(SupportElement::Foot);
    const auto stack = [&layers, &base](SupportElement element, Plates count) {
        for (Plates index = 0; index < count; ++index) {
            layers.push_back({element, base});
            base += supportElementPlates(element);
        }
    };
    stack(SupportElement::ColumnStorey, rest / kStoreyPlates);
    stack(SupportElement::Column, (rest % kStoreyPlates) / 4);
    stack(SupportElement::Shim, rest % 4);
    layers.push_back({SupportElement::Cap, height - supportElementPlates(SupportElement::Cap)});
    return layers;
}

/**
 * @brief Calcule les supports automatiques d'un ensemble de pièces posées.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Pièces posées (ou hypothétiques), dans un ordre stable.
 * @param suppress Filtre facultatif des supports à retirer (pont) ; vide pour tout garder.
 * @return Supports, au plus un par raccord.
 */
std::vector<SupportSite> computeSupports(const RailCatalog &catalog,
                                         std::span<const PlacedRail> rails,
                                         const SupportSuppressor &suppress) {
    std::vector<ElevatedPort> ports;
    for (std::size_t index = 0; index < rails.size(); ++index) {
        const auto &rail = rails[index];
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        for (const auto &port : piece->ports) {
            const auto geometry = positionPort(port.geometry, rail.pose);
            if (geometry && geometry->altitude > 0) {
                ports.push_back({*geometry, {rail.id, port.id}, index});
            }
        }
    }
    // Regroupement des ports confondus : tri par abscisse, puis balayage de la fenêtre de
    // tolérance. Chaque port rejoint le premier support (dans l'ordre de la liste) qu'il touche.
    std::vector<std::size_t> order(ports.size());
    for (std::size_t index = 0; index < order.size(); ++index) {
        order[index] = index;
    }
    std::ranges::stable_sort(order, {},
                             [&ports](std::size_t index) { return ports[index].geometry.point.x; });
    // Union-find : la racine d'un groupe est toujours son plus petit index, si bien que le
    // support prend la position et le cap du premier port de la liste (ordre déterministe).
    std::vector<std::size_t> parent(order);
    const auto rootOf = [&parent](std::size_t index) {
        while (parent[index] != index) {
            parent[index] = parent[parent[index]];
            index = parent[index];
        }
        return index;
    };
    for (std::size_t index = 0; index < ports.size(); ++index) {
        parent[index] = index;
    }
    for (std::size_t sorted = 0; sorted < order.size(); ++sorted) {
        const auto &port = ports[order[sorted]];
        for (std::size_t next = sorted + 1; next < order.size(); ++next) {
            const auto &other = ports[order[next]];
            if (other.geometry.point.x - port.geometry.point.x > kJoinTolerance) {
                break;
            }
            if (other.geometry.altitude == port.geometry.altitude &&
                std::hypot(other.geometry.point.x - port.geometry.point.x,
                           other.geometry.point.z - port.geometry.point.z) <= kJoinTolerance) {
                const auto first = rootOf(order[sorted]);
                const auto second = rootOf(order[next]);
                parent[std::max(first, second)] = std::min(first, second);
            }
        }
    }
    std::vector<SupportSite> sites;
    std::vector<std::optional<std::size_t>> siteOf(ports.size());
    for (std::size_t index = 0; index < ports.size(); ++index) {
        const auto root = rootOf(index);
        if (!siteOf[root]) {
            siteOf[root] = sites.size();
            const auto &geometry = ports[root].geometry;
            sites.push_back({geometry.point, geometry.altitude, geometry.heading, {}, {}, {}});
        }
        auto &site = sites[*siteOf[root]];
        site.ports.push_back(ports[index].reference);
        site.portOwners.push_back(ports[index].owner);
        if (std::ranges::find(site.owners, ports[index].owner) == site.owners.end()) {
            site.owners.push_back(ports[index].owner);
        }
    }
    if (suppress) {
        std::erase_if(sites, [&suppress](const SupportSite &site) { return suppress(site); });
    }
    return sites;
}

/**
 * @brief Calcule l'empreinte au sol d'un support, dans le monde.
 * @param site Support positionné.
 * @return Rectangle de quatre sommets tourné selon le cap du support.
 */
std::array<RailPoint, 4> supportFootprint(const SupportSite &site) noexcept {
    std::array<RailPoint, 4> corners{RailPoint{kSupportHalfWidth, -kSupportHalfDepth},
                                     RailPoint{-kSupportHalfWidth, -kSupportHalfDepth},
                                     RailPoint{-kSupportHalfWidth, kSupportHalfDepth},
                                     RailPoint{kSupportHalfWidth, kSupportHalfDepth}};
    for (auto &corner : corners) {
        corner = rotateRailPoint(corner, site.heading);
        corner.x += site.point.x;
        corner.z += site.point.z;
    }
    return corners;
}

} // namespace tinytracks::railway
