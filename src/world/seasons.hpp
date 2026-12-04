/**
 * @file seasons.hpp
 * @brief Déclare le cycle des saisons (N4.3) : position dans l'année qui avance avec les
 *        journées du jeu ou rejoint une saison figée, saison courante et part de neige de la
 *        météo, sans dépendance au rendu.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/** @brief Saison du monde, dans l'ordre de l'année. */
enum class Season : std::uint8_t {
    /** @brief Printemps : vert tendre et fleurs. */
    Spring,
    /** @brief Été : feuillage dense et fruits. */
    Summer,
    /** @brief Automne : feuilles orangées qui tombent. */
    Autumn,
    /** @brief Hiver : feuillus nus et neige. */
    Winter,
};

/** @brief Nombre de saisons d'une année. */
inline constexpr std::size_t kSeasonCount{4};
/**
 * @brief Durée d'une saison en journées du jeu : avec la journée moyenne de 10 minutes, une
 *        saison dure 20 minutes et l'année 80 minutes.
 */
inline constexpr double kSeasonDays{2.0};
/**
 * @brief Durée, en secondes réelles, du passage d'une saison à la suivante quand le joueur fige
 *        une saison : la position de l'année la rejoint par le plus court chemin à cette allure.
 */
inline constexpr double kSeasonBlendSeconds{8.0};
/** @brief Position de l'année au lancement du jeu : milieu du printemps. */
inline constexpr double kStartSeasonPosition{0.5};

/**
 * @brief Ramène une position de l'année dans [0, kSeasonCount).
 * @param position Position en saisons (0 = début du printemps, 1 = début de l'été...).
 * @return Position équivalente bornée ; une valeur non finie donne kStartSeasonPosition.
 */
[[nodiscard]] double wrapSeasonPosition(double position) noexcept;

/**
 * @brief Donne la saison d'une position de l'année.
 * @param position Position en saisons, ramenée dans l'année.
 * @return Saison commencée à cette position.
 */
[[nodiscard]] Season seasonAt(double position) noexcept;

/**
 * @brief Donne le nom stable d'une saison.
 * @param season Saison connue.
 * @return spring, summer, autumn ou winter.
 */
[[nodiscard]] std::string_view seasonName(Season season) noexcept;

/**
 * @brief Donne la part des épisodes de neige parmi les intempéries de la météo automatique.
 * @param season Saison courante.
 * @return De 0 (été : jamais de neige) à 0,85 (hiver : surtout de la neige).
 */
[[nodiscard]] double seasonSnowShare(Season season) noexcept;

/**
 * @brief Fait tourner les saisons : avec les journées du jeu en mode automatique, ou vers le
 *        milieu d'une saison figée par le joueur.
 */
class SeasonClock {
public:
    /**
     * @brief Fait avancer l'année.
     * @param days Journées du jeu écoulées (0 quand l'heure est figée) ; ignorées si figée.
     * @param seconds Temps réel écoulé, en secondes, pour rejoindre une saison figée.
     * @param frozen Saison figée par le joueur, ou absence en mode automatique.
     * @return Aucun (void).
     */
    void update(double days, double seconds, std::optional<Season> frozen) noexcept;

    /**
     * @brief Place l'année à une position, sans transition.
     * @param position Position en saisons, ramenée dans l'année.
     * @return Aucun (void).
     */
    void jumpTo(double position) noexcept;

    /**
     * @brief Donne la position de l'année.
     * @param none Aucun paramètre.
     * @return Position dans [0, kSeasonCount), 0 = début du printemps.
     */
    [[nodiscard]] double position() const noexcept {
        return position_;
    }

    /**
     * @brief Donne la saison courante.
     * @param none Aucun paramètre.
     * @return Saison de la position de l'année.
     */
    [[nodiscard]] Season season() const noexcept {
        return seasonAt(position_);
    }

private:
    /** @brief Position de l'année en saisons, dans [0, kSeasonCount). */
    double position_{kStartSeasonPosition};
};

} // namespace tinytracks::world
