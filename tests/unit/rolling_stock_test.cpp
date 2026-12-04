/**
 * @file rolling_stock_test.cpp
 * @brief Vérifie sans GPU la pose des véhicules (N3.1), l'attelage, le dételage et les
 *        manœuvres (N3.3), la flotte de plusieurs trains et le train actif (N3.4), le monde
 *        partagé entre tous les trains (N3.5), les collisions et le déraillement (N3.6), la
 *        section de dételage (N6.9).
 */
#include "core/flat_board.hpp"
#include "editor/editor_controller.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/rail_pose.hpp"
#include "require_value.hpp"
#include "simulation/crash_effects.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Tolérance des comparaisons de distances, en unités. */
constexpr double kTolerance = 1e-6;

/** @brief Circuit de test : catalogue réel, rails et graphe. */
struct Track {
    /** @brief Catalogue réel des pièces. */
    railway::RailCatalog catalog;
    /** @brief Rails posés. */
    railway::PlacedRailList rails;
    /** @brief Graphe des raccords. */
    railway::RailNetwork network;
};

/**
 * @brief Lève une exception si une condition de la recette est fausse.
 * @param condition Condition attendue.
 * @param message Message d'échec.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Charge le catalogue réel depuis un fichier.
 * @param path Chemin du catalogue JSON.
 * @return Catalogue validé.
 */
railway::RailCatalog loadCatalog(const char *path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    return railway::parseRailCatalog(source);
}

/**
 * @brief Retrouve une pièce du catalogue.
 * @param catalog Catalogue réel.
 * @param id Identifiant de la pièce.
 * @return Définition de la pièce.
 */
const railway::CatalogPiece &piece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto found = std::ranges::find(catalog.pieces, id, &railway::CatalogPiece::id);
    require(found != catalog.pieces.end(), "piece missing");
    return *found;
}

/**
 * @brief Construit une ligne droite de droits raccordés, ouverte aux deux bouts, vers -Z.
 * @param catalog Catalogue réel.
 * @param count Nombre de droits de deux unités.
 * @return Circuit complet.
 */
Track makeStraights(const railway::RailCatalog &catalog, int count) {
    Track track{catalog, {}, {}};
    const auto &straight = piece(catalog, "rail.straight");
    auto pose = requireValue(railway::makeRailPose({0.0, 20.0}, 0, 0), "line start");
    for (int index = 0; index < count; ++index) {
        static_cast<void>(
            requireValue(track.rails.add(core::TypeId{straight.id}, pose), "straight add"));
        if (index < count - 1) {
            const auto exit =
                requireValue(railway::positionPort(straight.ports[1].geometry, pose), "exit");
            pose = requireValue(railway::snapRailPose(straight.ports[0].geometry, exit), "next");
        }
    }
    track.network =
        requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network build");
    return track;
}

/**
 * @brief Construit le curseur Forward à une distance donnée depuis l'entrée de la ligne.
 * @param track Ligne de droits.
 * @param distance Distance depuis l'entrée, en unités.
 * @return Curseur orienté vers -Z (sens Forward de la ligne).
 */
simulation::TrackCursor lineCursor(const Track &track, double distance) {
    simulation::TrackCursor cursor{track.rails.rails().front().id, 0,
                                   railway::TravelDirection::Forward, 0.0};
    const auto moved =
        simulation::advanceCursor(cursor, distance, track.catalog, track.rails, track.network);
    require(moved && !moved->blocked, "cursor on the line");
    return cursor;
}

/**
 * @brief Donne la distance d'un curseur depuis l'entrée de la ligne (orientée vers -Z).
 * @param track Ligne de droits.
 * @param cursor Curseur sur la ligne.
 * @return Distance en unités, mesurée le long de -Z.
 */
double lineDistance(const Track &track, const simulation::TrackCursor &cursor) {
    const auto pose =
        requireValue(simulation::sampleCursor(cursor, track.catalog, track.rails), "line pose");
    return 20.0 - pose.z;
}

