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

/** @brief Véhicule posable par le joueur depuis le groupe « Matériel roulant » (N3.1). */
enum class VehicleKind : std::uint8_t {
    /** @brief Locomotive diesel sur deux bogies. */
    Diesel,
    /** @brief Locomotive à vapeur sur châssis rigide, son tender attelé derrière elle. */
    Steam,
    /** @brief Wagon plat porte-conteneur. */
    ContainerWagon,
    /** @brief Wagon-citerne (N3.2). */
    TankWagon,
    /** @brief Tombereau chargé de charbon (N3.2). */
    CoalWagon,
    /** @brief Voiture de voyageurs (N3.2). */
    Coach,
};

/** @brief Nombre de véhicules posables, dans l'ordre de VehicleKind. */
inline constexpr std::size_t kVehicleKindCount = 6;
/** @brief Véhicules posables dans l'ordre des tuiles du groupe « Matériel roulant ». */
inline constexpr std::array<VehicleKind, kVehicleKindCount> kVehicleKinds{
    VehicleKind::Diesel,    VehicleKind::Steam,     VehicleKind::ContainerWagon,
    VehicleKind::TankWagon, VehicleKind::CoalWagon, VehicleKind::Coach};

/**
 * @brief Indique si un véhicule est une locomotive : seul un convoi qui en compte une roule
 *        par lui-même et peut être piloté.
 * @param kind Véhicule.
 * @return Vrai pour la diesel et la vapeur.
 */
[[nodiscard]] bool isLocomotive(VehicleKind kind) noexcept;

/**
 * @brief Distance entre le centre de référence d'un véhicule et son tampon avant.
 * @param kind Véhicule.
 * @return Longueur en unités, dans le repère du véhicule (avant = sens de marche du modèle).
 */
[[nodiscard]] double vehicleFrontReach(VehicleKind kind) noexcept;

/**
 * @brief Distance entre le centre de référence d'un véhicule et son tampon arrière ; pour la
 *        vapeur, tampon arrière du tender.
 * @param kind Véhicule.
 * @return Longueur en unités, dans le repère du véhicule.
 */
[[nodiscard]] double vehicleRearReach(VehicleKind kind) noexcept;

/**
 * @brief Nombre de pièces dessinées d'un véhicule par Train::vehicleInstances.
 * @param kind Véhicule.
 * @return kTrainPartCount pour un véhicule à bogies ; pour la vapeur, ses pièces, bielles
 *         comprises, et celles de son tender.
 */
[[nodiscard]] std::size_t vehiclePartCount(VehicleKind kind) noexcept;

/**
 * @brief Donne la clé stable d'un véhicule : identifiant de tuile, de vignette et de traduction.
 * @param kind Véhicule.
 * @return Clé ASCII de la forme stock.<nom>, par exemple stock.diesel.
 */
[[nodiscard]] std::string_view vehicleKey(VehicleKind kind) noexcept;

/**
 * @brief Donne le modèle de la caisse d'un véhicule.
 * @param kind Véhicule.
 * @return Identifiant du modèle (loco_diesel, loco_steam, wagon_container…).
 */
[[nodiscard]] std::string_view vehicleBodyModel(VehicleKind kind) noexcept;

/**
 * @brief Convertit une locomotive enregistrée en véhicule posable.
 * @param kind Locomotive diesel ou vapeur.
 * @return Véhicule correspondant.
 */
[[nodiscard]] VehicleKind locomotiveVehicle(LocomotiveKind kind) noexcept;

/**
 * @brief Compose les pièces d'un véhicule posé sur une voie droite, centre de référence à
 *        l'origine et avant vers -Z : vignette de la barre d'outils et fantôme hors voie.
 * @param kind Véhicule.
 * @return Pièces dans l'ordre de Train::vehicleInstances, roues au repos.
 */
[[nodiscard]] std::vector<core::VehicleInstance> showcaseParts(VehicleKind kind);

