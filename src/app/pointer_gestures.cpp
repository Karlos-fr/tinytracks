/**
 * @file pointer_gestures.cpp
 * @brief Implémente le rectangle de sélection et le glissement des groupes de pièces.
 */
#include "app/pointer_gestures.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

/**
 * @brief Énumère les pièces qui portent un convoi et ne peuvent pas être soulevées.
 * @param editor Circuit courant.
 * @param simulation Simulation, dont la flotte.
 * @return Identifiants sans doublon, vide sans convoi.
 */
std::vector<tinytracks::core::InstanceId>
lockedRails(const tinytracks::editor::EditorController &editor,
            const tinytracks::simulation::Simulation &simulation) {
    return simulation.occupiedRails(editor.catalog(), editor.railList(), editor.network());
}

} // namespace

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Oublie le geste en cours et son rectangle.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void PointerGestures::reset() noexcept {
    gesture_ = PointerGesture::None;
    selectionBox_.reset();
    brush_ = false;
}

/**
 * @brief Fait avancer le geste d'une image.
 * @param consumed Vrai si l'interface possède le pointeur à cette image.
 * @param actions Gestes normalisés de cette image.
 * @param viewport Dimensions de la surface.
 * @param editor Éditeur des pièces.
 * @param simulation Simulation, dont la locomotive.
 * @param camera Caméra de l'image.
 * @param feedback Retours visuels.
 * @return Faux si l'éditeur signale un graphe incohérent.
 */
bool PointerGestures::apply(bool consumed, const platform::InputActions &actions,
                            core::Viewport viewport, editor::EditorController &editor,
                            const simulation::Simulation &simulation,
                            const rendering::CameraController &camera, EditFeedback &feedback) {
    // Au toucher, glisser un doigt déplace la caméra : rectangle et glissement sont réservés
    // à la souris tant que l'interface tactile n'a pas de geste dédié.
    if (actions.pressed && !consumed && editor.treeInHand() && !editor.pasting() &&
        !actions.touch) {
        // Arbre en main (N4.5) : un tap pose un arbre, un glissement peint une forêt ; avec
        // Maj à l'appui, il gomme les arbres.
        gesture_ = PointerGesture::Pending;
        start_ = actions.pointer;
        additive_ = actions.fine;
        brush_ = true;
    } else if (actions.pressed && !consumed && !editor.activePiece() && !editor.pasting() &&
               !actions.touch) {
        gesture_ = PointerGesture::Pending;
        start_ = actions.pointer;
        additive_ = actions.fine;
        brush_ = false;
        // L'appui vise la pièce la plus proche de la caméra le long du rayon, même en hauteur.
        ray_ = camera.pickRay(actions.pointer, viewport);
        onRail_ = ray_ && editor.railAlong(*ray_).has_value();
    }
    if (gesture_ == PointerGesture::Pending && actions.down &&
        std::hypot(actions.pointer.x - start_.x, actions.pointer.y - start_.y) > kDragThreshold) {
        if (brush_) {
            editor.beginTreeBrush();
            gesture_ = PointerGesture::Brush;
        } else if (onRail_ && ray_) {
            const auto started = editor.beginMoveAlong(*ray_, lockedRails(editor, simulation));
            if (started) {
                gesture_ = PointerGesture::Move;
                feedback.startLift(editor);
            } else {
                gesture_ = PointerGesture::Ignored;
                for (const auto id : started.error().blocking) {
                    feedback.startShake(id);
                }
            }
        } else {
            gesture_ = PointerGesture::Box;
        }
    }
    if (gesture_ == PointerGesture::Move && actions.down) {
        // Le groupe suit le pointeur dans le plan de la voie saisie : il reste sous le curseur.
        const auto ray = camera.pickRay(actions.pointer, viewport);
        if (ray) {
            editor.updateMoveAlong(*ray);
        }
    }
    if (gesture_ == PointerGesture::Brush && actions.down) {
        const auto ray = camera.pickRay(actions.pointer, viewport);
        if (ray) {
            static_cast<void>(editor.brushTreesAlong(*ray, additive_));
        }
    }
    if (gesture_ == PointerGesture::Box) {
        selectionBox_ = ui::Rect{
            std::min(start_.x, actions.pointer.x), std::min(start_.y, actions.pointer.y),
            std::abs(actions.pointer.x - start_.x), std::abs(actions.pointer.y - start_.y)};
    }
    if (actions.down || gesture_ == PointerGesture::None) {
        return true;
    }
    // Relâchement (ou bouton qui n'est plus enfoncé) : le geste se termine.
    bool coherent = true;
    if (gesture_ == PointerGesture::Move) {
        coherent = finishMove(editor, simulation, feedback);
    } else if (gesture_ == PointerGesture::Brush) {
        // Tout le coup de pinceau tient en une seule étape d'historique.
        coherent = editor.endTreeBrush();
    } else if (gesture_ == PointerGesture::Box && selectionBox_) {
        selectInBox(*selectionBox_, viewport, editor, camera);
    }
    reset();
    return coherent;
}

