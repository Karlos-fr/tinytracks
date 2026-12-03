/**
 * @file vehicle_lights.cpp
 * @brief Implémente le placement des lumières de nuit du train, des voitures et des lampadaires.
 */
#include "rendering/vehicle_lights.hpp"

#include <algorithm>
#include <cmath>

namespace {

using tinytracks::core::Vec3;

/**
 * @brief Place un point local d'un véhicule dans le monde.
 * @param origin Origine monde du véhicule.
 * @param yaw Cap en radians, horaire vu de dessus depuis -Z (avant = -Z local).
 * @param x Abscisse locale (droite).
 * @param y Hauteur locale.
 * @param z Ordonnée locale (arrière positive).
 * @return Point monde.
 */
Vec3 place(Vec3 origin, double yaw, double x, double y, double z) noexcept {
    const double forwardX = std::sin(yaw);
    const double forwardZ = -std::cos(yaw);
    // À droite de la marche : (-avant.z, avant.x).
    const double rightX = -forwardZ;
    const double rightZ = forwardX;
    return {origin.x + rightX * x - forwardX * z, origin.y + y,
            origin.z + rightZ * x - forwardZ * z};
}

/**
 * @brief Ajoute une paire de feux symétriques.
 * @param lights Liste complétée.
 * @param origin Origine monde du véhicule.
 * @param yaw Cap du véhicule.
 * @param side Écart latéral de chaque feu à l'axe.
 * @param y Hauteur locale des feux.
 * @param z Ordonnée locale des feux.
 * @param model Lumière modèle (couleur, rayon, intensité, flaque désactivée).
 * @return Aucun (void).
 */
void addPair(std::vector<tinytracks::rendering::NightLight> &lights, Vec3 origin, double yaw,
             double side, double y, double z, const tinytracks::rendering::NightLight &model) {
    for (const double sign : {-1.0, 1.0}) {
        auto light = model;
        light.position = place(origin, yaw, sign * side, y, z);
        lights.push_back(light);
    }
}

/**
 * @brief Construit une flaque de phares devant un véhicule.
 * @param light Lumière à compléter (le premier phare de la paire).
 * @param origin Origine monde du véhicule.
 * @param yaw Cap du véhicule.
 * @param front Ordonnée locale de l'avant.
 * @param ahead Distance du centre de la flaque à l'avant.
 * @param halfWidth Demi-largeur de la flaque.
 * @param halfLength Demi-longueur de la flaque.
 * @return Aucun (void).
 */
void addBeam(tinytracks::rendering::NightLight &light, Vec3 origin, double yaw, double front,
             double ahead, float halfWidth, float halfLength) {
    light.pool = true;
    light.poolCenter = place(origin, yaw, 0.0, 0.03, front - ahead);
    light.poolHalfWidth = halfWidth;
    light.poolHalfLength = halfLength;
    light.poolYaw = static_cast<float>(yaw);
}

} // namespace

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/**
 * @brief Place les feux du train.
 * @param bodies Caisses du train, dans l'ordre du convoi.
 * @return Lumières du train.
 */
std::vector<NightLight> trainLights(std::span<const VehicleBody> bodies) {
    std::vector<NightLight> lights;
    if (bodies.empty()) {
        return lights;
    }
    for (const auto &body : bodies) {
        if (!body.locomotive) {
            continue;
        }
        const auto &box = body.box;
        const double height = box.minY + 0.32 * (box.maxY - box.minY);
        const double side = 0.3 * (box.maxX - box.minX);
        NightLight headlight{{}, kHeadlightColor, 0.07F, 1.0F, true};
        const auto first = lights.size();
        addPair(lights, body.position, body.yaw, side, height, box.minZ - 0.02, headlight);
        addBeam(lights[first], body.position, body.yaw, box.minZ, 2.4, 0.8F, 2.0F);
    }
    const auto &last = bodies.back();
    const auto &box = last.box;
    NightLight tail{{}, kTaillightColor, 0.05F, 0.8F, true};
    addPair(lights, last.position, last.yaw, 0.32 * (box.maxX - box.minX),
            box.minY + 0.32 * (box.maxY - box.minY), box.maxZ + 0.02, tail);
    return lights;
}

/**
 * @brief Place les feux des voitures.
 * @param cars Voitures positionnées.
 * @return Lumières des voitures.
 */
std::vector<NightLight> carLights(std::span<const CarLamps> cars) {
    std::vector<NightLight> lights;
    lights.reserve(cars.size() * 4);
    for (const auto &car : cars) {
        const double half = car.length / 2.0;
        const double height = car.tall ? 0.37 : 0.30;
        NightLight headlight{{}, kHeadlightColor, 0.05F, 1.0F, true};
        const auto first = lights.size();
        addPair(lights, car.position, car.yaw, 0.26, height, -half - 0.02, headlight);
        addBeam(lights[first], car.position, car.yaw, -half, 1.4, 0.55F, 1.2F);
        // Feux arrière : veilleuses la nuit, feux stop vifs au freinage, même de jour.
        NightLight tail{{}, kTaillightColor, 0.045F, car.braking ? 1.0F : 0.5F, !car.braking};
        addPair(lights, car.position, car.yaw, 0.28, height, half + 0.02, tail);
    }
    return lights;
}

/**
 * @brief Construit la lumière d'une lanterne de lampadaire et sa flaque ronde au sol.
 * @param lantern Centre de la lanterne, en unités du monde.
 * @param groundY Hauteur du sol sous le lampadaire.
 * @return Lumière de nuit.
 */
NightLight lampLight(core::Vec3 lantern, double groundY) {
    NightLight light{lantern, kLampColor, 0.12F, 1.0F, true};
    light.pool = true;
    light.poolCenter = {lantern.x, groundY + 0.03, lantern.z};
    light.poolHalfWidth = 2.2F;
    light.poolHalfLength = 2.2F;
    return light;
}

/**
 * @brief Donne l'intensité affichée d'une lumière selon l'heure.
 * @param light Lumière.
 * @param nightGlow Part de nuit de l'ambiance, de 0 (jour) à 1 (nuit).
 * @return Intensité de 0 (éteinte) à 1.
 */
float nightLightLevel(const NightLight &light, float nightGlow) noexcept {
    const float level = std::clamp(light.level, 0.0F, 1.0F);
    if (!light.nightOnly) {
        return level;
    }
    const float night = std::isfinite(nightGlow) ? nightGlow : 0.0F;
    // Allumage progressif entre un quart et six dixièmes de nuit (crépuscule, aube).
    return level * std::clamp((night - 0.25F) / 0.35F, 0.0F, 1.0F);
}

} // namespace tinytracks::rendering
