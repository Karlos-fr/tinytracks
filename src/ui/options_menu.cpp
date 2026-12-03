/**
 * @file options_menu.cpp
 * @brief Implémente les onglets, la disposition en lignes « libellé / contrôle », les listes
 *        déroulantes, la navigation, la capture de touche et les animations du menu Options,
 *        sans aucun appel graphique.
 */
#include "ui/options_menu.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace {

using tinytracks::settings::kActionCount;
using tinytracks::settings::kSlotsPerAction;
using tinytracks::ui::OptionsDropdown;
using tinytracks::ui::OptionsItem;
using tinytracks::ui::OptionsItemKind;
using tinytracks::ui::OptionsTab;

/** @brief Ligne de navigation des onglets, première ligne de chaque onglet. */
constexpr std::size_t kTabsRow{0};
/** @brief Ligne de navigation des langues (Général). */
constexpr std::size_t kLanguageRow{1};
/** @brief Ligne de navigation des ambiances (Graphismes). */
constexpr std::size_t kAmbienceRow{2};
/** @brief Ligne de navigation des durées de journée (Graphismes, P8.B1). */
constexpr std::size_t kDayLengthRow{3};
/** @brief Ligne de navigation des météos (Graphismes, P8.B4). */
constexpr std::size_t kWeatherRow{4};
/** @brief Ligne de navigation des qualités (Graphismes). */
constexpr std::size_t kQualityRow{5};
/** @brief Ligne de navigation des styles d'ouvrage (Graphismes). */
constexpr std::size_t kStructureRow{6};
/** @brief Ligne de navigation du flou de profondeur (Graphismes). */
constexpr std::size_t kDepthBlurRow{7};
/** @brief Ligne de navigation Enregistrer / Charger (Général, section Circuit). */
constexpr std::size_t kCircuitRow{8};
/** @brief Ligne de navigation Circuit vide / Démonstration (Général, section Circuit). */
constexpr std::size_t kCircuitResetRow{9};
/** @brief Première ligne de navigation des touches, une par action (Touches). */
constexpr std::size_t kFirstBindingRow{10};
/** @brief Ligne de navigation du bouton « Réinitialiser les touches » (Touches). */
constexpr std::size_t kResetRow{kFirstBindingRow + kActionCount};
/** @brief Ligne de navigation du bouton Fermer, dernière ligne de chaque onglet. */
constexpr std::size_t kCloseRow{kResetRow + 1};

static_assert(kCloseRow + 1 == tinytracks::ui::kOptionsRowCount, "rows match the public count");

/** @brief Lignes de l'onglet Général, dans l'ordre de navigation. */
constexpr std::array<std::size_t, 5> kGeneralRows{kTabsRow, kLanguageRow, kCircuitRow,
                                                  kCircuitResetRow, kCloseRow};
/** @brief Boutons de circuit par ligne de navigation. */
constexpr std::size_t kCircuitPerRow{2};

/** @brief Lignes de l'onglet Graphismes, dans l'ordre de navigation. */
constexpr std::array<std::size_t, 8> kGraphicsRows{kTabsRow,      kAmbienceRow, kDayLengthRow,
                                                   kWeatherRow,   kQualityRow,  kStructureRow,
                                                   kDepthBlurRow, kCloseRow};

/**
 * @brief Construit les lignes de l'onglet Touches : onglets, une par action, Réinitialiser,
 *        Fermer.
 * @param none Aucun paramètre.
 * @return Lignes globales dans l'ordre de navigation.
 */
constexpr std::array<std::size_t, kActionCount + 3> makeKeysRows() noexcept {
    std::array<std::size_t, kActionCount + 3> rows{};
    rows[0] = kTabsRow;
    for (std::size_t action = 0; action < kActionCount; ++action) {
        rows[action + 1] = kFirstBindingRow + action;
    }
    rows[kActionCount + 1] = kResetRow;
    rows[kActionCount + 2] = kCloseRow;
    return rows;
}

/** @brief Lignes de l'onglet Touches, dans l'ordre de navigation. */
constexpr auto kKeysRows = makeKeysRows();

/** @brief Ligne de navigation de chaque liste déroulante, dans l'ordre de OptionsDropdown. */
constexpr std::array<std::size_t, tinytracks::ui::kOptionsDropdownCount> kDropdownRows{
    kLanguageRow, kAmbienceRow, kDayLengthRow, kWeatherRow, kQualityRow};

/** @brief Nature des entrées de chaque liste déroulante, dans l'ordre de OptionsDropdown. */
constexpr std::array<OptionsItemKind, tinytracks::ui::kOptionsDropdownCount> kDropdownKinds{
    OptionsItemKind::Language, OptionsItemKind::Ambience, OptionsItemKind::DayLength,
    OptionsItemKind::Weather, OptionsItemKind::Quality};

/**
 * @brief Donne la liste déroulante qui porte une nature d'entrée.
 * @param kind Nature d'élément.
 * @return Liste des entrées de cette nature, ou absence pour les autres éléments.
 */
std::optional<OptionsDropdown> dropdownOfKind(OptionsItemKind kind) noexcept {
    for (std::size_t index = 0; index < kDropdownKinds.size(); ++index) {
        if (kDropdownKinds[index] == kind) {
            return static_cast<OptionsDropdown>(index);
        }
    }
    return std::nullopt;
}

/**
 * @brief Donne la liste déroulante d'une ligne de navigation.
 * @param row Ligne globale.
 * @return Liste de la ligne, ou absence.
 */
std::optional<OptionsDropdown> dropdownOfRow(std::size_t row) noexcept {
    for (std::size_t index = 0; index < kDropdownRows.size(); ++index) {
        if (kDropdownRows[index] == row) {
            return static_cast<OptionsDropdown>(index);
        }
    }
    return std::nullopt;
}

/** @brief Onglets dans l'ordre d'affichage. */
constexpr std::array<OptionsTab, tinytracks::ui::kOptionsTabCount> kTabs{
    OptionsTab::General, OptionsTab::Graphics, OptionsTab::Keys};

/** @brief Clé de traduction d'une case en attente d'une touche. */
constexpr std::string_view kPressKey{"ui.options.keys.press"};
/** @brief Clé de traduction d'une case sans touche. */
constexpr std::string_view kUnboundKey{"ui.options.keys.unbound"};
/** @brief Clé de traduction du bouton de réinitialisation. */
constexpr std::string_view kResetKey{"ui.options.keys.reset"};
/** @brief Clé de traduction du bouton Fermer. */
constexpr std::string_view kCloseKey{"ui.options.close"};
/** @brief Clé de traduction d'un bouton de circuit qui attend son second clic. */
constexpr std::string_view kConfirmKey{"ui.options.circuit.confirm"};
/** @brief Clés de traduction des boutons de circuit, dans l'ordre de CircuitCommand. */
constexpr std::array<std::string_view, tinytracks::ui::kOptionsCircuitCount> kCircuitKeys{
    "ui.options.circuit.save", "ui.options.circuit.load", "ui.options.circuit.empty",
    "ui.options.circuit.demo"};

/** @brief Position d'un élément dans la grille de navigation globale. */
struct RowColumn {
    /** @brief Ligne globale, de 0 à kOptionsRowCount - 1. */
    std::size_t row{};
    /** @brief Colonne dans la ligne. */
    std::size_t column{};
};

/**
 * @brief Situe un élément dans la grille de navigation globale.
 * @param item Élément valide.
 * @return Ligne et colonne de l'élément.
 */
RowColumn locateItem(OptionsItem item) noexcept {
    switch (item.kind) {
    case OptionsItemKind::Tab:
        return {kTabsRow, item.index};
    // Une entrée de liste est rattachée à la ligne de son champ.
    case OptionsItemKind::Language:
        return {kLanguageRow, 0};
    case OptionsItemKind::Ambience:
        return {kAmbienceRow, 0};
    case OptionsItemKind::DayLength:
        return {kDayLengthRow, 0};
    case OptionsItemKind::Weather:
        return {kWeatherRow, 0};
    case OptionsItemKind::Quality:
        return {kQualityRow, 0};
    case OptionsItemKind::Dropdown:
        return {kDropdownRows[std::min(item.index, kDropdownRows.size() - 1)], 0};
    case OptionsItemKind::Structure:
        return {kStructureRow, item.index};
    case OptionsItemKind::DepthBlur:
        return {kDepthBlurRow, 0};
    case OptionsItemKind::Binding:
        return {kFirstBindingRow + item.index, item.slot};
    case OptionsItemKind::ResetKeys:
        return {kResetRow, 0};
    case OptionsItemKind::Circuit:
        return {kCircuitRow + item.index / kCircuitPerRow, item.index % kCircuitPerRow};
    case OptionsItemKind::Close:
        break;
    }
    return {kCloseRow, 0};
}

