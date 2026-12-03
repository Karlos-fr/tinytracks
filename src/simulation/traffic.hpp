/**
 * @file traffic.hpp
 * @brief Déclare la circulation des voitures sur les routes (P8.A3) : graphe des trajets des
 *        pièces posées, conduite à droite avec distance de sécurité, feux, stop, cédez-le-passage,
 *        barrières des passages à niveau, demi-tours aux impasses, trafic automatique et voitures
 *        ajoutées ou retirées à la main. Sans dépendance au rendu, hasard initialisé.
 */
#pragma once

#include "core/identifiers.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** @brief Simulation à pas fixes du train et de la circulation, indépendante du rendu. */
namespace tinytracks::simulation {

/** @brief Modèle de voiture jouet : ses deux ressources et son encombrement. */
struct CarModel {
    /** @brief Identifiant de la carrosserie, teintée de la couleur de la voiture. */
    std::string_view body;
    /** @brief Identifiant des détails non teintés (vitres, roues, phares). */
    std::string_view trim;
    /** @brief Longueur hors tout, en unités. */
    double length{};
    /** @brief Poids du modèle dans le tirage du trafic automatique. */
    unsigned weight{};
};

/** @brief Modèles de art/prototypes/cars/generate.py : citadine, break, camionnette, bus. */
inline constexpr std::array<CarModel, 4> kCarModels{{{"car_city_body", "car_city_trim", 1.36, 4},
                                                     {"car_wagon_body", "car_wagon_trim", 1.66, 3},
                                                     {"car_van_body", "car_van_trim", 1.76, 2},
                                                     {"car_bus_body", "car_bus_trim", 2.56, 1}}};

/** @brief Couleurs jouets des carrosseries (rouge, bleu, jaune, vert, orange, blanc, violet). */
inline constexpr std::array<std::array<std::uint8_t, 3>, 7> kCarColors{{{214, 48, 49},
                                                                        {41, 98, 196},
                                                                        {242, 196, 41},
                                                                        {58, 158, 82},
                                                                        {238, 128, 36},
                                                                        {236, 236, 230},
                                                                        {132, 76, 170}}};

/** @brief Vitesse de croisière des voitures en ligne droite, en unités par seconde. */
inline constexpr double kCarCruiseSpeed{4.8};
/**
 * @brief Accélération latérale admise dans un virage, en unités par seconde carrée : la vitesse
 *        d'un trajet de rayon R est bornée à racine(kCarLateralAcceleration × R).
 */
inline constexpr double kCarLateralAcceleration{1.8};
/** @brief Décélération confortable avant un virage plus lent, en unités par seconde carrée. */
inline constexpr double kCarComfortBraking{2.2};
/** @brief Longueur sur laquelle la courbure d'un trajet est mesurée, en unités. */
inline constexpr double kCurvatureWindow{0.8};
/** @brief Écart du tempérament des conducteurs autour de 1 (±12 %). */
inline constexpr double kCarTemperamentSpread{0.12};
/** @brief Facteur de vitesse du bus, plus lourd et plus posé. */
inline constexpr double kBusSpeedFactor{0.85};
/**
 * @brief Donne la prudence des voitures par mauvais temps (P8.B4) : elles roulent moins vite
 *        sous la pluie et encore moins sous la neige.
 * @param rain Intensité de la pluie, de 0 à 1.
 * @param snow Intensité de la neige, de 0 à 1.
 * @return Facteur appliqué à la vitesse naturelle de chaque trajet (speedLimit × tempérament
 *         du conducteur), de 0,5 à 1 (1 par beau temps).
 */
[[nodiscard]] double weatherCaution(double rain, double snow) noexcept;

/** @brief Accélération des voitures, en unités par seconde carrée. */
inline constexpr double kCarAcceleration{2.2};
/** @brief Décélération maximale des voitures, en unités par seconde carrée. */
inline constexpr double kCarBraking{7.0};
/** @brief Écart pare-chocs contre pare-chocs gardé à l'arrêt, en unités. */
inline constexpr double kCarStandstillGap{0.45};
/** @brief Distance à laquelle une voiture regarde devant elle, en unités. */
inline constexpr double kCarLookahead{5.0};
/**
 * @brief Distance à laquelle une voiture cherche une voiture arrêtée devant elle avant d'entrer
 *        dans un passage à niveau ou un carrefour à feux, en unités.
 */
inline constexpr double kCarKeepClearLookahead{14.0};
/** @brief Vitesse en deçà de laquelle une voiture compte comme arrêtée, en unités par seconde. */
inline constexpr double kCarSlowSpeed{0.5};
/** @brief Écart latéral au-delà duquel une voiture n'est plus « devant », en unités. */
inline constexpr double kCarLateralClearance{0.8};
/** @brief Durée de l'arrêt complet au stop, en secondes. */
inline constexpr double kStopSignSeconds{1.0};
/** @brief Distance en deçà de laquelle deux trajets d'un croisement se gênent, en unités. */
inline constexpr double kLaneConflictDistance{1.1};
/** @brief Longueur de trajets par voiture du trafic automatique, en unités. */
inline constexpr double kLaneLengthPerCar{22.0};
/** @brief Nombre maximal de voitures. */
inline constexpr std::size_t kMaxCars{32};
/** @brief Rayon de recherche d'une voiture ou d'un trajet sous le pointeur, en unités. */
inline constexpr double kCarPickRadius{1.2};
/** @brief Distance libre exigée autour d'une voiture ajoutée, en unités. */
inline constexpr double kCarSpawnClearance{2.0};
/** @brief Hauteur du dessus de la chaussée, où roulent les voitures, en unités. */
inline constexpr double kRoadSurface{0.06};
/** @brief Index réservé à un demi-tour, hors des trajets du catalogue. */
inline constexpr std::size_t kUTurnLane{std::numeric_limits<std::size_t>::max()};
/** @brief Absence de trajet suivant. */
inline constexpr std::size_t kNoLane{std::numeric_limits<std::size_t>::max()};

/** @brief Voiture en circulation. */
struct TrafficCar {
    /** @brief Identifiant stable de la voiture. */
    std::uint64_t id{};
    /** @brief Rang du modèle dans kCarModels. */
    std::size_t model{};
    /** @brief Rang de la couleur dans kCarColors. */
    std::size_t color{};
    /** @brief Trajet parcouru, index dans Traffic::lanes. */
    std::size_t lane{};
    /** @brief Distance parcourue sur le trajet, du départ au centre de la voiture, en unités. */
    double distance{};
    /** @brief Vitesse, en unités par seconde. */
    double speed{};
    /** @brief Trajet choisi après celui-ci, ou kNoLane. */
    std::size_t next{kNoLane};
    /** @brief Temps passé à l'arrêt devant un stop, en secondes. */
    double waited{};
    /** @brief Vrai si l'arrêt du prochain stop est fait. */
    bool stopDone{};
    /** @brief Vrai pour une voiture ajoutée à la main (non comptée dans le trafic automatique). */
    bool manual{};
    /** @brief Vrai si la voiture freine ou attend à l'arrêt (feux stop, P8.B2). */
    bool braking{};
};

/** @brief Voiture à dessiner, positionnée et colorée pour l'image. */
struct CarView {
    /** @brief Rang du modèle dans kCarModels. */
    std::size_t model{};
    /** @brief Abscisse monde du centre de la voiture. */
    double x{};
    /** @brief Hauteur monde des roues. */
    double y{};
    /** @brief Ordonnée monde (Z) du centre de la voiture. */
    double z{};
    /** @brief Cap en radians, horaire vu de dessus depuis -Z. */
    double yaw{};
    /** @brief Couleur de la carrosserie (rouge, vert, bleu). */
    std::array<std::uint8_t, 3> color{};
    /** @brief Vrai si la voiture freine ou attend à l'arrêt (feux stop). */
    bool braking{};
    /** @brief Clignotant : -1 à gauche, +1 à droite, 0 éteint. */
    int indicator{};
};

/** @brief Trajet d'une pièce posée, dans le monde. */
struct TrafficLane {
    /** @brief Pièce qui porte le trajet. */
    core::InstanceId piece;
    /** @brief Rang du trajet dans le catalogue, ou kUTurnLane pour un demi-tour d'impasse. */
    std::size_t source{};
    /** @brief Port de sortie (ou port de l'impasse pour un demi-tour). */
    std::string port;
    /** @brief Points monde (X, Z). */
    std::vector<railway::RailPoint> points;
    /** @brief Distance cumulée à chaque point, en unités. */
    std::vector<double> cumulative;
    /** @brief Hauteur monde de la chaussée. */
    double height{};
    /** @brief Ligne d'arrêt depuis le départ, ou valeur négative. */
    double gate{-1.0};
    /** @brief Règle de la ligne d'arrêt. */
    railway::LaneControl control{railway::LaneControl::None};
    /** @brief Axe du feu tricolore. */
    unsigned axis{};
    /** @brief Trajets de la même pièce qui croisent ou rejoignent celui-ci après leur ligne. */
    std::vector<std::size_t> conflicts;
    /** @brief Trajets qui peuvent suivre celui-ci. */
    std::vector<std::size_t> next;
    /**
     * @brief Sens du virage du trajet, de son départ à son arrivée : -1 à gauche, +1 à droite,
     *        0 tout droit (écart de cap de moins de 30 degrés).
     */
    int turn{};
    /**
     * @brief Vitesse naturelle du trajet, en unités par seconde : kCarCruiseSpeed en ligne
     *        droite, moins dans les virages selon leur rayon le plus serré.
     */
    double speedLimit{kCarCruiseSpeed};
};

/**
 * @brief Donne la vitesse naturelle d'une polyligne : bornée par son rayon le plus serré, mesuré
 *        sur kCurvatureWindow.
 * @param points Points (X, Z) du trajet.
 * @return Vitesse en unités par seconde, de 0,8 à kCarCruiseSpeed.
 */
[[nodiscard]] double laneSpeedLimit(std::span<const railway::RailPoint> points) noexcept;

/**
 * @brief Donne le tempérament d'un conducteur : facteur stable de sa vitesse, tiré de son
 *        identifiant, réduit pour le bus.
 * @param id Identifiant stable de la voiture.
 * @param model Rang du modèle dans kCarModels.
 * @return Facteur de 0,88 à 1,12, multiplié par kBusSpeedFactor pour le bus.
 */
[[nodiscard]] double driverTemperament(std::uint64_t id, std::size_t model) noexcept;

/** @brief Distance avant la ligne d'un croisement où le clignotant s'allume, en unités. */
inline constexpr double kIndicatorLeadDistance{5.0};

/**
 * @brief Donne le sens du virage d'une polyligne, d'après ses directions de départ et
 *        d'arrivée.
 * @param points Points (X, Z) du trajet, au moins deux.
 * @return -1 à gauche, +1 à droite, 0 tout droit ou trajet trop court.
 */
[[nodiscard]] int laneTurn(std::span<const railway::RailPoint> points) noexcept;

/**
 * @brief Circulation des voitures : graphe des trajets reconstruit avec le circuit, voitures et
 *        règles de conduite.
 */
class Traffic {
public:
    /**
     * @brief Reconstruit le graphe des trajets si les routes du circuit ont changé ; les voitures
     *        dont la pièce existe encore gardent leur place.
     * @param catalog Catalogue validé.
     * @param rails Pièces posées.
     * @return Vrai si le graphe a été reconstruit.
     */
    bool sync(const railway::RailCatalog &catalog, std::span<const railway::PlacedRail> rails);

