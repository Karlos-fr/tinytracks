/**
 * @file traffic.cpp
 * @brief Implémente la circulation des voitures : graphe des trajets, conduite et règles.
 */
#include "simulation/traffic.hpp"

#include "railway/altitude.hpp"
#include "world/traffic_light.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

namespace {

/** @brief Pas de simulation maximal, en secondes. */
constexpr double kMaxStep{1.0 / 30.0};

/**
 * @brief Recherche une définition par identifiant.
 * @param catalog Catalogue des pièces.
 * @param id Identifiant stable du type.
 * @return Pointeur non propriétaire, ou nullptr si le type est absent.
 */
const tinytracks::railway::CatalogPiece *findPiece(const tinytracks::railway::RailCatalog &catalog,
                                                   std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    return found == catalog.pieces.end() ? nullptr : &*found;
}

/**
 * @brief Calcule les conflits des trajets d'un type de pièce : trajets venus de ports différents
 *        qui passent à moins de kLaneConflictDistance l'un de l'autre au-delà de leurs lignes.
 * @param piece Définition de la pièce.
 * @return Matrice symétrique des conflits.
 */
std::vector<std::vector<bool>> laneConflicts(const tinytracks::railway::CatalogPiece &piece) {
    using tinytracks::railway::RailPoint;
    const auto count = piece.lanes.size();
    std::vector<std::vector<bool>> result(count, std::vector<bool>(count, false));
    // Points de chaque trajet au-delà de sa ligne d'arrêt.
    std::vector<std::vector<RailPoint>> tails(count);
    for (std::size_t index = 0; index < count; ++index) {
        const auto &lane = piece.lanes[index];
        if (lane.gate < 0.0) {
            continue;
        }
        double distance = 0.0;
        for (std::size_t point = 0; point < lane.points.size(); ++point) {
            if (point > 0) {
                distance += std::hypot(lane.points[point].x - lane.points[point - 1].x,
                                       lane.points[point].z - lane.points[point - 1].z);
            }
            if (distance >= lane.gate) {
                tails[index].push_back(lane.points[point]);
            }
        }
    }
    for (std::size_t first = 0; first < count; ++first) {
        for (std::size_t second = first + 1; second < count; ++second) {
            if (piece.lanes[first].from == piece.lanes[second].from) {
                continue;
            }
            bool near = false;
            for (const auto &a : tails[first]) {
                for (const auto &b : tails[second]) {
                    if (std::hypot(a.x - b.x, a.z - b.z) <
                        tinytracks::simulation::kLaneConflictDistance) {
                        near = true;
                        break;
                    }
                }
                if (near) {
                    break;
                }
            }
            result[first][second] = near;
            result[second][first] = near;
        }
    }
    return result;
}

/**
 * @brief Remplit les distances cumulées d'un trajet.
 * @param lane Trajet dont les points sont posés.
 * @return Aucun (void).
 */
void measure(tinytracks::simulation::TrafficLane &lane) {
    lane.cumulative.assign(lane.points.size(), 0.0);
    for (std::size_t index = 1; index < lane.points.size(); ++index) {
        lane.cumulative[index] = lane.cumulative[index - 1] +
                                 std::hypot(lane.points[index].x - lane.points[index - 1].x,
                                            lane.points[index].z - lane.points[index - 1].z);
    }
    lane.speedLimit = tinytracks::simulation::laneSpeedLimit(lane.points);
}

/**
 * @brief Donne la longueur d'un trajet.
 * @param lane Trajet mesuré.
 * @return Longueur en unités.
 */
double lengthOf(const tinytracks::simulation::TrafficLane &lane) {
    return lane.cumulative.empty() ? 0.0 : lane.cumulative.back();
}

} // namespace

/** @brief Simulation du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Donne le sens du virage d'une polyligne.
 * @param points Points (X, Z) du trajet.
 * @return -1 à gauche, +1 à droite, 0 tout droit ou trajet trop court.
 */
