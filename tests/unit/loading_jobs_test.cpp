/**
 * @file loading_jobs_test.cpp
 * @brief Recette sans GPU du chargement fluide : file des tâches par tranches de temps (budget,
 *        tâche cédée, échec, insertion), budget d'une tranche, mesure des intervalles entre
 *        images, validation des GLB et préchargement par un fil de travail (ordre, priorité,
 *        fenêtre d'avance, arrêt propre).
 */
#include "rendering/glb_prefetch.hpp"
#include "rendering/loading_queue.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

/**
 * @brief Arrête la recette si une propriété est fausse.
 * @param condition Condition attendue.
 * @param message Diagnostic technique.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Compare deux durées à une tolérance près.
 * @param actual Valeur mesurée, en secondes.
 * @param expected Valeur attendue, en secondes.
 * @return Vrai si l'écart est inférieur à une microseconde.
 */
bool near(double actual, double expected) {
    return std::abs(actual - expected) < 1e-6;
}

/**
 * @brief Construit un GLB minimal du sous-ensemble du jeu, sans tampon binaire.
 * @param json Document glTF du bloc JSON.
 * @return Contenu complet du fichier.
 */
std::string makeGlb(std::string json) {
    while (json.size() % 4 != 0) {
        json.push_back(' ');
    }
    const auto put = [](std::string &out, std::uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8) {
            out.push_back(static_cast<char>((value >> static_cast<unsigned>(shift)) & 0xFFU));
        }
    };
    std::string bytes;
    put(bytes, 0x46546C67U);
    put(bytes, 2U);
    put(bytes, static_cast<std::uint32_t>(20 + json.size()));
    put(bytes, static_cast<std::uint32_t>(json.size()));
    put(bytes, 0x4E4F534AU);
    return bytes + json;
}

/** @brief Document glTF valide : un maillage, un tampon interne et deux matières. */
const std::string kValidJson =
    R"({"asset":{"version":"2.0"},"meshes":[{"primitives":[]}],"buffers":[{"byteLength":0}],)"
    R"("materials":[{"pbrMetallicRoughness":{"metallicFactor":0.25,"roughnessFactor":0.5}},{}]})";

