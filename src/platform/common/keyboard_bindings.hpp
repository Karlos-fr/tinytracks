/**
 * @file keyboard_bindings.hpp
 * @brief Relie les touches indépendantes du moteur aux codes de touche Raylib/GLFW et traduit
 *        l'état du clavier d'une image en commandes de jeu selon les affectations courantes.
 */
#pragma once

#include "platform/common/input.hpp"
#include "settings/key_bindings.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <optional>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Code de touche nul : aucune touche (KEY_NULL de Raylib). */
inline constexpr int kNoKeyCode{0};

/** @brief Code Raylib/GLFW de la touche Entrée du pavé numérique, assimilée à Entrée. */
inline constexpr int kKeypadEnterCode{335};

/** @brief Code Raylib/GLFW de Maj droite. */
inline constexpr int kRightShiftCode{344};

/** @brief Code Raylib/GLFW de Ctrl droit. */
inline constexpr int kRightControlCode{345};

/** @brief Code Raylib/GLFW d'Alt droite. */
inline constexpr int kRightAltCode{346};

/**
 * @brief Codes Raylib/GLFW (positions d'un clavier QWERTY américain) dans l'ordre de
 *        settings::Key ; les modificateurs désignent leur variante gauche.
 *
 * Les valeurs sont celles de l'énumération KeyboardKey de Raylib, elles-mêmes reprises de
 * GLFW ; le backend Raylib vérifie leur égalité à la compilation.
 */
inline constexpr std::array<int, settings::kKeyCount> kRaylibKeyCodes{{
    65,  66,  67,  68,  69,  70,  71,  72,  73,  74,  75,  76,  77,
    78,  79,  80,  81,  82,  83,  84,  85,  86,  87,  88,  89,  90, // A à Z
    48,  49,  50,  51,  52,  53,  54,  55,  56,  57,                // 0 à 9
    265, 264, 263, 262,                                             // flèches
    32,  257, 258, 259, 261, 260, 268, 269, 266, 267,               // édition
    290, 291, 292, 293, 294, 295, 296, 297, 298, 299, 300, 301,     // F1 à F12
    45,  61,  44,  46,  47,  59,  39,  91,  93,  92,  96,           // signes
    256, 340, 341, 342,                                             // réservées
}};

/**
 * @brief Donne le code Raylib/GLFW d'une touche.
 * @param key Touche connue.
 * @return Code de la touche (variante gauche des modificateurs), ou kNoKeyCode si inconnue.
 */
[[nodiscard]] constexpr int raylibKeyCode(settings::Key key) noexcept {
    const auto index = static_cast<std::size_t>(key);
    return index < kRaylibKeyCodes.size() ? kRaylibKeyCodes[index] : kNoKeyCode;
}

/**
 * @brief Retrouve la touche correspondant à un code Raylib/GLFW.
 * @param code Code reçu de Raylib, par exemple de GetKeyPressed.
 * @return Touche, modificateurs droits et Entrée du pavé compris, ou absence si le code n'a
 *         pas d'équivalent (pavé numérique, touches multimédia…).
 */
[[nodiscard]] constexpr std::optional<settings::Key> keyFromRaylibCode(int code) noexcept {
    switch (code) {
    case kNoKeyCode:
        return std::nullopt;
    case kKeypadEnterCode:
        return settings::Key::Enter;
    case kRightShiftCode:
        return settings::Key::Shift;
    case kRightControlCode:
        return settings::Key::Control;
    case kRightAltCode:
        return settings::Key::Alt;
    default:
        break;
    }
    for (std::size_t index = 0; index < kRaylibKeyCodes.size(); ++index) {
        if (kRaylibKeyCodes[index] == code) {
            return static_cast<settings::Key>(index);
        }
    }
    return std::nullopt;
}

/** @brief État du clavier d'une image, indexé par settings::Key. */
struct KeyboardSample {
    /** @brief Touches dont l'appui commence à cette image. */
    std::bitset<settings::kKeyCount> pressed;
    /** @brief Touches maintenues dont la répétition automatique se déclenche à cette image. */
    std::bitset<settings::kKeyCount> repeated;
    /** @brief Vrai si Ctrl (gauche ou droit) est maintenu. */
    bool control{};
    /** @brief Vrai si Maj (gauche ou droite) est maintenue. */
    bool shift{};
    /** @brief Vrai si Échap commence à être appuyée (touche fixe, non réaffectable). */
    bool escape{};
};

/**
 * @brief Indique si une action réaffectable accepte la répétition automatique du clavier.
 * @param action Action examinée.
 * @return Vrai pour accélérer et ralentir : maintenir la touche fait varier la consigne.
 */
[[nodiscard]] bool actionRepeats(settings::Action action) noexcept;

/**
 * @brief Calcule les actions déclenchées par l'état du clavier d'une image.
 *
 * Une combinaison se déclenche si sa touche commence à être appuyée (ou se répète pour les
 * actions qui l'acceptent) et si l'état de Ctrl est exactement celui de la combinaison ;
 * Maj est ignorée, car elle module la rotation sans changer la commande.
 * @param bindings Affectations courantes.
 * @param sample État du clavier de l'image.
 * @return Indicateur par action, indexé par la valeur de settings::Action.
 */
[[nodiscard]] std::array<bool, settings::kActionCount>
triggeredActions(const settings::KeyBindings &bindings, const KeyboardSample &sample) noexcept;

/**
 * @brief Remplit les commandes clavier d'un échantillon brut selon les affectations.
 *
 * Écrit les commandes ponctuelles (rotation, suppression, recentrage, conduite, copier,
 * coller), Échap (cancel) et le modificateur fin (Maj) ; ne touche ni au pointeur ni aux
 * boutons de la souris.
 * @param bindings Affectations courantes.
 * @param sample État du clavier de l'image.
 * @param raw Échantillon complété sur place.
 * @return Aucun (void).
 */
void applyKeyboard(const settings::KeyBindings &bindings, const KeyboardSample &sample,
                   RawInput &raw) noexcept;

} // namespace tinytracks::platform
