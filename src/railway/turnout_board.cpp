/**
 * @file turnout_board.cpp
 * @brief Implémente les positions commandées des aiguillages, leurs transitions et la recherche
 *        du levier visé.
 */
#include "railway/turnout_board.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace {

/**
 * @brief Retourne la position suivante dans le tour du levier, l'ordre des états du catalogue :
 *        l'autre position pour deux états, gauche → droit → droite pour l'aiguillage triple.
 * @param piece Aiguillage validé.
 * @param position Position commandée actuelle.
 * @return Position suivante ; voie directe si l'état actuel est inconnu de la pièce.
 */
tinytracks::railway::TurnoutPosition nextPosition(const tinytracks::railway::CatalogPiece &piece,
                                                  tinytracks::railway::TurnoutPosition position) {
    using namespace tinytracks::railway;
    const auto found = std::ranges::find(piece.states, turnoutStateName(position));
    if (found == piece.states.end()) {
        return TurnoutPosition::Straight;
    }
    const auto index = static_cast<std::size_t>(found - piece.states.begin());
    return parseTurnoutState(piece.states[(index + 1) % piece.states.size()])
        .value_or(TurnoutPosition::Straight);
}

/**
 * @brief Poids d'une pose statique pour une position au repos.
 * @param position Position au repos.
 * @param target Pose dont on veut le poids (Diverging, DivergingRight ou DivergingFar).
 * @return 1 si la position montre cette pose, 0 sinon.
 */
double poseWeight(tinytracks::railway::TurnoutPosition position,
                  tinytracks::railway::TurnoutPosition target) {
    return position == target ? 1.0 : 0.0;
}

} // namespace

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/**
 * @brief Retourne le nom d'état du catalogue correspondant à une position.
 * @param position Position commandée.
 * @return « straight », « diverging », « diverging_right » ou « diverging_far », chaînes statiques.
 */
std::string_view turnoutStateName(TurnoutPosition position) noexcept {
    switch (position) {
    case TurnoutPosition::Straight:
        return "straight";
    case TurnoutPosition::Diverging:
        return "diverging";
    case TurnoutPosition::DivergingRight:
        return "diverging_right";
    case TurnoutPosition::DivergingFar:
        return "diverging_far";
    }
    return "straight";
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
    if (name == "diverging_right") {
        return TurnoutPosition::DivergingRight;
    }
    if (name == "diverging_far") {
        return TurnoutPosition::DivergingFar;
    }
    return std::nullopt;
}

/**
 * @brief Indique si une pièce du catalogue est un aiguillage commandable.
 * @param piece Définition validée.
 * @return Vrai pour la famille turnout à deux ou trois états.
 */
bool isTurnout(const CatalogPiece &piece) noexcept {
    return piece.family == "turnout" && piece.states.size() >= 2;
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
        const auto *piece = findCatalogPiece(catalog, rail.type.value);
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
    const double from = poseWeight(state->from, TurnoutPosition::Diverging);
    return from + (poseWeight(state->position, TurnoutPosition::Diverging) - from) * travel;
}

/**
 * @brief Retourne le poids de la troisième pose (position droite d'un aiguillage triple).
 * @param rail Instance posée.
 * @return 1 en position droite, 0 ailleurs, entre les deux en transition.
 */
double TurnoutBoard::blendRight(core::InstanceId rail) const noexcept {
    const auto *state = find(rail);
    if (state == nullptr) {
        return 0.0;
    }
    const double travel = turnoutTravel(state->progress);
    const double from = poseWeight(state->from, TurnoutPosition::DivergingRight);
    return from + (poseWeight(state->position, TurnoutPosition::DivergingRight) - from) * travel;
}

/**
 * @brief Retourne le poids de la quatrième pose (position diverging_far d'une pièce en réseau).
 * @param rail Instance posée.
 * @return 1 en position diverging_far, 0 ailleurs, entre les deux en transition.
 */
double TurnoutBoard::blendFar(core::InstanceId rail) const noexcept {
    const auto *state = find(rail);
    if (state == nullptr) {
        return 0.0;
    }
    const double travel = turnoutTravel(state->progress);
    const double from = poseWeight(state->from, TurnoutPosition::DivergingFar);
    return from + (poseWeight(state->position, TurnoutPosition::DivergingFar) - from) * travel;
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
    const auto *piece = placed == nullptr ? nullptr : findCatalogPiece(catalog, placed->type.value);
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
    const auto next = nextPosition(*piece, position(rail));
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
        states_.push_back({rail, position, 1.0, position});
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
        states_.push_back({rail, position, 0.0, TurnoutPosition::Straight});
        return;
    }
    found->from = found->position;
    found->position = position;
    found->progress = 0.0;
}

} // namespace tinytracks::railway
