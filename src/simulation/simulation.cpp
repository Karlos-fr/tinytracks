/**
 * @file simulation.cpp
 * @brief Implémente le pas fixe de la flotte (vitesse, déplacement, attelage, collisions et
 *        déraillements), la pose, le dételage, la suppression et la réparation des véhicules et
 *        le choix du train actif.
 */
#include "simulation/simulation.hpp"

#include "core/flat_board.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Tolérance des comparaisons de positions le long de la voie, en unités. */
constexpr double kPointTolerance{1e-4};
/** @brief Demi-largeur de la boîte de clic d'une caisse, en unités. */
constexpr double kPickHalfWidth{0.45};
/** @brief Bas de la boîte de clic d'une caisse au-dessus de son origine, en unités. */
constexpr double kPickBottom{0.1};
/** @brief Haut de la boîte de clic d'une caisse au-dessus de son origine, en unités. */
constexpr double kPickTop{1.2};
/** @brief Pas du glissement qui cherche une place libre le long de la voie, en unités. */
constexpr double kFreeSlotStep{0.25};
/** @brief Nombre de pas de cette recherche dans chaque sens (jusqu'à 15 unités). */
constexpr int kFreeSlotSteps{60};
/** @brief Demi-largeur d'une caisse pour la détection des chevauchements, en unités. */
constexpr double kOverlapHalfWidth{0.36};
/** @brief Retrait des bouts d'une caisse pour la détection des chevauchements, en unités. */
constexpr double kOverlapEndClearance{0.05};
/** @brief Écart de hauteur au-delà duquel deux caisses sont à des étages différents. */
constexpr double kOverlapHeight{0.6};
/** @brief Vitesse sous laquelle un convoi est réputé à l'arrêt, en unités par seconde. */
constexpr double kMovingSpeed{0.05};
/** @brief Nombre de rails les plus proches essayés pour remettre un véhicule sur la voie. */
constexpr std::size_t kRepairRails{12};

/** @brief Rectangle au sol d'une caisse, pour la détection des chevauchements. */
struct BodyBox {
    /** @brief Rang du convoi. */
    std::size_t train{};
    /** @brief Centre de la caisse, en unités du monde. */
    core::Vec3 center;
    /** @brief Cap de la caisse, en radians. */
    double yaw{};
    /** @brief Demi-longueur, en unités. */
    double halfLength{};
};

/**
 * @brief Indique si deux rectangles orientés au sol se chevauchent (axes séparateurs).
 * @param first Premier rectangle.
 * @param second Second rectangle.
 * @return Vrai s'ils se chevauchent, à la même hauteur.
 */
bool overlap(const BodyBox &first, const BodyBox &second) noexcept {
    if (std::abs(first.center.y - second.center.y) > kOverlapHeight) {
        return false;
    }
    const double dx = second.center.x - first.center.x;
    const double dz = second.center.z - first.center.z;
    const double reach = first.halfLength + second.halfLength + 2.0 * kOverlapHalfWidth;
    if (dx * dx + dz * dz > reach * reach) {
        return false;
    }
    // Axes : avant et droite de chaque caisse.
    const std::array<std::array<double, 2>, 4> axes{{{std::sin(first.yaw), -std::cos(first.yaw)},
                                                     {std::cos(first.yaw), std::sin(first.yaw)},
                                                     {std::sin(second.yaw), -std::cos(second.yaw)},
                                                     {std::cos(second.yaw), std::sin(second.yaw)}}};
    const auto radius = [](const BodyBox &box, const std::array<double, 2> &axis) {
        const double forward = std::abs(axis[0] * std::sin(box.yaw) - axis[1] * std::cos(box.yaw));
        const double right = std::abs(axis[0] * std::cos(box.yaw) + axis[1] * std::sin(box.yaw));
        return box.halfLength * forward + kOverlapHalfWidth * right;
    };
    for (const auto &axis : axes) {
        const double distance = std::abs(dx * axis[0] + dz * axis[1]);
        if (distance >= radius(first, axis) + radius(second, axis)) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Donne la demi-longueur d'une caisse sur la voie pour la détection des chevauchements.
 * @param model Modèle de la caisse.
 * @return Demi-longueur raccourcie de kOverlapEndClearance, en unités.
 */
double overlapHalfLength(std::string_view model) noexcept {
    if (model == kSteamLocomotiveModelId) {
        return kSteamHalfLength - kOverlapEndClearance;
    }
    if (model == kTenderModelId) {
        return kTenderHalfLength - kOverlapEndClearance;
    }
    return kWagonHalfLength - kOverlapEndClearance;
}

/**
 * @brief Indique si deux points de voie sont le même point.
 * @param first Premier point.
 * @param second Second point.
 * @return Vrai sur la même route, à kPointTolerance près.
 */
bool samePoint(const TrackPoint &first, const TrackPoint &second) noexcept {
    return first.rail == second.rail && first.route == second.route &&
           std::abs(first.at - second.at) <= kPointTolerance;
}

/**
 * @brief Intersecte un rayon avec une boîte orientée posée sur une caisse.
 * @param ray Rayon de visée.
 * @param body Pièce de la caisse (origine au sol, cap).
 * @param back Bout arrière de la boîte le long de l'avant de la caisse, en unités (négatif).
 * @param front Bout avant de la boîte, en unités.
 * @return Paramètre du rayon au point d'entrée, ou absence sans intersection.
 */
std::optional<double> rayBox(const core::Ray &ray, const core::VehicleInstance &body, double back,
                             double front) noexcept {
    // Repère local : avant (sin cap, -cos cap), droite (cos cap, sin cap), haut Y.
    const double forwardX = std::sin(body.yaw);
    const double forwardZ = -std::cos(body.yaw);
    const double rightX = std::cos(body.yaw);
    const double rightZ = std::sin(body.yaw);
    const double ox = ray.origin.x - body.x;
    const double oy = ray.origin.y - body.y;
    const double oz = ray.origin.z - body.z;
    const std::array<double, 3> origin{ox * rightX + oz * rightZ, oy,
                                       ox * forwardX + oz * forwardZ};
    const std::array<double, 3> direction{ray.direction.x * rightX + ray.direction.z * rightZ,
                                          ray.direction.y,
                                          ray.direction.x * forwardX + ray.direction.z * forwardZ};
    const std::array<double, 3> low{-kPickHalfWidth, kPickBottom, back};
    const std::array<double, 3> high{kPickHalfWidth, kPickTop, front};
    double enter = -std::numeric_limits<double>::infinity();
    double leave = std::numeric_limits<double>::infinity();
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 1e-12) {
            if (origin[axis] < low[axis] || origin[axis] > high[axis]) {
                return std::nullopt;
            }
            continue;
        }
        double t0 = (low[axis] - origin[axis]) / direction[axis];
        double t1 = (high[axis] - origin[axis]) / direction[axis];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
    }
    if (enter > leave) {
        return std::nullopt;
    }
    return enter;
}

} // namespace

/**
 * @brief Remet la simulation à son état initial.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Simulation::reset() noexcept {
    ticks_ = 0;
    fleet_ = {};
    views_.clear();
    events_.clear();
    turnouts_.clear();
    stepStart_.clear();
    stepStartActive_ = {};
    crashSnapshot_.reset();
    impacts_.clear();
}

/**
 * @brief Remplace l'état par celui d'un circuit chargé.
 * @param turnouts Positions des aiguillages hors voie directe, par instance.
 * @param train Train reconstruit et validé, ou absence.
 * @return Aucun (void).
 */
void Simulation::restore(
    std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
    std::optional<Train> train) {
    reset();
    for (const auto &[rail, position] : turnouts) {
        turnouts_.restore(rail, position);
    }
    if (train) {
        train->nameVehicles(nextVehicleId_);
        fleet_.trains.push_back(std::move(*train));
    }
    ensureActive();
    resizeViews();
}

/**
 * @brief Remplace l'état par celui d'un circuit chargé avec sa flotte.
 * @param turnouts Positions des aiguillages hors voie directe, par instance.
 * @param fleet Flotte reconstruite et validée.
 * @return Aucun (void).
 */
void Simulation::restore(
    std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts, Fleet fleet) {
    reset();
    for (const auto &[rail, position] : turnouts) {
        turnouts_.restore(rail, position);
    }
    restoreFleet(std::move(fleet));
}

