/**
 * @file glb_prefetch.cpp
 * @brief Implémente la validation des GLB du jeu et leur préchargement par un fil de travail.
 */
#include "rendering/glb_prefetch.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace {

/** @brief Signature « glTF » du conteneur binaire, en little-endian. */
constexpr std::uint32_t kGlbMagic{0x46546C67U};
/** @brief Type « JSON » du premier bloc du conteneur, en little-endian. */
constexpr std::uint32_t kJsonChunk{0x4E4F534AU};
/** @brief Taille de l'en-tête du conteneur et de l'en-tête du premier bloc, en octets. */
constexpr std::size_t kHeaderBytes{20};
/** @brief Nombre maximal de maillages accepté dans un GLB. */
constexpr std::size_t kMaximumMeshes{4096};

/**
 * @brief Décode un entier non signé little-endian du conteneur GLB.
 * @param bytes Contenu du fichier.
 * @param offset Position des quatre octets, à moins de bytes.size() - 3.
 * @return Entier décodé.
 */
std::uint32_t littleEndian(std::string_view bytes, std::size_t offset) noexcept {
    const auto at = [bytes, offset](std::size_t index) {
        return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + index]));
    };
    return at(0) | (at(1) << 8U) | (at(2) << 16U) | (at(3) << 24U);
}

} // namespace

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Valide un GLB dans le sous-ensemble du jeu et relit ses facteurs de matière.
 * @param bytes Contenu complet du fichier.
 * @return Document prêt à charger, ou absence.
 */
std::optional<GlbDocument> parseGlb(std::string_view bytes) {
    if (bytes.size() < kHeaderBytes || bytes.size() > kGlbMaximumBytes ||
        littleEndian(bytes, 0) != kGlbMagic || littleEndian(bytes, 4) != 2 ||
        littleEndian(bytes, 8) != bytes.size() || littleEndian(bytes, 16) != kJsonChunk) {
        return std::nullopt;
    }
    const std::size_t jsonSize = littleEndian(bytes, 12);
    if (jsonSize > bytes.size() - kHeaderBytes) {
        return std::nullopt;
    }
    // Seul le bloc JSON est analysé (quelques kilooctets) ; le tampon binaire reste à Raylib.
    const auto json = bytes.substr(kHeaderBytes, jsonSize);
    const auto data = nlohmann::json::parse(json.begin(), json.end(), nullptr, false);
    if (!data.is_object() || !data.contains("meshes") || !data["meshes"].is_array() ||
        data["meshes"].empty() || data["meshes"].size() > kMaximumMeshes ||
        !data.contains("buffers") || !data["buffers"].is_array() || data["buffers"].size() != 1 ||
        !data["buffers"][0].is_object() || data["buffers"][0].contains("uri")) {
        return std::nullopt;
    }
    // La libération sans contexte repose sur l'absence de textures et d'animations propres.
    for (const auto *key :
         {"textures", "images", "skins", "animations", "extensionsUsed", "extensionsRequired"}) {
        if (data.contains(key) && (!data[key].is_array() || !data[key].empty())) {
            return std::nullopt;
        }
    }
    auto factors = readMaterialFactors(data);
    if (!factors) {
        return std::nullopt;
    }
    return GlbDocument{std::string(bytes), std::move(*factors)};
}

/**
 * @brief Démarre le préchargeur.
 * @param reader Lecteur des fichiers.
 * @param threaded Vrai pour lire sur un fil de travail.
 * @return Aucun (constructeur).
 */
GlbPrefetcher::GlbPrefetcher(GlbReader reader, bool threaded)
    : reader_(std::move(reader)), threaded_(threaded && kGlbPrefetchThreaded) {
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    if (threaded_) {
        worker_ = std::jthread([this](const std::stop_token &stop) { work(stop); });
    }
#endif
}

/**
 * @brief Arrête le fil de travail et abandonne les demandes.
 * @param none Aucun paramètre.
 * @return Aucun (destructeur).
 */
GlbPrefetcher::~GlbPrefetcher() {
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    if (worker_.joinable()) {
        // Le jeton réveille l'attente du fil ; un fichier en cours de lecture est terminé.
        worker_.request_stop();
        worker_.join();
    }
#endif
}

/**
 * @brief Demande la lecture d'un GLB.
 * @param path Chemin du fichier.
 * @return Aucun (void).
 */
void GlbPrefetcher::request(std::string path) {
    {
        const std::scoped_lock lock(mutex_);
        slots_.push_back(Slot{std::move(path), SlotState::Queued, false, std::nullopt});
    }
    changed_.notify_all();
}

