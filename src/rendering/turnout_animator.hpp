/**
 * @file turnout_animator.hpp
 * @brief Déclare l'animation des lames, de la tringle et du levier des aiguillages par mélange
 *        des sommets de leurs deux poses statiques, interne au backend Raylib.
 */
#pragma once

#include "rendering/raylib_model.hpp"

#include <raylib.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Suffixe de la clé de cache du modèle en voie déviée d'un aiguillage. */
inline constexpr std::string_view kDivergingModelSuffix{"@diverging"};
/** @brief Suffixe de la clé de cache de la troisième pose d'un aiguillage triple. */
inline constexpr std::string_view kDivergingRightModelSuffix{"@diverging_right"};
/** @brief Suffixe de la clé de cache de la quatrième pose d'une pièce en réseau (N6). */
inline constexpr std::string_view kDivergingFarModelSuffix{"@diverging_far"};

/**
 * @brief Copie de travail d'un modèle d'aiguillage par type, posée entre voie directe et voie
 *        déviée.
 *
 * Le chargeur ne lit pas les clips glTF : les deux GLB statiques ont les mêmes faces et seuls
 * les maillages mobiles (blade_direct, blade_diverging, throwbar, lever) diffèrent. Leurs
 * sommets et normales sont interpolés sur le processeur puis renvoyés au GPU juste avant chaque
 * dessin, de sorte que plusieurs aiguillages d'un même type peuvent être à des poses différentes
 * dans la même image. Les poses extrêmes utilisent directement les modèles statiques du cache.
 */
class TurnoutAnimator {
public:
    /**
     * @brief Initialise un animateur sans aiguillage.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    TurnoutAnimator() = default;

    /**
     * @brief Libère les copies de travail ; le contexte graphique doit encore être valide.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~TurnoutAnimator() = default;

    /**
     * @brief Interdit la copie des modèles de travail.
     * @param other Animateur dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    TurnoutAnimator(const TurnoutAnimator &other) = delete;

    /**
     * @brief Interdit l'affectation des modèles de travail.
     * @param other Animateur dont l'affectation est interdite.
     * @return Référence à l'animateur si l'opération était disponible.
     */
    TurnoutAnimator &operator=(const TurnoutAnimator &other) = delete;

    /**
     * @brief Prépare l'animation d'un type d'aiguillage.
     * @param id Identifiant du type dans le catalogue.
     * @param straight Modèle statique en voie directe, déjà chargé.
     * @param diverging Modèle statique en voie déviée, déjà chargé.
     * @param straightPath Chemin du GLB en voie directe, rechargé comme copie de travail.
     * @param right Troisième pose d'un aiguillage triple (position droite), déjà chargée ;
     *        nullptr pour un aiguillage à deux positions. Non possédé.
     * @param fourth Quatrième pose d'une pièce en réseau (position diverging_far), déjà chargée ;
     *        nullptr sans cette position. Non possédé.
     * @param prefetched GLB en voie directe déjà lu (GlbPrefetcher) pour la copie de travail, ou
     *        nullptr pour relire straightPath. Non possédé, utilisé pendant l'appel seulement.
     * @return Vrai si les poses sont compatibles et la copie de travail chargée.
     */
    bool add(const std::string &id, const Model &straight, const Model &diverging,
             const std::string &straightPath, const Model *right = nullptr,
             const Model *fourth = nullptr, const GlbDocument *prefetched = nullptr);

    /**
     * @brief Pose la copie de travail d'un type et la retourne pour un dessin immédiat.
     * @param id Identifiant du type.
     * @param blend Poids de la voie déviée, de 0 (voie directe) à 1 (voie déviée).
     * @param right Poids de la troisième pose d'un aiguillage triple, 0 sinon ; blend + right
     *        + fourth reste dans [0, 1].
     * @param fourth Poids de la quatrième pose d'une pièce en réseau, 0 sinon.
     * @return Modèle valable jusqu'au prochain appel, ou nullptr si le type n'est pas animé.
     */
    [[nodiscard]] const Model *pose(std::string_view id, double blend, double right = 0.0,
                                    double fourth = 0.0);

    /**
     * @brief Libère toutes les copies de travail ; à appeler avant CloseWindow.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void release() noexcept;

private:
    /** @brief Maillage mobile et ses deux poses, copiées à la préparation. */
    struct MovingMesh {
        /** @brief Indice du maillage dans le modèle. */
        int index{};
        /** @brief Positions XYZ en voie directe. */
        std::vector<float> fromPositions;
        /** @brief Positions XYZ en voie déviée. */
        std::vector<float> toPositions;
        /** @brief Normales XYZ en voie directe. */
        std::vector<float> fromNormals;
        /** @brief Normales XYZ en voie déviée. */
        std::vector<float> toNormals;
        /** @brief Positions XYZ de la troisième pose, vide pour deux positions. */
        std::vector<float> rightPositions;
        /** @brief Normales XYZ de la troisième pose, vide pour deux positions. */
        std::vector<float> rightNormals;
        /** @brief Positions XYZ de la quatrième pose, vide sans elle. */
        std::vector<float> farPositions;
        /** @brief Normales XYZ de la quatrième pose, vide sans elle. */
        std::vector<float> farNormals;
    };

    /** @brief Copie de travail d'un type et ses maillages mobiles. */
    struct Entry {
        /** @brief Modèle possédé dont les maillages mobiles sont réécrits. */
        std::unique_ptr<RaylibModel> work;
        /** @brief Maillages qui diffèrent entre les deux poses. */
        std::vector<MovingMesh> meshes;
        /** @brief Dernier mélange envoyé au GPU, négatif avant le premier. */
        double applied{-1.0};
        /** @brief Dernier poids de la troisième pose envoyé au GPU. */
        double appliedRight{};
        /** @brief Dernier poids de la quatrième pose envoyé au GPU. */
        double appliedFar{};
    };

    /** @brief Copies de travail indexées par identifiant de type. */
    std::map<std::string, Entry, std::less<>> entries_;
};

} // namespace tinytracks::rendering
