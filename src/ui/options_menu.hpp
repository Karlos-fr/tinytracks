/**
 * @file options_menu.hpp
 * @brief Logique du menu Options sans dessin : onglets par catégorie (Général, Graphismes,
 *        Touches), lignes « libellé / contrôle » (listes déroulantes, interrupteur, sélecteur à
 *        deux segments), disposition selon le viewport, navigation souris et clavier, capture
 *        d'une nouvelle touche, animations et vue en lecture seule.
 */
#pragma once

#include "core/geometry.hpp"
#include "i18n/catalog.hpp"
#include "settings/key_bindings.hpp"
#include "settings/settings.hpp"
#include "ui/rect.hpp"
#include "ui/tween.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Marge intérieure du panneau à l'échelle 1, en pixels logiques. */
inline constexpr double kOptionsPadding{20.0};
/** @brief Hauteur de la ligne de titre à l'échelle 1. */
inline constexpr double kOptionsTitleHeight{44.0};
/** @brief Espace entre le titre et la barre d'onglets à l'échelle 1. */
inline constexpr double kOptionsTitleGap{12.0};
/** @brief Hauteur de la barre d'onglets à l'échelle 1. */
inline constexpr double kOptionsTabBarHeight{40.0};
/** @brief Retrait des onglets à l'intérieur de leur plateau, à l'échelle 1. */
inline constexpr double kOptionsTabInset{4.0};
/** @brief Espace entre la barre d'onglets et le contenu de l'onglet à l'échelle 1. */
inline constexpr double kOptionsTabGap{14.0};
/** @brief Espace entre le contenu de l'onglet et la zone des messages à l'échelle 1. */
inline constexpr double kOptionsNoticeGap{10.0};
/** @brief Hauteur d'une ligne de choix ou de touche à l'échelle 1. */
inline constexpr double kOptionsRowHeight{36.0};
/** @brief Espace vertical entre deux lignes à l'échelle 1. */
inline constexpr double kOptionsRowGap{6.0};
/** @brief Espace supplémentaire entre deux sections d'une colonne à l'échelle 1. */
inline constexpr double kOptionsSectionGap{14.0};
/** @brief Largeur de la colonne unique du contenu (onglets compris) à l'échelle 1. */
inline constexpr double kOptionsContentWidth{460.0};
/**
 * @brief Espace horizontal entre deux éléments voisins (onglets, boutons de circuit, cases de
 *        touche, titre et Fermer) à l'échelle 1.
 */
inline constexpr double kOptionsItemGap{6.0};
/** @brief Largeur d'une case de touche à l'échelle 1. */
inline constexpr double kOptionsSlotWidth{110.0};
/** @brief Diamètre du bouton Fermer à l'échelle 1. */
inline constexpr double kOptionsCloseSize{36.0};
/** @brief Hauteur du bouton « Réinitialiser les touches » et du message à l'échelle 1. */
inline constexpr double kOptionsButtonHeight{40.0};
/** @brief Échelle en dessous de laquelle le menu n'est pas affiché (surface trop petite). */
inline constexpr double kOptionsMinScale{0.4};
/** @brief Durée de l'ouverture ou de la fermeture, en secondes. */
inline constexpr double kOptionsOpenSeconds{0.3};
/** @brief Échelle du panneau au début de l'ouverture (il grandit avec un léger rebond). */
inline constexpr double kOptionsClosedScale{0.85};
/** @brief Durée d'affichage d'un message, fondus compris, en secondes. */
inline constexpr double kOptionsNoticeSeconds{2.6};
/** @brief Durée des fondus d'entrée et de sortie d'un message, en secondes. */
inline constexpr double kOptionsNoticeFadeSeconds{0.25};
/** @brief Échelle d'un élément survolé. */
inline constexpr double kOptionsHoverScale{1.05};
/** @brief Échelle d'un élément pressé. */
inline constexpr double kOptionsPressScale{0.96};
/** @brief Durée de la transition du contenu après un changement d'onglet, en secondes. */
inline constexpr double kOptionsTabSwitchSeconds{0.28};
/** @brief Glissement horizontal du contenu entrant au début d'une transition, échelle 1. */
inline constexpr double kOptionsTabSlide{16.0};
/** @brief Période de la pulsation de la case en attente d'une touche, en secondes. */
inline constexpr double kOptionsCapturePulsePeriod{1.1};
/** @brief Nombre maximal de langues proposées (Pseudo comprise). */
inline constexpr std::size_t kOptionsMaxLanguages{4};
/** @brief Nombre d'ambiances proposées : cycle jour/nuit et quatre heures figées. */
inline constexpr std::size_t kOptionsAmbienceCount{5};
/** @brief Nombre de durées de journée proposées (P8.B1). */
inline constexpr std::size_t kOptionsDayLengthCount{3};
/** @brief Nombre de météos proposées (P8.B4) : automatique, beau temps, pluie, neige. */
inline constexpr std::size_t kOptionsWeatherCount{4};
/** @brief Nombre de saisons proposées (N4.3) : automatique et les quatre saisons figées. */
inline constexpr std::size_t kOptionsSeasonCount{5};
/** @brief Nombre de niveaux de qualité proposés. */
inline constexpr std::size_t kOptionsQualityCount{3};
/** @brief Nombre de styles d'ouvrage proposés. */
inline constexpr std::size_t kOptionsStructureCount{2};
/** @brief Nombre de listes déroulantes : langue, ambiance, durée, météo, saison, qualité. */
inline constexpr std::size_t kOptionsDropdownCount{6};
/** @brief Plus grand nombre d'entrées d'une liste déroulante (les cinq ambiances). */
inline constexpr std::size_t kOptionsMaxDropdownEntries{
    std::max({kOptionsMaxLanguages, kOptionsAmbienceCount, kOptionsDayLengthCount,
              kOptionsWeatherCount, kOptionsSeasonCount, kOptionsQualityCount})};
