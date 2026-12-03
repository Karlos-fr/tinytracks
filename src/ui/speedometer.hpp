/**
 * @file speedometer.hpp
 * @brief Logique du compteur de vitesse « jouet », sans Raylib : disposition dans le coin,
 *        aiguille amortie, repère de consigne, sens de marche et rebonds.
 */
#pragma once

#include "core/geometry.hpp"
#include "ui/rect.hpp"
#include "ui/tween.hpp"

#include <cstdint>
#include <numbers>
#include <string_view>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Clé de traduction de l'unité affichée sous le chiffre de vitesse. */
inline constexpr std::string_view kSpeedUnitKey{"ui.speedometer.unit"};
/** @brief Clé de traduction de la pastille de marche arrière. */
inline constexpr std::string_view kReverseLabelKey{"ui.speedometer.reverse"};

/**
 * @brief Kilomètres par heure affichés pour une unité par seconde.
 *
 * Une unité vaut 64 mm : 1 u/s font 0,23 km/h réels, multipliés par environ 43, l'ordre de
 * grandeur de l'échelle des figurines. La vitesse maximale de 8 u/s s'affiche donc 80 km/h et
 * chaque cran de consigne (1 u/s) vaut 10 km/h : des nombres ronds et lisibles par un enfant.
 */
inline constexpr double kToyKmhPerUnit{10.0};

/** @brief Demi-ouverture du cadran, en radians : 0 en haut, ±120° aux butées de vitesse max. */
inline constexpr double kDialHalfSweep{2.0 * std::numbers::pi / 3.0};
/** @brief Débattement de l'aiguille au-delà de la graduation maximale avant la butée, en rad. */
inline constexpr double kNeedlePinMargin{0.12};
/** @brief Part de la vitesse conservée (et inversée) quand l'aiguille rebondit sur sa butée. */
inline constexpr double kNeedlePinBounce{0.35};
/** @brief Raideur du ressort de l'aiguille, en s^-2. */
inline constexpr double kNeedleStiffness{140.0};
/** @brief Amortissement de l'aiguille, en s^-1 (rapport ~0,5 : léger dépassement « juicy »). */
inline constexpr double kNeedleDamping{12.0};
/** @brief Raideur du repère de consigne, en s^-2. */
inline constexpr double kMarkerStiffness{320.0};
/** @brief Amortissement du repère de consigne, en s^-1, proche du critique. */
inline constexpr double kMarkerDamping{32.0};
/** @brief Raideur du rebond d'échelle du cadran, en s^-2. */
inline constexpr double kDialPulseStiffness{260.0};
/** @brief Amortissement du rebond d'échelle du cadran, en s^-1. */
inline constexpr double kDialPulseDamping{14.0};
/** @brief Impulsion d'échelle donnée au démarrage du train, en unités d'échelle par seconde. */
inline constexpr double kStartKick{1.3};
/** @brief Impulsion d'échelle (écrasement) donnée à l'arrêt du train. */
inline constexpr double kStopKick{-0.9};
/** @brief Impulsion d'échelle donnée à chaque changement de consigne. */
inline constexpr double kTargetKick{0.45};
/** @brief Impulsion de bascule du cadran à l'arrêt du train, en radians par seconde. */
inline constexpr double kStopWobbleKick{1.6};
/** @brief Raideur de la bascule du cadran, en s^-2. */
inline constexpr double kWobbleStiffness{220.0};
/** @brief Amortissement de la bascule du cadran, en s^-1. */
inline constexpr double kWobbleDamping{9.0};
/** @brief Vitesse absolue au-delà de laquelle le train est considéré en marche, en u/s. */
inline constexpr double kMovingThreshold{0.05};
/** @brief Vitesse absolue en deçà de laquelle un train en marche est considéré arrêté, en u/s. */
inline constexpr double kStoppedThreshold{0.01};
/** @brief Durée de l'apparition (ou de la disparition) du cadran, en secondes. */
inline constexpr double kSpeedometerAppearSeconds{0.45};
/** @brief Durée du fondu de la pastille de marche arrière, en secondes. */
inline constexpr double kReverseFadeSeconds{0.2};

/** @brief Rayon du cadran à l'échelle 1, en pixels logiques. */
inline constexpr double kDialRadius{56.0};
/** @brief Marge supplémentaire entre le cadran et les bords de la fenêtre, à l'échelle 1. */
inline constexpr double kDialInset{6.0};

/** @brief Sens de marche affiché par le cadran. */
enum class TravelSense : std::uint8_t {
    /** @brief Train arrêté sans consigne. */
    Stopped,
    /** @brief Marche avant (vitesse ou consigne positive). */
    Forward,
    /** @brief Marche arrière (vitesse ou consigne négative). */
    Reverse,
};

