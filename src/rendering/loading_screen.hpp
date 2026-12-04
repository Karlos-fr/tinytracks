/**
 * @file loading_screen.hpp
 * @brief Déclare l'animation de l'écran de chargement : un rond de rails qui se pose pièce par
 *        pièce au rythme du chargement, un petit train qui en fait le tour en crachant des
 *        bouffées de vapeur, le logo du jeu dessous, puis un fondu vers le plateau. Logique pure,
 *        sans Raylib.
 */
#pragma once

#include <array>
#include <cstddef>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Nombre de pièces du rond de rails de l'écran de chargement. */
inline constexpr std::size_t kLoadingSegments{12};
/** @brief Durée minimale d'affichage de l'écran, en secondes, même si tout est déjà chargé. */
inline constexpr double kLoadingMinimumSeconds{1.6};
/** @brief Durée du fondu vers le plateau, en secondes. */
inline constexpr double kLoadingFadeSeconds{0.6};
/** @brief Durée d'un tour de rond pour le petit train, en secondes. */
inline constexpr double kLoadingLapSeconds{2.6};
/** @brief Intervalle entre deux bouffées de vapeur, en secondes. */
inline constexpr double kLoadingPuffPeriod{0.3};
/** @brief Durée de vie d'une bouffée de vapeur, en secondes. */
inline constexpr double kLoadingPuffLifetime{1.3};
/** @brief Durée du rebond d'une pièce de rail qui se pose, en secondes. */
inline constexpr double kLoadingPopSeconds{0.4};
/** @brief Pas de temps maximal pris en compte, en secondes : un long chargement ne fait pas sauter
 *         l'animation. */
inline constexpr double kLoadingMaxStep{0.1};

/** @brief Largeur du logo sous le rond, en pixels pour une fenêtre de 600 pixels de haut. */
inline constexpr float kLoadingLogoWidth{440.0F};
/** @brief Part maximale de la largeur de l'écran occupée par le logo (écrans étroits). */
inline constexpr float kLoadingLogoMaxShare{0.9F};

/** @brief Rectangle du logo à l'écran, en pixels, origine en haut à gauche. */
struct LoadingLogoBox {
    /** @brief Bord gauche, en pixels. */
    float x{};
    /** @brief Bord haut, en pixels. */
    float y{};
    /** @brief Largeur, en pixels ; nulle si le logo ne peut pas être placé. */
    float width{};
    /** @brief Hauteur, en pixels ; nulle si le logo ne peut pas être placé. */
    float height{};
};

/**
 * @brief Place le logo de l'écran de chargement : centré horizontalement, kLoadingLogoWidth ×
 *        scale de large sans dépasser kLoadingLogoMaxShare de l'écran, proportions de l'image
 *        conservées.
 * @param screenWidth Largeur de l'écran, en pixels.
 * @param top Bord haut voulu du logo, en pixels.
 * @param scale Échelle de l'écran de chargement (1 pour 600 pixels de haut).
 * @param aspect Largeur divisée par la hauteur de l'image du logo.
 * @return Rectangle du logo ; vide si une valeur est non finie ou non positive.
 */
[[nodiscard]] LoadingLogoBox loadingLogoBox(float screenWidth, float top, float scale,
                                            float aspect) noexcept;

/** @brief Bouffée de vapeur sortie de la cheminée. */
struct SteamPuff {
    /** @brief Position du train sur le rond à l'émission, en radians. */
    double angle{};
    /** @brief Âge de la bouffée, en secondes. */
    double age{};
};

/** @brief Animation de l'écran de chargement. */
class LoadingAnimation {
public:
    /**
     * @brief Donne l'avancement réel du chargement ; il ne recule jamais.
     * @param target Part chargée, de 0 à 1 ; non finie : ignorée.
     * @return Aucun (void).
     */
    void setProgress(double target) noexcept;

    /**
     * @brief Signale la fin du chargement : le fondu commencera dès que le rond est complet et
     *        que la durée minimale est écoulée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void finish() noexcept;

    /**
     * @brief Fait avancer l'animation : rond qui se pose, train, vapeur et fondu.
     * @param seconds Durée écoulée, en secondes, bornée à kLoadingMaxStep ; négative ou non
     *        finie : rien ne change.
     * @return Aucun (void).
     */
    void update(double seconds) noexcept;

    /**
     * @brief Donne l'avancement affiché, lissé et jamais plus rapide que la durée minimale ; le
     *        dessin passe par les pièces posées, cette valeur sert aux tests et à l'inspection.
     * @param none Aucun paramètre.
     * @return Part affichée, de 0 à 1.
     */
    [[nodiscard]] double shownProgress() const noexcept {
        return shown_;
    }

    /**
     * @brief Donne le nombre de pièces du rond déjà posées.
     * @param none Aucun paramètre.
     * @return De 0 à kLoadingSegments.
     */
    [[nodiscard]] std::size_t builtSegments() const noexcept;

    /**
     * @brief Donne l'avancement du rebond d'une pièce posée.
     * @param segment Rang de la pièce, de 0 à kLoadingSegments - 1.
     * @return 0 si elle n'est pas posée, puis jusqu'à 1 quand elle s'est installée.
     */
    [[nodiscard]] double segmentPop(std::size_t segment) const noexcept;

    /**
     * @brief Donne la position du train sur le rond.
     * @param none Aucun paramètre.
     * @return Angle en radians, croissant.
     */
    [[nodiscard]] double trainAngle() const noexcept {
        return trainAngle_;
    }

    /**
     * @brief Donne le temps écoulé depuis le début de l'écran.
     * @param none Aucun paramètre.
     * @return Secondes.
     */
    [[nodiscard]] double elapsed() const noexcept {
        return elapsed_;
    }

    /**
     * @brief Donne les bouffées de vapeur en vol.
     * @param none Aucun paramètre.
     * @return Bouffées, de la plus ancienne à la plus récente.
     */
    [[nodiscard]] const std::vector<SteamPuff> &puffs() const noexcept {
        return puffs_;
    }

    /**
     * @brief Donne l'opacité de l'écran par-dessus le plateau.
     * @param none Aucun paramètre.
     * @return 1 pendant le chargement, puis décroissante jusqu'à 0 pendant le fondu.
     */
    [[nodiscard]] double overlayAlpha() const noexcept;

    /**
     * @brief Indique si l'écran doit encore être dessiné.
     * @param none Aucun paramètre.
     * @return Vrai tant que le fondu n'est pas terminé.
     */
    [[nodiscard]] bool active() const noexcept {
        return overlayAlpha() > 0.0;
    }

private:
    /** @brief Avancement réel du chargement. */
    double target_{};
    /** @brief Avancement affiché. */
    double shown_{};
    /** @brief Vrai quand le chargement est terminé. */
    bool finished_{};
    /** @brief Temps écoulé, en secondes. */
    double elapsed_{};
    /** @brief Début du fondu, en secondes ; négatif tant qu'il n'a pas commencé. */
    double fadeStart_{-1.0};
    /** @brief Position du train, en radians. */
    double trainAngle_{};
    /** @brief Temps écoulé depuis la dernière bouffée, en secondes. */
    double puffClock_{};
    /** @brief Instant où chaque pièce s'est posée, négatif si elle ne l'est pas encore. */
    std::array<double, kLoadingSegments> builtAt_{-1.0, -1.0, -1.0, -1.0, -1.0, -1.0,
                                                  -1.0, -1.0, -1.0, -1.0, -1.0, -1.0};
    /** @brief Bouffées de vapeur en vol. */
    std::vector<SteamPuff> puffs_;
};

} // namespace tinytracks::rendering
