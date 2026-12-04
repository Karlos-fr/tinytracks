/**
 * @file world_life.cpp
 * @brief Implémente le monde vivant : pas fixes de la météo et de la circulation, lumières,
 *        barrières, heure du jour, voitures et traces dans la neige de chaque image.
 */
#include "app/world_life.hpp"

#include "app/render_preferences.hpp"
#include "core/math_utils.hpp"
#include "railway/decor.hpp"
#include "railway/rail_pose.hpp"
#include "railway/road.hpp"
#include "rendering/weather_look.hpp"
#include "world/level_crossing.hpp"
#include "world/traffic_light.hpp"
#include "world/trees.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace {

/**
 * @brief Traduit le réglage de saison du joueur en saison figée du monde.
 * @param season Réglage du joueur.
 * @return Saison figée, ou absence en mode automatique.
 */
std::optional<tinytracks::world::Season>
frozenSeason(tinytracks::settings::Season season) noexcept {
    using tinytracks::settings::Season;
    switch (season) {
    case Season::Spring:
        return tinytracks::world::Season::Spring;
    case Season::Summer:
        return tinytracks::world::Season::Summer;
    case Season::Autumn:
        return tinytracks::world::Season::Autumn;
    case Season::Winter:
        return tinytracks::world::Season::Winter;
    case Season::Automatic:
        break;
    }
    return std::nullopt;
}

} // namespace

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Repart d'une circulation vide et de guirlandes en mode automatique.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void WorldLife::reset() {
    traffic_ = {};
    garlands_.clear();
    exhausts_.clear();
    crash_.reset();
}

/**
 * @brief Remet à zéro le temps du monde et l'horloge des barrières quand le circuit est
 *        remplacé : le temps d'animation de la session repart lui aussi de zéro.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void WorldLife::forgetCircuit() noexcept {
    worldSeconds_ = 0.0;
    // Sans cela, barrières, heure et traces resteraient figées jusqu'à rattraper l'ancien temps.
    barrierClock_ = 0.0;
}

/**
 * @brief Remplace les effets des guirlandes.
 * @param garlands Effets par décor ; les décors absents reviennent au mode automatique.
 * @return Aucun (void).
 */
void WorldLife::restoreGarlands(
    std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands) {
    garlands_.clear();
    for (const auto &[decor, mode] : garlands) {
        garlands_[decor.value] = mode;
    }
}

/**
 * @brief Liste les effets de guirlande hors du mode automatique.
 * @param none Aucun paramètre.
 * @return Paires (décor, effet), dans l'ordre des identifiants.
 */
std::vector<std::pair<core::InstanceId, world::GarlandMode>> WorldLife::savedGarlands() const {
    std::vector<std::pair<core::InstanceId, world::GarlandMode>> list;
    for (const auto &[id, mode] : garlands_) {
        if (mode != world::GarlandMode::Auto) {
            list.emplace_back(core::InstanceId{id}, mode);
        }
    }
    return list;
}

/**
 * @brief Passe la guirlande d'un décor à l'effet suivant.
 * @param decor Décor dont le boîtier a été cliqué.
 * @return Nouvel effet de la guirlande.
 */
world::GarlandMode WorldLife::cycleGarland(core::InstanceId decor) {
    auto &mode = garlands_[decor.value];
    mode = world::nextGarlandMode(mode);
    return mode;
}

/**
 * @brief Ajoute une voiture sur la route visée, ou retire celle qui s'y trouve.
 * @param x Abscisse du point visé sur la chaussée, en unités du monde.
 * @param z Ordonnée Z du point visé sur la chaussée, en unités du monde.
 * @return Aucun (void).
 */
void WorldLife::toggleCarAt(double x, double z) {
    if (!traffic_.removeCarAt(x, z)) {
        static_cast<void>(traffic_.addCarAt(x, z));
    }
}

