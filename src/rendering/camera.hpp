/**
 * @file camera.hpp
 * @brief Caméra orthographique pilotée à la souris, amortie, et picking au sol sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Paramètres lisibles par le backend graphique. */
struct CameraView {
    /** @brief Position de l'observateur. */
    core::Vec3 position{};
    /** @brief Cible au sol. */
    core::Vec3 target{};
    /** @brief Hauteur visible du viewport en unités du monde. */
    double verticalSize{};
};

/** @brief Pose complète d'une caméra : cible, azimut, inclinaison et hauteur de projection. */
struct CameraPose {
    /** @brief Point visé, au sol. */
    core::Vec3 target{};
    /** @brief Azimut en radians ; la caméra est en (sin, cos) de la cible. */
    double yaw{};
    /** @brief Inclinaison au-dessus de l'horizon, en radians. */
    double pitch{};
    /** @brief Hauteur de projection orthographique, en unités. */
    double size{};
};

/**
 * @brief Caméra orbitale orthographique lissée et bornée en inclinaison et zoom.
 *
 * Les gestes modifient une pose souhaitée ; la pose affichée la rejoint par lissage exponentiel.
 */
class CameraController {
public:
    /** @brief Hauteur visible minimale (zoom le plus proche), en unités du monde. */
    static constexpr double kMinSize{2.0};
    /** @brief Hauteur visible maximale (zoom le plus éloigné), en unités du monde. */
    static constexpr double kMaxSize{80.0};

    /**
     * @brief Donne la pose souhaitée de la caméra (celle vers laquelle elle converge).
     * @param none Aucun paramètre.
     * @return Pose souhaitée.
     */
    [[nodiscard]] CameraPose pose() const noexcept {
        return {desiredTarget_, desiredYaw_, desiredPitch_, desiredSize_};
    }

    /**
     * @brief Donne la pose affichée à cette image, qui rejoint la pose souhaitée par lissage ;
     *        départ des glissements de caméra (N8).
     * @param none Aucun paramètre.
     * @return Pose affichée.
     */
    [[nodiscard]] CameraPose displayedPose() const noexcept {
        return {target_, yaw_, pitch_, size_};
    }

    /**
     * @brief Place la caméra immédiatement à une pose (mode contemplation, P8.B3), sans
     *        lissage ; les valeurs non finies sont ignorées.
     * @param pose Pose voulue.
     * @return Aucun (void).
     */
    void setPose(const CameraPose &pose) noexcept {
        if (!isValidPose(pose)) {
            return;
        }
        desiredTarget_ = {pose.target.x, 0.0, pose.target.z};
        target_ = desiredTarget_;
        desiredYaw_ = std::remainder(pose.yaw, 2.0 * std::numbers::pi);
        yaw_ = desiredYaw_;
        desiredPitch_ = std::clamp(pose.pitch, 0.05, 1.5);
        pitch_ = desiredPitch_;
        desiredSize_ = pose.size;
        size_ = desiredSize_;
        zoomAnchor_.reset();
    }

    /**
     * @brief Fait revenir la caméra en douceur vers une pose (sortie du mode contemplation).
     * @param pose Pose voulue ; les valeurs non finies sont ignorées.
     * @return Aucun (void).
     */
    void returnTo(const CameraPose &pose) noexcept {
        if (!isValidPose(pose)) {
            return;
        }
        desiredTarget_ = {pose.target.x, 0.0, pose.target.z};
        desiredYaw_ = pose.yaw;
        desiredPitch_ = pose.pitch;
        desiredSize_ = pose.size;
        zoomAnchor_.reset();
        clampTarget();
    }

    /**
     * @brief Place la cible sur un point qui bouge (poursuite d'un train, N8.3) sans toucher à
     *        l'azimut, à l'inclinaison ni au zoom, qui gardent leur lissage ; la cible n'est pas
     *        lissée pour que le véhicule reste immobile à l'écran.
     * @param target Point du sol visé ; une valeur non finie est ignorée.
     * @return Aucun (void).
     */
    void follow(core::Vec3 target) noexcept {
        if (!std::isfinite(target.x) || !std::isfinite(target.z)) {
            return;
        }
        desiredTarget_ = {target.x, 0.0, target.z};
        target_ = desiredTarget_;
        zoomAnchor_.reset();
    }

