/**
 * @file tree_test.cpp
 * @brief Recette sans GPU des arbres (N4) : essences et modèles, graine et variété, graines
 *        sauvegardées avec le circuit, aspect selon la saison, balancement et feuilles qui
 *        tombent.
 */
#include "persistence/circuit_file.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_pose.hpp"
#include "require_value.hpp"
#include "world/trees.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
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
 * @brief Vérifie les essences, leurs pièces du catalogue et les noms de leurs modèles.
 * @param catalog Catalogue réel du jeu.
 * @return Aucun (void).
 */
void checkSpecies(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::world;
    require(treeSpeciesList().size() == kTreeSpeciesCount, "seven species");
    for (const auto species : treeSpeciesList()) {
        const auto &traits = treeTraits(species);
        require(treeSpeciesOf(traits.pieceId) == species, "species from its piece");
        require(isTreePiece(traits.pieceId), "tree piece recognised");
        const auto *piece = tinytracks::railway::findCatalogPiece(catalog, traits.pieceId);
        require(piece != nullptr && tinytracks::railway::isDecor(*piece) &&
                    piece->footprint.size() >= 3,
                "every species is a decor of the catalog");
    }
    require(!treeSpeciesOf(kRandomTreePieceId) && isTreePiece(kRandomTreePieceId) &&
                tinytracks::railway::findCatalogPiece(catalog, kRandomTreePieceId) != nullptr,
            "random tile is a tree piece without species");
    require(!treeSpeciesOf("decor.xmas_tree") && !isTreePiece("rail.straight"),
            "other pieces are not trees");
    require(treeTraits(TreeSpecies::Fir).evergreen &&
                treeTraits(TreeSpecies::UmbrellaPine).evergreen &&
                !treeTraits(TreeSpecies::Oak).evergreen,
            "fir and umbrella pine keep their leaves");
    require(treeTraits(TreeSpecies::Fruit).flowering && treeTraits(TreeSpecies::Bush).flowering &&
                !treeTraits(TreeSpecies::Birch).flowering,
            "fruit tree and bush flower");
    require(treeModelId(TreeSpecies::UmbrellaPine, 1, TreePart::Snow) ==
                    "tree_umbrella_pine_b_snow" &&
                treeModelId(TreeSpecies::Oak, 0, TreePart::Wood) == "tree_oak_a_wood" &&
                treeModelId(TreeSpecies::Bush, 9, TreePart::Blossom) == "tree_bush_c_blossom",
            "model identifiers match the generator");
}