int laneTurn(std::span<const railway::RailPoint> points) noexcept {
    if (points.size() < 3) {
        return 0;
    }
    const double startX = points[1].x - points[0].x;
    const double startZ = points[1].z - points[0].z;
    const auto last = points.size() - 1;
    const double endX = points[last].x - points[last - 1].x;
    const double endZ = points[last].z - points[last - 1].z;
    // Vers -Z puis vers +X est un virage à droite : produit vectoriel plan positif.
    const double cross = startX * endZ - startZ * endX;
    const double dot = startX * endX + startZ * endZ;
    const double angle = std::atan2(cross, dot);
    constexpr double kStraight = 30.0 * std::numbers::pi / 180.0;
    if (std::abs(angle) < kStraight) {
        return 0;
    }
    return angle > 0.0 ? 1 : -1;
}

/**
 * @brief Reconstruit le graphe des trajets si les routes du circuit ont changé.
 * @param catalog Catalogue validé.
 * @param rails Pièces posées.
 * @return Vrai si le graphe a été reconstruit.
 */
bool Traffic::sync(const railway::RailCatalog &catalog,
                   std::span<const railway::PlacedRail> rails) {
    std::vector<PieceKey> signature;
    for (const auto &rail : rails) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece != nullptr && !piece->lanes.empty()) {
            signature.push_back({rail.id.value, rail.type.value, rail.pose.x, rail.pose.z,
                                 rail.pose.altitude, rail.pose.heading});
        }
    }
    if (signature == signature_ && !lanes_.empty()) {
        return false;
    }
    signature_ = std::move(signature);
    rebuild(catalog, rails);
    return true;
}

/**
 * @brief Reconstruit le graphe des trajets et replace les voitures.
 * @param catalog Catalogue validé.
 * @param rails Pièces posées.
 * @return Aucun (void).
 */
