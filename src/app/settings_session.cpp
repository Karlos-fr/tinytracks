/**
 * @file settings_session.cpp
 * @brief Implémente la lecture, l'écriture et l'application des réglages du joueur.
 */
#include "app/settings_session.hpp"

#include "app/render_preferences.hpp"

#include <exception>
#include <utility>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Associe le renderer qui reçoit les réglages de rendu.
 * @param renderer Renderer non propriétaire, qui doit survivre à l'objet.
 * @return Aucun (constructeur).
 */
SettingsSession::SettingsSession(rendering::IRenderer &renderer) noexcept : renderer_(renderer) {
}

/**
 * @brief Repart des réglages par défaut, de la langue du système et du rendu actif, puis lance
 *        la lecture de settings.json.
 * @param systemLocale Locale du système.
 * @param storage Stockage non propriétaire, nul s'il est indisponible.
 * @return Aucun (void).
 */
void SettingsSession::start(std::string_view systemLocale, platform::IStorage *storage) {
    systemLocale_ = std::string(systemLocale);
    settings_ = {};
    // Sans fichier, la qualité et l'ambiance restent celles choisies par la plateforme.
    if (const auto active = renderer_.activeRenderSettings()) {
        settings_.ambience = toSettingsAmbience(active->ambience);
        settings_.quality = toGraphicsQuality(active->quality);
        settings_.depthBlur = active->depthBlur;
        appliedRender_ = active;
    } else {
        appliedRender_.reset();
    }
    catalogs_.setLocale(settings::resolveLanguage(settings_.language, systemLocale_));
    store_ = settings::SettingsStore{storage};
    dirty_ = false;
    // Un refus immédiat (stockage occupé) laisse simplement les réglages par défaut.
    loaded_ = !store_.requestLoad(settings_).has_value();
}

/**
 * @brief Applique les réglages courants à la langue et au rendu.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void SettingsSession::apply() {
    catalogs_.setLocale(settings::resolveLanguage(settings_.language, systemLocale_));
    const auto wanted = toRenderSettings(settings_);
    if (!appliedRender_ || appliedRender_->ambience != wanted.ambience ||
        appliedRender_->quality != wanted.quality ||
        appliedRender_->depthBlur != wanted.depthBlur) {
        renderer_.applyRenderSettings(wanted);
        appliedRender_ = wanted;
    }
}

/**
 * @brief Note un réglage modifié par le joueur, appliqué aussitôt et écrit plus tard.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void SettingsSession::markChanged() {
    dirty_ = true;
    apply();
}

/**
 * @brief Récupère la réponse du stockage des réglages.
 * @param none Aucun paramètre.
 * @return Clé du message d'échec à afficher, vide sinon.
 */
std::string_view SettingsSession::poll() {
    auto event = store_.poll();
    if (!event) {
        return {};
    }
    if (event->operation == settings::StoreOperation::Load) {
        loaded_ = true;
        // Un choix fait dans le menu avant la réponse (stockage Web lent) reste prioritaire.
        if (event->status == settings::StoreStatus::Ok && !dirty_) {
            settings_ = std::move(event->settings);
            apply();
        }
        return event->needsWarning() ? "ui.options.load_failed" : std::string_view{};
    }
    return event->needsWarning() ? "ui.options.save_failed" : std::string_view{};
}

/**
 * @brief Écrit les réglages modifiés quand rien ne s'y oppose.
 * @param deferred Vrai pour remettre l'écriture (menu ouvert ou circuit en cours).
 * @return Clé du message d'échec à afficher si la requête est refusée, vide sinon.
 */
std::string_view SettingsSession::saveIfNeeded(bool deferred) {
    if (!dirty_ || !loaded_ || deferred || store_.busy()) {
        return {};
    }
    dirty_ = false;
    if (!store_.requestSave(settings_)) {
        return "ui.options.save_failed";
    }
    return {};
}

/**
 * @brief Tente d'écrire sans attendre les réglages modifiés puis libère le stockage.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void SettingsSession::stop() noexcept {
    if (dirty_) {
        try {
            if (store_.busy()) {
                static_cast<void>(store_.poll());
            }
            if (!store_.busy() && store_.requestSave(settings_)) {
                static_cast<void>(store_.poll());
            }
        } catch (const std::exception &) {
            // L'arrêt ne doit jamais échouer à cause des réglages.
            static_cast<void>(0);
        }
        dirty_ = false;
    }
    store_ = settings::SettingsStore{nullptr};
}

/**
 * @brief Indique si une requête de réglages occupe le stockage.
 * @param none Aucun paramètre.
 * @return Vrai jusqu'à la réponse de la requête en cours.
 */
bool SettingsSession::busy() const noexcept {
    return store_.busy();
}

/**
 * @brief Consulte les réglages courants.
 * @param none Aucun paramètre.
 * @return Référence valable pendant toute la vie de l'objet.
 */
const settings::Settings &SettingsSession::current() const noexcept {
    return settings_;
}

/**
 * @brief Donne accès aux réglages courants pour le menu Options.
 * @param none Aucun paramètre.
 * @return Référence valable pendant toute la vie de l'objet.
 */
settings::Settings &SettingsSession::edit() noexcept {
    return settings_;
}

/**
 * @brief Consulte les traductions de la langue active.
 * @param none Aucun paramètre.
 * @return Catalogues intégrés au programme.
 */
const i18n::Catalogs &SettingsSession::catalogs() const noexcept {
    return catalogs_;
}

} // namespace tinytracks::app
