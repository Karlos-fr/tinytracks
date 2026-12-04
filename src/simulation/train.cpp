/**
 * @file train.cpp
 * @brief Implémente l'avance sur le graphe des routes et le mouvement du train et de ses wagons.
 */
#include "simulation/train.hpp"

#include "simulation/steam_motion.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Tour complet en radians. */
constexpr double kFullTurn = 2.0 * std::numbers::pi;

/**
 * @brief Ajoute les quatre essieux montés d'un véhicule, deux par bogie.
 *
 * Les essieux sont de part et d'autre du pivot le long de la voie, dans le repère incliné du
 * bogie : l'avant 3D vaut (sin a cos p, sin p, -cos a cos p) et le haut (-sin a sin p, cos p,
 * cos a sin p). Le roulis est positif vers l'avant : le haut de la roue avance dans le sens du
 * déplacement.
 * @param parts Pièces du train, complétées sur place.
 * @param poses Poses des bogies du véhicule.
 * @param roll Angle de roulis commun des roues, en radians.
 * @return Aucun (void).
 */
void appendWheelsets(std::vector<core::VehicleInstance> &parts, const TrainPlacement &poses,
                     double roll) {
    for (const auto &bogie : {poses.frontBogie, poses.rearBogie}) {
        const double cosPitch = std::cos(bogie.pitch);
        const double sinPitch = std::sin(bogie.pitch);
        const double forwardX = std::sin(bogie.angle) * cosPitch;
        const double forwardZ = -std::cos(bogie.angle) * cosPitch;
        const double upX = -std::sin(bogie.angle) * sinPitch;
        const double upZ = std::cos(bogie.angle) * sinPitch;
        for (const double side : {-1.0, 1.0}) {
            const double along = side * kWheelsetOffset;
            parts.push_back({kWheelsetModelId, bogie.x + along * forwardX + kWheelsetHeight * upX,
                             bogie.y + along * sinPitch + kWheelsetHeight * cosPitch,
                             bogie.z + along * forwardZ + kWheelsetHeight * upZ, bogie.angle, roll,
                             bogie.pitch});
        }
    }
}

/**
 * @brief Place un point local d'une caisse dans le monde, dans son repère incliné.
 *
 * Repère du modèle : X à droite, Y en haut, avant vers -Z. L'avant monde vaut (sin a cos p,
 * sin p, -cos a cos p), le haut (-sin a sin p, cos p, cos a sin p) et la droite (cos a, 0, sin a).
 * @param body Pose de l'origine de la caisse.
 * @param x Abscisse locale (droite).
 * @param y Hauteur locale.
 * @param z Ordonnée locale (arrière positive).
 * @param model Modèle de la pièce placée.
 * @param roll Roulis de la pièce autour de son axe X local, en radians.
 * @return Pièce orientée comme la caisse.
 */
core::VehicleInstance placeOnBody(const WorldPose &body, double x, double y, double z,
                                  std::string_view model, double roll) {
    const double cosA = std::cos(body.angle);
    const double sinA = std::sin(body.angle);
    const double cosP = std::cos(body.pitch);
    const double sinP = std::sin(body.pitch);
    return {model,
            body.x + x * cosA - y * sinA * sinP - z * sinA * cosP,
            body.y + y * cosP - z * sinP,
            body.z + x * sinA + y * cosA * sinP + z * cosA * cosP,
            body.angle,
            roll,
            body.pitch};
}

/**
 * @brief Ajoute un angle de roulis à un angle réduit, en restant dans [0, 2 pi).
 * @param angle Angle courant, dans [0, 2 pi).
 * @param delta Rotation ajoutée, en radians, signée.
 * @return Angle réduit.
 */
double addTurn(double angle, double delta) {
    double result = std::fmod(angle + delta, kFullTurn);
    if (result < 0.0) {
        result += kFullTurn;
    }
    return result;
}

/**
 * @brief Retrouve le port voisin d'un port par les raccords externes du graphe.
 * @param network Graphe des raccords du circuit.
 * @param rail Instance dont le port est connu.
 * @param port Identifiant local du port.
 * @return Port situé de l'autre côté du raccord, ou nullptr pour une extrémité libre.
 */
const railway::PortReference *findNeighbour(const railway::RailNetwork &network,
                                            core::InstanceId rail, std::string_view port) {
    for (const auto &edge : network.edges) {
        if (edge.kind != railway::RailEdgeKind::External) {
            continue;
        }
        if (edge.first.rail == rail && edge.first.port == port) {
            return &edge.second;
        }
        if (edge.second.rail == rail && edge.second.port == port) {
            return &edge.first;
        }
    }
    return nullptr;
}

/**
 * @brief Choisit la route empruntée en entrant dans une pièce par un port.
 *
 * Plusieurs routes partent de la pointe d'un aiguillage : une route déjà couverte par le train
 * est prioritaire, sinon celle de l'état demandé est retenue. En talon, une seule route touche
 * le port : elle est suivie quel que soit l'état.
 * @param piece Pièce franchie.
 * @param rail Instance franchie, pour reconnaître les routes couvertes par le train.
 * @param port Identifiant du port d'entrée.
 * @param state État de l'aiguillage, ou chaîne vide pour une pièce fixe.
 * @param held Routes couvertes par le train.
 * @return Curseur à la distance zéro de la route retenue, instance non renseignée ; absence si
 *         aucune route ne touche ce port.
 */
std::optional<TrackCursor> enterPiece(const railway::CatalogPiece &piece, core::InstanceId rail,
                                      std::string_view port, std::string_view state,
                                      std::span<const OccupiedRoute> held) {
    std::optional<std::size_t> first;
    std::optional<std::size_t> chosen;
    for (std::size_t index = 0; index < piece.routes.size(); ++index) {
        const auto &route = piece.routes[index];
        if (route.from != port && route.to != port) {
            continue;
        }
        const auto same = [&](const OccupiedRoute &known) {
            return known.rail == rail && known.route == index;
        };
        if (std::ranges::any_of(held, same)) {
            chosen = index;
            break;
        }
        if (!first) {
            first = index;
        }
        if (!chosen && (state.empty() || route.state == state)) {
            chosen = index;
        }
    }
    if (!chosen) {
        chosen = first;
    }
    if (!chosen) {
        return std::nullopt;
    }
    const auto direction = piece.routes[*chosen].from == port ? railway::TravelDirection::Forward
                                                              : railway::TravelDirection::Reverse;
    return TrackCursor{{}, *chosen, direction, 0.0};
}

/** @brief Portion d'une route parcourue par un curseur pendant une avance. */
struct WalkSegment {
    /** @brief Instance de rail parcourue. */
    tinytracks::core::InstanceId rail;
    /** @brief Indice de la route dans la pièce. */
    std::size_t route{};
    /** @brief Sens de parcours de la route. */
    tinytracks::railway::TravelDirection direction{tinytracks::railway::TravelDirection::Forward};
    /** @brief Longueur totale de la route, en unités. */
    double length{};
    /** @brief Distance de départ sur la route, dans le sens de parcours. */
    double begin{};
    /** @brief Distance d'arrivée sur la route, dans le sens de parcours, supérieure ou égale. */
    double end{};
    /** @brief Distance déjà parcourue avant ce segment depuis le départ de l'avance. */
    double offset{};
};

/**
 * @brief Convertit une distance mesurée dans le sens de parcours en distance Forward.
 * @param segment Segment parcouru (sens et longueur de la route).
 * @param distance Distance dans le sens de parcours.
 * @return Distance depuis le début de la route dans le sens Forward.
 */
double forwardParameter(const WalkSegment &segment, double distance) noexcept {
    return segment.direction == tinytracks::railway::TravelDirection::Forward
               ? distance
               : segment.length - distance;
}

/**
 * @brief Avance un curseur d'une distance positive ou nulle, de route en route, en signalant
 *        chaque portion de route parcourue.
 * @tparam Visitor Appelable recevant un const WalkSegment &.
 * @param cursor Curseur modifié en place.
 * @param delta Distance à parcourir, positive ou nulle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param held Routes couvertes par le train, prioritaires sur la position commandée.
 * @param visit Appelé pour chaque portion de route parcourue, dans l'ordre du parcours.
 * @return Bilan de l'avance, ou absence si une route traversée est invalide.
 */
