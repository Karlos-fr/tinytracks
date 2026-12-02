/**
 * @file flat_normals.hpp
 * @brief Calcule des normales plates (une par triangle) pour les maillages qui n'en ont pas.
 *
 * Les GLB du matériel roulant, produits par trimesh, ne contiennent que les positions ; le rendu
 * plat d'avant P5.A s'en passait, l'éclairage stylisé non. Les triangles sont « dés-indexés »
 * (trois sommets propres par triangle) et reçoivent la normale de leur face, d'où des facettes
 * nettes cohérentes avec des pièces moulées. Correctif de chargement provisoire : l'export des
 * normales par les générateurs de art/ sera traité séparément. Calcul pur, sans Raylib.
 */
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/** @brief Triangles indépendants : trois sommets par triangle, chacun avec sa normale. */
struct FlatTriangles {
    /** @brief Positions XYZ, neuf valeurs par triangle, dans l'unité du maillage source. */
    std::vector<float> positions;
    /** @brief Normales unitaires XYZ, identiques pour les trois sommets d'un triangle. */
    std::vector<float> normals;
};

/**
 * @brief Construit des triangles à normales plates à partir d'un maillage indexé ou non.
 *
 * L'orientation suit l'ordre des sommets (sens trigonométrique = face avant, comme glTF). Un
 * triangle dégénéré reçoit la normale +Y pour rester éclairé sans valeur non finie.
 * @param positions Positions XYZ du maillage source (taille multiple de 3).
 * @param indices Indices des triangles (taille multiple de 3), ou vide si non indexé.
 * @return Triangles dés-indexés, ou absence si les tailles ou un indice sont invalides.
 */
[[nodiscard]] std::optional<FlatTriangles>
buildFlatTriangles(std::span<const float> positions, std::span<const std::uint16_t> indices);

} // namespace tinytracks::rendering
