/**
 * @file options_menu_layout.cpp
 * @brief Calcule la disposition du menu Options : panneau, onglets, lignes de réglage, listes
 *        déroulantes, boutons de circuit et cases de touche, et l'onglet de chaque élément.
 */
#include "ui/options_menu.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace {

using tinytracks::ui::Rect;

/**
 * @brief Répartit des éléments de même largeur sur une ligne.
 * @param x Bord gauche de la ligne, en pixels logiques.
 * @param y Bord supérieur de la ligne.
 * @param width Largeur totale de la ligne.
 * @param height Hauteur de la ligne.
 * @param gap Espace entre deux éléments.
 * @param count Nombre d'éléments utilisés.
 * @param cells Rectangles écrits pour les count premiers éléments.
 * @return Aucun (void).
 */
void layoutRow(double x, double y, double width, double height, double gap, std::size_t count,
               std::span<Rect> cells) noexcept {
    if (count == 0) {
        return;
    }
    const double cell = (width - gap * static_cast<double>(count - 1)) / static_cast<double>(count);
    for (std::size_t index = 0; index < count && index < cells.size(); ++index) {
        cells[index] = {x + static_cast<double>(index) * (cell + gap), y, cell, height};
    }
}

/**
 * @brief Place une liste déroulante sous son champ, ou au-dessus si elle déborderait du bas du
 *        panneau, et ses entrées dedans.
 * @param field Champ de la liste.
 * @param count Nombre d'entrées.
 * @param bottom Limite basse à ne pas dépasser (bas du panneau de l'onglet moins sa marge).
 * @param scale Échelle du menu.
 * @param entries Rectangles écrits pour les count premières entrées.
 * @return Fond de la liste dépliée.
 */
Rect layoutDropdownList(const Rect &field, std::size_t count, double bottom, double scale,
                        std::span<Rect> entries) noexcept {
    using namespace tinytracks::ui;
    const double pad = kOptionsListPadding * scale;
    const double entry = kOptionsListEntryHeight * scale;
    const double height = static_cast<double>(count) * entry + 2.0 * pad;
    const double gap = kOptionsListGap * scale;
    double top = field.y + field.height + gap;
    if (top + height > bottom) {
        top = field.y - gap - height;
    }
    // Cumul plutôt que produit : chaque entrée commence exactement où finit la précédente,
    // sans recouvrement d'arrondi quelle que soit l'échelle.
    double y = top + pad;
    for (std::size_t index = 0; index < count && index < entries.size(); ++index) {
        entries[index] = {field.x + pad, y, field.width - 2.0 * pad, entry};
        y += entry;
    }
    return {field.x, top, field.width, height};
}

} // namespace

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/**
 * @brief Donne l'onglet qui affiche une section.
 * @param section Section connue.
 * @return Onglet de la section ; Général pour une valeur inconnue.
 */
OptionsTab optionsSectionTab(OptionsSection section) noexcept {
    switch (section) {
    case OptionsSection::Ambience:
    case OptionsSection::DayLength:
    case OptionsSection::Weather:
    case OptionsSection::Season:
    case OptionsSection::Quality:
    case OptionsSection::Structures:
    case OptionsSection::DepthBlur:
        return OptionsTab::Graphics;
    case OptionsSection::Keys:
        return OptionsTab::Keys;
    case OptionsSection::Language:
    case OptionsSection::Circuit:
        break;
    }
    return OptionsTab::General;
}

/**
 * @brief Donne la section dont une liste déroulante porte le libellé.
 * @param dropdown Liste connue.
 * @return Section de la ligne de la liste.
 */
OptionsSection optionsDropdownSection(OptionsDropdown dropdown) noexcept {
    switch (dropdown) {
    case OptionsDropdown::Ambience:
        return OptionsSection::Ambience;
    case OptionsDropdown::DayLength:
        return OptionsSection::DayLength;
    case OptionsDropdown::Weather:
        return OptionsSection::Weather;
    case OptionsDropdown::Season:
        return OptionsSection::Season;
    case OptionsDropdown::Quality:
        return OptionsSection::Quality;
    case OptionsDropdown::Language:
        break;
    }
    return OptionsSection::Language;
}