/**
 * @brief Vérifie les descripteurs des véhicules posables et leurs vitrines.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkVehicleKinds() {
    std::set<std::string_view> keys;
    for (const auto kind : simulation::kVehicleKinds) {
        const auto key = simulation::vehicleKey(kind);
        require(key.starts_with("stock.") && keys.insert(key).second, "stable unique keys");
        const auto parts = simulation::showcaseParts(kind);
        require(parts.size() == simulation::vehiclePartCount(kind) &&
                    parts.front().model == simulation::vehicleBodyModel(kind) &&
                    simulation::isBodyModel(parts.front().model),
                "showcase parts in vehicleInstances order");
        require(simulation::vehicleFrontReach(kind) > 1.0 &&
                    simulation::vehicleRearReach(kind) >= simulation::vehicleFrontReach(kind),
                "vehicle reaches");
    }
    require(simulation::isLocomotive(simulation::VehicleKind::Diesel) &&
                simulation::isLocomotive(simulation::VehicleKind::Steam) &&
                !simulation::isLocomotive(simulation::VehicleKind::Coach),
            "locomotives");
    // Trois wagons de N3.2 sur les cotes du wagon porte-conteneur.
    for (const auto kind : {simulation::VehicleKind::TankWagon, simulation::VehicleKind::CoalWagon,
                            simulation::VehicleKind::Coach}) {
        require(simulation::vehicleFrontReach(kind) == simulation::kWagonHalfLength &&
                    simulation::vehicleRearReach(kind) == simulation::kWagonHalfLength,
                "new wagons share the container wagon dimensions");
    }
    // Groupe en ligne droite : deux wagons attelés, le second retourné.
    const std::vector<simulation::Vehicle> pair{{{}, simulation::VehicleKind::ContainerWagon},
                                                {{}, simulation::VehicleKind::Steam, true}};
    require(std::abs(simulation::consistOffset(pair, 1) -
                     (simulation::kWagonHalfLength + simulation::kCouplingGap +
                      simulation::vehicleRearReach(simulation::VehicleKind::Steam))) < kTolerance,
            "offset of a reversed steam locomotive behind a wagon");
    const auto ghost = simulation::groupShowcase(pair, 1.0, 0.5, 2.0, 0.0);
    require(ghost.size() == simulation::kTrainPartCount +
                                simulation::vehiclePartCount(simulation::VehicleKind::Steam) &&
                std::abs(ghost.front().z - 2.0) < kTolerance &&
                std::abs(ghost.front().y - 0.5) < kTolerance &&
                std::abs(ghost[simulation::kTrainPartCount].yaw - std::numbers::pi) < kTolerance,
            "straight ghost of a group, reversed vehicle turned around");
}

/**
 * @brief Vérifie la visée d'un véhicule sous le pointeur : point de voie le plus proche et sens.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkAiming(const railway::RailCatalog &catalog) {
    const auto track = makeStraights(catalog, 10);
    const auto third = track.rails.rails()[2].id;
    // Le troisième droit couvre z de 16 à 14 : un point à côté de son milieu.
    const auto near = requireValue(
        simulation::nearestCursor(third, 0.3, 15.0, track.catalog, track.rails), "near cursor");
    require(near.rail == third && std::abs(near.distance - 1.0) < 0.05, "nearest track point");
    const auto ahead = requireValue(
        simulation::faceCursor(near, 0.0, -1.0, track.catalog, track.rails), "facing -Z");
    const auto back = requireValue(
        simulation::faceCursor(near, 0.1, 1.0, track.catalog, track.rails), "facing +Z");
    require(ahead.direction == railway::TravelDirection::Forward &&
                back.direction == railway::TravelDirection::Reverse &&
                std::abs(lineDistance(track, back) - lineDistance(track, ahead)) < kTolerance,
            "facing keeps the point and picks the closest direction");
    const auto decor =
        std::ranges::find(catalog.pieces, "decor.xmas_tree", &railway::CatalogPiece::id);
    require(decor != catalog.pieces.end() && decor->routes.empty(), "decor without route");
}

/**
 * @brief Vérifie la pose depuis la barre d'outils (N3.1) : véhicule aimanté dans l'axe, refus
 *        hors voie, sur un véhicule ou au bout d'une voie, sens de marche, borne technique, et
 *        annuler / rétablir par l'historique de l'éditeur.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkPlacement(const railway::RailCatalog &catalog) {
    const auto track = makeStraights(catalog, 20);
    simulation::Simulation sim;
    const auto &rails = track.rails;
    const std::vector<simulation::Vehicle> diesel{{{}, simulation::VehicleKind::Diesel}};
    // À cheval sur l'extrémité libre : le tampon avant dépasserait l'entrée de la ligne.
    const auto atEnd =
        sim.planPlacement(diesel, lineCursor(track, 1.0), track.catalog, rails, track.network);
    require(!atEnd.allowed && atEnd.refusal == simulation::PlacementRefusal::OffTrack &&
                atEnd.parts.empty(),
            "placement straddling a free end refused");
    const auto plan =
        sim.planPlacement(diesel, lineCursor(track, 10.0), track.catalog, rails, track.network);
    require(plan.allowed && plan.couplings.empty() &&
                plan.parts.size() == simulation::kTrainPartCount &&
                plan.parts.front().model == simulation::kLocomotiveModelId,
            "ghost of a diesel on the track");
    const auto placed =
        sim.placeVehicles(diesel, lineCursor(track, 10.0), track.catalog, rails, track.network);
    require(placed && *placed == 0 && sim.trains().size() == 1 && sim.train() != nullptr &&
                sim.train()->vehicles().front().id.valid() &&
                sim.train()->vehicles().front().bounce > 0.0,
            "diesel placed, active, named and bouncing");
    require(std::abs(lineDistance(track, sim.train()->cursor()) - 10.0) < kTolerance,
            "diesel centred where aimed");
    // Sur la diesel : la pose glisse jusqu'au bout le plus proche et s'y attelle.
    const std::vector<simulation::Vehicle> wagon{{{}, simulation::VehicleKind::TankWagon}};
    const auto onTop =
        sim.planPlacement(wagon, lineCursor(track, 10.5), track.catalog, rails, track.network);
    require(onTop.allowed && onTop.couplings.size() == 1 && onTop.candidate &&
                std::abs(lineDistance(track, onTop.candidate->cursor()) -
                         (10.0 + 2.0 * simulation::kWagonHalfLength + simulation::kCouplingGap)) <
                    kTolerance,
            "aiming at a vehicle slides the ghost to the nearest free end");
    // Sur le tender d'une vapeur : la pose glisse derrière lui et s'attelle au bout du tender.
    {
        simulation::Simulation steamSim;
        const std::vector<simulation::Vehicle> steam{{{}, simulation::VehicleKind::Steam}};
        require(
            steamSim
                .placeVehicles(steam, lineCursor(track, 20.0), track.catalog, rails, track.network)
                .has_value(),
            "steam placed");
        const auto behindTender = steamSim.planPlacement(
            wagon, lineCursor(track, 20.0 - simulation::Train::tenderDistance()), track.catalog,
            rails, track.network);
        require(behindTender.allowed && behindTender.couplings.size() == 1,
                "aiming at the tender slides the wagon behind it");
        // Partout sur la vapeur et son tender, dans les deux sens : une place libre attelée.
        for (double at = 20.0 - 3.6; at <= 21.4; at += 0.1) {
            for (const bool turned : {false, true}) {
                auto aimed = lineCursor(track, at);
                if (turned) {
                    aimed = requireValue(simulation::reverseCursor(aimed, track.catalog, rails),
                                         "turned aim");
                }
                const auto slid =
                    steamSim.planPlacement(wagon, aimed, track.catalog, rails, track.network);
                require(slid.allowed && slid.couplings.size() == 1,
                        "any aim on the steam train finds a coupled free slot");
            }
        }
    }
    // Hors de portée de l'aimantation : un wagon garé seul.
    const auto parked =
        sim.placeVehicles(wagon, lineCursor(track, 22.0), track.catalog, rails, track.network);
    require(parked && sim.trains().size() == 2 && !sim.trains()[1].hasLocomotive(),
            "wagon parked alone");
    // Sens de marche : une diesel posée vers +Z est retournée par rapport à la ligne.
    const auto reversedFront = requireValue(
        simulation::reverseCursor(lineCursor(track, 32.0), track.catalog, rails), "reverse");
    require(
        sim.placeVehicles(diesel, reversedFront, track.catalog, rails, track.network).has_value() &&
            sim.trains().size() == 3,
        "second locomotive placed");
    const auto turned = requireValue(
        simulation::sampleCursor(sim.trains()[2].cursor(), track.catalog, rails), "turned pose");
    require(std::abs(std::cos(turned.angle) + 1.0) < kTolerance, "locomotive faces +Z");
    require(sim.train() == &sim.trains()[2], "the last placed locomotive becomes active");
    // Borne technique : un groupe qui la dépasse est refusé avant toute géométrie.
    const std::vector<simulation::Vehicle> crowd(simulation::kMaxRollingStock,
                                                 {{}, simulation::VehicleKind::ContainerWagon});
    const auto tooMany =
        sim.planPlacement(crowd, lineCursor(track, 20.0), track.catalog, rails, track.network);
    require(!tooMany.allowed && tooMany.refusal == simulation::PlacementRefusal::TooMany,
            "technical cap refuses excessive placements");
    // Annuler et rétablir : l'éditeur garde la flotte d'avant chaque pose.
    editor::EditorController editor;
    require(editor.load(track.catalog, track.rails), "editor load");
    simulation::Simulation undoable;
    auto before = undoable.fleet();
    require(
        undoable.placeVehicles(diesel, lineCursor(track, 10.0), track.catalog, rails, track.network)
            .has_value(),
        "undoable placement");
    editor.rememberFleet(std::move(before));
    auto fleet = undoable.fleet();
    require(editor.canUndo() && editor.undo(&fleet) == editor::HistoryStep::Fleet &&
                fleet.trains.empty(),
            "undo gives the fleet before the placement");
    undoable.restoreFleet(fleet);
    require(undoable.trains().empty() && editor.canRedo(), "placement undone");
    fleet = undoable.fleet();
    require(editor.redo(&fleet) == editor::HistoryStep::Fleet && fleet.trains.size() == 1,
            "redo gives the placed locomotive back");
    undoable.restoreFleet(fleet);
    require(undoable.train() != nullptr && editor.rails().size() == rails.size(),
            "placement redone, circuit unchanged");
}

/**
 * @brief Pose un groupe de véhicules en exigeant le succès.
 * @param sim Simulation qui reçoit la pose.
 * @param track Ligne de droits.
 * @param kinds Véhicules de l'avant vers l'arrière.
 * @param at Distance du centre du premier véhicule depuis l'entrée de la ligne, vers -Z.
 * @return Rang du convoi qui contient la pose.
 */