void Traffic::rebuild(const railway::RailCatalog &catalog,
                      std::span<const railway::PlacedRail> rails) {
    /** @brief Clé d'un trajet, stable d'un graphe à l'autre. */
    struct LaneKey {
        /** @brief Pièce. */
        std::uint64_t piece;
        /** @brief Rang du trajet dans le catalogue ou kUTurnLane. */
        std::size_t source;
        /** @brief Port de sortie ou de l'impasse. */
        std::string port;
    };
    std::vector<LaneKey> carKeys;
    for (const auto &car : cars_) {
        const auto &lane = lanes_[car.lane];
        carKeys.push_back({lane.piece.value, lane.source, lane.port});
    }
    lanes_.clear();
    laneLength_ = 0.0;
    /** @brief Port routier posé, pour raccorder les trajets. */
    struct WorldPort {
        /** @brief Rang de la pièce dans rails. */
        std::size_t rail;
        /** @brief Identifiant du port. */
        std::string id;
        /** @brief Géométrie monde. */
        railway::RailPort geometry;
    };
    std::vector<WorldPort> ports;
    // Premier trajet de chaque pièce dans lanes_.
    std::vector<std::size_t> firstLane(rails.size(), 0);
    for (std::size_t index = 0; index < rails.size(); ++index) {
        const auto &rail = rails[index];
        firstLane[index] = lanes_.size();
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr || piece->lanes.empty()) {
            continue;
        }
        auto cached = conflictCache_.find(piece->id);
        if (cached == conflictCache_.end()) {
            cached = conflictCache_.emplace(piece->id, laneConflicts(*piece)).first;
        }
        for (const auto &port : piece->ports) {
            const auto world = railway::positionPort(port.geometry, rail.pose);
            if (world && world->gauge == railway::kRoadGauge) {
                ports.push_back({index, port.id, *world});
            }
        }
        const double originX = static_cast<double>(rail.pose.x) / railway::kPoseScale;
        const double originZ = static_cast<double>(rail.pose.z) / railway::kPoseScale;
        for (std::size_t source = 0; source < piece->lanes.size(); ++source) {
            const auto &local = piece->lanes[source];
            TrafficLane lane;
            lane.piece = rail.id;
            lane.source = source;
            lane.port = local.to;
            lane.height =
                railway::plateHeight(static_cast<double>(rail.pose.altitude)) + kRoadSurface;
            lane.gate = local.gate;
            lane.control = local.control;
            lane.axis = local.axis;
            for (const auto &point : local.points) {
                const auto turned = railway::rotateRailPoint(point, rail.pose.heading);
                lane.points.push_back({originX + turned.x, originZ + turned.z});
            }
            measure(lane);
            lane.turn = laneTurn(lane.points);
            // La densité du trafic suit les routes simples (droites et virages), pas les
            // nombreux trajets qui se superposent dans un croisement.
            if (lane.gate < 0.0) {
                laneLength_ += lengthOf(lane);
            }
            for (std::size_t other = 0; other < piece->lanes.size(); ++other) {
                if (cached->second[source][other]) {
                    lane.conflicts.push_back(firstLane[index] + other);
                }
            }
            lanes_.push_back(std::move(lane));
        }
    }
    // Raccords : un trajet qui sort par un port continue sur les trajets de la pièce voisine qui
    // entrent par le port rencontré ; à une impasse, un demi-tour ramène sur la voie opposée.
    const std::size_t catalogLanes = lanes_.size();
    std::map<std::pair<std::uint64_t, std::string>, std::size_t> uTurns;
    for (std::size_t index = 0; index < catalogLanes; ++index) {
        const auto pieceIndex = static_cast<std::size_t>(
            std::ranges::find(rails, lanes_[index].piece, &railway::PlacedRail::id) -
            rails.begin());
        const auto own = std::ranges::find_if(ports, [&](const WorldPort &port) {
            return port.rail == pieceIndex && port.id == lanes_[index].port;
        });
        if (own == ports.end()) {
            continue;
        }
        const auto neighbour = std::ranges::find_if(ports, [&](const WorldPort &port) {
            return port.rail != pieceIndex && railway::portsMeet(port.geometry, own->geometry);
        });
        const auto enter = [&](std::size_t rail, const std::string &port) {
            std::vector<std::size_t> result;
            const auto *piece = findPiece(catalog, rails[rail].type.value);
            for (std::size_t source = 0; source < piece->lanes.size(); ++source) {
                if (piece->lanes[source].from == port) {
                    result.push_back(firstLane[rail] + source);
                }
            }
            return result;
        };
        if (neighbour != ports.end()) {
            lanes_[index].next = enter(neighbour->rail, neighbour->id);
            continue;
        }
        const auto key = std::make_pair(lanes_[index].piece.value, lanes_[index].port);
        auto uTurn = uTurns.find(key);
        if (uTurn == uTurns.end()) {
            // Demi-cercle de rayon kLaneOffset qui sort d'une unité au-delà du port.
            TrafficLane lane;
            lane.piece = lanes_[index].piece;
            lane.source = kUTurnLane;
            lane.port = lanes_[index].port;
            lane.height = lanes_[index].height;
            const auto &end = lanes_[index].points.back();
            const double angle = own->geometry.heading * std::numbers::pi / 16.0;
            const railway::RailPoint outward{std::sin(angle), -std::cos(angle)};
            const railway::RailPoint center{own->geometry.point.x, own->geometry.point.z};
            const railway::RailPoint across{end.x - center.x, end.z - center.z};
            constexpr int kSteps = 12;
            for (int step = 0; step <= kSteps; ++step) {
                const double t = std::numbers::pi * step / kSteps;
                lane.points.push_back({center.x + across.x * std::cos(t) +
                                           outward.x * std::sin(t) * railway::kLaneOffset,
                                       center.z + across.z * std::cos(t) +
                                           outward.z * std::sin(t) * railway::kLaneOffset});
            }
            measure(lane);
            lane.next = enter(pieceIndex, lanes_[index].port);
            uTurn = uTurns.emplace(key, lanes_.size()).first;
            lanes_.push_back(std::move(lane));
        }
        lanes_[index].next = {uTurn->second};
    }
    // Les voitures gardent leur trajet s'il existe encore ; les autres disparaissent.
    std::vector<TrafficCar> kept;
    for (std::size_t index = 0; index < cars_.size(); ++index) {
        const auto &key = carKeys[index];
        const auto found = std::ranges::find_if(lanes_, [&key](const TrafficLane &lane) {
            return lane.piece.value == key.piece && lane.source == key.source &&
                   lane.port == key.port;
        });
        if (found == lanes_.end()) {
            continue;
        }
        auto car = cars_[index];
        car.lane = static_cast<std::size_t>(found - lanes_.begin());
        car.distance = std::clamp(car.distance, 0.0, lengthOf(*found));
        car.next = chooseNext(car.lane);
        kept.push_back(car);
    }
    cars_ = std::move(kept);
}

/**
 * @brief Tire le trajet suivant d'une voiture, en évitant un demi-tour s'il y a le choix.
 * @param lane Trajet qu'elle termine.
 * @return Trajet suivant, ou kNoLane.
 */
