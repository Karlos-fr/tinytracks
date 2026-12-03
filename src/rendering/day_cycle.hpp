/**
 * @file day_cycle.hpp
 * @brief Déclare le cycle jour/nuit (P8.B1) : horloge du monde de 24 heures et ambiance
 *        lumineuse interpolée de l'aube à la nuit, sans Raylib.
 */
#pragma once

#include "rendering/toy_look.hpp"

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Heure du monde au lancement d'une partie, en heures (milieu de matinée). */
inline constexpr double kDayStartHours{10.0};
/** @brief Nombre d'heures d'une journée du monde. */
inline constexpr double kHoursPerDay{24.0};
/**
 * @brief Construit l'ambiance de nuit : clair de lune bleu, ombres douces, lumières vives.
 *
 * Nuit « de chambre d'enfant » : le circuit reste lisible, le ciel et le sol prennent une teinte
 * bleu nuit, les matières émissives et les halos des ampoules s'intensifient.
 * @param none Aucun paramètre.
 * @return Paramètres de la nuit.
 */
[[nodiscard]] Ambience nightAmbience() noexcept;

/**
 * @brief Mélange deux ambiances, champ par champ ; l'azimut tourne par le plus court chemin.
 * @param from Ambiance de départ (t = 0).
 * @param to Ambiance d'arrivée (t = 1).
 * @param t Avancement, borné à [0, 1] ; une valeur non finie donne from.
 * @return Ambiance intermédiaire.
 */
[[nodiscard]] Ambience blendAmbience(const Ambience &from, const Ambience &to, float t) noexcept;

/**
 * @brief Donne l'ambiance d'une heure du monde : nuit jusqu'à 5 h, aube rose vers 6 h 30, matin
 *        doux, midi clair, après-midi doré, fin de journée, crépuscule mauve vers 19 h 30, nuit
 *        dès 21 h ; transitions adoucies entre ces moments clés.
 * @param hours Heure du monde ; ramenée dans [0, 24), une valeur non finie donne kDayStartHours.
 * @return Ambiance de cette heure.
 */
[[nodiscard]] Ambience dayCycleAmbience(double hours) noexcept;

/**
 * @brief Fait avancer l'horloge du monde.
 * @param hours Heure actuelle.
 * @param seconds Durée réelle écoulée, en secondes ; négative ou non finie : rien ne change.
 * @param dayLengthSeconds Durée réelle d'une journée complète, en secondes (positive).
 * @return Nouvelle heure dans [0, 24).
 */
[[nodiscard]] double advanceDayClock(double hours, double seconds,
                                     double dayLengthSeconds) noexcept;

} // namespace tinytracks::rendering
