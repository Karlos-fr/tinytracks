/**
 * @file rail_network.hpp
 * @brief Déclare le graphe simple des ports et routes des pièces posées (rails et routes).
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/port_reference.hpp"
#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Nature d'une arête du graphe ferroviaire. */
enum class RailEdgeKind : std::uint8_t {
    /** @brief Route interne définie par le catalogue. */
    Internal,
    /** @brief Raccord entre deux instances distinctes. */
    External,
};

/** @brief Arête réciproque entre deux ports. */
struct RailEdge {
    /**
     * @brief Port de départ : from de la route pour une arête interne, port du rail posé en
     *        premier pour un raccord externe.
     */
    PortReference first;
    /** @brief Port d'arrivée : to de la route, ou port de l'autre rail du raccord. */
    PortReference second;
    /** @brief Nature interne ou externe de l'arête. */
    RailEdgeKind kind{};
    /** @brief Identifiant de route pour une arête interne, vide sinon. */
    std::string route;
    /** @brief État d'aiguillage requis, vide pour un raccord externe. */
    std::string state;
};

/** @brief Erreurs de reconstruction du graphe depuis les données métier. */
enum class RailNetworkError : std::uint8_t {
    /** @brief Type placé absent du catalogue. */
    MissingType,
    /** @brief Port ou route du catalogue incohérent. */
    InvalidPort,
    /** @brief Un port rencontrerait plusieurs voisins externes. */
    AmbiguousConnection,
};

/** @brief Graphe plat reconstruit, sans ownership des rails ni du catalogue. */
struct RailNetwork {
    /** @brief Routes internes et raccords externes dans un ordre déterministe. */
    std::vector<RailEdge> edges;

    /**
     * @brief Compte les raccords entre instances ; point d'inspection des tests de circuits.
     * @param none Aucun paramètre.
     * @return Nombre d'arêtes externes réciproques.
     */
    [[nodiscard]] std::size_t externalCount() const noexcept;
};

/**
 * @brief Reconstruit toutes les routes et connexions par recherche linéaire des ports.
 * @param catalog Catalogue validé partagé avec les modèles.
 * @param rails Liste actuelle des instances.
 * @return Graphe complet ou erreur d'exclusivité/cohérence.
 */
[[nodiscard]] std::expected<RailNetwork, RailNetworkError>
buildRailNetwork(const RailCatalog &catalog, const PlacedRailList &rails);

} // namespace tinytracks::railway
