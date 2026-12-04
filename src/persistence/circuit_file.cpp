/**
 * @file circuit_file.cpp
 * @brief Écrit, lit strictement, capture et restaure le fichier de circuit versionné (P7.A).
 */
#include "persistence/circuit_file.hpp"

#include "railway/bridges.hpp"
#include "railway/rail_network.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <set>
#include <span>
#include <system_error>

namespace {

/** @brief Clé JSON « format_version » : version entière du format (kCircuitFormatVersion). */
constexpr std::string_view kVersionField{"format_version"};
/** @brief Clé JSON « rails » : tableau des rails posés. */
constexpr std::string_view kRailsField{"rails"};
/** @brief Clé JSON « turnouts » : tableau des aiguillages hors voie directe. */
constexpr std::string_view kTurnoutsField{"turnouts"};
/** @brief Clé JSON « train » : train à l'arrêt, facultatif. */
constexpr std::string_view kTrainField{"train"};
/** @brief Clé JSON « id » : identifiant d'instance d'un rail. */
constexpr std::string_view kIdField{"id"};
/** @brief Clé JSON « type » : identifiant catalogue d'un rail. */
constexpr std::string_view kTypeField{"type"};
/** @brief Clé JSON « x_millionths » : abscisse en millionièmes d'unité. */
constexpr std::string_view kXField{"x_millionths"};
/** @brief Clé JSON « z_millionths » : ordonnée au sol en millionièmes d'unité. */
constexpr std::string_view kZField{"z_millionths"};
/** @brief Clé JSON « heading » : cap en 32es de tour, de 0 à 31. */
constexpr std::string_view kHeadingField{"heading"};
/** @brief Clé JSON « altitude_plates » : altitude en plaques. */
constexpr std::string_view kAltitudeField{"altitude_plates"};
/** @brief Clé JSON « bridged » : booléen, rail habillé d'un pont. */
constexpr std::string_view kBridgedField{"bridged"};
/** @brief Clé JSON « rail » : référence à un rail du fichier. */
constexpr std::string_view kRailField{"rail"};
/** @brief Clé JSON « position » : position commandée d'un aiguillage. */
constexpr std::string_view kPositionField{"position"};
/** @brief Clé JSON « route » : indice de route dans la pièce. */
constexpr std::string_view kRouteField{"route"};
/** @brief Clé JSON « direction » : sens de parcours, « forward » ou « reverse ». */
constexpr std::string_view kDirectionField{"direction"};
/** @brief Clé JSON « distance » : distance le long de la route, en unités. */
constexpr std::string_view kDistanceField{"distance"};
/** @brief Clé JSON « wagons » : nombre de wagons. */
constexpr std::string_view kWagonsField{"wagons"};
/** @brief Clé JSON « locomotive » : locomotive de tête du train, facultative (N2.5). */
constexpr std::string_view kLocomotiveField{"locomotive"};
/** @brief Clé JSON « held_routes » : routes couvertes par le train. */
constexpr std::string_view kHeldField{"held_routes"};
/** @brief Clé JSON « garlands » : effets des guirlandes, facultatifs. */
constexpr std::string_view kGarlandsField{"garlands"};
/** @brief Clé JSON « decor » : référence à un décor du fichier. */
constexpr std::string_view kDecorField{"decor"};
/** @brief Clé JSON « mode » : effet de guirlande. */
constexpr std::string_view kModeField{"mode"};
/** @brief Plus grand indice de route accepté, bien au-delà des pièces du catalogue. */
constexpr std::size_t kMaxRouteIndex{64};

using tinytracks::persistence::CircuitError;
using tinytracks::persistence::CircuitErrorCode;

/**
 * @brief Construit un refus typé.
 * @param code Motif du refus.
 * @param field Propriété ou élément en cause.
 * @return Valeur inattendue prête à être retournée.
 */
std::unexpected<CircuitError> fail(CircuitErrorCode code, std::string_view field) {
    return std::unexpected(CircuitError{code, std::string(field)});
}

/**
 * @brief Écrit un identifiant en chaîne décimale, pour éviter toute perte de précision.
 * @param id Identifiant 64 bits.
 * @return Représentation décimale.
 */
std::string idText(std::uint64_t id) {
    return std::to_string(id);
}

/**
 * @brief Lit un identifiant en chaîne décimale non nulle, sans signe ni zéro de tête.
 * @param node Valeur JSON.
 * @param field Nom de la propriété, pour le diagnostic.
 * @return Identifiant, ou refus WrongType ou OutOfRange.
 */
std::expected<std::uint64_t, CircuitError> readId(const nlohmann::json &node,
                                                  std::string_view field) {
    if (!node.is_string()) {
        return fail(CircuitErrorCode::WrongType, field);
    }
    const auto &text = node.get_ref<const std::string &>();
    if (text.empty() || text.size() > 20 || text.front() == '0' ||
        !std::ranges::all_of(text, [](char digit) { return digit >= '0' && digit <= '9'; })) {
        return fail(CircuitErrorCode::OutOfRange, field);
    }
    std::uint64_t value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || value == 0) {
        return fail(CircuitErrorCode::OutOfRange, field);
    }
    return value;
}

