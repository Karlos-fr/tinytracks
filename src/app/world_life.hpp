/**
 * @file world_life.hpp
 * @brief Déclare le monde vivant autour du train : heure du jour, météo, voitures, traces dans
 *        la neige, guirlandes, passages à niveau, feux tricolores et lanternes.
 */
#pragma once

#include "core/flat_board.hpp"
#include "core/identifiers.hpp"
#include "core/vehicle_instance.hpp"
#include "editor/editor_controller.hpp"
#include "rendering/day_cycle.hpp"
#include "rendering/renderer.hpp"
#include "rendering/snow_tracks.hpp"
#include "settings/settings.hpp"
#include "simulation/crash_effects.hpp"
#include "simulation/derailment.hpp"
#include "simulation/steam_exhaust.hpp"
#include "simulation/traffic.hpp"
#include "simulation/train.hpp"
#include "world/garland.hpp"
#include "world/seasons.hpp"
#include "world/trees.hpp"
#include "world/weather.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/** @brief Locomotive à vapeur dont la cheminée fume à cette image. */
struct SteamSource {
    /** @brief Identifiant du véhicule, qui retrouve son échappement d'une image à l'autre. */
    core::InstanceId id;
    /** @brief Caisse, distance parcourue et vitesses dans le sens de la locomotive. */
    simulation::ExhaustInput input;
};

/**
 * @brief Monde vivant de la session et ses vues de l'image.
 *
 * Deux horloges le font avancer : step, par pas fixes avec la simulation, pour tout ce qui doit
 * rester déterministe (temps du monde, météo, circulation) ; update, une fois par image avec le
 * temps des animations, pour les barrières, l'heure du jour, les traces et les vues à dessiner.
 */
class WorldLife {
public:
    /**
     * @brief Repart d'une circulation vide et de guirlandes en mode automatique, au démarrage
     *        d'une session.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset();

    /**
     * @brief Remet à zéro le temps du monde (cycle des feux) quand le circuit est remplacé.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void forgetCircuit() noexcept;

    /**
     * @brief Remplace les effets des guirlandes, par exemple ceux d'un circuit chargé.
     * @param garlands Effets par décor ; les décors absents reviennent au mode automatique.
     * @return Aucun (void).
     */
    void restoreGarlands(std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands);

    /**
     * @brief Liste les effets de guirlande hors du mode automatique, pour l'enregistrement.
     * @param none Aucun paramètre.
     * @return Paires (décor, effet), dans l'ordre des identifiants.
     */
    [[nodiscard]] std::vector<std::pair<core::InstanceId, world::GarlandMode>>
    savedGarlands() const;

    /**
     * @brief Passe la guirlande d'un décor à l'effet suivant, comme le bouton d'une vraie
     *        guirlande.
     * @param decor Décor dont le boîtier a été cliqué.
     * @return Nouvel effet de la guirlande.
     */
    world::GarlandMode cycleGarland(core::InstanceId decor);

    /**
     * @brief Ajoute une voiture sur la route visée, ou retire celle qui s'y trouve (mode
     *        voitures, P8.A3).
     * @param x Abscisse du point visé sur la chaussée, en unités du monde.
     * @param z Ordonnée Z du point visé sur la chaussée, en unités du monde.
     * @return Aucun (void).
     */
    void toggleCarAt(double x, double z);

    /**
     * @brief Fait avancer d'un pas fixe le monde vivant autour du train : temps du monde, météo
     *        puis voitures. Appelé avec la simulation, jamais avec le temps réel d'une image,
     *        pour garder la circulation déterministe (AGENTS.md, section 7).
     * @param seconds Durée du pas fixe, en secondes.
     * @param editor Circuit courant, dont les routes et les passages à niveau.
     * @param weather Météo choisie par le joueur.
     * @return Aucun (void).
     */
    void step(double seconds, const editor::EditorController &editor, settings::Weather weather);

