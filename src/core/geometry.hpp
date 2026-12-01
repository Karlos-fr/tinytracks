/**
 * @file geometry.hpp
 * @brief Types géométriques simples partagés entre les modules.
 */
#pragma once

/**
 * @brief Types de données indépendants du moteur graphique.
 */
namespace tinytracks::core {

/** @brief Position ou déplacement à deux composantes. */
struct Vec2 {
    /** @brief Composante horizontale. */
    double x{};
    /** @brief Composante verticale. */
    double y{};
};

/** @brief Position ou déplacement dans le repère du monde, Y vertical. */
struct Vec3 {
    /** @brief Abscisse au sol. */
    double x{};
    /** @brief Hauteur. */
    double y{};
    /** @brief Ordonnée au sol. */
    double z{};
};

/** @brief Dimensions du viewport en pixels logiques. */
struct Viewport {
    /** @brief Largeur positive du viewport. */
    double width{};
    /** @brief Hauteur positive du viewport. */
    double height{};
};

} // namespace tinytracks::core
