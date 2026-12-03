/**
 * @file editor_controller.cpp
 * @brief Applique les commandes d'édition au circuit et maintient son graphe cohérent.
 */
#include "editor_controller.hpp"

#include "railway/rail_pose.hpp"
#include "world/flat_board.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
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
    // Un nouveau catalogue ou une nouvelle session repart sans historique.
    undo_.clear();
    redo_.clear();
}

/**
 * @brief Remplace le circuit entier en gardant le catalogue, comme une étape annulable.
 * @param rails Nouveau circuit, déjà validé.
 * @return Vrai si son graphe est cohérent ; faux laisse le circuit précédent intact.
 */
bool EditorController::replaceRails(railway::PlacedRailList rails) {
    cancel();
    auto before = rails_;
    rails_.restoreSnapshot(rails);
    if (!refreshNetwork()) {
        rails_.restoreSnapshot(before);
        static_cast<void>(refreshNetwork());
        return false;
    }
    remember(std::move(before), true);
    return true;
}

/**
 * @brief Annule la dernière modification du circuit.
 * @param none Aucun paramètre.
 * @return Nature de l'étape annulée, None s'il n'y en avait pas.
 */
HistoryStep EditorController::undo() {
    return travel(undo_, redo_);
}

/**
 * @brief Rétablit la dernière modification annulée.
 * @param none Aucun paramètre.
 * @return Nature de l'étape rétablie, None s'il n'y en avait pas.
 */
HistoryStep EditorController::redo() {
    return travel(redo_, undo_);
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
 * @return Aucun (void).
 */
void EditorController::remember(railway::PlacedRailList before, bool replacement) {
    if (undo_.size() >= kHistoryLimit) {
        undo_.erase(undo_.begin());
    }
    undo_.push_back({std::move(before), replacement});
    redo_.clear();
}

/**
 * @brief Passe d'une pile de l'historique à l'autre.
 * @param from Pile dont le sommet est restauré.
 * @param to Pile qui reçoit le circuit courant.
 * @return Nature de l'étape, None si from est vide.
 */
HistoryStep EditorController::travel(std::vector<HistoryEntry> &from,
                                     std::vector<HistoryEntry> &to) {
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
    auto entry = std::move(from.back());
    from.pop_back();
    to.push_back({rails_, entry.replacement});
    rails_.restoreSnapshot(entry.rails);
    // Chaque étape a été enregistrée avec un graphe cohérent : il se reconstruit à l'identique.
    static_cast<void>(refreshNetwork());
    return entry.replacement ? HistoryStep::Replacement : HistoryStep::Edit;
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
        const auto piece =
            std::ranges::find(catalog_.pieces, rail->type.value, &railway::CatalogPiece::id);
        if (piece != catalog_.pieces.end() &&
            railway::bridgeEligibility(*piece, rail->pose).has_value()) {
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
        const auto piece =
            std::ranges::find(catalog_.pieces, rail->type.value, &railway::CatalogPiece::id);
        const auto kind = piece == catalog_.pieces.end()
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
 * @brief Recalcule l'aperçu de pose sous le pointeur.
 * @param ground Point du sol sous le pointeur, absent si le pointeur est capturé par l'UI.
 * @return Aucun (void).
 */
void EditorController::updatePreview(std::optional<core::Vec3> ground) {
    aimPreview(ground ? std::optional<core::Ray>{core::verticalRay(*ground)} : std::nullopt);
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
    if (!activePiece_ || !ground || !world::FlatBoard::contains(*ground)) {
        resetMagnet();
        return;
    }
    const auto desired = railway::makeRailPose({ground->x, ground->z}, 0, placementHeading_);
    if (!desired) {
        resetMagnet();
        return;
    }
    core::TypeId type{std::string(kPalettePieces[*activePiece_])};
    nearbyPorts_ =
        railway::findFreePortsAlong(catalog_, rails_, network_, *pointer, kFreePortHintRadius);
    if (applyMagnet(type, *pointer)) {
        return;
    }
    // Pose libre au plateau, avec l'aimantation fine de repli de preparePlacement. Un aperçu
    // refusé reste affiché à la pose demandée pour que le joueur voie le conflit.
    preview_ = railway::PlacedRail{{}, std::move(type), *desired, false};
    const auto prepared = railway::preparePlacement(catalog_, rails_, preview_->type, *desired);
    if (prepared) {
        preview_->pose = prepared->pose;
        candidate_ = *prepared;
    }
}

/**
 * @brief Applique un tap : pose de l'aperçu valide, ou sélection du rail touché.
 * @param ground Point du sol touché, absent hors du plateau visible.
 * @param toggle Vrai pour ajouter ou retirer la pièce touchée de la sélection.
 * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
 */
bool EditorController::tap(std::optional<core::Vec3> ground, bool toggle) {
    return tapAlong(ground ? std::optional<core::Ray>{core::verticalRay(*ground)} : std::nullopt,
                    toggle);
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
    const auto added = rails_.add(preview_->type, candidate_->pose);
    if (!added) {
        return true;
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
 * @brief Vide la sélection.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::clearSelection() noexcept {
    selection_.clear();
}

/**
 * @brief Recherche la pièce posée sous un point du sol.
 * @param point Point X/Z en unités du monde.
 * @return Dernière pièce dont l'empreinte contient le point, ou absence.
 */
std::optional<core::InstanceId> EditorController::railAt(railway::RailPoint point) const {
    return railway::findRailAt(catalog_, rails_, point);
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
 * @brief Soulève la sélection pour la déplacer, à partir d'un point saisi sur une pièce.
 * @param grab Point du sol saisi, sur une pièce, en unités du monde.
 * @param locked Pièces qui portent la locomotive et ne peuvent pas être soulevées.
 * @return Succès (le glissement commence) ou motif du refus.
 */
std::expected<void, MoveRefusal>
EditorController::beginMove(railway::RailPoint grab, std::span<const core::InstanceId> locked) {
    cancelMove();
    if (activePiece_) {
        return std::unexpected(MoveRefusal{MoveError::PlacementMode, {}});
    }
    const auto hit = railAt(grab);
    if (!hit) {
        return std::unexpected(MoveRefusal{MoveError::NoRail, {}});
    }
    // Le pointeur est suivi au sol : c'est le contrat historique de cette commande.
    return beginMoveOn(*hit, grab, 0.0, locked);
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
 * @brief Fait suivre le pointeur au groupe soulevé, puis l'aimante et valide sa pose.
 * @param pointer Point du sol sous le pointeur, en unités du monde.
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
        const auto piece =
            std::ranges::find(catalog_.pieces, rail.type.value, &railway::CatalogPiece::id);
        if (piece == catalog_.pieces.end()) {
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
 * @return Vrai entre beginMove réussi et commitMove ou cancelMove.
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
 * @brief Expose le point saisi au début du déplacement.
 * @param none Aucun paramètre.
 * @return Point du sol en unités du monde, à l'origine du groupe.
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
 * @brief Expose la rotation de pose courante.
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
 * @return Vue valable jusqu'au prochain updatePreview ; vide si l'aperçu n'est pas aimanté.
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
 * @return Ports libres à moins de kFreePortHintRadius, du plus proche au plus lointain ; vide
 *         hors mode pose.
 */
std::span<const railway::FreePort> EditorController::nearbyFreePorts() const noexcept {
    return nearbyPorts_;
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
