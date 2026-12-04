/**
 * @file renderer.hpp
 * @brief Frontière légère de rendu sans types ni handles Raylib.
 */
#pragma once

#include "core/vehicle_instance.hpp"
#include "railway/bridges.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/supports.hpp"
#include "rendering/camera.hpp"
#include "rendering/snow_tracks.hpp"
#include "rendering/toy_look.hpp"
#include "rendering/vehicle_lights.hpp"
#include "settings/settings.hpp"
#include "ui/camera_bar.hpp"
#include "ui/options_menu.hpp"
#include "ui/sky_clock.hpp"
#include "ui/speedometer.hpp"
#include "ui/toolbar.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Scène choisie par l'application sans exposer de détail Raylib. */
enum class SceneKind : std::uint8_t {
    /** @brief Plateau plat destiné à l'éditeur et au jeu. */
    Board,
    /** @brief Diorama historique conservé comme démonstration graphique. */
    Diorama,
};

/** @brief Port libre à signaler au sol par un disque miel pulsant. */
struct PortHint {
    /** @brief Abscisse du port, en unités du monde. */
    double x{};
    /** @brief Ordonnée Z du port, en unités du monde. */
    double z{};
    /** @brief Vrai pour le port sur lequel l'aperçu est aimanté (disque plus gros et lumineux). */
    bool magnet{};
    /** @brief Hauteur monde de l'altitude du port, en unités (zéro au sol). */
    double y{};
};

/** @brief Animation brève d'une pièce qui vient d'être posée : rebond d'échelle et anneau. */
struct PlacementPulse {
    /** @brief Instance posée qui rebondit. */
    core::InstanceId rail;
    /** @brief Échelle courante de la pièce, 1 au repos. */
    double scale{1.0};
    /** @brief Abscisse du centre de l'empreinte, centre de la mise à l'échelle. */
    double centerX{};
    /** @brief Ordonnée Z du centre de l'empreinte, centre de la mise à l'échelle. */
    double centerZ{};
    /** @brief Abscisse du centre de l'anneau du « clac » (port raccordé ou centre). */
    double ringX{};
    /** @brief Ordonnée Z du centre de l'anneau du « clac ». */
    double ringZ{};
    /** @brief Avancement de l'animation, de 0 (pose) à 1 (fin). */
    double progress{};
    /** @brief Vrai si cette pièce dessine l'anneau ; une seule pièce d'un groupe posé le fait. */
    bool ring{true};
    /** @brief Hauteur monde de l'anneau, à l'altitude de la pièce posée, en unités. */
    double ringY{};
};

/** @brief Pièce soulevée par un glissement, dessinée à une pose animée au lieu de la sienne. */
struct LiftedRail {
    /** @brief Instance soulevée (identifiant et type) ; sa pose n'est pas utilisée ici. */
    railway::PlacedRail rail;
    /** @brief Abscisse affichée du pivot, en unités du monde. */
    double x{};
    /** @brief Ordonnée Z affichée du pivot, en unités du monde. */
    double z{};
    /** @brief Cap affiché en radians, horaire depuis -Z, comme previewAngle. */
    double angle{};
};

/** @brief Bref clin d'œil miel d'une pièce qui vient d'être copiée. */
struct RailWink {
    /** @brief Instance copiée. */
    core::InstanceId rail;
    /** @brief Intensité courante du clin d'œil, de 0 (repos) à 1 (éclat maximal). */
    double amount{};
    /** @brief Abscisse du centre de l'empreinte, centre de la légère mise à l'échelle. */
    double centerX{};
    /** @brief Ordonnée Z du centre de l'empreinte. */
    double centerZ{};
};

/** @brief Petite secousse latérale d'une pièce qui refuse d'être soulevée. */
struct RailShake {
    /** @brief Instance secouée. */
    core::InstanceId rail;
    /** @brief Décalage X courant de la pièce, en unités du monde. */
    double offsetX{};
    /** @brief Décalage Z courant de la pièce, en unités du monde. */
    double offsetZ{};
    /** @brief Lueur rose terre du refus, de 0 (aucune) à 1, qui s'éteint avec la secousse. */
    double glow{};
};

