/**
 * @file view_volume.cpp
 * @brief Implémente le volume vu par une passe et le test des sphères englobantes (N1.5).
 */
#include "rendering/view_volume.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

/** @brief Marge relative ajoutée au rayon : prudence face aux arrondis du GPU. */
constexpr float kRelativeMargin = 1e-3F;

/** @brief Marge absolue ajoutée au rayon, en unités du monde. */
constexpr float kAbsoluteMargin = 1e-3F;

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Construit le volume d'une matrice vue × projection.
 * @param viewProjection Matrice en colonnes qui envoie le monde dans l'espace de découpage.
 * @return Aucun (constructeur).
 */
ViewVolume::ViewVolume(const ColumnMatrix &viewProjection) noexcept : bounded_(true) {
    // Ligne i de la matrice (convention en colonnes : élément colonne c, ligne i en c × 4 + i).
    const auto row = [&viewProjection](std::size_t index) {
        return std::array<float, 4>{viewProjection[index], viewProjection[4 + index],
                                    viewProjection[8 + index], viewProjection[12 + index]};
    };
    const auto w = row(3);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto r = row(axis);
        for (std::size_t side = 0; side < 2; ++side) {
            auto &plane = planes_[axis * 2 + side];
            const float sign = side == 0 ? 1.0F : -1.0F;
            for (std::size_t k = 0; k < 4; ++k) {
                plane[k] = w[k] + sign * r[k];
            }
            const float length =
                std::sqrt(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
            if (!(length > 0.0F) || !std::isfinite(length)) {
                // Plan dégénéré : il n'écarte rien.
                plane = {0.0F, 0.0F, 0.0F, 1.0F};
                continue;
            }
            for (auto &value : plane) {
                value /= length;
            }
        }
    }
}

/**
 * @brief Indique si une sphère du monde peut produire un fragment dans le volume.
 * @param sphere Sphère dans le repère du monde.
 * @return Faux seulement si la sphère est entièrement hors d'un plan.
 */
bool ViewVolume::mayContain(const BoundingSphere &sphere) const noexcept {
    if (!bounded_ || !std::isfinite(sphere.x) || !std::isfinite(sphere.y) ||
        !std::isfinite(sphere.z) || !std::isfinite(sphere.radius)) {
        return true;
    }
    const float reach = sphere.radius * (1.0F + kRelativeMargin) + kAbsoluteMargin;
    return std::ranges::all_of(planes_, [&](const std::array<float, 4> &plane) {
        return plane[0] * sphere.x + plane[1] * sphere.y + plane[2] * sphere.z + plane[3] >= -reach;
    });
}

/**
 * @brief Sphère qui englobe une boîte alignée sur les axes.
 * @param minimum Coin minimal.
 * @param maximum Coin maximal.
 * @return Sphère centrée sur la boîte.
 */
BoundingSphere sphereAroundBox(const std::array<float, 3> &minimum,
                               const std::array<float, 3> &maximum) noexcept {
    const float dx = (maximum[0] - minimum[0]) * 0.5F;
    const float dy = (maximum[1] - minimum[1]) * 0.5F;
    const float dz = (maximum[2] - minimum[2]) * 0.5F;
    return {minimum[0] + dx, minimum[1] + dy, minimum[2] + dz,
            std::sqrt(dx * dx + dy * dy + dz * dz)};
}

/**
 * @brief Place une sphère locale dans le monde par une matrice affine.
 * @param local Sphère dans le repère du modèle.
 * @param model Matrice du modèle, en colonnes.
 * @return Sphère du monde, de rayon majoré par l'allongement maximal de la matrice.
 */
BoundingSphere transformSphere(const BoundingSphere &local, const ColumnMatrix &model) noexcept {
    const auto &m = model;
    BoundingSphere world;
    world.x = m[0] * local.x + m[4] * local.y + m[8] * local.z + m[12];
    world.y = m[1] * local.x + m[5] * local.y + m[9] * local.z + m[13];
    world.z = m[2] * local.x + m[6] * local.y + m[10] * local.z + m[14];
    const auto dot = [&m](std::size_t a, std::size_t b) {
        return m[a * 4] * m[b * 4] + m[a * 4 + 1] * m[b * 4 + 1] + m[a * 4 + 2] * m[b * 4 + 2];
    };
    const std::array<float, 3> lengths{std::sqrt(dot(0, 0)), std::sqrt(dot(1, 1)),
                                       std::sqrt(dot(2, 2))};
    // Axes orthogonaux (rotation et échelles) : le plus grand allongement est la plus longue
    // colonne. Sinon (cisaillement), la norme de Frobenius majore toujours l'allongement.
    const bool orthogonal = std::abs(dot(0, 1)) <= 1e-5F * lengths[0] * lengths[1] &&
                            std::abs(dot(0, 2)) <= 1e-5F * lengths[0] * lengths[2] &&
                            std::abs(dot(1, 2)) <= 1e-5F * lengths[1] * lengths[2];
    const float stretch = orthogonal
                              ? std::max({lengths[0], lengths[1], lengths[2]}) * (1.0F + 1e-5F)
                              : std::sqrt(dot(0, 0) + dot(1, 1) + dot(2, 2));
    world.radius = local.radius * stretch;
    return world;
}

/**
 * @brief Garde en tête de liste, dans leur ordre, les lumières dont la portée atteint le volume.
 * @param lights Lumières de l'image, réordonnées sur place.
 * @param volume Volume vu par la passe de scène.
 * @return Nombre de lumières retenues.
 */
std::size_t keepLightsInView(std::span<LocalLight> lights, const ViewVolume &volume) noexcept {
    std::size_t kept = 0;
    for (std::size_t index = 0; index < lights.size(); ++index) {
        const auto &light = lights[index];
        const BoundingSphere reach{static_cast<float>(light.position.x),
                                   static_cast<float>(light.position.y),
                                   static_cast<float>(light.position.z), light.range};
        if (volume.mayContain(reach)) {
            // Copie stable : l'ordre des lumières retenues, donc celui des sommes du shader, est
            // conservé.
            if (kept != index) {
                lights[kept] = light;
            }
            ++kept;
        }
    }
    return kept;
}

} // namespace tinytracks::rendering