/**
 * @brief Vérifie la file des tâches : ordre, budget, au moins une tâche par tranche, tâche
 *        cédée reprise en tête, insertion après la tâche courante, échec et avancement.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkQueue() {
    using namespace tinytracks::rendering;
    LoadingJobQueue queue;
    std::vector<int> order;
    double now = 0.0;
    // Chaque tâche « dure » 4 ms sur l'horloge simulée.
    const auto clock = [&now] { return now; };
    for (int index = 0; index < 5; ++index) {
        queue.push({[&order, &now, index] {
                        order.push_back(index);
                        now += 0.004;
                        return LoadingJobStatus::Done;
                    },
                    0.1 * (index + 1),
                    {}});
    }
    queue.push({});
    require(queue.size() == 5, "a job without work is ignored");
    auto slice = queue.runSlice(0.010, clock);
    require(slice.completed == 3 && order == std::vector<int>{0, 1, 2},
            "a slice stops once its budget is spent (4 + 4 + 4 ms > 10 ms)");
    require(near(queue.progress(), 0.3) && queue.size() == 2, "progress of the last job done");
    slice = queue.runSlice(0.0, clock);
    require(slice.completed == 1 && order.back() == 3, "at least one job per slice");
    slice = queue.runSlice(-1.0, clock);
    require(slice.completed == 1 && queue.empty() && near(queue.progress(), 0.5),
            "a negative budget still runs one job");

    // Tâche cédée : la tranche s'arrête, la même tâche est reprise en tête à la suivante.
    int attempts = 0;
    queue.push({[&attempts] {
                    ++attempts;
                    return attempts < 3 ? LoadingJobStatus::Yield : LoadingJobStatus::Done;
                },
                0.6,
                {}});
    queue.push({[&order] {
                    order.push_back(10);
                    return LoadingJobStatus::Done;
                },
                0.7,
                {}});
    slice = queue.runSlice(1.0, clock);
    require(slice.completed == 0 && !slice.failed && attempts == 1 && queue.size() == 2,
            "a yielding job ends the slice");
    static_cast<void>(queue.runSlice(1.0, clock));
    slice = queue.runSlice(1.0, clock);
    require(attempts == 3 && slice.completed == 2 && order.back() == 10 && queue.empty(),
            "the yielding job resumes first, then the others");

    // Une tâche détaille son étape : ses sous-tâches passent avant les tâches restantes.
    order.clear();
    queue.push({[&queue, &order] {
                    order.push_back(1);
                    std::vector<LoadingJob> next;
                    for (int child = 2; child <= 3; ++child) {
                        next.push_back({[&order, child] {
                                            order.push_back(child);
                                            return LoadingJobStatus::Done;
                                        },
                                        0.8,
                                        {}});
                    }
                    queue.pushNext(std::move(next));
                    return LoadingJobStatus::Done;
                },
                0.75,
                {}});
    queue.push({[&order] {
                    order.push_back(4);
                    return LoadingJobStatus::Done;
                },
                0.9,
                {}});
    slice = queue.runSlice(1.0, clock);
    require(slice.completed == 4 && order == std::vector<int>{1, 2, 3, 4},
            "inserted jobs run right after the current one, in order");

    // Un échec vide la file et rapporte le message de la tâche ; l'avancement ne recule pas.
    queue.push({[] { return LoadingJobStatus::Done; }, 0.2, {}});
    queue.push({[] { return LoadingJobStatus::Failed; }, 0.95, "missing model"});
    queue.push({[] { return LoadingJobStatus::Done; }, 1.0, {}});
    slice = queue.runSlice(1.0, clock);
    require(slice.failed && slice.failure == "missing model" && slice.completed == 1 &&
                queue.empty() && near(queue.progress(), 0.9),
            "a failure clears the queue with its message, progress never goes back");
    queue.push({[] { return LoadingJobStatus::Done; }, 7.0, {}});
    static_cast<void>(queue.runSlice(1.0, clock));
    require(near(queue.progress(), 1.0), "progress is clamped to 1");
    queue.clear();
    require(queue.empty() && queue.progress() == 0.0, "clear resets the queue");
}

/**
 * @brief Vérifie le budget d'une tranche : période moins dessin et marge, borné.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkBudget() {
    using namespace tinytracks::rendering;
    require(near(loadingSliceBudget(kLoadingFramePeriod, 0.0), kLoadingMaximumSlice),
            "a cheap screen leaves the maximum budget");
    require(near(loadingSliceBudget(kLoadingFramePeriod, 0.005),
                 kLoadingFramePeriod - 0.005 - kLoadingSliceMargin),
            "the drawing time is taken from the frame period");
    require(near(loadingSliceBudget(kLoadingFramePeriod, 0.5), kLoadingMinimumSlice),
            "a slow screen still leaves a minimal budget");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    require(near(loadingSliceBudget(kLoadingFramePeriod, nan), kLoadingMaximumSlice) &&
                near(loadingSliceBudget(kLoadingFramePeriod, -1.0), kLoadingMaximumSlice),
            "an invalid drawing time counts as zero");
    require(near(loadingSliceBudget(nan, 0.0), kLoadingMinimumSlice),
            "an invalid period gives the minimal budget");
    require(kLoadingMaximumSlice + kLoadingSliceMargin < kLoadingFramePeriod,
            "the maximal slice leaves room for drawing at 60 Hz");
}

/**
 * @brief Vérifie la mesure des intervalles entre images : premier intervalle, maximum après
 *        lui, moyenne et centile au rang le plus proche.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkFrameStats() {
    using namespace tinytracks::rendering;
    FrameIntervalStats stats;
    require(stats.count() == 0 && stats.percentile(0.95) == 0.0 && stats.mean() == 0.0 &&
                stats.first() == 0.0 && stats.maximumAfterFirst() == 0.0,
            "no interval before two frames");
    double now = 10.0;
    stats.mark(now);
    stats.mark(std::numeric_limits<double>::quiet_NaN());
    now += 0.3;
    stats.mark(now);
    for (int frame = 0; frame < 18; ++frame) {
        now += 0.016;
        stats.mark(now);
    }
    now += 0.040;
    stats.mark(now);
    require(stats.count() == 20, "one interval per frame after the first, NaN ignored");
    require(near(stats.first(), 0.3) && near(stats.maximumAfterFirst(), 0.040),
            "the first interval is reported apart");
    require(near(stats.percentile(0.95), 0.040) && near(stats.percentile(0.90), 0.016),
            "nearest-rank percentile");
    require(near(stats.percentile(1.0), 0.3) && near(stats.percentile(0.0), 0.016),
            "percentile bounds");
    require(near(stats.mean(), (0.3 + 18 * 0.016 + 0.040) / 20.0), "mean interval");
    stats.reset();
    stats.mark(1.0);
    require(stats.count() == 0, "reset forgets the previous frame");
}

/**
 * @brief Vérifie la validation des GLB : document minimal, refus des conteneurs abîmés ou hors
 *        du sous-ensemble du jeu, et vrai modèle du dépôt.
 * @param models Dossier assets/models du dépôt.
 * @return Aucun (void).
 */
