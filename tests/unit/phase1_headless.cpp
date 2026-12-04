/**
 * @file phase1_headless.cpp
 * @brief Recette autonome des briques de phase 1 indépendantes des dépendances tierces.
 */
#include "app/frame_loop.hpp"
#include "core/flat_board.hpp"
#include "platform/common/file_services.hpp"
#include "platform/common/input.hpp"
#include "rendering/camera.hpp"
#include "rendering/resource_cache.hpp"
#include "require_value.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

/** @brief Extraction vérifiée des résultats facultatifs de recette. */
using tinytracks::testing::requireValue;

/**
 * @brief Vérifie une condition même en configuration Release.
 * @param condition Condition attendue.
 * @param message Diagnostic technique si elle est fausse.
 * @return Aucun (void).
 */
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

/**
 * @brief Vérifie les pas fixes, les anomalies et les transitions de vie.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkClock() {
    using tinytracks::app::AppState;
    using tinytracks::core::FrameClock;
    tinytracks::app::FrameLoop loop;
    require(!loop.frame(1.0), "stopped frame");
    require(loop.init() && !loop.init(), "initialization");
    require(requireValue(loop.frame(FrameClock::kStepSeconds / 2.0), "first frame").steps == 0,
            "half step");
    require(requireValue(loop.frame(FrameClock::kStepSeconds / 2.0), "second frame").steps == 1,
            "full step");
    require(requireValue(loop.frame(-1.0), "negative frame").discarded, "negative delta");
    require(
        requireValue(loop.frame(std::numeric_limits<double>::quiet_NaN()), "NaN frame").discarded,
        "NaN delta");
    const auto batch = requireValue(loop.frame(100.0), "catch-up frame");
    require(batch.steps == FrameClock::kMaxSteps && batch.discarded, "bounded catch-up");
    require(requireValue(loop.frame(0.0), "zero-delta frame").steps == 0, "no backlog");
    loop.pause();
    require(loop.state() == AppState::Paused && !loop.frame(10.0), "pause");
    loop.resume();
    require(requireValue(loop.frame(500.0), "first frame after resume").steps == 0,
            "resume without debt");
    require(requireValue(loop.frame(FrameClock::kStepSeconds), "second frame after resume").steps ==
                1,
            "resume normal frame");
    loop.shutdown();
    require(loop.state() == AppState::Stopped && !loop.frame(1.0), "shutdown");
}

/**
 * @brief Vérifie clic, tap, glissement, pincement et suppression du clic synthétique.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkInput() {
    using tinytracks::platform::RawInput;
    tinytracks::platform::InputMapper mapper;
    RawInput raw{};
    raw.primaryDown = true;
    require(mapper.map(raw).pressed, "mouse press");
    raw.primaryDown = false;
    require(mapper.map(raw).tap, "mouse click");
    raw.touchCount = 1;
    require(mapper.map(raw).pressed, "touch press");
    raw.touchCount = 0;
    raw.primaryDown = true;
    require(mapper.map(raw).tap, "touch release");
    require(!mapper.map(raw).pressed, "synthetic mouse suppressed");
    raw.primaryDown = false;
    require(!mapper.map(raw).tap, "no duplicate tap");
    raw.touchCount = 1;
    static_cast<void>(mapper.map(raw));
    raw.pointer.x = 20.0;
    require(mapper.map(raw).pan.x == 20.0, "touch drag");
    raw.touchCount = 0;
    require(!mapper.map(raw).tap, "drag must not select");
    raw.touchCount = 2;
    raw.secondTouch.x = 40.0;
    static_cast<void>(mapper.map(raw));
    raw.secondTouch.x = 60.0;
    require(mapper.map(raw).zoom > 0.0, "pinch zoom");
    raw.touchCount = 1;
    static_cast<void>(mapper.map(raw));
    raw.touchCount = 0;
    require(!mapper.map(raw).tap, "pinch must not select");
    mapper.reset();
    raw.wheel = 1.0;
    require(mapper.map(raw).zoom > 0.0, "mouse wheel");
    raw.wheel = 0.0;
    // Clic droit bref : rotation de pièce, sans orbite parasite.
    mapper.reset();
    raw = RawInput{};
    raw.pointer = {100.0, 100.0};
    static_cast<void>(mapper.map(raw));
    raw.orbitDown = true;
    static_cast<void>(mapper.map(raw));
    raw.pointer.x = 103.0;
    const auto jitter = mapper.map(raw);
    require(jitter.orbit.x == 0.0 && !jitter.secondaryTap, "short secondary press does not orbit");
    raw.orbitDown = false;
    require(mapper.map(raw).secondaryTap, "secondary click");
    // Clic droit glissé : orbite, jamais de rotation de pièce.
    raw.orbitDown = true;
    static_cast<void>(mapper.map(raw));
    raw.pointer.x = 140.0;
    require(mapper.map(raw).orbit.x != 0.0, "secondary drag orbits");
    raw.orbitDown = false;
    require(!mapper.map(raw).secondaryTap, "secondary drag is not a click");
    raw.fine = true;
    require(mapper.map(raw).fine, "precision modifier");
    // Deux doigts qui tournent (N7.3) : orbite horizontale, en plus du pincement.
    mapper.reset();
    raw = RawInput{};
    raw.touchCount = 2;
    raw.pointer = {100.0, 100.0};
    raw.secondTouch = {200.0, 100.0};
    static_cast<void>(mapper.map(raw));
    raw.secondTouch = {200.0, 120.0};
    require(mapper.map(raw).orbit.x > 0.0, "two-finger twist orbits");
    raw.touchCount = 0;
    require(!mapper.map(raw).tap, "twist must not select");
    // Appui long immobile : nouvel appui « souris », sans glissement de caméra ensuite.
    mapper.reset();
    raw = RawInput{};
    raw.touchCount = 1;
    raw.pointer = {300.0, 300.0};
    raw.seconds = 10.0;
    const auto first = mapper.map(raw);
    require(first.pressed && first.touch, "long press starts as touch");
    raw.seconds = 10.2;
    require(!mapper.map(raw).pressed, "short hold is not a long press");
    raw.seconds = 10.6;
    const auto held = mapper.map(raw);
    require(held.pressed && !held.touch && held.down, "long press becomes a mouse press");
    raw.pointer.x = 340.0;
    const auto drag = mapper.map(raw);
    require(drag.pan.x == 0.0 && !drag.touch, "long press drag lifts instead of panning");
    raw.touchCount = 0;
    const auto lifted = mapper.map(raw);
    require(lifted.released && !lifted.touch && !lifted.tap, "long press release");
    raw.touchCount = 1;
    raw.seconds = 20.0;
    static_cast<void>(mapper.map(raw));
    raw.pointer.x = 380.0;
    require(mapper.map(raw).pan.x == 40.0, "next touch drag pans again");
    // Toucher lent sans glissement : le relâchement reste un tap (bouton de l'interface).
    raw.touchCount = 0;
    static_cast<void>(mapper.map(raw));
    raw.touchCount = 1;
    raw.seconds = 30.0;
    static_cast<void>(mapper.map(raw));
    raw.seconds = 31.0;
    require(mapper.map(raw).pressed, "slow touch becomes a long press");
    raw.touchCount = 0;
    const auto slowTap = mapper.map(raw);
    require(slowTap.released && slowTap.tap && !slowTap.touch, "slow touch still taps");
}

/**
 * @brief Vérifie le picking, les limites de zoom, le pan et le recentrage.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCamera() {
    tinytracks::rendering::CameraController camera;
    const tinytracks::core::Viewport viewport{800.0, 600.0};
    auto ground = camera.pickGround({400.0, 300.0}, viewport);
    require(ground && ground->x == 0.0 && ground->z == 0.0, "center picking");
    require(!camera.pickGround({-1.0, 0.0}, viewport), "outside picking");
    require(!camera.pickGround({0.0, 0.0}, {0.0, 0.0}), "invalid viewport");
    const auto right = requireValue(camera.pickGround({500.0, 300.0}, viewport), "right picking");
    require(right.x > 0.0 && right.z < 0.0, "right basis");
    camera.pan({100.0, 0.0}, viewport);
    camera.zoom(100.0);
    camera.orbit({50.0, 1000.0});
    for (int i = 0; i < 10; ++i) {
        camera.update(0.25);
    }
    require(camera.view().target.x < -1.0, "pan target");
    require(std::abs(camera.view().verticalSize - 2.0) < 1e-8, "zoom lower bound");
    camera.recenter();
    for (int i = 0; i < 10; ++i) {
        camera.update(0.25);
    }
    require(std::abs(camera.view().target.x) < 1e-8 &&
                std::abs(camera.view().verticalSize - 12.0) < 1e-8,
            "recenter");
    camera.setTargetBounds(tinytracks::core::FlatBoard::kHalfExtent);
    camera.pan({-10000.0, -10000.0}, viewport);
    for (int i = 0; i < 10; ++i) {
        camera.update(0.25);
    }
    require(std::abs(camera.view().target.x) <= tinytracks::core::FlatBoard::kHalfExtent &&
                std::abs(camera.view().target.z) <= tinytracks::core::FlatBoard::kHalfExtent,
            "bounded camera target");
    // Le zoom à la molette garde immobile le point du sol situé sous le curseur.
    tinytracks::rendering::CameraController focused;
    const tinytracks::core::Vec2 cursor{620.0, 180.0};
    const auto aimed = requireValue(focused.pickGround(cursor, viewport), "aimed ground");
    focused.zoomAt(0.6, cursor, viewport);
    for (int i = 0; i < 10; ++i) {
        focused.update(0.25);
    }
    const auto kept = requireValue(focused.pickGround(cursor, viewport), "zoomed ground");
    require(focused.view().verticalSize < 12.0 && std::abs(kept.x - aimed.x) < 1e-6 &&
                std::abs(kept.z - aimed.z) < 1e-6,
            "zoom toward cursor");
    focused.zoomAt(0.3, {std::numeric_limits<double>::quiet_NaN(), 0.0}, viewport);
    require(std::isfinite(focused.view().target.x), "invalid cursor zoom stays finite");
    require(tinytracks::core::FlatBoard::contains({-64.0, 0.0, 64.0}), "board edges");
    require(!tinytracks::core::FlatBoard::contains({64.01, 0.0, 0.0}), "outside board");
}

/**
 * @brief Vérifie les fichiers réels dans un répertoire temporaire fourni par la recette.
 * @param root Répertoire neuf dédié au test.
 * @return Aucun (void).
 */
