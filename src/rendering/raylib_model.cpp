/**
 * @file raylib_model.cpp
 * @brief Importe les GLB statiques et libère leurs allocations selon l'état du contexte.
 */
#include "raylib_model.hpp"

#include "rendering/flat_normals.hpp"
#include "rendering/material_factors.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <vector>

namespace {

/**
 * @brief Décode un entier non signé little-endian du conteneur GLB.
 * @param bytes Adresse de quatre octets accessibles.
 * @return Entier décodé.
 */
std::uint32_t littleEndian(const unsigned char *bytes) noexcept {
    return std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8U) |
           (std::uint32_t(bytes[2]) << 16U) | (std::uint32_t(bytes[3]) << 24U);
}

/**
 * @brief Lit les métadonnées d'un GLB original dans le sous-ensemble supporté.
 * @param path Chemin d'un fichier de confiance, jamais issu d'une sauvegarde importée.
 * @return Document JSON validé superficiellement ou absence de valeur.
 */
std::optional<nlohmann::json> readMetadata(const std::string &path) {
    if (!path.ends_with(".glb") || !FileExists(path.c_str())) {
        return std::nullopt;
    }
    const int sizeLimit = 32 * 1024 * 1024;
    const int size = GetFileLength(path.c_str());
    if (size < 20 || size > sizeLimit) {
        return std::nullopt;
    }
    int length = 0;
    const std::unique_ptr<unsigned char, decltype(&UnloadFileData)> bytes(
        LoadFileData(path.c_str(), &length), UnloadFileData);
    if (!bytes || length != size || littleEndian(bytes.get()) != 0x46546C67U ||
        littleEndian(bytes.get() + 4) != 2 ||
        littleEndian(bytes.get() + 8) != std::uint32_t(size) ||
        littleEndian(bytes.get() + 16) != 0x4E4F534AU) {
        return std::nullopt;
    }
    const auto jsonSize = littleEndian(bytes.get() + 12);
    if (jsonSize > std::uint32_t(size - 20)) {
        return std::nullopt;
    }
    auto data =
        nlohmann::json::parse(bytes.get() + 20, bytes.get() + 20 + jsonSize, nullptr, false);
    if (!data.is_object() || !data.contains("meshes") || !data["meshes"].is_array() ||
        data["meshes"].empty() || data["meshes"].size() > 4096 || !data.contains("buffers") ||
        !data["buffers"].is_array() || data["buffers"].size() != 1 ||
        !data["buffers"][0].is_object() || data["buffers"][0].contains("uri")) {
        return std::nullopt;
    }
    // La libération sans contexte repose sur l'absence de textures et d'animations propres.
    for (const auto *key :
         {"textures", "images", "skins", "animations", "extensionsUsed", "extensionsRequired"}) {
        if (data.contains(key) && (!data[key].is_array() || !data[key].empty())) {
            return std::nullopt;
        }
    }
    if (data.contains("materials") && !data["materials"].is_array()) {
        return std::nullopt;
    }
    for (const auto &material : data.value("materials", nlohmann::json::array())) {
        if (!material.is_object()) {
            return std::nullopt;
        }
        if (material.contains("emissiveFactor")) {
            const auto &factor = material["emissiveFactor"];
            if (!factor.is_array() || factor.size() != 3) {
                return std::nullopt;
            }
            for (const auto &value : factor) {
                if (!value.is_number() || value.get<double>() < 0.0 || value.get<double>() > 1.0) {
                    return std::nullopt;
                }
            }
        }
    }
    return data;
}

/**
 * @brief Libère les allocations CPU d'un modèle statique sans appeler OpenGL.
 * @param model Modèle dont le contexte a déjà été perdu ou détruit.
 * @return Aucun (void).
 */
