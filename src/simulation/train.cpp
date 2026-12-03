/**
 * @file train.cpp
 * @brief Implémente l'avance sur le graphe des routes et le mouvement du train et de ses wagons.
 */
#include "simulation/train.hpp"

#include "simulation/steam_motion.hpp"

#include <algorithm>
#include <cmath>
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
 * @brief Construit un train immobile à la position donnée.
 * @param cursor Curseur du centre de la locomotive.
 * @param held Routes couvertes par le train à cette position.
 * @param wagons Nombre de wagons attelés, déjà borné à kMaxWagons.
 * @param kind Locomotive de tête.
 * @return Aucun (constructeur).
 */
Train::Train(TrackCursor cursor, std::vector<OccupiedRoute> held, std::size_t wagons,
             LocomotiveKind kind) noexcept
    : cursor_(cursor), held_(std::move(held)), wagons_(wagons), kind_(kind) {
}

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
std::expected<Train, TrainPlacementError>
Train::placeOnRail(core::InstanceId rail, const railway::RailCatalog &catalog,
                   const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                   const railway::TurnoutBoard *turnouts, std::size_t wagons, LocomotiveKind kind) {
    TrackCursor cursor{rail, 0, railway::TravelDirection::Forward, 0.0};
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    // L'arrière du dernier wagon est au début de la route ; le centre de la locomotive est
    // rearReach plus loin, et son avant doit encore tenir ensuite.
    Train train(cursor, {}, std::min(wagons, kMaxWagons), kind);
    const auto center = advanceCursor(cursor, train.rearReach(), catalog, rails, network, turnouts);
    if (!center || center->blocked) {
        return std::unexpected(TrainPlacementError::TrackTooShort);
    }
    TrackCursor front = cursor;
    const auto ahead = advanceCursor(front, train.frontReach(), catalog, rails, network, turnouts);
    if (!ahead || ahead->blocked) {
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
 * @param held Routes que le train couvrait, prioritaires pour retrouver sa branche sur un
 *        aiguillage pris en talon.
 * @param wagons Nombre de wagons attelés, de 0 à kMaxWagons.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @param kind Locomotive de tête enregistrée.
 * @return Train à l'arrêt, ou motif du refus si le curseur est invalide (UnknownRail) ou si un
 *         véhicule n'est pas sur la voie (TrackTooShort).
 */
std::expected<Train, TrainPlacementError>
Train::restore(const TrackCursor &cursor, std::vector<OccupiedRoute> held, std::size_t wagons,
               const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
               const railway::RailNetwork &network, const railway::TurnoutBoard *turnouts,
               LocomotiveKind kind) {
    const auto resolved = resolveCursor(cursor, catalog, rails);
    if (!resolved || wagons > kMaxWagons || !std::isfinite(cursor.distance) ||
        cursor.distance < 0.0 || cursor.distance > railway::routeLength(*resolved->route)) {
        return std::unexpected(TrainPlacementError::UnknownRail);
    }
    Train train(cursor, std::move(held), wagons, kind);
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
 * @brief Avance le train (locomotive et wagons) d'un pas de temps.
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
    // L'extrémité qui mène est sondée depuis le centre de la locomotive, à sa distance plus le
    // déplacement : l'avant de la locomotive en marche avant, l'arrière du dernier wagon en
    // marche arrière. Si la voie s'y interrompt, le train s'arrête au bout.
    const double reach = move < 0.0 ? rearReach() : frontReach();
    TrackCursor probe = cursor_;
    const auto probed = advanceCursor(probe, sign * (reach + std::abs(move)), catalog, rails,
                                      network, turnouts, held_);
    if (!probed) {
        return false;
    }
    double allowed = std::abs(move);
    if (probed->blocked && move != 0.0) {
        allowed = std::max(0.0, probed->traveled - reach);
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
        // Chaque rayon de roue a son angle réduit : une mise à l'échelle d'un angle déjà réduit
        // sauterait à chaque tour.
        rollAngle_ = addTurn(rollAngle_, sign * moved->traveled / kWheelRadius);
        driverAngle_ = addTurn(driverAngle_, sign * moved->traveled / kSteamDriverRadius);
        ponyAngle_ = addTurn(ponyAngle_, sign * moved->traveled / kSteamPonyRadius);
    }
    // Un bogie hors voie (rail retiré sous un wagon, par exemple) rend le train invalide.
    if (!allPlaced(catalog, rails, network, turnouts)) {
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
    if (kind_ == LocomotiveKind::Steam) {
        return steamPlacement(catalog, rails, network, turnouts);
    }
    return vehiclePlacement(cursor_, kTrainBogieOffset, catalog, rails, network, turnouts);
}

/**
 * @brief Place la caisse rigide de la vapeur d'après ses essieux moteurs avant et arrière.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Caisse et essieux avant et arrière sur la voie, ou absence hors voie.
 */
std::optional<TrainPlacement> Train::steamPlacement(const railway::RailCatalog &catalog,
                                                    const railway::PlacedRailList &rails,
                                                    const railway::RailNetwork &network,
                                                    const railway::TurnoutBoard *turnouts) const {
    TrackCursor front = cursor_;
    TrackCursor rear = cursor_;
    const auto frontMove =
        advanceCursor(front, -kSteamDriverZ.front(), catalog, rails, network, turnouts, held_);
    const auto rearMove =
        advanceCursor(rear, -kSteamDriverZ.back(), catalog, rails, network, turnouts, held_);
    if (!frontMove || !rearMove || frontMove->blocked || rearMove->blocked) {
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
 * @brief Calcule les poses monde de la caisse du tender et de ses deux essieux sur la voie.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Poses, ou absence sans tender ou si un essieu n'est plus sur la voie.
 */
std::optional<TrainPlacement> Train::tenderPlacement(const railway::RailCatalog &catalog,
                                                     const railway::PlacedRailList &rails,
                                                     const railway::RailNetwork &network,
                                                     const railway::TurnoutBoard *turnouts) const {
    if (kind_ != LocomotiveKind::Steam) {
        return std::nullopt;
    }
    TrackCursor center = cursor_;
    const auto moved =
        advanceCursor(center, -tenderDistance(), catalog, rails, network, turnouts, held_);
    if (!moved || moved->blocked) {
        return std::nullopt;
    }
    return vehiclePlacement(center, kTenderAxleOffset, catalog, rails, network, turnouts);
}

/**
 * @brief Calcule les poses monde de la caisse et des bogies d'un wagon.
 * @param index Rang du wagon derrière la locomotive, à partir de 0.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Poses, ou absence si le wagon n'existe pas ou qu'un bogie n'est plus sur la voie.
 */
std::optional<TrainPlacement> Train::wagonPlacement(std::size_t index,
                                                    const railway::RailCatalog &catalog,
                                                    const railway::PlacedRailList &rails,
                                                    const railway::RailNetwork &network,
                                                    const railway::TurnoutBoard *turnouts) const {
    if (index >= wagons_) {
        return std::nullopt;
    }
    // Le wagon suit les routes déjà couvertes par le train : derrière la locomotive, il reprend
    // la branche qu'elle a prise à chaque aiguillage.
    TrackCursor center = cursor_;
    const auto moved =
        advanceCursor(center, -wagonDistance(index), catalog, rails, network, turnouts, held_);
    if (!moved || moved->blocked) {
        return std::nullopt;
    }
    return vehiclePlacement(center, kWagonBogieOffset, catalog, rails, network, turnouts);
}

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
std::optional<TrainPlacement> Train::vehiclePlacement(const TrackCursor &center, double bogieOffset,
                                                      const railway::RailCatalog &catalog,
                                                      const railway::PlacedRailList &rails,
                                                      const railway::RailNetwork &network,
                                                      const railway::TurnoutBoard *turnouts) const {
    TrackCursor front = center;
    TrackCursor rear = center;
    const auto frontMove =
        advanceCursor(front, bogieOffset, catalog, rails, network, turnouts, held_);
    const auto rearMove =
        advanceCursor(rear, -bogieOffset, catalog, rails, network, turnouts, held_);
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
 * @brief Produit les pièces à dessiner : pour la locomotive puis pour chaque wagon, la caisse,
 *        deux bogies et quatre essieux montés.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return kTrainPartCount pièces par véhicule dans cet ordre, ou absence si un bogie n'est plus
 *         sur la voie.
 */
std::optional<std::vector<core::VehicleInstance>>
Train::vehicleInstances(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                        const railway::RailNetwork &network,
                        const railway::TurnoutBoard *turnouts) const {
    std::vector<core::VehicleInstance> parts;
    parts.reserve(kTrainPartCount * (1 + wagons_));
    const auto part = [](std::string_view model, const WorldPose &pose) {
        return core::VehicleInstance{model, pose.x, pose.y, pose.z, pose.angle, 0.0, pose.pitch};
    };
    const bool steam = kind_ == LocomotiveKind::Steam;
    if (steam && !appendSteamParts(parts, catalog, rails, network, turnouts)) {
        return std::nullopt;
    }
    for (std::size_t vehicle = steam ? 1 : 0; vehicle <= wagons_; ++vehicle) {
        const auto poses = vehicle == 0
                               ? placement(catalog, rails, network, turnouts)
                               : wagonPlacement(vehicle - 1, catalog, rails, network, turnouts);
        if (!poses) {
            return std::nullopt;
        }
        parts.push_back(part(vehicle == 0 ? kLocomotiveModelId : kWagonModelId, poses->body));
        parts.push_back(part(kBogieModelId, poses->frontBogie));
        parts.push_back(part(kBogieModelId, poses->rearBogie));
        appendWheelsets(parts, *poses, rollAngle_);
    }
    return parts;
}

/**
 * @brief Ajoute les pièces de la locomotive à vapeur et de son tender.
 *
 * Les essieux moteurs sont fixés au châssis rigide (repère de la caisse) ; l'essieu porteur
 * suit la voie à sa cote, comme un bissel ; les essieux du tender sont fixés à sa caisse.
 * @param parts Pièces du train, complétées sur place.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Faux si un essieu n'est plus sur la voie.
 */
bool Train::appendSteamParts(std::vector<core::VehicleInstance> &parts,
                             const railway::RailCatalog &catalog,
                             const railway::PlacedRailList &rails,
                             const railway::RailNetwork &network,
                             const railway::TurnoutBoard *turnouts) const {
    const auto loco = steamPlacement(catalog, rails, network, turnouts);
    const auto tender = tenderPlacement(catalog, rails, network, turnouts);
    TrackCursor pony = cursor_;
    const auto ponyMove =
        advanceCursor(pony, -kSteamPonyZ, catalog, rails, network, turnouts, held_);
    const auto ponyPose = ponyMove && !ponyMove->blocked ? sampleCursor(pony, catalog, rails)
                                                         : std::optional<WorldPose>{};
    if (!loco || !tender || !ponyPose) {
        return false;
    }
    const auto &body = loco->body;
    parts.push_back({kSteamLocomotiveModelId, body.x, body.y, body.z, body.angle, 0.0, body.pitch});
    for (const double z : kSteamDriverZ) {
        parts.push_back(
            placeOnBody(body, 0.0, kSteamDriverAxleHeight, z, kSteamDriverModelId, driverAngle_));
    }
    parts.push_back(
        placeOnBody(*ponyPose, 0.0, kSteamPonyAxleHeight, 0.0, kSteamPonyModelId, ponyAngle_));
    // Bielles et distribution (N2.3), dans le repère du châssis rigide.
    for (const auto &rod : steamRods(driverAngle_)) {
        parts.push_back(placeOnBody(body, rod.x, rod.y, rod.z, rod.model, rod.roll));
    }
    const auto &box = tender->body;
    parts.push_back({kTenderModelId, box.x, box.y, box.z, box.angle, 0.0, box.pitch});
    for (const double z : {-kTenderAxleOffset, kTenderAxleOffset}) {
        parts.push_back(
            placeOnBody(box, 0.0, kWheelsetHeight, z, kTenderWheelsetModelId, rollAngle_));
    }
    return true;
}

/**
 * @brief Vérifie que la locomotive et tous les wagons sont sur la voie.
 * @param catalog Catalogue des pièces.
 * @param rails Liste des rails posés.
 * @param network Graphe des raccords du circuit.
 * @param turnouts Positions des aiguillages, ou nullptr pour l'état initial du catalogue.
 * @return Vrai si chaque véhicule peut être placé.
 */
bool Train::allPlaced(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                      const railway::RailNetwork &network,
                      const railway::TurnoutBoard *turnouts) const {
    if (!placement(catalog, rails, network, turnouts)) {
        return false;
    }
    if (kind_ == LocomotiveKind::Steam && !tenderPlacement(catalog, rails, network, turnouts)) {
        return false;
    }
    for (std::size_t index = 0; index < wagons_; ++index) {
        if (!wagonPlacement(index, catalog, rails, network, turnouts)) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Retourne le nombre de wagons attelés.
 * @param none Aucun paramètre.
 * @return Nombre de wagons, de 0 à kMaxWagons.
 */
std::size_t Train::wagonCount() const noexcept {
    return wagons_;
}

/**
 * @brief Retourne l'angle de roulis des roues motrices de la vapeur.
 * @param none Aucun paramètre.
 * @return Distance signée parcourue vers l'avant divisée par kSteamDriverRadius, dans [0, 2 pi).
 */
double Train::driverAngle() const noexcept {
    return driverAngle_;
}

/**
 * @brief Retourne la locomotive de tête.
 * @param none Aucun paramètre.
 * @return Diesel ou vapeur.
 */
LocomotiveKind Train::locomotive() const noexcept {
    return kind_;
}

/**
 * @brief Distance entre le centre de la locomotive et son tampon avant.
 * @param none Aucun paramètre.
 * @return Demi-longueur de la locomotive de tête, en unités.
 */
double Train::frontReach() const noexcept {
    return kind_ == LocomotiveKind::Steam ? kSteamHalfLength : kTrainHalfLength;
}

/**
 * @brief Distance entre le centre de la locomotive et le tampon arrière du dernier wagon.
 * @param none Aucun paramètre.
 * @return Longueur en unités ; sans wagon, demi-longueur de la diesel ou bout du tender.
 */
double Train::rearReach() const noexcept {
    if (wagons_ > 0) {
        return wagonDistance(wagons_ - 1) + kWagonHalfLength;
    }
    return kind_ == LocomotiveKind::Steam ? tenderDistance() + kTenderHalfLength : kTrainHalfLength;
}

/**
 * @brief Distance entre le centre de la locomotive et celui d'un wagon, le long de la voie.
 * @param index Rang du wagon derrière la locomotive (ou le tender), à partir de 0.
 * @return Longueur en unités : tampons, écarts d'attelage et demi-longueurs.
 */
double Train::wagonDistance(std::size_t index) const noexcept {
    // Bout arrière du véhicule qui précède le premier wagon : la diesel, ou le tender.
    const double head =
        kind_ == LocomotiveKind::Steam ? tenderDistance() + kTenderHalfLength : kTrainHalfLength;
    return head + kCouplingGap + kWagonHalfLength +
           static_cast<double>(index) * (2.0 * kWagonHalfLength + kCouplingGap);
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
    const double backReach = rearReach() + (std::isfinite(behind) ? std::max(0.0, behind) : 0.0);
    const double forwardReach =
        this->frontReach() + (std::isfinite(ahead) ? std::max(0.0, ahead) : 0.0);
    TrackCursor probe = cursor_;
    const auto back = advanceCursor(probe, -backReach, catalog, rails, network, turnouts, held_);
    if (!back) {
        remember(cursor_);
        return result;
    }
    remember(probe);
    double covered = 0.0;
    const double length = back->traveled + forwardReach;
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
 * @brief Expose les routes couvertes par le train, d'un tampon à l'autre, à la fin du
 *        dernier pas.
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
 * @brief Retourne la distance totale parcourue, sans signe ; sert à l'inspection (tests).
 * @param none Aucun paramètre.
 * @return Somme des déplacements en unités de monde.
 */
double Train::odometer() const noexcept {
    return odometer_;
}

/**
 * @brief Retourne l'angle de roulis des roues ; sert à l'inspection (tests).
 * @param none Aucun paramètre.
 * @return Distance signée parcourue vers l'avant divisée par kWheelRadius, dans [0, 2 pi).
 */
double Train::rollAngle() const noexcept {
    return rollAngle_;
}

} // namespace tinytracks::simulation
