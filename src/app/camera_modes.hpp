/**
 * @file camera_modes.hpp
 * @brief Fonctions de caméra du joueur (N8) au-dessus de la caméra libre : vue d'ensemble et
 *        glissements entre deux vues. Sans Raylib ; la session lui confie la caméra à chaque
 *        image.
 */
#pragma once

#include "core/geometry.hpp"
#include "rendering/camera.hpp"
#include "rendering/camera_rig.hpp"

#include <optional>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Fonctions de caméra du joueur : elles imposent une pose à la caméra libre par des
 *        glissements bornés, puis la lui rendent.
 *
 * L'objet ne lit ni le circuit ni la simulation : la session lui donne ce qu'il faut cadrer.
 */
class CameraModes {
public:
    /**
     * @brief Cadre tout le circuit vu du dessus en glissant depuis la vue affichée (N8.1).
     * @param camera Caméra du joueur.
     * @param bounds Rectangle couvert par le circuit, ou absence pour un plateau vide (vue par
     *        défaut).
     * @param viewport Dimensions de la surface, pour les proportions du cadrage.
     * @return Aucun (void).
     */
    void overview(const rendering::CameraController &camera,
                  const std::optional<rendering::GroundBounds> &bounds, core::Viewport viewport) {
        glideTo(camera, rendering::overviewPose(bounds, camera.pose().yaw, viewport));
    }

    /**
     * @brief Le joueur reprend la caméra en main (glisser, tourner, zoomer, recentrer) : le
     *        glissement en cours s'arrête là où il en est.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void takeOver() noexcept {
        glide_.stop();
    }

    /**
     * @brief Applique à la caméra la pose de l'image ; à appeler après CameraController::update.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param camera Caméra du joueur, placée sans lissage pendant un glissement.
     * @return Aucun (void).
     */
    void update(double seconds, rendering::CameraController &camera) {
        if (glide_.active()) {
            camera.setPose(glide_.advance(seconds, goal_));
        }
    }

    /**
     * @brief Indique si un glissement est en cours.
     * @param none Aucun paramètre.
     * @return Vrai jusqu'à la fin de la durée du glissement ou une reprise en main.
     */
    [[nodiscard]] bool gliding() const noexcept {
        return glide_.active();
    }

    /**
     * @brief Revient à l'état initial : caméra libre, aucun glissement.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        *this = CameraModes{};
    }

private:
    /**
     * @brief Lance un glissement de la vue affichée vers une pose fixe.
     * @param camera Caméra du joueur, dont la pose affichée est le départ.
     * @param goal Pose d'arrivée.
     * @return Aucun (void).
     */
    void glideTo(const rendering::CameraController &camera, const rendering::CameraPose &goal) {
        goal_ = goal;
        glide_.start(camera.displayedPose());
    }

    /** @brief Glissement en cours vers goal_. */
    rendering::CameraGlide glide_;
    /** @brief Pose d'arrivée du glissement en cours. */
    rendering::CameraPose goal_{rendering::defaultCameraPose()};
};

} // namespace tinytracks::app