/**
 * @brief Exécute un pas fixe.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Aucun (void).
 */
void Simulation::step(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                      const railway::RailNetwork &network) {
    ++ticks_;
    turnouts_.retain(rails);
    turnouts_.advance(core::FrameClock::kStepSeconds);
    resizeViews();
    // Véhicules déraillés d'abord, dans l'ordre de leur déraillement.
    stepWrecks(fleet_.wrecks, core::FrameClock::kStepSeconds, core::FlatBoard::kHalfExtent,
               impacts_);
    auto &trains = fleet_.trains;
    // Instantané du début du pas, pour qu'Annuler revienne avant un choc ; inutile si rien ne
    // roule.
    const bool moving = std::ranges::any_of(
        trains, [](const Train &train) { return std::abs(train.speed()) > 0.0; });
    if (moving) {
        stepStart_ = trains;
        stepStartActive_ = fleet_.active;
    } else {
        stepStart_.clear();
    }
    // Convois en marche au début du pas : seuls ceux-là peuvent s'arrêter sur un dételeur.
    std::vector<core::InstanceId> rolling;
    for (const auto &train : trains) {
        if (std::abs(train.speed()) > 0.0 && !train.vehicles().empty()) {
            rolling.push_back(train.vehicles().front().id);
        }
    }
    std::vector<std::vector<TrackSpan>> spans;
    spans.reserve(trains.size());
    for (const auto &train : trains) {
        spans.push_back(train.footprint(catalog, rails, network, &turnouts_));
    }
    std::vector<Derailing> pending;
    const auto marked = [&pending](std::size_t index) {
        return std::ranges::any_of(pending,
                                   [index](const Derailing &item) { return item.train == index; });
    };
    // Ordre de traitement explicite : la flotte, du plus ancien convoi au plus récent. Un convoi
    // qui en rejoint un autre s'y attelle aussitôt, avant que le suivant ne bouge ; un convoi
    // accidenté ne bouge plus et déraille à la fin du pas.
    for (std::size_t index = 0; index < trains.size(); ++index) {
        if (marked(index)) {
            continue;
        }
        auto &train = trains[index];
        train.updateSpeed(core::FrameClock::kStepSeconds);
        const double speed = train.speed();
        const double distance = speed * core::FrameClock::kStepSeconds;
        const auto obstacles = obstaclesFor(spans, index);
        const auto report = train.move(distance, catalog, rails, network, &turnouts_, obstacles);
        if (!report.valid) {
            // Voie disparue sous le convoi : il déraille, tombe de sa dernière pose ; sans pose
            // connue, il reste figé jusqu'au retour de sa voie.
            train.halt();
            views_[index].stranded = true;
            spans[index].clear();
            if (!views_[index].parts.empty()) {
                const auto velocity = worldVelocity(index, speed);
                pending.push_back({index,
                                   {velocity.x * std::abs(speed), velocity.y * std::abs(speed)},
                                   crashViolence(speed),
                                   train.vehicles().front().id.value % 2 == 0 ? 1.0 : -1.0,
                                   endPoint(index, speed >= 0.0),
                                   false});
            }
            continue;
        }
        views_[index].stranded = false;
        if (report.moved != 0.0) {
            spans[index] = train.footprint(catalog, rails, network, &turnouts_);
        }
        if (report.trackEnd && std::abs(speed) > kTrackEndDerailSpeed) {
            // Bout de voie pris trop vite : le convoi file tout droit hors de la voie.
            refreshView(index, catalog, rails, network);
            const auto velocity = worldVelocity(index, speed);
            pending.push_back({index,
                               {velocity.x * std::abs(speed), velocity.y * std::abs(speed)},
                               crashViolence(speed),
                               train.vehicles().front().id.value % 2 == 0 ? 1.0 : -1.0,
                               endPoint(index, speed >= 0.0),
                               true});
            continue;
        }
        if (!report.contact) {
            continue;
        }
        const std::size_t other = report.contact->owner;
        const bool moverFront = distance > 0.0;
        const auto otherFront =
            trains[other].bufferPoint(true, catalog, rails, network, &turnouts_);
        const auto otherBack =
            trains[other].bufferPoint(false, catalog, rails, network, &turnouts_);
        const bool hitRear = otherBack && samePoint(*otherBack, report.contact->entry);
        const bool hitFront = otherFront && samePoint(*otherFront, report.contact->entry);
        // Vitesse de rapprochement : la nôtre, moins celle de l'autre convoi le long de notre
        // marche (son avant pointe dans notre sens s'il est touché par son tampon arrière).
        const double otherAlong = trains[other].speed() * (hitRear ? 1.0 : -1.0);
        const double closing = std::abs(speed) - otherAlong;
        if (closing <= 1e-9) {
            // L'autre convoi s'éloigne au moins aussi vite : simple butée, sans attelage (par
            // exemple une partie dételée qui roule encore derrière son train).
            continue;
        }
        if ((!hitRear && !hitFront) || closing > kDockingSpeed + 1e-9) {
            // Collision : les deux convois déraillent à la fin du pas.
            refreshView(index, catalog, rails, network);
            refreshView(other, catalog, rails, network);
            collide(index, other, closing, endPoint(index, moverFront), pending);
            continue;
        }
        const auto joined = join(index, other, moverFront, hitRear, catalog, rails, network);
        if (!joined) {
            trains[index].halt();
            continue;
        }
        events_.push_back(SimulationEvent::Coupled);
        // Le convoi attelé prend le plus petit des deux rangs ; l'autre est retiré.
        const std::size_t removed = std::max(index, other);
        spans.erase(spans.begin() + static_cast<std::ptrdiff_t>(removed));
        spans[*joined] = trains[*joined].footprint(catalog, rails, network, &turnouts_);
        for (auto &item : pending) {
            if (item.train > removed) {
                --item.train;
            }
        }
        if (other < index) {
            // Notre rang a disparu : le convoi suivant a pris sa place.
            --index;
        }
    }
    // Pièces à jour de chaque convoi, puis chevauchements entre convois de voies différentes.
    for (std::size_t index = 0; index < trains.size(); ++index) {
        if (!marked(index)) {
            refreshView(index, catalog, rails, network);
        }
    }
    detectOverlaps(pending);
    if (!pending.empty()) {
        derail(std::move(pending));
    }
    uncoupleStopped(rolling, catalog, rails, network);
    ensureActive();
}

/**
 * @brief Dételle les convois arrêtés sur une section de dételage.
 * @param stopping Premiers véhicules des convois qui roulaient au début du pas.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Aucun (void).
 */
void Simulation::uncoupleStopped(std::span<const core::InstanceId> stopping,
                                 const railway::RailCatalog &catalog,
                                 const railway::PlacedRailList &rails,
                                 const railway::RailNetwork &network) {
    const auto onUncoupler = [&](const TrackCursor &cursor) {
        const auto *rail = rails.find(cursor.rail);
        const auto *piece =
            rail == nullptr ? nullptr : railway::findCatalogPiece(catalog, rail->type.value);
        return piece != nullptr && piece->uncoupler;
    };
    // Du dernier convoi au premier : dételer insère les parties juste après leur convoi, sans
    // décaler les rangs restant à examiner.
    for (std::size_t index = fleet_.trains.size(); index-- > 0;) {
        const Train &train = fleet_.trains[index];
        const auto vehicles = train.vehicles();
        if (vehicles.size() < 2 || train.speed() != 0.0 || train.targetSpeed() != 0.0 ||
            std::ranges::find(stopping, vehicles.front().id) == stopping.end()) {
            continue;
        }
        // Attelages au-dessus d'un dételeur, mesurés au milieu des centres de deux voisins.
        std::vector<std::size_t> joints;
        for (std::size_t joint = 0; joint + 1 < vehicles.size(); ++joint) {
            auto middle = train.vehicleCursor(joint, catalog, rails, network, &turnouts_);
            const double gap = train.vehicleOffset(joint + 1) - train.vehicleOffset(joint);
            if (middle &&
                advanceCursor(*middle, -gap / 2.0, catalog, rails, network, &turnouts_,
                              train.heldRoutes()) &&
                onUncoupler(*middle)) {
                joints.push_back(joint);
            }
        }
        // Du dernier attelage au premier : le convoi avant garde son rang à chaque coupure.
        bool cut = false;
        for (auto joint = joints.rbegin(); joint != joints.rend(); ++joint) {
            cut = uncouple(index, *joint, catalog, rails, network) || cut;
        }
        if (cut) {
            events_.push_back(SimulationEvent::Uncoupled);
        }
    }
}