/** @brief Hauteur d'une ligne de réglage « libellé / contrôle » à l'échelle 1. */
inline constexpr double kOptionsSettingRowHeight{48.0};
/** @brief Largeur du contrôle à droite d'une ligne de réglage à l'échelle 1. */
inline constexpr double kOptionsControlWidth{200.0};
/** @brief Largeur de la zone d'icône à gauche d'une ligne de réglage à l'échelle 1. */
inline constexpr double kOptionsIconWidth{50.0};
/** @brief Largeur de l'interrupteur à l'échelle 1. */
inline constexpr double kOptionsSwitchWidth{60.0};
/** @brief Hauteur d'une entrée de liste déroulante à l'échelle 1. */
inline constexpr double kOptionsListEntryHeight{34.0};
/** @brief Marge intérieure d'une liste déroulante à l'échelle 1. */
inline constexpr double kOptionsListPadding{6.0};
/** @brief Écart entre un champ et sa liste déroulante à l'échelle 1. */
inline constexpr double kOptionsListGap{6.0};
/** @brief Durée du déroulé d'une liste, en secondes. */
inline constexpr double kOptionsDropdownSeconds{0.22};
/** @brief Nombre d'onglets du menu. */
inline constexpr std::size_t kOptionsTabCount{3};
/** @brief Nombre de boutons de la section Circuit (P7.A). */
inline constexpr std::size_t kOptionsCircuitCount{4};
/** @brief Boutons de circuit par rangée : Enregistrer et Charger, puis Vider et Démonstration. */
inline constexpr std::size_t kOptionsCircuitPerRow{2};
/** @brief Durée pendant laquelle un bouton de circuit attend son second clic, en secondes. */
inline constexpr double kOptionsConfirmSeconds{4.0};
/**
 * @brief Nombre total de lignes navigables, tous onglets confondus : onglets, huit lignes de
 *        réglage (six listes, sélecteur d'ouvrage, interrupteur), deux rangées de circuit, une
 *        par action, Réinitialiser, Fermer ; chaque onglet n'en parcourt qu'une partie.
 */
inline constexpr std::size_t kOptionsRowCount{11 + settings::kActionCount + 2};
/**
 * @brief Nombre d'éléments de la grille de navigation, tous onglets confondus : onglets, champs
 *        des listes, segments d'ouvrage, interrupteur, boutons de circuit, cases de touche,
 *        Réinitialiser et Fermer. Les entrées des listes n'en font pas partie.
 */
inline constexpr std::size_t kOptionsNavigableCount{
    kOptionsTabCount + kOptionsDropdownCount + kOptionsStructureCount + 1 + kOptionsCircuitCount +
    settings::kActionCount * settings::kSlotsPerAction + 2};
/**
 * @brief Nombre maximal d'éléments décrits par une vue : la grille de navigation et les entrées
 *        d'une liste dépliée.
 */
inline constexpr std::size_t kOptionsItemCapacity{kOptionsNavigableCount +
                                                  kOptionsMaxDropdownEntries};
/** @brief Clé de traduction du titre du menu. */
inline constexpr std::string_view kOptionsTitleKey{"ui.options.title"};

/** @brief Onglets du menu, dans l'ordre d'affichage de gauche à droite. */
enum class OptionsTab : std::uint8_t {
    /** @brief Réglages généraux : langue de l'interface et circuit (onglet par défaut). */
    General,
    /** @brief Réglages visuels : ambiance, qualité, ouvrages, flou de profondeur. */
    Graphics,
    /** @brief Réaffectation et réinitialisation des touches. */
    Keys,
};

/**
 * @brief Donne la clé de traduction du nom d'un onglet.
 * @param tab Onglet connu.
 * @return Clé « ui.options.tab.<nom> », vide si inconnu.
 */
[[nodiscard]] std::string_view optionsTabLabelKey(OptionsTab tab) noexcept;

/** @brief Sections du menu ; l'ordre des valeurs est celui des intitulés, pas de l'affichage. */
enum class OptionsSection : std::uint8_t {
    /** @brief Langue de l'interface (onglet Général). */
    Language,
    /** @brief Ambiance lumineuse (onglet Graphismes). */
    Ambience,
    /** @brief Qualité graphique (onglet Graphismes). */
    Quality,
    /** @brief Affectation des touches : texte composé, sans intitulé dessiné (onglet Touches). */
    Keys,
    /** @brief Style des ouvrages (onglet Graphismes, sous la qualité). */
    Structures,
    /** @brief Flou de profondeur (onglet Graphismes, en dernier). */
    DepthBlur,
    /** @brief Circuit enregistré, vide ou de démonstration (onglet Général, sous la langue). */
    Circuit,
    /** @brief Durée d'une journée du cycle jour/nuit (onglet Graphismes, sous l'ambiance). */
    DayLength,
    /** @brief Météo (onglet Graphismes, sous la durée d'une journée, P8.B4). */
    Weather,
    /** @brief Saison (onglet Graphismes, sous la météo, N4.3). */
    Season,
};

/** @brief Nombre de sections du menu. */
inline constexpr std::size_t kOptionsSectionCount{10};

/** @brief Listes déroulantes du menu, dans l'ordre d'affichage. */
enum class OptionsDropdown : std::uint8_t {
    /** @brief Langue de l'interface (onglet Général). */
    Language,
    /** @brief Ambiance lumineuse (onglet Graphismes). */
    Ambience,
    /** @brief Durée d'une journée (onglet Graphismes). */
    DayLength,
    /** @brief Météo (onglet Graphismes). */
    Weather,
    /** @brief Saison (onglet Graphismes, N4.3). */
    Season,
    /** @brief Qualité graphique (onglet Graphismes). */
    Quality,
};

