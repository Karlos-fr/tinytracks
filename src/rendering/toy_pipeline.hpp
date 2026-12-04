/**
 * @file toy_pipeline.hpp
 * @brief Chaîne d'image du rendu « jouet » : carte d'ombre, scène MSAA hors écran, tilt-shift
 *        et étalonnage, interne au backend Raylib.
 *
 * Ordre d'une image : passe d'ombre (profondeur vue du soleil) → scène éclairée dans un tampon
 * multiéchantillonné, résolu dans une texture → flou de maquette séparable en résolution
 * réduite → composition, étalonnage et vignettage dans l'écran. L'interface 2D est dessinée
 * ensuite par l'appelant, nette, par-dessus. Toutes les ressources GPU sont possédées ici et
 * doivent être libérées par release() avant CloseWindow.
 */
#pragma once

#include "rendering/gl_extensions.hpp"
#include "rendering/shadow_fit.hpp"
#include "rendering/toy_look.hpp"
#include "rendering/view_volume.hpp"

#include <raylib.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Manière de dessiner un modèle selon son rôle dans la scène. */
enum class DrawStyle : std::uint8_t {
    /** @brief Éclairé, projette une ombre et reçoit les ombres de contact (rails, sol, décor). */
    GroundLit,
    /** @brief Éclairé et projetant une ombre, sans ombre de contact sur lui-même (véhicules). */
    VehicleLit,
    /** @brief Éclairé sans projeter d'ombre (aperçu, groupe soulevé, fantôme de collage). */
    LitNoCast,
    /** @brief Shader Raylib par défaut, ni éclairage ni ombre (passes additives, ombre factice). */
    Flat,
};

/** @brief Empreinte au sol d'une caisse de véhicule, pour son ombre de contact. */
struct ContactShadow {
    /** @brief Abscisse du centre, en unités du monde. */
    float centerX{};
    /** @brief Ordonnée Z du centre, en unités du monde. */
    float centerZ{};
    /** @brief Composante X de l'axe avant normalisé. */
    float forwardX{};
    /** @brief Composante Z de l'axe avant normalisé. */
    float forwardZ{1.0F};
    /** @brief Demi-longueur le long de l'axe avant, en unités du monde. */
    float halfLength{};
    /** @brief Demi-largeur, en unités du monde. */
    float halfWidth{};
    /**
     * @brief Hauteur monde de la voie sous la caisse, en unités : l'ombre ne s'applique qu'au
     *        voisinage de cette hauteur, pas au sol sous un train posé en hauteur.
     */
    float baseY{};
};

/**
 * @brief Nombre maximal d'ombres de contact transmises au shader toy.fs : les caisses les plus
 *        proches de la cible de la caméra, tous trains et wagons confondus (8 depuis N3.5, pour
 *        que plusieurs trains proches gardent chacun les leurs).
 */
inline constexpr std::size_t kMaxContactShadows{8};

/** @brief Possède les shaders et les cibles de la chaîne d'image et dessine les modèles. */
class ToyPipeline {
public:
    /**
     * @brief Construit une chaîne vide, sans ressource GPU.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    ToyPipeline() = default;

    /**
     * @brief Libère les ressources si le contexte est encore ouvert, sinon les abandonne.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~ToyPipeline();

    /**
     * @brief Interdit la copie des handles GPU.
     * @param other Chaîne dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    ToyPipeline(const ToyPipeline &other) = delete;

    /**
     * @brief Interdit l'affectation des handles GPU.
     * @param other Chaîne dont l'affectation est interdite.
     * @return Référence à la chaîne si l'opération était disponible.
     */
    ToyPipeline &operator=(const ToyPipeline &other) = delete;

    /**
     * @brief Compile les shaders du dialecte du contexte et crée la carte d'ombre.
     *
     * Le dialecte suit la version OpenGL de Raylib : glsl330 sur le bureau, glsl300es sous
     * OpenGL ES 3.0 / WebGL2. Sans extensions OpenGL, la chaîne fonctionne sans MSAA ni ombres
     * projetées plutôt que d'échouer.
     * @param shaderRoot Dossier assets/shaders contenant glsl330 et glsl300es.
     * @param settings Ambiance, qualité et flou de profondeur initiaux.
     * @return Vrai si les quatre programmes sont compilés ; faux laisse la chaîne inactive.
     */
    bool load(const std::filesystem::path &shaderRoot, RenderSettings settings);

