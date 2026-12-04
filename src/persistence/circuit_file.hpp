/**
 * @file circuit_file.hpp
 * @brief Déclare le fichier de circuit versionné (P7.A) : pièces posées et leurs ponts,
 *        aiguillages, train et guirlandes, leur lecture stricte, leur capture depuis le jeu et leur
 *        restauration transactionnelle.
 *
 * Le document est un JSON UTF-8 sans BOM, propriétés en snake_case, indenté de quatre espaces :
 *
 * - `format_version` : entier, kCircuitFormatVersion ;
 * - `rails` : tableau d'objets `id` (identifiant d'instance, chaîne décimale non nulle), `type`
 *   (identifiant catalogue), `x_millionths` et `z_millionths` (position du pivot en millionièmes
 *   d'unité, 1 unité = 64 mm, X/Z au sol), `heading` (cap en 32es de tour, 0 à 31),
 *   `altitude_plates` (altitude en plaques de 0,05 unité) et `bridged` (booléen, rail habillé
 *   d'un pont) ;
 * - `turnouts` : positions commandées des aiguillages hors voie directe, objets `rail` (chaîne
 *   décimale d'un rail du fichier) et `position` (`straight` ou `diverging`) ;
 * - `train` (facultatif) : le train à l'arrêt, objet `rail`, `route` (indice de route de la
 *   pièce), `direction` (`forward` ou `reverse`), `distance` (unités depuis le début de la route
 *   dans ce sens), `wagons` (0 à simulation::kMaxWagons), `held_routes` (routes couvertes par
 *   le train, objets `rail` et `route`, qui gardent sa branche sur un aiguillage pris en talon)
 *   et `locomotive` (facultatif depuis N2.5 : `diesel` ou `steam`, toujours écrit ; absent, la
 *   locomotive est la diesel, comme dans les fichiers antérieurs ; toute autre valeur est
 *   refusée) ;
 * - `garlands` (facultatif, P8.A1) : effets des guirlandes des décors lumineux hors du mode
 *   automatique, objets `decor` (chaîne décimale d'un décor du fichier) et `mode` (rainbow,
 *   chase, twinkle, breathe, alternate ou auto).
 *
 * Les identifiants du fichier ne servent qu'à relier ses éléments entre eux : la restauration
 * repose les rails dans l'ordre du fichier et leur attribue de nouveaux identifiants.
 */
#pragma once