/**
 * @brief Donne le rang d'affichage d'un onglet.
 * @param tab Onglet connu.
 * @return Rang de 0 à kOptionsTabCount - 1.
 */
constexpr std::size_t tabIndex(OptionsTab tab) noexcept {
    return static_cast<std::size_t>(tab);
}

/**
 * @brief Cherche le rang d'une valeur dans une liste de choix.
 * @tparam Value Type de la valeur.
 * @param choices Choix proposés.
 * @param value Valeur courante.
 * @return Rang de la valeur, ou zéro si elle n'est pas proposée.
 */
template <typename Value>
std::size_t choiceIndex(std::span<const Value> choices, Value value) noexcept {
    const auto found = std::ranges::find(choices, value);
    return found == choices.end() ? 0 : static_cast<std::size_t>(found - choices.begin());
}

/**
 * @brief Répartit des pastilles de même largeur sur une ligne.
 * @param x Bord gauche de la ligne, en pixels logiques.
 * @param y Bord supérieur de la ligne.
 * @param width Largeur totale de la ligne.
 * @param height Hauteur de la ligne.
 * @param gap Espace entre deux pastilles.
 * @param count Nombre de pastilles utilisées.
 * @param chips Rectangles écrits pour les count premières pastilles.
 * @return Aucun (void).
 */
void layoutChips(double x, double y, double width, double height, double gap, std::size_t count,
                 std::span<tinytracks::ui::Rect> chips) noexcept {
    if (count == 0) {
        return;
    }
    const double chip = (width - gap * static_cast<double>(count - 1)) / static_cast<double>(count);
    for (std::size_t index = 0; index < count && index < chips.size(); ++index) {
        chips[index] = {x + static_cast<double>(index) * (chip + gap), y, chip, height};
    }
}

/**
 * @brief Décrit une entrée de liste déroulante : son libellé et si elle est la valeur courante.
 * @param item Entrée (Language, Ambience, DayLength, Weather ou Quality).
 * @param current Réglages courants.
 * @param includePseudo Vrai si la pseudo-locale est proposée.
 * @return Clé de traduction du libellé et vrai pour la valeur courante.
 */
std::pair<std::string_view, bool> describeChoice(OptionsItem item,
                                                 const tinytracks::settings::Settings &current,
                                                 bool includePseudo) noexcept {
    namespace settings = tinytracks::settings;
    switch (item.kind) {
    case OptionsItemKind::Language: {
        const auto value = settings::languageChoices(includePseudo)[item.index];
        return {settings::languageLabelKey(value), value == current.language};
    }
    case OptionsItemKind::Ambience: {
        const auto value = settings::ambienceChoices()[item.index];
        return {settings::ambienceLabelKey(value), value == current.ambience};
    }
    case OptionsItemKind::DayLength: {
        const auto value = settings::dayLengthChoices()[item.index];
        return {settings::dayLengthLabelKey(value), value == current.dayLength};
    }
    case OptionsItemKind::Weather: {
        const auto value = settings::weatherChoices()[item.index];
        return {settings::weatherLabelKey(value), value == current.weather};
    }
    case OptionsItemKind::Quality: {
        const auto value = settings::qualityChoices()[item.index];
        return {settings::qualityLabelKey(value), value == current.quality};
    }
    default:
        break;
    }
    return {std::string_view{}, false};
}

/**
 * @brief Place une liste déroulante sous son champ, ou au-dessus si elle déborderait du bas du
 *        panneau, et ses entrées dedans.
 * @param field Champ de la liste.
 * @param count Nombre d'entrées.
 * @param bottom Limite basse à ne pas dépasser (bas du panneau moins sa marge).
 * @param scale Échelle du menu.
 * @param entries Rectangles écrits pour les count premières entrées.
 * @return Fond de la liste dépliée.
 */
tinytracks::ui::Rect layoutDropdownList(const tinytracks::ui::Rect &field, std::size_t count,
                                        double bottom, double scale,
                                        std::span<tinytracks::ui::Rect> entries) noexcept {
    using namespace tinytracks::ui;
    const double pad = kOptionsListPadding * scale;
    const double entry = kOptionsListEntryHeight * scale;
    const double height = static_cast<double>(count) * entry + 2.0 * pad;
    const double gap = kOptionsListGap * scale;
    double top = field.y + field.height + gap;
    if (top + height > bottom) {
        top = field.y - gap - height;
    }
    for (std::size_t index = 0; index < count && index < entries.size(); ++index) {
        entries[index] = {field.x + pad, top + pad + static_cast<double>(index) * entry,
                          field.width - 2.0 * pad, entry};
    }
    return {field.x, top, field.width, height};
}

/**
 * @brief Courbe de décélération cubique utilisée par le fondu du contenu d'un onglet.
 * @param progress Avancement normalisé, borné à [0, 1].
 * @return Valeur de 0 à 1, rapide au départ puis douce à l'arrivée.
 */
double easeOutCubic(double progress) noexcept {
    const double t = 1.0 - std::clamp(std::isfinite(progress) ? progress : 1.0, 0.0, 1.0);
    return 1.0 - t * t * t;
}

} // namespace

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/**
 * @brief Donne la clé de traduction du nom d'un onglet.
 * @param tab Onglet connu.
 * @return Clé « ui.options.tab.<nom> », vide si inconnu.
 */
std::string_view optionsTabLabelKey(OptionsTab tab) noexcept {
    switch (tab) {
    case OptionsTab::General:
        return "ui.options.tab.general";
    case OptionsTab::Graphics:
        return "ui.options.tab.graphics";
    case OptionsTab::Keys:
        return "ui.options.tab.keys";
    }
    return {};
}

/**
 * @brief Donne la clé de traduction de l'intitulé d'une section.
 * @param section Section connue.
 * @return Clé « ui.options.section.<nom> », vide si inconnue.
 */
std::string_view optionsSectionLabelKey(OptionsSection section) noexcept {
    switch (section) {
    case OptionsSection::Language:
        return "ui.options.section.language";
    case OptionsSection::Ambience:
        return "ui.options.section.ambience";
    case OptionsSection::Quality:
        return "ui.options.section.quality";
    case OptionsSection::Keys:
        return "ui.options.section.keys";
    case OptionsSection::Structures:
        return "ui.options.section.structures";
    case OptionsSection::DepthBlur:
        return "ui.options.section.depth_blur";
    case OptionsSection::Circuit:
        return "ui.options.section.circuit";
    case OptionsSection::DayLength:
        return "ui.options.section.day_length";
    case OptionsSection::Weather:
        return "ui.options.section.weather";
    }
    return {};
}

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
    case OptionsDropdown::Quality:
        return OptionsSection::Quality;
    case OptionsDropdown::Language:
        break;
    }
    return OptionsSection::Language;
}

/**
 * @brief Donne la clé de traduction d'une pastille du flou de profondeur.
 * @param enabled Vrai pour la pastille « Activé », faux pour « Désactivé ».
 * @return Clé de traduction de la pastille.
 */
std::string_view depthBlurLabelKey(bool enabled) noexcept {
    return enabled ? "ui.options.depth_blur.on" : "ui.options.depth_blur.off";
}

