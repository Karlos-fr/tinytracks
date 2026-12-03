/**
 * @file toolbar.hpp
 * @brief Disposition, capture du pointeur et animations de la barre d'outils, sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "platform/common/input.hpp"
#include "ui/theme.hpp"
#include "ui/tween.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Rectangle en pixels logiques, origine en haut à gauche. */
struct Rect {
    /** @brief Abscisse du bord gauche. */
    double x{};
    /** @brief Ordonnée du bord supérieur. */
    double y{};
    /** @brief Largeur du rectangle. */
    double width{};
    /** @brief Hauteur du rectangle. */
    double height{};

    /**
     * @brief Teste si un point est dans le rectangle semi-ouvert.
     * @param point Position écran en pixels logiques.
     * @return Vrai si le point est à l'intérieur.
     */
    [[nodiscard]] bool contains(core::Vec2 point) const noexcept {
        return point.x >= x && point.y >= y && point.x < x + width && point.y < y + height;
    }

    /**
     * @brief Calcule le centre du rectangle.
     * @param none Aucun paramètre.
     * @return Centre en pixels logiques.
     */
    [[nodiscard]] core::Vec2 center() const noexcept {
        return {x + width * 0.5, y + height * 0.5};
    }
};

/** @brief Nombre de pièces de la palette, dans l'ordre de editor::kPalettePieces. */
inline constexpr std::size_t kPaletteSize{27};
/** @brief Nombre de tuiles de pièces de la barre, une par groupe de la palette. */
inline constexpr std::size_t kPieceTileCount{9};
/** @brief Plus grand nombre de variantes d'un groupe, donc de tuiles d'un menu déroulant. */
inline constexpr std::size_t kMaxFlyoutItems{8};

/** @brief Pièces consécutives de la palette réunies sous une même tuile de la barre. */
struct PieceGroup {
    /** @brief Index dans la palette de la première pièce du groupe. */
    std::size_t first{};
    /** @brief Nombre de pièces du groupe ; au-delà de 1, la tuile ouvre un menu déroulant. */
    std::size_t count{1};
    /** @brief Rang dans le groupe de la pièce montrée tant qu'aucune n'a été choisie. */
    std::size_t initial{};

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
 *        par défaut), aiguillages gauche et droit, croisement, les décors (sapin de Noël,
 *        P8.A1, montré par défaut, puis lampadaire, P8.B2), les routes (P8.A2 : droite montrée par défaut, carrefour à feux, intersection en
 *        T avec stop, rond-point, passage à niveau), puis les virages de route aux rayons des
 *        courbes ferroviaires (R32 à R120) et à 90 degrés, montré par défaut.
 */
inline constexpr std::array<PieceGroup, kPieceTileCount> kPieceGroups{
    PieceGroup{0, 1},  PieceGroup{1, 1},  PieceGroup{2, 7, 1},
    PieceGroup{9, 1},  PieceGroup{10, 1}, PieceGroup{11, 1},
    PieceGroup{12, 2}, PieceGroup{14, 5}, PieceGroup{19, 8, 7}};

/**
 * @brief Vérifie que les groupes couvrent la palette, dans l'ordre et sans trou.
 * @param none Aucun paramètre.
 * @return Vrai si chaque groupe commence où finit le précédent, sans dépasser kMaxFlyoutItems,
 *         et montre par défaut une de ses pièces.
 */
[[nodiscard]] constexpr bool groupsCoverPalette() noexcept {
    std::size_t next = 0;
    for (const auto &group : kPieceGroups) {
        if (group.first != next || group.count == 0 || group.count > kMaxFlyoutItems ||
            group.initial >= group.count) {
            return false;
        }
        next += group.count;
    }
    return next == kPaletteSize;
}

