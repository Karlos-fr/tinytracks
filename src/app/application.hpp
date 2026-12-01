/**
 * @file application.hpp
 * @brief Déclare les points de démarrage et de recette du socle applicatif.
 */
#pragma once

/** @brief Orchestration de l'application. */
namespace tinytracks::app {

/**
 * @brief Vérifie la liaison du socle sans créer de contexte graphique.
 * @param none Aucun paramètre.
 * @return Code de sortie du processus.
 */
int runLinkProbe();

/**
 * @brief Lance la session interactive native ou la boucle du navigateur.
 * @param none Aucun paramètre.
 * @return Code de démarrage ou de fermeture native.
 */
int runApplication();

} // namespace tinytracks::app