    /**
     * @brief Prépare un chargement par étapes (écran de chargement fluide) : chaque appel à
     *        compileNextProgram compile un seul programme, puis finishLoad crée la carte d'ombre.
     * @param shaderRoot Dossier assets/shaders contenant glsl330 et glsl300es.
     * @return Aucun (void).
     */
    void beginLoad(const std::filesystem::path &shaderRoot);

    /**
     * @brief Compile le prochain programme du chargement préparé par beginLoad ; un échec est
     *        constaté par finishLoad.
     * @param none Aucun paramètre.
     * @return Vrai s'il reste un programme à compiler.
     */
    bool compileNextProgram();

    /**
     * @brief Termine le chargement par étapes une fois les quatre programmes tentés : emplacements
     *        des uniformes, primitives, extensions OpenGL et carte d'ombre.
     * @param settings Ambiance, qualité et flou de profondeur initiaux.
     * @return Vrai si les quatre programmes sont compilés et la chaîne prête ; sinon ils sont
     *         libérés et la chaîne reste inactive (comme load).
     */
    bool finishLoad(RenderSettings settings);

    /**
     * @brief Libère shaders, cibles et textures de profondeur ; à appeler avant CloseWindow.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void release() noexcept;

    /**
     * @brief Indique si la chaîne complète est utilisable.
     * @param none Aucun paramètre.
     * @return Vrai après un load() réussi et avant release().
     */
    [[nodiscard]] bool ready() const noexcept;

    /**
     * @brief Change l'ambiance, la qualité et le flou ; recrée la carte d'ombre et les cibles si
     *        la qualité change (le flou de profondeur n'agit qu'au prochain preparePostProcess).
     * @param settings Nouveaux réglages.
     * @return Aucun (void).
     */
    void applySettings(RenderSettings settings);

    /**
     * @brief Consulte l'ambiance active.
     * @param none Aucun paramètre.
     * @return Paramètres de lumière et de post-traitement.
     */
    [[nodiscard]] const Ambience &ambience() const noexcept;

    /**
     * @brief Remplace l'ambiance pour les prochaines images (cycle jour/nuit, P8.B1), sans
     *        toucher à la qualité ni aux cibles.
     * @param ambience Ambiance de l'image.
     * @return Aucun (void).
     */
    void setAmbience(const Ambience &ambience) noexcept;

    /**
     * @brief Remplace les lumières locales de la prochaine passe de scène (P8.B2) ; au-delà de
     *        kMaxLocalLights, les suivantes sont ignorées.
     * @param lights Lumières de l'image, les plus importantes d'abord.
     * @return Aucun (void).
     */
    void setLocalLights(std::span<const LocalLight> lights) noexcept;

    /**
     * @brief Donne la carte des traces dans la neige de la prochaine passe de scène (P8.B4).
     * @param texture Identifiant OpenGL de la texture en niveaux de gris (0 : pas de traces),
     *        possédée par l'appelant.
     * @param halfExtent Demi-côté du plateau couvert par la carte, en unités.
     * @return Aucun (void).
     */
    void setSnowTracks(unsigned texture, float halfExtent) noexcept;

    /**
     * @brief Nombre d'échantillons MSAA réellement utilisés.
     * @param none Aucun paramètre.
     * @return 0 si le rendu hors écran est fait sans MSAA (repli ou qualité basse).
     */
    [[nodiscard]] int activeMsaaSamples() const noexcept;

    /**
     * @brief Indique si les ombres projetées du soleil sont disponibles (recettes et inspection).
     * @param none Aucun paramètre.
     * @return Vrai si la carte d'ombre et la comparaison de profondeur sont prêtes.
     */
    [[nodiscard]] bool shadowsAvailable() const noexcept;

    /**
     * @brief Côté de la carte d'ombre active.
     * @param none Aucun paramètre.
     * @return Taille en texels, 0 sans ombres.
     */
    [[nodiscard]] int shadowMapSize() const noexcept;

    /**
     * @brief Accède à la couche d'extensions OpenGL, pour les recettes et l'inspection (erreurs
     *        OpenGL, synchronisation).
     * @param none Aucun paramètre.
     * @return Référence valable pendant la vie de la chaîne.
     */
    [[nodiscard]] const GlExtensions &extensions() const noexcept;

