/**
 * @file services.hpp
 * @brief Contrats de ressources, stockage et cycle de vie indépendants des plateformes.
 */
#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Motifs stables des échecs de service. */
enum class ServiceError : std::uint8_t {
    /** @brief Chemin ou identifiant non autorisé. */
    InvalidKey,
    /** @brief Ressource inexistante. */
    NotFound,
    /** @brief Ressource dépassant le budget de lecture. */
    TooLarge,
    /** @brief Échec d'entrée-sortie. */
    Io,
    /** @brief Une requête précédente est en attente. */
    Busy,
    /** @brief Capacité non disponible sur la plateforme. */
    Unsupported,
};

/** @brief Contenu binaire ou erreur de lecture. */
using ReadResult = std::expected<std::string, ServiceError>;

/** @brief Identifiant et données d'une écriture de stockage. */
struct StorageWrite {
    /** @brief Identifiant ASCII simple, sans chemin. */
    std::string_view key;
    /** @brief Octets empruntés jusqu'au retour de requestWrite. */
    std::string_view content;
};

/** @brief Accès en lecture aux ressources distribuées avec le jeu. */
class IResources {
public:
    /**
     * @brief Libère l'implémentation du service.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    virtual ~IResources() = default;

    /**
     * @brief Lit une ressource par chemin relatif.
     * @param path Chemin relatif au catalogue d'assets.
     * @return Octets de la ressource ou erreur.
     */
    [[nodiscard]] virtual ReadResult read(std::string_view path) = 0;
};

/** @brief Stockage à requêtes sérialisées, compatible avec les réponses asynchrones Web. */
class IStorage {
public:
    /**
     * @brief Libère l'implémentation du stockage.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    virtual ~IStorage() = default;

    /**
     * @brief Lance la lecture d'un document utilisateur.
     * @param key Identifiant ASCII simple, sans chemin.
     * @return Acceptation de la requête ou erreur immédiate.
     */
    virtual std::expected<void, ServiceError> requestRead(std::string_view key) = 0;

    /**
     * @brief Lance l'écriture d'un document utilisateur.
     * @param request Identifiant et contenu, copiés si nécessaire par le service.
     * @return Acceptation de la requête ou erreur immédiate.
     */
    virtual std::expected<void, ServiceError> requestWrite(StorageWrite request) = 0;

    /**
     * @brief Récupère une réponse terminée une seule fois.
     * @param none Aucun paramètre.
     * @return Aucune valeur si aucune réponse ; résultat contenant les octets lus ou une chaîne vide après écriture.
     */
    [[nodiscard]] virtual std::optional<ReadResult> poll() = 0;
};

/** @brief État de vie fourni par le système hôte. */
struct LifecycleSample {
    /** @brief Vrai lorsque la simulation peut progresser. */
    bool active{true};
    /** @brief Vrai lorsque le contexte GPU est disponible. */
    bool graphicsReady{true};
    /** @brief Vrai lorsque l'application doit se fermer. */
    bool quitRequested{};
};

} // namespace tinytracks::platform
