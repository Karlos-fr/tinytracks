/**
 * @file rect.hpp
 * @brief Déclare le rectangle écran en pixels logiques partagé par les composants d'interface.
 */
#pragma once

#include "core/geometry.hpp"

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Rectangle en pixels logiques, origine en haut à gauche. */
struct Rect {
    /** @brief Abscisse du bord gauche. */
    double x{};
    /** @brief Ordonnée du bord supérieur. */
    double y{};
    /** @brief Largeur du rectangle. */
    double width{};
    /** @brief Hauteur du rectangle. */
    double height{};

    /**
     * @brief Teste si un point est dans le rectangle semi-ouvert.
     * @param point Position écran en pixels logiques.
     * @return Vrai si le point est à l'intérieur.
     */
    [[nodiscard]] bool contains(core::Vec2 point) const noexcept {
        return point.x >= x && point.y >= y && point.x < x + width && point.y < y + height;
    }

    /**
     * @brief Donne le point milieu du rectangle, utile pour viser une tuile ou y centrer un texte.
     * @param none Aucun paramètre.
     * @return Centre en pixels logiques.
     */
    [[nodiscard]] core::Vec2 center() const noexcept {
        return {x + width * 0.5, y + height * 0.5};
    }
};

} // namespace tinytracks::ui
