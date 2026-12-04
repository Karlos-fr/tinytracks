/**
 * @file circuit_file.cpp
 * @brief Écrit, lit strictement, capture et restaure le fichier de circuit versionné (P7.A).
 */
#include "persistence/circuit_file.hpp"

#include "core/flat_board.hpp"
#include "railway/bridges.hpp"
#include "railway/rail_network.hpp"
#include "world/trees.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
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
/** @brief Clé JSON « seed » : graine de variété d'un arbre (N4.2), entier sur 32 bits. */
constexpr std::string_view kSeedField{"seed"};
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
/** @brief Clé JSON « camera_views » : points de vue mémorisés, facultatifs (N8.5). */
constexpr std::string_view kViewsField{"camera_views"};
/** @brief Clé JSON « slot » d'un point de vue : emplacement de 1 à 4. */
constexpr std::string_view kSlotField{"slot"};
/** @brief Clé JSON « size » d'un point de vue : hauteur de projection. */
constexpr std::string_view kSizeField{"size"};
/** @brief Clé JSON « garlands » : effets des guirlandes, facultatifs. */
constexpr std::string_view kGarlandsField{"garlands"};
/** @brief Clé JSON « decor » : référence à un décor du fichier. */
constexpr std::string_view kDecorField{"decor"};
/** @brief Clé JSON « mode » : effet de guirlande. */
constexpr std::string_view kModeField{"mode"};
/** @brief Clé JSON « fleet » : flotte entière, facultative (N3.7). */
constexpr std::string_view kFleetField{"fleet"};
/** @brief Clé JSON « trains » : convois de la flotte. */
constexpr std::string_view kTrainsField{"trains"};
/** @brief Clé JSON « vehicles » : véhicules d'un convoi, de l'avant vers l'arrière. */
constexpr std::string_view kVehiclesField{"vehicles"};
/** @brief Clé JSON « kind » : type d'un véhicule. */
constexpr std::string_view kKindField{"kind"};
/** @brief Clé JSON « reversed » : véhicule tourné vers l'arrière du convoi. */
constexpr std::string_view kReversedField{"reversed"};
/** @brief Clé JSON « active » : locomotive du train actif. */
constexpr std::string_view kActiveField{"active"};
/** @brief Clé JSON « wrecks » : véhicules déraillés. */
constexpr std::string_view kWrecksField{"wrecks"};
/** @brief Clé JSON « tender » : tender d'une vapeur déraillée. */
constexpr std::string_view kTenderField{"tender"};
/** @brief Clé JSON « x » : abscisse monde, en unités. */
constexpr std::string_view kWorldXField{"x"};
/** @brief Clé JSON « y » : hauteur monde, en unités. */
constexpr std::string_view kWorldYField{"y"};
/** @brief Clé JSON « z » : ordonnée monde au sol, en unités. */
constexpr std::string_view kWorldZField{"z"};
/** @brief Clé JSON « yaw » : cap, en radians. */
constexpr std::string_view kYawField{"yaw"};
/** @brief Clé JSON « pitch » : tangage, en radians. */
constexpr std::string_view kPitchField{"pitch"};
/** @brief Clé JSON « bank » : dévers, en radians. */
constexpr std::string_view kBankField{"bank"};
/** @brief Plus grand indice de route accepté, bien au-delà des pièces du catalogue. */
constexpr std::size_t kMaxRouteIndex{64};
/** @brief Hauteur maximale d'un véhicule déraillé dans un fichier, en unités. */
constexpr double kMaxWreckHeight{40.0};
/** @brief Plus grand angle accepté d'un véhicule déraillé, en radians (deux tours). */
constexpr double kMaxWreckAngle{4.0 * std::numbers::pi};

