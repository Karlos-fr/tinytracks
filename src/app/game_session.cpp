/**
 * @file game_session.cpp
 * @brief Implémente l'orchestration d'une image de la session et les commandes du joueur qui
 *        relient interface, édition, simulation et monde vivant.
 */
#include "app/game_session.hpp"

#include "core/flat_board.hpp"
#include "railway/decor.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_pose.hpp"
#include "railway/turnout_board.hpp"
#include "ui/theme.hpp"
#include "ui/toolbar_text.hpp"
#include "world/garland.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

/** @brief Nombre de wagons attelés au train posé automatiquement (P6.B : le premier wagon). */
constexpr std::size_t kDemoWagons{1};

/** @brief Position de pointeur hors de toute surface, donnée au monde sous un menu modal. */
constexpr tinytracks::core::Vec2 kNowhere{-1.0e6, -1.0e6};

/**
 * @brief Donne la clé du message bref qui explique un refus de la commande pont ou viaduc.
 * @param error Motif du refus ou de l'inéligibilité.
 * @return Clé de traduction stable.
 */
std::string_view bridgeMessageKey(tinytracks::railway::BridgeError error) noexcept {
    using tinytracks::railway::BridgeError;
    switch (error) {
    case BridgeError::TooLow:
        return "ui.bridge.too_low";
    case BridgeError::Sloped:
        return "ui.bridge.sloped";
    case BridgeError::PierConflict:
        return "ui.bridge.pier_blocked";
    case BridgeError::SupportConflict:
        return "ui.bridge.support_blocked";
    case BridgeError::Clearance:
        return "ui.bridge.clearance";
    case BridgeError::EmptySelection:
    case BridgeError::UnsupportedPiece:
        break;
    }
    return "ui.bridge.unsupported";
}

/**
 * @brief Retire d'une image les gestes du pointeur captés par la colonne de caméra (N8) : la
 *        barre d'outils et le plateau ne les voient pas.
 * @param actions Gestes de l'image, modifiés sur place ; le clavier est conservé.
 * @return Aucun (void).
 */
void stripPointer(tinytracks::platform::InputActions &actions) noexcept {
    actions.pointer = kNowhere;
    actions.pressed = false;
    actions.down = false;
    actions.released = false;
    actions.tap = false;
    actions.secondaryTap = false;
    actions.pan = {};
    actions.orbit = {};
    actions.zoom = 0.0;
}

/**
 * @brief Compose l'info-bulle traduite d'un bouton de caméra, avec la touche courante de sa
 *        commande.
 * @param button Bouton décrit.
 * @param bindings Affectations courantes du joueur.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Libellés des touches selon la disposition du clavier, éventuellement vide.
 * @return Texte de l'info-bulle.
 */
std::string cameraTooltipText(tinytracks::ui::CameraButton button,
                              const tinytracks::settings::KeyBindings &bindings,
                              const tinytracks::i18n::Catalogs &catalogs,
                              const tinytracks::settings::KeyGlyphProvider &glyphs) {
    using tinytracks::settings::Action;
    switch (button) {
    case tinytracks::ui::CameraButton::Overview:
        return tinytracks::settings::formatShortcut(
            "ui.camera.overview", bindings.chords(Action::OverviewCamera), catalogs, glyphs);
    case tinytracks::ui::CameraButton::Onboard:
        return std::string{catalogs.text("ui.camera.onboard")};
    case tinytracks::ui::CameraButton::Chase:
        return std::string{catalogs.text("ui.camera.chase")};
    case tinytracks::ui::CameraButton::View1:
    case tinytracks::ui::CameraButton::View2:
    case tinytracks::ui::CameraButton::View3:
    case tinytracks::ui::CameraButton::View4: {
        // Le numéro de l'emplacement est aussi sa touche : il remplace chaque {slot}.
        std::string text{catalogs.text("ui.camera.view")};
        const std::string digit =
            std::to_string(tinytracks::ui::cameraViewSlot(button).value_or(1));
        constexpr std::string_view kSlot{"{slot}"};
        for (auto at = text.find(kSlot); at != std::string::npos; at = text.find(kSlot, at)) {
            text.replace(at, kSlot.size(), digit);
            at += digit.size();
        }
        return text;
    }
    }
    return {};
}

} // namespace

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Associe un renderer dont la durée de vie dépasse celle de la session.
 * @param renderer Interface de rendu non propriétaire.
 * @param scene Plateau jouable normal ou diorama graphique de démonstration.
 * @return Aucun (constructeur).
 */
GameSession::GameSession(rendering::IRenderer &renderer, rendering::SceneKind scene) noexcept
    : renderer_(renderer), scene_(scene), settings_(renderer) {
}

/**
 * @brief Choisit le circuit chargé par le prochain init.
 * @param layout Petite ville par défaut, ou circuit de recette de développement.
 * @return Aucun (void).
 */
void GameSession::setDemoLayout(railway::DemoLayout layout) noexcept {
    circuits_.setDemoLayout(layout);
}

/**
 * @brief Choisit la locomotive du train posé au premier lancement et par la démonstration.
 * @param kind Diesel par défaut, ou vapeur avec son tender.
 * @return Aucun (void).
 */
void GameSession::setDemoLocomotive(simulation::LocomotiveKind kind) noexcept {
    demoLocomotive_ = kind;
}

/**
 * @brief Démarre la session avec une locale initiale.
 * @param locale Identifiant système ou choix explicite de langue.
 * @param services Services possédés par la session.
 * @return Vrai si la session a été initialisée.
 */
bool GameSession::init(std::string_view locale, platform::HostServices services) {
    if (!loop_.init()) {
        return false;
    }
    services_ = std::move(services);
    settings_.start(locale, services_.storage.get());
    options_ = ui::OptionsMenuController{kOfferPseudoLocale};
    toast_.clear();
    circuits_.start(services_.storage.get());
    world_.reset();
    carMode_ = false;
    camera_ = {};
    cameraModes_.reset();
    cameraBar_.reset();
    editor_.clear();
    if (scene_ == rendering::SceneKind::Board) {
        camera_.setTargetBounds(core::FlatBoard::kHalfExtent);
        if (services_.resources && !circuits_.loadInitial(*services_.resources, editor_)) {
            shutdown();
            return false;
        }
    }
    input_.reset();
    toolbar_.reset();
    simulation_.reset();
    clearWorldViews();
    // Premier lancement : un train comme avant N3, le joueur pose ensuite les siens.
    ensureTrain();
    suppressInput_ = false;
    return true;
}

/**
 * @brief Oublie les vues et animations attachées aux rails du circuit en cours.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::clearWorldViews() {
    selected_.reset();
    vehicles_.clear();
    activeParts_ = {};
    selectedParts_ = {};
    steam_.clear();
    trainMarks_.clear();
    rideMarks_.clear();
    stock_.reset();
    feedback_.reset();
    world_.forgetCircuit();
    gestures_.reset();
}

/**
 * @brief Orchestre une image avec capture UI et suspension du temps logique.
 * @param seconds Delta réel en secondes.
 * @param raw État des entrées fourni par l'hôte.
 * @param viewport Dimensions de la surface.
 * @param lifecycle État de vie et disponibilité graphique fournis par l'hôte.
 * @return Vrai si une image a été dessinée.
 */
