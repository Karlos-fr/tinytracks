/**
 * @file rail_network_test.cpp
 * @brief Recette sans GPU de la géométrie du kit R40 : cercle, voies parallèles et croisement.
 */
#include "railway/rail_network.hpp"
#include "require_value.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

/** @brief Extraction vérifiée des résultats attendus du graphe. */
using tinytracks::testing::requireValue;

/** @brief Tolérance de position en unités, supérieure à la quantification des poses. */
constexpr double kTolerance{1e-5};

/**
 * @brief Arrête la recette si une propriété est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Recherche une définition du catalogue réel.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant demandé.
 * @return Référence à la définition trouvée.
 */
const tinytracks::railway::CatalogPiece &piece(const tinytracks::railway::RailCatalog &catalog,
                                               std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    if (found == catalog.pieces.end()) {
        throw std::runtime_error("piece missing");
    }
    return *found;
}

/**
 * @brief Ajoute seize courbes R40 de 22,5 degrés et vérifie que le cercle se referme.
 * @param catalog Catalogue réel.
 * @param rails Liste recevant le cercle.
 * @return Aucun (void).
 */
void addClosedCircle(const tinytracks::railway::RailCatalog &catalog,
                     tinytracks::railway::PlacedRailList &rails) {
    using namespace tinytracks;
    const auto &curve = piece(catalog, "rail.curve_r40");
    auto pose = requireValue(railway::makeRailPose({-30.0, 0.0}, 0, 0), "circle start");
    const auto firstEntry =
        requireValue(railway::positionPort(curve.ports[0].geometry, pose), "first entry");
    for (int index = 0; index < 16; ++index) {
        require(rails.add(core::TypeId{curve.id}, pose).has_value(), "curve add");
        const auto output =
            requireValue(railway::positionPort(curve.ports[1].geometry, pose), "curve output");
        if (index == 15) {
            require(railway::portsMeet(output, firstEntry), "sixteen R40 curves do not close");
        } else {
            pose =
                requireValue(railway::snapRailPose(curve.ports[0].geometry, output), "next curve");
        }
    }
}

/**
 * @brief Pose un aiguillage, un droit sur sa voie directe et une courbe inverse sur sa branche.
 *
 * La courbe ramène la branche parallèle à la voie directe, comme un évitement. L'écart
 * attendu vaut la sortie déviée plus la flèche d'une courbe R40.
 * @param catalog Catalogue réel.
 * @param rails Liste recevant la dérivation.
 * @param turnoutId Aiguillage gauche ou droit à poser.
 * @param origin Position X de l'entrée de l'aiguillage, à Z = 20.
 * @return Aucun (void).
 */
void addSiding(const tinytracks::railway::RailCatalog &catalog,
               tinytracks::railway::PlacedRailList &rails, std::string_view turnoutId,
               double origin) {
    using namespace tinytracks;
    const auto &turnout = piece(catalog, turnoutId);
    const auto &straight = piece(catalog, "rail.straight");
    const auto &curve = piece(catalog, "rail.curve_r40");
    const auto turnoutPose = requireValue(railway::makeRailPose({origin, 20.0}, 0, 0), "turnout");
    require(rails.add(core::TypeId{turnout.id}, turnoutPose).has_value(), "turnout add");
    const auto direct =
        requireValue(railway::positionPort(turnout.ports[1].geometry, turnoutPose), "direct");
    const auto straightPose =
        requireValue(railway::snapRailPose(straight.ports[0].geometry, direct), "straight snap");
    require(rails.add(core::TypeId{straight.id}, straightPose).has_value(), "straight add");
    const auto diverging =
        requireValue(railway::positionPort(turnout.ports[2].geometry, turnoutPose), "diverging");
    // La courbe tourne à droite de son entrée vers sa sortie : on la raccorde par sa sortie
    // pour revenir vers la gauche après un aiguillage droit, et par son entrée sinon.
    const double side = turnout.ports[2].geometry.point.x < 0 ? -1.0 : 1.0;
    const std::size_t joined = side > 0 ? 1 : 0;
    const auto curvePose =
        requireValue(railway::snapRailPose(curve.ports[joined].geometry, diverging), "curve snap");
    require(rails.add(core::TypeId{curve.id}, curvePose).has_value(), "curve add");
    const auto parallel = requireValue(
        railway::positionPort(curve.ports[1 - joined].geometry, curvePose), "parallel end");
    const double expected =
        side * (std::abs(turnout.ports[2].geometry.point.x) + curve.ports[1].geometry.point.x);
    require(parallel.heading == direct.heading, "siding is not parallel to the direct track");
    require(std::abs(parallel.point.x - direct.point.x - expected) < kTolerance,
            "unexpected siding spacing");
}