void checkServices(const std::filesystem::path &root) {
    using tinytracks::platform::ServiceError;
    tinytracks::platform::FileStorage storage(root);
    require(!storage.requestWrite({.key = "../escape", .content = "test"}), "unsafe storage key");
    require(storage.requestWrite({.key = "settings", .content = "first"}).has_value(),
            "write request");
    require(storage.requestRead("settings").error() == ServiceError::Busy, "busy storage");
    require(requireValue(storage.poll(), "write response").has_value() && !storage.poll(),
            "write completion");
    require(storage.requestWrite({.key = "settings", .content = "second"}).has_value(),
            "replace request");
    require(requireValue(storage.poll(), "replace response").has_value(), "replace completion");
    require(storage.requestRead("settings").has_value(), "read request");
    require(requireValue(storage.poll(), "read response").value() == "second", "read content");
    require(storage.requestRead("absent").has_value(), "missing request");
    const auto missing = requireValue(storage.poll(), "missing-file response");
    require(!missing && missing.error() == ServiceError::NotFound, "missing file");
    tinytracks::platform::FileResources resources(root);
    require(resources.read("settings.json").value() == "second", "asset read");
    require(resources.read("../settings.json").error() == ServiceError::InvalidKey,
            "asset traversal");
}

/** @brief Compteurs partagés par les faux objets graphiques. */
struct Counters {
    /** @brief Chargements réussis. */
    int loads{};
    /** @brief Destructions. */
    int destructions{};
    /** @brief Invalidations de contexte. */
    int abandoned{};
};