/** @brief Hauteur maximale du petit rebond d'un véhicule qui vient d'être attelé, en unités. */
inline constexpr double kCouplingBounceHeight = 0.07;
/** @brief Durée du rebond d'attelage, en secondes de simulation. */
inline constexpr double kCouplingBounceSeconds = 0.4;

/**
 * @brief Hauteur du rebond d'attelage selon le temps restant.
 * @param remaining Temps restant du rebond, en secondes, de kCouplingBounceSeconds à 0.
 * @return Décalage vertical positif ou nul, en unités : une bosse amortie.
 */
[[nodiscard]] double couplingBounce(double remaining) noexcept;

/** @brief Véhicule d'un convoi : type, sens, roues et rebond d'attelage. */
struct Vehicle {
    /** @brief Identifiant stable du véhicule, attribué par la simulation (zéro : à attribuer). */
    core::InstanceId id;
    /** @brief Type du véhicule. */
    VehicleKind kind{VehicleKind::ContainerWagon};
    /** @brief Vrai si le véhicule regarde vers l'arrière du convoi. */
    bool reversed{};
    /** @brief Angle de roulis des roues de rayon kWheelRadius, dans [0, 2 pi). */
    double roll{};
    /** @brief Angle de roulis des roues motrices de la vapeur, dans [0, 2 pi). */
    double driver{};
    /** @brief Angle de roulis de l'essieu porteur de la vapeur, dans [0, 2 pi). */
    double pony{};
    /** @brief Temps restant du rebond d'attelage, en secondes ; zéro au repos. */
    double bounce{};
    /** @brief Distance parcourue par ce véhicule, sans signe : rythme de la fumée (N2.4). */
    double travel{};
};

/**
 * @brief Distance le long de la voie entre le centre du premier véhicule d'un groupe et celui
 *        d'un autre, tampons et écarts d'attelage compris.
 * @param vehicles Véhicules de l'avant vers l'arrière, retournés ou non.
 * @param index Rang du véhicule, borné au dernier.
 * @return Longueur en unités.
 */
[[nodiscard]] double consistOffset(std::span<const Vehicle> vehicles, std::size_t index) noexcept;

/**
 * @brief Compose les pièces d'un groupe de véhicules alignés en ligne droite : fantôme hors de
 *        la voie.
 * @param vehicles Véhicules de l'avant vers l'arrière.
 * @param x Abscisse monde du centre du premier véhicule.
 * @param y Hauteur monde de la voie fictive.
 * @param z Ordonnée monde du centre du premier véhicule.
 * @param yaw Cap de l'avant du groupe, en radians (convention des rails).
 * @return Pièces de tous les véhicules, roues au repos.
 */
[[nodiscard]] std::vector<core::VehicleInstance>
groupShowcase(std::span<const Vehicle> vehicles, double x, double y, double z, double yaw);

/**
 * @brief Trouve le point des routes d'un rail le plus proche d'un point du monde, pour poser un
 *        véhicule sous le pointeur.
 * @param rail Instance visée.
 * @param x Abscisse monde du point visé.
 * @param z Ordonnée monde du point visé.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Curseur dans le sens Forward de la route la plus proche (pas de 0,05 unité), ou
 *         absence pour une pièce sans route.
 */
[[nodiscard]] std::optional<TrackCursor> nearestCursor(core::InstanceId rail, double x, double z,
                                                       const railway::RailCatalog &catalog,
                                                       const railway::PlacedRailList &rails);

/**
 * @brief Oriente un curseur vers une direction du sol : il garde son point et prend le sens de
 *        la voie le plus proche de cette direction.
 * @param cursor Curseur à orienter.
 * @param headingX Composante X de la direction voulue.
 * @param headingZ Composante Z de la direction voulue.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Curseur orienté, ou absence s'il est invalide.
 */
[[nodiscard]] std::optional<TrackCursor> faceCursor(const TrackCursor &cursor, double headingX,
                                                    double headingZ,
                                                    const railway::RailCatalog &catalog,
                                                    const railway::PlacedRailList &rails);

