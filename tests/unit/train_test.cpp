/**
 * @file train_test.cpp
 * @brief Recette sans GPU de la locomotive : suivi de voie, aiguillage, arrêts et roulis.
 */
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/steam_exhaust.hpp"
#include "simulation/steam_motion.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <array>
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
                (sim.train() != nullptr),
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
    sim.refreshViews(track.catalog, track.rails, track.network);
    require(!sim.stranded(0) && !sim.parts(0).empty(), "views of the running train");
    require(track.rails.remove(firstRail).has_value(), "remove rail");
    rebuild(track);
    require(!train.step(kDt, track.catalog, track.rails, track.network),
            "train on a removed rail stays valid");
    // N3.4 : le train dont la voie disparaît n'est plus retiré ni reposé ; il reste immobilisé,
    // arrêté, à sa dernière pose, jusqu'au retour de sa voie (N3.6 le fera dérailler).
    sim.step(track.catalog, track.rails, track.network);
    sim.refreshViews(track.catalog, track.rails, track.network);
    require(sim.train() != nullptr && sim.trains().size() == 1 && sim.stranded(0) &&
                sim.train()->speed() == 0.0 && sim.train()->targetSpeed() == 0.0 &&
                !sim.parts(0).empty(),
            "simulation keeps the stranded train, stopped");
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
    constexpr std::size_t kTender = simulation::kSteamLocomotiveParts;
    require(parts.size() >= kTender + simulation::kTenderPartCount &&
                parts[0].model == simulation::kSteamLocomotiveModelId &&
                parts[1].model == simulation::kSteamDriverModelId &&
                parts[4].model == simulation::kSteamPonyModelId &&
                parts[5].model == simulation::kCouplingRodModelId &&
                parts[kTender].model == simulation::kTenderModelId &&
                parts[kTender + 1].model == simulation::kTenderWheelsetModelId,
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
    require(parts.size() == simulation::kSteamLocomotiveParts + simulation::kTenderPartCount +
                                simulation::kTrainPartCount &&
                parts[simulation::kSteamLocomotiveParts + simulation::kTenderPartCount].model ==
                    simulation::kWagonModelId,
            "steam parts, then the wagon");
    requireSteamWheelsOnTrack(parts, loco, kTolerance);
    // Hauteurs : axe des roues motrices, du bissel et du tender au-dessus du dessous des traverses.
    require(std::abs(parts[1].y - center.y - simulation::kSteamDriverAxleHeight) < 1e-9 &&
                std::abs(parts[4].y - center.y - simulation::kSteamPonyAxleHeight) < 1e-9 &&
                std::abs(parts[simulation::kSteamLocomotiveParts + 1].y - center.y -
                         simulation::kWheelsetHeight) < 1e-9,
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

/**
 * @brief Tourne un vecteur (y, z) du repère d'une pièce comme le renderer : rotation de -roulis
 *        autour de X, le haut partant vers l'avant (-Z) quand le roulis croît.
 * @param y Hauteur du vecteur dans le modèle.
 * @param z Ordonnée du vecteur dans le modèle.
 * @param roll Roulis de la pièce, en radians.
 * @return Vecteur tourné.
 */
simulation::SidePoint turnLikeRenderer(double y, double z, double roll) {
    return {y * std::cos(roll) + z * std::sin(roll), -y * std::sin(roll) + z * std::cos(roll)};
}

/**
 * @brief Donne la distance entre deux points du plan d'un côté.
 * @param a Premier point.
 * @param b Second point.
 * @return Distance euclidienne, en unités.
 */
double gap(const simulation::SidePoint &a, const simulation::SidePoint &b) {
    return std::hypot(a.y - b.y, a.z - b.z);
}

/**
 * @brief Vérifie, pour un angle de roues, que chaque pièce mobile tient à ses articulations,
 *        recalculées ici indépendamment depuis les cotes des modèles : bielle d'accouplement
 *        horizontale sur les trois manetons, bielle motrice du maneton du milieu à la crosse,
 *        crosse sur l'axe du cylindre et tige de piston dedans, contre-manivelle tournant avec
 *        la roue, barre d'excentrique jusqu'à la tige de tiroir, tige dans sa boîte.
 * @param angle Angle de roulis des roues motrices, en radians.
 * @return Aucun (void).
 */
void requireRodsAttached(double angle) {
    using namespace simulation;
    const auto rods = steamRods(angle);
    constexpr double kJoint = 1e-9;
    for (std::size_t sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const bool right = sideIndex == 0;
        const double side = right ? 1.0 : -1.0;
        const double crank = angle + (right ? kSteamRightPhase : kSteamLeftPhase);
        const auto pinOf = [crank](double axleZ, double radius, double lead) {
            return SidePoint{kSteamDriverAxleHeight + radius * std::cos(crank + lead),
                             axleZ - radius * std::sin(crank + lead)};
        };
        const auto *rod = &rods[sideIndex * 6];
        const auto at = [](const SteamRod &piece) { return SidePoint{piece.y, piece.z}; };
        const auto &coupling = rod[0];
        const auto &connecting = rod[1];
        const auto &crosshead = rod[2];
        const auto &returnCrank = rod[3];
        const auto &eccentric = rod[4];
        const auto &valve = rod[5];
        require(
            coupling.model == kCouplingRodModelId && connecting.model == kConnectingRodModelId &&
                crosshead.model == kCrossheadModelId && returnCrank.model == kReturnCrankModelId &&
                eccentric.model == kEccentricRodModelId && valve.model == kValveRodModelId,
            "rod order");
        require(std::abs(coupling.x - side * kCouplingRodX) < 1e-12 &&
                    std::abs(connecting.x - side * kConnectingRodX) < 1e-12 &&
                    std::abs(eccentric.x - side * kEccentricRodX) < 1e-12,
                "rods on their side planes");
        // Bielle d'accouplement : horizontale, ses trois œils sur les trois manetons.
        const double spacing = kSteamDriverZ[1] - kSteamDriverZ[0];
        require(coupling.roll == 0.0 &&
                    gap(at(coupling), pinOf(kSteamDriverZ[1], kSteamCrankRadius, 0.0)) < kJoint &&
                    gap({coupling.y, coupling.z - spacing},
                        pinOf(kSteamDriverZ[0], kSteamCrankRadius, 0.0)) < kJoint &&
                    gap({coupling.y, coupling.z + spacing},
                        pinOf(kSteamDriverZ[2], kSteamCrankRadius, 0.0)) < kJoint,
                "coupling rod left a crank pin");
        // Bielle motrice : tête au maneton du milieu, pied à l'axe de la crosse.
        const auto end = turnLikeRenderer(0.0, -kSteamConnectingRod, connecting.roll);
        require(gap(at(connecting), at(coupling)) < kJoint &&
                    gap({connecting.y + end.y, connecting.z + end.z}, at(crosshead)) < 1e-9,
                "connecting rod left the crank pin or the crosshead");
        // Crosse sur l'axe du cylindre, entre les glissières ; tige de piston dans le cylindre.
        require(crosshead.roll == 0.0 && std::abs(crosshead.y - kSteamDriverAxleHeight) < kJoint &&
                    crosshead.z - kSteamPistonRod > kSteamCylinderZ[0] &&
                    crosshead.z - kSteamPistonRod < kSteamCylinderZ[1] &&
                    crosshead.z > kSteamSlideBarsZ[0] && crosshead.z < kSteamSlideBarsZ[1],
                "piston rod out of its cylinder");
        // Contre-manivelle solidaire de la roue : son bout suit le cercle de rayon 0,05.
        const auto arm =
            turnLikeRenderer(kSteamReturnRadius * std::cos(kSteamReturnLead) - kSteamCrankRadius,
                             -kSteamReturnRadius * std::sin(kSteamReturnLead), returnCrank.roll);
        const auto returnPin = pinOf(kSteamDriverZ[1], kSteamReturnRadius, kSteamReturnLead);
        require(gap(at(returnCrank), at(coupling)) < kJoint &&
                    gap({returnCrank.y + arm.y, returnCrank.z + arm.z}, returnPin) < 1e-9 &&
                    gap(at(eccentric), returnPin) < 1e-9,
                "return crank left its pin");
        // Barre d'excentrique jusqu'à la tige de tiroir, horizontale dans sa boîte.
        const auto reach = turnLikeRenderer(0.0, -kSteamEccentricRod, eccentric.roll);
        require(gap({eccentric.y + reach.y, eccentric.z + reach.z}, at(valve)) < 1e-9 &&
                    valve.roll == 0.0 && std::abs(valve.y - kSteamValveHeight) < kJoint &&
                    valve.z - kSteamValveRod > kSteamValveChestZ[0] &&
                    valve.z - kSteamValveRod < kSteamValveChestZ[1],
                "eccentric rod left the valve rod, or valve rod out of its chest");
    }
}

/**
 * @brief Ramène un point monde dans le repère local d'une caisse (X droite, Y haut, Z arrière).
 * @param body Pièce de la caisse (origine, cap, tangage).
 * @param part Pièce dont l'origine est convertie.
 * @return Coordonnées locales (x, y, z).
 */
std::array<double, 3> toLocal(const core::VehicleInstance &body,
                              const core::VehicleInstance &part) {
    const double dx = part.x - body.x;
    const double dy = part.y - body.y;
    const double dz = part.z - body.z;
    const double cosA = std::cos(body.yaw);
    const double sinA = std::sin(body.yaw);
    const double cosP = std::cos(body.pitch);
    const double sinP = std::sin(body.pitch);
    // Base de placeOnBody : droite (cos a, 0, sin a), haut (-sin a sin p, cos p, cos a sin p),
    // arrière (-sin a cos p, -sin p, cos a cos p).
    return {dx * cosA + dz * sinA, -dx * sinA * sinP + dy * cosP + dz * cosA * sinP,
            -dx * sinA * cosP - dy * sinP + dz * cosA * cosP};
}

/**
 * @brief Vérifie les bielles de la vapeur (N2.3) : à tout angle des roues, aucune pièce ne quitte
 *        son articulation ; en marche avant puis arrière, en ligne droite et en courbe, la bielle
 *        d'accouplement dessinée reste sur le maneton dessiné de chaque roue motrice, et le
 *        mécanisme ne saute jamais d'une image à l'autre.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSteamRods(const railway::RailCatalog &catalog) {
    using namespace simulation;
    constexpr int kSamples = 7200;
    for (int sample = 0; sample <= kSamples; ++sample) {
        const double angle = kFullTurn * static_cast<double>(sample) / kSamples;
        requireRodsAttached(angle);
        requireRodsAttached(-angle);
        requireRodsAttached(angle + 40.0 * kFullTurn);
    }
    railway::RailPoint center;
    const auto circle = makeCircle(catalog, center);
    auto train =
        requireValue(Train::placeOnRail(circle.rails.rails().front().id, catalog, circle.rails,
                                        circle.network, nullptr, 0, LocomotiveKind::Steam),
                     "steam train for the rods");
    std::array<double, 3> previous{};
    bool first = true;
    const auto check = [&](const char *phase) {
        const auto parts =
            requireValue(train.vehicleInstances(catalog, circle.rails, circle.network), phase);
        const auto &body = parts[0];
        for (std::size_t sideIndex = 0; sideIndex < 2; ++sideIndex) {
            const auto &coupling = parts[kSteamRunningParts + sideIndex * 6];
            const auto rod = toLocal(body, coupling);
            const double phaseAngle = sideIndex == 0 ? kSteamRightPhase : kSteamLeftPhase;
            for (std::size_t axle = 0; axle < 3; ++axle) {
                // Maneton dessiné : axe de l'essieu dessiné, plus le maneton tourné de son roulis.
                const auto wheel = toLocal(body, parts[1 + axle]);
                const auto pin = turnLikeRenderer(kSteamCrankRadius * std::cos(phaseAngle),
                                                  -kSteamCrankRadius * std::sin(phaseAngle),
                                                  parts[1 + axle].roll);
                const double eye = rod[2] + (static_cast<double>(axle) - 1.0) *
                                                (kSteamDriverZ[1] - kSteamDriverZ[0]);
                require(std::abs(rod[1] - (wheel[1] + pin.y)) < 1e-6 &&
                            std::abs(eye - (wheel[2] + pin.z)) < 1e-6,
                        "drawn coupling rod left a drawn crank pin");
            }
            if (sideIndex == 0) {
                // Continuité : à 8 u/s et 60 pas par seconde, la manivelle tourne d'au plus
                // 0,84 rad par pas, soit une corde de 0,057 sur le rayon de 0,07.
                if (!first) {
                    require(std::hypot(rod[1] - previous[1], rod[2] - previous[2]) < 0.06,
                            "rods jumped between two steps");
                }
                previous = rod;
                first = false;
            }
        }
    };
    check("rods at rest");
    for (int press = 0; press < 8; ++press) {
        train.accelerate();
    }
    for (int step = 0; step < 900; ++step) {
        stepTrain(train, circle);
        check("rods forward");
    }
    for (int press = 0; press < 16; ++press) {
        train.decelerate();
    }
    for (int step = 0; step < 1500; ++step) {
        stepTrain(train, circle);
        check("rods in reverse");
    }
    require(train.speed() < 0.0, "steam train reversing");
}

/**
 * @brief Compte les bouffées vivantes d'une nature.
 * @param exhaust Échappement.
 * @param kind Nature cherchée.
 * @return Nombre de bouffées.
 */
std::size_t countPuffs(const simulation::SteamExhaust &exhaust, simulation::PuffKind kind) {
    return static_cast<std::size_t>(
        std::ranges::count(exhaust.puffs(), kind, &simulation::ExhaustPuff::kind));
}

/**
 * @brief Vérifie la fumée et la vapeur (N2.4), logique pure : quatre coups par tour de roue
 *        sur le train qui roule, plus serrés avec la vitesse, plus épais à l'accélération, mince
 *        filet seul à l'arrêt, jets des purgeurs au démarrage puis plus rien, bouffées qui
 *        montent, gonflent, s'estompent, disparaissent et sont poussées par le vent.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSteamExhaust(const railway::RailCatalog &catalog) {
    using namespace simulation;
    const double beat = exhaustBeatDistance();
    require(std::abs(beat * 4.0 - 2.0 * std::numbers::pi * kSteamDriverRadius) < 1e-12,
            "four beats per wheel turn");
    // Train réel sur le cercle : chaque coup correspond à un quart de tour des roues motrices.
    railway::RailPoint center;
    const auto circle = makeCircle(catalog, center);
    auto train =
        requireValue(Train::placeOnRail(circle.rails.rails().front().id, catalog, circle.rails,
                                        circle.network, nullptr, 0, LocomotiveKind::Steam),
                     "steam train for the exhaust");
    SteamExhaust exhaust;
    const auto feed = [&](double seconds) {
        const auto parts =
            requireValue(train.vehicleInstances(catalog, circle.rails, circle.network), "parts");
        const ExhaustInput input{parts[0], train.odometer(), train.speed(), train.targetSpeed()};
        exhaust.update(seconds, &input, 0.0, 0.0);
    };
    // Cinq secondes à l'arrêt : aucun coup, seulement le filet, sans vapeur.
    for (int step = 0; step < 300; ++step) {
        feed(kDt);
    }
    require(exhaust.beats() == 0 && countPuffs(exhaust, PuffKind::Steam) == 0 &&
                !exhaust.puffs().empty(),
            "only the wisp while standing");
    for (const auto &puff : exhaust.puffs()) {
        require(puff.density < 0.3 && puff.size < 0.1, "thin wisp at rest");
    }
    // Démarrage : jets des purgeurs, épais coups d'échappement en accélérant.
    train.accelerate();
    train.accelerate();
    bool sawJet = false;
    double accelerating = 0.0;
    for (int step = 0; step < 60; ++step) {
        stepTrain(train, circle);
        feed(kDt);
        sawJet = sawJet || countPuffs(exhaust, PuffKind::Steam) > 0;
        if (train.speed() < train.targetSpeed() && exhaust.beats() > 0) {
            accelerating = std::max(accelerating, exhaust.puffs().back().density);
        }
    }
    require(sawJet, "cylinder cocks blow when starting");
    for (const auto &puff : exhaust.puffs()) {
        if (puff.kind == PuffKind::Steam) {
            require(puff.position.y < 0.6, "cock steam near the rails");
        }
    }
    // Régime établi à 2 u/s, puis à 8 u/s : le rythme suit exactement la distance parcourue.
    for (int step = 0; step < 240; ++step) {
        stepTrain(train, circle);
        feed(kDt);
    }
    require(train.speed() == 2.0 && countPuffs(exhaust, PuffKind::Steam) == 0,
            "cocks closed once under way");
    require(exhaust.beats() == static_cast<std::size_t>(std::floor(train.odometer() / beat)),
            "one puff per quarter wheel turn");
    double cruising = 1.0;
    std::size_t before = exhaust.beats();
    for (int step = 0; step < 120; ++step) {
        stepTrain(train, circle);
        feed(kDt);
        if (exhaust.beats() > before) {
            cruising = std::min(cruising, exhaust.puffs().back().density);
        }
    }
    const std::size_t slow = exhaust.beats() - before;
    require(accelerating > cruising + 0.2, "thicker puffs when accelerating");
    for (int press = 0; press < 8; ++press) {
        train.accelerate();
    }
    for (int step = 0; step < 240; ++step) {
        stepTrain(train, circle);
        feed(kDt);
    }
    before = exhaust.beats();
    for (int step = 0; step < 120; ++step) {
        stepTrain(train, circle);
        feed(kDt);
    }
    const std::size_t fast = exhaust.beats() - before;
    require(train.speed() == kTrainMaxSpeed && fast > 3 * slow, "puffs closer together at speed");
    require(exhaust.beats() == static_cast<std::size_t>(std::floor(train.odometer() / beat)),
            "rhythm still faithful at speed");
    require(exhaust.puffs().size() <= kMaxExhaustPuffs, "bounded puff count");

    // Vie d'une bouffée, sans vent puis avec : elle monte, gonfle, s'estompe et disparaît.
    for (const double wind : {0.0, 2.0}) {
        SteamExhaust lone;
        core::VehicleInstance body{kSteamLocomotiveModelId, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        ExhaustInput input{body, 10.0, 1.0, 1.0};
        lone.update(0.0, &input, wind, 0.0);
        input.odometer += beat * 1.01;
        lone.update(0.0, &input, wind, 0.0);
        require(lone.beats() == 1, "one beat");
        auto previous = lone.puffs().back();
        const double startX = previous.position.x;
        for (int step = 1; step < 300; ++step) {
            lone.update(kDt, nullptr, wind, 0.0);
            if (lone.puffs().empty()) {
                require(step * kDt >= kSmokeLifetime - 2.0 * kDt, "puff vanished too early");
                break;
            }
            const auto &now = lone.puffs().back();
            require(now.age > previous.age && now.position.y > previous.position.y &&
                        puffRadius(now) > puffRadius(previous),
                    "puff rises and swells");
            if (previous.age > 0.1) {
                require(puffOpacity(now) < puffOpacity(previous), "puff fades");
            }
            if (step * kDt > 1.0 && step * kDt < 1.0 + kDt) {
                require(wind == 0.0 ? std::abs(now.position.x - startX) < 1e-9
                                    : now.position.x - startX > 0.5,
                        "wind pushes the smoke");
            }
            previous = now;
        }
        require(lone.puffs().empty(), "puff gone after its lifetime");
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
        checkSteamRods(catalog);
        checkSteamExhaust(catalog);
        std::cout << "Train: circle, line stops, turnout, crossing, commands, wheels, wagon, "
                     "steam: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