/**
 * @brief Fait avancer d'un pas fixe le temps du monde, la météo puis les voitures.
 * @param seconds Durée du pas fixe, en secondes.
 * @param editor Circuit courant.
 * @param weather Météo choisie par le joueur.
 * @return Aucun (void).
 */
void WorldLife::step(double seconds, const editor::EditorController &editor,
                     settings::Weather weather) {
    worldSeconds_ += seconds;
    stepWeather(seconds, weather);
    stepTraffic(seconds, editor);
}

/**
 * @brief Fait avancer la météo d'un pas fixe et règle la prudence des conducteurs.
 * @param seconds Durée du pas fixe, en secondes.
 * @param weather Météo choisie par le joueur.
 * @return Aucun (void).
 */
void WorldLife::stepWeather(double seconds, settings::Weather weather) {
    world::WeatherMode mode = world::WeatherMode::Automatic;
    switch (weather) {
    case settings::Weather::Clear:
        mode = world::WeatherMode::Clear;
        break;
    case settings::Weather::Rain:
        mode = world::WeatherMode::Rain;
        break;
    case settings::Weather::Snow:
        mode = world::WeatherMode::Snow;
        break;
    case settings::Weather::Automatic:
        break;
    }
    weather_.setMode(mode);
    // N4.3 : neige plus fréquente en hiver, absente en été.
    weather_.setSnowShare(world::seasonSnowShare(seasons_.season()));
    weather_.update(seconds);
    const auto &sky = weather_.state();
    traffic_.setCaution(simulation::weatherCaution(sky.rain, sky.snow));
}

/**
 * @brief Fait circuler les voitures d'un pas fixe.
 * @param seconds Durée du pas fixe, en secondes.
 * @param editor Circuit courant.
 * @return Aucun (void).
 */
void WorldLife::stepTraffic(double seconds, const editor::EditorController &editor) {
    if (traffic_.sync(editor.catalog(), editor.rails())) {
        static_cast<void>(traffic_.populate());
    }
    std::vector<core::InstanceId> closed;
    for (const auto &[id, closure] : barrierClosure_) {
        if (closure > 0.0) {
            closed.push_back(core::InstanceId{id});
        }
    }
    traffic_.step(seconds, worldSeconds_, closed);
}

/**
 * @brief Fait avancer les animations de l'image et prépare les vues du monde.
 * @param editor Circuit courant.
 * @param vehicles Éléments du train à l'image.
 * @param lifted Pièces en main.
 * @param animationSeconds Temps réel cumulé des animations, en secondes.
 * @param current Réglages du joueur.
 * @param steam Locomotives à vapeur à cette image, qui fument (N2.4).
 * @return Aucun (void).
 */
void WorldLife::update(const editor::EditorController &editor,
                       std::span<const core::VehicleInstance> vehicles,
                       std::span<const rendering::LiftedRail> lifted, double animationSeconds,
                       const settings::Settings &current, std::span<const SteamSource> steam) {
    // Durée écoulée depuis l'image précédente, pour les lisses, l'heure et les traces.
    const double elapsed = std::max(0.0, animationSeconds - barrierClock_);
    barrierClock_ = animationSeconds;
    updateWorldLights(editor, vehicles, lifted, animationSeconds, elapsed);
    advanceDayClock(elapsed, current);
    updateCarViews(animationSeconds);
    updateSnowTracks(elapsed);
    updateExhaust(elapsed, steam);
    appendCrashViews();
    updateTrees(editor, animationSeconds);
}

/**
 * @brief Prépare la vue de chaque arbre posé : variante et variété tirées de sa graine (N4.2),
 *        aspect de la saison, neige de la météo, balancement dans le vent, feuilles et pétales
 *        qui tombent (N4.4).
 * @param editor Circuit courant.
 * @param animationSeconds Temps réel cumulé des animations, en secondes.
 * @return Aucun (void).
 */
