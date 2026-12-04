/**
 * @file derailment.cpp
 * @brief Implémente le déraillement (N3.6) : élan des véhicules qui quittent la voie, pas fixe
 *        de leur mouvement simplifié et pièces à dessiner.
 */
#include "simulation/derailment.hpp"

#include "simulation/steam_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

namespace {

/** @brief Bas de la boîte d'une caisse au-dessus de son origine : dessous des roues, en unités. */
constexpr double kBoxBottom{0.1};
/** @brief Demi-largeur de la boîte d'une caisse, en unités. */
constexpr double kBoxHalfWidth{0.45};
/** @brief Coefficient de restitution d'un rebond sur le sol. */
constexpr double kRestitution{0.32};
/** @brief Vitesse verticale sous laquelle un choc ne rebondit plus, en unités par seconde. */
constexpr double kStopBounce{1.0};
/** @brief Vitesse verticale au-delà de laquelle un choc au sol est signalé aux effets. */
constexpr double kImpactSpeed{1.2};
/** @brief Coefficient de frottement de glissade sur le sol. */
constexpr double kFriction{0.35};
/** @brief Raideur du retour vers une position stable (roues, flanc, toit), par seconde carrée. */
constexpr double kSettleSpring{25.0};
/** @brief Amortissement des rotations au sol, par seconde. */
constexpr double kGroundDamping{5.0};
/** @brief Vitesse de rotation maximale, en radians par seconde. */
constexpr double kMaxSpin{12.0};
/** @brief Tangage maximal d'une caisse, en radians : elle ne se dresse pas à la verticale. */
constexpr double kMaxPitch{1.0};
/** @brief Tolérance de contact avec le sol, en unités. */
constexpr double kContact{0.02};
/** @brief Immobilité qui fait reposer une caisse, en secondes. */
constexpr double kSettleSeconds{0.5};
/** @brief Marge de la boîte de clic autour d'une caisse déraillée, en unités. */
constexpr double kPickMargin{0.1};

/**
 * @brief Donne la demi-longueur et la hauteur de la boîte d'un véhicule déraillé.
 * @param kind Type du véhicule.
 * @param tender Vrai pour le tender d'une vapeur.
 * @return Paire (demi-longueur, hauteur au-dessus de l'origine), en unités.
 */
std::pair<double, double> boxOf(VehicleKind kind, bool tender) noexcept {
    switch (kind) {
    case VehicleKind::Steam:
        return tender ? std::pair{kTenderHalfLength, 0.95} : std::pair{kSteamHalfLength, 1.2};
    case VehicleKind::Diesel:
        return {kTrainHalfLength, 1.18};
    case VehicleKind::ContainerWagon:
    case VehicleKind::TankWagon:
    case VehicleKind::CoalWagon:
    case VehicleKind::Coach:
        break;
    }
    return {kWagonHalfLength, 1.1};
}

/**
 * @brief Énumère les huit coins de la boîte d'un véhicule déraillé dans le monde.
 * @param wreck Véhicule déraillé.
 * @return Coins, en unités du monde.
 */
std::array<core::Vec3, 8> corners(const Wreck &wreck) noexcept {
    std::array<core::Vec3, 8> result{};
    std::size_t next = 0;
    for (const double x : {-wreck.halfWidth, wreck.halfWidth}) {
        for (const double y : {kBoxBottom, wreck.height}) {
            for (const double z : {-wreck.halfLength, wreck.halfLength}) {
                const auto turned = core::orientLocal(wreck.orientation, {x, y, z});
                result[next++] = {wreck.position.x + turned.x, wreck.position.y + turned.y,
                                  wreck.position.z + turned.z};
            }
        }
    }
    return result;
}

/**
 * @brief Donne le dévers stable vers lequel une caisse au sol revient : sur ses roues, sur un
 *        flanc ou sur le toit, selon l'angle de basculement de sa boîte.
 * @param wreck Véhicule déraillé.
 * @return Dévers cible, en radians.
 */
double restingBank(const Wreck &wreck) noexcept {
    const double centre = (kBoxBottom + wreck.height) * 0.5;
    const double tip = std::atan2(wreck.halfWidth, centre);
    const double magnitude = std::abs(wreck.orientation.bank);
    const double sign = wreck.orientation.bank < 0.0 ? -1.0 : 1.0;
    if (magnitude < tip) {
        return 0.0;
    }
    if (magnitude < std::numbers::pi - tip) {
        return sign * std::numbers::pi / 2.0;
    }
    return sign * std::numbers::pi;
}

/**
 * @brief Fait avancer un seul véhicule déraillé d'un pas fixe.
 * @param wreck Véhicule modifié sur place.
 * @param dt Durée du pas, en secondes.
 * @param boardHalfExtent Demi-côté du plateau, en unités.
 * @param impacts Liste complétée des chocs au sol.
 * @return Aucun (void).
 */
void stepWreck(Wreck &wreck, double dt, double boardHalfExtent, std::vector<WreckImpact> &impacts) {
    if (wreck.settled) {
        return;
    }
    wreck.steam = std::max(0.0, wreck.steam - dt);
    auto &velocity = wreck.velocity;
    auto &orientation = wreck.orientation;
    velocity.y -= kWreckGravity * dt;
    wreck.position.x += velocity.x * dt;
    wreck.position.y += velocity.y * dt;
    wreck.position.z += velocity.z * dt;
    wreck.yawRate = std::clamp(wreck.yawRate, -kMaxSpin, kMaxSpin);
    wreck.pitchRate = std::clamp(wreck.pitchRate, -kMaxSpin, kMaxSpin);
    wreck.bankRate = std::clamp(wreck.bankRate, -kMaxSpin, kMaxSpin);
    orientation.yaw = std::remainder(orientation.yaw + wreck.yawRate * dt, 2.0 * std::numbers::pi);
    orientation.pitch += wreck.pitchRate * dt;
    if (std::abs(orientation.pitch) > kMaxPitch) {
        orientation.pitch = std::copysign(kMaxPitch, orientation.pitch);
        wreck.pitchRate = -0.3 * wreck.pitchRate;
    }
    orientation.bank =
        std::remainder(orientation.bank + wreck.bankRate * dt, 2.0 * std::numbers::pi);
    // Contact avec le sol : le coin le plus bas ne descend jamais sous le plateau.
    const auto box = corners(wreck);
    const auto lowest = std::ranges::min_element(box, {}, &core::Vec3::y);
    if (lowest->y < kWreckFloor) {
        wreck.position.y += kWreckFloor - lowest->y;
        if (velocity.y < 0.0) {
            const double hit = -velocity.y;
            if (hit > kImpactSpeed) {
                impacts.push_back({{lowest->x, kWreckFloor, lowest->z},
                                   hit,
                                   wreck.kind == VehicleKind::Steam && !wreck.tender});
            }
            velocity.y = hit > kStopBounce ? hit * kRestitution : 0.0;
            // Chaque rebond freine les rotations.
            wreck.yawRate *= 0.7;
            wreck.pitchRate *= 0.5;
            wreck.bankRate *= 0.75;
        }
    }
    wreck.grounded = lowest->y <= kWreckFloor + kContact;
    double target = 0.0;
    if (wreck.grounded) {
        // Glissade : frottement constant jusqu'à l'arrêt.
        const double horizontal = std::hypot(velocity.x, velocity.z);
        const double brake = kFriction * kWreckGravity * dt;
        const double kept = horizontal <= brake ? 0.0 : (horizontal - brake) / horizontal;
        velocity.x *= kept;
        velocity.z *= kept;
        const double damping = std::exp(-kGroundDamping * dt);
        wreck.yawRate *= std::exp(-2.5 * dt);
        // Bascule : au-delà de l'angle de basculement, la caisse tombe sur le flanc ; en deçà,
        // elle revient sur ses roues.
        target = restingBank(wreck);
        wreck.bankRate += (target - orientation.bank) * kSettleSpring * dt;
        wreck.bankRate *= damping;
        wreck.pitchRate += -orientation.pitch * kSettleSpring * dt;
        wreck.pitchRate *= damping;
        const bool calm =
            horizontal < 0.05 && std::abs(velocity.y) < 0.05 && std::abs(wreck.yawRate) < 0.05 &&
            std::abs(wreck.bankRate) < 0.05 && std::abs(wreck.pitchRate) < 0.05 &&
            std::abs(orientation.bank - target) < 0.02 && std::abs(orientation.pitch) < 0.02;
        wreck.still = calm ? wreck.still + dt : 0.0;
    } else {
        wreck.still = 0.0;
    }
    // Bord du plateau : la caisse rebondit vers l'intérieur.
    const double limit = std::max(0.0, boardHalfExtent - kWreckBoardMargin - wreck.halfLength);
    for (auto [coordinate, speed] :
         {std::pair{&wreck.position.x, &velocity.x}, std::pair{&wreck.position.z, &velocity.z}}) {
        if (std::abs(*coordinate) > limit) {
            *coordinate = std::copysign(limit, *coordinate);
            if (*speed * *coordinate > 0.0) {
                *speed = -0.3 * *speed;
            }
        }
    }
    if (wreck.still >= kSettleSeconds) {
        // Au repos : angles stables exacts, plus de mouvement, posée sur le sol.
        wreck.settled = true;
        orientation.bank = target;
        orientation.pitch = 0.0;
        velocity = {};
        wreck.yawRate = 0.0;
        wreck.pitchRate = 0.0;
        wreck.bankRate = 0.0;
        wreck.position.y += kWreckFloor - wreckLowest(wreck);
    }
}

/**
 * @brief Écarte deux véhicules déraillés qui se chevauchent au sol, chacun vu comme deux
 *        disques le long de son axe ; un véhicule au repos ne bouge pas.
 * @param first Premier véhicule.
 * @param second Second véhicule.
 * @return Aucun (void).
 */
void separate(Wreck &first, Wreck &second) noexcept {
    if ((first.settled && second.settled) || std::abs(first.position.y - second.position.y) > 1.5) {
        return;
    }
    const double firstWeight = first.settled ? 0.0 : 1.0;
    const double secondWeight = second.settled ? 0.0 : 1.0;
    const double total = firstWeight + secondWeight;
    const auto discs = [](const Wreck &wreck) {
        const double reach = std::max(0.0, wreck.halfLength - wreck.halfWidth);
        const double forwardX = std::sin(wreck.orientation.yaw);
        const double forwardZ = -std::cos(wreck.orientation.yaw);
        return std::array<core::Vec2, 2>{
            core::Vec2{wreck.position.x + forwardX * reach, wreck.position.z + forwardZ * reach},
            core::Vec2{wreck.position.x - forwardX * reach, wreck.position.z - forwardZ * reach}};
    };
    for (const auto &a : discs(first)) {
        for (const auto &b : discs(second)) {
            const double dx = b.x - a.x;
            const double dz = b.y - a.y;
            const double distance = std::hypot(dx, dz);
            const double overlap = first.halfWidth + second.halfWidth - distance;
            if (overlap <= 0.0 || distance < 1e-9) {
                continue;
            }
            const double nx = dx / distance;
            const double nz = dz / distance;
            first.position.x -= nx * overlap * firstWeight / total;
            first.position.z -= nz * overlap * firstWeight / total;
            second.position.x += nx * overlap * secondWeight / total;
            second.position.z += nz * overlap * secondWeight / total;
            // Choc mou : la vitesse de rapprochement est en grande partie absorbée.
            const double closing = (second.velocity.x - first.velocity.x) * nx +
                                   (second.velocity.z - first.velocity.z) * nz;
            if (closing < 0.0) {
                const double impulse = -closing * 0.6;
                first.velocity.x -= nx * impulse * firstWeight / total;
                first.velocity.z -= nz * impulse * firstWeight / total;
                second.velocity.x += nx * impulse * secondWeight / total;
                second.velocity.z += nz * impulse * secondWeight / total;
            }
        }
    }
}

} // namespace

