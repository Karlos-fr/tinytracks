/**
 * @file supports_test.cpp
 * @brief Recette sans GPU des supports automatiques P6.E : composition des piles, un support par
 *        raccord en hauteur, filtre du futur pont et refus des conflits avec les voies
 *        inférieures (pose, déplacement, collage, aperçu de l'éditeur).
 */
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "editor_helpers.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/supports.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Type du droit livré. */
const core::TypeId kStraight{"rail.straight"};
/** @brief Type de la rampe livrée. */
const core::TypeId kRamp{"rail.ramp"};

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
 * @brief Construit une pose à partir de coordonnées en unités du monde.
 * @param x Abscisse du pivot, en unités du monde.
 * @param z Ordonnée Z du pivot, en unités du monde.
 * @param altitude Altitude en plaques.
 * @param heading Cap en pas de 11,25 degrés.
 * @return Pose quantifiée.
 */
railway::RailPose pose(double x, double z, railway::Plates altitude, unsigned heading) {
    return requireValue(railway::makeRailPose({x, z}, altitude, heading), "pose");
}

/**
 * @brief Vérifie la règle de composition pour chaque hauteur de 0 à 320 plaques, recalculée
 *        indépendamment d'après le README des supports, et ses exemples.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkComposition() {
    using railway::SupportElement;
    using railway::SupportLayer;
    std::size_t longest = 0;
    for (railway::Plates height = -2; height <= railway::kMaxAltitudePlates; ++height) {
        const auto layers = railway::composeSupport(height);
        if (height <= 0) {
            require(layers.empty(), "no support at or below the board");
            continue;
        }
        // Pile jointive depuis le plateau, dont le dessus est exactement à H plaques.
        railway::Plates top = 0;
        for (const auto &layer : layers) {
            require(layer.base == top, "contiguous stack from the board");
            top += railway::supportElementPlates(layer.element);
        }
        require(top == height, "stack height is exact");
        require(std::abs(railway::plateHeight(top) - height * 0.05) < 1e-12,
                "top at H x 0.05 world units");
        const auto count = [&layers](SupportElement element) {
            return static_cast<railway::Plates>(
                std::ranges::count(layers, element, &SupportLayer::element));
        };
        if (height <= 3) {
            require(count(SupportElement::Block) == height &&
                        layers.size() == static_cast<std::size_t>(height),
                    "low stack of blocks");
            continue;
        }
        const railway::Plates rest = height - 4;
        require(layers.front() == SupportLayer{SupportElement::Foot, 0}, "foot first");
        require(layers.back() == SupportLayer{SupportElement::Cap, height - 2}, "cap last");
        require(count(SupportElement::ColumnStorey) == rest / 40 &&
                    count(SupportElement::Column) == (rest % 40) / 4 &&
                    count(SupportElement::Shim) == rest % 4 && count(SupportElement::Block) == 0,
                "element counts follow the rule");
        // Ordre : étages, puis colonnes, puis cales.
        std::vector<SupportElement> middle;
        for (std::size_t index = 1; index + 1 < layers.size(); ++index) {
            middle.push_back(layers[index].element);
        }
        require(std::ranges::is_sorted(
                    middle, {}, [](SupportElement element) { return static_cast<int>(element); }),
                "storeys, then columns, then shims");
        if (height % 4 == 0) {
            require(count(SupportElement::Shim) == 0, "ramp heights need no shim");
        }
        longest = std::max(longest, layers.size());
    }
    require(longest == 20 && railway::composeSupport(283).size() == 20 &&
                railway::composeSupport(319).size() == 20 &&
                railway::composeSupport(320).size() == 18,
            "longest stacks as documented");
    // Exemples du README.
    using enum SupportElement;
    require(railway::composeSupport(4) == std::vector<SupportLayer>{{Foot, 0}, {Cap, 2}}, "H = 4");
    require(railway::composeSupport(12) ==
                std::vector<SupportLayer>{{Foot, 0}, {Column, 2}, {Column, 6}, {Cap, 10}},
            "H = 12");
    require(railway::composeSupport(45) ==
                std::vector<SupportLayer>{{Foot, 0}, {ColumnStorey, 2}, {Shim, 42}, {Cap, 43}},
            "H = 45");
    const auto storey = railway::composeSupport(40);
    require(storey.size() == 11 && storey[1] == SupportLayer{Column, 2} &&
                storey[9] == SupportLayer{Column, 34} && storey[10] == SupportLayer{Cap, 38},
            "H = 40");
    const auto two = railway::composeSupport(80);
    require(two.size() == 12 && two[1] == SupportLayer{ColumnStorey, 2} &&
                two[2] == SupportLayer{Column, 42} && two[10] == SupportLayer{Column, 74} &&
                two[11] == SupportLayer{Cap, 78},
            "H = 80");
    require(railway::composeSupport(3) ==
                std::vector<SupportLayer>{{Block, 0}, {Block, 1}, {Block, 2}},
            "H = 3");
    require(railway::supportElementName(ColumnStorey) == "column_storey" &&
                railway::supportElementName(Block) == "block",
            "model suffixes");
}

/**
 * @brief Vérifie le placement : un support par raccord en hauteur, ports libres compris,
 *        hauteur propre à chaque port d'une rampe, cap, empreinte et filtre du pont.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSites(const railway::RailCatalog &catalog) {
    // Deux droits raccordés à un étage, le long de -Z : trois supports (deux ports libres et le
    // raccord partagé).
    const std::vector<railway::PlacedRail> high{
        {core::InstanceId{1}, kStraight, pose(0.0, 0.0, 40, 0)},
        {core::InstanceId{2}, kStraight, pose(0.0, -2.0, 40, 0)}};
    const auto sites = railway::computeSupports(catalog, high);
    require(sites.size() == 3, "one support per joint, free ports included");
    for (const auto &site : sites) {
        require(site.height == 40 && (site.heading == 0 || site.heading == 16),
                "height and heading of the joint");
    }
    const auto shared = std::ranges::find_if(sites, [](const railway::SupportSite &site) {
        return std::abs(site.point.z + 2.0) < 1e-9;
    });
    require(shared != sites.end() && shared->ports.size() == 2 && shared->owners.size() == 2,
            "the shared joint has one support carrying both ports");
    // Au sol, aucun support.
    const std::vector<railway::PlacedRail> ground{
        {core::InstanceId{1}, kStraight, pose(0.0, 0.0, 0, 0)}};
    require(railway::computeSupports(catalog, ground).empty(), "no support at ground level");
    // Rampe : chaque raccord a son support à sa propre hauteur (rien au pied, au sol).
    const std::vector<railway::PlacedRail> ramps{
        {core::InstanceId{1}, kRamp, pose(0.0, 0.0, 0, 0)},
        {core::InstanceId{2}, kRamp, pose(0.0, -2.0, 4, 0)}};
    const auto rising = railway::computeSupports(catalog, ramps);
    require(rising.size() == 2 && rising[0].height == 4 && rising[1].height == 8 &&
                std::abs(rising[1].point.z + 4.0) < 1e-9,
            "ramp joints carried at their own height");
    // Empreinte : 1,55 en travers de la voie, 0,30 le long, tournée avec le cap.
    railway::SupportSite east{{3.0, 1.0}, 40, 8, {}, {}, {}};
    const auto corners = railway::supportFootprint(east);
    double minX = 1e9;
    double maxX = -1e9;
    double minZ = 1e9;
    double maxZ = -1e9;
    for (const auto corner : corners) {
        minX = std::min(minX, corner.x);
        maxX = std::max(maxX, corner.x);
        minZ = std::min(minZ, corner.z);
        maxZ = std::max(maxZ, corner.z);
    }
    require(std::abs(maxX - minX - 0.3) < 1e-9 && std::abs(maxZ - minZ - 1.55) < 1e-9 &&
                std::abs((minX + maxX) * 0.5 - 3.0) < 1e-9,
            "footprint across a track heading east");
}

/**
 * @brief Construit trois droits à un étage, de Z = 0 à Z = -6 le long de X = 0.
 * @param none Aucun paramètre.
 * @return Pièces de la voie en hauteur, supports en Z = 0, -2, -4 et -6.
 */
