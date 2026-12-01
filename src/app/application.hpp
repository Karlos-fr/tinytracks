/**
 * @file application.hpp
 * @brief Déclare le point de démarrage du socle applicatif.
 */
#pragma once

/**
 * @brief Orchestration de l'application.
 */
namespace tinytracks::app {

/**
 * @brief Vérifie la liaison du socle et journalise le profil compilé.
 * @param none Aucun paramètre.
 * @return Code de sortie du processus.
 */
int runLinkProbe();

}
