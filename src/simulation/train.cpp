/**
 * @file train.cpp
 * @brief Implémente l'avance sur le graphe des routes et le mouvement de la locomotive.
 */
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

/** @brief État logique du jeu avancé indépendamment du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Tour complet en radians. */
constexpr double kFullTurn = 2.0 * std::numbers::pi;

/**
 * @brief Recherche une définition de pièce par identifiant de type.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant stable du type.
 * @return Pointeur non propriétaire, ou nullptr si le type est absent.
 */
const railway::CatalogPiece *findPiece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto found = std::ranges::find(catalog.pieces, id, &railway::CatalogPiece::id);
    return found == catalog.pieces.end() ? nullptr : &*found;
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
 * Plusieurs routes partent du port d'entrée d'un aiguillage : celle de l'état initial est
 * retenue, les aiguillages ne pouvant pas encore être commandés (P6.A).
 * @param piece Pièce franchie.
 * @param port Identifiant du port d'entrée.
 * @return Curseur à la distance zéro de la route retenue, instance non renseignée ; absence si
 *         aucune route ne touche ce port.
 */
std::optional<TrackCursor> enterPiece(const railway::CatalogPiece &piece, std::string_view port) {
    std::optional<std::size_t> chosen;
    for (std::size_t index = 0; index < piece.routes.size(); ++index) {
        const auto &route = piece.routes[index];
        if (route.from != port && route.to != port) {
            continue;
        }
        if (!chosen) {
            chosen = index;
        }
        if (piece.initialState.empty() || route.state == piece.initialState) {
            chosen = index;
            break;
        }
    }
    if (!chosen) {
        return std::nullopt;
    }
    const auto direction = piece.routes[*chosen].from == port ? railway::TravelDirection::Forward
                                                              : railway::TravelDirection::Reverse;
    return TrackCursor{{}, *chosen, direction, 0.0};
}

/**
 * @brief Avance un curseur d'une distance positive ou nulle, de route en route.
 * @param cursor Curseur modifié en place.
 * @param delta Distance à parcourir, positive ou nulle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords.
 * @return Bilan de l'avance, ou absence si une route traversée est invalide.
 */
std::optional<AdvanceResult> advanceForward(TrackCursor &cursor, double delta,
                                            const railway::RailCatalog &catalog,
                                            const railway::PlacedRailList &rails,
                                            const railway::RailNetwork &network) {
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
            cursor.distance += remaining;
            result.traveled += remaining;
            return result;
        }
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
        const auto *neighbourPiece =
            neighbourRail == nullptr ? nullptr : findPiece(catalog, neighbourRail->type.value);
        if (neighbourPiece == nullptr) {
            return std::nullopt;
        }
        auto entered = enterPiece(*neighbourPiece, neighbour->port);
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

} // namespace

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
    const auto *piece = findPiece(catalog, rail->type.value);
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
 * @return Distance parcourue et état de blocage, ou absence si le curseur n'est plus valide.
 */
std::optional<AdvanceResult> advanceCursor(TrackCursor &cursor, double delta,
                                           const railway::RailCatalog &catalog,
                                           const railway::PlacedRailList &rails,
                                           const railway::RailNetwork &network) {
    if (!std::isfinite(delta)) {
        return std::nullopt;
    }
    if (delta >= 0.0) {
        TrackCursor work = cursor;
        const auto result = advanceForward(work, delta, catalog, rails, network);
        if (result) {
            cursor = work;
        }
        return result;
    }
    auto work = reverseCursor(cursor, catalog, rails);
    if (!work) {
        return std::nullopt;
    }
    const auto result = advanceForward(*work, -delta, catalog, rails, network);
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
    return WorldPose{sample->point.x, sample->point.z, sample->angle};
}

/**
 * @brief Construit une locomotive immobile à la position donnée.
 * @param cursor Curseur du centre.
 * @return Aucun (constructeur).
 */
Train::Train(TrackCursor cursor) noexcept : cursor_(cursor) {
}

/**
 * @brief Pose une locomotive à l'arrêt sur la première route d'un rail.
 * @param rail Instance qui porte l'arrière de la locomotive, sens Forward.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @return Locomotive posée, ou motif du refus.
 */
