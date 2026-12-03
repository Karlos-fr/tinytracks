/**
 * @file flat_normals.cpp
 * @brief Dés-indexe les triangles et leur attribue la normale de leur face.
 */
#include "rendering/flat_normals.hpp"

#include <array>
#include <cmath>
#include <cstddef>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Construit des triangles à normales plates à partir d'un maillage indexé ou non.
 * @param positions Positions XYZ du maillage source (taille multiple de 3).
 * @param indices Indices des triangles (taille multiple de 3), ou vide si non indexé.
 * @return Triangles dés-indexés, ou absence si les tailles ou un indice sont invalides.
 */
std::optional<FlatTriangles> buildFlatTriangles(std::span<const float> positions,
                                                std::span<const std::uint16_t> indices) {
    if (positions.empty() || positions.size() % 3 != 0) {
        return std::nullopt;
    }
    const std::size_t vertexCount = positions.size() / 3;
    const bool indexed = !indices.empty();
    const std::size_t cornerCount = indexed ? indices.size() : vertexCount;
    if (cornerCount % 3 != 0 || cornerCount == 0) {
        return std::nullopt;
    }
    FlatTriangles result;
    result.positions.reserve(cornerCount * 3);
    result.normals.reserve(cornerCount * 3);
    for (std::size_t first = 0; first < cornerCount; first += 3) {
        std::array<std::array<float, 3>, 3> corner{};
        for (std::size_t k = 0; k < 3; ++k) {
            const std::size_t vertex = indexed ? indices[first + k] : first + k;
            if (vertex >= vertexCount) {
                return std::nullopt;
            }
            for (std::size_t axis = 0; axis < 3; ++axis) {
                corner[k][axis] = positions[vertex * 3 + axis];
            }
        }
        const std::array<double, 3> edgeA{corner[1][0] - corner[0][0], corner[1][1] - corner[0][1],
                                          corner[1][2] - corner[0][2]};
        const std::array<double, 3> edgeB{corner[2][0] - corner[0][0], corner[2][1] - corner[0][1],
                                          corner[2][2] - corner[0][2]};
        std::array<double, 3> normal{edgeA[1] * edgeB[2] - edgeA[2] * edgeB[1],
                                     edgeA[2] * edgeB[0] - edgeA[0] * edgeB[2],
                                     edgeA[0] * edgeB[1] - edgeA[1] * edgeB[0]};
        const double length =
            std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (std::isfinite(length) && length > 1e-12) {
            for (auto &component : normal) {
                component /= length;
            }
        } else {
            normal = {0.0, 1.0, 0.0};
        }
        for (std::size_t k = 0; k < 3; ++k) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                result.positions.push_back(corner[k][axis]);
                result.normals.push_back(static_cast<float>(normal[axis]));
            }
        }
    }
    return result;
}

} // namespace tinytracks::rendering
