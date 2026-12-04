/**
 * @file options_menu_text.cpp
 * @brief Compose les textes du menu Options : clés des onglets, sections et messages, puis
 *        textes traduits d'une image selon la langue et la disposition du clavier.
 */
#include "ui/options_menu.hpp"

#include <algorithm>
#include <utility>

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
    case OptionsSection::Season:
        return "ui.options.section.season";
    }
    return {};
}

/**
 * @brief Donne la clé de traduction de l'état affiché par l'interrupteur du flou de profondeur.
 * @param enabled Vrai si le flou est activé.
 * @return Clé de traduction de l'état.
 */
std::string_view depthBlurLabelKey(bool enabled) noexcept {
    return enabled ? "ui.options.depth_blur.on" : "ui.options.depth_blur.off";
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

} // namespace tinytracks::ui
