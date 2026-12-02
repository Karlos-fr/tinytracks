/**
 * @file rail_editor.hpp
 * @brief Déclare la validation des aperçus, aimantations et sélections de rails.
 */
#pragma once

#include "core/geometry.hpp"
#include "railway/bridges.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"
#include "railway/supports.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

/** @brief Modèle métier minimal des voies du circuit. */
namespace tinytracks::railway {

/** @brief Motifs de refus d'un aperçu de pose. */
enum class RailEditError : std::uint8_t {
    /** @brief Type absent du catalogue. */
    UnknownType,
    /** @brief Pose invalide ou hors du plateau. */
    InvalidPose,
    /** @brief Port proche mais incompatible avec la rotation demandée. */
    IncompatiblePort,
    /**
     * @brief Empreinte superposée à une pièce non raccordée sans la séparation verticale
     *        kMinStackSeparationPlates (un étage moins le tablier) au-dessus ou au-dessous.
     */
    Overlap,
    /**
     * @brief Un support automatique couperait une voie inférieure, ou la voie traverserait le
     *        support d'une voie en hauteur.
     */
    SupportConflict,
};

/** @brief Pose validée et éventuelle instance à laquelle elle est aimantée. */
struct PlacementCandidate {
    /** @brief Pose finale, éventuellement corrigée par aimantation. */
    RailPose pose;
    /** @brief Rail raccordé, absent pour une pose libre. */
    std::optional<core::InstanceId> snappedTo;
};

/** @brief Distance maximale entre le pointeur et un port libre pour l'aimantation intelligente. */
inline constexpr double kMagnetRadius{1.0};

/** @brief Port d'une pièce posée sans raccord externe, repéré près du pointeur. */
struct FreePort {
    /** @brief Instance propriétaire et identifiant local du port. */
    PortReference reference;
    /** @brief Port absolu dans le monde (position, tangente sortante, niveau). */
    RailPort geometry;
    /** @brief Distance horizontale entre le pointeur et le port, en unités du monde. */
    double distance{};
};

/** @brief Raccord possible de la pièce active sur un port libre (une « variante »). */
struct MagnetOption {
    /** @brief Port de la pièce active aligné sur le port libre (entry, exit, diverging...). */
    std::string localPort;
    /** @brief Pose validée et instance raccordée. */
    PlacementCandidate placement;
    /** @brief Centre de l'empreinte de la pièce ainsi posée, en unités du monde. */
    RailPoint center;
};

/**
 * @brief Calcule le centre approximatif (moyenne des sommets) de l'empreinte d'une pièce posée.
 * @param piece Définition contenant l'empreinte locale.
 * @param pose Pose valide de l'instance.
 * @return Centre X/Z en unités du monde ; le pivot si l'empreinte est vide.
 */
[[nodiscard]] RailPoint footprintCenter(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Énumère les ports sans raccord externe situés dans un rayon autour d'un point.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste ; un port qui y figure dans une arête
 *        externe est considéré comme raccordé.
 * @param point Point X/Z du pointeur, en unités du monde.
 * @param radius Rayon de recherche en unités du monde.
 * @return Ports libres triés par distance croissante, puis par ordre de pose et de catalogue.
 */
[[nodiscard]] std::vector<FreePort> findFreePorts(const RailCatalog &catalog,
                                                  const PlacedRailList &rails,
                                                  const RailNetwork &network, RailPoint point,
                                                  double radius);

/**
 * @brief Énumère les ports sans raccord externe proches du pointeur, chacun mesuré à sa hauteur.
 *
 * Le rayon de visée est intersecté avec le plan horizontal de chaque port (altitude en plaques
 * convertie par plateHeight) : un port posé en hauteur est trouvé là où il apparaît à l'écran,
 * et non à l'aplomb du point du sol visé. Avec core::verticalRay, le résultat est celui de la
 * version qui prend un point du sol.
 * @param catalog Catalogue partagé contenant les ports.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste.
 * @param ray Rayon de visée du pointeur.
 * @param radius Rayon de recherche en unités du monde, mesuré dans le plan de chaque port.
 * @return Ports libres triés par distance croissante, puis par ordre de pose et de catalogue.
 */
[[nodiscard]] std::vector<FreePort> findFreePortsAlong(const RailCatalog &catalog,
                                                       const PlacedRailList &rails,
                                                       const RailNetwork &network,
                                                       const core::Ray &ray, double radius);

/**
 * @brief Énumère les raccords valides d'un type de pièce sur un port libre.
 *
 * Chaque port de la pièce est aligné sur le port libre par snapRailPose. Sont écartées les poses
 * dont le pivot sort du plateau, celles dont un port rencontrerait plusieurs ports ou un port déjà
 * raccordé (connexion ambiguë), et celles qui chevauchent une pièce à laquelle elles ne sont pas
 * raccordées, sauf séparation verticale d'au moins kMinStackSeparationPlates (pont au-dessus d'une
 * voie, par exemple). La pose reprend l'altitude du port visé, éventuellement en hauteur : c'est
 * le moyen de prolonger une voie posée à un étage. Sont aussi écartées les variantes dont un
 * support automatique couperait une voie inférieure, ou qui traverseraient un support existant
 * (findSupportConflict). Les variantes géométriquement identiques (pièce symétrique) ne sont gardées qu'une
 * fois. L'ordre suit celui des ports de la pièce dans le catalogue : il est donc stable.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param network Graphe reconstruit depuis cette même liste.
 * @param type Identifiant du type de la pièce active.
 * @param target Port libre visé.
 * @return Variantes valides dans l'ordre du catalogue, éventuellement vide.
 */
[[nodiscard]] std::vector<MagnetOption>
magnetOptions(const RailCatalog &catalog, const PlacedRailList &rails, const RailNetwork &network,
              const core::TypeId &type, const FreePort &target);

/**
 * @brief Écart de distance au pointeur en deçà duquel deux variantes d'aimantation sont jugées à
 *        égalité, en unités du monde ; la règle de pente les départage alors.
 */
inline constexpr double kVariantTieDistance{0.05};

/**
 * @brief Indique dans quel sens une pièce en pente accrochée à un port libre devrait aller.
 *
 * Règle cosy de P6.D : le joueur prolonge une voie, la pente suit son élan. Si la route de la
 * pièce visée monte vers le port (haut d'une rampe montante), on continue de monter ; si elle
 * descend vers le port (bas d'une rampe), on continue de descendre. Sur une pièce à plat, on
 * redescend vers le plateau depuis une voie en hauteur, et l'on monte depuis le sol.
 * @param catalog Catalogue partagé contenant les routes.
 * @param rails Liste actuelle des rails posés.
 * @param target Port libre visé.
 * @return +1 pour monter, -1 pour descendre.
 */
[[nodiscard]] int preferredClimb(const RailCatalog &catalog, const PlacedRailList &rails,
                                 const FreePort &target);

/**
 * @brief Choisit la variante d'aimantation proposée d'abord, avant tout choix du joueur.
 *
 * La variante dont la pièce part du côté du pointeur l'emporte (centre d'empreinte le plus
 * proche). Les variantes à moins de kVariantTieDistance de la meilleure sont à égalité : c'est le
 * cas d'une rampe, dont la montée (accrochée par son port bas) et la descente (accrochée par son
 * port haut) occupent la même empreinte. Parmi elles, celle qui monte ou descend dans le sens de
 * preferredClimb est choisie ; à défaut, la plus proche.
 * @param catalog Catalogue partagé contenant ports et routes.
 * @param rails Liste actuelle des rails posés.
 * @param type Type de la pièce active.
 * @param options Variantes valides du port visé, dans l'ordre de magnetOptions.
 * @param target Port libre visé.
 * @param pointer Point visé dans le plan du port, en unités du monde.
 * @return Index dans options ; zéro pour une liste vide.
 */
[[nodiscard]] std::size_t defaultMagnetVariant(const RailCatalog &catalog,
                                               const PlacedRailList &rails,
                                               const core::TypeId &type,
                                               std::span<const MagnetOption> options,
                                               const FreePort &target, RailPoint pointer);

/**
 * @brief Valide une pose et l'aimante au port libre compatible le plus proche.
 *
 * Depuis P4.E1, l'éditeur consulte d'abord l'aimantation intelligente (findFreePorts puis
 * magnetOptions). Cette fonction reste le repli d'une pose libre : elle valide la pose demandée
 * et conserve l'aimantation fine historique (kSnapDistance) d'un port de la pièce déjà presque
 * aligné, utile lorsque le pointeur est loin du port libre mais la pièce bien orientée. Une
 * empreinte qui en recouvre une autre n'est admise qu'avec la séparation verticale
 * kMinStackSeparationPlates, mesurée sur l'altitude réelle des routes en pente ; une pose dont un
 * port passerait sous le plateau est refusée (InvalidPose). La pose aimantée reprend l'altitude
 * du port visé ; entre ports superposés à égale distance, celui qui change le moins l'altitude
 * demandée l'emporte.
 * Enfin, un conflit avec un support automatique (findSupportConflict) est refusé par
 * SupportConflict.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param type Identifiant du type à prévisualiser.
 * @param desired Pose libre demandée par le pointeur et la rotation courante.
 * @return Pose finale autorisée ou motif de refus.
 */
[[nodiscard]] std::expected<PlacementCandidate, RailEditError>
preparePlacement(const RailCatalog &catalog, const PlacedRailList &rails, const core::TypeId &type,
                 RailPose desired);

/**
 * @brief Recherche le rail le plus haut dont l'empreinte contient un point du plateau ; à
 *        hauteur égale, le dernier posé.
 *
 * La hauteur comparée est celle de la voie à l'aplomb du point, pente comprise : c'est
 * pickRail avec un rayon vertical.
 * @param catalog Catalogue partagé contenant les empreintes locales.
 * @param rails Liste actuelle des rails posés.
 * @param point Point X/Z en unités du monde.
 * @return Identifiant de l'instance sélectionnée ou absence.
 */
[[nodiscard]] std::optional<core::InstanceId>
findRailAt(const RailCatalog &catalog, const PlacedRailList &rails, RailPoint point);

/** @brief Pièce posée touchée par un rayon de visée. */
struct RailHit {
    /** @brief Instance touchée. */
    core::InstanceId rail;
    /** @brief Point touché, à la hauteur de la voie, en unités du monde. */
    core::Vec3 point;
};

/**
 * @brief Recherche la pièce posée la plus proche de la caméra le long d'un rayon de visée.
 *
 * Chaque pièce est testée dans le plan de sa voie : altitude de sa pose pour une pièce plate ;
 * pour une pièce en pente, hauteur de la route la plus proche du point visé, obtenue par
 * quelques itérations de point fixe (la pente reste faible devant l'inclinaison de la caméra).
 * La pièce touchée la plus haute est la plus proche de l'observateur ; à hauteur égale, la
 * dernière posée l'emporte. Avec core::verticalRay, le résultat est celui de findRailAt.
 * @param catalog Catalogue partagé contenant empreintes et routes.
 * @param rails Liste actuelle des rails posés.
 * @param ray Rayon de visée du pointeur.
 * @return Pièce touchée et point touché, ou absence.
 */
[[nodiscard]] std::optional<RailHit> pickRail(const RailCatalog &catalog,
                                              const PlacedRailList &rails, const core::Ray &ray);

/**
 * @brief Calcule la hauteur de la voie d'une pièce posée à l'aplomb d'un point.
 * @param piece Définition validée.
 * @param pose Pose valide de l'instance.
 * @param point Point X/Z en unités du monde.
 * @return Hauteur Y de l'axe de voie en unités du monde : altitude de la pose pour une pièce
 *         plate, altitude de l'échantillon de route le plus proche pour une pièce en pente.
 */
[[nodiscard]] double trackHeightAt(const CatalogPiece &piece, RailPose pose, RailPoint point);

/** @brief Conflit entre un support automatique et une voie inférieure. */
struct SupportConflict {
    /** @brief Centre du support en cause, en unités du monde. */
    RailPoint point;
    /** @brief Hauteur du dessus du support, en plaques. */
    Plates height{};
    /** @brief Pièce dont l'empreinte croise le support sous sa hauteur. */
    core::InstanceId rail;
    /** @brief Vrai si l'ouvrage en cause est la pile d'un pont (P6.F), faux pour un support. */
    bool pier{};
};

/**
 * @brief Recherche un support automatique qui couperait une voie inférieure.
 *
 * Les supports sont ceux de computeBridgeLayout sur l'ensemble fixed puis changed : aucun sous
 * un port de rail ponté. Le volume d'un support est le prisme de son empreinte
 * (supportFootprint), du plateau jusqu'à sa hauteur : une pièce qui n'en porte aucun port est en
 * conflit si son empreinte recoupe celle du support et que sa voie y passe strictement sous le
 * dessus du support (altitude réelle des routes en pente au voisinage). Les pièces fixes sont
 * supposées compatibles entre elles : seuls les conflits qui mettent en jeu une pièce de changed,
 * ou un support porté par l'une d'elles, sont recherchés. C'est la règle de pose, de déplacement
 * et de collage, dans les deux sens : support posé sur une voie existante, ou voie posée à
 * travers un support existant.
 *
 * Les piles de pont (une par port d'about, pierFootprint, hauteur pierHeight) suivent la même
 * règle, mais sont contrôlées contre toutes les pièces : couper une portée crée une pile sous une
 * pièce fixe. Le conflit porte alors pier = vrai.
 * @param catalog Catalogue partagé contenant ports, routes et empreintes.
 * @param fixed Pièces immobiles, déjà validées.
 * @param changed Pièces posées, déplacées ou collées (identifiants éventuellement provisoires).
 * @param suppress Filtre des supports retirés (piles d'un futur pont), vide pour tout garder.
 * @return Premier conflit trouvé, ou absence si la pose est permise.
 */
[[nodiscard]] std::optional<SupportConflict>
findSupportConflict(const RailCatalog &catalog, std::span<const PlacedRail> fixed,
                    std::span<const PlacedRail> changed,
                    const SupportSuppressor &suppress = SupportSuppressor{});

/**
 * @brief Vérifie qu'un changement de drapeau « pont » garde le circuit cohérent.
 *
 * Les pièces changed portent leur nouveau drapeau. Sont refusés, dans cet ordre : une voie qui
 * passe au-dessus d'un rail ponté sans la séparation stackSeparationPlates (Clearance), une pile
 * qui tomberait sur une voie inférieure (PierConflict) et, au retour au viaduc, un support
 * automatique qui tomberait sur une voie inférieure (SupportConflict).
 * @param catalog Catalogue partagé contenant ports, routes et empreintes.
 * @param fixed Pièces dont le drapeau ne change pas.
 * @param changed Pièces dont le drapeau change, avec leur nouvel état.
 * @return Succès, ou motif du refus.
 */
[[nodiscard]] std::expected<void, BridgeError>
checkBridgeChange(const RailCatalog &catalog, std::span<const PlacedRail> fixed,
                  std::span<const PlacedRail> changed);

/** @brief Port d'une pièce immobile pendant le déplacement d'un groupe. */
struct StaticPort {
    /** @brief Instance propriétaire et identifiant local du port. */
    PortReference reference;
    /** @brief Port absolu dans le monde. */
    RailPort geometry;
    /** @brief Vrai si le port ne rejoint aucun port d'une autre pièce immobile. */
    bool free{};
};

/**
 * @brief Scène figée au début du déplacement d'un groupe de pièces.
 *
 * Le groupe est « décroché » : ses raccords avec les pièces immobiles sont ignorés, si bien que
 * les ports qui les formaient redeviennent libres des deux côtés. Les raccords internes au groupe
 * sont conservés, puisque le groupe se déplace rigidement.
 */
struct GroupMoveScene {
    /** @brief Pièces du groupe à leurs poses d'origine, dans l'ordre de la liste. */
    std::vector<PlacedRail> group;
    /** @brief Ports du groupe qui ne rejoignent aucun port d'une autre pièce du groupe. */
    std::vector<PortReference> groupFreePorts;
    /** @brief Pièces immobiles (hors groupe), dans l'ordre de la liste. */
    std::vector<PlacedRail> rest;
    /** @brief Empreintes monde des pièces immobiles, alignées sur rest. */
    std::vector<std::vector<RailPoint>> restPolygons;
    /** @brief Ports positionnés de toutes les pièces immobiles. */
    std::vector<StaticPort> restPorts;
};

/** @brief Raccord possible d'un groupe déplacé : un port libre du groupe sur un port immobile. */
struct GroupSnap {
    /** @brief Port libre du groupe à raccorder. */
    PortReference groupPort;
    /** @brief Port libre immobile visé ; distance est l'écart actuel entre les deux ports. */
    FreePort target;
};

/**
 * @brief Fige la scène du déplacement d'un groupe : poses d'origine, reste du circuit et ports.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés.
 * @param group Identifiants des pièces déplacées, sans doublon.
 * @return Scène, ou absence si le groupe est vide, contient un doublon, un identifiant inconnu
 *         ou une pièce de type inconnu.
 */
[[nodiscard]] std::optional<GroupMoveScene>
makeGroupMoveScene(const RailCatalog &catalog, const PlacedRailList &rails,
                   std::span<const core::InstanceId> group);

/**
 * @brief Fige la scène du collage d'un groupe : tout le circuit est immobile.
 *
 * Contrairement au déplacement, aucune pièce posée n'est décrochée : le groupe collé n'existe
 * pas encore dans la liste. Ses identifiants provisoires ne servent qu'à désigner ses ports.
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param rails Liste actuelle des rails posés, entièrement immobile.
 * @param group Pièces à coller, à leurs poses de référence, d'identifiants provisoires.
 * @return Scène, ou absence si le groupe est vide, contient un identifiant nul ou en double, une
 *         pose invalide ou une pièce de type inconnu.
 */
[[nodiscard]] std::optional<GroupMoveScene> makeGroupPasteScene(const RailCatalog &catalog,
                                                                const PlacedRailList &rails,
                                                                std::span<const PlacedRail> group);

/**
 * @brief Applique une transformation rigide à un groupe : rotation autour d'un point puis
 *        translation qui amène ce point sur une destination.
 * @param group Pièces à transformer (identifiants et types conservés).
 * @param from Centre de la rotation, en unités du monde.
 * @param to Position finale du centre de rotation, en unités du monde.
 * @param steps Rotation horaire en pas de 11,25 degrés, dans [0, kHeadingCount[.
 * @return Pièces transformées dans le même ordre, ou absence si une pose n'est pas représentable.
 */
[[nodiscard]] std::optional<std::vector<PlacedRail>>
transformGroup(std::span<const PlacedRail> group, RailPoint from, RailPoint to, unsigned steps);

/**
 * @brief Énumère les paires proches entre un port libre du groupe et un port libre immobile de
 *        même altitude.
 * @param catalog Catalogue partagé contenant les ports.
 * @param scene Scène figée du déplacement.
 * @param moved Poses courantes du groupe, dans l'ordre de scene.group.
 * @param radius Écart maximal entre les deux ports, en unités du monde.
 * @return Paires triées par écart croissant, puis par ordre du groupe et de la liste.
 */
[[nodiscard]] std::vector<GroupSnap> groupSnaps(const RailCatalog &catalog,
                                                const GroupMoveScene &scene,
                                                std::span<const PlacedRail> moved, double radius);

/**
 * @brief Déplace et tourne rigidement un groupe pour qu'un de ses ports rejoigne un port visé.
 *
 * La pièce propriétaire du port reçoit la pose de snapRailPose ; la même transformation rigide
 * est appliquée au reste du groupe.
 * @param catalog Catalogue partagé contenant les ports.
 * @param moved Poses courantes du groupe.
 * @param groupPort Port du groupe à raccorder.
 * @param target Port absolu visé.
 * @return Poses aimantées, ou absence si le raccord est impossible.
 */
[[nodiscard]] std::optional<std::vector<PlacedRail>> snapGroup(const RailCatalog &catalog,
                                                               std::span<const PlacedRail> moved,
                                                               const PortReference &groupPort,
                                                               RailPort target);

/**
 * @brief Indique si un groupe peut être posé à ses poses courantes.
 *
 * Chaque pivot doit appartenir au plateau et chaque port rester entre le plateau et le dernier
 * étage ; aucune pièce du groupe ne doit chevaucher une pièce immobile à laquelle elle n'est pas
 * raccordée, sauf séparation verticale d'au moins kMinStackSeparationPlates ; chaque port libre du groupe rencontre au plus
 * un port immobile, lui-même libre (sinon le graphe reconstruit serait ambigu). Aucun support
 * automatique ne doit couper une voie inférieure (findSupportConflict, le groupe étant la partie
 * modifiée).
 * @param catalog Catalogue partagé contenant ports et empreintes.
 * @param scene Scène figée du déplacement.
 * @param moved Poses courantes du groupe, dans l'ordre de scene.group.
 * @return Vrai si la pose du groupe est autorisée.
 */
[[nodiscard]] bool groupPlacementValid(const RailCatalog &catalog, const GroupMoveScene &scene,
                                       std::span<const PlacedRail> moved);

} // namespace tinytracks::railway
