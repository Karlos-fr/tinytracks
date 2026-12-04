/**
 * @file crash_effects.hpp
 * @brief Déclare les effets d'un déraillement (N3.6) : nuage de poussière, étincelles aux points
 *        de choc, bouffées de vapeur d'une locomotive à vapeur, éclats légers et secousse de la
 *        caméra. Particules simples et déterministes (générateur à graine fixe), sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "simulation/derailment.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/** @brief Nombre maximal de particules vivantes : les plus anciennes cèdent la place. */
inline constexpr std::size_t kMaxCrashParticles = 600;

/** @brief Nature d'une particule d'accident. */
enum class CrashParticleKind : std::uint8_t {
    /** @brief Nuage de poussière beige soulevé par un choc ou une glissade. */
    Dust,
    /** @brief Étincelle orangée, brève et lumineuse, qui retombe. */
    Spark,
    /** @brief Éclat léger (bois, peinture) qui saute et retombe au sol. */
    Debris,
    /** @brief Bouffée de vapeur blanche d'une locomotive à vapeur accidentée. */
    Steam,
};

/** @brief Particule d'accident, dans le repère du monde. */
struct CrashParticle {
    /** @brief Nature de la particule. */
    CrashParticleKind kind{CrashParticleKind::Dust};
    /** @brief Position, en unités du monde. */
    core::Vec3 position;
    /** @brief Vitesse, en unités par seconde. */
    core::Vec3 velocity;
    /** @brief Âge, en secondes. */
    double age{};
    /** @brief Durée de vie, en secondes. */
    double lifetime{1.0};
    /** @brief Taille à la naissance, en unités. */
    double size{0.1};
    /** @brief Teinte de l'éclat, de 0 à 1 (choix de couleur par le rendu). */
    double shade{};
};

/**
 * @brief Effets visuels des déraillements : naissent des chocs et des véhicules qui glissent ou
 *        fument, vieillissent à chaque appel, puis s'éteignent.
 */
class CrashEffects {
public:
    /**
     * @brief Fait avancer les effets : nouvelles particules des chocs et des véhicules déraillés
     *        en mouvement, déplacement et vieillissement des autres, amortissement de la secousse.
     * @param seconds Durée écoulée, en secondes ; non finie ou négative : rien ne bouge.
     * @param impacts Chocs survenus depuis l'appel précédent.
     * @param wrecks Véhicules déraillés.
     * @return Aucun (void).
     */
    void update(double seconds, std::span<const WreckImpact> impacts,
                std::span<const Wreck> wrecks);

    /**
     * @brief Expose les particules vivantes.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'au prochain update ou reset.
     */
    [[nodiscard]] std::span<const CrashParticle> particles() const noexcept;

    /**
     * @brief Donne l'amplitude de la secousse de la caméra.
     * @param none Aucun paramètre.
     * @return Amplitude de 0 (calme) à 1 (choc le plus violent), qui s'amortit en une seconde
     *         environ.
     */
    [[nodiscard]] double shake() const noexcept;

    /**
     * @brief Donne le décalage de la secousse à un instant, pour la caméra.
     * @param seconds Temps d'animation, en secondes.
     * @return Décalage (x, y, z) sans unité, chaque composante dans [-shake, shake].
     */
    [[nodiscard]] core::Vec3 shakeOffset(double seconds) const noexcept;

    /**
     * @brief Efface toutes les particules et la secousse.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

private:
    /**
     * @brief Tire un nombre pseudo-aléatoire déterministe.
     * @param none Aucun paramètre.
     * @return Nombre dans [0, 1).
     */
    double random() noexcept;

    /**
     * @brief Tire un nombre dans un intervalle.
     * @param low Borne basse.
     * @param high Borne haute.
     * @return Nombre dans [low, high).
     */
    double between(double low, double high) noexcept;

    /**
     * @brief Ajoute une particule, en retirant la plus ancienne si la borne est atteinte.
     * @param particle Particule neuve.
     * @return Aucun (void).
     */
    void emit(const CrashParticle &particle);

    /**
     * @brief Fait naître les particules d'un choc : poussière, étincelles, éclats et vapeur.
     * @param impact Choc.
     * @return Aucun (void).
     */
    void burst(const WreckImpact &impact);

    /** @brief Particules vivantes, de la plus ancienne à la plus récente. */
    std::vector<CrashParticle> particles_;
    /** @brief Amplitude de la secousse, de 0 à 1. */
    double shake_{};
    /** @brief État du générateur pseudo-aléatoire (congruentiel 64 bits, graine fixe). */
    std::uint64_t seed_{0x2545F4914F6CDD1DULL};
    /** @brief Temps cumulé des émissions continues (glissade, vapeur), en secondes. */
    double emitClock_{};
};

} // namespace tinytracks::simulation
