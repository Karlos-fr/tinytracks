/**
 * @file draw_interface.hpp
 * @brief Déclare le dessin de l'interface 2D nette, posée par-dessus la scène, interne au backend
 *        Raylib.
 */
#pragma once

#include "rendering/renderer.hpp"

#include <raylib.h>

#include <functional>
#include <map>
#include <string>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

/**
 * @brief Dessine le rectangle de sélection : remplissage miel très transparent, bord arrondi.
 * @param frame Image contenant le rectangle en pixels logiques.
 * @return Aucun (void).
 */
void drawSelectionBox(const RenderFrame &frame);

/**
 * @brief Dessine l'info-bulle traduite, avec sa pointe : sous l'élément survolé, ou à droite
 *        d'une variante du menu déroulant.
 * @param frame Image contenant la vue de la barre et le texte traduit.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawTooltip(const RenderFrame &frame, const Font &font);

/**
 * @brief Dessine la colonne des boutons de caméra (N8), puis le panneau dépliable, ses tuiles,
 *        son menu déroulant et le bouton rond par-dessus.
 * @param frame Image contenant la vue de la barre, les identifiants et étiquettes des pièces.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param font Police de l'interface, pour les étiquettes de rayon.
 * @return Aucun (void).
 */
void drawToolbar(const RenderFrame &frame,
                 const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
                 const Font &font);

/**
 * @brief Dessine le menu Options : voile, panneau crème rebondissant, titre, onglets, lignes de
 *        réglage et leurs contrôles (listes déroulantes, interrupteur, segments, boutons Circuit,
 *        touches), boutons, message et liste dépliée, selon la disposition et les animations du
 *        contrôleur.
 * @param frame Image contenant la vue du menu et ses textes traduits.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawOptionsMenu(const RenderFrame &frame, const Font &font);

/**
 * @brief Dessine le message bref de l'image (refus expliqué, échec de stockage, effet d'une
 *        commande…), en pilule crème en haut de l'écran.
 * @param frame Image contenant le texte traduit et son opacité.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawToast(const RenderFrame &frame, const Font &font);

/**
 * @brief Dessine l'heure du monde (P8.B1) : étiquette arrondie en laiton, crème le jour et bleu
 *        nuit la nuit, heure « HH:MM » et pastille de pause quand l'heure est figée.
 * @param frame Image contenant la vue de l'étiquette.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée ; sinon l'heure est omise.
 * @return Aucun (void).
 */
void drawSkyClock(const RenderFrame &frame, const Font &font, bool fontReady);

/**
 * @brief Dessine le compteur de vitesse façon manomètre de locomotive jouet.
 *
 * Lunette en laiton, cadran crème, zone de marche avant sauge et de marche arrière rose terre,
 * graduations arrondies (une par cran), repère miel de la consigne, aiguille rouge brique sur
 * son moyeu, chiffre en Fredoka et pastille traduite de marche arrière.
 * @param frame Image contenant la vue du compteur et ses textes traduits.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée ; sinon les textes sont omis.
 * @return Aucun (void).
 */
void drawSpeedometer(const RenderFrame &frame, const Font &font, bool fontReady);

} // namespace tinytracks::rendering::drawing
