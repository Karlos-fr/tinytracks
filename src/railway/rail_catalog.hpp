/**
 * @file rail_catalog.hpp
 * @brief Lecture contrôlée des définitions ferroviaires partagées avec le générateur 3D.
 */
#pragma once

#include "railway/rail_pose.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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

/** @brief Nature d'un tronçon de route : droite ou arc de cercle. */
enum class RouteSegmentKind : std::uint8_t {
    /** @brief Tronçon rectiligne. */
    Line,
    /** @brief Arc de cercle, tangent aux tronçons voisins. */
    Arc,
};

/** @brief Tronçon élémentaire d'une route, décrit dans le repère local de la pièce. */
struct RouteSegment {
    /** @brief Nature du tronçon. */
    RouteSegmentKind kind{RouteSegmentKind::Line};
    /** @brief Longueur parcourue le long de l'axe, en unités de monde. */
    double length{};
    /** @brief Rayon de l'arc en unités de monde, zéro pour une droite. */
    double radius{};
    /** @brief Sens de l'arc : +1 vers la droite (+X pour un départ vers -Z), -1 vers la gauche. */
    int turn{};
};

/** @brief Position et direction de déplacement en un point d'une route. */
struct RouteFrame {
    /** @brief Position horizontale de l'axe de voie. */
    RailPoint point;
    /** @brief Direction de déplacement en radians, horaire depuis -Z (cap 1 = pi/16). */
    double angle{};
};

/**
 * @brief Distance latérale entre l'axe de la voie directe et le boîtier de manœuvre, côté
 *        opposé à la déviation (boîte switch_case de art/prototypes/p203/animate_turnout.py).
 */
inline constexpr double kTurnoutLeverSide = 0.49;
/** @brief Recul du boîtier de manœuvre au-delà de la pointe des lames, le long de la voie. */
inline constexpr double kTurnoutLeverSetback = 0.06;

/**
 * @brief Forme du profil vertical d'une route entre l'altitude de son départ et celle de son
 *        arrivée ; une transition adoucie pourra s'ajouter sans changer l'interface.
 */
enum class VerticalProfile : std::uint8_t {
    /** @brief Altitude proportionnelle à la distance horizontale parcourue (pente constante). */
    Linear,
};

/** @brief Tolérance de fermeture des routes sur leurs ports, en unités de monde. */
inline constexpr double kRouteEndTolerance = 1e-8;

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
    /** @brief Position locale du port de départ. */
    RailPoint start;
    /** @brief Cap de déplacement au départ : cap sortant du port from, plus un demi-tour. */
    unsigned startHeading{};
    /** @brief Altitude locale du port de départ, en plaques relatives à l'entrée de la pièce. */
    Plates startAltitude{};
    /**
     * @brief Dénivelé de from vers to, en plaques (champ catalogue rise_plates, zéro par défaut) ;
     *        égal à l'écart d'altitude des deux ports.
     */
    Plates risePlates{};
    /** @brief Forme du profil vertical entre le départ et l'arrivée. */
    VerticalProfile profile{VerticalProfile::Linear};
    /** @brief Tronçons successifs, de from vers to, dont la somme finit sur le port to. */
    std::vector<RouteSegment> segments;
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
    /**
     * @brief Centre local du boîtier de manœuvre d'un aiguillage, au sol ; origine pour une
     *        pièce fixe. Dérivé de geometry.hand et geometry.toe comme dans animate_turnout.py.
     *        Pour un décor lumineux, centre du boîtier de guirlande (lights.switch).
     */
    RailPoint lever;
    /**
     * @brief Ampoules d'un décor lumineux (famille decor) : positions locales (X, Y, Z) en
     *        unités, Y vers le haut depuis le sol, dans l'ordre de la guirlande ; vide sinon.
     */
    std::vector<std::array<double, 3>> bulbs;
};

/** @brief Nombre maximal d'ampoules d'un décor lumineux. */
inline constexpr std::size_t kMaxDecorBulbs{128};
/** @brief Hauteur maximale d'un décor, en unités. */
inline constexpr double kMaxDecorHeight{8.0};

/**
 * @brief Indique si une pièce du catalogue est un décor : sans port ni route, posée et éditée
 *        comme un rail mais jamais parcourue par un train.
 * @param piece Définition validée.
 * @return Vrai pour la famille decor.
 */
[[nodiscard]] inline bool isDecor(const CatalogPiece &piece) noexcept {
    return piece.family == "decor";
}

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
 * @brief Lit un champ facultatif d'altitude relative en plaques (zéro s'il est absent).
 * @param object Objet JSON d'un port ou d'une route.
 * @param key Nom du champ, altitude_plates ou rise_plates.
 * @return Valeur entière dans [-kMaxPieceRisePlates, kMaxPieceRisePlates], ou absence si le champ
 *         n'est pas un entier JSON (réel, booléen, texte) ou sort de cet intervalle.
 */
