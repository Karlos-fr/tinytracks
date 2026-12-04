/**
 * @file demo_circuit.cpp
 * @brief Construit pièce par pièce la petite ville par défaut, la boucle à trois croisements et
 *        les circuits de recette de développement (aiguillages, étage, rampe, pont, huit, R56,
 *        courbes TrixBrix, routes).
 */
#include "railway/demo_circuit.hpp"

#include "core/flat_board.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

/** @brief Nature d'une étape du tracé. */
enum class StepKind : std::uint8_t {
    /** @brief Droits rail.straight successifs, raccordés entrée sur sortie. */
    Straight,
    /** @brief Courbes tournant à droite (raccordées par leur entrée). */
    CurveRight,
    /** @brief Courbes tournant à gauche (raccordées par leur sortie). */
    CurveLeft,
    /** @brief Nouveau croisement, traversé d'ouest en est. */
    NewCrossing,
    /** @brief Traversée d'un croisement déjà posé, par sa voie restante. */
    PassExisting,
    /** @brief Aiguillage gauche pris en pointe par sa voie directe ; sa branche est retenue. */
    TurnoutLeft,
};

/** @brief Étape du tracé : nature et nombre de pièces. */
struct Step {
    /** @brief Pièce posée ou traversée par l'étape. */
    StepKind kind;
    /** @brief Nombre de pièces posées, ou de croisements traversés, par l'étape. */
    int count;
};

/**
 * @brief Tracé de la boucle, à partir de l'extrémité ouest de la ligne médiane, cap à l'est.
 *
 * Ligne médiane et ses trois croisements, demi-cercle est vers la ligne sud (3 droits, un
 * aiguillage gauche de la longueur de 2 droits, 4 droits), coin sud-ouest vers le nord,
 * croisement 1, demi-cercle intérieur nord, croisement 2, demi-cercle intérieur sud,
 * croisement 3, coin nord-est, ligne nord et demi-cercle ouest.
 */
constexpr std::array kSteps{
    Step{StepKind::Straight, 1},   Step{StepKind::NewCrossing, 1},
    Step{StepKind::Straight, 4},   Step{StepKind::NewCrossing, 1},
    Step{StepKind::Straight, 4},   Step{StepKind::NewCrossing, 1},
    Step{StepKind::Straight, 1},   Step{StepKind::CurveRight, 8},
    Step{StepKind::Straight, 3},   Step{StepKind::TurnoutLeft, 1},
    Step{StepKind::Straight, 4},   Step{StepKind::CurveRight, 4},
    Step{StepKind::Straight, 2},   Step{StepKind::PassExisting, 1},
    Step{StepKind::CurveRight, 8}, Step{StepKind::PassExisting, 1},
    Step{StepKind::CurveLeft, 8},  Step{StepKind::PassExisting, 1},
    Step{StepKind::Straight, 2},   Step{StepKind::CurveLeft, 4},
    Step{StepKind::Straight, 9},   Step{StepKind::CurveLeft, 8},
};

/** @brief Droits de la voie de garage en impasse de la boucle à trois croisements, après sa courbe. */
constexpr int kSidingStraights{5};

/** @brief État courant de la construction : liste, port ouvert et premier port. */
struct Builder {
    /** @brief Catalogue validé, non propriétaire. */
    const tinytracks::railway::RailCatalog &catalog;
    /** @brief Pièces déjà posées, dans l'ordre du tracé (la première porte la locomotive). */
    tinytracks::railway::PlacedRailList rails;
    /** @brief Port sortant de la dernière pièce, auquel la suivante se raccorde. */
    tinytracks::railway::RailPort open;

    /**
     * @brief Pose une pièce en raccordant l'un de ses ports au port ouvert.
     * @param type Identifiant de la pièce.
     * @param join Port raccordé au port ouvert.
     * @param out Port qui devient le nouveau port ouvert.
     * @return Absence de valeur en cas de succès, sinon motif d'échec.
     */
    std::optional<tinytracks::railway::DemoCircuitError>
    place(std::string_view type, std::string_view join, std::string_view out) {
        using tinytracks::railway::DemoCircuitError;
        const auto *piece = findCatalogPiece(catalog, type);
        const auto *joinPort = piece == nullptr ? nullptr : findCatalogPort(*piece, join);
        const auto *outPort = piece == nullptr ? nullptr : findCatalogPort(*piece, out);
        if (joinPort == nullptr || outPort == nullptr) {
            return DemoCircuitError::MissingPiece;
        }
        const auto pose = tinytracks::railway::snapRailPose(joinPort->geometry, open);
        if (!pose) {
            return DemoCircuitError::InvalidGeometry;
        }
        if (!rails.add(tinytracks::core::TypeId{piece->id}, *pose)) {
            return DemoCircuitError::PlacementRejected;
        }
        const auto next = tinytracks::railway::positionPort(outPort->geometry, *pose);
        if (!next) {
            return DemoCircuitError::InvalidGeometry;
        }
        open = *next;
        return std::nullopt;
    }

    /**
     * @brief Positionne en monde un port de la dernière pièce posée.
     * @param type Identifiant de la dernière pièce posée.
     * @param id Identifiant local du port.
     * @return Port absolu, ou absence si la pièce, le port ou la pose sont invalides.
     */
    [[nodiscard]] std::optional<tinytracks::railway::RailPort> lastPort(std::string_view type,
                                                                        std::string_view id) const {
        const auto *piece = findCatalogPiece(catalog, type);
        const auto *port = piece == nullptr ? nullptr : findCatalogPort(*piece, id);
        if (port == nullptr || rails.size() == 0) {
            return std::nullopt;
        }
        return tinytracks::railway::positionPort(port->geometry, rails.rails().back().pose);
    }

    /**
     * @brief Traverse une pièce déjà posée dont un port rencontre le port ouvert.
     * @param none Aucun paramètre.
     * @return Absence de valeur en cas de succès, sinon motif d'échec.
     */
    std::optional<tinytracks::railway::DemoCircuitError> passExisting() {
        using tinytracks::railway::DemoCircuitError;
        for (const auto &rail : rails.rails()) {
            const auto *piece = findCatalogPiece(catalog, rail.type.value);
            if (piece == nullptr) {
                return DemoCircuitError::MissingPiece;
            }
            for (const auto &route : piece->routes) {
                for (const auto &[entry, exit] :
                     {std::pair{route.from, route.to}, std::pair{route.to, route.from}}) {
                    const auto *port = findCatalogPort(*piece, entry);
                    const auto *other = findCatalogPort(*piece, exit);
                    if (port == nullptr || other == nullptr) {
                        return DemoCircuitError::MissingPiece;
                    }
                    const auto world = tinytracks::railway::positionPort(port->geometry, rail.pose);
                    if (world && tinytracks::railway::portsMeet(*world, open)) {
                        const auto next =
                            tinytracks::railway::positionPort(other->geometry, rail.pose);
                        if (!next) {
                            return DemoCircuitError::InvalidGeometry;
                        }
                        open = *next;
                        return std::nullopt;
                    }
                }
            }
        }
        return DemoCircuitError::NotClosed;
    }
};