    /**
     * @brief Fait avancer les animations de l'image et prépare les vues du monde : lumières
     *        (guirlandes, feux tricolores, lanternes, passages à niveau et leurs barrières),
     *        heure du jour, voitures et traces dans la neige.
     * @param editor Circuit courant.
     * @param vehicles Éléments du train à l'image, qui déclenchent les passages à niveau.
     * @param lifted Pièces en main, dont les lumières ne sont pas allumées.
     * @param animationSeconds Temps réel cumulé des animations, en secondes.
     * @param current Réglages du joueur (ambiance et durée d'une journée).
     * @param steam Locomotives à vapeur à cette image, qui fument (N2.4), une par identifiant.
     * @return Aucun (void).
     */
    void update(const editor::EditorController &editor,
                std::span<const core::VehicleInstance> vehicles,
                std::span<const rendering::LiftedRail> lifted, double animationSeconds,
                const settings::Settings &current,
                std::span<const SteamSource> steam = std::span<const SteamSource>());

    /**
     * @brief Fait avancer les effets des déraillements (N3.6) : poussière, étincelles, éclats,
     *        vapeur et secousse de la caméra, au rythme de la simulation.
     * @param seconds Durée simulée écoulée, en secondes.
     * @param impacts Chocs survenus pendant ces pas.
     * @param wrecks Véhicules déraillés.
     * @return Aucun (void).
     */
    void stepCrash(double seconds, std::span<const simulation::WreckImpact> impacts,
                   std::span<const simulation::Wreck> wrecks);

    /**
     * @brief Donne le décalage de la secousse de la caméra après un choc.
     * @param animationSeconds Temps réel cumulé des animations, en secondes.
     * @return Décalage sans unité, chaque composante dans [-1, 1], nul au calme.
     */
    [[nodiscard]] core::Vec3 shakeOffset(double animationSeconds) const noexcept;

    /**
     * @brief Donne l'heure montrée par l'horloge du ciel : celle du monde dans le cycle
     *        jour/nuit, sinon l'heure du moment clé de l'ambiance figée.
     * @param ambience Ambiance choisie par le joueur.
     * @return Heure dans [0, 24).
     */
    [[nodiscard]] double displayHours(settings::Ambience ambience) const noexcept;

    /**
     * @brief Donne la circulation routière, pour la caméra embarquée (N8.2).
     * @param none Aucun paramètre.
     * @return Voitures et trajets, valables jusqu'au prochain pas.
     */
    [[nodiscard]] const simulation::Traffic &traffic() const noexcept {
        return traffic_;
    }

    /**
     * @brief Donne le cycle des saisons (N4.3), pour l'étiquette de l'horloge et l'aspect des
     *        arbres.
     * @param none Aucun paramètre.
     * @return Saisons du monde.
     */
    [[nodiscard]] const world::SeasonClock &seasons() const noexcept {
        return seasons_;
    }

    /**
     * @brief Complète l'image avec les vues du monde : lumières, barrières, voitures, ambiance,
     *        météo et traces dans la neige.
     * @param frame Image en préparation, dont seuls les champs du monde sont écrits ; elle
     *        emprunte les vues de l'objet jusqu'à la prochaine image.
     * @param current Réglages du joueur, pour l'ambiance de l'image.
     * @return Aucun (void).
     */
    void describe(rendering::RenderFrame &frame, const settings::Settings &current) const;

private:
    /**
     * @brief Fait avancer la météo (P8.B4) d'un pas fixe et rend les conducteurs prudents sous la
     *        pluie ou la neige.
     * @param seconds Durée du pas fixe, en secondes.
     * @param weather Météo choisie par le joueur.
     * @return Aucun (void).
     */
    void stepWeather(double seconds, settings::Weather weather);

    /**
     * @brief Fait circuler les voitures d'un pas fixe (P8.A3) : graphe reconstruit si les routes
     *        ont changé, trafic automatique complété, conduite avec les feux du temps du monde et
     *        les barrières des passages à niveau.
     * @param seconds Durée du pas fixe, en secondes.
     * @param editor Circuit courant.
     * @return Aucun (void).
     */
    void stepTraffic(double seconds, const editor::EditorController &editor);

    /**
     * @brief Prépare les lumières de l'image : ampoules des guirlandes (position selon la pose de
     *        chaque décor, couleur selon son effet), lampes des feux tricolores, lanternes et
     *        passages à niveau, dont les barrières avancent.
     *
     * Un décor en main n'est pas éclairé ; les effets et barrières des pièces retirées sont
     * oubliés.
     * @param editor Circuit courant.
     * @param vehicles Éléments du train à l'image.
     * @param lifted Pièces en main.
     * @param animationSeconds Temps réel cumulé des animations, en secondes.
     * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
     * @return Aucun (void).
     */
    void updateWorldLights(const editor::EditorController &editor,
                           std::span<const core::VehicleInstance> vehicles,
                           std::span<const rendering::LiftedRail> lifted, double animationSeconds,
                           double elapsed);

