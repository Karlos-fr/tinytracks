/**
 * @file draw_world.hpp
 * @brief Déclare le dessin du contenu 3D du plateau et du diorama, interne au backend Raylib.
 */
#pragma once

#include "railway/bridges.hpp"
#include "rendering/frame_scratch.hpp"
#include "rendering/renderer.hpp"
#include "rendering/resource_cache.hpp"
#include "rendering/toy_pipeline.hpp"
#include "rendering/turnout_animator.hpp"
#include "world/trees.hpp"

#include <raylib.h>

#include <array>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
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

/** @brief Modèles d'une variante d'arbre (N4.2), un par partie ; nullptr si absent. */
struct TreeVariantModels {
    /** @brief Modèles des parties, dans l'ordre de world::TreePart. */
    std::array<const Model *, world::kTreePartCount> parts{};
    /** @brief Centre du feuillage dans le repère du modèle : fleurs, fruits et feuilles s'y
     *         rassemblent quand ils disparaissent. */
    Vector3 crown{};
    /** @brief Portée horizontale du feuillage depuis l'axe du tronc, en unités. */
    float reach{1.0F};
};

/** @brief Modèles des arbres (N4.2) : variantes de chaque essence et tapis de feuilles. */
struct TreeModels {
    /** @brief Variantes, indexées par world::TreeSpecies puis par variante. */
    std::array<std::array<TreeVariantModels, world::kTreeVariantCount>, world::kTreeSpeciesCount>
        variants{};
    /** @brief Tapis de feuilles commun, ou nullptr. */
    const Model *carpet{};
};

} // namespace tinytracks::rendering

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

/**
 * @brief Indique si une pièce de matériel roulant est une caisse (ni bogie ni essieu monté).
 * @param model Identifiant du modèle de la pièce.
 * @return Vrai pour une locomotive ou un wagon, qui reçoit une ombre de contact et des feux.
 */
[[nodiscard]] bool isVehicleBody(std::string_view model) noexcept;

/**
 * @brief Calcule les ombres de contact des caisses les plus proches de la cible de la caméra.
 * @param frame Image contenant le matériel roulant.
 * @param bodyBounds Boîtes englobantes locales des caisses, indexées par identifiant de modèle.
 * @param target Cible de la caméra, pour choisir les caisses visibles en priorité.
 * @param scratch Listes de travail réutilisées ; contacts reçoit le résultat.
 * @return Au plus kMaxContactShadows empreintes, de la plus proche à la plus lointaine, valables
 *         jusqu'au prochain remplissage de scratch.
 */
[[nodiscard]] std::span<const ContactShadow>
collectContactShadows(const RenderFrame &frame,
                      const std::map<std::string, BoundingBox, std::less<>> &bodyBounds,
                      Vector3 target, FrameScratch &scratch);

/**
 * @brief Dessine le contenu 3D du plateau jouable ou du diorama, sans ouvrir le mode 3D.
 *
 * Appelée deux fois par image avec la chaîne « jouet » : passe d'ombre (projeteurs seulement,
 * sans les repères dessinés en lot) puis passe de scène ; une seule fois en rendu plat de repli.
 * @param frame Données de l'image.
 * @param prototype Modèle GPU optionnel du décor de référence.
 * @param models Cache des modèles ferroviaires indexés par leur type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine les modèles.
 * @param shadowPass Vrai pendant la passe d'ombre.
 * @param gridAlpha Opacité de la grille de construction, de 0 à 1.
 * @param supportElements Modèles des éléments de support du style actif, dans l'ordre de
 *        SupportElement ; vide ou nul si les supports ne sont pas disponibles.
 * @param bridges Modèles du pont du style actif (travées, extrémités et piles).
 * @param trees Modèles des arbres (N4.2) ; un arbre sans modèle est dessiné par son aperçu.
 * @param scratch Listes de travail réutilisées d'une image à l'autre.
 * @return Aucun (void).
 */
void drawWorldContent(const RenderFrame &frame, const Model *prototype, const ResourceCache &models,
                      TurnoutAnimator &animator, ToyPipeline &painter, bool shadowPass,
                      float gridAlpha, std::span<const Model *const> supportElements,
                      const BridgeModels &bridges, const TreeModels &trees, FrameScratch &scratch);

} // namespace tinytracks::rendering::drawing
