/**
 * @file train.hpp
 * @brief Déclare le curseur de voie, son avance sur le graphe et le train simulé (locomotive et
 *        wagons).
 */
#pragma once

#include "core/identifiers.hpp"
#include "core/vehicle_instance.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"
#include "railway/route_geometry.hpp"
#include "railway/turnout_board.hpp"
#include "simulation/steam_layout.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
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
/** @brief Nombre de pièces dessinées par véhicule : caisse, 2 bogies, 4 essieux. */
inline constexpr std::size_t kTrainPartCount = 7;
/** @brief Nombre maximal de wagons attelés derrière la locomotive. */
inline constexpr std::size_t kMaxWagons = 4;
/**
 * @brief Nombre maximal de pièces dessinées pour un train : la plus grande des locomotives
 *        (vapeur et son tender, ou diesel) et les wagons.
 */
inline constexpr std::size_t kMaxTrainParts =
    kSteamLocomotiveParts + kTenderPartCount + kTrainPartCount * kMaxWagons;
/**
 * @brief Demi-longueur du wagon porte-conteneur hors tampons, en unités (28 studs au total,
 *        comme la locomotive).
 */
inline constexpr double kWagonHalfLength = 1.75;
/** @brief Distance entre le centre du wagon et le pivot de chacun de ses bogies, en unités. */
inline constexpr double kWagonBogieOffset = 1.1;
/** @brief Écart entre les tampons de deux véhicules attelés, en unités (2 studs). */
inline constexpr double kCouplingGap = 0.25;
/** @brief Identifiant du modèle de la caisse de la locomotive diesel. */
inline constexpr std::string_view kLocomotiveModelId = "loco_diesel";
/** @brief Identifiant du modèle du wagon plat porte-conteneur. */
inline constexpr std::string_view kWagonModelId = "wagon_container";
/** @brief Identifiant du modèle du wagon-citerne (N3.2). */
inline constexpr std::string_view kTankWagonModelId = "wagon_tank";
/** @brief Identifiant du modèle du tombereau chargé de charbon (N3.2). */
inline constexpr std::string_view kCoalWagonModelId = "wagon_coal";
/** @brief Identifiant du modèle de la voiture de voyageurs (N3.2). */
inline constexpr std::string_view kCoachModelId = "coach_passenger";
/**
 * @brief Caisses des trois wagons de N3.2, chargées par le renderer comme modèles facultatifs ;
 *        mêmes longueur (28 studs) et bogies (centres à ±kWagonBogieOffset) que le wagon
 *        porte-conteneur.
 */
inline constexpr std::array<std::string_view, 3> kExtraWagonModelIds{
    kTankWagonModelId, kCoalWagonModelId, kCoachModelId};
/** @brief Identifiant du modèle de bogie commun. */
inline constexpr std::string_view kBogieModelId = "bogie";
/** @brief Identifiant du modèle d'essieu monté, origine au centre de l'axe. */
inline constexpr std::string_view kWheelsetModelId = "wheelset";
/** @brief Locomotive qui mène le train (N2). */
enum class LocomotiveKind : std::uint8_t {
    /** @brief Locomotive diesel sur deux bogies, wagons attelés directement derrière elle. */
    Diesel,
    /** @brief Locomotive à vapeur sur châssis rigide, suivie de son tender puis des wagons. */
    Steam,
};

/**
 * @brief Indique si un modèle de matériel roulant est une caisse : locomotive, tender ou wagon.
 * @param model Identifiant du modèle.
 * @return Vrai pour une caisse, qui reçoit une ombre de contact et porte des feux ; faux pour
 *         les bogies, essieux et pièces mobiles.
 */
[[nodiscard]] bool isBodyModel(std::string_view model) noexcept;

/**
 * @brief Indique si un modèle de matériel roulant est la caisse d'une locomotive.
 * @param model Identifiant du modèle.
 * @return Vrai pour la diesel et la vapeur.
 */
[[nodiscard]] bool isLocomotiveModel(std::string_view model) noexcept;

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
    /** @brief Abscisse X du point de l'axe de voie, en unités de monde. */
    double x{};
    /** @brief Ordonnée Z du point de l'axe de voie, en unités de monde. */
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

