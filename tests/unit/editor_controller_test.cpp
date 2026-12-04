/**
 * @file editor_controller_test.cpp
 * @brief Recette sans GPU du contrôleur d'édition : palette, aperçu, pose, sélection, graphe
 *        déplacement de groupes et copier-coller.
 */
#include "core/flat_board.hpp"
#include "editor/editor_controller.hpp"
#include "editor_helpers.hpp"
#include "railway/demo_circuit.hpp"
#include "require_value.hpp"
#include "simulation/train.hpp"
#include "support/catalog_showcase.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

/** @brief Extraction vérifiée des résultats attendus. */
using tinytracks::testing::requireValue;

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
 * @brief Recherche une pièce du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant stable demandé.
 * @return Référence à la pièce trouvée.
 */
const tinytracks::railway::CatalogPiece &piece(const tinytracks::railway::RailCatalog &catalog,
                                               std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    if (found == catalog.pieces.end()) {
        throw std::runtime_error("piece missing");
    }
    return *found;
}

/**
 * @brief Convertit une pose quantifiée en point du sol.
 * @param pose Pose valide d'une instance.
 * @return Point X/Z en unités du monde, à hauteur nulle.
 */
tinytracks::core::Vec3 groundAt(tinytracks::railway::RailPose pose) {
    return {static_cast<double>(pose.x) / tinytracks::railway::kPoseScale, 0.0,
            static_cast<double>(pose.z) / tinytracks::railway::kPoseScale};
}

/**
 * @brief Indique si la sélection contient exactement une pièce donnée.
 * @param editor Éditeur examiné.
 * @param id Identifiant attendu.
 * @return Vrai si la sélection vaut {id}.
 */
bool selectedOnly(const tinytracks::editor::EditorController &editor,
                  tinytracks::core::InstanceId id) {
    return editor.selection().size() == 1 && editor.selection().front() == id;
}

/**
 * @brief Vérifie palette, rotation, aperçu libre ou refusé, pose, sélection et suppression.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkFreeEditing(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    editor::EditorController editor;
    require(editor.load(catalog, {}), "empty circuit load");
    require(editor.rails().empty() && editor.network().edges.empty(), "empty circuit");

    editor.selectPiece(editor::kPalettePieces.size());
    require(!editor.activePiece(), "out-of-range palette index ignored");
    tinytracks::testing::aimAt(editor, core::Vec3{20.0, 0.0, 20.0});
    require(!editor.preview(), "no preview without active piece");

    editor.selectPiece(0);
    editor.rotate();
    require(editor.placementHeading() == 8, "rotation by a quarter turn");
    editor.rotateFine();
    require(editor.placementHeading() == 10, "fine rotation by 22.5 degrees");
    for (int turn = 0; turn < 3; ++turn) {
        editor.rotate();
    }
    require(editor.placementHeading() == 2, "four quarter turns come back around");
    const core::Vec3 free{20.0, 0.0, 20.0};
    tinytracks::testing::aimAt(editor, free);
    const auto preview = requireValue(editor.preview(), "free preview");
    require(editor.previewAllowed() && preview.type.value == editor::kPalettePieces[0] &&
                preview.pose.heading == 2,
            "free preview allowed with rotation");

    tinytracks::testing::aimAt(editor, std::nullopt);
    require(!editor.preview() && !editor.previewAllowed(), "captured pointer clears preview");
    tinytracks::testing::aimAt(editor, core::Vec3{500.0, 0.0, 500.0});
    require(!editor.preview(), "no preview outside the board");

    tinytracks::testing::aimAt(editor, free);
    require(tinytracks::testing::tapAt(editor, free), "placement tap");
    require(editor.rails().size() == 1, "rail placed");
    const auto placed = editor.rails().front();
    require(selectedOnly(editor, placed.id) && editor.activePiece() == 0,
            "placed rail selected, palette kept");

    // Toucher le milieu du rail : l'empreinte s'arrête juste avant les raccords.
    const auto exit = requireValue(
        railway::positionPort(piece(catalog, "rail.straight").ports[1].geometry, placed.pose),
        "placed rail exit");
    auto middle = groundAt(placed.pose);
    middle.x = (middle.x + exit.point.x) / 2;
    middle.z = (middle.z + exit.point.z) / 2;
    // Depuis P4.E1, le pointeur posé sur l'entrée libre aimante l'aperçu sur ce port ; le refus
    // pour chevauchement se vérifie donc au milieu du rail, décalé hors du rayon d'aimantation.
    tinytracks::testing::aimAt(editor, free);
    require(editor.magnetPort().has_value() && editor.previewAllowed(),
            "pointer on the free entry magnetizes");
    const auto side = railway::rotateRailPoint({0.3, 0.0}, placed.pose.heading);
    const core::Vec3 overlapping{middle.x + side.x, 0.0, middle.z + side.z};
    tinytracks::testing::aimAt(editor, overlapping);
    require(editor.preview() && !editor.magnetPort().has_value() && !editor.previewAllowed(),
            "overlap shown as refused preview");
    require(tinytracks::testing::tapAt(editor, overlapping) && editor.rails().size() == 1,
            "refused preview not placed");

    // Reposer la pièce en main garde la sélection, contrairement à l'annulation.
    editor.releasePiece();
    require(!editor.activePiece() && !editor.preview() && selectedOnly(editor, placed.id),
            "releasing the held piece keeps the selection");
    editor.selectPiece(0);
    editor.cancel();
    require(!editor.activePiece() && !editor.preview() && editor.selection().empty(),
            "cancel returns to selection mode");
    require(tinytracks::testing::tapAt(editor, middle) && selectedOnly(editor, placed.id),
            "selection tap finds the rail");
    require(editor.removeSelected() && editor.rails().empty() && editor.selection().empty(),
            "selected rail removed");
    require(editor.removeSelected() && editor.rails().empty(), "removal without selection");

    editor.clear();
    require(editor.rails().empty() && !editor.activePiece() && editor.placementHeading() == 0,
            "clear resets everything");
}

/**
 * @brief Vérifie qu'une pose aimantée est raccordée et que le graphe est reconstruit.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkSnappedEditing(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    auto showcase = requireValue(railway::makeCatalogShowcase(catalog), "showcase");
    const auto last = showcase.rails().back();
    editor::EditorController editor;
    require(editor.load(catalog, std::move(showcase)), "showcase load");
    const auto initialRails = editor.rails().size();
    const auto initialLinks = editor.network().externalCount();
    require(initialRails == 5 && initialLinks == 4, "showcase circuit and links");

    const auto &lastPiece = piece(catalog, last.type.value);
    const auto target =
        requireValue(railway::positionPort(lastPiece.ports[1].geometry, last.pose), "last output");
    const auto exact = requireValue(
        railway::snapRailPose(piece(catalog, "rail.straight").ports[0].geometry, target),
        "exact continuation");
    editor.selectPiece(0);
    for (unsigned turn = 0; turn < 16 && editor.placementHeading() != exact.heading; ++turn) {
        editor.rotateFine();
    }
    require(editor.placementHeading() == exact.heading, "continuation heading reachable");

    auto near = groundAt(exact);
    near.x += 0.2;
    tinytracks::testing::aimAt(editor, near);
    const auto preview = requireValue(editor.preview(), "snapped preview");
    require(editor.previewAllowed() && preview.pose.x == exact.x && preview.pose.z == exact.z,
            "preview snapped to the free port");
    require(tinytracks::testing::tapAt(editor, near), "snapped placement");
    require(editor.rails().size() == initialRails + 1 &&
                editor.network().externalCount() == initialLinks + 1,
            "network rebuilt with the new link");

    require(editor.removeSelected() && editor.rails().size() == initialRails &&
                editor.network().externalCount() == initialLinks,
            "network rebuilt after removal");
}

/**
 * @brief Construit une pose quantifiée à partir de coordonnées du monde.
 * @param x Abscisse du pivot, en unités du monde.
 * @param z Ordonnée Z du pivot, en unités du monde.
 * @param heading Cap en pas de 11,25 degrés.
 * @return Pose valide.
 */
