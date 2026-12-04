/**
 * @file vertex_blend.cpp
 * @brief Implémente le mélange des positions et normales de deux poses d'un maillage.
 */
#include "rendering/vertex_blend.hpp"

#include "core/math_utils.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

/**
 * @brief Borne un mélange à [0, 1], zéro pour une valeur non finie.
 * @param amount Mélange demandé.
 * @return Mélange simple précision utilisable.
 */
float clampAmount(double amount) noexcept {
    return static_cast<float>(tinytracks::core::clamp01(amount));
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Indique si deux poses d'un maillage diffèrent, donc s'il est mobile.
 * @param from Positions XYZ de la première pose.
 * @param to Positions XYZ de la seconde pose, même taille.
 * @param tolerance Écart absolu en dessous duquel deux coordonnées sont égales.
 * @return Vrai si une coordonnée diffère de plus de tolerance ; faux si les tailles diffèrent.
 */
bool posesDiffer(std::span<const float> from, std::span<const float> to, float tolerance) noexcept {
    if (from.size() != to.size()) {
        return false;
    }
    for (std::size_t index = 0; index < from.size(); ++index) {
        if (std::abs(from[index] - to[index]) > tolerance) {
            return true;
        }
    }
    return false;
}

/**
 * @brief Interpole linéairement deux poses de positions.
 * @param from Positions XYZ de la pose de départ (voie directe).
 * @param to Positions XYZ de la pose d'arrivée (voie déviée), même taille.
 * @param amount Mélange, borné à [0, 1] : 0 donne from, 1 donne to.
 * @param out Destination, même taille ; non modifiée si les tailles diffèrent.
 * @return Vrai si out a été écrit.
 */
bool blendPositions(std::span<const float> from, std::span<const float> to, double amount,
                    std::span<float> out) noexcept {
    if (from.size() != to.size() || out.size() != from.size()) {
        return false;
    }
    const float t = clampAmount(amount);
    for (std::size_t index = 0; index < from.size(); ++index) {
        out[index] = std::lerp(from[index], to[index], t);
    }
    return true;
}

/**
 * @brief Interpole deux poses de normales puis renormalise chaque normale.
 * @param from Normales XYZ unitaires de la pose de départ (taille multiple de 3).
 * @param to Normales XYZ unitaires de la pose d'arrivée, même taille.
 * @param amount Mélange, borné à [0, 1].
 * @param out Destination, même taille ; non modifiée si les tailles diffèrent.
 * @return Vrai si out a été écrit.
 */
bool blendNormals(std::span<const float> from, std::span<const float> to, double amount,
                  std::span<float> out) noexcept {
    if (from.size() != to.size() || out.size() != from.size() || from.size() % 3 != 0) {
        return false;
    }
    const float t = clampAmount(amount);
    for (std::size_t index = 0; index < from.size(); index += 3) {
        const float x = std::lerp(from[index], to[index], t);
        const float y = std::lerp(from[index + 1], to[index + 1], t);
        const float z = std::lerp(from[index + 2], to[index + 2], t);
        const float length = std::sqrt(x * x + y * y + z * z);
        if (length < 1e-6F) {
            // Normales opposées à mi-course : on garde celle de la pose la plus proche.
            const auto &nearest = t < 0.5F ? from : to;
            out[index] = nearest[index];
            out[index + 1] = nearest[index + 1];
            out[index + 2] = nearest[index + 2];
            continue;
        }
        out[index] = x / length;
        out[index + 1] = y / length;
        out[index + 2] = z / length;
    }
    return true;
}

/**
 * @brief Ajoute à une pose déjà mélangée l'écart d'une troisième pose (aiguillage triple).
 * @param from Valeurs XYZ de la pose de départ (voie directe).
 * @param third Valeurs XYZ de la troisième pose, même taille.
 * @param amount Poids de la troisième pose, borné à [0, 1].
 * @param normalize Vrai pour des normales, renormalisées après l'ajout.
 * @param out Pose mélangée à compléter, même taille ; non modifiée si les tailles diffèrent.
 * @return Vrai si out a été écrit.
 */
bool addThirdPose(std::span<const float> from, std::span<const float> third, double amount,
                  bool normalize, std::span<float> out) noexcept {
    if (from.size() != third.size() || out.size() != from.size() || from.size() % 3 != 0) {
        return false;
    }
    const float t = clampAmount(amount);
    for (std::size_t index = 0; index < from.size(); index += 3) {
        float x = out[index] + t * (third[index] - from[index]);
        float y = out[index + 1] + t * (third[index + 1] - from[index + 1]);
        float z = out[index + 2] + t * (third[index + 2] - from[index + 2]);
        if (normalize) {
            const float length = std::sqrt(x * x + y * y + z * z);
            if (length < 1e-6F) {
                // Normale dégénérée : celle de la troisième pose, la plus récente du mélange.
                x = third[index];
                y = third[index + 1];
                z = third[index + 2];
            } else {
                x /= length;
                y /= length;
                z /= length;
            }
        }
        out[index] = x;
        out[index + 1] = y;
        out[index + 2] = z;
    }
    return true;
}

} // namespace tinytracks::rendering
