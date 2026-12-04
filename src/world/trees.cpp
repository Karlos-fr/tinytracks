/**
 * @file trees.cpp
 * @brief Implémente les essences d'arbres, leurs modèles et la variété tirée de la graine.
 */
#include "world/trees.hpp"

#include "core/math_utils.hpp"

#include <algorithm>
#include <numbers>

namespace {

using tinytracks::world::TreeColor;
using tinytracks::world::TreeSpecies;
using tinytracks::world::TreeTraits;

/** @brief Essences dans l'ordre du jeu. */
constexpr std::array<TreeSpecies, tinytracks::world::kTreeSpeciesCount> kSpecies{
    TreeSpecies::Oak, TreeSpecies::Birch,        TreeSpecies::Poplar, TreeSpecies::Fruit,
    TreeSpecies::Fir, TreeSpecies::UmbrellaPine, TreeSpecies::Bush};

/** @brief Caractères de chaque essence, dans l'ordre de kSpecies. */
constexpr std::array<TreeTraits, tinytracks::world::kTreeSpeciesCount> kTraits{{
    {"oak", "decor.tree_oak", false, false, {0.30, 0.56, 0.24}},
    {"birch", "decor.tree_birch", false, false, {0.46, 0.68, 0.28}},
    {"poplar", "decor.tree_poplar", false, false, {0.33, 0.58, 0.25}},
    {"fruit", "decor.tree_fruit", false, true, {0.38, 0.64, 0.28}},
    {"fir", "decor.tree_fir", true, false, {0.17, 0.42, 0.24}},
    {"umbrella_pine", "decor.tree_umbrella_pine", true, false, {0.25, 0.48, 0.24}},
    {"bush", "decor.tree_bush", false, true, {0.30, 0.55, 0.25}},
}};

/** @brief Lettres des variantes de forme, dans l'ordre des indices. */
constexpr std::array<std::string_view, tinytracks::world::kTreeVariantCount> kVariantLetters{
    "a", "b", "c"};

/** @brief Noms des parties dans les identifiants de modèles, dans l'ordre de TreePart. */
constexpr std::array<std::string_view, tinytracks::world::kTreePartCount> kPartNames{
    "wood", "leaves", "blossom", "fruit", "snow"};

/** @brief Sel mêlé à la graine selon l'essence, pour décorréler deux essences de même graine. */
constexpr std::uint64_t kSpeciesSalt{0xA24BAED4963EE407ULL};

/**
 * @brief Interpole linéairement entre deux bornes.
 * @param low Valeur pour t = 0.
 * @param high Valeur pour t = 1.
 * @param t Avancement, de 0 à 1.
 * @return Valeur interpolée.
 */
constexpr double lerp(double low, double high, double t) noexcept {
    return low + (high - low) * t;
}

} // namespace

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/**
 * @brief Liste les essences dans l'ordre du jeu.
 * @param none Aucun paramètre.
 * @return Les kTreeSpeciesCount essences, du chêne au buisson.
 */
std::span<const TreeSpecies> treeSpeciesList() noexcept {
    return kSpecies;
}

/**
 * @brief Donne les caractères d'une essence.
 * @param species Essence connue.
 * @return Caractères constants de l'essence ; ceux du chêne pour une valeur hors énumération.
 */
const TreeTraits &treeTraits(TreeSpecies species) noexcept {
    const auto index = static_cast<std::size_t>(species);
    return kTraits[index < kTraits.size() ? index : 0];
}

/**
 * @brief Retrouve l'essence d'une pièce du catalogue.
 * @param pieceId Identifiant de la pièce (decor.tree_<nom>).
 * @return Essence de l'arbre, ou absence pour toute autre pièce (tuile « au hasard » comprise).
 */
std::optional<TreeSpecies> treeSpeciesOf(std::string_view pieceId) noexcept {
    for (std::size_t index = 0; index < kTraits.size(); ++index) {
        if (kTraits[index].pieceId == pieceId) {
            return kSpecies[index];
        }
    }
    return std::nullopt;
}

/**
 * @brief Indique si une pièce du catalogue est un arbre ou la tuile « au hasard ».
 * @param pieceId Identifiant de la pièce.
 * @return Vrai pour decor.tree_<essence> et decor.tree_random.
 */
