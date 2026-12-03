/**
 * @file garland.hpp
 * @brief Déclare les effets de la guirlande lumineuse des décors (P8.A1) : leur cycle, leur nom
 *        stable et la couleur de chaque ampoule à un instant donné, sans dépendance au rendu.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/** @brief Effet d'une guirlande, changé par un clic sur son boîtier. */
enum class GarlandMode : std::uint8_t {
    /** @brief Enchaîne les cinq autres effets, kGarlandAutoSeconds chacun (effet par défaut). */
    Auto,
    /** @brief Arc-en-ciel qui tourne le long de la guirlande. */
    Rainbow,
    /** @brief Chenillard : des points lumineux colorés montent le long de la guirlande. */
    Chase,
    /** @brief Scintillement : chaque ampoule pétille d'une couleur aléatoire. */
    Twinkle,
    /** @brief Respiration : toutes les ampoules d'une même couleur s'allument et s'éteignent. */
    Breathe,
    /** @brief Alternance : rouge et vert, puis or et bleu, qui s'échangent en rythme. */
    Alternate,
};

/** @brief Nombre d'effets de guirlande, Auto compris. */
inline constexpr std::size_t kGarlandModeCount{6};
/** @brief Durée de chaque effet dans le mode automatique, en secondes. */
inline constexpr double kGarlandAutoSeconds{6.0};

/** @brief Couleur et intensité d'une ampoule pour une image. */
struct BulbColor {
    /** @brief Composante rouge, de 0 à 1. */
    double red{};
    /** @brief Composante verte, de 0 à 1. */
    double green{};
    /** @brief Composante bleue, de 0 à 1. */
    double blue{};
    /** @brief Intensité lumineuse, de 0 (éteinte) à 1 (pleine lumière). */
    double intensity{};
};

/**
 * @brief Donne l'effet suivant dans l'ordre du boîtier, en revenant à Auto après Alternate.
 * @param mode Effet courant.
 * @return Effet suivant.
 */
[[nodiscard]] GarlandMode nextGarlandMode(GarlandMode mode) noexcept;

/**
 * @brief Donne le nom stable d'un effet, utilisé par le fichier de circuit.
 * @param mode Effet connu.
 * @return Nom ASCII en snake_case (auto, rainbow, chase, twinkle, breathe, alternate).
 */
[[nodiscard]] std::string_view garlandModeName(GarlandMode mode) noexcept;

/**
 * @brief Décode un nom stable d'effet.
 * @param name Nom lu dans un fichier.
 * @return Effet, ou absence pour un nom inconnu.
 */
[[nodiscard]] std::optional<GarlandMode> parseGarlandMode(std::string_view name) noexcept;

/**
 * @brief Donne la clé de traduction du nom d'un effet, affiché quand le joueur le choisit.
 * @param mode Effet connu.
 * @return Clé « ui.garland.<nom> ».
 */
[[nodiscard]] std::string_view garlandModeLabelKey(GarlandMode mode) noexcept;

/**
 * @brief Calcule la couleur d'une ampoule de guirlande.
 *
 * Fonction pure et déterministe : même effet, ampoule, temps et graine, même couleur. La graine
 * décale le temps de chaque décor, pour que deux sapins voisins ne clignotent pas à l'unisson.
 * @param mode Effet de la guirlande.
 * @param bulb Rang de l'ampoule, du bas vers le haut de la guirlande.
 * @param count Nombre d'ampoules de la guirlande, au moins 1.
 * @param seconds Temps d'animation, en secondes, fini et positif.
 * @param seed Graine propre au décor (son identifiant d'instance, par exemple).
 * @return Couleur RVB saturée et intensité de l'ampoule.
 */
[[nodiscard]] BulbColor garlandColor(GarlandMode mode, std::size_t bulb, std::size_t count,
                                     double seconds, std::uint64_t seed) noexcept;

/**
 * @brief Donne l'effet réellement affiché à un instant : l'effet lui-même, ou celui du moment
 *        pour le mode automatique.
 * @param mode Effet choisi.
 * @param seconds Temps d'animation déjà décalé par la graine, en secondes.
 * @return Effet affiché, jamais Auto.
 */
[[nodiscard]] GarlandMode garlandShownMode(GarlandMode mode, double seconds) noexcept;

} // namespace tinytracks::world
