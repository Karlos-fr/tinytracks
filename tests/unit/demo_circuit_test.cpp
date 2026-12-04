/**
 * @file demo_circuit_test.cpp
 * @brief Recette sans GPU du circuit de démonstration (P6.B : cinq minutes avec le premier wagon,
 *        voie de garage, marche arrière), du huit avec pont (P6.G) et des ovales
 *        concentriques R40 et R56 (P6.H) : composition, fermeture, ouvrages, conflits et tours de
 *        train.
 */
#include "railway/bridges.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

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
 * @brief Compte les instances d'un type donné.
 * @param rails Liste à parcourir.
 * @param type Identifiant de type recherché.
 * @return Nombre d'instances de ce type.
 */
std::size_t countType(const tinytracks::railway::PlacedRailList &rails, const char *type) {
    std::size_t count = 0;
    for (const auto &rail : rails.rails()) {
        count += rail.type.value == type ? 1U : 0U;
    }
    return count;
}

/**
 * @brief Vérifie que le train à vapeur reste entier : roues motrices extrêmes à leurs points de
 *        voie (corde du châssis rigide), tender et wagons attelés à distance fixe le long de la
 *        voie, donc à une corde un peu plus courte en courbe.
 * @param train Train à vapeur.
 * @param catalog Catalogue réel.
 * @param rails Circuit.
 * @param network Graphe du circuit.
 * @return Aucun (void).
 */
void requireSteamIntact(const tinytracks::simulation::Train &train,
                        const tinytracks::railway::RailCatalog &catalog,
                        const tinytracks::railway::PlacedRailList &rails,
                        const tinytracks::railway::RailNetwork &network) {
    using namespace tinytracks;
    const auto loco = requireValue(train.placement(catalog, rails, network), "steam placement");
    const auto tender =
        requireValue(train.tenderPlacement(catalog, rails, network), "tender placement");
    const auto parts = requireValue(train.vehicleInstances(catalog, rails, network), "steam parts");
    require(parts[0].model == simulation::kSteamLocomotiveModelId &&
                parts[simulation::kSteamLocomotiveParts].model == simulation::kTenderModelId,
            "steam locomotive and tender drawn");
    // Jeu de roue toléré : 3 cm à l'échelle du jeu (0,03 unité) sur la courbe la plus serrée.
    for (const auto &[wheel, track] :
         {std::pair{parts[1], loco.frontBogie}, std::pair{parts[3], loco.rearBogie}}) {
        require(std::hypot(wheel.x - track.x, wheel.z - track.z) < 0.03,
                "steam driver off its rail");
    }
    const double tenderChord = std::hypot(loco.body.x - tender.body.x, loco.body.z - tender.body.z);
    const double tenderSpacing = simulation::Train::tenderDistance();
    require(tenderChord <= tenderSpacing + 0.05 && tenderChord > tenderSpacing - 0.4,
            "tender uncoupled from the steam locomotive");
    for (std::size_t index = 0; index < train.wagonCount(); ++index) {
        const auto wagon =
            requireValue(train.wagonPlacement(index, catalog, rails, network), "wagon placement");
        const auto &ahead =
            index == 0 ? tender.body
                       : requireValue(train.wagonPlacement(index - 1, catalog, rails, network),
                                      "previous wagon")
                             .body;
        const double spacing = index == 0
                                   ? simulation::kTenderHalfLength + simulation::kCouplingGap +
                                         simulation::kWagonHalfLength
                                   : 2.0 * simulation::kWagonHalfLength + simulation::kCouplingGap;
        const double chord = std::hypot(wagon.body.x - ahead.x, wagon.body.z - ahead.z);
        require(chord <= spacing + 1e-6 && chord > spacing - 0.4, "wagon uncoupled");
    }
}

/**
 * @brief Vérifie le huit de recette du relief : composition, raccords, portée pontée et piles,
 *        absence de conflit, puis plusieurs tours de train sur le pont et sous le pont.
 * @param catalog Catalogue réel.
 * @param kind Locomotive de tête ; la vapeur, avec son tender, est vérifiée entière à chaque pas.
 * @return Aucun (void).
 */
