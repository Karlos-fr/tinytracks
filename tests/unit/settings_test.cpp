/**
 * @file settings_test.cpp
 * @brief Vérifie les touches réaffectables, leurs libellés selon la disposition du clavier, la
 *        table des codes Raylib, la lecture du clavier selon les affectations, la lecture stricte
 *        de settings.json et son stockage par les services de fichiers, sans GPU.
 */
#include "i18n/catalog_data.hpp"
#include "platform/common/file_services.hpp"
#include "platform/common/keyboard_bindings.hpp"
#include "settings/key_bindings.hpp"
#include "settings/settings.hpp"
#include "settings/settings_store.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {

using namespace tinytracks::settings;

/**
 * @brief Signale une condition de test non satisfaite.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Raccourci de construction d'une combinaison.
 * @param key Touche principale.
 * @param control Vrai si Ctrl est requis.
 * @return Combinaison correspondante.
 */
KeyChord chord(Key key, bool control = false) {
    return KeyChord{key, control};
}

/**
 * @brief Vérifie les affectations par défaut et les tables de noms.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testDefaults() {
    const auto bindings = KeyBindings::defaults();
    require(bindings.chords(Action::Rotate)[0] == chord(Key::E), "rotate E");
    require(!bindings.chords(Action::Rotate)[1], "rotate single key");
    require(bindings.chords(Action::Remove)[0] == chord(Key::Delete), "remove Delete");
    require(bindings.chords(Action::Remove)[1] == chord(Key::Backspace), "remove Backspace");
    require(bindings.chords(Action::RecenterCamera)[0] == chord(Key::R), "recenter R");
    require(bindings.chords(Action::TrainAccelerate)[0] == chord(Key::Up), "accelerate Up");
    require(bindings.chords(Action::TrainDecelerate)[0] == chord(Key::Down), "decelerate Down");
    require(bindings.chords(Action::TrainStop)[0] == chord(Key::Space), "stop Space");
    require(bindings.chords(Action::Copy)[0] == chord(Key::C, true), "copy Ctrl+C");
    require(bindings.chords(Action::Paste)[0] == chord(Key::V, true), "paste Ctrl+V");
    require(!KeyBindings::hasConflict(bindings.table()), "defaults without conflict");
    // Raccourcis gardés par le navigateur (N7.2) : reconnus partout, refusés seulement sous le Web.
    using tinytracks::settings::isBrowserReservedChord;
    require(isBrowserReservedChord(chord(Key::W, true)) &&
                isBrowserReservedChord(chord(Key::Tab, true)) &&
                isBrowserReservedChord(chord(Key::F11)),
            "browser shortcuts detected");
    require(!isBrowserReservedChord(chord(Key::W)) && !isBrowserReservedChord(chord(Key::Z, true)),
            "plain W and Ctrl+Z stay free");
    for (const auto action : tinytracks::settings::allActions()) {
        for (const auto &bound : bindings.chords(action)) {
            require(!bound || !isBrowserReservedChord(*bound), "defaults avoid browser shortcuts");
        }
    }
    require(bindings.actionFor(chord(Key::C, true)) == Action::Copy, "Ctrl+C triggers copy");
    require(!bindings.actionFor(chord(Key::C)), "C alone triggers nothing");
    require(!bindings.actionFor(chord(Key::E, true)), "Ctrl+E is not rotate");

    const Settings settings{};
    require(settings.language == LanguagePreference::System, "default language");
    require(settings.bindings.chords(Action::Contemplate)[0] == chord(Key::V) &&
                actionName(Action::Contemplate) == "contemplate",
            "V enters the contemplation mode by default");
    require(settings.ambience == Ambience::DayCycle && settings.dayLength == DayLength::Medium,
            "default ambience: day and night, ten-minute days");
    require(settings.quality == GraphicsQuality::High, "default quality");

    for (std::size_t index = 0; index < kKeyCount; ++index) {
        const auto key = static_cast<Key>(index);
        require(!keyName(key).empty() && parseKey(keyName(key)) == key, "key name round-trip");
        require(parseChord(chordName(chord(key, true))) == chord(key, true), "chord round-trip");
    }
    for (const Action action : allActions()) {
        require(parseAction(actionName(action)) == action, "action name round-trip");
    }
    require(allActions().size() == kActionCount, "all actions listed");
    require(!parseKey("E") && !parseKey("") && !parseKey("escape_key"), "unknown key names");
    require(!parseChord("ctrl+c") && !parseChord("control+") && !parseChord("control+nope"),
            "unknown chords");
    require(isReservedKey(Key::Escape) && isReservedKey(Key::Shift) &&
                isReservedKey(Key::Control) && isReservedKey(Key::Alt) && !isReservedKey(Key::E),
            "reserved keys");
}

/**
 * @brief Vérifie la réaffectation, l'échange doux, les refus et la réinitialisation.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testRebinding() {
    KeyBindings bindings;
    // Affectation libre.
    const auto free = bindings.assign(Action::Rotate, 0, chord(Key::Q));
    require(free && !free->displaced, "free key accepted");
    require(bindings.chords(Action::Rotate)[0] == chord(Key::Q), "rotate now Q");
    require(!bindings.actionFor(chord(Key::E)), "E released");

    // Conflit : R appartient au recentrage, qui reprend Q (échange doux).
    const auto swapped = bindings.assign(Action::Rotate, 0, chord(Key::R));
    require(swapped && swapped->displaced == Action::RecenterCamera, "conflict reported");
    require(swapped->displacedSlot == 0 && swapped->displacedReceived == chord(Key::Q),
            "displaced action receives the old key");
    require(bindings.chords(Action::RecenterCamera)[0] == chord(Key::Q), "recenter now Q");
    require(bindings.chords(Action::Rotate)[0] == chord(Key::R), "rotate now R");
    require(!KeyBindings::hasConflict(bindings.table()), "no duplicate after swap");

    // Conflit vers un emplacement vide : l'action déplacée perd sa touche.
    const auto taken = bindings.assign(Action::Rotate, 1, chord(Key::Space));
    require(taken && taken->displaced == Action::TrainStop && !taken->displacedReceived,
            "displaced action left unbound");
    require(!bindings.chords(Action::TrainStop)[0], "train stop unbound");

    // Échange interne : la combinaison occupait l'autre emplacement de la même action.
    const auto internal = bindings.assign(Action::Remove, 0, chord(Key::Backspace));
    require(internal && internal->displaced == Action::Remove, "internal swap reported");
    require(bindings.chords(Action::Remove)[0] == chord(Key::Backspace) &&
                bindings.chords(Action::Remove)[1] == chord(Key::Delete),
            "slots swapped");

    // Refus sans modification.
    const auto before = bindings;
    require(bindings.assign(Action::Copy, 0, chord(Key::Escape)).error() ==
                BindingError::ReservedKey,
            "escape reserved");
    require(bindings.assign(Action::Copy, 0, chord(Key::Shift)).error() ==
                BindingError::ReservedKey,
            "shift reserved");
    require(bindings.assign(Action::Copy, 0, chord(Key::Control, true)).error() ==
                BindingError::ReservedKey,
            "control alone reserved");
    require(bindings.assign(Action::Copy, 2, chord(Key::K)).error() == BindingError::InvalidSlot,
            "invalid slot");
    require(bindings.assign(static_cast<Action>(200), 0, chord(Key::K)).error() ==
                BindingError::InvalidKey,
            "invalid action");
    require(bindings.assign(Action::Copy, 0, chord(static_cast<Key>(250))).error() ==
                BindingError::ReservedKey,
            "out-of-range key refused");
    require(bindings == before, "refusals leave bindings unchanged");

    require(bindings.clear(Action::Paste, 0).has_value() && !bindings.chords(Action::Paste)[0],
            "slot cleared");
    bindings.resetAll();
    require(bindings == KeyBindings::defaults(), "global reset");

    auto table = bindings.table();
    table[static_cast<std::size_t>(Action::Copy)][1] = chord(Key::E);
    require(bindings.replaceAll(table).error() == BindingError::Conflict, "table conflict");
    table[static_cast<std::size_t>(Action::Copy)][1] = chord(Key::Escape);
    require(bindings.replaceAll(table).error() == BindingError::ReservedKey, "table reserved");
    require(bindings == KeyBindings::defaults(), "refused table leaves bindings unchanged");
}

/**
 * @brief Vérifie les libellés traduits des combinaisons.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testLabels() {
    using namespace tinytracks::i18n;
    Catalogs catalogs({.english = kEnglish, .french = kFrench, .pseudo = kPseudo});
    catalogs.setLocale(Locale::French);
    require(chordLabel(chord(Key::C, true), catalogs) == "Ctrl+C", "FR Ctrl+C");
    require(chordLabel(chord(Key::Delete), catalogs) == "Suppr", "FR Suppr");
    require(chordLabel(chord(Key::Up), catalogs) == "Flèche haut", "FR up arrow");
    require(chordLabel(chord(Key::F5), catalogs) == "F5", "function key glyph");
    catalogs.setLocale(Locale::English);
    require(chordLabel(chord(Key::Backspace), catalogs) == "Backspace", "EN backspace");
    require(chordLabel(chord(Key::Digit7), catalogs) == "7", "digit glyph");
}

/**
 * @brief Vérifie les libellés selon la disposition réelle et le modèle {key} des info-bulles.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testLayoutLabels() {
    using namespace tinytracks::i18n;
    Catalogs catalogs({.english = kEnglish, .french = kFrench, .pseudo = kPseudo});
    catalogs.setLocale(Locale::French);
    // Disposition AZERTY simulée : A et Q sont échangées, les touches nommées restent traduites.
    const KeyGlyphProvider azerty = [](Key key) -> std::optional<std::string> {
        if (key == Key::Q) {
            return std::string("A");
        }
        if (key == Key::A) {
            return std::string("Q");
        }
        if (key == Key::Delete) {
            return std::string("jamais consulté");
        }
        return std::nullopt;
    };
    require(chordLabel(chord(Key::Q), catalogs, azerty) == "A", "AZERTY letter");
    require(chordLabel(chord(Key::A, true), catalogs, azerty) == "Ctrl+Q", "AZERTY chord");
    require(chordLabel(chord(Key::Delete), catalogs, azerty) == "Suppr",
            "named keys ignore the layout");
    require(chordLabel(chord(Key::E), catalogs, azerty) == "E", "unknown glyph keeps QWERTY");
    require(chordLabel(chord(Key::E), catalogs, KeyGlyphProvider{}) == "E", "empty provider");

    KeyBindings bindings;
    require(formatShortcut("ui.toolbar.delete", bindings.chords(Action::Remove), catalogs, {}) ==
                "Supprimer (Suppr)",
            "tooltip template uses the primary key");
    require(formatShortcut("ui.toolbar.copy", bindings.chords(Action::Copy), catalogs, {}) ==
                "Copier (Ctrl+C)",
            "tooltip template with Ctrl");
    static_cast<void>(bindings.assign(Action::Rotate, 0, chord(Key::Q)));
    require(formatShortcut("ui.toolbar.rotate", bindings.chords(Action::Rotate), catalogs,
                           azerty) == "Tourner (clic droit, A ; Maj : 22,5°)",
            "tooltip follows rebinding and layout");
    static_cast<void>(bindings.clear(Action::Paste, 0));
    require(formatShortcut("ui.toolbar.paste", bindings.chords(Action::Paste), catalogs, {}) ==
                "Coller (—)",
            "unbound action shows the unbound mark");
    static_cast<void>(bindings.assign(Action::Paste, 1, chord(Key::P, true)));
    require(formatShortcut("ui.toolbar.paste", bindings.chords(Action::Paste), catalogs, {}) ==
                "Coller (Ctrl+P)",
            "secondary key used when the primary is empty");
}

/**
 * @brief Vérifie la table des codes Raylib et la traduction du clavier en commandes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testKeyboardMapping() {
    namespace platform = tinytracks::platform;
    for (std::size_t index = 0; index < kKeyCount; ++index) {
        const auto key = static_cast<Key>(index);
        const int code = platform::raylibKeyCode(key);
        require(code != platform::kNoKeyCode && platform::keyFromRaylibCode(code) == key,
                "key code round trip");
    }
    require(platform::raylibKeyCode(Key::A) == 65 && platform::raylibKeyCode(Key::Up) == 265 &&
                platform::raylibKeyCode(Key::Escape) == 256,
            "GLFW key codes");
    require(platform::keyFromRaylibCode(platform::kRightControlCode) == Key::Control &&
                platform::keyFromRaylibCode(platform::kRightShiftCode) == Key::Shift &&
                platform::keyFromRaylibCode(platform::kKeypadEnterCode) == Key::Enter &&
                !platform::keyFromRaylibCode(platform::kNoKeyCode) &&
                !platform::keyFromRaylibCode(320),
            "right modifiers, keypad enter and unknown codes");

    const auto index = [](Key key) { return static_cast<std::size_t>(key); };
    KeyBindings bindings;
    platform::KeyboardSample sample;
    sample.pressed.set(index(Key::E));
    platform::RawInput raw;
    platform::applyKeyboard(bindings, sample, raw);
    require(raw.rotate && !raw.remove && !raw.cancel, "default E rotates");
    sample.control = true;
    raw = {};
    platform::applyKeyboard(bindings, sample, raw);
    require(!raw.rotate, "a chord without Ctrl does not fire while Ctrl is held");
    sample = {};
    sample.pressed.set(index(Key::C));
    raw = {};
    platform::applyKeyboard(bindings, sample, raw);
    require(!raw.copy, "C alone does not copy");
    sample.control = true;
    raw = {};
    platform::applyKeyboard(bindings, sample, raw);
    require(raw.copy && !raw.paste, "Ctrl+C copies");

    sample = {};
    sample.repeated.set(index(Key::Up));
    sample.repeated.set(index(Key::Space));
    raw = {};
    platform::applyKeyboard(bindings, sample, raw);
    require(raw.trainAccelerate && !raw.trainStop, "only speed commands repeat");

    static_cast<void>(bindings.assign(Action::Rotate, 0, chord(Key::Q)));
    sample = {};
    sample.pressed.set(index(Key::E));
    sample.pressed.set(index(Key::Backspace));
    sample.shift = true;
    sample.escape = true;
    raw = {};
    platform::applyKeyboard(bindings, sample, raw);
    require(!raw.rotate && raw.remove && raw.fine && raw.cancel,
            "rebound key, secondary slot, Shift and Escape");
    sample.pressed.set(index(Key::Q));
    raw = {};
    platform::applyKeyboard(bindings, sample, raw);
    require(raw.rotate, "new rotate key");
}

/**
 * @brief Vérifie la langue effective selon la préférence et la locale du système.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testLanguage() {
    using tinytracks::i18n::Locale;
    require(resolveLanguage(LanguagePreference::System, "fr_FR.UTF-8") == Locale::French,
            "system French");
    require(resolveLanguage(LanguagePreference::System, "de-DE") == Locale::English,
            "system fallback English");
    require(resolveLanguage(LanguagePreference::English, "fr_FR") == Locale::English,
            "explicit English");
    require(resolveLanguage(LanguagePreference::French, "en-US") == Locale::French,
            "explicit French");
    require(languageChoices(false).size() == 3 && languageChoices(true).size() == 4,
            "pseudo only on request");
}

/**
 * @brief Vérifie l'aller-retour JSON et les propriétés absentes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testJsonRoundTrip() {
    Settings settings;
    settings.language = LanguagePreference::French;
    settings.ambience = Ambience::Evening;
    settings.quality = GraphicsQuality::Low;
    require(settings.bindings.assign(Action::Rotate, 1, chord(Key::T)).has_value(), "rebind T");
    require(settings.bindings.assign(Action::Copy, 0, chord(Key::K, true)).has_value(),
            "rebind Ctrl+K");
    require(settings.bindings.clear(Action::Remove, 1).has_value(), "clear backspace");
    const std::string text = serializeSettings(settings);
    require(text.find("\"format_version\": 1") != std::string::npos, "version written");
    require(text.find("\"control+k\"") != std::string::npos, "chord written");
    require(text.find("    \"language\": \"fr\"") != std::string::npos, "four-space indent");
    const auto parsed = parseSettings(text, Settings{});
    require(parsed && *parsed == settings, "round-trip");

    const auto minimal = parseSettings(R"({"format_version": 1})", Settings{});
    require(minimal && *minimal == Settings{}, "absent values are defaults");
    Settings fallback;
    fallback.quality = GraphicsQuality::Medium;
    const auto partial = parseSettings(
        R"({"format_version": 1, "ambience": "soft_morning", "key_bindings": {"rotate": ["q"]}})",
        fallback);
    require(partial && partial->quality == GraphicsQuality::Medium, "fallback quality kept");
    require(partial->ambience == Ambience::SoftMorning, "ambience read");
    require(partial->bindings.chords(Action::Rotate)[0] == chord(Key::Q) &&
                !partial->bindings.chords(Action::Rotate)[1],
            "present action replaced");
    require(partial->bindings.chords(Action::Copy)[0] == chord(Key::C, true), "absent action kept");
    const auto unbound =
        parseSettings(R"({"format_version": 1, "key_bindings": {"train_stop": []}})", Settings{});
    require(unbound && !unbound->bindings.chords(Action::TrainStop)[0], "empty list unbinds");
}

/**
 * @brief Vérifie le style des ouvrages : défaut, écriture, lecture, absence et refus.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testStructureStyle() {
    using tinytracks::settings::StructureStyle;
    require(Settings{}.structureStyle == StructureStyle::WoodBrass, "wood and brass by default");
    require(tinytracks::settings::structureStyleChoices().size() == 2 &&
                tinytracks::settings::structureStyleChoices()[1] == StructureStyle::TrixBrix,
            "two styles in menu order");
    require(tinytracks::settings::structureStyleName(StructureStyle::TrixBrix) == "trixbrix" &&
                tinytracks::settings::structureStyleLabelKey(StructureStyle::WoodBrass) ==
                    "ui.options.structures.wood_brass",
            "stable names and label keys");
    const std::string wood = serializeSettings(Settings{});
    require(wood.find("    \"structure_style\": \"wood_brass\"") != std::string::npos,
            "default style written");
    Settings bricks;
    bricks.structureStyle = StructureStyle::TrixBrix;
    const std::string text = serializeSettings(bricks);
    require(text.find("\"format_version\": 1") != std::string::npos, "format version unchanged");
    const auto parsed = parseSettings(text, Settings{});
    require(parsed && parsed->structureStyle == StructureStyle::TrixBrix, "style round-trip");
    // Un fichier écrit avant P6.E n'a pas la propriété : le repli est conservé.
    const auto older = parseSettings(R"({"format_version": 1, "language": "fr"})", bricks);
    require(older && older->structureStyle == StructureStyle::TrixBrix,
            "absent style keeps fallback");
    const auto fresh = parseSettings(R"({"format_version": 1})", Settings{});
    require(fresh && fresh->structureStyle == StructureStyle::WoodBrass, "absent style is wood");
    const auto read =
        parseSettings(R"({"format_version": 1, "structure_style": "wood_brass"})", bricks);
    require(read && read->structureStyle == StructureStyle::WoodBrass, "style read");
}

/**
 * @brief Vérifie le cycle jour/nuit (P8.B1) : ambiances proposées, durée d'une journée écrite,
 *        relue, absente ou refusée.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testDayCycle() {
    const auto choices = ambienceChoices();
    require(choices.size() == 5 && choices[0] == Ambience::DayCycle &&
                choices[4] == Ambience::Night && ambienceName(Ambience::Night) == "night" &&
                ambienceName(Ambience::DayCycle) == "day_cycle",
            "day and night first, night last");
    require(dayLengthChoices().size() == 3 && dayLengthSeconds(DayLength::Short) == 240.0 &&
                dayLengthSeconds(DayLength::Medium) == 600.0 &&
                dayLengthSeconds(DayLength::Long) == 1200.0 &&
                dayLengthLabelKey(DayLength::Long) == "ui.options.day_length.long",
            "four, ten or twenty minutes");
    Settings slow;
    slow.ambience = Ambience::Night;
    slow.dayLength = DayLength::Long;
    const std::string text = serializeSettings(slow);
    require(text.find("    \"day_length\": \"long\"") != std::string::npos &&
                text.find("\"ambience\": \"night\"") != std::string::npos,
            "night and day length written");
    const auto parsed = parseSettings(text, Settings{});
    require(parsed && *parsed == slow, "day length round-trip");
    const auto older = parseSettings(R"({"format_version": 1, "ambience": "evening"})", slow);
    require(older && older->dayLength == DayLength::Long && older->ambience == Ambience::Evening,
            "absent day length keeps fallback");
    require(!parseSettings(R"({"format_version": 1, "day_length": "forever"})", Settings{}) &&
                !parseSettings(R"({"format_version": 1, "day_length": 10})", Settings{}),
            "unknown day length refused");
    // Météo (P8.B4) : automatique par défaut, écrite, relue, absente ou refusée.
    require(Settings{}.weather == Weather::Automatic && weatherChoices().size() == 4 &&
                weatherChoices()[3] == Weather::Snow && weatherName(Weather::Clear) == "clear" &&
                weatherLabelKey(Weather::Rain) == "ui.options.weather.rain",
            "automatic weather first, snow last");
    Settings snowy;
    snowy.weather = Weather::Snow;
    const std::string snowText = serializeSettings(snowy);
    require(snowText.find("    \"weather\": \"snow\"") != std::string::npos, "weather written");
    const auto snowParsed = parseSettings(snowText, Settings{});
    require(snowParsed && snowParsed->weather == Weather::Snow, "weather round-trip");
    const auto noWeather = parseSettings(R"({"format_version": 1})", snowy);
    require(noWeather && noWeather->weather == Weather::Snow, "absent weather keeps fallback");
    require(!parseSettings(R"({"format_version": 1, "weather": "hail"})", Settings{}) &&
                !parseSettings(R"({"format_version": 1, "weather": true})", Settings{}),
            "unknown weather refused");
    // Saison (N4.3) : automatique par défaut, écrite, relue, absente ou refusée.
    require(Settings{}.season == Season::Automatic && seasonChoices().size() == 5 &&
                seasonChoices()[4] == Season::Winter && seasonName(Season::Autumn) == "autumn" &&
                seasonLabelKey(Season::Spring) == "ui.options.season.spring",
            "automatic season first, winter last");
    Settings wintry;
    wintry.season = Season::Winter;
    const std::string winterText = serializeSettings(wintry);
    require(winterText.find("    \"season\": \"winter\"") != std::string::npos, "season written");
    const auto winterParsed = parseSettings(winterText, Settings{});
    require(winterParsed && winterParsed->season == Season::Winter, "season round-trip");
    const auto noSeason = parseSettings(R"({"format_version": 1})", wintry);
    require(noSeason && noSeason->season == Season::Winter, "absent season keeps fallback");
    require(!parseSettings(R"({"format_version": 1, "season": "monsoon"})", Settings{}) &&
                !parseSettings(R"({"format_version": 1, "season": 2})", Settings{}),
            "unknown season refused");
}

/**
 * @brief Vérifie le flou de profondeur : défaut, écriture, lecture, absence et refus de type.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testDepthBlur() {
    require(Settings{}.depthBlur, "depth blur on by default");
    const std::string on = serializeSettings(Settings{});
    require(on.find("    \"depth_blur\": true") != std::string::npos, "default blur written");
    Settings sharp;
    sharp.depthBlur = false;
    const std::string text = serializeSettings(sharp);
    require(text.find("    \"depth_blur\": false") != std::string::npos &&
                text.find("\"format_version\": 1") != std::string::npos,
            "disabled blur written, format version unchanged");
    const auto parsed = parseSettings(text, Settings{});
    require(parsed && !parsed->depthBlur && *parsed == sharp, "blur round-trip");
    // Un fichier antérieur sans la propriété garde la valeur de repli.
    const auto older = parseSettings(R"({"format_version": 1, "language": "fr"})", sharp);
    require(older && !older->depthBlur, "absent blur keeps fallback");
    const auto fresh = parseSettings(R"({"format_version": 1})", Settings{});
    require(fresh && fresh->depthBlur, "absent blur is on");
    const auto read = parseSettings(R"({"format_version": 1, "depth_blur": true})", sharp);
    require(read && read->depthBlur, "blur read");
}

/**
 * @brief Vérifie qu'un document invalide est refusé avec le bon motif.
 * @param text Document JSON.
 * @param expected Motif attendu.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void requireRejected(std::string_view text, SettingsErrorCode expected, const char *message) {
    const auto parsed = parseSettings(text, Settings{});
    require(!parsed && parsed.error().code == expected, message);
}

/**
 * @brief Vérifie les refus stricts de settings.json.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testJsonRejections() {
    requireRejected("{", SettingsErrorCode::Syntax, "truncated");
    requireRejected("", SettingsErrorCode::Syntax, "empty");
    requireRejected("\xEF\xBB\xBF{\"format_version\": 1}", SettingsErrorCode::Syntax, "BOM");
    requireRejected(R"({"format_version": 1, "language": "fr", "language": "en"})",
                    SettingsErrorCode::Syntax, "duplicate key");
    requireRejected("[1]", SettingsErrorCode::NotObject, "array root");
    requireRejected(R"({"language": "fr"})", SettingsErrorCode::UnsupportedVersion,
                    "missing version");
    requireRejected(R"({"format_version": 2})", SettingsErrorCode::UnsupportedVersion,
                    "unknown version");
    requireRejected(R"({"format_version": "1"})", SettingsErrorCode::WrongType, "string version");
    requireRejected(R"({"format_version": 1.0})", SettingsErrorCode::WrongType, "float version");
    requireRejected(R"({"format_version": 1, "volume": 3})", SettingsErrorCode::UnknownField,
                    "unknown field");
    requireRejected(R"({"format_version": 1, "language": 3})", SettingsErrorCode::WrongType,
                    "wrong language type");
    requireRejected(R"({"format_version": 1, "language": "FR"})", SettingsErrorCode::UnknownValue,
                    "case-sensitive language");
    requireRejected(R"({"format_version": 1, "ambience": "midnight"})",
                    SettingsErrorCode::UnknownValue, "unknown ambience");
    requireRejected(R"({"format_version": 1, "graphics_quality": "ultra"})",
                    SettingsErrorCode::UnknownValue, "unknown quality");
    requireRejected(R"({"format_version": 1, "structure_style": "marble"})",
                    SettingsErrorCode::UnknownValue, "unknown structure style");
    requireRejected(R"({"format_version": 1, "structure_style": "TrixBrix"})",
                    SettingsErrorCode::UnknownValue, "structure style is case sensitive");
    requireRejected(R"({"format_version": 1, "structure_style": 1})", SettingsErrorCode::WrongType,
                    "numeric structure style");
    requireRejected(R"({"format_version": 1, "depth_blur": "false"})", SettingsErrorCode::WrongType,
                    "string depth blur");
    requireRejected(R"({"format_version": 1, "depth_blur": 0})", SettingsErrorCode::WrongType,
                    "numeric depth blur");
    requireRejected(R"({"format_version": 1, "depth_blur": null})", SettingsErrorCode::WrongType,
                    "null depth blur");
    requireRejected(R"({"format_version": 1, "key_bindings": []})", SettingsErrorCode::NotObject,
                    "bindings not object");
    requireRejected(R"({"format_version": 1, "key_bindings": {"jump": ["j"]}})",
                    SettingsErrorCode::UnknownAction, "unknown action");
    requireRejected(R"({"format_version": 1, "key_bindings": {"rotate": "e"}})",
                    SettingsErrorCode::WrongType, "binding not array");
    requireRejected(R"({"format_version": 1, "key_bindings": {"rotate": [5]}})",
                    SettingsErrorCode::WrongType, "binding not string");
    requireRejected(R"({"format_version": 1, "key_bindings": {"rotate": ["e", "q", "t"]}})",
                    SettingsErrorCode::TooManyKeys, "too many keys");
    requireRejected(R"({"format_version": 1, "key_bindings": {"rotate": ["banana"]}})",
                    SettingsErrorCode::UnknownKey, "unknown key");
    requireRejected(R"({"format_version": 1, "key_bindings": {"rotate": ["escape"]}})",
                    SettingsErrorCode::ReservedKey, "reserved escape");
    requireRejected(R"({"format_version": 1, "key_bindings": {"copy": ["shift"]}})",
                    SettingsErrorCode::ReservedKey, "reserved shift");
    requireRejected(R"({"format_version": 1, "key_bindings": {"rotate": ["r"]}})",
                    SettingsErrorCode::Conflict, "conflict with default");
    requireRejected(R"({"format_version": 1, "key_bindings": {"copy": ["k", "k"]}})",
                    SettingsErrorCode::Conflict, "duplicate in action");
    requireRejected(std::string(kMaxSettingsBytes + 1, ' '), SettingsErrorCode::TooLarge,
                    "too large");
    const auto field =
        parseSettings(R"({"format_version": 1, "key_bindings": {"copy": [1]}})", Settings{});
    require(!field && field.error().field == "key_bindings.copy", "faulty field reported");
}

/**
 * @brief Crée un dossier temporaire vide propre à ce test.
 * @param none Aucun paramètre.
 * @return Chemin du dossier créé.
 */
