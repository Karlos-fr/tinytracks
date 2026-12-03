/**
 * @file traffic_light.hpp
 * @brief Déclare le cycle des feux tricolores des carrefours (P8.A2) : couleur allumée de chaque
 *        axe de circulation à un instant donné, sans dépendance au rendu.
 */
#pragma once

#include <cstdint>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/** @brief Couleur allumée d'un feu tricolore, dans l'ordre des lampes du haut vers le bas. */
enum class TrafficColor : std::uint8_t {
    /** @brief Rouge : arrêt. */
    Red,
    /** @brief Orange : fin du vert, arrêt si possible. */
    Amber,
    /** @brief Vert : passage. */
    Green,
};

/** @brief Durée du vert de chaque axe, en secondes. */
inline constexpr double kTrafficGreenSeconds{6.0};
/** @brief Durée de l'orange qui suit chaque vert, en secondes. */
inline constexpr double kTrafficAmberSeconds{3.0};
/** @brief Durée pendant laquelle les deux axes sont au rouge, à chaque changement d'axe. */
inline constexpr double kTrafficClearanceSeconds{1.0};
/**
 * @brief Durée d'un cycle complet : vert, orange et rouge de dégagement de l'axe 0, puis de
 *        l'axe 1, en secondes.
 */
inline constexpr double kTrafficCycleSeconds{
    2.0 * (kTrafficGreenSeconds + kTrafficAmberSeconds + kTrafficClearanceSeconds)};

/**
 * @brief Donne la couleur allumée d'un axe de carrefour à un instant du cycle. L'axe 0 a le vert
 *        au début du cycle, l'axe 1 une demi-période plus tard ; jamais les deux à la fois.
 * @param axis Axe de circulation, 0 (entry et exit) ou 1 (west et east) ; un autre axe reste au
 *        rouge.
 * @param seconds Temps d'animation, en secondes ; une valeur non finie donne le rouge.
 * @return Couleur allumée du feu de cet axe.
 */
[[nodiscard]] TrafficColor trafficLightColor(unsigned axis, double seconds) noexcept;

} // namespace tinytracks::world