/**
 * @brief Lit un entier dans un intervalle.
 * @param node Valeur JSON.
 * @param field Nom de la propriété, pour le diagnostic.
 * @param minimum Borne basse incluse.
 * @param maximum Borne haute incluse.
 * @return Entier, ou refus WrongType ou OutOfRange.
 */
std::expected<std::int64_t, CircuitError> readInteger(const nlohmann::json &node,
                                                      std::string_view field, std::int64_t minimum,
                                                      std::int64_t maximum) {
    if (!node.is_number_integer()) {
        return fail(CircuitErrorCode::WrongType, field);
    }
    std::int64_t value{};
    if (node.is_number_unsigned()) {
        const auto raw = node.get<std::uint64_t>();
        if (raw > static_cast<std::uint64_t>(maximum)) {
            return fail(CircuitErrorCode::OutOfRange, field);
        }
        value = static_cast<std::int64_t>(raw);
    } else {
        value = node.get<std::int64_t>();
    }
    if (value < minimum || value > maximum) {
        return fail(CircuitErrorCode::OutOfRange, field);
    }
    return value;
}

/**
 * @brief Vérifie qu'un objet n'a que des propriétés connues et toutes les obligatoires.
 * @param node Objet JSON.
 * @param owner Nom de l'élément, pour le diagnostic.
 * @param required Propriétés obligatoires.
 * @param optional Propriétés facultatives.
 * @return Succès, ou refus NotObject, UnknownField ou MissingField.
 */
std::expected<void, CircuitError> checkFields(const nlohmann::json &node, std::string_view owner,
                                              std::span<const std::string_view> required,
                                              std::span<const std::string_view> optional) {
    if (!node.is_object()) {
        return fail(CircuitErrorCode::NotObject, owner);
    }
    for (const auto &[name, value] : node.items()) {
        if (std::ranges::find(required, name) == required.end() &&
            std::ranges::find(optional, name) == optional.end()) {
            return fail(CircuitErrorCode::UnknownField, name);
        }
    }
    for (const auto name : required) {
        if (!node.contains(name)) {
            return fail(CircuitErrorCode::MissingField, name);
        }
    }
    return {};
}

/**
 * @brief Lit un rail du tableau rails.
 * @param node Objet JSON du rail.
 * @return Rail du fichier, ou refus typé.
 */
