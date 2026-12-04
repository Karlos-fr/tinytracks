/**
 * @file toy_pipeline.cpp
 * @brief Implémente la chaîne d'image « jouet » : ombres PCF, MSAA, tilt-shift et étalonnage.
 */
#include "rendering/toy_pipeline.hpp"
#include "rendering/asset_files.hpp"

#include "rendering/instance_data.hpp"
#include "rendering/palette_mesh.hpp"
#include "rendering/raylib_model.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <system_error>

namespace {

/** @brief Unité de texture réservée à la carte d'ombre (hors des unités du lot de Raylib). */
constexpr int kShadowTextureSlot = 14;
/** @brief Unité de texture de la carte des traces dans la neige (P8.B4). */
constexpr int kSnowTrackTextureSlot = 13;

/** @brief Biais de profondeur de la carte d'ombre, en unités du monde (recherche : 0,0006 × 25). */
constexpr double kWorldDepthBias = 0.015;

/** @brief Décalage minimal le long de la normale contre l'acné, en unités du monde. */
constexpr double kMinimumNormalOffset = 0.02;

/** @brief Nombre de programmes de la chaîne : éclairage, profondeur, flou, étalonnage. */
constexpr int kProgramCount = 4;

/** @brief Rugosité du plateau et du socle générés, sans unité. */
constexpr float kPrimitiveRoughness = 0.9F;

/**
 * @brief Convertit une matrice en colonnes (convention OpenGL) en matrice Raylib.
 * @param values Seize coefficients, indice colonne × 4 + ligne.
 * @return Matrice Raylib équivalente (m0..m3 = première colonne).
 */
Matrix toMatrix(const std::array<double, 16> &values) noexcept {
    const auto at = [&values](std::size_t index) { return static_cast<float>(values[index]); };
    Matrix matrix{};
    matrix.m0 = at(0);
    matrix.m1 = at(1);
    matrix.m2 = at(2);
    matrix.m3 = at(3);
    matrix.m4 = at(4);
    matrix.m5 = at(5);
    matrix.m6 = at(6);
    matrix.m7 = at(7);
    matrix.m8 = at(8);
    matrix.m9 = at(9);
    matrix.m10 = at(10);
    matrix.m11 = at(11);
    matrix.m12 = at(12);
    matrix.m13 = at(13);
    matrix.m14 = at(14);
    matrix.m15 = at(15);
    return matrix;
}

/**
 * @brief Recopie une matrice Raylib en tableau de seize flottants en colonnes.
 * @param matrix Matrice Raylib.
 * @return Coefficients, colonne par colonne (m0..m3 d'abord).
 */
tinytracks::rendering::ColumnMatrix columnsOf(const Matrix &matrix) noexcept {
    const float16 values = MatrixToFloatV(matrix);
    tinytracks::rendering::ColumnMatrix result{};
    std::copy_n(values.v, result.size(), result.begin());
    return result;
}

/**
 * @brief Multiplie deux couleurs composante par composante, comme DrawModelEx.
 * @param base Couleur de la matière.
 * @param tint Teinte appliquée.
 * @return Produit normalisé sur 8 bits.
 */
Color multiply(Color base, Color tint) noexcept {
    const auto channel = [](unsigned char a, unsigned char b) {
        return static_cast<unsigned char>((static_cast<int>(a) * static_cast<int>(b)) / 255);
    };
    return {channel(base.r, tint.r), channel(base.g, tint.g), channel(base.b, tint.b),
            channel(base.a, tint.a)};
}

/**
 * @brief Envoie un uniforme flottant à un emplacement lu au chargement.
 * @param shader Programme cible.
 * @param location Emplacement de l'uniforme, -1 s'il est absent (rien n'est envoyé).
 * @param value Valeur à transmettre.
 * @return Aucun (void).
 */
void setFloat(Shader shader, int location, float value) {
    SetShaderValue(shader, location, &value, SHADER_UNIFORM_FLOAT);
}

/**
 * @brief Envoie un uniforme entier à un emplacement lu au chargement.
 * @param shader Programme cible.
 * @param location Emplacement de l'uniforme, -1 s'il est absent.
 * @param value Valeur à transmettre.
 * @return Aucun (void).
 */
void setInt(Shader shader, int location, int value) {
    SetShaderValue(shader, location, &value, SHADER_UNIFORM_INT);
}

/**
 * @brief Envoie un uniforme vec2 à un emplacement lu au chargement.
 * @param shader Programme cible.
 * @param location Emplacement de l'uniforme, -1 s'il est absent.
 * @param x Première composante.
 * @param y Seconde composante.
 * @return Aucun (void).
 */
void setVec2(Shader shader, int location, float x, float y) {
    const std::array<float, 2> value{x, y};
    SetShaderValue(shader, location, value.data(), SHADER_UNIFORM_VEC2);
}

/**
 * @brief Envoie un uniforme vec3 à partir d'une couleur d'ambiance.
 * @param shader Programme cible.
 * @param location Emplacement de l'uniforme, -1 s'il est absent.
 * @param color Composantes RVB.
 * @return Aucun (void).
 */
void setColor(Shader shader, int location, tinytracks::rendering::ColorRgb color) {
    const std::array<float, 3> value{color.r, color.g, color.b};
    SetShaderValue(shader, location, value.data(), SHADER_UNIFORM_VEC3);
}

/**
 * @brief Envoie un uniforme vec3 à partir d'un vecteur du monde.
 * @param shader Programme cible.
 * @param location Emplacement de l'uniforme, -1 s'il est absent.
 * @param vector Composantes XYZ.
 * @return Aucun (void).
 */
void setVector(Shader shader, int location, Vector3 vector) {
    SetShaderValue(shader, location, &vector, SHADER_UNIFORM_VEC3);
}

/**
 * @brief Indique si un shader chargé est un vrai programme et non le repli par défaut de Raylib.
 * @param shader Programme retourné par LoadShader.
 * @return Vrai si la compilation et l'édition de liens ont réussi.
 */
bool compiled(Shader shader) noexcept {
    return shader.id != 0 && shader.id != rlGetShaderIdDefault() && shader.locs != nullptr;
}

/**
 * @brief Libère un shader chargé par LoadShader, sauf le shader par défaut de Raylib.
 * @param shader Programme à libérer puis remettre à zéro.
 * @return Aucun (void).
 */
void unloadShader(Shader &shader) noexcept {
    if (compiled(shader)) {
        UnloadShader(shader);
    }
    shader = {};
}

/**
 * @brief Charge une paire de shaders depuis un dossier de dialecte.
 * @param directory Dossier glsl330 ou glsl300es.
 * @param vertex Nom du fichier de sommets.
 * @param fragment Nom du fichier de fragments.
 * @return Programme compilé, ou programme vide si un fichier manque ou ne compile pas.
 */
Shader loadPair(const std::filesystem::path &directory, const char *vertex, const char *fragment) {
    const auto vertexPath = directory / vertex;
    const auto fragmentPath = directory / fragment;
    if (!tinytracks::rendering::assetExists(vertexPath) ||
        !tinytracks::rendering::assetExists(fragmentPath)) {
        TraceLog(LOG_WARNING, "TinyTracks: shader absent dans %s", directory.string().c_str());
        return {};
    }
    Shader shader = LoadShader(vertexPath.string().c_str(), fragmentPath.string().c_str());
    if (!compiled(shader)) {
        TraceLog(LOG_WARNING, "TinyTracks: echec de compilation de %s + %s", vertex, fragment);
        return {};
    }
    return shader;
}

/**
 * @brief Crée une texture de couleur filtrée bilinéairement et bornée aux bords.
 * @param width Largeur en pixels.
 * @param height Hauteur en pixels.
 * @return Cible de rendu, éventuellement invalide si le pilote refuse.
 */
RenderTexture2D loadColorTarget(int width, int height) {
    RenderTexture2D target = LoadRenderTexture(width, height);
    if (IsRenderTextureValid(target)) {
        SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(target.texture, TEXTURE_WRAP_CLAMP);
    }
    return target;
}

/**
 * @brief Libère une cible de rendu valide et la remet à zéro.
 * @param target Cible à libérer.
 * @return Aucun (void).
 */
void unloadTarget(RenderTexture2D &target) noexcept {
    if (target.id != 0) {
        UnloadRenderTexture(target);
    }
    target = {};
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Libère les ressources si le contexte est encore ouvert, sinon les abandonne.
 * @param none Aucun paramètre.
 * @return Aucun (destructeur).
 */
ToyPipeline::~ToyPipeline() {
    if (IsWindowReady()) {
        release();
        return;
    }
    // Contexte déjà détruit : seuls les tableaux CPU peuvent encore être libérés.
    releasePalettes(false);
    freeMeshCpu(unitPlane_);
    freeMeshCpu(unitCube_);
    MemFree(primitiveMaterial_.maps);
    primitiveMaterial_ = {};
}

/**
 * @brief Compile les shaders du dialecte du contexte et crée la carte d'ombre.
 * @param shaderRoot Dossier assets/shaders contenant glsl330 et glsl300es.
 * @param settings Ambiance, qualité et flou de profondeur initiaux.
 * @return Vrai si les quatre programmes sont compilés ; faux laisse la chaîne inactive.
 */
bool ToyPipeline::load(const std::filesystem::path &shaderRoot, RenderSettings settings) {
    beginLoad(shaderRoot);
    while (compileNextProgram()) {
    }
    return finishLoad(settings);
}

/**
 * @brief Prépare un chargement par étapes.
 * @param shaderRoot Dossier assets/shaders contenant glsl330 et glsl300es.
 * @return Aucun (void).
 */
void ToyPipeline::beginLoad(const std::filesystem::path &shaderRoot) {
    release();
    if (!IsWindowReady()) {
        return;
    }
    const int version = rlGetVersion();
    loadEmbedded_ = version == RL_OPENGL_ES_30 || version == RL_OPENGL_ES_20;
    loadDirectory_ = shaderRoot / (loadEmbedded_ ? "glsl300es" : "glsl330");
    loadStepIndex_ = 0;
}

/**
 * @brief Compile le prochain programme du chargement préparé.
 * @param none Aucun paramètre.
 * @return Vrai s'il reste un programme à compiler.
 */
bool ToyPipeline::compileNextProgram() {
    // Un programme par appel : l'édition de liens de toy.fs, la plus longue, est isolée.
    switch (loadStepIndex_) {
    case 0:
        toyShader_ = loadPair(loadDirectory_, "toy.vs", "toy.fs");
        break;
    case 1:
        depthShader_ = loadPair(loadDirectory_, "depth.vs", "depth.fs");
        break;
    case 2:
        tiltShader_ = loadPair(loadDirectory_, "post.vs", "tiltshift.fs");
        break;
    case 3:
        gradeShader_ = loadPair(loadDirectory_, "post.vs", "grade.fs");
        break;
    default:
        return false;
    }
    ++loadStepIndex_;
    return loadStepIndex_ < kProgramCount;
}

/**
 * @brief Termine le chargement une fois les quatre programmes tentés.
 * @param settings Ambiance, qualité et flou de profondeur initiaux.
 * @return Vrai si les quatre programmes sont compilés et la chaîne prête.
 */
bool ToyPipeline::finishLoad(RenderSettings settings) {
    loadStepIndex_ = -1;
    if (!IsWindowReady() || !compiled(toyShader_) || !compiled(depthShader_) ||
        !compiled(tiltShader_) || !compiled(gradeShader_)) {
        unloadShader(toyShader_);
        unloadShader(depthShader_);
        unloadShader(tiltShader_);
        unloadShader(gradeShader_);
        return false;
    }
    settings_ = settings;
    ambience_ = ambienceFor(settings.ambience);
    quality_ = qualitySettingsFor(settings.quality);
    const int version = rlGetVersion();
    cacheLocations();
    // Instanciation (N1.3) : VAO et glDrawElementsInstanced exigent OpenGL 3.3 ou ES 3.0.
    instancing_ = version == RL_OPENGL_33 || version == RL_OPENGL_43 || version == RL_OPENGL_ES_30;
    unitPlane_ = GenMeshPlane(1.0F, 1.0F, 1, 1);
    unitCube_ = GenMeshCube(1.0F, 1.0F, 1.0F);
    primitiveMaterial_ = LoadMaterialDefault();
    if (!gl_.load()) {
        TraceLog(LOG_WARNING, "TinyTracks: extensions OpenGL absentes, rendu sans MSAA ni ombres");
    }
    createShadowMap();
    targetsDirty_ = true;
    ready_ = true;
    TraceLog(LOG_INFO, "TinyTracks: rendu jouet %s, qualite %d, ombres %d, MSAA demande %d (%s)",
             loadEmbedded_ ? "GLSL ES 3.00" : "GLSL 330", static_cast<int>(settings_.quality),
             shadowMapSize(), quality_.msaaSamples, gl_.describeContext().c_str());
    return true;
}

/**
 * @brief Lit une fois les emplacements des uniformes des trois shaders éclairés et post-traités
 *        (N1.1) : GetShaderLocation interroge le pilote par nom, coûteux à chaque image.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::cacheLocations() {
    const auto toy = [this](const char *name) { return GetShaderLocation(toyShader_, name); };
    toyLocations_.metallic = toy("uMetallic");
    toyLocations_.roughness = toy("uRoughness");
    toyLocations_.emissive = toy("uEmissive");
    toyLocations_.contactReceive = toy("uContactReceive");
    toyLocations_.sunDir = toy("uSunDir");
    toyLocations_.sunColor = toy("uSunColor");
    toyLocations_.skyColor = toy("uSkyColor");
    toyLocations_.groundColor = toy("uGroundColor");
    toyLocations_.wrap = toy("uWrap");
    toyLocations_.rimColor = toy("uRimColor");
    toyLocations_.specStrength = toy("uSpecStrength");
    toyLocations_.viewDir = toy("uViewDir");
    toyLocations_.shadowFill = toy("uShadowFill");
    toyLocations_.lightCount = toy("uLightCount");
    toyLocations_.lightPos = toy("uLightPos");
    toyLocations_.lightColor = toy("uLightColor");
    toyLocations_.lightSpot = toy("uLightSpot");
    toyLocations_.emissiveBoost = toy("uEmissiveBoost");
    toyLocations_.shadowStrength = toy("uShadowStrength");
    toyLocations_.snowCover = toy("uSnowCover");
    toyLocations_.wetness = toy("uWetness");
    toyLocations_.shadowsOn = toy("uShadowsOn");
    toyLocations_.lightVP = toy("uLightVP");
    toyLocations_.shadowTexel = toy("uShadowTexel");
    toyLocations_.depthBias = toy("uDepthBias");
    toyLocations_.normalOffset = toy("uNormalOffset");
    toyLocations_.shadowRadius = toy("uShadowRadius");
    toyLocations_.pcfSamples = toy("uPcfSamples");
    toyLocations_.contactBox = toy("uContactBox");
    toyLocations_.contactHalf = toy("uContactHalf");
    toyLocations_.contactBase = toy("uContactBase");
    toyLocations_.contactCount = toy("uContactCount");
    toyLocations_.contactStrength = toy("uContactStrength");
    toyLocations_.shadowMap = toy("uShadowMap");
    toyLocations_.snowTracks = toy("uSnowTracks");
    toyLocations_.tracksOn = toy("uTracksOn");
    toyLocations_.trackHalf = toy("uTrackHalf");
    toyLocations_.paletteOn = toy("uPaletteOn");
    toyLocations_.instanced = toy("uInstanced");
    depthInstancedLocation_ = GetShaderLocation(depthShader_, "uInstanced");
    const auto tilt = [this](const char *name) { return GetShaderLocation(tiltShader_, name); };
    tiltLocations_.direction = tilt("uDirection");
    tiltLocations_.outSize = tilt("uOutSize");
    tiltLocations_.sourceTexel = tilt("uSourceTexel");
    tiltLocations_.focusCenter = tilt("uFocusCenter");
    tiltLocations_.focusHalf = tilt("uFocusHalf");
    tiltLocations_.focusFalloff = tilt("uFocusFalloff");
    tiltLocations_.maxRadius = tilt("uMaxRadius");
    tiltLocations_.source = tilt("uSource");
    const auto grade = [this](const char *name) { return GetShaderLocation(gradeShader_, name); };
    gradeLocations_.outSize = grade("uOutSize");
    gradeLocations_.focusCenter = grade("uFocusCenter");
    gradeLocations_.focusHalf = grade("uFocusHalf");
    gradeLocations_.focusFalloff = grade("uFocusFalloff");
    gradeLocations_.tiltOn = grade("uTiltOn");
    gradeLocations_.tint = grade("uTint");
    gradeLocations_.lift = grade("uLift");
    gradeLocations_.contrast = grade("uContrast");
    gradeLocations_.saturation = grade("uSaturation");
    gradeLocations_.vignette = grade("uVignette");
    gradeLocations_.vignetteColor = grade("uVignetteColor");
    gradeLocations_.sharp = grade("uSharp");
    gradeLocations_.blurred = grade("uBlurred");
}

/**
 * @brief Libère shaders, cibles et textures de profondeur ; à appeler avant CloseWindow.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::release() noexcept {
    loadStepIndex_ = -1;
    runCount_ = 0;
    if (instanceBuffer_ != 0) {
        rlUnloadVertexBuffer(instanceBuffer_);
    }
    instanceBuffer_ = 0;
    instanceCapacity_ = 0;
    releasePalettes(true);
    releaseTargets();
    releaseShadowMap();
    unloadShader(toyShader_);
    unloadShader(depthShader_);
    unloadShader(tiltShader_);
    unloadShader(gradeShader_);
    if (unitPlane_.vboId != nullptr) {
        UnloadMesh(unitPlane_);
    }
    unitPlane_ = {};
    if (unitCube_.vboId != nullptr) {
        UnloadMesh(unitCube_);
    }
    unitCube_ = {};
    if (primitiveMaterial_.maps != nullptr) {
        UnloadMaterial(primitiveMaterial_);
    }
    primitiveMaterial_ = {};
    gl_.reset();
    ready_ = false;
    pass_ = Pass::None;
    targetsDirty_ = true;
}

/**
 * @brief Indique si la chaîne complète est utilisable.
 * @param none Aucun paramètre.
 * @return Vrai après un load() réussi et avant release().
 */
bool ToyPipeline::ready() const noexcept {
    return ready_;
}

/**
 * @brief Change l'ambiance, la qualité et le flou ; recrée la carte d'ombre et les cibles si
 *        la qualité change (le flou de profondeur n'agit qu'au prochain preparePostProcess).
 * @param settings Nouveaux réglages.
 * @return Aucun (void).
 */
void ToyPipeline::applySettings(RenderSettings settings) {
    const bool qualityChanged = settings.quality != settings_.quality;
    settings_ = settings;
    ambience_ = ambienceFor(settings.ambience);
    quality_ = qualitySettingsFor(settings.quality);
    if (ready_ && qualityChanged) {
        createShadowMap();
        targetsDirty_ = true;
    }
}

/**
 * @brief Consulte l'ambiance active.
 * @param none Aucun paramètre.
 * @return Paramètres de lumière et de post-traitement.
 */
const Ambience &ToyPipeline::ambience() const noexcept {
    return ambience_;
}

/**
 * @brief Nombre d'échantillons MSAA réellement utilisés.
 * @param none Aucun paramètre.
 * @return 0 si le rendu hors écran est fait sans MSAA (repli ou qualité basse).
 */
int ToyPipeline::activeMsaaSamples() const noexcept {
    return multisample_.framebuffer != 0 ? multisample_.samples : 0;
}

/**
 * @brief Indique si les ombres projetées du soleil sont disponibles (recettes et inspection).
 * @param none Aucun paramètre.
 * @return Vrai si la carte d'ombre et la comparaison de profondeur sont prêtes.
 */
bool ToyPipeline::shadowsAvailable() const noexcept {
    return shadowsAvailable_;
}

/**
 * @brief Côté de la carte d'ombre active.
 * @param none Aucun paramètre.
 * @return Taille en texels, 0 sans ombres.
 */
int ToyPipeline::shadowMapSize() const noexcept {
    return shadowsAvailable_ ? shadowTarget_.texture.width : 0;
}

/**
 * @brief Accède à la couche d'extensions OpenGL, pour les recettes et l'inspection (erreurs
 *        OpenGL, synchronisation).
 * @param none Aucun paramètre.
 * @return Référence valable pendant la vie de la chaîne.
 */
const GlExtensions &ToyPipeline::extensions() const noexcept {
    return gl_;
}

/**
 * @brief Crée la carte d'ombre de la qualité active, ou désactive les ombres.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::createShadowMap() {
    releaseShadowMap();
    if (!gl_.available()) {
        return;
    }
    const int size = quality_.shadowMapSize;
    RenderTexture2D target{};
    target.id = rlLoadFramebuffer();
    if (target.id == 0) {
        return;
    }
    // Profondeur seule : texture.id reste nul, seules ses dimensions servent à BeginTextureMode.
    target.texture.width = size;
    target.texture.height = size;
    target.depth.id = rlLoadTextureDepth(size, size, false);
    target.depth.width = size;
    target.depth.height = size;
    target.depth.mipmaps = 1;
    rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D,
                        0);
    const bool prepared = target.depth.id != 0 && gl_.disableColorBuffers(target.id) &&
                          rlFramebufferComplete(target.id) &&
                          gl_.enableDepthComparison(target.depth.id);
    if (!prepared) {
        TraceLog(LOG_WARNING, "TinyTracks: carte d'ombre indisponible, rendu sans ombres portees");
        unloadTarget(target);
        return;
    }
    shadowTarget_ = target;
    shadowsAvailable_ = true;
    shadowCacheValid_ = false;
}

/**
 * @brief Libère la carte d'ombre.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::releaseShadowMap() noexcept {
    // rlUnloadFramebuffer détruit aussi la texture de profondeur attachée.
    unloadTarget(shadowTarget_);
    shadowCacheValid_ = false;
    shadowsAvailable_ = false;
}

/**
 * @brief Recrée les cibles de couleur si la taille ou la qualité ont changé.
 * @param width Largeur de l'image en pixels de rendu.
 * @param height Hauteur de l'image en pixels de rendu.
 * @return Aucun (void).
 */
void ToyPipeline::ensureTargets(int width, int height) {
    width = std::max(width, 1);
    height = std::max(height, 1);
    if (!targetsDirty_ && width == targetWidth_ && height == targetHeight_) {
        return;
    }
    releaseTargets();
    sceneTarget_ = loadColorTarget(width, height);
    const int divisor = std::max(quality_.blurDivisor, 1);
    blurTargetA_ = loadColorTarget(std::max(width / divisor, 1), std::max(height / divisor, 1));
    blurTargetB_ = loadColorTarget(std::max(width / divisor, 1), std::max(height / divisor, 1));
    if (quality_.msaaSamples >= 2) {
        multisample_ = gl_.createMultisampleTarget(width, height, quality_.msaaSamples);
        if (multisample_.framebuffer == 0) {
            TraceLog(LOG_WARNING, "TinyTracks: MSAA hors ecran indisponible, rendu sans MSAA");
        }
    }
    targetWidth_ = width;
    targetHeight_ = height;
    targetsDirty_ = false;
}

/**
 * @brief Libère la scène, les deux cibles de flou et le tampon MSAA.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::releaseTargets() noexcept {
    unloadTarget(sceneTarget_);
    unloadTarget(blurTargetA_);
    unloadTarget(blurTargetB_);
    gl_.destroyMultisampleTarget(multisample_);
    targetWidth_ = 0;
    targetHeight_ = 0;
}

/**
 * @brief Prépare une image : cibles à la taille demandée, caméra, soleil et contacts.
 * @param width Largeur de l'image en pixels de rendu.
 * @param height Hauteur de l'image en pixels de rendu.
 * @param camera Caméra 3D de la scène.
 * @param frustum Projection du soleil, ou absence pour désactiver les ombres projetées.
 * @param contacts Ombres de contact, dont seules les kMaxContactShadows premières servent.
 * @return Aucun (void).
 */
void ToyPipeline::beginFrame(int width, int height, const Camera3D &camera,
                             const std::optional<ShadowFrustum> &frustum,
                             std::span<const ContactShadow> contacts) {
    if (!ready_) {
        return;
    }
    ensureTargets(width, height);
    camera_ = camera;
    frustum_ = shadowsAvailable_ ? frustum : std::nullopt;
    contactCount_ = static_cast<int>(std::min(contacts.size(), kMaxContactShadows));
    std::copy_n(contacts.begin(), contactCount_, contacts_.begin());
}

/**
 * @brief Ouvre la passe d'ombre : les dessins suivants écrivent la profondeur du soleil.
 * @param none Aucun paramètre.
 * @return Vrai si la passe est ouverte ; faux sans ombres (ne pas appeler endShadowPass).
 */
bool ToyPipeline::beginShadowPass() {
    if (!ready_ || !shadowsAvailable_ || !frustum_) {
        return false;
    }
    // La carte ne doit pas rester liée en lecture pendant qu'on l'écrit.
    rlActiveTextureSlot(kShadowTextureSlot);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    BeginTextureMode(shadowTarget_);
    // Cache de la carte (N1.6) : les instances sont seulement enregistrées ; la carte n'est
    // effacée et redessinée qu'à la fermeture, et seulement si quelque chose a changé.
    shadowRecording_ = shadowCaching_ && instancing_;
    if (!shadowRecording_) {
        rlClearScreenBuffers();
    }
    BeginMode3D(camera_);
    // DrawMesh compose matModel × vue × projection : la vue porte ici toute la matrice du soleil.
    rlSetMatrixProjection(MatrixIdentity());
    rlSetMatrixModelview(toMatrix(frustum_->viewProjection));
    // Rails et roues sont fins : les deux faces écrivent la profondeur.
    rlDisableBackfaceCulling();
    capturePassVolume();
    pass_ = Pass::Shadow;
    return true;
}

/**
 * @brief Ferme la passe d'ombre.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::endShadowPass() {
    if (pass_ != Pass::Shadow) {
        return;
    }
    if (shadowRecording_) {
        resolveShadowRecording();
    } else {
        flush();
    }
    rlEnableBackfaceCulling();
    EndMode3D();
    EndTextureMode();
    passVolume_ = {};
    pass_ = Pass::None;
}

/**
 * @brief Ouvre la passe de scène hors écran (MSAA si disponible) en mode 3D.
 * @param background Couleur de fond hors du plateau.
 * @return Aucun (void).
 */
void ToyPipeline::beginScenePass(Color background) {
    if (!ready_) {
        return;
    }
    BeginTextureMode(sceneTarget_);
    if (multisample_.framebuffer != 0) {
        gl_.bindFramebuffer(multisample_.framebuffer);
    }
    ClearBackground(background);
    BeginMode3D(camera_);
    // Le volume sert aussi à écarter les lumières locales sans effet visible (N1.7).
    capturePassVolume();
    uploadSceneUniforms();
    paletteMode_ = -1;
    pass_ = Pass::Scene;
}

/**
 * @brief Ferme la passe de scène et résout le MSAA dans la texture nette.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::endScenePass() {
    if (pass_ != Pass::Scene) {
        return;
    }
    flush();
    EndMode3D();
    rlDrawRenderBatchActive();
    rlActiveTextureSlot(kShadowTextureSlot);
    rlDisableTexture();
    rlActiveTextureSlot(kSnowTrackTextureSlot);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    if (multisample_.framebuffer != 0) {
        gl_.resolve(multisample_, sceneTarget_.id);
    }
    EndTextureMode();
    passVolume_ = {};
    pass_ = Pass::None;
}

/**
 * @brief Capture le volume de la passe qui vient d'ouvrir (N1.5).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::capturePassVolume() {
    // Même composition que DrawMesh : modèle × vue × projection, ici sans le modèle.
    passVolume_ =
        ViewVolume(columnsOf(MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection())));
}

/**
 * @brief Volume vu par la passe ouverte (N1.5).
 * @param none Aucun paramètre.
 * @return Volume de la passe, ou volume qui contient tout hors passe.
 */
const ViewVolume &ToyPipeline::passVolume() const noexcept {
    return passVolume_;
}

/**
 * @brief Compte les lumières locales écartées hors du cadre depuis le chargement (recettes).
 * @param none Aucun paramètre.
 * @return Nombre de lumières retenues par setLocalLights mais non envoyées au shader.
 */
std::size_t ToyPipeline::lightsSkipped() const noexcept {
    return lightsSkipped_;
}

/**
 * @brief Compte les modèles écartés hors du volume des passes depuis le chargement.
 * @param none Aucun paramètre.
 * @return Nombre de dessins de modèles évités.
 */
std::size_t ToyPipeline::modelsCulled() const noexcept {
    return modelsCulled_;
}

/**
 * @brief Remplace l'ambiance pour les prochaines images.
 * @param ambience Ambiance de l'image.
 * @return Aucun (void).
 */
void ToyPipeline::setAmbience(const Ambience &ambience) noexcept {
    ambience_ = ambience;
}

/**
 * @brief Remplace les lumières locales de la prochaine passe de scène.
 * @param lights Lumières de l'image, les plus importantes d'abord.
 * @return Aucun (void).
 */
void ToyPipeline::setLocalLights(std::span<const LocalLight> lights) noexcept {
    localLightCount_ = std::min(lights.size(), kMaxLocalLights);
    std::copy_n(lights.begin(), localLightCount_, localLights_.begin());
}

/**
 * @brief Donne la carte des traces dans la neige de la prochaine passe de scène.
 * @param texture Identifiant OpenGL de la texture, 0 sans traces.
 * @param halfExtent Demi-côté du plateau couvert, en unités.
 * @return Aucun (void).
 */
void ToyPipeline::setSnowTracks(unsigned texture, float halfExtent) noexcept {
    snowTracks_ = texture;
    snowTrackHalf_ = std::isfinite(halfExtent) && halfExtent > 0.0F ? halfExtent : 1.0F;
}

/**
 * @brief Envoie au shader toy.fs les uniformes d'ambiance, d'ombre et de contact.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::uploadSceneUniforms() {
    const Shader shader = toyShader_;
    const auto &a = ambience_;
    const auto sun = sunDirection(a);
    setVector(shader, toyLocations_.sunDir,
              {static_cast<float>(sun.x), static_cast<float>(sun.y), static_cast<float>(sun.z)});
    setColor(shader, toyLocations_.sunColor, a.sunColor);
    setColor(shader, toyLocations_.skyColor, a.skyColor);
    setColor(shader, toyLocations_.groundColor, a.groundColor);
    setFloat(shader, toyLocations_.wrap, a.wrap);
    setColor(shader, toyLocations_.rimColor, a.rimColor);
    setFloat(shader, toyLocations_.specStrength, a.specularStrength);
    setVector(shader, toyLocations_.viewDir,
              Vector3Normalize(Vector3Subtract(camera_.position, camera_.target)));
    setColor(shader, toyLocations_.shadowFill, a.shadowFill);
    // Lumières locales (P8.B2) : position et portée, couleur, axe et cône des projecteurs. Celles
    // dont la portée n'atteint pas le cadre ne sont pas envoyées (N1.7) : aucun fragment dessiné
    // ne les reçoit, et les autres gardent leur ordre, donc leur somme exacte.
    std::array<float, kMaxLocalLights * 4> lightPos{};
    std::array<float, kMaxLocalLights * 4> lightColor{};
    std::array<float, kMaxLocalLights * 4> lightSpot{};
    const std::size_t lightCount =
        keepLightsInView(std::span<LocalLight>(localLights_.data(), localLightCount_), passVolume_);
    lightsSkipped_ += localLightCount_ - lightCount;
    localLightCount_ = lightCount;
    for (std::size_t index = 0; index < localLightCount_; ++index) {
        const auto &light = localLights_[index];
        const std::size_t base = index * 4;
        lightPos[base + 0] = static_cast<float>(light.position.x);
        lightPos[base + 1] = static_cast<float>(light.position.y);
        lightPos[base + 2] = static_cast<float>(light.position.z);
        lightPos[base + 3] = light.range;
        lightColor[base + 0] = light.color.r;
        lightColor[base + 1] = light.color.g;
        lightColor[base + 2] = light.color.b;
        lightSpot[base + 0] = static_cast<float>(light.axis.x);
        lightSpot[base + 1] = static_cast<float>(light.axis.y);
        lightSpot[base + 2] = static_cast<float>(light.axis.z);
        lightSpot[base + 3] = light.coneCos;
    }
    setInt(shader, toyLocations_.lightCount, static_cast<int>(localLightCount_));
    SetShaderValueV(shader, toyLocations_.lightPos, lightPos.data(), SHADER_UNIFORM_VEC4,
                    static_cast<int>(kMaxLocalLights));
    SetShaderValueV(shader, toyLocations_.lightColor, lightColor.data(), SHADER_UNIFORM_VEC4,
                    static_cast<int>(kMaxLocalLights));
    SetShaderValueV(shader, toyLocations_.lightSpot, lightSpot.data(), SHADER_UNIFORM_VEC4,
                    static_cast<int>(kMaxLocalLights));
    setFloat(shader, toyLocations_.emissiveBoost, a.emissiveBoost);
    setFloat(shader, toyLocations_.shadowStrength, std::clamp(a.shadowStrength, 0.0F, 1.0F));
    setFloat(shader, toyLocations_.snowCover, std::clamp(a.snowCover, 0.0F, 1.0F));
    setFloat(shader, toyLocations_.wetness, std::clamp(a.wetness, 0.0F, 1.0F));
    const bool shadows = frustum_.has_value();
    setInt(shader, toyLocations_.shadowsOn, shadows ? 1 : 0);
    if (shadows) {
        SetShaderValueMatrix(shader, toyLocations_.lightVP, toMatrix(frustum_->viewProjection));
        const float texel = 1.0F / static_cast<float>(shadowTarget_.texture.width);
        setVec2(shader, toyLocations_.shadowTexel, texel, texel);
        setFloat(shader, toyLocations_.depthBias,
                 static_cast<float>(depthBiasFor(*frustum_, kWorldDepthBias)));
        setFloat(shader, toyLocations_.normalOffset,
                 static_cast<float>(normalOffsetFor(*frustum_, kMinimumNormalOffset)));
    }
    setFloat(shader, toyLocations_.shadowRadius, a.shadowRadiusTexels);
    setInt(shader, toyLocations_.pcfSamples, std::clamp(quality_.pcfSamples, 1, kMaxPcfSamples));
    std::array<float, kMaxContactShadows * 4> boxes{};
    std::array<float, kMaxContactShadows * 2> halves{};
    std::array<float, kMaxContactShadows> bases{};
    for (int index = 0; index < contactCount_; ++index) {
        const auto &contact = contacts_[static_cast<std::size_t>(index)];
        const auto base = static_cast<std::size_t>(index);
        boxes[base * 4 + 0] = contact.centerX;
        boxes[base * 4 + 1] = contact.centerZ;
        boxes[base * 4 + 2] = contact.forwardX;
        boxes[base * 4 + 3] = contact.forwardZ;
        halves[base * 2 + 0] = contact.halfLength;
        halves[base * 2 + 1] = contact.halfWidth;
        bases[base] = contact.baseY;
    }
    SetShaderValueV(shader, toyLocations_.contactBox, boxes.data(), SHADER_UNIFORM_VEC4,
                    static_cast<int>(kMaxContactShadows));
    SetShaderValueV(shader, toyLocations_.contactHalf, halves.data(), SHADER_UNIFORM_VEC2,
                    static_cast<int>(kMaxContactShadows));
    SetShaderValueV(shader, toyLocations_.contactBase, bases.data(), SHADER_UNIFORM_FLOAT,
                    static_cast<int>(kMaxContactShadows));
    setInt(shader, toyLocations_.contactCount, contactCount_);
    setFloat(shader, toyLocations_.contactStrength, contactCount_ > 0 ? a.contactStrength : 0.0F);
    int slot = kShadowTextureSlot;
    rlEnableShader(shader.id);
    rlActiveTextureSlot(slot);
    rlEnableTexture(shadows ? shadowTarget_.depth.id : 0U);
    rlActiveTextureSlot(0);
    rlSetUniform(toyLocations_.shadowMap, &slot, SHADER_UNIFORM_INT, 1);
    // Traces dans la neige : liées sur leur propre unité, lues seulement si la carte existe.
    int trackSlot = kSnowTrackTextureSlot;
    rlActiveTextureSlot(trackSlot);
    rlEnableTexture(snowTracks_);
    rlActiveTextureSlot(0);
    rlSetUniform(toyLocations_.snowTracks, &trackSlot, SHADER_UNIFORM_INT, 1);
    setInt(shader, toyLocations_.tracksOn, snowTracks_ != 0U ? 1 : 0);
    setFloat(shader, toyLocations_.trackHalf, snowTrackHalf_);
}

/**
 * @brief Calcule le flou de maquette séparable dans les deux cibles de résolution réduite.
 * @param tiltStrength Force du flou de maquette, de 0 (aucun) à 1 (ambiance complète).
 * @return Aucun (void).
 */
void ToyPipeline::preparePostProcess(float tiltStrength) {
    postTilt_ = 0.0F;
    if (!ready_ || sceneTarget_.id == 0) {
        return;
    }
    const auto &a = ambience_;
    // Flou désactivé par le joueur : force nulle, la composition reste nette mais étalonnée.
    const float strength = effectiveTiltStrength(settings_, tiltStrength);
    const float radius = tiltRadiusForHeight(a.tiltRadiusPixels, targetHeight_) * strength;
    if (radius <= 0.05F || blurTargetA_.id == 0 || blurTargetB_.id == 0) {
        return;
    }
    const std::array<RenderTexture2D *, 2> targets{&blurTargetA_, &blurTargetB_};
    const std::array<Texture2D, 2> sources{sceneTarget_.texture, blurTargetA_.texture};
    const auto divisor = static_cast<float>(std::max(quality_.blurDivisor, 1));
    for (std::size_t pass = 0; pass < targets.size(); ++pass) {
        const RenderTexture2D &target = *targets[pass];
        BeginTextureMode(target);
        BeginShaderMode(tiltShader_);
        setVec2(tiltShader_, tiltLocations_.direction, pass == 0 ? 1.0F : 0.0F,
                pass == 0 ? 0.0F : 1.0F);
        setVec2(tiltShader_, tiltLocations_.outSize, static_cast<float>(target.texture.width),
                static_cast<float>(target.texture.height));
        setVec2(tiltShader_, tiltLocations_.sourceTexel,
                1.0F / static_cast<float>(sources[pass].width),
                1.0F / static_cast<float>(sources[pass].height));
        setFloat(tiltShader_, tiltLocations_.focusCenter, a.focusCenter);
        setFloat(tiltShader_, tiltLocations_.focusHalf, a.focusHalfHeight);
        setFloat(tiltShader_, tiltLocations_.focusFalloff, a.focusFalloff);
        // Rayon en pixels de la source : pleine résolution pour la passe horizontale.
        setFloat(tiltShader_, tiltLocations_.maxRadius, pass == 0 ? radius : radius / divisor);
        SetShaderValueTexture(tiltShader_, tiltLocations_.source, sources[pass]);
        DrawRectangle(0, 0, target.texture.width, target.texture.height, WHITE);
        EndShaderMode();
        EndTextureMode();
    }
    postTilt_ = strength;
}

/**
 * @brief Compose l'image finale (net/flou, étalonnage, vignettage) dans la cible courante.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::composite() {
    if (!ready_ || sceneTarget_.id == 0) {
        return;
    }
    const auto &a = ambience_;
    const Shader grade = gradeShader_;
    BeginShaderMode(grade);
    setVec2(grade, gradeLocations_.outSize, static_cast<float>(targetWidth_),
            static_cast<float>(targetHeight_));
    setFloat(grade, gradeLocations_.focusCenter, a.focusCenter);
    setFloat(grade, gradeLocations_.focusHalf, a.focusHalfHeight);
    setFloat(grade, gradeLocations_.focusFalloff, a.focusFalloff);
    setFloat(grade, gradeLocations_.tiltOn, postTilt_);
    setColor(grade, gradeLocations_.tint, a.tint);
    setColor(grade, gradeLocations_.lift, a.lift);
    setFloat(grade, gradeLocations_.contrast, a.contrast);
    setFloat(grade, gradeLocations_.saturation, a.saturation);
    setFloat(grade, gradeLocations_.vignette, a.vignette);
    setColor(grade, gradeLocations_.vignetteColor, a.vignetteColor);
    SetShaderValueTexture(grade, gradeLocations_.sharp, sceneTarget_.texture);
    SetShaderValueTexture(grade, gradeLocations_.blurred, blurTargetB_.texture);
    // Le rectangle couvre la cible courante, écran ou texture de même taille que les cibles.
    DrawRectangle(0, 0, std::max(GetScreenWidth(), targetWidth_),
                  std::max(GetScreenHeight(), targetHeight_), WHITE);
    EndShaderMode();
}

/**
 * @brief Dessine un maillage avec un matériau en fixant ses uniformes de matière.
 * @param mesh Maillage à dessiner.
 * @param material Matériau dont la couleur de base a déjà reçu la teinte.
 * @param transform Transformation complète du maillage.
 * @param style Rôle du maillage.
 * @return Aucun (void).
 */
void ToyPipeline::drawMeshStyled(const Mesh &mesh, const Material &material,
                                 const Matrix &transform, DrawStyle style) {
    Material styled = material;
    if (pass_ == Pass::Shadow) {
        styled.shader = depthShader_;
    } else if (pass_ == Pass::Scene && style != DrawStyle::Flat) {
        styled.shader = toyShader_;
        setPaletteMode(false);
        const MaterialMap *maps = material.maps;
        const float metallic = maps[MATERIAL_MAP_METALNESS].value;
        const float roughness = maps[MATERIAL_MAP_ROUGHNESS].value;
        const Color glow = maps[MATERIAL_MAP_EMISSION].color;
        const std::array<float, 3> emissive{static_cast<float>(glow.r) / 255.0F,
                                            static_cast<float>(glow.g) / 255.0F,
                                            static_cast<float>(glow.b) / 255.0F};
        SetShaderValue(toyShader_, toyLocations_.metallic, &metallic, SHADER_UNIFORM_FLOAT);
        SetShaderValue(toyShader_, toyLocations_.roughness, &roughness, SHADER_UNIFORM_FLOAT);
        SetShaderValue(toyShader_, toyLocations_.emissive, emissive.data(), SHADER_UNIFORM_VEC3);
    }
    DrawMesh(mesh, styled, transform);
}

/**
 * @brief Dessine un modèle primitive par primitive avec ses paramètres de matière.
 * @param model Modèle chargé ; ses couleurs de matière ne sont modifiées que pendant l'appel.
 * @param transform Transformation du monde appliquée après model.transform.
 * @param tint Teinte multipliée à la couleur de base, opacité comprise.
 * @param style Rôle du modèle (éclairage, ombre portée, ombre de contact).
 * @return Aucun (void).
 */
void ToyPipeline::drawModel(const Model &model, const Matrix &transform, Color tint,
                            DrawStyle style) {
    if (pass_ == Pass::Shadow && (style == DrawStyle::LitNoCast || style == DrawStyle::Flat)) {
        return;
    }
    if (model.meshes == nullptr || model.materials == nullptr || model.meshMaterial == nullptr) {
        return;
    }
    const Matrix full = MatrixMultiply(model.transform, transform);
    const std::vector<Mesh> *palette = nullptr;
    if (pass_ != Pass::None && style != DrawStyle::Flat) {
        const auto found = palettes_.find(&model);
        if (found != palettes_.end()) {
            // Hors du volume de la passe (N1.5) : aucun fragment possible, rien à dessiner.
            const auto world = transformSphere(
                found->second.bounds, columnsOf(MatrixMultiply(full, rlGetMatrixTransform())));
            if (!passVolume_.mayContain(world)) {
                ++modelsCulled_;
                return;
            }
            palette = &found->second.meshes;
        }
    }
    // Modèle palette opaque (N1.3) : mis en attente, dessiné par lot avec ses semblables.
    const bool opaque = style == DrawStyle::GroundLit || style == DrawStyle::VehicleLit;
    if (palette != nullptr && opaque && instancing_ &&
        enqueue(model, *palette, full, tint, style)) {
        return;
    }
    // Un dessin isolé dans la passe d'ombre (aiguillage en mouvement) : pas de cache pour
    // cette image (N1.6), la carte est dessinée au fil des appels.
    if (pass_ == Pass::Shadow && shadowRecording_) {
        abandonShadowRecording();
    }
    // Tout autre dessin passe après les instances en attente, comme dans l'ordre d'appel.
    flush();
    if (pass_ == Pass::Scene && style != DrawStyle::Flat) {
        setContactReceive(style);
    }
    if (palette != nullptr) {
        // Version palette (N1.2) : un envoi par tranche, même ordre de triangles que la boucle
        // ci-dessous ; la teinte seule passe par colDiffuse.
        Material styled = primitiveMaterial_;
        styled.shader = pass_ == Pass::Shadow ? depthShader_ : toyShader_;
        styled.maps[MATERIAL_MAP_DIFFUSE].color = tint;
        if (pass_ == Pass::Scene) {
            setPaletteMode(true);
        }
        for (const Mesh &chunk : *palette) {
            DrawMesh(chunk, styled, full);
        }
        return;
    }
    for (int index = 0; index < model.meshCount; ++index) {
        const Material &material = model.materials[model.meshMaterial[index]];
        // Même technique que DrawModelEx : teinte appliquée le temps de l'appel puis restaurée.
        Color &base = material.maps[MATERIAL_MAP_DIFFUSE].color;
        const Color saved = base;
        base = multiply(saved, tint);
        drawMeshStyled(model.meshes[index], material, full, style);
        base = saved;
    }
}

/**
 * @brief Envoie la réception des ombres de contact de toy.fs selon le style.
 * @param style Style du dessin.
 * @return Aucun (void).
 */
void ToyPipeline::setContactReceive(DrawStyle style) {
    const float receive = style == DrawStyle::GroundLit ? 1.0F : 0.0F;
    SetShaderValue(toyShader_, toyLocations_.contactReceive, &receive, SHADER_UNIFORM_FLOAT);
}

/**
 * @brief Active ou non le dessin instancié.
 * @param enabled Vrai pour mettre en attente et instancier les modèles palette opaques.
 * @return Aucun (void).
 */
void ToyPipeline::setInstancing(bool enabled) {
    flush();
    instancing_ = enabled;
    shadowCacheValid_ = false;
}

/**
 * @brief Compte les instances dessinées par lots depuis le chargement.
 * @param none Aucun paramètre.
 * @return Nombre d'instances envoyées par glDrawElementsInstanced.
 */
std::size_t ToyPipeline::instancesDrawn() const noexcept {
    return instancesDrawn_;
}

/**
 * @brief Met une instance en attente dans le lot de son modèle et de son style.
 * @param model Modèle palette.
 * @param meshes Maillages palette du modèle.
 * @param full Transformation complète.
 * @param tint Teinte de l'instance.
 * @param style Style opaque.
 * @return Vrai si l'instance est en attente.
 */
bool ToyPipeline::enqueue(const Model &model, const std::vector<Mesh> &meshes, const Matrix &full,
                          Color tint, DrawStyle style) {
    // Mêmes matrices, calculées dans le même ordre, que DrawMesh pour un dessin isolé.
    const Matrix matModel = MatrixMultiply(full, rlGetMatrixTransform());
    const Matrix matModelView = MatrixMultiply(matModel, rlGetMatrixModelview());
    const Matrix mvp = MatrixMultiply(matModelView, rlGetMatrixProjection());
    const Matrix normal = MatrixTranspose(MatrixInvert(matModel));
    const auto columns = [](const Matrix &matrix) { return columnsOf(matrix); };
    const std::array<float, 4> color{
        static_cast<float>(tint.r) / 255.0F, static_cast<float>(tint.g) / 255.0F,
        static_cast<float>(tint.b) / 255.0F, static_cast<float>(tint.a) / 255.0F};
    const auto data = packInstance(columns(mvp), columns(matModel), columns(normal), color);
    if (!data) {
        return false;
    }
    InstanceRun *run = nullptr;
    for (std::size_t index = 0; index < runCount_; ++index) {
        if (runs_[index].model == &model && runs_[index].style == style) {
            run = &runs_[index];
            break;
        }
    }
    if (run == nullptr) {
        if (runCount_ == runs_.size()) {
            runs_.emplace_back();
        }
        run = &runs_[runCount_++];
        run->model = &model;
        run->meshes = &meshes;
        run->style = style;
        run->data.clear();
    }
    run->data.insert(run->data.end(), data->begin(), data->end());
    return true;
}

/**
 * @brief Dessine les instances en attente (N1.3), un envoi par lot et par tranche palette.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::flush() {
    if (runCount_ == 0) {
        return;
    }
    // Passe d'ombre enregistrée (N1.6) : tout est dessiné, ou réutilisé, à sa fermeture.
    if (pass_ == Pass::Shadow && shadowRecording_) {
        return;
    }
    if (pass_ != Pass::None) {
        drawRuns();
    }
    runCount_ = 0;
}

/**
 * @brief Envoie au GPU et dessine tous les lots en attente, sans vider la file.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::drawRuns() {
    instanceUpload_.clear();
    for (std::size_t index = 0; index < runCount_; ++index) {
        auto &run = runs_[index];
        run.first = instanceUpload_.size() / kInstanceFloats;
        instanceUpload_.insert(instanceUpload_.end(), run.data.begin(), run.data.end());
    }
    if (instanceUpload_.empty()) {
        return;
    }
    const std::size_t bytes = instanceUpload_.size() * sizeof(float);
    if (bytes > instanceCapacity_) {
        if (instanceBuffer_ != 0) {
            rlUnloadVertexBuffer(instanceBuffer_);
        }
        instanceBuffer_ = rlLoadVertexBuffer(instanceUpload_.data(), static_cast<int>(bytes), true);
        instanceCapacity_ = instanceBuffer_ != 0 ? bytes : 0;
    } else {
        rlUpdateVertexBuffer(instanceBuffer_, instanceUpload_.data(), static_cast<int>(bytes), 0);
    }
    if (instanceBuffer_ == 0) {
        return;
    }
    const bool scene = pass_ == Pass::Scene;
    const Shader shader = scene ? toyShader_ : depthShader_;
    const int instancedLocation = scene ? toyLocations_.instanced : depthInstancedLocation_;
    if (scene) {
        setPaletteMode(true);
    }
    rlEnableShader(shader.id);
    const float on = 1.0F;
    rlSetUniform(instancedLocation, &on, SHADER_UNIFORM_FLOAT, 1);
    constexpr int kStride = static_cast<int>(kInstanceFloats * sizeof(float));
    for (std::size_t index = 0; index < runCount_; ++index) {
        const auto &run = runs_[index];
        if (scene) {
            setContactReceive(run.style);
            rlEnableShader(shader.id);
        }
        const auto instances = static_cast<int>(run.data.size() / kInstanceFloats);
        const auto offset = static_cast<int>(run.first * kInstanceFloats * sizeof(float));
        for (const Mesh &mesh : *run.meshes) {
            if (!rlEnableVertexArray(mesh.vaoId)) {
                continue;
            }
            rlEnableVertexBuffer(instanceBuffer_);
            for (unsigned vector = 0; vector < kInstanceVectors; ++vector) {
                const unsigned location = kInstanceFirstLocation + vector;
                rlSetVertexAttribute(location, 4, RL_FLOAT, false, kStride,
                                     offset + static_cast<int>(vector * 4 * sizeof(float)));
                rlSetVertexAttributeDivisor(location, 1);
                rlEnableVertexAttribute(location);
            }
            rlDrawVertexArrayElementsInstanced(0, mesh.triangleCount * 3, nullptr, instances);
            instancesDrawn_ += static_cast<std::size_t>(instances);
            // L'état des attributs appartient au VAO du maillage : il est rendu tel quel aux
            // dessins isolés suivants.
            for (unsigned vector = 0; vector < kInstanceVectors; ++vector) {
                const unsigned location = kInstanceFirstLocation + vector;
                rlDisableVertexAttribute(location);
                rlSetVertexAttributeDivisor(location, 0);
            }
            rlDisableVertexArray();
        }
    }
    rlDisableVertexBuffer();
    rlEnableShader(shader.id);
    const float off = 0.0F;
    rlSetUniform(instancedLocation, &off, SHADER_UNIFORM_FLOAT, 1);
}

/**
 * @brief Relève la signature des lots en attente : modèle, style, nombre et données de chaque
 *        instance.
 * @param signature Signature remplie, vidée d'abord.
 * @return Aucun (void).
 */
void ToyPipeline::collectSignature(ShadowSignature &signature) const {
    signature.keys.clear();
    signature.data.clear();
    for (std::size_t index = 0; index < runCount_; ++index) {
        const auto &run = runs_[index];
        signature.keys.push_back({run.model, run.style, run.data.size()});
        signature.data.insert(signature.data.end(), run.data.begin(), run.data.end());
    }
}

/**
 * @brief Abandonne l'enregistrement de la passe d'ombre en cours (N1.6) : la carte est effacée
 *        et les instances en attente y sont dessinées tout de suite, puis la passe continue au
 *        fil des appels, comme sans cache ; le cache est invalidé.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::abandonShadowRecording() {
    shadowRecording_ = false;
    shadowCacheValid_ = false;
    rlClearScreenBuffers();
    flush();
}

/**
 * @brief Ferme une passe d'ombre enregistrée (N1.6) : réutilise la carte si rien n'a changé,
 *        sinon l'efface et y dessine toutes les instances.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void ToyPipeline::resolveShadowRecording() {
    shadowRecording_ = false;
    collectSignature(currentShadow_);
    if (shadowCacheValid_ && currentShadow_ == cachedShadow_) {
        // Mêmes objets aux mêmes places vus du même soleil (les matrices MVP des instances
        // portent le cadrage) : la carte de l'image précédente est déjà la bonne.
        ++shadowReuses_;
        runCount_ = 0;
        return;
    }
    rlClearScreenBuffers();
    drawRuns();
    std::swap(cachedShadow_, currentShadow_);
    shadowCacheValid_ = true;
    runCount_ = 0;
}

/**
 * @brief Active ou non le cache de la carte d'ombre (recettes de comparaison).
 * @param enabled Vrai pour réutiliser la carte et le décor fixe quand rien n'a changé.
 * @return Aucun (void).
 */
void ToyPipeline::setShadowCaching(bool enabled) {
    shadowCaching_ = enabled;
    shadowCacheValid_ = false;
}

/**
 * @brief Compte les images dont la carte d'ombre a été réutilisée telle quelle (recettes).
 * @param none Aucun paramètre.
 * @return Nombre de passes d'ombre sans aucun dessin depuis le chargement.
 */
std::size_t ToyPipeline::shadowReuses() const noexcept {
    return shadowReuses_;
}

/**
 * @brief Bascule toy.fs entre la matière des sommets (palette) et celle des uniformes.
 * @param on Vrai pour un maillage palette.
 * @return Aucun (void).
 */
void ToyPipeline::setPaletteMode(bool on) {
    const int mode = on ? 1 : 0;
    if (mode == paletteMode_) {
        return;
    }
    paletteMode_ = mode;
    setFloat(toyShader_, toyLocations_.paletteOn, on ? 1.0F : 0.0F);
}

/**
 * @brief Prépare la version palette d'un modèle chargé (N1.2).
 * @param model Modèle chargé dont l'adresse reste stable jusqu'à release().
 * @return Vrai si le modèle dispose d'une version palette après l'appel.
 */
bool ToyPipeline::preparePalette(const Model &model) {
    if (!ready_ || model.meshes == nullptr || model.materials == nullptr ||
        model.meshMaterial == nullptr || model.meshCount <= 0) {
        return false;
    }
    if (palettes_.contains(&model)) {
        return true;
    }
    std::vector<PalettePrimitive> primitives;
    for (int index = 0; index < model.meshCount; ++index) {
        const Mesh &mesh = model.meshes[index];
        if (mesh.vertices == nullptr || mesh.normals == nullptr || mesh.vertexCount <= 0) {
            return false;
        }
        const auto count = static_cast<std::size_t>(mesh.vertexCount) * 3;
        // Raylib recopie les sommets d'un GLB dans animVertices/animNormals (animation sur le
        // processeur) : un modèle statique a des copies identiques ; un modèle réellement animé
        // reste dessiné primitive par primitive.
        const auto bytes = count * sizeof(float);
        if ((mesh.animVertices != nullptr &&
             std::memcmp(mesh.animVertices, mesh.vertices, bytes) != 0) ||
            (mesh.animNormals != nullptr &&
             std::memcmp(mesh.animNormals, mesh.normals, bytes) != 0)) {
            return false;
        }
        PalettePrimitive primitive;
        primitive.positions = {mesh.vertices, count};
        primitive.normals = {mesh.normals, count};
        if (mesh.indices != nullptr) {
            primitive.indices = {mesh.indices, static_cast<std::size_t>(mesh.triangleCount) * 3};
        }
        // Mêmes valeurs que drawMeshStyled : couleur de base 8 bits, facteurs relus du GLB.
        const MaterialMap *maps = model.materials[model.meshMaterial[index]].maps;
        const Color base = maps[MATERIAL_MAP_DIFFUSE].color;
        const Color glow = maps[MATERIAL_MAP_EMISSION].color;
        primitive.material.color = {base.r, base.g, base.b, base.a};
        primitive.material.metallic = maps[MATERIAL_MAP_METALNESS].value;
        primitive.material.roughness = maps[MATERIAL_MAP_ROUGHNESS].value;
        primitive.material.emissive = {static_cast<float>(glow.r) / 255.0F,
                                       static_cast<float>(glow.g) / 255.0F,
                                       static_cast<float>(glow.b) / 255.0F};
        primitives.push_back(primitive);
    }
    const auto chunks = buildPaletteChunks(primitives);
    if (!chunks) {
        return false;
    }
    // Copie dans des tableaux alloués par Raylib, libérables par UnloadMesh ou freeMeshCpu.
    const auto copy = [](const auto &source) {
        using Value = typename std::decay_t<decltype(source)>::value_type;
        const auto bytes = static_cast<unsigned int>(source.size() * sizeof(Value));
        auto *target = static_cast<Value *>(MemAlloc(bytes));
        if (target != nullptr) {
            std::memcpy(target, source.data(), bytes);
        }
        return target;
    };
    std::vector<Mesh> meshes;
    for (const auto &chunk : *chunks) {
        Mesh mesh{};
        mesh.vertexCount = static_cast<int>(chunk.positions.size() / 3);
        mesh.triangleCount = static_cast<int>(chunk.indices.size() / 3);
        mesh.vertices = copy(chunk.positions);
        mesh.normals = copy(chunk.normals);
        mesh.colors = copy(chunk.colors);
        mesh.texcoords2 = copy(chunk.materials);
        mesh.tangents = copy(chunk.emissive);
        mesh.indices = copy(chunk.indices);
        if (mesh.vertices == nullptr || mesh.normals == nullptr || mesh.colors == nullptr ||
            mesh.texcoords2 == nullptr || mesh.tangents == nullptr || mesh.indices == nullptr) {
            freeMeshCpu(mesh);
            for (auto &done : meshes) {
                UnloadMesh(done);
            }
            return false;
        }
        UploadMesh(&mesh, false);
        meshes.push_back(mesh);
    }
    // Sphère englobante locale (N1.5), d'après toutes les positions du modèle.
    std::array<float, 3> low{primitives.front().positions[0], primitives.front().positions[1],
                             primitives.front().positions[2]};
    std::array<float, 3> high = low;
    for (const auto &primitive : primitives) {
        for (std::size_t index = 0; index < primitive.positions.size(); ++index) {
            const std::size_t axis = index % 3;
            low[axis] = std::min(low[axis], primitive.positions[index]);
            high[axis] = std::max(high[axis], primitive.positions[index]);
        }
    }
    palettes_.emplace(&model, PaletteModel{std::move(meshes), sphereAroundBox(low, high)});
    return true;
}

/**
 * @brief Libère les maillages palette, avec le contexte (GPU) ou sans (mémoire seule).
 * @param withContext Vrai si le contexte OpenGL est encore valide.
 * @return Aucun (void).
 */
void ToyPipeline::releasePalettes(bool withContext) noexcept {
    for (auto &[model, palette] : palettes_) {
        for (auto &mesh : palette.meshes) {
            if (withContext) {
                UnloadMesh(mesh);
            } else {
                freeMeshCpu(mesh);
            }
        }
    }
    palettes_.clear();
    paletteMode_ = -1;
}

/**
 * @brief Dessine une primitive générée, mise à l'échelle et placée, éclairée et mate.
 * @param mesh Maillage unitaire (plan ou boîte) ; rien n'est dessiné s'il n'est pas chargé.
 * @param center Centre de la primitive, en unités du monde.
 * @param size Facteurs d'échelle selon X, Y et Z, en unités du monde.
 * @param color Couleur de base opaque.
 * @return Aucun (void).
 */
void ToyPipeline::drawPrimitive(const Mesh &mesh, Vector3 center, Vector3 size, Color color) {
    // Le plateau et le socle reçoivent les ombres sans en projeter : inutiles dans la passe
    // d'ombre.
    if (pass_ == Pass::Shadow || mesh.vboId == nullptr) {
        return;
    }
    flush();
    if (pass_ == Pass::Scene) {
        const float receive = 1.0F;
        SetShaderValue(toyShader_, toyLocations_.contactReceive, &receive, SHADER_UNIFORM_FLOAT);
    }
    primitiveMaterial_.maps[MATERIAL_MAP_DIFFUSE].color = color;
    primitiveMaterial_.maps[MATERIAL_MAP_METALNESS].value = 0.0F;
    primitiveMaterial_.maps[MATERIAL_MAP_ROUGHNESS].value = kPrimitiveRoughness;
    primitiveMaterial_.maps[MATERIAL_MAP_EMISSION].color = BLACK;
    drawMeshStyled(mesh, primitiveMaterial_,
                   MatrixMultiply(MatrixScale(size.x, size.y, size.z),
                                  MatrixTranslate(center.x, center.y, center.z)),
                   DrawStyle::GroundLit);
}

/**
 * @brief Dessine un plan horizontal unitaire mis à l'échelle (plateau), éclairé.
 * @param center Centre du plan, en unités du monde.
 * @param width Côté selon X, en unités du monde.
 * @param depth Côté selon Z, en unités du monde.
 * @param color Couleur de base opaque.
 * @return Aucun (void).
 */
void ToyPipeline::drawGroundPlane(Vector3 center, float width, float depth, Color color) {
    drawPrimitive(unitPlane_, center, {width, 1.0F, depth}, color);
}

/**
 * @brief Dessine une boîte unitaire mise à l'échelle (socle du diorama), éclairée.
 * @param center Centre de la boîte, en unités du monde.
 * @param size Dimensions de la boîte, en unités du monde.
 * @param color Couleur de base opaque.
 * @return Aucun (void).
 */
void ToyPipeline::drawBox(Vector3 center, Vector3 size, Color color) {
    drawPrimitive(unitCube_, center, size, color);
}

} // namespace tinytracks::rendering