/**
 * @brief Recalcule les pièces d'un convoi.
 * @param index Rang du convoi.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Aucun (void).
 */
void Simulation::refreshView(std::size_t index, const railway::RailCatalog &catalog,
                             const railway::PlacedRailList &rails,
                             const railway::RailNetwork &network) {
    resizeViews();
    if (index >= fleet_.trains.size()) {
        return;
    }
    const auto &train = fleet_.trains[index];
    auto &view = views_[index];
    auto parts = train.vehicleInstances(catalog, rails, network, &turnouts_);
    if (!parts) {
        view.stranded = true;
        return;
    }
    view.stranded = false;
    view.parts = std::move(*parts);
    view.bodies.clear();
    std::size_t next = 0;
    for (const auto &vehicle : train.vehicles()) {
        view.bodies.push_back(next);
        next += vehiclePartCount(vehicle.kind);
    }
}

/**
 * @brief Donne la direction horizontale de la marche d'un convoi, d'après la caisse qui mène.
 * @param index Rang du convoi.
 * @param speed Vitesse signée du convoi, dont seul le signe compte.
 * @return Direction unitaire de la marche (avant du convoi à l'arrêt), nulle sans pièces.
 */
core::Vec2 Simulation::worldVelocity(std::size_t index, double speed) const noexcept {
    if (index >= fleet_.trains.size() || index >= views_.size()) {
        return {};
    }
    const auto &train = fleet_.trains[index];
    const auto &view = views_[index];
    const auto vehicles = train.vehicles();
    if (view.bodies.size() != vehicles.size() || vehicles.empty()) {
        return {};
    }
    // La caisse qui mène : la première en marche avant, la dernière en marche arrière.
    const bool backward = speed < 0.0;
    const std::size_t lead = backward ? vehicles.size() - 1 : 0;
    const auto &body = view.parts[view.bodies[lead]];
    // Le cap de la caisse regarde vers l'avant du véhicule ; un véhicule retourné regarde vers
    // l'arrière du convoi.
    const double sign = (vehicles[lead].reversed ? -1.0 : 1.0) * (backward ? -1.0 : 1.0);
    return {sign * std::sin(body.yaw), -sign * std::cos(body.yaw)};
}

/**
 * @brief Donne le point d'un bout de convoi, pour situer un choc.
 * @param index Rang du convoi.
 * @param ahead Vrai pour le bout avant du convoi, faux pour le bout arrière.
 * @return Point au sol.
 */
core::Vec3 Simulation::endPoint(std::size_t index, bool ahead) const noexcept {
    if (index >= fleet_.trains.size() || index >= views_.size()) {
        return {};
    }
    const auto &train = fleet_.trains[index];
    const auto &view = views_[index];
    const auto vehicles = train.vehicles();
    if (view.bodies.size() != vehicles.size() || vehicles.empty()) {
        return {};
    }
    const std::size_t end = ahead ? 0 : vehicles.size() - 1;
    std::size_t bodyIndex = view.bodies[end];
    if (!ahead && vehicles[end].kind == VehicleKind::Steam && !vehicles[end].reversed) {
        // Le bout arrière d'une vapeur à l'endroit est son tender.
        bodyIndex += kSteamLocomotiveParts;
    }
    const auto &body = view.parts[std::min(bodyIndex, view.parts.size() - 1)];
    const double sign = (vehicles[end].reversed ? -1.0 : 1.0) * (ahead ? 1.0 : -1.0);
    const double reach = overlapHalfLength(body.model);
    return {body.x + sign * std::sin(body.yaw) * reach, body.y,
            body.z - sign * std::cos(body.yaw) * reach};
}

/**
 * @brief Marque deux convois qui se heurtent.
 * @param first Rang du premier convoi.
 * @param second Rang du second convoi.
 * @param closing Vitesse de rapprochement, en unités par seconde.
 * @param impact Point du choc.
 * @param pending Déraillements du pas, complétés sans doublon.
 * @return Aucun (void).
 */
void Simulation::collide(std::size_t first, std::size_t second, double closing, core::Vec3 impact,
                         std::vector<Derailing> &pending) const {
    const auto &trains = fleet_.trains;
    const auto firstVelocity = worldVelocity(first, trains[first].speed());
    const auto secondVelocity = worldVelocity(second, trains[second].speed());
    const double firstSpeed = std::abs(trains[first].speed());
    const double secondSpeed = std::abs(trains[second].speed());
    const auto firstMass = static_cast<double>(trains[first].vehicles().size());
    const auto secondMass = static_cast<double>(trains[second].vehicles().size());
    // Quantité de mouvement partagée : chaque véhicule pèse autant.
    const core::Vec2 shared{
        (firstMass * firstVelocity.x * firstSpeed + secondMass * secondVelocity.x * secondSpeed) /
            (firstMass + secondMass),
        (firstMass * firstVelocity.y * firstSpeed + secondMass * secondVelocity.y * secondSpeed) /
            (firstMass + secondMass)};
    // Écart latéral de part et d'autre de la ligne de choc : d'après l'angle des deux marches,
    // ou la parité de l'identifiant de tête pour un choc dans l'axe.
    const double cross = firstVelocity.x * secondVelocity.y - firstVelocity.y * secondVelocity.x;
    double side = cross > 1e-3 ? 1.0 : (cross < -1e-3 ? -1.0 : 0.0);
    if (side == 0.0) {
        side = trains[first].vehicles().front().id.value % 2 == 0 ? 1.0 : -1.0;
    }
    const double violence = crashViolence(closing);
    for (const auto &[train, sign] : {std::pair{first, side}, std::pair{second, -side}}) {
        if (std::ranges::none_of(pending,
                                 [train](const Derailing &item) { return item.train == train; })) {
            pending.push_back({train, shared, violence, sign, impact, true});
        }
    }
}

/**
 * @brief Cherche les caisses de convois différents qui se chevauchent.
 * @param pending Déraillements du pas, complétés.
 * @return Aucun (void).
 */
void Simulation::detectOverlaps(std::vector<Derailing> &pending) const {
    const auto &trains = fleet_.trains;
    std::vector<BodyBox> boxes;
    for (std::size_t index = 0; index < trains.size() && index < views_.size(); ++index) {
        const bool derailing = std::ranges::any_of(
            pending, [index](const Derailing &item) { return item.train == index; });
        if (views_[index].stranded || derailing) {
            continue;
        }
        for (const auto &part : views_[index].parts) {
            if (isBodyModel(part.model)) {
                boxes.push_back(
                    {index, {part.x, part.y, part.z}, part.yaw, overlapHalfLength(part.model)});
            }
        }
    }
    // Ordre explicite : chaque paire une fois, dans l'ordre de la flotte.
    for (std::size_t a = 0; a < boxes.size(); ++a) {
        for (std::size_t b = a + 1; b < boxes.size(); ++b) {
            const auto &first = boxes[a];
            const auto &second = boxes[b];
            if (first.train == second.train) {
                continue;
            }
            const double firstSpeed = std::abs(trains[first.train].speed());
            const double secondSpeed = std::abs(trains[second.train].speed());
            if ((firstSpeed < kMovingSpeed && secondSpeed < kMovingSpeed) ||
                !overlap(first, second)) {
                continue;
            }
            const auto firstVelocity = worldVelocity(first.train, trains[first.train].speed());
            const auto secondVelocity = worldVelocity(second.train, trains[second.train].speed());
            const double closing =
                std::hypot(firstVelocity.x * firstSpeed - secondVelocity.x * secondSpeed,
                           firstVelocity.y * firstSpeed - secondVelocity.y * secondSpeed);
            const core::Vec3 impact{(first.center.x + second.center.x) * 0.5,
                                    (first.center.y + second.center.y) * 0.5,
                                    (first.center.z + second.center.z) * 0.5};
            collide(first.train, second.train, closing, impact, pending);
        }
    }
}

/**
 * @brief Fait dérailler les convois marqués.
 * @param pending Déraillements du pas.
 * @return Aucun (void).
 */
