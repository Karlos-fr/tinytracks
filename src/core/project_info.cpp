/**
 * @file project_info.cpp
 * @brief Implémente l'identité technique du projet.
 */
#include "project_info.hpp"

/**
 * @brief Fonctions indépendantes du moteur graphique.
 */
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
