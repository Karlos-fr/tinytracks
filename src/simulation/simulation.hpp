/**
 * @file simulation.hpp
 * @brief Déclare le point d'entrée de la simulation, avancée par pas de temps fixes : flotte de
 *        convois (trains et wagons garés), attelage, dételage, pose, aiguillages, collisions et
 *        véhicules déraillés (N3.6).
 */
#pragma once

#include "core/frame_clock.hpp"
#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "core/vehicle_instance.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_network.hpp"
#include "railway/turnout_board.hpp"
#include "simulation/derailment.hpp"
#include "simulation/train.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <utility>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/**
 * @brief Borne technique haute du nombre de véhicules en jeu (une vapeur et son tender comptent
 *        pour un).
 *
 * Le joueur pose autant de trains et de wagons qu'il veut : cette borne ne protège que la
 * mémoire, le temps de calcul d'un pas et, plus tard, la taille des fichiers (AGENTS.md,
 * section 7 : tailles excessives refusées). À 256 véhicules, un pas de simulation reste de
 * l'ordre de la milliseconde.
 */
inline constexpr std::size_t kMaxRollingStock = 256;
/**
 * @brief Vitesse d'accostage, en unités par seconde : un convoi qui en rejoint un autre à cette
 *        vitesse relative ou moins s'y attelle ; au-delà, c'est une collision et les deux
 *        convois déraillent (N3.6).
 */
inline constexpr double kDockingSpeed = 2.0;
/**
 * @brief Distance d'aimantation d'une pose, en unités : un véhicule posé à moins de cette
 *        distance (au-delà de l'écart d'attelage) du bout d'un convoi glisse jusqu'à lui et s'y
 *        attelle.
 */
inline constexpr double kCouplingSnapDistance = 1.0;
/**
 * @brief Demi-zone de clic autour d'un attelage, en unités le long de la voie : un clic aussi
 *        près des tampons de deux véhicules attelés les dételle.
 */
inline constexpr double kJointPickRadius = 0.6;

/**
 * @brief Ensemble des convois et des véhicules déraillés en jeu, copiable pour l'historique
 *        annuler / rétablir.
 */
struct Fleet {
    /** @brief Convois dans leur ordre de traitement, du plus ancien au plus récent. */
    std::vector<Train> trains;
    /**
     * @brief Locomotive du train actif (piloté par le joueur), ou identifiant nul sans train ;
     *        le train actif est le convoi qui la contient.
     */
    core::InstanceId active;
    /** @brief Véhicules déraillés, hors de la voie, dans l'ordre de leur déraillement (N3.6). */
    std::vector<Wreck> wrecks;
};

/** @brief Motifs de refus d'une pose de véhicules. */
enum class PlacementRefusal : std::uint8_t {
    /** @brief Hors de la voie, ou à cheval sur une extrémité libre. */
    OffTrack,
    /** @brief Sur un autre véhicule. */
    Occupied,
    /** @brief Borne technique kMaxRollingStock atteinte. */
    TooMany,
};

/** @brief Bout d'un convoi à atteler à une pose. */
struct CouplingTarget {
    /** @brief Premier véhicule du convoi touché, qui l'identifie quel que soit son rang. */
    core::InstanceId owner;
    /** @brief Vrai si le tampon avant de la pose touche ce convoi, faux pour le tampon arrière. */
    bool atFront{};
    /** @brief Vrai si le convoi est touché par son tampon arrière, faux par son tampon avant. */
    bool ownerRear{};
};

/** @brief Pose envisagée sous le pointeur : position aimantée, validité et pièces du fantôme. */
struct PlacementPlan {
    /** @brief Vrai si la pose est possible. */
    bool allowed{};
    /** @brief Motif du refus lorsque allowed est faux. */
    PlacementRefusal refusal{PlacementRefusal::OffTrack};
    /** @brief Convoi assemblé à sa position aimantée, absent hors voie. */
    std::optional<Train> candidate;
    /** @brief Convois auxquels la pose s'attellerait, au plus un par bout. */
    std::vector<CouplingTarget> couplings;
    /** @brief Pièces du fantôme à dessiner, vides hors voie. */
    std::vector<core::VehicleInstance> parts;
};

