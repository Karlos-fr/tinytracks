/**
 * @file settings.hpp
 * @brief Déclare les réglages du joueur (langue, ambiance, durée du jour, météo, qualité,
 *        ouvrages, flou de profondeur, touches) et leur sérialisation JSON stricte, indépendante
 *        du monde et du moteur.
 */
#pragma once

#include "i18n/catalog.hpp"
#include "settings/key_bindings.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

/** @brief Réglages du joueur, séparés des données de monde. */
namespace tinytracks::settings {

/** @brief Langue choisie par le joueur. */
enum class LanguagePreference : std::uint8_t {
    /** @brief Langue du système, anglais si elle n'est pas disponible (par défaut). */
    System,
    /** @brief Français. */
    French,
    /** @brief Anglais. */
    English,
    /** @brief Pseudo-locale de contrôle des dimensions, proposée seulement en débogage. */
    Pseudo,
};

/** @brief Ambiance lumineuse du plateau. */
enum class Ambience : std::uint8_t {
    /** @brief Après-midi doré, heure figée. */
    GoldenAfternoon,
    /** @brief Matin doux. */
    SoftMorning,
    /** @brief Fin de journée. */
    Evening,
    /** @brief Nuit (P8.B1). */
    Night,
    /** @brief Cycle jour/nuit (P8.B1, par défaut) : l'heure du monde avance. */
    DayCycle,
};

/** @brief Durée réelle d'une journée du cycle jour/nuit (P8.B1). */
enum class DayLength : std::uint8_t {
    /** @brief Quatre minutes. */
    Short,
    /** @brief Dix minutes (par défaut). */
    Medium,
    /** @brief Vingt minutes. */
    Long,
};

/** @brief Météo choisie par le joueur (P8.B4). */
enum class Weather : std::uint8_t {
    /** @brief Épisodes automatiques de pluie et de neige (par défaut). */
    Automatic,
    /** @brief Toujours beau temps. */
    Clear,
    /** @brief Pluie continue. */
    Rain,
    /** @brief Neige continue. */
    Snow,
};

/** @brief Saison choisie par le joueur (N4.3). */
enum class Season : std::uint8_t {
    /** @brief Les saisons défilent avec les journées du jeu (par défaut). */
    Automatic,
    /** @brief Printemps figé. */
    Spring,
    /** @brief Été figé. */
    Summer,
    /** @brief Automne figé. */
    Autumn,
    /** @brief Hiver figé. */
    Winter,
};

/** @brief Niveau de qualité graphique demandé au rendu. */
enum class GraphicsQuality : std::uint8_t {
    /** @brief Haute (défaut sur bureau) : ombres 2048², 12 échantillons PCF, MSAA 4×. */
    High,
    /** @brief Moyenne (défaut sur Android et Web) : ombres 1024², 8 échantillons PCF, MSAA 4×. */
    Medium,
    /** @brief Basse : ombres 1024², 4 échantillons PCF, flou en quart de résolution, sans MSAA. */
    Low,
};

/** @brief Style des ouvrages d'art posés automatiquement (supports et ponts). */
enum class StructureStyle : std::uint8_t {
    /** @brief Bois miel et laiton (par défaut). */
    WoodBrass,
    /** @brief Briques grises bleutées, façon TrixBrix. */
    TrixBrix,
};

/** @brief Version entière du format de settings.json. */
inline constexpr std::int64_t kSettingsFormatVersion{1};

/** @brief Taille maximale acceptée pour settings.json, en octets. */
inline constexpr std::size_t kMaxSettingsBytes{std::size_t{16} * 1024};

/** @brief Réglages du joueur ; les valeurs par défaut sont celles d'une première partie. */
struct Settings {
    /** @brief Langue de l'interface. */
    LanguagePreference language{LanguagePreference::System};
    /** @brief Ambiance lumineuse. */
    Ambience ambience{Ambience::DayCycle};
    /**
     * @brief Durée d'une journée du cycle ; propriété facultative « day_length » de
     *        settings.json (format 1 inchangé), dix minutes si elle est absente.
     */
    DayLength dayLength{DayLength::Medium};
    /**
     * @brief Météo ; propriété facultative « weather » de settings.json (format 1 inchangé),
     *        épisodes automatiques si elle est absente.
     */
    Weather weather{Weather::Automatic};
    /**
     * @brief Saison ; propriété facultative « season » de settings.json (format 1 inchangé),
     *        saisons qui défilent si elle est absente.
     */
    Season season{Season::Automatic};
    /** @brief Qualité graphique. */
    GraphicsQuality quality{GraphicsQuality::High};
    /**
     * @brief Style des ouvrages ; propriété facultative de settings.json (format 1 inchangé),
     *        bois et laiton si elle est absente.
     */
    StructureStyle structureStyle{StructureStyle::WoodBrass};
    /**
     * @brief Flou de profondeur (tilt-shift) du rendu ; propriété facultative « depth_blur » de
     *        settings.json (format 1 inchangé), activé si elle est absente.
     */
    bool depthBlur{true};
    /** @brief Affectations des actions réaffectables. */
    KeyBindings bindings{};

