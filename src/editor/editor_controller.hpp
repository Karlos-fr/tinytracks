/**
 * @file editor_controller.hpp
 * @brief Déclare le contrôleur d'édition du circuit : palette, aperçu, pose, sélection
 *        multiple, déplacement de groupes, copier-coller, pont ou viaduc, arbres et pinceau à
 *        forêt, historique annuler / rétablir.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "railway/bridges.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"
#include "railway/supports.hpp"
#include "simulation/simulation.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Commandes d'édition du circuit, indépendantes du rendu et des entrées brutes. */
namespace tinytracks::editor {

/**
 * @brief Ordre stable des types proposés dans la palette ; sert aussi de clés de traduction. Les
 *        courbes se suivent par rayon croissant : la barre d'outils les réunit sous une tuile.
 *        Les arbres (N4.5) suivent les décors : « au hasard » puis les sept essences. Les trente
 *        aiguillages (N5.6) se suivent colonne par colonne de leur fenêtre de choix : simples
 *        gauches puis droits (R32 à R120), courbes gauches puis droits, enfin symétriques,
 *        triple et communications. Les trente pièces complexes (N6.10) ferment la palette, colonne
 *        par colonne de leur fenêtre : traversées-jonctions et communications ; faisceaux et
 *        virages compacts ; embranchements et entraxe réduit ; communications serrées, section de
 *        dételage et croisements droits ; croisements en étoile et traversants.
 */
inline constexpr std::array<std::string_view, 93> kPalettePieces{
    "rail.straight",
    "rail.ramp",
    "rail.curve_r32",
    "rail.curve_r40",
    "rail.curve_r56",
    "rail.curve_r72",
    "rail.curve_r88",
    "rail.curve_r104",
    "rail.curve_r120",
    "rail.turnout_r32_left",
    "rail.turnout_r40_left",
    "rail.turnout_r56_left",
    "rail.turnout_r72_left",
    "rail.turnout_r88_left",
    "rail.turnout_r104_left",
    "rail.turnout_r120_left",
    "rail.turnout_r32_right",
    "rail.turnout_r40_right",
    "rail.turnout_r56_right",
    "rail.turnout_r72_right",
    "rail.turnout_r88_right",
    "rail.turnout_r104_right",
    "rail.turnout_r120_right",
    "rail.turnout_curved_r56_r40_left",
    "rail.turnout_curved_r72_r56_left",
    "rail.turnout_curved_r88_r72_left",
    "rail.turnout_curved_r104_r88_left",
    "rail.turnout_curved_r120_r104_left",
    "rail.turnout_curved_r56_r40_right",
    "rail.turnout_curved_r72_r56_right",
    "rail.turnout_curved_r88_r72_right",
    "rail.turnout_curved_r104_r88_right",
    "rail.turnout_curved_r120_r104_right",
    "rail.turnout_wye_r32",
    "rail.turnout_wye_r40",
    "rail.turnout_wye_r56",
    "rail.turnout_three_way_r40",
    "rail.crossover_r40_left",
    "rail.crossover_r40_right",
    "rail.crossing_90",
    "decor.xmas_tree",
    "decor.street_lamp",
    "decor.tree_random",
    "decor.tree_oak",
    "decor.tree_birch",
    "decor.tree_poplar",
    "decor.tree_fruit",
    "decor.tree_fir",
    "decor.tree_umbrella_pine",
    "decor.tree_bush",
    "road.straight",
    "road.cross_lights",
    "road.tee_stop",
    "road.roundabout",
    "rail.level_crossing",
    "road.curve_r32",
    "road.curve_r40",
    "road.curve_r56",
    "road.curve_r72",
    "road.curve_r88",
    "road.curve_r104",
    "road.curve_r120",
    "road.curve",
    "rail.slip_double_r40_left",
    "rail.slip_double_r40_right",
    "rail.slip_single_r40_left",
    "rail.slip_single_r40_right",
    "rail.crossover_double_r40",
    "rail.crossover_giant_r40_left",
    "rail.crossover_giant_r40_right",
    "rail.yard_r40_left",
    "rail.yard_r40_right",
    "rail.yard_turnout_r40_left",
    "rail.yard_turnout_r40_right",
    "rail.compact_curve_r40_r88_left",
    "rail.compact_curve_r40_r88_right",
    "rail.tee_r40_r56_left",
    "rail.tee_r40_r56_right",
    "rail.double_wye_r40_r56",
    "rail.close_turnout_r40_left",
    "rail.close_turnout_r40_right",
    "rail.close_three_way_r40",
    "rail.close_crossover_r40_left",
    "rail.close_crossover_r40_right",
    "rail.uncoupler",
    "rail.crossing_45",
    "rail.crossing_22",
    "rail.crossing_long_90",
    "rail.crossing_star",
    "rail.crossing_curve_r40",
    "rail.crossing_curve_r56",
    "rail.crossing_arcs_r40",
    "rail.crossing_arcs_r56"};

/** @brief Rayon du pinceau à forêt autour du pointeur, en unités du monde (N4.5). */
inline constexpr double kTreeBrushRadius{1.8};
/** @brief Chemin du pointeur entre deux semis du pinceau à forêt, en unités du monde. */
inline constexpr double kTreeBrushStep{0.45};
/** @brief Essais de semis à chaque pas du pinceau ; les places refusées restent vides. */
inline constexpr std::size_t kTreeBrushTries{3};
/** @brief Rayon de la gomme à arbres autour du pointeur, en unités du monde. */
inline constexpr double kTreeEraserRadius{1.3};
/** @brief Début de la suite des graines d'arbres d'une session : poses reproductibles. */
inline constexpr std::uint64_t kTreeSeedStart{0x7EE5EED2026ULL};

/** @brief Rayon autour du pointeur dans lequel les ports libres sont signalés, en unités. */
inline constexpr double kFreePortHintRadius{3.0};

/** @brief Motifs de refus du soulèvement d'un groupe de pièces. */
enum class MoveError : std::uint8_t {
    /** @brief Aucune pièce sous le point saisi. */
    NoRail,
    /** @brief Une pièce de la palette est tenue en main : le clic pose au lieu de saisir. */
    PlacementMode,
    /** @brief Le groupe contient une pièce qui porte la locomotive. */
    CarriesTrain,
    /** @brief Le groupe ne peut pas être figé (identifiant ou type inconnu). */
    InvalidGroup,
};

/** @brief Refus détaillé du soulèvement d'un groupe. */
struct MoveRefusal {
    /** @brief Motif du refus. */
    MoveError reason{};
    /** @brief Pièces responsables du refus (celles qui portent la locomotive), sinon vide. */
    std::vector<core::InstanceId> blocking;
};

/** @brief Issue du relâchement d'un groupe déplacé. */
enum class MoveOutcome : std::uint8_t {
    /** @brief Le groupe est posé à sa nouvelle place, identifiants conservés. */
    Placed,
    /** @brief Le groupe revient à sa place d'origine ; le circuit n'a pas changé. */
    Returned,
    /** @brief Le graphe est devenu incohérent et n'a pas pu être restauré (erreur fatale). */
    Broken,
};

/** @brief Issue d'une commande pont ou viaduc acceptée. */
struct BridgeToggle {
    /** @brief Vrai si les rails ont été habillés en pont, faux s'ils sont revenus au viaduc. */
    bool bridged{};
    /** @brief Rails dont le drapeau a changé, dans l'ordre de la sélection. */
    std::vector<core::InstanceId> changed;
    /** @brief Rails sélectionnés ignorés car inéligibles (rampe, aiguillage, trop bas...). */
    std::vector<core::InstanceId> skipped;
    /** @brief Motif d'inéligibilité du premier rail ignoré, absent si aucun ne l'est. */
    std::optional<railway::BridgeError> skippedReason;
};

/** @brief Nombre maximal d'étapes conservées par l'historique annuler / rétablir (P7.B). */
inline constexpr std::size_t kHistoryLimit{100};

/** @brief Nature d'une étape annulée ou rétablie. */
enum class HistoryStep : std::uint8_t {
    /** @brief Rien à annuler ou à rétablir : le circuit n'a pas changé. */
    None,
    /**
     * @brief Édition ordinaire (pose, suppression, déplacement, collage, pont) : les identifiants
     *        des pièces gardent leur sens, les états qui en dépendent restent valides.
     */
    Edit,
    /**
     * @brief Remplacement du circuit entier (vide, démonstration, chargement) : les identifiants
     *        des deux circuits peuvent se recouvrir, les états qui en dépendent sont à oublier.
     */
    Replacement,
    /**
     * @brief Pose, suppression, déplacement ou dételage de véhicules (N3.1) : la flotte reprend
     *        son état d'alors, le circuit ne change pas.
     */
    Fleet,
};

/**
 * @brief Possède le circuit en cours d'édition et applique les commandes du joueur.
 *
 * Le graphe des connexions est reconstruit après chaque modification de la liste. Une
 * méthode qui renvoie faux signale une incohérence interne du graphe, que la session doit
 * traiter comme fatale ; un refus de pose ordinaire n'est jamais une erreur.
 *
 * Trois modes de « main pleine » sont exclusifs : pièce de la palette, groupe déplacé et groupe
 * collé. Le déplacement et le collage partagent le même groupe en main (moveGroup, moveSnap,
 * updateMoveAlong, rotateMove) ; seul le collage n'a pas de pièce d'origine dans la liste. Le
 * pointeur est toujours un rayon de visée : core::verticalRay vise un point du sol vu de dessus.
 */
class EditorController {
public:
    /**
     * @brief Remplace le catalogue et le circuit, puis reconstruit le graphe.
     * @param catalog Catalogue partagé, possédé ensuite par le contrôleur.
     * @param rails Circuit initial, possédé ensuite par le contrôleur.
     * @return Vrai si le graphe du circuit initial est cohérent ; faux laisse le contrôleur vide.
     */
    [[nodiscard]] bool load(railway::RailCatalog catalog, railway::PlacedRailList rails);