std::expected<Train, TrainPlacementError> Train::placeOnRail(core::InstanceId rail,
                                                             const railway::RailCatalog &catalog,
                                                             const railway::PlacedRailList &rails,
                                                             const railway::RailNetwork &network) {
    TrackCursor cursor{rail, 0, railway::TravelDirection::Forward, 0.0};
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    // L'arrière de la locomotive est au début de la route ; l'avant doit encore tenir ensuite.
    const auto center = advanceCursor(cursor, kTrainHalfLength, catalog, rails, network);
    if (!center || center->blocked) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    TrackCursor front = cursor;
    const auto ahead = advanceCursor(front, kTrainHalfLength, catalog, rails, network);
    if (!ahead || ahead->blocked) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    return Train(cursor);
}

/**
 * @brief Augmente la vitesse de consigne d'un pas, dans la limite de la vitesse maximale.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::accelerate() noexcept {
    targetSpeed_ = std::min(kTrainMaxSpeed, targetSpeed_ + kTrainSpeedStep);
}

/**
 * @brief Diminue la vitesse de consigne d'un pas ; elle peut devenir négative (recul).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::decelerate() noexcept {
    targetSpeed_ = std::max(-kTrainMaxSpeed, targetSpeed_ - kTrainSpeedStep);
}

/**
 * @brief Met la vitesse de consigne à zéro ; la vitesse y revient avec l'accélération.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Train::stop() noexcept {
    targetSpeed_ = 0.0;
}

/**
 * @brief Avance la locomotive d'un pas de temps.
 * @param dt Durée du pas en secondes, finie et positive ou nulle.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @return Faux si la voie sous la locomotive n'existe plus : elle doit être retirée.
 */
bool Train::step(double dt, const railway::RailCatalog &catalog,
                 const railway::PlacedRailList &rails, const railway::RailNetwork &network) {
    if (!std::isfinite(dt) || dt < 0.0) {
        return placement(catalog, rails, network).has_value();
    }
    const double maxChange = kTrainAcceleration * dt;
    speed_ += std::clamp(targetSpeed_ - speed_, -maxChange, maxChange);
    const double move = speed_ * dt;
    const double sign = move < 0.0 ? -1.0 : 1.0;
    // L'extrémité qui mène (avant en marche avant, arrière en marche arrière) est sondée à
    // demi-longueur plus déplacement : si la voie s'y interrompt, le train s'arrête au bout.
    TrackCursor probe = cursor_;
    const auto probed =
        advanceCursor(probe, sign * (kTrainHalfLength + std::abs(move)), catalog, rails, network);
    if (!probed) {
        return false;
    }
    double allowed = std::abs(move);
    if (probed->blocked && move != 0.0) {
        allowed = std::max(0.0, probed->traveled - kTrainHalfLength);
        speed_ = 0.0;
        targetSpeed_ = 0.0;
    }
    if (allowed > 0.0) {
        const auto moved = advanceCursor(cursor_, sign * allowed, catalog, rails, network);
        if (!moved) {
            return false;
        }
        odometer_ += moved->traveled;
        rollAngle_ = std::fmod(rollAngle_ + sign * moved->traveled / kWheelRadius, kFullTurn);
        if (rollAngle_ < 0.0) {
            rollAngle_ += kFullTurn;
        }
    }
    // Un bogie hors voie (rail retiré sous l'arrière, par exemple) rend la locomotive invalide.
    return placement(catalog, rails, network).has_value();
}

/**
 * @brief Calcule les poses monde de la caisse et des bogies.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @return Poses, ou absence si un bogie n'est plus sur la voie.
 */
