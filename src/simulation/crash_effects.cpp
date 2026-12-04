/**
 * @file crash_effects.cpp
 * @brief Implémente les particules et la secousse des déraillements (N3.6).
 */
#include "simulation/crash_effects.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Pesanteur des étincelles et des éclats, en unités par seconde carrée. */
constexpr double kParticleGravity{14.0};
/** @brief Intervalle des émissions continues (glissade, vapeur), en secondes. */
constexpr double kEmitInterval{0.05};
/** @brief Choc qui donne la secousse maximale, en unités par seconde. */
constexpr double kFullShakeImpact{12.0};
/** @brief Amortissement de la secousse, par seconde. */
constexpr double kShakeDecay{5.0};

} // namespace

/**
 * @brief Fait avancer les effets.
 * @param seconds Durée écoulée, en secondes.
 * @param impacts Chocs survenus depuis l'appel précédent.
 * @param wrecks Véhicules déraillés.
 * @return Aucun (void).
 */
void CrashEffects::update(double seconds, std::span<const WreckImpact> impacts,
                          std::span<const Wreck> wrecks) {
    if (!std::isfinite(seconds) || seconds < 0.0) {
        return;
    }
    for (const auto &impact : impacts) {
        burst(impact);
    }
    // Émissions continues, à intervalle fixe pour ne pas dépendre de la cadence d'image.
    emitClock_ += seconds;
    while (emitClock_ >= kEmitInterval) {
        emitClock_ -= kEmitInterval;
        for (const auto &wreck : wrecks) {
            if (wreck.settled) {
                continue;
            }
            const double sliding = std::hypot(wreck.velocity.x, wreck.velocity.z);
            if (wreck.grounded && sliding > 0.6) {
                // Glissade : poussière derrière la caisse et étincelles du métal sur le sol.
                emit({CrashParticleKind::Dust,
                      {wreck.position.x + between(-0.4, 0.4), 0.15,
                       wreck.position.z + between(-0.4, 0.4)},
                      {between(-0.3, 0.3), between(0.3, 0.8), between(-0.3, 0.3)},
                      0.0,
                      between(1.0, 1.8),
                      between(0.25, 0.45),
                      random()});
                if (random() < std::min(1.0, sliding / 6.0)) {
                    emit({CrashParticleKind::Spark,
                          {wreck.position.x, 0.08, wreck.position.z},
                          {-wreck.velocity.x * 0.3 + between(-1.5, 1.5), between(1.0, 2.5),
                           -wreck.velocity.z * 0.3 + between(-1.5, 1.5)},
                          0.0,
                          between(0.25, 0.5),
                          0.04,
                          random()});
                }
            }
            if (wreck.steam > 0.0) {
                // Vapeur qui s'échappe de la chaudière, de moins en moins.
                const double strength = wreck.steam / kWreckSteamSeconds;
                if (random() < 0.4 + 0.6 * strength) {
                    emit({CrashParticleKind::Steam,
                          {wreck.position.x + between(-0.3, 0.3), wreck.position.y + 0.8,
                           wreck.position.z + between(-0.3, 0.3)},
                          {between(-0.4, 0.4), between(1.0, 2.0) * (0.5 + strength),
                           between(-0.4, 0.4)},
                          0.0,
                          between(1.2, 2.2),
                          between(0.2, 0.35),
                          random()});
                }
            }
        }
    }
    for (auto &particle : particles_) {
        particle.age += seconds;
        switch (particle.kind) {
        case CrashParticleKind::Spark:
        case CrashParticleKind::Debris:
            particle.velocity.y -= kParticleGravity * seconds;
            break;
        case CrashParticleKind::Dust:
        case CrashParticleKind::Steam: {
            // Fumées freinées par l'air.
            const double drag = std::exp(-1.5 * seconds);
            particle.velocity.x *= drag;
            particle.velocity.z *= drag;
            break;
        }
        }
        particle.position.x += particle.velocity.x * seconds;
        particle.position.y += particle.velocity.y * seconds;
        particle.position.z += particle.velocity.z * seconds;
        if (particle.position.y < 0.02) {
            // Au sol : un éclat s'arrête, une étincelle s'éteint.
            particle.position.y = 0.02;
            particle.velocity = {};
            if (particle.kind == CrashParticleKind::Spark) {
                particle.age = particle.lifetime;
            }
        }
    }
    std::erase_if(particles_,
                  [](const CrashParticle &particle) { return particle.age >= particle.lifetime; });
    shake_ *= std::exp(-kShakeDecay * seconds);
    if (shake_ < 1e-3) {
        shake_ = 0.0;
    }
}

/**
 * @brief Expose les particules vivantes.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'au prochain update ou reset.
 */
std::span<const CrashParticle> CrashEffects::particles() const noexcept {
    return particles_;
}

