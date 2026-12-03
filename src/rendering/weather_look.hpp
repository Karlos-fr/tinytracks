/**
 * @file weather_look.hpp
 * @brief Déclare l'aspect de la météo (P8.B4) : voile de pluie ou de neige appliqué à l'ambiance
 *        et particules (gouttes, flocons, clapotis au sol) autour du point regardé, poussées par
 *        le vent. Sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "rendering/toy_look.hpp"

#include <cstddef>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Nombre maximal de gouttes de pluie dessinées. */
inline constexpr std::size_t kMaxRainDrops{1300};
/** @brief Nombre maximal de flocons dessinés. */
inline constexpr std::size_t kMaxSnowFlakes{600};
/** @brief Hauteur de la couche où tombent gouttes et flocons, en unités. */
inline constexpr double kWeatherCeiling{12.0};
/** @brief Vitesse de chute moyenne des gouttes, en unités par seconde (chacune varie autour). */
inline constexpr double kRainSpeed{14.0};
/** @brief Vitesse de chute moyenne des flocons, en unités par seconde (chacun varie autour). */
inline constexpr double kSnowSpeed{1.3};

/** @brief Durée d'un clapotis de goutte au sol, en secondes. */
inline constexpr double kSplashSeconds{0.3};

/** @brief Zone où tombent gouttes et flocons, et vent qui les pousse. */
struct FallArea {
    /** @brief Point regardé, au sol : centre de la zone et hauteur du sol. */
    core::Vec3 center;
    /** @brief Demi-côté de la zone couverte, en unités (positif). */
    double halfWidth{};
    /** @brief Vent selon X, en unités par seconde. */
    double windX{};
    /** @brief Vent selon Z, en unités par seconde. */
    double windZ{};
};

/** @brief Clapotis d'une goutte arrivée au sol. */
struct RainSplash {
    /** @brief Point d'impact au sol. */
    core::Vec3 position;
    /** @brief Avancement du clapotis, de 0 (impact) à 1 (effacé). */
    float age{};
    /** @brief Tirage stable de la goutte, de 0 à 1 : oriente ses gouttelettes rejaillies. */
    float seed{};
};

/** @brief Goutte ou flocon à dessiner. */
struct WeatherParticle {
    /** @brief Position monde. */
    core::Vec3 position;
    /** @brief Taille : longueur de la traînée d'une goutte ou diamètre d'un flocon, en unités. */
    float size{};
    /** @brief Opacité propre de la particule, de 0 à 1 : les plus fines sont plus discrètes. */
    float alpha{1.0F};
    /** @brief Vitesse de chute de la particule, en unités par seconde. */
    float speed{};
};

/**
 * @brief Applique le voile de la météo à une ambiance : soleil voilé et ombres adoucies, ciel
 *        gris et couleurs ternies sous la pluie, lumière blanche et ciel clair sous la neige ;
 *        neige tenue et sol mouillé transmis au shader.
 * @param ambience Ambiance de l'heure.
 * @param rain Intensité de la pluie, de 0 à 1.
 * @param snow Intensité de la neige, de 0 à 1.
 * @param snowCover Neige tenue sur le dessus des objets, de 0 à 1.
 * @param wetness Sol mouillé, de 0 à 1.
 * @return Ambiance voilée.
 */
[[nodiscard]] Ambience applyWeather(Ambience ambience, double rain, double snow, double snowCover,
                                    double wetness) noexcept;

/**
 * @brief Indique si une zone de chute est utilisable.
 * @param area Zone à vérifier.
 * @return Vrai si le centre, le vent et la demi-largeur sont finis et la demi-largeur positive.
 */
[[nodiscard]] bool isValidArea(const FallArea &area) noexcept;

/**
 * @brief Place les gouttes de pluie : réparties sur une grille du monde (elles ne suivent pas
 *        la caméra), tombant vite et inclinées par le vent.
 * @param intensity Intensité de la pluie, de 0 à 1 (part des gouttes dessinées).
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; invalide : aucune goutte.
 * @return Gouttes à dessiner.
 */
[[nodiscard]] std::vector<WeatherParticle> rainDrops(double intensity, double seconds,
                                                     const FallArea &area);

/**
 * @brief Place les flocons : ils tombent lentement en se balançant, emportés par le vent.
 * @param intensity Intensité de la neige, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; invalide : aucun flocon.
 * @return Flocons à dessiner.
 */
[[nodiscard]] std::vector<WeatherParticle> snowFlakes(double intensity, double seconds,
                                                      const FallArea &area);

/**
 * @brief Place les clapotis des gouttes de rainDrops arrivées au sol depuis moins de
 *        kSplashSeconds, là où le vent les a portées.
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; le sol est à la hauteur du centre.
 * @return Clapotis en cours.
 */
[[nodiscard]] std::vector<RainSplash> rainSplashes(double intensity, double seconds,
                                                   const FallArea &area);

/**
 * @brief Comme rainDrops, mais dans une liste réutilisée d'une image à l'autre (N1.1).
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; invalide : aucune goutte.
 * @param drops Liste remplie des gouttes, vidée d'abord ; sa capacité est conservée.
 * @return Aucun (void).
 */
void rainDropsInto(double intensity, double seconds, const FallArea &area,
                   std::vector<WeatherParticle> &drops);

/**
 * @brief Comme snowFlakes, mais dans une liste réutilisée d'une image à l'autre (N1.1).
 * @param intensity Intensité de la neige, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; invalide : aucun flocon.
 * @param flakes Liste remplie des flocons, vidée d'abord ; sa capacité est conservée.
 * @return Aucun (void).
 */
void snowFlakesInto(double intensity, double seconds, const FallArea &area,
                    std::vector<WeatherParticle> &flakes);

/**
 * @brief Comme rainSplashes, mais dans une liste réutilisée d'une image à l'autre (N1.1).
 * @param intensity Intensité de la pluie, de 0 à 1.
 * @param seconds Temps d'animation, en secondes.
 * @param area Zone couverte et vent ; le sol est à la hauteur du centre.
 * @param splashes Liste remplie des clapotis, vidée d'abord ; sa capacité est conservée.
 * @return Aucun (void).
 */
void rainSplashesInto(double intensity, double seconds, const FallArea &area,
                      std::vector<RainSplash> &splashes);

} // namespace tinytracks::rendering
