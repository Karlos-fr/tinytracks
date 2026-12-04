/**
 * @file loading_screen_test.cpp
 * @brief Recette sans GPU de l'animation de chargement : avancement lissé et monotone, durée
 *        minimale, pièces du rond qui se posent dans l'ordre, train, vapeur, placement du logo
 *        et fondu final.
 */
#include "rendering/loading_screen.hpp"

#include <cmath>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

/** @brief Pas d'animation de la recette, en secondes. */
constexpr double kStep{1.0 / 60.0};

/**
 * @brief Arrête la recette si une propriété est fausse.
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
 * @brief Fait avancer l'animation pendant une durée, par pas fixes.
 * @param animation Animation testée.
 * @param seconds Durée totale, en secondes.
 * @return Aucun (void).
 */
void run(tinytracks::rendering::LoadingAnimation &animation, double seconds) {
    for (double elapsed = 0.0; elapsed < seconds; elapsed += kStep) {
        animation.update(kStep);
    }
}

/**
 * @brief Vérifie un chargement instantané : l'écran dure quand même, le rond se pose pièce par
 *        pièce, puis le fondu efface l'écran.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkInstantLoad() {
    using namespace tinytracks::rendering;
    LoadingAnimation animation;
    require(animation.active() && animation.overlayAlpha() == 1.0 && animation.builtSegments() == 0,
            "screen shown, nothing built yet");
    animation.finish();
    run(animation, 0.5);
    const auto early = animation.builtSegments();
    require(early > 0 && early < kLoadingSegments && animation.overlayAlpha() == 1.0,
            "even an instant load builds the ring progressively");
    require(animation.segmentPop(0) > 0.0 && animation.segmentPop(kLoadingSegments - 1) == 0.0,
            "pieces pop in order");
    // Juste après la durée minimale : rond complet, fondu tout juste commencé.
    run(animation, kLoadingMinimumSeconds - 0.5 + 0.05);
    require(animation.builtSegments() == kLoadingSegments && animation.shownProgress() == 1.0 &&
                animation.overlayAlpha() > 0.8,
            "ring complete after the minimum duration");
    run(animation, kLoadingFadeSeconds * 0.5);
    require(animation.overlayAlpha() > 0.0 && animation.overlayAlpha() < 1.0, "fading out");
    run(animation, kLoadingFadeSeconds);
    require(!animation.active(), "screen gone after the fade");
}

/**
 * @brief Vérifie un chargement lent : l'affichage suit l'avancement réel sans le dépasser ni
 *        reculer, et l'écran reste tant que le chargement n'est pas fini.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSlowLoad() {
    using namespace tinytracks::rendering;
    LoadingAnimation animation;
    animation.setProgress(0.25);
    run(animation, 3.0);
    require(std::abs(animation.shownProgress() - 0.25) < 1e-9 &&
                animation.builtSegments() == kLoadingSegments / 4,
            "shown progress catches up with the real one");
    animation.setProgress(0.1);
    animation.setProgress(std::numeric_limits<double>::quiet_NaN());
    run(animation, 1.0);
    require(std::abs(animation.shownProgress() - 0.25) < 1e-9, "progress never goes back");
    animation.setProgress(1.0);
    run(animation, 3.0);
    require(animation.builtSegments() == kLoadingSegments && animation.overlayAlpha() == 1.0,
            "complete ring stays until the load is finished");
    animation.finish();
    run(animation, kLoadingFadeSeconds + 0.1);
    require(!animation.active(), "fade once finished");
}

/**
 * @brief Vérifie le train et la vapeur : le train avance, les bouffées naissent régulièrement et
 *        disparaissent ; un très long pas ne fait pas sauter l'animation.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkTrainAndSteam() {
    using namespace tinytracks::rendering;
    LoadingAnimation animation;
    run(animation, 1.0);
    const double angle = animation.trainAngle();
    require(angle > 0.0 && !animation.puffs().empty(), "train moves and puffs steam");
    run(animation, 5.0);
    require(animation.trainAngle() > angle + 2.0 * std::acos(-1.0), "train laps the ring");
    const auto puffs = animation.puffs().size();
    require(puffs > 0 &&
                puffs <= static_cast<std::size_t>(kLoadingPuffLifetime / kLoadingPuffPeriod) + 1,
            "old puffs fade away");
    const double before = animation.elapsed();
    animation.update(5.0);
    animation.update(-1.0);
    animation.update(std::numeric_limits<double>::infinity());
    require(std::abs(animation.elapsed() - before - kLoadingMaxStep) < 1e-9,
            "a long frame advances by one bounded step");
}

/**
 * @brief Vérifie le placement du logo : centré, proportions conservées, largeur bornée par
 *        l'écran et refus des valeurs invalides.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkLogoBox() {
    using namespace tinytracks::rendering;
    constexpr float kAspect{720.0F / 220.0F};
    const auto box = loadingLogoBox(960.0F, 340.0F, 1.0F, kAspect);
    require(std::abs(box.width - kLoadingLogoWidth) < 1e-3F &&
                std::abs(box.x + box.width * 0.5F - 480.0F) < 1e-3F && box.y == 340.0F,
            "logo centred at its nominal width");
    require(std::abs(box.width / box.height - kAspect) < 1e-3F, "logo keeps its proportions");
    const auto narrow = loadingLogoBox(300.0F, 10.0F, 2.0F, kAspect);
    require(narrow.x >= 0.0F && narrow.x + narrow.width <= 300.0F &&
                std::abs(narrow.width - 300.0F * kLoadingLogoMaxShare) < 1e-3F,
            "logo never wider than a narrow screen");
    const auto large = loadingLogoBox(3840.0F, 0.0F, 2.0F, kAspect);
    require(std::abs(large.width - 2.0F * kLoadingLogoWidth) < 1e-3F, "logo grows with the scale");
    for (const auto &invalid :
         {loadingLogoBox(960.0F, 0.0F, 1.0F, 0.0F), loadingLogoBox(0.0F, 0.0F, 1.0F, kAspect),
          loadingLogoBox(960.0F, 0.0F, -1.0F, kAspect),
          loadingLogoBox(960.0F, 0.0F, 1.0F, std::numeric_limits<float>::quiet_NaN()),
          loadingLogoBox(960.0F, std::numeric_limits<float>::infinity(), 1.0F, kAspect)}) {
        require(invalid.width == 0.0F && invalid.height == 0.0F, "invalid values give no logo");
    }
}

} // namespace

/**
 * @brief Exécute la recette de l'écran de chargement.
 * @param none Aucun paramètre.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main() {
    try {
        checkInstantLoad();
        checkSlowLoad();
        checkTrainAndSteam();
        checkLogoBox();
        std::cout << "Loading screen: minimum duration, ring built piece by piece, monotonic "
                     "progress, train, steam, logo placement, fade: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
