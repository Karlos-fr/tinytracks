/**
 * @file options_menu.cpp
 * @brief Implémente la disposition, la navigation, la capture de touche et les animations du
 *        menu Options, sans aucun appel graphique.
 */
#include "ui/options_menu.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

namespace {

using tinytracks::settings::kActionCount;
using tinytracks::settings::kSlotsPerAction;

/** @brief Ligne de navigation des langues. */
constexpr std::size_t kLanguageRow{0};
/** @brief Ligne de navigation des ambiances. */
constexpr std::size_t kAmbienceRow{1};
/** @brief Ligne de navigation des qualités. */
constexpr std::size_t kQualityRow{2};
/** @brief Ligne de navigation des styles d'ouvrage. */
constexpr std::size_t kStructureRow{3};
/** @brief Première ligne de navigation des touches (une par action). */
constexpr std::size_t kFirstBindingRow{4};
/** @brief Ligne de navigation du bouton « Réinitialiser les touches ». */
constexpr std::size_t kResetRow{kFirstBindingRow + kActionCount};
/** @brief Ligne de navigation du bouton Fermer. */
constexpr std::size_t kCloseRow{kResetRow + 1};

/** @brief Clé de traduction d'une case en attente d'une touche. */
constexpr std::string_view kPressKey{"ui.options.keys.press"};
/** @brief Clé de traduction d'une case sans touche. */
constexpr std::string_view kUnboundKey{"ui.options.keys.unbound"};
/** @brief Clé de traduction du bouton de réinitialisation. */
constexpr std::string_view kResetKey{"ui.options.keys.reset"};
/** @brief Clé de traduction du bouton Fermer. */
constexpr std::string_view kCloseKey{"ui.options.close"};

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

} // namespace

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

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
    }
    return {};
}

