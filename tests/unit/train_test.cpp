/**
 * @file train_test.cpp
 * @brief Recette sans GPU de la locomotive : suivi de voie, aiguillage, arrêts et roulis.
 */
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Pas de temps fixe de la simulation, en secondes. */
constexpr double kDt = core::FrameClock::kStepSeconds;
/** @brief Tolérance de position en unités ; les poses sont quantifiées au millionième. */
constexpr double kTolerance = 1e-5;
/** @brief Tour complet en radians. */
constexpr double kFullTurn = 2.0 * std::numbers::pi;

/** @brief Circuit complet utilisé par un test : catalogue, rails et graphe reconstruit. */
struct Track {
    /** @brief Catalogue réel des pièces. */
    railway::RailCatalog catalog;
    /** @brief Rails posés. */
    railway::PlacedRailList rails;
    /** @brief Graphe des raccords, à reconstruire après chaque modification. */
    railway::RailNetwork network;
};

/**
 * @brief Arrête la recette si une propriété est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Calcule l'écart signé entre deux angles, ramené dans ]-pi, pi].
 * @param a Premier angle en radians.
 * @param b Second angle en radians.
 * @return Valeur de a - b modulo un tour.
 */
double angleDifference(double a, double b) {
    double difference = std::fmod(a - b, kFullTurn);
    if (difference > std::numbers::pi) {
        difference -= kFullTurn;
    } else if (difference <= -std::numbers::pi) {
        difference += kFullTurn;
    }
    return difference;
}

/**
 * @brief Recherche une définition du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant demandé.
 * @return Référence à la définition trouvée.
 */
const railway::CatalogPiece &piece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto found = std::ranges::find(catalog.pieces, id, &railway::CatalogPiece::id);
    if (found == catalog.pieces.end()) {
        throw std::runtime_error("piece missing");
    }
    return *found;
}

/**
 * @brief Reconstruit le graphe des raccords du circuit.
 * @param track Circuit dont le graphe est recalculé.
 * @return Aucun (void).
 */
void rebuild(Track &track) {
    track.network =
        requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network build");
}

/**
 * @brief Pose un rail d'un type donné.
 * @param track Circuit modifié.
 * @param type Identifiant du type.
 * @param pose Pose du pivot.
 * @return Identifiant de l'instance créée.
 */
core::InstanceId addPiece(Track &track, std::string_view type, railway::RailPose pose) {
    return requireValue(track.rails.add(core::TypeId{std::string(type)}, pose), "rail add");
}

/**
 * @brief Calcule un port absolu d'une pièce posée.
 * @param definition Définition de la pièce.
 * @param port Indice du port dans la définition.
 * @param pose Pose du pivot.
 * @return Port en coordonnées monde.
 */
railway::RailPort absolutePort(const railway::CatalogPiece &definition, std::size_t port,
                               railway::RailPose pose) {
    return requireValue(railway::positionPort(definition.ports[port].geometry, pose),
                        "absolute port");
}

/**
 * @brief Pose un rail dont un port se raccorde à un port absolu existant.
 * @param track Circuit modifié.
 * @param type Type du rail à poser.
 * @param port Indice du port local à raccorder.
 * @param target Port absolu à rejoindre.
 * @return Pose calculée du nouveau rail.
 */
railway::RailPose snapPiece(Track &track, std::string_view type, std::size_t port,
                            railway::RailPort target) {
    const auto pose = requireValue(
        railway::snapRailPose(piece(track.catalog, type).ports[port].geometry, target), "snap");
    static_cast<void>(addPiece(track, type, pose));
    return pose;
}

/**
 * @brief Charge le catalogue réel depuis un fichier.
 * @param path Chemin du catalogue JSON.
 * @return Catalogue validé.
 */
railway::RailCatalog loadCatalog(const char *path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "catalog not found");
    const std::string source(std::istreambuf_iterator<char>{stream}, {});
    return railway::parseRailCatalog(source);
}

/**
 * @brief Construit le cercle fermé de seize courbes R40.
 * @param catalog Catalogue réel.
 * @param center Reçoit le centre géométrique du cercle.
 * @return Circuit complet.
 */
Track makeCircle(const railway::RailCatalog &catalog, railway::RailPoint &center) {
    Track track{catalog, {}, {}};
    const auto &curve = piece(catalog, "rail.curve_r40");
    auto pose = requireValue(railway::makeRailPose({-30.0, 0.0}, 0, 0), "circle start");
    const auto firstEntry = absolutePort(curve, 0, pose);
    // L'entrée est tangente à -Z et la courbe tourne à droite : le centre est à +5 en X.
    center = {firstEntry.point.x + 5.0, firstEntry.point.z};
    for (int index = 0; index < 16; ++index) {
        static_cast<void>(addPiece(track, curve.id, pose));
        const auto output = absolutePort(curve, 1, pose);
        if (index < 15) {
            pose = requireValue(railway::snapRailPose(curve.ports[0].geometry, output), "next");
        }
    }
    rebuild(track);
    return track;
}

