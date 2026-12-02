/**
 * @file port_reference.hpp
 * @brief Déclare la référence stable d'un port d'une instance posée, sans dépendre du catalogue.
 */
#pragma once

#include "core/identifiers.hpp"

#include <string>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/** @brief Référence stable d'un port appartenant à une instance. */
struct PortReference {
    /** @brief Instance propriétaire. */
    core::InstanceId rail;
    /** @brief Identifiant local du port dans sa définition. */
    std::string port;
};

} // namespace tinytracks::railway
