/**
 * @file raylib_model.cpp
 * @brief Importe les GLB statiques et libère leurs allocations selon l'état du contexte.
 */
#include "raylib_model.hpp"

#include "rendering/flat_normals.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

/**
 * @brief Fichier confié à l'importeur de Raylib pendant un appel à LoadModel.
 *
 * Raylib n'accepte qu'un rappel C sans contexte (SetLoadFileDataCallback) : cet état, propre au
 * fil principal (seul à appeler Raylib), n'est renseigné que pendant LoadModel, par
 * ModelFileHandoff.
 */
struct PendingModelFile {
    /** @brief Chemin attendu par le rappel, tel que passé à LoadModel. */
    const std::string *path{};
    /** @brief Contenu du fichier, non possédé. */
    std::string_view bytes;
};

/** @brief Fichier en cours d'import ; vide hors de LoadModel. */
PendingModelFile pendingModelFile{};

/**
 * @brief Rappel de lecture de Raylib pendant LoadModel : copie le fichier déjà lu au lieu de le
 *        relire sur le disque.
 * @param fileName Chemin demandé par Raylib.
 * @param dataSize Taille copiée, en octets (sortie, non nulle).
 * @return Copie allouée par MemAlloc (libérée par Raylib avec UnloadFileData), ou nullptr si le
 *         chemin n'est pas le fichier attendu.
 */
unsigned char *loadPendingModelFile(const char *fileName, int *dataSize) {
    *dataSize = 0;
    if (pendingModelFile.path == nullptr || fileName == nullptr ||
        *pendingModelFile.path != fileName || pendingModelFile.bytes.empty()) {
        return nullptr;
    }
    const auto size = static_cast<unsigned int>(pendingModelFile.bytes.size());
    auto *copy = static_cast<unsigned char *>(MemAlloc(size));
    if (copy == nullptr) {
        return nullptr;
    }
    std::memcpy(copy, pendingModelFile.bytes.data(), size);
    *dataSize = static_cast<int>(size);
    return copy;
}

/** @brief Installe le fichier déjà lu pour la durée d'un LoadModel, puis rend la lecture à Raylib. */
class ModelFileHandoff {
public:
    /**
     * @brief Confie un fichier lu au prochain LoadModel du fil principal.
     * @param path Chemin passé à LoadModel, vivant pendant toute la durée du transfert.
     * @param bytes Contenu du fichier, vivant pendant toute la durée du transfert.
     * @return Aucun (constructeur).
     */
    ModelFileHandoff(const std::string &path, std::string_view bytes) noexcept {
        pendingModelFile = {&path, bytes};
        SetLoadFileDataCallback(loadPendingModelFile);
    }

    /**
     * @brief Rend la lecture des fichiers à Raylib.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~ModelFileHandoff() {
        SetLoadFileDataCallback(nullptr);
        pendingModelFile = {};
    }

    /**
     * @brief Interdit la copie du transfert.
     * @param other Transfert dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    ModelFileHandoff(const ModelFileHandoff &other) = delete;

    /**
     * @brief Interdit l'affectation du transfert.
     * @param other Transfert dont l'affectation est interdite.
     * @return Référence au transfert si l'opération était disponible.
     */
    ModelFileHandoff &operator=(const ModelFileHandoff &other) = delete;
};

/**
 * @brief Lit et valide un GLB original sur le fil principal, quand il n'a pas été préchargé.
 * @param path Chemin d'un fichier de confiance, jamais issu d'une sauvegarde importée.
 * @return Document validé ou absence de valeur.
 */
std::optional<tinytracks::rendering::GlbDocument> readGlb(const std::string &path) {
    // Ni FileExists ni GetFileLength : sous Android, seul LoadFileData (fopen de Raylib redirigé
    // vers l'AAssetManager) atteint les assets de l'APK.
    if (!path.ends_with(".glb")) {
        return std::nullopt;
    }
    int size = 0;
    const std::unique_ptr<unsigned char, decltype(&UnloadFileData)> bytes(
        LoadFileData(path.c_str(), &size), UnloadFileData);
    if (!bytes || size <= 0) {
        return std::nullopt;
    }
    return tinytracks::rendering::parseGlb(
        {reinterpret_cast<const char *>(bytes.get()), static_cast<std::size_t>(size)});
}

/**
 * @brief Libère les allocations CPU d'un modèle statique sans appeler OpenGL.
 * @param model Modèle dont le contexte a déjà été perdu ou détruit.
 * @return Aucun (void).
 */
