/**
 * @file key_bindings.hpp
 * @brief Déclare les touches indépendantes du moteur, les actions réaffectables et leurs
 *        affectations avec échange doux en cas de conflit.
 */
#pragma once

#include "i18n/catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

/** @brief Réglages du joueur, séparés des données de monde. */
namespace tinytracks::settings {

/**
 * @brief Touche physique du clavier, indépendante de Raylib et des plateformes.
 *
 * Les lettres et chiffres désignent la position d'une touche sur un clavier QWERTY américain,
 * comme les codes de touche de GLFW/Raylib : sur un clavier AZERTY, Key::A est la touche
 * marquée Q. Les quatre dernières valeurs sont des touches réservées (Échap et modificateurs),
 * jamais affectables, mais nécessaires pour signaler leur appui pendant une capture.
 */
enum class Key : std::uint8_t {
    /** @brief Lettre A. */
    A,
    /** @brief Lettre B. */
    B,
    /** @brief Lettre C. */
    C,
    /** @brief Lettre D. */
    D,
    /** @brief Lettre E. */
    E,
    /** @brief Lettre F. */
    F,
    /** @brief Lettre G. */
    G,
    /** @brief Lettre H. */
    H,
    /** @brief Lettre I. */
    I,
    /** @brief Lettre J. */
    J,
    /** @brief Lettre K. */
    K,
    /** @brief Lettre L. */
    L,
    /** @brief Lettre M. */
    M,
    /** @brief Lettre N. */
    N,
    /** @brief Lettre O. */
    O,
    /** @brief Lettre P. */
    P,
    /** @brief Lettre Q. */
    Q,
    /** @brief Lettre R. */
    R,
    /** @brief Lettre S. */
    S,
    /** @brief Lettre T. */
    T,
    /** @brief Lettre U. */
    U,
    /** @brief Lettre V. */
    V,
    /** @brief Lettre W. */
    W,
    /** @brief Lettre X. */
    X,
    /** @brief Lettre Y. */
    Y,
    /** @brief Lettre Z. */
    Z,
    /** @brief Chiffre 0 de la rangée supérieure. */
    Digit0,
    /** @brief Chiffre 1 de la rangée supérieure. */
    Digit1,
    /** @brief Chiffre 2 de la rangée supérieure. */
    Digit2,
    /** @brief Chiffre 3 de la rangée supérieure. */
    Digit3,
    /** @brief Chiffre 4 de la rangée supérieure. */
    Digit4,
    /** @brief Chiffre 5 de la rangée supérieure. */
    Digit5,
    /** @brief Chiffre 6 de la rangée supérieure. */
    Digit6,
    /** @brief Chiffre 7 de la rangée supérieure. */
    Digit7,
    /** @brief Chiffre 8 de la rangée supérieure. */
    Digit8,
    /** @brief Chiffre 9 de la rangée supérieure. */
    Digit9,
    /** @brief Flèche haut. */
    Up,
    /** @brief Flèche bas. */
    Down,
    /** @brief Flèche gauche. */
    Left,
    /** @brief Flèche droite. */
    Right,
    /** @brief Barre d'espace. */
    Space,
    /** @brief Entrée. */
    Enter,
    /** @brief Tabulation. */
    Tab,
    /** @brief Retour arrière. */
    Backspace,
    /** @brief Suppr. */
    Delete,
    /** @brief Inser. */
    Insert,
    /** @brief Début. */
    Home,
    /** @brief Fin. */
    End,
    /** @brief Page précédente. */
    PageUp,
    /** @brief Page suivante. */
    PageDown,
    /** @brief Touche de fonction F1. */
    F1,
    /** @brief Touche de fonction F2. */
    F2,
    /** @brief Touche de fonction F3. */
    F3,
    /** @brief Touche de fonction F4. */
    F4,
    /** @brief Touche de fonction F5. */
    F5,
    /** @brief Touche de fonction F6. */
    F6,
    /** @brief Touche de fonction F7. */
    F7,
    /** @brief Touche de fonction F8. */
    F8,
    /** @brief Touche de fonction F9. */
    F9,
    /** @brief Touche de fonction F10. */
    F10,
    /** @brief Touche de fonction F11. */
    F11,
    /** @brief Touche de fonction F12. */
    F12,
    /** @brief Signe moins de la rangée supérieure. */
    Minus,
    /** @brief Signe égal de la rangée supérieure. */
    Equal,
    /** @brief Virgule. */
    Comma,
    /** @brief Point. */
    Period,
    /** @brief Barre oblique. */
    Slash,
    /** @brief Point-virgule. */
    Semicolon,
    /** @brief Apostrophe. */
    Apostrophe,
    /** @brief Crochet ouvrant. */
    LeftBracket,
    /** @brief Crochet fermant. */
    RightBracket,
    /** @brief Barre oblique inverse. */
    Backslash,
    /** @brief Accent grave. */
    Grave,
    /** @brief Échap : fixe (annuler l'outil, ouvrir ou fermer le menu), réservée. */
    Escape,
    /** @brief Maj gauche ou droite : modificateur de rotation fine, réservée. */
    Shift,
    /** @brief Ctrl gauche ou droit : modificateur des combinaisons, réservée seule. */
    Control,
    /** @brief Alt gauche ou droit : non pris en charge dans les combinaisons, réservée. */
    Alt,
};

/** @brief Nombre de valeurs de Key, réservées comprises. */
inline constexpr std::size_t kKeyCount{static_cast<std::size_t>(Key::Alt) + 1};

/**
 * @brief Combinaison affectable : une touche principale, éventuellement avec Ctrl.
 *
 * Ctrl fait partie de la combinaison : « Ctrl+C » et « C » sont deux combinaisons distinctes,
 * et une combinaison sans Ctrl ne se déclenche pas quand Ctrl est maintenu.
 */
struct KeyChord {
    /** @brief Touche principale, non réservée pour une affectation valide. */
    Key key{Key::A};
    /** @brief Vrai si Ctrl (gauche ou droit) doit être maintenu. */
    bool control{};