    /**
     * @brief Ajoute aux ampoules de l'image les lampes des feux tricolores d'une route posée
     *        (P8.A2) : la lampe de la couleur du cycle de son axe est allumée, les deux autres
     *        gardent un verre sombre teinté.
     * @param piece Définition de la route.
     * @param pose Pose de l'instance.
     * @return Aucun (void).
     */
    void appendTrafficLamps(const railway::CatalogPiece &piece, railway::RailPose pose);

    /**
     * @brief Anime un passage à niveau posé (P8.A2) : alarme si un élément du train approche,
     *        lisses qui se baissent ou se lèvent, feux rouges qui clignotent par paires tant que
     *        l'alarme dure ou qu'une lisse n'est pas levée.
     * @param piece Définition de la pièce ; rien n'est fait pour une autre famille.
     * @param rail Instance posée.
     * @param elapsed Durée écoulée depuis l'image précédente, en secondes.
     * @param animationSeconds Temps réel cumulé des animations, pour le clignotement.
     * @param vehicles Positions monde des éléments du train.
     * @return Aucun (void).
     */
    void appendLevelCrossing(const railway::CatalogPiece &piece, const railway::PlacedRail &rail,
                             double elapsed, double animationSeconds,
                             std::span<const core::Vec3> vehicles);

    /**
     * @brief Ajoute les ampoules d'une guirlande de décor et la lueur colorée qu'elle répand.
     * @param piece Définition du décor ; rien n'est fait sans ampoules.
     * @param rail Instance posée.
     * @param animationSeconds Temps réel cumulé des animations, pour les effets.
     * @return Aucun (void).
     */
    void appendGarland(const railway::CatalogPiece &piece, const railway::PlacedRail &rail,
                       double animationSeconds);

    /**
     * @brief Fait avancer l'heure du monde (P8.B1) quand l'ambiance suit le cycle jour/nuit ;
     *        une heure figée garde l'horloge arrêtée. Les saisons (N4.3) avancent avec les
     *        journées écoulées, ou rejoignent la saison figée par le joueur.
     * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
     * @param current Réglages du joueur.
     * @return Aucun (void).
     */
    void advanceDayClock(double elapsed, const settings::Settings &current);

    /**
     * @brief Prépare les voitures à dessiner : modèle, couleur, pose, feux stop et clignotants
     *        de l'image.
     * @param animationSeconds Temps réel cumulé des animations, pour le clignotement.
     * @return Aucun (void).
     */
    void updateCarViews(double animationSeconds);

    /**
     * @brief Imprime les roues des voitures dans la neige tenue (P8.B4) : deux sillons par
     *        voiture, reliés depuis l'image précédente ; la neige qui tombe les rebouche, la fonte
     *        les efface. Les lignes modifiées partent au GPU dix fois par seconde au plus.
     * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
     * @return Aucun (void).
     */
    void updateSnowTracks(double elapsed);

    /**
     * @brief Ajoute les particules des déraillements aux bouffées et aux ampoules de l'image.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void appendCrashViews();

    /**
     * @brief Prépare la vue de chaque arbre posé : variante et variété tirées de sa graine
     *        (N4.2), aspect de la saison, neige de la météo, balancement dans le vent, feuilles
     *        et pétales qui tombent (N4.4).
     * @param editor Circuit courant.
     * @param animationSeconds Temps réel cumulé des animations, en secondes.
     * @return Aucun (void).
     */
    void updateTrees(const editor::EditorController &editor, double animationSeconds);

    /**
     * @brief Fait vivre la fumée et la vapeur de la locomotive à vapeur (N2.4) et prépare leurs
     *        vues : bouffées au rythme des roues, poussées par le vent de la météo.
     * Chaque locomotive à vapeur a son échappement, retrouvé par son identifiant ; celui d'une
     * locomotive disparue laisse vivre ses bouffées puis est oublié.
     * @param elapsed Durée d'animation écoulée depuis l'image précédente, en secondes.
     * @param steam Locomotives à vapeur à cette image.
     * @return Aucun (void).
     */
    void updateExhaust(double elapsed, std::span<const SteamSource> steam);