void checkInfinityLoop(
    const tinytracks::railway::RailCatalog &catalog,
    tinytracks::simulation::LocomotiveKind kind = tinytracks::simulation::LocomotiveKind::Diesel) {
    using namespace tinytracks;
    const auto rails =
        requireValue(railway::makeInfinityLoopDemoCircuit(catalog), "infinity loop circuit");
    require(rails.size() == 106 && countType(rails, "rail.straight") == 62 &&
                countType(rails, "rail.ramp") == 20 && countType(rails, "rail.curve_r40") == 24,
            "unexpected infinity loop composition");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    // 212 ports, tous raccordés deux à deux : aucune extrémité libre.
    require(network.externalCount() == 106, "infinity loop has a free end");
    require(network.edges.size() == 2 * 106, "unexpected infinity loop route count");

    // Altitudes : du plateau à un étage, la section haute étant faite des trois droits pontés.
    railway::Plates highest{0};
    std::size_t highFlat = 0;
    for (const auto &rail : rails.rails()) {
        highest = std::max(highest, rail.pose.altitude);
        if (rail.type.value == "rail.straight" && rail.pose.altitude == railway::kStoreyPlates) {
            ++highFlat;
            require(rail.bridged, "a high straight is not bridged");
        } else {
            require(!rail.bridged, "only the high straights are bridged");
        }
    }
    require(highest == railway::kStoreyPlates && highFlat == 3, "one storey, three high straights");

    // Portée pontée : trois droits, une pile de 37 plaques à chaque about, sur la branche haute
    // (Z = 0) à 3 unités de l'origine où passe la branche au sol (X = 0).
    const auto layout = railway::computeBridgeLayout(catalog, rails.rails());
    require(layout.spanCount == 1 && layout.decks.size() == 3 && layout.abutments.size() == 2,
            "one three-rail span over the crossing");
    for (const auto &abutment : layout.abutments) {
        require(abutment.altitude == railway::kStoreyPlates &&
                    railway::pierHeight(abutment.altitude) == 37 &&
                    std::abs(abutment.point.z) < 1e-6 &&
                    std::abs(std::abs(abutment.point.x) - 3.0) < 1e-6,
                "piers on the high branch, 3 units from the crossing");
    }
    require(railway::stackSeparationPlates(false, true) <= railway::kStoreyPlates,
            "the storey clears the ground track under the bridge");

    // Aucun conflit : ni support ni pile sur la voie au sol, et chaque pièce se reposerait à
    // l'identique avec les contrôles de l'éditeur (superposition, supports).
    require(!railway::findSupportConflict(catalog, {}, rails.rails()),
            "a support or a pier cuts a track");
    for (const auto &rail : rails.rails()) {
        auto others = rails;
        require(others.remove(rail.id).has_value(), "remove infinity rail");
        const auto again = requireValue(
            railway::preparePlacement(catalog, others, rail.type, rail.pose), "infinity again");
        // Les poses sont quantifiées au millionième d'unité : après les courbes, l'aimantation fine
        // peut décaler une pièce de quelques millionièmes, sous kJoinTolerance.
        const auto drift = std::hypot(static_cast<double>(again.pose.x - rail.pose.x),
                                      static_cast<double>(again.pose.z - rail.pose.z));
        require(again.pose.altitude == rail.pose.altitude &&
                    again.pose.heading == rail.pose.heading &&
                    drift < railway::kJoinTolerance * static_cast<double>(railway::kPoseScale),
                "infinity loop pose changed");
    }
    // Le pont lui-même est admis par la commande pont (séparation, piles).
    std::vector<railway::PlacedRail> fixed;
    std::vector<railway::PlacedRail> deck;
    for (const auto &rail : rails.rails()) {
        (rail.bridged ? deck : fixed).push_back(rail);
    }
    require(railway::checkBridgeChange(catalog, fixed, deck).has_value(),
            "the bridge command accepts the span");

    // Tours de train à vitesse maximale : montée, pont, descente, passage sous le pont.
    const double ramp = 2.0;
    const double lap = 62 * 2.0 + 20 * ramp + 24 * 5.0 * std::numbers::pi / 8;
    auto train = requireValue(simulation::Train::placeOnRail(rails.rails().front().id, catalog,
                                                             rails, network, nullptr, 0, kind),
                              "infinity train placement");
    for (int press = 0; press < 20; ++press) {
        train.accelerate();
    }
    const double maxPitch = std::atan(0.1);
    const double dt = 1.0 / 60.0;
    const int steps = static_cast<int>(3.2 * lap / simulation::kTrainMaxSpeed / dt);
    int overPasses = 0;
    int underPasses = 0;
    bool wasOver = false;
    bool wasUnder = false;
    bool climbed = false;
    bool descended = false;
    double topY = 0.0;
    double previousY = 0.0;
    for (int step = 0; step < steps; ++step) {
        require(train.step(dt, catalog, rails, network), "train left the infinity loop");
        if (kind == simulation::LocomotiveKind::Steam) {
            requireSteamIntact(train, catalog, rails, network);
        }
        if (step > 240) {
            require(train.speed() == simulation::kTrainMaxSpeed, "train stopped on the eight");
        }
        const auto parts =
            requireValue(train.vehicleInstances(catalog, rails, network), "infinity parts");
        const auto &body = parts[0];
        topY = std::max(topY, body.y);
        require(body.y > -1e-9 && body.y < 2.0 + 1e-9, "train outside the storey range");
        require(std::abs(body.pitch) < maxPitch + 1e-6, "pitch steeper than the ramp");
        // Tangage cohérent avec la variation de hauteur d'un pas à l'autre ; il peut s'annuler
        // dans le pas où les deux bogies atteignent le palier.
        if (step > 0 && body.y > previousY + 1e-6) {
            require(body.pitch >= 0.0, "climbing while pitching down");
            climbed = climbed || body.pitch > maxPitch - 1e-3;
        }
        if (step > 0 && body.y < previousY - 1e-6) {
            require(body.pitch <= 0.0, "descending while pitching up");
            descended = descended || body.pitch < -maxPitch + 1e-3;
        }
        if (std::abs(body.y - previousY) <= 1e-9 && step > 0 &&
            (body.y < 1e-9 || body.y > 2.0 - 1e-9)) {
            require(std::abs(body.pitch) < 1e-9, "flat track with a pitched body");
        }
        previousY = body.y;
        // Passages à l'aplomb du croisement : sur le pont (étage) ou dessous (plateau).
        const bool atCrossing = std::hypot(body.x, body.z) < 0.25;
        const bool over = atCrossing && std::abs(body.y - 2.0) < 1e-9;
        const bool under = atCrossing && std::abs(body.y) < 1e-9;
        overPasses += over && !wasOver ? 1 : 0;
        underPasses += under && !wasUnder ? 1 : 0;
        wasOver = over;
        wasUnder = under;
    }
    require(std::abs(topY - 2.0) < 1e-9, "train reaches the storey");
    require(climbed && descended, "train pitches at the ramp grade both ways");
    require(overPasses >= 3 && underPasses >= 3, "train crosses over and under the bridge");
    require(train.odometer() > 3.0 * lap, "train did not complete three laps");
}