std::size_t Traffic::chooseNext(std::size_t lane) {
    const auto &next = lanes_[lane].next;
    if (next.empty()) {
        return kNoLane;
    }
    std::vector<std::size_t> forward;
    for (const auto candidate : next) {
        if (lanes_[candidate].source != kUTurnLane) {
            forward.push_back(candidate);
        }
    }
    const auto &pool = forward.empty() ? next : forward;
    return pool[random() % pool.size()];
}

/**
 * @brief Positionne un point d'un trajet.
 * @param lane Index du trajet.
 * @param distance Distance depuis le départ, bornée au trajet.
 * @return Point monde (X, Z).
 */
railway::RailPoint Traffic::pointAt(std::size_t lane, double distance) const {
    const auto &path = lanes_[lane];
    const double clamped = std::clamp(distance, 0.0, lengthOf(path));
    const auto upper = std::ranges::upper_bound(path.cumulative, clamped);
    const auto index = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(
        upper - path.cumulative.begin(), 1, static_cast<std::ptrdiff_t>(path.points.size()) - 1));
    const double span = path.cumulative[index] - path.cumulative[index - 1];
    const double t = span > 0.0 ? (clamped - path.cumulative[index - 1]) / span : 0.0;
    const auto &a = path.points[index - 1];
    const auto &b = path.points[index];
    return {a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t};
}

/**
 * @brief Donne la direction de marche sur un trajet, lissée sur une demi-unité.
 * @param lane Index du trajet.
 * @param distance Distance depuis le départ.
 * @return Vecteur unitaire (X, Z).
 */
railway::RailPoint Traffic::directionAt(std::size_t lane, double distance) const {
    const double length = lengthOf(lanes_[lane]);
    const auto ahead = pointAt(lane, std::min(length, distance + 0.25));
    const auto behind = pointAt(lane, std::max(0.0, distance - 0.25));
    const double dx = ahead.x - behind.x;
    const double dz = ahead.z - behind.z;
    const double norm = std::hypot(dx, dz);
    return norm > 1e-9 ? railway::RailPoint{dx / norm, dz / norm} : railway::RailPoint{0.0, -1.0};
}

/**
 * @brief Indique si une voiture est engagée dans un croisement par un trajet donné.
 * @param car Voiture.
 * @param lane Trajet.
 * @return Vrai si la voiture est sur ce trajet, l'avant au-delà de sa ligne.
 */
bool Traffic::inside(const TrafficCar &car, std::size_t lane) const {
    const auto &path = lanes_[lane];
    return car.lane == lane && path.gate >= 0.0 &&
           car.distance + kCarModels[car.model].length / 2.0 >= path.gate;
}

/**
 * @brief Calcule la vitesse visée par une voiture pour ce pas.
 * @param index Rang de la voiture.
 * @param lightSeconds Temps du cycle des feux.
 * @param closedCrossings Passages à niveau fermés.
 * @param positions Centres monde des voitures au début du pas.
 * @param directions Directions des voitures au début du pas.
 * @param dt Durée du pas, en secondes.
 * @return Vitesse visée, en unités par seconde.
 */
