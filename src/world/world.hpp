/**
 * @file world.hpp
 * @brief Stockage spatial des instances par zones allouées à la demande.
 */
#pragma once

#include "core/identifiers.hpp"
#include "world/grid.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>

/** @brief Monde logique et limites de sécurité. */
namespace tinytracks::world {

/** @brief Catégorie d'une instance, indépendante de son type de catalogue. */
enum class ObjectKind : std::uint8_t {
    /** @brief Pièce de voie. */
    Rail,
    /** @brief Objet décoratif. */
    Decoration,
};

/** @brief Instance ancrée dans une cellule ; empreinte et orientation traitées ultérieurement. */
struct WorldObject {
    /** @brief Identifiant unique à l'échelle du monde. */
    core::InstanceId id;
    /** @brief Identifiant du type dans le catalogue. */
    core::TypeId type;
    /** @brief Catégorie d'objet. */
    ObjectKind kind{ObjectKind::Rail};
    /** @brief Cellule d'ancrage, qui détermine la zone propriétaire. */
    GridCell anchor;
};

/** @brief Budgets de sécurité configurables, sans dimension fixe du monde sérialisé. */
struct WorldLimits {
    /** @brief Valeur absolue maximale des coordonnées X/Z en cellules. */
    std::uint32_t maxAbsCell{1000000};
    /** @brief Valeur absolue maximale du niveau vertical discret. */
    std::uint32_t maxAbsLevel{256};
    /** @brief Nombre maximal de zones non vides. */
    std::size_t maxZones{4096};
    /** @brief Nombre maximal d'instances simultanées. */
    std::size_t maxObjects{100000};
};

/** @brief Causes de refus d'une mutation logique. */
enum class WorldError : std::uint8_t {
    /** @brief Identifiant d'instance réservé ou invalide. */
    InvalidId,
    /** @brief Identifiant de type non conforme. */
    InvalidType,
    /** @brief Catégorie d'objet non reconnue. */
    InvalidKind,
    /** @brief Cellule en dehors des limites autorisées. */
    OutOfBounds,
    /** @brief Identifiant d'instance déjà présent dans le monde. */
    DuplicateId,
    /** @brief Nombre maximal d'instances atteint. */
    ObjectLimit,
    /** @brief Nombre maximal de zones non vides atteint. */
    ZoneLimit,
    /** @brief Instance inexistante. */
    NotFound,
};

/** @brief Instances d'une zone classées par identifiant stable. */
using ZoneObjects = std::map<core::InstanceId, WorldObject>;

/** @brief Zones non vides classées dans un ordre spatial stable. */
using ZoneMap = std::map<ZoneCoord, ZoneObjects>;

/** @brief Index spatial extensible, sans collision ni graphe ferroviaire à ce stade. */
class World {
public:
    /**
     * @brief Construit un monde vide avec ses limites de sécurité.
     * @param limits Budgets et coordonnées maximales propres à cette session.
     * @return Aucun (constructeur).
     */
    explicit World(WorldLimits limits = WorldLimits{}) noexcept : limits_(limits) {
    }

    /**
     * @brief Vérifie qu'une cellule est autorisée par les limites de cette session.
     * @param cell Cellule logique à contrôler.
     * @return Vrai si les trois coordonnées respectent les limites.
     */
    [[nodiscard]] bool containsCell(GridCell cell) const noexcept;

    /**
     * @brief Insère une instance et alloue sa zone si nécessaire, sans valider son empreinte.
     * @param object Instance à transférer au monde en cas de succès.
     * @return Succès ou erreur stable ; un refus logique laisse le monde inchangé.
     * @throws std::bad_alloc Si l'allocation échoue ; les index sont restaurés.
     */
    std::expected<void, WorldError> add(WorldObject object);

    /**
     * @brief Retire une instance et libère sa zone si elle devient vide.
     * @param id Identifiant stable de l'instance.
     * @return Succès ou NotFound, sans modifier les autres instances.
     */
    std::expected<void, WorldError> remove(core::InstanceId id) noexcept;

    /**
     * @brief Recherche une instance par identifiant, indépendamment de sa zone.
     * @param id Identifiant stable de l'instance.
     * @return Pointeur non propriétaire ou nullptr ; invalide après retrait de l'instance ou destruction du monde.
     */
    [[nodiscard]] const WorldObject *find(core::InstanceId id) const noexcept;

    /**
     * @brief Expose les zones et instances en lecture seule, dans un ordre déterministe.
     * @param none Aucun paramètre.
     * @return Référence non propriétaire aux zones du monde.
     */
    [[nodiscard]] const ZoneMap &zones() const noexcept {
        return zones_;
    }

    /**
     * @brief Compte les instances présentes, toutes zones confondues.
     * @param none Aucun paramètre.
     * @return Nombre d'instances simultanées.
     */
    [[nodiscard]] std::size_t size() const noexcept {
        return index_.size();
    }

private:
    /** @brief Limites de sécurité définies pour cette session. */
    WorldLimits limits_;
    /** @brief Zones allouées uniquement lorsqu'elles contiennent une instance. */
    ZoneMap zones_;
    /** @brief Index global d'identifiants vers les zones propriétaires. */
    std::map<core::InstanceId, ZoneCoord> index_;
};

} // namespace tinytracks::world
