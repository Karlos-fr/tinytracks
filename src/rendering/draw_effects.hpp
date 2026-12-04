/**
 * @file draw_effects.hpp
 * @brief Déclare le dessin des lumières de nuit, des halos, de la météo et de l'écran de
 *        chargement, interne au backend Raylib.
 */
#pragma once

#include "rendering/frame_scratch.hpp"
#include "rendering/loading_screen.hpp"
#include "rendering/renderer.hpp"
#include "rendering/vehicle_lights.hpp"
#include "rendering/view_volume.hpp"

#include <raylib.h>

#include <functional>
#include <map>
#include <span>
#include <string>
#include <vector>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

/**
 * @brief Pinceau de panneaux carrés tournés vers la caméra (halos, flocons, gouttelettes), N1.8 :
 *        mêmes sommets, coordonnées de texture et couleurs que DrawBillboard de Raylib, mais le
 *        repère de la caméra est calculé une fois pour tous les panneaux au lieu d'une fois par
 *        panneau. Les panneaux s'ajoutent au lot de rlgl dans l'ordre des appels.
 */
class BillboardBrush {
public:
    /**
     * @brief Prépare le pinceau pour une caméra et une texture.
     * @param camera Caméra de la scène.
     * @param texture Texture des panneaux (non possédée), valide pendant les dessins.
     * @return Aucun (constructeur).
     */
    BillboardBrush(const Camera3D &camera, const Texture2D &texture) noexcept;

    /**
     * @brief Ajoute un panneau, comme DrawBillboard(camera, texture, position, scale, tint).
     * @param position Centre du panneau, en unités du monde.
     * @param scale Côté du panneau, en unités du monde.
     * @param tint Couleur multipliée à la texture.
     * @return Aucun (void).
     */
    void draw(Vector3 position, float scale, Color tint) const;

private:
    /** @brief Axe droit unitaire de la vue (première ligne de MatrixLookAt). */
    Vector3 right_{};
    /** @brief Texture des panneaux. */
    Texture2D texture_{};
};

/**
 * @brief Rassemble les lumières de nuit de l'image : feux du train d'après les boîtes des
 *        caisses, feux des voitures, puis lanternes des lampadaires et sources invisibles des
 *        guirlandes, feux tricolores et feux de passage à niveau (RenderFrame::lamps).
 * @param frame Image contenant le matériel roulant, les voitures et les lumières posées.
 * @param bodyBounds Boîtes englobantes locales des caisses, indexées par identifiant de modèle.
 * @param scratch Listes de travail réutilisées ; nightLights reçoit le résultat.
 * @return Lumières de l'image, valables jusqu'au prochain remplissage de scratch.
 */
[[nodiscard]] std::span<const NightLight>
collectNightLights(const RenderFrame &frame,
                   const std::map<std::string, BoundingBox, std::less<>> &bodyBounds,
                   FrameScratch &scratch);

/**
 * @brief Dessine les ampoules des lumières de nuit (P8.B2) : petites sphères colorées ; leur
 *        halo doux est dessiné par drawGlows et la lumière qu'elles projettent par le shader
 *        (localLightsFor). Une lumière de rayon nul (source invisible) n'est pas dessinée.
 * @param lights Lumières de l'image.
 * @param nightGlow Part de nuit de l'ambiance, de 0 à 1.
 * @param volume Volume vu par la passe de scène ; une ampoule hors de lui n'est pas envoyée.
 * @return Aucun (void).
 */
void drawNightLights(std::span<const NightLight> lights, float nightGlow, const ViewVolume &volume);

/**
 * @brief Dessine le rayonnement des ampoules : un halo doux, dégradé gaussien toujours tourné
 *        vers la caméra, en mélange additif, caché par les objets placés devant (profondeur
 *        lue, pas écrite). Plus large et plus vif la nuit.
 * @param frame Image contenant les ampoules des guirlandes, feux tricolores et feux de passage
 *        à niveau.
 * @param lights Lumières de nuit de l'image (phares, feux, lanternes).
 * @param camera Caméra de la scène.
 * @param glow Texture du halo (dégradé radial blanc), ou texture vide : rien n'est dessiné.
 * @param night Part de nuit de l'ambiance, de 0 à 1.
 * @param volume Volume vu par la passe de scène ; un halo hors de lui n'est pas envoyé.
 * @return Aucun (void).
 */
void drawGlows(const RenderFrame &frame, std::span<const NightLight> lights, const Camera3D &camera,
               const Texture2D &glow, float night, const ViewVolume &volume);

/**
 * @brief Dessine la pluie et la neige qui tombent autour du point regardé (P8.B4) : gouttes en
 *        traits fins inclinés par le vent, clapotis au sol (anneau et gouttelettes rejaillies),
 *        flocons en petits disques doux ; testés en profondeur mais sans l'écrire, après les
 *        objets opaques.
 * @param frame Image donnant les intensités, le vent, le temps d'animation et la caméra.
 * @param camera Caméra de la scène.
 * @param flake Texture de dégradé radial blanc des flocons et des gouttelettes, ou texture vide :
 *        ni neige ni gouttelettes.
 * @param night Part de nuit de l'ambiance, de 0 à 1 : pluie et neige sont plus discrètes la nuit.
 * @param scratch Listes de travail réutilisées pour les gouttes, clapotis et flocons.
 * @param volume Volume vu par la passe de scène ; une particule hors de lui n'est pas envoyée.
 * @return Aucun (void).
 */
void drawWeather(const RenderFrame &frame, const Camera3D &camera, const Texture2D &flake,
                 float night, FrameScratch &scratch, const ViewVolume &volume);

/**
 * @brief Dessine la fumée et la vapeur de la locomotive à vapeur (N2.4) : chaque bouffée est un
 *        panneau doux tourné vers la caméra, comme les flocons, en mélange alpha, testé en
 *        profondeur sans l'écrire, de la plus lointaine à la plus proche. La fumée s'assombrit
 *        la nuit ; les jets des purgeurs restent blancs.
 * @param frame Image donnant les bouffées.
 * @param camera Caméra de la scène.
 * @param soft Texture de dégradé radial blanc, ou texture vide : rien n'est dessiné.
 * @param night Part de nuit de l'ambiance, de 0 à 1.
 * @param scratch Listes de travail réutilisées pour le classement des bouffées.
 * @param volume Volume vu par la passe de scène ; une bouffée hors de lui n'est pas envoyée.
 * @return Aucun (void).
 */
void drawSmoke(const RenderFrame &frame, const Camera3D &camera, const Texture2D &soft, float night,
               FrameScratch &scratch, const ViewVolume &volume);

/**
 * @brief Dessine l'écran de chargement : fond crème, rond de rails qui se pose pièce par pièce,
 *        train qui tourne en crachant de la vapeur, logo du jeu (ou, sans lui, nom du jeu qui
 *        ondule) et trois points qui sautillent ; légère prise de recul pendant le fondu.
 * @param animation État de l'animation.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée (sinon police par défaut de Raylib).
 * @param logo Texture du logo détouré (assets/branding/logo_wordmark.png) ; identifiant nul :
 *        titre en texte.
 * @return Aucun (void).
 */
void drawLoadingScreen(const LoadingAnimation &animation, const Font &font, bool fontReady,
                       const Texture2D &logo);

} // namespace tinytracks::rendering::drawing