    /**
     * @brief Compare deux combinaisons.
     * @param other Combinaison comparée.
     * @return Vrai si la touche et le modificateur sont identiques.
     */
    [[nodiscard]] constexpr bool operator==(const KeyChord &other) const noexcept = default;
};

/** @brief Commandes de jeu réaffectables au clavier. Échap et Maj restent fixes. */
enum class Action : std::uint8_t {
    /** @brief Tourner la pièce en main ou le groupe déplacé (E par défaut). */
    Rotate,
    /** @brief Supprimer la sélection (Suppr, puis Retour arrière par défaut). */
    Remove,
    /** @brief Recentrer la caméra (R par défaut). */
    RecenterCamera,
    /** @brief Accélérer la locomotive (flèche haut par défaut, répétée si maintenue). */
    TrainAccelerate,
    /** @brief Ralentir puis reculer (flèche bas par défaut, répétée si maintenue). */
    TrainDecelerate,
    /** @brief Arrêter la locomotive (Espace par défaut). */
    TrainStop,
    /** @brief Copier la sélection (Ctrl+C par défaut). */
    Copy,
    /** @brief Coller le presse-papiers (Ctrl+V par défaut). */
    Paste,
    /** @brief Annuler la dernière modification du circuit (Ctrl+Z par défaut). */
    Undo,
    /** @brief Rétablir la dernière modification annulée (Ctrl+Y par défaut). */
    Redo,
    /** @brief Entrée dans le mode contemplation (P8.B3, V par défaut). */
    Contemplate,
    /** @brief Vue d'ensemble du circuit vu du dessus (N8.1, Début par défaut). */
    OverviewCamera,
};

/** @brief Nombre d'actions réaffectables. */
inline constexpr std::size_t kActionCount{static_cast<std::size_t>(Action::OverviewCamera) + 1};

/** @brief Nombre d'emplacements par action : principal (0) et secondaire (1). */
inline constexpr std::size_t kSlotsPerAction{2};

/** @brief Combinaisons d'une action, un emplacement vide signifiant « aucune touche ». */
using ActionChords = std::array<std::optional<KeyChord>, kSlotsPerAction>;

/** @brief Motifs stables de refus d'une affectation. */
enum class BindingError : std::uint8_t {
    /** @brief Échap, Maj, Ctrl seul ou Alt : touche réservée. */
    ReservedKey,
    /** @brief Valeur de touche ou d'action hors énumération. */
    InvalidKey,
    /** @brief Emplacement supérieur ou égal à kSlotsPerAction. */
    InvalidSlot,
    /** @brief Table complète où une combinaison apparaît deux fois (replaceAll uniquement). */
    Conflict,
};

/** @brief Conséquence d'une affectation acceptée, pour informer le joueur. */
struct BindingChange {
    /**
     * @brief Action qui détenait déjà la combinaison, ou absence s'il n'y avait pas de conflit.
     *
     * Elle peut être l'action affectée elle-même si la combinaison occupait son autre
     * emplacement : les deux emplacements sont alors simplement échangés.
     */
    std::optional<Action> displaced;
    /** @brief Emplacement de l'action déplacée qui a reçu l'ancienne combinaison. */
    std::size_t displacedSlot{};
    /** @brief Combinaison reçue par l'action déplacée ; absence si elle perd sa touche. */
    std::optional<KeyChord> displacedReceived;
};

/**
 * @brief Indique si une touche est réservée et ne peut pas être affectée.
 * @param key Touche examinée.
 * @return Vrai pour Échap, Maj, Ctrl, Alt et toute valeur hors énumération.
 */
[[nodiscard]] bool isReservedKey(Key key) noexcept;

/**
 * @brief Indique si une combinaison est affectable.
 * @param chord Combinaison examinée.
 * @return Vrai si sa touche principale existe et n'est pas réservée.
 */
[[nodiscard]] bool isAssignableChord(KeyChord chord) noexcept;

/**
 * @brief Indique si un navigateur intercepte une combinaison avant la page (N7.2) ; sous le Web,
 *        isAssignableChord la refuse.
 * @param chord Combinaison examinée.
 * @return Vrai pour Ctrl+W, Ctrl+T, Ctrl+N, Ctrl+Tab, F5, F11 et F12.
 */
[[nodiscard]] bool isBrowserReservedChord(KeyChord chord) noexcept;

/**
 * @brief Donne le nom stable ASCII d'une touche, utilisé dans settings.json.
 * @param key Touche connue.
 * @return Nom snake_case (« e », « 0 », « up », « page_down », « f5 »…), vide si inconnue.
 */
[[nodiscard]] std::string_view keyName(Key key) noexcept;

/**
 * @brief Retrouve une touche d'après son nom stable, sensible à la casse.
 * @param name Nom stable ASCII.
 * @return Touche correspondante, réservées comprises, ou absence si le nom est inconnu.
 */
[[nodiscard]] std::optional<Key> parseKey(std::string_view name) noexcept;

/**
 * @brief Écrit une combinaison sous sa forme stable : « control+c » ou « delete ».
 * @param chord Combinaison à écrire.
 * @return Forme stable, vide si la touche est inconnue.
 */
[[nodiscard]] std::string chordName(KeyChord chord);

/**
 * @brief Lit une combinaison écrite par chordName.
 * @param name Forme stable, préfixe « control+ » facultatif.
 * @return Combinaison, réservée ou non, ou absence si la forme est inconnue.
 */
[[nodiscard]] std::optional<KeyChord> parseChord(std::string_view name) noexcept;

/**
 * @brief Donne le nom stable ASCII d'une action, utilisé dans settings.json.
 * @param action Action connue.
 * @return Nom snake_case (« rotate », « recenter_camera »…), vide si inconnue.
 */
[[nodiscard]] std::string_view actionName(Action action) noexcept;

/**
 * @brief Retrouve une action d'après son nom stable, sensible à la casse.
 * @param name Nom stable ASCII.
 * @return Action correspondante ou absence.
 */
[[nodiscard]] std::optional<Action> parseAction(std::string_view name) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une action.
 * @param action Action connue.
 * @return Clé « ui.options.action.<nom> », vide si l'action est inconnue.
 */
[[nodiscard]] std::string_view actionLabelKey(Action action) noexcept;

/**
 * @brief Donne la clé de traduction du libellé d'une touche nommée ; sert aux tests de
 *        complétude des catalogues (chordLabel lit la même table).
 * @param key Touche examinée.
 * @return Clé « ui.key.<nom> » pour les touches nommées (flèches, Espace, Suppr…), ou absence
 *         pour les lettres, chiffres, touches de fonction et signes affichés tels quels.
 */
[[nodiscard]] std::optional<std::string_view> keyLabelKey(Key key) noexcept;

/**
 * @brief Fournisseur injectable du texte gravé sur une touche selon la disposition réelle.
 *
 * Il n'est consulté que pour les touches affichées par leur glyphe (lettres, chiffres, signes,
 * touches de fonction) : sur un clavier AZERTY, la touche Key::Q (position du Q américain)
 * doit s'afficher « A ». Il retourne un texte UTF-8 court, ou absence pour garder le glyphe
 * QWERTY par défaut. Un fournisseur vide équivaut à toujours retourner absence. Il est fourni
 * par la plateforme (platform/) : le cœur n'appelle jamais d'API système.
 */
using KeyGlyphProvider = std::function<std::optional<std::string>(Key key)>;

/**
 * @brief Compose le libellé affichable d'une combinaison dans la langue active.
 * @param chord Combinaison à décrire.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @return Libellé tel que « Ctrl+C », « Suppr » ou « Flèche haut ».
 */
[[nodiscard]] std::string chordLabel(KeyChord chord, const i18n::Catalogs &catalogs);

/**
 * @brief Compose le libellé d'une combinaison selon la disposition réelle du clavier.
 * @param chord Combinaison à décrire.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @return Libellé tel que « Ctrl+A » sur un clavier AZERTY pour la position Key::Q.
 */
[[nodiscard]] std::string chordLabel(KeyChord chord, const i18n::Catalogs &catalogs,
                                     const KeyGlyphProvider &glyphs);

/** @brief Clé de traduction du libellé d'un emplacement sans touche. */
inline constexpr std::string_view kUnboundLabelKey{"ui.options.keys.unbound"};

/**
 * @brief Remplit un modèle de traduction « … ({key}) … » avec la touche courante d'une action.
 *
 * Le paramètre {key} reçoit le libellé du premier emplacement affecté (principal, sinon
 * secondaire), ou le texte de kUnboundLabelKey si l'action n'a aucune touche ; les info-bulles
 * suivent ainsi la réaffectation.
 * @param templateKey Clé de traduction du modèle, qui doit contenir {key} et rien d'autre.
 * @param chords Emplacements courants de l'action.
 * @param catalogs Traductions empruntées le temps de l'appel.
 * @param glyphs Fournisseur des glyphes de la disposition active, éventuellement vide.
 * @return Texte formaté, ou le texte brut du modèle si le formatage échoue.
 */
[[nodiscard]] std::string formatShortcut(std::string_view templateKey, const ActionChords &chords,
                                         const i18n::Catalogs &catalogs,
                                         const KeyGlyphProvider &glyphs);

/**
 * @brief Énumère les actions réaffectables dans l'ordre d'affichage du menu.
 * @param none Aucun paramètre.
 * @return Vue sur un tableau statique des kActionCount actions.
 */
[[nodiscard]] std::span<const Action> allActions() noexcept;

/**
 * @brief Affectations des actions aux combinaisons, sans aucun doublon ni touche réservée.
 *
 * Invariant : chaque combinaison présente est affectable et n'apparaît qu'une fois dans
 * l'ensemble des actions. Un conflit lors d'une affectation est résolu par échange doux :
 * l'action qui détenait la combinaison reçoit l'ancienne combinaison de l'emplacement modifié
 * (ou perd la touche si cet emplacement était vide), et BindingChange le signale pour que le
 * joueur en soit informé. Ce choix évite un refus frustrant tout en gardant chaque action
 * jouable la plupart du temps.
 */
class KeyBindings {
public:
    /**
     * @brief Construit les affectations par défaut du jeu.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    KeyBindings() noexcept;

    /**
     * @brief Donne les affectations par défaut : E, Suppr/Retour arrière, R, flèches haut et
     *        bas, Espace, Ctrl+C, Ctrl+V, Ctrl+Z, Ctrl+Y, V et Début.
     * @param none Aucun paramètre.
     * @return Affectations par défaut.
     */
    [[nodiscard]] static KeyBindings defaults() noexcept;