/**
 * @brief Vérifie la variété tirée de la graine : déterministe, bornée, visiblement différente.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSeedVariety() {
    using namespace tinytracks::world;
    // Même graine, même arbre.
    const auto first = treeShape(TreeSpecies::Oak, 12345U);
    const auto again = treeShape(TreeSpecies::Oak, 12345U);
    require(first.variant == again.variant && first.height == again.height &&
                first.spread == again.spread && first.tilt == again.tilt &&
                first.yaw == again.yaw && first.shade == again.shade && first.phase == again.phase,
            "same seed, same tree");
    std::set<std::size_t> variants;
    std::set<std::tuple<double, double, double>> sizes;
    double lowHeight = 9.0;
    double highHeight = 0.0;
    double lowShade = 9.0;
    double highShade = -9.0;
    double highTilt = 0.0;
    constexpr int kSamples = 400;
    for (int index = 0; index < kSamples; ++index) {
        for (const auto species : treeSpeciesList()) {
            const auto seed = static_cast<std::uint32_t>(index * 7919);
            const auto shape = treeShape(species, seed);
            require(shape.variant < kTreeVariantCount, "variant in range");
            require(shape.height >= kMinTreeHeight && shape.height <= kMaxTreeHeight,
                    "height in bounds");
            require(shape.spread >= kMinTreeSpread && shape.spread <= kMaxTreeSpread,
                    "spread in bounds");
            require(shape.tilt >= 0.0 && shape.tilt <= kMaxTreeTilt, "tilt in bounds");
            require(shape.yaw >= 0.0 && shape.yaw < 6.2832 && shape.tiltHeading >= 0.0 &&
                        shape.tiltHeading < 6.2832 && shape.swayPhase >= 0.0 &&
                        shape.swayPhase < 6.2832,
                    "angles in one turn");
            require(shape.shade >= -1.0 && shape.shade <= 1.0 && shape.phase >= 0.0 &&
                        shape.phase < 1.0,
                    "shade and phase in bounds");
            const auto leaves = summerLeaves(species, shape);
            require(leaves.red >= 0.0 && leaves.red <= 1.0 && leaves.green >= 0.0 &&
                        leaves.green <= 1.0 && leaves.blue >= 0.0 && leaves.blue <= 1.0 &&
                        leaves.green > leaves.red && leaves.green > leaves.blue,
                    "summer leaves stay green");
            if (species == TreeSpecies::Oak) {
                variants.insert(shape.variant);
                sizes.insert({shape.height, shape.spread, shape.yaw});
                lowHeight = std::min(lowHeight, shape.height);
                highHeight = std::max(highHeight, shape.height);
                lowShade = std::min(lowShade, shape.shade);
                highShade = std::max(highShade, shape.shade);
                highTilt = std::max(highTilt, shape.tilt);
            }
        }
    }
    // Graines différentes : arbres visiblement différents, sur toute l'étendue des bornes.
    require(variants.size() == kTreeVariantCount, "every variant is drawn");
    require(sizes.size() == static_cast<std::size_t>(kSamples), "no two oaks alike");
    require(highHeight - lowHeight > 0.8 * (kMaxTreeHeight - kMinTreeHeight),
            "heights spread over their range");
    require(highShade - lowShade > 1.6, "shades spread over their range");
    require(highTilt > 0.5 * kMaxTreeTilt, "some trees lean");
    // Deux essences de même graine ne sont pas jumelles.
    const auto oak = treeShape(TreeSpecies::Oak, 77U);
    const auto fir = treeShape(TreeSpecies::Fir, 77U);
    require(oak.height != fir.height && oak.yaw != fir.yaw, "species decorrelated");
    // L'aspect d'été : feuillage plein, fruits mûrs des seuls arbres qui fleurissent.
    const auto fruit = summerLook(TreeSpecies::Fruit, treeShape(TreeSpecies::Fruit, 5U));
    const auto poplar = summerLook(TreeSpecies::Poplar, treeShape(TreeSpecies::Poplar, 5U));
    require(fruit.leaves == 1.0 && fruit.fruit == 1.0 && fruit.snow == 0.0 && poplar.fruit == 0.0 &&
                poplar.blossom == 0.0 && poplar.carpet == 0.0,
            "summer look");
    // Suite de graines reproductible.
    std::uint64_t state = 42U;
    std::uint64_t replay = 42U;
    std::set<std::uint32_t> seeds;
    for (int index = 0; index < 100; ++index) {
        const auto seed = nextTreeSeed(state);
        require(seed == nextTreeSeed(replay), "seed sequence is reproducible");
        seeds.insert(seed);
    }
    require(seeds.size() == 100U, "seed sequence does not repeat");
}

/**
 * @brief Vérifie que la graine suit l'instance dans la liste des pièces.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSeedInRailList() {
    using namespace tinytracks;
    railway::PlacedRailList rails;
    const auto pose = requireValue(railway::makeRailPose({2.0, 3.0}, 0, 0), "pose");
    const auto oak = requireValue(rails.add(core::TypeId{"decor.tree_oak"}, pose, 991U), "add");
    require(rails.find(oak)->seed == 991U, "seed stored");
    auto moved = *rails.find(oak);
    moved.pose = requireValue(railway::makeRailPose({4.0, 3.0}, 0, 4), "moved pose");
    require(rails.moveRails(std::span(&moved, 1)).has_value() && rails.find(oak)->seed == 991U,
            "seed kept when moved");
    railway::PlacedRail copy = *rails.find(oak);
    copy.pose = requireValue(railway::makeRailPose({8.0, 3.0}, 0, 0), "copy pose");
    const auto pasted = requireValue(rails.addRails(std::span(&copy, 1)), "paste");
    require(rails.find(pasted.front())->seed == 991U, "seed kept when pasted");
    const auto snapshot = rails;
    require(rails.remove(oak).has_value(), "remove");
    rails.restoreSnapshot(snapshot);
    require(rails.find(oak) != nullptr && rails.find(oak)->seed == 991U,
            "seed restored with history");
}

/**
 * @brief Vérifie l'écriture, la relecture et les refus de la graine des arbres dans le fichier.
 * @param catalog Catalogue réel du jeu.
 * @return Aucun (void).
 */