/** @brief Noms stables des types de véhicules dans le fichier, dans l'ordre de VehicleKind. */
constexpr std::array<std::pair<tinytracks::simulation::VehicleKind, std::string_view>, 6>
    kVehicleNames{{{tinytracks::simulation::VehicleKind::Diesel, "diesel"},
                   {tinytracks::simulation::VehicleKind::Steam, "steam"},
                   {tinytracks::simulation::VehicleKind::ContainerWagon, "container_wagon"},
                   {tinytracks::simulation::VehicleKind::TankWagon, "tank_wagon"},
                   {tinytracks::simulation::VehicleKind::CoalWagon, "coal_wagon"},
                   {tinytracks::simulation::VehicleKind::Coach, "coach"}}};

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
    constexpr std::array<std::string_view, 1> kOptional{kSeedField};
    if (auto checked = checkFields(node, kRailsField, kRequired, kOptional); !checked) {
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
    // Graine d'un arbre (N4.2) : facultative, nulle si absente (fichiers antérieurs).
    if (node.contains(kSeedField)) {
        const auto seed =
            readInteger(node[kSeedField], kSeedField, 0, std::numeric_limits<std::uint32_t>::max());
        if (!seed) {
            return std::unexpected(seed.error());
        }
        rail.seed = static_cast<std::uint32_t>(*seed);
    }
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

/**
 * @brief Donne le nom d'un type de véhicule dans le fichier.
 * @param kind Type du véhicule.
 * @return Nom stable en snake_case.
 */
std::string_view vehicleName(tinytracks::simulation::VehicleKind kind) noexcept {
    const auto found =
        std::ranges::find(kVehicleNames, kind,
                          &std::pair<tinytracks::simulation::VehicleKind, std::string_view>::first);
    return found != kVehicleNames.end() ? found->second : std::string_view{};
}

/**
 * @brief Lit le type d'un véhicule.
 * @param node Valeur JSON.
 * @return Type, ou refus WrongType ou OutOfRange pour un nom inconnu.
 */
std::expected<tinytracks::simulation::VehicleKind, CircuitError>
readVehicleKind(const nlohmann::json &node) {
    if (!node.is_string()) {
        return fail(CircuitErrorCode::WrongType, kKindField);
    }
    const auto &text = node.get_ref<const std::string &>();
    const auto found = std::ranges::find(
        kVehicleNames, std::string_view{text},
        &std::pair<tinytracks::simulation::VehicleKind, std::string_view>::second);
    if (found == kVehicleNames.end()) {
        return fail(CircuitErrorCode::OutOfRange, kKindField);
    }
    return found->first;
}

/**
 * @brief Lit un nombre fini dans un intervalle.
 * @param node Valeur JSON.
 * @param field Nom de la propriété, pour le diagnostic.
 * @param minimum Borne basse incluse.
 * @param maximum Borne haute incluse.
 * @return Nombre, ou refus WrongType ou OutOfRange (non fini ou hors bornes).
 */
std::expected<double, CircuitError> readNumber(const nlohmann::json &node, std::string_view field,
                                               double minimum, double maximum) {
    if (!node.is_number()) {
        return fail(CircuitErrorCode::WrongType, field);
    }
    const double value = node.get<double>();
    if (!std::isfinite(value) || value < minimum || value > maximum) {
        return fail(CircuitErrorCode::OutOfRange, field);
    }
    return value;
}

/**
 * @brief Lit la position d'un convoi sur la voie : rail, route, sens, distance et routes
 *        couvertes.
 * @param node Objet JSON du convoi, dont les propriétés ont été vérifiées.
 * @param convoy Convoi complété.
 * @return Succès, ou refus typé.
 */
std::expected<void, CircuitError> readTrackPlace(const nlohmann::json &node,
                                                 tinytracks::persistence::SavedConvoy &convoy) {
    const auto rail = readId(node[kRailField], kRailField);
    if (!rail) {
        return std::unexpected(rail.error());
    }
    convoy.rail = *rail;
    const auto route =
        readInteger(node[kRouteField], kRouteField, 0, static_cast<std::int64_t>(kMaxRouteIndex));
    if (!route) {
        return std::unexpected(route.error());
    }
    convoy.route = static_cast<std::size_t>(*route);
    const auto &direction = node[kDirectionField];
    if (!direction.is_string()) {
        return fail(CircuitErrorCode::WrongType, kDirectionField);
    }
    if (direction == "forward") {
        convoy.direction = tinytracks::railway::TravelDirection::Forward;
    } else if (direction == "reverse") {
        convoy.direction = tinytracks::railway::TravelDirection::Reverse;
    } else {
        return fail(CircuitErrorCode::OutOfRange, kDirectionField);
    }
    const auto distance = readNumber(node[kDistanceField], kDistanceField, 0.0, 1e6);
    if (!distance) {
        return std::unexpected(distance.error());
    }
    convoy.distance = *distance;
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
        if (!heldRail) {
            return std::unexpected(heldRail.error());
        }
        const auto heldRoute = readInteger(entry[kRouteField], kRouteField, 0,
                                           static_cast<std::int64_t>(kMaxRouteIndex));
        if (!heldRoute) {
            return std::unexpected(heldRoute.error());
        }
        convoy.held.push_back({*heldRail, static_cast<std::size_t>(*heldRoute)});
    }
    return {};
}

