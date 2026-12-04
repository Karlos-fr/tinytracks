/**
 * @file circuit_file_test.cpp
 * @brief Recette sans GPU du fichier de circuit (P7.A) : aller-retour complet (rails, ponts,
 *        aiguillages, train et wagon), flotte entière (N3.7), refus typés des documents
 *        invalides et restauration transactionnelle.
 */
#include "persistence/circuit_file.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_network.hpp"
#include "railway/rail_pose.hpp"
#include "require_value.hpp"
#include "simulation/derailment.hpp"
#include "simulation/simulation.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

/** @brief Extraction vérifiée des résultats attendus. */
using tinytracks::testing::requireValue;

/**
 * @brief Arrête la recette si une propriété est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Vérifie qu'un document est refusé à la lecture avec le motif attendu.
 * @param text Document JSON.
 * @param code Motif attendu.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void requireParseError(const std::string &text, tinytracks::persistence::CircuitErrorCode code,
                       const char *message) {
    const auto parsed = tinytracks::persistence::parseCircuit(text);
    require(!parsed && parsed.error().code == code, message);
}

/**
 * @brief Vérifie qu'un document lisible est refusé à la restauration avec le motif attendu.
 * @param text Document JSON.
 * @param catalog Catalogue réel.
 * @param code Motif attendu.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void requireRestoreError(const std::string &text, const tinytracks::railway::RailCatalog &catalog,
                         tinytracks::persistence::CircuitErrorCode code, const char *message) {
    const auto parsed = requireValue(tinytracks::persistence::parseCircuit(text), message);
    const auto restored = tinytracks::persistence::restoreCircuit(parsed, catalog);
    require(!restored && restored.error().code == code, message);
}

/**
 * @brief Remplace la première occurrence d'un texte, qui doit exister.
 * @param text Document à modifier.
 * @param from Texte recherché.
 * @param to Texte de remplacement.
 * @return Document modifié.
 */
std::string replaced(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    require(at != std::string::npos, "test fixture text not found");
    return text.replace(at, from.size(), to);
}

/**
 * @brief Document minimal valide : un droit au centre du plateau.
 * @param none Aucun paramètre.
 * @return Document JSON.
 */
std::string oneStraight() {
    return R"({
    "format_version": 1,
    "rails": [
        {"id": "7", "type": "rail.straight", "x_millionths": 0, "z_millionths": 0,
         "heading": 0, "altitude_plates": 0, "bridged": false}
    ],
    "turnouts": []
})";
}

