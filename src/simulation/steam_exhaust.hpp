/**
 * @file steam_exhaust.hpp
 * @brief Déclare la fumée et la vapeur de la locomotive à vapeur (N2.4) : bouffées de cheminée
 *        au rythme des roues, mince filet à l'arrêt, jets des purgeurs au démarrage, poussés par
 *        le vent. Logique pure et déterministe, sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/vehicle_instance.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/** @brief Nature d'une bouffée : fumée de la cheminée ou vapeur blanche des purgeurs. */
enum class PuffKind : std::uint8_t {
    /** @brief Bouffée de la cheminée, au rythme des roues, ou filet à l'arrêt. */
    Smoke,
    /** @brief Jet de vapeur des purgeurs des cylindres, au ras des rails, au démarrage. */
    Steam,
};

/** @brief Bouffée vivante, dans le repère du monde. */
struct ExhaustPuff {
    /** @brief Centre de la bouffée, en unités du monde. */
    core::Vec3 position;
    /** @brief Vitesse propre (montée, jet), en unités par seconde, sans le vent. */
    core::Vec3 velocity;
    /** @brief Âge en secondes depuis l'émission. */
    double age{};
    /** @brief Durée de vie en secondes ; la bouffée disparaît ensuite. */
    double lifetime{1.0};
    /** @brief Rayon apparent à la naissance, en unités. */
    double size{0.1};
    /** @brief Épaisseur (opacité maximale) de 0 à 1. */
    double density{0.5};
    /** @brief Nature de la bouffée. */
    PuffKind kind{PuffKind::Smoke};
};

/** @brief État de la locomotive lu par l'échappement à chaque image. */
struct ExhaustInput {
    /** @brief Caisse de la locomotive à vapeur dans le monde (origine, cap, tangage). */
    core::VehicleInstance body;
    /** @brief Distance totale parcourue par le train, sans signe, en unités. */
    double odometer{};
    /** @brief Vitesse signée actuelle, en unités par seconde. */
    double speed{};
    /** @brief Vitesse de consigne signée, en unités par seconde. */
    double targetSpeed{};
};

/**
 * @brief Distance parcourue entre deux bouffées : un quart de tour des roues motrices.
 * @param none Aucun paramètre.
 * @return Quart de la circonférence des roues motrices, en unités.
 */
[[nodiscard]] double exhaustBeatDistance() noexcept;

/** @brief Nombre maximal de bouffées vivantes ; les plus anciennes cèdent la place. */
inline constexpr std::size_t kMaxExhaustPuffs = 220;
/** @brief Durée de vie d'une bouffée de cheminée, en secondes. */
inline constexpr double kSmokeLifetime = 2.6;
/** @brief Intervalle du filet de fumée à l'arrêt, en secondes. */
inline constexpr double kWispInterval = 0.4;
/** @brief Distance parcourue depuis l'arrêt pendant laquelle les purgeurs restent ouverts. */
inline constexpr double kCockOpenDistance = 3.0;
/** @brief Intervalle des jets des purgeurs, alternés à gauche et à droite, en secondes. */
inline constexpr double kCockInterval = 0.04;
/** @brief Durée de vie d'un jet de vapeur des purgeurs, en secondes. */
inline constexpr double kSteamJetLifetime = 0.9;

/**
 * @brief Donne la position monde d'un point local de la caisse (X droite, Y haut, avant -Z).
 * @param body Caisse placée dans le monde.
 * @param x Abscisse locale.
 * @param y Hauteur locale.
 * @param z Ordonnée locale (arrière positive).
 * @return Point du monde.
 */
[[nodiscard]] core::Vec3 bodyPoint(const core::VehicleInstance &body, double x, double y,
                                   double z) noexcept;

/**
 * @brief Donne le rayon apparent d'une bouffée : elle gonfle en vieillissant.
 * @param puff Bouffée.
 * @return Rayon en unités, au moins la taille de naissance.
 */
[[nodiscard]] double puffRadius(const ExhaustPuff &puff) noexcept;

/**
 * @brief Donne l'opacité d'une bouffée : brève apparition, puis effacement jusqu'à sa fin.
 * @param puff Bouffée.
 * @return Opacité de 0 à density.
 */
[[nodiscard]] double puffOpacity(const ExhaustPuff &puff) noexcept;

/**
 * @brief Échappement de la locomotive à vapeur : émet et fait vivre les bouffées.
 *
 * Une bouffée sort de la cheminée à chaque quart de tour des roues motrices (quatre coups
 * d'échappement par tour), donc plus serrée quand la vitesse croît ; plus grosse et plus épaisse
 * quand la locomotive accélère. À l'arrêt complet, un mince filet s'échappe à intervalle fixe.
 * Au démarrage depuis l'arrêt, les purgeurs crachent des jets blancs au ras des rails pendant
 * kCockOpenDistance. Les bouffées montent, gonflent, s'estompent et sont poussées par le vent.
 */
class SteamExhaust {
public:
    /**
     * @brief Oublie toutes les bouffées et l'état du rythme.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Fait avancer l'échappement d'une durée.
     * @param seconds Durée écoulée, en secondes ; négative ou non finie : rien n'avance.
     * @param input Locomotive à vapeur à cette image, ou nullptr sans elle : les bouffées en vol
     *        continuent de vivre mais aucune n'est émise.
     * @param windX Vent selon X, en unités par seconde.
     * @param windZ Vent selon Z, en unités par seconde.
     * @return Aucun (void).
     */
    void update(double seconds, const ExhaustInput *input, double windX, double windZ);

    /**
     * @brief Expose les bouffées vivantes, des plus anciennes aux plus récentes.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'au prochain update.
     */
    [[nodiscard]] std::span<const ExhaustPuff> puffs() const noexcept;

    /**
     * @brief Compte les coups d'échappement émis depuis le dernier reset (inspection, tests).
     * @param none Aucun paramètre.
     * @return Nombre de bouffées de cheminée dues aux roues, filet exclu.
     */
    [[nodiscard]] std::size_t beats() const noexcept;

private:
    /**
     * @brief Ajoute une bouffée en respectant kMaxExhaustPuffs.
     * @param puff Bouffée à ajouter.
     * @return Aucun (void).
     */
    void emit(const ExhaustPuff &puff);

    /** @brief Bouffées vivantes, des plus anciennes aux plus récentes. */
    std::vector<ExhaustPuff> puffs_;
    /** @brief Odomètre à l'image précédente, ou négatif avant la première lecture. */
    double lastOdometer_{-1.0};
    /** @brief Distance parcourue depuis le dernier coup d'échappement, en unités. */
    double beatPhase_{};
    /** @brief Temps écoulé depuis le dernier filet à l'arrêt, en secondes. */
    double wispClock_{};
    /** @brief Distance parcourue depuis le dernier arrêt complet, en unités. */
    double sinceStart_{};
    /** @brief Temps écoulé depuis le dernier jet des purgeurs, en secondes. */
    double cockClock_{};
    /** @brief Côté du prochain jet des purgeurs : vrai à droite. */
    bool cockRight_{true};
    /** @brief Nombre de coups d'échappement émis. */
    std::size_t beats_{};
    /** @brief Compteur des bouffées émises, qui varie leur taille de façon reproductible. */
    std::uint32_t serial_{};
};

} // namespace tinytracks::simulation