/** @brief Données de la locomotive lues par le cadran à chaque image. */
struct SpeedometerInput {
    /** @brief Vrai si une locomotive est posée ; sinon le cadran se range. */
    bool present{};
    /** @brief Vitesse actuelle signée, en unités par seconde (négative en marche arrière). */
    double speed{};
    /** @brief Vitesse de consigne signée, en unités par seconde. */
    double targetSpeed{};
    /** @brief Vitesse maximale du train, strictement positive, en unités par seconde. */
    double maxSpeed{1.0};
    /** @brief Écart entre deux crans de consigne, en unités par seconde ; règle les graduations. */
    double speedStep{1.0};
    /** @brief Vrai pendant que le menu Options est visible : le cadran s'efface. */
    bool hidden{};
};

/** @brief Position du cadran dans le coin bas droit de la fenêtre. */
struct SpeedometerLayout {
    /** @brief Vrai si la fenêtre est assez grande pour afficher le cadran. */
    bool visible{};
    /** @brief Échelle de l'interface, identique à celle de la barre d'outils. */
    double scale{1.0};
    /** @brief Centre du cadran, en pixels logiques. */
    core::Vec2 center{};
    /** @brief Rayon extérieur de la lunette, en pixels logiques. */
    double radius{};
    /** @brief Rectangle englobant le cadran, en pixels logiques. */
    Rect bounds{};
};

/** @brief État animé complet du cadran pour une image, en lecture seule pour le rendu. */
struct SpeedometerView {
    /** @brief Disposition du cadran dans la fenêtre. */
    SpeedometerLayout layout{};
    /** @brief Opacité globale, de 0 (rangé ou masqué) à 1. */
    double alpha{};
    /** @brief Échelle animée autour du centre : apparition easeOutBack et rebonds, 1 au repos. */
    double scale{};
    /** @brief Bascule du cadran autour de son centre, en radians (secousse à l'arrêt). */
    double wobble{};
    /** @brief Angle de l'aiguille en radians : 0 en haut, positif en marche avant (horaire). */
    double needleAngle{};
    /** @brief Angle du repère de consigne, même convention que needleAngle. */
    double targetAngle{};
    /** @brief Nombre de graduations de chaque côté du zéro (une par cran de consigne). */
    int ticksPerSide{};
    /** @brief Sens de marche affiché. */
    TravelSense sense{TravelSense::Stopped};
    /** @brief Opacité de la pastille de marche arrière, de 0 à 1. */
    double reverseAlpha{};
    /** @brief Vitesse absolue affichée, en km/h « jouet », arrondie à l'entier. */
    int displaySpeed{};
};

/**
 * @brief Place le cadran dans le coin bas droit, à l'échelle de la barre d'outils.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
[[nodiscard]] SpeedometerLayout makeSpeedometerLayout(core::Viewport viewport) noexcept;

/**
 * @brief Convertit une vitesse signée en angle de cadran.
 * @param speed Vitesse signée, en unités par seconde.
 * @param maxSpeed Vitesse maximale strictement positive, en unités par seconde.
 * @return Angle en radians dans [-kDialHalfSweep, kDialHalfSweep], 0 si les données sont
 *         invalides.
 */
[[nodiscard]] double speedToDialAngle(double speed, double maxSpeed) noexcept;

/**
 * @brief Convertit une vitesse signée en km/h « jouet » affichés.
 * @param speed Vitesse signée, en unités par seconde.
 * @return Valeur absolue arrondie à l'entier, 0 si la vitesse n'est pas finie.
 */
[[nodiscard]] int toyKmh(double speed) noexcept;

/** @brief Anime le compteur de vitesse : aiguille, repère, sens et rebonds. */
class SpeedometerController {
public:
    /**
     * @brief Fait avancer le cadran d'une image.
     * @param input Vitesses et état de la locomotive pour cette image.
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes ; tronquée à kMaxAnimationStep.
     * @return Vue mise à jour, valable jusqu'au prochain appel.
     */
    const SpeedometerView &update(const SpeedometerInput &input, core::Viewport viewport,
                                  double seconds);

    /**
     * @brief Consulte la vue de la dernière image.
     * @param none Aucun paramètre.
     * @return Vue en lecture seule.
     */
    [[nodiscard]] const SpeedometerView &view() const noexcept;

private:
    /** @brief Dernière vue calculée par update, rendue par view() jusqu'à l'image suivante. */
    SpeedometerView view_{};
    /** @brief Angle de l'aiguille (radians) et sa vitesse. */
    SpringState needle_{};
    /** @brief Angle du repère de consigne et sa vitesse. */
    SpringState marker_{};
    /** @brief Écart d'échelle du rebond (0 au repos) et sa vitesse. */
    SpringState pulse_{};
    /** @brief Bascule du cadran (radians) et sa vitesse. */
    SpringState wobble_{};
    /** @brief Avancement de l'apparition, de 0 (rangé) à 1 (affiché). */
    double appear_{};
    /** @brief Vrai si le train roulait à l'image précédente (avec hystérésis). */
    bool moving_{};
    /** @brief Consigne de l'image précédente, pour détecter ses changements. */
    double lastTarget_{};
};

} // namespace tinytracks::ui