std::size_t place(simulation::Simulation &sim, const Track &track,
                  std::initializer_list<simulation::VehicleKind> kinds, double at) {
    std::vector<simulation::Vehicle> group;
    for (const auto kind : kinds) {
        group.push_back({{}, kind});
    }
    return requireValue(
        sim.placeVehicles(group, lineCursor(track, at), track.catalog, track.rails, track.network),
        "vehicles placed");
}

/**
 * @brief Avance la simulation d'un nombre de pas fixes.
 * @param sim Simulation avancée.
 * @param track Circuit parcouru.
 * @param steps Nombre de pas.
 * @return Aucun (void).
 */
void run(simulation::Simulation &sim, const Track &track, int steps) {
    for (int step = 0; step < steps; ++step) {
        sim.step(track.catalog, track.rails, track.network);
    }
}

/**
 * @brief Donne la distance le long de la ligne entre le centre de deux véhicules d'un convoi.
 * @param sim Simulation.
 * @param track Ligne de droits.
 * @param train Rang du convoi.
 * @param vehicle Rang du véhicule dans le convoi.
 * @return Distance du centre du véhicule depuis l'entrée de la ligne.
 */
double vehicleAt(const simulation::Simulation &sim, const Track &track, std::size_t train,
                 std::size_t vehicle) {
    const auto cursor =
        requireValue(sim.trains()[train].vehicleCursor(vehicle, track.catalog, track.rails,
                                                       track.network, &sim.turnouts()),
                     "vehicle cursor");
    return lineDistance(track, cursor);
}

