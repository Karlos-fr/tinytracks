/**
 * @file ramp_test.cpp
 * @brief Recette sans GPU de la rampe P6.D : pièce du catalogue, sens choisi à l'aimantation,
 *        enchaînement jusqu'à un étage, refus sous le plateau, train sur le circuit des rampes
 *        et picking à la hauteur des voies.
 */
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "editor_helpers.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/route_geometry.hpp"
#include "railway/turnout_board.hpp"
#include "rendering/camera.hpp"
#include "require_value.hpp"
#include "simulation/simulation.hpp"
#include "simulation/train.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Identifiant de la rampe livrée. */
constexpr std::string_view kRamp = "rail.ramp";
/** @brief Index de la rampe dans la palette de l'éditeur. */
constexpr std::size_t kRampTile = 1;
/** @brief Index du droit dans la palette de l'éditeur. */
constexpr std::size_t kStraightTile = 0;
/** @brief Écart du pointeur au-delà d'un port visé, en unités, sous le rayon d'aimantation. */
constexpr double kAimAhead = 0.6;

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
 * @brief Construit le rayon de la caméra par défaut qui passe par un point du monde.
 *
 * Le rayon a la direction de visée de CameraController (orthographique, trois-quarts) : c'est
 * celui que pickRay renverrait pour le pixel où ce point apparaît.
 * @param camera Caméra dont la direction de visée est reprise.
 * @param point Point visé, à sa hauteur.
 * @return Rayon dont l'origine est au sol.
 */
core::Ray rayThrough(const rendering::CameraController &camera, core::Vec3 point) {
    const auto view = camera.view();
    core::Vec3 direction{view.target.x - view.position.x, view.target.y - view.position.y,
                         view.target.z - view.position.z};
    const double t = point.y / direction.y;
    return {{point.x - t * direction.x, 0.0, point.z - t * direction.z}, direction};
}

/**
 * @brief Positionne un port nommé d'une pièce posée.
 * @param catalog Catalogue des pièces.
 * @param rail Pièce posée.
 * @param id Identifiant local du port.
 * @return Port absolu.
 */
railway::RailPort worldPort(const railway::RailCatalog &catalog, const railway::PlacedRail &rail,
                            std::string_view id) {
    const auto &definition = piece(catalog, rail.type.value);
    const auto found = std::ranges::find(definition.ports, id, &railway::CatalogPort::id);
    require(found != definition.ports.end(), "port missing");
    return requireValue(railway::positionPort(found->geometry, rail.pose), "port position");
}

/**
 * @brief Vérifie la rampe livrée : contrat du catalogue et profil linéaire de 10 %.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCatalog(const railway::RailCatalog &catalog) {
    const auto &ramp = piece(catalog, kRamp);
    const auto &straight = piece(catalog, "rail.straight");
    require(ramp.family == "straight" && ramp.modelPath == "assets/models/ramp.glb",
            "ramp family and model");
    require(ramp.ports.size() == 2 && ramp.ports[0].id == "entry" &&
                ramp.ports[0].geometry.altitude == 0 && ramp.ports[1].id == "exit" &&
                ramp.ports[1].geometry.altitude == 4,
            "ramp ports: low entry, exit 4 plates higher");
    require(std::abs(ramp.ports[1].geometry.point.x - straight.ports[1].geometry.point.x) < 1e-12 &&
                std::abs(ramp.ports[1].geometry.point.z - straight.ports[1].geometry.point.z) <
                    1e-12 &&
                ramp.ports[1].geometry.heading == straight.ports[1].geometry.heading,
            "ramp has the straight's plan");
    require(ramp.footprint.size() == straight.footprint.size(), "ramp footprint");
    const auto &route = ramp.routes.front();
    require(ramp.routes.size() == 1 && route.risePlates == 4, "ramp route rise");
    require(std::abs(railway::routeLength(route) - 2.0) < 1e-12, "ramp horizontal length");
    const auto middle =
        requireValue(railway::sampleRoute(route, 1.0, railway::TravelDirection::Forward), "mid");
    require(std::abs(middle.altitude - 2.0) < 1e-12 && std::abs(middle.grade - 0.1) < 1e-12,
            "ten percent grade");
    // Hauteur de voie sous un point : pièce plate à sa pose, rampe selon son profil.
    const railway::RailPose pose{0, 0, 40, 0};
    require(std::abs(railway::trackHeightAt(ramp, pose, {0.0, -1.0}) - 2.1) < 1e-3,
            "track height in the middle of a raised ramp");
    require(std::abs(railway::trackHeightAt(straight, pose, {0.0, -1.0}) - 2.0) < 1e-12,
            "track height of a raised straight");
}

/**
 * @brief Charge un circuit dans un éditeur, prend la rampe en main et vise un port libre.
 * @param catalog Catalogue réel.
 * @param rails Circuit initial.
 * @param camera Caméra de visée.
 * @param end Rail dont le port est visé.
 * @param port Port visé.
 * @return Éditeur prêt, aperçu calculé.
 */