double Traffic::targetSpeed(std::size_t index, double lightSeconds,
                            std::span<const core::InstanceId> closedCrossings,
                            std::span<const railway::RailPoint> positions,
                            std::span<const railway::RailPoint> directions, double dt) {
    auto &car = cars_[index];
    const double half = kCarModels[car.model].length / 2.0;
    // Vitesse naturelle du trajet, selon le conducteur et la météo ; avant un trajet plus lent,
    // la voiture ralentit en douceur pour y entrer à la bonne allure.
    const double own = driverTemperament(car.id, car.model) * caution_;
    const auto &current = lanes_[car.lane];
    double target = current.speedLimit * own;
    if (car.next != kNoLane) {
        const double ahead = lanes_[car.next].speedLimit * own;
        const double room = std::max(0.0, lengthOf(current) - car.distance - half);
        target = std::min(target, std::sqrt(ahead * ahead + 2.0 * kCarComfortBraking * room));
    }
    // Voiture devant : dans l'axe de marche, à moins de kCarLateralClearance de côté, pas en sens
    // inverse. La vitesse visée garde kCarStandstillGap entre les pare-chocs.
    const auto &p = positions[index];
    const auto &d = directions[index];
    // Écart jusqu'à la première voiture arrêtée ou presque devant, plus loin que kCarLookahead :
    // il décide si la place manque derrière un croisement.
    double slowGap = std::numeric_limits<double>::infinity();
    for (std::size_t other = 0; other < cars_.size(); ++other) {
        if (other == index) {
            continue;
        }
        const double vx = positions[other].x - p.x;
        const double vz = positions[other].z - p.z;
        const double forward = vx * d.x + vz * d.z;
        const double lateral = std::abs(vx * d.z - vz * d.x);
        const double facing = directions[other].x * d.x + directions[other].z * d.z;
        if (forward <= 0.0 || forward > kCarKeepClearLookahead || lateral > kCarLateralClearance ||
            facing < -0.3) {
            continue;
        }
        const double gap = forward - half - kCarModels[cars_[other].model].length / 2.0;
        if (cars_[other].speed < kCarSlowSpeed) {
            slowGap = std::min(slowGap, gap);
        }
        if (forward <= kCarLookahead) {
            target = std::min(target, std::max(0.0, (gap - kCarStandstillGap) * 1.5));
        }
    }
    // Prochaine ligne d'arrêt : sur le trajet courant si l'avant ne l'a pas franchie, sinon au
    // début du trajet suivant.
    const auto &lane = lanes_[car.lane];
    std::size_t gateLane = kNoLane;
    double toGate = 0.0;
    if (lane.gate >= 0.0 && car.distance + half < lane.gate) {
        gateLane = car.lane;
        toGate = lane.gate - car.distance - half;
    } else if (car.next != kNoLane && lanes_[car.next].gate >= 0.0) {
        gateLane = car.next;
        toGate = lengthOf(lane) - car.distance + lanes_[car.next].gate - half;
    }
    if (gateLane == kNoLane || toGate > kCarLookahead) {
        return target;
    }
    const auto &gate = lanes_[gateLane];
    bool mayPass = true;
    switch (gate.control) {
    case railway::LaneControl::Light: {
        const auto color = world::trafficLightColor(gate.axis, lightSeconds);
        // À l'orange, une voiture trop près de la ligne pour s'arrêter passe.
        mayPass = color == world::TrafficColor::Green ||
                  (color == world::TrafficColor::Amber && toGate < 0.35);
        break;
    }
    case railway::LaneControl::Stop:
        if (!car.stopDone) {
            mayPass = false;
            if (toGate < 0.25 && car.speed < 0.05) {
                car.waited += dt;
                car.stopDone = car.waited >= kStopSignSeconds;
            }
        }
        break;
    case railway::LaneControl::Crossing:
        mayPass = std::ranges::find(closedCrossings, gate.piece) == closedCrossings.end();
        break;
    case railway::LaneControl::Yield:
    case railway::LaneControl::None:
        break;
    }
    // Ne pas bloquer un passage à niveau ou un carrefour à feux : la voiture n'y entre que si la
    // place existe derrière lui, devant la voiture arrêtée qui la précède.
    if (mayPass && (gate.control == railway::LaneControl::Crossing ||
                    gate.control == railway::LaneControl::Light)) {
        const double clear = lengthOf(gate) - gate.gate + 2.0 * half + kCarStandstillGap;
        mayPass = slowGap - toGate >= clear;
    }
    if (mayPass) {
        // Croisement réservé : aucune voiture engagée sur un trajet qui croise ou rejoint le sien.
        for (const auto &other : cars_) {
            if (other.id == car.id) {
                continue;
            }
            if (std::ranges::any_of(gate.conflicts, [&](std::size_t conflict) {
                    return inside(other, conflict);
                })) {
                mayPass = false;
                break;
            }
        }
    }
    if (!mayPass) {
        target = std::min(target, toGate < 0.02 ? 0.0 : toGate * 1.5);
    }
    return target;
}

/**
 * @brief Fait avancer les voitures.
 * @param seconds Durée écoulée, en secondes ; découpée en pas d'au plus 1/30 s.
 * @param lightSeconds Temps du cycle des feux tricolores, en secondes.
 * @param closedCrossings Passages à niveau dont les barrières ne sont pas levées.
 * @return Aucun (void).
 */
