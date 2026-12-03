/**
 * @file shadow_fit.hpp
 * @brief Cadre la projection orthographique du soleil sur la zone visible, alignée sur les texels.
 *
 * Calcul pur, sans Raylib ni OpenGL, testé sans GPU. Les unités sont celles du monde (X/Z au
 * sol, Y vers le haut). La base du repère du soleil ne dépend que de sa direction : un
 * déplacement de la caméra ne fait que translater l'emprise, dont les bornes sont arrondies à la
 * grille des texels pour que les bords des ombres ne scintillent pas.
 */
#pragma once

#include "core/geometry.hpp"
#include "rendering/camera.hpp"

#include <array>
#include <optional>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Données nécessaires au cadrage de la carte d'ombre d'une image. */
struct ShadowFitInput {
    /** @brief Caméra orthographique de l'image (position, cible, hauteur visible). */
    CameraView camera{};
    /** @brief Rapport largeur / hauteur de l'image, strictement positif. */
    double aspect{1.0};
    /** @brief Direction normalisée vers le soleil (composante Y strictement positive). */
    core::Vec3 towardSun{0.0, 1.0, 0.0};
    /** @brief Hauteur maximale des receveurs visibles à couvrir (toit des véhicules), en unités. */
    double receiverTop{1.6};
    /** @brief Coin minimal de la boîte englobant tout ce qui peut projeter une ombre. */
    core::Vec3 sceneMin{};
    /** @brief Coin maximal de la boîte englobant tout ce qui peut projeter une ombre. */
    core::Vec3 sceneMax{};
    /** @brief Côté de la carte d'ombre carrée, en texels (pair et strictement positif). */
    int mapSize{2048};
    /** @brief Marge ajoutée autour de l'emprise visible, en unités du monde. */
    double margin{0.5};
};

/** @brief Projection du soleil obtenue pour une image. */
struct ShadowFrustum {
    /**
     * @brief Matrice vue × projection, en colonnes (convention OpenGL : indice colonne × 4 +
     *        ligne), qui envoie un point du monde dans le cube normalisé [-1, 1]³.
     */
    std::array<double, 16> viewProjection{};
    /** @brief Borne gauche de l'emprise dans le repère du soleil, en unités du monde. */
    double left{};
    /** @brief Borne droite de l'emprise dans le repère du soleil, en unités du monde. */
    double right{};
    /** @brief Borne basse de l'emprise dans le repère du soleil, en unités du monde. */
    double bottom{};
    /** @brief Borne haute de l'emprise dans le repère du soleil, en unités du monde. */
    double top{};
    /** @brief Distance du plan proche le long de la direction du soleil, en unités du monde. */
    double nearDepth{};
    /** @brief Distance du plan lointain le long de la direction du soleil, en unités du monde. */
    double farDepth{};
    /** @brief Côté d'un texel de la carte, en unités du monde. */
    double texelSize{};
};

/**
 * @brief Arrondit une étendue au palier géométrique supérieur (quatre paliers par octave).
 *
 * L'étendue de la carte ne change donc que par sauts de 19 % lors d'un zoom, et pas du tout
 * lors d'un déplacement : la taille des texels reste stable.
 * @param extent Étendue brute en unités du monde, strictement positive et finie.
 * @return Palier supérieur ou égal, ou 0 si l'entrée est invalide.
 */
[[nodiscard]] double quantizeShadowExtent(double extent) noexcept;

/**
 * @brief Cadre la carte d'ombre sur la zone visible, intersectée avec la scène.
 *
 * Les coins de l'écran sont projetés sur les plans Y = 0 et Y = receiverTop ; l'emprise carrée
 * qui les contient (ou celle de la scène si elle est plus petite) est centrée puis alignée sur
 * les texels. La profondeur couvre les receveurs visibles et tout projeteur situé entre eux et
 * le soleil jusqu'au haut de la scène.
 * @param input Caméra, soleil, scène et taille de carte.
 * @return Projection du soleil, ou absence si une entrée est invalide ou dégénérée.
 */
[[nodiscard]] std::optional<ShadowFrustum> fitShadowFrustum(const ShadowFitInput &input) noexcept;

/**
 * @brief Projette un point du monde dans le cube normalisé de la carte d'ombre ; le shader fait
 *        ce calcul lui-même, cette fonction sert aux tests et à l'inspection du cadrage.
 * @param frustum Projection du soleil.
 * @param world Point du monde.
 * @return Coordonnées normalisées : x et y dans [-1, 1] sur la carte, z de -1 (proche) à 1.
 */
[[nodiscard]] core::Vec3 projectToShadowMap(const ShadowFrustum &frustum,
                                            core::Vec3 world) noexcept;

/**
 * @brief Convertit un biais de profondeur exprimé en unités du monde dans l'espace [0, 1].
 * @param frustum Projection du soleil dont on lit la plage de profondeur.
 * @param worldBias Biais le long de la direction du soleil, en unités du monde.
 * @return Biais dans l'espace de profondeur de la carte, positif.
 */
[[nodiscard]] double depthBiasFor(const ShadowFrustum &frustum, double worldBias) noexcept;

/**
 * @brief Choisit le décalage le long de la normale contre l'acné, selon la taille des texels.
 * @param frustum Projection du soleil dont on lit la taille des texels.
 * @param minimumOffset Décalage minimal en unités du monde (valeur de la recherche : 0,02).
 * @return Le plus grand de minimumOffset et d'un texel et demi, en unités du monde.
 */
[[nodiscard]] double normalOffsetFor(const ShadowFrustum &frustum, double minimumOffset) noexcept;

} // namespace tinytracks::rendering