/**
 * @brief Dimensionne le menu en une colonne centrée sous la barre d'onglets.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @param includePseudo Vrai pour réserver une quatrième pastille de langue.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
OptionsMenuLayout makeOptionsMenuLayout(core::Viewport viewport, bool includePseudo) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width <= 0.0 || viewport.height <= 0.0) {
        return {};
    }
    // Onglet Graphismes : six lignes de réglage.
    constexpr double kGraphicsHeight = 6.0 * kOptionsSettingRowHeight + 5.0 * kOptionsRowGap;
    // Onglet Touches (le plus haut) : une ligne par action, puis le bouton.
    constexpr double kKeysHeight =
        static_cast<double>(kActionCount) * (kOptionsRowHeight + kOptionsRowGap) +
        kOptionsButtonHeight;
    constexpr double kContentHeight = std::max(kGraphicsHeight, kKeysHeight);
    constexpr double kPanelWidth = 2.0 * kOptionsPadding + kOptionsContentWidth;
    constexpr double kPanelHeight = 2.0 * kOptionsPadding + kOptionsTitleHeight + kOptionsTitleGap +
                                    kOptionsTabBarHeight + kOptionsTabGap + kContentHeight +
                                    kOptionsNoticeGap + kOptionsButtonHeight;
    double scale =
        std::clamp(viewport.height / theme::kReferenceHeight, theme::kMinScale, theme::kMaxScale);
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
    const double chipGap = kOptionsChipGap * scale;
    const double button = kOptionsButtonHeight * scale;
    const double left = layout.panel.x + padding;
    const double top = layout.panel.y + padding;
    const double closeSize = kOptionsCloseSize * scale;
    layout.close = {layout.panel.x + width - padding - closeSize,
                    top + (kOptionsTitleHeight - kOptionsCloseSize) * 0.5 * scale, closeSize,
                    closeSize};
    layout.title = {left, top, layout.close.x - left - chipGap, kOptionsTitleHeight * scale};

    // Barre d'onglets : un plateau arrondi qui porte trois languettes de même largeur.
    const double tabsTop = top + (kOptionsTitleHeight + kOptionsTitleGap) * scale;
    layout.tabBar = {left, tabsTop, column, kOptionsTabBarHeight * scale};
    const double inset = kOptionsTabInset * scale;
    layoutChips(left + inset, tabsTop + inset, column - 2.0 * inset,
                layout.tabBar.height - 2.0 * inset, chipGap, kOptionsTabCount, layout.tabs);
    const double contentTop = tabsTop + (kOptionsTabBarHeight + kOptionsTabGap) * scale;
    layout.content = {left, contentTop, column, kContentHeight * scale};

    // Lignes de réglage : icône et libellé à gauche, contrôle à droite, centré verticalement.
    const double settingRow = kOptionsSettingRowHeight * scale;
    const double control = kOptionsControlWidth * scale;
    const double icon = kOptionsIconWidth * scale;
    const double rowInset = 6.0 * scale;
    const double panelBottom = layout.panel.y + height - padding;
    const auto settingLine = [&](OptionsSection which, double y) {
        const auto slot = static_cast<std::size_t>(which);
        layout.sectionRows[slot] = {left, y, column, settingRow};
        layout.sectionHeaders[slot] = {left + icon, y, column - icon - control - 2.0 * rowInset,
                                       settingRow};
        return Rect{left + column - control - rowInset, y + (settingRow - row) * 0.5, control, row};
    };
    const auto dropdownLine = [&](OptionsDropdown which, double y, std::size_t count,
                                  std::span<Rect> entries) {
        const auto slot = static_cast<std::size_t>(which);
        const Rect field = settingLine(optionsDropdownSection(which), y);
        layout.dropdownFields[slot] = field;
        layout.dropdownLists[slot] = layoutDropdownList(field, count, panelBottom, scale, entries);
    };

    // Onglet Général : la langue, puis le circuit (P7.A) en deux rangées de boutons.
    layout.languageCount = settings::languageChoices(includePseudo).size();
    dropdownLine(OptionsDropdown::Language, contentTop, layout.languageCount, layout.languageChips);
    double circuitTop = contentTop + settingRow + kOptionsSectionGap * scale;
    const auto circuitSlot = static_cast<std::size_t>(OptionsSection::Circuit);
    layout.sectionRows[circuitSlot] = {left, circuitTop, column, settingRow};
    layout.sectionHeaders[circuitSlot] = {left + icon, circuitTop, column - icon, settingRow};
    circuitTop += settingRow + rowGap;
    for (std::size_t line = 0; line < kOptionsCircuitCount / kCircuitPerRow; ++line) {
        layoutChips(left + rowInset, circuitTop, column - 2.0 * rowInset, row, chipGap,
                    kCircuitPerRow,
                    std::span<Rect>(layout.circuitButtons).subspan(line * kCircuitPerRow));
        circuitTop += row + rowGap;
    }

    // Onglet Graphismes : quatre listes, le sélecteur d'ouvrage puis l'interrupteur du flou.
    double y = contentTop;
    const double pitch = settingRow + rowGap;
    dropdownLine(OptionsDropdown::Ambience, y, kOptionsAmbienceCount, layout.ambienceChips);
    y += pitch;
    dropdownLine(OptionsDropdown::DayLength, y, kOptionsDayLengthCount, layout.dayLengthChips);
    y += pitch;
    dropdownLine(OptionsDropdown::Weather, y, kOptionsWeatherCount, layout.weatherChips);
    y += pitch;
    dropdownLine(OptionsDropdown::Quality, y, kOptionsQualityCount, layout.qualityChips);
    y += pitch;
    const Rect segments = settingLine(OptionsSection::Structures, y);
    layoutChips(segments.x, segments.y, segments.width, segments.height, 0.0,
                kOptionsStructureCount, layout.structureChips);
    y += pitch;
    const Rect toggle = settingLine(OptionsSection::DepthBlur, y);
    const double switchWidth = kOptionsSwitchWidth * scale;
    layout.depthBlurChips[0] = {toggle.x + toggle.width - switchWidth, toggle.y, switchWidth,
                                toggle.height};

    // Onglet Touches : libellé de l'action puis ses deux cases, puis le bouton ; le nom de
    // l'onglet tient lieu d'intitulé.
    y = contentTop;
    const double slot = kOptionsSlotWidth * scale;
    for (std::size_t action = 0; action < kActionCount; ++action) {
        layout.bindingLabels[action] = {left, y, column - 2.0 * (slot + chipGap), row};
        layout.bindingSlots[action][0] = {left + column - 2.0 * slot - chipGap, y, slot, row};
        layout.bindingSlots[action][1] = {left + column - slot, y, slot, row};
        y += row + rowGap;
    }
    layout.resetKeys = {left, y, column, button};
    layout.notice = {left, layout.panel.y + height - padding - button, column, button};
    // Hauteur de chaque onglet : en-tête, contenu réel, message et marge.
    const double header = (contentTop - layout.panel.y);
    const double footer = (kOptionsNoticeGap + kOptionsButtonHeight) * scale + padding;
    const double general = circuitTop - rowGap - contentTop;
    const double graphics = 6.0 * settingRow + 5.0 * rowGap;
    layout.tabPanelHeights = {header + general + footer, header + graphics + footer, height};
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
    case OptionsItemKind::Language:
        return item.index < layout.languageCount ? layout.languageChips[item.index] : Rect{};
    case OptionsItemKind::Ambience:
        return item.index < kOptionsAmbienceCount ? layout.ambienceChips[item.index] : Rect{};
    case OptionsItemKind::DayLength:
        return item.index < kOptionsDayLengthCount ? layout.dayLengthChips[item.index] : Rect{};
    case OptionsItemKind::Weather:
        return item.index < kOptionsWeatherCount ? layout.weatherChips[item.index] : Rect{};
    case OptionsItemKind::Quality:
        return item.index < kOptionsQualityCount ? layout.qualityChips[item.index] : Rect{};
    case OptionsItemKind::Structure:
        return item.index < kOptionsStructureCount ? layout.structureChips[item.index] : Rect{};
    case OptionsItemKind::DepthBlur:
        return item.index < kOptionsDepthBlurCount ? layout.depthBlurChips[item.index] : Rect{};
    case OptionsItemKind::Dropdown:
        return item.index < kOptionsDropdownCount ? layout.dropdownFields[item.index] : Rect{};
    case OptionsItemKind::Binding:
        return item.index < kActionCount && item.slot < kSlotsPerAction
                   ? layout.bindingSlots[item.index][item.slot]
                   : Rect{};
    case OptionsItemKind::ResetKeys:
        return layout.resetKeys;
    case OptionsItemKind::Circuit:
        return item.index < kOptionsCircuitCount ? layout.circuitButtons[item.index] : Rect{};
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
    case OptionsItemKind::Language:
    case OptionsItemKind::Circuit:
        return OptionsTab::General;
    case OptionsItemKind::Dropdown:
        return item.index == static_cast<std::size_t>(OptionsDropdown::Language)
                   ? OptionsTab::General
                   : OptionsTab::Graphics;
    case OptionsItemKind::Ambience:
    case OptionsItemKind::DayLength:
    case OptionsItemKind::Weather:
    case OptionsItemKind::Quality:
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

/**
 * @brief Donne la clé de traduction d'un message.
 * @param kind Nature du message.
 * @return Clé « ui.options.keys.<nom> » ou « ui.options.circuit.<nom> », vide pour None.
 */
