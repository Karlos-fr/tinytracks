/**
 * @file rail_network.hpp
 * @brief Déclare le graphe simple des ports et routes des rails posés.
 */
#pragma once

#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/** @brief Référence stable d'un port appartenant à une instance. */
struct PortReference {
    /** @brief Instance propriétaire. */
    core::InstanceId rail;
    /** @brief Identifiant local du port dans sa définition. */
    std::string port;
};

/** @brief Nature d'une arête du graphe ferroviaire. */
enum class RailEdgeKind : std::uint8_t {
    /** @brief Route interne définie par le catalogue. */
    Internal,
    /** @brief Raccord entre deux instances distinctes. */
    External,
};

/** @brief Arête réciproque entre deux ports. */
struct RailEdge {
    /** @brief Première extrémité. */
    PortReference first;
    /** @brief Seconde extrémité. */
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
     * @brief Compte les raccords entre instances.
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
