/**
 * @file view_volume.hpp
 * @brief Volume vu par une passe de rendu (caméra ou soleil) et test des sphères englobantes,
 *        pour ne pas dessiner ce qui tomberait entièrement hors de l'image (N1.5). Calcul pur,
 *        sans Raylib.
 *
 * Le volume est celui du découpage d'OpenGL : -w ≤ x, y, z ≤ w après la matrice vue ×
 * projection. Un objet dont la sphère est hors d'un des six plans ne produirait aucun fragment :
 * l'écarter laisse l'image (ou la carte d'ombre) identique. Le test garde une marge relative
 * pour rester prudent face aux arrondis.
 */
#pragma once

#include "rendering/instance_data.hpp"
#include "rendering/toy_look.hpp"

#include <array>
#include <cstddef>
#include <span>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Sphère englobante, en unités du repère considéré. */
struct BoundingSphere {
    /** @brief Centre X. */
    float x{};
    /** @brief Centre Y. */
    float y{};
    /** @brief Centre Z. */
    float z{};
    /** @brief Rayon, positif ou nul. */
    float radius{};
};

/** @brief Six plans du volume de découpage, chacun (a, b, c, d) avec a·x + b·y + c·z + d ≥ 0. */
class ViewVolume {
public:
    /**
     * @brief Construit un volume qui contient tout (aucun objet écarté).
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    ViewVolume() = default;

    /**
     * @brief Construit le volume d'une matrice vue × projection.
     * @param viewProjection Matrice en colonnes qui envoie le monde dans l'espace de découpage.
     * @return Aucun (constructeur).
     */
    explicit ViewVolume(const ColumnMatrix &viewProjection) noexcept;

    /**
     * @brief Indique si une sphère du monde peut produire un fragment dans le volume.
     * @param sphere Sphère dans le repère du monde.
     * @return Faux seulement si la sphère est entièrement hors d'un plan, marge comprise ; vrai
     *         pour un volume qui contient tout ou une valeur non finie.
     */
    [[nodiscard]] bool mayContain(const BoundingSphere &sphere) const noexcept;

private:
    /** @brief Plans normalisés (normale unitaire), dans l'ordre gauche, droite, bas, haut, près, loin. */
    std::array<std::array<float, 4>, 6> planes_{};
    /** @brief Faux pour le volume par défaut, qui contient tout. */
    bool bounded_{};
};

/**
 * @brief Sphère qui englobe une boîte alignée sur les axes.
 * @param minimum Coin minimal (x, y, z).
 * @param maximum Coin maximal (x, y, z).
 * @return Sphère centrée sur la boîte, de rayon la demi-diagonale.
 */
[[nodiscard]] BoundingSphere sphereAroundBox(const std::array<float, 3> &minimum,
                                             const std::array<float, 3> &maximum) noexcept;

/**
 * @brief Place une sphère locale dans le monde par une matrice affine.
 * @param local Sphère dans le repère du modèle.
 * @param model Matrice du modèle, en colonnes.
 * @return Sphère du monde : centre transformé, rayon multiplié par l'allongement maximal de la
 *         matrice (plus longue colonne si les axes sont orthogonaux, norme de Frobenius sinon),
 *         donc prudent pour toute matrice affine.
 */
[[nodiscard]] BoundingSphere transformSphere(const BoundingSphere &local,
                                             const ColumnMatrix &model) noexcept;

/**
 * @brief Garde en tête de liste, dans leur ordre, les lumières locales dont la portée atteint le
 *        volume vu (N1.7) : une lumière dont la sphère de portée est hors du volume n'éclaire
 *        aucun fragment dessiné, sa contribution dans toy.fs serait nulle.
 * @param lights Lumières de l'image, réordonnées sur place (les retenues d'abord).
 * @param volume Volume vu par la passe de scène.
 * @return Nombre de lumières retenues, en tête de lights.
 */
[[nodiscard]] std::size_t keepLightsInView(std::span<LocalLight> lights,
                                           const ViewVolume &volume) noexcept;

} // namespace tinytracks::rendering
