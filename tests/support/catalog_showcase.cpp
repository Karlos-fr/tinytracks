/**
 * @file catalog_showcase.cpp
 * @brief Assemble, pour les tests, la chaîne de présentation de cinq pièces par leurs ports.
 */
#include "support/catalog_showcase.hpp"

#include <array>
#include <string_view>
#include <utility>

namespace {

/** @brief Référence de catalogue et port de sortie utilisés dans la chaîne de présentation. */
struct ShowcasePiece {
    /** @brief Identifiant stable de la définition. */
    std::string_view type;
    /** @brief Port à raccorder à l'entrée de la pièce suivante. */
    std::string_view output;
};

/** @brief Ordre qui montre le droit, la courbe, les deux aiguillages et le croisement. */
constexpr std::array kShowcasePieces{
    ShowcasePiece{"rail.straight", "exit"},
    ShowcasePiece{"rail.curve_r40", "exit"},
    ShowcasePiece{"rail.turnout_r40_right", "straight"},
    ShowcasePiece{"rail.crossing_90", "exit"},
    ShowcasePiece{"rail.turnout_r40_left", "straight"},
};

} // namespace

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/**
 * @brief Assemble cinq pièces du catalogue (droit, courbe R40, deux aiguillages, croisement) en
 *        utilisant uniquement leurs ports catalogue.
 * @param catalog Catalogue validé qui fournit géométrie et identifiants stables.
 * @return Liste de cinq rails raccordés ou erreur de cohérence.
 */
std::expected<PlacedRailList, CatalogShowcaseError>
makeCatalogShowcase(const RailCatalog &catalog) {
    PlacedRailList rails;
    // La chaîne d'environ 14 unités part vers -Z ; ce départ la place à droite du menu.
    auto pose = makeRailPose({2.5, 5.5}, 0, 0);
    if (!pose) {
        return std::unexpected(CatalogShowcaseError::InvalidGeometry);
    }
    for (std::size_t index = 0; index < kShowcasePieces.size(); ++index) {
        const auto *piece = findCatalogPiece(catalog, kShowcasePieces[index].type);
        if (piece == nullptr) {
            return std::unexpected(CatalogShowcaseError::MissingPiece);
        }
        if (!rails.add(core::TypeId{piece->id}, *pose)) {
            return std::unexpected(CatalogShowcaseError::PlacementRejected);
        }
        if (index + 1 == kShowcasePieces.size()) {
            continue;
        }
        const auto *output = findCatalogPort(*piece, kShowcasePieces[index].output);
        const auto *next = findCatalogPiece(catalog, kShowcasePieces[index + 1].type);
        const auto *entry = next == nullptr ? nullptr : findCatalogPort(*next, "entry");
        if (output == nullptr || next == nullptr || entry == nullptr) {
            return std::unexpected(next == nullptr ? CatalogShowcaseError::MissingPiece
                                                   : CatalogShowcaseError::MissingPort);
        }
        const auto target = positionPort(output->geometry, *pose);
        if (!target) {
            return std::unexpected(CatalogShowcaseError::InvalidGeometry);
        }
        pose = snapRailPose(entry->geometry, *target);
        if (!pose) {
            return std::unexpected(CatalogShowcaseError::InvalidGeometry);
        }
    }
    return rails;
}

} // namespace tinytracks::railway
