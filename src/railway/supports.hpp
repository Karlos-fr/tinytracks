/**
 * @file supports.hpp
 * @brief Déclare les supports automatiques des voies en hauteur : composition d'une pile
 *        d'éléments, emplacement d'un support sous chaque raccord en hauteur et empreinte au sol.
 */
#pragma once

#include "railway/altitude.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/port_reference.hpp"
#include "railway/rail_pose.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Catalogue partagé des pièces, défini dans rail_catalog.hpp ; déclaré ici pour que
 *        l'interface de rendu n'en dépende pas (le catalogue tire nlohmann::json).
 */
struct RailCatalog;

/**
 * @brief Éléments empilables d'un support, communs à tous les styles d'ouvrage.
 *
 * Chaque élément a son origine au milieu de l'axe de la voie, au bas de l'élément ; X est
 * perpendiculaire à la voie et Z la suit (voir art/prototypes/supports/README.md).
 */
enum class SupportElement : std::uint8_t {
    /** @brief Pied (2 plaques), à la base de toute pile d'au moins 4 plaques. */
    Foot,
    /** @brief Élément de colonne d'un étage (40 plaques). */
    ColumnStorey,
    /** @brief Élément de colonne de 4 plaques. */
    Column,
    /** @brief Cale d'une plaque. */
    Shim,
    /** @brief Traverse porteuse (2 plaques), sommet de toute pile d'au moins 4 plaques. */
    Cap,
    /** @brief Cale basse d'une plaque, seule pile des hauteurs de 1 à 3 plaques. */
    Block,
};

/** @brief Nombre d'éléments distincts d'un support. */
inline constexpr std::size_t kSupportElementCount{6};

/** @brief Tous les éléments, dans l'ordre de SupportElement. */
inline constexpr std::array<SupportElement, kSupportElementCount> kSupportElements{
    SupportElement::Foot, SupportElement::ColumnStorey, SupportElement::Column,
    SupportElement::Shim, SupportElement::Cap,          SupportElement::Block};

/**
 * @brief Demi-largeur de l'empreinte au sol d'un support, perpendiculairement à la voie (X
 *        local), en unités du monde : colonnes à ±0,625 plus le demi-pied de 0,15.
 */
inline constexpr double kSupportHalfWidth{0.775};

/**
 * @brief Demi-profondeur de l'empreinte au sol d'un support, le long de la voie (Z local), en
 *        unités du monde : demi-pied de 0,15.
 */
inline constexpr double kSupportHalfDepth{0.15};

/**
 * @brief Hauteur nominale d'un élément de support.
 * @param element Élément connu.
 * @return Hauteur en plaques (2, 40, 4, 1, 2 ou 1).
 */
[[nodiscard]] constexpr Plates supportElementPlates(SupportElement element) noexcept {
    switch (element) {
    case SupportElement::Foot:
        return 2;
    case SupportElement::ColumnStorey:
        return kStoreyPlates;
    case SupportElement::Column:
        return 4;
    case SupportElement::Shim:
        return 1;
    case SupportElement::Cap:
        return 2;
    case SupportElement::Block:
        return 1;
    }
    return 0;
}

/**
 * @brief Donne le suffixe stable du fichier GLB d'un élément (après le préfixe du style).
 * @param element Élément connu.
 * @return « foot », « column_storey », « column », « shim », « cap » ou « block ».
 */
[[nodiscard]] std::string_view supportElementName(SupportElement element) noexcept;

/** @brief Élément placé dans une pile, avec sa base. */
struct SupportLayer {
    /** @brief Élément empilé. */
    SupportElement element{SupportElement::Block};
    /** @brief Altitude du bas de l'élément, en plaques au-dessus du plateau. */
    Plates base{};

    /**
     * @brief Compare deux éléments placés.
     * @param other Élément placé comparé.
     * @return Vrai si l'élément et la base sont identiques.
     */
    [[nodiscard]] constexpr bool operator==(const SupportLayer &other) const noexcept = default;
};