void WorldLife::updateTrees(const editor::EditorController &editor, double animationSeconds) {
    treeViews_.clear();
    fallingLeaves_.clear();
    leafViews_.clear();
    previewTree_.reset();
    const auto byte = [](double value) {
        return static_cast<std::uint8_t>(std::lround(core::clamp01(value) * 255.0));
    };
    const auto &sky = weather_.state();
    // Vue d'un arbre posé ou de l'aperçu ; seuls les arbres posés laissent tomber des feuilles.
    const auto describeTree = [&](const railway::PlacedRail &rail, world::TreeSpecies species,
                                  bool falls) {
        const auto shape = world::treeShape(species, rail.seed);
        auto look = world::seasonalLook(species, shape, seasons_.position());
        // Neige de la météo ajoutée à celle de la saison. Sur les branches nues d'un feuillu,
        // la neige ne peut pas se rassembler vers le houppier sans flotter : elle est posée ou
        // non, arbre par arbre (le décalage de saison de chacun étale l'apparition).
        look.snow = std::max(look.snow, sky.snowCover);
        if (!world::treeTraits(species).evergreen) {
            look.snow = look.snow >= 0.5 ? 1.0 : 0.0;
        }
        const auto sway = world::treeSway(species, shape, sky.windX, sky.windZ, animationSeconds);
        if (falls) {
            world::FallingSource source;
            source.x = static_cast<double>(rail.pose.x) / static_cast<double>(railway::kPoseScale);
            source.z = static_cast<double>(rail.pose.z) / static_cast<double>(railway::kPoseScale);
            source.y = railway::plateHeight(static_cast<double>(rail.pose.altitude));
            source.species = species;
            source.seed = rail.seed;
            source.shape = shape;
            source.look = look;
            world::appendFallingLeaves(source, animationSeconds, sky.windX, sky.windZ,
                                       fallingLeaves_);
        }
        rendering::TreeView view;
        view.species = static_cast<std::uint8_t>(species);
        view.variant = static_cast<std::uint8_t>(shape.variant);
        view.yaw = static_cast<float>(shape.yaw);
        view.tilt = static_cast<float>(shape.tilt);
        view.tiltHeading = static_cast<float>(shape.tiltHeading);
        view.height = static_cast<float>(shape.height);
        view.spread = static_cast<float>(shape.spread);
        view.leafColor = {byte(look.leafColor.red), byte(look.leafColor.green),
                          byte(look.leafColor.blue)};
        view.leaves = static_cast<float>(look.leaves);
        view.blossom = static_cast<float>(look.blossom);
        view.fruit = static_cast<float>(look.fruit);
        view.snow = static_cast<float>(look.snow);
        view.carpet = static_cast<float>(look.carpet);
        view.carpetColor = {byte(look.carpetColor.red), byte(look.carpetColor.green),
                            byte(look.carpetColor.blue)};
        view.swayX = static_cast<float>(sway.x);
        view.swayZ = static_cast<float>(sway.z);
        return view;
    };
    const auto rails = editor.rails();
    for (std::size_t index = 0; index < rails.size(); ++index) {
        if (const auto species = world::treeSpeciesOf(rails[index].type.value)) {
            auto view = describeTree(rails[index], *species, true);
            view.rail = index;
            treeViews_.push_back(view);
        }
    }
    // Aperçu (N4.5) : l'arbre exact du prochain tap, à l'aspect de la saison.
    if (const auto &preview = editor.preview()) {
        if (const auto species = world::treeSpeciesOf(preview->type.value)) {
            previewTree_ = describeTree(*preview, *species, false);
        }
    }
    for (const auto &leaf : fallingLeaves_) {
        leafViews_.push_back({static_cast<float>(leaf.x), static_cast<float>(leaf.y),
                              static_cast<float>(leaf.z), byte(leaf.color.red),
                              byte(leaf.color.green), byte(leaf.color.blue),
                              static_cast<float>(leaf.spin), static_cast<float>(leaf.size)});
    }
}

