/**
 * @file trees.cpp
 * @brief Implémente les essences d'arbres, leurs modèles, la variété tirée de la graine, l'aspect
 *        selon la saison, le balancement dans le vent et les feuilles qui tombent.
 */
#include "world/trees.hpp"

#include "core/math_utils.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

using tinytracks::world::TreeColor;
using tinytracks::world::TreeSpecies;
using tinytracks::world::TreeTraits;

/** @brief Essences dans l'ordre du jeu. */
constexpr std::array<TreeSpecies, tinytracks::world::kTreeSpeciesCount> kSpecies{
    TreeSpecies::Oak, TreeSpecies::Birch,        TreeSpecies::Poplar, TreeSpecies::Fruit,
    TreeSpecies::Fir, TreeSpecies::UmbrellaPine, TreeSpecies::Bush};

/**
 * @brief Caractères de chaque essence, dans l'ordre de kSpecies : houppiers mesurés sur les
 *        modèles exportés par art/prototypes/decor/trees.py (moyenne des trois variantes).
 */
constexpr std::array<TreeTraits, tinytracks::world::kTreeSpeciesCount> kTraits{{
    {"oak",
     "decor.tree_oak",
     false,
     false,
     {0.30, 0.56, 0.24},
     {0.80, 0.42, 0.13},
     1.7,
     3.5,
     1.3,
     0.7},
    {"birch",
     "decor.tree_birch",
     false,
     false,
     {0.46, 0.68, 0.28},
     {0.92, 0.74, 0.20},
     1.4,
     4.1,
     0.7,
     1.0},
    {"poplar",
     "decor.tree_poplar",
     false,
     false,
     {0.33, 0.58, 0.25},
     {0.90, 0.70, 0.18},
     0.65,
     4.2,
     0.6,
     0.8},
    {"fruit",
     "decor.tree_fruit",
     false,
     true,
     {0.38, 0.64, 0.28},
     {0.86, 0.40, 0.14},
     1.2,
     2.3,
     1.0,
     0.7},
    {"fir",
     "decor.tree_fir",
     true,
     false,
     {0.17, 0.42, 0.24},
     {0.17, 0.42, 0.24},
     0.4,
     3.0,
     1.0,
     0.45},
    {"umbrella_pine",
     "decor.tree_umbrella_pine",
     true,
     false,
     {0.25, 0.48, 0.24},
     {0.25, 0.48, 0.24},
     2.7,
     3.4,
     1.6,
     0.5},
    {"bush",
     "decor.tree_bush",
     false,
     true,
     {0.30, 0.55, 0.25},
     {0.78, 0.22, 0.12},
     0.05,
     0.8,
     0.6,
     0.35},
}};

/** @brief Point d'une courbe annuelle : valeur à une position de l'année. */
struct SeasonKey {
    /** @brief Position dans l'année, en saisons, de 0 à 4 (croissante dans une courbe). */
    double at{};
    /** @brief Valeur à cette position. */
    double value{};
};

/** @brief Part du feuillage d'un feuillu : bourgeons en fin d'hiver, chute en fin d'automne. */
constexpr std::array<SeasonKey, 4> kLeafKeys{{{0.25, 1.0}, {2.75, 1.0}, {3.25, 0.0}, {3.75, 0.0}}};
/** @brief Poids du vert d'été dans la teinte d'un feuillu. */
constexpr std::array<SeasonKey, 4> kSummerKeys{
    {{0.75, 0.0}, {1.25, 1.0}, {1.75, 1.0}, {2.25, 0.0}}};
