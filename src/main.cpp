/**
 * @file main.cpp
 * @brief Point d'entrée commun du socle de TinyTracks.
 */
#include "app/application.hpp"

/**
 * @brief Lance la vérification initiale des composants assemblés.
 * @param none Aucun paramètre.
 * @return Code de sortie du processus.
 */
int main() {
    return tinytracks::app::runLinkProbe();
}
