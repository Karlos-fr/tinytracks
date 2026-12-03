/**
 * @file bridge_test.cpp
 * @brief Recette sans GPU du pont modulaire P6.F : éligibilité, portées et ports d'about,
 *        panneaux du treillis, piles et supports supprimés, collisions des piles, commande pont
 *        ou viaduc, déplacement, collage, suppression, superposition au-dessus d'un pont et
 *        circuit de recette.
 */
#include "core/geometry.hpp"
#include "editor/editor_controller.hpp"
#include "railway/bridges.hpp"
#include "railway/demo_circuit.hpp"
#include "railway/rail_catalog.hpp"
#include "railway/rail_editor.hpp"
#include "railway/supports.hpp"
#include "require_value.hpp"
#include "ui/toolbar.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace tinytracks;
using testing::requireValue;

/** @brief Type du droit livré. */
const core::TypeId kStraight{"rail.straight"};
/** @brief Type de la courbe R40 livrée. */
const core::TypeId kCurve{"rail.curve_r40"};
/** @brief Type de la rampe livrée. */
const core::TypeId kRamp{"rail.ramp"};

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
 * @brief Lit un fichier texte entier.
 * @param path Chemin du fichier.
 * @return Contenu brut.
 */
std::string readFile(const char *path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "catalog not found");
    return {std::istreambuf_iterator<char>{stream}, {}};
}

/**
 * @brief Construit une pose à partir de coordonnées en unités du monde.
 * @param x Abscisse du pivot, en unités du monde.
 * @param z Ordonnée Z du pivot, en unités du monde.
 * @param altitude Altitude en plaques.
 * @param heading Cap en pas de 11,25 degrés.
 * @return Pose quantifiée.
 */
railway::RailPose pose(double x, double z, railway::Plates altitude, unsigned heading) {
    return requireValue(railway::makeRailPose({x, z}, altitude, heading), "pose");
}

/**
 * @brief Recherche une définition du catalogue.
 * @param catalog Catalogue réel.
 * @param id Identifiant de la pièce.
 * @return Référence à la définition.
 */
const railway::CatalogPiece &piece(const railway::RailCatalog &catalog, std::string_view id) {
    const auto found = std::ranges::find(catalog.pieces, id, &railway::CatalogPiece::id);
    require(found != catalog.pieces.end(), "piece in catalog");
    return *found;
}

/**
 * @brief Enchaîne des pièces par leur entrée, de l'origine vers -Z, à une altitude donnée.
 * @param catalog Catalogue réel.
 * @param types Types à enchaîner, dans l'ordre.
 * @param altitude Altitude des traverses, en plaques.
 * @return Pièces d'identifiants 1 à n, non pontées.
 */
std::vector<railway::PlacedRail> chain(const railway::RailCatalog &catalog,
                                       std::span<const core::TypeId> types,
                                       railway::Plates altitude) {
    std::vector<railway::PlacedRail> result;
    railway::RailPort open{{0.0, 0.0}, altitude, 0, catalog.gauge};
    std::uint64_t id = 0;
    for (const auto &type : types) {
        const auto &definition = piece(catalog, type.value);
        const auto placed =
            requireValue(railway::snapRailPose(definition.ports[0].geometry, open), "chain pose");
        result.push_back({core::InstanceId{++id}, type, placed, false});
        open = requireValue(railway::positionPort(definition.ports[1].geometry, placed), "exit");
    }
    return result;
}

/**
 * @brief Construit une ligne droite de n droits le long de -Z depuis l'origine.
 * @param catalog Catalogue réel.
 * @param count Nombre de droits.
 * @param altitude Altitude des traverses, en plaques.
 * @return Pièces d'identifiants 1 à n (droit k de Z = -2k à Z = -2k - 2).
 */
std::vector<railway::PlacedRail> line(const railway::RailCatalog &catalog, std::size_t count,
                                      railway::Plates altitude) {
    const std::vector<core::TypeId> types(count, kStraight);
    return chain(catalog, types, altitude);
}

/**
 * @brief Pose le drapeau « pont » sur certaines pièces d'une liste.
 * @param rails Pièces à modifier sur place.
 * @param indices Index des pièces à ponter.
 * @return Aucun (void).
 */
void bridge(std::vector<railway::PlacedRail> &rails, std::initializer_list<std::size_t> indices) {
    for (const auto index : indices) {
        rails[index].bridged = true;
    }
}

/**
 * @brief Construit la liste posée d'un ensemble de pièces, drapeaux compris.
 * @param rails Pièces à poser.
 * @return Liste posée, identifiants attribués dans l'ordre (1 à n).
 */
railway::PlacedRailList placedList(std::span<const railway::PlacedRail> rails) {
    railway::PlacedRailList list;
    static_cast<void>(requireValue(list.addRails(rails), "add rails"));
    return list;
}

/**
 * @brief Construit un droit au sol en travers de la ligne (cap 8, vers +X), centré en X = 0.
 * @param z Ordonnée Z de son axe, en unités du monde.
 * @param id Identifiant de l'instance.
 * @return Droit de X = -1 à X = 1, empreinte de Z - 0,5 à Z + 0,5.
 */
