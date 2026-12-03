/**
 * @file road_test.cpp
 * @brief Recette sans GPU des routes (P8.A2) : définitions du catalogue et refus, virages aux
 *        rayons des courbes ferroviaires, raccords entre routes seulement, pose au sol, refus de
 *        chevauchement avec un rail, réseau et train indifférents, cycle des feux tricolores,
 *        lampes positionnées, passage à niveau (raccords, train, barrières, feux clignotants),
 *        enregistrement et circuit de recette.
 */
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "editor_helpers.hpp"
#include "persistence/circuit_file.hpp"
#include "railway/bridges.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/road.hpp"
#include "require_value.hpp"
#include "simulation/train.hpp"
#include "world/level_crossing.hpp"
#include "world/traffic_light.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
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
 * @brief Retrouve une définition par son identifiant.
 * @param catalog Catalogue réel.
 * @param id Identifiant stable du type.
 * @return Définition trouvée.
 */
const tinytracks::railway::CatalogPiece &pieceOf(const tinytracks::railway::RailCatalog &catalog,
                                                 std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    require(found != catalog.pieces.end(), "piece missing");
    return *found;
}

/**
 * @brief Construit une pose à partir de coordonnées en unités.
 * @param x Abscisse du pivot.
 * @param z Ordonnée au sol du pivot.
 * @param altitude Altitude en plaques.
 * @param heading Cap en pas de 11,25 degrés.
 * @return Pose quantifiée.
 */
tinytracks::railway::RailPose pose(double x, double z, tinytracks::railway::Plates altitude,
                                   unsigned heading) {
    return {static_cast<std::int64_t>(std::llround(x * tinytracks::railway::kPoseScale)),
            static_cast<std::int64_t>(std::llround(z * tinytracks::railway::kPoseScale)), altitude,
            heading};
}

/**
 * @brief Compare deux poses champ par champ.
 * @param first Première pose.
 * @param second Seconde pose.
 * @return Vrai si position, altitude et cap sont identiques.
 */
bool samePose(tinytracks::railway::RailPose first, tinytracks::railway::RailPose second) {
    return first.x == second.x && first.z == second.z && first.altitude == second.altitude &&
           first.heading == second.heading;
}

/**
 * @brief Vérifie les cinq routes du catalogue et le refus de définitions incohérentes.
 * @param catalog Catalogue réel.
 * @param source Texte JSON du catalogue, muté pour les refus.
 * @return Aucun (void).
 */