void checkSeedInCircuitFile(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks;
    using persistence::CircuitErrorCode;
    railway::PlacedRailList rails;
    const auto at = [](double x) {
        return requireValue(railway::makeRailPose({x, 0.0}, 0, 3), "p");
    };
    static_cast<void>(
        requireValue(rails.add(core::TypeId{"decor.tree_birch"}, at(0.0), 4000000000U), "birch"));
    static_cast<void>(
        requireValue(rails.add(core::TypeId{"decor.tree_bush"}, at(3.0), 0U), "bush"));
    static_cast<void>(requireValue(rails.add(core::TypeId{"decor.street_lamp"}, at(6.0)), "lamp"));
    const auto file = persistence::captureCircuit(rails, railway::TurnoutBoard{}, nullptr, {});
    const auto text = persistence::serializeCircuit(file);
    require(text.find("\"seed\": 4000000000") != std::string::npos, "seed written");
    require(text.find("\"seed\"") == text.rfind("\"seed\""), "null seeds are not written");
    const auto parsed = requireValue(persistence::parseCircuit(text), "parse");
    const auto restored = requireValue(persistence::restoreCircuit(parsed, catalog), "restore");
    const auto back = restored.rails.rails();
    require(back.size() == 3 && back[0].seed == 4000000000U && back[1].seed == 0U &&
                back[2].seed == 0U && back[0].type.value == "decor.tree_birch" &&
                back[0].pose.heading == 3,
            "seeds, species and rotation read back");
    require(persistence::serializeCircuit(persistence::captureCircuit(
                restored.rails, railway::TurnoutBoard{}, nullptr, {})) == text,
            "rewritten identically");
    // Refus : graine négative, trop grande ou non entière, graine sur une pièce qui n'est pas
    // un arbre ; le document d'origine reste lisible.
    const auto withSeed = [&text](const std::string &value) {
        std::string changed = text;
        const std::string from = "\"seed\": 4000000000";
        changed.replace(changed.find(from), from.size(), "\"seed\": " + value);
        return changed;
    };
    for (const std::string value : {"-1", "4294967296", "1.5", "\"7\""}) {
        const auto refused = persistence::parseCircuit(withSeed(value));
        require(!refused && (refused.error().code == CircuitErrorCode::OutOfRange ||
                             refused.error().code == CircuitErrorCode::WrongType),
                "bad seed refused");
    }
    require(persistence::parseCircuit(withSeed("4294967295")).has_value(), "largest seed read");
    std::string lampSeed = text;
    const std::string lamp = "\"type\": \"decor.street_lamp\"";
    lampSeed.replace(lampSeed.find(lamp), lamp.size(), "\"seed\": 3, " + lamp);
    const auto lampFile = requireValue(persistence::parseCircuit(lampSeed), "lamp parse");
    const auto lampRestored = persistence::restoreCircuit(lampFile, catalog);
    require(!lampRestored && lampRestored.error().code == CircuitErrorCode::NotATree,
            "seed on a lamp refused");
}

