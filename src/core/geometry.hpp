/**
 * @file geometry.hpp
 * @brief Types géométriques simples partagés entre les modules.
 */
#pragma once

#include <cmath>
#include <optional>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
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

/**
 * @brief Rayon de visée du pointeur dans le repère du monde.
 *
 * L'origine est le point où le rayon traverse le plan du sol (Y = 0) ; la direction s'éloigne de
 * l'observateur et descend (composante y strictement négative). Le long d'un même rayon, un point
 * plus haut est donc plus proche de la caméra.
 */
struct Ray {
    /** @brief Point du rayon au niveau du sol (y = 0), en unités du monde. */
    Vec3 origin{};
    /** @brief Direction de visée, non nécessairement unitaire, de composante y négative. */
    Vec3 direction{0.0, -1.0, 0.0};
};

/**
 * @brief Construit le rayon vertical qui passe par un point du sol : visée « d'en haut ».
 *
 * Avec ce rayon, intersecter un plan horizontal à n'importe quelle hauteur redonne le même point
 * X/Z ; il reproduit le picking au sol d'avant le relief.
 * @param ground Point du sol ; sa hauteur est ignorée.
 * @return Rayon vertical descendant passant par ground.
 */
[[nodiscard]] constexpr Ray verticalRay(Vec3 ground) noexcept {
    return {{ground.x, 0.0, ground.z}, {0.0, -1.0, 0.0}};
}

/**
 * @brief Intersecte un rayon de visée avec le plan horizontal Y = height.
 * @param ray Rayon de visée (origine au sol, direction descendante).
 * @param height Hauteur du plan, en unités du monde.
 * @return Point du plan, ou absence pour un rayon horizontal, montant ou non fini.
 */
[[nodiscard]] inline std::optional<Vec3> pointAtHeight(const Ray &ray, double height) noexcept {
    if (!std::isfinite(height) || !std::isfinite(ray.origin.x) || !std::isfinite(ray.origin.y) ||
        !std::isfinite(ray.origin.z) || !std::isfinite(ray.direction.x) ||
        !std::isfinite(ray.direction.z) || !(ray.direction.y < -1e-9)) {
        return std::nullopt;
    }
    const double t = (height - ray.origin.y) / ray.direction.y;
    return Vec3{ray.origin.x + t * ray.direction.x, height, ray.origin.z + t * ray.direction.z};
}

} // namespace tinytracks::core
