/**
 * @file decor_test.cpp
 * @brief Recette sans GPU du sapin de Noël (P8.A1) : définition du catalogue, pose et refus de
 *        chevauchement, annulation et collage, géométrie des ampoules et du boîtier, effets de la
 *        guirlande, indifférence du graphe et du train, enregistrement des effets.
 */
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "editor_helpers.hpp"
#include "persistence/circuit_file.hpp"
#include "railway/decor.hpp"
#include "railway/rail_network.hpp"
#include "require_value.hpp"
#include "simulation/train.hpp"
#include "world/garland.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>

namespace {

/** @brief Extraction vérifiée des résultats attendus. */
using tinytracks::testing::requireValue;

/** @brief Identifiant catalogue du sapin. */
constexpr std::string_view kTree{"decor.xmas_tree"};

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
 * @brief Retrouve la définition du sapin.
 * @param catalog Catalogue réel.
 * @return Définition du sapin.
 */
const tinytracks::railway::CatalogPiece &tree(const tinytracks::railway::RailCatalog &catalog) {
    const auto found =
        std::ranges::find(catalog.pieces, kTree, &tinytracks::railway::CatalogPiece::id);
    require(found != catalog.pieces.end(), "christmas tree missing");
    return *found;
}

/**
 * @brief Pose une pièce de la palette sous un point du sol, en exigeant le succès ou le refus.
 * @param editor Éditeur chargé.
 * @param x Abscisse du point visé.
 * @param z Ordonnée au sol du point visé.
 * @return Vrai si une pièce a été ajoutée.
 */
bool placeAt(tinytracks::editor::EditorController &editor, double x, double z) {
    const auto before = editor.rails().size();
    const tinytracks::core::Vec3 point{x, 0.0, z};
    tinytracks::testing::aimAt(editor, point);
    static_cast<void>(tinytracks::testing::tapAt(editor, point));
    return editor.rails().size() == before + 1;
}

/**
 * @brief Vérifie la pose du sapin dans l'éditeur : depuis la palette, refus d'un chevauchement
 *        avec un autre sapin ou une voie, annulation et collage comme pour un rail.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkEditing(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto index =
        requireValue(tinytracks::testing::paletteIndex(kTree), "tree in the palette");
    editor::EditorController editor;
    railway::PlacedRailList list;
    static_cast<void>(requireValue(list.add(core::TypeId{"rail.straight"}, {0, 0, 0, 0}), "rail"));
    require(editor.load(catalog, list), "load");
    editor.selectPiece(index);
    require(placeAt(editor, 20.0, 20.0), "tree placed on free ground");
    const auto placed = editor.rails().back();
    require(placed.type.value == kTree && editor.network().externalCount() == 0,
            "tree adds no connection to the network");
    require(!placeAt(editor, 21.0, 20.0), "overlapping tree refused");
    require(!placeAt(editor, 0.5, -1.0), "tree on a track refused");
    require(placeAt(editor, 24.0, 20.0), "second tree beside the first");
    require(editor.undo() == editor::HistoryStep::Edit && editor.rails().size() == 2,
            "tree placement undone");
    editor.cancel();
    editor.selectRails(std::array{placed.id}, false);
    require(editor.copySelection() && editor.beginPaste({-20.0, -20.0}) && editor.commitPaste() &&
                editor.rails().back().type.value == kTree &&
                editor.rails().back().id.value > placed.id.value,
            "tree copied and pasted with a new identifier");
    // Le graphe et le train ignorent les décors : un sapin seul ne porte pas de locomotive.
    const auto network = requireValue(railway::buildRailNetwork(catalog, editor.railList()), "net");
    require(!simulation::Train::placeOnRail(placed.id, catalog, editor.railList(), network),
            "no train on a tree");
}

/**
 * @brief Vérifie la géométrie monde des ampoules et du boîtier, et la recherche du boîtier visé.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkGeometry(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    const auto &piece = tree(catalog);
    require(railway::isDecor(piece) && piece.ports.empty() && piece.routes.empty() &&
                piece.bulbs.size() == 40,
            "tree definition");
    // Quart de tour (cap 8) et étage : chaque ampoule tourne autour du pivot et monte d'un étage.
    const railway::RailPose pose{5 * railway::kPoseScale, -3 * railway::kPoseScale,
                                 railway::kStoreyPlates, 8};
    const auto bulbs = railway::decorBulbPositions(piece, pose);
    require(bulbs.size() == 40, "one world position per bulb");
    for (std::size_t index = 0; index < bulbs.size(); ++index) {
        const auto &local = piece.bulbs[index];
        const double radius = std::hypot(local[0], local[2]);
        require(std::abs(std::hypot(bulbs[index].x - 5.0, bulbs[index].z + 3.0) - radius) < 1e-9 &&
                    std::abs(bulbs[index].y - (local[1] + railway::plateHeight(40.0))) < 1e-9,
                "bulb turned around the pivot and raised with the decor");
    }
    const auto box = requireValue(railway::decorSwitchPoint(piece, pose), "switch point");
    require(std::abs(std::hypot(box.x - 5.0, box.z + 3.0) -
                     std::hypot(piece.lever.x, piece.lever.z)) < 1e-9,
            "switch around the pivot");
    require(
        !railway::decorSwitchPoint(
            *std::ranges::find(catalog.pieces, "rail.straight", &railway::CatalogPiece::id), pose),
        "a rail has no garland switch");
    railway::PlacedRailList list;
    const auto id = requireValue(list.add(core::TypeId{std::string(kTree)}, pose), "tree");
    const double height = railway::plateHeight(40.0);
    const core::Ray onBox{{box.x, height + 5.0, box.z}, {0.0, -1.0, 0.0}};
    const core::Ray beside{{box.x + 2.0, height + 5.0, box.z}, {0.0, -1.0, 0.0}};
    require(railway::decorSwitchAlong(catalog, list, onBox, railway::kDecorSwitchPickRadius) == id,
            "ray on the box finds the decor");
    require(!railway::decorSwitchAlong(catalog, list, beside, railway::kDecorSwitchPickRadius),
            "ray beside the box finds nothing");
}

/**
 * @brief Vérifie les effets de la guirlande : cycle du boîtier, noms stables, déterminisme,
 *        couleurs bornées, arc-en-ciel varié, chenillard à points allumés et mode automatique.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkGarland() {
    using namespace tinytracks::world;
    GarlandMode mode = GarlandMode::Auto;
    std::set<GarlandMode> seen;
    for (std::size_t step = 0; step < kGarlandModeCount; ++step) {
        seen.insert(mode);
        require(parseGarlandMode(garlandModeName(mode)) == mode, "stable effect name");
        mode = nextGarlandMode(mode);
    }
    require(mode == GarlandMode::Auto && seen.size() == kGarlandModeCount &&
                !parseGarlandMode("disco"),
            "the switch cycles through the six effects");
    for (std::size_t raw = 0; raw < kGarlandModeCount; ++raw) {
        const auto effect = static_cast<GarlandMode>(raw);
        for (std::size_t bulb = 0; bulb < 40; ++bulb) {
            const auto color = garlandColor(effect, bulb, 40, 12.34, 7);
            const auto again = garlandColor(effect, bulb, 40, 12.34, 7);
            require(color.red == again.red && color.green == again.green &&
                        color.blue == again.blue && color.intensity == again.intensity,
                    "deterministic colour");
            for (const double channel : {color.red, color.green, color.blue, color.intensity}) {
                require(channel >= 0.0 && channel <= 1.0, "colour within bounds");
            }
        }
    }
    // Arc-en-ciel : les ampoules couvrent des teintes franchement différentes.
    const auto first = garlandColor(GarlandMode::Rainbow, 0, 40, 1.0, 7);
    const auto third = garlandColor(GarlandMode::Rainbow, 13, 40, 1.0, 7);
    require(std::abs(first.red - third.red) + std::abs(first.green - third.green) +
                    std::abs(first.blue - third.blue) >
                0.5,
            "rainbow spreads hues along the garland");
    // Chenillard : à un instant donné, un quart des ampoules est allumé, les autres veillent.
    std::size_t lit = 0;
    for (std::size_t bulb = 0; bulb < 40; ++bulb) {
        lit += garlandColor(GarlandMode::Chase, bulb, 40, 3.0, 7).intensity > 0.5 ? 1U : 0U;
    }
    require(lit == 10, "chase lights one bulb in four");
    // Automatique : les cinq effets passent en cinq périodes.
    std::set<GarlandMode> shown;
    for (int slot = 0; slot < 5; ++slot) {
        shown.insert(garlandShownMode(GarlandMode::Auto, (slot + 0.5) * kGarlandAutoSeconds));
    }
    require(shown.size() == 5 && !shown.contains(GarlandMode::Auto), "auto shows every effect");
    // Deux sapins (graines différentes) ne sont pas synchrones.
    const auto one = garlandColor(GarlandMode::Breathe, 0, 40, 5.0, 1);
    const auto two = garlandColor(GarlandMode::Breathe, 0, 40, 5.0, 2);
    require(std::abs(one.intensity - two.intensity) + std::abs(one.red - two.red) > 1e-6,
            "trees are out of step");
}

/**
 * @brief Vérifie l'enregistrement des effets dans le fichier de circuit : aller-retour, effets
 *        automatiques omis, refus d'un effet sur un rail ou d'un nom inconnu.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSave(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    railway::PlacedRailList list;
    const auto rail = requireValue(list.add(core::TypeId{"rail.straight"}, {0, 0, 0, 0}), "rail");
    const auto first = requireValue(
        list.add(core::TypeId{std::string(kTree)}, {20 * railway::kPoseScale, 0, 0, 0}), "tree");
    const auto second = requireValue(
        list.add(core::TypeId{std::string(kTree)}, {30 * railway::kPoseScale, 0, 0, 0}), "tree");
    const railway::TurnoutBoard board;
    const std::array garlands{std::pair{first, world::GarlandMode::Twinkle},
                              std::pair{second, world::GarlandMode::Auto}};
    const auto text = persistence::serializeCircuit(
        persistence::captureCircuit(list, board, std::nullopt, garlands));
    require(text.find("\"garlands\"") != std::string::npos &&
                text.find("\"twinkle\"") != std::string::npos &&
                text.find("\"auto\"") == std::string::npos,
            "only non-automatic effects are saved");
    const auto restored =
        requireValue(persistence::restoreCircuit(
                         requireValue(persistence::parseCircuit(text), "parse"), catalog),
                     "restore");
    require(restored.rails.size() == 3 && restored.garlands.size() == 1 &&
                restored.garlands.front().second == world::GarlandMode::Twinkle &&
                restored.rails.find(restored.garlands.front().first)->type.value == kTree,
            "effect restored on its tree");
    const std::array onRail{std::pair{rail, world::GarlandMode::Chase}};
    const auto railText = persistence::serializeCircuit(
        persistence::captureCircuit(list, board, std::nullopt, onRail));
    const auto refused = persistence::restoreCircuit(
        requireValue(persistence::parseCircuit(railText), "parse rail garland"), catalog);
    require(!refused && refused.error().code == persistence::CircuitErrorCode::NotADecor,
            "effect on a rail refused");
    auto unknown = text;
    unknown.replace(unknown.find("\"twinkle\""), 9, "\"disco\"");
    const auto parsed = persistence::parseCircuit(unknown);
    require(!parsed && parsed.error().code == persistence::CircuitErrorCode::OutOfRange,
            "unknown effect name refused");
}

} // namespace

/**
 * @brief Exécute la recette du sapin de Noël.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue ferroviaire réel en premier argument.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkEditing(catalog);
        checkGeometry(catalog);
        checkGarland();
        checkSave(catalog);
        std::cout << "Christmas tree: placement, undo, paste, bulbs, switch, effects, save: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
