/**
 * @file grid.hpp
 * @brief Coordonnées de grille discrètes et découpage spatial en zones.
 */
#pragma once

#include <compare>
#include <cstdint>

/** @brief Repère logique du monde, sans dépendance graphique. */
namespace tinytracks::world {

/** @brief Largeur et longueur d'une zone en cellules logiques. */
inline constexpr std::int32_t kZoneSize = 16;

/** @brief Cellule logique ; les dimensions physiques sont définies en P2.02. */
struct GridCell {
    /** @brief Abscisse horizontale X en cellules. */
    std::int32_t x{};
    /** @brief Ordonnée horizontale Z en cellules. */
    std::int32_t z{};
    /** @brief Niveau vertical discret, zéro pour le niveau de référence. */
    std::int32_t level{};

    /**
     * @brief Compare les trois coordonnées logiques.
     * @param other Cellule comparée.
     * @return Ordre lexicographique X, Z, niveau.
     */
    auto operator<=>(const GridCell &other) const noexcept = default;
};

/** @brief Coordonnées d'une zone horizontale couvrant tous ses niveaux. */
struct ZoneCoord {
    /** @brief Indice de zone sur X. */
    std::int32_t x{};
    /** @brief Indice de zone sur Z. */
    std::int32_t z{};

    /**
     * @brief Compare les coordonnées de zones pour un parcours déterministe.
     * @param other Zone comparée.
     * @return Ordre lexicographique X, Z.
     */
    auto operator<=>(const ZoneCoord &other) const noexcept = default;
};

/**
 * @brief Calcule le quotient arrondi vers moins l'infini pour une coordonnée signée.
 * @param cell Coordonnée en cellules, y compris les valeurs négatives.
 * @return Indice de zone contenant la cellule.
 */
[[nodiscard]] constexpr std::int32_t zoneIndex(std::int32_t cell) noexcept {
    return cell / kZoneSize - (cell % kZoneSize < 0 ? 1 : 0);
}

/**
 * @brief Calcule la position d'une cellule à l'intérieur de sa zone.
 * @param cell Coordonnée en cellules.
 * @return Indice local compris entre zéro et kZoneSize moins un.
 */
[[nodiscard]] constexpr std::int32_t localIndex(std::int32_t cell) noexcept {
    const auto remainder = cell % kZoneSize;
    return remainder < 0 ? remainder + kZoneSize : remainder;
}

/**
 * @brief Détermine la zone d'ancrage d'une cellule.
 * @param cell Coordonnées logiques de la cellule.
 * @return Zone horizontale correspondante.
 */
[[nodiscard]] constexpr ZoneCoord zoneOf(GridCell cell) noexcept {
    return {zoneIndex(cell.x), zoneIndex(cell.z)};
}

} // namespace tinytracks::world