template <typename Visitor>
std::optional<AdvanceResult>
walkForward(TrackCursor &cursor, double delta, const railway::RailCatalog &catalog,
            const railway::PlacedRailList &rails, const railway::RailNetwork &network,
            const railway::TurnoutBoard *turnouts, std::span<const OccupiedRoute> held,
            Visitor &&visit) {
    AdvanceResult result;
    double remaining = delta;
    for (std::size_t pieces = 0; pieces < kMaxPiecesPerAdvance; ++pieces) {
        const auto resolved = resolveCursor(cursor, catalog, rails);
        if (!resolved) {
            return std::nullopt;
        }
        const double length = railway::routeLength(*resolved->route);
        const double room = std::max(0.0, length - cursor.distance);
        if (remaining <= room) {
            visit(WalkSegment{cursor.rail, cursor.route, cursor.direction, length, cursor.distance,
                              cursor.distance + remaining, result.traveled});
            cursor.distance += remaining;
            result.traveled += remaining;
            return result;
        }
        visit(WalkSegment{cursor.rail, cursor.route, cursor.direction, length, cursor.distance,
                          length, result.traveled});
        result.traveled += room;
        remaining -= room;
        cursor.distance = length;
        const bool forward = cursor.direction == railway::TravelDirection::Forward;
        const std::string &exitPort = forward ? resolved->route->to : resolved->route->from;
        const auto *neighbour = findNeighbour(network, cursor.rail, exitPort);
        if (neighbour == nullptr) {
            result.blocked = true;
            return result;
        }
        const auto *neighbourRail = rails.find(neighbour->rail);
        const auto *neighbourPiece = neighbourRail == nullptr
                                         ? nullptr
                                         : findCatalogPiece(catalog, neighbourRail->type.value);
        if (neighbourPiece == nullptr) {
            return std::nullopt;
        }
        const std::string_view state = turnouts == nullptr
                                           ? std::string_view{neighbourPiece->initialState}
                                           : turnouts->routeState(neighbour->rail, *neighbourPiece);
        auto entered = enterPiece(*neighbourPiece, neighbour->rail, neighbour->port, state, held);
        if (!entered) {
            return std::nullopt;
        }
        entered->rail = neighbour->rail;
        cursor = *entered;
    }
    // Borne atteinte (réseau pathologique) : arrêt prudent plutôt que boucle sans fin.
    result.blocked = true;
    return result;
}

/**
 * @brief Avance un curseur d'une distance positive ou nulle, de route en route.
 * @param cursor Curseur modifié en place.
 * @param delta Distance à parcourir, positive ou nulle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param held Routes couvertes par le train, prioritaires sur la position commandée.
 * @return Bilan de l'avance, ou absence si une route traversée est invalide.
 */
std::optional<AdvanceResult>
advanceForward(TrackCursor &cursor, double delta, const railway::RailCatalog &catalog,
               const railway::PlacedRailList &rails, const railway::RailNetwork &network,
               const railway::TurnoutBoard *turnouts, std::span<const OccupiedRoute> held) {
    return walkForward(cursor, delta, catalog, rails, network, turnouts, held,
                       [](const WalkSegment &) {});
}

/**
 * @brief Avance un curseur d'une distance signée et indique s'il est resté sur la voie.
 * @param cursor Curseur modifié en place en cas de succès.
 * @param delta Distance signée, en unités.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param held Routes prioritaires.
 * @return Vrai si toute la distance a été parcourue sans bout de voie.
 */
bool advanceFully(TrackCursor &cursor, double delta, const railway::RailCatalog &catalog,
                  const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                  const railway::TurnoutBoard *turnouts, std::span<const OccupiedRoute> held) {
    const auto moved = advanceCursor(cursor, delta, catalog, rails, network, turnouts, held);
    return moved && !moved->blocked;
}

/** @brief Tolérance des comparaisons de distances le long de la voie, en unités. */
constexpr double kTrackEpsilon{1e-6};

/**
 * @brief Calcule le point d'entrée d'une portion occupée dans un segment parcouru.
 * @param segment Segment parcouru depuis un tampon.
 * @param span Portion occupée par un autre convoi, sur la même route.
 * @return Distance depuis le départ du parcours et distance Forward du point d'entrée, ou absence
 *         si la portion ne touche pas le segment.
 */
std::optional<std::pair<double, double>> spanEntry(const WalkSegment &segment,
                                                   const TrackSpan &span) noexcept {
    if (span.rail != segment.rail || span.route != segment.route) {
        return std::nullopt;
    }
    const double p0 = forwardParameter(segment, segment.begin);
    const double p1 = forwardParameter(segment, segment.end);
    if (segment.direction == railway::TravelDirection::Forward) {
        if (span.to < p0 - kTrackEpsilon || span.from > p1 + kTrackEpsilon) {
            return std::nullopt;
        }
        const double entry = std::max(span.from, p0);
        return std::pair{segment.offset + std::max(0.0, entry - p0), entry};
    }
    if (span.from > p0 + kTrackEpsilon || span.to < p1 - kTrackEpsilon) {
        return std::nullopt;
    }
    const double entry = std::min(span.to, p0);
    return std::pair{segment.offset + std::max(0.0, p0 - entry), entry};
}

} // namespace

/**
 * @brief Indique si un modèle de matériel roulant est une caisse : locomotive, tender ou wagon.
 * @param model Identifiant du modèle.
 * @return Vrai pour une caisse ; faux pour les bogies, essieux et pièces mobiles.
 */
bool isBodyModel(std::string_view model) noexcept {
    return isLocomotiveModel(model) || model == kTenderModelId || model == kWagonModelId ||
           model == "wagon_open" ||
           std::ranges::find(kExtraWagonModelIds, model) != kExtraWagonModelIds.end();
}

/**
 * @brief Indique si un modèle de matériel roulant est la caisse d'une locomotive.
 * @param model Identifiant du modèle.
 * @return Vrai pour la diesel et la vapeur.
 */
bool isLocomotiveModel(std::string_view model) noexcept {
    return model == kLocomotiveModelId || model == kSteamLocomotiveModelId;
}

/**
 * @brief Retrouve le rail et la route désignés par un curseur.
 * @param cursor Curseur à résoudre.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Rail et route, ou absence si l'instance, son type ou la route n'existent plus.
 */
std::optional<ResolvedRoute> resolveCursor(const TrackCursor &cursor,
                                           const railway::RailCatalog &catalog,
                                           const railway::PlacedRailList &rails) {
    const auto *rail = rails.find(cursor.rail);
    if (rail == nullptr) {
        return std::nullopt;
    }
    const auto *piece = findCatalogPiece(catalog, rail->type.value);
    if (piece == nullptr || cursor.route >= piece->routes.size()) {
        return std::nullopt;
    }
    return ResolvedRoute{rail, &piece->routes[cursor.route]};
}

/**
 * @brief Inverse un curseur : même point de la voie, sens opposé.
 * @param cursor Curseur à inverser.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Curseur de distance longueur - distance et de sens opposé, ou absence si invalide.
 */
std::optional<TrackCursor> reverseCursor(const TrackCursor &cursor,
                                         const railway::RailCatalog &catalog,
                                         const railway::PlacedRailList &rails) {
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved) {
        return std::nullopt;
    }
    TrackCursor result = cursor;
    result.distance = std::max(0.0, railway::routeLength(*resolved->route) - cursor.distance);
    result.direction = cursor.direction == railway::TravelDirection::Forward
                           ? railway::TravelDirection::Reverse
                           : railway::TravelDirection::Forward;
    return result;
}

/**
 * @brief Avance un curseur le long de la voie, d'une route à la suivante.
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
std::optional<AdvanceResult>
advanceCursor(TrackCursor &cursor, double delta, const railway::RailCatalog &catalog,
              const railway::PlacedRailList &rails, const railway::RailNetwork &network,
              const railway::TurnoutBoard *turnouts, std::span<const OccupiedRoute> held) {
    if (!std::isfinite(delta)) {
        return std::nullopt;
    }
    if (delta >= 0.0) {
        TrackCursor work = cursor;
        const auto result = advanceForward(work, delta, catalog, rails, network, turnouts, held);
        if (result) {
            cursor = work;
        }
        return result;
    }
    auto work = reverseCursor(cursor, catalog, rails);
    if (!work) {
        return std::nullopt;
    }
    const auto result = advanceForward(*work, -delta, catalog, rails, network, turnouts, held);
    if (!result) {
        return std::nullopt;
    }
    const auto restored = reverseCursor(*work, catalog, rails);
    if (!restored) {
        return std::nullopt;
    }
    cursor = *restored;
    return result;
}

/**
 * @brief Calcule la position et la direction monde d'un curseur.
 * @param cursor Curseur à échantillonner.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Pose monde dans le sens du curseur, ou absence si le curseur est invalide.
 */
std::optional<WorldPose> sampleCursor(const TrackCursor &cursor,
                                      const railway::RailCatalog &catalog,
                                      const railway::PlacedRailList &rails) {
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved) {
        return std::nullopt;
    }
    const auto sample = railway::sampleRouteWorld(*resolved->route, resolved->rail->pose,
                                                  cursor.distance, cursor.direction);
    if (!sample) {
        return std::nullopt;
    }
    return WorldPose{sample->point.x, sample->point.z, sample->angle, sample->y, sample->pitch};
}

/**
 * @brief Indique si un véhicule est une locomotive.
 * @param kind Véhicule.
 * @return Vrai pour la diesel et la vapeur.
 */
bool isLocomotive(VehicleKind kind) noexcept {
    return kind == VehicleKind::Diesel || kind == VehicleKind::Steam;
}