void freeCpuModel(Model &model) noexcept {
    // Structure vérifiée dans UnloadMesh/UnloadModel du commit Raylib épinglé.
    for (int i = 0; i < model.meshCount; ++i) {
        const auto &mesh = model.meshes[i];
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
 * Correctif de chargement : les GLB du matériel roulant n'ont pas de normales, et les traverses
 * et coussinets des rails ont des normales lissées par-dessus leurs arêtes. La correction
 * durable, l'export de normales justes par les générateurs de art/, sera faite séparément.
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

/** @brief Implémentation de ressources du backend graphique. */
namespace tinytracks::rendering {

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
 * @return Succès ou erreur stable.
 */
std::expected<void, ResourceError> RaylibModel::load(std::string_view path) {
    if (!IsWindowReady()) {
        return std::unexpected(ResourceError::ContextUnavailable);
    }
    if (model_.meshes || model_.materials || path.empty() ||
        path.find('\0') != std::string_view::npos) {
        return std::unexpected(ResourceError::InvalidDescriptor);
    }
    const std::string owned(path);
    const auto metadata = readMetadata(owned);
    if (!metadata) {
        return std::unexpected(ResourceError::LoadFailed);
    }
    model_ = LoadModel(owned.c_str());
    if (model_.meshCount <= 0 || !model_.meshes || !model_.materials || !model_.meshMaterial ||
        !IsModelValid(model_) || model_.skeleton.boneCount != 0) {
        UnloadModel(model_);
        model_ = {};
        return std::unexpected(ResourceError::LoadFailed);
    }
    // Raylib 6.0 réserve le matériau 0 et ne lit metallicFactor, roughnessFactor et
    // emissiveFactor qu'avec une texture correspondante : le matériau glTF i devient
    // materials[i + 1], dont on renseigne les cartes à partir des facteurs relus.
    const auto factors = readMaterialFactors(*metadata);
    if (!factors || static_cast<std::size_t>(model_.materialCount) != factors->size() + 1) {
        UnloadModel(model_);
        model_ = {};
        return std::unexpected(ResourceError::LoadFailed);
    }
    model_.materials[0].maps[MATERIAL_MAP_METALNESS].value = 0.0F;
    model_.materials[0].maps[MATERIAL_MAP_ROUGHNESS].value = 0.6F;
    for (std::size_t i = 0; i < factors->size(); ++i) {
        const auto &source = (*factors)[i];
        MaterialMap *maps = model_.materials[i + 1].maps;
        maps[MATERIAL_MAP_METALNESS].value = source.metallic;
        maps[MATERIAL_MAP_ROUGHNESS].value = source.roughness;
        const auto channel = [&source](std::size_t index) {
            return static_cast<unsigned char>(std::lround(source.emissive[index] * 255.0F));
        };
        maps[MATERIAL_MAP_EMISSION].color = {channel(0), channel(1), channel(2), 255};
    }
    // L'éclairage stylisé exige des normales : plates si absentes ou lissées à tort.
    for (int index = 0; index < model_.meshCount; ++index) {
        const int material = model_.meshMaterial[index];
        const bool faceted = material > 0 &&
                             static_cast<std::size_t>(material) <= factors->size() &&
                             (*factors)[static_cast<std::size_t>(material) - 1].facetedNormals;
        if ((model_.meshes[index].normals == nullptr || faceted) &&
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
 * @brief Abandonne les handles GPU perdus et libère les allocations CPU.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void RaylibModel::abandonContext() noexcept {
    freeCpuModel(model_);
}

/**
 * @brief Charge une ressource unique sans propager de modèle invalide.
 * @param path Chemin d'un GLB statique de confiance.
 * @return Ressource valide ou erreur.
 */
std::expected<std::unique_ptr<IResource>, ResourceError>
RaylibModelLoader::load(std::string_view path) {
    auto result = std::make_unique<RaylibModel>();
    const auto loaded = result->load(path);
    if (!loaded) {
        return std::unexpected(loaded.error());
    }
    return result;
}

} // namespace tinytracks::rendering
