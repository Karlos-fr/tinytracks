/**
 * @file traffic_light.cpp
 * @brief Implémente le cycle des feux tricolores des carrefours.
 */
#include "world/traffic_light.hpp"

#include <cmath>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/**
 * @brief Donne la couleur allumée d'un axe de carrefour à un instant du cycle.
 * @param axis Axe de circulation, 0 ou 1 ; un autre axe reste au rouge.
 * @param seconds Temps d'animation, en secondes ; une valeur non finie donne le rouge.
 * @return Couleur allumée du feu de cet axe.
 */
TrafficColor trafficLightColor(unsigned axis, double seconds) noexcept {
    if (axis > 1 || !std::isfinite(seconds)) {
        return TrafficColor::Red;
    }
    // Phase propre à l'axe : l'axe 1 suit l'axe 0 d'une demi-période.
    const double half = kTrafficCycleSeconds / 2.0;
    double phase = std::fmod(seconds - static_cast<double>(axis) * half, kTrafficCycleSeconds);
    if (phase < 0.0) {
        phase += kTrafficCycleSeconds;
    }
    if (phase < kTrafficGreenSeconds) {
        return TrafficColor::Green;
    }
    if (phase < kTrafficGreenSeconds + kTrafficAmberSeconds) {
        return TrafficColor::Amber;
    }
    return TrafficColor::Red;
}

} // namespace tinytracks::world
