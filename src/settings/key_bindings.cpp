/**
 * @file key_bindings.cpp
 * @brief Implémente les tables de noms stables des touches et actions, les libellés et
 *        l'échange doux des affectations.
 */
#include "settings/key_bindings.hpp"

#include <algorithm>
#include <utility>

namespace {

using tinytracks::settings::Action;
using tinytracks::settings::Key;

/** @brief Description stable et affichable d'une touche. */
struct KeyInfo {
    /** @brief Touche décrite, égale à son rang dans kKeyInfos. */
    Key key;
    /** @brief Nom stable ASCII écrit dans settings.json. */
    std::string_view name;
    /** @brief Texte affiché tel quel, vide si la touche a une clé de traduction. */
    std::string_view glyph;
    /** @brief Clé de traduction du libellé, vide si la touche s'affiche par son glyphe. */
    std::string_view labelKey;
};

/** @brief Table des touches dans l'ordre exact de l'énumération Key. */
constexpr std::array<KeyInfo, tinytracks::settings::kKeyCount> kKeyInfos{{
    {Key::A, "a", "A", ""},
    {Key::B, "b", "B", ""},
    {Key::C, "c", "C", ""},
    {Key::D, "d", "D", ""},
    {Key::E, "e", "E", ""},
    {Key::F, "f", "F", ""},
    {Key::G, "g", "G", ""},
    {Key::H, "h", "H", ""},
    {Key::I, "i", "I", ""},
    {Key::J, "j", "J", ""},
    {Key::K, "k", "K", ""},
    {Key::L, "l", "L", ""},
    {Key::M, "m", "M", ""},
    {Key::N, "n", "N", ""},
    {Key::O, "o", "O", ""},
    {Key::P, "p", "P", ""},
    {Key::Q, "q", "Q", ""},
    {Key::R, "r", "R", ""},
    {Key::S, "s", "S", ""},
    {Key::T, "t", "T", ""},
    {Key::U, "u", "U", ""},
    {Key::V, "v", "V", ""},
    {Key::W, "w", "W", ""},
    {Key::X, "x", "X", ""},
    {Key::Y, "y", "Y", ""},
    {Key::Z, "z", "Z", ""},
    {Key::Digit0, "0", "0", ""},
    {Key::Digit1, "1", "1", ""},
    {Key::Digit2, "2", "2", ""},
    {Key::Digit3, "3", "3", ""},
    {Key::Digit4, "4", "4", ""},
    {Key::Digit5, "5", "5", ""},
    {Key::Digit6, "6", "6", ""},
    {Key::Digit7, "7", "7", ""},
    {Key::Digit8, "8", "8", ""},
    {Key::Digit9, "9", "9", ""},
    {Key::Up, "up", "", "ui.key.up"},
    {Key::Down, "down", "", "ui.key.down"},
    {Key::Left, "left", "", "ui.key.left"},
    {Key::Right, "right", "", "ui.key.right"},
    {Key::Space, "space", "", "ui.key.space"},
    {Key::Enter, "enter", "", "ui.key.enter"},
    {Key::Tab, "tab", "", "ui.key.tab"},
    {Key::Backspace, "backspace", "", "ui.key.backspace"},
    {Key::Delete, "delete", "", "ui.key.delete"},
    {Key::Insert, "insert", "", "ui.key.insert"},
    {Key::Home, "home", "", "ui.key.home"},
    {Key::End, "end", "", "ui.key.end"},
    {Key::PageUp, "page_up", "", "ui.key.page_up"},
    {Key::PageDown, "page_down", "", "ui.key.page_down"},
    {Key::F1, "f1", "F1", ""},
    {Key::F2, "f2", "F2", ""},
    {Key::F3, "f3", "F3", ""},
    {Key::F4, "f4", "F4", ""},
    {Key::F5, "f5", "F5", ""},
    {Key::F6, "f6", "F6", ""},
    {Key::F7, "f7", "F7", ""},
    {Key::F8, "f8", "F8", ""},
    {Key::F9, "f9", "F9", ""},
    {Key::F10, "f10", "F10", ""},
    {Key::F11, "f11", "F11", ""},
    {Key::F12, "f12", "F12", ""},
    {Key::Minus, "minus", "-", ""},
    {Key::Equal, "equal", "=", ""},
    {Key::Comma, "comma", ",", ""},
    {Key::Period, "period", ".", ""},
    {Key::Slash, "slash", "/", ""},
    {Key::Semicolon, "semicolon", ";", ""},
    {Key::Apostrophe, "apostrophe", "'", ""},
    {Key::LeftBracket, "left_bracket", "[", ""},
    {Key::RightBracket, "right_bracket", "]", ""},
    {Key::Backslash, "backslash", "\\", ""},
    {Key::Grave, "grave", "`", ""},
    {Key::Escape, "escape", "", "ui.key.escape"},
    {Key::Shift, "shift", "", "ui.key.shift"},
    {Key::Control, "control", "", "ui.key.control"},
    {Key::Alt, "alt", "", "ui.key.alt"},
}};

/**
 * @brief Vérifie à la compilation que chaque ligne de kKeyInfos est à son rang.
 * @param none Aucun paramètre.
 * @return Vrai si la table suit exactement l'ordre de Key.
 */
constexpr bool keyTableOrdered() noexcept {
    for (std::size_t index = 0; index < kKeyInfos.size(); ++index) {
        if (static_cast<std::size_t>(kKeyInfos[index].key) != index) {
            return false;
        }
    }
    return true;
}

static_assert(keyTableOrdered(), "kKeyInfos doit suivre l'ordre de Key");

/** @brief Description stable d'une action réaffectable. */
struct ActionInfo {
    /** @brief Action décrite, égale à son rang dans kActionInfos. */
    Action action;
    /** @brief Nom stable ASCII écrit dans settings.json. */
    std::string_view name;
    /** @brief Clé de traduction du libellé affiché dans le menu Options. */
    std::string_view labelKey;
};

/** @brief Table des actions dans l'ordre de l'énumération Action, qui est l'ordre du menu. */
constexpr std::array<ActionInfo, tinytracks::settings::kActionCount> kActionInfos{{
    {Action::Rotate, "rotate", "ui.options.action.rotate"},
    {Action::Remove, "remove", "ui.options.action.remove"},
    {Action::RecenterCamera, "recenter_camera", "ui.options.action.recenter_camera"},
    {Action::TrainAccelerate, "train_accelerate", "ui.options.action.train_accelerate"},
    {Action::TrainDecelerate, "train_decelerate", "ui.options.action.train_decelerate"},
    {Action::TrainStop, "train_stop", "ui.options.action.train_stop"},
    {Action::Copy, "copy", "ui.options.action.copy"},
    {Action::Paste, "paste", "ui.options.action.paste"},
    {Action::Undo, "undo", "ui.options.action.undo"},
    {Action::Redo, "redo", "ui.options.action.redo"},
    {Action::Contemplate, "contemplate", "ui.options.action.contemplate"},
    {Action::OverviewCamera, "overview_camera", "ui.options.action.overview_camera"},
}};

/** @brief Actions dans l'ordre d'affichage, exposées par allActions. */
constexpr std::array<Action, tinytracks::settings::kActionCount> kAllActions{
    Action::Rotate,
    Action::Remove,
    Action::RecenterCamera,
    Action::TrainAccelerate,
    Action::TrainDecelerate,
    Action::TrainStop,
    Action::Copy,
    Action::Paste,
    Action::Undo,
    Action::Redo,
    Action::Contemplate,
    Action::OverviewCamera,
};

/** @brief Préfixe stable du modificateur Ctrl dans une combinaison écrite. */
constexpr std::string_view kControlPrefix{"control+"};

/**
 * @brief Donne la table par défaut des affectations.
 * @param none Aucun paramètre.
 * @return Emplacements par défaut de chaque action, dans l'ordre de Action.
 */
constexpr std::array<tinytracks::settings::ActionChords, tinytracks::settings::kActionCount>
defaultTable() noexcept {
    using tinytracks::settings::KeyChord;
    std::array<tinytracks::settings::ActionChords, tinytracks::settings::kActionCount> table{};
    table[static_cast<std::size_t>(Action::Rotate)] = {KeyChord{Key::E, false}, std::nullopt};
    table[static_cast<std::size_t>(Action::Remove)] = {KeyChord{Key::Delete, false},
                                                       KeyChord{Key::Backspace, false}};
    table[static_cast<std::size_t>(Action::RecenterCamera)] = {KeyChord{Key::R, false},
                                                               std::nullopt};
    table[static_cast<std::size_t>(Action::TrainAccelerate)] = {KeyChord{Key::Up, false},
                                                                std::nullopt};
    table[static_cast<std::size_t>(Action::TrainDecelerate)] = {KeyChord{Key::Down, false},
                                                                std::nullopt};
    table[static_cast<std::size_t>(Action::TrainStop)] = {KeyChord{Key::Space, false},
                                                          std::nullopt};
    table[static_cast<std::size_t>(Action::Copy)] = {KeyChord{Key::C, true}, std::nullopt};
    table[static_cast<std::size_t>(Action::Paste)] = {KeyChord{Key::V, true}, std::nullopt};
    table[static_cast<std::size_t>(Action::Undo)] = {KeyChord{Key::Z, true}, std::nullopt};
    table[static_cast<std::size_t>(Action::Redo)] = {KeyChord{Key::Y, true}, std::nullopt};
    table[static_cast<std::size_t>(Action::Contemplate)] = {KeyChord{Key::V, false}, std::nullopt};
    table[static_cast<std::size_t>(Action::OverviewCamera)] = {KeyChord{Key::Home, false},
                                                               std::nullopt};
    return table;
}

/**
 * @brief Indique si une valeur d'action appartient à l'énumération.
 * @param action Valeur examinée, éventuellement convertie depuis un entier.
 * @return Vrai si la valeur est une action connue.
 */
constexpr bool knownAction(Action action) noexcept {
    return static_cast<std::size_t>(action) < tinytracks::settings::kActionCount;
}

} // namespace

