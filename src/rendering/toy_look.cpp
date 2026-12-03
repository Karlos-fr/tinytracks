/**
 * @file toy_look.cpp
 * @brief Définit les ambiances validées du rendu « jouet » et les coûts des niveaux de qualité.
 */
#include "rendering/toy_look.hpp"

#include "rendering/day_cycle.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

/**
 * @brief Construit l'ambiance de référence « après-midi doré » (captures 03 et 05).
 * @param none Aucun paramètre.
 * @return Paramètres de l'après-midi doré.
 */
tinytracks::rendering::Ambience goldenAfternoon() noexcept {
    tinytracks::rendering::Ambience ambience;
    ambience.sunAzimuthDegrees = -40.0F;
    ambience.sunElevationDegrees = 42.0F;
    ambience.sunColor = {0.70F, 0.64F, 0.54F};
    ambience.skyColor = {0.57F, 0.56F, 0.55F};
    ambience.groundColor = {0.34F, 0.35F, 0.40F};
    ambience.wrap = 0.55F;
    ambience.rimColor = {0.16F, 0.13F, 0.09F};
    ambience.specularStrength = 0.75F;
    ambience.shadowFill = {0.10F, 0.06F, 0.03F};
    ambience.shadowRadiusTexels = 3.4F;
    ambience.contactStrength = 0.45F;
    ambience.emissiveBoost = 0.55F;
    ambience.focusCenter = 0.5F;
    ambience.focusHalfHeight = 0.18F;
    ambience.focusFalloff = 0.34F;
    ambience.tiltRadiusPixels = 6.0F;
    ambience.tint = {1.015F, 1.0F, 0.965F};
    ambience.lift = {0.035F, 0.022F, 0.012F};
    ambience.contrast = 0.22F;
    ambience.saturation = 1.06F;
    ambience.vignette = 0.35F;
    ambience.vignetteColor = {0.84F, 0.77F, 0.71F};
    return ambience;
}

/**
 * @brief Construit la variante « matin doux » (capture 04) à partir de l'après-midi.
 * @param none Aucun paramètre.
 * @return Paramètres du matin doux.
 */
tinytracks::rendering::Ambience softMorning() noexcept {
    auto ambience = goldenAfternoon();
    ambience.sunAzimuthDegrees = 95.0F;
    ambience.sunElevationDegrees = 34.0F;
    ambience.sunColor = {0.70F, 0.66F, 0.58F};
    ambience.skyColor = {0.62F, 0.64F, 0.68F};
    ambience.groundColor = {0.42F, 0.42F, 0.46F};
    ambience.rimColor = {0.12F, 0.12F, 0.13F};
    ambience.shadowFill = {0.09F, 0.07F, 0.05F};
    ambience.shadowRadiusTexels = 3.8F;
    ambience.tint = {1.01F, 1.0F, 0.975F};
    ambience.lift = {0.04F, 0.035F, 0.03F};
    ambience.contrast = 0.12F;
    ambience.saturation = 0.98F;
    ambience.vignette = 0.35F;
    ambience.vignetteColor = {0.84F, 0.80F, 0.76F};
    return ambience;
}

/**
 * @brief Construit la variante « fin de journée » (capture 06) à partir de l'après-midi.
 * @param none Aucun paramètre.
 * @return Paramètres de la fin de journée.
 */
