/**
 * @file rolling_stock_test.cpp
 * @brief Vérifie sans GPU la pose des véhicules (N3.1), l'attelage, le dételage et les
 *        manœuvres (N3.3), la flotte de plusieurs trains et le train actif (N3.4).
 */
#include "editor/editor_controller.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"
#include "railway/rail_pose.hpp"
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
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
        std::cout << "Rolling stock: kinds, aiming, placement, undo: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