/**
 * @brief Calcule la violence d'un choc d'après une vitesse.
 * @param speed Vitesse du choc, en unités par seconde.
 * @return Violence de 0 à 1,5.
 */
double crashViolence(double speed) noexcept {
    if (!std::isfinite(speed)) {
        return 0.0;
    }
    return std::clamp(std::abs(speed) / kTrainMaxSpeed, 0.0, 1.5);
}

/**
 * @brief Fait dérailler un véhicule à partir de sa caisse sur la voie.
 * @param id Identifiant du véhicule.
 * @param kind Type du véhicule.
 * @param tender Vrai pour le tender d'une vapeur.
 * @param body Pièce de la caisse à sa dernière pose sur la voie.
 * @param kick Élan reçu.
 * @return Véhicule déraillé, lancé.
 */
Wreck makeWreck(core::InstanceId id, VehicleKind kind, bool tender,
                const core::VehicleInstance &body, const DerailKick &kick) {
    Wreck wreck;
    wreck.id = id;
    wreck.kind = kind;
    wreck.tender = kind == VehicleKind::Steam && tender;
    auto parts = showcaseParts(kind);
    if (kind == VehicleKind::Steam) {
        // La vapeur et son tender se décrochent : deux corps, chacun avec ses pièces.
        if (wreck.tender) {
            parts.erase(parts.begin(),
                        parts.begin() + static_cast<std::ptrdiff_t>(kSteamLocomotiveParts));
            for (auto &part : parts) {
                part.z -= Train::tenderDistance();
            }
        } else {
            parts.resize(std::min(parts.size(), kSteamLocomotiveParts));
        }
    }
    wreck.local = std::move(parts);
    wreck.position = {body.x, body.y, body.z};
    wreck.orientation = {body.yaw, body.pitch, 0.0};
    const auto [halfLength, height] = boxOf(kind, wreck.tender);
    wreck.halfLength = halfLength;
    wreck.halfWidth = kBoxHalfWidth;
    wreck.height = height;
    // Élan : la marche continue, un écart sur le côté et un saut, tous proportionnels à la
    // violence et atténués loin du point de choc ; les véhicules voisins pivotent en sens
    // contraires (mise en portefeuille).
    const double length = std::hypot(kick.forwardX, kick.forwardZ);
    const double forwardX = length > 1e-9 ? kick.forwardX / length : 0.0;
    const double forwardZ = length > 1e-9 ? kick.forwardZ / length : -1.0;
    const double violence = std::clamp(kick.violence, 0.0, 1.5);
    const double speed = std::isfinite(kick.speed) ? std::max(0.0, kick.speed) : 0.0;
    const double side = kick.side < 0.0 ? -1.0 : 1.0;
    const double decay = 1.0 / (1.0 + 0.35 * static_cast<double>(kick.rank));
    const double alternate = kick.rank % 2 == 0 ? 1.0 : -1.0;
    const double along = speed * (0.55 + 0.3 * decay);
    const double lateral = (0.5 + 3.0 * violence) * decay * side;
    // À droite de l'élan : (-avant.z, avant.x).
    wreck.velocity = {forwardX * along - forwardZ * lateral, (1.0 + 6.5 * violence) * decay,
                      forwardZ * along + forwardX * lateral};
    wreck.yawRate = side * alternate * (0.3 + 3.5 * violence) * decay;
    // Glisser vers la droite fait pencher le haut de la caisse vers la droite (dévers négatif).
    wreck.bankRate = -side * (0.4 + 6.0 * violence) * decay;
    wreck.pitchRate = alternate * (0.2 + 1.8 * violence) * decay;
    wreck.steam = kind == VehicleKind::Steam && !wreck.tender ? kWreckSteamSeconds : 0.0;
    return wreck;
}

