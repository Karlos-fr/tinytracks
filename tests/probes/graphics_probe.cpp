/**
 * @file graphics_probe.cpp
 * @brief Sonde indépendante du jeu pour la recette graphique P0.07.
 */
#include <cstdio>
#include <cstdlib>
#include <raylib.h>
#include <rlgl.h>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#include <memory>
#endif

#ifdef __ANDROID__
extern "C" {
/**
 * @brief Force le remplacement du contexte EGL sur l'activité de recette Android.
 * @param none Aucun paramètre.
 * @return Vrai si le moteur peut de nouveau dessiner.
 */
bool tinytracksRecreateAndroidContext();
}
#endif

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
    std::printf("RGB %u %u %u (attendu %u %u %u)\n", unsigned(actual.r), unsigned(actual.g),
                unsigned(actual.b), unsigned(expected.r), unsigned(expected.g),
                unsigned(expected.b));
    return nearColor(actual, expected);
}

/**
 * @brief Charge un GLB connu et vérifie sa géométrie ainsi que son rendu.
 * @param path Chemin du triangle généré par generate_graphics_fixture.py.
 * @param target Cible hors écran.
 * @return Vrai si la géométrie et le pixel rendu sont conformes.
 */
bool checkModel(const char *path, RenderTexture2D target) {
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
    bool emissive = false;
    if (geometry && model.meshMaterial[0] >= 0 && model.meshMaterial[0] < model.materialCount) {
        const MaterialMap &map = model.materials[model.meshMaterial[0]].maps[MATERIAL_MAP_EMISSION];
        emissive = IsTextureValid(map.texture) && nearColor(map.color, Color{0, 127, 0, 255});
    }
    UnloadModel(model);
    return geometry && visible && emissive;
}

/**
 * @brief Dessine un triangle centré dans un plan parallèle à l'écran.
 * @param depth Coordonnée Z du triangle, croissante vers la caméra.
 * @param color Couleur RGBA des trois sommets.
 * @return Aucun (void).
 */
void drawLayer(float depth, Color color) {
    DrawTriangle3D({-1.0F, -1.0F, depth}, {1.0F, -1.0F, depth}, {0.0F, 1.0F, depth}, color);
}

/**
 * @brief Vérifie l'occlusion opaque et l'effet de l'ordre des transparences.
 * @param target Cible hors écran valide.
 * @param sorted Vrai pour dessiner les couches transparentes de loin en près.
 * @return Vrai si le pixel central correspond à la composition attendue.
 */
