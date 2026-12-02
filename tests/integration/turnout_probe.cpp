/**
 * @file turnout_probe.cpp
 * @brief Recette native du mouvement des quatre maillages d'un aiguillage.
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <raylib.h>
#include <raymath.h>
#include <vector>

namespace {
/** @brief Positions et normales des deux poses d'un maillage mobile. */
struct MovingMesh {
    /** @brief Indice du maillage dans le modèle de recette. */
    int index;
    /** @brief Positions initiales. */
    std::vector<float> from;
    /** @brief Normales initiales. */
    std::vector<float> normals;
};

/**
 * @brief Met à jour les sommets et normales des seuls maillages mobiles.
 * @param model Modèle possédé par la recette.
 * @param target Modèle de la seconde pose, non propriétaire.
 * @param moving Données immuables de la première pose.
 * @param fraction Position normalisée entre les deux poses.
 * @return Aucun (void).
 */
void apply(Model &model, const Model &target, const std::vector<MovingMesh> &moving,
           float fraction) {
    for (const auto &entry : moving) {
        auto &mesh = model.meshes[entry.index];
        const auto &end = target.meshes[entry.index];
        for (int i = 0; i < mesh.vertexCount * 3; ++i) {
            mesh.vertices[i] = std::lerp(entry.from[i], end.vertices[i], fraction);
        }
        for (int i = 0; i < mesh.vertexCount * 3; i += 3) {
            const Vector3 normal =
                Vector3Normalize({std::lerp(entry.normals[i], end.normals[i], fraction),
                                  std::lerp(entry.normals[i + 1], end.normals[i + 1], fraction),
                                  std::lerp(entry.normals[i + 2], end.normals[i + 2], fraction)});
            mesh.normals[i] = normal.x;
            mesh.normals[i + 1] = normal.y;
            mesh.normals[i + 2] = normal.z;
        }
        UpdateMeshBuffer(mesh, 0, mesh.vertices, mesh.vertexCount * 3 * sizeof(float), 0);
        UpdateMeshBuffer(mesh, 2, mesh.normals, mesh.vertexCount * 3 * sizeof(float), 0);
    }
}

/**
 * @brief Dessine et capture le mécanisme dans un cadrage fixe.
 * @param model Modèle non propriétaire à dessiner.
 * @param output Chemin de la capture, éventuellement vide en mode interactif.
 * @return Empreinte des pixels ou zéro si la capture échoue.
 */
std::uint64_t draw(const Model &model, const std::filesystem::path &output) {
    const Camera3D camera{
        {.02F, 10, -1.13F}, {.02F, 0, -1.13F}, {0, 0, -1}, 2.68F, CAMERA_ORTHOGRAPHIC};
    BeginDrawing();
    ClearBackground({235, 236, 230, 255});
    BeginMode3D(camera);
    DrawModel(model, {}, 1, WHITE);
    EndMode3D();
    if (output.empty()) {
        DrawText("SPACE: switch direction", 20, 20, 20, DARKGRAY);
    }
    EndDrawing();
    if (output.empty()) {
        return 0;
    }
    const Image image = LoadImageFromScreen();
    if (!IsImageValid(image)) {
        return 0;
    }
    std::uint64_t hash = 14695981039346656037ULL;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const auto c = GetImageColor(image, x, y);
            for (const auto byte : {c.r, c.g, c.b, c.a}) {
                hash = (hash ^ byte) * 1099511628211ULL;
            }
        }
    }
    const bool saved = ExportImage(image, output.string().c_str());
    UnloadImage(image);
    return saved ? hash : 0;
}
} // namespace

/**
 * @brief Exécute la recette des poses et des transitions GPU, ou une démonstration interactive.
 * @param argc Nombre d'arguments.
 * @param argv Poses GLB directe et déviée, puis dossier de captures ou --interactive.
 * @return Zéro si les vérifications réussissent.
 */
int main(int argc, char **argv) {
    if (argc != 4) {
        return 2;
    }
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(1200, 900, "TinyTracks - aiguillage R40");
    Model a = LoadModel(argv[1]);
    Model b = LoadModel(argv[2]);
    bool ok = IsModelValid(a) && IsModelValid(b) && a.meshCount == b.meshCount;
    std::vector<MovingMesh> moving;
    for (int i = 0; ok && i < a.meshCount; ++i) {
        const auto &m = a.meshes[i];
        const auto &n = b.meshes[i];
        ok = m.vertexCount == n.vertexCount && m.triangleCount == n.triangleCount && m.vertices &&
             n.vertices && m.normals && n.normals;
        if (!ok) {
            break;
        }
        if (m.indices && n.indices) {
            ok = std::memcmp(m.indices, n.indices, m.triangleCount * 3 * sizeof(unsigned short)) ==
                 0;
        } else {
            ok = !m.indices && !n.indices;
        }
        if (std::memcmp(m.vertices, n.vertices, m.vertexCount * 3 * sizeof(float)) != 0) {
            moving.push_back({i,
                              {m.vertices, m.vertices + m.vertexCount * 3},
                              {m.normals, m.normals + m.vertexCount * 3}});
        }
    }
    ok = ok && moving.size() == 4;
    if (ok && std::strcmp(argv[3], "--interactive") == 0) {
        SetTargetFPS(60);
        float phase = 1;
        bool diverging = false;
        while (!WindowShouldClose()) {
            if (IsKeyPressed(KEY_SPACE) && phase >= 1) {
                diverging = !diverging;
                phase = 0;
            }
            phase = std::min(1.0F, phase + GetFrameTime() / 0.25F);
            const float p = phase * phase * (3 - 2 * phase);
            apply(a, b, moving, diverging ? p : 1 - p);
            draw(a, {});
        }
    } else if (ok) {
        const std::filesystem::path out(argv[3]);
        std::filesystem::create_directories(out);
        const std::vector<float> weights{0, .15625F, .5F, .84375F, 1, .84375F, .5F, .15625F, 0};
        std::vector<std::uint64_t> hashes;
        for (std::size_t i = 0; i < weights.size(); ++i) {
            apply(a, b, moving, weights[i]);
            hashes.push_back(draw(a, out / ("frame-" + std::to_string(i) + ".png")));
        }
        ok = std::all_of(hashes.begin(), hashes.end(), [](auto hash) { return hash != 0; });
        for (std::size_t i = 1; i < 5; ++i) {
            ok = ok && hashes[i] != hashes[i - 1] && hashes[i] == hashes[8 - i];
        }
        ok = ok && hashes.front() == hashes.back();
        std::cout << "Moving meshes=" << moving.size()
                  << "; GPU transitions: " << (ok ? "PASS" : "FAIL") << '\n';
    }
    UnloadModel(b);
    UnloadModel(a);
    CloseWindow();
    return ok ? 0 : 1;
}