/** @brief Véhicule visé par un rayon. */
struct VehiclePick {
    /** @brief Rang du convoi dans la flotte. */
    std::size_t train{};
    /** @brief Rang du véhicule dans le convoi. */
    std::size_t vehicle{};
    /**
     * @brief Attelage visé, rang du véhicule avant de la paire (dételage entre joint et
     *        joint + 1), ou absence loin des tampons.
     */
    std::optional<std::size_t> joint;
    /** @brief Point touché sur la caisse, en unités du monde. */
    core::Vec3 point;
};

/** @brief Événement de la simulation que la session traduit en retour visuel ou message. */
enum class SimulationEvent : std::uint8_t {
    /** @brief Deux convois viennent de s'atteler. */
    Coupled,
    /**
     * @brief Des véhicules viennent de dérailler (N3.6) : collision, bout de voie pris trop vite
     *        ou voie disparue sous un convoi.
     */
    Derailed,
    /** @brief Un convoi arrêté sur une section de dételage vient d'y être dételé (N6.9). */
    Uncoupled,
};

/**
 * @brief Avance l'état logique du jeu d'un nombre entier de pas fixes.
 *
 * L'orchestrateur lui transmet le nombre de pas calculé par l'horloge, jamais un delta réel ; à
 * chacun de ces pas fixes, la session fait aussi avancer la météo et les voitures
 * (GameSession::stepWorld). Elle possède la flotte : convois menés par une locomotive et wagons
 * garés, traités à chaque pas dans l'ordre de la flotte (du plus ancien au plus récent) pour
 * rester déterministe, et véhicules déraillés. Un convoi qui rejoint un autre à kDockingSpeed ou
 * moins s'y attelle ; plus vite, c'est une collision (N3.6) : les deux convois déraillent. Deux
 * caisses de convois différents qui se chevauchent (branches d'un aiguillage, croisement), un
 * convoi qui arrive au bout d'une voie à plus de kTrackEndDerailSpeed ou dont la voie disparaît
 * déraillent aussi. Ordre d'un pas : aiguillages, véhicules déraillés, convois dans l'ordre de
 * la flotte, chevauchements entre convois, puis déraillements dans l'ordre décroissant des
 * rangs. Elle possède aussi les positions des aiguillages, dont les transitions avancent au même
 * pas ; seul le joueur les commande.
 */
class Simulation {
public:
    /**
     * @brief Remet la simulation à son état initial, sans convoi ni aiguillage.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Remplace l'état par celui d'un circuit chargé : aiguillages au repos sur leur
     *        position et train à l'arrêt (P7.A), seul convoi de la flotte.
     * @param turnouts Positions des aiguillages hors voie directe, par instance.
     * @param train Train reconstruit et validé, ou absence.
     * @return Aucun (void).
     */
    void restore(std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
                 std::optional<Train> train);

    /**
     * @brief Remplace l'état par celui d'un circuit chargé avec sa flotte (N3.7) : aiguillages au
     *        repos sur leur position, convois à l'arrêt et véhicules déraillés, identifiants du
     *        fichier conservés.
     * @param turnouts Positions des aiguillages hors voie directe, par instance.
     * @param fleet Flotte reconstruite et validée.
     * @return Aucun (void).
     */
    void restore(std::span<const std::pair<core::InstanceId, railway::TurnoutPosition>> turnouts,
                 Fleet fleet);

    /**
     * @brief Exécute un pas fixe de durée core::FrameClock::kStepSeconds : aiguillages, véhicules
     *        déraillés, puis chaque convoi dans l'ordre de la flotte (vitesse, déplacement,
     *        attelage ou collision), chevauchements entre convois et déraillements.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Aucun (void).
     */
    void step(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
              const railway::RailNetwork &network);

