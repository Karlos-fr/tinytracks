/**
 * @file require_value.hpp
 * @brief Extrait une valeur facultative en donnant un diagnostic si elle manque.
 */
#pragma once

#include <expected>
#include <optional>
#include <stdexcept>
#include <utility>

/** @brief Outils communs aux tests du cœur. */
namespace tinytracks::testing {

/**
 * @brief Extrait le résultat d'une opération qui doit réussir dans le test.
 * @tparam T Type du résultat facultatif.
 * @param result Résultat à vérifier avant extraction.
 * @param message Diagnostic technique si le résultat est absent.
 * @return Valeur contenue dans le résultat.
 * @throws std::runtime_error Si le résultat est absent.
 */
template <typename T> T requireValue(std::optional<T> result, const char *message) {
    if (!result) {
        throw std::runtime_error(message);
    }
    return std::move(*result);
}

/**
 * @brief Extrait la valeur d'un résultat métier qui doit réussir dans le test.
 * @tparam T Type de la valeur attendue.
 * @tparam E Type de l'erreur métier ignorée après vérification.
 * @param result Résultat à vérifier avant extraction.
 * @param message Diagnostic technique si le résultat contient une erreur.
 * @return Valeur contenue dans le résultat.
 * @throws std::runtime_error Si le résultat contient une erreur.
 */
template <typename T, typename E> T requireValue(std::expected<T, E> result, const char *message) {
    if (!result) {
        throw std::runtime_error(message);
    }
    return std::move(*result);
}

} // namespace tinytracks::testing
