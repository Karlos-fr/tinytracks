/**
 * @file vehicle_lights.hpp
 * @brief Déclare les lumières de nuit (P8.B2) : phares et feux arrière du train et des voitures,
 *        feux stop au freinage, lanternes des lampadaires ; les phares et les lanternes éclairent
 *        réellement la scène (projecteurs et lumières ponctuelles). Sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/orientation.hpp"
#include "rendering/toy_look.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Couleur des phares, blanc chaud. */
inline constexpr std::array<std::uint8_t, 3> kHeadlightColor{255, 240, 200};
/** @brief Couleur des feux arrière et des feux stop. */
inline constexpr std::array<std::uint8_t, 3> kTaillightColor{255, 40, 30};
/** @brief Couleur des lanternes des lampadaires, orangé doux. */
inline constexpr std::array<std::uint8_t, 3> kLampColor{255, 206, 130};

/** @brief Ampoule à dessiner, et la lumière qu'elle projette éventuellement sur la scène. */
struct NightLight {
    /** @brief Centre de l'ampoule, en unités du monde. */
    core::Vec3 position{};
    /** @brief Couleur pleine de la lumière. */
    std::array<std::uint8_t, 3> color{};
    /** @brief Rayon de l'ampoule, en unités du monde. */
    float radius{};
    /** @brief Intensité de la lumière allumée, de 0 à 1. */
    float level{1.0F};
    /** @brief Vrai pour une lumière allumée seulement au crépuscule et la nuit. */
    bool nightOnly{true};
    /** @brief Vrai si l'ampoule éclaire la scène (phares, lanternes). */
    bool casts{};
    /** @brief Source de la lumière projetée (milieu d'une paire de phares). */
    core::Vec3 castFrom{};
    /** @brief Point visé par un projecteur ; égal à castFrom pour une lumière ponctuelle. */
    core::Vec3 aim{};
    /** @brief Portée de la lumière projetée, en unités. */
    float range{};
    /** @brief Cosinus du demi-angle du faisceau ; inférieur à -1 pour une lumière ponctuelle. */
    float coneCos{-2.0F};
    /** @brief Intensité de la lumière projetée, multipliée à sa couleur. */
    float intensity{};
};

/**
 * @brief Boîte englobante locale d'une caisse, en unités du modèle : X vers la droite, Y vers le
 *        haut, avant vers -Z ; elle place les feux sur la carrosserie.
 */
struct BodyBox {
    /** @brief Flanc gauche (abscisse minimale). */
    float minX{};
    /** @brief Flanc droit (abscisse maximale). */
    float maxX{};
    /** @brief Bas de caisse (hauteur minimale). */
    float minY{};
    /** @brief Toit (hauteur maximale). */
    float maxY{};
    /** @brief Face avant (ordonnée minimale), où sont les phares. */
    float minZ{};
    /** @brief Face arrière (ordonnée maximale), où sont les feux rouges. */
    float maxZ{};
};

/** @brief Caisse du train positionnée, pour placer ses feux. */
struct VehicleBody {
    /** @brief Origine monde du modèle. */
    core::Vec3 position{};
    /** @brief Cap en radians, horaire vu de dessus depuis -Z. */
    double yaw{};
    /** @brief Boîte locale de la caisse. */
    BodyBox box{};
    /** @brief Vrai pour la locomotive. */
    bool locomotive{};
    /**
     * @brief Phare unique d'une locomotive, en coordonnées locales du modèle (X droite, Y haut,
     *        avant vers -Z) ; absent : paire de phares placée d'après la boîte (diesel).
     */
    std::optional<core::Vec3> headlamp{};
    /**
     * @brief Porte du foyer d'une locomotive à vapeur, en coordonnées locales du modèle ; sa
     *        lueur orangée éclaire doucement la cabine la nuit (N2.4).
     */
    std::optional<core::Vec3> firebox{};
    /** @brief Éclat du foyer de 0 à 1, qui vacille (fireboxFlicker). */
    float fireLevel{1.0F};
    /**
     * @brief Convoi de la caisse (N3.5) : les caisses consécutives d'un même numéro forment un
     *        train, dont la dernière porte les feux rouges s'il compte une locomotive.
     */
    std::uint32_t convoy{};
    /**
     * @brief Vrai pour une caisse déraillée (N3.6) : ses feux suivent tilt, cap, tangage et
     *        dévers compris ; elle n'a pas de feux rouges.
     */
    bool derailed{};
    /** @brief Orientation complète d'une caisse déraillée ; ignorée sur la voie. */
    core::Orientation tilt{};
};

/** @brief Couleur de la lueur du foyer, orangé chaud. */
inline constexpr std::array<std::uint8_t, 3> kFireboxColor{255, 122, 40};

/**
 * @brief Donne l'éclat vacillant du foyer de la vapeur à un instant.
 * @param seconds Temps d'animation, en secondes ; non fini : éclat moyen.
 * @return Éclat entre 0,6 et 1.
 */
[[nodiscard]] float fireboxFlicker(double seconds) noexcept;

/** @brief Voiture positionnée, pour placer ses feux. */
struct CarLamps {
    /** @brief Centre monde de la voiture, au niveau des roues. */
    core::Vec3 position;
    /** @brief Cap en radians, horaire vu de dessus depuis -Z. */
    double yaw{};
    /** @brief Longueur hors tout, en unités. */
    double length{};
    /** @brief Vrai pour un véhicule haut (bus) : feux plus hauts. */
    bool tall{};
    /** @brief Vrai si la voiture freine ou attend à l'arrêt : feux stop allumés, même de jour. */
    bool braking{};
    /** @brief Clignotant allumé à cette image : -1 à gauche, +1 à droite, 0 éteint. */
    int indicator{};
};

