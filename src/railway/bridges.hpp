/**
 * @file bridges.hpp
 * @brief Déclare le pont modulaire (P6.F) : éligibilité des rails, portées, ports d'about,
 *        piles composées, panneaux du pont à treillis et règle de superposition au-dessus d'un
 *        rail ponté.
 */
#pragma once

#include "core/identifiers.hpp"
#include "railway/altitude.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_pose.hpp"
#include "railway/supports.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Définition de pièce du catalogue, définie dans rail_catalog.hpp ; déclarée ici pour que
 *        l'interface de rendu n'en dépende pas.
 */
struct CatalogPiece;

/**
 * @brief Épaisseur du tablier sous le dessous des traverses, en plaques (DECK_PLATES du
 *        générateur art/prototypes/bridge) : dessous des longerons à y = -0,15.
 */
inline constexpr Plates kBridgeDeckPlates{3};

/** @brief Hauteur minimale d'une pile, en plaques : pied et chapiteau de 4 plaques chacun. */
inline constexpr Plates kMinPierPlates{8};

/**
 * @brief Altitude minimale des traverses d'un rail ponté, en plaques : pile de kMinPierPlates
 *        sous un tablier de kBridgeDeckPlates.
 */
inline constexpr Plates kMinBridgeAltitudePlates{kMinPierPlates + kBridgeDeckPlates};

/**
 * @brief Séparation minimale entre un rail ponté et une voie qui passe au-dessus, en plaques.
 *
 * Le style n'est qu'un réglage visuel : l'enveloppe retenue est la plus haute des deux styles,
 * celle du pont à treillis traversant (membrure haute jusqu'à 2,195 unités au-dessus du dessous
 * des traverses, soit 43,9 plaques), arrondie à 44 plaques, plus une plaque de jeu. Le bois ne
 * monte qu'à 0,405 unité.
 */
inline constexpr Plates kBridgeClearancePlates{45};

/** @brief Demi-largeur du pied de pile, perpendiculairement à la voie (X local), en unités. */
inline constexpr double kPierHalfWidth{0.84};

/** @brief Demi-profondeur du pied de pile, le long de la voie (Z local), en unités. */
inline constexpr double kPierHalfDepth{0.32};
/**
 * @brief Nombre maximal de rails pontés entre deux appuis (P6.K) : au-delà, la portée reçoit des
 *        piles intermédiaires régulièrement réparties sur ses raccords internes.
 */
inline constexpr std::size_t kBridgePierSpanRails{4};

/**
 * @brief Donne la séparation verticale minimale entre deux voies superposées.
 *
 * Sans pont dessous, c'est la règle de P6.C (kMinStackSeparationPlates, un étage moins le
 * tablier de la voie inférieure). Au-dessus d'un rail ponté, c'est kBridgeClearancePlates (45),
 * augmenté du tablier de kBridgeDeckPlates (3) si la voie supérieure est elle-même pontée : 48.
 * @param lowerBridged Vrai si la voie inférieure est pontée (drapeau actif).
 * @param upperBridged Vrai si la voie supérieure est pontée (drapeau actif).
 * @return Séparation minimale entre altitudes de traverses, en plaques.
 */
[[nodiscard]] constexpr Plates stackSeparationPlates(bool lowerBridged,
                                                     bool upperBridged) noexcept {
    if (!lowerBridged) {
        return kMinStackSeparationPlates;
    }
    return kBridgeClearancePlates + (upperBridged ? kBridgeDeckPlates : 0);
}

/** @brief Motifs de refus de la commande pont ou viaduc. */
enum class BridgeError : std::uint8_t {
    /** @brief Aucune pièce sélectionnée. */
    EmptySelection,
    /** @brief Aiguillage, croisement ou type inconnu : rien à habiller. */
    UnsupportedPiece,
    /** @brief Pièce en pente (rampe) : le tablier est horizontal. */
    Sloped,
    /** @brief Traverses sous kMinBridgeAltitudePlates : aucune pile n'y tient. */
    TooLow,
    /** @brief Une pile tomberait sur une voie inférieure (ou une voie traverserait une pile). */
    PierConflict,
    /** @brief Retour au viaduc : un support automatique tomberait sur une voie inférieure. */
    SupportConflict,
    /** @brief Une voie passe au-dessus sans la séparation kBridgeClearancePlates. */
    Clearance,
};