/** @brief Poids de la teinte d'automne dans la teinte d'un feuillu. */
constexpr std::array<SeasonKey, 4> kAutumnKeys{{{1.75, 0.0}, {2.25, 1.0}, {3.5, 1.0}, {3.75, 0.0}}};
/** @brief Part des fleurs (fruitier, buisson) : en fin d'hiver et au printemps. */
constexpr std::array<SeasonKey, 4> kBlossomKeys{{{0.2, 1.0}, {0.7, 1.0}, {1.05, 0.0}, {3.9, 0.0}}};
/** @brief Part des fruits : de l'été au début de l'automne. */
constexpr std::array<SeasonKey, 4> kFruitKeys{{{0.95, 0.0}, {1.28, 1.0}, {2.4, 1.0}, {2.8, 0.0}}};
/** @brief Tapis de feuilles au pied : il s'épaissit en automne et disparaît au cœur de l'hiver. */
constexpr std::array<SeasonKey, 4> kCarpetKeys{{{1.85, 0.0}, {2.7, 1.0}, {3.1, 1.0}, {3.3, 0.0}}};
/** @brief Neige de saison sur les branches ou le feuillage. */
constexpr std::array<SeasonKey, 4> kSnowKeys{{{0.1, 0.0}, {2.95, 0.0}, {3.25, 1.0}, {3.8, 1.0}}};
/** @brief Chute des feuilles d'automne. */
constexpr std::array<SeasonKey, 5> kLeafFallKeys{
    {{1.9, 0.0}, {2.35, 0.6}, {2.8, 1.0}, {3.2, 1.0}, {3.35, 0.0}}};
/** @brief Envol des pétales, plus fort quand les fleurs passent. */
constexpr std::array<SeasonKey, 4> kPetalKeys{{{0.2, 0.0}, {0.55, 0.5}, {0.85, 1.0}, {1.05, 0.0}}};

/** @brief Vert tendre vers lequel tire le feuillage de printemps. */
constexpr TreeColor kTenderGreen{0.60, 0.80, 0.34};
/** @brief Jaune vers lequel tire un feuillage d'automne de nuance claire. */
constexpr TreeColor kAutumnYellow{0.93, 0.72, 0.20};
/** @brief Roux vers lequel tire un feuillage d'automne de nuance sombre. */
constexpr TreeColor kAutumnRusset{0.62, 0.26, 0.12};
/** @brief Pétale blanc. */
constexpr TreeColor kPetalWhite{0.98, 0.96, 0.94};
/** @brief Pétale rose. */
constexpr TreeColor kPetalPink{0.97, 0.72, 0.80};
/** @brief Sel des chutes de feuilles, mêlé à la graine de l'arbre. */
constexpr std::uint64_t kFallSalt{0x51ED2705A3C9E4B1ULL};

/**
 * @brief Évalue une courbe annuelle cyclique, avec un fondu doux (smoothstep) entre deux points.
 * @param keys Points triés par position croissante dans [0, 4).
 * @param position Position de l'année, dans [0, 4).
 * @return Valeur interpolée.
 */
double evaluateKeys(std::span<const SeasonKey> keys, double position) noexcept {
    constexpr double kYear = 4.0;
    std::size_t previous = keys.size() - 1;
    double previousAt = keys.back().at - kYear;
    for (std::size_t index = 0; index < keys.size(); ++index) {
        if (keys[index].at <= position) {
            previous = index;
            previousAt = keys[index].at;
        }
    }
    const std::size_t next = (previous + 1) % keys.size();
    double nextAt = keys[next].at;
    if (nextAt <= previousAt) {
        nextAt += kYear;
    }
    const double t = std::clamp((position - previousAt) / (nextAt - previousAt), 0.0, 1.0);
    const double smooth = t * t * (3.0 - 2.0 * t);
    return keys[previous].value + (keys[next].value - keys[previous].value) * smooth;
}

/**
 * @brief Mélange deux couleurs.
 * @param from Couleur pour amount = 0.
 * @param to Couleur pour amount = 1.
 * @param amount Part de la seconde couleur, bornée à [0, 1].
 * @return Couleur mélangée.
 */
