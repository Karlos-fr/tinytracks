/**
 * @file relief_test.cpp
 * @brief Recette sans GPU du relief (P6.C) : dénivelé du catalogue, échantillonnage 3D, train en
 *        pente, aimantation par altitude, superposition entre niveaux et occupation.
 */
#include "core/geometry.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/route_geometry.hpp"
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Identifiant de la rampe de test : droit de 2 unités qui monte de 4 plaques (10 %). */
constexpr std::string_view kRamp = "rail.test_ramp";
/** @brief Tolérance des positions monde, supérieure à la quantification au millionième. */
constexpr double kTolerance = 1e-5;
/** @brief Pas de temps fixe de la simulation, en secondes. */
constexpr double kDt = core::FrameClock::kStepSeconds;

/** @brief Circuit d'un test : catalogue, rails et graphe reconstruit. */
struct Track {
    /** @brief Catalogue de test, avec la rampe. */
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
 * @brief Lit un fichier texte entier.
 * @param path Chemin du fichier.
 * @return Contenu brut.
 */
std::string readFile(const char *path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "catalog not found");
    return {std::istreambuf_iterator<char>{stream}, {}};
}

/**
 * @brief Construit le catalogue de test : le catalogue réel plus une rampe droite de 2 unités
 *        montant de 4 plaques, définie seulement ici (aucune pièce en pente n'est livrée).
 * @param source Contenu du catalogue réel.
 * @return Document JSON du catalogue de test.
 */
nlohmann::json reliefDocument(const std::string &source) {
    auto document = nlohmann::json::parse(source);
    auto ramp = document["pieces"][0];
    require(ramp["id"] == "rail.straight", "first piece is the straight");
    ramp["id"] = std::string(kRamp);
    ramp["name_key"] = std::string(kRamp);
    ramp["ports"][1]["altitude_plates"] = 4;
    ramp["routes"][0]["rise_plates"] = 4;
    document["pieces"].push_back(ramp);
    return document;
}

/**
 * @brief Recherche une définition du catalogue.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant demandé.
 * @return Référence à la définition trouvée.
 */
const railway::CatalogPiece &piece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto found = std::ranges::find(catalog.pieces, id, &railway::CatalogPiece::id);
    require(found != catalog.pieces.end(), "piece missing");
    return *found;
}

/**
 * @brief Vérifie qu'un catalogue modifié est refusé par le chargeur C++.
 * @param document Catalogue de test valide.
 * @param mutate Modification qui doit le rendre invalide.
 * @param message Diagnostic si la modification est acceptée.
 * @return Aucun (void).
 */
void expectRejected(const nlohmann::json &document,
                    const std::function<void(nlohmann::json &)> &mutate, const char *message) {
    auto copy = document;
    mutate(copy);
    try {
        static_cast<void>(railway::parseRailCatalog(copy.dump()));
    } catch (const std::invalid_argument &) {
        return;
    } catch (const nlohmann::json::exception &) {
        return;
    }
    throw std::runtime_error(message);
}

/**
 * @brief Vérifie le chargement du dénivelé : défauts nuls, rampe cohérente et refus.
 * @param source Contenu du catalogue réel.
 * @return Aucun (void).
 */