/**
 * @brief Donne la section dont une liste déroulante porte le libellé.
 * @param dropdown Liste connue.
 * @return Section de la ligne de la liste.
 */
[[nodiscard]] OptionsSection optionsDropdownSection(OptionsDropdown dropdown) noexcept;

/**
 * @brief Donne le nombre d'entrées d'une liste déroulante.
 * @param dropdown Liste connue.
 * @param includePseudo Vrai si la pseudo-locale est proposée (quatrième langue).
 * @return Nombre de choix de la liste, au plus kOptionsMaxDropdownEntries.
 */
[[nodiscard]] std::size_t optionsDropdownEntryCount(OptionsDropdown dropdown,
                                                    bool includePseudo) noexcept;

/**
 * @brief Donne la clé de traduction de l'intitulé d'une section.
 * @param section Section connue.
 * @return Clé « ui.options.section.<nom> », vide si inconnue.
 */
[[nodiscard]] std::string_view optionsSectionLabelKey(OptionsSection section) noexcept;

/**
 * @brief Donne l'onglet qui affiche une section.
 * @param section Section connue.
 * @return Onglet de la section ; Général pour une valeur inconnue.
 */
[[nodiscard]] OptionsTab optionsSectionTab(OptionsSection section) noexcept;

/**
 * @brief Donne la clé de traduction de l'état affiché par l'interrupteur du flou de profondeur.
 * @param enabled Vrai si le flou est activé.
 * @return Clé « ui.options.depth_blur.on » ou « ui.options.depth_blur.off ».
 */
[[nodiscard]] std::string_view depthBlurLabelKey(bool enabled) noexcept;

/**
 * @brief Géométrie du menu complètement ouvert, recalculée selon le viewport.
 *
 * Le contenu de chaque onglet occupe la même zone sous la barre d'onglets : les rectangles des
 * onglets inactifs sont calculés mais ni dessinés ni cliquables.
 */
struct OptionsMenuLayout {
    /** @brief Faux si la surface est trop petite ou invalide pour afficher le menu. */
    bool visible{};
    /** @brief Facteur d'échelle appliqué aux dimensions de référence. */
    double scale{1.0};
    /**
     * @brief Enveloppe du panneau, centrée dans le viewport, à la hauteur de l'onglet le plus
     *        haut ; le panneau dessiné (OptionsMenuView::panel) n'en prend que le haut.
     */
    Rect panel{};
    /** @brief Zone du titre, en haut à gauche du panneau. */
    Rect title{};
    /** @brief Bouton rond Fermer, en haut à droite (rectangle englobant). */
    Rect close{};
    /** @brief Plateau arrondi qui porte les onglets, sous le titre. */
    Rect tabBar{};
    /** @brief Languettes des onglets, dans l'ordre de OptionsTab. */
    std::array<Rect, kOptionsTabCount> tabs{};
    /** @brief Zone commune du contenu des onglets. */
    Rect content{};
    /**
     * @brief Libellés des sections, dans l'ordre de OptionsSection ; vide pour Keys. Pour une
     *        ligne de réglage, zone du texte entre l'icône et le contrôle.
     */
    std::array<Rect, kOptionsSectionCount> sectionHeaders{};
    /**
     * @brief Lignes complètes des sections (fond de carte, icône à gauche), dans l'ordre de
     *        OptionsSection ; vides pour Keys.
     */
    std::array<Rect, kOptionsSectionCount> sectionRows{};
    /** @brief Champs des listes déroulantes, dans l'ordre de OptionsDropdown. */
    std::array<Rect, kOptionsDropdownCount> dropdownFields{};
    /** @brief Fonds des listes déroulantes dépliées, dans l'ordre de OptionsDropdown. */
    std::array<Rect, kOptionsDropdownCount> dropdownLists{};
    /**
     * @brief Nombre d'entrées de chaque liste, dans l'ordre de OptionsDropdown (langues : 3, ou
     *        4 avec Pseudo).
     */
    std::array<std::size_t, kOptionsDropdownCount> dropdownEntryCounts{};
    /**
     * @brief Entrées des listes : [liste dans l'ordre de OptionsDropdown][choix dans l'ordre des
     *        settings::*Choices] ; seules les dropdownEntryCounts premières de chaque liste servent.
     */
    std::array<std::array<Rect, kOptionsMaxDropdownEntries>, kOptionsDropdownCount>
        dropdownEntries{};
    /** @brief Segments du sélecteur d'ouvrage, dans l'ordre de settings::structureStyleChoices. */
    std::array<Rect, kOptionsStructureCount> structureSegments{};
    /** @brief Interrupteur du flou de profondeur. */
    Rect depthBlurSwitch{};
    /** @brief Boutons de la section Circuit, dans l'ordre de CircuitCommand. */
    std::array<Rect, kOptionsCircuitCount> circuitButtons{};
    /** @brief Libellés des actions, dans l'ordre de settings::allActions. */
    std::array<Rect, settings::kActionCount> bindingLabels{};
    /** @brief Cases des touches : [action][emplacement principal ou secondaire]. */
    std::array<std::array<Rect, settings::kSlotsPerAction>, settings::kActionCount> bindingSlots{};
    /** @brief Bouton « Réinitialiser les touches », sous la liste des touches. */
    Rect resetKeys{};
    /** @brief Zone des messages (échange, touche réservée), en bas du panneau le plus haut. */
    Rect notice{};
    /**
     * @brief Hauteur du panneau ajustée au contenu de chaque onglet, dans l'ordre de
     *        OptionsTab ; le haut du panneau ne bouge pas, seul son bas suit l'onglet.
     */
    std::array<double, kOptionsTabCount> tabPanelHeights{};
};

