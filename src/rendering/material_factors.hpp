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
#include <string_view>
#include <vector>

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/** @brief Facteurs d'une matière glTF utiles au rendu « jouet ». */
struct MaterialFactors {
    /** @brief metallicFactor dans [0, 1] ; 1 par défaut selon glTF 2.0. */
    float metallic{1.0F};
    /** @brief roughnessFactor dans [0, 1] ; 1 par défaut selon glTF 2.0. */
    float roughness{1.0F};
    /** @brief emissiveFactor RVB dans [0, 1] ; noir par défaut. */
    std::array<float, 3> emissive{};
    /**
     * @brief Vrai si les primitives de cette matière doivent recevoir des normales plates.
     *
     * Correctif provisoire : les traverses (tie) et coussinets (chair) des rails ont des
     * normales lissées par-dessus leurs arêtes, d'où des dégradés en diagonale sous
     * l'éclairage. La vraie correction sera faite dans les générateurs de art/.
     */
    bool facetedNormals{};
};

/**
 * @brief Indique si une matière doit être refacettée au chargement (correctif provisoire).
 * @param materialName Nom glTF de la matière.
 * @return Vrai pour les traverses et coussinets des rails.
 */
[[nodiscard]] bool needsFacetedNormals(std::string_view materialName) noexcept;

/**
 * @brief Lit les facteurs de toutes les matières d'un document glTF, dans leur ordre.
 * @param document Objet JSON du GLB ; la clé materials est facultative.
 * @return Un élément par matière glTF, ou absence si une valeur est invalide (non numérique,
 *         non finie ou hors de [0, 1]).
 */
[[nodiscard]] std::optional<std::vector<MaterialFactors>>
readMaterialFactors(const nlohmann::json &document);

} // namespace tinytracks::rendering
