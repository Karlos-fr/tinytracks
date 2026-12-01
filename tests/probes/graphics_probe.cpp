/**
 * @file graphics_probe.cpp
 * @brief Sonde indépendante du jeu pour la recette graphique P0.07.
 */
#include <raylib.h>
#include <rlgl.h>
#include <cstdio>
#include <cstdlib>
#include <string>

/**
 * @brief Compare deux couleurs RGB avec une tolérance de conversion.
 * @param actual Couleur relue depuis le GPU.
 * @param expected Couleur attendue.
 * @return Vrai si les trois canaux sont suffisamment proches.
 */
bool nearColor(Color actual, Color expected) {
    return std::abs(int(actual.r) - int(expected.r)) <= 4 &&
           std::abs(int(actual.g) - int(expected.g)) <= 4 &&
           std::abs(int(actual.b) - int(expected.b)) <= 4;
}

/**
 * @brief Relit le pixel central d'une cible de rendu.
 * @param target Cible hors écran valide.
 * @param expected Couleur RGB attendue.
 * @return Vrai si la lecture et la comparaison réussissent.
 */
bool checkPixel(RenderTexture2D target, Color expected) {
    Image image = LoadImageFromTexture(target.texture);
    if (!IsImageValid(image)) {
        return false;
    }
    const Color actual = GetImageColor(image, image.width / 2, image.height / 2);
    UnloadImage(image);
    std::printf("RGB %u %u %u (attendu %u %u %u)\n",
                unsigned(actual.r), unsigned(actual.g), unsigned(actual.b),
                unsigned(expected.r), unsigned(expected.g), unsigned(expected.b));
    return nearColor(actual, expected);
}

/**
 * @brief Charge un GLB connu et vérifie sa géométrie ainsi que son rendu.
 * @param path Chemin du triangle généré par generate_graphics_fixture.py.
 * @param target Cible hors écran.
 * @return Vrai si la géométrie et le pixel rendu sont conformes.
 */
bool checkModel(const char* path, RenderTexture2D target) {
    Model model = LoadModel(path);
    if (!IsModelValid(model)) {
        UnloadModel(model);
        return false;
    }
    const bool geometry = model.meshCount == 1 && model.meshes[0].vertexCount == 3 &&
                          model.meshes[0].triangleCount == 1;
    Camera3D camera{};
    camera.position = {0, 0, 3};
    camera.target = {0, 0, 0};
    camera.up = {0, 1, 0};
    camera.fovy = 3;
    camera.projection = CAMERA_ORTHOGRAPHIC;
    BeginTextureMode(target);
    ClearBackground(BLACK);
    BeginMode3D(camera);
    DrawModel(model, {0, 0, 0}, 1, WHITE);
    EndMode3D();
    EndTextureMode();
    const bool visible = checkPixel(target, Color{0, 255, 0, 255});
    UnloadModel(model);
    return geometry && visible;
}

/**
 * @brief Vérifie shaders, rendu hors écran et modes de mélange.
 * @param target Cible de rendu à tester.
 * @return Vrai si les pixels relus correspondent aux couleurs attendues.
 */
bool checkEffects(RenderTexture2D target) {
    const int backend = rlGetVersion();
    if (backend != RL_OPENGL_33 && backend != RL_OPENGL_43 && backend != RL_OPENGL_ES_30) {
        std::puts("Backend hors périmètre : GL 3.3/4.3 ou ES 3.0 requis.");
        return false;
    }
    const std::string prefix = backend == RL_OPENGL_ES_30 ?
        "#version 300 es\nprecision highp float;\n" : "#version 330\n";
    const std::string fragment = prefix +
        "in vec4 fragColor; out vec4 finalColor; uniform vec4 probeColor;"
        "void main(){finalColor=probeColor*fragColor;}";
    Shader shader = LoadShaderFromMemory(nullptr, fragment.c_str());
    const int location = GetShaderLocation(shader, "probeColor");
    if (!IsShaderValid(shader) || shader.id == rlGetShaderIdDefault() || location < 0) {
        if (shader.id != rlGetShaderIdDefault()) {
            UnloadShader(shader);
        }
        return false;
    }
    const float probeColor[4]{0, 1, 0, 1};
    SetShaderValue(shader, location, probeColor, SHADER_UNIFORM_VEC4);
    BeginTextureMode(target);
    ClearBackground(BLACK);
    BeginShaderMode(shader);
    DrawRectangle(0, 0, 64, 64, WHITE);
    EndShaderMode();
    EndTextureMode();
    const bool custom = checkPixel(target, Color{0, 255, 0, 255});
    BeginTextureMode(target);
    // Les constantes explicites évitent la palette Raylib (RED et BLUE ne sont pas primaires).
    ClearBackground(Color{0, 0, 255, 255});
    BeginBlendMode(BLEND_ALPHA);
    DrawRectangle(0, 0, 64, 64, Color{255, 0, 0, 128});
    EndBlendMode();
    EndTextureMode();
    const bool alpha = checkPixel(target, Color{128, 0, 127, 255});
    BeginTextureMode(target);
    BeginBlendMode(BLEND_ADDITIVE);
    DrawRectangle(0, 0, 64, 64, Color{0, 64, 0, 255});
    EndBlendMode();
    EndTextureMode();
    const bool emission = checkPixel(target, Color{128, 64, 127, 255});
    UnloadShader(shader);
    std::printf("shader=%d alpha=%d addition=%d\n", int(custom), int(alpha), int(emission));
    return custom && alpha && emission;
}

/**
 * @brief Crée un contexte et vérifie les ressources GPU.
 * @param path Chemin du GLB de recette.
 * @return Vrai si tous les contrôles du cycle réussissent.
 */
bool runCycle(const char* path) {
    InitWindow(128, 128, "TinyTracks P0.07");
    if (!IsWindowReady()) {
        return false;
    }
    RenderTexture2D target = LoadRenderTexture(64, 64);
    const bool valid = IsRenderTextureValid(target);
    bool model = false;
    bool effects = false;
    if (valid) {
        model = checkModel(path, target);
        effects = checkEffects(target);
        UnloadRenderTexture(target);
    }
    CloseWindow();
    std::printf("framebuffer=%d modele=%d effets=%d\n", int(valid), int(model), int(effects));
    return valid && model && effects;
}

/**
 * @brief Exécute deux cycles indépendants de création et reconstruction.
 * @param argc Nombre d'arguments de commande.
 * @param argv Arguments, dont le chemin du fichier GLB.
 * @return Zéro en cas de succès, un en cas d'échec.
 */
int main(int argc, char** argv) {
    if (argc != 2 || !FileExists(argv[1])) {
        std::puts("Usage: graphics_probe chemin.glb");
        return 1;
    }
    const bool first = runCycle(argv[1]);
    const bool second = runCycle(argv[1]);
    return first && second ? 0 : 1;
}