    /**
     * @brief Vide le catalogue, le circuit, le graphe et l'état d'édition.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear() noexcept;

    /**
     * @brief Remplace le circuit entier en gardant le catalogue, comme une étape annulable
     *        (P7.B) : circuit vide, démonstration ou circuit chargé.
     * @param rails Nouveau circuit, déjà validé.
     * @param fleet Flotte de véhicules d'avant le remplacement, rendue par Annuler ; absente si
     *        l'appelant ne gère pas de véhicules.
     * @return Vrai si son graphe est cohérent ; faux laisse le circuit précédent intact.
     */
    [[nodiscard]] bool replaceRails(railway::PlacedRailList rails,
                                    std::optional<simulation::Fleet> fleet = std::nullopt);

    /**
     * @brief Enregistre une modification de la flotte de véhicules (pose, suppression,
     *        déplacement, dételage) comme une étape annulable ; le circuit ne change pas.
     * @param before Flotte avant la modification.
     * @return Aucun (void).
     */
    void rememberFleet(simulation::Fleet before);

    /**
     * @brief Joint une flotte à la dernière étape enregistrée, si elle n'en porte pas : un rail
     *        supprimé sous un convoi le fait dérailler (N3.6), et Annuler doit rendre à la fois
     *        le rail et le convoi d'avant.
     * @param before Flotte avant la modification.
     * @return Vrai si la flotte a été jointe à l'étape.
     */
    bool attachFleet(simulation::Fleet before);

