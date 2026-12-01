/**
 * @file application.cpp
 * @brief Vérifie l'assemblage du cœur et du module de rendu avant P1.05.
 */
#include "application.hpp"
#include "core/project_info.hpp"
#include "rendering/backend_info.hpp"

#include <cstdlib>
#include <iostream>

/**
 * @brief Orchestration de l'application.
 */
namespace tinytracks::app {

/**
 * @brief Vérifie la liaison du socle et journalise le profil compilé.
 * @param none Aucun paramètre.
 * @return Code de sortie du processus.
 */
int runLinkProbe() {
    const auto backend = rendering::graphicsBackend();
    // Diagnostic technique, pas un texte d'interface joueur.
    std::cout << core::projectName() << " | " << backend << '\n';
    return backend == "Unsupported graphics profile" ? EXIT_FAILURE : EXIT_SUCCESS;
}

}