TreeColor mixColor(const TreeColor &from, const TreeColor &to, double amount) noexcept {
    const double t = std::clamp(amount, 0.0, 1.0);
    return {from.red + (to.red - from.red) * t, from.green + (to.green - from.green) * t,
            from.blue + (to.blue - from.blue) * t};
}

/**
 * @brief Multiplie une couleur et la borne à [0, 1].
 * @param color Couleur de départ.
 * @param factor Facteur appliqué aux trois composantes.
 * @return Couleur assombrie ou éclaircie.
 */
TreeColor scaleColor(const TreeColor &color, double factor) noexcept {
    return {std::clamp(color.red * factor, 0.0, 1.0), std::clamp(color.green * factor, 0.0, 1.0),
            std::clamp(color.blue * factor, 0.0, 1.0)};
}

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
 * @brief Donne la teinte d'automne d'un feuillu : celle de son essence, tirée vers le jaune
 *        ou le roux selon la nuance de sa graine.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @return Couleur bornée à [0, 1].
 */
TreeColor autumnLeaves(TreeSpecies species, const TreeShape &shape) noexcept {
    const auto &base = treeTraits(species).autumn;
    const double shade = std::clamp(shape.shade, -1.0, 1.0);
    return shade >= 0.0 ? mixColor(base, kAutumnYellow, 0.55 * shade)
                        : mixColor(base, kAutumnRusset, -0.55 * shade);
}

/**
 * @brief Donne la position de l'année vécue par un arbre, décalée selon sa graine.
 * @param shape Variété tirée de sa graine (décalage phase).
 * @param seasonPosition Position de l'année du monde, en saisons (voir SeasonClock).
 * @return Position décalée d'au plus kTreeSeasonSpread / 2, ramenée dans [0, 4).
 */
double treeSeasonPosition(const TreeShape &shape, double seasonPosition) noexcept {
    constexpr double kYear = 4.0;
    if (!std::isfinite(seasonPosition)) {
        seasonPosition = 1.5;
    }
    const double phase = std::clamp(shape.phase, 0.0, 1.0);
    double position = std::fmod(seasonPosition + kTreeSeasonSpread * (phase - 0.5), kYear);
    if (position < 0.0) {
        position += kYear;
    }
    return position >= kYear ? 0.0 : position;
}

/**
 * @brief Donne l'aspect d'un arbre à une position de l'année : printemps vert tendre et fleurs,
 *        été dense et fruits, automne orangé avec chute et tapis de feuilles, hiver nu (feuillus)
 *        ou poudré de neige (persistants), avec des fondus aux changements de saison.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @param seasonPosition Position de l'année du monde ; le décalage propre de l'arbre est
 *        appliqué ici.
 * @return Aspect borné ; la neige de saison s'entend sans la neige de la météo.
 */
