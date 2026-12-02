/**
 * @file train.hpp
 * @brief Déclare le curseur de voie, son avance sur le graphe et la locomotive simulée.
 */
#pragma once

#include "core/identifiers.hpp"
#include "core/vehicle_instance.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"
#include "railway/route_geometry.hpp"
#include "railway/turnout_board.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

/** @brief État logique du jeu avancé indépendamment du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Accélération de la locomotive, en unités par seconde carrée : de l'arrêt à la vitesse
 *        maximale en 8 / 3, soit environ 2,7 s.
 */
inline constexpr double kTrainAcceleration = 3.0;
/**
 * @brief Vitesse maximale, en avant comme en arrière, en unités par seconde.
 *
 * Une unité vaut 64 mm : 8 u/s font environ 0,51 m/s, la vitesse mesurée d'un train LEGO 9V
 * alimenté sous 5 V (vitesse moyenne) sur un ovale de 3,43 m ; un moteur Power Functions va
 * environ 35 % plus vite. Référence fournie par le propriétaire du projet pour P4.G.
 */
inline constexpr double kTrainMaxSpeed = 8.0;
/** @brief Pas de la vitesse de consigne à chaque commande accélérer ou ralentir (8 crans). */
inline constexpr double kTrainSpeedStep = 1.0;
/** @brief Demi-longueur de la locomotive hors tampons, en unités. */
inline constexpr double kTrainHalfLength = 1.75;
/** @brief Distance entre le centre de la locomotive et le pivot de chaque bogie. */
inline constexpr double kTrainBogieOffset = 1.15;
/** @brief Rayon des roues, en unités ; l'angle de roulis vaut la distance divisée par lui. */
inline constexpr double kWheelRadius = 0.11;
/** @brief Distance entre le pivot d'un bogie et chacun de ses deux essieux montés. */
inline constexpr double kWheelsetOffset = 0.21;
/**
 * @brief Hauteur du centre des essieux au-dessus de l'altitude de la voie, perpendiculairement à
 *        elle : dessus du rail (0,1) plus le rayon des roues.
 */
inline constexpr double kWheelsetHeight = 0.21;
/** @brief Nombre maximal de pièces traversées par un appel d'avance, contre les boucles. */
inline constexpr std::size_t kMaxPiecesPerAdvance = 64;
/** @brief Nombre de pièces dessinées pour une locomotive : caisse, 2 bogies, 4 essieux. */
inline constexpr std::size_t kTrainPartCount = 7;
/** @brief Identifiant du modèle de la caisse de la locomotive diesel. */
inline constexpr std::string_view kLocomotiveModelId = "loco_diesel";
/** @brief Identifiant du modèle de bogie commun. */
inline constexpr std::string_view kBogieModelId = "bogie";
/** @brief Identifiant du modèle d'essieu monté, origine au centre de l'axe. */
inline constexpr std::string_view kWheelsetModelId = "wheelset";
/**
 * @brief Marge de sécurité autour des tampons pendant laquelle un aiguillage reste verrouillé,
 *        en unités ; s'y ajoute la distance parcourue pendant une transition des lames.
 */
inline constexpr double kTurnoutClearance = 0.5;

/** @brief Position sur la voie : une route d'un rail posé, un sens et une distance. */
struct TrackCursor {
    /** @brief Instance de rail qui porte la route. */
    core::InstanceId rail;
    /** @brief Indice de la route dans les routes de la pièce du catalogue. */
    std::size_t route{};
    /** @brief Sens de parcours de la route. */
    railway::TravelDirection direction{railway::TravelDirection::Forward};
    /** @brief Distance depuis le début de la route dans ce sens, comme pour sampleRoute. */
    double distance{};
};

/** @brief Route d'une pièce occupée par un train. */
struct OccupiedRoute {
    /** @brief Instance de rail parcourue. */
    core::InstanceId rail;
    /** @brief Indice de la route dans les routes de la pièce du catalogue. */
    std::size_t route{};
};

/** @brief Route et rail résolus depuis un curseur, pointeurs non propriétaires. */
struct ResolvedRoute {
    /** @brief Rail posé qui porte la route. */
    const railway::PlacedRail *rail{};
    /** @brief Route du catalogue désignée par le curseur. */
    const railway::CatalogRoute *route{};
};

/** @brief Bilan d'une avance le long de la voie. */
struct AdvanceResult {
    /** @brief Distance réellement parcourue, positive, inférieure ou égale à la demande. */
    double traveled{};
    /** @brief Vrai si le mouvement s'est arrêté avant la distance demandée (voie interrompue). */
    bool blocked{};
};

/** @brief Position 3D et direction dans le monde, sur l'axe de la voie. */
struct WorldPose {
    /** @brief Abscisse monde. */
    double x{};
    /** @brief Ordonnée monde. */
    double z{};
    /** @brief Cap en radians, horaire depuis -Z : direction (sin angle, -cos angle). */
    double angle{};
    /** @brief Hauteur monde de l'altitude logique de la voie (dessous des traverses), en unités. */
    double y{};
    /**
     * @brief Tangage en radians, positif quand l'avant (direction du cap) est plus haut que
     *        l'arrière ; zéro sur une voie plate.
     */
    double pitch{};
};