tinytracks::railway::RailPose poseAt(double x, double z, unsigned heading) {
    return requireValue(tinytracks::railway::makeRailPose({x, z}, 0, heading), "pose");
}

/**
 * @brief Calcule le port absolu d'une instance posée.
 * @param catalog Catalogue réel validé.
 * @param rail Instance posée.
 * @param port Identifiant local du port.
 * @return Port absolu dans le monde.
 */
tinytracks::railway::RailPort worldPort(const tinytracks::railway::RailCatalog &catalog,
                                        const tinytracks::railway::PlacedRail &rail,
                                        std::string_view port) {
    const auto &definition = piece(catalog, rail.type.value);
    const auto found =
        std::ranges::find(definition.ports, port, &tinytracks::railway::CatalogPort::id);
    if (found == definition.ports.end()) {
        throw std::runtime_error("port missing");
    }
    return requireValue(tinytracks::railway::positionPort(found->geometry, rail.pose),
                        "world port");
}

/**
 * @brief Calcule la pose attendue d'une pièce raccordée par l'un de ses ports.
 * @param catalog Catalogue réel validé.
 * @param type Type de la pièce à raccorder.
 * @param localPort Port de la pièce aligné sur la cible.
 * @param target Port absolu visé.
 * @return Pose obtenue par snapRailPose.
 */
tinytracks::railway::RailPose expectedSnap(const tinytracks::railway::RailCatalog &catalog,
                                           std::string_view type, std::string_view localPort,
                                           tinytracks::railway::RailPort target) {
    const auto &definition = piece(catalog, type);
    const auto found =
        std::ranges::find(definition.ports, localPort, &tinytracks::railway::CatalogPort::id);
    if (found == definition.ports.end()) {
        throw std::runtime_error("local port missing");
    }
    return requireValue(tinytracks::railway::snapRailPose(found->geometry, target),
                        "expected snap");
}

/**
 * @brief Point du sol situé à une distance donnée d'un port, dans sa direction sortante.
 * @param port Port absolu.
 * @param distance Distance en unités du monde, positive vers l'extérieur de la pièce.
 * @return Point du sol à hauteur nulle.
 */
tinytracks::core::Vec3 beyond(tinytracks::railway::RailPort port, double distance) {
    const auto direction = tinytracks::railway::rotateRailPoint({0.0, -1.0}, port.heading);
    return {port.point.x + direction.x * distance, 0.0, port.point.z + direction.z * distance};
}

/**
 * @brief Amène la rotation libre de l'éditeur sur un cap donné, loin de toute voie.
 * @param editor Éditeur dont une pièce est active.
 * @param heading Cap visé, pair, en pas de 11,25 degrés.
 * @return Aucun (void).
 */
void setFreeHeading(tinytracks::editor::EditorController &editor, unsigned heading) {
    tinytracks::testing::aimAt(editor, tinytracks::core::Vec3{40.0, 0.0, 40.0});
    require(!editor.magnetPort().has_value(), "free preview far from the track");
    for (unsigned turn = 0; turn < 16 && editor.placementHeading() != heading; ++turn) {
        editor.rotateFine();
    }
    require(editor.placementHeading() == heading, "free heading reachable");
}