/**
 * @brief Dimensionne le menu en deux colonnes centrées, sans déborder du viewport.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @param includePseudo Vrai pour réserver une quatrième pastille de langue.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
OptionsMenuLayout makeOptionsMenuLayout(core::Viewport viewport, bool includePseudo) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width <= 0.0 || viewport.height <= 0.0) {
        return {};
    }
    // Colonne droite (la plus haute) : intitulé, une ligne par action, puis le bouton.
    constexpr double kKeysHeight =
        kOptionsSectionHeight + kOptionsRowGap +
        static_cast<double>(kActionCount) * (kOptionsRowHeight + kOptionsRowGap) +
        kOptionsButtonHeight;
    constexpr double kPanelWidth =
        2.0 * kOptionsPadding + 2.0 * kOptionsColumnWidth + kOptionsColumnGap;
    constexpr double kPanelHeight =
        2.0 * kOptionsPadding + kOptionsTitleHeight + kOptionsTitleGap + kKeysHeight;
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
    const double column = kOptionsColumnWidth * scale;
    const double row = kOptionsRowHeight * scale;
    const double rowGap = kOptionsRowGap * scale;
    const double section = kOptionsSectionHeight * scale;
    const double chipGap = kOptionsChipGap * scale;
    const double left = layout.panel.x + padding;
    const double right = left + column + kOptionsColumnGap * scale;
    const double top = layout.panel.y + padding;
    const double closeSize = kOptionsCloseSize * scale;
    layout.close = {layout.panel.x + width - padding - closeSize,
                    top + (kOptionsTitleHeight - kOptionsCloseSize) * 0.5 * scale, closeSize,
                    closeSize};
    layout.title = {left, top, layout.close.x - left - chipGap, kOptionsTitleHeight * scale};
    const double columnsTop = top + (kOptionsTitleHeight + kOptionsTitleGap) * scale;

    // Colonne gauche : langue, ambiance, qualité et ouvrages, chacun sur une ligne de pastilles.
    double y = columnsTop;
    layout.languageCount = settings::languageChoices(includePseudo).size();
    const std::array<std::size_t, 4> counts{layout.languageCount, kOptionsAmbienceCount,
                                            kOptionsQualityCount, kOptionsStructureCount};
    const std::array<std::span<Rect>, 4> chips{
        std::span<Rect>(layout.languageChips), std::span<Rect>(layout.ambienceChips),
        std::span<Rect>(layout.qualityChips), std::span<Rect>(layout.structureChips)};
    const std::array<OptionsSection, 4> sections{OptionsSection::Language, OptionsSection::Ambience,
                                                 OptionsSection::Quality,
                                                 OptionsSection::Structures};
    for (std::size_t index = 0; index < counts.size(); ++index) {
        layout.sectionHeaders[static_cast<std::size_t>(sections[index])] = {left, y, column,
                                                                            section};
        y += section + rowGap;
        layoutChips(left, y, column, row, chipGap, counts[index], chips[index]);
        y += row + kOptionsSectionGap * scale;
    }
    const double button = kOptionsButtonHeight * scale;
    layout.notice = {left, layout.panel.y + height - padding - button, column, button};

    // Colonne droite : libellé de l'action puis ses deux cases de touche.
    y = columnsTop;
    layout.sectionHeaders[static_cast<std::size_t>(OptionsSection::Keys)] = {right, y, column,
                                                                             section};
    y += section + rowGap;
    const double slot = kOptionsSlotWidth * scale;
    for (std::size_t action = 0; action < kActionCount; ++action) {
        layout.bindingLabels[action] = {right, y, column - 2.0 * (slot + chipGap), row};
        layout.bindingSlots[action][0] = {right + column - 2.0 * slot - chipGap, y, slot, row};
        layout.bindingSlots[action][1] = {right + column - slot, y, slot, row};
        y += row + rowGap;
    }
    layout.resetKeys = {right, y, column, button};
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
    case OptionsItemKind::Language:
        return item.index < layout.languageCount ? layout.languageChips[item.index] : Rect{};
    case OptionsItemKind::Ambience:
        return item.index < kOptionsAmbienceCount ? layout.ambienceChips[item.index] : Rect{};
    case OptionsItemKind::Quality:
        return item.index < kOptionsQualityCount ? layout.qualityChips[item.index] : Rect{};
    case OptionsItemKind::Structure:
        return item.index < kOptionsStructureCount ? layout.structureChips[item.index] : Rect{};
    case OptionsItemKind::Binding:
        return item.index < kActionCount && item.slot < kSlotsPerAction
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
 * @brief Donne la clé de traduction d'un message.
 * @param kind Nature du message.
 * @return Clé « ui.options.keys.<nom> », vide pour None.
 */
