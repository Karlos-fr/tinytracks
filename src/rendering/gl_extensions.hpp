/**
 * @file gl_extensions.hpp
 * @brief Couche isolée des quelques fonctions OpenGL absentes de rlgl (MSAA hors écran,
 *        comparaison de profondeur), avec repli propre si elles manquent.
 *
 * Toutes les fonctions utilisées existent en OpenGL 3.3, OpenGL ES 3.0 et WebGL2. Sur le bureau,
 * elles sont chargées par le chargeur de Raylib (rlGetProcAddress, c'est-à-dire GLFW) ; sous
 * Android et Emscripten, elles sont liées directement depuis <GLES3/gl3.h>. Aucun type OpenGL
 * n'est exposé : les objets sont désignés par leurs identifiants entiers.
 */
#pragma once

#include <memory>
#include <string>

/** @brief Données et traitements du rendu indépendant des API graphiques. */
namespace tinytracks::rendering {

/** @brief Table des pointeurs de fonctions OpenGL, opaque hors de gl_extensions.cpp. */
struct GlFunctionTable;

/** @brief Tampon de rendu multiéchantillonné : couleur RGBA8 et profondeur 24 bits. */
struct MultisampleTarget {
    /** @brief Identifiant du framebuffer, 0 si absent. */
    unsigned int framebuffer{};
    /** @brief Renderbuffer de couleur multiéchantillonné. */
    unsigned int colorBuffer{};
    /** @brief Renderbuffer de profondeur multiéchantillonné. */
    unsigned int depthBuffer{};
    /** @brief Largeur en pixels. */
    int width{};
    /** @brief Hauteur en pixels. */
    int height{};
    /** @brief Nombre d'échantillons effectivement demandés. */
    int samples{};
};

/**
 * @brief Pointeurs des fonctions OpenGL hors rlgl, chargés une fois par contexte.
 *
 * L'objet ne possède aucune ressource GPU ; les cibles créées sont rendues à l'appelant, qui
 * doit les détruire avant la fermeture du contexte.
 */
class GlExtensions {
public:
    /**
     * @brief Construit une couche sans fonctions chargées.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    GlExtensions();

    /**
     * @brief Oublie les pointeurs de fonctions (aucune ressource GPU possédée).
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~GlExtensions();

    /**
     * @brief Interdit la copie des pointeurs propres à un contexte.
     * @param other Couche dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    GlExtensions(const GlExtensions &other) = delete;

    /**
     * @brief Interdit l'affectation des pointeurs propres à un contexte.
     * @param other Couche dont l'affectation est interdite.
     * @return Référence à la couche si l'opération était disponible.
     */
    GlExtensions &operator=(const GlExtensions &other) = delete;

    /**
     * @brief Charge les fonctions dans le contexte courant ; à rappeler après recréation.
     * @param none Aucun paramètre.
     * @return Vrai si toutes les fonctions nécessaires au MSAA et aux ombres sont disponibles.
     */
    bool load() noexcept;

    /**
     * @brief Oublie les fonctions chargées (fermeture ou perte du contexte).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Indique si les fonctions ont toutes été trouvées.
     * @param none Aucun paramètre.
     * @return Vrai après un load() réussi.
     */
    [[nodiscard]] bool available() const noexcept;

    /**
     * @brief Retourne le nombre maximal d'échantillons MSAA du pilote.
     * @param none Aucun paramètre.
     * @return GL_MAX_SAMPLES, ou 0 si les fonctions sont indisponibles.
     */
    [[nodiscard]] int maxSamples() const noexcept;

    /**
     * @brief Décrit le GPU et la version OpenGL du contexte courant, pour les journaux.
     * @param none Aucun paramètre.
     * @return Texte « renderer | version », ou vide si indisponible.
     */
    [[nodiscard]] std::string describeContext() const;

    /**
     * @brief Crée un framebuffer multiéchantillonné complet.
     * @param width Largeur en pixels, strictement positive.
     * @param height Hauteur en pixels, strictement positive.
     * @param samples Échantillons demandés, bornés à maxSamples().
     * @return Cible valide, ou cible vide (framebuffer nul) si impossible : rendu sans MSAA.
     */
    [[nodiscard]] MultisampleTarget createMultisampleTarget(int width, int height,
                                                            int samples) const noexcept;

    /**
     * @brief Détruit une cible multiéchantillonnée et la remet à zéro.
     * @param target Cible à détruire ; sans effet si elle est vide.
     * @return Aucun (void).
     */
    void destroyMultisampleTarget(MultisampleTarget &target) const noexcept;

    /**
     * @brief Lie un framebuffer pour la lecture et l'écriture.
     * @param framebuffer Identifiant du framebuffer, 0 pour l'écran.
     * @return Aucun (void).
     */
    void bindFramebuffer(unsigned int framebuffer) const noexcept;

    /**
     * @brief Résout une cible multiéchantillonnée dans un framebuffer simple de même taille.
     * @param source Cible multiéchantillonnée lue.
     * @param destination Framebuffer de destination (couleur seule).
     * @return Aucun (void).
     */
    void resolve(const MultisampleTarget &source, unsigned int destination) const noexcept;

    /**
     * @brief Prépare une texture de profondeur à l'échantillonnage sampler2DShadow.
     *
     * Active la comparaison matérielle (COMPARE_REF_TO_TEXTURE, LEQUAL) et le filtrage
     * bilinéaire : chaque échantillon PCF en vaut alors quatre.
     * @param texture Identifiant de la texture de profondeur.
     * @return Vrai si les paramètres ont pu être appliqués.
     */
    bool enableDepthComparison(unsigned int texture) const noexcept;

    /**
     * @brief Déclare qu'un framebuffer n'a pas de tampon de couleur (carte d'ombre).
     * @param framebuffer Framebuffer ne possédant qu'une profondeur.
     * @return Vrai si l'état a pu être appliqué.
     */
    bool disableColorBuffers(unsigned int framebuffer) const noexcept;

    /**
     * @brief Lit et efface le premier code d'erreur OpenGL en attente.
     * @param none Aucun paramètre.
     * @return Code glGetError, 0 si aucune erreur ou fonctions indisponibles.
     */
    [[nodiscard]] unsigned int takeError() const noexcept;

    /**
     * @brief Attend la fin de toutes les commandes GPU (mesures et recettes uniquement).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void finish() const noexcept;

private:
    /** @brief Pointeurs typés des fonctions OpenGL, définis dans gl_extensions.cpp. */
    std::unique_ptr<GlFunctionTable> functions_;
};

} // namespace tinytracks::rendering
