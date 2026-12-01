/**
 * @file placed_rail_list_test.cpp
 * @brief Recette sans GPU de la liste simple des rails posés.
 */
#include "railway/placed_rail_list.hpp"
#include "require_value.hpp"

#include <iostream>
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
    require(rails.add(core::TypeId{"rail.straight_2"}, {0, 0, 0, 32}).error() ==
                railway::RailPlacementError::InvalidPose,
            "invalid heading accepted");
    require(rails.add(core::TypeId{"rail.straight_2"}, {64000001, 0, 0, 0}).error() ==
                railway::RailPlacementError::OutOfBounds,
            "position outside board accepted");

    const auto oblique =
        requireValue(railway::makeRailPose({1.234567, -2.345678}, 2, 3), "oblique pose");
    const auto first =
        requireValue(rails.add(core::TypeId{"rail.curve_r72_45"}, oblique), "first rail");
    require(first.value == 1, "first stable identifier");
    const auto *found = rails.find(first);
    require(found != nullptr && found->type.value == "rail.curve_r72_45" &&
                found->pose.x == 1234567 && found->pose.z == -2345678 && found->pose.heading == 3,
            "oblique rail lookup");
    require(rails.add(core::TypeId{"rail.straight_2"}, oblique).error() ==
                railway::RailPlacementError::DuplicatePose,
            "duplicate pose accepted");

    auto rotated = oblique;
    rotated.heading = 4;
    const auto second =
        requireValue(rails.add(core::TypeId{"rail.straight_2"}, rotated), "rotated rail");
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
            requireValue(rails.add(core::TypeId{"rail.straight_2"}, pose), "capacity fill");
        require(id.value == index + 1, "non-monotone identifier");
    }
    require(rails.size() == railway::PlacedRailList::kCapacity, "wrong capacity");
    require(rails.add(core::TypeId{"rail.straight_2"}, {1000000, 0, 0, 0}).error() ==
                railway::RailPlacementError::CapacityReached,
            "capacity overflow accepted");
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
        std::cout << "Placed rails, stable identifiers and limits: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
