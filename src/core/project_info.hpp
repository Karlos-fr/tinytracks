/**
 * @file project_info.hpp
 * @brief Identité technique du projet, indépendante des plateformes.
 */
#pragma once

#include <string_view>

/**
 * @brief Fonctions indépendantes du moteur graphique.
 */
namespace tinytracks::core {

/**
 * @brief Retourne le nom invariant du projet.
 * @param none Aucun paramètre.
 * @return Nom du projet dont la durée de vie est statique.
 */
[[nodiscard]] std::string_view projectName() noexcept;

} // namespace tinytracks::core
