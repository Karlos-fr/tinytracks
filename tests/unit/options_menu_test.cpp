/**
 * @file options_menu_test.cpp
 * @brief Vérifie la logique du menu Options sans dessin : onglets, disposition, ouverture
 *        animée, navigation souris et clavier, capture de touche, règle d'Échap et traductions.
 */
#include "i18n/catalog_data.hpp"
#include "ui/options_menu.hpp"
#include "ui/sky_clock.hpp"

#include <cmath>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using namespace tinytracks::ui;
using tinytracks::core::Vec2;
using tinytracks::core::Viewport;
using tinytracks::settings::Action;
using tinytracks::settings::Key;
using tinytracks::settings::KeyChord;
using tinytracks::settings::Settings;

/** @brief Surface de bureau de référence, en pixels logiques. */
constexpr Viewport kDesktop{1280.0, 720.0};

/** @brief Durée d'une image de test, en secondes. */
constexpr double kFrame{1.0 / 60.0};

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
 * @brief Indique si un rectangle est entièrement contenu dans un autre.
 * @param inner Rectangle intérieur.
 * @param outer Rectangle extérieur.
 * @return Vrai si inner est inclus dans outer.
 */
bool inside(const Rect &inner, const Rect &outer) {
    return inner.width > 0.0 && inner.height > 0.0 && inner.x >= outer.x - 1e-9 &&
           inner.y >= outer.y - 1e-9 && inner.x + inner.width <= outer.x + outer.width + 1e-9 &&
           inner.y + inner.height <= outer.y + outer.height + 1e-9;
}

/**
 * @brief Indique si deux rectangles se chevauchent.
 * @param first Premier rectangle.
 * @param second Second rectangle.
 * @return Vrai si leurs intérieurs se recouvrent.
 */
bool overlaps(const Rect &first, const Rect &second) {
    return first.x < second.x + second.width && second.x < first.x + first.width &&
           first.y < second.y + second.height && second.y < first.y + first.height;
}

/**
 * @brief Fait avancer le menu d'une image sans entrée.
 * @param menu Menu testé.
 * @param settings Réglages modifiés par le menu.
 * @param seconds Durée de l'image.
 * @return Conséquences de l'image.
 */
OptionsMenuEvents idle(OptionsMenuController &menu, Settings &settings, double seconds = kFrame) {
    return menu.update(settings, {}, kDesktop, seconds);
}

/**
 * @brief Appuie sur une touche pendant une image.
 * @param menu Menu testé.
 * @param settings Réglages modifiés par le menu.
 * @param key Touche appuyée.
 * @param control Vrai si Ctrl est maintenu.
 * @param shift Vrai si Maj est maintenue.
 * @return Conséquences de l'image.
 */
OptionsMenuEvents press(OptionsMenuController &menu, Settings &settings, Key key,
                        bool control = false, bool shift = false) {
    OptionsMenuInput input{};
    input.key = KeyChord{key, control};
    input.shift = shift;
    return menu.update(settings, input, kDesktop, kFrame);
}

/**
 * @brief Laisse se terminer les transitions en cours (ouverture, onglet, ressorts).
 * @param menu Menu testé.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void settle(OptionsMenuController &menu, Settings &settings) {
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(idle(menu, settings));
    }
}

/**
 * @brief Clique en un point : appui puis relâchement sans glissement.
 * @param menu Menu testé.
 * @param settings Réglages modifiés par le menu.
 * @param point Position du clic, en pixels logiques.
 * @return Conséquences de l'image du relâchement, fusionnées avec celles de l'appui.
 */
OptionsMenuEvents click(OptionsMenuController &menu, Settings &settings, Vec2 point) {
    OptionsMenuInput down{};
    down.pointer = point;
    down.pressed = true;
    const auto first = menu.update(settings, down, kDesktop, kFrame);
    OptionsMenuInput up{};
    up.pointer = point;
    up.released = true;
    up.tap = true;
    auto second = menu.update(settings, up, kDesktop, kFrame);
    second.changed = second.changed || first.changed;
    second.closed = second.closed || first.closed;
    return second;
}

/**
 * @brief Clique au centre d'un élément du menu.
 * @param menu Menu testé.
 * @param settings Réglages modifiés par le menu.
 * @param item Élément visé.
 * @return Conséquences du clic.
 */
OptionsMenuEvents clickItem(OptionsMenuController &menu, Settings &settings, OptionsItem item) {
    return click(menu, settings, optionsItemBounds(menu.view().layout, item).center());
}

/**
 * @brief Indique si un élément figure parmi les éléments visibles de la vue.
 * @param view Vue du menu.
 * @param item Élément recherché.
 * @return Vrai si l'élément est visible.
 */
bool isShown(const OptionsMenuView &view, OptionsItem item) {
    for (std::size_t index = 0; index < view.itemCount; ++index) {
        if (view.items[index].item == item) {
            return true;
        }
    }
    return false;
}

/**
 * @brief Clique sur la languette d'un onglet puis laisse la transition se terminer.
 * @param menu Menu testé.
 * @param settings Réglages modifiés par le menu.
 * @param tab Onglet visé.
 * @return Aucun (void).
 */
void clickTab(OptionsMenuController &menu, Settings &settings, OptionsTab tab) {
    static_cast<void>(
        clickItem(menu, settings, {OptionsItemKind::Tab, static_cast<std::size_t>(tab), 0}));
    settle(menu, settings);
}

/**
 * @brief Ouvre le menu et laisse l'animation se terminer.
 * @param menu Menu testé.
 * @param settings Réglages courants.
 * @return Aucun (void).
 */
void openFully(OptionsMenuController &menu, Settings &settings) {
    menu.open(settings);
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(idle(menu, settings));
    }
}

/**
 * @brief Cherche la vue d'un élément.
 * @param view Vue du menu.
 * @param item Élément recherché.
 * @return Vue de l'élément.
 */
const OptionsItemView &itemView(const OptionsMenuView &view, OptionsItem item) {
    for (std::size_t index = 0; index < view.itemCount; ++index) {
        if (view.items[index].item == item) {
            return view.items[index];
        }
    }
    throw std::runtime_error("item missing from view");
}

/**
 * @brief Indique si une clé existe dans un catalogue.
 * @param catalog Catalogue généré.
 * @param key Clé recherchée.
 * @return Vrai si la clé est présente.
 */
bool hasKey(std::span<const tinytracks::i18n::TranslationEntry> catalog, std::string_view key) {
    for (const auto &entry : catalog) {
        if (entry.key == key) {
            return true;
        }
    }
    return false;
}

/**
 * @brief Exige qu'une clé existe en anglais et en français.
 * @param key Clé de traduction.
 * @return Aucun (void).
 */