bool GameSession::frame(double seconds, const platform::RawInput &raw, core::Viewport viewport,
                        platform::LifecycleSample lifecycle) {
    if (lifecycle.quitRequested) {
        shutdown();
        return false;
    }
    if (!lifecycle.active || !lifecycle.graphicsReady) {
        loop_.pause();
        input_.reset();
        toolbar_.releasePointer();
        // Un glissement interrompu ne reçoit jamais son relâchement : il est annulé.
        gestures_.abort(editor_, feedback_);
        return false;
    }
    if (loop_.state() == AppState::Paused) {
        loop_.resume();
        seconds = 0.0;
        // Un geste commencé avant la suspension ne doit pas produire de tap.
        suppressInput_ = true;
    }
    const auto batch = loop_.frame(seconds);
    if (!batch) {
        return false;
    }
    if (const auto warning = settings_.poll(); !warning.empty()) {
        toast_.show(warning);
    }
    serviceCircuit();
    for (int step = 0; step < batch->steps; ++step) {
        simulation_.step(editor_.catalog(), editor_.railList(), editor_.network());
        world_.step(core::FrameClock::kStepSeconds, editor_, settings_.current().weather);
    }
    // Collision (N3.6) : Annuler revient avant le choc, convois accidentés arrêtés.
    if (auto beforeCrash = simulation_.takeCrashSnapshot()) {
        stock_.clearSelection();
        editor_.rememberFleet(std::move(*beforeCrash));
    }
    world_.stepCrash(batch->steps * core::FrameClock::kStepSeconds, simulation_.takeImpacts(),
                     simulation_.wrecks());
    reportSimulationEvents();
    platform::RawInput effective = raw;
    if (suppressInput_) {
        suppressInput_ = raw.touchCount > 0 || raw.primaryDown || raw.panDown || raw.orbitDown;
        effective = {};
        effective.pointer = raw.pointer;
    }
    auto actions = input_.map(effective);
    if (std::isfinite(seconds) && seconds > 0.0) {
        clock_ += seconds;
    }
    // Zoom vers le pointeur (N8.6) : un pincement vise le milieu des deux doigts.
    zoomFocus_ = effective.touchCount >= 2
                     ? core::Vec2{(effective.pointer.x + effective.secondTouch.x) * 0.5,
                                  (effective.pointer.y + effective.secondTouch.y) * 0.5}
                     : actions.pointer;
    // Mode contemplation (P8.B3) : le premier geste en sort, sans agir sur le jeu.
    if (updateContemplation(effective, actions, seconds)) {
        actions = {};
        actions.pointer = kNowhere;
    }
    routeEscape(actions);
    // Menu visible = modal : il reçoit pointeur et clavier, le monde ne reçoit rien.
    const bool modal = updateOptions(actions, viewport, seconds);
    if (modal) {
        actions = {};
        actions.pointer = kNowhere;
    }
    // Colonne de caméra (N8) : un geste commencé sur elle ne va ni à la barre ni au plateau.
    ui::CameraBarContext cameraContext{};
    cameraContext.hidden = options_.isVisible();
    cameraContext.active[ui::cameraButtonIndex(ui::CameraButton::Onboard)] =
        cameraModes_.mode() == CameraMode::Onboard;
    cameraContext.active[ui::cameraButtonIndex(ui::CameraButton::Chase)] =
        cameraModes_.mode() == CameraMode::Chase;
    for (std::size_t slot = 0; slot < views_.size(); ++slot) {
        cameraContext.marked[ui::cameraButtonIndex(ui::CameraButton::View1) + slot] =
            views_[slot].has_value();
    }
    const auto cameraControls = cameraBar_.update(cameraContext, actions, viewport, seconds);
    if (cameraControls.consumed) {
        stripPointer(actions);
    }
    const bool hasSelection = !editor_.selection().empty();
    const bool vehicleChosen = stock_.selected().valid();
    const auto controls = toolbar_.update(
        {toolbarChoice(), hasSelection || vehicleChosen, hasSelection, !editor_.clipboard().empty(),
         editor_.pasting(), hasSelection && editor_.bridgeAvailable(), hasSelection,
         editor_.canUndo(), editor_.canRedo(), carMode_},
        actions, viewport, seconds);
    if (!modal) {
        if (actions.recenter) {
            // R quitte aussi les fonctions de caméra : la vue de référence remplace tout.
            cameraModes_.reset();
            camera_.recenter();
        }
        applyCameraControls(cameraControls, actions, viewport);
        applyTrainControls(actions);
        if (!applyEditorControls(controls, actions, viewport)) {
            return false;
        }
    }
    // Le stockage n'accepte qu'une requête à la fois : le circuit passe d'abord.
    if (const auto warning = settings_.saveIfNeeded(options_.isOpen() || circuits_.busy());
        !warning.empty()) {
        toast_.show(warning);
    }
    toast_.update(seconds);
    updateSpeedometer(viewport, seconds);
    updateSkyClock(viewport);
    camera_.update(seconds);
    if (contemplation_.active()) {
        camera_.setPose(contemplation_.shot(seconds, makeContemplationScene(editor_, trainMarks_)));
    }
    feedback_.update(seconds, editor_, camera_, simulation_.turnouts());
    prepareViews();
    // Après les vues : la caméra embarquée suit les véhicules tels qu'ils seront dessinés.
    if (cameraModes_.update(seconds, camera_, rideMarks_)) {
        toast_.show("ui.camera.lost");
    }
    draw();
    return true;
}

/**
 * @brief Consulte les réglages courants du joueur.
 * @param none Aucun paramètre.
 * @return Référence valable jusqu'à la prochaine image ou au prochain init.
 */
const settings::Settings &GameSession::settings() const noexcept {
    return settings_.current();
}

/**
 * @brief Installe le fournisseur des libellés de touche selon la disposition du clavier.
 * @param glyphs Fournisseur de la plateforme, éventuellement vide.
 * @return Aucun (void).
 */
void GameSession::setKeyGlyphProvider(settings::KeyGlyphProvider glyphs) {
    keyGlyphs_ = std::move(glyphs);
}

/**
 * @brief Indique si le menu Options est ouvert.
 * @param none Aucun paramètre.
 * @return Vrai entre son ouverture et sa fermeture.
 */
bool GameSession::optionsOpen() const noexcept {
    return options_.isOpen();
}

/**
 * @brief Arrête la session sans dépendre de la fermeture du contexte graphique.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::shutdown() noexcept {
    settings_.stop();
    circuits_.stop();
    loop_.shutdown();
    services_ = {};
    editor_.clear();
    input_.reset();
    toolbar_.reset();
}

/**
 * @brief Entre dans le mode contemplation ou en sort.
 * @param raw Entrées brutes de l'image.
 * @param actions Actions de l'image.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Vrai si le mode est actif à cette image.
 */
bool GameSession::updateContemplation(const platform::RawInput &raw,
                                      const platform::InputActions &actions, double seconds) {
    switch (contemplation_.watch(raw, actions, seconds, options_.isVisible())) {
    case ContemplationChange::Leave:
        camera_.returnTo(contemplation_.leave());
        // Le geste de sortie ne doit pas finir en clic sur le plateau au relâchement.
        suppressInput_ = true;
        input_ = platform::InputMapper{};
        return true;
    case ContemplationChange::Enter:
        editor_.releasePiece();
        editor_.cancelPaste();
        stock_.cancel(simulation_);
        stock_.release();
        carMode_ = false;
        // Le réalisateur prend la caméra : les fonctions de caméra du joueur s'arrêtent.
        cameraModes_.reset();
        contemplation_.enter(camera_.pose(), makeContemplationScene(editor_, trainMarks_));
        return true;
    case ContemplationChange::None:
        break;
    }
    return contemplation_.active();
}

/**
 * @brief Indique si un outil est en cours.
 * @param none Aucun paramètre.
 * @return Vrai avec une pièce en main, un collage, un glissement, un rectangle ou une sélection.
 */
bool GameSession::toolActive() const noexcept {
    return editor_.activePiece().has_value() || editor_.pasting() || editor_.moving() ||
           gestures_.dragging() || !editor_.selection().empty() || stock_.active();
}

