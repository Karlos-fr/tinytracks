/**
 * @file main.cpp
 * @brief Point d'entrée commun du jeu et de sa sonde de liaison.
 */
#include "app/application.hpp"

#include <string_view>

/**
 * @brief Lance la session interactive ou la recette de liaison sans fenêtre.
 * @param argc Nombre d'arguments de commande.
 * @param argv Arguments, dont l'option facultative --verify.
 * @return Code de sortie du processus.
 */
int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--verify") {
        return tinytracks::app::runLinkProbe();
    }
    return tinytracks::app::runApplication();
}
