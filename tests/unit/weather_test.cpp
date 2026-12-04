/**
 * @file weather_test.cpp
 * @brief Recette sans GPU de la météo (P8.B4) : pilotage manuel, épisodes automatiques à graine
 *        fixe, fondus, neige qui tient puis fond, sol qui sèche, voile de l'ambiance, gouttes et
 *        flocons ancrés dans le monde et poussés par le vent, clapotis, traces des roues dans la
 *        neige, prudence des voitures ; cycle des saisons et neige selon la saison (N4.3).
 */
#include "rendering/snow_tracks.hpp"
#include "rendering/weather_look.hpp"
#include "simulation/traffic.hpp"
#include "world/seasons.hpp"
#include "world/weather.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

/** @brief Pas de simulation de la recette, en secondes. */
constexpr double kStep{0.25};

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
 * @brief Fait avancer une météo pendant une durée, par pas fixes.
 * @param weather Météo à faire avancer.
 * @param seconds Durée totale, en secondes.
 * @return Aucun (void).
 */
void run(tinytracks::world::WeatherController &weather, double seconds) {
    for (double elapsed = 0.0; elapsed < seconds; elapsed += kStep) {
        weather.update(kStep);
    }
}

/**
 * @brief Vérifie le pilotage manuel : fondus, sol mouillé qui sèche, neige qui tient et fond.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkManual() {
    using namespace tinytracks::world;
    WeatherController weather;
    require(weather.current() == WeatherKind::Clear && weather.state().rain == 0.0,
            "fair weather at start");
    weather.setMode(WeatherMode::Rain);
    run(weather, 4.0);
    require(weather.state().rain > 0.4 && weather.state().rain < 0.6, "rain fades in");
    run(weather, 10.0);
    require(weather.state().rain == 1.0 && weather.state().wetness == 1.0, "full rain, wet ground");
    weather.setMode(WeatherMode::Clear);
    run(weather, 10.0);
    require(weather.state().rain == 0.0 && weather.state().wetness > 0.8, "rain stops, ground wet");
    run(weather, kWetDrySeconds);
    require(weather.state().wetness == 0.0, "ground dries");
    weather.setMode(WeatherMode::Snow);
    run(weather, 30.0);
    const double halfCover = weather.state().snowCover;
    require(halfCover > 0.2 && halfCover < 0.6, "snow settles progressively");
    run(weather, kSnowCoverSeconds);
    require(weather.state().snowCover == 1.0 && weather.state().rain == 0.0, "snow covers tops");
    weather.setMode(WeatherMode::Clear);
    run(weather, 20.0);
    require(weather.state().snow == 0.0 && weather.state().snowCover > 0.8, "snow stays a while");
    run(weather, kSnowMeltSeconds);
    require(weather.state().snowCover == 0.0, "snow melts");
    const auto before = weather.state().snowCover;
    weather.update(std::numeric_limits<double>::quiet_NaN());
    weather.update(-3.0);
    require(weather.state().snowCover == before && weather.remaining() == 0.0,
            "invalid durations ignored, no episode in manual mode");
}

/**
 * @brief Vérifie les épisodes automatiques : alternance d'éclaircies, de pluie et de neige,
 *        reproductible d'une partie à l'autre.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkAutomatic() {
    using namespace tinytracks::world;
    WeatherController first;
    WeatherController second;
    std::vector<WeatherKind> episodes{first.current()};
    for (int step = 0; step < static_cast<int>(3600.0 / kStep); ++step) {
        first.update(kStep);
        second.update(kStep);
        require(first.current() == second.current() &&
                    first.state().snowCover == second.state().snowCover,
                "same seed, same weather");
        if (first.current() != episodes.back()) {
            episodes.push_back(first.current());
        }
    }
    const auto count = [&](WeatherKind kind) { return std::ranges::count(episodes, kind); };
    require(count(WeatherKind::Rain) >= 2 && count(WeatherKind::Snow) >= 2,
            "an hour brings rain and snow");
    for (std::size_t index = 1; index < episodes.size(); ++index) {
        require((episodes[index] == WeatherKind::Clear) !=
                    (episodes[index - 1] == WeatherKind::Clear),
                "a shower always follows and precedes a clear spell");
    }
    WeatherController manual;
    manual.setMode(WeatherMode::Snow);
    manual.setMode(WeatherMode::Automatic);
    require(manual.current() == WeatherKind::Clear && manual.remaining() >= 120.0,
            "automatic mode restarts from a clear spell");
}

/**
 * @brief Compte les épisodes de pluie et de neige de dix heures de météo automatique.
 * @param snowShare Part de neige réglée avant le premier épisode.
 * @return Nombre d'épisodes de pluie puis de neige.
 */