/**
 * @brief Applique la règle d'Échap.
 * @param actions Gestes de l'image, modifiés sur place.
 * @return Aucun (void).
 */
void GameSession::routeEscape(platform::InputActions &actions) {
    if (!actions.cancel) {
        return;
    }
    // Sans outil ni menu, Échap quitte d'abord la fonction de caméra en cours (N8.2)
    // ou revient en glissant à la vue d'avant la vue d'ensemble (N8.4).
    if (!options_.isOpen() && !toolActive() && cameraModes_.goBack(camera_)) {
        actions.cancel = false;
        actions.key.reset();
        return;
    }
    switch (ui::routeEscape(options_.isOpen(), options_.isCapturing(), toolActive())) {
    case ui::EscapeRoute::OpenMenu:
        options_.open(settings_.current());
        actions.cancel = false;
        actions.key.reset();
        break;
    case ui::EscapeRoute::CloseMenu:
    case ui::EscapeRoute::CancelCapture:
        // Le menu traite Échap comme une touche : fermeture ou fin de la capture.
        actions.cancel = false;
        actions.key = settings::KeyChord{settings::Key::Escape, false};
        break;
    case ui::EscapeRoute::CancelTool:
        break;
    }
}

/**
 * @brief Fait vivre le menu Options et applique ses changements de réglages.
 * @param actions Gestes de l'image.
 * @param viewport Dimensions de la surface, en pixels logiques.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Vrai si le menu capte les entrées de cette image.
 */
bool GameSession::updateOptions(const platform::InputActions &actions, core::Viewport viewport,
                                double seconds) {
    if (!options_.isVisible()) {
        return false;
    }
    ui::OptionsMenuInput input{actions.pointer, actions.pressed, actions.released, actions.tap,
                               actions.key};
    // Maj maintenue : Maj+Tab et Ctrl+Maj+Tab parcourent le menu à rebours.
    input.shift = actions.fine;
    const auto events = options_.update(settings_.edit(), input, viewport, seconds);
    if (events.changed) {
        settings_.markChanged();
    } else if (events.languageChanged) {
        settings_.apply();
    }
    if (events.closed) {
        // Un bouton encore enfoncé à la fermeture ne doit pas agir sur le plateau.
        suppressInput_ = true;
    }
    if (events.circuit) {
        handleCircuitCommand(*events.circuit);
    }
    return events.consumed;
}

/**
 * @brief Applique une commande de la section Circuit.
 * @param command Commande demandée.
 * @return Aucun (void).
 */
void GameSession::handleCircuitCommand(ui::CircuitCommand command) {
    switch (command) {
    case ui::CircuitCommand::Save:
    case ui::CircuitCommand::Load:
        circuits_.request(command);
        serviceCircuit();
        break;
    case ui::CircuitCommand::Empty:
        replaceCircuit(railway::PlacedRailList{}, {}, std::nullopt, {}, false);
        // Les points de vue appartiennent au circuit (N8.5) : un nouveau plateau les oublie.
        views_ = {};
        options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitEmptied);
        break;
    case ui::CircuitCommand::Demo: {
        auto demo = circuits_.demoRails(editor_.catalog());
        if (demo) {
            replaceCircuit(std::move(*demo), {}, std::nullopt, {}, true);
            views_ = {};
            options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitDemo);
        }
        break;
    }
    }
}

/**
 * @brief Lance l'opération de circuit en attente, puis traite sa réponse.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::serviceCircuit() {
    if (const auto command = circuits_.takeRequest(settings_.busy())) {
        const bool saving = *command == ui::CircuitCommand::Save;
        // Le fichier garde toute la flotte (N3.7) : trains, wagons garés et véhicules
        // déraillés, à l'arrêt ; un convoi soulevé y revient d'abord.
        if (saving) {
            stock_.abortLift(simulation_);
        }
        bool accepted = false;
        if (saving) {
            auto file = persistence::captureCircuit(editor_.railList(), simulation_.turnouts(),
                                                    simulation_.fleet(), world_.savedGarlands());
            // Champ facultatif camera_views (N8.5) : absent si aucun point de vue.
            file.views = savedViews();
            accepted = circuits_.save(file);
        } else {
            accepted = circuits_.load();
        }
        if (!accepted) {
            options_.showCircuitNotice(saving ? ui::OptionsNoticeKind::CircuitSaveFailed
                                              : ui::OptionsNoticeKind::CircuitLoadFailed);
        }
    }
    auto result = circuits_.poll(editor_.catalog());
    if (!result) {
        return;
    }
    if (result->restored) {
        auto &restored = *result->restored;
        replaceCircuit(std::move(restored.rails), restored.turnouts, std::move(restored.train),
                       restored.garlands, false, std::move(restored.fleet));
        restoreViews(restored.views);
    }
    options_.showCircuitNotice(result->notice);
}

/**
 * @brief Remplace le circuit en cours par un circuit déjà validé.
 * @param rails Rails du nouveau circuit.
 * @param turnouts Positions des aiguillages hors voie directe.
 * @param train Train à l'arrêt, ou absence.
 * @param garlands Effets des guirlandes des décors.
 * @param demoTrain Vrai pour poser le train de démonstration si le circuit n'en a pas.
 * @param fleet Flotte entière d'un fichier (N3.7), prioritaire sur train, ou absence.
 * @return Aucun (void).
 */
void GameSession::replaceCircuit(
    railway::PlacedRailList rails,
    std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
    std::optional<simulation::Train> train,
    std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands, bool demoTrain,
    std::optional<simulation::Fleet> fleet) {
    // Un convoi soulevé revient d'abord dans la flotte, que l'historique garde entière.
    stock_.abortLift(simulation_);
    // Étape annulable (P7.B) : Annuler retrouve le circuit remplacé et sa flotte.
    if (!editor_.replaceRails(std::move(rails), simulation_.fleet())) {
        return;
    }
    if (fleet) {
        simulation_.restore(turnouts, std::move(*fleet));
    } else {
        simulation_.restore(turnouts, std::move(train));
    }
    world_.restoreGarlands(garlands);
    clearWorldViews();
    if (demoTrain) {
        ensureTrain();
    }
}

/**
 * @brief Passe la guirlande d'un décor à l'effet suivant.
 * @param decor Décor dont le boîtier a été cliqué.
 * @return Aucun (void).
 */
void GameSession::cycleGarland(core::InstanceId decor) {
    const auto mode = world_.cycleGarland(decor);
    feedback_.startPlacementPulse(editor_, decor, std::nullopt, false);
    toast_.show(world::garlandModeLabelKey(mode));
}

/**
 * @brief Annule ou rétablit une modification du circuit.
 * @param forward Vrai pour Rétablir, faux pour Annuler.
 * @return Aucun (void).
 */
void GameSession::travelHistory(bool forward) {
    // Un convoi soulevé revient d'abord dans la flotte, pour qu'elle soit enregistrée entière ;
    // le véhicule en main reste en main (on annule une pose pour reposer aussitôt).
    stock_.abortLift(simulation_);
    stock_.clearSelection();
    const std::vector<railway::PlacedRail> before(editor_.rails().begin(), editor_.rails().end());
    auto fleet = simulation_.fleet();
    const auto step = forward ? editor_.redo(&fleet) : editor_.undo(&fleet);
    if (step == editor::HistoryStep::None) {
        return;
    }
    if (step == editor::HistoryStep::Fleet) {
        // La flotte reprend son état ; une étape qui porte aussi des rails (rail supprimé sous un
        // convoi qui a déraillé, N3.6) fait ensuite pulser les rails rendus.
        simulation_.restoreFleet(std::move(fleet));
        if (std::ranges::equal(before, editor_.rails(), {}, &railway::PlacedRail::id,
                               &railway::PlacedRail::id)) {
            return;
        }
    }
    if (step == editor::HistoryStep::Replacement) {
        simulation_.reset();
        simulation_.restoreFleet(std::move(fleet));
        world_.restoreGarlands({});
        clearWorldViews();
        return;
    }
    selected_.reset();
    for (const auto &rail : editor_.rails()) {
        const auto previous = std::ranges::find(before, rail.id, &railway::PlacedRail::id);
        const bool unchanged =
            previous != before.end() && previous->pose.x == rail.pose.x &&
            previous->pose.z == rail.pose.z && previous->pose.heading == rail.pose.heading &&
            previous->pose.altitude == rail.pose.altitude && previous->bridged == rail.bridged;
        if (!unchanged) {
            feedback_.startPlacementPulse(editor_, rail.id, std::nullopt, false);
        }
    }
}

