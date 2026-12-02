/**
 * @file renderer.hpp
 * @brief Frontière légère de rendu sans types ni handles Raylib.
 */
#pragma once

#include "core/vehicle_instance.hpp"
#include "railway/placed_rail_list.hpp"
#include "rendering/camera.hpp"
#include "ui/toolbar.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

/** @brief Contrat de présentation commun aux plateformes. */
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
    /** @brief Identifiants catalogue des cinq pièces, pour choisir les vignettes des tuiles. */
    std::array<std::string_view, ui::kPieceTileCount> pieceModels;
    /** @brief Texte traduit de l'info-bulle désignée par toolbar.tooltipTarget. */
    std::string_view tooltip;
    /** @brief Position sélectionnée au sol, sans modification du monde. */
    std::optional<core::Vec3> selectedGround;
    /** @brief Nombre de pas fixes exécutés depuis le démarrage. */
    std::uint64_t simulationTicks{};
    /** @brief Interpolation du pas courant. */
    double interpolation{};
    /** @brief Matériel roulant à dessiner après les rails, vide sans locomotive. */
    std::span<const core::VehicleInstance> rollingStock;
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
};

} // namespace tinytracks::rendering