std::string_view optionsNoticeKey(OptionsNoticeKind kind) noexcept {
    switch (kind) {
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
 * @brief Construit un menu fermé.
 * @param includePseudo Vrai pour proposer la pseudo-locale.
 * @return Aucun (constructeur).
 */
OptionsMenuController::OptionsMenuController(bool includePseudo) noexcept
    : includePseudo_(includePseudo) {
    springs_.fill(SpringState{1.0, 0.0});
}

/**
 * @brief Ouvre le menu, focus sur la langue courante, sans capture ni message.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::open(const settings::Settings &settings) noexcept {
    open_ = true;
    capturing_.reset();
    pressedItem_.reset();
    pressedOutside_ = false;
    keyboardFocus_ = false;
    notice_ = {};
    noticeSeconds_ = 0.0;
    focusRow(kLanguageRow, settings);
}

/**
 * @brief Ferme le menu en annulant toute capture.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void OptionsMenuController::close() noexcept {
    open_ = false;
    capturing_.reset();
    pressedItem_.reset();
    pressedOutside_ = false;
    hovered_.reset();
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
        } else {
            handleNavigation(*input.key, settings, events);
        }
    }
    if (open_) {
        const auto hit = hitTest(layout, input.pointer);
        const bool inside = layout.panel.contains(input.pointer);
        if (input.pressed) {
            keyboardFocus_ = false;
            // Un clic pendant une capture l'annule ; sur un élément, il agit ensuite normalement,
            // mais hors des éléments il ne ferme pas le menu.
            const bool wasCapturing = capturing_.has_value();
            capturing_.reset();
            pressedItem_ = hit;
            pressedOutside_ = !wasCapturing && !inside && !hit;
        }
        if (input.released) {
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
    }
    events.consumed = wasVisible || open_;
    progress_ = approachLinear(progress_, open_ ? 1.0 : 0.0, kOptionsOpenSeconds, dt);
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
 * @brief Donne le nombre d'éléments d'une ligne navigable.
 * @param row Ligne, de 0 à kOptionsRowCount - 1.
 * @return Nombre de colonnes de la ligne.
 */
std::size_t OptionsMenuController::rowSize(std::size_t row) const noexcept {
    if (row == kLanguageRow) {
        return settings::languageChoices(includePseudo_).size();
    }
    if (row == kAmbienceRow) {
        return kOptionsAmbienceCount;
    }
    if (row == kQualityRow) {
        return kOptionsQualityCount;
    }
    if (row == kStructureRow) {
        return kOptionsStructureCount;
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
    if (row == kLanguageRow) {
        return {OptionsItemKind::Language, clamped, 0};
    }
    if (row == kAmbienceRow) {
        return {OptionsItemKind::Ambience, clamped, 0};
    }
    if (row == kQualityRow) {
        return {OptionsItemKind::Quality, clamped, 0};
    }
    if (row == kStructureRow) {
        return {OptionsItemKind::Structure, clamped, 0};
    }
    if (row >= kFirstBindingRow && row < kResetRow) {
        return {OptionsItemKind::Binding, row - kFirstBindingRow, clamped};
    }
    return {row == kResetRow ? OptionsItemKind::ResetKeys : OptionsItemKind::Close, 0, 0};
}

/**
 * @brief Donne la position flat d'un élément dans l'ordre de navigation.
 * @param item Élément valide.
 * @return Index de 0 à itemCount() - 1.
 */
std::size_t OptionsMenuController::flatIndex(OptionsItem item) const noexcept {
    const std::size_t languages = settings::languageChoices(includePseudo_).size();
    const std::size_t bindings =
        languages + kOptionsAmbienceCount + kOptionsQualityCount + kOptionsStructureCount;
    switch (item.kind) {
    case OptionsItemKind::Language:
        return item.index;
    case OptionsItemKind::Ambience:
        return languages + item.index;
    case OptionsItemKind::Quality:
        return languages + kOptionsAmbienceCount + item.index;
    case OptionsItemKind::Structure:
        return languages + kOptionsAmbienceCount + kOptionsQualityCount + item.index;
    case OptionsItemKind::Binding:
        return bindings + item.index * kSlotsPerAction + item.slot;
    case OptionsItemKind::ResetKeys:
        return bindings + kActionCount * kSlotsPerAction;
    case OptionsItemKind::Close:
        break;
    }
    return bindings + kActionCount * kSlotsPerAction + 1;
}

/**
 * @brief Donne le nombre d'éléments interactifs.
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
 * @brief Place le focus sur une ligne, sur la pastille choisie pour les lignes de choix.
 * @param row Ligne de destination.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::focusRow(std::size_t row, const settings::Settings &settings) noexcept {
    focusRow_ = std::min(row, kOptionsRowCount - 1);
    if (focusRow_ == kLanguageRow) {
        focusColumn_ = choiceIndex(settings::languageChoices(includePseudo_), settings.language);
    } else if (focusRow_ == kAmbienceRow) {
        focusColumn_ = choiceIndex(settings::ambienceChoices(), settings.ambience);
    } else if (focusRow_ == kQualityRow) {
        focusColumn_ = choiceIndex(settings::qualityChoices(), settings.quality);
    } else if (focusRow_ == kStructureRow) {
        focusColumn_ = choiceIndex(settings::structureStyleChoices(), settings.structureStyle);
    } else {
        focusColumn_ = std::min(focusColumn_, rowSize(focusRow_) - 1);
    }
}

/**
 * @brief Trouve l'élément sous le pointeur.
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
    for (std::size_t index = 0; index < itemCount(); ++index) {
        const OptionsItem item = itemFromFlat(index);
        if (optionsItemBounds(layout, item).contains(pointer)) {
            return item;
        }
    }
    return std::nullopt;
}

/**
 * @brief Applique l'effet d'un élément activé au clic ou au clavier.
 * @param item Élément activé.
 * @param settings Réglages modifiés en place.
 * @param events Conséquences de l'image, complétées sur place.
 * @return Aucun (void).
 */
void OptionsMenuController::activate(OptionsItem item, settings::Settings &settings,
                                     OptionsMenuEvents &events) {
    // Le focus clavier suit l'élément activé, pour enchaîner au clavier après un clic.
    const std::size_t flat = flatIndex(item);
    std::size_t start = 0;
    for (std::size_t row = 0; row < kOptionsRowCount; ++row) {
        if (flat < start + rowSize(row)) {
            focusRow_ = row;
            focusColumn_ = flat - start;
            break;
        }
        start += rowSize(row);
    }
    switch (item.kind) {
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
 * @param settings Réglages modifiés en place.
 * @param events Conséquences de l'image, complétées sur place.
 * @return Aucun (void).
 */
void OptionsMenuController::handleNavigation(settings::KeyChord chord, settings::Settings &settings,
                                             OptionsMenuEvents &events) {
    using settings::Key;
    if (chord.key == Key::Escape) {
        close();
        events.closed = true;
        return;
    }
    if (chord.control) {
        return;
    }
    switch (chord.key) {
    case Key::Up:
        focusRow((focusRow_ + kOptionsRowCount - 1) % kOptionsRowCount, settings);
        break;
    case Key::Down:
    case Key::Tab:
        focusRow((focusRow_ + 1) % kOptionsRowCount, settings);
        break;
    case Key::Left:
        focusColumn_ = focusColumn_ > 0 ? focusColumn_ - 1 : 0;
        break;
    case Key::Right:
        focusColumn_ = std::min(focusColumn_ + 1, rowSize(focusRow_) - 1);
        break;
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
    view_.keyboardFocus = keyboardFocus_;
    view_.capturing = capturing_;
    view_.capturePulse =
        0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * pulseSeconds_ / kOptionsCapturePulsePeriod);
    view_.notice = notice_;
    view_.itemCount = itemCount();
    const OptionsItem focused = itemAt(focusRow_, focusColumn_);
    const auto languages = settings::languageChoices(includePseudo_);
    for (std::size_t index = 0; index < view_.itemCount; ++index) {
        const OptionsItem item = itemFromFlat(index);
        auto &entry = view_.items[index];
        entry = {};
        entry.item = item;
        entry.bounds = optionsItemBounds(layout, item);
        entry.scale = springs_[index].value;
        entry.hovered = hovered_ == item;
        entry.focused = focused == item;
        entry.capturing = capturing_ == item;
        switch (item.kind) {
        case OptionsItemKind::Language:
            entry.selected = languages[item.index] == settings.language;
            entry.labelKey = settings::languageLabelKey(languages[item.index]);
            break;
        case OptionsItemKind::Ambience: {
            const auto value = settings::ambienceChoices()[item.index];
            entry.selected = value == settings.ambience;
            entry.labelKey = settings::ambienceLabelKey(value);
            break;
        }
        case OptionsItemKind::Quality: {
            const auto value = settings::qualityChoices()[item.index];
            entry.selected = value == settings.quality;
            entry.labelKey = settings::qualityLabelKey(value);
            break;
        }
        case OptionsItemKind::Structure: {
            const auto value = settings::structureStyleChoices()[item.index];
            entry.selected = value == settings.structureStyle;
            entry.labelKey = settings::structureStyleLabelKey(value);
            break;
        }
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
        case OptionsItemKind::Close:
            entry.labelKey = kCloseKey;
            break;
        }
    }
}

} // namespace tinytracks::ui