#include "railway/altitude.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/route_geometry.hpp"
#include "railway/turnout_board.hpp"
#include "simulation/train.hpp"
#include "world/garland.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Persistance versionnée des circuits : document JSON et stockage, sans moteur. */
namespace tinytracks::persistence {

/** @brief Version du format de fichier de circuit écrite et seule acceptée en lecture. */
inline constexpr int kCircuitFormatVersion{1};
/** @brief Taille maximale d'un fichier de circuit accepté, en octets (1 Mio). */
inline constexpr std::size_t kMaxCircuitBytes{1024U * 1024U};
/** @brief Clé de stockage du circuit enregistré, distincte de celle des réglages. */
inline constexpr std::string_view kCircuitStorageKey{"circuit"};

/** @brief Pièce posée du fichier (rail, route ou décor), en unités entières du format. */
struct SavedRail {
    /** @brief Identifiant d'instance dans le fichier, non nul. */
    std::uint64_t id{};
    /** @brief Identifiant du type dans le catalogue. */
    std::string type;
    /** @brief Abscisse du pivot, en millionièmes d'unité. */
    std::int64_t x{};
    /** @brief Ordonnée au sol du pivot, en millionièmes d'unité. */
    std::int64_t z{};
    /** @brief Cap en 32es de tour, de 0 à 31. */
    unsigned heading{};
    /** @brief Altitude en plaques. */
    railway::Plates altitude{};
    /** @brief Vrai si le rail est habillé d'un pont. */
    bool bridged{};
};

/** @brief Position commandée d'un aiguillage du fichier. */
struct SavedTurnout {
    /** @brief Identifiant, dans le fichier, du rail aiguillage. */
    std::uint64_t rail{};
    /** @brief Position commandée. */
    railway::TurnoutPosition position{railway::TurnoutPosition::Straight};
};

/** @brief Route couverte par le train, dans le fichier. */
struct SavedRoute {
    /** @brief Identifiant, dans le fichier, du rail parcouru. */
    std::uint64_t rail{};
    /** @brief Indice de la route dans les routes de la pièce. */
    std::size_t route{};
};

/** @brief Train à l'arrêt du fichier : curseur du centre de la locomotive et wagons. */
struct SavedTrain {
    /** @brief Identifiant, dans le fichier, du rail qui porte le centre de la locomotive. */
    std::uint64_t rail{};
    /** @brief Indice de la route dans les routes de la pièce. */
    std::size_t route{};
    /** @brief Sens de parcours de la route. */
    railway::TravelDirection direction{railway::TravelDirection::Forward};
    /** @brief Distance depuis le début de la route dans ce sens, en unités. */
    double distance{};
    /** @brief Nombre de wagons attelés. */
    std::size_t wagons{};
    /** @brief Routes couvertes par le train, de l'arrière vers l'avant. */
    std::vector<SavedRoute> held;
    /** @brief Locomotive de tête ; la diesel quand le fichier ne la précise pas (N2.5). */
    simulation::LocomotiveKind locomotive{simulation::LocomotiveKind::Diesel};
};

/** @brief Effet de la guirlande d'un décor lumineux, dans le fichier. */
struct SavedGarland {
    /** @brief Identifiant, dans le fichier, du décor. */
    std::uint64_t decor{};
    /** @brief Effet choisi par le joueur. */
    world::GarlandMode mode{world::GarlandMode::Auto};
};

/** @brief Contenu d'un fichier de circuit, sans référence au moteur ni au rendu. */
struct CircuitFile {
    /** @brief Pièces posées, dans l'ordre de pose. */
    std::vector<SavedRail> rails;
    /** @brief Aiguillages hors voie directe. */
    std::vector<SavedTurnout> turnouts;
    /** @brief Train à l'arrêt, ou absence. */
    std::optional<SavedTrain> train;
    /** @brief Effets des guirlandes hors du mode automatique. */
    std::vector<SavedGarland> garlands;
};

/** @brief Motifs de refus d'un fichier de circuit. */
enum class CircuitErrorCode : std::uint8_t {
    /** @brief Document plus grand que kMaxCircuitBytes. */
    TooLarge,
    /** @brief JSON invalide, BOM ou clé dupliquée. */
    Syntax,
    /** @brief Racine ou élément qui n'est pas un objet. */
    NotObject,
    /** @brief format_version absente ou différente de kCircuitFormatVersion. */
    UnsupportedVersion,
    /** @brief Propriété inconnue. */
    UnknownField,
    /** @brief Propriété obligatoire absente. */
    MissingField,
    /** @brief Propriété du mauvais type JSON. */
    WrongType,
    /** @brief Valeur hors de son domaine (taille, nombre non fini, cap, altitude, nom). */
    OutOfRange,
    /** @brief Identifiant de rail ou référence d'aiguillage en double. */
    DuplicateId,
    /** @brief Référence à un rail absent du fichier. */
    MissingReference,
    /** @brief Type absent du catalogue. */
    UnknownType,
    /** @brief Pose refusée : hors du plateau, pose en double ou capacité dépassée. */
    InvalidRail,
    /** @brief Pont sur un rail qui ne peut pas en porter (pente, pièce, trop bas). */
    InvalidBridge,
    /** @brief Position d'aiguillage sur une pièce qui n'est pas un aiguillage. */
    NotATurnout,
    /** @brief Train hors de la voie ou qui ne tient pas sur la voie. */
    InvalidTrain,
    /** @brief Effet de guirlande sur une pièce qui n'est pas un décor lumineux. */
    NotADecor,
    /** @brief Raccords du circuit incohérents. */
    InvalidNetwork,
};

/** @brief Refus typé d'un fichier de circuit, sans effet sur la partie en cours. */
struct CircuitError {
    /** @brief Motif du refus. */
    CircuitErrorCode code{CircuitErrorCode::Syntax};
    /** @brief Propriété ou élément en cause, pour le diagnostic ; vide si sans objet. */
    std::string field;
};

/**
 * @brief Écrit un fichier de circuit au format versionné.
 * @param file Contenu à écrire.
 * @return Document JSON UTF-8 sans BOM, indenté de quatre espaces, terminé par un saut de ligne.
 */
[[nodiscard]] std::string serializeCircuit(const CircuitFile &file);

/**
 * @brief Lit un fichier de circuit en validation stricte, sans catalogue.
 * @param text Document JSON UTF-8, au plus kMaxCircuitBytes octets.
 * @return Contenu, ou refus typé (syntaxe, version, champs, domaines, identifiants, références).
 */
[[nodiscard]] std::expected<CircuitFile, CircuitError> parseCircuit(std::string_view text);

/**
 * @brief Capture l'état du jeu à enregistrer : rails, aiguillages hors voie directe, train et
 *        effets des guirlandes.
 * @param rails Rails posés.
 * @param turnouts Positions commandées des aiguillages (une transition compte pour sa cible).
 * @param train Train, ou nullptr ; il est enregistré à l'arrêt s'il tient dans le format
 *        (fitsCircuitFile), sinon le fichier n'a pas de train.
 * @param garlands Effets des guirlandes par décor ; seuls ceux hors du mode automatique et dont
 *        le décor est posé sont enregistrés.
 * @return Contenu du fichier ; les identifiants du fichier sont ceux des instances.
 */
[[nodiscard]] CircuitFile
captureCircuit(const railway::PlacedRailList &rails, const railway::TurnoutBoard &turnouts,
               const simulation::Train *train,
               std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands =
                   std::span<const std::pair<core::InstanceId, world::GarlandMode>>());

/**
 * @brief Indique si un convoi tient dans le format de fichier actuel (un seul train) : une
 *        locomotive en tête tournée vers l'avant, suivie d'au plus kMaxWagons wagons
 *        porte-conteneurs dans le même sens. Les autres convois (wagons de N3.2, wagons garés,
 *        plusieurs trains) seront enregistrés avec N3.7.
 * @param train Convoi à enregistrer.
 * @return Vrai si writeCircuit peut l'écrire sans rien perdre.
 */
[[nodiscard]] bool fitsCircuitFile(const simulation::Train &train) noexcept;

/** @brief Circuit reconstruit et entièrement validé, prêt à remplacer la partie en cours. */
struct RestoredCircuit {
    /** @brief Rails reposés dans l'ordre du fichier, avec de nouveaux identifiants. */
    railway::PlacedRailList rails;
    /** @brief Positions commandées des aiguillages, par nouvel identifiant. */
    std::vector<std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts;
    /** @brief Train reconstruit à l'arrêt, ou absence. */
    std::optional<simulation::Train> train;
    /** @brief Effets des guirlandes, par nouvel identifiant de décor. */
    std::vector<std::pair<core::InstanceId, world::GarlandMode>> garlands;
};

/**
 * @brief Reconstruit un circuit lu, en transaction : rien n'est rendu tant que tout n'est pas
 *        valide (types, poses, ponts, aiguillages, raccords, train).
 * @param file Contenu lu par parseCircuit.
 * @param catalog Catalogue des pièces du jeu.
 * @return Circuit prêt à l'emploi, ou refus typé.
 */
[[nodiscard]] std::expected<RestoredCircuit, CircuitError>
restoreCircuit(const CircuitFile &file, const railway::RailCatalog &catalog);

} // namespace tinytracks::persistence