/** @brief Réglages du joueur, séparés des données de monde. */
namespace tinytracks::settings {

/**
 * @brief Indique si une touche est réservée et ne peut pas être affectée.
 * @param key Touche examinée.
 * @return Vrai pour Échap, Maj, Ctrl, Alt et toute valeur hors énumération.
 */
bool isReservedKey(Key key) noexcept {
    return static_cast<std::size_t>(key) >= kKeyCount || key == Key::Escape || key == Key::Shift ||
           key == Key::Control || key == Key::Alt;
}

/**
 * @brief Indique si une combinaison est affectable.
 * @param chord Combinaison examinée.
 * @return Vrai si sa touche principale existe et n'est pas réservée.
 */
bool isAssignableChord(KeyChord chord) noexcept {
#ifdef __EMSCRIPTEN__
    // Sous le Web, le navigateur garde ces raccourcis pour lui (N7.2) : les refuser à l'affectation.
    if (isBrowserReservedChord(chord)) {
        return false;
    }
#endif
    return !isReservedKey(chord.key);
}

/**
 * @brief Indique si un navigateur intercepte une combinaison avant la page.
 * @param chord Combinaison examinée.
 * @return Vrai pour Ctrl+W (fermer l'onglet), Ctrl+T, Ctrl+N (nouvel onglet ou fenêtre),
 *         Ctrl+Tab (onglet suivant), F5 (recharger), F11 (plein écran) et F12 (outils).
 */
bool isBrowserReservedChord(KeyChord chord) noexcept {
    if (chord.control) {
        return chord.key == Key::W || chord.key == Key::T || chord.key == Key::N ||
               chord.key == Key::Tab;
    }
    return chord.key == Key::F5 || chord.key == Key::F11 || chord.key == Key::F12;
}

/**
 * @brief Donne le nom stable ASCII d'une touche, utilisé dans settings.json.
 * @param key Touche connue.
 * @return Nom snake_case, vide si inconnue.
 */
std::string_view keyName(Key key) noexcept {
    const auto index = static_cast<std::size_t>(key);
    return index < kKeyInfos.size() ? kKeyInfos[index].name : std::string_view{};
}

/**
 * @brief Retrouve une touche d'après son nom stable, sensible à la casse.
 * @param name Nom stable ASCII.
 * @return Touche correspondante, réservées comprises, ou absence si le nom est inconnu.
 */
std::optional<Key> parseKey(std::string_view name) noexcept {
    const auto found = std::ranges::find(kKeyInfos, name, &KeyInfo::name);
    if (name.empty() || found == kKeyInfos.end()) {
        return std::nullopt;
    }
    return found->key;
}

/**
 * @brief Écrit une combinaison sous sa forme stable : « control+c » ou « delete ».
 * @param chord Combinaison à écrire.
 * @return Forme stable, vide si la touche est inconnue.
 */
std::string chordName(KeyChord chord) {
    const auto name = keyName(chord.key);
    if (name.empty()) {
        return {};
    }
    return chord.control ? std::string(kControlPrefix) + std::string(name) : std::string(name);
}

/**
 * @brief Lit une combinaison écrite par chordName.
 * @param name Forme stable, préfixe « control+ » facultatif.
 * @return Combinaison, réservée ou non, ou absence si la forme est inconnue.
 */
std::optional<KeyChord> parseChord(std::string_view name) noexcept {
    const bool control = name.starts_with(kControlPrefix);
    if (control) {
        name.remove_prefix(kControlPrefix.size());
    }
    const auto key = parseKey(name);
    if (!key) {
        return std::nullopt;
    }
    return KeyChord{*key, control};
}

/**
 * @brief Donne le nom stable ASCII d'une action, utilisé dans settings.json.
 * @param action Action connue.
 * @return Nom snake_case, vide si inconnue.
 */
std::string_view actionName(Action action) noexcept {
    return knownAction(action) ? kActionInfos[static_cast<std::size_t>(action)].name
                               : std::string_view{};
}

/**
 * @brief Retrouve une action d'après son nom stable, sensible à la casse.
 * @param name Nom stable ASCII.
 * @return Action correspondante ou absence.
 */
std::optional<Action> parseAction(std::string_view name) noexcept {
    const auto found = std::ranges::find(kActionInfos, name, &ActionInfo::name);
    if (name.empty() || found == kActionInfos.end()) {
        return std::nullopt;
    }
    return found->action;
}

/**
 * @brief Donne la clé de traduction du libellé d'une action.
 * @param action Action connue.
 * @return Clé « ui.options.action.<nom> », vide si l'action est inconnue.
 */
std::string_view actionLabelKey(Action action) noexcept {
    return knownAction(action) ? kActionInfos[static_cast<std::size_t>(action)].labelKey
                               : std::string_view{};
}

/**
 * @brief Donne la clé de traduction du libellé d'une touche nommée ; sert aux tests de
 *        complétude des catalogues (chordLabel lit la même table).
 * @param key Touche examinée.
 * @return Clé « ui.key.<nom> », ou absence pour les touches affichées par leur glyphe.
 */
std::optional<std::string_view> keyLabelKey(Key key) noexcept {
    const auto index = static_cast<std::size_t>(key);
    if (index >= kKeyInfos.size() || kKeyInfos[index].labelKey.empty()) {
        return std::nullopt;
    }
    return kKeyInfos[index].labelKey;
}

/**
 * @brief Compose le libellé affichable d'une combinaison dans la langue active.
 * @param chord Combinaison à décrire.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @return Libellé tel que « Ctrl+C », « Suppr » ou « Flèche haut ».
 */
std::string chordLabel(KeyChord chord, const i18n::Catalogs &catalogs) {
    return chordLabel(chord, catalogs, KeyGlyphProvider{});
}

/**
 * @brief Compose le libellé d'une combinaison selon la disposition réelle du clavier.
 * @param chord Combinaison à décrire.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @return Libellé tel que « Ctrl+A » sur un clavier AZERTY pour la position Key::Q.
 */
std::string chordLabel(KeyChord chord, const i18n::Catalogs &catalogs,
                       const KeyGlyphProvider &glyphs) {
    const auto index = static_cast<std::size_t>(chord.key);
    if (index >= kKeyInfos.size()) {
        return {};
    }
    const auto &info = kKeyInfos[index];
    std::string label;
    if (!info.labelKey.empty()) {
        label = std::string(catalogs.text(info.labelKey));
    } else {
        // Une touche à glyphe s'affiche selon la disposition réelle si la plateforme la connaît.
        std::optional<std::string> local;
        if (glyphs) {
            local = glyphs(chord.key);
        }
        label = local && !local->empty() ? std::move(*local) : std::string(info.glyph);
    }
    if (chord.control) {
        label = std::string(catalogs.text("ui.key.control")) + "+" + label;
    }
    return label;
}

/**
 * @brief Remplit un modèle de traduction avec la touche courante d'une action.
 * @param templateKey Clé de traduction du modèle, contenant {key}.
 * @param chords Emplacements courants de l'action.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @return Texte formaté, ou le texte brut du modèle si le formatage échoue.
 */
std::string formatShortcut(std::string_view templateKey, const ActionChords &chords,
                           const i18n::Catalogs &catalogs, const KeyGlyphProvider &glyphs) {
    std::string key;
    const auto assigned = std::ranges::find_if(
        chords, [](const std::optional<KeyChord> &chord) { return chord.has_value(); });
    if (assigned != chords.end()) {
        key = chordLabel(**assigned, catalogs, glyphs);
    } else {
        key = std::string(catalogs.text(kUnboundLabelKey));
    }
    auto text = catalogs.format(templateKey, {{"key", std::move(key)}});
    return text ? std::move(*text) : std::string(catalogs.text(templateKey));
}

/**
 * @brief Énumère les actions réaffectables dans l'ordre d'affichage du menu.
 * @param none Aucun paramètre.
 * @return Vue sur un tableau statique des kActionCount actions.
 */
std::span<const Action> allActions() noexcept {
    return kAllActions;
}

/**
 * @brief Construit les affectations par défaut du jeu.
 * @param none Aucun paramètre.
 * @return Aucun (constructeur).
 */
KeyBindings::KeyBindings() noexcept : table_(defaultTable()) {
}

/**
 * @brief Donne les affectations par défaut.
 * @param none Aucun paramètre.
 * @return Affectations par défaut.
 */
KeyBindings KeyBindings::defaults() noexcept {
    return KeyBindings{};
}

/**
 * @brief Consulte les combinaisons d'une action.
 * @param action Action connue.
 * @return Copie des deux emplacements ; vides pour une action inconnue.
 */
ActionChords KeyBindings::chords(Action action) const noexcept {
    return knownAction(action) ? table_[static_cast<std::size_t>(action)] : ActionChords{};
}

/**
 * @brief Trouve l'action affectée à une combinaison ; point d'inspection des tests.
 * @param chord Combinaison appuyée, avec l'état exact de Ctrl.
 * @return Action affectée, ou absence.
 */
std::optional<Action> KeyBindings::actionFor(KeyChord chord) const noexcept {
    for (std::size_t index = 0; index < table_.size(); ++index) {
        if (std::ranges::find(table_[index], std::optional<KeyChord>{chord}) !=
            table_[index].end()) {
            return static_cast<Action>(index);
        }
    }
    return std::nullopt;
}

/**
 * @brief Affecte une combinaison à un emplacement, avec échange doux en cas de conflit.
 * @param action Action à modifier.
 * @param slot Emplacement, 0 (principal) ou 1 (secondaire).
 * @param chord Nouvelle combinaison, non réservée.
 * @return Conséquence de l'affectation, ou erreur sans aucune modification.
 */
std::expected<BindingChange, BindingError> KeyBindings::assign(Action action, std::size_t slot,
                                                               KeyChord chord) noexcept {
    if (!knownAction(action)) {
        return std::unexpected(BindingError::InvalidKey);
    }
    if (slot >= kSlotsPerAction) {
        return std::unexpected(BindingError::InvalidSlot);
    }
    if (isReservedKey(chord.key)) {
        return std::unexpected(BindingError::ReservedKey);
    }
    auto &target = table_[static_cast<std::size_t>(action)][slot];
    BindingChange change{};
    if (target == chord) {
        return change;
    }
    const std::optional<KeyChord> previous = target;
    for (std::size_t owner = 0; owner < table_.size(); ++owner) {
        for (std::size_t ownerSlot = 0; ownerSlot < kSlotsPerAction; ++ownerSlot) {
            if (table_[owner][ownerSlot] == chord) {
                // Échange doux : l'ancien détenteur reprend la combinaison libérée.
                table_[owner][ownerSlot] = previous;
                change.displaced = static_cast<Action>(owner);
                change.displacedSlot = ownerSlot;
                change.displacedReceived = previous;
            }
        }
    }
    target = chord;
    return change;
}

/**
 * @brief Vide un emplacement : l'action n'y répond plus à aucune touche.
 * @param action Action à modifier.
 * @param slot Emplacement, 0 ou 1.
 * @return Succès, ou erreur sans aucune modification.
 */
std::expected<void, BindingError> KeyBindings::clear(Action action, std::size_t slot) noexcept {
    if (!knownAction(action)) {
        return std::unexpected(BindingError::InvalidKey);
    }
    if (slot >= kSlotsPerAction) {
        return std::unexpected(BindingError::InvalidSlot);
    }
    table_[static_cast<std::size_t>(action)][slot].reset();
    return {};
}

/**
 * @brief Rend à toutes les actions leurs combinaisons par défaut.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void KeyBindings::resetAll() noexcept {
    table_ = defaultTable();
}

/**
 * @brief Remplace toutes les affectations après contrôle de l'invariant.
 * @param table Emplacements de chaque action, dans l'ordre de Action.
 * @return Succès, ReservedKey pour une touche réservée ou inconnue, Conflict pour un doublon ;
 *         aucune modification en cas d'erreur.
 */
std::expected<void, BindingError>
KeyBindings::replaceAll(const std::array<ActionChords, kActionCount> &table) noexcept {
    for (const auto &chords : table) {
        for (const auto &chord : chords) {
            if (chord && isReservedKey(chord->key)) {
                return std::unexpected(BindingError::ReservedKey);
            }
        }
    }
    if (hasConflict(table)) {
        return std::unexpected(BindingError::Conflict);
    }
    table_ = table;
    return {};
}

/**
 * @brief Indique si une table contient deux fois la même combinaison.
 * @param table Emplacements de chaque action.
 * @return Vrai en cas de doublon entre ou dans les actions.
 */
bool KeyBindings::hasConflict(const std::array<ActionChords, kActionCount> &table) noexcept {
    std::array<std::optional<KeyChord>, kActionCount * kSlotsPerAction> seen{};
    std::size_t count = 0;
    for (const auto &chords : table) {
        for (const auto &chord : chords) {
            if (!chord) {
                continue;
            }
            if (std::ranges::find(seen, chord) != seen.end()) {
                return true;
            }
            seen[count++] = chord;
        }
    }
    return false;
}

/**
 * @brief Consulte toute la table, par exemple pour la sérialiser.
 * @param none Aucun paramètre.
 * @return Référence valable tant que l'objet existe et n'est pas modifié.
 */
const std::array<ActionChords, kActionCount> &KeyBindings::table() const noexcept {
    return table_;
}

} // namespace tinytracks::settings