std::string_view optionsNoticeKey(OptionsNoticeKind kind) noexcept {
    switch (kind) {
    case OptionsNoticeKind::CircuitConfirm:
        return "ui.options.circuit.confirm_notice";
    case OptionsNoticeKind::CircuitSaved:
        return "ui.options.circuit.saved";
    case OptionsNoticeKind::CircuitSaveFailed:
        return "ui.options.circuit.save_failed";
    case OptionsNoticeKind::CircuitLoaded:
        return "ui.options.circuit.loaded";
    case OptionsNoticeKind::CircuitMissing:
        return "ui.options.circuit.missing";
    case OptionsNoticeKind::CircuitInvalid:
        return "ui.options.circuit.invalid";
    case OptionsNoticeKind::CircuitLoadFailed:
        return "ui.options.circuit.load_failed";
    case OptionsNoticeKind::CircuitEmptied:
        return "ui.options.circuit.emptied";
    case OptionsNoticeKind::CircuitDemo:
        return "ui.options.circuit.demo_loaded";
    case OptionsNoticeKind::Swapped:
        return "ui.options.keys.swapped";
    case OptionsNoticeKind::Unbound:
        return "ui.options.keys.unbound_notice";
    case OptionsNoticeKind::Reserved:
        return "ui.options.keys.reserved";
    case OptionsNoticeKind::ResetDone:
        return "ui.options.keys.reset_done";
    case OptionsNoticeKind::None:
        break;
    }
    return {};
}

/**
 * @brief Compose le texte d'un message dans la langue active.
 * @param notice Message courant.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @return Texte formaté, vide pour None ou si la traduction est invalide.
 */
std::string optionsNoticeText(const OptionsNotice &notice, const i18n::Catalogs &catalogs) {
    return optionsNoticeText(notice, catalogs, settings::KeyGlyphProvider{});
}

/**
 * @brief Compose le texte d'un message selon la disposition réelle du clavier.
 * @param notice Message courant.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @return Texte formaté, vide pour None ou si la traduction est invalide.
 */
std::string optionsNoticeText(const OptionsNotice &notice, const i18n::Catalogs &catalogs,
                              const settings::KeyGlyphProvider &glyphs) {
    const auto key = optionsNoticeKey(notice.kind);
    if (key.empty()) {
        return {};
    }
    i18n::Arguments arguments;
    if (notice.kind == OptionsNoticeKind::Swapped || notice.kind == OptionsNoticeKind::Unbound) {
        arguments.emplace("key", settings::chordLabel(notice.chord, catalogs, glyphs));
        arguments.emplace("action",
                          std::string(catalogs.text(settings::actionLabelKey(notice.action))));
    }
    auto text = catalogs.format(key, arguments);
    return text ? std::move(*text) : std::string{};
}

/**
 * @brief Compose tous les textes affichés par le menu dans la langue active.
 * @param view Vue de l'image.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @param text Textes réécrits sur place.
 * @return Aucun (void).
 */
void composeOptionsMenuText(const OptionsMenuView &view, const i18n::Catalogs &catalogs,
                            const settings::KeyGlyphProvider &glyphs, OptionsMenuText &text) {
    text.title.assign(catalogs.text(kOptionsTitleKey));
    for (std::size_t index = 0; index < kOptionsSectionCount; ++index) {
        text.sections[index].assign(
            catalogs.text(optionsSectionLabelKey(static_cast<OptionsSection>(index))));
    }
    const auto actions = settings::allActions();
    for (std::size_t index = 0; index < actions.size() && index < text.actions.size(); ++index) {
        text.actions[index].assign(catalogs.text(settings::actionLabelKey(actions[index])));
    }
    const std::size_t count = std::min(view.itemCount, text.items.size());
    for (std::size_t index = 0; index < count; ++index) {
        const auto &item = view.items[index];
        if (item.chord) {
            text.items[index] = settings::chordLabel(*item.chord, catalogs, glyphs);
        } else if (!item.labelKey.empty()) {
            text.items[index].assign(catalogs.text(item.labelKey));
        } else {
            text.items[index].clear();
        }
    }
    for (std::size_t index = count; index < text.items.size(); ++index) {
        text.items[index].clear();
    }
    text.notice = optionsNoticeText(view.notice, catalogs, glyphs);
}

/**
 * @brief Applique la règle d'Échap : capture, puis menu ouvert, puis outil, puis ouverture.
 * @param menuOpen Vrai si le menu Options est ouvert.
 * @param capturing Vrai si le menu attend une nouvelle touche.
 * @param toolActive Vrai si un outil est en cours.
 * @return Traitement à appliquer à cet appui.
 */
EscapeRoute routeEscape(bool menuOpen, bool capturing, bool toolActive) noexcept {
    if (menuOpen) {
        return capturing ? EscapeRoute::CancelCapture : EscapeRoute::CloseMenu;
    }
    return toolActive ? EscapeRoute::CancelTool : EscapeRoute::OpenMenu;
}

/**
 * @brief Construit un menu fermé, sur l'onglet Général.
 * @param includePseudo Vrai pour proposer la pseudo-locale.
 * @return Aucun (constructeur).
 */
OptionsMenuController::OptionsMenuController(bool includePseudo) noexcept
    : includePseudo_(includePseudo) {
    springs_.fill(SpringState{1.0, 0.0});
    switchSpring_ = SpringState{1.0, 0.0};
}

/**
 * @brief Ouvre le menu sur l'onglet mémorisé, focus sur la première ligne de son contenu.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::open(const settings::Settings &settings) noexcept {
    open_ = true;
    capturing_.reset();
    pressedItem_.reset();
    pressedOutside_ = false;
    keyboardFocus_ = false;
    dropdown_.reset();
    dropdownProgress_ = 0.0;
    swallowRelease_ = false;
    // Interrupteur, sélecteur et hauteur du panneau s'ouvrent déjà à leur place.
    panelSpring_ = SpringState{0.0, 0.0};
    switchSpring_ = SpringState{settings.depthBlur ? 1.0 : 0.0, 0.0};
    segmentSpring_ = SpringState{static_cast<double>(choiceIndex(settings::structureStyleChoices(),
                                                                 settings.structureStyle)),
                                 0.0};
    notice_ = {};
    noticeSeconds_ = 0.0;
    // Pas de transition d'onglet à l'ouverture : seul le panneau rebondit.
    tabProgress_ = 1.0;
    tabFrom_ = static_cast<double>(tabIndex(tab_));
    focusRow(activeRows()[1], settings);
}

/**
 * @brief Ferme le menu en annulant toute capture ; l'onglet actif est conservé.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void OptionsMenuController::close() noexcept {
    open_ = false;
    capturing_.reset();
    pressedItem_.reset();
    pressedOutside_ = false;
    hovered_.reset();
    dropdown_.reset();
    swallowRelease_ = false;
}

/**
 * @brief Indique si le menu est ouvert.
 * @param none Aucun paramètre.
 * @return Vrai entre open et close.
 */
bool OptionsMenuController::isOpen() const noexcept {
    return open_;
}

/**
 * @brief Indique si le menu doit être dessiné.
 * @param none Aucun paramètre.
 * @return Vrai tant que l'animation de fermeture n'est pas terminée.
 */
bool OptionsMenuController::isVisible() const noexcept {
    return open_ || progress_ > 0.0;
}

/**
 * @brief Indique si le menu attend une nouvelle touche.
 * @param none Aucun paramètre.
 * @return Vrai pendant une capture.
 */
