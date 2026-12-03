/**
 * @file edit_feedback.hpp
 * @brief Déclare les retours visuels de l'édition : aperçu animé, groupe en main, rebonds de
 *        pose, secousses de refus, clins d'œil de copie, leviers d'aiguillage et supports.
 */
#pragma once

#include "core/identifiers.hpp"
#include "editor/editor_controller.hpp"
#include "railway/bridges.hpp"
#include "railway/rail_pose.hpp"
#include "railway/supports.hpp"
#include "railway/turnout_board.hpp"
#include "rendering/camera.hpp"
#include "rendering/renderer.hpp"
#include "ui/tween.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Calcule le centre de l'empreinte d'une pièce posée selon le catalogue courant.
 * @param catalog Catalogue des pièces.
 * @param rail Instance ou aperçu dont le type figure dans le catalogue.
 * @return Centre X/Z en unités du monde ; le pivot si le type est inconnu.
 */
[[nodiscard]] railway::RailPoint railCenter(const railway::RailCatalog &catalog,
                                            const railway::PlacedRail &rail);

/**
 * @brief Calcule la hauteur de la voie d'une pièce posée à l'aplomb d'un point.
 * @param catalog Catalogue des pièces.
 * @param rail Instance dont le type figure dans le catalogue.
 * @param point Point X/Z en unités du monde.
 * @return Hauteur Y en unités du monde ; celle de l'altitude de la pose si le type est inconnu.
 */
[[nodiscard]] double railHeight(const railway::RailCatalog &catalog,
                                const railway::PlacedRail &rail, railway::RailPoint point);

/** @brief Secousse en cours d'une pièce qui refuse d'être soulevée. */
struct ShakeTimer {
    /** @brief Instance secouée. */
    core::InstanceId rail;
    /** @brief Temps écoulé depuis le début de la secousse, en secondes. */
    double elapsed{};
};

/** @brief Repères animés du levier d'un aiguillage : survol et refus. */
struct LeverCue {
    /** @brief Aiguillage concerné. */
    core::InstanceId rail;
    /** @brief Mise en évidence du survol, de 0 à 1, qui suit le pointeur en douceur. */
    double hover{};
    /** @brief Temps écoulé depuis le dernier refus, en secondes, ou absence sans refus. */
    std::optional<double> refusal;
    /**
     * @brief Vrai si le refus fait trembler le levier : seulement au repos, un mécanisme encore
     *        en mouvement n'est pas secoué en plus.
     */
    bool shake{};
};

/**
 * @brief Animations de l'édition, avancées au temps réel de l'image et transformées en vues
 *        pour le renderer ; elles ne modifient jamais le circuit.
 */
class EditFeedback {
public:
    /**
     * @brief Oublie toutes les animations attachées aux pièces du circuit en cours, avant un
     *        changement de circuit ou une nouvelle session.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Démarre le rebond et éventuellement l'anneau d'une pièce qui vient d'être posée.
     * @param editor Circuit courant, qui contient la pièce.
     * @param placed Instance posée ou déplacée.
     * @param ringPoint Centre de l'anneau (port raccordé) ; à défaut, le centre de la pièce.
     * @param showRing Vrai si cette pièce dessine l'anneau du « clac ».
     * @return Aucun (void).
     */
    void startPlacementPulse(const editor::EditorController &editor, core::InstanceId placed,
                             std::optional<railway::RailPoint> ringPoint, bool showRing);

    /**
     * @brief Démarre (ou relance) la petite secousse d'une pièce qui refuse une commande.
     * @param rail Instance à secouer.
     * @return Aucun (void).
     */
    void startShake(core::InstanceId rail);

    /**
     * @brief Secoue le fantôme du collage, dont la pose vient d'être refusée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void shakeGhost() noexcept;

    /**
     * @brief Démarre le clin d'œil des pièces qui viennent d'être copiées.
     * @param copied Pièces copiées.
     * @return Aucun (void).
     */
    void startWink(std::span<const core::InstanceId> copied);

    /**
     * @brief Prépare l'affichage du groupe qui vient d'être soulevé ou pris en main pour un
     *        collage.
     * @param editor Éditeur dont le groupe en main vient de commencer.
     * @param appearAt Position initiale affichée du point saisi ; à défaut, le point saisi
     *        lui-même (déplacement : le groupe part de sa place).
     * @param glide Vrai pour que le groupe rejoigne le pointeur en glissant (fantôme lancé depuis
     *        la barre, apparu au centre de la vue).
     * @return Aucun (void).
     */
    void startLift(const editor::EditorController &editor,
                   std::optional<railway::RailPoint> appearAt = std::nullopt, bool glide = false);