bool isTreePiece(std::string_view pieceId) noexcept {
    return pieceId == kRandomTreePieceId || treeSpeciesOf(pieceId).has_value();
}

/**
 * @brief Compose l'identifiant d'un modèle de partie d'arbre.
 * @param species Essence connue.
 * @param variant Variante, de 0 à kTreeVariantCount - 1 (bornée sinon).
 * @param part Partie voulue.
 * @return Identifiant tree_<essence>_<variante>_<partie>, nom du GLB sans extension.
 */
std::string treeModelId(TreeSpecies species, std::size_t variant, TreePart part) {
    const auto partIndex = std::min(static_cast<std::size_t>(part), kPartNames.size() - 1);
    std::string id{"tree_"};
    id += treeTraits(species).key;
    id += '_';
    id += kVariantLetters[std::min(variant, kVariantLetters.size() - 1)];
    id += '_';
    id += kPartNames[partIndex];
    return id;
}

/**
 * @brief Tire la variété d'un arbre de sa graine.
 * @param species Essence de l'arbre, mêlée à la graine pour décorréler les essences.
 * @param seed Graine de l'arbre, sauvegardée avec le circuit.
 * @return Variété bornée : même graine et même essence, même arbre.
 */
TreeShape treeShape(TreeSpecies species, std::uint32_t seed) noexcept {
    const std::uint64_t base =
        core::splitMix64(static_cast<std::uint64_t>(seed) ^
                         (kSpeciesSalt * (static_cast<std::uint64_t>(species) + 1U)));
    // Tirages indépendants : chaque grandeur hache la base avec son propre rang.
    const auto draw = [base](std::uint64_t rank) { return core::hash01(base + rank); };
    constexpr double kTurn = 2.0 * std::numbers::pi;
    TreeShape shape;
    shape.variant =
        std::min(static_cast<std::size_t>(draw(0) * kTreeVariantCount), kTreeVariantCount - 1);
    shape.height = lerp(kMinTreeHeight, kMaxTreeHeight, draw(1));
    shape.spread = lerp(kMinTreeSpread, kMaxTreeSpread, draw(2));
    // Inclinaison au carré : la plupart des arbres restent presque droits.
    const double lean = draw(3);
    shape.tilt = kMaxTreeTilt * lean * lean;
    shape.tiltHeading = kTurn * draw(4);
    shape.yaw = kTurn * draw(5);
    shape.shade = 2.0 * draw(6) - 1.0;
    shape.phase = draw(7);
    shape.swayPhase = kTurn * draw(8);
    return shape;
}

/**
 * @brief Donne le vert d'été d'un arbre : celui de son essence, nuancé par sa graine.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @return Couleur bornée à [0, 1].
 */
TreeColor summerLeaves(TreeSpecies species, const TreeShape &shape) noexcept {
    const auto &base = treeTraits(species).summer;
    const double shade = std::clamp(shape.shade, -1.0, 1.0);
    // Nuance positive : plus clair et plus jaune ; négative : plus sombre et un peu bleuté.
    return {core::clamp01(base.red * (1.0 + 0.22 * shade)),
            core::clamp01(base.green * (1.0 + 0.1 * shade)),
            core::clamp01(base.blue * (1.0 - 0.12 * shade))};
}

/**
 * @brief Donne l'aspect d'été d'un arbre : feuillage plein à son vert nuancé, fruits mûrs du
 *        fruitier et du buisson, ni fleur ni neige ni tapis.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @return Aspect borné.
 */
TreeLook summerLook(TreeSpecies species, const TreeShape &shape) noexcept {
    TreeLook look;
    look.leafColor = summerLeaves(species, shape);
    look.fruit = treeTraits(species).flowering ? 1.0 : 0.0;
    look.carpetColor = look.leafColor;
    return look;
}

/**
 * @brief Tire la graine suivante d'une suite reproductible (pose, pinceau à forêt).
 * @param state État de la suite, avancé à chaque tirage.
 * @return Graine sur 32 bits.
 */
std::uint32_t nextTreeSeed(std::uint64_t &state) noexcept {
    state += 0x9E3779B97F4A7C15ULL;
    return static_cast<std::uint32_t>(core::splitMix64(state) >> 32U);
}

} // namespace tinytracks::world