/**
 * @brief Aller-retour du circuit par défaut : train et wagon arrêtés sur la voie de garage,
 *        aiguillage dévié ; le document relu redonne le même circuit et le même texte.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkRoundTrip(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeDemoCircuit(catalog), "demo circuit");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    simulation::Simulation sim;
    bool placed = false;
    for (const auto &rail : rails.rails()) {
        if (sim.placeTrain(rail.id, catalog, rails, network, 1)) {
            placed = true;
            break;
        }
    }
    require(placed, "train placed");
    const auto turnout =
        std::ranges::find(rails.rails(), std::string("rail.turnout_r40_left"),
                          [](const railway::PlacedRail &rail) { return rail.type.value; });
    require(sim.toggleTurnout(turnout->id, catalog, rails, network).has_value(), "turnout set");
    // Six crans : au-delà, le train déraillerait au bout de la voie de garage (N3.6).
    for (int press = 0; press < 6; ++press) {
        sim.accelerateTrain();
    }
    // Le train part sur la boucle, entre dans la voie de garage et s'y arrête.
    for (int step = 0; step < 60 * 60; ++step) {
        sim.step(catalog, rails, network);
    }
    require(sim.train() && sim.train()->speed() == 0.0, "train parked on the siding");

    const auto file = persistence::captureCircuit(rails, sim.turnouts(), sim.train());
    const auto text = persistence::serializeCircuit(file);
    require(text.find("\"format_version\": 1") != std::string::npos &&
                text.find("\"x_millionths\"") != std::string::npos &&
                text.find("\"position\": \"diverging\"") != std::string::npos &&
                text.find("\"wagons\": 1") != std::string::npos &&
                text.find("\"locomotive\": \"diesel\"") != std::string::npos &&
                text.ends_with("}\n") && !text.starts_with("\xEF\xBB\xBF"),
            "readable versioned document");
    const auto parsed = requireValue(persistence::parseCircuit(text), "parse saved circuit");
    const auto restored =
        requireValue(persistence::restoreCircuit(parsed, catalog), "restore circuit");
    require(restored.rails.size() == rails.size(), "same rail count");
    for (std::size_t index = 0; index < rails.size(); ++index) {
        const auto &before = rails.rails()[index];
        const auto &after = restored.rails.rails()[index];
        require(before.type.value == after.type.value && before.pose.x == after.pose.x &&
                    before.pose.z == after.pose.z && before.pose.heading == after.pose.heading &&
                    before.pose.altitude == after.pose.altitude && before.bridged == after.bridged,
                "rail restored identically");
    }
    require(restored.turnouts.size() == 1 &&
                restored.turnouts.front().second == railway::TurnoutPosition::Diverging,
            "turnout position restored");
    require(restored.train && restored.train->wagonCount() == 1 && restored.train->speed() == 0.0 &&
                restored.train->locomotive() == simulation::LocomotiveKind::Diesel &&
                restored.train->cursor().route == sim.train()->cursor().route &&
                restored.train->cursor().direction == sim.train()->cursor().direction &&
                std::abs(restored.train->cursor().distance - sim.train()->cursor().distance) <
                    1e-12,
            "parked train restored");
    // Les identifiants sont réattribués dans l'ordre du fichier : 1 à n, comme le circuit d'origine.
    simulation::Simulation again;
    again.restore(restored.turnouts, restored.train);
    require(persistence::serializeCircuit(persistence::captureCircuit(
                restored.rails, again.turnouts(), again.train())) == text,
            "saving the restored circuit gives the same document");
}

/**
 * @brief Aller-retour du train à vapeur (N2.5) : la locomotive est écrite, relue et reposée
 *        avec son tender et son wagon ; le document relu redonne le même texte.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSteamRoundTrip(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeTownDemoCircuit(catalog), "town circuit");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    simulation::Simulation sim;
    bool placed = false;
    for (const auto &rail : rails.rails()) {
        if (sim.placeTrain(rail.id, catalog, rails, network, 1,
                           simulation::LocomotiveKind::Steam)) {
            placed = true;
            break;
        }
    }
    require(placed, "steam train placed");
    sim.accelerateTrain();
    for (int step = 0; step < 120; ++step) {
        sim.step(catalog, rails, network);
    }
    const auto text = persistence::serializeCircuit(
        persistence::captureCircuit(rails, sim.turnouts(), sim.train()));
    require(text.find("\"locomotive\": \"steam\"") != std::string::npos &&
                text.find("\"format_version\": 1") != std::string::npos,
            "steam locomotive written, same format version");
    const auto restored =
        requireValue(persistence::restoreCircuit(
                         requireValue(persistence::parseCircuit(text), "parse"), catalog),
                     "restore steam circuit");
    require(restored.train && restored.train->locomotive() == simulation::LocomotiveKind::Steam &&
                restored.train->wagonCount() == 1 && restored.train->speed() == 0.0 &&
                std::abs(restored.train->cursor().distance - sim.train()->cursor().distance) <
                    1e-12,
            "steam train restored with its tender and wagon");
    const auto restoredNetwork =
        requireValue(railway::buildRailNetwork(catalog, restored.rails), "restored network");
    const auto parts =
        requireValue(restored.train->vehicleInstances(catalog, restored.rails, restoredNetwork),
                     "restored steam parts");
    require(parts[0].model == simulation::kSteamLocomotiveModelId &&
                parts[simulation::kSteamLocomotiveParts].model == simulation::kTenderModelId,
            "restored steam locomotive drawn with its tender");
    simulation::Simulation again;
    again.restore(restored.turnouts, restored.train);
    require(persistence::serializeCircuit(persistence::captureCircuit(
                restored.rails, again.turnouts(), again.train())) == text,
            "saving the restored steam circuit gives the same document");
}

/**
 * @brief Aller-retour d'un circuit à pont : le drapeau pont est conservé.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkBridgeRoundTrip(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeInfinityLoopDemoCircuit(catalog), "infinity");
    const railway::TurnoutBoard board;
    const auto text =
        persistence::serializeCircuit(persistence::captureCircuit(rails, board, nullptr));
    const auto restored =
        requireValue(persistence::restoreCircuit(
                         requireValue(persistence::parseCircuit(text), "parse"), catalog),
                     "restore");
    const auto bridgedCount = [](const railway::PlacedRailList &list) {
        return std::ranges::count_if(list.rails(),
                                     [](const railway::PlacedRail &rail) { return rail.bridged; });
    };
    require(bridgedCount(restored.rails) == 3 && bridgedCount(rails) == 3 && !restored.train,
            "bridged rails restored, no train");
}

/**
 * @brief Refus typés à la lecture : syntaxe, version, champs, domaines, identifiants et
 *        références ; un document valide minimal est accepté.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkParseRefusals() {
    using tinytracks::persistence::CircuitErrorCode;
    const auto base = oneStraight();
    require(tinytracks::persistence::parseCircuit(base).has_value(), "minimal document accepted");
    requireParseError(std::string(tinytracks::persistence::kMaxCircuitBytes + 1, ' '),
                      CircuitErrorCode::TooLarge, "oversized document refused");
    requireParseError("\xEF\xBB\xBF" + base, CircuitErrorCode::Syntax, "BOM refused");
    requireParseError("{", CircuitErrorCode::Syntax, "broken JSON refused");
    requireParseError(replaced(base, "\"turnouts\": []", "\"turnouts\": [], \"turnouts\": []"),
                      CircuitErrorCode::Syntax, "duplicate key refused");
    requireParseError("[]", CircuitErrorCode::NotObject, "array root refused");
    requireParseError(replaced(base, "\"format_version\": 1,", ""),
                      CircuitErrorCode::UnsupportedVersion, "missing version refused");
    requireParseError(replaced(base, "\"format_version\": 1", "\"format_version\": 2"),
                      CircuitErrorCode::UnsupportedVersion, "future version refused");
    requireParseError(replaced(base, "\"format_version\": 1", "\"format_version\": \"1\""),
                      CircuitErrorCode::WrongType, "textual version refused");
    requireParseError(replaced(base, "\"turnouts\": []", "\"turnouts\": [], \"script\": \"x\""),
                      CircuitErrorCode::UnknownField, "unknown field refused");
    requireParseError(replaced(base, "\"bridged\": false", "\"bridged\": false, \"colour\": 1"),
                      CircuitErrorCode::UnknownField, "unknown rail field refused");
    requireParseError(replaced(base, ", \"bridged\": false", ""), CircuitErrorCode::MissingField,
                      "missing rail field refused");
    requireParseError(replaced(base, "\"id\": \"7\"", "\"id\": 7"), CircuitErrorCode::WrongType,
                      "numeric id refused");
    for (const auto *id : {"\"0\"", "\"07\"", "\"-7\"", "\"7a\"", "\"99999999999999999999\""}) {
        requireParseError(replaced(base, "\"id\": \"7\"", std::string("\"id\": ") + id),
                          CircuitErrorCode::OutOfRange, "malformed id refused");
    }
    requireParseError(replaced(base, "\"heading\": 0", "\"heading\": 32"),
                      CircuitErrorCode::OutOfRange, "heading out of range refused");
    requireParseError(replaced(base, "\"heading\": 0", "\"heading\": 1.5"),
                      CircuitErrorCode::WrongType, "fractional heading refused");
    requireParseError(replaced(base, "\"altitude_plates\": 0", "\"altitude_plates\": -1"),
                      CircuitErrorCode::OutOfRange, "negative altitude refused");
    requireParseError(replaced(base, "\"x_millionths\": 0", "\"x_millionths\": 1e300"),
                      CircuitErrorCode::WrongType, "non-integer position refused");
    requireParseError(replaced(base, "\"rail.straight\"", "\"Rail Straight\""),
                      CircuitErrorCode::OutOfRange, "malformed type refused");
    const std::string second = R"(,
        {"id": "7", "type": "rail.straight", "x_millionths": 2000000, "z_millionths": 0,
         "heading": 0, "altitude_plates": 0, "bridged": false}
    ])";
    requireParseError(replaced(base, "\n    ]", second), CircuitErrorCode::DuplicateId,
                      "duplicate rail id refused");
    requireParseError(replaced(base, "\"turnouts\": []",
                               R"("turnouts": [{"rail": "8", "position": "diverging"}])"),
                      CircuitErrorCode::MissingReference, "turnout on a missing rail refused");
    requireParseError(
        replaced(base, "\"turnouts\": []", R"("turnouts": [{"rail": "7", "position": "left"}])"),
        CircuitErrorCode::OutOfRange, "unknown turnout position refused");
    const std::string train =
        R"("turnouts": [], "train": {"rail": "7", "route": 0, "direction": "forward",
          "distance": 1.0, "wagons": 0, "held_routes": [{"rail": "7", "route": 0}]})";
    require(tinytracks::persistence::parseCircuit(replaced(base, "\"turnouts\": []", train))
                .has_value(),
            "train document readable");
    requireParseError(replaced(base, "\"turnouts\": []",
                               replaced(train, "\"rail\": \"7\", \"route\": 0, \"dir",
                                        "\"rail\": \"9\", \"route\": 0, \"dir")),
                      CircuitErrorCode::MissingReference, "train on a missing rail refused");
    requireParseError(replaced(base, "\"turnouts\": []",
                               replaced(train, "\"distance\": 1.0", "\"distance\": -1.0")),
                      CircuitErrorCode::OutOfRange, "negative distance refused");
    requireParseError(
        replaced(base, "\"turnouts\": []", replaced(train, "\"wagons\": 0", "\"wagons\": 5")),
        CircuitErrorCode::OutOfRange, "too many wagons refused");
    requireParseError(
        replaced(base, "\"turnouts\": []", replaced(train, "\"forward\"", "\"sideways\"")),
        CircuitErrorCode::OutOfRange, "unknown direction refused");
    // Locomotive (N2.5) : absente (fichier antérieur), diesel par défaut ; diesel et vapeur lues ;
    // toute autre valeur ou un type faux refusés.
    const auto locomotiveOf = [&](const std::string &value) {
        const auto document = tinytracks::testing::requireValue(
            tinytracks::persistence::parseCircuit(replaced(
                base, "\"turnouts\": []",
                replaced(train, "\"wagons\": 0", "\"wagons\": 0, \"locomotive\": " + value))),
            "train with a locomotive readable");
        return document.train->locomotive;
    };
    const auto older = tinytracks::testing::requireValue(
        tinytracks::persistence::parseCircuit(replaced(base, "\"turnouts\": []", train)),
        "train without locomotive readable");
    require(older.train &&
                older.train->locomotive == tinytracks::simulation::LocomotiveKind::Diesel,
            "older files keep the diesel");
    require(locomotiveOf("\"steam\"") == tinytracks::simulation::LocomotiveKind::Steam &&
                locomotiveOf("\"diesel\"") == tinytracks::simulation::LocomotiveKind::Diesel,
            "diesel and steam read");
    requireParseError(
        replaced(base, "\"turnouts\": []",
                 replaced(train, "\"wagons\": 0", "\"wagons\": 0, \"locomotive\": \"electric\"")),
        CircuitErrorCode::OutOfRange, "unknown locomotive refused");
    requireParseError(
        replaced(base, "\"turnouts\": []",
                 replaced(train, "\"wagons\": 0", "\"wagons\": 0, \"locomotive\": 1")),
        CircuitErrorCode::WrongType, "numeric locomotive refused");
}

/**
 * @brief Refus typés à la restauration, sans aucun circuit partiel : type inconnu, pose hors
 *        plateau ou en double, pont inéligible, aiguillage sur une pièce fixe, train hors voie.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkRestoreRefusals(const tinytracks::railway::RailCatalog &catalog) {
    using tinytracks::persistence::CircuitErrorCode;
    const auto base = oneStraight();
    require(requireValue(
                tinytracks::persistence::restoreCircuit(
                    requireValue(tinytracks::persistence::parseCircuit(base), "parse"), catalog),
                "restore")
                    .rails.size() == 1,
            "minimal circuit restored");
    requireRestoreError(replaced(base, "\"rail.straight\"", "\"rail.teleporter\""), catalog,
                        CircuitErrorCode::UnknownType, "unknown type refused");
    requireRestoreError(replaced(base, "\"x_millionths\": 0", "\"x_millionths\": 999000000"),
                        catalog, CircuitErrorCode::InvalidRail, "rail off the board refused");
    const std::string twin = R"(,
        {"id": "8", "type": "rail.straight", "x_millionths": 0, "z_millionths": 0,
         "heading": 0, "altitude_plates": 0, "bridged": false}
    ])";
    requireRestoreError(replaced(base, "\n    ]", twin), catalog, CircuitErrorCode::InvalidRail,
                        "duplicate pose refused");
    requireRestoreError(replaced(base, "\"bridged\": false", "\"bridged\": true"), catalog,
                        CircuitErrorCode::InvalidBridge, "bridge on a ground rail refused");
    requireRestoreError(replaced(base, "\"turnouts\": []",
                                 R"("turnouts": [{"rail": "7", "position": "diverging"}])"),
                        catalog, CircuitErrorCode::NotATurnout,
                        "turnout state on a straight refused");
    requireRestoreError(
        replaced(base, "\"turnouts\": []",
                 R"("turnouts": [], "train": {"rail": "7", "route": 0, "direction": "forward",
                    "distance": 1.0, "wagons": 0, "held_routes": []})"),
        catalog, CircuitErrorCode::InvalidTrain, "locomotive longer than its track refused");
    requireRestoreError(
        replaced(base, "\"turnouts\": []",
                 R"("turnouts": [], "train": {"rail": "7", "route": 3, "direction": "forward",
                    "distance": 1.0, "wagons": 0, "held_routes": []})"),
        catalog, CircuitErrorCode::InvalidTrain, "missing route refused");
}

/**
 * @brief Construit une ligne droite de rails droits, de z = 20 vers -Z.
 * @param catalog Catalogue réel.
 * @param count Nombre de droits (deux unités chacun).
 * @return Rails posés, identifiants 1 à count dans l'ordre de la ligne.
 */
