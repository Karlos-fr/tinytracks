/**
 * @file contemplation.hpp
 * @brief Déclare le mode contemplation (P8.B3) : un « réalisateur » qui enchaîne des plans de
 *        caméra lents (orbite autour du circuit, suivi du train, vue à hauteur de rail, plan sur
 *        un carrefour ou un passage à niveau) avec un fondu entre deux plans. Sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "rendering/camera.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Durée d'un plan, en secondes. */
inline constexpr double kShotSeconds{16.0};
/** @brief Durée du fondu à chaque bout d'un plan, en secondes. */
inline constexpr double kShotFadeSeconds{1.2};
/** @brief Inactivité au-delà de laquelle le mode contemplation démarre seul, en secondes. */
inline constexpr double kContemplationIdleSeconds{120.0};

/** @brief Nature d'un plan de contemplation, dans l'ordre de l'enchaînement. */
enum class ShotKind : std::uint8_t {
    /** @brief Orbite lente autour du circuit entier. */
    Orbit,
    /** @brief Caméra qui suit le train de trois quarts arrière. */
    FollowTrain,
    /** @brief Vue rasante, à hauteur de rail, près du train ou au centre. */
    RailLevel,
    /** @brief Plan lent sur un carrefour, un rond-point ou un passage à niveau. */
    Landmark,
};

/** @brief Ce que le réalisateur sait de la scène à chaque image. */
struct ContemplationScene {
    /** @brief Centre du circuit, au sol. */
    core::Vec3 center;
    /** @brief Demi-étendue du circuit, en unités. */
    double extent{10.0};
    /** @brief Position de la locomotive, ou absence sans train. */
    std::optional<core::Vec3> train;
    /** @brief Cap de la locomotive en radians, horaire vu de dessus depuis -Z. */
    double trainYaw{};
    /** @brief Lieux remarquables (carrefours, ronds-points, passages à niveau), au sol. */
    std::vector<core::Vec3> landmarks;
};

/** @brief Enchaîne les plans du mode contemplation. */
class ContemplationDirector {
public:
    /**
     * @brief Commence par une orbite du circuit, qui part de l'azimut de la caméra du joueur.
     * @param scene Scène au démarrage.
     * @param yaw Azimut de la caméra au démarrage, en radians.
     * @return Aucun (void).
     */
    void start(const ContemplationScene &scene, double yaw);

    /**
     * @brief Fait avancer le plan en cours, passe au suivant à son terme, et donne la pose.
     * @param seconds Durée écoulée, en secondes ; négative ou non finie : le temps ne passe pas.
     * @param scene Scène de l'image (le train bouge).
     * @return Pose de la caméra de l'image.
     */
    CameraPose update(double seconds, const ContemplationScene &scene);

    /**
     * @brief Donne l'opacité du voile du fondu : 1 au début et à la fin d'un plan, 0 au milieu.
     * @param none Aucun paramètre.
     * @return Opacité de 0 à 1.
     */
    [[nodiscard]] double veil() const noexcept;

    /**
     * @brief Donne la nature du plan en cours, pour les tests et l'inspection de
     *        l'enchaînement (le jeu n'utilise que la pose et le voile).
     * @param none Aucun paramètre.
     * @return Plan en cours.
     */
    [[nodiscard]] ShotKind shot() const noexcept {
        return shot_;
    }

    /**
     * @brief Donne le temps écoulé dans le plan en cours, pour les tests et l'inspection.
     * @param none Aucun paramètre.
     * @return Secondes depuis le début du plan.
     */
    [[nodiscard]] double shotTime() const noexcept {
        return time_;
    }

private:
    /**
     * @brief Passe au plan disponible suivant : sans train, pas de suivi ; sans lieu
     *        remarquable, pas de plan de lieu.
     * @param scene Scène de l'image.
     * @return Aucun (void).
     */
    void next(const ContemplationScene &scene);

    /**
     * @brief Calcule la pose du plan en cours.
     * @param scene Scène de l'image.
     * @param seconds Durée écoulée, pour lisser le cap du suivi du train.
     * @return Pose de la caméra.
     */
    CameraPose pose(const ContemplationScene &scene, double seconds);

    /** @brief Plan en cours. */
    ShotKind shot_{ShotKind::Orbit};
    /** @brief Temps écoulé dans le plan, en secondes. */
    double time_{};
    /** @brief Azimut de départ du plan, en radians. */
    double yaw_{};
    /** @brief Cap lissé du suivi du train, en radians. */
    double followYaw_{};
    /** @brief Lieu remarquable du prochain plan de lieu. */
    std::size_t landmark_{};
    /** @brief Cible figée du plan de lieu ou de la vue rasante sans train. */
    core::Vec3 anchor_;
};

} // namespace tinytracks::rendering