void checkCatalog(const std::string &source) {
    const auto real = railway::parseRailCatalog(source);
    for (const auto &definition : real.pieces) {
        // La rampe livrée en P6.D est vérifiée par tinytracks_ramp_tests.
        if (definition.id == "rail.ramp") {
            continue;
        }
        for (const auto &port : definition.ports) {
            require(port.geometry.altitude == 0, "shipped piece with a raised port");
        }
        for (const auto &route : definition.routes) {
            require(route.risePlates == 0 && route.startAltitude == 0, "shipped sloped route");
        }
    }
    const auto document = reliefDocument(source);
    const auto catalog = railway::parseRailCatalog(document.dump());
    const auto &ramp = piece(catalog, kRamp);
    require(ramp.ports[0].geometry.altitude == 0 && ramp.ports[1].geometry.altitude == 4,
            "ramp port altitudes");
    require(ramp.routes[0].risePlates == 4 && ramp.routes[0].startAltitude == 0, "ramp route rise");
    const auto last = document["pieces"].size() - 1;
    expectRejected(
        document,
        [last](nlohmann::json &d) { d["pieces"][last]["ports"][1]["altitude_plates"] = 0; },
        "rise without matching port altitude");
    expectRejected(
        document, [last](nlohmann::json &d) { d["pieces"][last]["routes"][0]["rise_plates"] = 3; },
        "rise differing from the port altitudes");
    expectRejected(
        document,
        [last](nlohmann::json &d) { d["pieces"][last]["routes"][0]["rise_plates"] = 4.5; },
        "non-integer rise");
    expectRejected(
        document,
        [last](nlohmann::json &d) { d["pieces"][last]["routes"][0]["rise_plates"] = "4"; },
        "textual rise");
    expectRejected(
        document,
        [last](nlohmann::json &d) { d["pieces"][last]["ports"][1]["altitude_plates"] = true; },
        "boolean altitude");
    expectRejected(
        document,
        [last](nlohmann::json &d) {
            d["pieces"][last]["ports"][1]["altitude_plates"] = 41;
            d["pieces"][last]["routes"][0]["rise_plates"] = 41;
        },
        "rise above one storey");
    expectRejected(
        document,
        [last](nlohmann::json &d) {
            d["pieces"][last]["ports"][1]["altitude_plates"] = -9999999999LL;
            d["pieces"][last]["routes"][0]["rise_plates"] = -9999999999LL;
        },
        "extreme negative rise");
    expectRejected(
        document,
        [last](nlohmann::json &d) {
            d["pieces"][last]["ports"][1]["altitude_plates"] = 18446744073709551615ULL;
            d["pieces"][last]["routes"][0]["rise_plates"] = 18446744073709551615ULL;
        },
        "extreme unsigned rise");
    // 11 plaques sur 2 unités : 27,5 %, au-delà de kMaxRouteGrade.
    expectRejected(
        document,
        [last](nlohmann::json &d) {
            d["pieces"][last]["ports"][1]["altitude_plates"] = 11;
            d["pieces"][last]["routes"][0]["rise_plates"] = 11;
        },
        "grade too steep");
    expectRejected(
        document,
        [last](nlohmann::json &d) { d["pieces"][last]["ports"][0]["altitude_plates"] = 1; },
        "raised entry port");
    // Aiguillage (pièce 2) et croisement (pièce 4) restent à plat.
    expectRejected(
        document,
        [](nlohmann::json &d) {
            d["pieces"][2]["ports"][1]["altitude_plates"] = 4;
            d["pieces"][2]["routes"][0]["rise_plates"] = 4;
        },
        "sloped turnout");
    expectRejected(
        document,
        [](nlohmann::json &d) {
            d["pieces"][4]["ports"][1]["altitude_plates"] = 1;
            d["pieces"][4]["routes"][0]["rise_plates"] = 1;
        },
        "sloped crossing");
}

/**
 * @brief Vérifie l'échantillonnage 3D d'une route en pente, en local et en monde.
 * @param catalog Catalogue de test.
 * @return Aucun (void).
 */