/**
 * @brief Vérifie l'attelage, le dételage et les manœuvres (N3.3) : attelage à la pose avec
 *        rebond, poussée lente qui attelle des wagons garés, accostage trop rapide qui déraille,
 *        dételage à l'arrêt et en marche, suppression d'un véhicule, soulèvement et repose,
 *        clic sur une caisse ou un attelage, déterminisme.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCoupling(const railway::RailCatalog &catalog) {
    using simulation::VehicleKind;
    const auto track = makeStraights(catalog, 30);
    // Pose contre le bout d'un train : attelage exact et petit rebond des deux véhicules.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel}, 10.0);
        static_cast<void>(sim.takeEvents());
        place(sim, track, {VehicleKind::Coach}, 13.9);
        const auto events = sim.takeEvents();
        require(sim.trains().size() == 1 && sim.trains()[0].vehicles().size() == 2 &&
                    std::ranges::count(events, simulation::SimulationEvent::Coupled) == 1,
                "coach placed against the diesel couples");
        const auto &train = sim.trains()[0];
        require(std::abs(train.vehicleOffset(1) - (2.0 * simulation::kWagonHalfLength +
                                                   simulation::kCouplingGap)) < kTolerance &&
                    train.vehicles()[0].bounce > 0.0 && train.vehicles()[1].bounce > 0.0,
                "coupled at the buffer gap with a small bounce");
        require(simulation::couplingBounce(simulation::kCouplingBounceSeconds * 0.75) > 0.0 &&
                    simulation::couplingBounce(simulation::kCouplingBounceSeconds * 0.75) <=
                        simulation::kCouplingBounceHeight &&
                    simulation::couplingBounce(0.0) == 0.0,
                "bounded bounce");
        run(sim, track, 60);
        require(sim.trains()[0].vehicles()[1].bounce == 0.0, "bounce fades");
    }
    // Poussée lente : la diesel rejoint des wagons garés et s'y attelle, puis les pousse.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel}, 10.0);
        place(sim, track, {VehicleKind::TankWagon, VehicleKind::CoalWagon}, 22.0);
        require(sim.trains().size() == 2 && !sim.trains()[1].hasLocomotive(), "wagons parked");
        sim.accelerateTrain();
        static_cast<void>(sim.takeEvents());
        bool coupled = false;
        for (int step = 0; step < 1200 && !coupled; ++step) {
            run(sim, track, 1);
            coupled = sim.trains().size() == 1;
        }
        const auto events = sim.takeEvents();
        require(coupled && sim.trains()[0].vehicles().size() == 3 &&
                    std::ranges::count(events, simulation::SimulationEvent::Derailed) == 0,
                "slow push couples the parked wagons");
        const auto &train = sim.trains()[0];
        require(train.hasLocomotive() && sim.train() == &train &&
                    std::abs(train.speed()) < simulation::kTrainSpeedStep,
                "coupling shares the momentum and keeps the train active");
        const double before = vehicleAt(sim, track, 0, 0);
        run(sim, track, 120);
        require(vehicleAt(sim, track, 0, 0) > before + 0.5, "the train pushes its new wagons");
    }
    // Accostage trop rapide : collision, les deux convois déraillent (N3.6).
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel}, 6.0);
        place(sim, track, {VehicleKind::ContainerWagon}, 40.0);
        for (int notch = 0; notch < 8; ++notch) {
            sim.accelerateTrain();
        }
        static_cast<void>(sim.takeEvents());
        bool crashed = false;
        for (int step = 0; step < 1200 && !crashed; ++step) {
            run(sim, track, 1);
            const auto events = sim.takeEvents();
            crashed = std::ranges::count(events, simulation::SimulationEvent::Derailed) > 0;
        }
        require(crashed && sim.trains().empty() && sim.wrecks().size() == 2 &&
                    sim.vehicleCount() == 2,
                "fast contact derails both vehicles");
        const auto snapshot = sim.takeCrashSnapshot();
        require(snapshot && snapshot->trains.size() == 2 && snapshot->wrecks.empty() &&
                    snapshot->trains[0].speed() == 0.0 && !sim.takeCrashSnapshot(),
                "undo snapshot before the crash, trains stopped");
    }
    // Dételage à l'arrêt : deux convois à l'écart d'attelage ; la diesel repart seule.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::Coach, VehicleKind::Coach}, 10.0);
        require(sim.trains().size() == 1, "three coupled vehicles");
        const double coachAt = vehicleAt(sim, track, 0, 1);
        require(sim.uncouple(0, 0, track.catalog, track.rails, track.network) &&
                    sim.trains().size() == 2 && sim.trains()[0].vehicles().size() == 1 &&
                    sim.trains()[1].vehicles().size() == 2 && !sim.trains()[1].hasLocomotive(),
                "uncoupled behind the locomotive");
        require(std::abs(vehicleAt(sim, track, 1, 0) - coachAt) < kTolerance,
                "uncoupled coaches stay in place");
        // La diesel s'éloigne en marche avant, à l'opposé des voitures.
        sim.accelerateTrain();
        sim.accelerateTrain();
        run(sim, track, 120);
        require(std::abs(vehicleAt(sim, track, 1, 0) - coachAt) < kTolerance &&
                    vehicleAt(sim, track, 0, 0) > 10.0 + 0.5 && sim.trains().size() == 2,
                "the locomotive drives away, the coaches stay parked");
    }
    // Dételage en marche : la partie sans locomotive ralentit jusqu'à l'arrêt.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::TankWagon}, 30.0);
        sim.accelerateTrain();
        sim.accelerateTrain();
        run(sim, track, 120);
        require(sim.uncouple(0, 0, track.catalog, track.rails, track.network) &&
                    sim.trains().size() == 2 && sim.trains()[1].speed() > 0.0,
                "uncoupled while running");
        run(sim, track, 120);
        require(sim.trains()[1].speed() == 0.0 && sim.trains()[0].speed() > 1.5,
                "the loose wagon rolls to a stop, the train goes on");
    }
    // Suppression d'un véhicule au milieu : ses voisins forment deux convois.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::TankWagon, VehicleKind::Coach}, 20.0);
        const auto tank = sim.trains()[0].vehicles()[1].id;
        require(sim.removeVehicle(0, 1, track.catalog, track.rails, track.network) &&
                    sim.trains().size() == 2 && sim.vehicleCount() == 2 &&
                    !sim.trains()[0].findVehicle(tank) && !sim.trains()[1].findVehicle(tank),
                "middle vehicle removed");
        require(sim.removeVehicle(1, 0, track.catalog, track.rails, track.network) &&
                    sim.trains().size() == 1 && sim.train() != nullptr,
                "lone coach removed, the train stays active");
    }
    // Soulever un convoi et le reposer ailleurs : mêmes identifiants ; rendu s'il est refusé.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Steam, VehicleKind::Coach}, 10.0);
        place(sim, track, {VehicleKind::ContainerWagon}, 40.0);
        const auto ids = sim.trains()[0].vehicles()[0].id;
        auto lifted = requireValue(sim.takeTrain(0), "lifted");
        require(sim.trains().size() == 1, "lifted train left the fleet");
        std::vector<simulation::Vehicle> group(lifted.vehicles().begin(), lifted.vehicles().end());
        const auto onWagon = sim.planPlacement(group, lineCursor(track, 40.0), track.catalog,
                                               track.rails, track.network);
        require(onWagon.allowed && onWagon.couplings.size() == 1,
                "a lifted train dropped on a wagon slides and couples");
        require(sim.placeVehicles(group, lineCursor(track, 25.0), track.catalog, track.rails,
                                  track.network)
                        .has_value() &&
                    sim.trains().size() == 2 && sim.trains()[1].vehicles()[0].id == ids,
                "lifted train placed elsewhere with its identifiers");
        auto again = requireValue(sim.takeTrain(1), "lifted again");
        sim.returnTrain(std::move(again), 1);
        require(sim.trains().size() == 2 && sim.trains()[1].vehicles()[0].id == ids,
                "a refused drop returns the train");
    }
    // Clic : sur une caisse, le véhicule ; près de deux tampons attelés, l'attelage.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::ContainerWagon}, 10.0);
        sim.refreshViews(track.catalog, track.rails, track.network);
        const auto body = [&](double at) {
            const auto pose = requireValue(
                simulation::sampleCursor(lineCursor(track, at), track.catalog, track.rails),
                "pick point");
            return core::verticalRay({pose.x, 0.0, pose.z});
        };
        const auto loco = requireValue(sim.pickVehicle(body(10.2)), "loco picked");
        require(loco.train == 0 && loco.vehicle == 0 && !loco.joint, "body click");
        const double jointAt = 10.0 - simulation::kTrainHalfLength - simulation::kCouplingGap / 2;
        const auto joint = requireValue(sim.pickVehicle(body(jointAt)), "joint picked");
        require(joint.joint == std::size_t{0}, "click between the buffers aims at the coupling");
        require(!sim.pickVehicle(body(20.0)), "empty track picks nothing");
    }
    // Déterminisme : deux simulations identiques donnent exactement les mêmes positions.
    {
        const auto scenario = [&]() {
            simulation::Simulation sim;
            place(sim, track, {VehicleKind::Diesel}, 10.0);
            place(sim, track, {VehicleKind::Coach, VehicleKind::Coach}, 20.0);
            sim.accelerateTrain();
            run(sim, track, 900);
            return sim.trains()[0].cursor().distance + sim.trains()[0].odometer();
        };
        require(scenario() == scenario(), "fixed-step simulation is deterministic");
    }
}

/**
 * @brief Vérifie la flotte de plusieurs trains (N3.4) : seul le train actif reçoit les
 *        commandes, les autres gardent leur vitesse ; un clic rend un autre train actif ; la
 *        borne technique ; un train dont la voie disparaît déraille (N3.6) sans gêner les
 *        autres, puis revient sur la voie rendue d'un clic.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkFleet(const railway::RailCatalog &catalog) {
    using simulation::VehicleKind;
    auto track = makeStraights(catalog, 40);
    simulation::Simulation sim;
    place(sim, track, {VehicleKind::Diesel, VehicleKind::Coach}, 12.0);
    place(sim, track, {VehicleKind::Steam}, 40.0);
    place(sim, track, {VehicleKind::TankWagon}, 60.0);
    require(sim.trains().size() == 3 && sim.activeIndex() == std::size_t{1} &&
                sim.train() == &sim.trains()[1],
            "three convoys, the last placed locomotive active");
    sim.accelerateTrain();
    sim.accelerateTrain();
    run(sim, track, 60);
    require(sim.trains()[0].speed() == 0.0 && sim.trains()[1].speed() > 1.5 &&
                sim.trains()[2].speed() == 0.0,
            "only the active train obeys the commands");
    // Un clic (activate) rend l'autre train actif ; le premier garde sa vitesse.
    require(!sim.activate(2) && sim.activeIndex() == std::size_t{1},
            "parked wagons cannot be driven");
    require(sim.activate(0) && sim.train() == &sim.trains()[0], "first train made active");
    sim.accelerateTrain();
    run(sim, track, 30);
    require(sim.trains()[0].targetSpeed() == simulation::kTrainSpeedStep &&
                sim.trains()[1].targetSpeed() == 2.0 * simulation::kTrainSpeedStep &&
                sim.trains()[1].speed() > 1.5,
            "the other train keeps its speed");
    sim.stopTrain();
    run(sim, track, 120);
    require(sim.trains()[0].speed() == 0.0 && sim.trains()[1].speed() > 1.5,
            "stopping the active train leaves the other running");
    // Voie retirée sous le premier train : il déraille ; l'autre continue.
    sim.refreshViews(track.catalog, track.rails, track.network);
    const auto saved = track.rails;
    const auto under =
        requireValue(simulation::sampleCursor(sim.trains()[0].cursor(), track.catalog, track.rails),
                     "first train pose");
    const auto removed = railway::findRailAt(track.catalog, track.rails, {under.x, under.z});
    require(removed.has_value() && track.rails.remove(*removed).has_value(), "rail removed");
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails),
                                 "network after removal");
    sim.activate(0);
    sim.accelerateTrain();
    const double otherBefore = sim.trains()[1].odometer();
    require(sim.offTrack(track.catalog, track.rails, track.network), "train lost its track");
    run(sim, track, 30);
    require(sim.trains().size() == 2 && sim.wrecks().size() == 2 && sim.vehicleCount() == 4 &&
                sim.trains()[0].odometer() > otherBefore && !sim.takeCrashSnapshot(),
            "train without track derails, the other runs on");
    // La voie revient : un clic remet chaque véhicule sur la voie.
    track.rails = saved;
    track.network =
        requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network restored");
    run(sim, track, 600);
    require(sim.repairWreck(0, track.catalog, track.rails, track.network) &&
                sim.repairWreck(0, track.catalog, track.rails, track.network) &&
                sim.wrecks().empty() && sim.vehicleCount() == 4,
            "derailed vehicles back on the track");
    // Borne technique : un parc presque plein refuse ce qui la dépasserait, accepte le reste.
    simulation::Simulation full;
    place(full, track, {VehicleKind::ContainerWagon}, 12.0);
    simulation::Fleet crowded = full.fleet();
    while (crowded.trains.size() < simulation::kMaxRollingStock - 1) {
        crowded.trains.push_back(crowded.trains.front());
    }
    full.restoreFleet(crowded);
    require(full.vehicleCount() == simulation::kMaxRollingStock - 1, "nearly full fleet");
    const std::vector<simulation::Vehicle> one{{{}, VehicleKind::Coach}};
    const std::vector<simulation::Vehicle> two{{{}, VehicleKind::Coach}, {{}, VehicleKind::Coach}};
    require(
        full.planPlacement(one, lineCursor(track, 40.0), track.catalog, track.rails, track.network)
                .allowed &&
            full.planPlacement(two, lineCursor(track, 40.0), track.catalog, track.rails,
                               track.network)
                    .refusal == simulation::PlacementRefusal::TooMany,
        "the cap accepts up to kMaxRollingStock vehicles");
}

/**
 * @brief Pose un groupe de véhicules sur la route Forward d'un rail du circuit, au point le plus
 *        proche du centre de la pièce.
 * @param sim Simulation qui reçoit la pose.
 * @param track Circuit.
 * @param rail Rail visé.
 * @param kinds Véhicules de l'avant vers l'arrière.
 * @return Rang du convoi posé, ou absence si la pose est refusée.
 */
