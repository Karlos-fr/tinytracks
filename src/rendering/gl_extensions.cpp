/**
 * @file gl_extensions.cpp
 * @brief Charge les fonctions OpenGL hors rlgl et crée les cibles MSAA, avec repli sans MSAA.
 */
#include "rendering/gl_extensions.hpp"

#include <rlgl.h>

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
#include <GLES3/gl3.h>
#endif

#include <algorithm>
#include <array>

// Les pointeurs de fonctions OpenGL sont déclarés sans APIENTRY : la convention d'appel est
// unique sur x64, ARM64 et WebAssembly. Windows 32 bits (__stdcall) n'est pas une cible.
#if defined(_WIN32) && !defined(_WIN64)
#error "TinyTracks ne cible pas Windows 32 bits (convention d'appel OpenGL __stdcall)."
#endif

namespace {

/** @brief GL_TEXTURE_2D. */
constexpr unsigned int kGlTexture2d = 0x0DE1U;
/** @brief GL_LINEAR. */
constexpr int kGlLinear = 0x2601;
/** @brief GL_NEAREST. */
constexpr unsigned int kGlNearest = 0x2600U;
/** @brief GL_TEXTURE_MAG_FILTER. */
constexpr unsigned int kGlTextureMagFilter = 0x2800U;
/** @brief GL_TEXTURE_MIN_FILTER. */
constexpr unsigned int kGlTextureMinFilter = 0x2801U;
/** @brief GL_TEXTURE_WRAP_S. */
constexpr unsigned int kGlTextureWrapS = 0x2802U;
/** @brief GL_TEXTURE_WRAP_T. */
constexpr unsigned int kGlTextureWrapT = 0x2803U;
/** @brief GL_CLAMP_TO_EDGE. */
constexpr int kGlClampToEdge = 0x812F;
/** @brief GL_TEXTURE_COMPARE_MODE. */
constexpr unsigned int kGlTextureCompareMode = 0x884CU;
/** @brief GL_TEXTURE_COMPARE_FUNC. */
constexpr unsigned int kGlTextureCompareFunc = 0x884DU;
/** @brief GL_COMPARE_REF_TO_TEXTURE. */
constexpr int kGlCompareRefToTexture = 0x884E;
/** @brief GL_LEQUAL. */
constexpr int kGlLequal = 0x0203;
/** @brief GL_FRAMEBUFFER. */
constexpr unsigned int kGlFramebuffer = 0x8D40U;
/** @brief GL_READ_FRAMEBUFFER. */
constexpr unsigned int kGlReadFramebuffer = 0x8CA8U;
/** @brief GL_DRAW_FRAMEBUFFER. */
constexpr unsigned int kGlDrawFramebuffer = 0x8CA9U;
/** @brief GL_RENDERBUFFER. */
constexpr unsigned int kGlRenderbuffer = 0x8D41U;
/** @brief GL_RGBA8. */
constexpr unsigned int kGlRgba8 = 0x8058U;
/** @brief GL_DEPTH_COMPONENT24. */
constexpr unsigned int kGlDepthComponent24 = 0x81A6U;
/** @brief GL_COLOR_ATTACHMENT0. */
constexpr unsigned int kGlColorAttachment0 = 0x8CE0U;
/** @brief GL_DEPTH_ATTACHMENT. */
constexpr unsigned int kGlDepthAttachment = 0x8D00U;
/** @brief GL_COLOR_BUFFER_BIT. */
constexpr unsigned int kGlColorBufferBit = 0x4000U;
/** @brief GL_FRAMEBUFFER_COMPLETE. */
constexpr unsigned int kGlFramebufferComplete = 0x8CD5U;
/** @brief GL_NONE. */
constexpr unsigned int kGlNone = 0U;
/** @brief GL_MAX_SAMPLES. */
constexpr unsigned int kGlMaxSamples = 0x8D57U;
/** @brief GL_RENDERER. */
constexpr unsigned int kGlRenderer = 0x1F01U;
/** @brief GL_VERSION. */
constexpr unsigned int kGlVersion = 0x1F02U;

/**
 * @brief Charge une fonction OpenGL par son nom.
 *
 * Sur le bureau, rlGetProcAddress délègue au chargeur de la plateforme Raylib (GLFW), qui
 * trouve aussi les fonctions OpenGL 1.1 exportées directement par le pilote système.
 * @tparam Function Type pointeur de fonction attendu.
 * @param target Pointeur à renseigner ; nul si la fonction est introuvable.
 * @param name Nom OpenGL de la fonction, par exemple glBlitFramebuffer.
 * @return Vrai si la fonction a été trouvée.
 */
template <typename Function> bool loadFunction(Function &target, const char *name) noexcept {
    target = reinterpret_cast<Function>(rlGetProcAddress(name));
    return target != nullptr;
}

} // namespace

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/** @brief Pointeurs typés des fonctions OpenGL hors rlgl, valides pour un seul contexte. */
struct GlFunctionTable {
    /** @brief glGenFramebuffers. */
    void (*genFramebuffers)(int, unsigned int *){};
    /** @brief glDeleteFramebuffers. */
    void (*deleteFramebuffers)(int, const unsigned int *){};
    /** @brief glBindFramebuffer. */
    void (*bindFramebuffer)(unsigned int, unsigned int){};
    /** @brief glGenRenderbuffers. */
    void (*genRenderbuffers)(int, unsigned int *){};
    /** @brief glDeleteRenderbuffers. */
    void (*deleteRenderbuffers)(int, const unsigned int *){};
    /** @brief glBindRenderbuffer. */
    void (*bindRenderbuffer)(unsigned int, unsigned int){};
    /** @brief glRenderbufferStorageMultisample. */
    void (*renderbufferStorageMultisample)(unsigned int, int, unsigned int, int, int){};
    /** @brief glFramebufferRenderbuffer. */
    void (*framebufferRenderbuffer)(unsigned int, unsigned int, unsigned int, unsigned int){};
    /** @brief glCheckFramebufferStatus. */
    unsigned int (*checkFramebufferStatus)(unsigned int){};
    /** @brief glBlitFramebuffer. */
    void (*blitFramebuffer)(int, int, int, int, int, int, int, int, unsigned int, unsigned int){};
    /** @brief glBindTexture. */
    void (*bindTexture)(unsigned int, unsigned int){};
    /** @brief glTexParameteri. */
    void (*texParameteri)(unsigned int, unsigned int, int){};
    /** @brief glGetIntegerv. */
    void (*getIntegerv)(unsigned int, int *){};
    /** @brief glGetString. */
    const unsigned char *(*getString)(unsigned int){};
    /** @brief glDrawBuffers. */
    void (*drawBuffers)(int, const unsigned int *){};
    /** @brief glReadBuffer. */
    void (*readBuffer)(unsigned int){};
    /** @brief glGetError. */
    unsigned int (*getError)(){};
    /** @brief glFinish. */
    void (*finish)(){};
};