/**
 * @brief Construit une ligne droite de droits raccordés, ouverte aux deux bouts.
 * @param catalog Catalogue réel.
 * @param origin Reçoit le point d'entrée de la ligne.
 * @param count Nombre de droits, au moins 1.
 * @return Circuit complet.
 */
Track makeStraights(const railway::RailCatalog &catalog, railway::RailPoint &origin, int count) {
    Track track{catalog, {}, {}};
    const auto &straight = piece(catalog, "rail.straight");
    auto pose = requireValue(railway::makeRailPose({5.0, 10.0}, 0, 0), "line start");
    origin = absolutePort(straight, 0, pose).point;
    for (int index = 0; index < count; ++index) {
        static_cast<void>(addPiece(track, straight.id, pose));
        if (index < count - 1) {
            pose = requireValue(
                railway::snapRailPose(straight.ports[0].geometry, absolutePort(straight, 1, pose)),
                "line next");
        }
    }
    rebuild(track);
    return track;
}

/**
 * @brief Construit une ligne de trois droits bout à bout, extrémités libres.
 * @param catalog Catalogue réel.
 * @param origin Reçoit le point d'entrée de la ligne.
 * @return Circuit complet.
 */
Track makeLine(const railway::RailCatalog &catalog, railway::RailPoint &origin) {
    return makeStraights(catalog, origin, 3);
}

/**
 * @brief Avance la locomotive d'un pas fixe en exigeant qu'elle reste valide.
 * @param train Locomotive à avancer.
 * @param track Circuit parcouru.
 * @return Aucun (void).
 */
void stepTrain(simulation::Train &train, const Track &track) {
    require(train.step(kDt, track.catalog, track.rails, track.network), "train became invalid");
}

/**
 * @brief Avance la locomotive jusqu'à l'arrêt complet, vitesse et consigne nulles.
 * @param train Locomotive à avancer.
 * @param track Circuit parcouru.
 * @return Aucun (void).
 */
void runUntilStopped(simulation::Train &train, const Track &track) {
    for (int step = 0; step < 6000; ++step) {
        stepTrain(train, track);
        if (train.speed() == 0.0 && train.targetSpeed() == 0.0) {
            return;
        }
    }
    throw std::runtime_error("train never stopped");
}

/**
 * @brief Pose la locomotive sur un rail en exigeant le succès.
 * @param track Circuit.
 * @param rail Rail portant l'arrière.
 * @return Locomotive posée.
 */
simulation::Train placeTrain(const Track &track, core::InstanceId rail) {
    return requireValue(
        simulation::Train::placeOnRail(rail, track.catalog, track.rails, track.network),
        "train placement");
}

/**
 * @brief Donne la pose monde du centre de la locomotive.
 * @param train Locomotive.
 * @param track Circuit.
 * @return Pose du centre.
 */
simulation::WorldPose centerPose(const simulation::Train &train, const Track &track) {
    return requireValue(simulation::sampleCursor(train.cursor(), track.catalog, track.rails),
                        "center pose");
}

