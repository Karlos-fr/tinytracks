/**
 * @file palette_groups.hpp
 * @brief Regroupe les pièces de la palette sous les tuiles de la barre d'outils : taille de la
 *        palette, groupes de variantes et tuile qui porte chaque pièce.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Nombre de pièces de voie, routes et décors, dans l'ordre de editor::kPalettePieces. */
inline constexpr std::size_t kRailPaletteSize{93};
/**
 * @brief Nombre de véhicules du groupe « Matériel roulant » (N3.1), dans l'ordre de
 *        simulation::kVehicleKinds, placés après les pièces dans la palette de la barre.
 */
inline constexpr std::size_t kStockPaletteSize{6};
/** @brief Nombre d'éléments de la palette de la barre : pièces puis véhicules. */
inline constexpr std::size_t kPaletteSize{kRailPaletteSize + kStockPaletteSize};
/** @brief Nombre de tuiles de pièces de la barre, une par groupe de la palette. */
inline constexpr std::size_t kPieceTileCount{11};
/** @brief Plus grand nombre de variantes d'un groupe, donc de tuiles d'un menu déroulant. */
inline constexpr std::size_t kMaxFlyoutItems{30};
/** @brief Plus grand nombre de colonnes d'une fenêtre de choix en grille. */
inline constexpr std::size_t kMaxFlyoutColumns{5};

/** @brief Pièces consécutives de la palette réunies sous une même tuile de la barre. */
struct PieceGroup {
    /** @brief Index dans la palette de la première pièce du groupe. */
    std::size_t first{};
    /** @brief Nombre de pièces du groupe ; au-delà de 1, la tuile ouvre un menu déroulant. */
    std::size_t count{1};
    /** @brief Rang dans le groupe de la pièce montrée tant qu'aucune n'a été choisie. */
    std::size_t initial{};
    /**
     * @brief Nombre de variantes de chaque colonne de la fenêtre de choix, de gauche à droite ;
     *        tout à zéro pour une seule colonne.
     */
    std::array<std::uint8_t, kMaxFlyoutColumns> columns{};

    /**
     * @brief Indique si une pièce de la palette appartient au groupe.
     * @param piece Index dans la palette.
     * @return Vrai si first <= piece < first + count.
     */
    [[nodiscard]] constexpr bool contains(std::size_t piece) const noexcept {
        return piece >= first && piece < first + count;
    }
};

/**
 * @brief Groupes des tuiles de pièces, dans l'ordre de la barre : droit, rampe, courbes par rayon
 *        croissant (R32, R40, R56, R72, R88, R104, R120 ; R40, la courbe standard, est montrée
 *        par défaut), les trente aiguillages (N5.6, fenêtre en cinq colonnes : simples gauches,
 *        simples droits, courbes gauches, courbes droits, puis symétriques, triple et
 *        communications ; R40 gauche montré par défaut), croisement, les décors (sapin de Noël,
 *        P8.A1, montré par défaut, puis lampadaire, P8.B2), les arbres (N4.5 : « au hasard »
 *        montré par défaut, puis chêne, bouleau, peuplier, fruitier, sapin, pin parasol et
 *        buisson), les routes (P8.A2 : droite montrée
 *        par défaut, carrefour à feux, intersection en T avec stop, rond-point, passage à
 *        niveau), puis les virages de route aux rayons des courbes ferroviaires (R32 à R120) et
 *        à 90 degrés, montré par défaut ; les trente pièces complexes N6 (N6.10, fenêtre en cinq
 *        colonnes, traversée-jonction double gauche montrée par défaut) ; enfin le matériel
 *        roulant (N3.1) : diesel montrée par
 *        défaut, vapeur, wagon porte-conteneur, wagon-citerne, tombereau et voiture.
 */
inline constexpr std::array<PieceGroup, kPieceTileCount> kPieceGroups{
    PieceGroup{0, 1},
    PieceGroup{1, 1},
    PieceGroup{2, 7, 1},
    PieceGroup{9, 30, 1, {7, 7, 5, 5, 6}},
    PieceGroup{39, 1},
    PieceGroup{40, 2},
    PieceGroup{42, 8},
    PieceGroup{50, 5},
    PieceGroup{55, 8, 7},
    PieceGroup{63, 30, 0, {7, 6, 6, 6, 5}},
    PieceGroup{kRailPaletteSize, kStockPaletteSize}};

/**
 * @brief Vérifie que les groupes couvrent la palette, dans l'ordre et sans trou.
 * @param none Aucun paramètre.
 * @return Vrai si chaque groupe commence où finit le précédent, sans dépasser kMaxFlyoutItems,
 *         montre par défaut une de ses pièces et, s'il est en colonnes, les remplit toutes.
 */
[[nodiscard]] constexpr bool groupsCoverPalette() noexcept {
    std::size_t next = 0;
    for (const auto &group : kPieceGroups) {
        if (group.first != next || group.count == 0 || group.count > kMaxFlyoutItems ||
            group.initial >= group.count) {
            return false;
        }
        std::size_t inColumns = 0;
        for (const auto rows : group.columns) {
            inColumns += rows;
        }
        if (inColumns != 0 && inColumns != group.count) {
            return false;
        }
        next += group.count;
    }
    return next == kPaletteSize;
}

static_assert(groupsCoverPalette(), "les groupes de la barre doivent couvrir la palette");

/**
 * @brief Donne le rang d'un véhicule du groupe « Matériel roulant » d'après son index dans la
 *        palette de la barre.
 * @param piece Index dans la palette.
 * @return Rang dans simulation::kVehicleKinds, ou absence pour une pièce de voie.
 */
[[nodiscard]] constexpr std::optional<std::size_t> stockIndex(std::size_t piece) noexcept {
    if (piece < kRailPaletteSize || piece >= kPaletteSize) {
        return std::nullopt;
    }
    return piece - kRailPaletteSize;
}

/**
 * @brief Retrouve la tuile de la barre qui porte une pièce de la palette.
 * @param piece Index dans la palette.
 * @return Index de la tuile de pièce, ou absence si l'index est hors de la palette.
 */
[[nodiscard]] constexpr std::optional<std::size_t> pieceTileOf(std::size_t piece) noexcept {
    for (std::size_t tile = 0; tile < kPieceGroups.size(); ++tile) {
        if (kPieceGroups[tile].contains(piece)) {
            return tile;
        }
    }
    return std::nullopt;
}

} // namespace tinytracks::ui
