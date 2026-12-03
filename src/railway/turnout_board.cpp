/**
 * @file turnout_board.cpp
 * @brief Implémente les positions commandées des aiguillages, leurs transitions et la recherche
 *        du levier visé.
 */
#include "railway/turnout_board.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

/**
 * @brief Recherche une définition par identifiant de type.
 * @param catalog Catalogue à parcourir.
 * @param id Identifiant stable du type.
 * @return Pointeur non propriétaire, ou nullptr si le type est absent.
 */
const tinytracks::railway::CatalogPiece *findPiece(const tinytracks::railway::RailCatalog &catalog,
                                                   std::string_view id) {
    const auto found =
        std::ranges::find(catalog.pieces, id, &tinytracks::railway::CatalogPiece::id);
    return found == catalog.pieces.end() ? nullptr : &*found;
}

/**
 * @brief Retourne la position opposée.
 * @param position Position commandée.
 * @return L'autre position.
 */
tinytracks::railway::TurnoutPosition opposite(tinytracks::railway::TurnoutPosition position) {
    using tinytracks::railway::TurnoutPosition;
    return position == TurnoutPosition::Straight ? TurnoutPosition::Diverging
                                                 : TurnoutPosition::Straight;
}

} // namespace

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/**
 * @brief Retourne le nom d'état du catalogue correspondant à une position.
 * @param position Position commandée.
 * @return « straight » ou « diverging », chaînes statiques.
 */
std::string_view turnoutStateName(TurnoutPosition position) noexcept {
    return position == TurnoutPosition::Straight ? "straight" : "diverging";
}

/**
 * @brief Décode un nom d'état du catalogue.
 * @param name Nom d'état d'une route ou d'un aiguillage.
 * @return Position correspondante, ou absence pour « always » ou un nom inconnu.
 */
std::optional<TurnoutPosition> parseTurnoutState(std::string_view name) noexcept {
    if (name == "straight") {
        return TurnoutPosition::Straight;
    }
    if (name == "diverging") {
        return TurnoutPosition::Diverging;
    }
    return std::nullopt;
}

/**
 * @brief Indique si une pièce du catalogue est un aiguillage commandable.
 * @param piece Définition validée.
 * @return Vrai pour la famille turnout à deux états.
 */
bool isTurnout(const CatalogPiece &piece) noexcept {
    return piece.family == "turnout" && piece.states.size() == 2;
}

/**
 * @brief Courbe de course des lames : accélération jusqu'à la butée puis petit rebond.
 * @param progress Avancement linéaire de la transition, borné à [0, 1].
 * @return Course affichée dans [0, 1], jamais au-delà de la butée ; 0 et 1 aux extrémités.
 */
double turnoutTravel(double progress) noexcept {
    if (!std::isfinite(progress) || progress <= 0.0) {
        return 0.0;
    }
    if (progress >= 1.0) {
        return 1.0;
    }
    if (progress < kTurnoutSnapFraction) {
        // Levier lancé : départ doux puis arrivée rapide contre la butée.
        const double t = progress / kTurnoutSnapFraction;
        return t * t;
    }
    // Rebond amorti vers l'arrière seulement : la course ne dépasse jamais la butée.
    const double t = (progress - kTurnoutSnapFraction) / (1.0 - kTurnoutSnapFraction);
    return 1.0 - kTurnoutReboundAmount * std::sin(std::numbers::pi * t);
}

/**
 * @brief Calcule la position monde du boîtier de manœuvre d'un aiguillage posé.
 * @param piece Définition d'aiguillage validée.
 * @param pose Pose de l'instance.
 * @return Centre du boîtier au sol, ou absence pour une pièce qui n'est pas un aiguillage.
 */
std::optional<RailPoint> turnoutLeverPoint(const CatalogPiece &piece, RailPose pose) {
    if (!isTurnout(piece)) {
        return std::nullopt;
    }
    const auto port = positionPort(RailPort{piece.lever, 0, 0, kRailGauge}, pose);
    if (!port) {
        return std::nullopt;
    }
    return port->point;
}

/**
 * @brief Recherche le levier d'aiguillage le plus proche d'un point du sol.
 * @param catalog Catalogue des pièces.
 * @param rails Rails posés.
 * @param point Point du sol visé, en unités du monde.
 * @param radius Rayon de la zone de clic autour de chaque levier, en unités du monde.
 * @return Aiguillage dont le levier est le plus proche à moins de radius, ou absence.
 */