railway::PlacedRail groundAcross(double z, std::uint64_t id) {
    return {core::InstanceId{id}, kStraight, pose(-1.0, z, 0, 8), false};
}

/**
 * @brief Vérifie la règle de composition des piles de 1 à 320 plaques et ses exemples.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkComposition() {
    using railway::PierElement;
    using railway::PierLayer;
    require(railway::kMinBridgeAltitudePlates == 11 && railway::pierHeight(40) == 37 &&
                railway::pierHeight(11) == 8,
            "pier height is A - 3, eleven plates at least");
    for (railway::Plates height = -2; height <= railway::kMaxAltitudePlates; ++height) {
        const auto layers = railway::composePier(height);
        if (height < 8) {
            require(layers.empty(), "no pier under 8 plates");
            continue;
        }
        railway::Plates top = 0;
        for (const auto &layer : layers) {
            require(layer.base == top, "contiguous pier from the board");
            top += railway::pierElementPlates(layer.element);
        }
        require(top == height, "pier height is exact");
        const auto count = [&layers](PierElement element) {
            return static_cast<railway::Plates>(
                std::ranges::count(layers, element, &PierLayer::element));
        };
        const railway::Plates rest = height - 8;
        require(layers.front() == PierLayer{PierElement::Foot, 0} &&
                    layers.back() == PierLayer{PierElement::Cap, height - 4},
                "foot first, cap last");
        require(count(PierElement::Storey) == rest / 40 &&
                    count(PierElement::Element) == (rest % 40) / 4 &&
                    count(PierElement::Shim) == rest % 4 && count(PierElement::Shim) <= 3,
                "element counts follow compose()");
        require(layers.size() <= 20, "at most twenty elements");
    }
    const std::vector<PierLayer> storey{{PierElement::Foot, 0},     {PierElement::Element, 4},
                                        {PierElement::Element, 8},  {PierElement::Element, 12},
                                        {PierElement::Element, 16}, {PierElement::Element, 20},
                                        {PierElement::Element, 24}, {PierElement::Element, 28},
                                        {PierElement::Shim, 32},    {PierElement::Cap, 33}};
    require(railway::composePier(37) == storey, "A = 40: foot, 7 elements, 1 shim, cap");
    const auto high = railway::composePier(77);
    // R = 69 : un étage, 29 // 4 = 7 éléments et 1 cale (4 + 40 + 28 + 1 + 4 = 77).
    require(high.size() == 11 && high[1] == PierLayer{PierElement::Storey, 4} &&
                high[2] == PierLayer{PierElement::Element, 44} &&
                high[9] == PierLayer{PierElement::Shim, 72} &&
                high[10] == PierLayer{PierElement::Cap, 73},
            "A = 80: foot, 1 storey, 7 elements, 1 shim, cap");
    require(railway::pierElementName(PierElement::Storey) == "storey" &&
                railway::pierElementName(PierElement::Element) == "element",
            "pier element file names");
}

/**
 * @brief Vérifie l'éligibilité des pièces au pont et l'effet d'un drapeau inéligible.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkEligibility(const railway::RailCatalog &catalog) {
    using railway::BridgeDeckKind;
    using railway::BridgeError;
    const auto &straight = piece(catalog, "rail.straight");
    const auto &curve = piece(catalog, "rail.curve_r40");
    require(railway::bridgeEligibility(straight, pose(0, 0, 40, 0)) == BridgeDeckKind::Straight,
            "raised straight is eligible");
    require(railway::bridgeEligibility(curve, pose(0, 0, 11, 3)) == BridgeDeckKind::CurveR40,
            "curve at 11 plates is eligible");
    require(railway::bridgeEligibility(piece(catalog, "rail.curve_r56"), pose(0, 0, 40, 5)) ==
                BridgeDeckKind::CurveR56,
            "R56 curve has its own deck");
    require(railway::bridgeEligibility(piece(catalog, "rail.curve_r120"), pose(0, 0, 40, 5)) ==
                BridgeDeckKind::CurveR120,
            "R120 curve has its own deck");
    const auto sharp =
        railway::bridgeEligibility(piece(catalog, "rail.curve_r32"), pose(0, 0, 40, 0));
    require(!sharp && sharp.error() == BridgeError::UnsupportedPiece,
            "the sharp R32 curve leaves no room for the girders");
    const auto low = railway::bridgeEligibility(straight, pose(0, 0, 10, 0));
    require(!low && low.error() == BridgeError::TooLow, "under 11 plates is refused");
    const auto ramp = railway::bridgeEligibility(piece(catalog, "rail.ramp"), pose(0, 0, 40, 0));
    require(!ramp && ramp.error() == BridgeError::Sloped, "a ramp is refused");
    for (const auto *id : {"rail.turnout_r40_left", "rail.turnout_r40_right", "rail.crossing_90"}) {
        const auto refused = railway::bridgeEligibility(piece(catalog, id), pose(0, 0, 40, 0));
        require(!refused && refused.error() == BridgeError::UnsupportedPiece,
                "turnouts and crossings are refused");
    }
    railway::PlacedRail rail{core::InstanceId{1}, kStraight, pose(0, 0, 10, 0), true};
    require(!railway::bridgeActive(straight, rail), "a flag on a low rail stays a viaduct");
    rail.pose.altitude = 40;
    require(railway::bridgeActive(straight, rail), "flagged raised straight is a bridge");
    rail.bridged = false;
    require(!railway::bridgeActive(straight, rail), "no flag, no bridge");
}

/**
 * @brief Vérifie portées, ports d'about, panneaux et supports supprimés (1, 2, N rails, courbes,
 *        deux portées, rail posé à l'envers, about contre une rampe).
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkSpans(const railway::RailCatalog &catalog) {
    using railway::TrussPanel;
    require(railway::trussPanel(false, false) == TrussPanel::Through &&
                railway::trussPanel(true, false) == TrussPanel::End &&
                railway::trussPanel(false, true) == TrussPanel::Exit &&
                railway::trussPanel(true, true) == TrussPanel::Single,
            "truss panel rule");
    require(railway::trussPanelSuffix(TrussPanel::Through).empty() &&
                railway::trussPanelSuffix(TrussPanel::End) == "_end" &&
                railway::trussPanelSuffix(TrussPanel::Exit) == "_exit" &&
                railway::trussPanelSuffix(TrussPanel::Single) == "_single",
            "truss panel file suffixes");
    const auto panelOf = [](const railway::BridgeDeck &deck) {
        return railway::trussPanel(deck.entryAbutment, deck.exitAbutment);
    };
    // Viaduc seul : un support par raccord, aucun pont.
    auto rails = line(catalog, 5, 40);
    const auto viaduct = railway::computeBridgeLayout(catalog, rails);
    require(viaduct.decks.empty() && viaduct.abutments.empty() && viaduct.supports.size() == 6,
            "viaduct keeps one support per joint");

    // Pont d'un seul rail au milieu : panneau _single, deux piles, quatre supports restants.
    bridge(rails, {2});
    const auto single = railway::computeBridgeLayout(catalog, rails);
    require(single.spanCount == 1 && single.decks.size() == 1 &&
                panelOf(single.decks[0]) == TrussPanel::Single && single.abutments.size() == 2 &&
                single.supports.size() == 4,
            "one-rail bridge");
    for (const auto &abutment : single.abutments) {
        require(abutment.altitude == 40 && abutment.owners.size() == 2 && abutment.rail == 2,
                "abutment carries the bridge and its viaduct neighbour");
    }
    require(std::ranges::none_of(single.supports,
                                 [](const railway::SupportSite &site) {
                                     return std::abs(site.point.z + 4.0) < 1e-9 ||
                                            std::abs(site.point.z + 6.0) < 1e-9;
                                 }),
            "no automatic support under the abutments");
    // Le filtre P6.E donne les mêmes supports restants.
    const auto filtered =
        railway::computeSupports(catalog, rails, railway::bridgeSuppressor(catalog, rails));
    require(filtered.size() == single.supports.size(), "bridge suppressor");

    // Pont de deux rails : _end puis _exit, aucun support sous le raccord interne.
    rails = line(catalog, 5, 40);
    bridge(rails, {1, 2});
    const auto pair = railway::computeBridgeLayout(catalog, rails);
    require(pair.spanCount == 1 && pair.decks.size() == 2 &&
                panelOf(pair.decks[0]) == TrussPanel::End &&
                panelOf(pair.decks[1]) == TrussPanel::Exit && pair.abutments.size() == 2 &&
                pair.supports.size() == 3,
            "two-rail bridge");

    // Pont de N rails (longueur illimitée) : courants au milieu, aucun support.
    rails = line(catalog, 40, 40);
    for (auto &rail : rails) {
        rail.bridged = true;
    }
    const auto longSpan = railway::computeBridgeLayout(catalog, rails);
    require(longSpan.spanCount == 1 && longSpan.decks.size() == 40 &&
                longSpan.abutments.size() == 11 && longSpan.supports.empty() &&
                panelOf(longSpan.decks.front()) == TrussPanel::End &&
                panelOf(longSpan.decks.back()) == TrussPanel::Exit &&
                std::ranges::all_of(longSpan.decks.begin() + 1, longSpan.decks.end() - 1,
                                    [&panelOf](const railway::BridgeDeck &deck) {
                                        return panelOf(deck) == TrussPanel::Through;
                                    }),
            "N-rail bridge of unlimited length");

    // Courbes : droit, deux courbes, droit, tous pontés.
    const std::vector<core::TypeId> mixed{kStraight, kCurve, kCurve, kStraight};
    rails = chain(catalog, mixed, 40);
    bridge(rails, {0, 1, 2, 3});
    const auto curved = railway::computeBridgeLayout(catalog, rails);
    require(curved.spanCount == 1 && curved.decks.size() == 4 &&
                curved.decks[1].kind == railway::BridgeDeckKind::CurveR40 &&
                curved.decks[0].kind == railway::BridgeDeckKind::Straight &&
                panelOf(curved.decks[1]) == TrussPanel::Through && curved.abutments.size() == 2,
            "bridge through curves");

    // Deux portées séparées par un viaduc.
    rails = line(catalog, 7, 40);
    bridge(rails, {0, 1, 4, 5});
    const auto two = railway::computeBridgeLayout(catalog, rails);
    require(two.spanCount == 2 && two.abutments.size() == 4 && two.decks[0].span == 0 &&
                two.decks[1].span == 0 && two.decks[2].span == 1 && two.decks[3].span == 1,
            "two separate spans");
    // Supports restants : raccord du viaduc entre les portées (Z = -6) et port libre du bout de
    // la ligne (Z = -14).
    require(two.supports.size() == 2, "supports of the viaduct between spans");

    // Rail posé à l'envers : son port d'entrée est au bout du pont, panneau _end et non _exit.
    std::vector<railway::PlacedRail> reversed{
        {core::InstanceId{1}, kStraight, pose(0.0, 0.0, 40, 0), true},
        {core::InstanceId{2}, kStraight, pose(0.0, -4.0, 40, 16), true}};
    const auto backwards = railway::computeBridgeLayout(catalog, reversed);
    require(backwards.spanCount == 1 && backwards.decks.size() == 2 &&
                panelOf(backwards.decks[0]) == TrussPanel::End &&
                panelOf(backwards.decks[1]) == TrussPanel::End,
            "a reversed rail chooses its panel by its own ports");
    // Cap sortant des ports d'about : vers +Z à l'origine, vers -Z au bout.
    for (const auto &abutment : backwards.abutments) {
        require((std::abs(abutment.point.z) < 1e-9 && abutment.heading == 16) ||
                    (std::abs(abutment.point.z + 4.0) < 1e-9 && abutment.heading == 0),
                "abutment heading points out of the bridge");
    }

    // About contre une rampe : le port partagé reçoit la pile, la rampe garde ses supports.
    const std::vector<core::TypeId> ramped{kStraight, kRamp};
    rails = chain(catalog, ramped, 40);
    bridge(rails, {0, 1});
    const auto withRamp = railway::computeBridgeLayout(catalog, rails);
    require(withRamp.decks.size() == 1 && withRamp.abutments.size() == 2 &&
                withRamp.supports.size() == 1 && withRamp.supports[0].height == 44,
            "a flagged ramp stays a viaduct next to the bridge");
}

/**
 * @brief Vérifie l'emplacement, la hauteur et l'empreinte des piles.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkPiers(const railway::RailCatalog &catalog) {
    std::vector<railway::PlacedRail> east{
        {core::InstanceId{1}, kStraight, pose(3.0, 1.0, 40, 8), true}};
    const auto layout = railway::computeBridgeLayout(catalog, east);
    require(layout.abutments.size() == 2, "one pier per abutment");
    const auto &entry = layout.abutments[0];
    require(std::abs(entry.point.x - 3.0) < 1e-9 && std::abs(entry.point.z - 1.0) < 1e-9 &&
                railway::pierHeight(entry.altitude) == 37,
            "pier centred on the port, A - 3 high");
    const auto corners = railway::pierFootprint(entry);
    double minX = 1e9;
    double maxX = -1e9;
    double minZ = 1e9;
    double maxZ = -1e9;
    for (const auto corner : corners) {
        minX = std::min(minX, corner.x);
        maxX = std::max(maxX, corner.x);
        minZ = std::min(minZ, corner.z);
        maxZ = std::max(maxZ, corner.z);
    }
    require(std::abs(maxX - minX - 0.64) < 1e-9 && std::abs(maxZ - minZ - 1.68) < 1e-9 &&
                std::abs((minX + maxX) * 0.5 - 3.0) < 1e-9,
            "pier footprint 1.68 across, 0.64 along a track heading east");
}

/**
 * @brief Vérifie les collisions des piles et des supports avec une voie au sol, et la place
 *        exigée au-dessus d'un pont.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkCollisions(const railway::RailCatalog &catalog) {
    using railway::BridgeError;
    // Ligne de 4 droits à 40 plaques ; voie au sol sous le raccord Z = -4, refusée en viaduc.
    auto rails = line(catalog, 4, 40);
    const auto viaduct = placedList(rails);
    const auto underJoint =
        railway::preparePlacement(catalog, viaduct, kStraight, pose(-1.0, -4.0, 0, 8));
    require(!underJoint && underJoint.error() == railway::RailEditError::SupportConflict,
            "a viaduct support blocks the ground track");
    // Ponter les rails 1 et 2 : le raccord Z = -4 devient interne, la voie passe dessous.
    std::vector<railway::PlacedRail> fixed{rails[0], rails[3]};
    std::vector<railway::PlacedRail> changed{rails[1], rails[2]};
    for (auto &rail : changed) {
        rail.bridged = true;
    }
    require(railway::checkBridgeChange(catalog, fixed, changed).has_value(), "bridge accepted");
    bridge(rails, {1, 2});
    const auto bridged = placedList(rails);
    require(
        railway::preparePlacement(catalog, bridged, kStraight, pose(-1.0, -4.0, 0, 8)).has_value(),
        "ground track under an internal joint of the bridge is accepted");
    const auto throughPier =
        railway::preparePlacement(catalog, bridged, kStraight, pose(-1.0, -2.0, 0, 8));
    require(!throughPier && throughPier.error() == railway::RailEditError::SupportConflict,
            "a ground track through a pier is refused");
    const railway::PlacedRail across = groundAcross(-2.0, 99);
    const auto pierHit = railway::findSupportConflict(
        catalog, bridged.rails(), std::span<const railway::PlacedRail>(&across, 1));
    require(pierHit && pierHit->pier && pierHit->height == 37, "the conflict names the pier");

    // Voie au sol en Z de -5,2 à -4,2 : elle passe entre les supports, pas sous une pile.
    rails = line(catalog, 4, 40);
    rails.push_back(groundAcross(-4.7, 5));
    require(!railway::findSupportConflict(catalog, {}, rails), "viaduct clears the ground track");
    const auto toggle = [&catalog, &rails](std::initializer_list<std::size_t> indices) {
        std::vector<railway::PlacedRail> keep;
        std::vector<railway::PlacedRail> flip;
        for (std::size_t index = 0; index < rails.size(); ++index) {
            const bool chosen = std::ranges::find(indices, index) != indices.end();
            auto rail = rails[index];
            rail.bridged = chosen ? !rail.bridged : rail.bridged;
            (chosen ? flip : keep).push_back(rail);
        }
        return railway::checkBridgeChange(catalog, keep, flip);
    };
    const auto lone = toggle({2});
    require(!lone && lone.error() == BridgeError::PierConflict,
            "a pier landing on a lower track refuses the bridge");
    require(toggle({1, 2}).has_value(), "spanning the track puts the piers beside it");

    // Retour au viaduc refusé : un support retomberait sur la voie passée sous le pont.
    rails = line(catalog, 4, 40);
    bridge(rails, {1, 2});
    rails.push_back(groundAcross(-4.0, 5));
    require(!railway::findSupportConflict(catalog, {}, rails), "bridge over the ground track");
    const auto back = toggle({1, 2});
    require(!back && back.error() == BridgeError::SupportConflict,
            "back to a viaduct whose support would cut the track is refused");

    // Superposition : séparation exigée au-dessus d'un rail ponté.
    require(railway::stackSeparationPlates(false, false) == 38 &&
                railway::stackSeparationPlates(false, true) == 38 &&
                railway::stackSeparationPlates(true, false) == 45 &&
                railway::stackSeparationPlates(true, true) == 48,
            "stack separations");
    require(railway::plateHeight(railway::kBridgeClearancePlates) > 2.195,
            "clearance above the tallest (truss) envelope");
    rails = line(catalog, 3, 40);
    bridge(rails, {1});
    const auto lower = placedList(rails);
    // Droit en travers à 80 plaques au milieu du rail ponté (Z = -3) : ses supports en X = +-1
    // restent hors de la ligne, mais il passe à 40 plaques seulement au-dessus du pont.
    const auto tooClose =
        railway::preparePlacement(catalog, lower, kStraight, pose(-1.0, -3.0, 80, 8));
    require(!tooClose && tooClose.error() == railway::RailEditError::Overlap,
            "a storey above a bridge is too close");
    require(
        railway::preparePlacement(catalog, lower, kStraight, pose(-1.0, -3.0, 88, 8)).has_value(),
        "48 plates above a bridge is enough");
    rails = line(catalog, 3, 40);
    std::vector<railway::PlacedRail> upper{
        {core::InstanceId{4}, kStraight, pose(-1.0, -3.0, 80, 8), false}};
    const auto clearance = railway::checkBridgeChange(
        catalog, std::vector<railway::PlacedRail>{rails[0], rails[2], upper[0]},
        std::vector<railway::PlacedRail>{{rails[1].id, kStraight, rails[1].pose, true}});
    require(!clearance && clearance.error() == BridgeError::Clearance,
            "bridging under a storey-high track is refused");
}

/**
 * @brief Charge un circuit dans un éditeur neuf.
 * @param catalog Catalogue réel.
 * @param rails Pièces à poser (identifiants 1 à n dans l'ordre).
 * @return Éditeur chargé.
 */
