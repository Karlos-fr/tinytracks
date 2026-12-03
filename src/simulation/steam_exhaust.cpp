/**
 * @file steam_exhaust.cpp
 * @brief Implémente les bouffées de fumée et les jets de vapeur de la locomotive à vapeur.
 */
#include "simulation/steam_exhaust.hpp"

#include "simulation/steam_layout.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Vitesse en dessous de laquelle la locomotive est tenue pour arrêtée, en u/s. */
constexpr double kStill = 0.02;
/** @brief Part du vent reprise par une bouffée une fois lancée. */
constexpr double kWindCarry = 0.6;

/**
 * @brief Donne une variation reproductible dans [0, 1) pour la n-ième bouffée.
 * @param serial Rang de la bouffée.
 * @return Partie fractionnaire de serial fois le nombre d'or.
 */
double variation(std::uint32_t serial) noexcept {
    const double value = static_cast<double>(serial) * 0.6180339887498949;
    return value - std::floor(value);
}

} // namespace

/**
 * @brief Distance parcourue entre deux bouffées : un quart de tour des roues motrices.
 * @param none Aucun paramètre.
 * @return Quart de la circonférence des roues motrices, en unités.
 */
double exhaustBeatDistance() noexcept {
    return 2.0 * std::numbers::pi * kSteamDriverRadius / 4.0;
}

/**
 * @brief Donne la position monde d'un point local de la caisse (X droite, Y haut, avant -Z).
 * @param body Caisse placée dans le monde.
 * @param x Abscisse locale.
 * @param y Hauteur locale.
 * @param z Ordonnée locale (arrière positive).
 * @return Point du monde.
 */
core::Vec3 bodyPoint(const core::VehicleInstance &body, double x, double y, double z) noexcept {
    const double cosA = std::cos(body.yaw);
    const double sinA = std::sin(body.yaw);
    const double cosP = std::cos(body.pitch);
    const double sinP = std::sin(body.pitch);
    return {body.x + x * cosA - y * sinA * sinP - z * sinA * cosP, body.y + y * cosP - z * sinP,
            body.z + x * sinA + y * cosA * sinP + z * cosA * cosP};
}

/**
 * @brief Donne le rayon apparent d'une bouffée : elle gonfle en vieillissant.
 * @param puff Bouffée.
 * @return Rayon en unités, au moins la taille de naissance.
 */
double puffRadius(const ExhaustPuff &puff) noexcept {
    const double life = std::clamp(puff.age / std::max(puff.lifetime, 1e-6), 0.0, 1.0);
    const double swell = puff.kind == PuffKind::Steam ? 3.5 * life : 2.4 * std::pow(life, 0.6);
    return puff.size * (1.0 + swell);
}

/**
 * @brief Donne l'opacité d'une bouffée : brève apparition, puis effacement jusqu'à sa fin.
 * @param puff Bouffée.
 * @return Opacité de 0 à density.
 */
double puffOpacity(const ExhaustPuff &puff) noexcept {
    const double life = std::clamp(puff.age / std::max(puff.lifetime, 1e-6), 0.0, 1.0);
    const double appear = std::clamp(puff.age / 0.08, 0.0, 1.0);
    return puff.density * appear * std::pow(1.0 - life, 1.6);
}

/**
 * @brief Oublie toutes les bouffées et l'état du rythme.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void SteamExhaust::reset() noexcept {
    puffs_.clear();
    lastOdometer_ = -1.0;
    beatPhase_ = 0.0;
    wispClock_ = 0.0;
    sinceStart_ = 0.0;
    cockClock_ = 0.0;
    cockRight_ = true;
    beats_ = 0;
    serial_ = 0;
}

/**
 * @brief Ajoute une bouffée en respectant kMaxExhaustPuffs.
 * @param puff Bouffée à ajouter.
 * @return Aucun (void).
 */
void SteamExhaust::emit(const ExhaustPuff &puff) {
    if (puffs_.size() >= kMaxExhaustPuffs) {
        puffs_.erase(puffs_.begin());
    }
    puffs_.push_back(puff);
    ++serial_;
}

/**
 * @brief Fait avancer l'échappement d'une durée.
 * @param seconds Durée écoulée, en secondes ; négative ou non finie : rien n'avance.
 * @param input Locomotive à vapeur à cette image, ou nullptr sans elle.
 * @param windX Vent selon X, en unités par seconde.
 * @param windZ Vent selon Z, en unités par seconde.
 * @return Aucun (void).
 */
