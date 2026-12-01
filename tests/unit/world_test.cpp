/**
 * @file world_test.cpp
 * @brief Recette du stockage spatial, des identifiants et des limites du monde.
 */
#include "world/world.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

/**
 * @brief Signale une condition de recette non satisfaite.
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
 * @brief Vérifie la division spatiale aux frontières positives et négatives.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkGrid() {
    using namespace tinytracks::world;
    require(zoneOf({0, 15, 5}) == ZoneCoord{0, 0}, "origin zone");
    require(zoneOf({16, -1, 0}) == ZoneCoord{1, -1}, "zone boundary");
    require(zoneOf({-16, -17, 0}) == ZoneCoord{-1, -2}, "negative boundary");
    require(localIndex(-1) == 15 && localIndex(-16) == 0 && localIndex(-17) == 15,
            "negative local coordinates");
    for (const auto cell : {std::numeric_limits<std::int32_t>::min(), -17, -16, -1, 0, 15, 16,
                            std::numeric_limits<std::int32_t>::max()}) {
        require(std::int64_t(zoneIndex(cell)) * kZoneSize + localIndex(cell) == cell,
                "exact reconstruction");
    }
}

/**
 * @brief Vérifie les ajouts, retraits, refus et la cohérence des index.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkWorld() {
    using namespace tinytracks::world;
    World world({32, 2, 2, 3});
    require(world.size() == 0 && world.zones().empty(), "sparse empty world");
    require(world.add({{1}, {"rail.straight"}, ObjectKind::Rail, {-1, 0, 0}}).has_value(),
            "first add");
    require(world.add({{9007199254740993ULL}, {"decor.tree"}, ObjectKind::Decoration, {0, 0, 1}})
                .has_value(),
            "64-bit identifier");
    require(world.find({9007199254740993ULL})->type.value == "decor.tree", "exact lookup");
    require(world.find({9007199254740992ULL}) == nullptr, "no rounded identifier");
    require(world.zones().size() == 2 && world.zones().begin()->first == ZoneCoord{-1, 0},
            "sorted zones");
    require(world.add({{1}, {"rail.curve"}, ObjectKind::Rail, {16, 0, 0}}).error() ==
                WorldError::DuplicateId,
            "duplicate across zones");
    require(world.add({{0}, {"rail.straight"}, ObjectKind::Rail, {0, 0, 0}}).error() ==
                WorldError::InvalidId,
            "zero identifier");
    for (const auto *invalid :
         {"", "rail..straight", "Rail.straight", "rail.", "../rail", "rail.1"}) {
        require(world.add({{2}, {invalid}, ObjectKind::Rail, {0, 0, 0}}).error() ==
                    WorldError::InvalidType,
                "invalid catalog identifier");
    }
    require(world.add({{2}, {"rail.straight"}, static_cast<ObjectKind>(999), {0, 0, 0}}).error() ==
                WorldError::InvalidKind,
            "invalid kind");
    require(world.add({{2}, {"rail.straight"}, ObjectKind::Rail, {33, 0, 0}}).error() ==
                WorldError::OutOfBounds,
            "position limit");
    require(world.add({{2}, {"rail.straight"}, ObjectKind::Rail, {0, 0, -3}}).error() ==
                WorldError::OutOfBounds,
            "level limit");
    require(!world.containsCell({std::numeric_limits<std::int32_t>::min(), 0, 0}),
            "extreme coordinate");
    require(world.containsCell({32, -32, 2}), "inclusive boundary");
    require(world.add({{2}, {"rail.straight"}, ObjectKind::Rail, {16, 0, 0}}).error() ==
                WorldError::ZoneLimit,
            "zone budget");
    require(world.size() == 2 && world.zones().size() == 2 && !world.find({2}),
            "rejected changes are inert");
    require(world.add({{2}, {"rail.straight"}, ObjectKind::Rail, {-2, 0, 0}}).has_value(),
            "reuse zone");
    require(world.add({{3}, {"rail.straight"}, ObjectKind::Rail, {-3, 0, 0}}).error() ==
                WorldError::ObjectLimit,
            "object budget");
    require(world.remove({1}).has_value() && world.zones().size() == 2, "nonempty zone survives");
    require(world.remove({2}).has_value() && world.zones().size() == 1, "empty zone freed");
    require(world.remove({2}).error() == WorldError::NotFound, "missing removal");
    require(world.add({{3}, {"rail.straight"}, ObjectKind::Rail, {16, 0, 0}}).has_value(),
            "reuse freed budget");
    require(world.remove({3}).has_value() && world.remove({9007199254740993ULL}).has_value(),
            "remove all");
    require(world.size() == 0 && world.zones().empty(), "all zones reclaimed");
}

} // namespace

/**
 * @brief Lance les recettes de grille et du monde sans GPU.
 * @param none Aucun paramètre.
 * @return Zéro si toutes les vérifications passent.
 */
int main() {
    try {
        checkGrid();
        checkWorld();
        std::cout << "Grid and world zones: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