    /**
     * @brief Consulte les combinaisons d'une action.
     * @param action Action connue.
     * @return Copie des deux emplacements ; vides pour une action inconnue.
     */
    [[nodiscard]] ActionChords chords(Action action) const noexcept;

    /**
     * @brief Trouve l'action affectée à une combinaison ; point d'inspection des tests.
     * @param chord Combinaison appuyée, avec l'état exact de Ctrl.
     * @return Action affectée, ou absence.
     */
    [[nodiscard]] std::optional<Action> actionFor(KeyChord chord) const noexcept;

    /**
     * @brief Affecte une combinaison à un emplacement, avec échange doux en cas de conflit.
     * @param action Action à modifier.
     * @param slot Emplacement, 0 (principal) ou 1 (secondaire).
     * @param chord Nouvelle combinaison, non réservée.
     * @return Conséquence de l'affectation, ou erreur sans aucune modification.
     */
    [[nodiscard]] std::expected<BindingChange, BindingError> assign(Action action, std::size_t slot,
                                                                    KeyChord chord) noexcept;

    /**
     * @brief Vide un emplacement : l'action n'y répond plus à aucune touche.
     * @param action Action à modifier.
     * @param slot Emplacement, 0 ou 1.
     * @return Succès, ou erreur sans aucune modification.
     */
    [[nodiscard]] std::expected<void, BindingError> clear(Action action, std::size_t slot) noexcept;