std::optional<std::size_t> placeOn(simulation::Simulation &sim, const Track &track,
                                   core::InstanceId rail,
                                   std::initializer_list<simulation::VehicleKind> kinds) {
    std::vector<simulation::Vehicle> group;
    for (const auto kind : kinds) {
        group.push_back({{}, kind});
    }
    const auto *placed = track.rails.find(rail);
    require(placed != nullptr, "rail to place on");
    const double x = static_cast<double>(placed->pose.x) / railway::kPoseScale;
    const double z = static_cast<double>(placed->pose.z) / railway::kPoseScale;
    const auto cursor = simulation::nearestCursor(rail, x, z, track.catalog, track.rails);
    if (!cursor) {
        return std::nullopt;
    }
    const auto index = sim.placeVehicles(group, *cursor, track.catalog, track.rails, track.network);
    return index ? std::optional<std::size_t>{*index} : std::nullopt;
}

/**
 * @brief Vérifie le monde partagé entre tous les trains (N3.5) sur la petite ville : un wagon
 *        garé sur l'aiguillage le verrouille comme un train, ses rails sont occupés, et deux
 *        simulations qui reçoivent les mêmes commandes restent identiques pas après pas (ordre
 *        de traitement explicite de la flotte, pas fixes).
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSharedWorld(const railway::RailCatalog &catalog) {
    using simulation::VehicleKind;
    Track town{catalog, requireValue(railway::makeDemoCircuit(catalog), "demo circuit"), {}};
    town.network = requireValue(railway::buildRailNetwork(town.catalog, town.rails), "network");
    const auto turnout = std::ranges::find_if(town.rails.rails(), [&](const auto &rail) {
        const auto *definition = railway::findCatalogPiece(catalog, rail.type.value);
        return definition != nullptr && railway::isTurnout(*definition);
    });
    require(turnout != town.rails.rails().end(), "turnout of the small town");
    // Un wagon garé seul sur l'aiguillage : bascule refusée, rail occupé.
    simulation::Simulation parked;
    require(placeOn(parked, town, turnout->id, {VehicleKind::TankWagon}).has_value(),
            "wagon parked on the turnout");
    require(parked.toggleTurnout(turnout->id, town.catalog, town.rails, town.network).error() ==
                railway::TurnoutSwitchError::Occupied,
            "a parked wagon locks the turnout like a train");
    const auto occupied = parked.occupiedRails(town.catalog, town.rails, town.network);
    require(std::ranges::find(occupied, turnout->id) != occupied.end(),
            "the turnout carries the parked wagon");
    // Deux trains sur la boucle, conduits de la même façon dans deux simulations : mêmes
    // positions, vitesses et odomètres à chaque pas.
    const auto build = [&](simulation::Simulation &sim) {
        const auto lead = std::ranges::find_if(town.rails.rails(), [&](const auto &rail) {
            const auto *definition = railway::findCatalogPiece(catalog, rail.type.value);
            return definition != nullptr && definition->family == "straight" &&
                   placeOn(sim, town, rail.id, {VehicleKind::Diesel, VehicleKind::Coach});
        });
        require(lead != town.rails.rails().end(), "first train on the loop");
        // Le second train, trente unités derrière le premier et dans le même sens.
        auto behind = sim.trains()[0].cursor();
        const auto moved = simulation::advanceCursor(behind, -30.0, town.catalog, town.rails,
                                                     town.network, &sim.turnouts());
        require(moved && !moved->blocked, "room behind the first train");
        require(sim.placeVehicles({{{}, VehicleKind::Steam}}, behind, town.catalog, town.rails,
                                  town.network)
                    .has_value(),
                "second train behind the first");
        require(sim.trains().size() == 2, "two trains on the loop");
    };
    simulation::Simulation first;
    simulation::Simulation second;
    build(first);
    build(second);
    for (int step = 0; step < 1200; ++step) {
        for (auto *sim : {&first, &second}) {
            if (step == 0 || step == 400) {
                sim->activate(0);
                sim->accelerateTrain();
                sim->activate(1);
                sim->accelerateTrain();
            }
            sim->step(town.catalog, town.rails, town.network);
        }
        require(first.trains().size() == second.trains().size(), "same fleet size");
        for (std::size_t index = 0; index < first.trains().size(); ++index) {
            const auto &a = first.trains()[index];
            const auto &b = second.trains()[index];
            require(a.cursor().rail == b.cursor().rail && a.cursor().route == b.cursor().route &&
                        a.cursor().distance == b.cursor().distance && a.speed() == b.speed() &&
                        a.odometer() == b.odometer(),
                    "two identical simulations stay identical step after step");
        }
    }
    require(first.trains()[0].odometer() > 10.0 && first.trains()[1].odometer() > 10.0,
            "both trains ran");
}

/**
 * @brief Prolonge une branche ouverte par des droits raccordés, en s'éloignant de la pièce.
 * @param track Circuit complété.
 * @param open Port ouvert de la pièce, dans le monde.
 * @param outgoing Vrai pour un port de sortie (la route y finit), faux pour un port d'entrée.
 * @param count Nombre de droits.
 * @return Identifiants des droits, du plus proche de la pièce au plus loin.
 */
std::vector<core::InstanceId> extendBranch(Track &track, railway::RailPort open, bool outgoing,
                                           int count) {
    const auto &straight = piece(track.catalog, "rail.straight");
    // Un port de sortie reçoit l'entrée (port 0) d'un droit, un port d'entrée sa sortie (port 1).
    const std::size_t snapped = outgoing ? 0 : 1;
    std::vector<core::InstanceId> ids;
    for (int index = 0; index < count; ++index) {
        const auto pose =
            requireValue(railway::snapRailPose(straight.ports[snapped].geometry, open), "snap");
        ids.push_back(requireValue(track.rails.add(core::TypeId{straight.id}, pose), "add"));
        open = requireValue(railway::positionPort(straight.ports[1 - snapped].geometry, pose),
                            "next port");
    }
    return ids;
}

/** @brief Pièce centrale (croisement ou aiguillage) et ses branches de droits. */
struct Hub {
    /** @brief Circuit complet. */
    Track track;
    /** @brief Pièce centrale. */
    core::InstanceId center;
    /** @brief Droits de chaque port de la pièce, du plus proche au plus loin. */
    std::vector<std::vector<core::InstanceId>> branches;
};