    /**
     * @brief Bascule un aiguillage à la demande du joueur, sauf sous un convoi ou en transition.
     *
     * L'aiguillage est réputé occupé s'il porte une partie d'un convoi (tampons et bogies
     * compris), s'il est à moins de kTurnoutClearance d'un tampon, ou si l'extrémité qui mène
     * pourrait l'atteindre avant la fin de la transition des lames.
     * @param rail Instance visée.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Nouvelle position commandée, ou motif typé du refus sans aucun effet.
     */
    [[nodiscard]] std::expected<railway::TurnoutPosition, railway::TurnoutSwitchError>
    toggleTurnout(core::InstanceId rail, const railway::RailCatalog &catalog,
                  const railway::PlacedRailList &rails, const railway::RailNetwork &network);

    /**
     * @brief Énumère les rails qui portent un convoi, pour refuser de les soulever.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Identifiants sans doublon, de tous les convois sur la voie.
     */
    [[nodiscard]] std::vector<core::InstanceId>
    occupiedRails(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                  const railway::RailNetwork &network) const;

    /**
     * @brief Expose les positions et transitions des aiguillages.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine modification de la simulation.
     */
    [[nodiscard]] const railway::TurnoutBoard &turnouts() const noexcept;

    /**
     * @brief Pose un train seul à l'arrêt sur un rail, en remplaçant toute la flotte ; il
     *        devient le train actif.
     *
     * La flotte précédente n'est remplacée qu'en cas de succès (démarrage et démonstration).
     * @param rail Instance qui porte l'arrière du train (dernier wagon).
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @param wagons Nombre de wagons porte-conteneurs derrière la locomotive, borné à kMaxWagons.
     * @param kind Locomotive de tête ; la vapeur est suivie de son tender.
     * @return Vrai si le train a été posé tout entier.
     */
    bool placeTrain(core::InstanceId rail, const railway::RailCatalog &catalog,
                    const railway::PlacedRailList &rails, const railway::RailNetwork &network,
                    std::size_t wagons = 0, LocomotiveKind kind = LocomotiveKind::Diesel);

    /**
     * @brief Expose le train actif, piloté par les touches et le compteur.
     * @param none Aucun paramètre.
     * @return Convoi actif en lecture seule, ou nullptr sans train mené par une locomotive.
     */
    [[nodiscard]] const Train *train() const noexcept;

    /**
     * @brief Donne le rang du train actif dans la flotte.
     * @param none Aucun paramètre.
     * @return Rang, ou absence sans train mené par une locomotive.
     */
    [[nodiscard]] std::optional<std::size_t> activeIndex() const noexcept;

    /**
     * @brief Rend actif le convoi d'un véhicule, s'il compte une locomotive.
     * @param train Rang du convoi dans la flotte.
     * @return Vrai si le convoi est désormais actif.
     */
    bool activate(std::size_t train) noexcept;

    /**
     * @brief Expose les convois, dans leur ordre de traitement.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'à la prochaine modification de la flotte.
     */
    [[nodiscard]] std::span<const Train> trains() const noexcept;

    /**
     * @brief Expose la flotte entière, pour l'historique annuler / rétablir.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine modification.
     */
    [[nodiscard]] const Fleet &fleet() const noexcept;

    /**
     * @brief Remplace la flotte, par exemple pour annuler ou rétablir une pose ; les aiguillages
     *        ne changent pas.
     * @param fleet Flotte enregistrée.
     * @return Aucun (void).
     */
    void restoreFleet(Fleet fleet);

    /**
     * @brief Compte les véhicules en jeu.
     * @param none Aucun paramètre.
     * @return Somme des véhicules de tous les convois.
     */
    [[nodiscard]] std::size_t vehicleCount() const noexcept;