tinytracks::railway::PlacedRailList makeLine(const tinytracks::railway::RailCatalog &catalog,
                                             int count) {
    using namespace tinytracks;
    const auto straight = std::ranges::find(catalog.pieces, std::string_view{"rail.straight"},
                                            &railway::CatalogPiece::id);
    require(straight != catalog.pieces.end(), "straight piece");
    railway::PlacedRailList rails;
    auto pose = requireValue(railway::makeRailPose({0.0, 20.0}, 0, 0), "line start");
    for (int index = 0; index < count; ++index) {
        static_cast<void>(
            requireValue(rails.add(core::TypeId{straight->id}, pose), "straight added"));
        const auto exit =
            requireValue(railway::positionPort(straight->ports[1].geometry, pose), "exit");
        pose = requireValue(railway::snapRailPose(straight->ports[0].geometry, exit), "next");
    }
    return rails;
}

/**
 * @brief Aller-retour de toute la flotte (N3.7) : deux trains (vapeur avec tender, véhicule
 *        retourné), un wagon garé, des véhicules déraillés dont une vapeur et son tender, et
 *        le train actif ; le document relu redonne la même flotte et le même texte.
 * @param catalog Catalogue réel.
 * @return Document de la flotte, réutilisé par les refus à la restauration.
 */