/** @brief Ressource fictive pour vérifier la propriété et le cycle de vie. */
class FakeResource final : public tinytracks::rendering::IResource {
public:
    /**
     * @brief Associe les compteurs externes du test.
     * @param counters Compteurs dont la durée de vie dépasse celle de la ressource.
     * @return Aucun (constructeur).
     */
    explicit FakeResource(Counters &counters) : counters_(counters) {
    }
    /**
     * @brief Enregistre la destruction de l'objet.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~FakeResource() override {
        ++counters_.destructions;
    }
    /**
     * @brief Enregistre la perte de contexte sans opération GPU.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void abandonContext() noexcept override {
        ++counters_.abandoned;
    }

private:
    /** @brief Compteurs non propriétaires. */
    Counters &counters_;
};

/** @brief Chargeur fictif capable de simuler une erreur de chargement. */
class FakeLoader final : public tinytracks::rendering::IResourceLoader {
public:
    /** @brief Compteurs de toutes les ressources créées. */
    Counters counters;
    /** @brief Force un échec au prochain chargement. */
    bool fail{};
    /**
     * @brief Crée un objet fictif ou signale l'échec demandé.
     * @param path Chemin de la ressource, ignoré dans cette recette.
     * @return Ressource unique ou erreur simulée.
     */
    std::expected<std::unique_ptr<tinytracks::rendering::IResource>,
                  tinytracks::rendering::ResourceError>
    load(std::string_view path) override {
        static_cast<void>(path);
        if (fail) {
            return std::unexpected(tinytracks::rendering::ResourceError::LoadFailed);
        }
        ++counters.loads;
        return std::make_unique<FakeResource>(counters);
    }
};