    /**
     * @brief Annule la dernière modification du circuit ou de la flotte, après avoir abandonné
     *        tout outil en cours (déplacement, collage) et vidé la sélection.
     * @param fleet Flotte courante, échangée avec celle de l'étape si elle en porte une ; nullptr
     *        si l'appelant ne gère pas de véhicules.
     * @return Nature de l'étape annulée, None s'il n'y en avait pas.
     */
    HistoryStep undo(simulation::Fleet *fleet = nullptr);

    /**
     * @brief Rétablit la dernière modification annulée.
     * @param fleet Flotte courante, échangée avec celle de l'étape si elle en porte une ; nullptr
     *        si l'appelant ne gère pas de véhicules.
     * @return Nature de l'étape rétablie, None s'il n'y en avait pas.
     */
    HistoryStep redo(simulation::Fleet *fleet = nullptr);

    /**
     * @brief Indique si une modification peut être annulée.
     * @param none Aucun paramètre.
     * @return Vrai si l'historique n'est pas vide.
     */
    [[nodiscard]] bool canUndo() const noexcept;

    /**
     * @brief Indique si une modification annulée peut être rétablie.
     * @param none Aucun paramètre.
     * @return Vrai jusqu'à la prochaine modification nouvelle du circuit.
     */
    [[nodiscard]] bool canRedo() const noexcept;

    /**
     * @brief Active un type de la palette, abandonne la sélection courante et tout déplacement.
     * @param index Position dans kPalettePieces ; un index hors limites est ignoré.
     * @return Aucun (void).
     */
    void selectPiece(std::size_t index) noexcept;

    /**
     * @brief Tourne la pose d'un quart de tour, ou passe à la variante suivante si l'aperçu est
     *        aimanté sur un port libre.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void rotate();

    /**
     * @brief Tourne la pose de 22,5 degrés (rotation fine), ou passe à la variante suivante si
     *        l'aperçu est aimanté : une rotation libre y serait invisible.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void rotateFine();

    /**
     * @brief Supprime toutes les pièces sélectionnées et vide la sélection.
     *
     * Une suppression qui couperait une portée de pont là où la nouvelle pile tomberait sur une
     * voie inférieure est refusée sans rien changer (removalRefused devient vrai et la sélection
     * reste).
     * @param none Aucun paramètre.
     * @return Faux uniquement si le graphe devient incohérent après la suppression.
     */
    [[nodiscard]] bool removeSelected();

    /**
     * @brief Indique si la dernière suppression a été refusée à cause d'une pile de pont.
     * @param none Aucun paramètre.
     * @return Vrai jusqu'à la prochaine suppression.
     */
    [[nodiscard]] bool removalRefused() const noexcept;

    /**
     * @brief Énumère les rails sélectionnés éligibles au pont : pièces à plat dont le modèle
     *        figure dans railway::kBridgeDeckModels, à au moins kMinBridgeAltitudePlates.
     * @param none Aucun paramètre.
     * @return Identifiants dans l'ordre de la sélection.
     */
    [[nodiscard]] std::vector<core::InstanceId> bridgeCandidates() const;

    /**
     * @brief Indique si la commande pont ou viaduc peut agir sur la sélection.
     * @param none Aucun paramètre.
     * @return Vrai si la sélection contient au moins un rail éligible.
     */
    [[nodiscard]] bool bridgeAvailable() const;