/**
 * @brief Vérifie qu'un aperçu est aimanté, autorisé et posé exactement à la pose attendue.
 * @param editor Éditeur dont l'aperçu vient d'être recalculé.
 * @param expected Pose attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void requireMagnetPose(const tinytracks::editor::EditorController &editor,
                       tinytracks::railway::RailPose expected, const char *message) {
    const auto &preview = editor.preview();
    require(preview && editor.previewAllowed() && editor.magnetPort().has_value() &&
                preview->pose.x == expected.x && preview->pose.z == expected.z &&
                preview->pose.heading == expected.heading,
            message);
}

/**
 * @brief Vérifie l'aimantation intelligente sur les trois ports d'un aiguillage.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkTurnoutMagnet(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    (void)requireValue(list.add(core::TypeId{"rail.turnout_r40_left"}, poseAt(0.0, 0.0, 0)),
                       "turnout added");
    const auto turnout = list.rails().front();
    const auto diverging = worldPort(catalog, turnout, "diverging");
    const auto straightExit = worldPort(catalog, turnout, "straight");
    const auto entry = worldPort(catalog, turnout, "entry");
    const auto onBranch = expectedSnap(catalog, "rail.straight", "entry", diverging);
    const auto onStraight = expectedSnap(catalog, "rail.straight", "entry", straightExit);
    const auto onEntry = expectedSnap(catalog, "rail.straight", "entry", entry);

    for (const unsigned heading : {0U, 2U, 8U, 10U, 16U, 24U, 30U}) {
        editor::EditorController editor;
        require(editor.load(catalog, list), "turnout load");
        editor.selectPiece(0);
        setFreeHeading(editor, heading);
        tinytracks::testing::aimAt(editor, beyond(diverging, 0.4));
        requireMagnetPose(editor, onBranch, "straight aligned on the diverging branch");
        require(editor.magnetOptions().size() == 1, "folded-back straight excluded");
        tinytracks::testing::aimAt(editor, beyond(straightExit, 0.4));
        requireMagnetPose(editor, onStraight, "straight aligned on the straight exit");
        // Pointeur sur l'aiguillage lui-même : la seule variante part quand même vers l'extérieur.
        tinytracks::testing::aimAt(editor, beyond(entry, -0.3));
        requireMagnetPose(editor, onEntry, "straight aligned on the entry");
        require(editor.magnetOptions().size() == 1, "symmetric straight variants merged");
    }

    editor::EditorController editor;
    require(editor.load(catalog, list), "turnout load");
    editor.selectPiece(0);
    setFreeHeading(editor, 10);
    const auto pointer = beyond(diverging, 0.4);
    tinytracks::testing::aimAt(editor, pointer);
    const auto port = requireValue(editor.magnetPort(), "magnet port exposed");
    require(port.reference.rail == turnout.id && port.reference.port == "diverging",
            "magnet port identified");
    require(std::ranges::any_of(
                editor.nearbyFreePorts(),
                [](const railway::FreePort &free) { return free.reference.port == "straight"; }),
            "other free ports hinted nearby");
    require(tinytracks::testing::tapAt(editor, pointer) && editor.rails().size() == 2 &&
                editor.network().externalCount() == 1,
            "magnet placement creates the link");
    tinytracks::testing::aimAt(editor, pointer);
    require(!editor.magnetPort() || editor.magnetPort()->reference.port != "diverging",
            "linked port no longer attracts");
}

/**
 * @brief Vérifie les deux variantes d'une courbe au bout d'un droit et leur défilement.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkCurveVariants(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    (void)requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(0.0, 0.0, 0)),
                       "straight added");
    const auto exit = worldPort(catalog, list.rails().front(), "exit");
    const auto right = expectedSnap(catalog, "rail.curve_r40", "entry", exit);
    const auto left = expectedSnap(catalog, "rail.curve_r40", "exit", exit);
    editor::EditorController editor;
    require(editor.load(catalog, std::move(list)), "straight load");
    editor.selectPiece(*tinytracks::testing::paletteIndex("rail.curve_r40"));

    // Pointeur à droite du port : la courbe part vers la droite, et inversement.
    tinytracks::testing::aimAt(editor, core::Vec3{exit.point.x + 0.5, 0.0, exit.point.z - 0.6});
    requireMagnetPose(editor, right, "curve leaves towards the pointer (right)");
    require(editor.magnetOptions().size() == 2 && editor.magnetVariant() == 0 &&
                editor.magnetOptions()[0].localPort == "entry" &&
                editor.magnetOptions()[1].localPort == "exit",
            "curve variants in catalogue order");
    tinytracks::testing::aimAt(editor, core::Vec3{exit.point.x - 0.5, 0.0, exit.point.z - 0.6});
    requireMagnetPose(editor, left, "curve leaves towards the pointer (left)");
    require(editor.magnetOptions()[1].center.x < exit.point.x &&
                editor.magnetOptions()[0].center.x > exit.point.x,
            "variant centres on each side");

    // Le défilement est cyclique et la variante choisie survit à un petit mouvement du pointeur.
    const core::Vec3 pointer{exit.point.x + 0.5, 0.0, exit.point.z - 0.6};
    tinytracks::testing::aimAt(editor, pointer);
    requireMagnetPose(editor, right, "default variant");
    const auto heading = editor.placementHeading();
    editor.rotate();
    requireMagnetPose(editor, left, "rotate cycles to the other variant");
    require(editor.placementHeading() == heading, "free rotation untouched while magnetized");
    tinytracks::testing::aimAt(editor, core::Vec3{pointer.x + 0.1, 0.0, pointer.z + 0.05});
    requireMagnetPose(editor, left, "chosen variant kept while the pointer moves");
    editor.rotateFine();
    requireMagnetPose(editor, right, "cycling wraps around");
    editor.rotate();
    requireMagnetPose(editor, left, "cycling is stable");

    // En quittant l'aimantation, la rotation libre reprend et le choix est oublié.
    tinytracks::testing::aimAt(editor, core::Vec3{30.0, 0.0, 30.0});
    require(!editor.magnetPort().has_value() && editor.magnetOptions().empty(),
            "magnet released far away");
    editor.rotate();
    require(editor.placementHeading() == (heading + 8) % railway::kHeadingCount,
            "free rotation resumes");
    tinytracks::testing::aimAt(editor, pointer);
    require(editor.magnetPort().has_value() && editor.magnetVariant() == 0, "choice forgotten");
}

/**
 * @brief Vérifie l'exclusion des variantes qui chevauchent et le retour au comportement libre.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkBlockedMagnet(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    (void)requireValue(list.add(core::TypeId{"rail.turnout_r40_left"}, poseAt(0.0, 0.0, 0)),
                       "turnout added");
    // Droit transversal non raccordé, posé là où se prolongerait la sortie directe.
    (void)requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(-0.7, -5.0, 8)),
                       "blocker added");
    const auto straightExit = worldPort(catalog, list.rails().front(), "straight");
    editor::EditorController editor;
    require(editor.load(catalog, list), "blocked load");
    require(editor.network().externalCount() == 0, "blocker not linked");
    editor.selectPiece(0);
    const core::Vec3 pointer{straightExit.point.x, 0.0, straightExit.point.z - 0.2};
    const auto free = requireValue(railway::makeRailPose({pointer.x, pointer.z}, 0, 0), "free");
    tinytracks::testing::aimAt(editor, pointer);
    const auto &preview = editor.preview();
    require(preview && !editor.magnetPort().has_value() && !editor.previewAllowed() &&
                preview->pose.x == free.x && preview->pose.z == free.z,
            "no valid variant: free behaviour and refused preview");
    require(editor.magnetOptions().empty() && !editor.magnetPort(), "no magnet exposed");
}

/**
 * @brief Vérifie qu'un port déjà raccordé n'attire rien et n'est jamais signalé.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkLinkedPortIgnored(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    (void)requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(0.0, 0.0, 0)), "first");
    const auto exit = worldPort(catalog, list.rails().front(), "exit");
    (void)requireValue(list.add(core::TypeId{"rail.straight"},
                                expectedSnap(catalog, "rail.straight", "entry", exit)),
                       "second");
    editor::EditorController editor;
    require(editor.load(catalog, list) && editor.network().externalCount() == 1, "linked pair");
    editor.selectPiece(0);
    tinytracks::testing::aimAt(editor, core::Vec3{exit.point.x + 0.1, 0.0, exit.point.z - 0.1});
    require(!editor.magnetPort().has_value(), "linked junction does not attract");
    const auto linkedHinted = [&exit](const railway::FreePort &free) {
        return std::hypot(free.geometry.point.x - exit.point.x,
                          free.geometry.point.z - exit.point.z) < 0.01;
    };
    require(!editor.nearbyFreePorts().empty() &&
                std::ranges::none_of(editor.nearbyFreePorts(), linkedHinted),
            "linked ports never hinted");
    editor.cancel();
    require(editor.nearbyFreePorts().empty() && !editor.magnetPort().has_value(),
            "cancel clears hints");
}

/**
 * @brief Calcule le centre de l'empreinte d'une instance posée.
 * @param catalog Catalogue réel validé.
 * @param rail Instance posée.
 * @return Centre X/Z en unités du monde.
 */
tinytracks::railway::RailPoint centerOf(const tinytracks::railway::RailCatalog &catalog,
                                        const tinytracks::railway::PlacedRail &rail) {
    return tinytracks::railway::footprintCenter(piece(catalog, rail.type.value), rail.pose);
}

/**
 * @brief Convertit un point X/Z en point du sol.
 * @param point Point en unités du monde.
 * @return Point du sol à hauteur nulle.
 */
