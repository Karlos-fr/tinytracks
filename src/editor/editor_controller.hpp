/**
 * @file editor_controller.hpp
 * @brief Déclare le contrôleur d'édition du circuit : palette, aperçu, pose et sélection.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/rail_network.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** @brief Commandes d'édition du circuit, indépendantes du rendu et des entrées brutes. */
namespace tinytracks::editor {

/** @brief Ordre stable des types proposés dans la palette ; sert aussi de clés de traduction. */
inline constexpr std::array<std::string_view, 5> kPalettePieces{
    "rail.straight", "rail.curve_r40", "rail.turnout_r40_left", "rail.turnout_r40_right",
    "rail.crossing_90"};

/** @brief Rayon autour du pointeur dans lequel les ports libres sont signalés, en unités. */
inline constexpr double kFreePortHintRadius{3.0};

/**
 * @brief Possède le circuit en cours d'édition et applique les commandes du joueur.
 *
 * Le graphe des connexions est reconstruit après chaque modification de la liste. Une
 * méthode qui renvoie faux signale une incohérence interne du graphe, que la session doit
 * traiter comme fatale ; un refus de pose ordinaire n'est jamais une erreur.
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
     * @brief Active un type de la palette et abandonne la sélection courante.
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
     * @brief Supprime le rail sélectionné, s'il existe.
     * @param none Aucun paramètre.
     * @return Faux uniquement si le graphe devient incohérent après la suppression.
     */
    [[nodiscard]] bool removeSelected();

    /**
     * @brief Recalcule l'aperçu de pose sous le pointeur.
     * @param ground Point du sol sous le pointeur, absent si le pointeur est capturé par l'UI.
     * @return Aucun (void).
     */
    void updatePreview(std::optional<core::Vec3> ground);

    /**
     * @brief Applique un tap : pose de l'aperçu valide ou sélection du rail touché.
     * @param ground Point du sol touché, absent hors du plateau visible.
     * @return Faux uniquement si le graphe devient incohérent et ne peut être restauré.
     * @pre updatePreview a été appelé pour la même image.
     */
    [[nodiscard]] bool tap(std::optional<core::Vec3> ground);

    /**
     * @brief Revient en mode sélection sans type actif, aperçu ni rail sélectionné.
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
     * @brief Expose le rail sélectionné.
     * @param none Aucun paramètre.
     * @return Identifiant de l'instance sélectionnée ou absence.
     */
    [[nodiscard]] std::optional<core::InstanceId> selectedRail() const noexcept;

    /**
     * @brief Expose le type actif de la palette.
     * @param none Aucun paramètre.
     * @return Index dans kPalettePieces, ou absence en mode sélection.
     */
    [[nodiscard]] std::optional<std::size_t> activePiece() const noexcept;

    /**
     * @brief Expose la rotation de pose courante.
     * @param none Aucun paramètre.
     * @return Cap en pas de 11,25 degrés, dans [0, kHeadingCount[.
     */
    [[nodiscard]] unsigned placementHeading() const noexcept;

    /**
     * @brief Indique si l'aperçu est aimanté sur un port libre par l'aimantation intelligente.
     * @param none Aucun paramètre.
     * @return Vrai si l'aperçu affiché est l'une des variantes de raccord du port visé.
     */
    [[nodiscard]] bool previewMagnetized() const noexcept;

    /**
     * @brief Expose le port libre sur lequel l'aperçu est aimanté.
     * @param none Aucun paramètre.
     * @return Port visé, ou absence si l'aperçu n'est pas aimanté.
     */
    [[nodiscard]] std::optional<railway::FreePort> magnetPort() const;

    /**
     * @brief Expose les variantes valides du port visé, dans leur ordre stable de défilement.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'au prochain updatePreview ; vide si l'aperçu n'est pas aimanté.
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
     * @return Ports libres à moins de kFreePortHintRadius, du plus proche au plus lointain ; vide
     *         hors mode pose.
     */
    [[nodiscard]] std::span<const railway::FreePort> nearbyFreePorts() const noexcept;

private:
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
     * @param type Type de la pièce active.
     * @param point Point du sol sous le pointeur, en unités du monde.
     * @return Vrai si une variante valide est affichée ; faux laisse le port visé oublié.
     */
    bool applyMagnet(const core::TypeId &type, railway::RailPoint point);

    /** @brief Catalogue partagé contenant ports, routes et empreintes. */
    railway::RailCatalog catalog_;
    /** @brief Rails posés, seule représentation du circuit. */
    railway::PlacedRailList rails_;
    /** @brief Routes internes et raccords externes reconstruits après chaque édition. */
    railway::RailNetwork network_;
    /** @brief Type actif dans la palette, ou absence en mode sélection. */
    std::optional<std::size_t> activePiece_;
    /** @brief Rail sélectionné pour suppression. */
    std::optional<core::InstanceId> selectedRail_;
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
};

} // namespace tinytracks::editor
