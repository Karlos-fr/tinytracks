/**
 * @file catalog.hpp
 * @brief Résolution des locales et formatage nommé des traductions intégrées.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

/** @brief Internationalisation indépendante des plateformes et du rendu. */
namespace tinytracks::i18n {

/** @brief Entrée immuable d'un catalogue intégré. */
struct TranslationEntry {
    /** @brief Clé stable et indépendante de la langue. */
    std::string_view key;
    /** @brief Texte UTF-8 associé. */
    std::string_view value;
};

/** @brief Langues disponibles dans ce premier socle. */
enum class Locale : std::uint8_t {
    /** @brief Anglais et langue de repli. */
    English,
    /** @brief Français. */
    French,
    /** @brief Pseudo-locale de contrôle des dimensions. */
    Pseudo,
};

/** @brief Erreurs stables de formatage. */
enum class FormatError : std::uint8_t {
    /** @brief Clé absente de tous les catalogues. */
    UnknownKey,
    /** @brief Accolades invalides dans la traduction. */
    InvalidTemplate,
    /** @brief Paramètre obligatoire absent. */
    MissingArgument,
    /** @brief Paramètre transmis mais inutilisé. */
    ExtraArgument,
};

/** @brief Arguments de traduction nommés. */
using Arguments = std::map<std::string, std::string, std::less<>>;

/**
 * @brief Sélectionne une locale de base depuis un identifiant système ou BCP 47.
 * @param name Locale demandée, éventuellement avec région ou encodage.
 * @return Locale disponible ou anglais par défaut.
 */
inline Locale resolveLocale(std::string_view name) {
    std::string normalized(name);
    for (char &c : normalized) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    if (normalized == "qps-ploc") {
        return Locale::Pseudo;
    }
    const auto separator = normalized.find_first_of("-_.@");
    const auto base = normalized.substr(0, separator);
    return base == "fr" || base == "french" ? Locale::French : Locale::English;
}

/** @brief Vues des catalogues, regroupées par langue pour expliciter leur rôle. */
struct CatalogViews {
    /** @brief Catalogue de repli anglais. */
    std::span<const TranslationEntry> english;
    /** @brief Catalogue français, éventuellement vide. */
    std::span<const TranslationEntry> french;
    /** @brief Catalogue de contrôle des dimensions. */
    std::span<const TranslationEntry> pseudo;
};

/** @brief Traducteur à catalogues immuables et sélection de langue à chaud. */
class Catalogs {
public:
    /**
     * @brief Associe des catalogues dont les données restent valides durant l'utilisation.
     * @param views Catalogues empruntés par langue.
     * @return Aucun (constructeur).
     */
    explicit Catalogs(CatalogViews views) noexcept
        : english_(views.english), french_(views.french), pseudo_(views.pseudo) {
    }

    /**
     * @brief Change la locale utilisée pour les consultations suivantes.
     * @param locale Langue souhaitée.
     * @return Aucun (void).
     */
    void setLocale(Locale locale) noexcept {
        locale_ = locale;
    }

    /**
     * @brief Consulte la locale active.
     * @param none Aucun paramètre.
     * @return Locale sélectionnée.
     */
    [[nodiscard]] Locale locale() const noexcept {
        return locale_;
    }

    /**
     * @brief Traduit une clé, avec repli anglais puis clé visible pour signaler l'erreur.
     * @param key Clé stable.
     * @return Vue du texte ou de la clé fournie.
     */
    [[nodiscard]] std::string_view text(std::string_view key) const noexcept {
        const auto found = lookup(key);
        return found ? *found : key;
    }

    /**
     * @brief Remplace les paramètres nommés en un passage sans interpréter leur contenu.
     * @param key Clé du modèle de traduction.
     * @param args Arguments nommés attendus par le modèle.
     * @return Texte formaté ou erreur stable.
     */
    [[nodiscard]] std::expected<std::string, FormatError> format(std::string_view key,
                                                                 const Arguments &args) const {
        const auto found = lookup(key);
        if (!found) {
            return std::unexpected(FormatError::UnknownKey);
        }
        std::string output;
        Arguments unused = args;
        for (std::size_t offset = 0; offset < found->size();) {
            const char c = (*found)[offset];
            if (c == '}') {
                return std::unexpected(FormatError::InvalidTemplate);
            }
            if (c != '{') {
                output += c;
                ++offset;
                continue;
            }
            const auto end = found->find('}', offset + 1);
            if (end == std::string_view::npos || end == offset + 1) {
                return std::unexpected(FormatError::InvalidTemplate);
            }
            const auto name = found->substr(offset + 1, end - offset - 1);
            if (name.find('{') != std::string_view::npos) {
                return std::unexpected(FormatError::InvalidTemplate);
            }
            const auto argument = args.find(name);
            if (argument == args.end()) {
                return std::unexpected(FormatError::MissingArgument);
            }
            output += argument->second;
            const auto used = unused.find(name);
            if (used != unused.end()) {
                unused.erase(used);
            }
            offset = end + 1;
        }
        if (!unused.empty()) {
            return std::unexpected(FormatError::ExtraArgument);
        }
        return output;
    }

    /**
     * @brief Sélectionne le singulier ou pluriel cardinal entier anglais/français ; aucun texte du
     *        jeu ne l'utilise encore, seuls les tests de catalogues l'exercent.
     * @param key Clé de base sans suffixe .one ou .other.
     * @param count Quantité entière positive ou nulle.
     * @return Texte formaté avec count ou erreur.
     */
    [[nodiscard]] std::expected<std::string, FormatError> plural(std::string_view key,
                                                                 std::uint64_t count) const {
        const bool singular = count == 1 || (locale_ == Locale::French && count == 0);
        return format(std::string(key) + (singular ? ".one" : ".other"),
                      {{"count", std::to_string(count)}});
    }

private:
    /**
     * @brief Recherche une clé dans la langue active puis le catalogue anglais.
     * @param key Clé stable.
     * @return Vue du texte ou absence de valeur.
     */
    [[nodiscard]] std::optional<std::string_view> lookup(std::string_view key) const noexcept {
        const auto selected =
            locale_ == Locale::French ? french_ : (locale_ == Locale::Pseudo ? pseudo_ : english_);
        for (const auto &entry : selected) {
            if (entry.key == key) {
                return entry.value;
            }
        }
        for (const auto &entry : english_) {
            if (entry.key == key) {
                return entry.value;
            }
        }
        return std::nullopt;
    }

    /** @brief Catalogue anglais de repli. */
    std::span<const TranslationEntry> english_;
    /** @brief Catalogue français. */
    std::span<const TranslationEntry> french_;
    /** @brief Pseudo-locale de développement. */
    std::span<const TranslationEntry> pseudo_;
    /** @brief Locale courante. */
    Locale locale_{Locale::English};
};

} // namespace tinytracks::i18n
