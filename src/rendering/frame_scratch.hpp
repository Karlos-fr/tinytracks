/**
 * @file frame_scratch.hpp
 * @brief Listes de travail du backend Raylib réutilisées d'une image à l'autre (N1.1) : leur
 *        capacité est conservée, ce qui évite de réallouer lumières, particules, ombres de
 *        contact et travées à chaque image.
 */
#pragma once

#include "rendering/renderer.hpp"
#include "rendering/toy_pipeline.hpp"
#include "rendering/vehicle_lights.hpp"
#include "rendering/weather_look.hpp"

#include <raylib.h>

#include <utility>
#include <vector>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

/**
 * @brief Listes de travail d'une image ; chaque fonction qui en remplit une la vide d'abord. Le
 *        contenu n'a de sens que pendant l'image qui l'a rempli.
 */
struct FrameScratch {
    /** @brief Caisses du train, pour ses feux. */
    std::vector<VehicleBody> bodies;
    /** @brief Voitures, pour leurs feux. */
    std::vector<CarLamps> cars;
    /** @brief Lumières de nuit de l'image (train, voitures, lampes posées). */
    std::vector<NightLight> nightLights;
    /** @brief Classement des lumières locales par distance au point regardé. */
    std::vector<std::pair<double, LocalLight>> rankedLights;
    /** @brief Lumières locales retenues pour le shader. */
    std::vector<LocalLight> localLights;
    /** @brief Classement des ombres de contact par distance au point regardé. */
    std::vector<std::pair<float, ContactShadow>> rankedContacts;
    /** @brief Ombres de contact retenues pour le shader. */
    std::vector<ContactShadow> contacts;
    /** @brief Gouttes de pluie. */
    std::vector<WeatherParticle> drops;
    /** @brief Clapotis au sol. */
    std::vector<RainSplash> splashes;
    /** @brief Flocons de neige. */
    std::vector<WeatherParticle> flakes;
    /** @brief Bouffées de la vapeur classées de la plus lointaine à la plus proche (N2.4). */
    std::vector<std::pair<float, std::size_t>> smokeOrder;
    /** @brief Travée de chaque rail, par index dans RenderFrame::rails (pointeurs non possédés). */
    std::vector<const Model *> decks;
    /** @brief Vue d'arbre de chaque rail (N4.2), par index dans RenderFrame::rails ; nullptr pour
     *         une pièce qui n'est pas un arbre (pointeurs non possédés, valables une image). */
    std::vector<const TreeView *> trees;
};

} // namespace tinytracks::rendering::drawing