    /**
     * @brief Prépare une image : cibles à la taille demandée, caméra, soleil et contacts.
     * @param width Largeur de l'image en pixels de rendu.
     * @param height Hauteur de l'image en pixels de rendu.
     * @param camera Caméra 3D de la scène.
     * @param frustum Projection du soleil, ou absence pour désactiver les ombres projetées.
     * @param contacts Ombres de contact, dont seules les kMaxContactShadows premières servent.
     * @return Aucun (void).
     */
    void beginFrame(int width, int height, const Camera3D &camera,
                    const std::optional<ShadowFrustum> &frustum,
                    std::span<const ContactShadow> contacts);

    /**
     * @brief Ouvre la passe d'ombre : les dessins suivants écrivent la profondeur du soleil.
     * @param none Aucun paramètre.
     * @return Vrai si la passe est ouverte ; faux sans ombres (ne pas appeler endShadowPass).
     */
    bool beginShadowPass();

    /**
     * @brief Ferme la passe d'ombre.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void endShadowPass();

    /**
     * @brief Ouvre la passe de scène hors écran (MSAA si disponible) en mode 3D.
     * @param background Couleur de fond hors du plateau.
     * @return Aucun (void).
     */
    void beginScenePass(Color background);

    /**
     * @brief Ferme la passe de scène et résout le MSAA dans la texture nette.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void endScenePass();

    /**
     * @brief Calcule le flou de maquette séparable dans les deux cibles de résolution réduite.
     *
     * Première étape du post-traitement, à appeler hors de toute BeginTextureMode de l'appelant.
     * La force passe par effectiveTiltStrength : flou de profondeur désactivé, aucune passe
     * de flou n'est dessinée et composite() n'utilise que la scène nette.
     * @param tiltStrength Force du flou de maquette, de 0 (aucun) à 1 (ambiance complète).
     * @return Aucun (void).
     */
    void preparePostProcess(float tiltStrength);

    /**
     * @brief Compose l'image finale (net/flou, étalonnage, vignettage) dans la cible courante.
     *
     * Seconde étape du post-traitement, après preparePostProcess : la cible courante peut être
     * l'écran ou une texture de la taille de l'image (recettes).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void composite();

    /**
     * @brief Dessine un modèle primitive par primitive avec ses paramètres de matière.
     *
     * Hors passe (chaîne inactive), le modèle est dessiné avec le shader Raylib par défaut.
     * Dans la passe d'ombre, seuls les styles qui projettent une ombre sont dessinés.
     * @param model Modèle chargé ; ses couleurs de matière ne sont modifiées que pendant l'appel.
     * @param transform Transformation du monde appliquée après model.transform.
     * @param tint Teinte multipliée à la couleur de base, opacité comprise.
     * @param style Rôle du modèle (éclairage, ombre portée, ombre de contact).
     * @return Aucun (void).
     */
    void drawModel(const Model &model, const Matrix &transform, Color tint, DrawStyle style);

    /**
     * @brief Prépare la version palette d'un modèle chargé (N1.2) : ses primitives fusionnées en
     *        un maillage par tranche de 65 535 sommets, matière portée par chaque sommet. drawModel
     *        dessine ensuite ce modèle en un envoi par tranche dans les passes d'ombre et de
     *        scène ; les passes plates gardent le dessin par primitive.
     * @param model Modèle chargé dont l'adresse reste stable jusqu'à release() ; un modèle déjà
     *        préparé, ou impossible à fusionner, est ignoré.
     * @return Vrai si le modèle dispose d'une version palette après l'appel.
     */
    bool preparePalette(const Model &model);

    /**
     * @brief Dessine les instances en attente (N1.3). drawModel met en attente les modèles
     *        palette opaques (styles GroundLit et VehicleLit) et les dessine par lots, un envoi
     *        par modèle et par style ; l'appelant doit vider la file avant tout changement d'état
     *        qui ne doit pas s'appliquer à eux (mélange additif, masque de profondeur, test de
     *        profondeur) et avant les dessins translucides qui doivent les recouvrir. La fin
     *        d'une passe et tout dessin non mis en attente vident la file d'eux-mêmes.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void flush();

    /**
     * @brief Active ou non le dessin instancié (recettes de comparaison) ; actif par défaut
     *        lorsque le contexte le permet (OpenGL 3.3 ou ES 3.0).
     * @param enabled Vrai pour mettre en attente et instancier les modèles palette opaques.
     * @return Aucun (void).
     */
    void setInstancing(bool enabled);

    /**
     * @brief Volume vu par la passe ouverte (N1.5), pour écarter ce qui ne peut pas y laisser de
     *        fragment (ampoules, halos, particules).
     * @param none Aucun paramètre.
     * @return Volume de la caméra (scène) ou du soleil (ombre) ; hors passe, un volume qui
     *         contient tout.
     */
    [[nodiscard]] const ViewVolume &passVolume() const noexcept;

