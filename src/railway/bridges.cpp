/**
 * @file bridges.cpp
 * @brief Implémente l'éligibilité au pont, la composition des piles et le calcul des portées et
 *        des ports d'about à partir des supports automatiques.
 */
#include "railway/bridges.hpp"

#include "railway/rail_catalog.hpp"

#include <algorithm>
#include <array>
#include <numeric>
#include <optional>
#include <string_view>
#include <utility>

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

/**
 * @brief Calcule l'état « pont actif » de chaque pièce d'une liste.
 * @param catalog Catalogue partagé.
 * @param rails Pièces, dans l'ordre stable de la liste.
 * @return Un booléen par pièce, vrai pour un rail ponté éligible.
 */
std::vector<bool> activeBridges(const tinytracks::railway::RailCatalog &catalog,
                                std::span<const tinytracks::railway::PlacedRail> rails) {
    std::vector<bool> active(rails.size(), false);
    for (std::size_t index = 0; index < rails.size(); ++index) {
        if (!rails[index].bridged) {
            continue;
        }
        const auto *piece = findPiece(catalog, rails[index].type.value);
        active[index] = piece != nullptr && tinytracks::railway::bridgeActive(*piece, rails[index]);
    }
    return active;
}

/**
 * @brief Indique si un support porte au moins un port de rail ponté actif.
 * @param site Support calculé sur la liste.
 * @param active État « pont actif » de chaque pièce de la liste.
 * @return Vrai si le support doit céder la place au pont.
 */
bool carriesBridge(const tinytracks::railway::SupportSite &site, const std::vector<bool> &active) {
    return std::ranges::any_of(site.portOwners, [&active](std::size_t owner) {
        return owner < active.size() && active[owner];
    });
}

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Donne le gabarit de travée d'une pièce éligible au pont.
 * @param piece Définition validée.
 * @param pose Pose de l'instance (altitude des traverses).
 * @return Gabarit, ou motif d'inéligibilité.
 */
std::expected<BridgeDeckKind, BridgeError> bridgeEligibility(const CatalogPiece &piece,
                                                             RailPose pose) {
    const bool flat =
        std::ranges::all_of(piece.ports,
                            [](const CatalogPort &port) { return port.geometry.altitude == 0; }) &&
        std::ranges::all_of(piece.routes,
                            [](const CatalogRoute &route) { return route.risePlates == 0; });
    if (!flat) {
        return std::unexpected(BridgeError::Sloped);
    }
    std::optional<BridgeDeckKind> kind;
    // Seuls les gabarits modélisés par le générateur ont une travée : un autre rayon ou une
    // autre longueur demanderait un nouvel export.
    for (std::size_t index = 0; index < kBridgeDeckModels.size(); ++index) {
        if (piece.id == kBridgeDeckModels[index].piece) {
            kind = static_cast<BridgeDeckKind>(index);
        }
    }
    if (!kind || piece.ports.size() != 2) {
        return std::unexpected(BridgeError::UnsupportedPiece);
    }
    if (pose.altitude < kMinBridgeAltitudePlates) {
        return std::unexpected(BridgeError::TooLow);
    }
    return *kind;
}

/**
 * @brief Indique si une pièce posée est effectivement habillée en pont.
 * @param piece Définition validée de la pièce.
 * @param rail Instance posée.
 * @return Vrai si son drapeau est posé et qu'elle est éligible.
 */
bool bridgeActive(const CatalogPiece &piece, const PlacedRail &rail) {
    return rail.bridged && bridgeEligibility(piece, rail.pose).has_value();
}

/**
 * @brief Donne le suffixe stable du fichier GLB d'un panneau à treillis.
 * @param panel Panneau connu.
 * @return Suffixe ASCII.
 */
std::string_view trussPanelSuffix(TrussPanel panel) noexcept {
    switch (panel) {
    case TrussPanel::Through:
        return "";
    case TrussPanel::End:
        return "_end";
    case TrussPanel::Exit:
        return "_exit";
    case TrussPanel::Single:
        return "_single";
    }
    return {};
}

/**
 * @brief Donne le suffixe stable du fichier GLB d'un élément de pile.
 * @param element Élément connu.
 * @return Suffixe ASCII, vide si l'élément est inconnu.
 */
std::string_view pierElementName(PierElement element) noexcept {
    switch (element) {
    case PierElement::Foot:
        return "foot";
    case PierElement::Storey:
        return "storey";
    case PierElement::Element:
        return "element";
    case PierElement::Shim:
        return "shim";
    case PierElement::Cap:
        return "cap";
    }
    return {};
}

/**
 * @brief Compose une pile de hauteur donnée, du bas vers le haut.
 * @param height Hauteur H du dessus du chapiteau, en plaques.
 * @return Éléments ordonnés du bas vers le haut, vide si height < kMinPierPlates.
 */
