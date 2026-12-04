/**
 * @file raylib_renderer.hpp
 * @brief Backend Raylib et accès à la fenêtre sans exposer de types Raylib.
 */
#pragma once

#include "platform/common/services.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/supports.hpp"
#include "rendering/draw_world.hpp"
#include "rendering/loading_screen.hpp"
#include "rendering/raylib_model.hpp"
#include "rendering/renderer.hpp"
#include "rendering/toy_look.hpp"
#include "rendering/toy_pipeline.hpp"
#include "rendering/turnout_animator.hpp"
#include "settings/key_bindings.hpp"
#include "settings/settings.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Possède la fenêtre Raylib et affiche les données de présentation du socle. */
class RaylibRenderer final : public IRenderer {
public:
    /**
     * @brief Construit un backend sans ouvrir de fenêtre.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    RaylibRenderer() = default;

    /**
     * @brief Ferme la fenêtre encore ouverte.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~RaylibRenderer() override;

    /**
     * @brief Interdit le partage de la fenêtre par copie.
     * @param other Backend dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    RaylibRenderer(const RaylibRenderer &other) = delete;

    /**
     * @brief Interdit l'affectation de la propriété de la fenêtre.
     * @param other Backend dont l'affectation est interdite.
     * @return Référence au backend si l'opération était disponible.
     */
    RaylibRenderer &operator=(const RaylibRenderer &other) = delete;

    /**
     * @brief Initialise la fenêtre ou le canevas de la plateforme et charge toutes les
     *        ressources, en présentant l'écran de chargement entre les étapes (bureau, Android).
     * @param none Aucun paramètre.
     * @return Vrai si Raylib est prêt et les ressources indispensables chargées.
     */
    bool open();

    /**
     * @brief Ouvre la fenêtre et charge la police seulement ; le reste du chargement se fait par
     *        continueLoading, une tranche par image (Web, N7.2).
     * @param none Aucun paramètre.
     * @return Vrai si la fenêtre et la police sont prêtes.
     */
    bool openWindow();

    /**
     * @brief Indique si des étapes du chargement restent à exécuter.
     * @param none Aucun paramètre.
     * @return Vrai entre openWindow et la fin du chargement.
     */
    [[nodiscard]] bool loadingPending() const noexcept;

    /**
     * @brief Exécute une tranche du chargement (une étape, ou des modèles de pièces pendant un
     *        budget de temps) et présente une image de l'écran de chargement.
     * @param none Aucun paramètre.
     * @return Faux si une ressource indispensable manque ; la fenêtre est alors fermée.
     */
    bool continueLoading();

    /**
     * @brief Ferme la fenêtre et libère les ressources Raylib du socle.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void close() noexcept;

    /**
     * @brief Consulte la demande de fermeture native ; ne pas appeler sur le Web.
     * @param none Aucun paramètre.
     * @return Vrai si la boucle native doit s'arrêter.
     */
    [[nodiscard]] bool shouldClose() const noexcept;

    /**
     * @brief Consulte la disponibilité et le focus exposés par Raylib.
     * @param none Aucun paramètre.
     * @return Échantillon de cycle de vie.
     */
    [[nodiscard]] platform::LifecycleSample lifecycle() const noexcept;

    /**
     * @brief Retourne les dimensions logiques de la surface.
     * @param none Aucun paramètre.
     * @return Viewport en pixels logiques.
     */
    [[nodiscard]] core::Viewport viewport() const noexcept;

    /**
     * @brief Retourne le delta de la dernière image.
     * @param none Aucun paramètre.
     * @return Durée en secondes.
     */
    [[nodiscard]] double frameSeconds() const noexcept;

    /**
     * @brief Échantillonne les entrées Raylib en données communes, touches selon les
     *        affectations installées par setKeyBindings.
     * @param none Aucun paramètre.
     * @return État brut des entrées, avec la première touche appuyée de l'image.
     */
    [[nodiscard]] platform::RawInput sampleInput() const noexcept;