/**
 * @brief Vérifie le cercle fermé : mouvement continu, distance v·t et bogies sur le cercle.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCircle(const railway::RailCatalog &catalog) {
    railway::RailPoint center;
    const auto track = makeCircle(catalog, center);
    auto train = placeTrain(track, track.rails.rails().front().id);
    const auto start = centerPose(train, track);
    require(std::abs(std::hypot(start.x - center.x, start.z - center.z) - 5.0) < kTolerance,
            "placed train is not on the circle");
    for (int index = 0; index < 20; ++index) {
        train.accelerate();
    }
    require(train.targetSpeed() == simulation::kTrainMaxSpeed, "target speed is the maximum");
    double odometerAtSteady = 0.0;
    constexpr int kSteps = 4000;
    constexpr int kSteadyFrom = 200;
    for (int step = 1; step <= kSteps; ++step) {
        stepTrain(train, track);
        require(train.speed() > 0.0, "train stopped on a closed circle");
        require(train.speed() <= simulation::kTrainMaxSpeed, "speed above the maximum");
        if (step == kSteadyFrom) {
            odometerAtSteady = train.odometer();
            require(train.speed() == simulation::kTrainMaxSpeed, "steady speed not reached");
        }
        if (step % 37 == 0) {
            const auto parts = requireValue(
                train.vehicleInstances(track.catalog, track.rails, track.network), "parts");
            for (std::size_t bogie = 1; bogie <= 2; ++bogie) {
                // Les poses sont quantifiées au millionième et le cercle en cumule seize.
                require(std::abs(std::hypot(parts[bogie].x - center.x, parts[bogie].z - center.z) -
                                 5.0) < 5e-5,
                        "bogie left the circle");
            }
            const double bodyAngle = parts[0].yaw;
            // Corde de 2,3 unités sur un rayon de 5 : l'écart au bogie vaut la moitié de l'arc.
            const double half = simulation::kTrainBogieOffset / 5.0;
            require(std::abs(angleDifference(parts[1].yaw, bodyAngle) - half) < 1e-4 &&
                        std::abs(angleDifference(parts[2].yaw, bodyAngle) + half) < 1e-4,
                    "body angle is not between the bogie angles");
        }
    }
    const double steadyDistance = simulation::kTrainMaxSpeed * (kSteps - kSteadyFrom) * kDt;
    require(std::abs(train.odometer() - odometerAtSteady - steadyDistance) < 1e-9,
            "distance is not speed times time");
    require(train.odometer() > 3 * kFullTurn * 5.0, "less than three laps");
}

/**
 * @brief Vérifie l'inversion de curseur et la réversibilité d'une avance, sur le cercle.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCursorHelpers(const railway::RailCatalog &catalog) {
    railway::RailPoint center;
    const auto track = makeCircle(catalog, center);
    const auto train = placeTrain(track, track.rails.rails().front().id);
    auto cursor = train.cursor();
    const auto reversed =
        requireValue(simulation::reverseCursor(cursor, track.catalog, track.rails), "reverse");
    require(reversed.direction == railway::TravelDirection::Reverse &&
                reversed.rail == cursor.rail && reversed.route == cursor.route,
            "reversed direction");
    const auto resolved =
        requireValue(simulation::resolveCursor(cursor, track.catalog, track.rails), "resolve");
    require(std::abs(reversed.distance + cursor.distance - railway::routeLength(*resolved.route)) <
                1e-12,
            "reversed distance");
    const auto original = cursor;
    const auto forward = requireValue(
        simulation::advanceCursor(cursor, 37.3, track.catalog, track.rails, track.network),
        "advance");
    require(!forward.blocked && std::abs(forward.traveled - 37.3) < 1e-9, "closed circle advance");
    const auto backward = requireValue(
        simulation::advanceCursor(cursor, -37.3, track.catalog, track.rails, track.network),
        "advance back");
    require(!backward.blocked && std::abs(backward.traveled - 37.3) < 1e-9, "negative advance");
    require(cursor.rail == original.rail && cursor.route == original.route &&
                cursor.direction == original.direction &&
                std::abs(cursor.distance - original.distance) < 1e-9,
            "advance then recede is not neutral");
    // Un delta non fini est refusé sans modifier le curseur.
    require(
        !simulation::advanceCursor(cursor, std::nan(""), track.catalog, track.rails, track.network),
        "non finite delta accepted");
}

/**
 * @brief Vérifie les arrêts aux extrémités libres, le roulis et les pièces à dessiner.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkLine(const railway::RailCatalog &catalog) {
    railway::RailPoint origin;
    const auto track = makeLine(catalog, origin);
    auto train = placeTrain(track, track.rails.rails().front().id);
    const double half = simulation::kTrainHalfLength;

    // Pièces à dessiner à l'arrêt : 1 caisse, 2 bogies, 4 essieux montés alignés sur la voie.
    const auto center = centerPose(train, track);
    require(std::abs(std::hypot(center.x - origin.x, center.z - origin.z) - half) < kTolerance,
            "train is not placed one half length from the start");
    const double dirX = std::sin(center.angle);
    const double dirZ = -std::cos(center.angle);
    const auto parts =
        requireValue(train.vehicleInstances(track.catalog, track.rails, track.network), "parts");
    require(parts.size() == 7, "seven parts");
    const auto expectAt = [&](const core::VehicleInstance &part, std::string_view model,
                              double along, double height) {
        return part.model == model && std::abs(part.x - (center.x + along * dirX)) < kTolerance &&
               std::abs(part.z - (center.z + along * dirZ)) < kTolerance &&
               std::abs(part.y - height) < 1e-12 && std::abs(part.yaw - center.angle) < 1e-9;
    };
    const double bogie = simulation::kTrainBogieOffset;
    const double axle = simulation::kWheelsetOffset;
    require(expectAt(parts[0], "loco_diesel", 0.0, 0.0), "body part");
    require(expectAt(parts[1], "bogie", bogie, 0.0) && expectAt(parts[2], "bogie", -bogie, 0.0),
            "bogie parts");
    require(expectAt(parts[3], "wheelset", bogie - axle, 0.21) &&
                expectAt(parts[4], "wheelset", bogie + axle, 0.21) &&
                expectAt(parts[5], "wheelset", -bogie - axle, 0.21) &&
                expectAt(parts[6], "wheelset", -bogie + axle, 0.21),
            "wheelset parts");

    // Marche avant jusqu'au bout : l'extrémité avant touche l'extrémité de la voie.
    for (int index = 0; index < 6; ++index) {
        train.accelerate();
    }
    runUntilStopped(train, track);
    const auto forwardEnd = centerPose(train, track);
    require(std::abs(std::hypot(forwardEnd.x - origin.x, forwardEnd.z - origin.z) - (6.0 - half)) <
                kTolerance,
            "train does not stop with its front at the end");
    require(train.speed() == 0.0 && train.targetSpeed() == 0.0, "stopped state");
    const double rollForward = train.rollAngle();
    require(std::abs(angleDifference(rollForward, (6.0 - 2.0 * half) / simulation::kWheelRadius)) <
                1e-6,
            "roll angle is not distance over wheel radius");
    require(std::abs(train.odometer() - (6.0 - 2.0 * half)) < kTolerance, "odometer");
    const auto rolled = requireValue(
        train.vehicleInstances(track.catalog, track.rails, track.network), "rolled parts");
    require(rolled[3].roll == rollForward && rolled[6].roll == rollForward && rolled[0].roll == 0.0,
            "wheelsets carry the roll angle");

    // Marche arrière : le roulis décroît, puis l'arrière touche l'autre bout.
    train.decelerate();
    train.decelerate();
    // Recul bref : le roulis doit rester à moins d'un demi-tour pour que son signe se lise.
    for (int step = 0; step < 10; ++step) {
        stepTrain(train, track);
    }
    require(train.speed() < 0.0, "train does not reverse");
    require(angleDifference(train.rollAngle(), rollForward) < 0.0, "roll does not reverse");
    for (int index = 0; index < 4; ++index) {
        train.decelerate();
    }
    runUntilStopped(train, track);
    const auto backEnd = centerPose(train, track);
    require(std::abs(std::hypot(backEnd.x - origin.x, backEnd.z - origin.z) - half) < kTolerance,
            "train does not stop with its rear at the start");
    // Aller-retour complet : la distance signée est nulle, le roulis revient à zéro (mod 2 pi).
    require(std::abs(angleDifference(train.rollAngle(), 0.0)) < 1e-6, "roll after a round trip");
    require(std::abs(train.odometer() - 2.0 * (6.0 - 2.0 * half)) < kTolerance, "round trip");
}

/**
 * @brief Vérifie accélération bornée, commandes, refus de pose et retrait du train.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCommands(const railway::RailCatalog &catalog) {
    railway::RailPoint origin;
    auto track = makeLine(catalog, origin);
    const auto firstRail = track.rails.rails().front().id;
    auto train = placeTrain(track, firstRail);
    require(train.speed() == 0.0 && train.targetSpeed() == 0.0, "placed at rest");
    train.accelerate();
    require(train.targetSpeed() == simulation::kTrainSpeedStep, "accelerate step");
    stepTrain(train, track);
    require(train.speed() > 0.0 && train.speed() <= simulation::kTrainAcceleration * kDt + 1e-12,
            "acceleration is bounded");
    for (int index = 0; index < 20; ++index) {
        train.accelerate();
    }
    require(train.targetSpeed() == simulation::kTrainMaxSpeed, "target saturates at the maximum");
    for (int index = 0; index < 20; ++index) {
        train.decelerate();
    }
    require(train.targetSpeed() == -simulation::kTrainMaxSpeed, "reverse saturates");
    train.stop();
    require(train.targetSpeed() == 0.0, "stop command");
    for (int step = 0; step < 100; ++step) {
        stepTrain(train, track);
    }
    require(train.speed() == 0.0, "speed returns to zero after stop");

    // Une voie trop courte pour la locomotive ou un rail inconnu refusent la pose.
    Track shortTrack{catalog, {}, {}};
    const auto straight = addPiece(shortTrack, "rail.straight",
                                   requireValue(railway::makeRailPose({0.0, 0.0}, 0, 0), "pose"));
    rebuild(shortTrack);
    const auto tooShort = simulation::Train::placeOnRail(straight, shortTrack.catalog,
                                                         shortTrack.rails, shortTrack.network);
    require(!tooShort && tooShort.error() == simulation::TrainPlacementError::TrackTooShort,
            "short track must refuse the train");
    const auto unknown = simulation::Train::placeOnRail(core::InstanceId{999}, shortTrack.catalog,
                                                        shortTrack.rails, shortTrack.network);
    require(!unknown && unknown.error() == simulation::TrainPlacementError::UnknownRail,
            "unknown rail must refuse the train");

    // Rail supprimé sous la locomotive : elle est invalide et la simulation la retire.
    simulation::Simulation sim;
    require(sim.placeTrain(firstRail, track.catalog, track.rails, track.network) &&
                sim.train().has_value(),
            "simulation places the train");
    for (int index = 0; index < 6; ++index) {
        sim.accelerateTrain();
    }
    // Une demi-seconde : le train accélère encore (six crans dépassent ce qu'elle permet
    // d'atteindre) et l'arrière reste sur le premier rail, retiré plus bas.
    constexpr int kSimSteps = 30;
    static_assert(6.0 * simulation::kTrainSpeedStep > simulation::kTrainAcceleration * 0.5);
    for (int step = 0; step < kSimSteps; ++step) {
        sim.step(track.catalog, track.rails, track.network);
    }
    require(sim.ticks() == kSimSteps &&
                std::abs(sim.train()->speed() - simulation::kTrainAcceleration * kSimSteps * kDt) <
                    1e-9,
            "simulation advances the train by fixed steps");
    sim.stopTrain();
    sim.decelerateTrain();
    require(sim.train()->targetSpeed() == -simulation::kTrainSpeedStep, "simulation commands");
    require(track.rails.remove(firstRail).has_value(), "remove rail");
    rebuild(track);
    require(!train.step(kDt, track.catalog, track.rails, track.network),
            "train on a removed rail stays valid");
    sim.step(track.catalog, track.rails, track.network);
    require(!sim.train().has_value(), "simulation removes the train");
    sim.reset();
    require(sim.ticks() == 0, "reset ticks");
}

/**
 * @brief Relève les routes d'une instance traversées pendant une marche jusqu'à l'arrêt.
 * @param train Locomotive à faire rouler.
 * @param track Circuit parcouru.
 * @param watched Instance observée.
 * @return Identifiants des routes de cette instance portant le centre de la locomotive.
 */
