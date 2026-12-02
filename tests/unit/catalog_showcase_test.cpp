/**
 * @file catalog_showcase_test.cpp
 * @brief Recette sans GPU du raccordement de la présentation P2.B.
 */
#include "railway/catalog_showcase.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

/** @brief Extraction vérifiée des résultats attendus de la présentation. */
using tinytracks::testing::requireValue;

/**
 * @brief Arrête la recette si une propriété du circuit est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique en cas d'échec.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Recherche une définition dans le catalogue de test.
 * @param catalog Catalogue validé à parcourir.
 * @param id Identifiant stable attendu.
 * @return Référence à la définition trouvée.
 * @throws std::runtime_error Si la définition est absente.
 */
const tinytracks::railway::CatalogPiece &
requirePiece(const tinytracks::railway::RailCatalog &catalog, std::string_view id) {
    const auto piece =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    if (piece == catalog.pieces.end()) {
        throw std::runtime_error("showcase piece missing");
    }
    return *piece;
}

/**
 * @brief Recherche un port dans une définition de test.
 * @param piece Définition valide à parcourir.
 * @param id Identifiant stable attendu.
 * @return Référence au port trouvé.
 * @throws std::runtime_error Si le port est absent.
 */
const tinytracks::railway::CatalogPort &requirePort(const tinytracks::railway::CatalogPiece &piece,
                                                    std::string_view id) {
    const auto port = std::ranges::find(piece.ports, id, &tinytracks::railway::CatalogPort::id);
    if (port == piece.ports.end()) {
        throw std::runtime_error("showcase port missing");
    }
    return *port;
}

/**
 * @brief Vérifie l'ordre, les identifiants et les quatre raccords exacts de la chaîne.
 * @param catalog Catalogue réel chargé depuis les assets.
 * @return Aucun (void).
 */
void checkShowcase(const tinytracks::railway::RailCatalog &catalog) {
    using namespace tinytracks::railway;
    const auto rails = requireValue(makeCatalogShowcase(catalog), "catalog showcase");
    constexpr std::array types{"rail.straight", "rail.curve_r40", "rail.turnout_r40_right",
                               "rail.crossing_90", "rail.turnout_r40_left"};
    constexpr std::array outputs{"exit", "exit", "straight", "exit"};
    require(rails.size() == types.size(), "showcase size");
    for (std::size_t index = 0; index < types.size(); ++index) {
        require(rails.rails()[index].id.value == index + 1 &&
                    rails.rails()[index].type.value == types[index],
                "showcase order or identifier");
        if (index + 1 == types.size()) {
            continue;
        }
        const auto &current = requirePiece(catalog, types[index]);
        const auto &next = requirePiece(catalog, types[index + 1]);
        const auto first = requireValue(
            positionPort(requirePort(current, outputs[index]).geometry, rails.rails()[index].pose),
            "showcase output");
        const auto second = requireValue(
            positionPort(requirePort(next, "entry").geometry, rails.rails()[index + 1].pose),
            "showcase entry");
        require(portsMeet(first, second), "showcase disconnected");
    }
}

} // namespace

/**
 * @brief Charge le vrai catalogue et exécute la recette de présentation.
 * @param argc Nombre d'arguments de commande.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si les cinq pièces et leurs raccords sont valides.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        auto catalog = tinytracks::railway::parseRailCatalog(source);
        checkShowcase(catalog);
        // Retire une pièce de la présentation (la rampe, dernière du catalogue, n'en fait pas
        // partie).
        std::erase_if(catalog.pieces, [](const tinytracks::railway::CatalogPiece &piece) {
            return piece.id == "rail.crossing_90";
        });
        require(tinytracks::railway::makeCatalogShowcase(catalog).error() ==
                    tinytracks::railway::CatalogShowcaseError::MissingPiece,
                "incomplete catalog accepted");
        std::cout << "Five catalog models and four exact joins: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
