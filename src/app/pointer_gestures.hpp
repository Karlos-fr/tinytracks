/**
 * @file pointer_gestures.hpp
 * @brief Déclare le geste principal du mode sélection : appui, rectangle de sélection et
 *        glissement d'un groupe de pièces, jusqu'au relâchement.
 */
#pragma once

#include "app/edit_feedback.hpp"
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "platform/common/input.hpp"
#include "rendering/camera.hpp"
#include "simulation/simulation.hpp"
#include "ui/rect.hpp"

#include <cstdint>
#include <optional>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/** @brief Phase du geste principal en mode sélection (aucune pièce en main) ou d'un arbre. */
enum class PointerGesture : std::uint8_t {
    /** @brief Aucun geste en cours. */
    None,
    /** @brief Bouton enfoncé sur le plateau, encore sous le seuil de glissement. */
    Pending,
    /** @brief Rectangle de sélection tracé depuis le sol vide. */
    Box,
    /** @brief Groupe soulevé qui suit le pointeur. */
    Move,
    /** @brief Pinceau à forêt ou gomme à arbres, un arbre en main (N4.5). */
    Brush,
    /** @brief Geste refusé ou annulé : ignoré jusqu'au relâchement. */
    Ignored,
};

/**
 * @brief Geste principal du mode sélection, à la souris.
 *
 * Un appui sur le plateau sans pièce en main devient, au-delà de kDragThreshold pixels, un
 * glissement s'il a commencé sur une pièce, sinon un rectangle de sélection. Le relâchement
 * pose le groupe ou sélectionne les pièces du rectangle ; un tap reste traité par l'éditeur.
 */
class PointerGestures {
public:
    /** @brief Distance au-delà de laquelle un appui devient un glissement, en pixels. */
    static constexpr double kDragThreshold{6.0};

    /**
     * @brief Oublie le geste en cours et son rectangle, sans toucher à l'éditeur.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Fait avancer le geste d'une image : début, seuil, suivi et relâchement.
     * @param consumed Vrai si l'interface possède le pointeur à cette image.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking et la projection.
     * @param editor Éditeur qui soulève, déplace, pose ou sélectionne les pièces.
     * @param simulation Simulation, dont la locomotive bloque les pièces qui la portent.
     * @param camera Caméra de l'image, pour viser et projeter.
     * @param feedback Retours visuels (soulèvement, secousses, rebonds).
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    [[nodiscard]] bool apply(bool consumed, const platform::InputActions &actions,
                             core::Viewport viewport, editor::EditorController &editor,
                             const simulation::Simulation &simulation,
                             const rendering::CameraController &camera, EditFeedback &feedback);

    /**
     * @brief Annule le geste en cours : le groupe soulevé revient en douceur, le rectangle
     *        disparaît.
     * @param editor Éditeur dont le déplacement est abandonné.
     * @param feedback Retours visuels, pour le retour du groupe.
     * @return Aucun (void).
     */
    void abort(editor::EditorController &editor, EditFeedback &feedback) noexcept;

    /**
     * @brief Applique Échap au geste : un glissement ou un rectangle en cours est annulé et le
     *        reste du geste ignoré jusqu'au relâchement.
     * @param editor Éditeur dont le déplacement est abandonné.
     * @param feedback Retours visuels, pour le retour du groupe.
     * @return Vrai si Échap a été consommée par le geste.
     */
    bool cancel(editor::EditorController &editor, EditFeedback &feedback) noexcept;

    /**
     * @brief Indique si un glissement ou un rectangle est en cours.
     * @param none Aucun paramètre.
     * @return Vrai pendant Move, Box ou Brush (pinceau à forêt, N4.5).
     */
    [[nodiscard]] bool dragging() const noexcept;

    /**
     * @brief Indique si aucun geste n'est en cours, pas même un appui sous le seuil.
     * @param none Aucun paramètre.
     * @return Vrai en phase None.
     */
    [[nodiscard]] bool idle() const noexcept;

    /**
     * @brief Expose le rectangle de sélection en cours.
     * @param none Aucun paramètre.
     * @return Rectangle en pixels logiques, ou absence.
     */
    [[nodiscard]] const std::optional<ui::Rect> &selectionBox() const noexcept;

private:
    /**
     * @brief Sélectionne les pièces dont le centre d'empreinte, projeté à l'écran à la hauteur
     *        de sa voie, est dans un rectangle.
     * @param box Rectangle en pixels logiques.
     * @param viewport Dimensions de la surface.
     * @param editor Éditeur dont la sélection change.
     * @param camera Caméra de l'image.
     * @return Aucun (void).
     */
    void selectInBox(const ui::Rect &box, core::Viewport viewport, editor::EditorController &editor,
                     const rendering::CameraController &camera) const;

    /**
     * @brief Relâche le groupe soulevé : pose avec rebond ou retour en douceur à l'origine.
     * @param editor Éditeur qui pose le groupe.
     * @param simulation Simulation, dont la locomotive bloque les pièces qui la portent.
     * @param feedback Retours visuels du relâchement.
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    [[nodiscard]] static bool finishMove(editor::EditorController &editor,
                                         const simulation::Simulation &simulation,
                                         EditFeedback &feedback);

    /** @brief Phase du geste principal en mode sélection. */
    PointerGesture gesture_{PointerGesture::None};
    /** @brief Position écran de l'appui qui a commencé le geste, en pixels logiques. */
    core::Vec2 start_{};
    /** @brief Rayon de visée de l'appui, absent hors du plateau visible. */
    std::optional<core::Ray> ray_;
    /** @brief Vrai si l'appui a commencé sur une pièce (glissement) plutôt que sur le sol. */
    bool onRail_{};
    /** @brief Vrai si Maj était maintenu à l'appui : le rectangle ajoute à la sélection. */
    bool additive_{};
    /** @brief Vrai si l'appui en attente a commencé avec un arbre en main (pinceau). */
    bool brush_{};
    /** @brief Rectangle de sélection en cours, en pixels logiques. */
    std::optional<ui::Rect> selectionBox_;
};

} // namespace tinytracks::app
