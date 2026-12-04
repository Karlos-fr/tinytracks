/**
 * @file toolbar.hpp
 * @brief Disposition, capture du pointeur et animations de la barre d'outils, sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "platform/common/input.hpp"
#include "ui/palette_groups.hpp"
#include "ui/rect.hpp"
#include "ui/theme.hpp"
#include "ui/tween.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Index de la tuile « Tourner ». */
inline constexpr std::size_t kRotateTile{kPieceTileCount};
/** @brief Index de la tuile « Supprimer ». */
inline constexpr std::size_t kDeleteTile{kPieceTileCount + 1};
/** @brief Index de la tuile « Pont / viaduc » (P6.F), après Supprimer. */
inline constexpr std::size_t kBridgeTile{kPieceTileCount + 2};
/** @brief Index de la tuile « Voitures » (P8.A3), après Pont / viaduc. */
inline constexpr std::size_t kCarTile{kPieceTileCount + 3};
/** @brief Index de la tuile « Copier », après le second séparateur. */
inline constexpr std::size_t kCopyTile{kPieceTileCount + 4};
/** @brief Index de la tuile « Coller ». */
inline constexpr std::size_t kPasteTile{kPieceTileCount + 5};
/** @brief Index de la tuile « Annuler » (P7.B), après Coller. */
inline constexpr std::size_t kUndoTile{kPieceTileCount + 6};
/** @brief Index de la tuile « Rétablir » (P7.B), dernière tuile. */
inline constexpr std::size_t kRedoTile{kPieceTileCount + 7};
/** @brief Nombre total de tuiles de la barre. */
inline constexpr std::size_t kToolTileCount{kPieceTileCount + 8};

/** @brief Nature d'une tuile de la barre d'outils. */
enum class ToolKind : std::uint8_t {
    /** @brief Choix d'une pièce de voie à poser. */
    Piece,
    /** @brief Rotation de la pièce à poser. */
    Rotate,
    /** @brief Suppression de la pièce sélectionnée. */
    Delete,
    /** @brief Commande pont ou viaduc sur les rails en hauteur sélectionnés. */
    Bridge,
    /**
     * @brief Mode voitures (P8.A3) : un clic sur une route ajoute une voiture, sur une voiture la
     *        retire.
     */
    Car,
    /** @brief Copie de la sélection dans le presse-papiers. */
    Copy,
    /** @brief Collage du presse-papiers en fantôme sous le pointeur. */
    Paste,
    /** @brief Annulation de la dernière modification du circuit. */
    Undo,
    /** @brief Rétablissement de la dernière modification annulée. */
    Redo,
};

/**
 * @brief Donne la nature d'une tuile d'après sa position dans la barre.
 * @param tile Index de tuile, de 0 à kToolTileCount - 1.
 * @return Pièce pour les kPieceTileCount premières, puis Tourner, Supprimer, Pont / viaduc,
 *         Voitures, Copier, Coller, Annuler et Rétablir.
 */
[[nodiscard]] constexpr ToolKind toolKind(std::size_t tile) noexcept {
    if (tile < kPieceTileCount) {
        return ToolKind::Piece;
    }
    switch (tile) {
    case kRotateTile:
        return ToolKind::Rotate;
    case kDeleteTile:
        return ToolKind::Delete;
    case kBridgeTile:
        return ToolKind::Bridge;
    case kCarTile:
        return ToolKind::Car;
    case kCopyTile:
        return ToolKind::Copy;
    case kUndoTile:
        return ToolKind::Undo;
    case kRedoTile:
        return ToolKind::Redo;
    default:
        return ToolKind::Paste;
    }
}

