/**
 * @file math_utils.hpp
 * @brief Petites fonctions numériques partagées : bornage dans [0, 1], courbe smoothstep et
 *        hachage déterministe SplitMix64.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/**
 * @brief Borne une proportion dans [0, 1] en neutralisant les valeurs non finies.
 * @param value Proportion quelconque, éventuellement NaN ou infinie.
 * @return Valeur bornée à [0, 1], ou 0 si value n'est pas finie.
 */
[[nodiscard]] inline double clamp01(double value) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0;
}

/**
 * @brief Courbe douce de 0 à 1 (smoothstep), de dérivée nulle aux deux extrémités.
 * @param t Avancement, borné à [0, 1] avant le calcul.
 * @return Avancement adouci, dans [0, 1].
 */
[[nodiscard]] inline double smoothstep(double t) noexcept {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/**
 * @brief Mélange un entier en un autre bien réparti (finaliseur SplitMix64).
 * @param value Entier à mélanger.
 * @return Entier pseudo-aléatoire, identique pour une même entrée sur toutes les plateformes.
 */
[[nodiscard]] constexpr std::uint64_t splitMix64(std::uint64_t value) noexcept {
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31U);
}

/**
 * @brief Hache un entier en un réel déterministe de [0, 1), à partir de splitMix64.
 * @param value Entier à hacher (identifiant, graine, rang).
 * @return Réel pseudo-aléatoire de [0, 1), sur 53 bits de mantisse.
 */
[[nodiscard]] constexpr double hash01(std::uint64_t value) noexcept {
    return static_cast<double>(splitMix64(value) >> 11U) / 9007199254740992.0;
}

} // namespace tinytracks::core