std::set<std::string> visitedRoutes(simulation::Train &train, const Track &track,
                                    core::InstanceId watched) {
    std::set<std::string> visited;
    for (int step = 0; step < 6000; ++step) {
        stepTrain(train, track);
        const auto &cursor = train.cursor();
        if (cursor.rail == watched) {
            const auto resolved = requireValue(
                simulation::resolveCursor(cursor, track.catalog, track.rails), "resolve");
            visited.insert(
                resolved.route->id +
                (cursor.direction == railway::TravelDirection::Forward ? "/forward" : "/reverse"));
        }
        if (train.speed() == 0.0 && train.targetSpeed() == 0.0 && step > 10) {
            break;
        }
    }
    return visited;
}

/**
 * @brief Vérifie l'aiguillage sur son état initial, dans les deux sens de passage.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkTurnout(const railway::RailCatalog &catalog) {
    Track track{catalog, {}, {}};
    const auto &turnout = piece(catalog, "rail.turnout_r40_right");
    const auto turnoutPose = requireValue(railway::makeRailPose({10.0, 20.0}, 0, 0), "turnout");
    const auto turnoutId = addPiece(track, turnout.id, turnoutPose);
    // Ports de l'aiguillage : 0 entry, 1 straight, 2 diverging.
    const auto entryAbs = absolutePort(turnout, 0, turnoutPose);
    const auto straightAbs = absolutePort(turnout, 1, turnoutPose);
    const auto divergingAbs = absolutePort(turnout, 2, turnoutPose);
    static_cast<void>(snapPiece(track, "rail.straight", 1, entryAbs));
    const auto feeder = track.rails.rails().back().id;
    static_cast<void>(snapPiece(track, "rail.straight", 0, straightAbs));
    const auto direct = track.rails.rails().back().id;
    static_cast<void>(snapPiece(track, "rail.straight", 1, divergingAbs));
    const auto siding = track.rails.rails().back().id;
    rebuild(track);
    require(turnout.initialState == "straight", "turnout initial state");

    // Entrée par l'entrée : voie directe puis droit raccordé, jusqu'à son extrémité libre.
    auto train = placeTrain(track, feeder);
    for (int index = 0; index < 4; ++index) {
        train.accelerate();
    }
    const auto routes = visitedRoutes(train, track, turnoutId);
    require(routes.size() == 1 && routes.contains("main/forward"),
            "train must take the initial-state route of the turnout");
    require(train.cursor().rail == direct &&
                train.cursor().direction == railway::TravelDirection::Forward,
            "train must end on the straight attached to the direct output");
    require(std::abs(train.cursor().distance - (2.0 - simulation::kTrainHalfLength)) < kTolerance,
            "train must stop with its front at the free end");

    // Arrivée par la sortie déviée, en sens inverse : traverse l'aiguillage et sort par l'entrée.
    auto returning = placeTrain(track, siding);
    for (int index = 0; index < 4; ++index) {
        returning.accelerate();
    }
    const auto back = visitedRoutes(returning, track, turnoutId);
    require(back.size() == 1 && back.contains("branch/reverse"),
            "train from the diverging port must cross the turnout in reverse");
    require(returning.cursor().rail == feeder &&
                returning.cursor().direction == railway::TravelDirection::Reverse &&
                std::abs(returning.cursor().distance - (2.0 - simulation::kTrainHalfLength)) <
                    kTolerance,
            "train must leave through the entry and stop at the free end");
}

/**
 * @brief Vérifie que le croisement reste sur la route entry vers exit.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCrossing(const railway::RailCatalog &catalog) {
    Track track{catalog, {}, {}};
    const auto &crossing = piece(catalog, "rail.crossing_90");
    const auto pose = requireValue(railway::makeRailPose({30.0, -20.0}, 0, 0), "crossing");
    const auto crossingId = addPiece(track, crossing.id, pose);
    // Ports du croisement : 0 entry, 1 exit, 2 west, 3 east.
    static_cast<void>(snapPiece(track, "rail.straight", 1, absolutePort(crossing, 0, pose)));
    const auto feeder = track.rails.rails().back().id;
    static_cast<void>(snapPiece(track, "rail.straight", 0, absolutePort(crossing, 1, pose)));
    const auto last = track.rails.rails().back().id;
    static_cast<void>(snapPiece(track, "rail.straight", 0, absolutePort(crossing, 2, pose)));
    static_cast<void>(snapPiece(track, "rail.straight", 0, absolutePort(crossing, 3, pose)));
    rebuild(track);
    auto train = placeTrain(track, feeder);
    for (int index = 0; index < 4; ++index) {
        train.accelerate();
    }
    const auto routes = visitedRoutes(train, track, crossingId);
    require(routes.size() == 1 && routes.contains("main/forward"),
            "train must stay on the entry-exit route of the crossing");
    require(train.cursor().rail == last &&
                std::abs(train.cursor().distance - (2.0 - simulation::kTrainHalfLength)) <
                    kTolerance,
            "train must stop at the end of the arm beyond the crossing");
}

/**
 * @brief Vérifie le premier wagon : pose refusée sur une voie trop courte pour le train entier,
 *        wagon derrière la locomotive, arrêt en marche avant au tampon de la locomotive et en
 *        marche arrière au tampon du wagon, rails couverts d'un bout à l'autre du train.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkWagon(const railway::RailCatalog &catalog) {
    railway::RailPoint origin;
    const auto shortLine = makeLine(catalog, origin);
    // 6 unités de voie : la locomotive seule tient, pas avec son wagon (7,25 unités).
    require(!simulation::Train::placeOnRail(shortLine.rails.rails().front().id, catalog,
                                            shortLine.rails, shortLine.network, nullptr, 1),
            "train with a wagon refused on a short line");
    const auto track = makeStraights(catalog, origin, 6);
    auto train =
        requireValue(simulation::Train::placeOnRail(track.rails.rails().front().id, catalog,
                                                    track.rails, track.network, nullptr, 1),
                     "train with a wagon");
    const double wagonSpacing =
        simulation::kTrainHalfLength + simulation::kCouplingGap + simulation::kWagonHalfLength;
    const double total = simulation::kTrainHalfLength + wagonSpacing + simulation::kWagonHalfLength;
    require(train.wagonCount() == 1 && std::abs(train.rearReach() - (total - 1.75)) < 1e-12,
            "one wagon, rear buffer behind the locomotive centre");
    // Le tampon arrière du wagon est au début de la ligne, le wagon derrière la locomotive.
    const auto center = centerPose(train, track);
    require(std::abs(std::hypot(center.x - origin.x, center.z - origin.z) - train.rearReach()) <
                kTolerance,
            "train placed from its rear buffer");
    const auto wagon = requireValue(train.wagonPlacement(0, catalog, track.rails, track.network),
                                    "wagon placement");
    require(std::abs(std::hypot(wagon.body.x - center.x, wagon.body.z - center.z) - wagonSpacing) <
                    kTolerance &&
                std::abs(std::hypot(wagon.body.x - origin.x, wagon.body.z - origin.z) -
                         simulation::kWagonHalfLength) < kTolerance,
            "wagon coupled behind the locomotive");
    const auto parts =
        requireValue(train.vehicleInstances(catalog, track.rails, track.network), "train parts");
    require(parts.size() == 2 * simulation::kTrainPartCount &&
                parts[simulation::kTrainPartCount].model == simulation::kWagonModelId,
            "fourteen parts, wagon body after the locomotive");
    // Rails couverts : les quatre premiers droits (7,25 unités depuis le début).
    require(train.occupiedRails(catalog, track.rails, track.network).size() == 4,
            "the wagon covers its rails too");

    // Marche avant jusqu'au bout : la locomotive s'arrête à son tampon avant.
    for (int press = 0; press < 8; ++press) {
        train.accelerate();
    }
    runUntilStopped(train, track);
    const double length = 12.0;
    const auto front = centerPose(train, track);
    require(std::abs(std::hypot(front.x - origin.x, front.z - origin.z) -
                     (length - simulation::kTrainHalfLength)) < 0.05,
            "locomotive buffers at the far end");
    // Marche arrière jusqu'au début : le wagon, en tête, s'arrête à son tampon arrière.
    for (int press = 0; press < 8; ++press) {
        train.decelerate();
    }
    runUntilStopped(train, track);
    const auto back = centerPose(train, track);
    require(std::abs(std::hypot(back.x - origin.x, back.z - origin.z) - train.rearReach()) < 0.05,
            "wagon buffers at the start when reversing");
}

/**
 * @brief Vérifie que les roues de la vapeur sont sur la voie : essieux moteurs avant et arrière
 *        à leurs points de voie (corde du châssis rigide), essieu porteur et essieux du tender
 *        à la hauteur de leur axe, toutes les pièces orientées comme leur caisse.
 * @param parts Pièces du train à vapeur, dans l'ordre de vehicleInstances.
 * @param loco Poses de la caisse et de ses essieux moteurs extrêmes.
 * @param tolerance Écart horizontal admis entre roue et point de voie, en unités.
 * @return Aucun (void).
 */
