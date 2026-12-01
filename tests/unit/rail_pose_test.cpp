/**
 * @file rail_pose_test.cpp
 * @brief Recette des raccords obliques, des boucles et des zones couvertes.
 */
#include "railway/rail_pose.hpp"
#include "require_value.hpp"

#include <iostream>
#include <stdexcept>

namespace {
/** @brief Extraction vérifiée des résultats facultatifs de recette. */
using tinytracks::testing::requireValue;

/**
 * @brief Arrête la recette si une condition échoue.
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
 * @brief Vérifie la transformation inverse pour chaque couple de tangentes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkSnap() {
    using namespace tinytracks::railway;
    for (unsigned a = 0; a < 32; ++a) {
        for (unsigned b = 0; b < 32; ++b) {
            const RailPort local{{.817085860776, -2.052619766709}, 1, a};
            const RailPort target{{-15.499987, 15.620014}, 3, b};
            const auto pose = requireValue(snapRailPose(local, target), "inverse snap");
            const auto actual = requireValue(positionPort(local, pose), "snapped port");
            require(portsMeet(actual, target) && pose.level == 2, "inverse port alignment");
            require(std::hypot(actual.point.x - target.point.x, actual.point.z - target.point.z) <
                        0.000001,
                    "quantization error exceeds one micron");
        }
    }
    RailPort a{{0, 0}, 0, 0};
    RailPort b{{0, 0}, 0, 16};
    require(portsMeet(a, b), "opposing headings");
    b.point.x = kJoinTolerance * .99;
    require(portsMeet(a, b), "within tolerance");
    b.point.z = kJoinTolerance * .99;
    require(!portsMeet(a, b), "euclidean gap outside tolerance");
    b = {{0, 0}, 1, 16};
    require(!portsMeet(a, b), "different levels");
    b = {{0, 0}, 0, 15};
    require(!portsMeet(a, b), "different headings");
    b = {{0, 0}, 0, 16, 361};
    require(!portsMeet(a, b) && !snapRailPose(a, b), "different gauge");
    require(!makeRailPose({kPoseLimit + 1, 0}, 0, 0), "pivot limit");
    require(!makeRailPose({std::numeric_limits<double>::quiet_NaN(), 0}, 0, 0), "NaN rejected");
    require(!makeRailPose({}, 0, 32), "heading limit");
    require(!positionPort({{}, 1, 0}, {0, 0, std::numeric_limits<std::int32_t>::max(), 0}),
            "level overflow");
    require(!snapRailPose({{}, 1, 0}, {{}, std::numeric_limits<std::int32_t>::min(), 16}),
            "inverse level overflow");
    require(!positionPort(a, {std::numeric_limits<std::int64_t>::min(), 0, 0, 0}),
            "malformed serialized pose");
    require(!arcExit(0, 1) && !arcExit(1, 0) && !arcExit(1, 17), "invalid arc");
}

/**
 * @brief Ferme des circuits circulaires et mixtes en assemblant leurs ports.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkLoops() {
    using namespace tinytracks::railway;
    constexpr RailPort entrance{{0, 0}, 0, 16};
    double maxGap = 0;
    for (int step : {1, 2, 4, -1, -2, -4}) {
        for (int radius : {24, 32, 40, 56, 72, 88, 104, 120, 136, 148, 152, 168, 184}) {
            const auto start = requireValue(makeRailPose({-15.25, 15.25}, 0, 3), "start pose");
            auto pose = start;
            const auto entry = requireValue(positionPort(entrance, start), "entry port");
            for (int i = 0; i < 32 / std::abs(step); ++i) {
                // Deux demi-tours symétriques, avec deux rayons différents par demi-tour.
                const int quarter = (i * std::abs(step) / 8) % 2;
                const double r = (radius + 8 * quarter) / 16.0;
                const auto localExit = requireValue(arcExit(r, step), "local exit port");
                const auto exit = requireValue(positionPort(localExit, pose), "exit port");
                if (i == 32 / std::abs(step) - 1) {
                    require(portsMeet(entry, exit), "mixed radius loop closure");
                    maxGap = std::max(maxGap, std::hypot(entry.point.x - exit.point.x,
                                                         entry.point.z - exit.point.z));
                } else {
                    pose = requireValue(snapRailPose(entrance, exit), "next arc pose");
                }
            }
        }
    }
    // Longue chaîne oblique : erreur locale bornée, pas de promesse de fermeture arbitraire.
    auto pose = requireValue(makeRailPose({999000, -999000}, 0, 1), "chain start pose");
    const RailPort end{{0, -.25}, 0, 0};
    for (int i = 0; i < 1000; ++i) {
        const auto exit = requireValue(positionPort(end, pose), "chain exit port");
        pose = requireValue(snapRailPose(entrance, exit), "next chain pose");
        const auto entry = requireValue(positionPort(entrance, pose), "chain entry port");
        require(portsMeet(entry, exit), "long chain snap");
    }
    std::cout << "Largest loop gap: " << maxGap << '\n';
}

/**
 * @brief Vérifie l'indexation conservatrice des empreintes aux frontières.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkZones() {
    using namespace tinytracks::railway;
    using tinytracks::world::ZoneCoord;
    constexpr std::array outline{RailPoint{-.3, -2}, RailPoint{.3, -2}, RailPoint{.3, 0},
                                 RailPoint{-.3, 0}};
    const auto pose = requireValue(makeRailPose({15.5, 15.5}, 0, 4), "boundary pose");
    const auto zones = requireValue(footprintZones(outline, pose), "boundary footprint");
    require(zones == std::vector<ZoneCoord>{{0, 0}, {0, 1}, {1, 0}, {1, 1}}, "four boundary zones");
    const auto negativePose =
        requireValue(makeRailPose({-.5, -.5}, 0, 4), "negative boundary pose");
    const auto negative = requireValue(footprintZones(outline, negativePose), "negative footprint");
    require(negative == std::vector<ZoneCoord>{{-1, -1}, {-1, 0}, {0, -1}, {0, 0}},
            "negative boundary zones");
    require(!footprintZones({}, {}), "empty outline rejected");
    constexpr std::array invalid{RailPoint{129, 0}};
    require(!footprintZones(invalid, {}), "local limit");
}
} // namespace

/**
 * @brief Lance les contrôles de la géométrie hors grille sans GPU.
 * @param none Aucun paramètre.
 * @return Zéro si les contrôles réussissent.
 */
int main() {
    try {
        checkSnap();
        checkLoops();
        checkZones();
        std::cout << "Oblique geometry: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
