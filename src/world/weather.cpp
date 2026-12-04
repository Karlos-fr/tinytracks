/**
 * @file weather.cpp
 * @brief Implémente la météo du monde : épisodes automatiques, fondus, vent, neige tenue sur le
 *        dessus des objets, séchage.
 */
#include "world/weather.hpp"

#include <algorithm>
#include <cmath>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/**
 * @brief Règle la part de neige des intempéries automatiques (N4.3, selon la saison).
 * @param share Part de 0 (jamais de neige) à 1 (toujours) ; bornée, ignorée si non finie.
 * @return Aucun (void).
 */
void WeatherController::setSnowShare(double share) noexcept {
    if (std::isfinite(share)) {
        snowShare_ = std::clamp(share, 0.0, 1.0);
    }
}

/**
 * @brief Choisit le pilotage.
 * @param mode Pilotage voulu.
 * @return Aucun (void).
 */
void WeatherController::setMode(WeatherMode mode) noexcept {
    if (mode == mode_) {
        return;
    }
    mode_ = mode;
    switch (mode) {
    case WeatherMode::Clear:
        kind_ = WeatherKind::Clear;
        break;
    case WeatherMode::Rain:
        kind_ = WeatherKind::Rain;
        break;
    case WeatherMode::Snow:
        kind_ = WeatherKind::Snow;
        break;
    case WeatherMode::Automatic:
        // Le mode automatique repart d'une éclaircie.
        kind_ = WeatherKind::Clear;
        remaining_ = 120.0 + 120.0 * random();
        break;
    }
}

/**
 * @brief Tire un réel pseudo-aléatoire dans [0, 1).
 * @param none Aucun paramètre.
 * @return Réel tiré.
 */
double WeatherController::random() noexcept {
    seed_ ^= seed_ << 13U;
    seed_ ^= seed_ >> 7U;
    seed_ ^= seed_ << 17U;
    return static_cast<double>(seed_ >> 11U) / 9007199254740992.0;
}

/**
 * @brief Commence l'épisode automatique suivant.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void WeatherController::nextEpisode() noexcept {
    if (kind_ != WeatherKind::Clear) {
        kind_ = WeatherKind::Clear;
        remaining_ = 150.0 + 150.0 * random();
        return;
    }
    // Pluie sous 1 - part de neige : avec la part 0,5, même suite d'épisodes qu'avant N4.3.
    kind_ = random() < 1.0 - snowShare_ ? WeatherKind::Rain : WeatherKind::Snow;
    remaining_ = 90.0 + 90.0 * random();
}

/**
 * @brief Fait avancer la météo.
 * @param seconds Durée écoulée, en secondes.
 * @return Aucun (void).
 */
void WeatherController::update(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return;
    }
    if (mode_ == WeatherMode::Automatic) {
        remaining_ -= seconds;
        if (remaining_ <= 0.0) {
            nextEpisode();
        }
    }
    const double fade = seconds / kWeatherFadeSeconds;
    const auto approach = [fade](double value, double target) {
        return value < target ? std::min(target, value + fade) : std::max(target, value - fade);
    };
    state_.rain = approach(state_.rain, kind_ == WeatherKind::Rain ? 1.0 : 0.0);
    state_.snow = approach(state_.snow, kind_ == WeatherKind::Snow ? 1.0 : 0.0);
    // Vent : direction dominante qui oscille lentement, force qui suit l'averse, rafales.
    clock_ += seconds;
    const double heading = windHeading_ + 0.45 * std::sin(clock_ * 0.043);
    const double gust = 1.0 + 0.25 * std::sin(clock_ * 0.61) + 0.15 * std::sin(clock_ * 1.73 + 1.0);
    const double strength = (kCalmWind + kRainWind * state_.rain + kSnowWind * state_.snow) * gust;
    state_.windX = strength * std::cos(heading);
    state_.windZ = strength * std::sin(heading);
    // La neige tient pendant qu'elle tombe et fond ensuite ; la pluie la fait fondre jusqu'à trois
    // fois plus vite.
    if (state_.snow > 0.05) {
        state_.snowCover =
            std::min(1.0, state_.snowCover + seconds * state_.snow / kSnowCoverSeconds);
    } else {
        const double melt = (1.0 + 2.0 * state_.rain) * seconds / kSnowMeltSeconds;
        state_.snowCover = std::max(0.0, state_.snowCover - melt);
    }
    if (state_.rain > 0.05) {
        state_.wetness =
            std::min(1.0, state_.wetness + seconds * state_.rain / kWeatherFadeSeconds);
    } else {
        state_.wetness = std::max(0.0, state_.wetness - seconds / kWetDrySeconds);
    }
}

} // namespace tinytracks::world