void checkCatalog(const tinytracks::railway::RailCatalog &catalog, const std::string &source) {
    using namespace tinytracks;
    const std::vector<std::pair<std::string_view, std::size_t>> expected{{"road.straight", 2},
                                                                         {"road.curve", 2},
                                                                         {"road.cross_lights", 4},
                                                                         {"road.tee_stop", 3},
                                                                         {"road.roundabout", 4}};
    for (const auto &[id, ports] : expected) {
        const auto &piece = pieceOf(catalog, id);
        require(railway::isRoad(piece) && piece.routes.empty() && piece.ports.size() == ports &&
                    std::ranges::all_of(piece.ports,
                                        [](const railway::CatalogPort &port) {
                                            return port.geometry.gauge == railway::kRoadGauge &&
                                                   port.geometry.altitude == 0;
                                        }),
                "road definition");
        require(tinytracks::testing::paletteIndex(id).has_value(), "road in the palette");
    }
    const auto &cross = pieceOf(catalog, "road.cross_lights");
    require(cross.trafficLights.size() == 4 &&
                std::ranges::count(cross.trafficLights, 0U, &railway::TrafficHead::axis) == 2,
            "four traffic heads on two axes");
    require(pieceOf(catalog, "road.tee_stop").trafficLights.empty(), "no light at the stop");
    // Virages aux rayons et angles des courbes ferroviaires : même port de sortie que le rail.
    for (const std::string_view studs : {"32", "40", "56", "72", "88", "104", "120"}) {
        const auto &railCurve = pieceOf(catalog, std::string("rail.curve_r") + std::string(studs));
        const auto &roadCurve = pieceOf(catalog, std::string("road.curve_r") + std::string(studs));
        const auto &railExit = railCurve.ports[1].geometry;
        const auto &roadExit = roadCurve.ports[1].geometry;
        require(railway::isRoad(roadCurve) && roadExit.heading == railExit.heading &&
                    std::abs(roadExit.point.x - railExit.point.x) < 1e-9 &&
                    std::abs(roadExit.point.z - railExit.point.z) < 1e-9 &&
                    tinytracks::testing::paletteIndex(roadCurve.id).has_value(),
                "road bend follows its rail curve");
    }
    // Passage à niveau : voie ferrée entry → exit, route west → east, deux lisses, quatre feux.
    const auto &crossing = pieceOf(catalog, "rail.level_crossing");
    require(railway::isLevelCrossing(crossing) && railway::groundOnly(crossing) &&
                crossing.ports.size() == 4 && crossing.routes.size() == 1 &&
                crossing.ports[0].geometry.gauge == catalog.gauge &&
                crossing.ports[1].geometry.gauge == catalog.gauge &&
                crossing.ports[2].geometry.gauge == railway::kRoadGauge &&
                crossing.ports[3].geometry.gauge == railway::kRoadGauge &&
                crossing.barriers.size() == 2 && crossing.warningLights.size() == 4 &&
                tinytracks::testing::paletteIndex(crossing.id).has_value(),
            "level crossing definition");
    const auto &curve = pieceOf(catalog, "road.curve");
    require(std::abs(curve.ports[1].geometry.point.x - 6.0) < 1e-9 &&
                std::abs(curve.ports[1].geometry.point.z + 6.0) < 1e-9 &&
                curve.ports[1].geometry.heading == 8,
            "quarter-turn road bend of radius 6");

    const auto document = nlohmann::json::parse(source);
    const auto mutated = [&document](std::string_view id,
                                     const std::function<void(nlohmann::json &)> &change) {
        auto copy = document;
        for (auto &piece : copy.at("pieces")) {
            if (piece.at("id").get<std::string>() == id) {
                change(piece);
            }
        }
        return copy.dump();
    };
    const std::vector<std::string> refused{
        mutated("road.straight", [](nlohmann::json &p) { p["ports"][1]["point"][1] = -3.0; }),
        mutated("road.straight", [](nlohmann::json &p) { p["ports"][1]["altitude_plates"] = 4; }),
        mutated("road.straight", [](nlohmann::json &p) { p["geometry"]["width"] = 3.0; }),
        mutated("road.straight", [](nlohmann::json &p) { p["geometry"]["shape"] = "spiral"; }),
        mutated("road.straight",
                [](nlohmann::json &p) {
                    p["routes"].push_back(
                        {{"id", "main"}, {"from", "entry"}, {"to", "exit"}, {"state", "always"}});
                }),
        mutated("road.tee_stop", [](nlohmann::json &p) { p["ports"].erase(2); }),
        mutated("road.straight",
                [&document](nlohmann::json &p) {
                    for (const auto &other : document.at("pieces")) {
                        if (other.at("id") == "road.cross_lights") {
                            p["traffic_lights"] = other.at("traffic_lights");
                        }
                    }
                }),
        mutated("road.cross_lights", [](nlohmann::json &p) { p.erase("traffic_lights"); }),
        mutated("road.cross_lights", [](nlohmann::json &p) { p["traffic_lights"][0]["axis"] = 1; }),
        mutated("road.cross_lights",
                [](nlohmann::json &p) {
                    auto &lamps = p["traffic_lights"][0]["lamps"];
                    std::swap(lamps[0], lamps[2]);
                }),
        mutated("road.straight", [](nlohmann::json &p) { p["id"] = "rail.road_straight"; }),
        mutated("road.curve_r32", [](nlohmann::json &p) { p["geometry"]["radius"] = 2.0; }),
        mutated("rail.level_crossing", [](nlohmann::json &p) { p["barriers"].erase(1); }),
        mutated("rail.level_crossing", [](nlohmann::json &p) { p["routes"][0]["to"] = "east"; }),
        mutated("rail.level_crossing",
                [](nlohmann::json &p) { p["ports"][1]["altitude_plates"] = 4; }),
        mutated("rail.level_crossing", [](nlohmann::json &p) { p["warning_lights"] = {}; }),
        mutated("rail.level_crossing",
                [](nlohmann::json &p) { p["barriers"][0]["pivot"][1] = 0.0; }),
        mutated("rail.straight",
                [&document](nlohmann::json &p) {
                    for (const auto &other : document.at("pieces")) {
                        if (other.at("id").get<std::string>() == "rail.level_crossing") {
                            p["barriers"] = other.at("barriers");
                        }
                    }
                }),
    };
    for (const auto &text : refused) {
        bool rejected = false;
        try {
            static_cast<void>(railway::parseRailCatalog(text));
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected, "invalid road definition refused");
    }
}

