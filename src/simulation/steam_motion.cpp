/**
 * @file steam_motion.cpp
 * @brief Implémente la cinématique du mécanisme de la vapeur : manetons, bielles et tiroirs.
 */
#include "simulation/steam_motion.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Tour complet en radians. */
constexpr double kTurn = 2.0 * std::numbers::pi;

/**
 * @brief Donne un point de manivelle autour d'un axe, avec la convention du générateur.
 * @param axleZ Ordonnée locale de l'axe.
 * @param angle Angle de la manivelle, en radians.
 * @param radius Rayon de la manivelle, en unités.
 * @return Point (y, z) = (hauteur de l'axe + r cos a, axe - r sin a).
 */
SidePoint crankPoint(double axleZ, double angle, double radius) noexcept {
    return {kSteamDriverAxleHeight + radius * std::cos(angle), axleZ - radius * std::sin(angle)};
}

/**
 * @brief Ramène un angle dans [0, 2 pi).
 * @param angle Angle en radians.
 * @return Angle équivalent réduit.
 */
double reduce(double angle) noexcept {
    double result = std::fmod(angle, kTurn);
    if (result < 0.0) {
        result += kTurn;
    }
    return result;
}

/**
 * @brief Donne l'inclinaison d'une barre qui part vers l'avant (-Z) de son origine.
 *
 * Le modèle de la barre va de l'origine à (y, z) = (0, -longueur) ; tourné du roulis r comme
 * les roues, son bout arrive en (-L sin r, -L cos r) : sin r vaut la descente du bout divisée
 * par la longueur.
 * @param drop Hauteur de l'origine moins hauteur du bout visé, en unités.
 * @param length Longueur de la barre, en unités.
 * @return Roulis réduit dans [0, 2 pi).
 */
double barRoll(double drop, double length) noexcept {
    return reduce(std::asin(std::clamp(drop / length, -1.0, 1.0)));
}

} // namespace

/**
 * @brief Calcule les articulations d'un côté du mécanisme.
 * @param right Vrai pour le côté droit (+X), faux pour le côté gauche.
 * @param driverAngle Angle de roulis des roues motrices, en radians, fini.
 * @return Articulations du côté demandé.
 */
SteamJoints steamJoints(bool right, double driverAngle) noexcept {
    const double angle = driverAngle + (right ? kSteamRightPhase : kSteamLeftPhase);
    SteamJoints joints;
    for (std::size_t axle = 0; axle < joints.pins.size(); ++axle) {
        joints.pins[axle] = crankPoint(kSteamDriverZ[axle], angle, kSteamCrankRadius);
    }
    const auto &middle = joints.pins[1];
    // Système bielle-manivelle : la crosse est sur l'axe du cylindre, à la longueur de la bielle.
    const double rise = middle.y - kSteamDriverAxleHeight;
    joints.crosshead = {kSteamDriverAxleHeight,
                        middle.z -
                            std::sqrt(kSteamConnectingRod * kSteamConnectingRod - rise * rise)};
    joints.returnPin = crankPoint(kSteamDriverZ[1], angle + kSteamReturnLead, kSteamReturnRadius);
    const double lift = kSteamValveHeight - joints.returnPin.y;
    joints.valve = {kSteamValveHeight,
                    joints.returnPin.z -
                        std::sqrt(kSteamEccentricRod * kSteamEccentricRod - lift * lift)};
    return joints;
}

/**
 * @brief Place les douze pièces mobiles dans le repère de la caisse.
 * @param driverAngle Angle de roulis des roues motrices, en radians, fini.
 * @return Pièces à mettre dans le monde avec la pose de la caisse.
 */
std::array<SteamRod, kSteamRodCount> steamRods(double driverAngle) noexcept {
    std::array<SteamRod, kSteamRodCount> rods{};
    std::size_t next = 0;
    for (const bool right : {true, false}) {
        const double side = right ? 1.0 : -1.0;
        const auto joints = steamJoints(right, driverAngle);
        const auto &pin = joints.pins[1];
        const double crank = reduce(driverAngle + (right ? kSteamRightPhase : kSteamLeftPhase));
        rods[next++] = {kCouplingRodModelId, side * kCouplingRodX, pin.y, pin.z, 0.0};
        rods[next++] = {kConnectingRodModelId, side * kConnectingRodX, pin.y, pin.z,
                        barRoll(pin.y - joints.crosshead.y, kSteamConnectingRod)};
        rods[next++] = {kCrossheadModelId, side * kConnectingRodX, joints.crosshead.y,
                        joints.crosshead.z, 0.0};
        // La contre-manivelle est solidaire de la roue : elle tourne de l'angle du maneton.
        rods[next++] = {kReturnCrankModelId, side * kReturnCrankX, pin.y, pin.z, crank};
        rods[next++] = {kEccentricRodModelId, side * kEccentricRodX, joints.returnPin.y,
                        joints.returnPin.z,
                        barRoll(joints.returnPin.y - joints.valve.y, kSteamEccentricRod)};
        rods[next++] = {kValveRodModelId, side * kValveRodX, joints.valve.y, joints.valve.z, 0.0};
    }
    return rods;
}

} // namespace tinytracks::simulation