/** @brief Géométrie de la barre complètement dépliée, recalculée selon le viewport. */
struct ToolbarLayout {
    /** @brief Faux si la surface est trop petite pour afficher l'interface. */
    bool visible{};
    /** @brief Facteur d'échelle appliqué à toutes les dimensions de référence du thème. */
    double scale{1.0};
    /** @brief Centre du bouton rond, en pixels logiques. */
    core::Vec2 buttonCenter{};
    /** @brief Rayon du bouton rond au repos, en pixels logiques. */
    double buttonRadius{};
    /** @brief Panneau en forme de pilule complètement déplié. */
    Rect panel{};
    /** @brief Largeur du panneau replié, égale à sa hauteur (disque autour du bouton). */
    double collapsedWidth{};
    /**
     * @brief Tuiles au repos : les kPieceTileCount tuiles de pièces, puis Tourner, Supprimer,
     *        Pont / viaduc, Voitures, Copier, Coller, Annuler et Rétablir.
     */
    std::array<Rect, kToolTileCount> tiles{};
    /** @brief Trait vertical séparant les pièces des commandes. */
    Rect separator{};
    /**
     * @brief Trait vertical séparant les commandes d'édition (Tourner, Supprimer, Pont / viaduc,
     *        Voitures) du presse-papiers et de l'historique (Copier, Coller, Annuler, Rétablir).
     */
    Rect clipboardSeparator{};
};

/**
 * @brief Dimensionne la barre selon la hauteur de la fenêtre, sans déborder en largeur.
 *
 * L'échelle vaut 1 pour 600 pixels de haut, bornée par le thème, puis réduite si la barre
 * dépliée ne tient pas dans la largeur.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
[[nodiscard]] inline ToolbarLayout makeToolbarLayout(core::Viewport viewport) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 120.0 || viewport.height < 80.0) {
        return {};
    }
    // Largeur nécessaire à l'échelle 1 : marges, disque du bouton, tuiles suivies chacune d'un
    // espace (la dernière exceptée), deux séparateurs suivis d'un espace, et bout arrondi.
    constexpr double kPanelHeight = theme::kTileSize + 2.0 * theme::kPanelPadding;
    constexpr double kNeededWidth = 2.0 * theme::kMargin + kPanelHeight +
                                    kToolTileCount * theme::kTileSize +
                                    (kToolTileCount + 1) * theme::kTileGap +
                                    2.0 * theme::kSeparatorWidth + theme::kPanelEndPadding;
    double scale = theme::heightScale(viewport.height);
    scale = std::max(std::min(scale, viewport.width / kNeededWidth), theme::kNarrowScale);

    ToolbarLayout layout{};
    layout.visible = true;
    layout.scale = scale;
    const double margin = theme::kMargin * scale;
    const double height = kPanelHeight * scale;
    const double tile = theme::kTileSize * scale;
    const double gap = theme::kTileGap * scale;
    const double tileY = margin + theme::kPanelPadding * scale;
    layout.buttonCenter = {margin + height * 0.5, margin + height * 0.5};
    layout.buttonRadius = theme::kButtonDiameter * 0.5 * scale;
    layout.collapsedWidth = height;
    double x = margin + height;
    for (std::size_t index = 0; index < kPieceTileCount; ++index) {
        layout.tiles[index] = {x, tileY, tile, tile};
        x += tile + gap;
    }
    layout.separator = {x, margin + height * 0.25, theme::kSeparatorWidth * scale, height * 0.5};
    x += layout.separator.width + gap;
    layout.tiles[kRotateTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.tiles[kDeleteTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.tiles[kBridgeTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.tiles[kCarTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.clipboardSeparator = {x, margin + height * 0.25, theme::kSeparatorWidth * scale,
                                 height * 0.5};
    x += layout.clipboardSeparator.width + gap;
    layout.tiles[kCopyTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.tiles[kPasteTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.tiles[kUndoTile] = {x, tileY, tile, tile};
    x += tile + gap;
    layout.tiles[kRedoTile] = {x, tileY, tile, tile};
    x += tile;
    layout.panel = {margin, margin, x + theme::kPanelEndPadding * scale - margin, height};
    return layout;
}

/** @brief Géométrie au repos du menu déroulant d'une tuile de groupe, complètement ouvert. */
struct FlyoutLayout {
    /** @brief Panneau arrondi qui contient la colonne de tuiles. */
    Rect panel{};
    /** @brief Tuiles des variantes du groupe, de haut en bas ; seules les count premières
     *         servent. */
    std::array<Rect, kMaxFlyoutItems> items{};
    /** @brief Nombre de variantes du groupe. */
    std::size_t count{};
};