TreeLook seasonalLook(TreeSpecies species, const TreeShape &shape, double seasonPosition) noexcept {
    const auto &traits = treeTraits(species);
    const double position = treeSeasonPosition(shape, seasonPosition);
    const auto summer = summerLeaves(species, shape);
    const auto tender = mixColor(summer, kTenderGreen, 0.5);
    TreeLook look;
    look.snow = evaluateKeys(kSnowKeys, position);
    if (traits.evergreen) {
        // Persistant : feuillage toujours plein, un peu plus clair au printemps et plus sombre
        // et bleuté sous la neige.
        const double spring =
            1.0 - evaluateKeys(kSummerKeys, position) - evaluateKeys(kAutumnKeys, position);
        auto color = mixColor(summer, tender, 0.2 * std::clamp(spring, 0.0, 1.0));
        const TreeColor winter{summer.red * 0.82, summer.green * 0.86,
                               std::min(1.0, summer.blue * 1.08)};
        look.leafColor = mixColor(color, winter, look.snow);
        look.carpetColor = look.leafColor;
        return look;
    }
    const auto autumn = autumnLeaves(species, shape);
    const double summerWeight = evaluateKeys(kSummerKeys, position);
    const double autumnWeight = evaluateKeys(kAutumnKeys, position);
    const double springWeight = std::clamp(1.0 - summerWeight - autumnWeight, 0.0, 1.0);
    const double total = springWeight + summerWeight + autumnWeight;
    look.leafColor = {
        (tender.red * springWeight + summer.red * summerWeight + autumn.red * autumnWeight) / total,
        (tender.green * springWeight + summer.green * summerWeight + autumn.green * autumnWeight) /
            total,
        (tender.blue * springWeight + summer.blue * summerWeight + autumn.blue * autumnWeight) /
            total};
    look.leaves = evaluateKeys(kLeafKeys, position);
    look.carpet = evaluateKeys(kCarpetKeys, position);
    // Tapis un peu plus sombre que le feuillage et mêlé au vert du plateau, pour qu'il se pose.
    look.carpetColor = mixColor(scaleColor(autumn, 0.8), {0.55, 0.62, 0.36}, 0.25);
    look.leafFall = std::min(look.leaves + 0.25, 1.0) * evaluateKeys(kLeafFallKeys, position);
    if (traits.flowering) {
        look.blossom = evaluateKeys(kBlossomKeys, position);
        look.fruit = evaluateKeys(kFruitKeys, position);
        look.petalFall = evaluateKeys(kPetalKeys, position);
    }
    return look;
}

/**
 * @brief Donne le balancement d'un arbre dans le vent : penché dans le sens du vent et oscillant
 *        doucement, plus pour un feuillu élancé que pour un sapin ou un buisson.
 * @param species Essence de l'arbre (souplesse).
 * @param shape Variété tirée de sa graine (phase et rythme propres).
 * @param windX Vent vers +X, en unités par seconde (WeatherState).
 * @param windZ Vent vers +Z, en unités par seconde.
 * @param seconds Temps d'animation, en secondes.
 * @return Inclinaison bornée à 0,08 radian ; nulle sans vent ou pour des valeurs non finies.
 */
TreeSway treeSway(TreeSpecies species, const TreeShape &shape, double windX, double windZ,
                  double seconds) noexcept {
    constexpr double kMaxSway = 0.08;
    const double wind = std::hypot(windX, windZ);
    if (!std::isfinite(wind) || !std::isfinite(seconds) || wind < 1e-6) {
        return {};
    }
    const double reach = wind * treeTraits(species).suppleness;
    // Rythme propre (0,7 à 1,2 Hz) : deux arbres voisins ne battent pas la mesure ensemble.
    const double rate = 2.0 * std::numbers::pi * (0.7 + 0.5 * std::clamp(shape.phase, 0.0, 1.0));
    const double along = reach * (0.0045 + 0.0035 * std::sin(rate * seconds + shape.swayPhase));
    const double across = reach * 0.0015 * std::sin(1.7 * rate * seconds + 2.0 * shape.swayPhase);
    const double dirX = windX / wind;
    const double dirZ = windZ / wind;
    TreeSway sway{dirX * along - dirZ * across, dirZ * along + dirX * across};
    const double magnitude = std::hypot(sway.x, sway.z);
    if (magnitude > kMaxSway) {
        sway.x *= kMaxSway / magnitude;
        sway.z *= kMaxSway / magnitude;
    }
    return sway;
}

/**
 * @brief Ajoute les feuilles ou pétales qui tombent d'un arbre à un instant : chaque chute part
 *        d'un point du houppier tiré de la graine et du cycle, descend jusqu'au sol en dérivant
 *        avec le vent, puis recommence ailleurs ; sans état, donc reproductible.
 * @param source Arbre placé dans le monde, avec son aspect courant.
 * @param seconds Temps d'animation, en secondes.
 * @param windX Vent vers +X, en unités par seconde.
 * @param windZ Vent vers +Z, en unités par seconde.
 * @param leaves Liste complétée, sans dépasser kMaxFallingLeaves éléments.
 * @return Aucun (void).
 */
