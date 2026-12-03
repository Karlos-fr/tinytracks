/**
 * @file game_session.hpp
 * @brief Orchestre horloge, entrées, caméra, barre d'outils, menu Options, réglages, édition et
 *        simulation, sans GPU.
 */
#pragma once

#include "app/frame_loop.hpp"
#include "app/render_preferences.hpp"
#include "core/vehicle_instance.hpp"
#include "editor/editor_controller.hpp"
#include "i18n/catalog_data.hpp"
#include "platform/common/host_services.hpp"
#include "railway/decor.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/road.hpp"
#include "railway/turnout_board.hpp"
#include "rendering/contemplation.hpp"
#include "rendering/day_cycle.hpp"
#include "rendering/snow_tracks.hpp"
#include "rendering/weather_look.hpp"
#include "rendering/renderer.hpp"
#include "settings/key_bindings.hpp"
#include "settings/settings.hpp"
#include "settings/settings_store.hpp"
#include "simulation/simulation.hpp"
#include "simulation/traffic.hpp"
#include "ui/options_menu.hpp"
#include "ui/sky_clock.hpp"
#include "ui/speedometer.hpp"
#include "ui/theme.hpp"
#include "ui/toolbar.hpp"
#include "ui/tween.hpp"
#include "world/circuit_file.hpp"
#include "world/circuit_store.hpp"
#include "world/flat_board.hpp"
#include "world/garland.hpp"
#include "world/level_crossing.hpp"
#include "world/traffic_light.hpp"
#include "world/weather.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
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

static_assert(editor::kPalettePieces.size() == ui::kPaletteSize,
              "les groupes de la barre couvrent toute la palette");

/**
 * @brief Clés de traduction des étiquettes de rayon des pièces groupées sous une même tuile,
 *        dans l'ordre de editor::kPalettePieces ; vide pour une pièce seule sur sa tuile.
 */
