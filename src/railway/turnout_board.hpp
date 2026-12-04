/**
 * @file turnout_board.hpp
 * @brief Déclare l'état commandé de chaque aiguillage posé, sa transition animée et la zone
 *        de clic de son levier.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "railway/placed_rail_list.hpp"
#include "railway/rail_catalog.hpp"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

/** @brief Pièces de voie et de route : catalogue, poses, raccords, graphe et édition du circuit. */
namespace tinytracks::railway {

/** @brief Position commandée d'un aiguillage. */
enum class TurnoutPosition : std::uint8_t {
    /** @brief Voie directe : route d'état « straight ». */
    Straight,
    /** @brief Voie déviée : route d'état « diverging » (branche gauche d'un aiguillage triple). */
    Diverging,
    /** @brief Branche droite d'un aiguillage triple : route d'état « diverging_right ». */
    DivergingRight,
    /**
     * @brief Quatrième position d'une pièce en réseau (N6) : route d'état « diverging_far »,
     *        par exemple les deux diagonales d'une communication double.
     */
    DivergingFar,
};

/** @brief Motifs de refus d'une bascule demandée par le joueur. */
enum class TurnoutSwitchError : std::uint8_t {
    /** @brief L'instance n'existe pas ou son type est absent du catalogue. */
    UnknownRail,
    /** @brief La pièce n'est pas un aiguillage. */
    NotTurnout,
    /** @brief Le train (caisse, bogies et marge de sécurité) occupe l'aiguillage. */
    Occupied,
    /** @brief Les lames sont encore en mouvement : la commande est ignorée. */
    Moving,
};

/** @brief Durée de la transition des lames, de la tringle et du levier, en secondes. */
inline constexpr double kTurnoutTransitionSeconds{0.25};

/**
 * @brief Fraction de la transition à laquelle les lames atteignent leur butée.
 *
 * Avant elle, le mouvement accélère comme un levier lancé ; après elle, les lames rebondissent
 * légèrement vers l'arrière puis se recollent : un « clac » de jouet sans dépasser la butée.
 */
inline constexpr double kTurnoutSnapFraction{0.7};

/** @brief Amplitude du rebond après la butée, en fraction de la course complète. */
inline constexpr double kTurnoutReboundAmount{0.08};

/**
 * @brief Rayon de base de la zone de clic du levier, en unités du monde.
 *
 * Le boîtier mesure environ 0,23 x 0,22 unité ; la zone est volontairement plus large pour
 * rester facile à toucher. La session peut l'agrandir pour garantir une taille minimale à l'écran.
 */
inline constexpr double kTurnoutLeverPickRadius{0.42};

/** @brief État d'un aiguillage dont la position diffère de l'état initial ou qui bouge. */
struct TurnoutState {
    /** @brief Instance posée concernée. */
    core::InstanceId rail;
    /** @brief Position commandée, suivie par le routage des trains dès la commande. */
    TurnoutPosition position{TurnoutPosition::Straight};
    /** @brief Avancement de la transition vers position, dans [0, 1] ; 1 au repos. */
    double progress{1.0};
    /** @brief Position quittée par la transition en cours, pour mélanger trois poses. */
    TurnoutPosition from{TurnoutPosition::Straight};
};

/**
 * @brief Retourne le nom d'état du catalogue correspondant à une position.
 * @param position Position commandée.
 * @return « straight », « diverging », « diverging_right » ou « diverging_far », chaînes statiques.
 */
[[nodiscard]] std::string_view turnoutStateName(TurnoutPosition position) noexcept;

/**
 * @brief Décode un nom d'état du catalogue.
 * @param name Nom d'état d'une route ou d'un aiguillage.
 * @return Position correspondante, ou absence pour « always » ou un nom inconnu.
 */
[[nodiscard]] std::optional<TurnoutPosition> parseTurnoutState(std::string_view name) noexcept;

/**
 * @brief Indique si une pièce du catalogue est un aiguillage commandable.
 * @param piece Définition validée.
 * @return Vrai pour la famille turnout à deux états.
 */
[[nodiscard]] bool isTurnout(const CatalogPiece &piece) noexcept;

/**
 * @brief Courbe de course des lames : accélération jusqu'à la butée puis petit rebond.
 * @param progress Avancement linéaire de la transition, borné à [0, 1].
 * @return Course affichée dans [0, 1], jamais au-delà de la butée ; 0 et 1 aux extrémités.
 */
[[nodiscard]] double turnoutTravel(double progress) noexcept;

/**
 * @brief Calcule la position monde du boîtier de manœuvre d'un aiguillage posé.
 * @param piece Définition d'aiguillage validée.
 * @param pose Pose de l'instance.
 * @return Centre du boîtier au sol, ou absence pour une pièce qui n'est pas un aiguillage.
 */
[[nodiscard]] std::optional<RailPoint> turnoutLeverPoint(const CatalogPiece &piece, RailPose pose);

/**
 * @brief Recherche le levier d'aiguillage visé par un rayon de pointeur, chacun à sa hauteur.
 *
 * Le rayon est intersecté avec le plan de l'altitude de chaque aiguillage : le levier d'un
 * aiguillage posé en hauteur est trouvé là où il apparaît à l'écran. À distance égale, le levier
 * le plus haut (le plus proche de la caméra) l'emporte, puis le dernier posé.
 * @param catalog Catalogue des pièces.
 * @param rails Rails posés.
 * @param ray Rayon de visée du pointeur.
 * @param radius Rayon de la zone de clic autour de chaque levier, en unités du monde.
 * @return Aiguillage dont le levier est le plus proche à moins de radius, ou absence.
 */
[[nodiscard]] std::optional<core::InstanceId>
turnoutLeverAlong(const RailCatalog &catalog, const PlacedRailList &rails, const core::Ray &ray,
                  double radius = kTurnoutLeverPickRadius);

/**
 * @brief Positions commandées des aiguillages posés et transitions de leurs lames.
 *
 * Seules les instances qui ne sont pas au repos sur l'état initial du catalogue (voie directe)
 * sont mémorisées : une instance absente est en voie directe. L'état est indexé par
 * l'identifiant persistant : un déplacement le conserve, une copie collée (nouvel identifiant)
 * repart de l'état initial, une suppression l'oublie. Le temps avance par pas fixes.
 */
class TurnoutBoard {
public:
    /**
     * @brief Retourne la position commandée d'une instance.
     * @param rail Instance posée.
     * @return Position commandée ; voie directe pour une instance inconnue ou fixe.
     */
    [[nodiscard]] TurnoutPosition position(core::InstanceId rail) const noexcept;

