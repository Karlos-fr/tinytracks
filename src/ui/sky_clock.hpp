/**
 * @file sky_clock.hpp
 * @brief Déclare l'heure du monde affichée à l'écran (P8.B1) : petite étiquette en bas à gauche,
 *        « HH:MM », avec une pastille de pause quand l'heure est figée ; le soleil et la lune
 *        sont, eux, dans le ciel de la scène. Sans dépendance au rendu.
 */
#pragma once

#include "core/geometry.hpp"
#include "ui/rect.hpp"

#include <cstddef>
#include <string>
#include <string_view>

/** @brief Interface du jeu indépendante du moteur. */
namespace tinytracks::ui {

/** @brief Largeur de l'étiquette à l'échelle 1, en pixels logiques. */
inline constexpr double kSkyClockWidth{92.0};
/** @brief Hauteur de l'étiquette à l'échelle 1, en pixels logiques. */
inline constexpr double kSkyClockHeight{38.0};
/** @brief Pas d'affichage des minutes, pour que les chiffres ne défilent pas trop vite. */
inline constexpr int kSkyClockMinuteStep{10};

/** @brief Disposition de l'étiquette, recalculée selon le viewport. */
struct SkyClockLayout {
    /** @brief Faux si la surface est trop petite pour afficher l'étiquette. */
    bool visible{};
    /** @brief Facteur d'échelle de l'interface. */
    double scale{1.0};
    /** @brief Cadre arrondi de l'étiquette. */
    Rect panel{};
};

/** @brief Vue en lecture seule de l'étiquette pour une image. */
struct SkyClockView {
    /** @brief Disposition de l'image. */
    SkyClockLayout layout{};
    /** @brief Heure du monde affichée, dans [0, 24). */
    double hours{};
    /** @brief Vrai la nuit (de 20 h à 6 h) : teinte bleu nuit de l'étiquette. */
    bool night{};
    /** @brief Vrai si l'heure est figée par une ambiance fixe (pastille de pause). */
    bool frozen{};
    /** @brief Heure affichée « HH:MM », minutes par pas de kSkyClockMinuteStep. */
    std::string text;
    /** @brief Saison du monde (N4.3), de 0 (printemps) à 3 (hiver) : couleur de sa pastille. */
    std::size_t season{};
    /** @brief Clé de traduction du nom de la saison, affiché discrètement près de l'heure. */
    std::string_view seasonKey;
};

/**
 * @brief Dimensionne l'étiquette en bas à gauche, à l'échelle de l'interface.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
[[nodiscard]] SkyClockLayout makeSkyClockLayout(core::Viewport viewport) noexcept;

/**
 * @brief Écrit une heure « HH:MM », minutes arrondies au pas inférieur de kSkyClockMinuteStep.
 * @param hours Heure du monde ; ramenée dans [0, 24), une valeur non finie donne « 00:00 ».
 * @return Texte de cinq caractères.
 */
[[nodiscard]] std::string formatClock(double hours);

/**
 * @brief Compose la vue de l'étiquette pour une heure du monde.
 * @param hours Heure du monde.
 * @param frozen Vrai si l'heure est figée par une ambiance fixe.
 * @param viewport Dimensions de la surface affichée.
 * @return Vue complète de l'étiquette.
 */
[[nodiscard]] SkyClockView makeSkyClockView(double hours, bool frozen, core::Viewport viewport);

/**
 * @brief Donne la clé de traduction du nom d'une saison affiché près de l'heure (N4.3).
 * @param season Saison, de 0 (printemps) à 3 (hiver) ; bornée à l'hiver au-delà.
 * @return Clé « ui.options.season.<nom> », partagée avec la liste du menu Options.
 */
[[nodiscard]] std::string_view skyClockSeasonKey(std::size_t season) noexcept;

} // namespace tinytracks::ui
