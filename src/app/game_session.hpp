/**
 * @file game_session.hpp
 * @brief Orchestre horloge, entrées, caméra, menu, édition et simulation sans API graphique.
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
#include "world/flat_board.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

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
        menu_.reset();
        selected_.reset();
        simulation_.reset();
        vehicleCount_ = 0;
        ensureTrain();
        suppressInput_ = false;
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
            menu_.reset();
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
        const auto layout = ui::makeMenuLayout(viewport);
        const auto controls = menu_.process(layout, actions);
        applyViewControls(controls, actions);
        applyTrainControls(actions);
        if (!applyEditorControls(controls, actions, viewport)) {
            return false;
        }
        camera_.update(seconds);
        draw(layout, batch->interpolation);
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
        menu_.reset();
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
     * @brief Prépare les pièces de matériel roulant et la ligne d'état traduite de l'image.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateTrainView() {
        vehicleCount_ = 0;
        const auto &train = simulation_.train();
        if (train) {
            const auto parts =
                train->vehicleInstances(editor_.catalog(), editor_.railList(), editor_.network());
            if (parts) {
                vehicles_ = *parts;
                vehicleCount_ = vehicles_.size();
            }
        }
        if (!train) {
            trainStatus_ = std::string(catalogs_.text("ui.train.absent"));
            return;
        }
        std::array<char, 32> speed{};
        std::snprintf(speed.data(), speed.size(), "%.1f", train->speed());
        std::string speedText = speed.data();
        if (catalogs_.locale() == i18n::Locale::French) {
            std::ranges::replace(speedText, '.', ',');
        }
        const auto text = catalogs_.format("ui.train.status", {{"speed", speedText}});
        trainStatus_ = text ? *text : std::string(catalogs_.text("ui.train.status"));
    }

    /**
     * @brief Applique la langue et les commandes de caméra issues du menu et du clavier.
     * @param controls Actions produites par le menu pour cette image.
     * @param actions Gestes normalisés de cette image.
     * @return Aucun (void).
     */
    void applyViewControls(const ui::MenuActions &controls, const platform::InputActions &actions) {
        if (controls.toggleLanguage) {
            catalogs_.setLocale(catalogs_.locale() == i18n::Locale::French ? i18n::Locale::English
                                                                           : i18n::Locale::French);
        }
        if (controls.recenter || actions.recenter) {
            camera_.recenter();
        }
        if (controls.orbit) {
            camera_.orbit({-65.0, 0.0});
        }
        if (controls.zoom) {
            camera_.setZoomFraction(*controls.zoom);
        }
    }

    /**
     * @brief Transmet palette, rotation, suppression, aperçu, tap et annulation à l'éditeur.
     * @param controls Actions produites par le menu pour cette image.
     * @param actions Gestes normalisés de cette image.
     * @param viewport Dimensions de la surface, pour le picking du sol.
     * @return Faux si l'éditeur signale un graphe incohérent.
     */
    bool applyEditorControls(const ui::MenuActions &controls, const platform::InputActions &actions,
                             core::Viewport viewport) {
        if (controls.piece) {
            editor_.selectPiece(*controls.piece);
        }
        if (controls.rotatePiece || actions.rotate) {
            editor_.rotate();
        }
        if ((controls.deletePiece || actions.remove) && !editor_.removeSelected()) {
            return false;
        }
        // Un pointeur capturé par le menu ne doit ni prévisualiser ni agir sur le plateau.
        const auto ground =
            controls.consumed ? std::nullopt : camera_.pickGround(actions.pointer, viewport);
        editor_.updatePreview(ground);
        if (!controls.consumed) {
            camera_.pan(actions.pan, viewport);
            camera_.orbit(actions.orbit);
            camera_.zoom(actions.zoom);
            if (actions.tap) {
                // Le point touché est relu après le mouvement de caméra de cette image.
                selected_ = camera_.pickGround(actions.pointer, viewport);
                if (!editor_.tap(selected_)) {
                    return false;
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
     * @brief Transmet au renderer l'état en lecture seule de l'image courante.
     * @param layout Disposition du menu calculée pour cette image.
     * @param interpolation Fraction de pas restante, dans [0, 1[.
     * @return Aucun (void).
     */
    void draw(const ui::MenuLayout &layout, double interpolation) {
        updateTrainView();
        const auto &pieces = editor::kPalettePieces;
        renderer_.draw(
            {scene_,
             world::FlatBoard::kHalfExtent,
             editor_.rails(),
             editor_.preview(),
             editor_.previewAllowed(),
             editor_.selectedRail(),
             camera_.view(),
             layout,
             catalogs_.text("ui.menu.title"),
             catalogs_.text("ui.menu.language"),
             catalogs_.text("ui.menu.recenter"),
             catalogs_.text("ui.menu.orbit"),
             catalogs_.text("ui.menu.zoom"),
             catalogs_.text("ui.editor.palette"),
             {catalogs_.text(pieces[0]), catalogs_.text(pieces[1]), catalogs_.text(pieces[2]),
              catalogs_.text(pieces[3]), catalogs_.text(pieces[4])},
             catalogs_.text("ui.editor.rotate"),
             catalogs_.text("ui.editor.delete"),
             editor_.activePiece(),
             camera_.zoomFraction(),
             selected_,
             simulation_.ticks(),
             interpolation,
             std::span<const core::VehicleInstance>(vehicles_.data(), vehicleCount_),
             trainStatus_,
             catalogs_.text("ui.train.help")});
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
    /** @brief Contrôleur de capture du menu. */
    ui::MenuController menu_;
    /** @brief Catalogues générés et intégrés au programme. */
    i18n::Catalogs catalogs_{
        {.english = i18n::kEnglish, .french = i18n::kFrench, .pseudo = i18n::kPseudo}};
    /** @brief Point du sol touché au dernier tap, affiché comme marqueur de picking. */
    std::optional<core::Vec3> selected_;
    /** @brief Pièces de la locomotive à dessiner, valides sur les vehicleCount_ premières. */
    std::array<core::VehicleInstance, simulation::kTrainPartCount> vehicles_{};
    /** @brief Nombre de pièces valides dans vehicles_, zéro sans locomotive. */
    std::size_t vehicleCount_{};
    /** @brief Ligne d'état traduite de la locomotive, recalculée à chaque image. */
    std::string trainStatus_;
    /** @brief Attend la fin des gestes maintenus pendant la suspension. */
    bool suppressInput_{};
};

} // namespace tinytracks::app