void freeCpuModel(Model &model) noexcept {
    // Structure vérifiée dans UnloadMesh/UnloadModel du commit Raylib épinglé.
    for (int i = 0; i < model.meshCount; ++i) {
        tinytracks::rendering::freeMeshCpu(model.meshes[i]);
    }
    for (int i = 0; i < model.materialCount; ++i) {
        MemFree(model.materials[i].maps);
    }
    MemFree(model.meshes);
    MemFree(model.materials);
    MemFree(model.meshMaterial);
    MemFree(model.skeleton.bones);
    MemFree(model.skeleton.bindPose);
    model = {};
}

/**
 * @brief Remplace un maillage par des triangles indépendants à normales plates.
 *
 * Comportement exigé par glTF 2.0 pour une primitive sans normales. Les GLB versionnés du jeu
 * exportent leurs normales (générateurs de art/) ; ce calcul sert aux modèles qui n'en ont pas,
 * comme le prototype facultatif pastel.glb.
 * @param mesh Maillage chargé et envoyé au GPU ; remplacé seulement en cas de succès.
 * @return Vrai si le maillage a été remplacé.
 */
bool replaceWithFlatNormals(Mesh &mesh) {
    if (mesh.vertices == nullptr || mesh.vertexCount <= 0) {
        return false;
    }
    const std::span<const float> positions(mesh.vertices,
                                           static_cast<std::size_t>(mesh.vertexCount) * 3);
    std::span<const std::uint16_t> indices;
    if (mesh.indices != nullptr && mesh.triangleCount > 0) {
        indices = {mesh.indices, static_cast<std::size_t>(mesh.triangleCount) * 3};
    }
    const auto flat = tinytracks::rendering::buildFlatTriangles(positions, indices);
    if (!flat) {
        return false;
    }
    const std::size_t bytes = flat->positions.size() * sizeof(float);
    Mesh replacement{};
    replacement.vertexCount = static_cast<int>(flat->positions.size() / 3);
    replacement.triangleCount = replacement.vertexCount / 3;
    replacement.vertices = static_cast<float *>(MemAlloc(static_cast<unsigned int>(bytes)));
    replacement.normals = static_cast<float *>(MemAlloc(static_cast<unsigned int>(bytes)));
    if (replacement.vertices == nullptr || replacement.normals == nullptr) {
        MemFree(replacement.vertices);
        MemFree(replacement.normals);
        return false;
    }
    std::memcpy(replacement.vertices, flat->positions.data(), bytes);
    std::memcpy(replacement.normals, flat->normals.data(), bytes);
    UploadMesh(&replacement, false);
    UnloadMesh(mesh);
    mesh = replacement;
    return true;
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Libère les allocations CPU d'un maillage sans appeler OpenGL, puis le remet à zéro.
 * @param mesh Maillage dont les tableaux ont été alloués par Raylib (MemAlloc).
 * @return Aucun (void).
 */
void freeMeshCpu(Mesh &mesh) noexcept {
    MemFree(mesh.vboId);
    MemFree(mesh.vertices);
    MemFree(mesh.texcoords);
    MemFree(mesh.normals);
    MemFree(mesh.colors);
    MemFree(mesh.tangents);
    MemFree(mesh.texcoords2);
    MemFree(mesh.indices);
    MemFree(mesh.boneWeights);
    MemFree(mesh.boneIndices);
    MemFree(mesh.animVertices);
    MemFree(mesh.animNormals);
    mesh = {};
}

/**
 * @brief Libère le modèle tant que son contexte reste valide.
 * @param none Aucun paramètre.
 * @return Aucun (destructeur).
 */
RaylibModel::~RaylibModel() {
    if (model_.meshes || model_.materials) {
        UnloadModel(model_);
    }
}

/**
 * @brief Charge un modèle statique original, restaure ses facteurs de matière et ses normales.
 * @param path Chemin d'un asset de confiance.
 * @param prefetched GLB déjà lu et validé pour ce chemin, ou nullptr pour le lire ici.
 * @return Succès ou erreur stable.
 */
std::expected<void, ResourceError> RaylibModel::load(std::string_view path,
                                                     const GlbDocument *prefetched) {
    if (!IsWindowReady()) {
        return std::unexpected(ResourceError::ContextUnavailable);
    }
    if (model_.meshes || model_.materials || path.empty() ||
        path.find('\0') != std::string_view::npos) {
        return std::unexpected(ResourceError::InvalidDescriptor);
    }
    const std::string owned(path);
    std::optional<GlbDocument> read;
    if (prefetched == nullptr) {
        read = readGlb(owned);
        if (!read) {
            return std::unexpected(ResourceError::LoadFailed);
        }
        prefetched = &*read;
    }
    {
        // Raylib relit le fichier dans LoadModel : il reçoit une copie des octets déjà lus.
        const ModelFileHandoff handoff(owned, prefetched->bytes);
        model_ = LoadModel(owned.c_str());
    }
    if (model_.meshCount <= 0 || !model_.meshes || !model_.materials || !model_.meshMaterial ||
        !IsModelValid(model_) || model_.skeleton.boneCount != 0) {
        UnloadModel(model_);
        model_ = {};
        return std::unexpected(ResourceError::LoadFailed);
    }
    // Raylib 6.0 réserve le matériau 0 et ne lit metallicFactor, roughnessFactor et
    // emissiveFactor qu'avec une texture correspondante : le matériau glTF i devient
    // materials[i + 1], dont on renseigne les cartes à partir des facteurs relus.
    const auto &factors = prefetched->factors;
    if (static_cast<std::size_t>(model_.materialCount) != factors.size() + 1) {
        UnloadModel(model_);
        model_ = {};
        return std::unexpected(ResourceError::LoadFailed);
    }
    model_.materials[0].maps[MATERIAL_MAP_METALNESS].value = 0.0F;
    model_.materials[0].maps[MATERIAL_MAP_ROUGHNESS].value = 0.6F;
    for (std::size_t i = 0; i < factors.size(); ++i) {
        const auto &source = factors[i];
        MaterialMap *maps = model_.materials[i + 1].maps;
        maps[MATERIAL_MAP_METALNESS].value = source.metallic;
        maps[MATERIAL_MAP_ROUGHNESS].value = source.roughness;
        const auto channel = [&source](std::size_t index) {
            return static_cast<unsigned char>(std::lround(source.emissive[index] * 255.0F));
        };
        maps[MATERIAL_MAP_EMISSION].color = {channel(0), channel(1), channel(2), 255};
    }
    // L'éclairage stylisé exige des normales : glTF 2.0 impose des normales plates si absentes.
    for (int index = 0; index < model_.meshCount; ++index) {
        if (model_.meshes[index].normals == nullptr &&
            !replaceWithFlatNormals(model_.meshes[index])) {
            UnloadModel(model_);
            model_ = {};
            return std::unexpected(ResourceError::LoadFailed);
        }
    }
    return {};
}

/**
 * @brief Consulte le modèle pendant la durée de vie de la ressource.
 * @param none Aucun paramètre.
 * @return Référence non propriétaire au modèle Raylib.
 */
const Model &RaylibModel::model() const noexcept {
    return model_;
}

/**
 * @brief Donne accès en écriture au modèle, pour l'animation par mélange de sommets.
 * @param none Aucun paramètre.
 * @return Référence non propriétaire au modèle Raylib.
 */
Model &RaylibModel::editableModel() noexcept {
    return model_;
}

/**
 * @brief Abandonne les handles GPU perdus et libère les allocations CPU.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibModel::abandonContext() noexcept {
    freeCpuModel(model_);
}

/**
 * @brief Branche le préchargeur des GLB consulté par load.
 * @param prefetcher Préchargeur non possédé, vivant tant qu'il est branché ; nullptr : lecture
 *        directe.
 * @return Aucun (void).
 */
void RaylibModelLoader::setPrefetcher(GlbPrefetcher *prefetcher) noexcept {
    prefetcher_ = prefetcher;
}

/**
 * @brief Charge une ressource unique sans propager de modèle invalide.
 * @param path Chemin d'un GLB statique de confiance.
 * @return Ressource valide ou erreur.
 */
std::expected<std::unique_ptr<IResource>, ResourceError>
RaylibModelLoader::load(std::string_view path) {
    auto result = std::make_unique<RaylibModel>();
    std::optional<GlbDocument> prefetched;
    if (prefetcher_ != nullptr) {
        prefetched = prefetcher_->take(std::string(path));
    }
    const auto loaded = result->load(path, prefetched ? &*prefetched : nullptr);
    if (!loaded) {
        return std::unexpected(loaded.error());
    }
    return result;
}

} // namespace tinytracks::rendering