bool OptionsMenuController::isCapturing() const noexcept {
    return capturing_.has_value();
}

/**
 * @brief Donne l'onglet actif, mémorisé même menu fermé.
 * @param none Aucun paramètre.
 * @return Onglet affiché à la prochaine ouverture.
 */
OptionsTab OptionsMenuController::activeTab() const noexcept {
    return tab_;
}

/**
 * @brief Traite les entrées de l'image, modifie les réglages et fait avancer les animations.
 * @param settings Réglages courants, modifiés en place.
 * @param input Entrées de l'image.
 * @param viewport Dimensions de la surface, en pixels logiques.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Conséquences de l'image pour la session.
 */
OptionsMenuEvents OptionsMenuController::update(settings::Settings &settings,
                                                const OptionsMenuInput &input,
                                                core::Viewport viewport, double seconds) {
    OptionsMenuEvents events{};
    const double dt =
        std::isfinite(seconds) && seconds > 0.0 ? std::min(seconds, kMaxAnimationStep) : 0.0;
    const auto layout = makeOptionsMenuLayout(viewport, includePseudo_);
    const bool wasVisible = isVisible();
    if (!layout.visible) {
        // Surface trop petite : un menu invisible ne doit pas bloquer le jeu.
        if (open_) {
            close();
            events.closed = true;
        }
        progress_ = 0.0;
        view_ = {};
        return events;
    }
    if (open_ && input.key) {
        if (capturing_) {
            handleCapture(*input.key, settings, events);
        } else if (dropdown_) {
            handleDropdownKey(*input.key, settings, events);
        } else {
            handleNavigation(*input.key, input.shift, settings, events);
        }
    }
    if (open_) {
        const auto hit = hitTest(layout, input.pointer);
        const bool inside = layout.panel.contains(input.pointer);
        if (input.pressed) {
            keyboardFocus_ = false;
            const bool onEntry = hit && dropdown_ && dropdownOfKind(hit->kind) == dropdown_;
            if (dropdown_ && !onEntry) {
                // Liste dépliée : un clic ailleurs la replie seulement, sans autre effet.
                dropdown_.reset();
                swallowRelease_ = true;
                pressedItem_.reset();
                pressedOutside_ = false;
            } else {
                // Un clic pendant une capture l'annule ; sur un élément, il agit ensuite
                // normalement, mais hors des éléments il ne ferme pas le menu.
                const bool wasCapturing = capturing_.has_value();
                capturing_.reset();
                pressedItem_ = hit;
                pressedOutside_ = !wasCapturing && !inside && !hit;
            }
        }
        if (input.released && swallowRelease_) {
            swallowRelease_ = false;
        } else if (input.released) {
            if (input.tap && pressedItem_ && hit == pressedItem_) {
                activate(*pressedItem_, settings, events);
            } else if (input.tap && pressedOutside_ && !inside) {
                close();
                events.closed = true;
            }
            pressedItem_.reset();
            pressedOutside_ = false;
        }
        hovered_ =
            open_ && (!pressedItem_ || hit == pressedItem_) ? hit : std::optional<OptionsItem>{};
        // Le survol d'une entrée la met en avant, comme le clavier.
        if (hovered_ && dropdown_ && dropdownOfKind(hovered_->kind) == dropdown_ &&
            !keyboardFocus_) {
            dropdownHighlight_ = hovered_->index;
        }
    }
    events.consumed = wasVisible || open_;
    progress_ = approachLinear(progress_, open_ ? 1.0 : 0.0, kOptionsOpenSeconds, dt);
    tabProgress_ = approachLinear(tabProgress_, 1.0, kOptionsTabSwitchSeconds, dt);
    dropdownProgress_ =
        approachLinear(dropdownProgress_, dropdown_ ? 1.0 : 0.0, kOptionsDropdownSeconds, dt);
    advanceSpring(switchSpring_, settings.depthBlur ? 1.0 : 0.0, theme::kSpringStiffness,
                  theme::kSpringDamping, dt);
    advanceSpring(segmentSpring_,
                  static_cast<double>(
                      choiceIndex(settings::structureStyleChoices(), settings.structureStyle)),
                  theme::kSpringStiffness, theme::kSpringDamping, dt);
    for (std::size_t index = 0; index < itemCount(); ++index) {
        const OptionsItem item = itemFromFlat(index);
        double target = 1.0;
        if (pressedItem_ == item && hovered_ == item) {
            target = kOptionsPressScale;
        } else if (hovered_ == item) {
            target = kOptionsHoverScale;
        }
        advanceSpring(springs_[index], target, theme::kSpringStiffness, theme::kSpringDamping, dt);
    }
    if (notice_.kind != OptionsNoticeKind::None) {
        noticeSeconds_ = std::max(0.0, noticeSeconds_ - dt);
        const double elapsed = kOptionsNoticeSeconds - noticeSeconds_;
        notice_.alpha =
            std::clamp(std::min(elapsed, noticeSeconds_) / kOptionsNoticeFadeSeconds, 0.0, 1.0);
        if (noticeSeconds_ <= 0.0) {
            notice_ = {};
        }
    }
    pulseSeconds_ = std::fmod(pulseSeconds_ + dt, kOptionsCapturePulsePeriod);
    // Une confirmation non donnée à temps est abandonnée, comme à la fermeture du menu.
    confirmSeconds_ = std::max(0.0, confirmSeconds_ - dt);
    if (!open_ || confirmSeconds_ <= 0.0) {
        confirming_.reset();
    }
    lastStep_ = dt;
    buildView(layout, settings);
    return events;
}

/**
 * @brief Consulte l'état à dessiner, calculé lors du dernier update.
 * @param none Aucun paramètre.
 * @return Vue en lecture seule, valable jusqu'au prochain update.
 */
const OptionsMenuView &OptionsMenuController::view() const noexcept {
    return view_;
}

/**
 * @brief Donne les lignes parcourues au clavier dans l'onglet actif.
 * @param none Aucun paramètre.
 * @return Lignes globales dans l'ordre de navigation : onglets, contenu, Fermer.
 */
std::span<const std::size_t> OptionsMenuController::activeRows() const noexcept {
    switch (tab_) {
    case OptionsTab::Graphics:
        return kGraphicsRows;
    case OptionsTab::Keys:
        return kKeysRows;
    case OptionsTab::General:
        break;
    }
    return kGeneralRows;
}

/**
 * @brief Indique si un élément est visible et interactif dans l'onglet actif.
 * @param item Élément valide.
 * @return Vrai pour les languettes, Fermer et le contenu de l'onglet actif.
 */
bool OptionsMenuController::isItemVisible(OptionsItem item) const noexcept {
    // Les entrées d'une liste n'existent que pendant qu'elle est dépliée.
    if (const auto owner = dropdownOfKind(item.kind)) {
        return owner == dropdown_;
    }
    const auto tab = optionsItemTab(item);
    return !tab || *tab == tab_;
}

/**
 * @brief Change d'onglet : annule la capture et lance la transition du contenu.
 * @param tab Onglet demandé.
 * @return Aucun (void).
 */
void OptionsMenuController::selectTab(OptionsTab tab) noexcept {
    if (tab == tab_) {
        return;
    }
    // La pastille repart de sa position affichée, même au milieu d'une transition.
    const double from = tabIndicatorPosition();
    tab_ = tab;
    tabFrom_ = from;
    tabSlideSign_ = static_cast<double>(tabIndex(tab)) >= from ? 1.0 : -1.0;
    tabProgress_ = 0.0;
    capturing_.reset();
    confirming_.reset();
    dropdown_.reset();
}

/**
 * @brief Donne le nombre d'éléments d'une ligne navigable.
 * @param row Ligne, de 0 à kOptionsRowCount - 1.
 * @return Nombre de colonnes de la ligne.
 */
std::size_t OptionsMenuController::rowSize(std::size_t row) const noexcept {
    if (row == kTabsRow) {
        return kOptionsTabCount;
    }
    if (row == kStructureRow) {
        return kOptionsStructureCount;
    }
    if (row == kCircuitRow || row == kCircuitResetRow) {
        return kCircuitPerRow;
    }
    if (row >= kFirstBindingRow && row < kResetRow) {
        return kSlotsPerAction;
    }
    return 1;
}