    /**
     * @brief Retourne l'état de route à emprunter en entrant par la pointe d'une pièce.
     *
     * Pendant une transition, c'est déjà l'état commandé : la bascule n'est acceptée que si
     * aucun train n'est assez proche pour atteindre les lames avant la fin du mouvement.
     * @param rail Instance posée.
     * @param piece Définition de l'instance.
     * @return Nom d'état d'aiguillage, ou état initial du catalogue pour une pièce fixe.
     */
    [[nodiscard]] std::string_view routeState(core::InstanceId rail,
                                              const CatalogPiece &piece) const noexcept;

    /**
     * @brief Indique si les lames d'une instance sont en mouvement.
     * @param rail Instance posée.
     * @return Vrai pendant une transition.
     */
    [[nodiscard]] bool moving(core::InstanceId rail) const noexcept;

    /**
     * @brief Retourne le poids de la pose déviée (diverging_model) dans le mécanisme affiché.
     * @param rail Instance posée.
     * @return 0 pour la voie directe, 1 pour la voie déviée, entre les deux en transition.
     */
    [[nodiscard]] double blend(core::InstanceId rail) const noexcept;

    /**
     * @brief Retourne le poids de la troisième pose (diverging_right_model) d'un aiguillage
     *        triple dans le mécanisme affiché.
     * @param rail Instance posée.
     * @return 1 en position droite, 0 ailleurs, entre les deux en transition ; toujours 0 pour
     *         un aiguillage à deux positions.
     */
    [[nodiscard]] double blendRight(core::InstanceId rail) const noexcept;

    /**
     * @brief Retourne le poids de la quatrième pose (diverging_far_model) d'une pièce en réseau
     *        dans le mécanisme affiché (N6).
     * @param rail Instance posée.
     * @return 1 en position diverging_far, 0 ailleurs, entre les deux en transition ; toujours 0
     *         pour une pièce sans cette position.
     */
    [[nodiscard]] double blendFar(core::InstanceId rail) const noexcept;

    /**
     * @brief Bascule un aiguillage à la demande du joueur.
     * @param rail Instance visée.
     * @param catalog Catalogue des pièces.
     * @param rails Rails posés.
     * @param occupied Pièces occupées par un train (marges comprises).
     * @return Nouvelle position commandée, ou motif du refus sans aucun effet.
     */
    [[nodiscard]] std::expected<TurnoutPosition, TurnoutSwitchError>
    toggle(core::InstanceId rail, const RailCatalog &catalog, const PlacedRailList &rails,
           std::span<const core::InstanceId> occupied);

    /**
     * @brief Rétablit la position d'un aiguillage chargé, au repos et sans transition (P7.A).
     *
     * Aucun contrôle d'occupation : l'appelant restaure un circuit entier, train compris.
     * @param rail Instance d'aiguillage.
     * @param position Position commandée, posée lames au repos.
     * @return Aucun (void).
     */
    void restore(core::InstanceId rail, TurnoutPosition position);

    /**
     * @brief Fait avancer les transitions en cours.
     * @param seconds Durée écoulée en secondes ; une valeur non finie ou négative est ignorée.
     * @return Aucun (void).
     */
    void advance(double seconds) noexcept;

    /**
     * @brief Oublie les instances retirées du circuit et les états revenus au repos initial.
     * @param rails Rails posés actuellement.
     * @return Aucun (void).
     */
    void retain(const PlacedRailList &rails);

    /**
     * @brief Expose les états mémorisés, dans l'ordre de leur première commande.
     * @param none Aucun paramètre.
     * @return Vue valable jusqu'à la prochaine modification.
     */
    [[nodiscard]] std::span<const TurnoutState> states() const noexcept;

    /**
     * @brief Remet tous les aiguillages à l'état initial, sans transition.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear() noexcept;

private:
    /**
     * @brief Recherche l'état mémorisé d'une instance.
     * @param rail Instance posée.
     * @return Pointeur non propriétaire, ou nullptr si l'instance est au repos initial.
     */
    [[nodiscard]] const TurnoutState *find(core::InstanceId rail) const noexcept;

    /**
     * @brief Commande une position et démarre la transition des lames.
     * @param rail Instance concernée, au repos.
     * @param position Nouvelle position commandée, différente de l'actuelle.
     * @return Aucun (void).
     */
    void command(core::InstanceId rail, TurnoutPosition position);

    /** @brief États des aiguillages hors repos initial, sans doublon. */
    std::vector<TurnoutState> states_;
};

} // namespace tinytracks::railway
