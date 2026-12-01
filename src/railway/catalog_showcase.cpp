/**
 * @file catalog_showcase.cpp
 * @brief Assemble la présentation des quatre références V4 par leurs ports.
 */
#include "catalog_showcase.hpp"

#include <algorithm>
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

/** @brief Ordre qui montre une droite, une courbe et les deux aiguillages V4. */
constexpr std::array kShowcasePieces{
    ShowcasePiece{"rail.straight_2", "exit"},
    ShowcasePiece{"rail.curve_r72_45", "exit"},
    ShowcasePiece{"rail.turnout_r40_right", "diverging"},
    ShowcasePiece{"rail.turnout_r104_right", "straight"},
};

/**
 * @brief Recherche une définition par son identifiant stable.
 * @param catalog Catalogue validé à parcourir linéairement.
 * @param id Identifiant exact de la définition.
 * @return Pointeur non propriétaire ou nullptr.
 */
[[nodiscard]] const tinytracks::railway::CatalogPiece *
findPiece(const tinytracks::railway::RailCatalog &catalog, std::string_view id) noexcept {
    const auto piece =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    return piece == catalog.pieces.end() ? nullptr : &*piece;
}

/**
 * @brief Recherche un port nommé dans une définition.
 * @param piece Définition valide à parcourir.
 * @param id Identifiant exact du port.
 * @return Pointeur non propriétaire ou nullptr.
 */
[[nodiscard]] const tinytracks::railway::CatalogPort *
findPort(const tinytracks::railway::CatalogPiece &piece, std::string_view id) noexcept {
    const auto port = std::ranges::find(piece.ports, id, &tinytracks::railway::CatalogPort::id);
    return port == piece.ports.end() ? nullptr : &*port;
}

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Assemble droit, courbe, R40 et R104 en utilisant uniquement leurs ports catalogue.
 * @param catalog Catalogue validé qui fournit géométrie et identifiants stables.
 * @return Liste de quatre rails raccordés ou erreur de cohérence.
 */
std::expected<PlacedRailList, CatalogShowcaseError>
makeCatalogShowcase(const RailCatalog &catalog) {
    PlacedRailList rails;
    auto pose = makeRailPose({-4.0, 3.0}, 0, 0);
    if (!pose) {
        return std::unexpected(CatalogShowcaseError::InvalidGeometry);
    }
    for (std::size_t index = 0; index < kShowcasePieces.size(); ++index) {
        const auto *piece = findPiece(catalog, kShowcasePieces[index].type);
        if (piece == nullptr) {
            return std::unexpected(CatalogShowcaseError::MissingPiece);
        }
        if (!rails.add(core::TypeId{piece->id}, *pose)) {
            return std::unexpected(CatalogShowcaseError::PlacementRejected);
        }
        if (index + 1 == kShowcasePieces.size()) {
            continue;
        }
        const auto *output = findPort(*piece, kShowcasePieces[index].output);
        const auto *next = findPiece(catalog, kShowcasePieces[index + 1].type);
        const auto *entry = next == nullptr ? nullptr : findPort(*next, "entry");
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