    /**
     * @brief Compte les modèles écartés hors du volume des passes depuis le chargement (recettes).
     * @param none Aucun paramètre.
     * @return Nombre de dessins de modèles évités, toutes passes confondues.
     */
    [[nodiscard]] std::size_t modelsCulled() const noexcept;

    /**
     * @brief Compte les lumières locales écartées hors du cadre depuis le chargement (N1.7).
     * @param none Aucun paramètre.
     * @return Nombre de lumières retenues par setLocalLights mais non envoyées au shader.
     */
    [[nodiscard]] std::size_t lightsSkipped() const noexcept;

    /**
     * @brief Active ou non le cache de la carte d'ombre (N1.6, recettes de comparaison) ; actif
     *        par défaut. La carte de l'image précédente est réutilisée telle quelle si les mêmes
     *        objets sont aux mêmes places, vus du même soleil et avec le même cadrage ; sinon
     *        elle est entièrement redessinée.
     * @param enabled Vrai pour activer le cache.
     * @return Aucun (void).
     */
    void setShadowCaching(bool enabled);

    /**
     * @brief Compte les images dont la carte d'ombre a été réutilisée telle quelle (recettes).
     * @param none Aucun paramètre.
     * @return Nombre de passes d'ombre sans aucun dessin depuis le chargement.
     */
    [[nodiscard]] std::size_t shadowReuses() const noexcept;

    /**
     * @brief Compte les instances dessinées par lots depuis le chargement (recettes).
     * @param none Aucun paramètre.
     * @return Nombre d'instances envoyées par glDrawElementsInstanced, toutes passes confondues.
     */
    [[nodiscard]] std::size_t instancesDrawn() const noexcept;

    /**
     * @brief Dessine un plan horizontal unitaire mis à l'échelle (plateau), éclairé.
     * @param center Centre du plan, en unités du monde.
     * @param width Côté selon X, en unités du monde.
     * @param depth Côté selon Z, en unités du monde.
     * @param color Couleur de base opaque.
     * @return Aucun (void).
     */
    void drawGroundPlane(Vector3 center, float width, float depth, Color color);

    /**
     * @brief Dessine une boîte unitaire mise à l'échelle (socle du diorama), éclairée.
     * @param center Centre de la boîte, en unités du monde.
     * @param size Dimensions de la boîte, en unités du monde.
     * @param color Couleur de base opaque.
     * @return Aucun (void).
     */
    void drawBox(Vector3 center, Vector3 size, Color color);

private:
    /** @brief Passe en cours, qui décide du shader utilisé par drawModel. */
    enum class Pass : std::uint8_t {
        /** @brief Hors passe : shader par défaut (chaîne inactive ou repli). */
        None,
        /** @brief Profondeur vue du soleil. */
        Shadow,
        /** @brief Scène éclairée hors écran. */
        Scene,
    };

