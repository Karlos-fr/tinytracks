/**
 * @file circuit_service.cpp
 * @brief Implémente le choix du circuit de démonstration et le suivi des opérations de circuit.
 */
#include "app/circuit_service.hpp"

#include <exception>
#include <utility>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Choisit le circuit de démonstration.
 * @param layout Petite ville par défaut, ou circuit de recette de développement.
 * @return Aucun (void).
 */
void CircuitService::setDemoLayout(railway::DemoLayout layout) noexcept {
    demoLayout_ = layout;
}

/**
 * @brief Branche le stockage des circuits et oublie toute opération en attente.
 * @param storage Stockage non propriétaire, nul s'il est indisponible.
 * @return Aucun (void).
 */
void CircuitService::start(platform::IStorage *storage) noexcept {
    store_ = persistence::CircuitStore{storage};
    pending_.reset();
}

/**
 * @brief Débranche le stockage et oublie toute opération en attente.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void CircuitService::stop() noexcept {
    store_ = persistence::CircuitStore{nullptr};
    pending_.reset();
}

/**
 * @brief Construit le circuit de démonstration choisi.
 * @param catalog Catalogue validé.
 * @return Rails du circuit, ou absence si sa construction échoue.
 */
std::optional<railway::PlacedRailList>
CircuitService::demoRails(const railway::RailCatalog &catalog) const {
    const auto build = [this, &catalog]() {
        switch (demoLayout_) {
        case railway::DemoLayout::Turnouts:
            return railway::makeTurnoutDemoCircuit(catalog);
        case railway::DemoLayout::NetworkUncoupler:
            return railway::makeUncouplerDemoCircuit(catalog);
        case railway::DemoLayout::Storey:
            return railway::makeStoreyDemoCircuit(catalog);
        case railway::DemoLayout::Ramp:
            return railway::makeRampDemoCircuit(catalog);
        case railway::DemoLayout::Bridge:
            return railway::makeBridgeDemoCircuit(catalog);
        case railway::DemoLayout::InfinityLoop:
            return railway::makeInfinityLoopDemoCircuit(catalog);
        case railway::DemoLayout::Concentric:
            return railway::makeConcentricDemoCircuit(catalog);
        case railway::DemoLayout::Curves:
            return railway::makeCurvesDemoCircuit(catalog);
        case railway::DemoLayout::Roads:
            return railway::makeRoadsDemoCircuit(catalog);
        case railway::DemoLayout::Town:
            return railway::makeTownDemoCircuit(catalog);
        case railway::DemoLayout::TurnoutFamily:
        case railway::DemoLayout::TurnoutsSimple:
        case railway::DemoLayout::TurnoutsWye:
        case railway::DemoLayout::TurnoutsCurved:
        case railway::DemoLayout::TurnoutsThreeWay:
        case railway::DemoLayout::TurnoutsCrossover:
        case railway::DemoLayout::Network:
        case railway::DemoLayout::NetworkSlips:
        case railway::DemoLayout::NetworkCrossovers:
        case railway::DemoLayout::NetworkYard:
        case railway::DemoLayout::NetworkForks:
        case railway::DemoLayout::NetworkCrossings:
        case railway::DemoLayout::NetworkClose:
            return railway::makeTurnoutFamilyDemoCircuit(
                catalog, railway::turnoutFamilyPrefixes(demoLayout_));
        case railway::DemoLayout::Crossings:
            break;
        }
        return railway::makeDemoCircuit(catalog);
    };
    auto rails = build();
    if (!rails) {
        return std::nullopt;
    }
    return std::move(*rails);
}

/**
 * @brief Charge le catalogue partagé et le circuit de démonstration dans l'éditeur.
 * @param resources Ressources en lecture seule du jeu.
 * @param editor Éditeur qui reçoit le catalogue et le circuit.
 * @return Vrai si le catalogue est lisible et valide et le circuit cohérent.
 */
bool CircuitService::loadInitial(platform::IResources &resources,
                                 editor::EditorController &editor) const {
    const auto source = resources.read("rail_catalog.json");
    if (!source) {
        return false;
    }
    try {
        auto catalog = railway::parseRailCatalog(*source);
        auto rails = demoRails(catalog);
        return rails && editor.load(std::move(catalog), std::move(*rails));
    } catch (const std::exception &) {
        return false;
    }
}

/**
 * @brief Met en attente un enregistrement ou un chargement.
 * @param command Save ou Load ; les autres commandes sont ignorées.
 * @return Aucun (void).
 */
void CircuitService::request(ui::CircuitCommand command) noexcept {
    if (command == ui::CircuitCommand::Save || command == ui::CircuitCommand::Load) {
        pending_ = command;
    }
}

/**
 * @brief Retire l'opération en attente si elle peut partir maintenant.
 * @param storageBusy Vrai si une autre requête occupe le stockage.
 * @return Commande à lancer, ou absence.
 */
std::optional<ui::CircuitCommand> CircuitService::takeRequest(bool storageBusy) noexcept {
    if (!pending_ || store_.busy() || storageBusy) {
        return std::nullopt;
    }
    return std::exchange(pending_, std::nullopt);
}

/**
 * @brief Lance l'écriture d'un circuit capturé.
 * @param file Contenu du circuit à écrire.
 * @return Vrai si le stockage a accepté la requête.
 */
bool CircuitService::save(const persistence::CircuitFile &file) {
    return store_.requestSave(file).has_value();
}

/**
 * @brief Lance la lecture du circuit enregistré.
 * @param none Aucun paramètre.
 * @return Vrai si le stockage a accepté la requête.
 */
bool CircuitService::load() {
    return store_.requestLoad().has_value();
}

/**
 * @brief Récupère et traduit la réponse du stockage.
 * @param catalog Catalogue des pièces, pour reconstruire un circuit lu.
 * @return Résultat de l'opération terminée, ou absence sans réponse.
 */
std::optional<CircuitResult> CircuitService::poll(const railway::RailCatalog &catalog) {
    const auto event = store_.poll();
    if (!event) {
        return std::nullopt;
    }
    if (event->operation == persistence::CircuitOperation::Save) {
        return CircuitResult{event->status == persistence::CircuitStatus::Ok
                                 ? ui::OptionsNoticeKind::CircuitSaved
                                 : ui::OptionsNoticeKind::CircuitSaveFailed,
                             std::nullopt};
    }
    switch (event->status) {
    case persistence::CircuitStatus::Ok: {
        auto restored = persistence::restoreCircuit(*event->file, catalog);
        if (!restored) {
            return CircuitResult{ui::OptionsNoticeKind::CircuitInvalid, std::nullopt};
        }
        return CircuitResult{ui::OptionsNoticeKind::CircuitLoaded, std::move(*restored)};
    }
    case persistence::CircuitStatus::Missing:
        return CircuitResult{ui::OptionsNoticeKind::CircuitMissing, std::nullopt};
    case persistence::CircuitStatus::Invalid:
        return CircuitResult{ui::OptionsNoticeKind::CircuitInvalid, std::nullopt};
    case persistence::CircuitStatus::Unavailable:
    case persistence::CircuitStatus::StorageError:
        break;
    }
    return CircuitResult{ui::OptionsNoticeKind::CircuitLoadFailed, std::nullopt};
}

/**
 * @brief Indique si une opération de circuit attend ou occupe le stockage.
 * @param none Aucun paramètre.
 * @return Vrai tant qu'une opération est en attente ou sans réponse.
 */
bool CircuitService::busy() const noexcept {
    return pending_.has_value() || store_.busy();
}

} // namespace tinytracks::app