    /**
     * @brief Installe les affectations du clavier utilisées par sampleInput.
     * @param bindings Affectations courantes du joueur, copiées.
     * @return Aucun (void).
     */
    void setKeyBindings(const settings::KeyBindings &bindings) noexcept;

    /**
     * @brief Traite les événements natifs pendant une suspension sans dessiner.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void idle() noexcept;

    /**
     * @brief Dessine la scène par la chaîne « jouet » (ou en rendu plat de repli), puis
     *        l'interface 2D nette par-dessus : marqueur, rectangle de sélection, barre d'outils,
     *        compteur de vitesse, horloge du ciel, info-bulle, menu Options, message bref et
     *        écran de chargement ; en contemplation, seulement le voile du fondu et l'écran de
     *        chargement.
     * @param frame Données de présentation de l'image.
     * @return Aucun (void).
     */
    void draw(const RenderFrame &frame) override;

    /**
     * @brief Change les réglages de rendu choisis dans le menu Options.
     * @param settings Ambiance, niveau de qualité et flou de profondeur à appliquer, y compris
     *        avant open().
     * @return Aucun (void).
     */
    void applyRenderSettings(const RenderSettings &settings) override;

    /**
     * @brief Consulte les réglages de rendu actifs pour la session.
     * @param none Aucun paramètre.
     * @return Ambiance, niveau de qualité et flou de profondeur actifs (défaut de la plateforme
     *         après open()).
     */
    [[nodiscard]] std::optional<RenderSettings> activeRenderSettings() const override;

private:
    /** @brief Étapes du chargement des ressources, dans leur ordre d'exécution. */
    enum class LoadStage {
        /** @brief Prototype facultatif et lecture du catalogue. */
        Prototype,
        /** @brief Modèles des pièces du catalogue, par tranches de temps. */
        Rails,
        /** @brief Matériel roulant, vapeur, wagons et voitures. */
        RollingStock,
        /** @brief Supports et ponts des deux styles d'ouvrage. */
        Structures,
        /** @brief Parties des arbres et résolution des ouvrages. */
        Trees,
        /** @brief Vignettes, réglages de rendu et textures des halos. */
        Thumbnails,
        /** @brief Shaders de la chaîne « jouet » et palettes. */
        Pipeline,
        /** @brief Chargement terminé (ou abandonné). */
        Done
    };

    /**
     * @brief Lit le catalogue distribué et prépare la liste des pièces à charger par étapes.
     * @param none Aucun paramètre.
     * @return Vrai si le catalogue est lisible, valide et non vide.
     */
    bool readRailCatalog();

    /**
     * @brief Charge le modèle d'une pièce du catalogue et, pour un aiguillage, ses autres poses.
     * @param piece Définition du catalogue.
     * @return Vrai si la pièce possède un modèle utilisable ; sinon tout le cache ferroviaire
     *         est libéré.
     */
    bool loadRailModel(const railway::CatalogPiece &piece);

    /**
     * @brief Abandonne le chargement après l'absence d'une ressource indispensable et ferme la
     *        fenêtre.
     * @param message Message du journal, sans accents (sortie console).
     * @return Toujours faux, pour être renvoyé par continueLoading.
     */
    bool failLoading(const char *message);

    /**
     * @brief Charge la voie déviée d'un aiguillage et prépare l'animation de son mécanisme.
     * @param id Identifiant du type, dont la voie directe est déjà dans le cache.
     * @param root Répertoire de l'exécutable et de ses assets.
     * @param piece Définition d'aiguillage du catalogue.
     * @return Vrai si la voie déviée est chargée ; une animation impossible n'est qu'un
     *         avertissement (les poses statiques restent disponibles).
     */
    bool loadTurnoutPose(const std::string &id, const std::filesystem::path &root,
                         const railway::CatalogPiece &piece);

    /**
     * @brief Charge les modèles du matériel roulant : locomotive, wagon, bogie et essieu monté ;
     *        puis les voitures des routes (P8.A3), facultatives.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si les quatre modèles du matériel roulant sont chargés ; sinon tout le cache
     *         ferroviaire est libéré.
     */
    bool loadRollingStockModels(std::string_view applicationDirectory);

