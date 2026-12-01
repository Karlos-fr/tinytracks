/**
 * @file platform_services_test.cpp
 * @brief Vérifie la sélection des dossiers et les réponses asynchrones du stockage Web.
 */
#include "platform/desktop/desktop_services.hpp"
#include "platform/web/web_storage.hpp"
#include "require_value.hpp"

#include <iostream>
#include <stdexcept>

namespace {

/** @brief État du faux pont asynchrone, sans Emscripten. */
struct Bridge {
    /** @brief Code de réponse du pont. */
    int status{};
    /** @brief Données copiées au démarrage ou à retourner. */
    std::string bytes;
    /** @brief Nombre de résultats libérés. */
    int clears{};
};

/** @brief État partagé par les fonctions C simulées. */
Bridge bridge;

/**
 * @brief Signale une condition de test non satisfaite.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

} // namespace

extern "C" {
/**
 * @brief Simule le démarrage du pont en copiant les données immédiatement.
 * @param key Identifiant du document.
 * @param data Pointeur opaque vers les octets à écrire.
 * @param size Taille en octets.
 * @param write Indication d'écriture.
 * @return 1 si acceptée, 0 si occupé.
 */
int tinytracks_web_begin(const char *key, const void *data, int size, int write) {
    require(std::string_view(key) == "world", "bridge key");
    if (bridge.status != 0) {
        return 0;
    }
    bridge.status = 1;
    bridge.bytes =
        write ? std::string(static_cast<const char *>(data), static_cast<std::size_t>(size))
              : std::string{};
    return 1;
}
/**
 * @brief Simule l'état asynchrone.
 * @param none Aucun paramètre.
 * @return Code courant.
 */
int tinytracks_web_status() {
    return bridge.status;
}
/**
 * @brief Simule la taille du résultat.
 * @param none Aucun paramètre.
 * @return Nombre d'octets.
 */
int tinytracks_web_size() {
    return static_cast<int>(bridge.bytes.size());
}
/**
 * @brief Simule la copie vers la mémoire appelante.
 * @param data Tampon de destination.
 * @param size Taille du tampon.
 * @return 1 si la copie réussit, 0 sinon.
 */
int tinytracks_web_copy(char *data, int size) {
    if (size != tinytracks_web_size()) {
        return 0;
    }
    bridge.bytes.copy(data, static_cast<std::size_t>(size));
    return 1;
}
/**
 * @brief Simule la consommation de la réponse.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void tinytracks_web_clear() {
    bridge.status = 0;
    ++bridge.clears;
}
}

/**
 * @brief Vérifie les chemins natifs et les transitions du service Web simulé.
 * @param none Aucun paramètre.
 * @return Zéro si les contrôles réussissent.
 */
int main() {
    using namespace tinytracks::platform;
    using tinytracks::testing::requireValue;
    try {
#ifdef _WIN32
        const std::filesystem::path home("C:/Users/Test");
#else
        const std::filesystem::path home("/home/test");
#endif
        require(desktopDataRoot(home / "data", home).value() == home / "data" / "TinyTracks",
                "data root");
        require(desktopDataRoot("relative", home).value() ==
                    home / ".local" / "share" / "TinyTracks",
                "fallback");
        require(!desktopDataRoot("relative", {}), "no current-directory fallback");
        WebStorage storage;
        require(!storage.requestRead("../world"), "invalid key");
        require(storage.requestWrite({.key = "world", .content = "abc"}).has_value(),
                "write accepted");
        require(bridge.bytes == "abc" && !storage.poll(), "copied before async completion");
        require(storage.requestRead("world").error() == ServiceError::Busy, "busy");
        bridge.status = 5;
        const auto failure = requireValue(storage.poll(), "sync error response");
        require(!failure && failure.error() == ServiceError::Io && !storage.poll(),
                "sync failure consumed");
        require(storage.requestRead("world").has_value(), "read accepted");
        bridge.bytes = std::string("a\0b", 3);
        bridge.status = 2;
        require(requireValue(storage.poll(), "read response").value() == std::string("a\0b", 3),
                "binary round-trip");
        require(storage.requestRead("world").has_value(), "missing accepted");
        bridge.status = 3;
        const auto missing = requireValue(storage.poll(), "missing response");
        require(!missing && missing.error() == ServiceError::NotFound, "missing file");
        require(storage.requestRead("world").has_value(), "unsupported accepted");
        bridge.status = 6;
        const auto unsupported = requireValue(storage.poll(), "unsupported response");
        require(!unsupported && unsupported.error() == ServiceError::Unsupported, "unsupported");
        require(bridge.clears == 4, "each response consumed once");
        std::cout << "Platform services: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
