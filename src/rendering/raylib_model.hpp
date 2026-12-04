/**
 * @file raylib_model.hpp
 * @brief Chargeur RAII de modèles GLB statiques originaux, interne au backend Raylib.
 */
#pragma once

#include "rendering/glb_prefetch.hpp"
#include "rendering/resource_cache.hpp"

#include <raylib.h>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Libère les allocations CPU d'un maillage sans appeler OpenGL, après la destruction ou
 *        la perte du contexte, puis le remet à zéro.
 * @param mesh Maillage dont les tableaux ont été alloués par Raylib (MemAlloc).
 * @return Aucun (void).
 */
void freeMeshCpu(Mesh &mesh) noexcept;

/** @brief Modèle statique sans textures propres ni squelette, possédé par le cache. */
class RaylibModel final : public IResource {
public:
    /**
     * @brief Initialise un modèle vide avant son chargement.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    RaylibModel() = default;

    /**
     * @brief Libère le modèle tant que son contexte reste valide.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~RaylibModel() override;

    /**
     * @brief Interdit le partage des allocations du modèle.
     * @param other Modèle dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    RaylibModel(const RaylibModel &other) = delete;

    /**
     * @brief Interdit l'affectation de la propriété du modèle.
     * @param other Modèle dont l'affectation est interdite.
     * @return Référence au modèle si l'opération était disponible.
     */
    RaylibModel &operator=(const RaylibModel &other) = delete;

    /**
     * @brief Charge un GLB statique de confiance, sans textures ni animations.
     *
     * Les facteurs metallicFactor, roughnessFactor et emissiveFactor ignorés par Raylib 6 sont
     * relus dans les cartes METALNESS, ROUGHNESS et EMISSION de chaque matériau. Les GLB du jeu
     * exportent leurs normales ; une primitive qui n'en a pas (prototype facultatif pastel.glb)
     * reçoit des normales plates, comme l'exige glTF 2.0. Le fichier n'est lu qu'une fois : ses
     * octets, préchargés ou lus ici, sont confiés à l'importeur de Raylib.
     * @param path Chemin d'un asset produit par le projet.
     * @param prefetched GLB déjà lu et validé pour ce chemin (GlbPrefetcher), ou nullptr pour le
     *        lire ici ; non possédé, utilisé pendant l'appel seulement.
     * @return Succès ou erreur stable, sans conserver un modèle invalide.
     */
    std::expected<void, ResourceError> load(std::string_view path,
                                            const GlbDocument *prefetched = nullptr);

    /**
     * @brief Consulte le modèle pour le dessin pendant la durée de vie du cache.
     * @param none Aucun paramètre.
     * @return Référence non propriétaire au modèle Raylib.
     */
    [[nodiscard]] const Model &model() const noexcept;

    /**
     * @brief Donne accès en écriture au modèle, pour l'animation par mélange de sommets.
     *
     * Réservé à un modèle possédé par son seul utilisateur (copie de travail d'un aiguillage),
     * jamais à une ressource partagée du cache.
     * @param none Aucun paramètre.
     * @return Référence non propriétaire au modèle Raylib.
     */
    [[nodiscard]] Model &editableModel() noexcept;

    /**
     * @brief Libère uniquement les allocations CPU après destruction du contexte GPU.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void abandonContext() noexcept override;

private:
    /** @brief Allocations du modèle détenues exclusivement par cette ressource. */
    Model model_{};
};

/** @brief Fabrique de modèles statiques pour ResourceCache. */
class RaylibModelLoader final : public IResourceLoader {
public:
    /**
     * @brief Charge un modèle dans le contexte graphique courant.
     * @param path Chemin d'un GLB original statique de confiance.
     * @return Ressource unique valide ou erreur.
     */
    std::expected<std::unique_ptr<IResource>, ResourceError> load(std::string_view path) override;

    /**
     * @brief Branche le préchargeur des GLB : load reprend d'abord la demande du chemin chargé.
     * @param prefetcher Préchargeur non possédé, vivant tant qu'il est branché ; nullptr : chaque
     *        fichier est lu sur place.
     * @return Aucun (void).
     */
    void setPrefetcher(GlbPrefetcher *prefetcher) noexcept;

private:
    /** @brief Préchargeur non possédé, ou nullptr. */
    GlbPrefetcher *prefetcher_{};
};

} // namespace tinytracks::rendering