    /**
     * @brief Charge les éléments de support des deux styles d'ouvrage (support_*.glb et
     *        support_tb_*.glb).
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Aucun (void) ; un style incomplet est journalisé et libéré, le bois servant de repli.
     */
    void loadSupportModels(std::string_view applicationDirectory);

    /**
     * @brief Donne le préfixe des fichiers et des identifiants de cache d'un style d'ouvrage.
     * @param style Style connu.
     * @return « support_ » pour le bois et laiton, « support_tb_ » pour les briques grises.
     */
    [[nodiscard]] static std::string_view supportPrefix(settings::StructureStyle style) noexcept;

    /**
     * @brief Résout les modèles des éléments de support du style demandé.
     * @param style Style choisi par le joueur.
     * @return Modèles dans l'ordre de SupportElement ; ceux du bois si le style demandé n'est pas
     *         chargé, tous nuls si aucun style ne l'est.
     */
    [[nodiscard]] std::array<const Model *, railway::kSupportElementCount>
    supportElements(settings::StructureStyle style) const;

    /**
     * @brief Énumère les identifiants de cache (et noms de fichier sans .glb) des modèles du pont
     *        d'un style d'ouvrage.
     * @param style Style connu.
     * @return Travées ou panneaux, extrémité (bois) puis éléments de pile.
     */
    [[nodiscard]] static std::vector<std::string> bridgeModelIds(settings::StructureStyle style);

    /**
     * @brief Charge les modèles du pont des deux styles d'ouvrage (bridge_*.glb et
     *        bridge_tb_*.glb).
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Aucun (void) ; un style incomplet est journalisé et libéré, le bois servant de repli.
     */
    void loadBridgeModels(std::string_view applicationDirectory);

    /**
     * @brief Résout les modèles du pont du style demandé.
     * @param style Style choisi par le joueur.
     * @return Modèles du style ; ceux du bois si le style demandé n'est pas chargé, tous nuls si
     *         aucun style ne l'est.
     */
    [[nodiscard]] BridgeModels bridgeModels(settings::StructureStyle style) const;

    /**
     * @brief Charge les parties des arbres (N4.2) et le tapis de feuilles, facultatifs : un arbre
     *        sans modèle est dessiné par l'aperçu de son essence.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Aucun (void).
     */
    void loadTreeModels(std::string_view applicationDirectory);

    /**
     * @brief Résout une fois, après le chargement, les modèles des supports et du pont de chaque
     *        style (N1.1) : l'image n'assemble plus de noms ni ne cherche dans le cache.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void cacheStructureModels();

    /**
     * @brief Prépare la version palette (N1.2) de chaque modèle chargé dans le cache.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void preparePalettes();

    /**
     * @brief Charge la police Fredoka de l'interface avec les glyphes français et anglais.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si la police est chargée et possède son atlas de glyphes.
     */
    bool loadFont(std::string_view applicationDirectory);

    /**
     * @brief Charge le logo détouré de l'écran de chargement, avec ses mipmaps pour une
     *        réduction douce ; son absence laisse le titre en texte.
     * @param none Aucun paramètre.
     * @return Vrai si la texture du logo est prête.
     */
    bool loadLogo();

    /**
     * @brief Rend une vignette 3D transparente de chaque pièce du catalogue chargée.
     *
     * Chaque pièce est cadrée par sa boîte englobante sous une caméra orthographique de
     * trois-quarts, dans une RenderTexture dont les mipmaps adoucissent la réduction.
     * @param none Aucun paramètre.
     * @return Vrai si toutes les vignettes ont été créées.
     */
    bool renderThumbnails();