/**
 * @brief Vérifie les ovales concentriques R40 et R56 : composition, raccords, entraxe de
 *        2 unités, portée pontée en courbe R56, absence de conflit et tours de train.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkConcentric(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails =
        requireValue(railway::makeConcentricDemoCircuit(catalog), "concentric circuit");
    require(rails.size() == 56 && countType(rails, "rail.straight") == 24 &&
                countType(rails, "rail.curve_r40") == 16 &&
                countType(rails, "rail.curve_r56") == 16,
            "unexpected concentric composition");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    require(network.externalCount() == 56, "concentric circuit has a free end");

    // Les ports de chaque courbe sont sur le cercle de son demi-ovale (centre X = ±6, Z = 0) :
    // rayon 7 pour une R56, 5 pour une R40, soit 2 unités d'entraxe. L'ovale R56 est à un étage,
    // l'ovale R40 au sol, et seul le demi-cercle est de l'ovale R56 est ponté.
    for (const auto &rail : rails.rails()) {
        const bool r56 = rail.type.value == "rail.curve_r56";
        if (!r56 && rail.type.value != "rail.curve_r40") {
            continue;
        }
        const auto piece =
            std::ranges::find(catalog.pieces, rail.type.value, &railway::CatalogPiece::id);
        require(piece != catalog.pieces.end(), "curve piece missing");
        double sumX = 0.0;
        for (const auto &port : piece->ports) {
            const auto world =
                requireValue(railway::positionPort(port.geometry, rail.pose), "curve port");
            const double centerX = world.point.x > 0.0 ? 6.0 : -6.0;
            require(std::abs(std::hypot(world.point.x - centerX, world.point.z) -
                             (r56 ? 7.0 : 5.0)) < 1e-5,
                    "curve not on its concentric circle");
            sumX += world.point.x;
        }
        require(rail.pose.altitude == (r56 ? railway::kStoreyPlates : railway::kMinAltitudePlates),
                "unexpected oval altitude");
        require(rail.bridged == (r56 && sumX > 0.0), "only the east R56 half is bridged");
    }

    // Une portée de huit courbes R56, une pile de 37 plaques à chaque about (X = 6, Z = ±7) et
    // une pile intermédiaire au sommet du demi-cercle (X = 13, Z = 0), après la quatrième courbe.
    const auto layout = railway::computeBridgeLayout(catalog, rails.rails());
    require(layout.spanCount == 1 && layout.decks.size() == 8 && layout.abutments.size() == 3,
            "one eight-curve span");
    for (const auto &deck : layout.decks) {
        require(deck.kind == railway::BridgeDeckKind::CurveR56, "R56 deck kind");
    }
    for (const auto &abutment : layout.abutments) {
        const bool ends = std::abs(abutment.point.x - 6.0) < 1e-5 &&
                          std::abs(std::abs(abutment.point.z) - 7.0) < 1e-5;
        const bool middle =
            std::abs(abutment.point.x - 13.0) < 1e-5 && std::abs(abutment.point.z) < 1e-5;
        require(railway::pierHeight(abutment.altitude) == 37 &&
                    (abutment.intermediate ? middle : ends),
                "piers at both ends of the R56 half circle and at its apex");
    }
    require(!railway::findSupportConflict(catalog, {}, rails.rails()),
            "a support or a pier cuts the inner oval");

    // Tours de train à vitesse maximale sur l'ovale R56, pont compris.
    const double lap = 12 * 2.0 + 16 * 7.0 * std::numbers::pi / 8;
    auto train = requireValue(
        simulation::Train::placeOnRail(rails.rails().front().id, catalog, rails, network),
        "concentric train placement");
    for (int press = 0; press < 20; ++press) {
        train.accelerate();
    }
    const double dt = 1.0 / 60.0;
    const int steps = static_cast<int>(2.5 * lap / simulation::kTrainMaxSpeed / dt);
    for (int step = 0; step < steps; ++step) {
        require(train.step(dt, catalog, rails, network), "train left the R56 oval");
        if (step > 240) {
            require(train.speed() == simulation::kTrainMaxSpeed, "train stopped on the R56 oval");
        }
    }
    require(train.odometer() > 2.0 * lap, "train did not complete two R56 laps");
}

/**
 * @brief Fait rouler un train à vitesse maximale et vérifie qu'il ne s'arrête jamais.
 * @param catalog Catalogue réel.
 * @param rails Circuit fermé.
 * @param network Graphe du circuit.
 * @param start Rail où la locomotive est posée.
 * @param lap Longueur d'un tour de la boucle de ce rail, en unités.
 * @param kind Locomotive de tête ; la vapeur est vérifiée entière à chaque pas.
 * @param wagons Nombre de wagons attelés.
 * @return Aucun (void).
 */