/**
 * @brief Distance entre le centre de référence d'un véhicule et son tampon avant.
 * @param kind Véhicule.
 * @return Longueur en unités.
 */
double vehicleFrontReach(VehicleKind kind) noexcept {
    switch (kind) {
    case VehicleKind::Diesel:
        return kTrainHalfLength;
    case VehicleKind::Steam:
        return kSteamHalfLength;
    case VehicleKind::ContainerWagon:
    case VehicleKind::TankWagon:
    case VehicleKind::CoalWagon:
    case VehicleKind::Coach:
        break;
    }
    return kWagonHalfLength;
}

/**
 * @brief Distance entre le centre de référence d'un véhicule et son tampon arrière.
 * @param kind Véhicule.
 * @return Longueur en unités ; bout du tender pour la vapeur.
 */
double vehicleRearReach(VehicleKind kind) noexcept {
    switch (kind) {
    case VehicleKind::Diesel:
        return kTrainHalfLength;
    case VehicleKind::Steam:
        return Train::tenderDistance() + kTenderHalfLength;
    case VehicleKind::ContainerWagon:
    case VehicleKind::TankWagon:
    case VehicleKind::CoalWagon:
    case VehicleKind::Coach:
        break;
    }
    return kWagonHalfLength;
}

/**
 * @brief Nombre de pièces dessinées d'un véhicule.
 * @param kind Véhicule.
 * @return Nombre de pièces, tender compris pour la vapeur.
 */
std::size_t vehiclePartCount(VehicleKind kind) noexcept {
    return kind == VehicleKind::Steam ? kSteamLocomotiveParts + kTenderPartCount : kTrainPartCount;
}

/**
 * @brief Donne la clé stable d'un véhicule.
 * @param kind Véhicule.
 * @return Clé ASCII de la forme stock.<nom>.
 */
std::string_view vehicleKey(VehicleKind kind) noexcept {
    switch (kind) {
    case VehicleKind::Diesel:
        return "stock.diesel";
    case VehicleKind::Steam:
        return "stock.steam";
    case VehicleKind::ContainerWagon:
        return "stock.wagon_container";
    case VehicleKind::TankWagon:
        return "stock.wagon_tank";
    case VehicleKind::CoalWagon:
        return "stock.wagon_coal";
    case VehicleKind::Coach:
        return "stock.coach";
    }
    return "stock.wagon_container";
}

/**
 * @brief Donne le modèle de la caisse d'un véhicule.
 * @param kind Véhicule.
 * @return Identifiant du modèle.
 */
std::string_view vehicleBodyModel(VehicleKind kind) noexcept {
    switch (kind) {
    case VehicleKind::Diesel:
        return kLocomotiveModelId;
    case VehicleKind::Steam:
        return kSteamLocomotiveModelId;
    case VehicleKind::ContainerWagon:
        return kWagonModelId;
    case VehicleKind::TankWagon:
        return kTankWagonModelId;
    case VehicleKind::CoalWagon:
        return kCoalWagonModelId;
    case VehicleKind::Coach:
        return kCoachModelId;
    }
    return kWagonModelId;
}

/**
 * @brief Convertit une locomotive enregistrée en véhicule posable.
 * @param kind Locomotive diesel ou vapeur.
 * @return Véhicule correspondant.
 */
VehicleKind locomotiveVehicle(LocomotiveKind kind) noexcept {
    return kind == LocomotiveKind::Steam ? VehicleKind::Steam : VehicleKind::Diesel;
}

/**
 * @brief Compose les pièces d'un véhicule posé sur une voie droite, centre à l'origine.
 * @param kind Véhicule.
 * @return Pièces dans l'ordre de Train::vehicleInstances, roues au repos.
 */
std::vector<core::VehicleInstance> showcaseParts(VehicleKind kind) {
    std::vector<core::VehicleInstance> parts;
    const WorldPose body{};
    if (kind == VehicleKind::Steam) {
        parts.push_back({kSteamLocomotiveModelId, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0});
        for (const double z : kSteamDriverZ) {
            parts.push_back(
                placeOnBody(body, 0.0, kSteamDriverAxleHeight, z, kSteamDriverModelId, 0.0));
        }
        parts.push_back(
            placeOnBody(body, 0.0, kSteamPonyAxleHeight, kSteamPonyZ, kSteamPonyModelId, 0.0));
        for (const auto &rod : steamRods(0.0)) {
            parts.push_back(placeOnBody(body, rod.x, rod.y, rod.z, rod.model, rod.roll));
        }
        const WorldPose box{0.0, Train::tenderDistance(), 0.0, 0.0, 0.0};
        parts.push_back({kTenderModelId, box.x, box.y, box.z, 0.0, 0.0, 0.0});
        for (const double z : {-kTenderAxleOffset, kTenderAxleOffset}) {
            parts.push_back(placeOnBody(box, 0.0, kWheelsetHeight, z, kTenderWheelsetModelId, 0.0));
        }
        return parts;
    }
    const double offset = kind == VehicleKind::Diesel ? kTrainBogieOffset : kWagonBogieOffset;
    // Cap nul : l'avant est vers -Z, le bogie avant à z = -offset.
    const TrainPlacement poses{body, {0.0, -offset, 0.0, 0.0, 0.0}, {0.0, offset, 0.0, 0.0, 0.0}};
    parts.push_back({vehicleBodyModel(kind), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0});
    parts.push_back({kBogieModelId, 0.0, 0.0, -offset, 0.0, 0.0, 0.0});
    parts.push_back({kBogieModelId, 0.0, 0.0, offset, 0.0, 0.0, 0.0});
    appendWheelsets(parts, poses, 0.0);
    return parts;
}

/**
 * @brief Distance entre le centre du premier véhicule d'un groupe et celui d'un autre.
 * @param vehicles Véhicules de l'avant vers l'arrière.
 * @param index Rang du véhicule, borné au dernier.
 * @return Longueur en unités.
 */
double consistOffset(std::span<const Vehicle> vehicles, std::size_t index) noexcept {
    double offset = 0.0;
    const std::size_t last = std::min(index, vehicles.empty() ? 0 : vehicles.size() - 1);
    for (std::size_t current = 0; current < last; ++current) {
        const auto &ahead = vehicles[current];
        const auto &behind = vehicles[current + 1];
        const double rear =
            ahead.reversed ? vehicleFrontReach(ahead.kind) : vehicleRearReach(ahead.kind);
        const double front =
            behind.reversed ? vehicleRearReach(behind.kind) : vehicleFrontReach(behind.kind);
        offset += rear + kCouplingGap + front;
    }
    return offset;
}

/**
 * @brief Compose les pièces d'un groupe de véhicules alignés en ligne droite.
 * @param vehicles Véhicules de l'avant vers l'arrière.
 * @param x Abscisse monde du centre du premier véhicule.
 * @param y Hauteur monde de la voie fictive.
 * @param z Ordonnée monde du centre du premier véhicule.
 * @param yaw Cap de l'avant du groupe, en radians.
 * @return Pièces de tous les véhicules.
 */
std::vector<core::VehicleInstance> groupShowcase(std::span<const Vehicle> vehicles, double x,
                                                 double y, double z, double yaw) {
    std::vector<core::VehicleInstance> parts;
    // Avant (sin a, -cos a) ; un point local (lx, lz), arrière vers +Z, va en
    // (x + lx cos a - lz sin a, z + lx sin a + lz cos a).
    const double cosA = std::cos(yaw);
    const double sinA = std::sin(yaw);
    for (std::size_t index = 0; index < vehicles.size(); ++index) {
        const double behind = consistOffset(vehicles, index);
        const double turn = vehicles[index].reversed ? std::numbers::pi : 0.0;
        const double cosT = std::cos(turn);
        for (auto part : showcaseParts(vehicles[index].kind)) {
            // Véhicule retourné : demi-tour autour de son centre, puis recul le long du groupe.
            const double lx = part.x * cosT;
            const double lz = part.z * cosT + behind;
            part.x = x + lx * cosA - lz * sinA;
            part.z = z + lx * sinA + lz * cosA;
            part.y += y;
            part.yaw = std::fmod(part.yaw + yaw + turn + kFullTurn, kFullTurn);
            parts.push_back(part);
        }
    }
    return parts;
}

/**
 * @brief Trouve le point des routes d'un rail le plus proche d'un point du monde.
 * @param rail Instance visée.
 * @param x Abscisse monde du point visé.
 * @param z Ordonnée monde du point visé.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Curseur Forward sur la route la plus proche, ou absence.
 */