void checkParseGlb(const std::filesystem::path &models) {
    using namespace tinytracks::rendering;
    const auto valid = parseGlb(makeGlb(kValidJson));
    require(valid && valid->factors.size() == 2 && valid->bytes.size() % 4 == 0 &&
                std::abs(valid->factors[0].metallic - 0.25F) < 1e-6F &&
                std::abs(valid->factors[1].roughness - 1.0F) < 1e-6F,
            "a minimal GLB is accepted with its material factors");
    auto truncated = makeGlb(kValidJson);
    truncated.pop_back();
    auto badMagic = makeGlb(kValidJson);
    badMagic[0] = 'x';
    for (const auto &rejected :
         {std::string(), std::string("glTF"), truncated, badMagic,
          makeGlb(R"({"meshes":[],"buffers":[{"byteLength":0}]})"),
          makeGlb(R"({"meshes":[{}],"buffers":[{"uri":"outside.bin"}]})"),
          makeGlb(R"({"meshes":[{}],"buffers":[{"byteLength":0}],"textures":[{}]})"),
          makeGlb(R"({"meshes":[{}],"buffers":[{"byteLength":0}],)"
                  R"("materials":[{"pbrMetallicRoughness":{"metallicFactor":2}}]})"),
          makeGlb("not json")}) {
        require(!parseGlb(rejected), "damaged or unsupported GLB refused");
    }
    std::ifstream stream(models / "straight.glb", std::ios::binary);
    const std::string bytes(std::istreambuf_iterator<char>{stream}, {});
    const auto straight = parseGlb(bytes);
    require(straight && straight->bytes == bytes && !straight->factors.empty(),
            "the straight rail model of the repository is accepted");
}

/**
 * @brief Lecteur de fichiers en mémoire pour le préchargeur, qui compte ses appels et peut
 *        ralentir chaque lecture.
 */
struct FakeReader {
    /** @brief Fichiers connus, par chemin. */
    std::map<std::string, std::string> files;
    /** @brief Nombre de lectures, quel que soit le fil. */
    std::atomic<int> calls{0};
    /** @brief Durée simulée de chaque lecture, en millisecondes. */
    int delayMs{0};
    /** @brief Fil de la dernière lecture. */
    std::thread::id lastThread;
    /** @brief Protège lastThread. */
    std::mutex mutex;

    /**
     * @brief Lit un fichier en mémoire.
     * @param path Chemin demandé.
     * @return Contenu, ou absence si le chemin est inconnu.
     */
    std::optional<std::string> read(const std::string &path) {
        ++calls;
        {
            const std::scoped_lock lock(mutex);
            lastThread = std::this_thread::get_id();
        }
        if (delayMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        }
        const auto found = files.find(path);
        if (found == files.end()) {
            return std::nullopt;
        }
        return found->second;
    }
};

/**
 * @brief Attend qu'une condition devienne vraie, au plus deux secondes.
 * @param condition Condition interrogée toutes les millisecondes.
 * @return Vrai si la condition est devenue vraie à temps.
 */
template <typename Condition> bool eventually(Condition condition) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return condition();
}

