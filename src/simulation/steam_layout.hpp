/**
 * @file steam_layout.hpp
 * @brief Déclare les cotes de la locomotive à vapeur et de son tender partagées avec leur
 *        générateur (art/prototypes/rolling_stock/generate.py) : essieux, longueurs et modèles.
 */
#pragma once

#include <array>
#include <cstddef>
#include <string_view>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Demi-longueur de la locomotive à vapeur hors tampons, en unités (24 studs au total).
 *
 * Repère du modèle, comme pour la diesel : avant vers -Z, origine au sol, au milieu de la
 * longueur ; le curseur du train désigne ce milieu.
 */
inline constexpr double kSteamHalfLength = 1.5;
/** @brief Demi-longueur du tender hors tampons, en unités (16 studs au total). */
inline constexpr double kTenderHalfLength = 1.0;
/** @brief Rayon de roulement des roues motrices, en unités. */
inline constexpr double kSteamDriverRadius = 0.16;
/** @brief Rayon de roulement des roues de l'essieu porteur avant, en unités. */
inline constexpr double kSteamPonyRadius = 0.09;
/**
 * @brief Position des trois essieux moteurs le long du châssis rigide, en unités locales
 *        (négatives vers l'avant) : avant, milieu, arrière.
 */
inline constexpr std::array<double, 3> kSteamDriverZ{-0.40, 0.02, 0.44};
/** @brief Hauteur de l'axe des essieux moteurs et des cylindres au-dessus de la voie. */
inline constexpr double kSteamDriverAxleHeight = 0.26;
/** @brief Position de l'essieu porteur avant le long du châssis, en unités locales. */
inline constexpr double kSteamPonyZ = -1.25;
/** @brief Hauteur de l'axe de l'essieu porteur au-dessus de la voie (rail 0,1 + rayon). */
inline constexpr double kSteamPonyAxleHeight = 0.19;
/** @brief Demi-empattement des deux essieux du tender, en unités. */
inline constexpr double kTenderAxleOffset = 0.55;
/**
 * @brief Position locale du phare de la locomotive à vapeur, sur la boîte à fumée : abscisse,
 *        hauteur et ordonnée (avant négatif), en unités du modèle.
 */
inline constexpr std::array<double, 3> kSteamHeadlamp{0.0, 0.93, -1.36};
/** @brief Position locale de la porte du foyer, au fond de la cabine ouverte. */
inline constexpr std::array<double, 3> kSteamFirebox{0.0, 0.63, 0.73};
/** @brief Position locale du haut de la cheminée, d'où partent les bouffées. */
inline constexpr std::array<double, 3> kSteamChimney{0.0, 1.13, -1.17};
/** @brief Nombre de pièces de la locomotive à vapeur hors bielles : caisse, 3 moteurs, bissel. */
inline constexpr std::size_t kSteamRunningParts = 5;
/**
 * @brief Nombre de pièces mobiles du mécanisme, six par côté : bielle d'accouplement, bielle
 *        motrice, crosse, contre-manivelle, barre d'excentrique et tige de tiroir.
 */
