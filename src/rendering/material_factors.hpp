/**
 * @file material_factors.hpp
 * @brief Relit les facteurs de matière glTF (métal, rugosité, émissif) ignorés par Raylib 6.
 *
 * Raylib 6 ne lit metallicFactor, roughnessFactor et emissiveFactor que si le matériau possède
 * la texture correspondante ; nos GLB n'ont que des facteurs. Ce module, sans Raylib, les lit
 * dans le JSON du GLB déjà extrait par le chargeur, avec les valeurs par défaut de glTF 2.0.
 */
#pragma once

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <optional>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Facteurs d'une matière glTF utiles au rendu « jouet ». */
struct MaterialFactors {
    /** @brief metallicFactor dans [0, 1] ; 1 par défaut selon glTF 2.0. */
    float metallic{1.0F};
    /** @brief roughnessFactor dans [0, 1] ; 1 par défaut selon glTF 2.0. */
    float roughness{1.0F};
    /** @brief emissiveFactor RVB dans [0, 1] ; noir par défaut. */
    std::array<float, 3> emissive{};
};

/**
 * @brief Lit les facteurs de toutes les matières d'un document glTF, dans leur ordre.
 * @param document Objet JSON du GLB ; la clé materials est facultative.
 * @return Un élément par matière glTF, ou absence si une valeur est invalide (non numérique,
 *         non finie ou hors de [0, 1]).
 */
[[nodiscard]] std::optional<std::vector<MaterialFactors>>
readMaterialFactors(const nlohmann::json &document);

} // namespace tinytracks::rendering