void runLaps(
    const tinytracks::railway::RailCatalog &catalog,
    const tinytracks::railway::PlacedRailList &rails,
    const tinytracks::railway::RailNetwork &network, tinytracks::core::InstanceId start, double lap,
    tinytracks::simulation::LocomotiveKind kind = tinytracks::simulation::LocomotiveKind::Diesel,
    std::size_t wagons = 0) {
    using namespace tinytracks;
    auto train = requireValue(
        simulation::Train::placeOnRail(start, catalog, rails, network, nullptr, wagons, kind),
        "curve train placement");
    for (int press = 0; press < 20; ++press) {
        train.accelerate();
    }
    const double dt = 1.0 / 60.0;
    const int steps = static_cast<int>(2.5 * lap / simulation::kTrainMaxSpeed / dt);
    for (int step = 0; step < steps; ++step) {
        require(train.step(dt, catalog, rails, network), "train left its curve loop");
        if (step > 240) {
            require(train.speed() == simulation::kTrainMaxSpeed, "train stopped on a curve loop");
        }
        if (kind == simulation::LocomotiveKind::Steam) {
            requireSteamIntact(train, catalog, rails, network);
        }
    }
    require(train.odometer() > 2.0 * lap, "train did not complete two curve laps");
}

/**
 * @brief Vérifie le circuit des courbes TrixBrix : composition, fermeture, ovales concentriques
 *        à 2 unités d'entraxe, et tours de train sur l'ovale R120 et sur le cercle de R32.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCurves(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeCurvesDemoCircuit(catalog), "curves circuit");
    require(
        rails.size() == 248 && countType(rails, "rail.straight") == 72 &&
            countType(rails, "rail.curve_r32") == 16 && countType(rails, "rail.curve_r40") == 16 &&
            countType(rails, "rail.curve_r56") == 16 && countType(rails, "rail.curve_r72") == 32 &&
            countType(rails, "rail.curve_r88") == 32 && countType(rails, "rail.curve_r104") == 32 &&
            countType(rails, "rail.curve_r120") == 32,
        "unexpected curves circuit composition");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    require(network.externalCount() == 248, "curves circuit has a free end");
    // Chaque port de courbe est sur le cercle de son rayon (studs / 8), autour du centre de son
    // demi-ovale (X = ±6) ou du cercle de R32 (X = 30).
    for (const auto &rail : rails.rails()) {
        const auto &type = rail.type.value;
        if (!type.starts_with("rail.curve_r")) {
            continue;
        }
        const double radius = std::stod(type.substr(std::string_view("rail.curve_r").size())) / 8.0;
        const auto piece = std::ranges::find(catalog.pieces, type, &railway::CatalogPiece::id);
        require(piece != catalog.pieces.end(), "curve piece missing");
        for (const auto &port : piece->ports) {
            const auto world =
                requireValue(railway::positionPort(port.geometry, rail.pose), "curve port");
            const double centerX = type == "rail.curve_r32" ? 30.0
                                   : world.point.x > 0.0    ? 6.0
                                                            : -6.0;
            require(std::abs(std::hypot(world.point.x - centerX, world.point.z) - radius) < 1e-5,
                    "curve not on its circle");
        }
    }
    // Aucun conflit de pose : chaque pièce de l'ovale R120 (le premier) et du cercle de R32 (le
    // dernier) se reposerait entre ses deux voisines déjà posées, comme pour refermer une boucle.
    // Leurs empreintes s'arrêtent avant les raccords : deux courbes voisines ne se chevauchent
    // pas, et l'ovale R104 voisin reste à 2 unités.
    const auto all = rails.rails();
    for (std::size_t index = 0; index < all.size(); ++index) {
        if (index >= 44 && index < all.size() - 16) {
            continue;
        }
        const auto &rail = all[index];
        auto others = rails;
        require(others.remove(rail.id).has_value(), "remove curve rail");
        require(railway::preparePlacement(catalog, others, rail.type, rail.pose).has_value(),
                "a curve rail refuses its own place between its neighbours");
    }
    runLaps(catalog, rails, network, rails.rails().front().id,
            12 * 2.0 + 32 * 15.0 * std::numbers::pi / 16);
    const auto r32 =
        std::ranges::find(rails.rails(), std::string("rail.curve_r32"),
                          [](const railway::PlacedRail &rail) { return rail.type.value; });
    require(r32 != rails.rails().end(), "R32 circle missing");
    runLaps(catalog, rails, network, r32->id, 16 * 4.0 * std::numbers::pi / 8);
    // Vapeur, tender et un wagon (N2.2) : ovale R120 et cercle de R32.
    runLaps(catalog, rails, network, rails.rails().front().id,
            12 * 2.0 + 32 * 15.0 * std::numbers::pi / 16, simulation::LocomotiveKind::Steam, 1);
    runLaps(catalog, rails, network, r32->id, 16 * 4.0 * std::numbers::pi / 8,
            simulation::LocomotiveKind::Steam, 1);
}

/**
 * @brief Vérifie que les sept pièces de chaque véhicule sont dessinées et que le wagon reste
 *        attelé : ses bogies à distance fixe le long de la voie, donc sa caisse à une corde un
 *        peu plus courte en courbe.
 * @param parts Pièces du train : locomotive puis wagon.
 * @return Aucun (void).
 */