/**
 * @brief Construit une couche sans fonctions chargées.
 * @param none Aucun paramètre.
 * @return Aucun (constructeur).
 */
GlExtensions::GlExtensions() = default;

/**
 * @brief Oublie les pointeurs de fonctions (aucune ressource GPU possédée).
 * @param none Aucun paramètre.
 * @return Aucun (destructeur).
 */
GlExtensions::~GlExtensions() = default;

/**
 * @brief Charge les fonctions dans le contexte courant ; à rappeler après recréation.
 * @param none Aucun paramètre.
 * @return Vrai si toutes les fonctions nécessaires au MSAA et aux ombres sont disponibles.
 */
bool GlExtensions::load() noexcept {
    functions_.reset();
    GlFunctionTable table;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    // OpenGL ES 3.0 / WebGL2 : fonctions du cœur, liées statiquement.
    table.genFramebuffers = reinterpret_cast<decltype(table.genFramebuffers)>(&glGenFramebuffers);
    table.deleteFramebuffers =
        reinterpret_cast<decltype(table.deleteFramebuffers)>(&glDeleteFramebuffers);
    table.bindFramebuffer = reinterpret_cast<decltype(table.bindFramebuffer)>(&glBindFramebuffer);
    table.genRenderbuffers =
        reinterpret_cast<decltype(table.genRenderbuffers)>(&glGenRenderbuffers);
    table.deleteRenderbuffers =
        reinterpret_cast<decltype(table.deleteRenderbuffers)>(&glDeleteRenderbuffers);
    table.bindRenderbuffer =
        reinterpret_cast<decltype(table.bindRenderbuffer)>(&glBindRenderbuffer);
    table.renderbufferStorageMultisample =
        reinterpret_cast<decltype(table.renderbufferStorageMultisample)>(
            &glRenderbufferStorageMultisample);
    table.framebufferRenderbuffer =
        reinterpret_cast<decltype(table.framebufferRenderbuffer)>(&glFramebufferRenderbuffer);
    table.checkFramebufferStatus =
        reinterpret_cast<decltype(table.checkFramebufferStatus)>(&glCheckFramebufferStatus);
    table.blitFramebuffer = reinterpret_cast<decltype(table.blitFramebuffer)>(&glBlitFramebuffer);
    table.bindTexture = reinterpret_cast<decltype(table.bindTexture)>(&glBindTexture);
    table.texParameteri = reinterpret_cast<decltype(table.texParameteri)>(&glTexParameteri);
    table.getIntegerv = reinterpret_cast<decltype(table.getIntegerv)>(&glGetIntegerv);
    table.getString = reinterpret_cast<decltype(table.getString)>(&glGetString);
    table.drawBuffers = reinterpret_cast<decltype(table.drawBuffers)>(&glDrawBuffers);
    table.readBuffer = reinterpret_cast<decltype(table.readBuffer)>(&glReadBuffer);
    table.getError = reinterpret_cast<decltype(table.getError)>(&glGetError);
    table.finish = reinterpret_cast<decltype(table.finish)>(&glFinish);
    const bool complete = true;
#else
    // Chaque appel est évalué : un échec n'empêche pas de tenter les suivants (journal complet).
    const std::array found{
        loadFunction(table.genFramebuffers, "glGenFramebuffers"),
        loadFunction(table.deleteFramebuffers, "glDeleteFramebuffers"),
        loadFunction(table.bindFramebuffer, "glBindFramebuffer"),
        loadFunction(table.genRenderbuffers, "glGenRenderbuffers"),
        loadFunction(table.deleteRenderbuffers, "glDeleteRenderbuffers"),
        loadFunction(table.bindRenderbuffer, "glBindRenderbuffer"),
        loadFunction(table.renderbufferStorageMultisample, "glRenderbufferStorageMultisample"),
        loadFunction(table.framebufferRenderbuffer, "glFramebufferRenderbuffer"),
        loadFunction(table.checkFramebufferStatus, "glCheckFramebufferStatus"),
        loadFunction(table.blitFramebuffer, "glBlitFramebuffer"),
        loadFunction(table.bindTexture, "glBindTexture"),
        loadFunction(table.texParameteri, "glTexParameteri"),
        loadFunction(table.getIntegerv, "glGetIntegerv"),
        loadFunction(table.getString, "glGetString"),
        loadFunction(table.drawBuffers, "glDrawBuffers"),
        loadFunction(table.readBuffer, "glReadBuffer"),
        loadFunction(table.getError, "glGetError"),
        loadFunction(table.finish, "glFinish")};
    const bool complete = std::ranges::all_of(found, [](bool value) { return value; });
#endif
    if (!complete) {
        return false;
    }
    functions_ = std::make_unique<GlFunctionTable>(table);
    return true;
}