editor::EditorController aimRampAt(const railway::RailCatalog &catalog,
                                   railway::PlacedRailList rails,
                                   const rendering::CameraController &camera, core::InstanceId end,
                                   std::string_view port) {
    editor::EditorController editor;
    require(editor.load(catalog, std::move(rails)), "editor load");
    const auto *rail = editor.railList().find(end);
    require(rail != nullptr, "aimed rail");
    const auto target = worldPort(catalog, *rail, port);
    const double angle = target.heading * 2.0 * 3.141592653589793 / railway::kHeadingCount;
    const core::Vec3 aim{target.point.x + std::sin(angle) * kAimAhead,
                         railway::plateHeight(target.altitude),
                         target.point.z - std::cos(angle) * kAimAhead};
    editor.selectPiece(kRampTile);
    editor.aimPreview(rayThrough(camera, aim));
    return editor;
}

/**
 * @brief Vérifie le sens choisi par l'aimantation : monter depuis le sol, descendre depuis une
 *        voie plate en hauteur, suivre l'élan d'une rampe, et défiler vers l'autre sens.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkMagnetDirection(const railway::RailCatalog &catalog) {
    const rendering::CameraController camera;
    const core::TypeId straight{"rail.straight"};
    const core::TypeId ramp{std::string(kRamp)};
    // Au sol : une seule variante, qui monte (accrochée par son port bas).
    {
        railway::PlacedRailList rails;
        const auto ground = requireValue(rails.add(straight, {0, 0, 0, 0}), "ground");
        auto editor = aimRampAt(catalog, std::move(rails), camera, ground, "exit");
        require(editor.magnetPort().has_value() && editor.previewAllowed(), "ramp snaps at ground");
        require(editor.magnetOptions().size() == 1 && editor.preview()->pose.altitude == 0 &&
                    editor.magnetOptions()[0].localPort == "entry",
                "only the climbing ramp at ground level");
    }
    // Voie plate à un étage : deux variantes ; la descente est proposée d'abord, la rotation
    // passe à la montée puis revient.
    {
        railway::PlacedRailList rails;
        const auto high = requireValue(rails.add(straight, {0, 0, 40, 0}), "high");
        auto editor = aimRampAt(catalog, std::move(rails), camera, high, "exit");
        require(editor.magnetPort().has_value() && editor.magnetOptions().size() == 2,
                "two ramp variants on a raised flat port");
        require(editor.preview()->pose.altitude == 36 &&
                    editor.magnetOptions()[editor.magnetVariant()].localPort == "exit",
                "ramp descends from a raised flat track");
        editor.rotate();
        require(editor.preview()->pose.altitude == 40, "rotation offers the climbing ramp");
        editor.rotate();
        require(editor.preview()->pose.altitude == 36, "rotation comes back to the descent");
    }
    // Haut d'une rampe montante : on continue de monter.
    {
        railway::PlacedRailList rails;
        const auto up = requireValue(rails.add(ramp, {0, 0, 20, 0}), "rising ramp");
        auto editor = aimRampAt(catalog, std::move(rails), camera, up, "exit");
        require(editor.magnetPort().has_value() && editor.preview()->pose.altitude == 24,
                "a rising ramp keeps rising");
    }
    // Bas d'une rampe montante (entrée), vu comme le bas d'une descente : on continue de descendre.
    {
        railway::PlacedRailList rails;
        const auto up = requireValue(rails.add(ramp, {0, 0, 20, 0}), "rising ramp");
        auto editor = aimRampAt(catalog, std::move(rails), camera, up, "entry");
        require(editor.magnetPort().has_value() && editor.preview()->pose.altitude == 16,
                "a descending ramp keeps descending");
    }
    // La règle ne change rien aux pièces plates : un droit garde la variante la plus proche.
    {
        railway::PlacedRailList rails;
        const auto high = requireValue(rails.add(straight, {0, 0, 40, 0}), "high");
        const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
        const auto ports = railway::findFreePortsAlong(catalog, rails, network,
                                                       core::verticalRay({0.0, 0.0, -2.0}), 0.1);
        require(ports.size() == 1 && ports.front().reference.rail == high, "free raised port");
        require(railway::preferredClimb(catalog, rails, ports.front()) < 0,
                "flat raised port prefers going down");
    }
}

/**
 * @brief Monte d'un étage en posant dix rampes à la souris, puis prolonge en hauteur par un
 *        droit ; vérifie aussi la descente depuis cet étage.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkStoreyChain(const railway::RailCatalog &catalog) {
    const rendering::CameraController camera;
    railway::PlacedRailList rails;
    static_cast<void>(requireValue(rails.add(core::TypeId{"rail.straight"}, {0, 0, 0, 0}), "base"));
    editor::EditorController editor;
    require(editor.load(catalog, std::move(rails)), "chain load");
    // Vise 0,6 unité au-delà du port ouvert, à sa hauteur, puis clique.
    const auto extend = [&editor, &camera, &catalog](std::size_t tile, railway::Plates altitude) {
        // Montée : chaque pièce est accrochée par son entrée, le port ouvert est sa sortie.
        const auto open = worldPort(catalog, editor.rails().back(), "exit");
        editor.selectPiece(tile);
        const auto pointer = rayThrough(
            camera, {open.point.x, railway::plateHeight(open.altitude), open.point.z - kAimAhead});
        editor.aimPreview(pointer);
        require(editor.magnetPort().has_value() && editor.previewAllowed(),
                "chain preview snapped");
        require(editor.preview()->pose.altitude == altitude, "chain preview altitude");
        const auto before = editor.rails().size();
        require(editor.tapAlong(pointer), "chain tap");
        require(editor.rails().size() == before + 1, "chain piece placed");
    };
    for (railway::Plates step = 0; step < 10; ++step) {
        extend(kRampTile, step * 4);
    }
    const auto top = worldPort(catalog, editor.rails().back(), "exit");
    require(top.altitude == railway::kStoreyPlates, "ten ramps climb one storey");
    extend(kStraightTile, railway::kStoreyPlates);
    require(editor.rails().size() == 12 && editor.network().externalCount() == 11,
            "ten ramps and a raised straight all joined");
    // Depuis la voie plate en hauteur, une rampe redescend.
    const auto &raised = editor.rails().back();
    const auto end = worldPort(catalog, raised, "exit");
    editor.selectPiece(kRampTile);
    const auto pointer =
        rayThrough(camera, {end.point.x, railway::plateHeight(end.altitude), end.point.z - 0.6});
    editor.aimPreview(pointer);
    require(editor.previewAllowed() && editor.preview()->pose.altitude == 36,
            "descent offered from the storey");
    require(editor.tapAlong(pointer) && editor.network().externalCount() == 12,
            "descending ramp joined");
}

/**
 * @brief Vérifie qu'une rampe ne passe jamais sous le plateau : variante descendante écartée au
 *        sol, pose retournée refusée et aperçu affiché en refus.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkUnderground(const railway::RailCatalog &catalog) {
    const core::TypeId ramp{std::string(kRamp)};
    railway::PlacedRailList rails;
    const auto ground =
        requireValue(rails.add(core::TypeId{"rail.straight"}, {0, 0, 0, 0}), "ground straight");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    const auto ports = railway::findFreePortsAlong(catalog, rails, network,
                                                   core::verticalRay({0.0, 0.0, -2.0}), 0.1);
    require(ports.size() == 1 && ports.front().reference.rail == ground, "ground exit port");
    const auto options = railway::magnetOptions(catalog, rails, network, ramp, ports.front());
    require(options.size() == 1 && options.front().localPort == "entry",
            "descending ramp under the board discarded");
    // Rampe retournée (cap 16) dont le port haut toucherait le port au sol : son pied serait à
    // -4 plaques.
    const auto sunk =
        railway::preparePlacement(catalog, rails, ramp, {0, -4 * railway::kPoseScale, 0, 16});
    require(!sunk, "ramp below the board accepted");
    // À l'éditeur : la même pose libre reste affichée, refusée (rose).
    editor::EditorController editor;
    require(editor.load(catalog, std::move(rails)), "underground load");
    editor.selectPiece(kRampTile);
    editor.rotate();
    editor.rotate();
    require(editor.placementHeading() == 16, "ramp turned around");
    tinytracks::testing::aimAt(editor, core::Vec3{0.0, 0.0, -4.0});
    require(editor.preview() && !editor.previewAllowed() && !editor.magnetPort().has_value(),
            "underground ramp shown as refused");
    require(tinytracks::testing::tapAt(editor, core::Vec3{0.0, 0.0, -4.0}) &&
                editor.rails().size() == 1,
            "refused ramp not placed");
}

/**
 * @brief Fait rouler la locomotive sur le circuit des rampes : montée, étage, descente, sans
 *        arrêt, et bogies exactement sur la voie en pente.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkRampTrain(const railway::RailCatalog &catalog) {
    const auto rails = requireValue(railway::makeRampDemoCircuit(catalog), "ramp demo");
    require(rails.size() == 20 + 4 + 16 + 24 + 6, "ramp demo size");
    const auto network = requireValue(railway::buildRailNetwork(catalog, rails), "network");
    // 64 pièces de la boucle fermée (64 raccords) et 6 droits en impasse (5 raccords).
    require(network.externalCount() == 69, "ramp demo joints");
    // La section en hauteur enjambe la voie au sol : chaque pièce se reposerait à l'identique.
    for (const auto &rail : rails.rails()) {
        auto others = rails;
        require(others.remove(rail.id).has_value(), "remove demo rail");
        const auto again = requireValue(
            railway::preparePlacement(catalog, others, rail.type, rail.pose), "demo again");
        require(again.pose.altitude == rail.pose.altitude && again.pose.x == rail.pose.x &&
                    again.pose.z == rail.pose.z,
                "ramp demo pose changed");
    }
    simulation::Simulation sim;
    require(sim.placeTrain(rails.rails().front().id, catalog, rails, network), "train placed");
    for (int index = 0; index < 10; ++index) {
        sim.accelerateTrain();
    }
    double highest = 0.0;
    bool climbing = false;
    bool descending = false;
    bool landed = false;
    double worstGap = 0.0;
    for (int step = 0; step < 6000; ++step) {
        sim.step(catalog, rails, network);
        const auto parts = requireValue(
            sim.train()->vehicleInstances(catalog, rails, network, &sim.turnouts()), "parts");
        highest = std::max(highest, parts[0].y);
        climbing = climbing || parts[0].pitch > 0.05;
        descending = descending || parts[0].pitch < -0.05;
        landed = landed || (highest > 1.9 && parts[0].y < 1e-9);
        // Les bogies portent la hauteur de la voie sous eux : pas de décalage avec les rails.
        // Contrôle une image sur cinq (0,05 unité parcourue au plus), pour garder la recette
        // rapide en débogage.
        if (step % 5 != 0) {
            continue;
        }
        for (const std::size_t index : {std::size_t{1}, std::size_t{2}}) {
            const auto &bogie = parts[index];
            const auto hit =
                railway::pickRail(catalog, rails, core::verticalRay({bogie.x, 0.0, bogie.z}));
            if (!hit) {
                continue;
            }
            const auto *rail = rails.find(hit->rail);
            const double expected = railway::trackHeightAt(piece(catalog, rail->type.value),
                                                           rail->pose, {bogie.x, bogie.z});
            worstGap = std::max(worstGap, std::abs(bogie.y - expected));
        }
    }
    require(std::abs(highest - 2.0) < 1e-6, "train reaches the storey");
    require(climbing && descending, "train pitches up and down");
    require(landed, "train comes back to the ground");
    require(sim.train()->speed() > 0.0 || sim.train()->speed() < 0.0, "train never stops");
    // Échantillons de hauteur tous les 0,05 unité : 0,1 × 0,025 au pire.
    require(worstGap < 3e-3, "bogie off the sloped track");
}

/**
 * @brief Vérifie le picking à la hauteur des voies : pièce, levier, déplacement et caméra.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkPicking(const railway::RailCatalog &catalog) {
    rendering::CameraController camera;
    // Aller-retour de la caméra : un point en hauteur projeté puis repris par pickRay.
    const core::Viewport viewport{1280.0, 720.0};
    const core::Vec3 raisedPoint{0.5, 2.0, -1.5};
    const auto pixel = requireValue(camera.projectPoint(raisedPoint, viewport), "projection");
    const auto cameraRay = requireValue(camera.pickRay(pixel, viewport), "camera ray");
    const auto back = requireValue(core::pointAtHeight(cameraRay, 2.0), "plane hit");
    require(std::abs(back.x - raisedPoint.x) < 1e-9 && std::abs(back.z - raisedPoint.z) < 1e-9,
            "pickRay is the inverse of projectPoint at any height");
    const auto ground = requireValue(camera.pickGround(pixel, viewport), "ground point");
    require(std::hypot(ground.x - raisedPoint.x, ground.z - raisedPoint.z) > 1.0,
            "a raised point is not above its ground pick");

    // Circuit des rampes : la section en hauteur enjambe la voie au sol en X = 1.
    const auto rails = requireValue(railway::makeRampDemoCircuit(catalog), "ramp demo");
    // Points choisis au milieu des pièces, loin des raccords où les empreintes s'interrompent.
    const auto aboveRay = rayThrough(camera, {1.0, 2.0, -5.0});
    const auto above = requireValue(railway::pickRail(catalog, rails, aboveRay), "raised pick");
    require(rails.find(above.rail)->pose.altitude == railway::kStoreyPlates &&
                std::abs(above.point.y - 2.0) < 1e-9,
            "the raised straight is picked where it is seen");
    const auto oldPick =
        railway::findRailAt(catalog, rails, {aboveRay.origin.x, aboveRay.origin.z});
    require(!oldPick || *oldPick != above.rail, "ground picking missed the raised straight");
    const auto belowRay = rayThrough(camera, {1.0, 0.0, -4.0});
    const auto below = requireValue(railway::pickRail(catalog, rails, belowRay), "ground pick");
    require(rails.find(below.rail)->pose.altitude == 0 && below.point.y == 0.0,
            "the ground spur stays pickable beside the bridge");
    // Le long d'un rayon qui traverse les deux niveaux, la voie haute (plus proche) l'emporte.
    const auto through = rayThrough(camera, {1.6, 2.0, -5.2});
    const auto underneath =
        railway::findRailAt(catalog, rails, {through.origin.x, through.origin.z});
    require(underneath && rails.find(*underneath)->pose.altitude == 0,
            "the ray also crosses the ground spur");
    const auto stacked = requireValue(railway::pickRail(catalog, rails, through), "stacked");
    require(rails.find(stacked.rail)->pose.altitude == railway::kStoreyPlates,
            "the nearest track to the camera wins");
    // Rampe : le point touché est sur la pente.
    const auto *firstRamp = &rails.rails().front();
    const auto rampPoint = core::Vec3{-23.0, 0.1, -5.0};
    const auto rampHit =
        requireValue(railway::pickRail(catalog, rails, rayThrough(camera, rampPoint)), "ramp");
    require(rampHit.rail == firstRamp->id && std::abs(rampHit.point.y - 0.1) < 2e-3,
            "a sloped piece is hit on its slope");

    // Levier d'un aiguillage posé à un étage.
    railway::PlacedRailList raised;
    const auto turnout = requireValue(
        raised.add(core::TypeId{"rail.turnout_r40_left"}, {0, 0, railway::kStoreyPlates, 0}),
        "raised turnout");
    const auto lever =
        requireValue(railway::turnoutLeverPoint(piece(catalog, "rail.turnout_r40_left"),
                                                raised.rails().front().pose),
                     "lever point");
    const auto leverRay = rayThrough(camera, {lever.x, 2.0, lever.z});
    require(railway::turnoutLeverAlong(catalog, raised, leverRay) == turnout,
            "raised lever picked where it is seen");
    require(!railway::turnoutLeverAlong(
                catalog, raised, core::verticalRay({leverRay.origin.x, 0.0, leverRay.origin.z})),
            "ground picking missed the raised lever");

    // Sélection et déplacement d'une pièce en hauteur : le groupe reste sous le pointeur.
    railway::PlacedRailList storey;
    const auto groundStraight =
        requireValue(storey.add(core::TypeId{"rail.straight"}, {0, 0, 0, 8}), "ground straight");
    const auto high =
        requireValue(storey.add(core::TypeId{"rail.straight"},
                                {6 * railway::kPoseScale, 0, railway::kStoreyPlates, 0}),
                     "raised straight");
    editor::EditorController editor;
    require(editor.load(catalog, std::move(storey)), "storey load");
    const auto grab = rayThrough(camera, {6.0, 2.0, -1.0});
    require(editor.tapAlong(grab) && editor.selection().size() == 1 &&
                editor.selection().front() == high,
            "tap selects the raised straight");
    require(editor.beginMoveAlong(grab, {}).has_value() && editor.moving(), "raised lift");
    editor.updateMoveAlong(rayThrough(camera, {9.0, 2.0, 1.0}));
    const auto &moved = editor.moveGroup().front();
    require(moved.id == high && moved.pose.x == 9 * railway::kPoseScale &&
                moved.pose.z == 2 * railway::kPoseScale &&
                moved.pose.altitude == railway::kStoreyPlates,
            "raised group follows the pointer in its own plane");
    require(editor.commitMove({}) == editor::MoveOutcome::Placed, "raised move placed");
    require(editor.railList().find(groundStraight) != nullptr, "ground straight untouched");
}

} // namespace

/**
 * @brief Point d'entrée de la recette de la rampe.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue réel en premier argument.
 * @return Zéro si toutes les propriétés sont vérifiées.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto catalog = railway::parseRailCatalog(readFile(argv[1]));
        checkCatalog(catalog);
        checkMagnetDirection(catalog);
        checkStoreyChain(catalog);
        checkUnderground(catalog);
        checkRampTrain(catalog);
        checkPicking(catalog);
        std::cout << "Ramp: catalog, magnet direction, storey chain, underground refusal, train, "
                     "picking at height: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