    /**
     * @brief Complète le trafic automatique : une voiture par kLaneLengthPerCar de trajets, au plus
     *        kMaxCars, moins les voitures automatiques retirées à la main ; posées hors des
     *        croisements, loin des autres.
     * @param none Aucun paramètre.
     * @return Nombre de voitures ajoutées.
     */
    std::size_t populate();

    /**
     * @brief Ajoute une voiture sur le trajet le plus proche d'un point du sol.
     * @param x Abscisse monde du point visé.
     * @param z Ordonnée monde (Z) du point visé.
     * @return Vrai si une voiture a été ajoutée (trajet à moins de kCarPickRadius, place libre).
     */
    bool addCarAt(double x, double z);

    /**
     * @brief Retire la voiture la plus proche d'un point du sol.
     * @param x Abscisse monde du point visé.
     * @param z Ordonnée monde (Z) du point visé.
     * @return Vrai si une voiture à moins de kCarPickRadius a été retirée.
     */
    bool removeCarAt(double x, double z);

    /**
     * @brief Fait avancer les voitures.
     * @param seconds Durée écoulée, en secondes ; découpée en pas d'au plus 1/30 s.
     * @param lightSeconds Temps du cycle des feux tricolores, en secondes.
     * @param closedCrossings Passages à niveau dont les barrières ne sont pas levées.
     * @return Aucun (void).
     */
    void step(double seconds, double lightSeconds,
              std::span<const core::InstanceId> closedCrossings);