    /**
     * @brief Transmet la commande accélérer au train actif, s'il existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void accelerateTrain() noexcept;

    /**
     * @brief Transmet la commande ralentir (puis marche arrière) au train actif, s'il existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void decelerateTrain() noexcept;

    /**
     * @brief Transmet la commande arrêter au train actif, s'il existe.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stopTrain() noexcept;

    /**
     * @brief Évalue une pose de véhicules sans rien changer : aimantation contre le bout d'un
     *        convoi proche, refus hors voie, sur un véhicule ou au-delà de la borne. Visée sur
     *        un véhicule, la pose glisse jusqu'à la place libre la plus proche le long de la
     *        voie (au plus 15 unités), où elle s'attelle.
     * @param group Véhicules de l'avant vers l'arrière (identifiants nuls pour une pose neuve).
     * @param front Curseur du centre du premier véhicule, orienté vers l'avant du groupe.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Pose envisagée, avec les pièces de son fantôme.
     */
    [[nodiscard]] PlacementPlan planPlacement(std::vector<Vehicle> group, const TrackCursor &front,
                                              const railway::RailCatalog &catalog,
                                              const railway::PlacedRailList &rails,
                                              const railway::RailNetwork &network) const;

    /**
     * @brief Pose des véhicules à l'arrêt, attelés au convoi qu'ils touchent (petit rebond) ou
     *        garés seuls ; une locomotive posée rend son convoi actif.
     * @param group Véhicules de l'avant vers l'arrière ; les identifiants nuls sont attribués.
     * @param front Curseur du centre du premier véhicule, orienté vers l'avant du groupe.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Rang du convoi qui contient la pose, ou motif du refus sans aucun effet.
     */
    std::expected<std::size_t, PlacementRefusal> placeVehicles(std::vector<Vehicle> group,
                                                               const TrackCursor &front,
                                                               const railway::RailCatalog &catalog,
                                                               const railway::PlacedRailList &rails,
                                                               const railway::RailNetwork &network);

    /**
     * @brief Recherche le véhicule dont la caisse est visée par un rayon, le plus proche de la
     *        caméra, et l'attelage visé si le rayon touche près des tampons d'une paire.
     * @param ray Rayon de visée du pointeur.
     * @return Véhicule touché, ou absence.
     */
    [[nodiscard]] std::optional<VehiclePick> pickVehicle(const core::Ray &ray) const;

    /**
     * @brief Dételle deux véhicules : le convoi est coupé en deux convois qui gardent leur
     *        vitesse ; la partie sans locomotive ralentit jusqu'à l'arrêt.
     * @param train Rang du convoi.
     * @param joint Rang du véhicule avant de la paire à dételer.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Vrai si les véhicules ont été dételés.
     */
    bool uncouple(std::size_t train, std::size_t joint, const railway::RailCatalog &catalog,
                  const railway::PlacedRailList &rails, const railway::RailNetwork &network);

    /**
     * @brief Supprime un véhicule ; ses voisins forment deux convois séparés.
     * @param train Rang du convoi.
     * @param vehicle Rang du véhicule dans le convoi.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Vrai si le véhicule a été supprimé.
     */
    bool removeVehicle(std::size_t train, std::size_t vehicle, const railway::RailCatalog &catalog,
                       const railway::PlacedRailList &rails, const railway::RailNetwork &network);

    /**
     * @brief Retire un convoi de la flotte pour le soulever.
     * @param train Rang du convoi.
     * @return Convoi retiré, ou absence pour un rang inconnu.
     */
    std::optional<Train> takeTrain(std::size_t train);

    /**
     * @brief Remet un convoi soulevé à sa place d'origine (geste annulé ou pose refusée).
     * @param train Convoi retiré par takeTrain.
     * @param index Rang qu'il occupait, borné à la taille de la flotte.
     * @return Aucun (void).
     */
    void returnTrain(Train train, std::size_t index);

    /**
     * @brief Recalcule les pièces à dessiner de chaque convoi ; un convoi immobilisé (voie
     *        disparue) garde celles de sa dernière pose.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Aucun (void).
     */
    void refreshViews(const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                      const railway::RailNetwork &network);

    /**
     * @brief Expose les pièces à dessiner d'un convoi, calculées par refreshViews.
     * @param train Rang du convoi.
     * @return Pièces de l'avant vers l'arrière, vides pour un rang inconnu.
     */
    [[nodiscard]] std::span<const core::VehicleInstance> parts(std::size_t train) const noexcept;

