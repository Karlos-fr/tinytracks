/**
 * @file toolbar_text.hpp
 * @brief Déclare les textes traduits de la barre d'outils : étiquettes de rayon des pièces
 *        groupées et info-bulles, dont celles des commandes qui affichent leur touche courante.
 */
#pragma once

#include "i18n/catalog.hpp"
#include "settings/key_bindings.hpp"
#include "ui/palette_groups.hpp"
#include "ui/toolbar.hpp"

#include <array>
#include <string>
#include <string_view>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/**
 * @brief Clés de traduction des étiquettes de rayon des pièces groupées sous une même tuile,
 *        dans l'ordre de la palette de la barre (pièces puis véhicules) ; vide pour une pièce
 *        seule sur sa tuile et pour les véhicules.
 */
inline constexpr std::array<std::string_view, kPaletteSize> kPaletteBadgeKeys{
    "",
    "",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "ui.toolbar.badge.r32",
    "ui.toolbar.badge.r40",
    "ui.toolbar.badge.r56",
    "ui.toolbar.badge.r72",
    "ui.toolbar.badge.r88",
    "ui.toolbar.badge.r104",
    "ui.toolbar.badge.r120",
    "ui.toolbar.badge.road_90",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    ""};

/**
 * @brief Traduit les étiquettes de rayon des pièces groupées (R40, R56…).
 * @param catalogs Traductions de la langue active.
 * @return Une étiquette par pièce de la palette, vide pour une pièce seule sur sa tuile ; les
 *         vues pointent dans catalogs et restent valables tant qu'il n'est pas modifié.
 */
[[nodiscard]] std::array<std::string_view, kPaletteSize>
paletteBadges(const i18n::Catalogs &catalogs);

/**
 * @brief Donne la clé de traduction de l'info-bulle à afficher.
 * @param view Vue de la barre calculée pour cette image.
 * @return Nom catalogue de la pièce décrite, modèle de la commande décrite, ou chaîne vide sans
 *         info-bulle.
 */
[[nodiscard]] std::string_view toolbarTooltipKey(const ToolbarView &view) noexcept;

/**
 * @brief Compose le texte de l'info-bulle : les commandes affichent leur touche courante selon
 *        la disposition du clavier, les pièces leur nom traduit.
 * @param view Vue de la barre calculée pour cette image.
 * @param bindings Affectations courantes des touches.
 * @param catalogs Traductions de la langue active.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @param text Texte réécrit sur place (vidé sans info-bulle), pour réutiliser son allocation.
 * @return Aucun (void).
 */
void composeToolbarTooltip(const ToolbarView &view, const settings::KeyBindings &bindings,
                           const i18n::Catalogs &catalogs, const settings::KeyGlyphProvider &glyphs,
                           std::string &text);

} // namespace tinytracks::ui
