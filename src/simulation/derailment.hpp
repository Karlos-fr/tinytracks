/**
 * @file derailment.hpp
 * @brief Déclare le déraillement (N3.6) : véhicules sortis de la voie, mouvement physique
 *        simplifié et déterministe (saut, rotation, rebonds, glissade, chute sur le flanc) et
 *        impacts au sol qui nourrissent les effets. Logique pure, sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "core/orientation.hpp"
#include "core/vehicle_instance.hpp"
#include "simulation/train.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Pesanteur des véhicules déraillés, en unités par seconde carrée : bien moins que la
 *        pesanteur réelle à l'échelle (153 u/s²), pour que le saut se lise à l'écran.
 */
inline constexpr double kWreckGravity = 30.0;
/**
 * @brief Vitesse au-delà de laquelle un convoi qui arrive au bout d'une voie déraille au lieu de
 *        s'arrêter net, en unités par seconde : seuls les deux derniers crans (7 et 8) sont une
 *        vitesse élevée ; jusqu'à six crans, le convoi s'arrête au bout comme avant.
 */
inline constexpr double kTrackEndDerailSpeed = 6.0;
/** @brief Hauteur du sol sous les véhicules déraillés : le plateau, en unités. */
inline constexpr double kWreckFloor = 0.0;
/** @brief Marge entre un véhicule déraillé et le bord du plateau, en unités. */
inline constexpr double kWreckBoardMargin = 0.6;
/** @brief Durée de la vapeur qui s'échappe d'une locomotive à vapeur déraillée, en secondes. */
inline constexpr double kWreckSteamSeconds = 6.0;

/**
 * @brief Véhicule déraillé : corps rigide hors de la voie, avec ses pièces dans son propre
 *        repère. Une vapeur donne deux corps (la locomotive et son tender, qui se décrochent),
 *        de même identifiant.
 */
struct Wreck {
    /** @brief Identifiant du véhicule, gardé pour le remettre sur la voie. */
    core::InstanceId id;
    /** @brief Type du véhicule. */
    VehicleKind kind{VehicleKind::ContainerWagon};
    /** @brief Vrai pour le tender d'une vapeur, corps distinct de sa locomotive. */
    bool tender{};
    /** @brief Origine monde du modèle de la caisse (au niveau du dessous des roues moins 0,1). */
    core::Vec3 position;
    /** @brief Vitesse de l'origine, en unités par seconde. */
    core::Vec3 velocity;
    /** @brief Cap, tangage et dévers de la caisse. */
    core::Orientation orientation;
    /** @brief Vitesse de rotation du cap, en radians par seconde. */
    double yawRate{};
    /** @brief Vitesse de rotation du tangage, en radians par seconde. */
    double pitchRate{};
    /** @brief Vitesse de rotation du dévers, en radians par seconde. */
    double bankRate{};
    /** @brief Demi-longueur de la boîte de collision, en unités. */
    double halfLength{};
    /** @brief Demi-largeur de la boîte de collision, en unités. */
    double halfWidth{};
    /** @brief Haut de la boîte au-dessus de l'origine, en unités. */
    double height{};
    /** @brief Temps restant de vapeur qui s'échappe (vapeur seulement), en secondes. */
    double steam{};
    /** @brief Temps passé immobile au sol, en secondes : au-delà d'une demi-seconde, reposé. */
    double still{};
    /** @brief Vrai si la caisse touchait le sol au dernier pas. */
    bool grounded{};
    /** @brief Vrai quand la caisse est au repos : elle n'est plus simulée. */
    bool settled{};
    /** @brief Pièces du véhicule dans le repère de la caisse (origine, avant vers -Z). */
    std::vector<core::VehicleInstance> local;
};

/** @brief Élan donné à un véhicule qui déraille. */
struct DerailKick {
    /** @brief Composante X de la direction horizontale de l'élan, unitaire avec forwardZ. */
    double forwardX{};
    /** @brief Composante Z de la direction horizontale de l'élan. */
    double forwardZ{-1.0};
    /** @brief Vitesse le long de cette direction, en unités par seconde, positive ou nulle. */
    double speed{};
    /** @brief Violence du choc, de 0 (simple chute) à 1,5 (vitesse maximale et au-delà). */
    double violence{};
    /** @brief Côté de l'écart latéral : +1 vers la droite de l'élan, -1 vers la gauche. */
    double side{1.0};
    /** @brief Rang du véhicule depuis le point de choc : plus loin, il est secoué moins fort. */
    std::size_t rank{};
};