void appendFallingLeaves(const FallingSource &source, double seconds, double windX, double windZ,
                         std::vector<FallingLeaf> &leaves) {
    const bool petals = source.look.petalFall > source.look.leafFall;
    // Les pétales restent rares (« quelques pétales qui volent »).
    const double intensity = petals ? 0.6 * source.look.petalFall : source.look.leafFall;
    if (!(intensity > 0.01) || !std::isfinite(seconds) || !std::isfinite(windX) ||
        !std::isfinite(windZ)) {
        return;
    }
    const auto &traits = treeTraits(source.species);
    constexpr double kTurn = 2.0 * std::numbers::pi;
    for (std::size_t slot = 0; slot < kMaxFallingPerTree; ++slot) {
        if (leaves.size() >= kMaxFallingLeaves) {
            return;
        }
        const std::uint64_t base = core::splitMix64(
            static_cast<std::uint64_t>(source.seed) * kMaxFallingPerTree + slot + kFallSalt);
        const double period = 4.0 + 3.0 * core::hash01(base + 1U);
        const double cycle = (seconds + core::hash01(base + 2U) * period) / period;
        const double round = std::floor(cycle);
        const double progress = cycle - round;
        // Chaque cycle tire un nouveau départ ; une partie seulement des chutes est active,
        // d'autant plus que l'intensité est forte.
        const std::uint64_t fall =
            core::splitMix64(base ^ (static_cast<std::uint64_t>(static_cast<std::int64_t>(round)) *
                                     0x9E3779B97F4A7C15ULL));
        if (core::hash01(fall) >= intensity) {
            continue;
        }
        const double angle = kTurn * core::hash01(fall + 2U);
        const double radius =
            traits.crownRadius * source.shape.spread * 0.85 * std::sqrt(core::hash01(fall + 1U));
        const double start =
            source.y +
            source.shape.height *
                (traits.crownLow + (traits.crownHigh - traits.crownLow) * core::hash01(fall + 3U));
        const double ground = source.y + 0.02;
        // Dérive avec le vent et léger battement d'aile pendant la descente.
        const double drift = 0.09 * progress * period;
        const double flutter = 0.12 * progress * std::sin(seconds * 2.6 + angle * 3.0);
        FallingLeaf leaf;
        leaf.x = source.x + radius * std::cos(angle) + windX * drift + flutter * std::cos(angle);
        leaf.z = source.z + radius * std::sin(angle) + windZ * drift + flutter * std::sin(angle);
        leaf.y = start + (ground - start) * progress;
        leaf.spin = angle + seconds * (1.5 + 2.0 * core::hash01(fall + 4U));
        const double pick = core::hash01(fall + 5U);
        if (petals) {
            leaf.color = pick < 0.5 ? kPetalWhite : kPetalPink;
            leaf.size = 0.045;
        } else {
            leaf.color = scaleColor(source.look.leafColor, 0.85 + 0.3 * pick);
            leaf.size = 0.065;
        }
        leaves.push_back(leaf);
    }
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

/**
 * @brief Choisit l'essence posée par la tuile « au hasard » pour une graine, à parts égales.
 * @param seed Graine de l'arbre qui sera posé.
 * @return Essence tirée, indépendante de la variété que la même graine donne ensuite.
 */
TreeSpecies randomTreeSpecies(std::uint32_t seed) noexcept {
    constexpr std::uint64_t kRandomSalt{0xD1B54A32D192ED03ULL};
    const auto index = static_cast<std::size_t>(
        core::hash01(core::splitMix64(static_cast<std::uint64_t>(seed) ^ kRandomSalt)) *
        static_cast<double>(kTreeSpeciesCount));
    return kSpecies[std::min(index, kTreeSpeciesCount - 1)];
}

} // namespace tinytracks::world