/**
 * @brief Donne l'élément situé à une ligne et une colonne.
 * @param row Ligne, de 0 à kOptionsRowCount - 1.
 * @param column Colonne, bornée à la taille de la ligne.
 * @return Élément correspondant.
 */
OptionsItem OptionsMenuController::itemAt(std::size_t row, std::size_t column) const noexcept {
    const std::size_t clamped = std::min(column, rowSize(row) - 1);
    if (row == kTabsRow) {
        return {OptionsItemKind::Tab, clamped, 0};
    }
    if (const auto dropdown = dropdownOfRow(row)) {
        return {OptionsItemKind::Dropdown, static_cast<std::size_t>(*dropdown), 0};
    }
    if (row == kStructureRow) {
        return {OptionsItemKind::Structure, clamped, 0};
    }
    if (row == kDepthBlurRow) {
        return {OptionsItemKind::DepthBlur, 0, 0};
    }
    if (row == kCircuitRow || row == kCircuitResetRow) {
        return {OptionsItemKind::Circuit, (row - kCircuitRow) * kCircuitPerRow + clamped, 0};
    }
    if (row >= kFirstBindingRow && row < kResetRow) {
        return {OptionsItemKind::Binding, row - kFirstBindingRow, clamped};
    }
    return {row == kResetRow ? OptionsItemKind::ResetKeys : OptionsItemKind::Close, 0, 0};
}

/**
 * @brief Donne la position flat d'un élément dans l'ordre de navigation de tous les onglets.
 * @param item Élément valide.
 * @return Index de 0 à itemCount() - 1.
 */
std::size_t OptionsMenuController::flatIndex(OptionsItem item) const noexcept {
    const RowColumn position = locateItem(item);
    std::size_t start = 0;
    for (std::size_t row = 0; row < position.row; ++row) {
        start += rowSize(row);
    }
    return start + position.column;
}

/**
 * @brief Donne le nombre d'éléments interactifs, tous onglets confondus.
 * @param none Aucun paramètre.
 * @return Nombre d'éléments selon la présence de Pseudo.
 */
std::size_t OptionsMenuController::itemCount() const noexcept {
    return flatIndex({OptionsItemKind::Close, 0, 0}) + 1;
}

/**
 * @brief Donne l'élément d'une position flat.
 * @param index Position de 0 à itemCount() - 1.
 * @return Élément correspondant.
 */
OptionsItem OptionsMenuController::itemFromFlat(std::size_t index) const noexcept {
    std::size_t remaining = index;
    for (std::size_t row = 0; row < kOptionsRowCount; ++row) {
        const std::size_t size = rowSize(row);
        if (remaining < size) {
            return itemAt(row, remaining);
        }
        remaining -= size;
    }
    return {OptionsItemKind::Close, 0, 0};
}

/**
 * @brief Place le focus sur une ligne, sur la pastille choisie pour les lignes de choix et sur
 *        l'onglet actif pour la ligne des onglets.
 * @param row Ligne de destination, prise dans activeRows().
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::focusRow(std::size_t row, const settings::Settings &settings) noexcept {
    // Depuis la ligne des onglets, la colonne d'onglet n'a pas de sens pour les touches.
    const bool fromTabs = focusRow_ == kTabsRow;
    focusRow_ = std::min(row, kOptionsRowCount - 1);
    if (focusRow_ == kTabsRow) {
        focusColumn_ = tabIndex(tab_);
    } else if (focusRow_ == kStructureRow) {
        focusColumn_ = choiceIndex(settings::structureStyleChoices(), settings.structureStyle);
    } else if (dropdownOfRow(focusRow_) || focusRow_ == kDepthBlurRow) {
        focusColumn_ = 0;
    } else {
        focusColumn_ = fromTabs ? 0 : std::min(focusColumn_, rowSize(focusRow_) - 1);
    }
}

/**
 * @brief Déplace le focus d'une ligne dans l'onglet actif, de façon cyclique.
 * @param step +1 pour la ligne suivante, -1 pour la précédente.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::moveFocusRow(int step, const settings::Settings &settings) noexcept {
    const auto rows = activeRows();
    const auto found = std::ranges::find(rows, focusRow_);
    const std::size_t position =
        found == rows.end() ? 0 : static_cast<std::size_t>(found - rows.begin());
    const std::size_t next =
        step < 0 ? (position + rows.size() - 1) % rows.size() : (position + 1) % rows.size();
    focusRow(rows[next], settings);
}

/**
 * @brief Donne la position animée de la pastille de l'onglet actif.
 * @param none Aucun paramètre.
 * @return Position en rang d'onglet, avec le léger dépassement de easeOutBack.
 */
double OptionsMenuController::tabIndicatorPosition() const noexcept {
    const auto target = static_cast<double>(tabIndex(tab_));
    return tabFrom_ + (target - tabFrom_) * easeOutBack(tabProgress_);
}

/**
 * @brief Trouve l'élément visible sous le pointeur.
 * @param layout Disposition de l'image.
 * @param pointer Position en pixels logiques.
 * @return Élément survolé, ou absence.
 */
std::optional<OptionsItem> OptionsMenuController::hitTest(const OptionsMenuLayout &layout,
                                                          core::Vec2 pointer) const noexcept {
    // Les éléments ne réagissent que sur un menu ouvert dont le contenu est lisible.
    if (!open_ || progress_ < 0.5 || !std::isfinite(pointer.x) || !std::isfinite(pointer.y)) {
        return std::nullopt;
    }
    // Une liste dépliée passe par-dessus les lignes qu'elle recouvre.
    if (dropdown_) {
        const auto kind = kDropdownKinds[static_cast<std::size_t>(*dropdown_)];
        for (std::size_t index = 0; index < choiceCount(*dropdown_); ++index) {
            const OptionsItem entry{kind, index, 0};
            if (optionsItemBounds(layout, entry).contains(pointer)) {
                return entry;
            }
        }
        if (layout.dropdownLists[static_cast<std::size_t>(*dropdown_)].contains(pointer)) {
            return std::nullopt;
        }
    }
    for (std::size_t index = 0; index < itemCount(); ++index) {
        const OptionsItem item = itemFromFlat(index);
        if (isItemVisible(item) && optionsItemBounds(layout, item).contains(pointer)) {
            return item;
        }
    }
    return std::nullopt;
}

/**
 * @brief Applique l'effet d'un élément activé au clic ou au clavier.
 * @param item Élément activé, visible dans l'onglet actif.
 * @param settings Réglages modifiés en place.
 * @param events Conséquences de l'image, complétées sur place.
 * @return Aucun (void).
 */