std::string checkFleetRoundTrip(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    using simulation::VehicleKind;
    const auto rails = makeLine(catalog, 30);
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    const auto cursorAt = [&](double distance) {
        simulation::TrackCursor cursor{rails.rails().front().id, 0,
                                       railway::TravelDirection::Forward, 0.0};
        const auto moved = simulation::advanceCursor(cursor, distance, catalog, rails, network);
        require(moved && !moved->blocked, "cursor on the line");
        return cursor;
    };
    simulation::Simulation sim;
    require(sim.placeVehicles({{{}, VehicleKind::Diesel},
                               {{}, VehicleKind::Coach},
                               {{}, VehicleKind::TankWagon, true}},
                              cursorAt(50.0), catalog, rails, network)
                .has_value(),
            "diesel train placed");
    require(sim.placeVehicles({{{}, VehicleKind::ContainerWagon, true}}, cursorAt(32.0), catalog,
                              rails, network)
                .has_value(),
            "parked wagon placed");
    // Vapeur tournée vers l'entrée de la ligne (curseur retourné sur son rail).
    auto facing = cursorAt(6.0);
    facing.direction = railway::TravelDirection::Reverse;
    facing.distance = 2.0 - facing.distance;
    const auto steam = sim.placeVehicles({{{}, VehicleKind::Steam}, {{}, VehicleKind::CoalWagon}},
                                         facing, catalog, rails, network);
    require(steam.has_value(), "steam train placed");
    require(sim.trains().size() == 3 && sim.activate(*steam), "steam train active");
    // Véhicules déraillés à côté de la ligne : une vapeur et son tender, un wagon couché.
    auto fleet = sim.fleet();
    fleet.wrecks.push_back(simulation::placeWreck(core::InstanceId{40}, VehicleKind::Steam, false,
                                                  {4.0, 0.0, 6.0}, {0.5, 0.0, 1.2}));
    fleet.wrecks.push_back(simulation::placeWreck(core::InstanceId{40}, VehicleKind::Steam, true,
                                                  {4.5, 0.0, 3.5}, {0.7, 0.1, 0.0}));
    fleet.wrecks.push_back(simulation::placeWreck(core::InstanceId{41}, VehicleKind::Coach, false,
                                                  {-4.0, 0.0, -2.0}, {-1.0, 0.0, -1.5}));
    sim.restoreFleet(fleet);
    require(sim.trains().size() == 3 && sim.wrecks().size() == 3 && sim.vehicleCount() == 8,
            "fleet with parked wagon and wrecks");

    const auto text = persistence::serializeCircuit(
        persistence::captureCircuit(rails, sim.turnouts(), sim.fleet()));
    require(text.find("\"fleet\"") != std::string::npos &&
                text.find("\"train\"") == std::string::npos &&
                text.find("\"format_version\": 1") != std::string::npos &&
                text.find("\"kind\": \"container_wagon\"") != std::string::npos &&
                text.find("\"tender\": true") != std::string::npos,
            "fleet written in format 1, without the single train field");
    const auto restored =
        requireValue(persistence::restoreCircuit(
                         requireValue(persistence::parseCircuit(text), "parse fleet"), catalog),
                     "restore fleet");
    require(!restored.train && restored.fleet, "fleet restored, no single train");
    const auto &again = *restored.fleet;
    require(again.trains.size() == 3 && again.wrecks.size() == 3 &&
                again.active == sim.fleet().active,
            "same trains, wrecks and active train");
    for (std::size_t index = 0; index < again.trains.size(); ++index) {
        const auto &before = sim.trains()[index];
        const auto &after = again.trains[index];
        require(after.speed() == 0.0 && after.cursor().route == before.cursor().route &&
                    after.cursor().direction == before.cursor().direction &&
                    std::abs(after.cursor().distance - before.cursor().distance) < 1e-12 &&
                    std::ranges::equal(after.vehicles(), before.vehicles(),
                                       [](const auto &left, const auto &right) {
                                           return left.id == right.id && left.kind == right.kind &&
                                                  left.reversed == right.reversed;
                                       }),
                "train restored stopped, same vehicles in the same order");
    }
    for (std::size_t index = 0; index < again.wrecks.size(); ++index) {
        const auto &before = sim.wrecks()[index];
        const auto &after = again.wrecks[index];
        require(after.id == before.id && after.kind == before.kind &&
                    after.tender == before.tender && after.position.x == before.position.x &&
                    after.position.z == before.position.z &&
                    after.orientation.bank == before.orientation.bank,
                "wreck restored where it lay");
    }
    simulation::Simulation reloaded;
    reloaded.restore(restored.turnouts, *restored.fleet);
    require(reloaded.vehicleCount() == 8 &&
                persistence::serializeCircuit(persistence::captureCircuit(
                    restored.rails, reloaded.turnouts(), reloaded.fleet())) == text,
            "saving the restored fleet gives the same document");
    // Plateau sans véhicule : le document reste celui d'avant N3.7, sans champ fleet.
    simulation::Simulation empty;
    require(persistence::serializeCircuit(
                persistence::captureCircuit(rails, empty.turnouts(), empty.fleet())) ==
                persistence::serializeCircuit(
                    persistence::captureCircuit(rails, empty.turnouts(), nullptr)),
            "no vehicle, no fleet field");
    return text;
}