void checkSampling(const railway::RailCatalog &catalog) {
    using railway::TravelDirection;
    const auto &route = piece(catalog, kRamp).routes[0];
    const double grade = 0.2 / 2.0;
    for (const double distance : {0.0, 0.5, 1.0, 2.0}) {
        const auto sample =
            requireValue(railway::sampleRoute(route, distance, TravelDirection::Forward), "up");
        require(std::abs(sample.altitude - 2.0 * distance) < 1e-12, "linear altitude in plates");
        require(std::abs(sample.y - 0.1 * distance) < 1e-12, "height in world units");
        require(std::abs(sample.grade - grade) < 1e-12 &&
                    std::abs(sample.pitch - std::atan(grade)) < 1e-12,
                "uphill grade and pitch");
        require(std::abs(sample.point.z + distance) < 1e-12, "horizontal position unchanged");
        const auto back =
            requireValue(railway::sampleRoute(route, distance, TravelDirection::Reverse), "down");
        require(std::abs(back.altitude - (4.0 - 2.0 * distance)) < 1e-12, "reverse altitude");
        require(std::abs(back.grade + grade) < 1e-12 && back.pitch < 0.0, "downhill grade");
    }
    require(std::abs(railway::routeLength(route) - 2.0) < 1e-12,
            "length is the horizontal projection");
    // Pose à un étage, cap 8 (vers +X) : la pente s'ajoute à l'altitude de la pose.
    const auto pose =
        requireValue(railway::makeRailPose({3.0, 1.0}, railway::kStoreyPlates, 8), "storey pose");
    const auto world = requireValue(
        railway::sampleRouteWorld(route, pose, 1.0, TravelDirection::Forward), "world sample");
    require(std::abs(world.point.x - 4.0) < kTolerance &&
                std::abs(world.point.z - 1.0) < kTolerance,
            "world position");
    require(std::abs(world.altitude - 42.0) < 1e-12 && std::abs(world.y - 2.1) < 1e-12,
            "world altitude");
    require(std::abs(world.grade - grade) < 1e-12, "world grade");
    // Une route plate reste à l'altitude de sa pose.
    const auto flat =
        requireValue(railway::sampleRouteWorld(piece(catalog, "rail.straight").routes[0], pose, 1.0,
                                               TravelDirection::Reverse),
                     "flat sample");
    require(flat.altitude == 40.0 && flat.grade == 0.0 && flat.pitch == 0.0, "flat route");
}

/**
 * @brief Pose une pièce raccordée par l'un de ses ports à un port ouvert.
 * @param track Circuit modifié.
 * @param type Type de la pièce.
 * @param join Indice du port raccordé.
 * @param out Indice du port qui devient le port ouvert.
 * @param open Port ouvert, remplacé par le port de sortie de la pièce.
 * @return Identifiant de la pièce posée.
 */
core::InstanceId chain(Track &track, std::string_view type, std::size_t join, std::size_t out,
                       railway::RailPort &open) {
    const auto &definition = piece(track.catalog, type);
    const auto pose =
        requireValue(railway::snapRailPose(definition.ports[join].geometry, open), "chain snap");
    const auto id =
        requireValue(track.rails.add(core::TypeId{std::string(type)}, pose), "chain add");
    open = requireValue(railway::positionPort(definition.ports[out].geometry, pose), "chain out");
    return id;
}

/**
 * @brief Hauteur attendue de la voie de checkTrain en fonction de Z.
 * @param z Ordonnée sur la ligne, de 0 à -20.
 * @return Hauteur monde de la voie en unités.
 */
double expectedHeight(double z) {
    const double s = -z;
    if (s <= 6.0 || s >= 14.0) {
        return 0.0;
    }
    if (s < 8.0) {
        return 0.1 * (s - 6.0);
    }
    if (s <= 12.0) {
        return 0.2;
    }
    return 0.2 - 0.1 * (s - 12.0);
}

/**
 * @brief Vérifie qu'un train monte et redescend à vitesse constante, bogies à la bonne hauteur.
 * @param catalog Catalogue de test.
 * @return Aucun (void).
 */