std::expected<tinytracks::persistence::SavedRail, CircuitError>
readRail(const nlohmann::json &node) {
    constexpr std::array<std::string_view, 7> kRequired{
        kIdField, kTypeField, kXField, kZField, kHeadingField, kAltitudeField, kBridgedField};
    if (auto checked = checkFields(node, kRailsField, kRequired, {}); !checked) {
        return std::unexpected(checked.error());
    }
    tinytracks::persistence::SavedRail rail;
    const auto id = readId(node[kIdField], kIdField);
    if (!id) {
        return std::unexpected(id.error());
    }
    rail.id = *id;
    if (!node[kTypeField].is_string()) {
        return fail(CircuitErrorCode::WrongType, kTypeField);
    }
    rail.type = node[kTypeField].get<std::string>();
    if (!tinytracks::core::TypeId{rail.type}.valid()) {
        return fail(CircuitErrorCode::OutOfRange, kTypeField);
    }
    // Bornes larges : le plateau et les poses exactes sont vérifiés à la restauration.
    constexpr std::int64_t kCoordinateLimit{1'000'000'000'000};
    const auto x = readInteger(node[kXField], kXField, -kCoordinateLimit, kCoordinateLimit);
    const auto z = readInteger(node[kZField], kZField, -kCoordinateLimit, kCoordinateLimit);
    const auto heading =
        readInteger(node[kHeadingField], kHeadingField, 0, tinytracks::railway::kHeadingCount - 1);
    const auto altitude =
        readInteger(node[kAltitudeField], kAltitudeField, tinytracks::railway::kMinAltitudePlates,
                    tinytracks::railway::kMaxAltitudePlates);
    for (const auto *value : {&x, &z, &heading, &altitude}) {
        if (!*value) {
            return std::unexpected(value->error());
        }
    }
    if (!node[kBridgedField].is_boolean()) {
        return fail(CircuitErrorCode::WrongType, kBridgedField);
    }
    rail.x = *x;
    rail.z = *z;
    rail.heading = static_cast<unsigned>(*heading);
    rail.altitude = static_cast<tinytracks::railway::Plates>(*altitude);
    rail.bridged = node[kBridgedField].get<bool>();
    return rail;
}

/**
 * @brief Lit le train facultatif.
 * @param node Objet JSON du train.
 * @return Train du fichier, ou refus typé.
 */
std::expected<tinytracks::persistence::SavedTrain, CircuitError>
readTrain(const nlohmann::json &node) {
    constexpr std::array<std::string_view, 6> kRequired{
        kRailField, kRouteField, kDirectionField, kDistanceField, kWagonsField, kHeldField};
    constexpr std::array<std::string_view, 1> kOptionalTrain{kLocomotiveField};
    if (auto checked = checkFields(node, kTrainField, kRequired, kOptionalTrain); !checked) {
        return std::unexpected(checked.error());
    }
    tinytracks::persistence::SavedTrain train;
    const auto rail = readId(node[kRailField], kRailField);
    if (!rail) {
        return std::unexpected(rail.error());
    }
    train.rail = *rail;
    const auto route =
        readInteger(node[kRouteField], kRouteField, 0, static_cast<std::int64_t>(kMaxRouteIndex));
    if (!route) {
        return std::unexpected(route.error());
    }
    train.route = static_cast<std::size_t>(*route);
    const auto &direction = node[kDirectionField];
    if (!direction.is_string()) {
        return fail(CircuitErrorCode::WrongType, kDirectionField);
    }
    if (direction == "forward") {
        train.direction = tinytracks::railway::TravelDirection::Forward;
    } else if (direction == "reverse") {
        train.direction = tinytracks::railway::TravelDirection::Reverse;
    } else {
        return fail(CircuitErrorCode::OutOfRange, kDirectionField);
    }
    const auto &distance = node[kDistanceField];
    if (!distance.is_number()) {
        return fail(CircuitErrorCode::WrongType, kDistanceField);
    }
    train.distance = distance.get<double>();
    if (!std::isfinite(train.distance) || train.distance < 0.0) {
        return fail(CircuitErrorCode::OutOfRange, kDistanceField);
    }
    const auto wagons = readInteger(node[kWagonsField], kWagonsField, 0,
                                    static_cast<std::int64_t>(tinytracks::simulation::kMaxWagons));
    if (!wagons) {
        return std::unexpected(wagons.error());
    }
    train.wagons = static_cast<std::size_t>(*wagons);
    // Locomotive (N2.5) : absente dans les fichiers antérieurs, qui restent lisibles (diesel).
    if (const auto locomotive = node.find(kLocomotiveField); locomotive != node.end()) {
        if (!locomotive->is_string()) {
            return fail(CircuitErrorCode::WrongType, kLocomotiveField);
        }
        if (*locomotive == "diesel") {
            train.locomotive = tinytracks::simulation::LocomotiveKind::Diesel;
        } else if (*locomotive == "steam") {
            train.locomotive = tinytracks::simulation::LocomotiveKind::Steam;
        } else {
            return fail(CircuitErrorCode::OutOfRange, kLocomotiveField);
        }
    }
    const auto &held = node[kHeldField];
    if (!held.is_array()) {
        return fail(CircuitErrorCode::WrongType, kHeldField);
    }
    if (held.size() > tinytracks::railway::PlacedRailList::kCapacity) {
        return fail(CircuitErrorCode::OutOfRange, kHeldField);
    }
    constexpr std::array<std::string_view, 2> kRouteFields{kRailField, kRouteField};
    for (const auto &entry : held) {
        if (auto checked = checkFields(entry, kHeldField, kRouteFields, {}); !checked) {
            return std::unexpected(checked.error());
        }
        const auto heldRail = readId(entry[kRailField], kRailField);
        const auto heldRoute = readInteger(entry[kRouteField], kRouteField, 0,
                                           static_cast<std::int64_t>(kMaxRouteIndex));
        if (!heldRail) {
            return std::unexpected(heldRail.error());
        }
        if (!heldRoute) {
            return std::unexpected(heldRoute.error());
        }
        train.held.push_back({*heldRail, static_cast<std::size_t>(*heldRoute)});
    }
    return train;
}

} // namespace