/**
 * @brief Dimensionne le menu en une colonne centrée sous la barre d'onglets, sans déborder du
 *        viewport.
 *
 * L'échelle vaut 1 pour 600 pixels de haut, bornée comme la barre d'outils, puis réduite pour
 * que le panneau tienne avec une marge ; en dessous de kOptionsMinScale le menu est masqué.
 * layout.panel est l'enveloppe à la hauteur de l'onglet le plus haut (Touches) ;
 * tabPanelHeights donne la hauteur ajustée de chaque onglet, vers laquelle le contrôleur anime
 * le panneau dessiné (OptionsMenuView::panel), haut fixe.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @param includePseudo Vrai pour réserver une quatrième entrée de langue (Pseudo).
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
[[nodiscard]] OptionsMenuLayout makeOptionsMenuLayout(core::Viewport viewport,
                                                      bool includePseudo) noexcept;

/** @brief Nature d'un élément interactif du menu. */
enum class OptionsItemKind : std::uint8_t {
    /** @brief Languette d'onglet, index dans l'ordre de OptionsTab. */
    Tab,
    /** @brief Champ d'une liste déroulante, index dans l'ordre de OptionsDropdown. */
    Dropdown,
    /**
     * @brief Entrée d'une liste dépliée : index de la liste dans l'ordre de OptionsDropdown,
     *        slot du choix dans l'ordre des settings::*Choices de cette liste.
     */
    DropdownEntry,
    /** @brief Segment de style d'ouvrage, index dans settings::structureStyleChoices. */
    Structure,
    /** @brief Interrupteur du flou de profondeur (index 0) : chaque activation l'inverse. */
    DepthBlur,
    /** @brief Bouton de la section Circuit, index dans l'ordre de CircuitCommand. */
    Circuit,
    /** @brief Case de touche : index d'action dans settings::allActions et emplacement. */
    Binding,
    /** @brief Bouton « Réinitialiser les touches ». */
    ResetKeys,
    /** @brief Bouton Fermer. */
    Close,
};

/** @brief Commandes de la section Circuit (P7.A), dans l'ordre d'affichage. */
enum class CircuitCommand : std::uint8_t {
    /** @brief Enregistrer le circuit en cours, sans confirmation. */
    Save,
    /** @brief Charger le circuit enregistré, après confirmation (le circuit en cours est remplacé). */
    Load,
    /** @brief Repartir d'un plateau vide, après confirmation. */
    Empty,
    /** @brief Repartir du circuit de démonstration, après confirmation. */
    Demo,
};

/**
 * @brief Indique si une commande de circuit remplace le circuit en cours et demande donc un
 *        second clic.
 * @param command Commande connue.
 * @return Vrai pour Charger, Circuit vide et Circuit de démonstration.
 */
[[nodiscard]] constexpr bool circuitCommandNeedsConfirmation(CircuitCommand command) noexcept {
    return command != CircuitCommand::Save;
}

/** @brief Élément interactif désigné par sa nature, son index et son emplacement. */
struct OptionsItem {
    /** @brief Nature de l'élément. */
    OptionsItemKind kind{OptionsItemKind::Close};
    /**
     * @brief Index de l'onglet, de la liste, du segment, du bouton de circuit ou de l'action ;
     *        zéro pour les éléments uniques.
     */
    std::size_t index{};
    /**
     * @brief Emplacement de touche (0 ou 1) d'une case de touche, ou rang du choix d'une entrée
     *        de liste ; zéro pour les autres éléments.
     */
    std::size_t slot{};

    /**
     * @brief Compare nature, index et emplacement de deux éléments.
     * @param other Élément comparé.
     * @return Vrai s'ils désignent le même élément.
     */
    [[nodiscard]] constexpr bool operator==(const OptionsItem &other) const noexcept = default;
};

/**
 * @brief Donne le rectangle d'un élément dans une disposition.
 * @param layout Disposition de l'image.
 * @param item Élément valide pour cette disposition.
 * @return Rectangle de l'élément, vide si l'élément n'existe pas.
 */
[[nodiscard]] Rect optionsItemBounds(const OptionsMenuLayout &layout, OptionsItem item) noexcept;

/**
 * @brief Donne l'onglet qui affiche un élément.
 * @param item Élément du menu.
 * @return Onglet de l'élément, ou absence pour les éléments toujours visibles (languettes
 *         d'onglet et bouton Fermer).
 */
[[nodiscard]] std::optional<OptionsTab> optionsItemTab(OptionsItem item) noexcept;

/** @brief Entrées utiles au menu pendant une image. */
struct OptionsMenuInput {
    /** @brief Position du pointeur, en pixels logiques. */
    core::Vec2 pointer{};
    /** @brief Début de l'interaction principale. */
    bool pressed{};
    /** @brief Fin de l'interaction principale. */
    bool released{};
    /** @brief Clic ou tap sans glissement à la fin de l'interaction. */
    bool tap{};
    /**
     * @brief Première touche appuyée à cette image, réservées comprises (Échap, Maj, Ctrl,
     *        Alt), avec l'état de Ctrl ; absence si aucune.
     */
    std::optional<settings::KeyChord> key;
    /**
     * @brief Vrai si Maj est maintenue : Maj+Tab remonte d'une ligne, Ctrl+Maj+Tab passe à
     *        l'onglet précédent.
     */
    bool shift{};
};