/**
 * @brief Fait avancer les effets des déraillements.
 * @param seconds Durée simulée écoulée, en secondes.
 * @param impacts Chocs survenus pendant ces pas.
 * @param wrecks Véhicules déraillés.
 * @return Aucun (void).
 */
void WorldLife::stepCrash(double seconds, std::span<const simulation::WreckImpact> impacts,
                          std::span<const simulation::Wreck> wrecks) {
    crash_.update(seconds, impacts, wrecks);
}

/**
 * @brief Donne le décalage de la secousse de la caméra après un choc.
 * @param animationSeconds Temps réel cumulé des animations, en secondes.
 * @return Décalage sans unité, nul au calme.
 */
core::Vec3 WorldLife::shakeOffset(double animationSeconds) const noexcept {
    return crash_.shakeOffset(animationSeconds);
}

/**
 * @brief Ajoute les particules des déraillements aux bouffées et aux ampoules de l'image.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void WorldLife::appendCrashViews() {
    using simulation::CrashParticleKind;
    for (const auto &particle : crash_.particles()) {
        const double life = std::clamp(particle.age / particle.lifetime, 0.0, 1.0);
        const auto x = static_cast<float>(particle.position.x);
        const auto y = static_cast<float>(particle.position.y);
        const auto z = static_cast<float>(particle.position.z);
        switch (particle.kind) {
        case CrashParticleKind::Dust:
        case CrashParticleKind::Steam: {
            // Nuage qui gonfle et pâlit ; la poussière retombe plus vite que la vapeur.
            const bool dust = particle.kind == CrashParticleKind::Dust;
            const double fade = (1.0 - life) * (1.0 - life);
            smokeViews_.push_back({x, y, z, static_cast<float>(particle.size * (1.0 + 1.8 * life)),
                                   static_cast<float>((dust ? 0.55 : 0.7) * fade), !dust, dust});
            break;
        }
        case CrashParticleKind::Spark: {
            // Étincelle orangée qui jaunit puis s'éteint.
            const auto glow = static_cast<float>(1.0 - life);
            bulbViews_.push_back({x, y, z, 255, static_cast<std::uint8_t>(150 + 80 * (1.0 - life)),
                                  60, glow, static_cast<float>(particle.size)});
            break;
        }
        case CrashParticleKind::Debris: {
            // Éclat éteint, de la couleur d'une caisse : rouge, bois ou gris.
            constexpr std::array<std::array<std::uint8_t, 3>, 3> kShades{
                {{196, 70, 58}, {150, 108, 70}, {120, 124, 130}}};
            const auto &shade =
                kShades[std::min<std::size_t>(2, static_cast<std::size_t>(particle.shade * 3.0))];
            bulbViews_.push_back(
                {x, y, z, shade[0], shade[1], shade[2], 0.0F, static_cast<float>(particle.size)});
            break;
        }
        }
    }
}

/**
 * @brief Fait vivre la fumée et la vapeur des locomotives à vapeur et prépare leurs vues.
 * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
 * @param steam Locomotives à vapeur à cette image.
 * @return Aucun (void).
 */