/**
 * @brief Pose un croisement et un droit sur chacun de ses quatre ports.
 * @param catalog Catalogue réel.
 * @param rails Liste recevant le croisement.
 * @return Identifiant de l'instance du croisement.
 */
tinytracks::core::InstanceId addCrossing(const tinytracks::railway::RailCatalog &catalog,
                                         tinytracks::railway::PlacedRailList &rails) {
    using namespace tinytracks;
    const auto &crossing = piece(catalog, "rail.crossing_90");
    const auto &straight = piece(catalog, "rail.straight");
    const auto pose = requireValue(railway::makeRailPose({30.0, -20.0}, 0, 0), "crossing");
    const auto id = requireValue(rails.add(core::TypeId{crossing.id}, pose), "crossing add");
    for (const auto &port : crossing.ports) {
        const auto target =
            requireValue(railway::positionPort(port.geometry, pose), "crossing port");
        const auto arm =
            requireValue(railway::snapRailPose(straight.ports[0].geometry, target), "arm snap");
        require(rails.add(core::TypeId{straight.id}, arm).has_value(), "arm add");
    }
    return id;
}

/**
 * @brief Vérifie que le croisement relie entry à exit et west à east, sans autre route.
 * @param network Graphe reconstruit.
 * @param crossing Instance du croisement.
 * @return Aucun (void).
 */
void checkCrossingRoutes(const tinytracks::railway::RailNetwork &network,
                         tinytracks::core::InstanceId crossing) {
    using tinytracks::railway::RailEdgeKind;
    std::size_t routes = 0;
    for (const auto &edge : network.edges) {
        if (edge.kind != RailEdgeKind::Internal || edge.first.rail != crossing) {
            continue;
        }
        ++routes;
        const bool main = edge.first.port == "entry" && edge.second.port == "exit";
        const bool across = edge.first.port == "west" && edge.second.port == "east";
        require((main || across) && edge.state == "always", "unexpected crossing route");
    }
    require(routes == 2, "crossing must expose exactly two independent routes");
}

} // namespace

/**
 * @brief Construit cercle, évitements gauche et droit et croisement, puis vérifie le graphe.
 * @param argc Nombre d'arguments.
 * @param argv Chemin du catalogue en premier argument.
 * @return Zéro si la géométrie et le graphe sont conformes.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        std::ifstream stream(argv[1], std::ios::binary);
        require(stream.good(), "catalog not found");
        const std::string source(std::istreambuf_iterator<char>{stream}, {});
        const auto catalog = tinytracks::railway::parseRailCatalog(source);
        tinytracks::railway::PlacedRailList rails;
        addClosedCircle(catalog, rails);
        addSiding(catalog, rails, "rail.turnout_r40_right", 10.0);
        addSiding(catalog, rails, "rail.turnout_r40_left", 20.0);
        const auto crossing = addCrossing(catalog, rails);
        const auto network =
            requireValue(tinytracks::railway::buildRailNetwork(catalog, rails), "network build");
        // 16 courbes + 2 × (aiguillage, droit, courbe) + croisement et ses 4 bras.
        require(rails.size() == 27, "unexpected rail count");
        // 16 raccords du cercle, 2 × 2 pour les évitements, 4 pour le croisement.
        require(network.externalCount() == 24, "missing or duplicate external connection");
        // 16 + 2 × (2 + 1 + 1) + 2 + 4 routes internes.
        require(network.edges.size() == 24 + 30, "internal routes missing");
        checkCrossingRoutes(network, crossing);
        std::cout << "R40 circle, parallel sidings and 90-degree crossing: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
