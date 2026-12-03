/**
 * @file host_services.cpp
 * @brief Sélectionne les services concrets après initialisation du lanceur.
 */
#include "host_services.hpp"

#if defined(__ANDROID__)
#include "platform/android/android_services.hpp"
#elif defined(__EMSCRIPTEN__)
#include "platform/web/web_storage.hpp"
#else
#include "platform/desktop/desktop_services.hpp"
#include <raylib.h>
#endif

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/**
 * @brief Construit les services natifs ou Web de la session.
 * @param none Aucun paramètre.
 * @return Services disponibles ; les pointeurs peuvent être nuls si l'hôte est indisponible.
 */
HostServices makeHostServices() {
#if defined(__ANDROID__)
    auto services = makeAndroidServices();
    return services ? std::move(*services) : HostServices{};
#elif defined(__EMSCRIPTEN__)
    return {std::make_unique<FileResources>("/assets"), std::make_unique<WebStorage>()};
#else
    return makeDesktopServices(std::filesystem::path(GetApplicationDirectory()) / "assets");
#endif
}

} // namespace tinytracks::platform
