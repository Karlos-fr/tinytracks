/**
 * @file toolbar_test.cpp
 * @brief Recette sans GPU de la barre d'outils : disposition, capture, actions, bulles, ressorts ;
 *        et de la colonne des boutons de caméra (N8).
 */
#include "platform/common/input.hpp"
#include "ui/camera_bar.hpp"
#include "ui/theme.hpp"
#include "ui/toolbar.hpp"
#include "ui/tween.hpp"

#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

/**
 * @brief Vérifie une condition même en configuration Release.
 * @param condition Condition attendue.
 * @param message Diagnostic technique si elle est fausse.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Compare deux réels avec une tolérance absolue.
 * @param actual Valeur obtenue.
 * @param expected Valeur attendue.
 * @param tolerance Écart maximal admis.
 * @return Vrai si l'écart est dans la tolérance.
 */
bool near(double actual, double expected, double tolerance = 1e-9) {
    return std::abs(actual - expected) <= tolerance;
}

/**
 * @brief Viewport de référence à l'échelle 1 : 600 pixels de haut, et assez large pour les dix-sept
 *        tuiles (1 232 pixels) ; la fenêtre native de 960 pixels réduit la barre d'environ 22 %.
 */
constexpr tinytracks::core::Viewport kViewport{1400.0, 600.0};

/** @brief Banc d'essai pilotant la barre avec des entrées brutes, comme la session. */
class Bench {
public:
    /** @brief Contrôleur testé. */
    tinytracks::ui::ToolbarController toolbar;
    /** @brief Contexte de jeu transmis à chaque image. */
    tinytracks::ui::ToolbarContext context;
    /** @brief Entrées brutes courantes (pointeur et bouton principal). */
    tinytracks::platform::RawInput raw;

    /**
     * @brief Exécute une image avec les entrées courantes.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Actions produites par la barre.
     */
    tinytracks::ui::ToolbarActions step(double seconds = 1.0 / 60.0) {
        return toolbar.update(context, mapper_.map(raw), kViewport, seconds);
    }

    /**
     * @brief Laisse s'écouler du temps sans changer les entrées.
     * @param seconds Durée totale, découpée en images de 1/60 s.
     * @return Aucun (void).
     */
    void wait(double seconds) {
        for (double elapsed = 0.0; elapsed < seconds - 1e-9; elapsed += 1.0 / 60.0) {
            static_cast<void>(step());
        }
    }

    /**
     * @brief Place le pointeur sans appuyer.
     * @param point Position écran en pixels logiques.
     * @return Actions de l'image de déplacement.
     */
    tinytracks::ui::ToolbarActions hover(tinytracks::core::Vec2 point) {
        raw.pointer = point;
        return step();
    }

    /**
     * @brief Clique sur un point : déplacement, appui puis relâchement.
     * @param point Position écran en pixels logiques.
     * @return Actions de l'image de relâchement.
     */
    tinytracks::ui::ToolbarActions click(tinytracks::core::Vec2 point) {
        static_cast<void>(hover(point));
        raw.primaryDown = true;
        static_cast<void>(step());
        raw.primaryDown = false;
        return step();
    }

    /**
     * @brief Ouvre la barre par le bouton rond et attend la fin du dépliement.
     * @param none Aucun paramètre.
     * @return Actions de l'image de relâchement du clic.
     */
    tinytracks::ui::ToolbarActions open() {
        const auto actions = click(toolbar.view().layout.buttonCenter);
        wait(0.4);
        return actions;
    }

private:
    /** @brief Normalisation des gestes partagée avec la session. */
    tinytracks::platform::InputMapper mapper_;
};

