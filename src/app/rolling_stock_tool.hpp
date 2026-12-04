/**
 * @file rolling_stock_tool.hpp
 * @brief Déclare l'outil du matériel roulant : pose d'un véhicule de la barre d'outils avec son
 *        fantôme aimanté à la voie, clic sur un véhicule (train actif, sélection, dételage),
 *        soulèvement d'un convoi et suppression, chaque changement étant annulable.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "core/vehicle_instance.hpp"
#include "editor/editor_controller.hpp"
#include "platform/common/input.hpp"
#include "rendering/camera.hpp"
#include "simulation/simulation.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/** @brief Objets de la session dont l'outil se sert pendant une image. */
struct StockScene {
    /** @brief Éditeur : circuit visé et historique annuler / rétablir. */
    editor::EditorController &editor;
    /** @brief Simulation, propriétaire de la flotte. */
    simulation::Simulation &simulation;
    /** @brief Caméra de l'image, pour viser. */
    const rendering::CameraController &camera;
    /** @brief Dimensions de la surface, en pixels logiques. */
    core::Viewport viewport;
};

/** @brief Bilan de l'outil pour une image. */
struct StockOutcome {
    /**
     * @brief Vrai si le geste du pointeur appartient à l'outil : ni rectangle de sélection, ni
     *        glissement de rails, ni tap de l'éditeur.
     */
    bool claimed{};
    /** @brief Clé du message bref à afficher (refus expliqué), vide sinon. */
    std::string_view toast;
};

/**
 * @brief Outil du matériel roulant, sans Raylib.
 *
 * Avec un véhicule en main (tuile du groupe « Matériel roulant »), un fantôme suit le pointeur,
 * aimanté dans l'axe de la voie visée et orienté selon le sens choisi : Tourner (ou clic droit)
 * le retourne ; appuyer puis glisser le long de la voie l'oriente dans le sens du glissement, le
 * relâchement pose. Le fantôme est sauge si la pose est possible, rose sinon (hors voie, sur un
 * véhicule, à cheval sur une extrémité libre). Sans rien en main, un clic sur un véhicule rend
 * son train actif et le sélectionne (Supprimer le retire) ; un clic sur un véhicule déraillé le
 * remet sur la voie la plus proche (Maj-clic le sélectionne) ; un clic près des tampons de deux
 * véhicules attelés les dételle ; appuyer sur un véhicule puis glisser soulève tout son convoi,
 * reposé au relâchement ou rendu à sa place si la pose est refusée.
 */
class RollingStockTool {
public:
    /** @brief Distance au-delà de laquelle un appui devient un glissement, en pixels. */
    static constexpr double kDragThreshold{6.0};

    /**
     * @brief Oublie l'outil : rien en main, aucun geste, aucune sélection.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Prend en main un véhicule de la barre d'outils ; la sélection est oubliée.
     * @param kind Véhicule à poser.
     * @return Aucun (void).
     */
    void hold(simulation::VehicleKind kind) noexcept;

    /**
     * @brief Repose le véhicule en main, sans toucher à la flotte.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void release() noexcept;

    /**
     * @brief Expose le véhicule en main.
     * @param none Aucun paramètre.
     * @return Véhicule, ou absence.
     */
    [[nodiscard]] std::optional<simulation::VehicleKind> held() const noexcept;

    /**
     * @brief Indique si un convoi est soulevé.
     * @param none Aucun paramètre.
     * @return Vrai entre le début du glissement et le relâchement.
     */
    [[nodiscard]] bool lifting() const noexcept;

    /**
     * @brief Indique si l'outil est en cours : véhicule en main, convoi soulevé ou véhicule
     *        sélectionné ; Échap l'annule alors au lieu d'ouvrir le menu.
     * @param none Aucun paramètre.
     * @return Vrai si un geste ou un choix est en cours.
     */
    [[nodiscard]] bool active() const noexcept;

    /**
     * @brief Retourne le sens de pose du véhicule en main ou du convoi soulevé.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void rotate() noexcept;

    /**
     * @brief Fait vivre l'outil pendant une image : fantôme, appui, glissement, relâchement et
     *        clic sur un véhicule.
     * @param consumed Vrai si l'interface possède le pointeur à cette image.
     * @param actions Gestes normalisés de cette image.
     * @param scene Éditeur, simulation et caméra de l'image.
     * @return Bilan de l'image.
     */
    [[nodiscard]] StockOutcome apply(bool consumed, const platform::InputActions &actions,
                                     const StockScene &scene);

    /**
     * @brief Applique Échap : le convoi soulevé revient à sa place, le véhicule en main est
     *        reposé, puis la sélection est oubliée.
     * @param simulation Simulation qui reprend le convoi soulevé.
     * @return Vrai si Échap a été consommée par l'outil.
     */
    bool cancel(simulation::Simulation &simulation);

    /**
     * @brief Rend à sa place le convoi soulevé, sans toucher au véhicule en main ni à la
     *        sélection (avant Annuler, Rétablir ou un remplacement du circuit).
     * @param simulation Simulation qui reprend le convoi soulevé.
     * @return Vrai si un convoi était soulevé.
     */
    bool abortLift(simulation::Simulation &simulation);

    /**
     * @brief Supprime le véhicule sélectionné (outil Supprimer), comme une étape annulable.
     * @param scene Éditeur, simulation et caméra de l'image.
     * @return Vrai si un véhicule était sélectionné et a été supprimé.
     */
    bool removeSelected(const StockScene &scene);