/** @brief Arbre de la petite ville : position, essence et cap (N4.6). */
struct TownTree {
    /** @brief Abscisse du pied en unités du monde. */
    double x;
    /** @brief Ordonnée du pied en unités du monde. */
    double z;
    /** @brief Identifiant de la pièce d'arbre (essence concrète, jamais au hasard). */
    std::string_view type;
    /** @brief Cap en pas de 11,25 degrés, de 0 à 31. */
    unsigned heading;
};

/**
 * @brief Arbres de la petite ville : bosquets et alignements hors des chaussées, loin des
 *        abords du pont (X = -8, Z de -3 à 3) pour qu'il reste visible.
 */
constexpr std::array<TownTree, 83> kTownTrees{{
    // Intérieur de l'ovale, au nord de la rue : bois de bouleaux et de chênes.
    {-4.0, -12.0, "decor.tree_oak", 5},
    {-1.0, -10.0, "decor.tree_birch", 18},
    {2.5, -11.0, "decor.tree_birch", 31},
    {4.5, -14.0, "decor.tree_oak", 12},
    {-3.0, -16.0, "decor.tree_birch", 25},
    {0.5, -15.0, "decor.tree_oak", 6},
    {3.0, -18.5, "decor.tree_birch", 19},
    {-4.5, -20.0, "decor.tree_fir", 0},
    {-1.0, -20.5, "decor.tree_birch", 13},
    {2.0, -22.5, "decor.tree_oak", 26},
    {4.5, -23.0, "decor.tree_bush", 7},
    {-2.5, -24.0, "decor.tree_bush", 20},
    {0.0, -27.0, "decor.tree_umbrella_pine", 1},
    // Intérieur de l'ovale, au sud de la rue : verger de trois rangs de fruitiers.
    {-4.0, 10.0, "decor.tree_fruit", 14},
    {0.0, 10.0, "decor.tree_fruit", 27},
    {4.0, 10.0, "decor.tree_fruit", 8},
    {-4.0, 14.0, "decor.tree_fruit", 21},
    {0.0, 14.0, "decor.tree_fruit", 2},
    {4.0, 14.0, "decor.tree_fruit", 15},
    {-4.0, 18.0, "decor.tree_fruit", 28},
    {0.0, 18.0, "decor.tree_fruit", 9},
    {4.0, 18.0, "decor.tree_fruit", 22},
    {-4.0, 22.0, "decor.tree_fruit", 3},
    {0.0, 22.0, "decor.tree_fruit", 16},
    {4.0, 22.0, "decor.tree_fruit", 29},
    {0.0, 26.5, "decor.tree_bush", 10},
    // Abords nord-ouest du rond-point : pin parasol, puis petit bois de sapins.
    {-18.0, -9.0, "decor.tree_umbrella_pine", 23},
    {-15.0, -12.5, "decor.tree_oak", 4},
    {-20.0, -14.0, "decor.tree_fir", 17},
    {-13.0, -17.0, "decor.tree_fir", 30},
    {-19.0, -20.5, "decor.tree_fir", 11},
    {-15.5, -24.0, "decor.tree_fir", 24},
    {-12.0, -28.0, "decor.tree_fir", 5},
    // Abords sud-ouest du rond-point : pin parasol, chênes et bouleaux.
    {-18.0, 9.0, "decor.tree_umbrella_pine", 18},
    {-14.0, 12.5, "decor.tree_bush", 31},
    {-20.0, 15.0, "decor.tree_oak", 12},
    {-16.0, 19.0, "decor.tree_birch", 25},
    {-12.0, 23.0, "decor.tree_oak", 6},
    {-19.0, 26.0, "decor.tree_birch", 19},
    // Entre le rond-point et la rocade ouest : alignement de peupliers.
    {-31.0, -16.0, "decor.tree_poplar", 0},
    {-31.0, -20.0, "decor.tree_poplar", 13},
    {-31.0, -24.0, "decor.tree_poplar", 26},
    {-31.0, -28.0, "decor.tree_poplar", 7},
    // Bord extérieur de la rocade est : alignement de peupliers.
    {36.5, -10.0, "decor.tree_poplar", 20},
    {36.5, -14.0, "decor.tree_poplar", 1},
    {36.5, -18.0, "decor.tree_poplar", 14},
    {36.5, -22.0, "decor.tree_poplar", 27},
    {36.5, -26.0, "decor.tree_poplar", 8},
    {36.5, -30.0, "decor.tree_poplar", 21},
    {36.5, -34.0, "decor.tree_poplar", 2},
    // Bord extérieur de la rocade nord : alignement de peupliers.
    {-24.0, -48.5, "decor.tree_poplar", 15},
    {-20.0, -48.5, "decor.tree_poplar", 28},
    {-16.0, -48.5, "decor.tree_poplar", 9},
    {-12.0, -48.5, "decor.tree_poplar", 22},
    {-8.0, -48.5, "decor.tree_poplar", 3},
    {-4.0, -48.5, "decor.tree_poplar", 16},
    {0.0, -48.5, "decor.tree_poplar", 29},
    {4.0, -48.5, "decor.tree_poplar", 10},
    {8.0, -48.5, "decor.tree_poplar", 23},
    {12.0, -48.5, "decor.tree_poplar", 4},
    {16.0, -48.5, "decor.tree_poplar", 17},
    {20.0, -48.5, "decor.tree_poplar", 30},
    {24.0, -48.5, "decor.tree_poplar", 11},
    // Entre l'ovale et le carrefour à feux, au nord et au sud de la rue.
    {12.0, -9.0, "decor.tree_oak", 24},
    {15.5, -13.0, "decor.tree_birch", 5},
    {12.0, -17.0, "decor.tree_birch", 18},
    {16.0, -20.5, "decor.tree_oak", 31},
    {13.0, -24.5, "decor.tree_birch", 12},
    {12.0, 9.0, "decor.tree_umbrella_pine", 25},
    {16.0, 12.0, "decor.tree_bush", 6},
    {13.0, 15.5, "decor.tree_oak", 19},
    {17.0, 19.0, "decor.tree_fruit", 0},
    // Au sud de l'arc sud : bosquet mêlé.
    {-10.0, 42.0, "decor.tree_oak", 13},
    {-6.0, 44.0, "decor.tree_birch", 26},
    {-2.0, 42.0, "decor.tree_fir", 7},
    {3.0, 45.0, "decor.tree_fir", 20},
    {7.0, 42.0, "decor.tree_oak", 1},
    {11.0, 44.0, "decor.tree_birch", 14},
    {14.0, 41.0, "decor.tree_bush", 27},
    // À l'est du carrefour, au sud de la rocade : bosquet de sapins et de chênes.
    {32.0, 10.0, "decor.tree_oak", 8},
    {35.5, 14.0, "decor.tree_fir", 21},
    {31.0, 18.0, "decor.tree_birch", 2},
    {36.0, 22.0, "decor.tree_fir", 15},
}};