    /**
     * @brief Donne l'ambiance de l'image : celle de l'heure du monde dans le cycle jour/nuit,
     *        sinon celle de l'heure figée choisie, assombrie par la météo.
     * @param current Réglages du joueur.
     * @return Ambiance transmise au renderer.
     */
    [[nodiscard]] rendering::Ambience frameAmbience(const settings::Settings &current) const;

    /** @brief Écart latéral des roues au milieu de la voiture, en unités. */
    static constexpr double kWheelSide{0.31};
    /** @brief Demi-largeur d'un sillon de roue dans la neige, en unités. */
    static constexpr double kWheelTrack{0.06};

    /**
     * @brief Temps du monde vivant, avancé par pas fixes avec la simulation : cycle des feux
     *        tricolores, perçu de la même façon par les voitures et par leur dessin.
     */
    double worldSeconds_{};
    /** @brief Heure du monde du cycle jour/nuit (P8.B1), en heures dans [0, 24). */
    double dayHours_{rendering::kDayStartHours};
    /** @brief Météo du monde (P8.B4). */
    world::WeatherController weather_;
    /** @brief Saisons du monde (N4.3), conservées d'un circuit à l'autre comme l'heure. */
    world::SeasonClock seasons_;
    /** @brief Circulation des voitures sur les routes (P8.A3). */
    simulation::Traffic traffic_;
    /** @brief Effet de la guirlande de chaque décor, par identifiant ; absent = automatique. */
    std::map<std::uint64_t, world::GarlandMode> garlands_;
    /** @brief Fermeture des barrières de chaque passage à niveau, de 0 (levée) à 1 (baissée). */
    std::map<std::uint64_t, double> barrierClosure_;
    /** @brief Temps d'animation de la dernière mise à jour des barrières, en secondes. */
    double barrierClock_{};
    /** @brief Ampoules des guirlandes et lampes des feux de l'image, transmises au renderer. */
    std::vector<rendering::BulbView> bulbViews_;
    /** @brief Lisses des passages à niveau de l'image, transmises au renderer. */
    std::vector<rendering::BarrierView> barrierViews_;
    /** @brief Lanternes, lueurs des guirlandes et des feux de l'image (P8.B2). */
    std::vector<rendering::NightLight> lampViews_;
    /** @brief Positions des éléments du train de l'image, liste réutilisée (N1.1). */
    std::vector<core::Vec3> vehiclePositions_;
    /** @brief Voitures de l'image, transmises au renderer. */
    std::vector<rendering::CarDraw> carViews_;
    /** @brief Arbres à dessiner (N4.2), un par arbre posé, dans l'ordre des pièces. */
    std::vector<rendering::TreeView> treeViews_;
    /** @brief Feuilles et pétales qui tombent (N4.4), liste de travail réutilisée. */
    std::vector<world::FallingLeaf> fallingLeaves_;
    /** @brief Feuilles et pétales à dessiner (N4.4), transmis au renderer. */
    std::vector<rendering::LeafView> leafViews_;
    /** @brief Arbre de l'aperçu de pose (N4.5), absent si la pièce en main n'est pas un arbre. */
    std::optional<rendering::TreeView> previewTree_;
    /** @brief Traces des roues dans la neige. */
    rendering::SnowTrackMap snowTracks_{core::FlatBoard::kHalfExtent};
    /** @brief Roues arrière de chaque voiture à l'image précédente (x, z gauche puis droite). */
    std::vector<std::optional<std::array<double, 4>>> wheelTrail_;
    /** @brief Temps écoulé depuis le dernier envoi des traces au GPU, en secondes. */
    double trackUploadClock_{};
    /** @brief Lignes des traces à envoyer au GPU pour cette image. */
    rendering::SnowTrackRows snowTrackRows_{};
    /**
     * @brief Échappements des locomotives à vapeur (bouffées et jets des purgeurs, N2.4), par
     *        identifiant de véhicule, dans l'ordre de leur première apparition.
     */
    std::vector<std::pair<core::InstanceId, simulation::SteamExhaust>> exhausts_;
    /** @brief Bouffées de la vapeur à dessiner, réutilisées d'une image à l'autre. */
    std::vector<rendering::SmokeView> smokeViews_;
    /** @brief Effets des déraillements (N3.6). */
    simulation::CrashEffects crash_;
};

} // namespace tinytracks::app