void checkTrain(const railway::RailCatalog &catalog) {
    Track track{catalog, {}, {}};
    // Ligne vers -Z : 3 droits au sol, rampe montante, 2 droits à 4 plaques, rampe retournée
    // (raccordée par sa sortie) qui redescend, puis 3 droits au sol.
    railway::RailPort open{{0.0, 0.0}, 0, 0, catalog.gauge};
    const auto first = chain(track, "rail.straight", 0, 1, open);
    for (int index = 0; index < 2; ++index) {
        static_cast<void>(chain(track, "rail.straight", 0, 1, open));
    }
    static_cast<void>(chain(track, kRamp, 0, 1, open));
    require(open.altitude == 4, "top of the ramp");
    for (int index = 0; index < 2; ++index) {
        static_cast<void>(chain(track, "rail.straight", 0, 1, open));
    }
    static_cast<void>(chain(track, kRamp, 1, 0, open));
    require(open.altitude == 0, "bottom of the descending ramp");
    for (int index = 0; index < 3; ++index) {
        static_cast<void>(chain(track, "rail.straight", 0, 1, open));
    }
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    require(track.network.externalCount() == 9, "every joint connected across altitudes");
    auto train = requireValue(
        simulation::Train::placeOnRail(first, track.catalog, track.rails, track.network),
        "train placed");
    for (int index = 0; index < 3; ++index) {
        train.accelerate();
    }
    double highest = 0.0;
    bool climbed = false;
    bool descended = false;
    bool steady = false;
    for (int step = 0; step < 2000; ++step) {
        const double before = train.odometer();
        require(train.step(kDt, track.catalog, track.rails, track.network), "train on track");
        if (train.speed() == 0.0) {
            break;
        }
        if (steady || train.speed() > 3.0 - 1e-9) {
            // La vitesse ne dépend pas de la pente : le pas parcouru reste constant.
            require(std::abs(train.speed() - 3.0) < 1e-9, "speed changed on the slope");
            require(std::abs(train.odometer() - before - 3.0 * kDt) < 1e-9,
                    "distance per step changed on the slope");
            steady = true;
        }
        const auto parts = requireValue(
            train.vehicleInstances(track.catalog, track.rails, track.network), "parts");
        const auto poses =
            requireValue(train.placement(track.catalog, track.rails, track.network), "placement");
        for (const auto &bogie : {poses.frontBogie, poses.rearBogie}) {
            require(std::abs(bogie.y - expectedHeight(bogie.z)) < kTolerance, "bogie height");
            climbed = climbed || bogie.pitch > 0.09;
            descended = descended || bogie.pitch < -0.09;
        }
        require(std::abs(parts[0].y - (poses.frontBogie.y + poses.rearBogie.y) * 0.5) < 1e-12,
                "body height between the bogies");
        require(std::abs(parts[0].pitch - std::atan2(poses.frontBogie.y - poses.rearBogie.y,
                                                     2.0 * simulation::kTrainBogieOffset)) < 1e-6,
                "body pitch follows the bogies");
        for (std::size_t index = 3; index < parts.size(); ++index) {
            const auto &bogie = index < 5 ? poses.frontBogie : poses.rearBogie;
            require(std::abs(parts[index].pitch - bogie.pitch) < 1e-12, "wheelset pitch");
            require(parts[index].y > bogie.y + simulation::kWheelsetHeight * 0.99 - 0.03,
                    "wheelset above its bogie");
            if (bogie.pitch == 0.0) {
                require(std::abs(parts[index].y - bogie.y - simulation::kWheelsetHeight) < 1e-12,
                        "wheelset height on flat track");
            }
        }
        highest = std::max(highest, parts[0].y);
    }
    require(steady, "steady speed never reached");
    require(climbed && descended, "train never pitched up and down");
    require(std::abs(highest - 0.2) < kTolerance, "train reached the upper level");
}

/**
 * @brief Vérifie que les raccords et l'aimantation exigent des altitudes égales.
 * @param catalog Catalogue de test.
 * @return Aucun (void).
 */