/**
 * @brief Pose le train, locomotive et premier wagon, s'il est absent.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::ensureTrain() {
    if (!simulation_.trains().empty()) {
        return;
    }
    const auto &catalog = editor_.catalog();
    const auto &rails = editor_.railList();
    const auto &network = editor_.network();
    const auto coversTurnout = [&]() {
        const auto covered = simulation_.train()->occupiedRails(
            catalog, rails, network, &simulation_.turnouts(), simulation::kTurnoutClearance,
            simulation::kTurnoutClearance);
        return std::ranges::any_of(covered, [&](core::InstanceId id) {
            const auto *rail = rails.find(id);
            if (rail == nullptr) {
                return false;
            }
            const auto *piece = railway::findCatalogPiece(catalog, rail->type.value);
            return piece != nullptr && piece->family == "turnout";
        });
    };
    for (const std::size_t wagons : {kDemoWagons, std::size_t{0}}) {
        for (const bool clearOfTurnouts : {true, false}) {
            for (const auto &rail : editor_.rails()) {
                if (simulation_.placeTrain(rail.id, catalog, rails, network, wagons,
                                           demoLocomotive_) &&
                    (!clearOfTurnouts || !coversTurnout())) {
                    return;
                }
            }
        }
    }
}

/**
 * @brief Transmet les commandes clavier de conduite à la locomotive.
 * @param actions Gestes normalisés de cette image.
 * @return Aucun (void).
 */
void GameSession::applyTrainControls(const platform::InputActions &actions) {
    if (actions.trainAccelerate) {
        simulation_.accelerateTrain();
    }
    if (actions.trainDecelerate) {
        simulation_.decelerateTrain();
    }
    if (actions.trainStop) {
        simulation_.stopTrain();
    }
}

/**
 * @brief Anime le compteur de vitesse d'après la locomotive et compose son chiffre.
 * @param viewport Dimensions de la surface, en pixels logiques.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Aucun (void).
 */
void GameSession::updateSpeedometer(core::Viewport viewport, double seconds) {
    const auto *train = simulation_.train();
    ui::SpeedometerInput input{};
    input.present = train != nullptr;
    input.speed = train ? train->speed() : 0.0;
    input.targetSpeed = train ? train->targetSpeed() : 0.0;
    input.maxSpeed = simulation::kTrainMaxSpeed;
    input.speedStep = simulation::kTrainSpeedStep;
    input.hidden = options_.isVisible();
    const auto &view = speedometer_.update(input, viewport, seconds);
    speedText_ = std::to_string(view.displaySpeed);
}

/**
 * @brief Compose l'horloge du ciel.
 * @param viewport Dimensions de la surface, en pixels logiques.
 * @return Aucun (void).
 */
void GameSession::updateSkyClock(core::Viewport viewport) {
    const auto ambience = settings_.current().ambience;
    skyClock_ = ui::makeSkyClockView(world_.displayHours(ambience),
                                     ambience != settings::Ambience::DayCycle, viewport);
    skyClock_.season = static_cast<std::size_t>(world_.seasons().season());
    skyClock_.seasonKey = ui::skyClockSeasonKey(skyClock_.season);
}

/**
 * @brief Prépare les éléments du train à dessiner.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::updateTrainView() {
    simulation_.refreshViews(editor_.catalog(), editor_.railList(), editor_.network());
    vehicles_.clear();
    activeParts_ = {};
    selectedParts_ = {};
    steam_.clear();
    trainMarks_.clear();
    rideMarks_.clear();
    const auto active = simulation_.activeIndex();
    const auto trains = simulation_.trains();
    const auto wrecks = simulation_.wrecks();
    for (std::size_t index = 0; index < trains.size(); ++index) {
        const auto &train = trains[index];
        const auto parts = simulation_.parts(index);
        const std::size_t begin = vehicles_.size();
        vehicles_.insert(vehicles_.end(), parts.begin(), parts.end());
        // Numéro du convoi : les feux de nuit en déduisent l'arrière de chaque train (N3.5).
        for (std::size_t part = begin; part < vehicles_.size(); ++part) {
            vehicles_[part].convoy = static_cast<std::uint32_t>(index + 1);
        }
        if (active == index) {
            activeParts_ = {begin, vehicles_.size()};
        }
        const auto lead = train.leadLocomotive();
        std::size_t offset = begin;
        for (std::size_t rank = 0; rank < train.vehicles().size(); ++rank) {
            const auto &vehicle = train.vehicles()[rank];
            const std::size_t count = simulation::vehiclePartCount(vehicle.kind);
            if (offset + count > vehicles_.size()) {
                break;
            }
            if (vehicle.id == stock_.selected()) {
                selectedParts_ = {offset, offset + count};
            }
            // Caméra embarquée (N8.2) : chaque véhicule sur la voie peut être accompagné ; les
            // véhicules déraillés n'en font pas partie, la caméra les quitte.
            // Le regard suit l'avant du modèle, stable quand le train change de sens.
            const auto &part = vehicles_[offset];
            rideMarks_.push_back({{rendering::RideKind::Rail, vehicle.id.value},
                                  {part.x, part.y, part.z},
                                  part.yaw,
                                  lead == rank,
                                  active == index});
            if (lead == rank) {
                // Le mode contemplation filme chaque train par sa locomotive de tête.
                const auto &body = vehicles_[offset];
                trainMarks_.push_back({vehicle.id.value, {body.x, 0.0, body.z}, body.yaw});
            }
            if (vehicle.kind == simulation::VehicleKind::Steam) {
                // La fumée suit la marche de la locomotive elle-même, retournée ou non.
                const double sign = vehicle.reversed ? -1.0 : 1.0;
                steam_.push_back({vehicle.id,
                                  {vehicles_[offset], vehicle.travel, sign * train.speed(),
                                   sign * train.targetSpeed()}});
            }
            offset += count;
        }
    }
    const auto &traffic = world_.traffic();
    const auto cars = traffic.views();
    for (std::size_t index = 0; index < cars.size() && index < traffic.cars().size(); ++index) {
        const auto &car = cars[index];
        rideMarks_.push_back({{rendering::RideKind::Car, traffic.cars()[index].id},
                              {car.x, car.y, car.z},
                              car.yaw,
                              true,
                              false});
    }
    // Véhicules déraillés (N3.6) : chacun forme son propre convoi pour les feux de nuit.
    for (std::size_t index = 0; index < wrecks.size(); ++index) {
        const auto &wreck = wrecks[index];
        const auto parts = simulation::wreckParts(wreck);
        const std::size_t begin = vehicles_.size();
        vehicles_.insert(vehicles_.end(), parts.begin(), parts.end());
        for (std::size_t part = begin; part < vehicles_.size(); ++part) {
            vehicles_[part].convoy = static_cast<std::uint32_t>(trains.size() + index + 1);
        }
        if (wreck.id == stock_.selected()) {
            // Une vapeur et son tender, voisins dans la liste, sont choisis ensemble.
            selectedParts_ = selectedParts_.second == begin
                                 ? std::pair{selectedParts_.first, vehicles_.size()}
                                 : std::pair{begin, vehicles_.size()};
        }
    }
}

/**
 * @brief Applique les commandes d'édition de l'image.
 * @param controls Actions produites par la barre d'outils pour cette image.
 * @param actions Gestes normalisés de cette image.
 * @param viewport Dimensions de la surface, pour le picking.
 * @return Faux si l'éditeur signale un graphe incohérent.
 */