    /**
     * @brief Expose le véhicule sélectionné.
     * @param none Aucun paramètre.
     * @return Identifiant, nul sans sélection.
     */
    [[nodiscard]] core::InstanceId selected() const noexcept;

    /**
     * @brief Oublie le véhicule sélectionné.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clearSelection() noexcept;

    /**
     * @brief Expose les pièces du fantôme à dessiner.
     * @param none Aucun paramètre.
     * @return Pièces, vides sans véhicule en main ni convoi soulevé.
     */
    [[nodiscard]] std::span<const core::VehicleInstance> ghost() const noexcept;

    /**
     * @brief Indique si le fantôme serait posé.
     * @param none Aucun paramètre.
     * @return Vrai pour un fantôme sauge, faux pour un fantôme rose.
     */
    [[nodiscard]] bool ghostAllowed() const noexcept;

private:
    /** @brief Appui en cours, avant le seuil de glissement ou pendant la pose glissée. */
    struct Press {
        /** @brief Position écran de l'appui, en pixels logiques. */
        core::Vec2 start{};
        /** @brief Point de voie visé à l'appui (pose glissée), absent hors voie. */
        std::optional<simulation::TrackCursor> cursor{};
        /** @brief Point du monde visé à l'appui, à la hauteur de la voie. */
        std::optional<core::Vec3> point{};
        /** @brief Véhicule visé à l'appui, sans rien en main. */
        std::optional<simulation::VehiclePick> pick{};
        /** @brief Véhicule déraillé visé à l'appui (N3.6), sans rien en main ni véhicule visé. */
        std::optional<core::InstanceId> wreck{};
        /** @brief Vrai une fois le seuil de glissement franchi. */
        bool dragging{};
    };

    /** @brief Convoi soulevé, retiré de la flotte jusqu'au relâchement. */
    struct Lift {
        /** @brief Convoi tel qu'il était, rendu si la pose est refusée. */
        simulation::Train train;
        /** @brief Rang qu'il occupait dans la flotte. */
        std::size_t index{};
        /** @brief Rang du véhicule saisi, qui suit le pointeur. */
        std::size_t grabbed{};
        /** @brief Flotte avant le soulèvement, pour l'historique. */
        simulation::Fleet before;
    };

    /**
     * @brief Calcule le fantôme d'un groupe de véhicules sous un rayon.
     * @param group Véhicules de l'avant vers l'arrière.
     * @param grabbed Rang du véhicule placé sous le pointeur.
     * @param ray Rayon de visée, absent hors du plateau.
     * @param scene Éditeur, simulation et caméra de l'image.
     * @param target Point de voie imposé (pose glissée), ou absence pour celui du rayon.
     * @return Aucun (void) ; ghost_, ghostAllowed_ et plan_ sont mis à jour.
     */
    void aim(std::span<const simulation::Vehicle> group, std::size_t grabbed,
             const std::optional<core::Ray> &ray, const StockScene &scene,
             const std::optional<simulation::TrackCursor> &target);

    /**
     * @brief Pose le groupe du fantôme courant, comme une étape annulable.
     * @param group Véhicules de l'avant vers l'arrière.
     * @param scene Éditeur, simulation et caméra de l'image.
     * @param before Flotte avant la pose (soulèvement compris).
     * @return Clé du message de refus, vide si la pose a eu lieu.
     */
    std::string_view commit(std::vector<simulation::Vehicle> group, const StockScene &scene,
                            simulation::Fleet before);

    /**
     * @brief Traite un clic bref sur un véhicule : dételage près des tampons, sinon train actif
     *        et sélection.
     * @param pick Véhicule visé.
     * @param scene Éditeur, simulation et caméra de l'image.
     * @return Aucun (void).
     */
    void click(const simulation::VehiclePick &pick, const StockScene &scene);

    /**
     * @brief Traite un clic bref sur un véhicule déraillé (N3.6) : il est remis sur la voie la
     *        plus proche, comme une étape annulable ; avec Maj, ou faute de voie libre, il est
     *        seulement sélectionné (Supprimer le retire).
     * @param wreck Identifiant du véhicule déraillé.
     * @param selectOnly Vrai pour seulement le sélectionner.
     * @param scene Éditeur, simulation et caméra de l'image.
     * @return Clé du message à afficher, vide si le véhicule est réparé ou sélectionné à dessein.
     */
    std::string_view clickWreck(core::InstanceId wreck, bool selectOnly, const StockScene &scene);

    /** @brief Véhicule en main, ou absence. */
    std::optional<simulation::VehicleKind> held_;
    /** @brief Direction de pose voulue au sol (X, Z), unitaire. */
    core::Vec2 heading_{0.0, -1.0};
    /** @brief Appui en cours, ou absence. */
    std::optional<Press> press_;
    /** @brief Convoi soulevé, ou absence. */
    std::optional<Lift> lift_;
    /** @brief Véhicule sélectionné, nul sans sélection. */
    core::InstanceId selected_;
    /** @brief Pièces du fantôme de l'image. */
    std::vector<core::VehicleInstance> ghost_;
    /** @brief Vrai si le fantôme serait posé. */
    bool ghostAllowed_{};
    /** @brief Point de voie du premier véhicule du fantôme, orienté vers l'avant du groupe. */
    std::optional<simulation::TrackCursor> front_;
    /** @brief Motif du refus du fantôme courant. */
    simulation::PlacementRefusal refusal_{simulation::PlacementRefusal::OffTrack};
};

} // namespace tinytracks::app
