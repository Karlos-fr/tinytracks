/**
 * @file project_info_test.cpp
 * @brief Vérifie le cœur et l'accès à JSON sans dépendance graphique.
 */
#include "core/project_info.hpp"

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <string>

/**
 * @brief Vérifie l'identité du projet et le cycle JSON.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testProjectIdentity() {
    REQUIRE(tinytracks::core::projectName() == "TinyTracks");
    const nlohmann::json original{{"project", std::string(tinytracks::core::projectName())}};
    const auto decoded = nlohmann::json::parse(original.dump());
    REQUIRE(decoded == original);
}

/**
 * @brief Enregistre la recette et lance Catch2 sans dépendance GPU.
 * @param argc Nombre d'arguments du processus.
 * @param argv Arguments transmis à Catch2.
 * @return Code de sortie de la session de tests.
 */
int main(int argc, char* argv[]) {
    REGISTER_TEST_CASE(testProjectIdentity, "Project identity can be serialized", "[core]");
    return Catch::Session().run(argc, argv);
}