bool GameSession::applyEditorControls(const ui::ToolbarActions &controls,
                                      const platform::InputActions &actions,
                                      core::Viewport viewport) {
    // Mode voitures (P8.A3) : exclusif de la pose de pièces et du collage.
    if (controls.car) {
        carMode_ = !carMode_;
        if (carMode_) {
            editor_.releasePiece();
            editor_.cancelPaste();
        }
    }
    if (controls.piece || (controls.toggled && !toolbar_.isOpen())) {
        carMode_ = false;
    }
    // Recliquer sur la pièce tenue, ou replier la barre d'outils, repose la pièce en main. Un
    // véhicule du groupe « Matériel roulant » est pris en main par l'outil du matériel roulant.
    if (controls.piece && !ui::stockIndex(*controls.piece)) {
        stock_.release();
        if (editor_.activePiece() == *controls.piece) {
            editor_.releasePiece();
        } else {
            const bool treeBefore = editor_.treeInHand();
            editor_.selectPiece(*controls.piece);
            if (editor_.treeInHand() && !treeBefore) {
                // N4.5 : rappel discret du pinceau à forêt et de la gomme.
                toast_.show("ui.trees.brush_hint");
            }
        }
    }
    if (controls.toggled && !toolbar_.isOpen()) {
        editor_.releasePiece();
        editor_.cancelPaste();
    }
    // Annuler et Rétablir passent avant les autres commandes de l'image : elles agissent sur
    // le circuit tel que le joueur le voit.
    if (controls.undo || actions.undo) {
        travelHistory(false);
    } else if (controls.redo || actions.redo) {
        travelHistory(true);
    }
    applyClipboardControls(controls, actions, viewport);
    // Clic droit bref, E ou bouton Tourner : quart de tour ; avec Maj : 22,5 degrés. Sur un
    // aperçu aimanté, ces commandes font défiler les variantes de raccord du port visé ;
    // pendant un glissement, elles tournent le groupe soulevé autour du point saisi.
    const bool secondaryRotate =
        actions.secondaryTap && !controls.consumed && editor_.activePiece().has_value();
    if (stock_.held() || stock_.lifting()) {
        // Le véhicule en main ou le convoi soulevé se retourne (outil du matériel roulant).
    } else if (editor_.moving()) {
        if (actions.secondaryTap || actions.rotate) {
            editor_.rotateMove(actions.fine);
        }
    } else if (editor_.pasting()) {
        // Le fantôme du collage tourne autour de son centre, comme la pièce de la palette.
        if (controls.rotate || actions.rotate || (actions.secondaryTap && !controls.consumed)) {
            editor_.rotateMove(actions.fine);
        }
    } else if (controls.rotate || actions.rotate || secondaryRotate) {
        if (actions.fine) {
            editor_.rotateFine();
        } else {
            editor_.rotate();
        }
    }
    if (!editor_.moving() && !editor_.pasting() && !stock_.selected().valid() &&
        (controls.remove || actions.remove)) {
        // Un rail supprimé sous un convoi le fait dérailler au pas suivant (N3.6) : Annuler
        // rend le rail et le convoi d'avant, joints dans la même étape.
        auto fleetBefore = simulation_.fleet();
        if (!editor_.removeSelected()) {
            return false;
        }
        if (!editor_.removalRefused() &&
            simulation_.offTrack(editor_.catalog(), editor_.railList(), editor_.network())) {
            static_cast<void>(editor_.attachFleet(std::move(fleetBefore)));
        }
        if (editor_.removalRefused()) {
            // Couper le pont ici poserait une pile sur une voie : refus doux.
            for (const auto id : editor_.selection()) {
                feedback_.startShake(id);
            }
            toast_.show("ui.bridge.pier_blocked");
        }
    }
    if (controls.bridge && !editor_.moving() && !editor_.pasting()) {
        applyBridgeCommand();
    }
    // Un pointeur capturé par l'interface ne doit ni prévisualiser ni agir sur le plateau. Le
    // rayon de visée trouve les ports et les pièces en hauteur là où ils apparaissent.
    const auto pointer =
        controls.consumed ? std::nullopt : camera_.pickRay(actions.pointer, viewport);
    editor_.aimPreview(pointer);
    const bool stockClaimed = applyStockControls(controls, actions, viewport);
    if (editor_.pasting() && pointer) {
        editor_.updateMoveAlong(*pointer);
    }
    feedback_.hoverLever(!controls.consumed && !actions.touch && leverCommandAvailable()
                             ? leverUnder(actions.pointer, viewport)
                             : std::nullopt);
    if (!controls.consumed) {
        // Caméra libre : un geste arrête le glissement en cours et mène la caméra ; caméra
        // embarquée : les gestes orientent le regard depuis le véhicule.
        if (!cameraModes_.steer(camera_, actions.pan, actions.orbit, actions.zoom)) {
            camera_.pan(actions.pan, viewport);
            camera_.orbit(actions.orbit);
            camera_.zoomAt(actions.zoom, zoomFocus_, viewport);
        }
        if (stockClaimed) {
            // Pose, clic ou soulèvement d'un véhicule : l'éditeur ne voit pas ce geste.
        } else if (actions.tap && editor_.pasting()) {
            // Le point visé est relu après le mouvement de caméra de cette image.
            const auto target = camera_.pickRay(actions.pointer, viewport);
            if (target) {
                editor_.updateMoveAlong(*target);
            }
            finishPaste();
        } else if (actions.tap && carMode_) {
            // Clic sur une voiture : elle est retirée ; sur une route : une voiture s'ajoute.
            const auto target = camera_.pickRay(actions.pointer, viewport);
            const auto ground =
                target ? core::pointAtHeight(*target, simulation::kRoadSurface) : std::nullopt;
            if (ground) {
                world_.toggleCarAt(ground->x, ground->z);
            }
        } else if (actions.tap && !actions.fine && leverCommandAvailable() &&
                   toggleLeverAt(actions.pointer, viewport)) {
            // Clic bref sur un levier : l'aiguillage bascule au lieu d'être sélectionné. Le
            // marqueur de picking s'efface : l'anneau du levier suffit à montrer la cible.
            selected_.reset();
        } else if (actions.tap) {
            // Le point touché est relu après le mouvement de caméra de cette image ; le
            // marqueur se pose sur la voie touchée, à sa hauteur, sinon au sol.
            const auto target = camera_.pickRay(actions.pointer, viewport);
            if (!editor_.activePiece()) {
                chooseCarAlong(target);
            }
            selected_ = target ? core::pointAtHeight(*target, 0.0) : std::nullopt;
            bool onObject = editor_.activePiece().has_value() || chosenCar_.has_value();
            if (target && !editor_.activePiece()) {
                if (const auto hit = editor_.railAlong(*target)) {
                    selected_ = hit->point;
                    onObject = true;
                }
            }
            // N8.4 : un double-clic (ou double tap) dans le vide rend la vue précédente.
            if (onObject) {
                voidTaps_.clear();
            } else if (voidTaps_.tap(clock_, actions.pointer)) {
                static_cast<void>(cameraModes_.goBack(camera_));
            }
            stock_.clearSelection();
            const auto magnet = editor_.magnetPort();
            const auto railCount = editor_.rails().size();
            if (!editor_.tapAlong(target, actions.fine)) {
                return false;
            }
            if (editor_.rails().size() > railCount && !editor_.selection().empty()) {
                std::optional<railway::RailPoint> ring;
                if (magnet) {
                    ring = magnet->geometry.point;
                }
                feedback_.startPlacementPulse(editor_, editor_.selection().front(), ring, true);
            }
        }
    }
    if (!gestures_.apply(controls.consumed || stockClaimed, actions, viewport, editor_, simulation_,
                         camera_, feedback_)) {
        return false;
    }
    // Échap annule d'abord le glissement ou le rectangle en cours, puis le fantôme du collage
    // (la sélection reste), enfin la pièce en main et la sélection.
    if (actions.cancel && !gestures_.cancel(editor_, feedback_) && !stock_.cancel(simulation_)) {
        if (editor_.pasting()) {
            editor_.cancelPaste();
        } else {
            selected_.reset();
            editor_.cancel();
        }
    }
    return true;
}

