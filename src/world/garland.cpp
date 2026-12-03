/**
 * @file garland.cpp
 * @brief Implémente les effets de la guirlande lumineuse : arc-en-ciel, chenillard,
 *        scintillement, respiration, alternance et enchaînement automatique.
 */
#include "world/garland.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

using tinytracks::world::BulbColor;
using tinytracks::world::GarlandMode;

/** @brief Noms stables des effets, dans l'ordre de GarlandMode. */
constexpr std::array<std::string_view, tinytracks::world::kGarlandModeCount> kNames{
    "auto", "rainbow", "chase", "twinkle", "breathe", "alternate"};

/** @brief Clés de traduction des effets, dans l'ordre de GarlandMode. */
constexpr std::array<std::string_view, tinytracks::world::kGarlandModeCount> kLabelKeys{
    "ui.garland.auto",    "ui.garland.rainbow", "ui.garland.chase",
    "ui.garland.twinkle", "ui.garland.breathe", "ui.garland.alternate"};

/**
 * @brief Partie fractionnaire positive d'un réel.
 * @param value Réel fini.
 * @return Valeur dans [0, 1).
 */
double fraction(double value) noexcept {
    return value - std::floor(value);
}

/**
 * @brief Mélange un entier en un autre bien réparti (hachage de type SplitMix64).
 * @param value Entier à mélanger.
 * @return Entier pseudo-aléatoire déterministe.
 */
std::uint64_t mix(std::uint64_t value) noexcept {
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31U);
}

/**
 * @brief Tire un réel déterministe dans [0, 1) à partir de deux entiers.
 * @param first Premier entier (ampoule, par exemple).
 * @param second Second entier (période, graine).
 * @return Réel pseudo-aléatoire.
 */
double unit(std::uint64_t first, std::uint64_t second) noexcept {
    return static_cast<double>(mix(first * 0x100000001B3ULL ^ mix(second)) >> 11U) /
           static_cast<double>(1ULL << 53U);
}

/**
 * @brief Couleur saturée d'une teinte.
 * @param hue Teinte dans [0, 1) : 0 rouge, 1/3 vert, 2/3 bleu.
 * @param intensity Intensité de l'ampoule, de 0 à 1.
 * @return Couleur RVB pleine et intensité.
 */
BulbColor fromHue(double hue, double intensity) noexcept {
    const double h = fraction(hue) * 6.0;
    const double x = 1.0 - std::abs(std::fmod(h, 2.0) - 1.0);
    double red = 0.0;
    double green = 0.0;
    double blue = 0.0;
    switch (static_cast<int>(h)) {
    case 0:
        red = 1.0;
        green = x;
        break;
    case 1:
        red = x;
        green = 1.0;
        break;
    case 2:
        green = 1.0;
        blue = x;
        break;
    case 3:
        green = x;
        blue = 1.0;
        break;
    case 4:
        red = x;
        blue = 1.0;
        break;
    default:
        red = 1.0;
        blue = x;
        break;
    }
    return {red, green, blue, std::clamp(intensity, 0.0, 1.0)};
}

} // namespace

