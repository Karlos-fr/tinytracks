/**
 * @file rolling_stock_tool.cpp
 * @brief Implémente la pose des véhicules avec leur fantôme, le clic sur un véhicule, le
 *        soulèvement d'un convoi et la suppression du véhicule sélectionné.
 */
#include "app/rolling_stock_tool.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace {

/**
 * @brief Donne la clé du message bref qui explique un refus de pose.
 * @param refusal Motif du refus.
 * @return Clé de traduction stable.
 */
std::string_view refusalKey(tinytracks::simulation::PlacementRefusal refusal) noexcept {
    using tinytracks::simulation::PlacementRefusal;
    switch (refusal) {
    case PlacementRefusal::Occupied:
        return "ui.stock.occupied";
    case PlacementRefusal::TooMany:
        return "ui.stock.too_many";
    case PlacementRefusal::OffTrack:
        break;
    }
    return "ui.stock.off_track";
}

} // namespace

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Oublie l'outil.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RollingStockTool::reset() noexcept {
    held_.reset();
    press_.reset();
    lift_.reset();
    selected_ = {};
    ghost_.clear();
    ghostAllowed_ = false;
    front_.reset();
}

/**
 * @brief Prend en main un véhicule de la barre d'outils.
 * @param kind Véhicule à poser.
 * @return Aucun (void).
 */
void RollingStockTool::hold(simulation::VehicleKind kind) noexcept {
    held_ = kind;
    press_.reset();
    selected_ = {};
}

/**
 * @brief Repose le véhicule en main.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RollingStockTool::release() noexcept {
    held_.reset();
    press_.reset();
    if (!lift_) {
        ghost_.clear();
        front_.reset();
    }
}

/**
 * @brief Expose le véhicule en main.
 * @param none Aucun paramètre.
 * @return Véhicule, ou absence.
 */
std::optional<simulation::VehicleKind> RollingStockTool::held() const noexcept {
    return held_;
}

/**
 * @brief Indique si un convoi est soulevé.
 * @param none Aucun paramètre.
 * @return Vrai pendant le soulèvement.
 */
bool RollingStockTool::lifting() const noexcept {
    return lift_.has_value();
}

/**
 * @brief Indique si l'outil est en cours.
 * @param none Aucun paramètre.
 * @return Vrai si un geste ou un choix est en cours.
 */
bool RollingStockTool::active() const noexcept {
    return held_.has_value() || lift_.has_value() || press_.has_value() || selected_.valid();
}

/**
 * @brief Retourne le sens de pose.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RollingStockTool::rotate() noexcept {
    heading_ = {-heading_.x, -heading_.y};
}

/**
 * @brief Fait vivre l'outil pendant une image.
 * @param consumed Vrai si l'interface possède le pointeur à cette image.
 * @param actions Gestes normalisés de cette image.
 * @param scene Éditeur, simulation et caméra de l'image.
 * @return Bilan de l'image.
 */
