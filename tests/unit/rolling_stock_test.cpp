/**
 * @file rolling_stock_test.cpp
 * @brief Vérifie sans GPU la pose des véhicules (N3.1), l'attelage, le dételage et les
 *        manœuvres (N3.3), la flotte de plusieurs trains et le train actif (N3.4), le monde
 *        partagé entre tous les trains (N3.5).
 */
#include "editor/editor_controller.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/rail_pose.hpp"
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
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
 *        rebond, poussée lente qui attelle des wagons garés, accostage trop rapide arrêté net,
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
                    std::ranges::count(events, simulation::SimulationEvent::TooFastToCouple) == 0,
                "slow push couples the parked wagons");
        const auto &train = sim.trains()[0];
        require(train.hasLocomotive() && sim.train() == &train &&
                    std::abs(train.speed()) < simulation::kTrainSpeedStep,
                "coupling shares the momentum and keeps the train active");
        const double before = vehicleAt(sim, track, 0, 0);
        run(sim, track, 120);
        require(vehicleAt(sim, track, 0, 0) > before + 0.5, "the train pushes its new wagons");
    }
    // Accostage trop rapide : arrêt net sans chevauchement, collision laissée à N3.6.
    {
        simulation::Simulation sim;
        place(sim, track, {VehicleKind::Diesel}, 6.0);
        place(sim, track, {VehicleKind::ContainerWagon}, 40.0);
        for (int notch = 0; notch < 8; ++notch) {
            sim.accelerateTrain();
        }
        static_cast<void>(sim.takeEvents());
        bool refused = false;
        for (int step = 0; step < 1200 && !refused; ++step) {
            run(sim, track, 1);
            const auto events = sim.takeEvents();
            refused = std::ranges::count(events, simulation::SimulationEvent::TooFastToCouple) > 0;
        }
        require(refused && sim.trains().size() == 2 && sim.trains()[0].speed() == 0.0 &&
                    sim.trains()[0].targetSpeed() == 0.0,
                "fast contact stops the train dead");
        const double gap = (vehicleAt(sim, track, 1, 0) - simulation::kWagonHalfLength) -
                           (vehicleAt(sim, track, 0, 0) + simulation::kTrainHalfLength);
        require(std::abs(gap - simulation::kCouplingGap) < 1e-6, "no overlap after the stop");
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
 *        borne technique ; un train dont la voie disparaît s'arrête et reste immobilisé jusqu'à
 *        son retour, sans gêner les autres.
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
    // Voie retirée sous le premier train : il s'arrête et reste figé ; l'autre continue.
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
    run(sim, track, 30);
    sim.refreshViews(track.catalog, track.rails, track.network);
    require(sim.trains().size() == 3 && sim.stranded(0) && sim.trains()[0].speed() == 0.0 &&
                !sim.parts(0).empty() && sim.trains()[1].odometer() > otherBefore,
            "stranded train stops and stays, the other runs on");
    // La voie revient (Annuler) : le train repart.
    track.rails = saved;
    track.network =
        requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network restored");
    sim.accelerateTrain();
    const double stuck = sim.trains()[0].odometer();
    run(sim, track, 60);
    sim.refreshViews(track.catalog, track.rails, track.network);
    require(!sim.stranded(0) && sim.trains()[0].odometer() > stuck, "train runs again");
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
        std::cout << "Rolling stock: kinds, aiming, placement, undo, coupling, fleet: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