    /**
     * @brief Fixe la prudence des conducteurs (P8.B4).
     * @param factor Facteur de la vitesse naturelle des trajets (speedLimit × tempérament),
     *        borné à [0,5, 1] ; non fini : 1.
     * @return Aucun (void).
     */
    void setCaution(double factor) noexcept;

    /**
     * @brief Positionne les voitures pour l'image.
     * @param none Aucun paramètre.
     * @return Une vue par voiture.
     */
    [[nodiscard]] std::vector<CarView> views() const;

    /**
     * @brief Donne les voitures en circulation.
     * @param none Aucun paramètre.
     * @return Voitures, dans l'ordre d'ajout.
     */
    [[nodiscard]] const std::vector<TrafficCar> &cars() const noexcept {
        return cars_;
    }

    /**
     * @brief Donne les trajets du graphe.
     * @param none Aucun paramètre.
     * @return Trajets monde ; les demi-tours suivent ceux du catalogue.
     */
    [[nodiscard]] const std::vector<TrafficLane> &lanes() const noexcept {
        return lanes_;
    }

    /**
     * @brief Donne le clignotant d'une voiture : le sens du virage du croisement qu'elle
     *        traverse, ou de celui où elle va s'engager à moins de kIndicatorLeadDistance.
     * @param car Voiture.
     * @return -1 à gauche, +1 à droite, 0 éteint.
     */
    [[nodiscard]] int indicatorOf(const TrafficCar &car) const;

