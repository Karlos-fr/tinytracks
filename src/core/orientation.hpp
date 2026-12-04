/**
 * @file orientation.hpp
 * @brief Oriente un point du repère local d'un modèle par cap, tangage et dévers (N3.6), selon
 *        les conventions du rendu : un véhicule déraillé peut se coucher sur le flanc.
 *
 * Repère local d'un modèle : X à droite, Y en haut, avant vers -Z. Le dévers tourne d'abord le
 * point autour de l'axe avant (Z local), puis le tangage autour de X, enfin le cap autour de Y ;
 * le renderer applique les mêmes rotations dans le même ordre (MatrixRotateZ, MatrixRotateX,
 * puis le cap Raylib -yaw).
 */
#pragma once

#include "core/geometry.hpp"

#include <cmath>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/** @brief Orientation d'un corps rigide : cap, tangage et dévers, en radians. */
struct Orientation {
    /** @brief Cap, horaire vu de dessus depuis -Z : l'avant pointe vers (sin cap, -cos cap). */
    double yaw{};
    /** @brief Tangage, positif quand l'avant monte. */
    double pitch{};
    /**
     * @brief Dévers autour de l'axe avant : positif, le haut de la caisse penche vers sa gauche
     *        (-X local) ; plus ou moins pi / 2, caisse couchée sur un flanc.
     */
    double bank{};
};

/**
 * @brief Tourne un vecteur du repère local d'un modèle vers le repère du monde, sans translation.
 * @param orientation Cap, tangage et dévers du modèle.
 * @param local Vecteur local (X droite, Y haut, avant -Z).
 * @return Vecteur exprimé dans le repère du monde.
 */
[[nodiscard]] inline Vec3 orientLocal(const Orientation &orientation, Vec3 local) noexcept {
    // Dévers autour de Z local.
    const double cb = std::cos(orientation.bank);
    const double sb = std::sin(orientation.bank);
    const Vec3 banked{local.x * cb - local.y * sb, local.x * sb + local.y * cb, local.z};
    // Tangage autour de X : l'avant -Z monte pour un tangage positif.
    const double cp = std::cos(orientation.pitch);
    const double sp = std::sin(orientation.pitch);
    const Vec3 pitched{banked.x, banked.y * cp - banked.z * sp, banked.y * sp + banked.z * cp};
    // Cap autour de Y : la droite locale devient (cos cap, sin cap) au sol.
    const double cy = std::cos(orientation.yaw);
    const double sy = std::sin(orientation.yaw);
    return {pitched.x * cy - pitched.z * sy, pitched.y, pitched.x * sy + pitched.z * cy};
}

/**
 * @brief Ramène un vecteur du monde dans le repère local d'un modèle (rotation inverse).
 * @param orientation Cap, tangage et dévers du modèle.
 * @param world Vecteur exprimé dans le repère du monde.
 * @return Vecteur local (X droite, Y haut, avant -Z).
 */
[[nodiscard]] inline Vec3 localFromWorld(const Orientation &orientation, Vec3 world) noexcept {
    const double cy = std::cos(orientation.yaw);
    const double sy = std::sin(orientation.yaw);
    const Vec3 unyawed{world.x * cy + world.z * sy, world.y, -world.x * sy + world.z * cy};
    const double cp = std::cos(orientation.pitch);
    const double sp = std::sin(orientation.pitch);
    const Vec3 unpitched{unyawed.x, unyawed.y * cp + unyawed.z * sp,
                         -unyawed.y * sp + unyawed.z * cp};
    const double cb = std::cos(orientation.bank);
    const double sb = std::sin(orientation.bank);
    return {unpitched.x * cb + unpitched.y * sb, -unpitched.x * sb + unpitched.y * cb, unpitched.z};
}

} // namespace tinytracks::core