std::optional<TrainPlacement> Train::placement(const railway::RailCatalog &catalog,
                                               const railway::PlacedRailList &rails,
                                               const railway::RailNetwork &network) const {
    TrackCursor front = cursor_;
    TrackCursor rear = cursor_;
    const auto frontMove = advanceCursor(front, kTrainBogieOffset, catalog, rails, network);
    const auto rearMove = advanceCursor(rear, -kTrainBogieOffset, catalog, rails, network);
    if (!frontMove || !rearMove || frontMove->blocked || rearMove->blocked) {
        return std::nullopt;
    }
    const auto frontPose = sampleCursor(front, catalog, rails);
    const auto rearPose = sampleCursor(rear, catalog, rails);
    if (!frontPose || !rearPose) {
        return std::nullopt;
    }
    // Direction (sin a, -cos a) : a = atan2(dx, -dz), ramené dans [0, 2 pi).
    double angle = std::atan2(frontPose->x - rearPose->x, -(frontPose->z - rearPose->z));
    if (angle < 0.0) {
        angle += kFullTurn;
    }
    return TrainPlacement{
        {(frontPose->x + rearPose->x) * 0.5, (frontPose->z + rearPose->z) * 0.5, angle},
        *frontPose,
        *rearPose};
}

/**
 * @brief Produit les sept pièces à dessiner : caisse, deux bogies, quatre essieux montés.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @return Pièces dans cet ordre, ou absence si un bogie n'est plus sur la voie.
 */
std::optional<std::array<core::VehicleInstance, kTrainPartCount>>
Train::vehicleInstances(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                        const railway::RailNetwork &network) const {
    const auto poses = placement(catalog, rails, network);
    if (!poses) {
        return std::nullopt;
    }
    std::array<core::VehicleInstance, kTrainPartCount> parts{};
    parts[0] = {kLocomotiveModelId, poses->body.x, 0.0, poses->body.z, poses->body.angle, 0.0};
    parts[1] = {kBogieModelId,       poses->frontBogie.x,     0.0,
                poses->frontBogie.z, poses->frontBogie.angle, 0.0};
    parts[2] = {kBogieModelId,      poses->rearBogie.x,     0.0,
                poses->rearBogie.z, poses->rearBogie.angle, 0.0};
    // Deux essieux par bogie, de part et d'autre du pivot le long de la voie. Le roulis est
    // positif vers l'avant : le haut de la roue avance dans le sens du déplacement.
    std::size_t index = 3;
    for (const auto &bogie : {poses->frontBogie, poses->rearBogie}) {
        const double dirX = std::sin(bogie.angle);
        const double dirZ = -std::cos(bogie.angle);
        for (const double side : {-1.0, 1.0}) {
            parts[index++] = {kWheelsetModelId, bogie.x + side * kWheelsetOffset * dirX,
                              kWheelsetHeight,  bogie.z + side * kWheelsetOffset * dirZ,
                              bogie.angle,      rollAngle_};
        }
    }
    return parts;
}

/**
 * @brief Énumère les rails qui portent la locomotive, de l'arrière vers l'avant.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @return Identifiants sans doublon ; au moins le rail du curseur s'il existe encore.
 */
std::vector<core::InstanceId> Train::occupiedRails(const railway::RailCatalog &catalog,
                                                   const railway::PlacedRailList &rails,
                                                   const railway::RailNetwork &network) const {
    // Pas de parcours nettement plus court que la plus petite pièce : aucun rail n'est sauté.
    constexpr double kProbeStep{0.1};
    std::vector<core::InstanceId> result;
    const auto remember = [&result](core::InstanceId id) {
        if (std::ranges::find(result, id) == result.end()) {
            result.push_back(id);
        }
    };
    if (!resolveCursor(cursor_, catalog, rails)) {
        return result;
    }
    TrackCursor probe = cursor_;
    const auto back = advanceCursor(probe, -kTrainHalfLength, catalog, rails, network);
    if (!back) {
        remember(cursor_.rail);
        return result;
    }
    remember(probe.rail);
    double covered = 0.0;
    const double length = back->traveled + kTrainHalfLength;
    while (covered < length) {
        const auto moved =
            advanceCursor(probe, std::min(kProbeStep, length - covered), catalog, rails, network);
        if (!moved || moved->blocked || moved->traveled <= 0.0) {
            break;
        }
        covered += moved->traveled;
        remember(probe.rail);
    }
    remember(cursor_.rail);
    return result;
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
 * @brief Retourne le curseur du centre de la locomotive.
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
 * @brief Retourne l'angle de roulis des roues.
 * @param none Aucun paramètre.
 * @return Distance signée parcourue vers l'avant divisée par kWheelRadius, dans [0, 2 pi).
 */
double Train::rollAngle() const noexcept {
    return rollAngle_;
}

} // namespace tinytracks::simulation