/**
 * @brief Place le menu déroulant d'une tuile de groupe : une colonne sous la tuile, hors de la
 *        barre, ou une grille de colonnes vers la droite (aiguillages).
 * @param layout Disposition de la barre de l'image.
 * @param tile Index de la tuile de pièce qui porte le groupe.
 * @return Colonne des variantes, vide si la tuile n'est pas un groupe de plusieurs pièces.
 */
[[nodiscard]] inline FlyoutLayout makeFlyoutLayout(const ToolbarLayout &layout,
                                                   std::size_t tile) noexcept {
    FlyoutLayout flyout{};
    if (!layout.visible || tile >= kPieceTileCount || kPieceGroups[tile].count < 2) {
        return flyout;
    }
    const double scale = layout.scale;
    const double padding = theme::kFlyoutPadding * scale;
    const double gap = theme::kTileGap * scale;
    const Rect &anchor = layout.tiles[tile];
    const auto &group = kPieceGroups[tile];
    flyout.count = group.count;
    const double top = layout.panel.y + layout.panel.height + theme::kFlyoutGap * scale + padding;
    // Grille éventuelle : les variantes remplissent chaque colonne de haut en bas, la première
    // colonne sous la tuile et les suivantes à sa droite.
    std::size_t column = 0;
    std::size_t row = 0;
    std::size_t columns = 1;
    double bottom = top;
    for (std::size_t index = 0; index < flyout.count; ++index) {
        if (group.columns[0] != 0 && row == group.columns[column]) {
            ++column;
            row = 0;
            columns = column + 1;
        }
        const double x = anchor.x + static_cast<double>(column) * (anchor.width + gap);
        const double y = top + static_cast<double>(row) * (anchor.height + gap);
        flyout.items[index] = {x, y, anchor.width, anchor.height};
        bottom = std::max(bottom, y + anchor.height);
        ++row;
    }
    const double width = static_cast<double>(columns) * (anchor.width + gap) - gap;
    flyout.panel = {anchor.x - padding, top - padding, width + 2.0 * padding,
                    bottom + 2.0 * padding - top};
    return flyout;
}

/** @brief État du jeu dont dépend l'apparence de la barre. */
struct ToolbarContext {
    /** @brief Pièce actuellement choisie dans la palette, ou absence. */
    std::optional<std::size_t> activePiece;
    /** @brief Vrai si une pièce est sélectionnée et peut donc être supprimée. */
    bool deleteEnabled{};
    /** @brief Vrai si la sélection n'est pas vide et peut donc être copiée. */
    bool copyEnabled{};
    /** @brief Vrai si le presse-papiers n'est pas vide et peut donc être collé. */
    bool pasteEnabled{};
    /** @brief Vrai si un collage est en cours (tuile Coller active, anneau miel). */
    bool pasteActive{};
    /** @brief Vrai si la sélection contient au moins un rail éligible au pont. */
    bool bridgeEnabled{};
    /**
     * @brief Vrai si une sélection existe : un clic sur la tuile Pont grisée demande alors la
     *        commande quand même, pour que le jeu explique doucement le refus (rampe, trop bas).
     */
    bool bridgeExplains{};
    /** @brief Vrai si une modification du circuit peut être annulée. */
    bool undoEnabled{};
    /** @brief Vrai si une modification annulée peut être rétablie. */
    bool redoEnabled{};
    /** @brief Vrai si le mode voitures est actif (tuile Voitures entourée de miel). */
    bool carActive{};
};

