/**
 * @file turnout_animator.cpp
 * @brief Implémente la pose des aiguillages par mélange des sommets de leurs deux GLB statiques.
 */
#include "rendering/turnout_animator.hpp"

#include "rendering/vertex_blend.hpp"

#include <cmath>
#include <cstddef>
#include <span>

namespace {

/** @brief Écart de mélange en dessous duquel la pose déjà envoyée au GPU est réutilisée. */
constexpr double kBlendEpsilon{1e-4};

/**
 * @brief Expose les positions d'un maillage sous forme de vue.
 * @param mesh Maillage dont les sommets sont conservés côté processeur.
 * @return Vue sur vertexCount x 3 valeurs, vide sans sommets.
 */
std::span<float> positionsOf(const Mesh &mesh) noexcept {
    if (mesh.vertices == nullptr || mesh.vertexCount <= 0) {
        return {};
    }
    return {mesh.vertices, static_cast<std::size_t>(mesh.vertexCount) * 3};
}

/**
 * @brief Expose les normales d'un maillage sous forme de vue.
 * @param mesh Maillage dont les normales sont conservées côté processeur.
 * @return Vue sur vertexCount x 3 valeurs, vide sans normales.
 */
std::span<float> normalsOf(const Mesh &mesh) noexcept {
    if (mesh.normals == nullptr || mesh.vertexCount <= 0) {
        return {};
    }
    return {mesh.normals, static_cast<std::size_t>(mesh.vertexCount) * 3};
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Prépare l'animation d'un type d'aiguillage.
 * @param id Identifiant du type dans le catalogue.
 * @param straight Modèle statique en voie directe, déjà chargé.
 * @param diverging Modèle statique en voie déviée, déjà chargé.
 * @param straightPath Chemin du GLB en voie directe, rechargé comme copie de travail.
 * @return Vrai si les deux poses sont compatibles et la copie de travail chargée.
 */
bool TurnoutAnimator::add(const std::string &id, const Model &straight, const Model &diverging,
                          const std::string &straightPath) {
    if (straight.meshCount <= 0 || straight.meshCount != diverging.meshCount) {
        return false;
    }
    Entry entry;
    for (int index = 0; index < straight.meshCount; ++index) {
        const Mesh &from = straight.meshes[index];
        const Mesh &to = diverging.meshes[index];
        const auto fromPositions = positionsOf(from);
        const auto toPositions = positionsOf(to);
        if (from.vertexCount != to.vertexCount || from.triangleCount != to.triangleCount ||
            fromPositions.empty() || toPositions.empty()) {
            return false;
        }
        if (!posesDiffer(fromPositions, toPositions)) {
            continue;
        }
        const auto fromNormals = normalsOf(from);
        const auto toNormals = normalsOf(to);
        if (fromNormals.empty() || toNormals.empty()) {
            return false;
        }
        entry.meshes.push_back({index,
                                {fromPositions.begin(), fromPositions.end()},
                                {toPositions.begin(), toPositions.end()},
                                {fromNormals.begin(), fromNormals.end()},
                                {toNormals.begin(), toNormals.end()}});
    }
    if (entry.meshes.empty()) {
        return false;
    }
    entry.work = std::make_unique<RaylibModel>();
    if (!entry.work->load(straightPath)) {
        return false;
    }
    Model &work = entry.work->editableModel();
    if (work.meshCount != straight.meshCount) {
        return false;
    }
    for (const auto &moving : entry.meshes) {
        const Mesh &mesh = work.meshes[moving.index];
        if (positionsOf(mesh).size() != moving.fromPositions.size() ||
            normalsOf(mesh).size() != moving.fromNormals.size()) {
            return false;
        }
    }
    entries_.insert_or_assign(id, std::move(entry));
    return true;
}

/**
 * @brief Pose la copie de travail d'un type et la retourne pour un dessin immédiat.
 * @param id Identifiant du type.
 * @param blend Mélange des deux poses, de 0 (voie directe) à 1 (voie déviée).
 * @return Modèle valable jusqu'au prochain appel, ou nullptr si le type n'est pas animé.
 */
const Model *TurnoutAnimator::pose(std::string_view id, double blend) {
    const auto found = entries_.find(id);
    if (found == entries_.end() || !found->second.work || !std::isfinite(blend)) {
        return nullptr;
    }
    Entry &entry = found->second;
    Model &work = entry.work->editableModel();
    if (std::abs(entry.applied - blend) > kBlendEpsilon) {
        for (const auto &moving : entry.meshes) {
            Mesh &mesh = work.meshes[moving.index];
            const auto positions = positionsOf(mesh);
            const auto normals = normalsOf(mesh);
            if (!blendPositions(moving.fromPositions, moving.toPositions, blend, positions) ||
                !blendNormals(moving.fromNormals, moving.toNormals, blend, normals)) {
                return nullptr;
            }
            // Tampons 0 (positions) et 2 (normales) de Raylib : mise à jour immédiate, avant le
            // dessin de cette instance ; l'instance suivante peut réécrire une autre pose.
            const auto bytes = static_cast<int>(positions.size() * sizeof(float));
            UpdateMeshBuffer(mesh, 0, mesh.vertices, bytes, 0);
            UpdateMeshBuffer(mesh, 2, mesh.normals, bytes, 0);
        }
        entry.applied = blend;
    }
    return &work;
}

/**
 * @brief Libère toutes les copies de travail ; à appeler avant CloseWindow.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void TurnoutAnimator::release() noexcept {
    entries_.clear();
}

} // namespace tinytracks::rendering
