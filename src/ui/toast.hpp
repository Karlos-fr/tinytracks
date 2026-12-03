/**
 * @file toast.hpp
 * @brief Déclare le message bref affiché en haut de l'écran : clé de traduction, durée et fondus.
 */
#pragma once

#include "ui/tween.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Durée d'affichage d'un message bref, fondus compris, en secondes. */
inline constexpr double kToastSeconds{4.5};
/** @brief Durée des fondus d'entrée et de sortie d'un message bref, en secondes. */
inline constexpr double kToastFadeSeconds{0.3};

/**
 * @brief Message bref traduit (échec de stockage, refus expliqué, effet de guirlande) qui
 *        apparaît en fondu puis s'efface seul ; un nouveau message remplace le précédent.
 */
class Toast {
public:
    /**
     * @brief Affiche un message pour kToastSeconds.
     * @param key Clé de traduction du message, de durée de vie statique.
     * @return Aucun (void).
     */
    void show(std::string_view key) noexcept {
        key_ = key;
        seconds_ = kToastSeconds;
    }

    /**
     * @brief Efface aussitôt le message en cours.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear() noexcept {
        key_ = {};
        seconds_ = 0.0;
    }

    /**
     * @brief Fait avancer l'affichage du message, avec le temps réel de l'image.
     * @param seconds Durée réelle de l'image, en secondes ; tronquée à kMaxAnimationStep.
     * @return Aucun (void).
     */
    void update(double seconds) noexcept {
        if (key_.empty()) {
            return;
        }
        if (std::isfinite(seconds) && seconds > 0.0) {
            seconds_ -= std::min(seconds, kMaxAnimationStep);
        }
        if (seconds_ <= 0.0) {
            clear();
        }
    }

    /**
     * @brief Donne la clé du message en cours.
     * @param none Aucun paramètre.
     * @return Clé de traduction, vide sans message.
     */
    [[nodiscard]] std::string_view key() const noexcept {
        return key_;
    }

    /**
     * @brief Calcule l'opacité du message, avec fondus d'entrée et de sortie.
     * @param none Aucun paramètre.
     * @return Opacité de 0 à 1, nulle sans message.
     */
    [[nodiscard]] double alpha() const noexcept {
        if (key_.empty()) {
            return 0.0;
        }
        const double elapsed = kToastSeconds - seconds_;
        return std::clamp(std::min(elapsed, seconds_) / kToastFadeSeconds, 0.0, 1.0);
    }

private:
    /** @brief Clé de traduction du message en cours, vide sans message. */
    std::string_view key_;
    /** @brief Temps d'affichage restant, en secondes. */
    double seconds_{};
};

} // namespace tinytracks::ui