/**
 * @brief Portion de route couverte par un convoi, d'un tampon à l'autre : rail, route et
 *        intervalle de distance mesuré dans le sens Forward de la route.
 */
struct TrackSpan {
    /** @brief Instance de rail. */
    core::InstanceId rail;
    /** @brief Indice de la route dans la pièce. */
    std::size_t route{};
    /** @brief Début de l'intervalle, distance Forward, inférieur ou égal à to. */
    double from{};
    /** @brief Fin de l'intervalle, distance Forward. */
    double to{};
};

/** @brief Point d'une route mesuré dans le sens Forward : bout d'un convoi, point de contact. */
struct TrackPoint {
    /** @brief Instance de rail. */
    core::InstanceId rail;
    /** @brief Indice de la route dans la pièce. */
    std::size_t route{};
    /** @brief Distance Forward depuis le début de la route. */
    double at{};
};

/** @brief Portion de voie occupée par un autre convoi, obstacle pour un déplacement. */
struct ObstacleSpan {
    /** @brief Rang du convoi propriétaire dans la flotte de la simulation. */
    std::size_t owner{};
    /** @brief Portion couverte. */
    TrackSpan span;
};

/** @brief Premier obstacle rencontré le long de la voie depuis un tampon. */
struct ObstacleHit {
    /** @brief Rang du convoi touché dans la flotte. */
    std::size_t owner{};
    /** @brief Distance le long de la voie entre le tampon et l'obstacle, en unités. */
    double distance{};
    /** @brief Point de la voie où commence l'obstacle. */
    TrackPoint entry;
};

/** @brief Bilan d'un déplacement de convoi pendant un pas. */
struct MoveReport {
    /** @brief Faux si la voie sous le convoi n'existe plus (rail retiré). */
    bool valid{true};
    /** @brief Distance parcourue, signée dans le repère du convoi (positive vers l'avant). */
    double moved{};
    /** @brief Vrai si le convoi s'est arrêté au bout d'une voie. */
    bool trackEnd{};
    /**
     * @brief Autre convoi atteint à la distance d'attelage (tampons à kCouplingGap), ou absence.
     */
    std::optional<ObstacleHit> contact;
};

