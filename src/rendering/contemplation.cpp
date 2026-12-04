/**
 * @file contemplation.cpp
 * @brief Implémente le réalisateur du mode contemplation : plans, poses et fondus.
 */
#include "rendering/contemplation.hpp"

#include "core/math_utils.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Commence par une orbite du circuit.
 * @param scene Scène au démarrage.
 * @param yaw Azimut de la caméra au démarrage, en radians.
 * @return Aucun (void).
 */
void ContemplationDirector::start(const ContemplationScene &scene, double yaw) {
    shot_ = ShotKind::Orbit;
    time_ = 0.0;
    yaw_ = std::isfinite(yaw) ? yaw : 0.0;
    landmark_ = 0;
    anchor_ = scene.center;
    followed_ = 0;
    nextTrain(scene);
    const auto *train = focus(scene);
    followYaw_ = train != nullptr ? -train->yaw + 0.6 : yaw_;
}

/**
 * @brief Passe au train suivant de la flotte.
 * @param scene Scène de l'image.
 * @return Aucun (void).
 */
void ContemplationDirector::nextTrain(const ContemplationScene &scene) {
    // Le plus petit identifiant au-delà du train filmé, sinon le plus petit de tous : l'ordre
    // ne dépend pas des attelages qui renumérotent la flotte.
    std::uint64_t smallest = 0;
    std::uint64_t after = 0;
    for (const auto &train : scene.trains) {
        if (smallest == 0 || train.id < smallest) {
            smallest = train.id;
        }
        if (train.id > followed_ && (after == 0 || train.id < after)) {
            after = train.id;
        }
    }
    followed_ = after != 0 ? after : smallest;
}

/**
 * @brief Retrouve le train filmé, ou le premier si sa locomotive a disparu.
 * @param scene Scène de l'image.
 * @return Train filmé, ou nullptr sans train.
 */
const ContemplationTrain *
ContemplationDirector::focus(const ContemplationScene &scene) const noexcept {
    if (scene.trains.empty()) {
        return nullptr;
    }
    for (const auto &train : scene.trains) {
        if (train.id == followed_) {
            return &train;
        }
    }
    return &scene.trains.front();
}

/**
 * @brief Passe au plan disponible suivant.
 * @param scene Scène de l'image.
 * @return Aucun (void).
 */
void ContemplationDirector::next(const ContemplationScene &scene) {
    // Chaque plan part un peu plus loin autour du circuit que le précédent.
    yaw_ += 0.9;
    for (int step = 0; step < 4; ++step) {
        shot_ = static_cast<ShotKind>((static_cast<int>(shot_) + 1) % 4);
        if (shot_ == ShotKind::FollowTrain && scene.trains.empty()) {
            continue;
        }
        if (shot_ == ShotKind::Landmark && scene.landmarks.empty()) {
            continue;
        }
        break;
    }
    if (shot_ == ShotKind::Landmark) {
        anchor_ = scene.landmarks[landmark_ % scene.landmarks.size()];
        ++landmark_;
    } else if (shot_ == ShotKind::RailLevel) {
        // Chaque plan sur un train filme le suivant de la flotte, à tour de rôle.
        nextTrain(scene);
        const auto *train = focus(scene);
        anchor_ = train != nullptr ? train->position : scene.center;
    } else if (shot_ == ShotKind::FollowTrain) {
        nextTrain(scene);
        if (const auto *train = focus(scene)) {
            followYaw_ = -train->yaw + 0.6;
        }
    }
}

/**
 * @brief Fait avancer le plan en cours et donne la pose.
 * @param seconds Durée écoulée, en secondes.
 * @param scene Scène de l'image.
 * @return Pose de la caméra de l'image.
 */
CameraPose ContemplationDirector::update(double seconds, const ContemplationScene &scene) {
    const double step = std::isfinite(seconds) && seconds > 0.0 ? std::min(seconds, 0.25) : 0.0;
    time_ += step;
    if (time_ >= kShotSeconds) {
        time_ -= kShotSeconds;
        next(scene);
    }
    // Un plan de suivi dont le train a disparu devient une orbite.
    if (shot_ == ShotKind::FollowTrain && scene.trains.empty()) {
        shot_ = ShotKind::Orbit;
    }
    return pose(scene, step);
}

/**
 * @brief Calcule la pose du plan en cours.
 * @param scene Scène de l'image.
 * @param seconds Durée écoulée, pour lisser le cap du suivi du train.
 * @return Pose de la caméra.
 */
CameraPose ContemplationDirector::pose(const ContemplationScene &scene, double seconds) {
    const double extent = std::isfinite(scene.extent) ? std::max(scene.extent, 1.0) : 10.0;
    const auto *train = focus(scene);
    switch (shot_) {
    case ShotKind::FollowTrain: {
        // De trois quarts arrière : la caméra se place derrière le train et un peu sur le côté,
        // son cap suit celui du train sans à-coups dans les courbes.
        const double wanted = train != nullptr ? -train->yaw + 0.6 : followYaw_;
        const double turn = std::remainder(wanted - followYaw_, 2.0 * std::numbers::pi);
        followYaw_ += turn * (1.0 - std::exp(-1.5 * seconds));
        return {train != nullptr ? train->position : scene.center, followYaw_, 0.42, 6.5};
    }
    case ShotKind::RailLevel:
        return {train != nullptr ? train->position : anchor_, yaw_ + 0.05 * time_, 0.14, 4.5};
    case ShotKind::Landmark:
        return {anchor_, yaw_ + 0.03 * time_, 0.62, 7.0};
    case ShotKind::Orbit:
        break;
    }
    return {scene.center, yaw_ + 0.035 * time_, 0.72, std::clamp(extent * 1.15, 8.0, 40.0)};
}

/**
 * @brief Donne l'opacité du voile du fondu.
 * @param none Aucun paramètre.
 * @return Opacité de 0 à 1.
 */
double ContemplationDirector::veil() const noexcept {
    const double in = 1.0 - core::smoothstep(time_ / kShotFadeSeconds);
    const double out =
        core::smoothstep((time_ - (kShotSeconds - kShotFadeSeconds)) / kShotFadeSeconds);
    return std::max(in, out);
}

} // namespace tinytracks::rendering
