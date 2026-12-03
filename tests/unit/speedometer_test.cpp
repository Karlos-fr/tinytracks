/**
 * @file speedometer_test.cpp
 * @brief Vérifie la logique du compteur de vitesse sans dessin : disposition dans le coin,
 *        aiguille amortie et bornée, sens de marche, rebonds, effacement et indépendance
 *        vis-à-vis de la cadence d'images.
 */
#include "i18n/catalog_data.hpp"
#include "simulation/train.hpp"
#include "ui/sky_clock.hpp"
#include "ui/speedometer.hpp"
#include "ui/toolbar.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

using namespace tinytracks::ui;
using tinytracks::core::Viewport;

/** @brief Surface de bureau de référence, en pixels logiques. */
constexpr Viewport kDesktop{1280.0, 720.0};

/** @brief Durée d'une image de test, en secondes. */
constexpr double kFrame{1.0 / 60.0};

/** @brief Vitesse maximale du train réel, en unités par seconde. */
constexpr double kMax{tinytracks::simulation::kTrainMaxSpeed};

/**
 * @brief Signale une condition de test non satisfaite.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Construit l'entrée d'un train présent à vitesse et consigne données.
 * @param speed Vitesse actuelle signée, en unités par seconde.
 * @param target Consigne signée, en unités par seconde.
 * @param hidden Vrai si le menu Options est visible.
 * @return Entrée du compteur.
 */
SpeedometerInput trainAt(double speed, double target, bool hidden = false) {
    SpeedometerInput input{};
    input.present = true;
    input.speed = speed;
    input.targetSpeed = target;
    input.maxSpeed = kMax;
    input.speedStep = tinytracks::simulation::kTrainSpeedStep;
    input.hidden = hidden;
    return input;
}

/**
 * @brief Fait tourner le compteur pendant une durée à entrée constante.
 * @param meter Compteur testé.
 * @param input Entrée répétée à chaque image.
 * @param seconds Durée totale, en secondes.
 * @param frame Durée d'une image, en secondes.
 * @return Aucun (void).
 */
void run(SpeedometerController &meter, const SpeedometerInput &input, double seconds,
         double frame = kFrame) {
    const int frames = static_cast<int>(std::lround(seconds / frame));
    for (int index = 0; index < frames; ++index) {
        static_cast<void>(meter.update(input, kDesktop, frame));
    }
}