    /**
     * @brief Emplacements des uniformes de toy.fs, lus une fois au chargement plutôt qu'à chaque
     *        image ou à chaque maillage (N1.1) ; -1 si l'uniforme est absent.
     */
    struct ToyLocations {
        /** @brief Métal de la matière (uMetallic), de 0 à 1. */
        int metallic{-1};
        /** @brief Rugosité de la matière (uRoughness), de 0 à 1. */
        int roughness{-1};
        /** @brief Couleur émissive de la matière (uEmissive), multipliée par l'ambiance. */
        int emissive{-1};
        /** @brief Réception des ombres de contact (uContactReceive) : 1 au sol, 0 véhicules. */
        int contactReceive{-1};
        /** @brief Direction vers le soleil (uSunDir). */
        int sunDir{-1};
        /** @brief Couleur du soleil (uSunColor). */
        int sunColor{-1};
        /** @brief Ambiance venant du ciel (uSkyColor). */
        int skyColor{-1};
        /** @brief Ambiance venant du sol (uGroundColor). */
        int groundColor{-1};
        /** @brief Enveloppement de l'éclairage (uWrap). */
        int wrap{-1};
        /** @brief Couleur du liseré (uRimColor). */
        int rimColor{-1};
        /** @brief Force du spéculaire (uSpecStrength). */
        int specStrength{-1};
        /** @brief Direction vers la caméra (uViewDir). */
        int viewDir{-1};
        /** @brief Lumière ajoutée dans l'ombre (uShadowFill). */
        int shadowFill{-1};
        /** @brief Nombre de lumières locales (uLightCount). */
        int lightCount{-1};
        /** @brief Positions et portées des lumières locales (uLightPos). */
        int lightPos{-1};
        /** @brief Couleurs des lumières locales (uLightColor). */
        int lightColor{-1};
        /** @brief Axes et cônes des projecteurs (uLightSpot). */
        int lightSpot{-1};
        /** @brief Multiplicateur de l'émissif (uEmissiveBoost). */
        int emissiveBoost{-1};
        /** @brief Force des ombres projetées (uShadowStrength). */
        int shadowStrength{-1};
        /** @brief Neige tenue (uSnowCover). */
        int snowCover{-1};
        /** @brief Sol mouillé (uWetness). */
        int wetness{-1};
        /** @brief Activation des ombres projetées (uShadowsOn). */
        int shadowsOn{-1};
        /** @brief Vue × projection du soleil (uLightVP). */
        int lightVP{-1};
        /** @brief Taille d'un texel de la carte d'ombre (uShadowTexel). */
        int shadowTexel{-1};
        /** @brief Biais de profondeur (uDepthBias). */
        int depthBias{-1};
        /** @brief Décalage le long de la normale (uNormalOffset). */
        int normalOffset{-1};
        /** @brief Rayon du filtrage PCF (uShadowRadius). */
        int shadowRadius{-1};
        /** @brief Nombre d'échantillons PCF (uPcfSamples). */
        int pcfSamples{-1};
        /** @brief Boîtes des ombres de contact (uContactBox). */
        int contactBox{-1};
        /** @brief Demi-tailles des ombres de contact (uContactHalf). */
        int contactHalf{-1};
        /** @brief Hauteurs de base des ombres de contact (uContactBase). */
        int contactBase{-1};
        /** @brief Nombre d'ombres de contact (uContactCount). */
        int contactCount{-1};
        /** @brief Force des ombres de contact (uContactStrength). */
        int contactStrength{-1};
        /** @brief Échantillonneur de la carte d'ombre (uShadowMap). */
        int shadowMap{-1};
        /** @brief Échantillonneur des traces dans la neige (uSnowTracks). */
        int snowTracks{-1};
        /** @brief Activation des traces dans la neige (uTracksOn). */
        int tracksOn{-1};
        /** @brief Demi-côté couvert par la carte des traces (uTrackHalf). */
        int trackHalf{-1};
        /** @brief Matière lue sur les sommets d'un maillage palette (uPaletteOn, N1.2). */
        int paletteOn{-1};
        /** @brief Matrices et teinte lues dans les attributs d'instance (uInstanced, N1.3). */
        int instanced{-1};
    };

    /** @brief Clé d'un lot dans une signature de passe d'ombre. */
    struct RunKey {
        /** @brief Modèle du lot (non possédé). */
        const Model *model{};
        /** @brief Style du lot. */
        DrawStyle style{DrawStyle::GroundLit};
        /** @brief Nombre de flottants des instances du lot. */
        std::size_t floats{};

        /**
         * @brief Compare deux clés membre à membre.
         * @param other Clé comparée.
         * @return Vrai si modèle, style et taille sont égaux.
         */
        bool operator==(const RunKey &other) const = default;
    };

    /** @brief Contenu exact d'une passe d'ombre : lots puis données des instances. */
    struct ShadowSignature {
        /** @brief Clés des lots, dans l'ordre. */
        std::vector<RunKey> keys;
        /** @brief Données de toutes les instances (matrices MVP comprises, donc soleil compris). */
        std::vector<float> data;

        /**
         * @brief Compare deux signatures exactement.
         * @param other Signature comparée.
         * @return Vrai si clés et données sont identiques au bit près (pas de NaN produits).
         */
        bool operator==(const ShadowSignature &other) const = default;
    };

    /** @brief Version palette d'un modèle (N1.2) et sa sphère englobante (N1.5). */
    struct PaletteModel {
        /** @brief Maillages palette, une tranche par 65 535 sommets au plus. */
        std::vector<Mesh> meshes;
        /** @brief Sphère englobante dans le repère du modèle (avant model.transform). */
        BoundingSphere bounds;
    };