std::optional<TrackCursor> nearestCursor(core::InstanceId rail, double x, double z,
                                         const railway::RailCatalog &catalog,
                                         const railway::PlacedRailList &rails) {
    constexpr double kSampleStep{0.05};
    const auto *placed = rails.find(rail);
    const auto *piece = placed == nullptr ? nullptr : findCatalogPiece(catalog, placed->type.value);
    if (piece == nullptr || !std::isfinite(x) || !std::isfinite(z)) {
        return std::nullopt;
    }
    std::optional<TrackCursor> best;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (std::size_t route = 0; route < piece->routes.size(); ++route) {
        const double length = railway::routeLength(piece->routes[route]);
        const auto steps = static_cast<std::size_t>(std::ceil(length / kSampleStep));
        for (std::size_t step = 0; step <= std::max<std::size_t>(steps, 1); ++step) {
            const double along = length * static_cast<double>(step) /
                                 static_cast<double>(std::max<std::size_t>(steps, 1));
            const auto sample = railway::sampleRouteWorld(piece->routes[route], placed->pose, along,
                                                          railway::TravelDirection::Forward);
            if (!sample) {
                continue;
            }
            const double distance = std::hypot(sample->point.x - x, sample->point.z - z);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = TrackCursor{rail, route, railway::TravelDirection::Forward, along};
            }
        }
    }
    return best;
}

/**
 * @brief Oriente un curseur vers une direction du sol.
 * @param cursor Curseur à orienter.
 * @param headingX Composante X de la direction voulue.
 * @param headingZ Composante Z de la direction voulue.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @return Curseur orienté, ou absence.
 */
std::optional<TrackCursor> faceCursor(const TrackCursor &cursor, double headingX, double headingZ,
                                      const railway::RailCatalog &catalog,
                                      const railway::PlacedRailList &rails) {
    const auto pose = sampleCursor(cursor, catalog, rails);
    if (!pose) {
        return std::nullopt;
    }
    const double along = std::sin(pose->angle) * headingX - std::cos(pose->angle) * headingZ;
    return along >= 0.0 ? std::optional<TrackCursor>{cursor}
                        : reverseCursor(cursor, catalog, rails);
}

/**
 * @brief Hauteur du rebond d'attelage selon le temps restant.
 * @param remaining Temps restant du rebond, en secondes.
 * @return Décalage vertical positif ou nul, en unités.
 */
double couplingBounce(double remaining) noexcept {
    if (!(remaining > 0.0) || !std::isfinite(remaining)) {
        return 0.0;
    }
    // Deux petits sauts amortis : |sin| sur deux demi-périodes, décroissance linéaire.
    const double progress = std::clamp(1.0 - remaining / kCouplingBounceSeconds, 0.0, 1.0);
    return kCouplingBounceHeight * std::abs(std::sin(kFullTurn * progress)) * (1.0 - progress);
}

/**
 * @brief Construit un convoi immobile à la position donnée.
 * @param cursor Curseur du centre du premier véhicule.
 * @param held Routes couvertes par le convoi à cette position.
 * @param vehicles Véhicules de l'avant vers l'arrière.
 * @return Aucun (constructeur).
 */
Train::Train(TrackCursor cursor, std::vector<OccupiedRoute> held,
             std::vector<Vehicle> vehicles) noexcept
    : cursor_(cursor), held_(std::move(held)), vehicles_(std::move(vehicles)) {
}

/**
 * @brief Pose un train à l'arrêt sur la première route d'un rail.
 * @param rail Instance qui porte l'arrière du train (dernier wagon), sens Forward.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param wagons Nombre de wagons porte-conteneurs, borné à kMaxWagons.
 * @param kind Locomotive de tête ; la vapeur est suivie de son tender, puis des wagons.
 * @return Train posé, ou motif du refus si la voie ne peut pas le contenir tout entier.
 */
std::expected<Train, TrainPlacementError>
Train::placeOnRail(core::InstanceId rail, const railway::RailCatalog &catalog,
                   const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                   const railway::TurnoutBoard *turnouts, std::size_t wagons, LocomotiveKind kind) {
    TrackCursor cursor{rail, 0, railway::TravelDirection::Forward, 0.0};
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    std::vector<Vehicle> vehicles{Vehicle{{}, locomotiveVehicle(kind)}};
    vehicles.resize(1 + std::min(wagons, kMaxWagons), Vehicle{{}, VehicleKind::ContainerWagon});
    // L'arrière du dernier wagon est au début de la route ; le centre de la locomotive est
    // rearReach plus loin, et son avant doit encore tenir ensuite.
    Train train(cursor, {}, std::move(vehicles));
    if (!advanceFully(cursor, train.rearReach(), catalog, rails, network, turnouts, {})) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    TrackCursor front = cursor;
    if (!advanceFully(front, train.frontReach(), catalog, rails, network, turnouts, {})) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    // Les routes couvertes sont celles du parcours qui vient de poser le train : posé sur une
    // branche non commandée d'un aiguillage, il y reste jusqu'à l'avoir quitté.
    train.cursor_ = cursor;
    train.held_ = train.occupiedRoutes(catalog, rails, network, turnouts, 0.0, 0.0);
    if (!train.allPlaced(catalog, rails, network, turnouts)) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    return train;
}

/**
 * @brief Reconstruit un train à l'arrêt depuis un curseur enregistré (P7.A).
 * @param cursor Curseur du centre de la locomotive.
 * @param held Routes que le train couvrait.
 * @param wagons Nombre de wagons porte-conteneurs, de 0 à kMaxWagons.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param kind Locomotive de tête enregistrée.
 * @return Train à l'arrêt, ou motif du refus.
 */
std::expected<Train, TrainPlacementError>
Train::restore(const TrackCursor &cursor, std::vector<OccupiedRoute> held, std::size_t wagons,
               const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
               const railway::RailNetwork &network, const railway::TurnoutBoard *turnouts,
               LocomotiveKind kind) {
    if (wagons > kMaxWagons) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    std::vector<Vehicle> vehicles{Vehicle{{}, locomotiveVehicle(kind)}};
    vehicles.resize(1 + wagons, Vehicle{{}, VehicleKind::ContainerWagon});
    return assemble(cursor, std::move(vehicles), catalog, rails, network, turnouts,
                    std::move(held));
}

/**
 * @brief Assemble un convoi à l'arrêt à partir du curseur de son premier véhicule.
 * @param front Curseur du centre du premier véhicule, orienté vers l'avant du convoi.
 * @param vehicles Véhicules de l'avant vers l'arrière, au moins un.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param held Routes prioritaires pour retrouver les branches prises, vide pour une pose.
 * @return Convoi à l'arrêt, ou motif du refus.
 */
std::expected<Train, TrainPlacementError>
Train::assemble(const TrackCursor &front, std::vector<Vehicle> vehicles,
                const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                const railway::RailNetwork &network, const railway::TurnoutBoard *turnouts,
                std::vector<OccupiedRoute> held) {
    const auto resolved = resolveCursor(front, catalog, rails);
    if (vehicles.empty() || !resolved || !std::isfinite(front.distance) || front.distance < 0.0 ||
        front.distance > railway::routeLength(*resolved->route) + kTrackEpsilon) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    // La route du curseur est prioritaire : un convoi posé sur la branche déviée d'un aiguillage
    // y reste quand le parcours d'un tampon à l'autre traverse la pointe.
    const OccupiedRoute own{front.rail, front.route};
    if (std::ranges::none_of(held, [&own](const OccupiedRoute &known) {
            return known.rail == own.rail && known.route == own.route;
        })) {
        held.push_back(own);
    }
    Train train(front, std::move(held), std::move(vehicles));
    // Les routes enregistrées guident le parcours d'un tampon à l'autre, puis sont recalculées.
    train.held_ = train.occupiedRoutes(catalog, rails, network, turnouts, 0.0, 0.0);
    if (!train.allPlaced(catalog, rails, network, turnouts)) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    return train;
}

/**
 * @brief Augmente la vitesse de consigne d'un pas, dans la limite de la vitesse maximale.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::accelerate() noexcept {
    if (hasLocomotive()) {
        targetSpeed_ = std::min(kTrainMaxSpeed, targetSpeed_ + kTrainSpeedStep);
    }
}

/**
 * @brief Diminue la vitesse de consigne d'un pas ; elle peut devenir négative (recul).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::decelerate() noexcept {
    if (hasLocomotive()) {
        targetSpeed_ = std::max(-kTrainMaxSpeed, targetSpeed_ - kTrainSpeedStep);
    }
}

/**
 * @brief Met la vitesse de consigne à zéro.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::stop() noexcept {
    targetSpeed_ = 0.0;
}

/**
 * @brief Arrête le convoi aussitôt.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::halt() noexcept {
    speed_ = 0.0;
    targetSpeed_ = 0.0;
}

/**
 * @brief Remplace la vitesse et la consigne.
 * @param speed Vitesse signée, en unités par seconde.
 * @param target Consigne signée.
 * @return Aucun (void).
 */
void Train::setMotion(double speed, double target) noexcept {
    const auto bounded = [](double value) {
        return std::isfinite(value) ? std::clamp(value, -kTrainMaxSpeed, kTrainMaxSpeed) : 0.0;
    };
    speed_ = bounded(speed);
    targetSpeed_ = hasLocomotive() ? bounded(target) : 0.0;
}

