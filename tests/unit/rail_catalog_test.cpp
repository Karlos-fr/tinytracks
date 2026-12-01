/**
 * @file rail_catalog_test.cpp
 * @brief Recette du chargement métier des définitions ferroviaires partagées.
 */
#include "railway/rail_catalog.hpp"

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
        require(catalog.pieces.size() == 4, "expected four reference pieces");
        require(catalog.gauge == 360 && catalog.sleeperWidth == .6, "wrong dimensions");
        require(catalog.pieces[2].ports.size() == 3 && catalog.pieces[2].routes.size() == 2 &&
                    catalog.pieces[2].mobileNodes.size() == 4,
                "turnout contract");
        require(catalog.pieces[2].modelPath.ends_with("-direct.glb") &&
                    catalog.pieces[2].animatedModelPath.ends_with("-anime.glb") &&
                    catalog.pieces[2].divergingModelPath.ends_with("-devie.glb"),
                "turnout asset separation");
        auto json = nlohmann::json::parse(source);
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
        std::cout << "Rail catalog runtime: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