    /** @brief Lot d'instances d'un même modèle palette et d'un même style (N1.3). */
    struct InstanceRun {
        /** @brief Modèle dessiné (non possédé). */
        const Model *model{};
        /** @brief Maillages palette du modèle (non possédés, tenus par palettes_). */
        const std::vector<Mesh> *meshes{};
        /** @brief Style commun aux instances. */
        DrawStyle style{DrawStyle::GroundLit};
        /** @brief Données des instances, kInstanceFloats flottants chacune, dans l'ordre. */
        std::vector<float> data;
        /** @brief Première instance du lot dans le tampon envoyé au GPU. */
        std::size_t first{};
    };

    /** @brief Emplacements des uniformes de tiltshift.fs, lus une fois au chargement (N1.1). */
    struct TiltLocations {
        /** @brief Direction de la passe de flou (uDirection). */
        int direction{-1};
        /** @brief Taille de la cible, en pixels (uOutSize). */
        int outSize{-1};
        /** @brief Taille d'un texel de la source (uSourceTexel). */
        int sourceTexel{-1};
        /** @brief Centre de la bande nette (uFocusCenter). */
        int focusCenter{-1};
        /** @brief Demi-hauteur de la bande nette (uFocusHalf). */
        int focusHalf{-1};
        /** @brief Largeur de la transition (uFocusFalloff). */
        int focusFalloff{-1};
        /** @brief Rayon maximal du flou (uMaxRadius). */
        int maxRadius{-1};
        /** @brief Texture source (uSource). */
        int source{-1};
    };

    /** @brief Emplacements des uniformes de grade.fs, lus une fois au chargement (N1.1). */
    struct GradeLocations {
        /** @brief Taille de l'image, en pixels (uOutSize). */
        int outSize{-1};
        /** @brief Centre de la bande nette (uFocusCenter). */
        int focusCenter{-1};
        /** @brief Demi-hauteur de la bande nette (uFocusHalf). */
        int focusHalf{-1};
        /** @brief Largeur de la transition (uFocusFalloff). */
        int focusFalloff{-1};
        /** @brief Force du flou de maquette (uTiltOn). */
        int tiltOn{-1};
        /** @brief Teinte de l'étalonnage (uTint). */
        int tint{-1};
        /** @brief Relèvement des noirs (uLift). */
        int lift{-1};
        /** @brief Contraste (uContrast). */
        int contrast{-1};
        /** @brief Saturation (uSaturation). */
        int saturation{-1};
        /** @brief Force du vignettage (uVignette). */
        int vignette{-1};
        /** @brief Couleur du vignettage (uVignetteColor). */
        int vignetteColor{-1};
        /** @brief Scène nette (uSharp). */
        int sharp{-1};
        /** @brief Scène floutée (uBlurred). */
        int blurred{-1};
    };

    /**
     * @brief Lit une fois les emplacements des uniformes des trois shaders éclairés et
     *        post-traités (N1.1).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void cacheLocations();

    /**
     * @brief Crée la carte d'ombre de la qualité active, ou désactive les ombres.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void createShadowMap();

    /**
     * @brief Libère la carte d'ombre.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releaseShadowMap() noexcept;

    /**
     * @brief Recrée les cibles de couleur si la taille ou la qualité ont changé.
     * @param width Largeur de l'image en pixels de rendu.
     * @param height Hauteur de l'image en pixels de rendu.
     * @return Aucun (void).
     */
    void ensureTargets(int width, int height);

    /**
     * @brief Libère la scène, les deux cibles de flou et le tampon MSAA.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releaseTargets() noexcept;

    /**
     * @brief Envoie au shader toy.fs les uniformes d'ambiance, d'ombre et de contact.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void uploadSceneUniforms();

    /**
     * @brief Dessine une primitive générée, mise à l'échelle et placée, éclairée et mate.
     * @param mesh Maillage unitaire (plan ou boîte) ; rien n'est dessiné s'il n'est pas chargé.
     * @param center Centre de la primitive, en unités du monde.
     * @param size Facteurs d'échelle selon X, Y et Z, en unités du monde.
     * @param color Couleur de base opaque.
     * @return Aucun (void).
     */
    void drawPrimitive(const Mesh &mesh, Vector3 center, Vector3 size, Color color);

    /**
     * @brief Dessine un maillage avec un matériau en fixant ses uniformes de matière.
     * @param mesh Maillage à dessiner.
     * @param material Matériau dont la couleur de base a déjà reçu la teinte.
     * @param transform Transformation complète du maillage.
     * @param style Rôle du maillage.
     * @return Aucun (void).
     */
    void drawMeshStyled(const Mesh &mesh, const Material &material, const Matrix &transform,
                        DrawStyle style);