void WorldLife::updateExhaust(double elapsed, std::span<const SteamSource> steam) {
    const auto &sky = weather_.state();
    for (const auto &source : steam) {
        if (std::ranges::find(exhausts_, source.id,
                              &std::pair<core::InstanceId, simulation::SteamExhaust>::first) ==
            exhausts_.end()) {
            exhausts_.emplace_back(source.id, simulation::SteamExhaust{});
        }
    }
    for (auto &[id, exhaust] : exhausts_) {
        const auto source = std::ranges::find(steam, id, &SteamSource::id);
        exhaust.update(elapsed, source == steam.end() ? nullptr : &source->input, sky.windX,
                       sky.windZ);
    }
    // L'échappement d'une locomotive disparue est oublié quand sa dernière bouffée s'est éteinte.
    std::erase_if(exhausts_, [steam](const auto &entry) {
        return entry.second.puffs().empty() &&
               std::ranges::find(steam, entry.first, &SteamSource::id) == steam.end();
    });
    smokeViews_.clear();
    for (const auto &entry : exhausts_) {
        for (const auto &puff : entry.second.puffs()) {
            smokeViews_.push_back({static_cast<float>(puff.position.x),
                                   static_cast<float>(puff.position.y),
                                   static_cast<float>(puff.position.z),
                                   static_cast<float>(simulation::puffRadius(puff)),
                                   static_cast<float>(simulation::puffOpacity(puff)),
                                   puff.kind == simulation::PuffKind::Steam});
        }
    }
}

/**
 * @brief Prépare les lumières de l'image et fait avancer les barrières.
 * @param editor Circuit courant.
 * @param vehicles Éléments du train à l'image.
 * @param lifted Pièces en main.
 * @param animationSeconds Temps réel cumulé des animations, en secondes.
 * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
 * @return Aucun (void).
 */
void WorldLife::updateWorldLights(const editor::EditorController &editor,
                                  std::span<const core::VehicleInstance> vehicles,
                                  std::span<const rendering::LiftedRail> lifted,
                                  double animationSeconds, double elapsed) {
    bulbViews_.clear();
    barrierViews_.clear();
    lampViews_.clear();
    auto &positions = vehiclePositions_;
    positions.clear();
    for (const auto &vehicle : vehicles) {
        positions.push_back({vehicle.x, vehicle.y, vehicle.z});
    }
    std::erase_if(barrierClosure_, [&editor](const auto &entry) {
        return editor.railList().find(core::InstanceId{entry.first}) == nullptr;
    });
    std::erase_if(garlands_, [&editor](const auto &entry) {
        return editor.railList().find(core::InstanceId{entry.first}) == nullptr;
    });
    for (const auto &rail : editor.rails()) {
        const auto *piece = railway::findCatalogPiece(editor.catalog(), rail.type.value);
        if (piece == nullptr ||
            std::ranges::any_of(lifted, [&rail](const rendering::LiftedRail &held) {
                return held.rail.id == rail.id;
            })) {
            continue;
        }
        appendTrafficLamps(*piece, rail.pose);
        // Lanternes des lampadaires (P8.B2) : allumées par le renderer selon l'heure.
        for (const auto &lantern : railway::decorNightLightPositions(*piece, rail.pose)) {
            lampViews_.push_back(rendering::lampLight(lantern));
        }
        appendLevelCrossing(*piece, rail, elapsed, animationSeconds, positions);
        appendGarland(*piece, rail, animationSeconds);
    }
}

/**
 * @brief Ajoute les ampoules d'une guirlande de décor et sa lueur colorée.
 * @param piece Définition du décor ; rien n'est fait sans ampoules.
 * @param rail Instance posée.
 * @param animationSeconds Temps réel cumulé des animations, pour les effets.
 * @return Aucun (void).
 */
