/**
 * @file tween.hpp
 * @brief Utilitaires d'animation de l'interface : ressort amorti, easeOutBack et fondu linéaire.
 */
#pragma once

#include <algorithm>
#include <cmath>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Valeur animée par un ressort amorti et sa vitesse instantanée. */
struct SpringState {
    /** @brief Valeur courante, dans l'unité de la grandeur animée. */
    double value{};
    /** @brief Vitesse courante, en unités par seconde. */
    double velocity{};
};

/** @brief Pas d'intégration maximal du ressort, en secondes, garant de la stabilité. */
inline constexpr double kSpringSubstep{1.0 / 240.0};

/** @brief Durée maximale d'une image prise en compte par les animations, en secondes. */
inline constexpr double kMaxAnimationStep{0.1};

/**
 * @brief Fait avancer un ressort amorti vers sa cible par Euler semi-implicite sous-échantillonné.
 *
 * Les images très longues sont tronquées à kMaxAnimationStep pour qu'une suspension ne projette
 * pas le widget au loin ; les valeurs non finies sont ignorées.
 * @param state Ressort à faire avancer, modifié sur place.
 * @param target Valeur d'équilibre visée.
 * @param stiffness Raideur strictement positive, en s^-2.
 * @param damping Amortissement positif ou nul, en s^-1.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Aucun (void).
 */
inline void advanceSpring(SpringState &state, double target, double stiffness, double damping,
                          double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0 || !std::isfinite(target) ||
        !std::isfinite(stiffness) || !std::isfinite(damping) || stiffness <= 0.0 || damping < 0.0) {
        return;
    }
    double remaining = std::min(seconds, kMaxAnimationStep);
    while (remaining > 0.0) {
        const double step = std::min(remaining, kSpringSubstep);
        const double acceleration = stiffness * (target - state.value) - damping * state.velocity;
        state.velocity += acceleration * step;
        state.value += state.velocity * step;
        remaining -= step;
    }
}

/**
 * @brief Indique si un ressort est au repos sur sa cible.
 * @param state Ressort à examiner.
 * @param target Valeur d'équilibre visée.
 * @param tolerance Écart maximal toléré sur la valeur et la vitesse.
 * @return Vrai si la valeur et la vitesse sont proches de l'équilibre.
 */
[[nodiscard]] inline bool isSpringSettled(const SpringState &state, double target,
                                          double tolerance) noexcept {
    return std::abs(state.value - target) <= tolerance && std::abs(state.velocity) <= tolerance;
}

/**
 * @brief Courbe « easeOutBack » : arrive vite, dépasse légèrement puis revient à 1.
 * @param progress Avancement normalisé, borné à [0, 1].
 * @return Valeur interpolée, 0 au départ et 1 à l'arrivée, dépassant 1 d'environ 10 %.
 */
[[nodiscard]] inline double easeOutBack(double progress) noexcept {
    constexpr double kOvershoot = 1.70158;
    constexpr double kCubic = kOvershoot + 1.0;
    const double t = std::clamp(std::isfinite(progress) ? progress : 0.0, 0.0, 1.0) - 1.0;
    return 1.0 + kCubic * t * t * t + kOvershoot * t * t;
}

/**
 * @brief Rapproche linéairement une valeur de sa cible, sans la dépasser (fondu linéaire).
 * @param value Valeur courante.
 * @param target Valeur visée.
 * @param duration Durée d'un parcours complet de 0 à 1, en secondes, strictement positive.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Nouvelle valeur, égale à la cible une fois atteinte.
 */
[[nodiscard]] inline double approachLinear(double value, double target, double duration,
                                           double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0 || !std::isfinite(duration) || duration <= 0.0) {
        return value;
    }
    const double step = std::min(seconds, kMaxAnimationStep) / duration;
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

} // namespace tinytracks::ui