/** @brief Gabarit de la travée d'un rail ponté. */
enum class BridgeDeckKind : std::uint8_t {
    /** @brief Droit de 2 unités (rail.straight). */
    Straight,
    /** @brief Courbe R40 de 22,5 degrés (rail.curve_r40). */
    CurveR40,
    /** @brief Courbe R56 de 22,5 degrés (rail.curve_r56). */
    CurveR56,
    /** @brief Courbe R72 de 11,25 degrés (rail.curve_r72). */
    CurveR72,
    /** @brief Courbe R88 de 11,25 degrés (rail.curve_r88). */
    CurveR88,
    /** @brief Courbe R104 de 11,25 degrés (rail.curve_r104). */
    CurveR104,
    /** @brief Courbe R120 de 11,25 degrés (rail.curve_r120). */
    CurveR120,
};

/** @brief Gabarit habillable d'une pièce : son identifiant et le nom de sa travée. */
struct BridgeDeckModel {
    /** @brief Identifiant catalogue de la pièce habillée. */
    std::string_view piece;
    /** @brief Nom de la travée dans les GLB, après le préfixe de style (bridge_ ou bridge_tb_). */
    std::string_view span;
};

/**
 * @brief Pièces habillables d'un pont, dans l'ordre de BridgeDeckKind. La R32 n'y figure pas :
 *        le gabarit des véhicules n'y laisse pas la marge exigée entre les poutres.
 */
inline constexpr std::array<BridgeDeckModel, 7> kBridgeDeckModels{
    BridgeDeckModel{"rail.straight", "span"},
    BridgeDeckModel{"rail.curve_r40", "span_curve_r40"},
    BridgeDeckModel{"rail.curve_r56", "span_curve_r56"},
    BridgeDeckModel{"rail.curve_r72", "span_curve_r72"},
    BridgeDeckModel{"rail.curve_r88", "span_curve_r88"},
    BridgeDeckModel{"rail.curve_r104", "span_curve_r104"},
    BridgeDeckModel{"rail.curve_r120", "span_curve_r120"}};

static_assert(static_cast<std::size_t>(BridgeDeckKind::CurveR120) + 1 == kBridgeDeckModels.size(),
              "un gabarit de pont par valeur de BridgeDeckKind");

/** @brief Panneau du pont à treillis traversant choisi pour un rail selon ses ports d'about. */
enum class TrussPanel : std::uint8_t {
    /** @brief Aucun port d'about : panneau courant (suffixe vide). */
    Through,
    /** @brief Port d'entrée (port 0) seul d'about : montant incliné au port 0 (« _end »). */
    End,
    /** @brief Port de sortie (port 1) seul d'about : montant incliné au port 1 (« _exit »). */
    Exit,
    /** @brief Deux ports d'about : pont d'un seul rail (« _single »). */
    Single,
};

/**
 * @brief Donne le gabarit de travée d'une pièce éligible au pont.
 * @param piece Définition validée.
 * @param pose Pose de l'instance (altitude des traverses).
 * @return Gabarit, ou motif d'inéligibilité : UnsupportedPiece (aiguillage, croisement, type
 *         sans travée), Sloped (rampe), TooLow (altitude inférieure à kMinBridgeAltitudePlates).
 */
