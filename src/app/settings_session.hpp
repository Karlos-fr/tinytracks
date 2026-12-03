/**
 * @file settings_session.hpp
 * @brief Déclare les réglages du joueur pendant une session : lecture et écriture de
 *        settings.json, langue des catalogues et réglages de rendu transmis au renderer.
 */
#pragma once

#include "i18n/catalog.hpp"
#include "i18n/catalog_data.hpp"
#include "platform/common/services.hpp"
#include "rendering/renderer.hpp"
#include "settings/settings.hpp"
#include "settings/settings_store.hpp"

#include <optional>
#include <string>
#include <string_view>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Réglages courants, leur stockage et leur application à la langue et au rendu.
 *
 * Les échecs de stockage ne sont pas affichés ici : poll et saveIfNeeded rendent la clé du
 * message bref à montrer, que la session affiche.
 */
class SettingsSession {
public:
    /**
     * @brief Associe le renderer qui reçoit les réglages de rendu.
     * @param renderer Renderer non propriétaire, qui doit survivre à l'objet.
     * @return Aucun (constructeur).
     */
    explicit SettingsSession(rendering::IRenderer &renderer) noexcept;

    /**
     * @brief Repart des réglages par défaut, de la langue du système et du rendu actif, puis
     *        lance la lecture de settings.json.
     * @param systemLocale Locale du système (ou de l'override de développement).
     * @param storage Stockage non propriétaire, nul s'il est indisponible ; il doit survivre
     *        jusqu'à stop.
     * @return Aucun (void).
     */
    void start(std::string_view systemLocale, platform::IStorage *storage);

    /**
     * @brief Applique les réglages courants à la langue et au rendu ; le renderer ne reçoit que
     *        de vrais changements (une nouvelle qualité recrée ses cibles).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void apply();

    /**
     * @brief Note un réglage modifié par le joueur : il est appliqué aussitôt et sera écrit.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void markChanged();

    /**
     * @brief Récupère la réponse du stockage : application des réglages lus, sauf si le joueur
     *        a déjà changé un réglage entre-temps.
     * @param none Aucun paramètre.
     * @return Clé du message d'échec de lecture ou d'écriture à afficher, vide sinon.
     */
    [[nodiscard]] std::string_view poll();

    /**
     * @brief Écrit les réglages modifiés quand rien ne s'y oppose.
     * @param deferred Vrai pour remettre l'écriture : menu encore ouvert ou opération de circuit
     *        en cours (le stockage n'accepte qu'une requête à la fois, le circuit passe d'abord).
     * @return Clé du message d'échec à afficher si la requête est refusée, vide sinon.
     */
    [[nodiscard]] std::string_view saveIfNeeded(bool deferred);

    /**
     * @brief Tente d'écrire sans attendre les réglages modifiés puis libère le stockage, à
     *        l'arrêt de la session.
     *
     * Le stockage de bureau répond immédiatement ; un stockage asynchrone (Web) qui n'a pas
     * encore répondu perd cette dernière écriture, sans erreur.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stop() noexcept;

    /**
     * @brief Indique si une requête de réglages occupe le stockage.
     * @param none Aucun paramètre.
     * @return Vrai jusqu'à la réponse de la requête en cours.
     */
    [[nodiscard]] bool busy() const noexcept;

    /**
     * @brief Consulte les réglages courants.
     * @param none Aucun paramètre.
     * @return Référence valable pendant toute la vie de l'objet.
     */
    [[nodiscard]] const settings::Settings &current() const noexcept;

    /**
     * @brief Donne accès aux réglages courants pour le menu Options, qui les modifie en place ;
     *        un changement doit être signalé par markChanged.
     * @param none Aucun paramètre.
     * @return Référence valable pendant toute la vie de l'objet.
     */
    [[nodiscard]] settings::Settings &edit() noexcept;

    /**
     * @brief Consulte les traductions de la langue active.
     * @param none Aucun paramètre.
     * @return Catalogues intégrés au programme, langue choisie par apply.
     */
    [[nodiscard]] const i18n::Catalogs &catalogs() const noexcept;

private:
    /** @brief Renderer non propriétaire qui reçoit les réglages de rendu. */
    rendering::IRenderer &renderer_;
    /** @brief Catalogues générés et intégrés au programme. */
    i18n::Catalogs catalogs_{
        {.english = i18n::kEnglish, .french = i18n::kFrench, .pseudo = i18n::kPseudo}};
    /** @brief Locale du système (ou de l'override de développement) donnée à start. */
    std::string systemLocale_;
    /** @brief Réglages courants du joueur. */
    settings::Settings settings_{};
    /** @brief Lecture et écriture de settings.json sur le stockage de la session. */
    settings::SettingsStore store_{nullptr};
    /** @brief Vrai une fois la lecture de settings.json terminée (ou impossible). */
    bool loaded_{};
    /** @brief Vrai si des réglages modifiés attendent d'être écrits. */
    bool dirty_{};
    /** @brief Réglages de rendu transmis en dernier au renderer, ou absence. */
    std::optional<rendering::RenderSettings> appliedRender_;
};

} // namespace tinytracks::app