/**
 * @brief Reprend la distance parcourue d'un convoi d'origine.
 * @param distance Distance totale, en unités.
 * @return Aucun (void).
 */
void Train::setOdometer(double distance) noexcept {
    odometer_ = std::isfinite(distance) ? std::max(0.0, distance) : 0.0;
}

/**
 * @brief Attribue un identifiant aux véhicules qui n'en ont pas encore.
 * @param next Prochain identifiant libre, incrémenté à chaque attribution.
 * @return Aucun (void).
 */
void Train::nameVehicles(std::uint64_t &next) noexcept {
    for (auto &vehicle : vehicles_) {
        if (!vehicle.id.valid()) {
            vehicle.id = core::InstanceId{next++};
        }
    }
}

/**
 * @brief Avance le train seul sur la voie d'un pas de temps.
 * @param dt Durée du pas en secondes, finie et positive ou nulle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Faux si la voie sous le train n'existe plus.
 */
bool Train::step(double dt, const railway::RailCatalog &catalog,
                 const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                 const railway::TurnoutBoard *turnouts) {
    if (!std::isfinite(dt) || dt < 0.0) {
        return placement(catalog, rails, network, turnouts).has_value();
    }
    updateSpeed(dt);
    return move(speed_ * dt, catalog, rails, network, turnouts, {}).valid;
}

/**
 * @brief Rapproche la vitesse de la consigne pendant un pas et fait vieillir les rebonds.
 * @param dt Durée du pas en secondes, finie et positive ou nulle.
 * @return Aucun (void).
 */
void Train::updateSpeed(double dt) noexcept {
    if (!std::isfinite(dt) || dt < 0.0) {
        return;
    }
    if (!hasLocomotive()) {
        targetSpeed_ = 0.0;
    }
    const double maxChange = kTrainAcceleration * dt;
    speed_ += std::clamp(targetSpeed_ - speed_, -maxChange, maxChange);
    for (auto &vehicle : vehicles_) {
        vehicle.bounce = std::max(0.0, vehicle.bounce - dt);
    }
}

/**
 * @brief Déplace le convoi le long de la voie.
 * @param distance Distance signée demandée, en unités.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param obstacles Portions de voie occupées par les autres convois.
 * @return Bilan du déplacement.
 */
MoveReport Train::move(double distance, const railway::RailCatalog &catalog,
                       const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                       const railway::TurnoutBoard *turnouts,
                       std::span<const ObstacleSpan> obstacles) {
    MoveReport report;
    if (!std::isfinite(distance)) {
        report.valid = false;
        return report;
    }
    const double sign = distance < 0.0 ? -1.0 : 1.0;
    double allowed = std::abs(distance);
    if (allowed > 0.0) {
        // L'extrémité qui mène est sondée depuis le centre du premier véhicule, à sa distance
        // plus le déplacement : le tampon avant en marche avant, le tampon arrière en marche
        // arrière. Si la voie s'y interrompt, le convoi s'arrête au bout.
        const double reach = sign > 0.0 ? frontReach() : rearReach();
        TrackCursor probe = cursor_;
        const auto probed = advanceCursor(probe, sign * (reach + allowed), catalog, rails, network,
                                          turnouts, held_);
        if (!probed) {
            report.valid = false;
            return report;
        }
        if (probed->blocked) {
            allowed = std::max(0.0, probed->traveled - reach);
            report.trackEnd = true;
        }
        if (!obstacles.empty()) {
            const auto hit = scan(sign > 0.0, allowed + kCouplingGap + kTrackEpsilon, catalog,
                                  rails, network, turnouts, obstacles);
            if (hit && hit->distance - kCouplingGap <= allowed + kTrackEpsilon) {
                allowed = std::clamp(hit->distance - kCouplingGap, 0.0, allowed);
                report.contact = hit;
                report.trackEnd = false;
            }
        }
    }
    if (report.trackEnd) {
        halt();
    }
    if (allowed > 0.0) {
        const auto moved =
            advanceCursor(cursor_, sign * allowed, catalog, rails, network, turnouts, held_);
        if (!moved) {
            report.valid = false;
            return report;
        }
        odometer_ += moved->traveled;
        report.moved = sign * moved->traveled;
        // Chaque rayon de roue a son angle réduit : une mise à l'échelle d'un angle déjà réduit
        // sauterait à chaque tour. Un véhicule retourné roule dans l'autre sens.
        for (auto &vehicle : vehicles_) {
            const double along = (vehicle.reversed ? -1.0 : 1.0) * report.moved;
            vehicle.roll = addTurn(vehicle.roll, along / kWheelRadius);
            vehicle.driver = addTurn(vehicle.driver, along / kSteamDriverRadius);
            vehicle.pony = addTurn(vehicle.pony, along / kSteamPonyRadius);
            vehicle.travel += moved->traveled;
        }
    }
    // Un bogie hors voie (rail retiré sous un wagon, par exemple) rend le convoi invalide.
    if (!allPlaced(catalog, rails, network, turnouts)) {
        report.valid = false;
        return report;
    }
    // Les routes couvertes suivent le train : une pièce quittée par le tampon arrière est oubliée.
    if (report.moved != 0.0) {
        held_ = occupiedRoutes(catalog, rails, network, turnouts, 0.0, 0.0);
    }
    return report;
}

/**
 * @brief Cherche le premier obstacle le long de la voie au-delà d'un tampon extrême.
 * @param ahead Vrai pour sonder devant le tampon avant, faux derrière le tampon arrière.
 * @param maxDistance Distance de recherche, en unités, positive.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param obstacles Portions de voie occupées par les autres convois.
 * @return Obstacle le plus proche, ou absence.
 */
std::optional<ObstacleHit>
Train::scan(bool ahead, double maxDistance, const railway::RailCatalog &catalog,
            const railway::PlacedRailList &rails, const railway::RailNetwork &network,
            const railway::TurnoutBoard *turnouts, std::span<const ObstacleSpan> obstacles) const {
    if (obstacles.empty() || !std::isfinite(maxDistance) || maxDistance < 0.0) {
        return std::nullopt;
    }
    TrackCursor start = cursor_;
    if (!advanceFully(start, ahead ? frontReach() - kTrackEpsilon : -(rearReach() - kTrackEpsilon),
                      catalog, rails, network, turnouts, held_)) {
        return std::nullopt;
    }
    if (!ahead) {
        const auto turned = reverseCursor(start, catalog, rails);
        if (!turned) {
            return std::nullopt;
        }
        start = *turned;
    }
    // Le départ est reculé de la tolérance vers l'intérieur : un obstacle collé au tampon est vu
    // à la distance zéro ; on la retranche des distances trouvées.
    std::optional<ObstacleHit> best;
    const auto visit = [&](const WalkSegment &segment) {
        for (const auto &obstacle : obstacles) {
            const auto entry = spanEntry(segment, obstacle.span);
            if (!entry) {
                continue;
            }
            const double distance = std::max(0.0, entry->first - kTrackEpsilon);
            if (!best || distance < best->distance) {
                best = ObstacleHit{
                    obstacle.owner, distance, {segment.rail, segment.route, entry->second}};
            }
        }
    };
    if (!walkForward(start, maxDistance + kTrackEpsilon, catalog, rails, network, turnouts, held_,
                     visit)) {
        return std::nullopt;
    }
    return best;
}

/**
 * @brief Énumère les portions de voie couvertes, du tampon arrière au tampon avant.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Une portion par route traversée ; vide si le curseur n'est plus valide.
 */
std::vector<TrackSpan> Train::footprint(const railway::RailCatalog &catalog,
                                        const railway::PlacedRailList &rails,
                                        const railway::RailNetwork &network,
                                        const railway::TurnoutBoard *turnouts) const {
    std::vector<TrackSpan> spans;
    TrackCursor rear = cursor_;
    if (!advanceFully(rear, -rearReach(), catalog, rails, network, turnouts, held_)) {
        return spans;
    }
    const auto visit = [&spans](const WalkSegment &segment) {
        if (segment.end <= segment.begin) {
            return;
        }
        const double a = forwardParameter(segment, segment.begin);
        const double b = forwardParameter(segment, segment.end);
        spans.push_back({segment.rail, segment.route, std::min(a, b), std::max(a, b)});
    };
    if (!walkForward(rear, rearReach() + frontReach(), catalog, rails, network, turnouts, held_,
                     visit)) {
        spans.clear();
    }
    return spans;
}

/**
 * @brief Donne le point de voie d'un tampon extrême.
 * @param front Vrai pour le tampon avant du convoi, faux pour le tampon arrière.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Point mesuré dans le sens Forward de sa route, ou absence hors voie.
 */