void SteamExhaust::update(double seconds, const ExhaustInput *input, double windX, double windZ) {
    if (!std::isfinite(seconds) || seconds < 0.0) {
        return;
    }
    if (!std::isfinite(windX) || !std::isfinite(windZ)) {
        windX = 0.0;
        windZ = 0.0;
    }
    // Vie des bouffées : la montée ralentit, les jets s'étalent puis s'arrêtent, le vent les
    // reprend peu à peu.
    for (auto &puff : puffs_) {
        puff.age += seconds;
        const bool steam = puff.kind == PuffKind::Steam;
        const double brake = std::exp(-seconds / (steam ? 0.25 : 0.9));
        puff.velocity = {puff.velocity.x * (steam ? brake : 1.0), puff.velocity.y * brake,
                         puff.velocity.z * (steam ? brake : 1.0)};
        const double carry = kWindCarry * std::min(1.0, puff.age / 0.6);
        puff.position = {puff.position.x + (puff.velocity.x + windX * carry) * seconds,
                         puff.position.y + puff.velocity.y * seconds,
                         puff.position.z + (puff.velocity.z + windZ * carry) * seconds};
    }
    std::erase_if(puffs_, [](const ExhaustPuff &puff) { return puff.age >= puff.lifetime; });
    if (input == nullptr) {
        lastOdometer_ = -1.0;
        return;
    }
    const double moved = lastOdometer_ < 0.0 || !std::isfinite(input->odometer)
                             ? 0.0
                             : std::max(0.0, input->odometer - lastOdometer_);
    lastOdometer_ = std::isfinite(input->odometer) ? input->odometer : lastOdometer_;
    const auto &body = input->body;
    const double speed = std::isfinite(input->speed) ? std::abs(input->speed) : 0.0;
    const double target = std::isfinite(input->targetSpeed) ? std::abs(input->targetSpeed) : 0.0;
    // Travail de la machine : pleine admission en accélérant, moins en régime, peu en freinant.
    const double work = target > speed + 1e-3 ? 1.0 : (target + 1e-3 < speed ? 0.15 : 0.35);
    const double sign = input->speed < 0.0 ? -1.0 : 1.0;
    const core::Vec3 travel{sign * std::sin(body.yaw), 0.0, -sign * std::cos(body.yaw)};
    const auto &chimney = kSteamChimney;
    const core::Vec3 stack = bodyPoint(body, chimney[0], chimney[1], chimney[2]);

    // Coups d'échappement : un par quart de tour des roues motrices. Plusieurs coups dans la même
    // image sont reculés le long de la marche et vieillis d'autant, comme s'ils étaient sortis à
    // leur instant.
    const double beat = exhaustBeatDistance();
    beatPhase_ += moved;
    std::size_t due = 0;
    while (beatPhase_ >= beat) {
        beatPhase_ -= beat;
        ++due;
    }
    for (std::size_t index = 0; index < due; ++index) {
        const double behind = beatPhase_ + static_cast<double>(due - 1 - index) * beat;
        const double late = speed > kStill ? std::min(behind / speed, seconds) : 0.0;
        ExhaustPuff puff;
        puff.position = {stack.x - travel.x * behind, stack.y, stack.z - travel.z * behind};
        puff.velocity = {0.0, 1.0 + 0.5 * work, 0.0};
        puff.age = late;
        puff.lifetime = kSmokeLifetime;
        puff.size = 0.15 + 0.07 * work + 0.04 * variation(serial_);
        puff.density = 0.5 + 0.45 * work;
        emit(puff);
        ++beats_;
    }

    // Mince filet à l'arrêt complet.
    if (speed < kStill && moved <= 0.0) {
        wispClock_ += seconds;
        while (wispClock_ >= kWispInterval) {
            wispClock_ -= kWispInterval;
            ExhaustPuff wisp;
            wisp.position = stack;
            wisp.velocity = {0.0, 0.45, 0.0};
            wisp.lifetime = 2.0;
            wisp.size = 0.06 + 0.015 * variation(serial_);
            wisp.density = 0.26;
            emit(wisp);
        }
        sinceStart_ = 0.0;
    } else {
        wispClock_ = 0.0;
        sinceStart_ += moved;
    }

    // Purgeurs : jets blancs au ras des rails pendant les premiers tours après un arrêt.
    const bool cocksOpen = speed >= kStill && sinceStart_ < kCockOpenDistance;
    if (!cocksOpen) {
        cockClock_ = 0.0;
        return;
    }
    cockClock_ += seconds;
    while (cockClock_ >= kCockInterval) {
        cockClock_ -= kCockInterval;
        const double side = cockRight_ ? 1.0 : -1.0;
        cockRight_ = !cockRight_;
        const core::Vec3 right{std::cos(body.yaw), 0.0, std::sin(body.yaw)};
        ExhaustPuff jet;
        jet.position =
            bodyPoint(body, side * (kConnectingRodX + 0.08), 0.17, kSteamCylinderZ[0] + 0.05);
        jet.velocity = {right.x * side * 1.6 + travel.x * 0.3, 0.12,
                        right.z * side * 1.6 + travel.z * 0.3};
        jet.lifetime = kSteamJetLifetime;
        jet.size = 0.08 + 0.03 * variation(serial_);
        jet.density = 0.9;
        jet.kind = PuffKind::Steam;
        emit(jet);
    }
}

/**
 * @brief Expose les bouffées vivantes, des plus anciennes aux plus récentes.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'au prochain update.
 */
std::span<const ExhaustPuff> SteamExhaust::puffs() const noexcept {
    return puffs_;
}

/**
 * @brief Compte les coups d'échappement émis depuis le dernier reset.
 * @param none Aucun paramètre.
 * @return Nombre de bouffées de cheminée dues aux roues, filet exclu.
 */
std::size_t SteamExhaust::beats() const noexcept {
    return beats_;
}

} // namespace tinytracks::simulation
