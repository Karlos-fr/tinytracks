/**
 * @file game_session.hpp
 * @brief Déclare la session de jeu sans GPU : orchestration de chaque image entre horloge,
 *        entrées, caméra, interface, édition, simulation et monde vivant.
 */
#pragma once

#include "app/camera_modes.hpp"
#include "app/circuit_service.hpp"
#include "app/contemplation_mode.hpp"
#include "app/edit_feedback.hpp"
#include "app/frame_loop.hpp"
#include "app/pointer_gestures.hpp"
#include "app/rolling_stock_tool.hpp"
#include "app/settings_session.hpp"
#include "app/world_life.hpp"
#include "core/vehicle_instance.hpp"
#include "editor/editor_controller.hpp"
#include "persistence/circuit_file.hpp"
#include "platform/common/host_services.hpp"
#include "railway/demo_circuit.hpp"
#include "rendering/camera.hpp"
#include "rendering/contemplation.hpp"
#include "rendering/renderer.hpp"
#include "settings/key_bindings.hpp"
#include "settings/settings.hpp"
#include "simulation/simulation.hpp"
#include "ui/options_menu.hpp"
#include "ui/sky_clock.hpp"
#include "ui/speedometer.hpp"
#include "ui/toast.hpp"
#include "ui/toolbar.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

#ifdef NDEBUG
/** @brief Faux en build optimisé : la pseudo-locale n'est pas proposée au joueur. */
inline constexpr bool kOfferPseudoLocale{false};
#else
/** @brief Vrai en build de débogage : la pseudo-locale est proposée dans le menu Options. */
inline constexpr bool kOfferPseudoLocale{true};
#endif

/**
 * @brief Session de jeu indépendante du lanceur natif ou Web.
 *
 * Chaque image passe par la boucle à pas fixe (simulation et monde vivant), les entrées, le
 * mode contemplation, le menu Options, la barre d'outils et l'édition, puis les animations et
 * la préparation des vues ; draw ne fait qu'assembler l'image. Les réglages, les circuits, le
 * monde vivant, les retours de l'édition, les gestes du pointeur et la contemplation ont chacun
 * leur classe, possédée ici par valeur.
 */
class GameSession {
public:
    /**
     * @brief Associe un renderer dont la durée de vie dépasse celle de la session.
     * @param renderer Interface de rendu non propriétaire.
     * @param scene Plateau jouable normal ou diorama graphique de démonstration.
     * @return Aucun (constructeur).
     */
    explicit GameSession(rendering::IRenderer &renderer,
                         rendering::SceneKind scene = rendering::SceneKind::Board) noexcept;

    /**
     * @brief Choisit le circuit chargé par le prochain init et par la commande « Circuit de
     *        démonstration » (développement et recette).
     * @param layout Petite ville par défaut (Town), ou circuit de recette de développement
     *        (Crossings, Turnouts, Storey, Ramp, Bridge, InfinityLoop, Concentric, Curves,
     *        Roads).
     * @return Aucun (void).
     */
    void setDemoLayout(railway::DemoLayout layout) noexcept;

    /**
     * @brief Choisit la locomotive du train posé au premier lancement et par la démonstration
     *        (variable de développement TINYTRACKS_LOCOMOTIVE, tests) ; le joueur pose les
     *        siennes depuis le groupe « Matériel roulant » (N3.1).
     * @param kind Diesel par défaut, ou vapeur avec son tender.
     * @return Aucun (void).
     */
    void setDemoLocomotive(simulation::LocomotiveKind kind) noexcept;

    /**
     * @brief Démarre la session avec une locale initiale.
     * @param locale Identifiant système ou choix explicite de langue.
     * @param services Services possédés par la session, éventuellement indisponibles.
     * @return Vrai si la session a été initialisée.
     */
    bool init(std::string_view locale, platform::HostServices services = platform::HostServices{});

    /**
     * @brief Orchestre une image avec capture UI et suspension du temps logique.
     * @param seconds Delta réel en secondes.
     * @param raw État des entrées fourni par l'hôte.
     * @param viewport Dimensions de la surface.
     * @param lifecycle État de vie et disponibilité graphique fournis par l'hôte.
     * @return Vrai si une image a été dessinée.
     */
    bool frame(double seconds, const platform::RawInput &raw, core::Viewport viewport,
               platform::LifecycleSample lifecycle);