/**
 * @brief Recrée un véhicule déraillé immobile à une pose donnée.
 * @param id Identifiant du véhicule.
 * @param kind Type du véhicule.
 * @param tender Vrai pour le tender d'une vapeur.
 * @param position Origine monde du modèle de la caisse.
 * @param orientation Cap, tangage et dévers de la caisse.
 * @return Véhicule déraillé sans élan.
 */
Wreck placeWreck(core::InstanceId id, VehicleKind kind, bool tender, core::Vec3 position,
                 core::Orientation orientation) {
    // Même construction qu'un déraillement, puis sans élan ni vapeur.
    core::VehicleInstance body;
    body.x = position.x;
    body.y = position.y;
    body.z = position.z;
    body.yaw = orientation.yaw;
    body.pitch = orientation.pitch;
    Wreck wreck = makeWreck(id, kind, tender, body, {});
    wreck.orientation = orientation;
    wreck.velocity = {};
    wreck.yawRate = 0.0;
    wreck.pitchRate = 0.0;
    wreck.bankRate = 0.0;
    wreck.steam = 0.0;
    return wreck;
}

/**
 * @brief Fait avancer les véhicules déraillés d'un pas fixe.
 * @param wrecks Véhicules déraillés, modifiés sur place.
 * @param dt Durée du pas, en secondes.
 * @param boardHalfExtent Demi-côté du plateau, en unités.
 * @param impacts Liste complétée des chocs au sol de ce pas.
 * @return Aucun (void).
 */
