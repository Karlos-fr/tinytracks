/**
 * @file window_icon.hpp
 * @brief Déclare la pose de l'icône de la fenêtre du jeu (locomotive du logo) sur le bureau.
 */
#pragma once

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/**
 * @brief Donne à la fenêtre ouverte l'icône de la locomotive, en plusieurs tailles.
 *
 * Lit assets/branding/icon_window.png à côté de l'exécutable et la réduit en 16, 24, 32, 48, 64
 * et 128 pixels : le système choisit la taille de la barre de titre, de la barre des tâches et
 * du sélecteur de fenêtres. Sous Windows, l'icône de l'exécutable (GLFW_ICON de
 * platforms/windows/tinytracks.rc) sert déjà dès la création de la fenêtre ; sous Linux, c'est
 * la seule icône de la fenêtre. Android et le Web n'ont pas d'icône de fenêtre : sans effet.
 * @pre La fenêtre Raylib est ouverte.
 * @param none Aucun paramètre.
 * @return Vrai si l'icône a été posée ; faux sans fenêtre, hors bureau ou si l'image manque.
 */
bool applyWindowIcon();

} // namespace tinytracks::platform
