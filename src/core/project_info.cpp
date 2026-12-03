/**
 * @file project_info.cpp
 * @brief Implémente l'identité technique du projet.
 */
#include "project_info.hpp"

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/**
 * @brief Retourne le nom invariant du projet.
 * @param none Aucun paramètre.
 * @return Nom du projet dont la durée de vie est statique.
 */
std::string_view projectName() noexcept {
    return "TinyTracks";
}

} // namespace tinytracks::core