    /**
     * @brief Borne la cible de la caméra dans un carré centré sur l'origine.
     * @param halfExtent Demi-côté strictement positif en unités du monde.
     * @return Aucun (void).
     */
    void setTargetBounds(double halfExtent) noexcept {
        if (std::isfinite(halfExtent) && halfExtent > 0.0) {
            targetHalfExtent_ = halfExtent;
            clampTarget();
        }
    }

    /**
     * @brief Déplace la cible pour suivre un glissement en pixels.
     * @param delta Déplacement du pointeur dans le viewport.
     * @param viewport Dimensions du viewport en pixels logiques.
     * @return Aucun (void).
     */
    void pan(core::Vec2 delta, core::Viewport viewport) noexcept {
        if (!(viewport.height >= 1.0) || !std::isfinite(viewport.height) ||
            !std::isfinite(delta.x) || !std::isfinite(delta.y)) {
            return;
        }
        if (delta.x != 0.0 || delta.y != 0.0) {
            // Le point visé par le dernier zoom glisse avec le plateau : l'ancre ne vaut plus.
            zoomAnchor_.reset();
        }
        delta.x = std::clamp(delta.x, -10000.0, 10000.0);
        delta.y = std::clamp(delta.y, -10000.0, 10000.0);
        const double scale = desiredSize_ / viewport.height;
        const double vertical = delta.y / std::sin(desiredPitch_);
        desiredTarget_.x -=
            (std::cos(desiredYaw_) * delta.x + std::sin(desiredYaw_) * vertical) * scale;
        desiredTarget_.z -=
            (-std::sin(desiredYaw_) * delta.x + std::cos(desiredYaw_) * vertical) * scale;
        clampTarget();
    }

    /**
     * @brief Fait tourner la caméra autour de sa cible.
     * @param delta Déplacement de rotation en pixels.
     * @return Aucun (void).
     */
    void orbit(core::Vec2 delta) noexcept {
        if (!std::isfinite(delta.x) || !std::isfinite(delta.y)) {
            return;
        }
        if (delta.x != 0.0 || delta.y != 0.0) {
            zoomAnchor_.reset();
        }
        desiredYaw_ = std::remainder(desiredYaw_ - delta.x * 0.008, 2.0 * std::numbers::pi);
        desiredPitch_ = std::clamp(desiredPitch_ + delta.y * 0.008, 0.45, 1.48);
    }

    /**
     * @brief Rapproche ou éloigne la caméra autour de sa cible en changeant la hauteur visible
     *        de sa projection orthographique, bornée à [kMinSize, kMaxSize].
     * @param amount Variation logarithmique, positive pour rapprocher.
     * @return Aucun (void).
     */
    void zoom(double amount) noexcept {
        if (std::isfinite(amount)) {
            desiredSize_ = std::clamp(desiredSize_ * std::exp(-std::clamp(amount, -5.0, 5.0)),
                                      kMinSize, kMaxSize);
        }
    }

    /**
     * @brief Zoome vers le point du sol situé sous le pointeur (molette ou centre d'un
     *        pincement, N8.6) : ce point reste sous le pointeur à chaque image du lissage, pas
     *        seulement à l'arrivée.
     *
     * Le point est calculé sur la pose souhaitée pour que plusieurs crans de molette successifs
     * convergent vers le même point malgré l'amorti de la pose affichée. Une cible bornée par le
     * bord du plateau rend l'ancrage impossible : le zoom se fait alors sans ancre.
     * @param amount Variation logarithmique, positive pour rapprocher.
     * @param pixel Position du pointeur dans le viewport, en pixels logiques.
     * @param viewport Dimensions du viewport en pixels logiques.
     * @return Aucun (void).
     */
    void zoomAt(double amount, core::Vec2 pixel, core::Viewport viewport) noexcept {
        const double before = desiredSize_;
        zoom(amount);
        if (!(viewport.width > 0.0 && viewport.height > 0.0) || !std::isfinite(viewport.width) ||
            !std::isfinite(viewport.height) || !std::isfinite(pixel.x) || !std::isfinite(pixel.y) ||
            desiredSize_ == before) {
            return;
        }
        const auto offset = groundOffset(pixel, viewport, before, desiredYaw_, desiredPitch_);
        const core::Vec3 ground{desiredTarget_.x + offset.x, 0.0, desiredTarget_.z + offset.y};
        const auto after = groundOffset(pixel, viewport, desiredSize_, desiredYaw_, desiredPitch_);
        const core::Vec3 wanted{ground.x - after.x, 0.0, ground.z - after.y};
        desiredTarget_ = wanted;
        clampTarget();
        if (desiredTarget_.x == wanted.x && desiredTarget_.z == wanted.z) {
            zoomAnchor_ = ZoomAnchor{ground, pixel, viewport};
        } else {
            zoomAnchor_.reset();
        }
    }

