/**
 * @file palette_mesh.cpp
 * @brief Implémente la fusion des primitives d'un modèle en maillages palette (N1.2).
 */
#include "rendering/palette_mesh.hpp"

#include <algorithm>
#include <cmath>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Fusionne des primitives en maillages palette d'au plus maxVertices sommets chacun.
 * @param primitives Primitives du modèle, dans l'ordre de dessin.
 * @param maxVertices Nombre maximal de sommets par maillage (au plus kPaletteMaxVertices).
 * @return Maillages fusionnés, ou absence si la fusion est impossible.
 */
std::optional<std::vector<PaletteChunk>>
buildPaletteChunks(std::span<const PalettePrimitive> primitives, std::size_t maxVertices) {
    maxVertices = std::min(maxVertices, kPaletteMaxVertices);
    if (primitives.empty() || maxVertices < 3) {
        return std::nullopt;
    }
    std::vector<PaletteChunk> chunks;
    for (const auto &primitive : primitives) {
        const std::size_t count = primitive.positions.size() / 3;
        if (count == 0 || primitive.positions.size() % 3 != 0 ||
            primitive.normals.size() != primitive.positions.size() || count > maxVertices) {
            return std::nullopt;
        }
        if (primitive.indices.empty() ? count % 3 != 0 : primitive.indices.size() % 3 != 0) {
            return std::nullopt;
        }
        if (std::ranges::any_of(primitive.indices,
                                [count](std::uint16_t index) { return index >= count; })) {
            return std::nullopt;
        }
        if (chunks.empty() || chunks.back().positions.size() / 3 + count > maxVertices) {
            chunks.emplace_back();
        }
        auto &chunk = chunks.back();
        const auto base = static_cast<std::uint16_t>(chunk.positions.size() / 3);
        chunk.positions.insert(chunk.positions.end(), primitive.positions.begin(),
                               primitive.positions.end());
        chunk.normals.insert(chunk.normals.end(), primitive.normals.begin(),
                             primitive.normals.end());
        const auto &material = primitive.material;
        for (std::size_t vertex = 0; vertex < count; ++vertex) {
            chunk.colors.insert(chunk.colors.end(), material.color.begin(), material.color.end());
            chunk.materials.push_back(material.metallic);
            chunk.materials.push_back(material.roughness);
            chunk.emissive.insert(chunk.emissive.end(), material.emissive.begin(),
                                  material.emissive.end());
            chunk.emissive.push_back(0.0F);
        }
        if (primitive.indices.empty()) {
            for (std::size_t vertex = 0; vertex < count; ++vertex) {
                chunk.indices.push_back(static_cast<std::uint16_t>(base + vertex));
            }
        } else {
            for (const auto index : primitive.indices) {
                chunk.indices.push_back(static_cast<std::uint16_t>(base + index));
            }
        }
    }
    return chunks;
}

/**
 * @brief Reproduit en flottants simple précision le calcul de toy.fs qui teinte la palette.
 * @param base Composante de base normalisée (k / 255).
 * @param tint Composante de teinte normalisée (k / 255).
 * @return Composante teintée normalisée.
 */
float paletteTintChannel(float base, float tint) noexcept {
    // Même suite d'opérations que paletteTint() dans toy.fs : retour aux entiers 8 bits, produit
    // exact (au plus 65025), division entière tronquée par 255 décalée d'un demi pour rester
    // exacte sur les multiples de 255.
    const float b = std::floor(base * 255.0F + 0.5F);
    const float t = std::floor(tint * 255.0F + 0.5F);
    return std::floor((b * t + 0.5F) / 255.0F) / 255.0F;
}

} // namespace tinytracks::rendering
