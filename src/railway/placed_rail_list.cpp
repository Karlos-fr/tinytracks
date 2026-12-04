/**
 * @file placed_rail_list.cpp
 * @brief Implémente les ajouts, déplacements, recherches et retraits des pièces posées.
 */
#include "placed_rail_list.hpp"

#include "core/flat_board.hpp"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace {

/** @brief Limite du plateau convertie dans l'unité entière des poses. */
constexpr std::int64_t kBoardPoseLimit =
    static_cast<std::int64_t>(tinytracks::core::FlatBoard::kHalfExtent) *
    tinytracks::railway::kPoseScale;

/**
 * @brief Compare deux poses quantifiées sans tolérance géométrique supplémentaire.
 * @param first Première pose valide.
 * @param second Seconde pose valide.
 * @return Vrai si tous les champs sérialisables sont identiques.
 */
[[nodiscard]] bool samePose(tinytracks::railway::RailPose first,
                            tinytracks::railway::RailPose second) noexcept {
    return first.x == second.x && first.z == second.z && first.altitude == second.altitude &&
           first.heading == second.heading;
}

} // namespace

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/**
 * @brief Ajoute un rail après validation du type, de la pose et des limites.
 * @param type Identifiant de catalogue copié dans la nouvelle instance.
 * @param pose Pose quantifiée dont le pivot doit appartenir au plateau.
 * @param seed Graine de variété d'un arbre (N4.2), nulle pour les autres pièces.
 * @return Identifiant stable créé, ou erreur métier sans modification de la liste.
 */
std::expected<core::InstanceId, RailPlacementError>
PlacedRailList::add(core::TypeId type, RailPose pose, std::uint32_t seed) {
    if (!type.valid()) {
        return std::unexpected(RailPlacementError::InvalidType);
    }
    if (!validPose(pose)) {
        return std::unexpected(RailPlacementError::InvalidPose);
    }
    if (pose.x < -kBoardPoseLimit || pose.x > kBoardPoseLimit || pose.z < -kBoardPoseLimit ||
        pose.z > kBoardPoseLimit) {
        return std::unexpected(RailPlacementError::OutOfBounds);
    }
    if (std::ranges::any_of(rails_,
                            [pose](const PlacedRail &rail) { return samePose(rail.pose, pose); })) {
        return std::unexpected(RailPlacementError::DuplicatePose);
    }
    if (rails_.size() >= kCapacity) {
        return std::unexpected(RailPlacementError::CapacityReached);
    }
    if (!nextId_.valid()) {
        return std::unexpected(RailPlacementError::IdExhausted);
    }
    const auto id = nextId_;
    rails_.push_back({id, std::move(type), pose, false, seed});
    nextId_.value = id.value == std::numeric_limits<std::uint64_t>::max() ? 0 : id.value + 1;
    return id;
}

/**
 * @brief Ajoute atomiquement un ensemble de rails : tous sont créés, ou aucun.
 * @param pieces Rails à créer (types, poses, drapeaux de pont et graines).
 * @return Identifiants créés dans l'ordre des entrées, ou première erreur sans modification.
 */
std::expected<std::vector<core::InstanceId>, RailPlacementError>
PlacedRailList::addRails(std::span<const PlacedRail> pieces) {
    if (pieces.size() > kCapacity - std::min(rails_.size(), kCapacity)) {
        return std::unexpected(RailPlacementError::CapacityReached);
    }
    // Les ajouts passent par add, qui valide chaque entrée contre les précédentes ; au premier
    // refus, la liste et le compteur d'identifiants sont restaurés.
    const auto savedRails = rails_;
    const auto savedNextId = nextId_;
    std::vector<core::InstanceId> ids;
    ids.reserve(pieces.size());
    for (const auto &piece : pieces) {
        const auto id = add(piece.type, piece.pose, piece.seed);
        if (!id) {
            rails_ = savedRails;
            nextId_ = savedNextId;
            return std::unexpected(id.error());
        }
        rails_.back().bridged = piece.bridged;
        ids.push_back(*id);
    }
    return ids;
}

/**
 * @brief Retire l'instance désignée sans réutiliser son identifiant.
 * @param id Identifiant stable du rail à retirer.
 * @return Succès ou erreur NotFound sans modification de la liste.
 */
std::expected<void, RailPlacementError> PlacedRailList::remove(core::InstanceId id) noexcept {
    const auto rail = std::ranges::find(rails_, id, &PlacedRail::id);
    if (rail == rails_.end()) {
        return std::unexpected(RailPlacementError::NotFound);
    }
    rails_.erase(rail);
    return {};
}