/** @brief Poses de la caisse et des deux bogies de la locomotive. */
struct TrainPlacement {
    /** @brief Milieu des deux bogies, orienté du bogie arrière vers le bogie avant. */
    WorldPose body;
    /** @brief Bogie avant, orienté selon la voie. */
    WorldPose frontBogie;
    /** @brief Bogie arrière, orienté selon la voie. */
    WorldPose rearBogie;
};

/** @brief Motifs de refus de pose de la locomotive. */
enum class TrainPlacementError : std::uint8_t {
    /** @brief Le rail demandé n'existe pas ou son type est inconnu. */
    UnknownRail,
    /** @brief La voie ne peut pas contenir la locomotive à partir de ce rail. */
    TrackTooShort,
};

/**
 * @brief Retrouve le rail et la route désignés par un curseur.
 * @param cursor Curseur à résoudre.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Rail et route, ou absence si l'instance, son type ou la route n'existent plus.
 */
[[nodiscard]] std::optional<ResolvedRoute> resolveCursor(const TrackCursor &cursor,
                                                         const railway::RailCatalog &catalog,
                                                         const railway::PlacedRailList &rails);

/**
 * @brief Inverse un curseur : même point de la voie, sens opposé.
 * @param cursor Curseur à inverser.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Curseur de distance longueur - distance et de sens opposé, ou absence si invalide.
 */
[[nodiscard]] std::optional<TrackCursor> reverseCursor(const TrackCursor &cursor,
                                                       const railway::RailCatalog &catalog,
                                                       const railway::PlacedRailList &rails);

/**
 * @brief Avance un curseur le long de la voie, d'une route à la suivante.
 *
 * Au bout d'une route, le voisin est cherché par les arêtes externes du graphe. En entrant
 * par un port d'où partent plusieurs routes (pointe d'un aiguillage), une route déjà parcourue
 * par le train (held) est prioritaire : la pièce qu'il occupe garde sa branche jusqu'à ce qu'il
 * l'ait quittée. Sinon la route retenue est celle de la position commandée. En talon, un seul
 * chemin touche le port d'arrivée : il est suivi quelle que soit la position, qui n'est jamais
 * modifiée par le train. Un delta négatif recule : le curseur est inversé, avancé, puis
 * ré-inversé.
 * @param cursor Curseur modifié seulement en cas de succès.
 * @param delta Distance signée, finie, en unités de monde.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, non propriétaire ; nullptr pour l'état initial du
 *        catalogue.
 * @param held Routes occupées par le train, prioritaires sur la position commandée.
 * @return Distance parcourue et état de blocage, ou absence si le curseur n'est plus valide.
 */
[[nodiscard]] std::optional<AdvanceResult>
advanceCursor(TrackCursor &cursor, double delta, const railway::RailCatalog &catalog,
              const railway::PlacedRailList &rails, const railway::RailNetwork &network,
              const railway::TurnoutBoard *turnouts = nullptr,
              std::span<const OccupiedRoute> held = std::span<const OccupiedRoute>());

/**
 * @brief Calcule la position et la direction monde d'un curseur.
 * @param cursor Curseur à échantillonner.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Pose monde dans le sens du curseur, ou absence si le curseur est invalide.
 */
[[nodiscard]] std::optional<WorldPose> sampleCursor(const TrackCursor &cursor,
                                                    const railway::RailCatalog &catalog,
                                                    const railway::PlacedRailList &rails);

/**
 * @brief Locomotive qui suit la voie à partir du curseur de son centre.
 *
 * L'avant de la locomotive est du côté du sens du curseur ; une vitesse négative la fait reculer.
 * Elle mémorise les routes qu'elle couvre, d'un tampon à l'autre : sur un aiguillage pris en
 * talon par la branche non commandée, ou sur lequel elle a été posée, chaque partie du train
 * reste sur la même branche jusqu'à ce qu'il ait quitté la pièce, sans modifier l'aiguillage.
 */
class Train {
public:
    /**
     * @brief Pose une locomotive à l'arrêt sur la première route d'un rail.
     * @param rail Instance qui porte l'arrière de la locomotive, sens Forward.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Locomotive posée, ou motif du refus.
     */
    [[nodiscard]] static std::expected<Train, TrainPlacementError>
    placeOnRail(core::InstanceId rail, const railway::RailCatalog &catalog,
                const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                const railway::TurnoutBoard *turnouts = nullptr);

    /**
     * @brief Augmente la vitesse de consigne d'un pas, dans la limite de la vitesse maximale.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void accelerate() noexcept;

    /**
     * @brief Diminue la vitesse de consigne d'un pas ; elle peut devenir négative (recul).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void decelerate() noexcept;

    /**
     * @brief Met la vitesse de consigne à zéro ; la vitesse y revient avec l'accélération.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stop() noexcept;

    /**
     * @brief Avance la locomotive d'un pas de temps.
     * @param dt Durée du pas en secondes, finie et positive ou nulle.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Faux si la voie sous la locomotive n'existe plus : elle doit être retirée.
     */
    [[nodiscard]] bool step(double dt, const railway::RailCatalog &catalog,
                            const railway::PlacedRailList &rails,
                            const railway::RailNetwork &network,
                            const railway::TurnoutBoard *turnouts = nullptr);