void checkMagnet(const railway::RailCatalog &catalog) {
    using railway::RailPose;
    Track track{catalog, {}, {}};
    const auto ramp =
        requireValue(track.rails.add(core::TypeId{std::string(kRamp)}, {0, 0, 0, 0}), "ramp");
    // Droit au sol dont l'entrée touche la sortie haute de la rampe : aucun raccord.
    const auto ground = requireValue(
        track.rails.add(core::TypeId{"rail.straight"}, {0, -2 * railway::kPoseScale, 0, 0}),
        "ground straight");
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    require(track.network.externalCount() == 0, "joint across different altitudes");
    // Le port haut de la rampe reste libre et porte son altitude.
    const auto ports = railway::findFreePortsAlong(track.catalog, track.rails, track.network,
                                                   core::verticalRay({0.0, 0.0, -2.0}), 0.1);
    const auto high = std::ranges::find_if(ports, [ramp](const railway::FreePort &port) {
        return port.reference.rail == ramp && port.reference.port == "exit";
    });
    require(high != ports.end() && high->geometry.altitude == 4, "raised free port");
    // L'aimantation sur ce port pose la pièce à 4 plaques, sinon le droit au sol la gêne.
    require(track.rails.remove(ground).has_value(), "ground straight removed");
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    const auto options = railway::magnetOptions(track.catalog, track.rails, track.network,
                                                core::TypeId{"rail.straight"}, *high);
    require(!options.empty(), "no magnet option on a raised port");
    for (const auto &option : options) {
        require(option.placement.pose.altitude == 4, "magnet ignores the port altitude");
    }
    // Pose au même niveau : raccord reconnu.
    const auto raised = requireValue(
        track.rails.add(core::TypeId{"rail.straight"}, options.front().placement.pose), "raised");
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    require(track.network.externalCount() == 1, "joint at equal altitude");
    // Une rampe ne s'accroche pas par sa sortie haute sur un port au sol : son pivot passerait
    // sous le plateau. Seule la variante par l'entrée (qui monte) est proposée.
    require(track.rails.remove(raised).has_value(), "raised straight removed");
    const auto straight = requireValue(
        track.rails.add(core::TypeId{"rail.straight"}, {5 * railway::kPoseScale, 0, 0, 0}),
        "lone straight");
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    const auto lone = railway::findFreePortsAlong(track.catalog, track.rails, track.network,
                                                  core::verticalRay({5.0, 0.0, -2.0}), 0.1);
    require(lone.size() == 1 && lone.front().reference.rail == straight, "lone straight exit");
    const auto rampOptions = railway::magnetOptions(track.catalog, track.rails, track.network,
                                                    core::TypeId{std::string(kRamp)}, lone.front());
    require(rampOptions.size() == 1 && rampOptions.front().localPort == "entry" &&
                rampOptions.front().placement.pose.altitude == 0,
            "ramp hung under the board");
    // Une pose explicite sous le plateau est refusée.
    RailPose sunk{0, 10 * railway::kPoseScale, -4, 0};
    require(
        railway::preparePlacement(track.catalog, track.rails, core::TypeId{"rail.straight"}, sunk)
                .error() == railway::RailEditError::InvalidPose,
        "pose under the board accepted");
}

/**
 * @brief Essaie de poser un droit en travers (cap 8), pivot donné, à une altitude.
 * @param track Circuit existant.
 * @param x Abscisse du pivot.
 * @param z Ordonnée du pivot.
 * @param altitude Altitude du pivot en plaques.
 * @return Vrai si la pose est acceptée sans aimantation.
 */
bool crossAt(const Track &track, double x, double z, railway::Plates altitude) {
    const auto pose = requireValue(railway::makeRailPose({x, z}, altitude, 8), "cross pose");
    const auto result =
        railway::preparePlacement(track.catalog, track.rails, core::TypeId{"rail.straight"}, pose);
    if (!result) {
        require(result.error() == railway::RailEditError::Overlap, "unexpected refusal");
        return false;
    }
    require(!result->snappedTo && result->pose.altitude == altitude, "unexpected snap");
    return true;
}

/**
 * @brief Vérifie la règle de superposition : un étage moins le tablier, mesuré sur l'altitude
 *        réelle des routes en pente au voisinage du chevauchement.
 * @param catalog Catalogue de test.
 * @return Aucun (void).
 */