/**
 * @brief Vérifie le préchargeur avec un fil de travail : lecture hors du fil principal, ordre,
 *        doublons, fichier manquant, fenêtre d'avance, priorité d'une demande attendue, abandon
 *        et arrêt pendant des lectures.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkThreadedPrefetch() {
    using namespace tinytracks::rendering;
    FakeReader reader;
    const auto glb = makeGlb(kValidJson);
    constexpr int kFiles = 120;
    for (int index = 0; index < kFiles; ++index) {
        reader.files["model_" + std::to_string(index) + ".glb"] = glb;
    }
    {
        GlbPrefetcher prefetcher([&reader](const std::string &path) { return reader.read(path); },
                                 true);
        require(prefetcher.ready("never_requested.glb") && !prefetcher.take("never_requested.glb"),
                "a path never requested is ready and gives nothing");
        for (int index = 0; index < kFiles; ++index) {
            prefetcher.request("model_" + std::to_string(index) + ".glb");
        }
        // Fenêtre d'avance : le fil s'arrête après kGlbPrefetchLookahead fichiers non repris.
        require(eventually([&reader] {
                    return reader.calls.load() == static_cast<int>(kGlbPrefetchLookahead);
                }),
                "the worker reads ahead up to the lookahead window");
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        require(reader.calls.load() == static_cast<int>(kGlbPrefetchLookahead),
                "the worker waits once the window is full");
        {
            const std::scoped_lock lock(reader.mutex);
            require(reader.lastThread != std::this_thread::get_id(),
                    "files are read off the main thread");
        }
        require(prefetcher.ready("model_0.glb") && prefetcher.take("model_0.glb"),
                "the oldest request is ready and taken");
        // Demande attendue hors de la fenêtre : lue en priorité, sans interblocage.
        const auto far = prefetcher.take("model_100.glb");
        require(far && far->factors.size() == 2, "an awaited request is read first");
        for (int index = 1; index < 60; ++index) {
            const auto path = "model_" + std::to_string(index) + ".glb";
            const auto document = prefetcher.take(path);
            require(document && document->bytes == glb, "requests are taken in order");
        }
        prefetcher.request("model_7.glb");
        prefetcher.request("model_7.glb");
        prefetcher.request("missing.glb");
        require(prefetcher.take("model_7.glb") && prefetcher.take("model_7.glb"),
                "a path requested twice is read twice");
        require(!prefetcher.take("missing.glb") && prefetcher.ready("missing.glb"),
                "a missing file gives nothing and is no longer pending");
        prefetcher.clear();
        require(prefetcher.pending() == 0, "clear drops every request");
        // Arrêt pendant des lectures lentes : le destructeur attend au plus la lecture en cours.
        reader.delayMs = 20;
        for (int index = 0; index < 40; ++index) {
            prefetcher.request("model_" + std::to_string(index) + ".glb");
        }
        require(eventually([&prefetcher] { return prefetcher.pending() == 40; }),
                "slow requests queued");
    }
    require(reader.calls.load() < static_cast<int>(kGlbPrefetchLookahead) + 70 + 40,
            "the destructor stops the worker without reading every request");
}

/**
 * @brief Vérifie le préchargeur sans fil de travail (Web, Android) : lecture sur place, au
 *        moment de take.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkInlinePrefetch() {
    using namespace tinytracks::rendering;
    FakeReader reader;
    reader.files["a.glb"] = makeGlb(kValidJson);
    reader.files["broken.glb"] = "broken";
    GlbPrefetcher prefetcher([&reader](const std::string &path) { return reader.read(path); },
                             false);
    prefetcher.request("a.glb");
    prefetcher.request("broken.glb");
    require(prefetcher.ready("a.glb") && reader.calls.load() == 0,
            "nothing is read before take without a worker");
    require(prefetcher.take("a.glb") && reader.calls.load() == 1, "take reads the file");
    {
        const std::scoped_lock lock(reader.mutex);
        require(reader.lastThread == std::this_thread::get_id(), "read on the calling thread");
    }
    require(!prefetcher.take("broken.glb") && prefetcher.pending() == 0,
            "a refused file gives nothing");
    GlbPrefetcher empty(GlbReader{}, true);
    empty.request("a.glb");
    require(!empty.take("a.glb"), "a prefetcher without reader reads nothing");
}

} // namespace

/**
 * @brief Exécute la recette du chargement fluide.
 * @param argc Nombre d'arguments, dont le dossier assets/models.
 * @param argv Arguments de la ligne de commande.
 * @return Zéro si toutes les vérifications réussissent.
 */
int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "usage: tinytracks_loading_jobs_tests <assets/models>\n";
        return 2;
    }
    try {
        checkQueue();
        checkBudget();
        checkFrameStats();
        checkParseGlb(argv[1]);
        checkThreadedPrefetch();
        checkInlinePrefetch();
        std::cout << "Loading jobs: time-sliced queue, slice budget, frame intervals, GLB "
                     "validation, threaded and inline prefetch: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
