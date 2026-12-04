/**
 * @file options_menu.cpp
 * @brief Implémente le contrôleur du menu Options : grille de navigation, onglets, listes
 *        déroulantes, capture de touche, commandes de circuit et animations, sans aucun appel
 *        graphique.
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
using tinytracks::ui::kOptionsCircuitPerRow;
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
/** @brief Ligne de navigation des saisons (Graphismes, N4.3). */
constexpr std::size_t kSeasonRow{5};
/** @brief Ligne de navigation des qualités (Graphismes). */
constexpr std::size_t kQualityRow{6};
/** @brief Ligne de navigation des styles d'ouvrage (Graphismes). */
constexpr std::size_t kStructureRow{7};
/** @brief Ligne de navigation du flou de profondeur (Graphismes). */
constexpr std::size_t kDepthBlurRow{8};
/** @brief Ligne de navigation Enregistrer / Charger (Général, section Circuit). */
constexpr std::size_t kCircuitRow{9};
/** @brief Ligne de navigation Circuit vide / Démonstration (Général, section Circuit). */
constexpr std::size_t kCircuitResetRow{10};
/** @brief Première ligne de navigation des touches, une par action (Touches). */
constexpr std::size_t kFirstBindingRow{11};
/** @brief Ligne de navigation du bouton « Réinitialiser les touches » (Touches). */
constexpr std::size_t kResetRow{kFirstBindingRow + kActionCount};
/** @brief Ligne de navigation du bouton Fermer, dernière ligne de chaque onglet. */
constexpr std::size_t kCloseRow{kResetRow + 1};

static_assert(kCloseRow + 1 == tinytracks::ui::kOptionsRowCount, "rows match the public count");

/** @brief Lignes de l'onglet Général, dans l'ordre de navigation. */
constexpr std::array<std::size_t, 5> kGeneralRows{kTabsRow, kLanguageRow, kCircuitRow,
                                                  kCircuitResetRow, kCloseRow};

/** @brief Lignes de l'onglet Graphismes, dans l'ordre de navigation. */
constexpr std::array<std::size_t, 9> kGraphicsRows{kTabsRow,      kAmbienceRow,  kDayLengthRow,
                                                   kWeatherRow,   kSeasonRow,    kQualityRow,
                                                   kStructureRow, kDepthBlurRow, kCloseRow};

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
    kLanguageRow, kAmbienceRow, kDayLengthRow, kWeatherRow, kSeasonRow, kQualityRow};

/**
 * @brief Donne la liste déroulante d'une ligne de navigation.
 * @param row Ligne globale.
 * @return Liste de la ligne, ou absence.
 */