void Simulation::derail(std::vector<Derailing> pending) {
    auto &trains = fleet_.trains;
    std::ranges::sort(pending, std::greater<>{}, &Derailing::train);
    const bool collision = std::ranges::any_of(pending, &Derailing::collision);
    if (collision && !stepStart_.empty()) {
        // Annuler revient au début du pas du choc, convois accidentés arrêtés.
        Fleet before{stepStart_, stepStartActive_, fleet_.wrecks};
        for (auto &train : before.trains) {
            const bool involved = std::ranges::any_of(pending, [&](const Derailing &item) {
                return std::ranges::any_of(trains[item.train].vehicles(),
                                           [&](const Vehicle &vehicle) {
                                               return train.findVehicle(vehicle.id).has_value();
                                           });
            });
            if (involved) {
                train.halt();
            }
        }
        crashSnapshot_ = std::move(before);
    }
    std::vector<Wreck> fresh;
    for (const auto &item : pending) {
        const auto &train = trains[item.train];
        const auto &view = views_[item.train];
        const auto vehicles = train.vehicles();
        if (view.bodies.size() != vehicles.size()) {
            continue;
        }
        // Rang depuis le point de choc : le bout du convoi le plus proche du choc est le rang 0.
        const auto &head = view.parts[view.bodies.front()];
        const auto &tail = view.parts[view.bodies.back()];
        const double headDistance = std::hypot(head.x - item.impact.x, head.z - item.impact.z);
        const double tailDistance = std::hypot(tail.x - item.impact.x, tail.z - item.impact.z);
        const bool fromHead = headDistance <= tailDistance;
        const double speed = std::hypot(item.velocity.x, item.velocity.y);
        const double forwardX = speed > 1e-9 ? item.velocity.x / speed : 0.0;
        const double forwardZ = speed > 1e-9 ? item.velocity.y / speed : 0.0;
        bool steam = false;
        std::vector<Wreck> convoy;
        for (std::size_t rank = 0; rank < vehicles.size(); ++rank) {
            const std::size_t index = fromHead ? rank : vehicles.size() - 1 - rank;
            const auto &vehicle = vehicles[index];
            const auto &body = view.parts[view.bodies[index]];
            // Sans élan (voie disparue à l'arrêt), chaque caisse tombe d'après son propre cap.
            DerailKick kick{forwardX, forwardZ, speed, item.violence, item.side, rank};
            if (speed <= 1e-9) {
                kick.forwardX = std::sin(body.yaw);
                kick.forwardZ = -std::cos(body.yaw);
            }
            convoy.push_back(makeWreck(vehicle.id, vehicle.kind, false, body, kick));
            if (vehicle.kind == VehicleKind::Steam) {
                steam = true;
                const std::size_t tender = view.bodies[index] + kSteamLocomotiveParts;
                if (tender < view.parts.size()) {
                    kick.side = -kick.side;
                    convoy.push_back(
                        makeWreck(vehicle.id, vehicle.kind, true, view.parts[tender], kick));
                }
            }
        }
        // Les véhicules gardent l'ordre du convoi dans la liste des déraillés.
        if (fromHead) {
            fresh.insert(fresh.end(), convoy.begin(), convoy.end());
        } else {
            fresh.insert(fresh.end(), convoy.rbegin(), convoy.rend());
        }
        impacts_.push_back({item.impact, 2.0 + 10.0 * item.violence, steam});
        trains.erase(trains.begin() + static_cast<std::ptrdiff_t>(item.train));
        views_.erase(views_.begin() + static_cast<std::ptrdiff_t>(item.train));
    }
    fleet_.wrecks.insert(fleet_.wrecks.end(), fresh.begin(), fresh.end());
    events_.push_back(SimulationEvent::Derailed);
}

/**
 * @brief Construit les portions de voie occupées par tous les convois sauf un.
 * @param spans Portions de chaque convoi.
 * @param except Rang du convoi exclu.
 * @return Obstacles pour ce convoi.
 */
std::vector<ObstacleSpan> Simulation::obstaclesFor(std::span<const std::vector<TrackSpan>> spans,
                                                   std::size_t except) {
    std::vector<ObstacleSpan> result;
    for (std::size_t owner = 0; owner < spans.size(); ++owner) {
        if (owner == except) {
            continue;
        }
        for (const auto &span : spans[owner]) {
            result.push_back({owner, span});
        }
    }
    return result;
}

/**
 * @brief Attelle deux convois dont les tampons se touchent.
 * @param mover Rang du convoi dont le bout touche l'autre.
 * @param other Rang du convoi touché.
 * @param moverFront Vrai si c'est le tampon avant de mover qui touche.
 * @param otherRear Vrai si other est touché par son tampon arrière.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Rang du convoi attelé, ou absence.
 */
std::optional<std::size_t> Simulation::join(std::size_t mover, std::size_t other, bool moverFront,
                                            bool otherRear, const railway::RailCatalog &catalog,
                                            const railway::PlacedRailList &rails,
                                            const railway::RailNetwork &network) {
    auto &trains = fleet_.trains;
    if (mover == other || mover >= trains.size() || other >= trains.size()) {
        return std::nullopt;
    }
    const Train &first = trains[mover];
    // L'autre convoi regarde dans notre sens s'il est touché par l'avant sur son arrière, ou par
    // l'arrière sur son avant ; sinon il est retourné pour suivre notre repère.
    std::optional<Train> aligned = trains[other];
    if (moverFront != otherRear) {
        aligned = trains[other].reversed(catalog, rails, network, &turnouts_);
    }
    if (!aligned) {
        return std::nullopt;
    }
    std::vector<Vehicle> vehicles;
    TrackCursor front;
    std::size_t joint{};
    if (moverFront) {
        vehicles.assign(aligned->vehicles().begin(), aligned->vehicles().end());
        joint = vehicles.size() - 1;
        vehicles.insert(vehicles.end(), first.vehicles().begin(), first.vehicles().end());
        front = aligned->cursor();
    } else {
        vehicles.assign(first.vehicles().begin(), first.vehicles().end());
        joint = vehicles.size() - 1;
        vehicles.insert(vehicles.end(), aligned->vehicles().begin(), aligned->vehicles().end());
        front = first.cursor();
    }
    std::vector<OccupiedRoute> held(first.heldRoutes().begin(), first.heldRoutes().end());
    held.insert(held.end(), aligned->heldRoutes().begin(), aligned->heldRoutes().end());
    auto merged =
        Train::assemble(front, std::move(vehicles), catalog, rails, network, &turnouts_, held);
    if (!merged) {
        return std::nullopt;
    }
    // Quantité de mouvement partagée, chaque véhicule pesant autant : l'attelage freine un peu.
    const auto firstCount = static_cast<double>(first.vehicles().size());
    const auto otherCount = static_cast<double>(aligned->vehicles().size());
    const double speed =
        (firstCount * first.speed() + otherCount * aligned->speed()) / (firstCount + otherCount);
    const double target = first.hasLocomotive() ? first.targetSpeed() : aligned->targetSpeed();
    merged->setMotion(speed, target);
    merged->setOdometer(first.odometer());
    merged->startBounce(joint);
    merged->startBounce(joint + 1);
    const std::size_t kept = std::min(mover, other);
    const std::size_t removed = std::max(mover, other);
    trains[kept] = normalized(std::move(*merged), catalog, rails, network);
    trains.erase(trains.begin() + static_cast<std::ptrdiff_t>(removed));
    views_.erase(views_.begin() + static_cast<std::ptrdiff_t>(removed));
    views_[kept] = {};
    return kept;
}

/**
 * @brief Oriente un convoi pour que sa première locomotive regarde vers l'avant.
 * @param train Convoi à orienter.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Convoi orienté.
 */
Train Simulation::normalized(Train train, const railway::RailCatalog &catalog,
                             const railway::PlacedRailList &rails,
                             const railway::RailNetwork &network) const {
    const auto lead = train.leadLocomotive();
    if (!lead || !train.vehicles()[*lead].reversed) {
        return train;
    }
    auto turned = train.reversed(catalog, rails, network, &turnouts_);
    return turned ? std::move(*turned) : std::move(train);
}