/**
 * @brief Lit un convoi de la flotte.
 * @param node Objet JSON du convoi.
 * @return Convoi du fichier, ou refus typé.
 */
std::expected<tinytracks::persistence::SavedConvoy, CircuitError>
readConvoy(const nlohmann::json &node) {
    constexpr std::array<std::string_view, 6> kRequired{
        kRailField, kRouteField, kDirectionField, kDistanceField, kHeldField, kVehiclesField};
    if (auto checked = checkFields(node, kTrainsField, kRequired, {}); !checked) {
        return std::unexpected(checked.error());
    }
    tinytracks::persistence::SavedConvoy convoy;
    if (auto placed = readTrackPlace(node, convoy); !placed) {
        return std::unexpected(placed.error());
    }
    const auto &vehicles = node[kVehiclesField];
    if (!vehicles.is_array()) {
        return fail(CircuitErrorCode::WrongType, kVehiclesField);
    }
    if (vehicles.empty() || vehicles.size() > tinytracks::simulation::kMaxRollingStock) {
        return fail(CircuitErrorCode::OutOfRange, kVehiclesField);
    }
    constexpr std::array<std::string_view, 3> kVehicleFields{kIdField, kKindField, kReversedField};
    for (const auto &entry : vehicles) {
        if (auto checked = checkFields(entry, kVehiclesField, kVehicleFields, {}); !checked) {
            return std::unexpected(checked.error());
        }
        const auto id = readId(entry[kIdField], kIdField);
        if (!id) {
            return std::unexpected(id.error());
        }
        const auto kind = readVehicleKind(entry[kKindField]);
        if (!kind) {
            return std::unexpected(kind.error());
        }
        if (!entry[kReversedField].is_boolean()) {
            return fail(CircuitErrorCode::WrongType, kReversedField);
        }
        convoy.vehicles.push_back({*id, *kind, entry[kReversedField].get<bool>()});
    }
    return convoy;
}

/**
 * @brief Lit un véhicule déraillé de la flotte.
 * @param node Objet JSON du véhicule.
 * @return Véhicule déraillé du fichier, ou refus typé.
 */