/**
 * @brief Refus typés de la flotte à la lecture : champs manquants ou inconnus, types de
 *        véhicule inconnus, valeurs non finies ou excessives, identifiants dupliqués,
 *        références manquantes, train et flotte ensemble, borne kMaxRollingStock.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkFleetParseRefusals() {
    using tinytracks::persistence::CircuitErrorCode;
    const auto base = oneStraight();
    const std::string fleet = R"("turnouts": [], "fleet": {"trains": [{"rail": "7", "route": 0,
        "direction": "forward", "distance": 1.0, "held_routes": [],
        "vehicles": [{"id": "1", "kind": "coach", "reversed": false}]}],
        "wrecks": [{"id": "2", "kind": "tank_wagon", "tender": false, "x": 3.0, "y": 0.0,
        "z": 1.0, "yaw": 0.5, "pitch": 0.0, "bank": 1.5}]})";
    const auto with = [&](const std::string &from, const std::string &to) {
        return replaced(base, "\"turnouts\": []", replaced(fleet, from, to));
    };
    const auto document = replaced(base, "\"turnouts\": []", fleet);
    const auto parsed = requireValue(tinytracks::persistence::parseCircuit(document), "fleet");
    require(parsed.fleet && parsed.fleet->trains.size() == 1 && parsed.fleet->wrecks.size() == 1 &&
                !parsed.fleet->active,
            "minimal fleet read");
    requireParseError(with("\"wrecks\": [", "\"crates\": [], \"wrecks\": ["),
                      CircuitErrorCode::UnknownField, "unknown fleet field refused");
    requireParseError(with(", \"reversed\": false", ""), CircuitErrorCode::MissingField,
                      "vehicle without direction refused");
    requireParseError(with("\"held_routes\": [],", ""), CircuitErrorCode::MissingField,
                      "convoy without held routes refused");
    requireParseError(with("\"bank\": 1.5", "\"bank\": 1.5, \"spin\": 2"),
                      CircuitErrorCode::UnknownField, "unknown wreck field refused");
    requireParseError(with("\"kind\": \"coach\"", "\"kind\": \"rocket\""),
                      CircuitErrorCode::OutOfRange, "unknown vehicle kind refused");
    requireParseError(with("\"kind\": \"coach\"", "\"kind\": 3"), CircuitErrorCode::WrongType,
                      "numeric vehicle kind refused");
    requireParseError(with("\"x\": 3.0", "\"x\": 1e9"), CircuitErrorCode::OutOfRange,
                      "wreck off the board refused");
    requireParseError(with("\"y\": 0.0", "\"y\": 900.0"), CircuitErrorCode::OutOfRange,
                      "wreck in the sky refused");
    requireParseError(with("\"yaw\": 0.5", "\"yaw\": 1e300"), CircuitErrorCode::OutOfRange,
                      "excessive angle refused");
    requireParseError(with("\"distance\": 1.0", "\"distance\": -1.0"), CircuitErrorCode::OutOfRange,
                      "negative distance refused");
    requireParseError(with("\"tender\": false", "\"tender\": true"), CircuitErrorCode::OutOfRange,
                      "tender of a wagon refused");
    requireParseError(with("\"id\": \"2\"", "\"id\": \"1\""), CircuitErrorCode::DuplicateId,
                      "wreck sharing a vehicle id refused");
    requireParseError(with("\"rail\": \"7\"", "\"rail\": \"8\""),
                      CircuitErrorCode::MissingReference, "convoy on a missing rail refused");
    requireParseError(with("\"wrecks\": [", "\"active\": \"1\", \"wrecks\": ["),
                      CircuitErrorCode::MissingReference, "active train without locomotive");
    requireParseError(with("\"wrecks\": [", "\"active\": \"9\", \"wrecks\": ["),
                      CircuitErrorCode::MissingReference, "missing active train refused");
    requireParseError(with("\"vehicles\": [", "\"vehicles\": [], \"cars\": ["),
                      CircuitErrorCode::UnknownField, "unknown convoy field refused");
    requireParseError(with("\"vehicles\": [{\"id\": \"1\", \"kind\": \"coach\", \"reversed\": "
                           "false}]",
                           "\"vehicles\": []"),
                      CircuitErrorCode::OutOfRange, "empty convoy refused");
    requireParseError(replaced(document, "\"fleet\": {",
                               R"("train": {"rail": "7", "route": 0, "direction": "forward",
                    "distance": 1.0, "wagons": 0, "held_routes": []}, "fleet": {)"),
                      CircuitErrorCode::DuplicateId, "single train and fleet together refused");
    // Borne technique : kMaxRollingStock véhicules au plus, convois et déraillés confondus.
    std::string crowd;
    for (std::size_t index = 0; index < tinytracks::simulation::kMaxRollingStock; ++index) {
        crowd += (index == 0 ? "" : ", ");
        crowd += R"({"id": ")" + std::to_string(100 + index) +
                 R"(", "kind": "coach", "reversed": false})";
    }
    requireParseError(with("{\"id\": \"1\", \"kind\": \"coach\", \"reversed\": false}", crowd),
                      CircuitErrorCode::OutOfRange, "more than kMaxRollingStock refused");
    require(
        tinytracks::persistence::parseCircuit(
            replaced(with("{\"id\": \"1\", \"kind\": \"coach\", \"reversed\": false}", crowd),
                     "\"wrecks\": [{\"id\": \"2\", \"kind\": \"tank_wagon\", \"tender\": false, "
                     "\"x\": 3.0, \"y\": 0.0,\n        \"z\": 1.0, \"yaw\": 0.5, \"pitch\": 0.0, "
                     "\"bank\": 1.5}]",
                     "\"wrecks\": []"))
            .has_value(),
        "exactly kMaxRollingStock vehicles read");
    crowd += R"(, {"id": "1", "kind": "coach", "reversed": false})";
    requireParseError(with("{\"id\": \"1\", \"kind\": \"coach\", \"reversed\": false}", crowd),
                      CircuitErrorCode::OutOfRange, "oversized convoy refused");
}

/**
 * @brief Refus de la flotte à la restauration, sans aucun circuit partiel : convoi hors voie,
 *        convois qui se chevauchent, route absente.
 * @param catalog Catalogue réel.
 * @param text Document valide de la flotte (checkFleetRoundTrip).
 * @return Aucun (void).
 */