void requireCoupled(const std::vector<tinytracks::core::VehicleInstance> &parts) {
    using namespace tinytracks;
    require(parts.size() == 2 * simulation::kTrainPartCount &&
                parts[0].model == simulation::kLocomotiveModelId &&
                parts[simulation::kTrainPartCount].model == simulation::kWagonModelId,
            "locomotive and first wagon drawn");
    const auto &loco = parts[0];
    const auto &wagon = parts[simulation::kTrainPartCount];
    const double spacing =
        simulation::kTrainHalfLength + simulation::kCouplingGap + simulation::kWagonHalfLength;
    const double chord = std::hypot(loco.x - wagon.x, loco.z - wagon.z);
    require(chord <= spacing + 1e-6 && chord > spacing - 0.4,
            "wagon uncoupled from the locomotive");
}

/**
 * @brief Vérifie la petite ville par défaut : composition, arbres bien placés, voie fermée, pont
 *        au-dessus de la rue principale sans pile sur la chaussée, puis deux tours de train, pont
 *        et passage à niveau compris.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkTown(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeTownDemoCircuit(catalog), "town circuit");
    require(countType(rails, "rail.straight") == 33 && countType(rails, "rail.ramp") == 20 &&
                countType(rails, "rail.curve_r40") == 16 &&
                countType(rails, "rail.level_crossing") == 1 &&
                countType(rails, "road.roundabout") == 1 &&
                countType(rails, "road.cross_lights") == 1 &&
                countType(rails, "decor.street_lamp") == 6,
            "unexpected town composition");
    // Arbres (N4.6) : sept essences, une graine non nulle et distincte par arbre, chacun à une
    // place que l'éditeur accepterait une fois retiré, et loin des abords du pont.
    std::size_t trees = 0;
    std::set<std::string> species;
    std::set<std::uint32_t> seeds;
    for (const auto &rail : rails.rails()) {
        if (!rail.type.value.starts_with("decor.tree_")) {
            continue;
        }
        ++trees;
        species.insert(rail.type.value);
        seeds.insert(rail.seed);
        require(rail.seed != 0 && rail.type.value != "decor.tree_random", "concrete seeded tree");
        auto others = rails;
        require(others.remove(rail.id) &&
                    railway::preparePlacement(catalog, others, rail.type, rail.pose).has_value(),
                "every town tree at a valid place");
        const double x = static_cast<double>(rail.pose.x) / railway::kPoseScale;
        const double z = static_cast<double>(rail.pose.z) / railway::kPoseScale;
        require(std::abs(x + 8.0) > 5.0 || std::abs(z) > 8.0, "bridge kept in view");
    }
    require(trees == 83 && species.size() == 7 && seeds.size() == trees,
            "83 trees of seven species with distinct seeds");
    // Trois droits pontés en hauteur au-dessus de la rue principale (Z = 0), une pile à chaque
    // about, à 3 unités de l'axe de la rue : la chaussée de 4 unités reste libre.
    std::size_t bridged = 0;
    for (const auto &rail : rails.rails()) {
        if (rail.bridged) {
            ++bridged;
            require(rail.pose.altitude == railway::kStoreyPlates, "bridge at one storey");
        }
    }
    const auto layout = railway::computeBridgeLayout(catalog, rails.rails());
    require(bridged == 3 && layout.spanCount == 1 && layout.abutments.size() == 2,
            "one three-straight span over the main street");
    for (const auto &abutment : layout.abutments) {
        require(std::abs(std::abs(abutment.point.z) - 3.0) < 1e-5 &&
                    std::abs(abutment.point.x + 8.0) < 1e-5,
                "piers beside the main street, not on it");
    }
    require(!railway::findSupportConflict(catalog, {}, rails.rails()),
            "a support or a pier cuts a road");
    // Deux tours de train : 33 droits, 20 rampes, 16 courbes R40 et le passage à niveau.
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "town network");
    const double lap = 53 * 2.0 + 16 * 5.0 * std::numbers::pi / 8 + 6.0;
    runLaps(catalog, rails, network, rails.rails().front().id, lap);
    // Vapeur, tender et premier wagon (N2.2) : rampes, pont et passage à niveau.
    runLaps(catalog, rails, network, rails.rails().front().id, lap,
            simulation::LocomotiveKind::Steam, 1);
}

/**
 * @brief Recette P6.B sur le circuit par défaut : cinq minutes de circulation continue avec le
 *        premier wagon, entrée dans la voie de garage par la branche déviée, arrêt au bout,
 *        marche arrière jusqu'à la boucle, retour de l'aiguillage et nouveau tour.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDemoSession(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeDemoCircuit(catalog), "demo circuit");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    const auto all = rails.rails();
    const auto turnout =
        std::ranges::find(all, std::string("rail.turnout_r40_left"),
                          [](const railway::PlacedRail &rail) { return rail.type.value; });
    require(turnout != all.end(), "turnout missing");
    // Les six dernières pièces posées forment la voie de garage : courbe puis cinq droits.
    std::vector<core::InstanceId> siding;
    for (std::size_t index = all.size() - 6; index < all.size(); ++index) {
        siding.push_back(all[index].id);
    }
    const auto onSiding = [&siding](core::InstanceId rail) {
        return std::ranges::find(siding, rail) != siding.end();
    };
    simulation::Simulation sim;
    // Comme la session : le train complet sur le premier rail qui peut le porter.
    bool placed = false;
    for (const auto &rail : all) {
        if (sim.placeTrain(rail.id, catalog, rails, network, 1)) {
            placed = true;
            break;
        }
    }
    require(placed && sim.train()->wagonCount() == 1, "train with its first wagon placed");
    const auto run = [&](double seconds, const auto &check) {
        const int steps = static_cast<int>(seconds / core::FrameClock::kStepSeconds);
        for (int step = 0; step < steps; ++step) {
            sim.step(catalog, rails, network);
            require((sim.train() != nullptr), "train removed from the demo circuit");
            requireCoupled(requireValue(
                sim.train()->vehicleInstances(catalog, rails, network, &sim.turnouts()), "parts"));
            check(step);
        }
    };
    for (int press = 0; press < 20; ++press) {
        sim.accelerateTrain();
    }
    // Cinq minutes de circulation continue, aiguillage sur la voie directe : jamais d'arrêt ni
    // de voie de garage.
    run(300.0, [&](int step) {
        if (step > 240) {
            require(sim.train()->speed() == simulation::kTrainMaxSpeed,
                    "train stopped on the loop");
        }
        require(!onSiding(sim.train()->cursor().rail), "train entered the siding by itself");
    });
    require(sim.train()->odometer() > 0.95 * 300.0 * simulation::kTrainMaxSpeed,
            "five minutes of continuous running");

    // Branche déviée : dès que le train ne couvre plus l'aiguillage, le joueur le bascule ; il
    // ralentit à six crans, sans quoi il déraillerait au bout de la voie de garage (N3.6).
    sim.decelerateTrain();
    sim.decelerateTrain();
    bool switched = false;
    run(30.0, [&](int) {
        if (!switched) {
            switched = sim.toggleTurnout(turnout->id, catalog, rails, network).has_value();
        }
    });
    require(switched, "turnout switched to the siding");
    // Le train entre dans la voie de garage et s'arrête seul au bout, wagon compris.
    bool stopped = false;
    run(60.0, [&](int) {
        stopped = stopped || (sim.train()->speed() == 0.0 && onSiding(sim.train()->cursor().rail));
    });
    require(stopped && sim.train()->targetSpeed() == 0.0 &&
                sim.train()->cursor().rail == siding.back(),
            "train stopped at the open end of the siding");
    for (const auto rail : sim.train()->occupiedRails(catalog, rails, network, &sim.turnouts())) {
        require(onSiding(rail), "the whole train fits on the siding");
    }

    // Marche arrière : le train ressort, wagon en tête, et retrouve la boucle par l'aiguillage
    // pris en talon par sa branche déviée.
    for (int press = 0; press < 20; ++press) {
        sim.decelerateTrain();
    }
    bool backOnLoop = false;
    run(20.0, [&](int) {
        const auto covered =
            sim.train()->occupiedRails(catalog, rails, network, &sim.turnouts(), 1.0, 1.0);
        backOnLoop = backOnLoop || std::ranges::none_of(covered, [&](core::InstanceId rail) {
                         return onSiding(rail) || rail == turnout->id;
                     });
    });
    require(backOnLoop && sim.train()->speed() < 0.0, "train reversed out of the siding");

    // Aiguillage remis sur la voie directe, puis nouveau tour complet sans arrêt.
    require(sim.toggleTurnout(turnout->id, catalog, rails, network).has_value(),
            "turnout switched back once the train is clear");
    sim.stopTrain();
    for (int press = 0; press < 20; ++press) {
        sim.accelerateTrain();
    }
    const double before = sim.train()->odometer();
    run(40.0, [&](int) {
        require(!onSiding(sim.train()->cursor().rail), "train went back into the siding");
    });
    const double lap = 32 * 2.0 + 40 * 5.0 * std::numbers::pi / 8 + 3 * 2 * 2.0;
    require(sim.train()->speed() == simulation::kTrainMaxSpeed &&
                sim.train()->odometer() - before > lap,
            "train runs a full lap forward again");
}

} // namespace

/**
 * @brief Construit le circuit, vérifie qu'il est fermé et y fait rouler un train.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si le circuit et la circulation sont conformes.
 */