/** @brief Motifs de refus de pose du train. */
enum class TrainPlacementError : std::uint8_t {
    /** @brief Le rail demandé n'existe pas ou son type est inconnu. */
    UnknownRail,
    /** @brief La voie ne peut pas contenir la locomotive et ses wagons à partir de ce rail. */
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
 * @brief Locomotive, et ses wagons attelés derrière elle, qui suit la voie à partir du curseur de
 *        son centre.
 *
 * L'avant de la locomotive est du côté du sens du curseur ; une vitesse négative fait reculer le
 * train, wagons en tête. Les wagons ne sont pas simulés à part : chacun est placé à une distance
 * fixe derrière la locomotive, le long des routes qu'elle a empruntées. Le train mémorise les
 * routes qu'il couvre, du tampon avant de la locomotive au tampon arrière du dernier wagon : sur
 * un aiguillage pris en talon par la branche non commandée, ou sur lequel il a été posé, chaque
 * partie du train reste sur la même branche jusqu'à ce qu'il ait quitté la pièce, sans modifier
 * l'aiguillage.
 */
class Train {
public:
    /**
     * @brief Pose un train à l'arrêt sur la première route d'un rail.
     * @param rail Instance qui porte l'arrière du train (dernier wagon), sens Forward.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param wagons Nombre de wagons attelés derrière la locomotive, borné à kMaxWagons.
     * @param kind Locomotive de tête ; la vapeur est suivie de son tender, puis des wagons.
     * @return Train posé, ou motif du refus si la voie ne peut pas le contenir tout entier.
     */
    [[nodiscard]] static std::expected<Train, TrainPlacementError>
    placeOnRail(core::InstanceId rail, const railway::RailCatalog &catalog,
                const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                const railway::TurnoutBoard *turnouts = nullptr, std::size_t wagons = 0,
                LocomotiveKind kind = LocomotiveKind::Diesel);

