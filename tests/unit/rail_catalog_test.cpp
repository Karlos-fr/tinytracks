/**
 * @file rail_catalog_test.cpp
 * @brief Recette du chargement mÃ©tier des dÃ©finitions ferroviaires partagÃ©es.
 */
#include "railway/rail_catalog.hpp"
#include "railway/turnout_board.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

/** @brief Fonctions locales de la recette du catalogue. */
namespace {

/**
 * @brief Exige une propriÃ©tÃ© du catalogue.
 * @param condition RÃ©sultat du contrÃ´le.
 * @param message Message en cas d'Ã©chec.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief VÃ©rifie que le parseur refuse une mutation invalide.
 * @param document Copie du catalogue JSON.
 * @param message Diagnostic attendu en cas d'acceptation.
 * @return Aucun (void).
 */
void mustReject(const nlohmann::json &document, const char *message) {
    try {
        static_cast<void>(tinytracks::railway::parseRailCatalog(document.dump()));
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error(message);
}
} // namespace

/**
 * @brief Charge le vrai catalogue et vÃ©rifie les erreurs de contrat sans GPU.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return ZÃ©ro si les tests rÃ©ussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        // 63 pièces jusqu'à N5, puis les pièces de voie complexes N6.
        const std::size_t kitPieces = 93;
        require(catalog.pieces.size() == kitPieces, "unexpected kit piece count");
        // Traversées-jonctions (N6.1) : quatre ports, deux voies droites croisées, levier à deux
        // positions ; la double a deux jonctions, la simple une seule.
        for (std::size_t index = 63; index < 67; ++index) {
            const auto &slip = catalog.pieces[index];
            const bool twin = slip.id.starts_with("rail.slip_double");
            require(slip.id.starts_with("rail.slip_") && tinytracks::railway::isTurnout(slip) &&
                        slip.ports.size() == 4 && slip.routes.size() == (twin ? 4U : 3U) &&
                        slip.states == std::vector<std::string>{"straight", "diverging"} &&
                        slip.divergingRightModelPath.empty() &&
                        slip.divergingFarModelPath.empty() && slip.lever.z < 0.0 &&
                        slip.routes[1].from == "cross_entry" && slip.routes[1].segments.size() == 1,
                    "slip contract");
        }
        // Communications double et géantes (N6.2) : quatre positions (voies directes, une
        // diagonale, l'autre, les deux) et quatre poses ; deux voies (double) ou trois (géantes).
        for (std::size_t index = 67; index < 70; ++index) {
            const auto &crossover = catalog.pieces[index];
            const bool giant = crossover.id.starts_with("rail.crossover_giant");
            require(tinytracks::railway::isTurnout(crossover) &&
                        crossover.ports.size() == (giant ? 6U : 4U) &&
                        crossover.routes.size() == (giant ? 7U : 6U) &&
                        crossover.states == std::vector<std::string>{"straight", "diverging",
                                                                     "diverging_right",
                                                                     "diverging_far"} &&
                        !crossover.divergingRightModelPath.empty() &&
                        !crossover.divergingFarModelPath.empty(),
                    "double and giant crossover contract");
        }
        // Faisceaux (N6.3) : trois positions (voie directe, première voie, diagonale) puis les
        // aiguillages de faisceau à deux positions.
        for (std::size_t index = 70; index < 74; ++index) {
            const auto &yard = catalog.pieces[index];
            const bool ladder = !yard.id.starts_with("rail.yard_turnout");
            require(yard.id.starts_with("rail.yard_") && tinytracks::railway::isTurnout(yard) &&
                        yard.ports.size() == (ladder ? 4U : 3U) &&
                        yard.states.size() == (ladder ? 3U : 2U) &&
                        yard.divergingRightModelPath.empty() != ladder,
                    "yard contract");
        }
        // Virages compacts (N6.4) : quatre voies en quart de cercle, sorties parallèles au cap
        // 8 (droite) ou 24 (gauche), levier à quatre positions.
        for (std::size_t index = 74; index < 76; ++index) {
            const auto &compact = catalog.pieces[index];
            const bool right = compact.id.ends_with("_right");
            require(compact.id.starts_with("rail.compact_curve") &&
                        tinytracks::railway::isTurnout(compact) && compact.ports.size() == 5 &&
                        compact.states.size() == 4 &&
                        std::ranges::all_of(compact.ports.begin() + 1, compact.ports.end(),
                                            [right](const auto &port) {
                                                return port.geometry.heading == (right ? 8U : 24U);
                                            }),
                    "compact curve contract");
        }
        // Embranchements (N6.5) : T à deux quarts de cercle (sorties aux caps 24 et 8), puis
        // double Y à quatre sorties.
        for (std::size_t index = 76; index < 78; ++index) {
            const auto &tee = catalog.pieces[index];
            require(tee.id.starts_with("rail.tee_") && tinytracks::railway::isTurnout(tee) &&
                        tee.ports.size() == 3 && tee.ports[1].geometry.heading == 24 &&
                        tee.ports[2].geometry.heading == 8,
                    "tee contract");
        }
        const auto &doubleWye = catalog.pieces[78];
        require(doubleWye.id == "rail.double_wye_r40_r56" &&
                    tinytracks::railway::isTurnout(doubleWye) && doubleWye.ports.size() == 5 &&
                    doubleWye.states.size() == 4,
                "double wye contract");
        // Croisements N6.6 : routes toujours ouvertes, sans levier ni pose déviée ; deux routes
        // (45°, 22,5°, 90° long) ou quatre (étoile).
        for (std::size_t index = 79; index < 83; ++index) {
            const auto &crossing = catalog.pieces[index];
            const bool star = crossing.id == "rail.crossing_star";
            require(
                crossing.id.starts_with("rail.crossing_") && crossing.family == "crossing" &&
                    !tinytracks::railway::isTurnout(crossing) &&
                    crossing.ports.size() == (star ? 8U : 4U) &&
                    crossing.routes.size() == (star ? 4U : 2U) &&
                    crossing.divergingModelPath.empty() &&
                    std::ranges::all_of(crossing.routes,
                                        [](const auto &route) { return route.state == "always"; }),
                "N6 crossing contract");
        }
        // Croisements traversants N6.7 : une voie droite ou un arc coupé à angle droit en son
        // milieu par un arc du même rayon sur 45°, routes toujours ouvertes.
        for (std::size_t index = 83; index < 87; ++index) {
            const auto &crossing = catalog.pieces[index];
            const auto &cross = crossing.routes.back().segments;
            require((crossing.id.starts_with("rail.crossing_curve_r") ||
                     crossing.id.starts_with("rail.crossing_arcs_r")) &&
                        crossing.family == "crossing" &&
                        !tinytracks::railway::isTurnout(crossing) && crossing.ports.size() == 4U &&
                        crossing.routes.size() == 2U && cross.size() == 1U &&
                        cross.front().kind == tinytracks::railway::RouteSegmentKind::Arc &&
                        crossing.routes.front().state == "always",
                    "N6 through crossing contract");
        }
        // Entraxe réduit N6.8 : sorties parallèles à la voie directe, sur elle ou à 1,25 unité.
        for (std::size_t index = 87; index < 92; ++index) {
            const auto &close = catalog.pieces[index];
            const bool parallel = std::ranges::all_of(
                close.ports.begin() + 1, close.ports.end(), [](const auto &port) {
                    const double offset = std::abs(port.geometry.point.x);
                    return port.geometry.heading % 16 == 0 &&
                           (offset < 1e-9 || std::abs(offset - 1.25) < 1e-9);
                });
            require(close.id.starts_with("rail.close_") && tinytracks::railway::isTurnout(close) &&
                        parallel &&
                        close.states.size() == (close.id == "rail.close_three_way_r40" ? 3U : 2U),
                    "close spacing contract");
        }
        // Section de dételage N6.9 : droit de deux unités marqué comme dételeur.
        const auto &uncoupler = catalog.pieces[92];
        require(uncoupler.id == "rail.uncoupler" && uncoupler.family == "straight" &&
                    uncoupler.uncoupler && uncoupler.ports.size() == 2 &&
                    !catalog.pieces.front().uncoupler,
                "uncoupler contract");
        // Aiguillages simples des autres rayons (N5.1) aprÃ¨s les arbres : trois ports, deux Ã©tats.
        for (std::size_t index = 35; index < 47; ++index) {
            const auto &turnout = catalog.pieces[index];
            require(turnout.family == "turnout" && turnout.ports.size() == 3 &&
                        turnout.states.size() == 2 && turnout.routes.size() == 2 &&
                        !turnout.divergingModelPath.empty(),
                    "simple turnout contract");
        }
        // Variantes (N5.2 Ã  N5.5) : trois symÃ©triques, dix courbes, le triple puis deux communications.
        for (std::size_t index = 47; index < 63; ++index) {
            const auto &turnout = catalog.pieces[index];
            const bool threeWay = turnout.id == "rail.turnout_three_way_r40";
            const bool crossover = turnout.id.starts_with("rail.crossover_");
            require(tinytracks::railway::isTurnout(turnout) &&
                        turnout.states.size() == (threeWay ? 3U : 2U) &&
                        turnout.ports.size() == (threeWay || crossover ? 4U : 3U) &&
                        turnout.routes.size() == (threeWay || crossover ? 3U : 2U) &&
                        turnout.divergingRightModelPath.empty() != threeWay,
                    "turnout variant contract");
        }
        // Arbres (N4) : sept essences puis la tuile Â« au hasard Â», dÃ©cors sans port ni lumiÃ¨re.
        for (std::size_t index = 27; index < 35; ++index) {
            const auto &tree = catalog.pieces[index];
            require(tree.id.starts_with("decor.tree_") && tinytracks::railway::isDecor(tree) &&
                        tree.ports.empty() && tree.routes.empty() && tree.bulbs.empty() &&
                        tree.nightLights.empty() && tree.footprint.size() >= 3,
                    "tree decor contract");
        }
        // Lampadaire (P8.B2) : dÃ©cor sans guirlande, une lanterne allumÃ©e la nuit.
        const auto &lamp = catalog.pieces[26];
        require(lamp.id == "decor.street_lamp" && tinytracks::railway::isDecor(lamp) &&
                    lamp.bulbs.empty() && lamp.nightLights.size() == 1 &&
                    lamp.nightLights[0][1] > 2.0,
                "street lamp decor contract");
        // Routes (P8.A2) : douze piÃ¨ces en fin de catalogue, ports rÃ©servÃ©s aux routes, puis le
        // passage Ã  niveau.
        require(tinytracks::railway::isLevelCrossing(catalog.pieces[25]), "level crossing last");
        for (std::size_t index = 13; index < 25; ++index) {
            const auto &road = catalog.pieces[index];
            require(tinytracks::railway::isRoad(road) && road.routes.empty() &&
                        road.ports.front().geometry.gauge == tinytracks::railway::kRoadGauge,
                    "road contract");
        }
        // Sapin de NoÃ«l (P8.A1) : dÃ©cor sans port ni route, ampoules et boÃ®tier de guirlande.
        const auto &tree = catalog.pieces[12];
        require(tree.id == "decor.xmas_tree" && tinytracks::railway::isDecor(tree) &&
                    tree.ports.empty() && tree.routes.empty() && tree.bulbs.size() == 40 &&
                    tree.lever.x > 0.0 && !tinytracks::railway::isDecor(catalog.pieces[0]),
                "christmas tree decor contract");
        require(catalog.gauge == 625 && catalog.sleeperWidth == 1.0, "wrong dimensions");
        for (const std::size_t index : {2U, 3U}) {
            const auto &turnout = catalog.pieces[index];
            require(turnout.ports.size() == 3 && turnout.routes.size() == 2 &&
                        turnout.mobileNodes.size() == 4,
                    "turnout contract");
            require(turnout.modelPath.ends_with(".glb") &&
                        turnout.animatedModelPath.ends_with("_animated.glb") &&
                        turnout.divergingModelPath.ends_with("_diverging.glb"),
                    "turnout asset separation");
        }
        // Les deux aiguillages sont symÃ©triques par rapport Ã  la voie directe.
        const auto &left = catalog.pieces[2].ports[2].geometry;
        const auto &right = catalog.pieces[3].ports[2].geometry;
        require(left.point.x < 0 && left.point.x == -right.point.x &&
                    left.point.z == right.point.z && left.heading + right.heading == 32,
                "left turnout is not the mirror of the right turnout");
        const auto &crossing = catalog.pieces[4];
        require(crossing.family == "crossing" && crossing.ports.size() == 4 &&
                    crossing.routes.size() == 2 && crossing.mobileNodes.empty(),
                "crossing contract");
        // Rampe P6.D : droit de 2 unitÃ©s dont la sortie est 4 plaques plus haut (10 %).
        const auto &ramp = catalog.pieces[5];
        require(ramp.id == "rail.ramp" && ramp.family == "straight" &&
                    ramp.modelPath == "assets/models/ramp.glb" && ramp.ports.size() == 2 &&
                    ramp.ports[0].geometry.altitude == 0 && ramp.ports[1].geometry.altitude == 4 &&
                    ramp.routes.size() == 1 && ramp.routes[0].risePlates == 4 &&
                    ramp.ports[1].geometry.point.z == catalog.pieces[0].ports[1].geometry.point.z,
                "ramp contract");
        // Courbe R56 (P6.H) : mÃªme angle que la R40, rayon 7 au lieu de 5, d'oÃ¹ une sortie
        // homothÃ©tique de rapport 7/5 et la mÃªme tangente.
        const auto &r40 = catalog.pieces[1];
        const auto &r56 = catalog.pieces[6];
        const auto ratioX = static_cast<double>(r56.ports[1].geometry.point.x) /
                            static_cast<double>(r40.ports[1].geometry.point.x);
        const auto ratioZ = static_cast<double>(r56.ports[1].geometry.point.z) /
                            static_cast<double>(r40.ports[1].geometry.point.z);
        require(r56.id == "rail.curve_r56" && r56.family == "curve" &&
                    r56.modelPath == "assets/models/curve_r56.glb" && r56.ports.size() == 2 &&
                    r56.ports[1].geometry.heading == r40.ports[1].geometry.heading &&
                    ratioX > 1.4 - 1e-6 && ratioX < 1.4 + 1e-6 && ratioZ > 1.4 - 1e-6 &&
                    ratioZ < 1.4 + 1e-6,
                "R56 curve contract");
        auto json = nlohmann::json::parse(source);
        json["pieces"][5]["routes"][0]["rise_plates"] = 3;
        mustReject(json, "ramp rise differing from its ports accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][92]["geometry"]["uncoupler"] = "yes";
        mustReject(json, "non boolean uncoupler accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][1]["geometry"]["uncoupler"] = true;
        mustReject(json, "uncoupler outside a straight accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][0]["model"] = "../outside.glb";
        mustReject(json, "path traversal accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][1]["ports"][1]["heading"] = 32;
        mustReject(json, "invalid heading accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][2]["routes"][1]["to"] = "missing";
        mustReject(json, "dangling route accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][3]["states"] = nlohmann::json::array({"straight"});
        mustReject(json, "incomplete states accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][1]["id"] = json["pieces"][0]["id"];
        mustReject(json, "duplicate piece accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][2]["model"] = json["pieces"][2]["animated_model"];
        mustReject(json, "animated GLB accepted as static model");
        json = nlohmann::json::parse(source);
        json["pieces"][0]["footprint"][0][0] = 1000000000;
        mustReject(json, "out-of-range footprint accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][1]["ports"][1]["point"][0] = 0;
        mustReject(json, "inconsistent analytical exit accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][2]["ports"][2]["heading"] = 2;
        mustReject(json, "left turnout with a right-hand exit accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][3]["geometry"].erase("hand");
        mustReject(json, "turnout without hand accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][4]["ports"][2]["point"][1] = -0.9;
        mustReject(json, "off-centre crossing port accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][4]["routes"][1]["to"] = "exit";
        mustReject(json, "crossing route to the wrong port accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][4]["ports"].erase(3);
        mustReject(json, "three-port crossing accepted");
        // Pièces en réseau (N6) : route qui manque son port, état inconnu, pose en trop, levier
        // absent, champ de géométrie inconnu.
        json = nlohmann::json::parse(source);
        json["pieces"][63]["geometry"]["paths"][2][0][1] = 2.0;
        mustReject(json, "network route missing its port accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][63]["routes"][2]["state"] = "left";
        mustReject(json, "unknown network state accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][63]["diverging_far_model"] = "assets/models/x.glb";
        mustReject(json, "extra network pose accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][63]["geometry"].erase("lever");
        mustReject(json, "network turnout without lever accepted");
        json = nlohmann::json::parse(source);
        json["pieces"][63]["geometry"]["radius"] = 5.0;
        mustReject(json, "unknown network geometry field accepted");
        std::cout << "Rail catalog runtime: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
