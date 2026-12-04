/**
 * @file vehicle_lights.cpp
 * @brief Implémente le placement des lumières de nuit du train, des voitures et des lampadaires.
 */
#include "rendering/vehicle_lights.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

using tinytracks::core::Vec3;

/**
 * @brief Place un point local d'un véhicule dans le monde.
 * @param origin Origine monde du véhicule.
 * @param yaw Cap en radians, horaire vu de dessus depuis -Z (avant = -Z local).
 * @param x Abscisse locale (droite).
 * @param y Hauteur locale.
 * @param z Ordonnée locale (arrière positive).
 * @param tilt Orientation complète d'une caisse déraillée (N3.6), non propriétaire ; nullptr
 *        sur la voie, où seul le cap compte.
 * @return Point monde.
 */
Vec3 place(Vec3 origin, double yaw, double x, double y, double z,
           const tinytracks::core::Orientation *tilt = nullptr) noexcept {
    if (tilt != nullptr) {
        const auto turned = tinytracks::core::orientLocal(*tilt, {x, y, z});
        return {origin.x + turned.x, origin.y + turned.y, origin.z + turned.z};
    }
    const double forwardX = std::sin(yaw);
    const double forwardZ = -std::cos(yaw);
    // À droite de la marche : (-avant.z, avant.x).
    const double rightX = -forwardZ;
    const double rightZ = forwardX;
    return {origin.x + rightX * x - forwardX * z, origin.y + y,
            origin.z + rightZ * x - forwardZ * z};
}

/**
 * @brief Donne l'allumage des lumières de nuit selon l'heure : nul de jour, progressif entre un
 *        quart et six dixièmes de nuit (crépuscule, aube), complet au-delà.
 * @param nightGlow Part de nuit de l'ambiance, de 0 (jour) à 1 (nuit) ; non finie : jour.
 * @return Allumage de 0 à 1.
 */
float nightRamp(float nightGlow) noexcept {
    const float night = std::isfinite(nightGlow) ? nightGlow : 0.0F;
    return std::clamp((night - 0.25F) / 0.35F, 0.0F, 1.0F);
}

/**
 * @brief Ajoute une paire de feux symétriques.
 * @param lights Liste complétée.
 * @param origin Origine monde du véhicule.
 * @param yaw Cap du véhicule.
 * @param side Écart latéral de chaque feu à l'axe.
 * @param y Hauteur locale des feux.
 * @param z Ordonnée locale des feux.
 * @param model Lumière modèle (couleur, rayon, allumage) copiée pour chaque feu ; elle ne doit
 *        pas encore projeter de lumière, la source de la paire étant ajoutée ensuite.
 * @param tilt Orientation complète d'une caisse déraillée, ou nullptr.
 * @return Aucun (void).
 */
void addPair(std::vector<tinytracks::rendering::NightLight> &lights, Vec3 origin, double yaw,
             double side, double y, double z, const tinytracks::rendering::NightLight &model,
             const tinytracks::core::Orientation *tilt = nullptr) {
    for (const double sign : {-1.0, 1.0}) {
        auto light = model;
        light.position = place(origin, yaw, sign * side, y, z, tilt);
        lights.push_back(light);
    }
}

/**
 * @brief Fait d'une ampoule une source de lumière ponctuelle.
 * @param light Ampoule à compléter.
 * @param from Position de la source.
 * @param range Portée, en unités.
 * @param intensity Intensité.
 * @return Aucun (void).
 */
void castPoint(tinytracks::rendering::NightLight &light, Vec3 from, float range, float intensity) {
    light.casts = true;
    light.castFrom = from;
    light.aim = from;
    light.range = range;
    light.coneCos = -2.0F;
    light.intensity = intensity;
}

/**
 * @brief Fait d'un phare la source du faisceau d'une paire : projecteur placé entre les deux
 *        phares, visant le sol devant le véhicule.
 * @param light Lumière à compléter (le premier phare de la paire).
 * @param origin Origine monde du véhicule.
 * @param yaw Cap du véhicule.
 * @param height Hauteur locale des phares.
 * @param front Ordonnée locale de l'avant.
 * @param ahead Distance au sol visée devant l'avant.
 * @param range Portée du faisceau.
 * @param halfAngle Demi-angle du faisceau, en degrés.
 * @param intensity Intensité du faisceau.
 * @param tilt Orientation complète d'une caisse déraillée, ou nullptr.
 * @return Aucun (void).
 */
