/**
 * @file raylib_renderer.hpp
 * @brief Backend Raylib et accès à la fenêtre sans exposer de types Raylib.
 */
#pragma once

#include "platform/common/services.hpp"
#include "railway/bridges.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/supports.hpp"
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

/** @brief Backend initial de présentation. */
namespace tinytracks::rendering {

/**
 * @brief Modèles du pont (P6.F) d'un style d'ouvrage, résolus dans le cache ; un modèle absent
 *        (nullptr) n'est pas dessiné.
 */
struct BridgeModels {
    /**
     * @brief Travées ou panneaux, indexés par BridgeDeckKind puis par TrussPanel : le bois a la
     *        même travée pour les quatre panneaux, le treillis un panneau par cas.
     */
    std::array<std::array<const Model *, 4>, railway::kBridgeDeckModels.size()> decks{};
    /** @brief Extrémité posée hors du pont à chaque port d'about (bois seulement). */
    const Model *end{};
    /** @brief Éléments de pile, dans l'ordre de PierElement. */
    std::array<const Model *, railway::kPierElementCount> pier{};
};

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
     * @brief Initialise la fenêtre ou le canevas de la plateforme.
     * @param none Aucun paramètre.
     * @return Vrai si Raylib est prêt.
     */
    bool open();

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
     * @brief Dessine la scène puis la barre d'outils et son info-bulle traduite.
     * @param frame Données de présentation de l'image.
     * @return Aucun (void).
     */
    void draw(const RenderFrame &frame) override;

    /**
     * @brief Change l'ambiance et la qualité du rendu choisies dans le menu Options.
     * @param settings Ambiance et niveau de qualité à appliquer, y compris avant open().
     * @return Aucun (void).
     */
    void applyRenderSettings(const RenderSettings &settings) override;

    /**
     * @brief Consulte les réglages de rendu actifs pour la session.
     * @param none Aucun paramètre.
     * @return Ambiance et niveau de qualité actifs (défaut de la plateforme après open()).
     */
    [[nodiscard]] std::optional<RenderSettings> activeRenderSettings() const override;

    /**
     * @brief Consulte les réglages de rendu actifs.
     * @param none Aucun paramètre.
     * @return Ambiance et niveau de qualité.
     */
    [[nodiscard]] const RenderSettings &renderSettings() const noexcept;

private:
    /**
     * @brief Charge les modèles statiques indiqués par le catalogue distribué.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si chaque définition du petit catalogue possède un modèle utilisable.
     */
    bool loadRailModels(std::string_view applicationDirectory);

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
     * @brief Charge les modèles du matériel roulant : locomotive, bogie et essieu monté ; puis
     *        les voitures des routes (P8.A3), facultatives.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si les trois modèles sont chargés ; sinon le cache ferroviaire est libéré.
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
     * @brief Charge la police Fredoka de l'interface avec les glyphes français et anglais.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si la police est chargée et possède son atlas de glyphes.
     */
    bool loadFont(std::string_view applicationDirectory);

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
     * @brief Libère la police et les vignettes de l'interface ; à appeler avant CloseWindow.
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
     *        evening), TINYTRACKS_RENDER_QUALITY (high, medium, low) et TINYTRACKS_FRAME_STATS=1.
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
     * @brief Crée la texture des halos lumineux : dégradé radial gaussien blanc.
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
    /** @brief Vignettes des pièces, indexées par identifiant catalogue, possédées ici. */
    std::map<std::string, RenderTexture2D, std::less<>> thumbnails_;
    /** @brief Texture du halo doux des ampoules (dégradé radial), créée à l'ouverture. */
    Texture2D glowTexture_{};
    /** @brief Animation de l'écran de chargement, dessinée jusqu'à la fin de son fondu. */
    LoadingAnimation loading_;
    /** @brief Texture des traces dans la neige, en niveaux de gris, créée à la demande. */
    Texture2D snowTracksTexture_{};
    /** @brief Boîtes englobantes locales des caisses, pour leurs ombres de contact. */
    std::map<std::string, BoundingBox, std::less<>> bodyBounds_;
    /** @brief Réglages de rendu ; défaut de la plateforme appliqué à open() s'ils sont libres. */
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
