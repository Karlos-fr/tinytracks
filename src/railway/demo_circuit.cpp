/**
 * @file demo_circuit.cpp
 * @brief Construit pièce par pièce la boucle de démonstration à trois croisements et les
 *        circuits de recette de développement (aiguillages, étage, rampe).
 */
#include "railway/demo_circuit.hpp"

#include "railway/rail_pose.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

/** @brief Nature d'une étape du tracé. */
enum class StepKind : std::uint8_t {
    /** @brief Droits successifs. */
    Straight,
    /** @brief Courbes tournant à droite (raccordées par leur entrée). */
    CurveRight,
    /** @brief Courbes tournant à gauche (raccordées par leur sortie). */
    CurveLeft,
    /** @brief Nouveau croisement, traversé d'ouest en est. */
    NewCrossing,
    /** @brief Traversée d'un croisement déjà posé, par sa voie restante. */
    PassExisting,
};

/** @brief Étape du tracé : nature et nombre de pièces. */
struct Step {
    /** @brief Nature de l'étape. */
    StepKind kind;
    /** @brief Nombre de pièces ou de traversées. */
    int count;
};

/**
 * @brief Tracé de la boucle, à partir de l'extrémité ouest de la ligne médiane, cap à l'est.
 *
 * Ligne médiane et ses trois croisements, demi-cercle est vers la ligne sud, coin sud-ouest
 * vers le nord, croisement 1, demi-cercle intérieur nord, croisement 2, demi-cercle
 * intérieur sud, croisement 3, coin nord-est, ligne nord et demi-cercle ouest.
 */
constexpr std::array kSteps{
    Step{StepKind::Straight, 1},   Step{StepKind::NewCrossing, 1},
    Step{StepKind::Straight, 4},   Step{StepKind::NewCrossing, 1},
    Step{StepKind::Straight, 4},   Step{StepKind::NewCrossing, 1},
    Step{StepKind::Straight, 1},   Step{StepKind::CurveRight, 8},
    Step{StepKind::Straight, 9},   Step{StepKind::CurveRight, 4},
    Step{StepKind::Straight, 2},   Step{StepKind::PassExisting, 1},
    Step{StepKind::CurveRight, 8}, Step{StepKind::PassExisting, 1},
    Step{StepKind::CurveLeft, 8},  Step{StepKind::PassExisting, 1},
    Step{StepKind::Straight, 2},   Step{StepKind::CurveLeft, 4},
    Step{StepKind::Straight, 9},   Step{StepKind::CurveLeft, 8},
};

/**
 * @brief Recherche une définition par identifiant.
 * @param catalog Catalogue validé.
 * @param id Identifiant stable demandé.
 * @return Pointeur non propriétaire ou nullptr.
 */
const tinytracks::railway::CatalogPiece *findPiece(const tinytracks::railway::RailCatalog &catalog,
                                                   std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    return found == catalog.pieces.end() ? nullptr : &*found;
}

/**
 * @brief Recherche un port nommé dans une définition.
 * @param piece Définition validée.
 * @param id Identifiant du port.
 * @return Pointeur non propriétaire ou nullptr.
 */
const tinytracks::railway::CatalogPort *findPort(const tinytracks::railway::CatalogPiece &piece,
                                                 std::string_view id) {
    const auto found = std::ranges::find(piece.ports, id, &tinytracks::railway::CatalogPort::id);
    return found == piece.ports.end() ? nullptr : &*found;
}

/** @brief État courant de la construction : liste, port ouvert et premier port. */
struct Builder {
    /** @brief Catalogue validé, non propriétaire. */
    const tinytracks::railway::RailCatalog &catalog;
    /** @brief Rails posés. */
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
        const auto *piece = findPiece(catalog, type);
        const auto *joinPort = piece == nullptr ? nullptr : findPort(*piece, join);
        const auto *outPort = piece == nullptr ? nullptr : findPort(*piece, out);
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
        const auto *piece = findPiece(catalog, type);
        const auto *port = piece == nullptr ? nullptr : findPort(*piece, id);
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
            const auto *piece = findPiece(catalog, rail.type.value);
            if (piece == nullptr) {
                return DemoCircuitError::MissingPiece;
            }
            for (const auto &route : piece->routes) {
                for (const auto &[entry, exit] :
                     {std::pair{route.from, route.to}, std::pair{route.to, route.from}}) {
                    const auto *port = findPort(*piece, entry);
                    const auto *other = findPort(*piece, exit);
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

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Construit la boucle de démonstration : 32 droits, 40 courbes R40 et 3 croisements.
 * @param catalog Catalogue validé contenant rail.straight, rail.curve_r40 et rail.crossing_90.
 * @return Liste des rails raccordés, ou motif d'échec.
 */
std::expected<PlacedRailList, DemoCircuitError> makeDemoCircuit(const RailCatalog &catalog) {
    // Port virtuel de départ : extrémité ouest de la ligne médiane, sortie vers l'est (cap 8).
    Builder builder{catalog, {}, {{-13.0, 0.0}, 0, 8, catalog.gauge}};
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
            }
            if (error) {
                return std::unexpected(*error);
            }
        }
    }
    // La boucle doit retrouver l'entrée de la toute première pièce.
    const auto &first = builder.rails.rails().front();
    const auto *straight = findPiece(catalog, "rail.straight");
    const auto start = straight == nullptr
                           ? std::nullopt
                           : positionPort(straight->ports.front().geometry, first.pose);
    if (!start || !portsMeet(*start, builder.open)) {
        return std::unexpected(DemoCircuitError::NotClosed);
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
    repeat(3, "rail.straight", "entry", "exit");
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
    const auto *straight = findPiece(catalog, "rail.straight");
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
    repeat(3, "rail.straight", "entry", "exit");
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
    const auto *straight = findPiece(catalog, "rail.straight");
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
    const auto *ramp = findPiece(catalog, "rail.ramp");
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

} // namespace tinytracks::railway