constexpr std::optional<OptionsDropdown> dropdownOfRow(std::size_t row) noexcept {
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
 * @brief Situe un élément dans la grille de navigation globale ; une entrée de liste est
 *        rattachée au champ de sa liste.
 * @param item Élément valide.
 * @return Ligne et colonne de l'élément.
 */
constexpr RowColumn locateItem(OptionsItem item) noexcept {
    switch (item.kind) {
    case OptionsItemKind::Tab:
        return {kTabsRow, item.index};
    case OptionsItemKind::Dropdown:
    case OptionsItemKind::DropdownEntry:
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
        return {kCircuitRow + item.index / kOptionsCircuitPerRow,
                item.index % kOptionsCircuitPerRow};
    case OptionsItemKind::Close:
        break;
    }
    return {kCloseRow, 0};
}

/**
 * @brief Donne le nombre d'éléments d'une ligne navigable.
 * @param row Ligne, de 0 à kOptionsRowCount - 1.
 * @return Nombre de colonnes de la ligne.
 */
constexpr std::size_t rowSize(std::size_t row) noexcept {
    if (row == kTabsRow) {
        return tinytracks::ui::kOptionsTabCount;
    }
    if (row == kStructureRow) {
        return tinytracks::ui::kOptionsStructureCount;
    }
    if (row == kCircuitRow || row == kCircuitResetRow) {
        return kOptionsCircuitPerRow;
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
constexpr OptionsItem itemAt(std::size_t row, std::size_t column) noexcept {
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
        return {OptionsItemKind::Circuit, (row - kCircuitRow) * kOptionsCircuitPerRow + clamped, 0};
    }
    if (row >= kFirstBindingRow && row < kResetRow) {
        return {OptionsItemKind::Binding, row - kFirstBindingRow, clamped};
    }
    return {row == kResetRow ? OptionsItemKind::ResetKeys : OptionsItemKind::Close, 0, 0};
}

/**
 * @brief Donne la position d'un élément dans l'ordre de navigation de tous les onglets.
 * @param item Élément de la grille (pas une entrée de liste).
 * @return Index de 0 à kOptionsNavigableCount - 1.
 */
constexpr std::size_t flatIndex(OptionsItem item) noexcept {
    const RowColumn position = locateItem(item);
    std::size_t start = 0;
    for (std::size_t row = 0; row < position.row; ++row) {
        start += rowSize(row);
    }
    return start + position.column;
}

static_assert(flatIndex({OptionsItemKind::Close, 0, 0}) + 1 ==
                  tinytracks::ui::kOptionsNavigableCount,
              "the navigation grid matches the public count");

/**
 * @brief Donne l'élément d'une position dans l'ordre de navigation.
 * @param index Position de 0 à kOptionsNavigableCount - 1.
 * @return Élément correspondant.
 */
constexpr OptionsItem itemFromFlat(std::size_t index) noexcept {
    std::size_t remaining = index;
    for (std::size_t row = 0; row < tinytracks::ui::kOptionsRowCount; ++row) {
        const std::size_t size = rowSize(row);
        if (remaining < size) {
            return itemAt(row, remaining);
        }
        remaining -= size;
    }
    return {OptionsItemKind::Close, 0, 0};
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
 * @brief Décrit une entrée de liste déroulante : son libellé et si elle est la valeur courante.
 * @param dropdown Liste de l'entrée.
 * @param entry Rang du choix dans la liste, valide.
 * @param current Réglages courants.
 * @param includePseudo Vrai si la pseudo-locale est proposée.
 * @return Clé de traduction du libellé et vrai pour la valeur courante.
 */
std::pair<std::string_view, bool> describeChoice(OptionsDropdown dropdown, std::size_t entry,
                                                 const tinytracks::settings::Settings &current,
                                                 bool includePseudo) noexcept {
    namespace settings = tinytracks::settings;
    switch (dropdown) {
    case OptionsDropdown::Ambience: {
        const auto value = settings::ambienceChoices()[entry];
        return {settings::ambienceLabelKey(value), value == current.ambience};
    }
    case OptionsDropdown::DayLength: {
        const auto value = settings::dayLengthChoices()[entry];
        return {settings::dayLengthLabelKey(value), value == current.dayLength};
    }
    case OptionsDropdown::Weather: {
        const auto value = settings::weatherChoices()[entry];
        return {settings::weatherLabelKey(value), value == current.weather};
    }
    case OptionsDropdown::Season: {
        const auto value = settings::seasonChoices()[entry];
        return {settings::seasonLabelKey(value), value == current.season};
    }
    case OptionsDropdown::Quality: {
        const auto value = settings::qualityChoices()[entry];
        return {settings::qualityLabelKey(value), value == current.quality};
    }
    case OptionsDropdown::Language:
        break;
    }
    const auto value = settings::languageChoices(includePseudo)[entry];
    return {settings::languageLabelKey(value), value == current.language};
}

/**
 * @brief Remplace un réglage par une valeur choisie.
 * @tparam Value Type du réglage.
 * @param field Réglage modifié en place.
 * @param value Valeur choisie.
 * @return Vrai si le réglage a changé.
 */
template <typename Value> bool assignChoice(Value &field, Value value) noexcept {
    if (field == value) {
        return false;
    }
    field = value;
    return true;
}

/**
 * @brief Applique le choix d'une entrée de liste déroulante aux réglages.
 * @param dropdown Liste de l'entrée.
 * @param entry Rang du choix dans la liste, valide.
 * @param settings Réglages modifiés en place.
 * @param includePseudo Vrai si la pseudo-locale est proposée.
 * @return Vrai si le réglage a changé.
 */
bool applyChoice(OptionsDropdown dropdown, std::size_t entry,
                 tinytracks::settings::Settings &settings, bool includePseudo) noexcept {
    namespace choices = tinytracks::settings;
    switch (dropdown) {
    case OptionsDropdown::Ambience:
        return assignChoice(settings.ambience, choices::ambienceChoices()[entry]);
    case OptionsDropdown::DayLength:
        return assignChoice(settings.dayLength, choices::dayLengthChoices()[entry]);
    case OptionsDropdown::Weather:
        return assignChoice(settings.weather, choices::weatherChoices()[entry]);
    case OptionsDropdown::Season:
        return assignChoice(settings.season, choices::seasonChoices()[entry]);
    case OptionsDropdown::Quality:
        return assignChoice(settings.quality, choices::qualityChoices()[entry]);
    case OptionsDropdown::Language:
        break;
    }
    return assignChoice(settings.language, choices::languageChoices(includePseudo)[entry]);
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
        // Le panneau dessiné suit la hauteur de l'onglet actif : un clic sous lui est extérieur.
        const Rect drawn{layout.panel.x, layout.panel.y, layout.panel.width,
                         layout.tabPanelHeights[tabIndex(tab_)]};
        const bool inside = drawn.contains(input.pointer);
        if (input.pressed) {
            keyboardFocus_ = false;
            // Seules les entrées de la liste dépliée sont visées tant qu'elle est ouverte.
            const bool onEntry = hit && hit->kind == OptionsItemKind::DropdownEntry;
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
        if (hovered_ && hovered_->kind == OptionsItemKind::DropdownEntry && !keyboardFocus_) {
            dropdownHighlight_ = hovered_->slot;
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
    for (std::size_t index = 0; index < springs_.size(); ++index) {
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
 * @brief Indique si un élément de la grille est visible et interactif dans l'onglet actif.
 * @param item Élément de la grille (les entrées de liste sont traitées à part).
 * @return Vrai pour les languettes, Fermer et le contenu de l'onglet actif.
 */
bool OptionsMenuController::isItemVisible(OptionsItem item) const noexcept {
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
 * @brief Place le focus sur une ligne : segment courant, onglet actif ou champ de liste.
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
        const auto list = static_cast<std::size_t>(*dropdown_);
        for (std::size_t entry = 0; entry < layout.dropdownEntryCounts[list]; ++entry) {
            const OptionsItem item{OptionsItemKind::DropdownEntry, list, entry};
            if (optionsItemBounds(layout, item).contains(pointer)) {
                return item;
            }
        }
        if (layout.dropdownLists[list].contains(pointer)) {
            return std::nullopt;
        }
    }
    for (std::size_t index = 0; index < kOptionsNavigableCount; ++index) {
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
    case OptionsItemKind::DropdownEntry: {
        // Choisir une entrée replie sa liste.
        dropdown_.reset();
        const auto which = static_cast<OptionsDropdown>(item.index);
        if (applyChoice(which, item.slot, settings, includePseudo_)) {
            events.changed = true;
            events.languageChanged = which == OptionsDropdown::Language;
        }
        break;
    }
    case OptionsItemKind::Tab:
        if (item.index < kTabs.size()) {
            selectTab(kTabs[item.index]);
        }
        break;
    case OptionsItemKind::Structure:
        if (assignChoice(settings.structureStyle, settings::structureStyleChoices()[item.index])) {
            events.changed = true;
        }
        break;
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
            const std::size_t count = optionsDropdownEntryCount(*dropdown, includePseudo_);
            const std::size_t chosen = currentChoice(*dropdown, settings);
            const std::size_t next =
                right ? std::min(chosen + 1, count - 1) : (chosen > 0 ? chosen - 1 : 0);
            if (next != chosen) {
                activate(
                    {OptionsItemKind::DropdownEntry, static_cast<std::size_t>(*dropdown), next},
                    settings, events);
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
    case OptionsDropdown::Season:
        return choiceIndex(settings::seasonChoices(), settings.season);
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
    const std::size_t count = optionsDropdownEntryCount(*dropdown_, includePseudo_);
    switch (chord.key) {
    case Key::Up:
        dropdownHighlight_ = dropdownHighlight_ > 0 ? dropdownHighlight_ - 1 : 0;
        break;
    case Key::Down:
        dropdownHighlight_ = std::min(dropdownHighlight_ + 1, count - 1);
        break;
    case Key::Enter:
    case Key::Space:
        activate({OptionsItemKind::DropdownEntry, static_cast<std::size_t>(*dropdown_),
                  std::min(dropdownHighlight_, count - 1)},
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
 * @brief Complète l'apparence d'un élément d'après son état.
 * @param entry Apparence dont item et capturing sont déjà posés, complétée sur place.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void OptionsMenuController::describeItem(OptionsItemView &entry,
                                         const settings::Settings &settings) const noexcept {
    const OptionsItem &item = entry.item;
    switch (item.kind) {
    case OptionsItemKind::Tab:
        entry.selected = item.index == tabIndex(tab_);
        entry.labelKey = optionsTabLabelKey(kTabs[item.index]);
        break;
    case OptionsItemKind::Dropdown: {
        // Le champ montre la valeur courante de sa liste.
        const auto which = static_cast<OptionsDropdown>(item.index);
        entry.labelKey =
            describeChoice(which, currentChoice(which, settings), settings, includePseudo_).first;
        entry.selected = dropdown_ == which;
        break;
    }
    case OptionsItemKind::DropdownEntry: {
        const auto [labelKey, selected] = describeChoice(static_cast<OptionsDropdown>(item.index),
                                                         item.slot, settings, includePseudo_);
        entry.labelKey = labelKey;
        entry.selected = selected;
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
        const auto chord = settings.bindings.chords(settings::allActions()[item.index])[item.slot];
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
    view_.dropdown = dropdown_;
    // Le déroulé rebondit à l'ouverture et se replie sans dépassement.
    view_.dropdownProgress = dropdown_ ? easeOutBack(dropdownProgress_) : dropdownProgress_;
    view_.switchPosition = switchSpring_.value;
    const Rect &segment = layout.structureSegments[0];
    view_.segmentIndicator = {segment.x + segmentSpring_.value * segment.width, segment.y,
                              segment.width, segment.height};
    const OptionsItem focused = itemAt(focusRow_, focusColumn_);
    std::size_t count = 0;
    for (std::size_t index = 0; index < kOptionsNavigableCount; ++index) {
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
        describeItem(entry, settings);
    }
    // Entrées de la liste dépliée, en dernier : dessinées au-dessus des lignes.
    if (dropdown_) {
        const auto list = static_cast<std::size_t>(*dropdown_);
        for (std::size_t slot = 0; slot < layout.dropdownEntryCounts[list]; ++slot) {
            auto &entry = view_.items[count];
            ++count;
            entry = {};
            entry.item = {OptionsItemKind::DropdownEntry, list, slot};
            entry.bounds = optionsItemBounds(layout, entry.item);
            entry.hovered = hovered_ == entry.item;
            entry.focused = slot == dropdownHighlight_;
            describeItem(entry, settings);
        }
    }
    view_.itemCount = count;
}

} // namespace tinytracks::ui