void checkStacking(const railway::RailCatalog &catalog) {
    using railway::kMinStackSeparationPlates;
    Track flat{catalog, {}, {}};
    const auto below =
        requireValue(flat.rails.add(core::TypeId{"rail.straight"}, {0, 0, 0, 0}), "below");
    // Droit en travers au-dessus du milieu du premier (empreintes croisées).
    require(!crossAt(flat, -1.0, -1.0, 0), "level overlap accepted");
    require(!crossAt(flat, -1.0, -1.0, kMinStackSeparationPlates - 1), "37 plates accepted");
    require(crossAt(flat, -1.0, -1.0, kMinStackSeparationPlates), "38 plates refused");
    require(crossAt(flat, -1.0, -1.0, railway::kStoreyPlates), "one storey refused");
    // Même règle par en dessous.
    require(flat.rails.remove(below).has_value(), "below removed");
    static_cast<void>(
        requireValue(flat.rails.add(core::TypeId{"rail.straight"}, {0, 0, 40, 0}), "above"));
    require(crossAt(flat, -1.0, -1.0, 2), "38 plates under refused");
    require(!crossAt(flat, -1.0, -1.0, 3), "37 plates under accepted");
    // Rampe de 36 à 40 plaques le long de -Z ; un droit en travers près de son bas ne voit que
    // l'altitude locale (au plus 37,4 plaques), pas le sommet à 40.
    Track slope{catalog, {}, {}};
    static_cast<void>(
        requireValue(slope.rails.add(core::TypeId{std::string(kRamp)}, {0, 0, 36, 0}), "ramp"));
    require(crossAt(slope, -1.0, 0.4, 76), "low end measured with the whole ramp");
    require(!crossAt(slope, -1.0, 0.4, 75), "low end separation too small");
    require(crossAt(slope, -1.0, -2.4, 78), "high end separation refused");
    require(!crossAt(slope, -1.0, -2.4, 77), "high end measured at the low end");
    // Déplacement d'un groupe : même règle que la pose.
    Track group{catalog, {}, {}};
    static_cast<void>(
        requireValue(group.rails.add(core::TypeId{"rail.straight"}, {0, 0, 40, 0}), "upper"));
    const auto lower = requireValue(
        group.rails.add(core::TypeId{"rail.straight"}, {10 * railway::kPoseScale, 0, 0, 0}),
        "lower");
    const std::vector<core::InstanceId> moved{lower};
    const auto scene =
        requireValue(railway::makeGroupMoveScene(group.catalog, group.rails, moved), "scene");
    // Le droit du bas passe en travers sous le milieu du droit du haut : il évite ainsi les
    // supports automatiques (P6.E) posés sous les ports Z = 0 et Z = -2 du droit du haut.
    const auto under = requireValue(
        railway::transformGroup(scene.group, {10.0, 0.0}, {-1.0, -1.0}, 8), "slide under");
    require(railway::groupPlacementValid(group.catalog, scene, under), "group under refused");
    auto level = under;
    level.front().pose.altitude = 39;
    require(!railway::groupPlacementValid(group.catalog, scene, level), "group overlap accepted");
}

/**
 * @brief Vérifie qu'un train sur une voie en hauteur n'occupe pas l'aiguillage dessous.
 * @param catalog Catalogue de test.
 * @return Aucun (void).
 */