std::optional<TrackPoint> Train::bufferPoint(bool front, const railway::RailCatalog &catalog,
                                             const railway::PlacedRailList &rails,
                                             const railway::RailNetwork &network,
                                             const railway::TurnoutBoard *turnouts) const {
    TrackCursor end = cursor_;
    if (!advanceFully(end, front ? frontReach() : -rearReach(), catalog, rails, network, turnouts,
                      held_)) {
        return std::nullopt;
    }
    const auto resolved = resolveCursor(end, catalog, rails);
    if (!resolved) {
        return std::nullopt;
    }
    const double length = railway::routeLength(*resolved->route);
    const double at =
        end.direction == railway::TravelDirection::Forward ? end.distance : length - end.distance;
    return TrackPoint{end.rail, end.route, at};
}

/**
 * @brief Donne le curseur du centre d'un véhicule, orienté vers l'avant du convoi.
 * @param index Rang du véhicule.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Curseur, ou absence.
 */
std::optional<TrackCursor> Train::vehicleCursor(std::size_t index,
                                                const railway::RailCatalog &catalog,
                                                const railway::PlacedRailList &rails,
                                                const railway::RailNetwork &network,
                                                const railway::TurnoutBoard *turnouts) const {
    if (index >= vehicles_.size()) {
        return std::nullopt;
    }
    TrackCursor center = cursor_;
    // Le véhicule suit les routes déjà couvertes par le convoi : il reprend la branche prise par
    // ceux qui le précèdent à chaque aiguillage.
    if (index > 0 &&
        !advanceFully(center, -vehicleOffset(index), catalog, rails, network, turnouts, held_)) {
        return std::nullopt;
    }
    if (!resolveCursor(center, catalog, rails)) {
        return std::nullopt;
    }
    return center;
}

/**
 * @brief Donne le curseur du centre d'un véhicule orienté selon le véhicule lui-même.
 * @param index Rang du véhicule.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Curseur, ou absence hors voie.
 */
std::optional<TrackCursor> Train::facingCursor(std::size_t index,
                                               const railway::RailCatalog &catalog,
                                               const railway::PlacedRailList &rails,
                                               const railway::RailNetwork &network,
                                               const railway::TurnoutBoard *turnouts) const {
    auto center = vehicleCursor(index, catalog, rails, network, turnouts);
    if (!center || !vehicles_[index].reversed) {
        return center;
    }
    return reverseCursor(*center, catalog, rails);
}

/**
 * @brief Construit le même convoi vu depuis son autre bout.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Convoi retourné, ou absence hors voie.
 */
std::optional<Train> Train::reversed(const railway::RailCatalog &catalog,
                                     const railway::PlacedRailList &rails,
                                     const railway::RailNetwork &network,
                                     const railway::TurnoutBoard *turnouts) const {
    const auto last = vehicleCursor(vehicles_.size() - 1, catalog, rails, network, turnouts);
    const auto front = last ? reverseCursor(*last, catalog, rails) : std::nullopt;
    if (!front) {
        return std::nullopt;
    }
    std::vector<Vehicle> turned(vehicles_.rbegin(), vehicles_.rend());
    for (auto &vehicle : turned) {
        vehicle.reversed = !vehicle.reversed;
    }
    Train result(*front, held_, std::move(turned));
    result.speed_ = -speed_;
    result.targetSpeed_ = -targetSpeed_;
    result.odometer_ = odometer_;
    return result;
}

/**
 * @brief Lance le petit rebond d'attelage d'un véhicule.
 * @param index Rang du véhicule.
 * @return Aucun (void).
 */
void Train::startBounce(std::size_t index) noexcept {
    if (index < vehicles_.size()) {
        vehicles_[index].bounce = kCouplingBounceSeconds;
    }
}

/**
 * @brief Calcule les poses monde du premier véhicule.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Poses, ou absence si un bogie n'est plus sur la voie.
 */
std::optional<TrainPlacement> Train::placement(const railway::RailCatalog &catalog,
                                               const railway::PlacedRailList &rails,
                                               const railway::RailNetwork &network,
                                               const railway::TurnoutBoard *turnouts) const {
    return vehiclePose(0, catalog, rails, network, turnouts);
}

/**
 * @brief Calcule les poses monde de la caisse et des points d'appui d'un véhicule.
 * @param index Rang du véhicule.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Poses, ou absence.
 */
std::optional<TrainPlacement> Train::vehiclePose(std::size_t index,
                                                 const railway::RailCatalog &catalog,
                                                 const railway::PlacedRailList &rails,
                                                 const railway::RailNetwork &network,
                                                 const railway::TurnoutBoard *turnouts) const {
    const auto center = facingCursor(index, catalog, rails, network, turnouts);
    if (!center) {
        return std::nullopt;
    }
    switch (vehicles_[index].kind) {
    case VehicleKind::Steam:
        return steamPlacement(*center, catalog, rails, network, turnouts);
    case VehicleKind::Diesel:
        return vehiclePlacement(*center, kTrainBogieOffset, catalog, rails, network, turnouts);
    case VehicleKind::ContainerWagon:
    case VehicleKind::TankWagon:
    case VehicleKind::CoalWagon:
    case VehicleKind::Coach:
        break;
    }
    return vehiclePlacement(*center, kWagonBogieOffset, catalog, rails, network, turnouts);
}

/**
 * @brief Place la caisse rigide de la vapeur d'après ses essieux moteurs avant et arrière.
 * @param center Curseur du centre de la locomotive, orienté selon elle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Caisse et essieux avant et arrière sur la voie, ou absence hors voie.
 */
std::optional<TrainPlacement> Train::steamPlacement(const TrackCursor &center,
                                                    const railway::RailCatalog &catalog,
                                                    const railway::PlacedRailList &rails,
                                                    const railway::RailNetwork &network,
                                                    const railway::TurnoutBoard *turnouts) const {
    TrackCursor front = center;
    TrackCursor rear = center;
    if (!advanceFully(front, -kSteamDriverZ.front(), catalog, rails, network, turnouts, held_) ||
        !advanceFully(rear, -kSteamDriverZ.back(), catalog, rails, network, turnouts, held_)) {
        return std::nullopt;
    }
    const auto frontPose = sampleCursor(front, catalog, rails);
    const auto rearPose = sampleCursor(rear, catalog, rails);
    if (!frontPose || !rearPose) {
        return std::nullopt;
    }
    const double dx = frontPose->x - rearPose->x;
    const double dz = frontPose->z - rearPose->z;
    double angle = std::atan2(dx, -dz);
    if (angle < 0.0) {
        angle += kFullTurn;
    }
    const double pitch = std::atan2(frontPose->y - rearPose->y, std::hypot(dx, dz));
    // Le milieu de la corde est à la cote locale du milieu des essieux extrêmes ; l'origine de la
    // caisse est sur la même corde, à la distance rigide qui les sépare dans le modèle.
    const double middleZ = (kSteamDriverZ.front() + kSteamDriverZ.back()) * 0.5;
    const WorldPose middle{(frontPose->x + rearPose->x) * 0.5, (frontPose->z + rearPose->z) * 0.5,
                           angle, (frontPose->y + rearPose->y) * 0.5, pitch};
    const auto origin = placeOnBody(middle, 0.0, 0.0, -middleZ, {}, 0.0);
    return TrainPlacement{{origin.x, origin.z, angle, origin.y, pitch}, *frontPose, *rearPose};
}

/**
 * @brief Calcule la pose du tender d'une vapeur d'après le curseur de son centre.
 * @param center Curseur du centre de la locomotive, orienté selon elle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Caisse et essieux du tender, ou absence hors voie.
 */
std::optional<TrainPlacement> Train::tenderAt(const TrackCursor &center,
                                              const railway::RailCatalog &catalog,
                                              const railway::PlacedRailList &rails,
                                              const railway::RailNetwork &network,
                                              const railway::TurnoutBoard *turnouts) const {
    TrackCursor box = center;
    if (!advanceFully(box, -tenderDistance(), catalog, rails, network, turnouts, held_)) {
        return std::nullopt;
    }
    return vehiclePlacement(box, kTenderAxleOffset, catalog, rails, network, turnouts);
}

/**
 * @brief Calcule les poses monde du tender de la première vapeur.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Poses, ou absence sans vapeur ou hors voie.
 */
std::optional<TrainPlacement> Train::tenderPlacement(const railway::RailCatalog &catalog,
                                                     const railway::PlacedRailList &rails,
                                                     const railway::RailNetwork &network,
                                                     const railway::TurnoutBoard *turnouts) const {
    const auto steam = std::ranges::find(vehicles_, VehicleKind::Steam, &Vehicle::kind);
    if (steam == vehicles_.end()) {
        return std::nullopt;
    }
    const auto index = static_cast<std::size_t>(steam - vehicles_.begin());
    const auto center = facingCursor(index, catalog, rails, network, turnouts);
    if (!center) {
        return std::nullopt;
    }
    return tenderAt(*center, catalog, rails, network, turnouts);
}

/**
 * @brief Calcule les poses monde de la caisse et des bogies d'un wagon.
 * @param index Rang du wagon derrière le premier véhicule, à partir de 0.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Poses, ou absence.
 */
