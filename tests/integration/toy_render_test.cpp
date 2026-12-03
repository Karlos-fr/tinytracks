/**
 * @file toy_render_test.cpp
 * @brief Recette GPU de la chaîne « jouet » : shaders, matières relues, normales, ombres,
 *        MSAA, post-traitement, redimensionnement, niveaux de qualité et recréation.
 */
#include "rendering/draw_effects.hpp"
#include "rendering/raylib_model.hpp"
#include "rendering/shadow_fit.hpp"
#include "rendering/toy_pipeline.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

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

/** @brief Modèles de la scène de recette, dans le cache de ressources. */
struct SceneModels {
    /** @brief Rail droit. */
    const Model *straight{};
    /** @brief Courbe R40. */
    const Model *curve{};
    /** @brief Locomotive diesel. */
    const Model *loco{};
};

/** @brief Résumé d'une image rendue. */
struct Frame {
    /** @brief Luminance moyenne, de 0 à 255. */
    double luminance{};
    /** @brief Nombre de pixels différents du fond pur. */
    int changed{};
    /** @brief Empreinte FNV des pixels RGBA. */
    std::uint64_t hash{};
};

/**
 * @brief Consulte un modèle du cache.
 * @param cache Cache de ressources.
 * @param id Identifiant du modèle.
 * @return Référence non propriétaire au modèle.
 */
const Model *modelOf(const tinytracks::rendering::ResourceCache &cache, const std::string &id) {
    const auto *resource = dynamic_cast<const tinytracks::rendering::RaylibModel *>(cache.get(id));
    require(resource != nullptr, "model in cache");
    return &resource->model();
}

/**
 * @brief Vérifie que chaque primitive a des normales et que les facteurs glTF sont relus.
 * @param loco Modèle de la locomotive (GLB sans normales à l'origine).
 * @param straight Modèle du rail droit.
 * @return Aucun (void).
 */
void checkMaterials(const Model &loco, const Model &straight) {
    bool emissive = false;
    bool metal = false;
    for (int index = 0; index < loco.meshCount; ++index) {
        require(loco.meshes[index].normals != nullptr, "flat normals computed for rolling stock");
        const MaterialMap *maps = loco.materials[loco.meshMaterial[index]].maps;
        emissive = emissive || maps[MATERIAL_MAP_EMISSION].color.g == 235;
        metal = metal || (std::abs(maps[MATERIAL_MAP_METALNESS].value - 0.6F) < 1e-5F &&
                          std::abs(maps[MATERIAL_MAP_ROUGHNESS].value - 0.35F) < 1e-5F);
    }
    require(emissive && metal, "locomotive emissive and metallic factors");
    for (int index = 0; index < straight.meshCount; ++index) {
        const Mesh &mesh = straight.meshes[index];
        require(mesh.normals != nullptr, "rail normals");
    }
    // Rail métallique : facteur 0,65 relu (Raylib seul laisserait 0).
    bool rail = false;
    for (int material = 1; material < straight.materialCount; ++material) {
        rail = rail || std::abs(straight.materials[material].maps[MATERIAL_MAP_METALNESS].value -
                                0.65F) < 1e-5F;
    }
    require(rail, "rail metallic factor");
}

/**
 * @brief Rend une image complète de la scène de recette et la relit.
 * @param pipeline Chaîne chargée.
 * @param models Modèles de la scène.
 * @param width Largeur de l'image.
 * @param height Hauteur de l'image.
 * @param shadows Vrai pour cadrer la carte d'ombre, faux pour la désactiver.
 * @param screenshot Chemin de la capture PNG.
 * @param tiltStrength Force du flou de maquette demandée, de 0 à 1.
 * @param extraLoco Placement d'une locomotive supplémentaire, ou absence.
 * @return Résumé de l'image.
 */