void checkFleetRestoreRefusals(const tinytracks::railway::RailCatalog &catalog,
                               const std::string &text) {
    using tinytracks::persistence::CircuitErrorCode;
    const auto parsed = requireValue(tinytracks::persistence::parseCircuit(text), "fleet text");
    require(parsed.fleet && parsed.fleet->trains.size() == 3, "three convoys in the text");
    const auto shifted = [&](std::size_t convoy, std::uint64_t rail) {
        auto file = parsed;
        file.fleet->trains[convoy].rail = rail;
        file.fleet->trains[convoy].held.clear();
        return tinytracks::persistence::restoreCircuit(file, catalog);
    };
    // Le wagon garé (avant à 32 unités) posé sur le rail de l'avant du diesel : chevauchement.
    const auto overlap = shifted(1, parsed.fleet->trains[0].rail);
    require(!overlap && overlap.error().code == CircuitErrorCode::InvalidTrain,
            "overlapping convoys refused");
    // Le diesel au début de la ligne : il dépasserait l'entrée.
    const auto off = shifted(0, 1);
    require(!off && off.error().code == CircuitErrorCode::InvalidTrain,
            "convoy beyond the end of the track refused");
    auto missingRoute = parsed;
    missingRoute.fleet->trains[0].route = 3;
    const auto route = tinytracks::persistence::restoreCircuit(missingRoute, catalog);
    require(!route && route.error().code == CircuitErrorCode::InvalidTrain,
            "convoy on a missing route refused");
}

