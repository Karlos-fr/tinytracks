/**
 * @file editor_controller_test.cpp
 * @brief Recette sans GPU du contrôleur d'édition : palette, aperçu, pose, sélection et graphe.
 */
#include "editor/editor_controller.hpp"
#include "railway/catalog_showcase.hpp"
#include "require_value.hpp"

#include <algorithm>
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

    editor.updatePreview(free);
    require(editor.preview() && !editor.previewAllowed(), "overlap shown as refused preview");
    require(editor.tap(free) && editor.rails().size() == 1, "refused preview not placed");

    editor.cancel();
    require(!editor.activePiece() && !editor.preview() && !editor.selectedRail(),
            "cancel returns to selection mode");
    // Toucher le milieu du rail : l'empreinte s'arrête juste avant les raccords.
    const auto exit = requireValue(
        railway::positionPort(piece(catalog, "rail.straight").ports[1].geometry, placed.pose),
        "placed rail exit");
    auto middle = groundAt(placed.pose);
    middle.x = (middle.x + exit.point.x) / 2;
    middle.z = (middle.z + exit.point.z) / 2;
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
        std::cout << "Editor palette, preview, placement, selection and network: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