inline constexpr std::array<std::string_view, ui::kPaletteSize> kPaletteBadgeKeys{
    "",
    "",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.road_90"};

/** @brief Durée d'affichage d'un message de stockage des réglages, fondus compris, en s. */
inline constexpr double kToastSeconds{4.5};
/** @brief Nombre de wagons attelés au train posé au démarrage (P6.B : le premier wagon). */
inline constexpr std::size_t kDemoWagons{1};

/** @brief Durée des fondus d'entrée et de sortie d'un message de stockage, en secondes. */
inline constexpr double kToastFadeSeconds{0.3};

/** @brief Phase du geste principal en mode sélection (aucune pièce en main). */
enum class PointerGesture : std::uint8_t {
    /** @brief Aucun geste en cours. */
    None,
    /** @brief Bouton enfoncé sur le plateau, encore sous le seuil de glissement. */
    Pending,
    /** @brief Rectangle de sélection tracé depuis le sol vide. */
    Box,
    /** @brief Groupe soulevé qui suit le pointeur. */
    Move,
    /** @brief Geste refusé ou annulé : ignoré jusqu'au relâchement. */
    Ignored,
};

/** @brief Secousse en cours d'une pièce qui refuse d'être soulevée. */
struct ShakeTimer {
    /** @brief Instance secouée. */
    core::InstanceId rail;
    /** @brief Temps écoulé depuis le début de la secousse, en secondes. */
    double elapsed{};
};

/** @brief Repères animés du levier d'un aiguillage : survol et refus. */
struct LeverCue {
    /** @brief Aiguillage concerné. */
    core::InstanceId rail;
    /** @brief Mise en évidence du survol, de 0 à 1, qui suit le pointeur en douceur. */
    double hover{};
    /** @brief Temps écoulé depuis le dernier refus, en secondes, ou absence sans refus. */
    std::optional<double> refusal;
    /**
     * @brief Vrai si le refus fait trembler le levier : seulement au repos, un mécanisme encore
     *        en mouvement n'est pas secoué en plus.
     */
    bool shake{};
};

/**
 * @brief Session de jeu indépendante du lanceur natif ou Web.
 *
 * Répartit chaque image entre l'horloge, l'interface, la caméra, l'éditeur et la simulation ;
 * la logique de chacun reste dans son module.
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
                         rendering::SceneKind scene = rendering::SceneKind::Board) noexcept
        : renderer_(renderer), scene_(scene) {
    }

    /**
     * @brief Choisit le circuit chargé par le prochain init (développement et recette).
     * @param layout Boucle de présentation par défaut, ou circuit de recette de développement
     *        (aiguillages, étage, rampe).
     * @return Aucun (void).
     */
    void setDemoLayout(railway::DemoLayout layout) noexcept {
        demoLayout_ = layout;
    }

    /**
     * @brief Démarre la session avec une locale initiale.
     * @param locale Identifiant système ou choix explicite de langue.
     * @param services Services possédés par la session, éventuellement indisponibles.
     * @return Vrai si la session a été initialisée.
     */
    bool init(std::string_view locale, platform::HostServices services = platform::HostServices{}) {
        if (!loop_.init()) {
            return false;
        }
        services_ = std::move(services);
        systemLocale_ = std::string(locale);
        startSettings();
        circuitStore_ = world::CircuitStore{services_.storage.get()};
        pendingCircuit_.reset();
        traffic_ = {};
        carMode_ = false;
        garlands_.clear();
        camera_ = {};
        editor_.clear();
        if (scene_ == rendering::SceneKind::Board) {
            camera_.setTargetBounds(world::FlatBoard::kHalfExtent);
            if (services_.resources && !loadCircuit()) {
                shutdown();
                return false;
            }
        }
        input_.reset();
        toolbar_.reset();
        simulation_.reset();
        clearWorldViews();
        ensureTrain();
        suppressInput_ = false;
        return true;
    }

    /**
     * @brief Oublie les vues et animations attachées aux rails du circuit en cours, avant un
     *        changement de circuit ou une nouvelle session.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clearWorldViews() {
        selected_.reset();
        vehicleCount_ = 0;
        previewAngleValid_ = false;
        previewMagnetKey_.clear();
        previewGlide_ = false;
        previewVisible_ = false;
        pulses_.clear();
        portHints_.clear();
        animationSeconds_ = 0.0;
        gesture_ = PointerGesture::None;
        selectionBox_.reset();
        clearLift();
        shakeTimers_.clear();
        shakes_.clear();
        ghostShake_.reset();
        ghostShakeOffset_ = {};
        winkTimer_.reset();
        winkRails_.clear();
        winks_.clear();
        hoveredLever_.reset();
        leverCues_.clear();
        turnoutViews_.clear();
    }

    /**
     * @brief Orchestre une image avec capture UI et suspension du temps logique.
     * @param seconds Delta réel en secondes.
     * @param raw État des entrées fourni par l'hôte.
     * @param viewport Dimensions de la surface.
     * @param lifecycle État de vie et disponibilité graphique fournis par l'hôte.
     * @return Vrai si une image a été dessinée.
     */
    bool frame(double seconds, const platform::RawInput &raw, core::Viewport viewport,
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
            abortPointerGesture();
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
        pollSettings();
        serviceCircuit();
        for (int step = 0; step < batch->steps; ++step) {
            simulation_.step(editor_.catalog(), editor_.railList(), editor_.network());
        }
        // Un rail supprimé sous la locomotive la retire : on la repose sur la première voie libre.
        ensureTrain();
        platform::RawInput effective = raw;
        if (suppressInput_) {
            suppressInput_ = raw.touchCount > 0 || raw.primaryDown || raw.panDown || raw.orbitDown;
            effective = {};
            effective.pointer = raw.pointer;
        }
        auto actions = input_.map(effective);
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
        const bool hasSelection = !editor_.selection().empty();
        const auto controls = toolbar_.update(
            {editor_.activePiece(), hasSelection, hasSelection, !editor_.clipboard().empty(),
             editor_.pasting(), hasSelection && editor_.bridgeAvailable(), hasSelection,
             editor_.canUndo(), editor_.canRedo(), carMode_},
            actions, viewport, seconds);
        if (!modal) {
            if (actions.recenter) {
                camera_.recenter();
            }
            applyTrainControls(actions);
            if (!applyEditorControls(controls, actions, viewport)) {
                return false;
            }
        }
        saveSettingsIfNeeded();
        updateToast(seconds);
        updateSpeedometer(viewport, seconds);
        camera_.update(seconds);
        if (contemplating_) {
            camera_.setPose(director_.update(seconds, contemplationScene()));
        }
        updatePreviewAngle(seconds);
        updatePreviewMotion(seconds);
        updatePlacementPulses(seconds);
        // Les secousses précèdent le groupe en main : celle du fantôme s'y applique aussitôt.
        updateShakes(seconds);
        updateLiftMotion(seconds);
        updateWinks(seconds);
        updateLeverCues(seconds);
        draw(batch->interpolation);
        return true;
    }

    /**
     * @brief Expose les services non graphiques pour les futures commandes de persistance.
     * @param none Aucun paramètre.
     * @return Référence non propriétaire, valable jusqu'à l'arrêt de la session.
     */
    [[nodiscard]] platform::HostServices &services() noexcept {
        return services_;
    }

    /**
     * @brief Consulte les réglages courants du joueur, par exemple pour la lecture du clavier.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine image ou au prochain init.
     */
    [[nodiscard]] const settings::Settings &settings() const noexcept {
        return settings_;
    }

    /**
     * @brief Installe le fournisseur des libellés de touche selon la disposition du clavier.
     * @param glyphs Fournisseur de la plateforme, éventuellement vide (glyphes QWERTY).
     * @return Aucun (void).
     */
    void setKeyGlyphProvider(settings::KeyGlyphProvider glyphs) {
        keyGlyphs_ = std::move(glyphs);
    }

    /**
     * @brief Indique si le menu Options est ouvert.
     * @param none Aucun paramètre.
     * @return Vrai entre son ouverture et sa fermeture.
     */
    [[nodiscard]] bool optionsOpen() const noexcept {
        return options_.isOpen();
    }

    /**
     * @brief Arrête la session sans dépendre de la fermeture du contexte graphique.
     *
     * Des réglages modifiés et pas encore écrits sont sauvegardés avant la libération du
     * stockage ; un échec est sans conséquence pour l'arrêt.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void shutdown() noexcept {
        flushSettings();
        settingsStore_ = settings::SettingsStore{nullptr};
        circuitStore_ = world::CircuitStore{nullptr};
        pendingCircuit_.reset();
        loop_.shutdown();
        services_ = {};
        editor_.clear();
        input_.reset();
        toolbar_.reset();
    }

private:
    /**
     * @brief Repart des réglages par défaut, de la langue du système et du rendu actif, puis
     *        lance la lecture de settings.json.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void startSettings() {
        settings_ = {};
        // Sans fichier, la qualité et l'ambiance restent celles choisies par la plateforme.
        if (const auto active = renderer_.activeRenderSettings()) {
            settings_.ambience = toSettingsAmbience(active->ambience);
            settings_.quality = toGraphicsQuality(active->quality);
            settings_.depthBlur = active->depthBlur;
            appliedRender_ = active;
        } else {
            appliedRender_.reset();
        }
        catalogs_.setLocale(settings::resolveLanguage(settings_.language, systemLocale_));
        options_ = ui::OptionsMenuController{kOfferPseudoLocale};
        settingsStore_ = settings::SettingsStore{services_.storage.get()};
        settingsDirty_ = false;
        toastKey_ = {};
        toastSeconds_ = 0.0;
        // Un refus immédiat (stockage occupé) laisse simplement les réglages par défaut.
        settingsLoaded_ = !settingsStore_.requestLoad(settings_).has_value();
    }

    /**
     * @brief Entre dans le mode contemplation ou en sort (P8.B3) : la touche dédiée ou
     *        kContemplationIdleSeconds d'inactivité y font entrer ; le premier geste (clic,
     *        touche, molette, déplacement du pointeur, toucher) en fait sortir et ramène la
     *        caméra du joueur.
     * @param raw Entrées brutes de l'image.
     * @param actions Actions de l'image.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Vrai si le mode est actif à cette image : les entrées ne doivent pas agir.
     */
    bool updateContemplation(const platform::RawInput &raw, const platform::InputActions &actions,
                             double seconds) {
        const double moved =
            std::hypot(raw.pointer.x - lastPointer_.x, raw.pointer.y - lastPointer_.y);
        lastPointer_ = raw.pointer;
        const bool active = raw.primaryDown || raw.panDown || raw.orbitDown || raw.touchCount > 0 ||
                            raw.wheel != 0.0 || raw.pressedKey.has_value() || moved > 2.0;
        const double elapsed = std::isfinite(seconds) && seconds > 0.0 ? seconds : 0.0;
        if (contemplating_) {
            contemplationGrace_ = std::max(0.0, contemplationGrace_ - elapsed);
            if (active && contemplationGrace_ <= 0.0) {
                contemplating_ = false;
                idleSeconds_ = 0.0;
                camera_.returnTo(savedPose_);
                // Le geste de sortie ne doit pas finir en clic sur le plateau au relâchement.
                suppressInput_ = true;
                input_ = platform::InputMapper{};
            }
            return true;
        }
        idleSeconds_ = active && !actions.contemplate ? 0.0 : idleSeconds_ + elapsed;
        if ((actions.contemplate || idleSeconds_ >= rendering::kContemplationIdleSeconds) &&
            !options_.isVisible()) {
            contemplating_ = true;
            // La touche qui fait entrer ne doit pas faire sortir aussitôt.
            contemplationGrace_ = 0.6;
            savedPose_ = camera_.pose();
            editor_.releasePiece();
            editor_.cancelPaste();
            carMode_ = false;
            director_.start(contemplationScene(), savedPose_.yaw);
            return true;
        }
        return false;
    }

    /**
     * @brief Décrit la scène au réalisateur du mode contemplation : centre et étendue du
     *        circuit, locomotive, carrefours, ronds-points et passages à niveau.
     * @param none Aucun paramètre.
     * @return Scène de l'image.
     */
    [[nodiscard]] rendering::ContemplationScene contemplationScene() const {
        rendering::ContemplationScene scene;
        double minX = 0.0;
        double maxX = 0.0;
        double minZ = 0.0;
        double maxZ = 0.0;
        bool first = true;
        for (const auto &rail : editor_.rails()) {
            const double x = static_cast<double>(rail.pose.x) / railway::kPoseScale;
            const double z = static_cast<double>(rail.pose.z) / railway::kPoseScale;
            minX = first ? x : std::min(minX, x);
            maxX = first ? x : std::max(maxX, x);
            minZ = first ? z : std::min(minZ, z);
            maxZ = first ? z : std::max(maxZ, z);
            first = false;
            constexpr std::array<std::string_view, 4> kLandmarks{
                "road.cross_lights", "road.roundabout", "rail.level_crossing", "rail.crossing_90"};
            const auto piece = std::ranges::find(editor_.catalog().pieces, rail.type.value,
                                                 &railway::CatalogPiece::id);
            if (piece == editor_.catalog().pieces.end() ||
                std::ranges::find(kLandmarks, rail.type.value) == kLandmarks.end() ||
                piece->footprint.empty()) {
                continue;
            }
            // Centre de l'empreinte, dans le monde.
            railway::RailPoint middle{};
            for (const auto &point : piece->footprint) {
                middle.x += point.x / static_cast<double>(piece->footprint.size());
                middle.z += point.z / static_cast<double>(piece->footprint.size());
            }
            const auto turned = railway::rotateRailPoint(middle, rail.pose.heading);
            scene.landmarks.push_back({x + turned.x, 0.0, z + turned.z});
        }
        if (!first) {
            scene.center = {(minX + maxX) / 2.0, 0.0, (minZ + maxZ) / 2.0};
            scene.extent = std::max(maxX - minX, maxZ - minZ) / 2.0 + 3.0;
        }
        for (std::size_t index = 0; index < vehicleCount_; ++index) {
            if (vehicles_[index].model == simulation::kLocomotiveModelId) {
                scene.train = core::Vec3{vehicles_[index].x, 0.0, vehicles_[index].z};
                scene.trainYaw = vehicles_[index].yaw;
                break;
            }
        }
        return scene;
    }

    /**
     * @brief Applique les réglages courants à la langue et au rendu.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void applySettings() {
        catalogs_.setLocale(settings::resolveLanguage(settings_.language, systemLocale_));
        const auto wanted = toRenderSettings(settings_);
        // Le renderer ne reçoit que de vrais changements : une nouvelle qualité recrée ses cibles.
        if (!appliedRender_ || appliedRender_->ambience != wanted.ambience ||
            appliedRender_->quality != wanted.quality ||
            appliedRender_->depthBlur != wanted.depthBlur) {
            renderer_.applyRenderSettings(wanted);
            appliedRender_ = wanted;
        }
    }

    /**
     * @brief Récupère la réponse du stockage des réglages : application après lecture,
     *        message en cas d'échec.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void pollSettings() {
        auto event = settingsStore_.poll();
        if (!event) {
            return;
        }
        if (event->operation == settings::StoreOperation::Load) {
            settingsLoaded_ = true;
            // Un choix fait dans le menu avant la réponse (stockage Web lent) reste prioritaire.
            if (event->status == settings::StoreStatus::Ok && !settingsDirty_) {
                settings_ = std::move(event->settings);
                applySettings();
            }
            if (event->needsWarning()) {
                showToast("ui.options.load_failed");
            }
        } else if (event->needsWarning()) {
            showToast("ui.options.save_failed");
        }
    }

    /**
     * @brief Écrit les réglages modifiés une fois le menu fermé et le stockage libre.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void saveSettingsIfNeeded() {
        // Le stockage n'accepte qu'une requête à la fois : le circuit passe d'abord.
        if (!settingsDirty_ || !settingsLoaded_ || options_.isOpen() || settingsStore_.busy() ||
            circuitStore_.busy() || pendingCircuit_) {
            return;
        }
        settingsDirty_ = false;
        if (!settingsStore_.requestSave(settings_)) {
            showToast("ui.options.save_failed");
        }
    }

    /**
     * @brief Tente d'écrire sans attendre les réglages modifiés, à l'arrêt de la session.
     *
     * Le stockage de bureau répond immédiatement ; un stockage asynchrone (Web) qui n'a pas
     * encore répondu perd cette dernière écriture, sans erreur.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void flushSettings() noexcept {
        if (!settingsDirty_) {
            return;
        }
        try {
            if (settingsStore_.busy()) {
                static_cast<void>(settingsStore_.poll());
            }
            if (!settingsStore_.busy() && settingsStore_.requestSave(settings_)) {
                static_cast<void>(settingsStore_.poll());
            }
        } catch (const std::exception &) {
            // L'arrêt ne doit jamais échouer à cause des réglages.
            static_cast<void>(0);
        }
        settingsDirty_ = false;
    }

    /**
     * @brief Affiche un bref message traduit en haut de l'écran.
     * @param key Clé de traduction du message, de durée de vie statique.
     * @return Aucun (void).
     */
    void showToast(std::string_view key) noexcept {
        toastKey_ = key;
        toastSeconds_ = kToastSeconds;
    }

    /**
     * @brief Fait avancer l'affichage du message bref.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateToast(double seconds) noexcept {
        if (toastKey_.empty()) {
            return;
        }
        if (std::isfinite(seconds) && seconds > 0.0) {
            toastSeconds_ -= std::min(seconds, ui::kMaxAnimationStep);
        }
        if (toastSeconds_ <= 0.0) {
            toastKey_ = {};
            toastSeconds_ = 0.0;
        }
    }

    /**
     * @brief Calcule l'opacité du message bref, avec fondus d'entrée et de sortie.
     * @param none Aucun paramètre.
     * @return Opacité de 0 à 1.
     */
    [[nodiscard]] double toastAlpha() const noexcept {
        if (toastKey_.empty()) {
            return 0.0;
        }
        const double elapsed = kToastSeconds - toastSeconds_;
        return std::clamp(std::min(elapsed, toastSeconds_) / kToastFadeSeconds, 0.0, 1.0);
    }

    /**
     * @brief Indique si un outil est en cours : Échap l'annule au lieu d'ouvrir le menu.
     * @param none Aucun paramètre.
     * @return Vrai avec une pièce en main, un collage, un glissement, un rectangle ou une
     *         sélection non vide.
     */
    [[nodiscard]] bool toolActive() const noexcept {
        return editor_.activePiece().has_value() || editor_.pasting() || editor_.moving() ||
               gesture_ == PointerGesture::Move || gesture_ == PointerGesture::Box ||
               !editor_.selection().empty();
    }

    /**
     * @brief Applique la règle d'Échap : capture, menu, outil, puis ouverture du menu.
     *
     * Échap n'est transmise au monde (actions.cancel) que pour annuler un outil. L'appui qui
     * ouvre le menu ne lui est pas retransmis, pour qu'il ne se referme pas dans la même image.
     * @param actions Gestes de l'image, modifiés sur place.
     * @return Aucun (void).
     */
    void routeEscape(platform::InputActions &actions) {
        if (!actions.cancel) {
            return;
        }
        switch (ui::routeEscape(options_.isOpen(), options_.isCapturing(), toolActive())) {
        case ui::EscapeRoute::OpenMenu:
            options_.open(settings_);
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
     * @param actions Gestes de l'image (pointeur, appui, tap et première touche).
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Vrai si le menu capte les entrées de cette image.
     */
    bool updateOptions(const platform::InputActions &actions, core::Viewport viewport,
                       double seconds) {
        if (!options_.isVisible()) {
            return false;
        }
        ui::OptionsMenuInput input{actions.pointer, actions.pressed, actions.released, actions.tap,
                                   actions.key};
        // Maj maintenue : Maj+Tab et Ctrl+Maj+Tab parcourent le menu à rebours.
        input.shift = actions.fine;
        const auto events = options_.update(settings_, input, viewport, seconds);
        if (events.changed) {
            settingsDirty_ = true;
            applySettings();
        } else if (events.languageChanged) {
            applySettings();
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
     * @brief Applique une commande de la section Circuit : vider ou recharger la démonstration
     *        aussitôt, enregistrer ou charger dès que le stockage est libre.
     * @param command Commande demandée (déjà confirmée si elle remplace le circuit).
     * @return Aucun (void).
     */
    void handleCircuitCommand(ui::CircuitCommand command) {
        switch (command) {
        case ui::CircuitCommand::Save:
        case ui::CircuitCommand::Load:
            // Une seule opération de circuit à la fois : la dernière demandée l'emporte.
            pendingCircuit_ = command;
            serviceCircuit();
            break;
        case ui::CircuitCommand::Empty:
            replaceCircuit(railway::PlacedRailList{}, {}, std::nullopt, {});
            options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitEmptied);
            break;
        case ui::CircuitCommand::Demo: {
            auto demo = demoRails(editor_.catalog());
            if (demo) {
                replaceCircuit(std::move(*demo), {}, std::nullopt, {});
                options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitDemo);
            }
            break;
        }
        }
    }

    /**
     * @brief Lance l'opération de circuit en attente quand le stockage est libre, puis traite sa
     *        réponse : message de résultat, et circuit remplacé seulement s'il est entièrement
     *        valide.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void serviceCircuit() {
        if (pendingCircuit_ && !circuitStore_.busy() && !settingsStore_.busy()) {
            const auto command = *std::exchange(pendingCircuit_, std::nullopt);
            const bool saving = command == ui::CircuitCommand::Save;
            const auto accepted = saving ? circuitStore_.requestSave(world::captureCircuit(
                                               editor_.railList(), simulation_.turnouts(),
                                               simulation_.train(), garlandList()))
                                         : circuitStore_.requestLoad();
            if (!accepted) {
                options_.showCircuitNotice(saving ? ui::OptionsNoticeKind::CircuitSaveFailed
                                                  : ui::OptionsNoticeKind::CircuitLoadFailed);
            }
        }
        const auto event = circuitStore_.poll();
        if (!event) {
            return;
        }
        if (event->operation == world::CircuitOperation::Save) {
            options_.showCircuitNotice(event->status == world::CircuitStatus::Ok
                                           ? ui::OptionsNoticeKind::CircuitSaved
                                           : ui::OptionsNoticeKind::CircuitSaveFailed);
            return;
        }
        switch (event->status) {
        case world::CircuitStatus::Ok: {
            auto restored = world::restoreCircuit(*event->file, editor_.catalog());
            if (!restored) {
                options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitInvalid);
                return;
            }
            replaceCircuit(std::move(restored->rails), restored->turnouts,
                           std::move(restored->train), restored->garlands);
            options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitLoaded);
            return;
        }
        case world::CircuitStatus::Missing:
            options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitMissing);
            return;
        case world::CircuitStatus::Invalid:
            options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitInvalid);
            return;
        case world::CircuitStatus::Unavailable:
        case world::CircuitStatus::StorageError:
            options_.showCircuitNotice(ui::OptionsNoticeKind::CircuitLoadFailed);
            return;
        }
    }

    /**
     * @brief Remplace le circuit en cours par un circuit déjà validé, avec ses aiguillages et son
     *        train ; sans train, il est reposé automatiquement comme au démarrage.
     * @param rails Rails du nouveau circuit.
     * @param turnouts Positions des aiguillages hors voie directe.
     * @param train Train à l'arrêt, ou absence.
     * @param garlands Effets des guirlandes des décors, par instance du nouveau circuit.
     * @return Aucun (void).
     */
    void
    replaceCircuit(railway::PlacedRailList rails,
                   std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
                   std::optional<simulation::Train> train,
                   std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands) {
        // Étape annulable (P7.B) : Annuler retrouve le circuit remplacé.
        if (!editor_.replaceRails(std::move(rails))) {
            return;
        }
        simulation_.restore(turnouts, std::move(train));
        garlands_.clear();
        for (const auto &[decor, mode] : garlands) {
            garlands_[decor.value] = mode;
        }
        clearWorldViews();
        ensureTrain();
    }

    /**
     * @brief Liste les effets de guirlande hors du mode automatique, pour l'enregistrement.
     * @param none Aucun paramètre.
     * @return Paires (décor, effet), dans l'ordre des identifiants.
     */
    [[nodiscard]] std::vector<std::pair<core::InstanceId, world::GarlandMode>> garlandList() const {
        std::vector<std::pair<core::InstanceId, world::GarlandMode>> list;
        for (const auto &[id, mode] : garlands_) {
            if (mode != world::GarlandMode::Auto) {
                list.emplace_back(core::InstanceId{id}, mode);
            }
        }
        return list;
    }

    /**
     * @brief Passe la guirlande d'un décor à l'effet suivant, comme le bouton d'une vraie
     *        guirlande : le sapin rebondit et un message nomme le nouvel effet.
     * @param decor Décor dont le boîtier a été cliqué.
     * @return Aucun (void).
     */
    void cycleGarland(core::InstanceId decor) {
        auto &mode = garlands_[decor.value];
        mode = world::nextGarlandMode(mode);
        startPlacementPulse(decor, std::nullopt, false);
        showToast(world::garlandModeLabelKey(mode));
    }

    /**
     * @brief Calcule les ampoules de toutes les guirlandes pour l'image : position monde selon la
     *        pose de chaque décor, couleur selon son effet et le temps d'animation.
     *
     * Un décor en main (déplacement) n'est pas éclairé ; les effets des décors retirés sont
     * oubliés.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateBulbViews() {
        bulbViews_.clear();
        barrierViews_.clear();
        lampViews_.clear();
        // Durée écoulée depuis l'image précédente, pour le mouvement des lisses.
        const double crossingSeconds = std::max(0.0, animationSeconds_ - barrierClock_);
        barrierClock_ = animationSeconds_;
        frameSeconds_ = crossingSeconds;
        std::vector<core::Vec3> vehicles;
        for (std::size_t index = 0; index < vehicleCount_; ++index) {
            vehicles.push_back({vehicles_[index].x, vehicles_[index].y, vehicles_[index].z});
        }
        std::erase_if(barrierClosure_, [this](const auto &entry) {
            return editor_.railList().find(core::InstanceId{entry.first}) == nullptr;
        });
        std::erase_if(garlands_, [this](const auto &entry) {
            return editor_.railList().find(core::InstanceId{entry.first}) == nullptr;
        });
        for (const auto &rail : editor_.rails()) {
            const auto piece = std::ranges::find(editor_.catalog().pieces, rail.type.value,
                                                 &railway::CatalogPiece::id);
            if (piece == editor_.catalog().pieces.end() ||
                std::ranges::any_of(lifted_, [&rail](const rendering::LiftedRail &lifted) {
                    return lifted.rail.id == rail.id;
                })) {
                continue;
            }
            appendTrafficLamps(*piece, rail.pose);
            // Lanternes des lampadaires (P8.B2) : allumées par le renderer selon l'heure.
            for (const auto &lantern : railway::decorNightLightPositions(*piece, rail.pose)) {
                lampViews_.push_back(rendering::lampLight(lantern));
            }
            appendLevelCrossing(*piece, rail, crossingSeconds, vehicles);
            if (piece->bulbs.empty()) {
                continue;
            }
            const auto found = garlands_.find(rail.id.value);
            const auto mode = found == garlands_.end() ? world::GarlandMode::Auto : found->second;
            const auto positions = railway::decorBulbPositions(*piece, rail.pose);
            // Lumière de la guirlande : moyenne des couleurs des ampoules, au cœur du sapin.
            double sumRed = 0.0;
            double sumGreen = 0.0;
            double sumBlue = 0.0;
            double sumY = 0.0;
            for (std::size_t index = 0; index < positions.size(); ++index) {
                const auto color = world::garlandColor(mode, index, positions.size(),
                                                       animationSeconds_, rail.id.value);
                // Verre teinté même éteint, pleine couleur allumée.
                const double level = 0.25 + 0.75 * color.intensity;
                const auto channel = [level](double value) {
                    return static_cast<std::uint8_t>(std::clamp(value * level, 0.0, 1.0) * 255.0);
                };
                bulbViews_.push_back({static_cast<float>(positions[index].x),
                                      static_cast<float>(positions[index].y),
                                      static_cast<float>(positions[index].z), channel(color.red),
                                      channel(color.green), channel(color.blue),
                                      static_cast<float>(color.intensity)});
                sumRed += color.red * color.intensity;
                sumGreen += color.green * color.intensity;
                sumBlue += color.blue * color.intensity;
                sumY += positions[index].y;
            }
            if (!positions.empty()) {
                const double count = static_cast<double>(positions.size());
                const double peak = std::max({sumRed, sumGreen, sumBlue, 1e-6});
                const auto tone = [peak](double value) {
                    return static_cast<std::uint8_t>(std::clamp(value / peak, 0.0, 1.0) * 255.0);
                };
                const double origin = static_cast<double>(rail.pose.x) / railway::kPoseScale;
                const double depth = static_cast<double>(rail.pose.z) / railway::kPoseScale;
                lampViews_.push_back(rendering::glowSource(
                    {origin, sumY / count, depth}, {tone(sumRed), tone(sumGreen), tone(sumBlue)},
                    4.2F, static_cast<float>(std::clamp(peak / count * 4.0, 0.5, 2.2))));
            }
        }
    }

    /**
     * @brief Ajoute aux ampoules de l'image les lampes des feux tricolores d'une route posée
     *        (P8.A2) : la lampe de la couleur du cycle de son axe est allumée, les deux autres
     *        gardent un verre sombre teinté.
     * @param piece Définition de la route.
     * @param pose Pose de l'instance.
     * @return Aucun (void).
     */
    void appendTrafficLamps(const railway::CatalogPiece &piece, railway::RailPose pose) {
        /** @brief Couleurs pleines des lampes rouge, orange et verte, de 0 à 255. */
        static constexpr std::array<std::array<std::uint8_t, 3>, 3> kLampColors{
            {{255, 45, 35}, {255, 170, 20}, {50, 235, 110}}};
        for (const auto &lamp : railway::roadLamps(piece, pose)) {
            const auto lit = world::trafficLightColor(lamp.axis, animationSeconds_);
            const bool on = static_cast<std::size_t>(lit) == lamp.color;
            const double level = on ? 1.0 : 0.22;
            const auto &rgb = kLampColors[lamp.color];
            const auto channel = [level](std::uint8_t value) {
                return static_cast<std::uint8_t>(static_cast<double>(value) * level);
            };
            bulbViews_.push_back(
                {static_cast<float>(lamp.position.x), static_cast<float>(lamp.position.y),
                 static_cast<float>(lamp.position.z), channel(rgb[0]), channel(rgb[1]),
                 channel(rgb[2]), on ? 1.0F : 0.0F, rendering::kTrafficLampRadius});
            // La lampe allumée colore son feu, son trottoir et la chaussée, la nuit.
            if (on) {
                lampViews_.push_back(rendering::glowSource(lamp.position, rgb, 2.4F, 0.9F));
            }
        }
    }

    /**
     * @brief Fait avancer l'heure du monde (P8.B1) quand l'ambiance suit le cycle jour/nuit ;
     *        une heure figée garde l'horloge arrêtée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateDayClock() {
        if (settings_.ambience == settings::Ambience::DayCycle) {
            dayHours_ = rendering::advanceDayClock(dayHours_, frameSeconds_,
                                                   settings::dayLengthSeconds(settings_.dayLength));
        }
    }

    /**
     * @brief Donne l'ambiance de l'image : celle de l'heure du monde dans le cycle jour/nuit,
     *        sinon celle de l'heure figée choisie.
     * @param none Aucun paramètre.
     * @return Ambiance transmise au renderer.
     */
    [[nodiscard]] rendering::Ambience frameAmbience() const {
        const auto &sky = weather_.state();
        const auto base = settings_.ambience == settings::Ambience::DayCycle
                              ? rendering::dayCycleAmbience(dayHours_)
                              : rendering::ambienceFor(toAmbiencePreset(settings_.ambience));
        return rendering::applyWeather(base, sky.rain, sky.snow, sky.snowCover, sky.wetness);
    }

    /**
     * @brief Fait avancer la météo (P8.B4) selon le pilotage des réglages et rend les
     *        conducteurs prudents sous la pluie ou la neige.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateWeather() {
        world::WeatherMode mode = world::WeatherMode::Automatic;
        switch (settings_.weather) {
        case settings::Weather::Clear:
            mode = world::WeatherMode::Clear;
            break;
        case settings::Weather::Rain:
            mode = world::WeatherMode::Rain;
            break;
        case settings::Weather::Snow:
            mode = world::WeatherMode::Snow;
            break;
        case settings::Weather::Automatic:
            break;
        }
        weather_.setMode(mode);
        weather_.update(frameSeconds_);
        const auto &sky = weather_.state();
        traffic_.setCaution(simulation::weatherCaution(sky.rain, sky.snow));
    }

    /**
     * @brief Imprime les roues des voitures dans la neige tenue (P8.B4) : deux sillons par
     *        voiture, reliés depuis l'image précédente ; la neige qui tombe les rebouche, la fonte
     *        les efface. Les lignes modifiées partent au GPU dix fois par seconde au plus.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateSnowTracks() {
        const auto &sky = weather_.state();
        if (sky.snowCover <= 0.0) {
            snowTracks_.clear();
            wheelTrail_.clear();
        } else {
            snowTracks_.refill(frameSeconds_, sky.snow);
            const auto &cars = traffic_.views();
            wheelTrail_.resize(cars.size());
            for (std::size_t index = 0; index < cars.size(); ++index) {
                const auto &car = cars[index];
                const double forwardX = std::sin(car.yaw);
                const double forwardZ = -std::cos(car.yaw);
                // Essieu arrière au tiers arrière de la caisse ; roues à kWheelSide du milieu.
                const double rear = simulation::kCarModels[car.model].length * 0.3;
                const double axleX = car.x - forwardX * rear;
                const double axleZ = car.z - forwardZ * rear;
                std::array<double, 4> wheels{axleX + forwardZ * kWheelSide,
                                             axleZ - forwardX * kWheelSide,
                                             axleX - forwardZ * kWheelSide,
                                             axleZ + forwardX * kWheelSide};
                auto &previous = wheelTrail_[index];
                // Une voiture loin de sa position précédente (ajout, retrait, reconstruction) ne
                // trace pas de trait à travers le plateau.
                const bool joined = previous.has_value() &&
                                    std::hypot(wheels[0] - (*previous)[0],
                                               wheels[1] - (*previous)[1]) < 1.0;
                for (std::size_t wheel = 0; wheel < 2; ++wheel) {
                    const double x = wheels[wheel * 2];
                    const double z = wheels[wheel * 2 + 1];
                    if (joined) {
                        snowTracks_.stampSegment((*previous)[wheel * 2],
                                                 (*previous)[wheel * 2 + 1], x, z, kWheelTrack);
                    } else {
                        snowTracks_.stamp(x, z, kWheelTrack);
                    }
                }
                previous = wheels;
            }
        }
        trackUploadClock_ += frameSeconds_;
        snowTrackRows_ = {};
        if (trackUploadClock_ >= 0.1) {
            trackUploadClock_ = 0.0;
            snowTrackRows_ = snowTracks_.takeDirtyRows();
        }
    }

    /**
     * @brief Fait circuler les voitures (P8.A3) : graphe reconstruit si les routes ont changé,
     *        trafic automatique complété, pas de conduite avec les feux et les barrières de
     *        l'image, puis vues à dessiner.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateTraffic() {
        if (traffic_.sync(editor_.catalog(), editor_.rails())) {
            static_cast<void>(traffic_.populate());
        }
        std::vector<core::InstanceId> closed;
        for (const auto &[id, closure] : barrierClosure_) {
            if (closure > 0.0) {
                closed.push_back(core::InstanceId{id});
            }
        }
        traffic_.step(frameSeconds_, animationSeconds_, closed);
        carViews_.clear();
        for (const auto &car : traffic_.views()) {
            const auto &model = simulation::kCarModels[car.model];
            carViews_.push_back({model.body, model.trim, static_cast<float>(car.x),
                                 static_cast<float>(car.y), static_cast<float>(car.z),
                                 static_cast<float>(car.yaw), car.color[0], car.color[1],
                                 car.color[2], static_cast<float>(model.length),
                                 car.model + 1 == simulation::kCarModels.size(), car.braking,
                                 rendering::indicatorPhase(animationSeconds_) ? car.indicator : 0});
        }
    }

    /**
     * @brief Anime un passage à niveau posé (P8.A2) : alarme si un élément du train approche,
     *        lisses qui se baissent ou se lèvent, feux rouges qui clignotent par paires tant que
     *        l'alarme dure ou qu'une lisse n'est pas levée.
     * @param piece Définition de la pièce ; rien n'est fait pour une autre famille.
     * @param rail Instance posée.
     * @param seconds Durée écoulée depuis l'image précédente, en secondes.
     * @param vehicles Positions monde des éléments du train.
     * @return Aucun (void).
     */
    void appendLevelCrossing(const railway::CatalogPiece &piece, const railway::PlacedRail &rail,
                             double seconds, std::span<const core::Vec3> vehicles) {
        const auto center = railway::crossingCenter(piece, rail.pose);
        if (!center) {
            return;
        }
        const bool alarm =
            world::trainNearCrossing(center->x, center->z, vehicles, world::kCrossingWarnDistance);
        auto &closure = barrierClosure_[rail.id.value];
        closure = world::moveBarrier(closure, alarm, seconds);
        constexpr double kStepDegrees = 360.0 / railway::kHeadingCount;
        for (const auto &barrier : railway::crossingBarriers(piece, rail.pose)) {
            barrierViews_.push_back(
                {static_cast<float>(barrier.pivot.x), static_cast<float>(barrier.pivot.y),
                 static_cast<float>(barrier.pivot.z),
                 static_cast<float>(-static_cast<double>(barrier.heading) * kStepDegrees),
                 static_cast<float>((1.0 - closure) * world::kBarrierRaisedDegrees),
                 static_cast<float>(barrier.length)});
        }
        const bool active = alarm || closure > 0.0;
        const auto lights = railway::crossingLights(piece, rail.pose);
        for (std::size_t index = 0; index < lights.size(); ++index) {
            const bool lit = world::warningLampLit(index, animationSeconds_, active);
            const auto level = lit ? std::uint8_t{255} : std::uint8_t{60};
            bulbViews_.push_back(
                {static_cast<float>(lights[index].x), static_cast<float>(lights[index].y),
                 static_cast<float>(lights[index].z), level, static_cast<std::uint8_t>(level / 6),
                 static_cast<std::uint8_t>(level / 8), lit ? 1.0F : 0.0F,
                 rendering::kWarningLampRadius});
            if (lit) {
                lampViews_.push_back(
                    rendering::glowSource(lights[index], {255, 40, 30}, 2.6F, 1.0F));
            }
        }
    }

    /**
     * @brief Annule ou rétablit une modification du circuit (P7.B) et fait rebondir les pièces
     *        qui réapparaissent ou reprennent leur place.
     *
     * Après une étape ordinaire, aiguillages et train restent en place : les identifiants
     * gardent leur sens (un train dont la voie disparaît est reposé automatiquement). Après un
     * remplacement du circuit entier, la simulation repart comme au chargement d'un circuit.
     * @param forward Vrai pour Rétablir, faux pour Annuler.
     * @return Aucun (void).
     */
    void travelHistory(bool forward) {
        const std::vector<railway::PlacedRail> before(editor_.rails().begin(),
                                                      editor_.rails().end());
        const auto step = forward ? editor_.redo() : editor_.undo();
        if (step == editor::HistoryStep::None) {
            return;
        }
        if (step == editor::HistoryStep::Replacement) {
            simulation_.reset();
            garlands_.clear();
            clearWorldViews();
            ensureTrain();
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
                startPlacementPulse(rail.id, std::nullopt, false);
            }
        }
    }

    /**
     * @brief Construit le circuit de présentation choisi pour la session.
     * @param catalog Catalogue validé.
     * @return Rails du circuit, ou absence si sa construction échoue.
     */
    [[nodiscard]] std::optional<railway::PlacedRailList>
    demoRails(const railway::RailCatalog &catalog) const {
        auto showcase =
            demoLayout_ == railway::DemoLayout::Turnouts ? railway::makeTurnoutDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Storey ? railway::makeStoreyDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Ramp   ? railway::makeRampDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Bridge ? railway::makeBridgeDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::InfinityLoop
                ? railway::makeInfinityLoopDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Concentric
                ? railway::makeConcentricDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Curves ? railway::makeCurvesDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Roads  ? railway::makeRoadsDemoCircuit(catalog)
            : demoLayout_ == railway::DemoLayout::Town   ? railway::makeTownDemoCircuit(catalog)
                                                         : railway::makeDemoCircuit(catalog);
        if (!showcase) {
            return std::nullopt;
        }
        return std::move(*showcase);
    }

    /**
     * @brief Charge le catalogue partagé et le circuit de présentation dans l'éditeur.
     * @param none Aucun paramètre.
     * @return Vrai si le catalogue est lisible et valide et le circuit cohérent.
     * @pre services_.resources est disponible.
     */
    bool loadCircuit() {
        const auto source = services_.resources->read("rail_catalog.json");
        if (!source) {
            return false;
        }
        try {
            auto catalog = railway::parseRailCatalog(*source);
            // Circuit de démonstration : boucle à trois croisements et voie de garage, pour
            // l'essai du train ; les circuits de recette ne sont chargés que sur demande de
            // développement.
            auto showcase = demoRails(catalog);
            return showcase && editor_.load(std::move(catalog), std::move(*showcase));
        } catch (const std::exception &) {
            return false;
        }
    }

    /**
     * @brief Pose le train, locomotive et premier wagon, s'il est absent.
     *
     * Le premier rail qui peut le contenir sans couvrir d'aiguillage (marge kTurnoutClearance
     * comprise) est préféré, pour que le joueur puisse manœuvrer aussitôt ; à défaut, le premier
     * rail qui le contient ; à défaut de place pour le wagon, la locomotive seule.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void ensureTrain() {
        if (simulation_.train()) {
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
                const auto piece =
                    std::ranges::find(catalog.pieces, rail->type.value, &railway::CatalogPiece::id);
                return piece != catalog.pieces.end() && piece->family == "turnout";
            });
        };
        for (const std::size_t wagons : {kDemoWagons, std::size_t{0}}) {
            for (const bool clearOfTurnouts : {true, false}) {
                for (const auto &rail : editor_.rails()) {
                    if (simulation_.placeTrain(rail.id, catalog, rails, network, wagons) &&
                        (!clearOfTurnouts || !coversTurnout())) {
                        return;
                    }
                }
            }
        }
    }

    /**
     * @brief Transmet les commandes clavier de conduite à la locomotive.
     *
     * Le tactile n'a pas encore de commande de conduite : il viendra avec l'interface de jeu.
     * @param actions Gestes normalisés de cette image.
     * @return Aucun (void).
     */
    void applyTrainControls(const platform::InputActions &actions) {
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
     *
     * Le cadran s'efface pendant que le menu Options est visible et se range sans locomotive.
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateSpeedometer(core::Viewport viewport, double seconds) {
        const auto &train = simulation_.train();
        ui::SpeedometerInput input{};
        input.present = train.has_value();
        input.speed = train ? train->speed() : 0.0;
        input.targetSpeed = train ? train->targetSpeed() : 0.0;
        input.maxSpeed = simulation::kTrainMaxSpeed;
        input.speedStep = simulation::kTrainSpeedStep;
        input.hidden = options_.isVisible();
        const auto &view = speedometer_.update(input, viewport, seconds);
        speedText_ = std::to_string(view.displaySpeed);
        // Horloge du ciel (P8.B1), cachée avec le compteur quand le menu est ouvert.
        skyClock_ = ui::makeSkyClockView(
            displayHours(), settings_.ambience != settings::Ambience::DayCycle, viewport);
    }

    /**
     * @brief Donne l'heure montrée par l'horloge du ciel : celle du monde dans le cycle
     *        jour/nuit, sinon l'heure du moment clé de l'ambiance figée.
     * @param none Aucun paramètre.
     * @return Heure dans [0, 24).
     */
    [[nodiscard]] double displayHours() const noexcept {
        switch (settings_.ambience) {
        case settings::Ambience::SoftMorning:
            return 8.5;
        case settings::Ambience::GoldenAfternoon:
            return 15.5;
        case settings::Ambience::Evening:
            return 18.0;
        case settings::Ambience::Night:
            return 0.0;
        case settings::Ambience::DayCycle:
            break;
        }
        return dayHours_;
    }

    /**
     * @brief Prépare les pièces de matériel roulant de l'image.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateTrainView() {
        vehicleCount_ = 0;
        const auto &train = simulation_.train();
        if (!train) {
            return;
        }
        const auto parts = train->vehicleInstances(editor_.catalog(), editor_.railList(),
                                                   editor_.network(), &simulation_.turnouts());
        if (parts) {
            vehicleCount_ = std::min(parts->size(), vehicles_.size());
            std::copy_n(parts->begin(), vehicleCount_, vehicles_.begin());
        }
    }

    /**
     * @brief Retourne la clé de traduction de l'info-bulle à afficher.
     * @param view Vue de la barre calculée pour cette image.
     * @return Clé stable, ou chaîne vide sans info-bulle.
     */
    [[nodiscard]] static std::string_view tooltipKey(const ui::ToolbarView &view) noexcept {
        if (view.tooltipTarget == ui::TooltipTarget::Button) {
            return "ui.toolbar.toggle";
        }
        if (view.tooltipTarget == ui::TooltipTarget::FlyoutItem) {
            return view.tooltipPiece < editor::kPalettePieces.size()
                       ? editor::kPalettePieces[view.tooltipPiece]
                       : std::string_view{};
        }
        if (view.tooltipTarget != ui::TooltipTarget::Tile) {
            return {};
        }
        switch (ui::toolKind(view.tooltipTile)) {
        case ui::ToolKind::Piece:
            return view.tooltipPiece < editor::kPalettePieces.size()
                       ? editor::kPalettePieces[view.tooltipPiece]
                       : std::string_view{};
        case ui::ToolKind::Rotate:
            return "ui.toolbar.rotate";
        case ui::ToolKind::Delete:
            return "ui.toolbar.delete";
        case ui::ToolKind::Bridge:
            return "ui.toolbar.bridge";
        case ui::ToolKind::Car:
            return "ui.toolbar.car";
        case ui::ToolKind::Copy:
            return "ui.toolbar.copy";
        case ui::ToolKind::Paste:
            return "ui.toolbar.paste";
        case ui::ToolKind::Undo:
            return "ui.toolbar.undo";
        case ui::ToolKind::Redo:
            return "ui.toolbar.redo";
        }
        return {};
    }

    /**
     * @brief Transmet palette, rotation, suppression, aperçu, caméra, tap et annulation.
     * @param controls Actions produites par la barre d'outils pour cette image.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking du sol.
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    bool applyEditorControls(const ui::ToolbarActions &controls,
                             const platform::InputActions &actions, core::Viewport viewport) {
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
        // Recliquer sur la pièce tenue, ou replier la barre d'outils, repose la pièce en main.
        if (controls.piece) {
            if (editor_.activePiece() == *controls.piece) {
                editor_.releasePiece();
            } else {
                editor_.selectPiece(*controls.piece);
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
        if (editor_.moving()) {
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
        if (!editor_.moving() && !editor_.pasting() && (controls.remove || actions.remove)) {
            if (!editor_.removeSelected()) {
                return false;
            }
            if (editor_.removalRefused()) {
                // Couper le pont ici poserait une pile sur une voie : refus doux.
                for (const auto id : editor_.selection()) {
                    startShake(id);
                }
                showToast("ui.bridge.pier_blocked");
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
        if (editor_.pasting() && pointer) {
            editor_.updateMoveAlong(*pointer);
        }
        hoveredLever_.reset();
        if (!controls.consumed && !actions.touch && leverCommandAvailable()) {
            hoveredLever_ = leverUnder(actions.pointer, viewport);
        }
        if (!controls.consumed) {
            camera_.pan(actions.pan, viewport);
            camera_.orbit(actions.orbit);
            camera_.zoomAt(actions.zoom, actions.pointer, viewport);
            if (actions.tap && editor_.pasting()) {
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
                if (ground && !traffic_.removeCarAt(ground->x, ground->z)) {
                    static_cast<void>(traffic_.addCarAt(ground->x, ground->z));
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
                selected_ = target ? core::pointAtHeight(*target, 0.0) : std::nullopt;
                if (target && !editor_.activePiece()) {
                    if (const auto hit = editor_.railAlong(*target)) {
                        selected_ = hit->point;
                    }
                }
                const auto magnet = editor_.magnetPort();
                const auto railCount = editor_.rails().size();
                if (!editor_.tapAlong(target, actions.fine)) {
                    return false;
                }
                if (editor_.rails().size() > railCount && !editor_.selection().empty()) {
                    const auto placed = editor_.selection().front();
                    std::optional<railway::RailPoint> ring;
                    if (magnet) {
                        ring = magnet->geometry.point;
                    }
                    startPlacementPulse(placed, ring, true);
                }
            }
        }
        if (!applyPointerGesture(controls, actions, viewport)) {
            return false;
        }
        if (actions.cancel) {
            // Échap annule d'abord le glissement ou le rectangle en cours.
            if (gesture_ == PointerGesture::Move || gesture_ == PointerGesture::Box) {
                abortPointerGesture();
                gesture_ = PointerGesture::Ignored;
            } else if (editor_.pasting()) {
                // Échap repose d'abord le fantôme du collage ; la sélection reste.
                editor_.cancelPaste();
            } else {
                selected_.reset();
                editor_.cancel();
            }
        }
        return true;
    }

    /**
     * @brief Donne la clé du message bref qui explique un refus de la commande pont ou viaduc.
     * @param error Motif du refus ou de l'inéligibilité.
     * @return Clé de traduction stable.
     */
    [[nodiscard]] static std::string_view bridgeMessageKey(railway::BridgeError error) noexcept {
        switch (error) {
        case railway::BridgeError::TooLow:
            return "ui.bridge.too_low";
        case railway::BridgeError::Sloped:
            return "ui.bridge.sloped";
        case railway::BridgeError::PierConflict:
            return "ui.bridge.pier_blocked";
        case railway::BridgeError::SupportConflict:
            return "ui.bridge.support_blocked";
        case railway::BridgeError::Clearance:
            return "ui.bridge.clearance";
        case railway::BridgeError::EmptySelection:
        case railway::BridgeError::UnsupportedPiece:
            break;
        }
        return "ui.bridge.unsupported";
    }

    /**
     * @brief Applique la commande pont ou viaduc à la sélection.
     *
     * Accepté : les rails changés rebondissent (un seul anneau) ; les rails ignorés tremblent
     * dans une lueur rose terre avec un message bref. Refusé : les rails concernés tremblent et
     * le message explique pourquoi.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void applyBridgeCommand() {
        const auto toggled = editor_.toggleBridge();
        if (!toggled) {
            auto shaken = editor_.bridgeCandidates();
            if (shaken.empty()) {
                shaken.assign(editor_.selection().begin(), editor_.selection().end());
            }
            for (const auto id : shaken) {
                startShake(id);
            }
            showToast(bridgeMessageKey(toggled.error()));
            return;
        }
        bool first = true;
        for (const auto id : toggled->changed) {
            startPlacementPulse(id, std::nullopt, first);
            first = false;
        }
        if (!toggled->skipped.empty()) {
            for (const auto id : toggled->skipped) {
                startShake(id);
            }
            showToast("ui.bridge.skipped");
        }
    }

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
                                const platform::InputActions &actions, core::Viewport viewport) {
        if ((controls.copy || actions.copy) && editor_.copySelection()) {
            startWink();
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
        if (gesture_ != PointerGesture::None) {
            return;
        }
        auto ground =
            controls.consumed ? std::nullopt : camera_.pickGround(actions.pointer, viewport);
        const bool fromInterface = !ground.has_value();
        if (fromInterface) {
            ground = camera_.pickGround({viewport.width * 0.5, viewport.height * 0.5}, viewport);
        }
        const railway::RailPoint start =
            ground ? railway::RailPoint{ground->x, ground->z} : railway::RailPoint{};
        if (editor_.beginPaste(start)) {
            startLift(start);
            // Lancé depuis la barre, le fantôme apparaît au centre de la vue puis rejoint le
            // pointeur en glissant dès qu'il revient sur le plateau.
            liftGlide_ = fromInterface;
        }
    }

    /**
     * @brief Pose une copie du fantôme : rebonds et anneau, ou secousse douce en cas de refus.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void finishPaste() {
        const auto snap = editor_.moveSnap();
        if (!editor_.commitPaste()) {
            ghostShake_ = 0.0;
            return;
        }
        const std::vector<core::InstanceId> placed(editor_.selection().begin(),
                                                   editor_.selection().end());
        std::optional<railway::RailPoint> ring;
        if (snap) {
            ring = snap->target.geometry.point;
        } else {
            ring = liftCenter_;
        }
        bool first = true;
        for (const auto id : placed) {
            startPlacementPulse(id, ring, first);
            first = false;
        }
        // Le fantôme, resté en main, se reprend un instant au ras du sol puis se soulève à
        // nouveau : on voit le tampon se poser et se relever.
        liftHeight_ = {0.0, 0.0};
        liftScale_ = {1.0, 0.0};
    }

    /**
     * @brief Démarre le clin d'œil des pièces qui viennent d'être copiées.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void startWink() {
        winkRails_.assign(editor_.selection().begin(), editor_.selection().end());
        winkTimer_ = 0.0;
    }

    /**
     * @brief Fait avancer le clin d'œil de copie : deux éclats miel rapides puis repos.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateWinks(double seconds) {
        winks_.clear();
        if (!winkTimer_) {
            return;
        }
        if (std::isfinite(seconds) && seconds > 0.0) {
            *winkTimer_ += std::min(seconds, ui::kMaxAnimationStep);
        }
        const double progress = *winkTimer_ / ui::theme::kWinkSeconds;
        if (progress >= 1.0) {
            winkTimer_.reset();
            winkRails_.clear();
            return;
        }
        const double wave = std::sin(std::numbers::pi * ui::theme::kWinkFlashes * progress);
        const double amount = wave * wave;
        for (const auto id : winkRails_) {
            const auto *rail = editor_.railList().find(id);
            if (rail == nullptr) {
                continue;
            }
            const auto center = railCenter(*rail);
            winks_.push_back({id, amount, center.x, center.z});
        }
    }

    /**
     * @brief Énumère les pièces qui portent la locomotive et ne peuvent pas être soulevées.
     * @param none Aucun paramètre.
     * @return Identifiants sans doublon, vide sans locomotive.
     */
    [[nodiscard]] std::vector<core::InstanceId> lockedRails() const {
        const auto &train = simulation_.train();
        if (!train) {
            return {};
        }
        return train->occupiedRails(editor_.catalog(), editor_.railList(), editor_.network(),
                                    &simulation_.turnouts());
    }

    /**
     * @brief Indique si un clic peut commander un levier : rien en main, aucun outil actif.
     * @param none Aucun paramètre.
     * @return Vrai sans pièce de la palette, collage, déplacement ni geste de glissement.
     */
    [[nodiscard]] bool leverCommandAvailable() const noexcept {
        return !editor_.activePiece() && !editor_.pasting() && !editor_.moving() &&
               gesture_ != PointerGesture::Move && gesture_ != PointerGesture::Box;
    }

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
                                                             core::Viewport viewport) const {
        const auto ray = camera_.pickRay(pointer, viewport);
        if (!ray) {
            return std::nullopt;
        }
        double radius = railway::kTurnoutLeverPickRadius;
        const auto aside =
            camera_.pickGround({pointer.x + ui::theme::kLeverMinPickPixels, pointer.y}, viewport);
        if (aside) {
            radius =
                std::max(radius, std::hypot(aside->x - ray->origin.x, aside->z - ray->origin.z));
        }
        return railway::turnoutLeverAlong(editor_.catalog(), editor_.railList(), *ray, radius);
    }

    /**
     * @brief Bascule l'aiguillage dont le levier est sous le pointeur.
     *
     * Un refus (train sur l'aiguillage ou lames encore en mouvement) fait trembler le levier
     * dans une lueur rose terre ; sous un train, un message bref explique pourquoi.
     * @param pointer Position du pointeur, en pixels logiques.
     * @param viewport Dimensions de la surface.
     * @return Vrai si un levier était visé (le clic est alors consommé, accepté ou non).
     */
    bool toggleLeverAt(core::Vec2 pointer, core::Viewport viewport) {
        const auto lever = leverUnder(pointer, viewport);
        if (!lever) {
            // Boîtier de guirlande d'un décor : le clic change l'effet au lieu de sélectionner.
            const auto ray = camera_.pickRay(pointer, viewport);
            const auto decor =
                ray ? railway::decorSwitchAlong(editor_.catalog(), editor_.railList(), *ray,
                                                railway::kDecorSwitchPickRadius)
                    : std::nullopt;
            if (!decor) {
                return false;
            }
            cycleGarland(*decor);
            return true;
        }
        const auto switched = simulation_.toggleTurnout(*lever, editor_.catalog(),
                                                        editor_.railList(), editor_.network());
        if (!switched) {
            auto &cue = leverCue(*lever);
            cue.refusal = 0.0;
            cue.shake = !simulation_.turnouts().moving(*lever);
            if (switched.error() == railway::TurnoutSwitchError::Occupied) {
                showToast("ui.turnout.occupied");
            }
        }
        return true;
    }

    /**
     * @brief Retourne les repères du levier d'un aiguillage, créés au besoin.
     * @param rail Aiguillage concerné.
     * @return Référence valable jusqu'à la prochaine modification de leverCues_.
     */
    LeverCue &leverCue(core::InstanceId rail) {
        const auto found = std::ranges::find(leverCues_, rail, &LeverCue::rail);
        if (found != leverCues_.end()) {
            return *found;
        }
        return leverCues_.emplace_back(LeverCue{rail, 0.0, std::nullopt, false});
    }

    /**
     * @brief Fait avancer le survol et les refus des leviers, puis prépare la vue des aiguillages.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateLeverCues(double seconds) {
        const double elapsed = std::isfinite(seconds) && seconds > 0.0
                                   ? std::min(seconds, ui::kMaxAnimationStep)
                                   : 0.0;
        if (hoveredLever_) {
            static_cast<void>(leverCue(*hoveredLever_));
        }
        for (auto &cue : leverCues_) {
            const double target = hoveredLever_ && *hoveredLever_ == cue.rail ? 1.0 : 0.0;
            const double step = elapsed / ui::theme::kLeverHoverSeconds;
            cue.hover = target > cue.hover ? std::min(target, cue.hover + step)
                                           : std::max(target, cue.hover - step);
            if (cue.refusal) {
                *cue.refusal += elapsed;
                if (*cue.refusal >= ui::theme::kLeverRefusalSeconds) {
                    cue.refusal.reset();
                }
            }
        }
        std::erase_if(leverCues_, [this](const LeverCue &cue) {
            const bool hovered = hoveredLever_ && *hoveredLever_ == cue.rail;
            return (cue.hover <= 0.0 && !cue.refusal && !hovered) ||
                   editor_.railList().find(cue.rail) == nullptr;
        });
        turnoutViews_.clear();
        const auto &board = simulation_.turnouts();
        for (const auto &rail : editor_.rails()) {
            const auto piece = std::ranges::find(editor_.catalog().pieces, rail.type.value,
                                                 &railway::CatalogPiece::id);
            if (piece == editor_.catalog().pieces.end()) {
                continue;
            }
            const auto lever = railway::turnoutLeverPoint(*piece, rail.pose);
            if (!lever) {
                continue;
            }
            rendering::TurnoutView view{rail.id,
                                        board.blend(rail.id),
                                        lever->x,
                                        lever->z,
                                        0.0,
                                        0.0,
                                        railway::plateHeight(rail.pose.altitude)};
            const auto cue = std::ranges::find(leverCues_, rail.id, &LeverCue::rail);
            if (cue != leverCues_.end()) {
                view.hover = cue->hover;
                if (cue->refusal) {
                    const double progress = *cue->refusal / ui::theme::kLeverRefusalSeconds;
                    view.refusal = 1.0 - progress;
                    // À-coups du levier vers l'autre position, qui reviennent toujours contre la
                    // butée : le mécanisme « résiste » sans jamais la dépasser.
                    if (cue->shake) {
                        const double wiggle =
                            ui::theme::kLeverWiggleAmount * (1.0 - progress) *
                            std::abs(std::sin(std::numbers::pi * ui::theme::kLeverWiggleCycles *
                                              progress));
                        view.blend = std::clamp(
                            view.blend < 0.5 ? view.blend + wiggle : view.blend - wiggle, 0.0, 1.0);
                    }
                }
            }
            turnoutViews_.push_back(view);
        }
    }

    /**
     * @brief Fait avancer le geste principal en mode sélection : rectangle ou glissement.
     *
     * Un appui sur le plateau sans pièce en main devient, au-delà de kDragThreshold pixels, un
     * glissement s'il a commencé sur une pièce, sinon un rectangle de sélection. Le relâchement
     * pose le groupe ou sélectionne les pièces du rectangle ; un tap reste traité par l'éditeur.
     * @param controls Actions de la barre d'outils, pour savoir si l'appui lui appartient.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking et la projection.
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    bool applyPointerGesture(const ui::ToolbarActions &controls,
                             const platform::InputActions &actions, core::Viewport viewport) {
        // Au toucher, glisser un doigt déplace la caméra : rectangle et glissement sont réservés
        // à la souris tant que l'interface tactile n'a pas de geste dédié.
        if (actions.pressed && !controls.consumed && !editor_.activePiece() && !editor_.pasting() &&
            !actions.touch) {
            gesture_ = PointerGesture::Pending;
            gestureStart_ = actions.pointer;
            gestureAdditive_ = actions.fine;
            // L'appui vise la pièce la plus proche de la caméra le long du rayon, même en hauteur.
            gestureRay_ = camera_.pickRay(actions.pointer, viewport);
            gestureOnRail_ = gestureRay_ && editor_.railAlong(*gestureRay_).has_value();
        }
        if (gesture_ == PointerGesture::Pending && actions.down &&
            std::hypot(actions.pointer.x - gestureStart_.x, actions.pointer.y - gestureStart_.y) >
                kDragThreshold) {
            if (gestureOnRail_ && gestureRay_) {
                const auto locked = lockedRails();
                const auto started = editor_.beginMoveAlong(*gestureRay_, locked);
                if (started) {
                    gesture_ = PointerGesture::Move;
                    startLift();
                } else {
                    gesture_ = PointerGesture::Ignored;
                    for (const auto id : started.error().blocking) {
                        startShake(id);
                    }
                }
            } else {
                gesture_ = PointerGesture::Box;
            }
        }
        if (gesture_ == PointerGesture::Move && actions.down) {
            // Le groupe suit le pointeur dans le plan de la voie saisie : il reste sous le curseur.
            const auto ray = camera_.pickRay(actions.pointer, viewport);
            if (ray) {
                editor_.updateMoveAlong(*ray);
            }
        }
        if (gesture_ == PointerGesture::Box) {
            selectionBox_ = ui::Rect{std::min(gestureStart_.x, actions.pointer.x),
                                     std::min(gestureStart_.y, actions.pointer.y),
                                     std::abs(actions.pointer.x - gestureStart_.x),
                                     std::abs(actions.pointer.y - gestureStart_.y)};
        }
        if (actions.down || gesture_ == PointerGesture::None) {
            return true;
        }
        // Relâchement (ou bouton qui n'est plus enfoncé) : le geste se termine.
        bool coherent = true;
        if (gesture_ == PointerGesture::Move) {
            coherent = finishMove();
        } else if (gesture_ == PointerGesture::Box && selectionBox_) {
            selectInBox(*selectionBox_, viewport);
        }
        gesture_ = PointerGesture::None;
        selectionBox_.reset();
        return coherent;
    }

    /**
     * @brief Sélectionne les pièces dont le centre d'empreinte, projeté à l'écran à la hauteur
     *        de sa voie, est dans un rectangle.
     * @param box Rectangle en pixels logiques.
     * @param viewport Dimensions de la surface.
     * @return Aucun (void).
     */
    void selectInBox(const ui::Rect &box, core::Viewport viewport) {
        std::vector<core::InstanceId> inside;
        for (const auto &rail : editor_.rails()) {
            const auto center = railCenter(rail);
            const auto pixel =
                camera_.projectPoint({center.x, railHeight(rail, center), center.z}, viewport);
            if (pixel && pixel->x >= box.x && pixel->x <= box.x + box.width && pixel->y >= box.y &&
                pixel->y <= box.y + box.height) {
                inside.push_back(rail.id);
            }
        }
        editor_.selectRails(inside, gestureAdditive_);
    }

    /**
     * @brief Relâche le groupe soulevé : pose avec rebond ou retour en douceur à l'origine.
     * @param none Aucun paramètre.
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    bool finishMove() {
        const auto snap = editor_.moveSnap();
        const std::vector<railway::PlacedRail> group(editor_.moveGroup().begin(),
                                                     editor_.moveGroup().end());
        const auto outcome = editor_.commitMove(lockedRails());
        if (outcome == editor::MoveOutcome::Broken) {
            return false;
        }
        if (outcome == editor::MoveOutcome::Returned) {
            liftReturning_ = true;
            return true;
        }
        // Posé : le groupe reprend sa place dans la liste et rebondit, avec un seul anneau.
        clearLift();
        std::optional<railway::RailPoint> ring;
        if (snap) {
            ring = snap->target.geometry.point;
        } else if (!group.empty()) {
            railway::RailPoint sum;
            for (const auto &rail : group) {
                const auto center = railCenter(rail);
                sum.x += center.x;
                sum.z += center.z;
            }
            const auto count = static_cast<double>(group.size());
            ring = railway::RailPoint{sum.x / count, sum.z / count};
        }
        bool first = true;
        for (const auto &rail : group) {
            startPlacementPulse(rail.id, ring, first);
            first = false;
        }
        return true;
    }

    /**
     * @brief Annule le geste en cours : le groupe soulevé revient en douceur, le rectangle
     *        disparaît.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void abortPointerGesture() noexcept {
        if (gesture_ == PointerGesture::Move && editor_.moving()) {
            editor_.cancelMove();
            liftReturning_ = true;
        }
        gesture_ = PointerGesture::None;
        selectionBox_.reset();
    }

    /**
     * @brief Prépare l'affichage du groupe qui vient d'être soulevé ou pris en main pour un
     *        collage.
     * @param appearAt Position initiale affichée du point saisi ; à défaut, le point saisi
     *        lui-même (déplacement : le groupe part de sa place).
     * @return Aucun (void).
     */
    void startLift(std::optional<railway::RailPoint> appearAt = std::nullopt) {
        liftOrigin_.assign(editor_.moveOrigin().begin(), editor_.moveOrigin().end());
        liftAnchor_ = editor_.moveGrab();
        const auto start = appearAt.value_or(liftAnchor_);
        liftX_ = {start.x, 0.0};
        liftZ_ = {start.z, 0.0};
        liftGhost_ = editor_.pasting();
        ghostShake_.reset();
        ghostShakeOffset_ = {};
        liftAngle_ = {0.0, 0.0};
        liftHeight_ = {0.0, 0.0};
        liftScale_ = {1.0, 0.0};
        liftReturning_ = false;
        liftGlide_ = false;
        liftSnapKey_.clear();
        liftAllowed_ = true;
        railway::RailPoint sum;
        for (const auto &rail : liftOrigin_) {
            const auto center = railCenter(rail);
            sum.x += center.x;
            sum.z += center.z;
        }
        const auto count = static_cast<double>(std::max<std::size_t>(liftOrigin_.size(), 1));
        liftOriginCenter_ = {sum.x / count, sum.z / count};
        // Travées du groupe en main : ses ports d'about sont ceux du groupe seul, rigide.
        liftDecks_ = railway::computeBridgeLayout(editor_.catalog(), liftOrigin_).decks;
    }

    /**
     * @brief Oublie l'affichage du groupe soulevé.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clearLift() noexcept {
        liftOrigin_.clear();
        lifted_.clear();
        liftDecks_.clear();
        liftReturning_ = false;
        liftGlide_ = false;
        liftSnapKey_.clear();
        liftGhost_ = false;
        ghostShake_.reset();
        ghostShakeOffset_ = {};
    }

    /**
     * @brief Tourne un point d'un angle continu, avec la convention de rotateRailPoint.
     * @param point Point relatif au centre de rotation.
     * @param angle Angle horaire en radians.
     * @return Point tourné.
     */
    [[nodiscard]] static railway::RailPoint rotateBy(railway::RailPoint point,
                                                     double angle) noexcept {
        const double c = std::cos(angle);
        const double s = std::sin(angle);
        return {point.x * c - point.z * s, point.x * s + point.z * c};
    }

    /**
     * @brief Construit la clé d'aimantation du groupe soulevé : ports raccordés.
     * @param none Aucun paramètre.
     * @return Clé vide en pose libre ; change dès que la paire aimantée change.
     */
    [[nodiscard]] std::string liftSnapKey() const {
        const auto snap = editor_.moveSnap();
        if (!snap) {
            return {};
        }
        return std::to_string(snap->groupPort.rail.value) + '/' + snap->groupPort.port + '>' +
               std::to_string(snap->target.reference.rail.value) + '/' +
               snap->target.reference.port + '/' + std::to_string(editor_.moveRotation());
    }

    /**
     * @brief Anime le groupe soulevé : suivi du pointeur, glissement à l'aimantation, rotation
     *        par ressort, soulèvement, puis retour en douceur à l'origine après un refus.
     *
     * Le groupe affiché est l'image rigide des poses d'origine par une rotation d'angle
     * liftAngle_ autour du point saisi, amené en (liftX_, liftZ_).
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateLiftMotion(double seconds) {
        constexpr double kSettleTolerance{0.01};
        constexpr double kFullTurn = 2.0 * std::numbers::pi;
        if (liftOrigin_.empty()) {
            return;
        }
        double targetX = liftAnchor_.x;
        double targetZ = liftAnchor_.z;
        double targetAngle = 0.0;
        double targetHeight = 0.0;
        double targetScale = 1.0;
        const auto group = editor_.moveGroup();
        const bool holding = editor_.moving() || editor_.pasting();
        if (holding && liftGhost_ == editor_.pasting() && group.size() == liftOrigin_.size()) {
            const auto &origin = liftOrigin_.front();
            const auto &current = group.front();
            const unsigned steps =
                (current.pose.heading + railway::kHeadingCount - origin.pose.heading) %
                railway::kHeadingCount;
            targetAngle = steps * kFullTurn / railway::kHeadingCount;
            const railway::RailPoint originPivot{
                static_cast<double>(origin.pose.x) / railway::kPoseScale,
                static_cast<double>(origin.pose.z) / railway::kPoseScale};
            const auto offset = rotateBy(
                {liftAnchor_.x - originPivot.x, liftAnchor_.z - originPivot.z}, targetAngle);
            targetX = static_cast<double>(current.pose.x) / railway::kPoseScale + offset.x;
            targetZ = static_cast<double>(current.pose.z) / railway::kPoseScale + offset.z;
            targetHeight = ui::theme::kLiftHeight;
            targetScale = ui::theme::kLiftScale;
            liftAllowed_ = editor_.moveAllowed();
            // Une nouvelle aimantation fait glisser le groupe ; en pose libre il suit le pointeur.
            const auto key = liftSnapKey();
            if (key != liftSnapKey_) {
                liftGlide_ = !key.empty();
                if (liftGlide_) {
                    liftScale_.value = ui::theme::kLiftScale * ui::theme::kMagnetBounceScale;
                }
                liftSnapKey_ = key;
            }
        } else if (liftReturning_) {
            liftGlide_ = true;
            liftAllowed_ = true;
        } else {
            clearLift();
            return;
        }
        // L'angle visé est ramené au tour le plus proche : rotation par le plus court chemin.
        targetAngle += kFullTurn * std::round((liftAngle_.value - targetAngle) / kFullTurn);
        // Le retour à l'origine est amorti sans rebond : la pièce se repose en douceur.
        const double damping =
            liftReturning_ ? ui::theme::kReturnSpringDamping : ui::theme::kSpringDamping;
        ui::advanceSpring(liftAngle_, targetAngle, ui::theme::kSpringStiffness, damping, seconds);
        ui::advanceSpring(liftHeight_, targetHeight, ui::theme::kSpringStiffness, damping, seconds);
        ui::advanceSpring(liftScale_, targetScale, ui::theme::kSpringStiffness, damping, seconds);
        if (liftGlide_) {
            ui::advanceSpring(liftX_, targetX, ui::theme::kSpringStiffness, damping, seconds);
            ui::advanceSpring(liftZ_, targetZ, ui::theme::kSpringStiffness, damping, seconds);
            const bool settled = ui::isSpringSettled(liftX_, targetX, kSettleTolerance) &&
                                 ui::isSpringSettled(liftZ_, targetZ, kSettleTolerance);
            if (settled && !liftReturning_) {
                liftGlide_ = false;
            }
        } else {
            liftX_ = {targetX, 0.0};
            liftZ_ = {targetZ, 0.0};
        }
        if (liftReturning_ && ui::isSpringSettled(liftX_, targetX, kSettleTolerance) &&
            ui::isSpringSettled(liftZ_, targetZ, kSettleTolerance) &&
            ui::isSpringSettled(liftAngle_, targetAngle, kSettleTolerance) &&
            ui::isSpringSettled(liftHeight_, 0.0, kSettleTolerance * 0.5)) {
            clearLift();
            return;
        }
        lifted_.clear();
        // La secousse d'un collage refusé décale tout le fantôme, sans toucher à son suivi.
        const double shiftX = liftX_.value + ghostShakeOffset_.x;
        const double shiftZ = liftZ_.value + ghostShakeOffset_.z;
        for (const auto &rail : liftOrigin_) {
            const railway::RailPoint pivot{static_cast<double>(rail.pose.x) / railway::kPoseScale,
                                           static_cast<double>(rail.pose.z) / railway::kPoseScale};
            const auto turned =
                rotateBy({pivot.x - liftAnchor_.x, pivot.z - liftAnchor_.z}, liftAngle_.value);
            lifted_.push_back(
                {rail, shiftX + turned.x, shiftZ + turned.z,
                 rail.pose.heading * kFullTurn / railway::kHeadingCount + liftAngle_.value});
        }
        const auto center =
            rotateBy({liftOriginCenter_.x - liftAnchor_.x, liftOriginCenter_.z - liftAnchor_.z},
                     liftAngle_.value);
        liftCenter_ = {shiftX + center.x, shiftZ + center.z};
    }

    /**
     * @brief Démarre la petite secousse d'une pièce qui refuse d'être soulevée.
     * @param rail Instance à secouer.
     * @return Aucun (void).
     */
    void startShake(core::InstanceId rail) {
        const auto found = std::ranges::find(shakeTimers_, rail, &ShakeTimer::rail);
        if (found != shakeTimers_.end()) {
            found->elapsed = 0.0;
            return;
        }
        shakeTimers_.push_back({rail, 0.0});
    }

    /**
     * @brief Fait avancer les secousses : oscillation latérale amortie dans l'axe de l'écran.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateShakes(double seconds) {
        if (std::isfinite(seconds) && seconds > 0.0) {
            for (auto &timer : shakeTimers_) {
                timer.elapsed += std::min(seconds, ui::kMaxAnimationStep);
            }
        }
        std::erase_if(shakeTimers_, [](const ShakeTimer &timer) {
            return timer.elapsed >= ui::theme::kShakeSeconds;
        });
        shakes_.clear();
        const auto right = camera_.screenRight();
        const auto offsetAt = [](double elapsed) {
            const double progress = elapsed / ui::theme::kShakeSeconds;
            return ui::theme::kShakeAmplitude * (1.0 - progress) *
                   std::sin(2.0 * std::numbers::pi * ui::theme::kShakeCycles * progress);
        };
        for (const auto &timer : shakeTimers_) {
            const double offset = offsetAt(timer.elapsed);
            const double glow = 1.0 - timer.elapsed / ui::theme::kShakeSeconds;
            shakes_.push_back({timer.rail, right.x * offset, right.z * offset, glow * glow});
        }
        ghostShakeOffset_ = {};
        if (ghostShake_) {
            if (std::isfinite(seconds) && seconds > 0.0) {
                *ghostShake_ += std::min(seconds, ui::kMaxAnimationStep);
            }
            if (*ghostShake_ >= ui::theme::kShakeSeconds) {
                ghostShake_.reset();
            } else {
                const double offset = offsetAt(*ghostShake_);
                ghostShakeOffset_ = {right.x * offset, right.z * offset};
            }
        }
    }

    /**
     * @brief Fait suivre à l'angle affiché de l'aperçu le cap de sa pose, par un ressort.
     *
     * La cible est ramenée au tour le plus proche de l'angle affiché, pour que l'aperçu tourne
     * toujours par le plus court chemin ; un nouvel aperçu apparaît directement à son cap.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updatePreviewAngle(double seconds) {
        const auto &preview = editor_.preview();
        if (!preview) {
            previewAngleValid_ = false;
            return;
        }
        constexpr double kFullTurn = 2.0 * std::numbers::pi;
        double target = preview->pose.heading * kFullTurn / railway::kHeadingCount;
        if (!previewAngleValid_) {
            previewAngle_ = {target, 0.0};
            previewAngleValid_ = true;
            return;
        }
        target += kFullTurn * std::round((previewAngle_.value - target) / kFullTurn);
        ui::advanceSpring(previewAngle_, target, ui::theme::kSpringStiffness,
                          ui::theme::kSpringDamping, seconds);
    }

    /**
     * @brief Calcule le centre de l'empreinte d'une pièce posée selon le catalogue courant.
     * @param rail Instance ou aperçu dont le type figure dans le catalogue.
     * @return Centre X/Z en unités du monde ; le pivot si le type est inconnu.
     */
    [[nodiscard]] railway::RailPoint railCenter(const railway::PlacedRail &rail) const {
        const auto &pieces = editor_.catalog().pieces;
        const auto found = std::ranges::find(pieces, rail.type.value, &railway::CatalogPiece::id);
        if (found == pieces.end()) {
            return {static_cast<double>(rail.pose.x) / railway::kPoseScale,
                    static_cast<double>(rail.pose.z) / railway::kPoseScale};
        }
        return railway::footprintCenter(*found, rail.pose);
    }

    /**
     * @brief Calcule la hauteur de la voie d'une pièce posée à l'aplomb d'un point.
     * @param rail Instance dont le type figure dans le catalogue.
     * @param point Point X/Z en unités du monde.
     * @return Hauteur Y en unités du monde ; celle de l'altitude de la pose si le type est
     *         inconnu.
     */
    [[nodiscard]] double railHeight(const railway::PlacedRail &rail,
                                    railway::RailPoint point) const {
        const auto &pieces = editor_.catalog().pieces;
        const auto found = std::ranges::find(pieces, rail.type.value, &railway::CatalogPiece::id);
        if (found == pieces.end()) {
            return railway::plateHeight(static_cast<double>(rail.pose.altitude));
        }
        return railway::trackHeightAt(*found, rail.pose, point);
    }

    /**
     * @brief Construit la clé d'aimantation de l'aperçu : port visé et variante affichée.
     * @param none Aucun paramètre.
     * @return Clé vide en pose libre ; change dès que le port ou la variante change.
     */
    [[nodiscard]] std::string magnetKey() const {
        const auto port = editor_.magnetPort();
        if (!port) {
            return {};
        }
        return std::to_string(port->reference.rail.value) + '/' + port->reference.port + '/' +
               std::to_string(editor_.magnetVariant());
    }

    /**
     * @brief Anime la position et l'échelle de l'aperçu et prépare les ports à signaler.
     *
     * En pose libre, l'aperçu suit exactement le pointeur. Lorsqu'il s'aimante ou change de
     * variante, il glisse par ressort vers sa nouvelle pose avec un léger rebond d'échelle ;
     * le glissement s'arrête dès que le ressort est au repos.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updatePreviewMotion(double seconds) {
        constexpr double kSettleTolerance{0.01};
        if (std::isfinite(seconds) && seconds > 0.0) {
            animationSeconds_ += std::min(seconds, ui::kMaxAnimationStep);
        }
        portHints_.clear();
        std::optional<railway::FreePort> magnet = editor_.magnetPort();
        if (editor_.moving() || editor_.pasting()) {
            const auto snap = editor_.moveSnap();
            magnet = snap ? std::optional<railway::FreePort>{snap->target} : std::nullopt;
        }
        for (const auto &port : editor_.nearbyFreePorts()) {
            const bool aimed = magnet && magnet->reference.rail == port.reference.rail &&
                               magnet->reference.port == port.reference.port;
            portHints_.push_back({port.geometry.point.x, port.geometry.point.z, aimed,
                                  railway::plateHeight(port.geometry.altitude)});
        }
        const auto &preview = editor_.preview();
        const auto key = magnetKey();
        const bool changed = key != previewMagnetKey_;
        previewMagnetKey_ = key;
        if (!preview) {
            previewVisible_ = false;
            previewGlide_ = false;
            previewScale_ = {1.0, 0.0};
            return;
        }
        const double targetX = static_cast<double>(preview->pose.x) / railway::kPoseScale;
        const double targetZ = static_cast<double>(preview->pose.z) / railway::kPoseScale;
        const auto center = railCenter(*preview);
        previewCenterOffset_ = {center.x - targetX, center.z - targetZ};
        // Un aperçu qui vient d'apparaître se place directement, sans glisser depuis l'ancien.
        const bool appeared = !previewVisible_;
        previewVisible_ = true;
        if (appeared || (changed && key.empty())) {
            previewGlide_ = false;
        } else if (changed) {
            previewGlide_ = true;
            previewScale_ = {ui::theme::kMagnetBounceScale, 0.0};
        }
        if (previewGlide_) {
            ui::advanceSpring(previewX_, targetX, ui::theme::kSpringStiffness,
                              ui::theme::kSpringDamping, seconds);
            ui::advanceSpring(previewZ_, targetZ, ui::theme::kSpringStiffness,
                              ui::theme::kSpringDamping, seconds);
            previewGlide_ = !ui::isSpringSettled(previewX_, targetX, kSettleTolerance) ||
                            !ui::isSpringSettled(previewZ_, targetZ, kSettleTolerance);
        }
        if (!previewGlide_) {
            previewX_ = {targetX, 0.0};
            previewZ_ = {targetZ, 0.0};
        }
        ui::advanceSpring(previewScale_, 1.0, ui::theme::kSpringStiffness,
                          ui::theme::kSpringDamping, seconds);
    }

    /**
     * @brief Démarre le rebond et éventuellement l'anneau d'une pièce qui vient d'être posée.
     * @param placed Instance posée ou déplacée.
     * @param ringPoint Centre de l'anneau (port raccordé) ; à défaut, le centre de la pièce.
     * @param showRing Vrai si cette pièce dessine l'anneau du « clac ».
     * @return Aucun (void).
     */
    void startPlacementPulse(core::InstanceId placed, std::optional<railway::RailPoint> ringPoint,
                             bool showRing) {
        constexpr std::size_t kMaxPulses{64};
        const auto rails = editor_.rails();
        const auto rail = std::ranges::find(rails, placed, &railway::PlacedRail::id);
        if (rail == rails.end()) {
            return;
        }
        const auto center = railCenter(*rail);
        const auto ring = ringPoint.value_or(center);
        if (pulses_.size() >= kMaxPulses) {
            pulses_.erase(pulses_.begin());
        }
        pulses_.push_back({placed, ui::theme::kPlaceBounceScale, center.x, center.z, ring.x, ring.z,
                           0.0, showRing, railway::plateHeight(rail->pose.altitude)});
    }

    /**
     * @brief Fait avancer les rebonds de pose et retire ceux qui sont terminés.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updatePlacementPulses(double seconds) {
        if (!std::isfinite(seconds) || seconds <= 0.0) {
            return;
        }
        const double step =
            std::min(seconds, ui::kMaxAnimationStep) / ui::theme::kPlaceBounceSeconds;
        for (auto &pulse : pulses_) {
            pulse.progress = std::min(1.0, pulse.progress + step);
            // easeOutBack dépasse 1 puis y revient : l'échelle part de kPlaceBounceScale, passe
            // brièvement sous 1 puis se pose à 1, comme une pièce qui s'enclenche.
            const double overshoot = 1.0 - ui::easeOutBack(pulse.progress);
            pulse.scale = 1.0 + (ui::theme::kPlaceBounceScale - 1.0) * overshoot;
        }
        std::erase_if(pulses_,
                      [](const rendering::PlacementPulse &pulse) { return pulse.progress >= 1.0; });
    }

    /**
     * @brief Transmet au renderer l'état en lecture seule de l'image courante.
     * @param interpolation Fraction de pas restante, dans [0, 1[.
     * @return Aucun (void).
     */
    void draw(double interpolation) {
        updateTrainView();
        updateBulbViews();
        updateDayClock();
        updateWeather();
        updateTraffic();
        updateSnowTracks();
        updateSupportViews();
        const auto &view = toolbar_.view();
        updateTooltipText(view);
        const ui::OptionsMenuView *options = nullptr;
        if (options_.isVisible()) {
            options = &options_.view();
            ui::composeOptionsMenuText(*options, catalogs_, keyGlyphs_, optionsText_);
        }
        renderer_.draw({scene_,
                        world::FlatBoard::kHalfExtent,
                        editor_.rails(),
                        editor_.preview(),
                        editor_.previewAllowed(),
                        editor_.selection(),
                        camera_.view(),
                        view,
                        editor::kPalettePieces,
                        paletteBadges(),
                        tooltipText_,
                        selected_,
                        simulation_.ticks(),
                        interpolation,
                        std::span<const core::VehicleInstance>(vehicles_.data(), vehicleCount_),
                        previewAngle_.value,
                        previewX_.value,
                        previewZ_.value,
                        previewScale_.value,
                        previewCenterOffset_.x,
                        previewCenterOffset_.z,
                        portHints_,
                        pulses_,
                        animationSeconds_,
                        lifted_,
                        liftHeight_.value,
                        liftScale_.value,
                        liftCenter_.x,
                        liftCenter_.z,
                        liftAllowed_,
                        liftGhost_,
                        winks_,
                        shakes_,
                        selectionBox_,
                        options,
                        options != nullptr ? &optionsText_ : nullptr,
                        toastKey_.empty() ? std::string_view{} : catalogs_.text(toastKey_),
                        toastAlpha(),
                        speedometer_.view().alpha > 0.0 ? &speedometer_.view() : nullptr,
                        speedText_,
                        catalogs_.text(ui::kSpeedUnitKey),
                        catalogs_.text(ui::kReverseLabelKey),
                        turnoutViews_,
                        supportsInView_ ? std::span<const railway::SupportSite>(visibleSupports_)
                                        : editor_.supports(),
                        previewSupports_,
                        settings_.structureStyle,
                        supportsInView_
                            ? std::span<const railway::BridgeDeck>(visibleDecks_)
                            : std::span<const railway::BridgeDeck>(editor_.bridges().decks),
                        supportsInView_
                            ? std::span<const railway::BridgeAbutment>(visibleAbutments_)
                            : std::span<const railway::BridgeAbutment>(editor_.bridges().abutments),
                        liftDecks_,
                        bridgeHints_,
                        bulbViews_,
                        barrierViews_,
                        carViews_,
                        frameAmbience(),
                        options_.isVisible() ? nullptr : &skyClock_,
                        lampViews_,
                        contemplating_,
                        contemplating_ ? static_cast<float>(director_.veil()) : 0.0F,
                        static_cast<float>(weather_.state().rain),
                        static_cast<float>(weather_.state().snow),
                        static_cast<float>(weather_.state().windX),
                        static_cast<float>(weather_.state().windZ),
                        &snowTracks_,
                        snowTrackRows_,
                        snowTracks_.hasTracks() && weather_.state().snowCover > 0.0});
    }

    /**
     * @brief Prépare les supports à dessiner : ceux du circuit sans le groupe soulevé, et ceux
     *        de l'aperçu de pose dans le repère de sa pièce.
     *
     * Un groupe déplacé ne porte plus ses raccords : les supports dont tous les ports lui
     * appartiennent sont masqués tant qu'il est en main (un support partagé avec une pièce
     * immobile reste). Les supports du groupe en main ne sont pas dessinés. L'aperçu reçoit un
     * support sous chacun de ses ports en hauteur, sauf là où un support ou une pile existe
     * déjà. Les travées, extrémités et piles des rails pontés soulevés sont masquées de même ;
     * le survol de la tuile Pont / viaduc surligne les rails que la commande changerait.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateSupportViews() {
        const auto supports = editor_.supports();
        const auto &bridges = editor_.bridges();
        const auto rails = editor_.rails();
        supportsInView_ = !lifted_.empty() && !liftGhost_;
        visibleSupports_.clear();
        visibleDecks_.clear();
        visibleAbutments_.clear();
        bridgeHints_.clear();
        const auto &bridgeTile = toolbar_.view().tiles[ui::kBridgeTile];
        if (bridgeTile.hovered && bridgeTile.enabled) {
            bridgeHints_ = editor_.bridgeCandidates();
        }
        const auto liftedId = [this](core::InstanceId id) {
            return std::ranges::any_of(lifted_, [id](const rendering::LiftedRail &lifted) {
                return lifted.rail.id == id;
            });
        };
        if (supportsInView_) {
            for (const auto &deck : bridges.decks) {
                if (!liftedId(deck.id)) {
                    visibleDecks_.push_back(deck);
                }
            }
            for (const auto &abutment : bridges.abutments) {
                if (!liftedId(abutment.id)) {
                    visibleAbutments_.push_back(abutment);
                }
            }
        }
        if (supportsInView_) {
            for (const auto &site : supports) {
                const bool anchored = std::ranges::any_of(site.owners, [this,
                                                                        rails](std::size_t owner) {
                    return owner < rails.size() && std::ranges::none_of(
                                                       lifted_,
                                                       [&](const rendering::LiftedRail &lifted) {
                                                           return lifted.rail.id == rails[owner].id;
                                                       });
                });
                if (anchored) {
                    visibleSupports_.push_back(site);
                }
            }
        }
        previewSupports_.clear();
        const auto &preview = editor_.preview();
        if (!preview) {
            return;
        }
        const auto &pieces = editor_.catalog().pieces;
        const auto piece =
            std::ranges::find(pieces, preview->type.value, &railway::CatalogPiece::id);
        if (piece == pieces.end()) {
            return;
        }
        for (const auto &port : piece->ports) {
            const auto placed = railway::positionPort(port.geometry, preview->pose);
            if (!placed || placed->altitude <= 0) {
                continue;
            }
            const bool existing =
                std::ranges::any_of(supports,
                                    [&placed](const railway::SupportSite &site) {
                                        return site.height == placed->altitude &&
                                               std::hypot(site.point.x - placed->point.x,
                                                          site.point.z - placed->point.z) <=
                                                   railway::kJoinTolerance;
                                    }) ||
                std::ranges::any_of(bridges.abutments,
                                    [&placed](const railway::BridgeAbutment &abutment) {
                                        return abutment.altitude == placed->altitude &&
                                               std::hypot(abutment.point.x - placed->point.x,
                                                          abutment.point.z - placed->point.z) <=
                                                   railway::kJoinTolerance;
                                    });
            if (!existing) {
                previewSupports_.push_back(
                    {port.geometry.point, placed->altitude, port.geometry.heading, {}, {}, {}});
            }
        }
    }

    /**
     * @brief Traduit les étiquettes de rayon des pièces groupées (R40, R56…).
     * @param none Aucun paramètre.
     * @return Une étiquette par pièce de la palette, vide pour une pièce seule sur sa tuile ;
     *         les vues pointent dans les catalogues de la session.
     */
    [[nodiscard]] std::array<std::string_view, ui::kPaletteSize> paletteBadges() const {
        std::array<std::string_view, ui::kPaletteSize> badges{};
        for (std::size_t index = 0; index < badges.size(); ++index) {
            if (!kPaletteBadgeKeys[index].empty()) {
                badges[index] = catalogs_.text(kPaletteBadgeKeys[index]);
            }
        }
        return badges;
    }

    /**
     * @brief Compose le texte de l'info-bulle : les commandes affichent leur touche courante.
     * @param view Vue de la barre calculée pour cette image.
     * @return Aucun (void).
     */
    void updateTooltipText(const ui::ToolbarView &view) {
        const auto key = tooltipKey(view);
        std::optional<settings::Action> action;
        if (view.tooltipTarget == ui::TooltipTarget::Tile) {
            switch (ui::toolKind(view.tooltipTile)) {
            case ui::ToolKind::Rotate:
                action = settings::Action::Rotate;
                break;
            case ui::ToolKind::Delete:
                action = settings::Action::Remove;
                break;
            case ui::ToolKind::Copy:
                action = settings::Action::Copy;
                break;
            case ui::ToolKind::Paste:
                action = settings::Action::Paste;
                break;
            case ui::ToolKind::Undo:
                action = settings::Action::Undo;
                break;
            case ui::ToolKind::Redo:
                action = settings::Action::Redo;
                break;
            case ui::ToolKind::Bridge:
            case ui::ToolKind::Car:
            case ui::ToolKind::Piece:
                break;
            }
        }
        if (key.empty()) {
            tooltipText_.clear();
        } else if (action) {
            tooltipText_ = settings::formatShortcut(key, settings_.bindings.chords(*action),
                                                    catalogs_, keyGlyphs_);
        } else {
            tooltipText_.assign(catalogs_.text(key));
        }
    }

    /** @brief Distance au-delà de laquelle un appui devient un glissement, en pixels. */
    static constexpr double kDragThreshold{6.0};

    /** @brief Position de pointeur hors de toute surface, donnée au monde sous un menu modal. */
    static constexpr core::Vec2 kNowhere{-1.0e6, -1.0e6};

    /** @brief Renderer non propriétaire. */
    rendering::IRenderer &renderer_;
    /** @brief Plateau jouable normal ou diorama graphique demandé au lancement. */
    rendering::SceneKind scene_{rendering::SceneKind::Board};
    /** @brief Services non graphiques détenus par la session. */
    platform::HostServices services_;
    /** @brief Circuit, catalogue et état d'édition. */
    editor::EditorController editor_;
    /** @brief État logique avancé par pas fixes. */
    simulation::Simulation simulation_;
    /** @brief Horloge et état de vie. */
    FrameLoop loop_;
    /** @brief Normalisation des gestes. */
    platform::InputMapper input_;
    /** @brief Caméra de la scène. */
    rendering::CameraController camera_;
    /** @brief Barre d'outils : capture du pointeur, actions et animations. */
    ui::ToolbarController toolbar_;
    /** @brief Catalogues générés et intégrés au programme. */
    i18n::Catalogs catalogs_{
        {.english = i18n::kEnglish, .french = i18n::kFrench, .pseudo = i18n::kPseudo}};
    /** @brief Point touché au dernier tap (sur la voie visée, sinon au sol), affiché comme
     *         marqueur de picking. */
    std::optional<core::Vec3> selected_;
    /** @brief Pièces de la locomotive à dessiner, valides sur les vehicleCount_ premières. */
    std::array<core::VehicleInstance, simulation::kMaxTrainParts> vehicles_{};
    /** @brief Nombre de pièces valides dans vehicles_, zéro sans locomotive. */
    std::size_t vehicleCount_{};
    /** @brief Attend la fin des gestes maintenus pendant la suspension. */
    bool suppressInput_{};
    /** @brief Angle affiché de l'aperçu (radians) et sa vitesse, animés par ressort. */
    ui::SpringState previewAngle_{};
    /** @brief Vrai si previewAngle_ suit déjà un aperçu visible. */
    bool previewAngleValid_{};
    /** @brief Abscisse affichée du pivot de l'aperçu et sa vitesse, animées par ressort. */
    ui::SpringState previewX_{};
    /** @brief Ordonnée Z affichée du pivot de l'aperçu et sa vitesse, animées par ressort. */
    ui::SpringState previewZ_{};
    /** @brief Échelle affichée de l'aperçu, rebond lors d'une aimantation. */
    ui::SpringState previewScale_{1.0, 0.0};
    /** @brief Écart entre le pivot et le centre de l'empreinte de l'aperçu. */
    railway::RailPoint previewCenterOffset_{};
    /** @brief Vrai tant que l'aperçu glisse vers une pose aimantée. */
    bool previewGlide_{};
    /** @brief Vrai si un aperçu était visible à l'image précédente. */
    bool previewVisible_{};
    /** @brief Clé d'aimantation de l'image précédente (port et variante), vide en pose libre. */
    std::string previewMagnetKey_;
    /** @brief Ports libres signalés à l'image courante. */
    std::vector<rendering::PortHint> portHints_;
    /** @brief Rebonds des pièces récemment posées, du plus ancien au plus récent. */
    std::vector<rendering::PlacementPulse> pulses_;
    /** @brief Temps réel cumulé des animations, en secondes. */
    double animationSeconds_{};
    /** @brief Phase du geste principal en mode sélection. */
    PointerGesture gesture_{PointerGesture::None};
    /** @brief Position écran de l'appui qui a commencé le geste, en pixels logiques. */
    core::Vec2 gestureStart_{};
    /** @brief Rayon de visée de l'appui, absent hors du plateau visible. */
    std::optional<core::Ray> gestureRay_;
    /** @brief Vrai si l'appui a commencé sur une pièce (glissement) plutôt que sur le sol. */
    bool gestureOnRail_{};
    /** @brief Vrai si Maj était maintenu à l'appui : le rectangle ajoute à la sélection. */
    bool gestureAdditive_{};
    /** @brief Rectangle de sélection en cours, en pixels logiques. */
    std::optional<ui::Rect> selectionBox_;
    /** @brief Poses d'origine du groupe affiché soulevé, vide sans groupe. */
    std::vector<railway::PlacedRail> liftOrigin_;
    /** @brief Pièces soulevées à leurs poses animées, transmises au renderer. */
    std::vector<rendering::LiftedRail> lifted_;
    /** @brief Point saisi, centre de la rotation affichée du groupe. */
    railway::RailPoint liftAnchor_{};
    /** @brief Centre d'origine du groupe (moyenne des centres d'empreinte). */
    railway::RailPoint liftOriginCenter_{};
    /** @brief Centre affiché du groupe, centre de sa mise à l'échelle. */
    railway::RailPoint liftCenter_{};
    /** @brief Abscisse affichée du point saisi et sa vitesse. */
    ui::SpringState liftX_{};
    /** @brief Ordonnée Z affichée du point saisi et sa vitesse. */
    ui::SpringState liftZ_{};
    /** @brief Rotation affichée du groupe autour du point saisi (radians) et sa vitesse. */
    ui::SpringState liftAngle_{};
    /** @brief Hauteur affichée du groupe et sa vitesse. */
    ui::SpringState liftHeight_{};
    /** @brief Échelle affichée du groupe et sa vitesse. */
    ui::SpringState liftScale_{1.0, 0.0};
    /** @brief Vrai tant que le groupe revient en douceur à sa place d'origine. */
    bool liftReturning_{};
    /** @brief Vrai tant que le groupe glisse vers une pose aimantée ou d'origine. */
    bool liftGlide_{};
    /** @brief Clé d'aimantation du groupe à l'image précédente, vide en pose libre. */
    std::string liftSnapKey_;
    /** @brief Vrai si le groupe soulevé serait posé au relâchement. */
    bool liftAllowed_{true};
    /** @brief Secousses de refus en cours. */
    std::vector<ShakeTimer> shakeTimers_;
    /** @brief Décalages des pièces secouées à l'image courante. */
    std::vector<rendering::RailShake> shakes_;
    /** @brief Vrai si le groupe affiché en main est le fantôme d'un collage. */
    bool liftGhost_{};
    /** @brief Temps écoulé depuis le début de la secousse du fantôme refusé, ou absence. */
    std::optional<double> ghostShake_;
    /** @brief Décalage courant du fantôme secoué, en unités du monde. */
    railway::RailPoint ghostShakeOffset_{};
    /** @brief Temps écoulé depuis la dernière copie, ou absence sans clin d'œil en cours. */
    std::optional<double> winkTimer_;
    /** @brief Pièces copiées qui font le clin d'œil. */
    std::vector<core::InstanceId> winkRails_;
    /** @brief Clins d'œil de l'image courante, transmis au renderer. */
    std::vector<rendering::RailWink> winks_;
    /** @brief Locale du système (ou de l'override de développement) donnée à init. */
    std::string systemLocale_;
    /** @brief Réglages courants du joueur. */
    settings::Settings settings_{};
    /** @brief Lecture et écriture de settings.json sur le stockage de services_. */
    settings::SettingsStore settingsStore_{nullptr};
    /** @brief Vrai une fois la lecture de settings.json terminée (ou impossible). */
    bool settingsLoaded_{};
    /** @brief Lecture et écriture du circuit enregistré sur le stockage de services_ (P7.A). */
    world::CircuitStore circuitStore_{nullptr};
    /** @brief Enregistrement ou chargement demandé, lancé dès que le stockage est libre. */
    std::optional<ui::CircuitCommand> pendingCircuit_;
    /** @brief Effet de la guirlande de chaque décor, par identifiant ; absent = automatique. */
    std::map<std::uint64_t, world::GarlandMode> garlands_;
    /** @brief Ampoules des guirlandes de l'image, transmises au renderer. */
    std::vector<rendering::BulbView> bulbViews_;
    /** @brief Fermeture des barrières de chaque passage à niveau, de 0 (levée) à 1 (baissée). */
    std::map<std::uint64_t, double> barrierClosure_;
    /** @brief Temps d'animation de la dernière mise à jour des barrières, en secondes. */
    double barrierClock_{};
    /** @brief Lisses des passages à niveau de l'image, transmises au renderer. */
    std::vector<rendering::BarrierView> barrierViews_;
    /** @brief Durée d'animation écoulée depuis l'image précédente, en secondes. */
    double frameSeconds_{};
    /** @brief Heure du monde du cycle jour/nuit (P8.B1), en heures dans [0, 24). */
    double dayHours_{rendering::kDayStartHours};
    /** @brief Météo du monde (P8.B4). */
    world::WeatherController weather_;
    /** @brief Écart latéral des roues au milieu de la voiture, en unités. */
    static constexpr double kWheelSide{0.31};
    /** @brief Demi-largeur d'un sillon de roue dans la neige, en unités. */
    static constexpr double kWheelTrack{0.06};
    /** @brief Traces des roues dans la neige. */
    rendering::SnowTrackMap snowTracks_{world::FlatBoard::kHalfExtent};
    /** @brief Roues arrière de chaque voiture à l'image précédente (x, z gauche puis droite). */
    std::vector<std::optional<std::array<double, 4>>> wheelTrail_;
    /** @brief Temps écoulé depuis le dernier envoi des traces au GPU, en secondes. */
    double trackUploadClock_{};
    /** @brief Lignes des traces à envoyer au GPU pour cette image. */
    rendering::SnowTrackRows snowTrackRows_{};
    /** @brief Heure du monde affichée pour l'image. */
    ui::SkyClockView skyClock_;
    /** @brief Lanternes des lampadaires de l'image (P8.B2). */
    std::vector<rendering::NightLight> lampViews_;
    /** @brief Vrai pendant le mode contemplation (P8.B3). */
    bool contemplating_{};
    /** @brief Réalisateur des plans du mode contemplation. */
    rendering::ContemplationDirector director_;
    /** @brief Pose de la caméra du joueur, retrouvée à la sortie du mode contemplation. */
    rendering::CameraPose savedPose_{};
    /** @brief Temps sans aucune entrée, en secondes. */
    double idleSeconds_{};
    /** @brief Délai pendant lequel le geste d'entrée ne fait pas sortir du mode, en secondes. */
    double contemplationGrace_{};
    /** @brief Position du pointeur à l'image précédente, pour détecter un déplacement. */
    core::Vec2 lastPointer_{};
    /** @brief Circulation des voitures sur les routes (P8.A3). */
    simulation::Traffic traffic_;
    /** @brief Vrai si le mode voitures est actif : un clic ajoute ou retire une voiture. */
    bool carMode_{};
    /** @brief Voitures de l'image, transmises au renderer. */
    std::vector<rendering::CarDraw> carViews_;
    /** @brief Vrai si des réglages modifiés attendent d'être écrits. */
    bool settingsDirty_{};
    /** @brief Réglages de rendu transmis en dernier au renderer, ou absence. */
    std::optional<rendering::RenderSettings> appliedRender_;
    /** @brief Menu Options : ouverture, navigation, capture et animations. */
    ui::OptionsMenuController options_{kOfferPseudoLocale};
    /** @brief Textes traduits du menu, recomposés à chaque image où il est visible. */
    ui::OptionsMenuText optionsText_;
    /** @brief Libellés des touches selon la disposition réelle, fournis par la plateforme. */
    settings::KeyGlyphProvider keyGlyphs_;
    /** @brief Texte de l'info-bulle de l'image courante. */
    std::string tooltipText_;
    /** @brief Compteur de vitesse : aiguille, sens et rebonds. */
    ui::SpeedometerController speedometer_;
    /** @brief Chiffre de vitesse de l'image courante, en km/h « jouet ». */
    std::string speedText_;
    /** @brief Clé de traduction du message bref en cours, vide sans message. */
    std::string_view toastKey_;
    /** @brief Temps d'affichage restant du message bref, en secondes. */
    double toastSeconds_{};
    /** @brief Circuit chargé par init : boucle par défaut ou ovale de recette des aiguillages. */
    railway::DemoLayout demoLayout_{railway::DemoLayout::Crossings};
    /** @brief Aiguillage dont le levier est survolé à cette image, ou absence. */
    std::optional<core::InstanceId> hoveredLever_;
    /** @brief Repères animés (survol, refus) des leviers concernés. */
    std::vector<LeverCue> leverCues_;
    /** @brief Vue des aiguillages de l'image courante, transmise au renderer. */
    std::vector<rendering::TurnoutView> turnoutViews_;
    /** @brief Vrai si visibleSupports_ remplace les supports du circuit (groupe en main). */
    bool supportsInView_{};
    /** @brief Supports du circuit sans ceux du seul groupe soulevé, à l'image courante. */
    std::vector<railway::SupportSite> visibleSupports_;
    /** @brief Supports de l'aperçu, dans le repère de sa pièce, à l'image courante. */
    std::vector<railway::SupportSite> previewSupports_;
    /** @brief Travées du circuit sans celles du groupe soulevé, à l'image courante. */
    std::vector<railway::BridgeDeck> visibleDecks_;
    /** @brief Ports d'about du circuit sans ceux du groupe soulevé, à l'image courante. */
    std::vector<railway::BridgeAbutment> visibleAbutments_;
    /** @brief Travées du groupe en main, calculées sur ce seul groupe (index de liftOrigin_). */
    std::vector<railway::BridgeDeck> liftDecks_;
    /** @brief Rails que la commande pont ou viaduc changerait, pendant le survol de sa tuile. */
    std::vector<core::InstanceId> bridgeHints_;
};

} // namespace tinytracks::app