    /**
     * @brief Ramène en douceur le groupe affiché à sa place d'origine (glissement refusé ou
     *        annulé).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void returnLift() noexcept;

    /**
     * @brief Oublie l'affichage du groupe soulevé, posé à sa nouvelle place.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void dropLift() noexcept;

    /**
     * @brief Reprend un instant le fantôme au ras du sol après une copie posée : on voit le
     *        tampon se poser et se relever.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void stampGhost() noexcept;

    /**
     * @brief Donne le centre affiché du groupe en main.
     * @param none Aucun paramètre.
     * @return Centre X/Z en unités du monde, centre de sa mise à l'échelle.
     */
    [[nodiscard]] railway::RailPoint liftCenter() const noexcept;

    /**
     * @brief Expose les pièces en main à leurs poses animées.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'à la prochaine image, vide sans groupe en main.
     */
    [[nodiscard]] std::span<const rendering::LiftedRail> lifted() const noexcept;

    /**
     * @brief Donne le temps réel cumulé des animations.
     * @param none Aucun paramètre.
     * @return Temps en secondes, remis à zéro par reset.
     */
    [[nodiscard]] double animationSeconds() const noexcept;

    /**
     * @brief Désigne le levier survolé à cette image.
     * @param rail Aiguillage dont le levier est sous le pointeur, ou absence.
     * @return Aucun (void).
     */
    void hoverLever(std::optional<core::InstanceId> rail);

    /**
     * @brief Fait luire en rose terre le levier d'un aiguillage qui refuse de basculer.
     * @param rail Aiguillage concerné.
     * @param shake Vrai pour faire trembler le levier (mécanisme au repos).
     * @return Aucun (void).
     */
    void refuseLever(core::InstanceId rail, bool shake);

    /**
     * @brief Fait avancer toutes les animations de l'image, dans l'ordre : aperçu (angle,
     *        position, ports signalés), rebonds, secousses, groupe en main, clins d'œil et
     *        leviers.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param editor Circuit et état d'édition de l'image.
     * @param camera Caméra, dont l'axe horizontal de l'écran oriente les secousses.
     * @param turnouts Position des lames des aiguillages.
     * @return Aucun (void).
     */
    void update(double seconds, const editor::EditorController &editor,
                const rendering::CameraController &camera, const railway::TurnoutBoard &turnouts);

    /**
     * @brief Prépare les supports à dessiner : ceux du circuit sans le groupe soulevé, et ceux
     *        de l'aperçu de pose dans le repère de sa pièce.
     *
     * Un groupe déplacé ne porte plus ses raccords : les supports dont tous les ports lui
     * appartiennent sont masqués tant qu'il est en main (un support partagé avec une pièce
     * immobile reste). Les supports du groupe en main ne sont pas dessinés. L'aperçu reçoit un
     * support sous chacun de ses ports en hauteur, sauf là où un support ou une pile existe
     * déjà. Les travées, extrémités et piles des rails pontés soulevés sont masquées de même ;
     * le survol de la tuile Pont / viaduc surligne les rails que la commande changerait.
     * @param editor Circuit et aperçu de l'image.
     * @param bridgeHovered Vrai si la tuile Pont / viaduc, disponible, est survolée.
     * @return Aucun (void).
     */
    void updateSupportViews(const editor::EditorController &editor, bool bridgeHovered);

    /**
     * @brief Complète l'image avec les retours de l'édition : aperçu animé, ports, rebonds,
     *        groupe en main, clins d'œil, secousses, aiguillages, supports et ponts.
     * @param frame Image en préparation ; elle emprunte les vues de l'objet jusqu'à la
     *        prochaine image.
     * @param editor Circuit courant, dont les supports et ponts hors groupe en main.
     * @return Aucun (void).
     */
    void describe(rendering::RenderFrame &frame, const editor::EditorController &editor) const;

private:
    /**
     * @brief Fait suivre à l'angle affiché de l'aperçu le cap de sa pose, par un ressort.
     *
     * La cible est ramenée au tour le plus proche de l'angle affiché, pour que l'aperçu tourne
     * toujours par le plus court chemin ; un nouvel aperçu apparaît directement à son cap.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param editor État d'édition de l'image.
     * @return Aucun (void).
     */
    void updatePreviewAngle(double seconds, const editor::EditorController &editor);

