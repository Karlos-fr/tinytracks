/**
 * @file game_session.hpp
 * @brief Compose horloge, entrées, caméra, menu et traductions sans API graphique.
 */
#pragma once

#include "app/frame_loop.hpp"
#include "i18n/catalog_data.hpp"
#include "platform/common/host_services.hpp"
#include "railway/catalog_showcase.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "rendering/renderer.hpp"
#include "world/flat_board.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/** @brief Session de démonstration indépendante du lanceur natif ou Web. */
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
        if (scene_ == rendering::SceneKind::Board) {
            camera_.setTargetBounds(world::FlatBoard::kHalfExtent);
            if (services_.resources) {
                const auto source = services_.resources->read("rail_catalog.json");
                if (!source) {
                    shutdown();
                    return false;
                }
                try {
                    railCatalog_ = railway::parseRailCatalog(*source);
                    auto showcase = railway::makeCatalogShowcase(railCatalog_);
                    if (!showcase) {
                        shutdown();
                        return false;
                    }
                    rails_ = std::move(*showcase);
                    if (!refreshNetwork()) {
                        shutdown();
                        return false;
                    }
                } catch (const std::exception &) {
                    shutdown();
                    return false;
                }
            }
        }
        input_.reset();
        menu_.reset();
        selected_.reset();
        ticks_ = 0;
        suppressInput_ = false;
        activePiece_.reset();
        selectedRail_.reset();
        preview_.reset();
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
        ticks_ += static_cast<std::uint64_t>(batch->steps);
        platform::RawInput effective = raw;
        if (suppressInput_) {
            suppressInput_ = raw.touchCount > 0 || raw.primaryDown || raw.panDown || raw.orbitDown;
            effective = {};
            effective.pointer = raw.pointer;
        }
        const auto actions = input_.map(effective);
        const auto layout = ui::makeMenuLayout(viewport);
        const auto controls = menu_.process(layout, actions);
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
        if (controls.piece) {
            activePiece_ = controls.piece;
            selectedRail_.reset();
        }
        if (controls.rotatePiece || actions.rotate) {
            placementHeading_ = (placementHeading_ + 4) % railway::kHeadingCount;
        }
        if ((controls.deletePiece || actions.remove) && selectedRail_) {
            if (rails_.remove(*selectedRail_)) {
                selectedRail_.reset();
                if (!refreshNetwork()) {
                    return false;
                }
            }
        }
        preview_.reset();
        previewAllowed_ = false;
        std::optional<railway::PlacementCandidate> candidate;
        if (activePiece_ && *activePiece_ < kPieceTypes.size() && !controls.consumed) {
            const auto ground = camera_.pickGround(actions.pointer, viewport);
            if (ground && world::FlatBoard::contains(*ground)) {
                const auto desired =
                    railway::makeRailPose({ground->x, ground->z}, 0, placementHeading_);
                if (desired) {
                    preview_ = railway::PlacedRail{
                        {}, core::TypeId{std::string(kPieceTypes[*activePiece_])}, *desired};
                    const auto prepared = railway::preparePlacement(railCatalog_, rails_,
                                                                    preview_->type, preview_->pose);
                    if (prepared) {
                        preview_->pose = prepared->pose;
                        previewAllowed_ = true;
                        candidate = *prepared;
                    }
                }
            }
        }
        if (!controls.consumed) {
            camera_.pan(actions.pan, viewport);
            camera_.orbit(actions.orbit);
            camera_.zoom(actions.zoom);
            if (actions.tap) {
                selected_ = camera_.pickGround(actions.pointer, viewport);
                if (activePiece_) {
                    if (previewAllowed_ && preview_ && candidate) {
                        const auto added = rails_.add(preview_->type, candidate->pose);
                        if (added) {
                            if (refreshNetwork()) {
                                selectedRail_ = *added;
                            } else {
                                if (!rails_.remove(*added)) {
                                    return false;
                                }
                            }
                        }
                    }
                } else if (selected_) {
                    selectedRail_ =
                        railway::findRailAt(railCatalog_, rails_, {selected_->x, selected_->z});
                }
            }
        }
        if (actions.cancel) {
            selected_.reset();
            selectedRail_.reset();
            activePiece_.reset();
            preview_.reset();
        }
        camera_.update(seconds);
        renderer_.draw({scene_,
                        world::FlatBoard::kHalfExtent,
                        rails_.rails(),
                        preview_,
                        previewAllowed_,
                        selectedRail_,
                        camera_.view(),
                        layout,
                        catalogs_.text("ui.menu.title"),
                        catalogs_.text("ui.menu.language"),
                        catalogs_.text("ui.menu.recenter"),
                        catalogs_.text("ui.menu.orbit"),
                        catalogs_.text("ui.menu.zoom"),
                        catalogs_.text("ui.editor.palette"),
                        {catalogs_.text(kPieceTypes[0]), catalogs_.text(kPieceTypes[1]),
                         catalogs_.text(kPieceTypes[2]), catalogs_.text(kPieceTypes[3])},
                        catalogs_.text("ui.editor.rotate"),
                        catalogs_.text("ui.editor.delete"),
                        activePiece_,
                        camera_.zoomFraction(),
                        selected_,
                        ticks_,
                        batch->interpolation});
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
        rails_ = {};
        railCatalog_ = {};
        network_ = {};
        input_.reset();
        menu_.reset();
    }

private:
    /**
     * @brief Reconstruit le graphe simple après une modification de la liste.
     * @param none Aucun paramètre.
     * @return Vrai si tous les ports restent réciproques et exclusifs.
     */
    bool refreshNetwork() {
        auto network = railway::buildRailNetwork(railCatalog_, rails_);
        if (!network) {
            return false;
        }
        network_ = std::move(*network);
        return true;
    }

    /** @brief Ordre stable des quatre références proposées dans la palette. */
    static constexpr std::array<std::string_view, 4> kPieceTypes{
        "rail.straight_2", "rail.curve_r72_45", "rail.turnout_r40_right",
        "rail.turnout_r104_right"};
    /** @brief Renderer non propriétaire. */
    rendering::IRenderer &renderer_;
    /** @brief Plateau jouable normal ou diorama graphique demandé au lancement. */
    rendering::SceneKind scene_{rendering::SceneKind::Board};
    /** @brief Services non graphiques détenus par la session. */
    platform::HostServices services_;
    /** @brief Rails raccordés de présentation avant l'arrivée de l'éditeur P2.C. */
    railway::PlacedRailList rails_;
    /** @brief Catalogue partagé possédé par la session pour valider l'édition. */
    railway::RailCatalog railCatalog_;
    /** @brief Routes internes et connexions externes reconstruites après chaque édition. */
    railway::RailNetwork network_;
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
    /** @brief Sélection de contrôle au sol. */
    std::optional<core::Vec3> selected_;
    /** @brief Type actif dans la palette, ou absence en mode sélection. */
    std::optional<std::size_t> activePiece_;
    /** @brief Rail sélectionné pour suppression. */
    std::optional<core::InstanceId> selectedRail_;
    /** @brief Aperçu courant coloré par le renderer. */
    std::optional<railway::PlacedRail> preview_;
    /** @brief Validité métier de l'aperçu courant. */
    bool previewAllowed_{};
    /** @brief Rotation horaire courante de la palette en pas de 11,25 degrés. */
    unsigned placementHeading_{};
    /** @brief Nombre de pas exécutés, avant introduction de la simulation ferroviaire. */
    std::uint64_t ticks_{};
    /** @brief Attend la fin des gestes maintenus pendant la suspension. */
    bool suppressInput_{};
};

} // namespace tinytracks::app
