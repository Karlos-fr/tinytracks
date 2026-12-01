/**
 * @file rail_catalog.hpp
 * @brief Lecture contrôlée des définitions ferroviaires partagées avec le générateur 3D.
 */
#pragma once

#include "railway/rail_pose.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Catalogue de pièces de voie indépendant du moteur graphique. */
namespace tinytracks::railway {

/** @brief Route interne entre deux ports nommés. */
struct CatalogRoute {
    /** @brief Identifiant stable de la route. */
    std::string id;
    /** @brief Identifiant du port de départ. */
    std::string from;
    /** @brief Identifiant du port d'arrivée. */
    std::string to;
    /** @brief État de l'aiguillage requis, ou always. */
    std::string state;
};

/** @brief Port local de pièce et son identifiant. */
struct CatalogPort {
    /** @brief Identifiant stable du port. */
    std::string id;
    /** @brief Géométrie locale du port. */
    RailPort geometry;
};

/** @brief Définition de pièce de voie, sans propriété GPU. */
struct CatalogPiece {
    /** @brief Identifiant stable de la pièce. */
    std::string id;
    /** @brief Famille de pièce. */
    std::string family;
    /** @brief Clé du catalogue de traduction. */
    std::string nameKey;
    /** @brief Chemin relatif du GLB. */
    std::string modelPath;
    /** @brief GLB animé réservé au futur contrôleur de mouvement. */
    std::string animatedModelPath;
    /** @brief GLB statique de la voie déviée. */
    std::string divergingModelPath;
    /** @brief Chemin relatif de la vignette. */
    std::string thumbnailPath;
    /** @brief Ports nommés dans leur ordre stable. */
    std::vector<CatalogPort> ports;
    /** @brief Routes autorisées selon l'état. */
    std::vector<CatalogRoute> routes;
    /** @brief Contour horizontal conservateur de la pièce. */
    std::vector<RailPoint> footprint;
    /** @brief États possibles, vide pour une pièce fixe. */
    std::vector<std::string> states;
    /** @brief État initial, vide pour une pièce fixe. */
    std::string initialState;
    /** @brief Nœuds mobiles du modèle GLB. */
    std::vector<std::string> mobileNodes;
};

/** @brief Ensemble de pièces valides chargées depuis le JSON. */
struct RailCatalog {
    /** @brief Définitions indexables par leur identifiant. */
    std::vector<CatalogPiece> pieces;
    /** @brief Écartement en millièmes d'unité. */
    std::uint32_t gauge{};
    /** @brief Largeur des traverses en unités de monde. */
    double sleeperWidth{};
};

/** @brief Types de ressources autorisées dans le catalogue. */
enum class CatalogAssetKind : std::uint8_t {
    /** @brief Modèle GLB du dossier des modèles. */
    Model,
    /** @brief Aperçu PNG du dossier des miniatures. */
    Thumbnail,
};

/**
 * @brief Vérifie que le chemin d'une ressource reste dans son dossier d'assets.
 * @param path Chemin issu du catalogue.
 * @param kind Type qui détermine le dossier et l'extension attendus.
 * @return Vrai pour un chemin canonique sans traversée.
 */
[[nodiscard]] inline bool validCatalogPath(std::string_view path, CatalogAssetKind kind) {
    const bool model = kind == CatalogAssetKind::Model;
    const std::string_view prefix = model ? "assets/models/" : "assets/thumbnails/";
    const std::string_view extension = model ? ".glb" : ".png";
    if (!path.starts_with(prefix) || !path.ends_with(extension) ||
        path.size() <= prefix.size() + extension.size()) {
        return false;
    }
    const auto name = path.substr(prefix.size(), path.size() - prefix.size() - extension.size());
    for (const char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Décode un catalogue en mémoire en refusant les données dangereuses ou incohérentes.
 * @param text Contenu JSON UTF-8.
 * @return Catalogue valide ; lève std::invalid_argument pour un contrat invalide.
 */
[[nodiscard]] inline RailCatalog parseRailCatalog(std::string_view text) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    const auto document = nlohmann::json::parse(text.begin(), text.end());
    if (!document.is_object() || document.value("schema_version", 0) != 1 ||
        !document.contains("defaults") || !document.at("defaults").is_object() ||
        !document.contains("pieces") || !document.at("pieces").is_array()) {
        fail("Invalid catalog envelope");
    }
    const auto &defaults = document.at("defaults");
    const auto gauge = defaults.at("gauge").get<std::uint32_t>();
    const auto width = defaults.at("sleeper_width").get<double>();
    if (gauge != kRailGauge || !std::isfinite(width) || width <= 0 || width > 2) {
        fail("Invalid catalog gauge or width");
    }
    RailCatalog catalog{{}, gauge, width};
    for (const auto &source : document.at("pieces")) {
        if (!source.is_object() || catalog.pieces.size() >= 512) {
            fail("Invalid piece or catalog too large");
        }
        CatalogPiece piece;
        piece.id = source.at("id").get<std::string>();
        piece.family = source.at("family").get<std::string>();
        piece.nameKey = source.at("name_key").get<std::string>();
        piece.modelPath = source.at("model").get<std::string>();
        piece.thumbnailPath = source.at("thumbnail").get<std::string>();
        if (piece.family == "turnout") {
            piece.animatedModelPath = source.at("animated_model").get<std::string>();
            piece.divergingModelPath = source.at("diverging_model").get<std::string>();
        } else if (source.contains("animated_model") || source.contains("diverging_model")) {
            fail("Unexpected animation assets for fixed rail");
        }
        if (piece.id.empty() || piece.nameKey != piece.id ||
            (piece.family != "straight" && piece.family != "curve" && piece.family != "turnout") ||
            !validCatalogPath(piece.modelPath, CatalogAssetKind::Model) ||
            !validCatalogPath(piece.thumbnailPath, CatalogAssetKind::Thumbnail) ||
            (piece.family == "turnout" &&
             (!validCatalogPath(piece.animatedModelPath, CatalogAssetKind::Model) ||
              !validCatalogPath(piece.divergingModelPath, CatalogAssetKind::Model) ||
              piece.modelPath == piece.animatedModelPath ||
              piece.modelPath == piece.divergingModelPath ||
              piece.animatedModelPath == piece.divergingModelPath))) {
            fail("Invalid piece identity or paths");
        }
        for (const auto &other : catalog.pieces) {
            if (other.id == piece.id) {
                fail("Duplicate piece id");
            }
        }
        const auto &rawPorts = source.at("ports");
        if (!rawPorts.is_array() || rawPorts.size() != (piece.family == "turnout" ? 3U : 2U)) {
            fail("Invalid port count");
        }
        for (const auto &raw : rawPorts) {
            const auto &coords = raw.at("point");
            if (!coords.is_array() || coords.size() != 2) {
                fail("Invalid port coordinates");
            }
            const RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
            const auto heading = raw.at("heading").get<unsigned>();
            const auto id = raw.at("id").get<std::string>();
            if (!bounded(point, kLocalLimit) || heading >= kHeadingCount || id.empty()) {
                fail("Invalid port");
            }
            for (const auto &previous : piece.ports) {
                if (previous.id == id) {
                    fail("Duplicate port id");
                }
            }
            piece.ports.push_back({id, {point, 0, heading, gauge}});
        }
        if (piece.ports.front().id != "entry" || piece.ports.front().geometry.point.x != 0 ||
            piece.ports.front().geometry.point.z != 0 ||
            piece.ports.front().geometry.heading != 16) {
            fail("Invalid entry port");
        }
        const auto &rawFootprint = source.at("footprint");
        if (!rawFootprint.is_array() || rawFootprint.size() < 3 || rawFootprint.size() > 64) {
            fail("Invalid footprint");
        }
        for (const auto &coords : rawFootprint) {
            if (!coords.is_array() || coords.size() != 2) {
                fail("Invalid footprint vertex");
            }
            RailPoint point{coords.at(0).get<double>(), coords.at(1).get<double>()};
            if (!bounded(point, kLocalLimit)) {
                fail("Invalid footprint coordinate");
            }
            piece.footprint.push_back(point);
        }
        if (source.contains("states")) {
            piece.states = source.at("states").get<std::vector<std::string>>();
        }
        piece.initialState = source.value("initial_state", std::string{});
        piece.mobileNodes = source.at("mobile_nodes").get<std::vector<std::string>>();
        if (piece.family == "turnout") {
            if (piece.states != std::vector<std::string>{"straight", "diverging"} ||
                piece.initialState != "straight" || piece.mobileNodes.size() != 4) {
                fail("Invalid turnout states");
            }
        } else if (!piece.states.empty() || !piece.initialState.empty() ||
                   !piece.mobileNodes.empty()) {
            fail("Unexpected states for fixed rail");
        }
        const auto &rawRoutes = source.at("routes");
        if (!rawRoutes.is_array() || rawRoutes.size() != (piece.family == "turnout" ? 2U : 1U)) {
            fail("Invalid route count");
        }
        for (const auto &raw : rawRoutes) {
            CatalogRoute route{raw.at("id").get<std::string>(), raw.at("from").get<std::string>(),
                               raw.at("to").get<std::string>(), raw.at("state").get<std::string>()};
            const auto hasPort = [&](const std::string &id) {
                for (const auto &port : piece.ports) {
                    if (port.id == id) {
                        return true;
                    }
                }
                return false;
            };
            if (route.id.empty() || route.from == route.to || !hasPort(route.from) ||
                !hasPort(route.to) ||
                (piece.family == "turnout"
                     ? (route.state != "straight" && route.state != "diverging")
                     : route.state != "always")) {
                fail("Invalid route");
            }
            for (const auto &previous : piece.routes) {
                if (previous.id == route.id || previous.state == route.state) {
                    fail("Duplicate route");
                }
            }
            piece.routes.push_back(std::move(route));
        }
        // Les ports doivent suivre la trajectoire analytique du catalogue.
        const auto &geometry = source.at("geometry");
        const auto &output = piece.ports.back().geometry;
        double expectedX = 0;
        double expectedZ = 0;
        unsigned expectedHeading = 0;
        if (piece.family == "straight") {
            const double length = geometry.at("length").get<double>();
            if (!std::isfinite(length) || length <= 0 || length > kLocalLimit ||
                piece.ports.back().id != "exit") {
                fail("Invalid straight geometry");
            }
            expectedZ = -length;
        } else {
            const double radius = geometry.at("radius").get<double>();
            const auto steps = geometry.at("angle_steps").get<unsigned>();
            if (!std::isfinite(radius) || radius <= 0 || radius > 64 || steps == 0 || steps > 8) {
                fail("Invalid curved geometry");
            }
            const double angle = steps * std::numbers::pi / 16.0;
            expectedX = radius * (1.0 - std::cos(angle));
            expectedZ = -radius * std::sin(angle);
            expectedHeading = steps;
            if (piece.family == "turnout") {
                const double lead = geometry.at("lead").get<double>();
                const double tail = geometry.at("tail").get<double>();
                const double length = geometry.at("main_length").get<double>();
                if (!std::isfinite(lead) || !std::isfinite(tail) || !std::isfinite(length) ||
                    lead < 0 || tail < 0 || length <= 0 || piece.ports[1].id != "straight" ||
                    piece.ports[1].geometry.heading != 0 ||
                    std::abs(piece.ports[1].geometry.point.x) > 1e-8 ||
                    std::abs(piece.ports[1].geometry.point.z + length) > 1e-8) {
                    fail("Invalid turnout straight route");
                }
                expectedX += tail * std::sin(angle);
                expectedZ -= lead + tail * std::cos(angle);
                if (length + expectedZ < -1e-8 || piece.ports.back().id != "diverging") {
                    fail("Invalid turnout diverging route");
                }
            } else if (piece.ports.back().id != "exit") {
                fail("Invalid curve exit");
            }
        }
        if (output.heading != expectedHeading ||
            std::hypot(output.point.x - expectedX, output.point.z - expectedZ) > 1e-8) {
            fail("Catalog port differs from analytical geometry");
        }
        catalog.pieces.push_back(std::move(piece));
    }
    if (catalog.pieces.empty()) {
        fail("Empty catalog");
    }
    return catalog;
}

} // namespace tinytracks::railway
