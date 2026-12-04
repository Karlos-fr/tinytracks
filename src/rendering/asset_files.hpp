/**
 * @file asset_files.hpp
 * @brief Déclare l'accès en lecture aux ressources distribuées du jeu (modèles, police, shaders,
 *        catalogue) sur les quatre plateformes : fichiers à côté de l'exécutable sous Windows et
 *        Linux, système de fichiers intégré sous le Web, assets de l'APK sous Android.
 */

#pragma once

#include <filesystem>
#include <optional>
#include <string>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Donne la racine des ressources distribuées, à laquelle s'ajoute « assets/... ».
 *
 * Bureau et Web : répertoire de l'exécutable (« / » sous le Web, où assets/ est intégré au
 * module). Android : chaîne vide, les ressources étant lues dans l'APK par l'AAssetManager sous
 * le préfixe « assets/ » (voir platforms/android/build.gradle).
 * @param none Aucun paramètre.
 * @return Racine à préfixer aux chemins « assets/... » ; à appeler après InitWindow.
 */
[[nodiscard]] std::filesystem::path assetRoot();

/**
 * @brief Indique si une ressource distribuée existe et se lit comme un fichier.
 * @param path Chemin construit depuis assetRoot().
 * @return Vrai si la ressource est présente (fichier ordinaire, ou asset de l'APK sous Android).
 */
[[nodiscard]] bool assetExists(const std::filesystem::path &path);

/**
 * @brief Lit entièrement une ressource distribuée.
 * @param path Chemin construit depuis assetRoot().
 * @return Octets de la ressource, ou absence si elle manque ou ne se lit pas.
 */
[[nodiscard]] std::optional<std::string> readAsset(const std::filesystem::path &path);

} // namespace tinytracks::rendering