    /**
     * @brief Indique si un convoi est immobilisé faute de voie.
     * @param train Rang du convoi.
     * @return Vrai si sa voie a disparu depuis le dernier refreshViews ou le dernier pas.
     */
    [[nodiscard]] bool stranded(std::size_t train) const noexcept;

    /**
     * @brief Expose les véhicules déraillés (N3.6).
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'à la prochaine modification de la flotte.
     */
    [[nodiscard]] std::span<const Wreck> wrecks() const noexcept;

    /**
     * @brief Recherche le véhicule déraillé visé par un rayon, le plus proche de la caméra.
     * @param ray Rayon de visée du pointeur.
     * @return Rang dans wrecks(), ou absence.
     */
    [[nodiscard]] std::optional<std::size_t> pickWreck(const core::Ray &ray) const;

    /**
     * @brief Remet un véhicule déraillé sur la voie la plus proche, dans le sens de sa caisse :
     *        sur la place libre la plus proche, attelé s'il touche un convoi ; une vapeur
     *        revient avec son tender.
     * @param wreck Rang du véhicule dans wrecks().
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Vrai si le véhicule est de nouveau sur la voie ; faux sans aucun effet.
     */
    bool repairWreck(std::size_t wreck, const railway::RailCatalog &catalog,
                     const railway::PlacedRailList &rails, const railway::RailNetwork &network);

    /**
     * @brief Supprime un véhicule déraillé (et le tender d'une vapeur).
     * @param id Identifiant du véhicule.
     * @return Vrai si un véhicule déraillé a été supprimé.
     */
    bool removeWreck(core::InstanceId id);

    /**
     * @brief Indique si un convoi a perdu sa voie (rail supprimé sous lui) : il déraillera au
     *        prochain pas.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Vrai si au moins un convoi n'est plus entièrement sur la voie.
     */
    [[nodiscard]] bool offTrack(const railway::RailCatalog &catalog,
                                const railway::PlacedRailList &rails,
                                const railway::RailNetwork &network) const;

    /**
     * @brief Retire la flotte d'avant la dernière collision, pour qu'Annuler revienne avant le
     *        choc : flotte au début du pas où le choc a eu lieu, convois accidentés arrêtés.
     * @param none Aucun paramètre.
     * @return Flotte d'avant le choc, ou absence sans collision depuis le dernier appel.
     */
    std::optional<Fleet> takeCrashSnapshot();

    /**
     * @brief Retire et rend les chocs survenus depuis le dernier appel : collisions et chocs des
     *        véhicules déraillés sur le sol, pour la poussière, les étincelles et la secousse.
     * @param none Aucun paramètre.
     * @return Chocs dans l'ordre où ils sont survenus.
     */
    std::vector<WreckImpact> takeImpacts();

    /**
     * @brief Retire et rend les événements survenus depuis le dernier appel.
     * @param none Aucun paramètre.
     * @return Événements dans l'ordre où ils sont survenus.
     */
    std::vector<SimulationEvent> takeEvents();

    /**
     * @brief Retourne le nombre de pas exécutés depuis la dernière remise à zéro.
     * @param none Aucun paramètre.
     * @return Nombre de pas fixes.
     */
    [[nodiscard]] std::uint64_t ticks() const noexcept;

private:
    /** @brief Convoi qui déraille à la fin du pas, et son élan. */
    struct Derailing {
        /** @brief Rang du convoi dans la flotte. */
        std::size_t train{};
        /** @brief Vitesse horizontale commune après le choc, en unités par seconde. */
        core::Vec2 velocity;
        /** @brief Violence du choc (crashViolence). */
        double violence{};
        /** @brief Côté de l'écart latéral, +1 ou -1. */
        double side{1.0};
        /** @brief Point du choc, en unités du monde. */
        core::Vec3 impact;
        /** @brief Vrai pour une collision ou un bout de voie, faux pour une voie disparue. */
        bool collision{true};
    };