/**
 * @brief Vérifie la disposition selon le viewport : échelle, positions et bornes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkLayout() {
    using tinytracks::ui::makeToolbarLayout;
    namespace theme = tinytracks::ui::theme;
    const auto base = makeToolbarLayout(kViewport);
    require(base.visible && near(base.scale, 1.0), "reference scale at 600 px");
    require(near(base.buttonCenter.x, 47.0) && near(base.buttonCenter.y, 47.0) &&
                near(base.buttonRadius, theme::kButtonDiameter * 0.5),
            "round button in the top-left corner");
    require(near(base.panel.x, theme::kMargin) && near(base.panel.height, 74.0) &&
                near(base.collapsedWidth, base.panel.height),
            "pill panel concentric with the button");
    require(near(base.tiles[0].x, 84.0) && near(base.tiles[0].width, theme::kTileSize) &&
                near(base.tiles[1].x - base.tiles[0].x, theme::kTileSize + theme::kTileGap),
            "square tiles spaced by the theme gap");
    require(base.separator.x > base.tiles[tinytracks::ui::kPieceTileCount - 1].x +
                                   base.tiles[tinytracks::ui::kPieceTileCount - 1].width &&
                base.tiles[tinytracks::ui::kRotateTile].x > base.separator.x + base.separator.width,
            "separator between pieces and commands");
    using tinytracks::ui::kCopyTile;
    using tinytracks::ui::kDeleteTile;
    using tinytracks::ui::kPasteTile;
    using tinytracks::ui::kRedoTile;
    using tinytracks::ui::kRotateTile;
    using tinytracks::ui::kUndoTile;
    require(near(base.tiles[kDeleteTile].x - base.tiles[kRotateTile].x,
                 theme::kTileSize + theme::kTileGap),
            "delete right after rotate");
    require(base.clipboardSeparator.x > base.tiles[kDeleteTile].x + base.tiles[kDeleteTile].width &&
                base.tiles[kCopyTile].x >
                    base.clipboardSeparator.x + base.clipboardSeparator.width &&
                near(base.clipboardSeparator.height, base.separator.height),
            "second separator between edit commands and clipboard");
    require(near(base.tiles[kPasteTile].x - base.tiles[kCopyTile].x,
                 theme::kTileSize + theme::kTileGap),
            "paste right after copy");
    require(
        base.panel.x + base.panel.width <= kViewport.width &&
            base.tiles[kRedoTile].x + base.tiles[kRedoTile].width <
                base.panel.x + base.panel.width &&
            near(base.panel.x + base.panel.width,
                 base.tiles[kRedoTile].x + base.tiles[kRedoTile].width + theme::kPanelEndPadding) &&
            near(base.tiles[kUndoTile].x - base.tiles[kPasteTile].x,
                 theme::kTileSize + theme::kTileGap) &&
            near(base.tiles[kRedoTile].x - base.tiles[kUndoTile].x,
                 theme::kTileSize + theme::kTileGap),
        "panel contains every tile, undo and redo last");
    require(tinytracks::ui::toolKind(kRotateTile) == tinytracks::ui::ToolKind::Rotate &&
                tinytracks::ui::toolKind(kDeleteTile) == tinytracks::ui::ToolKind::Delete &&
                tinytracks::ui::toolKind(kCopyTile) == tinytracks::ui::ToolKind::Copy &&
                tinytracks::ui::toolKind(kPasteTile) == tinytracks::ui::ToolKind::Paste,
            "tile kinds in bar order");
    // Assez large pour la barre à l'échelle maximale (N4.5 : dix-neuf tuiles, environ 1 380 × 1,6
    // = 2 210).
    const auto tall = makeToolbarLayout({2400.0, 1200.0});
    require(near(tall.scale, theme::kMaxScale), "scale bounded on tall windows");
    // Fenêtre basse, assez large pour les dix-neuf tuiles à l'échelle minimale (environ
    // 1 380 × 0,75 = 1 035).
    const auto small = makeToolbarLayout({1100.0, 400.0});
    require(near(small.scale, theme::kMinScale), "scale bounded on short windows");
    // Étroite, mais assez large pour l'échelle la plus petite (environ 1 380 × 0,32 = 442).
    const auto narrow = makeToolbarLayout({470.0, 600.0});
    require(narrow.visible && narrow.scale < 1.0 &&
                narrow.panel.x + narrow.panel.width <= 470.0 + 1e-9,
            "narrow window shrinks the bar to fit");
    // Juste assez large à l'échelle 1 : la barre de quatorze tuiles tient au pixel près.
    const auto snug = makeToolbarLayout({base.panel.x + base.panel.width + theme::kMargin, 600.0});
    require(near(snug.scale, 1.0, 1e-9), "fourteen tiles fit exactly in their needed width");
    const auto tight =
        makeToolbarLayout({base.panel.x + base.panel.width + theme::kMargin - 50.0, 600.0});
    require(tight.scale < 1.0 && tight.panel.x + tight.panel.width <=
                                     base.panel.x + base.panel.width + theme::kMargin - 50.0 + 1e-9,
            "slightly narrower window shrinks the wider bar");
    require(!makeToolbarLayout({100.0, 60.0}).visible, "tiny surface hides the interface");
    require(!makeToolbarLayout({std::numeric_limits<double>::quiet_NaN(), 600.0}).visible,
            "invalid viewport hides the interface");
}

/**
 * @brief Vérifie l'ouverture animée, le dépassement easeOutBack et la fermeture.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkOpenClose() {
    Bench bench;
    static_cast<void>(bench.step());
    const auto layout = bench.toolbar.view().layout;
    require(!bench.toolbar.isOpen() && bench.toolbar.view().panelAlpha == 0.0,
            "toolbar starts folded");
    const auto toggled = bench.click(layout.buttonCenter);
    require(toggled.toggled && toggled.consumed && bench.toolbar.isOpen(), "button opens");
    double widest = 0.0;
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(bench.step());
        widest = std::max(widest, bench.toolbar.view().panel.width);
    }
    const auto &view = bench.toolbar.view();
    require(widest > layout.panel.width + 1.0, "unfold overshoots like easeOutBack");
    require(near(view.panel.width, layout.panel.width, 1e-6) && near(view.contentAlpha, 1.0) &&
                near(view.panelAlpha, 1.0),
            "unfold completes within its duration");
    require(bench.click(layout.buttonCenter).toggled && !bench.toolbar.isOpen(), "button closes");
    bench.wait(0.1);
    require(bench.toolbar.view().panelAlpha > 0.0 && bench.toolbar.view().contentAlpha < 1.0,
            "fold is animated");
    bench.wait(0.3);
    require(bench.toolbar.view().panelAlpha == 0.0 && bench.toolbar.view().contentAlpha == 0.0,
            "fold completes");
}

/**
 * @brief Vérifie la capture du pointeur et les actions des tuiles.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCaptureAndActions() {
    using namespace tinytracks::ui;
    Bench bench;
    static_cast<void>(bench.step());
    const auto layout = bench.toolbar.view().layout;
    require(!bench.hover({500.0, 400.0}).consumed, "world pointer is not captured");
    require(bench.hover(layout.buttonCenter).consumed, "button hover is captured");
    const auto closedTile = bench.click(layout.tiles[2].center());
    require(!closedTile.consumed && !closedTile.piece, "folded bar ignores its tiles");
    static_cast<void>(bench.open());
    // La tuile 4 porte le croisement, pièce 39 de la palette après les trente aiguillages.
    const auto picked = bench.click(layout.tiles[4].center());
    require(picked.consumed && picked.piece == 39U, "tile picks its piece");
    require(bench.click(layout.tiles[kRotateTile].center()).rotate, "rotate tile");
    const auto between = bench.click({layout.tiles[0].x - 4.0, layout.buttonCenter.y + 20.0});
    require(between.consumed && !between.piece && !between.rotate, "panel background is inert");
    // Un appui sur une tuile glissé jusqu'au monde reste capturé et n'active rien.
    static_cast<void>(bench.hover(layout.tiles[1].center()));
    bench.raw.primaryDown = true;
    static_cast<void>(bench.step());
    require(bench.hover({600.0, 400.0}).consumed, "captured drag stays on the interface");
    bench.raw.primaryDown = false;
    const auto dropped = bench.step();
    require(dropped.consumed && !dropped.piece, "drag-off cancels the tile");
    require(!bench.step().consumed, "capture ends with the gesture");
    // Échap libère une capture en cours.
    static_cast<void>(bench.hover(layout.tiles[0].center()));
    bench.raw.primaryDown = true;
    static_cast<void>(bench.step());
    bench.raw.cancel = true;
    bench.raw.pointer = {600.0, 400.0};
    require(bench.step().consumed, "cancel consumes the released capture");
    bench.raw.cancel = false;
    require(!bench.step().consumed, "cancel releases the capture");
    bench.raw.primaryDown = false;
    static_cast<void>(bench.step());
}

/**
 * @brief Vérifie que Supprimer n'agit et ne réagit qu'avec une sélection.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkDelete() {
    using namespace tinytracks::ui;
    Bench bench;
    static_cast<void>(bench.step());
    static_cast<void>(bench.open());
    const auto target = bench.toolbar.view().layout.tiles[kDeleteTile].center();
    require(!bench.toolbar.view().tiles[kDeleteTile].enabled, "delete greyed without selection");
    require(!bench.click(target).remove, "delete inert without selection");
    bench.wait(0.5);
    require(near(bench.toolbar.view().tiles[kDeleteTile].scale, 1.0, 1e-3),
            "disabled delete does not bounce");
    bench.context.deleteEnabled = true;
    static_cast<void>(bench.step());
    require(bench.toolbar.view().tiles[kDeleteTile].enabled, "delete enabled with selection");
    require(bench.click(target).remove, "delete removes the selection");
}

/**
 * @brief Vérifie Copier et Coller : activation selon la sélection et le presse-papiers, tuile
 *        Coller active pendant un collage, actions émises.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkClipboardTiles() {
    using namespace tinytracks::ui;
    Bench bench;
    static_cast<void>(bench.step());
    static_cast<void>(bench.open());
    const auto layout = bench.toolbar.view().layout;
    const auto &tiles = bench.toolbar.view().tiles;
    require(tiles[kCopyTile].kind == ToolKind::Copy && tiles[kPasteTile].kind == ToolKind::Paste,
            "clipboard tiles present");
    require(!tiles[kCopyTile].enabled && !tiles[kPasteTile].enabled,
            "copy and paste greyed without selection or clipboard");
    const auto idleCopy = bench.click(layout.tiles[kCopyTile].center());
    const auto idlePaste = bench.click(layout.tiles[kPasteTile].center());
    require(idleCopy.consumed && !idleCopy.copy && idlePaste.consumed && !idlePaste.paste,
            "disabled clipboard tiles are inert");
    bench.wait(0.5);
    require(near(tiles[kCopyTile].scale, 1.0, 1e-3) && near(tiles[kPasteTile].scale, 1.0, 1e-3),
            "disabled clipboard tiles do not bounce");

    bench.context.copyEnabled = true;
    static_cast<void>(bench.step());
    require(tiles[kCopyTile].enabled && !tiles[kPasteTile].enabled, "copy enabled by a selection");
    require(bench.click(layout.tiles[kCopyTile].center()).copy, "copy tile copies");
    bench.context.pasteEnabled = true;
    static_cast<void>(bench.step());
    require(tiles[kPasteTile].enabled && !tiles[kPasteTile].active, "paste enabled by a clipboard");
    require(bench.click(layout.tiles[kPasteTile].center()).paste, "paste tile pastes");
    bench.context.pasteActive = true;
    static_cast<void>(bench.step());
    require(tiles[kPasteTile].active && !tiles[kCopyTile].active,
            "paste tile active while pasting");
    require(bench.click(layout.tiles[kPasteTile].center()).paste,
            "clicking paste again asks to drop the ghost");
    // Un collage en cours reste reposable même si le presse-papiers était vidé entre-temps.
    bench.context.pasteEnabled = false;
    static_cast<void>(bench.step());
    require(tiles[kPasteTile].enabled, "active paste tile stays enabled");
}

/**
 * @brief Vérifie le délai, le fondu, le glissement et l'enchaînement des info-bulles.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkTooltip() {
    using namespace tinytracks::ui;
    namespace theme = tinytracks::ui::theme;
    Bench bench;
    static_cast<void>(bench.step());
    static_cast<void>(bench.open());
    const auto layout = bench.toolbar.view().layout;
    static_cast<void>(bench.hover(layout.tiles[0].center()));
    bench.wait(0.25);
    require(bench.toolbar.view().tooltipAlpha == 0.0, "no tooltip before the delay");
    bench.wait(0.15);
    const auto &view = bench.toolbar.view();
    require(view.tooltipTarget == TooltipTarget::Tile && view.tooltipTile == 0 &&
                view.tooltipAlpha > 0.0,
            "tooltip appears after the delay");
    bench.wait(0.3);
    require(near(view.tooltipAlpha, 1.0) && near(view.tooltipOffset, 0.0) &&
                near(view.tooltipAnchor.x, layout.tiles[0].center().x) &&
                view.tooltipAnchor.y > layout.panel.y + layout.panel.height,
            "tooltip settles under its tile");
    static_cast<void>(bench.hover(layout.tiles[kRotateTile].center()));
    require(view.tooltipTarget == TooltipTarget::Tile && view.tooltipTile == kRotateTile,
            "visible tooltip follows the pointer without a new delay");
    static_cast<void>(bench.hover({600.0, 400.0}));
    require(view.tooltipAlpha > 0.0 && view.tooltipAlpha < 1.0 && view.tooltipTile == kRotateTile &&
                view.tooltipOffset > 0.0,
            "tooltip fades and slides out");
    bench.wait(theme::kTooltipFadeSeconds + 0.05);
    require(view.tooltipAlpha == 0.0 && view.tooltipTarget == TooltipTarget::None,
            "tooltip disappears");
    static_cast<void>(bench.click(layout.tiles[1].center()));
    bench.wait(1.0);
    require(view.tooltipAlpha == 0.0, "a click hides the tooltip until the pointer leaves");
    static_cast<void>(bench.hover(layout.buttonCenter));
    bench.wait(0.5);
    require(view.tooltipTarget == TooltipTarget::Button, "round button has its tooltip");
}

/**
 * @brief Vérifie les utilitaires d'animation et les ressorts des widgets.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkAnimations() {
    using namespace tinytracks::ui;
    namespace theme = tinytracks::ui::theme;
    require(near(easeOutBack(0.0), 0.0) && near(easeOutBack(1.0), 1.0) && easeOutBack(0.7) > 1.0 &&
                near(easeOutBack(2.0), 1.0),
            "easeOutBack bounds and overshoot");
    require(near(approachLinear(0.0, 1.0, 0.5, 0.05), 0.1) &&
                near(approachLinear(0.95, 1.0, 0.5, 0.05), 1.0) &&
                near(approachLinear(0.05, 0.0, 0.5, 0.05), 0.0),
            "linear fade never overshoots");
    require(near(approachLinear(0.0, 1.0, 0.5, 10.0), kMaxAnimationStep / 0.5),
            "long frames do not jump to the end of a fade");
    SpringState spring{};
    double peak = 0.0;
    for (int frame = 0; frame < 120; ++frame) {
        advanceSpring(spring, 1.0, theme::kSpringStiffness, theme::kSpringDamping, 1.0 / 60.0);
        peak = std::max(peak, spring.value);
    }
    require(peak > 1.01 && isSpringSettled(spring, 1.0, 1e-3), "spring bounces then settles");
    advanceSpring(spring, 5.0, theme::kSpringStiffness, theme::kSpringDamping, 1000.0);
    require(std::isfinite(spring.value) && spring.value < 5.0, "long frames are clamped");
    const SpringState before = spring;
    advanceSpring(spring, std::numeric_limits<double>::quiet_NaN(), 1.0, 1.0, 1.0);
    require(spring.value == before.value, "invalid target ignored");

    Bench bench;
    static_cast<void>(bench.step());
    static_cast<void>(bench.open());
    const auto layout = bench.toolbar.view().layout;
    static_cast<void>(bench.hover(layout.buttonCenter));
    bench.wait(1.0);
    require(near(bench.toolbar.view().buttonScale, theme::kButtonHoverScale, 1e-3),
            "button grows on hover");
    bench.raw.primaryDown = true;
    bench.wait(1.0);
    require(near(bench.toolbar.view().buttonScale, theme::kButtonPressScale, 1e-3),
            "button shrinks while pressed");
    bench.raw.primaryDown = false;
    double peak2 = 0.0;
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(bench.step());
        peak2 = std::max(peak2, bench.toolbar.view().buttonScale);
    }
    require(peak2 > theme::kButtonHoverScale, "button pops back with a bounce");
    static_cast<void>(bench.click(layout.buttonCenter));
    bench.wait(0.5);
    static_cast<void>(bench.hover(layout.tiles[2].center()));
    bench.wait(1.0);
    const auto &tile = bench.toolbar.view().tiles[2];
    require(near(tile.scale, theme::kTileHoverScale, 1e-3) &&
                near(tile.lift, theme::kTileLift, 1e-2) && tile.hovered,
            "hovered tile grows and rises");
    static_cast<void>(bench.hover({600.0, 400.0}));
    bench.wait(1.0);
    require(near(tile.scale, 1.0, 1e-3) && near(tile.lift, 0.0, 1e-2) && !tile.hovered,
            "tile returns to rest");
    // Pièce 39 de la palette : croisement, sur la tuile 4.
    bench.context.activePiece = 39;
    double smallest = 2.0;
    double largest = 0.0;
    for (int frame = 0; frame < 200; ++frame) {
        static_cast<void>(bench.step());
        smallest = std::min(smallest, bench.toolbar.view().tiles[4].scale);
        largest = std::max(largest, bench.toolbar.view().tiles[4].scale);
    }
    require(bench.toolbar.view().tiles[4].active && !bench.toolbar.view().tiles[3].active,
            "active piece is marked");
    require(largest - smallest > 0.03 && largest <= 1.0 + theme::kBreathAmplitude + 1e-6 &&
                smallest >= 1.0 - theme::kBreathAmplitude - 1e-6,
            "active tile breathes gently");
}

/**
 * @brief Vérifie le menu déroulant des courbes : ouverture en cascade, choix d'une variante,
 *        info-bulle à droite, mémoire de la dernière courbe et fermetures.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkFlyout() {
    using namespace tinytracks::ui;
    namespace theme = tinytracks::ui::theme;
    // Palette : courbes R32 (2) à R120 (8) par rayon croissant, puis les trente aiguillages
    // (9 à 38) : simple gauche R32 (9), R40 montré par défaut (10).
    constexpr std::size_t kR32 = 2;
    constexpr std::size_t kR40 = 3;
    constexpr std::size_t kR56 = 4;
    constexpr std::size_t kR120 = 8;
    constexpr std::size_t kLeftTurnout = 10;
    require(makeFlyoutLayout(makeToolbarLayout(kViewport), 0).count == 0 &&
                pieceTileOf(kR32) == 2U && pieceTileOf(kR120) == 2U &&
                pieceTileOf(kLeftTurnout) == 3U && pieceTileOf(38) == 3U && pieceTileOf(39) == 4U &&
                !pieceTileOf(kPaletteSize),
            "curves and turnouts are groups");
    // Fenêtre des aiguillages : cinq colonnes (7, 7, 5, 5 et 6 variantes) vers la droite.
    const auto grid = makeFlyoutLayout(makeToolbarLayout(kViewport), 3);
    require(grid.count == 30 && near(grid.items[7].y, grid.items[0].y) &&
                grid.items[7].x > grid.items[0].x + grid.items[0].width &&
                near(grid.items[14].y, grid.items[0].y) &&
                near(grid.items[24].y, grid.items[0].y) && grid.items[29].x > grid.items[19].x &&
                grid.items[6].y > grid.items[5].y &&
                grid.panel.x + grid.panel.width <= kViewport.width &&
                grid.panel.y + grid.panel.height <= kViewport.height &&
                grid.panel.x + grid.panel.width > grid.items[29].x + grid.items[29].width,
            "turnout grid by type, radius and side fits the window");
    // Pièces complexes N6 (N6.10) : tuile 9, trente variantes (63 à 92) en cinq colonnes (7, 6,
    // 6, 6 et 5), fenêtre qui tient dans la fenêtre du jeu.
    const auto network = makeFlyoutLayout(makeToolbarLayout(kViewport), 9);
    require(pieceTileOf(63) == 9U && pieceTileOf(92) == 9U && pieceTileOf(93) == 10U &&
                network.count == 30 && near(network.items[7].y, network.items[0].y) &&
                near(network.items[25].y, network.items[0].y) &&
                network.items[25].x > network.items[19].x &&
                network.panel.x + network.panel.width <= kViewport.width &&
                network.panel.y + network.panel.height <= kViewport.height,
            "network pieces grid fits the window");
    Bench bench;
    static_cast<void>(bench.step());
    static_cast<void>(bench.open());
    const auto layout = bench.toolbar.view().layout;
    const auto &view = bench.toolbar.view();
    require(view.tiles[2].group && view.tiles[2].piece == kR40 && !view.tiles[1].group &&
                view.tiles[3].piece == kLeftTurnout && !bench.toolbar.openFlyout(),
            "curve tile shows the standard R40 first, closed");

    // Un clic prend la courbe montrée en main et déroule la colonne des sept rayons.
    const auto opened = bench.click(layout.tiles[2].center());
    require(opened.consumed && opened.piece == kR40 && bench.toolbar.openFlyout() == 2U,
            "group tile picks its shown curve and opens the flyout");
    bench.context.activePiece = kR40;
    static_cast<void>(bench.step(0.1));
    require(view.flyout.count == 7 && view.flyout.items[0].alpha > view.flyout.items[6].alpha,
            "variants appear in cascade");
    bench.wait(0.5);
    const auto rest = makeFlyoutLayout(layout, 2);
    require(near(view.flyout.alpha, 1.0) && near(view.flyout.panel.height, rest.panel.height) &&
                rest.panel.y > layout.panel.y + layout.panel.height &&
                rest.items[1].y > rest.items[0].y + rest.items[0].height &&
                near(rest.items[0].x, layout.tiles[2].x) &&
                rest.panel.y + rest.panel.height <= kViewport.height,
            "flyout column hangs under its tile and fits the window");
    require(near(view.flyout.items[6].scale, 1.0, 1e-3) &&
                near(view.flyout.items[6].lift, 0.0, 1e-2) && view.flyout.items[1].active &&
                view.flyout.items[0].piece == kR32 && view.flyout.items[2].piece == kR56 &&
                view.flyout.items[6].piece == kR120 && view.tiles[2].chevron > 0.9,
            "variants settle by radius, R40 marked, chevron turned");

    // Info-bulle de la variante R56, à droite de la colonne.
    static_cast<void>(bench.hover(rest.items[2].center()));
    bench.wait(0.7);
    require(view.tooltipTarget == TooltipTarget::FlyoutItem && view.tooltipPiece == kR56 &&
                view.tooltipBeside && view.tooltipAnchor.x > rest.panel.x + rest.panel.width &&
                near(view.tooltipAnchor.y, rest.items[2].center().y) &&
                view.flyout.items[2].hovered,
            "variant tooltip beside the column");

    // Choisir R56 referme le menu ; la tuile du groupe montre désormais R56.
    const auto chosen = bench.click(rest.items[2].center());
    require(chosen.consumed && chosen.piece == kR56 && !bench.toolbar.openFlyout(),
            "variant picks its curve and closes the flyout");
    bench.context.activePiece = kR56;
    bench.wait(0.5);
    require(view.tiles[2].piece == kR56 && view.tiles[2].active && view.flyout.count == 0,
            "group tile now shows the chosen curve");

    // Rouvrir garde la courbe tenue ; un clic sur le monde referme sans rien poser.
    const auto reopened = bench.click(layout.tiles[2].center());
    require(!reopened.piece && bench.toolbar.openFlyout() == 2U, "reopening keeps the held curve");
    bench.wait(0.5);
    const auto away = bench.click({600.0, 400.0});
    require(away.consumed && !bench.toolbar.openFlyout(), "a click on the world only dismisses");
    require(!bench.click({600.0, 400.0}).consumed, "the next world click goes to the world");

    // Recliquer la tuile d'un menu ouvert le referme et redemande la pièce tenue (relâchement).
    static_cast<void>(bench.click(layout.tiles[2].center()));
    bench.wait(0.5);
    const auto released = bench.click(layout.tiles[2].center());
    require(released.piece == kR56 && !bench.toolbar.openFlyout(),
            "clicking the open group tile closes it and releases the curve");
    bench.context.activePiece.reset();
    static_cast<void>(bench.step());
    require(view.tiles[2].piece == kR56 && !view.tiles[2].active,
            "the group remembers its last curve");

    // Une autre tuile ferme le menu et agit ; replier la barre le ferme aussi.
    static_cast<void>(bench.click(layout.tiles[2].center()));
    bench.wait(0.5);
    const auto other = bench.click(layout.tiles[0].center());
    require(other.piece == 0U && !bench.toolbar.openFlyout(), "another tile closes the flyout");
    static_cast<void>(bench.click(layout.tiles[2].center()));
    static_cast<void>(bench.click(layout.buttonCenter));
    bench.wait(theme::kFlyoutSeconds + 0.1);
    require(!bench.toolbar.openFlyout() && view.flyout.alpha == 0.0,
            "folding the bar closes the flyout");
}

/**
 * @brief Exécute une image de la colonne de caméra avec un pointeur et un état du bouton.
 * @param bar Colonne testée.
 * @param context Disponibilité et effacement des boutons.
 * @param pointer Position du pointeur, en pixels logiques.
 * @param pressed Vrai à l'image de l'appui.
 * @param down Vrai tant que le bouton est enfoncé.
 * @param released Vrai à l'image du relâchement.
 * @param seconds Durée de l'image, en secondes.
 * @return Commandes de la colonne.
 */