/**
 * @brief Bascule un aiguillage à la demande du joueur, sauf sous un convoi ou en transition.
 * @param rail Instance visée.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Nouvelle position commandée, ou motif typé du refus.
 */
std::expected<railway::TurnoutPosition, railway::TurnoutSwitchError>
Simulation::toggleTurnout(core::InstanceId rail, const railway::RailCatalog &catalog,
                          const railway::PlacedRailList &rails,
                          const railway::RailNetwork &network) {
    std::vector<core::InstanceId> occupied;
    for (const auto &train : fleet_.trains) {
        const double speed = train.speed();
        const double reach = std::abs(speed) * railway::kTurnoutTransitionSeconds;
        const double ahead = kTurnoutClearance + (speed > 0.0 ? reach : 0.0);
        const double behind = kTurnoutClearance + (speed < 0.0 ? reach : 0.0);
        for (const auto id :
             train.occupiedRails(catalog, rails, network, &turnouts_, behind, ahead)) {
            if (std::ranges::find(occupied, id) == occupied.end()) {
                occupied.push_back(id);
            }
        }
    }
    return turnouts_.toggle(rail, catalog, rails, occupied);
}

/**
 * @brief Énumère les rails qui portent un convoi.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Identifiants sans doublon.
 */
std::vector<core::InstanceId> Simulation::occupiedRails(const railway::RailCatalog &catalog,
                                                        const railway::PlacedRailList &rails,
                                                        const railway::RailNetwork &network) const {
    std::vector<core::InstanceId> occupied;
    for (const auto &train : fleet_.trains) {
        for (const auto id : train.occupiedRails(catalog, rails, network, &turnouts_)) {
            if (std::ranges::find(occupied, id) == occupied.end()) {
                occupied.push_back(id);
            }
        }
    }
    return occupied;
}

/**
 * @brief Expose les positions et transitions des aiguillages.
 * @param none Aucun paramètre.
 * @return Référence valable jusqu'à la prochaine modification de la simulation.
 */
const railway::TurnoutBoard &Simulation::turnouts() const noexcept {
    return turnouts_;
}

/**
 * @brief Pose un train seul à l'arrêt sur un rail, en remplaçant toute la flotte.
 * @param rail Instance qui porte l'arrière du train.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @param wagons Nombre de wagons porte-conteneurs.
 * @param kind Locomotive de tête.
 * @return Vrai si le train a été posé tout entier.
 */
bool Simulation::placeTrain(core::InstanceId rail, const railway::RailCatalog &catalog,
                            const railway::PlacedRailList &rails,
                            const railway::RailNetwork &network, std::size_t wagons,
                            LocomotiveKind kind) {
    auto placed = Train::placeOnRail(rail, catalog, rails, network, &turnouts_, wagons, kind);
    if (!placed) {
        return false;
    }
    placed->nameVehicles(nextVehicleId_);
    fleet_.wrecks.clear();
    fleet_.trains.clear();
    fleet_.trains.push_back(std::move(*placed));
    fleet_.active = {};
    ensureActive();
    views_.clear();
    resizeViews();
    return true;
}

/**
 * @brief Expose le train actif.
 * @param none Aucun paramètre.
 * @return Convoi actif, ou nullptr.
 */
const Train *Simulation::train() const noexcept {
    const auto index = activeIndex();
    return index ? &fleet_.trains[*index] : nullptr;
}

/**
 * @brief Donne le rang du train actif dans la flotte.
 * @param none Aucun paramètre.
 * @return Rang, ou absence.
 */
std::optional<std::size_t> Simulation::activeIndex() const noexcept {
    if (!fleet_.active.valid()) {
        return std::nullopt;
    }
    const auto index = trainOf(fleet_.active);
    if (!index || !fleet_.trains[*index].hasLocomotive()) {
        return std::nullopt;
    }
    return index;
}

/**
 * @brief Rend actif un convoi s'il compte une locomotive.
 * @param train Rang du convoi dans la flotte.
 * @return Vrai si le convoi est désormais actif.
 */
bool Simulation::activate(std::size_t train) noexcept {
    if (train >= fleet_.trains.size()) {
        return false;
    }
    const auto &chosen = fleet_.trains[train];
    const auto lead = chosen.leadLocomotive();
    if (!lead) {
        return false;
    }
    fleet_.active = chosen.vehicles()[*lead].id;
    return true;
}

/**
 * @brief Expose les convois.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'à la prochaine modification de la flotte.
 */
std::span<const Train> Simulation::trains() const noexcept {
    return fleet_.trains;
}

/**
 * @brief Expose la flotte entière.
 * @param none Aucun paramètre.
 * @return Référence valable jusqu'à la prochaine modification.
 */
const Fleet &Simulation::fleet() const noexcept {
    return fleet_;
}

/**
 * @brief Remplace la flotte.
 * @param fleet Flotte enregistrée.
 * @return Aucun (void).
 */
void Simulation::restoreFleet(Fleet fleet) {
    fleet_ = std::move(fleet);
    for (const auto &train : fleet_.trains) {
        for (const auto &vehicle : train.vehicles()) {
            nextVehicleId_ = std::max(nextVehicleId_, vehicle.id.value + 1);
        }
    }
    for (const auto &wreck : fleet_.wrecks) {
        nextVehicleId_ = std::max(nextVehicleId_, wreck.id.value + 1);
    }
    views_.clear();
    resizeViews();
    ensureActive();
}

/**
 * @brief Compte les véhicules en jeu.
 * @param none Aucun paramètre.
 * @return Somme des véhicules de tous les convois et des véhicules déraillés (une vapeur et
 *         son tender comptent pour un).
 */
std::size_t Simulation::vehicleCount() const noexcept {
    std::size_t count = 0;
    for (const auto &train : fleet_.trains) {
        count += train.vehicles().size();
    }
    count += static_cast<std::size_t>(
        std::ranges::count_if(fleet_.wrecks, [](const Wreck &wreck) { return !wreck.tender; }));
    return count;
}

/**
 * @brief Transmet la commande accélérer au train actif.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Simulation::accelerateTrain() noexcept {
    if (const auto index = activeIndex()) {
        fleet_.trains[*index].accelerate();
    }
}

/**
 * @brief Transmet la commande ralentir au train actif.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Simulation::decelerateTrain() noexcept {
    if (const auto index = activeIndex()) {
        fleet_.trains[*index].decelerate();
    }
}

/**
 * @brief Transmet la commande arrêter au train actif.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Simulation::stopTrain() noexcept {
    if (const auto index = activeIndex()) {
        fleet_.trains[*index].stop();
    }
}

/**
 * @brief Évalue une pose de véhicules sans rien changer.
 * @param group Véhicules de l'avant vers l'arrière.
 * @param front Curseur du centre du premier véhicule, orienté vers l'avant du groupe.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Pose envisagée.
 */
PlacementPlan Simulation::planPlacement(std::vector<Vehicle> group, const TrackCursor &front,
                                        const railway::RailCatalog &catalog,
                                        const railway::PlacedRailList &rails,
                                        const railway::RailNetwork &network) const {
    if (group.empty()) {
        return {};
    }
    if (vehicleCount() + group.size() > kMaxRollingStock) {
        PlacementPlan refused;
        refused.refusal = PlacementRefusal::TooMany;
        return refused;
    }
    std::vector<std::vector<TrackSpan>> spans;
    spans.reserve(fleet_.trains.size());
    for (const auto &train : fleet_.trains) {
        spans.push_back(train.footprint(catalog, rails, network, &turnouts_));
    }
    const auto obstacles = obstaclesFor(spans, spans.size());
    auto plan = planAt(group, front, obstacles, catalog, rails, network);
    if (plan.refusal != PlacementRefusal::Occupied) {
        return plan;
    }
    // Visée sur un véhicule : la pose glisse le long de la voie jusqu'à la place libre la plus
    // proche, où l'aimantation l'attelle au bout du convoi touché ; le plus petit glissement
    // gagne, l'avant d'abord à égalité.
    for (int step = 1; step <= kFreeSlotSteps; ++step) {
        for (const double direction : {1.0, -1.0}) {
            TrackCursor shifted = front;
            const auto moved = advanceCursor(shifted, direction * kFreeSlotStep * step, catalog,
                                             rails, network, &turnouts_);
            if (!moved || moved->blocked) {
                continue;
            }
            auto other = planAt(group, shifted, obstacles, catalog, rails, network);
            if (other.allowed) {
                return other;
            }
        }
    }
    return plan;
}