/** @brief Aiguillage posé : pose de son mécanisme et repères de son levier. */
struct TurnoutView {
    /** @brief Instance d'aiguillage. */
    core::InstanceId rail;
    /**
     * @brief Pose affichée des lames, de la tringle et du levier : 0 voie directe, 1 voie
     *        déviée ; tremblement de refus compris, jamais au-delà des butées.
     */
    double blend{};
    /** @brief Abscisse du boîtier de manœuvre, en unités du monde. */
    double leverX{};
    /** @brief Ordonnée Z du boîtier de manœuvre, en unités du monde. */
    double leverZ{};
    /** @brief Mise en évidence miel du levier survolé, de 0 à 1. */
    double hover{};
    /** @brief Lueur rose terre d'une bascule refusée, de 0 à 1. */
    double refusal{};
    /** @brief Hauteur monde de l'altitude de l'aiguillage, base du boîtier, en unités. */
    double leverY{};
    /**
     * @brief Poids de la troisième pose (position droite d'un aiguillage triple), de 0 à 1 ;
     *        toujours 0 pour un aiguillage à deux positions. blend + right reste dans [0, 1].
     */
    double right{};
    /**
     * @brief Poids de la quatrième pose (position diverging_far d'une pièce en réseau, N6), de
     *        0 à 1 ; toujours 0 sans cette position. blend + right + fourth reste dans [0, 1].
     */
    double fourth{};
};

/** @brief Rayon d'une ampoule de guirlande, en unités du monde. */
inline constexpr float kBulbRadius{0.045F};
/** @brief Rayon d'une lampe de feu tricolore, en unités du monde. */
inline constexpr float kTrafficLampRadius{0.06F};
/** @brief Rayon d'un feu clignotant de passage à niveau, en unités du monde. */
inline constexpr float kWarningLampRadius{0.055F};

/** @brief Lisse de barrière d'un passage à niveau (P8.A2), positionnée pour l'image. */
struct BarrierView {
    /** @brief Abscisse monde de l'axe de rotation. */
    float x{};
    /** @brief Hauteur monde de l'axe de rotation. */
    float y{};
    /** @brief Ordonnée au sol de l'axe de rotation. */
    float z{};
    /** @brief Rotation autour de Y de la lisse baissée, en degrés, depuis -Z (sens de raylib). */
    float yawDegrees{};
    /** @brief Angle de levée au-dessus de l'horizontale, en degrés (0 = baissée). */
    float raiseDegrees{};
    /** @brief Longueur de la lisse, en unités. */
    float length{};
};

/**
 * @brief Ampoule de guirlande d'un décor (P8.A1), lampe de feu tricolore ou feu clignotant de
 *        passage à niveau (P8.A2), déjà positionnée et colorée pour l'image.
 */
struct BulbView {
    /** @brief Abscisse monde du centre de l'ampoule. */
    float x{};
    /** @brief Hauteur monde du centre de l'ampoule. */
    float y{};
    /** @brief Ordonnée au sol du centre de l'ampoule. */
    float z{};
    /** @brief Composante rouge de la lumière, de 0 à 255. */
    std::uint8_t red{};
    /** @brief Composante verte de la lumière, de 0 à 255. */
    std::uint8_t green{};
    /** @brief Composante bleue de la lumière, de 0 à 255. */
    std::uint8_t blue{};
    /** @brief Éclat du halo, de 0 (ampoule éteinte) à 1 (pleine lumière). */
    float glow{};
    /** @brief Rayon de l'ampoule en unités du monde ; le halo est proportionnel. */
    float radius{kBulbRadius};
};

/** @brief Bouffée de fumée ou de vapeur de la locomotive à vapeur à dessiner (N2.4). */
struct SmokeView {
    /** @brief Abscisse monde du centre de la bouffée. */
    float x{};
    /** @brief Hauteur monde du centre de la bouffée. */
    float y{};
    /** @brief Ordonnée monde du centre de la bouffée. */
    float z{};
    /** @brief Rayon apparent, en unités du monde. */
    float radius{};
    /** @brief Opacité de 0 à 1. */
    float opacity{};
    /** @brief Vrai pour un jet de vapeur blanche des purgeurs, faux pour la fumée. */
    bool steam{};
    /** @brief Vrai pour un nuage de poussière beige soulevé par un déraillement (N3.6). */
    bool dust{};
};