std::vector<railway::PlacedRail> raisedLine() {
    return {{core::InstanceId{1}, kStraight, pose(0.0, 0.0, 40, 0)},
            {core::InstanceId{2}, kStraight, pose(0.0, -2.0, 40, 0)},
            {core::InstanceId{3}, kStraight, pose(0.0, -4.0, 40, 0)}};
}

/**
 * @brief Construit la liste posée d'un ensemble de pièces.
 * @param rails Pièces à poser.
 * @return Liste posée, identifiants attribués dans l'ordre.
 */
railway::PlacedRailList placedList(std::span<const railway::PlacedRail> rails) {
    railway::PlacedRailList list;
    for (const auto &rail : rails) {
        static_cast<void>(requireValue(list.add(rail.type, rail.pose), "add rail"));
    }
    return list;
}

/**
 * @brief Vérifie les refus et acceptations de pose : voie au sol à travers un support ou entre
 *        deux supports, support posé sur une voie au sol.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkPlacement(const railway::RailCatalog &catalog) {
    const auto rails = placedList(raisedLine());
    // Droit au sol en travers (cap 8, de X = -1 à 1) sous le raccord Z = -4 : refusé.
    const auto across =
        railway::preparePlacement(catalog, rails, kStraight, pose(-1.0, -4.0, 0, 8));
    require(!across && across.error() == railway::RailEditError::SupportConflict,
            "ground track through a support is refused");
    const railway::PlacedRail crossing{{}, kStraight, pose(-1.0, -4.0, 0, 8)};
    const auto conflict = railway::findSupportConflict(
        catalog, rails.rails(), std::span<const railway::PlacedRail>(&crossing, 1));
    require(conflict && conflict->height == 40 && std::abs(conflict->point.z + 4.0) < 1e-9,
            "the conflict names the support");
    // Même voie au milieu d'un droit, entre les supports Z = -2 et Z = -4 : acceptée.
    require(
        railway::preparePlacement(catalog, rails, kStraight, pose(-1.0, -3.0, 0, 8)).has_value(),
        "ground track under the deck between two supports is accepted");

    // Sens inverse : une voie au sol existe, la voie en hauteur se prolonge au-dessus d'elle.
    auto withGround = raisedLine();
    withGround.pop_back();
    withGround.push_back({core::InstanceId{9}, kStraight, pose(-1.0, -6.0, 0, 8)});
    const auto below = placedList(withGround);
    const auto network = requireValue(railway::buildRailNetwork(catalog, below), "network");
    const auto ports = railway::findFreePortsAlong(catalog, below, network,
                                                   core::verticalRay({0.0, 0.0, -4.0}), 0.1);
    const auto target = std::ranges::find_if(
        ports, [](const railway::FreePort &port) { return port.geometry.altitude == 40; });
    require(target != ports.end(), "raised free port found");
    require(railway::magnetOptions(catalog, below, network, kStraight, *target).empty(),
            "no extension whose support would stand on the ground track");
    const auto extended =
        railway::preparePlacement(catalog, below, kStraight, pose(0.0, -4.0, 40, 0));
    require(!extended && extended.error() == railway::RailEditError::SupportConflict,
            "a support standing on a lower track is refused");
    // Voie au sol décalée au milieu de la future pièce : le prolongement redevient possible.
    withGround.back().pose = pose(-1.0, -5.0, 0, 8);
    const auto clear = placedList(withGround);
    const auto clearNetwork = requireValue(railway::buildRailNetwork(catalog, clear), "network");
    const auto clearPorts = railway::findFreePortsAlong(catalog, clear, clearNetwork,
                                                        core::verticalRay({0.0, 0.0, -4.0}), 0.1);
    const auto clearTarget = std::ranges::find_if(
        clearPorts, [](const railway::FreePort &port) { return port.geometry.altitude == 40; });
    require(
        clearTarget != clearPorts.end() &&
            !railway::magnetOptions(catalog, clear, clearNetwork, kStraight, *clearTarget).empty(),
        "extension accepted when the ground track passes between supports");
}

/**
 * @brief Vérifie le déplacement et le collage d'un groupe à travers les supports.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkMoveAndPaste(const railway::RailCatalog &catalog) {
    auto pieces = raisedLine();
    pieces.push_back({core::InstanceId{4}, kStraight, pose(-1.0, -3.0, 0, 8)});
    const auto rails = placedList(pieces);
    const auto groundId = rails.rails().back().id;
    const std::vector<core::InstanceId> group{groundId};
    const auto scene =
        requireValue(railway::makeGroupMoveScene(catalog, rails, group), "move scene");
    require(railway::groupPlacementValid(catalog, scene, scene.group), "start pose valid");
    const auto ontoSupport =
        requireValue(railway::transformGroup(scene.group, {0.0, -3.0}, {0.0, -4.0}, 0), "move");
    require(!railway::groupPlacementValid(catalog, scene, ontoSupport),
            "moving the ground track onto a support is refused");
    const auto between =
        requireValue(railway::transformGroup(scene.group, {0.0, -3.0}, {0.0, -5.0}, 0), "move");
    require(railway::groupPlacementValid(catalog, scene, between),
            "moving it between two supports is accepted");

    // Déplacer la voie en hauteur au-dessus de la voie au sol : ses supports la couperaient.
    const std::vector<core::InstanceId> raised{rails.rails()[2].id};
    const auto raisedScene =
        requireValue(railway::makeGroupMoveScene(catalog, rails, raised), "raised scene");
    const auto over = requireValue(
        railway::transformGroup(raisedScene.group, {0.0, -5.0}, {5.0, -2.0}, 0), "raised move");
    require(railway::groupPlacementValid(catalog, raisedScene, over), "free raised move valid");
    // Pivot amené en (1,5 ; -3) : son support d'entrée tombe sur la voie au sol (X de -1 à 1).
    const auto onTrack = requireValue(
        railway::transformGroup(raisedScene.group, {0.0, -5.0}, {1.5, -4.0}, 0), "raised move");
    require(!railway::groupPlacementValid(catalog, raisedScene, onTrack),
            "a moved raised piece whose support stands on a lower track is refused");

    // Collage : le fantôme d'une voie au sol ne peut pas traverser un support.
    const auto line = placedList(raisedLine());
    const std::vector<railway::PlacedRail> ghost{
        {core::InstanceId{1}, kStraight, pose(-1.0, -4.0, 0, 8)}};
    const auto paste =
        requireValue(railway::makeGroupPasteScene(catalog, line, ghost), "paste scene");
    require(!railway::groupPlacementValid(catalog, paste, paste.group),
            "pasting through a support is refused");
    const auto shifted =
        requireValue(railway::transformGroup(paste.group, {0.0, -4.0}, {0.0, -3.0}, 0), "shift");
    require(railway::groupPlacementValid(catalog, paste, shifted),
            "pasting between two supports is accepted");
}

/**
 * @brief Vérifie l'aperçu de l'éditeur : refus doux d'une voie posée à travers un support et
 *        supports recalculés après chaque pose.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkEditor(const railway::RailCatalog &catalog) {
    editor::EditorController editor;
    require(editor.load(catalog, placedList(raisedLine())), "editor load");
    require(editor.supports().size() == 4, "supports computed at load");
    editor.selectPiece(0);
    editor.rotate();
    tinytracks::testing::aimAt(editor, core::Vec3{-1.0, 0.0, -4.0});
    require(editor.preview().has_value() && !editor.previewAllowed(),
            "preview through a support is shown refused");
    require(tinytracks::testing::tapAt(editor, core::Vec3{-1.0, 0.0, -4.0}, false) &&
                editor.rails().size() == 3,
            "refused preview is not placed");
    tinytracks::testing::aimAt(editor, core::Vec3{-1.0, 0.0, -3.0});
    require(editor.preview().has_value() && editor.previewAllowed(),
            "preview between supports is allowed");
    require(tinytracks::testing::tapAt(editor, core::Vec3{-1.0, 0.0, -3.0}, false) &&
                editor.rails().size() == 4,
            "ground track placed under the deck");
    require(editor.supports().size() == 4, "a ground track adds no support");
}

/**
 * @brief Vérifie les circuits de recette : supports attendus et aucun conflit avec la voie au
 *        sol qui passe dessous.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDemoCircuits(const railway::RailCatalog &catalog) {
    const auto storey = requireValue(railway::makeStoreyDemoCircuit(catalog), "storey demo");
    const auto storeySites = railway::computeSupports(catalog, storey.rails());
    require(storeySites.size() == 28, "one support per joint of the raised oval");
    require(!railway::findSupportConflict(catalog, {}, storey.rails()),
            "no storey support on the ground line");
    const auto ramp = requireValue(railway::makeRampDemoCircuit(catalog), "ramp demo");
    const auto rampSites = railway::computeSupports(catalog, ramp.rails());
    // Montée : 4 à 40 plaques (10) ; section haute : X = -2, 0, 2, 4 (4) ; descente : 36 à 4 (9).
    require(rampSites.size() == 23, "supports of the ramp circuit");
    require(std::ranges::count(rampSites, 40, &railway::SupportSite::height) == 5,
            "five supports at storey height");
    require(!railway::findSupportConflict(catalog, {}, ramp.rails()),
            "no ramp support on the ground spur");
}

} // namespace

/**
 * @brief Exécute la recette des supports automatiques.
 * @param argc Nombre d'arguments.
 * @param argv Arguments ; argv[1] est le chemin du catalogue.
 * @return Zéro si les contrôles réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto catalog = railway::parseRailCatalog(readFile(argv[1]));
        checkComposition();
        checkSites(catalog);
        checkPlacement(catalog);
        checkMoveAndPaste(catalog);
        checkEditor(catalog);
        checkDemoCircuits(catalog);
        std::cout << "Supports: composition 0-320, one per joint, bridge filter, placement, move, "
                     "paste, editor preview, demo circuits: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