/**
 * @brief Applique la commande pont ou viaduc à la sélection.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::applyBridgeCommand() {
    const auto toggled = editor_.toggleBridge();
    if (!toggled) {
        auto shaken = editor_.bridgeCandidates();
        if (shaken.empty()) {
            shaken.assign(editor_.selection().begin(), editor_.selection().end());
        }
        for (const auto id : shaken) {
            feedback_.startShake(id);
        }
        toast_.show(bridgeMessageKey(toggled.error()));
        return;
    }
    bool first = true;
    for (const auto id : toggled->changed) {
        feedback_.startPlacementPulse(editor_, id, std::nullopt, first);
        first = false;
    }
    if (!toggled->skipped.empty()) {
        for (const auto id : toggled->skipped) {
            feedback_.startShake(id);
        }
        toast_.show("ui.bridge.skipped");
    }
}

/**
 * @brief Applique Copier et Coller.
 * @param controls Actions produites par la barre d'outils pour cette image.
 * @param actions Gestes normalisés de cette image.
 * @param viewport Dimensions de la surface, pour le picking du sol.
 * @return Aucun (void).
 */
void GameSession::applyClipboardControls(const ui::ToolbarActions &controls,
                                         const platform::InputActions &actions,
                                         core::Viewport viewport) {
    if ((controls.copy || actions.copy) && editor_.copySelection()) {
        feedback_.startWink(editor_.selection());
    }
    if (!controls.paste && !actions.paste) {
        return;
    }
    if (editor_.pasting()) {
        if (controls.paste) {
            editor_.cancelPaste();
        }
        return;
    }
    if (!gestures_.idle()) {
        return;
    }
    auto ground = controls.consumed ? std::nullopt : camera_.pickGround(actions.pointer, viewport);
    const bool fromInterface = !ground.has_value();
    if (fromInterface) {
        ground = camera_.pickGround({viewport.width * 0.5, viewport.height * 0.5}, viewport);
    }
    const railway::RailPoint start =
        ground ? railway::RailPoint{ground->x, ground->z} : railway::RailPoint{};
    if (editor_.beginPaste(start)) {
        // Lancé depuis la barre, le fantôme apparaît au centre de la vue puis rejoint le
        // pointeur en glissant dès qu'il revient sur le plateau.
        feedback_.startLift(editor_, start, fromInterface);
    }
}

/**
 * @brief Pose une copie du fantôme, ou le secoue en cas de refus.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::finishPaste() {
    const auto snap = editor_.moveSnap();
    if (!editor_.commitPaste()) {
        feedback_.shakeGhost();
        return;
    }
    const std::vector<core::InstanceId> placed(editor_.selection().begin(),
                                               editor_.selection().end());
    const railway::RailPoint ring = snap ? snap->target.geometry.point : feedback_.liftCenter();
    bool first = true;
    for (const auto id : placed) {
        feedback_.startPlacementPulse(editor_, id, ring, first);
        first = false;
    }
    feedback_.stampGhost();
}

/**
 * @brief Indique si un clic peut commander un levier.
 * @param none Aucun paramètre.
 * @return Vrai sans pièce de la palette, collage, déplacement ni geste de glissement.
 */
bool GameSession::leverCommandAvailable() const noexcept {
    return !editor_.activePiece() && !editor_.pasting() && !editor_.moving() &&
           !gestures_.dragging() && !stock_.held() && !stock_.lifting();
}

/**
 * @brief Recherche le levier d'aiguillage sous le pointeur.
 * @param pointer Position du pointeur, en pixels logiques.
 * @param viewport Dimensions de la surface.
 * @return Aiguillage dont le levier est visé, ou absence.
 */
std::optional<core::InstanceId> GameSession::leverUnder(core::Vec2 pointer,
                                                        core::Viewport viewport) const {
    const auto ray = camera_.pickRay(pointer, viewport);
    if (!ray) {
        return std::nullopt;
    }
    double radius = railway::kTurnoutLeverPickRadius;
    const auto aside =
        camera_.pickGround({pointer.x + ui::theme::kLeverMinPickPixels, pointer.y}, viewport);
    if (aside) {
        radius = std::max(radius, std::hypot(aside->x - ray->origin.x, aside->z - ray->origin.z));
    }
    return railway::turnoutLeverAlong(editor_.catalog(), editor_.railList(), *ray, radius);
}

/**
 * @brief Bascule l'aiguillage dont le levier est visé, ou change l'effet d'une guirlande.
 * @param pointer Position du pointeur, en pixels logiques.
 * @param viewport Dimensions de la surface.
 * @return Vrai si un levier ou un boîtier était visé.
 */
bool GameSession::toggleLeverAt(core::Vec2 pointer, core::Viewport viewport) {
    const auto lever = leverUnder(pointer, viewport);
    if (!lever) {
        // Boîtier de guirlande d'un décor : le clic change l'effet au lieu de sélectionner.
        const auto ray = camera_.pickRay(pointer, viewport);
        const auto decor = ray ? railway::decorSwitchAlong(editor_.catalog(), editor_.railList(),
                                                           *ray, railway::kDecorSwitchPickRadius)
                               : std::nullopt;
        if (!decor) {
            return false;
        }
        cycleGarland(*decor);
        return true;
    }
    const auto switched =
        simulation_.toggleTurnout(*lever, editor_.catalog(), editor_.railList(), editor_.network());
    if (!switched) {
        feedback_.refuseLever(*lever, !simulation_.turnouts().moving(*lever));
        if (switched.error() == railway::TurnoutSwitchError::Occupied) {
            toast_.show("ui.turnout.occupied");
        }
    }
    return true;
}