/** @brief Nature du message affiché en bas du menu. */
enum class OptionsNoticeKind : std::uint8_t {
    /** @brief Aucun message. */
    None,
    /** @brief Conflit résolu : l'action déplacée a repris l'ancienne touche. */
    Swapped,
    /** @brief Conflit résolu : l'action déplacée n'a plus de touche. */
    Unbound,
    /** @brief Touche réservée refusée pendant la capture. */
    Reserved,
    /** @brief Toutes les touches ont retrouvé leurs valeurs par défaut. */
    ResetDone,
    /** @brief Un bouton de circuit attend son second clic : le circuit en cours sera remplacé. */
    CircuitConfirm,
    /** @brief Le circuit a été enregistré. */
    CircuitSaved,
    /** @brief L'enregistrement a échoué (stockage indisponible ou en erreur). */
    CircuitSaveFailed,
    /** @brief Le circuit enregistré a été chargé. */
    CircuitLoaded,
    /** @brief Aucun circuit n'a encore été enregistré. */
    CircuitMissing,
    /** @brief Le fichier enregistré est invalide : la partie en cours est conservée. */
    CircuitInvalid,
    /** @brief La lecture a échoué (stockage indisponible ou en erreur). */
    CircuitLoadFailed,
    /** @brief Le plateau a été vidé. */
    CircuitEmptied,
    /** @brief Le circuit de démonstration a été rechargé. */
    CircuitDemo,
};

/** @brief Message courant du menu et son fondu. */
struct OptionsNotice {
    /** @brief Nature du message. */
    OptionsNoticeKind kind{OptionsNoticeKind::None};
    /** @brief Action déplacée (Swapped, Unbound). */
    settings::Action action{settings::Action::Rotate};
    /** @brief Combinaison qui a changé de propriétaire (Swapped, Unbound). */
    settings::KeyChord chord{};
    /** @brief Opacité du message, de 0 à 1. */
    double alpha{};
};

/**
 * @brief Donne la clé de traduction d'un message.
 * @param kind Nature du message.
 * @return Clé « ui.options.keys.<nom> », vide pour None.
 */
[[nodiscard]] std::string_view optionsNoticeKey(OptionsNoticeKind kind) noexcept;

/**
 * @brief Compose le texte d'un message dans la langue active.
 * @param notice Message courant.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @return Texte formaté, vide pour None ou si la traduction est invalide.
 */
[[nodiscard]] std::string optionsNoticeText(const OptionsNotice &notice,
                                            const i18n::Catalogs &catalogs);

/**
 * @brief Compose le texte d'un message selon la disposition réelle du clavier.
 * @param notice Message courant.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @return Texte formaté, vide pour None ou si la traduction est invalide.
 */
[[nodiscard]] std::string optionsNoticeText(const OptionsNotice &notice,
                                            const i18n::Catalogs &catalogs,
                                            const settings::KeyGlyphProvider &glyphs);

/** @brief Apparence animée d'un élément pour l'image courante. */
struct OptionsItemView {
    /** @brief Élément décrit. */
    OptionsItem item{};
    /** @brief Rectangle au repos, avant échelle animée. */
    Rect bounds{};
    /** @brief Échelle animée autour du centre (1 au repos). */
    double scale{1.0};
    /** @brief Vrai si le pointeur survole l'élément. */
    bool hovered{};
    /** @brief Vrai si l'élément a le focus clavier. */
    bool focused{};
    /**
     * @brief Vrai pour l'entrée, le segment ou l'onglet correspondant au réglage courant, pour
     *        l'interrupteur allumé et pour le champ dont la liste est dépliée.
     */
    bool selected{};
    /** @brief Vrai pour la case en attente d'une nouvelle touche. */
    bool capturing{};
    /** @brief Vrai pour le bouton de circuit qui attend son second clic. */
    bool confirming{};
    /**
     * @brief Clé de traduction du libellé ; vide pour une case de touche affectée, dont le
     *        libellé se compose avec settings::chordLabel(chord).
     */
    std::string_view labelKey;
    /** @brief Combinaison affichée par une case de touche affectée. */
    std::optional<settings::KeyChord> chord;
};

/** @brief Vue en lecture seule du menu, transmise au renderer. */
struct OptionsMenuView {
    /** @brief Disposition complètement ouverte de l'image. */
    OptionsMenuLayout layout{};
    /** @brief Vrai si le menu est ouvert ou en cours d'ouverture. */
    bool open{};
    /** @brief Vrai si quelque chose doit être dessiné (ouvert ou en cours de fermeture). */
    bool visible{};
    /** @brief Avancement linéaire de l'ouverture, de 0 (fermé) à 1 (ouvert). */
    double progress{};
    /** @brief Échelle du panneau autour de son centre, avec rebond easeOutBack à l'ouverture. */
    double panelScale{kOptionsClosedScale};
    /** @brief Opacité du panneau et du voile d'arrière-plan, de 0 à 1. */
    double alpha{};
    /** @brief Onglet actif, dont le contenu est dessiné. */
    OptionsTab tab{OptionsTab::General};
    /** @brief Avancement linéaire de la transition depuis le dernier changement d'onglet. */
    double tabProgress{1.0};
    /** @brief Opacité du contenu de l'onglet pendant la transition, de 0 à 1. */
    double contentAlpha{1.0};
    /**
     * @brief Décalage horizontal du contenu entrant, en pixels logiques : positif s'il arrive
     *        de la droite (onglet suivant), nul au repos.
     */
    double contentOffset{};
    /**
     * @brief Pastille miel de l'onglet actif, glissée de l'ancien onglet vers le nouveau avec un
     *        léger rebond (easeOutBack).
     */
    Rect tabIndicator{};
    /**
     * @brief Apparence des éléments visibles (onglets, contenu de l'onglet actif, Fermer) ;
     *        seuls les itemCount premiers sont significatifs.
     */
    std::array<OptionsItemView, kOptionsItemCapacity> items{};
    /** @brief Nombre d'éléments visibles significatifs. */
    std::size_t itemCount{};
    /** @brief Vrai si le focus clavier doit être souligné (dernière action au clavier). */
    bool keyboardFocus{};
    /** @brief Case en attente d'une nouvelle touche, ou absence. */
    std::optional<OptionsItem> capturing;
    /** @brief Pulsation de la case en attente, de 0 à 1. */
    double capturePulse{};
    /** @brief Message courant. */
    OptionsNotice notice{};
    /**
     * @brief Liste déroulante dépliée, ou absence. Ses entrées sont les derniers éléments de
     *        items, pour être dessinées par-dessus le reste.
     */
    std::optional<OptionsDropdown> dropdown;
    /** @brief Déroulé de la liste, de 0 (repliée) à 1 (dépliée), avec un léger rebond. */
    double dropdownProgress{};
    /** @brief Position du bouton de l'interrupteur, de 0 (éteint) à 1 (allumé), avec ressort. */
    double switchPosition{};
    /** @brief Pastille miel du sélecteur d'ouvrage, glissée d'un segment à l'autre. */
    Rect segmentIndicator{};
    /** @brief Panneau dessiné : hauteur animée vers celle de l'onglet actif, avec ressort. */
    Rect panel{};
    /** @brief Zone des messages, en bas du panneau dessiné. */
    Rect noticeArea{};
};