/**
 * @brief Vérifie l'aspect de chaque saison au milieu d'une saison figée, pour toutes les
 *        essences et de nombreuses graines (décalage propre compris).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSeasonLooks() {
    using namespace tinytracks::world;
    for (const auto species : treeSpeciesList()) {
        const auto &traits = treeTraits(species);
        for (std::uint32_t seed = 1; seed < 400; seed += 3) {
            const auto shape = treeShape(species, seed * 2654435761U);
            const auto spring = seasonalLook(species, shape, 0.5);
            const auto summer = seasonalLook(species, shape, 1.5);
            const auto autumn = seasonalLook(species, shape, 2.5);
            const auto winter = seasonalLook(species, shape, 3.5);
            const auto reference = summerLook(species, shape);
            // Été : identique à l'aspect d'été de N4.2.
            require(summer.leaves == 1.0 && summer.fruit == reference.fruit &&
                        summer.blossom == 0.0 && summer.snow == 0.0 && summer.carpet == 0.0 &&
                        std::abs(summer.leafColor.green - reference.leafColor.green) < 1e-12 &&
                        std::abs(summer.leafColor.red - reference.leafColor.red) < 1e-12 &&
                        summer.leafFall == 0.0 && summer.petalFall == 0.0,
                    "mid-summer is the summer look");
            require(spring.snow == 0.0 && winter.snow == 1.0, "snow belongs to winter");
            if (traits.evergreen) {
                require(spring.leaves == 1.0 && autumn.leaves == 1.0 && winter.leaves == 1.0 &&
                            winter.carpet == 0.0 && autumn.leafFall == 0.0 &&
                            winter.leafColor.green < summer.leafColor.green,
                        "evergreens keep their needles, darker under the snow");
                continue;
            }
            // Printemps : vert tendre, plus clair que l'été ; fleurs des fruitiers.
            require(spring.leaves == 1.0 && spring.leafColor.green > summer.leafColor.green &&
                        spring.leafColor.green > spring.leafColor.red,
                    "tender spring green");
            require(!traits.flowering || (spring.blossom == 1.0 && spring.fruit == 0.0),
                    "blossoms in spring");
            // Automne : feuillage orangé, roux ou jaune, qui tombe ; tapis au pied.
            require(autumn.leaves == 1.0 && autumn.leafColor.red > autumn.leafColor.green &&
                        autumn.leafColor.red > 2.0 * autumn.leafColor.blue && autumn.carpet > 0.5 &&
                        autumn.leafFall > 0.3 && autumn.blossom == 0.0,
                    "orange autumn, falling leaves, carpet");
            // Hiver : feuillus nus, sans tapis ni fruit.
            require(winter.leaves == 0.0 && winter.carpet == 0.0 && winter.fruit == 0.0 &&
                        winter.blossom == 0.0,
                    "bare deciduous trees in winter");
        }
    }
    // La nuance d'automne dépend de chaque arbre.
    const auto yellow = autumnLeaves(TreeSpecies::Oak, {.shade = 1.0});
    const auto russet = autumnLeaves(TreeSpecies::Oak, {.shade = -1.0});
    require(yellow.green > russet.green + 0.2, "each tree its own autumn shade");
}

/**
 * @brief Vérifie le fondu progressif, arbre par arbre, et la continuité des aspects.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSeasonFade() {
    using namespace tinytracks::world;
    constexpr int kTrees = 200;
    std::vector<double> previous(kTrees, 1.0);
    int earlyBare = 0;
    int lateFull = 0;
    for (int step = 0; step <= 100; ++step) {
        const double position = 2.5 + step * 0.01;
        for (int tree = 0; tree < kTrees; ++tree) {
            const auto seed = static_cast<std::uint32_t>(tree * 7919 + 3);
            const auto shape = treeShape(TreeSpecies::Oak, seed);
            const auto look = seasonalLook(TreeSpecies::Oak, shape, position);
            // Les feuilles ne font que tomber, sans saut brusque d'un centième de saison.
            require(look.leaves <= previous[tree] + 1e-12 && previous[tree] - look.leaves < 0.08,
                    "leaves fall progressively");
            previous[tree] = look.leaves;
            if (step == 50) {
                earlyBare += look.leaves < 0.5 ? 1 : 0;
                lateFull += look.leaves > 0.5 ? 1 : 0;
            }
        }
    }
    require(earlyBare > kTrees / 10 && lateFull > kTrees / 10,
            "mid-transition, some trees are already bare and others still full");
    // Toute l'année : aucune grandeur ne saute d'un centième de saison à l'autre.
    const auto shape = treeShape(TreeSpecies::Fruit, 99U);
    auto last = seasonalLook(TreeSpecies::Fruit, shape, 0.0);
    for (int step = 1; step <= 400; ++step) {
        const auto look = seasonalLook(TreeSpecies::Fruit, shape, step * 0.01);
        require(std::abs(look.leaves - last.leaves) < 0.08 &&
                    std::abs(look.blossom - last.blossom) < 0.08 &&
                    std::abs(look.fruit - last.fruit) < 0.08 &&
                    std::abs(look.carpet - last.carpet) < 0.08 &&
                    std::abs(look.snow - last.snow) < 0.08 &&
                    std::abs(look.leafColor.red - last.leafColor.red) < 0.05,
                "smooth all year long");
        last = look;
    }
    require(treeSeasonPosition(shape, 3.95) >= 0.0 && treeSeasonPosition(shape, 3.95) < 4.0 &&
                std::abs(treeSeasonPosition({.phase = 0.5}, 1.25) - 1.25) < 1e-12 &&
                std::abs(treeSeasonPosition({.phase = 1.0}, 1.0) - 1.2) < 1e-12,
            "per-tree offset within a fifth of a season");
}

/**
 * @brief Vérifie le balancement dans le vent : nul sans vent, borné, dans le sens du vent, plus
 *        souple pour un bouleau que pour un sapin.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSway() {
    using namespace tinytracks::world;
    const auto shape = treeShape(TreeSpecies::Birch, 12U);
    const auto still = treeSway(TreeSpecies::Birch, shape, 0.0, 0.0, 3.0);
    require(still.x == 0.0 && still.z == 0.0, "no wind, no sway");
    const auto nan = treeSway(TreeSpecies::Birch, shape, std::nan(""), 1.0, 3.0);
    require(nan.x == 0.0 && nan.z == 0.0, "invalid wind ignored");
    double birchMean = 0.0;
    double firMean = 0.0;
    double calmMean = 0.0;
    double low = 1.0;
    double high = -1.0;
    for (int step = 0; step < 400; ++step) {
        const double seconds = step * 0.05;
        const auto birch = treeSway(TreeSpecies::Birch, shape, 4.0, 0.0, seconds);
        const auto fir = treeSway(TreeSpecies::Fir, shape, 4.0, 0.0, seconds);
        const auto calm = treeSway(TreeSpecies::Birch, shape, 0.8, 0.0, seconds);
        const auto storm = treeSway(TreeSpecies::Birch, shape, 0.0, 500.0, seconds);
        require(std::hypot(storm.x, storm.z) <= 0.08 + 1e-12, "sway bounded");
        birchMean += birch.x;
        firMean += fir.x;
        calmMean += calm.x;
        low = std::min(low, birch.x);
        high = std::max(high, birch.x);
    }
    require(birchMean > 0.0 && birchMean > 1.5 * firMean && birchMean > 3.0 * calmMean &&
                high - low > 0.01,
            "leans with the wind, birch more than fir, stronger wind more");
}

/**
 * @brief Vérifie les feuilles et pétales qui tombent : absents hors saison, reproductibles, nés
 *        dans le houppier, posés au sol au plus bas, bornés en nombre.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkFallingLeaves() {
    using namespace tinytracks::world;
    FallingSource source;
    source.x = 3.0;
    source.y = 0.5;
    source.z = -2.0;
    source.species = TreeSpecies::Oak;
    source.seed = 77U;
    source.shape = treeShape(TreeSpecies::Oak, 77U);
    source.look = seasonalLook(TreeSpecies::Oak, source.shape, 1.5);
    std::vector<FallingLeaf> leaves;
    for (int step = 0; step < 100; ++step) {
        appendFallingLeaves(source, step * 0.1, 1.0, 0.0, leaves);
    }
    require(leaves.empty(), "no falling leaves in summer");
    source.look = seasonalLook(TreeSpecies::Oak, source.shape, 2.9);
    std::size_t total = 0;
    const auto &traits = treeTraits(TreeSpecies::Oak);
    for (int step = 0; step < 200; ++step) {
        leaves.clear();
        appendFallingLeaves(source, step * 0.1, 0.0, 0.0, leaves);
        std::vector<FallingLeaf> again;
        appendFallingLeaves(source, step * 0.1, 0.0, 0.0, again);
        require(again.size() == leaves.size() &&
                    (leaves.empty() || (again[0].x == leaves[0].x && again[0].y == leaves[0].y)),
                "falling leaves are reproducible");
        require(leaves.size() <= kMaxFallingPerTree, "a few leaves per tree");
        for (const auto &leaf : leaves) {
            const double reach = std::hypot(leaf.x - source.x, leaf.z - source.z);
            require(reach <= traits.crownRadius * source.shape.spread + 0.2 && leaf.y >= source.y &&
                        leaf.y <= source.y + traits.crownHigh * source.shape.height + 1e-9 &&
                        leaf.color.red > leaf.color.blue && leaf.size > 0.0,
                    "leaves fall from the crown to the ground");
        }
        total += leaves.size();
    }
    require(total > 100, "autumn leaves keep falling");
    // Printemps : pétales blancs ou roses du fruitier, plus rares.
    source.species = TreeSpecies::Fruit;
    source.shape = treeShape(TreeSpecies::Fruit, 77U);
    source.look = seasonalLook(TreeSpecies::Fruit, source.shape, 0.8);
    std::size_t petals = 0;
    for (int step = 0; step < 200; ++step) {
        leaves.clear();
        appendFallingLeaves(source, step * 0.1, 0.0, 0.0, leaves);
        for (const auto &petal : leaves) {
            require(petal.color.red > 0.9 && petal.color.green > 0.7, "white or pink petals");
        }
        petals += leaves.size();
    }
    require(petals > 0 && petals < total, "a few petals fly");
    // Plafond global du monde.
    leaves.assign(kMaxFallingLeaves - 1, FallingLeaf{});
    source.species = TreeSpecies::Oak;
    source.shape = treeShape(TreeSpecies::Oak, 77U);
    source.look = seasonalLook(TreeSpecies::Oak, source.shape, 2.9);
    for (int step = 0; step < 50; ++step) {
        appendFallingLeaves(source, step * 0.3, 0.0, 0.0, leaves);
    }
    require(leaves.size() == kMaxFallingLeaves, "world-wide cap");
}

} // namespace

/**
 * @brief Point d'entrée de la recette des arbres.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue des pièces.
 * @return 0 si toutes les propriétés sont vérifiées, 1 sinon.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkSpecies(catalog);
        checkSeedVariety();
        checkSeedInRailList();
        checkSeedInCircuitFile(catalog);
        checkSeasonLooks();
        checkSeasonFade();
        checkSway();
        checkFallingLeaves();
        std::cout << "Trees: species, seed variety, saved seeds, seasons, fades, sway, falling "
                     "leaves: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