    /**
     * @brief Applique la commande pont ou viaduc à la sélection.
     *
     * Les rails éligibles de la sélection deviennent un pont ; s'ils sont tous déjà pontés, ils
     * reviennent au viaduc sur supports. Les rails inéligibles sont ignorés (BridgeToggle::skipped).
     * Le changement est refusé en bloc si aucun rail n'est éligible (motif du premier), si une
     * voie passe au-dessus sans la place d'un pont (Clearance), si une pile tomberait sur une
     * voie (PierConflict) ou si, au retour au viaduc, un support tomberait sur une voie
     * (SupportConflict). La longueur d'une portée n'est pas limitée.
     * @param none Aucun paramètre.
     * @return Changement appliqué, ou motif du refus sans modification.
     */
    [[nodiscard]] std::expected<BridgeToggle, railway::BridgeError> toggleBridge();

    /**
     * @brief Recalcule l'aperçu de pose d'après le rayon de visée du pointeur.
     *
     * Les ports libres sont cherchés chacun dans le plan de son altitude : viser un port en
     * hauteur aimante la pièce en main à ce port, là où il apparaît à l'écran. Sans aimantation,
     * l'aperçu suit le point du sol visé (pose libre au plateau).
     * @param pointer Rayon de visée, absent si le pointeur est capturé par l'UI.
     * @return Aucun (void).
     */
    void aimPreview(std::optional<core::Ray> pointer);

    /**
     * @brief Applique un tap visé par un rayon : pose de l'aperçu valide, ou sélection de la
     *        pièce la plus proche de la caméra le long du rayon (pickRail).
     *
     * En mode sélection, un tap simple sélectionne la seule pièce touchée, ou vide la sélection
     * sur le sol vide ; avec toggle (Maj), la pièce touchée est ajoutée ou retirée et un tap sur
     * le sol vide ne change rien.
     * @param pointer Rayon de visée, absent hors du plateau visible.
     * @param toggle Vrai pour ajouter ou retirer la pièce touchée de la sélection.
     * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
     * @pre aimPreview a été appelé pour la même image.
     */
    [[nodiscard]] bool tapAlong(std::optional<core::Ray> pointer, bool toggle = false);

    /**
     * @brief Sélectionne une liste de pièces (sélection rectangle).
     * @param ids Pièces à sélectionner ; les identifiants inconnus et doublons sont ignorés.
     * @param additive Vrai pour ajouter à la sélection existante, faux pour la remplacer.
     * @return Aucun (void).
     */
    void selectRails(std::span<const core::InstanceId> ids, bool additive);

    /**
     * @brief Recherche la pièce posée visée par un rayon, à la hauteur de sa voie.
     * @param pointer Rayon de visée du pointeur.
     * @return Pièce la plus proche de la caméra et point touché, ou absence.
     */
    [[nodiscard]] std::optional<railway::RailHit> railAlong(const core::Ray &pointer) const;

    /**
     * @brief Soulève la sélection à partir de la pièce visée par un rayon (pickRail).
     *
     * Si la pièce saisie n'est pas sélectionnée, elle devient la sélection. Le soulèvement est
     * refusé, sans rien déplacer, si une pièce du groupe porte la locomotive. Le point saisi est
     * pris sur la voie, à sa hauteur ; pendant le glissement, updateMoveAlong
     * suit le pointeur dans ce même plan horizontal, si bien que le groupe reste sous le curseur
     * même en hauteur.
     * @param pointer Rayon de visée de l'appui.
     * @param locked Pièces qui portent la locomotive et ne peuvent pas être soulevées.
     * @return Succès (le glissement commence) ou motif du refus.
     */
    [[nodiscard]] std::expected<void, MoveRefusal>
    beginMoveAlong(const core::Ray &pointer, std::span<const core::InstanceId> locked);

    /**
     * @brief Fait suivre au groupe en main le point visé dans le plan du point saisi.
     *
     * Le plan est celui de la voie saisie (déplacement) ou de la pièce la plus basse du groupe
     * (collage) ; le point où le rayon le traverse est transmis à updateMove, qui aimante le
     * groupe.
     * @param pointer Rayon de visée du pointeur.
     * @return Aucun (void).
     */
    void updateMoveAlong(const core::Ray &pointer);

    /**
     * @brief Tourne le groupe soulevé autour du point saisi.
     * @param fine Vrai pour 22,5 degrés, faux pour un quart de tour.
     * @return Aucun (void).
     */
    void rotateMove(bool fine);

    /**
     * @brief Pose le groupe soulevé s'il est valide, sinon le ramène à sa place d'origine.
     * @param locked Pièces qui portent la locomotive à cet instant ; le groupe revient s'il en
     *        contient une.
     * @return Issue du relâchement ; Broken signale un graphe incohérent, à traiter comme fatal.
     */
    [[nodiscard]] MoveOutcome commitMove(std::span<const core::InstanceId> locked);

