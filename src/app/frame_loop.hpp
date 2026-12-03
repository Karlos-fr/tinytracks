/**
 * @file frame_loop.hpp
 * @brief Gère les états de vie de l'application et son horloge fixe.
 */
#pragma once

#include "core/frame_clock.hpp"

#include <cstdint>
#include <optional>

/**
 * @brief Orchestration de l'application.
 */
namespace tinytracks::app {

/**
 * @brief État observable de la boucle applicative.
 */
enum class AppState : std::uint8_t {
    /** @brief Application non initialisée ou arrêtée. */
    Stopped,
    /** @brief Simulation et rendu autorisés. */
    Running,
    /** @brief Simulation suspendue. */
    Paused,
};

/**
 * @brief Automate portable utilisé par les points d'entrée natifs et Web.
 */
class FrameLoop {
public:
    /**
     * @brief Démarre une nouvelle session depuis l'état arrêté.
     * @param none Aucun paramètre.
     * @return Vrai si la transition est autorisée.
     */
    bool init() noexcept {
        if (state_ != AppState::Stopped) {
            return false;
        }
        clock_.reset();
        skipDelta_ = false;
        state_ = AppState::Running;
        return true;
    }

    /**
     * @brief Calcule le travail d'une image uniquement en cours d'exécution.
     * @param seconds Temps réel écoulé depuis l'image précédente.
     * @return Lot de simulation ou aucune valeur si la boucle est arrêtée ou suspendue.
     */
    [[nodiscard]] std::optional<core::FrameBatch> frame(double seconds) noexcept {
        if (state_ != AppState::Running) {
            return std::nullopt;
        }
        if (skipDelta_) {
            skipDelta_ = false;
            seconds = 0.0;
        }
        return clock_.advance(seconds);
    }

    /**
     * @brief Suspend la simulation sans conserver une dette temporelle.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void pause() noexcept {
        if (state_ == AppState::Running) {
            clock_.reset();
            state_ = AppState::Paused;
        }
    }

    /**
     * @brief Reprend la simulation et ignore le premier delta après suspension.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void resume() noexcept {
        if (state_ == AppState::Paused) {
            clock_.reset();
            skipDelta_ = true;
            state_ = AppState::Running;
        }
    }

    /**
     * @brief Arrête la session, y compris si elle est suspendue.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void shutdown() noexcept {
        clock_.reset();
        skipDelta_ = false;
        state_ = AppState::Stopped;
    }

    /**
     * @brief Consulte l'état courant sans modifier l'horloge.
     * @param none Aucun paramètre.
     * @return État de la boucle.
     */
    [[nodiscard]] AppState state() const noexcept {
        return state_;
    }

private:
    /** @brief Horloge à pas fixe qui découpe le temps réel en pas de simulation et interpolation. */
    core::FrameClock clock_{};
    /** @brief État de vie courant : arrêtée, en cours ou suspendue. */
    AppState state_{AppState::Stopped};
    /** @brief Premier delta de reprise à ignorer. */
    bool skipDelta_{};
};

} // namespace tinytracks::app