/**
 * @brief Oublie les fonctions chargées (fermeture ou perte du contexte).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GlExtensions::reset() noexcept {
    functions_.reset();
}

/**
 * @brief Indique si les fonctions ont toutes été trouvées.
 * @param none Aucun paramètre.
 * @return Vrai après un load() réussi.
 */
bool GlExtensions::available() const noexcept {
    return functions_ != nullptr;
}

/**
 * @brief Retourne le nombre maximal d'échantillons MSAA du pilote.
 * @param none Aucun paramètre.
 * @return GL_MAX_SAMPLES, ou 0 si les fonctions sont indisponibles.
 */
int GlExtensions::maxSamples() const noexcept {
    if (!functions_) {
        return 0;
    }
    int samples = 0;
    functions_->getIntegerv(kGlMaxSamples, &samples);
    return std::max(samples, 0);
}

/**
 * @brief Décrit le GPU et la version OpenGL du contexte courant, pour les journaux.
 * @param none Aucun paramètre.
 * @return Texte « renderer | version », ou vide si indisponible.
 */
std::string GlExtensions::describeContext() const {
    if (!functions_) {
        return {};
    }
    const auto text = [this](unsigned int name) {
        const unsigned char *value = functions_->getString(name);
        return value != nullptr ? std::string(reinterpret_cast<const char *>(value))
                                : std::string("?");
    };
    return text(kGlRenderer) + " | " + text(kGlVersion);
}