Frame renderScene(tinytracks::rendering::ToyPipeline &pipeline, const SceneModels &models,
                  int width, int height, bool shadows, const std::filesystem::path &screenshot,
                  float tiltStrength = 1.0F, std::optional<Matrix> extraLoco = std::nullopt) {
    using namespace tinytracks::rendering;
    CameraView view;
    view.target = {0.0, 0.0, 0.0};
    view.position = {32.0, 40.0, 32.0};
    view.verticalSize = 9.0;
    const Camera3D camera{
        {32.0F, 40.0F, 32.0F}, {0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, 9.0F, CAMERA_ORTHOGRAPHIC};
    std::optional<ShadowFrustum> frustum;
    if (shadows) {
        ShadowFitInput fit;
        fit.camera = view;
        fit.aspect = static_cast<double>(width) / static_cast<double>(height);
        fit.towardSun = sunDirection(pipeline.ambience());
        fit.sceneMin = {-20.0, -0.5, -20.0};
        fit.sceneMax = {20.0, 3.0, 20.0};
        fit.mapSize = pipeline.shadowMapSize();
        frustum = fitShadowFrustum(fit);
        require(frustum.has_value(), "shadow frustum");
    }
    const std::array<ContactShadow, 1> contacts{
        ContactShadow{0.0F, 0.0F, 0.0F, -1.0F, 1.3F, 0.45F}};
    pipeline.beginFrame(width, height, camera, frustum, contacts);
    const auto drawCasters = [&pipeline, &models, extraLoco]() {
        if (extraLoco) {
            pipeline.drawModel(*models.loco, *extraLoco, WHITE, DrawStyle::VehicleLit);
        }
        for (int index = -2; index <= 1; ++index) {
            pipeline.drawModel(*models.straight,
                               MatrixTranslate(0.0F, 0.0F, static_cast<float>(index) * 2.0F), WHITE,
                               DrawStyle::GroundLit);
        }
        pipeline.drawModel(*models.curve, MatrixTranslate(0.0F, 0.0F, -4.0F), WHITE,
                           DrawStyle::GroundLit);
        pipeline.drawModel(*models.loco, MatrixTranslate(0.0F, 0.21F, 0.0F), WHITE,
                           DrawStyle::VehicleLit);
    };
    if (pipeline.beginShadowPass()) {
        drawCasters();
        pipeline.endShadowPass();
    }
    pipeline.beginScenePass({240, 228, 208, 255});
    pipeline.drawGroundPlane({0.0F, -0.03F, 0.0F}, 40.0F, 40.0F, {184, 202, 158, 255});
    drawCasters();
    // Aperçu translucide : éclairé, sans ombre portée.
    pipeline.drawModel(*models.straight, MatrixTranslate(2.5F, 0.0F, 0.0F), {143, 185, 150, 191},
                       DrawStyle::LitNoCast);
    pipeline.endScenePass();
    pipeline.preparePostProcess(tiltStrength);
    const RenderTexture2D output = LoadRenderTexture(width, height);
    require(IsRenderTextureValid(output), "output target");
    BeginTextureMode(output);
    ClearBackground(BLACK);
    pipeline.composite();
    EndTextureMode();
    Image image = LoadImageFromTexture(output.texture);
    UnloadRenderTexture(output);
    require(IsImageValid(image), "image readback");
    ImageFlipVertical(&image);
    Frame frame;
    double sum = 0.0;
    std::uint64_t hash = 14695981039346656037ULL;
    const Color first = GetImageColor(image, 0, 0);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const Color color = GetImageColor(image, x, y);
            sum += 0.299 * color.r + 0.587 * color.g + 0.114 * color.b;
            frame.changed += color.r != first.r || color.g != first.g || color.b != first.b;
            for (const auto channel : {color.r, color.g, color.b, color.a}) {
                hash = (hash ^ channel) * 1099511628211ULL;
            }
        }
    }
    frame.luminance = sum / (static_cast<double>(image.width) * image.height);
    frame.hash = hash;
    const bool exported = ExportImage(image, screenshot.string().c_str());
    UnloadImage(image);
    require(exported, "PNG export");
    const unsigned int error = pipeline.extensions().takeError();
    if (error != 0) {
        std::cerr << "GL error 0x" << std::hex << error << std::dec << '\n';
    }
    require(error == 0, "no pending OpenGL error after a frame");
    std::cout << screenshot.filename().string() << ": " << width << 'x' << height
              << " luminance=" << frame.luminance << " changed=" << frame.changed
              << " msaa=" << pipeline.activeMsaaSamples()
              << " shadowMap=" << pipeline.shadowMapSize() << '\n';
    return frame;
}