    /**
     * @brief Calcule les poses monde de la caisse et des bogies.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Poses, ou absence si un bogie n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    placement(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
              const railway::RailNetwork &network,
              const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Produit les sept pièces à dessiner : caisse, deux bogies, quatre essieux montés.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Pièces dans cet ordre, ou absence si un bogie n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<std::array<core::VehicleInstance, kTrainPartCount>>
    vehicleInstances(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                     const railway::RailNetwork &network,
                     const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Énumère les rails qui portent la locomotive, de l'arrière vers l'avant.
     *
     * La voie est parcourue par petits pas d'un tampon à l'autre ; chaque rail traversé est
     * retenu une seule fois. L'éditeur s'en sert pour refuser de soulever ces pièces, la
     * simulation pour refuser de basculer un aiguillage sous le train.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param behind Marge ajoutée derrière le tampon arrière, en unités, positive ou nulle.
     * @param ahead Marge ajoutée devant le tampon avant, en unités, positive ou nulle.
     * @return Identifiants sans doublon ; au moins le rail du curseur s'il existe encore.
     */
    [[nodiscard]] std::vector<core::InstanceId>
    occupiedRails(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                  const railway::RailNetwork &network,
                  const railway::TurnoutBoard *turnouts = nullptr, double behind = 0.0,
                  double ahead = 0.0) const;

    /**
     * @brief Énumère les routes parcourues par la locomotive, de l'arrière vers l'avant.
     *
     * Même parcours qu'occupiedRails, mais chaque paire (rail, route) est retenue : la
     * simulation compare la route empruntée sur un aiguillage à sa position commandée.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param behind Marge ajoutée derrière le tampon arrière, en unités, positive ou nulle.
     * @param ahead Marge ajoutée devant le tampon avant, en unités, positive ou nulle.
     * @return Routes sans doublon ; vide si le curseur n'est plus valide.
     */
    [[nodiscard]] std::vector<OccupiedRoute> occupiedRoutes(const railway::RailCatalog &catalog,
                                                            const railway::PlacedRailList &rails,
                                                            const railway::RailNetwork &network,
                                                            const railway::TurnoutBoard *turnouts,
                                                            double behind, double ahead) const;

    /**
     * @brief Expose les routes couvertes par la locomotive à la fin du dernier pas.
     * @param none Aucun paramètre.
     * @return Routes sans doublon, de l'arrière vers l'avant.
     */
    [[nodiscard]] std::span<const OccupiedRoute> heldRoutes() const noexcept;

    /**
     * @brief Retourne la vitesse actuelle.
     * @param none Aucun paramètre.
     * @return Vitesse signée en unités par seconde.
     */
    [[nodiscard]] double speed() const noexcept;

    /**
     * @brief Retourne la vitesse de consigne.
     * @param none Aucun paramètre.
     * @return Consigne signée en unités par seconde.
     */
    [[nodiscard]] double targetSpeed() const noexcept;

    /**
     * @brief Retourne le curseur du centre de la locomotive.
     * @param none Aucun paramètre.
     * @return Curseur courant.
     */
    [[nodiscard]] const TrackCursor &cursor() const noexcept;

    /**
     * @brief Retourne la distance totale parcourue, sans signe.
     * @param none Aucun paramètre.
     * @return Somme des déplacements en unités de monde.
     */
    [[nodiscard]] double odometer() const noexcept;

    /**
     * @brief Retourne l'angle de roulis des roues.
     * @param none Aucun paramètre.
     * @return Distance signée parcourue vers l'avant divisée par kWheelRadius, dans [0, 2 pi).
     */
    [[nodiscard]] double rollAngle() const noexcept;

private:
    /**
     * @brief Construit une locomotive immobile à la position donnée.
     * @param cursor Curseur du centre.
     * @param held Routes couvertes par la locomotive à cette position.
     * @return Aucun (constructeur).
     */
    Train(TrackCursor cursor, std::vector<OccupiedRoute> held) noexcept;

    /** @brief Curseur du centre de la locomotive. */
    TrackCursor cursor_;
    /** @brief Routes couvertes d'un tampon à l'autre, prioritaires pour le routage. */
    std::vector<OccupiedRoute> held_;
    /** @brief Vitesse actuelle signée, en unités par seconde. */
    double speed_{};
    /** @brief Vitesse de consigne signée, en unités par seconde. */
    double targetSpeed_{};
    /** @brief Distance totale parcourue, sans signe. */
    double odometer_{};
    /** @brief Angle de roulis réduit modulo 2 pi pour éviter la perte de précision. */
    double rollAngle_{};
};

} // namespace tinytracks::simulation