[[nodiscard]] inline std::optional<Plates> readPlates(const nlohmann::json &object,
                                                      std::string_view key) {
    const auto found = object.find(key);
    if (found == object.end()) {
        return Plates{0};
    }
    if (!found->is_number_integer()) {
        return std::nullopt;
    }
    // Un entier non signé est lu comme tel : sa conversion en int64 pourrait déborder.
    if (found->is_number_unsigned()) {
        const auto value = found->get<std::uint64_t>();
        return value <= static_cast<std::uint64_t>(kMaxPieceRisePlates)
                   ? std::optional<Plates>{static_cast<Plates>(value)}
                   : std::nullopt;
    }
    const auto value = found->get<std::int64_t>();
    return validRelativeAltitude(value) ? std::optional<Plates>{static_cast<Plates>(value)}
                                        : std::nullopt;
}

/**
 * @brief Vérifie un croisement à 90° : deux voies droites de même longueur coupées en leur milieu.
 * @param piece Pièce dont les ports et routes ont déjà été lus.
 * @param geometry Objet JSON « geometry » de la pièce, contenant sa longueur.
 * @return Aucun (void).
 * @throws std::invalid_argument Si la longueur, les ports ou les routes sont incohérents.
 */
inline void validateCrossing(const CatalogPiece &piece, const nlohmann::json &geometry) {
    const double length = geometry.at("length").get<double>();
    if (!std::isfinite(length) || length <= 0 || length > kLocalLimit) {
        throw std::invalid_argument("Invalid crossing length");
    }
    /** @brief Port attendu, dans l'ordre stable du catalogue. */
    struct ExpectedPort {
        /** @brief Identifiant attendu. */
        std::string_view id;
        /** @brief Abscisse locale attendue. */
        double x;
        /** @brief Ordonnée locale attendue. */
        double z;
        /** @brief Tangente sortante attendue en pas de 11,25 degrés. */
        unsigned heading;
    };
    const std::array<ExpectedPort, 4> expected{{{"entry", 0.0, 0.0, 16},
                                                {"exit", 0.0, -length, 0},
                                                {"west", -length / 2, -length / 2, 24},
                                                {"east", length / 2, -length / 2, 8}}};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &port = piece.ports[index];
        if (port.id != expected[index].id || port.geometry.heading != expected[index].heading ||
            std::hypot(port.geometry.point.x - expected[index].x,
                       port.geometry.point.z - expected[index].z) > 1e-8) {
            throw std::invalid_argument("Catalog port differs from crossing geometry");
        }
    }
    const auto &main = piece.routes[0];
    const auto &cross = piece.routes[1];
    if (main.from != "entry" || main.to != "exit" || cross.from != "west" || cross.to != "east") {
        throw std::invalid_argument("Invalid crossing routes");
    }
}

/**
 * @brief Fait avancer un repère de route sur un tronçon, sans contrôle de domaine.
 * @param frame Position et direction au début du tronçon.
 * @param segment Tronçon parcouru, avec rayon non nul pour un arc.
 * @param distance Longueur parcourue sur le tronçon, entre zéro et sa longueur.
 * @return Position et direction après la distance parcourue.
 */
[[nodiscard]] inline RouteFrame advanceFrame(RouteFrame frame, const RouteSegment &segment,
                                             double distance) noexcept {
    if (segment.kind == RouteSegmentKind::Line) {
        return {{frame.point.x + distance * std::sin(frame.angle),
                 frame.point.z - distance * std::cos(frame.angle)},
                frame.angle};
    }
    // Le centre est du côté du virage ; la position se déduit de l'angle final autour de lui.
    const double turn = segment.turn;
    const double next = frame.angle + turn * distance / segment.radius;
    const double centerX = frame.point.x + turn * segment.radius * std::cos(frame.angle);
    const double centerZ = frame.point.z + turn * segment.radius * std::sin(frame.angle);
    return {{centerX - turn * segment.radius * std::cos(next),
             centerZ - turn * segment.radius * std::sin(next)},
            next};
}

/**
 * @brief Recherche un port d'une pièce par son identifiant.
 * @param piece Pièce dont les ports ont été lus.
 * @param id Identifiant local du port.
 * @return Pointeur non propriétaire vers le port, ou nullptr s'il n'existe pas.
 */
[[nodiscard]] inline const CatalogPort *findCatalogPort(const CatalogPiece &piece,
                                                        std::string_view id) {
    for (const auto &port : piece.ports) {
        if (port.id == id) {
            return &port;
        }
    }
    return nullptr;
}