std::expected<tinytracks::persistence::SavedWreck, CircuitError>
readWreck(const nlohmann::json &node) {
    constexpr std::array<std::string_view, 9> kRequired{kIdField,     kKindField,   kTenderField,
                                                        kWorldXField, kWorldYField, kWorldZField,
                                                        kYawField,    kPitchField,  kBankField};
    if (auto checked = checkFields(node, kWrecksField, kRequired, {}); !checked) {
        return std::unexpected(checked.error());
    }
    tinytracks::persistence::SavedWreck wreck;
    const auto id = readId(node[kIdField], kIdField);
    if (!id) {
        return std::unexpected(id.error());
    }
    wreck.id = *id;
    const auto kind = readVehicleKind(node[kKindField]);
    if (!kind) {
        return std::unexpected(kind.error());
    }
    wreck.kind = *kind;
    if (!node[kTenderField].is_boolean()) {
        return fail(CircuitErrorCode::WrongType, kTenderField);
    }
    wreck.tender = node[kTenderField].get<bool>();
    if (wreck.tender && wreck.kind != tinytracks::simulation::VehicleKind::Steam) {
        return fail(CircuitErrorCode::OutOfRange, kTenderField);
    }
    // Sur le plateau, au-dessus du sol, angles bornés.
    constexpr double kHalf = tinytracks::core::FlatBoard::kHalfExtent;
    const auto x = readNumber(node[kWorldXField], kWorldXField, -kHalf, kHalf);
    const auto y = readNumber(node[kWorldYField], kWorldYField,
                              tinytracks::simulation::kWreckFloor - 1.0, kMaxWreckHeight);
    const auto z = readNumber(node[kWorldZField], kWorldZField, -kHalf, kHalf);
    const auto yaw = readNumber(node[kYawField], kYawField, -kMaxWreckAngle, kMaxWreckAngle);
    const auto pitch = readNumber(node[kPitchField], kPitchField, -kMaxWreckAngle, kMaxWreckAngle);
    const auto bank = readNumber(node[kBankField], kBankField, -kMaxWreckAngle, kMaxWreckAngle);
    for (const auto *value : {&x, &y, &z, &yaw, &pitch, &bank}) {
        if (!*value) {
            return std::unexpected(value->error());
        }
    }
    wreck.position = {*x, *y, *z};
    wreck.orientation = {*yaw, *pitch, *bank};
    return wreck;
}

/**
 * @brief Lit la flotte facultative (N3.7) et vérifie ses identifiants et sa taille.
 * @param node Objet JSON de la flotte.
 * @param rails Identifiants des rails du fichier.
 * @return Flotte du fichier, ou refus typé.
 */