std::filesystem::path makeTemporaryRoot() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = std::filesystem::temp_directory_path() /
                ("tinytracks-settings-test-" + std::to_string(stamp));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    return root;
}

/**
 * @brief Vérifie le stockage par FileStorage : absent, aller-retour, corrompu, indisponible.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testStore() {
    using tinytracks::platform::FileStorage;
    using tinytracks::platform::ServiceError;
    const auto root = makeTemporaryRoot();
    FileStorage storage(root);
    SettingsStore store(&storage);
    Settings fallback;
    fallback.quality = GraphicsQuality::Medium;

    require(store.requestLoad(fallback).has_value(), "load accepted");
    require(store.requestSave(fallback).error() == ServiceError::Busy, "one request at a time");
    const auto missing = store.poll();
    require(missing && missing->operation == StoreOperation::Load &&
                missing->status == StoreStatus::Missing && missing->settings == fallback &&
                !missing->needsWarning(),
            "missing file gives fallback silently");
    require(!store.poll() && !store.busy(), "response consumed once");

    Settings chosen;
    chosen.language = LanguagePreference::English;
    chosen.ambience = Ambience::SoftMorning;
    require(chosen.bindings.assign(Action::TrainStop, 0, chord(Key::S)).has_value(), "rebind S");
    require(store.requestSave(chosen).has_value(), "save accepted");
    const auto saved = store.poll();
    require(saved && saved->operation == StoreOperation::Save && saved->status == StoreStatus::Ok,
            "save done");
    require(std::filesystem::exists(root / "settings.json"), "settings.json written");
    require(!std::filesystem::exists(root / "world.json"), "separate from world data");

    require(store.requestLoad(fallback).has_value(), "reload accepted");
    const auto loaded = store.poll();
    require(loaded && loaded->status == StoreStatus::Ok && loaded->settings == chosen,
            "file round-trip");

    {
        std::ofstream corrupt(root / "settings.json", std::ios::binary | std::ios::trunc);
        corrupt << "{\"format_version\": 1, \"language\": ";
    }
    require(store.requestLoad(fallback).has_value(), "corrupt load accepted");
    const auto corrupted = store.poll();
    require(corrupted && corrupted->status == StoreStatus::Invalid &&
                corrupted->settings == fallback && corrupted->needsWarning() &&
                corrupted->settingsError &&
                corrupted->settingsError->code == SettingsErrorCode::Syntax,
            "corrupt file gives fallback with warning");

    {
        std::ofstream wrong(root / "settings.json", std::ios::binary | std::ios::trunc);
        wrong << R"({"format_version": 7})";
    }
    require(store.requestLoad(fallback).has_value(), "future version accepted");
    const auto future = store.poll();
    require(future && future->status == StoreStatus::Invalid && future->settings == fallback,
            "unknown version gives fallback");

    SettingsStore offline(nullptr);
    require(offline.requestLoad(fallback).has_value() && offline.busy(), "offline load");
    const auto unavailable = offline.poll();
    require(unavailable && unavailable->status == StoreStatus::Unavailable &&
                unavailable->settings == fallback && !unavailable->needsWarning(),
            "no storage gives fallback");
    require(offline.requestSave(chosen).has_value(), "offline save");
    require(offline.poll()->status == StoreStatus::Unavailable, "offline save reported");

    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}

} // namespace

/**
 * @brief Exécute les contrôles des réglages et des touches.
 * @param none Aucun paramètre.
 * @return Zéro si les contrôles réussissent.
 */
int main() {
    try {
        testDefaults();
        testRebinding();
        testLabels();
        testLayoutLabels();
        testKeyboardMapping();
        testLanguage();
        testJsonRoundTrip();
        testStructureStyle();
        testDepthBlur();
        testDayCycle();
        testJsonRejections();
        testStore();
        std::cout << "Settings: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