/** @brief Couleur des clignotants, orange. */
inline constexpr std::array<std::uint8_t, 3> kIndicatorColor{255, 150, 20};
/** @brief Période du clignotant, en secondes (allumé la moitié du temps). */
inline constexpr double kIndicatorPeriod{0.8};

/**
 * @brief Indique si un clignotant est allumé à un instant donné.
 * @param seconds Temps d'animation, en secondes ; non fini : éteint.
 * @return Vrai pendant la première moitié de chaque période.
 */
[[nodiscard]] bool indicatorPhase(double seconds) noexcept;

/**
 * @brief Place les feux des trains : deux phares blancs à l'avant de chaque locomotive (ou son
 *        phare unique, pour la vapeur), qui éclairent la voie devant elle, deux feux rouges à
 *        l'arrière de la dernière caisse de chaque convoi qui compte une locomotive (N3.5 : des
 *        wagons garés restent éteints), et la lueur du foyer de la vapeur.
 * @param bodies Caisses des convois, convoi après convoi, chacun dans son ordre.
 * @return Lumières du train ; vide sans caisse.
 */
[[nodiscard]] std::vector<NightLight> trainLights(std::span<const VehicleBody> bodies);

/**
 * @brief Place les feux des voitures : deux phares qui éclairent la route devant elles, deux
 *        feux arrière, plus vifs et visibles de jour au freinage, et les clignotants allumés
 *        (orange, à l'avant et à l'arrière du côté du virage, visibles de jour).
 * @param cars Voitures positionnées.
 * @return Lumières des voitures.
 */
[[nodiscard]] std::vector<NightLight> carLights(std::span<const CarLamps> cars);

/**
 * @brief Construit une source de lumière invisible (ampoule dessinée ailleurs : feu tricolore,
 *        feu clignotant, guirlande) qui éclaire ce qui l'entoure, la nuit.
 * @param position Position de la source, en unités du monde.
 * @param color Couleur de la lumière.
 * @param range Portée, en unités.
 * @param intensity Intensité.
 * @return Lumière de nuit ponctuelle de rayon nul.
 */
[[nodiscard]] NightLight glowSource(core::Vec3 position, std::array<std::uint8_t, 3> color,
                                    float range, float intensity);

/**
 * @brief Construit la lumière d'une lanterne de lampadaire, ponctuelle, qui éclaire le sol et
 *        les objets autour d'elle.
 * @param lantern Centre de la lanterne, en unités du monde.
 * @return Lumière de nuit.
 */
[[nodiscard]] NightLight lampLight(core::Vec3 lantern);

/**
 * @brief Donne l'intensité affichée d'une lumière selon l'heure : une lumière de nuit s'allume
 *        progressivement au crépuscule ; un feu stop reste allumé de jour.
 * @param light Lumière.
 * @param nightGlow Part de nuit de l'ambiance, de 0 (jour) à 1 (nuit).
 * @return Intensité de 0 (éteinte) à 1.
 */
[[nodiscard]] float nightLightLevel(const NightLight &light, float nightGlow) noexcept;

/**
 * @brief Choisit les lumières qui éclairent la scène pour l'image : celles qui projettent une
 *        lumière et sont allumées, les plus proches du point regardé d'abord, au plus max. Une
 *        lumière visible de jour (feu stop, clignotant) n'éclaire la scène que la nuit.
 * @param lights Ampoules de l'image.
 * @param nightGlow Part de nuit de l'ambiance.
 * @param focus Point regardé par la caméra.
 * @param max Nombre maximal de lumières retenues.
 * @return Lumières locales, couleur déjà multipliée par l'intensité et l'allumage.
 */
[[nodiscard]] std::vector<LocalLight> localLightsFor(std::span<const NightLight> lights,
                                                     float nightGlow, core::Vec3 focus,
                                                     std::size_t max);

/**
 * @brief Comme trainLights, mais ajoute les feux à une liste réutilisée (N1.1).
 * @param bodies Caisses des convois, convoi après convoi, chacun dans son ordre.
 * @param lights Liste complétée ; son contenu existant est conservé.
 * @return Aucun (void).
 */
void appendTrainLights(std::span<const VehicleBody> bodies, std::vector<NightLight> &lights);

/**
 * @brief Comme carLights, mais ajoute les feux à une liste réutilisée (N1.1).
 * @param cars Voitures positionnées.
 * @param lights Liste complétée ; son contenu existant est conservé.
 * @return Aucun (void).
 */
void appendCarLights(std::span<const CarLamps> cars, std::vector<NightLight> &lights);

/**
 * @brief Comme localLightsFor, mais dans des listes réutilisées d'une image à l'autre (N1.1).
 * @param lights Ampoules de l'image.
 * @param nightGlow Part de nuit de l'ambiance.
 * @param focus Point regardé par la caméra.
 * @param max Nombre maximal de lumières retenues.
 * @param found Liste de travail du classement par distance, vidée d'abord.
 * @param result Lumières locales retenues, vidée d'abord ; même contenu que localLightsFor.
 * @return Aucun (void).
 */
void localLightsInto(std::span<const NightLight> lights, float nightGlow, core::Vec3 focus,
                     std::size_t max, std::vector<std::pair<double, LocalLight>> &found,
                     std::vector<LocalLight> &result);

} // namespace tinytracks::rendering
