/**
 * @file camera_modes.hpp
 * @brief Fonctions de caméra du joueur (N8) au-dessus de la caméra libre : vue d'ensemble,
 *        caméra embarquée, poursuite, glissements entre deux vues et retour à la vue précédente. Sans
 *        Raylib ; la session lui confie la caméra et les véhicules à chaque image.
 */
#pragma once

#include "core/geometry.hpp"
#include "rendering/camera.hpp"
#include "rendering/camera_rig.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/** @brief Mode de la caméra du joueur. */
enum class CameraMode {
    /** @brief Caméra libre, menée par les gestes du joueur. */
    Free,
    /** @brief Caméra embarquée sur un véhicule (N8.2). */
    Onboard,
    /** @brief Poursuite du train actif de loin, rotation et zoom libres (N8.3). */
    Chase,
};

/** @brief Vitesse du regard autour en caméra embarquée, en radians par pixel. */
inline constexpr double kOnboardLookRate{0.008};

/**
 * @brief Fonctions de caméra du joueur : elles imposent une pose à la caméra libre par des
 *        glissements bornés, accompagnent un véhicule, puis rendent la caméra au joueur.
 *
 * L'objet ne lit ni le circuit ni la simulation : la session lui donne ce qu'il faut cadrer et
 * les véhicules présents à chaque image.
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
        leaveRide();
        glideTo(camera, rendering::overviewPose(bounds, camera.pose().yaw, viewport));
    }

    /**
     * @brief Monte à bord d'un véhicule (N8.2) : glissement depuis la vue affichée, puis la
     *        caméra suit le véhicule ; d'un véhicule à l'autre, la vue d'avant reste mémorisée.
     * @param camera Caméra du joueur.
     * @param mark Véhicule choisi, relevé à cette image.
     * @return Aucun (void).
     */
    void ride(const rendering::CameraController &camera, const rendering::RideMark &mark) {
        rememberView(camera);
        if (mode_ != CameraMode::Onboard) {
            lookYaw_ = 0.0;
            lookPitch_ = rendering::kOnboardPitch;
            size_ = rendering::kOnboardSize;
        }
        mode_ = CameraMode::Onboard;
        subject_ = mark.ride;
        goal_ = rendering::onboardPose(mark, lookYaw_, lookPitch_, size_);
        glide_.start(camera.displayedPose());
    }

    /**
     * @brief Poursuit un train de loin (N8.3) : glissement vers une vue de trois quarts arrière,
     *        puis la cible suit le véhicule à chaque image ; tourner et zoomer restent libres,
     *        glisser rend la caméra libre.
     * @param camera Caméra du joueur.
     * @param mark Véhicule suivi (en général la locomotive de tête du train actif).
     * @return Aucun (void).
     */
    void chase(const rendering::CameraController &camera, const rendering::RideMark &mark) {
        rememberView(camera);
        mode_ = CameraMode::Chase;
        subject_ = mark.ride;
        chaseYaw_ = std::remainder(-mark.yaw + rendering::kChaseYawOffset, 2.0 * std::numbers::pi);
        goal_ =
            rendering::chasePose(mark, chaseYaw_, rendering::kChasePitch, rendering::kChaseSize);
        glide_.start(camera.displayedPose());
    }

    /**
     * @brief Revient en glissant à la vue d'avant le mode (Échap, N8.2).
     * @param camera Caméra du joueur.
     * @return Vrai si un retour a été lancé, faux s'il n'y avait rien à quitter.
     */
    bool goBack(const rendering::CameraController &camera) {
        if (!canGoBack()) {
            return false;
        }
        const auto target = previous_.value_or(rendering::defaultCameraPose());
        mode_ = CameraMode::Free;
        subject_.reset();
        previous_.reset();
        glideTo(camera, target);
        return true;
    }

    /**
     * @brief Indique si Échap a une vue à rendre.
     * @param none Aucun paramètre.
     * @return Vrai en caméra embarquée ou en poursuite.
     */
    [[nodiscard]] bool canGoBack() const noexcept {
        return mode_ != CameraMode::Free;
    }

    /**
     * @brief Transmet les gestes de caméra de l'image au mode courant.
     *
     * Caméra libre : le glissement en cours s'arrête là où il en est et la caméra reçoit les
     * gestes. Caméra embarquée : glisser ne déplace rien, tourner fait regarder autour, la
     * molette rapproche ou éloigne la vue. Poursuite : tourner et zoomer agissent sur la caméra
     * autour du train (sans zoom vers le pointeur, la cible restant le train) ; glisser rend la
     * caméra libre, qui reçoit alors le geste.
     * @param camera Caméra du joueur.
     * @param pan Déplacement écran demandé, en pixels.
     * @param orbit Rotation demandée, en pixels.
     * @param zoom Variation logarithmique du zoom, positive pour rapprocher.
     * @return Vrai si le mode a pris les gestes (la caméra libre ne doit pas les recevoir).
     */
    bool steer(rendering::CameraController &camera, core::Vec2 pan, core::Vec2 orbit,
               double zoom) noexcept {
        const bool panned = pan.x != 0.0 || pan.y != 0.0;
        const bool moved = panned || orbit.x != 0.0 || orbit.y != 0.0 || zoom != 0.0;
        if (mode_ == CameraMode::Chase && panned) {
            leaveRide();
        }
        if (mode_ == CameraMode::Free) {
            if (moved) {
                glide_.stop();
            }
            return false;
        }
        if (mode_ == CameraMode::Chase) {
            if (moved) {
                glide_.stop();
            }
            camera.orbit(orbit);
            camera.zoom(zoom);
            return true;
        }
        if (std::isfinite(orbit.x) && std::isfinite(orbit.y)) {
            lookYaw_ =
                std::remainder(lookYaw_ - orbit.x * kOnboardLookRate, 2.0 * std::numbers::pi);
            lookPitch_ = std::clamp(lookPitch_ + orbit.y * kOnboardLookRate,
                                    rendering::kOnboardMinPitch, rendering::kOnboardMaxPitch);
        }
        if (std::isfinite(zoom)) {
            size_ = std::clamp(size_ * std::exp(-std::clamp(zoom, -5.0, 5.0)),
                               rendering::kOnboardMinSize, rendering::kOnboardMaxSize);
        }
        return true;
    }

    /**
     * @brief Applique à la caméra la pose de l'image ; à appeler après CameraController::update.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param camera Caméra du joueur, placée sans lissage par les modes.
     * @param marks Véhicules présents à cette image.
     * @return Vrai si le véhicule accompagné a disparu (supprimé, déraillé, soulevé) : la
     *         caméra glisse alors vers la vue d'avant.
     */
    bool update(double seconds, rendering::CameraController &camera,
                std::span<const rendering::RideMark> marks) {
        bool lost = false;
        if (mode_ == CameraMode::Onboard) {
            const auto found = std::ranges::find(marks, *subject_, &rendering::RideMark::ride);
            if (found == marks.end()) {
                lost = goBack(camera);
            } else {
                goal_ = rendering::onboardPose(*found, lookYaw_, lookPitch_, size_);
                if (!glide_.active()) {
                    camera.setPose(goal_);
                }
            }
        } else if (mode_ == CameraMode::Chase) {
            const auto found = std::ranges::find(marks, *subject_, &rendering::RideMark::ride);
            if (found == marks.end()) {
                lost = goBack(camera);
            } else if (glide_.active()) {
                goal_ = rendering::chasePose(*found, chaseYaw_, rendering::kChasePitch,
                                             rendering::kChaseSize);
            } else {
                // Rotation et zoom restent ceux du joueur ; seule la cible suit le train.
                const auto shown = camera.displayedPose();
                camera.follow(
                    rendering::chasePose(*found, shown.yaw, shown.pitch, shown.size).target);
            }
        }
        if (glide_.active()) {
            camera.setPose(glide_.advance(seconds, goal_));
        }
        return lost;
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
     * @brief Donne le mode courant.
     * @param none Aucun paramètre.
     * @return Mode de la caméra.
     */
    [[nodiscard]] CameraMode mode() const noexcept {
        return mode_;
    }

    /**
     * @brief Donne le véhicule accompagné.
     * @param none Aucun paramètre.
     * @return Identité du véhicule, ou absence en caméra libre.
     */
    [[nodiscard]] std::optional<rendering::RideId> subject() const noexcept {
        return subject_;
    }

    /**
     * @brief Revient à l'état initial : caméra libre, aucun glissement, aucune vue mémorisée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        *this = CameraModes{};
    }

private:
    /**
     * @brief Mémorise la vue rendue par Échap en quittant la caméra libre ; d'un mode à
     *        l'autre, la vue d'avant le premier reste mémorisée.
     * @param camera Caméra du joueur.
     * @return Aucun (void).
     */
    void rememberView(const rendering::CameraController &camera) {
        if (mode_ == CameraMode::Free) {
            previous_ = glide_.active() ? goal_ : camera.pose();
        }
    }

    /**
     * @brief Quitte le véhicule accompagné sans glissement de retour (une autre vue le
     *        remplace).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void leaveRide() noexcept {
        mode_ = CameraMode::Free;
        subject_.reset();
        previous_.reset();
    }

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

    /** @brief Mode courant. */
    CameraMode mode_{CameraMode::Free};
    /** @brief Véhicule accompagné, présent hors caméra libre. */
    std::optional<rendering::RideId> subject_;
    /** @brief Vue d'avant le mode, rendue par goBack. */
    std::optional<rendering::CameraPose> previous_;
    /** @brief Glissement en cours vers goal_. */
    rendering::CameraGlide glide_;
    /** @brief Pose d'arrivée du glissement en cours, ou pose du mode à cette image. */
    rendering::CameraPose goal_{rendering::defaultCameraPose()};
    /** @brief Décalage d'azimut du regard en caméra embarquée, en radians. */
    double lookYaw_{};
    /** @brief Inclinaison du regard en caméra embarquée, en radians. */
    double lookPitch_{rendering::kOnboardPitch};
    /** @brief Hauteur de projection en caméra embarquée, en unités du monde. */
    double size_{rendering::kOnboardSize};
    /** @brief Azimut d'arrivée de la poursuite, en radians. */
    double chaseYaw_{};
};

} // namespace tinytracks::app