    /**
     * @brief Positionne un point d'un trajet.
     * @param lane Index du trajet.
     * @param distance Distance depuis le départ, bornée au trajet.
     * @return Point monde (X, Z).
     */
    [[nodiscard]] railway::RailPoint pointAt(std::size_t lane, double distance) const;

    /**
     * @brief Retire toutes les voitures et oublie les retraits du trafic automatique.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear();

private:
    /** @brief Signature d'une pièce routière posée, pour détecter un changement du circuit. */
    struct PieceKey {
        /** @brief Valeur de l'identifiant d'instance (core::InstanceId). */
        std::uint64_t id{};
        /** @brief Identifiant catalogue de la pièce, par exemple « road.straight ». */
        std::string type;
        /** @brief Abscisse du pivot en millionièmes d'unité (RailPose::x). */
        std::int64_t x{};
        /** @brief Ordonnée Z du pivot en millionièmes d'unité (RailPose::z). */
        std::int64_t z{};
        /** @brief Altitude du pivot en plaques (RailPose::altitude). */
        railway::Plates altitude{};
        /** @brief Cap en pas de 11,25 degrés, de 0 à 31 (RailPose::heading). */
        unsigned heading{};

        /**
         * @brief Compare deux signatures champ par champ.
         * @param other Autre signature.
         * @return Vrai si elles sont identiques.
         */
        bool operator==(const PieceKey &other) const = default;
    };