/**
 * @brief Crée un framebuffer multiéchantillonné complet.
 * @param width Largeur en pixels, strictement positive.
 * @param height Hauteur en pixels, strictement positive.
 * @param samples Échantillons demandés, bornés à maxSamples().
 * @return Cible valide, ou cible vide (framebuffer nul) si impossible : rendu sans MSAA.
 */
MultisampleTarget GlExtensions::createMultisampleTarget(int width, int height,
                                                        int samples) const noexcept {
    MultisampleTarget target;
    const int count = std::min(samples, maxSamples());
    if (!functions_ || width <= 0 || height <= 0 || count < 2) {
        return target;
    }
    const auto &gl = *functions_;
    target.width = width;
    target.height = height;
    target.samples = count;
    gl.genFramebuffers(1, &target.framebuffer);
    gl.bindFramebuffer(kGlFramebuffer, target.framebuffer);
    gl.genRenderbuffers(1, &target.colorBuffer);
    gl.bindRenderbuffer(kGlRenderbuffer, target.colorBuffer);
    gl.renderbufferStorageMultisample(kGlRenderbuffer, count, kGlRgba8, width, height);
    gl.framebufferRenderbuffer(kGlFramebuffer, kGlColorAttachment0, kGlRenderbuffer,
                               target.colorBuffer);
    gl.genRenderbuffers(1, &target.depthBuffer);
    gl.bindRenderbuffer(kGlRenderbuffer, target.depthBuffer);
    gl.renderbufferStorageMultisample(kGlRenderbuffer, count, kGlDepthComponent24, width, height);
    gl.framebufferRenderbuffer(kGlFramebuffer, kGlDepthAttachment, kGlRenderbuffer,
                               target.depthBuffer);
    const bool complete = gl.checkFramebufferStatus(kGlFramebuffer) == kGlFramebufferComplete;
    gl.bindRenderbuffer(kGlRenderbuffer, 0);
    gl.bindFramebuffer(kGlFramebuffer, 0);
    if (!complete) {
        destroyMultisampleTarget(target);
    }
    return target;
}

/**
 * @brief Détruit une cible multiéchantillonnée et la remet à zéro.
 * @param target Cible à détruire ; sans effet si elle est vide.
 * @return Aucun (void).
 */
void GlExtensions::destroyMultisampleTarget(MultisampleTarget &target) const noexcept {
    if (functions_) {
        if (target.colorBuffer != 0) {
            functions_->deleteRenderbuffers(1, &target.colorBuffer);
        }
        if (target.depthBuffer != 0) {
            functions_->deleteRenderbuffers(1, &target.depthBuffer);
        }
        if (target.framebuffer != 0) {
            functions_->deleteFramebuffers(1, &target.framebuffer);
        }
    }
    target = {};
}