    /**
     * @brief Rend une vignette 3D transparente de chaque véhicule du groupe « Matériel roulant »,
     *        composé de ses pièces sur une voie droite (N3.1).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void renderVehicleThumbnails();

    /**
     * @brief Libère la police, le logo et les vignettes de l'interface ; à appeler avant
     *        CloseWindow.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releaseInterface() noexcept;

    /**
     * @brief Libère les modèles ferroviaires et leurs descripteurs de cache.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void releaseRailModels() noexcept;

    /**
     * @brief Lit les réglages de développement : TINYTRACKS_AMBIENCE (afternoon, morning,
     *        evening, night, cycle), TINYTRACKS_RENDER_QUALITY (high, medium, low) et
     *        TINYTRACKS_FRAME_STATS=1 et TINYTRACKS_SHADOW_CACHE=0.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void readDevelopmentOverrides();

    /**
     * @brief Mémorise la boîte englobante locale d'une caisse pour son ombre de contact.
     * @param id Identifiant du modèle dans le cache.
     * @return Aucun (void).
     */
    void cacheBodyBounds(const std::string &id);

    /**
     * @brief Crée la texture de dégradé radial gaussien blanc des halos des ampoules, des flocons
     *        et des gouttelettes, puis celle des bouffées de la vapeur.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void createGlowTexture();

    /**
     * @brief Affiche une image de l'écran de chargement entre deux étapes du chargement.
     * @param progress Part chargée, de 0 à 1.
     * @return Aucun (void).
     */
    void presentLoadingStep(double progress);

    /**
     * @brief Fait avancer et dessine l'écran de chargement par-dessus le plateau, jusqu'à la fin
     *        de son fondu.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void drawLoadingOverlay();

    /**
     * @brief Tient à jour la texture des traces dans la neige (P8.B4) : créée à la première
     *        carte reçue, puis seules les lignes modifiées sont envoyées ; transmise au pipeline.
     * @param frame Image donnant la carte, les lignes modifiées et l'état des traces.
     * @return Aucun (void).
     */
    void updateSnowTracks(const RenderFrame &frame);

    /**
     * @brief Dessine la scène 3D par la chaîne « jouet » : ombre, scène MSAA, flou de maquette.
     * @param frame Données de présentation de l'image.
     * @param prototype Modèle du diorama, ou nullptr.
     * @return Aucun (void).
     */
    void drawToyWorld(const RenderFrame &frame, const Model *prototype);

    /**
     * @brief Fait évoluer en douceur la force du flou et l'opacité de la grille.
     * @param frame Données de présentation, dont l'état de construction.
     * @return Aucun (void).
     */
    void updateEasing(const RenderFrame &frame);

