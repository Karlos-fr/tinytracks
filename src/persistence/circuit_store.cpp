/**
 * @file circuit_store.cpp
 * @brief Implémente la lecture et l'écriture asynchrones du circuit enregistré par IStorage.
 */
#include "persistence/circuit_store.hpp"

#include <string>
#include <utility>

/** @brief Persistance versionnée des circuits : document JSON et stockage, sans moteur. */
namespace tinytracks::persistence {

/**
 * @brief Associe le magasin au stockage de la session.
 * @param storage Stockage non propriétaire, éventuellement nul.
 * @return Aucun (constructeur).
 */
CircuitStore::CircuitStore(platform::IStorage *storage) noexcept : storage_(storage) {
}

/**
 * @brief Lance la lecture du circuit enregistré.
 * @param none Aucun paramètre.
 * @return Acceptation, ou erreur immédiate sans requête en cours.
 */
std::expected<void, platform::ServiceError> CircuitStore::requestLoad() {
    if (busy()) {
        return std::unexpected(platform::ServiceError::Busy);
    }
    CircuitStoreEvent event{};
    event.operation = CircuitOperation::Load;
    if (storage_ == nullptr) {
        event.status = CircuitStatus::Unavailable;
        ready_ = std::move(event);
        return {};
    }
    const auto accepted = storage_->requestRead(kCircuitStorageKey);
    if (!accepted) {
        return std::unexpected(accepted.error());
    }
    inFlight_ = std::move(event);
    return {};
}

/**
 * @brief Lance l'écriture du circuit.
 * @param file Contenu à écrire, sérialisé avant le retour.
 * @return Acceptation, ou erreur immédiate sans requête en cours.
 */
std::expected<void, platform::ServiceError> CircuitStore::requestSave(const CircuitFile &file) {
    if (busy()) {
        return std::unexpected(platform::ServiceError::Busy);
    }
    CircuitStoreEvent event{};
    event.operation = CircuitOperation::Save;
    if (storage_ == nullptr) {
        event.status = CircuitStatus::Unavailable;
        ready_ = std::move(event);
        return {};
    }
    const std::string content = serializeCircuit(file);
    const auto accepted = storage_->requestWrite({.key = kCircuitStorageKey, .content = content});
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
std::optional<CircuitStoreEvent> CircuitStore::poll() {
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
    CircuitStoreEvent event = std::move(*std::exchange(inFlight_, std::nullopt));
    if (!*response) {
        const bool missing = event.operation == CircuitOperation::Load &&
                             response->error() == platform::ServiceError::NotFound;
        event.status = missing ? CircuitStatus::Missing : CircuitStatus::StorageError;
        if (!missing) {
            event.serviceError = response->error();
        }
        return event;
    }
    if (event.operation == CircuitOperation::Load) {
        auto parsed = parseCircuit(**response);
        if (parsed) {
            event.file = std::move(*parsed);
        } else {
            event.status = CircuitStatus::Invalid;
            event.circuitError = std::move(parsed.error());
        }
    }
    return event;
}

/**
 * @brief Indique si une opération attend sa réponse.
 * @param none Aucun paramètre.
 * @return Vrai entre une requête acceptée et la récupération de sa réponse.
 */
bool CircuitStore::busy() const noexcept {
    return inFlight_.has_value() || ready_.has_value();
}

} // namespace tinytracks::persistence