tinytracks::core::Vec3 ground(tinytracks::railway::RailPoint point) {
    return {point.x, 0.0, point.z};
}

/**
 * @brief Recherche une instance de l'éditeur par identifiant.
 * @param editor Éditeur examiné.
 * @param id Identifiant attendu.
 * @return Copie de l'instance.
 */
tinytracks::railway::PlacedRail railOf(const tinytracks::editor::EditorController &editor,
                                       tinytracks::core::InstanceId id) {
    const auto *found = editor.railList().find(id);
    if (found == nullptr) {
        throw std::runtime_error("rail missing");
    }
    return *found;
}

/**
 * @brief Indique si deux poses sont identiques.
 * @param first Première pose.
 * @param second Seconde pose.
 * @return Vrai si tous les champs sont égaux.
 */
bool samePose(tinytracks::railway::RailPose first, tinytracks::railway::RailPose second) {
    return first.x == second.x && first.z == second.z && first.altitude == second.altitude &&
           first.heading == second.heading;
}

/**
 * @brief Vérifie la sélection simple, Maj+clic, la sélection par liste et le vidage.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkMultiSelection(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    const auto a = requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(0.0, 0.0, 0)), "a");
    const auto b = requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(10.0, 0.0, 0)), "b");
    const auto c = requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(20.0, 0.0, 0)), "c");
    editor::EditorController editor;
    require(editor.load(catalog, list), "selection load");
    const auto at = [&editor, &catalog](core::InstanceId id) {
        return ground(centerOf(catalog, railOf(editor, id)));
    };
    const core::Vec3 empty{5.0, 0.0, 5.0};

    require(tinytracks::testing::tapAt(editor, at(a)) && selectedOnly(editor, a),
            "simple click selects one piece");
    require(tinytracks::testing::tapAt(editor, at(b)) && selectedOnly(editor, b),
            "simple click replaces the selection");
    require(tinytracks::testing::tapAt(editor, at(a), true) && editor.selection().size() == 2 &&
                tinytracks::testing::isSelected(editor, a) &&
                tinytracks::testing::isSelected(editor, b),
            "shift click adds");
    require(tinytracks::testing::tapAt(editor, at(b), true) && selectedOnly(editor, a),
            "shift click removes");
    require(tinytracks::testing::tapAt(editor, empty, true) && selectedOnly(editor, a),
            "shift click on empty ground");
    const std::array<core::InstanceId, 4> boxed{c, b, c, core::InstanceId{999}};
    editor.selectRails(boxed, true);
    require(editor.selection().size() == 3 && editor.selection()[0] == a &&
                editor.selection()[1] == c && editor.selection()[2] == b,
            "additive list selection, ordered, without duplicates or unknown ids");
    const std::array<core::InstanceId, 1> only{c};
    editor.selectRails(only, false);
    require(selectedOnly(editor, c), "list selection replaces");
    require(tinytracks::testing::tapAt(editor, empty) && editor.selection().empty(),
            "click on empty ground clears");
    editor.selectRails(boxed, false);
    editor.selectRails({}, false);
    require(editor.selection().empty(), "clear selection");
}

/**
 * @brief Vérifie la suppression de plusieurs pièces et la reconstruction du graphe.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkMultiRemoval(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    auto circuit = requireValue(railway::makeDemoCircuit(catalog), "demo circuit");
    editor::EditorController editor;
    require(editor.load(catalog, std::move(circuit)), "demo load");
    const auto initial = editor.rails().size();
    const auto links = editor.network().externalCount();
    const std::array<core::InstanceId, 3> doomed{editor.rails()[3].id, editor.rails()[4].id,
                                                 editor.rails()[20].id};
    editor.selectRails(doomed, false);
    require(editor.removeSelected(), "multiple removal");
    require(editor.rails().size() == initial - 3 && editor.selection().empty(),
            "three rails removed, selection emptied");
    const auto rebuilt =
        requireValue(railway::buildRailNetwork(catalog, editor.railList()), "rebuilt network");
    require(editor.network().externalCount() == rebuilt.externalCount() &&
                editor.network().externalCount() < links,
            "network rebuilt after multiple removal");
    for (const auto id : doomed) {
        require(editor.railList().find(id) == nullptr, "removed rail gone");
    }
}

/**
 * @brief Vérifie le déplacement libre d'une pièce isolée : nouvelle pose, même identifiant.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkFreeMove(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    const auto id =
        requireValue(list.add(core::TypeId{"rail.curve_r40"}, poseAt(0.0, 0.0, 4)), "curve added");
    editor::EditorController editor;
    require(editor.load(catalog, list), "free move load");
    const auto before = railOf(editor, id);
    const auto grab = centerOf(catalog, before);
    const auto none = tinytracks::testing::liftAt(editor, {30.0, 30.0}, {});
    require(!none && none.error().reason == editor::MoveError::NoRail && !editor.moving(),
            "grabbing empty ground refused");
    require(tinytracks::testing::liftAt(editor, grab, {}).has_value() && editor.moving() &&
                selectedOnly(editor, id),
            "grabbed piece becomes the selection and is lifted");
    require(editor.moveAllowed() && samePose(editor.moveGroup().front().pose, before.pose),
            "lifted piece starts at its origin");
    tinytracks::testing::dragTo(editor, {grab.x + 5.0, grab.z + 3.0});
    const auto expected = poseAt(5.0, 3.0, 4);
    require(editor.moveAllowed() && !editor.moveSnap() &&
                samePose(editor.moveGroup().front().pose, expected) &&
                samePose(railOf(editor, id).pose, before.pose),
            "group follows the pointer without touching the list");
    require(editor.commitMove({}) == editor::MoveOutcome::Placed && !editor.moving(),
            "free move placed");
    require(editor.rails().size() == 1 && editor.rails().front().id == id &&
                samePose(editor.rails().front().pose, expected) && selectedOnly(editor, id),
            "same identifier at the new pose, still selected");

    // Le clic sur une pièce pendant que la palette est active pose au lieu de saisir.
    editor.selectPiece(0);
    const auto placing =
        tinytracks::testing::liftAt(editor, centerOf(catalog, railOf(editor, id)), {});
    require(!placing && placing.error().reason == editor::MoveError::PlacementMode,
            "no lift with a piece in hand");
}

/**
 * @brief Vérifie qu'un groupe de deux pièces raccordées reste raccordé et s'aimante sur un port
 *        libre du circuit, et que la pose crée le raccord externe.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkGroupMagnet(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    const auto anchor =
        requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(0.0, 0.0, 0)), "anchor");
    const auto first =
        requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(10.0, 0.0, 0)), "first");
    const auto second =
        requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(10.0, -2.0, 0)), "second");
    editor::EditorController editor;
    require(editor.load(catalog, list) && editor.network().externalCount() == 1,
            "group pieces linked together, anchor alone");
    const std::array<core::InstanceId, 2> group{first, second};
    editor.selectRails(group, false);
    const auto target = worldPort(catalog, railOf(editor, anchor), "exit");
    const auto entry = worldPort(catalog, railOf(editor, first), "entry");
    const auto grab = centerOf(catalog, railOf(editor, first));
    require(tinytracks::testing::liftAt(editor, grab, {}).has_value() &&
                editor.selection().size() == 2 && editor.moveGroup().size() == 2,
            "selected group lifted from one of its pieces");
    // Le port d'entrée du groupe est amené à 0,36 unité de la sortie libre de l'ancre.
    const railway::RailPoint pointer{grab.x + target.point.x - entry.point.x + 0.3,
                                     grab.z + target.point.z - entry.point.z + 0.2};
    tinytracks::testing::dragTo(editor, pointer);
    const auto snap = requireValue(editor.moveSnap(), "group magnetized");
    require(snap.groupPort.rail == first && snap.groupPort.port == "entry" &&
                snap.target.reference.rail == anchor && snap.target.reference.port == "exit",
            "closest free pair chosen");
    require(std::ranges::any_of(editor.nearbyFreePorts(),
                                [anchor](const railway::FreePort &port) {
                                    return port.reference.rail == anchor &&
                                           port.reference.port == "exit";
                                }),
            "free port of the circuit hinted");
    const auto expectedFirst = expectedSnap(catalog, "rail.straight", "entry", target);
    const auto moved = editor.moveGroup();
    require(editor.moveAllowed() && samePose(moved[0].pose, expectedFirst),
            "grabbed piece snapped exactly on the free port");
    const auto firstExit = requireValue(
        railway::positionPort(piece(catalog, "rail.straight").ports[1].geometry, moved[0].pose),
        "moved exit");
    const auto secondEntry = requireValue(
        railway::positionPort(piece(catalog, "rail.straight").ports[0].geometry, moved[1].pose),
        "moved entry");
    require(railway::portsMeet(firstExit, secondEntry), "group stays linked internally");
    require(editor.commitMove({}) == editor::MoveOutcome::Placed, "group placed");
    require(editor.rails().size() == 3 && editor.network().externalCount() == 2 &&
                samePose(railOf(editor, first).pose, expectedFirst),
            "placing the group creates the external link, identifiers kept");

    // Quart de tour pendant le glissement : le groupe tourne autour du point saisi.
    const auto lone = poseAt(30.0, 30.0, 0);
    railway::PlacedRailList single;
    const auto id = requireValue(single.add(core::TypeId{"rail.straight"}, lone), "lone");
    editor::EditorController turning;
    require(turning.load(catalog, single), "rotation load");
    const auto center = centerOf(catalog, railOf(turning, id));
    require(tinytracks::testing::liftAt(turning, center, {}).has_value(), "lone piece lifted");
    turning.rotateMove(false);
    require(turning.moveRotation() == 8 && turning.moveGroup().front().pose.heading == 8,
            "quarter turn while dragging");
    const auto turned = centerOf(catalog, turning.moveGroup().front());
    require(std::hypot(turned.x - center.x, turned.z - center.z) < 1e-5,
            "rotation around the grabbed point");
    turning.rotateMove(true);
    require(turning.moveGroup().front().pose.heading == 10, "fine rotation while dragging");
    require(turning.commitMove({}) == editor::MoveOutcome::Placed &&
                railOf(turning, id).pose.heading == 10,
            "rotated piece placed");
}

/**
 * @brief Vérifie le retour à l'origine après un relâchement invalide (chevauchement, hors
 *        plateau) et l'annulation.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkInvalidRelease(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    const auto fixed =
        requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(0.0, 0.0, 0)), "fixed");
    const auto mobile =
        requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(10.0, -1.0, 8)), "mobile");
    editor::EditorController editor;
    require(editor.load(catalog, list), "invalid release load");
    const auto snapshot = [&editor] {
        return std::vector<railway::PlacedRail>(editor.rails().begin(), editor.rails().end());
    };
    const auto before = snapshot();
    const auto unchanged = [&editor, &before] {
        if (editor.rails().size() != before.size()) {
            return false;
        }
        for (std::size_t index = 0; index < before.size(); ++index) {
            if (editor.rails()[index].id != before[index].id ||
                !samePose(editor.rails()[index].pose, before[index].pose)) {
                return false;
            }
        }
        return true;
    };
    const auto grab = centerOf(catalog, railOf(editor, mobile));
    const auto middle = centerOf(catalog, railOf(editor, fixed));

    // Rail transversal lâché en travers du milieu du rail fixe : ports trop loin pour s'aimanter.
    require(tinytracks::testing::liftAt(editor, grab, {}).has_value(), "mobile lifted");
    tinytracks::testing::dragTo(editor, middle);
    require(!editor.moveAllowed() && !editor.moveSnap(), "overlap refused while dragging");
    require(editor.commitMove({}) == editor::MoveOutcome::Returned && !editor.moving() &&
                unchanged(),
            "overlapping release returns to the origin");

    require(tinytracks::testing::liftAt(editor, grab, {}).has_value(), "mobile lifted again");
    tinytracks::testing::dragTo(editor, {core::FlatBoard::kHalfExtent + 6.0, 0.0});
    require(!editor.moveAllowed(), "outside the board refused while dragging");
    require(editor.commitMove({}) == editor::MoveOutcome::Returned && unchanged(),
            "release outside the board returns to the origin");

    require(tinytracks::testing::liftAt(editor, grab, {}).has_value(),
            "mobile lifted a third time");
    tinytracks::testing::dragTo(editor, {grab.x + 4.0, grab.z + 4.0});
    require(editor.moveAllowed(), "free spot allowed");
    editor.cancelMove();
    require(!editor.moving() && unchanged() && editor.nearbyFreePorts().empty(),
            "cancel leaves the circuit untouched");
    require(editor.commitMove({}) == editor::MoveOutcome::Returned && unchanged(),
            "commit without a move does nothing");
}

/**
 * @brief Vérifie qu'une pièce qui porte la locomotive ne peut pas être soulevée.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkTrainLock(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    auto circuit = requireValue(railway::makeDemoCircuit(catalog), "demo circuit");
    editor::EditorController editor;
    require(editor.load(catalog, std::move(circuit)), "demo load");
    const auto firstRail = editor.rails().front().id;
    const auto train = requireValue(
        simulation::Train::placeOnRail(firstRail, catalog, editor.railList(), editor.network()),
        "train placed");
    const auto locked = train.occupiedRails(catalog, editor.railList(), editor.network());
    require(locked.size() >= 2 && std::ranges::find(locked, firstRail) != locked.end() &&
                std::ranges::find(locked, train.cursor().rail) != locked.end(),
            "rails under the locomotive enumerated");
    const auto before = editor.rails().size();
    const auto carried = railOf(editor, locked.back());
    const auto refused = tinytracks::testing::liftAt(editor, centerOf(catalog, carried), locked);
    require(!refused && refused.error().reason == editor::MoveError::CarriesTrain &&
                refused.error().blocking.size() == 1 &&
                refused.error().blocking.front() == carried.id && !editor.moving(),
            "lifting a piece under the locomotive refused");
    require(editor.rails().size() == before &&
                samePose(railOf(editor, carried.id).pose, carried.pose),
            "refused lift leaves the circuit unchanged");

    // Une sélection qui contient une pièce portant la locomotive est refusée en bloc.
    const auto freeRail = std::ranges::find_if(editor.rails(), [&locked](const auto &rail) {
        return std::ranges::find(locked, rail.id) == locked.end();
    });
    require(freeRail != editor.rails().end(), "a rail away from the locomotive");
    const auto freeId = freeRail->id;
    const std::array<core::InstanceId, 2> mixed{freeId, carried.id};
    editor.selectRails(mixed, false);
    const auto mixedRefusal =
        tinytracks::testing::liftAt(editor, centerOf(catalog, railOf(editor, freeId)), locked);
    require(!mixedRefusal && mixedRefusal.error().blocking.size() == 1 && !editor.moving(),
            "group carrying the locomotive refused");

    // Une pièce libre se soulève ; si la locomotive l'atteint avant le relâchement, elle revient.
    editor.selectRails({}, false);
    require(tinytracks::testing::liftAt(editor, centerOf(catalog, railOf(editor, freeId)), locked)
                .has_value(),
            "free rail lifted");
    const std::array<core::InstanceId, 1> reached{freeId};
    require(editor.commitMove(reached) == editor::MoveOutcome::Returned &&
                editor.rails().size() == before,
            "release refused once the locomotive stands on the piece");

    // La suppression reste possible : la session repose alors la locomotive ailleurs.
    const std::array<core::InstanceId, 1> doomed{carried.id};
    editor.selectRails(doomed, false);
    require(editor.removeSelected() && editor.rails().size() == before - 1,
            "piece under the locomotive can still be removed");
}

/**
 * @brief Construit deux droits raccordés (A puis B dans son prolongement) et une ancre isolée.
 * @param catalog Catalogue réel validé.
 * @param anchorX Abscisse du pivot de l'ancre, en unités du monde.
 * @param anchorZ Ordonnée Z du pivot de l'ancre, en unités du monde.
 * @return Liste contenant A, B puis l'ancre, dans cet ordre.
 */