std::expected<tinytracks::persistence::SavedFleet, CircuitError>
readFleet(const nlohmann::json &node, const std::set<std::uint64_t> &rails) {
    constexpr std::array<std::string_view, 2> kRequired{kTrainsField, kWrecksField};
    constexpr std::array<std::string_view, 1> kOptional{kActiveField};
    if (auto checked = checkFields(node, kFleetField, kRequired, kOptional); !checked) {
        return std::unexpected(checked.error());
    }
    const auto &trains = node[kTrainsField];
    const auto &wrecks = node[kWrecksField];
    if (!trains.is_array()) {
        return fail(CircuitErrorCode::WrongType, kTrainsField);
    }
    if (!wrecks.is_array()) {
        return fail(CircuitErrorCode::WrongType, kWrecksField);
    }
    // Bornes avant toute lecture : une vapeur déraillée compte deux corps.
    constexpr std::size_t kLimit = tinytracks::simulation::kMaxRollingStock;
    if (trains.size() > kLimit || wrecks.size() > 2 * kLimit) {
        return fail(CircuitErrorCode::OutOfRange, kFleetField);
    }
    tinytracks::persistence::SavedFleet fleet;
    std::set<std::uint64_t> ids;
    std::size_t count = 0;
    for (const auto &entry : trains) {
        auto convoy = readConvoy(entry);
        if (!convoy) {
            return std::unexpected(convoy.error());
        }
        if (!rails.contains(convoy->rail) ||
            std::ranges::any_of(convoy->held, [&rails](const auto &route) {
                return !rails.contains(route.rail);
            })) {
            return fail(CircuitErrorCode::MissingReference, kTrainsField);
        }
        for (const auto &vehicle : convoy->vehicles) {
            if (!ids.insert(vehicle.id).second) {
                return fail(CircuitErrorCode::DuplicateId, kVehiclesField);
            }
        }
        count += convoy->vehicles.size();
        if (count > kLimit) {
            return fail(CircuitErrorCode::OutOfRange, kFleetField);
        }
        fleet.trains.push_back(std::move(*convoy));
    }
    // Véhicules déraillés : un identifiant par véhicule, partagé seulement par une vapeur et
    // son tender.
    std::set<std::pair<std::uint64_t, bool>> bodies;
    for (const auto &entry : wrecks) {
        auto wreck = readWreck(entry);
        if (!wreck) {
            return std::unexpected(wreck.error());
        }
        if (!bodies.insert({wreck->id, wreck->tender}).second) {
            return fail(CircuitErrorCode::DuplicateId, kWrecksField);
        }
        const bool partner = bodies.contains({wreck->id, !wreck->tender});
        if (partner) {
            // Une vapeur et son tender : même type, compté une seule fois.
            const auto other = std::ranges::find(fleet.wrecks, wreck->id,
                                                 &tinytracks::persistence::SavedWreck::id);
            if (other == fleet.wrecks.end() || other->kind != wreck->kind) {
                return fail(CircuitErrorCode::DuplicateId, kWrecksField);
            }
        } else {
            if (!ids.insert(wreck->id).second) {
                return fail(CircuitErrorCode::DuplicateId, kWrecksField);
            }
            ++count;
        }
        if (count > kLimit) {
            return fail(CircuitErrorCode::OutOfRange, kFleetField);
        }
        fleet.wrecks.push_back(*wreck);
    }
    if (const auto active = node.find(kActiveField); active != node.end()) {
        const auto id = readId(*active, kActiveField);
        if (!id) {
            return std::unexpected(id.error());
        }
        const bool driven = std::ranges::any_of(fleet.trains, [&id](const auto &convoy) {
            return std::ranges::any_of(convoy.vehicles, [&id](const auto &vehicle) {
                return vehicle.id == *id && tinytracks::simulation::isLocomotive(vehicle.kind);
            });
        });
        if (!driven) {
            return fail(CircuitErrorCode::MissingReference, kActiveField);
        }
        fleet.active = *id;
    }
    return fleet;
}

/**
 * @brief Lit les points de vue mémorisés (N8.5) : au plus kMaxCameraViews, emplacements uniques
 *        de 1 à kMaxCameraViews, cible sur le plateau, angles et zoom dans les bornes de la
 *        caméra.
 * @param node Valeur JSON de camera_views.
 * @return Points de vue triés par emplacement, ou refus typé.
 */
