/**
 * @file steam_motion.hpp
 * @brief Déclare la cinématique pure du mécanisme de la locomotive à vapeur : manetons, bielles,
 *        crosses et distribution simplifiée, calculés d'après l'angle des roues motrices.
 */
#pragma once

#include "simulation/steam_layout.hpp"

#include <array>
#include <string_view>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/** @brief Point dans le plan vertical d'un côté de la locomotive, en unités locales. */
struct SidePoint {
    /** @brief Hauteur au-dessus de la voie. */
    double y{};
    /** @brief Ordonnée le long du châssis, négative vers l'avant. */
    double z{};
};

/** @brief Articulations d'un côté du mécanisme pour un angle de roues donné. */
struct SteamJoints {
    /** @brief Manetons des trois roues motrices, de l'avant vers l'arrière. */
    std::array<SidePoint, 3> pins;
    /** @brief Maneton de contre-manivelle de la roue du milieu. */
    SidePoint returnPin;
    /** @brief Axe de la crosse, sur l'axe du cylindre. */
    SidePoint crosshead;
    /** @brief Articulation de la tige de tiroir, à la hauteur kSteamValveHeight. */
    SidePoint valve;
};

/** @brief Pièce mobile placée dans le repère de la caisse, avant sa mise dans le monde. */
struct SteamRod {
    /** @brief Identifiant du modèle de la pièce. */
    std::string_view model;
    /** @brief Abscisse locale (droite positive) de l'origine de la pièce. */
    double x{};
    /** @brief Hauteur locale de l'origine de la pièce. */
    double y{};
    /** @brief Ordonnée locale de l'origine de la pièce (arrière positive). */
    double z{};
    /**
     * @brief Rotation de la pièce autour de son axe X local, avec la convention du roulis des
     *        roues (le haut part vers l'avant quand elle croît), en radians dans [0, 2 pi).
     */
    double roll{};
};

/**
 * @brief Calcule les articulations d'un côté du mécanisme.
 *
 * Les manetons tournent avec les roues ; la crosse coulisse sur l'axe du cylindre à la distance
 * kSteamConnectingRod du maneton du milieu ; l'articulation du tiroir coulisse à la hauteur
 * kSteamValveHeight à la distance kSteamEccentricRod du maneton de contre-manivelle. Le
 * mécanisme ne dépend que de l'angle : la marche arrière le parcourt simplement à rebours.
 * @param right Vrai pour le côté droit (+X), faux pour le côté gauche.
 * @param driverAngle Angle de roulis des roues motrices, en radians, fini.
 * @return Articulations du côté demandé.
 */
[[nodiscard]] SteamJoints steamJoints(bool right, double driverAngle) noexcept;

/**
 * @brief Place les douze pièces mobiles dans le repère de la caisse : pour le côté droit puis
 *        le gauche, bielle d'accouplement, bielle motrice, crosse, contre-manivelle, barre
 *        d'excentrique et tige de tiroir.
 * @param driverAngle Angle de roulis des roues motrices, en radians, fini.
 * @return Pièces à mettre dans le monde avec la pose de la caisse.
 */
[[nodiscard]] std::array<SteamRod, kSteamRodCount> steamRods(double driverAngle) noexcept;

} // namespace tinytracks::simulation