    /**
     * @brief Consulte les réglages courants du joueur, par exemple pour la lecture du clavier.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine image ou au prochain init.
     */
    [[nodiscard]] const settings::Settings &settings() const noexcept;

    /**
     * @brief Installe le fournisseur des libellés de touche selon la disposition du clavier.
     * @param glyphs Fournisseur de la plateforme, éventuellement vide (glyphes QWERTY).
     * @return Aucun (void).
     */
    void setKeyGlyphProvider(settings::KeyGlyphProvider glyphs);

    /**
     * @brief Indique si le menu Options est ouvert.
     * @param none Aucun paramètre.
     * @return Vrai entre son ouverture et sa fermeture.
     */
    [[nodiscard]] bool optionsOpen() const noexcept;

    /**
     * @brief Arrête la session sans dépendre de la fermeture du contexte graphique.
     *
     * Des réglages modifiés et pas encore écrits sont sauvegardés avant la libération du
     * stockage ; un échec est sans conséquence pour l'arrêt.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void shutdown() noexcept;

private:
    /**
     * @brief Oublie les vues et animations attachées aux rails du circuit en cours, avant un
     *        changement de circuit ou une nouvelle session.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clearWorldViews();

    /**
     * @brief Entre dans le mode contemplation ou en sort (P8.B3) : la touche dédiée ou
     *        kContemplationIdleSeconds d'inactivité y font entrer ; le premier geste en fait
     *        sortir et ramène la caméra du joueur.
     * @param raw Entrées brutes de l'image.
     * @param actions Actions de l'image.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Vrai si le mode est actif à cette image : les entrées ne doivent pas agir.
     */
    bool updateContemplation(const platform::RawInput &raw, const platform::InputActions &actions,
                             double seconds);

    /**
     * @brief Indique si une commande réaffectable vient d'être appuyée à cette image, d'après la
     *        première touche de l'image et les affectations du joueur (commandes de caméra N8).
     * @param actions Gestes de l'image, dont la première touche appuyée.
     * @param action Commande cherchée.
     * @return Vrai si la touche de l'image (avec l'état de Ctrl) est affectée à cette commande.
     */
    [[nodiscard]] bool keyFor(const platform::InputActions &actions,
                              settings::Action action) const noexcept;

    /**
     * @brief Applique les commandes de caméra de l'image (N8) : boutons de la colonne de caméra
     *        et touches réaffectables.
     * @param controls Commandes produites par la colonne de caméra.
     * @param actions Gestes de l'image.
     * @param viewport Dimensions de la surface, pour les proportions des cadrages.
     * @return Aucun (void).
     */
    void applyCameraControls(const ui::CameraBarActions &controls,
                             const platform::InputActions &actions, core::Viewport viewport);

    /**
     * @brief Calcule le rectangle au sol couvert par toutes les pièces posées (empreintes
     *        comprises), cadré par la vue d'ensemble (N8.1).
     * @param none Aucun paramètre.
     * @return Rectangle en unités du monde, ou absence sur un plateau vide.
     */
    [[nodiscard]] std::optional<rendering::GroundBounds> circuitBounds() const;

    /**
     * @brief Monte à bord du véhicule choisi (N8.2) : véhicule ferroviaire sélectionné, sinon
     *        voiture désignée par un clic, sinon le suivant dans l'ordre des trains (tête du train
     *        actif d'abord) puis des voitures ; un nouvel appui passe au véhicule suivant.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void rideVehicle();

    /**
     * @brief Poursuit la locomotive de tête du train actif (N8.3) ; un nouvel appui pendant la
     *        poursuite rend la vue d'avant.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void chaseActiveTrain();

    /**
     * @brief Enregistre la vue actuelle dans un emplacement de point de vue (N8.5).
     * @param slot Emplacement, de 1 à persistence::kMaxCameraViews.
     * @return Aucun (void).
     */
    void saveView(int slot);

