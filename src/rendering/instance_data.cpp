/**
 * @file instance_data.cpp
 * @brief Implémente l'emballage des données d'instance du dessin instancié (N1.3).
 */
#include "rendering/instance_data.hpp"

namespace {

/**
 * @brief Indique si la quatrième ligne d'une matrice en colonnes vaut exactement (0, 0, 0, 1).
 * @param matrix Matrice en colonnes.
 * @return Vrai pour une matrice affine ou une projection orthographique composée.
 */
bool affineRow(const tinytracks::rendering::ColumnMatrix &matrix) noexcept {
    return matrix[3] == 0.0F && matrix[7] == 0.0F && matrix[11] == 0.0F && matrix[15] == 1.0F;
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Emballe une instance.
 * @param mvp Matrice modèle × vue × projection, en colonnes.
 * @param model Matrice du modèle, en colonnes.
 * @param normal Matrice des normales, en colonnes.
 * @param tint Teinte RVBA normalisée.
 * @return Données de l'instance, ou absence si une quatrième ligne n'est pas (0, 0, 0, 1).
 */
std::optional<InstanceData> packInstance(const ColumnMatrix &mvp, const ColumnMatrix &model,
                                         const ColumnMatrix &normal,
                                         const std::array<float, 4> &tint) noexcept {
    if (!affineRow(mvp) || !affineRow(model)) {
        return std::nullopt;
    }
    // Bloc 3 × 3 des normales, colonne I ligne J à l'indice I × 4 + J.
    const auto n = [&normal](std::size_t column, std::size_t row) {
        return normal[column * 4 + row];
    };
    const std::array<float, 4> normalSpare{n(0, 0), n(0, 1), n(0, 2), n(1, 0)};
    InstanceData data{};
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            data[column * 4 + row] = mvp[column * 4 + row];
            data[16 + column * 4 + row] = model[column * 4 + row];
        }
        data[column * 4 + 3] = normalSpare[column];
        data[16 + column * 4 + 3] = tint[column];
    }
    data[32] = n(1, 1);
    data[33] = n(1, 2);
    data[34] = n(2, 0);
    data[35] = n(2, 1);
    data[36] = n(2, 2);
    return data;
}

} // namespace tinytracks::rendering
