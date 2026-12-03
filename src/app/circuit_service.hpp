/**
 * @file circuit_service.hpp
 * @brief Déclare le service des circuits de la session : circuit de démonstration chargé au
 *        démarrage et enregistrement ou chargement du circuit sur le stockage (P7.A).
 */
#pragma once

#include "editor/editor_controller.hpp"
#include "persistence/circuit_file.hpp"
#include "persistence/circuit_store.hpp"
#include "platform/common/services.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "ui/options_menu.hpp"

#include <optional>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/** @brief Réponse du stockage à une opération de circuit, traduite pour la session. */
struct CircuitResult {
    /** @brief Message à afficher dans la section Circuit du menu. */
    ui::OptionsNoticeKind notice{ui::OptionsNoticeKind::None};
    /** @brief Circuit lu et entièrement validé, à mettre à la place du circuit en cours. */
    std::optional<persistence::RestoredCircuit> restored;
};

/**
 * @brief Circuits de la session : choix et construction du circuit de démonstration, file d'une
 *        opération d'enregistrement ou de chargement et suivi de sa réponse.
 *
 * Une seule opération de circuit est en cours à la fois : la dernière demandée l'emporte. Le
 * remplacement effectif du circuit en jeu reste à la charge de la session.
 */
class CircuitService {
public:
    /**
     * @brief Choisit le circuit de démonstration construit au prochain démarrage et par la
     *        commande « Circuit de démonstration ».
     * @param layout Petite ville par défaut, ou circuit de recette de développement.
     * @return Aucun (void).
     */
    void setDemoLayout(railway::DemoLayout layout) noexcept;

    /**
     * @brief Branche le stockage des circuits et oublie toute opération en attente.
     * @param storage Stockage non propriétaire, nul s'il est indisponible ; il doit survivre
     *        jusqu'à stop.
     * @return Aucun (void).
     */
    void start(platform::IStorage *storage) noexcept;

    /**
     * @brief Débranche le stockage et oublie toute opération en attente.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stop() noexcept;

    /**
     * @brief Construit le circuit de démonstration choisi.
     * @param catalog Catalogue validé.
     * @return Rails du circuit, ou absence si sa construction échoue.
     */
    [[nodiscard]] std::optional<railway::PlacedRailList>
    demoRails(const railway::RailCatalog &catalog) const;

    /**
     * @brief Charge le catalogue partagé et le circuit de démonstration dans l'éditeur.
     * @param resources Ressources en lecture seule du jeu, dont rail_catalog.json.
     * @param editor Éditeur qui reçoit le catalogue et le circuit.
     * @return Vrai si le catalogue est lisible et valide et le circuit cohérent.
     */
    [[nodiscard]] bool loadInitial(platform::IResources &resources,
                                   editor::EditorController &editor) const;

    /**
     * @brief Met en attente un enregistrement ou un chargement, qui remplace toute opération
     *        encore en attente.
     * @param command Save ou Load ; les autres commandes sont ignorées.
     * @return Aucun (void).
     */
    void request(ui::CircuitCommand command) noexcept;

    /**
     * @brief Retire l'opération en attente si elle peut partir maintenant.
     * @param storageBusy Vrai si une autre requête (réglages) occupe le stockage.
     * @return Commande à lancer (Save ou Load), ou absence si rien n'attend ou si le stockage
     *         est occupé.
     */
    [[nodiscard]] std::optional<ui::CircuitCommand> takeRequest(bool storageBusy) noexcept;

    /**
     * @brief Lance l'écriture d'un circuit capturé.
     * @param file Contenu du circuit à écrire.
     * @return Vrai si le stockage a accepté la requête.
     */
    [[nodiscard]] bool save(const persistence::CircuitFile &file);

    /**
     * @brief Lance la lecture du circuit enregistré.
     * @param none Aucun paramètre.
     * @return Vrai si le stockage a accepté la requête.
     */
    [[nodiscard]] bool load();

    /**
     * @brief Récupère la réponse du stockage et la traduit : message, et circuit restauré
     *        seulement s'il est entièrement valide.
     * @param catalog Catalogue des pièces, pour reconstruire un circuit lu.
     * @return Résultat de l'opération terminée, ou absence sans réponse.
     */
    [[nodiscard]] std::optional<CircuitResult> poll(const railway::RailCatalog &catalog);

    /**
     * @brief Indique si une opération de circuit attend ou occupe le stockage.
     * @param none Aucun paramètre.
     * @return Vrai tant qu'une opération est en attente ou sans réponse.
     */
    [[nodiscard]] bool busy() const noexcept;

private:
    /** @brief Lecture et écriture du circuit enregistré sur le stockage de la session. */
    persistence::CircuitStore store_{nullptr};
    /** @brief Enregistrement ou chargement demandé, lancé dès que le stockage est libre. */
    std::optional<ui::CircuitCommand> pending_;
    /**
     * @brief Circuit de démonstration : petite ville par défaut, ou circuit de recette choisi
     *        par TINYTRACKS_DEMO_CIRCUIT.
     */
    railway::DemoLayout demoLayout_{railway::DemoLayout::Town};
};

} // namespace tinytracks::app