    /**
     * @brief Journalise toutes les cinq secondes le temps moyen par image si demandé.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void updateFrameStatistics();

    /** @brief Vrai si ce backend a ouvert la fenêtre. */
    bool open_{};
    /** @brief Prochaine étape du chargement ; Done hors chargement. */
    LoadStage loadStage_{LoadStage::Done};
    /** @brief Pièces du catalogue en cours de chargement, vidée à la fin de l'étape Rails. */
    std::vector<railway::CatalogPiece> loadingPieces_;
    /** @brief Index de la prochaine pièce de loadingPieces_ à charger. */
    std::size_t loadingIndex_{};
    /** @brief Racine des ressources distribuées (voir assetRoot), fixée à l'ouverture. */
    std::filesystem::path assetRoot_;
    /** @brief Fabrique concrète des modèles GLB du prototype graphique. */
    RaylibModelLoader modelLoader_{};
    /** @brief Cache de ressources GPU possédé par le renderer. */
    ResourceCache models_{modelLoader_};
    /** @brief Vrai si le modèle du prototype est disponible dans le contexte courant. */
    bool prototypeReady_{};
    /** @brief Identifiants catalogue des modèles ferroviaires détenus par le cache. */
    std::vector<std::string> railModelIds_;
    /** @brief Vrai pour chaque style d'ouvrage dont les six éléments sont chargés. */
    std::array<bool, 2> supportStylesReady_{};
    /** @brief Vrai pour chaque style d'ouvrage dont tous les modèles du pont sont chargés. */
    std::array<bool, 2> bridgeStylesReady_{};
    /** @brief Éléments de support résolus de chaque style, indexés par StructureStyle (N1.1). */
    std::array<std::array<const Model *, railway::kSupportElementCount>, 2> supportCache_{};
    /** @brief Modèles du pont résolus de chaque style, indexés par StructureStyle (N1.1). */
    std::array<BridgeModels, 2> bridgeCache_{};
    /** @brief Modèles des arbres résolus au chargement (N4.2). */
    TreeModels treeModels_{};
    /** @brief Listes de travail de l'image, réutilisées d'une image à l'autre (N1.1). */
    drawing::FrameScratch scratch_;
    /** @brief Copies de travail des aiguillages, posées entre leurs deux positions. */
    TurnoutAnimator turnouts_;
    /** @brief Identifiants catalogue des pièces de voie, dont on rend les vignettes. */
    std::vector<std::string> pieceIds_;
    /**
     * @brief Identifiants des pièces en pente (une route au moins a un dénivelé) : leur vignette
     *        est prise de profil pour que la montée se lise.
     */
    std::vector<std::string> slopedPieceIds_;
    /** @brief Police de l'interface, valide si fontReady_ est vrai. */
    Font font_{};
    /** @brief Vrai si font_ a été chargée et doit être libérée. */
    bool fontReady_{};
    /**
     * @brief Logo du jeu de l'écran de chargement (assets/branding/logo_wordmark.png), possédé
     *        ici ; identifiant nul s'il manque.
     */
    Texture2D logoTexture_{};
    /** @brief Vignettes des pièces, indexées par identifiant catalogue, possédées ici. */
    std::map<std::string, RenderTexture2D, std::less<>> thumbnails_;
    /**
     * @brief Texture de dégradé radial blanc des halos des ampoules, des flocons et des
     *        gouttelettes, créée à l'ouverture.
     */
    Texture2D glowTexture_{};
    /**
     * @brief Texture des bouffées de la vapeur (N2.4) : disque doux à bord fondu, éclairé par le
     *        haut, créée à l'ouverture avec celle des halos.
     */
    Texture2D smokeTexture_{};
    /** @brief Animation de l'écran de chargement, dessinée jusqu'à la fin de son fondu. */
    LoadingAnimation loading_;
    /** @brief Texture des traces dans la neige, en niveaux de gris, créée à la demande. */
    Texture2D snowTracksTexture_{};
    /** @brief Boîtes englobantes locales des caisses, pour leurs ombres de contact. */
    std::map<std::string, BoundingBox, std::less<>> bodyBounds_;
    /**
     * @brief Réglages de rendu (ambiance, qualité, flou de profondeur) ; défaut de la plateforme
     *        appliqué à open() s'ils sont libres.
     */
    RenderSettings renderSettings_{};
    /** @brief Affectations du clavier lues par sampleInput. */
    settings::KeyBindings bindings_{};
    /** @brief Vrai si applyRenderSettings a fixé les réglages avant l'ouverture. */
    bool renderSettingsChosen_{};
    /** @brief Chaîne d'image « jouet », libérée avant CloseWindow. */
    ToyPipeline pipeline_;
    /** @brief Force courante du flou de maquette, réduite en construction, de 0 à 1. */
    float tiltStrength_{1.0F};
    /** @brief Opacité courante de la grille de construction, de 0 à 1. */
    float gridAlpha_{};
    /** @brief Vrai si le temps par image doit être journalisé (TINYTRACKS_FRAME_STATS=1). */
    bool frameStats_{};
    /** @brief Cache de la carte d'ombre autorisé (N1.6) ; TINYTRACKS_SHADOW_CACHE=0 le coupe. */
    bool shadowCaching_{true};
    /** @brief Durée cumulée des images de la fenêtre de mesure, en secondes. */
    double statsSeconds_{};
    /** @brief Nombre d'images de la fenêtre de mesure. */
    int statsFrames_{};
    /** @brief Plus courte image de la fenêtre de mesure, en secondes. */
    double statsShortest_{};
    /** @brief Plus longue image de la fenêtre de mesure, en secondes. */
    double statsLongest_{};
};

} // namespace tinytracks::rendering
