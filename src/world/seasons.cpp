/**
 * @file seasons.cpp
 * @brief Implémente le cycle des saisons et le lien entre saison et neige de la météo.
 */
#include "world/seasons.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

/** @brief Noms stables des saisons, dans l'ordre de Season. */
constexpr std::array<std::string_view, tinytracks::world::kSeasonCount> kSeasonNames{
    "spring", "summer", "autumn", "winter"};

/** @brief Part de neige des intempéries par saison, dans l'ordre de Season. */
constexpr std::array<double, tinytracks::world::kSeasonCount> kSnowShares{0.15, 0.0, 0.2, 0.85};

} // namespace

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/**
 * @brief Ramène une position de l'année dans [0, kSeasonCount).
 * @param position Position en saisons (0 = début du printemps, 1 = début de l'été...).
 * @return Position équivalente bornée ; une valeur non finie donne kStartSeasonPosition.
 */
double wrapSeasonPosition(double position) noexcept {
    if (!std::isfinite(position)) {
        return kStartSeasonPosition;
    }
    constexpr auto kYear = static_cast<double>(kSeasonCount);
    position = std::fmod(position, kYear);
    if (position < 0.0) {
        position += kYear;
    }
    // fmod d'une valeur infime négative peut rendre exactement kYear après l'addition.
    return position >= kYear ? 0.0 : position;
}

/**
 * @brief Donne la saison d'une position de l'année.
 * @param position Position en saisons, ramenée dans l'année.
 * @return Saison commencée à cette position.
 */
Season seasonAt(double position) noexcept {
    const auto index = static_cast<std::size_t>(std::floor(wrapSeasonPosition(position)));
    return static_cast<Season>(std::min(index, kSeasonCount - 1));
}

/**
 * @brief Donne le nom stable d'une saison.
 * @param season Saison connue.
 * @return spring, summer, autumn ou winter ; spring pour une valeur hors énumération.
 */
std::string_view seasonName(Season season) noexcept {
    const auto index = static_cast<std::size_t>(season);
    return kSeasonNames[index < kSeasonCount ? index : 0];
}

/**
 * @brief Donne la part des épisodes de neige parmi les intempéries de la météo automatique.
 * @param season Saison courante.
 * @return De 0 (été : jamais de neige) à 0,85 (hiver : surtout de la neige).
 */
double seasonSnowShare(Season season) noexcept {
    const auto index = static_cast<std::size_t>(season);
    return kSnowShares[index < kSeasonCount ? index : 0];
}

/**
 * @brief Fait avancer l'année.
 * @param days Journées du jeu écoulées (0 quand l'heure est figée) ; ignorées si figée.
 * @param seconds Temps réel écoulé, en secondes, pour rejoindre une saison figée.
 * @param frozen Saison figée par le joueur, ou absence en mode automatique.
 * @return Aucun (void).
 */
void SeasonClock::update(double days, double seconds, std::optional<Season> frozen) noexcept {
    if (!frozen) {
        if (std::isfinite(days) && days > 0.0) {
            position_ = wrapSeasonPosition(position_ + days / kSeasonDays);
        }
        return;
    }
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return;
    }
    // Cible : le milieu de la saison figée, rejoint par le plus court chemin autour de l'année.
    constexpr auto kYear = static_cast<double>(kSeasonCount);
    const double target = static_cast<double>(*frozen) + 0.5;
    double delta = wrapSeasonPosition(target - position_);
    if (delta > kYear * 0.5) {
        delta -= kYear;
    }
    const double step = seconds / kSeasonBlendSeconds;
    position_ = std::abs(delta) <= step
                    ? wrapSeasonPosition(target)
                    : wrapSeasonPosition(position_ + std::copysign(step, delta));
}

/**
 * @brief Place l'année à une position, sans transition.
 * @param position Position en saisons, ramenée dans l'année.
 * @return Aucun (void).
 */
void SeasonClock::jumpTo(double position) noexcept {
    position_ = wrapSeasonPosition(position);
}

} // namespace tinytracks::world
