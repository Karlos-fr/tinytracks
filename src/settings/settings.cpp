/**
 * @file settings.cpp
 * @brief Implémente les noms stables des réglages et la lecture/écriture stricte de
 *        settings.json avec nlohmann::json.
 */
#include "settings/settings.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <set>
#include <utility>
#include <vector>

namespace {

using tinytracks::settings::Ambience;
using tinytracks::settings::DayLength;
using tinytracks::settings::GraphicsQuality;
using tinytracks::settings::LanguagePreference;
using tinytracks::settings::Season;
using tinytracks::settings::SettingsError;
using tinytracks::settings::SettingsErrorCode;
using tinytracks::settings::StructureStyle;
using tinytracks::settings::Weather;

/**
 * @brief Associe une valeur d'énumération à son nom stable et à sa clé de traduction.
 * @tparam Value Type énuméré décrit.
 */
template <typename Value> struct NamedValue {
    /** @brief Valeur décrite. */
    Value value;
    /** @brief Nom stable ASCII écrit dans settings.json. */
    std::string_view name;
    /** @brief Clé de traduction du libellé du menu. */
    std::string_view labelKey;
};

/** @brief Langues : les trois premières sont toujours proposées, Pseudo en débogage. */
constexpr std::array<NamedValue<LanguagePreference>, 4> kLanguages{{
    {LanguagePreference::System, "system", "ui.options.language.system"},
    {LanguagePreference::French, "fr", "ui.options.language.fr"},
    {LanguagePreference::English, "en", "ui.options.language.en"},
    {LanguagePreference::Pseudo, "pseudo", "ui.options.language.pseudo"},
}};

/** @brief Ambiances dans l'ordre du menu : le cycle, puis les heures figées. */
constexpr std::array<NamedValue<Ambience>, 5> kAmbiences{{
    {Ambience::DayCycle, "day_cycle", "ui.options.ambience.day_cycle"},
    {Ambience::SoftMorning, "soft_morning", "ui.options.ambience.soft_morning"},
    {Ambience::GoldenAfternoon, "golden_afternoon", "ui.options.ambience.golden_afternoon"},
    {Ambience::Evening, "evening", "ui.options.ambience.evening"},
    {Ambience::Night, "night", "ui.options.ambience.night"},
}};

/** @brief Durées de journée dans l'ordre du menu. */
constexpr std::array<NamedValue<DayLength>, 3> kDayLengths{{
    {DayLength::Short, "short", "ui.options.day_length.short"},
    {DayLength::Medium, "medium", "ui.options.day_length.medium"},
    {DayLength::Long, "long", "ui.options.day_length.long"},
}};

/** @brief Valeurs seules des durées de journée, pour dayLengthChoices. */
constexpr std::array<DayLength, 3> kDayLengthValues{DayLength::Short, DayLength::Medium,
                                                    DayLength::Long};

/** @brief Météos dans l'ordre du menu. */
constexpr std::array<NamedValue<Weather>, 4> kWeathers{{
    {Weather::Automatic, "automatic", "ui.options.weather.automatic"},
    {Weather::Clear, "clear", "ui.options.weather.clear"},
    {Weather::Rain, "rain", "ui.options.weather.rain"},
    {Weather::Snow, "snow", "ui.options.weather.snow"},
}};

/** @brief Valeurs seules des météos, pour weatherChoices. */
constexpr std::array<Weather, 4> kWeatherValues{Weather::Automatic, Weather::Clear, Weather::Rain,
                                                Weather::Snow};

/** @brief Saisons dans l'ordre du menu (N4.3). */
constexpr std::array<NamedValue<Season>, 5> kSeasons{{
    {Season::Automatic, "automatic", "ui.options.season.automatic"},
    {Season::Spring, "spring", "ui.options.season.spring"},
    {Season::Summer, "summer", "ui.options.season.summer"},
    {Season::Autumn, "autumn", "ui.options.season.autumn"},
    {Season::Winter, "winter", "ui.options.season.winter"},
}};

/** @brief Valeurs seules des saisons, pour seasonChoices. */
constexpr std::array<Season, 5> kSeasonValues{Season::Automatic, Season::Spring, Season::Summer,
                                              Season::Autumn, Season::Winter};

/** @brief Niveaux de qualité dans l'ordre du menu. */
constexpr std::array<NamedValue<GraphicsQuality>, 3> kQualities{{
    {GraphicsQuality::High, "high", "ui.options.quality.high"},
    {GraphicsQuality::Medium, "medium", "ui.options.quality.medium"},
    {GraphicsQuality::Low, "low", "ui.options.quality.low"},
}};

/** @brief Styles d'ouvrage dans l'ordre du menu. */
constexpr std::array<NamedValue<StructureStyle>, 2> kStructureStyles{{
    {StructureStyle::WoodBrass, "wood_brass", "ui.options.structures.wood_brass"},
    {StructureStyle::TrixBrix, "trixbrix", "ui.options.structures.trixbrix"},
}};

/** @brief Valeurs seules des styles d'ouvrage, pour structureStyleChoices. */
constexpr std::array<StructureStyle, 2> kStructureStyleValues{StructureStyle::WoodBrass,
                                                              StructureStyle::TrixBrix};

/** @brief Valeurs seules des langues, pour languageChoices. */
constexpr std::array<LanguagePreference, 4> kLanguageValues{
    LanguagePreference::System, LanguagePreference::French, LanguagePreference::English,
    LanguagePreference::Pseudo};

/** @brief Valeurs seules des ambiances, pour ambienceChoices. */
constexpr std::array<Ambience, 5> kAmbienceValues{Ambience::DayCycle, Ambience::SoftMorning,
                                                  Ambience::GoldenAfternoon, Ambience::Evening,
                                                  Ambience::Night};

/** @brief Valeurs seules des qualités, pour qualityChoices. */
constexpr std::array<GraphicsQuality, 3> kQualityValues{
    GraphicsQuality::High, GraphicsQuality::Medium, GraphicsQuality::Low};

/** @brief Propriété de version. */
constexpr std::string_view kVersionField{"format_version"};
/** @brief Propriété de langue. */
constexpr std::string_view kLanguageField{"language"};
/** @brief Propriété d'ambiance. */
constexpr std::string_view kAmbienceField{"ambience"};
/** @brief Propriété de qualité graphique. */
constexpr std::string_view kQualityField{"graphics_quality"};
/** @brief Propriété facultative du style des ouvrages. */
constexpr std::string_view kStructureStyleField{"structure_style"};
/** @brief Propriété facultative de la durée d'une journée du cycle jour/nuit. */
constexpr std::string_view kDayLengthField{"day_length"};
/** @brief Propriété facultative de la météo. */
constexpr std::string_view kWeatherField{"weather"};
/** @brief Propriété facultative de la saison (N4.3). */
constexpr std::string_view kSeasonField{"season"};
/** @brief Propriété facultative du flou de profondeur (booléen JSON). */
constexpr std::string_view kDepthBlurField{"depth_blur"};
/** @brief Propriété des affectations de touches. */
constexpr std::string_view kBindingsField{"key_bindings"};

/**
 * @brief Cherche une entrée par valeur.
 * @tparam Value Type énuméré décrit.
 * @tparam Size Nombre d'entrées de la table.
 * @param table Table des noms.
 * @param value Valeur recherchée.
 * @return Pointeur non propriétaire vers l'entrée statique, nul si la valeur est inconnue.
 */
template <typename Value, std::size_t Size>
const NamedValue<Value> *findValue(const std::array<NamedValue<Value>, Size> &table,
                                   Value value) noexcept {
    const auto found = std::ranges::find(table, value, &NamedValue<Value>::value);
    return found == table.end() ? nullptr : &*found;
}

/**
 * @brief Cherche une entrée par nom stable.
 * @tparam Value Type énuméré décrit.
 * @tparam Size Nombre d'entrées de la table.
 * @param table Table des noms.
 * @param name Nom recherché, sensible à la casse.
 * @return Valeur correspondante ou absence.
 */
template <typename Value, std::size_t Size>
std::optional<Value> findName(const std::array<NamedValue<Value>, Size> &table,
                              std::string_view name) noexcept {
    const auto found = std::ranges::find(table, name, &NamedValue<Value>::name);
    return found == table.end() ? std::nullopt : std::optional<Value>{found->value};
}

/**
 * @brief Construit une erreur typée.
 * @param code Motif stable.
 * @param field Chemin de la propriété fautive, vide si global.
 * @return Valeur inattendue prête à retourner.
 */
std::unexpected<SettingsError> fail(SettingsErrorCode code, std::string field) {
    return std::unexpected(SettingsError{code, std::move(field)});
}

/**
 * @brief Lit une propriété énumérée sous forme de chaîne connue.
 * @tparam Value Type énuméré décrit.
 * @tparam Size Nombre d'entrées de la table.
 * @param node Valeur JSON lue.
 * @param table Table des noms acceptés.
 * @param field Nom de la propriété, pour le diagnostic.
 * @return Valeur connue, ou WrongType / UnknownValue.
 */
template <typename Value, std::size_t Size>
std::expected<Value, SettingsError> readEnum(const nlohmann::json &node,
                                             const std::array<NamedValue<Value>, Size> &table,
                                             std::string_view field) {
    if (!node.is_string()) {
        return fail(SettingsErrorCode::WrongType, std::string(field));
    }
    const auto value = findName(table, node.get_ref<const std::string &>());
    if (!value) {
        return fail(SettingsErrorCode::UnknownValue, std::string(field));
    }
    return *value;
}

/**
 * @brief Lit l'objet key_bindings par-dessus des affectations de repli.
 * @param node Valeur JSON de key_bindings.
 * @param fallback Affectations conservées pour les actions absentes.
 * @return Affectations complètes et cohérentes, ou refus typé.
 */
std::expected<tinytracks::settings::KeyBindings, SettingsError>
readBindings(const nlohmann::json &node, const tinytracks::settings::KeyBindings &fallback) {
    using namespace tinytracks::settings;
    if (!node.is_object()) {
        return fail(SettingsErrorCode::NotObject, std::string(kBindingsField));
    }
    auto table = fallback.table();
    for (const auto &[name, chords] : node.items()) {
        const std::string field = std::string(kBindingsField) + "." + name;
        const auto action = parseAction(name);
        if (!action) {
            return fail(SettingsErrorCode::UnknownAction, field);
        }
        if (!chords.is_array()) {
            return fail(SettingsErrorCode::WrongType, field);
        }
        if (chords.size() > kSlotsPerAction) {
            return fail(SettingsErrorCode::TooManyKeys, field);
        }
        ActionChords slots{};
        for (std::size_t slot = 0; slot < chords.size(); ++slot) {
            if (!chords[slot].is_string()) {
                return fail(SettingsErrorCode::WrongType, field);
            }
            const auto chord = parseChord(chords[slot].get_ref<const std::string &>());
            if (!chord) {
                return fail(SettingsErrorCode::UnknownKey, field);
            }
            if (!isAssignableChord(*chord)) {
                return fail(SettingsErrorCode::ReservedKey, field);
            }
            slots[slot] = *chord;
        }
        table[static_cast<std::size_t>(*action)] = slots;
    }
    KeyBindings result = fallback;
    if (!result.replaceAll(table)) {
        return fail(SettingsErrorCode::Conflict, std::string(kBindingsField));
    }
    return result;
}

} // namespace

