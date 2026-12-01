/**
 * @file flat_board.hpp
 * @brief Définit les limites du plateau plat initial du jeu.
 */
#pragma once

#include "core/geometry.hpp"

#include <cmath>

/** @brief Données logiques du monde jouable. */
namespace tinytracks::world {

/** @brief Plateau carré provisoire centré sur l'origine et exprimé en unités du monde. */
struct FlatBoard {
    /** @brief Longueur d'un côté du plateau en unités du monde. */
    static constexpr double kSize{128.0};
    /** @brief Distance entre le centre et un bord du plateau. */
    static constexpr double kHalfExtent{kSize * 0.5};

    /**
     * @brief Indique si une position finie appartient au plateau, bords inclus.
     * @param position Position exprimée dans le repère X/Z du monde.
     * @return Vrai lorsque la position se trouve sur le plateau.
     */
    [[nodiscard]] static bool contains(core::Vec3 position) noexcept {
        return std::isfinite(position.x) && std::isfinite(position.z) &&
               position.x >= -kHalfExtent && position.x <= kHalfExtent &&
               position.z >= -kHalfExtent && position.z <= kHalfExtent;
    }
};

} // namespace tinytracks::world