bool checkTransparency(RenderTexture2D target, bool sorted) {
    const Camera3D camera{{0, 0, 3}, {0, 0, 0}, {0, 1, 0}, 3, CAMERA_ORTHOGRAPHIC};
    constexpr Color kNear{255, 0, 0, 128};
    constexpr Color kFar{0, 0, 255, 128};
    BeginTextureMode(target);
    ClearBackground(BLACK);
    BeginMode3D(camera);
    drawLayer(0.0F, {0, 255, 0, 255});
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    if (sorted) {
        drawLayer(0.2F, kFar);
        drawLayer(0.4F, kNear);
    } else {
        drawLayer(0.4F, kNear);
        drawLayer(0.2F, kFar);
    }
    // Ce triangle blanc doit rester invisible derrière le fond opaque.
    drawLayer(-0.2F, WHITE);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    EndMode3D();
    EndTextureMode();
    return checkPixel(target, sorted ? Color{128, 63, 64, 255} : Color{64, 63, 128, 255});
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
    const std::string prefix =
        backend == RL_OPENGL_ES_30 ? "#version 300 es\nprecision highp float;\n" : "#version 330\n";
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
 * @brief Vérifie la reconstruction des ressources GPU dans le contexte courant.
 * @param path Chemin du GLB de recette.
 * @return Vrai si tous les contrôles du cycle réussissent.
 */
bool checkContext(const char *path) {
    RenderTexture2D target = LoadRenderTexture(64, 64);
    const bool valid = IsRenderTextureValid(target);
    bool model = false;
    bool effects = false;
    if (valid) {
        model = checkModel(path, target);
        const bool shaderAndBlending = checkEffects(target);
        const bool sorted = checkTransparency(target, true);
        const bool reversed = checkTransparency(target, false);
        effects = shaderAndBlending && sorted && reversed;
        UnloadRenderTexture(target);
    }
    TraceLog(LOG_INFO, "P0.07 framebuffer=%d modele_emissif=%d effets=%d", int(valid), int(model),
             int(effects));
    return valid && model && effects;
}

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
/**
 * @brief Affiche un état de recette mesurable sur la surface active.
 * @param success Vrai si le dernier cycle est réussi.
 * @return Aucun (void).
 */
void drawReceipt(bool success) {
    BeginDrawing();
    ClearBackground(success ? Color{0, 128, 0, 255} : MAROON);
    EndDrawing();
}
#endif

#ifdef __EMSCRIPTEN__
/**
 * @brief État CPU conservé pendant la perte et la reconstruction du contexte WebGL.
 */
struct WebProbe {
    /** @brief Suspension du rendu tant que le contexte est perdu. */
    bool lost{false};
    /** @brief Reconstruction Raylib en attente à l'image suivante. */
    bool restore{false};
    /** @brief Résultat du dernier cycle graphique. */
    bool success{false};
    /** @brief Nombre de cycles graphiques déjà exécutés. */
    int cycles{0};
};

/**
 * @brief Suspend ou réactive la sonde en fonction des événements WebGL.
 * @param eventType Événement de perte ou de restauration WebGL.
 * @param event Événement HTML, sans données utiles à la reconstruction.
 * @param data État CPU non nul détenu par le module Web.
 * @return Vrai pour indiquer au navigateur que la perte peut être restaurée.
 */
EM_BOOL webContextEvent(int eventType, const void *event, void *data) {
    static_cast<void>(event);
    auto &probe = *static_cast<WebProbe *>(data);
    probe.lost = eventType == EMSCRIPTEN_EVENT_WEBGLCONTEXTLOST;
    probe.restore = !probe.lost;
    return EM_TRUE;
}

/**
 * @brief Reconstruit Raylib après restauration puis affiche le résultat.
 * @param data État CPU non nul détenu par le module Web.
 * @return Aucun (void).
 */
void frameGraphicsWeb(void *data) {
    auto &probe = *static_cast<WebProbe *>(data);
    if (probe.lost) {
        return;
    }
    if (probe.restore) {
        CloseWindow();
        InitWindow(128, 128, "TinyTracks P0.07");
    }
    if (probe.restore || probe.cycles == 0) {
        probe.restore = false;
        probe.success = IsWindowReady() && checkContext("/p007.glb");
        TraceLog(LOG_INFO, "P0.07 WEB cycle=%d succes=%d", ++probe.cycles, int(probe.success));
    }
    if (IsWindowReady()) {
        drawReceipt(probe.success);
    }
}
#endif

/**
 * @brief Exécute deux cycles indépendants de création et reconstruction.
 * @param argc Nombre d'arguments de commande.
 * @param argv Arguments, dont le chemin du fichier GLB.
 * @return Zéro en cas de succès, un en cas d'échec.
 */
int main(int argc, char **argv) {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    static_cast<void>(argc);
    static_cast<void>(argv);
    InitWindow(128, 128, "TinyTracks P0.07");
    if (!IsWindowReady()) {
        return 1;
    }
#ifdef __EMSCRIPTEN__
    auto probe = std::make_unique<WebProbe>();
    emscripten_set_webglcontextlost_callback("#canvas", probe.get(), EM_FALSE, webContextEvent);
    emscripten_set_webglcontextrestored_callback("#canvas", probe.get(), EM_FALSE, webContextEvent);
    emscripten_set_main_loop_arg(frameGraphicsWeb, probe.release(), 0, false);
    return 0;
#else
    SetTargetFPS(30);
    bool success = checkContext("p007.glb");
    int cycle = 1;
    TraceLog(LOG_INFO, "P0.07 ANDROID cycle=%d succes=%d", cycle, int(success));
    bool pressed = false;
    while (!WindowShouldClose()) {
        const bool touch = GetTouchPointCount() > 0;
        if (touch && !pressed) {
            ++cycle;
            const bool recreated = cycle != 3 || tinytracksRecreateAndroidContext();
            success = recreated && checkContext("p007.glb");
            TraceLog(LOG_INFO, "P0.07 ANDROID cycle=%d succes=%d", cycle, int(success));
        }
        pressed = touch;
        drawReceipt(success);
    }
    CloseWindow();
    return success ? 0 : 1;
#endif
#else
    if (argc != 2 || !FileExists(argv[1])) {
        std::puts("Usage: graphics_probe chemin.glb");
        return 1;
    }
    bool success = true;
    for (int cycle = 0; cycle < 2; ++cycle) {
        InitWindow(128, 128, "TinyTracks P0.07");
        if (!IsWindowReady()) {
            return 1;
        }
        success = checkContext(argv[1]) && success;
        CloseWindow();
    }
    return success ? 0 : 1;
#endif
}
