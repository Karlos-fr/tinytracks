/**
 * @file altitude.hpp
 * @brief Unité d'altitude des voies (la plaque), bornes et séparation minimale entre niveaux.
 */
#pragma once

#include <cstdint>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/**
 * @brief Altitude ou dénivelé entier, compté en plaques (1 plaque = 3,2 mm = kPlateHeight).
 *
 * Toutes les altitudes logiques des poses, des ports et des routes sont quantifiées en plaques :
 * deux ports se raccordent seulement à altitude égale, sans tolérance flottante. La conversion
 * en unités de monde passe uniquement par plateHeight.
 */
using Plates = std::int32_t;

/** @brief Hauteur d'une plaque en unités de monde (3,2 mm pour 1 unité = 64 mm). */
inline constexpr double kPlateHeight = 0.05;

/** @brief Hauteur d'un étage standard, en plaques (12,8 cm, soit 2 unités de monde). */
inline constexpr Plates kStoreyPlates = 40;

/** @brief Nombre maximal d'étages au-dessus du plateau. */
inline constexpr Plates kMaxStoreys = 8;

/** @brief Altitude minimale d'une pose ou d'un port : le plateau ; aucune voie sous le sol. */
inline constexpr Plates kMinAltitudePlates = 0;

/** @brief Altitude maximale d'une pose ou d'un port, en plaques (8 étages, 1,024 m). */
inline constexpr Plates kMaxAltitudePlates = kMaxStoreys * kStoreyPlates;

/**
 * @brief Écart d'altitude maximal, en valeur absolue, entre un port d'une définition et son
 *        entrée, ou dénivelé maximal d'une route : un étage par pièce.
 */
inline constexpr Plates kMaxPieceRisePlates = kStoreyPlates;

/**
 * @brief Épaisseur du tablier d'une voie, en plaques : traverse et rail des modèles V4 culminent
 *        à kRailTop = 0,10 unité au-dessus de leur altitude logique, soit 2 plaques.
 */
inline constexpr Plates kDeckPlates = 2;

/**
 * @brief Séparation verticale minimale entre deux pièces dont les empreintes se chevauchent :
 *        un étage moins le tablier (38 plaques). Elle laisse 36 plaques (11,5 cm) libres entre le
 *        dessus des rails du bas et le dessous des traverses du haut.
 */
inline constexpr Plates kMinStackSeparationPlates = kStoreyPlates - kDeckPlates;

/**
 * @brief Pente maximale d'une route du catalogue, en dénivelé par unité de longueur horizontale
 *        (25 %) ; la rampe du catalogue (rail.ramp) monte à 10 %.
 */
inline constexpr double kMaxRouteGrade = 0.25;

/**
 * @brief Indique si une altitude absolue reste entre le plateau et le dernier étage autorisé.
 * @param plates Altitude absolue en plaques, élargie pour contrôler une somme sans débordement.
 * @return Vrai si kMinAltitudePlates <= plates <= kMaxAltitudePlates.
 */
[[nodiscard]] constexpr bool validAltitude(std::int64_t plates) noexcept {
    return plates >= kMinAltitudePlates && plates <= kMaxAltitudePlates;
}

/**
 * @brief Indique si une altitude relative d'une définition reste dans un étage de son entrée.
 * @param plates Altitude locale ou dénivelé, en plaques.
 * @return Vrai si |plates| <= kMaxPieceRisePlates.
 */
[[nodiscard]] constexpr bool validRelativeAltitude(std::int64_t plates) noexcept {
    return plates >= -kMaxPieceRisePlates && plates <= kMaxPieceRisePlates;
}

/**
 * @brief Convertit une altitude en plaques, éventuellement fractionnaire le long d'une pente, en
 *        hauteur Y de monde.
 * @param plates Altitude en plaques ; une valeur non entière provient d'un profil de route.
 * @return Hauteur en unités de monde (Y vers le haut).
 */
[[nodiscard]] constexpr double plateHeight(double plates) noexcept {
    return plates * kPlateHeight;
}

} // namespace tinytracks::railway
