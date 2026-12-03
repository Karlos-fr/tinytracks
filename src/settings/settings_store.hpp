/**
 * @file settings_store.hpp
 * @brief Charge et sauvegarde settings.json par le stockage utilisateur existant, sans jamais
 *        interrompre le jeu : fichier absent ou illisible = réglages de repli.
 */
#pragma once

#include "platform/common/services.hpp"
#include "settings/settings.hpp"

#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

/** @brief Réglages du joueur, séparés des données de monde. */
namespace tinytracks::settings {

/**
 * @brief Identifiant de stockage des réglages ; FileStorage l'écrit dans « settings.json ».
 *
 * Il est distinct de l'identifiant du circuit (« circuit », persistence::kCircuitStorageKey) :
 * les réglages ne sont jamais mêlés aux sauvegardes de circuit.
 */
inline constexpr std::string_view kSettingsStorageKey{"settings"};

/** @brief Opération du stockage des réglages. */
enum class StoreOperation : std::uint8_t {
    /** @brief Lecture de settings.json. */
    Load,
    /** @brief Écriture de settings.json. */
    Save,
};

/** @brief Issue d'une opération du stockage des réglages. */
enum class StoreStatus : std::uint8_t {
    /** @brief Opération réussie ; en lecture, les réglages viennent du fichier. */
    Ok,
    /** @brief Lecture d'un fichier absent (première partie) : réglages de repli, sans alerte. */
    Missing,
    /** @brief Aucun stockage sur cette plateforme : réglages de repli, rien n'est écrit. */
    Unavailable,
    /** @brief Échec du service (entrée-sortie, taille, occupation) : à signaler. */
    StorageError,
    /** @brief Fichier lu mais refusé par la validation : réglages de repli, à signaler. */
    Invalid,
};

/** @brief Réponse terminée du stockage des réglages. */
struct SettingsStoreEvent {
    /** @brief Opération terminée. */
    StoreOperation operation{StoreOperation::Load};
    /** @brief Issue de l'opération. */
    StoreStatus status{StoreStatus::Ok};
    /** @brief Lecture : réglages à appliquer (fichier ou repli). Écriture : réglages écrits. */
    Settings settings{};
    /** @brief Erreur du service lorsque status vaut StorageError. */
    std::optional<platform::ServiceError> serviceError;
    /** @brief Motif du refus lorsque status vaut Invalid. */
    std::optional<SettingsError> settingsError;

    /**
     * @brief Indique si le joueur doit être prévenu (message « ui.options.load_failed » ou
     *        « ui.options.save_failed »).
     * @param none Aucun paramètre.
     * @return Vrai pour StorageError et Invalid.
     */
    [[nodiscard]] bool needsWarning() const noexcept {
        return status == StoreStatus::StorageError || status == StoreStatus::Invalid;
    }
};

/**
 * @brief Lecture et écriture asynchrones de settings.json par IStorage.
 *
 * Le stockage est à requêtes sérialisées (une seule réponse en attente) et ses réponses sont
 * récupérées par poll, ce qui convient au stockage Web. Entre une requête acceptée et sa
 * réponse, le magasin suppose être le seul client du stockage : l'appelant ne doit pas lancer
 * d'autre requête (sauvegarde de monde par exemple) sur le même IStorage dans l'intervalle.
 */
class SettingsStore {
public:
    /**
     * @brief Associe le magasin au stockage de la session.
     * @param storage Stockage non propriétaire, éventuellement nul (plateforme sans
     *        stockage) ; il doit survivre au magasin.
     * @return Aucun (constructeur).
     */
    explicit SettingsStore(platform::IStorage *storage) noexcept;

    /**
     * @brief Lance la lecture de settings.json.
     * @param fallback Réglages appliqués si le fichier est absent, illisible ou invalide,
     *        et pour ses propriétés absentes.
     * @return Acceptation (la réponse viendra par poll, immédiatement si le stockage est
     *         nul), ou Busy / InvalidKey sans requête en cours.
     */
    std::expected<void, platform::ServiceError> requestLoad(const Settings &fallback);

    /**
     * @brief Lance l'écriture de settings.json.
     * @param settings Réglages à écrire, sérialisés avant le retour.
     * @return Acceptation (réponse par poll), ou Busy / InvalidKey / TooLarge sans requête.
     */
    std::expected<void, platform::ServiceError> requestSave(const Settings &settings);

    /**
     * @brief Récupère la réponse terminée, une seule fois.
     * @param none Aucun paramètre.
     * @return Réponse, ou absence si aucune opération n'est terminée.
     */
    [[nodiscard]] std::optional<SettingsStoreEvent> poll();

    /**
     * @brief Indique si une opération attend sa réponse.
     * @param none Aucun paramètre.
     * @return Vrai entre une requête acceptée et la réponse correspondante.
     */
    [[nodiscard]] bool busy() const noexcept;

private:
    /** @brief Stockage emprunté, nul si la plateforme n'en propose pas. */
    platform::IStorage *storage_;
    /** @brief Opération en cours, avec ses réglages de repli ou écrits. */
    std::optional<SettingsStoreEvent> inFlight_;
    /** @brief Réponse déjà connue sans stockage, rendue au prochain poll. */
    std::optional<SettingsStoreEvent> ready_;
};

} // namespace tinytracks::settings