tinytracks::ui::CameraBarActions cameraFrame(tinytracks::ui::CameraBarController &bar,
                                             const tinytracks::ui::CameraBarContext &context,
                                             tinytracks::core::Vec2 pointer, bool pressed,
                                             bool down, bool released,
                                             double seconds = 1.0 / 60.0) {
    tinytracks::platform::InputActions input{};
    input.pointer = pointer;
    input.pressed = pressed;
    input.down = down;
    input.released = released;
    return bar.update(context, input, kViewport, seconds);
}

/**
 * @brief Vérifie les colonnes de caméra (N8) : place au bord droit entre la barre d'outils et le
 *        compteur, clic, capture, geste venu d'ailleurs, bouton grisé, appui long des points de
 *        vue, marque, effacement et info-bulle.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCameraBar() {
    using namespace tinytracks::ui;
    for (const tinytracks::core::Viewport viewport :
         {kViewport, tinytracks::core::Viewport{800.0, 600.0},
          tinytracks::core::Viewport{1280.0, 720.0}, tinytracks::core::Viewport{400.0, 300.0}}) {
        const auto layout = makeCameraBarLayout(viewport);
        const auto toolbar = makeToolbarLayout(viewport);
        const auto speedometer = makeSpeedometerLayout(viewport);
        require(layout.visible && layout.panel.x + layout.panel.width < viewport.width &&
                    layout.viewsPanel.x + layout.viewsPanel.width < layout.panel.x,
                "camera column on the right, views column on its left");
        for (const auto &panel : {layout.panel, layout.viewsPanel}) {
            require(panel.y >= toolbar.panel.y + toolbar.panel.height &&
                        panel.y + panel.height <= speedometer.bounds.y,
                    "camera columns between toolbar and speedometer");
        }
        for (std::size_t index = 0; index < kCameraButtonCount; ++index) {
            const auto &button = layout.buttons[index];
            const auto &panel =
                cameraViewSlot(static_cast<CameraButton>(index)) ? layout.viewsPanel : layout.panel;
            require(button.x >= panel.x && button.x + button.width <= panel.x + panel.width &&
                        button.y >= panel.y && button.y + button.height <= panel.y + panel.height,
                    "camera buttons inside their panel");
        }
    }
    require(!makeCameraBarLayout({100.0, 60.0}).visible &&
                !makeCameraBarLayout({std::numeric_limits<double>::quiet_NaN(), 600.0}).visible,
            "no camera column on a tiny or invalid surface");
    CameraBarController bar;
    CameraBarContext context{};
    const auto overview =
        makeCameraBarLayout(kViewport).buttons[cameraButtonIndex(CameraButton::Overview)].center();
    require(cameraFrame(bar, context, overview, false, false, false).consumed,
            "hovering the column keeps the world from the pointer");
    require(cameraFrame(bar, context, overview, true, true, false).consumed, "press captured");
    const auto click = cameraFrame(bar, context, overview, false, false, true);
    require(click.consumed && click.clicked == CameraButton::Overview, "overview button clicked");
    // Appui sur le bouton puis relâchement ailleurs : aucune commande.
    static_cast<void>(cameraFrame(bar, context, overview, true, true, false));
    require(cameraFrame(bar, context, {200.0, 300.0}, false, true, false).consumed,
            "captured gesture keeps the pointer");
    require(!cameraFrame(bar, context, {200.0, 300.0}, false, false, true).clicked,
            "release elsewhere does not click");
    // Geste commencé dans le monde qui traverse la colonne : il n'est pas capté.
    static_cast<void>(cameraFrame(bar, context, {200.0, 300.0}, true, true, false));
    require(!cameraFrame(bar, context, overview, false, true, false).consumed,
            "world drag crosses the column");
    const auto crossed = cameraFrame(bar, context, overview, false, false, true);
    require(!crossed.consumed && !crossed.clicked, "world drag released over the column");
    context.enabled[cameraButtonIndex(CameraButton::Overview)] = false;
    static_cast<void>(cameraFrame(bar, context, overview, true, true, false));
    require(!cameraFrame(bar, context, overview, false, false, true).clicked &&
                !bar.view().buttons[0].enabled,
            "disabled button does not click");
    context.enabled = allCameraButtons();
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(cameraFrame(bar, context, overview, false, false, false));
    }
    require(bar.view().tooltip == CameraButton::Overview && near(bar.view().tooltipAlpha, 1.0) &&
                near(bar.view().alpha, 1.0),
            "tooltip after the hover delay");
    // Points de vue (N8.5) : clic court pour revenir, appui long pour enregistrer, sans clic.
    require(cameraViewSlot(CameraButton::View1) == 1 && cameraViewSlot(CameraButton::View4) == 4 &&
                !cameraViewSlot(CameraButton::Chase),
            "view slots of the buttons");
    const auto second =
        makeCameraBarLayout(kViewport).buttons[cameraButtonIndex(CameraButton::View2)].center();
    static_cast<void>(cameraFrame(bar, context, second, true, true, false));
    require(cameraFrame(bar, context, second, false, false, true).clicked == CameraButton::View2,
            "short press on a view recalls it");
    static_cast<void>(cameraFrame(bar, context, second, true, true, false, 0.0));
    int heldCount = 0;
    for (int frame = 0; frame < 60; ++frame) {
        const auto held = cameraFrame(bar, context, second, false, true, false, 0.02);
        heldCount += held.held == CameraButton::View2 ? 1 : 0;
        require(!held.clicked, "holding does not click");
    }
    require(heldCount == 1, "long press saves once");
    require(!cameraFrame(bar, context, second, false, false, true).clicked,
            "release after a long press does not recall");
    context.marked[cameraButtonIndex(CameraButton::View2)] = true;
    static_cast<void>(cameraFrame(bar, context, {200.0, 300.0}, false, false, false));
    require(bar.view().buttons[cameraButtonIndex(CameraButton::View2)].marked &&
                !bar.view().buttons[cameraButtonIndex(CameraButton::View1)].marked,
            "saved view is marked");
    context.marked = {};
    context.hidden = true;
    for (int frame = 0; frame < 20; ++frame) {
        require(!cameraFrame(bar, context, overview, frame == 0, frame == 0, false).consumed,
                "hidden column lets the pointer through");
    }
    require(near(bar.view().alpha, 0.0), "hidden column fades out");
    bar.reset();
    require(near(bar.view().alpha, 0.0) && !bar.view().tooltip, "reset camera column");
}

} // namespace

/**
 * @brief Exécute les recettes de la barre d'outils sans dépendance au GPU.
 * @param none Aucun paramètre.
 * @return Zéro en cas de succès.
 */
int main() {
    try {
        checkLayout();
        checkOpenClose();
        checkCaptureAndActions();
        checkDelete();
        checkClipboardTiles();
        checkTooltip();
        checkAnimations();
        checkFlyout();
        checkCameraBar();
        std::cout << "Toolbar layout, capture, actions, tooltips, springs, flyout, camera column: "
                     "PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
