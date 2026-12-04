/**
 * @file weather.hpp
 * @brief Déclare la météo du monde (P8.B4) : beau temps, pluie ou neige, choisis par le joueur
 *        ou en épisodes automatiques à graine fixe, avec leurs fondus, la neige tenue sur le dessus
 *        des objets, le sol mouillé qui sèche et le vent qui pousse pluie et flocons. Sans
 *        dépendance au rendu.
 */
#pragma once

#include <cstdint>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/** @brief Temps qu'il fait. */
enum class WeatherKind : std::uint8_t {
    /** @brief Beau temps. */
    Clear,
    /** @brief Pluie. */
    Rain,
    /** @brief Neige. */
    Snow,
};

/** @brief Pilotage de la météo, choisi dans les réglages. */
enum class WeatherMode : std::uint8_t {
    /** @brief Épisodes automatiques de pluie et de neige entre des éclaircies (par défaut). */
    Automatic,
    /** @brief Toujours beau temps. */
    Clear,
    /** @brief Pluie continue. */
    Rain,
    /** @brief Neige continue. */
    Snow,
};

/** @brief Durée du fondu d'un temps à l'autre, en secondes. */
inline constexpr double kWeatherFadeSeconds{8.0};
/** @brief Durée pour que la neige recouvre complètement le dessus des objets, en secondes. */
inline constexpr double kSnowCoverSeconds{60.0};
/**
 * @brief Durée de la fonte complète de la neige tenue sur le dessus des objets, en secondes, par
 *        temps sec ; la pluie la fait fondre jusqu'à trois fois plus vite.
 */
inline constexpr double kSnowMeltSeconds{120.0};
/** @brief Durée pour que le sol mouillé sèche, en secondes. */
inline constexpr double kWetDrySeconds{90.0};

/** @brief Vent léger par beau temps, en unités par seconde. */
inline constexpr double kCalmWind{0.8};
/** @brief Vent ajouté par une pluie pleine, en unités par seconde. */
inline constexpr double kRainWind{4.5};
/** @brief Vent ajouté par une neige pleine, en unités par seconde. */
inline constexpr double kSnowWind{2.0};

/** @brief État de la météo pour une image. */
struct WeatherState {
    /** @brief Intensité de la pluie qui tombe, de 0 à 1. */
    double rain{};
    /** @brief Intensité de la neige qui tombe, de 0 à 1. */
    double snow{};
    /** @brief Neige tenue sur le dessus des objets, de 0 à 1. */
    double snowCover{};
    /** @brief Sol mouillé, de 0 à 1. */
    double wetness{};
    /** @brief Vent selon X (au sol), en unités par seconde. */
    double windX{};
    /** @brief Vent selon Z (au sol), en unités par seconde. */
    double windZ{};
};

/** @brief Fait évoluer la météo du monde. */
class WeatherController {
public:
    /**
     * @brief Choisit le pilotage ; en mode manuel, le temps change aussitôt (avec un fondu).
     *
     * Passer en mode automatique force le beau temps et tire une éclaircie de 120 à 240 s avant
     * le premier épisode. Choisir le mode déjà actif ne change rien.
     * @param mode Pilotage voulu.
     * @return Aucun (void).
     */
    void setMode(WeatherMode mode) noexcept;

    /**
     * @brief Règle la part de neige des intempéries automatiques (N4.3, selon la saison).
     * @param share Part de 0 (jamais de neige) à 1 (toujours) ; bornée, ignorée si non finie.
     *        L'épisode en cours n'est pas modifié, seul le tirage du suivant en dépend.
     * @return Aucun (void).
     */
    void setSnowShare(double share) noexcept;

    /**
     * @brief Fait avancer la météo : épisodes automatiques, fondus, vent (direction qui oscille,
     *        force qui suit l'averse, rafales), neige tenue sur le dessus des objets, séchage.
     * @param seconds Durée écoulée, en secondes ; négative ou non finie : rien ne change.
     * @return Aucun (void).
     */
    void update(double seconds) noexcept;

    /**
     * @brief Donne le temps visé (celui vers lequel le fondu progresse).
     * @param none Aucun paramètre.
     * @return Temps visé.
     */
    [[nodiscard]] WeatherKind current() const noexcept {
        return kind_;
    }

    /**
     * @brief Donne l'état de la météo.
     * @param none Aucun paramètre.
     * @return Intensités, neige tenue sur le dessus des objets, sol mouillé et vent.
     */
    [[nodiscard]] const WeatherState &state() const noexcept {
        return state_;
    }

    /**
     * @brief Donne le temps restant avant le prochain changement automatique.
     * @param none Aucun paramètre.
     * @return Secondes restantes de l'épisode en mode automatique, zéro sinon.
     */
    [[nodiscard]] double remaining() const noexcept {
        return mode_ == WeatherMode::Automatic ? remaining_ : 0.0;
    }

private:
    /**
     * @brief Tire un réel pseudo-aléatoire dans [0, 1) (xorshift64, graine fixe).
     * @param none Aucun paramètre.
     * @return Réel tiré.
     */
    double random() noexcept;

    /**
     * @brief Commence l'épisode automatique suivant : éclaircie après une averse, sinon pluie
     *        ou neige selon la part de neige ; durées tirées entre des bornes.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void nextEpisode() noexcept;

    /** @brief Pilotage choisi. */
    WeatherMode mode_{WeatherMode::Automatic};
    /** @brief Temps visé. */
    WeatherKind kind_{WeatherKind::Clear};
    /** @brief Durée restante de l'épisode automatique, en secondes. */
    double remaining_{150.0};
    /** @brief État courant. */
    WeatherState state_{};
    /** @brief État du générateur pseudo-aléatoire. */
    std::uint64_t seed_{0xC0FFEE1234567ULL};
    /** @brief Part de neige des intempéries automatiques, de 0 à 1 (moitié avant N4.3). */
    double snowShare_{0.5};
    /** @brief Temps écoulé depuis le début, en secondes : fait tourner et souffler le vent. */
    double clock_{};
    /** @brief Direction dominante du vent, en radians depuis +X vers +Z. */
    double windHeading_{0.6};
};

} // namespace tinytracks::world