void checkOccupancy(const railway::RailCatalog &catalog) {
    Track track{catalog, {}, {}};
    const auto turnout = requireValue(
        track.rails.add(core::TypeId{"rail.turnout_r40_left"}, {0, 0, 0, 0}), "turnout");
    // Ligne à un étage, de X = -5 à X = 7 en Z = -0,5, qui enjambe la pointe de l'aiguillage.
    // Ses supports (P6.E), en X impair, tombent de part et d'autre de l'aiguillage.
    railway::RailPort open{{-5.0, -0.5}, railway::kStoreyPlates, 8, catalog.gauge};
    std::vector<core::InstanceId> upper;
    for (int index = 0; index < 6; ++index) {
        upper.push_back(chain(track, "rail.straight", 0, 1, open));
    }
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    // Chaque droit du haut serait accepté à sa place malgré l'aiguillage dessous.
    for (const auto id : upper) {
        const auto rail = *track.rails.find(id);
        auto others = track.rails;
        require(others.remove(id).has_value(), "remove upper");
        const auto again = requireValue(
            railway::preparePlacement(track.catalog, others, rail.type, rail.pose), "upper again");
        require(again.pose.altitude == rail.pose.altitude && again.pose.x == rail.pose.x &&
                    again.pose.z == rail.pose.z,
                "upper pose changed");
    }
    simulation::Simulation sim;
    // Le troisième droit (X de -1 à 1) est juste au-dessus de la pointe de l'aiguillage.
    require(sim.placeTrain(upper[2], track.catalog, track.rails, track.network), "train placed");
    const auto occupied =
        sim.train()->occupiedRails(track.catalog, track.rails, track.network, &sim.turnouts(),
                                   simulation::kTurnoutClearance, simulation::kTurnoutClearance);
    require(std::ranges::find(occupied, turnout) == occupied.end(),
            "train above occupies the turnout below");
    require(sim.toggleTurnout(turnout, track.catalog, track.rails, track.network).has_value(),
            "turnout under a bridge refused");
}

/**
 * @brief Vérifie le circuit de développement à un étage et le train qui y circule.
 * @param catalog Catalogue de test.
 * @return Aucun (void).
 */
void checkStoreyDemo(const railway::RailCatalog &catalog) {
    Track track{catalog, requireValue(railway::makeStoreyDemoCircuit(catalog), "storey demo"), {}};
    track.network = requireValue(railway::buildRailNetwork(track.catalog, track.rails), "network");
    require(track.rails.size() == 37, "storey demo size");
    // 28 pièces de l'ovale fermé (28 raccords) et 9 droits au sol (8 raccords).
    require(track.network.externalCount() == 36, "storey demo joints");
    for (const auto &rail : track.rails.rails()) {
        auto others = track.rails;
        require(others.remove(rail.id).has_value(), "remove demo rail");
        const auto again = requireValue(
            railway::preparePlacement(track.catalog, others, rail.type, rail.pose), "demo again");
        require(again.pose.altitude == rail.pose.altitude && again.pose.x == rail.pose.x &&
                    again.pose.z == rail.pose.z,
                "demo pose changed");
    }
    simulation::Simulation sim;
    require(
        sim.placeTrain(track.rails.rails().front().id, track.catalog, track.rails, track.network),
        "train on the storey");
    sim.accelerateTrain();
    for (int step = 0; step < 600; ++step) {
        sim.step(track.catalog, track.rails, track.network);
    }
    const auto parts = requireValue(
        sim.train()->vehicleInstances(track.catalog, track.rails, track.network, &sim.turnouts()),
        "storey parts");
    require(std::abs(parts[0].y - 2.0) < 1e-9 && parts[0].pitch == 0.0, "train on the storey");
    require(std::abs(parts[3].y - 2.0 - simulation::kWheelsetHeight) < 1e-9, "storey wheelset");
}

} // namespace

/**
 * @brief Point d'entrée de la recette du relief.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue réel en premier argument.
 * @return Zéro si toutes les propriétés sont vérifiées.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto source = readFile(argv[1]);
        checkCatalog(source);
        const auto catalog = railway::parseRailCatalog(reliefDocument(source).dump());
        checkSampling(catalog);
        checkTrain(catalog);
        checkMagnet(catalog);
        checkStacking(catalog);
        checkOccupancy(catalog);
        checkStoreyDemo(catalog);
        std::cout << "Relief: catalog, 3D sampling, slope train, magnet, stacking, occupancy: "
                     "PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