[[nodiscard]] std::expected<BridgeDeckKind, BridgeError>
bridgeEligibility(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Indique si une pièce posée est effectivement habillée en pont.
 * @param piece Définition validée de la pièce.
 * @param rail Instance posée.
 * @return Vrai si son drapeau est posé et qu'elle est éligible ; un drapeau sur une pièce
 *         inéligible reste sans effet (viaduc).
 */
[[nodiscard]] bool bridgeActive(const CatalogPiece &piece, const PlacedRail &rail);

/**
 * @brief Donne le panneau du pont à treillis d'après les ports d'about d'un rail.
 * @param entryAbutment Vrai si le port d'entrée (port 0) est un port d'about.
 * @param exitAbutment Vrai si le port de sortie (port 1) est un port d'about.
 * @return Through, End, Exit ou Single ; le choix dépend des ports, pas du sens de parcours.
 */
[[nodiscard]] constexpr TrussPanel trussPanel(bool entryAbutment, bool exitAbutment) noexcept {
    if (entryAbutment && exitAbutment) {
        return TrussPanel::Single;
    }
    if (entryAbutment) {
        return TrussPanel::End;
    }
    return exitAbutment ? TrussPanel::Exit : TrussPanel::Through;
}

/**
 * @brief Donne le suffixe stable du fichier GLB d'un panneau à treillis.
 * @param panel Panneau connu.
 * @return Chaîne vide, « _end », « _exit » ou « _single ».
 */
[[nodiscard]] std::string_view trussPanelSuffix(TrussPanel panel) noexcept;

/** @brief Éléments empilables d'une pile de pont, communs aux deux styles. */
enum class PierElement : std::uint8_t {
    /** @brief Pied de 4 plaques, à la base de toute pile. */
    Foot,
    /** @brief Élément d'étage de 40 plaques. */
    Storey,
    /** @brief Élément de fût de 4 plaques. */
    Element,
    /** @brief Cale d'une plaque. */
    Shim,
    /** @brief Chapiteau de 4 plaques, sommet de toute pile. */
    Cap,
};

/** @brief Nombre d'éléments distincts d'une pile. */
inline constexpr std::size_t kPierElementCount{5};

/** @brief Tous les éléments de pile, dans l'ordre de PierElement. */
inline constexpr std::array<PierElement, kPierElementCount> kPierElements{
    PierElement::Foot, PierElement::Storey, PierElement::Element, PierElement::Shim,
    PierElement::Cap};

/**
 * @brief Hauteur nominale d'un élément de pile.
 * @param element Élément connu.
 * @return Hauteur en plaques (4, 40, 4, 1 ou 4).
 */
[[nodiscard]] constexpr Plates pierElementPlates(PierElement element) noexcept {
    switch (element) {
    case PierElement::Foot:
    case PierElement::Element:
    case PierElement::Cap:
        return 4;
    case PierElement::Storey:
        return kStoreyPlates;
    case PierElement::Shim:
        return 1;
    }
    return 0;
}

/**
 * @brief Donne le suffixe stable du fichier GLB d'un élément de pile (après « bridge_pier_ » ou
 *        « bridge_tb_pier_ »).
 * @param element Élément connu.
 * @return « foot », « storey », « element », « shim » ou « cap ».
 */
[[nodiscard]] std::string_view pierElementName(PierElement element) noexcept;

/** @brief Élément placé dans une pile, avec sa base. */
struct PierLayer {
    /** @brief Élément empilé. */
    PierElement element{PierElement::Foot};
    /** @brief Altitude du bas de l'élément, en plaques au-dessus du plateau. */
    Plates base{};

    /**
     * @brief Compare deux éléments placés.
     * @param other Élément placé comparé.
     * @return Vrai si l'élément et la base sont identiques.
     */
    [[nodiscard]] constexpr bool operator==(const PierLayer &other) const noexcept = default;
};

/**
 * @brief Donne la hauteur de la pile d'un pont dont les traverses sont à une altitude donnée.
 * @param altitude Altitude A des traverses, en plaques.
 * @return H = A - kBridgeDeckPlates (pier_height du générateur) : dessus du chapiteau sous les
 *         longerons.
 */
[[nodiscard]] constexpr Plates pierHeight(Plates altitude) noexcept {
    return altitude - kBridgeDeckPlates;
}

/**
 * @brief Compose une pile de hauteur donnée, du bas vers le haut.
 *
 * Reprise à l'identique de compose() de art/prototypes/bridge/generate.py : rien sous
 * kMinPierPlates ; sinon le pied à la base 0, puis R = H - 8 plaques de fût en R / 40 étages,
 * (R mod 40) / 4 éléments et R mod 4 cales, empilés dans cet ordre, et le chapiteau à la base
 * H - 4. La pile est jointive et culmine exactement à H plaques.
 * @param height Hauteur H du dessus du chapiteau, en plaques.
 * @return Éléments ordonnés du bas vers le haut, vide si height < kMinPierPlates.
 */
[[nodiscard]] std::vector<PierLayer> composePier(Plates height);

/** @brief Rail ponté et son habillage, dans l'ordre de la liste donnée. */
struct BridgeDeck {
    /** @brief Index du rail dans la liste donnée à computeBridgeLayout. */
    std::size_t rail{};
    /** @brief Identifiant de l'instance (éventuellement provisoire pour un collage). */
    core::InstanceId id;
    /** @brief Pose du rail : la travée et le panneau se posent avec elle, sans autre rotation. */
    RailPose pose;
    /** @brief Gabarit de la travée. */
    BridgeDeckKind kind{BridgeDeckKind::Straight};
    /** @brief Vrai si le port d'entrée (port 0) est un port d'about. */
    bool entryAbutment{};
    /** @brief Vrai si le port de sortie (port 1) est un port d'about. */
    bool exitAbutment{};
    /** @brief Index de la portée (composante connexe des rails pontés raccordés). */
    std::size_t span{};
};

/**
 * @brief Port d'about d'une portée : extrémité du pont (style bois) et pile.
 *
 * Un port est d'about s'il ne touche pas un autre rail ponté : il est libre, ou raccordé à un
 * viaduc ou à une pièce inéligible. Sa pile est centrée sur le port, de hauteur
 * pierHeight(altitude), et porte aussi le rail voisin.
 */
struct BridgeAbutment {
    /** @brief Index du rail ponté propriétaire du port dans la liste donnée. */
    std::size_t rail{};
    /** @brief Identifiant du rail ponté propriétaire. */
    core::InstanceId id;
    /** @brief Point du port, centre de la pile, en unités du monde. */
    RailPoint point;
    /** @brief Altitude A des traverses au port, en plaques. */
    Plates altitude{};
    /** @brief Tangente sortante du port (hors du pont), en pas de 11,25 degrés. */
    unsigned heading{};
    /** @brief Index de la portée. */
    std::size_t span{};
    /**
     * @brief Index des pièces qui ont un port en ce point (rail ponté et éventuel voisin) ; elles
     *        ne sont jamais en conflit avec la pile.
     */
    std::vector<std::size_t> owners;
    /**
     * @brief Vrai pour une pile intermédiaire (P6.K), sous un raccord interne d'une longue
     *        portée : pas d'extrémité de pont, le tablier et le treillis continuent au-dessus.
     */
    bool intermediate{};
};

/** @brief Habillage complet des ponts d'un ensemble de pièces. */
struct BridgeLayout {
    /** @brief Rails pontés, dans l'ordre de la liste. */
    std::vector<BridgeDeck> decks;
    /**
     * @brief Piles : d'abord les ports d'about (une pile et une extrémité chacun, dans l'ordre des
     *        supports), puis les piles intermédiaires des longues portées.
     */
    std::vector<BridgeAbutment> abutments;
    /** @brief Supports automatiques restants (aucun sous un port de rail ponté). */
    std::vector<SupportSite> supports;
    /** @brief Nombre de portées. */
    std::size_t spanCount{};
};

/**
 * @brief Calcule les portées, ports d'about, piles et supports restants d'un ensemble de pièces.
 *
 * Les supports sont ceux de computeSupports : un site qui porte un port de rail ponté actif
 * (bridgeActive) est supprimé. S'il porte deux ports pontés, c'est un raccord interne et les deux
 * rails appartiennent à la même portée ; s'il n'en porte qu'un, c'est un port d'about, qui reçoit
 * une pile (et une extrémité dans le style bois). Une portée de plus de kBridgePierSpanRails
 * rails reçoit des piles intermédiaires sur ses raccords internes, réparties pour qu'aucune
 * travée n'en dépasse kBridgePierSpanRails ; une portée refermée en boucle (sans about) en reçoit
 * au moins une. Les portées sont numérotées dans l'ordre de leur premier rail. Les index désignent la liste donnée, si bien que des identifiants
 * provisoires en double (collage) restent sans ambiguïté.
 * @param catalog Catalogue partagé contenant ports et routes.
 * @param rails Pièces posées ou hypothétiques, dans un ordre stable.
 * @return Habillage déterministe.
 */
[[nodiscard]] BridgeLayout computeBridgeLayout(const RailCatalog &catalog,
                                               std::span<const PlacedRail> rails);

/**
 * @brief Construit le filtre qui retire les supports automatiques des rails pontés.
 *
 * L'état « pont actif » de chaque pièce est calculé une fois et copié dans le filtre, qui est
 * lié aux index de la liste donnée (SupportSite::portOwners) : il ne doit servir qu'à
 * computeSupports sur cette même liste.
 * @param catalog Catalogue partagé, lu pendant l'appel seulement.
 * @param rails Pièces auxquelles s'appliquera computeSupports, lues pendant l'appel seulement.
 * @return Filtre vrai pour un support qui porte un port de rail ponté (raccord interne ou
 *         about, où la pile le remplace).
 */
[[nodiscard]] SupportSuppressor bridgeSuppressor(const RailCatalog &catalog,
                                                 std::span<const PlacedRail> rails);

/**
 * @brief Calcule l'empreinte au sol de la pile d'un port d'about, dans le monde.
 * @param abutment Port d'about positionné.
 * @return Rectangle de quatre sommets (X local ±kPierHalfWidth, Z local ±kPierHalfDepth), tourné
 *         selon le cap du port.
 */
[[nodiscard]] std::array<RailPoint, 4> pierFootprint(const BridgeAbutment &abutment) noexcept;

} // namespace tinytracks::railway
