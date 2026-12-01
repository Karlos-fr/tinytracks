/**
 * @file track_geometry_test.cpp
 * @brief Recette des transformations, raccords et empreintes de rails.
 */
#include "railway/track_geometry.hpp"

#include <iostream>
#include <stdexcept>

namespace {

/**
 * @brief Signale une condition de recette non satisfaite.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Vérifie les six empreintes de référence et les rotations des ports.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkLayouts() {
    using namespace tinytracks::railway;
    constexpr std::array layouts{Layout{kSingleCell, kStraightPorts}, Layout{kSingleCell, kCurvePorts},
                                 Layout{kSingleCell, kTurnoutEastPorts}, Layout{kSingleCell, kTurnoutWestPorts},
                                 Layout{kSingleCell, kCrossingPorts}, Layout{kSingleCell, kBufferPorts}};
    constexpr std::array normals{Offset{0,-1}, Offset{1,0}, Offset{0,1}, Offset{-1,0}};
    for (const auto layout : layouts) {
        require(validLayout(layout), "canonical layout");
        for (unsigned turn = 0; turn < 4; ++turn) {
            const Placement placement{{-17, 16, 2}, static_cast<Orientation>(turn)};
            for (const auto port : layout.ports) {
                const auto transformed = transformPort(port, placement).value();
                const auto direction = (static_cast<unsigned>(port.facing) + turn) % 4;
                require(transformed.x2 == -34 + normals[direction].x &&
                        transformed.z2 == 32 + normals[direction].z && transformed.level == 2 &&
                        static_cast<unsigned>(transformed.facing) == direction &&
                        transformed.gauge == kRailGauge, "rotated boundary midpoint");
            }
        }
    }
    constexpr std::array cells{tinytracks::world::GridCell{}, tinytracks::world::GridCell{0,1,0}};
    constexpr std::array ends{kNorth, LocalPort{0,3,0,Direction::South}};
    require(validLayout({cells, ends}), "two-cell straight");
    require(transformCell(cells[1], {{-16, 0, 3}, Orientation::Clockwise90}).value() ==
            tinytracks::world::GridCell{-17, 0, 3}, "rotate multi-cell footprint across zone boundary");
    require(!validLayout({cells, kStraightPorts}), "interior port rejected");
    constexpr std::array duplicateCells{tinytracks::world::GridCell{}, tinytracks::world::GridCell{}};
    constexpr std::array duplicatePorts{kNorth, kNorth};
    constexpr std::array wrongPorts{LocalPort{0,0,0,Direction::North}};
    require(!validLayout({duplicateCells, kStraightPorts}), "duplicate cells");
    require(!validLayout({kSingleCell, duplicatePorts}), "duplicate ports");
    require(!validLayout({kSingleCell, wrongPorts}), "port not on perimeter");
    require(!validLayout({std::span(cells).subspan(1), ends}), "missing pivot");
    require(!transformPort(kNorth, {{}, static_cast<Orientation>(4)}), "invalid rotation");
    require(!transformCell({1,0,0}, {{std::numeric_limits<std::int32_t>::max(),0,0}, Orientation::Zero}),
            "footprint overflow rejected");
    require(transformPort(kEast, {{std::numeric_limits<std::int32_t>::max(),0,0}, Orientation::Zero})->x2 ==
            4294967295LL, "port coordinates widened");
}

/**
 * @brief Vérifie toutes les orientations de raccord et les refus géométriques.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkConnections() {
    using namespace tinytracks::railway;
    constexpr std::array neighbors{tinytracks::world::GridCell{0,-1,0}, tinytracks::world::GridCell{1,0,0},
                                   tinytracks::world::GridCell{0,1,0}, tinytracks::world::GridCell{-1,0,0}};
    for (unsigned turn = 0; turn < 4; ++turn) {
        const auto a = transformPort(kNorth, {{0,0,0}, static_cast<Orientation>(turn)}).value();
        const auto b = transformPort(kSouth, {neighbors[turn], static_cast<Orientation>(turn)}).value();
        require(compatible(a, b) && compatible(b, a), "adjacent opposing ports");
        auto wrong = b;
        wrong.level += 1;
        require(!compatible(a, wrong), "different altitude");
        wrong = b;
        wrong.gauge += 1;
        require(!compatible(a, wrong), "different gauge");
        wrong = b;
        wrong.facing = a.facing;
        require(!compatible(a, wrong), "same direction");
        wrong = b;
        wrong.x2 += 1;
        require(!compatible(a, wrong), "half-cell gap");
    }
    // Quatre courbes dans un carré 2x2 ferment une boucle sans tolérance flottante.
    const auto nw = Placement{{0,0,0}, Orientation::Clockwise90};
    const auto ne = Placement{{1,0,0}, Orientation::Clockwise180};
    const auto se = Placement{{1,1,0}, Orientation::Clockwise270};
    const auto sw = Placement{{0,1,0}, Orientation::Zero};
    require(compatible(*transformPort(kNorth,nw), *transformPort(kEast,ne)), "loop north");
    require(compatible(*transformPort(kNorth,ne), *transformPort(kEast,se)), "loop east");
    require(compatible(*transformPort(kNorth,se), *transformPort(kEast,sw)), "loop south");
    require(compatible(*transformPort(kNorth,sw), *transformPort(kEast,nw)), "loop west");
}

} // namespace

/**
 * @brief Lance la recette des transformations sans GPU.
 * @param none Aucun paramètre.
 * @return Zéro si tous les contrôles passent.
 */
int main() {
    try {
        checkLayouts();
        checkConnections();
        std::cout << "Rail geometry and connections: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