/**
 * @brief Vérifie la disposition : coin bas droit, dans la fenêtre, loin de la barre d'outils.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkLayout() {
    for (const Viewport viewport :
         {kDesktop, Viewport{800.0, 450.0}, Viewport{2560.0, 1440.0}, Viewport{360.0, 640.0}}) {
        const auto layout = makeSpeedometerLayout(viewport);
        require(layout.visible, "layout must be visible");
        const auto &box = layout.bounds;
        require(box.x >= 0.0 && box.y >= 0.0 && box.x + box.width <= viewport.width + 1e-9 &&
                    box.y + box.height <= viewport.height + 1e-9,
                "speedometer leaves the window");
        require(layout.center.x > viewport.width * 0.5 && layout.center.y > viewport.height * 0.5,
                "speedometer is not in the bottom-right corner");
        const auto toolbar = makeToolbarLayout(viewport);
        require(box.y > toolbar.tiles[0].y + toolbar.tiles[0].height,
                "speedometer overlaps the toolbar band");
    }
    require(!makeSpeedometerLayout({50.0, 40.0}).visible, "tiny window hides the dial");
    require(!makeSpeedometerLayout({NAN, 600.0}).visible, "invalid viewport hides the dial");
    const auto small = makeSpeedometerLayout({800.0, 450.0});
    const auto large = makeSpeedometerLayout({2560.0, 1440.0});
    require(large.radius > small.radius, "dial follows the window scale");
}

/**
 * @brief Vérifie les conversions d'angle et de km/h « jouet ».
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkConversions() {
    require(speedToDialAngle(0.0, kMax) == 0.0, "zero is at the top");
    require(std::abs(speedToDialAngle(kMax, kMax) - kDialHalfSweep) < 1e-12, "max forward");
    require(std::abs(speedToDialAngle(-kMax, kMax) + kDialHalfSweep) < 1e-12, "max reverse");
    require(std::abs(speedToDialAngle(3.0 * kMax, kMax) - kDialHalfSweep) < 1e-12, "clamped");
    require(speedToDialAngle(NAN, kMax) == 0.0 && speedToDialAngle(1.0, 0.0) == 0.0,
            "invalid data gives zero");
    require(toyKmh(kMax) == 80 && toyKmh(-kMax) == 80, "max speed reads 80 km/h");
    require(toyKmh(tinytracks::simulation::kTrainSpeedStep) == 10, "one notch reads 10 km/h");
    require(toyKmh(INFINITY) == 0, "non-finite speed reads zero");
}

/**
 * @brief Vérifie l'aiguille : convergence, léger dépassement borné, butée de fin de course.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkNeedle() {
    SpeedometerController meter;
    // Saut brutal de la vitesse (pire cas) : l'aiguille dépasse un peu puis se pose.
    const double half = kMax * 0.5;
    const double goal = speedToDialAngle(half, kMax);
    double peak = 0.0;
    for (int frame = 0; frame < 180; ++frame) {
        const auto &view = meter.update(trainAt(half, half), kDesktop, kFrame);
        peak = std::max(peak, view.needleAngle);
    }
    require(peak > goal + 1e-3, "needle must overshoot a little (juicy)");
    require(peak < goal * 1.35, "needle overshoot must stay bounded");
    require(std::abs(meter.view().needleAngle - goal) < 1e-3, "needle must settle on the speed");
    require(std::abs(meter.view().targetAngle - goal) < 1e-3, "marker must settle on the target");

    // Saut vers la vitesse maximale : la butée borne la course de l'aiguille.
    SpeedometerController pinned;
    double maxAngle = 0.0;
    for (int frame = 0; frame < 180; ++frame) {
        const auto &view = pinned.update(trainAt(kMax, kMax), kDesktop, kFrame);
        maxAngle = std::max(maxAngle, view.needleAngle);
    }
    require(maxAngle <= kDialHalfSweep + kNeedlePinMargin + 1e-12, "needle passes its stop pin");
    require(std::abs(pinned.view().needleAngle - kDialHalfSweep) < 1e-3, "needle at max");

    // Une très longue image ne projette pas l'aiguille hors du cadran.
    SpeedometerController stalled;
    static_cast<void>(stalled.update(trainAt(kMax, kMax), kDesktop, 5.0));
    require(std::isfinite(stalled.view().needleAngle) &&
                std::abs(stalled.view().needleAngle) <= kDialHalfSweep + kNeedlePinMargin,
            "long frame keeps the needle bounded");
    static_cast<void>(stalled.update(trainAt(NAN, NAN), kDesktop, NAN));
    require(std::isfinite(stalled.view().needleAngle), "invalid input keeps the needle finite");
}

/**
 * @brief Vérifie le sens affiché, l'aiguille à gauche et la pastille de marche arrière.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkReverse() {
    SpeedometerController meter;
    run(meter, trainAt(0.0, 0.0), 0.5);
    require(meter.view().sense == TravelSense::Stopped, "stopped sense");
    require(meter.view().reverseAlpha == 0.0, "no reverse badge at rest");
    // À l'arrêt avec une consigne négative, le levier indique déjà la marche arrière.
    run(meter, trainAt(0.0, -1.0), 0.5);
    require(meter.view().sense == TravelSense::Reverse, "reverse lever at rest");
    run(meter, trainAt(-3.0, -3.0), 1.0);
    require(meter.view().sense == TravelSense::Reverse, "reverse sense");
    require(meter.view().reverseAlpha == 1.0, "reverse badge fully shown");
    require(meter.view().needleAngle < 0.0, "needle leans into the reverse zone");
    require(meter.view().displaySpeed == 30, "reverse speed is shown as a positive number");
    // Décélération vers l'avant : tant que le train recule, le sens reste arrière.
    run(meter, trainAt(-0.5, 2.0), 0.1);
    require(meter.view().sense == TravelSense::Reverse, "still rolling backwards");
    run(meter, trainAt(2.0, 2.0), 1.0);
    require(meter.view().sense == TravelSense::Forward, "forward sense");
    require(meter.view().reverseAlpha == 0.0, "reverse badge fades out");
    require(meter.view().needleAngle > 0.0, "needle leans into the forward zone");
}

/**
 * @brief Vérifie les rebonds de démarrage et d'arrêt, puis le retour au repos.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkBounces() {
    SpeedometerController meter;
    run(meter, trainAt(0.0, 0.0), 1.0);
    require(std::abs(meter.view().scale - 1.0) < 1e-6, "dial at rest after appearing");
    double grown = 1.0;
    for (int frame = 0; frame < 20; ++frame) {
        grown = std::max(grown, meter.update(trainAt(0.5, 1.0), kDesktop, kFrame).scale);
    }
    require(grown > 1.02 && grown < 1.2, "start gives a small bounded bounce");
    run(meter, trainAt(1.0, 1.0), 2.0);
    double wobble = 0.0;
    for (int frame = 0; frame < 30; ++frame) {
        wobble =
            std::max(wobble, std::abs(meter.update(trainAt(0.0, 0.0), kDesktop, kFrame).wobble));
    }
    require(wobble > 0.02 && wobble < 0.3, "stop gives a small bounded wobble");
    run(meter, trainAt(0.0, 0.0), 3.0);
    require(std::abs(meter.view().scale - 1.0) < 1e-4 && std::abs(meter.view().wobble) < 1e-4,
            "bounces settle");
}

/**
 * @brief Vérifie l'apparition, l'effacement sous le menu Options et le rangement sans train.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkVisibility() {
    SpeedometerController meter;
    SpeedometerInput absent{};
    absent.maxSpeed = kMax;
    run(meter, absent, 1.0);
    require(meter.view().alpha == 0.0 && meter.view().scale == 0.0, "no train, no dial");
    double peak = 0.0;
    for (int frame = 0; frame < 40; ++frame) {
        peak = std::max(peak, meter.update(trainAt(0.0, 0.0), kDesktop, kFrame).scale);
    }
    require(peak > 1.0 && meter.view().alpha == 1.0, "dial pops in with an overshoot");
    run(meter, trainAt(2.0, 2.0, true), 1.0);
    require(meter.view().alpha == 0.0, "dial hides behind the Options menu");
    run(meter, trainAt(2.0, 2.0), 1.0);
    require(meter.view().alpha == 1.0, "dial comes back after the menu");
    run(meter, absent, 1.0);
    require(meter.view().alpha == 0.0, "dial leaves with the train");
}

/**
 * @brief Vérifie l'indépendance vis-à-vis de la cadence : à 30 ou 60 images par seconde,
 *        l'aiguille, le repère et la pastille aboutissent au même état.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkFrameRate() {
    SpeedometerController coarse;
    SpeedometerController fine;
    for (const double speed : {kMax * 0.6, -kMax * 0.4, 0.0}) {
        run(coarse, trainAt(speed, speed), 3.0, 1.0 / 30.0);
        run(fine, trainAt(speed, speed), 3.0, 1.0 / 60.0);
        const auto &a = coarse.view();
        const auto &b = fine.view();
        require(std::abs(a.needleAngle - b.needleAngle) < 1e-4 &&
                    std::abs(a.targetAngle - b.targetAngle) < 1e-4,
                "needle must not depend on frame rate");
        require(a.sense == b.sense && a.reverseAlpha == b.reverseAlpha &&
                    a.displaySpeed == b.displaySpeed && std::abs(a.scale - b.scale) < 1e-4,
                "dial state must not depend on frame rate");
    }
}

/**
 * @brief Vérifie que les textes du cadran existent dans les deux catalogues.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkTranslations() {
    tinytracks::i18n::Catalogs catalogs{{.english = tinytracks::i18n::kEnglish,
                                         .french = tinytracks::i18n::kFrench,
                                         .pseudo = tinytracks::i18n::kPseudo}};
    for (const auto locale :
         {tinytracks::i18n::Locale::English, tinytracks::i18n::Locale::French}) {
        catalogs.setLocale(locale);
        require(catalogs.text(kSpeedUnitKey) != kSpeedUnitKey, "unit is translated");
        require(catalogs.text(kReverseLabelKey) != kReverseLabelKey, "reverse label is translated");
    }
    catalogs.setLocale(tinytracks::i18n::Locale::French);
    require(catalogs.text(kReverseLabelKey) == "AR", "French reverse badge");
}

} // namespace

/**
 * @brief Vérifie l'heure du monde affichée (P8.B1) : étiquette en bas à gauche sans chevaucher
 *        le compteur, heure par pas de dix minutes, teinte de nuit, pastille de pause.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSkyClock() {
    using namespace tinytracks::ui;
    const tinytracks::core::Viewport viewport{960.0, 600.0};
    const auto layout = makeSkyClockLayout(viewport);
    const auto dial = makeSpeedometerLayout(viewport);
    require(layout.visible && layout.panel.x < 40.0 &&
                layout.panel.y + layout.panel.height < 600.0 &&
                layout.panel.x + layout.panel.width < dial.bounds.x,
            "clock bottom left, away from the speedometer");
    require(!makeSkyClockLayout({200.0, 100.0}).visible, "hidden on a tiny surface");
    const auto noon = makeSkyClockView(13.0, false, viewport);
    const auto midnight = makeSkyClockView(25.0, true, viewport);
    require(!noon.night && noon.text == "13:00" && midnight.night && midnight.frozen &&
                midnight.text == "01:00" && !noon.frozen,
            "day and night tags, frozen time");
    require(formatClock(14.5) == "14:30" && formatClock(9.99) == "09:50" &&
                formatClock(23.999) == "23:50" && formatClock(24.25) == "00:10" &&
                formatClock(-1.0) == "23:00" && formatClock(std::nan("")) == "00:00",
            "hours and minutes by ten");
}

/**
 * @brief Exécute la recette du compteur de vitesse sans GPU.
 * @param none Aucun paramètre.
 * @return Zéro en cas de succès, un sinon.
 */
int main() {
    try {
        checkLayout();
        checkConversions();
        checkNeedle();
        checkReverse();
        checkBounces();
        checkVisibility();
        checkFrameRate();
        checkTranslations();
        checkSkyClock();
        std::cout << "Speedometer: layout, needle, reverse, bounces, frame rate: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
