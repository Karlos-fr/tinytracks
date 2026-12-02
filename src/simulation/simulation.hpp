/**
 * @file simulation.hpp
 * @brief Déclare le point d'entrée de la simulation, avancée par pas de temps fixes.
 */
#pragma once

#include "core/frame_clock.hpp"

#include <cstdint>

/** @brief État logique du jeu avancé indépendamment du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Avance l'état logique du jeu d'un nombre entier de pas fixes.
 *
 * Seul endroit où le temps logique progresse : l'orchestrateur lui transmet le nombre de pas
 * calculé par l'horloge, jamais un delta réel. Les trains s'y ajouteront en phase 4.
 */
class Simulation {
public:
    /**
     * @brief Remet la simulation à son état initial.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        ticks_ = 0;
    }

    /**
     * @brief Exécute un pas fixe de durée core::FrameClock::kStepSeconds.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void step() noexcept {
        ++ticks_;
    }

    /**
     * @brief Retourne le nombre de pas exécutés depuis la dernière remise à zéro.
     * @param none Aucun paramètre.
     * @return Nombre de pas fixes.
     */
    [[nodiscard]] std::uint64_t ticks() const noexcept {
        return ticks_;
    }

private:
    /** @brief Nombre de pas fixes exécutés. */
    std::uint64_t ticks_{};
};

} // namespace tinytracks::simulation
