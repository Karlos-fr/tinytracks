/**
 * @file game_session.hpp
 * @brief Orchestre horloge, entrées, caméra, barre d'outils, édition et simulation, sans GPU.
 */
#pragma once

#include "app/frame_loop.hpp"
#include "core/vehicle_instance.hpp"
#include "editor/editor_controller.hpp"
#include "i18n/catalog_data.hpp"
#include "platform/common/host_services.hpp"
#include "railway/demo_circuit.hpp"
#include "rendering/renderer.hpp"
#include "simulation/simulation.hpp"
#include "ui/theme.hpp"
#include "ui/toolbar.hpp"
#include "ui/tween.hpp"
#include "world/flat_board.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
        catalogs_.setLocale(i18n::resolveLocale(locale));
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
        selected_.reset();
        simulation_.reset();
        vehicleCount_ = 0;
        ensureTrain();
        suppressInput_ = false;
        previewAngleValid_ = false;
        previewMagnetKey_.clear();
        previewGlide_ = false;
        previewVisible_ = false;
        pulses_.clear();
        portHints_.clear();
        animationSeconds_ = 0.0;
        return true;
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
        const auto actions = input_.map(effective);
        const auto controls =
            toolbar_.update({editor_.activePiece(), editor_.selectedRail().has_value()}, actions,
                            viewport, seconds);
        if (actions.recenter) {
            camera_.recenter();
        }
        applyTrainControls(actions);
        if (!applyEditorControls(controls, actions, viewport)) {
            return false;
        }
        camera_.update(seconds);
        updatePreviewAngle(seconds);
        updatePreviewMotion(seconds);
        updatePlacementPulses(seconds);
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
     * @brief Arrête la session sans dépendre de la fermeture du contexte graphique.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void shutdown() noexcept {
        loop_.shutdown();
        services_ = {};
        editor_.clear();
        input_.reset();
        toolbar_.reset();
    }

private:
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
            // Circuit de démonstration : boucle fermée à trois croisements, pour l'essai du train.
            auto showcase = railway::makeDemoCircuit(catalog);
            return showcase && editor_.load(std::move(catalog), std::move(*showcase));
        } catch (const std::exception &) {
            return false;
        }
    }

    /**
     * @brief Pose la locomotive sur le premier rail qui peut la contenir, si elle est absente.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void ensureTrain() {
        if (simulation_.train()) {
            return;
        }
        for (const auto &rail : editor_.rails()) {
            if (simulation_.placeTrain(rail.id, editor_.catalog(), editor_.railList(),
                                       editor_.network())) {
                return;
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
        const auto parts =
            train->vehicleInstances(editor_.catalog(), editor_.railList(), editor_.network());
        if (parts) {
            vehicles_ = *parts;
            vehicleCount_ = vehicles_.size();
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
        if (view.tooltipTarget != ui::TooltipTarget::Tile) {
            return {};
        }
        switch (ui::toolKind(view.tooltipTile)) {
        case ui::ToolKind::Piece:
            return editor::kPalettePieces[view.tooltipTile];
        case ui::ToolKind::Rotate:
            return "ui.toolbar.rotate";
        case ui::ToolKind::Delete:
            return "ui.toolbar.delete";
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
        }
        // Clic droit bref, E ou bouton Tourner : quart de tour ; avec Maj : 22,5 degrés. Sur un
        // aperçu aimanté, ces commandes font défiler les variantes de raccord du port visé.
        const bool secondaryRotate =
            actions.secondaryTap && !controls.consumed && editor_.activePiece().has_value();
        if (controls.rotate || actions.rotate || secondaryRotate) {
            if (actions.fine) {
                editor_.rotateFine();
            } else {
                editor_.rotate();
            }
        }
        if ((controls.remove || actions.remove) && !editor_.removeSelected()) {
            return false;
        }
        // Un pointeur capturé par l'interface ne doit ni prévisualiser ni agir sur le plateau.
        const auto ground =
            controls.consumed ? std::nullopt : camera_.pickGround(actions.pointer, viewport);
        editor_.updatePreview(ground);
        if (!controls.consumed) {
            camera_.pan(actions.pan, viewport);
            camera_.orbit(actions.orbit);
            camera_.zoomAt(actions.zoom, actions.pointer, viewport);
            if (actions.tap) {
                // Le point touché est relu après le mouvement de caméra de cette image.
                selected_ = camera_.pickGround(actions.pointer, viewport);
                const auto magnet = editor_.magnetPort();
                const auto railCount = editor_.rails().size();
                if (!editor_.tap(selected_)) {
                    return false;
                }
                if (editor_.rails().size() > railCount) {
                    startPlacementPulse(magnet);
                }
            }
        }
        if (actions.cancel) {
            selected_.reset();
            editor_.cancel();
        }
        return true;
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
        const auto magnet = editor_.magnetPort();
        for (const auto &port : editor_.nearbyFreePorts()) {
            const bool aimed = magnet && magnet->reference.rail == port.reference.rail &&
                               magnet->reference.port == port.reference.port;
            portHints_.push_back({port.geometry.point.x, port.geometry.point.z, aimed});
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
     * @brief Démarre le rebond et l'anneau de la pièce qui vient d'être posée.
     * @param magnet Port libre visé juste avant la pose, centre de l'anneau s'il existe.
     * @return Aucun (void).
     */
    void startPlacementPulse(const std::optional<railway::FreePort> &magnet) {
        constexpr std::size_t kMaxPulses{8};
        const auto placed = editor_.selectedRail();
        if (!placed) {
            return;
        }
        const auto rails = editor_.rails();
        const auto rail = std::ranges::find(rails, *placed, &railway::PlacedRail::id);
        if (rail == rails.end()) {
            return;
        }
        const auto center = railCenter(*rail);
        const auto ring = magnet ? magnet->geometry.point : center;
        if (pulses_.size() >= kMaxPulses) {
            pulses_.erase(pulses_.begin());
        }
        pulses_.push_back(
            {*placed, ui::theme::kPlaceBounceScale, center.x, center.z, ring.x, ring.z, 0.0});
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
        const auto &view = toolbar_.view();
        const auto key = tooltipKey(view);
        const auto &pieces = editor::kPalettePieces;
        renderer_.draw({scene_,
                        world::FlatBoard::kHalfExtent,
                        editor_.rails(),
                        editor_.preview(),
                        editor_.previewAllowed(),
                        editor_.selectedRail(),
                        camera_.view(),
                        view,
                        {pieces[0], pieces[1], pieces[2], pieces[3], pieces[4]},
                        key.empty() ? std::string_view{} : catalogs_.text(key),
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
                        animationSeconds_});
    }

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
    /** @brief Point du sol touché au dernier tap, affiché comme marqueur de picking. */
    std::optional<core::Vec3> selected_;
    /** @brief Pièces de la locomotive à dessiner, valides sur les vehicleCount_ premières. */
    std::array<core::VehicleInstance, simulation::kTrainPartCount> vehicles_{};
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
};

} // namespace tinytracks::app