/**
 * @brief Graine fixe d'un arbre de la petite ville, tirée de son rang.
 * @param index Rang de l'arbre dans kTownTrees.
 * @return Graine non nulle, identique d'un lancement à l'autre.
 */
constexpr std::uint32_t townTreeSeed(std::size_t index) noexcept {
    // Constante de Knuth : graines bien dispersées pour des rangs consécutifs.
    return static_cast<std::uint32_t>((index + 1) * 2654435761ULL) | 1U;
}

} // namespace

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/**
 * @brief Construit la boucle de démonstration et sa voie de garage : 35 droits, 41 courbes R40,
 *        3 croisements et un aiguillage gauche.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40, rail.crossing_90 et
 *        rail.turnout_r40_left.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeDemoCircuit(const RailCatalog &catalog) {
    // Port virtuel de départ : extrémité ouest de la ligne médiane, sortie vers l'est (cap 8).
    Builder builder{catalog, {}, {{-13.0, 0.0}, 0, 8, catalog.gauge}};
    // Sortie déviée de l'aiguillage de la ligne sud, d'où part la voie de garage.
    std::optional<RailPort> siding;
    for (const auto &step : kSteps) {
        for (int index = 0; index < step.count; ++index) {
            std::optional<DemoCircuitError> error;
            switch (step.kind) {
            case StepKind::Straight:
                error = builder.place("rail.straight", "entry", "exit");
                break;
            case StepKind::CurveRight:
                error = builder.place("rail.curve_r40", "entry", "exit");
                break;
            case StepKind::CurveLeft:
                error = builder.place("rail.curve_r40", "exit", "entry");
                break;
            case StepKind::NewCrossing:
                error = builder.place("rail.crossing_90", "west", "east");
                break;
            case StepKind::PassExisting:
                error = builder.passExisting();
                break;
            case StepKind::TurnoutLeft:
                error = builder.place("rail.turnout_r40_left", "entry", "straight");
                siding = builder.lastPort("rail.turnout_r40_left", "diverging");
                break;
            }
            if (error) {
                return std::unexpected(*error);
            }
        }
    }
    // La boucle doit retrouver l'entrée de la toute première pièce.
    const auto &first = builder.rails.rails().front();
    const auto *straight = findCatalogPiece(catalog, "rail.straight");
    const auto start = straight == nullptr
                           ? std::nullopt
                           : positionPort(straight->ports.front().geometry, first.pose);
    if (!start || !portsMeet(*start, builder.open)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    if (!siding) {
        return std::unexpected(DemoCircuitError::MissingPiece);
    }
    // Voie de garage hors de la boucle : la branche part vers le sud-ouest, une courbe à droite
    // la redresse vers l'ouest, parallèle à la ligne sud, puis 5 droits jusqu'à l'impasse ; assez
    // long pour y garer la locomotive et son wagon au-delà de l'aiguillage.
    builder.open = *siding;
    for (const auto &[count, type] :
         {std::pair{1, std::string_view{"rail.curve_r40"}},
          std::pair{kSidingStraights, std::string_view{"rail.straight"}}}) {
        for (int index = 0; index < count; ++index) {
            if (const auto error = builder.place(type, "entry", "exit")) {
                return std::unexpected(*error);
            }
        }
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit l'ovale de recette des aiguillages : un aiguillage gauche et un droit, chacun
 *        avec une voie en impasse.
 * @param catalog Catalogue validé contenant droits, courbes R40 et les deux aiguillages.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeTurnoutDemoCircuit(const RailCatalog &catalog) {
    return makeTurnoutOval(catalog, "rail.straight");
}

/**
 * @brief Construit l'ovale des aiguillages avec une section de dételage sur la ligne nord et
 *        une sur la voie en impasse nord (N6.9).
 * @param catalog Catalogue validé contenant aussi rail.uncoupler.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError>
makeUncouplerDemoCircuit(const RailCatalog &catalog) {
    return makeTurnoutOval(catalog, "rail.uncoupler");
}

/**
 * @brief Construit l'ovale des aiguillages dont la pièce du milieu de la ligne nord, après
 *        l'aiguillage gauche, et l'avant-dernière de l'impasse nord sont du type section.
 * @param catalog Catalogue validé.
 * @param section Type de droit de deux unités posé à ces deux places.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeTurnoutOval(const RailCatalog &catalog,
                                                                std::string_view section) {
    // Port virtuel de départ : extrémité ouest de la ligne nord, sortie vers l'est (cap 8).
    Builder builder{catalog, {}, {{-8.0, -5.0}, 0, 8, catalog.gauge}};
    std::optional<DemoCircuitError> error;
    const auto repeat = [&builder, &error](int count, std::string_view type, std::string_view join,
                                           std::string_view out) {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, join, out);
        }
    };
    repeat(3, "rail.straight", "entry", "exit");
    repeat(1, "rail.turnout_r40_left", "entry", "straight");
    const auto northSpur = builder.lastPort("rail.turnout_r40_left", "diverging");
    repeat(1, "rail.straight", "entry", "exit");
    repeat(1, section, "entry", "exit");
    repeat(1, "rail.straight", "entry", "exit");
    repeat(8, "rail.curve_r40", "entry", "exit");
    repeat(2, "rail.straight", "entry", "exit");
    repeat(1, "rail.turnout_r40_right", "straight", "entry");
    const auto southSpur = builder.lastPort("rail.turnout_r40_right", "diverging");
    repeat(4, "rail.straight", "entry", "exit");
    repeat(8, "rail.curve_r40", "entry", "exit");
    if (error) {
        return std::unexpected(*error);
    }
    const auto &first = builder.rails.rails().front();
    const auto *straight = findCatalogPiece(catalog, "rail.straight");
    const auto start = straight == nullptr
                           ? std::nullopt
                           : positionPort(straight->ports.front().geometry, first.pose);
    if (!start || !portsMeet(*start, builder.open)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    if (!northSpur || !southSpur) {
        return std::unexpected(DemoCircuitError::MissingPiece);
    }
    // Voie déviée nord : elle part vers le nord-est, une courbe à droite la redresse vers l'est.
    builder.open = *northSpur;
    repeat(1, "rail.curve_r40", "entry", "exit");
    repeat(1, "rail.straight", "entry", "exit");
    repeat(1, section, "entry", "exit");
    repeat(1, "rail.straight", "entry", "exit");
    // Voie déviée sud : l'aiguillage pris en talon la lance vers l'est-sud-est ; une courbe à
    // gauche (raccordée par sa sortie) la redresse vers l'est.
    builder.open = *southSpur;
    repeat(1, "rail.curve_r40", "exit", "entry");
    repeat(3, "rail.straight", "entry", "exit");
    if (error) {
        return std::unexpected(*error);
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit le circuit de recette du relief (P6.C) : un ovale posé à un étage
 *        (kStoreyPlates) qui enjambe une ligne droite au sol.
 * @param catalog Catalogue validé contenant rail.straight et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeStoreyDemoCircuit(const RailCatalog &catalog) {
    // Port virtuel de départ : extrémité ouest de la ligne nord, un étage au-dessus du plateau,
    // sortie vers l'est (cap 8). Les poses héritent de son altitude par snapRailPose.
    Builder builder{catalog, {}, {{-6.0, -5.0}, kStoreyPlates, 8, catalog.gauge}};
    std::optional<DemoCircuitError> error;
    const auto repeat = [&builder, &error](int count, std::string_view type) {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, "entry", "exit");
        }
    };
    repeat(6, "rail.straight");
    repeat(8, "rail.curve_r40");
    repeat(6, "rail.straight");
    repeat(8, "rail.curve_r40");
    if (error) {
        return std::unexpected(*error);
    }
    const auto &first = builder.rails.rails().front();
    const auto *straight = findCatalogPiece(catalog, "rail.straight");
    const auto start = straight == nullptr
                           ? std::nullopt
                           : positionPort(straight->ports.front().geometry, first.pose);
    if (!start || !portsMeet(*start, builder.open)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    // Ligne au sol, du sud vers le nord (cap 0), sous les lignes nord et sud de l'ovale.
    builder.open = {{-1.0, 9.0}, kMinAltitudePlates, 0, catalog.gauge};
    repeat(9, "rail.straight");
    if (error) {
        return std::unexpected(*error);
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit la boucle des rampes, avec sa voie au sol en impasse à une abscisse donnée.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @param spurX Abscisse de la voie au sol qui passe sous la section en hauteur, en unités.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeRampLoop(const RailCatalog &catalog,
                                                             double spurX) {
    // Rampes par étage : 10 pièces de 4 plaques.
    constexpr int kRampsPerStorey{10};
    // Port virtuel de départ : pied de la montée, au sol, sortie vers l'est (cap 8).
    Builder builder{catalog, {}, {{-24.0, -5.0}, kMinAltitudePlates, 8, catalog.gauge}};
    std::optional<DemoCircuitError> error;
    const auto repeat = [&builder, &error](int count, std::string_view type, std::string_view join,
                                           std::string_view out) {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, join, out);
        }
    };
    // Montée : chaque rampe est accrochée par son port bas ; descente : par son port haut.
    repeat(kRampsPerStorey, "rail.ramp", "entry", "exit");
    repeat(4, "rail.straight", "entry", "exit");
    repeat(kRampsPerStorey, "rail.ramp", "exit", "entry");
    repeat(8, "rail.curve_r40", "entry", "exit");
    repeat(24, "rail.straight", "entry", "exit");
    repeat(8, "rail.curve_r40", "entry", "exit");
    if (error) {
        return std::unexpected(*error);
    }
    const auto &first = builder.rails.rails().front();
    const auto *ramp = findCatalogPiece(catalog, "rail.ramp");
    const auto start =
        ramp == nullptr ? std::nullopt : positionPort(ramp->ports.front().geometry, first.pose);
    if (!start || !portsMeet(*start, builder.open)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    // Voie au sol en impasse, du nord vers le sud (cap 16), sous la section en hauteur.
    builder.open = {{spurX, -11.0}, kMinAltitudePlates, 16, catalog.gauge};
    repeat(6, "rail.straight", "entry", "exit");
    if (error) {
        return std::unexpected(*error);
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit le circuit de recette de la rampe (P6.D) : une boucle qui monte d'un étage,
 *        passe au-dessus d'une voie au sol puis redescend.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeRampDemoCircuit(const RailCatalog &catalog) {
    // Voie au sol au milieu d'un droit, entre les supports de X = 0 et X = 2.
    return makeRampLoop(catalog, 1.0);
}

/**
 * @brief Construit le circuit de recette du pont (P6.F) : la boucle des rampes dont les trois
 *        premiers droits en hauteur sont pontés au-dessus d'une voie au sol.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeBridgeDemoCircuit(const RailCatalog &catalog) {
    // La voie au sol passe sous le raccord X = 0, où un support du viaduc la couperait : seul le
    // pont, sans colonne sous ses raccords internes, la laisse passer.
    auto rails = makeRampLoop(catalog, 0.0);
    if (!rails) {
        return rails;
    }
    // Ordre de pose : 10 rampes montantes, puis les 4 droits en hauteur (index 10 à 13).
    constexpr std::size_t kFirstHighStraight{10};
    constexpr std::size_t kBridgedStraights{3};
    const auto all = rails->rails();
    if (all.size() < kFirstHighStraight + kBridgedStraights) {
        return std::unexpected(DemoCircuitError::InvalidGeometry);
    }
    std::vector<core::InstanceId> bridged;
    for (std::size_t index = 0; index < kBridgedStraights; ++index) {
        bridged.push_back(all[kFirstHighStraight + index].id);
    }
    if (!rails->setBridged(bridged, true)) {
        return std::unexpected(DemoCircuitError::PlacementRejected);
    }
    return rails;
}

/**
 * @brief Construit le huit de recette du relief (P6.G) : une branche au sol et une branche qui
 *        monte d'un étage, franchit la première sur un pont et redescend.
 * @param catalog Catalogue validé contenant rail.straight, rail.ramp et rail.curve_r40.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError>
makeInfinityLoopDemoCircuit(const RailCatalog &catalog) {
    // Rampes par étage : 10 pièces de 4 plaques.
    constexpr int kRampsPerStorey{10};
    // Droits en hauteur entre la montée et la descente, tous pontés.
    constexpr int kHighStraights{3};
    // Pièces de chaque branche croisée ; la branche au sol a la même longueur que la haute.
    constexpr int kBranchPieces{2 * kRampsPerStorey + kHighStraights};
    // Droits de chacun des deux côtés d'une boucle.
    constexpr int kLobeSidePieces{9};
    // Courbes R40 d'un quart de tour (4 × 22,5 degrés).
    constexpr int kQuarterCurves{4};
    // Fermeture : une boucle tourne de 270 degrés en trois quarts de cercle de rayon 5 séparés
    // par deux côtés parallèles aux branches. Elle relie les extrémités des deux branches si leur
    // demi-longueur, en unités, vaut le rayon plus la longueur d'un côté (2 unités par droit) :
    // 23 = 5 + 2 × 9. Tout le tracé reste alors sur des droites X ou Z entières.
    static_assert(kBranchPieces == 5 + 2 * kLobeSidePieces);
    // Port virtuel de départ : extrémité sud de la branche au sol, en X = 0, cap au nord (0).
    Builder builder{
        catalog,
        {},
        {{0.0, static_cast<double>(kBranchPieces)}, kMinAltitudePlates, 0, catalog.gauge}};
    std::optional<DemoCircuitError> error;
    const auto repeat = [&builder, &error](int count, std::string_view type, std::string_view join,
                                           std::string_view out) {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, join, out);
        }
    };
    // Boucle d'un côté du huit : trois quarts de tour séparés par deux côtés droits. Les courbes
    // accrochées par leur entrée tournent à droite (boucle est), par leur sortie à gauche (ouest).
    const auto lobe = [&repeat](std::string_view join, std::string_view out) {
        repeat(kQuarterCurves, "rail.curve_r40", join, out);
        repeat(kLobeSidePieces, "rail.straight", "entry", "exit");
        repeat(kQuarterCurves, "rail.curve_r40", join, out);
        repeat(kLobeSidePieces, "rail.straight", "entry", "exit");
        repeat(kQuarterCurves, "rail.curve_r40", join, out);
    };
    // Branche au sol vers le nord, sous le pont en son milieu (origine du plateau).
    repeat(kBranchPieces, "rail.straight", "entry", "exit");
    lobe("entry", "exit");
    // Branche haute vers l'ouest : montée, droits pontés au-dessus de l'origine, descente.
    repeat(kRampsPerStorey, "rail.ramp", "entry", "exit");
    const std::size_t firstHigh = builder.rails.size();
    repeat(kHighStraights, "rail.straight", "entry", "exit");
    repeat(kRampsPerStorey, "rail.ramp", "exit", "entry");
    lobe("exit", "entry");
    if (error) {
        return std::unexpected(*error);
    }
    const auto &first = builder.rails.rails().front();
    const auto *straight = findCatalogPiece(catalog, "rail.straight");
    const auto start = straight == nullptr
                           ? std::nullopt
                           : positionPort(straight->ports.front().geometry, first.pose);
    if (!start || !portsMeet(*start, builder.open)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    const auto all = builder.rails.rails();
    std::vector<core::InstanceId> bridged;
    for (std::size_t index = 0; index < static_cast<std::size_t>(kHighStraights); ++index) {
        bridged.push_back(all[firstHigh + index].id);
    }
    if (!builder.rails.setBridged(bridged, true)) {
        return std::unexpected(DemoCircuitError::PlacementRejected);
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit le circuit de recette de la courbe R56 (P6.H) : ovale R56 à un étage autour
 *        d'un ovale R40 au sol, à 2 unités d'entraxe.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40 et rail.curve_r56.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError>
makeConcentricDemoCircuit(const RailCatalog &catalog) {
    // Droits de chaque ligne droite d'un ovale.
    constexpr int kSidePieces{6};
    // Courbes d'un demi-cercle (8 × 22,5 degrés).
    constexpr int kHalfCircle{8};
    Builder builder{catalog, {}, {}};
    std::optional<DemoCircuitError> error;
    const auto repeat = [&builder, &error](int count, std::string_view type) {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, "entry", "exit");
        }
    };
    // Un ovale part de l'extrémité ouest de sa ligne nord, cap à l'est (8), et doit se refermer
    // sur l'entrée de son premier droit. Les rayons de 5 et 7 unités placent ses lignes en
    // Z = ±rayon, autour des mêmes centres X = ±6 : les deux ovales sont concentriques.
    const auto oval = [&](double radius, Plates altitude, std::string_view curve) {
        const std::size_t first = builder.rails.size();
        builder.open = {{-6.0, -radius}, altitude, 8, catalog.gauge};
        repeat(kSidePieces, "rail.straight");
        repeat(kHalfCircle, curve);
        repeat(kSidePieces, "rail.straight");
        repeat(kHalfCircle, curve);
        if (error) {
            return false;
        }
        const auto *straight = findCatalogPiece(catalog, "rail.straight");
        const auto start = straight == nullptr ? std::nullopt
                                               : positionPort(straight->ports.front().geometry,
                                                              builder.rails.rails()[first].pose);
        return start && portsMeet(*start, builder.open);
    };
    const bool outer = oval(7.0, kStoreyPlates, "rail.curve_r56");
    if (error) {
        return std::unexpected(*error);
    }
    if (!outer) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    const bool inner = oval(5.0, kMinAltitudePlates, "rail.curve_r40");
    if (error) {
        return std::unexpected(*error);
    }
    if (!inner) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    // Demi-cercle est de l'ovale extérieur : pièces d'index 6 à 13 dans l'ordre de pose.
    const auto all = builder.rails.rails();
    std::vector<core::InstanceId> bridged;
    for (int index = 0; index < kHalfCircle; ++index) {
        bridged.push_back(all[static_cast<std::size_t>(kSidePieces + index)].id);
    }
    if (!builder.rails.setBridged(bridged, true)) {
        return std::unexpected(DemoCircuitError::PlacementRejected);
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit le circuit de recette des courbes TrixBrix (P6.J) : six ovales concentriques
 *        au sol de la R120 à la R40, et un cercle de seize R32.
 * @param catalog Catalogue validé contenant rail.straight et les sept courbes.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeCurvesDemoCircuit(const RailCatalog &catalog) {
    /** @brief Courbe d'un ovale : identifiant, rayon et pièces par demi-cercle. */
    struct OvalCurve {
        /** @brief Identifiant catalogue de la courbe. */
        std::string_view type;
        /** @brief Rayon à l'axe de la voie, en unités. */
        double radius;
        /** @brief Nombre de courbes d'un demi-cercle (8 à 22,5°, 16 à 11,25°). */
        int halfCircle;
    };
    // De l'extérieur vers l'intérieur : la locomotive est posée sur le premier ovale.
    constexpr std::array kOvals{
        OvalCurve{"rail.curve_r120", 15.0, 16}, OvalCurve{"rail.curve_r104", 13.0, 16},
        OvalCurve{"rail.curve_r88", 11.0, 16},  OvalCurve{"rail.curve_r72", 9.0, 16},
        OvalCurve{"rail.curve_r56", 7.0, 8},    OvalCurve{"rail.curve_r40", 5.0, 8}};
    // Droits de chaque ligne droite d'un ovale.
    constexpr int kSidePieces{6};
    Builder builder{catalog, {}, {}};
    std::optional<DemoCircuitError> error;
    const auto repeat = [&builder, &error](int count, std::string_view type) {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, "entry", "exit");
        }
    };
    // Vérifie que la boucle commencée au rail first retrouve l'entrée de ce rail.
    const auto closes = [&builder, &catalog](std::size_t first) {
        const auto &rail = builder.rails.rails()[first];
        const auto *piece = findCatalogPiece(catalog, rail.type.value);
        const auto start = piece == nullptr
                               ? std::nullopt
                               : positionPort(piece->ports.front().geometry, rail.pose);
        return start && portsMeet(*start, builder.open);
    };
    for (const auto &oval : kOvals) {
        const std::size_t first = builder.rails.size();
        // Extrémité ouest de la ligne nord, cap à l'est (8).
        builder.open = {{-6.0, -oval.radius}, kMinAltitudePlates, 8, catalog.gauge};
        repeat(kSidePieces, "rail.straight");
        repeat(oval.halfCircle, oval.type);
        repeat(kSidePieces, "rail.straight");
        repeat(oval.halfCircle, oval.type);
        if (error) {
            return std::unexpected(*error);
        }
        if (!closes(first)) {
            return std::unexpected(DemoCircuitError::NotClosed);
        }
    }
    // Cercle de R32 centré en (30, 0) : départ au nord, cap à l'est, seize virages à droite.
    const std::size_t circle = builder.rails.size();
    builder.open = {{30.0, -4.0}, kMinAltitudePlates, 8, catalog.gauge};
    repeat(16, "rail.curve_r32");
    if (error) {
        return std::unexpected(*error);
    }
    if (!closes(circle)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit le circuit de recette des routes (P8.A2).
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40, rail.level_crossing
 *        et les routes.
 * @return Liste des pièces raccordées, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeRoadsDemoCircuit(const RailCatalog &catalog) {
    Builder builder{catalog, {}, {}};
    std::optional<DemoCircuitError> error;
    const auto put = [&builder, &error](std::string_view type) {
        if (!error) {
            error = builder.place(type, "entry", "exit");
        }
    };
    const auto repeat = [&put](int count, std::string_view type) {
        for (int index = 0; index < count; ++index) {
            put(type);
        }
    };
    // Vérifie que la boucle commencée à la pièce first retrouve l'entrée de cette pièce.
    const auto closes = [&builder, &catalog](std::size_t first) {
        const auto &rail = builder.rails.rails()[first];
        const auto *piece = findCatalogPiece(catalog, rail.type.value);
        const auto start = piece == nullptr
                               ? std::nullopt
                               : positionPort(piece->ports.front().geometry, rail.pose);
        return start && portsMeet(*start, builder.open);
    };
    // Traverse la route d'un passage à niveau déjà posé : du port routier qui rencontre le port
    // ouvert vers le port routier opposé.
    const auto crossOver = [&builder, &catalog, &error](std::size_t index) {
        const auto &rail = builder.rails.rails()[index];
        const auto *piece = findCatalogPiece(catalog, rail.type.value);
        const auto *west = piece == nullptr ? nullptr : findCatalogPort(*piece, "west");
        const auto *east = piece == nullptr ? nullptr : findCatalogPort(*piece, "east");
        if (error || west == nullptr || east == nullptr) {
            error = error.value_or(DemoCircuitError::MissingPiece);
            return;
        }
        const auto westPort = positionPort(west->geometry, rail.pose);
        const auto eastPort = positionPort(east->geometry, rail.pose);
        if (westPort && eastPort && portsMeet(*westPort, builder.open)) {
            builder.open = *eastPort;
        } else if (westPort && eastPort && portsMeet(*eastPort, builder.open)) {
            builder.open = *westPort;
        } else {
            error = DemoCircuitError::NotClosed;
        }
    };
    // Ovale R40 au centre : ligne nord de X = -3 à 5, cap à l'est, virages à droite ; un droit
    // et un passage à niveau par côté.
    builder.open = {{-3.0, -3.0}, kMinAltitudePlates, 8, catalog.gauge};
    put("rail.straight");
    const std::size_t northCrossing = builder.rails.size();
    put("rail.level_crossing");
    repeat(8, "rail.curve_r40");
    const std::size_t southCrossing = builder.rails.size();
    put("rail.level_crossing");
    put("rail.straight");
    repeat(8, "rail.curve_r40");
    if (error) {
        return std::unexpected(*error);
    }
    if (!closes(0)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    // Boucle routière, dans le sens horaire vu du dessus, depuis l'entrée du rond-point.
    const std::size_t loop = builder.rails.size();
    builder.open = {{-16.0, 8.0}, kMinAltitudePlates, 0, kRoadGauge};
    put("road.roundabout");
    const auto roundaboutWest = builder.lastPort("road.roundabout", "west");
    put("road.straight");
    put("road.curve");
    repeat(2, "road.straight");
    put("road.cross_lights");
    const auto crossNorth = builder.lastPort("road.cross_lights", "west");
    const auto crossSouth = builder.lastPort("road.cross_lights", "east");
    put("road.straight");
    put("road.curve");
    put("road.tee_stop");
    repeat(2, "road.straight");
    put("road.curve");
    repeat(5, "road.straight");
    put("road.curve");
    if (error) {
        return std::unexpected(*error);
    }
    if (!closes(loop)) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    // Impasses d'une droite sur les bras libres tournés vers l'extérieur de la boucle.
    for (const auto &port : {roundaboutWest, crossNorth}) {
        if (!port) {
            return std::unexpected(DemoCircuitError::InvalidGeometry);
        }
        builder.open = *port;
        put("road.straight");
    }
    // Route intérieure : du bras sud du carrefour à travers les deux passages à niveau.
    if (!crossSouth) {
        return std::unexpected(DemoCircuitError::InvalidGeometry);
    }
    builder.open = *crossSouth;
    put("road.straight");
    crossOver(northCrossing);
    put("road.straight");
    crossOver(southCrossing);
    if (error) {
        return std::unexpected(*error);
    }
    // Lampadaires (P8.B2) dans les coins libres, au creux des virages et près des passages.
    constexpr std::array<std::array<double, 2>, 4> kLamps{
        {{-12.5, 10.0}, {-2.0, 11.0}, {12.5, -10.0}, {-8.0, -10.0}}};
    for (const auto &[x, z] : kLamps) {
        const RailPose pose{static_cast<std::int64_t>(std::llround(x * kPoseScale)),
                            static_cast<std::int64_t>(std::llround(z * kPoseScale)),
                            kMinAltitudePlates, 0};
        if (!builder.rails.add(core::TypeId{"decor.street_lamp"}, pose)) {
            return std::unexpected(DemoCircuitError::PlacementRejected);
        }
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit la petite ville de démonstration : voie fermée avec pont et passage à
 *        niveau, routes sans impasse.
 * @param catalog Catalogue validé.
 * @return Liste des pièces raccordées, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeTownDemoCircuit(const RailCatalog &catalog) {
    Builder builder{catalog, {}, {}};
    std::optional<DemoCircuitError> error;
    // Pose count pièces, raccordées par join, le port out devenant le port ouvert.
    const auto repeat = [&builder, &error](int count, std::string_view type,
                                           std::string_view join = "entry",
                                           std::string_view out = "exit") {
        for (int index = 0; index < count && !error; ++index) {
            error = builder.place(type, join, out);
        }
    };
    // Vérifie que le port ouvert rencontre un port attendu.
    const auto meets = [&builder](const std::optional<RailPort> &port) {
        return port && portsMeet(*port, builder.open);
    };

    // Voie : ligne ouest vers le nord, montée, pont, descente, demi-tour nord, ligne est vers le
    // sud avec son passage à niveau, demi-tour sud.
    builder.open = {{-8.0, 25.0}, kMinAltitudePlates, 0, catalog.gauge};
    repeat(1, "rail.straight");
    repeat(10, "rail.ramp");
    const std::size_t firstHigh = builder.rails.size();
    repeat(3, "rail.straight");
    repeat(10, "rail.ramp", "exit", "entry");
    repeat(1, "rail.straight");
    repeat(4, "rail.curve_r40");
    repeat(3, "rail.straight");
    repeat(4, "rail.curve_r40");
    repeat(11, "rail.straight");
    repeat(1, "rail.level_crossing");
    const auto crossingWest = builder.lastPort("rail.level_crossing", "west");
    const auto crossingEast = builder.lastPort("rail.level_crossing", "east");
    repeat(11, "rail.straight");
    repeat(4, "rail.curve_r40");
    repeat(3, "rail.straight");
    repeat(4, "rail.curve_r40");
    if (error) {
        return std::unexpected(*error);
    }
    const auto *straight = findCatalogPiece(catalog, "rail.straight");
    if (straight == nullptr || !meets(positionPort(straight->ports.front().geometry,
                                                   builder.rails.rails().front().pose))) {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    std::vector<core::InstanceId> bridged;
    for (std::size_t index = 0; index < 3; ++index) {
        bridged.push_back(builder.rails.rails()[firstHigh + index].id);
    }
    if (!builder.rails.setBridged(bridged, true)) {
        return std::unexpected(DemoCircuitError::PlacementRejected);
    }

    // Rue principale vers l'est : rond-point, 6 droites sous le pont, passage à niveau,
    // 2 droites, carrefour à feux.
    builder.open = {{-31.0, 0.0}, kMinAltitudePlates, 8, kRoadGauge};
    repeat(1, "road.roundabout");
    const auto roundaboutNorth = builder.lastPort("road.roundabout", "west");
    const auto roundaboutSouth = builder.lastPort("road.roundabout", "east");
    const auto roundaboutWest = builder.lastPort("road.roundabout", "entry");
    repeat(6, "road.straight");
    if (error || !crossingWest || !crossingEast) {
        return std::unexpected(error.value_or(DemoCircuitError::MissingPiece));
    }
    // Traversée du passage à niveau : du port routier rencontré vers le port opposé.
    if (portsMeet(*crossingEast, builder.open)) {
        builder.open = *crossingWest;
    } else if (portsMeet(*crossingWest, builder.open)) {
        builder.open = *crossingEast;
    } else {
        return std::unexpected(DemoCircuitError::NotClosed);
    }
    repeat(2, "road.straight");
    repeat(1, "road.cross_lights");
    const auto crossNorth = builder.lastPort("road.cross_lights", "west");
    const auto crossSouth = builder.lastPort("road.cross_lights", "east");
    const auto crossEast = builder.lastPort("road.cross_lights", "exit");
    if (error || !roundaboutNorth || !roundaboutSouth || !roundaboutWest || !crossEast) {
        return std::unexpected(error.value_or(DemoCircuitError::MissingPiece));
    }

    // Arcs nord et sud : du bras du rond-point au bras du carrefour ; le quart de tour R56 côté
    // rond-point et R40 côté carrefour rattrape leur différence de taille.
    const auto arch = [&](const RailPort &from, std::string_view join, std::string_view out) {
        builder.open = from;
        repeat(6, "road.straight");
        repeat(4, "road.curve_r56", join, out);
        repeat(9, "road.straight");
        repeat(4, "road.curve_r40", join, out);
        repeat(7, "road.straight");
    };
    arch(*roundaboutNorth, "entry", "exit");
    if (error || !meets(crossNorth)) {
        return std::unexpected(error.value_or(DemoCircuitError::NotClosed));
    }
    arch(*roundaboutSouth, "exit", "entry");
    if (error || !meets(crossSouth)) {
        return std::unexpected(error.value_or(DemoCircuitError::NotClosed));
    }

    // Rocade par le nord, en tournant à gauche : du bras est du carrefour au bras ouest du
    // rond-point.
    builder.open = *crossEast;
    repeat(1, "road.curve", "exit", "entry");
    repeat(8, "road.straight");
    repeat(4, "road.curve_r56", "exit", "entry");
    repeat(14, "road.straight");
    repeat(4, "road.curve_r56", "exit", "entry");
    repeat(8, "road.straight");
    repeat(1, "road.curve", "exit", "entry");
    if (error || !meets(roundaboutWest)) {
        return std::unexpected(error.value_or(DemoCircuitError::NotClosed));
    }

    // Lampadaires le long de la rue principale et des arcs, hors des chaussées.
    constexpr std::array<std::array<double, 2>, 6> kLamps{
        {{-15.0, -3.5}, {-1.0, 3.5}, {15.0, -3.5}, {-28.5, -20.0}, {26.5, 20.0}, {0.0, -40.5}}};
    for (const auto &[x, z] : kLamps) {
        const RailPose pose{static_cast<std::int64_t>(std::llround(x * kPoseScale)),
                            static_cast<std::int64_t>(std::llround(z * kPoseScale)),
                            kMinAltitudePlates, 0};
        if (!builder.rails.add(core::TypeId{"decor.street_lamp"}, pose)) {
            return std::unexpected(DemoCircuitError::PlacementRejected);
        }
    }

    // Arbres (N4.6) : chacun passe par preparePlacement comme une pose du joueur, donc aucun ne
    // mord sur une voie, une route, une pile du pont ou un autre décor.
    for (std::size_t index = 0; index < kTownTrees.size(); ++index) {
        const auto &tree = kTownTrees[index];
        const RailPose pose{static_cast<std::int64_t>(std::llround(tree.x * kPoseScale)),
                            static_cast<std::int64_t>(std::llround(tree.z * kPoseScale)),
                            kMinAltitudePlates, tree.heading};
        const core::TypeId type{std::string(tree.type)};
        const auto prepared = preparePlacement(catalog, builder.rails, type, pose);
        if (!prepared || !builder.rails.add(type, prepared->pose, townTreeSeed(index))) {
            return std::unexpected(DemoCircuitError::PlacementRejected);
        }
    }
    return std::move(builder.rails);
}

/**
 * @brief Construit le circuit de recette de la famille des aiguillages (N5) : chaque aiguillage du
 *        catalogue retenu par le filtre, entouré de ses bras de droits, les étoiles rangées par
 *        rangées sur le plateau.
 * @param catalog Catalogue validé contenant rail.straight et les aiguillages.
 * @param prefixes Débuts des identifiants retenus parmi les aiguillages et les croisements ;
 *        un préfixe vide retient toutes ces pièces.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError>
makeTurnoutFamilyDemoCircuit(const RailCatalog &catalog,
                             std::span<const std::string_view> prefixes) {
    const auto *straight = findCatalogPiece(catalog, "rail.straight");
    if (straight == nullptr) {
        return std::unexpected(DemoCircuitError::MissingPiece);
    }
    const auto origin = makeRailPose({0.0, 0.0}, 0, 0);
    if (!origin) {
        return std::unexpected(DemoCircuitError::InvalidGeometry);
    }
    // Chaque étoile est d'abord construite autour de l'origine, avec son encombrement : les
    // extrémités de port de ses rails, élargies d'une demi-traverse.
    /** @brief Étoile d'un aiguillage construite autour de l'origine. */
    struct Star {
        /** @brief Rails dans l'ordre de pose : bras d'entrée, aiguillage, autres bras. */
        std::vector<std::pair<core::TypeId, RailPose>> pieces;
        /** @brief Bord ouest de l'encombrement, en unités. */
        double minX{};
        /** @brief Bord est de l'encombrement, en unités. */
        double maxX{};
        /** @brief Bord nord de l'encombrement, en unités. */
        double minZ{};
        /** @brief Bord sud de l'encombrement, en unités. */
        double maxZ{};
    };
    std::vector<Star> stars;
    for (const auto &turnout : catalog.pieces) {
        const bool retained = std::ranges::any_of(prefixes, [&turnout](std::string_view prefix) {
            return turnout.id.starts_with(prefix);
        });
        if ((turnout.family != "turnout" && turnout.family != "crossing") || !retained) {
            continue;
        }
        Star star;
        for (const auto &port : turnout.ports) {
            auto open = positionPort(port.geometry, *origin);
            // Aux ports de départ des routes, le droit rejoint l'aiguillage par sa sortie : son
            // sens Forward mène à l'aiguillage. Le bras de l'entrée est posé en premier, du plus
            // éloigné au plus proche, pour que la locomotive y soit posée face à l'aiguillage.
            const bool source =
                std::ranges::any_of(turnout.routes, [&port](const CatalogRoute &route) {
                    return route.from == port.id;
                });
            const std::size_t local = source ? 1 : 0;
            std::vector<RailPose> arm;
            for (std::size_t count = 0; count < kTurnoutFamilyArm && open; ++count) {
                const auto at = snapRailPose(straight->ports[local].geometry, *open);
                if (!at) {
                    return std::unexpected(DemoCircuitError::InvalidGeometry);
                }
                arm.push_back(*at);
                open = positionPort(straight->ports[1 - local].geometry, *at);
            }
            if (!open) {
                return std::unexpected(DemoCircuitError::InvalidGeometry);
            }
            if (port.id == "entry") {
                std::ranges::reverse(arm);
            }
            for (const auto &at : arm) {
                star.pieces.emplace_back(core::TypeId{straight->id}, at);
            }
            if (port.id == "entry") {
                star.pieces.emplace_back(core::TypeId{turnout.id}, *origin);
            }
        }
        star.minX = star.maxX = star.minZ = star.maxZ = 0.0;
        for (const auto &[type, at] : star.pieces) {
            const auto *definition = findCatalogPiece(catalog, type.value);
            for (const auto &port : definition->ports) {
                const auto end = positionPort(port.geometry, at);
                if (!end) {
                    return std::unexpected(DemoCircuitError::InvalidGeometry);
                }
                star.minX = std::min(star.minX, end->point.x - 0.5);
                star.maxX = std::max(star.maxX, end->point.x + 0.5);
                star.minZ = std::min(star.minZ, end->point.z - 0.5);
                star.maxZ = std::max(star.maxZ, end->point.z + 0.5);
            }
        }
        stars.push_back(std::move(star));
    }
    if (stars.empty()) {
        return std::unexpected(DemoCircuitError::MissingPiece);
    }
    // Rangement en rangées : une rangée est remplie de l'ouest vers l'est puis la suivante
    // commence au sud de la plus profonde étoile de la précédente ; l'ensemble est ensuite centré
    // sur le plateau, où la caméra regarde au démarrage. Les décalages sont des unités entières
    // pour garder des poses lisibles.
    constexpr double kEdge = core::FlatBoard::kHalfExtent - 1.0;
    std::vector<std::pair<double, double>> offsets;
    double cursorX = 0.0;
    double rowZ = 0.0;
    double rowDepth = 0.0;
    double right = 0.0;
    for (const auto &star : stars) {
        const double width = star.maxX - star.minX;
        if (cursorX + width > 2.0 * kEdge && cursorX > 0.0) {
            cursorX = 0.0;
            rowZ += rowDepth + kTurnoutFamilyGap;
            rowDepth = 0.0;
        }
        offsets.emplace_back(std::ceil(cursorX - star.minX), std::ceil(rowZ - star.minZ));
        cursorX = offsets.back().first + star.maxX + kTurnoutFamilyGap;
        right = std::max(right, offsets.back().first + star.maxX);
        rowDepth = std::max(rowDepth, offsets.back().second + star.maxZ - rowZ);
    }
    const double shiftX = std::round(-right * 0.5);
    const double shiftZ = std::round(-(rowZ + rowDepth) * 0.5);
    if (right > 2.0 * kEdge || rowZ + rowDepth > 2.0 * kEdge) {
        return std::unexpected(DemoCircuitError::PlacementRejected);
    }
    PlacedRailList rails;
    for (std::size_t index = 0; index < stars.size(); ++index) {
        const auto offsetX = static_cast<std::int64_t>(offsets[index].first + shiftX);
        const auto offsetZ = static_cast<std::int64_t>(offsets[index].second + shiftZ);
        for (auto [type, at] : stars[index].pieces) {
            at.x += offsetX * kPoseScale;
            at.z += offsetZ * kPoseScale;
            if (!rails.add(type, at)) {
                return std::unexpected(DemoCircuitError::PlacementRejected);
            }
        }
    }
    return rails;
}

} // namespace tinytracks::railway
