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
/** @brief Modèles de la vapeur chargés par le renderer : caisses, essieux et pièces mobiles. */
inline constexpr std::array<std::string_view, 11> kSteamModelIds{
    kSteamLocomotiveModelId, kTenderModelId,        kSteamDriverModelId,    kSteamPonyModelId,
    kTenderWheelsetModelId,  "steam_coupling_rod",  "steam_connecting_rod", "steam_crosshead",
    "steam_return_crank",    "steam_eccentric_rod", "steam_valve_rod"};

} // namespace tinytracks::simulation