/**
 * @brief Arbre posé à dessiner (N4.2) : variante partagée et paramètres propres à l'instance,
 *        compatibles avec le dessin instancié (une variante = un modèle par partie).
 */
struct TreeView {
    /** @brief Index de la pièce de l'arbre dans RenderFrame::rails. */
    std::size_t rail{};
    /** @brief Essence, valeur de world::TreeSpecies. */
    std::uint8_t species{};
    /** @brief Variante de forme, de 0 à world::kTreeVariantCount - 1. */
    std::uint8_t variant{};
    /** @brief Rotation propre autour de la verticale, en radians, ajoutée au cap de la pose. */
    float yaw{};
    /** @brief Inclinaison du tronc, en radians. */
    float tilt{};
    /** @brief Direction de l'inclinaison au sol, en radians (angle depuis +X vers +Z). */
    float tiltHeading{};
    /** @brief Facteur de hauteur. */
    float height{1.0F};
    /** @brief Facteur d'ampleur horizontale. */
    float spread{1.0F};
    /** @brief Teinte du feuillage, composantes de 0 à 255. */
    std::array<std::uint8_t, 3> leafColor{255, 255, 255};
    /** @brief Part du feuillage, de 0 (tombé) à 1 (plein) : échelle autour du houppier. */
    float leaves{1.0F};
    /** @brief Part des fleurs, de 0 à 1. */
    float blossom{};
    /** @brief Part des fruits, de 0 à 1. */
    float fruit{};
    /** @brief Neige posée sur l'arbre, de 0 à 1. */
    float snow{};
    /** @brief Tapis de feuilles au pied, de 0 (absent) à 1 (plein). */
    float carpet{};
    /** @brief Teinte du tapis de feuilles, composantes de 0 à 255. */
    std::array<std::uint8_t, 3> carpetColor{255, 255, 255};
    /** @brief Balancement dans le vent vers +X, en radians (non projeté dans l'ombre). */
    float swayX{};
    /** @brief Balancement dans le vent vers +Z, en radians (non projeté dans l'ombre). */
    float swayZ{};
};

/** @brief Feuille ou pétale qui tombe d'un arbre (N4.4), dessiné en petit losange non éclairé. */
struct LeafView {
    /** @brief Abscisse monde du centre. */
    float x{};
    /** @brief Hauteur monde du centre. */
    float y{};
    /** @brief Ordonnée monde (Z) du centre. */
    float z{};
    /** @brief Composante rouge, de 0 à 255. */
    std::uint8_t red{};
    /** @brief Composante verte, de 0 à 255. */
    std::uint8_t green{};
    /** @brief Composante bleue, de 0 à 255. */
    std::uint8_t blue{};
    /** @brief Rotation autour de la verticale, en radians. */
    float spin{};
    /** @brief Demi-longueur du losange, en unités du monde. */
    float size{};
};

/** @brief Voiture jouet à dessiner (P8.A3) : carrosserie teintée et détails. */
struct CarDraw {
    /** @brief Identifiant de la carrosserie dans le cache. */
    std::string_view body;
    /** @brief Identifiant des détails non teintés dans le cache. */
    std::string_view trim;
    /** @brief Abscisse monde du centre. */
    float x{};
    /** @brief Hauteur monde des roues. */
    float y{};
    /** @brief Ordonnée monde (Z) du centre. */
    float z{};
    /** @brief Cap en radians, horaire vu de dessus depuis -Z. */
    float yaw{};
    /** @brief Teinte rouge de la carrosserie. */
    std::uint8_t red{255};
    /** @brief Teinte verte de la carrosserie. */
    std::uint8_t green{255};
    /** @brief Teinte bleue de la carrosserie. */
    std::uint8_t blue{255};
    /** @brief Longueur hors tout, pour placer les feux (P8.B2). */
    float length{};
    /** @brief Vrai pour un véhicule haut (bus) : feux plus hauts. */
    bool tall{};
    /** @brief Vrai si la voiture freine ou attend à l'arrêt : feux stop. */
    bool braking{};
    /** @brief Clignotant allumé à cette image : -1 à gauche, +1 à droite, 0 éteint. */
    int indicator{};
};