void requireTranslated(std::string_view key) {
    using tinytracks::i18n::kEnglish;
    using tinytracks::i18n::kFrench;
    if (key.empty() || !hasKey(kEnglish, key) || !hasKey(kFrench, key)) {
        throw std::runtime_error("missing translation: " + std::string(key));
    }
}

/**
 * @brief Vérifie la disposition selon le viewport.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testLayout() {
    const auto layout = makeOptionsMenuLayout(kDesktop, false);
    // 720 pixels donneraient 1,2 ; la hauteur de l'onglet Touches (douze actions) borne l'échelle.
    require(layout.visible && layout.scale > 0.9 && layout.scale <= 1.2 + 1e-9, "desktop scale");
    require(std::abs(layout.panel.center().x - 640.0) < 1e-9 &&
                std::abs(layout.panel.center().y - 360.0) < 1e-9,
            "panel centered");
    require(inside(layout.panel, Rect{0.0, 0.0, kDesktop.width, kDesktop.height}),
            "panel inside viewport");
    require(layout.panel.width < 640.0, "single column panel is compact");
    require(layout.dropdownEntryCounts[0] == 3, "three languages without pseudo");
    require(inside(layout.close, layout.panel) && inside(layout.resetKeys, layout.panel) &&
                inside(layout.notice, layout.panel) && inside(layout.title, layout.panel),
            "buttons inside panel");
    // Barre d'onglets sous le titre, trois languettes séparées dans leur plateau.
    require(inside(layout.tabBar, layout.panel) && !overlaps(layout.tabBar, layout.title) &&
                layout.tabBar.y >= layout.title.y + layout.title.height,
            "tab bar below the title");
    for (std::size_t tab = 0; tab < kOptionsTabCount; ++tab) {
        require(inside(layout.tabs[tab], layout.tabBar), "tab inside its tray");
        if (tab > 0) {
            require(!overlaps(layout.tabs[tab - 1], layout.tabs[tab]) &&
                        layout.tabs[tab - 1].x < layout.tabs[tab].x,
                    "tabs side by side");
        }
    }
    require(inside(layout.content, layout.panel) && !overlaps(layout.content, layout.tabBar) &&
                !overlaps(layout.content, layout.notice),
            "content between the tabs and the notice");
    // Lignes « libellé / contrôle » : chaque champ à droite de son libellé, dans sa ligne.
    for (std::size_t index = 0; index < kOptionsDropdownCount; ++index) {
        const auto dropdown = static_cast<OptionsDropdown>(index);
        const auto section = static_cast<std::size_t>(optionsDropdownSection(dropdown));
        const auto &field = layout.dropdownFields[index];
        const auto &row = layout.sectionRows[section];
        require(inside(field, row) && inside(row, layout.content) &&
                    inside(layout.sectionHeaders[section], row) &&
                    !overlaps(layout.sectionHeaders[section], field) &&
                    field.x > layout.sectionHeaders[section].x,
                "dropdown field right of its label, inside its row");
        const auto &list = layout.dropdownLists[index];
        require(inside(list, layout.panel) && !overlaps(list, field) && list.width == field.width,
                "unfolded list beside its field, inside the panel");
    }
    // Les quatre listes de Graphismes, l'une sous l'autre.
    for (std::size_t index = 2; index < kOptionsDropdownCount; ++index) {
        require(layout.dropdownFields[index].y > layout.dropdownFields[index - 1].y &&
                    !overlaps(layout.dropdownFields[index], layout.dropdownFields[index - 1]),
                "graphics rows stacked");
    }
    for (std::size_t index = 0; index < layout.dropdownEntryCounts[0]; ++index) {
        require(inside(layout.dropdownEntries[0][index], layout.dropdownLists[0]),
                "entries in list");
        if (index > 0) {
            require(
                !overlaps(layout.dropdownEntries[0][index - 1], layout.dropdownEntries[0][index]) &&
                    layout.dropdownEntries[0][index].y > layout.dropdownEntries[0][index - 1].y,
                "language entries stacked");
        }
    }
    const auto &blurRow = layout.sectionRows[static_cast<std::size_t>(OptionsSection::DepthBlur)];
    const auto &styleRow = layout.sectionRows[static_cast<std::size_t>(OptionsSection::Structures)];
    require(inside(layout.depthBlurSwitch, blurRow) && blurRow.y > styleRow.y &&
                layout.depthBlurSwitch.x + layout.depthBlurSwitch.width >
                    layout.dropdownFields[1].x + layout.dropdownFields[1].width - 1e-9,
            "blur switch right-aligned on the last row");
    require(inside(layout.structureSegments[0], styleRow) &&
                inside(layout.structureSegments[1], styleRow) &&
                !overlaps(layout.structureSegments[0], layout.structureSegments[1]) &&
                std::abs(layout.structureSegments[0].x + layout.structureSegments[0].width -
                         layout.structureSegments[1].x) < 1e-9,
            "two adjacent style segments");
    for (std::size_t action = 0; action < tinytracks::settings::kActionCount; ++action) {
        const auto &slots = layout.bindingSlots[action];
        require(inside(slots[0], layout.content) && inside(slots[1], layout.content),
                "slots inside the content");
        require(!overlaps(slots[0], slots[1]) && !overlaps(layout.bindingLabels[action], slots[0]),
                "label and slots separate");
        if (action > 0) {
            require(!overlaps(slots[0], layout.bindingSlots[action - 1][0]), "rows separate");
        }
    }
    require(!overlaps(layout.resetKeys, layout.bindingSlots.back()[0]) &&
                inside(layout.resetKeys, layout.content),
            "reset below keys");
    require(layout.sectionHeaders[static_cast<std::size_t>(OptionsSection::Keys)].width == 0.0,
            "keys tab has no section header");

    const auto narrow = makeOptionsMenuLayout({800.0, 600.0}, true);
    require(narrow.visible && narrow.dropdownEntryCounts[0] == 4, "narrow scale and pseudo entry");
    require(inside(narrow.panel, Rect{0.0, 0.0, 800.0, 600.0}), "narrow panel fits");
    const auto small = makeOptionsMenuLayout({640.0, 480.0}, false);
    require(small.visible && small.scale < 1.0 && inside(small.panel, Rect{0.0, 0.0, 640.0, 480.0}),
            "small window scales the panel down");
    require(!makeOptionsMenuLayout({200.0, 150.0}, false).visible, "tiny surface hidden");
    require(!makeOptionsMenuLayout({NAN, 600.0}, false).visible, "invalid surface hidden");
}

/**
 * @brief Vérifie l'ouverture animée, la fermeture et la modalité.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testOpenClose() {
    OptionsMenuController menu;
    Settings settings;
    require(!menu.isOpen() && !menu.isVisible(), "closed at start");
    OptionsMenuInput stray{};
    stray.pressed = true;
    require(!menu.update(settings, stray, kDesktop, kFrame).consumed, "closed menu is inert");

    menu.open(settings);
    const auto first = idle(menu, settings);
    require(first.consumed && menu.isVisible(), "open menu is modal");
    require(menu.view().progress > 0.0 && menu.view().progress < 1.0, "opening animated");
    double peak = 0.0;
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(idle(menu, settings));
        peak = std::max(peak, menu.view().panelScale);
    }
    require(peak > 1.0, "easeOutBack overshoot");
    require(menu.view().progress == 1.0 && std::abs(menu.view().panelScale - 1.0) < 1e-9,
            "fully open");

    const auto closing = press(menu, settings, Key::Escape);
    require(closing.closed && !menu.isOpen() && menu.isVisible() && closing.consumed,
            "escape closes with fade");
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(idle(menu, settings));
    }
    require(!menu.isVisible() && !idle(menu, settings).consumed, "fully closed");

    openFully(menu, settings);
    const auto outside = click(menu, settings, {5.0, 5.0});
    require(outside.closed && !menu.isOpen(), "click outside closes");

    // Onglet Général, plus court : un clic sous le panneau dessiné, mais dans le panneau
    // maximal de l'onglet Touches, est un clic extérieur.
    openFully(menu, settings);
    const auto &opened = menu.view().layout;
    const double below = opened.panel.y + opened.tabPanelHeights[0] + 10.0;
    require(below < opened.panel.y + opened.panel.height, "general panel shorter than keys");
    const auto under = click(menu, settings, {opened.panel.center().x, below});
    require(under.closed && !menu.isOpen(), "click below the drawn panel closes");

    openFully(menu, settings);
    const auto shrink = menu.update(settings, {}, {150.0, 100.0}, kFrame);
    require(shrink.closed && !menu.isOpen(), "too small surface closes the menu");
}

/**
 * @brief Vérifie la section Circuit (P7.A) : boutons dans l'onglet Général, Enregistrer
 *        immédiat, second clic exigé pour Charger, Circuit vide et Démonstration, confirmation
 *        abandonnée après le délai, au changement de bouton ou d'onglet, et messages de résultat.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testCircuitSection() {
    OptionsMenuController menu;
    Settings settings;
    openFully(menu, settings);
    const auto &layout = menu.view().layout;
    const auto &header = layout.sectionHeaders[static_cast<std::size_t>(OptionsSection::Circuit)];
    require(header.y > layout.dropdownFields[0].y + layout.dropdownFields[0].height,
            "circuit section below the language");
    for (std::size_t index = 0; index < kOptionsCircuitCount; ++index) {
        const OptionsItem item{OptionsItemKind::Circuit, index, 0};
        require(isShown(menu.view(), item) && inside(layout.circuitButtons[index], layout.content),
                "circuit button shown in the general tab");
        for (std::size_t other = 0; other < index; ++other) {
            require(!overlaps(layout.circuitButtons[other], layout.circuitButtons[index]),
                    "circuit buttons do not overlap");
        }
    }
    const OptionsItem save{OptionsItemKind::Circuit, 0, 0};
    const OptionsItem load{OptionsItemKind::Circuit, 1, 0};
    const OptionsItem empty{OptionsItemKind::Circuit, 2, 0};
    const OptionsItem demo{OptionsItemKind::Circuit, 3, 0};
    require(itemView(menu.view(), save).labelKey == "ui.options.circuit.save" &&
                itemView(menu.view(), demo).labelKey == "ui.options.circuit.demo",
            "circuit labels");
    const auto saved = clickItem(menu, settings, save);
    require(saved.circuit == CircuitCommand::Save && !saved.changed, "save acts at once");

    // Charger remplace le circuit : le premier clic arme, le second confirme.
    const auto armed = clickItem(menu, settings, load);
    require(!armed.circuit && itemView(menu.view(), load).confirming &&
                itemView(menu.view(), load).selected &&
                itemView(menu.view(), load).labelKey == "ui.options.circuit.confirm" &&
                menu.view().notice.kind == OptionsNoticeKind::CircuitConfirm,
            "first click on load asks for confirmation");
    const auto loaded = clickItem(menu, settings, load);
    require(loaded.circuit == CircuitCommand::Load && !itemView(menu.view(), load).confirming,
            "second click confirms load");

    // Un autre bouton remplace la confirmation en attente ; le délai l'abandonne.
    static_cast<void>(clickItem(menu, settings, empty));
    const auto switched = clickItem(menu, settings, demo);
    require(!switched.circuit && itemView(menu.view(), demo).confirming &&
                !itemView(menu.view(), empty).confirming,
            "another button takes over the confirmation");
    // Le menu plafonne le pas de chaque image : le délai s'écoule sur plusieurs images.
    for (double elapsed = 0.0; elapsed < kOptionsConfirmSeconds + 0.1; elapsed += kFrame) {
        static_cast<void>(idle(menu, settings));
    }
    require(!itemView(menu.view(), demo).confirming, "confirmation expires");
    require(!clickItem(menu, settings, demo).circuit, "expired confirmation is armed again");
    require(clickItem(menu, settings, demo).circuit == CircuitCommand::Demo, "demo confirmed");
    static_cast<void>(clickItem(menu, settings, empty));
    clickTab(menu, settings, OptionsTab::Graphics);
    clickTab(menu, settings, OptionsTab::General);
    require(!itemView(menu.view(), empty).confirming, "changing tab drops the confirmation");

    // Résultat rendu plus tard par la session.
    menu.showCircuitNotice(OptionsNoticeKind::CircuitSaved);
    static_cast<void>(idle(menu, settings));
    require(menu.view().notice.kind == OptionsNoticeKind::CircuitSaved &&
                optionsNoticeKey(OptionsNoticeKind::CircuitSaved) == "ui.options.circuit.saved",
            "circuit result notice");
}

/**
 * @brief Vérifie la navigation au clavier, d'un onglet à l'autre, et les choix.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testKeyboard() {
    OptionsMenuController menu;
    Settings settings;
    openFully(menu, settings);
    require(menu.activeTab() == OptionsTab::General, "general tab first");
    const OptionsItem languageField{OptionsItemKind::Dropdown, 0, 0};
    require(itemView(menu.view(), languageField).focused &&
                itemView(menu.view(), languageField).labelKey ==
                    tinytracks::settings::languageLabelKey(
                        tinytracks::settings::LanguagePreference::System),
            "focus on the language field, showing the current language");
    require(!menu.view().keyboardFocus, "focus hidden before keyboard use");
    // Droite change directement la valeur, sans déplier la liste.
    const auto french = press(menu, settings, Key::Right);
    require(menu.view().keyboardFocus, "focus shown after keyboard use");
    require(french.changed && french.languageChanged && !menu.view().dropdown &&
                settings.language == tinytracks::settings::LanguagePreference::French,
            "right selects French directly");
    // Entrée déplie la liste sur la valeur courante ; haut et bas parcourent, Entrée choisit.
    static_cast<void>(press(menu, settings, Key::Enter));
    require(menu.view().dropdown == OptionsDropdown::Language &&
                itemView(menu.view(), {OptionsItemKind::DropdownEntry, 0, 1}).focused &&
                itemView(menu.view(), {OptionsItemKind::DropdownEntry, 0, 1}).selected &&
                itemView(menu.view(), languageField).selected,
            "enter unfolds the list on the current language");
    static_cast<void>(press(menu, settings, Key::Down));
    static_cast<void>(press(menu, settings, Key::Down));
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::DropdownEntry, 0, 2}).focused,
            "down is clamped to the last language");
    static_cast<void>(press(menu, settings, Key::Up));
    require(!press(menu, settings, Key::Enter).changed && !menu.view().dropdown,
            "same language is not a change, the list folds");
    static_cast<void>(press(menu, settings, Key::Space));
    const auto folded = press(menu, settings, Key::Escape);
    require(!folded.closed && menu.isOpen() && !menu.view().dropdown,
            "escape folds the list, the menu stays open");

    // Onglet Général : onglets, langue, deux lignes de circuit (P7.A), Fermer.
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Circuit, 0, 0}).focused, "down to save");
    static_cast<void>(press(menu, settings, Key::Right));
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Circuit, 3, 0}).focused, "down to demo");
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Close, 0, 0}).focused, "down to close");
    static_cast<void>(press(menu, settings, Key::Tab));
    const OptionsItem generalTab{OptionsItemKind::Tab, 0, 0};
    require(itemView(menu.view(), generalTab).focused, "tab wraps to the tab row");
    static_cast<void>(press(menu, settings, Key::Left));
    require(menu.activeTab() == OptionsTab::General, "left on the first tab stays");

    // Droite sur la ligne des onglets : passage immédiat à Graphismes.
    static_cast<void>(press(menu, settings, Key::Right));
    require(menu.activeTab() == OptionsTab::Graphics &&
                itemView(menu.view(), {OptionsItemKind::Tab, 1, 0}).focused &&
                itemView(menu.view(), {OptionsItemKind::Tab, 1, 0}).selected,
            "right switches to graphics");
    require(!isShown(menu.view(), languageField) &&
                isShown(menu.view(), {OptionsItemKind::Dropdown, 1, 0}) &&
                !isShown(menu.view(), {OptionsItemKind::DropdownEntry, 1, 0}),
            "only the graphics fields are shown, lists folded");
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Dropdown, 1, 0}).focused,
            "down to the ambience field");
    static_cast<void>(press(menu, settings, Key::Right));
    static_cast<void>(press(menu, settings, Key::Right));
    const auto evening = press(menu, settings, Key::Right);
    require(evening.changed && !evening.languageChanged &&
                settings.ambience == tinytracks::settings::Ambience::Evening,
            "right steps the ambience up to evening");
    static_cast<void>(press(menu, settings, Key::Right));
    static_cast<void>(press(menu, settings, Key::Right));
    require(settings.ambience == tinytracks::settings::Ambience::Night, "right is clamped");
    static_cast<void>(press(menu, settings, Key::Left));
    require(settings.ambience == tinytracks::settings::Ambience::Evening, "left steps back");

    // Durée d'une journée (P8.B1), sous l'ambiance : la liste s'ouvre sur 10 min.
    static_cast<void>(press(menu, settings, Key::Down));
    static_cast<void>(press(menu, settings, Key::Enter));
    require(menu.view().dropdown == OptionsDropdown::DayLength &&
                itemView(menu.view(), {OptionsItemKind::DropdownEntry, 2, 1}).focused &&
                itemView(menu.view(), {OptionsItemKind::DropdownEntry, 2, 1}).selected,
            "day length list, ten minutes by default");
    static_cast<void>(press(menu, settings, Key::Down));
    const auto longer = press(menu, settings, Key::Enter);
    require(longer.changed && settings.dayLength == tinytracks::settings::DayLength::Long &&
                !menu.view().dropdown,
            "enter selects twenty-minute days and folds the list");

    // Météo (P8.B4), sous la durée d'une journée : automatique par défaut.
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Dropdown, 3, 0}).focused &&
                itemView(menu.view(), {OptionsItemKind::Dropdown, 3, 0}).labelKey ==
                    "ui.options.weather.automatic",
            "weather row, automatic by default");
    static_cast<void>(press(menu, settings, Key::Right));
    const auto rainy = press(menu, settings, Key::Right);
    require(rainy.changed && settings.weather == tinytracks::settings::Weather::Rain &&
                itemView(menu.view(), {OptionsItemKind::Dropdown, 3, 0}).labelKey ==
                    "ui.options.weather.rain",
            "right twice selects rain");
    // Saison (N4.3), sous la météo : automatique par défaut, puis une saison figée.
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Dropdown, 4, 0}).focused &&
                itemView(menu.view(), {OptionsItemKind::Dropdown, 4, 0}).labelKey ==
                    "ui.options.season.automatic",
            "season row, automatic by default");
    const auto spring = press(menu, settings, Key::Right);
    require(spring.changed && settings.season == tinytracks::settings::Season::Spring,
            "right freezes the spring");
    static_cast<void>(press(menu, settings, Key::Left));
    require(settings.season == tinytracks::settings::Season::Automatic, "left back to automatic");
    static_cast<void>(press(menu, settings, Key::Tab));
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Structure, 0, 0}).focused,
            "tab and down reach the structure style, on the current value");
    static_cast<void>(press(menu, settings, Key::Right));
    const auto bricks = press(menu, settings, Key::Enter);
    require(bricks.changed &&
                settings.structureStyle == tinytracks::settings::StructureStyle::TrixBrix,
            "enter selects grey bricks");

    // Flou de profondeur : interrupteur allumé par défaut sur la dernière ligne.
    static_cast<void>(press(menu, settings, Key::Down));
    const OptionsItem blurSwitch{OptionsItemKind::DepthBlur, 0, 0};
    require(itemView(menu.view(), blurSwitch).focused && itemView(menu.view(), blurSwitch).selected,
            "depth blur switch, on by default");
    require(!press(menu, settings, Key::Right).changed, "right keeps the switch on");
    const auto sharp = press(menu, settings, Key::Enter);
    require(sharp.changed && !settings.depthBlur && !itemView(menu.view(), blurSwitch).selected,
            "enter turns the depth blur off");
    require(!press(menu, settings, Key::Left).changed, "left keeps it off");
    require(press(menu, settings, Key::Right).changed && settings.depthBlur,
            "right turns it on again");
    static_cast<void>(press(menu, settings, Key::Space));
    require(!settings.depthBlur, "space toggles it off");
    static_cast<void>(press(menu, settings, Key::Tab, false, true));
    require(itemView(menu.view(), {OptionsItemKind::Structure, 1, 0}).focused,
            "shift+tab goes back one row");

    // Ctrl+Tab : onglet suivant depuis n'importe quelle ligne.
    static_cast<void>(press(menu, settings, Key::Tab, true));
    require(menu.activeTab() == OptionsTab::Keys &&
                itemView(menu.view(), {OptionsItemKind::Tab, 2, 0}).focused,
            "ctrl+tab reaches the keys tab");
    static_cast<void>(press(menu, settings, Key::Down));
    require(itemView(menu.view(), {OptionsItemKind::Binding, 0, 0}).focused,
            "down reaches the first key");
    static_cast<void>(press(menu, settings, Key::Enter));
    require(menu.isCapturing(), "enter starts capture");
    require(itemView(menu.view(), {OptionsItemKind::Binding, 0, 0}).labelKey ==
                "ui.options.keys.press",
            "capture label");
    static_cast<void>(press(menu, settings, Key::Up));
    require(!menu.isCapturing() &&
                settings.bindings.chords(Action::Rotate)[0] == KeyChord{Key::Up, false},
            "arrow captured as a key, not as navigation");
    require(settings.bindings.chords(Action::TrainAccelerate)[0] == KeyChord{Key::E, false},
            "accelerate took the old key E");
    require(menu.view().notice.kind == OptionsNoticeKind::Swapped &&
                menu.view().notice.action == Action::TrainAccelerate,
            "swap notice");

    // Ctrl+Tab boucle de Touches à Général, Ctrl+Maj+Tab revient en arrière.
    static_cast<void>(press(menu, settings, Key::Tab, true));
    require(menu.activeTab() == OptionsTab::General, "ctrl+tab wraps to general");
    static_cast<void>(press(menu, settings, Key::Tab, true, true));
    require(menu.activeTab() == OptionsTab::Keys, "ctrl+shift+tab goes back to keys");

    // Haut depuis la ligne des onglets : retour cyclique sur Fermer.
    static_cast<void>(press(menu, settings, Key::Up));
    require(itemView(menu.view(), {OptionsItemKind::Close, 0, 0}).focused, "wrap to close");
    require(press(menu, settings, Key::Enter).closed && !menu.isOpen(), "enter on close");
    require(!press(menu, settings, Key::Enter).changed, "closed menu ignores keys");

    // L'onglet est mémorisé : la réouverture revient sur Touches, focus sur la première touche.
    settle(menu, settings);
    openFully(menu, settings);
    require(menu.activeTab() == OptionsTab::Keys &&
                itemView(menu.view(), {OptionsItemKind::Binding, 0, 0}).focused &&
                menu.view().tabProgress == 1.0,
            "tab remembered across openings, without transition");
}

/**
 * @brief Vérifie les onglets : visibilité, transition douce, pastille rebondissante,
 *        mémorisation et annulation d'une capture.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testTabs() {
    OptionsMenuController menu;
    Settings settings;
    openFully(menu, settings);
    const auto &view = menu.view();
    const auto layout = view.layout;
    require(view.tab == OptionsTab::General && view.contentAlpha == 1.0 &&
                view.contentOffset == 0.0,
            "settled general tab");
    require(std::abs(view.panel.height - layout.tabPanelHeights[0]) < 1e-9 &&
                inside(layout.circuitButtons[3], view.panel),
            "general tab opens on a short panel that still holds its content");
    require(std::abs(view.tabIndicator.x - layout.tabs[0].x) < 1e-9 &&
                std::abs(view.tabIndicator.width - layout.tabs[0].width) < 1e-9,
            "honey pill under the active tab");
    // Visibles : trois onglets, les langues, les boutons de circuit et Fermer, rien d'autre.
    require(view.itemCount == kOptionsTabCount + 1 + kOptionsCircuitCount + 1,
            "general items only: tabs, language field, circuit buttons, close");
    require(itemView(view, {OptionsItemKind::Tab, 0, 0}).labelKey == "ui.options.tab.general" &&
                itemView(view, {OptionsItemKind::Tab, 1, 0}).labelKey ==
                    "ui.options.tab.graphics" &&
                itemView(view, {OptionsItemKind::Tab, 2, 0}).labelKey == "ui.options.tab.keys",
            "tab labels");

    // Clic sur Touches : transition depuis la droite, pastille qui dépasse puis se pose.
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Tab, 2, 0}));
    require(menu.activeTab() == OptionsTab::Keys && view.tabProgress < 1.0 &&
                view.contentAlpha < 0.5 && view.contentOffset > 0.0,
            "keys content fades in from the right");
    double furthest = 0.0;
    for (int frame = 0; frame < 40; ++frame) {
        static_cast<void>(idle(menu, settings));
        furthest = std::max(furthest, view.tabIndicator.x);
    }
    require(furthest > layout.tabs[2].x + 0.5, "pill overshoots slightly");
    // Le panneau s'ajuste à l'onglet : Général est le plus court, Touches le plus haut.
    require(layout.tabPanelHeights[0] < layout.tabPanelHeights[1] &&
                layout.tabPanelHeights[1] < layout.tabPanelHeights[2] &&
                std::abs(layout.tabPanelHeights[2] - layout.panel.height) < 1e-9,
            "panel height follows the content of each tab");
    require(std::abs(view.panel.height - layout.panel.height) < 0.5 &&
                view.panel.y == layout.panel.y && inside(view.noticeArea, view.panel),
            "keys tab grows the panel, the notice stays at its bottom");
    require(std::abs(view.tabIndicator.x - layout.tabs[2].x) < 1e-9 && view.contentAlpha == 1.0 &&
                view.contentOffset == 0.0,
            "pill and content settle");
    require(isShown(view, {OptionsItemKind::ResetKeys, 0, 0}) &&
                !isShown(view, {OptionsItemKind::Dropdown, 5, 0}),
            "keys content only");

    // Un élément d'un autre onglet n'est pas cliquable : à sa place, rien ne change.
    const Settings before = settings;
    static_cast<void>(click(menu, settings, layout.depthBlurSwitch.center()));
    require(settings.depthBlur == before.depthBlur, "hidden blur switch not clickable");
    menu.close();
    settle(menu, settings);

    // Retour à gauche : le contenu arrive depuis la gauche ; capture annulée par le changement.
    openFully(menu, settings);
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Binding, 1, 0}));
    require(menu.isCapturing(), "capture in the keys tab");
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Tab, 1, 0}));
    require(!menu.isCapturing() && menu.activeTab() == OptionsTab::Graphics &&
                view.contentOffset < 0.0,
            "switching tab cancels the capture, content from the left");
    require(settings.bindings == tinytracks::settings::KeyBindings::defaults(),
            "cancelled capture keeps keys");
    settle(menu, settings);

    // Échap pendant une capture dans Touches n'annule que la capture, puis ferme.
    clickTab(menu, settings, OptionsTab::Keys);
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Binding, 0, 1}));
    static_cast<void>(press(menu, settings, Key::Escape));
    require(!menu.isCapturing() && menu.isOpen() && menu.activeTab() == OptionsTab::Keys,
            "escape cancels the capture, menu and tab stay");
    require(press(menu, settings, Key::Escape).closed && !menu.isOpen(), "escape closes");

    // Flou de profondeur à la souris dans Graphismes.
    openFully(menu, settings);
    clickTab(menu, settings, OptionsTab::Graphics);
    const OptionsItem blurSwitch{OptionsItemKind::DepthBlur, 0, 0};
    const auto off = clickItem(menu, settings, blurSwitch);
    require(off.changed && !settings.depthBlur, "click turns the depth blur off");
    // Le bouton glisse avec un ressort : en route après le clic, posé ensuite.
    require(view.switchPosition > 0.0 && view.switchPosition < 1.0, "switch knob slides");
    settle(menu, settings);
    require(std::abs(view.switchPosition) < 1e-3, "switch knob settles off");
    require(clickItem(menu, settings, blurSwitch).changed && settings.depthBlur,
            "click turns the depth blur on again");

    // Liste à la souris : un clic sur le champ la déplie, un clic sur une entrée choisit.
    const OptionsItem ambienceField{OptionsItemKind::Dropdown, 1, 0};
    static_cast<void>(clickItem(menu, settings, ambienceField));
    require(view.dropdown == OptionsDropdown::Ambience &&
                isShown(view, {OptionsItemKind::DropdownEntry, 1, 4}),
            "click unfolds the ambience list");
    double tallest = 0.0;
    for (int frame = 0; frame < 30; ++frame) {
        static_cast<void>(idle(menu, settings));
        tallest = std::max(tallest, view.dropdownProgress);
    }
    require(tallest > 1.0 && std::abs(view.dropdownProgress - 1.0) < 1e-9,
            "the list unfolds with a little bounce");
    const auto night = clickItem(menu, settings, {OptionsItemKind::DropdownEntry, 1, 4});
    require(night.changed && settings.ambience == tinytracks::settings::Ambience::Night &&
                !view.dropdown,
            "click on an entry selects it and folds the list");
    // Un clic ailleurs replie la liste sans rien changer, même sur un autre contrôle.
    static_cast<void>(clickItem(menu, settings, ambienceField));
    const Settings unfolded = settings;
    const auto elsewhere = clickItem(menu, settings, blurSwitch);
    require(!elsewhere.changed && !view.dropdown && settings == unfolded && menu.isOpen(),
            "a click outside the list only folds it");
    static_cast<void>(clickItem(menu, settings, ambienceField));
    static_cast<void>(clickItem(menu, settings, ambienceField));
    require(!view.dropdown, "a second click on the field folds the list");
    // La langue n'existe que dans Général : à sa place, Graphismes montre l'ambiance.
    static_cast<void>(click(menu, settings, layout.dropdownFields[0].center()));
    require(view.dropdown == OptionsDropdown::Ambience &&
                settings.language == tinytracks::settings::LanguagePreference::System,
            "only the visible tab reacts");
    static_cast<void>(press(menu, settings, Key::Escape));
    clickTab(menu, settings, OptionsTab::General);
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Dropdown, 0, 0}));
    const auto english = clickItem(menu, settings, {OptionsItemKind::DropdownEntry, 0, 2});
    require(english.languageChanged &&
                settings.language == tinytracks::settings::LanguagePreference::English,
            "click on English in the language list");
}

/**
 * @brief Vérifie la souris, la capture, son annulation et la réinitialisation.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testMouseAndCapture() {
    OptionsMenuController menu;
    Settings settings;
    openFully(menu, settings);
    clickTab(menu, settings, OptionsTab::Graphics);
    const OptionsItem qualityField{OptionsItemKind::Dropdown, 5, 0};
    OptionsMenuInput hoverField{};
    hoverField.pointer = optionsItemBounds(menu.view().layout, qualityField).center();
    for (int frame = 0; frame < 20; ++frame) {
        static_cast<void>(menu.update(settings, hoverField, kDesktop, kFrame));
    }
    require(itemView(menu.view(), qualityField).hovered &&
                itemView(menu.view(), qualityField).scale > 1.01,
            "hover grows the field");
    static_cast<void>(clickItem(menu, settings, qualityField));
    const OptionsItem low{OptionsItemKind::DropdownEntry, 5, 2};
    OptionsMenuInput hover{};
    hover.pointer = optionsItemBounds(menu.view().layout, low).center();
    static_cast<void>(menu.update(settings, hover, kDesktop, kFrame));
    require(itemView(menu.view(), low).hovered && itemView(menu.view(), low).focused,
            "hover highlights the entry");
    require(clickItem(menu, settings, low).changed &&
                settings.quality == tinytracks::settings::GraphicsQuality::Low,
            "click selects low quality");
    require(itemView(menu.view(), qualityField).labelKey == "ui.options.quality.low",
            "the field shows the new quality");
    const OptionsItem wood{OptionsItemKind::Structure, 0, 0};
    const OptionsItem bricks{OptionsItemKind::Structure, 1, 0};
    require(itemView(menu.view(), wood).selected && !itemView(menu.view(), bricks).selected,
            "wood and brass selected by default");
    require(clickItem(menu, settings, bricks).changed &&
                settings.structureStyle == tinytracks::settings::StructureStyle::TrixBrix,
            "click selects grey bricks");
    require(!clickItem(menu, settings, bricks).changed, "same style is not a change");
    require(clickItem(menu, settings, wood).changed &&
                settings.structureStyle == tinytracks::settings::StructureStyle::WoodBrass,
            "click selects wood and brass again");

    // Un glissement qui quitte l'élément n'active rien.
    const auto ambienceBefore = settings.ambience;
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Dropdown, 1, 0}));
    OptionsMenuInput down{};
    down.pointer =
        optionsItemBounds(menu.view().layout, {OptionsItemKind::DropdownEntry, 1, 1}).center();
    down.pressed = true;
    static_cast<void>(menu.update(settings, down, kDesktop, kFrame));
    OptionsMenuInput up{};
    up.pointer =
        optionsItemBounds(menu.view().layout, {OptionsItemKind::DropdownEntry, 1, 2}).center();
    up.released = true;
    require(!menu.update(settings, up, kDesktop, kFrame).changed &&
                settings.ambience == ambienceBefore,
            "drag off an item does nothing");
    static_cast<void>(press(menu, settings, Key::Escape));

    clickTab(menu, settings, OptionsTab::Keys);
    const OptionsItem rotate{OptionsItemKind::Binding, 0, 0};
    static_cast<void>(clickItem(menu, settings, rotate));
    require(menu.isCapturing() && menu.view().capturing == rotate, "click starts capture");
    static_cast<void>(press(menu, settings, Key::Escape));
    require(!menu.isCapturing() && menu.isOpen(), "escape cancels capture only");
    require(settings.bindings == tinytracks::settings::KeyBindings::defaults(),
            "cancelled capture keeps keys");

    static_cast<void>(clickItem(menu, settings, rotate));
    static_cast<void>(press(menu, settings, Key::Control, true));
    require(menu.isCapturing(), "control alone waits for the main key");
    static_cast<void>(press(menu, settings, Key::Shift));
    require(menu.isCapturing() && menu.view().notice.kind == OptionsNoticeKind::Reserved,
            "shift refused with a notice");
    const auto swapped = press(menu, settings, Key::R);
    require(swapped.changed && !menu.isCapturing(), "R assigned");
    require(settings.bindings.chords(Action::Rotate)[0] == KeyChord{Key::R, false} &&
                settings.bindings.chords(Action::RecenterCamera)[0] == KeyChord{Key::E, false},
            "R and E swapped");
    require(menu.view().notice.kind == OptionsNoticeKind::Swapped &&
                menu.view().notice.action == Action::RecenterCamera &&
                menu.view().notice.chord == KeyChord{Key::R, false},
            "swap notice describes the move");

    const OptionsItem copySecond{OptionsItemKind::Binding, 6, 1};
    static_cast<void>(clickItem(menu, settings, copySecond));
    static_cast<void>(press(menu, settings, Key::K, true));
    require(settings.bindings.chords(Action::Copy)[1] == KeyChord{Key::K, true},
            "Ctrl+K captured as a chord");
    require(itemView(menu.view(), copySecond).chord == KeyChord{Key::K, true} &&
                itemView(menu.view(), copySecond).labelKey.empty(),
            "slot shows its chord");

    const OptionsItem stopFirst{OptionsItemKind::Binding, 5, 0};
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Binding, 0, 1}));
    static_cast<void>(press(menu, settings, Key::Space));
    require(menu.view().notice.kind == OptionsNoticeKind::Unbound &&
                itemView(menu.view(), stopFirst).labelKey == "ui.options.keys.unbound",
            "taking a key from an empty slot unbinds the other action");

    // Un clic hors du panneau pendant une capture l'annule sans fermer le menu.
    static_cast<void>(clickItem(menu, settings, rotate));
    const auto outside = click(menu, settings, {5.0, 5.0});
    require(!outside.closed && menu.isOpen() && !menu.isCapturing(),
            "outside click cancels capture only");

    const auto reset = clickItem(menu, settings, {OptionsItemKind::ResetKeys, 0, 0});
    require(reset.changed && settings.bindings == tinytracks::settings::KeyBindings::defaults(),
            "reset restores default keys");
    require(menu.view().notice.kind == OptionsNoticeKind::ResetDone, "reset notice");
    // Le message reste affiché si l'on change d'onglet.
    clickTab(menu, settings, OptionsTab::General);
    require(menu.view().notice.kind == OptionsNoticeKind::ResetDone, "notice survives a tab");
    for (int frame = 0; frame < 200; ++frame) {
        static_cast<void>(idle(menu, settings));
    }
    require(menu.view().notice.kind == OptionsNoticeKind::None, "notice fades away");

    require(clickItem(menu, settings, {OptionsItemKind::Close, 0, 0}).closed, "close button");
}

/**
 * @brief Vérifie la règle d'Échap documentée pour la session.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testEscapeRoute() {
    require(routeEscape(false, false, true) == EscapeRoute::CancelTool, "tool first");
    require(routeEscape(false, false, false) == EscapeRoute::OpenMenu, "then open menu");
    require(routeEscape(true, false, true) == EscapeRoute::CloseMenu, "open menu closes");
    require(routeEscape(true, true, true) == EscapeRoute::CancelCapture, "capture cancelled");
}

/**
 * @brief Vérifie que toutes les clés de traduction utilisées existent en FR et EN.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testTranslations() {
    using namespace tinytracks::settings;
    requireTranslated(kOptionsTitleKey);
    requireTranslated("ui.options.load_failed");
    requireTranslated("ui.options.save_failed");
    for (std::size_t section = 0; section < kOptionsSectionCount; ++section) {
        requireTranslated(optionsSectionLabelKey(static_cast<OptionsSection>(section)));
    }
    for (const auto tab : {OptionsTab::General, OptionsTab::Graphics, OptionsTab::Keys}) {
        requireTranslated(optionsTabLabelKey(tab));
    }
    for (const auto key :
         {"ui.options.circuit.save", "ui.options.circuit.load", "ui.options.circuit.empty",
          "ui.options.circuit.demo", "ui.options.circuit.confirm"}) {
        requireTranslated(key);
    }
    for (const auto kind : {OptionsNoticeKind::CircuitConfirm, OptionsNoticeKind::CircuitSaved,
                            OptionsNoticeKind::CircuitSaveFailed, OptionsNoticeKind::CircuitLoaded,
                            OptionsNoticeKind::CircuitMissing, OptionsNoticeKind::CircuitInvalid,
                            OptionsNoticeKind::CircuitLoadFailed, OptionsNoticeKind::CircuitEmptied,
                            OptionsNoticeKind::CircuitDemo}) {
        requireTranslated(optionsNoticeKey(kind));
    }
    requireTranslated(depthBlurLabelKey(true));
    requireTranslated(depthBlurLabelKey(false));
    for (const auto language : languageChoices(true)) {
        requireTranslated(languageLabelKey(language));
    }
    for (const auto ambience : ambienceChoices()) {
        requireTranslated(ambienceLabelKey(ambience));
    }
    for (const auto quality : qualityChoices()) {
        requireTranslated(qualityLabelKey(quality));
    }
    for (const auto action : allActions()) {
        requireTranslated(actionLabelKey(action));
    }
    for (std::size_t index = 0; index < kKeyCount; ++index) {
        if (const auto key = keyLabelKey(static_cast<Key>(index))) {
            requireTranslated(*key);
        }
    }
    for (const auto kind : {OptionsNoticeKind::Swapped, OptionsNoticeKind::Unbound,
                            OptionsNoticeKind::Reserved, OptionsNoticeKind::ResetDone}) {
        requireTranslated(optionsNoticeKey(kind));
    }
    for (const auto length : dayLengthChoices()) {
        requireTranslated(dayLengthLabelKey(length));
    }
    for (const auto weather : weatherChoices()) {
        requireTranslated(weatherLabelKey(weather));
    }
    for (const auto season : seasonChoices()) {
        requireTranslated(seasonLabelKey(season));
    }
    for (std::size_t season = 0; season < 4; ++season) {
        requireTranslated(tinytracks::ui::skyClockSeasonKey(season));
    }
    OptionsMenuController menu(true);
    Settings settings;
    openFully(menu, settings);
    // Chaque onglet montre ses éléments traduits, chaque liste dépliée ses entrées.
    const auto requireViewTranslated = [&menu]() {
        for (std::size_t index = 0; index < menu.view().itemCount; ++index) {
            const auto &item = menu.view().items[index];
            if (!item.chord) {
                requireTranslated(item.labelKey);
            }
        }
    };
    std::size_t entries = 0;
    for (const auto tab : {OptionsTab::General, OptionsTab::Graphics, OptionsTab::Keys}) {
        clickTab(menu, settings, tab);
        if (tab == OptionsTab::Keys) {
            static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Binding, 1, 1}));
            static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Binding, 2, 1}));
        }
        requireViewTranslated();
        const std::size_t folded = menu.view().itemCount;
        for (std::size_t dropdown = 0; dropdown < kOptionsDropdownCount; ++dropdown) {
            const OptionsItem field{OptionsItemKind::Dropdown, dropdown, 0};
            if (!isShown(menu.view(), field)) {
                continue;
            }
            static_cast<void>(clickItem(menu, settings, field));
            requireViewTranslated();
            entries += menu.view().itemCount - folded;
            static_cast<void>(press(menu, settings, Key::Escape));
        }
    }
    require(entries == 4 + kOptionsAmbienceCount + kOptionsDayLengthCount + kOptionsWeatherCount +
                           kOptionsSeasonCount + kOptionsQualityCount,
            "every list unfolds its entries, pseudo adds a language");

    using namespace tinytracks::i18n;
    Catalogs catalogs({.english = kEnglish, .french = kFrench, .pseudo = kPseudo});
    catalogs.setLocale(Locale::French);
    const OptionsNotice swapped{OptionsNoticeKind::Swapped, Action::RecenterCamera,
                                KeyChord{Key::Up, false}, 1.0};
    const auto french = optionsNoticeText(swapped, catalogs);
    require(french.find("Flèche haut") != std::string::npos &&
                french.find("« Recentrer la caméra »") != std::string::npos,
            "French swap notice formatted");
    catalogs.setLocale(Locale::English);
    const OptionsNotice reserved{OptionsNoticeKind::Reserved, Action::Rotate, {}, 1.0};
    require(!optionsNoticeText(reserved, catalogs).empty(), "English reserved notice");
    require(optionsNoticeText({}, catalogs).empty(), "no notice, no text");
}

/**
 * @brief Vérifie la composition des textes du menu, glyphes de la disposition compris.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void testComposedText() {
    using namespace tinytracks::settings;
    tinytracks::i18n::Catalogs catalogs({.english = tinytracks::i18n::kEnglish,
                                         .french = tinytracks::i18n::kFrench,
                                         .pseudo = tinytracks::i18n::kPseudo});
    catalogs.setLocale(tinytracks::i18n::Locale::French);
    const KeyGlyphProvider azerty = [](Key key) -> std::optional<std::string> {
        return key == Key::Q ? std::optional<std::string>("A") : std::nullopt;
    };
    OptionsMenuController menu(false);
    Settings settings;
    static_cast<void>(settings.bindings.assign(Action::Rotate, 0, KeyChord{Key::Q, false}));
    openFully(menu, settings);
    OptionsMenuText text;
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(text.title == "Options" && text.sections[3] == "Touches" &&
                text.sections[4] == "Ouvrages" && text.sections[2] == "Qualité" &&
                text.sections[5] == "Flou de profondeur",
            "title and sections");
    require(text.actions[0] == "Tourner la pièce", "action labels");
    const auto label = [&menu, &text](OptionsItem item) {
        for (std::size_t index = 0; index < menu.view().itemCount; ++index) {
            if (menu.view().items[index].item == item) {
                return text.items[index];
            }
        }
        return std::string{};
    };
    require(label({OptionsItemKind::Tab, 0, 0}) == "Général" &&
                label({OptionsItemKind::Tab, 1, 0}) == "Graphismes" &&
                label({OptionsItemKind::Tab, 2, 0}) == "Touches",
            "French tab names");
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Dropdown, 0, 0}));
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::DropdownEntry, 0, 1}) == "Français", "language entry");
    static_cast<void>(press(menu, settings, Key::Escape));
    clickTab(menu, settings, OptionsTab::Graphics);
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::Dropdown, 1, 0}) == "Jour et nuit" &&
                label({OptionsItemKind::Dropdown, 2, 0}) == "10 min" &&
                label({OptionsItemKind::Dropdown, 3, 0}) == "Automatique",
            "fields show the current ambience, day length and weather");
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Dropdown, 1, 0}));
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::DropdownEntry, 1, 3}) == "Soir", "ambience entry");
    static_cast<void>(press(menu, settings, Key::Escape));
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Dropdown, 3, 0}));
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::DropdownEntry, 3, 3}) == "Neige", "weather entry");
    static_cast<void>(press(menu, settings, Key::Escape));
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Dropdown, 4, 0}));
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::Dropdown, 4, 0}) == "Automatique" &&
                label({OptionsItemKind::DropdownEntry, 4, 3}) == "Automne",
            "season field and entry");
    static_cast<void>(press(menu, settings, Key::Escape));
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::Structure, 0, 0}) == "Bois et laiton" &&
                label({OptionsItemKind::Structure, 1, 0}) == "Briques grises",
            "structure segments");
    require(label({OptionsItemKind::DepthBlur, 0, 0}) == "Activé", "depth blur switch state");
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::DepthBlur, 0, 0}));
    catalogs.setLocale(tinytracks::i18n::Locale::English);
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::Tab, 1, 0}) == "Graphics" &&
                label({OptionsItemKind::DepthBlur, 0, 0}) == "Off" &&
                text.sections[5] == "Depth blur",
            "English graphics tab");
    catalogs.setLocale(tinytracks::i18n::Locale::French);
    clickTab(menu, settings, OptionsTab::Keys);
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::Binding, 0, 0}) == "A", "rotate keycap uses the layout");
    require(label({OptionsItemKind::Binding, 0, 1}) == "—", "empty slot");
    require(label({OptionsItemKind::Binding, 6, 0}) == "Ctrl+C", "copy keycap");
    require(label({OptionsItemKind::ResetKeys, 0, 0}) == "Réinitialiser les touches",
            "reset button");
    require(text.notice.empty(), "no notice yet");
    static_cast<void>(clickItem(menu, settings, {OptionsItemKind::Binding, 0, 0}));
    composeOptionsMenuText(menu.view(), catalogs, azerty, text);
    require(label({OptionsItemKind::Binding, 0, 0}) == "Appuyez sur une touche…",
            "capturing keycap prompt");
}

} // namespace

/**
 * @brief Exécute les contrôles du menu Options.
 * @param none Aucun paramètre.
 * @return Zéro si les contrôles réussissent.
 */
int main() {
    try {
        testLayout();
        testOpenClose();
        testKeyboard();
        testCircuitSection();
        testTabs();
        testMouseAndCapture();
        testEscapeRoute();
        testTranslations();
        testComposedText();
        std::cout << "Options menu: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
