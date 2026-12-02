/**
 * @file raylib_renderer.hpp
 * @brief Backend Raylib et accès à la fenêtre sans exposer de types Raylib.
 */
#pragma once

#include "platform/common/services.hpp"
#include "rendering/raylib_model.hpp"
#include "rendering/renderer.hpp"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

/** @brief Backend initial de présentation. */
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
     * @brief Échantillonne les entrées Raylib en données communes.
     * @param none Aucun paramètre.
     * @return État brut des entrées.
     */
    [[nodiscard]] platform::RawInput sampleInput() const noexcept;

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

private:
    /**
     * @brief Charge les modèles statiques indiqués par le catalogue distribué.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si chaque définition du petit catalogue possède un modèle utilisable.
     */
    bool loadRailModels(std::string_view applicationDirectory);

    /**
     * @brief Charge les modèles du matériel roulant : locomotive, bogie et essieu monté.
     * @param applicationDirectory Répertoire absolu contenant l'exécutable et ses assets.
     * @return Vrai si les trois modèles sont chargés ; sinon le cache ferroviaire est libéré.
     */
    bool loadRollingStockModels(std::string_view applicationDirectory);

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
    /** @brief Identifiants catalogue des pièces de voie, dont on rend les vignettes. */
    std::vector<std::string> pieceIds_;
    /** @brief Police de l'interface, valide si fontReady_ est vrai. */
    Font font_{};
    /** @brief Vrai si font_ a été chargée et doit être libérée. */
    bool fontReady_{};
    /** @brief Vignettes des pièces, indexées par identifiant catalogue, possédées ici. */
    std::map<std::string, RenderTexture2D, std::less<>> thumbnails_;
};

} // namespace tinytracks::rendering