/** @brief Textes traduits d'une image du menu, composés hors du dessin. */
struct OptionsMenuText {
    /** @brief Titre du panneau. */
    std::string title;
    /** @brief Intitulés des sections, dans l'ordre de OptionsSection. */
    std::array<std::string, kOptionsSectionCount> sections;
    /** @brief Libellés des actions, dans l'ordre de settings::allActions. */
    std::array<std::string, settings::kActionCount> actions;
    /** @brief Libellé de chaque élément, au même rang que OptionsMenuView::items. */
    std::array<std::string, kOptionsItemCapacity> items;
    /** @brief Texte du message courant, vide sans message. */
    std::string notice;
};

/**
 * @brief Compose tous les textes affichés par le menu dans la langue active.
 *
 * Les cases de touche affectées reçoivent settings::chordLabel selon la disposition réelle du
 * clavier ; les autres éléments reçoivent la traduction de leur labelKey.
 * @param view Vue de l'image, calculée par OptionsMenuController::update.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @param text Textes réécrits sur place, pour réutiliser leurs allocations d'une image à
 *        l'autre.
 * @return Aucun (void).
 */
void composeOptionsMenuText(const OptionsMenuView &view, const i18n::Catalogs &catalogs,
                            const settings::KeyGlyphProvider &glyphs, OptionsMenuText &text);

/** @brief Conséquences d'une image du menu pour la session. */
struct OptionsMenuEvents {
    /** @brief Vrai si le menu capte pointeur et clavier : le monde ne doit pas les traiter. */
    bool consumed{};
    /** @brief Vrai si un réglage a changé à cette image (à appliquer, puis à sauvegarder). */
    bool changed{};
    /** @brief Vrai si la langue a changé à cette image (catalogue à resélectionner). */
    bool languageChanged{};
    /** @brief Vrai si le menu s'est fermé à cette image. */
    bool closed{};
    /** @brief Commande de circuit demandée à cette image (confirmée si nécessaire), ou absence. */
    std::optional<CircuitCommand> circuit;
};

/** @brief Traitement attendu d'un appui sur Échap, selon l'état du jeu. */
enum class EscapeRoute : std::uint8_t {
    /** @brief Le menu attend une touche : Échap annule la capture, le menu reste ouvert. */
    CancelCapture,
    /** @brief Le menu est ouvert : Échap le ferme. */
    CloseMenu,
    /** @brief Un outil est en cours (pièce en main, collage, déplacement, sélection) : Échap
     *         l'annule, sans ouvrir le menu. */
    CancelTool,
    /** @brief Rien n'est en cours : Échap ouvre le menu. */
    OpenMenu,
};

/**
 * @brief Applique la règle d'Échap : capture, puis menu ouvert, puis outil, puis ouverture.
 * @param menuOpen Vrai si le menu Options est ouvert.
 * @param capturing Vrai si le menu attend une nouvelle touche.
 * @param toolActive Vrai si un outil est en cours : pièce en main, collage, déplacement ou
 *        sélection non vide.
 * @return Traitement à appliquer à cet appui.
 */
[[nodiscard]] EscapeRoute routeEscape(bool menuOpen, bool capturing, bool toolActive) noexcept;

/**
 * @brief Contrôleur du menu Options : ouverture animée, navigation, capture et vue.
 *
 * Le menu est modal : tant qu'il est visible, il capte le pointeur et le clavier. Les
 * réglages sont modifiés en place et signalés par OptionsMenuEvents::changed ; le contrôleur
 * ne lit ni n'écrit aucun fichier. Les animations avancent avec le temps réel de l'image.
 *
 * Le menu est découpé en onglets (Général, Graphismes, Touches) : seuls les éléments de
 * l'onglet actif, les languettes et Fermer sont visibles et cliquables. L'onglet actif est
 * mémorisé d'une ouverture à l'autre pendant la vie du contrôleur (la session).
 *
 * Clavier, hors capture : flèches haut/bas, Tab et Maj+Tab pour changer de ligne dans l'onglet
 * (la première ligne est celle des onglets, la dernière Fermer) ; flèches gauche/droite pour
 * changer d'élément dans la ligne, ce qui change aussitôt d'onglet sur la ligne des onglets,
 * change directement la valeur d'une liste déroulante et éteint ou allume l'interrupteur ;
 * Ctrl+Tab et Ctrl+Maj+Tab pour passer à l'onglet suivant ou précédent depuis n'importe quelle
 * ligne ; Entrée ou Espace pour activer (déplier une liste, basculer l'interrupteur) ; Échap
 * pour fermer. Liste dépliée : haut/bas parcourent les entrées, Entrée ou Espace choisit, Échap
 * ou Tab replie ; un clic hors de la liste la replie sans autre effet. Pendant une capture : Échap
 * annule, Ctrl seul est ignoré (début de combinaison), Maj et Alt sont refusées avec un
 * message, toute autre touche est affectée.
 */
class OptionsMenuController {
public:
    /**
     * @brief Construit un menu fermé.
     * @param includePseudo Vrai pour proposer la pseudo-locale (builds de débogage).
     * @return Aucun (constructeur).
     */
    explicit OptionsMenuController(bool includePseudo = false) noexcept;

