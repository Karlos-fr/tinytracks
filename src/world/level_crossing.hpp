/**
 * @file level_crossing.hpp
 * @brief Déclare l'automatisme des passages à niveau (P8.A2) : détection du train qui approche,
 *        mouvement des lisses et clignotement des feux rouges, sans dépendance au rendu.
 */
#pragma once

#include "core/geometry.hpp"

#include <cstddef>
#include <span>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/**
 * @brief Distance horizontale au centre du passage à niveau en deçà de laquelle un élément du
 *        train déclenche l'alarme, en unités.
 */
inline constexpr double kCrossingWarnDistance{9.0};
/** @brief Durée de la descente ou de la montée complète d'une lisse, en secondes. */
inline constexpr double kBarrierSeconds{1.5};
/** @brief Durée d'allumage de chaque feu d'une paire clignotante, en secondes. */
inline constexpr double kWarningFlashSeconds{0.5};
/** @brief Angle de la lisse levée au-dessus de l'horizontale, en degrés. */
inline constexpr double kBarrierRaisedDegrees{85.0};

/**
 * @brief Indique si un élément du train est assez proche d'un passage à niveau pour fermer ses
 *        barrières.
 * @param centerX Abscisse monde du centre du passage à niveau.
 * @param centerZ Ordonnée monde (Z) du centre du passage à niveau.
 * @param vehicles Positions monde des éléments du train (caisses et bogies).
 * @param radius Distance horizontale d'alarme, en unités ; une valeur non finie ou négative ne
 *        déclenche rien.
 * @return Vrai si au moins un élément est à moins de radius du centre.
 */
[[nodiscard]] bool trainNearCrossing(double centerX, double centerZ,
                                     std::span<const core::Vec3> vehicles, double radius) noexcept;

/**
 * @brief Fait avancer la fermeture d'une barrière vers son état demandé, à vitesse constante.
 * @param closure Fermeture actuelle, de 0 (levée) à 1 (baissée).
 * @param alarm Vrai pour baisser la lisse, faux pour la lever.
 * @param seconds Durée écoulée, en secondes ; une valeur non finie ou négative ne change rien.
 * @return Nouvelle fermeture, bornée à [0, 1].
 */
[[nodiscard]] double moveBarrier(double closure, bool alarm, double seconds) noexcept;

/**
 * @brief Indique si un feu clignotant est allumé : les feux d'une paire (index pair, index
 *        impair) s'allument en alternance tant que le passage à niveau est en alarme.
 * @param index Rang du feu dans la liste du catalogue.
 * @param seconds Temps d'animation, en secondes.
 * @param active Vrai pendant l'alarme ou tant qu'une lisse n'est pas complètement levée.
 * @return Vrai si le feu est allumé à cet instant.
 */
[[nodiscard]] bool warningLampLit(std::size_t index, double seconds, bool active) noexcept;

} // namespace tinytracks::world
