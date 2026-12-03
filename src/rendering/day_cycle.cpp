/**
 * @file day_cycle.cpp
 * @brief Implémente le cycle jour/nuit : moments clés, interpolation et horloge du monde.
 */
#include "rendering/day_cycle.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

using tinytracks::rendering::Ambience;
using tinytracks::rendering::ColorRgb;

/**
 * @brief Mélange deux couleurs.
 * @param a Couleur de départ.
 * @param b Couleur d'arrivée.
 * @param t Avancement dans [0, 1].
 * @return Couleur intermédiaire.
 */
ColorRgb mixColor(ColorRgb a, ColorRgb b, float t) noexcept {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

/**
 * @brief Mélange deux réels.
 * @param a Valeur de départ.
 * @param b Valeur d'arrivée.
 * @param t Avancement dans [0, 1].
 * @return Valeur intermédiaire.
 */
float mixFloat(float a, float b, float t) noexcept {
    return a + (b - a) * t;
}

/**
 * @brief Construit l'aube : soleil rose à l'est, à peine levé, ombres encore estompées.
 * @param none Aucun paramètre.
 * @return Paramètres de l'aube.
 */
Ambience dawn() noexcept {
    auto ambience =
        tinytracks::rendering::ambienceFor(tinytracks::rendering::AmbiencePreset::SoftMorning);
    ambience.sunAzimuthDegrees = 105.0F;
    ambience.sunElevationDegrees = 12.0F;
    ambience.sunColor = {0.72F, 0.52F, 0.48F};
    ambience.skyColor = {0.48F, 0.46F, 0.58F};
    ambience.groundColor = {0.30F, 0.29F, 0.42F};
    ambience.rimColor = {0.20F, 0.12F, 0.14F};
    ambience.shadowFill = {0.08F, 0.06F, 0.09F};
    ambience.shadowStrength = 0.55F;
    ambience.emissiveBoost = 1.0F;
    ambience.nightGlow = 0.35F;
    ambience.tint = {1.03F, 0.97F, 1.0F};
    ambience.lift = {0.04F, 0.03F, 0.05F};
    ambience.saturation = 0.95F;
    ambience.vignetteColor = {0.80F, 0.70F, 0.74F};
    ambience.backgroundTint = {0.86F, 0.80F, 0.88F};
    return ambience;
}

/**
 * @brief Construit midi : soleil haut et clair, ombres courtes.
 * @param none Aucun paramètre.
 * @return Paramètres de midi.
 */
Ambience noon() noexcept {
    auto ambience =
        tinytracks::rendering::ambienceFor(tinytracks::rendering::AmbiencePreset::GoldenAfternoon);
    ambience.sunAzimuthDegrees = 20.0F;
    ambience.sunElevationDegrees = 62.0F;
    ambience.sunColor = {0.72F, 0.69F, 0.62F};
    ambience.skyColor = {0.60F, 0.61F, 0.62F};
    ambience.rimColor = {0.12F, 0.11F, 0.09F};
    ambience.tint = {1.0F, 1.0F, 0.98F};
    return ambience;
}

/**
 * @brief Construit le crépuscule : soleil rasant à l'ouest, ciel mauve, ombres qui s'effacent.
 * @param none Aucun paramètre.
 * @return Paramètres du crépuscule.
 */
Ambience dusk() noexcept {
    auto ambience =
        tinytracks::rendering::ambienceFor(tinytracks::rendering::AmbiencePreset::LateDay);
    ambience.sunAzimuthDegrees = -100.0F;
    ambience.sunElevationDegrees = 12.0F;
    ambience.sunColor = {0.74F, 0.44F, 0.40F};
    ambience.skyColor = {0.42F, 0.38F, 0.52F};
    ambience.groundColor = {0.26F, 0.24F, 0.38F};
    ambience.rimColor = {0.22F, 0.12F, 0.16F};
    ambience.shadowFill = {0.08F, 0.05F, 0.09F};
    ambience.shadowStrength = 0.45F;
    ambience.emissiveBoost = 1.3F;
    ambience.nightGlow = 0.55F;
    ambience.tint = {1.02F, 0.95F, 1.0F};
    ambience.lift = {0.04F, 0.03F, 0.06F};
    ambience.saturation = 0.92F;
    ambience.vignette = 0.5F;
    ambience.vignetteColor = {0.70F, 0.60F, 0.72F};
    ambience.backgroundTint = {0.72F, 0.64F, 0.78F};
    return ambience;
}

/** @brief Moment clé du cycle : heure et ambiance. */
struct KeyMoment {
    /** @brief Heure du moment, en heures. */
    double hours;
    /** @brief Rang de l'ambiance : 0 nuit, 1 aube, 2 matin, 3 midi, 4 après-midi, 5 fin de
     *         journée, 6 crépuscule. */
    int ambience;
};

/** @brief Moments clés du cycle, par heure croissante, nuit aux deux bouts. */
constexpr std::array<KeyMoment, 10> kMoments{{{0.0, 0},
                                              {5.0, 0},
                                              {6.5, 1},
                                              {8.5, 2},
                                              {12.5, 3},
                                              {15.5, 4},
                                              {18.0, 5},
                                              {19.5, 6},
                                              {21.0, 0},
                                              {24.0, 0}}};

/**
 * @brief Donne l'ambiance d'un moment clé.
 * @param index Rang défini par KeyMoment::ambience.
 * @return Ambiance correspondante.
 */
Ambience momentAmbience(int index) noexcept {
    using tinytracks::rendering::ambienceFor;
    using tinytracks::rendering::AmbiencePreset;
    switch (index) {
    case 1:
        return dawn();
    case 2:
        return ambienceFor(AmbiencePreset::SoftMorning);
    case 3:
        return noon();
    case 4:
        return ambienceFor(AmbiencePreset::GoldenAfternoon);
    case 5:
        return ambienceFor(AmbiencePreset::LateDay);
    case 6:
        return dusk();
    default:
        break;
    }
    return tinytracks::rendering::nightAmbience();
}

} // namespace

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/**
 * @brief Construit l'ambiance de nuit.
 * @param none Aucun paramètre.
 * @return Paramètres de la nuit.
 */