/** @brief Persistance versionnée des circuits : document JSON et stockage, sans moteur. */
namespace tinytracks::persistence {

/**
 * @brief Écrit un fichier de circuit au format versionné.
 * @param file Contenu à écrire.
 * @return Document JSON UTF-8 sans BOM, indenté de quatre espaces, terminé par un saut de ligne.
 */
std::string serializeCircuit(const CircuitFile &file) {
    nlohmann::ordered_json document;
    document[std::string(kVersionField)] = kCircuitFormatVersion;
    nlohmann::ordered_json rails = nlohmann::ordered_json::array();
    for (const auto &rail : file.rails) {
        nlohmann::ordered_json entry;
        entry[std::string(kIdField)] = idText(rail.id);
        entry[std::string(kTypeField)] = rail.type;
        entry[std::string(kXField)] = rail.x;
        entry[std::string(kZField)] = rail.z;
        entry[std::string(kHeadingField)] = rail.heading;
        entry[std::string(kAltitudeField)] = rail.altitude;
        entry[std::string(kBridgedField)] = rail.bridged;
        rails.push_back(std::move(entry));
    }
    document[std::string(kRailsField)] = std::move(rails);
    nlohmann::ordered_json turnouts = nlohmann::ordered_json::array();
    for (const auto &turnout : file.turnouts) {
        nlohmann::ordered_json entry;
        entry[std::string(kRailField)] = idText(turnout.rail);
        entry[std::string(kPositionField)] =
            std::string(railway::turnoutStateName(turnout.position));
        turnouts.push_back(std::move(entry));
    }
    document[std::string(kTurnoutsField)] = std::move(turnouts);
    if (file.train) {
        const auto &train = *file.train;
        nlohmann::ordered_json entry;
        entry[std::string(kRailField)] = idText(train.rail);
        entry[std::string(kRouteField)] = train.route;
        entry[std::string(kDirectionField)] =
            train.direction == railway::TravelDirection::Forward ? "forward" : "reverse";
        entry[std::string(kDistanceField)] = train.distance;
        entry[std::string(kWagonsField)] = train.wagons;
        nlohmann::ordered_json held = nlohmann::ordered_json::array();
        for (const auto &route : train.held) {
            nlohmann::ordered_json item;
            item[std::string(kRailField)] = idText(route.rail);
            item[std::string(kRouteField)] = route.route;
            held.push_back(std::move(item));
        }
        entry[std::string(kHeldField)] = std::move(held);
        entry[std::string(kLocomotiveField)] =
            train.locomotive == simulation::LocomotiveKind::Steam ? "steam" : "diesel";
        document[std::string(kTrainField)] = std::move(entry);
    }
    if (!file.garlands.empty()) {
        nlohmann::ordered_json garlands = nlohmann::ordered_json::array();
        for (const auto &garland : file.garlands) {
            nlohmann::ordered_json entry;
            entry[std::string(kDecorField)] = idText(garland.decor);
            entry[std::string(kModeField)] = std::string(world::garlandModeName(garland.mode));
            garlands.push_back(std::move(entry));
        }
        document[std::string(kGarlandsField)] = std::move(garlands);
    }
    return document.dump(4) + "\n";
}

/**
 * @brief Lit un fichier de circuit en validation stricte, sans catalogue.
 * @param text Document JSON UTF-8, au plus kMaxCircuitBytes octets.
 * @return Contenu, ou refus typé (syntaxe, version, champs, domaines, identifiants, références).
 */
std::expected<CircuitFile, CircuitError> parseCircuit(std::string_view text) {
    if (text.size() > kMaxCircuitBytes) {
        return fail(CircuitErrorCode::TooLarge, {});
    }
    // Le format impose un UTF-8 sans BOM, que nlohmann::json accepterait silencieusement.
    if (text.starts_with("\xEF\xBB\xBF")) {
        return fail(CircuitErrorCode::Syntax, {});
    }
    // nlohmann::json garde la dernière valeur d'une clé dupliquée : le rappel les détecte.
    std::vector<std::set<std::string, std::less<>>> openObjects;
    bool duplicate = false;
    const nlohmann::json::parser_callback_t detectDuplicates =
        [&openObjects, &duplicate]([[maybe_unused]] int depth, nlohmann::json::parse_event_t event,
                                   nlohmann::json &parsed) {
            if (event == nlohmann::json::parse_event_t::object_start) {
                openObjects.emplace_back();
            } else if (event == nlohmann::json::parse_event_t::object_end && !openObjects.empty()) {
                openObjects.pop_back();
            } else if (event == nlohmann::json::parse_event_t::key && !openObjects.empty() &&
                       parsed.is_string() &&
                       !openObjects.back().insert(parsed.get<std::string>()).second) {
                duplicate = true;
            }
            return true;
        };
    const auto document =
        nlohmann::json::parse(text.begin(), text.end(), detectDuplicates, false, false);
    if (document.is_discarded() || duplicate) {
        return fail(CircuitErrorCode::Syntax, {});
    }
    if (!document.is_object()) {
        return fail(CircuitErrorCode::NotObject, {});
    }
    const auto version = document.find(kVersionField);
    if (version == document.end()) {
        return fail(CircuitErrorCode::UnsupportedVersion, kVersionField);
    }
    if (!version->is_number_integer()) {
        return fail(CircuitErrorCode::WrongType, kVersionField);
    }
    if (*version != kCircuitFormatVersion) {
        return fail(CircuitErrorCode::UnsupportedVersion, kVersionField);
    }
    constexpr std::array<std::string_view, 3> kRequired{kVersionField, kRailsField, kTurnoutsField};
    constexpr std::array<std::string_view, 2> kOptional{kTrainField, kGarlandsField};
    if (auto checked = checkFields(document, "document", kRequired, kOptional); !checked) {
        return std::unexpected(checked.error());
    }
    const auto &rails = document[kRailsField];
    const auto &turnouts = document[kTurnoutsField];
    if (!rails.is_array()) {
        return fail(CircuitErrorCode::WrongType, kRailsField);
    }
    if (!turnouts.is_array()) {
        return fail(CircuitErrorCode::WrongType, kTurnoutsField);
    }
    if (rails.size() > railway::PlacedRailList::kCapacity) {
        return fail(CircuitErrorCode::OutOfRange, kRailsField);
    }
    if (turnouts.size() > rails.size()) {
        return fail(CircuitErrorCode::OutOfRange, kTurnoutsField);
    }
    CircuitFile file;
    std::set<std::uint64_t> ids;
    for (const auto &node : rails) {
        auto rail = readRail(node);
        if (!rail) {
            return std::unexpected(rail.error());
        }
        if (!ids.insert(rail->id).second) {
            return fail(CircuitErrorCode::DuplicateId, kIdField);
        }
        file.rails.push_back(std::move(*rail));
    }
    std::set<std::uint64_t> switched;
    constexpr std::array<std::string_view, 2> kTurnoutFields{kRailField, kPositionField};
    for (const auto &node : turnouts) {
        if (auto checked = checkFields(node, kTurnoutsField, kTurnoutFields, {}); !checked) {
            return std::unexpected(checked.error());
        }
        const auto rail = readId(node[kRailField], kRailField);
        if (!rail) {
            return std::unexpected(rail.error());
        }
        if (!ids.contains(*rail)) {
            return fail(CircuitErrorCode::MissingReference, kRailField);
        }
        if (!switched.insert(*rail).second) {
            return fail(CircuitErrorCode::DuplicateId, kRailField);
        }
        if (!node[kPositionField].is_string()) {
            return fail(CircuitErrorCode::WrongType, kPositionField);
        }
        const auto position =
            railway::parseTurnoutState(node[kPositionField].get_ref<const std::string &>());
        if (!position) {
            return fail(CircuitErrorCode::OutOfRange, kPositionField);
        }
        file.turnouts.push_back({*rail, *position});
    }
    if (const auto train = document.find(kTrainField); train != document.end()) {
        auto saved = readTrain(*train);
        if (!saved) {
            return std::unexpected(saved.error());
        }
        if (!ids.contains(saved->rail) ||
            std::ranges::any_of(saved->held, [&ids](const SavedRoute &route) {
                return !ids.contains(route.rail);
            })) {
            return fail(CircuitErrorCode::MissingReference, kTrainField);
        }
        file.train = std::move(*saved);
    }
    if (const auto garlands = document.find(kGarlandsField); garlands != document.end()) {
        if (!garlands->is_array()) {
            return fail(CircuitErrorCode::WrongType, kGarlandsField);
        }
        if (garlands->size() > rails.size()) {
            return fail(CircuitErrorCode::OutOfRange, kGarlandsField);
        }
        std::set<std::uint64_t> decorated;
        constexpr std::array<std::string_view, 2> kGarlandFields{kDecorField, kModeField};
        for (const auto &node : *garlands) {
            if (auto checked = checkFields(node, kGarlandsField, kGarlandFields, {}); !checked) {
                return std::unexpected(checked.error());
            }
            const auto decor = readId(node[kDecorField], kDecorField);
            if (!decor) {
                return std::unexpected(decor.error());
            }
            if (!ids.contains(*decor)) {
                return fail(CircuitErrorCode::MissingReference, kDecorField);
            }
            if (!decorated.insert(*decor).second) {
                return fail(CircuitErrorCode::DuplicateId, kDecorField);
            }
            if (!node[kModeField].is_string()) {
                return fail(CircuitErrorCode::WrongType, kModeField);
            }
            const auto mode =
                world::parseGarlandMode(node[kModeField].get_ref<const std::string &>());
            if (!mode) {
                return fail(CircuitErrorCode::OutOfRange, kModeField);
            }
            file.garlands.push_back({*decor, *mode});
        }
    }
    return file;
}

/**
 * @brief Indique si un convoi tient dans le format de fichier actuel (un seul train).
 * @param train Convoi à enregistrer.
 * @return Vrai pour une locomotive en tête suivie de wagons porte-conteneurs, tous vers l'avant.
 */
bool fitsCircuitFile(const simulation::Train &train) noexcept {
    const auto vehicles = train.vehicles();
    if (vehicles.empty() || vehicles.size() > 1 + simulation::kMaxWagons ||
        !simulation::isLocomotive(vehicles.front().kind)) {
        return false;
    }
    return std::ranges::all_of(vehicles, [&](const simulation::Vehicle &vehicle) {
        return !vehicle.reversed && (&vehicle == &vehicles.front() ||
                                     vehicle.kind == simulation::VehicleKind::ContainerWagon);
    });
}

/**
 * @brief Capture l'état du jeu à enregistrer : rails, aiguillages hors voie directe, train et
 *        effets des guirlandes.
 * @param rails Rails posés.
 * @param turnouts Positions commandées des aiguillages (une transition compte pour sa cible).
 * @param train Train, ou nullptr ; il est enregistré à l'arrêt s'il tient dans le format.
 * @param garlands Effets des guirlandes par décor ; seuls ceux hors du mode automatique et dont
 *        le décor est posé sont enregistrés.
 * @return Contenu du fichier ; les identifiants du fichier sont ceux des instances.
 */
CircuitFile
captureCircuit(const railway::PlacedRailList &rails, const railway::TurnoutBoard &turnouts,
               const simulation::Train *train,
               std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands) {
    CircuitFile file;
    file.rails.reserve(rails.size());
    for (const auto &rail : rails.rails()) {
        file.rails.push_back({rail.id.value, rail.type.value, rail.pose.x, rail.pose.z,
                              rail.pose.heading, rail.pose.altitude, rail.bridged});
    }
    for (const auto &state : turnouts.states()) {
        if (state.position != railway::TurnoutPosition::Straight &&
            rails.find(state.rail) != nullptr) {
            file.turnouts.push_back({state.rail.value, state.position});
        }
    }
    if (train != nullptr && fitsCircuitFile(*train)) {
        const auto &cursor = train->cursor();
        SavedTrain saved{cursor.rail.value,   cursor.route, cursor.direction,   cursor.distance,
                         train->wagonCount(), {},           train->locomotive()};
        for (const auto &route : train->heldRoutes()) {
            saved.held.push_back({route.rail.value, route.route});
        }
        file.train = std::move(saved);
    }
    for (const auto &[decor, mode] : garlands) {
        if (mode != world::GarlandMode::Auto && rails.find(decor) != nullptr) {
            file.garlands.push_back({decor.value, mode});
        }
    }
    return file;
}

/**
 * @brief Reconstruit un circuit lu, en transaction : rien n'est rendu tant que tout n'est pas
 *        valide (types, poses, ponts, aiguillages, raccords, train).
 * @param file Contenu lu par parseCircuit.
 * @param catalog Catalogue des pièces du jeu.
 * @return Circuit prêt à l'emploi, ou refus typé.
 */
std::expected<RestoredCircuit, CircuitError> restoreCircuit(const CircuitFile &file,
                                                            const railway::RailCatalog &catalog) {
    RestoredCircuit restored;
    // Identifiant du fichier vers nouvel identifiant d'instance.
    std::map<std::uint64_t, core::InstanceId> ids;
    std::vector<core::InstanceId> bridged;
    for (const auto &saved : file.rails) {
        const auto *piece = railway::findCatalogPiece(catalog, saved.type);
        if (piece == nullptr) {
            return fail(CircuitErrorCode::UnknownType, saved.type);
        }
        const railway::RailPose pose{saved.x, saved.z, saved.altitude, saved.heading};
        const auto added = restored.rails.add(core::TypeId{saved.type}, pose);
        if (!added) {
            return fail(CircuitErrorCode::InvalidRail, idText(saved.id));
        }
        ids.emplace(saved.id, *added);
        if (saved.bridged) {
            if (!railway::bridgeEligibility(*piece, pose)) {
                return fail(CircuitErrorCode::InvalidBridge, idText(saved.id));
            }
            bridged.push_back(*added);
        }
    }
    if (!bridged.empty() && !restored.rails.setBridged(bridged, true)) {
        return fail(CircuitErrorCode::InvalidBridge, {});
    }
    railway::TurnoutBoard board;
    for (const auto &turnout : file.turnouts) {
        const auto id = ids.at(turnout.rail);
        const auto *rail = restored.rails.find(id);
        const auto *piece = railway::findCatalogPiece(catalog, rail->type.value);
        if (!railway::isTurnout(*piece)) {
            return fail(CircuitErrorCode::NotATurnout, idText(turnout.rail));
        }
        restored.turnouts.emplace_back(id, turnout.position);
        board.restore(id, turnout.position);
    }
    for (const auto &garland : file.garlands) {
        const auto id = ids.at(garland.decor);
        const auto *rail = restored.rails.find(id);
        const auto *piece = railway::findCatalogPiece(catalog, rail->type.value);
        if (!railway::isDecor(*piece) || piece->bulbs.empty()) {
            return fail(CircuitErrorCode::NotADecor, idText(garland.decor));
        }
        restored.garlands.emplace_back(id, garland.mode);
    }
    const auto network = railway::buildRailNetwork(catalog, restored.rails);
    if (!network) {
        return fail(CircuitErrorCode::InvalidNetwork, {});
    }
    if (file.train) {
        const auto &saved = *file.train;
        const simulation::TrackCursor cursor{ids.at(saved.rail), saved.route, saved.direction,
                                             saved.distance};
        std::vector<simulation::OccupiedRoute> held;
        for (const auto &route : saved.held) {
            held.push_back({ids.at(route.rail), route.route});
        }
        auto train = simulation::Train::restore(cursor, std::move(held), saved.wagons, catalog,
                                                restored.rails, *network, &board, saved.locomotive);
        if (!train) {
            return fail(CircuitErrorCode::InvalidTrain, kTrainField);
        }
        restored.train = std::move(*train);
    }
    return restored;
}

} // namespace tinytracks::persistence
