/**
 * @file file_services.hpp
 * @brief Implémentation de stockage et de lecture pour un système de fichiers natif.
 */
#pragma once

#include "platform/common/services.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Taille maximale des documents et ressources de ce premier socle, en octets. */
inline constexpr std::size_t kMaxFileBytes = std::size_t{32} * 1024 * 1024;

/**
 * @brief Vérifie un identifiant sans séparation de chemin.
 * @param key Identifiant du document.
 * @return Vrai si l'identifiant ne contient que des caractères ASCII autorisés.
 */
inline bool validStorageKey(std::string_view key) noexcept {
    if (key.empty() || key.size() > 128) {
        return false;
    }
    for (const char c : key) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Vérifie un chemin d'asset relatif sans traversée de répertoire.
 * @param path Chemin relatif ASCII fourni par le catalogue.
 * @return Vrai si tous les composants sont autorisés.
 */
inline bool validAssetPath(std::string_view path) noexcept {
    if (path.empty() || path.size() > 512) {
        return false;
    }
    while (true) {
        const auto separator = path.find('/');
        const auto part = path.substr(0, separator);
        if (part.empty() || part == "." || part == "..") {
            return false;
        }
        for (const char c : part) {
            if (!(validStorageKey(std::string_view(&c, 1)) || c == '.')) {
                return false;
            }
        }
        if (separator == std::string_view::npos) {
            return true;
        }
        path.remove_prefix(separator + 1);
    }
}

/**
 * @brief Lit un fichier de taille bornée dans un répertoire de confiance.
 * @param path Chemin déjà validé et résolu par le service.
 * @return Octets lus ou erreur stable.
 */
inline ReadResult readBoundedFile(const std::filesystem::path &path) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error) {
        return std::unexpected(error == std::errc::no_such_file_or_directory
                                   ? ServiceError::NotFound
                                   : ServiceError::Io);
    }
    if (size > kMaxFileBytes) {
        return std::unexpected(ServiceError::TooLarge);
    }
    std::ifstream input(path, std::ios::binary);
    std::string result(static_cast<std::size_t>(size), '\0');
    if (!input || !input.read(result.data(), static_cast<std::streamsize>(result.size()))) {
        return std::unexpected(ServiceError::Io);
    }
    if (input.peek() != std::char_traits<char>::eof() || input.bad()) {
        return std::unexpected(ServiceError::Io);
    }
    return result;
}

/** @brief Catalogue de ressources local en lecture seule. */
class FileResources final : public IResources {
public:
    /**
     * @brief Construit le lecteur pour un répertoire d'assets de confiance.
     * @param root Répertoire racine des ressources.
     * @return Aucun (constructeur).
     */
    explicit FileResources(std::filesystem::path root) : root_(std::move(root)) {
    }

    /**
     * @brief Lit une ressource relative à la racine.
     * @param path Chemin du catalogue.
     * @return Octets lus ou erreur stable.
     */
    [[nodiscard]] ReadResult read(std::string_view path) override {
        if (!validAssetPath(path)) {
            return std::unexpected(ServiceError::InvalidKey);
        }
        return readBoundedFile(root_ / std::string(path));
    }

private:
    /** @brief Répertoire de ressources fourni par le lanceur. */
    std::filesystem::path root_;
};

/** @brief Stockage de documents locaux ; les réponses sont récupérées par poll. */
class FileStorage final : public IStorage {
public:
    /**
     * @brief Construit un stockage dans un répertoire utilisateur privé.
     * @param root Répertoire racine, non partagé entre processus concurrents.
     * @return Aucun (constructeur).
     */
    explicit FileStorage(std::filesystem::path root) : root_(std::move(root)) {
    }

    /**
     * @brief Lance la lecture synchrone d'un document local.
     * @param key Identifiant du document.
     * @return Acceptation ou erreur immédiate.
     */
    std::expected<void, ServiceError> requestRead(std::string_view key) override {
        if (pending_) {
            return std::unexpected(ServiceError::Busy);
        }
        if (!validStorageKey(key)) {
            return std::unexpected(ServiceError::InvalidKey);
        }
        pending_ = readBoundedFile(root_ / (std::string(key) + ".json"));
        return {};
    }

    /**
     * @brief Écrit un fichier temporaire avant son remplacement, sans supprimer l'ancien en cas d'échec.
     * @param request Identifiant et contenu du document.
     * @return Acceptation ou erreur immédiate.
     */
    std::expected<void, ServiceError> requestWrite(StorageWrite request) override {
        const auto [key, content] = request;
        if (pending_) {
            return std::unexpected(ServiceError::Busy);
        }
        if (!validStorageKey(key)) {
            return std::unexpected(ServiceError::InvalidKey);
        }
        if (content.size() > kMaxFileBytes) {
            return std::unexpected(ServiceError::TooLarge);
        }
        std::error_code error;
        std::filesystem::create_directories(root_, error);
        if (error) {
            pending_ = std::unexpected(ServiceError::Io);
            return {};
        }
        const auto destination = root_ / (std::string(key) + ".json");
        const auto temporary = root_ / (std::string(key) + ".tmp");
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        output.close();
        if (!output) {
            std::filesystem::remove(temporary, error);
            pending_ = std::unexpected(ServiceError::Io);
            return {};
        }
        std::filesystem::rename(temporary, destination, error);
        if (error) {
            std::filesystem::remove(temporary, error);
            pending_ = std::unexpected(ServiceError::Io);
        } else {
            pending_ = std::string{};
        }
        return {};
    }

    /**
     * @brief Transmet la réponse terminée et libère la place pour la requête suivante.
     * @param none Aucun paramètre.
     * @return Réponse éventuelle.
     */
    [[nodiscard]] std::optional<ReadResult> poll() override {
        return std::exchange(pending_, std::nullopt);
    }

private:
    /** @brief Répertoire utilisateur privé. */
    std::filesystem::path root_;
    /** @brief Réponse en attente de consommation. */
    std::optional<ReadResult> pending_;
};

} // namespace tinytracks::platform