void addBeam(tinytracks::rendering::NightLight &light, Vec3 origin, double yaw, double height,
             double front, double ahead, float range, double halfAngle, float intensity,
             const tinytracks::core::Orientation *tilt = nullptr) {
    light.casts = true;
    light.castFrom = place(origin, yaw, 0.0, height, front, tilt);
    light.aim = place(origin, yaw, 0.0, 0.0, front - ahead, tilt);
    light.range = range;
    light.coneCos = static_cast<float>(std::cos(halfAngle * std::acos(-1.0) / 180.0));
    light.intensity = intensity;
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

namespace {

/**
 * @brief Ajoute les feux d'un seul convoi : phares de ses locomotives, foyer de la vapeur et
 *        feux rouges de sa dernière caisse s'il compte une locomotive.
 * @param bodies Caisses du convoi, dans son ordre.
 * @param lights Liste complétée, dont le contenu existant est conservé.
 * @return Aucun (void).
 */
void appendConvoyLights(std::span<const VehicleBody> bodies, std::vector<NightLight> &lights) {
    if (bodies.empty()) {
        return;
    }
    bool driven = false;
    for (const auto &body : bodies) {
        if (!body.locomotive) {
            continue;
        }
        driven = true;
        const auto &box = body.box;
        // Locomotive renversée (N3.6) : ses feux restent allumés et suivent sa caisse.
        const core::Orientation *tilt = body.derailed ? &body.tilt : nullptr;
        if (body.firebox) {
            // Lueur du foyer : braise visible par l'arrière ouvert de la cabine, qui éclaire
            // la cabine et l'avant du tender ; la nuit seulement.
            const auto &fire = *body.firebox;
            NightLight glow{place(body.position, body.yaw, fire.x, fire.y, fire.z, tilt),
                            kFireboxColor, 0.035F, std::clamp(body.fireLevel, 0.0F, 1.0F), true};
            castPoint(glow,
                      place(body.position, body.yaw, fire.x, fire.y + 0.2, fire.z + 0.25, tilt),
                      1.7F, 1.3F * std::clamp(body.fireLevel, 0.0F, 1.0F));
            lights.push_back(glow);
        }
        if (body.headlamp) {
            // Phare unique (vapeur) : l'ampoule est la source du faisceau, qui vise la voie.
            const auto &lamp = *body.headlamp;
            NightLight headlight{place(body.position, body.yaw, lamp.x, lamp.y, lamp.z, tilt),
                                 kHeadlightColor, 0.07F, 1.0F, true};
            addBeam(headlight, body.position, body.yaw, lamp.y, lamp.z, 4.0, 10.0F, 30.0, 2.2F,
                    tilt);
            lights.push_back(headlight);
            continue;
        }
        const double height = box.minY + 0.32 * (box.maxY - box.minY);
        const double side = 0.3 * (box.maxX - box.minX);
        NightLight headlight{{}, kHeadlightColor, 0.07F, 1.0F, true};
        const auto first = lights.size();
        addPair(lights, body.position, body.yaw, side, height, box.minZ - 0.02, headlight, tilt);
        addBeam(lights[first], body.position, body.yaw, height, box.minZ - 0.05, 4.0, 10.0F, 30.0,
                2.2F, tilt);
    }
    if (!driven || bodies.back().derailed) {
        // Des wagons garés ou des véhicules déraillés n'ont pas de feux rouges.
        return;
    }
    const auto &last = bodies.back();
    const auto &box = last.box;
    NightLight tail{{}, kTaillightColor, 0.05F, 0.8F, true};
    const double tailHeight = box.minY + 0.32 * (box.maxY - box.minY);
    const auto firstTail = lights.size();
    addPair(lights, last.position, last.yaw, 0.32 * (box.maxX - box.minX), tailHeight,
            box.maxZ + 0.02, tail);
    castPoint(lights[firstTail], place(last.position, last.yaw, 0.0, tailHeight, box.maxZ + 0.1),
              1.8F, 0.6F);
}

} // namespace

/**
 * @brief Ajoute les feux des trains à une liste, convoi après convoi.
 * @param bodies Caisses des convois, convoi après convoi.
 * @param lights Liste complétée, dont le contenu existant est conservé.
 * @return Aucun (void).
 */
void appendTrainLights(std::span<const VehicleBody> bodies, std::vector<NightLight> &lights) {
    // Chaque convoi (caisses consécutives de même numéro) reçoit ses phares puis ses feux rouges.
    std::size_t begin = 0;
    while (begin < bodies.size()) {
        std::size_t end = begin + 1;
        while (end < bodies.size() && bodies[end].convoy == bodies[begin].convoy) {
            ++end;
        }
        appendConvoyLights(bodies.subspan(begin, end - begin), lights);
        begin = end;
    }
}

/**
 * @brief Donne l'éclat vacillant du foyer de la vapeur à un instant.
 * @param seconds Temps d'animation, en secondes ; non fini : éclat moyen.
 * @return Éclat entre 0,6 et 1.
 */
float fireboxFlicker(double seconds) noexcept {
    if (!std::isfinite(seconds)) {
        return 0.8F;
    }
    const double wave =
        0.8 + 0.12 * std::sin(seconds * 7.3) + 0.08 * std::sin(seconds * 17.9 + 1.3);
    return static_cast<float>(std::clamp(wave, 0.6, 1.0));
}

/**
 * @brief Place les feux du train.
 * @param bodies Caisses du train, dans l'ordre du convoi.
 * @return Lumières du train.
 */
std::vector<NightLight> trainLights(std::span<const VehicleBody> bodies) {
    std::vector<NightLight> lights;
    appendTrainLights(bodies, lights);
    return lights;
}

/**
 * @brief Ajoute les feux des voitures à une liste.
 * @param cars Voitures positionnées.
 * @param lights Liste complétée, dont le contenu existant est conservé.
 * @return Aucun (void).
 */
void appendCarLights(std::span<const CarLamps> cars, std::vector<NightLight> &lights) {
    lights.reserve(lights.size() + cars.size() * 4);
    for (const auto &car : cars) {
        const double half = car.length / 2.0;
        const double height = car.tall ? 0.37 : 0.30;
        NightLight headlight{{}, kHeadlightColor, 0.05F, 1.0F, true};
        const auto first = lights.size();
        addPair(lights, car.position, car.yaw, 0.26, height, -half - 0.02, headlight);
        addBeam(lights[first], car.position, car.yaw, height, -half - 0.05, 2.6, 6.5F, 34.0, 1.7F);
        // Feux arrière : veilleuses la nuit, feux stop vifs au freinage, même de jour.
        NightLight tail{{}, kTaillightColor, 0.045F, car.braking ? 1.0F : 0.5F, !car.braking};
        const auto firstTail = lights.size();
        addPair(lights, car.position, car.yaw, 0.28, height, half + 0.02, tail);
        // Les feux arrière rougissent la route derrière la voiture, davantage au freinage.
        castPoint(lights[firstTail], place(car.position, car.yaw, 0.0, height, half + 0.1),
                  car.braking ? 1.8F : 1.3F, car.braking ? 0.9F : 0.45F);
        if (car.indicator != 0) {
            // Coins avant et arrière du côté du virage (droite : +X local).
            const double side = car.indicator > 0 ? 0.38 : -0.38;
            for (const double z : {-half - 0.02, half + 0.02}) {
                lights.push_back({place(car.position, car.yaw, side, height, z), kIndicatorColor,
                                  0.045F, 1.0F, false});
            }
            // Le clignotant orangé éclaire le côté du virage.
            castPoint(lights.back(), place(car.position, car.yaw, side + 0.1 * side, height, 0.0),
                      1.6F, 0.8F);
        }
    }
}

/**
 * @brief Place les feux des voitures.
 * @param cars Voitures positionnées.
 * @return Lumières des voitures.
 */
std::vector<NightLight> carLights(std::span<const CarLamps> cars) {
    std::vector<NightLight> lights;
    appendCarLights(cars, lights);
    return lights;
}

/**
 * @brief Indique si un clignotant est allumé à un instant donné.
 * @param seconds Temps d'animation, en secondes.
 * @return Vrai pendant la première moitié de chaque période.
 */
bool indicatorPhase(double seconds) noexcept {
    if (!std::isfinite(seconds)) {
        return false;
    }
    double phase = std::fmod(seconds, kIndicatorPeriod);
    if (phase < 0.0) {
        phase += kIndicatorPeriod;
    }
    return phase < kIndicatorPeriod / 2.0;
}

/**
 * @brief Construit une source de lumière invisible.
 * @param position Position de la source, en unités du monde.
 * @param color Couleur de la lumière.
 * @param range Portée, en unités.
 * @param intensity Intensité.
 * @return Lumière de nuit ponctuelle de rayon nul.
 */
NightLight glowSource(core::Vec3 position, std::array<std::uint8_t, 3> color, float range,
                      float intensity) {
    NightLight light{position, color, 0.0F, 1.0F, true};
    castPoint(light, position, range, intensity);
    return light;
}

/**
 * @brief Construit la lumière d'une lanterne de lampadaire, ponctuelle.
 * @param lantern Centre de la lanterne, en unités du monde.
 * @return Lumière de nuit.
 */
NightLight lampLight(core::Vec3 lantern) {
    NightLight light{lantern, kLampColor, 0.12F, 1.0F, true};
    castPoint(light, lantern, 6.0F, 1.15F);
    return light;
}

/**
 * @brief Choisit les lumières qui éclairent la scène pour l'image, dans des listes réutilisées.
 * @param lights Ampoules de l'image.
 * @param nightGlow Part de nuit de l'ambiance.
 * @param focus Point regardé par la caméra.
 * @param max Nombre maximal de lumières retenues.
 * @param found Liste de travail du classement, vidée d'abord.
 * @param result Lumières locales retenues, vidée d'abord.
 * @return Aucun (void).
 */
void localLightsInto(std::span<const NightLight> lights, float nightGlow, core::Vec3 focus,
                     std::size_t max, std::vector<std::pair<double, LocalLight>> &found,
                     std::vector<LocalLight> &result) {
    found.clear();
    result.clear();
    const float ramp = nightRamp(nightGlow);
    for (const auto &light : lights) {
        // Une lumière visible de jour (feu stop, clignotant) n'éclaire la scène que la nuit.
        const float level = nightLightLevel(light, nightGlow) * (light.nightOnly ? 1.0F : ramp);
        if (!light.casts || level <= 0.02F || light.range <= 0.0F) {
            continue;
        }
        LocalLight local;
        local.position = light.castFrom;
        local.range = light.range;
        const float gain = light.intensity * level / 255.0F;
        local.color = {light.color[0] * gain, light.color[1] * gain, light.color[2] * gain};
        local.coneCos = light.coneCos;
        if (light.coneCos >= -1.0F) {
            const double dx = light.aim.x - light.castFrom.x;
            const double dy = light.aim.y - light.castFrom.y;
            const double dz = light.aim.z - light.castFrom.z;
            const double norm = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (norm <= 1e-9) {
                continue;
            }
            local.axis = {dx / norm, dy / norm, dz / norm};
        }
        const double fx = light.castFrom.x - focus.x;
        const double fz = light.castFrom.z - focus.z;
        found.emplace_back(fx * fx + fz * fz, local);
    }
    std::ranges::stable_sort(found, {}, &std::pair<double, LocalLight>::first);
    for (const auto &entry : found) {
        if (result.size() == max) {
            break;
        }
        result.push_back(entry.second);
    }
}

/**
 * @brief Choisit les lumières qui éclairent la scène pour l'image.
 * @param lights Ampoules de l'image.
 * @param nightGlow Part de nuit de l'ambiance.
 * @param focus Point regardé par la caméra.
 * @param max Nombre maximal de lumières retenues.
 * @return Lumières locales.
 */
std::vector<LocalLight> localLightsFor(std::span<const NightLight> lights, float nightGlow,
                                       core::Vec3 focus, std::size_t max) {
    std::vector<std::pair<double, LocalLight>> found;
    std::vector<LocalLight> result;
    localLightsInto(lights, nightGlow, focus, max, found, result);
    return result;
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
    return level * nightRamp(nightGlow);
}

} // namespace tinytracks::rendering