    /**
     * @brief Revient en glissant au point de vue d'un emplacement, ou signale qu'il est vide
     *        (N8.5).
     * @param slot Emplacement, de 1 à persistence::kMaxCameraViews.
     * @return Aucun (void).
     */
    void recallView(int slot);

    /**
     * @brief Traduit les points de vue de la session pour le fichier de circuit (N8.5).
     * @param none Aucun paramètre.
     * @return Points de vue enregistrés, par emplacement croissant, bornés aux limites du
     *         format.
     */
    [[nodiscard]] std::vector<persistence::SavedView> savedViews() const;

    /**
     * @brief Remplace les points de vue de la session par ceux d'un fichier déjà validé.
     * @param views Points de vue lus, emplacements de 1 à persistence::kMaxCameraViews.
     * @return Aucun (void).
     */
    void restoreViews(std::span<const persistence::SavedView> views);

    /**
     * @brief Désigne la voiture touchée par un clic hors du mode voitures (N8.2).
     * @param ray Rayon du pointeur, ou absence hors du plateau.
     * @return Aucun (void).
     */
    void chooseCarAlong(const std::optional<core::Ray> &ray);

    /**
     * @brief Indique si un outil est en cours : Échap l'annule au lieu d'ouvrir le menu.
     * @param none Aucun paramètre.
     * @return Vrai avec une pièce en main, un collage, un glissement, un rectangle ou une
     *         sélection non vide.
     */
    [[nodiscard]] bool toolActive() const noexcept;

    /**
     * @brief Applique la règle d'Échap : capture, menu, outil, puis ouverture du menu.
     *
     * Échap n'est transmise au monde (actions.cancel) que pour annuler un outil. L'appui qui
     * ouvre le menu ne lui est pas retransmis, pour qu'il ne se referme pas dans la même image.
     * @param actions Gestes de l'image, modifiés sur place.
     * @return Aucun (void).
     */
    void routeEscape(platform::InputActions &actions);

    /**
     * @brief Fait vivre le menu Options et applique ses changements de réglages.
     * @param actions Gestes de l'image (pointeur, appui, tap et première touche).
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Vrai si le menu capte les entrées de cette image.
     */
    bool updateOptions(const platform::InputActions &actions, core::Viewport viewport,
                       double seconds);

    /**
     * @brief Applique une commande de la section Circuit : vider ou recharger la démonstration
     *        aussitôt, enregistrer ou charger dès que le stockage est libre.
     * @param command Commande demandée (déjà confirmée si elle remplace le circuit).
     * @return Aucun (void).
     */
    void handleCircuitCommand(ui::CircuitCommand command);

    /**
     * @brief Lance l'opération de circuit en attente quand le stockage est libre, puis traite sa
     *        réponse : message de résultat, et circuit remplacé seulement s'il est entièrement
     *        valide.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void serviceCircuit();

    /**
     * @brief Remplace le circuit en cours par un circuit déjà validé, avec ses aiguillages et son
     *        train ; la flotte remplacée est gardée par l'historique (Annuler la rend).
     * @param rails Rails du nouveau circuit.
     * @param turnouts Positions des aiguillages hors voie directe.
     * @param train Train à l'arrêt d'un fichier antérieur à N3.7, ou absence.
     * @param garlands Effets des guirlandes des décors, par instance du nouveau circuit.
     * @param demoTrain Vrai pour poser le train de démonstration si le circuit n'en a pas
     *        (démonstration) ; faux pour un circuit chargé ou vidé, qui reste sans train.
     * @param fleet Flotte entière d'un fichier (N3.7), prioritaire sur train, ou absence.
     * @return Aucun (void).
     */
    void
    replaceCircuit(railway::PlacedRailList rails,
                   std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
                   std::optional<simulation::Train> train,
                   std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands,
                   bool demoTrain, std::optional<simulation::Fleet> fleet = std::nullopt);

    /**
     * @brief Passe la guirlande d'un décor à l'effet suivant : le sapin rebondit et un message
     *        nomme le nouvel effet.
     * @param decor Décor dont le boîtier a été cliqué.
     * @return Aucun (void).
     */
    void cycleGarland(core::InstanceId decor);

