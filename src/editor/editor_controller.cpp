/**
 * @file editor_controller.cpp
 * @brief Applique les commandes d'édition au circuit et maintient son graphe cohérent.
 */
#include "editor_controller.hpp"

#include "railway/rail_pose.hpp"
#include "world/flat_board.hpp"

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
    cancel();
    placementHeading_ = 0;
}

/**
 * @brief Active un type de la palette et abandonne la sélection courante.
 * @param index Position dans kPalettePieces ; un index hors limites est ignoré.
 * @return Aucun (void).
 */
void EditorController::selectPiece(std::size_t index) noexcept {
    if (index >= kPalettePieces.size()) {
        return;
    }
    activePiece_ = index;
    selectedRail_.reset();
}

/**
 * @brief Tourne la rotation de pose d'un quart de tour dans le sens horaire.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::rotate() noexcept {
    placementHeading_ = (placementHeading_ + kRotationStep) % railway::kHeadingCount;
}

/**
 * @brief Tourne la rotation de pose de 22,5 degrés dans le sens horaire.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::rotateFine() noexcept {
    placementHeading_ = (placementHeading_ + kFineRotationStep) % railway::kHeadingCount;
}

/**
 * @brief Supprime le rail sélectionné, s'il existe.
 * @param none Aucun paramètre.
 * @return Faux uniquement si le graphe devient incohérent après la suppression.
 */
bool EditorController::removeSelected() {
    if (!selectedRail_ || !rails_.remove(*selectedRail_)) {
        return true;
    }
    selectedRail_.reset();
    return refreshNetwork();
}

/**
 * @brief Recalcule l'aperçu de pose sous le pointeur.
 * @param ground Point du sol sous le pointeur, absent si le pointeur est capturé par l'UI.
 * @return Aucun (void).
 */
void EditorController::updatePreview(std::optional<core::Vec3> ground) {
    preview_.reset();
    candidate_.reset();
    if (!activePiece_ || !ground || !world::FlatBoard::contains(*ground)) {
        return;
    }
    const auto desired = railway::makeRailPose({ground->x, ground->z}, 0, placementHeading_);
    if (!desired) {
        return;
    }
    // Un aperçu refusé reste affiché à la pose demandée pour que le joueur voie le conflit.
    preview_ =
        railway::PlacedRail{{}, core::TypeId{std::string(kPalettePieces[*activePiece_])}, *desired};
    const auto prepared = railway::preparePlacement(catalog_, rails_, preview_->type, *desired);
    if (prepared) {
        preview_->pose = prepared->pose;
        candidate_ = *prepared;
    }
}

/**
 * @brief Applique un tap : pose de l'aperçu valide ou sélection du rail touché.
 * @param ground Point du sol touché, absent hors du plateau visible.
 * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
 */
bool EditorController::tap(std::optional<core::Vec3> ground) {
    if (!activePiece_) {
        if (ground) {
            selectedRail_ = railway::findRailAt(catalog_, rails_, {ground->x, ground->z});
        }
        return true;
    }
    if (!preview_ || !candidate_) {
        return true;
    }
    const auto added = rails_.add(preview_->type, candidate_->pose);
    if (!added) {
        return true;
    }
    if (refreshNetwork()) {
        selectedRail_ = *added;
        return true;
    }
    // La pose rendrait le graphe incohérent : on la retire et le graphe précédent reste valide.
    return rails_.remove(*added).has_value();
}

/**
 * @brief Revient en mode sélection sans type actif, aperçu ni rail sélectionné.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditorController::cancel() noexcept {
    activePiece_.reset();
    selectedRail_.reset();
    preview_.reset();
    candidate_.reset();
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
 * @brief Expose le rail sélectionné.
 * @param none Aucun paramètre.
 * @return Identifiant de l'instance sélectionnée ou absence.
 */
std::optional<core::InstanceId> EditorController::selectedRail() const noexcept {
    return selectedRail_;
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
    return true;
}

} // namespace tinytracks::editor