/**
 * @brief Sélectionne les pièces dont le centre projeté est dans un rectangle.
 * @param box Rectangle en pixels logiques.
 * @param viewport Dimensions de la surface.
 * @param editor Éditeur dont la sélection change.
 * @param camera Caméra de l'image.
 * @return Aucun (void).
 */
void PointerGestures::selectInBox(const ui::Rect &box, core::Viewport viewport,
                                  editor::EditorController &editor,
                                  const rendering::CameraController &camera) const {
    std::vector<core::InstanceId> inside;
    for (const auto &rail : editor.rails()) {
        const auto center = railCenter(editor.catalog(), rail);
        const auto pixel = camera.projectPoint(
            {center.x, railHeight(editor.catalog(), rail, center), center.z}, viewport);
        if (pixel && pixel->x >= box.x && pixel->x <= box.x + box.width && pixel->y >= box.y &&
            pixel->y <= box.y + box.height) {
            inside.push_back(rail.id);
        }
    }
    editor.selectRails(inside, additive_);
}

/**
 * @brief Relâche le groupe soulevé : pose avec rebond ou retour en douceur à l'origine.
 * @param editor Éditeur qui pose le groupe.
 * @param simulation Simulation, dont la locomotive.
 * @param feedback Retours visuels du relâchement.
 * @return Faux si l'éditeur signale un graphe incohérent.
 */
bool PointerGestures::finishMove(editor::EditorController &editor,
                                 const simulation::Simulation &simulation, EditFeedback &feedback) {
    const auto snap = editor.moveSnap();
    const std::vector<railway::PlacedRail> group(editor.moveGroup().begin(),
                                                 editor.moveGroup().end());
    const auto outcome = editor.commitMove(lockedRails(editor, simulation));
    if (outcome == editor::MoveOutcome::Broken) {
        return false;
    }
    if (outcome == editor::MoveOutcome::Returned) {
        feedback.returnLift();
        return true;
    }
    // Posé : le groupe reprend sa place dans la liste et rebondit, avec un seul anneau.
    feedback.dropLift();
    std::optional<railway::RailPoint> ring;
    if (snap) {
        ring = snap->target.geometry.point;
    } else if (!group.empty()) {
        railway::RailPoint sum;
        for (const auto &rail : group) {
            const auto center = railCenter(editor.catalog(), rail);
            sum.x += center.x;
            sum.z += center.z;
        }
        const auto count = static_cast<double>(group.size());
        ring = railway::RailPoint{sum.x / count, sum.z / count};
    }
    bool first = true;
    for (const auto &rail : group) {
        feedback.startPlacementPulse(editor, rail.id, ring, first);
        first = false;
    }
    return true;
}

/**
 * @brief Annule le geste en cours.
 * @param editor Éditeur dont le déplacement est abandonné.
 * @param feedback Retours visuels, pour le retour du groupe.
 * @return Aucun (void).
 */
void PointerGestures::abort(editor::EditorController &editor, EditFeedback &feedback) noexcept {
    if (gesture_ == PointerGesture::Move && editor.moving()) {
        editor.cancelMove();
        feedback.returnLift();
    }
    if (gesture_ == PointerGesture::Brush) {
        // Les arbres déjà semés restent : le coup interrompu devient une étape annulable.
        static_cast<void>(editor.endTreeBrush());
    }
    reset();
}

/**
 * @brief Applique Échap au geste en cours.
 * @param editor Éditeur dont le déplacement est abandonné.
 * @param feedback Retours visuels, pour le retour du groupe.
 * @return Vrai si Échap a été consommée par le geste.
 */
bool PointerGestures::cancel(editor::EditorController &editor, EditFeedback &feedback) noexcept {
    if (!dragging()) {
        return false;
    }
    abort(editor, feedback);
    gesture_ = PointerGesture::Ignored;
    return true;
}

/**
 * @brief Indique si un glissement ou un rectangle est en cours.
 * @param none Aucun paramètre.
 * @return Vrai pendant Move, Box ou Brush.
 */
bool PointerGestures::dragging() const noexcept {
    return gesture_ == PointerGesture::Move || gesture_ == PointerGesture::Box ||
           gesture_ == PointerGesture::Brush;
}

/**
 * @brief Indique si aucun geste n'est en cours.
 * @param none Aucun paramètre.
 * @return Vrai en phase None.
 */
bool PointerGestures::idle() const noexcept {
    return gesture_ == PointerGesture::None;
}

/**
 * @brief Expose le rectangle de sélection en cours.
 * @param none Aucun paramètre.
 * @return Rectangle en pixels logiques, ou absence.
 */
const std::optional<ui::Rect> &PointerGestures::selectionBox() const noexcept {
    return selectionBox_;
}

} // namespace tinytracks::app