    /**
     * @brief Anime la position et l'échelle de l'aperçu et prépare les ports à signaler.
     *
     * En pose libre, l'aperçu suit exactement le pointeur. Lorsqu'il s'aimante ou change de
     * variante, il glisse par ressort vers sa nouvelle pose avec un léger rebond d'échelle ;
     * le glissement s'arrête dès que le ressort est au repos.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param editor État d'édition de l'image.
     * @return Aucun (void).
     */
    void updatePreviewMotion(double seconds, const editor::EditorController &editor);

    /**
     * @brief Fait avancer les rebonds de pose et retire ceux qui sont terminés.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updatePlacementPulses(double seconds);

    /**
     * @brief Fait avancer les secousses : oscillation latérale amortie dans l'axe de l'écran.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param camera Caméra, dont l'axe horizontal de l'écran.
     * @return Aucun (void).
     */
    void updateShakes(double seconds, const rendering::CameraController &camera);

    /**
     * @brief Anime le groupe soulevé : suivi du pointeur, glissement à l'aimantation, rotation
     *        par ressort, soulèvement, puis retour en douceur à l'origine après un refus.
     *
     * Le groupe affiché est l'image rigide des poses d'origine par une rotation d'angle
     * liftAngle_ autour du point saisi, amené en (liftX_, liftZ_).
     * @param seconds Durée réelle de l'image, en secondes.
     * @param editor État d'édition de l'image.
     * @return Aucun (void).
     */
    void updateLiftMotion(double seconds, const editor::EditorController &editor);

    /**
     * @brief Fait avancer le clin d'œil de copie : deux éclats miel rapides puis repos.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param editor Circuit courant.
     * @return Aucun (void).
     */
    void updateWinks(double seconds, const editor::EditorController &editor);

    /**
     * @brief Fait avancer le survol et les refus des leviers, puis prépare la vue des aiguillages.
     * @param seconds Durée réelle de l'image, en secondes.
     * @param editor Circuit courant.
     * @param turnouts Position des lames des aiguillages.
     * @return Aucun (void).
     */
    void updateLeverCues(double seconds, const editor::EditorController &editor,
                         const railway::TurnoutBoard &turnouts);

    /**
     * @brief Retourne les repères du levier d'un aiguillage, créés au besoin.
     * @param rail Aiguillage concerné.
     * @return Référence valable jusqu'à la prochaine modification de leverCues_.
     */
    LeverCue &leverCue(core::InstanceId rail);

