/**
 * @file loading_queue.hpp
 * @brief Déclare la file des tâches fines du chargement, exécutées par tranches de temps entre
 *        deux images de l'écran de chargement, le budget d'une tranche et la mesure des
 *        intervalles entre images. Logique pure, sans Raylib.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Période d'image visée pendant le chargement, en secondes (60 Hz). */
inline constexpr double kLoadingFramePeriod{1.0 / 60.0};
/**
 * @brief Marge gardée dans chaque image pour la présentation et les imprévus, en secondes : le
 *        dépassement de la dernière tâche d'une tranche y tient le plus souvent.
 */
inline constexpr double kLoadingSliceMargin{0.003};
/** @brief Budget minimal d'une tranche, en secondes : le chargement avance toujours un peu. */
inline constexpr double kLoadingMinimumSlice{0.002};
/** @brief Budget maximal d'une tranche, en secondes. */
inline constexpr double kLoadingMaximumSlice{0.012};

/** @brief Issue de l'exécution d'une tâche de chargement. */
enum class LoadingJobStatus : std::uint8_t {
    /** @brief Tâche terminée ; la suivante peut commencer. */
    Done,
    /** @brief Donnée pas encore prête (lecture en arrière-plan) : la tâche sera reprise à la
     *         prochaine tranche, sans bloquer l'image. */
    Yield,
    /** @brief Ressource indispensable absente : le chargement est abandonné. */
    Failed,
};

/** @brief Tâche fine du chargement : un modèle, une pose, une vignette, un shader. */
struct LoadingJob {
    /** @brief Travail à exécuter sur le fil principal ; il peut ajouter des tâches (pushNext). */
    std::function<LoadingJobStatus()> run;
    /** @brief Avancement atteint quand la tâche est terminée, de 0 à 1. */
    double progress{};
    /** @brief Message journalisé si la tâche échoue, sans accents (sortie console). */
    std::string failure;
};

/** @brief Bilan d'une tranche du chargement. */
struct LoadingSliceResult {
    /** @brief Nombre de tâches terminées pendant la tranche. */
    std::size_t completed{};
    /** @brief Vrai si une tâche a échoué ; la file est alors vidée. */
    bool failed{};
    /** @brief Message de la tâche en échec, vide sinon. */
    std::string failure;
};

/**
 * @brief File ordonnée des tâches du chargement.
 *
 * Chaque tranche exécute des tâches dans l'ordre jusqu'à épuisement de son budget, au moins une
 * par tranche : une tâche longue ne retarde qu'une image. Une tâche qui cède (Yield) est reprise à
 * la tranche suivante, en tête de file.
 */
class LoadingJobQueue {
public:
    /**
     * @brief Ajoute une tâche en fin de file.
     * @param job Tâche à exécuter ; une tâche sans travail est ignorée.
     * @return Aucun (void).
     */
    void push(LoadingJob job);

    /**
     * @brief Insère des tâches avant celles qui restent, dans leur ordre : une tâche en cours
     *        peut ainsi détailler son étape (pièces lues dans le catalogue).
     * @param jobs Tâches à exécuter juste après la tâche courante.
     * @return Aucun (void).
     */
    void pushNext(std::vector<LoadingJob> jobs);

    /**
     * @brief Exécute des tâches jusqu'à épuisement du budget, d'une tâche cédée, d'un échec ou
     *        de la file.
     * @param budgetSeconds Durée visée de la tranche, en secondes ; au moins une tâche est
     *        exécutée même si elle est nulle ou négative.
     * @param clock Horloge monotone en secondes, appelée avant et après chaque tâche.
     * @return Bilan de la tranche.
     */
    LoadingSliceResult runSlice(double budgetSeconds, const std::function<double()> &clock);

    /**
     * @brief Indique si toutes les tâches sont terminées.
     * @param none Aucun paramètre.
     * @return Vrai si la file est vide.
     */
    [[nodiscard]] bool empty() const noexcept;

    /**
     * @brief Donne le nombre de tâches restantes.
     * @param none Aucun paramètre.
     * @return Tâches en attente, tâche cédée comprise.
     */
    [[nodiscard]] std::size_t size() const noexcept;

    /**
     * @brief Donne l'avancement de la dernière tâche terminée ; il ne recule jamais.
     * @param none Aucun paramètre.
     * @return Part chargée, de 0 à 1.
     */
    [[nodiscard]] double progress() const noexcept;

    /**
     * @brief Abandonne les tâches restantes et remet l'avancement à zéro.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear() noexcept;

private:
    /** @brief Tâches en attente, la prochaine en tête. */
    std::deque<LoadingJob> jobs_;
    /** @brief Avancement de la dernière tâche terminée, de 0 à 1. */
    double progress_{};
};

/**
 * @brief Calcule le budget d'une tranche pour tenir la période d'image visée.
 * @param framePeriod Période d'image visée, en secondes.
 * @param presentSeconds Durée mesurée de la dernière présentation (dessin de l'écran), en
 *        secondes ; non finie ou négative : comptée nulle.
 * @return framePeriod moins presentSeconds et kLoadingSliceMargin, borné entre
 *         kLoadingMinimumSlice et kLoadingMaximumSlice.
 */
[[nodiscard]] double loadingSliceBudget(double framePeriod, double presentSeconds) noexcept;

/**
 * @brief Mesure les intervalles entre images successives pendant le chargement (diagnostic
 *        TINYTRACKS_LOADING_STATS=1).
 */
class FrameIntervalStats {
public:
    /**
     * @brief Note la présentation d'une image et l'intervalle depuis la précédente.
     * @param seconds Instant de la présentation, en secondes d'une horloge monotone ; non fini :
     *        ignoré.
     * @return Aucun (void).
     */
    void mark(double seconds);

    /**
     * @brief Oublie toutes les mesures.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept;

    /**
     * @brief Donne le nombre d'intervalles mesurés.
     * @param none Aucun paramètre.
     * @return Nombre d'images notées moins une, ou zéro.
     */
    [[nodiscard]] std::size_t count() const noexcept;

    /**
     * @brief Donne le premier intervalle, souvent allongé par la création de la fenêtre.
     * @param none Aucun paramètre.
     * @return Intervalle en secondes, ou zéro sans mesure.
     */
    [[nodiscard]] double first() const noexcept;

    /**
     * @brief Donne le plus long intervalle après le premier.
     * @param none Aucun paramètre.
     * @return Intervalle en secondes, ou zéro avec moins de deux intervalles.
     */
    [[nodiscard]] double maximumAfterFirst() const noexcept;

    /**
     * @brief Donne la moyenne des intervalles.
     * @param none Aucun paramètre.
     * @return Moyenne en secondes, ou zéro sans mesure.
     */
    [[nodiscard]] double mean() const noexcept;

    /**
     * @brief Donne un centile des intervalles (rang le plus proche).
     * @param share Part des intervalles inférieurs ou égaux au résultat, de 0 à 1.
     * @return Intervalle en secondes, ou zéro sans mesure.
     */
    [[nodiscard]] double percentile(double share) const;

private:
    /** @brief Instant de la dernière image notée, absent avant la première. */
    std::optional<double> last_;
    /** @brief Intervalles mesurés, en secondes, dans l'ordre. */
    std::vector<double> intervals_;
};

} // namespace tinytracks::rendering