std::expected<std::vector<tinytracks::persistence::SavedView>, CircuitError>
readViews(const nlohmann::json &node) {
    using tinytracks::persistence::kMaxCameraViews;
    if (!node.is_array()) {
        return fail(CircuitErrorCode::WrongType, kViewsField);
    }
    if (node.size() > kMaxCameraViews) {
        return fail(CircuitErrorCode::OutOfRange, kViewsField);
    }
    constexpr double kHalf = tinytracks::core::FlatBoard::kHalfExtent;
    constexpr std::array<std::string_view, 6> kViewFields{kSlotField, kWorldXField, kWorldZField,
                                                          kYawField,  kPitchField,  kSizeField};
    std::vector<tinytracks::persistence::SavedView> views;
    for (const auto &item : node) {
        if (auto checked = checkFields(item, kViewsField, kViewFields, {}); !checked) {
            return std::unexpected(checked.error());
        }
        if (!item[kSlotField].is_number_integer()) {
            return fail(CircuitErrorCode::WrongType, kSlotField);
        }
        const auto slot = item[kSlotField].get<std::int64_t>();
        if (slot < 1 || slot > static_cast<std::int64_t>(kMaxCameraViews)) {
            return fail(CircuitErrorCode::OutOfRange, kSlotField);
        }
        if (std::ranges::any_of(views, [slot](const auto &view) { return view.slot == slot; })) {
            return fail(CircuitErrorCode::DuplicateId, kSlotField);
        }
        const auto x = readNumber(item[kWorldXField], kWorldXField, -kHalf, kHalf);
        const auto z = readNumber(item[kWorldZField], kWorldZField, -kHalf, kHalf);
        const auto yaw =
            readNumber(item[kYawField], kYawField, -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        const auto pitch =
            readNumber(item[kPitchField], kPitchField, tinytracks::persistence::kMinViewPitch,
                       tinytracks::persistence::kMaxViewPitch);
        const auto size =
            readNumber(item[kSizeField], kSizeField, tinytracks::persistence::kMinViewSize,
                       tinytracks::persistence::kMaxViewSize);
        for (const auto *value : {&x, &z, &yaw, &pitch, &size}) {
            if (!*value) {
                return std::unexpected(value->error());
            }
        }
        views.push_back({static_cast<int>(slot), *x, *z, *yaw, *pitch, *size});
    }
    std::ranges::sort(views, {}, &tinytracks::persistence::SavedView::slot);
    return views;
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
        if (rail.seed != 0) {
            entry[std::string(kSeedField)] = rail.seed;
        }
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
    if (file.fleet) {
        const auto &fleet = *file.fleet;
        nlohmann::ordered_json entry;
        nlohmann::ordered_json trains = nlohmann::ordered_json::array();
        for (const auto &convoy : fleet.trains) {
            nlohmann::ordered_json item;
            item[std::string(kRailField)] = idText(convoy.rail);
            item[std::string(kRouteField)] = convoy.route;
            item[std::string(kDirectionField)] =
                convoy.direction == railway::TravelDirection::Forward ? "forward" : "reverse";
            item[std::string(kDistanceField)] = convoy.distance;
            nlohmann::ordered_json held = nlohmann::ordered_json::array();
            for (const auto &route : convoy.held) {
                nlohmann::ordered_json part;
                part[std::string(kRailField)] = idText(route.rail);
                part[std::string(kRouteField)] = route.route;
                held.push_back(std::move(part));
            }
            item[std::string(kHeldField)] = std::move(held);
            nlohmann::ordered_json vehicles = nlohmann::ordered_json::array();
            for (const auto &vehicle : convoy.vehicles) {
                nlohmann::ordered_json part;
                part[std::string(kIdField)] = idText(vehicle.id);
                part[std::string(kKindField)] = std::string(vehicleName(vehicle.kind));
                part[std::string(kReversedField)] = vehicle.reversed;
                vehicles.push_back(std::move(part));
            }
            item[std::string(kVehiclesField)] = std::move(vehicles);
            trains.push_back(std::move(item));
        }
        entry[std::string(kTrainsField)] = std::move(trains);
        if (fleet.active) {
            entry[std::string(kActiveField)] = idText(*fleet.active);
        }
        nlohmann::ordered_json wrecks = nlohmann::ordered_json::array();
        for (const auto &wreck : fleet.wrecks) {
            nlohmann::ordered_json item;
            item[std::string(kIdField)] = idText(wreck.id);
            item[std::string(kKindField)] = std::string(vehicleName(wreck.kind));
            item[std::string(kTenderField)] = wreck.tender;
            item[std::string(kWorldXField)] = wreck.position.x;
            item[std::string(kWorldYField)] = wreck.position.y;
            item[std::string(kWorldZField)] = wreck.position.z;
            item[std::string(kYawField)] = wreck.orientation.yaw;
            item[std::string(kPitchField)] = wreck.orientation.pitch;
            item[std::string(kBankField)] = wreck.orientation.bank;
            wrecks.push_back(std::move(item));
        }
        entry[std::string(kWrecksField)] = std::move(wrecks);
        document[std::string(kFleetField)] = std::move(entry);
    }
    if (!file.views.empty()) {
        nlohmann::ordered_json views = nlohmann::ordered_json::array();
        for (const auto &view : file.views) {
            nlohmann::ordered_json entry;
            entry[std::string(kSlotField)] = view.slot;
            entry[std::string(kWorldXField)] = view.x;
            entry[std::string(kWorldZField)] = view.z;
            entry[std::string(kYawField)] = view.yaw;
            entry[std::string(kPitchField)] = view.pitch;
            entry[std::string(kSizeField)] = view.size;
            views.push_back(std::move(entry));
        }
        document[std::string(kViewsField)] = std::move(views);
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
    constexpr std::array<std::string_view, 4> kOptional{kTrainField, kGarlandsField, kFleetField,
                                                        kViewsField};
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
    if (const auto fleet = document.find(kFleetField); fleet != document.end()) {
        // La flotte (N3.7) remplace le train d'un fichier antérieur : les deux ensemble sont
        // ambigus.
        if (file.train) {
            return fail(CircuitErrorCode::DuplicateId, kFleetField);
        }
        auto saved = readFleet(*fleet, ids);
        if (!saved) {
            return std::unexpected(saved.error());
        }
        file.fleet = std::move(*saved);
    }
    if (const auto views = document.find(kViewsField); views != document.end()) {
        auto saved = readViews(*views);
        if (!saved) {
            return std::unexpected(saved.error());
        }
        file.views = std::move(*saved);
    }
    return file;
}

/**
 * @brief Reconstruit la flotte d'un fichier (N3.7) : convois assemblés à l'arrêt sur leurs
 *        routes, sans chevauchement, véhicules déraillés et train actif.
 * @param saved Flotte lue.
 * @param ids Identifiants des rails du fichier vers les nouveaux identifiants.
 * @param catalog Catalogue des pièces.
 * @param rails Rails reposés.
 * @param network Graphe des raccords des rails reposés.
 * @param board Positions des aiguillages du fichier.
 * @return Flotte prête à l'emploi, ou refus InvalidTrain.
 */
std::expected<simulation::Fleet, CircuitError>
restoreFleet(const SavedFleet &saved, const std::map<std::uint64_t, core::InstanceId> &ids,
             const railway::RailCatalog &catalog, const railway::PlacedRailList &rails,
             const railway::RailNetwork &network, const railway::TurnoutBoard &board) {
    simulation::Fleet fleet;
    std::vector<std::pair<std::size_t, simulation::TrackSpan>> spans;
    for (const auto &convoy : saved.trains) {
        const simulation::TrackCursor cursor{ids.at(convoy.rail), convoy.route, convoy.direction,
                                             convoy.distance};
        std::vector<simulation::OccupiedRoute> held;
        for (const auto &route : convoy.held) {
            held.push_back({ids.at(route.rail), route.route});
        }
        std::vector<simulation::Vehicle> vehicles;
        for (const auto &vehicle : convoy.vehicles) {
            simulation::Vehicle restored;
            restored.id = core::InstanceId{vehicle.id};
            restored.kind = vehicle.kind;
            restored.reversed = vehicle.reversed;
            vehicles.push_back(restored);
        }
        auto train = simulation::Train::assemble(cursor, std::move(vehicles), catalog, rails,
                                                 network, &board, std::move(held));
        if (!train) {
            return fail(CircuitErrorCode::InvalidTrain, kTrainsField);
        }
        // Deux convois ne se chevauchent jamais sur une même route.
        const auto footprint = train->footprint(catalog, rails, network, &board);
        for (const auto &span : footprint) {
            const bool clash = std::ranges::any_of(spans, [&span](const auto &other) {
                return other.second.rail == span.rail && other.second.route == span.route &&
                       other.second.from < span.to && span.from < other.second.to;
            });
            if (clash) {
                return fail(CircuitErrorCode::InvalidTrain, kTrainsField);
            }
        }
        for (const auto &span : footprint) {
            spans.emplace_back(fleet.trains.size(), span);
        }
        fleet.trains.push_back(std::move(*train));
    }
    if (saved.active) {
        fleet.active = core::InstanceId{*saved.active};
    }
    for (const auto &wreck : saved.wrecks) {
        fleet.wrecks.push_back(simulation::placeWreck(core::InstanceId{wreck.id}, wreck.kind,
                                                      wreck.tender, wreck.position,
                                                      wreck.orientation));
    }
    return fleet;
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
                              rail.pose.heading, rail.pose.altitude, rail.bridged, rail.seed});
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
 * @brief Capture l'état du jeu à enregistrer avec toute la flotte (N3.7).
 * @param rails Rails posés.
 * @param turnouts Positions commandées des aiguillages.
 * @param fleet Flotte en jeu ; vide, le fichier n'a pas de champ fleet.
 * @param garlands Effets des guirlandes par décor.
 * @return Contenu du fichier ; les identifiants du fichier sont ceux des instances.
 */
CircuitFile
captureCircuit(const railway::PlacedRailList &rails, const railway::TurnoutBoard &turnouts,
               const simulation::Fleet &fleet,
               std::span<const std::pair<core::InstanceId, world::GarlandMode>> garlands) {
    CircuitFile file = captureCircuit(rails, turnouts, nullptr, garlands);
    if (fleet.trains.empty() && fleet.wrecks.empty()) {
        return file;
    }
    SavedFleet saved;
    for (const auto &train : fleet.trains) {
        // Convoi à l'arrêt : seuls sa position, ses routes et ses véhicules sont gardés.
        const auto &cursor = train.cursor();
        SavedConvoy convoy{cursor.rail.value, cursor.route, cursor.direction,
                           cursor.distance,   {},           {}};
        for (const auto &route : train.heldRoutes()) {
            convoy.held.push_back({route.rail.value, route.route});
        }
        for (const auto &vehicle : train.vehicles()) {
            convoy.vehicles.push_back({vehicle.id.value, vehicle.kind, vehicle.reversed});
        }
        saved.trains.push_back(std::move(convoy));
    }
    if (fleet.active.valid() &&
        std::ranges::any_of(saved.trains, [&fleet](const SavedConvoy &convoy) {
            return std::ranges::any_of(convoy.vehicles, [&fleet](const SavedVehicle &vehicle) {
                return vehicle.id == fleet.active.value;
            });
        })) {
        saved.active = fleet.active.value;
    }
    for (const auto &wreck : fleet.wrecks) {
        saved.wrecks.push_back(
            {wreck.id.value, wreck.kind, wreck.tender, wreck.position, wreck.orientation});
    }
    file.fleet = std::move(saved);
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
        // Une graine n'a de sens que pour un arbre (N4.2).
        if (saved.seed != 0 && !world::treeSpeciesOf(saved.type)) {
            return fail(CircuitErrorCode::NotATree, idText(saved.id));
        }
        const railway::RailPose pose{saved.x, saved.z, saved.altitude, saved.heading};
        const auto added = restored.rails.add(core::TypeId{saved.type}, pose, saved.seed);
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
        // La position enregistrée doit être l'une de celles de la pièce (diverging_right est
        // réservée à l'aiguillage triple).
        if (!railway::isTurnout(*piece) ||
            std::ranges::find(piece->states, railway::turnoutStateName(turnout.position)) ==
                piece->states.end()) {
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
    restored.views = file.views;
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
    if (file.fleet) {
        auto fleet = restoreFleet(*file.fleet, ids, catalog, restored.rails, *network, board);
        if (!fleet) {
            return std::unexpected(fleet.error());
        }
        restored.fleet = std::move(*fleet);
    }
    return restored;
}

} // namespace tinytracks::persistence
