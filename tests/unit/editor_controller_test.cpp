/**
 * @file editor_controller_test.cpp
 * @brief Recette sans GPU du contrôleur d'édition : palette, aperçu, pose, sélection et graphe.
 */
#include "editor/editor_controller.hpp"
#include "railway/catalog_showcase.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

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
    editor.updatePreview(core::Vec3{20.0, 0.0, 20.0});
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
    editor.updatePreview(free);
    const auto preview = requireValue(editor.preview(), "free preview");
    require(editor.previewAllowed() && preview.type.value == editor::kPalettePieces[0] &&
                preview.pose.heading == 2,
            "free preview allowed with rotation");

    editor.updatePreview(std::nullopt);
    require(!editor.preview() && !editor.previewAllowed(), "captured pointer clears preview");
    editor.updatePreview(core::Vec3{500.0, 0.0, 500.0});
    require(!editor.preview(), "no preview outside the board");

    editor.updatePreview(free);
    require(editor.tap(free), "placement tap");
    require(editor.rails().size() == 1, "rail placed");
    const auto placed = editor.rails().front();
    require(editor.selectedRail() == placed.id && editor.activePiece() == 0,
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
    editor.updatePreview(free);
    require(editor.previewMagnetized() && editor.previewAllowed(),
            "pointer on the free entry magnetizes");
    const auto side = railway::rotateRailPoint({0.3, 0.0}, placed.pose.heading);
    const core::Vec3 overlapping{middle.x + side.x, 0.0, middle.z + side.z};
    editor.updatePreview(overlapping);
    require(editor.preview() && !editor.previewMagnetized() && !editor.previewAllowed(),
            "overlap shown as refused preview");
    require(editor.tap(overlapping) && editor.rails().size() == 1, "refused preview not placed");

    // Reposer la pièce en main garde la sélection, contrairement à l'annulation.
    editor.releasePiece();
    require(!editor.activePiece() && !editor.preview() && editor.selectedRail() == placed.id,
            "releasing the held piece keeps the selection");
    editor.selectPiece(0);
    editor.cancel();
    require(!editor.activePiece() && !editor.preview() && !editor.selectedRail(),
            "cancel returns to selection mode");
    require(editor.tap(middle) && editor.selectedRail() == placed.id,
            "selection tap finds the rail");
    require(editor.removeSelected() && editor.rails().empty() && !editor.selectedRail(),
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
    editor.updatePreview(near);
    const auto preview = requireValue(editor.preview(), "snapped preview");
    require(editor.previewAllowed() && preview.pose.x == exact.x && preview.pose.z == exact.z,
            "preview snapped to the free port");
    require(editor.tap(near), "snapped placement");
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
    editor.updatePreview(tinytracks::core::Vec3{40.0, 0.0, 40.0});
    require(!editor.previewMagnetized(), "free preview far from the track");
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
    require(preview && editor.previewAllowed() && editor.previewMagnetized() &&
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
        editor.updatePreview(beyond(diverging, 0.4));
        requireMagnetPose(editor, onBranch, "straight aligned on the diverging branch");
        require(editor.magnetOptions().size() == 1, "folded-back straight excluded");
        editor.updatePreview(beyond(straightExit, 0.4));
        requireMagnetPose(editor, onStraight, "straight aligned on the straight exit");
        // Pointeur sur l'aiguillage lui-même : la seule variante part quand même vers l'extérieur.
        editor.updatePreview(beyond(entry, -0.3));
        requireMagnetPose(editor, onEntry, "straight aligned on the entry");
        require(editor.magnetOptions().size() == 1, "symmetric straight variants merged");
    }

    editor::EditorController editor;
    require(editor.load(catalog, list), "turnout load");
    editor.selectPiece(0);
    setFreeHeading(editor, 10);
    const auto pointer = beyond(diverging, 0.4);
    editor.updatePreview(pointer);
    const auto port = requireValue(editor.magnetPort(), "magnet port exposed");
    require(port.reference.rail == turnout.id && port.reference.port == "diverging",
            "magnet port identified");
    require(std::ranges::any_of(
                editor.nearbyFreePorts(),
                [](const railway::FreePort &free) { return free.reference.port == "straight"; }),
            "other free ports hinted nearby");
    require(editor.tap(pointer) && editor.rails().size() == 2 &&
                editor.network().externalCount() == 1,
            "magnet placement creates the link");
    editor.updatePreview(pointer);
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
    editor.selectPiece(1);

    // Pointeur à droite du port : la courbe part vers la droite, et inversement.
    editor.updatePreview(core::Vec3{exit.point.x + 0.5, 0.0, exit.point.z - 0.6});
    requireMagnetPose(editor, right, "curve leaves towards the pointer (right)");
    require(editor.magnetOptions().size() == 2 && editor.magnetVariant() == 0 &&
                editor.magnetOptions()[0].localPort == "entry" &&
                editor.magnetOptions()[1].localPort == "exit",
            "curve variants in catalogue order");
    editor.updatePreview(core::Vec3{exit.point.x - 0.5, 0.0, exit.point.z - 0.6});
    requireMagnetPose(editor, left, "curve leaves towards the pointer (left)");
    require(editor.magnetOptions()[1].center.x < exit.point.x &&
                editor.magnetOptions()[0].center.x > exit.point.x,
            "variant centres on each side");

    // Le défilement est cyclique et la variante choisie survit à un petit mouvement du pointeur.
    const core::Vec3 pointer{exit.point.x + 0.5, 0.0, exit.point.z - 0.6};
    editor.updatePreview(pointer);
    requireMagnetPose(editor, right, "default variant");
    const auto heading = editor.placementHeading();
    editor.rotate();
    requireMagnetPose(editor, left, "rotate cycles to the other variant");
    require(editor.placementHeading() == heading, "free rotation untouched while magnetized");
    editor.updatePreview(core::Vec3{pointer.x + 0.1, 0.0, pointer.z + 0.05});
    requireMagnetPose(editor, left, "chosen variant kept while the pointer moves");
    editor.rotateFine();
    requireMagnetPose(editor, right, "cycling wraps around");
    editor.rotate();
    requireMagnetPose(editor, left, "cycling is stable");

    // En quittant l'aimantation, la rotation libre reprend et le choix est oublié.
    editor.updatePreview(core::Vec3{30.0, 0.0, 30.0});
    require(!editor.previewMagnetized() && editor.magnetOptions().empty(),
            "magnet released far away");
    editor.rotate();
    require(editor.placementHeading() == (heading + 8) % railway::kHeadingCount,
            "free rotation resumes");
    editor.updatePreview(pointer);
    require(editor.previewMagnetized() && editor.magnetVariant() == 0, "choice forgotten");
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
    editor.updatePreview(pointer);
    const auto &preview = editor.preview();
    require(preview && !editor.previewMagnetized() && !editor.previewAllowed() &&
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
    editor.updatePreview(core::Vec3{exit.point.x + 0.1, 0.0, exit.point.z - 0.1});
    require(!editor.previewMagnetized(), "linked junction does not attract");
    const auto linkedHinted = [&exit](const railway::FreePort &free) {
        return std::hypot(free.geometry.point.x - exit.point.x,
                          free.geometry.point.z - exit.point.z) < 0.01;
    };
    require(!editor.nearbyFreePorts().empty() &&
                std::ranges::none_of(editor.nearbyFreePorts(), linkedHinted),
            "linked ports never hinted");
    editor.cancel();
    require(editor.nearbyFreePorts().empty() && !editor.previewMagnetized(), "cancel clears hints");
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
        std::cout << "Editor palette, preview, placement, selection, network and smart magnet: "
                     "PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