/**
 * @brief Donne l'amplitude de la secousse de la caméra.
 * @param none Aucun paramètre.
 * @return Amplitude de 0 à 1.
 */
double CrashEffects::shake() const noexcept {
    return shake_;
}

/**
 * @brief Donne le décalage de la secousse à un instant.
 * @param seconds Temps d'animation, en secondes.
 * @return Décalage (x, y, z), chaque composante dans [-shake, shake].
 */
core::Vec3 CrashEffects::shakeOffset(double seconds) const noexcept {
    if (shake_ <= 0.0 || !std::isfinite(seconds)) {
        return {};
    }
    // Trois sinus de fréquences sans rapport simple : un tremblement, pas une oscillation.
    return {shake_ * std::sin(seconds * 47.0), shake_ * std::sin(seconds * 53.0 + 1.3) * 0.6,
            shake_ * std::sin(seconds * 41.0 + 2.1)};
}

/**
 * @brief Efface toutes les particules et la secousse.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void CrashEffects::reset() noexcept {
    particles_.clear();
    shake_ = 0.0;
    emitClock_ = 0.0;
}

/**
 * @brief Tire un nombre pseudo-aléatoire déterministe.
 * @param none Aucun paramètre.
 * @return Nombre dans [0, 1).
 */
double CrashEffects::random() noexcept {
    // Congruentiel de Knuth (MMIX) ; les 53 bits hauts donnent la mantisse.
    seed_ = seed_ * 6364136223846793005ULL + 1442695040888963407ULL;
    return static_cast<double>(seed_ >> 11U) * (1.0 / 9007199254740992.0);
}

/**
 * @brief Tire un nombre dans un intervalle.
 * @param low Borne basse.
 * @param high Borne haute.
 * @return Nombre dans [low, high).
 */
double CrashEffects::between(double low, double high) noexcept {
    return low + (high - low) * random();
}

/**
 * @brief Ajoute une particule, en retirant la plus ancienne si la borne est atteinte.
 * @param particle Particule neuve.
 * @return Aucun (void).
 */
void CrashEffects::emit(const CrashParticle &particle) {
    if (particles_.size() >= kMaxCrashParticles) {
        particles_.erase(particles_.begin());
    }
    particles_.push_back(particle);
}

/**
 * @brief Fait naître les particules d'un choc.
 * @param impact Choc.
 * @return Aucun (void).
 */
void CrashEffects::burst(const WreckImpact &impact) {
    const double strength = std::isfinite(impact.strength) ? std::max(0.0, impact.strength) : 0.0;
    const double scale = std::min(1.0, strength / kFullShakeImpact);
    shake_ = std::min(1.0, std::max(shake_, scale));
    const auto &at = impact.point;
    // Nuage de poussière en couronne autour du point de choc.
    const int dust = 4 + static_cast<int>(10.0 * scale);
    for (int index = 0; index < dust; ++index) {
        const double angle = 2.0 * std::numbers::pi * (index + random()) / dust;
        const double push = between(0.6, 1.6) * (0.5 + scale);
        emit({CrashParticleKind::Dust,
              {at.x, std::max(0.1, at.y + 0.1), at.z},
              {std::cos(angle) * push, between(0.4, 1.2), std::sin(angle) * push},
              0.0,
              between(1.4, 2.4),
              between(0.3, 0.55) * (0.7 + 0.6 * scale),
              random()});
    }
    // Étincelles en gerbe, nombreuses pour un choc violent.
    const int sparks = 3 + static_cast<int>(22.0 * scale);
    for (int index = 0; index < sparks; ++index) {
        emit({CrashParticleKind::Spark,
              {at.x, std::max(0.1, at.y + 0.2), at.z},
              {between(-3.5, 3.5), between(2.0, 6.0) * (0.5 + scale), between(-3.5, 3.5)},
              0.0,
              between(0.3, 0.7),
              0.04,
              random()});
    }
    // Éclats légers.
    const int debris = static_cast<int>(8.0 * scale);
    for (int index = 0; index < debris; ++index) {
        emit({CrashParticleKind::Debris,
              {at.x, std::max(0.1, at.y + 0.3), at.z},
              {between(-2.5, 2.5), between(2.0, 5.0), between(-2.5, 2.5)},
              0.0,
              between(2.5, 4.0),
              between(0.05, 0.09),
              random()});
    }
    if (impact.steam) {
        for (int index = 0; index < 6; ++index) {
            emit({CrashParticleKind::Steam,
                  {at.x + between(-0.4, 0.4), std::max(0.3, at.y + 0.6), at.z + between(-0.4, 0.4)},
                  {between(-0.8, 0.8), between(1.5, 3.0), between(-0.8, 0.8)},
                  0.0,
                  between(1.5, 2.5),
                  between(0.3, 0.5),
                  random()});
        }
    }
}

} // namespace tinytracks::simulation