void OptionsMenuController::activate(OptionsItem item, settings::Settings &settings,
                                     OptionsMenuEvents &events) {
    // Le focus clavier suit l'élément activé, pour enchaîner au clavier après un clic.
    const RowColumn position = locateItem(item);
    focusRow_ = position.row;
    focusColumn_ = position.column;
    // Choisir une entrée replie sa liste.
    if (dropdownOfKind(item.kind)) {
        dropdown_.reset();
    }
    switch (item.kind) {
    case OptionsItemKind::Dropdown: {
        const auto which = static_cast<OptionsDropdown>(item.index);
        if (dropdown_ == which) {
            dropdown_.reset();
        } else {
            openDropdown(which, settings);
        }
        break;
    }
    case OptionsItemKind::Tab:
        if (item.index < kTabs.size()) {
            selectTab(kTabs[item.index]);
        }
        break;
    case OptionsItemKind::Language: {
        const auto choice = settings::languageChoices(includePseudo_)[item.index];
        if (settings.language != choice) {
            settings.language = choice;
            events.changed = true;
            events.languageChanged = true;
        }
        break;
    }
    case OptionsItemKind::Ambience: {
        const auto choice = settings::ambienceChoices()[item.index];
        if (settings.ambience != choice) {
            settings.ambience = choice;
            events.changed = true;
        }
        break;
    }
    case OptionsItemKind::DayLength: {
        const auto choice = settings::dayLengthChoices()[item.index];
        if (settings.dayLength != choice) {
            settings.dayLength = choice;
            events.changed = true;
        }
        break;
    }
    case OptionsItemKind::Weather: {
        const auto choice = settings::weatherChoices()[item.index];
        if (settings.weather != choice) {
            settings.weather = choice;
            events.changed = true;
        }
        break;
    }
    case OptionsItemKind::Quality: {
        const auto choice = settings::qualityChoices()[item.index];
        if (settings.quality != choice) {
            settings.quality = choice;
            events.changed = true;
        }
        break;
    }
    case OptionsItemKind::Structure: {
        const auto choice = settings::structureStyleChoices()[item.index];
        if (settings.structureStyle != choice) {
            settings.structureStyle = choice;
            events.changed = true;
        }
        break;
    }
    case OptionsItemKind::DepthBlur:
        settings.depthBlur = !settings.depthBlur;
        events.changed = true;
        break;
    case OptionsItemKind::Binding:
        capturing_ = item;
        break;
    case OptionsItemKind::ResetKeys:
        if (!(settings.bindings == settings::KeyBindings::defaults())) {
            settings.bindings.resetAll();
            events.changed = true;
        }
        showNotice(OptionsNoticeKind::ResetDone, settings::Action::Rotate, {});
        break;
    case OptionsItemKind::Circuit: {
        const auto command = static_cast<CircuitCommand>(item.index);
        // Charger ou repartir remplace le circuit en cours : un second clic sur le même bouton,
        // dans le délai, confirme ; Enregistrer agit aussitôt.
        if (!circuitCommandNeedsConfirmation(command) || confirming_ == item.index) {
            confirming_.reset();
            events.circuit = command;
        } else {
            confirming_ = item.index;
            confirmSeconds_ = kOptionsConfirmSeconds;
            showNotice(OptionsNoticeKind::CircuitConfirm, settings::Action::Rotate, {});
        }
        break;
    }
    case OptionsItemKind::Close:
        close();
        events.closed = true;
        break;
    }
}

/**
 * @brief Traite une touche pendant une capture.
 * @param chord Touche appuyée avec l'état de Ctrl.
 * @param settings Réglages modifiés en place.
 * @param events Conséquences de l'image, complétées sur place.
 * @return Aucun (void).
 */
void OptionsMenuController::handleCapture(settings::KeyChord chord, settings::Settings &settings,
                                          OptionsMenuEvents &events) {
    using settings::Key;
    if (!capturing_) {
        return;
    }
    if (chord.key == Key::Escape) {
        capturing_.reset();
        return;
    }
    // Ctrl seul ouvre une combinaison : on attend la touche principale.
    if (chord.key == Key::Control) {
        return;
    }
    const auto action = settings::allActions()[capturing_->index];
    const auto previous = settings.bindings.chords(action)[capturing_->slot];
    const auto change = settings.bindings.assign(action, capturing_->slot, chord);
    if (!change) {
        showNotice(OptionsNoticeKind::Reserved, action, chord);
        return;
    }
    capturing_.reset();
    if (previous != chord) {
        events.changed = true;
    }
    if (change->displaced && *change->displaced != action) {
        showNotice(change->displacedReceived ? OptionsNoticeKind::Swapped
                                             : OptionsNoticeKind::Unbound,
                   *change->displaced, chord);
    }
}

/**
 * @brief Traite une touche de navigation hors capture.
 * @param chord Touche appuyée avec l'état de Ctrl.
 * @param shift Vrai si Maj est maintenue.
 * @param settings Réglages modifiés en place.
 * @param events Conséquences de l'image, complétées sur place.
 * @return Aucun (void).
 */
void OptionsMenuController::handleNavigation(settings::KeyChord chord, bool shift,
                                             settings::Settings &settings,
                                             OptionsMenuEvents &events) {
    using settings::Key;
    if (chord.key == Key::Escape) {
        close();
        events.closed = true;
        return;
    }
    const std::size_t current = tabIndex(tab_);
    if (chord.control) {
        // Ctrl+Tab et Ctrl+Maj+Tab : onglet suivant ou précédent, en boucle, focus sur les onglets.
        if (chord.key == Key::Tab) {
            const std::size_t next = shift ? (current + kOptionsTabCount - 1) % kOptionsTabCount
                                           : (current + 1) % kOptionsTabCount;
            selectTab(kTabs[next]);
            focusRow(kTabsRow, settings);
            keyboardFocus_ = true;
        }
        return;
    }
    switch (chord.key) {
    case Key::Up:
        moveFocusRow(-1, settings);
        break;
    case Key::Down:
        moveFocusRow(1, settings);
        break;
    case Key::Tab:
        moveFocusRow(shift ? -1 : 1, settings);
        break;
    case Key::Left:
    case Key::Right: {
        const bool right = chord.key == Key::Right;
        if (const auto dropdown = dropdownOfRow(focusRow_)) {
            // Gauche et droite changent directement la valeur d'une liste, sans la déplier.
            const std::size_t chosen = currentChoice(*dropdown, settings);
            const std::size_t next = right ? std::min(chosen + 1, choiceCount(*dropdown) - 1)
                                           : (chosen > 0 ? chosen - 1 : 0);
            if (next != chosen) {
                activate({kDropdownKinds[static_cast<std::size_t>(*dropdown)], next, 0}, settings,
                         events);
            }
            break;
        }
        if (focusRow_ == kDepthBlurRow) {
            // Droite allume l'interrupteur, gauche l'éteint.
            if (settings.depthBlur != right) {
                activate({OptionsItemKind::DepthBlur, 0, 0}, settings, events);
            }
            break;
        }
        focusColumn_ = right ? std::min(focusColumn_ + 1, rowSize(focusRow_) - 1)
                             : (focusColumn_ > 0 ? focusColumn_ - 1 : 0);
        if (focusRow_ == kTabsRow) {
            selectTab(kTabs[focusColumn_]);
        }
        break;
    }
    case Key::Enter:
    case Key::Space:
        activate(itemAt(focusRow_, focusColumn_), settings, events);
        break;
    default:
        return;
    }
    keyboardFocus_ = true;
}

/**
 * @brief Donne le nombre de choix d'une liste déroulante.
 * @param dropdown Liste connue.
 * @return Nombre d'entrées.
 */
std::size_t OptionsMenuController::choiceCount(OptionsDropdown dropdown) const noexcept {
    switch (dropdown) {
    case OptionsDropdown::Ambience:
        return kOptionsAmbienceCount;
    case OptionsDropdown::DayLength:
        return kOptionsDayLengthCount;
    case OptionsDropdown::Weather:
        return kOptionsWeatherCount;
    case OptionsDropdown::Quality:
        return kOptionsQualityCount;
    case OptionsDropdown::Language:
        break;
    }
    return settings::languageChoices(includePseudo_).size();
}

/**
 * @brief Donne le rang du choix courant d'une liste déroulante.
 * @param dropdown Liste connue.
 * @param settings Réglages courants.
 * @return Rang de la valeur courante.
 */
std::size_t
OptionsMenuController::currentChoice(OptionsDropdown dropdown,
                                     const settings::Settings &settings) const noexcept {
    switch (dropdown) {
    case OptionsDropdown::Ambience:
        return choiceIndex(settings::ambienceChoices(), settings.ambience);
    case OptionsDropdown::DayLength:
        return choiceIndex(settings::dayLengthChoices(), settings.dayLength);
    case OptionsDropdown::Weather:
        return choiceIndex(settings::weatherChoices(), settings.weather);
    case OptionsDropdown::Quality:
        return choiceIndex(settings::qualityChoices(), settings.quality);
    case OptionsDropdown::Language:
        break;
    }
    return choiceIndex(settings::languageChoices(includePseudo_), settings.language);
}

/**
 * @brief Déplie une liste, entrée courante mise en avant.
 * @param dropdown Liste à déplier.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::openDropdown(OptionsDropdown dropdown,
                                         const settings::Settings &settings) noexcept {
    dropdown_ = dropdown;
    dropdownHighlight_ = currentChoice(dropdown, settings);
    dropdownProgress_ = 0.0;
    focusRow_ = kDropdownRows[static_cast<std::size_t>(dropdown)];
    focusColumn_ = 0;
}

/**
 * @brief Traite une touche pendant qu'une liste est dépliée.
 * @param chord Touche appuyée avec l'état de Ctrl.
 * @param settings Réglages modifiés en place.
 * @param events Conséquences de l'image, complétées sur place.
 * @return Aucun (void).
 */
