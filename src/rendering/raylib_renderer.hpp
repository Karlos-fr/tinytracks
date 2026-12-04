/**
 * @file raylib_renderer.hpp
 * @brief Backend Raylib et accès à la fenêtre sans exposer de types Raylib.
 */
#pragma once

#include "platform/common/services.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/supports.hpp"
#include "rendering/asset_files.hpp"
#include "rendering/draw_world.hpp"
#include "rendering/loading_queue.hpp"
#include "rendering/loading_screen.hpp"
#include "rendering/raylib_model.hpp"
#include "rendering/renderer.hpp"
#include "rendering/toy_look.hpp"
#include "rendering/toy_pipeline.hpp"
#include "rendering/turnout_animator.hpp"
#include "settings/key_bindings.hpp"
#include "settings/settings.hpp"
#include "simulation/train.hpp"

#include <array>
#include <filesystem>
#include <functional>
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#include <future>
#endif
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
     *        ressources, en présentant l'écran de chargement à chaque image (bureau, Android).
     * @param none Aucun paramètre.
     * @return Vrai si Raylib est prêt et les ressources indispensables chargées ; faux aussi si
     *         la fenêtre est fermée pendant le chargement (voir loadingCancelled).
     */
    bool open();

    /**
     * @brief Indique la scène dessinée, avant l'ouverture : seul le diorama dessine le prototype
     *        pastel.glb (200 maillages), que le plateau ne charge donc pas.
     * @param scene Plateau jouable ou diorama de démonstration.
     * @return Aucun (void).
     */
    void setScene(SceneKind scene) noexcept;

    /**
     * @brief Indique si open() a échoué parce que le joueur a fermé la fenêtre pendant le
     *        chargement (sortie normale, pas une erreur).
     * @param none Aucun paramètre.
     * @return Vrai après une fermeture pendant le chargement.
     */
    [[nodiscard]] bool loadingCancelled() const noexcept;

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
     * @brief Exécute une tranche du chargement (des tâches fines tant que le budget de l'image
     *        le permet) et présente une image de l'écran de chargement.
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
    /**
     * @brief Prépare la tâche de chargement d'un modèle : son fichier est demandé tout de suite
     *        au préchargeur, la tâche cède son tour tant qu'il n'est pas lu, puis l'envoie au GPU.
     * @param id Identifiant du modèle dans le cache.
     * @param path Chemin du GLB.
     * @param progress Avancement atteint quand la tâche est terminée, de 0 à 1.
     * @param then Suite exécutée sur le fil principal avec le modèle chargé, ou nullptr s'il
     *        manque ou est refusé ; elle décide de l'issue de la tâche.
     * @param failure Message journalisé si la suite échoue, sans accents.
     * @return Tâche prête à placer dans la file.
     */
    LoadingJob modelJob(std::string id, const std::filesystem::path &path, double progress,
                        std::function<LoadingJobStatus(const Model *model)> then,
                        std::string failure = std::string());

    /**
     * @brief Remplit la file du chargement : prototype facultatif, catalogue, puis une tâche par
     *        étape qui détaille ses propres tâches au moment de s'exécuter (les fichiers sont
     *        ainsi demandés au préchargeur dans l'ordre de leur chargement).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void queueLoadingJobs();

    /**
     * @brief Reprend le catalogue lu en arrière-plan et place une tâche par modèle de pièce.
     * @param none Aucun paramètre.
     * @return Done ; Yield tant que la lecture n'est pas finie ; Failed si le catalogue est
     *         illisible, invalide ou vide.
     */
    LoadingJobStatus queueRailJobs();

    /**
     * @brief Ajoute les tâches d'une pièce du catalogue : son modèle, puis pour un aiguillage
     *        chaque autre pose et la préparation de son animation. Un modèle manquant libère tout
     *        le cache ferroviaire et fait échouer le chargement ; une animation impossible n'est
     *        qu'un avertissement.
     * @param jobs Liste complétée, dans l'ordre d'exécution.
     * @param piece Définition du catalogue, copiée dans les tâches.
     * @param before Avancement avant la pièce, de 0 à 1.
     * @param after Avancement une fois la pièce chargée, de 0 à 1.
     * @return Aucun (void).
     */
    void appendRailPieceJobs(std::vector<LoadingJob> &jobs, const railway::CatalogPiece &piece,
                             double before, double after);

    /**
     * @brief Abandonne le chargement après l'absence d'une ressource indispensable et ferme la
     *        fenêtre.
     * @param message Message du journal, sans accents (sortie console).
     * @return Toujours faux, pour être renvoyé par continueLoading.
     */
    bool failLoading(const char *message);

    /**
     * @brief Place une tâche par modèle du matériel roulant : locomotive, wagon, bogie et essieu
     *        monté, indispensables (sinon tout le cache ferroviaire est libéré) ; vapeur, wagons
     *        de N3.2 et voitures des routes (P8.A3), facultatifs.
     * @param none Aucun paramètre.
     * @return Done.
     */
    LoadingJobStatus queueRollingStockJobs();

    /**
     * @brief Place les tâches des supports (support_*.glb, support_tb_*.glb) et des ponts
     *        (bridge_*.glb, bridge_tb_*.glb) des deux styles d'ouvrage : un modèle par tâche,
     *        puis une tâche qui valide ou libère chaque style, le bois servant de repli.
     * @param none Aucun paramètre.
     * @return Done.
     */
    LoadingJobStatus queueStructureJobs();

    /**
     * @brief Place une tâche par partie d'arbre (N4.2) et pour le tapis de feuilles,
     *        facultatifs : un arbre sans modèle est dessiné par l'aperçu de son essence. La
     *        dernière tâche résout aussi les modèles des ouvrages.
     * @param none Aucun paramètre.
     * @return Done.
     */
    LoadingJobStatus queueTreeJobs();

    /**
     * @brief Place une tâche par vignette de pièce et de véhicule, puis celle des réglages de
     *        rendu et des textures des halos.
     * @param none Aucun paramètre.
     * @return Done.
     */
    LoadingJobStatus queueThumbnailJobs();

    /**
     * @brief Place la tâche du prochain programme de la chaîne « jouet » ; le programme
     *        d'éclairage est déjà compilé par openWindow, avant la première image animée.
     * @param none Aucun paramètre.
     * @return Done.
     */
    LoadingJobStatus queuePipelineJobs();

    /**
     * @brief Prépare la tâche d'une étape de la chaîne « jouet » (un programme compilé) ; une
     *        fois la chaîne terminée, place les tâches des palettes.
     * @param none Aucun paramètre.
     * @return Tâche qui place l'étape suivante tant qu'un programme reste à compiler.
     */
    LoadingJob pipelineStepJob();

    /**
     * @brief Place une tâche par modèle chargé à préparer en palette (N1.2).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void queuePaletteJobs();

    /**
     * @brief Rend la vignette 3D transparente d'une pièce du catalogue chargée.
     *
     * La pièce est cadrée par sa boîte englobante sous une caméra orthographique de trois-quarts,
     * dans une RenderTexture dont les mipmaps adoucissent la réduction.
     * @param id Identifiant catalogue de la pièce.
     * @return Vrai si la vignette a été créée.
     */
    bool renderPieceThumbnail(const std::string &id);

    /**
     * @brief Rend la vignette 3D transparente d'un véhicule du groupe « Matériel roulant »,
     *        composé de ses pièces sur une voie droite (N3.1) ; rien si un modèle manque.
     * @param kind Véhicule à représenter.
     * @return Aucun (void).
     */
    void renderVehicleThumbnail(simulation::VehicleKind kind);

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
     * @brief Résout les modèles du pont du style demandé.
     * @param style Style choisi par le joueur.
     * @return Modèles du style ; ceux du bois si le style demandé n'est pas chargé, tous nuls si
     *         aucun style ne l'est.
     */
    [[nodiscard]] BridgeModels bridgeModels(settings::StructureStyle style) const;

    /**
     * @brief Résout une fois, après le chargement, les modèles des supports et du pont de chaque
     *        style (N1.1) : l'image n'assemble plus de noms ni ne cherche dans le cache.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void cacheStructureModels();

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
     * @brief Journalise les intervalles entre images d'une phase de l'écran de chargement si
     *        TINYTRACKS_LOADING_STATS=1 : nombre, moyenne, 95e centile, maximum après la première
     *        image et première image, en millisecondes.
     * @param phase Nom de la phase, sans accents (sortie console).
     * @param stats Intervalles mesurés pendant la phase.
     * @return Aucun (void).
     */
    void logFrameIntervals(const char *phase, const FrameIntervalStats &stats) const;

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
    /** @brief Vrai entre openWindow et la fin (ou l'abandon) du chargement par étapes. */
    bool loadingInProgress_{};
    /** @brief Vrai si open() a échoué parce que la fenêtre a été fermée pendant le chargement. */
    bool loadingCancelled_{};
    /** @brief Vrai si le prototype pastel.glb doit être chargé (diorama, voir setScene). */
    bool prototypeWanted_{true};
    /** @brief Tâches fines du chargement, exécutées par tranches entre deux images. */
    LoadingJobQueue loadingJobs_;
    /**
     * @brief Durée du dessin de la dernière image de l'écran de chargement, en secondes ; retirée
     *        du budget de la tranche suivante.
     */
    double presentSeconds_{};
    /** @brief Vrai jusqu'à la première image de l'écran de chargement, qui n'avance pas le temps. */
    bool loadingFirstFrame_{};
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    /** @brief Lecture et analyse du catalogue en arrière-plan, reprise par queueRailJobs. */
    std::future<std::optional<std::vector<railway::CatalogPiece>>> catalogTask_;
#endif
    /** @brief Racine des ressources distribuées (voir assetRoot), fixée à l'ouverture. */
    std::filesystem::path assetRoot_;
    /**
     * @brief Préchargeur des GLB (fil de travail sur le bureau), consulté par modelLoader_ ;
     *        déclaré avant lui pour lui survivre.
     */
    GlbPrefetcher prefetcher_{[](const std::string &path) { return readAsset(path); }};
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
    /**
     * @brief Vrai si les intervalles entre images de l'écran de chargement sont journalisés
     *        (TINYTRACKS_LOADING_STATS=1), lu à l'ouverture de la fenêtre.
     */
    bool loadingStats_{};
    /** @brief Intervalles entre images pendant le chargement par étapes. */
    FrameIntervalStats loadingFrames_;
    /** @brief Intervalles entre images pendant le fondu de l'écran par-dessus le plateau. */
    FrameIntervalStats fadeFrames_;
};

} // namespace tinytracks::rendering