    /**
     * @brief Bascule toy.fs entre la matière des sommets (palette) et celle des uniformes, sans
     *        renvoyer une valeur inchangée.
     * @param on Vrai pour un maillage palette.
     * @return Aucun (void).
     */
    void setPaletteMode(bool on);

    /**
     * @brief Met une instance en attente dans le lot de son modèle et de son style.
     * @param model Modèle palette.
     * @param meshes Maillages palette du modèle.
     * @param full Transformation complète (model.transform puis placement).
     * @param tint Teinte de l'instance.
     * @param style Style opaque (GroundLit ou VehicleLit).
     * @return Vrai si l'instance est en attente ; faux si elle doit être dessinée seule
     *         (matrice non affine ou projection non orthographique).
     */
    bool enqueue(const Model &model, const std::vector<Mesh> &meshes, const Matrix &full,
                 Color tint, DrawStyle style);

    /**
     * @brief Envoie la réception des ombres de contact de toy.fs selon le style.
     * @param style Style du dessin.
     * @return Aucun (void).
     */
    void setContactReceive(DrawStyle style);

    /**
     * @brief Envoie au GPU et dessine tous les lots en attente, sans vider la file.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void drawRuns();

    /**
     * @brief Relève la signature des lots en attente.
     * @param signature Signature remplie, vidée d'abord.
     * @return Aucun (void).
     */
    void collectSignature(ShadowSignature &signature) const;

    /**
     * @brief Abandonne l'enregistrement de la passe d'ombre : carte effacée, instances dessinées,
     *        cache invalidé.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void abandonShadowRecording();

    /**
     * @brief Ferme une passe d'ombre enregistrée : réutilisation de la carte si rien n'a changé,
     *        dessin complet sinon.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void resolveShadowRecording();

    /**
     * @brief Libère les maillages palette, avec le contexte (GPU) ou sans (mémoire seule).
     * @param withContext Vrai si le contexte OpenGL est encore valide.
     * @return Aucun (void).
     */
    void releasePalettes(bool withContext) noexcept;

