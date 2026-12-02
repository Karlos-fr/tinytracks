/**
 * @file rail_editor.hpp
 * @brief Déclare la validation des aperçus, aimantations et sélections de rails.
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/** @brief Motifs de refus d'un aperçu de pose. */
enum class RailEditError : std::uint8_t {
    /** @brief Type absent du catalogue. */
    UnknownType,
    /** @brief Pose invalide ou hors du plateau. */
    InvalidPose,
    /** @brief Port proche mais incompatible avec la rotation demandée. */
    IncompatiblePort,
    /** @brief Empreinte superposée à une pièce non raccordée. */
    Overlap,
};

/** @brief Pose validée et éventuelle instance à laquelle elle est aimantée. */
struct PlacementCandidate {
    /** @brief Pose finale, éventuellement corrigée par aimantation. */
    RailPose pose;
    /** @brief Rail raccordé, absent pour une pose libre. */
    std::optional<core::InstanceId> snappedTo;
};

/** @brief Distance maximale entre le pointeur et un port libre pour l'aimantation intelligente. */
inline constexpr double kMagnetRadius{1.0};

/** @brief Port d'une pièce posée sans raccord externe, repéré près du pointeur. */
struct FreePort {
    /** @brief Instance propriétaire et identifiant local du port. */
    PortReference reference;
    /** @brief Port absolu dans le monde (position, tangente sortante, niveau). */
    RailPort geometry;
    /** @brief Distance horizontale entre le pointeur et le port, en unités du monde. */
    double distance{};
};

/** @brief Raccord possible de la pièce active sur un port libre (une « variante »). */
struct MagnetOption {
    /** @brief Port de la pièce active aligné sur le port libre (entry, exit, diverging...). */
    std::string localPort;
    /** @brief Pose validée et instance raccordée. */
    PlacementCandidate placement;
    /** @brief Centre de l'empreinte de la pièce ainsi posée, en unités du monde. */
    RailPoint center;
};

/**
 * @brief Calcule le centre approximatif (moyenne des sommets) de l'empreinte d'une pièce posée.
 * @param piece Définition contenant l'empreinte locale.
 * @param pose Pose valide de l'instance.
 * @return Centre X/Z en unités du monde ; le pivot si l'empreinte est vide.
 */
[[nodiscard]] RailPoint footprintCenter(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Énumère les ports sans raccord externe situés dans un rayon autour d'un point.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste ; un port qui y figure dans une arête
 *        externe est considéré comme raccordé.
 * @param point Point X/Z du pointeur, en unités du monde.
 * @param radius Rayon de recherche en unités du monde.
 * @return Ports libres triés par distance croissante, puis par ordre de pose et de catalogue.
 */
[[nodiscard]] std::vector<FreePort> findFreePorts(const RailCatalog &catalog,
                                                  const PlacedRailList &rails,
                                                  const RailNetwork &network, RailPoint point,
                                                  double radius);

/**
 * @brief Énumère les raccords valides d'un type de pièce sur un port libre.
 *
 * Chaque port de la pièce est aligné sur le port libre par snapRailPose. Sont écartées les poses
 * dont le pivot sort du plateau, celles dont un port rencontrerait plusieurs ports ou un port déjà
 * raccordé (connexion ambiguë), et celles qui chevauchent une pièce à laquelle elles ne sont pas
 * raccordées. Les variantes géométriquement identiques (pièce symétrique) ne sont gardées qu'une
 * fois. L'ordre suit celui des ports de la pièce dans le catalogue : il est donc stable.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste.
 * @param type Identifiant du type de la pièce active.
 * @param target Port libre visé.
 * @return Variantes valides dans l'ordre du catalogue, éventuellement vide.
 */
[[nodiscard]] std::vector<MagnetOption>
magnetOptions(const RailCatalog &catalog, const PlacedRailList &rails, const RailNetwork &network,
              const core::TypeId &type, const FreePort &target);

/**
 * @brief Valide une pose et l'aimante au port libre compatible le plus proche.
 *
 * Depuis P4.E1, l'éditeur consulte d'abord l'aimantation intelligente (findFreePorts puis
 * magnetOptions). Cette fonction reste le repli d'une pose libre : elle valide la pose demandée
 * et conserve l'aimantation fine historique (kSnapDistance) d'un port de la pièce déjà presque
 * aligné, utile lorsque le pointeur est loin du port libre mais la pièce bien orientée.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param type Identifiant du type à prévisualiser.
 * @param desired Pose libre demandée par le pointeur et la rotation courante.
 * @return Pose finale autorisée ou motif de refus.
 */
[[nodiscard]] std::expected<PlacementCandidate, RailEditError>
preparePlacement(const RailCatalog &catalog, const PlacedRailList &rails, const core::TypeId &type,
                 RailPose desired);

/**
 * @brief Recherche le dernier rail dont l'empreinte contient un point du plateau.
 * @param catalog Catalogue partagé contenant les empreintes locales.
 * @param rails Liste actuelle des rails posés.
 * @param point Point X/Z en unités du monde.
 * @return Identifiant de l'instance sélectionnée ou absence.
 */
[[nodiscard]] std::optional<core::InstanceId>
findRailAt(const RailCatalog &catalog, const PlacedRailList &rails, RailPoint point);

} // namespace tinytracks::railway