std::optional<core::InstanceId> turnoutLeverAt(const RailCatalog &catalog,
                                               const PlacedRailList &rails, RailPoint point,
                                               double radius) {
    if (!bounded(point, kPoseLimit) || !std::isfinite(radius) || radius <= 0.0) {
        return std::nullopt;
    }
    std::optional<core::InstanceId> best;
    double bestDistance = radius;
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        const auto lever = turnoutLeverPoint(*piece, rail.pose);
        if (!lever) {
            continue;
        }
        const double distance = std::hypot(lever->x - point.x, lever->z - point.z);
        if (distance <= bestDistance) {
            best = rail.id;
            bestDistance = distance;
        }
    }
    return best;
}

/**
 * @brief Recherche le levier d'aiguillage visé par un rayon de pointeur, chacun à sa hauteur.
 * @param catalog Catalogue des pièces.
 * @param rails Rails posés.
 * @param ray Rayon de visée du pointeur.
 * @param radius Rayon de la zone de clic autour de chaque levier, en unités du monde.
 * @return Aiguillage dont le levier est le plus proche à moins de radius, ou absence.
 */
std::optional<core::InstanceId> turnoutLeverAlong(const RailCatalog &catalog,
                                                  const PlacedRailList &rails, const core::Ray &ray,
                                                  double radius) {
    const auto ground = core::pointAtHeight(ray, 0.0);
    if (!ground || !bounded({ground->x, ground->z}, kPoseLimit) || !std::isfinite(radius) ||
        radius <= 0.0) {
        return std::nullopt;
    }
    std::optional<core::InstanceId> best;
    double bestDistance = radius;
    Plates bestAltitude = kMinAltitudePlates;
    for (const auto &rail : rails.rails()) {
        const auto *piece = findPiece(catalog, rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        const auto lever = turnoutLeverPoint(*piece, rail.pose);
        const auto aimed =
            core::pointAtHeight(ray, plateHeight(static_cast<double>(rail.pose.altitude)));
        if (!lever || !aimed) {
            continue;
        }
        const double distance = std::hypot(lever->x - aimed->x, lever->z - aimed->z);
        const bool closer = distance < bestDistance - 1e-9;
        const bool tie = std::abs(distance - bestDistance) <= 1e-9 &&
                         (!best || rail.pose.altitude >= bestAltitude);
        if (distance <= radius && (closer || tie)) {
            best = rail.id;
            bestDistance = distance;
            bestAltitude = rail.pose.altitude;
        }
    }
    return best;
}

/**
 * @brief Retourne la position commandée d'une instance.
 * @param rail Instance posée.
 * @return Position commandée ; voie directe pour une instance inconnue ou fixe.
 */
TurnoutPosition TurnoutBoard::position(core::InstanceId rail) const noexcept {
    const auto *state = find(rail);
    return state == nullptr ? TurnoutPosition::Straight : state->position;
}

/**
 * @brief Retourne l'état de route à emprunter en entrant par la pointe d'une pièce.
 * @param rail Instance posée.
 * @param piece Définition de l'instance.
 * @return Nom d'état d'aiguillage, ou état initial du catalogue pour une pièce fixe.
 */
std::string_view TurnoutBoard::routeState(core::InstanceId rail,
                                          const CatalogPiece &piece) const noexcept {
    const auto *state = find(rail);
    if (state == nullptr || !isTurnout(piece)) {
        return piece.initialState;
    }
    return turnoutStateName(state->position);
}

/**
 * @brief Indique si les lames d'une instance sont en mouvement.
 * @param rail Instance posée.
 * @return Vrai pendant une transition.
 */
bool TurnoutBoard::moving(core::InstanceId rail) const noexcept {
    const auto *state = find(rail);
    return state != nullptr && state->progress < 1.0;
}

/**
 * @brief Retourne la pose affichée du mécanisme, mélange des deux modèles statiques.
 * @param rail Instance posée.
 * @return 0 pour la voie directe, 1 pour la voie déviée, entre les deux en transition.
 */
double TurnoutBoard::blend(core::InstanceId rail) const noexcept {
    const auto *state = find(rail);
    if (state == nullptr) {
        return 0.0;
    }
    const double travel = turnoutTravel(state->progress);
    return state->position == TurnoutPosition::Diverging ? travel : 1.0 - travel;
}

/**
 * @brief Bascule un aiguillage à la demande du joueur.
 * @param rail Instance visée.
 * @param catalog Catalogue des pièces.
 * @param rails Rails posés.
 * @param occupied Pièces occupées par un train (marges comprises).
 * @return Nouvelle position commandée, ou motif du refus sans aucun effet.
 */
std::expected<TurnoutPosition, TurnoutSwitchError>
TurnoutBoard::toggle(core::InstanceId rail, const RailCatalog &catalog, const PlacedRailList &rails,
                     std::span<const core::InstanceId> occupied) {
    const auto *placed = rails.find(rail);
    const auto *piece = placed == nullptr ? nullptr : findPiece(catalog, placed->type.value);
    if (piece == nullptr) {
        return std::unexpected(TurnoutSwitchError::UnknownRail);
    }
    if (!isTurnout(*piece)) {
        return std::unexpected(TurnoutSwitchError::NotTurnout);
    }
    // Les lames qui bougent encore ignorent la commande, même sous un train : le joueur voit
    // d'abord le mouvement se terminer.
    if (moving(rail)) {
        return std::unexpected(TurnoutSwitchError::Moving);
    }
    if (std::ranges::find(occupied, rail) != occupied.end()) {
        return std::unexpected(TurnoutSwitchError::Occupied);
    }
    const auto next = opposite(position(rail));
    command(rail, next);
    return next;
}

/**
 * @brief Fait avancer les transitions en cours.
 * @param seconds Durée écoulée en secondes ; une valeur non finie ou négative est ignorée.
 * @return Aucun (void).
 */
void TurnoutBoard::advance(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return;
    }
    const double step = seconds / kTurnoutTransitionSeconds;
    for (auto &state : states_) {
        state.progress = std::min(1.0, state.progress + step);
    }
}