/**
 * @brief Évalue une pose à un point de voie donné, aimantation comprise.
 * @param group Véhicules de l'avant vers l'arrière.
 * @param front Curseur du centre du premier véhicule, orienté vers l'avant du groupe.
 * @param obstacles Portions de voie occupées par les convois de la flotte.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Pose envisagée.
 */
PlacementPlan Simulation::planAt(const std::vector<Vehicle> &group, const TrackCursor &front,
                                 std::span<const ObstacleSpan> obstacles,
                                 const railway::RailCatalog &catalog,
                                 const railway::PlacedRailList &rails,
                                 const railway::RailNetwork &network) const {
    PlacementPlan plan;
    auto candidate = Train::assemble(front, group, catalog, rails, network, &turnouts_);
    if (!candidate) {
        return plan;
    }
    // Aimantation : le bout le plus proche d'un convoi, à moins de kCouplingSnapDistance au-delà
    // de l'écart d'attelage, attire la pose jusqu'à l'écart exact.
    const double reach = kCouplingGap + kCouplingSnapDistance;
    const auto ahead = candidate->scan(true, reach, catalog, rails, network, &turnouts_, obstacles);
    const auto behind =
        candidate->scan(false, reach, catalog, rails, network, &turnouts_, obstacles);
    std::optional<std::pair<bool, ObstacleHit>> nearest;
    if (ahead) {
        nearest = std::pair{true, *ahead};
    }
    if (behind && (!nearest || behind->distance < nearest->second.distance)) {
        nearest = std::pair{false, *behind};
    }
    if (nearest && nearest->second.distance > kCouplingGap + 1e-9) {
        const double shift = nearest->second.distance - kCouplingGap;
        TrackCursor moved = front;
        const auto advanced = advanceCursor(moved, nearest->first ? shift : -shift, catalog, rails,
                                            network, &turnouts_, candidate->heldRoutes());
        if (advanced && !advanced->blocked) {
            std::vector<OccupiedRoute> held(candidate->heldRoutes().begin(),
                                            candidate->heldRoutes().end());
            if (auto snapped = Train::assemble(moved, group, catalog, rails, network, &turnouts_,
                                               std::move(held))) {
                candidate = std::move(snapped);
            }
        }
    }
    plan.parts = candidate->vehicleInstances(catalog, rails, network, &turnouts_)
                     .value_or(std::vector<core::VehicleInstance>{});
    // Sur un véhicule, ou plus près qu'un attelage d'un bout : refus. À l'écart exact : attelage.
    const auto own = candidate->footprint(catalog, rails, network, &turnouts_);
    for (const auto &span : own) {
        for (const auto &obstacle : obstacles) {
            const auto &other = obstacle.span;
            if (other.rail == span.rail && other.route == span.route &&
                std::min(other.to, span.to) - std::max(other.from, span.from) > 1e-3) {
                plan.refusal = PlacementRefusal::Occupied;
                plan.candidate = std::move(*candidate);
                return plan;
            }
        }
    }
    for (const bool atFront : {true, false}) {
        const auto hit = candidate->scan(atFront, kCouplingGap + 1e-3, catalog, rails, network,
                                         &turnouts_, obstacles);
        if (!hit) {
            continue;
        }
        const auto &owner = fleet_.trains[hit->owner];
        const auto ownerBack = owner.bufferPoint(false, catalog, rails, network, &turnouts_);
        const auto ownerFront = owner.bufferPoint(true, catalog, rails, network, &turnouts_);
        const bool rear = ownerBack && samePoint(*ownerBack, hit->entry);
        const bool frontEnd = ownerFront && samePoint(*ownerFront, hit->entry);
        if (hit->distance < kCouplingGap - 1e-3 || (!rear && !frontEnd)) {
            plan.refusal = PlacementRefusal::Occupied;
            plan.candidate = std::move(*candidate);
            return plan;
        }
        plan.couplings.push_back({owner.vehicles().front().id, atFront, rear});
    }
    plan.allowed = true;
    plan.candidate = std::move(*candidate);
    return plan;
}

/**
 * @brief Pose des véhicules à l'arrêt, attelés au convoi qu'ils touchent ou garés seuls.
 * @param group Véhicules de l'avant vers l'arrière.
 * @param front Curseur du centre du premier véhicule.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Rang du convoi qui contient la pose, ou motif du refus.
 */
std::expected<std::size_t, PlacementRefusal>
Simulation::placeVehicles(std::vector<Vehicle> group, const TrackCursor &front,
                          const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                          const railway::RailNetwork &network) {
    assignIds(group);
    // Petit rebond de pose : le véhicule se pose sur la voie en sautillant.
    for (auto &vehicle : group) {
        vehicle.bounce = kCouplingBounceSeconds;
    }
    auto plan = planPlacement(group, front, catalog, rails, network);
    if (!plan.allowed || !plan.candidate) {
        return std::unexpected(plan.refusal);
    }
    const core::InstanceId placedId = group.front().id;
    const auto locomotive = std::ranges::find_if(
        group, [](const Vehicle &vehicle) { return isLocomotive(vehicle.kind); });
    const core::InstanceId driver = locomotive == group.end() ? core::InstanceId{} : locomotive->id;
    fleet_.trains.push_back(normalized(std::move(*plan.candidate), catalog, rails, network));
    views_.emplace_back();
    for (const auto &coupling : plan.couplings) {
        const auto mover = trainOf(placedId);
        const auto other = trainOf(coupling.owner);
        if (!mover || !other || *mover == *other) {
            continue;
        }
        // Le groupe a pu être retourné par normalized : son tampon touché change de côté.
        const auto &placed = fleet_.trains[*mover];
        const bool flipped = placed.vehicles().front().id != placedId;
        if (join(*mover, *other, coupling.atFront != flipped, coupling.ownerRear, catalog, rails,
                 network)) {
            events_.push_back(SimulationEvent::Coupled);
        }
    }
    if (driver.valid()) {
        fleet_.active = driver;
    }
    ensureActive();
    const auto index = trainOf(placedId);
    return index.value_or(fleet_.trains.size() - 1);
}

/**
 * @brief Recherche le véhicule visé par un rayon.
 * @param ray Rayon de visée du pointeur.
 * @return Véhicule touché, ou absence.
 */
std::optional<VehiclePick> Simulation::pickVehicle(const core::Ray &ray) const {
    std::optional<VehiclePick> best;
    double bestT = std::numeric_limits<double>::infinity();
    for (std::size_t trainIndex = 0; trainIndex < fleet_.trains.size(); ++trainIndex) {
        const auto &train = fleet_.trains[trainIndex];
        const auto &view = views_.size() > trainIndex ? views_[trainIndex] : TrainView{};
        const auto vehicles = train.vehicles();
        if (view.bodies.size() != vehicles.size()) {
            continue;
        }
        for (std::size_t vehicleIndex = 0; vehicleIndex < vehicles.size(); ++vehicleIndex) {
            const auto &vehicle = vehicles[vehicleIndex];
            const auto &body = view.parts[view.bodies[vehicleIndex]];
            // Boîtes de la caisse, et du tender pour la vapeur ; along est mesuré depuis le
            // centre du véhicule, vers son avant.
            /** @brief Boîte de clic d'une caisse. */
            struct Box {
                /** @brief Caisse qui porte la boîte, non propriétaire. */
                const core::VehicleInstance *part;
                /** @brief Bout arrière le long de l'avant de la caisse, en unités. */
                double back;
                /** @brief Bout avant le long de l'avant de la caisse, en unités. */
                double front;
                /** @brief Décalage du centre de la caisse depuis le centre du véhicule. */
                double shift;
            };
            std::array<Box, 2> boxes{};
            std::size_t count = 1;
            if (vehicle.kind == VehicleKind::Steam) {
                boxes[0] = {&body, -kSteamHalfLength, kSteamHalfLength, 0.0};
                boxes[1] = {&view.parts[view.bodies[vehicleIndex] + kSteamLocomotiveParts],
                            -kTenderHalfLength, kTenderHalfLength, -Train::tenderDistance()};
                count = 2;
            } else {
                boxes[0] = {&body, -vehicleRearReach(vehicle.kind), vehicleFrontReach(vehicle.kind),
                            0.0};
            }
            for (std::size_t item = 0; item < count; ++item) {
                const auto &box = boxes[item];
                // Chaque boîte s'étend d'un demi-écart d'attelage : un clic entre deux tampons
                // attelés touche toujours l'un des deux véhicules.
                const double half = kCouplingGap * 0.5;
                const auto t = rayBox(ray, *box.part, box.back - half, box.front + half);
                if (!t || *t >= bestT) {
                    continue;
                }
                bestT = *t;
                const core::Vec3 point{ray.origin.x + *t * ray.direction.x,
                                       ray.origin.y + *t * ray.direction.y,
                                       ray.origin.z + *t * ray.direction.z};
                const double along = (point.x - box.part->x) * std::sin(box.part->yaw) -
                                     (point.z - box.part->z) * std::cos(box.part->yaw) + box.shift;
                // Repère du convoi : positif vers son avant.
                const double inTrain = vehicle.reversed ? -along : along;
                const double frontSide = vehicle.reversed ? vehicleRearReach(vehicle.kind)
                                                          : vehicleFrontReach(vehicle.kind);
                const double rearSide = vehicle.reversed ? vehicleFrontReach(vehicle.kind)
                                                         : vehicleRearReach(vehicle.kind);
                std::optional<std::size_t> joint;
                if (vehicleIndex > 0 && inTrain > frontSide - kJointPickRadius) {
                    joint = vehicleIndex - 1;
                } else if (vehicleIndex + 1 < vehicles.size() &&
                           inTrain < -(rearSide - kJointPickRadius)) {
                    joint = vehicleIndex;
                }
                best = VehiclePick{trainIndex, vehicleIndex, joint, point};
            }
        }
    }
    return best;
}