    /**
     * @brief Abandonne le groupe en main (déplacement ou collage) : le circuit n'a pas changé.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void cancelMove() noexcept;

    /**
     * @brief Copie la sélection dans le presse-papiers interne.
     *
     * Les pièces sont copiées dans l'ordre de la liste, avec leurs types et leurs poses relatives
     * au centre du groupe (moyenne des centres d'empreinte, arrondie à la grille des poses) ; elles
     * reçoivent les identifiants provisoires 1 à n. Une sélection vide ne change rien.
     * @param none Aucun paramètre.
     * @return Vrai si le presse-papiers a été remplacé.
     */
    bool copySelection();

    /**
     * @brief Prend en main le contenu du presse-papiers pour le coller, en fantôme sous le
     *        pointeur ; repose la pièce de la palette et abandonne tout déplacement.
     * @param pointer Point du sol où apparaît le centre du groupe, en unités du monde.
     * @return Vrai si le collage commence ; faux si le presse-papiers est vide ou inutilisable.
     */
    bool beginPaste(railway::RailPoint pointer);

    /**
     * @brief Pose une copie du groupe collé si sa pose courante est valide.
     *
     * Les nouvelles instances sont ajoutées atomiquement (toutes ou aucune), avec de nouveaux
     * identifiants, puis le graphe est reconstruit. La copie posée devient la sélection et le
     * fantôme reste en main, au même endroit, pour coller encore. Une pose invalide, un
     * dépassement de capacité ou un graphe ambigu ne posent rien.
     * @param none Aucun paramètre.
     * @return Vrai si une copie a été posée.
     */
    [[nodiscard]] bool commitPaste();

    /**
     * @brief Repose le fantôme du collage, sans toucher au circuit ni à la sélection.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void cancelPaste() noexcept;

    /**
     * @brief Indique si un groupe collé est tenu en main.
     * @param none Aucun paramètre.
     * @return Vrai entre beginPaste réussi et cancelPaste (ou une autre prise en main).
     */
    [[nodiscard]] bool pasting() const noexcept;

    /**
     * @brief Expose le presse-papiers : types et poses relatives au centre du groupe copié.
     * @param none Aucun paramètre.
     * @return Pièces copiées dans l'ordre de la liste, identifiants provisoires 1 à n ; vide si
     *         rien n'a été copié.
     */
    [[nodiscard]] std::span<const railway::PlacedRail> clipboard() const noexcept;

    /**
     * @brief Revient en mode sélection sans type actif, aperçu, déplacement ni sélection.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void cancel() noexcept;

    /**
     * @brief Repose la pièce tenue en main (type actif, aperçu, aimantation), sans toucher à
     *        la sélection.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releasePiece() noexcept;

    /**
     * @brief Expose les rails posés dans leur ordre de pose.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'à la prochaine modification du circuit.
     */
    [[nodiscard]] std::span<const railway::PlacedRail> rails() const noexcept;

    /**
     * @brief Expose la liste des rails posés, pour la simulation.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine modification du circuit.
     */
    [[nodiscard]] const railway::PlacedRailList &railList() const noexcept;

    /**
     * @brief Expose le catalogue des pièces du circuit, pour la simulation.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'au prochain chargement ou à l'effacement.
     */
    [[nodiscard]] const railway::RailCatalog &catalog() const noexcept;

    /**
     * @brief Expose le graphe des routes et raccords du circuit courant.
     * @param none Aucun paramètre.
     * @return Référence valable jusqu'à la prochaine modification du circuit.
     */
    [[nodiscard]] const railway::RailNetwork &network() const noexcept;

    /**
     * @brief Expose les supports automatiques du circuit courant (un par raccord en hauteur, sauf
     *        sous les ports des rails pontés).
     * @param none Aucun paramètre.
     * @return Supports recalculés avec le graphe, valables jusqu'à la prochaine modification du
     *         circuit ; leurs index owners désignent les pièces de rails().
     */
    [[nodiscard]] std::span<const railway::SupportSite> supports() const noexcept;

    /**
     * @brief Expose l'habillage des ponts du circuit courant : travées, ports d'about et piles.
     * @param none Aucun paramètre.
     * @return Habillage recalculé avec le graphe, valable jusqu'à la prochaine modification du
     *         circuit ; ses index désignent les pièces de rails().
     */
    [[nodiscard]] const railway::BridgeLayout &bridges() const noexcept;

    /**
     * @brief Expose l'aperçu courant, valide ou refusé.
     * @param none Aucun paramètre.
     * @return Aperçu ou absence hors mode pose.
     */
    [[nodiscard]] const std::optional<railway::PlacedRail> &preview() const noexcept;

    /**
     * @brief Indique si l'aperçu courant peut être posé.
     * @param none Aucun paramètre.
     * @return Vrai si un tap poserait l'aperçu.
     */
    [[nodiscard]] bool previewAllowed() const noexcept;

    /**
     * @brief Expose la sélection, dans l'ordre où les pièces y ont été ajoutées.
     * @param none Aucun paramètre.
     * @return Vue sans doublon valable jusqu'à la prochaine commande d'édition.
     */
    [[nodiscard]] std::span<const core::InstanceId> selection() const noexcept;

