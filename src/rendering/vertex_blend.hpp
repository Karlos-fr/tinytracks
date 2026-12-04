/**
 * @file vertex_blend.hpp
 * @brief Mélange les sommets et normales de deux poses d'un même maillage (lames, tringle et
 *        levier des aiguillages), sans dépendance graphique.
 */
#pragma once

#include <span>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Indique si deux poses d'un maillage diffèrent, donc s'il est mobile.
 * @param from Positions XYZ de la première pose.
 * @param to Positions XYZ de la seconde pose, même taille.
 * @param tolerance Écart absolu en dessous duquel deux coordonnées sont égales.
 * @return Vrai si une coordonnée diffère de plus de tolerance ; faux si les tailles diffèrent.
 */
[[nodiscard]] bool posesDiffer(std::span<const float> from, std::span<const float> to,
                               float tolerance = 1e-6F) noexcept;

/**
 * @brief Interpole linéairement deux poses de positions.
 * @param from Positions XYZ de la pose de départ (voie directe).
 * @param to Positions XYZ de la pose d'arrivée (voie déviée), même taille.
 * @param amount Mélange, borné à [0, 1] : 0 donne from, 1 donne to.
 * @param out Destination, même taille ; non modifiée si les tailles diffèrent.
 * @return Vrai si out a été écrit.
 */
bool blendPositions(std::span<const float> from, std::span<const float> to, double amount,
                    std::span<float> out) noexcept;

/**
 * @brief Interpole deux poses de normales puis renormalise chaque normale.
 *
 * Une normale dégénérée (somme quasi nulle) reprend celle de la pose la plus proche.
 * @param from Normales XYZ unitaires de la pose de départ (taille multiple de 3).
 * @param to Normales XYZ unitaires de la pose d'arrivée, même taille.
 * @param amount Mélange, borné à [0, 1].
 * @param out Destination, même taille ; non modifiée si les tailles diffèrent.
 * @return Vrai si out a été écrit.
 */
bool blendNormals(std::span<const float> from, std::span<const float> to, double amount,
                  std::span<float> out) noexcept;

/**
 * @brief Ajoute à une pose déjà mélangée l'écart d'une troisième pose (aiguillage triple) :
 *        out += amount × (third − from), puis renormalise chaque triplet si demandé.
 * @param from Valeurs XYZ de la pose de départ (voie directe).
 * @param third Valeurs XYZ de la troisième pose, même taille.
 * @param amount Poids de la troisième pose, borné à [0, 1].
 * @param normalize Vrai pour des normales, renormalisées après l'ajout.
 * @param out Pose mélangée à compléter, même taille ; non modifiée si les tailles diffèrent.
 * @return Vrai si out a été écrit.
 */
bool addThirdPose(std::span<const float> from, std::span<const float> third, double amount,
                  bool normalize, std::span<float> out) noexcept;

} // namespace tinytracks::rendering