    /**
     * @brief Compare deux jeux de réglages.
     * @param other Réglages comparés.
     * @return Vrai si tous les champs sont identiques.
     */
    [[nodiscard]] bool operator==(const Settings &other) const noexcept = default;
};

/** @brief Motifs stables de refus d'un settings.json. */
enum class SettingsErrorCode : std::uint8_t {
    /** @brief Document plus grand que kMaxSettingsBytes. */
    TooLarge,
    /** @brief JSON mal formé, clé dupliquée ou encodage invalide. */
    Syntax,
    /** @brief La racine ou une section n'est pas un objet JSON. */
    NotObject,
    /** @brief format_version absent ou différent de kSettingsFormatVersion. */
    UnsupportedVersion,
    /** @brief Propriété inconnue. */
    UnknownField,
    /** @brief Valeur du mauvais type JSON. */
    WrongType,
    /**
     * @brief Chaîne qui ne correspond à aucune valeur connue (langue, ambiance, durée du jour,
     *        météo, qualité, style).
     */
    UnknownValue,
    /** @brief Nom d'action inconnu dans key_bindings. */
    UnknownAction,
    /** @brief Nom de touche ou de combinaison inconnu. */
    UnknownKey,
    /** @brief Touche réservée (Échap, Maj, Ctrl seul, Alt). */
    ReservedKey,
    /** @brief Combinaison affectée deux fois. */
    Conflict,
    /** @brief Plus de kSlotsPerAction combinaisons pour une action. */
    TooManyKeys,
};

/** @brief Refus d'un settings.json, avec la propriété fautive pour le diagnostic. */
struct SettingsError {
    /** @brief Motif stable. */
    SettingsErrorCode code{SettingsErrorCode::Syntax};
    /** @brief Chemin ASCII de la propriété fautive (« key_bindings.copy »), vide si global. */
    std::string field;
};

/**
 * @brief Donne le nom stable d'une préférence de langue.
 * @param language Préférence connue.
 * @return « system », « fr », « en » ou « pseudo » ; vide si inconnue.
 */
[[nodiscard]] std::string_view languageName(LanguagePreference language) noexcept;

/**
 * @brief Donne le nom stable d'une ambiance.
 * @param ambience Ambiance connue.
 * @return « day_cycle », « soft_morning », « golden_afternoon », « evening » ou « night » ;
 *         vide si inconnue.
 */
[[nodiscard]] std::string_view ambienceName(Ambience ambience) noexcept;

/**
 * @brief Donne le nom stable d'un niveau de qualité.
 * @param quality Niveau connu.
 * @return « high », « medium » ou « low » ; vide si inconnu.
 */
[[nodiscard]] std::string_view qualityName(GraphicsQuality quality) noexcept;

/**
 * @brief Donne le nom stable d'une durée de journée.
 * @param length Durée connue.
 * @return « short », « medium » ou « long » ; vide si inconnue.
 */
[[nodiscard]] std::string_view dayLengthName(DayLength length) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une durée de journée.
 * @param length Durée connue.
 * @return Clé « ui.options.day_length.<nom> », vide si inconnue.
 */
[[nodiscard]] std::string_view dayLengthLabelKey(DayLength length) noexcept;

/**
 * @brief Énumère les durées de journée dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique : courte, moyenne, longue.
 */
[[nodiscard]] std::span<const DayLength> dayLengthChoices() noexcept;

/**
 * @brief Donne la durée réelle d'une journée.
 * @param length Durée choisie.
 * @return 240, 600 ou 1 200 secondes.
 */
[[nodiscard]] double dayLengthSeconds(DayLength length) noexcept;

/**
 * @brief Donne le nom stable d'une météo.
 * @param weather Météo connue.
 * @return « automatic », « clear », « rain » ou « snow » ; vide si inconnue.
 */
[[nodiscard]] std::string_view weatherName(Weather weather) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une météo.
 * @param weather Météo connue.
 * @return Clé « ui.options.weather.<nom> », vide si inconnue.
 */
[[nodiscard]] std::string_view weatherLabelKey(Weather weather) noexcept;

/**
 * @brief Énumère les météos dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique : automatique, beau temps, pluie, neige.
 */
[[nodiscard]] std::span<const Weather> weatherChoices() noexcept;

/**
 * @brief Donne le nom stable d'une saison.
 * @param season Saison connue.
 * @return « automatic », « spring », « summer », « autumn » ou « winter » ; vide si inconnue.
 */
[[nodiscard]] std::string_view seasonName(Season season) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une saison.
 * @param season Saison connue.
 * @return Clé « ui.options.season.<nom> », vide si inconnue.
 */
[[nodiscard]] std::string_view seasonLabelKey(Season season) noexcept;

/**
 * @brief Énumère les saisons dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique : automatique, printemps, été, automne, hiver.
 */
[[nodiscard]] std::span<const Season> seasonChoices() noexcept;

/**
 * @brief Donne le nom stable d'un style d'ouvrage.
 * @param style Style connu.
 * @return « wood_brass » ou « trixbrix » ; vide si inconnu.
 */
[[nodiscard]] std::string_view structureStyleName(StructureStyle style) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'un style d'ouvrage.
 * @param style Style connu.
 * @return Clé « ui.options.structures.<nom> », vide si inconnu.
 */
[[nodiscard]] std::string_view structureStyleLabelKey(StructureStyle style) noexcept;

/**
 * @brief Énumère les styles d'ouvrage dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique : bois et laiton, briques grises.
 */
[[nodiscard]] std::span<const StructureStyle> structureStyleChoices() noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une préférence de langue.
 * @param language Préférence connue.
 * @return Clé « ui.options.language.<nom> », vide si inconnue.
 */
[[nodiscard]] std::string_view languageLabelKey(LanguagePreference language) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une ambiance.
 * @param ambience Ambiance connue.
 * @return Clé « ui.options.ambience.<nom> », vide si inconnue.
 */
[[nodiscard]] std::string_view ambienceLabelKey(Ambience ambience) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'un niveau de qualité.
 * @param quality Niveau connu.
 * @return Clé « ui.options.quality.<nom> », vide si inconnu.
 */
[[nodiscard]] std::string_view qualityLabelKey(GraphicsQuality quality) noexcept;

/**
 * @brief Énumère les langues proposées dans le menu.
 * @param includePseudo Vrai pour ajouter la pseudo-locale (builds de débogage).
 * @return Vue statique : Système, Français, English, puis Pseudo si demandé.
 */
[[nodiscard]] std::span<const LanguagePreference> languageChoices(bool includePseudo) noexcept;

/**
 * @brief Énumère les ambiances dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique des cinq ambiances : cycle jour/nuit, puis les quatre heures figées.
 */
[[nodiscard]] std::span<const Ambience> ambienceChoices() noexcept;

/**
 * @brief Énumère les niveaux de qualité dans l'ordre du menu.
 * @param none Aucun paramètre.
 * @return Vue statique : haute, moyenne, basse.
 */
[[nodiscard]] std::span<const GraphicsQuality> qualityChoices() noexcept;

/**
 * @brief Résout la langue effective de l'interface.
 * @param language Préférence du joueur.
 * @param systemLocale Identifiant de locale du système (« fr_FR.UTF-8 », « en-US »…).
 * @return Locale du catalogue : celle du système pour System, sinon celle choisie.
 */
[[nodiscard]] i18n::Locale resolveLanguage(LanguagePreference language,
                                           std::string_view systemLocale);

/**
 * @brief Écrit les réglages en JSON UTF-8 lisible, indenté de quatre espaces.
 * @param settings Réglages à écrire.
 * @return Document complet terminé par un saut de ligne, avec format_version.
 */
[[nodiscard]] std::string serializeSettings(const Settings &settings);

/**
 * @brief Lit un settings.json en validation stricte.
 *
 * Les propriétés absentes prennent la valeur de fallback ; une action absente de
 * key_bindings garde ses combinaisons de fallback, une action présente les remplace toutes
 * (tableau de zéro à deux combinaisons). Le résultat complet doit respecter l'invariant de
 * KeyBindings. Aucune valeur partielle n'est retournée en cas d'erreur : l'appelant garde
 * ses réglages courants.
 * @param text Document JSON UTF-8, au plus kMaxSettingsBytes octets.
 * @param fallback Valeurs utilisées pour les propriétés absentes.
 * @return Réglages complets, ou refus typé.
 */
[[nodiscard]] std::expected<Settings, SettingsError> parseSettings(std::string_view text,
                                                                   const Settings &fallback);

} // namespace tinytracks::settings