editor::EditorController loadEditor(const railway::RailCatalog &catalog,
                                    std::span<const railway::PlacedRail> rails) {
    editor::EditorController editor;
    require(editor.load(catalog, placedList(rails)), "editor load");
    return editor;
}

/**
 * @brief Vérifie la commande pont ou viaduc de l'éditeur : bascule, rails ignorés, refus.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkToggle(const railway::RailCatalog &catalog) {
    using railway::BridgeError;
    const std::vector<core::TypeId> types{kStraight, kStraight, kStraight, kRamp};
    auto rails = chain(catalog, types, 40);
    auto editor = loadEditor(catalog, rails);
    const auto none = editor.toggleBridge();
    require(!none && none.error() == BridgeError::EmptySelection && !editor.bridgeAvailable(),
            "nothing selected");
    const std::vector<core::InstanceId> all{core::InstanceId{1}, core::InstanceId{2},
                                            core::InstanceId{3}, core::InstanceId{4}};
    editor.selectRails(all, false);
    require(editor.bridgeAvailable() && editor.bridgeCandidates().size() == 3,
            "three eligible straights, the ramp is not");
    const auto on = requireValue(editor.toggleBridge(), "bridge");
    require(on.bridged && on.changed.size() == 3 && on.skipped.size() == 1 &&
                on.skippedReason == BridgeError::Sloped,
            "straights bridged, ramp skipped");
    require(editor.bridges().decks.size() == 3 && editor.bridges().abutments.size() == 2 &&
                editor.bridges().spanCount == 1,
            "editor layout refreshed");
    require(editor.supports().size() == 1, "only the ramp's top support remains");
    require(std::ranges::all_of(editor.rails().first(3),
                                [](const railway::PlacedRail &rail) { return rail.bridged; }),
            "flags stored on the instances");
    const auto off = requireValue(editor.toggleBridge(), "viaduct");
    require(!off.bridged && off.changed.size() == 3 && editor.bridges().decks.empty() &&
                editor.supports().size() == 5,
            "all bridged: back to a viaduct");
    // Partiellement ponté : la commande ponte le reste.
    const std::vector<core::InstanceId> first{core::InstanceId{1}};
    editor.selectRails(first, false);
    static_cast<void>(requireValue(editor.toggleBridge(), "bridge one"));
    editor.selectRails(all, false);
    const auto rest = requireValue(editor.toggleBridge(), "bridge rest");
    require(rest.bridged && rest.changed.size() == 2, "mixed selection is bridged");

    // Trop bas : refus typé, rien ne change.
    auto lowRails = line(catalog, 2, 10);
    auto low = loadEditor(catalog, lowRails);
    const std::vector<core::InstanceId> both{core::InstanceId{1}, core::InstanceId{2}};
    low.selectRails(both, false);
    const auto refused = low.toggleBridge();
    require(!refused && refused.error() == BridgeError::TooLow && !low.bridgeAvailable() &&
                low.bridges().decks.empty(),
            "a bridge under 11 plates is refused");
    // Rampe seule : refus Sloped.
    const std::vector<core::InstanceId> ramp{core::InstanceId{4}};
    editor.selectRails(ramp, false);
    const auto sloped = editor.toggleBridge();
    require(!sloped && sloped.error() == BridgeError::Sloped, "a ramp alone is refused");

    // Pile sur une voie : refus sans changement.
    auto blocked = line(catalog, 4, 40);
    blocked.push_back(groundAcross(-4.7, 5));
    auto pierEditor = loadEditor(catalog, blocked);
    const std::vector<core::InstanceId> third{core::InstanceId{3}};
    pierEditor.selectRails(third, false);
    const auto pier = pierEditor.toggleBridge();
    require(!pier && pier.error() == BridgeError::PierConflict &&
                !pierEditor.railList().find(core::InstanceId{3})->bridged,
            "pier conflict leaves the viaduct");
}

/**
 * @brief Vérifie le drapeau au déplacement, au collage et à la suppression.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkEdits(const railway::RailCatalog &catalog) {
    // Déplacement : la liste conserve le drapeau, transformGroup aussi.
    auto rails = line(catalog, 3, 40);
    bridge(rails, {0, 1, 2});
    rails.push_back(groundAcross(-4.7, 4));
    auto list = placedList(rails);
    const std::vector<railway::PlacedRail> moved{
        {core::InstanceId{1}, kStraight, pose(10.0, 0.0, 40, 0), false}};
    auto copy = list;
    require(copy.moveRails(moved).has_value(), "move");
    require(copy.find(core::InstanceId{1})->bridged, "a move keeps the bridge flag");
    const std::vector<core::InstanceId> group{core::InstanceId{3}};
    const auto scene = requireValue(railway::makeGroupMoveScene(catalog, list, group), "scene");
    const auto shifted =
        requireValue(railway::transformGroup(scene.group, {0.0, -5.0}, {10.0, -5.0}, 0), "shift");
    require(shifted[0].bridged, "transformGroup keeps the flag");
    // Soulever le dernier rail ponté coupe la portée en Z = -4 : la nouvelle pile tomberait sur
    // la voie au sol.
    require(!railway::groupPlacementValid(catalog, scene, shifted),
            "a move that cuts the span above a track is refused");
    const std::vector<core::InstanceId> head{core::InstanceId{1}};
    const auto headScene =
        requireValue(railway::makeGroupMoveScene(catalog, list, head), "head scene");
    const auto headShifted = requireValue(
        railway::transformGroup(headScene.group, {0.0, -1.0}, {10.0, -1.0}, 0), "head shift");
    require(railway::groupPlacementValid(catalog, headScene, headShifted),
            "a move that cuts the span away from tracks is accepted");

    // Suppression : couper au-dessus de la voie est refusé, ailleurs accepté.
    auto editor = loadEditor(catalog, rails);
    editor.selectRails(group, false);
    require(editor.removeSelected() && editor.removalRefused() && editor.rails().size() == 4 &&
                editor.selection().size() == 1,
            "removal that would put a pier on a track is refused");
    editor.selectRails(head, false);
    require(editor.removeSelected() && !editor.removalRefused() && editor.rails().size() == 3,
            "removal elsewhere is accepted");
    require(editor.bridges().decks.size() == 2 && editor.bridges().abutments.size() == 2,
            "the span is recomputed after a removal");

    // Collage : les ponts copiés restent des ponts (décision P6.F).
    auto source = line(catalog, 2, 40);
    bridge(source, {0, 1});
    auto paster = loadEditor(catalog, source);
    const std::vector<core::InstanceId> both{core::InstanceId{1}, core::InstanceId{2}};
    paster.selectRails(both, false);
    require(paster.copySelection() &&
                std::ranges::all_of(paster.clipboard(),
                                    [](const railway::PlacedRail &rail) { return rail.bridged; }),
            "the clipboard keeps the bridge flags");
    require(paster.beginPaste({10.0, -2.0}) && paster.moveAllowed(), "paste ghost is valid");
    require(paster.commitPaste() && paster.rails().size() == 4, "paste placed");
    require(std::ranges::all_of(paster.rails(),
                                [](const railway::PlacedRail &rail) { return rail.bridged; }) &&
                paster.bridges().spanCount == 2 && paster.bridges().abutments.size() == 4,
            "the pasted copy is a second bridge");
}

/**
 * @brief Positions Z des piles intermédiaires d'un pont de n droits le long de -Z.
 * @param catalog Catalogue réel.
 * @param count Nombre de droits, tous pontés, à 40 plaques.
 * @return Z des piles intermédiaires, dans l'ordre de l'habillage.
 */