/**
 * @brief Dessine trois cents panneaux translucides qui se chevauchent, par DrawBillboard de
 *        Raylib ou par le pinceau de N1.8, et résume l'image obtenue.
 * @param brush Vrai pour le pinceau BillboardBrush, faux pour DrawBillboard.
 * @return Hachage FNV-1a des pixels.
 */
std::uint64_t renderBillboards(bool brush) {
    const RenderTexture2D target = LoadRenderTexture(320, 200);
    require(IsRenderTextureValid(target), "billboard target");
    Image disc = GenImageGradientRadial(64, 64, 0.0F, WHITE, BLANK);
    const Texture2D texture = LoadTextureFromImage(disc);
    UnloadImage(disc);
    const Camera3D camera{
        {10.0F, 12.0F, 10.0F}, {0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, 8.0F, CAMERA_ORTHOGRAPHIC};
    const tinytracks::rendering::drawing::BillboardBrush painter(camera, texture);
    BeginTextureMode(target);
    ClearBackground(BLACK);
    BeginMode3D(camera);
    for (int index = 0; index < 300; ++index) {
        const auto t = static_cast<float>(index);
        const Vector3 position{3.0F * std::sin(t), 2.0F * std::cos(t * 0.7F),
                               3.0F * std::sin(t * 1.3F)};
        const float size = 0.2F + 0.05F * static_cast<float>(index % 17);
        const Color color{static_cast<unsigned char>(index * 7 % 256),
                          static_cast<unsigned char>(index * 13 % 256), 200,
                          static_cast<unsigned char>(60 + index % 150)};
        if (brush) {
            painter.draw(position, size, color);
        } else {
            DrawBillboard(camera, texture, position, size, color);
        }
    }
    EndMode3D();
    EndTextureMode();
    Image image = LoadImageFromTexture(target.texture);
    std::uint64_t hash = 14695981039346656037ULL;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const Color color = GetImageColor(image, x, y);
            for (const auto channel : {color.r, color.g, color.b, color.a}) {
                hash = (hash ^ channel) * 1099511628211ULL;
            }
        }
    }
    UnloadImage(image);
    UnloadTexture(texture);
    UnloadRenderTexture(target);
    return hash;
}

/**
 * @brief Compile les variantes GLSL ES 3.00 sur le pilote bureau, à titre indicatif.
 * @param shaders Dossier assets/shaders.
 * @return Aucun (void).
 */
void reportEmbeddedVariants(const std::filesystem::path &shaders) {
    const std::array<std::array<const char *, 2>, 4> pairs{{{"toy.vs", "toy.fs"},
                                                            {"depth.vs", "depth.fs"},
                                                            {"post.vs", "tiltshift.fs"},
                                                            {"post.vs", "grade.fs"}}};
    for (const auto &pair : pairs) {
        const auto directory = shaders / "glsl300es";
        Shader shader = LoadShader((directory / pair[0]).string().c_str(),
                                   (directory / pair[1]).string().c_str());
        const bool compiled = shader.id != 0 && shader.id != rlGetShaderIdDefault();
        // Information seulement : un pilote bureau sans GL_ARB_ES3_compatibility peut refuser.
        std::cout << "GLSL ES 3.00 " << pair[0] << " + " << pair[1]
                  << " on desktop driver: " << (compiled ? "compiled and linked" : "not accepted")
                  << '\n';
        if (compiled) {
            UnloadShader(shader);
        }
    }
}

} // namespace

/**
 * @brief Recette GPU de la chaîne « jouet » sur un contexte natif.
 * @param argc Nombre d'arguments.
 * @param argv Dossier assets puis dossier des captures.
 * @return Zéro si toutes les vérifications passent.
 */
