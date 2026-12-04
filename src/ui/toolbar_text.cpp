/**
 * @file toolbar_text.cpp
 * @brief Implémente les étiquettes de rayon et les info-bulles traduites de la barre d'outils.
 */
#include "ui/toolbar_text.hpp"

#include "editor/editor_controller.hpp"

#include <optional>

static_assert(tinytracks::editor::kPalettePieces.size() == tinytracks::ui::kRailPaletteSize,
              "les groupes de la barre couvrent toutes les pièces");
static_assert(tinytracks::simulation::kVehicleKinds.size() == tinytracks::ui::kStockPaletteSize,
              "le groupe Matériel roulant couvre tous les véhicules");

namespace {

/**
 * @brief Donne le nom catalogue d'une pièce de la palette, ou la clé d'un véhicule, qui sert
 *        aussi de clé de traduction.
 * @param piece Index dans la palette de la barre (pièces puis véhicules).
 * @return Identifiant de la pièce ou clé stock.<nom>, ou chaîne vide hors de la palette.
 */
std::string_view paletteKey(std::size_t piece) noexcept {
    if (piece < tinytracks::editor::kPalettePieces.size()) {
        return tinytracks::editor::kPalettePieces[piece];
    }
    if (const auto stock = tinytracks::ui::stockIndex(piece)) {
        return tinytracks::simulation::vehicleKey(tinytracks::simulation::kVehicleKinds[*stock]);
    }
    return {};
}

/**
 * @brief Donne l'action clavier dont une tuile de commande affiche la touche.
 * @param kind Nature de la tuile.
 * @return Action correspondante, ou absence pour une tuile sans raccourci affiché.
 */
std::optional<tinytracks::settings::Action> tileAction(tinytracks::ui::ToolKind kind) noexcept {
    using tinytracks::settings::Action;
    using tinytracks::ui::ToolKind;
    switch (kind) {
    case ToolKind::Rotate:
        return Action::Rotate;
    case ToolKind::Delete:
        return Action::Remove;
    case ToolKind::Copy:
        return Action::Copy;
    case ToolKind::Paste:
        return Action::Paste;
    case ToolKind::Undo:
        return Action::Undo;
    case ToolKind::Redo:
        return Action::Redo;
    case ToolKind::Bridge:
    case ToolKind::Car:
    case ToolKind::Piece:
        break;
    }
    return std::nullopt;
}

} // namespace

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/**
 * @brief Traduit les étiquettes de rayon des pièces groupées.
 * @param catalogs Traductions de la langue active.
 * @return Une étiquette par pièce de la palette, vide pour une pièce seule sur sa tuile.
 */
std::array<std::string_view, kPaletteSize> paletteBadges(const i18n::Catalogs &catalogs) {
    std::array<std::string_view, kPaletteSize> badges{};
    for (std::size_t index = 0; index < badges.size(); ++index) {
        if (!kPaletteBadgeKeys[index].empty()) {
            badges[index] = catalogs.text(kPaletteBadgeKeys[index]);
        }
    }
    return badges;
}

/**
 * @brief Donne la clé de traduction de l'info-bulle à afficher.
 * @param view Vue de la barre calculée pour cette image.
 * @return Clé stable, ou chaîne vide sans info-bulle.
 */
std::string_view toolbarTooltipKey(const ToolbarView &view) noexcept {
    switch (view.tooltipTarget) {
    case TooltipTarget::Button:
        return "ui.toolbar.toggle";
    case TooltipTarget::FlyoutItem:
        return paletteKey(view.tooltipPiece);
    case TooltipTarget::Tile:
        break;
    case TooltipTarget::None:
        return {};
    }
    switch (toolKind(view.tooltipTile)) {
    case ToolKind::Piece:
        return paletteKey(view.tooltipPiece);
    case ToolKind::Rotate:
        return "ui.toolbar.rotate";
    case ToolKind::Delete:
        return "ui.toolbar.delete";
    case ToolKind::Bridge:
        return "ui.toolbar.bridge";
    case ToolKind::Car:
        return "ui.toolbar.car";
    case ToolKind::Copy:
        return "ui.toolbar.copy";
    case ToolKind::Paste:
        return "ui.toolbar.paste";
    case ToolKind::Undo:
        return "ui.toolbar.undo";
    case ToolKind::Redo:
        return "ui.toolbar.redo";
    }
    return {};
}

/**
 * @brief Compose le texte de l'info-bulle de l'image.
 * @param view Vue de la barre calculée pour cette image.
 * @param bindings Affectations courantes des touches.
 * @param catalogs Traductions de la langue active.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @param text Texte réécrit sur place.
 * @return Aucun (void).
 */
void composeToolbarTooltip(const ToolbarView &view, const settings::KeyBindings &bindings,
                           const i18n::Catalogs &catalogs, const settings::KeyGlyphProvider &glyphs,
                           std::string &text) {
    const auto key = toolbarTooltipKey(view);
    const auto action = view.tooltipTarget == TooltipTarget::Tile
                            ? tileAction(toolKind(view.tooltipTile))
                            : std::nullopt;
    if (key.empty()) {
        text.clear();
    } else if (action) {
        text = settings::formatShortcut(key, bindings.chords(*action), catalogs, glyphs);
    } else {
        text.assign(catalogs.text(key));
    }
}

} // namespace tinytracks::ui