    /**
     * @brief Ouvre le menu sur l'onglet mémorisé, focus sur la première ligne de son contenu
     *        (valeur courante pour une ligne de choix), sans capture ni message.
     * @param settings Réglages courants, pour placer le focus sur la valeur courante.
     * @return Aucun (void).
     */
    void open(const settings::Settings &settings) noexcept;

    /**
     * @brief Ferme le menu en annulant toute capture.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void close() noexcept;

    /**
     * @brief Indique si le menu est ouvert (ou en cours d'ouverture).
     * @param none Aucun paramètre.
     * @return Vrai entre open et close.
     */
    [[nodiscard]] bool isOpen() const noexcept;

    /**
     * @brief Indique si le menu doit être dessiné (ouvert ou en cours de fermeture).
     * @param none Aucun paramètre.
     * @return Vrai tant que l'animation de fermeture n'est pas terminée.
     */
    [[nodiscard]] bool isVisible() const noexcept;

    /**
     * @brief Indique si le menu attend une nouvelle touche.
     * @param none Aucun paramètre.
     * @return Vrai pendant une capture.
     */
    [[nodiscard]] bool isCapturing() const noexcept;

    /**
     * @brief Donne l'onglet actif, mémorisé même menu fermé.
     * @param none Aucun paramètre.
     * @return Onglet affiché à la prochaine ouverture.
     */
    [[nodiscard]] OptionsTab activeTab() const noexcept;

    /**
     * @brief Traite les entrées de l'image, modifie les réglages et fait avancer les animations.
     * @param settings Réglages courants, modifiés en place par les choix du joueur.
     * @param input Entrées de l'image (pointeur et première touche appuyée).
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Conséquences de l'image pour la session.
     */
    [[nodiscard]] OptionsMenuEvents update(settings::Settings &settings,
                                           const OptionsMenuInput &input, core::Viewport viewport,
                                           double seconds);

    /**
     * @brief Consulte l'état à dessiner, calculé lors du dernier update.
     * @param none Aucun paramètre.
     * @return Vue en lecture seule, valable jusqu'au prochain update.
     */
    [[nodiscard]] const OptionsMenuView &view() const noexcept;

    /**
     * @brief Affiche le résultat d'une commande de circuit, rendu plus tard par la session.
     * @param kind Message de circuit (CircuitSaved à CircuitDemo).
     * @return Aucun (void).
     */
    void showCircuitNotice(OptionsNoticeKind kind) noexcept;

private:
    /**
     * @brief Donne les lignes parcourues au clavier dans l'onglet actif.
     * @param none Aucun paramètre.
     * @return Lignes globales dans l'ordre de navigation : onglets, contenu, Fermer.
     */
    [[nodiscard]] std::span<const std::size_t> activeRows() const noexcept;

    /**
     * @brief Indique si un élément est visible et interactif dans l'onglet actif.
     * @param item Élément valide.
     * @return Vrai pour les languettes, Fermer et le contenu de l'onglet actif.
     */
    [[nodiscard]] bool isItemVisible(OptionsItem item) const noexcept;

    /**
     * @brief Change d'onglet : annule la capture et lance la transition du contenu.
     * @param tab Onglet demandé.
     * @return Aucun (void).
     */
    void selectTab(OptionsTab tab) noexcept;

    /**
     * @brief Place le focus sur une ligne : sur le segment courant pour le sélecteur d'ouvrage,
     *        sur l'onglet actif pour la ligne des onglets, sur le champ d'une liste.
     * @param row Ligne de destination.
     * @param settings Réglages courants.
     * @return Aucun (void).
     */
    void focusRow(std::size_t row, const settings::Settings &settings) noexcept;

    /**
     * @brief Trouve l'élément sous le pointeur.
     * @param layout Disposition de l'image.
     * @param pointer Position en pixels logiques.
     * @return Élément survolé, ou absence.
     */
    [[nodiscard]] std::optional<OptionsItem> hitTest(const OptionsMenuLayout &layout,
                                                     core::Vec2 pointer) const noexcept;

    /**
     * @brief Applique l'effet d'un élément activé au clic ou au clavier.
     * @param item Élément activé.
     * @param settings Réglages modifiés en place.
     * @param events Conséquences de l'image, complétées sur place.
     * @return Aucun (void).
     */
    void activate(OptionsItem item, settings::Settings &settings, OptionsMenuEvents &events);

    /**
     * @brief Traite une touche pendant une capture.
     * @param chord Touche appuyée avec l'état de Ctrl.
     * @param settings Réglages modifiés en place.
     * @param events Conséquences de l'image, complétées sur place.
     * @return Aucun (void).
     */
    void handleCapture(settings::KeyChord chord, settings::Settings &settings,
                       OptionsMenuEvents &events);

    /**
     * @brief Traite une touche de navigation hors capture.
     * @param chord Touche appuyée avec l'état de Ctrl.
     * @param shift Vrai si Maj est maintenue (Maj+Tab, Ctrl+Maj+Tab).
     * @param settings Réglages modifiés en place.
     * @param events Conséquences de l'image, complétées sur place.
     * @return Aucun (void).
     */
    void handleNavigation(settings::KeyChord chord, bool shift, settings::Settings &settings,
                          OptionsMenuEvents &events);

    /**
     * @brief Déplace le focus d'une ligne dans l'onglet actif, de façon cyclique.
     * @param step +1 pour la ligne suivante, -1 pour la précédente.
     * @param settings Réglages courants, pour placer le focus sur la valeur choisie.
     * @return Aucun (void).
     */
    void moveFocusRow(int step, const settings::Settings &settings) noexcept;