    /**
     * @brief Annule ou rétablit une modification du circuit (P7.B) et fait rebondir les pièces
     *        qui réapparaissent ou reprennent leur place.
     *
     * Après une étape ordinaire, aiguillages et convois restent en place : les identifiants
     * gardent leur sens (un convoi dont la voie disparaît reste immobilisé jusqu'à son retour).
     * Une étape de la flotte (pose, suppression, déplacement, dételage de véhicules) rend la
     * flotte d'alors. Après un remplacement du circuit entier, les aiguillages repartent au repos
     * et la flotte d'alors revient.
     * @param forward Vrai pour Rétablir, faux pour Annuler.
     * @return Aucun (void).
     */
    void travelHistory(bool forward);

    /**
     * @brief Pose le train de démonstration, locomotive et premier wagon, si la flotte est vide
     *        (premier lancement et circuit de démonstration).
     *
     * Le premier rail qui peut le contenir sans couvrir d'aiguillage (marge kTurnoutClearance
     * comprise) est préféré, pour que le joueur puisse manœuvrer aussitôt ; à défaut, le premier
     * rail qui le contient ; à défaut de place pour le wagon, la locomotive seule. Un train dont
     * la voie disparaît n'est plus reposé ailleurs (N3.4).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void ensureTrain();

    /**
     * @brief Applique l'outil du matériel roulant à l'image : choix d'un véhicule dans la barre,
     *        Tourner, Supprimer, pose, clic et soulèvement (N3.1, N3.3).
     * @param controls Actions produites par la barre d'outils pour cette image.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking.
     * @return Vrai si le geste du pointeur appartient à l'outil à cette image.
     */
    bool applyStockControls(const ui::ToolbarActions &controls,
                            const platform::InputActions &actions, core::Viewport viewport);

    /**
     * @brief Traduit les événements de la simulation : message bref d'un accostage trop rapide.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reportSimulationEvents();

    /**
     * @brief Index de la palette de la barre à montrer comme choisi : pièce en main, sinon
     *        véhicule en main.
     * @param none Aucun paramètre.
     * @return Index dans la palette de la barre, ou absence.
     */
    [[nodiscard]] std::optional<std::size_t> toolbarChoice() const noexcept;

    /**
     * @brief Transmet les commandes clavier de conduite à la locomotive.
     *
     * Le tactile n'a pas encore de commande de conduite : il viendra avec l'interface de jeu.
     * @param actions Gestes normalisés de cette image.
     * @return Aucun (void).
     */
    void applyTrainControls(const platform::InputActions &actions);

    /**
     * @brief Anime le compteur de vitesse d'après la locomotive et compose son chiffre.
     *
     * Le cadran s'efface pendant que le menu Options est visible et se range sans locomotive.
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateSpeedometer(core::Viewport viewport, double seconds);

    /**
     * @brief Compose l'horloge du ciel (P8.B1) : heure du monde, ou heure figée de l'ambiance.
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @return Aucun (void).
     */
    void updateSkyClock(core::Viewport viewport);

    /**
     * @brief Prépare les éléments des convois à dessiner, ceux du train actif et ceux du
     *        véhicule sélectionné, ainsi que les cheminées des locomotives à vapeur.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateTrainView();

    /**
     * @brief Applique les commandes d'édition de l'image : palette, mode voitures, annuler et
     *        rétablir, copier-coller, rotation, suppression, pont, aperçu, leviers, caméra, tap,
     *        geste du pointeur et Échap.
     * @param controls Actions produites par la barre d'outils pour cette image.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking.
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    bool applyEditorControls(const ui::ToolbarActions &controls,
                             const platform::InputActions &actions, core::Viewport viewport);

    /**
     * @brief Applique la commande pont ou viaduc à la sélection.
     *
     * Accepté : les rails changés rebondissent (un seul anneau) ; les rails ignorés tremblent
     * dans une lueur rose terre avec un message bref. Refusé : les rails concernés tremblent et
     * le message explique pourquoi.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void applyBridgeCommand();

    /**
     * @brief Applique Copier et Coller (tuiles ou Ctrl+C / Ctrl+V).
     *
     * Copier remplace le presse-papiers et fait cligner les pièces copiées. Coller prend le
     * groupe en main en fantôme sous le pointeur (ou au centre de la vue si le pointeur est sur
     * l'interface) ; recliquer sur la tuile Coller le repose. Un collage ne commence pas pendant
     * un geste du pointeur, pour ne pas lui voler son groupe.
     * @param controls Actions produites par la barre d'outils pour cette image.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking du sol.
     * @return Aucun (void).
     */
    void applyClipboardControls(const ui::ToolbarActions &controls,
                                const platform::InputActions &actions, core::Viewport viewport);

