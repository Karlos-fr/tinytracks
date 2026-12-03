/**
 * @file host_services.hpp
 * @brief Ensemble de services possédés par un lanceur et indépendants du rendu.
 */
#pragma once

#include "platform/common/services.hpp"

#include <memory>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Services dont la durée de vie suit celle de la session. */
struct HostServices {
    /** @brief Accès aux ressources distribuées. */
    std::unique_ptr<IResources> resources;
    /** @brief Accès au stockage utilisateur, éventuellement indisponible. */
    std::unique_ptr<IStorage> storage;
};

/**
 * @brief Construit les services propres à l'hôte après son initialisation.
 * @param none Aucun paramètre.
 * @return Services disponibles ; un pointeur nul indique une capacité indisponible.
 */
[[nodiscard]] HostServices makeHostServices();

} // namespace tinytracks::platform
