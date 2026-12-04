/**
 * @file camera_rig.hpp
 * @brief Calculs purs des fonctions de caméra (N8) : vue d'ensemble cadrée sur le circuit,
 *        glissement borné et déterministe d'une pose vers une autre. Sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/math_utils.hpp"
#include "rendering/camera.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Durée d'un glissement de caméra entre deux vues, en secondes. */
inline constexpr double kGlideSeconds{0.9};
/** @brief Inclinaison de la vue d'ensemble, presque à la verticale, en radians (environ 74°). */
inline constexpr double kOverviewPitch{1.3};
/** @brief Marge de la vue d'ensemble autour du circuit (1,15 : 15 % d'air en plus). */
inline constexpr double kOverviewMargin{1.15};

/** @brief Rectangle au sol (plan X/Z) couvert par le circuit, en unités du monde. */
struct GroundBounds {
    /** @brief Plus petite abscisse X. */
    double minX{};
    /** @brief Plus grande abscisse X. */
    double maxX{};
    /** @brief Plus petite ordonnée Z. */
    double minZ{};
    /** @brief Plus grande ordonnée Z. */
    double maxZ{};

    /**
     * @brief Étend le rectangle pour contenir un point du sol.
     * @param x Abscisse X du point, en unités du monde.
     * @param z Ordonnée Z du point, en unités du monde.
     * @return Aucun (void).
     */
    void include(double x, double z) noexcept {
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minZ = std::min(minZ, z);
        maxZ = std::max(maxZ, z);
    }
};

/**
 * @brief Donne la pose de référence de la scène, celle du recentrage (touche R).
 * @param none Aucun paramètre.
 * @return Cible à l'origine, azimut d'un huitième de tour, inclinaison 0,96, hauteur 12.
 */
[[nodiscard]] inline CameraPose defaultCameraPose() noexcept {
    return {{}, std::numbers::pi / 4.0, 0.96, 12.0};
}

/**
 * @brief Cadre tout le circuit vu du dessus (N8.1).
 *
 * L'azimut retenu est le quart de tour le plus proche de celui du joueur : le plan reste lisible
 * (rails parallèles aux bords de l'écran) sans le désorienter. La hauteur de projection est la
 * plus petite qui contient les quatre coins du rectangle, à la fois en hauteur et en largeur
 * selon les proportions de la fenêtre, plus kOverviewMargin, bornée aux limites du zoom.
 * @param bounds Rectangle couvert par le circuit, ou absence pour un plateau vide.
 * @param yaw Azimut actuel de la caméra, en radians ; non fini : zéro.
 * @param viewport Dimensions de la surface en pixels logiques ; invalide : proportions 4/3.
 * @return Pose de la vue d'ensemble, ou pose de référence pour un plateau vide ou des bornes
 *         non finies.
 */
[[nodiscard]] inline CameraPose overviewPose(const std::optional<GroundBounds> &bounds, double yaw,
                                             core::Viewport viewport) noexcept {
    if (!bounds || !std::isfinite(bounds->minX) || !std::isfinite(bounds->maxX) ||
        !std::isfinite(bounds->minZ) || !std::isfinite(bounds->maxZ) ||
        bounds->maxX < bounds->minX || bounds->maxZ < bounds->minZ) {
        return defaultCameraPose();
    }
    constexpr double kQuarter = std::numbers::pi / 2.0;
    const double turned = std::isfinite(yaw) ? std::round(yaw / kQuarter) * kQuarter : 0.0;
    const double aligned = std::remainder(turned, 2.0 * std::numbers::pi);
    const double aspect = viewport.width > 0.0 && viewport.height > 0.0 &&
                                  std::isfinite(viewport.width) && std::isfinite(viewport.height)
                              ? viewport.width / viewport.height
                              : 4.0 / 3.0;
    const double halfX = (bounds->maxX - bounds->minX) * 0.5;
    const double halfZ = (bounds->maxZ - bounds->minZ) * 0.5;
    // Projection des demi-axes du rectangle sur les axes de l'écran (même rotation que
    // CameraController::projectGround) ; la profondeur se raccourcit de sin(inclinaison).
    const double cosYaw = std::abs(std::cos(aligned));
    const double sinYaw = std::abs(std::sin(aligned));
    const double horizontal = cosYaw * halfX + sinYaw * halfZ;
    const double vertical = (sinYaw * halfX + cosYaw * halfZ) * std::sin(kOverviewPitch);
    const double size = std::max(2.0 * vertical, 2.0 * horizontal / aspect) * kOverviewMargin;
    return {{(bounds->minX + bounds->maxX) * 0.5, 0.0, (bounds->minZ + bounds->maxZ) * 0.5},
            aligned,
            kOverviewPitch,
            std::clamp(size, CameraController::kMinSize, CameraController::kMaxSize)};
}