void Traffic::step(double seconds, double lightSeconds,
                   std::span<const core::InstanceId> closedCrossings) {
    if (!std::isfinite(seconds) || seconds <= 0.0 || cars_.empty()) {
        return;
    }
    const auto steps = static_cast<int>(std::ceil(seconds / kMaxStep));
    const double dt = seconds / steps;
    std::vector<railway::RailPoint> positions(cars_.size());
    std::vector<railway::RailPoint> directions(cars_.size());
    std::vector<double> targets(cars_.size());
    for (int stepIndex = 0; stepIndex < steps; ++stepIndex) {
        const double now = lightSeconds - seconds + dt * (stepIndex + 1);
        for (std::size_t index = 0; index < cars_.size(); ++index) {
            positions[index] = pointAt(cars_[index].lane, cars_[index].distance);
            directions[index] = directionAt(cars_[index].lane, cars_[index].distance);
        }
        for (std::size_t index = 0; index < cars_.size(); ++index) {
            targets[index] = targetSpeed(index, now, closedCrossings, positions, directions, dt);
        }
        for (std::size_t index = 0; index < cars_.size(); ++index) {
            auto &car = cars_[index];
            const double change =
                std::clamp(targets[index] - car.speed, -kCarBraking * dt, kCarAcceleration * dt);
            car.speed = std::max(0.0, car.speed + change);
            // Feux stop : décélération franche, ou attente à l'arrêt.
            car.braking = change < -0.5 * kCarAcceleration * dt ||
                          (car.speed < 0.05 && targets[index] < 0.05);
            car.distance += car.speed * dt;
            while (car.distance > lengthOf(lanes_[car.lane])) {
                if (car.next == kNoLane) {
                    car.distance = lengthOf(lanes_[car.lane]);
                    car.speed = 0.0;
                    break;
                }
                car.distance -= lengthOf(lanes_[car.lane]);
                car.lane = car.next;
                car.next = chooseNext(car.lane);
            }
            // Une ligne franchie oublie l'arrêt fait : le prochain stop en demandera un autre.
            const auto &lane = lanes_[car.lane];
            if (lane.gate >= 0.0 &&
                car.distance + kCarModels[car.model].length / 2.0 > lane.gate + 0.1) {
                car.stopDone = false;
                car.waited = 0.0;
            }
        }
    }
}

/**
 * @brief Complète le trafic automatique.
 * @param none Aucun paramètre.
 * @return Nombre de voitures ajoutées.
 */
std::size_t Traffic::populate() {
    const auto wanted =
        std::min(kMaxCars, static_cast<std::size_t>(laneLength_ / kLaneLengthPerCar));
    const auto target = wanted > autoRemoved_ ? wanted - autoRemoved_ : 0;
    auto automatic = static_cast<std::size_t>(
        std::ranges::count_if(cars_, [](const TrafficCar &car) { return !car.manual; }));
    std::vector<std::size_t> open;
    for (std::size_t index = 0; index < lanes_.size(); ++index) {
        // Pas de voiture posée dans un croisement ni sur un demi-tour.
        if (lanes_[index].source != kUTurnLane && lanes_[index].gate < 0.0) {
            open.push_back(index);
        }
    }
    std::size_t added = 0;
    for (int attempt = 0;
         attempt < 400 && automatic < target && !open.empty() && cars_.size() < kMaxCars;
         ++attempt) {
        const auto lane = open[random() % open.size()];
        const double length = lengthOf(lanes_[lane]);
        const double distance = length * static_cast<double>(random() % 1000) / 1000.0;
        const auto point = pointAt(lane, distance);
        const bool crowded = std::ranges::any_of(cars_, [&](const TrafficCar &car) {
            const auto other = pointAt(car.lane, car.distance);
            return std::hypot(other.x - point.x, other.z - point.z) < 2.0 * kCarSpawnClearance;
        });
        if (crowded) {
            continue;
        }
        TrafficCar car;
        car.id = nextId_++;
        car.model = randomModel();
        car.color = random() % kCarColors.size();
        car.lane = lane;
        car.distance = distance;
        car.next = chooseNext(lane);
        cars_.push_back(car);
        ++automatic;
        ++added;
    }
    return added;
}

/**
 * @brief Ajoute une voiture sur le trajet le plus proche d'un point du sol.
 * @param x Abscisse monde du point visé.
 * @param z Ordonnée monde (Z) du point visé.
 * @return Vrai si une voiture a été ajoutée.
 */