std::optional<TrainPlacement> Train::wagonPlacement(std::size_t index,
                                                    const railway::RailCatalog &catalog,
                                                    const railway::PlacedRailList &rails,
                                                    const railway::RailNetwork &network,
                                                    const railway::TurnoutBoard *turnouts) const {
    if (index + 1 >= vehicles_.size()) {
        return std::nullopt;
    }
    return vehiclePose(index + 1, catalog, rails, network, turnouts);
}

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
std::optional<TrainPlacement> Train::vehiclePlacement(const TrackCursor &center, double bogieOffset,
                                                      const railway::RailCatalog &catalog,
                                                      const railway::PlacedRailList &rails,
                                                      const railway::RailNetwork &network,
                                                      const railway::TurnoutBoard *turnouts) const {
    TrackCursor front = center;
    TrackCursor rear = center;
    if (!advanceFully(front, bogieOffset, catalog, rails, network, turnouts, held_) ||
        !advanceFully(rear, -bogieOffset, catalog, rails, network, turnouts, held_)) {
        return std::nullopt;
    }
    const auto frontPose = sampleCursor(front, catalog, rails);
    const auto rearPose = sampleCursor(rear, catalog, rails);
    if (!frontPose || !rearPose) {
        return std::nullopt;
    }
    // Direction (sin a, -cos a) : a = atan2(dx, -dz), ramené dans [0, 2 pi).
    const double dx = frontPose->x - rearPose->x;
    const double dz = frontPose->z - rearPose->z;
    double angle = std::atan2(dx, -dz);
    if (angle < 0.0) {
        angle += kFullTurn;
    }
    // La caisse repose sur ses deux bogies : sa hauteur est leur moyenne et son tangage la pente
    // de la corde qui les relie, ce qui lisse le passage d'un raccord de pente.
    const double pitch = std::atan2(frontPose->y - rearPose->y, std::hypot(dx, dz));
    return TrainPlacement{{(frontPose->x + rearPose->x) * 0.5, (frontPose->z + rearPose->z) * 0.5,
                           angle, (frontPose->y + rearPose->y) * 0.5, pitch},
                          *frontPose,
                          *rearPose};
}

/**
 * @brief Produit les pièces à dessiner, véhicule après véhicule.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Pièces, ou absence si un bogie ou un essieu n'est plus sur la voie.
 */
std::optional<std::vector<core::VehicleInstance>>
Train::vehicleInstances(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                        const railway::RailNetwork &network,
                        const railway::TurnoutBoard *turnouts) const {
    std::vector<core::VehicleInstance> parts;
    parts.reserve(kSteamLocomotiveParts + kTenderPartCount + kTrainPartCount * vehicles_.size());
    const auto part = [](std::string_view model, const WorldPose &pose) {
        return core::VehicleInstance{model, pose.x, pose.y, pose.z, pose.angle, 0.0, pose.pitch};
    };
    for (std::size_t index = 0; index < vehicles_.size(); ++index) {
        const auto &vehicle = vehicles_[index];
        const auto center = facingCursor(index, catalog, rails, network, turnouts);
        if (!center) {
            return std::nullopt;
        }
        const std::size_t first = parts.size();
        if (vehicle.kind == VehicleKind::Steam) {
            if (!appendSteamParts(parts, vehicle, *center, catalog, rails, network, turnouts)) {
                return std::nullopt;
            }
        } else {
            const auto poses = vehiclePose(index, catalog, rails, network, turnouts);
            if (!poses) {
                return std::nullopt;
            }
            parts.push_back(part(vehicleBodyModel(vehicle.kind), poses->body));
            parts.push_back(part(kBogieModelId, poses->frontBogie));
            parts.push_back(part(kBogieModelId, poses->rearBogie));
            appendWheelsets(parts, *poses, vehicle.roll);
        }
        // Rebond d'attelage : tout le véhicule saute un instant, roues comprises.
        const double lift = couplingBounce(vehicle.bounce);
        for (std::size_t item = first; item < parts.size(); ++item) {
            parts[item].y += lift;
        }
    }
    return parts;
}

/**
 * @brief Ajoute les pièces d'une locomotive à vapeur et de son tender.
 *
 * Les essieux moteurs sont fixés au châssis rigide (repère de la caisse) ; l'essieu porteur
 * suit la voie à sa cote, comme un bissel ; les essieux du tender sont fixés à sa caisse.
 * @param parts Pièces du train, complétées sur place.
 * @param vehicle Véhicule à vapeur.
 * @param center Curseur du centre de la locomotive, orienté selon elle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Faux si un essieu n'est plus sur la voie.
 */
bool Train::appendSteamParts(std::vector<core::VehicleInstance> &parts, const Vehicle &vehicle,
                             const TrackCursor &center, const railway::RailCatalog &catalog,
                             const railway::PlacedRailList &rails,
                             const railway::RailNetwork &network,
                             const railway::TurnoutBoard *turnouts) const {
    const auto loco = steamPlacement(center, catalog, rails, network, turnouts);
    const auto tender = tenderAt(center, catalog, rails, network, turnouts);
    TrackCursor pony = center;
    const auto ponyPose = advanceFully(pony, -kSteamPonyZ, catalog, rails, network, turnouts, held_)
                              ? sampleCursor(pony, catalog, rails)
                              : std::optional<WorldPose>{};
    if (!loco || !tender || !ponyPose) {
        return false;
    }
    const auto &body = loco->body;
    parts.push_back({kSteamLocomotiveModelId, body.x, body.y, body.z, body.angle, 0.0, body.pitch});
    for (const double z : kSteamDriverZ) {
        parts.push_back(
            placeOnBody(body, 0.0, kSteamDriverAxleHeight, z, kSteamDriverModelId, vehicle.driver));
    }
    parts.push_back(
        placeOnBody(*ponyPose, 0.0, kSteamPonyAxleHeight, 0.0, kSteamPonyModelId, vehicle.pony));
    // Bielles et distribution (N2.3), dans le repère du châssis rigide.
    for (const auto &rod : steamRods(vehicle.driver)) {
        parts.push_back(placeOnBody(body, rod.x, rod.y, rod.z, rod.model, rod.roll));
    }
    const auto &box = tender->body;
    parts.push_back({kTenderModelId, box.x, box.y, box.z, box.angle, 0.0, box.pitch});
    for (const double z : {-kTenderAxleOffset, kTenderAxleOffset}) {
        parts.push_back(
            placeOnBody(box, 0.0, kWheelsetHeight, z, kTenderWheelsetModelId, vehicle.roll));
    }
    return true;
}

/**
 * @brief Vérifie que tous les véhicules sont sur la voie, de tampon à tampon.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Vrai si chaque véhicule peut être placé.
 */
bool Train::allPlaced(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                      const railway::RailNetwork &network,
                      const railway::TurnoutBoard *turnouts) const {
    if (vehicles_.empty()) {
        return false;
    }
    // Les tampons extrêmes doivent être sur la voie (tolérance pour un arrêt au ras du bout).
    TrackCursor front = cursor_;
    TrackCursor rear = cursor_;
    if (!advanceFully(front, frontReach() - kTrackEpsilon, catalog, rails, network, turnouts,
                      held_) ||
        !advanceFully(rear, -(rearReach() - kTrackEpsilon), catalog, rails, network, turnouts,
                      held_)) {
        return false;
    }
    for (std::size_t index = 0; index < vehicles_.size(); ++index) {
        if (!vehiclePose(index, catalog, rails, network, turnouts)) {
            return false;
        }
        if (vehicles_[index].kind == VehicleKind::Steam) {
            const auto center = facingCursor(index, catalog, rails, network, turnouts);
            if (!center || !tenderAt(*center, catalog, rails, network, turnouts)) {
                return false;
            }
        }
    }
    return true;
}

/**
 * @brief Distance entre le centre d'un véhicule et son tampon côté avant du convoi.
 * @param vehicle Véhicule.
 * @return Longueur en unités.
 */
double Train::frontExtent(const Vehicle &vehicle) noexcept {
    return vehicle.reversed ? vehicleRearReach(vehicle.kind) : vehicleFrontReach(vehicle.kind);
}

/**
 * @brief Distance entre le centre d'un véhicule et son tampon côté arrière du convoi.
 * @param vehicle Véhicule.
 * @return Longueur en unités.
 */
double Train::rearExtent(const Vehicle &vehicle) noexcept {
    return vehicle.reversed ? vehicleFrontReach(vehicle.kind) : vehicleRearReach(vehicle.kind);
}

/**
 * @brief Distance entre le centre du premier véhicule et celui d'un autre.
 * @param index Rang du véhicule, borné au dernier.
 * @return Longueur en unités.
 */
double Train::vehicleOffset(std::size_t index) const noexcept {
    return consistOffset(vehicles_, index);
}

/**
 * @brief Expose les véhicules du convoi.
 * @param none Aucun paramètre.
 * @return Véhicules de l'avant vers l'arrière.
 */
