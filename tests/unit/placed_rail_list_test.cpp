/**
 * @file placed_rail_list_test.cpp
 * @brief Recette sans GPU de la liste simple des rails posés.
 */
#include "railway/placed_rail_list.hpp"
#include "require_value.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>

namespace {

/** @brief Extraction vérifiée des résultats attendus de la liste. */
using tinytracks::testing::requireValue;

/**
 * @brief Arrête la recette si une propriété métier est fausse.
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
 * @brief Vérifie les validations, les poses obliques et la stabilité des identifiants.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkOperations() {
    using namespace tinytracks;
    railway::PlacedRailList rails;
    require(rails.size() == 0 && rails.rails().empty(), "new list is not empty");
    require(rails.add(core::TypeId{"Rail.Invalid"}, {}).error() ==
                railway::RailPlacementError::InvalidType,
            "invalid type accepted");
    require(rails.add(core::TypeId{"rail.straight"}, {0, 0, 0, 32}).error() ==
                railway::RailPlacementError::InvalidPose,
            "invalid heading accepted");
    require(rails.add(core::TypeId{"rail.straight"}, {64000001, 0, 0, 0}).error() ==
                railway::RailPlacementError::OutOfBounds,
            "position outside board accepted");

    const auto oblique =
        requireValue(railway::makeRailPose({1.234567, -2.345678}, 2, 3), "oblique pose");
    const auto first =
        requireValue(rails.add(core::TypeId{"rail.curve_r40"}, oblique), "first rail");
    require(first.value == 1, "first stable identifier");
    const auto *found = rails.find(first);
    require(found != nullptr && found->type.value == "rail.curve_r40" && found->pose.x == 1234567 &&
                found->pose.z == -2345678 && found->pose.heading == 3,
            "oblique rail lookup");
    require(rails.add(core::TypeId{"rail.straight"}, oblique).error() ==
                railway::RailPlacementError::DuplicatePose,
            "duplicate pose accepted");

    auto rotated = oblique;
    rotated.heading = 4;
    const auto second =
        requireValue(rails.add(core::TypeId{"rail.straight"}, rotated), "rotated rail");
    require(second.value == 2 && rails.size() == 2, "distinct pose rejected");
    require(rails.remove(first).has_value() && rails.find(first) == nullptr &&
                rails.find(second) != nullptr && rails.rails().front().id == second,
            "rail removal");
    require(rails.remove(first).error() == railway::RailPlacementError::NotFound,
            "missing removal accepted");
    const auto third =
        requireValue(rails.add(core::TypeId{"rail.turnout_r40_right"}, {64000000, -64000000, 0, 0}),
                     "board edge rail");
    require(third.value == 3, "removed identifier was reused");
}

/**
 * @brief Remplit la liste jusqu'à sa limite provisoire et vérifie le refus suivant.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCapacity() {
    using namespace tinytracks;
    railway::PlacedRailList rails;
    for (std::size_t index = 0; index < railway::PlacedRailList::kCapacity; ++index) {
        const railway::RailPose pose{static_cast<std::int64_t>(index) * 1000, 0, 0, 0};
        const auto id =
            requireValue(rails.add(core::TypeId{"rail.straight"}, pose), "capacity fill");
        require(id.value == index + 1, "non-monotone identifier");
    }
    require(rails.size() == railway::PlacedRailList::kCapacity, "wrong capacity");
    const railway::RailPose beyond{
        static_cast<std::int64_t>(railway::PlacedRailList::kCapacity) * 1000, 0, 0, 0};
    require(rails.add(core::TypeId{"rail.straight"}, beyond).error() ==
                railway::RailPlacementError::CapacityReached,
            "capacity overflow accepted");
}

/**
 * @brief Vérifie le déplacement atomique d'instances : identifiants conservés, refus sans effet.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkMoves() {
    using namespace tinytracks;
    railway::PlacedRailList rails;
    const railway::RailPose firstPose{0, 0, 0, 0};
    const railway::RailPose secondPose{5000000, 0, 0, 8};
    const auto first = requireValue(rails.add(core::TypeId{"rail.straight"}, firstPose), "first");
    const auto second =
        requireValue(rails.add(core::TypeId{"rail.curve_r40"}, secondPose), "second");
    const railway::RailPose moved{-3000000, 7000000, 0, 12};
    // Le type fourni est ignoré : seule la pose change, l'identifiant et l'ordre restent.
    const railway::PlacedRail request{first, core::TypeId{"rail.crossing_90"}, moved};
    require(rails.moveRails(std::span(&request, 1)).has_value(), "single move");
    const auto *found = rails.find(first);
    require(found != nullptr && found->type.value == "rail.straight" && found->pose.x == moved.x &&
                found->pose.z == moved.z && found->pose.heading == 12 &&
                rails.rails().front().id == first && rails.size() == 2,
            "moved rail keeps its identifier, type and rank");

    // Échange de deux poses : accepté car la liste n'est contrôlée qu'après tous les déplacements.
    const std::array<railway::PlacedRail, 2> swap{railway::PlacedRail{first, {}, secondPose},
                                                  railway::PlacedRail{second, {}, moved}};
    require(rails.moveRails(swap).has_value() && rails.find(first)->pose.x == secondPose.x &&
                rails.find(second)->pose.x == moved.x,
            "atomic swap");

    const auto unchanged = [&rails, first, second, &secondPose, &moved] {
        return rails.find(first)->pose.x == secondPose.x && rails.find(second)->pose.x == moved.x &&
               rails.size() == 2;
    };
    const std::array<railway::PlacedRail, 2> missing{
        railway::PlacedRail{first, {}, firstPose},
        railway::PlacedRail{core::InstanceId{99}, {}, firstPose}};
    require(rails.moveRails(missing).error() == railway::RailPlacementError::NotFound &&
                unchanged(),
            "unknown instance refused without effect");
    const std::array<railway::PlacedRail, 1> outside{
        railway::PlacedRail{first, {}, {65000000, 0, 0, 0}}};
    require(rails.moveRails(outside).error() == railway::RailPlacementError::OutOfBounds &&
                unchanged(),
            "move outside the board refused");
    const std::array<railway::PlacedRail, 1> duplicate{railway::PlacedRail{first, {}, moved}};
    require(rails.moveRails(duplicate).error() == railway::RailPlacementError::DuplicatePose &&
                unchanged(),
            "move onto another pose refused");
    const std::array<railway::PlacedRail, 1> invalid{railway::PlacedRail{first, {}, {0, 0, 0, 40}}};
    require(rails.moveRails(invalid).error() == railway::RailPlacementError::InvalidPose &&
                unchanged(),
            "invalid heading refused");
}

/**
 * @brief Vérifie l'ajout atomique d'un groupe : nouveaux identifiants, tout ou rien.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkBatchAdd() {
    using namespace tinytracks;
    railway::PlacedRailList rails;
    const auto existing =
        requireValue(rails.add(core::TypeId{"rail.straight"}, {0, 0, 0, 0}), "existing rail");
    // Les identifiants fournis sont ignorés : ce sont des identifiants provisoires de collage.
    const std::array<railway::PlacedRail, 2> pair{
        railway::PlacedRail{core::InstanceId{1}, core::TypeId{"rail.straight"}, {5000000, 0, 0, 0}},
        railway::PlacedRail{
            core::InstanceId{2}, core::TypeId{"rail.curve_r40"}, {7000000, 0, 0, 4}}};
    const auto ids = requireValue(rails.addRails(pair), "batch added");
    require(ids.size() == 2 && ids[0] != existing && ids[1] != existing && ids[0] != ids[1] &&
                rails.size() == 3 && rails.find(ids[1])->type.value == "rail.curve_r40" &&
                rails.find(ids[1])->pose.heading == 4,
            "batch creates new identifiers in order");
    const std::array<railway::PlacedRail, 2> clash{
        railway::PlacedRail{{}, core::TypeId{"rail.straight"}, {9000000, 0, 0, 0}},
        railway::PlacedRail{{}, core::TypeId{"rail.straight"}, {5000000, 0, 0, 0}}};
    require(rails.addRails(clash).error() == railway::RailPlacementError::DuplicatePose &&
                rails.size() == 3,
            "a refused entry adds nothing");
    const auto next = requireValue(rails.add(core::TypeId{"rail.straight"}, {11000000, 0, 0, 0}),
                                   "identifier after a refused batch");
    require(next.value == ids[1].value + 1, "a refused batch consumes no identifier");
    railway::PlacedRailList full;
    for (std::size_t index = 0; index + 1 < railway::PlacedRailList::kCapacity; ++index) {
        (void)requireValue(full.add(core::TypeId{"rail.straight"},
                                    {static_cast<std::int64_t>(index) * 10000, 0, 0, 0}),
                           "filling rail");
    }
    require(full.addRails(clash).error() == railway::RailPlacementError::CapacityReached &&
                full.size() == railway::PlacedRailList::kCapacity - 1,
            "capacity checked before any addition");
}

} // namespace

/**
 * @brief Exécute la recette complète de P2.A sans moteur graphique.
 * @param none Aucun paramètre.
 * @return Zéro si toutes les propriétés sont vérifiées.
 */
int main() {
    try {
        checkOperations();
        checkCapacity();
        checkMoves();
        checkBatchAdd();
        std::cout << "Placed rails, stable identifiers and limits: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
