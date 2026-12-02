/**
 * @file train.cpp
 * @brief Implémente l'avance sur le graphe des routes et le mouvement de la locomotive.
 */
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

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
 * @brief Construit une locomotive immobile à la position donnée.
 * @param cursor Curseur du centre.
 * @param held Routes couvertes par la locomotive à cette position.
 * @return Aucun (constructeur).
 */
Train::Train(TrackCursor cursor, std::vector<OccupiedRoute> held) noexcept
    : cursor_(cursor), held_(std::move(held)) {
}

/**
 * @brief Pose une locomotive à l'arrêt sur la première route d'un rail.
 * @param rail Instance qui porte l'arrière de la locomotive, sens Forward.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Locomotive posée, ou motif du refus.
 */
std::expected<Train, TrainPlacementError>
Train::placeOnRail(core::InstanceId rail, const railway::RailCatalog &catalog,
                   const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                   const railway::TurnoutBoard *turnouts) {
    TrackCursor cursor{rail, 0, railway::TravelDirection::Forward, 0.0};
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    // L'arrière de la locomotive est au début de la route ; l'avant doit encore tenir ensuite.
    const auto center = advanceCursor(cursor, kTrainHalfLength, catalog, rails, network, turnouts);
    if (!center || center->blocked) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    TrackCursor front = cursor;
    const auto ahead = advanceCursor(front, kTrainHalfLength, catalog, rails, network, turnouts);
    if (!ahead || ahead->blocked) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    // Les routes couvertes sont celles du parcours qui vient de poser le train : posé sur une
    // branche non commandée d'un aiguillage, il y reste jusqu'à l'avoir quitté.
    Train train(cursor, {});
    train.held_ = train.occupiedRoutes(catalog, rails, network, turnouts, 0.0, 0.0);
    return train;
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
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Faux si la voie sous la locomotive n'existe plus : elle doit être retirée.
 */
bool Train::step(double dt, const railway::RailCatalog &catalog,
                 const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                 const railway::TurnoutBoard *turnouts) {
    if (!std::isfinite(dt) || dt < 0.0) {
        return placement(catalog, rails, network, turnouts).has_value();
    }
    const double maxChange = kTrainAcceleration * dt;
    speed_ += std::clamp(targetSpeed_ - speed_, -maxChange, maxChange);
    const double move = speed_ * dt;
    const double sign = move < 0.0 ? -1.0 : 1.0;
    // L'extrémité qui mène (avant en marche avant, arrière en marche arrière) est sondée à
    // demi-longueur plus déplacement : si la voie s'y interrompt, le train s'arrête au bout.
    TrackCursor probe = cursor_;
    const auto probed = advanceCursor(probe, sign * (kTrainHalfLength + std::abs(move)), catalog,
                                      rails, network, turnouts, held_);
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
        const auto moved =
            advanceCursor(cursor_, sign * allowed, catalog, rails, network, turnouts, held_);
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
    if (!placement(catalog, rails, network, turnouts)) {
        return false;
    }
    // Les routes couvertes suivent le train : une pièce quittée par le tampon arrière est oubliée.
    held_ = occupiedRoutes(catalog, rails, network, turnouts, 0.0, 0.0);
    return true;
}

/**
 * @brief Calcule les poses monde de la caisse et des bogies.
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
    TrackCursor front = cursor_;
    TrackCursor rear = cursor_;
    const auto frontMove =
        advanceCursor(front, kTrainBogieOffset, catalog, rails, network, turnouts, held_);
    const auto rearMove =
        advanceCursor(rear, -kTrainBogieOffset, catalog, rails, network, turnouts, held_);
    if (!frontMove || !rearMove || frontMove->blocked || rearMove->blocked) {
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
 * @brief Produit les sept pièces à dessiner : caisse, deux bogies, quatre essieux montés.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Pièces dans cet ordre, ou absence si un bogie n'est plus sur la voie.
 */
std::optional<std::array<core::VehicleInstance, kTrainPartCount>>
Train::vehicleInstances(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                        const railway::RailNetwork &network,
                        const railway::TurnoutBoard *turnouts) const {
    const auto poses = placement(catalog, rails, network, turnouts);
    if (!poses) {
        return std::nullopt;
    }
    std::array<core::VehicleInstance, kTrainPartCount> parts{};
    const auto part = [](std::string_view model, const WorldPose &pose) {
        return core::VehicleInstance{model, pose.x, pose.y, pose.z, pose.angle, 0.0, pose.pitch};
    };
    parts[0] = part(kLocomotiveModelId, poses->body);
    parts[1] = part(kBogieModelId, poses->frontBogie);
    parts[2] = part(kBogieModelId, poses->rearBogie);
    // Deux essieux par bogie, de part et d'autre du pivot le long de la voie, dans le repère
    // incliné du bogie : l'avant 3D vaut (sin a cos p, sin p, -cos a cos p) et le haut
    // (-sin a sin p, cos p, cos a sin p). Le roulis est positif vers l'avant : le haut de la
    // roue avance dans le sens du déplacement.
    std::size_t index = 3;
    for (const auto &bogie : {poses->frontBogie, poses->rearBogie}) {
        const double cosPitch = std::cos(bogie.pitch);
        const double sinPitch = std::sin(bogie.pitch);
        const double forwardX = std::sin(bogie.angle) * cosPitch;
        const double forwardZ = -std::cos(bogie.angle) * cosPitch;
        const double upX = -std::sin(bogie.angle) * sinPitch;
        const double upZ = std::cos(bogie.angle) * sinPitch;
        for (const double side : {-1.0, 1.0}) {
            const double along = side * kWheelsetOffset;
            parts[index++] = {kWheelsetModelId,
                              bogie.x + along * forwardX + kWheelsetHeight * upX,
                              bogie.y + along * sinPitch + kWheelsetHeight * cosPitch,
                              bogie.z + along * forwardZ + kWheelsetHeight * upZ,
                              bogie.angle,
                              rollAngle_,
                              bogie.pitch};
        }
    }
    return parts;
}

/**
 * @brief Énumère les rails qui portent la locomotive, de l'arrière vers l'avant.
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
 * @brief Énumère les routes parcourues par la locomotive, de l'arrière vers l'avant.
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
    // Pas de parcours nettement plus court que la plus petite pièce : aucun rail n'est sauté.
    constexpr double kProbeStep{0.1};
    std::vector<OccupiedRoute> result;
    const auto remember = [&result](const TrackCursor &probe) {
        const auto same = [&probe](const OccupiedRoute &known) {
            return known.rail == probe.rail && known.route == probe.route;
        };
        if (std::ranges::find_if(result, same) == result.end()) {
            result.push_back({probe.rail, probe.route});
        }
    };
    if (!resolveCursor(cursor_, catalog, rails)) {
        return result;
    }
    const double rearReach =
        kTrainHalfLength + (std::isfinite(behind) ? std::max(0.0, behind) : 0.0);
    const double frontReach =
        kTrainHalfLength + (std::isfinite(ahead) ? std::max(0.0, ahead) : 0.0);
    TrackCursor probe = cursor_;
    const auto back = advanceCursor(probe, -rearReach, catalog, rails, network, turnouts, held_);
    if (!back) {
        remember(cursor_);
        return result;
    }
    remember(probe);
    double covered = 0.0;
    const double length = back->traveled + frontReach;
    while (covered < length) {
        const auto moved = advanceCursor(probe, std::min(kProbeStep, length - covered), catalog,
                                         rails, network, turnouts, held_);
        if (!moved || moved->blocked || moved->traveled <= 0.0) {
            if (moved && moved->traveled > 0.0) {
                remember(probe);
            }
            break;
        }
        covered += moved->traveled;
        remember(probe);
    }
    remember(cursor_);
    return result;
}

/**
 * @brief Expose les routes couvertes par la locomotive à la fin du dernier pas.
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