/**
 * @brief Vérifie le cache, les conflits, la reprise partielle et la libération.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCache() {
    using tinytracks::rendering::ResourceError;
    FakeLoader loader;
    {
        tinytracks::rendering::ResourceCache cache(loader);
        require(cache.acquire("rail", "rail.glb").has_value(), "resource acquisition");
        require(cache.acquire("rail", "rail.glb").has_value() && loader.counters.loads == 1,
                "cache hit");
        require(cache.acquire("rail", "other.glb").error() == ResourceError::Conflict,
                "descriptor conflict");
        cache.loseContext();
        require(!cache.get("rail") && loader.counters.abandoned == 1 &&
                    loader.counters.destructions == 1,
                "context invalidation");
        require(cache.acquire("rail", "rail.glb").error() == ResourceError::ContextUnavailable,
                "no load on lost context");
        loader.fail = true;
        require(!cache.restoreContext() && !cache.get("rail"), "failed restoration");
        loader.fail = false;
        require(cache.restoreContext().has_value() && cache.get("rail"), "restore retry");
        cache.release("rail");
        require(!cache.get("rail") && loader.counters.destructions == 2, "release");
        require(cache.acquire("tree", "tree.glb").has_value(), "second resource");
    }
    require(loader.counters.loads == 3 && loader.counters.destructions == 3, "RAII destruction");
}

} // namespace

/**
 * @brief Exécute la recette des modules sans GPU ni bibliothèque tierce.
 * @param argc Nombre d'arguments.
 * @param argv Arguments, dont un répertoire de test dédié et neuf.
 * @return Zéro si toutes les vérifications passent.
 */
int main(int argc, char **argv) {
    if (argc != 2 || std::filesystem::exists(argv[1])) {
        std::cerr << "Usage: phase1_headless <new-test-directory>\n";
        return 2;
    }
    const std::filesystem::path root(argv[1]);
    try {
        checkClock();
        checkInput();
        checkCamera();
        checkServices(root);
        checkCache();
        std::filesystem::remove_all(root);
        std::cout << "Clock, input, camera, storage, resource cache: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        std::error_code cleanup;
        std::filesystem::remove_all(root, cleanup);
        return 1;
    }
}
