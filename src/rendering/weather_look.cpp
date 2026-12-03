/**
 * @file weather_look.cpp
 * @brief Implémente le voile de la météo et le placement des gouttes et des flocons.
 */
#include "rendering/weather_look.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace {

using tinytracks::rendering::ColorRgb;

/**
 * @brief Mélange deux couleurs.
 * @param a Couleur de départ.
 * @param b Couleur d'arrivée.
 * @param t Avancement dans [0, 1].
 * @return Couleur intermédiaire.
 */
ColorRgb mix(ColorRgb a, ColorRgb b, double t) noexcept {
    const auto f = static_cast<float>(t);
    return {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f};
}

/**
 * @brief Multiplie une couleur.
 * @param c Couleur.
 * @param k Facteur.
 * @return Couleur multipliée.
 */
ColorRgb scale(ColorRgb c, double k) noexcept {
    const auto f = static_cast<float>(k);
    return {c.r * f, c.g * f, c.b * f};
}

/**
 * @brief Hache un entier en un réel de [0, 1) (mélangeur splitmix64).
 * @param value Entier à hacher.
 * @return Réel pseudo-aléatoire stable.
 */
double hash01(std::uint64_t value) noexcept {
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    value ^= value >> 31U;
    return static_cast<double>(value >> 11U) / 9007199254740992.0;
}

/**
 * @brief Ramène une coordonnée du monde dans une fenêtre de largeur width commençant à start,
 *        de façon périodique : une particule garde sa place quand la fenêtre se déplace.
 * @param value Coordonnée du monde.
 * @param start Début de la fenêtre.
 * @param width Largeur de la fenêtre (période).
 * @return Coordonnée dans [start, start + width).
 */
double wrapInto(double value, double start, double width) noexcept {
    double offset = std::fmod(value - start, width);
    if (offset < 0.0) {
        offset += width;
    }
    return start + offset;
}

/**
 * @brief Donne les tirages stables d'une particule : place sur la grille du monde, phase de
 *        chute et phase du balancement.
 * @param index Rang de la particule.
 * @param snow Vrai pour un flocon (tirages distincts de ceux des gouttes).
 * @return Abscisse et ordonnée de base (période 64 unités), phase dans [0, 1), balancement.
 */
std::array<double, 4> draws(std::size_t index, bool snow) noexcept {
    const auto key = static_cast<std::uint64_t>(index) * 4U + (snow ? 7919U : 0U);
    return {hash01(key) * 64.0, hash01(key + 1U) * 64.0, hash01(key + 2U),
            hash01(key + 3U) * 2.0 * std::numbers::pi};
}

/**
 * @brief Place des particules qui tombent, poussées par le vent.
 * @param count Nombre de particules.
 * @param seconds Temps d'animation.
 * @param area Zone couverte et vent.
 * @param speed Vitesse de chute, en unités par seconde.
 * @param snow Vrai pour des flocons (balancement, vent amorti), faux pour des gouttes.
 * @return Particules.
 */
std::vector<tinytracks::rendering::WeatherParticle>
fall(std::size_t count, double seconds, const tinytracks::rendering::FallArea &area, double speed,
     bool snow) {
    using tinytracks::rendering::kWeatherCeiling;
    std::vector<tinytracks::rendering::WeatherParticle> particles;
    if (!tinytracks::rendering::isValidArea(area) || !std::isfinite(seconds)) {
        return particles;
    }
    particles.reserve(count);
    const double width = 2.0 * area.halfWidth;
    // Les flocons, légers, suivent le vent moins franchement que la pluie ne s'incline.
    const double windShare = snow ? 0.5 : 1.0;
    for (std::size_t index = 0; index < count; ++index) {
        const auto [baseX, baseZ, phase, sway] = draws(index, snow);
        // Grille du monde de période 64 unités : la place d'une particule ne dépend pas de la
        // caméra ; la fenêtre autour du point regardé n'en montre qu'une partie.
        const double drop = std::fmod(phase * kWeatherCeiling + speed * seconds, kWeatherCeiling);
        const double airborne = drop / speed;
        double x = baseX + windShare * area.windX * airborne;
        double z = baseZ + windShare * area.windZ * airborne;
        if (snow) {
            x += 0.35 * std::sin(seconds * 1.1 + sway);
            z += 0.25 * std::cos(seconds * 0.9 + sway);
        }
        particles.push_back({{wrapInto(x, area.center.x - area.halfWidth, width),
                              area.center.y + kWeatherCeiling - drop,
                              wrapInto(z, area.center.z - area.halfWidth, width)},
                             snow ? 0.12F + 0.08F * static_cast<float>(phase) : 0.55F});
    }
    return particles;
}

} // namespace

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/**
 * @brief Applique le voile de la météo à une ambiance.
 * @param ambience Ambiance de l'heure.
 * @param rain Intensité de la pluie, de 0 à 1.
 * @param snow Intensité de la neige, de 0 à 1.
 * @param snowCover Neige tenue sur le dessus des objets, de 0 à 1.
 * @param wetness Sol mouillé, de 0 à 1.
 * @return Ambiance voilée.
 */