bool Traffic::addCarAt(double x, double z) {
    if (cars_.size() >= kMaxCars) {
        return false;
    }
    std::optional<std::pair<std::size_t, double>> best;
    double bestDistance = kCarPickRadius;
    for (std::size_t index = 0; index < lanes_.size(); ++index) {
        const auto &lane = lanes_[index];
        if (lane.source == kUTurnLane) {
            continue;
        }
        for (std::size_t point = 1; point < lane.points.size(); ++point) {
            const auto &a = lane.points[point - 1];
            const auto &b = lane.points[point];
            const double sx = b.x - a.x;
            const double sz = b.z - a.z;
            const double span = sx * sx + sz * sz;
            const double t =
                span > 0.0 ? std::clamp(((x - a.x) * sx + (z - a.z) * sz) / span, 0.0, 1.0) : 0.0;
            const double distance = std::hypot(a.x + sx * t - x, a.z + sz * t - z);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = {index, lane.cumulative[point - 1] + t * std::sqrt(span)};
            }
        }
    }
    if (!best) {
        return false;
    }
    const auto point = pointAt(best->first, best->second);
    const bool crowded = std::ranges::any_of(cars_, [&](const TrafficCar &car) {
        const auto other = pointAt(car.lane, car.distance);
        return std::hypot(other.x - point.x, other.z - point.z) < kCarSpawnClearance;
    });
    if (crowded) {
        return false;
    }
    TrafficCar car;
    car.id = nextId_++;
    car.model = manualModel_++ % kCarModels.size();
    car.color = random() % kCarColors.size();
    car.lane = best->first;
    car.distance = best->second;
    car.next = chooseNext(car.lane);
    car.manual = true;
    cars_.push_back(car);
    return true;
}

/**
 * @brief Retire la voiture la plus proche d'un point du sol.
 * @param x Abscisse monde du point visé.
 * @param z Ordonnée monde (Z) du point visé.
 * @return Vrai si une voiture a été retirée.
 */
bool Traffic::removeCarAt(double x, double z) {
    std::optional<std::size_t> best;
    double bestDistance = kCarPickRadius;
    for (std::size_t index = 0; index < cars_.size(); ++index) {
        const auto point = pointAt(cars_[index].lane, cars_[index].distance);
        const double distance = std::hypot(point.x - x, point.z - z);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = index;
        }
    }
    if (!best) {
        return false;
    }
    if (!cars_[*best].manual) {
        ++autoRemoved_;
    }
    cars_.erase(cars_.begin() + static_cast<std::ptrdiff_t>(*best));
    return true;
}

/**
 * @brief Donne le clignotant d'une voiture.
 * @param car Voiture.
 * @return -1 à gauche, +1 à droite, 0 éteint.
 */
int Traffic::indicatorOf(const TrafficCar &car) const {
    const auto &lane = lanes_[car.lane];
    // Dans un croisement : jusqu'au bout du trajet qui tourne.
    if (lane.gate >= 0.0 && lane.turn != 0) {
        return lane.turn;
    }
    if (car.next == kNoLane) {
        return 0;
    }
    const auto &next = lanes_[car.next];
    const double ahead = lengthOf(lane) - car.distance + std::max(next.gate, 0.0);
    return next.gate >= 0.0 && next.turn != 0 && ahead <= kIndicatorLeadDistance ? next.turn : 0;
}

/**
 * @brief Positionne les voitures pour l'image.
 * @param none Aucun paramètre.
 * @return Une vue par voiture.
 */
std::vector<CarView> Traffic::views() const {
    std::vector<CarView> result;
    result.reserve(cars_.size());
    for (const auto &car : cars_) {
        const auto point = pointAt(car.lane, car.distance);
        const auto direction = directionAt(car.lane, car.distance);
        result.push_back({car.model, point.x, lanes_[car.lane].height, point.z,
                          std::atan2(direction.x, -direction.z), kCarColors[car.color], car.braking,
                          indicatorOf(car)});
    }
    return result;
}

/**
 * @brief Retire toutes les voitures et oublie les retraits du trafic automatique.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Traffic::clear() {
    cars_.clear();
    autoRemoved_ = 0;
}

/**
 * @brief Tire un entier pseudo-aléatoire (xorshift64, graine fixe).
 * @param none Aucun paramètre.
 * @return Entier de 64 bits.
 */