/**
 * @brief Prépare les vues de l'image : train, monde vivant et supports.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::prepareViews() {
    updateTrainView();
    world_.update(editor_, vehicles(), feedback_.lifted(), feedback_.animationSeconds(),
                  settings_.current(), steam_);
    const auto &bridgeTile = toolbar_.view().tiles[ui::kBridgeTile];
    feedback_.updateSupportViews(editor_, bridgeTile.hovered && bridgeTile.enabled);
}

/**
 * @brief Assemble l'image à partir des vues préparées et la transmet au renderer.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::draw() {
    const auto &catalogs = settings_.catalogs();
    const auto &current = settings_.current();
    const auto &toolbar = toolbar_.view();
    ui::composeToolbarTooltip(toolbar, current.bindings, catalogs, keyGlyphs_, tooltipText_);
    rendering::RenderFrame frame{};
    frame.scene = scene_;
    frame.boardHalfExtent = core::FlatBoard::kHalfExtent;
    frame.rails = editor_.rails();
    frame.preview = editor_.preview();
    frame.previewAllowed = editor_.previewAllowed();
    frame.selection = editor_.selection();
    frame.camera = camera_.view();
    // Secousse après un choc (N3.6) : la caméra tremble un instant, cible comprise.
    const auto shake = world_.shakeOffset(feedback_.animationSeconds());
    const double amplitude = frame.camera.verticalSize * 0.012;
    for (auto *point : {&frame.camera.position, &frame.camera.target}) {
        point->x += shake.x * amplitude;
        point->y += shake.y * amplitude;
        point->z += shake.z * amplitude;
    }
    frame.toolbar = toolbar;
    // Vignettes : pièces du catalogue, puis véhicules du groupe « Matériel roulant » (N3.1).
    std::ranges::copy(editor::kPalettePieces, frame.pieceModels.begin());
    for (std::size_t stock = 0; stock < simulation::kVehicleKinds.size(); ++stock) {
        frame.pieceModels[ui::kRailPaletteSize + stock] =
            simulation::vehicleKey(simulation::kVehicleKinds[stock]);
    }
    frame.pieceBadges = ui::paletteBadges(catalogs);
    frame.tooltip = tooltipText_;
    const auto &cameraBar = cameraBar_.view();
    cameraTooltip_ = cameraBar.tooltip ? cameraTooltipText(*cameraBar.tooltip, current.bindings,
                                                           catalogs, keyGlyphs_)
                                       : std::string{};
    frame.cameraBar = &cameraBar;
    frame.cameraTooltip = cameraTooltip_;
    frame.selectedGround = selected_;
    frame.simulationTicks = simulation_.ticks();
    frame.rollingStock = vehicles();
    frame.vehicleGhost = stock_.ghost();
    frame.vehicleGhostAllowed = stock_.ghostAllowed();
    frame.activeStock = std::span<const core::VehicleInstance>(vehicles_).subspan(
        activeParts_.first, activeParts_.second - activeParts_.first);
    frame.selectedStock = std::span<const core::VehicleInstance>(vehicles_).subspan(
        selectedParts_.first, selectedParts_.second - selectedParts_.first);
    feedback_.describe(frame, editor_);
    frame.selectionBox = gestures_.selectionBox();
    if (options_.isVisible()) {
        ui::composeOptionsMenuText(options_.view(), catalogs, keyGlyphs_, optionsText_);
        frame.options = &options_.view();
        frame.optionsText = &optionsText_;
    } else {
        // Horloge du ciel cachée avec le compteur quand le menu est ouvert.
        frame.skyClock = &skyClock_;
        frame.seasonLabel = catalogs.text(skyClock_.seasonKey);
    }
    frame.toast = toast_.key().empty() ? std::string_view{} : catalogs.text(toast_.key());
    frame.toastAlpha = toast_.alpha();
    frame.speedometer = speedometer_.view().alpha > 0.0 ? &speedometer_.view() : nullptr;
    frame.speedText = speedText_;
    frame.speedUnit = catalogs.text(ui::kSpeedUnitKey);
    frame.reverseLabel = catalogs.text(ui::kReverseLabelKey);
    frame.structureStyle = current.structureStyle;
    world_.describe(frame, current);
    frame.contemplation = contemplation_.active();
    frame.veil = contemplation_.veil();
    renderer_.draw(frame);
}

/**
 * @brief Expose les éléments du train préparés pour l'image.
 * @param none Aucun paramètre.
 * @return Vue sur les vehicleCount_ premiers éléments de vehicles_.
 */
std::span<const core::VehicleInstance> GameSession::vehicles() const noexcept {
    return vehicles_;
}

/**
 * @brief Indique si une commande réaffectable vient d'être appuyée à cette image.
 * @param actions Gestes de l'image, dont la première touche appuyée.
 * @param action Commande cherchée.
 * @return Vrai si la touche de l'image est affectée à cette commande.
 */
bool GameSession::keyFor(const platform::InputActions &actions,
                         settings::Action action) const noexcept {
    return actions.key && settings_.current().bindings.actionFor(*actions.key) == action;
}

/**
 * @brief Applique les commandes de caméra de l'image.
 * @param controls Commandes produites par la colonne de caméra.
 * @param actions Gestes de l'image.
 * @param viewport Dimensions de la surface, pour les proportions des cadrages.
 * @return Aucun (void).
 */
void GameSession::applyCameraControls(const ui::CameraBarActions &controls,
                                      const platform::InputActions &actions,
                                      core::Viewport viewport) {
    if (controls.clicked == ui::CameraButton::Overview ||
        keyFor(actions, settings::Action::OverviewCamera)) {
        cameraModes_.overview(camera_, circuitBounds(), viewport);
    }
    if (controls.clicked == ui::CameraButton::Onboard) {
        rideVehicle();
    }
    if (controls.clicked == ui::CameraButton::Chase) {
        chaseActiveTrain();
    }
    // Points de vue (N8.5) : clic ou chiffre pour revenir, appui long ou Ctrl+chiffre pour
    // enregistrer. Une combinaison affectée à une commande du joueur garde sa commande.
    const auto chord = actions.key;
    const bool free = chord && !settings_.current().bindings.actionFor(*chord);
    for (int slot = 1; slot <= static_cast<int>(views_.size()); ++slot) {
        const auto button = static_cast<ui::CameraButton>(
            ui::cameraButtonIndex(ui::CameraButton::View1) + static_cast<std::size_t>(slot - 1));
        const auto digit =
            static_cast<settings::Key>(static_cast<int>(settings::Key::Digit1) + slot - 1);
        const bool pressed = free && chord->key == digit;
        if (controls.held == button || (pressed && chord->control)) {
            saveView(slot);
        } else if (controls.clicked == button || (pressed && !chord->control)) {
            recallView(slot);
        }
    }
}

/**
 * @brief Enregistre la vue actuelle dans un emplacement de point de vue (N8.5).
 * @param slot Emplacement, de 1 à persistence::kMaxCameraViews.
 * @return Aucun (void).
 */
void GameSession::saveView(int slot) {
    if (slot < 1 || slot > static_cast<int>(views_.size())) {
        return;
    }
    views_[static_cast<std::size_t>(slot - 1)] = cameraModes_.viewToSave(camera_);
    toast_.show("ui.camera.view_saved");
}

/**
 * @brief Revient en glissant au point de vue d'un emplacement, ou signale qu'il est vide
 *        (N8.5).
 * @param slot Emplacement, de 1 à persistence::kMaxCameraViews.
 * @return Aucun (void).
 */
void GameSession::recallView(int slot) {
    if (slot < 1 || slot > static_cast<int>(views_.size())) {
        return;
    }
    const auto &view = views_[static_cast<std::size_t>(slot - 1)];
    if (!view) {
        toast_.show("ui.camera.view_empty");
        return;
    }
    cameraModes_.recall(camera_, *view);
}

/**
 * @brief Traduit les points de vue de la session pour le fichier de circuit (N8.5).
 * @param none Aucun paramètre.
 * @return Points de vue enregistrés, par emplacement croissant, bornés aux limites du
 *         format.
 */
std::vector<persistence::SavedView> GameSession::savedViews() const {
    constexpr double kHalf = core::FlatBoard::kHalfExtent;
    std::vector<persistence::SavedView> views;
    for (std::size_t index = 0; index < views_.size(); ++index) {
        if (!views_[index]) {
            continue;
        }
        const auto &pose = *views_[index];
        // Bornes du format : le fichier écrit est toujours relisible.
        views.push_back(
            {static_cast<int>(index) + 1, std::clamp(pose.target.x, -kHalf, kHalf),
             std::clamp(pose.target.z, -kHalf, kHalf),
             std::remainder(pose.yaw, 2.0 * std::numbers::pi),
             std::clamp(pose.pitch, persistence::kMinViewPitch, persistence::kMaxViewPitch),
             std::clamp(pose.size, persistence::kMinViewSize, persistence::kMaxViewSize)});
    }
    return views;
}

