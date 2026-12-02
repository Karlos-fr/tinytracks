/**
 * @file renderer.hpp
 * @brief Frontière légère de rendu sans types ni handles Raylib.
 */
#pragma once

#include "core/vehicle_instance.hpp"
#include "railway/placed_rail_list.hpp"
#include "rendering/camera.hpp"
#include "ui/menu.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

/** @brief Contrat de présentation commun aux plateformes. */
namespace tinytracks::rendering {

/** @brief Scène choisie par l'application sans exposer de détail Raylib. */
enum class SceneKind : std::uint8_t {
    /** @brief Plateau plat destiné à l'éditeur et au jeu. */
    Board,
    /** @brief Diorama historique conservé comme démonstration graphique. */
    Diorama,
};

/** @brief Données en lecture seule nécessaires à une image du socle. */
struct RenderFrame {
    /** @brief Scène à présenter pour cette session. */
    SceneKind scene{SceneKind::Board};
    /** @brief Demi-côté du plateau carré en unités du monde. */
    double boardHalfExtent{};
    /** @brief Rails à dessiner, dans l'ordre métier de la liste simple. */
    std::span<const railway::PlacedRail> rails;
    /** @brief Aperçu de pose affiché sous le pointeur. */
    std::optional<railway::PlacedRail> preview;
    /** @brief Autorisation de la pose prévisualisée. */
    bool previewAllowed{};
    /** @brief Instance actuellement sélectionnée pour suppression. */
    std::optional<core::InstanceId> selectedRail;
    /** @brief Vue orthographique. */
    CameraView camera;
    /** @brief Layout du menu. */
    ui::MenuLayout menu;
    /** @brief Titre traduit. */
    std::string_view title;
    /** @brief Libellé traduit du bouton de langue. */
    std::string_view language;
    /** @brief Libellé traduit du recentrage. */
    std::string_view recenter;
    /** @brief Libellé traduit de la rotation. */
    std::string_view orbit;
    /** @brief Libellé traduit du zoom. */
    std::string_view zoomLabel;
    /** @brief Titre traduit de la palette. */
    std::string_view paletteLabel;
    /** @brief Noms traduits des cinq types de rails de la palette. */
    std::array<std::string_view, 5> pieceLabels;
    /** @brief Libellé traduit de la rotation de pièce. */
    std::string_view rotatePieceLabel;
    /** @brief Libellé traduit de la suppression. */
    std::string_view deletePieceLabel;
    /** @brief Type actif dans la palette, ou absence. */
    std::optional<std::size_t> activePiece;
    /** @brief Valeur du curseur de zoom. */
    double zoomFraction{};
    /** @brief Position sélectionnée au sol, sans modification du monde. */
    std::optional<core::Vec3> selectedGround;
    /** @brief Nombre de pas fixes exécutés depuis le démarrage. */
    std::uint64_t simulationTicks{};
    /** @brief Interpolation du pas courant. */
    double interpolation{};
    /** @brief Matériel roulant à dessiner après les rails, vide sans locomotive. */
    std::span<const core::VehicleInstance> rollingStock;
    /** @brief Ligne d'état traduite de la locomotive, vitesse comprise. */
    std::string_view trainStatus;
    /** @brief Rappel traduit des touches de conduite. */
    std::string_view trainHelp;
};

/** @brief Interface minimale de dessin du socle, enrichie lors des phases de rendu. */
class IRenderer {
public:
    /**
     * @brief Libère le backend concret.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    virtual ~IRenderer() = default;

    /**
     * @brief Affiche une image sans modifier son état logique.
     * @param frame Données valides pendant l'appel.
     * @return Aucun (void).
     */
    virtual void draw(const RenderFrame &frame) = 0;
};

} // namespace tinytracks::rendering