void WorldLife::appendGarland(const railway::CatalogPiece &piece, const railway::PlacedRail &rail,
                              double animationSeconds) {
    if (piece.bulbs.empty()) {
        return;
    }
    const auto found = garlands_.find(rail.id.value);
    const auto mode = found == garlands_.end() ? world::GarlandMode::Auto : found->second;
    const auto positions = railway::decorBulbPositions(piece, rail.pose);
    // Lumière de la guirlande : moyenne des couleurs des ampoules, au cœur du sapin.
    double sumRed = 0.0;
    double sumGreen = 0.0;
    double sumBlue = 0.0;
    double sumY = 0.0;
    for (std::size_t index = 0; index < positions.size(); ++index) {
        const auto color =
            world::garlandColor(mode, index, positions.size(), animationSeconds, rail.id.value);
        // Verre teinté même éteint, pleine couleur allumée.
        const double level = 0.25 + 0.75 * color.intensity;
        const auto channel = [level](double value) {
            return static_cast<std::uint8_t>(std::clamp(value * level, 0.0, 1.0) * 255.0);
        };
        bulbViews_.push_back(
            {static_cast<float>(positions[index].x), static_cast<float>(positions[index].y),
             static_cast<float>(positions[index].z), channel(color.red), channel(color.green),
             channel(color.blue), static_cast<float>(color.intensity)});
        sumRed += color.red * color.intensity;
        sumGreen += color.green * color.intensity;
        sumBlue += color.blue * color.intensity;
        sumY += positions[index].y;
    }
    if (positions.empty()) {
        return;
    }
    const double count = static_cast<double>(positions.size());
    const double peak = std::max({sumRed, sumGreen, sumBlue, 1e-6});
    const auto tone = [peak](double value) {
        return static_cast<std::uint8_t>(std::clamp(value / peak, 0.0, 1.0) * 255.0);
    };
    const double origin = static_cast<double>(rail.pose.x) / railway::kPoseScale;
    const double depth = static_cast<double>(rail.pose.z) / railway::kPoseScale;
    lampViews_.push_back(rendering::glowSource(
        {origin, sumY / count, depth}, {tone(sumRed), tone(sumGreen), tone(sumBlue)}, 4.2F,
        static_cast<float>(std::clamp(peak / count * 4.0, 0.5, 2.2))));
}

/**
 * @brief Ajoute les lampes des feux tricolores d'une route posée.
 * @param piece Définition de la route.
 * @param pose Pose de l'instance.
 * @return Aucun (void).
 */
void WorldLife::appendTrafficLamps(const railway::CatalogPiece &piece, railway::RailPose pose) {
    /** @brief Couleurs pleines des lampes rouge, orange et verte, de 0 à 255. */
    static constexpr std::array<std::array<std::uint8_t, 3>, 3> kLampColors{
        {{255, 45, 35}, {255, 170, 20}, {50, 235, 110}}};
    for (const auto &lamp : railway::roadLamps(piece, pose)) {
        const auto lit = world::trafficLightColor(lamp.axis, worldSeconds_);
        const bool on = static_cast<std::size_t>(lit) == lamp.color;
        const double level = on ? 1.0 : 0.22;
        const auto &rgb = kLampColors[lamp.color];
        const auto channel = [level](std::uint8_t value) {
            return static_cast<std::uint8_t>(static_cast<double>(value) * level);
        };
        bulbViews_.push_back({static_cast<float>(lamp.position.x),
                              static_cast<float>(lamp.position.y),
                              static_cast<float>(lamp.position.z), channel(rgb[0]), channel(rgb[1]),
                              channel(rgb[2]), on ? 1.0F : 0.0F, rendering::kTrafficLampRadius});
        // La lampe allumée colore son feu, son trottoir et la chaussée, la nuit.
        if (on) {
            lampViews_.push_back(rendering::glowSource(lamp.position, rgb, 2.4F, 0.9F));
        }
    }
}

/**
 * @brief Anime un passage à niveau posé.
 * @param piece Définition de la pièce ; rien n'est fait pour une autre famille.
 * @param rail Instance posée.
 * @param elapsed Durée écoulée depuis l'image précédente, en secondes.
 * @param animationSeconds Temps réel cumulé des animations, pour le clignotement.
 * @param vehicles Positions monde des éléments du train.
 * @return Aucun (void).
 */