    /**
     * @brief Revient à la pose de référence de la scène.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void recenter() noexcept {
        desiredTarget_ = {};
        desiredYaw_ = std::numbers::pi / 4.0;
        desiredPitch_ = 0.96;
        desiredSize_ = 12.0;
        zoomAnchor_.reset();
    }

    /**
     * @brief Fait converger la pose affichée vers la pose souhaitée.
     * @param seconds Temps écoulé en secondes.
     * @return Aucun (void).
     */
    void update(double seconds) noexcept {
        if (!std::isfinite(seconds) || seconds <= 0.0) {
            return;
        }
        const double clamped = std::min(seconds, 0.25);
        // Lissage exponentiel : le déplacement suit le pointeur de près, le zoom et l'orbite
        // glissent un peu plus longtemps, ce qui adoucit les crans de molette sans mollesse.
        const double panWeight = 1.0 - std::exp(-kPanRate * clamped);
        const double orbitWeight = 1.0 - std::exp(-kOrbitRate * clamped);
        const double zoomWeight = 1.0 - std::exp(-kZoomRate * clamped);
        target_.x += (desiredTarget_.x - target_.x) * panWeight;
        target_.z += (desiredTarget_.z - target_.z) * panWeight;
        yaw_ = std::remainder(yaw_ + std::remainder(desiredYaw_ - yaw_, 2.0 * std::numbers::pi) *
                                         orbitWeight,
                              2.0 * std::numbers::pi);
        pitch_ += (desiredPitch_ - pitch_) * orbitWeight;
        size_ += (desiredSize_ - size_) * zoomWeight;
        if (zoomAnchor_) {
            // Zoom vers le pointeur (N8.6) : la cible affichée suit la hauteur affichée pour que
            // le point visé reste sous le pointeur pendant tout le lissage.
            const auto offset =
                groundOffset(zoomAnchor_->pixel, zoomAnchor_->viewport, size_, yaw_, pitch_);
            target_ = {zoomAnchor_->ground.x - offset.x, 0.0, zoomAnchor_->ground.z - offset.y};
            if (std::abs(size_ - desiredSize_) <= 1e-9 * desiredSize_) {
                zoomAnchor_.reset();
            }
        }
    }

    /**
     * @brief Calcule la vue orthographique correspondant à la pose affichée.
     * @param none Aucun paramètre.
     * @return Position, cible et hauteur de projection.
     */
    [[nodiscard]] CameraView view() const noexcept {
        const double horizontal = 64.0 * std::cos(pitch_);
        return {{target_.x + horizontal * std::sin(yaw_), 64.0 * std::sin(pitch_),
                 target_.z + horizontal * std::cos(yaw_)},
                target_,
                size_};
    }

    /**
     * @brief Intersecte le rayon orthographique du pixel avec le plan Y=0.
     * @param pixel Position dans le viewport.
     * @param viewport Dimensions du viewport en pixels logiques.
     * @return Position au sol ou aucune valeur hors viewport ou en cas d'entrée invalide.
     */
    [[nodiscard]] std::optional<core::Vec3> pickGround(core::Vec2 pixel,
                                                       core::Viewport viewport) const noexcept {
        if (!(viewport.width > 0.0 && viewport.height > 0.0) || !std::isfinite(viewport.width) ||
            !std::isfinite(viewport.height) || !std::isfinite(pixel.x) || !std::isfinite(pixel.y) ||
            pixel.x < 0.0 || pixel.y < 0.0 || pixel.x >= viewport.width ||
            pixel.y >= viewport.height) {
            return std::nullopt;
        }
        const double scale = size_ / viewport.height;
        const double horizontal = (pixel.x - viewport.width * 0.5) * scale;
        const double vertical = (pixel.y - viewport.height * 0.5) * scale / std::sin(pitch_);
        return core::Vec3{target_.x + std::cos(yaw_) * horizontal + std::sin(yaw_) * vertical, 0.0,
                          target_.z - std::sin(yaw_) * horizontal + std::cos(yaw_) * vertical};
    }

