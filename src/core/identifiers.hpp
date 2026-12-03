/**
 * @file identifiers.hpp
 * @brief Identifiants logiques stables des instances et des types du monde.
 */
#pragma once

#include <compare>
#include <cstdint>
#include <string>
#include <string_view>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/** @brief Identifiant d'une instance, zéro réservé aux références invalides. */
struct InstanceId {
    /** @brief Valeur persistante, indépendante d'un indice de conteneur. */
    std::uint64_t value{};

    /**
     * @brief Compare deux identifiants sans conversion flottante.
     * @param other Identifiant comparé.
     * @return Ordre total des valeurs numériques.
     */
    auto operator<=>(const InstanceId &other) const noexcept = default;

    /**
     * @brief Vérifie que l'identifiant ne correspond pas à la valeur réservée.
     * @param none Aucun paramètre.
     * @return Vrai si l'identifiant est utilisable.
     */
    [[nodiscard]] bool valid() const noexcept {
        return value != 0;
    }
};

/** @brief Identifiant de type stable dans le catalogue, distinct d'une instance. */
struct TypeId {
    /** @brief Clé ASCII hiérarchique, par exemple rail.straight. */
    std::string value;

    /**
     * @brief Vérifie le format et la taille de l'identifiant.
     * @param none Aucun paramètre.
     * @return Vrai pour une clé de 1 à 96 octets aux segments non vides.
     */
    [[nodiscard]] bool valid() const noexcept {
        if (value.empty() || value.size() > 96) {
            return false;
        }
        bool segmentStart = true;
        for (const char c : value) {
            const bool letter = c >= 'a' && c <= 'z';
            if (segmentStart && !letter) {
                return false;
            }
            if (c == '.') {
                segmentStart = true;
            } else if (letter || (c >= '0' && c <= '9') || c == '_') {
                segmentStart = false;
            } else {
                return false;
            }
        }
        return !segmentStart;
    }
};

} // namespace tinytracks::core