/**
 * @brief Lie un framebuffer pour la lecture et l'écriture.
 * @param framebuffer Identifiant du framebuffer, 0 pour l'écran.
 * @return Aucun (void).
 */
void GlExtensions::bindFramebuffer(unsigned int framebuffer) const noexcept {
    if (functions_) {
        functions_->bindFramebuffer(kGlFramebuffer, framebuffer);
    }
}

/**
 * @brief Résout une cible multiéchantillonnée dans un framebuffer simple de même taille.
 * @param source Cible multiéchantillonnée lue.
 * @param destination Framebuffer de destination (couleur seule).
 * @return Aucun (void).
 */
void GlExtensions::resolve(const MultisampleTarget &source,
                           unsigned int destination) const noexcept {
    if (!functions_ || source.framebuffer == 0) {
        return;
    }
    functions_->bindFramebuffer(kGlReadFramebuffer, source.framebuffer);
    functions_->bindFramebuffer(kGlDrawFramebuffer, destination);
    functions_->blitFramebuffer(0, 0, source.width, source.height, 0, 0, source.width,
                                source.height, kGlColorBufferBit, kGlNearest);
    functions_->bindFramebuffer(kGlFramebuffer, destination);
}

/**
 * @brief Prépare une texture de profondeur à l'échantillonnage sampler2DShadow.
 * @param texture Identifiant de la texture de profondeur.
 * @return Vrai si les paramètres ont pu être appliqués.
 */
bool GlExtensions::enableDepthComparison(unsigned int texture) const noexcept {
    if (!functions_ || texture == 0) {
        return false;
    }
    const auto &gl = *functions_;
    gl.bindTexture(kGlTexture2d, texture);
    gl.texParameteri(kGlTexture2d, kGlTextureMinFilter, kGlLinear);
    gl.texParameteri(kGlTexture2d, kGlTextureMagFilter, kGlLinear);
    gl.texParameteri(kGlTexture2d, kGlTextureWrapS, kGlClampToEdge);
    gl.texParameteri(kGlTexture2d, kGlTextureWrapT, kGlClampToEdge);
    gl.texParameteri(kGlTexture2d, kGlTextureCompareMode, kGlCompareRefToTexture);
    gl.texParameteri(kGlTexture2d, kGlTextureCompareFunc, kGlLequal);
    gl.bindTexture(kGlTexture2d, 0);
    return true;
}

/**
 * @brief Déclare qu'un framebuffer n'a pas de tampon de couleur (carte d'ombre).
 * @param framebuffer Framebuffer ne possédant qu'une profondeur.
 * @return Vrai si l'état a pu être appliqué.
 */
bool GlExtensions::disableColorBuffers(unsigned int framebuffer) const noexcept {
    if (!functions_ || framebuffer == 0) {
        return false;
    }
    // Sans cela, OpenGL 3.3 peut juger incomplet un framebuffer sans attache de couleur.
    const unsigned int none = kGlNone;
    functions_->bindFramebuffer(kGlFramebuffer, framebuffer);
    functions_->drawBuffers(1, &none);
    functions_->readBuffer(kGlNone);
    functions_->bindFramebuffer(kGlFramebuffer, 0);
    return true;
}

/**
 * @brief Lit et efface le premier code d'erreur OpenGL en attente.
 * @param none Aucun paramètre.
 * @return Code glGetError, 0 si aucune erreur ou fonctions indisponibles.
 */
unsigned int GlExtensions::takeError() const noexcept {
    return functions_ ? functions_->getError() : 0U;
}

/**
 * @brief Attend la fin de toutes les commandes GPU (mesures et recettes uniquement).
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GlExtensions::finish() const noexcept {
    if (functions_) {
        functions_->finish();
    }
}

} // namespace tinytracks::rendering