/**
 * @brief Indique si une tuile de commande est disponible dans un contexte donné.
 * @param tile Index de tuile, de 0 à kToolTileCount - 1.
 * @param context État du jeu affiché par la barre.
 * @return Toujours vrai pour les pièces, Tourner et Voitures ; sinon selon la sélection
 *         (Supprimer, Copier, rails éligibles pour Pont / viaduc), le presse-papiers ou le
 *         collage en cours (Coller) et l'historique (Annuler, Rétablir).
 */
[[nodiscard]] constexpr bool toolEnabled(std::size_t tile, const ToolbarContext &context) noexcept {
    switch (toolKind(tile)) {
    case ToolKind::Delete:
        return context.deleteEnabled;
    case ToolKind::Copy:
        return context.copyEnabled;
    case ToolKind::Bridge:
        return context.bridgeEnabled;
    case ToolKind::Paste:
        // Un collage en cours se repose en recliquant sur sa tuile.
        return context.pasteEnabled || context.pasteActive;
    case ToolKind::Undo:
        return context.undoEnabled;
    case ToolKind::Redo:
        return context.redoEnabled;
    case ToolKind::Piece:
    case ToolKind::Rotate:
    case ToolKind::Car:
        break;
    }
    return true;
}

/** @brief Commandes produites par la barre pendant une image. */
struct ToolbarActions {
    /** @brief Vrai si le pointeur appartient à l'interface : le monde ne doit pas le traiter. */
    bool consumed{};
    /** @brief Vrai si le bouton rond a ouvert ou fermé la barre. */
    bool toggled{};
    /** @brief Pièce choisie, index dans editor::kPalettePieces (palette, pas tuile). */
    std::optional<std::size_t> piece;
    /** @brief Rotation de la pièce à poser demandée. */
    bool rotate{};
    /** @brief Suppression de la sélection demandée (jamais émise sans sélection). */
    bool remove{};
    /** @brief Copie de la sélection demandée (jamais émise sans sélection). */
    bool copy{};
    /** @brief Collage demandé, ou fantôme à reposer si un collage est en cours. */
    bool paste{};
    /** @brief Annulation demandée (jamais émise sans étape à annuler). */
    bool undo{};
    /** @brief Rétablissement demandé (jamais émis sans étape à rétablir). */
    bool redo{};
    /**
     * @brief Commande pont ou viaduc demandée : avec un rail éligible, ou sur la tuile grisée
     *        d'une sélection inéligible (le refus est alors expliqué) ; jamais sans sélection.
     */
    bool bridge{};
    /** @brief Bascule du mode voitures demandée. */
    bool car{};
};

/** @brief Élément dont l'info-bulle est affichée. */
enum class TooltipTarget : std::uint8_t {
    /** @brief Aucune info-bulle. */
    None,
    /** @brief Bouton rond d'ouverture de la barre. */
    Button,
    /** @brief Une tuile de la barre, désignée par ToolbarView::tooltipTile. */
    Tile,
    /** @brief Une variante du menu déroulant, désignée par ToolbarView::tooltipPiece. */
    FlyoutItem,
};

/** @brief Apparence animée d'une tuile pour l'image courante. */
struct ToolbarTileView {
    /** @brief Rectangle de la tuile au repos, avant échelle et remontée. */
    Rect bounds{};
    /** @brief Nature de la tuile. */
    ToolKind kind{ToolKind::Piece};
    /** @brief Échelle animée autour du centre de la tuile (1 au repos). */
    double scale{1.0};
    /** @brief Remontée vers le haut, en pixels logiques. */
    double lift{};
    /** @brief Vrai si le pointeur survole la tuile. */
    bool hovered{};
    /** @brief Vrai pour la pièce choisie ou le collage en cours (anneau miel). */
    bool active{};
    /** @brief Faux pour une commande indisponible, dessinée grisée. */
    bool enabled{true};
    /** @brief Pièce montrée par une tuile de pièce, index dans la palette. */
    std::size_t piece{};
    /** @brief Vrai pour une tuile de groupe : étiquette de rayon et chevron du menu déroulant. */
    bool group{};
    /** @brief Rotation du chevron, de 0 (menu fermé, pointe en bas) à 1 (ouvert, en haut). */
    double chevron{};
};

