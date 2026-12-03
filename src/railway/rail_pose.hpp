/**
 * @file rail_pose.hpp
 * @brief Poses hors grille et raccords précis du catalogue ferroviaire.
 */
#pragma once

#include "railway/altitude.hpp"

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Nombre de pas angulaires par tour, dans le sens horaire. */
inline constexpr unsigned kHeadingCount = 32;
/** @brief Nombre de subdivisions d'une unité de monde. */
inline constexpr std::int64_t kPoseScale = 1000000;
/** @brief Limite technique des pivots en unités de monde. */
inline constexpr double kPoseLimit = 1000000.0;
/** @brief Écart maximal entre axes de ports raccordables, en unités de monde. */
inline constexpr double kJoinTolerance = 0.0001;
/** @brief Limite technique de l'étendue locale d'une pièce. */
inline constexpr double kLocalLimit = 128.0;
/** @brief Écartement entre axes des deux files de rail, en millièmes d'unité (5 studs LEGO). */
inline constexpr std::uint32_t kRailGauge = 625;
/** @brief Hauteur du dessus des rails au-dessus de l'altitude logique, en unités de monde. */
inline constexpr double kRailTop = 0.10;

// Le tablier en plaques doit rester la hauteur des modèles de rails (dessus du rail).
static_assert(kDeckPlates * kPlateHeight > kRailTop - 1e-9 &&
              kDeckPlates * kPlateHeight < kRailTop + 1e-9);

/** @brief Point horizontal en unités de monde, hors grille. */
struct RailPoint {
    /** @brief Abscisse X en unités de monde (vers l'est). */
    double x{};
    /** @brief Ordonnée Z en unités de monde (vers le sud ; -Z est le cap 0). */
    double z{};
};

/** @brief Pose sérialisable d'une pièce, pivot local à l'origine de son modèle. */
struct RailPose {
    /** @brief Abscisse du pivot en millionièmes d'unité. */
    std::int64_t x{};
    /** @brief Ordonnée du pivot en millionièmes d'unité. */
    std::int64_t z{};
    /** @brief Altitude absolue du pivot en plaques, de kMinAltitudePlates à kMaxAltitudePlates. */
    Plates altitude{};
    /** @brief Rotation horaire en pas de 11,25 degrés, de 0 à 31. */
    unsigned heading{};
};

/** @brief Port local ou absolu, selon la fonction qui le fournit. */
struct RailPort {
    /** @brief Position horizontale de l'axe de voie. */
    RailPoint point;
    /**
     * @brief Altitude en plaques : relative à l'entrée de la pièce en local (bornée par
     *        kMaxPieceRisePlates), absolue après transformation (bornée par validAltitude).
     */
    Plates altitude{};
    /** @brief Tangente sortante en pas de 11,25 degrés, zéro vers -Z. */
    unsigned heading{};
    /** @brief Écartement en millièmes d'unité. */
    std::uint32_t gauge{kRailGauge};
};

/**
 * @brief Vérifie que le point est fini et borné sur les deux axes.
 * @param point Point à contrôler.
 * @param limit Valeur absolue maximale autorisée.
 * @return Vrai si les coordonnées sont admissibles.
 */
[[nodiscard]] inline bool bounded(RailPoint point, double limit) noexcept {
    return std::isfinite(point.x) && std::isfinite(point.z) && std::abs(point.x) <= limit &&
           std::abs(point.z) <= limit;
}

/**
 * @brief Vérifie la représentation entière d'une pose avant toute conversion.
 * @param pose Pose sérialisée ou construite par le moteur.
 * @return Vrai si le pivot, l'altitude et l'orientation sont représentables.
 */
[[nodiscard]] inline bool validPose(RailPose pose) noexcept {
    constexpr auto limit = static_cast<std::int64_t>(kPoseLimit) * kPoseScale;
    return pose.heading < kHeadingCount && pose.x >= -limit && pose.x <= limit &&
           pose.z >= -limit && pose.z <= limit && validAltitude(pose.altitude);
}

/**
 * @brief Quantifie une seule fois la position du pivot, au millionième d'unité.
 * @param point Position horizontale désirée.
 * @param altitude Altitude absolue du pivot en plaques, entre le plateau et le dernier étage.
 * @param heading Rotation horaire de 0 à 31.
 * @return Pose valide ou absence de valeur, sans saturation silencieuse.
 */
[[nodiscard]] inline std::optional<RailPose> makeRailPose(RailPoint point, Plates altitude,
                                                          unsigned heading) noexcept {
    if (!bounded(point, kPoseLimit) || heading >= kHeadingCount || !validAltitude(altitude)) {
        return std::nullopt;
    }
    return RailPose{std::llround(point.x * kPoseScale), std::llround(point.z * kPoseScale),
                    altitude, heading};
}

