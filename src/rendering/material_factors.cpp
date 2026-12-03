/**
 * @file material_factors.cpp
 * @brief Lit et valide les facteurs PBR uniformes des matières glTF.
 */
#include "rendering/material_factors.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstddef>
#include <string>

namespace {

/**
 * @brief Lit une valeur JSON numérique dans [0, 1].
 * @param value Valeur JSON à lire.
 * @return Valeur lue, ou absence si elle n'est pas numérique, pas finie ou hors de [0, 1].
 */
std::optional<float> unitValue(const nlohmann::json &value) {
    if (!value.is_number()) {
        return std::nullopt;
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < 0.0 || number > 1.0) {
        return std::nullopt;
    }
    return static_cast<float>(number);
}

/**
 * @brief Lit un facteur facultatif dans [0, 1].
 * @param owner Objet JSON qui peut contenir la clé.
 * @param key Nom de la propriété glTF.
 * @param fallback Valeur glTF par défaut si la clé est absente.
 * @return Valeur lue, ou absence si la propriété est invalide.
 */
std::optional<float> unitFactor(const nlohmann::json &owner, const char *key, float fallback) {
    if (!owner.contains(key)) {
        return fallback;
    }
    return unitValue(owner[key]);
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Lit les facteurs de toutes les matières d'un document glTF, dans leur ordre.
 * @param document Objet JSON du GLB ; la clé materials est facultative.
 * @return Un élément par matière glTF, ou absence si une valeur est invalide.
 */
std::optional<std::vector<MaterialFactors>> readMaterialFactors(const nlohmann::json &document) {
    std::vector<MaterialFactors> result;
    if (!document.is_object()) {
        return std::nullopt;
    }
    if (!document.contains("materials")) {
        return result;
    }
    const auto &materials = document["materials"];
    if (!materials.is_array()) {
        return std::nullopt;
    }
    result.reserve(materials.size());
    for (const auto &material : materials) {
        if (!material.is_object()) {
            return std::nullopt;
        }
        MaterialFactors factors;
        if (material.contains("pbrMetallicRoughness")) {
            const auto &pbr = material["pbrMetallicRoughness"];
            if (!pbr.is_object()) {
                return std::nullopt;
            }
            const auto metallic = unitFactor(pbr, "metallicFactor", 1.0F);
            const auto roughness = unitFactor(pbr, "roughnessFactor", 1.0F);
            if (!metallic || !roughness) {
                return std::nullopt;
            }
            factors.metallic = *metallic;
            factors.roughness = *roughness;
        }
        if (material.contains("emissiveFactor")) {
            const auto &emissive = material["emissiveFactor"];
            if (!emissive.is_array() || emissive.size() != factors.emissive.size()) {
                return std::nullopt;
            }
            for (std::size_t channel = 0; channel < factors.emissive.size(); ++channel) {
                const auto value = unitValue(emissive[channel]);
                if (!value) {
                    return std::nullopt;
                }
                factors.emissive[channel] = *value;
            }
        }
        if (material.contains("name") && !material["name"].is_string()) {
            return std::nullopt;
        }
        result.push_back(factors);
    }
    return result;
}

} // namespace tinytracks::rendering
