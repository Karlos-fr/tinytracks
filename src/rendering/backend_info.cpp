/**
 * @file backend_info.cpp
 * @brief Identifie le profil graphique fourni par Raylib.
 */
#include "backend_info.hpp"

#include <rlgl.h>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Identifie le profil graphique compilé, sans créer de contexte GPU.
 * @param none Aucun paramètre.
 * @return Nom statique du profil graphique sélectionné.
 */
std::string_view graphicsBackend() noexcept {
    switch (rlGetVersion()) {
    case RL_OPENGL_33:
        return "OpenGL 3.3";
    case RL_OPENGL_43:
        return "OpenGL 4.3";
    case RL_OPENGL_ES_30:
        return "OpenGL ES 3 / WebGL 2";
    default:
        return "Unsupported graphics profile";
    }
}

} // namespace tinytracks::rendering
