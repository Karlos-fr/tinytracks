/**
 * @file track_geometry.hpp
 * @brief Contrat géométrique des rails, commun au catalogue, au graphe et au rendu.
 */
#pragma once

#include "world/grid.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

/** @brief Géométrie logique des voies ferrées. */
namespace tinytracks::railway {

/** @brief Taille horizontale d'une cellule en unités du monde. */
inline constexpr double kCellSize = 1.0;
/** @brief Distance verticale entre niveaux en unités du monde. */
inline constexpr double kLevelHeight = 1.0;
/** @brief Écartement entre axes des deux files de rail, en millièmes de cellule (5 studs LEGO). */
inline constexpr std::uint32_t kRailGauge = 625;
/** @brief Largeur totale nominale du ballast ou des traverses en unités du monde. */
inline constexpr double kTrackWidth = 0.76;
/** @brief Hauteur nominale du dessus des rails au-dessus du niveau logique. */
inline constexpr double kRailTop = 0.10;
/** @brief Rayon de la courbe élémentaire à 90 degrés, mesuré sur l'axe de voie. */
inline constexpr double kCurveRadius = 0.5;

/** @brief Direction sortante d'un port, vue de dessus avec X vers l'est et Z vers le sud. */
enum class Direction : std::uint8_t {
    /** @brief Vers -Z. */
    North,
    /** @brief Vers +X. */
    East,
    /** @brief Vers +Z. */
    South,
    /** @brief Vers -X. */
    West,
};

/** @brief Rotation horaire autour de Y, vue de dessus ; valeurs sérialisables 0 à 3. */
enum class Orientation : std::uint8_t {
    /** @brief Aucune rotation. */
    Zero,
    /** @brief Un quart de tour horaire. */
    Clockwise90,
    /** @brief Un demi-tour. */
    Clockwise180,
    /** @brief Trois quarts de tour horaires. */
    Clockwise270,
};

/** @brief Coordonnées relatives du port en demi-cellules, niveau vertical entier. */
struct LocalPort {
    /** @brief Abscisse locale en demi-cellules. */
    std::int32_t x2{};
    /** @brief Ordonnée locale en demi-cellules. */
    std::int32_t z2{};
    /** @brief Niveau relatif à l'ancrage. */
    std::int32_t level{};
    /** @brief Direction de sortie de la pièce. */
    Direction facing{Direction::North};
    /** @brief Écartement en millièmes de cellule. */
    std::uint32_t gauge{kRailGauge};
};

/** @brief Coordonnées absolues d'un port ; 64 bits pour éviter les débordements. */
struct WorldPort {
    /** @brief Abscisse absolue en demi-cellules. */
    std::int64_t x2{};
    /** @brief Ordonnée absolue en demi-cellules. */
    std::int64_t z2{};
    /** @brief Niveau absolu. */
    std::int64_t level{};
    /** @brief Direction sortante après rotation. */
    Direction facing{Direction::North};
    /** @brief Écartement en millièmes de cellule. */
    std::uint32_t gauge{kRailGauge};
};

/** @brief Couple de coordonnées élargies pour les transformations entières. */
struct Offset {
    /** @brief Abscisse après rotation. */
    std::int64_t x{};
    /** @brief Ordonnée après rotation. */
    std::int64_t z{};
};

/** @brief Position et orientation du pivot, au centre de la cellule d'ancrage. */
struct Placement {
    /** @brief Cellule d'ancrage de la pièce. */
    world::GridCell anchor;
    /** @brief Rotation autour du pivot. */
    Orientation orientation{Orientation::Zero};
};

/** @brief Empreinte et ports immuables d'une définition de pièce. */
struct Layout {
    /** @brief Cellules occupées dans le repère local, incluant le pivot. */
    std::span<const world::GridCell> footprint;
    /** @brief Ports numérotés par leur ordre stable dans la définition. */
    std::span<const LocalPort> ports;
};

/**
 * @brief Effectue une rotation entière sans débordement, même aux extrêmes int32.
 * @param x Abscisse relative, en cellules ou demi-cellules.
 * @param z Ordonnée relative dans la même unité.
 * @param orientation Rotation horaire désirée.
 * @return Coordonnées élargies ou absence de valeur pour une rotation invalide.
 */
[[nodiscard]] constexpr std::optional<Offset> rotateOffset(std::int32_t x, std::int32_t z,
                                                           Orientation orientation) noexcept {
    switch (orientation) {
    case Orientation::Zero:
        return Offset{x, z};
    case Orientation::Clockwise90:
        return Offset{-std::int64_t(z), x};
    case Orientation::Clockwise180:
        return Offset{-std::int64_t(x), -std::int64_t(z)};
    case Orientation::Clockwise270:
        return Offset{z, -std::int64_t(x)};
    }
    return std::nullopt;
}

/**
 * @brief Transforme une cellule d'empreinte dans le monde, sans troncature.
 * @param local Cellule relative au pivot.
 * @param placement Ancrage et orientation.
 * @return Cellule absolue ou absence de valeur si rotation ou coordonnées invalides.
 */
[[nodiscard]] constexpr std::optional<world::GridCell> transformCell(world::GridCell local,
                                                                     Placement placement) noexcept {
    const auto offset = rotateOffset(local.x, local.z, placement.orientation);
    if (!offset) {
        return std::nullopt;
    }
    const auto x = offset->x + placement.anchor.x;
    const auto z = offset->z + placement.anchor.z;
    const auto level = std::int64_t(local.level) + placement.anchor.level;
    const auto fits = [](std::int64_t value) {
        return value >= std::numeric_limits<std::int32_t>::min() &&
               value <= std::numeric_limits<std::int32_t>::max();
    };
    if (!fits(x) || !fits(z) || !fits(level)) {
        return std::nullopt;
    }
    return world::GridCell{static_cast<std::int32_t>(x), static_cast<std::int32_t>(z),
                           static_cast<std::int32_t>(level)};
}

/**
 * @brief Convertit un port local en port absolu avec direction sortante tournée.
 * @param port Port de la définition de pièce.
 * @param placement Ancrage et orientation de l'instance.
 * @return Port absolu ou absence de valeur pour un descripteur invalide.
 */
[[nodiscard]] constexpr std::optional<WorldPort> transformPort(LocalPort port,
                                                               Placement placement) noexcept {
    const auto offset = rotateOffset(port.x2, port.z2, placement.orientation);
    if (!offset || static_cast<unsigned>(port.facing) > 3 || port.gauge == 0) {
        return std::nullopt;
    }
    return WorldPort{offset->x + 2 * std::int64_t(placement.anchor.x),
                     offset->z + 2 * std::int64_t(placement.anchor.z),
                     std::int64_t(port.level) + placement.anchor.level,
                     static_cast<Direction>((static_cast<unsigned>(port.facing) +
                                             static_cast<unsigned>(placement.orientation)) %
                                            4),
                     port.gauge};
}

/**
 * @brief Vérifie la compatibilité géométrique de deux extrémités de voie.
 * @param first Premier port absolu.
 * @param second Second port absolu, appartenant à une autre instance selon le graphe.
 * @return Vrai uniquement pour une position, altitude et jauge identiques, directions opposées.
 */
[[nodiscard]] constexpr bool compatible(WorldPort first, WorldPort second) noexcept {
    const auto a = static_cast<unsigned>(first.facing);
    const auto b = static_cast<unsigned>(second.facing);
    return a < 4 && b < 4 && (a + 2) % 4 == b && first.x2 == second.x2 && first.z2 == second.z2 &&
           first.level == second.level && first.gauge != 0 && first.gauge == second.gauge;
}

/**
 * @brief Vérifie une définition : pivot présent, cellules et ports distincts, ports sur bord externe.
 * @param layout Vue des cellules occupées et des ports de la pièce.
 * @return Vrai si la géométrie discrète est cohérente.
 */
[[nodiscard]] constexpr bool validLayout(Layout layout) noexcept {
    if (layout.footprint.empty() || layout.ports.empty() || layout.footprint.size() > 256 ||
        layout.ports.size() > 32) {
        return false;
    }
    bool pivot = false;
    for (std::size_t i = 0; i < layout.footprint.size(); ++i) {
        pivot = pivot || layout.footprint[i] == world::GridCell{};
        for (std::size_t j = 0; j < i; ++j) {
            if (layout.footprint[i] == layout.footprint[j]) {
                return false;
            }
        }
    }
    if (!pivot) {
        return false;
    }
    for (std::size_t i = 0; i < layout.ports.size(); ++i) {
        const auto port = layout.ports[i];
        const auto normal = rotateOffset(0, -1, static_cast<Orientation>(port.facing));
        if (!normal || port.gauge == 0) {
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            const auto other = layout.ports[j];
            if (port.x2 == other.x2 && port.z2 == other.z2 && port.level == other.level) {
                return false;
            }
        }
        bool inner = false;
        for (const auto cell : layout.footprint) {
            if (cell.level != port.level) {
                continue;
            }
            const auto x2 = 2 * std::int64_t(cell.x);
            const auto z2 = 2 * std::int64_t(cell.z);
            inner = inner || (x2 + normal->x == port.x2 && z2 + normal->z == port.z2);
            if (x2 - normal->x == port.x2 && z2 - normal->z == port.z2) {
                return false;
            }
        }
        if (!inner) {
            return false;
        }
    }
    return true;
}

/** @brief Empreinte commune des six prototypes élémentaires. */
inline constexpr std::array<world::GridCell, 1> kSingleCell{{{0, 0, 0}}};
/** @brief Port canonique au milieu de l'arête nord. */
inline constexpr LocalPort kNorth{0, -1, 0, Direction::North};
/** @brief Port canonique au milieu de l'arête est. */
inline constexpr LocalPort kEast{1, 0, 0, Direction::East};
/** @brief Port canonique au milieu de l'arête sud. */
inline constexpr LocalPort kSouth{0, 1, 0, Direction::South};
/** @brief Port canonique au milieu de l'arête ouest. */
inline constexpr LocalPort kWest{-1, 0, 0, Direction::West};
/** @brief Voie droite nord-sud. */
inline constexpr std::array kStraightPorts{kNorth, kSouth};
/** @brief Courbe nord-est, rayon d'axe de voie de 0,5 cellule. */
inline constexpr std::array kCurvePorts{kNorth, kEast};
/** @brief Aiguillage à branche est, voie principale nord-sud. */
inline constexpr std::array kTurnoutEastPorts{kNorth, kSouth, kEast};
/** @brief Aiguillage à branche ouest, voie principale nord-sud. */
inline constexpr std::array kTurnoutWestPorts{kNorth, kSouth, kWest};
/** @brief Croisement ; les routes nord-sud et est-ouest restent indépendantes. */
inline constexpr std::array kCrossingPorts{kNorth, kSouth, kEast, kWest};
/** @brief Butoir accessible uniquement depuis le nord. */
inline constexpr std::array kBufferPorts{kNorth};

} // namespace tinytracks::railway