std::span<const Vehicle> Train::vehicles() const noexcept {
    return vehicles_;
}

/**
 * @brief Recherche un véhicule par son identifiant.
 * @param id Identifiant cherché.
 * @return Rang du véhicule, ou absence.
 */
std::optional<std::size_t> Train::findVehicle(core::InstanceId id) const noexcept {
    for (std::size_t index = 0; index < vehicles_.size(); ++index) {
        if (vehicles_[index].id == id) {
            return index;
        }
    }
    return std::nullopt;
}

/**
 * @brief Indique si le convoi compte une locomotive.
 * @param none Aucun paramètre.
 * @return Vrai avec au moins une locomotive.
 */
bool Train::hasLocomotive() const noexcept {
    return leadLocomotive().has_value();
}

/**
 * @brief Donne le rang de la première locomotive.
 * @param none Aucun paramètre.
 * @return Rang depuis l'avant, ou absence.
 */
std::optional<std::size_t> Train::leadLocomotive() const noexcept {
    for (std::size_t index = 0; index < vehicles_.size(); ++index) {
        if (isLocomotive(vehicles_[index].kind)) {
            return index;
        }
    }
    return std::nullopt;
}

/**
 * @brief Retourne le nombre de véhicules qui ne sont pas des locomotives.
 * @param none Aucun paramètre.
 * @return Nombre de wagons du convoi.
 */
std::size_t Train::wagonCount() const noexcept {
    return static_cast<std::size_t>(std::ranges::count_if(
        vehicles_, [](const Vehicle &vehicle) { return !isLocomotive(vehicle.kind); }));
}

/**
 * @brief Retourne l'angle de roulis des roues motrices de la première vapeur.
 * @param none Aucun paramètre.
 * @return Angle dans [0, 2 pi), zéro sans vapeur.
 */
double Train::driverAngle() const noexcept {
    const auto steam = std::ranges::find(vehicles_, VehicleKind::Steam, &Vehicle::kind);
    return steam == vehicles_.end() ? 0.0 : steam->driver;
}

/**
 * @brief Retourne la locomotive de tête.
 * @param none Aucun paramètre.
 * @return Diesel ou vapeur ; diesel pour des wagons seuls.
 */
LocomotiveKind Train::locomotive() const noexcept {
    const auto lead = leadLocomotive();
    return lead && vehicles_[*lead].kind == VehicleKind::Steam ? LocomotiveKind::Steam
                                                               : LocomotiveKind::Diesel;
}

/**
 * @brief Distance entre le centre du premier véhicule et le tampon avant du convoi.
 * @param none Aucun paramètre.
 * @return Longueur en unités.
 */
double Train::frontReach() const noexcept {
    return vehicles_.empty() ? 0.0 : frontExtent(vehicles_.front());
}

/**
 * @brief Distance entre le centre du premier véhicule et le tampon arrière du dernier.
 * @param none Aucun paramètre.
 * @return Longueur en unités.
 */
double Train::rearReach() const noexcept {
    if (vehicles_.empty()) {
        return 0.0;
    }
    return vehicleOffset(vehicles_.size() - 1) + rearExtent(vehicles_.back());
}

/**
 * @brief Distance entre le centre du premier véhicule et celui d'un wagon.
 * @param index Rang du wagon derrière le premier véhicule, à partir de 0.
 * @return Longueur en unités.
 */
double Train::wagonDistance(std::size_t index) const noexcept {
    if (index + 1 < vehicles_.size()) {
        return vehicleOffset(index + 1);
    }
    // Au-delà du convoi : wagons porte-conteneurs supposés attelés derrière le dernier véhicule.
    const double extra = static_cast<double>(index + 2 - vehicles_.size());
    return rearReach() + kCouplingGap + kWagonHalfLength +
           (extra - 1.0) * (2.0 * kWagonHalfLength + kCouplingGap);
}

/**
 * @brief Distance entre le centre de la locomotive à vapeur et celui de son tender.
 * @param none Aucun paramètre.
 * @return Longueur en unités : demi-longueurs et écart d'attelage.
 */
double Train::tenderDistance() noexcept {
    return kSteamHalfLength + kCouplingGap + kTenderHalfLength;
}

/**
 * @brief Énumère les rails qui portent le convoi, de l'arrière vers l'avant.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param behind Marge ajoutée derrière le tampon arrière, en unités, positive ou nulle.
 * @param ahead Marge ajoutée devant le tampon avant, en unités, positive ou nulle.
 * @return Identifiants sans doublon ; au moins le rail du curseur s'il existe encore.
 */
std::vector<core::InstanceId> Train::occupiedRails(const railway::RailCatalog &catalog,
                                                   const railway::PlacedRailList &rails,
                                                   const railway::RailNetwork &network,
                                                   const railway::TurnoutBoard *turnouts,
                                                   double behind, double ahead) const {
    std::vector<core::InstanceId> result;
    if (!resolveCursor(cursor_, catalog, rails)) {
        return result;
    }
    for (const auto &route : occupiedRoutes(catalog, rails, network, turnouts, behind, ahead)) {
        if (std::ranges::find(result, route.rail) == result.end()) {
            result.push_back(route.rail);
        }
    }
    if (std::ranges::find(result, cursor_.rail) == result.end()) {
        result.push_back(cursor_.rail);
    }
    return result;
}

/**
 * @brief Énumère les routes parcourues par le convoi, de l'arrière vers l'avant.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param behind Marge ajoutée derrière le tampon arrière, en unités, positive ou nulle.
 * @param ahead Marge ajoutée devant le tampon avant, en unités, positive ou nulle.
 * @return Routes sans doublon ; vide si le curseur n'est plus valide.
 */
std::vector<OccupiedRoute> Train::occupiedRoutes(const railway::RailCatalog &catalog,
                                                 const railway::PlacedRailList &rails,
                                                 const railway::RailNetwork &network,
                                                 const railway::TurnoutBoard *turnouts,
                                                 double behind, double ahead) const {
    std::vector<OccupiedRoute> result;
    const auto remember = [&result](core::InstanceId rail, std::size_t route) {
        const auto same = [&](const OccupiedRoute &known) {
            return known.rail == rail && known.route == route;
        };
        if (std::ranges::find_if(result, same) == result.end()) {
            result.push_back({rail, route});
        }
    };
    if (!resolveCursor(cursor_, catalog, rails)) {
        return result;
    }
    const double backReach = rearReach() + (std::isfinite(behind) ? std::max(0.0, behind) : 0.0);
    const double forwardReach =
        this->frontReach() + (std::isfinite(ahead) ? std::max(0.0, ahead) : 0.0);
    TrackCursor probe = cursor_;
    const auto back = advanceCursor(probe, -backReach, catalog, rails, network, turnouts, held_);
    if (!back) {
        remember(cursor_.rail, cursor_.route);
        return result;
    }
    // Chaque route traversée du tampon arrière (marge comprise) au tampon avant est retenue ; un
    // bout de route simplement touché (longueur nulle) ne l'est pas.
    remember(probe.rail, probe.route);
    const auto visit = [&remember](const WalkSegment &segment) {
        if (segment.end > segment.begin) {
            remember(segment.rail, segment.route);
        }
    };
    if (!walkForward(probe, back->traveled + forwardReach, catalog, rails, network, turnouts, held_,
                     visit)) {
        remember(probe.rail, probe.route);
    }
    remember(cursor_.rail, cursor_.route);
    return result;
}

/**
 * @brief Expose les routes couvertes par le train, d'un tampon à l'autre.
 * @param none Aucun paramètre.
 * @return Routes sans doublon, de l'arrière vers l'avant.
 */
std::span<const OccupiedRoute> Train::heldRoutes() const noexcept {
    return held_;
}

/**
 * @brief Retourne la vitesse actuelle.
 * @param none Aucun paramètre.
 * @return Vitesse signée en unités par seconde.
 */
double Train::speed() const noexcept {
    return speed_;
}

/**
 * @brief Retourne la vitesse de consigne.
 * @param none Aucun paramètre.
 * @return Consigne signée en unités par seconde.
 */
double Train::targetSpeed() const noexcept {
    return targetSpeed_;
}

/**
 * @brief Retourne le curseur du centre du premier véhicule.
 * @param none Aucun paramètre.
 * @return Curseur courant.
 */
const TrackCursor &Train::cursor() const noexcept {
    return cursor_;
}

/**
 * @brief Retourne la distance totale parcourue, sans signe.
 * @param none Aucun paramètre.
 * @return Somme des déplacements en unités de monde.
 */
double Train::odometer() const noexcept {
    return odometer_;
}

/**
 * @brief Retourne l'angle de roulis des roues du premier véhicule.
 * @param none Aucun paramètre.
 * @return Angle dans [0, 2 pi).
 */
double Train::rollAngle() const noexcept {
    return vehicles_.empty() ? 0.0 : vehicles_.front().roll;
}

} // namespace tinytracks::simulation
