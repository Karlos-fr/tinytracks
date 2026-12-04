/**
 * @file placed_rail_list.hpp
 * @brief Déclare la liste bornée des pièces posées sur le plateau (rails, routes, décors).
 */
#pragma once

#include "core/identifiers.hpp"
#include "railway/rail_pose.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/**
 * @brief Pièce posée (rail, route, passage à niveau ou décor), indépendante du catalogue chargé
 *        et du moteur graphique.
 */
struct PlacedRail {
    /** @brief Identifiant persistant de cette instance. */
    core::InstanceId id;
    /** @brief Identifiant stable de sa définition dans le catalogue. */
    core::TypeId type;
    /** @brief Position et orientation quantifiées sur le plateau. */
    RailPose pose;
    /**
     * @brief Drapeau « pont » (P6.F) : vrai si la pièce est habillée en pont au lieu d'un viaduc
     *        sur supports. Il n'a d'effet que sur une pièce éligible (bridgeEligibility) ; il suit
     *        l'instance (déplacement, collage) et disparaît avec elle.
     */
    bool bridged{false};
    /**
     * @brief Graine de variété d'un arbre (N4.2) : elle choisit sa variante et fait varier sa
     *        hauteur, son ampleur, son inclinaison, sa rotation et sa nuance ; elle suit
     *        l'instance (déplacement, collage, historique) et est sauvegardée avec le circuit.
     *        Nulle pour les autres pièces.
     */
    std::uint32_t seed{0};
};

/** @brief Échecs métier possibles lors de la modification de la liste. */
enum class RailPlacementError : std::uint8_t {
    /** @brief Identifiant de type absent ou mal formé. */
    InvalidType,
    /** @brief Pose mal formée ou hors des limites techniques. */
    InvalidPose,
    /** @brief Pivot situé hors du plateau jouable. */
    OutOfBounds,
    /** @brief Une instance occupe déjà exactement cette pose. */
    DuplicatePose,
    /** @brief La liste contient déjà kCapacity pièces. */
    CapacityReached,
    /** @brief Tous les identifiants persistants ont été consommés. */
    IdExhausted,
    /** @brief L'instance demandée n'existe pas dans la liste. */
    NotFound,
};

/** @brief Liste linéaire des pièces posées (rails, routes, décors), dans leur ordre de pose. */
class PlacedRailList {
public:
    /**
     * @brief Nombre maximal de pièces posées sur le plateau, toutes familles confondues : porté
     *        de 512 à 2 048 en N4.5 pour les forêts du pinceau (un arbre est une pièce).
     */
    static constexpr std::size_t kCapacity{2048};

    /**
     * @brief Ajoute un rail après validation du type, de la pose et des limites.
     * @param type Identifiant de catalogue copié dans la nouvelle instance.
     * @param pose Pose quantifiée dont le pivot doit appartenir au plateau.
     * @param seed Graine de variété d'un arbre (N4.2), nulle pour les autres pièces.
     * @return Identifiant stable créé, ou erreur métier sans modification de la liste.
     */
    [[nodiscard]] std::expected<core::InstanceId, RailPlacementError>
    add(core::TypeId type, RailPose pose, std::uint32_t seed = 0);

    /**
     * @brief Ajoute atomiquement un ensemble de rails : tous sont créés, ou aucun.
     *
     * Seuls le type, la pose et le drapeau « pont » de chaque entrée sont lus ; l'identifiant
     * fourni est ignoré et un nouvel identifiant est attribué à chaque rail, dans l'ordre des
     * entrées (un collage reproduit donc les ponts copiés). Les contrôles sont
     * ceux de add, y compris entre les nouvelles entrées ; la capacité est vérifiée d'emblée.
     * @param pieces Rails à créer (types et poses).
     * @return Identifiants créés dans l'ordre des entrées, ou première erreur sans modification.
     */
    [[nodiscard]] std::expected<std::vector<core::InstanceId>, RailPlacementError>
    addRails(std::span<const PlacedRail> pieces);

    /**
     * @brief Retire l'instance désignée sans réutiliser son identifiant.
     * @param id Identifiant stable du rail à retirer.
     * @return Succès ou erreur NotFound sans modification de la liste.
     */
    [[nodiscard]] std::expected<void, RailPlacementError> remove(core::InstanceId id) noexcept;

    /**
     * @brief Déplace atomiquement un ensemble d'instances en conservant leurs identifiants.
     *
     * Seuls l'identifiant et la pose de chaque entrée sont lus : le type et le drapeau « pont »
     * d'une instance sont conservés. Les contrôles sont ceux de add (pose valide, pivot dans le plateau, aucune pose
     * identique à celle d'une autre instance, déplacée ou non) ; au premier refus, rien n'est
     * modifié. L'ordre de la liste est conservé.
     * @param moved Nouvelles poses, une entrée au plus par identifiant.
     * @return Succès, ou erreur (NotFound, InvalidPose, OutOfBounds, DuplicatePose) sans effet.
     */
    [[nodiscard]] std::expected<void, RailPlacementError>
    moveRails(std::span<const PlacedRail> moved);

    /**
     * @brief Pose ou retire atomiquement le drapeau « pont » d'un ensemble d'instances.
     *
     * Aucune règle d'éligibilité ni de conflit n'est vérifiée ici : c'est le rôle de la commande
     * pont ou viaduc de l'éditeur. Au premier identifiant inconnu, rien n'est modifié.
     * @param ids Instances concernées ; les doublons sont permis.
     * @param bridged Nouvel état du drapeau.
     * @return Succès, ou NotFound sans effet.
     */
    [[nodiscard]] std::expected<void, RailPlacementError>
    setBridged(std::span<const core::InstanceId> ids, bool bridged);

    /**
     * @brief Recherche linéairement une instance par son identifiant stable.
     * @param id Identifiant du rail recherché.
     * @return Pointeur non propriétaire valide jusqu'à une modification de la liste, ou nullptr.
     */
    [[nodiscard]] const PlacedRail *find(core::InstanceId id) const noexcept;

    /**
     * @brief Expose les rails dans leur ordre d'ajout relatif.
     * @param none Aucun paramètre.
     * @return Vue en lecture seule invalidée par la prochaine modification de la liste.
     */
    [[nodiscard]] std::span<const PlacedRail> rails() const noexcept;

    /**
     * @brief Retourne le nombre actuel de pièces posées.
     * @param none Aucun paramètre.
     * @return Taille comprise entre zéro et kCapacity.
     */
    [[nodiscard]] std::size_t size() const noexcept;

    /**
     * @brief Remplace les rails par ceux d'un instantané de l'historique (P7.B), sans jamais
     *        faire reculer le prochain identifiant : un identifiant retiré par une annulation
     *        n'est pas réattribué, ce qui protège les états indexés par instance.
     * @param snapshot Liste valide enregistrée plus tôt.
     * @return Aucun (void).
     */
    void restoreSnapshot(const PlacedRailList &snapshot);

private:
    /** @brief Stockage linéaire unique des instances posées. */
    std::vector<PlacedRail> rails_;
    /** @brief Prochain identifiant monotone, zéro après épuisement. */
    core::InstanceId nextId_{1};
};

} // namespace tinytracks::railway