/** @brief Apparence animée d'une variante du menu déroulant pour l'image courante. */
struct FlyoutItemView {
    /** @brief Tuile au repos, menu ouvert, avant la chute d'apparition. */
    Rect bounds{};
    /** @brief Pièce de la variante, index dans la palette. */
    std::size_t piece{};
    /** @brief Échelle animée autour du centre (apparition et ressort de survol). */
    double scale{1.0};
    /** @brief Remontée vers le haut : survol, plus le reste de la chute d'apparition. */
    double lift{};
    /** @brief Opacité propre de la tuile, de 0 à 1, qui s'ouvre en cascade. */
    double alpha{};
    /** @brief Vrai si le pointeur survole la tuile. */
    bool hovered{};
    /** @brief Vrai pour la pièce choisie (anneau miel). */
    bool active{};
};

/** @brief Vue en lecture seule du menu déroulant d'un groupe. */
struct FlyoutView {
    /** @brief Opacité du panneau, de 0 (fermé et caché) à 1. */
    double alpha{};
    /** @brief Tuile de la barre qui porte le menu, conservée pendant la fermeture. */
    std::size_t tile{};
    /** @brief Panneau à sa hauteur animée de l'image. */
    Rect panel{};
    /** @brief Nombre de variantes affichées. */
    std::size_t count{};
    /** @brief Variantes du groupe, de haut en bas ; seules les count premières servent. */
    std::array<FlyoutItemView, kMaxFlyoutItems> items{};
};

/** @brief Vue en lecture seule de la barre, transmise au renderer. */
struct ToolbarView {
    /** @brief Disposition complètement dépliée de l'image. */
    ToolbarLayout layout{};
    /** @brief Vrai si la barre est ouverte ou en cours d'ouverture. */
    bool open{};
    /** @brief Échelle animée du bouton rond. */
    double buttonScale{1.0};
    /** @brief Panneau à sa largeur animée de l'image. */
    Rect panel{};
    /** @brief Opacité du panneau, de 0 (replié et caché) à 1. */
    double panelAlpha{};
    /** @brief Opacité du contenu du panneau (tuiles et séparateurs), de 0 à 1. */
    double contentAlpha{};
    /** @brief Apparence des kToolTileCount tuiles, dans l'ordre de la barre. */
    std::array<ToolbarTileView, kToolTileCount> tiles{};
    /** @brief Menu déroulant du groupe ouvert, ou en cours de fermeture. */
    FlyoutView flyout{};
    /** @brief Élément décrit par l'info-bulle, conservé pendant son fondu de sortie. */
    TooltipTarget tooltipTarget{TooltipTarget::None};
    /** @brief Index de la tuile décrite lorsque tooltipTarget vaut Tile. */
    std::size_t tooltipTile{};
    /** @brief Pièce décrite (index dans la palette), pour une tuile de pièce ou une variante. */
    std::size_t tooltipPiece{};
    /** @brief Vrai si la bulle se place à droite de l'élément (variante) plutôt que dessous. */
    bool tooltipBeside{};
    /** @brief Opacité de l'info-bulle, de 0 à 1. */
    double tooltipAlpha{};
    /**
     * @brief Point où se trouve la pointe de l'info-bulle, en pixels logiques : sous l'élément
     *        (bulle dessous) ou à sa droite (bulle à côté).
     */
    core::Vec2 tooltipAnchor{};
    /** @brief Glissement restant de l'info-bulle, en pixels logiques (vers le bas ou la droite). */
    double tooltipOffset{};
};

/**
 * @brief Contrôleur de la barre d'outils : capture, actions, survol, info-bulles et animations.
 *
 * Toutes les animations avancent avec le temps réel de l'image, indépendamment du pas fixe de la
 * simulation. Un geste commencé sur l'interface lui appartient jusqu'au relâchement.
 */