/**
 * @brief Pose une pièce au centre du plateau et prolonge chacun de ses ports par des droits.
 * @param catalog Catalogue réel.
 * @param type Pièce centrale.
 * @param count Nombre de droits par port.
 * @return Circuit et identifiants.
 */
Hub makeHub(const railway::RailCatalog &catalog, std::string_view type, int count) {
    Hub hub{{catalog, {}, {}}, {}, {}};
    const auto &center = piece(catalog, type);
    const auto pose = requireValue(railway::makeRailPose({0.0, 0.0}, 0, 0), "hub pose");
    hub.center = requireValue(hub.track.rails.add(core::TypeId{center.id}, pose), "hub");
    for (std::size_t port = 0; port < center.ports.size(); ++port) {
        const auto open =
            requireValue(railway::positionPort(center.ports[port].geometry, pose), "hub port");
        // Une route part de son port « from » : ce port est une entrée.
        const bool entry = std::ranges::any_of(
            center.routes, [&](const auto &route) { return route.from == center.ports[port].id; });
        hub.branches.push_back(extendBranch(hub.track, open, !entry, count));
    }
    hub.track.network =
        requireValue(railway::buildRailNetwork(hub.track.catalog, hub.track.rails), "network");
    return hub;
}

/**
 * @brief Vérifie que les véhicules déraillés restent finis, au-dessus du sol et sur le plateau.
 * @param sim Simulation observée.
 * @return Aucun (void).
 */
void requireSaneWrecks(const simulation::Simulation &sim) {
    const double limit = core::FlatBoard::kHalfExtent - simulation::kWreckBoardMargin;
    for (const auto &wreck : sim.wrecks()) {
        require(std::isfinite(wreck.position.x) && std::isfinite(wreck.position.y) &&
                    std::isfinite(wreck.position.z) && std::isfinite(wreck.velocity.x) &&
                    std::isfinite(wreck.velocity.y) && std::isfinite(wreck.velocity.z) &&
                    std::isfinite(wreck.orientation.yaw) &&
                    std::isfinite(wreck.orientation.pitch) && std::isfinite(wreck.orientation.bank),
                "derailed vehicles stay finite");
        require(simulation::wreckLowest(wreck) >= simulation::kWreckFloor - 1e-6,
                "no derailed vehicle below the ground");
        require(std::abs(wreck.position.x) + wreck.halfLength <= limit + 1e-9 &&
                    std::abs(wreck.position.z) + wreck.halfLength <= limit + 1e-9 &&
                    wreck.position.y < 12.0,
                "derailed vehicles stay on the board, bounded jump");
    }
}

/**
 * @brief Avance une simulation jusqu'au premier déraillement.
 * @param sim Simulation avancée.
 * @param track Circuit parcouru.
 * @param steps Nombre maximal de pas.
 * @return Vrai si un déraillement a eu lieu.
 */
bool runUntilDerailed(simulation::Simulation &sim, const Track &track, int steps) {
    static_cast<void>(sim.takeEvents());
    for (int step = 0; step < steps; ++step) {
        sim.step(track.catalog, track.rails, track.network);
        const auto events = sim.takeEvents();
        if (std::ranges::count(events, simulation::SimulationEvent::Derailed) > 0) {
            return true;
        }
    }
    return false;
}

/**
 * @brief Conduit le train actif d'un nombre de crans, en avant (positif) ou en arrière.
 * @param sim Simulation commandée.
 * @param notches Crans de consigne.
 * @return Aucun (void).
 */
void drive(simulation::Simulation &sim, int notches) {
    for (int index = 0; index < std::abs(notches); ++index) {
        if (notches > 0) {
            sim.accelerateTrain();
        } else {
            sim.decelerateTrain();
        }
    }
}

