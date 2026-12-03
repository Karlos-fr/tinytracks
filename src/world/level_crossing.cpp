/**
 * @file level_crossing.cpp
 * @brief Implémente l'automatisme des passages à niveau : alarme, lisses et feux clignotants.
 */
#include "world/level_crossing.hpp"

#include "core/math_utils.hpp"

#include <algorithm>
#include <cmath>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/**
 * @brief Indique si un élément du train est assez proche d'un passage à niveau.
 * @param centerX Abscisse monde du centre du passage à niveau.
 * @param centerZ Ordonnée monde (Z) du centre du passage à niveau.
 * @param vehicles Positions monde des éléments du train.
 * @param radius Distance horizontale d'alarme, en unités.
 * @return Vrai si au moins un élément est à moins de radius du centre.
 */
bool trainNearCrossing(double centerX, double centerZ, std::span<const core::Vec3> vehicles,
                       double radius) noexcept {
    if (!std::isfinite(radius) || radius < 0.0) {
        return false;
    }
    return std::ranges::any_of(vehicles, [&](const core::Vec3 &vehicle) {
        return std::hypot(vehicle.x - centerX, vehicle.z - centerZ) < radius;
    });
}

/**
 * @brief Fait avancer la fermeture d'une barrière vers son état demandé.
 * @param closure Fermeture actuelle, de 0 (levée) à 1 (baissée).
 * @param alarm Vrai pour baisser la lisse, faux pour la lever.
 * @param seconds Durée écoulée, en secondes.
 * @return Nouvelle fermeture, bornée à [0, 1].
 */
double moveBarrier(double closure, bool alarm, double seconds) noexcept {
    const double current = core::clamp01(closure);
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return current;
    }
    const double step = seconds / kBarrierSeconds;
    return alarm ? std::min(1.0, current + step) : std::max(0.0, current - step);
}

/**
 * @brief Indique si un feu clignotant est allumé.
 * @param index Rang du feu dans la liste du catalogue.
 * @param seconds Temps d'animation, en secondes.
 * @param active Vrai pendant l'alarme ou tant qu'une lisse n'est pas levée.
 * @return Vrai si le feu est allumé à cet instant.
 */
bool warningLampLit(std::size_t index, double seconds, bool active) noexcept {
    if (!active || !std::isfinite(seconds)) {
        return false;
    }
    const auto phase = static_cast<long long>(std::floor(seconds / kWarningFlashSeconds));
    return static_cast<std::size_t>(((phase % 2) + 2) % 2) == index % 2;
}

} // namespace tinytracks::world
