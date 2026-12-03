/**
 * @file resource_cache.hpp
 * @brief Cache de ressources à propriété unique et restauration explicite du contexte.
 */
#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Motifs stables des erreurs de chargement graphique. */
enum class ResourceError : std::uint8_t {
    /** @brief Identifiant ou chemin vide. */
    InvalidDescriptor,
    /** @brief Identifiant déjà associé à un autre chemin. */
    Conflict,
    /** @brief Le contexte graphique n'est pas disponible. */
    ContextUnavailable,
    /** @brief Le backend n'a pas pu créer la ressource. */
    LoadFailed,
};

/** @brief Ressource détenue par le cache, à libération adaptée au contexte. */
class IResource {
public:
    /**
     * @brief Libère les données de la ressource encore détenues.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    virtual ~IResource() = default;

    /**
     * @brief Invalide les handles GPU perdus avant destruction ; ne doit pas appeler le GPU perdu.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    virtual void abandonContext() noexcept = 0;
};

/** @brief Fabrique de ressources à partir de leur chemin stable. */
class IResourceLoader {
public:
    /**
     * @brief Libère l'implémentation du chargeur.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    virtual ~IResourceLoader() = default;

    /**
     * @brief Crée une ressource dans le contexte graphique actuel.
     * @param path Chemin stable de la source.
     * @return Ressource non nulle ou erreur.
     */
    virtual std::expected<std::unique_ptr<IResource>, ResourceError>
    load(std::string_view path) = 0;
};

/** @brief Possède les ressources et conserve leurs descripteurs pour la restauration. */
class ResourceCache {
public:
    /**
     * @brief Associe un chargeur dont la durée de vie dépasse celle du cache.
     * @param loader Fabrique de ressources du backend.
     * @return Aucun (constructeur).
     */
    explicit ResourceCache(IResourceLoader &loader) noexcept : loader_(loader) {
    }

    /**
     * @brief Charge ou réutilise une ressource sans exposer de propriété au client.
     * @param id Identifiant stable de la ressource.
     * @param path Chemin de la source.
     * @return Succès ou erreur stable ; get permet ensuite une consultation temporaire.
     */
    std::expected<void, ResourceError> acquire(std::string_view id, std::string_view path) {
        if (id.empty() || path.empty()) {
            return std::unexpected(ResourceError::InvalidDescriptor);
        }
        const auto found = entries_.find(id);
        if (found != entries_.end() && found->second.path != path) {
            return std::unexpected(ResourceError::Conflict);
        }
        if (!contextReady_) {
            return std::unexpected(ResourceError::ContextUnavailable);
        }
        if (found != entries_.end() && found->second.resource) {
            return {};
        }
        auto loaded = loader_.load(path);
        if (!loaded || !*loaded) {
            return std::unexpected(loaded ? ResourceError::LoadFailed : loaded.error());
        }
        if (found == entries_.end()) {
            entries_.emplace(std::string(id), Entry{std::string(path), std::move(*loaded)});
        } else {
            found->second.resource = std::move(*loaded);
        }
        return {};
    }

    /**
     * @brief Consulte une ressource jusqu'à la prochaine mutation ou perte du contexte.
     * @param id Identifiant stable de la ressource.
     * @return Pointeur non propriétaire ou nullptr.
     */
    [[nodiscard]] const IResource *get(std::string_view id) const noexcept {
        const auto found = entries_.find(id);
        return found == entries_.end() ? nullptr : found->second.resource.get();
    }

    /**
     * @brief Supprime une ressource et son descripteur.
     * @param id Identifiant stable de la ressource.
     * @return Aucun (void).
     */
    void release(std::string_view id) noexcept {
        const auto found = entries_.find(id);
        if (found != entries_.end()) {
            entries_.erase(found);
        }
    }

    /**
     * @brief Invalide toutes les ressources GPU perdues en conservant leurs sources ; simule ou
     *        traite une perte de contexte (tests de restauration).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void loseContext() noexcept {
        contextReady_ = false;
        for (auto &[id, entry] : entries_) {
            if (entry.resource) {
                entry.resource->abandonContext();
                entry.resource.reset();
            }
        }
    }

    /**
     * @brief Recharge les sources après une perte de contexte (tests de restauration) ; une
     *        erreur laisse les entrées manquantes retentables.
     * @param none Aucun paramètre.
     * @return Succès si toutes les ressources ont été restaurées, sinon première erreur.
     */
    std::expected<void, ResourceError> restoreContext() {
        contextReady_ = true;
        std::optional<ResourceError> firstError;
        for (auto &[id, entry] : entries_) {
            const auto result = acquire(id, entry.path);
            if (!result && !firstError) {
                firstError = result.error();
            }
        }
        if (firstError) {
            return std::unexpected(*firstError);
        }
        return {};
    }

private:
    /** @brief Descripteur permanent et ressource éventuellement chargée. */
    struct Entry {
        /** @brief Chemin d'origine. */
        std::string path;
        /** @brief Propriété unique de la ressource courante. */
        std::unique_ptr<IResource> resource;
    };
    /** @brief Fabrique non propriétaire. */
    IResourceLoader &loader_;
    /** @brief Catalogue ordonné pour une restauration reproductible. */
    std::map<std::string, Entry, std::less<>> entries_;
    /** @brief Disponibilité déclarée du contexte graphique. */
    bool contextReady_{true};
};

} // namespace tinytracks::rendering