    /**
     * @brief Rend à toutes les actions leurs combinaisons par défaut.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void resetAll() noexcept;

    /**
     * @brief Remplace toutes les affectations après contrôle de l'invariant.
     * @param table Emplacements de chaque action, dans l'ordre de Action.
     * @return Succès, ou ReservedKey pour une touche réservée ou inconnue, ou Conflict si deux
     *         emplacements partagent une combinaison ; aucune modification en cas d'erreur.
     */
    [[nodiscard]] std::expected<void, BindingError>
    replaceAll(const std::array<ActionChords, kActionCount> &table) noexcept;

    /**
     * @brief Indique si une table contient deux fois la même combinaison.
     * @param table Emplacements de chaque action.
     * @return Vrai en cas de doublon entre ou dans les actions.
     */
    [[nodiscard]] static bool
    hasConflict(const std::array<ActionChords, kActionCount> &table) noexcept;

    /**
     * @brief Consulte toute la table, par exemple pour la sérialiser.
     * @param none Aucun paramètre.
     * @return Référence valable tant que l'objet existe et n'est pas modifié.
     */
    [[nodiscard]] const std::array<ActionChords, kActionCount> &table() const noexcept;

    /**
     * @brief Compare deux ensembles d'affectations.
     * @param other Affectations comparées.
     * @return Vrai si tous les emplacements sont identiques.
     */
    [[nodiscard]] bool operator==(const KeyBindings &other) const noexcept = default;

private:
    /** @brief Emplacements de chaque action, indexés par la valeur de Action. */
    std::array<ActionChords, kActionCount> table_{};
};

} // namespace tinytracks::settings