    /**
     * @brief Oublie l'affichage du groupe soulevé et la secousse du fantôme.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clearLift() noexcept;

    /** @brief Angle affiché de l'aperçu (radians) et sa vitesse, animés par ressort. */
    ui::SpringState previewAngle_{};
    /** @brief Vrai si previewAngle_ suit déjà un aperçu visible. */
    bool previewAngleValid_{};
    /** @brief Abscisse affichée du pivot de l'aperçu et sa vitesse, animées par ressort. */
    ui::SpringState previewX_{};
    /** @brief Ordonnée Z affichée du pivot de l'aperçu et sa vitesse, animées par ressort. */
    ui::SpringState previewZ_{};
    /** @brief Échelle affichée de l'aperçu, rebond lors d'une aimantation. */
    ui::SpringState previewScale_{1.0, 0.0};
    /** @brief Écart entre le pivot et le centre de l'empreinte de l'aperçu. */
    railway::RailPoint previewCenterOffset_{};
    /** @brief Vrai tant que l'aperçu glisse vers une pose aimantée. */
    bool previewGlide_{};
    /** @brief Vrai si un aperçu était visible à l'image précédente. */
    bool previewVisible_{};
    /** @brief Clé d'aimantation de l'image précédente (port et variante), vide en pose libre. */
    std::string previewMagnetKey_;
    /** @brief Ports libres signalés à l'image courante. */
    std::vector<rendering::PortHint> portHints_;
    /** @brief Rebonds des pièces récemment posées, du plus ancien au plus récent. */
    std::vector<rendering::PlacementPulse> pulses_;
    /** @brief Temps réel cumulé des animations, en secondes. */
    double animationSeconds_{};
    /** @brief Poses d'origine du groupe affiché soulevé, vide sans groupe. */
    std::vector<railway::PlacedRail> liftOrigin_;
    /** @brief Pièces soulevées à leurs poses animées, transmises au renderer. */
    std::vector<rendering::LiftedRail> lifted_;
    /** @brief Point saisi, centre de la rotation affichée du groupe. */
    railway::RailPoint liftAnchor_{};
    /** @brief Centre d'origine du groupe (moyenne des centres d'empreinte). */
    railway::RailPoint liftOriginCenter_{};
    /** @brief Centre affiché du groupe, centre de sa mise à l'échelle. */
    railway::RailPoint liftCenter_{};
    /** @brief Abscisse affichée du point saisi et sa vitesse. */
    ui::SpringState liftX_{};
    /** @brief Ordonnée Z affichée du point saisi et sa vitesse. */
    ui::SpringState liftZ_{};
    /** @brief Rotation affichée du groupe autour du point saisi (radians) et sa vitesse. */
    ui::SpringState liftAngle_{};
    /** @brief Hauteur affichée du groupe et sa vitesse. */
    ui::SpringState liftHeight_{};
    /** @brief Échelle affichée du groupe et sa vitesse. */
    ui::SpringState liftScale_{1.0, 0.0};
    /** @brief Vrai tant que le groupe revient en douceur à sa place d'origine. */
    bool liftReturning_{};
    /** @brief Vrai tant que le groupe glisse vers une pose aimantée ou d'origine. */
    bool liftGlide_{};
    /** @brief Clé d'aimantation du groupe à l'image précédente, vide en pose libre. */
    std::string liftSnapKey_;
    /** @brief Vrai si le groupe soulevé serait posé au relâchement. */
    bool liftAllowed_{true};
    /** @brief Vrai si le groupe affiché en main est le fantôme d'un collage. */
    bool liftGhost_{};
    /** @brief Travées du groupe en main, calculées sur ce seul groupe (index de liftOrigin_). */
    std::vector<railway::BridgeDeck> liftDecks_;
    /** @brief Secousses de refus en cours. */
    std::vector<ShakeTimer> shakeTimers_;
    /** @brief Décalages des pièces secouées à l'image courante. */
    std::vector<rendering::RailShake> shakes_;
    /** @brief Temps écoulé depuis le début de la secousse du fantôme refusé, ou absence. */
    std::optional<double> ghostShake_;
    /** @brief Décalage courant du fantôme secoué, en unités du monde. */
    railway::RailPoint ghostShakeOffset_{};
    /** @brief Temps écoulé depuis la dernière copie, ou absence sans clin d'œil en cours. */
    std::optional<double> winkTimer_;
    /** @brief Pièces copiées qui font le clin d'œil. */
    std::vector<core::InstanceId> winkRails_;
    /** @brief Clins d'œil de l'image courante, transmis au renderer. */
    std::vector<rendering::RailWink> winks_;
    /** @brief Aiguillage dont le levier est survolé à cette image, ou absence. */
    std::optional<core::InstanceId> hoveredLever_;
    /** @brief Repères animés (survol, refus) des leviers concernés. */
    std::vector<LeverCue> leverCues_;
    /** @brief Vue des aiguillages de l'image courante, transmise au renderer. */
    std::vector<rendering::TurnoutView> turnoutViews_;
    /** @brief Vrai si les vues visible* remplacent celles du circuit (groupe soulevé en main). */
    bool supportsInView_{};
    /** @brief Supports du circuit sans ceux du seul groupe soulevé, à l'image courante. */
    std::vector<railway::SupportSite> visibleSupports_;
    /** @brief Supports de l'aperçu, dans le repère de sa pièce, à l'image courante. */
    std::vector<railway::SupportSite> previewSupports_;
    /** @brief Travées du circuit sans celles du groupe soulevé, à l'image courante. */
    std::vector<railway::BridgeDeck> visibleDecks_;
    /** @brief Ports d'about du circuit sans ceux du groupe soulevé, à l'image courante. */
    std::vector<railway::BridgeAbutment> visibleAbutments_;
    /** @brief Rails que la commande pont ou viaduc changerait, pendant le survol de sa tuile. */
    std::vector<core::InstanceId> bridgeHints_;
};

} // namespace tinytracks::app