/**
 * @brief Compose la pile d'un support de hauteur donnée, du bas vers le haut.
 *
 * Reprise à l'identique de compose() de art/prototypes/supports/generate.py : rien pour H <= 0 ;
 * H cales basses pour 1 <= H <= 3 ; sinon un pied à la base 0, puis (H - 4) / 40 éléments
 * d'étage, ((H - 4) mod 40) / 4 colonnes de 4 plaques, (H - 4) mod 4 cales d'une plaque à partir
 * de la base 2, et la traverse porteuse à la base H - 2. La pile est jointive, part du plateau et
 * culmine exactement à H plaques.
 * @param height Hauteur du dessus du support, en plaques.
 * @return Éléments ordonnés du bas vers le haut, vide si height <= 0.
 */
[[nodiscard]] std::vector<SupportLayer> composeSupport(Plates height);

/** @brief Support automatique sous un raccord (ou un port libre) en hauteur. */
struct SupportSite {
    /** @brief Point du raccord, centre du support au sol, en unités du monde. */
    RailPoint point;
    /**
     * @brief Hauteur du dessus de la traverse porteuse, en plaques : altitude du port, donc
     *        dessous des traverses de la voie (y = altitude × kPlateHeight).
     */
    Plates height{};
    /** @brief Cap de la voie au raccord (pas de 11,25 degrés) ; Z local du support le suit. */
    unsigned heading{};
    /** @brief Ports qui reposent sur ce support (un pour un port libre, deux pour un raccord). */
    std::vector<PortReference> ports;
    /**
     * @brief Index, dans la liste donnée à computeSupports, des pièces propriétaires de ces
     *        ports, sans doublon ; ces pièces ne sont jamais en conflit avec leur support.
     */
    std::vector<std::size_t> owners;
    /**
     * @brief Index de la pièce propriétaire de chaque port, aligné sur ports (deux pièces d'un
     *        collage peuvent porter le même identifiant provisoire qu'une pièce posée).
     */
    std::vector<std::size_t> portOwners;
};

/**
 * @brief Filtre facultatif des supports : renvoie vrai pour supprimer un support.
 *
 * Point d'extension du pont (P6.F) : un ouvrage qui porte lui-même ses raccords (piles de pont)
 * supprime les supports automatiques sous ses ports (bridgeSuppressor). Un filtre vide garde
 * tous les supports.
 */
using SupportSuppressor = std::function<bool(const SupportSite &)>;

/**
 * @brief Calcule les supports automatiques d'un ensemble de pièces posées.
 *
 * Chaque port dont l'altitude est strictement positive reçoit un support à sa position, à sa
 * propre hauteur et orienté selon son cap. Les ports qui se rejoignent (même point à
 * kJoinTolerance près et même altitude) partagent un seul support. Un port libre en hauteur a
 * aussi le sien. Sur une rampe, chaque raccord a donc un support à sa propre hauteur. Les pièces
 * de type inconnu ou de pose invalide sont ignorées. L'ordre est déterministe : ordre de la liste
 * puis des ports du catalogue du premier port de chaque support.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Pièces posées (ou hypothétiques), dans un ordre stable.
 * @param suppress Filtre facultatif des supports à retirer (pont) ; vide pour tout garder.
 * @return Supports, au plus un par raccord.
 */
[[nodiscard]] std::vector<SupportSite>
computeSupports(const RailCatalog &catalog, std::span<const PlacedRail> rails,
                const SupportSuppressor &suppress = SupportSuppressor{});

/**
 * @brief Calcule l'empreinte au sol d'un support, dans le monde.
 * @param site Support positionné.
 * @return Rectangle de quatre sommets (X local ±kSupportHalfWidth, Z local ±kSupportHalfDepth),
 *         tourné selon le cap du support.
 */
[[nodiscard]] std::array<RailPoint, 4> supportFootprint(const SupportSite &site) noexcept;

} // namespace tinytracks::railway