StockOutcome RollingStockTool::apply(bool consumed, const platform::InputActions &actions,
                                     const StockScene &scene) {
    StockOutcome outcome;
    const auto ray =
        consumed ? std::nullopt : scene.camera.pickRay(actions.pointer, scene.viewport);
    auto &simulation = scene.simulation;
    if (lift_) {
        // Convoi soulevé : il suit le pointeur jusqu'au relâchement.
        outcome.claimed = true;
        const std::vector<simulation::Vehicle> group(lift_->train.vehicles().begin(),
                                                     lift_->train.vehicles().end());
        aim(group, lift_->grabbed, ray, scene, std::nullopt);
        if (!actions.down) {
            const auto refused =
                ghostAllowed_ ? commit(group, scene, lift_->before) : refusalKey(refusal_);
            if (!refused.empty()) {
                // Pose refusée : le convoi revient à sa place, sans étape d'historique.
                simulation.returnTrain(std::move(lift_->train), lift_->index);
            }
            lift_.reset();
            press_.reset();
            ghost_.clear();
            front_.reset();
        }
        return outcome;
    }
    if (actions.pressed && !consumed && !actions.touch && ray) {
        Press press{actions.pointer};
        if (held_) {
            if (const auto hit = scene.editor.railAlong(*ray)) {
                press.cursor =
                    simulation::nearestCursor(hit->rail, hit->point.x, hit->point.z,
                                              scene.editor.catalog(), scene.editor.railList());
                press.point = hit->point;
            }
            press_ = press;
        } else if (const auto pick = simulation.pickVehicle(*ray)) {
            press.pick = pick;
            press_ = press;
        } else if (const auto wreck = simulation.pickWreck(*ray)) {
            press.wreck = simulation.wrecks()[*wreck].id;
            press_ = press;
        }
    }
    if (press_ && actions.down &&
        std::hypot(actions.pointer.x - press_->start.x, actions.pointer.y - press_->start.y) >
            kDragThreshold) {
        press_->dragging = true;
    }
    if (!held_ && press_ && press_->pick && press_->dragging && actions.down) {
        // Appui sur un véhicule puis glissement : tout son convoi est soulevé.
        outcome.claimed = true;
        auto before = simulation.fleet();
        const std::size_t index = press_->pick->train;
        const std::size_t grabbed = press_->pick->vehicle;
        press_.reset();
        if (auto taken = simulation.takeTrain(index)) {
            selected_ = {};
            lift_ = Lift{std::move(*taken), index, grabbed, std::move(before)};
            const std::vector<simulation::Vehicle> group(lift_->train.vehicles().begin(),
                                                         lift_->train.vehicles().end());
            aim(group, grabbed, ray, scene, std::nullopt);
        }
        return outcome;
    }
    if (held_) {
        outcome.claimed = press_.has_value() || ray.has_value();
        if (press_ && press_->dragging && press_->point && ray && actions.down) {
            // Pose glissée : le véhicule regarde dans le sens du glissement.
            if (const auto now = core::pointAtHeight(*ray, press_->point->y)) {
                const double dx = now->x - press_->point->x;
                const double dz = now->z - press_->point->z;
                const double length = std::hypot(dx, dz);
                if (length > 0.05) {
                    heading_ = {dx / length, dz / length};
                }
            }
        }
        const std::vector<simulation::Vehicle> group{simulation::Vehicle{{}, *held_}};
        const bool anchored = press_ && press_->cursor && press_->dragging;
        aim(group, 0, ray, scene, anchored ? press_->cursor : std::nullopt);
        const bool released = press_.has_value() && !actions.down;
        const bool touched = actions.tap && actions.touch && !consumed;
        if (released || touched) {
            outcome.toast =
                ghostAllowed_ ? commit(group, scene, simulation.fleet()) : refusalKey(refusal_);
            press_.reset();
        }
        return outcome;
    }
    if (press_ && !actions.down) {
        outcome.claimed = true;
        if (!press_->dragging && press_->pick) {
            click(*press_->pick, scene);
        } else if (!press_->dragging && press_->wreck) {
            outcome.toast = clickWreck(*press_->wreck, actions.fine, scene);
        }
        press_.reset();
        return outcome;
    }
    if (press_) {
        outcome.claimed = true;
        return outcome;
    }
    if (actions.tap && actions.touch && !consumed && ray) {
        if (const auto pick = simulation.pickVehicle(*ray)) {
            click(*pick, scene);
            outcome.claimed = true;
        } else if (const auto wreck = simulation.pickWreck(*ray)) {
            outcome.toast = clickWreck(simulation.wrecks()[*wreck].id, false, scene);
            outcome.claimed = true;
        }
    }
    return outcome;
}

/**
 * @brief Calcule le fantôme d'un groupe de véhicules sous un rayon.
 * @param group Véhicules de l'avant vers l'arrière.
 * @param grabbed Rang du véhicule placé sous le pointeur.
 * @param ray Rayon de visée, absent hors du plateau.
 * @param scene Éditeur, simulation et caméra de l'image.
 * @param target Point de voie imposé, ou absence.
 * @return Aucun (void).
 */