    /**
     * @brief Donne le rang du choix courant d'une liste déroulante.
     * @param dropdown Liste connue.
     * @param settings Réglages courants.
     * @return Rang de la valeur courante dans la liste.
     */
    [[nodiscard]] std::size_t currentChoice(OptionsDropdown dropdown,
                                            const settings::Settings &settings) const noexcept;

    /**
     * @brief Déplie une liste, entrée courante mise en avant ; replie toute autre liste.
     * @param dropdown Liste à déplier.
     * @param settings Réglages courants.
     * @return Aucun (void).
     */
    void openDropdown(OptionsDropdown dropdown, const settings::Settings &settings) noexcept;

    /**
     * @brief Traite une touche pendant qu'une liste est dépliée : haut/bas parcourent, Entrée ou
     *        Espace choisit, Échap ou Tab replie.
     * @param chord Touche appuyée avec l'état de Ctrl.
     * @param settings Réglages modifiés en place.
     * @param events Conséquences de l'image, complétées sur place.
     * @return Aucun (void).
     */
    void handleDropdownKey(settings::KeyChord chord, settings::Settings &settings,
                           OptionsMenuEvents &events);

    /**
     * @brief Donne la position animée de la pastille de l'onglet actif.
     * @param none Aucun paramètre.
     * @return Position en rang d'onglet, avec le léger dépassement de easeOutBack.
     */
    [[nodiscard]] double tabIndicatorPosition() const noexcept;

    /**
     * @brief Affiche un nouveau message, qui remplace le précédent.
     * @param kind Nature du message.
     * @param action Action concernée, le cas échéant.
     * @param chord Combinaison concernée, le cas échéant.
     * @return Aucun (void).
     */
    void showNotice(OptionsNoticeKind kind, settings::Action action,
                    settings::KeyChord chord) noexcept;

    /**
     * @brief Complète l'apparence d'un élément d'après son état : libellé, valeur courante,
     *        liste dépliée ou confirmation attendue.
     * @param entry Apparence dont item et capturing sont déjà posés, complétée sur place.
     * @param settings Réglages courants.
     * @return Aucun (void).
     */
    void describeItem(OptionsItemView &entry, const settings::Settings &settings) const noexcept;

    /**
     * @brief Compose la vue en lecture seule de l'image.
     * @param layout Disposition de l'image.
     * @param settings Réglages courants.
     * @return Aucun (void).
     */
    void buildView(const OptionsMenuLayout &layout, const settings::Settings &settings) noexcept;

    /** @brief Vrai si la pseudo-locale est proposée. */
    bool includePseudo_{};
    /** @brief Vrai entre open et close. */
    bool open_{};
    /** @brief Onglet actif, conservé entre deux ouvertures. */
    OptionsTab tab_{OptionsTab::General};
    /**
     * @brief Position de départ de la pastille de l'onglet actif lors du dernier changement, en
     *        rang d'onglet (fractionnaire si le changement a interrompu une transition).
     */
    double tabFrom_{0.0};
    /** @brief Sens du glissement du contenu entrant : +1 depuis la droite, -1 depuis la gauche. */
    double tabSlideSign_{1.0};
    /** @brief Avancement linéaire de la transition d'onglet, de 0 à 1. */
    double tabProgress_{1.0};
    /** @brief Avancement linéaire de l'ouverture, de 0 à 1. */
    double progress_{};
    /** @brief Ligne globale du focus clavier, toujours dans activeRows(). */
    std::size_t focusRow_{};
    /** @brief Colonne du focus clavier dans sa ligne. */
    std::size_t focusColumn_{};
    /** @brief Vrai si la dernière interaction est clavier. */
    bool keyboardFocus_{};
    /** @brief Liste déroulante dépliée, ou absence. */
    std::optional<OptionsDropdown> dropdown_;
    /** @brief Entrée mise en avant dans la liste dépliée (clavier ou survol). */
    std::size_t dropdownHighlight_{};
    /** @brief Avancement linéaire du déroulé de la liste, de 0 à 1. */
    double dropdownProgress_{};
    /** @brief Vrai si le geste en cours a replié une liste : son relâchement n'agit pas. */
    bool swallowRelease_{};
    /** @brief Ressort du bouton de l'interrupteur, de 0 (éteint) à 1 (allumé). */
    SpringState switchSpring_{};
    /** @brief Ressort de la pastille du sélecteur d'ouvrage, en rang de segment. */
    SpringState segmentSpring_{};
    /** @brief Ressort de la hauteur du panneau, en pixels logiques (0 : à poser d'emblée). */
    SpringState panelSpring_{};
    /** @brief Durée de la dernière image, en secondes, pour les ressorts de buildView. */
    double lastStep_{};
    /** @brief Case en attente d'une nouvelle touche. */
    std::optional<OptionsItem> capturing_;
    /** @brief Élément pressé dont le relâchement activera l'effet. */
    std::optional<OptionsItem> pressedItem_;
    /** @brief Vrai si le geste en cours a commencé hors du panneau (clic extérieur). */
    bool pressedOutside_{};
    /** @brief Élément survolé à l'image courante. */
    std::optional<OptionsItem> hovered_;
    /** @brief Ressorts d'échelle des éléments de la grille, dans l'ordre de navigation. */
    std::array<SpringState, kOptionsNavigableCount> springs_{};
    /** @brief Message courant. */
    OptionsNotice notice_{};
    /** @brief Temps restant d'affichage du message, en secondes. */
    double noticeSeconds_{};
    /** @brief Phase de la pulsation de capture, en secondes. */
    double pulseSeconds_{};
    /** @brief Bouton de circuit qui attend son second clic, index de CircuitCommand. */
    std::optional<std::size_t> confirming_;
    /** @brief Temps restant pour confirmer, en secondes. */
    double confirmSeconds_{};
    /** @brief Vue de la dernière image. */
    OptionsMenuView view_{};
};

} // namespace tinytracks::ui