Ambience nightAmbience() noexcept {
    auto ambience = ambienceFor(AmbiencePreset::GoldenAfternoon);
    // La « lumière du soleil » de la nuit est celle de la lune, haute et froide.
    ambience.sunAzimuthDegrees = 150.0F;
    ambience.sunElevationDegrees = 50.0F;
    ambience.sunColor = {0.30F, 0.34F, 0.50F};
    ambience.skyColor = {0.27F, 0.31F, 0.47F};
    ambience.groundColor = {0.16F, 0.18F, 0.31F};
    ambience.wrap = 0.6F;
    ambience.rimColor = {0.10F, 0.13F, 0.24F};
    ambience.specularStrength = 0.5F;
    ambience.shadowFill = {0.04F, 0.05F, 0.10F};
    ambience.shadowRadiusTexels = 4.2F;
    ambience.contactStrength = 0.35F;
    ambience.emissiveBoost = 2.2F;
    ambience.shadowStrength = 0.6F;
    ambience.nightGlow = 1.0F;
    ambience.tint = {0.92F, 0.96F, 1.10F};
    ambience.lift = {0.03F, 0.04F, 0.08F};
    ambience.contrast = 0.16F;
    ambience.saturation = 0.82F;
    ambience.vignette = 0.55F;
    ambience.vignetteColor = {0.50F, 0.56F, 0.78F};
    ambience.backgroundTint = {0.36F, 0.41F, 0.60F};
    return ambience;
}

/**
 * @brief Mélange deux ambiances, champ par champ.
 * @param from Ambiance de départ (t = 0).
 * @param to Ambiance d'arrivée (t = 1).
 * @param t Avancement, borné à [0, 1].
 * @return Ambiance intermédiaire.
 */
