/**
 * @file circuit_store.hpp
 * @brief Lit et écrit le circuit enregistré (P7.A) par le stockage utilisateur existant,
 *        de façon asynchrone, sans jamais toucher à la partie en cours.
 */
#pragma once

#include "persistence/circuit_file.hpp"
#include "platform/common/services.hpp"

#include <cstdint>
#include <expected>
#include <optional>

/** @brief Persistance versionnée des circuits : document JSON et stockage, sans moteur. */
namespace tinytracks::persistence {

/** @brief Opération du stockage du circuit. */
enum class CircuitOperation : std::uint8_t {
    /** @brief Lecture du circuit enregistré. */
    Load,
    /** @brief Écriture du circuit enregistré. */
    Save,
};

/** @brief Issue d'une opération du stockage du circuit. */
enum class CircuitStatus : std::uint8_t {
    /** @brief Opération réussie ; en lecture, le fichier est lu et validé syntaxiquement. */
    Ok,
    /** @brief Lecture alors qu'aucun circuit n'a encore été enregistré. */
    Missing,
    /** @brief Aucun stockage sur cette plateforme. */
    Unavailable,
    /** @brief Échec du service (entrée-sortie, taille, occupation). */
    StorageError,
    /** @brief Fichier lu mais refusé par parseCircuit. */
    Invalid,
};

/** @brief Réponse terminée du stockage du circuit. */
struct CircuitStoreEvent {
    /** @brief Opération terminée. */
    CircuitOperation operation{CircuitOperation::Load};
    /** @brief Issue de l'opération. */
    CircuitStatus status{CircuitStatus::Ok};
    /** @brief Lecture réussie : contenu lu, encore à restaurer avec le catalogue. */
    std::optional<CircuitFile> file;
    /** @brief Erreur du service lorsque status vaut StorageError. */
    std::optional<platform::ServiceError> serviceError;
    /** @brief Motif du refus lorsque status vaut Invalid. */
    std::optional<CircuitError> circuitError;
};

/**
 * @brief Lecture et écriture asynchrones du circuit enregistré par IStorage.
 *
 * Comme settings::SettingsStore, le magasin suppose être le seul client du stockage entre une
 * requête acceptée et sa réponse : la session n'alterne les deux magasins que lorsque l'autre
 * est libre.
 */
class CircuitStore {
public:
    /**
     * @brief Associe le magasin au stockage de la session.
     * @param storage Stockage non propriétaire, éventuellement nul ; il doit survivre au magasin.
     * @return Aucun (constructeur).
     */
    explicit CircuitStore(platform::IStorage *storage) noexcept;

    /**
     * @brief Lance la lecture du circuit enregistré.
     * @param none Aucun paramètre.
     * @return Acceptation (réponse par poll, immédiate sans stockage), ou erreur sans requête.
     */
    std::expected<void, platform::ServiceError> requestLoad();

    /**
     * @brief Lance l'écriture du circuit.
     * @param file Contenu à écrire, sérialisé avant le retour.
     * @return Acceptation (réponse par poll), ou erreur sans requête.
     */
    std::expected<void, platform::ServiceError> requestSave(const CircuitFile &file);

    /**
     * @brief Récupère la réponse terminée, une seule fois.
     * @param none Aucun paramètre.
     * @return Réponse, ou absence si aucune opération n'est terminée.
     */
    [[nodiscard]] std::optional<CircuitStoreEvent> poll();

    /**
     * @brief Indique si une opération attend sa réponse.
     * @param none Aucun paramètre.
     * @return Vrai entre une requête acceptée et la récupération de sa réponse.
     */
    [[nodiscard]] bool busy() const noexcept;

private:
    /** @brief Stockage emprunté, nul si la plateforme n'en propose pas. */
    platform::IStorage *storage_;
    /** @brief Opération en cours. */
    std::optional<CircuitStoreEvent> inFlight_;
    /** @brief Réponse déjà connue sans stockage, rendue au prochain poll. */
    std::optional<CircuitStoreEvent> ready_;
};

} // namespace tinytracks::persistence
