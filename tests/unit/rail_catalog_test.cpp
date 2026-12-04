/**
 * @file rail_catalog_test.cpp
 * @brief Recette du chargement métier des définitions ferroviaires partagées.
 */
#include "railway/rail_catalog.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

/** @brief Fonctions locales de la recette du catalogue. */
namespace {

/**
 * @brief Exige une propriété du catalogue.
 * @param condition Résultat du contrôle.
 * @param message Message en cas d'échec.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Vérifie que le parseur refuse une mutation invalide.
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
 * @brief Charge le vrai catalogue et vérifie les erreurs de contrat sans GPU.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si les tests réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        require(catalog.pieces.size() == 47, "expected forty-seven kit pieces");
        // Aiguillages simples des autres rayons (N5.1) après les arbres : trois ports, deux états.
        for (std::size_t index = 35; index < 47; ++index) {
            const auto &turnout = catalog.pieces[index];
            require(turnout.family == "turnout" && turnout.ports.size() == 3 &&
                        turnout.states.size() == 2 && turnout.routes.size() == 2 &&
                        !turnout.divergingModelPath.empty(),
                    "simple turnout contract");
        }
        // Arbres (N4) : sept essences puis la tuile « au hasard », décors sans port ni lumière.
        for (std::size_t index = 27; index < 35; ++index) {
            const auto &tree = catalog.pieces[index];
            require(tree.id.starts_with("decor.tree_") && tinytracks::railway::isDecor(tree) &&
                        tree.ports.empty() && tree.routes.empty() && tree.bulbs.empty() &&
                        tree.nightLights.empty() && tree.footprint.size() >= 3,
                    "tree decor contract");
        }
        // Lampadaire (P8.B2) : décor sans guirlande, une lanterne allumée la nuit.
        const auto &lamp = catalog.pieces[26];
        require(lamp.id == "decor.street_lamp" && tinytracks::railway::isDecor(lamp) &&
                    lamp.bulbs.empty() && lamp.nightLights.size() == 1 &&
                    lamp.nightLights[0][1] > 2.0,
                "street lamp decor contract");
        // Routes (P8.A2) : douze pièces en fin de catalogue, ports réservés aux routes, puis le
        // passage à niveau.
        require(tinytracks::railway::isLevelCrossing(catalog.pieces[25]), "level crossing last");
        for (std::size_t index = 13; index < 25; ++index) {
            const auto &road = catalog.pieces[index];
            require(tinytracks::railway::isRoad(road) && road.routes.empty() &&
                        road.ports.front().geometry.gauge == tinytracks::railway::kRoadGauge,
                    "road contract");
        }
        // Sapin de Noël (P8.A1) : décor sans port ni route, ampoules et boîtier de guirlande.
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
        // Les deux aiguillages sont symétriques par rapport à la voie directe.
        const auto &left = catalog.pieces[2].ports[2].geometry;
        const auto &right = catalog.pieces[3].ports[2].geometry;
        require(left.point.x < 0 && left.point.x == -right.point.x &&
                    left.point.z == right.point.z && left.heading + right.heading == 32,
                "left turnout is not the mirror of the right turnout");
        const auto &crossing = catalog.pieces[4];
        require(crossing.family == "crossing" && crossing.ports.size() == 4 &&
                    crossing.routes.size() == 2 && crossing.mobileNodes.empty(),
                "crossing contract");
        // Rampe P6.D : droit de 2 unités dont la sortie est 4 plaques plus haut (10 %).
        const auto &ramp = catalog.pieces[5];
        require(ramp.id == "rail.ramp" && ramp.family == "straight" &&
                    ramp.modelPath == "assets/models/ramp.glb" && ramp.ports.size() == 2 &&
                    ramp.ports[0].geometry.altitude == 0 && ramp.ports[1].geometry.altitude == 4 &&
                    ramp.routes.size() == 1 && ramp.routes[0].risePlates == 4 &&
                    ramp.ports[1].geometry.point.z == catalog.pieces[0].ports[1].geometry.point.z,
                "ramp contract");
        // Courbe R56 (P6.H) : même angle que la R40, rayon 7 au lieu de 5, d'où une sortie
        // homothétique de rapport 7/5 et la même tangente.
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
        std::cout << "Rail catalog runtime: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