Ambience blendAmbience(const Ambience &from, const Ambience &to, float t) noexcept {
    if (!std::isfinite(t)) {
        return from;
    }
    t = std::clamp(t, 0.0F, 1.0F);
    Ambience result;
    // Azimut par le plus court chemin : de -100 (ouest) à 150, le soleil passe par -180.
    float delta =
        std::fmod(to.sunAzimuthDegrees - from.sunAzimuthDegrees + 540.0F, 360.0F) - 180.0F;
    result.sunAzimuthDegrees = from.sunAzimuthDegrees + delta * t;
    result.sunElevationDegrees = mixFloat(from.sunElevationDegrees, to.sunElevationDegrees, t);
    result.sunColor = mixColor(from.sunColor, to.sunColor, t);
    result.skyColor = mixColor(from.skyColor, to.skyColor, t);
    result.groundColor = mixColor(from.groundColor, to.groundColor, t);
    result.wrap = mixFloat(from.wrap, to.wrap, t);
    result.rimColor = mixColor(from.rimColor, to.rimColor, t);
    result.specularStrength = mixFloat(from.specularStrength, to.specularStrength, t);
    result.shadowFill = mixColor(from.shadowFill, to.shadowFill, t);
    result.shadowRadiusTexels = mixFloat(from.shadowRadiusTexels, to.shadowRadiusTexels, t);
    result.contactStrength = mixFloat(from.contactStrength, to.contactStrength, t);
    result.emissiveBoost = mixFloat(from.emissiveBoost, to.emissiveBoost, t);
    result.shadowStrength = mixFloat(from.shadowStrength, to.shadowStrength, t);
    result.nightGlow = mixFloat(from.nightGlow, to.nightGlow, t);
    result.focusCenter = mixFloat(from.focusCenter, to.focusCenter, t);
    result.focusHalfHeight = mixFloat(from.focusHalfHeight, to.focusHalfHeight, t);
    result.focusFalloff = mixFloat(from.focusFalloff, to.focusFalloff, t);
    result.tiltRadiusPixels = mixFloat(from.tiltRadiusPixels, to.tiltRadiusPixels, t);
    result.tint = mixColor(from.tint, to.tint, t);
    result.lift = mixColor(from.lift, to.lift, t);
    result.contrast = mixFloat(from.contrast, to.contrast, t);
    result.saturation = mixFloat(from.saturation, to.saturation, t);
    result.vignette = mixFloat(from.vignette, to.vignette, t);
    result.vignetteColor = mixColor(from.vignetteColor, to.vignetteColor, t);
    result.backgroundTint = mixColor(from.backgroundTint, to.backgroundTint, t);
    result.snowCover = mixFloat(from.snowCover, to.snowCover, t);
    result.wetness = mixFloat(from.wetness, to.wetness, t);
    return result;
}

/**
 * @brief Donne l'ambiance d'une heure du monde.
 * @param hours Heure du monde.
 * @return Ambiance de cette heure.
 */
Ambience dayCycleAmbience(double hours) noexcept {
    if (!std::isfinite(hours)) {
        hours = kDayStartHours;
    }
    hours = std::fmod(hours, kHoursPerDay);
    if (hours < 0.0) {
        hours += kHoursPerDay;
    }
    for (std::size_t index = 1; index < kMoments.size(); ++index) {
        const auto &end = kMoments[index];
        if (hours <= end.hours) {
            const auto &start = kMoments[index - 1];
            const double span = end.hours - start.hours;
            const double linear = span > 0.0 ? (hours - start.hours) / span : 1.0;
            // Lissage : chaque moment clé est tenu un instant avant la transition suivante.
            const double eased = linear * linear * (3.0 - 2.0 * linear);
            return blendAmbience(momentAmbience(start.ambience), momentAmbience(end.ambience),
                                 static_cast<float>(eased));
        }
    }
    return nightAmbience();
}

/**
 * @brief Fait avancer l'horloge du monde.
 * @param hours Heure actuelle.
 * @param seconds Durée réelle écoulée, en secondes.
 * @param dayLengthSeconds Durée réelle d'une journée complète, en secondes.
 * @return Nouvelle heure dans [0, 24).
 */
double advanceDayClock(double hours, double seconds, double dayLengthSeconds) noexcept {
    if (!std::isfinite(hours)) {
        hours = kDayStartHours;
    }
    if (std::isfinite(seconds) && seconds > 0.0 && std::isfinite(dayLengthSeconds) &&
        dayLengthSeconds > 0.0) {
        hours += seconds * kHoursPerDay / dayLengthSeconds;
    }
    hours = std::fmod(hours, kHoursPerDay);
    return hours < 0.0 ? hours + kHoursPerDay : hours;
}

} // namespace tinytracks::rendering