/**
 * @brief Tourne un point dans le repère X/Z, avec rotations cardinales exactes.
 * @param point Position relative au pivot.
 * @param heading Rotation horaire valide de 0 à 31.
 * @return Point tourné en double précision.
 */
[[nodiscard]] inline RailPoint rotateRailPoint(RailPoint point, unsigned heading) noexcept {
    switch (heading) {
    case 0:
        return point;
    case 8:
        return {-point.z, point.x};
    case 16:
        return {-point.x, -point.z};
    case 24:
        return {point.z, -point.x};
    default:
        break;
    }
    const double angle = heading * (2.0 * std::numbers::pi / kHeadingCount);
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {point.x * c - point.z * s, point.x * s + point.z * c};
}

/**
 * @brief Transforme un port sans arrondir ses coordonnées locales ni ses tangentes.
 * @param local Port dans le repère de la définition.
 * @param pose Pose du pivot de l'instance.
 * @return Port absolu valide ou absence de valeur, notamment si son altitude absolue sort de
 *         [kMinAltitudePlates, kMaxAltitudePlates] (port sous le plateau).
 */
[[nodiscard]] inline std::optional<RailPort> positionPort(RailPort local, RailPose pose) noexcept {
    if (!validPose(pose) || !bounded(local.point, kLocalLimit) || local.heading >= kHeadingCount ||
        local.gauge == 0 || !validRelativeAltitude(local.altitude)) {
        return std::nullopt;
    }
    const auto altitude = std::int64_t(pose.altitude) + local.altitude;
    if (!validAltitude(altitude)) {
        return std::nullopt;
    }
    auto point = rotateRailPoint(local.point, pose.heading);
    point.x += static_cast<double>(pose.x) / kPoseScale;
    point.z += static_cast<double>(pose.z) / kPoseScale;
    return RailPort{point, static_cast<Plates>(altitude),
                    (local.heading + pose.heading) % kHeadingCount, local.gauge};
}

/**
 * @brief Vérifie les conditions géométriques d'un raccord, sans créer de connexion.
 * @param first Premier port absolu.
 * @param second Second port absolu.
 * @return Vrai si distance, tangentes, altitude en plaques (égalité exacte) et écartement sont
 *         compatibles.
 */
[[nodiscard]] inline bool portsMeet(RailPort first, RailPort second) noexcept {
    constexpr double limit = kPoseLimit + 2 * kLocalLimit;
    return bounded(first.point, limit) && bounded(second.point, limit) &&
           first.heading < kHeadingCount && second.heading < kHeadingCount &&
           (first.heading + 16) % kHeadingCount == second.heading &&
           first.altitude == second.altitude && first.gauge != 0 && first.gauge == second.gauge &&
           std::hypot(first.point.x - second.point.x, first.point.z - second.point.z) <=
               kJoinTolerance;
}

/**
 * @brief Aligne le port choisi d'une nouvelle pièce sur un port déjà placé.
 * @param local Port local à accrocher, entrée ou sortie indifféremment.
 * @param target Port absolu de la pièce existante.
 * @return Pose calculée par transformation inverse, à l'altitude qui amène le port local à celle
 *         de la cible, ou absence si impossible (pivot sous le plateau ou au-dessus du dernier
 *         étage, notamment).
 */
[[nodiscard]] inline std::optional<RailPose> snapRailPose(RailPort local,
                                                          RailPort target) noexcept {
    if (!bounded(local.point, kLocalLimit) ||
        !bounded(target.point, kPoseLimit + 2 * kLocalLimit) || local.heading >= kHeadingCount ||
        target.heading >= kHeadingCount || local.gauge == 0 || local.gauge != target.gauge) {
        return std::nullopt;
    }
    if (!validRelativeAltitude(local.altitude) || !validAltitude(target.altitude)) {
        return std::nullopt;
    }
    const auto altitude = std::int64_t(target.altitude) - local.altitude;
    if (!validAltitude(altitude)) {
        return std::nullopt;
    }
    const auto heading = (target.heading + 16 + kHeadingCount - local.heading) % kHeadingCount;
    const auto offset = rotateRailPoint(local.point, heading);
    const auto pose = makeRailPose({target.point.x - offset.x, target.point.z - offset.z},
                                   static_cast<Plates>(altitude), heading);
    if (!pose) {
        return std::nullopt;
    }
    const auto placed = positionPort(local, *pose);
    return placed && portsMeet(*placed, target) ? pose : std::nullopt;
}

} // namespace tinytracks::railway
