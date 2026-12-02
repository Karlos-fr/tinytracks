/**
 * @file speedometer.cpp
 * @brief Calcule la disposition et les animations du compteur de vitesse « jouet ».
 */
#include "ui/speedometer.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

namespace {

/** @brief Largeur de fenêtre, à l'échelle 1, au-delà de laquelle le cadran n'est pas réduit. */
constexpr double kSpeedometerNeededWidth{360.0};
/** @brief Écart de vitesse en deçà duquel le train est considéré immobile pour le sens. */
constexpr double kSenseEpsilon{1e-3};

/**
 * @brief Remplace une valeur non finie par zéro.
 * @param value Valeur à contrôler.
 * @return value si elle est finie, 0 sinon.
 */
double finiteOrZero(double value) noexcept {
    return std::isfinite(value) ? value : 0.0;
}

/**
 * @brief Courbe douce de 0 à 1 (smoothstep), utilisée pour les fondus.
 * @param progress Avancement, borné à [0, 1].
 * @return Valeur lissée, de dérivée nulle aux deux extrémités.
 */
double smooth(double progress) noexcept {
    const double t = std::clamp(progress, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/**
 * @brief Détermine le sens affiché à partir de la vitesse et de la consigne.
 *
 * Le sens réel l'emporte tant que le train roule ; à l'arrêt, la consigne indique le sens
 * dans lequel il va repartir, comme le levier d'inversion d'une locomotive.
 * @param speed Vitesse signée, en unités par seconde.
 * @param target Consigne signée, en unités par seconde.
 * @return Sens de marche affiché.
 */
TravelSense senseOf(double speed, double target) noexcept {
    if (speed < -kSenseEpsilon || (speed <= kSenseEpsilon && target < -kSenseEpsilon)) {
        return TravelSense::Reverse;
    }
    if (speed > kSenseEpsilon || target > kSenseEpsilon) {
        return TravelSense::Forward;
    }
    return TravelSense::Stopped;
}

} // namespace

/**
 * @brief Place le cadran dans le coin bas droit, à l'échelle de la barre d'outils.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
SpeedometerLayout makeSpeedometerLayout(core::Viewport viewport) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 120.0 || viewport.height < 80.0) {
        return {};
    }
    double scale =
        std::clamp(viewport.height / theme::kReferenceHeight, theme::kMinScale, theme::kMaxScale);
    scale =
        std::max(std::min(scale, viewport.width / kSpeedometerNeededWidth), theme::kNarrowScale);

    SpeedometerLayout layout{};
    layout.visible = true;
    layout.scale = scale;
    layout.radius = kDialRadius * scale;
    const double inset = (theme::kMargin + kDialInset) * scale + layout.radius;
    layout.center = {viewport.width - inset, viewport.height - inset};
    layout.bounds = {layout.center.x - layout.radius, layout.center.y - layout.radius,
                     2.0 * layout.radius, 2.0 * layout.radius};
    return layout;
}

/**
 * @brief Convertit une vitesse signée en angle de cadran.
 * @param speed Vitesse signée, en unités par seconde.
 * @param maxSpeed Vitesse maximale strictement positive, en unités par seconde.
 * @return Angle en radians dans [-kDialHalfSweep, kDialHalfSweep], 0 si les données sont
 *         invalides.
 */
double speedToDialAngle(double speed, double maxSpeed) noexcept {
    if (!std::isfinite(speed) || !std::isfinite(maxSpeed) || maxSpeed <= 0.0) {
        return 0.0;
    }
    return std::clamp(speed / maxSpeed, -1.0, 1.0) * kDialHalfSweep;
}

/**
 * @brief Convertit une vitesse signée en km/h « jouet » affichés.
 * @param speed Vitesse signée, en unités par seconde.
 * @return Valeur absolue arrondie à l'entier, 0 si la vitesse n'est pas finie.
 */
int toyKmh(double speed) noexcept {
    if (!std::isfinite(speed)) {
        return 0;
    }
    // Borne généreuse contre un débordement de la conversion entière.
    return static_cast<int>(std::lround(std::min(std::abs(speed) * kToyKmhPerUnit, 1e6)));
}

/**
 * @brief Fait avancer le cadran d'une image.
 * @param input Vitesses et état de la locomotive pour cette image.
 * @param viewport Dimensions de la surface, en pixels logiques.
 * @param seconds Durée réelle de l'image, en secondes ; tronquée à kMaxAnimationStep.
 * @return Vue mise à jour, valable jusqu'au prochain appel.
 */
const SpeedometerView &SpeedometerController::update(const SpeedometerInput &input,
                                                     core::Viewport viewport, double seconds) {
    const double dt =
        std::isfinite(seconds) && seconds > 0.0 ? std::min(seconds, kMaxAnimationStep) : 0.0;
    const double maxSpeed =
        std::isfinite(input.maxSpeed) && input.maxSpeed > 0.0 ? input.maxSpeed : 1.0;
    const double speed =
        input.present ? std::clamp(finiteOrZero(input.speed), -maxSpeed, maxSpeed) : 0.0;
    const double target =
        input.present ? std::clamp(finiteOrZero(input.targetSpeed), -maxSpeed, maxSpeed) : 0.0;

    view_.layout = makeSpeedometerLayout(viewport);
    appear_ = approachLinear(appear_, input.present && !input.hidden ? 1.0 : 0.0,
                             kSpeedometerAppearSeconds, dt);

    // Démarrage et arrêt avec hystérésis : un frémissement autour de zéro ne rebondit pas.
    if (!moving_ && std::abs(speed) > kMovingThreshold) {
        moving_ = true;
        pulse_.velocity += kStartKick;
    } else if (moving_ && std::abs(speed) < kStoppedThreshold) {
        moving_ = false;
        pulse_.velocity += kStopKick;
        wobble_.velocity += kStopWobbleKick;
    }
    if (std::abs(target - lastTarget_) > 1e-9) {
        pulse_.velocity += kTargetKick;
        lastTarget_ = target;
    }

    advanceSpring(needle_, speedToDialAngle(speed, maxSpeed), kNeedleStiffness, kNeedleDamping, dt);
    // Butée physique : l'aiguille ne dépasse jamais la graduation maximale de plus de la marge,
    // elle rebondit dessus en perdant de l'énergie.
    const double pin = kDialHalfSweep + kNeedlePinMargin;
    if (std::abs(needle_.value) > pin) {
        const double side = needle_.value > 0.0 ? 1.0 : -1.0;
        needle_.value = side * pin;
        if (needle_.velocity * side > 0.0) {
            needle_.velocity = -needle_.velocity * kNeedlePinBounce;
        }
    }
    advanceSpring(marker_, speedToDialAngle(target, maxSpeed), kMarkerStiffness, kMarkerDamping,
                  dt);
    advanceSpring(pulse_, 0.0, kDialPulseStiffness, kDialPulseDamping, dt);
    advanceSpring(wobble_, 0.0, kWobbleStiffness, kWobbleDamping, dt);

    const TravelSense sense = senseOf(speed, target);
    view_.sense = sense;
    view_.reverseAlpha = approachLinear(
        view_.reverseAlpha, sense == TravelSense::Reverse ? 1.0 : 0.0, kReverseFadeSeconds, dt);

    view_.alpha = smooth(appear_);
    view_.scale = appear_ > 0.0 ? easeOutBack(appear_) * (1.0 + pulse_.value) : 0.0;
    view_.wobble = wobble_.value;
    view_.needleAngle = needle_.value;
    view_.targetAngle = marker_.value;
    const double ticks = std::round(
        maxSpeed /
        (std::isfinite(input.speedStep) && input.speedStep > 0.0 ? input.speedStep : maxSpeed));
    view_.ticksPerSide = static_cast<int>(std::clamp(ticks, 1.0, 24.0));
    view_.displaySpeed = toyKmh(speed);
    return view_;
}

/**
 * @brief Consulte la vue de la dernière image.
 * @param none Aucun paramètre.
 * @return Vue en lecture seule.
 */
const SpeedometerView &SpeedometerController::view() const noexcept {
    return view_;
}

} // namespace tinytracks::ui