void WorldLife::appendLevelCrossing(const railway::CatalogPiece &piece,
                                    const railway::PlacedRail &rail, double elapsed,
                                    double animationSeconds, std::span<const core::Vec3> vehicles) {
    const auto center = railway::crossingCenter(piece, rail.pose);
    if (!center) {
        return;
    }
    const bool alarm =
        world::trainNearCrossing(center->x, center->z, vehicles, world::kCrossingWarnDistance);
    auto &closure = barrierClosure_[rail.id.value];
    closure = world::moveBarrier(closure, alarm, elapsed);
    constexpr double kStepDegrees = 360.0 / railway::kHeadingCount;
    for (const auto &barrier : railway::crossingBarriers(piece, rail.pose)) {
        barrierViews_.push_back(
            {static_cast<float>(barrier.pivot.x), static_cast<float>(barrier.pivot.y),
             static_cast<float>(barrier.pivot.z),
             static_cast<float>(-static_cast<double>(barrier.heading) * kStepDegrees),
             static_cast<float>((1.0 - closure) * world::kBarrierRaisedDegrees),
             static_cast<float>(barrier.length)});
    }
    const bool active = alarm || closure > 0.0;
    const auto lights = railway::crossingLights(piece, rail.pose);
    for (std::size_t index = 0; index < lights.size(); ++index) {
        const bool lit = world::warningLampLit(index, animationSeconds, active);
        const auto level = lit ? std::uint8_t{255} : std::uint8_t{60};
        bulbViews_.push_back(
            {static_cast<float>(lights[index].x), static_cast<float>(lights[index].y),
             static_cast<float>(lights[index].z), level, static_cast<std::uint8_t>(level / 6),
             static_cast<std::uint8_t>(level / 8), lit ? 1.0F : 0.0F,
             rendering::kWarningLampRadius});
        if (lit) {
            lampViews_.push_back(rendering::glowSource(lights[index], {255, 40, 30}, 2.6F, 1.0F));
        }
    }
}

/**
 * @brief Fait avancer l'heure du monde dans le cycle jour/nuit.
 * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
 * @param current Réglages du joueur.
 * @return Aucun (void).
 */
void WorldLife::advanceDayClock(double elapsed, const settings::Settings &current) {
    double days = 0.0;
    if (current.ambience == settings::Ambience::DayCycle) {
        const double dayLength = settings::dayLengthSeconds(current.dayLength);
        dayHours_ = rendering::advanceDayClock(dayHours_, elapsed, dayLength);
        days = elapsed / dayLength;
    }
    seasons_.update(days, elapsed, frozenSeason(current.season));
}

/**
 * @brief Prépare les voitures à dessiner.
 * @param animationSeconds Temps réel cumulé des animations, pour le clignotement.
 * @return Aucun (void).
 */
void WorldLife::updateCarViews(double animationSeconds) {
    carViews_.clear();
    for (const auto &car : traffic_.views()) {
        const auto &model = simulation::kCarModels[car.model];
        carViews_.push_back({model.body, model.trim, static_cast<float>(car.x),
                             static_cast<float>(car.y), static_cast<float>(car.z),
                             static_cast<float>(car.yaw), car.color[0], car.color[1], car.color[2],
                             static_cast<float>(model.length),
                             car.model + 1 == simulation::kCarModels.size(), car.braking,
                             rendering::indicatorPhase(animationSeconds) ? car.indicator : 0});
    }
}

/**
 * @brief Imprime les roues des voitures dans la neige tenue.
 * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
 * @return Aucun (void).
 */