/**
 * @brief Remplit les tronçons de chaque route depuis « geometry » et vérifie leur arrivée.
 * @param piece Pièce dont les ports et routes ont déjà été lus et validés.
 * @param geometry Objet JSON « geometry » de la pièce.
 * @return Aucun (void).
 * @throws std::invalid_argument Si une route ne se referme pas sur son port d'arrivée.
 */
inline void completeRoutes(CatalogPiece &piece, const nlohmann::json &geometry) {
    const auto fail = [](const char *reason) -> void { throw std::invalid_argument(reason); };
    const double step = std::numbers::pi / 16.0;
    for (auto &route : piece.routes) {
        const auto *from = findCatalogPort(piece, route.from);
        const auto *to = findCatalogPort(piece, route.to);
        if (from == nullptr || to == nullptr) {
            throw std::invalid_argument("Route port missing");
        }
        route.start = from->geometry.point;
        route.startHeading = (from->geometry.heading + kHeadingCount / 2) % kHeadingCount;
        route.startAltitude = from->geometry.altitude;
        if (std::int64_t(to->geometry.altitude) - from->geometry.altitude != route.risePlates) {
            fail("Route rise differs from its port altitudes");
        }
        route.segments.clear();
        const auto line = [](double length) {
            return RouteSegment{RouteSegmentKind::Line, length, 0.0, 0};
        };
        const auto arc = [&](double turn) {
            const double radius = geometry.at("radius").get<double>();
            const auto steps = geometry.at("angle_steps").get<unsigned>();
            return RouteSegment{RouteSegmentKind::Arc, radius * steps * step, radius,
                                static_cast<int>(turn)};
        };
        if (piece.family == "straight" || piece.family == "crossing") {
            route.segments.push_back(line(geometry.at("length").get<double>()));
        } else if (route.from != "entry") {
            fail("Route must start at the entry port");
        } else if (piece.family == "curve") {
            route.segments.push_back(arc(1.0));
        } else if (route.state == "straight") {
            route.segments.push_back(line(geometry.at("main_length").get<double>()));
        } else {
            const double turn = geometry.at("hand").get<std::string>() == "right" ? 1.0 : -1.0;
            const double lead = geometry.at("lead").get<double>();
            const double tail = geometry.at("tail").get<double>();
            if (lead > 0) {
                route.segments.push_back(line(lead));
            }
            route.segments.push_back(arc(turn));
            if (tail > 0) {
                route.segments.push_back(line(tail));
            }
        }
        RouteFrame frame{route.start, route.startHeading * step};
        double horizontal = 0.0;
        for (const auto &segment : route.segments) {
            if (!std::isfinite(segment.length) || segment.length <= 0 ||
                segment.length > kLocalLimit) {
                fail("Invalid route segment");
            }
            frame = advanceFrame(frame, segment, segment.length);
            horizontal += segment.length;
        }
        // La pente se mesure sur la longueur horizontale, celle que parcourt le train.
        if (std::abs(plateHeight(route.risePlates)) > kMaxRouteGrade * horizontal + 1e-12) {
            fail("Route grade too steep");
        }
        const double target = to->geometry.heading * step;
        if (std::hypot(frame.point.x - to->geometry.point.x, frame.point.z - to->geometry.point.z) >
                kRouteEndTolerance ||
            std::hypot(std::sin(frame.angle) - std::sin(target),
                       std::cos(frame.angle) - std::cos(target)) > kRouteEndTolerance) {
            fail("Route end differs from its destination port");
        }
    }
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
        const bool turnout = piece.family == "turnout";
        const bool crossing = piece.family == "crossing";
        const bool decor = piece.family == "decor";
        if (piece.id.empty() || piece.nameKey != piece.id ||
            (piece.family != "straight" && piece.family != "curve" && !turnout && !crossing &&
             !decor) ||
            piece.id.starts_with("decor.") != decor ||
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
        const auto readFootprint = [&]() {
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
        };
        if (decor) {
            // Décor : ni port ni route ni état ; une hauteur, des ampoules et un boîtier.
            if (!source.at("ports").empty() || !source.at("routes").empty() ||
                !source.at("mobile_nodes").empty() || source.contains("states") ||
                source.contains("initial_state")) {
                fail("Decor with ports, routes or states");
            }
            readFootprint();
            const double height = source.at("geometry").at("height").get<double>();
            const auto &lights = source.at("lights");
            const auto &rawBulbs = lights.at("bulbs");
            const auto &rawSwitch = lights.at("switch");
            if (!std::isfinite(height) || height <= 0.0 || height > kMaxDecorHeight ||
                !rawBulbs.is_array() || rawBulbs.empty() || rawBulbs.size() > kMaxDecorBulbs ||
                !rawSwitch.is_array() || rawSwitch.size() != 2) {
                fail("Invalid decor geometry or lights");
            }
            for (const auto &raw : rawBulbs) {
                if (!raw.is_array() || raw.size() != 3) {
                    fail("Invalid bulb");
                }
                const std::array<double, 3> bulb{raw.at(0).get<double>(), raw.at(1).get<double>(),
                                                 raw.at(2).get<double>()};
                if (!bounded({bulb[0], bulb[2]}, kLocalLimit) || !std::isfinite(bulb[1]) ||
                    bulb[1] < 0.0 || bulb[1] > height) {
                    fail("Invalid bulb");
                }
                piece.bulbs.push_back(bulb);
            }
            piece.lever = {rawSwitch.at(0).get<double>(), rawSwitch.at(1).get<double>()};
            if (!bounded(piece.lever, kLocalLimit)) {
                fail("Invalid decor switch");
            }
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        if (source.contains("lights")) {
            fail("Lights are reserved to decors");
        }
        const auto &rawPorts = source.at("ports");
        const std::size_t portCount = turnout ? 3U : (crossing ? 4U : 2U);
        if (!rawPorts.is_array() || rawPorts.size() != portCount) {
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
            const auto altitude = readPlates(raw, "altitude_plates");
            if (!bounded(point, kLocalLimit) || heading >= kHeadingCount || id.empty() ||
                !altitude) {
                fail("Invalid port");
            }
            for (const auto &previous : piece.ports) {
                if (previous.id == id) {
                    fail("Duplicate port id");
                }
            }
            piece.ports.push_back({id, {point, *altitude, heading, gauge}});
        }
        if (piece.ports.front().id != "entry" || piece.ports.front().geometry.point.x != 0 ||
            piece.ports.front().geometry.point.z != 0 ||
            piece.ports.front().geometry.heading != 16 ||
            piece.ports.front().geometry.altitude != 0) {
            fail("Invalid entry port");
        }
        // Aiguillages et croisements restent à plat : leurs routes partagent ou croisent la même
        // voie, qui ne peut pas porter deux profils différents.
        if ((turnout || crossing) && std::ranges::any_of(piece.ports, [](const CatalogPort &port) {
                return port.geometry.altitude != 0;
            })) {
            fail("Sloped turnout or crossing");
        }
        readFootprint();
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
        if (!rawRoutes.is_array() || rawRoutes.size() != (turnout || crossing ? 2U : 1U)) {
            fail("Invalid route count");
        }
        for (const auto &raw : rawRoutes) {
            CatalogRoute route{raw.at("id").get<std::string>(), raw.at("from").get<std::string>(),
                               raw.at("to").get<std::string>(), raw.at("state").get<std::string>()};
            const auto rise = readPlates(raw, "rise_plates");
            if (!rise) {
                fail("Invalid route rise");
            }
            route.risePlates = *rise;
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
                // Les deux routes permanentes d'un croisement partagent l'état always.
                if (previous.id == route.id || (!crossing && previous.state == route.state)) {
                    fail("Duplicate route");
                }
            }
            piece.routes.push_back(std::move(route));
        }
        // Les ports doivent suivre la trajectoire analytique du catalogue.
        const auto &geometry = source.at("geometry");
        if (crossing) {
            validateCrossing(piece, geometry);
            completeRoutes(piece, geometry);
            catalog.pieces.push_back(std::move(piece));
            continue;
        }
        const auto &output = piece.ports.back().geometry;
        double expectedX = 0;
        double expectedZ = 0;
        unsigned expectedHeading = 0;
        // +1 pour une déviation vers +X (aiguillage droit), -1 pour un aiguillage gauche.
        double handSign = 1.0;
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
            if (turnout) {
                const auto hand = geometry.at("hand").get<std::string>();
                if (hand != "left" && hand != "right") {
                    fail("Invalid turnout hand");
                }
                handSign = hand == "right" ? 1.0 : -1.0;
                if (hand == "left") {
                    expectedHeading = kHeadingCount - steps;
                }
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
                const double toe = geometry.at("toe").get<double>();
                if (!std::isfinite(toe) || toe <= 0 || toe >= length) {
                    fail("Invalid turnout toe");
                }
                // Le boîtier est du côté opposé à la déviation, juste après la pointe des lames.
                piece.lever = {-handSign * kTurnoutLeverSide, -(toe + kTurnoutLeverSetback)};
            } else if (piece.ports.back().id != "exit") {
                fail("Invalid curve exit");
            }
        }
        if (output.heading != expectedHeading ||
            std::hypot(output.point.x - handSign * expectedX, output.point.z - expectedZ) > 1e-8) {
            fail("Catalog port differs from analytical geometry");
        }
        completeRoutes(piece, geometry);
        catalog.pieces.push_back(std::move(piece));
    }
    if (catalog.pieces.empty()) {
        fail("Empty catalog");
    }
    return catalog;
}

} // namespace tinytracks::railway