    /**
     * @brief Indique si un groupe de pièces posées est soulevé (hors collage).
     * @param none Aucun paramètre.
     * @return Vrai entre beginMoveAlong réussi et commitMove ou cancelMove.
     */
    [[nodiscard]] bool moving() const noexcept;

    /**
     * @brief Expose le groupe en main à ses poses de référence.
     * @param none Aucun paramètre.
     * @return Poses d'origine des pièces soulevées, dans l'ordre de la liste, ou modèle du
     *         collage centré sur l'origine du monde ; vide sans groupe en main.
     */
    [[nodiscard]] std::span<const railway::PlacedRail> moveOrigin() const noexcept;

    /**
     * @brief Expose le groupe en main à ses poses courantes (suivi et aimantation).
     * @param none Aucun paramètre.
     * @return Vue alignée sur moveOrigin() ; vide sans groupe en main.
     */
    [[nodiscard]] std::span<const railway::PlacedRail> moveGroup() const noexcept;

    /**
     * @brief Indique si le groupe en main serait posé au relâchement ou au clic.
     * @param none Aucun paramètre.
     * @return Vrai si les poses courantes sont valides.
     */
    [[nodiscard]] bool moveAllowed() const noexcept;

    /**
     * @brief Expose le raccord sur lequel le groupe soulevé est aimanté.
     * @param none Aucun paramètre.
     * @return Paire de ports aimantée, ou absence en pose libre.
     */
    [[nodiscard]] std::optional<railway::GroupSnap> moveSnap() const;

    /**
     * @brief Expose le point saisi, pivot du groupe en main.
     * @param none Aucun paramètre.
     * @return Point X/Z en unités du monde : point touché sur la voie saisie (déplacement), ou
     *         origine du monde, centre du modèle du collage.
     */
    [[nodiscard]] railway::RailPoint moveGrab() const noexcept;

    /**
     * @brief Expose la rotation demandée par le joueur pendant le déplacement.
     * @param none Aucun paramètre.
     * @return Rotation horaire en pas de 11,25 degrés autour du point saisi.
     */
    [[nodiscard]] unsigned moveRotation() const noexcept;

    /**
     * @brief Expose le type actif de la palette.
     * @param none Aucun paramètre.
     * @return Index dans kPalettePieces, ou absence en mode sélection.
     */
    [[nodiscard]] std::optional<std::size_t> activePiece() const noexcept;

    /**
     * @brief Expose la rotation de pose de la palette, même sans aperçu ; sert à la recette des
     *        rotations, le jeu lisant le cap de l'aperçu.
     * @param none Aucun paramètre.
     * @return Cap en pas de 11,25 degrés, dans [0, kHeadingCount[.
     */
    [[nodiscard]] unsigned placementHeading() const noexcept;

    /**
     * @brief Expose le port libre sur lequel l'aperçu est aimanté.
     * @param none Aucun paramètre.
     * @return Port visé, ou absence si l'aperçu n'est pas aimanté.
     */
    [[nodiscard]] std::optional<railway::FreePort> magnetPort() const;

    /**
     * @brief Expose les variantes valides du port visé, dans leur ordre stable de défilement.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'au prochain aimPreview ; vide si l'aperçu n'est pas aimanté.
     */
    [[nodiscard]] std::span<const railway::MagnetOption> magnetOptions() const noexcept;

    /**
     * @brief Expose l'index de la variante affichée dans magnetOptions().
     * @param none Aucun paramètre.
     * @return Index valide si l'aperçu est aimanté, zéro sinon.
     */
    [[nodiscard]] std::size_t magnetVariant() const noexcept;

    /**
     * @brief Expose les ports libres proches du pointeur, à signaler au joueur.
     * @param none Aucun paramètre.
     * @return Avec une pièce en main : ports libres à moins de kFreePortHintRadius du pointeur,
     *         du plus proche au plus lointain. Pendant un déplacement ou un collage : ports libres
     *         du reste du circuit à moins de kFreePortHintRadius d'un port libre du groupe. Vide
     *         sinon.
     */
    [[nodiscard]] std::span<const railway::FreePort> nearbyFreePorts() const noexcept;

    /**
     * @brief Indique si la pièce en main est un arbre ou la tuile « au hasard » (N4.5).
     * @param none Aucun paramètre.
     * @return Vrai si un glissement doit peindre une forêt.
     */
    [[nodiscard]] bool treeInHand() const noexcept;

    /**
     * @brief Commence un coup de pinceau à forêt (ou de gomme) : une seule étape d'historique
     *        sera enregistrée à la fin du coup.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void beginTreeBrush();

    /**
     * @brief Fait avancer le pinceau sous le pointeur : sème des arbres autour de lui, espacés par
     *        leurs empreintes, sans empiéter sur les voies, routes et décors ; ou, en gomme,
     *        retire les arbres proches. Sans effet hors d'un coup de pinceau.
     * @param pointer Rayon de visée du pointeur.
     * @param erase Vrai pour la gomme à arbres.
     * @return Nombre d'arbres semés ou retirés par cet appel.
     */
    std::size_t brushTreesAlong(const core::Ray &pointer, bool erase);

