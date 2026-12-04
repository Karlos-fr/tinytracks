/**
 * @file editor_controller.cpp
 * @brief Applique les commandes d'édition au circuit et maintient son graphe cohérent.
 */
#include "editor_controller.hpp"

#include "core/flat_board.hpp"
#include "core/math_utils.hpp"
#include "railway/rail_pose.hpp"
#include "world/trees.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <string>
#include <utility>

namespace {

/** @brief Pas de rotation courant de la pièce à poser : 8 × 11,25 degrés, soit un quart de tour. */
constexpr unsigned kRotationStep{8};

/** @brief Pas de rotation fin : 2 × 11,25 degrés, soit l'angle d'une courbe R40. */
constexpr unsigned kFineRotationStep{2};

} // namespace

/** @brief Commandes d'édition du circuit, indépendantes du rendu et des entrées brutes. */
namespace tinytracks::editor {

/**
 * @brief Remplace le catalogue et le circuit, puis reconstruit le graphe.
 * @param catalog Catalogue partagé, possédé ensuite par le contrôleur.
 * @param rails Circuit initial, possédé ensuite par le contrôleur.
 * @return Vrai si le graphe du circuit initial est cohérent ; faux laisse le contrôleur vide.
 */
bool EditorController::load(railway::RailCatalog catalog, railway::PlacedRailList rails) {
    clear();
    catalog_ = std::move(catalog);
    rails_ = std::move(rails);
    if (!refreshNetwork()) {
        clear();
        return false;
    }
    return true;
}

/**
 * @brief Vide le catalogue, le circuit, le graphe et l'état d'édition.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::clear() noexcept {
    catalog_ = {};
    rails_ = {};
    network_ = {};
    bridges_ = {};
    removalRefused_ = false;
    cancel();
    placementHeading_ = 0;
    // Le presse-papiers dépend du catalogue : il est vidé avec lui.
    clipboard_.clear();
    // Une nouvelle session repart de la même suite de graines d'arbres.
    treeSeeds_ = kTreeSeedStart;
    pendingSeed_.reset();
    brushBefore_.reset();
    brushLast_.reset();
    brushEdits_ = 0;
    // Un nouveau catalogue ou une nouvelle session repart sans historique.
    undo_.clear();
    redo_.clear();
}

/**
 * @brief Remplace le circuit entier en gardant le catalogue, comme une étape annulable.
 * @param rails Nouveau circuit, déjà validé.
 * @param fleet Flotte de véhicules d'avant le remplacement, ou absence.
 * @return Vrai si son graphe est cohérent ; faux laisse le circuit précédent intact.
 */
bool EditorController::replaceRails(railway::PlacedRailList rails,
                                    std::optional<simulation::Fleet> fleet) {
    cancel();
    auto before = rails_;
    rails_.restoreSnapshot(rails);
    if (!refreshNetwork()) {
        rails_.restoreSnapshot(before);
        static_cast<void>(refreshNetwork());
        return false;
    }
    remember(std::move(before), true, std::move(fleet));
    return true;
}

/**
 * @brief Enregistre une modification de la flotte de véhicules comme une étape annulable.
 * @param before Flotte avant la modification.
 * @return Aucun (void).
 */
void EditorController::rememberFleet(simulation::Fleet before) {
    remember(rails_, false, std::move(before));
}

/**
 * @brief Joint une flotte à la dernière étape enregistrée, si elle n'en porte pas.
 * @param before Flotte avant la modification.
 * @return Vrai si la flotte a été jointe à l'étape.
 */
bool EditorController::attachFleet(simulation::Fleet before) {
    if (undo_.empty() || undo_.back().fleet || undo_.back().replacement) {
        return false;
    }
    undo_.back().fleet = std::move(before);
    return true;
}

/**
 * @brief Annule la dernière modification du circuit ou de la flotte.
 * @param fleet Flotte courante, échangée avec celle de l'étape si elle en porte une.
 * @return Nature de l'étape annulée, None s'il n'y en avait pas.
 */
HistoryStep EditorController::undo(simulation::Fleet *fleet) {
    return travel(undo_, redo_, fleet);
}

/**
 * @brief Rétablit la dernière modification annulée.
 * @param fleet Flotte courante, échangée avec celle de l'étape si elle en porte une.
 * @return Nature de l'étape rétablie, None s'il n'y en avait pas.
 */
HistoryStep EditorController::redo(simulation::Fleet *fleet) {
    return travel(redo_, undo_, fleet);
}

/**
 * @brief Indique si une modification peut être annulée.
 * @param none Aucun paramètre.
 * @return Vrai si l'historique n'est pas vide.
 */
bool EditorController::canUndo() const noexcept {
    return !undo_.empty();
}

/**
 * @brief Indique si une modification annulée peut être rétablie.
 * @param none Aucun paramètre.
 * @return Vrai jusqu'à la prochaine modification nouvelle du circuit.
 */
bool EditorController::canRedo() const noexcept {
    return !redo_.empty();
}

/**
 * @brief Enregistre l'état précédent d'une modification réussie.
 * @param before Rails avant la modification.
 * @param replacement Vrai pour un remplacement du circuit entier.
 * @param fleet Flotte avant la modification, ou absence.
 * @return Aucun (void).
 */
void EditorController::remember(railway::PlacedRailList before, bool replacement,
                                std::optional<simulation::Fleet> fleet) {
    if (undo_.size() >= kHistoryLimit) {
        undo_.erase(undo_.begin());
    }
    undo_.push_back({std::move(before), replacement, std::move(fleet)});
    redo_.clear();
}

/**
 * @brief Passe d'une pile de l'historique à l'autre.
 * @param from Pile dont le sommet est restauré.
 * @param to Pile qui reçoit le circuit courant.
 * @param fleet Flotte courante, ou nullptr.
 * @return Nature de l'étape, None si from est vide.
 */
HistoryStep EditorController::travel(std::vector<HistoryEntry> &from, std::vector<HistoryEntry> &to,
                                     simulation::Fleet *fleet) {
    if (from.empty()) {
        return HistoryStep::None;
    }
    // Un déplacement ou un collage en cours porte des poses calculées sur le circuit qui va
    // changer : il est abandonné, comme la sélection. La pièce en main est gardée (on annule
    // une pose pour reposer aussitôt la même pièce) ; son aperçu est recalculé à l'image
    // suivante.
    cancelMove();
    selection_.clear();
    preview_.reset();
    candidate_.reset();
    resetMagnet();
    // Un coup de pinceau interrompu par Annuler : ses arbres font partie du circuit courant,
    // empilé dans l'autre pile ; il ne doit pas enregistrer une seconde étape à sa fin.
    brushBefore_.reset();
    brushLast_.reset();
    brushEdits_ = 0;
    auto entry = std::move(from.back());
    from.pop_back();
    // Une flotte enregistrée est échangée avec la flotte courante : l'autre pile reçoit celle
    // qu'on quitte, pour que Rétablir (ou Annuler) la retrouve.
    std::optional<simulation::Fleet> current;
    const bool swapsFleet = entry.fleet.has_value() && fleet != nullptr;
    if (swapsFleet) {
        current = std::exchange(*fleet, std::move(*entry.fleet));
    }
    to.push_back({rails_, entry.replacement, std::move(current)});
    rails_.restoreSnapshot(entry.rails);
    // Chaque étape a été enregistrée avec un graphe cohérent : il se reconstruit à l'identique.
    static_cast<void>(refreshNetwork());
    if (entry.replacement) {
        return HistoryStep::Replacement;
    }
    return swapsFleet ? HistoryStep::Fleet : HistoryStep::Edit;
}

/**
 * @brief Active un type de la palette, abandonne la sélection courante et tout déplacement.
 * @param index Position dans kPalettePieces ; un index hors limites est ignoré.
 * @return Aucun (void).
 */
void EditorController::selectPiece(std::size_t index) noexcept {
    if (index >= kPalettePieces.size()) {
        return;
    }
    cancelMove();
    activePiece_ = index;
    selection_.clear();
}

/**
 * @brief Tourne la pose d'un quart de tour, ou passe à la variante suivante si l'aperçu est
 *        aimanté sur un port libre.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::rotate() {
    if (!cycleMagnetVariant()) {
        placementHeading_ = (placementHeading_ + kRotationStep) % railway::kHeadingCount;
    }
}

/**
 * @brief Tourne la pose de 22,5 degrés (rotation fine), ou passe à la variante suivante si
 *        l'aperçu est aimanté.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::rotateFine() {
    if (!cycleMagnetVariant()) {
        placementHeading_ = (placementHeading_ + kFineRotationStep) % railway::kHeadingCount;
    }
}

/**
 * @brief Supprime toutes les pièces sélectionnées et vide la sélection.
 * @param none Aucun paramètre.
 * @return Faux uniquement si le graphe devient incohérent après la suppression.
 */
bool EditorController::removeSelected() {
    cancelMove();
    removalRefused_ = false;
    // Couper une portée crée une pile à chaque nouveau port d'about : elle ne doit tomber sur
    // aucune voie restante (les piles sont contrôlées contre toutes les pièces).
    std::vector<railway::PlacedRail> remaining;
    for (const auto &rail : rails_.rails()) {
        if (!isSelected(rail.id)) {
            remaining.push_back(rail);
        }
    }
    if (remaining.size() != rails_.size() &&
        !railway::checkBridgeChange(catalog_, remaining, {}).has_value()) {
        removalRefused_ = true;
        return true;
    }
    auto before = rails_;
    bool removed = false;
    for (const auto id : selection_) {
        removed = rails_.remove(id).has_value() || removed;
    }
    selection_.clear();
    if (!removed) {
        return true;
    }
    remember(std::move(before), false);
    return refreshNetwork();
}

/**
 * @brief Indique si la dernière suppression a été refusée à cause d'une pile de pont.
 * @param none Aucun paramètre.
 * @return Vrai jusqu'à la prochaine suppression.
 */
bool EditorController::removalRefused() const noexcept {
    return removalRefused_;
}

/**
 * @brief Énumère les rails sélectionnés éligibles au pont.
 * @param none Aucun paramètre.
 * @return Identifiants dans l'ordre de la sélection.
 */
std::vector<core::InstanceId> EditorController::bridgeCandidates() const {
    std::vector<core::InstanceId> result;
    for (const auto id : selection_) {
        const auto *rail = rails_.find(id);
        if (rail == nullptr) {
            continue;
        }
        const auto *piece = railway::findCatalogPiece(catalog_, rail->type.value);
        if (piece != nullptr && railway::bridgeEligibility(*piece, rail->pose).has_value()) {
            result.push_back(id);
        }
    }
    return result;
}

/**
 * @brief Indique si la commande pont ou viaduc peut agir sur la sélection.
 * @param none Aucun paramètre.
 * @return Vrai si la sélection contient au moins un rail éligible.
 */
bool EditorController::bridgeAvailable() const {
    return !bridgeCandidates().empty();
}

/**
 * @brief Applique la commande pont ou viaduc à la sélection.
 * @param none Aucun paramètre.
 * @return Changement appliqué, ou motif du refus sans modification.
 */
std::expected<BridgeToggle, railway::BridgeError> EditorController::toggleBridge() {
    if (selection_.empty()) {
        return std::unexpected(railway::BridgeError::EmptySelection);
    }
    BridgeToggle toggle;
    std::vector<core::InstanceId> eligible;
    for (const auto id : selection_) {
        const auto *rail = rails_.find(id);
        if (rail == nullptr) {
            continue;
        }
        const auto *piece = railway::findCatalogPiece(catalog_, rail->type.value);
        const auto kind = piece == nullptr
                              ? std::expected<railway::BridgeDeckKind, railway::BridgeError>(
                                    std::unexpected(railway::BridgeError::UnsupportedPiece))
                              : railway::bridgeEligibility(*piece, rail->pose);
        if (kind) {
            eligible.push_back(id);
        } else {
            toggle.skipped.push_back(id);
            if (!toggle.skippedReason) {
                toggle.skippedReason = kind.error();
            }
        }
    }
    if (eligible.empty()) {
        return std::unexpected(toggle.skippedReason.value_or(railway::BridgeError::EmptySelection));
    }
    // Tous déjà pontés : retour au viaduc ; sinon, toute la sélection éligible devient un pont.
    const bool allBridged = std::ranges::all_of(
        eligible, [this](core::InstanceId id) { return rails_.find(id)->bridged; });
    toggle.bridged = !allBridged;
    std::vector<railway::PlacedRail> fixed;
    std::vector<railway::PlacedRail> changed;
    for (const auto &rail : rails_.rails()) {
        const bool concerned = std::ranges::find(eligible, rail.id) != eligible.end();
        if (concerned && rail.bridged != toggle.bridged) {
            auto next = rail;
            next.bridged = toggle.bridged;
            changed.push_back(next);
            toggle.changed.push_back(rail.id);
        } else {
            fixed.push_back(rail);
        }
    }
    if (const auto checked = railway::checkBridgeChange(catalog_, fixed, changed); !checked) {
        return std::unexpected(checked.error());
    }
    auto before = rails_;
    if (!rails_.setBridged(toggle.changed, toggle.bridged)) {
        return std::unexpected(railway::BridgeError::EmptySelection);
    }
    remember(std::move(before), false);
    // Le drapeau ne change pas les raccords : le graphe reste valide, seul l'habillage change.
    static_cast<void>(refreshNetwork());
    return toggle;
}

/**
 * @brief Recalcule l'aperçu de pose d'après le rayon de visée du pointeur.
 * @param pointer Rayon de visée, absent si le pointeur est capturé par l'UI.
 * @return Aucun (void).
 */
void EditorController::aimPreview(std::optional<core::Ray> pointer) {
    // Pendant un déplacement, aucune pièce n'est en main et les ports signalés sont ceux du
    // groupe : ils ne doivent pas être effacés.
    if (moveScene_) {
        return;
    }
    preview_.reset();
    candidate_.reset();
    nearbyPorts_.clear();
    const auto ground = pointer ? core::pointAtHeight(*pointer, 0.0) : std::nullopt;
    if (!activePiece_ || !ground || !core::FlatBoard::contains(*ground)) {
        resetMagnet();
        return;
    }
    const auto desired = railway::makeRailPose({ground->x, ground->z}, 0, placementHeading_);
    if (!desired) {
        resetMagnet();
        return;
    }
    core::TypeId type{std::string(kPalettePieces[*activePiece_])};
    // Arbre (N4.5) : l'aperçu montre l'arbre exact du prochain tap, essence et graine comprises.
    std::uint32_t seed = 0;
    if (const auto tree = pendingTree()) {
        type = tree->first;
        seed = tree->second;
    }
    nearbyPorts_ =
        railway::findFreePortsAlong(catalog_, rails_, network_, *pointer, kFreePortHintRadius);
    if (applyMagnet(type, *pointer)) {
        return;
    }
    // Pose libre au plateau, avec l'aimantation fine de repli de preparePlacement. Un aperçu
    // refusé reste affiché à la pose demandée pour que le joueur voie le conflit.
    preview_ = railway::PlacedRail{{}, std::move(type), *desired, false};
    preview_->seed = seed;
    const auto prepared = railway::preparePlacement(catalog_, rails_, preview_->type, *desired);
    if (prepared) {
        preview_->pose = prepared->pose;
        candidate_ = *prepared;
    }
}

/**
 * @brief Applique un tap visé par un rayon : pose de l'aperçu, ou sélection de la pièce la
 *        plus proche de la caméra le long du rayon.
 * @param pointer Rayon de visée, absent hors du plateau visible.
 * @param toggle Vrai pour ajouter ou retirer la pièce touchée de la sélection.
 * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
 */
bool EditorController::tapAlong(std::optional<core::Ray> pointer, bool toggle) {
    if (moveScene_) {
        return true;
    }
    if (!activePiece_) {
        if (!pointer) {
            return true;
        }
        const auto touched = railAlong(*pointer);
        std::optional<core::InstanceId> hit;
        if (touched) {
            hit = touched->rail;
        }
        if (!toggle) {
            selection_.clear();
            if (hit) {
                selection_.push_back(*hit);
            }
        } else if (hit) {
            const auto found = std::ranges::find(selection_, *hit);
            if (found != selection_.end()) {
                selection_.erase(found);
            } else {
                selection_.push_back(*hit);
            }
        }
        return true;
    }
    if (!preview_ || !candidate_) {
        return true;
    }
    auto before = rails_;
    const auto added = rails_.add(preview_->type, candidate_->pose, preview_->seed);
    if (!added) {
        return true;
    }
    if (world::isTreePiece(preview_->type.value)) {
        // Arbre posé : le suivant reçoit une nouvelle graine (et, au hasard, une autre essence).
        pendingSeed_.reset();
    }
    if (refreshNetwork()) {
        selection_.assign(1, *added);
        remember(std::move(before), false);
        return true;
    }
    // La pose rendrait le graphe incohérent : on la retire et le graphe précédent reste valide.
    return rails_.remove(*added).has_value();
}

/**
 * @brief Sélectionne une liste de pièces (sélection rectangle).
 * @param ids Pièces à sélectionner ; les identifiants inconnus et doublons sont ignorés.
 * @param additive Vrai pour ajouter à la sélection existante, faux pour la remplacer.
 * @return Aucun (void).
 */
void EditorController::selectRails(std::span<const core::InstanceId> ids, bool additive) {
    if (!additive) {
        selection_.clear();
    }
    for (const auto id : ids) {
        if (rails_.find(id) != nullptr && !isSelected(id)) {
            selection_.push_back(id);
        }
    }
}

/**
 * @brief Recherche la pièce posée visée par un rayon, à la hauteur de sa voie.
 * @param pointer Rayon de visée du pointeur.
 * @return Pièce la plus proche de la caméra et point touché, ou absence.
 */
std::optional<railway::RailHit> EditorController::railAlong(const core::Ray &pointer) const {
    return railway::pickRail(catalog_, rails_, pointer);
}

/**
 * @brief Soulève la sélection à partir de la pièce visée par un rayon.
 * @param pointer Rayon de visée de l'appui.
 * @param locked Pièces qui portent la locomotive et ne peuvent pas être soulevées.
 * @return Succès (le glissement commence) ou motif du refus.
 */
std::expected<void, MoveRefusal>
EditorController::beginMoveAlong(const core::Ray &pointer,
                                 std::span<const core::InstanceId> locked) {
    cancelMove();
    if (activePiece_) {
        return std::unexpected(MoveRefusal{MoveError::PlacementMode, {}});
    }
    const auto hit = railAlong(pointer);
    if (!hit) {
        return std::unexpected(MoveRefusal{MoveError::NoRail, {}});
    }
    return beginMoveOn(hit->rail, {hit->point.x, hit->point.z}, hit->point.y, locked);
}

/**
 * @brief Soulève la sélection à partir d'une pièce déjà identifiée.
 * @param hit Pièce saisie.
 * @param grab Point saisi sur cette pièce, en unités du monde.
 * @param height Hauteur du plan dans lequel le pointeur sera suivi, en unités du monde.
 * @param locked Pièces qui portent la locomotive et ne peuvent pas être soulevées.
 * @return Succès (le glissement commence) ou motif du refus.
 */
std::expected<void, MoveRefusal>
EditorController::beginMoveOn(core::InstanceId hit, railway::RailPoint grab, double height,
                              std::span<const core::InstanceId> locked) {
    if (!isSelected(hit)) {
        selection_.assign(1, hit);
    }
    MoveRefusal refusal{MoveError::CarriesTrain, {}};
    for (const auto id : selection_) {
        if (std::ranges::find(locked, id) != locked.end()) {
            refusal.blocking.push_back(id);
        }
    }
    if (!refusal.blocking.empty()) {
        return std::unexpected(std::move(refusal));
    }
    auto scene = railway::makeGroupMoveScene(catalog_, rails_, selection_);
    if (!scene) {
        return std::unexpected(MoveRefusal{MoveError::InvalidGroup, {}});
    }
    moveScene_ = std::move(*scene);
    moveGroup_ = moveScene_->group;
    moveGrab_ = grab;
    moveHeight_ = height;
    moveRotation_ = 0;
    updateMove(grab);
    return {};
}

/**
 * @brief Fait suivre un point du sol au groupe en main, puis l'aimante et valide sa pose.
 * @param pointer Point X/Z visé dans le plan du point saisi, en unités du monde.
 * @return Aucun (void).
 */
void EditorController::updateMove(railway::RailPoint pointer) {
    if (!moveScene_) {
        return;
    }
    movePointer_ = pointer;
    nearbyPorts_.clear();
    moveSnap_.reset();
    const auto moved =
        railway::transformGroup(moveScene_->group, moveGrab_, pointer, moveRotation_);
    if (!moved) {
        // Pointeur hors des limites techniques : le groupe garde sa dernière pose, refusée.
        moveAllowed_ = false;
        return;
    }
    const auto snaps = railway::groupSnaps(catalog_, *moveScene_, *moved, kFreePortHintRadius);
    for (const auto &snap : snaps) {
        const bool known =
            std::ranges::any_of(nearbyPorts_, [&snap](const railway::FreePort &port) {
                return port.reference.rail == snap.target.reference.rail &&
                       port.reference.port == snap.target.reference.port;
            });
        if (!known) {
            nearbyPorts_.push_back(snap.target);
        }
    }
    // La paire la plus proche dont la pose aimantée est valide l'emporte ; une paire qui
    // chevaucherait le circuit est ignorée, comme les variantes refusées de P4.E1.
    for (const auto &snap : snaps) {
        if (snap.target.distance > railway::kMagnetRadius) {
            break;
        }
        auto snapped = railway::snapGroup(catalog_, *moved, snap.groupPort, snap.target.geometry);
        if (snapped && railway::groupPlacementValid(catalog_, *moveScene_, *snapped)) {
            moveGroup_ = std::move(*snapped);
            moveSnap_ = snap;
            moveAllowed_ = true;
            return;
        }
    }
    moveGroup_ = *moved;
    moveAllowed_ = railway::groupPlacementValid(catalog_, *moveScene_, moveGroup_);
}

/**
 * @brief Fait suivre au groupe en main le point visé dans le plan du point saisi.
 * @param pointer Rayon de visée du pointeur.
 * @return Aucun (void).
 */
void EditorController::updateMoveAlong(const core::Ray &pointer) {
    if (!moveScene_) {
        return;
    }
    const auto aimed = core::pointAtHeight(pointer, moveHeight_);
    if (aimed) {
        updateMove({aimed->x, aimed->z});
    }
}

/**
 * @brief Tourne le groupe soulevé autour du point saisi.
 * @param fine Vrai pour 22,5 degrés, faux pour un quart de tour.
 * @return Aucun (void).
 */
void EditorController::rotateMove(bool fine) {
    if (!moveScene_) {
        return;
    }
    moveRotation_ =
        (moveRotation_ + (fine ? kFineRotationStep : kRotationStep)) % railway::kHeadingCount;
    updateMove(movePointer_);
}

/**
 * @brief Pose le groupe soulevé s'il est valide, sinon le ramène à sa place d'origine.
 * @param locked Pièces qui portent la locomotive à cet instant ; le groupe revient s'il en
 *        contient une.
 * @return Issue du relâchement ; Broken signale un graphe incohérent, à traiter comme fatal.
 */
MoveOutcome EditorController::commitMove(std::span<const core::InstanceId> locked) {
    // Un collage se pose par commitPaste : ses pièces n'existent pas encore dans la liste.
    if (!moveScene_ || pasting_) {
        return MoveOutcome::Returned;
    }
    const auto origin = std::move(moveScene_->group);
    const auto group = std::move(moveGroup_);
    const bool carried = std::ranges::any_of(group, [locked](const railway::PlacedRail &rail) {
        return std::ranges::find(locked, rail.id) != locked.end();
    });
    const bool allowed = moveAllowed_ && !carried;
    cancelMove();
    auto before = rails_;
    if (!allowed || !rails_.moveRails(group)) {
        return MoveOutcome::Returned;
    }
    if (refreshNetwork()) {
        remember(std::move(before), false);
        return MoveOutcome::Placed;
    }
    // La pose rendrait le graphe incohérent : les poses d'origine sont rétablies.
    if (!rails_.moveRails(origin) || !refreshNetwork()) {
        return MoveOutcome::Broken;
    }
    return MoveOutcome::Returned;
}

/**
 * @brief Abandonne le groupe en main (déplacement ou collage) : le circuit n'a pas changé.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::cancelMove() noexcept {
    if (moveScene_) {
        nearbyPorts_.clear();
    }
    moveScene_.reset();
    moveGroup_.clear();
    moveRotation_ = 0;
    moveHeight_ = 0.0;
    moveAllowed_ = false;
    moveSnap_.reset();
    pasting_ = false;
}

/**
 * @brief Copie la sélection dans le presse-papiers interne.
 * @param none Aucun paramètre.
 * @return Vrai si le presse-papiers a été remplacé.
 */
bool EditorController::copySelection() {
    if (selection_.empty()) {
        return false;
    }
    std::vector<railway::PlacedRail> pieces;
    railway::RailPoint sum;
    for (const auto &rail : rails_.rails()) {
        if (!isSelected(rail.id)) {
            continue;
        }
        const auto *piece = railway::findCatalogPiece(catalog_, rail.type.value);
        if (piece == nullptr) {
            return false;
        }
        const auto center = railway::footprintCenter(*piece, rail.pose);
        sum.x += center.x;
        sum.z += center.z;
        pieces.push_back(rail);
    }
    if (pieces.empty()) {
        return false;
    }
    // Centre arrondi à la grille des poses : les poses relatives restent exactes et le groupe
    // collé reproduit fidèlement ses raccords internes.
    const auto count = static_cast<double>(pieces.size());
    const auto centerX = std::llround(sum.x / count * railway::kPoseScale);
    const auto centerZ = std::llround(sum.z / count * railway::kPoseScale);
    std::uint64_t provisional = 0;
    for (auto &piece : pieces) {
        piece.id = core::InstanceId{++provisional};
        piece.pose.x -= centerX;
        piece.pose.z -= centerZ;
    }
    clipboard_ = std::move(pieces);
    return true;
}

/**
 * @brief Prend en main le contenu du presse-papiers pour le coller, en fantôme sous le pointeur.
 * @param pointer Point du sol où apparaît le centre du groupe, en unités du monde.
 * @return Vrai si le collage commence ; faux si le presse-papiers est vide ou inutilisable.
 */
bool EditorController::beginPaste(railway::RailPoint pointer) {
    auto scene = railway::makeGroupPasteScene(catalog_, rails_, clipboard_);
    if (!scene) {
        return false;
    }
    cancelMove();
    releasePiece();
    moveScene_ = std::move(*scene);
    moveGroup_ = moveScene_->group;
    // Le modèle est centré sur l'origine du monde : ce point suit le pointeur, dans le plan de
    // la pièce la plus basse du groupe (le collage garde les altitudes copiées).
    moveGrab_ = {};
    moveHeight_ = railway::plateHeight(static_cast<double>(
        std::ranges::min(moveScene_->group, {}, [](const railway::PlacedRail &rail) {
            return rail.pose.altitude;
        }).pose.altitude));
    moveRotation_ = 0;
    pasting_ = true;
    updateMove(pointer);
    return true;
}

/**
 * @brief Pose une copie du groupe collé si sa pose courante est valide.
 * @param none Aucun paramètre.
 * @return Vrai si une copie a été posée.
 */
bool EditorController::commitPaste() {
    if (!pasting() || !moveAllowed_) {
        return false;
    }
    auto before = rails_;
    const auto added = rails_.addRails(moveGroup_);
    if (!added) {
        return false;
    }
    if (refreshNetwork()) {
        remember(std::move(before), false);
    } else {
        // Graphe ambigu : les nouvelles pièces, ajoutées en fin de liste, sont retirées ; la liste
        // redevient identique à celle du graphe précédent, resté en place.
        for (const auto id : *added) {
            static_cast<void>(rails_.remove(id));
        }
        return false;
    }
    selection_ = *added;
    // Le fantôme reste en main : sa scène inclut désormais la copie posée.
    auto scene = railway::makeGroupPasteScene(catalog_, rails_, moveScene_->group);
    if (!scene) {
        cancelMove();
        return true;
    }
    moveScene_ = std::move(*scene);
    updateMove(movePointer_);
    return true;
}

/**
 * @brief Repose le fantôme du collage, sans toucher au circuit ni à la sélection.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::cancelPaste() noexcept {
    if (pasting_) {
        cancelMove();
    }
}

/**
 * @brief Indique si un groupe collé est tenu en main.
 * @param none Aucun paramètre.
 * @return Vrai entre beginPaste réussi et cancelPaste (ou une autre prise en main).
 */
bool EditorController::pasting() const noexcept {
    return moveScene_.has_value() && pasting_;
}

/**
 * @brief Expose le presse-papiers : types et poses relatives au centre du groupe copié.
 * @param none Aucun paramètre.
 * @return Pièces copiées dans l'ordre de la liste, identifiants provisoires 1 à n ; vide si
 *         rien n'a été copié.
 */
std::span<const railway::PlacedRail> EditorController::clipboard() const noexcept {
    return clipboard_;
}

/**
 * @brief Revient en mode sélection sans type actif, aperçu, déplacement ni sélection.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::cancel() noexcept {
    cancelMove();
    releasePiece();
    selection_.clear();
}

/**
 * @brief Repose la pièce tenue en main (type actif, aperçu, aimantation), sans toucher à
 *        la sélection.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::releasePiece() noexcept {
    activePiece_.reset();
    preview_.reset();
    candidate_.reset();
    nearbyPorts_.clear();
    resetMagnet();
}

/**
 * @brief Expose les rails posés dans leur ordre de pose.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'à la prochaine modification du circuit.
 */
std::span<const railway::PlacedRail> EditorController::rails() const noexcept {
    return rails_.rails();
}

/**
 * @brief Expose la liste des rails posés, pour la simulation.
 * @param none Aucun paramètre.
 * @return Référence valable jusqu'à la prochaine modification du circuit.
 */
const railway::PlacedRailList &EditorController::railList() const noexcept {
    return rails_;
}

/**
 * @brief Expose le catalogue des pièces du circuit, pour la simulation.
 * @param none Aucun paramètre.
 * @return Référence valable jusqu'au prochain chargement ou à l'effacement.
 */
const railway::RailCatalog &EditorController::catalog() const noexcept {
    return catalog_;
}

/**
 * @brief Expose le graphe des routes et raccords du circuit courant.
 * @param none Aucun paramètre.
 * @return Référence valable jusqu'à la prochaine modification du circuit.
 */
const railway::RailNetwork &EditorController::network() const noexcept {
    return network_;
}

/**
 * @brief Expose les supports automatiques du circuit courant.
 * @param none Aucun paramètre.
 * @return Supports valables jusqu'à la prochaine modification du circuit.
 */
std::span<const railway::SupportSite> EditorController::supports() const noexcept {
    return bridges_.supports;
}

/**
 * @brief Expose l'habillage des ponts du circuit courant.
 * @param none Aucun paramètre.
 * @return Habillage valable jusqu'à la prochaine modification du circuit.
 */
const railway::BridgeLayout &EditorController::bridges() const noexcept {
    return bridges_;
}

/**
 * @brief Expose l'aperçu courant, valide ou refusé.
 * @param none Aucun paramètre.
 * @return Aperçu ou absence hors mode pose.
 */
const std::optional<railway::PlacedRail> &EditorController::preview() const noexcept {
    return preview_;
}

/**
 * @brief Indique si l'aperçu courant peut être posé.
 * @param none Aucun paramètre.
 * @return Vrai si un tap poserait l'aperçu.
 */
bool EditorController::previewAllowed() const noexcept {
    return candidate_.has_value();
}

/**
 * @brief Expose la sélection, dans l'ordre où les pièces y ont été ajoutées.
 * @param none Aucun paramètre.
 * @return Vue sans doublon valable jusqu'à la prochaine commande d'édition.
 */
std::span<const core::InstanceId> EditorController::selection() const noexcept {
    return selection_;
}

/**
 * @brief Indique si une pièce fait partie de la sélection.
 * @param id Identifiant de l'instance.
 * @return Vrai si la pièce est sélectionnée.
 */
bool EditorController::isSelected(core::InstanceId id) const noexcept {
    return std::ranges::find(selection_, id) != selection_.end();
}

/**
 * @brief Indique si un groupe de pièces posées est soulevé (hors collage).
 * @param none Aucun paramètre.
 * @return Vrai entre beginMoveAlong réussi et commitMove ou cancelMove.
 */
bool EditorController::moving() const noexcept {
    return moveScene_.has_value() && !pasting_;
}

/**
 * @brief Expose le groupe en main à ses poses de référence.
 * @param none Aucun paramètre.
 * @return Poses d'origine des pièces soulevées, dans l'ordre de la liste, ou modèle du collage
 *         centré sur l'origine du monde ; vide sans groupe en main.
 */
std::span<const railway::PlacedRail> EditorController::moveOrigin() const noexcept {
    if (!moveScene_) {
        return {};
    }
    return moveScene_->group;
}

/**
 * @brief Expose le groupe en main à ses poses courantes (suivi et aimantation).
 * @param none Aucun paramètre.
 * @return Vue alignée sur moveOrigin() ; vide sans groupe en main.
 */
std::span<const railway::PlacedRail> EditorController::moveGroup() const noexcept {
    return moveGroup_;
}

/**
 * @brief Indique si le groupe en main serait posé au relâchement ou au clic.
 * @param none Aucun paramètre.
 * @return Vrai si les poses courantes sont valides.
 */
bool EditorController::moveAllowed() const noexcept {
    return moveScene_.has_value() && moveAllowed_;
}

/**
 * @brief Expose le raccord sur lequel le groupe soulevé est aimanté.
 * @param none Aucun paramètre.
 * @return Paire de ports aimantée, ou absence en pose libre.
 */
std::optional<railway::GroupSnap> EditorController::moveSnap() const {
    return moveSnap_;
}

/**
 * @brief Expose le point saisi, pivot du groupe en main.
 * @param none Aucun paramètre.
 * @return Point X/Z en unités du monde : point touché sur la voie saisie, ou origine du monde
 *         pour un collage.
 */
railway::RailPoint EditorController::moveGrab() const noexcept {
    return moveGrab_;
}

/**
 * @brief Expose la rotation demandée par le joueur pendant le déplacement.
 * @param none Aucun paramètre.
 * @return Rotation horaire en pas de 11,25 degrés autour du point saisi.
 */
unsigned EditorController::moveRotation() const noexcept {
    return moveRotation_;
}

/**
 * @brief Expose le type actif de la palette.
 * @param none Aucun paramètre.
 * @return Index dans kPalettePieces, ou absence en mode sélection.
 */
std::optional<std::size_t> EditorController::activePiece() const noexcept {
    return activePiece_;
}

/**
 * @brief Expose la rotation de pose de la palette, même sans aperçu.
 * @param none Aucun paramètre.
 * @return Cap en pas de 11,25 degrés, dans [0, kHeadingCount[.
 */
unsigned EditorController::placementHeading() const noexcept {
    return placementHeading_;
}

/**
 * @brief Indique si l'aperçu est aimanté sur un port libre par l'aimantation intelligente.
 * @param none Aucun paramètre.
 * @return Vrai si l'aperçu affiché est l'une des variantes de raccord du port visé.
 */
bool EditorController::previewMagnetized() const noexcept {
    return magnetTarget_.has_value() && !magnetOptions_.empty();
}

/**
 * @brief Expose le port libre sur lequel l'aperçu est aimanté.
 * @param none Aucun paramètre.
 * @return Port visé, ou absence si l'aperçu n'est pas aimanté.
 */
std::optional<railway::FreePort> EditorController::magnetPort() const {
    return previewMagnetized() ? magnetTarget_ : std::nullopt;
}

/**
 * @brief Expose les variantes valides du port visé, dans leur ordre stable de défilement.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'au prochain aimPreview ; vide si l'aperçu n'est pas aimanté.
 */
std::span<const railway::MagnetOption> EditorController::magnetOptions() const noexcept {
    return magnetOptions_;
}

/**
 * @brief Expose l'index de la variante affichée dans magnetOptions().
 * @param none Aucun paramètre.
 * @return Index valide si l'aperçu est aimanté, zéro sinon.
 */
std::size_t EditorController::magnetVariant() const noexcept {
    return previewMagnetized() ? magnetIndex_ : 0;
}

/**
 * @brief Expose les ports libres proches du pointeur, à signaler au joueur.
 * @param none Aucun paramètre.
 * @return Ports proches du pointeur avec une pièce en main, ou du groupe en main pendant un
 *         déplacement ou un collage ; vide sinon.
 */
std::span<const railway::FreePort> EditorController::nearbyFreePorts() const noexcept {
    return nearbyPorts_;
}

/**
 * @brief Indique si la pièce en main est un arbre ou la tuile « au hasard » (N4.5).
 * @param none Aucun paramètre.
 * @return Vrai si un glissement doit peindre une forêt.
 */
bool EditorController::treeInHand() const noexcept {
    return activePiece_ && world::isTreePiece(kPalettePieces[*activePiece_]);
}

/**
 * @brief Donne le type d'arbre et la graine du prochain arbre de la pièce en main.
 * @param none Aucun paramètre.
 * @return Type concret et graine, ou absence si la pièce en main n'est pas un arbre.
 */
std::optional<std::pair<core::TypeId, std::uint32_t>> EditorController::pendingTree() {
    if (!treeInHand()) {
        return std::nullopt;
    }
    if (!pendingSeed_) {
        pendingSeed_ = world::nextTreeSeed(treeSeeds_);
    }
    const auto chosen = world::treeSpeciesOf(kPalettePieces[*activePiece_]);
    const auto species = chosen ? *chosen : world::randomTreeSpecies(*pendingSeed_);
    return std::pair{core::TypeId{std::string(world::treeTraits(species).pieceId)}, *pendingSeed_};
}

/**
 * @brief Commence un coup de pinceau à forêt (ou de gomme).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::beginTreeBrush() {
    cancelMove();
    selection_.clear();
    brushBefore_ = rails_;
    brushLast_.reset();
    brushEdits_ = 0;
}

/**
 * @brief Fait avancer le pinceau sous le pointeur : sème ou, en gomme, retire des arbres.
 * @param pointer Rayon de visée du pointeur.
 * @param erase Vrai pour la gomme à arbres.
 * @return Nombre d'arbres semés ou retirés par cet appel.
 */
std::size_t EditorController::brushTreesAlong(const core::Ray &pointer, bool erase) {
    const auto ground = core::pointAtHeight(pointer, 0.0);
    if (!brushBefore_ || !treeInHand() || !ground || !core::FlatBoard::contains(*ground)) {
        return 0;
    }
    const auto origin = [](const railway::PlacedRail &rail) {
        return railway::RailPoint{
            static_cast<double>(rail.pose.x) / static_cast<double>(railway::kPoseScale),
            static_cast<double>(rail.pose.z) / static_cast<double>(railway::kPoseScale)};
    };
    std::size_t edits = 0;
    if (erase) {
        // Gomme : seuls les arbres posés disparaissent, jamais les autres décors ni les voies.
        std::vector<core::InstanceId> doomed;
        for (const auto &rail : rails_.rails()) {
            const auto at = origin(rail);
            if (world::treeSpeciesOf(rail.type.value) &&
                std::hypot(at.x - ground->x, at.z - ground->z) <= kTreeEraserRadius) {
                doomed.push_back(rail.id);
            }
        }
        for (const auto id : doomed) {
            edits += rails_.remove(id).has_value() ? 1U : 0U;
        }
        brushEdits_ += edits;
        return edits;
    }
    // Un semis tous les kTreeBrushStep de chemin : un pointeur immobile ne remplit pas tout.
    const railway::RailPoint here{ground->x, ground->z};
    if (brushLast_ && std::hypot(here.x - brushLast_->x, here.z - brushLast_->z) < kTreeBrushStep) {
        return 0;
    }
    brushLast_ = here;
    const auto chosen = world::treeSpeciesOf(kPalettePieces[*activePiece_]);
    constexpr std::uint64_t kSpotSalt{0x5EED5B0F7A11ULL};
    for (std::size_t attempt = 0; attempt < kTreeBrushTries; ++attempt) {
        const auto seed = world::nextTreeSeed(treeSeeds_);
        const auto species = chosen ? *chosen : world::randomTreeSpecies(seed);
        // Place tirée de la graine dans le disque du pinceau, uniformément en surface.
        const std::uint64_t spot = core::splitMix64(static_cast<std::uint64_t>(seed) ^ kSpotSalt);
        const double angle = 2.0 * std::numbers::pi * core::hash01(spot);
        const double radius = kTreeBrushRadius * std::sqrt(core::hash01(spot + 1U));
        const core::Vec3 point{here.x + radius * std::cos(angle), 0.0,
                               here.z + radius * std::sin(angle)};
        if (!core::FlatBoard::contains(point)) {
            continue;
        }
        const auto pose = railway::makeRailPose(
            {point.x, point.z}, 0, static_cast<unsigned>(seed % railway::kHeadingCount));
        if (!pose) {
            continue;
        }
        const core::TypeId type{std::string(world::treeTraits(species).pieceId)};
        // Les empreintes refusent les voies, routes et autres décors : les arbres s'espacent
        // naturellement et laissent la place libre autour des pièces posées.
        const auto prepared = railway::preparePlacement(catalog_, rails_, type, *pose);
        if (prepared && rails_.add(type, prepared->pose, seed)) {
            ++edits;
        }
    }
    brushEdits_ += edits;
    return edits;
}

/**
 * @brief Termine le coup de pinceau : enregistre l'étape d'historique s'il a changé le circuit.
 * @param none Aucun paramètre.
 * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
 */
bool EditorController::endTreeBrush() {
    if (!brushBefore_) {
        return true;
    }
    auto before = std::move(*brushBefore_);
    brushBefore_.reset();
    brushLast_.reset();
    const std::size_t edits = std::exchange(brushEdits_, 0);
    if (edits == 0) {
        return true;
    }
    if (!refreshNetwork()) {
        rails_.restoreSnapshot(before);
        return refreshNetwork();
    }
    remember(std::move(before), false);
    return true;
}

/**
 * @brief Indique si un coup de pinceau à forêt est en cours.
 * @param none Aucun paramètre.
 * @return Vrai entre beginTreeBrush et endTreeBrush.
 */
bool EditorController::brushing() const noexcept {
    return brushBefore_.has_value();
}

/**
 * @brief Oublie le port visé, ses variantes et la variante choisie par le joueur.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::resetMagnet() noexcept {
    magnetTarget_.reset();
    magnetOptions_.clear();
    magnetIndex_ = 0;
    chosenVariant_.reset();
}

/**
 * @brief Passe à la variante suivante du port visé et met l'aperçu à jour aussitôt.
 * @param none Aucun paramètre.
 * @return Vrai si l'aperçu était aimanté (la commande est alors consommée).
 */
bool EditorController::cycleMagnetVariant() {
    if (!previewMagnetized()) {
        return false;
    }
    magnetIndex_ = (magnetIndex_ + 1) % magnetOptions_.size();
    const auto &option = magnetOptions_[magnetIndex_];
    chosenVariant_ = option.localPort;
    candidate_ = option.placement;
    if (preview_) {
        preview_->pose = option.placement.pose;
    }
    return true;
}

/**
 * @brief Tente d'aimanter l'aperçu sur le port libre le plus proche du pointeur.
 * @param type Type de la pièce active.
 * @param pointer Rayon de visée du pointeur, intersecté au plan du port visé.
 * @return Vrai si une variante valide est affichée ; faux laisse le port visé oublié.
 */
bool EditorController::applyMagnet(const core::TypeId &type, const core::Ray &pointer) {
    if (nearbyPorts_.empty() || nearbyPorts_.front().distance > railway::kMagnetRadius) {
        resetMagnet();
        return false;
    }
    const auto &target = nearbyPorts_.front();
    const bool sameTarget = magnetTarget_ &&
                            magnetTarget_->reference.rail == target.reference.rail &&
                            magnetTarget_->reference.port == target.reference.port;
    if (!sameTarget) {
        chosenVariant_.reset();
    }
    magnetTarget_ = target;
    magnetOptions_ = railway::magnetOptions(catalog_, rails_, network_, type, target);
    const auto aimed = core::pointAtHeight(
        pointer, railway::plateHeight(static_cast<double>(target.geometry.altitude)));
    if (magnetOptions_.empty() || !aimed) {
        resetMagnet();
        return false;
    }
    const auto chosen = chosenVariant_ ? std::ranges::find(magnetOptions_, *chosenVariant_,
                                                           &railway::MagnetOption::localPort)
                                       : magnetOptions_.end();
    if (chosen != magnetOptions_.end()) {
        magnetIndex_ = static_cast<std::size_t>(chosen - magnetOptions_.begin());
    } else {
        // Variante par défaut : la pièce part du côté du pointeur, une rampe suit l'élan de la
        // voie visée. Une variante choisie devenue invalide est oubliée.
        chosenVariant_.reset();
        magnetIndex_ = railway::defaultMagnetVariant(catalog_, rails_, type, magnetOptions_, target,
                                                     {aimed->x, aimed->z});
    }
    const auto &option = magnetOptions_[magnetIndex_];
    preview_ = railway::PlacedRail{{}, type, option.placement.pose, false};
    candidate_ = option.placement;
    return true;
}

/**
 * @brief Reconstruit le graphe après une modification de la liste.
 * @param none Aucun paramètre.
 * @return Vrai si tous les ports restent réciproques et exclusifs.
 */
bool EditorController::refreshNetwork() {
    auto network = railway::buildRailNetwork(catalog_, rails_);
    if (!network) {
        return false;
    }
    network_ = std::move(*network);
    bridges_ = railway::computeBridgeLayout(catalog_, rails_.rails());
    return true;
}

} // namespace tinytracks::editor