std::pair<int, int> countShowers(double snowShare) {
    using namespace tinytracks::world;
    WeatherController weather;
    weather.setSnowShare(snowShare);
    int rain = 0;
    int snow = 0;
    WeatherKind previous = weather.current();
    for (int step = 0; step < static_cast<int>(36000.0 / kStep); ++step) {
        weather.update(kStep);
        if (weather.current() != previous) {
            previous = weather.current();
            rain += previous == WeatherKind::Rain ? 1 : 0;
            snow += previous == WeatherKind::Snow ? 1 : 0;
        }
    }
    return {rain, snow};
}

/**
 * @brief Vérifie le cycle des saisons (N4.3) : avancée avec les journées, saison figée rejointe
 *        en douceur, lien avec la neige de la météo.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSeasons() {
    using namespace tinytracks::world;
    SeasonClock clock;
    require(clock.season() == Season::Spring && clock.position() == kStartSeasonPosition,
            "the game starts in spring");
    // Journées du jeu : une saison toutes les kSeasonDays journées, l'année boucle.
    clock.update(kSeasonDays * 0.5, 0.0, std::nullopt);
    require(clock.season() == Season::Summer && std::abs(clock.position() - 1.0) < 1e-12,
            "one day later, summer begins");
    for (int day = 0; day < 4; ++day) {
        clock.update(1.0, 0.0, std::nullopt);
    }
    require(clock.season() == Season::Winter, "four days later, winter");
    clock.update(kSeasonDays, 0.0, std::nullopt);
    require(clock.season() == Season::Spring && std::abs(clock.position() - 1.0) > 0.5,
            "the year loops back to spring");
    // Temps arrêté ou valeurs absurdes : rien ne bouge.
    const double still = clock.position();
    clock.update(0.0, 10.0, std::nullopt);
    clock.update(std::numeric_limits<double>::quiet_NaN(), 1.0, std::nullopt);
    clock.update(-3.0, 1.0, std::nullopt);
    require(clock.position() == still, "frozen time keeps the season");
    // Saison figée : rejointe par le plus court chemin, en kSeasonBlendSeconds par saison.
    clock.jumpTo(0.5);
    clock.update(100.0, kSeasonBlendSeconds * 0.5, Season::Summer);
    require(std::abs(clock.position() - 1.0) < 1e-9, "half way to the summer, days ignored");
    clock.update(0.0, kSeasonBlendSeconds, Season::Summer);
    require(std::abs(clock.position() - 1.5) < 1e-9 && clock.season() == Season::Summer,
            "summer reached and held");
    clock.update(0.0, 60.0, Season::Summer);
    require(std::abs(clock.position() - 1.5) < 1e-9, "a frozen season stays put");
    clock.jumpTo(0.25);
    clock.update(0.0, kSeasonBlendSeconds * 0.5, Season::Winter);
    require(std::abs(clock.position() - 3.75) < 1e-9, "spring to winter goes backwards");
    clock.update(0.0, 100.0, Season::Winter);
    require(std::abs(clock.position() - 3.5) < 1e-9, "winter reached");
    require(wrapSeasonPosition(-0.25) == 3.75 && wrapSeasonPosition(8.5) == 0.5 &&
                wrapSeasonPosition(std::numeric_limits<double>::infinity()) ==
                    kStartSeasonPosition &&
                seasonAt(3.999) == Season::Winter && seasonAt(4.0) == Season::Spring &&
                seasonName(Season::Autumn) == "autumn",
            "positions wrap around the year");
    // Neige : plus fréquente en hiver, jamais en été ; la part 0,5 garde la météo d'avant.
    require(seasonSnowShare(Season::Summer) == 0.0 &&
                seasonSnowShare(Season::Winter) > seasonSnowShare(Season::Autumn) &&
                seasonSnowShare(Season::Winter) > 0.5,
            "snow shares by season");
    const auto [summerRain, summerSnow] = countShowers(seasonSnowShare(Season::Summer));
    const auto [winterRain, winterSnow] = countShowers(seasonSnowShare(Season::Winter));
    require(summerSnow == 0 && summerRain > 10, "no snow in summer");
    require(winterSnow > 2 * winterRain, "mostly snow in winter");
    WeatherController reference;
    WeatherController halved;
    halved.setSnowShare(0.5);
    halved.setSnowShare(std::numeric_limits<double>::quiet_NaN());
    for (int step = 0; step < static_cast<int>(7200.0 / kStep); ++step) {
        reference.update(kStep);
        halved.update(kStep);
        require(reference.current() == halved.current(), "half share, same episodes as before");
    }
}

/**
 * @brief Vérifie le voile de l'ambiance.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkLook() {
    using namespace tinytracks::rendering;
    Ambience day{};
    day.sunColor = {1.0F, 0.9F, 0.8F};
    day.skyColor = {0.6F, 0.65F, 0.75F};
    day.groundColor = {0.4F, 0.35F, 0.3F};
    day.saturation = 1.1F;
    day.contrast = 1.05F;
    day.tint = {1.0F, 1.0F, 1.0F};
    const auto clear = applyWeather(day, 0.0, 0.0, 0.0, 0.0);
    require(clear.sunColor.r == day.sunColor.r && clear.shadowStrength == 1.0F &&
                clear.skyColor.b == day.skyColor.b && clear.snowCover == 0.0F,
            "fair weather leaves the light unchanged");
    const auto rain = applyWeather(day, 1.0, 0.0, 0.0, 0.7);
    require(rain.sunColor.r < 0.6F && rain.shadowStrength < 0.3F && rain.saturation < 1.0F &&
                rain.wetness == 0.7F,
            "rain veils the sun, softens shadows and dulls colours");
    Ambience night = day;
    night.skyColor = {0.05F, 0.07F, 0.14F};
    const auto rainyNight = applyWeather(night, 1.0, 0.0, 0.0, 0.0);
    require(rainyNight.skyColor.g <= night.skyColor.g + 0.01F, "rain does not light the night");
    const auto snow = applyWeather(day, 0.0, 1.0, 2.0, std::numeric_limits<double>::quiet_NaN());
    require(snow.snowCover == 1.0F && snow.wetness == 0.0F &&
                snow.groundColor.b > day.groundColor.b,
            "snow brightens the ground light, values bounded");
}

/**
 * @brief Vérifie le vent : léger par beau temps, fort sous la pluie, variable mais
 *        reproductible.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkWind() {
    using namespace tinytracks::world;
    const auto speed = [](const WeatherState &state) {
        return std::hypot(state.windX, state.windZ);
    };
    WeatherController calm;
    run(calm, 30.0);
    WeatherController stormy;
    stormy.setMode(WeatherMode::Rain);
    run(stormy, 30.0);
    require(speed(calm.state()) > 0.3 && speed(calm.state()) < 1.5, "light breeze in fair weather");
    require(speed(stormy.state()) > 3.0 * speed(calm.state()), "wind rises with the rain");
    WeatherController twin;
    twin.setMode(WeatherMode::Rain);
    run(twin, 30.0);
    require(twin.state().windX == stormy.state().windX, "same wind from one game to the next");
    double low = 1e9;
    double high = 0.0;
    for (int step = 0; step < 240; ++step) {
        stormy.update(kStep);
        low = std::min(low, speed(stormy.state()));
        high = std::max(high, speed(stormy.state()));
    }
    require(high - low > 0.5, "gusts");
}

/**
 * @brief Vérifie les gouttes, les clapotis et les flocons : nombre, zone, chute, dérive due au
 *        vent et ancrage dans le monde.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkParticles() {
    using namespace tinytracks;
    using namespace tinytracks::rendering;
    const FallArea still{{3.0, 0.0, -2.0}, 10.0, 0.0, 0.0};
    const auto &center = still.center;
    require(rainDrops(0.0, 1.0, still).empty() && rainSplashes(0.0, 1.0, still).empty(),
            "no rain, no drop, no splash");
    const auto drops = rainDrops(1.0, 1.0, still);
    require(drops.size() == kMaxRainDrops &&
                snowFlakes(0.5, 1.0, still).size() == kMaxSnowFlakes / 2,
            "count follows intensity");
    require(std::ranges::all_of(drops,
                                [&](const WeatherParticle &drop) {
                                    return std::abs(drop.position.x - center.x) <= 10.0 &&
                                           std::abs(drop.position.z - center.z) <= 10.0 &&
                                           drop.position.y >= 0.0 &&
                                           drop.position.y <= kWeatherCeiling;
                                }),
            "drops inside the window, above the ground");
    const auto later = rainDrops(1.0, 1.02, still);
    int falling = 0;
    for (std::size_t index = 0; index < drops.size(); ++index) {
        falling += later[index].position.y < drops[index].position.y ? 1 : 0;
    }
    require(falling > static_cast<int>(drops.size()) * 9 / 10, "drops fall");
    // Vent d'est : en tombant, les gouttes dérivent vers +X (hors retour au bord de la fenêtre).
    const FallArea windy{center, 10.0, 4.0, 0.0};
    const auto pushed = rainDrops(1.0, 1.0, windy);
    const auto pushedLater = rainDrops(1.0, 1.02, windy);
    int drifting = 0;
    for (std::size_t index = 0; index < pushed.size(); ++index) {
        const double dx = pushedLater[index].position.x - pushed[index].position.x;
        drifting += dx > 0.0 && dx < 1.0 ? 1 : 0;
    }
    require(drifting > static_cast<int>(pushed.size()) * 8 / 10, "the wind pushes the rain");
    // Clapotis : environ kSplashSeconds / durée de chute des gouttes, au sol, dans la zone.
    const auto splashes = rainSplashes(1.0, 1.0, windy);
    const double expected = kSplashSeconds / (kWeatherCeiling / kRainSpeed) * kMaxRainDrops;
    require(std::abs(static_cast<double>(splashes.size()) - expected) < 0.25 * expected,
            "a share of the drops splash at any time");
    require(std::ranges::all_of(splashes,
                                [&](const RainSplash &splash) {
                                    return splash.position.y == center.y && splash.age >= 0.0F &&
                                           splash.age < 1.0F &&
                                           std::abs(splash.position.x - center.x) <= 10.0 &&
                                           std::abs(splash.position.z - center.z) <= 10.0;
                                }),
            "splashes on the ground, inside the window");
    // Chaque goutte a sa vitesse, sa traînée et son opacité ; les flocons varient davantage.
    const auto [slowest, fastest] = std::ranges::minmax_element(
        drops, {}, [](const WeatherParticle &drop) { return drop.speed; });
    const auto [faintest, boldest] = std::ranges::minmax_element(
        drops, {}, [](const WeatherParticle &drop) { return drop.alpha; });
    require(slowest->speed < 0.85 * kRainSpeed && fastest->speed > 1.15 * kRainSpeed &&
                fastest->size > slowest->size && faintest->alpha < 0.45F && boldest->alpha > 0.9F,
            "drops differ in speed, streak length and opacity");
    const auto snowfall = snowFlakes(1.0, 2.0, still);
    const auto [smallest, largest] = std::ranges::minmax_element(
        snowfall, {}, [](const WeatherParticle &flake) { return flake.size; });
    const auto small = std::ranges::count_if(
        snowfall, [](const WeatherParticle &flake) { return flake.size < 0.12F; });
    require(largest->size > 2.5F * smallest->size &&
                small > static_cast<long long>(snowfall.size() / 2),
            "flakes of varied sizes, mostly small");
    require(std::ranges::all_of(
                rainSplashes(1.0, 1.0, still),
                [](const RainSplash &splash) { return splash.seed >= 0.0F && splash.seed < 1.0F; }),
            "each splash has its own droplet direction");
    // La fenêtre se déplace d'une unité : les flocons gardent leur place dans le monde, seuls
    // ceux du bord changent.
    const auto flakes = snowFlakes(1.0, 5.0, still);
    const auto shifted = snowFlakes(1.0, 5.0, {{center.x + 1.0, 0.0, center.z}, 10.0, 0.0, 0.0});
    int kept = 0;
    for (std::size_t index = 0; index < flakes.size(); ++index) {
        kept += std::abs(flakes[index].position.x - shifted[index].position.x) < 1e-9 ? 1 : 0;
    }
    require(kept > static_cast<int>(flakes.size()) * 8 / 10, "flakes anchored in the world");
    require(rainDrops(1.0, std::numeric_limits<double>::infinity(), still).empty() &&
                snowFlakes(1.0, 1.0, {center, 0.0, 0.0, 0.0}).empty() &&
                rainSplashes(1.0, 1.0, {center, 10.0, std::nan(""), 0.0}).empty(),
            "invalid inputs give nothing");
    // N1.1 : les variantes à liste réutilisée donnent exactement les mêmes particules et vident
    // d'abord leur liste, dont la capacité est conservée.
    std::vector<WeatherParticle> reused(3);
    rainDropsInto(1.0, 1.0, windy, reused);
    const auto capacity = reused.capacity();
    require(reused.size() == pushed.size() &&
                std::ranges::equal(reused, pushed,
                                   [](const WeatherParticle &a, const WeatherParticle &b) {
                                       return a.position.x == b.position.x &&
                                              a.position.y == b.position.y &&
                                              a.position.z == b.position.z && a.size == b.size &&
                                              a.alpha == b.alpha && a.speed == b.speed;
                                   }),
            "reused drop list matches rainDrops");
    snowFlakesInto(1.0, 5.0, still, reused);
    require(reused.size() == flakes.size() && reused.capacity() >= capacity &&
                reused.front().position.x == flakes.front().position.x,
            "reused flake list matches snowFlakes");
    std::vector<RainSplash> reusedSplashes(2);
    rainSplashesInto(1.0, 1.0, windy, reusedSplashes);
    require(reusedSplashes.size() == splashes.size() &&
                reusedSplashes.back().position.x == splashes.back().position.x,
            "reused splash list matches rainSplashes");
    rainDropsInto(1.0, 1.0, {center, 0.0, 0.0, 0.0}, reused);
    require(reused.empty(), "invalid area clears the reused list");
}

/**
 * @brief Vérifie les traces dans la neige : sillon continu, bord intact, rebouchage par la
 *        neige qui tombe, fonte, lignes à envoyer au GPU.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSnowTracks() {
    using namespace tinytracks::rendering;
    SnowTrackMap map(64.0);
    require(!map.hasTracks() && map.takeDirtyRows().count == 0, "fresh snow");
    map.stampSegment(-3.0, 1.0, 3.0, 1.0, 0.06);
    require(map.hasTracks() && map.at(0.0, 1.0) == 255 && map.at(-2.9, 1.0) == 255 &&
                map.at(2.5, 1.0) == 255,
            "continuous rut along the wheel");
    require(map.at(0.0, 1.3) == 0 && map.at(4.0, 1.0) == 0, "snow intact beside the rut");
    const auto rows = map.takeDirtyRows();
    require(rows.count > 0 && rows.count < 8 && map.takeDirtyRows().count == 0,
            "only the rows of the rut go to the GPU, once");
    map.stamp(100.0, 0.0, 0.06);
    map.stamp(0.0, 0.0, std::numeric_limits<double>::quiet_NaN());
    require(map.takeDirtyRows().count == 0, "off-board and invalid stamps ignored");
    map.refill(10.0, 0.0);
    require(map.at(0.0, 1.0) == 255, "no snowfall, the rut stays");
    for (int step = 0; step < 4 * 20; ++step) {
        map.refill(kStep, 1.0);
    }
    const auto half = map.at(0.0, 1.0);
    require(half > 60 && half < 200, "falling snow fills the rut progressively");
    for (int step = 0; step < 4 * static_cast<int>(kSnowTrackRefillSeconds); ++step) {
        map.refill(kStep, 1.0);
    }
    require(map.at(0.0, 1.0) == 0 && !map.hasTracks(), "rut filled again");
    map.stamp(1.0, 1.0, 0.2);
    map.clear();
    require(map.at(1.0, 1.0) == 0 && !map.hasTracks() &&
                map.takeDirtyRows().count == kSnowTrackResolution,
            "melting erases every track and refreshes the whole texture");
}

/**
 * @brief Vérifie la prudence des voitures.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCaution() {
    using tinytracks::simulation::weatherCaution;
    require(weatherCaution(0.0, 0.0) == 1.0, "full speed in fair weather");
    require(std::abs(weatherCaution(1.0, 0.0) - 0.7) < 1e-12, "slower in the rain");
    require(std::abs(weatherCaution(0.0, 1.0) - 0.55) < 1e-12, "slower still in the snow");
    require(weatherCaution(1.0, 1.0) == 0.5 &&
                weatherCaution(std::numeric_limits<double>::quiet_NaN(), 0.0) == 1.0,
            "bounded caution");
}

} // namespace

/**
 * @brief Exécute la recette de la météo.
 * @param none Aucun paramètre.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main() {
    try {
        checkManual();
        checkAutomatic();
        checkLook();
        checkWind();
        checkParticles();
        checkSnowTracks();
        checkCaution();
        checkSeasons();
        std::cout << "Weather: manual rain and snow, fades, settling and melting snow, drying "
                     "ground, seeded episodes, veil, wind, particles, splashes, snow tracks, "
                     "careful cars, seasons: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