class ToolbarController {
public:
    /**
     * @brief Traite les entrées de l'image et fait avancer les animations.
     * @param context État du jeu affiché par la barre (pièce active, sélection).
     * @param input Actions normalisées de cette image.
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Commandes à appliquer et indication de capture du pointeur.
     */
    [[nodiscard]] ToolbarActions update(const ToolbarContext &context,
                                        const platform::InputActions &input,
                                        core::Viewport viewport, double seconds) noexcept;

    /**
     * @brief Consulte l'état à dessiner, calculé lors du dernier update.
     * @param none Aucun paramètre.
     * @return Vue en lecture seule, valable jusqu'au prochain update.
     */
    [[nodiscard]] const ToolbarView &view() const noexcept;

    /**
     * @brief Indique si la barre est ouverte (ou en cours d'ouverture).
     * @param none Aucun paramètre.
     * @return Vrai après une ouverture par le bouton rond.
     */
    [[nodiscard]] bool isOpen() const noexcept;

    /**
     * @brief Donne la tuile de groupe dont le menu déroulant est ouvert.
     * @param none Aucun paramètre.
     * @return Index de la tuile, ou absence si aucun menu n'est ouvert.
     */
    [[nodiscard]] std::optional<std::size_t> openFlyout() const noexcept;

    /**
     * @brief Donne la pièce que montre une tuile de pièce : la pièce choisie si elle est du
     *        groupe, sinon la dernière variante choisie dans ce groupe.
     * @param tile Index de la tuile de pièce, de 0 à kPieceTileCount - 1.
     * @param activePiece Pièce actuellement choisie dans la palette, ou absence.
     * @return Index dans la palette ; la pièce initiale du groupe tant que rien n'a été choisi.
     */
    [[nodiscard]] std::size_t shownPiece(std::size_t tile,
                                         std::optional<std::size_t> activePiece) const noexcept;

    /**
     * @brief Libère le pointeur et oublie le survol, par exemple lors d'une suspension.
     *
     * L'ouverture de la barre est conservée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releasePointer() noexcept;

    /**
     * @brief Revient à l'état initial : barre fermée, animations au repos.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

private:
    /**
     * @brief Construit les ressorts des tuiles au repos (échelle 1, vitesse nulle).
     * @param none Aucun paramètre.
     * @return Un ressort par tuile de la barre.
     */
    [[nodiscard]] static constexpr std::array<SpringState, kToolTileCount> restingTiles() noexcept {
        std::array<SpringState, kToolTileCount> tiles{};
        for (auto &tile : tiles) {
            tile = SpringState{1.0, 0.0};
        }
        return tiles;
    }

    /**
     * @brief Construit les ressorts des variantes d'un menu déroulant au repos.
     * @param none Aucun paramètre.
     * @return Un ressort par emplacement de variante.
     */
    [[nodiscard]] static constexpr std::array<SpringState, kMaxFlyoutItems>
    restingItems() noexcept {
        std::array<SpringState, kMaxFlyoutItems> items{};
        for (auto &item : items) {
            item = SpringState{1.0, 0.0};
        }
        return items;
    }

    /**
     * @brief Donne la variante montrée par défaut par chaque tuile (PieceGroup::initial).
     * @param none Aucun paramètre.
     * @return Index dans la palette, une valeur par tuile de pièce.
     */
    [[nodiscard]] static constexpr std::array<std::size_t, kPieceTileCount>
    initialChoices() noexcept {
        std::array<std::size_t, kPieceTileCount> choices{};
        for (std::size_t tile = 0; tile < kPieceTileCount; ++tile) {
            choices[tile] = kPieceGroups[tile].first + kPieceGroups[tile].initial;
        }
        return choices;
    }

    /**
     * @brief Donne la première tuile dont le groupe a plusieurs pièces.
     * @param none Aucun paramètre.
     * @return Index de la tuile, ou 0 si aucun groupe n'a de variantes.
     */
    [[nodiscard]] static constexpr std::size_t firstGroupTile() noexcept {
        for (std::size_t tile = 0; tile < kPieceTileCount; ++tile) {
            if (kPieceGroups[tile].count > 1) {
                return tile;
            }
        }
        return 0;
    }