    /**
     * @brief Reconstruit un train à l'arrêt depuis un curseur enregistré (P7.A).
     * @param cursor Curseur du centre de la locomotive.
     * @param held Routes que le train couvrait, prioritaires pour retrouver sa branche sur un
     *        aiguillage pris en talon.
     * @param wagons Nombre de wagons attelés, de 0 à kMaxWagons.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param kind Locomotive de tête enregistrée.
     * @return Train à l'arrêt, ou motif du refus si le curseur est invalide (UnknownRail) ou si
     *         un véhicule n'est pas sur la voie (TrackTooShort).
     */
    [[nodiscard]] static std::expected<Train, TrainPlacementError>
    restore(const TrackCursor &cursor, std::vector<OccupiedRoute> held, std::size_t wagons,
            const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
            const railway::RailNetwork &network, const railway::TurnoutBoard *turnouts = nullptr,
            LocomotiveKind kind = LocomotiveKind::Diesel);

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
     * @brief Avance le train (locomotive et wagons) d'un pas de temps.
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
     * @brief Calcule les poses monde de la caisse de la locomotive et de ses deux points posés
     *        sur la voie : bogies de la diesel, essieux moteurs avant et arrière de la vapeur.
     *
     * La caisse de la vapeur, sur châssis rigide, suit la corde entre ses essieux moteurs avant
     * et arrière ; son origine est placée sur cette corde à sa cote locale.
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
     * @brief Calcule les poses monde de la caisse et des bogies d'un wagon.
     * @param index Rang du wagon derrière la locomotive, à partir de 0.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Poses, ou absence si le wagon n'existe pas ou qu'un bogie n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    wagonPlacement(std::size_t index, const railway::RailCatalog &catalog,
                   const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                   const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Calcule les poses monde de la caisse du tender et de ses deux essieux sur la voie.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Poses (frontBogie et rearBogie désignent les essieux), ou absence sans tender ou
     *         si un essieu n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    tenderPlacement(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                    const railway::RailNetwork &network,
                    const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Produit les pièces à dessiner : pour la locomotive diesel puis pour chaque wagon, la
     *        caisse, deux bogies et quatre essieux montés ; pour la vapeur, d'abord sa caisse,
     *        ses trois essieux moteurs, son essieu porteur et ses douze pièces mobiles
     *        (steamRods), puis la caisse du tender et ses deux essieux, avant les wagons.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Pièces dans cet ordre (kTrainPartCount par véhicule à bogies), ou absence si un
     *         bogie ou un essieu n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<std::vector<core::VehicleInstance>>
    vehicleInstances(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                     const railway::RailNetwork &network,
                     const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Énumère les rails qui portent le train, de l'arrière vers l'avant.
     *
     * La voie est parcourue par petits pas du tampon arrière du dernier wagon au tampon avant de
     * la locomotive ; chaque rail traversé est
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
     * @brief Énumère les routes parcourues par le train, de l'arrière vers l'avant.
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
     * @brief Expose les routes couvertes par le train, d'un tampon à l'autre, à la fin du
     *        dernier pas.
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
     * @brief Retourne la distance totale parcourue, sans signe ; sert à l'inspection (tests).
     * @param none Aucun paramètre.
     * @return Somme des déplacements en unités de monde.
     */
    [[nodiscard]] double odometer() const noexcept;

    /**
     * @brief Retourne l'angle de roulis des roues ; sert à l'inspection (tests).
     * @param none Aucun paramètre.
     * @return Distance signée parcourue vers l'avant divisée par kWheelRadius, dans [0, 2 pi).
     */
    [[nodiscard]] double rollAngle() const noexcept;

    /**
     * @brief Retourne l'angle de roulis des roues motrices de la vapeur.
     * @param none Aucun paramètre.
     * @return Distance signée parcourue vers l'avant divisée par kSteamDriverRadius, dans
     *         [0, 2 pi).
     */
    [[nodiscard]] double driverAngle() const noexcept;

    /**
     * @brief Retourne la locomotive de tête.
     * @param none Aucun paramètre.
     * @return Diesel ou vapeur.
     */
    [[nodiscard]] LocomotiveKind locomotive() const noexcept;

    /**
     * @brief Distance entre le centre de la locomotive et son tampon avant.
     * @param none Aucun paramètre.
     * @return Demi-longueur de la locomotive de tête, en unités.
     */
    [[nodiscard]] double frontReach() const noexcept;

    /**
     * @brief Retourne le nombre de wagons attelés.
     * @param none Aucun paramètre.
     * @return Nombre de wagons, de 0 à kMaxWagons.
     */
    [[nodiscard]] std::size_t wagonCount() const noexcept;

    /**
     * @brief Distance entre le centre de la locomotive et le tampon arrière du dernier wagon.
     * @param none Aucun paramètre.
     * @return Longueur en unités ; sans wagon, demi-longueur de la diesel ou bout du tender.
     */
    [[nodiscard]] double rearReach() const noexcept;

    /**
     * @brief Distance entre le centre de la locomotive et celui d'un wagon, le long de la voie.
     * @param index Rang du wagon derrière la locomotive (ou le tender), à partir de 0.
     * @return Longueur en unités : tampons, écarts d'attelage et demi-longueurs.
     */
    [[nodiscard]] double wagonDistance(std::size_t index) const noexcept;

    /**
     * @brief Distance entre le centre de la locomotive à vapeur et celui de son tender.
     * @param none Aucun paramètre.
     * @return Longueur en unités : demi-longueurs et écart d'attelage.
     */
    [[nodiscard]] static double tenderDistance() noexcept;

private:
    /**
     * @brief Construit un train immobile à la position donnée.
     * @param cursor Curseur du centre de la locomotive.
     * @param held Routes couvertes par le train à cette position.
     * @param wagons Nombre de wagons attelés, déjà borné à kMaxWagons.
     * @param kind Locomotive de tête.
     * @return Aucun (constructeur).
     */
    Train(TrackCursor cursor, std::vector<OccupiedRoute> held, std::size_t wagons,
          LocomotiveKind kind) noexcept;

    /**
     * @brief Place la caisse rigide de la vapeur d'après ses essieux moteurs avant et arrière.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Caisse et essieux avant et arrière sur la voie, ou absence hors voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    steamPlacement(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                   const railway::RailNetwork &network,
                   const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Ajoute les pièces de la locomotive à vapeur et de son tender.
     * @param parts Pièces du train, complétées sur place.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Faux si un essieu n'est plus sur la voie.
     */
    [[nodiscard]] bool appendSteamParts(std::vector<core::VehicleInstance> &parts,
                                        const railway::RailCatalog &catalog,
                                        const railway::PlacedRailList &rails,
                                        const railway::RailNetwork &network,
                                        const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Place un véhicule d'après le curseur de son centre et l'écart de ses bogies.
     * @param center Curseur du centre du véhicule, orienté vers l'avant du train.
     * @param bogieOffset Distance entre le centre et chaque pivot de bogie, en unités.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Poses de la caisse et des bogies, ou absence si un bogie n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    vehiclePlacement(const TrackCursor &center, double bogieOffset,
                     const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                     const railway::RailNetwork &network,
                     const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Vérifie que la locomotive et tous les wagons sont sur la voie.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Vrai si chaque véhicule peut être placé.
     */
    [[nodiscard]] bool allPlaced(const railway::RailCatalog &catalog,
                                 const railway::PlacedRailList &rails,
                                 const railway::RailNetwork &network,
                                 const railway::TurnoutBoard *turnouts) const;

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
    /** @brief Nombre de wagons attelés derrière la locomotive, de 0 à kMaxWagons. */
    std::size_t wagons_{};
    /** @brief Angle de roulis des roues motrices de la vapeur, réduit modulo 2 pi. */
    double driverAngle_{};
    /** @brief Angle de roulis des roues de l'essieu porteur, réduit modulo 2 pi. */
    double ponyAngle_{};
    /** @brief Locomotive de tête. */
    LocomotiveKind kind_{LocomotiveKind::Diesel};
};

} // namespace tinytracks::simulation
