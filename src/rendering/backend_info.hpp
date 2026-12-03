/**
 * @file backend_info.hpp
 * @brief Expose les informations techniques du backend de rendu.
 */
#pragma once

#include <string_view>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Identifie le profil graphique compilé, sans créer de contexte GPU.
 * @param none Aucun paramètre.
 * @return Nom statique du profil graphique sélectionné.
 */
[[nodiscard]] std::string_view graphicsBackend() noexcept;

} // namespace tinytracks::rendering