/**
 * @brief Oublie les instances retirées du circuit et les états revenus au repos initial.
 * @param rails Rails posés actuellement.
 * @return Aucun (void).
 */
void TurnoutBoard::retain(const PlacedRailList &rails) {
    std::erase_if(states_, [&rails](const TurnoutState &state) {
        const bool atRest = state.position == TurnoutPosition::Straight && state.progress >= 1.0;
        return atRest || rails.find(state.rail) == nullptr;
    });
}

/**
 * @brief Expose les états mémorisés, dans l'ordre de leur première commande.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'à la prochaine modification.
 */
std::span<const TurnoutState> TurnoutBoard::states() const noexcept {
    return states_;
}

/**
 * @brief Rétablit la position d'un aiguillage chargé, au repos et sans transition (P7.A).
 * @param rail Instance d'aiguillage.
 * @param position Position commandée, posée lames au repos.
 * @return Aucun (void).
 */
void TurnoutBoard::restore(core::InstanceId rail, TurnoutPosition position) {
    std::erase_if(states_, [rail](const TurnoutState &state) { return state.rail == rail; });
    if (position != TurnoutPosition::Straight) {
        states_.push_back({rail, position, 1.0});
    }
}

/**
 * @brief Remet tous les aiguillages à l'état initial, sans transition.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void TurnoutBoard::clear() noexcept {
    states_.clear();
}

/**
 * @brief Recherche l'état mémorisé d'une instance.
 * @param rail Instance posée.
 * @return Pointeur non propriétaire, ou nullptr si l'instance est au repos initial.
 */
const TurnoutState *TurnoutBoard::find(core::InstanceId rail) const noexcept {
    const auto found = std::ranges::find(states_, rail, &TurnoutState::rail);
    return found == states_.end() ? nullptr : &*found;
}

/**
 * @brief Commande une position et démarre la transition des lames.
 * @param rail Instance concernée, au repos.
 * @param position Nouvelle position commandée, différente de l'actuelle.
 * @return Aucun (void).
 */
void TurnoutBoard::command(core::InstanceId rail, TurnoutPosition position) {
    const auto found = std::ranges::find(states_, rail, &TurnoutState::rail);
    if (found == states_.end()) {
        states_.push_back({rail, position, 0.0});
        return;
    }
    found->position = position;
    found->progress = 0.0;
}

} // namespace tinytracks::railway
