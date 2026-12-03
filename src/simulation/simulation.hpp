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
#include "railway/turnout_board.hpp"
#include "simulation/train.hpp"

#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <utility>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Avance l'état logique du jeu d'un nombre entier de pas fixes.
 *
 * L'orchestrateur lui transmet le nombre de pas calculé par l'horloge, jamais un delta réel ; à
 * chacun de ces pas fixes, la session fait aussi avancer la météo et les voitures
 * (GameSession::stepWorld). Elle possède le train, retiré dès que sa voie disparaît ; la session
 * le repose. Elle possède aussi les positions des aiguillages, dont
 * les transitions avancent au même pas ; seul le joueur les commande : un train pris en talon par
 * la branche non commandée passe par sa branche sans modifier l'aiguillage.
 */
class Simulation {
public:
    /**
     * @brief Remet la simulation à son état initial, sans train ni aiguillage.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        ticks_ = 0;
        train_.reset();
        turnouts_.clear();
    }

    /**
     * @brief Remplace l'état par celui d'un circuit chargé : aiguillages au repos sur leur
     *        position et train à l'arrêt (P7.A).
     * @param turnouts Positions des aiguillages hors voie directe, par instance.
     * @param train Train reconstruit et validé, ou absence.
     * @return Aucun (void).
     */
    void restore(std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
                 std::optional<Train> train) {
        reset();
        for (const auto &[rail, position] : turnouts) {
            turnouts_.restore(rail, position);
        }
        train_ = std::move(train);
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
        turnouts_.retain(rails);
        turnouts_.advance(core::FrameClock::kStepSeconds);
        if (train_ &&
            !train_->step(core::FrameClock::kStepSeconds, catalog, rails, network, &turnouts_)) {
            train_.reset();
        }
    }

    /**
     * @brief Bascule un aiguillage à la demande du joueur, sauf sous le train ou en transition.
     *
     * L'aiguillage est réputé occupé s'il porte une partie du train (tampons et bogies compris),
     * s'il est à moins de kTurnoutClearance d'un tampon, ou si l'extrémité qui mène pourrait
     * l'atteindre avant la fin de la transition des lames.
     * @param rail Instance visée.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Nouvelle position commandée, ou motif typé du refus sans aucun effet.
     */
    [[nodiscard]] std::expected<railway::TurnoutPosition, railway::TurnoutSwitchError>
    toggleTurnout(core::InstanceId rail, const railway::RailCatalog &catalog,
                  const railway::PlacedRailList &rails, const railway::RailNetwork &network) {
        std::vector<core::InstanceId> occupied;
        if (train_) {
            const double speed = train_->speed();
            const double reach = std::abs(speed) * railway::kTurnoutTransitionSeconds;
            const double ahead = kTurnoutClearance + (speed > 0.0 ? reach : 0.0);
            const double behind = kTurnoutClearance + (speed < 0.0 ? reach : 0.0);
            occupied = train_->occupiedRails(catalog, rails, network, &turnouts_, behind, ahead);
        }
        return turnouts_.toggle(rail, catalog, rails, occupied);
    }

    /**
     * @brief Expose les positions et transitions des aiguillages.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine modification de la simulation.
     */
    [[nodiscard]] const railway::TurnoutBoard &turnouts() const noexcept {
        return turnouts_;
    }

    /**
     * @brief Pose le train à l'arrêt sur un rail.
     *
     * Le train précédent n'est remplacé qu'en cas de succès.
     * @param rail Instance qui porte l'arrière du train (dernier wagon).
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @param wagons Nombre de wagons attelés derrière la locomotive, borné à kMaxWagons.
     * @param kind Locomotive de tête ; la vapeur est suivie de son tender.
     * @return Vrai si le train a été posé tout entier.
     */
    bool placeTrain(core::InstanceId rail, const railway::RailCatalog &catalog,
                    const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                    std::size_t wagons = 0, LocomotiveKind kind = LocomotiveKind::Diesel) {
        auto placed = Train::placeOnRail(rail, catalog, rails, network, &turnouts_, wagons, kind);
        if (!placed) {
            return false;
        }
        train_ = *placed;
        return true;
    }

    /**
     * @brief Expose le train, absent tant qu'il n'est pas posé ou après son retrait.
     * @param none Aucun paramètre.
     * @return Locomotive en lecture seule, ou absence.
     */
    [[nodiscard]] const std::optional<Train> &train() const noexcept {
        return train_;
    }

    /**
     * @brief Transmet la commande accélérer au train, s'il existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void accelerateTrain() noexcept {
        if (train_) {
            train_->accelerate();
        }
    }

    /**
     * @brief Transmet la commande ralentir (puis marche arrière) au train, s'il existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void decelerateTrain() noexcept {
        if (train_) {
            train_->decelerate();
        }
    }

    /**
     * @brief Transmet la commande arrêter au train, s'il existe.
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
    /** @brief Train posé sur la voie (locomotive et wagons), absent après un retrait. */
    std::optional<Train> train_;
    /** @brief Positions commandées et transitions des aiguillages posés. */
    railway::TurnoutBoard turnouts_;
};

} // namespace tinytracks::simulation