/** @brief Choc d'un véhicule déraillé sur le sol, pour la poussière et les étincelles. */
struct WreckImpact {
    /** @brief Point de contact le plus bas, en unités du monde. */
    core::Vec3 point;
    /** @brief Vitesse verticale au moment du choc, en unités par seconde. */
    double strength{};
    /** @brief Vrai pour une locomotive à vapeur (bouffées de vapeur). */
    bool steam{};
};

/**
 * @brief Calcule la violence d'un choc d'après une vitesse.
 * @param speed Vitesse du choc, en unités par seconde ; non finie : nulle.
 * @return Violence de 0 à 1,5, proportionnelle à la vitesse (1 à kTrainMaxSpeed).
 */
[[nodiscard]] double crashViolence(double speed) noexcept;

/**
 * @brief Fait dérailler un véhicule (ou une moitié de vapeur) à partir de sa caisse sur la voie.
 * @param id Identifiant du véhicule.
 * @param kind Type du véhicule.
 * @param tender Vrai pour le tender d'une vapeur, faux pour sa locomotive ou un autre véhicule.
 * @param body Pièce de la caisse à sa dernière pose sur la voie (position, cap, tangage).
 * @param kick Élan reçu, d'après la vitesse et l'angle du choc.
 * @return Véhicule déraillé, lancé.
 */
[[nodiscard]] Wreck makeWreck(core::InstanceId id, VehicleKind kind, bool tender,
                              const core::VehicleInstance &body, const DerailKick &kick);

/**
 * @brief Recrée un véhicule déraillé immobile à une pose donnée, par exemple à la relecture d'un
 *        fichier (N3.7) : il retombe ou se recouche s'il n'est pas déjà au repos.
 * @param id Identifiant du véhicule.
 * @param kind Type du véhicule.
 * @param tender Vrai pour le tender d'une vapeur.
 * @param position Origine monde du modèle de la caisse, en unités.
 * @param orientation Cap, tangage et dévers de la caisse.
 * @return Véhicule déraillé sans élan.
 */
[[nodiscard]] Wreck placeWreck(core::InstanceId id, VehicleKind kind, bool tender,
                               core::Vec3 position, core::Orientation orientation);

/**
 * @brief Fait avancer les véhicules déraillés d'un pas fixe, dans leur ordre : pesanteur,
 *        rotations, rebonds amortis sur le sol, frottement de glissade, bascule sur le flanc ou
 *        retour sur les roues, rebond sur le bord du plateau, puis écartement des caisses qui se
 *        chevauchent. Déterministe : mêmes entrées, même résultat.
 * @param wrecks Véhicules déraillés, modifiés sur place.
 * @param dt Durée du pas, en secondes, finie et positive.
 * @param boardHalfExtent Demi-côté du plateau, en unités.
 * @param impacts Liste complétée des chocs au sol de ce pas.
 * @return Aucun (void).
 */
void stepWrecks(std::vector<Wreck> &wrecks, double dt, double boardHalfExtent,
                std::vector<WreckImpact> &impacts);

/**
 * @brief Donne le point le plus bas de la boîte d'un véhicule déraillé.
 * @param wreck Véhicule déraillé.
 * @return Hauteur monde du coin le plus bas, en unités.
 */
[[nodiscard]] double wreckLowest(const Wreck &wreck) noexcept;

/**
 * @brief Compose les pièces à dessiner d'un véhicule déraillé, dans le repère du monde.
 * @param wreck Véhicule déraillé.
 * @return Pièces (caisse en premier), marquées derailed, avec cap, tangage et dévers de la
 *         caisse.
 */
[[nodiscard]] std::vector<core::VehicleInstance> wreckParts(const Wreck &wreck);

/**
 * @brief Intersecte un rayon avec la boîte d'un véhicule déraillé, élargie pour le clic.
 * @param wreck Véhicule déraillé.
 * @param ray Rayon de visée.
 * @return Paramètre du rayon au point d'entrée, ou absence sans intersection.
 */
[[nodiscard]] std::optional<double> rayWreck(const Wreck &wreck, const core::Ray &ray) noexcept;

} // namespace tinytracks::simulation