    /** @brief Couche des fonctions OpenGL hors rlgl. */
    GlExtensions gl_;
    /** @brief Réglages actifs. */
    RenderSettings settings_{};
    /** @brief Ambiance active, déduite de settings_. */
    Ambience ambience_{ambienceFor(AmbiencePreset::GoldenAfternoon)};
    /** @brief Lumières locales de l'image, valides sur les localLightCount_ premières. */
    std::array<LocalLight, kMaxLocalLights> localLights_{};
    /** @brief Nombre de lumières locales valides. */
    std::size_t localLightCount_{};
    /** @brief Texture des traces dans la neige (non possédée), 0 sans traces. */
    unsigned snowTracks_{};
    /** @brief Demi-côté du plateau couvert par la carte des traces, en unités. */
    float snowTrackHalf_{1.0F};
    /** @brief Coût GPU actif, déduit de settings_. */
    QualitySettings quality_{qualitySettingsFor(RenderQuality::High)};
    /** @brief Vrai entre un load() réussi et release(). */
    bool ready_{};
    /** @brief Dossier des shaders du dialecte du contexte, fixé par beginLoad. */
    std::filesystem::path loadDirectory_;
    /** @brief Prochain programme de compileNextProgram, de 0 à 3 ; -1 sans chargement préparé. */
    int loadStepIndex_{-1};
    /** @brief Vrai si le contexte est OpenGL ES (dialecte glsl300es), fixé par beginLoad. */
    bool loadEmbedded_{};
    /** @brief Éclairage stylisé des modèles. */
    Shader toyShader_{};
    /** @brief Passe de profondeur du soleil. */
    Shader depthShader_{};
    /** @brief Flou de maquette séparable. */
    Shader tiltShader_{};
    /** @brief Composition, étalonnage et vignettage. */
    Shader gradeShader_{};
    /** @brief Emplacements des uniformes de toyShader_. */
    ToyLocations toyLocations_{};
    /** @brief Emplacements des uniformes de tiltShader_. */
    TiltLocations tiltLocations_{};
    /** @brief Emplacements des uniformes de gradeShader_. */
    GradeLocations gradeLocations_{};
    /** @brief Carte d'ombre : framebuffer et texture de profondeur seule (texture.id nul). */
    RenderTexture2D shadowTarget_{};
    /** @brief Vrai si shadowTarget_ est complet et comparable. */
    bool shadowsAvailable_{};
    /** @brief Scène nette résolue (couleur filtrée bilinéairement). */
    RenderTexture2D sceneTarget_{};
    /** @brief Première passe du flou (horizontale), en résolution réduite. */
    RenderTexture2D blurTargetA_{};
    /** @brief Seconde passe du flou (verticale), en résolution réduite. */
    RenderTexture2D blurTargetB_{};
    /** @brief Tampon multiéchantillonné de la scène, vide sans MSAA. */
    MultisampleTarget multisample_{};
    /** @brief Largeur des cibles actuelles, 0 si absentes. */
    int targetWidth_{};
    /** @brief Hauteur des cibles actuelles, 0 si absentes. */
    int targetHeight_{};
    /** @brief Vrai si les cibles doivent être recréées (qualité changée). */
    bool targetsDirty_{true};
    /** @brief Plan unitaire horizontal (normales +Y) servant au plateau. */
    Mesh unitPlane_{};
    /** @brief Boîte unitaire centrée servant au socle du diorama. */
    Mesh unitCube_{};
    /** @brief Matériau par défaut réutilisé pour les primitives générées. */
    Material primitiveMaterial_{};
    /**
     * @brief Maillages palette de chaque modèle préparé, indexés par l'adresse du modèle (non
     *        possédé) ; possédés ici et libérés par release().
     */
    std::unordered_map<const Model *, PaletteModel> palettes_;
    /** @brief Dernière valeur envoyée à uPaletteOn : -1 inconnue, 0 uniformes, 1 palette. */
    int paletteMode_{-1};
    /** @brief Emplacement de uInstanced dans depthShader_ (N1.3). */
    int depthInstancedLocation_{-1};
    /** @brief Vrai si les modèles palette opaques sont mis en attente et instanciés. */
    bool instancing_{true};
    /** @brief Lots d'instances, valides sur les runCount_ premiers (capacité réutilisée). */
    std::vector<InstanceRun> runs_;
    /** @brief Nombre de lots en attente. */
    std::size_t runCount_{};
    /** @brief Données de tous les lots, contiguës, envoyées en une fois au GPU. */
    std::vector<float> instanceUpload_;
    /** @brief Tampon GPU des instances (0 s'il n'existe pas encore). */
    unsigned instanceBuffer_{};
    /** @brief Taille du tampon GPU des instances, en octets. */
    std::size_t instanceCapacity_{};
    /** @brief Instances dessinées par lots depuis le chargement. */
    std::size_t instancesDrawn_{};
    /** @brief Volume vu par la passe ouverte ; contient tout hors passe (N1.5). */
    ViewVolume passVolume_;
    /** @brief Dessins de modèles écartés hors du volume depuis le chargement. */
    std::size_t modelsCulled_{};
    /** @brief Lumières locales écartées hors du cadre depuis le chargement (N1.7). */
    std::size_t lightsSkipped_{};
    /** @brief Vrai si le cache de la carte d'ombre est autorisé. */
    bool shadowCaching_{true};
    /** @brief Vrai si la carte d'ombre correspond à cachedShadow_. */
    bool shadowCacheValid_{};
    /** @brief Vrai pendant une passe d'ombre enregistrée (dessin différé à la fermeture). */
    bool shadowRecording_{};
    /** @brief Signature de la carte d'ombre actuelle. */
    ShadowSignature cachedShadow_;
    /** @brief Signature de la passe d'ombre en cours. */
    ShadowSignature currentShadow_;
    /** @brief Passes d'ombre réutilisées telles quelles depuis le chargement. */
    std::size_t shadowReuses_{};
    /**
     * @brief Capture le volume de la passe qui vient d'ouvrir, d'après les matrices courantes de
     *        rlgl (vue puis projection).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void capturePassVolume();
    /** @brief Passe ouverte (ombre, scène ou aucune), qui choisit le shader de drawModel. */
    Pass pass_{Pass::None};
    /** @brief Caméra de l'image en cours. */
    Camera3D camera_{};
    /** @brief Projection du soleil de l'image en cours, absente sans ombres. */
    std::optional<ShadowFrustum> frustum_;
    /** @brief Ombres de contact de l'image en cours. */
    std::array<ContactShadow, kMaxContactShadows> contacts_{};
    /** @brief Nombre d'ombres de contact valides dans contacts_. */
    int contactCount_{};
    /** @brief Force du flou calculée par preparePostProcess, 0 si aucun flou n'est prêt. */
    float postTilt_{};
};

} // namespace tinytracks::rendering
