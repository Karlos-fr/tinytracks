/**
 * @file application.hpp
 * @brief Déclare les points de démarrage et de recette du socle applicatif.
 */
#pragma once

#include "rendering/renderer.hpp"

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
 * @param scene Plateau jouable normal ou diorama graphique de démonstration.
 * @return Code de démarrage ou de fermeture native.
 */
int runApplication(rendering::SceneKind scene = rendering::SceneKind::Board);

} // namespace tinytracks::app