/** @brief Réglages du joueur, séparés des données de monde. */
namespace tinytracks::settings {

/**
 * @brief Donne le nom stable d'une préférence de langue.
 * @param language Préférence connue.
 * @return Nom stable, vide si inconnue.
 */
std::string_view languageName(LanguagePreference language) noexcept {
    const auto *entry = findValue(kLanguages, language);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne le nom stable d'une ambiance.
 * @param ambience Ambiance connue.
 * @return Nom stable, vide si inconnue.
 */
std::string_view ambienceName(Ambience ambience) noexcept {
    const auto *entry = findValue(kAmbiences, ambience);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne le nom stable d'un niveau de qualité.
 * @param quality Niveau connu.
 * @return Nom stable, vide si inconnu.
 */
std::string_view qualityName(GraphicsQuality quality) noexcept {
    const auto *entry = findValue(kQualities, quality);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne le nom stable d'un style d'ouvrage.
 * @param style Style connu.
 * @return Nom stable, vide si inconnu.
 */
std::string_view structureStyleName(StructureStyle style) noexcept {
    const auto *entry = findValue(kStructureStyles, style);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne le nom stable d'une durée de journée.
 * @param length Durée connue.
 * @return Nom stable, vide si inconnue.
 */
std::string_view dayLengthName(DayLength length) noexcept {
    const auto *entry = findValue(kDayLengths, length);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne la clé de traduction du libellé d'une durée de journée.
 * @param length Durée connue.
 * @return Clé de traduction, vide si inconnue.
 */
std::string_view dayLengthLabelKey(DayLength length) noexcept {
    const auto *entry = findValue(kDayLengths, length);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Énumère les durées de journée dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des trois durées.
 */
std::span<const DayLength> dayLengthChoices() noexcept {
    return kDayLengthValues;
}

/**
 * @brief Donne la durée réelle d'une journée.
 * @param length Durée choisie.
 * @return 240, 600 ou 1 200 secondes.
 */
double dayLengthSeconds(DayLength length) noexcept {
    switch (length) {
    case DayLength::Short:
        return 240.0;
    case DayLength::Long:
        return 1200.0;
    case DayLength::Medium:
        break;
    }
    return 600.0;
}

/**
 * @brief Donne le nom stable d'une météo.
 * @param weather Météo connue.
 * @return Nom stable, vide si inconnue.
 */
std::string_view weatherName(Weather weather) noexcept {
    const auto *entry = findValue(kWeathers, weather);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne la clé de traduction du libellé d'une météo.
 * @param weather Météo connue.
 * @return Clé de traduction, vide si inconnue.
 */
std::string_view weatherLabelKey(Weather weather) noexcept {
    const auto *entry = findValue(kWeathers, weather);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Énumère les météos dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des quatre météos.
 */
std::span<const Weather> weatherChoices() noexcept {
    return kWeatherValues;
}

/**
 * @brief Donne le nom stable d'une saison.
 * @param season Saison connue.
 * @return Nom stable, vide si inconnue.
 */
std::string_view seasonName(Season season) noexcept {
    const auto *entry = findValue(kSeasons, season);
    return entry ? entry->name : std::string_view{};
}

/**
 * @brief Donne la clé de traduction du libellé d'une saison.
 * @param season Saison connue.
 * @return Clé de traduction, vide si inconnue.
 */
std::string_view seasonLabelKey(Season season) noexcept {
    const auto *entry = findValue(kSeasons, season);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Énumère les saisons dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des cinq saisons.
 */
std::span<const Season> seasonChoices() noexcept {
    return kSeasonValues;
}

/**
 * @brief Donne la clé de traduction du libellé d'un style d'ouvrage.
 * @param style Style connu.
 * @return Clé de traduction, vide si inconnu.
 */
std::string_view structureStyleLabelKey(StructureStyle style) noexcept {
    const auto *entry = findValue(kStructureStyles, style);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Énumère les styles d'ouvrage dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des deux styles.
 */
std::span<const StructureStyle> structureStyleChoices() noexcept {
    return kStructureStyleValues;
}

/**
 * @brief Donne la clé de traduction du libellé d'une préférence de langue.
 * @param language Préférence connue.
 * @return Clé de traduction, vide si inconnue.
 */
std::string_view languageLabelKey(LanguagePreference language) noexcept {
    const auto *entry = findValue(kLanguages, language);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Donne la clé de traduction du libellé d'une ambiance.
 * @param ambience Ambiance connue.
 * @return Clé de traduction, vide si inconnue.
 */
std::string_view ambienceLabelKey(Ambience ambience) noexcept {
    const auto *entry = findValue(kAmbiences, ambience);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Donne la clé de traduction du libellé d'un niveau de qualité.
 * @param quality Niveau connu.
 * @return Clé de traduction, vide si inconnu.
 */
std::string_view qualityLabelKey(GraphicsQuality quality) noexcept {
    const auto *entry = findValue(kQualities, quality);
    return entry ? entry->labelKey : std::string_view{};
}

/**
 * @brief Énumère les langues proposées dans le menu.
 * @param includePseudo Vrai pour ajouter la pseudo-locale.
 * @return Vue statique des langues proposées.
 */
std::span<const LanguagePreference> languageChoices(bool includePseudo) noexcept {
    return std::span<const LanguagePreference>(kLanguageValues)
        .first(includePseudo ? kLanguageValues.size() : kLanguageValues.size() - 1);
}

/**
 * @brief Énumère les ambiances dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des cinq ambiances : cycle jour/nuit, puis les quatre heures figées.
 */
std::span<const Ambience> ambienceChoices() noexcept {
    return kAmbienceValues;
}

/**
 * @brief Énumère les niveaux de qualité dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des trois niveaux.
 */
std::span<const GraphicsQuality> qualityChoices() noexcept {
    return kQualityValues;
}

/**
 * @brief Résout la langue effective de l'interface.
 * @param language Préférence du joueur.
 * @param systemLocale Identifiant de locale du système.
 * @return Locale du catalogue.
 */
i18n::Locale resolveLanguage(LanguagePreference language, std::string_view systemLocale) {
    switch (language) {
    case LanguagePreference::French:
        return i18n::Locale::French;
    case LanguagePreference::English:
        return i18n::Locale::English;
    case LanguagePreference::Pseudo:
        return i18n::Locale::Pseudo;
    case LanguagePreference::System:
        break;
    }
    return i18n::resolveLocale(systemLocale);
}

/**
 * @brief Écrit les réglages en JSON UTF-8 lisible, indenté de quatre espaces.
 * @param settings Réglages à écrire.
 * @return Document complet terminé par un saut de ligne.
 */
std::string serializeSettings(const Settings &settings) {
    nlohmann::ordered_json document;
    document[std::string(kVersionField)] = kSettingsFormatVersion;
    document[std::string(kLanguageField)] = std::string(languageName(settings.language));
    document[std::string(kAmbienceField)] = std::string(ambienceName(settings.ambience));
    document[std::string(kDayLengthField)] = std::string(dayLengthName(settings.dayLength));
    document[std::string(kWeatherField)] = std::string(weatherName(settings.weather));
    document[std::string(kSeasonField)] = std::string(seasonName(settings.season));
    document[std::string(kQualityField)] = std::string(qualityName(settings.quality));
    document[std::string(kStructureStyleField)] =
        std::string(structureStyleName(settings.structureStyle));
    document[std::string(kDepthBlurField)] = settings.depthBlur;
    nlohmann::ordered_json bindings = nlohmann::ordered_json::object();
    for (const Action action : allActions()) {
        nlohmann::ordered_json chords = nlohmann::ordered_json::array();
        for (const auto &chord : settings.bindings.chords(action)) {
            if (chord) {
                chords.push_back(chordName(*chord));
            }
        }
        bindings[std::string(actionName(action))] = std::move(chords);
    }
    document[std::string(kBindingsField)] = std::move(bindings);
    return document.dump(4) + "\n";
}

/**
 * @brief Lit un settings.json en validation stricte.
 * @param text Document JSON UTF-8, au plus kMaxSettingsBytes octets.
 * @param fallback Valeurs utilisées pour les propriétés absentes.
 * @return Réglages complets, ou refus typé.
 */
std::expected<Settings, SettingsError> parseSettings(std::string_view text,
                                                     const Settings &fallback) {
    if (text.size() > kMaxSettingsBytes) {
        return fail(SettingsErrorCode::TooLarge, std::string{});
    }
    // Le format impose un UTF-8 sans BOM, que nlohmann::json accepterait silencieusement.
    if (text.starts_with("\xEF\xBB\xBF")) {
        return fail(SettingsErrorCode::Syntax, std::string{});
    }
    // nlohmann::json garde la dernière valeur d'une clé dupliquée : le rappel les détecte.
    std::vector<std::set<std::string, std::less<>>> openObjects;
    bool duplicate = false;
    const nlohmann::json::parser_callback_t detectDuplicates =
        [&openObjects, &duplicate]([[maybe_unused]] int depth, nlohmann::json::parse_event_t event,
                                   nlohmann::json &parsed) {
            if (event == nlohmann::json::parse_event_t::object_start) {
                openObjects.emplace_back();
            } else if (event == nlohmann::json::parse_event_t::object_end && !openObjects.empty()) {
                openObjects.pop_back();
            } else if (event == nlohmann::json::parse_event_t::key && !openObjects.empty() &&
                       parsed.is_string() &&
                       !openObjects.back().insert(parsed.get<std::string>()).second) {
                duplicate = true;
            }
            return true;
        };
    const auto document =
        nlohmann::json::parse(text.begin(), text.end(), detectDuplicates, false, false);
    if (document.is_discarded() || duplicate) {
        return fail(SettingsErrorCode::Syntax, std::string{});
    }
    if (!document.is_object()) {
        return fail(SettingsErrorCode::NotObject, std::string{});
    }
    for (const auto &[name, value] : document.items()) {
        if (name != kVersionField && name != kLanguageField && name != kAmbienceField &&
            name != kQualityField && name != kStructureStyleField && name != kDepthBlurField &&
            name != kDayLengthField && name != kWeatherField && name != kSeasonField &&
            name != kBindingsField) {
            return fail(SettingsErrorCode::UnknownField, name);
        }
    }
    const auto version = document.find(kVersionField);
    if (version == document.end()) {
        return fail(SettingsErrorCode::UnsupportedVersion, std::string(kVersionField));
    }
    if (!version->is_number_integer()) {
        return fail(SettingsErrorCode::WrongType, std::string(kVersionField));
    }
    if (*version != kSettingsFormatVersion) {
        return fail(SettingsErrorCode::UnsupportedVersion, std::string(kVersionField));
    }
    Settings result = fallback;
    if (const auto node = document.find(kLanguageField); node != document.end()) {
        const auto value = readEnum(*node, kLanguages, kLanguageField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.language = *value;
    }
    if (const auto node = document.find(kAmbienceField); node != document.end()) {
        const auto value = readEnum(*node, kAmbiences, kAmbienceField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.ambience = *value;
    }
    if (const auto node = document.find(kDayLengthField); node != document.end()) {
        const auto value = readEnum(*node, kDayLengths, kDayLengthField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.dayLength = *value;
    }
    if (const auto node = document.find(kWeatherField); node != document.end()) {
        const auto value = readEnum(*node, kWeathers, kWeatherField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.weather = *value;
    }
    if (const auto node = document.find(kSeasonField); node != document.end()) {
        const auto value = readEnum(*node, kSeasons, kSeasonField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.season = *value;
    }
    if (const auto node = document.find(kQualityField); node != document.end()) {
        const auto value = readEnum(*node, kQualities, kQualityField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.quality = *value;
    }
    if (const auto node = document.find(kStructureStyleField); node != document.end()) {
        const auto value = readEnum(*node, kStructureStyles, kStructureStyleField);
        if (!value) {
            return std::unexpected(value.error());
        }
        result.structureStyle = *value;
    }
    if (const auto node = document.find(kDepthBlurField); node != document.end()) {
        if (!node->is_boolean()) {
            return fail(SettingsErrorCode::WrongType, std::string(kDepthBlurField));
        }
        result.depthBlur = node->get<bool>();
    }
    if (const auto node = document.find(kBindingsField); node != document.end()) {
        auto bindings = readBindings(*node, fallback.bindings);
        if (!bindings) {
            return std::unexpected(bindings.error());
        }
        result.bindings = *bindings;
    }
    return result;
}

} // namespace tinytracks::settings