tinytracks::rendering::Ambience lateDay() noexcept {
    auto ambience = goldenAfternoon();
    ambience.sunAzimuthDegrees = -78.0F;
    ambience.sunElevationDegrees = 21.0F;
    ambience.sunColor = {0.86F, 0.62F, 0.42F};
    ambience.skyColor = {0.56F, 0.54F, 0.56F};
    ambience.groundColor = {0.34F, 0.32F, 0.40F};
    ambience.rimColor = {0.24F, 0.15F, 0.08F};
    ambience.shadowFill = {0.12F, 0.07F, 0.05F};
    ambience.shadowRadiusTexels = 3.0F;
    ambience.tint = {1.02F, 0.99F, 0.95F};
    ambience.lift = {0.04F, 0.025F, 0.03F};
    ambience.contrast = 0.22F;
    ambience.saturation = 1.02F;
    ambience.vignette = 0.45F;
    ambience.vignetteColor = {0.80F, 0.68F, 0.63F};
    return ambience;
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Retourne les paramètres d'une ambiance prédéfinie.
 * @param preset Ambiance demandée.
 * @return Paramètres validés lors de la recherche d'ambiance.
 */
Ambience ambienceFor(AmbiencePreset preset) noexcept {
    switch (preset) {
    case AmbiencePreset::SoftMorning:
        return softMorning();
    case AmbiencePreset::LateDay:
        return lateDay();
    case AmbiencePreset::Night:
        return nightAmbience();
    case AmbiencePreset::DayCycle:
        return dayCycleAmbience(kDayStartHours);
    case AmbiencePreset::GoldenAfternoon:
        break;
    }
    return goldenAfternoon();
}

/**
 * @brief Calcule la direction normalisée vers le soleil d'une ambiance.
 * @param ambience Ambiance dont on lit l'azimut et la hauteur en degrés.
 * @return Vecteur unitaire du monde (Y vers le haut) pointant vers le soleil.
 */
core::Vec3 sunDirection(const Ambience &ambience) noexcept {
    constexpr double kDegrees = std::numbers::pi / 180.0;
    const double azimuth = static_cast<double>(ambience.sunAzimuthDegrees) * kDegrees;
    // Hauteur bornée : un soleil rasant ou sous l'horizon n'a pas de sens pour un plateau.
    const double elevation =
        std::clamp(static_cast<double>(ambience.sunElevationDegrees), 5.0, 90.0) * kDegrees;
    return {std::cos(elevation) * std::sin(azimuth), std::sin(elevation),
            std::cos(elevation) * std::cos(azimuth)};
}

/**
 * @brief Retourne le coût GPU d'un niveau de qualité.
 * @param quality Niveau demandé.
 * @return Taille de carte d'ombre, échantillons PCF, diviseur du flou et MSAA.
 */
QualitySettings qualitySettingsFor(RenderQuality quality) noexcept {
    switch (quality) {
    case RenderQuality::Medium:
        return {1024, 8, 2, 4};
    case RenderQuality::Low:
        return {1024, 4, 4, 0};
    case RenderQuality::High:
        break;
    }
    return {2048, kMaxPcfSamples, 2, 4};
}

/**
 * @brief Choisit les réglages par défaut d'une plateforme.
 * @param constrainedDevice Vrai pour Android et le Web (GPU mobiles ou navigateur).
 * @return Cycle jour/nuit, qualité Haute sur bureau et Moyenne sinon.
 */
RenderSettings defaultRenderSettings(bool constrainedDevice) noexcept {
    return {AmbiencePreset::DayCycle,
            constrainedDevice ? RenderQuality::Medium : RenderQuality::High};
}

/**
 * @brief Lit un nom d'ambiance stable (afternoon, morning, evening, night, cycle), sensible à
 *        la casse.
 * @param name Nom ASCII à reconnaître.
 * @return Ambiance correspondante, ou absence si le nom est inconnu.
 */
std::optional<AmbiencePreset> parseAmbiencePreset(std::string_view name) noexcept {
    if (name == "afternoon") {
        return AmbiencePreset::GoldenAfternoon;
    }
    if (name == "morning") {
        return AmbiencePreset::SoftMorning;
    }
    if (name == "evening") {
        return AmbiencePreset::LateDay;
    }
    if (name == "night") {
        return AmbiencePreset::Night;
    }
    if (name == "cycle") {
        return AmbiencePreset::DayCycle;
    }
    return std::nullopt;
}

/**
 * @brief Lit un nom de niveau de qualité stable (high, medium, low), sensible à la casse.
 * @param name Nom ASCII à reconnaître.
 * @return Niveau correspondant, ou absence si le nom est inconnu.
 */
std::optional<RenderQuality> parseRenderQuality(std::string_view name) noexcept {
    if (name == "high") {
        return RenderQuality::High;
    }
    if (name == "medium") {
        return RenderQuality::Medium;
    }
    if (name == "low") {
        return RenderQuality::Low;
    }
    return std::nullopt;
}

/**
 * @brief Met à l'échelle un rayon de flou défini pour 900 pixels de haut.
 * @param referenceRadius Rayon en pixels pour une image de kReferenceImageHeight pixels.
 * @param imageHeight Hauteur réelle de l'image en pixels ; une valeur non positive donne 0.
 * @return Rayon en pixels de l'image réelle, borné à [0, 4 × referenceRadius].
 */
float tiltRadiusForHeight(float referenceRadius, int imageHeight) noexcept {
    if (imageHeight <= 0 || !std::isfinite(referenceRadius) || referenceRadius <= 0.0F) {
        return 0.0F;
    }
    const float scaled = referenceRadius * static_cast<float>(imageHeight) / kReferenceImageHeight;
    return std::min(scaled, 4.0F * referenceRadius);
}

/**
 * @brief Applique la règle du flou de profondeur à une force demandée par la scène.
 * @param settings Réglages de rendu actifs.
 * @param requested Force demandée ; une valeur non finie est traitée comme 0.
 * @return Force effective dans [0, 1], nulle si le flou est désactivé.
 */
float effectiveTiltStrength(const RenderSettings &settings, float requested) noexcept {
    if (!settings.depthBlur || !std::isfinite(requested)) {
        return 0.0F;
    }
    return std::clamp(requested, 0.0F, 1.0F);
}

} // namespace tinytracks::rendering