    /**
     * @brief Construit le rayon de visée orthographique d'un pixel.
     *
     * Tous les rayons d'une caméra orthographique sont parallèles : l'origine est le point du sol
     * donné par pickGround, la direction va de l'observateur vers sa cible. Intersecté avec le
     * plan d'une voie en hauteur, il donne le point réellement sous le pointeur à cette altitude.
     * @param pixel Position dans le viewport.
     * @param viewport Dimensions du viewport en pixels logiques.
     * @return Rayon, ou aucune valeur hors viewport ou en cas d'entrée invalide.
     */
    [[nodiscard]] std::optional<core::Ray> pickRay(core::Vec2 pixel,
                                                   core::Viewport viewport) const noexcept {
        const auto ground = pickGround(pixel, viewport);
        if (!ground) {
            return std::nullopt;
        }
        return core::Ray{*ground, viewDirection()};
    }

    /**
     * @brief Projette un point du monde, à sa hauteur, dans le viewport.
     *
     * Le point est d'abord ramené le long du rayon de visée jusqu'au sol, puis projeté comme un
     * point du sol : une voie en hauteur apparaît ainsi plus près de l'observateur.
     * @param point Point du monde en unités du monde.
     * @param viewport Dimensions du viewport en pixels logiques.
     * @return Position en pixels logiques, éventuellement hors du viewport, ou absence en cas
     *         d'entrée invalide.
     */
    [[nodiscard]] std::optional<core::Vec2> projectPoint(core::Vec3 point,
                                                         core::Viewport viewport) const noexcept {
        if (!std::isfinite(point.y)) {
            return std::nullopt;
        }
        const auto direction = viewDirection();
        const double t = point.y / direction.y;
        return projectGround({point.x - t * direction.x, 0.0, point.z - t * direction.z}, viewport);
    }

    /**
     * @brief Projette un point du sol (plan Y=0) dans le viewport : inverse de pickGround.
     * @param ground Point du sol en unités du monde ; sa hauteur est ignorée.
     * @param viewport Dimensions du viewport en pixels logiques.
     * @return Position en pixels logiques, éventuellement hors du viewport, ou absence en cas
     *         d'entrée invalide.
     */
    [[nodiscard]] std::optional<core::Vec2> projectGround(core::Vec3 ground,
                                                          core::Viewport viewport) const noexcept {
        if (!(viewport.width > 0.0 && viewport.height > 0.0) || !std::isfinite(viewport.width) ||
            !std::isfinite(viewport.height) || !std::isfinite(ground.x) ||
            !std::isfinite(ground.z)) {
            return std::nullopt;
        }
        // Rotation inverse (transposée) de celle de pickGround.
        const double dx = ground.x - target_.x;
        const double dz = ground.z - target_.z;
        const double horizontal = std::cos(yaw_) * dx - std::sin(yaw_) * dz;
        const double vertical = std::sin(yaw_) * dx + std::cos(yaw_) * dz;
        const double scale = size_ / viewport.height;
        return core::Vec2{viewport.width * 0.5 + horizontal / scale,
                          viewport.height * 0.5 + vertical * std::sin(pitch_) / scale};
    }

    /**
     * @brief Retourne la direction au sol de l'axe horizontal de l'écran (vers la droite).
     * @param none Aucun paramètre.
     * @return Vecteur unitaire X/Z (composante y nulle).
     */
    [[nodiscard]] core::Vec3 screenRight() const noexcept {
        return {std::cos(yaw_), 0.0, -std::sin(yaw_)};
    }

private:
    /**
     * @brief Indique si une pose imposée est utilisable.
     * @param pose Pose à vérifier (la hauteur de sa cible est ignorée).
     * @return Vrai si la cible X/Z, l'azimut, l'inclinaison et la hauteur de projection sont
     *         finis et la hauteur de projection strictement positive.
     */
    [[nodiscard]] static bool isValidPose(const CameraPose &pose) noexcept {
        return std::isfinite(pose.target.x) && std::isfinite(pose.target.z) &&
               std::isfinite(pose.yaw) && std::isfinite(pose.pitch) && std::isfinite(pose.size) &&
               pose.size > 0.0;
    }

