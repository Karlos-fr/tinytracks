/**
 * @file vehicle_lights.hpp
 * @brief Déclare les lumières de nuit (P8.B2) : phares et feux arrière du train et des voitures,
 *        feux stop au freinage, lanternes des lampadaires, et leurs flaques de lumière au sol,
 *        positionnés dans le monde sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/** @brief Couleur des phares, blanc chaud. */
inline constexpr std::array<std::uint8_t, 3> kHeadlightColor{255, 240, 200};
/** @brief Couleur des feux arrière et des feux stop. */
inline constexpr std::array<std::uint8_t, 3> kTaillightColor{255, 40, 30};
/** @brief Couleur des lanternes des lampadaires, orangé doux. */
inline constexpr std::array<std::uint8_t, 3> kLampColor{255, 206, 130};

/** @brief Lumière ponctuelle à dessiner, avec sa flaque au sol éventuelle. */
struct NightLight {
    /** @brief Centre de l'ampoule, en unités du monde. */
    core::Vec3 position;
    /** @brief Couleur pleine de la lumière. */
    std::array<std::uint8_t, 3> color{};
    /** @brief Rayon de l'ampoule, en unités du monde. */
    float radius{};
    /** @brief Intensité de la lumière allumée, de 0 à 1. */
    float level{1.0F};
    /** @brief Vrai pour une lumière allumée seulement au crépuscule et la nuit. */
    bool nightOnly{true};
    /** @brief Vrai si la lumière pose une flaque au sol. */
    bool pool{};
    /** @brief Centre de la flaque, juste au-dessus du sol éclairé. */
    core::Vec3 poolCenter;
    /** @brief Demi-largeur de la flaque, perpendiculaire à poolYaw. */
    float poolHalfWidth{};
    /** @brief Demi-longueur de la flaque, selon poolYaw. */
    float poolHalfLength{};
    /** @brief Cap de la flaque en radians, horaire vu de dessus depuis -Z. */
    float poolYaw{};
};

/** @brief Boîte englobante locale d'une caisse (avant vers -Z), en unités. */
struct BodyBox {
    /** @brief Abscisse minimale. */
    float minX{};
    /** @brief Abscisse maximale. */
    float maxX{};
    /** @brief Hauteur minimale. */
    float minY{};
    /** @brief Hauteur maximale. */
    float maxY{};
    /** @brief Ordonnée minimale (avant). */
    float minZ{};
    /** @brief Ordonnée maximale (arrière). */
    float maxZ{};
};

/** @brief Caisse du train positionnée, pour placer ses feux. */
struct VehicleBody {
    /** @brief Origine monde du modèle. */
    core::Vec3 position;
    /** @brief Cap en radians, horaire vu de dessus depuis -Z. */
    double yaw{};
    /** @brief Boîte locale de la caisse. */
    BodyBox box;
    /** @brief Vrai pour la locomotive. */
    bool locomotive{};
};

/** @brief Voiture positionnée, pour placer ses feux. */
struct CarLamps {
    /** @brief Centre monde de la voiture, au niveau des roues. */
    core::Vec3 position;
    /** @brief Cap en radians, horaire vu de dessus depuis -Z. */
    double yaw{};
    /** @brief Longueur hors tout, en unités. */
    double length{};
    /** @brief Vrai pour un véhicule haut (bus) : feux plus hauts. */
    bool tall{};
    /** @brief Vrai si la voiture freine ou attend à l'arrêt : feux stop allumés, même de jour. */
    bool braking{};
};

/**
 * @brief Place les feux du train : deux phares blancs à l'avant de chaque locomotive avec leur
 *        flaque sur la voie, deux feux rouges à l'arrière de la dernière caisse.
 * @param bodies Caisses du train, dans l'ordre du convoi (locomotive en tête).
 * @return Lumières du train ; vide sans caisse.
 */
[[nodiscard]] std::vector<NightLight> trainLights(std::span<const VehicleBody> bodies);

/**
 * @brief Place les feux des voitures : deux phares avec leur flaque sur la route, deux feux
 *        arrière, plus vifs et visibles de jour au freinage.
 * @param cars Voitures positionnées.
 * @return Lumières des voitures.
 */
[[nodiscard]] std::vector<NightLight> carLights(std::span<const CarLamps> cars);

/**
 * @brief Construit la lumière d'une lanterne de lampadaire et sa flaque ronde au sol.
 * @param lantern Centre de la lanterne, en unités du monde.
 * @param groundY Hauteur du sol sous le lampadaire.
 * @return Lumière de nuit.
 */
[[nodiscard]] NightLight lampLight(core::Vec3 lantern, double groundY);

/**
 * @brief Donne l'intensité affichée d'une lumière selon l'heure : une lumière de nuit s'allume
 *        progressivement au crépuscule ; un feu stop reste allumé de jour.
 * @param light Lumière.
 * @param nightGlow Part de nuit de l'ambiance, de 0 (jour) à 1 (nuit).
 * @return Intensité de 0 (éteinte) à 1.
 */
[[nodiscard]] float nightLightLevel(const NightLight &light, float nightGlow) noexcept;

} // namespace tinytracks::rendering
