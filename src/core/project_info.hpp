/**
 * @file project_info.hpp
 * @brief Identité technique du projet, indépendante des plateformes.
 */
#pragma once

#include <string_view>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/**
 * @brief Retourne le nom invariant du projet.
 * @param none Aucun paramètre.
 * @return Nom du projet dont la durée de vie est statique.
 */
[[nodiscard]] std::string_view projectName() noexcept;

} // namespace tinytracks::core