/**
 * @brief Vérifie la pose des routes : raccord entre routes, aucun raccord ni refus près d'un
 *        rail, chevauchement d'un rail refusé, routes au sol seulement, pas de pont, réseau et
 *        train indifférents.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkPlacement(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const core::TypeId straight{"road.straight"};
    railway::PlacedRailList list;
    const auto first = requireValue(list.add(straight, pose(10.0, 0.0, 0, 0)), "road");
    // Une droite approchée de la sortie (10, -4) s'y aimante exactement.
    const auto snapped =
        requireValue(railway::preparePlacement(catalog, list, straight, pose(10.2, -4.3, 0, 0)),
                     "road snaps to road");
    require(snapped.snappedTo == first && samePose(snapped.pose, pose(10.0, -4.0, 0, 0)),
            "road continues the road");
    // Un rail droit au bout de la route ne s'y raccorde pas, et l'inverse non plus.
    const auto rail =
        requireValue(railway::preparePlacement(catalog, list, core::TypeId{"rail.straight"},
                                               pose(10.0, -4.2, 0, 0)),
                     "rail beside a road end is a free placement");
    require(!rail.snappedTo && samePose(rail.pose, pose(10.0, -4.2, 0, 0)),
            "rail not snapped to road");
    railway::PlacedRailList tracks;
    static_cast<void>(
        requireValue(tracks.add(core::TypeId{"rail.straight"}, pose(0.0, 0.0, 0, 0)), "rail"));
    const auto road =
        requireValue(railway::preparePlacement(catalog, tracks, straight, pose(0.0, -2.2, 0, 0)),
                     "road beside a rail end is a free placement");
    require(!road.snappedTo, "road not snapped to rail");
    const auto across = railway::preparePlacement(catalog, tracks, straight, pose(0.0, 1.0, 0, 0));
    require(!across && across.error() == railway::RailEditError::Overlap,
            "a road over a track is refused");
    const auto raised = railway::preparePlacement(catalog, list, straight, pose(30.0, 0.0, 40, 0));
    require(!raised && raised.error() == railway::RailEditError::InvalidPose,
            "roads stay on the ground");
    require(!railway::bridgeEligibility(pieceOf(catalog, "road.straight"), pose(0.0, 0.0, 0, 0)),
            "a road is never a bridge");
    // Une route au bout d'un rail : aucun raccord dans le graphe, pas de train sur la route.
    const auto roadId = requireValue(tracks.add(straight, road.pose), "road beside rail");
    const auto network = requireValue(railway::buildRailNetwork(catalog, tracks), "network");
    require(network.externalCount() == 0, "no rail-road connection in the network");
    require(!simulation::Train::placeOnRail(roadId, catalog, tracks, network),
            "no train on a road");
}

/**
 * @brief Vérifie le passage à niveau posé : raccord d'un rail sur sa voie et d'une route sur sa
 *        chaussée, jamais l'inverse ; au sol seulement ; train qui le traverse ; lisses et feux
 *        qui suivent la pièce ; alarme, mouvement des lisses et clignotement.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkLevelCrossing(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const core::TypeId crossingType{"rail.level_crossing"};
    const core::TypeId railType{"rail.straight"};
    const core::TypeId roadType{"road.straight"};
    railway::PlacedRailList list;
    const auto crossingId = requireValue(list.add(crossingType, pose(0.0, 0.0, 0, 0)), "crossing");
    // Un droit ferroviaire s'aimante à la sortie de la voie (0, -6), une route au port est (3, -3).
    const auto rail =
        requireValue(railway::preparePlacement(catalog, list, railType, pose(0.1, -6.2, 0, 0)),
                     "rail on the crossing track");
    require(rail.snappedTo == crossingId && samePose(rail.pose, pose(0.0, -6.0, 0, 0)),
            "rail continues the crossing track");
    const auto road =
        requireValue(railway::preparePlacement(catalog, list, roadType, pose(3.2, -3.1, 0, 8)),
                     "road on the crossing road");
    require(road.snappedTo == crossingId && samePose(road.pose, pose(3.0, -3.0, 0, 8)),
            "road continues the crossing road");
    const auto raised =
        railway::preparePlacement(catalog, list, crossingType, pose(30.0, 0.0, 40, 0));
    require(!raised && raised.error() == railway::RailEditError::InvalidPose,
            "level crossings stay on the ground");
    // Droit, passage à niveau, droit : la voie est continue et le train s'y pose.
    railway::PlacedRailList line;
    static_cast<void>(requireValue(line.add(railType, pose(0.0, 2.0, 0, 0)), "rail before"));
    const auto middle = requireValue(line.add(crossingType, pose(0.0, 0.0, 0, 0)), "crossing");
    static_cast<void>(requireValue(line.add(railType, pose(0.0, -6.0, 0, 0)), "rail after"));
    static_cast<void>(requireValue(line.add(roadType, pose(3.0, -3.0, 0, 8)), "road beside"));
    const auto network = requireValue(railway::buildRailNetwork(catalog, line), "network");
    require(network.externalCount() == 3, "rail, crossing, rail and road joined");
    require(simulation::Train::placeOnRail(middle, catalog, line, network).has_value(),
            "train on the level crossing");

    // Géométrie monde : centre au milieu de la voie, lisses et feux tournés avec la pièce.
    const auto &piece = pieceOf(catalog, "rail.level_crossing");
    const auto center = requireValue(railway::crossingCenter(piece, pose(5.0, 1.0, 0, 8)), "c");
    require(std::abs(center.x - 8.0) < 1e-9 && std::abs(center.z - 1.0) < 1e-9,
            "center three units along the track");
    require(!railway::crossingCenter(pieceOf(catalog, "road.straight"), pose(0, 0, 0, 0)),
            "no center for a road");
    const auto still = railway::crossingBarriers(piece, pose(0.0, 0.0, 0, 0));
    const auto turned = railway::crossingBarriers(piece, pose(0.0, 0.0, 0, 8));
    require(still.size() == 2 && still[0].heading == 0 && still[1].heading == 16 &&
                turned[0].heading == 8 && turned[1].heading == 24 &&
                std::abs(turned[0].pivot.x + still[0].pivot.z) < 1e-9 &&
                std::abs(turned[0].pivot.z - still[0].pivot.x) < 1e-9,
            "barriers turn with the crossing");
    // Lisse baissée : elle couvre la voie entrante de la route, à droite de la circulation.
    require(still[0].pivot.x < -0.5 && still[0].pivot.z > -1.0 &&
                still[0].pivot.z - still[0].length < -2.5,
            "west barrier closes the incoming lane");
    require(railway::crossingLights(piece, pose(0, 0, 0, 0)).size() == 4, "four warning lights");

    // Automatisme : alarme à moins de kCrossingWarnDistance, lisses en 1,5 s, feux alternés.
    const std::array near{core::Vec3{0.0, 0.0, 8.5}};
    const std::array far{core::Vec3{0.0, 0.0, 9.5}};
    require(world::trainNearCrossing(0.0, 0.0, near, world::kCrossingWarnDistance) &&
                !world::trainNearCrossing(0.0, 0.0, far, world::kCrossingWarnDistance) &&
                !world::trainNearCrossing(0.0, 0.0, {}, world::kCrossingWarnDistance),
            "alarm when the train is near");
    double closure = 0.0;
    closure = world::moveBarrier(closure, true, 0.75);
    require(std::abs(closure - 0.5) < 1e-9, "half closed after 0.75 s");
    closure = world::moveBarrier(closure, true, 10.0);
    require(closure == 1.0, "fully closed");
    closure = world::moveBarrier(closure, false, 0.3);
    require(std::abs(closure - 0.8) < 1e-9, "rising after the train");
    require(world::moveBarrier(0.4, true, std::nan("")) == 0.4 &&
                world::moveBarrier(0.4, true, -1.0) == 0.4,
            "no movement without elapsed time");
    require(world::warningLampLit(0, 0.1, true) && !world::warningLampLit(1, 0.1, true) &&
                !world::warningLampLit(0, 0.6, true) && world::warningLampLit(1, 0.6, true) &&
                !world::warningLampLit(0, 0.1, false) && !world::warningLampLit(1, 0.6, false),
            "lamps of a pair flash in turn while active");
}

/**
 * @brief Vérifie le cycle des feux : vert, orange puis rouge, axes en alternance, jamais deux
 *        axes ouverts à la fois, rouge pour un temps non fini ou un axe inconnu.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCycle() {
    using tinytracks::world::TrafficColor;
    using tinytracks::world::trafficLightColor;
    require(tinytracks::world::kTrafficCycleSeconds == 20.0, "twenty-second cycle");
    require(trafficLightColor(0, 0.0) == TrafficColor::Green &&
                trafficLightColor(0, 7.0) == TrafficColor::Amber &&
                trafficLightColor(0, 12.0) == TrafficColor::Red &&
                trafficLightColor(1, 0.0) == TrafficColor::Red &&
                trafficLightColor(1, 11.0) == TrafficColor::Green &&
                trafficLightColor(1, 17.0) == TrafficColor::Amber &&
                trafficLightColor(0, 20.5) == TrafficColor::Green &&
                trafficLightColor(0, -12.0) == TrafficColor::Amber,
            "green, amber, red, axis after axis");
    for (int step = 0; step < 800; ++step) {
        const double seconds = step * 0.05;
        require(trafficLightColor(0, seconds) == TrafficColor::Red ||
                    trafficLightColor(1, seconds) == TrafficColor::Red,
                "never both axes open");
    }
    require(trafficLightColor(0, std::nan("")) == TrafficColor::Red &&
                trafficLightColor(2, 0.0) == TrafficColor::Red,
            "red by default");
}

/**
 * @brief Vérifie les lampes d'un carrefour posé : douze lampes qui tournent avec la pièce, rouge
 *        en haut, têtes face à leur arrivée.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkLamps(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto &cross = pieceOf(catalog, "road.cross_lights");
    const auto still = railway::roadLamps(cross, pose(0.0, 0.0, 0, 0));
    require(still.size() == 12 && still[0].color == 0 && still[2].color == 2 &&
                still[0].position.y > still[1].position.y &&
                still[1].position.y > still[2].position.y,
            "twelve lamps, red on top");
    // Chaque lampe reste dans le carré du carrefour, à l'angle d'une arrivée.
    for (const auto &lamp : still) {
        require(std::abs(lamp.position.x) < 4.0 && lamp.position.z < 0.0 &&
                    lamp.position.z > -8.0 && std::abs(lamp.position.x) > 2.0 + 1e-9 &&
                    std::abs(lamp.position.z + 4.0) > 2.0 + 1e-9,
                "lamps on the corner sidewalks");
    }
    // Quart de tour autour du pivot puis translation : (x, z) devient (-z, x) + (5, -3).
    const auto turned = railway::roadLamps(cross, pose(5.0, -3.0, 0, 8));
    for (std::size_t index = 0; index < still.size(); ++index) {
        require(std::abs(turned[index].position.x - (5.0 - still[index].position.z)) < 1e-9 &&
                    std::abs(turned[index].position.z - (-3.0 + still[index].position.x)) < 1e-9 &&
                    turned[index].axis == still[index].axis,
                "lamps follow the piece");
    }
    require(railway::roadLamps(pieceOf(catalog, "road.roundabout"), pose(0, 0, 0, 0)).empty(),
            "no lamp on the roundabout");
}

/**
 * @brief Vérifie l'enregistrement d'un circuit routier : les routes reviennent à leur pose.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSave(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    static_cast<void>(requireValue(list.add(core::TypeId{"road.roundabout"}, pose(0.0, 0.0, 0, 0)),
                                   "roundabout"));
    static_cast<void>(requireValue(
        list.add(core::TypeId{"road.cross_lights"}, pose(0.0, -12.0, 0, 0)), "crossroads"));
    const railway::TurnoutBoard board;
    const auto text =
        persistence::serializeCircuit(persistence::captureCircuit(list, board, std::nullopt, {}));
    const auto restored =
        requireValue(persistence::restoreCircuit(
                         requireValue(persistence::parseCircuit(text), "parse"), catalog),
                     "restore");
    require(restored.rails.size() == 2 &&
                restored.rails.rails()[1].type.value == "road.cross_lights" &&
                samePose(restored.rails.rails()[1].pose, pose(0.0, -12.0, 0, 0)),
            "roads restored");
}

/**
 * @brief Vérifie le circuit de recette des routes : composition, boucle routière fermée sans
 *        chevauchement, routes et rails jamais raccordés, train posé sur l'ovale.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDemo(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto rails = requireValue(railway::makeRoadsDemoCircuit(catalog), "roads circuit");
    const auto count = [&rails](std::string_view type) {
        return std::ranges::count_if(rails.rails(), [type](const railway::PlacedRail &rail) {
            return rail.type.value == type;
        });
    };
    require(rails.size() == 46 && count("decor.street_lamp") == 4 && count("rail.straight") == 2 &&
                count("rail.curve_r40") == 16 && count("rail.level_crossing") == 2 &&
                count("road.straight") == 15 && count("road.curve") == 4 &&
                count("road.cross_lights") == 1 && count("road.tee_stop") == 1 &&
                count("road.roundabout") == 1,
            "roads circuit composition");
    require(!railway::findSupportConflict(catalog, {}, rails.rails()), "no support on the ground");
    // Toutes les pièces sont posables les unes à côté des autres : l'éditeur les accepte.
    editor::EditorController editor;
    require(editor.load(catalog, rails), "editor accepts the roads circuit");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    // Ovale : 20 raccords ; routes : 18 sur la boucle, 2 vers les impasses et 4 autour des
    // passages à niveau ; aucun raccord entre une route et un rail.
    require(network.externalCount() == 20 + 24, "rail and road joints, none mixed");
    require(
        simulation::Train::placeOnRail(rails.rails()[0].id, catalog, rails, network).has_value(),
        "train on the oval");
}

} // namespace

/**
 * @brief Exécute la recette des routes.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue réel en premier argument.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkCatalog(catalog, source);
        checkPlacement(catalog);
        checkLevelCrossing(catalog);
        checkCycle();
        checkLamps(catalog);
        checkSave(catalog);
        checkDemo(catalog);
        std::cout << "Roads: catalog, snapping, ground only, overlap, network, traffic lights, "
                     "lamps, level crossing, save, demo circuit: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
