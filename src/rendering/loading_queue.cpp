/**
 * @file loading_queue.cpp
 * @brief Implémente la file des tâches du chargement, le budget d'une tranche et la mesure des
 *        intervalles entre images.
 */
#include "rendering/loading_queue.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Ajoute une tâche en fin de file.
 * @param job Tâche à exécuter.
 * @return Aucun (void).
 */
void LoadingJobQueue::push(LoadingJob job) {
    if (job.run) {
        jobs_.push_back(std::move(job));
    }
}

/**
 * @brief Insère des tâches avant celles qui restent, dans leur ordre.
 * @param jobs Tâches à exécuter juste après la tâche courante.
 * @return Aucun (void).
 */
void LoadingJobQueue::pushNext(std::vector<LoadingJob> jobs) {
    std::erase_if(jobs, [](const LoadingJob &job) { return !job.run; });
    jobs_.insert(jobs_.begin(), std::make_move_iterator(jobs.begin()),
                 std::make_move_iterator(jobs.end()));
}

/**
 * @brief Exécute des tâches jusqu'à épuisement du budget.
 * @param budgetSeconds Durée visée de la tranche, en secondes.
 * @param clock Horloge monotone en secondes.
 * @return Bilan de la tranche.
 */
LoadingSliceResult LoadingJobQueue::runSlice(double budgetSeconds,
                                             const std::function<double()> &clock) {
    LoadingSliceResult result;
    const double start = clock();
    while (!jobs_.empty()) {
        // La tâche quitte la file avant de s'exécuter : elle peut y insérer ses sous-tâches.
        LoadingJob job = std::move(jobs_.front());
        jobs_.pop_front();
        const auto status = job.run();
        if (status == LoadingJobStatus::Failed) {
            result.failed = true;
            result.failure = std::move(job.failure);
            jobs_.clear();
            return result;
        }
        if (status == LoadingJobStatus::Yield) {
            jobs_.push_front(std::move(job));
            return result;
        }
        progress_ = std::max(progress_, std::clamp(job.progress, 0.0, 1.0));
        ++result.completed;
        if (clock() - start >= budgetSeconds) {
            break;
        }
    }
    return result;
}

/**
 * @brief Indique si toutes les tâches sont terminées.
 * @param none Aucun paramètre.
 * @return Vrai si la file est vide.
 */
bool LoadingJobQueue::empty() const noexcept {
    return jobs_.empty();
}

/**
 * @brief Donne le nombre de tâches restantes.
 * @param none Aucun paramètre.
 * @return Tâches en attente.
 */
std::size_t LoadingJobQueue::size() const noexcept {
    return jobs_.size();
}

/**
 * @brief Donne l'avancement de la dernière tâche terminée.
 * @param none Aucun paramètre.
 * @return Part chargée, de 0 à 1.
 */
double LoadingJobQueue::progress() const noexcept {
    return progress_;
}

/**
 * @brief Abandonne les tâches restantes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void LoadingJobQueue::clear() noexcept {
    jobs_.clear();
    progress_ = 0.0;
}

/**
 * @brief Calcule le budget d'une tranche.
 * @param framePeriod Période d'image visée, en secondes.
 * @param presentSeconds Durée de la dernière présentation, en secondes.
 * @return Budget borné, en secondes.
 */
double loadingSliceBudget(double framePeriod, double presentSeconds) noexcept {
    const double present =
        std::isfinite(presentSeconds) && presentSeconds > 0.0 ? presentSeconds : 0.0;
    const double period = std::isfinite(framePeriod) ? framePeriod : 0.0;
    return std::clamp(period - present - kLoadingSliceMargin, kLoadingMinimumSlice,
                      kLoadingMaximumSlice);
}

/**
 * @brief Note la présentation d'une image.
 * @param seconds Instant de la présentation, en secondes.
 * @return Aucun (void).
 */
void FrameIntervalStats::mark(double seconds) {
    if (!std::isfinite(seconds)) {
        return;
    }
    if (last_) {
        intervals_.push_back(std::max(0.0, seconds - *last_));
    }
    last_ = seconds;
}

/**
 * @brief Oublie toutes les mesures.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void FrameIntervalStats::reset() noexcept {
    last_.reset();
    intervals_.clear();
}

/**
 * @brief Donne le nombre d'intervalles mesurés.
 * @param none Aucun paramètre.
 * @return Nombre d'intervalles.
 */
std::size_t FrameIntervalStats::count() const noexcept {
    return intervals_.size();
}

/**
 * @brief Donne le premier intervalle.
 * @param none Aucun paramètre.
 * @return Intervalle en secondes, ou zéro.
 */
double FrameIntervalStats::first() const noexcept {
    return intervals_.empty() ? 0.0 : intervals_.front();
}

/**
 * @brief Donne le plus long intervalle après le premier.
 * @param none Aucun paramètre.
 * @return Intervalle en secondes, ou zéro.
 */
double FrameIntervalStats::maximumAfterFirst() const noexcept {
    if (intervals_.size() < 2) {
        return 0.0;
    }
    return *std::max_element(std::next(intervals_.begin()), intervals_.end());
}

/**
 * @brief Donne la moyenne des intervalles.
 * @param none Aucun paramètre.
 * @return Moyenne en secondes, ou zéro.
 */
double FrameIntervalStats::mean() const noexcept {
    if (intervals_.empty()) {
        return 0.0;
    }
    return std::accumulate(intervals_.begin(), intervals_.end(), 0.0) /
           static_cast<double>(intervals_.size());
}

/**
 * @brief Donne un centile des intervalles, au rang le plus proche.
 * @param share Part des intervalles, de 0 à 1.
 * @return Intervalle en secondes, ou zéro.
 */
double FrameIntervalStats::percentile(double share) const {
    if (intervals_.empty()) {
        return 0.0;
    }
    std::vector<double> sorted = intervals_;
    std::ranges::sort(sorted);
    const double clamped = std::isfinite(share) ? std::clamp(share, 0.0, 1.0) : 1.0;
    // Rang le plus proche : le plus petit intervalle dont la part cumulée atteint share.
    const auto rank =
        static_cast<std::size_t>(std::ceil(clamped * static_cast<double>(sorted.size())));
    return sorted[std::clamp<std::size_t>(rank, 1, sorted.size()) - 1];
}

} // namespace tinytracks::rendering
