/**
 * @file settings_store.cpp
 * @brief Implémente la lecture et l'écriture tolérantes de settings.json par IStorage.
 */
#include "settings/settings_store.hpp"

#include <string>
#include <utility>

/** @brief Réglages du joueur, séparés des données de monde. */
namespace tinytracks::settings {

/**
 * @brief Associe le magasin au stockage de la session.
 * @param storage Stockage non propriétaire, éventuellement nul.
 * @return Aucun (constructeur).
 */
SettingsStore::SettingsStore(platform::IStorage *storage) noexcept : storage_(storage) {
}

/**
 * @brief Lance la lecture de settings.json.
 * @param fallback Réglages de repli et valeurs des propriétés absentes.
 * @return Acceptation, ou erreur immédiate sans requête en cours.
 */
std::expected<void, platform::ServiceError> SettingsStore::requestLoad(const Settings &fallback) {
    if (busy()) {
        return std::unexpected(platform::ServiceError::Busy);
    }
    SettingsStoreEvent event{.operation = StoreOperation::Load,
                             .status = StoreStatus::Ok,
                             .settings = fallback,
                             .serviceError = std::nullopt,
                             .settingsError = std::nullopt};
    if (storage_ == nullptr) {
        event.status = StoreStatus::Unavailable;
        ready_ = std::move(event);
        return {};
    }
    const auto accepted = storage_->requestRead(kSettingsStorageKey);
    if (!accepted) {
        return std::unexpected(accepted.error());
    }
    inFlight_ = std::move(event);
    return {};
}

/**
 * @brief Lance l'écriture de settings.json.
 * @param settings Réglages à écrire, sérialisés avant le retour.
 * @return Acceptation, ou erreur immédiate sans requête en cours.
 */
std::expected<void, platform::ServiceError> SettingsStore::requestSave(const Settings &settings) {
    if (busy()) {
        return std::unexpected(platform::ServiceError::Busy);
    }
    SettingsStoreEvent event{.operation = StoreOperation::Save,
                             .status = StoreStatus::Ok,
                             .settings = settings,
                             .serviceError = std::nullopt,
                             .settingsError = std::nullopt};
    if (storage_ == nullptr) {
        event.status = StoreStatus::Unavailable;
        ready_ = std::move(event);
        return {};
    }
    const std::string content = serializeSettings(settings);
    const auto accepted = storage_->requestWrite({.key = kSettingsStorageKey, .content = content});
    if (!accepted) {
        return std::unexpected(accepted.error());
    }
    inFlight_ = std::move(event);
    return {};
}

/**
 * @brief Récupère la réponse terminée, une seule fois.
 * @param none Aucun paramètre.
 * @return Réponse, ou absence si aucune opération n'est terminée.
 */
std::optional<SettingsStoreEvent> SettingsStore::poll() {
    if (ready_) {
        return std::exchange(ready_, std::nullopt);
    }
    if (!inFlight_ || storage_ == nullptr) {
        return std::nullopt;
    }
    auto response = storage_->poll();
    if (!response) {
        return std::nullopt;
    }
    SettingsStoreEvent event = std::move(*std::exchange(inFlight_, std::nullopt));
    if (!*response) {
        const bool missing = event.operation == StoreOperation::Load &&
                             response->error() == platform::ServiceError::NotFound;
        event.status = missing ? StoreStatus::Missing : StoreStatus::StorageError;
        if (!missing) {
            event.serviceError = response->error();
        }
        return event;
    }
    if (event.operation == StoreOperation::Load) {
        // Les réglages de repli restent dans l'événement si le document est refusé.
        auto parsed = parseSettings(**response, event.settings);
        if (parsed) {
            event.settings = std::move(*parsed);
        } else {
            event.status = StoreStatus::Invalid;
            event.settingsError = std::move(parsed.error());
        }
    }
    return event;
}

/**
 * @brief Indique si une opération attend sa réponse.
 * @param none Aucun paramètre.
 * @return Vrai entre une requête acceptée et la réponse correspondante.
 */
bool SettingsStore::busy() const noexcept {
    return inFlight_.has_value() || ready_.has_value();
}

} // namespace tinytracks::settings