    /**
     * @brief Pose une copie du fantôme : rebonds et anneau, ou secousse douce en cas de refus.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void finishPaste();

    /**
     * @brief Indique si un clic peut commander un levier : rien en main, aucun outil actif.
     * @param none Aucun paramètre.
     * @return Vrai sans pièce de la palette, collage, déplacement ni geste de glissement.
     */
    [[nodiscard]] bool leverCommandAvailable() const noexcept;

    /**
     * @brief Recherche le levier d'aiguillage sous le pointeur, chacun à la hauteur de sa voie.
     *
     * La zone de clic vaut kTurnoutLeverPickRadius autour du boîtier, agrandie si besoin pour
     * couvrir au moins kLeverMinPickPixels à l'écran quand la caméra est éloignée (l'écart au sol
     * entre deux pixels voisins est le même à toutes les hauteurs en vue orthographique).
     * @param pointer Position du pointeur, en pixels logiques.
     * @param viewport Dimensions de la surface.
     * @return Aiguillage dont le levier est visé, ou absence.
     */
    [[nodiscard]] std::optional<core::InstanceId> leverUnder(core::Vec2 pointer,
                                                             core::Viewport viewport) const;

    /**
     * @brief Bascule l'aiguillage dont le levier est sous le pointeur, ou change l'effet de la
     *        guirlande dont le boîtier est visé.
     *
     * Un refus (train sur l'aiguillage ou lames encore en mouvement) fait trembler le levier
     * dans une lueur rose terre ; sous un train, un message bref explique pourquoi.
     * @param pointer Position du pointeur, en pixels logiques.
     * @param viewport Dimensions de la surface.
     * @return Vrai si un levier ou un boîtier était visé (le clic est alors consommé, accepté ou
     *         non).
     */
    bool toggleLeverAt(core::Vec2 pointer, core::Viewport viewport);

    /**
     * @brief Prépare les vues de l'image : train, monde vivant (dont l'heure du jour et les
     *        barrières, qui avancent au temps des animations) et supports.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void prepareViews();

    /**
     * @brief Assemble l'image à partir des vues préparées, compose ses textes traduits et la
     *        transmet au renderer, sans faire avancer le jeu.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void draw();

    /**
     * @brief Expose les éléments des convois préparés pour l'image.
     * @param none Aucun paramètre.
     * @return Vue sur vehicles_.
     */
    [[nodiscard]] std::span<const core::VehicleInstance> vehicles() const noexcept;

