/**
 * @file renderer.hpp
 * @brief Frontière légère de rendu sans types ni handles Raylib.
 */
#pragma once

#include "core/vehicle_instance.hpp"
#include "railway/placed_rail_list.hpp"
#include "rendering/camera.hpp"
#include "ui/toolbar.hpp"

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
    /** @brief État animé de la barre d'outils et de son bouton rond. */
    ui::ToolbarView toolbar;
    /** @brief Identifiants catalogue des cinq pièces, pour choisir les vignettes des tuiles. */
    std::array<std::string_view, ui::kPieceTileCount> pieceModels;
    /** @brief Texte traduit de l'info-bulle désignée par toolbar.tooltipTarget. */
    std::string_view tooltip;
    /** @brief Position sélectionnée au sol, sans modification du monde. */
    std::optional<core::Vec3> selectedGround;
    /** @brief Nombre de pas fixes exécutés depuis le démarrage. */
    std::uint64_t simulationTicks{};
    /** @brief Interpolation du pas courant. */
    double interpolation{};
    /** @brief Matériel roulant à dessiner après les rails, vide sans locomotive. */
    std::span<const core::VehicleInstance> rollingStock;
    /**
     * @brief Angle affiché de l'aperçu, en radians (0 vers -Z, sens horaire).
     *
     * Suit le cap de la pose par un ressort : l'aperçu pivote en douceur au lieu de sauter.
     */
    double previewAngle{};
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
