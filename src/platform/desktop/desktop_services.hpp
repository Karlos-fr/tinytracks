/**
 * @file desktop_services.hpp
 * @brief Résout les dossiers de données et de ressources sur le bureau.
 */
#pragma once

#include "platform/common/file_services.hpp"
#include "platform/common/host_services.hpp"

#include <cstdlib>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/**
 * @brief Résout un répertoire utilisateur absolu, sans repli vers le dossier courant.
 * @param dataRoot Répertoire de données fourni par le système, éventuellement vide.
 * @param home Répertoire personnel, utilisé seulement comme repli Linux.
 * @return Répertoire privé de TinyTracks ou erreur si aucun chemin absolu n'est disponible.
 */
inline std::expected<std::filesystem::path, ServiceError>
desktopDataRoot(const std::filesystem::path &dataRoot, const std::filesystem::path &home) {
    if (dataRoot.is_absolute()) {
        return dataRoot / "TinyTracks";
    }
    if (home.is_absolute()) {
        return home / ".local" / "share" / "TinyTracks";
    }
    return std::unexpected(ServiceError::Unsupported);
}

/**
 * @brief Construit les services de bureau avec les variables de l'environnement natif.
 * @param assetRoot Racine des assets distribués avec l'exécutable.
 * @return Services ; le stockage est nul si aucun dossier utilisateur n'est disponible.
 */
inline HostServices makeDesktopServices(const std::filesystem::path &assetRoot) {
#ifdef _WIN32
    const wchar_t *data = _wgetenv(L"LOCALAPPDATA");
    const auto root =
        desktopDataRoot(data ? std::filesystem::path(data) : std::filesystem::path{}, {});
#else
    const char *data = std::getenv("XDG_DATA_HOME");
    const char *home = std::getenv("HOME");
    const auto root = desktopDataRoot(data ? std::filesystem::path(data) : std::filesystem::path{},
                                      home ? std::filesystem::path(home) : std::filesystem::path{});
#endif
    HostServices result{std::make_unique<FileResources>(assetRoot), nullptr};
    if (root) {
        result.storage = std::make_unique<FileStorage>(*root);
    }
    return result;
}

} // namespace tinytracks::platform