inline constexpr std::size_t kSteamRodCount = 12;
/** @brief Nombre de pièces dessinées pour la locomotive à vapeur, bielles comprises. */
inline constexpr std::size_t kSteamLocomotiveParts = kSteamRunningParts + kSteamRodCount;
/** @brief Nombre de pièces du tender : caisse et deux essieux. */
inline constexpr std::size_t kTenderPartCount = 3;
/** @brief Identifiant du modèle de la caisse de la locomotive à vapeur. */
inline constexpr std::string_view kSteamLocomotiveModelId = "loco_steam";
/** @brief Identifiant du modèle de la caisse du tender. */
inline constexpr std::string_view kTenderModelId = "steam_tender";
/** @brief Identifiant du modèle d'essieu moteur à manetons. */
inline constexpr std::string_view kSteamDriverModelId = "steam_driver_wheelset";
/** @brief Identifiant du modèle d'essieu porteur avant. */
inline constexpr std::string_view kSteamPonyModelId = "steam_pony_wheelset";
/** @brief Identifiant du modèle d'essieu du tender. */
inline constexpr std::string_view kTenderWheelsetModelId = "steam_tender_wheelset";
/** @brief Identifiant de la bielle d'accouplement, origine au maneton du milieu. */
inline constexpr std::string_view kCouplingRodModelId = "steam_coupling_rod";
/** @brief Identifiant de la bielle motrice, origine au maneton du milieu, vers l'avant. */
inline constexpr std::string_view kConnectingRodModelId = "steam_connecting_rod";
/** @brief Identifiant de la crosse et de sa tige de piston, origine à l'axe de la crosse. */
inline constexpr std::string_view kCrossheadModelId = "steam_crosshead";
/** @brief Identifiant de la contre-manivelle, origine au maneton du milieu. */
inline constexpr std::string_view kReturnCrankModelId = "steam_return_crank";
/** @brief Identifiant de la barre d'excentrique, origine à la contre-manivelle, vers l'avant. */
inline constexpr std::string_view kEccentricRodModelId = "steam_eccentric_rod";
/** @brief Identifiant de la tige de tiroir, origine à son articulation, vers l'avant. */
inline constexpr std::string_view kValveRodModelId = "steam_valve_rod";
/** @brief Modèles de la vapeur chargés par le renderer : caisses, essieux et pièces mobiles. */
inline constexpr std::array<std::string_view, 11> kSteamModelIds{
    kSteamLocomotiveModelId, kTenderModelId,       kSteamDriverModelId,   kSteamPonyModelId,
    kTenderWheelsetModelId,  kCouplingRodModelId,  kConnectingRodModelId, kCrossheadModelId,
    kReturnCrankModelId,     kEccentricRodModelId, kValveRodModelId};
/** @brief Rayon de manivelle : distance de l'axe d'une roue motrice à son maneton, en unités. */
inline constexpr double kSteamCrankRadius = 0.07;
/**
 * @brief Calage du maneton du côté droit (+X), en radians, roulis nul.
 *
 * Convention de l'angle a, commune au générateur : un point de manivelle de rayon r est en
 * (y, z) = (r cos a, -r sin a) autour de l'axe ; le roulis des roues s'y ajoute.
 */
inline constexpr double kSteamRightPhase = 0.0;
/** @brief Calage du maneton du côté gauche (-X) : un quart de tour d'avance, en radians. */
inline constexpr double kSteamLeftPhase = 1.5707963267948966;
/** @brief Avance du maneton de contre-manivelle sur le maneton principal, en radians. */
inline constexpr double kSteamReturnLead = 1.5707963267948966;
/** @brief Distance de l'axe de la roue du milieu au maneton de contre-manivelle, en unités. */
inline constexpr double kSteamReturnRadius = 0.05;
/** @brief Longueur de la bielle motrice, du maneton du milieu à la crosse, en unités. */
inline constexpr double kSteamConnectingRod = 0.62;
/** @brief Longueur de la tige de piston, de l'axe de la crosse vers l'avant, en unités. */
inline constexpr double kSteamPistonRod = 0.33;
/** @brief Longueur de la barre d'excentrique, de la contre-manivelle au tiroir, en unités. */
inline constexpr double kSteamEccentricRod = 0.45;
/** @brief Longueur de la tige de tiroir, vers l'avant depuis son articulation, en unités. */
inline constexpr double kSteamValveRod = 0.47;
/** @brief Hauteur de la tige de tiroir au-dessus de la voie, en unités. */
inline constexpr double kSteamValveHeight = 0.40;
/** @brief Fonds avant et arrière des cylindres, en unités locales (avant négatif). */
inline constexpr std::array<double, 2> kSteamCylinderZ{-1.10, -0.77};
/** @brief Bouts avant et arrière des glissières de la crosse, en unités locales. */
inline constexpr std::array<double, 2> kSteamSlideBarsZ{-0.77, -0.47};
/** @brief Bout avant et bout arrière de la boîte à tiroir, en unités locales. */
inline constexpr std::array<double, 2> kSteamValveChestZ{-1.06, -0.79};
/** @brief Plan latéral |x| de la bielle d'accouplement. */
inline constexpr double kCouplingRodX = 0.355;
/** @brief Plan latéral |x| de la bielle motrice, de la crosse et de l'axe des cylindres. */
inline constexpr double kConnectingRodX = 0.385;
/** @brief Plan latéral |x| de la contre-manivelle. */
inline constexpr double kReturnCrankX = 0.405;
/** @brief Plan latéral |x| de la barre d'excentrique. */
inline constexpr double kEccentricRodX = 0.42;
/** @brief Plan latéral |x| de la tige de tiroir. */
inline constexpr double kValveRodX = 0.385;

} // namespace tinytracks::simulation
