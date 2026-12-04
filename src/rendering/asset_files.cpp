/**
 * @file asset_files.cpp
 * @brief Lit les ressources distribuées : système de fichiers sur le bureau et le Web,
 *        AAssetManager de l'APK sous Android (blocage constaté en P3.C).
 */
#include "rendering/asset_files.hpp"

#include <raylib.h>

#include <fstream>
#include <iterator>
#include <memory>
#include <system_error>

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#include <android_native_app_glue.h>

/** @brief Accès à NativeActivity fourni par le backend Raylib épinglé. */
extern "C" {
/**
 * @brief Retourne l'application native courante, détenue par le backend Android de Raylib.
 * @param none Aucun paramètre.
 * @return Pointeur non propriétaire vers android_app, nul avant InitWindow.
 */
struct android_app *GetAndroidApp(void);
}
#endif

namespace {

#if defined(__ANDROID__)
/**
 * @brief Ouvre un asset de l'APK.
 * @param path Chemin relatif à la racine des assets de l'APK, sans « / » initial.
 * @return Asset ouvert, possédé par le pointeur retourné, ou pointeur nul.
 */
std::unique_ptr<AAsset, decltype(&AAsset_close)> openApkAsset(const std::filesystem::path &path) {
    const android_app *app = GetAndroidApp();
    if (app == nullptr || app->activity == nullptr || app->activity->assetManager == nullptr) {
        return {nullptr, AAsset_close};
    }
    // AAssetManager attend des séparateurs « / » et aucun « ./ » initial.
    const std::string name = path.lexically_normal().generic_string();
    return {AAssetManager_open(app->activity->assetManager, name.c_str(), AASSET_MODE_BUFFER),
            AAsset_close};
}
#endif

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Donne la racine des ressources distribuées.
 * @param none Aucun paramètre.
 * @return Répertoire de l'exécutable, ou chaîne vide sous Android.
 */
std::filesystem::path assetRoot() {
#if defined(__ANDROID__)
    return {};
#else
    return std::filesystem::path(GetApplicationDirectory());
#endif
}

/**
 * @brief Indique si une ressource distribuée existe.
 * @param path Chemin construit depuis assetRoot().
 * @return Vrai si la ressource est présente.
 */
bool assetExists(const std::filesystem::path &path) {
#if defined(__ANDROID__)
    return openApkAsset(path) != nullptr;
#else
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
#endif
}

/**
 * @brief Lit entièrement une ressource distribuée.
 * @param path Chemin construit depuis assetRoot().
 * @return Octets de la ressource, ou absence.
 */
std::optional<std::string> readAsset(const std::filesystem::path &path) {
#if defined(__ANDROID__)
    const auto asset = openApkAsset(path);
    if (asset == nullptr) {
        return std::nullopt;
    }
    const auto *data = static_cast<const char *>(AAsset_getBuffer(asset.get()));
    const auto length = AAsset_getLength64(asset.get());
    if (data == nullptr || length < 0) {
        return std::nullopt;
    }
    return std::string(data, static_cast<std::size_t>(length));
#else
    std::ifstream stream(path, std::ios::binary);
    if (!stream.good()) {
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>{stream}, {});
#endif
}

} // namespace tinytracks::rendering
