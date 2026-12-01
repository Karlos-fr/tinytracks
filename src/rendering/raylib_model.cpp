/**
 * @file raylib_model.cpp
 * @brief Importe les GLB statiques et libère leurs allocations selon l'état du contexte.
 */
#include "raylib_model.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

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
 * @brief Charge un modèle statique original et restaure les facteurs émissifs uniformes.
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
    // Raylib 6.0 réserve le matériau 0 et ne lit emissiveFactor qu'avec une texture émissive.
    const auto materials = metadata->value("materials", nlohmann::json::array());
    if (static_cast<std::size_t>(model_.materialCount) != materials.size() + 1) {
        UnloadModel(model_);
        model_ = {};
        return std::unexpected(ResourceError::LoadFailed);
    }
    for (std::size_t i = 0; i < materials.size(); ++i) {
        if (materials[i].contains("emissiveFactor")) {
            const auto &factor = materials[i]["emissiveFactor"];
            model_.materials[i + 1].maps[MATERIAL_MAP_EMISSION].color = {
                static_cast<unsigned char>(std::lround(factor[0].get<double>() * 255.0)),
                static_cast<unsigned char>(std::lround(factor[1].get<double>() * 255.0)),
                static_cast<unsigned char>(std::lround(factor[2].get<double>() * 255.0)), 255};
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