void RollingStockTool::aim(std::span<const simulation::Vehicle> group, std::size_t grabbed,
                           const std::optional<core::Ray> &ray, const StockScene &scene,
                           const std::optional<simulation::TrackCursor> &target) {
    ghost_.clear();
    ghostAllowed_ = false;
    front_.reset();
    refusal_ = simulation::PlacementRefusal::OffTrack;
    if (!ray || group.empty()) {
        return;
    }
    const auto &catalog = scene.editor.catalog();
    const auto &rails = scene.editor.railList();
    const auto &network = scene.editor.network();
    const auto hit = scene.editor.railAlong(*ray);
    std::optional<simulation::TrackCursor> cursor = target;
    if (!cursor) {
        // Visée sur une caisse : la voie qui la porte, même si le pointeur, plus haut que les
        // rails, tombe à côté d'eux à l'écran.
        if (const auto pick = scene.simulation.pickVehicle(*ray)) {
            cursor = scene.simulation.trains()[pick->train].vehicleCursor(
                pick->vehicle, catalog, rails, network, &scene.simulation.turnouts());
        }
    }
    if (!cursor && hit) {
        cursor = simulation::nearestCursor(hit->rail, hit->point.x, hit->point.z, catalog, rails);
    }
    const double behind = simulation::consistOffset(group, grabbed);
    if (cursor) {
        if (const auto faced =
                simulation::faceCursor(*cursor, heading_.x, heading_.y, catalog, rails)) {
            const auto pose = simulation::sampleCursor(*faced, catalog, rails);
            if (pose && !target) {
                // Le sens suit la voie : en glissant le long d'une courbe, le fantôme garde son
                // orientation relative au lieu de se retourner.
                heading_ = {std::sin(pose->angle), -std::cos(pose->angle)};
            }
            simulation::TrackCursor front = *faced;
            const auto advanced = simulation::advanceCursor(front, behind, catalog, rails, network,
                                                            &scene.simulation.turnouts());
            if (advanced && !advanced->blocked) {
                auto plan = scene.simulation.planPlacement(
                    std::vector<simulation::Vehicle>(group.begin(), group.end()), front, catalog,
                    rails, network);
                if (plan.candidate && !plan.parts.empty()) {
                    ghost_ = std::move(plan.parts);
                    ghostAllowed_ = plan.allowed;
                    refusal_ = plan.refusal;
                    front_ = front;
                    return;
                }
            }

            if (pose) {
                // Voie trop courte ou extrémité libre : fantôme rose dans l'axe de la voie.
                const double x = pose->x + std::sin(pose->angle) * behind;
                const double z = pose->z - std::cos(pose->angle) * behind;
                ghost_ = simulation::groupShowcase(group, x, pose->y, z, pose->angle);
                return;
            }
        }
    }
    // Hors voie : fantôme rose posé au sol sous le pointeur, dans le sens voulu.
    const auto ground =
        hit ? std::optional<core::Vec3>{hit->point} : core::pointAtHeight(*ray, 0.0);
    if (!ground) {
        return;
    }
    const double yaw = std::atan2(heading_.x, -heading_.y);
    ghost_ = simulation::groupShowcase(group, ground->x + heading_.x * behind, ground->y,
                                       ground->z + heading_.y * behind, yaw);
}

/**
 * @brief Pose le groupe du fantôme courant, comme une étape annulable.
 * @param group Véhicules de l'avant vers l'arrière.
 * @param scene Éditeur, simulation et caméra de l'image.
 * @param before Flotte avant la pose.
 * @return Clé du message de refus, vide si la pose a eu lieu.
 */
std::string_view RollingStockTool::commit(std::vector<simulation::Vehicle> group,
                                          const StockScene &scene, simulation::Fleet before) {
    if (!front_) {
        return refusalKey(simulation::PlacementRefusal::OffTrack);
    }
    const auto placed =
        scene.simulation.placeVehicles(std::move(group), *front_, scene.editor.catalog(),
                                       scene.editor.railList(), scene.editor.network());
    if (!placed) {
        return refusalKey(placed.error());
    }
    scene.editor.rememberFleet(std::move(before));
    return {};
}

/**
 * @brief Traite un clic bref sur un véhicule.
 * @param pick Véhicule visé.
 * @param scene Éditeur, simulation et caméra de l'image.
 * @return Aucun (void).
 */
void RollingStockTool::click(const simulation::VehiclePick &pick, const StockScene &scene) {
    auto &simulation = scene.simulation;
    if (pick.joint) {
        auto before = simulation.fleet();
        if (simulation.uncouple(pick.train, *pick.joint, scene.editor.catalog(),
                                scene.editor.railList(), scene.editor.network())) {
            scene.editor.rememberFleet(std::move(before));
        }
        selected_ = {};
        return;
    }
    if (pick.train < simulation.trains().size()) {
        const auto &vehicles = simulation.trains()[pick.train].vehicles();
        if (pick.vehicle < vehicles.size()) {
            selected_ = vehicles[pick.vehicle].id;
        }
        simulation.activate(pick.train);
        // Un véhicule choisi remplace la sélection de rails : Supprimer vise le véhicule.
        scene.editor.selectRails({}, false);
    }
}

