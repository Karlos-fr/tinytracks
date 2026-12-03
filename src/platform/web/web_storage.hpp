/**
 * @file web_storage.hpp
 * @brief Adaptateur de stockage asynchrone IDBFS, avec pont JavaScript sans rappel C++.
 */
#pragma once

#include "platform/common/file_services.hpp"

extern "C" {
/**
 * @brief Lance une requête en copiant les données avant le retour.
 * @param key Identifiant terminé par un zéro.
 * @param data Pointeur opaque vers les octets à écrire, inutilisé en lecture.
 * @param size Nombre d'octets à écrire.
 * @param write Vrai (1) pour écrire, faux (0) pour lire.
 * @return 1 si acceptée, 0 si le pont est occupé.
 */
int tinytracks_web_begin(const char *key, const void *data, int size, int write);
/**
 * @brief Consulte le résultat du pont IDBFS sans le consommer.
 * @param none Aucun paramètre.
 * @return 1 en attente, 2 succès, 3 absent, 4 trop grand, 5 erreur, 6 indisponible.
 */
int tinytracks_web_status();
/**
 * @brief Retourne le nombre d'octets disponibles après un succès.
 * @param none Aucun paramètre.
 * @return Taille du résultat ou zéro après écriture.
 */
int tinytracks_web_size();
/**
 * @brief Copie le résultat dans la mémoire WebAssembly courante.
 * @param data Adresse d'un tampon de taille suffisante.
 * @param size Taille du tampon en octets.
 * @return 1 si la copie réussit, 0 sinon.
 */
int tinytracks_web_copy(char *data, int size);
/**
 * @brief Libère le résultat ou demande son abandon à la fin de la requête.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void tinytracks_web_clear();
}

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Adaptateur propriétaire d'au plus une requête IDBFS par module Web. */
class WebStorage final : public IStorage {
public:
    /**
     * @brief Initialise le client du pont sans ouvrir de transaction.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    WebStorage() = default;

    /**
     * @brief Abandonne le résultat restant sans invalider la mémoire d'une opération JS.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~WebStorage() override {
        if (pending_) {
            tinytracks_web_clear();
        }
    }

    /**
     * @brief Interdit le partage d'une requête en cours.
     * @param other Client dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    WebStorage(const WebStorage &other) = delete;

    /**
     * @brief Interdit l'affectation de la propriété de la requête.
     * @param other Client dont l'affectation est interdite.
     * @return Référence au client si l'opération était disponible.
     */
    WebStorage &operator=(const WebStorage &other) = delete;

    /**
     * @brief Lance une lecture après synchronisation initiale du stockage.
     * @param key Identifiant du document utilisateur.
     * @return Acceptation ou erreur immédiate.
     */
    std::expected<void, ServiceError> requestRead(std::string_view key) override {
        return begin({.key = key, .content = {}}, false);
    }

    /**
     * @brief Lance une écriture dont le succès attend la synchronisation IDBFS.
     * @param request Identifiant et octets à copier dans le pont.
     * @return Acceptation ou erreur immédiate.
     */
    std::expected<void, ServiceError> requestWrite(StorageWrite request) override {
        return begin(request, true);
    }

    /**
     * @brief Consomme un résultat terminé, jamais une requête encore en cours.
     * @param none Aucun paramètre.
     * @return Réponse ou absence de réponse.
     */
    std::optional<ReadResult> poll() override {
        if (!pending_) {
            return std::nullopt;
        }
        const int status = tinytracks_web_status();
        if (status == 1) {
            return std::nullopt;
        }
        ReadResult result = std::unexpected(ServiceError::Io);
        if (status == 2) {
            const int size = tinytracks_web_size();
            if (size >= 0 && static_cast<std::size_t>(size) <= kMaxFileBytes) {
                std::string bytes(static_cast<std::size_t>(size), '\0');
                if (tinytracks_web_copy(bytes.data(), size) == 1) {
                    result = std::move(bytes);
                }
            } else {
                result = std::unexpected(ServiceError::TooLarge);
            }
        } else if (status == 3) {
            result = std::unexpected(ServiceError::NotFound);
        } else if (status == 4) {
            result = std::unexpected(ServiceError::TooLarge);
        } else if (status == 6) {
            result = std::unexpected(ServiceError::Unsupported);
        }
        tinytracks_web_clear();
        pending_ = false;
        return result;
    }

private:
    /**
     * @brief Valide le contrat commun puis transfère une copie des données au pont.
     * @param request Identifiant et contenu, vide en lecture.
     * @param write Vrai pour une écriture.
     * @return Acceptation ou erreur immédiate.
     */
    std::expected<void, ServiceError> begin(StorageWrite request, bool write) {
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
        const std::string owned(key);
        if (!tinytracks_web_begin(owned.c_str(), content.data(), static_cast<int>(content.size()),
                                  write)) {
            return std::unexpected(ServiceError::Busy);
        }
        pending_ = true;
        return {};
    }

    /** @brief Indique que le client possède la requête courante du pont. */
    bool pending_{};
};

} // namespace tinytracks::platform