/**
 * @brief Donne le nombre d'entrées d'une liste déroulante.
 * @param dropdown Liste connue.
 * @param includePseudo Vrai si la pseudo-locale est proposée.
 * @return Nombre de choix de la liste.
 */
std::size_t optionsDropdownEntryCount(OptionsDropdown dropdown, bool includePseudo) noexcept {
    switch (dropdown) {
    case OptionsDropdown::Ambience:
        return kOptionsAmbienceCount;
    case OptionsDropdown::DayLength:
        return kOptionsDayLengthCount;
    case OptionsDropdown::Weather:
        return kOptionsWeatherCount;
    case OptionsDropdown::Season:
        return kOptionsSeasonCount;
    case OptionsDropdown::Quality:
        return kOptionsQualityCount;
    case OptionsDropdown::Language:
        break;
    }
    return settings::languageChoices(includePseudo).size();
}

/**
 * @brief Dimensionne le menu en une colonne centrée sous la barre d'onglets.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @param includePseudo Vrai pour réserver une quatrième entrée de langue.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
OptionsMenuLayout makeOptionsMenuLayout(core::Viewport viewport, bool includePseudo) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width <= 0.0 || viewport.height <= 0.0) {
        return {};
    }
    // Onglet Graphismes : sept lignes de réglage.
    constexpr double kGraphicsHeight = 7.0 * kOptionsSettingRowHeight + 6.0 * kOptionsRowGap;
    // Onglet Touches (le plus haut) : une ligne par action, puis le bouton.
    constexpr double kKeysHeight =
        static_cast<double>(settings::kActionCount) * (kOptionsRowHeight + kOptionsRowGap) +
        kOptionsButtonHeight;
    constexpr double kContentHeight = std::max(kGraphicsHeight, kKeysHeight);
    constexpr double kPanelWidth = 2.0 * kOptionsPadding + kOptionsContentWidth;
    constexpr double kPanelHeight = 2.0 * kOptionsPadding + kOptionsTitleHeight + kOptionsTitleGap +
                                    kOptionsTabBarHeight + kOptionsTabGap + kContentHeight +
                                    kOptionsNoticeGap + kOptionsButtonHeight;
    double scale = theme::heightScale(viewport.height);
    scale = std::min({scale, (viewport.width - 2.0 * theme::kMargin) / kPanelWidth,
                      (viewport.height - 2.0 * theme::kMargin) / kPanelHeight});
    if (!(scale >= kOptionsMinScale)) {
        return {};
    }
    OptionsMenuLayout layout{};
    layout.visible = true;
    layout.scale = scale;
    const double width = kPanelWidth * scale;
    const double height = kPanelHeight * scale;
    layout.panel = {(viewport.width - width) * 0.5, (viewport.height - height) * 0.5, width,
                    height};
    const double padding = kOptionsPadding * scale;
    const double column = kOptionsContentWidth * scale;
    const double row = kOptionsRowHeight * scale;
    const double rowGap = kOptionsRowGap * scale;
    const double itemGap = kOptionsItemGap * scale;
    const double button = kOptionsButtonHeight * scale;
    const double left = layout.panel.x + padding;
    const double top = layout.panel.y + padding;
    const double closeSize = kOptionsCloseSize * scale;
    layout.close = {layout.panel.x + width - padding - closeSize,
                    top + (kOptionsTitleHeight - kOptionsCloseSize) * 0.5 * scale, closeSize,
                    closeSize};
    layout.title = {left, top, layout.close.x - left - itemGap, kOptionsTitleHeight * scale};

    // Barre d'onglets : un plateau arrondi qui porte trois languettes de même largeur.
    const double tabsTop = top + (kOptionsTitleHeight + kOptionsTitleGap) * scale;
    layout.tabBar = {left, tabsTop, column, kOptionsTabBarHeight * scale};
    const double inset = kOptionsTabInset * scale;
    layoutRow(left + inset, tabsTop + inset, column - 2.0 * inset,
              layout.tabBar.height - 2.0 * inset, itemGap, kOptionsTabCount, layout.tabs);
    const double contentTop = tabsTop + (kOptionsTabBarHeight + kOptionsTabGap) * scale;
    layout.content = {left, contentTop, column, kContentHeight * scale};

    // Lignes de réglage : icône et libellé à gauche, contrôle à droite, centré verticalement.
    const double settingRow = kOptionsSettingRowHeight * scale;
    const double control = kOptionsControlWidth * scale;
    const double icon = kOptionsIconWidth * scale;
    const double rowInset = 6.0 * scale;
    const auto settingLine = [&](OptionsSection which, double y) {
        const auto slot = static_cast<std::size_t>(which);
        layout.sectionRows[slot] = {left, y, column, settingRow};
        layout.sectionHeaders[slot] = {left + icon, y, column - icon - control - 2.0 * rowInset,
                                       settingRow};
        return Rect{left + column - control - rowInset, y + (settingRow - row) * 0.5, control, row};
    };
    const auto dropdownLine = [&](OptionsDropdown which, double y) {
        const auto slot = static_cast<std::size_t>(which);
        layout.dropdownFields[slot] = settingLine(optionsDropdownSection(which), y);
        layout.dropdownEntryCounts[slot] = optionsDropdownEntryCount(which, includePseudo);
    };

    // Onglet Général : la langue, puis le circuit (P7.A) en deux rangées de boutons.
    dropdownLine(OptionsDropdown::Language, contentTop);
    double circuitTop = contentTop + settingRow + kOptionsSectionGap * scale;
    const auto circuitSlot = static_cast<std::size_t>(OptionsSection::Circuit);
    layout.sectionRows[circuitSlot] = {left, circuitTop, column, settingRow};
    layout.sectionHeaders[circuitSlot] = {left + icon, circuitTop, column - icon, settingRow};
    circuitTop += settingRow + rowGap;
    for (std::size_t line = 0; line < kOptionsCircuitCount / kOptionsCircuitPerRow; ++line) {
        layoutRow(left + rowInset, circuitTop, column - 2.0 * rowInset, row, itemGap,
                  kOptionsCircuitPerRow,
                  std::span<Rect>(layout.circuitButtons).subspan(line * kOptionsCircuitPerRow));
        circuitTop += row + rowGap;
    }

    // Onglet Graphismes : cinq listes, le sélecteur d'ouvrage puis l'interrupteur du flou.
    double y = contentTop;
    const double pitch = settingRow + rowGap;
    for (const auto which :
         {OptionsDropdown::Ambience, OptionsDropdown::DayLength, OptionsDropdown::Weather,
          OptionsDropdown::Season, OptionsDropdown::Quality}) {
        dropdownLine(which, y);
        y += pitch;
    }
    const Rect segments = settingLine(OptionsSection::Structures, y);
    layoutRow(segments.x, segments.y, segments.width, segments.height, 0.0, kOptionsStructureCount,
              layout.structureSegments);
    y += pitch;
    const Rect toggle = settingLine(OptionsSection::DepthBlur, y);
    const double switchWidth = kOptionsSwitchWidth * scale;
    layout.depthBlurSwitch = {toggle.x + toggle.width - switchWidth, toggle.y, switchWidth,
                              toggle.height};

    // Onglet Touches : libellé de l'action puis ses deux cases, puis le bouton ; le nom de
    // l'onglet tient lieu d'intitulé.
    y = contentTop;
    const double slot = kOptionsSlotWidth * scale;
    for (std::size_t action = 0; action < settings::kActionCount; ++action) {
        layout.bindingLabels[action] = {left, y, column - 2.0 * (slot + itemGap), row};
        layout.bindingSlots[action][0] = {left + column - 2.0 * slot - itemGap, y, slot, row};
        layout.bindingSlots[action][1] = {left + column - slot, y, slot, row};
        y += row + rowGap;
    }
    layout.resetKeys = {left, y, column, button};
    layout.notice = {left, layout.panel.y + height - padding - button, column, button};
    // Hauteur de chaque onglet : en-tête, contenu réel, message et marge.
    const double header = (contentTop - layout.panel.y);
    const double footer = (kOptionsNoticeGap + kOptionsButtonHeight) * scale + padding;
    const double general = circuitTop - rowGap - contentTop;
    const double graphics = 7.0 * settingRow + 6.0 * rowGap;
    layout.tabPanelHeights = {header + general + footer, header + graphics + footer, height};
    // Les listes se déplient dans le panneau de leur onglet, plus court que l'enveloppe.
    for (std::size_t index = 0; index < kOptionsDropdownCount; ++index) {
        const auto which = static_cast<OptionsDropdown>(index);
        const std::size_t tab = which == OptionsDropdown::Language ? 0 : 1;
        const double bottom = layout.panel.y + layout.tabPanelHeights[tab] - padding;
        layout.dropdownLists[index] =
            layoutDropdownList(layout.dropdownFields[index], layout.dropdownEntryCounts[index],
                               bottom, scale, layout.dropdownEntries[index]);
    }
    return layout;
}

/**
 * @brief Donne le rectangle d'un élément dans une disposition.
 * @param layout Disposition de l'image.
 * @param item Élément valide pour cette disposition.
 * @return Rectangle de l'élément, vide si l'élément n'existe pas.
 */
