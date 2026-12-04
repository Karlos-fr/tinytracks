/**
 * @file sky_clock.cpp
 * @brief Implémente l'heure du monde affichée : disposition, texte et teinte de nuit.
 */
#include "ui/sky_clock.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace {

/**
 * @brief Ramène une heure dans [0, 24).
 * @param hours Heure quelconque ; non finie, elle vaut 0.
 * @return Heure normalisée.
 */
double wrapHours(double hours) noexcept {
    if (!std::isfinite(hours)) {
        return 0.0;
    }
    hours = std::fmod(hours, 24.0);
    return hours < 0.0 ? hours + 24.0 : hours;
}

} // namespace

/** @brief Interface du jeu indépendante du moteur. */
namespace tinytracks::ui {

/**
 * @brief Dimensionne l'étiquette en bas à gauche.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
SkyClockLayout makeSkyClockLayout(core::Viewport viewport) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 240.0 || viewport.height < 160.0) {
        return {};
    }
    // Échelle de l'interface selon la hauteur, comme la barre et le compteur ; l'étiquette,
    // étroite, n'a pas besoin de leur réduction en largeur.
    const double scale = theme::heightScale(viewport.height);
    SkyClockLayout layout{};
    layout.visible = true;
    layout.scale = scale;
    const double margin = (theme::kMargin + 6.0) * scale;
    const double height = kSkyClockHeight * scale;
    layout.panel = {margin, viewport.height - margin - height, kSkyClockWidth * scale, height};
    return layout;
}

/**
 * @brief Écrit une heure « HH:MM ».
 * @param hours Heure du monde.
 * @return Texte de cinq caractères.
 */
std::string formatClock(double hours) {
    const auto minutes = static_cast<int>(std::floor(wrapHours(hours) * 60.0 + 1e-9));
    const int stepped = minutes / kSkyClockMinuteStep * kSkyClockMinuteStep;
    std::array<char, 8> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%02d:%02d", (stepped / 60) % 24, stepped % 60);
    return std::string(buffer.data());
}

/**
 * @brief Compose la vue de l'étiquette pour une heure du monde.
 * @param hours Heure du monde.
 * @param frozen Vrai si l'heure est figée par une ambiance fixe.
 * @param viewport Dimensions de la surface affichée.
 * @return Vue complète de l'étiquette.
 */
SkyClockView makeSkyClockView(double hours, bool frozen, core::Viewport viewport) {
    SkyClockView view;
    view.layout = makeSkyClockLayout(viewport);
    view.hours = wrapHours(hours);
    view.night = view.hours >= 20.0 || view.hours < 6.0;
    view.frozen = frozen;
    view.text = formatClock(view.hours);
    return view;
}

/**
 * @brief Donne la clé de traduction du nom d'une saison affiché près de l'heure (N4.3).
 * @param season Saison, de 0 (printemps) à 3 (hiver) ; bornée à l'hiver au-delà.
 * @return Clé « ui.options.season.<nom> », partagée avec la liste du menu Options.
 */
std::string_view skyClockSeasonKey(std::size_t season) noexcept {
    constexpr std::array<std::string_view, 4> kKeys{
        "ui.options.season.spring", "ui.options.season.summer", "ui.options.season.autumn",
        "ui.options.season.winter"};
    return kKeys[std::min(season, kKeys.size() - 1)];
}

} // namespace tinytracks::ui