    /**
     * @brief Termine le coup de pinceau : enregistre l'étape d'historique s'il a changé le
     *        circuit.
     * @param none Aucun paramètre.
     * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
     */
    bool endTreeBrush();

    /**
     * @brief Indique si un coup de pinceau à forêt est en cours.
     * @param none Aucun paramètre.
     * @return Vrai entre beginTreeBrush et endTreeBrush.
     */
    [[nodiscard]] bool brushing() const noexcept;

private:
    /**
     * @brief Donne le type d'arbre et la graine du prochain arbre de la pièce en main, en tirant
     *        une nouvelle graine si besoin ; la tuile « au hasard » choisit l'essence d'après la
     *        graine.
     * @param none Aucun paramètre.
     * @return Type concret et graine, ou absence si la pièce en main n'est pas un arbre.
     */
    [[nodiscard]] std::optional<std::pair<core::TypeId, std::uint32_t>> pendingTree();
    /**
     * @brief Indique si une pièce fait partie de la sélection.
     * @param id Identifiant de l'instance.
     * @return Vrai si la pièce est sélectionnée.
     */
    [[nodiscard]] bool isSelected(core::InstanceId id) const noexcept;

    /**
     * @brief Indique si l'aperçu est aimanté sur un port libre par l'aimantation intelligente.
     * @param none Aucun paramètre.
     * @return Vrai si l'aperçu affiché est l'une des variantes de raccord du port visé.
     */
    [[nodiscard]] bool previewMagnetized() const noexcept;

    /**
     * @brief Fait suivre un point du sol au groupe en main, puis l'aimante et valide sa pose.
     *
     * Le point saisi suit le pointeur rigidement. Parmi les paires (port libre du groupe, port
     * libre du reste du circuit) distantes de moins de kMagnetRadius, la plus proche dont la pose
     * aimantée est valide déplace et tourne tout le groupe ; sinon le groupe reste en pose libre.
     * @param pointer Point X/Z visé dans le plan du point saisi, en unités du monde.
     * @return Aucun (void).
     */
    void updateMove(railway::RailPoint pointer);

    /**
     * @brief Reconstruit le graphe après une modification de la liste.
     * @param none Aucun paramètre.
     * @return Vrai si tous les ports restent réciproques et exclusifs.
     */
    [[nodiscard]] bool refreshNetwork();

    /**
     * @brief Oublie le port visé, ses variantes et la variante choisie par le joueur.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void resetMagnet() noexcept;

    /**
     * @brief Passe à la variante suivante du port visé et met l'aperçu à jour aussitôt.
     * @param none Aucun paramètre.
     * @return Vrai si l'aperçu était aimanté (la commande est alors consommée).
     */
    bool cycleMagnetVariant();

    /**
     * @brief Tente d'aimanter l'aperçu sur le port libre le plus proche du pointeur.
     *
     * La variante proposée d'abord suit defaultMagnetVariant : la pièce part du côté du pointeur,
     * et une rampe monte ou descend selon l'élan de la voie visée.
     * @param type Type de la pièce active.
     * @param pointer Rayon de visée du pointeur, intersecté au plan du port visé.
     * @return Vrai si une variante valide est affichée ; faux laisse le port visé oublié.
     */
    bool applyMagnet(const core::TypeId &type, const core::Ray &pointer);

    /**
     * @brief Soulève la sélection à partir d'une pièce déjà identifiée.
     * @param hit Pièce saisie.
     * @param grab Point saisi sur cette pièce, en unités du monde.
     * @param height Hauteur du plan dans lequel le pointeur sera suivi, en unités du monde.
     * @param locked Pièces qui portent la locomotive et ne peuvent pas être soulevées.
     * @return Succès (le glissement commence) ou motif du refus.
     */
    [[nodiscard]] std::expected<void, MoveRefusal>
    beginMoveOn(core::InstanceId hit, railway::RailPoint grab, double height,
                std::span<const core::InstanceId> locked);