std::vector<double> intermediateZ(const railway::RailCatalog &catalog, std::size_t count) {
    auto rails = line(catalog, count, 40);
    for (auto &rail : rails) {
        rail.bridged = true;
    }
    const auto layout = railway::computeBridgeLayout(catalog, rails);
    std::vector<double> result;
    std::size_t ends = 0;
    for (const auto &abutment : layout.abutments) {
        if (abutment.intermediate) {
            require(railway::pierHeight(abutment.altitude) == 37 &&
                        std::abs(abutment.point.x) < 1e-9,
                    "intermediate pier under the track, A - 3 high");
            result.push_back(abutment.point.z);
        } else {
            ++ends;
        }
    }
    require(ends == 2 && layout.supports.empty(), "two end piers, no automatic support");
    return result;
}

/**
 * @brief Vérifie les piles intermédiaires des longues portées (P6.K) : répartition, boucle,
 *        treillis continu et collisions.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkIntermediatePiers(const railway::RailCatalog &catalog) {
    const auto near = [](std::span<const double> values, std::initializer_list<double> expected) {
        if (values.size() != expected.size()) {
            return false;
        }
        return std::ranges::equal(values, expected,
                                  [](double a, double b) { return std::abs(a - b) < 1e-6; });
    };
    // Raccord après le droit m (compté depuis 1) en Z = -2m.
    require(intermediateZ(catalog, 4).empty(), "four rails need no intermediate pier");
    require(near(intermediateZ(catalog, 5), {-6.0}), "five rails: one pier after the third");
    require(near(intermediateZ(catalog, 8), {-8.0}), "eight rails: one pier in the middle");
    require(near(intermediateZ(catalog, 9), {-6.0, -12.0}), "nine rails: three spans of three");
    require(near(intermediateZ(catalog, 40),
                 {-8.0, -16.0, -24.0, -32.0, -40.0, -48.0, -56.0, -64.0, -72.0}),
            "forty rails: a pier every four rails");

    // Treillis continu : les panneaux ne changent pas au-dessus d'une pile intermédiaire.
    auto rails = line(catalog, 8, 40);
    for (auto &rail : rails) {
        rail.bridged = true;
    }
    const auto layout = railway::computeBridgeLayout(catalog, rails);
    require(std::ranges::all_of(layout.decks.begin() + 1, layout.decks.end() - 1,
                                [](const railway::BridgeDeck &deck) {
                                    return !deck.entryAbutment && !deck.exitAbutment;
                                }),
            "the truss runs continuously over the intermediate pier");

    // Collision : une voie au sol sous la pile intermédiaire est refusée, à côté acceptée.
    const auto bridged = placedList(rails);
    const auto underPier =
        railway::preparePlacement(catalog, bridged, kStraight, pose(-1.0, -8.0, 0, 8));
    require(!underPier && underPier.error() == railway::RailEditError::SupportConflict,
            "a ground track through an intermediate pier is refused");
    require(
        railway::preparePlacement(catalog, bridged, kStraight, pose(-1.0, -6.0, 0, 8)).has_value(),
        "a ground track between two piers is accepted");
    auto withTrack = line(catalog, 8, 40);
    withTrack.push_back(groundAcross(-8.0, 99));
    std::vector<railway::PlacedRail> keep{withTrack.back()};
    withTrack.pop_back();
    for (auto &rail : withTrack) {
        rail.bridged = true;
    }
    const auto refused = railway::checkBridgeChange(catalog, keep, withTrack);
    require(!refused && refused.error() == railway::BridgeError::PierConflict,
            "a bridge whose intermediate pier lands on a lower track is refused");

    // Boucle de seize courbes R40 entièrement pontée : aucun about, quatre piles régulières.
    const std::vector<core::TypeId> ring(16, kCurve);
    rails = chain(catalog, ring, 40);
    for (auto &rail : rails) {
        rail.bridged = true;
    }
    const auto loop = railway::computeBridgeLayout(catalog, rails);
    require(loop.spanCount == 1 && loop.abutments.size() == 4 &&
                std::ranges::all_of(
                    loop.abutments,
                    [](const railway::BridgeAbutment &abutment) { return abutment.intermediate; }),
            "a bridged loop rests on four intermediate piers");
    for (std::size_t index = 0; index < loop.abutments.size(); ++index) {
        for (std::size_t other = index + 1; other < loop.abutments.size(); ++other) {
            const auto &a = loop.abutments[index].point;
            const auto &b = loop.abutments[other].point;
            require(std::hypot(a.x - b.x, a.z - b.z) > 4.0, "loop piers spread around the ring");
        }
    }
}

/**
 * @brief Vérifie le circuit de recette du pont et la tuile de la barre d'outils.
 * @param catalog Catalogue réel.
 * @return Aucun (void).
 */