    /** @brief Nature de l'élément sous le pointeur. */
    enum class HitKind : std::uint8_t {
        /** @brief Hors de l'interface. */
        None,
        /** @brief Bouton rond. */
        Button,
        /** @brief Fond du panneau, entre les tuiles. */
        Panel,
        /** @brief Une tuile, dont Hit::index est l'index dans la barre. */
        Tile,
        /** @brief Fond du menu déroulant, entre ses variantes. */
        FlyoutPanel,
        /** @brief Une variante du menu déroulant, dont Hit::index est l'index dans la palette. */
        FlyoutItem,
        /** @brief Geste sur le monde qui a refermé le menu déroulant, sans autre effet. */
        Dismiss,
    };

    /** @brief Élément de l'interface désigné par le pointeur. */
    struct Hit {
        /** @brief Nature de l'élément. */
        HitKind kind{HitKind::None};
        /** @brief Index de tuile (Tile) ou de pièce de la palette (FlyoutItem), zéro sinon. */
        std::size_t index{};

        /**
         * @brief Compare deux éléments désignés.
         * @param other Élément comparé.
         * @return Vrai s'ils désignent le même élément.
         */
        [[nodiscard]] bool operator==(const Hit &other) const noexcept {
            const bool indexed = kind == HitKind::Tile || kind == HitKind::FlyoutItem;
            return kind == other.kind && (!indexed || index == other.index);
        }
    };

    /**
     * @brief Indique si un élément fait partie du menu déroulant ouvert ou de sa tuile.
     * @param hit Élément désigné par le pointeur.
     * @return Vrai pour le fond et les variantes du menu, et pour la tuile qui le porte.
     */
    [[nodiscard]] bool belongsToFlyout(const Hit &hit) const noexcept;

    /**
     * @brief Mémorise, pour chaque groupe, la variante choisie en dernier.
     * @param context État du jeu de l'image, pièce choisie à cette image comprise.
     * @return Aucun (void).
     */
    void rememberChoice(const ToolbarContext &context) noexcept;

    /**
     * @brief Avancement de l'apparition d'une variante, en cascade de haut en bas.
     * @param index Rang de la variante dans le menu, depuis le haut.
     * @param count Nombre de variantes du menu.
     * @return Avancement de 0 (cachée) à 1 (en place).
     */
    [[nodiscard]] double itemProgress(std::size_t index, std::size_t count) const noexcept;

    /**
     * @brief Calcule la largeur animée du panneau d'après l'avancement du dépliement.
     * @param layout Disposition dépliée de l'image.
     * @return Panneau à sa largeur courante, avec dépassement easeOutBack.
     */
    [[nodiscard]] Rect animatedPanel(const ToolbarLayout &layout) const noexcept;

    /**
     * @brief Opacité du contenu, qui apparaît pendant la seconde partie du dépliement.
     * @param none Aucun paramètre.
     * @return Opacité de 0 à 1.
     */
    [[nodiscard]] double contentAlpha() const noexcept;

    /**
     * @brief Détermine l'élément de l'interface situé sous le pointeur.
     * @param layout Disposition dépliée de l'image.
     * @param pointer Position du pointeur en pixels logiques.
     * @return Bouton rond, variante ou fond du menu déroulant ouvert, tuile, fond du panneau, ou
     *         aucun élément.
     */
    [[nodiscard]] Hit hitTest(const ToolbarLayout &layout, core::Vec2 pointer) const noexcept;

    /**
     * @brief Produit la commande associée à un élément cliqué.
     * @param hit Élément pressé puis relâché sans glissement.
     * @param context État du jeu (pièce choisie, sélection, presse-papiers, historique) : une
     *        commande indisponible n'est pas émise.
     * @param result Commandes de l'image, complétées sur place.
     * @return Aucun (void).
     */
    void trigger(const Hit &hit, const ToolbarContext &context, ToolbarActions &result) noexcept;

