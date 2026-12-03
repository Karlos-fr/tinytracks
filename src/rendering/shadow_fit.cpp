/**
 * @file shadow_fit.cpp
 * @brief Calcule l'emprise de la carte d'ombre du soleil, stable lors des déplacements.
 */
#include "rendering/shadow_fit.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace {

/** @brief Alias local du vecteur monde. */
using Vec3 = tinytracks::core::Vec3;

/**
 * @brief Produit scalaire de deux vecteurs.
 * @param a Premier vecteur.
 * @param b Second vecteur.
 * @return a · b.
 */
double dot(Vec3 a, Vec3 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/**
 * @brief Produit vectoriel de deux vecteurs.
 * @param a Premier vecteur.
 * @param b Second vecteur.
 * @return a × b.
 */
Vec3 cross(Vec3 a, Vec3 b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

/**
 * @brief Combine linéairement deux vecteurs.
 * @param a Vecteur de base.
 * @param b Vecteur ajouté.
 * @param scale Facteur appliqué à b.
 * @return a + b × scale.
 */
Vec3 addScaled(Vec3 a, Vec3 b, double scale) noexcept {
    return {a.x + b.x * scale, a.y + b.y * scale, a.z + b.z * scale};
}

/**
 * @brief Normalise un vecteur.
 * @param v Vecteur à normaliser.
 * @return Vecteur unitaire, ou absence si v est nul ou non fini.
 */
std::optional<Vec3> normalized(Vec3 v) noexcept {
    const double length = std::sqrt(dot(v, v));
    if (!std::isfinite(length) || length < 1e-9) {
        return std::nullopt;
    }
    return Vec3{v.x / length, v.y / length, v.z / length};
}

/**
 * @brief Vérifie qu'un vecteur ne contient que des valeurs finies.
 * @param v Vecteur à contrôler.
 * @return Vrai si les trois composantes sont finies.
 */
bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

/** @brief Base orthonormée du repère du soleil (la vue regarde vers -axisZ). */
struct SunBasis {
    /** @brief Axe horizontal de la carte. */
    Vec3 axisX{};
    /** @brief Axe vertical de la carte. */
    Vec3 axisY{};
    /** @brief Direction vers le soleil. */
    Vec3 axisZ{};
};

/** @brief Boîte alignée sur le repère du soleil : x, y sur la carte, profondeur le long du rayon. */
struct SunBox {
    /** @brief Bord gauche de l'emprise sur la carte (le long de axisX) ; +∞ tant que vide. */
    double minX{std::numeric_limits<double>::infinity()};
    /** @brief Bord droit de l'emprise sur la carte (le long de axisX) ; -∞ tant que vide. */
    double maxX{-std::numeric_limits<double>::infinity()};
    /** @brief Bord bas de l'emprise sur la carte (le long de axisY) ; +∞ tant que vide. */
    double minY{std::numeric_limits<double>::infinity()};
    /** @brief Bord haut de l'emprise sur la carte (le long de axisY) ; -∞ tant que vide. */
    double maxY{-std::numeric_limits<double>::infinity()};
    /** @brief Point le plus proche du soleil (distance le long de -axisZ) ; +∞ tant que vide. */
    double minDepth{std::numeric_limits<double>::infinity()};
    /** @brief Point le plus éloigné du soleil (distance le long de -axisZ) ; -∞ tant que vide. */
    double maxDepth{-std::numeric_limits<double>::infinity()};

    /**
     * @brief Étend la boîte à un point du monde.
     * @param basis Repère du soleil.
     * @param point Point du monde à inclure.
     * @return Aucun (void).
     */
    void include(const SunBasis &basis, Vec3 point) noexcept {
        const double x = dot(point, basis.axisX);
        const double y = dot(point, basis.axisY);
        const double depth = -dot(point, basis.axisZ);
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
        minDepth = std::min(minDepth, depth);
        maxDepth = std::max(maxDepth, depth);
    }
};

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Arrondit une étendue au palier géométrique supérieur (quatre paliers par octave).
 * @param extent Étendue brute en unités du monde, strictement positive et finie.
 * @return Palier supérieur ou égal, ou 0 si l'entrée est invalide.
 */
double quantizeShadowExtent(double extent) noexcept {
    if (!std::isfinite(extent) || extent <= 0.0) {
        return 0.0;
    }
    constexpr double kStepsPerOctave = 4.0;
    // Petite tolérance : une étendue déjà sur un palier ne monte pas au suivant par arrondi.
    const double steps = std::ceil(std::log2(extent) * kStepsPerOctave - 1e-9);
    return std::exp2(steps / kStepsPerOctave);
}

/**
 * @brief Cadre la carte d'ombre sur la zone visible, intersectée avec la scène.
 * @param input Caméra, soleil, scène et taille de carte.
 * @return Projection du soleil, ou absence si une entrée est invalide ou dégénérée.
 */
std::optional<ShadowFrustum> fitShadowFrustum(const ShadowFitInput &input) noexcept {
    const auto &camera = input.camera;
    if (!finite(camera.position) || !finite(camera.target) || !finite(input.sceneMin) ||
        !finite(input.sceneMax) || !std::isfinite(camera.verticalSize) ||
        camera.verticalSize <= 0.0 || !std::isfinite(input.aspect) || input.aspect <= 0.0 ||
        !std::isfinite(input.receiverTop) || !std::isfinite(input.margin) || input.margin < 0.0 ||
        input.mapSize < 2 || input.mapSize % 2 != 0) {
        return std::nullopt;
    }
    const auto sun = normalized(input.towardSun);
    const auto forward =
        normalized({camera.target.x - camera.position.x, camera.target.y - camera.position.y,
                    camera.target.z - camera.position.z});
    if (!sun || sun->y < 0.05 || !forward || std::abs(forward->y) < 1e-6) {
        return std::nullopt;
    }
    const auto right = normalized(cross(*forward, {0.0, 1.0, 0.0}));
    if (!right) {
        return std::nullopt;
    }
    const Vec3 up = cross(*right, *forward);
    // Base du soleil indépendante de la caméra ; repli si le soleil est au zénith.
    SunBasis basis;
    basis.axisZ = *sun;
    const auto axisX = normalized(cross({0.0, 1.0, 0.0}, basis.axisZ));
    basis.axisX = axisX ? *axisX : Vec3{1.0, 0.0, 0.0};
    basis.axisY = cross(basis.axisZ, basis.axisX);

    // Emprise visible : coins de l'écran projetés le long de l'axe de visée sur deux plans.
    const double halfHeight = camera.verticalSize * 0.5;
    const double halfWidth = halfHeight * input.aspect;
    SunBox visible;
    for (int corner = 0; corner < 8; ++corner) {
        const double sx = (corner & 1) != 0 ? halfWidth : -halfWidth;
        const double sy = (corner & 2) != 0 ? halfHeight : -halfHeight;
        const double planeY = (corner & 4) != 0 ? input.receiverTop : 0.0;
        const Vec3 origin = addScaled(addScaled(camera.position, *right, sx), up, sy);
        const double distance = (planeY - origin.y) / forward->y;
        visible.include(basis, addScaled(origin, *forward, distance));
    }
    SunBox scene;
    for (int corner = 0; corner < 8; ++corner) {
        scene.include(basis, {(corner & 1) != 0 ? input.sceneMax.x : input.sceneMin.x,
                              (corner & 2) != 0 ? input.sceneMax.y : input.sceneMin.y,
                              (corner & 4) != 0 ? input.sceneMax.z : input.sceneMin.z});
    }
    const double visibleExtent =
        std::max(visible.maxX - visible.minX, visible.maxY - visible.minY) + 2.0 * input.margin;
    const double sceneExtent = std::max(scene.maxX - scene.minX, scene.maxY - scene.minY);
    // Carré centré sur la zone visible, ou sur la scène entière quand celle-ci est plus petite.
    const bool wholeScene = sceneExtent > 0.0 && sceneExtent <= visibleExtent;
    const double extent = quantizeShadowExtent(wholeScene ? sceneExtent : visibleExtent);
    if (extent <= 0.0) {
        return std::nullopt;
    }
    const double texel = extent / static_cast<double>(input.mapSize);
    const double rawCenterX =
        wholeScene ? (scene.minX + scene.maxX) * 0.5 : (visible.minX + visible.maxX) * 0.5;
    const double rawCenterY =
        wholeScene ? (scene.minY + scene.maxY) * 0.5 : (visible.minY + visible.maxY) * 0.5;
    // Alignement sur la grille des texels : la carte glisse par texels entiers.
    const double centerX = std::round(rawCenterX / texel) * texel;
    const double centerY = std::round(rawCenterY / texel) * texel;

    ShadowFrustum frustum;
    frustum.left = centerX - extent * 0.5;
    frustum.right = centerX + extent * 0.5;
    frustum.bottom = centerY - extent * 0.5;
    frustum.top = centerY + extent * 0.5;
    frustum.texelSize = texel;
    // Un projeteur peut se trouver plus près du soleil que les receveurs visibles, jusqu'au haut
    // de la scène : la distance supplémentaire vaut la hauteur divisée par sin(hauteur solaire).
    const double casterReach = std::max(0.0, input.sceneMax.y - std::min(0.0, input.sceneMin.y)) /
                               std::max(basis.axisZ.y, 0.05);
    frustum.nearDepth = visible.minDepth - casterReach - 1.0;
    frustum.farDepth = visible.maxDepth + 1.0;

    const double width = frustum.right - frustum.left;
    const double height = frustum.top - frustum.bottom;
    const double depth = frustum.farDepth - frustum.nearDepth;
    const std::array<double, 3> rowScale{2.0 / width, 2.0 / height, -2.0 / depth};
    const std::array<double, 3> rowOffset{-(frustum.right + frustum.left) / width,
                                          -(frustum.top + frustum.bottom) / height,
                                          -(frustum.farDepth + frustum.nearDepth) / depth};
    const std::array<Vec3, 3> axes{basis.axisX, basis.axisY, basis.axisZ};
    auto &m = frustum.viewProjection;
    for (std::size_t row = 0; row < 3; ++row) {
        m[0 * 4 + row] = rowScale[row] * axes[row].x;
        m[1 * 4 + row] = rowScale[row] * axes[row].y;
        m[2 * 4 + row] = rowScale[row] * axes[row].z;
        m[3 * 4 + row] = rowOffset[row];
    }
    m[15] = 1.0;
    return frustum;
}

/**
 * @brief Projette un point du monde dans le cube normalisé de la carte d'ombre.
 * @param frustum Projection du soleil.
 * @param world Point du monde.
 * @return Coordonnées normalisées : x et y dans [-1, 1] sur la carte, z de -1 (proche) à 1.
 */
core::Vec3 projectToShadowMap(const ShadowFrustum &frustum, core::Vec3 world) noexcept {
    const auto &m = frustum.viewProjection;
    const auto row = [&m, world](std::size_t index) {
        return m[0 * 4 + index] * world.x + m[1 * 4 + index] * world.y +
               m[2 * 4 + index] * world.z + m[3 * 4 + index];
    };
    return {row(0), row(1), row(2)};
}

/**
 * @brief Convertit un biais de profondeur exprimé en unités du monde dans l'espace [0, 1].
 * @param frustum Projection du soleil dont on lit la plage de profondeur.
 * @param worldBias Biais le long de la direction du soleil, en unités du monde.
 * @return Biais dans l'espace de profondeur de la carte, positif.
 */
double depthBiasFor(const ShadowFrustum &frustum, double worldBias) noexcept {
    const double range = frustum.farDepth - frustum.nearDepth;
    if (!(range > 0.0) || !std::isfinite(worldBias)) {
        return 0.0;
    }
    return std::abs(worldBias) / range;
}

/**
 * @brief Choisit le décalage le long de la normale contre l'acné, selon la taille des texels.
 * @param frustum Projection du soleil dont on lit la taille des texels.
 * @param minimumOffset Décalage minimal en unités du monde (valeur de la recherche : 0,02).
 * @return Le plus grand de minimumOffset et d'un texel et demi, en unités du monde.
 */
double normalOffsetFor(const ShadowFrustum &frustum, double minimumOffset) noexcept {
    return std::max(minimumOffset, 1.5 * frustum.texelSize);
}

} // namespace tinytracks::rendering
