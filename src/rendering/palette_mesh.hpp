/**
 * @file palette_mesh.hpp
 * @brief Fusionne les primitives d'un modèle multicolore en quelques maillages « palette » dont
 *        chaque sommet porte la matière de sa primitive (N1.2) : couleur de base, métal,
 *        rugosité et émissif. Le modèle se dessine alors en un seul envoi au lieu d'un par
 *        primitive, avec le même ordre de triangles. Calcul pur, sans Raylib.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Nombre maximal de sommets d'un maillage palette, imposé par les indices sur 16 bits. */
inline constexpr std::size_t kPaletteMaxVertices{65535};

/** @brief Matière d'une primitive, telle que lue par le rendu « jouet ». */
struct PaletteMaterial {
    /** @brief Couleur de base RVBA sur 8 bits (baseColorFactor du GLB). */
    std::array<std::uint8_t, 4> color{255, 255, 255, 255};
    /** @brief Métal, de 0 à 1. */
    float metallic{};
    /** @brief Rugosité, de 0 à 1. */
    float roughness{1.0F};
    /** @brief Émissif RVB, de 0 à 1. */
    std::array<float, 3> emissive{};
};

/** @brief Primitive source, vue sans copie dans les tableaux du modèle chargé. */
struct PalettePrimitive {
    /** @brief Positions XYZ (taille multiple de 3), dans le repère du modèle. */
    std::span<const float> positions;
    /** @brief Normales XYZ, autant que de positions. */
    std::span<const float> normals;
    /** @brief Indices des triangles (taille multiple de 3), ou vide si non indexée. */
    std::span<const std::uint16_t> indices;
    /** @brief Matière de la primitive. */
    PaletteMaterial material;
};

/** @brief Maillage palette : primitives concaténées dans leur ordre, matière par sommet. */
struct PaletteChunk {
    /** @brief Positions XYZ. */
    std::vector<float> positions;
    /** @brief Normales XYZ. */
    std::vector<float> normals;
    /** @brief Couleur de base RVBA de chaque sommet (attribut couleur normalisé). */
    std::vector<std::uint8_t> colors;
    /** @brief Métal et rugosité de chaque sommet (second jeu de coordonnées de texture). */
    std::vector<float> materials;
    /** @brief Émissif RVB et zéro de chaque sommet (attribut tangente, quatre valeurs). */
    std::vector<float> emissive;
    /** @brief Indices des triangles, décalés dans le maillage fusionné. */
    std::vector<std::uint16_t> indices;
};

/**
 * @brief Fusionne des primitives en maillages palette d'au plus maxVertices sommets chacun.
 *
 * L'ordre des primitives et de leurs triangles est conservé : dessiner les maillages dans
 * l'ordre produit les mêmes fragments, dans le même ordre, que les primitives une à une. Une
 * primitive non indexée reçoit des indices consécutifs. Une primitive n'est jamais coupée entre
 * deux maillages.
 * @param primitives Primitives du modèle, dans l'ordre de dessin.
 * @param maxVertices Nombre maximal de sommets par maillage (au plus kPaletteMaxVertices).
 * @return Maillages fusionnés, ou absence si une taille, un indice ou une primitive trop grande
 *         empêche la fusion (le modèle reste alors dessiné primitive par primitive).
 */
[[nodiscard]] std::optional<std::vector<PaletteChunk>>
buildPaletteChunks(std::span<const PalettePrimitive> primitives,
                   std::size_t maxVertices = kPaletteMaxVertices);

/**
 * @brief Reproduit en flottants simple précision le calcul de toy.fs qui applique une teinte à
 *        la couleur de palette : même résultat que le produit entier tronqué de DrawModelEx
 *        (base × teinte / 255), à l'arrondi de la division finale près.
 * @param base Composante de base normalisée (k / 255).
 * @param tint Composante de teinte normalisée (k / 255).
 * @return Composante teintée normalisée.
 */
[[nodiscard]] float paletteTintChannel(float base, float tint) noexcept;

} // namespace tinytracks::rendering