/** @brief Plateau de jeu et données du monde indépendantes du moteur. */
namespace tinytracks::world {

/**
 * @brief Donne l'effet suivant dans l'ordre du boîtier, en revenant à Auto après Alternate.
 * @param mode Effet courant.
 * @return Effet suivant.
 */
GarlandMode nextGarlandMode(GarlandMode mode) noexcept {
    return static_cast<GarlandMode>((static_cast<std::size_t>(mode) + 1) % kGarlandModeCount);
}

/**
 * @brief Donne le nom stable d'un effet.
 * @param mode Effet connu.
 * @return Nom ASCII en snake_case.
 */
std::string_view garlandModeName(GarlandMode mode) noexcept {
    return kNames[static_cast<std::size_t>(mode) % kGarlandModeCount];
}

/**
 * @brief Décode un nom stable d'effet.
 * @param name Nom lu dans un fichier.
 * @return Effet, ou absence pour un nom inconnu.
 */
std::optional<GarlandMode> parseGarlandMode(std::string_view name) noexcept {
    for (std::size_t index = 0; index < kNames.size(); ++index) {
        if (kNames[index] == name) {
            return static_cast<GarlandMode>(index);
        }
    }
    return std::nullopt;
}

/**
 * @brief Donne la clé de traduction du nom d'un effet.
 * @param mode Effet connu.
 * @return Clé « ui.garland.<nom> ».
 */
std::string_view garlandModeLabelKey(GarlandMode mode) noexcept {
    return kLabelKeys[static_cast<std::size_t>(mode) % kGarlandModeCount];
}

/**
 * @brief Donne l'effet réellement affiché à un instant.
 * @param mode Effet choisi.
 * @param seconds Temps d'animation déjà décalé par la graine, en secondes.
 * @return Effet affiché, jamais Auto.
 */
GarlandMode garlandShownMode(GarlandMode mode, double seconds) noexcept {
    if (mode != GarlandMode::Auto) {
        return mode;
    }
    const auto slot =
        static_cast<std::uint64_t>(std::floor(std::max(0.0, seconds) / kGarlandAutoSeconds));
    return static_cast<GarlandMode>(1 + slot % (kGarlandModeCount - 1));
}

/**
 * @brief Calcule la couleur d'une ampoule de guirlande.
 * @param mode Effet de la guirlande.
 * @param bulb Rang de l'ampoule, du bas vers le haut de la guirlande.
 * @param count Nombre d'ampoules de la guirlande, au moins 1.
 * @param seconds Temps d'animation, en secondes, fini et positif.
 * @param seed Graine propre au décor.
 * @return Couleur RVB saturée et intensité de l'ampoule.
 */
BulbColor garlandColor(GarlandMode mode, std::size_t bulb, std::size_t count, double seconds,
                       std::uint64_t seed) noexcept {
    const double total = static_cast<double>(std::max<std::size_t>(count, 1));
    const double position = static_cast<double>(bulb) / total;
    // Décalage propre au décor : jusqu'à une minute, pour désynchroniser les sapins.
    const double time =
        (std::isfinite(seconds) ? std::max(0.0, seconds) : 0.0) + 60.0 * unit(seed, 0x5A17ULL);
    const double tau = 2.0 * std::numbers::pi;
    switch (garlandShownMode(mode, time)) {
    case GarlandMode::Rainbow:
        // Toute la palette sur la guirlande, qui tourne d'un tour toutes les quatre secondes.
        return fromHue(position - time * 0.25, 1.0);
    case GarlandMode::Chase: {
        // Un point sur quatre allumé, qui monte de dix ampoules par seconde ; les autres veillent.
        const auto step = static_cast<std::uint64_t>(std::floor(time * 10.0));
        const bool lit = (static_cast<std::uint64_t>(bulb) + 4U - step % 4U) % 4U == 0U;
        return fromHue(position * 2.0 + time * 0.05, lit ? 1.0 : 0.12);
    }
    case GarlandMode::Twinkle: {
        // Chaque ampoule change de couleur à son rythme et pétille brièvement.
        const double rate = 0.6 + unit(bulb, seed) * 1.2;
        const double local = time * rate + unit(bulb, seed ^ 0xC0FFEEULL);
        const auto period = static_cast<std::uint64_t>(std::floor(local));
        const double glow = std::pow(std::sin(std::numbers::pi * fraction(local)), 3.0);
        return fromHue(unit(bulb ^ (period << 16U), seed), 0.15 + 0.85 * glow);
    }
    case GarlandMode::Breathe: {
        // Une seule couleur qui glisse lentement, respiration de deux secondes et demie.
        const double breath = 0.5 - 0.5 * std::cos(tau * time / 2.5);
        return fromHue(time * 0.04, 0.15 + 0.85 * breath);
    }
    case GarlandMode::Alternate: {
        // Rouge et vert puis or et bleu, échangés deux fois par seconde.
        const auto beat = static_cast<std::uint64_t>(std::floor(time * 2.0));
        const bool odd = ((bulb + beat) % 2U) == 1U;
        const bool festive = (beat / 8U) % 2U == 0U;
        if (festive) {
            return odd ? BulbColor{1.0, 0.08, 0.05, 1.0} : BulbColor{0.05, 1.0, 0.2, 1.0};
        }
        return odd ? BulbColor{1.0, 0.78, 0.2, 1.0} : BulbColor{0.15, 0.35, 1.0, 1.0};
    }
    case GarlandMode::Auto:
        break;
    }
    return fromHue(position, 1.0);
}

} // namespace tinytracks::world
