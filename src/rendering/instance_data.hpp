/**
 * @file instance_data.hpp
 * @brief Emballe les données d'une instance pour le dessin instancié des maillages palette
 *        (N1.3) : matrice MVP, matrice du modèle, matrice des normales et teinte, en dix vec4.
 *        Calcul pur, sans Raylib.
 *
 * Les matrices sont celles que DrawMesh de Raylib calculerait pour un dessin isolé, recopiées
 * telles quelles : les sommets sont transformés par les mêmes flottants. La quatrième ligne de
 * la MVP (projection orthographique) et de la matrice du modèle (transformation affine) vaut
 * exactement (0, 0, 0, 1) ; elle n'est pas transmise et sa place porte la teinte et la matrice
 * des normales. Disposition, colonne par colonne (cK = colonne K, nIJ = normale colonne I,
 * ligne J) :
 *   v0..v3 = (mvp cK.xyz, n00 | n01 | n02 | n10)
 *   v4..v7 = (modèle cK.xyz, teinte r | g | b | a)
 *   v8 = (n11, n12, n20, n21), v9 = (n22, 0, 0, 0)
 */
#pragma once

#include <array>
#include <cstddef>
#include <optional>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Nombre de vec4 par instance. */
inline constexpr std::size_t kInstanceVectors{10};

/** @brief Nombre de flottants par instance. */
inline constexpr std::size_t kInstanceFloats{kInstanceVectors * 4};

/** @brief Première location d'attribut des instances dans toy.vs et depth.vs. */
inline constexpr unsigned kInstanceFirstLocation{6};

/** @brief Matrice 4 × 4 en colonnes (convention OpenGL et Raylib : m0..m3 = première colonne). */
using ColumnMatrix = std::array<float, 16>;

/** @brief Données d'une instance, prêtes à copier dans le tampon des instances. */
using InstanceData = std::array<float, kInstanceFloats>;

/**
 * @brief Emballe une instance.
 * @param mvp Matrice modèle × vue × projection, en colonnes.
 * @param model Matrice du modèle (repère du monde), en colonnes.
 * @param normal Matrice des normales (transposée de l'inverse du modèle), en colonnes ; seul le
 *        bloc 3 × 3 est transmis.
 * @param tint Teinte RVBA normalisée (octet / 255).
 * @return Données de l'instance, ou absence si la quatrième ligne de mvp ou du modèle n'est pas
 *         exactement (0, 0, 0, 1) : l'objet doit alors être dessiné seul.
 */
[[nodiscard]] std::optional<InstanceData> packInstance(const ColumnMatrix &mvp,
                                                       const ColumnMatrix &model,
                                                       const ColumnMatrix &normal,
                                                       const std::array<float, 4> &tint) noexcept;

} // namespace tinytracks::rendering