void WorldLife::updateSnowTracks(double elapsed) {
    const auto &sky = weather_.state();
    if (sky.snowCover <= 0.0) {
        snowTracks_.clear();
        wheelTrail_.clear();
    } else {
        snowTracks_.refill(elapsed, sky.snow);
        const auto &cars = traffic_.views();
        wheelTrail_.resize(cars.size());
        for (std::size_t index = 0; index < cars.size(); ++index) {
            const auto &car = cars[index];
            const double forwardX = std::sin(car.yaw);
            const double forwardZ = -std::cos(car.yaw);
            // Essieu arrière au tiers arrière de la caisse ; roues à kWheelSide du milieu.
            const double rear = simulation::kCarModels[car.model].length * 0.3;
            const double axleX = car.x - forwardX * rear;
            const double axleZ = car.z - forwardZ * rear;
            std::array<double, 4> wheels{
                axleX + forwardZ * kWheelSide, axleZ - forwardX * kWheelSide,
                axleX - forwardZ * kWheelSide, axleZ + forwardX * kWheelSide};
            auto &previous = wheelTrail_[index];
            // Une voiture loin de sa position précédente (ajout, retrait, reconstruction) ne
            // trace pas de trait à travers le plateau.
            const bool joined =
                previous.has_value() &&
                std::hypot(wheels[0] - (*previous)[0], wheels[1] - (*previous)[1]) < 1.0;
            for (std::size_t wheel = 0; wheel < 2; ++wheel) {
                const double x = wheels[wheel * 2];
                const double z = wheels[wheel * 2 + 1];
                if (joined) {
                    snowTracks_.stampSegment((*previous)[wheel * 2], (*previous)[wheel * 2 + 1], x,
                                             z, kWheelTrack);
                } else {
                    snowTracks_.stamp(x, z, kWheelTrack);
                }
            }
            previous = wheels;
        }
    }
    trackUploadClock_ += elapsed;
    snowTrackRows_ = {};
    if (trackUploadClock_ >= 0.1) {
        trackUploadClock_ = 0.0;
        snowTrackRows_ = snowTracks_.takeDirtyRows();
    }
}

/**
 * @brief Donne l'heure montrée par l'horloge du ciel.
 * @param ambience Ambiance choisie par le joueur.
 * @return Heure dans [0, 24).
 */
double WorldLife::displayHours(settings::Ambience ambience) const noexcept {
    switch (ambience) {
    case settings::Ambience::SoftMorning:
        return 8.5;
    case settings::Ambience::GoldenAfternoon:
        return 15.5;
    case settings::Ambience::Evening:
        return 18.0;
    case settings::Ambience::Night:
        return 0.0;
    case settings::Ambience::DayCycle:
        break;
    }
    return dayHours_;
}

/**
 * @brief Donne l'ambiance de l'image, assombrie par la météo.
 * @param current Réglages du joueur.
 * @return Ambiance transmise au renderer.
 */
rendering::Ambience WorldLife::frameAmbience(const settings::Settings &current) const {
    const auto &sky = weather_.state();
    const auto base = current.ambience == settings::Ambience::DayCycle
                          ? rendering::dayCycleAmbience(dayHours_)
                          : rendering::ambienceFor(toAmbiencePreset(current.ambience));
    return rendering::applyWeather(base, sky.rain, sky.snow, sky.snowCover, sky.wetness);
}

/**
 * @brief Complète l'image avec les vues du monde.
 * @param frame Image en préparation, dont seuls les champs du monde sont écrits.
 * @param current Réglages du joueur, pour l'ambiance de l'image.
 * @return Aucun (void).
 */
void WorldLife::describe(rendering::RenderFrame &frame, const settings::Settings &current) const {
    const auto &sky = weather_.state();
    frame.bulbs = bulbViews_;
    frame.barriers = barrierViews_;
    frame.cars = carViews_;
    frame.trees = treeViews_;
    frame.fallingLeaves = leafViews_;
    frame.previewTree = previewTree_ ? &*previewTree_ : nullptr;
    frame.ambience = frameAmbience(current);
    frame.lamps = lampViews_;
    frame.rain = static_cast<float>(sky.rain);
    frame.snow = static_cast<float>(sky.snow);
    frame.windX = static_cast<float>(sky.windX);
    frame.windZ = static_cast<float>(sky.windZ);
    frame.smoke = smokeViews_;
    frame.snowTracks = &snowTracks_;
    frame.snowTrackRows = snowTrackRows_;
    frame.snowTracksOn = snowTracks_.hasTracks() && sky.snowCover > 0.0;
}

} // namespace tinytracks::app