    /**
     * @brief Calcule la direction de visée unitaire, de l'observateur vers la cible affichée.
     * @param none Aucun paramètre.
     * @return Vecteur unitaire descendant (composante y = -sin(pitch_)).
     */
    [[nodiscard]] core::Vec3 viewDirection() const noexcept {
        const double horizontal = std::cos(pitch_);
        return {-horizontal * std::sin(yaw_), -std::sin(pitch_), -horizontal * std::cos(yaw_)};
    }

    /** @brief Vitesse de convergence du déplacement, en s^-1. */
    static constexpr double kPanRate{22.0};
    /** @brief Vitesse de convergence de l'orbite, en s^-1. */
    static constexpr double kOrbitRate{16.0};
    /** @brief Vitesse de convergence du zoom, en s^-1. */
    static constexpr double kZoomRate{12.0};

    /**
     * @brief Ramène la cible souhaitée dans les limites configurées.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clampTarget() noexcept {
        if (targetHalfExtent_) {
            desiredTarget_.x =
                std::clamp(desiredTarget_.x, -*targetHalfExtent_, *targetHalfExtent_);
            desiredTarget_.z =
                std::clamp(desiredTarget_.z, -*targetHalfExtent_, *targetHalfExtent_);
        }
    }

    /** @brief Point du sol à garder sous le pointeur pendant le lissage d'un zoom (N8.6). */
    struct ZoomAnchor {
        /** @brief Point du sol visé, en unités du monde. */
        core::Vec3 ground{};
        /** @brief Position du pointeur au moment du zoom, en pixels logiques. */
        core::Vec2 pixel{};
        /** @brief Dimensions du viewport au moment du zoom, en pixels logiques. */
        core::Viewport viewport{};
    };

    /**
     * @brief Calcule le décalage au sol, depuis la cible, du point vu sous un pixel.
     * @param pixel Position dans le viewport, en pixels logiques.
     * @param viewport Dimensions du viewport, strictement positives.
     * @param size Hauteur visible de la projection, en unités du monde.
     * @param yaw Azimut de la caméra, en radians.
     * @param pitch Inclinaison de la caméra, en radians, strictement positive.
     * @return Décalage en X (champ x) et en Z (champ y), en unités du monde.
     */
    [[nodiscard]] static core::Vec2 groundOffset(core::Vec2 pixel, core::Viewport viewport,
                                                 double size, double yaw, double pitch) noexcept {
        const double scale = size / viewport.height;
        const double horizontal = (pixel.x - viewport.width * 0.5) * scale;
        const double vertical = (pixel.y - viewport.height * 0.5) * scale / std::sin(pitch);
        return {std::cos(yaw) * horizontal + std::sin(yaw) * vertical,
                -std::sin(yaw) * horizontal + std::cos(yaw) * vertical};
    }

    /** @brief Cible actuellement affichée. */
    core::Vec3 target_{};
    /** @brief Cible souhaitée. */
    core::Vec3 desiredTarget_{};
    /** @brief Azimut affiché, en radians. */
    double yaw_{std::numbers::pi / 4.0};
    /** @brief Azimut souhaité, en radians. */
    double desiredYaw_{std::numbers::pi / 4.0};
    /** @brief Inclinaison affichée, en radians. */
    double pitch_{0.96};
    /** @brief Inclinaison souhaitée, en radians. */
    double desiredPitch_{0.96};
    /** @brief Hauteur de projection affichée. */
    double size_{12.0};
    /** @brief Hauteur de projection souhaitée. */
    double desiredSize_{12.0};
    /** @brief Ancre du zoom en cours de lissage, absente hors zoom vers le pointeur. */
    std::optional<ZoomAnchor> zoomAnchor_;
    /** @brief Demi-côté optionnel des limites de la cible, en unités du monde. */
    std::optional<double> targetHalfExtent_;
};

} // namespace tinytracks::rendering