/**
 * @brief Dételle deux véhicules.
 * @param train Rang du convoi.
 * @param joint Rang du véhicule avant de la paire.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Vrai si les véhicules ont été dételés.
 */
bool Simulation::uncouple(std::size_t train, std::size_t joint, const railway::RailCatalog &catalog,
                          const railway::PlacedRailList &rails,
                          const railway::RailNetwork &network) {
    if (train >= fleet_.trains.size()) {
        return false;
    }
    const Train &whole = fleet_.trains[train];
    const auto vehicles = whole.vehicles();
    if (joint + 1 >= vehicles.size()) {
        return false;
    }
    const auto rearCursor = whole.vehicleCursor(joint + 1, catalog, rails, network, &turnouts_);
    if (!rearCursor) {
        return false;
    }
    const std::vector<OccupiedRoute> held(whole.heldRoutes().begin(), whole.heldRoutes().end());
    auto front = Train::assemble(
        whole.cursor(),
        std::vector<Vehicle>(vehicles.begin(),
                             vehicles.begin() + static_cast<std::ptrdiff_t>(joint + 1)),
        catalog, rails, network, &turnouts_, held);
    auto rear = Train::assemble(
        *rearCursor,
        std::vector<Vehicle>(vehicles.begin() + static_cast<std::ptrdiff_t>(joint + 1),
                             vehicles.end()),
        catalog, rails, network, &turnouts_, held);
    if (!front || !rear) {
        return false;
    }
    // Chaque partie garde sa vitesse ; sans locomotive, elle ralentit jusqu'à l'arrêt.
    for (auto *part : {&*front, &*rear}) {
        part->setMotion(whole.speed(), whole.targetSpeed());
        part->setOdometer(whole.odometer());
    }
    fleet_.trains[train] = normalized(std::move(*front), catalog, rails, network);
    fleet_.trains.insert(fleet_.trains.begin() + static_cast<std::ptrdiff_t>(train + 1),
                         normalized(std::move(*rear), catalog, rails, network));
    views_.insert(views_.begin() + static_cast<std::ptrdiff_t>(train + 1), TrainView{});
    views_[train] = {};
    ensureActive();
    return true;
}

/**
 * @brief Supprime un véhicule.
 * @param train Rang du convoi.
 * @param vehicle Rang du véhicule dans le convoi.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Vrai si le véhicule a été supprimé.
 */
bool Simulation::removeVehicle(std::size_t train, std::size_t vehicle,
                               const railway::RailCatalog &catalog,
                               const railway::PlacedRailList &rails,
                               const railway::RailNetwork &network) {
    if (train >= fleet_.trains.size() || vehicle >= fleet_.trains[train].vehicles().size()) {
        return false;
    }
    const Train whole = fleet_.trains[train];
    const auto vehicles = whole.vehicles();
    std::vector<Train> parts;
    // Un convoi immobilisé (voie disparue) ne peut pas être recoupé : il est retiré en entier.
    const bool stranded = views_.size() > train && views_[train].stranded;
    if (!stranded && vehicle > 0) {
        auto front = Train::assemble(
            whole.cursor(),
            std::vector<Vehicle>(vehicles.begin(),
                                 vehicles.begin() + static_cast<std::ptrdiff_t>(vehicle)),
            catalog, rails, network, &turnouts_,
            std::vector<OccupiedRoute>(whole.heldRoutes().begin(), whole.heldRoutes().end()));
        if (front) {
            parts.push_back(std::move(*front));
        }
    }
    if (!stranded && vehicle + 1 < vehicles.size()) {
        const auto cursor = whole.vehicleCursor(vehicle + 1, catalog, rails, network, &turnouts_);
        auto rear =
            cursor
                ? Train::assemble(*cursor,
                                  std::vector<Vehicle>(vehicles.begin() +
                                                           static_cast<std::ptrdiff_t>(vehicle + 1),
                                                       vehicles.end()),
                                  catalog, rails, network, &turnouts_,
                                  std::vector<OccupiedRoute>(whole.heldRoutes().begin(),
                                                             whole.heldRoutes().end()))
                : std::unexpected(TrainPlacementError::UnknownRail);
        if (rear) {
            parts.push_back(std::move(*rear));
        }
    }
    fleet_.trains.erase(fleet_.trains.begin() + static_cast<std::ptrdiff_t>(train));
    views_.erase(views_.begin() + static_cast<std::ptrdiff_t>(train));
    std::size_t at = train;
    for (auto &part : parts) {
        part.setMotion(whole.speed(), whole.targetSpeed());
        part.setOdometer(whole.odometer());
        fleet_.trains.insert(fleet_.trains.begin() + static_cast<std::ptrdiff_t>(at),
                             normalized(std::move(part), catalog, rails, network));
        views_.insert(views_.begin() + static_cast<std::ptrdiff_t>(at), TrainView{});
        ++at;
    }
    ensureActive();
    return true;
}

/**
 * @brief Retire un convoi de la flotte pour le soulever.
 * @param train Rang du convoi.
 * @return Convoi retiré, ou absence.
 */
std::optional<Train> Simulation::takeTrain(std::size_t train) {
    if (train >= fleet_.trains.size()) {
        return std::nullopt;
    }
    Train taken = std::move(fleet_.trains[train]);
    fleet_.trains.erase(fleet_.trains.begin() + static_cast<std::ptrdiff_t>(train));
    if (views_.size() > train) {
        views_.erase(views_.begin() + static_cast<std::ptrdiff_t>(train));
    }
    return taken;
}

/**
 * @brief Remet un convoi soulevé à sa place d'origine.
 * @param train Convoi retiré par takeTrain.
 * @param index Rang qu'il occupait.
 * @return Aucun (void).
 */
void Simulation::returnTrain(Train train, std::size_t index) {
    const std::size_t at = std::min(index, fleet_.trains.size());
    fleet_.trains.insert(fleet_.trains.begin() + static_cast<std::ptrdiff_t>(at), std::move(train));
    views_.insert(views_.begin() + static_cast<std::ptrdiff_t>(std::min(at, views_.size())),
                  TrainView{});
    resizeViews();
    ensureActive();
}

/**
 * @brief Recalcule les pièces à dessiner de chaque convoi.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Aucun (void).
 */