/**
 * @brief Indique si take(path) peut répondre sans attendre et rend la demande prioritaire.
 * @param path Chemin demandé.
 * @return Vrai si la demande est lue, absente, ou sans fil de travail.
 */
bool GlbPrefetcher::ready(const std::string &path) {
    if (!threaded_) {
        return true;
    }
    bool done = true;
    {
        const std::scoped_lock lock(mutex_);
        const auto found =
            std::ranges::find_if(slots_, [&path](const Slot &slot) { return slot.path == path; });
        if (found != slots_.end()) {
            done = found->state == SlotState::Done;
            found->wanted = true;
        }
    }
    if (!done) {
        changed_.notify_all();
    }
    return done;
}

/**
 * @brief Reprend la plus ancienne demande d'un chemin.
 * @param path Chemin demandé.
 * @return Document validé, ou absence.
 */
std::optional<GlbDocument> GlbPrefetcher::take(const std::string &path) {
    std::unique_lock lock(mutex_);
    const auto found =
        std::ranges::find_if(slots_, [&path](const Slot &slot) { return slot.path == path; });
    if (found == slots_.end()) {
        return std::nullopt;
    }
    if (!threaded_) {
        slots_.erase(found);
        lock.unlock();
        return readDocument(path);
    }
    // Demande attendue : le fil de travail la lit en priorité, même fenêtre d'avance pleine.
    found->wanted = true;
    changed_.notify_all();
    changed_.wait(lock, [&found] { return found->state == SlotState::Done; });
    auto document = std::move(found->document);
    slots_.erase(found);
    lock.unlock();
    changed_.notify_all();
    return document;
}

/**
 * @brief Abandonne toutes les demandes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void GlbPrefetcher::clear() {
    std::unique_lock lock(mutex_);
    // Une demande en lecture garde son adresse jusqu'à la fin de la lecture.
    changed_.wait(lock, [this] {
        return std::ranges::none_of(
            slots_, [](const Slot &slot) { return slot.state == SlotState::Reading; });
    });
    slots_.clear();
    lock.unlock();
    changed_.notify_all();
}

/**
 * @brief Donne le nombre de demandes pas encore reprises.
 * @param none Aucun paramètre.
 * @return Demandes en attente.
 */
std::size_t GlbPrefetcher::pending() const {
    const std::scoped_lock lock(mutex_);
    return slots_.size();
}

/**
 * @brief Lit et valide un fichier par le lecteur.
 * @param path Chemin du fichier.
 * @return Document validé, ou absence.
 */
std::optional<GlbDocument> GlbPrefetcher::readDocument(const std::string &path) const {
    if (!reader_) {
        return std::nullopt;
    }
    const auto bytes = reader_(path);
    if (!bytes) {
        return std::nullopt;
    }
    return parseGlb(*bytes);
}

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
/**
 * @brief Boucle du fil de travail.
 * @param stop Jeton d'arrêt fourni par le fil.
 * @return Aucun (void).
 */
void GlbPrefetcher::work(const std::stop_token &stop) {
    std::unique_lock lock(mutex_);
    while (!stop.stop_requested()) {
        const auto next = nextToRead();
        if (next == slots_.end()) {
            changed_.wait(lock, stop, [this] { return nextToRead() != slots_.end(); });
            continue;
        }
        next->state = SlotState::Reading;
        const std::string path = next->path;
        lock.unlock();
        auto document = readDocument(path);
        lock.lock();
        next->document = std::move(document);
        next->state = SlotState::Done;
        changed_.notify_all();
    }
}
#endif

/**
 * @brief Choisit la prochaine demande à lire.
 * @param none Aucun paramètre.
 * @return Demande attendue par le fil principal, sinon la plus ancienne demande non lue si la
 *         fenêtre d'avance le permet, sinon slots_.end() ; appelée sous mutex_.
 */
std::list<GlbPrefetcher::Slot>::iterator GlbPrefetcher::nextToRead() noexcept {
    const auto wanted = std::ranges::find_if(
        slots_, [](const Slot &slot) { return slot.state == SlotState::Queued && slot.wanted; });
    if (wanted != slots_.end()) {
        return wanted;
    }
    if (doneCount() >= kGlbPrefetchLookahead) {
        return slots_.end();
    }
    return std::ranges::find_if(slots_,
                                [](const Slot &slot) { return slot.state == SlotState::Queued; });
}

/**
 * @brief Compte les demandes lues et pas encore reprises.
 * @param none Aucun paramètre.
 * @return Nombre de demandes à l'état Done.
 */
std::size_t GlbPrefetcher::doneCount() const noexcept {
    return static_cast<std::size_t>(std::ranges::count_if(
        slots_, [](const Slot &slot) { return slot.state == SlotState::Done; }));
}

} // namespace tinytracks::rendering