/**
 * @brief Vérifie les points de vue mémorisés (N8.5) : champ facultatif (un fichier sans point de
 *        vue s'écrit comme avant), aller-retour exact et trié, restauration, refus typés des
 *        valeurs hors bornes, non finies, en double ou en trop.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCameraViews(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    using persistence::CircuitErrorCode;
    const auto plain = requireValue(persistence::parseCircuit(oneStraight()), "plain file");
    require(plain.views.empty() &&
                persistence::serializeCircuit(plain).find("camera_views") == std::string::npos,
            "files without views are written as before");
    auto file = plain;
    file.views.push_back({3, -4.5, 6.25, -2.5, 1.3, 30.0});
    file.views.push_back({1, 1.0, 2.0, 0.785, 0.96, 12.0});
    std::ranges::sort(file.views, {}, &persistence::SavedView::slot);
    const auto text = persistence::serializeCircuit(file);
    require(text.find("\"camera_views\"") != std::string::npos, "views written");
    const auto read = requireValue(persistence::parseCircuit(text), "views read back");
    require(read.views.size() == 2 && read.views[0].slot == 1 && read.views[1].slot == 3 &&
                read.views[1].x == -4.5 && read.views[1].z == 6.25 && read.views[1].yaw == -2.5 &&
                read.views[1].pitch == 1.3 && read.views[1].size == 30.0,
            "views round trip exactly, sorted by slot");
    require(persistence::serializeCircuit(read) == text, "same text after a round trip");
    const auto restored = requireValue(persistence::restoreCircuit(read, catalog), "restore");
    require(restored.views.size() == 2 && restored.views[1].slot == 3, "views restored");
    // Ordre libre dans le fichier : relu trié.
    const auto view = [](int slot, const std::string &extra) {
        return "{\"slot\": " + std::to_string(slot) +
               ", \"x\": 1.0, \"z\": 2.0, \"yaw\": 0.5, \"pitch\": 0.9, \"size\": 10.0" + extra +
               "}";
    };
    const auto withViews = [](const std::string &views) {
        return replaced(oneStraight(), "\"turnouts\": []",
                        "\"turnouts\": [],\n    \"camera_views\": [" + views + "]");
    };
    const auto unordered = requireValue(
        persistence::parseCircuit(withViews(view(4, "") + ", " + view(2, ""))), "unordered views");
    require(unordered.views.size() == 2 && unordered.views[0].slot == 2, "views sorted");
    requireParseError(withViews(view(0, "")), CircuitErrorCode::OutOfRange, "slot zero refused");
    requireParseError(withViews(view(5, "")), CircuitErrorCode::OutOfRange, "slot five refused");
    requireParseError(withViews(view(2, "") + ", " + view(2, "")), CircuitErrorCode::DuplicateId,
                      "duplicate slot refused");
    requireParseError(withViews(view(1, "") + ", " + view(2, "") + ", " + view(3, "") + ", " +
                                view(4, "") + ", " + view(4, "")),
                      CircuitErrorCode::OutOfRange, "too many views refused");
    requireParseError(withViews(view(1, ", \"zoom\": 2")), CircuitErrorCode::UnknownField,
                      "unknown view field refused");
    requireParseError(replaced(withViews(view(1, "")), "\"size\": 10.0", "\"size\": 500.0"),
                      CircuitErrorCode::OutOfRange, "zoom out of range refused");
    requireParseError(replaced(withViews(view(1, "")), "\"pitch\": 0.9", "\"pitch\": 1.6"),
                      CircuitErrorCode::OutOfRange, "pitch out of range refused");
    requireParseError(replaced(withViews(view(1, "")), "\"x\": 1.0", "\"x\": 900.0"),
                      CircuitErrorCode::OutOfRange, "target off the board refused");
    requireParseError(replaced(withViews(view(1, "")), "\"x\": 1.0", "\"x\": \"1\""),
                      CircuitErrorCode::WrongType, "text coordinate refused");
    requireParseError(replaced(withViews(view(1, "")), "\"slot\": 1", "\"slot\": 1.5"),
                      CircuitErrorCode::WrongType, "fractional slot refused");
    requireParseError(
        replaced(oneStraight(), "\"turnouts\": []", "\"turnouts\": [],\n    \"camera_views\": {}"),
        CircuitErrorCode::WrongType, "views must be an array");
}

} // namespace

/**
 * @brief Exécute la recette du fichier de circuit.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue ferroviaire réel en premier argument.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkRoundTrip(catalog);
        checkSteamRoundTrip(catalog);
        checkBridgeRoundTrip(catalog);
        checkParseRefusals();
        checkRestoreRefusals(catalog);
        const auto fleet = checkFleetRoundTrip(catalog);
        checkFleetParseRefusals();
        checkFleetRestoreRefusals(catalog, fleet);
        checkCameraViews(catalog);
        std::cout << "Circuit file: round trip, typed refusals, transactional restore: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
