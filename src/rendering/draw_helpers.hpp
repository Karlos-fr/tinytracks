/**
 * @file draw_helpers.hpp
 * @brief Petits outils de dessin Raylib partagés par les unités du backend : conversions de
 *        types, couleurs du thème et recherche d'un modèle dans le cache.
 */
#pragma once

#include "core/geometry.hpp"
#include "rendering/raylib_model.hpp"
#include "rendering/resource_cache.hpp"
#include "ui/rect.hpp"
#include "ui/theme.hpp"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

/**
 * @brief Convertit un vecteur monde vers le type local à Raylib.
 * @param vector Coordonnées dans le repère Y vertical.
 * @return Vecteur Raylib.
 */
[[nodiscard]] inline Vector3 toRaylib(core::Vec3 vector) noexcept {
    return {static_cast<float>(vector.x), static_cast<float>(vector.y),
            static_cast<float>(vector.z)};
}

/**
 * @brief Convertit un rectangle d'interface en rectangle Raylib.
 * @param rect Rectangle en pixels logiques.
 * @return Rectangle Raylib.
 */
[[nodiscard]] inline Rectangle toRaylib(ui::Rect rect) noexcept {
    return {static_cast<float>(rect.x), static_cast<float>(rect.y), static_cast<float>(rect.width),
            static_cast<float>(rect.height)};
}

/**
 * @brief Convertit une couleur du thème en couleur Raylib, en atténuant son opacité.
 * @param color Couleur RGBA 8 bits du thème.
 * @param alpha Facteur d'opacité supplémentaire, borné à [0, 1].
 * @return Couleur Raylib.
 */
[[nodiscard]] inline Color toColor(ui::theme::Rgba color, double alpha = 1.0) noexcept {
    const double factor = std::clamp(alpha, 0.0, 1.0);
    return {color.r, color.g, color.b,
            static_cast<unsigned char>(std::lround(static_cast<double>(color.a) * factor))};
}

/**
 * @brief Mélange linéairement deux couleurs du thème.
 * @param from Couleur de départ.
 * @param to Couleur d'arrivée.
 * @param amount Proportion de la couleur d'arrivée, bornée à [0, 1].
 * @return Couleur Raylib opaque mélangée.
 */
[[nodiscard]] inline Color mixColor(ui::theme::Rgba from, ui::theme::Rgba to,
                                    double amount) noexcept {
    const double t = std::clamp(amount, 0.0, 1.0);
    const auto channel = [t](std::uint8_t a, std::uint8_t b) {
        return static_cast<unsigned char>(std::lround(a + (b - a) * t));
    };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b), 255};
}

/**
 * @brief Cherche un modèle GLB chargé dans le cache.
 * @param models Cache des modèles du backend.
 * @param id Identifiant de cache du modèle.
 * @return Modèle non propriétaire, valable jusqu'à la prochaine mutation du cache, ou nullptr
 *         s'il est absent.
 */
[[nodiscard]] inline const Model *findModel(const ResourceCache &models,
                                            std::string_view id) noexcept {
    const auto *resource = dynamic_cast<const RaylibModel *>(models.get(id));
    return resource == nullptr ? nullptr : &resource->model();
}

} // namespace tinytracks::rendering::drawing