/**
 * @brief Traite un clic bref sur un véhicule déraillé.
 * @param wreck Identifiant du véhicule déraillé.
 * @param selectOnly Vrai pour seulement le sélectionner.
 * @param scene Éditeur, simulation et caméra de l'image.
 * @return Clé du message à afficher, vide si le véhicule est réparé ou sélectionné à dessein.
 */
std::string_view RollingStockTool::clickWreck(core::InstanceId wreck, bool selectOnly,
                                              const StockScene &scene) {
    auto &simulation = scene.simulation;
    const auto wrecks = simulation.wrecks();
    const auto found = std::ranges::find(wrecks, wreck, &simulation::Wreck::id);
    if (found == wrecks.end()) {
        return {};
    }
    // Un véhicule choisi remplace la sélection de rails : Supprimer vise le véhicule.
    scene.editor.selectRails({}, false);
    if (selectOnly) {
        selected_ = wreck;
        return {};
    }
    auto before = simulation.fleet();
    const auto index = static_cast<std::size_t>(std::distance(wrecks.begin(), found));
    if (simulation.repairWreck(index, scene.editor.catalog(), scene.editor.railList(),
                               scene.editor.network())) {
        scene.editor.rememberFleet(std::move(before));
        selected_ = {};
        return {};
    }
    selected_ = wreck;
    return "ui.stock.no_track";
}

/**
 * @brief Rend à sa place le convoi soulevé.
 * @param simulation Simulation qui reprend le convoi soulevé.
 * @return Vrai si un convoi était soulevé.
 */
bool RollingStockTool::abortLift(simulation::Simulation &simulation) {
    if (!lift_) {
        return false;
    }
    simulation.returnTrain(std::move(lift_->train), lift_->index);
    lift_.reset();
    press_.reset();
    ghost_.clear();
    front_.reset();
    return true;
}

/**
 * @brief Applique Échap.
 * @param simulation Simulation qui reprend le convoi soulevé.
 * @return Vrai si Échap a été consommée.
 */
bool RollingStockTool::cancel(simulation::Simulation &simulation) {
    if (abortLift(simulation)) {
        return true;
    }
    if (held_ || press_) {
        release();
        return true;
    }
    if (selected_.valid()) {
        selected_ = {};
        return true;
    }
    return false;
}

/**
 * @brief Supprime le véhicule sélectionné.
 * @param scene Éditeur, simulation et caméra de l'image.
 * @return Vrai si un véhicule a été supprimé.
 */
bool RollingStockTool::removeSelected(const StockScene &scene) {
    if (!selected_.valid()) {
        return false;
    }
    auto &simulation = scene.simulation;
    const auto trains = simulation.trains();
    for (std::size_t index = 0; index < trains.size(); ++index) {
        const auto vehicle = trains[index].findVehicle(selected_);
        if (!vehicle) {
            continue;
        }
        auto before = simulation.fleet();
        if (simulation.removeVehicle(index, *vehicle, scene.editor.catalog(),
                                     scene.editor.railList(), scene.editor.network())) {
            scene.editor.rememberFleet(std::move(before));
            selected_ = {};
            return true;
        }
        return false;
    }
    // Véhicule déraillé (N3.6) : retiré avec son tender s'il en a un.
    auto before = simulation.fleet();
    if (simulation.removeWreck(selected_)) {
        scene.editor.rememberFleet(std::move(before));
        selected_ = {};
        return true;
    }
    selected_ = {};
    return false;
}

/**
 * @brief Expose le véhicule sélectionné.
 * @param none Aucun paramètre.
 * @return Identifiant, nul sans sélection.
 */
core::InstanceId RollingStockTool::selected() const noexcept {
    return selected_;
}

/**
 * @brief Oublie le véhicule sélectionné.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RollingStockTool::clearSelection() noexcept {
    selected_ = {};
}

/**
 * @brief Expose les pièces du fantôme.
 * @param none Aucun paramètre.
 * @return Pièces, vides sans fantôme.
 */
std::span<const core::VehicleInstance> RollingStockTool::ghost() const noexcept {
    return ghost_;
}

/**
 * @brief Indique si le fantôme serait posé.
 * @param none Aucun paramètre.
 * @return Vrai pour un fantôme sauge.
 */
bool RollingStockTool::ghostAllowed() const noexcept {
    return ghostAllowed_;
}

} // namespace tinytracks::app