void stepWrecks(std::vector<Wreck> &wrecks, double dt, double boardHalfExtent,
                std::vector<WreckImpact> &impacts) {
    if (!std::isfinite(dt) || dt <= 0.0) {
        return;
    }
    for (auto &wreck : wrecks) {
        stepWreck(wreck, dt, boardHalfExtent, impacts);
    }
    // Ordre explicite : chaque paire une fois, dans l'ordre de la liste.
    for (std::size_t first = 0; first < wrecks.size(); ++first) {
        for (std::size_t second = first + 1; second < wrecks.size(); ++second) {
            separate(wrecks[first], wrecks[second]);
        }
    }
    // L'écartement ne pousse jamais une caisse hors du plateau.
    for (auto &wreck : wrecks) {
        const double limit = std::max(0.0, boardHalfExtent - kWreckBoardMargin - wreck.halfLength);
        wreck.position.x = std::clamp(wreck.position.x, -limit, limit);
        wreck.position.z = std::clamp(wreck.position.z, -limit, limit);
    }
}

/**
 * @brief Donne le point le plus bas de la boîte d'un véhicule déraillé.
 * @param wreck Véhicule déraillé.
 * @return Hauteur monde du coin le plus bas.
 */
double wreckLowest(const Wreck &wreck) noexcept {
    const auto box = corners(wreck);
    return std::ranges::min_element(box, {}, &core::Vec3::y)->y;
}