/**
 * @brief Remplace les points de vue de la session par ceux d'un fichier déjà validé.
 * @param views Points de vue lus, emplacements de 1 à persistence::kMaxCameraViews.
 * @return Aucun (void).
 */
void GameSession::restoreViews(std::span<const persistence::SavedView> views) {
    views_ = {};
    for (const auto &view : views) {
        if (view.slot < 1 || view.slot > static_cast<int>(views_.size())) {
            continue;
        }
        views_[static_cast<std::size_t>(view.slot - 1)] =
            rendering::CameraPose{{view.x, 0.0, view.z}, view.yaw, view.pitch, view.size};
    }
}

/**
 * @brief Poursuit la locomotive de tête du train actif (N8.3) ; un nouvel appui pendant la
 *        poursuite rend la vue d'avant.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::chaseActiveTrain() {
    if (cameraModes_.mode() == CameraMode::Chase) {
        static_cast<void>(cameraModes_.goBack(camera_));
        return;
    }
    const auto lead = std::ranges::find_if(rideMarks_, [](const rendering::RideMark &mark) {
        return mark.lead && mark.active && mark.ride.kind == rendering::RideKind::Rail;
    });
    if (lead == rideMarks_.end()) {
        toast_.show("ui.camera.no_train");
        return;
    }
    cameraModes_.chase(camera_, *lead);
}

/**
 * @brief Monte à bord du véhicule choisi (N8.2) : véhicule ferroviaire sélectionné, sinon
 *        voiture désignée par un clic, sinon le suivant dans l'ordre des trains (tête du train
 *        actif d'abord) puis des voitures ; un nouvel appui passe au véhicule suivant.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::rideVehicle() {
    const auto find = [&](const rendering::RideId &ride) {
        return std::ranges::find(rideMarks_, ride, &rendering::RideMark::ride);
    };
    const auto current = cameraModes_.subject();
    std::optional<rendering::RideId> wanted;
    if (stock_.selected().valid()) {
        wanted = rendering::RideId{rendering::RideKind::Rail, stock_.selected().value};
    } else if (chosenCar_) {
        wanted = rendering::RideId{rendering::RideKind::Car, *chosenCar_};
    }
    // Le véhicule déjà accompagné ne se choisit pas deux fois : l'appui passe au suivant.
    if (wanted && (wanted == current || find(*wanted) == rideMarks_.end())) {
        wanted.reset();
    }
    if (!wanted) {
        // Ordre du tour : tête du train actif, autres têtes, puis voitures.
        std::vector<rendering::RideId> cycle;
        for (const bool active : {true, false}) {
            for (const auto &mark : rideMarks_) {
                if (mark.lead && mark.active == active &&
                    mark.ride.kind == rendering::RideKind::Rail) {
                    cycle.push_back(mark.ride);
                }
            }
        }
        for (const auto &mark : rideMarks_) {
            if (mark.ride.kind == rendering::RideKind::Car) {
                cycle.push_back(mark.ride);
            }
        }
        if (cycle.empty()) {
            toast_.show("ui.camera.no_vehicle");
            return;
        }
        const auto at = current ? std::ranges::find(cycle, *current) : cycle.end();
        wanted = at == cycle.end() || std::next(at) == cycle.end() ? cycle.front() : *std::next(at);
    }
    cameraModes_.ride(camera_, *find(*wanted));
}

/**
 * @brief Désigne la voiture touchée par un clic hors du mode voitures (N8.2).
 * @param ray Rayon du pointeur, ou absence hors du plateau.
 * @return Aucun (void).
 */
void GameSession::chooseCarAlong(const std::optional<core::Ray> &ray) {
    const auto previous = chosenCar_;
    chosenCar_.reset();
    for (const auto &mark : rideMarks_) {
        if (!ray || mark.ride.kind != rendering::RideKind::Car) {
            continue;
        }
        const auto ground = core::pointAtHeight(*ray, mark.position.y);
        if (ground && std::hypot(ground->x - mark.position.x, ground->z - mark.position.z) <=
                          simulation::kCarPickRadius) {
            chosenCar_ = mark.ride.id;
            break;
        }
    }
    if (chosenCar_ && chosenCar_ != previous) {
        toast_.show("ui.camera.car_chosen");
    }
}

/**
 * @brief Calcule le rectangle au sol couvert par toutes les pièces posées.
 * @param none Aucun paramètre.
 * @return Rectangle en unités du monde, ou absence sur un plateau vide.
 */
std::optional<rendering::GroundBounds> GameSession::circuitBounds() const {
    std::optional<rendering::GroundBounds> bounds;
    for (const auto &rail : editor_.rails()) {
        const double x = static_cast<double>(rail.pose.x) / railway::kPoseScale;
        const double z = static_cast<double>(rail.pose.z) / railway::kPoseScale;
        if (!bounds) {
            bounds = rendering::GroundBounds{x, x, z, z};
        }
        bounds->include(x, z);
        const auto *piece = railway::findCatalogPiece(editor_.catalog(), rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        for (const auto &point : piece->footprint) {
            const auto turned = railway::rotateRailPoint(point, rail.pose.heading);
            bounds->include(x + turned.x, z + turned.z);
        }
    }
    return bounds;
}

/**
 * @brief Applique l'outil du matériel roulant à l'image.
 * @param controls Actions produites par la barre d'outils pour cette image.
 * @param actions Gestes normalisés de cette image.
 * @param viewport Dimensions de la surface, pour le picking.
 * @return Vrai si le geste du pointeur appartient à l'outil.
 */
bool GameSession::applyStockControls(const ui::ToolbarActions &controls,
                                     const platform::InputActions &actions,
                                     core::Viewport viewport) {
    if (controls.piece) {
        if (const auto stock = ui::stockIndex(*controls.piece)) {
            const auto kind = simulation::kVehicleKinds[*stock];
            // Recliquer sur le véhicule en main le repose ; sinon il remplace la pièce en main.
            if (stock_.held() == kind) {
                stock_.release();
            } else {
                editor_.releasePiece();
                editor_.cancelPaste();
                editor_.selectRails({}, false);
                stock_.hold(kind);
            }
        }
    }
    if (controls.toggled && !toolbar_.isOpen()) {
        stock_.release();
    }
    const StockScene scene{editor_, simulation_, camera_, viewport};
    if ((stock_.held() || stock_.lifting()) &&
        (controls.rotate || actions.rotate || (actions.secondaryTap && !controls.consumed))) {
        stock_.rotate();
    }
    if ((controls.remove || actions.remove) && stock_.selected().valid()) {
        stock_.removeSelected(scene);
    }
    const auto outcome = stock_.apply(controls.consumed, actions, scene);
    if (!outcome.toast.empty()) {
        toast_.show(outcome.toast);
    }
    return outcome.claimed;
}

/**
 * @brief Traduit les événements de la simulation.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GameSession::reportSimulationEvents() {
    for (const auto event : simulation_.takeEvents()) {
        if (event == simulation::SimulationEvent::Derailed) {
            toast_.show("ui.stock.derailed");
        } else if (event == simulation::SimulationEvent::Uncoupled) {
            toast_.show("ui.stock.uncoupled");
        }
    }
}

/**
 * @brief Index de la palette de la barre à montrer comme choisi.
 * @param none Aucun paramètre.
 * @return Index dans la palette de la barre, ou absence.
 */
std::optional<std::size_t> GameSession::toolbarChoice() const noexcept {
    if (const auto piece = editor_.activePiece()) {
        return piece;
    }
    if (const auto kind = stock_.held()) {
        const auto found = std::ranges::find(simulation::kVehicleKinds, *kind);
        return ui::kRailPaletteSize +
               static_cast<std::size_t>(found - simulation::kVehicleKinds.begin());
    }
    return std::nullopt;
}

} // namespace tinytracks::app