void Simulation::refreshViews(const railway::RailCatalog &catalog,
                              const railway::PlacedRailList &rails,
                              const railway::RailNetwork &network) {
    resizeViews();
    for (std::size_t index = 0; index < fleet_.trains.size(); ++index) {
        const auto &train = fleet_.trains[index];
        auto &view = views_[index];
        auto parts = train.vehicleInstances(catalog, rails, network, &turnouts_);
        if (!parts) {
            view.stranded = true;
            continue;
        }
        view.stranded = false;
        view.parts = std::move(*parts);
        view.bodies.clear();
        std::size_t next = 0;
        for (const auto &vehicle : train.vehicles()) {
            view.bodies.push_back(next);
            next += vehiclePartCount(vehicle.kind);
        }
    }
}

/**
 * @brief Expose les pièces à dessiner d'un convoi.
 * @param train Rang du convoi.
 * @return Pièces, vides pour un rang inconnu.
 */
std::span<const core::VehicleInstance> Simulation::parts(std::size_t train) const noexcept {
    if (train >= views_.size()) {
        return {};
    }
    return views_[train].parts;
}

/**
 * @brief Indique si un convoi est immobilisé faute de voie.
 * @param train Rang du convoi.
 * @return Vrai si sa voie a disparu.
 */
bool Simulation::stranded(std::size_t train) const noexcept {
    return train < views_.size() && views_[train].stranded;
}

/**
 * @brief Expose les véhicules déraillés.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'à la prochaine modification de la flotte.
 */
std::span<const Wreck> Simulation::wrecks() const noexcept {
    return fleet_.wrecks;
}

/**
 * @brief Recherche le véhicule déraillé visé par un rayon.
 * @param ray Rayon de visée du pointeur.
 * @return Rang dans wrecks(), ou absence.
 */
std::optional<std::size_t> Simulation::pickWreck(const core::Ray &ray) const {
    std::optional<std::size_t> best;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (std::size_t index = 0; index < fleet_.wrecks.size(); ++index) {
        const auto hit = rayWreck(fleet_.wrecks[index], ray);
        if (hit && *hit < bestDistance) {
            bestDistance = *hit;
            best = index;
        }
    }
    return best;
}

/**
 * @brief Remet un véhicule déraillé sur la voie la plus proche.
 * @param wreck Rang du véhicule dans wrecks().
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Vrai si le véhicule est de nouveau sur la voie.
 */
bool Simulation::repairWreck(std::size_t wreck, const railway::RailCatalog &catalog,
                             const railway::PlacedRailList &rails,
                             const railway::RailNetwork &network) {
    if (wreck >= fleet_.wrecks.size()) {
        return false;
    }
    // La locomotive d'une vapeur porte la position et le cap ; son tender la suit.
    const auto id = fleet_.wrecks[wreck].id;
    const auto kind = fleet_.wrecks[wreck].kind;
    const auto body = std::ranges::find_if(
        fleet_.wrecks, [id](const Wreck &item) { return item.id == id && !item.tender; });
    const Wreck &reference = body != fleet_.wrecks.end() ? *body : fleet_.wrecks[wreck];
    const double x = reference.position.x;
    const double z = reference.position.z;
    const double headingX = std::sin(reference.orientation.yaw);
    const double headingZ = -std::cos(reference.orientation.yaw);
    // Rails les plus proches du véhicule, du plus près au plus loin (identifiant à égalité).
    std::vector<std::pair<double, TrackCursor>> nearest;
    for (const auto &rail : rails.rails()) {
        const auto cursor = nearestCursor(rail.id, x, z, catalog, rails);
        if (!cursor) {
            continue;
        }
        const auto pose = sampleCursor(*cursor, catalog, rails);
        if (!pose) {
            continue;
        }
        nearest.emplace_back(std::hypot(pose->x - x, pose->z - z), *cursor);
    }
    std::ranges::stable_sort(nearest, {}, &std::pair<double, TrackCursor>::first);
    if (nearest.size() > kRepairRails) {
        nearest.resize(kRepairRails);
    }
    // Le véhicule quitte la liste des déraillés le temps de l'essai, pour ne pas compter deux
    // fois dans la borne ; il y revient si aucune place ne convient.
    const auto saved = fleet_.wrecks;
    std::erase_if(fleet_.wrecks, [id](const Wreck &item) { return item.id == id; });
    for (const auto &[distance, cursor] : nearest) {
        const auto faced = faceCursor(cursor, headingX, headingZ, catalog, rails);
        if (!faced) {
            continue;
        }
        for (const double shift : {0.0, 1.0, -1.0, 2.0, -2.0, 4.0, -4.0}) {
            TrackCursor front = *faced;
            if (shift != 0.0) {
                const auto moved = advanceCursor(front, shift, catalog, rails, network, &turnouts_);
                if (!moved || moved->blocked) {
                    continue;
                }
            }
            const std::vector<Vehicle> group{Vehicle{id, kind}};
            if (!planPlacement(group, front, catalog, rails, network).allowed) {
                continue;
            }
            if (placeVehicles(group, front, catalog, rails, network)) {
                return true;
            }
        }
    }
    fleet_.wrecks = saved;
    return false;
}

/**
 * @brief Supprime un véhicule déraillé.
 * @param id Identifiant du véhicule.
 * @return Vrai si un véhicule déraillé a été supprimé.
 */
bool Simulation::removeWreck(core::InstanceId id) {
    return std::erase_if(fleet_.wrecks, [id](const Wreck &item) { return item.id == id; }) > 0;
}

/**
 * @brief Indique si un convoi a perdu sa voie.
 * @param catalog Catalogue des pièces du circuit.
 * @param rails Rails posés du circuit.
 * @param network Graphe des raccords du circuit.
 * @return Vrai si au moins un convoi n'est plus entièrement sur la voie.
 */
bool Simulation::offTrack(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                          const railway::RailNetwork &network) const {
    return std::ranges::any_of(fleet_.trains, [&](const Train &train) {
        return !train.vehicleInstances(catalog, rails, network, &turnouts_).has_value();
    });
}

/**
 * @brief Retire la flotte d'avant la dernière collision.
 * @param none Aucun paramètre.
 * @return Flotte d'avant le choc, ou absence.
 */
std::optional<Fleet> Simulation::takeCrashSnapshot() {
    auto snapshot = std::move(crashSnapshot_);
    crashSnapshot_.reset();
    return snapshot;
}

/**
 * @brief Retire et rend les chocs survenus depuis le dernier appel.
 * @param none Aucun paramètre.
 * @return Chocs dans l'ordre où ils sont survenus.
 */
std::vector<WreckImpact> Simulation::takeImpacts() {
    return std::exchange(impacts_, {});
}

/**
 * @brief Retire et rend les événements survenus depuis le dernier appel.
 * @param none Aucun paramètre.
 * @return Événements dans l'ordre.
 */
std::vector<SimulationEvent> Simulation::takeEvents() {
    return std::exchange(events_, {});
}

/**
 * @brief Retourne le nombre de pas exécutés.
 * @param none Aucun paramètre.
 * @return Nombre de pas fixes.
 */
std::uint64_t Simulation::ticks() const noexcept {
    return ticks_;
}

/**
 * @brief Attribue un identifiant aux véhicules qui n'en ont pas.
 * @param vehicles Véhicules complétés sur place.
 * @return Aucun (void).
 */
void Simulation::assignIds(std::vector<Vehicle> &vehicles) noexcept {
    for (auto &vehicle : vehicles) {
        if (!vehicle.id.valid()) {
            vehicle.id = core::InstanceId{nextVehicleId_++};
        }
    }
}

/**
 * @brief Recherche le convoi qui contient un véhicule.
 * @param vehicle Identifiant du véhicule.
 * @return Rang du convoi, ou absence.
 */
std::optional<std::size_t> Simulation::trainOf(core::InstanceId vehicle) const noexcept {
    for (std::size_t index = 0; index < fleet_.trains.size(); ++index) {
        if (fleet_.trains[index].findVehicle(vehicle)) {
            return index;
        }
    }
    return std::nullopt;
}

/**
 * @brief Garde un train actif s'il en existe un.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Simulation::ensureActive() noexcept {
    if (activeIndex()) {
        return;
    }
    fleet_.active = {};
    for (std::size_t index = 0; index < fleet_.trains.size(); ++index) {
        if (activate(index)) {
            return;
        }
    }
}

/**
 * @brief Aligne les vues sur la flotte.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void Simulation::resizeViews() {
    views_.resize(fleet_.trains.size());
}

} // namespace tinytracks::simulation