/**
 * @brief Compose les pièces à dessiner d'un véhicule déraillé.
 * @param wreck Véhicule déraillé.
 * @return Pièces dans le repère du monde.
 */
std::vector<core::VehicleInstance> wreckParts(const Wreck &wreck) {
    std::vector<core::VehicleInstance> parts;
    parts.reserve(wreck.local.size());
    for (const auto &local : wreck.local) {
        auto part = local;
        const auto turned = core::orientLocal(wreck.orientation, {local.x, local.y, local.z});
        part.x = wreck.position.x + turned.x;
        part.y = wreck.position.y + turned.y;
        part.z = wreck.position.z + turned.z;
        part.yaw = wreck.orientation.yaw + local.yaw;
        part.pitch = wreck.orientation.pitch;
        part.bank = wreck.orientation.bank;
        part.derailed = true;
        parts.push_back(part);
    }
    return parts;
}

/**
 * @brief Intersecte un rayon avec la boîte d'un véhicule déraillé, élargie pour le clic.
 * @param wreck Véhicule déraillé.
 * @param ray Rayon de visée.
 * @return Paramètre du rayon au point d'entrée, ou absence.
 */
std::optional<double> rayWreck(const Wreck &wreck, const core::Ray &ray) noexcept {
    const auto origin = core::localFromWorld(wreck.orientation, {ray.origin.x - wreck.position.x,
                                                                 ray.origin.y - wreck.position.y,
                                                                 ray.origin.z - wreck.position.z});
    const auto direction = core::localFromWorld(wreck.orientation, ray.direction);
    const std::array<double, 3> start{origin.x, origin.y, origin.z};
    const std::array<double, 3> along{direction.x, direction.y, direction.z};
    const std::array<double, 3> low{-wreck.halfWidth - kPickMargin, -kPickMargin,
                                    -wreck.halfLength - kPickMargin};
    const std::array<double, 3> high{wreck.halfWidth + kPickMargin, wreck.height + kPickMargin,
                                     wreck.halfLength + kPickMargin};
    double enter = -std::numeric_limits<double>::infinity();
    double leave = std::numeric_limits<double>::infinity();
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (std::abs(along[axis]) < 1e-12) {
            if (start[axis] < low[axis] || start[axis] > high[axis]) {
                return std::nullopt;
            }
            continue;
        }
        double t0 = (low[axis] - start[axis]) / along[axis];
        double t1 = (high[axis] - start[axis]) / along[axis];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
    }
    if (enter > leave) {
        return std::nullopt;
    }
    return enter;
}

} // namespace tinytracks::simulation
