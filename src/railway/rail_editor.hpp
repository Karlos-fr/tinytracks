/**
 * @file rail_editor.hpp
 * @brief Déclare la validation des aperçus, aimantations et sélections de rails.
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>
#include <optional>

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

/**
 * @brief Valide une pose et l'aimante au port libre compatible le plus proche.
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