int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "Usage: toy_render_test assets-directory output-directory\n";
        return 2;
    }
    const std::filesystem::path assets(argv[1]);
    const std::filesystem::path output(argv[2]);
    std::filesystem::create_directories(output);
    tinytracks::rendering::RaylibModelLoader loader;
    tinytracks::rendering::ResourceCache cache(loader);
    tinytracks::rendering::ToyPipeline pipeline;
    using tinytracks::rendering::AmbiencePreset;
    using tinytracks::rendering::LocalLight;
    using tinytracks::rendering::RenderQuality;
    try {
        InitWindow(800, 450, "TinyTracks P5.A");
        require(IsWindowReady(), "window initialization");
        for (const auto *id : {"straight", "curve_r40", "loco_diesel"}) {
            require(cache.acquire(id, (assets / "models" / (std::string(id) + ".glb")).string())
                        .has_value(),
                    "model load");
        }
        const SceneModels models{modelOf(cache, "straight"), modelOf(cache, "curve_r40"),
                                 modelOf(cache, "loco_diesel")};
        checkMaterials(*models.loco, *models.straight);

        require(pipeline.load(assets / "shaders",
                              {AmbiencePreset::GoldenAfternoon, RenderQuality::High}),
                "shader compilation");
        require(pipeline.extensions().available(), "OpenGL extension layer");
        require(pipeline.shadowsAvailable() && pipeline.shadowMapSize() == 2048, "2048 shadow map");
        const auto lit = renderScene(pipeline, models, 800, 450, true, output / "high.png");
        require(pipeline.activeMsaaSamples() == 4, "4x MSAA offscreen target");
        require(lit.changed > 100000, "visible lit scene");
        const auto flat = renderScene(pipeline, models, 800, 450, false, output / "no-shadow.png");
        // Les ombres projetées assombrissent le sol sous le train et les traverses.
        require(lit.luminance < flat.luminance - 0.2, "sun shadows darken the scene");

        // Redimensionnement : les cibles sont recréées à la nouvelle taille.
        static_cast<void>(renderScene(pipeline, models, 640, 360, true, output / "resized.png"));

        // Flou de profondeur désactivé : passe de flou sautée, même image qu'une force nulle,
        // étalonnage et ombres conservés.
        pipeline.applySettings({AmbiencePreset::GoldenAfternoon, RenderQuality::High, false});
        require(pipeline.shadowMapSize() == 2048, "blur toggle keeps the shadow map");
        const auto sharp =
            renderScene(pipeline, models, 800, 450, true, output / "no-depth-blur.png");
        pipeline.applySettings({AmbiencePreset::GoldenAfternoon, RenderQuality::High, true});
        const auto zero =
            renderScene(pipeline, models, 800, 450, true, output / "zero-tilt.png", 0.0F);
        require(sharp.hash == zero.hash, "disabled depth blur equals a zero tilt strength");
        require(sharp.hash != lit.hash && std::abs(sharp.luminance - lit.luminance) < 2.0,
                "depth blur changes the image, not its grading");

        // Qualité basse : carte 1024, sans MSAA, flou en quart de résolution.
        pipeline.applySettings({AmbiencePreset::LateDay, RenderQuality::Low});
        require(pipeline.shadowMapSize() == 1024, "low quality shadow map");
        const auto low = renderScene(pipeline, models, 800, 450, true, output / "low-evening.png");
        require(pipeline.activeMsaaSamples() == 0 && low.changed > 100000, "low quality frame");
        pipeline.applySettings({AmbiencePreset::SoftMorning, RenderQuality::Medium});
        static_cast<void>(
            renderScene(pipeline, models, 800, 450, true, output / "medium-morning.png"));
        require(pipeline.activeMsaaSamples() == 4 && pipeline.shadowMapSize() == 1024,
                "medium quality");

        // Libération puis recréation complète : même image qu'au premier chargement.
        pipeline.release();
        require(!pipeline.ready(), "released pipeline");
        require(pipeline.load(assets / "shaders",
                              {AmbiencePreset::GoldenAfternoon, RenderQuality::High}),
                "pipeline reload");
        const auto again = renderScene(pipeline, models, 800, 450, true, output / "reloaded.png");
        require(std::abs(again.luminance - lit.luminance) < 0.05, "same image after reload");

        // N1.2 : la version palette (un envoi par modèle) donne exactement la même image que le
        // dessin primitive par primitive, aperçu translucide teinté compris.
        const auto perPrimitive =
            renderScene(pipeline, models, 800, 450, true, output / "per-primitive.png");
        require(pipeline.preparePalette(*models.straight) &&
                    pipeline.preparePalette(*models.curve) && pipeline.preparePalette(*models.loco),
                "palette meshes prepared");
        const auto palette = renderScene(pipeline, models, 800, 450, true, output / "palette.png");
        require(palette.hash == perPrimitive.hash, "palette draws the same pixels");

        // N1.3 : les modèles palette opaques dessinés par lots instanciés (palette.png) donnent
        // la même image que dessinés un par un.
        require(pipeline.instancesDrawn() > 0, "palette frames drawn by instanced batches");
        const auto instanced = pipeline.instancesDrawn();
        pipeline.setInstancing(false);
        const auto single = renderScene(pipeline, models, 800, 450, true, output / "single.png");
        require(pipeline.instancesDrawn() == instanced, "no batch when instancing is off");
        pipeline.setInstancing(true);
        require(single.hash == palette.hash, "instanced batches draw the same pixels");

        // N1.5 : une locomotive hors de l'image et de la carte d'ombre est écartée dans les deux
        // passes sans changer un pixel.
        const auto culledBefore = pipeline.modelsCulled();
        const auto far = renderScene(pipeline, models, 800, 450, true, output / "far-away.png",
                                     1.0F, MatrixTranslate(300.0F, 0.21F, -300.0F));
        require(pipeline.modelsCulled() == culledBefore + 2 && far.hash == palette.hash,
                "invisible model culled in both passes, same pixels");

        // N1.6 : même scène, même soleil, même cadrage : la carte d'ombre est reprise telle
        // quelle, image identique.
        const auto reusesBefore = pipeline.shadowReuses();
        const auto reused = renderScene(pipeline, models, 800, 450, true, output / "reused.png");
        require(pipeline.shadowReuses() == reusesBefore + 1 && reused.hash == palette.hash,
                "unchanged shadow map reused, same pixels");
        // Un véhicule de plus : la carte change et est redessinée, image égale à celle d'une
        // carte dessinée sans cache.
        const Matrix moved = MatrixTranslate(2.0F, 0.21F, 2.5F);
        const auto cached = renderScene(pipeline, models, 800, 450, true,
                                        output / "vehicle-cached.png", 1.0F, moved);
        require(pipeline.shadowReuses() == reusesBefore + 1, "changed shadow map redrawn");
        pipeline.setShadowCaching(false);
        const auto uncached = renderScene(pipeline, models, 800, 450, true,
                                          output / "vehicle-uncached.png", 1.0F, moved);
        pipeline.setShadowCaching(true);
        require(cached.hash == uncached.hash && cached.hash != palette.hash,
                "redrawn shadow map equals an uncached one");

        // N1.7 : une lumière locale dont la portée n'atteint pas le cadre n'est pas envoyée au
        // shader, et l'image est la même qu'avec la seule lumière visible.
        LocalLight lamp;
        lamp.position = {1.0, 1.2, 0.5};
        lamp.range = 3.0F;
        lamp.color = {1.2F, 0.9F, 0.5F};
        LocalLight distant = lamp;
        distant.position = {200.0, 1.2, -200.0};
        const std::array<LocalLight, 1> visibleOnly{lamp};
        pipeline.setLocalLights(visibleOnly);
        const auto lit1 = renderScene(pipeline, models, 800, 450, true, output / "lamp.png");
        const auto skippedBefore = pipeline.lightsSkipped();
        const std::array<LocalLight, 2> withDistant{distant, lamp};
        pipeline.setLocalLights(withDistant);
        const auto lit2 = renderScene(pipeline, models, 800, 450, true, output / "lamp-far.png");
        pipeline.setLocalLights({});
        require(pipeline.lightsSkipped() == skippedBefore + 1 && lit1.hash == lit2.hash &&
                    lit1.hash != palette.hash,
                "light out of view skipped, same pixels");

        // N1.8 : le pinceau de panneaux produit les mêmes pixels que DrawBillboard.
        require(renderBillboards(true) == renderBillboards(false),
                "billboard brush draws the same pixels as DrawBillboard");

        reportEmbeddedVariants(assets / "shaders");
        pipeline.release();
        cache.release("straight");
        cache.release("curve_r40");
        cache.release("loco_diesel");
        CloseWindow();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        if (IsWindowReady()) {
            pipeline.release();
            cache.release("straight");
            cache.release("curve_r40");
            cache.release("loco_diesel");
            CloseWindow();
        } else {
            cache.loseContext();
        }
        return 1;
    }
}