void requireSteamWheelsOnTrack(const std::vector<core::VehicleInstance> &parts,
                               const simulation::TrainPlacement &loco, double tolerance) {
    require(parts.size() >= simulation::kSteamRunningParts + simulation::kTenderPartCount &&
                parts[0].model == simulation::kSteamLocomotiveModelId &&
                parts[1].model == simulation::kSteamDriverModelId &&
                parts[4].model == simulation::kSteamPonyModelId &&
                parts[5].model == simulation::kTenderModelId &&
                parts[6].model == simulation::kTenderWheelsetModelId,
            "steam parts in order");
    const auto near = [tolerance](const core::VehicleInstance &part,
                                  const simulation::WorldPose &track) {
        return std::hypot(part.x - track.x, part.z - track.z) < tolerance;
    };
    require(near(parts[1], loco.frontBogie) && near(parts[3], loco.rearBogie),
            "steam drivers on their track points");
    for (std::size_t index = 1; index <= 3; ++index) {
        require(std::abs(parts[index].yaw - parts[0].yaw) < 1e-12 &&
                    std::abs(parts[index].pitch - parts[0].pitch) < 1e-12,
                "steam drivers fixed to the rigid frame");
    }
}

/**
 * @brief Vérifie le train à vapeur (N2.2) : tender attelé derrière la locomotive, wagon derrière
 *        le tender, roues sur la voie en ligne droite et en courbe R40, angles des roues de
 *        chaque rayon, arrêts aux deux bouts et pose refusée sur une voie trop courte.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSteam(const railway::RailCatalog &catalog) {
    using simulation::LocomotiveKind;
    railway::RailPoint origin;
    // 9 unités pour la vapeur, son tender et un wagon : refusé sur 4 droits (8 unités).
    const auto shortLine = makeStraights(catalog, origin, 4);
    require(!simulation::Train::placeOnRail(shortLine.rails.rails().front().id, catalog,
                                            shortLine.rails, shortLine.network, nullptr, 1,
                                            LocomotiveKind::Steam),
            "steam train refused on a short line");
    const auto track = makeStraights(catalog, origin, 6);
    auto train = requireValue(simulation::Train::placeOnRail(track.rails.rails().front().id,
                                                             catalog, track.rails, track.network,
                                                             nullptr, 1, LocomotiveKind::Steam),
                              "steam train with a wagon");
    const double tenderSpacing =
        simulation::kSteamHalfLength + simulation::kCouplingGap + simulation::kTenderHalfLength;
    const double wagonSpacing = tenderSpacing + simulation::kTenderHalfLength +
                                simulation::kCouplingGap + simulation::kWagonHalfLength;
    require(train.locomotive() == LocomotiveKind::Steam &&
                std::abs(train.frontReach() - simulation::kSteamHalfLength) < 1e-12 &&
                std::abs(simulation::Train::tenderDistance() - tenderSpacing) < 1e-12 &&
                std::abs(train.wagonDistance(0) - wagonSpacing) < 1e-12 &&
                std::abs(train.rearReach() - (wagonSpacing + simulation::kWagonHalfLength)) < 1e-12,
            "steam train lengths");
    const auto center = centerPose(train, track);
    require(std::abs(std::hypot(center.x - origin.x, center.z - origin.z) - train.rearReach()) <
                kTolerance,
            "steam train placed from its rear buffer");
    const auto loco =
        requireValue(train.placement(catalog, track.rails, track.network), "steam placement");
    const auto tender = requireValue(train.tenderPlacement(catalog, track.rails, track.network),
                                     "tender placement");
    const auto wagon = requireValue(train.wagonPlacement(0, catalog, track.rails, track.network),
                                    "wagon behind the tender");
    // En ligne droite, l'origine de la caisse rigide est sur l'axe, au centre du train.
    require(std::hypot(loco.body.x - center.x, loco.body.z - center.z) < kTolerance &&
                std::abs(std::hypot(tender.body.x - center.x, tender.body.z - center.z) -
                         tenderSpacing) < kTolerance &&
                std::abs(std::hypot(wagon.body.x - center.x, wagon.body.z - center.z) -
                         wagonSpacing) < kTolerance,
            "tender and wagon coupled behind the steam locomotive");
    const auto parts =
        requireValue(train.vehicleInstances(catalog, track.rails, track.network), "steam parts");
    require(parts.size() == simulation::kSteamRunningParts + simulation::kTenderPartCount +
                                simulation::kTrainPartCount &&
                parts[simulation::kSteamRunningParts + simulation::kTenderPartCount].model ==
                    simulation::kWagonModelId,
            "steam parts, then the wagon");
    requireSteamWheelsOnTrack(parts, loco, kTolerance);
    // Hauteurs : axe des roues motrices, du bissel et du tender au-dessus du dessous des traverses.
    require(std::abs(parts[1].y - center.y - simulation::kSteamDriverAxleHeight) < 1e-9 &&
                std::abs(parts[4].y - center.y - simulation::kSteamPonyAxleHeight) < 1e-9 &&
                std::abs(parts[6].y - center.y - simulation::kWheelsetHeight) < 1e-9,
            "steam axles at their heights");
    // Essieu porteur à sa cote devant le centre.
    require(std::abs(std::hypot(parts[4].x - center.x, parts[4].z - center.z) +
                     simulation::kSteamPonyZ) < kTolerance,
            "pony axle ahead of the drivers");

    // Marche avant jusqu'au bout, puis arrière : arrêts aux tampons, angles des roues.
    for (int press = 0; press < 8; ++press) {
        train.accelerate();
    }
    runUntilStopped(train, track);
    const auto front = centerPose(train, track);
    const double travelled = std::hypot(front.x - center.x, front.z - center.z);
    require(std::abs(std::hypot(front.x - origin.x, front.z - origin.z) -
                     (12.0 - simulation::kSteamHalfLength)) < 0.05,
            "steam locomotive buffers at the far end");
    require(std::abs(angleDifference(train.driverAngle(),
                                     travelled / simulation::kSteamDriverRadius)) < 1e-6 &&
                std::abs(angleDifference(train.rollAngle(), travelled / simulation::kWheelRadius)) <
                    1e-6,
            "each wheel radius has its own roll angle");
    for (int press = 0; press < 8; ++press) {
        train.decelerate();
    }
    runUntilStopped(train, track);
    const auto back = centerPose(train, track);
    require(std::abs(std::hypot(back.x - origin.x, back.z - origin.z) - train.rearReach()) < 0.05,
            "wagon buffers at the start when the steam train reverses");
    require(std::abs(angleDifference(train.driverAngle(), 0.0)) < 1e-6,
            "drivers back to their starting angle");

    // Courbe R40 : châssis rigide, roues motrices à moins d'un centimètre de jeu de leur point.
    railway::RailPoint circleCenter;
    const auto circle = makeCircle(catalog, circleCenter);
    auto round = requireValue(simulation::Train::placeOnRail(circle.rails.rails().front().id,
                                                             catalog, circle.rails, circle.network,
                                                             nullptr, 1, LocomotiveKind::Steam),
                              "steam train on the circle");
    for (int press = 0; press < 8; ++press) {
        round.accelerate();
    }
    for (int step = 0; step < 600; ++step) {
        stepTrain(round, circle);
        const auto pose =
            requireValue(round.placement(catalog, circle.rails, circle.network), "steam on curve");
        const auto curveParts = requireValue(
            round.vehicleInstances(catalog, circle.rails, circle.network), "steam curve parts");
        requireSteamWheelsOnTrack(curveParts, pose, 0.01);
        // Bissel sur le cercle (rayon 5), à la hauteur de son axe.
        require(std::abs(
                    std::hypot(curveParts[4].x - circleCenter.x, curveParts[4].z - circleCenter.z) -
                    5.0) < kTolerance,
                "pony axle on the curve");
    }
}

} // namespace

/**
 * @brief Exécute la recette de la locomotive sans GPU.
 * @param argc Nombre d'arguments, le chemin du catalogue attendu.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro en cas de succès.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto catalog = loadCatalog(argv[1]);
        checkCircle(catalog);
        checkCursorHelpers(catalog);
        checkLine(catalog);
        checkCommands(catalog);
        checkTurnout(catalog);
        checkCrossing(catalog);
        checkWagon(catalog);
        checkSteam(catalog);
        std::cout << "Train: circle, line stops, turnout, crossing, commands, wheels, wagon, "
                     "steam: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