Ambience applyWeather(Ambience ambience, double rain, double snow, double snowCover,
                      double wetness) noexcept {
    const auto clamp01 = [](double value) {
        return std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0;
    };
    rain = clamp01(rain);
    snow = clamp01(snow);
    // Les teintes visées suivent la luminosité de l'heure : la pluie ne doit pas éclaircir la
    // nuit, ni la neige l'assombrir le jour.
    const auto grey = [](ColorRgb c, double k, ColorRgb hue) {
        const double luminance = 0.3 * c.r + 0.59 * c.g + 0.11 * c.b;
        return ColorRgb{static_cast<float>(luminance * k * hue.r),
                        static_cast<float>(luminance * k * hue.g),
                        static_cast<float>(luminance * k * hue.b)};
    };
    constexpr ColorRgb kRainHue{0.97F, 1.0F, 1.08F};
    constexpr ColorRgb kSnowHue{0.98F, 1.0F, 1.06F};
    // Pluie : soleil voilé, ombres adoucies, ciel gris, couleurs ternies et plus froides.
    ambience.sunColor = scale(ambience.sunColor, 1.0 - 0.5 * rain - 0.3 * snow);
    ambience.shadowStrength *= static_cast<float>((1.0 - 0.75 * rain) * (1.0 - 0.6 * snow));
    ambience.skyColor = mix(ambience.skyColor, grey(ambience.skyColor, 0.95, kRainHue), 0.6 * rain);
    ambience.groundColor =
        mix(ambience.groundColor, grey(ambience.groundColor, 0.9, kRainHue), 0.5 * rain);
    ambience.saturation *= static_cast<float>(1.0 - 0.25 * rain - 0.2 * snow);
    ambience.contrast *= static_cast<float>(1.0 - 0.2 * rain);
    ambience.backgroundTint = scale(ambience.backgroundTint, 1.0 - 0.22 * rain);
    // Neige : lumière blanche venue de partout, le sol enneigé renvoie la lumière vers le haut.
    ambience.skyColor = mix(ambience.skyColor, grey(ambience.skyColor, 1.25, kSnowHue), 0.5 * snow);
    ambience.groundColor =
        mix(ambience.groundColor, grey(ambience.skyColor, 0.9, kSnowHue), 0.5 * snow);
    ambience.backgroundTint =
        mix(ambience.backgroundTint, grey(ambience.backgroundTint, 1.05, kSnowHue), 0.6 * snow);
    ambience.snowCover = static_cast<float>(clamp01(snowCover));
    ambience.wetness = static_cast<float>(clamp01(wetness));
    return ambience;
}

/**
 * @brief Indique si une zone de chute est utilisable.
 * @param area Zone à vérifier.
 * @return Vrai si le centre, le vent et la demi-largeur sont finis et la demi-largeur positive.
 */
bool isValidArea(const FallArea &area) noexcept {
    return std::isfinite(area.center.x) && std::isfinite(area.center.y) &&
           std::isfinite(area.center.z) && std::isfinite(area.halfWidth) && area.halfWidth > 0.0 &&
           std::isfinite(area.windX) && std::isfinite(area.windZ);
}

/**
 * @brief Place les gouttes de pluie autour d'un point.
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent.
 * @return Gouttes à dessiner.
 */
std::vector<WeatherParticle> rainDrops(double intensity, double seconds, const FallArea &area) {
    const double share = std::isfinite(intensity) ? std::clamp(intensity, 0.0, 1.0) : 0.0;
    return fall(static_cast<std::size_t>(std::lround(share * kMaxRainDrops)), seconds, area,
                kRainSpeed, false);
}

/**
 * @brief Place les flocons autour d'un point.
 * @param intensity Intensité de la neige, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent.
 * @return Flocons à dessiner.
 */
std::vector<WeatherParticle> snowFlakes(double intensity, double seconds, const FallArea &area) {
    const double share = std::isfinite(intensity) ? std::clamp(intensity, 0.0, 1.0) : 0.0;
    return fall(static_cast<std::size_t>(std::lround(share * kMaxSnowFlakes)), seconds, area,
                kSnowSpeed, true);
}

/**
 * @brief Place les clapotis des gouttes arrivées au sol.
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; le sol est à la hauteur du centre.
 * @return Clapotis en cours.
 */
std::vector<RainSplash> rainSplashes(double intensity, double seconds, const FallArea &area) {
    std::vector<RainSplash> splashes;
    const double share = std::isfinite(intensity) ? std::clamp(intensity, 0.0, 1.0) : 0.0;
    if (!isValidArea(area) || !std::isfinite(seconds)) {
        return splashes;
    }
    const auto count = static_cast<std::size_t>(std::lround(share * kMaxRainDrops));
    const double width = 2.0 * area.halfWidth;
    const double flight = kWeatherCeiling / kRainSpeed;
    for (std::size_t index = 0; index < count; ++index) {
        const auto [baseX, baseZ, phase, sway] = draws(index, false);
        static_cast<void>(sway);
        // Même chute que rainDrops : la goutte touche le sol quand sa course repart du haut ;
        // le clapotis naît là où le vent l'a portée.
        const double drop =
            std::fmod(phase * kWeatherCeiling + kRainSpeed * seconds, kWeatherCeiling);
        const double since = drop / kRainSpeed;
        if (since >= kSplashSeconds) {
            continue;
        }
        splashes.push_back(
            {{wrapInto(baseX + area.windX * flight, area.center.x - area.halfWidth, width),
              area.center.y,
              wrapInto(baseZ + area.windZ * flight, area.center.z - area.halfWidth, width)},
             static_cast<float>(since / kSplashSeconds)});
    }
    return splashes;
}

} // namespace tinytracks::rendering