    /** @brief Renderer non propriétaire. */
    rendering::IRenderer &renderer_;
    /** @brief Plateau jouable normal ou diorama graphique demandé au lancement. */
    rendering::SceneKind scene_{rendering::SceneKind::Board};
    /** @brief Services non graphiques détenus par la session (stockage, ressources). */
    platform::HostServices services_;
    /** @brief Circuit, catalogue et état d'édition. */
    editor::EditorController editor_;
    /** @brief État logique avancé par pas fixes. */
    simulation::Simulation simulation_;
    /** @brief Horloge et état de vie. */
    FrameLoop loop_;
    /** @brief Normalisation des gestes. */
    platform::InputMapper input_;
    /** @brief Caméra orthographique du joueur : pan, orbite, zoom et picking. */
    rendering::CameraController camera_;
    /** @brief Barre d'outils : capture du pointeur, actions et animations. */
    ui::ToolbarController toolbar_;
    /** @brief Réglages du joueur, leur stockage et les catalogues de traduction. */
    SettingsSession settings_;
    /** @brief Circuit de démonstration et enregistrement ou chargement du circuit. */
    CircuitService circuits_;
    /** @brief Monde vivant : heure, météo, voitures, lumières et traces. */
    WorldLife world_;
    /** @brief Retours visuels de l'édition. */
    EditFeedback feedback_;
    /** @brief Rectangle de sélection et glissement des groupes. */
    PointerGestures gestures_;
    /** @brief Mode contemplation (P8.B3). */
    ContemplationMode contemplation_;
    /** @brief Fonctions de caméra du joueur (N8) : vue d'ensemble, à bord, poursuite, retours. */
    CameraModes cameraModes_;
    /** @brief Colonne des boutons de caméra (N8), au bord droit de l'écran. */
    ui::CameraBarController cameraBar_;
    /** @brief Texte traduit de l'info-bulle de la colonne de caméra de l'image courante. */
    std::string cameraTooltip_;
    /** @brief Outil du matériel roulant : pose, clic, soulèvement et suppression (N3.1). */
    RollingStockTool stock_;
    /** @brief Menu Options : ouverture, navigation, capture et animations. */
    ui::OptionsMenuController options_{kOfferPseudoLocale};
    /** @brief Textes traduits du menu, recomposés à chaque image où il est visible. */
    ui::OptionsMenuText optionsText_;
    /** @brief Libellés des touches selon la disposition réelle, fournis par la plateforme. */
    settings::KeyGlyphProvider keyGlyphs_;
    /** @brief Message bref en haut de l'écran. */
    ui::Toast toast_;
    /** @brief Texte de l'info-bulle de l'image courante. */
    std::string tooltipText_;
    /** @brief Compteur de vitesse : aiguille, sens et rebonds. */
    ui::SpeedometerController speedometer_;
    /** @brief Chiffre de vitesse de l'image courante, en km/h « jouet ». */
    std::string speedText_;
    /** @brief Heure du monde affichée pour l'image. */
    ui::SkyClockView skyClock_;
    /**
     * @brief Point touché au dernier tap (sur la voie visée, sinon au sol), affiché comme
     *        marqueur de picking.
     */
    std::optional<core::Vec3> selected_;
    /** @brief Éléments de tous les convois à dessiner, convoi après convoi. */
    std::vector<core::VehicleInstance> vehicles_;
    /** @brief Début et fin dans vehicles_ des éléments du train actif (halo). */
    std::pair<std::size_t, std::size_t> activeParts_{};
    /** @brief Début et fin dans vehicles_ des éléments du véhicule sélectionné. */
    std::pair<std::size_t, std::size_t> selectedParts_{};
    /** @brief Locomotives à vapeur de l'image, qui fument. */
    std::vector<SteamSource> steam_;
    /** @brief Locomotives de tête des trains de l'image, filmées par la contemplation (N3.5). */
    std::vector<rendering::ContemplationTrain> trainMarks_;
    /** @brief Véhicules que la caméra embarquée peut accompagner à cette image (N8.2). */
    std::vector<rendering::RideMark> rideMarks_;
    /** @brief Voiture désignée par le dernier clic, embarquée par le bouton (N8.2). */
    std::optional<std::uint64_t> chosenCar_;
    /** @brief Double-clic dans le vide, qui rend la vue précédente (N8.4). */
    DoubleTapDetector voidTaps_;
    /** @brief Horloge réelle de la session, en secondes, pour les double-clics. */
    double clock_{};
    /** @brief Point visé par le zoom de l'image (N8.6) : pointeur, ou milieu d'un pincement. */
    core::Vec2 zoomFocus_{};
    /** @brief Points de vue mémorisés (N8.5), emplacements 1 à 4 aux rangs 0 à 3. */
    std::array<std::optional<rendering::CameraPose>, persistence::kMaxCameraViews> views_{};
    /** @brief Locomotive du train de démonstration (développement et tests, N2). */
    simulation::LocomotiveKind demoLocomotive_{simulation::LocomotiveKind::Diesel};
    /** @brief Attend la fin des gestes maintenus pendant la suspension ou une fermeture. */
    bool suppressInput_{};
    /** @brief Vrai si le mode voitures est actif : un clic ajoute ou retire une voiture. */
    bool carMode_{};
};

} // namespace tinytracks::app