    /**
     * @brief Met à jour le survol, sa minuterie et le fondu de l'info-bulle.
     * @param hovered Élément survolé, ou aucun pendant un geste capturé ailleurs.
     * @param dt Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateHover(const Hit &hovered, double dt) noexcept;

    /**
     * @brief Fait avancer les ressorts du bouton et des tuiles ainsi que la respiration.
     * @param context État du jeu (tuile active, suppression disponible).
     * @param hit Élément actuellement sous le pointeur.
     * @param dt Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void animate(const ToolbarContext &context, const Hit &hit, double dt) noexcept;

    /**
     * @brief Compose la vue en lecture seule de l'image.
     * @param layout Disposition dépliée de l'image.
     * @param context État du jeu affiché par la barre.
     * @return Aucun (void).
     */
    void buildView(const ToolbarLayout &layout, const ToolbarContext &context) noexcept;

    /**
     * @brief Compose la vue du menu déroulant : panneau qui s'allonge, variantes en cascade.
     * @param layout Disposition dépliée de l'image.
     * @param context État du jeu (pièce choisie).
     * @param breath Facteur de respiration de la tuile active.
     * @return Aucun (void).
     */
    void buildFlyoutView(const ToolbarLayout &layout, const ToolbarContext &context,
                         double breath) noexcept;

    /**
     * @brief Compose l'info-bulle : sous une tuile de la barre, ou à droite d'une variante.
     * @param layout Disposition dépliée de l'image.
     * @param context État du jeu (pièce montrée par une tuile de groupe).
     * @return Aucun (void).
     */
    void buildTooltipView(const ToolbarLayout &layout, const ToolbarContext &context) noexcept;

    /** @brief Vrai si la barre est ouverte ou en cours d'ouverture. */
    bool open_{};
    /** @brief Avancement linéaire du dépliement, de 0 (replié) à 1 (déplié). */
    double unfold_{};
    /** @brief Vrai si un geste commencé sur l'interface est en cours. */
    bool capturing_{};
    /** @brief Élément propriétaire du geste en cours. */
    Hit capture_{};
    /** @brief Élément survolé lors de la dernière image. */
    Hit hovered_{};
    /** @brief Durée de survol continu de hovered_, en secondes. */
    double hoverSeconds_{};
    /** @brief Élément décrit par l'info-bulle, conservé pendant le fondu de sortie. */
    Hit tooltipShown_{};
    /** @brief Opacité courante de l'info-bulle, de 0 à 1. */
    double tooltipAlpha_{};
    /** @brief Masque l'info-bulle après un clic jusqu'à ce que le pointeur change d'élément. */
    bool tooltipSuppressed_{};
    /** @brief Ressort de l'échelle du bouton rond. */
    SpringState button_{1.0, 0.0};
    /** @brief Ressorts de l'échelle des tuiles. */
    std::array<SpringState, kToolTileCount> tiles_{restingTiles()};
    /** @brief Dernière variante choisie dans chaque groupe, index dans la palette. */
    std::array<std::size_t, kPieceTileCount> choice_{initialChoices()};
    /** @brief Tuile de groupe dont le menu déroulant est ouvert, ou absence. */
    std::optional<std::size_t> flyoutTile_;
    /**
     * @brief Tuile du dernier menu ouvert, conservée pour dessiner sa fermeture ; vaut au départ
     *        le premier groupe à plusieurs pièces (les courbes).
     */
    std::size_t flyoutShown_{firstGroupTile()};
    /** @brief Avancement linéaire de l'ouverture du menu déroulant, de 0 à 1. */
    double flyout_{};
    /** @brief Ressorts de l'échelle des variantes du menu déroulant. */
    std::array<SpringState, kMaxFlyoutItems> items_{restingItems()};
    /** @brief Phase de la respiration de la tuile active, en secondes dans [0, période[. */
    double breathSeconds_{};
    /** @brief Vue calculée lors du dernier update. */
    ToolbarView view_{};
};

} // namespace tinytracks::ui