std::vector<PierLayer> composePier(Plates height) {
    std::vector<PierLayer> layers;
    if (height < kMinPierPlates) {
        return layers;
    }
    layers.push_back({PierElement::Foot, 0});
    Plates base = pierElementPlates(PierElement::Foot);
    const auto stack = [&layers, &base](PierElement element, Plates count) {
        for (Plates index = 0; index < count; ++index) {
            layers.push_back({element, base});
            base += pierElementPlates(element);
        }
    };
    const Plates rest = height - kMinPierPlates;
    stack(PierElement::Storey, rest / kStoreyPlates);
    stack(PierElement::Element, (rest % kStoreyPlates) / 4);
    stack(PierElement::Shim, rest % 4);
    layers.push_back({PierElement::Cap, height - pierElementPlates(PierElement::Cap)});
    return layers;
}

namespace {

/**
 * @brief Ajoute les piles intermédiaires des longues portées (P6.K).
 *
 * Chaque portée est parcourue de raccord en raccord, depuis un rail d'extrémité (un seul raccord
 * interne) ou, pour une boucle, depuis son premier rail. Ses k rails sont découpés en
 * s = ⌈k / kBridgePierSpanRails⌉ travées égales à un rail près : une pile au raccord qui suit le
 * rail arrondi(i × k / s), pour i de 1 à s - 1 ; une boucle, qui n'a pas d'about, en reçoit s.
 * @param layout Habillage déjà calculé (rails pontés et abouts), complété sur place.
 * @param sites Sites des supports de computeSupports, dont ceux des raccords internes.
 * @param joints Raccords internes : index du site et des deux rails pontés qu'il relie.
 * @return Aucun (void).
 */
void addIntermediatePiers(BridgeLayout &layout, std::span<const SupportSite> sites,
                          std::span<const std::array<std::size_t, 3>> joints) {
    for (std::size_t span = 0; span < layout.spanCount; ++span) {
        std::vector<std::size_t> members;
        for (const auto &deck : layout.decks) {
            if (deck.span == span) {
                members.push_back(deck.rail);
            }
        }
        const std::size_t count = members.size();
        std::vector<std::size_t> spanJoints;
        for (std::size_t index = 0; index < joints.size(); ++index) {
            if (std::ranges::find(members, joints[index][1]) != members.end()) {
                spanJoints.push_back(index);
            }
        }
        const bool loop = spanJoints.size() >= count && count > 0;
        if (count <= kBridgePierSpanRails && !(loop && spanJoints.size() == count)) {
            continue;
        }
        // Parcours : chaque rail a au plus deux raccords internes ; une extrémité n'en a qu'un.
        const auto degree = [&](std::size_t rail) {
            return std::ranges::count_if(spanJoints, [&](std::size_t joint) {
                return joints[joint][1] == rail || joints[joint][2] == rail;
            });
        };
        std::size_t current = members.front();
        if (!loop) {
            for (const auto rail : members) {
                if (degree(rail) <= 1) {
                    current = rail;
                    break;
                }
            }
        }
        std::vector<std::size_t> ordered;
        std::vector<bool> used(joints.size(), false);
        for (std::size_t step = 0; step < spanJoints.size(); ++step) {
            const auto next = std::ranges::find_if(spanJoints, [&](std::size_t joint) {
                return !used[joint] && (joints[joint][1] == current || joints[joint][2] == current);
            });
            if (next == spanJoints.end()) {
                break;
            }
            used[*next] = true;
            ordered.push_back(*next);
            current = joints[*next][1] == current ? joints[*next][2] : joints[*next][1];
        }
        const std::size_t travels = (count + kBridgePierSpanRails - 1) / kBridgePierSpanRails;
        const std::size_t first = loop ? 0 : 1;
        const std::size_t piers = loop ? std::max<std::size_t>(travels, 1) : travels;
        for (std::size_t index = first; index < piers; ++index) {
            // Raccord qui suit le rail arrondi(i × k / s) : position 1 à k - 1 sur une chaîne.
            const auto after = (index * count + travels / 2) / std::max<std::size_t>(travels, 1);
            const std::size_t position = loop ? after % count : after - 1;
            if (position >= ordered.size()) {
                continue;
            }
            const auto &joint = joints[ordered[position]];
            const auto &site = sites[joint[0]];
            const auto deck = std::ranges::find(layout.decks, joint[1], &BridgeDeck::rail);
            layout.abutments.push_back({joint[1], deck->id, site.point, site.height, site.heading,
                                        span, site.owners, true});
        }
    }
}

} // namespace

/**
 * @brief Calcule les portées, ports d'about, piles et supports restants d'un ensemble de pièces.
 * @param catalog Catalogue partagé contenant ports et routes.
 * @param rails Pièces posées ou hypothétiques, dans un ordre stable.
 * @return Habillage déterministe.
 */
