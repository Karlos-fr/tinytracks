/**
 * @file weather_look.cpp
 * @brief Implémente le voile de la météo et le placement des gouttes et des flocons.
 */
#include "rendering/weather_look.hpp"

#include "core/math_utils.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace {

using tinytracks::rendering::ColorRgb;

/**
 * @brief Assombrit ou éclaircit une couleur d'un même facteur sur ses trois composantes.
 * @param c Couleur à moduler.
 * @param k Facteur sans unité (moins de 1 assombrit, plus de 1 éclaircit).
 * @return Couleur modulée.
 */
ColorRgb scale(ColorRgb c, double k) noexcept {
    const auto f = static_cast<float>(k);
    return {c.r * f, c.g * f, c.b * f};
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

/** @brief Tirages stables d'une particule. */
struct Draws {
    /** @brief Abscisse de base sur la grille du monde (période 64 unités). */
    double baseX{};
    /** @brief Ordonnée de base sur la grille du monde (période 64 unités). */
    double baseZ{};
    /** @brief Phase de chute, de 0 à 1. */
    double phase{};
    /** @brief Phase du balancement, en radians. */
    double sway{};
    /** @brief Tirage de l'allure (vitesse de chute), de 0 à 1. */
    double pace{};
    /** @brief Tirage de la taille et de l'opacité, de 0 à 1. */
    double tone{};
};

/**
 * @brief Donne les tirages stables d'une particule.
 * @param index Rang de la particule.
 * @param snow Vrai pour un flocon (tirages distincts de ceux des gouttes).
 * @return Tirages de la particule.
 */
Draws draws(std::size_t index, bool snow) noexcept {
    using tinytracks::core::hash01;
    const auto key = static_cast<std::uint64_t>(index) * 8U + (snow ? 7919U : 0U);
    return {hash01(key) * 64.0, hash01(key + 1U) * 64.0,
            hash01(key + 2U),   hash01(key + 3U) * 2.0 * std::numbers::pi,
            hash01(key + 4U),   hash01(key + 5U)};
}

/**
 * @brief Donne la vitesse de chute propre d'une particule : les gouttes varient peu, les
 *        flocons beaucoup (les gros tombent plus vite que la poussière de neige).
 * @param draw Tirages de la particule.
 * @param speed Vitesse moyenne, en unités par seconde.
 * @param snow Vrai pour un flocon.
 * @return Vitesse de chute, en unités par seconde.
 */
double fallSpeed(const Draws &draw, double speed, bool snow) noexcept {
    return speed * (snow ? 0.55 + 0.9 * draw.pace : 0.8 + 0.4 * draw.pace);
}

/**
 * @brief Place des particules qui tombent, poussées par le vent.
 * @param count Nombre de particules.
 * @param seconds Temps d'animation.
 * @param area Zone couverte et vent.
 * @param speed Vitesse de chute moyenne, en unités par seconde.
 * @param snow Vrai pour des flocons (flottement, vent amorti), faux pour des gouttes.
 * @param particles Liste remplie des particules, vidée d'abord ; sa capacité est réutilisée
 *        d'une image à l'autre (N1.1).
 * @return Aucun (void).
 */
void fall(std::size_t count, double seconds, const tinytracks::rendering::FallArea &area,
          double speed, bool snow, std::vector<tinytracks::rendering::WeatherParticle> &particles) {
    using tinytracks::rendering::kWeatherCeiling;
    particles.clear();
    if (!tinytracks::rendering::isValidArea(area) || !std::isfinite(seconds)) {
        return;
    }
    particles.reserve(count);
    const double width = 2.0 * area.halfWidth;
    // Les flocons, légers, suivent le vent moins franchement que la pluie ne s'incline.
    const double windShare = snow ? 0.5 : 1.0;
    for (std::size_t index = 0; index < count; ++index) {
        const Draws draw = draws(index, snow);
        const double own = fallSpeed(draw, speed, snow);
        // Grille du monde de période 64 unités : la place d'une particule ne dépend pas de la
        // caméra ; la fenêtre autour du point regardé n'en montre qu'une partie.
        const double drop =
            std::fmod(draw.phase * kWeatherCeiling + own * seconds, kWeatherCeiling);
        const double airborne = drop / own;
        double x = draw.baseX + windShare * area.windX * airborne;
        double z = draw.baseZ + windShare * area.windZ * airborne;
        float size = 0.0F;
        float alpha = 1.0F;
        if (snow) {
            // Flottement : un grand balancement lent et un petit frémissement plus vif, propres à
            // chaque flocon ; peu de gros flocons, beaucoup de petits.
            const double amplitude = 0.15 + 0.35 * draw.tone;
            x += amplitude * std::sin(seconds * (0.6 + 0.7 * draw.pace) + draw.sway) +
                 0.08 * std::sin(seconds * 2.7 + draw.sway * 1.9);
            z += 0.7 * amplitude * std::cos(seconds * (0.5 + 0.6 * draw.tone) + draw.sway * 1.3);
            size = static_cast<float>(0.07 + 0.17 * draw.tone * draw.tone);
            alpha = static_cast<float>(0.6 + 0.4 * draw.pace);
        } else {
            // Traînée de la goutte pendant un vingtième de seconde, comme sur une photo.
            size = static_cast<float>(own * 0.05 * (0.8 + 0.4 * draw.tone));
            alpha = static_cast<float>(0.35 + 0.65 * draw.tone);
        }
        particles.push_back({{wrapInto(x, area.center.x - area.halfWidth, width),
                              area.center.y + kWeatherCeiling - drop,
                              wrapInto(z, area.center.z - area.halfWidth, width)},
                             size,
                             alpha,
                             static_cast<float>(own)});
    }
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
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
    using core::clamp01;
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
    ambience.skyColor = lerp(ambience.skyColor, grey(ambience.skyColor, 0.95, kRainHue),
                             static_cast<float>(0.6 * rain));
    ambience.groundColor = lerp(ambience.groundColor, grey(ambience.groundColor, 0.9, kRainHue),
                                static_cast<float>(0.5 * rain));
    ambience.saturation *= static_cast<float>(1.0 - 0.25 * rain - 0.2 * snow);
    ambience.contrast *= static_cast<float>(1.0 - 0.2 * rain);
    ambience.backgroundTint = scale(ambience.backgroundTint, 1.0 - 0.22 * rain);
    // Neige : lumière blanche venue de partout, le sol enneigé renvoie la lumière vers le haut.
    ambience.skyColor = lerp(ambience.skyColor, grey(ambience.skyColor, 1.25, kSnowHue),
                             static_cast<float>(0.5 * snow));
    ambience.groundColor = lerp(ambience.groundColor, grey(ambience.skyColor, 0.9, kSnowHue),
                                static_cast<float>(0.5 * snow));
    ambience.backgroundTint =
        lerp(ambience.backgroundTint, grey(ambience.backgroundTint, 1.05, kSnowHue),
             static_cast<float>(0.6 * snow));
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
 * @brief Place les gouttes de pluie autour d'un point dans une liste réutilisée.
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent.
 * @param drops Liste remplie des gouttes, vidée d'abord.
 * @return Aucun (void).
 */
void rainDropsInto(double intensity, double seconds, const FallArea &area,
                   std::vector<WeatherParticle> &drops) {
    const double share = core::clamp01(intensity);
    fall(static_cast<std::size_t>(std::lround(share * kMaxRainDrops)), seconds, area, kRainSpeed,
         false, drops);
}

/**
 * @brief Place les gouttes de pluie autour d'un point.
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent.
 * @return Gouttes à dessiner.
 */
std::vector<WeatherParticle> rainDrops(double intensity, double seconds, const FallArea &area) {
    std::vector<WeatherParticle> drops;
    rainDropsInto(intensity, seconds, area, drops);
    return drops;
}

/**
 * @brief Place les flocons autour d'un point dans une liste réutilisée.
 * @param intensity Intensité de la neige, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent.
 * @param flakes Liste remplie des flocons, vidée d'abord.
 * @return Aucun (void).
 */
void snowFlakesInto(double intensity, double seconds, const FallArea &area,
                    std::vector<WeatherParticle> &flakes) {
    const double share = core::clamp01(intensity);
    fall(static_cast<std::size_t>(std::lround(share * kMaxSnowFlakes)), seconds, area, kSnowSpeed,
         true, flakes);
}

/**
 * @brief Place les flocons autour d'un point.
 * @param intensity Intensité de la neige, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent.
 * @return Flocons à dessiner.
 */
std::vector<WeatherParticle> snowFlakes(double intensity, double seconds, const FallArea &area) {
    std::vector<WeatherParticle> flakes;
    snowFlakesInto(intensity, seconds, area, flakes);
    return flakes;
}

/**
 * @brief Place les clapotis des gouttes arrivées au sol dans une liste réutilisée.
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; le sol est à la hauteur du centre.
 * @param splashes Liste remplie des clapotis en cours, vidée d'abord.
 * @return Aucun (void).
 */
void rainSplashesInto(double intensity, double seconds, const FallArea &area,
                      std::vector<RainSplash> &splashes) {
    splashes.clear();
    const double share = core::clamp01(intensity);
    if (!isValidArea(area) || !std::isfinite(seconds)) {
        return;
    }
    const auto count = static_cast<std::size_t>(std::lround(share * kMaxRainDrops));
    const double width = 2.0 * area.halfWidth;
    for (std::size_t index = 0; index < count; ++index) {
        const Draws draw = draws(index, false);
        const double own = fallSpeed(draw, kRainSpeed, false);
        const double flight = kWeatherCeiling / own;
        // Même chute que rainDrops : la goutte touche le sol quand sa course repart du haut ;
        // le clapotis naît là où le vent l'a portée.
        const double drop =
            std::fmod(draw.phase * kWeatherCeiling + own * seconds, kWeatherCeiling);
        const double since = drop / own;
        if (since >= kSplashSeconds) {
            continue;
        }
        splashes.push_back(
            {{wrapInto(draw.baseX + area.windX * flight, area.center.x - area.halfWidth, width),
              area.center.y,
              wrapInto(draw.baseZ + area.windZ * flight, area.center.z - area.halfWidth, width)},
             static_cast<float>(since / kSplashSeconds),
             static_cast<float>(draw.tone)});
    }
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
    rainSplashesInto(intensity, seconds, area, splashes);
    return splashes;
}

} // namespace tinytracks::rendering
