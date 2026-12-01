/**
 * @file world.cpp
 * @brief Implémente les mutations cohérentes du monde et de son index spatial.
 */
#include "world.hpp"

#include <utility>

/** @brief Monde logique et limites de sécurité. */
namespace tinytracks::world {

/**
 * @brief Vérifie les limites sans risque de débordement sur les entiers signés.
 * @param cell Cellule logique à contrôler.
 * @return Vrai si les coordonnées sont autorisées.
 */
bool World::containsCell(GridCell cell) const noexcept {
    const auto within = [](std::int32_t value, std::uint32_t limit) {
        return std::int64_t(value) >= -std::int64_t(limit) && std::int64_t(value) <= limit;
    };
    return within(cell.x, limits_.maxAbsCell) && within(cell.z, limits_.maxAbsCell) &&
           within(cell.level, limits_.maxAbsLevel);
}

/**
 * @brief Insère l'instance après validation et maintient les deux index cohérents.
 * @param object Instance transférée au monde en cas de succès.
 * @return Succès ou erreur stable, sans mutation en cas de refus.
 */
std::expected<void, WorldError> World::add(WorldObject object) {
    if (!object.id.valid()) {
        return std::unexpected(WorldError::InvalidId);
    }
    if (!object.type.valid()) {
        return std::unexpected(WorldError::InvalidType);
    }
    if (object.kind != ObjectKind::Rail && object.kind != ObjectKind::Decoration) {
        return std::unexpected(WorldError::InvalidKind);
    }
    if (!containsCell(object.anchor)) {
        return std::unexpected(WorldError::OutOfBounds);
    }
    if (index_.contains(object.id)) {
        return std::unexpected(WorldError::DuplicateId);
    }
    if (index_.size() >= limits_.maxObjects) {
        return std::unexpected(WorldError::ObjectLimit);
    }
    const auto key = zoneOf(object.anchor);
    if (!zones_.contains(key) && zones_.size() >= limits_.maxZones) {
        return std::unexpected(WorldError::ZoneLimit);
    }
    const auto id = object.id;
    index_.emplace(id, key);
    try {
        zones_.try_emplace(key).first->second.emplace(id, std::move(object));
    } catch (...) {
        index_.erase(id);
        const auto zone = zones_.find(key);
        if (zone != zones_.end() && zone->second.empty()) {
            zones_.erase(zone);
        }
        throw;
    }
    return {};
}

/**
 * @brief Retire l'instance, son index et la zone devenue vide si nécessaire.
 * @param id Identifiant stable de l'instance.
 * @return Succès ou NotFound.
 */
std::expected<void, WorldError> World::remove(core::InstanceId id) noexcept {
    const auto indexed = index_.find(id);
    if (indexed == index_.end()) {
        return std::unexpected(WorldError::NotFound);
    }
    const auto zone = zones_.find(indexed->second);
    zone->second.erase(id);
    if (zone->second.empty()) {
        zones_.erase(zone);
    }
    index_.erase(indexed);
    return {};
}

/**
 * @brief Recherche l'instance dans la zone référencée par l'index global.
 * @param id Identifiant stable de l'instance.
 * @return Pointeur non propriétaire ou nullptr.
 */
const WorldObject* World::find(core::InstanceId id) const noexcept {
    const auto indexed = index_.find(id);
    if (indexed == index_.end()) {
        return nullptr;
    }
    const auto zone = zones_.find(indexed->second);
    return &zone->second.find(id)->second;
}

} // namespace tinytracks::world