/**
 * @brief Vérifie les collisions et le déraillement (N3.6) : rattrapage, face-à-face, croisement,
 *        aiguillage pris en écharpe, bout de voie à vitesse élevée ; trajectoires finies, au-dessus
 *        du sol, sur le plateau, qui se reposent et se répètent à l'identique ; vapeur dont le
 *        tender se décroche ; clic, réparation et suppression ; instantané pour Annuler.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDerailment(const railway::RailCatalog &catalog) {
    using simulation::VehicleKind;
    const auto track = makeStraights(catalog, 30);
    // Violence proportionnelle à la vitesse, bornée.
    require(simulation::crashViolence(0.0) == 0.0 &&
                simulation::crashViolence(simulation::kTrainMaxSpeed) == 1.0 &&
                simulation::crashViolence(-4.0) == 0.5 && simulation::crashViolence(1e9) == 1.5 &&
                simulation::crashViolence(std::numeric_limits<double>::quiet_NaN()) == 0.0,
            "violence grows with the speed, bounded");
    // Rattrapage : un train rapide rejoint un train lent qui roule dans le même sens.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::Coach}, 26.0);
        place(sim, track, {VehicleKind::Diesel}, 8.0);
        require(sim.activate(0), "slow train");
        drive(sim, 1);
        require(sim.activate(1), "fast train");
        drive(sim, 8);
        require(runUntilDerailed(sim, track, 1200) && sim.trains().empty() &&
                    sim.wrecks().size() == 3,
                "rear-end collision derails both trains");
        const auto snapshot = sim.takeCrashSnapshot();
        require(snapshot && snapshot->trains.size() == 2 &&
                    std::ranges::all_of(snapshot->trains,
                                        [](const auto &train) { return train.speed() == 0.0; }),
                "undo goes back before the crash, trains stopped");
    }
    // Face-à-face : deux trains qui roulent l'un vers l'autre ; deux simulations identiques.
    const auto headOn = [&](simulation::Simulation &sim) {
        place(sim, track, {VehicleKind::Diesel, VehicleKind::TankWagon, VehicleKind::CoalWagon},
              14.0);
        // Le second train regarde vers l'entrée de la ligne (curseur retourné sur son rail).
        auto facing = lineCursor(track, 40.0);
        facing.direction = railway::TravelDirection::Reverse;
        facing.distance = 2.0 - facing.distance;
        require(sim.placeVehicles({{{}, VehicleKind::Steam}, {{}, VehicleKind::Coach}}, facing,
                                  track.catalog, track.rails, track.network)
                    .has_value(),
                "second train facing the first");
        require(sim.activate(0), "first train");
        drive(sim, 8);
        require(sim.activate(1), "second train");
        drive(sim, 8);
    };
    simulation::Simulation first;
    simulation::Simulation second;
    headOn(first);
    headOn(second);
    require(runUntilDerailed(first, track, 1200) && runUntilDerailed(second, track, 1200),
            "head-on collision derails");
    require(first.trains().empty() && first.wrecks().size() == 6 && first.vehicleCount() == 5,
            "five vehicles derailed, the steam tender as a separate body");
    const auto steam = std::ranges::count_if(
        first.wrecks(), [](const auto &wreck) { return wreck.kind == VehicleKind::Steam; });
    require(steam == 2 && std::ranges::count_if(
                              first.wrecks(), [](const auto &wreck) { return wreck.tender; }) == 1,
            "the steam tender uncouples from its locomotive");
    // Trajectoires : sautent, pivotent, retombent ; toujours finies, au-dessus du sol et sur le
    // plateau ; reposées en moins de quinze secondes ; deux simulations identiques.
    double highest = 0.0;
    double turned = 0.0;
    bool tipped = false;
    const auto initialYaw = first.wrecks()[0].orientation.yaw;
    for (int step = 0; step < 900; ++step) {
        first.step(track.catalog, track.rails, track.network);
        second.step(track.catalog, track.rails, track.network);
        requireSaneWrecks(first);
        for (const auto &wreck : first.wrecks()) {
            highest = std::max(highest, simulation::wreckLowest(wreck));
            tipped = tipped || std::abs(wreck.orientation.bank) > 0.3;
        }
        turned = std::max(turned, std::abs(first.wrecks()[0].orientation.yaw - initialYaw));
        require(first.wrecks().size() == second.wrecks().size(), "same wrecks");
        for (std::size_t index = 0; index < first.wrecks().size(); ++index) {
            const auto &a = first.wrecks()[index];
            const auto &b = second.wrecks()[index];
            require(a.position.x == b.position.x && a.position.y == b.position.y &&
                        a.position.z == b.position.z && a.orientation.yaw == b.orientation.yaw &&
                        a.orientation.bank == b.orientation.bank,
                    "derailment is deterministic");
        }
    }
    require(highest > 0.3 && turned > 0.1 && tipped, "vehicles jump, spin and tilt");
    require(std::ranges::all_of(first.wrecks(), [](const auto &wreck) { return wreck.settled; }),
            "derailed vehicles come to rest");
    const auto impacts = first.takeImpacts();
    require(!impacts.empty() && first.takeImpacts().empty(), "ground impacts for the effects");
    // Clic d'en haut sur un véhicule déraillé, puis réparation sur la voie la plus proche.
    const auto &target = first.wrecks()[0];
    const auto picked =
        first.pickWreck({{target.position.x, 0.0, target.position.z}, {0.0, -1.0, 0.0}});
    require(picked == std::size_t{0}, "click picks the derailed vehicle");
    // Le ray part du sol vers le bas : on vise d'en haut, depuis une hauteur.
    const auto fromAbove =
        first.pickWreck({{target.position.x, 20.0, target.position.z}, {0.0, -1.0, 0.0}});
    require(fromAbove.has_value(), "click from above");
    const auto steamIndex = static_cast<std::size_t>(std::distance(
        first.wrecks().begin(),
        std::ranges::find_if(first.wrecks(), [](const auto &wreck) { return wreck.tender; })));
    const auto steamId = first.wrecks()[steamIndex].id;
    require(first.repairWreck(steamIndex, track.catalog, track.rails, track.network) &&
                first.wrecks().size() == 4 && first.trains().size() == 1 &&
                first.trains()[0].vehicles().front().kind == VehicleKind::Steam &&
                first.trains()[0].vehicles().front().id == steamId &&
                first.train() == &first.trains()[0],
            "the steam is back on the track with its tender, active");
    require(first.vehicleCount() == 5, "repair keeps the vehicle count");
    const auto removedId = first.wrecks()[0].id;
    require(first.removeWreck(removedId) && !first.removeWreck(removedId) &&
                first.wrecks().size() == 3 && first.vehicleCount() == 4,
            "Delete removes a derailed vehicle");
    // Réparation impossible sans voie : rien ne change.
    Track empty{catalog, {}, {}};
    empty.network = requireValue(railway::buildRailNetwork(empty.catalog, empty.rails), "empty");
    const auto before = first.wrecks().size();
    require(!first.repairWreck(0, empty.catalog, empty.rails, empty.network) &&
                first.wrecks().size() == before,
            "no track: the derailed vehicle stays");
    // Bout de voie : à six crans le train s'arrête au bout ; au-delà, il déraille.
    for (const int notches : {6, 8}) {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel}, 30.0);
        drive(sim, -notches);
        const bool derailed = runUntilDerailed(sim, track, 1200);
        require(derailed == (notches == 8), "track end at high speed derails, slower stops");
        require(derailed ? sim.takeCrashSnapshot().has_value() : sim.trains().size() == 1,
                "track end outcome");
        run(sim, track, 600);
        requireSaneWrecks(sim);
    }
    // Croisement : un train traverse un croisement occupé par une voiture garée en travers.
    {
        auto hub = makeHub(catalog, "rail.crossing_90", 6);
        simulation::Simulation sim;
        require(sim.placeVehicles({{{}, VehicleKind::Coach}},
                                  {hub.center, 1, railway::TravelDirection::Forward, 1.0},
                                  hub.track.catalog, hub.track.rails, hub.track.network)
                    .has_value(),
                "coach parked across the crossing");
        require(sim.placeVehicles({{{}, VehicleKind::Diesel}},
                                  {hub.branches[0][3], 0, railway::TravelDirection::Forward, 1.0},
                                  hub.track.catalog, hub.track.rails, hub.track.network)
                    .has_value(),
                "diesel on the main line");
        drive(sim, 4);
        require(runUntilDerailed(sim, hub.track, 1200) && sim.trains().empty() &&
                    sim.wrecks().size() == 2,
                "crossing collision derails both");
    }
    // Aiguillage pris en écharpe : un wagon garé sur la branche déviée, tout près des lames,
    // et un train qui passe par la voie directe.
    {
        auto hub = makeHub(catalog, "rail.turnout_r40_left", 6);
        simulation::Simulation sim;
        require(sim.placeVehicles({{{}, VehicleKind::TankWagon}},
                                  {hub.center, 1, railway::TravelDirection::Forward, 1.5},
                                  hub.track.catalog, hub.track.rails, hub.track.network)
                    .has_value(),
                "wagon on the diverging branch");
        require(sim.placeVehicles({{{}, VehicleKind::Diesel}},
                                  {hub.branches[0][3], 0, railway::TravelDirection::Forward, 1.0},
                                  hub.track.catalog, hub.track.rails, hub.track.network)
                    .has_value(),
                "diesel before the turnout");
        drive(sim, 3);
        require(runUntilDerailed(sim, hub.track, 1200) && sim.trains().empty() &&
                    sim.wrecks().size() == 2,
                "turnout fouled by a parked wagon: both derail");
    }
    // Véhicule lancé violemment vers le bord : il reste sur le plateau et au-dessus du sol.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Coach}, 4.0);
        sim.refreshViews(track.catalog, track.rails, track.network);
        const auto body = sim.parts(0).front();
        std::vector<simulation::Wreck> wrecks{simulation::makeWreck(
            core::InstanceId{1}, VehicleKind::Coach, false, body, {1.0, 0.0, 40.0, 1.5, 1.0, 0})};
        wrecks.front().position.x = core::FlatBoard::kHalfExtent - 3.0;
        std::vector<simulation::WreckImpact> hits;
        for (int step = 0; step < 1200; ++step) {
            simulation::stepWrecks(wrecks, core::FrameClock::kStepSeconds,
                                   core::FlatBoard::kHalfExtent, hits);
            const double limit = core::FlatBoard::kHalfExtent - simulation::kWreckBoardMargin;
            require(simulation::wreckLowest(wrecks.front()) >= -1e-6 &&
                        std::abs(wrecks.front().position.x) + wrecks.front().halfLength <=
                            limit + 1e-9,
                    "a violent derailment stays on the board");
        }
        require(wrecks.front().settled && !hits.empty(), "it lands and rests");
        const auto parts = simulation::wreckParts(wrecks.front());
        require(!parts.empty() && std::ranges::all_of(parts, &core::VehicleInstance::derailed),
                "derailed parts are flagged for the renderer");
    }
    // Effets : poussière, étincelles, éclats et vapeur d'un choc, bornés, déterministes, et
    // secousse qui s'amortit.
    {
        simulation::CrashEffects firstEffects;
        simulation::CrashEffects secondEffects;
        const std::vector<simulation::WreckImpact> hits{{{1.0, 0.0, 2.0}, 14.0, true}};
        for (int frame = 0; frame < 200; ++frame) {
            const auto now = frame % 10 == 0 ? std::span<const simulation::WreckImpact>(hits)
                                             : std::span<const simulation::WreckImpact>();
            firstEffects.update(1.0 / 60.0, now, {});
            secondEffects.update(1.0 / 60.0, now, {});
            require(firstEffects.particles().size() <= simulation::kMaxCrashParticles,
                    "bounded particle count");
        }
        require(firstEffects.particles().size() == secondEffects.particles().size() &&
                    std::ranges::equal(firstEffects.particles(), secondEffects.particles(),
                                       [](const auto &a, const auto &b) {
                                           return a.position.x == b.position.x &&
                                                  a.position.y == b.position.y && a.kind == b.kind;
                                       }),
                "crash effects are deterministic");
        const auto kinds = [&](simulation::CrashParticleKind kind) {
            return std::ranges::count(firstEffects.particles(), kind,
                                      &simulation::CrashParticle::kind);
        };
        require(kinds(simulation::CrashParticleKind::Dust) > 0 &&
                    kinds(simulation::CrashParticleKind::Steam) > 0 &&
                    kinds(simulation::CrashParticleKind::Debris) > 0 &&
                    firstEffects.shake() > 0.0 && firstEffects.shake() <= 1.0,
                "dust, steam, debris and a camera shake");
        for (int frame = 0; frame < 600; ++frame) {
            firstEffects.update(1.0 / 60.0, {}, {});
        }
        require(firstEffects.particles().empty() && firstEffects.shake() == 0.0 &&
                    firstEffects.shakeOffset(3.0).x == 0.0,
                "effects fade out");
    }
}

/**
 * @brief Construit une ligne droite de droits dont une pièce est une section de dételage.
 * @param catalog Catalogue réel.
 * @param count Nombre de pièces de deux unités.
 * @param uncoupler Rang de la section de dételage dans la ligne.
 * @return Circuit complet.
 */