    /**
     * @brief Reconstruit le graphe des trajets et replace les voitures.
     * @param catalog Catalogue validé.
     * @param rails Pièces posées.
     * @return Aucun (void).
     */
    void rebuild(const railway::RailCatalog &catalog, std::span<const railway::PlacedRail> rails);

    /**
     * @brief Tire le trajet suivant d'une voiture, en évitant un demi-tour s'il y a le choix.
     * @param lane Trajet qu'elle termine.
     * @return Trajet suivant, ou kNoLane.
     */
    std::size_t chooseNext(std::size_t lane);

    /**
     * @brief Donne la direction de marche sur un trajet, lissée sur une demi-unité.
     * @param lane Index du trajet.
     * @param distance Distance depuis le départ.
     * @return Vecteur unitaire (X, Z).
     */
    [[nodiscard]] railway::RailPoint directionAt(std::size_t lane, double distance) const;

    /**
     * @brief Calcule la vitesse visée par une voiture pour ce pas.
     * @param index Rang de la voiture.
     * @param lightSeconds Temps du cycle des feux.
     * @param closedCrossings Passages à niveau fermés.
     * @param positions Centres monde des voitures au début du pas.
     * @param directions Directions des voitures au début du pas.
     * @param dt Durée du pas, en secondes.
     * @return Vitesse visée, en unités par seconde.
     */
    double targetSpeed(std::size_t index, double lightSeconds,
                       std::span<const core::InstanceId> closedCrossings,
                       std::span<const railway::RailPoint> positions,
                       std::span<const railway::RailPoint> directions, double dt);

    /**
     * @brief Indique si une voiture est engagée dans un croisement par un trajet donné (avant
     *        franchi la ligne d'arrêt de ce trajet).
     * @param car Voiture.
     * @param lane Trajet.
     * @return Vrai si la voiture est sur ce trajet, l'avant au-delà de sa ligne.
     */
    [[nodiscard]] bool inside(const TrafficCar &car, std::size_t lane) const;

    /**
     * @brief Tire un entier pseudo-aléatoire (xorshift64, graine fixe).
     * @param none Aucun paramètre.
     * @return Entier de 64 bits.
     */
    std::uint64_t random();

    /**
     * @brief Tire un modèle selon les poids de kCarModels.
     * @param none Aucun paramètre.
     * @return Rang du modèle.
     */
    std::size_t randomModel();

    /**
     * @brief Trajets monde des pièces posées et demi-tours des impasses ; TrafficCar::lane et
     *        TrafficLane::next sont des index dans ce tableau, reconstruit avec le circuit.
     */
    std::vector<TrafficLane> lanes_;
    /** @brief Voitures en circulation, dans l'ordre d'ajout (au plus kMaxCars). */
    std::vector<TrafficCar> cars_;
    /** @brief Signature des pièces routières du dernier graphe. */
    std::vector<PieceKey> signature_;
    /**
     * @brief Matrice symétrique des conflits entre trajets, par identifiant de type de pièce,
     *        calculée une fois par type.
     */
    std::map<std::string, std::vector<std::vector<bool>>, std::less<>> conflictCache_;
    /** @brief Longueur des trajets du catalogue (demi-tours exclus), en unités. */
    double laneLength_{};
    /** @brief Voitures automatiques retirées à la main, à ne pas remplacer. */
    std::size_t autoRemoved_{};
    /** @brief Prochain identifiant de voiture. */
    std::uint64_t nextId_{1};
    /** @brief Modèle de la prochaine voiture ajoutée à la main. */
    std::size_t manualModel_{};
    /** @brief État du générateur pseudo-aléatoire. */
    std::uint64_t seed_{0x9E3779B97F4A7C15ULL};
    /** @brief Facteur météo de la vitesse naturelle des trajets, de 0,5 à 1 (1 par beau temps). */
    double caution_{1.0};
};

} // namespace tinytracks::simulation