void OptionsMenuController::handleDropdownKey(settings::KeyChord chord,
                                              settings::Settings &settings,
                                              OptionsMenuEvents &events) {
    using settings::Key;
    if (!dropdown_) {
        return;
    }
    const std::size_t count = choiceCount(*dropdown_);
    switch (chord.key) {
    case Key::Up:
        dropdownHighlight_ = dropdownHighlight_ > 0 ? dropdownHighlight_ - 1 : 0;
        break;
    case Key::Down:
        dropdownHighlight_ = std::min(dropdownHighlight_ + 1, count - 1);
        break;
    case Key::Enter:
    case Key::Space:
        activate({kDropdownKinds[static_cast<std::size_t>(*dropdown_)],
                  std::min(dropdownHighlight_, count - 1), 0},
                 settings, events);
        break;
    case Key::Escape:
    case Key::Tab:
        // Échap replie la liste sans fermer le menu.
        dropdown_.reset();
        break;
    default:
        return;
    }
    keyboardFocus_ = true;
}

/**
 * @brief Affiche un nouveau message, qui remplace le précédent.
 * @param kind Nature du message.
 * @param action Action concernée, le cas échéant.
 * @param chord Combinaison concernée, le cas échéant.
 * @return Aucun (void).
 */
void OptionsMenuController::showNotice(OptionsNoticeKind kind, settings::Action action,
                                       settings::KeyChord chord) noexcept {
    notice_ = {kind, action, chord, 0.0};
    noticeSeconds_ = kOptionsNoticeSeconds;
}

/**
 * @brief Affiche le résultat d'une commande de circuit, rendu plus tard par la session.
 * @param kind Message de circuit (CircuitSaved à CircuitDemo).
 * @return Aucun (void).
 */
void OptionsMenuController::showCircuitNotice(OptionsNoticeKind kind) noexcept {
    showNotice(kind, settings::Action::Rotate, {});
}

/**
 * @brief Compose la vue en lecture seule de l'image.
 * @param layout Disposition de l'image.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::buildView(const OptionsMenuLayout &layout,
                                      const settings::Settings &settings) noexcept {
    view_.layout = layout;
    view_.open = open_;
    view_.visible = isVisible();
    view_.progress = progress_;
    const double grow = open_ ? easeOutBack(progress_) : progress_;
    view_.panelScale = kOptionsClosedScale + (1.0 - kOptionsClosedScale) * grow;
    view_.alpha = progress_;
    view_.tab = tab_;
    view_.tabProgress = tabProgress_;
    // Le contenu entrant apparaît en fondu en glissant de quelques pixels vers sa place.
    const double settle = easeOutCubic(tabProgress_);
    view_.contentAlpha = settle;
    view_.contentOffset = (1.0 - settle) * kOptionsTabSlide * layout.scale * tabSlideSign_;
    const Rect &first = layout.tabs[0];
    const double pitch = layout.tabs[1].x - first.x;
    view_.tabIndicator = {first.x + tabIndicatorPosition() * pitch, first.y, first.width,
                          first.height};
    view_.keyboardFocus = keyboardFocus_;
    view_.capturing = capturing_;
    view_.capturePulse =
        0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * pulseSeconds_ / kOptionsCapturePulsePeriod);
    view_.notice = notice_;
    // Hauteur du panneau : un ressort la fait suivre l'onglet actif avec un petit rebond.
    {
        const double target = layout.tabPanelHeights[tabIndex(tab_)];
        if (panelSpring_.value <= 0.0) {
            panelSpring_ = SpringState{target, 0.0};
        }
        advanceSpring(panelSpring_, target, theme::kSpringStiffness * 0.6, theme::kSpringDamping,
                      lastStep_);
        const double drawn = std::clamp(panelSpring_.value, 0.5 * target, layout.panel.height);
        view_.panel = {layout.panel.x, layout.panel.y, layout.panel.width, drawn};
        const double gap =
            layout.panel.y + layout.panel.height - layout.notice.y - layout.notice.height;
        view_.noticeArea = {layout.notice.x, view_.panel.y + drawn - gap - layout.notice.height,
                            layout.notice.width, layout.notice.height};
    }
    view_.dropdown = dropdown_;
    // Le déroulé rebondit à l'ouverture et se replie sans dépassement.
    view_.dropdownProgress = dropdown_ ? easeOutBack(dropdownProgress_) : dropdownProgress_;
    view_.switchPosition = switchSpring_.value;
    {
        const Rect &segment = layout.structureChips[0];
        view_.segmentIndicator = {segment.x + segmentSpring_.value * segment.width, segment.y,
                                  segment.width, segment.height};
    }
    const OptionsItem focused = itemAt(focusRow_, focusColumn_);
    std::size_t count = 0;
    for (std::size_t index = 0; index < itemCount() && count < view_.items.size(); ++index) {
        const OptionsItem item = itemFromFlat(index);
        if (!isItemVisible(item)) {
            continue;
        }
        auto &entry = view_.items[count];
        ++count;
        entry = {};
        entry.item = item;
        entry.bounds = optionsItemBounds(layout, item);
        entry.scale = springs_[index].value;
        entry.hovered = hovered_ == item;
        entry.focused = focused == item;
        entry.capturing = capturing_ == item;
        switch (item.kind) {
        case OptionsItemKind::Tab:
            entry.selected = item.index == tabIndex(tab_);
            entry.labelKey = optionsTabLabelKey(kTabs[item.index]);
            break;
        case OptionsItemKind::Language:
        case OptionsItemKind::Ambience:
        case OptionsItemKind::DayLength:
        case OptionsItemKind::Weather:
        case OptionsItemKind::Quality:
            // Les entrées de liste sont ajoutées après la boucle, par-dessus le reste.
            break;
        case OptionsItemKind::Dropdown: {
            const auto which = static_cast<OptionsDropdown>(item.index);
            const OptionsItem current{kDropdownKinds[item.index], currentChoice(which, settings),
                                      0};
            entry.labelKey = describeChoice(current, settings, includePseudo_).first;
            entry.selected = dropdown_ == which;
            break;
        }
        case OptionsItemKind::Structure: {
            const auto value = settings::structureStyleChoices()[item.index];
            entry.selected = value == settings.structureStyle;
            entry.labelKey = settings::structureStyleLabelKey(value);
            break;
        }
        case OptionsItemKind::DepthBlur:
            entry.selected = settings.depthBlur;
            entry.labelKey = depthBlurLabelKey(settings.depthBlur);
            break;
        case OptionsItemKind::Binding: {
            const auto chord =
                settings.bindings.chords(settings::allActions()[item.index])[item.slot];
            if (entry.capturing) {
                entry.labelKey = kPressKey;
            } else if (chord) {
                entry.chord = chord;
            } else {
                entry.labelKey = kUnboundKey;
            }
            break;
        }
        case OptionsItemKind::ResetKeys:
            entry.labelKey = kResetKey;
            break;
        case OptionsItemKind::Circuit:
            // Le bouton qui attend son second clic s'allume en miel et demande confirmation.
            entry.confirming = confirming_ == item.index;
            entry.selected = entry.confirming;
            entry.labelKey = entry.confirming ? kConfirmKey : kCircuitKeys[item.index];
            break;
        case OptionsItemKind::Close:
            entry.labelKey = kCloseKey;
            break;
        }
    }
    // Entrées de la liste dépliée, en dernier : dessinées au-dessus des lignes.
    if (dropdown_) {
        const auto kind = kDropdownKinds[static_cast<std::size_t>(*dropdown_)];
        for (std::size_t index = 0; index < choiceCount(*dropdown_) && count < view_.items.size();
             ++index) {
            const OptionsItem item{kind, index, 0};
            auto &entry = view_.items[count];
            ++count;
            entry = {};
            entry.item = item;
            entry.bounds = optionsItemBounds(layout, item);
            entry.hovered = hovered_ == item;
            entry.focused = index == dropdownHighlight_;
            const auto [labelKey, selected] = describeChoice(item, settings, includePseudo_);
            entry.labelKey = labelKey;
            entry.selected = selected;
        }
    }
    view_.itemCount = count;
}

} // namespace tinytracks::ui