std::uint64_t Traffic::random() {
    seed_ ^= seed_ << 13U;
    seed_ ^= seed_ >> 7U;
    seed_ ^= seed_ << 17U;
    return seed_;
}

/**
 * @brief Tire un modèle selon les poids de kCarModels.
 * @param none Aucun paramètre.
 * @return Rang du modèle.
 */
std::size_t Traffic::randomModel() {
    unsigned total = 0;
    for (const auto &model : kCarModels) {
        total += model.weight;
    }
    auto pick = static_cast<unsigned>(random() % total);
    for (std::size_t index = 0; index < kCarModels.size(); ++index) {
        if (pick < kCarModels[index].weight) {
            return index;
        }
        pick -= kCarModels[index].weight;
    }
    return 0;
}

/**
 * @brief Donne la vitesse naturelle d'une polyligne.
 * @param points Points (X, Z) du trajet.
 * @return Vitesse en unités par seconde.
 */
double laneSpeedLimit(std::span<const railway::RailPoint> points) noexcept {
    if (points.size() < 3) {
        return kCarCruiseSpeed;
    }
    // Courbure la plus forte : écart de cap entre deux segments séparés d'au moins
    // kCurvatureWindow, rapporté à la distance qui les sépare.
    std::vector<double> headings;
    std::vector<double> along;
    headings.reserve(points.size());
    along.reserve(points.size());
    double travelled = 0.0;
    for (std::size_t index = 1; index < points.size(); ++index) {
        const double dx = points[index].x - points[index - 1].x;
        const double dz = points[index].z - points[index - 1].z;
        const double length = std::hypot(dx, dz);
        if (!std::isfinite(length) || length < 1e-6) {
            continue;
        }
        headings.push_back(std::atan2(dz, dx));
        along.push_back(travelled + length * 0.5);
        travelled += length;
    }
    double curvature = 0.0;
    std::size_t later = 0;
    for (std::size_t first = 0; first < headings.size(); ++first) {
        later = std::max(later, first + 1);
        while (later < headings.size() && along[later] - along[first] < kCurvatureWindow) {
            ++later;
        }
        if (later >= headings.size()) {
            break;
        }
        double turn = std::remainder(headings[later] - headings[first], 2.0 * std::numbers::pi);
        curvature = std::max(curvature, std::abs(turn) / (along[later] - along[first]));
    }
    if (curvature < 1e-6) {
        return kCarCruiseSpeed;
    }
    return std::clamp(std::sqrt(kCarLateralAcceleration / curvature), 0.8, kCarCruiseSpeed);
}

/**
 * @brief Donne le tempérament d'un conducteur.
 * @param id Identifiant stable de la voiture.
 * @param model Rang du modèle dans kCarModels.
 * @return Facteur de vitesse.
 */
double driverTemperament(std::uint64_t id, std::size_t model) noexcept {
    std::uint64_t value = id * 0x9E3779B97F4A7C15ULL + 0xD1B54A32D192ED03ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value ^= value >> 31U;
    const double unit = static_cast<double>(value >> 11U) / 9007199254740992.0;
    const double factor = 1.0 + kCarTemperamentSpread * (2.0 * unit - 1.0);
    return model + 1 == kCarModels.size() ? factor * kBusSpeedFactor : factor;
}

/**
 * @brief Donne la prudence des voitures par mauvais temps.
 * @param rain Intensité de la pluie, de 0 à 1.
 * @param snow Intensité de la neige, de 0 à 1.
 * @return Facteur de la vitesse de croisière, de 0,5 à 1.
 */
double weatherCaution(double rain, double snow) noexcept {
    const auto clamp01 = [](double value) {
        return std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0;
    };
    return std::clamp(1.0 - 0.3 * clamp01(rain) - 0.45 * clamp01(snow), 0.5, 1.0);
}

/**
 * @brief Fixe la prudence des conducteurs.
 * @param factor Facteur de la vitesse de croisière.
 * @return Aucun (void).
 */
void Traffic::setCaution(double factor) noexcept {
    caution_ = std::isfinite(factor) ? std::clamp(factor, 0.5, 1.0) : 1.0;
}

} // namespace tinytracks::simulation