void checkDemoAndToolbar(const railway::RailCatalog &catalog) {
    const auto demo = requireValue(railway::makeBridgeDemoCircuit(catalog), "bridge demo");
    const auto layout = railway::computeBridgeLayout(catalog, demo.rails());
    require(layout.spanCount == 1 && layout.decks.size() == 3 && layout.abutments.size() == 2,
            "one three-rail span in the demo");
    for (const auto &abutment : layout.abutments) {
        require(abutment.altitude == 40 && (std::abs(abutment.point.x + 4.0) < 1e-6 ||
                                            std::abs(abutment.point.x - 2.0) < 1e-6),
                "piers at X = -4 and X = 2");
    }
    require(!railway::findSupportConflict(catalog, {}, demo.rails()),
            "no pier or support on the ground spur");
    // Sans le pont, le support de X = 0 couperait la voie au sol.
    std::vector<railway::PlacedRail> plain(demo.rails().begin(), demo.rails().end());
    for (auto &rail : plain) {
        rail.bridged = false;
    }
    require(railway::findSupportConflict(catalog, {}, plain).has_value(),
            "the demo spur needs the bridge");

    const auto toolbar = ui::makeToolbarLayout({1280.0, 720.0});
    require(toolbar.tiles[ui::kBridgeTile].x > toolbar.tiles[ui::kDeleteTile].x &&
                toolbar.clipboardSeparator.x > toolbar.tiles[ui::kBridgeTile].x,
            "bridge tile laid out with the edit commands");
    require(ui::toolKind(ui::kBridgeTile) == ui::ToolKind::Bridge &&
                ui::toolKind(ui::kCopyTile) == ui::ToolKind::Copy &&
                ui::toolKind(ui::kCarTile) == ui::ToolKind::Car &&
                ui::kToolTileCount == ui::kPieceTileCount + 8,
            "bridge tile between Delete and Cars, before Copy");
    ui::ToolbarContext context{};
    require(!ui::toolEnabled(ui::kBridgeTile, context), "bridge greyed without eligible rail");
    context.bridgeEnabled = true;
    require(ui::toolEnabled(ui::kBridgeTile, context), "bridge enabled by an eligible rail");
    // Clic sur la tuile : commande émise avec un rail éligible, ou grisée avec une sélection
    // (le refus est expliqué), jamais sans sélection.
    const auto clickBridge = [&toolbar](const ui::ToolbarContext &state) {
        ui::ToolbarController controller;
        platform::InputActions input{};
        const auto settle = [&](double seconds) {
            return controller.update(state, input, {1280.0, 720.0}, seconds);
        };
        input.pointer = toolbar.buttonCenter;
        input.pressed = true;
        static_cast<void>(settle(0.0));
        input.pressed = false;
        input.released = true;
        input.tap = true;
        static_cast<void>(settle(0.0));
        input = {};
        input.pointer = toolbar.tiles[ui::kBridgeTile].center();
        // Dépliement de la barre, image par image.
        for (int frame = 0; frame < 60; ++frame) {
            static_cast<void>(settle(1.0 / 30.0));
        }
        input.pressed = true;
        static_cast<void>(settle(0.0));
        input.pressed = false;
        input.released = true;
        input.tap = true;
        return settle(0.0).bridge;
    };
    require(clickBridge(context), "bridge tile emits the command");
    ui::ToolbarContext greyed{};
    require(!clickBridge(greyed), "no command without a selection");
    greyed.bridgeExplains = true;
    require(clickBridge(greyed) && !ui::toolEnabled(ui::kBridgeTile, greyed),
            "a greyed tile with a selection asks for an explanation");
}

} // namespace

/**
 * @brief Exécute la recette du pont modulaire.
 * @param argc Nombre d'arguments.
 * @param argv Arguments ; argv[1] est le chemin du catalogue.
 * @return Zéro si les contrôles réussissent.
 */
int main(int argc, char **argv) {
    try {
        require(argc == 2, "catalog path missing");
        const auto catalog = railway::parseRailCatalog(readFile(argv[1]));
        checkComposition();
        checkEligibility(catalog);
        checkSpans(catalog);
        checkPiers(catalog);
        checkCollisions(catalog);
        checkToggle(catalog);
        checkEdits(catalog);
        checkIntermediatePiers(catalog);
        checkDemoAndToolbar(catalog);
        std::cout
            << "Bridge: piers 0-320, eligibility, spans and abutments, truss panels, "
               "collisions, clearance, toggle, move, paste, removal, intermediate piers, demo, "
               "toolbar: PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