Rect optionsItemBounds(const OptionsMenuLayout &layout, OptionsItem item) noexcept {
    switch (item.kind) {
    case OptionsItemKind::Tab:
        return item.index < kOptionsTabCount ? layout.tabs[item.index] : Rect{};
    case OptionsItemKind::Dropdown:
        return item.index < kOptionsDropdownCount ? layout.dropdownFields[item.index] : Rect{};
    case OptionsItemKind::DropdownEntry:
        return item.index < kOptionsDropdownCount &&
                       item.slot < layout.dropdownEntryCounts[item.index]
                   ? layout.dropdownEntries[item.index][item.slot]
                   : Rect{};
    case OptionsItemKind::Structure:
        return item.index < kOptionsStructureCount ? layout.structureSegments[item.index] : Rect{};
    case OptionsItemKind::DepthBlur:
        return item.index == 0 ? layout.depthBlurSwitch : Rect{};
    case OptionsItemKind::Circuit:
        return item.index < kOptionsCircuitCount ? layout.circuitButtons[item.index] : Rect{};
    case OptionsItemKind::Binding:
        return item.index < settings::kActionCount && item.slot < settings::kSlotsPerAction
                   ? layout.bindingSlots[item.index][item.slot]
                   : Rect{};
    case OptionsItemKind::ResetKeys:
        return layout.resetKeys;
    case OptionsItemKind::Close:
        return layout.close;
    }
    return {};
}

/**
 * @brief Donne l'onglet qui affiche un élément.
 * @param item Élément du menu.
 * @return Onglet de l'élément, ou absence pour les languettes et le bouton Fermer.
 */
std::optional<OptionsTab> optionsItemTab(OptionsItem item) noexcept {
    switch (item.kind) {
    case OptionsItemKind::Dropdown:
    case OptionsItemKind::DropdownEntry:
        return item.index == static_cast<std::size_t>(OptionsDropdown::Language)
                   ? OptionsTab::General
                   : OptionsTab::Graphics;
    case OptionsItemKind::Circuit:
        return OptionsTab::General;
    case OptionsItemKind::Structure:
    case OptionsItemKind::DepthBlur:
        return OptionsTab::Graphics;
    case OptionsItemKind::Binding:
    case OptionsItemKind::ResetKeys:
        return OptionsTab::Keys;
    case OptionsItemKind::Tab:
    case OptionsItemKind::Close:
        break;
    }
    return std::nullopt;
}

} // namespace tinytracks::ui
