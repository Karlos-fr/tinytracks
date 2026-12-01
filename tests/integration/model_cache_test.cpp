/**
 * @file model_cache_test.cpp
 * @brief Recette graphique des deux prototypes GLB et de la recréation de contexte.
 */
#include "rendering/raylib_model.hpp"

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {

/**
 * @brief Signale une condition de recette non satisfaite.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Ouvre un contexte de recette de dimensions fixes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void openWindow() {
    InitWindow(960, 600, "TinyTracks P1.08");
    require(IsWindowReady(), "window initialization");
}

/**
 * @brief Vérifie la géométrie importée et le matériau émissif puis capture le rendu.
 * @param resource Ressource non propriétaire conservée par le cache.
 * @param screenshot Chemin de la capture PNG.
 * @return Empreinte déterministe des pixels RGBA de la scène.
 */
std::uint64_t checkModel(const tinytracks::rendering::IResource *resource,
                         const std::filesystem::path &screenshot) {
    const auto *modelResource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(resource);
    require(modelResource != nullptr, "model resource type");
    const auto &model = modelResource->model();
    require(IsModelValid(model), "GPU model validation");
    require(model.meshCount == 200 && model.materialCount == 17, "mesh/material count");
    int triangles = 0;
    int emissiveMeshes = 0;
    for (int i = 0; i < model.meshCount; ++i) {
        triangles += model.meshes[i].triangleCount;
        const int material = model.meshMaterial[i];
        require(material >= 0 && material < model.materialCount, "material reference");
        const auto color = model.materials[material].maps[MATERIAL_MAP_EMISSION].color;
        if (color.r || color.g || color.b) {
            ++emissiveMeshes;
        }
    }
    require(triangles == 12264 && emissiveMeshes == 54, "triangles/emissive metadata");
    const auto bounds = GetModelBoundingBox(model);
    require(bounds.min.x < -5.7F && bounds.max.x > 5.7F && bounds.min.y < -0.6F &&
                bounds.max.y > 1.0F,
            "model bounding box");
    const Color background{232, 235, 220, 255};
    const Camera3D camera{
        {10.0F, 13.0F, 14.0F}, {0.0F, 0.1F, 0.0F}, {0.0F, 1.0F, 0.0F}, 11.5F, CAMERA_ORTHOGRAPHIC};
    BeginDrawing();
    ClearBackground(background);
    BeginMode3D(camera);
    DrawModel(model, {}, 1.0F, WHITE);
    EndMode3D();
    EndDrawing();
    const Image image = LoadImageFromScreen();
    require(IsImageValid(image), "framebuffer capture");
    std::uint64_t hash = 14695981039346656037ULL;
    int changed = 0;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const auto color = GetImageColor(image, x, y);
            changed +=
                color.r != background.r || color.g != background.g || color.b != background.b;
            for (const auto channel : {color.r, color.g, color.b, color.a}) {
                hash = (hash ^ channel) * 1099511628211ULL;
            }
        }
    }
    const bool exported = ExportImage(image, screenshot.string().c_str());
    UnloadImage(image);
    require(changed > 50000 && exported, "visible model and PNG export");
    std::cout << "meshes=" << model.meshCount << " triangles=" << triangles
              << " emissive=" << emissiveMeshes << " pixels=" << changed << " hash=" << hash
              << '\n';
    return hash;
}

} // namespace

/**
 * @brief Recette cache, erreurs, rendu et restauration sur deux contextes natifs distincts.
 * @param argc Nombre d'arguments.
 * @param argv Chemins des GLB Pastel et Twilight, puis dossier de captures.
 * @return Zéro si toutes les vérifications passent.
 */
int main(int argc, char **argv) {
    if (argc != 4) {
        std::cerr << "Usage: model_cache_test pastel.glb twilight.glb output-directory\n";
        return 2;
    }
    const std::filesystem::path output(argv[3]);
    std::filesystem::create_directories(output);
    tinytracks::rendering::RaylibModelLoader loader;
    tinytracks::rendering::ResourceCache cache(loader);
    try {
        openWindow();
        require(!cache.acquire("missing", (output / "absent.glb").string()),
                "missing file rejected");
        require(cache.acquire("pastel", argv[1]).has_value(), "pastel load");
        require(cache.acquire("twilight", argv[2]).has_value(), "twilight load");
        const auto *original = cache.get("pastel");
        require(cache.acquire("pastel", argv[1]).has_value() && cache.get("pastel") == original,
                "cache reuse");
        require(!cache.acquire("pastel", argv[2]), "descriptor conflict");
        const auto pastel = checkModel(original, output / "pastel.png");
        const auto twilight = checkModel(cache.get("twilight"), output / "twilight.png");
        require(pastel != twilight, "distinct visual palettes");
        // Détruire le contexte avant les objets pour exercer la libération CPU seule.
        CloseWindow();
        cache.loseContext();
        require(!cache.get("pastel") && !cache.acquire("pastel", argv[1]), "lost context");
        openWindow();
        require(cache.restoreContext().has_value(), "context restoration");
        require(checkModel(cache.get("pastel"), output / "pastel-restored.png") == pastel,
                "pastel framebuffer restored");
        require(checkModel(cache.get("twilight"), output / "twilight-restored.png") == twilight,
                "twilight framebuffer restored");
        cache.release("pastel");
        cache.release("twilight");
        require(!cache.get("pastel") && !cache.get("twilight"), "normal release");
        CloseWindow();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        if (IsWindowReady()) {
            cache.release("pastel");
            cache.release("twilight");
            CloseWindow();
        } else {
            cache.loseContext();
        }
        return 1;
    }
}