    /** @brief Pièces dessinées d'un convoi et rang de la caisse de chacun de ses véhicules. */
    struct TrainView {
        /** @brief Pièces de la dernière pose valide. */
        std::vector<core::VehicleInstance> parts;
        /** @brief Rang dans parts de la caisse de chaque véhicule. */
        std::vector<std::size_t> bodies;
        /** @brief Vrai si la voie du convoi a disparu : pièces figées. */
        bool stranded{};
    };

    /**
     * @brief Attribue un identifiant aux véhicules qui n'en ont pas.
     * @param vehicles Véhicules complétés sur place.
     * @return Aucun (void).
     */
    void assignIds(std::vector<Vehicle> &vehicles) noexcept;

    /**
     * @brief Oriente un convoi pour que sa première locomotive regarde vers l'avant.
     * @param train Convoi à orienter.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Convoi orienté (inchangé sans locomotive ou s'il ne peut être retourné).
     */
    [[nodiscard]] Train normalized(Train train, const railway::RailCatalog &catalog,
                                   const railway::PlacedRailList &rails,
                                   const railway::RailNetwork &network) const;

    /**
     * @brief Évalue une pose à un point de voie donné : assemblage, aimantation contre le bout
     *        d'un convoi proche, puis refus sur un véhicule ou au-delà de la borne.
     * @param group Véhicules de l'avant vers l'arrière.
     * @param front Curseur du centre du premier véhicule, orienté vers l'avant du groupe.
     * @param obstacles Portions de voie occupées par les convois de la flotte.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Pose envisagée.
     */
    [[nodiscard]] PlacementPlan planAt(const std::vector<Vehicle> &group, const TrackCursor &front,
                                       std::span<const ObstacleSpan> obstacles,
                                       const railway::RailCatalog &catalog,
                                       const railway::PlacedRailList &rails,
                                       const railway::RailNetwork &network) const;

    /**
     * @brief Construit les portions de voie occupées par tous les convois sauf un.
     * @param spans Portions de chaque convoi, alignées sur la flotte.
     * @param except Rang du convoi exclu.
     * @return Obstacles pour ce convoi.
     */
    [[nodiscard]] static std::vector<ObstacleSpan>
    obstaclesFor(std::span<const std::vector<TrackSpan>> spans, std::size_t except);

    /**
     * @brief Attelle deux convois dont les tampons se touchent : le second est retourné si besoin
     *        puis placé devant ou derrière le premier, avec un petit rebond à l'attelage.
     * @param mover Rang du convoi dont le bout touche l'autre.
     * @param other Rang du convoi touché.
     * @param moverFront Vrai si c'est le tampon avant de mover qui touche.
     * @param otherRear Vrai si other est touché par son tampon arrière.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Rang du convoi attelé (le plus petit des deux), ou absence si l'assemblage échoue.
     */
    std::optional<std::size_t> join(std::size_t mover, std::size_t other, bool moverFront,
                                    bool otherRear, const railway::RailCatalog &catalog,
                                    const railway::PlacedRailList &rails,
                                    const railway::RailNetwork &network);

    /**
     * @brief Recherche le convoi qui contient un véhicule.
     * @param vehicle Identifiant du véhicule.
     * @return Rang du convoi, ou absence.
     */
    [[nodiscard]] std::optional<std::size_t> trainOf(core::InstanceId vehicle) const noexcept;

    /**
     * @brief Garde un train actif s'il en existe un : la première locomotive de la flotte
     *        remplace une locomotive active disparue.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void ensureActive() noexcept;

    /**
     * @brief Recalcule les pièces d'un convoi ; un convoi hors voie garde les dernières.
     * @param index Rang du convoi.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Aucun (void).
     */
    void refreshView(std::size_t index, const railway::RailCatalog &catalog,
                     const railway::PlacedRailList &rails, const railway::RailNetwork &network);

