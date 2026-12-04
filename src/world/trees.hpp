/**
 * @file trees.hpp
 * @brief Déclare les arbres posables (N4) : essences et leurs modèles, graine d'un arbre et
 *        variété qu'elle donne (variante, hauteur, ampleur, inclinaison, rotation, nuance),
 *        aspect selon la saison, balancement dans le vent et feuilles ou pétales qui tombent,
 *        sans dépendance au rendu.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** @brief Éléments vivants du monde (météo, guirlandes, feux, passages à niveau), sans rendu. */
namespace tinytracks::world {

/** @brief Essence d'un arbre posé, dans l'ordre du générateur art/prototypes/decor/trees.py. */
enum class TreeSpecies : std::uint8_t {
    /** @brief Chêne rond. */
    Oak,
    /** @brief Bouleau élancé au tronc blanc. */
    Birch,
    /** @brief Peuplier en fuseau. */
    Poplar,
    /** @brief Arbre fruitier : fleurs au printemps, pommes l'été. */
    Fruit,
    /** @brief Sapin, persistant. */
    Fir,
    /** @brief Pin parasol, persistant. */
    UmbrellaPine,
    /** @brief Buisson bas : petites fleurs au printemps, baies l'été. */
    Bush,
};

/** @brief Nombre d'essences, buisson compris. */
inline constexpr std::size_t kTreeSpeciesCount{7};
/** @brief Nombre de variantes de forme exportées pour chaque essence (a, b, c). */
inline constexpr std::size_t kTreeVariantCount{3};

/** @brief Partie d'un arbre exportée dans son propre modèle, dans l'ordre du générateur. */
enum class TreePart : std::uint8_t {
    /** @brief Tronc, branches et rameaux. */
    Wood,
    /** @brief Feuillage clair, teinté par instance. */
    Leaves,
    /** @brief Fleurs (fruitier et buisson). */
    Blossom,
    /** @brief Fruits ou baies (fruitier et buisson). */
    Fruit,
    /** @brief Neige posée sur les branches ou le feuillage. */
    Snow,
};

/** @brief Nombre de parties d'un arbre. */
inline constexpr std::size_t kTreePartCount{5};

/** @brief Identifiant catalogue de la tuile « au hasard », qui pose une essence tirée. */
inline constexpr std::string_view kRandomTreePieceId{"decor.tree_random"};
/** @brief Identifiant du modèle commun du tapis de feuilles, posé au pied des feuillus. */
inline constexpr std::string_view kLeafCarpetModelId{"tree_leaf_carpet"};

/** @brief Plus petit facteur de hauteur donné par une graine. */
inline constexpr double kMinTreeHeight{0.85};
/** @brief Plus grand facteur de hauteur donné par une graine. */
inline constexpr double kMaxTreeHeight{1.2};
/** @brief Plus petit facteur d'ampleur (largeur du houppier) donné par une graine. */
inline constexpr double kMinTreeSpread{0.85};
/** @brief Plus grand facteur d'ampleur donné par une graine. */
inline constexpr double kMaxTreeSpread{1.2};
/** @brief Plus forte inclinaison d'un arbre donnée par une graine, en radians (4 degrés). */
inline constexpr double kMaxTreeTilt{0.07};
/**
 * @brief Étendue du décalage d'un arbre dans le passage des saisons, en saisons : chaque arbre
 *        vit la saison avec jusqu'à un dixième d'année (0,2 saison) d'avance ou de retard, tiré
 *        de sa graine, d'où un fondu arbre par arbre. Les transitions occupent ±0,25 saison
 *        autour de chaque changement : au milieu d'une saison figée, tous les arbres en ont
 *        l'aspect complet.
 */
inline constexpr double kTreeSeasonSpread{0.4};
/** @brief Nombre maximal de feuilles ou pétales qui tombent d'un même arbre à la fois. */
inline constexpr std::size_t kMaxFallingPerTree{3};
/** @brief Nombre maximal de feuilles ou pétales qui tombent dans tout le monde à la fois. */
inline constexpr std::size_t kMaxFallingLeaves{360};

/** @brief Couleur linéaire simple, composantes de 0 à 1. */
struct TreeColor {
    /** @brief Composante rouge, de 0 à 1. */
    double red{};
    /** @brief Composante verte, de 0 à 1. */
    double green{};
    /** @brief Composante bleue, de 0 à 1. */
    double blue{};
};

/** @brief Caractères d'une essence : nom stable, pièce du catalogue et ce qu'elle porte. */
struct TreeTraits {
    /** @brief Nom ASCII stable de l'essence, utilisé par les noms de modèles (oak, birch...). */
    std::string_view key;
    /** @brief Identifiant de la pièce du catalogue (decor.tree_<nom>). */
    std::string_view pieceId;
    /** @brief Vrai pour un persistant (sapin, pin parasol), qui garde son feuillage l'hiver. */
    bool evergreen{};
    /** @brief Vrai si l'essence fleurit et porte des fruits (fruitier, buisson). */
    bool flowering{};
    /** @brief Vert d'été de l'essence, avant la nuance propre à chaque arbre. */
    TreeColor summer{};
    /** @brief Teinte d'automne de l'essence (feuillus), avant la nuance propre à chaque arbre. */
    TreeColor autumn{};
    /** @brief Bas du houppier au facteur de hauteur 1, en unités du monde au-dessus du pied. */
    double crownLow{};
    /** @brief Haut du houppier au facteur de hauteur 1, en unités du monde au-dessus du pied. */
    double crownHigh{};
    /** @brief Rayon du houppier au facteur d'ampleur 1, en unités du monde. */
    double crownRadius{};
    /** @brief Souplesse dans le vent, de 0 (raide) à 1 (feuillu élancé). */
    double suppleness{};
};

/** @brief Variété d'un arbre tirée de sa graine, de façon déterministe. */
struct TreeShape {
    /** @brief Variante de forme, de 0 à kTreeVariantCount - 1 (modèle partagé). */
    std::size_t variant{};
    /** @brief Facteur de hauteur, de kMinTreeHeight à kMaxTreeHeight. */
    double height{1.0};
    /** @brief Facteur d'ampleur horizontale, de kMinTreeSpread à kMaxTreeSpread. */
    double spread{1.0};
    /** @brief Inclinaison du tronc, de 0 à kMaxTreeTilt radians. */
    double tilt{};
    /** @brief Direction de l'inclinaison au sol, de 0 à 2 pi radians. */
    double tiltHeading{};
    /** @brief Rotation propre autour de la verticale, de 0 à 2 pi radians, ajoutée au cap. */
    double yaw{};
    /** @brief Nuance du feuillage, de -1 (plus sombre et bleuté) à 1 (plus clair et jaune). */
    double shade{};
    /** @brief Décalage de l'arbre dans le passage des saisons, de 0 à 1 (N4.4). */
    double phase{};
    /** @brief Phase du balancement dans le vent, de 0 à 2 pi radians (N4.4). */
    double swayPhase{};
};

/** @brief Aspect d'un arbre à un instant : teintes et part de chacune de ses parties. */
struct TreeLook {
    /** @brief Teinte du feuillage. */
    TreeColor leafColor{};
    /** @brief Part du feuillage, de 0 (tombé) à 1 (plein). */
    double leaves{1.0};
    /** @brief Part des fleurs, de 0 à 1. */
    double blossom{};
    /** @brief Part des fruits, de 0 à 1. */
    double fruit{};
    /** @brief Neige posée, de 0 à 1. */
    double snow{};
    /** @brief Tapis de feuilles au pied, de 0 à 1. */
    double carpet{};
    /** @brief Teinte du tapis de feuilles. */
    TreeColor carpetColor{};
    /** @brief Chute des feuilles d'automne, de 0 (aucune) à 1 (pleine chute). */
    double leafFall{};
    /** @brief Envol des pétales du printemps (fruitier et buisson), de 0 à 1. */
    double petalFall{};
};

/** @brief Balancement d'un arbre dans le vent : inclinaison du tronc en radians. */
struct TreeSway {
    /** @brief Inclinaison vers +X, en radians. */
    double x{};
    /** @brief Inclinaison vers +Z, en radians. */
    double z{};
};

/** @brief Arbre qui laisse tomber des feuilles ou des pétales, placé dans le monde. */
struct FallingSource {
    /** @brief Abscisse monde du pied de l'arbre. */
    double x{};
    /** @brief Hauteur monde du pied de l'arbre (sol sous l'arbre). */
    double y{};
    /** @brief Ordonnée monde (Z) du pied de l'arbre. */
    double z{};
    /** @brief Essence de l'arbre. */
    TreeSpecies species{};
    /** @brief Graine de l'arbre : place et rythme de chaque chute. */
    std::uint32_t seed{};
    /** @brief Variété de l'arbre (taille du houppier). */
    TreeShape shape{};
    /** @brief Aspect courant : chute, teinte du feuillage. */
    TreeLook look{};
};

/** @brief Feuille ou pétale qui tombe, à dessiner. */
struct FallingLeaf {
    /** @brief Abscisse monde. */
    double x{};
    /** @brief Hauteur monde. */
    double y{};
    /** @brief Ordonnée monde (Z). */
    double z{};
    /** @brief Couleur. */
    TreeColor color{};
    /** @brief Rotation de la feuille autour de la verticale, en radians (elle virevolte). */
    double spin{};
    /** @brief Demi-longueur de la feuille, en unités du monde. */
    double size{};
};

/**
 * @brief Liste les essences dans l'ordre du jeu.
 * @param none Aucun paramètre.
 * @return Les kTreeSpeciesCount essences, du chêne au buisson.
 */
[[nodiscard]] std::span<const TreeSpecies> treeSpeciesList() noexcept;

/**
 * @brief Donne les caractères d'une essence.
 * @param species Essence connue.
 * @return Caractères constants de l'essence.
 */
[[nodiscard]] const TreeTraits &treeTraits(TreeSpecies species) noexcept;

/**
 * @brief Retrouve l'essence d'une pièce du catalogue.
 * @param pieceId Identifiant de la pièce (decor.tree_<nom>).
 * @return Essence de l'arbre, ou absence pour toute autre pièce (tuile « au hasard » comprise).
 */
[[nodiscard]] std::optional<TreeSpecies> treeSpeciesOf(std::string_view pieceId) noexcept;

/**
 * @brief Indique si une pièce du catalogue est un arbre ou la tuile « au hasard ».
 * @param pieceId Identifiant de la pièce.
 * @return Vrai pour decor.tree_<essence> et decor.tree_random.
 */
[[nodiscard]] bool isTreePiece(std::string_view pieceId) noexcept;

/**
 * @brief Compose l'identifiant d'un modèle de partie d'arbre.
 * @param species Essence connue.
 * @param variant Variante, de 0 à kTreeVariantCount - 1 (bornée sinon).
 * @param part Partie voulue.
 * @return Identifiant tree_<essence>_<variante>_<partie>, nom du GLB sans extension.
 */
[[nodiscard]] std::string treeModelId(TreeSpecies species, std::size_t variant, TreePart part);

/**
 * @brief Tire la variété d'un arbre de sa graine.
 * @param species Essence de l'arbre, mêlée à la graine pour décorréler les essences.
 * @param seed Graine de l'arbre, sauvegardée avec le circuit.
 * @return Variété bornée : même graine et même essence, même arbre.
 */
[[nodiscard]] TreeShape treeShape(TreeSpecies species, std::uint32_t seed) noexcept;

/**
 * @brief Donne le vert d'été d'un arbre : celui de son essence, nuancé par sa graine.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @return Couleur bornée à [0, 1].
 */
[[nodiscard]] TreeColor summerLeaves(TreeSpecies species, const TreeShape &shape) noexcept;

/**
 * @brief Donne l'aspect d'été d'un arbre : feuillage plein à son vert nuancé, fruits mûrs du
 *        fruitier et du buisson, ni fleur ni neige ni tapis.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @return Aspect borné.
 */
[[nodiscard]] TreeLook summerLook(TreeSpecies species, const TreeShape &shape) noexcept;

/**
 * @brief Donne la teinte d'automne d'un feuillu : celle de son essence, tirée vers le jaune
 *        ou le roux selon la nuance de sa graine.
 * @param species Essence de l'arbre.
 * @param shape Variété tirée de sa graine.
 * @return Couleur bornée à [0, 1].
 */
[[nodiscard]] TreeColor autumnLeaves(TreeSpecies species, const TreeShape &shape) noexcept;

/**
 * @brief Donne la position de l'année vécue par un arbre, décalée selon sa graine.
 * @param shape Variété tirée de sa graine (décalage phase).
 * @param seasonPosition Position de l'année du monde, en saisons (voir SeasonClock).
 * @return Position décalée d'au plus kTreeSeasonSpread / 2, ramenée dans [0, 4).
 */
[[nodiscard]] double treeSeasonPosition(const TreeShape &shape, double seasonPosition) noexcept;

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
[[nodiscard]] TreeLook seasonalLook(TreeSpecies species, const TreeShape &shape,
                                    double seasonPosition) noexcept;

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
[[nodiscard]] TreeSway treeSway(TreeSpecies species, const TreeShape &shape, double windX,
                                double windZ, double seconds) noexcept;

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
                         std::vector<FallingLeaf> &leaves);

/**
 * @brief Tire la graine suivante d'une suite reproductible (pose, pinceau à forêt).
 * @param state État de la suite, avancé à chaque tirage.
 * @return Graine sur 32 bits.
 */
[[nodiscard]] std::uint32_t nextTreeSeed(std::uint64_t &state) noexcept;

/**
 * @brief Choisit l'essence posée par la tuile « au hasard » pour une graine, à parts égales.
 * @param seed Graine de l'arbre qui sera posé.
 * @return Essence tirée, indépendante de la variété que la même graine donne ensuite.
 */
[[nodiscard]] TreeSpecies randomTreeSpecies(std::uint32_t seed) noexcept;

} // namespace tinytracks::world
