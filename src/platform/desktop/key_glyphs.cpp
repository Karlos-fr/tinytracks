/**
 * @file key_glyphs.cpp
 * @brief Traduit une position de touche en texte gravé selon la disposition active du clavier :
 *        Win32 sous Windows, glyphes QWERTY par défaut ailleurs.
 */
#include "platform/common/key_glyphs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

#ifdef _WIN32
using tinytracks::settings::Key;

/** @brief Position d'une touche à glyphe et son code de balayage PC (jeu 1). */
struct ScanCode {
    /** @brief Touche indépendante du moteur. */
    Key key;
    /** @brief Code de balayage de la position, indépendant de la disposition. */
    unsigned int scanCode;
};

/**
 * @brief Codes de balayage des lettres et signes ; chiffres et touches de fonction gardent leur
 *        glyphe (ils sont gravés tels quels sur toutes les dispositions latines).
 */
constexpr std::array<ScanCode, 37> kScanCodes{{
    {Key::A, 0x1E},
    {Key::B, 0x30},
    {Key::C, 0x2E},
    {Key::D, 0x20},
    {Key::E, 0x12},
    {Key::F, 0x21},
    {Key::G, 0x22},
    {Key::H, 0x23},
    {Key::I, 0x17},
    {Key::J, 0x24},
    {Key::K, 0x25},
    {Key::L, 0x26},
    {Key::M, 0x32},
    {Key::N, 0x31},
    {Key::O, 0x18},
    {Key::P, 0x19},
    {Key::Q, 0x10},
    {Key::R, 0x13},
    {Key::S, 0x1F},
    {Key::T, 0x14},
    {Key::U, 0x16},
    {Key::V, 0x2F},
    {Key::W, 0x11},
    {Key::X, 0x2D},
    {Key::Y, 0x15},
    {Key::Z, 0x2C},
    {Key::Minus, 0x0C},
    {Key::Equal, 0x0D},
    {Key::Comma, 0x33},
    {Key::Period, 0x34},
    {Key::Slash, 0x35},
    {Key::Semicolon, 0x27},
    {Key::Apostrophe, 0x28},
    {Key::LeftBracket, 0x1A},
    {Key::RightBracket, 0x1B},
    {Key::Backslash, 0x2B},
    {Key::Grave, 0x29},
}};

/** @brief Bit de MapVirtualKey signalant une touche morte (accent à combiner). */
constexpr unsigned int kDeadKeyBit{0x80000000U};

/**
 * @brief Indique si un caractère peut être affiché par la police de l'interface.
 * @param codepoint Point de code Unicode du plan multilingue de base.
 * @return Vrai pour l'ASCII visible, le Latin-1 visible et le Latin étendu A.
 */
bool displayable(unsigned int codepoint) noexcept {
    return (codepoint >= 0x21 && codepoint <= 0x7E) || (codepoint >= 0xA1 && codepoint <= 0x17F);
}

/**
 * @brief Encode un point de code du plan de base en UTF-8.
 * @param codepoint Point de code inférieur à 0x800 (vérifié par displayable).
 * @return Texte UTF-8 d'un ou deux octets.
 */
std::string toUtf8(unsigned int codepoint) {
    std::string text;
    if (codepoint < 0x80) {
        text.push_back(static_cast<char>(codepoint));
    } else {
        text.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        text.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return text;
}

/**
 * @brief Lit le caractère produit par une position de touche dans la disposition active.
 * @param key Touche indépendante du moteur.
 * @return Glyphe UTF-8 (lettre en majuscule), ou absence pour garder le glyphe par défaut.
 */
std::optional<std::string> windowsGlyph(Key key) {
    const ScanCode *entry = nullptr;
    for (const auto &candidate : kScanCodes) {
        if (candidate.key == key) {
            entry = &candidate;
            break;
        }
    }
    if (entry == nullptr) {
        return std::nullopt;
    }
    // Disposition du fil appelant, celui de la fenêtre : elle suit le choix de l'utilisateur.
    HKL layout = GetKeyboardLayout(0);
    const UINT virtualKey = MapVirtualKeyExW(entry->scanCode, MAPVK_VSC_TO_VK, layout);
    if (virtualKey == 0) {
        return std::nullopt;
    }
    // Les lettres sont gravées en majuscule : leur code virtuel est la lettre majuscule ASCII.
    if (virtualKey >= 'A' && virtualKey <= 'Z') {
        return toUtf8(virtualKey);
    }
    const UINT character = MapVirtualKeyExW(virtualKey, MAPVK_VK_TO_CHAR, layout) & ~kDeadKeyBit;
    if (!displayable(character)) {
        return std::nullopt;
    }
    return toUtf8(character);
}
#endif

} // namespace

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/**
 * @brief Construit le fournisseur des libellés de touche de la plateforme courante.
 * @param none Aucun paramètre.
 * @return Fournisseur utilisable par settings::chordLabel, vide sans traduction disponible.
 */
settings::KeyGlyphProvider makeKeyGlyphProvider() {
#ifdef _WIN32
    return [](settings::Key key) { return windowsGlyph(key); };
#else
    return {};
#endif
}

} // namespace tinytracks::platform