/** @brief Données en lecture seule nécessaires à une image du socle. */
struct RenderFrame {
    /** @brief Scène à présenter pour cette session. */
    SceneKind scene{SceneKind::Board};
    /** @brief Demi-côté du plateau carré en unités du monde. */
    double boardHalfExtent{};
    /** @brief Rails à dessiner, dans l'ordre métier de la liste simple. */
    std::span<const railway::PlacedRail> rails;
    /** @brief Aperçu de pose affiché sous le pointeur. */
    std::optional<railway::PlacedRail> preview;
    /** @brief Autorisation de la pose prévisualisée. */
    bool previewAllowed{};
    /** @brief Pièces sélectionnées, teintées de miel et légèrement pulsantes. */
    std::span<const core::InstanceId> selection;
    /** @brief Vue orthographique. */
    CameraView camera;
    /** @brief État animé de la barre d'outils et de son bouton rond. */
    ui::ToolbarView toolbar;
    /**
     * @brief Identifiants catalogue des pièces de la palette, pour choisir les vignettes des
     *        tuiles et des variantes du menu déroulant.
     */
    std::array<std::string_view, ui::kPaletteSize> pieceModels;
    /** @brief Étiquettes de rayon traduites des pièces groupées, vides pour les autres. */
    std::array<std::string_view, ui::kPaletteSize> pieceBadges;
    /** @brief Texte traduit de l'info-bulle désignée par toolbar.tooltipTarget. */
    std::string_view tooltip;
    /** @brief Colonne des boutons de caméra (N8), ou nullptr pour ne pas la dessiner. */
    const ui::CameraBarView *cameraBar{};
    /** @brief Texte traduit de l'info-bulle du bouton de caméra désigné par cameraBar. */
    std::string_view cameraTooltip;
    /**
     * @brief Point touché au dernier tap, sur la voie visée (à sa hauteur) ou au sol, sans
     *        modification du monde.
     */
    std::optional<core::Vec3> selectedGround;
    /**
     * @brief Nombre de pas fixes exécutés depuis le démarrage ; non dessiné, il sert aux tests
     *        et à l'inspection de la cadence de la simulation.
     */
    std::uint64_t simulationTicks{};
    /** @brief Matériel roulant à dessiner après les rails : tous les convois, convoi par convoi. */
    std::span<const core::VehicleInstance> rollingStock;
    /**
     * @brief Fantôme du véhicule en main ou du convoi soulevé (N3.1), translucide : sauge si la
     *        pose est possible, rose sinon ; vide sans fantôme.
     */
    std::span<const core::VehicleInstance> vehicleGhost;
    /** @brief Vrai si le fantôme serait posé. */
    bool vehicleGhostAllowed{};
    /** @brief Pièces du train actif, entourées d'un léger halo (N3.4) ; vide sans train actif. */
    std::span<const core::VehicleInstance> activeStock;
    /** @brief Pièces du véhicule sélectionné, teintées de miel ; vide sans sélection. */
    std::span<const core::VehicleInstance> selectedStock;
    /**
     * @brief Angle affiché de l'aperçu, en radians (0 vers -Z, sens horaire).
     *
     * Suit le cap de la pose par un ressort : l'aperçu pivote en douceur au lieu de sauter.
     */
    double previewAngle{};
    /** @brief Abscisse affichée du pivot de l'aperçu, animée lors d'une aimantation. */
    double previewX{};
    /** @brief Ordonnée Z affichée du pivot de l'aperçu, animée lors d'une aimantation. */
    double previewZ{};
    /** @brief Échelle affichée de l'aperçu : léger rebond quand il s'aimante, 1 au repos. */
    double previewScale{1.0};
    /** @brief Écart X entre le pivot et le centre de l'empreinte de l'aperçu, en unités. */
    double previewCenterOffsetX{};
    /** @brief Écart Z entre le pivot et le centre de l'empreinte de l'aperçu, en unités. */
    double previewCenterOffsetZ{};
    /** @brief Ports libres proches du pointeur à signaler pendant la pose. */
    std::span<const PortHint> portHints;
    /** @brief Pièces récemment posées et leur rebond en cours. */
    std::span<const PlacementPulse> placementPulses;
    /** @brief Temps réel écoulé depuis le démarrage, en secondes, pour les pulsations. */
    double animationSeconds{};
    /**
     * @brief Pièces soulevées (glissement ou retour à l'origine) ; elles ne sont pas dessinées
     *        à leur pose de la liste mais à leur pose animée, au-dessus de leur ombre.
     */
    std::span<const LiftedRail> liftedRails;
    /** @brief Hauteur de soulèvement du groupe, en unités du monde. */
    double liftHeight{};
    /** @brief Échelle du groupe soulevé autour de son centre, 1 au repos. */
    double liftScale{1.0};
    /** @brief Abscisse du centre du groupe soulevé, centre de sa mise à l'échelle. */
    double liftCenterX{};
    /** @brief Ordonnée Z du centre du groupe soulevé. */
    double liftCenterZ{};
    /** @brief Vrai si le groupe serait posé au relâchement (teinte miel), faux sinon (rose). */
    bool liftAllowed{true};
    /**
     * @brief Vrai si le groupe en main est un fantôme de collage : il est translucide, sauge
     *        s'il est posable, et ses identifiants provisoires ne masquent aucune pièce posée.
     */
    bool liftGhost{};
    /** @brief Pièces qui font un clin d'œil après une copie. */
    std::span<const RailWink> winks;
    /** @brief Pièces secouées par un refus de soulèvement. */
    std::span<const RailShake> shakes;
    /** @brief Rectangle de sélection en cours, en pixels logiques, ou absence. */
    std::optional<ui::Rect> selectionBox;
    /**
     * @brief Vue du menu Options, non propriétaire, ou nullptr s'il n'est pas visible ; valable
     *        pendant l'appel à draw.
     */
    const ui::OptionsMenuView *options{};
    /** @brief Textes traduits du menu, non propriétaires, non nuls si options ne l'est pas. */
    const ui::OptionsMenuText *optionsText{};
    /**
     * @brief Message bref traduit (échec de stockage, refus expliqué, effet de guirlande), ou
     *        vide.
     */
    std::string_view toast;
    /** @brief Opacité du message bref, de 0 à 1. */
    double toastAlpha{};
    /**
     * @brief Vue du compteur de vitesse, non propriétaire, ou nullptr s'il est rangé ; valable
     *        pendant l'appel à draw.
     */
    const ui::SpeedometerView *speedometer{};
    /** @brief Chiffre de vitesse mis en forme (km/h « jouet »), ou vide. */
    std::string_view speedText;
    /** @brief Unité traduite affichée sous le chiffre de vitesse. */
    std::string_view speedUnit;
    /** @brief Libellé traduit de la pastille de marche arrière. */
    std::string_view reverseLabel;
    /** @brief Nom traduit de la saison, affiché près de l'heure du monde (N4.3), ou vide. */
    std::string_view seasonLabel;
    /**
     * @brief Aiguillages posés et pose de leur mécanisme ; un aiguillage absent est dessiné en
     *        voie directe (aperçu, fantôme de collage, vignettes).
     */
    std::span<const TurnoutView> turnouts;
    /**
     * @brief Supports automatiques à dessiner, en coordonnées du monde (sans ceux du groupe
     *        soulevé, dont les ports ne portent plus rien tant qu'il est en main).
     */
    std::span<const railway::SupportSite> supports;
    /**
     * @brief Supports de l'aperçu de pose, dans le repère de sa pièce : point relatif au pivot
     *        avant rotation et cap relatif à celui de la pose ; ils suivent la pose animée.
     */
    std::span<const railway::SupportSite> previewSupports;
    /** @brief Style des ouvrages choisi par le joueur (préfixe des modèles de support). */
    settings::StructureStyle structureStyle{settings::StructureStyle::WoodBrass};
    /**
     * @brief Travées des rails pontés posés (P6.F), dessinées avec leur rail ; leur champ rail
     *        désigne l'index du rail dans rails.
     */
    std::span<const railway::BridgeDeck> bridgeDecks;
    /**
     * @brief Ports d'about à habiller d'une pile (et d'une extrémité en bois), sans ceux du groupe
     *        soulevé.
     */
    std::span<const railway::BridgeAbutment> bridgeAbutments;
    /**
     * @brief Travées du groupe en main, calculées sur ce seul groupe ; leur champ rail désigne
     *        l'index de la pièce dans liftedRails.
     */
    std::span<const railway::BridgeDeck> liftedDecks;
    /** @brief Rails que la commande pont ou viaduc changerait, surlignés pendant son survol. */
    std::span<const core::InstanceId> bridgeHints;
    /**
     * @brief Ampoules visibles à dessiner : guirlandes des décors posés (sans celles d'un décor en
     *        main), lampes des feux tricolores et feux clignotants des passages à niveau.
     */
    std::span<const BulbView> bulbs;
    /** @brief Lisses des barrières des passages à niveau posés. */
    std::span<const BarrierView> barriers;
    /** @brief Voitures en circulation sur les routes. */
    std::span<const CarDraw> cars;
    /** @brief Arbres posés (N4.2), chacun relié à sa pièce de rails par son index. */
    std::span<const TreeView> trees;
    /** @brief Feuilles d'automne et pétales de printemps qui tombent des arbres (N4.4). */
    std::span<const LeafView> fallingLeaves;
    /**
     * @brief Arbre de l'aperçu de pose (N4.5) : variante, variété et saison du prochain arbre ;
     *        nullptr si la pièce en main n'est pas un arbre. Son index de pièce est ignoré.
     */
    const TreeView *previewTree{};
    /**
     * @brief Ambiance de l'image (cycle jour/nuit, P8.B1) ; absente, le renderer garde celle de
     *        ses réglages.
     */
    std::optional<Ambience> ambience;
    /** @brief Horloge du ciel en bas à gauche (P8.B1), ou nullptr quand elle est cachée. */
    const ui::SkyClockView *skyClock{};
    /**
     * @brief Lumières de nuit posées (P8.B2) : lanternes des lampadaires et sources invisibles
     *        (glowSource) des guirlandes, feux tricolores et feux de passage à niveau, allumées
     *        selon la part de nuit.
     */
    std::span<const NightLight> lamps;
    /** @brief Vrai en mode contemplation (P8.B3) : l'interface est masquée. */
    bool contemplation{};
    /** @brief Opacité du voile du fondu entre deux plans de contemplation, de 0 à 1. */
    float veil{};
    /** @brief Intensité de la pluie qui tombe (P8.B4), de 0 à 1. */
    float rain{};
    /** @brief Intensité de la neige qui tombe (P8.B4), de 0 à 1. */
    float snow{};
    /** @brief Vent selon X qui pousse pluie et flocons, en unités par seconde. */
    float windX{};
    /** @brief Vent selon Z qui pousse pluie et flocons, en unités par seconde. */
    float windZ{};
    /**
     * @brief Bouffées de fumée et jets de vapeur de la locomotive à vapeur (N2.4), des plus
     *        anciennes aux plus récentes ; plus sombres la nuit au dessin.
     */
    std::span<const SmokeView> smoke;
    /** @brief Carte des traces de roues dans la neige, ou nullptr (P8.B4). */
    const SnowTrackMap *snowTracks{};
    /** @brief Lignes de la carte des traces à envoyer au GPU pour cette image. */
    SnowTrackRows snowTrackRows{};
    /** @brief Vrai si les traces doivent creuser la neige tenue (il en reste une). */
    bool snowTracksOn{};
};

/** @brief Interface minimale de dessin du socle, enrichie lors des phases de rendu. */
class IRenderer {
public:
    /**
     * @brief Libère le backend concret.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    virtual ~IRenderer() = default;

    /**
     * @brief Affiche une image sans modifier son état logique.
     * @param frame Données valides pendant l'appel.
     * @return Aucun (void).
     */
    virtual void draw(const RenderFrame &frame) = 0;

    /**
     * @brief Change les réglages de rendu (ambiance, qualité, flou de profondeur) choisis par le
     *        joueur.
     *
     * Par défaut, le backend ignore la demande (rendu sans ambiance, tests sans GPU).
     * @param settings Ambiance, niveau de qualité et flou de profondeur à appliquer.
     * @return Aucun (void).
     */
    virtual void applyRenderSettings(const RenderSettings &settings) {
        static_cast<void>(settings);
    }

    /**
     * @brief Consulte les réglages de rendu actifs, par exemple le défaut de la plateforme.
     * @param none Aucun paramètre.
     * @return Réglages actifs, ou absence si le backend n'en a pas.
     */
    [[nodiscard]] virtual std::optional<RenderSettings> activeRenderSettings() const {
        return std::nullopt;
    }
};

} // namespace tinytracks::rendering