static_assert(groupsCoverPalette(), "les groupes de la barre doivent couvrir la palette");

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
    /** @brief Tuiles au repos : six tuiles de pièces, Tourner, Supprimer, Pont / viaduc, Copier
     *         puis Coller. */
    std::array<Rect, kToolTileCount> tiles{};
    /** @brief Trait vertical séparant les pièces des commandes. */
    Rect separator{};
    /** @brief Trait vertical séparant les commandes d'édition (Tourner, Supprimer, Pont) du
     *         presse-papiers (Copier, Coller). */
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
    constexpr double kNeededWidth =
        2.0 * theme::kMargin + kPanelHeight + kToolTileCount * theme::kTileSize +
        kToolTileCount * theme::kTileGap + 2.0 * theme::kSeparatorWidth + theme::kPanelEndPadding;
    double scale =
        std::clamp(viewport.height / theme::kReferenceHeight, theme::kMinScale, theme::kMaxScale);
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
 *        barre.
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
    flyout.count = kPieceGroups[tile].count;
    double y = layout.panel.y + layout.panel.height + theme::kFlyoutGap * scale + padding;
    for (std::size_t index = 0; index < flyout.count; ++index) {
        flyout.items[index] = {anchor.x, y, anchor.width, anchor.height};
        y += anchor.height + gap;
    }
    const double top = flyout.items[0].y - padding;
    flyout.panel = {anchor.x - padding, top, anchor.width + 2.0 * padding, y - gap + padding - top};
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
 * @return Vrai pour les pièces et Tourner ; selon la sélection (rails éligibles pour le pont)
 *         ou le presse-papiers sinon.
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
    /** @brief Opacité du contenu du panneau (tuiles et séparateur), de 0 à 1. */
    double contentAlpha{};
    /** @brief Apparence des onze tuiles. */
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
                                        core::Viewport viewport, double seconds) noexcept {
        ToolbarActions result{};
        const auto layout = makeToolbarLayout(viewport);
        const double dt =
            std::isfinite(seconds) && seconds > 0.0 ? std::min(seconds, kMaxAnimationStep) : 0.0;
        if (!layout.visible) {
            releasePointer();
            view_ = {};
            return result;
        }
        const Hit hit = hitTest(layout, input.pointer);
        if (input.cancel) {
            result.consumed = capturing_;
            capturing_ = false;
        }
        if (input.pressed && flyoutTile_ && !belongsToFlyout(hit)) {
            // Un appui hors du menu déroulant et de sa tuile le referme. Sur le monde, ce geste
            // ne sert qu'à fermer : il appartient à l'interface jusqu'au relâchement, pour ne
            // pas poser une pièce par mégarde.
            flyoutTile_.reset();
            if (hit.kind == HitKind::None) {
                capture_ = {HitKind::Dismiss, 0};
                capturing_ = true;
            }
        }
        if (input.pressed && hit.kind != HitKind::None) {
            capture_ = hit;
            capturing_ = true;
            tooltipSuppressed_ = true;
        }
        result.consumed = result.consumed || capturing_ || hit.kind != HitKind::None;
        if (input.released && capturing_) {
            if (input.tap && hit == capture_) {
                trigger(hit, context, result);
            }
            capturing_ = false;
        }
        if (!open_) {
            flyoutTile_.reset();
        }
        updateHover(capturing_ && !(hit == capture_) ? Hit{} : hit, dt);
        unfold_ = approachLinear(unfold_, open_ ? 1.0 : 0.0, theme::kUnfoldSeconds, dt);
        flyout_ = approachLinear(flyout_, flyoutTile_ ? 1.0 : 0.0, theme::kFlyoutSeconds, dt);
        // La pièce choisie à cette image est affichée active sans attendre l'image suivante.
        ToolbarContext shown = context;
        if (result.piece) {
            shown.activePiece = result.piece;
        }
        rememberChoice(shown);
        animate(shown, hit, dt);
        buildView(layout, shown);
        return result;
    }

    /**
     * @brief Consulte l'état à dessiner, calculé lors du dernier update.
     * @param none Aucun paramètre.
     * @return Vue en lecture seule, valable jusqu'au prochain update.
     */
    [[nodiscard]] const ToolbarView &view() const noexcept {
        return view_;
    }

    /**
     * @brief Indique si la barre est ouverte (ou en cours d'ouverture).
     * @param none Aucun paramètre.
     * @return Vrai après une ouverture par le bouton rond.
     */
    [[nodiscard]] bool isOpen() const noexcept {
        return open_;
    }

    /**
     * @brief Donne la tuile de groupe dont le menu déroulant est ouvert.
     * @param none Aucun paramètre.
     * @return Index de la tuile, ou absence si aucun menu n'est ouvert.
     */
    [[nodiscard]] std::optional<std::size_t> openFlyout() const noexcept {
        return flyoutTile_;
    }

    /**
     * @brief Donne la pièce que montre une tuile de pièce : la pièce choisie si elle est du
     *        groupe, sinon la dernière variante choisie dans ce groupe.
     * @param tile Index de la tuile de pièce, de 0 à kPieceTileCount - 1.
     * @param activePiece Pièce actuellement choisie dans la palette, ou absence.
     * @return Index dans la palette ; la pièce initiale du groupe tant que rien n'a été choisi.
     */
    [[nodiscard]] std::size_t shownPiece(std::size_t tile,
                                         std::optional<std::size_t> activePiece) const noexcept {
        if (tile >= kPieceTileCount) {
            return 0;
        }
        if (activePiece && kPieceGroups[tile].contains(*activePiece)) {
            return *activePiece;
        }
        return choice_[tile];
    }

    /**
     * @brief Libère le pointeur et oublie le survol, par exemple lors d'une suspension.
     *
     * L'ouverture de la barre est conservée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releasePointer() noexcept {
        capturing_ = false;
        capture_ = {};
        hovered_ = {};
        hoverSeconds_ = 0.0;
        tooltipAlpha_ = 0.0;
        tooltipShown_ = {};
        tooltipSuppressed_ = false;
    }

    /**
     * @brief Revient à l'état initial : barre fermée, animations au repos.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        *this = ToolbarController{};
    }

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
        /** @brief Une tuile, désignée par Hit::tile. */
        Tile,
        /** @brief Fond du menu déroulant, entre ses variantes. */
        FlyoutPanel,
        /** @brief Une variante du menu déroulant ; Hit::tile est son index dans la palette. */
        FlyoutItem,
        /** @brief Geste sur le monde qui a refermé le menu déroulant, sans autre effet. */
        Dismiss,
    };

    /** @brief Élément de l'interface désigné par le pointeur. */
    struct Hit {
        /** @brief Nature de l'élément. */
        HitKind kind{HitKind::None};
        /** @brief Index de tuile (Tile) ou de pièce de la palette (FlyoutItem). */
        std::size_t tile{};

        /**
         * @brief Compare deux éléments désignés.
         * @param other Élément comparé.
         * @return Vrai s'ils désignent le même élément.
         */
        [[nodiscard]] bool operator==(const Hit &other) const noexcept {
            const bool indexed = kind == HitKind::Tile || kind == HitKind::FlyoutItem;
            return kind == other.kind && (!indexed || tile == other.tile);
        }
    };

    /**
     * @brief Indique si un élément fait partie du menu déroulant ouvert ou de sa tuile.
     * @param hit Élément désigné par le pointeur.
     * @return Vrai pour le fond et les variantes du menu, et pour la tuile qui le porte.
     */
    [[nodiscard]] bool belongsToFlyout(const Hit &hit) const noexcept {
        return hit.kind == HitKind::FlyoutPanel || hit.kind == HitKind::FlyoutItem ||
               (hit.kind == HitKind::Tile && flyoutTile_ && hit.tile == *flyoutTile_);
    }

    /**
     * @brief Mémorise, pour chaque groupe, la variante choisie en dernier.
     * @param context État du jeu de l'image, pièce choisie à cette image comprise.
     * @return Aucun (void).
     */
    void rememberChoice(const ToolbarContext &context) noexcept {
        if (!context.activePiece) {
            return;
        }
        if (const auto tile = pieceTileOf(*context.activePiece)) {
            choice_[*tile] = *context.activePiece;
        }
    }

    /**
     * @brief Avancement de l'apparition d'une variante, en cascade de haut en bas.
     * @param index Rang de la variante dans le menu, depuis le haut.
     * @param count Nombre de variantes du menu.
     * @return Avancement de 0 (cachée) à 1 (en place).
     */
    [[nodiscard]] double itemProgress(std::size_t index, std::size_t count) const noexcept {
        const double span = 1.0 + theme::kFlyoutStagger * static_cast<double>(count - 1);
        return std::clamp(flyout_ * span - theme::kFlyoutStagger * static_cast<double>(index), 0.0,
                          1.0);
    }

    /**
     * @brief Calcule la largeur animée du panneau d'après l'avancement du dépliement.
     * @param layout Disposition dépliée de l'image.
     * @return Panneau à sa largeur courante, avec dépassement easeOutBack.
     */
    [[nodiscard]] Rect animatedPanel(const ToolbarLayout &layout) const noexcept {
        Rect panel = layout.panel;
        panel.width = layout.collapsedWidth +
                      (layout.panel.width - layout.collapsedWidth) * easeOutBack(unfold_);
        return panel;
    }

    /**
     * @brief Opacité du contenu, qui apparaît pendant la seconde partie du dépliement.
     * @param none Aucun paramètre.
     * @return Opacité de 0 à 1.
     */
    [[nodiscard]] double contentAlpha() const noexcept {
        return std::clamp((unfold_ - 0.3) / 0.7, 0.0, 1.0);
    }

    /**
     * @brief Détermine l'élément de l'interface situé sous le pointeur.
     * @param layout Disposition dépliée de l'image.
     * @param pointer Position du pointeur en pixels logiques.
     * @return Bouton, tuile, fond du panneau ou aucun élément.
     */
    [[nodiscard]] Hit hitTest(const ToolbarLayout &layout, core::Vec2 pointer) const noexcept {
        if (!std::isfinite(pointer.x) || !std::isfinite(pointer.y)) {
            return {};
        }
        const double dx = pointer.x - layout.buttonCenter.x;
        const double dy = pointer.y - layout.buttonCenter.y;
        if (dx * dx + dy * dy <= layout.buttonRadius * layout.buttonRadius) {
            return {HitKind::Button, 0};
        }
        // Les variantes ne réagissent qu'une fois le menu assez ouvert pour être lisible.
        if (flyoutTile_ && flyout_ >= 0.5) {
            const auto flyout = makeFlyoutLayout(layout, *flyoutTile_);
            for (std::size_t index = 0; index < flyout.count; ++index) {
                if (flyout.items[index].contains(pointer)) {
                    return {HitKind::FlyoutItem, kPieceGroups[*flyoutTile_].first + index};
                }
            }
            if (flyout.panel.contains(pointer)) {
                return {HitKind::FlyoutPanel, 0};
            }
        }
        if (unfold_ <= 0.0 || !animatedPanel(layout).contains(pointer)) {
            return {};
        }
        // Les tuiles ne réagissent que sur une barre ouverte dont le contenu est lisible.
        if (open_ && contentAlpha() >= 0.5) {
            for (std::size_t index = 0; index < kToolTileCount; ++index) {
                if (layout.tiles[index].contains(pointer)) {
                    return {HitKind::Tile, index};
                }
            }
        }
        return {HitKind::Panel, 0};
    }

    /**
     * @brief Produit la commande associée à un élément cliqué.
     * @param hit Élément pressé puis relâché sans glissement.
     * @param context État du jeu, pour n'autoriser la suppression qu'avec une sélection.
     * @param result Commandes de l'image, complétées sur place.
     * @return Aucun (void).
     */
    void trigger(const Hit &hit, const ToolbarContext &context, ToolbarActions &result) noexcept {
        if (hit.kind == HitKind::Button) {
            open_ = !open_;
            result.toggled = true;
            return;
        }
        if (hit.kind == HitKind::FlyoutItem) {
            // Choisir une variante referme le menu ; la tuile du groupe la montre désormais.
            result.piece = hit.tile;
            flyoutTile_.reset();
            return;
        }
        if (hit.kind != HitKind::Tile) {
            return;
        }
        switch (toolKind(hit.tile)) {
        case ToolKind::Piece:
            if (kPieceGroups[hit.tile].count < 2) {
                result.piece = kPieceGroups[hit.tile].first;
            } else if (flyoutTile_ == hit.tile) {
                // Recliquer referme le menu et repose la pièce tenue, comme une tuile simple : la
                // session relâche la pièce qu'on lui redemande.
                flyoutTile_.reset();
                if (context.activePiece && kPieceGroups[hit.tile].contains(*context.activePiece)) {
                    result.piece = context.activePiece;
                }
            } else {
                // Un clic prend aussitôt en main la variante montrée et déroule les autres.
                flyoutTile_ = hit.tile;
                flyoutShown_ = hit.tile;
                const auto shown = shownPiece(hit.tile, context.activePiece);
                if (context.activePiece != shown) {
                    result.piece = shown;
                }
            }
            break;
        case ToolKind::Rotate:
            result.rotate = true;
            break;
        case ToolKind::Delete:
            result.remove = context.deleteEnabled;
            break;
        case ToolKind::Copy:
            result.copy = context.copyEnabled;
            break;
        case ToolKind::Bridge:
            result.bridge = context.bridgeEnabled || context.bridgeExplains;
            break;
        case ToolKind::Car:
            result.car = true;
            break;
        case ToolKind::Paste:
            result.paste = toolEnabled(hit.tile, context);
            break;
        case ToolKind::Undo:
            result.undo = context.undoEnabled;
            break;
        case ToolKind::Redo:
            result.redo = context.redoEnabled;
            break;
        }
    }

    /**
     * @brief Met à jour le survol, sa minuterie et le fondu de l'info-bulle.
     * @param hovered Élément survolé, ou aucun pendant un geste capturé ailleurs.
     * @param dt Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateHover(const Hit &hovered, double dt) noexcept {
        const bool describable = hovered.kind == HitKind::Button || hovered.kind == HitKind::Tile ||
                                 hovered.kind == HitKind::FlyoutItem;
        if (!(hovered == hovered_)) {
            // Passer d'une tuile à sa voisine pendant qu'une bulle est visible l'enchaîne sans
            // nouvelle attente, comme dans les barres d'outils habituelles.
            const bool warm = tooltipAlpha_ > 0.5 && describable;
            hovered_ = hovered;
            hoverSeconds_ = warm ? theme::kTooltipDelay : 0.0;
            tooltipSuppressed_ = false;
        } else {
            hoverSeconds_ += dt;
        }
        const bool wanted =
            describable && !tooltipSuppressed_ && hoverSeconds_ >= theme::kTooltipDelay;
        if (wanted) {
            tooltipShown_ = hovered_;
        }
        tooltipAlpha_ =
            approachLinear(tooltipAlpha_, wanted ? 1.0 : 0.0, theme::kTooltipFadeSeconds, dt);
        if (tooltipAlpha_ <= 0.0 && !wanted) {
            tooltipShown_ = {};
        }
    }

    /**
     * @brief Fait avancer les ressorts du bouton et des tuiles ainsi que la respiration.
     * @param context État du jeu (tuile active, suppression disponible).
     * @param hit Élément actuellement sous le pointeur.
     * @param dt Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void animate(const ToolbarContext &context, const Hit &hit, double dt) noexcept {
        const bool buttonPressed =
            capturing_ && capture_.kind == HitKind::Button && hit == capture_;
        double buttonTarget = 1.0;
        if (buttonPressed) {
            buttonTarget = theme::kButtonPressScale;
        } else if (hovered_.kind == HitKind::Button) {
            buttonTarget = theme::kButtonHoverScale;
        }
        advanceSpring(button_, buttonTarget, theme::kSpringStiffness, theme::kSpringDamping, dt);
        for (std::size_t index = 0; index < kToolTileCount; ++index) {
            const Hit self{HitKind::Tile, index};
            const bool enabled = toolEnabled(index, context);
            double target = 1.0;
            if (capturing_ && capture_ == self && hit == self) {
                target = theme::kTilePressScale;
            } else if (hovered_ == self && enabled) {
                target = theme::kTileHoverScale;
            }
            advanceSpring(tiles_[index], target, theme::kSpringStiffness, theme::kSpringDamping,
                          dt);
        }
        const auto &group = kPieceGroups[flyoutShown_];
        for (std::size_t index = 0; index < kMaxFlyoutItems; ++index) {
            const Hit self{HitKind::FlyoutItem, group.first + index};
            double target = 1.0;
            if (capturing_ && capture_ == self && hit == self) {
                target = theme::kTilePressScale;
            } else if (hovered_ == self) {
                target = theme::kTileHoverScale;
            }
            advanceSpring(items_[index], target, theme::kSpringStiffness, theme::kSpringDamping,
                          dt);
        }
        breathSeconds_ = std::fmod(breathSeconds_ + dt, theme::kBreathPeriod);
    }

    /**
     * @brief Compose la vue en lecture seule de l'image.
     * @param layout Disposition dépliée de l'image.
     * @param context État du jeu affiché par la barre.
     * @return Aucun (void).
     */
    void buildView(const ToolbarLayout &layout, const ToolbarContext &context) noexcept {
        view_.layout = layout;
        view_.open = open_;
        view_.buttonScale = button_.value;
        view_.panel = animatedPanel(layout);
        view_.panelAlpha = std::clamp(unfold_ * 5.0, 0.0, 1.0);
        view_.contentAlpha = contentAlpha();
        const double breath =
            1.0 + theme::kBreathAmplitude *
                      std::sin(2.0 * std::numbers::pi * breathSeconds_ / theme::kBreathPeriod);
        for (std::size_t index = 0; index < kToolTileCount; ++index) {
            auto &tile = view_.tiles[index];
            const bool piece = toolKind(index) == ToolKind::Piece;
            const bool active = (piece && context.activePiece &&
                                 kPieceGroups[index].contains(*context.activePiece)) ||
                                (index == kPasteTile && context.pasteActive) ||
                                (index == kCarTile && context.carActive);
            tile.bounds = layout.tiles[index];
            tile.kind = toolKind(index);
            tile.hovered = hovered_ == Hit{HitKind::Tile, index};
            tile.active = active;
            tile.enabled = toolEnabled(index, context);
            tile.scale = tiles_[index].value * (active ? breath : 1.0);
            const double hoverAmount = (tiles_[index].value - 1.0) / (theme::kTileHoverScale - 1.0);
            tile.lift = theme::kTileLift * layout.scale * std::clamp(hoverAmount, 0.0, 1.5);
            tile.piece = piece ? shownPiece(index, context.activePiece) : 0;
            tile.group = piece && kPieceGroups[index].count > 1;
            tile.chevron = tile.group && index == flyoutShown_ ? easeOutBack(flyout_) : 0.0;
        }
        buildFlyoutView(layout, context, breath);
        buildTooltipView(layout, context);
    }

    /**
     * @brief Compose la vue du menu déroulant : panneau qui s'allonge, variantes en cascade.
     * @param layout Disposition dépliée de l'image.
     * @param context État du jeu (pièce choisie).
     * @param breath Facteur de respiration de la tuile active.
     * @return Aucun (void).
     */
    void buildFlyoutView(const ToolbarLayout &layout, const ToolbarContext &context,
                         double breath) noexcept {
        auto &flyout = view_.flyout;
        const auto rest = makeFlyoutLayout(layout, flyoutShown_);
        flyout.tile = flyoutShown_;
        flyout.count = flyout_ > 0.0 ? rest.count : 0;
        flyout.alpha = std::clamp(flyout_ * 4.0, 0.0, 1.0) * contentAlpha();
        flyout.panel = rest.panel;
        // Le panneau descend de la barre avec un léger dépassement, comme la barre elle-même.
        flyout.panel.height = rest.panel.height * std::max(0.0, easeOutBack(flyout_));
        for (std::size_t index = 0; index < kMaxFlyoutItems; ++index) {
            auto &item = flyout.items[index];
            if (index >= flyout.count) {
                item = {};
                continue;
            }
            const double progress = itemProgress(index, flyout.count);
            const double eased = easeOutBack(progress);
            const std::size_t piece = kPieceGroups[flyoutShown_].first + index;
            const bool active = context.activePiece == piece;
            item.bounds = rest.items[index];
            item.piece = piece;
            item.hovered = hovered_ == Hit{HitKind::FlyoutItem, piece};
            item.active = active;
            item.alpha = std::clamp(progress * 2.0, 0.0, 1.0);
            item.scale = (theme::kFlyoutStartScale + (1.0 - theme::kFlyoutStartScale) * eased) *
                         items_[index].value * (active ? breath : 1.0);
            const double hoverAmount = (items_[index].value - 1.0) / (theme::kTileHoverScale - 1.0);
            item.lift = theme::kTileLift * layout.scale * std::clamp(hoverAmount, 0.0, 1.5) +
                        (1.0 - eased) * theme::kFlyoutDrop * layout.scale;
        }
    }

    /**
     * @brief Compose l'info-bulle : sous une tuile de la barre, ou à droite d'une variante.
     * @param layout Disposition dépliée de l'image.
     * @param context État du jeu (pièce montrée par une tuile de groupe).
     * @return Aucun (void).
     */
    void buildTooltipView(const ToolbarLayout &layout, const ToolbarContext &context) noexcept {
        switch (tooltipShown_.kind) {
        case HitKind::Button:
            view_.tooltipTarget = TooltipTarget::Button;
            break;
        case HitKind::Tile:
            view_.tooltipTarget = TooltipTarget::Tile;
            break;
        case HitKind::FlyoutItem:
            view_.tooltipTarget = TooltipTarget::FlyoutItem;
            break;
        default:
            view_.tooltipTarget = TooltipTarget::None;
            break;
        }
        view_.tooltipTile = tooltipShown_.kind == HitKind::Tile ? tooltipShown_.tile : 0;
        view_.tooltipPiece = 0;
        if (tooltipShown_.kind == HitKind::FlyoutItem) {
            view_.tooltipPiece = tooltipShown_.tile;
        } else if (tooltipShown_.kind == HitKind::Tile && tooltipShown_.tile < kPieceTileCount) {
            view_.tooltipPiece = shownPiece(tooltipShown_.tile, context.activePiece);
        }
        view_.tooltipAlpha = view_.tooltipTarget == TooltipTarget::None ? 0.0 : tooltipAlpha_;
        view_.tooltipBeside = view_.tooltipTarget == TooltipTarget::FlyoutItem;
        const double slide = (1.0 - view_.tooltipAlpha) * theme::kTooltipSlide * layout.scale;
        if (view_.tooltipBeside) {
            // Bulle à droite de la variante, pointe vers la gauche, centrée sur sa hauteur.
            const auto rest = makeFlyoutLayout(layout, flyoutShown_);
            const std::size_t index = tooltipShown_.tile - kPieceGroups[flyoutShown_].first;
            const Rect &item = rest.items[std::min(index, kMaxFlyoutItems - 1)];
            view_.tooltipAnchor = {rest.panel.x + rest.panel.width +
                                       theme::kTooltipGap * layout.scale,
                                   item.center().y};
            view_.tooltipOffset = slide;
            return;
        }
        const double anchorX = tooltipShown_.kind == HitKind::Tile
                                   ? layout.tiles[tooltipShown_.tile].center().x
                                   : layout.buttonCenter.x;
        view_.tooltipAnchor = {anchorX, layout.panel.y + layout.panel.height +
                                            theme::kTooltipGap * layout.scale};
        view_.tooltipOffset = slide;
    }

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
