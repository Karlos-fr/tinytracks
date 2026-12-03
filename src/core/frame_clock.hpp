/**
 * @file frame_clock.hpp
 * @brief Horloge de simulation à pas fixe, indépendante du rendu.
 */
#pragma once

#include <algorithm>
#include <cmath>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/**
 * @brief Travail de simulation à effectuer pendant une image.
 */
struct FrameBatch {
    /** @brief Nombre de pas fixes à exécuter. */
    int steps{};
    /** @brief Interpolation restante dans l'intervalle [0, 1[. */
    double interpolation{};
    /** @brief Indique un delta invalide ou du temps abandonné. */
    bool discarded{};
};

/**
 * @brief Accumule le temps réel et borne le rattrapage de simulation.
 */
class FrameClock {
public:
    /** @brief Durée d'un pas de simulation en secondes. */
    static constexpr double kStepSeconds = 1.0 / 60.0;
    /** @brief Delta maximal accepté par image, en secondes. */
    static constexpr double kMaxDeltaSeconds = 0.25;
    /** @brief Nombre maximal de pas par image. */
    static constexpr int kMaxSteps = 8;

    /**
     * @brief Consomme un delta sans accumuler de dette de rattrapage excessive.
     * @param seconds Durée réelle en secondes.
     * @return Nombre de pas, interpolation et indication de rejet.
     */
    [[nodiscard]] FrameBatch advance(double seconds) noexcept {
        if (!std::isfinite(seconds) || seconds < 0.0) {
            return {0, accumulator_ / kStepSeconds, true};
        }
        accumulator_ += std::min(seconds, kMaxDeltaSeconds);
        const int available = static_cast<int>(std::floor(accumulator_ / kStepSeconds));
        accumulator_ = std::clamp(accumulator_ - available * kStepSeconds, 0.0,
                                  std::nextafter(kStepSeconds, 0.0));
        return {std::min(available, kMaxSteps), accumulator_ / kStepSeconds,
                seconds > kMaxDeltaSeconds || available > kMaxSteps};
    }

    /**
     * @brief Supprime le temps restant, notamment pendant une suspension.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        accumulator_ = 0.0;
    }

private:
    /** @brief Fraction de pas non encore consommée, en secondes. */
    double accumulator_{};
};

} // namespace tinytracks::core