/**
 * @brief Convoi qui suit la voie à partir du curseur du centre de son premier véhicule : une ou
 *        plusieurs locomotives et wagons attelés, ou des wagons garés.
 *
 * Le curseur est orienté vers l'avant du convoi ; une vitesse positive le fait avancer de ce
 * côté. Les véhicules ne sont pas simulés à part : chacun est placé à une distance fixe derrière
 * le premier (vehicleOffset), le long des routes déjà empruntées. Un véhicule retourné
 * (Vehicle::reversed) regarde vers l'arrière du convoi. Le convoi mémorise les routes qu'il
 * couvre d'un tampon à l'autre : sur un aiguillage pris en talon par la branche non commandée,
 * ou sur lequel il a été posé, chaque véhicule reste sur la même branche jusqu'à ce qu'il ait
 * quitté la pièce, sans modifier l'aiguillage. Seul un convoi qui compte une locomotive accepte
 * les commandes ; la simulation l'oriente pour que sa première locomotive regarde vers l'avant,
 * si bien qu'une consigne positive la fait avancer.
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
     * @param wagons Nombre de wagons porte-conteneurs attelés derrière la locomotive, borné à
     *        kMaxWagons.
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
     * @param wagons Nombre de wagons porte-conteneurs attelés, de 0 à kMaxWagons.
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
     * @brief Assemble un convoi à l'arrêt à partir du curseur de son premier véhicule.
     *
     * Le convoi n'est accepté que si chaque véhicule est sur la voie et si la voie continue d'un
     * tampon extrême à l'autre : un convoi à cheval sur une extrémité libre est refusé.
     * @param front Curseur du centre du premier véhicule, orienté vers l'avant du convoi.
     * @param vehicles Véhicules de l'avant vers l'arrière, au moins un.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param held Routes prioritaires pour retrouver les branches prises (convoi déjà sur la
     *        voie), vide pour une pose.
     * @return Convoi à l'arrêt, ou motif du refus (UnknownRail : curseur invalide ou convoi vide ;
     *         TrackTooShort : véhicule ou tampon hors de la voie).
     */
    [[nodiscard]] static std::expected<Train, TrainPlacementError>
    assemble(const TrackCursor &front, std::vector<Vehicle> vehicles,
             const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
             const railway::RailNetwork &network, const railway::TurnoutBoard *turnouts = nullptr,
             std::vector<OccupiedRoute> held = std::vector<OccupiedRoute>());

    /**
     * @brief Augmente la vitesse de consigne d'un pas, dans la limite de la vitesse maximale ;
     *        sans effet sur un convoi sans locomotive.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void accelerate() noexcept;

    /**
     * @brief Diminue la vitesse de consigne d'un pas ; elle peut devenir négative (recul). Sans
     *        effet sur un convoi sans locomotive.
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
     * @brief Arrête le convoi aussitôt : vitesse et consigne nulles (bout de voie, choc trop
     *        rapide pour atteler).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void halt() noexcept;

    /**
     * @brief Remplace la vitesse et la consigne, après un attelage ou un dételage.
     * @param speed Vitesse signée, en unités par seconde, bornée à kTrainMaxSpeed.
     * @param target Consigne signée, ignorée (zéro) sans locomotive.
     * @return Aucun (void).
     */
    void setMotion(double speed, double target) noexcept;

    /**
     * @brief Reprend la distance parcourue d'un convoi d'origine (attelage, dételage), pour que
     *        le rythme de la fumée ne saute pas.
     * @param distance Distance totale, en unités, positive ou nulle.
     * @return Aucun (void).
     */
    void setOdometer(double distance) noexcept;

    /**
     * @brief Attribue un identifiant aux véhicules qui n'en ont pas encore.
     * @param next Prochain identifiant libre, incrémenté à chaque attribution.
     * @return Aucun (void).
     */
    void nameVehicles(std::uint64_t &next) noexcept;

    /**
     * @brief Avance le train seul sur la voie (sans autre convoi) d'un pas de temps.
     * @param dt Durée du pas en secondes, finie et positive ou nulle.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Faux si la voie sous le train n'existe plus.
     */
    [[nodiscard]] bool step(double dt, const railway::RailCatalog &catalog,
                            const railway::PlacedRailList &rails,
                            const railway::RailNetwork &network,
                            const railway::TurnoutBoard *turnouts = nullptr);

    /**
     * @brief Rapproche la vitesse de la consigne pendant un pas, à kTrainAcceleration ; un convoi
     *        sans locomotive ralentit jusqu'à l'arrêt. Fait aussi vieillir les rebonds.
     * @param dt Durée du pas en secondes, finie et positive ou nulle.
     * @return Aucun (void).
     */
    void updateSpeed(double dt) noexcept;

    /**
     * @brief Déplace le convoi le long de la voie, sans dépasser un bout de voie ni la distance
     *        d'attelage d'un autre convoi.
     *
     * L'extrémité qui mène est sondée : si la voie s'y interrompt, le convoi s'arrête au bout ;
     * s'il atteint un obstacle, il s'arrête tampons à kCouplingGap de lui et le contact est
     * signalé (la simulation décide d'atteler ou d'arrêter).
     * @param distance Distance signée demandée, en unités, finie (positive vers l'avant).
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param obstacles Portions de voie occupées par les autres convois.
     * @return Bilan du déplacement.
     */
    [[nodiscard]] MoveReport move(double distance, const railway::RailCatalog &catalog,
                                  const railway::PlacedRailList &rails,
                                  const railway::RailNetwork &network,
                                  const railway::TurnoutBoard *turnouts,
                                  std::span<const ObstacleSpan> obstacles);

    /**
     * @brief Cherche le premier obstacle le long de la voie au-delà d'un tampon extrême.
     * @param ahead Vrai pour sonder devant le tampon avant, faux derrière le tampon arrière.
     * @param maxDistance Distance de recherche, en unités, positive.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @param obstacles Portions de voie occupées par les autres convois.
     * @return Obstacle le plus proche, ou absence dans la distance de recherche.
     */
    [[nodiscard]] std::optional<ObstacleHit>
    scan(bool ahead, double maxDistance, const railway::RailCatalog &catalog,
         const railway::PlacedRailList &rails, const railway::RailNetwork &network,
         const railway::TurnoutBoard *turnouts, std::span<const ObstacleSpan> obstacles) const;

    /**
     * @brief Énumère les portions de voie couvertes, du tampon arrière au tampon avant.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Une portion par route traversée ; vide si le curseur n'est plus valide.
     */
    [[nodiscard]] std::vector<TrackSpan> footprint(const railway::RailCatalog &catalog,
                                                   const railway::PlacedRailList &rails,
                                                   const railway::RailNetwork &network,
                                                   const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Donne le point de voie d'un tampon extrême.
     * @param front Vrai pour le tampon avant du convoi, faux pour le tampon arrière.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Point mesuré dans le sens Forward de sa route, ou absence hors voie.
     */
    [[nodiscard]] std::optional<TrackPoint>
    bufferPoint(bool front, const railway::RailCatalog &catalog,
                const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Donne le curseur du centre d'un véhicule, orienté vers l'avant du convoi.
     * @param index Rang du véhicule, de l'avant vers l'arrière.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Curseur, ou absence si le rang est hors du convoi ou le véhicule hors voie.
     */
    [[nodiscard]] std::optional<TrackCursor>
    vehicleCursor(std::size_t index, const railway::RailCatalog &catalog,
                  const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                  const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Construit le même convoi vu depuis son autre bout : véhicules dans l'ordre inverse
     *        et retournés, vitesse et consigne opposées.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Convoi retourné, ou absence hors voie.
     */
    [[nodiscard]] std::optional<Train> reversed(const railway::RailCatalog &catalog,
                                                const railway::PlacedRailList &rails,
                                                const railway::RailNetwork &network,
                                                const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Lance le petit rebond d'attelage d'un véhicule.
     * @param index Rang du véhicule ; un rang hors du convoi est ignoré.
     * @return Aucun (void).
     */
    void startBounce(std::size_t index) noexcept;

    /**
     * @brief Calcule les poses monde de la caisse de la locomotive de tête et de ses deux points
     *        posés sur la voie : bogies de la diesel, essieux moteurs avant et arrière de la
     *        vapeur. Pour un convoi sans locomotive en tête, pose de son premier véhicule.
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
     * @brief Calcule les poses monde de la caisse et des points d'appui d'un véhicule, orientées
     *        selon le véhicule (retourné ou non).
     * @param index Rang du véhicule, de l'avant vers l'arrière.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Poses, ou absence si le rang est hors du convoi ou un appui hors voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    vehiclePose(std::size_t index, const railway::RailCatalog &catalog,
                const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Calcule les poses monde de la caisse et des bogies d'un wagon.
     * @param index Rang du wagon derrière la locomotive de tête, à partir de 0.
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
     * @brief Calcule les poses monde de la caisse du tender de la première vapeur et de ses
     *        deux essieux sur la voie.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Poses (frontBogie et rearBogie désignent les essieux), ou absence sans vapeur ou
     *         si un essieu n'est plus sur la voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    tenderPlacement(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                    const railway::RailNetwork &network,
                    const railway::TurnoutBoard *turnouts = nullptr) const;

    /**
     * @brief Produit les pièces à dessiner, véhicule après véhicule de l'avant vers l'arrière :
     *        pour un véhicule à bogies, la caisse, deux bogies et quatre essieux montés ; pour la
     *        vapeur, sa caisse, ses trois essieux moteurs, son essieu porteur et ses douze pièces
     *        mobiles (steamRods), puis la caisse du tender et ses deux essieux.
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
     * La voie est parcourue par petits pas du tampon arrière du dernier véhicule au tampon avant
     * du premier ; chaque rail traversé est retenu une seule fois. L'éditeur s'en sert pour
     * refuser de soulever ces pièces, la simulation pour refuser de basculer un aiguillage sous
     * le train.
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
     * @brief Expose les véhicules du convoi.
     * @param none Aucun paramètre.
     * @return Véhicules de l'avant vers l'arrière, au moins un.
     */
    [[nodiscard]] std::span<const Vehicle> vehicles() const noexcept;

    /**
     * @brief Recherche un véhicule par son identifiant.
     * @param id Identifiant cherché.
     * @return Rang du véhicule, ou absence s'il n'est pas dans ce convoi.
     */
    [[nodiscard]] std::optional<std::size_t> findVehicle(core::InstanceId id) const noexcept;

    /**
     * @brief Indique si le convoi compte une locomotive et peut donc être piloté.
     * @param none Aucun paramètre.
     * @return Vrai avec au moins une locomotive.
     */
    [[nodiscard]] bool hasLocomotive() const noexcept;

    /**
     * @brief Donne le rang de la première locomotive, qui mène le convoi.
     * @param none Aucun paramètre.
     * @return Rang depuis l'avant, ou absence pour des wagons seuls.
     */
    [[nodiscard]] std::optional<std::size_t> leadLocomotive() const noexcept;

    /**
     * @brief Distance le long de la voie entre le centre du premier véhicule et celui d'un autre.
     * @param index Rang du véhicule, borné au dernier.
     * @return Longueur en unités : demi-longueurs, tampons et écarts d'attelage.
     */
    [[nodiscard]] double vehicleOffset(std::size_t index) const noexcept;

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
     * @brief Retourne le curseur du centre du premier véhicule.
     * @param none Aucun paramètre.
     * @return Curseur courant.
     */
    [[nodiscard]] const TrackCursor &cursor() const noexcept;

    /**
     * @brief Retourne la distance totale parcourue, sans signe ; sert à l'inspection (tests) et
     *        au rythme de la fumée.
     * @param none Aucun paramètre.
     * @return Somme des déplacements en unités de monde.
     */
    [[nodiscard]] double odometer() const noexcept;

    /**
     * @brief Retourne l'angle de roulis des roues du premier véhicule ; sert à l'inspection.
     * @param none Aucun paramètre.
     * @return Distance signée parcourue vers son avant divisée par kWheelRadius, dans [0, 2 pi).
     */
    [[nodiscard]] double rollAngle() const noexcept;

    /**
     * @brief Retourne l'angle de roulis des roues motrices de la première vapeur.
     * @param none Aucun paramètre.
     * @return Distance signée parcourue vers son avant divisée par kSteamDriverRadius, dans
     *         [0, 2 pi) ; zéro sans vapeur.
     */
    [[nodiscard]] double driverAngle() const noexcept;

    /**
     * @brief Retourne la locomotive de tête.
     * @param none Aucun paramètre.
     * @return Diesel ou vapeur ; diesel pour des wagons seuls.
     */
    [[nodiscard]] LocomotiveKind locomotive() const noexcept;

    /**
     * @brief Distance entre le centre du premier véhicule et le tampon avant du convoi.
     * @param none Aucun paramètre.
     * @return Longueur en unités.
     */
    [[nodiscard]] double frontReach() const noexcept;

    /**
     * @brief Retourne le nombre de véhicules qui ne sont pas des locomotives.
     * @param none Aucun paramètre.
     * @return Nombre de wagons du convoi.
     */
    [[nodiscard]] std::size_t wagonCount() const noexcept;

    /**
     * @brief Distance entre le centre du premier véhicule et le tampon arrière du dernier.
     * @param none Aucun paramètre.
     * @return Longueur en unités ; seul, demi-longueur de la diesel ou bout du tender.
     */
    [[nodiscard]] double rearReach() const noexcept;

    /**
     * @brief Distance entre le centre du premier véhicule et celui d'un wagon de la locomotive
     *        de tête, le long de la voie.
     * @param index Rang du wagon derrière le premier véhicule, à partir de 0.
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
     * @brief Construit un convoi immobile à la position donnée.
     * @param cursor Curseur du centre du premier véhicule.
     * @param held Routes couvertes par le convoi à cette position.
     * @param vehicles Véhicules de l'avant vers l'arrière.
     * @return Aucun (constructeur).
     */
    Train(TrackCursor cursor, std::vector<OccupiedRoute> held,
          std::vector<Vehicle> vehicles) noexcept;

    /**
     * @brief Place la caisse rigide de la vapeur d'après ses essieux moteurs avant et arrière.
     * @param center Curseur du centre de la locomotive, orienté selon elle.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Caisse et essieux avant et arrière sur la voie, ou absence hors voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    steamPlacement(const TrackCursor &center, const railway::RailCatalog &catalog,
                   const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                   const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Calcule la pose du tender d'une vapeur d'après le curseur de son centre.
     * @param center Curseur du centre de la locomotive, orienté selon elle.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Caisse et essieux du tender, ou absence hors voie.
     */
    [[nodiscard]] std::optional<TrainPlacement>
    tenderAt(const TrackCursor &center, const railway::RailCatalog &catalog,
             const railway::PlacedRailList &rails, const railway::RailNetwork &network,
             const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Ajoute les pièces d'une locomotive à vapeur et de son tender.
     * @param parts Pièces du train, complétées sur place.
     * @param vehicle Véhicule à vapeur (angles de ses roues et rebond).
     * @param center Curseur du centre de la locomotive, orienté selon elle.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Faux si un essieu n'est plus sur la voie.
     */
    [[nodiscard]] bool appendSteamParts(std::vector<core::VehicleInstance> &parts,
                                        const Vehicle &vehicle, const TrackCursor &center,
                                        const railway::RailCatalog &catalog,
                                        const railway::PlacedRailList &rails,
                                        const railway::RailNetwork &network,
                                        const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Place un véhicule d'après le curseur de son centre et l'écart de ses bogies.
     * @param center Curseur du centre du véhicule, orienté selon le véhicule.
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
     * @brief Donne le curseur du centre d'un véhicule orienté selon le véhicule lui-même.
     * @param index Rang du véhicule.
     * @param catalog Catalogue des pièces.
     * @param rails Liste des rails posés.
     * @param network Graphe des raccords du circuit.
     * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
     * @return Curseur retourné pour un véhicule retourné, ou absence hors voie.
     */
    [[nodiscard]] std::optional<TrackCursor>
    facingCursor(std::size_t index, const railway::RailCatalog &catalog,
                 const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                 const railway::TurnoutBoard *turnouts) const;

    /**
     * @brief Vérifie que tous les véhicules sont sur la voie et que la voie continue d'un tampon
     *        extrême à l'autre.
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

    /**
     * @brief Distance entre le centre d'un véhicule et son tampon côté avant du convoi.
     * @param vehicle Véhicule, retourné ou non.
     * @return Longueur en unités.
     */
    [[nodiscard]] static double frontExtent(const Vehicle &vehicle) noexcept;

    /**
     * @brief Distance entre le centre d'un véhicule et son tampon côté arrière du convoi.
     * @param vehicle Véhicule, retourné ou non.
     * @return Longueur en unités.
     */
    [[nodiscard]] static double rearExtent(const Vehicle &vehicle) noexcept;

    /** @brief Curseur du centre du premier véhicule, orienté vers l'avant du convoi. */
    TrackCursor cursor_;
    /** @brief Routes couvertes d'un tampon à l'autre, prioritaires pour le routage. */
    std::vector<OccupiedRoute> held_;
    /** @brief Véhicules de l'avant vers l'arrière, au moins un. */
    std::vector<Vehicle> vehicles_;
    /** @brief Vitesse actuelle signée, en unités par seconde. */
    double speed_{};
    /** @brief Vitesse de consigne signée, en unités par seconde. */
    double targetSpeed_{};
    /** @brief Distance totale parcourue, sans signe. */
    double odometer_{};
};

} // namespace tinytracks::simulation