/**
 * @brief Mélange deux poses : cible et inclinaison en ligne droite, azimut par le plus court
 *        chemin, hauteur de projection en progression géométrique (le zoom paraît régulier).
 * @param from Pose de départ.
 * @param to Pose d'arrivée.
 * @param t Avancement, borné à [0, 1] ; non fini : zéro.
 * @return Pose intermédiaire ; from pour t = 0 et to pour t = 1.
 */
[[nodiscard]] inline CameraPose blendPoses(const CameraPose &from, const CameraPose &to,
                                           double t) noexcept {
    const double k = std::isfinite(t) ? std::clamp(t, 0.0, 1.0) : 0.0;
    if (k >= 1.0) {
        return to;
    }
    const double turn = std::remainder(to.yaw - from.yaw, 2.0 * std::numbers::pi);
    const double size = from.size > 0.0 && to.size > 0.0
                            ? from.size * std::pow(to.size / from.size, k)
                            : from.size + (to.size - from.size) * k;
    return {{from.target.x + (to.target.x - from.target.x) * k, 0.0,
             from.target.z + (to.target.z - from.target.z) * k},
            from.yaw + turn * k,
            from.pitch + (to.pitch - from.pitch) * k,
            size};
}

/**
 * @brief Glissement de caméra d'une durée fixe : jamais de coupure, jamais d'attente sans fin.
 *
 * Le départ est figé au lancement ; l'arrivée est relue à chaque image, ce qui permet de
 * rejoindre une cible en mouvement (un train) : la pose suit blendPoses avec un avancement
 * adouci par smoothstep, puis vaut exactement l'arrivée une fois la durée écoulée.
 */
class CameraGlide {
public:
    /**
     * @brief Lance un glissement depuis une pose.
     * @param from Pose de départ, en général la pose affichée.
     * @param seconds Durée du glissement en secondes ; non finie ou non positive : kGlideSeconds.
     * @return Aucun (void).
     */
    void start(const CameraPose &from, double seconds = kGlideSeconds) noexcept {
        from_ = from;
        elapsed_ = 0.0;
        duration_ = std::isfinite(seconds) && seconds > 0.0 ? seconds : kGlideSeconds;
        active_ = true;
    }

    /**
     * @brief Interrompt le glissement (le joueur reprend la caméra en main).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stop() noexcept {
        active_ = false;
    }

    /**
     * @brief Indique si un glissement est en cours.
     * @param none Aucun paramètre.
     * @return Vrai entre start et la fin de la durée (ou stop).
     */
    [[nodiscard]] bool active() const noexcept {
        return active_;
    }

    /**
     * @brief Fait avancer le glissement et donne la pose de l'image.
     * @param seconds Durée de l'image en secondes ; négative ou non finie : le temps ne passe pas.
     * @param goal Pose d'arrivée de cette image.
     * @return Pose intermédiaire, ou goal si le glissement est terminé ou inactif.
     */
    [[nodiscard]] CameraPose advance(double seconds, const CameraPose &goal) noexcept {
        if (!active_) {
            return goal;
        }
        if (std::isfinite(seconds) && seconds > 0.0) {
            elapsed_ = std::min(elapsed_ + seconds, duration_);
        }
        if (elapsed_ >= duration_) {
            active_ = false;
            return goal;
        }
        return blendPoses(from_, goal, core::smoothstep(elapsed_ / duration_));
    }

private:
    /** @brief Pose de départ, figée au lancement. */
    CameraPose from_{};
    /** @brief Temps écoulé depuis le lancement, en secondes, au plus duration_. */
    double elapsed_{};
    /** @brief Durée du glissement, en secondes, strictement positive. */
    double duration_{kGlideSeconds};
    /** @brief Vrai pendant le glissement. */
    bool active_{};
};

} // namespace tinytracks::rendering
