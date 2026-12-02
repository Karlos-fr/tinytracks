/**
 * @file simulation.hpp
 * @brief Déclare le point d'entrée de la simulation, avancée par pas de temps fixes.
 */
#pragma once

#include "core/frame_clock.hpp"
#include "core/identifiers.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"
#include "simulation/train.hpp"

#include <cstdint>
#include <optional>

/** @brief État logique du jeu avancé indépendamment du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Avance l'état logique du jeu d'un nombre entier de pas fixes.
 *
 * Seul endroit où le temps logique progresse : l'orchestrateur lui transmet le nombre de pas
 * calculé par l'horloge, jamais un delta réel. Elle possède la locomotive, retirée dès que sa
 * voie disparaît ; la session la repose.
 */
class Simulation {
public:
    /**
     * @brief Remet la simulation à son état initial, sans locomotive.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        ticks_ = 0;
        train_.reset();
    }

    /**
     * @brief Exécute un pas fixe de durée core::FrameClock::kStepSeconds.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Aucun (void).
     */
    void step(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
              const railway::RailNetwork &network) {
        ++ticks_;
        if (train_ && !train_->step(core::FrameClock::kStepSeconds, catalog, rails, network)) {
            train_.reset();
        }
    }

    /**
     * @brief Pose la locomotive à l'arrêt sur un rail.
     *
     * La locomotive précédente n'est remplacée qu'en cas de succès.
     * @param rail Instance qui porte l'arrière de la locomotive.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Vrai si la locomotive a été posée.
     */
    bool placeTrain(core::InstanceId rail, const railway::RailCatalog &catalog,
                    const railway::PlacedRailList &rails, const railway::RailNetwork &network) {
        auto placed = Train::placeOnRail(rail, catalog, rails, network);
        if (!placed) {
            return false;
        }
        train_ = *placed;
        return true;
    }

    /**
     * @brief Expose la locomotive, absente tant qu'elle n'est pas posée ou après son retrait.
     * @param none Aucun paramètre.
     * @return Locomotive en lecture seule, ou absence.
     */
    [[nodiscard]] const std::optional<Train> &train() const noexcept {
        return train_;
    }

    /**
     * @brief Transmet la commande accélérer à la locomotive, si elle existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void accelerateTrain() noexcept {
        if (train_) {
            train_->accelerate();
        }
    }

    /**
     * @brief Transmet la commande ralentir (puis marche arrière) à la locomotive, si elle existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void decelerateTrain() noexcept {
        if (train_) {
            train_->decelerate();
        }
    }

    /**
     * @brief Transmet la commande arrêter à la locomotive, si elle existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stopTrain() noexcept {
        if (train_) {
            train_->stop();
        }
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
    /** @brief Locomotive posée sur la voie, absente après un retrait. */
    std::optional<Train> train_;
};

} // namespace tinytracks::simulation