    /**
     * @brief Donne la direction horizontale de la marche d'un convoi, d'après la caisse qui
     *        mène (la première en marche avant, la dernière en marche arrière).
     * @param index Rang du convoi, dont la vue est à jour.
     * @param speed Vitesse signée du convoi, dont seul le signe compte.
     * @return Direction unitaire dans le monde (x, z), nulle sans pièces.
     */
    [[nodiscard]] core::Vec2 worldVelocity(std::size_t index, double speed) const noexcept;

    /**
     * @brief Donne le point avant d'un convoi dans le sens de sa marche, pour situer un choc.
     * @param index Rang du convoi, dont la vue est à jour.
     * @param ahead Vrai pour le bout avant du convoi, faux pour le bout arrière.
     * @return Point au sol, au bout de la caisse extrême.
     */
    [[nodiscard]] core::Vec3 endPoint(std::size_t index, bool ahead) const noexcept;

    /**
     * @brief Marque deux convois qui se heurtent : vitesse commune selon leur nombre de
     *        véhicules, côté opposé de l'écart, violence selon la vitesse de rapprochement.
     * @param first Rang du premier convoi.
     * @param second Rang du second convoi.
     * @param closing Vitesse de rapprochement, en unités par seconde.
     * @param impact Point du choc.
     * @param pending Déraillements du pas, complétés sans doublon.
     * @return Aucun (void).
     */
    void collide(std::size_t first, std::size_t second, double closing, core::Vec3 impact,
                 std::vector<Derailing> &pending) const;

    /**
     * @brief Cherche les caisses de convois différents qui se chevauchent (branches d'un
     *        aiguillage, croisement), alors que l'un au moins roule.
     * @param pending Déraillements du pas, complétés.
     * @return Aucun (void).
     */
    void detectOverlaps(std::vector<Derailing> &pending) const;

    /**
     * @brief Fait dérailler les convois marqués, dans l'ordre décroissant de leur rang, et
     *        enregistre la flotte d'avant le choc pour Annuler.
     * @param pending Déraillements du pas.
     * @return Aucun (void).
     */
    void derail(std::vector<Derailing> pending);

    /**
     * @brief Dételle les convois qui viennent de s'arrêter sur une section de dételage (N6.9) :
     *        chaque attelage dont le milieu est au-dessus d'une pièce de dételage est ouvert ; un
     *        convoi qui la franchit sans s'arrêter n'est jamais touché.
     * @param stopping Premiers véhicules des convois qui roulaient au début du pas.
     * @param catalog Catalogue des pièces du circuit.
     * @param rails Rails posés du circuit.
     * @param network Graphe des raccords du circuit.
     * @return Aucun (void).
     */
    void uncoupleStopped(std::span<const core::InstanceId> stopping,
                         const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
                         const railway::RailNetwork &network);

    /**
     * @brief Aligne les vues sur la flotte après une modification de sa composition.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void resizeViews();

    /** @brief Nombre de pas fixes exécutés. */
    std::uint64_t ticks_{};
    /** @brief Convois en jeu et train actif. */
    Fleet fleet_;
    /** @brief Pièces dessinées de chaque convoi, alignées sur fleet_.trains. */
    std::vector<TrainView> views_;
    /** @brief Prochain identifiant de véhicule ; jamais réutilisé pendant la session. */
    std::uint64_t nextVehicleId_{1};
    /** @brief Événements en attente d'être lus par la session. */
    std::vector<SimulationEvent> events_;
    /** @brief Positions commandées et transitions des aiguillages posés. */
    railway::TurnoutBoard turnouts_;
    /** @brief Convois au début du pas en cours, quand l'un roule : base de l'instantané. */
    std::vector<Train> stepStart_;
    /** @brief Train actif au début du pas en cours. */
    core::InstanceId stepStartActive_;
    /** @brief Flotte d'avant la dernière collision, en attente d'être lue par la session. */
    std::optional<Fleet> crashSnapshot_;
    /** @brief Chocs en attente d'être lus par la session. */
    std::vector<WreckImpact> impacts_;
};

} // namespace tinytracks::simulation
