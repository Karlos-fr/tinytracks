/**
 * @file render_preferences.hpp
 * @brief Fait correspondre l'ambiance, la qualité et le flou de profondeur choisis dans les
 *        réglages du joueur aux préréglages du rendu « jouet », sans dépendre de Raylib.
 */
#pragma once

#include "rendering/toy_look.hpp"
#include "settings/settings.hpp"

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Donne le préréglage de rendu d'une ambiance des réglages.
 * @param ambience Ambiance choisie par le joueur.
 * @return Préréglage correspondant ; « fin de journée » devient LateDay, une valeur inconnue
 *         l'après-midi doré par défaut.
 */
[[nodiscard]] constexpr rendering::AmbiencePreset
toAmbiencePreset(settings::Ambience ambience) noexcept {
    switch (ambience) {
    case settings::Ambience::SoftMorning:
        return rendering::AmbiencePreset::SoftMorning;
    case settings::Ambience::Evening:
        return rendering::AmbiencePreset::LateDay;
    case settings::Ambience::Night:
        return rendering::AmbiencePreset::Night;
    case settings::Ambience::DayCycle:
        return rendering::AmbiencePreset::DayCycle;
    case settings::Ambience::GoldenAfternoon:
        break;
    }
    return rendering::AmbiencePreset::GoldenAfternoon;
}

/**
 * @brief Donne l'ambiance des réglages correspondant à un préréglage de rendu.
 * @param preset Préréglage actif du rendu.
 * @return Ambiance correspondante ; LateDay devient « fin de journée ».
 */
[[nodiscard]] constexpr settings::Ambience
toSettingsAmbience(rendering::AmbiencePreset preset) noexcept {
    switch (preset) {
    case rendering::AmbiencePreset::SoftMorning:
        return settings::Ambience::SoftMorning;
    case rendering::AmbiencePreset::LateDay:
        return settings::Ambience::Evening;
    case rendering::AmbiencePreset::Night:
        return settings::Ambience::Night;
    case rendering::AmbiencePreset::DayCycle:
        return settings::Ambience::DayCycle;
    case rendering::AmbiencePreset::GoldenAfternoon:
        break;
    }
    return settings::Ambience::GoldenAfternoon;
}

/**
 * @brief Donne le niveau de qualité du rendu d'un niveau des réglages.
 * @param quality Niveau choisi par le joueur.
 * @return Niveau de rendu de même nom ; une valeur inconnue donne High.
 */
[[nodiscard]] constexpr rendering::RenderQuality
toRenderQuality(settings::GraphicsQuality quality) noexcept {
    switch (quality) {
    case settings::GraphicsQuality::Medium:
        return rendering::RenderQuality::Medium;
    case settings::GraphicsQuality::Low:
        return rendering::RenderQuality::Low;
    case settings::GraphicsQuality::High:
        break;
    }
    return rendering::RenderQuality::High;
}

/**
 * @brief Donne le niveau des réglages correspondant à un niveau de qualité du rendu.
 * @param quality Niveau actif du rendu.
 * @return Niveau des réglages de même nom.
 */
[[nodiscard]] constexpr settings::GraphicsQuality
toGraphicsQuality(rendering::RenderQuality quality) noexcept {
    switch (quality) {
    case rendering::RenderQuality::Medium:
        return settings::GraphicsQuality::Medium;
    case rendering::RenderQuality::Low:
        return settings::GraphicsQuality::Low;
    case rendering::RenderQuality::High:
        break;
    }
    return settings::GraphicsQuality::High;
}

/**
 * @brief Extrait des réglages du joueur ceux qui concernent le rendu.
 * @param settings Réglages complets du joueur.
 * @return Ambiance, qualité et flou de profondeur à transmettre au renderer.
 */
[[nodiscard]] constexpr rendering::RenderSettings
toRenderSettings(const settings::Settings &settings) noexcept {
    return {toAmbiencePreset(settings.ambience), toRenderQuality(settings.quality),
            settings.depthBlur};
}

} // namespace tinytracks::app
