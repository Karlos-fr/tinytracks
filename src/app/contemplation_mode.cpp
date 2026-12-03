/**
 * @file contemplation_mode.cpp
 * @brief Implémente l'entrée, la sortie et la scène du mode contemplation.
 */
#include "app/contemplation_mode.hpp"

#include "railway/rail_pose.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Décrit la scène au réalisateur du mode contemplation.
 * @param editor Circuit courant.
 * @param vehicles Éléments du train de la dernière image.
 * @return Scène de l'image.
 */
rendering::ContemplationScene
makeContemplationScene(const editor::EditorController &editor,
                       std::span<const core::VehicleInstance> vehicles) {
    /** @brief Pièces qui attirent les plans : carrefours, ronds-points et passages à niveau. */
    constexpr std::array<std::string_view, 4> kLandmarks{"road.cross_lights", "road.roundabout",
                                                         "rail.level_crossing", "rail.crossing_90"};
    rendering::ContemplationScene scene;
    double minX = 0.0;
    double maxX = 0.0;
    double minZ = 0.0;
    double maxZ = 0.0;
    bool first = true;
    for (const auto &rail : editor.rails()) {
        const double x = static_cast<double>(rail.pose.x) / railway::kPoseScale;
        const double z = static_cast<double>(rail.pose.z) / railway::kPoseScale;
        minX = first ? x : std::min(minX, x);
        maxX = first ? x : std::max(maxX, x);
        minZ = first ? z : std::min(minZ, z);
        maxZ = first ? z : std::max(maxZ, z);
        first = false;
        const auto *piece = railway::findCatalogPiece(editor.catalog(), rail.type.value);
        if (piece == nullptr ||
            std::ranges::find(kLandmarks, rail.type.value) == kLandmarks.end() ||
            piece->footprint.empty()) {
            continue;
        }
        // Centre de l'empreinte, dans le monde.
        railway::RailPoint middle{};
        for (const auto &point : piece->footprint) {
            middle.x += point.x / static_cast<double>(piece->footprint.size());
            middle.z += point.z / static_cast<double>(piece->footprint.size());
        }
        const auto turned = railway::rotateRailPoint(middle, rail.pose.heading);
        scene.landmarks.push_back({x + turned.x, 0.0, z + turned.z});
    }
    if (!first) {
        scene.center = {(minX + maxX) / 2.0, 0.0, (minZ + maxZ) / 2.0};
        scene.extent = std::max(maxX - minX, maxZ - minZ) / 2.0 + 3.0;
    }
    const auto locomotive = std::ranges::find_if(vehicles, [](const core::VehicleInstance &part) {
        return simulation::isLocomotiveModel(part.model);
    });
    if (locomotive != vehicles.end()) {
        scene.train = core::Vec3{locomotive->x, 0.0, locomotive->z};
        scene.trainYaw = locomotive->yaw;
    }
    return scene;
}

/**
 * @brief Observe les entrées de l'image.
 * @param raw Entrées brutes de l'image.
 * @param actions Actions de l'image.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param menuVisible Vrai si le menu Options est visible.
 * @return Changement demandé.
 */
ContemplationChange ContemplationMode::watch(const platform::RawInput &raw,
                                             const platform::InputActions &actions, double seconds,
                                             bool menuVisible) {
    const double moved = std::hypot(raw.pointer.x - lastPointer_.x, raw.pointer.y - lastPointer_.y);
    lastPointer_ = raw.pointer;
    const bool gesture = raw.primaryDown || raw.panDown || raw.orbitDown || raw.touchCount > 0 ||
                         raw.wheel != 0.0 || raw.pressedKey.has_value() || moved > 2.0;
    const double elapsed = std::isfinite(seconds) && seconds > 0.0 ? seconds : 0.0;
    if (active_) {
        grace_ = std::max(0.0, grace_ - elapsed);
        return gesture && grace_ <= 0.0 ? ContemplationChange::Leave : ContemplationChange::None;
    }
    idleSeconds_ = gesture && !actions.contemplate ? 0.0 : idleSeconds_ + elapsed;
    if ((actions.contemplate || idleSeconds_ >= rendering::kContemplationIdleSeconds) &&
        !menuVisible) {
        return ContemplationChange::Enter;
    }
    return ContemplationChange::None;
}

/**
 * @brief Entre dans le mode.
 * @param playerPose Pose de la caméra du joueur.
 * @param scene Scène de l'image.
 * @return Aucun (void).
 */
void ContemplationMode::enter(const rendering::CameraPose &playerPose,
                              const rendering::ContemplationScene &scene) {
    active_ = true;
    // La touche qui fait entrer ne doit pas faire sortir aussitôt.
    grace_ = kEnterGraceSeconds;
    savedPose_ = playerPose;
    director_.start(scene, savedPose_.yaw);
}

/**
 * @brief Sort du mode.
 * @param none Aucun paramètre.
 * @return Pose de la caméra du joueur.
 */
rendering::CameraPose ContemplationMode::leave() noexcept {
    active_ = false;
    idleSeconds_ = 0.0;
    return savedPose_;
}

/**
 * @brief Indique si le mode est actif.
 * @param none Aucun paramètre.
 * @return Vrai entre enter et leave.
 */
bool ContemplationMode::active() const noexcept {
    return active_;
}

/**
 * @brief Fait avancer le réalisateur et donne la pose du plan en cours.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param scene Scène de l'image.
 * @return Pose de la caméra pour l'image.
 */
rendering::CameraPose ContemplationMode::shot(double seconds,
                                              const rendering::ContemplationScene &scene) {
    return director_.update(seconds, scene);
}

/**
 * @brief Donne l'opacité du voile du fondu entre deux plans.
 * @param none Aucun paramètre.
 * @return Opacité de 0 à 1, nulle hors du mode.
 */
float ContemplationMode::veil() const noexcept {
    return active_ ? static_cast<float>(director_.veil()) : 0.0F;
}

} // namespace tinytracks::app
