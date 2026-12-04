/**
 * @file toolbar.cpp
 * @brief Implémente la capture du pointeur, les commandes, le survol, les info-bulles et les
 *        animations de la barre d'outils.
 */
#include "ui/toolbar.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/**
 * @brief Traite les entrées de l'image et fait avancer les animations.
 * @param context État du jeu affiché par la barre.
 * @param input Actions normalisées de cette image.
 * @param viewport Dimensions de la surface, en pixels logiques.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Commandes à appliquer et indication de capture du pointeur.
 */
ToolbarActions ToolbarController::update(const ToolbarContext &context,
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
const ToolbarView &ToolbarController::view() const noexcept {
    return view_;
}

/**
 * @brief Indique si la barre est ouverte (ou en cours d'ouverture).
 * @param none Aucun paramètre.
 * @return Vrai après une ouverture par le bouton rond.
 */
bool ToolbarController::isOpen() const noexcept {
    return open_;
}

/**
 * @brief Donne la tuile de groupe dont le menu déroulant est ouvert.
 * @param none Aucun paramètre.
 * @return Index de la tuile, ou absence si aucun menu n'est ouvert.
 */
std::optional<std::size_t> ToolbarController::openFlyout() const noexcept {
    return flyoutTile_;
}

/**
 * @brief Donne la pièce que montre une tuile de pièce.
 * @param tile Index de la tuile de pièce, de 0 à kPieceTileCount - 1.
 * @param activePiece Pièce actuellement choisie dans la palette, ou absence.
 * @return Index dans la palette ; la pièce initiale du groupe tant que rien n'a été choisi.
 */
std::size_t ToolbarController::shownPiece(std::size_t tile,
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
 * @brief Libère le pointeur et oublie le survol ; l'ouverture de la barre est conservée.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToolbarController::releasePointer() noexcept {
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
void ToolbarController::reset() noexcept {
    *this = ToolbarController{};
}

/**
 * @brief Indique si un élément fait partie du menu déroulant ouvert ou de sa tuile.
 * @param hit Élément désigné par le pointeur.
 * @return Vrai pour le fond et les variantes du menu, et pour la tuile qui le porte.
 */
bool ToolbarController::belongsToFlyout(const Hit &hit) const noexcept {
    return hit.kind == HitKind::FlyoutPanel || hit.kind == HitKind::FlyoutItem ||
           (hit.kind == HitKind::Tile && flyoutTile_ && hit.index == *flyoutTile_);
}

/**
 * @brief Mémorise, pour chaque groupe, la variante choisie en dernier.
 * @param context État du jeu de l'image, pièce choisie à cette image comprise.
 * @return Aucun (void).
 */
void ToolbarController::rememberChoice(const ToolbarContext &context) noexcept {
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
double ToolbarController::itemProgress(std::size_t index, std::size_t count) const noexcept {
    const double span = 1.0 + theme::kFlyoutStagger * static_cast<double>(count - 1);
    return std::clamp(flyout_ * span - theme::kFlyoutStagger * static_cast<double>(index), 0.0,
                      1.0);
}

/**
 * @brief Calcule la largeur animée du panneau d'après l'avancement du dépliement.
 * @param layout Disposition dépliée de l'image.
 * @return Panneau à sa largeur courante, avec dépassement easeOutBack.
 */
Rect ToolbarController::animatedPanel(const ToolbarLayout &layout) const noexcept {
    Rect panel = layout.panel;
    panel.width =
        layout.collapsedWidth + (layout.panel.width - layout.collapsedWidth) * easeOutBack(unfold_);
    return panel;
}

/**
 * @brief Opacité du contenu, qui apparaît pendant la seconde partie du dépliement.
 * @param none Aucun paramètre.
 * @return Opacité de 0 à 1.
 */
double ToolbarController::contentAlpha() const noexcept {
    return std::clamp((unfold_ - 0.3) / 0.7, 0.0, 1.0);
}

/**
 * @brief Détermine l'élément de l'interface situé sous le pointeur.
 * @param layout Disposition dépliée de l'image.
 * @param pointer Position du pointeur en pixels logiques.
 * @return Bouton rond, variante ou fond du menu déroulant ouvert, tuile, fond du panneau, ou
 *         aucun élément.
 */
ToolbarController::Hit ToolbarController::hitTest(const ToolbarLayout &layout,
                                                  core::Vec2 pointer) const noexcept {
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
 * @param context État du jeu : une commande indisponible n'est pas émise.
 * @param result Commandes de l'image, complétées sur place.
 * @return Aucun (void).
 */
void ToolbarController::trigger(const Hit &hit, const ToolbarContext &context,
                                ToolbarActions &result) noexcept {
    if (hit.kind == HitKind::Button) {
        open_ = !open_;
        result.toggled = true;
        return;
    }
    if (hit.kind == HitKind::FlyoutItem) {
        // Choisir une variante referme le menu ; la tuile du groupe la montre désormais.
        result.piece = hit.index;
        flyoutTile_.reset();
        return;
    }
    if (hit.kind != HitKind::Tile) {
        return;
    }
    switch (toolKind(hit.index)) {
    case ToolKind::Piece:
        if (kPieceGroups[hit.index].count < 2) {
            result.piece = kPieceGroups[hit.index].first;
        } else if (flyoutTile_ == hit.index) {
            // Recliquer referme le menu et repose la pièce tenue, comme une tuile simple : la
            // session relâche la pièce qu'on lui redemande.
            flyoutTile_.reset();
            if (context.activePiece && kPieceGroups[hit.index].contains(*context.activePiece)) {
                result.piece = context.activePiece;
            }
        } else {
            // Un clic prend aussitôt en main la variante montrée et déroule les autres.
            flyoutTile_ = hit.index;
            flyoutShown_ = hit.index;
            const auto shown = shownPiece(hit.index, context.activePiece);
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
        result.paste = toolEnabled(hit.index, context);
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
void ToolbarController::updateHover(const Hit &hovered, double dt) noexcept {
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
    const bool wanted = describable && !tooltipSuppressed_ && hoverSeconds_ >= theme::kTooltipDelay;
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
void ToolbarController::animate(const ToolbarContext &context, const Hit &hit, double dt) noexcept {
    const bool buttonPressed = capturing_ && capture_.kind == HitKind::Button && hit == capture_;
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
        advanceSpring(tiles_[index], target, theme::kSpringStiffness, theme::kSpringDamping, dt);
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
        advanceSpring(items_[index], target, theme::kSpringStiffness, theme::kSpringDamping, dt);
    }
    breathSeconds_ = std::fmod(breathSeconds_ + dt, theme::kBreathPeriod);
}

/**
 * @brief Compose la vue en lecture seule de l'image.
 * @param layout Disposition dépliée de l'image.
 * @param context État du jeu affiché par la barre.
 * @return Aucun (void).
 */
void ToolbarController::buildView(const ToolbarLayout &layout,
                                  const ToolbarContext &context) noexcept {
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
        const bool active =
            (piece && context.activePiece && kPieceGroups[index].contains(*context.activePiece)) ||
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
void ToolbarController::buildFlyoutView(const ToolbarLayout &layout, const ToolbarContext &context,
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
void ToolbarController::buildTooltipView(const ToolbarLayout &layout,
                                         const ToolbarContext &context) noexcept {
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
    view_.tooltipTile = tooltipShown_.kind == HitKind::Tile ? tooltipShown_.index : 0;
    view_.tooltipPiece = 0;
    if (tooltipShown_.kind == HitKind::FlyoutItem) {
        view_.tooltipPiece = tooltipShown_.index;
    } else if (tooltipShown_.kind == HitKind::Tile && tooltipShown_.index < kPieceTileCount) {
        view_.tooltipPiece = shownPiece(tooltipShown_.index, context.activePiece);
    }
    view_.tooltipAlpha = view_.tooltipTarget == TooltipTarget::None ? 0.0 : tooltipAlpha_;
    view_.tooltipBeside = view_.tooltipTarget == TooltipTarget::FlyoutItem;
    const double slide = (1.0 - view_.tooltipAlpha) * theme::kTooltipSlide * layout.scale;
    if (view_.tooltipBeside) {
        // Bulle à droite de la variante, pointe vers la gauche, centrée sur sa hauteur.
        const auto rest = makeFlyoutLayout(layout, flyoutShown_);
        const std::size_t index = tooltipShown_.index - kPieceGroups[flyoutShown_].first;
        const Rect &item = rest.items[std::min(index, kMaxFlyoutItems - 1)];
        view_.tooltipAnchor = {item.x + item.width + theme::kFlyoutPadding * layout.scale +
                                   theme::kTooltipGap * layout.scale,
                               item.center().y};
        view_.tooltipOffset = slide;
        return;
    }
    const double anchorX = tooltipShown_.kind == HitKind::Tile
                               ? layout.tiles[tooltipShown_.index].center().x
                               : layout.buttonCenter.x;
    view_.tooltipAnchor = {anchorX, layout.panel.y + layout.panel.height +
                                        theme::kTooltipGap * layout.scale};
    view_.tooltipOffset = slide;
}

} // namespace tinytracks::ui
