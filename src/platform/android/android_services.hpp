/**
 * @file android_services.hpp
 * @brief Accès aux assets APK et au dossier privé de NativeActivity.
 */
#pragma once

#include "platform/common/file_services.hpp"
#include "platform/common/host_services.hpp"

#include <android/asset_manager.h>
#include <android_native_app_glue.h>
#include <cstdint>

/** @brief Accès à NativeActivity fourni par le backend Raylib épinglé. */
extern "C" {
/**
 * @brief Retourne l'application native courante de Raylib.
 * @param none Aucun paramètre.
 * @return Pointeur non propriétaire vers android_app.
 */
struct android_app *GetAndroidApp(void);
}

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Lecteur des assets intégrés à l'APK, sans extraction globale. */
class AndroidResources final : public IResources {
public:
    /**
     * @brief Associe le gestionnaire d'assets détenu par NativeActivity.
     * @param manager Gestionnaire non propriétaire, valide durant la session.
     * @return Aucun (constructeur).
     */
    explicit AndroidResources(AAssetManager &manager) : manager_(manager) {
    }

    /**
     * @brief Lit un asset APK avec une limite de taille commune.
     * @param path Chemin relatif à la racine des assets.
     * @return Octets de l'asset ou erreur.
     */
    ReadResult read(std::string_view path) override {
        if (!validAssetPath(path)) {
            return std::unexpected(ServiceError::InvalidKey);
        }
        // L'APK range les ressources sous assets/assets/ (voir build.gradle) : mêmes chemins
        // « assets/... » que sur le bureau pour le renderer, préfixe ajouté ici pour le cœur.
        const std::string owned = "assets/" + std::string(path);
        std::unique_ptr<AAsset, decltype(&AAsset_close)> asset(
            AAssetManager_open(&manager_, owned.c_str(), AASSET_MODE_STREAMING), AAsset_close);
        if (!asset) {
            return std::unexpected(ServiceError::NotFound);
        }
        const auto size = AAsset_getLength64(asset.get());
        if (size < 0 || static_cast<std::uint64_t>(size) > kMaxFileBytes) {
            return std::unexpected(ServiceError::TooLarge);
        }
        std::string bytes(static_cast<std::size_t>(size), '\0');
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const int count =
                AAsset_read(asset.get(), bytes.data() + offset, bytes.size() - offset);
            if (count <= 0) {
                return std::unexpected(ServiceError::Io);
            }
            offset += static_cast<std::size_t>(count);
        }
        return bytes;
    }

private:
    /** @brief Gestionnaire appartenant à NativeActivity. */
    AAssetManager &manager_;
};

/**
 * @brief Construit les services Android une fois NativeActivity initialisée.
 * @param none Aucun paramètre.
 * @return Services, ou erreur si l'activité ou ses ressources sont indisponibles.
 */
inline std::expected<HostServices, ServiceError> makeAndroidServices() {
    const auto *app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->assetManager ||
        !app->activity->internalDataPath) {
        return std::unexpected(ServiceError::Unsupported);
    }
    const std::filesystem::path root(app->activity->internalDataPath);
    if (!root.is_absolute()) {
        return std::unexpected(ServiceError::Unsupported);
    }
    return HostServices{std::make_unique<AndroidResources>(*app->activity->assetManager),
                        std::make_unique<FileStorage>(root / "tinytracks")};
}

} // namespace tinytracks::platform