BridgeLayout computeBridgeLayout(const RailCatalog &catalog, std::span<const PlacedRail> rails) {
    BridgeLayout layout;
    const auto active = activeBridges(catalog, rails);
    auto sites = computeSupports(catalog, rails);
    if (std::ranges::none_of(active, [](bool bridged) { return bridged; })) {
        layout.supports = std::move(sites);
        return layout;
    }
    // Union-find des rails pontés raccordés ; la racine est le plus petit index, si bien que les
    // portées sont numérotées dans l'ordre de leur premier rail.
    std::vector<std::size_t> parent(rails.size());
    std::iota(parent.begin(), parent.end(), std::size_t{0});
    const auto rootOf = [&parent](std::size_t index) {
        while (parent[index] != index) {
            parent[index] = parent[parent[index]];
            index = parent[index];
        }
        return index;
    };
    // Ports d'about : (index du site, position du port dans le site).
    std::vector<std::pair<std::size_t, std::size_t>> abutmentPorts;
    // Raccords internes : (index du site, premier rail ponté, second rail ponté).
    std::vector<std::array<std::size_t, 3>> joints;
    // Ports d'about par rail : [entrée, sortie].
    std::vector<std::array<bool, 2>> abutted(rails.size(), {false, false});
    for (std::size_t siteIndex = 0; siteIndex < sites.size(); ++siteIndex) {
        const auto &site = sites[siteIndex];
        std::vector<std::size_t> bridgedPorts;
        for (std::size_t port = 0; port < site.portOwners.size(); ++port) {
            const auto owner = site.portOwners[port];
            if (owner < active.size() && active[owner]) {
                bridgedPorts.push_back(port);
            }
        }
        if (bridgedPorts.empty()) {
            layout.supports.push_back(site);
            continue;
        }
        if (bridgedPorts.size() == 1) {
            abutmentPorts.emplace_back(siteIndex, bridgedPorts.front());
            continue;
        }
        // Raccord interne : tous les rails pontés du site forment une même portée.
        joints.push_back(
            {siteIndex, site.portOwners[bridgedPorts[0]], site.portOwners[bridgedPorts[1]]});
        for (std::size_t other = 1; other < bridgedPorts.size(); ++other) {
            const auto first = rootOf(site.portOwners[bridgedPorts.front()]);
            const auto second = rootOf(site.portOwners[bridgedPorts[other]]);
            parent[std::max(first, second)] = std::min(first, second);
        }
    }
    std::vector<std::optional<std::size_t>> spanOf(rails.size());
    const auto spanIndex = [&](std::size_t rail) {
        const auto root = rootOf(rail);
        if (!spanOf[root]) {
            spanOf[root] = layout.spanCount++;
        }
        return *spanOf[root];
    };
    for (std::size_t index = 0; index < rails.size(); ++index) {
        if (active[index]) {
            static_cast<void>(spanIndex(index));
        }
    }
    for (const auto &[siteIndex, port] : abutmentPorts) {
        const auto &site = sites[siteIndex];
        const auto owner = site.portOwners[port];
        const auto &rail = rails[owner];
        const auto *piece = findPiece(catalog, rail.type.value);
        const auto local = std::ranges::find(piece->ports, site.ports[port].port, &CatalogPort::id);
        if (local == piece->ports.end()) {
            continue;
        }
        const auto geometry = positionPort(local->geometry, rail.pose);
        if (!geometry) {
            continue;
        }
        abutted[owner][local == piece->ports.begin() ? 0 : 1] = true;
        layout.abutments.push_back({owner, rail.id, geometry->point, geometry->altitude,
                                    geometry->heading, spanIndex(owner), site.owners});
    }
    for (std::size_t index = 0; index < rails.size(); ++index) {
        if (!active[index]) {
            continue;
        }
        const auto *piece = findPiece(catalog, rails[index].type.value);
        const auto kind = bridgeEligibility(*piece, rails[index].pose);
        layout.decks.push_back({index, rails[index].id, rails[index].pose, *kind, abutted[index][0],
                                abutted[index][1], spanIndex(index)});
    }
    addIntermediatePiers(layout, sites, joints);
    return layout;
}

/**
 * @brief Construit le filtre qui retire les supports automatiques des rails pontés.
 * @param catalog Catalogue partagé, lu pendant l'appel seulement.
 * @param rails Pièces auxquelles s'appliquera computeSupports, lues pendant l'appel seulement.
 * @return Filtre vrai pour un support qui porte un port de rail ponté.
 */
SupportSuppressor bridgeSuppressor(const RailCatalog &catalog, std::span<const PlacedRail> rails) {
    auto active = activeBridges(catalog, rails);
    return [active = std::move(active)](const SupportSite &site) {
        return carriesBridge(site, active);
    };
}

/**
 * @brief Calcule l'empreinte au sol de la pile d'un port d'about, dans le monde.
 * @param abutment Port d'about positionné.
 * @return Rectangle de quatre sommets tourné selon le cap du port.
 */
std::array<RailPoint, 4> pierFootprint(const BridgeAbutment &abutment) noexcept {
    std::array<RailPoint, 4> corners{
        RailPoint{kPierHalfWidth, -kPierHalfDepth}, RailPoint{-kPierHalfWidth, -kPierHalfDepth},
        RailPoint{-kPierHalfWidth, kPierHalfDepth}, RailPoint{kPierHalfWidth, kPierHalfDepth}};
    for (auto &corner : corners) {
        corner = rotateRailPoint(corner, abutment.heading);
        corner.x += abutment.point.x;
        corner.z += abutment.point.z;
    }
    return corners;
}

} // namespace tinytracks::railway