tinytracks::railway::PlacedRailList pairAndAnchor(const tinytracks::railway::RailCatalog &catalog,
                                                  double anchorX, double anchorZ) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    (void)requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(0.0, 0.0, 0)), "a");
    const auto exit = worldPort(catalog, list.rails().front(), "exit");
    (void)requireValue(list.add(core::TypeId{"rail.curve_r40"},
                                expectedSnap(catalog, "rail.curve_r40", "entry", exit)),
                       "b");
    (void)requireValue(list.add(core::TypeId{"rail.straight"}, poseAt(anchorX, anchorZ, 8)),
                       "anchor");
    return list;
}

/**
 * @brief Indique si deux groupes ont les mêmes types et les mêmes poses relatives.
 * @param first Premier groupe, dans un ordre stable.
 * @param second Second groupe, aligné sur le premier.
 * @return Vrai si les écarts de pivot au premier élément et les caps sont identiques.
 */
bool sameShape(std::span<const tinytracks::railway::PlacedRail> first,
               std::span<const tinytracks::railway::PlacedRail> second) {
    if (first.size() != second.size() || first.empty()) {
        return false;
    }
    for (std::size_t index = 0; index < first.size(); ++index) {
        const auto &left = first[index];
        const auto &right = second[index];
        if (left.type.value != right.type.value || left.pose.heading != right.pose.heading ||
            left.pose.altitude != right.pose.altitude ||
            left.pose.x - first.front().pose.x != right.pose.x - second.front().pose.x ||
            left.pose.z - first.front().pose.z != right.pose.z - second.front().pose.z) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Copie les instances désignées depuis l'éditeur, dans l'ordre donné.
 * @param editor Éditeur examiné.
 * @param ids Identifiants des instances.
 * @return Copies des instances.
 */
std::vector<tinytracks::railway::PlacedRail>
railsOf(const tinytracks::editor::EditorController &editor,
        std::span<const tinytracks::core::InstanceId> ids) {
    std::vector<tinytracks::railway::PlacedRail> result;
    for (const auto id : ids) {
        result.push_back(railOf(editor, id));
    }
    return result;
}

/**
 * @brief Vérifie la copie, le collage libre répété, la sélection des copies et la rotation du
 *        fantôme.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkCopyPaste(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    editor::EditorController editor;
    require(editor.load(catalog, pairAndAnchor(catalog, 40.0, 40.0)), "copy load");
    const auto a = editor.rails()[0].id;
    const auto b = editor.rails()[1].id;
    const auto links = editor.network().externalCount();
    require(links == 1, "pair linked, anchor alone");

    require(!editor.copySelection() && editor.clipboard().empty(),
            "empty selection copies nothing");
    require(!editor.beginPaste({30.0, 30.0}) && !editor.pasting(),
            "empty clipboard pastes nothing");
    const std::array<core::InstanceId, 2> pair{b, a};
    editor.selectRails(pair, false);
    require(editor.copySelection() && editor.clipboard().size() == 2, "selection copied");
    const auto originals = railsOf(editor, std::array<core::InstanceId, 2>{a, b});
    require(editor.clipboard()[0].id.value == 1 && editor.clipboard()[1].id.value == 2 &&
                sameShape(editor.clipboard(), originals),
            "clipboard keeps list order, types and relative poses");
    // Le centre du groupe copié est à l'origine : la moyenne des centres d'empreinte y tombe.
    railway::RailPoint sum;
    for (const auto &rail : editor.clipboard()) {
        const auto center = centerOf(catalog, rail);
        sum.x += center.x;
        sum.z += center.z;
    }
    require(std::hypot(sum.x, sum.z) < 1e-5, "relative poses centred on the group");

    const auto heading = editor.placementHeading();
    editor.selectPiece(3);
    require(editor.beginPaste({30.0, 30.0}) && editor.pasting() && !editor.moving() &&
                !editor.activePiece() && !editor.preview(),
            "paste takes the ghost in hand and releases the palette piece");
    require(editor.moveAllowed() && editor.moveGroup().size() == 2 &&
                sameShape(editor.moveGroup(), originals) && editor.rails().size() == 3,
            "ghost follows the pointer, list untouched");
    const auto ghost = centerOf(catalog, editor.moveGroup()[0]);
    const auto model = centerOf(catalog, editor.clipboard()[0]);
    require(std::abs(ghost.x - model.x - 30.0) < 1e-5 && std::abs(ghost.z - model.z - 30.0) < 1e-5,
            "group centre placed under the pointer");

    require(editor.commitPaste(), "first copy placed");
    require(editor.rails().size() == 5 && editor.selection().size() == 2 && editor.pasting(),
            "copy selected, ghost kept in hand");
    const std::vector<core::InstanceId> firstCopy(editor.selection().begin(),
                                                  editor.selection().end());
    for (const auto id : firstCopy) {
        require(id != a && id != b && id != editor.rails()[2].id, "copies get new identifiers");
    }
    require(sameShape(railsOf(editor, firstCopy), originals) &&
                editor.network().externalCount() == links + 1,
            "same types and relative poses, internal link rebuilt");

    tinytracks::testing::dragTo(editor, {30.0, 15.0});
    require(editor.moveAllowed() && editor.commitPaste() && editor.rails().size() == 7,
            "repeated paste, like a stamp");
    require(std::ranges::none_of(editor.selection(),
                                 [&firstCopy](core::InstanceId id) {
                                     return std::ranges::find(firstCopy, id) != firstCopy.end();
                                 }) &&
                editor.network().externalCount() == links + 2,
            "second copy selected with its own identifiers");

    // Quart de tour du fantôme autour de son centre, puis rotation fine.
    tinytracks::testing::dragTo(editor, {-30.0, 30.0});
    const auto before = editor.moveGroup()[0].pose.heading;
    editor.rotateMove(false);
    require(editor.moveRotation() == 8 &&
                editor.moveGroup()[0].pose.heading == (before + 8) % railway::kHeadingCount,
            "quarter turn of the ghost");
    editor.rotateMove(true);
    require(editor.moveGroup()[0].pose.heading == (before + 10) % railway::kHeadingCount,
            "fine rotation of the ghost");
    require(editor.commitPaste() && editor.rails().size() == 9 &&
                railOf(editor, editor.selection().front()).pose.heading ==
                    (before + 10) % railway::kHeadingCount,
            "rotated copy placed");
    require(editor.placementHeading() == heading, "palette rotation untouched by the ghost");
}

/**
 * @brief Vérifie l'aimantation du fantôme sur un port libre du circuit et le raccord créé.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkPasteMagnet(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    editor::EditorController editor;
    require(editor.load(catalog, pairAndAnchor(catalog, 20.0, 20.0)), "magnet load");
    const auto a = editor.rails()[0];
    const auto anchor = editor.rails()[2];
    const std::array<core::InstanceId, 1> only{a.id};
    editor.selectRails(only, false);
    require(editor.copySelection(), "single straight copied");
    // Le droit copié est centré sur l'origine : son entrée est amenée près de la sortie de l'ancre.
    const auto target = worldPort(catalog, anchor, "exit");
    const auto modelEntry = worldPort(catalog, editor.clipboard().front(), "entry");
    const railway::RailPoint pointer{target.point.x - modelEntry.point.x + 0.3,
                                     target.point.z - modelEntry.point.z + 0.2};
    require(editor.beginPaste(pointer), "paste near the anchor");
    const auto snap = requireValue(editor.moveSnap(), "ghost magnetized");
    require(snap.target.reference.rail == anchor.id && snap.target.reference.port == "exit" &&
                editor.moveAllowed(),
            "ghost aimed at the free port of the anchor");
    require(std::ranges::any_of(editor.nearbyFreePorts(),
                                [&anchor](const railway::FreePort &port) {
                                    return port.reference.rail == anchor.id;
                                }),
            "free port hinted while pasting");
    const auto links = editor.network().externalCount();
    require(editor.commitPaste() && editor.network().externalCount() == links + 1,
            "magnetized paste creates the link");
    const auto placed = railOf(editor, editor.selection().front());
    require(railway::portsMeet(worldPort(catalog, placed, snap.groupPort.port), target),
            "copy placed exactly on the free port");
}

/**
 * @brief Vérifie que les collages invalides ne posent rien : chevauchement, hors plateau,
 *        capacité de la liste.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkPasteRefusals(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    editor::EditorController editor;
    require(editor.load(catalog, pairAndAnchor(catalog, 40.0, 40.0)), "refusal load");
    const auto a = editor.rails()[0];
    const std::array<core::InstanceId, 1> only{a.id};
    editor.selectRails(only, false);
    require(editor.copySelection() && editor.beginPaste({30.0, 30.0}), "paste started");
    const auto count = editor.rails().size();
    // Droit tourné d'un quart de tour, centré sur le droit A : ses ports sont trop loin de ceux
    // de A pour s'aimanter, et il le croise.
    editor.rotateMove(false);
    tinytracks::testing::dragTo(editor, centerOf(catalog, a));
    require(!editor.moveAllowed() && !editor.moveSnap(), "overlapping ghost refused");
    require(!editor.commitPaste() && editor.rails().size() == count && editor.pasting() &&
                editor.selection().size() == 1 && editor.selection().front() == a.id,
            "overlapping paste places nothing and keeps the ghost");
    tinytracks::testing::dragTo(editor, {core::FlatBoard::kHalfExtent + 6.0, 0.0});
    require(!editor.moveAllowed() && !editor.commitPaste() && editor.rails().size() == count,
            "paste outside the board refused");

    // Liste presque pleine : un collage de deux pièces dépasserait la capacité.
    railway::PlacedRailList crowded;
    for (std::size_t index = 0; index + 1 < railway::PlacedRailList::kCapacity; ++index) {
        (void)requireValue(crowded.add(core::TypeId{"rail.straight"},
                                       poseAt(-25.0 + 0.02 * static_cast<double>(index), 0.0, 0)),
                           "crowded rail");
    }
    editor::EditorController full;
    require(full.load(catalog, std::move(crowded)), "crowded load");
    const std::array<core::InstanceId, 2> two{full.rails()[0].id, full.rails()[1].id};
    full.selectRails(two, false);
    require(full.copySelection() && full.beginPaste({30.0, 30.0}) && full.moveAllowed(),
            "free spot for the ghost");
    require(!full.commitPaste() && full.rails().size() == railway::PlacedRailList::kCapacity - 1 &&
                full.pasting(),
            "paste beyond capacity places nothing");
}

/**
 * @brief Vérifie l'exclusivité de la palette, du déplacement et du collage, et l'abandon du
 *        fantôme.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkPasteExclusivity(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    editor::EditorController editor;
    require(editor.load(catalog, pairAndAnchor(catalog, 40.0, 40.0)), "exclusivity load");
    const auto a = editor.rails()[0];
    const std::array<core::InstanceId, 1> only{a.id};
    editor.selectRails(only, false);
    require(editor.copySelection() && editor.beginPaste({30.0, 30.0}), "paste started");
    require(editor.commitMove({}) == editor::MoveOutcome::Returned && editor.pasting() &&
                editor.rails().size() == 3,
            "commitMove does not place a paste");
    editor.selectPiece(0);
    require(!editor.pasting() && editor.activePiece() == 0 && editor.moveGroup().empty(),
            "choosing a palette piece drops the ghost");
    require(editor.beginPaste({30.0, 30.0}) && editor.pasting() && !editor.activePiece(),
            "pasting releases the palette piece");
    require(tinytracks::testing::liftAt(editor, centerOf(catalog, a), {}).has_value() &&
                editor.moving() && !editor.pasting(),
            "lifting a piece drops the ghost");
    require(editor.beginPaste({30.0, 30.0}) && editor.pasting() && !editor.moving() &&
                editor.rails().size() == 3 && samePose(railOf(editor, a.id).pose, a.pose),
            "pasting abandons the move, circuit untouched");
    editor.selectRails(only, false);
    editor.cancelPaste();
    require(!editor.pasting() && editor.moveGroup().empty() && editor.nearbyFreePorts().empty() &&
                selectedOnly(editor, a.id) && editor.rails().size() == 3 &&
                editor.clipboard().size() == 1,
            "cancelling the paste keeps selection, circuit and clipboard");
    require(editor.beginPaste({30.0, 30.0}), "paste again");
    editor.cancel();
    require(!editor.pasting() && editor.selection().empty() && editor.clipboard().size() == 1,
            "escape-like cancel drops the ghost");
}

/**
 * @brief Vérifie l'historique (P7.B) : pose, suppression, déplacement, collage et remplacement
 *        annulés puis rétablis à l'identique, pièce en main conservée, rétablissement oublié
 *        après une nouvelle modification, identifiants jamais réattribués, limite de taille.
 * @param catalog Catalogue réel validé.
 * @return Aucun (void).
 */
void checkHistory(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    editor::EditorController editor;
    require(editor.load(catalog, {}), "history load");
    require(!editor.canUndo() && !editor.canRedo() && editor.undo() == editor::HistoryStep::None &&
                editor.redo() == editor::HistoryStep::None,
            "empty history");
    const auto place = [&editor](double x, double z) {
        const core::Vec3 point{x, 0.0, z};
        tinytracks::testing::aimAt(editor, point);
        require(editor.previewAllowed() && tinytracks::testing::tapAt(editor, point),
                "history placement");
    };
    editor.selectPiece(0);
    place(20.0, 20.0);
    place(26.0, 20.0);
    const auto first = editor.rails()[0];
    const auto second = editor.rails()[1];
    require(editor.canUndo() && !editor.canRedo(), "two placements recorded");

    // Annuler retire la dernière pose ; la pièce en main reste en main.
    require(editor.undo() == editor::HistoryStep::Edit && editor.rails().size() == 1 &&
                editor.rails()[0].id == first.id && editor.activePiece() == 0 &&
                editor.selection().empty() && editor.canRedo(),
            "undo removes the last placement, piece kept in hand");
    require(editor.redo() == editor::HistoryStep::Edit && editor.rails().size() == 2 &&
                editor.rails()[1].id == second.id && samePose(editor.rails()[1].pose, second.pose),
            "redo restores the same rail and identifier");

    // Une nouvelle modification après une annulation oublie le rétablissement, et ne réutilise
    // pas l'identifiant retiré.
    require(editor.undo() == editor::HistoryStep::Edit, "undo again");
    place(32.0, 20.0);
    require(!editor.canRedo() && editor.rails().size() == 2 &&
                editor.rails()[1].id.value > second.id.value,
            "new edit drops redo, identifiers never reused");

    // Suppression annulée.
    editor.cancel();
    editor.selectRails(std::array{first.id}, false);
    require(editor.removeSelected() && editor.rails().size() == 1, "removal");
    require(editor.undo() == editor::HistoryStep::Edit && editor.rails().size() == 2 &&
                editor.rails()[0].id == first.id,
            "undo restores the removed rail at its place in the list");

    // Déplacement annulé : la pièce revient à sa pose d'origine.
    const auto grab = centerOf(catalog, railOf(editor, first.id));
    require(tinytracks::testing::liftAt(editor, grab, {}).has_value(), "lift for history");
    tinytracks::testing::dragTo(editor, {grab.x + 4.0, grab.z + 6.0});
    require(editor.commitMove({}) == editor::MoveOutcome::Placed &&
                !samePose(railOf(editor, first.id).pose, first.pose),
            "rail moved");
    require(editor.undo() == editor::HistoryStep::Edit &&
                samePose(railOf(editor, first.id).pose, first.pose),
            "undo puts the moved rail back");
    require(editor.redo() == editor::HistoryStep::Edit &&
                !samePose(railOf(editor, first.id).pose, first.pose),
            "redo moves it again");

    // Collage annulé ; le fantôme en main est abandonné par l'annulation.
    editor.selectRails(std::array{first.id}, false);
    require(editor.copySelection() && editor.beginPaste({-30.0, -30.0}) && editor.commitPaste() &&
                editor.rails().size() == 3,
            "paste placed");
    require(editor.undo() == editor::HistoryStep::Edit && editor.rails().size() == 2 &&
                !editor.pasting(),
            "undo removes the pasted copy and drops the ghost");

    // Remplacement du circuit entier : une étape à part, annulable.
    const auto kept = editor.rails().size();
    require(editor.replaceRails(railway::PlacedRailList{}) && editor.rails().empty(),
            "circuit replaced by an empty board");
    require(editor.undo() == editor::HistoryStep::Replacement && editor.rails().size() == kept,
            "undo brings the replaced circuit back");
    require(editor.redo() == editor::HistoryStep::Replacement && editor.rails().empty(),
            "redo empties it again");

    // Limite : seules les kHistoryLimit dernières étapes restent annulables.
    editor::EditorController busy;
    require(busy.load(catalog, {}), "busy load");
    busy.selectPiece(0);
    for (std::size_t index = 0; index < editor::kHistoryLimit + 5; ++index) {
        const core::Vec3 point{-60.0 + 3.0 * static_cast<double>(index % 40), 0.0,
                               -50.0 + 4.0 * static_cast<double>(index / 40)};
        tinytracks::testing::aimAt(busy, point);
        require(busy.previewAllowed() && tinytracks::testing::tapAt(busy, point), "busy placement");
    }
    std::size_t undone = 0;
    while (busy.undo() != editor::HistoryStep::None) {
        ++undone;
    }
    require(undone == editor::kHistoryLimit && busy.rails().size() == 5,
            "history bounded to its limit");
}

} // namespace

/**
 * @brief Charge le catalogue et exécute la recette du contrôleur d'édition.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si toutes les commandes d'édition sont conformes.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkFreeEditing(catalog);
        checkSnappedEditing(catalog);
        checkTurnoutMagnet(catalog);
        checkCurveVariants(catalog);
        checkBlockedMagnet(catalog);
        checkLinkedPortIgnored(catalog);
        checkMultiSelection(catalog);
        checkMultiRemoval(catalog);
        checkFreeMove(catalog);
        checkGroupMagnet(catalog);
        checkInvalidRelease(catalog);
        checkTrainLock(catalog);
        checkCopyPaste(catalog);
        checkPasteMagnet(catalog);
        checkPasteRefusals(catalog);
        checkPasteExclusivity(catalog);
        checkHistory(catalog);
        std::cout << "Editor palette, preview, placement, selection, network, smart magnet, "
                     "group moves, copy-paste and undo history: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
