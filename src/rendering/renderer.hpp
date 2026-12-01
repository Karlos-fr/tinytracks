/**
 * @file renderer.hpp
 * @brief Frontière légère de rendu sans types ni handles Raylib.
 */
#pragma once

#include "rendering/camera.hpp"
#include "ui/menu.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

/** @brief Contrat de présentation commun aux plateformes. */
namespace tinytracks::rendering {

/** @brief Données en lecture seule nécessaires à une image du socle. */
struct RenderFrame {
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
    /** @brief Valeur du curseur de zoom. */
    double zoomFraction{};
    /** @brief Position sélectionnée au sol, sans modification du monde. */
    std::optional<core::Vec3> selectedGround;
    /** @brief Nombre de pas fixes exécutés depuis le démarrage. */
    std::uint64_t simulationTicks{};
    /** @brief Interpolation du pas courant. */
    double interpolation{};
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
    virtual void draw(const RenderFrame& frame) = 0;
};

} // namespace tinytracks::rendering