Track makeUncouplerLine(const railway::RailCatalog &catalog, int count, int uncoupler) {
    Track track{catalog, {}, {}};
    const auto &straight = piece(catalog, "rail.straight");
    auto pose = requireValue(railway::makeRailPose({0.0, 20.0}, 0, 0), "line start");
    for (int index = 0; index < count; ++index) {
        const std::string type = index == uncoupler ? "rail.uncoupler" : straight.id;
        static_cast<void>(requireValue(track.rails.add(core::TypeId{type}, pose), "piece add"));
        const auto exit =
            requireValue(railway::positionPort(straight.ports[1].geometry, pose), "exit");
        pose = requireValue(railway::snapRailPose(straight.ports[0].geometry, exit), "next");
    }
    track.network =
        requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network build");
    return track;
}

/**
 * @brief Conduit le convoi actif d'un cran puis le rearrête, jusqu'à l'arrêt complet.
 * @param sim Simulation commandée.
 * @param track Circuit parcouru.
 * @param rolling Nombre de pas parcourus avant de couper la traction.
 * @return Aucun (void).
 */
void creepAndStop(simulation::Simulation &sim, const Track &track, int rolling) {
    sim.accelerateTrain();
    run(sim, track, rolling);
    sim.decelerateTrain();
    for (int step = 0; step < 1200; ++step) {
        sim.step(track.catalog, track.rails, track.network);
        if (std::ranges::all_of(sim.trains(), [](const auto &train) {
                return train.speed() == 0.0 && train.targetSpeed() == 0.0;
            })) {
            return;
        }
    }
    throw std::runtime_error("train never stopped");
}

/**
 * @brief Vérifie la section de dételage (N6.9) : un convoi qui s'arrête avec un attelage
 *        au-dessus est dételé à cet endroit ; arrêté ailleurs, ou qui la franchit sans s'arrêter,
 *        il reste entier ; la section est un droit de deux unités pour la pose.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkUncoupler(const railway::RailCatalog &catalog) {
    using simulation::VehicleKind;
    const auto &section = piece(catalog, "rail.uncoupler");
    require(section.uncoupler && section.family == "straight" && section.routes.size() == 1 &&
                !piece(catalog, "rail.straight").uncoupler,
            "uncoupler piece flagged, plain straight not");
    // Section aux distances 20 à 22 de la ligne.
    const auto track = makeUncouplerLine(catalog, 30, 10);
    double gap = 0.0;
    {
        simulation::Simulation probe;
        place(probe, track, {VehicleKind::Diesel, VehicleKind::Coach, VehicleKind::Coach}, 12.0);
        gap = probe.trains()[0].vehicleOffset(1);
    }
    // Attelage locomotive-voiture posé un peu avant le milieu de la section : le convoi avance
    // au pas puis s'arrête, l'attelage reste au-dessus.
    const auto stopAt = [&](double joint) {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::Coach, VehicleKind::Coach},
              joint + gap / 2.0);
        static_cast<void>(sim.takeEvents());
        creepAndStop(sim, track, 10);
        const auto events = sim.takeEvents();
        return std::pair{sim.trains().size(),
                         std::ranges::count(events, simulation::SimulationEvent::Uncoupled)};
    };
    const auto [over, overEvents] = stopAt(20.6);
    require(over == 2 && overEvents == 1, "train stopped over the uncoupler is uncoupled");
    const auto [away, awayEvents] = stopAt(26.0);
    require(away == 1 && awayEvents == 0, "train stopped elsewhere stays whole");
    // Placé à l'arrêt au-dessus de la section : rien ne se passe tant qu'il ne roule pas.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::Coach}, 20.6 + gap / 2.0);
        run(sim, track, 60);
        require(sim.trains().size() == 1, "train placed at rest over the uncoupler stays whole");
    }
    // Franchissement sans arrêt : le convoi passe la section à vitesse de ligne et reste entier.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel, VehicleKind::Coach, VehicleKind::Coach}, 12.0);
        static_cast<void>(sim.takeEvents());
        drive(sim, 4);
        double front = 0.0;
        for (int step = 0; step < 1200 && front < 40.0; ++step) {
            sim.step(track.catalog, track.rails, track.network);
            front = vehicleAt(sim, track, 0, 0);
        }
        const auto events = sim.takeEvents();
        require(front >= 40.0 && sim.trains().size() == 1 &&
                    sim.trains()[0].vehicles().size() == 3 &&
                    std::ranges::count(events, simulation::SimulationEvent::Uncoupled) == 0,
                "train crossing the uncoupler without stopping stays whole");
    }
}

} // namespace

/**
 * @brief Exécute la recette du matériel roulant sans GPU.
 * @param argc Nombre d'arguments, le chemin du catalogue attendu.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro en cas de succès.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto catalog = loadCatalog(argv[1]);
        checkVehicleKinds();
        checkAiming(catalog);
        checkPlacement(catalog);
        checkCoupling(catalog);
        checkFleet(catalog);
        checkSharedWorld(catalog);
        checkDerailment(catalog);
        checkUncoupler(catalog);
        std::cout << "Rolling stock: kinds, aiming, placement, undo, coupling, fleet, shared "
                     "world, derailment, uncoupling section: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
