/**
 * @file contemplation_mode.hpp
 * @brief Déclare le mode contemplation (P8.B3) : entrée par la touche dédiée ou l'inactivité,
 *        sortie au premier geste, plans du réalisateur et pose de caméra du joueur à retrouver.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/vehicle_instance.hpp"
#include "editor/editor_controller.hpp"
#include "platform/common/input.hpp"
#include "rendering/camera.hpp"
#include "rendering/contemplation.hpp"

#include <cstdint>
#include <span>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Décrit la scène au réalisateur du mode contemplation : centre et étendue du circuit,
 *        trains de la flotte, carrefours, ronds-points et passages à niveau.
 * @param editor Circuit courant.
 * @param trains Locomotives de tête des trains de la dernière image, dans l'ordre de la flotte.
 * @return Scène de l'image.
 */
[[nodiscard]] rendering::ContemplationScene
makeContemplationScene(const editor::EditorController &editor,
                       std::span<const rendering::ContemplationTrain> trains);

/** @brief Changement de mode demandé par les entrées d'une image. */
enum class ContemplationChange : std::uint8_t {
    /** @brief Le mode reste tel qu'il est. */
    None,
    /** @brief La touche dédiée ou l'inactivité demandent d'entrer dans le mode. */
    Enter,
    /** @brief Un geste du joueur demande d'en sortir. */
    Leave,
};

/**
 * @brief Mode contemplation : la caméra suit les plans d'un réalisateur et l'interface s'efface.
 *
 * L'objet ne touche ni à la caméra ni à l'éditeur : watch dit ce que demandent les entrées,
 * la session applique ensuite enter ou leave.
 */
class ContemplationMode {
public:
    /** @brief Délai pendant lequel la touche d'entrée ne fait pas sortir du mode, en secondes. */
    static constexpr double kEnterGraceSeconds{0.6};

    /**
     * @brief Observe les entrées de l'image : inactivité, touche dédiée et premier geste.
     *
     * Sont des gestes un clic, une touche, la molette, un toucher et un déplacement du pointeur
     * de plus de deux pixels.
     * @param raw Entrées brutes de l'image.
     * @param actions Actions de l'image, dont la touche du mode.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param menuVisible Vrai si le menu Options est visible : le mode n'y entre pas.
     * @return Changement demandé.
     */
    [[nodiscard]] ContemplationChange watch(const platform::RawInput &raw,
                                            const platform::InputActions &actions, double seconds,
                                            bool menuVisible);

    /**
     * @brief Entre dans le mode : mémorise la pose du joueur et lance le premier plan.
     * @param playerPose Pose de la caméra du joueur, retrouvée à la sortie.
     * @param scene Scène de l'image.
     * @return Aucun (void).
     */
    void enter(const rendering::CameraPose &playerPose, const rendering::ContemplationScene &scene);

    /**
     * @brief Sort du mode et remet le compteur d'inactivité à zéro.
     * @param none Aucun paramètre.
     * @return Pose de la caméra du joueur, à retrouver.
     */
    [[nodiscard]] rendering::CameraPose leave() noexcept;

    /**
     * @brief Indique si le mode est actif : les entrées ne doivent pas agir sur le jeu.
     * @param none Aucun paramètre.
     * @return Vrai entre enter et leave.
     */
    [[nodiscard]] bool active() const noexcept;

    /**
     * @brief Fait avancer le réalisateur et donne la pose de caméra du plan en cours.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param scene Scène de l'image.
     * @return Pose de la caméra pour l'image.
     */
    [[nodiscard]] rendering::CameraPose shot(double seconds,
                                             const rendering::ContemplationScene &scene);

    /**
     * @brief Donne l'opacité du voile du fondu entre deux plans.
     * @param none Aucun paramètre.
     * @return Opacité de 0 à 1, nulle hors du mode.
     */
    [[nodiscard]] float veil() const noexcept;

private:
    /** @brief Vrai pendant le mode contemplation. */
    bool active_{};
    /** @brief Réalisateur des plans du mode contemplation. */
    rendering::ContemplationDirector director_;
    /** @brief Pose de la caméra du joueur, retrouvée à la sortie du mode. */
    rendering::CameraPose savedPose_{};
    /** @brief Temps sans aucune entrée, en secondes. */
    double idleSeconds_{};
    /** @brief Délai restant pendant lequel un geste ne fait pas sortir du mode, en secondes. */
    double grace_{};
    /** @brief Position du pointeur à l'image précédente, pour détecter un déplacement. */
    core::Vec2 lastPointer_{};
};

} // namespace tinytracks::app