/**
 * @brief Déplace atomiquement un ensemble d'instances en conservant leurs identifiants.
 * @param moved Nouvelles poses, une entrée au plus par identifiant.
 * @return Succès, ou erreur (NotFound, InvalidPose, OutOfBounds, DuplicatePose) sans effet.
 */
std::expected<void, RailPlacementError>
PlacedRailList::moveRails(std::span<const PlacedRail> moved) {
    // Validation complète sur une copie : la liste n'est remplacée qu'en cas de succès.
    std::vector<PlacedRail> next = rails_;
    std::vector<bool> touched(next.size(), false);
    for (const auto &entry : moved) {
        const auto rail = std::ranges::find(next, entry.id, &PlacedRail::id);
        if (rail == next.end()) {
            return std::unexpected(RailPlacementError::NotFound);
        }
        const auto index = static_cast<std::size_t>(rail - next.begin());
        if (touched[index]) {
            return std::unexpected(RailPlacementError::DuplicatePose);
        }
        if (!validPose(entry.pose)) {
            return std::unexpected(RailPlacementError::InvalidPose);
        }
        if (entry.pose.x < -kBoardPoseLimit || entry.pose.x > kBoardPoseLimit ||
            entry.pose.z < -kBoardPoseLimit || entry.pose.z > kBoardPoseLimit) {
            return std::unexpected(RailPlacementError::OutOfBounds);
        }
        touched[index] = true;
        rail->pose = entry.pose;
    }
    for (std::size_t first = 0; first < next.size(); ++first) {
        if (!touched[first]) {
            continue;
        }
        for (std::size_t second = 0; second < next.size(); ++second) {
            if (second != first && samePose(next[first].pose, next[second].pose)) {
                return std::unexpected(RailPlacementError::DuplicatePose);
            }
        }
    }
    rails_ = std::move(next);
    return {};
}

/**
 * @brief Remplace les rails par ceux d'un instantané de l'historique, sans faire reculer le
 *        prochain identifiant.
 * @param snapshot Liste valide enregistrée plus tôt.
 * @return Aucun (void).
 */
void PlacedRailList::restoreSnapshot(const PlacedRailList &snapshot) {
    rails_ = snapshot.rails_;
    // Zéro signale l'épuisement des identifiants : il l'emporte, sinon le plus grand des deux.
    if (nextId_.value != 0 && snapshot.nextId_.value != 0) {
        nextId_.value = std::max(nextId_.value, snapshot.nextId_.value);
    } else {
        nextId_.value = 0;
    }
}

/**
 * @brief Pose ou retire atomiquement le drapeau « pont » d'un ensemble d'instances.
 * @param ids Instances concernées ; les doublons sont permis.
 * @param bridged Nouvel état du drapeau.
 * @return Succès, ou NotFound sans effet.
 */
std::expected<void, RailPlacementError>
PlacedRailList::setBridged(std::span<const core::InstanceId> ids, bool bridged) {
    for (const auto id : ids) {
        if (find(id) == nullptr) {
            return std::unexpected(RailPlacementError::NotFound);
        }
    }
    for (auto &rail : rails_) {
        if (std::ranges::find(ids, rail.id) != ids.end()) {
            rail.bridged = bridged;
        }
    }
    return {};
}

/**
 * @brief Recherche linéairement une instance par son identifiant stable.
 * @param id Identifiant du rail recherché.
 * @return Pointeur non propriétaire valide jusqu'à une modification de la liste, ou nullptr.
 */
const PlacedRail *PlacedRailList::find(core::InstanceId id) const noexcept {
    const auto rail = std::ranges::find(rails_, id, &PlacedRail::id);
    return rail == rails_.end() ? nullptr : &*rail;
}

/**
 * @brief Expose les rails dans leur ordre d'ajout relatif.
 * @param none Aucun paramètre.
 * @return Vue en lecture seule invalidée par la prochaine modification de la liste.
 */
std::span<const PlacedRail> PlacedRailList::rails() const noexcept {
    return rails_;
}

/**
 * @brief Retourne le nombre actuel de rails posés.
 * @param none Aucun paramètre.
 * @return Taille comprise entre zéro et kCapacity.
 */
std::size_t PlacedRailList::size() const noexcept {
    return rails_.size();
}

} // namespace tinytracks::railway