int main(int argc, char **argv) {
    try {
        using namespace tinytracks;
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = railway::parseRailCatalog(source);
        const auto rails = requireValue(railway::makeDemoCircuit(catalog), "demo circuit");
        require(rails.size() == 80 && countType(rails, "rail.straight") == 35 &&
                    countType(rails, "rail.curve_r40") == 41 &&
                    countType(rails, "rail.crossing_90") == 3 &&
                    countType(rails, "rail.turnout_r40_left") == 1,
                "unexpected demo circuit composition");
        const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
        // 167 ports : 83 raccords et une seule extrémité libre, le bout de la voie de garage.
        require(network.externalCount() == 83, "demo circuit must have exactly one free end");
        // Aucune pièce de la voie de garage ne chevauche la boucle : chacune se reposerait.
        const auto all = rails.rails();
        for (std::size_t index = all.size() - 6; index < all.size(); ++index) {
            auto others = rails;
            require(others.remove(all[index].id).has_value(), "remove siding rail");
            require(railway::preparePlacement(catalog, others, all[index].type, all[index].pose)
                        .has_value(),
                    "siding overlaps the loop");
        }

        // Longueur d'un tour : droits (l'aiguillage en vaut deux), courbes, et chaque croisement
        // traversé deux fois.
        const double lap = 32 * 2.0 + 40 * 5.0 * std::numbers::pi / 8 + 3 * 2 * 2.0;
        auto train = requireValue(
            simulation::Train::placeOnRail(rails.rails().front().id, catalog, rails, network),
            "train placement");
        for (int press = 0; press < 20; ++press) {
            train.accelerate();
        }
        const double dt = 1.0 / 60.0;
        const int steps = static_cast<int>(2.5 * lap / simulation::kTrainMaxSpeed / dt);
        for (int step = 0; step < steps; ++step) {
            require(train.step(dt, catalog, rails, network), "train left the demo circuit");
            if (step > 240) {
                require(train.speed() == simulation::kTrainMaxSpeed, "train stopped on the loop");
            }
        }
        require(train.odometer() > 2.0 * lap, "train did not complete two laps");
        std::cout << "Demo circuit: 80 pieces, loop and siding, train laps: PASS\n";
        checkDemoSession(catalog);
        std::cout << "Demo session: 5 min with first wagon, siding, open end, reverse: PASS\n";
        checkInfinityLoop(catalog);
        checkInfinityLoop(catalog, simulation::LocomotiveKind::Steam);
        std::cout << "Infinity loop: 106 pieces, bridged span, train over and under: PASS\n";
        checkConcentric(catalog);
        std::cout << "Concentric R40/R56: 56 pieces, R56 bridge, train laps: PASS\n";
        checkCurves(catalog);
        checkTown(catalog);
        std::cout << "TrixBrix curves R32 to R120: 248 pieces, concentric, train laps: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