    /** @brief Catalogue partagé contenant ports, routes et empreintes. */
    railway::RailCatalog catalog_;
    /** @brief Rails posés, seule représentation du circuit. */
    railway::PlacedRailList rails_;
    /** @brief Routes internes et raccords externes reconstruits après chaque édition. */
    railway::RailNetwork network_;
    /**
     * @brief Ponts et supports automatiques restants, recalculés avec le graphe après chaque
     *        édition.
     */
    railway::BridgeLayout bridges_;
    /** @brief Vrai si la dernière suppression a été refusée à cause d'une pile de pont. */
    bool removalRefused_{};
    /** @brief Type actif dans la palette, ou absence en mode sélection. */
    std::optional<std::size_t> activePiece_;
    /** @brief Pièces sélectionnées, sans doublon, dans leur ordre d'ajout. */
    std::vector<core::InstanceId> selection_;
    /** @brief Aperçu courant coloré par le renderer. */
    std::optional<railway::PlacedRail> preview_;
    /** @brief Pose validée de l'aperçu, absente si l'aperçu est refusé. */
    std::optional<railway::PlacementCandidate> candidate_;
    /** @brief Rotation horaire courante de la palette en pas de 11,25 degrés. */
    unsigned placementHeading_{};
    /** @brief Ports libres proches du pointeur, triés par distance. */
    std::vector<railway::FreePort> nearbyPorts_;
    /** @brief Port libre visé par l'aimantation, absent en pose libre. */
    std::optional<railway::FreePort> magnetTarget_;
    /** @brief Variantes valides du port visé, dans l'ordre du catalogue. */
    std::vector<railway::MagnetOption> magnetOptions_;
    /** @brief Index de la variante affichée dans magnetOptions_. */
    std::size_t magnetIndex_{};
    /**
     * @brief Port local de la variante choisie par le joueur sur le port visé.
     *
     * Absent tant que le joueur n'a pas fait défiler les variantes : la variante affichée est
     * alors celle dont la pièce est la plus proche du pointeur, et suit donc la souris.
     */
    std::optional<std::string> chosenVariant_;
    /** @brief Scène figée du déplacement en cours, absente hors déplacement. */
    std::optional<railway::GroupMoveScene> moveScene_;
    /** @brief Poses courantes du groupe soulevé, alignées sur moveScene_->group. */
    std::vector<railway::PlacedRail> moveGroup_;
    /** @brief Point du sol saisi au début du déplacement. */
    railway::RailPoint moveGrab_{};
    /** @brief Dernier point du sol sous le pointeur pendant le déplacement. */
    railway::RailPoint movePointer_{};
    /**
     * @brief Hauteur du plan horizontal où le pointeur est suivi pendant le déplacement ou le
     *        collage, en unités du monde : voie saisie, ou pièce la plus basse du collage.
     */
    double moveHeight_{};
    /** @brief Rotation horaire demandée autour du point saisi, en pas de 11,25 degrés. */
    unsigned moveRotation_{};
    /** @brief Vrai si les poses courantes du groupe sont valides. */
    bool moveAllowed_{};
    /** @brief Raccord aimanté du groupe, absent en pose libre. */
    std::optional<railway::GroupSnap> moveSnap_;
    /** @brief Vrai si le groupe en main est un collage (sans pièce d'origine dans la liste). */
    bool pasting_{};
    /** @brief Presse-papiers : pièces copiées, poses relatives au centre du groupe. */
    std::vector<railway::PlacedRail> clipboard_;
    /** @brief État de la suite reproductible des graines d'arbres (N4.5). */
    std::uint64_t treeSeeds_{kTreeSeedStart};
    /** @brief Graine du prochain arbre posé par un tap, tirée à l'avance pour l'aperçu. */
    std::optional<std::uint32_t> pendingSeed_;
    /** @brief Circuit d'avant le coup de pinceau en cours, absent hors coup de pinceau. */
    std::optional<railway::PlacedRailList> brushBefore_;
    /** @brief Point du sol du dernier semis du coup en cours. */
    std::optional<railway::RailPoint> brushLast_;
    /** @brief Arbres semés ou retirés depuis le début du coup en cours. */
    std::size_t brushEdits_{};

    /** @brief Étape de l'historique : circuit tel qu'il était, et nature du changement. */
    struct HistoryEntry {
        /** @brief Rails avant (pile annuler) ou après (pile rétablir) la modification. */
        railway::PlacedRailList rails;
        /** @brief Vrai si la modification a remplacé le circuit entier. */
        bool replacement{};
        /** @brief Flotte de véhicules avant (ou après) l'étape, absente pour une édition de rails. */
        std::optional<simulation::Fleet> fleet;
    };

    /**
     * @brief Enregistre l'état précédent d'une modification réussie et oublie les étapes
     *        annulées, qui ne peuvent plus être rétablies.
     * @param before Rails avant la modification.
     * @param replacement Vrai pour un remplacement du circuit entier.
     * @param fleet Flotte avant la modification, absente pour une édition de rails.
     * @return Aucun (void).
     */
    void remember(railway::PlacedRailList before, bool replacement,
                  std::optional<simulation::Fleet> fleet = std::nullopt);

    /**
     * @brief Passe d'une pile de l'historique à l'autre : l'étape du sommet de from devient le
     *        circuit courant, le circuit courant est empilé dans to ; une flotte enregistrée est
     *        échangée avec la flotte courante.
     * @param from Pile dont le sommet est restauré.
     * @param to Pile qui reçoit le circuit courant.
     * @param fleet Flotte courante, ou nullptr.
     * @return Nature de l'étape, None si from est vide.
     */
    HistoryStep travel(std::vector<HistoryEntry> &from, std::vector<HistoryEntry> &to,
                       simulation::Fleet *fleet);

    /** @brief Étapes annulables, la plus récente à la fin, au plus kHistoryLimit. */
    std::vector<HistoryEntry> undo_;
    /** @brief Étapes annulées qui peuvent être rétablies, la plus récente à la fin. */
    std::vector<HistoryEntry> redo_;
};

} // namespace tinytracks::editor
