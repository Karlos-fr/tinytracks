/**
 * @file toy_render_logic_test.cpp
 * @brief Recette sans GPU de la logique du rendu « jouet » : ambiances, qualité, cadrage de la
 *        carte d'ombre aligné sur les texels, normales plates, facteurs de matière glTF,
 *        mélange des deux poses des aiguillages et calculs des fonctions de caméra (N8).
 */
#include "app/camera_modes.hpp"
#include "rendering/camera.hpp"
#include "rendering/camera_rig.hpp"
#include "rendering/contemplation.hpp"
#include "rendering/day_cycle.hpp"
#include "rendering/flat_normals.hpp"
#include "rendering/instance_data.hpp"
#include "rendering/material_factors.hpp"
#include "rendering/palette_mesh.hpp"
#include "rendering/shadow_fit.hpp"
#include "rendering/toy_look.hpp"
#include "rendering/vehicle_lights.hpp"
#include "rendering/vertex_blend.hpp"
#include "rendering/view_volume.hpp"
#include "require_value.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

/** @brief Extraction vérifiée des résultats facultatifs de recette. */
using tinytracks::testing::requireValue;

/**
 * @brief Signale une condition de recette non satisfaite.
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
 * @brief Compare deux réels à une tolérance absolue près.
 * @param actual Valeur obtenue.
 * @param expected Valeur attendue.
 * @param tolerance Écart absolu admis.
 * @return Vrai si l'écart est inférieur ou égal à la tolérance.
 */
bool near(double actual, double expected, double tolerance = 1e-6) {
    return std::abs(actual - expected) <= tolerance;
}

/**
 * @brief Vérifie les trois ambiances validées, leurs noms stables et la direction du soleil.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkAmbiences() {
    using namespace tinytracks::rendering;
    const auto afternoon = ambienceFor(AmbiencePreset::GoldenAfternoon);
    require(near(afternoon.sunAzimuthDegrees, -40.0) && near(afternoon.sunElevationDegrees, 42.0),
            "afternoon sun");
    require(near(afternoon.sunColor.r, 0.70) && near(afternoon.skyColor.g, 0.56) &&
                near(afternoon.wrap, 0.55) && near(afternoon.shadowRadiusTexels, 3.4) &&
                near(afternoon.tiltRadiusPixels, 6.0) && near(afternoon.contrast, 0.22) &&
                near(afternoon.saturation, 1.06) && near(afternoon.vignette, 0.35),
            "afternoon validated values");
    const auto morning = ambienceFor(AmbiencePreset::SoftMorning);
    require(near(morning.sunAzimuthDegrees, 95.0) && near(morning.contrast, 0.12) &&
                near(morning.focusHalfHeight, afternoon.focusHalfHeight),
            "morning inherits post-processing band");
    const auto evening = ambienceFor(AmbiencePreset::LateDay);
    require(near(evening.sunElevationDegrees, 21.0) && near(evening.vignette, 0.45) &&
                near(evening.sunColor.r, 0.86),
            "evening values");
    for (const auto preset :
         {AmbiencePreset::GoldenAfternoon, AmbiencePreset::SoftMorning, AmbiencePreset::LateDay}) {
        const auto sun = sunDirection(ambienceFor(preset));
        require(near(sun.x * sun.x + sun.y * sun.y + sun.z * sun.z, 1.0, 1e-9) && sun.y > 0.3,
                "unit sun above horizon");
    }
    const auto sun = sunDirection(afternoon);
    require(near(sun.y, std::sin(42.0 * std::acos(-1.0) / 180.0), 1e-9) && sun.x < 0.0 &&
                sun.z > 0.0,
            "afternoon sun direction");
    require(requireValue(parseAmbiencePreset("afternoon"), "afternoon") ==
                    AmbiencePreset::GoldenAfternoon &&
                requireValue(parseAmbiencePreset("morning"), "morning") ==
                    AmbiencePreset::SoftMorning &&
                requireValue(parseAmbiencePreset("evening"), "evening") == AmbiencePreset::LateDay,
            "ambience names");
    require(!parseAmbiencePreset("Afternoon") && !parseAmbiencePreset(""), "unknown ambience");
}

/**
 * @brief Vérifie la vue d'ensemble (N8.1) : tout le circuit dans la fenêtre quelles que soient
 *        ses proportions, azimut au quart de tour, plateau vide et bornes invalides.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkOverviewFraming() {
    using namespace tinytracks::rendering;
    using tinytracks::core::Viewport;
    const GroundBounds box{-20.0, 10.0, -6.0, 4.0};
    for (const Viewport viewport : {Viewport{1280.0, 720.0}, Viewport{600.0, 900.0},
                                    Viewport{2000.0, 500.0}, Viewport{800.0, 800.0}}) {
        for (const double yaw : {0.0, 0.7, 2.0, -2.6}) {
            const auto pose = overviewPose(box, yaw, viewport);
            require(near(pose.pitch, kOverviewPitch) && near(pose.target.x, -5.0) &&
                        near(pose.target.z, -1.0),
                    "overview from above, centred on the layout");
            const double quarter = pose.yaw / (std::acos(-1.0) / 2.0);
            require(near(quarter, std::round(quarter), 1e-9) &&
                        std::abs(std::remainder(pose.yaw - yaw, 2.0 * std::acos(-1.0))) <=
                            std::acos(-1.0) / 4.0 + 1e-9,
                    "overview keeps the nearest quarter turn");
            CameraController camera;
            camera.setPose(pose);
            double widest = 0.0;
            for (const double x : {box.minX, box.maxX}) {
                for (const double z : {box.minZ, box.maxZ}) {
                    const auto pixel =
                        requireValue(camera.projectGround({x, 0.0, z}, viewport), "corner");
                    require(pixel.x >= 0.0 && pixel.x <= viewport.width && pixel.y >= 0.0 &&
                                pixel.y <= viewport.height,
                            "every corner of the layout on screen");
                    widest = std::max({widest, std::abs(pixel.x / viewport.width - 0.5) * 2.0,
                                       std::abs(pixel.y / viewport.height - 0.5) * 2.0});
                }
            }
            require(near(widest, 1.0 / kOverviewMargin, 1e-6),
                    "tightest framing: one side touches the margin");
        }
    }
    // Un circuit immense est borné au zoom le plus éloigné ; un circuit minuscule au plus proche.
    require(near(overviewPose(GroundBounds{-500.0, 500.0, -500.0, 500.0}, 0.0, {800.0, 600.0}).size,
                 CameraController::kMaxSize) &&
                near(overviewPose(GroundBounds{0.0, 0.1, 0.0, 0.1}, 0.0, {800.0, 600.0}).size,
                     CameraController::kMinSize),
            "overview size within zoom limits");
    const auto empty = overviewPose(std::nullopt, 1.0, {800.0, 600.0});
    const auto reference = defaultCameraPose();
    require(near(empty.size, reference.size) && near(empty.yaw, reference.yaw) &&
                near(empty.target.x, 0.0) && near(empty.pitch, reference.pitch),
            "empty board: default view");
    const auto invalid = overviewPose(
        GroundBounds{0.0, std::numeric_limits<double>::infinity(), 0.0, 1.0}, 0.0, {0.0, 0.0});
    require(near(invalid.size, reference.size), "invalid bounds: default view");
    const auto flat = overviewPose(box, std::numeric_limits<double>::quiet_NaN(), {0.0, 0.0});
    require(std::isfinite(flat.size) && near(flat.yaw, 0.0), "invalid yaw and viewport");
}

/**
 * @brief Vérifie les glissements de caméra (N8) : durée bornée, arrivée exacte, départ exact,
 *        progression monotone, azimut par le plus court chemin, cible mobile et déterminisme.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCameraGlide() {
    using namespace tinytracks::rendering;
    const CameraPose from{{0.0, 0.0, 0.0}, 3.0, 0.5, 10.0};
    const CameraPose to{{8.0, 0.0, -4.0}, -3.0, 1.2, 40.0};
    require(near(blendPoses(from, to, 0.0).target.x, 0.0) &&
                near(blendPoses(from, to, 1.0).size, 40.0) &&
                near(blendPoses(from, to, 0.5).size, 20.0) &&
                near(blendPoses(from, to, std::numeric_limits<double>::quiet_NaN()).yaw, 3.0),
            "blend ends and geometric zoom");
    // De 3 à -3 radians : le court chemin passe par pi, pas par zéro.
    require(blendPoses(from, to, 0.5).yaw > 3.0, "yaw takes the short way");
    CameraGlide glide;
    require(!glide.active() && near(glide.advance(0.1, to).size, 40.0), "idle glide gives goal");
    glide.start(from);
    double previous = -1.0;
    int frames = 0;
    while (glide.active()) {
        const auto pose = glide.advance(1.0 / 60.0, to);
        require(pose.target.x >= previous - 1e-12 && pose.target.x <= 8.0 + 1e-12,
                "glide progresses monotonically between both ends");
        previous = pose.target.x;
        ++frames;
        require(frames <= 60, "glide bounded in time");
    }
    const int expected = static_cast<int>(std::lround(kGlideSeconds * 60.0));
    require((frames == expected || frames == expected + 1) && near(previous, 8.0, 0.0),
            "glide reaches the goal exactly at its end");
    glide.start(from, 0.5);
    static_cast<void>(glide.advance(-1.0, to));
    static_cast<void>(glide.advance(std::numeric_limits<double>::infinity(), to));
    require(glide.active() && near(glide.advance(0.0, to).target.x, 0.0),
            "invalid durations do not move the glide");
    // Cible mobile : la pose rejoint la cible de l'image, jamais une ancienne.
    CameraPose moving = to;
    for (int frame = 0; frame < 40; ++frame) {
        moving.target.x += 0.1;
        static_cast<void>(glide.advance(1.0 / 60.0, moving));
    }
    require(!glide.active() && near(glide.advance(1.0 / 60.0, moving).target.x, moving.target.x),
            "moving goal reached");
    CameraGlide first;
    CameraGlide second;
    first.start(from);
    second.start(from);
    for (int frame = 0; frame < 20; ++frame) {
        const auto a = first.advance(0.013, to);
        const auto b = second.advance(0.013, to);
        require(a.target.x == b.target.x && a.yaw == b.yaw && a.size == b.size,
                "deterministic glide");
    }
    glide.start(from);
    glide.stop();
    require(!glide.active(), "stopped glide");
}

/**
 * @brief Vérifie la caméra embarquée (N8.2) : pose derrière le poste de conduite, véhicule en
 *        hauteur, regard autour borné, suivi d'un véhicule en mouvement, retour par Échap et
 *        retour propre quand le véhicule disparaît.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkOnboardCamera() {
    using namespace tinytracks::rendering;
    using tinytracks::app::CameraMode;
    using tinytracks::app::CameraModes;
    using tinytracks::core::Viewport;
    const Viewport viewport{800.0, 600.0};
    constexpr double kPi = std::numbers::pi;
    // Locomotive sur un pont (1,5 unité), tournée vers +X.
    RideMark train{{RideKind::Rail, 7}, {3.0, 1.5, -2.0}, kPi / 2.0, true, true};
    const auto pose = onboardPose(train, 0.0, kOnboardPitch, kOnboardSize);
    require(near(pose.yaw, -kPi / 2.0) && near(pose.pitch, kOnboardPitch) &&
                near(pose.size, kOnboardSize) && near(pose.target.y, 0.0),
            "onboard camera looks forward, low, from the ground anchor");
    CameraController camera;
    camera.setPose(pose);
    const auto body = requireValue(camera.projectPoint({3.0, 1.9, -2.0}, viewport), "cab pixel");
    const auto ahead =
        requireValue(camera.projectPoint({9.0, 1.5, -2.0}, viewport), "track ahead pixel");
    require(near(body.x, 400.0, 1e-6) && body.y > 300.0 && body.y < 600.0,
            "the vehicle sits just below the centre of the screen");
    require(near(ahead.x, 400.0, 1e-6) && ahead.y < body.y, "the track runs ahead, upwards");
    // Voiture : place du conducteur, plus près de l'origine du modèle.
    const RideMark car{{RideKind::Car, 3}, {0.0, 0.06, 0.0}, 0.0, true, false};
    const auto carPose = onboardPose(car, 0.0, kOnboardPitch, kOnboardSize);
    require(near(carPose.yaw, 0.0) && carPose.target.z < 0.0, "car camera looks along -Z");
    const auto bounded = onboardPose(train, 0.0, 5.0, 1000.0);
    const auto invalid = onboardPose(train, std::numeric_limits<double>::quiet_NaN(),
                                     std::numeric_limits<double>::quiet_NaN(),
                                     std::numeric_limits<double>::infinity());
    require(near(bounded.pitch, kOnboardMaxPitch) && near(bounded.size, kOnboardMaxSize) &&
                near(invalid.pitch, kOnboardPitch) && near(invalid.size, kOnboardSize) &&
                near(invalid.yaw, pose.yaw),
            "look-around and zoom bounded, invalid values ignored");

    const auto run = [&](CameraModes &modes, CameraController &free, std::vector<RideMark> &marks,
                         int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            for (auto &mark : marks) {
                mark.position.x += 0.05;
            }
            free.update(1.0 / 60.0);
            static_cast<void>(modes.update(1.0 / 60.0, free, marks));
        }
    };
    CameraModes modes;
    CameraController free;
    const auto before = free.pose();
    std::vector<RideMark> marks{train};
    require(!modes.canGoBack() && !modes.goBack(free), "nothing to leave in the free camera");
    modes.ride(free, marks.front());
    require(modes.mode() == CameraMode::Onboard && modes.canGoBack() && modes.gliding(),
            "onboard camera glides in");
    run(modes, free, marks, 70);
    const auto riding = onboardPose(marks.front(), 0.0, kOnboardPitch, kOnboardSize);
    require(!modes.gliding() && near(free.pose().target.x, riding.target.x, 1e-9) &&
                near(free.displayedPose().yaw, riding.yaw, 1e-9),
            "camera rides along with the moving vehicle");
    // Gestes : glisser ne bouge rien, tourner regarde autour, la molette rapproche.
    require(modes.steer(free, {50.0, 0.0}, {100.0, 0.0}, 1.0), "onboard takes the gestures");
    run(modes, free, marks, 1);
    const auto looked = onboardPose(marks.front(), -100.0 * tinytracks::app::kOnboardLookRate,
                                    kOnboardPitch, kOnboardSize * std::exp(-1.0));
    require(near(free.pose().yaw, looked.yaw, 1e-9) && near(free.pose().size, looked.size, 1e-9),
            "look around and zoom on board");
    // Échap : retour en glissant à la vue d'avant.
    require(modes.goBack(free) && modes.mode() == CameraMode::Free && modes.gliding(),
            "escape leaves the vehicle");
    run(modes, free, marks, 70);
    require(near(free.pose().size, before.size) && near(free.pose().pitch, before.pitch) &&
                near(free.pose().target.x, before.target.x),
            "previous view restored after the glide");
    // Véhicule disparu (supprimé, déraillé) : retour propre, signalé une fois.
    modes.ride(free, marks.front());
    run(modes, free, marks, 10);
    std::vector<RideMark> none;
    CameraController lostCamera = free;
    require(modes.update(1.0 / 60.0, lostCamera, none) && modes.mode() == CameraMode::Free,
            "lost vehicle reported");
    require(!modes.update(1.0 / 60.0, lostCamera, none), "lost vehicle reported once");
    run(modes, lostCamera, none, 70);
    require(near(lostCamera.pose().size, before.size) && !modes.canGoBack(),
            "lost vehicle: back to the previous view");
    // D'un véhicule à l'autre : la vue d'avant reste celle d'avant le premier.
    modes.ride(lostCamera, train);
    run(modes, lostCamera, marks, 70);
    RideMark other = train;
    other.ride.id = 8;
    other.position.z += 4.0;
    marks.push_back(other);
    modes.ride(lostCamera, other);
    run(modes, lostCamera, marks, 70);
    require(modes.subject() && modes.subject()->id == 8, "switch from vehicle to vehicle");
    static_cast<void>(modes.goBack(lostCamera));
    run(modes, lostCamera, marks, 70);
    require(near(lostCamera.pose().size, before.size), "switching keeps the first view");
}

/**
 * @brief Vérifie la poursuite (N8.3) : le train au centre de l'écran, glissement d'entrée vers
 *        une vue de trois quarts arrière, suivi d'un train en mouvement avec rotation et zoom
 *        libres, glisser rend la caméra libre, train disparu : retour.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkChaseCamera() {
    using namespace tinytracks::rendering;
    using tinytracks::app::CameraMode;
    using tinytracks::app::CameraModes;
    const tinytracks::core::Viewport viewport{800.0, 600.0};
    const RideMark train{{RideKind::Rail, 5}, {2.0, 1.0, 4.0}, 0.3, true, true};
    CameraController shot;
    shot.setPose(chasePose(train, 1.0, kChasePitch, kChaseSize));
    const auto centre =
        requireValue(shot.projectPoint({2.0, 1.4, 4.0}, viewport), "chased train pixel");
    require(near(centre.x, 400.0, 1e-6) && near(centre.y, 300.0, 1e-6),
            "chased train at the centre of the screen");
    const auto run = [](CameraModes &modes, CameraController &camera, std::vector<RideMark> &marks,
                        int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            for (auto &mark : marks) {
                mark.position.x += 0.05;
                mark.position.z -= 0.02;
            }
            camera.update(1.0 / 60.0);
            static_cast<void>(modes.update(1.0 / 60.0, camera, marks));
        }
    };
    const auto trainPixel = [&](const CameraController &camera, const RideMark &mark) {
        return requireValue(
            camera.projectPoint({mark.position.x, mark.position.y + 0.4, mark.position.z},
                                viewport),
            "train pixel");
    };
    CameraModes modes;
    CameraController camera;
    std::vector<RideMark> marks{train};
    modes.chase(camera, marks.front());
    require(modes.mode() == CameraMode::Chase && modes.canGoBack() && modes.gliding(),
            "chase glides in");
    run(modes, camera, marks, 70);
    const auto entered = camera.displayedPose();
    const auto entry = trainPixel(camera, marks.front());
    require(!modes.gliding() &&
                near(entered.yaw, std::remainder(-0.3 + kChaseYawOffset, 2.0 * std::numbers::pi),
                     1e-9) &&
                near(entered.pitch, kChasePitch, 1e-9) && near(entered.size, kChaseSize, 1e-9),
            "three-quarter rear view from afar");
    require(near(entry.x, 400.0, 1e-6) && near(entry.y, 300.0, 1e-6), "train followed");
    // Rotation et zoom libres : la caméra tourne et se rapproche, le train reste au centre.
    require(modes.steer(camera, {}, {60.0, -20.0}, 0.5), "chase takes orbit and zoom");
    run(modes, camera, marks, 60);
    const auto turned = camera.displayedPose();
    const auto still = trainPixel(camera, marks.front());
    require(std::abs(turned.yaw - entered.yaw) > 0.3 && turned.size < kChaseSize - 1.0 &&
                near(still.x, 400.0, 1e-6) && near(still.y, 300.0, 1e-6),
            "rotation and zoom stay free while the train is followed");
    // Glisser : la caméra redevient libre, le train s'éloigne.
    require(!modes.steer(camera, {10.0, 0.0}, {}, 0.0) && modes.mode() == CameraMode::Free &&
                modes.canGoBack(),
            "panning leaves the chase, the previous view is kept for escape");
    const auto left = camera.pose().target;
    run(modes, camera, marks, 10);
    require(near(camera.pose().target.x, left.x) && near(camera.pose().target.z, left.z),
            "free camera no longer follows");
    // Train disparu : retour à la vue d'avant la poursuite.
    const auto view = camera.pose();
    modes.chase(camera, marks.front());
    run(modes, camera, marks, 20);
    std::vector<RideMark> none;
    require(modes.update(1.0 / 60.0, camera, none) && modes.mode() == CameraMode::Free,
            "lost train reported");
    run(modes, camera, none, 70);
    require(near(camera.pose().size, view.size) && near(camera.pose().target.x, view.target.x),
            "lost train: back to the previous view");
}

/**
 * @brief Vérifie le zoom vers le pointeur (N8.6) : le point du sol sous le pointeur ne bouge pas
 *        à l'écran à chaque image du lissage, sur plusieurs crans, en rapprochant comme en
 *        éloignant ; un glissement libère l'ancre ; au bord du plateau, le zoom reste borné.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkZoomTowardPointer() {
    using namespace tinytracks::rendering;
    const tinytracks::core::Viewport viewport{800.0, 600.0};
    CameraController camera;
    camera.setTargetBounds(64.0);
    camera.setPose({{5.0, 0.0, -3.0}, 0.7, 0.9, 20.0});
    const tinytracks::core::Vec2 pointer{650.0, 140.0};
    const auto aimed = requireValue(camera.pickGround(pointer, viewport), "aimed point");
    // Trois crans rapprochés puis deux qui éloignent, avec des images entre eux.
    for (const double notch : {0.24, 0.24, 0.24, -0.12, -0.12}) {
        camera.zoomAt(notch, pointer, viewport);
        for (int frame = 0; frame < 12; ++frame) {
            camera.update(1.0 / 60.0);
            const auto under = requireValue(camera.pickGround(pointer, viewport), "under");
            require(near(under.x, aimed.x, 1e-9) && near(under.z, aimed.z, 1e-9),
                    "aimed point stays under the pointer on every frame");
        }
    }
    for (int frame = 0; frame < 120; ++frame) {
        camera.update(1.0 / 60.0);
    }
    const auto settled = requireValue(camera.pickGround(pointer, viewport), "settled");
    require(camera.view().verticalSize < 20.0 && near(settled.x, aimed.x, 1e-9) &&
                near(settled.z, aimed.z, 1e-9) &&
                near(camera.displayedPose().target.x, camera.pose().target.x, 1e-9),
            "zoom settles toward the pointer, displayed and wanted poses agree");
    // Un glissement pendant le lissage : la caméra suit le glissement, sans à-coup.
    camera.zoomAt(0.3, pointer, viewport);
    camera.update(1.0 / 60.0);
    const auto before = camera.displayedPose();
    camera.pan({40.0, 0.0}, viewport);
    camera.update(1.0 / 60.0);
    const auto after = camera.displayedPose();
    require(std::hypot(after.target.x - before.target.x, after.target.z - before.target.z) < 2.0,
            "pan during a zoom releases the anchor smoothly");
    // Pointeur au centre : la cible ne bouge pas.
    CameraController centred;
    centred.zoomAt(0.5, {400.0, 300.0}, viewport);
    for (int frame = 0; frame < 30; ++frame) {
        centred.update(1.0 / 60.0);
        require(near(centred.displayedPose().target.x, 0.0, 1e-9) &&
                    near(centred.displayedPose().target.z, 0.0, 1e-9),
                "centred zoom keeps the target");
    }
    // Bord du plateau : la cible reste bornée, aucune valeur non finie.
    CameraController edge;
    edge.setTargetBounds(64.0);
    edge.setPose({{63.5, 0.0, 63.5}, 0.0, 1.2, 40.0});
    edge.zoomAt(-1.0, {790.0, 590.0}, viewport);
    edge.zoomAt(1.5, {790.0, 590.0}, viewport);
    for (int frame = 0; frame < 60; ++frame) {
        edge.update(1.0 / 60.0);
        const auto pose = edge.displayedPose();
        require(std::isfinite(pose.target.x) && std::abs(edge.pose().target.x) <= 64.0 &&
                    std::abs(edge.pose().target.z) <= 64.0,
                "zoom at the board edge stays bounded");
    }
}

/**
 * @brief Vérifie le retour en douceur (N8.4) : après une vue d'ensemble, Échap rend la vue
 *        d'avant par un glissement sans saut, même après des gestes du joueur ; un seul niveau ;
 *        double-clic reconnu dans le temps et la distance voulus.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkCameraReturn() {
    using namespace tinytracks::rendering;
    using tinytracks::app::CameraModes;
    using tinytracks::app::DoubleTapDetector;
    const tinytracks::core::Viewport viewport{800.0, 600.0};
    CameraModes modes;
    CameraController camera;
    const CameraPose start{{3.0, 0.0, -2.0}, 0.4, 0.8, 9.0};
    camera.setPose(start);
    const std::vector<RideMark> none;
    const auto run = [&](int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            camera.update(1.0 / 60.0);
            static_cast<void>(modes.update(1.0 / 60.0, camera, none));
        }
    };
    require(!modes.canGoBack(), "no previous view at start");
    modes.overview(camera, GroundBounds{-20.0, 20.0, -10.0, 10.0}, viewport);
    run(70);
    require(modes.canGoBack() && near(camera.pose().pitch, kOverviewPitch),
            "overview remembers the view before it");
    // Un geste du joueur ne fait pas oublier la vue d'avant.
    require(!modes.steer(camera, {}, {}, 0.4), "free camera takes the wheel");
    camera.zoomAt(0.4, {200.0, 150.0}, viewport);
    run(30);
    require(modes.canGoBack(), "previous view kept after a gesture");
    const auto from = camera.displayedPose();
    require(modes.goBack(camera) && !modes.canGoBack(), "escape: back, one level only");
    // Jamais de coupure : chaque image avance d'un petit pas vers la vue d'avant.
    CameraPose last = from;
    const double distance =
        std::hypot(start.target.x - from.target.x, start.target.z - from.target.z);
    int frames = 0;
    while (modes.gliding()) {
        run(1);
        const auto shown = camera.displayedPose();
        require(std::hypot(shown.target.x - last.target.x, shown.target.z - last.target.z) <=
                        distance * 0.05 + 1e-9 &&
                    std::abs(std::log(shown.size / last.size)) <=
                        std::abs(std::log(start.size / from.size)) * 0.05 + 1e-9,
                "return glides in small steps");
        last = shown;
        ++frames;
        require(frames <= 60, "return bounded in time");
    }
    require(near(camera.pose().target.x, start.target.x, 1e-9) &&
                near(camera.pose().size, start.size, 1e-9) &&
                near(camera.pose().pitch, start.pitch, 1e-9) &&
                near(camera.pose().yaw, start.yaw, 1e-9),
            "previous view restored exactly");
    require(!modes.goBack(camera), "nothing left to return to");
    // Double-clic : deux clics proches en moins de kDoubleTapSeconds.
    DoubleTapDetector taps;
    require(!taps.tap(1.0, {100.0, 100.0}) && taps.tap(1.3, {110.0, 105.0}), "double click");
    require(!taps.tap(2.0, {100.0, 100.0}) && !taps.tap(2.5, {100.0, 100.0}) &&
                taps.tap(2.7, {100.0, 100.0}),
            "slow clicks are not a double click");
    require(!taps.tap(3.0, {100.0, 100.0}) && !taps.tap(3.1, {200.0, 100.0}),
            "distant clicks are not a double click");
    taps.clear();
    require(!taps.tap(3.2, {200.0, 100.0}), "cleared after a click on an object");
}

/**
 * @brief Vérifie le réalisateur du mode contemplation (P8.B3) : orbite, suivi du train, vue à
 *        hauteur de rail, plan sur un lieu remarquable, plans indisponibles sautés, fondus.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkContemplation() {
    using namespace tinytracks::rendering;
    ContemplationScene scene;
    scene.center = {2.0, 0.0, -1.0};
    scene.extent = 20.0;
    scene.trains = {{7, {5.0, 0.0, 3.0}, 0.5}};
    scene.landmarks = {{-8.0, 0.0, 4.0}};
    ContemplationDirector director;
    director.start(scene, 1.0);
    auto pose = director.update(0.0, scene);
    require(director.shot() == ShotKind::Orbit && near(director.veil(), 1.0) &&
                near(pose.target.x, 2.0) && near(pose.target.z, -1.0) && near(pose.yaw, 1.0) &&
                pose.size >= 8.0 && pose.size <= 40.0,
            "orbit around the circuit first, from the player's azimuth, behind the veil");
    // Les pas sont bornés à 0,25 s : huit secondes en trente-deux pas.
    for (int step = 0; step < 32; ++step) {
        pose = director.update(0.25, scene);
    }
    require(near(director.veil(), 0.0) && pose.yaw > 1.0, "clear sky mid-shot, slow orbit");
    for (int step = 0; step < 41; ++step) {
        pose = director.update(0.2, scene);
    }
    require(director.shot() == ShotKind::FollowTrain && near(pose.target.x, 5.0) &&
                near(pose.target.z, 3.0) && pose.pitch < 0.6 && pose.size < 8.0,
            "then the camera follows the train");
    for (int step = 0; step < 80; ++step) {
        pose = director.update(0.2, scene);
    }
    require(director.shot() == ShotKind::RailLevel && pose.pitch < 0.2,
            "then a view at rail level");
    for (int step = 0; step < 80; ++step) {
        pose = director.update(0.2, scene);
    }
    require(director.shot() == ShotKind::Landmark && near(pose.target.x, -8.0) &&
                near(pose.target.z, 4.0),
            "then a landmark");
    for (int step = 0; step < 80; ++step) {
        pose = director.update(0.2, scene);
    }
    require(director.shot() == ShotKind::Orbit, "and the orbit again");
    // Sans train ni lieu : orbite et vue rasante au centre seulement.
    ContemplationScene empty;
    director.start(empty, 0.0);
    for (int step = 0; step < 81; ++step) {
        pose = director.update(0.2, empty);
    }
    require(director.shot() == ShotKind::RailLevel && near(pose.target.x, 0.0),
            "unavailable shots are skipped");
    require(director.shotTime() < 1.0 && director.veil() > 0.5, "fade at the start of a shot");
    director.update(std::nan(""), empty);
    require(director.shotTime() < 1.0, "no time without a finite duration");
    // Plusieurs trains (N3.5) : chaque plan sur un train filme le suivant, à tour de rôle, dans
    // l'ordre des identifiants de locomotive, quel que soit l'ordre de la flotte.
    ContemplationScene fleet;
    fleet.extent = 20.0;
    fleet.trains = {
        {30, {9.0, 0.0, 0.0}, 0.0}, {4, {-6.0, 0.0, 2.0}, 1.0}, {12, {1.0, 0.0, -7.0}, 2.0}};
    director.start(fleet, 0.0);
    std::vector<std::uint64_t> filmed;
    for (int step = 0; step < 80 * 9; ++step) {
        pose = director.update(0.2, fleet);
        const bool trainShot =
            director.shot() == ShotKind::FollowTrain || director.shot() == ShotKind::RailLevel;
        if (trainShot && (filmed.empty() || filmed.back() != director.followed())) {
            filmed.push_back(director.followed());
            const auto found =
                std::ranges::find(fleet.trains, director.followed(), &ContemplationTrain::id);
            require(found != fleet.trains.end() && near(pose.target.x, found->position.x) &&
                        near(pose.target.z, found->position.z),
                    "the camera looks at the filmed train");
        }
    }
    require(filmed.size() >= 4 && filmed[0] == 12 && filmed[1] == 30 && filmed[2] == 4 &&
                filmed[3] == 12,
            "each train shot films the next train of the fleet, in turn");
    // Le train filmé disparaît : le premier de la flotte le remplace.
    fleet.trains.erase(
        std::ranges::find(fleet.trains, director.followed(), &ContemplationTrain::id));
    pose = director.update(0.0, fleet);
    require(director.shot() == ShotKind::Orbit || director.shot() == ShotKind::Landmark ||
                near(pose.target.x, fleet.trains.front().position.x),
            "a vanished train hands over to the first one");
}

/**
 * @brief Vérifie les lumières de nuit (P8.B2) : phares devant la locomotive et feux rouges à
 *        l'arrière du convoi, feux des voitures et feux stop visibles de jour, phares et
 *        lanternes qui éclairent la scène, allumage progressif au crépuscule, choix des lumières.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkNightLights() {
    using namespace tinytracks::rendering;
    const BodyBox box{-0.5F, 0.5F, 0.0F, 1.2F, -2.0F, 2.0F};
    // Convoi vers l'est (cap pi/2 : avant vers +X), locomotive en X = 0, wagon en X = -4.
    const double east = std::acos(-1.0) / 2.0;
    const std::array<VehicleBody, 2> bodies{
        {{{0.0, 0.0, 0.0}, east, box, true}, {{-4.0, 0.0, 0.0}, east, box, false}}};
    const auto train = trainLights(bodies);
    require(train.size() == 4 && train[0].color == kHeadlightColor &&
                train[2].color == kTaillightColor,
            "two headlights and two tail lights");
    require(near(train[0].position.x, 2.02, 1e-6) && near(train[2].position.x, -6.02, 1e-6) &&
                near(train[0].position.z, -train[1].position.z, 1e-6) &&
                std::abs(train[0].position.z) > 0.1 && train[0].casts &&
                near(train[0].castFrom.z, 0.0, 1e-9) && train[0].aim.x > train[0].castFrom.x &&
                train[0].aim.y < train[0].castFrom.y && !train[1].casts && train[2].casts &&
                train[2].coneCos < -1.0F && !train[3].casts,
            "headlights ahead of the locomotive, tail at the end of the train");
    require(trainLights({}).empty(), "no train, no light");
    // Plusieurs convois (N3.5) : chaque train a ses phares et ses feux rouges ; des wagons garés
    // restent éteints.
    std::array<VehicleBody, 5> fleetBodies{{{{0.0, 0.0, 0.0}, east, box, true},
                                            {{-4.0, 0.0, 0.0}, east, box, false},
                                            {{0.0, 0.0, 9.0}, east, box, true},
                                            {{-4.0, 0.0, 9.0}, east, box, false},
                                            {{0.0, 0.0, -9.0}, east, box, false}}};
    const std::array<std::uint32_t, 5> convoys{1, 1, 2, 2, 3};
    for (std::size_t index = 0; index < fleetBodies.size(); ++index) {
        fleetBodies[index].convoy = convoys[index];
    }
    const auto fleetLights = trainLights(fleetBodies);
    std::size_t tails = 0;
    std::size_t heads = 0;
    for (const auto &light : fleetLights) {
        tails += light.color == kTaillightColor ? 1U : 0U;
        heads += light.color == kHeadlightColor ? 1U : 0U;
        require(light.position.z > -5.0, "no light on the parked wagon");
    }
    require(fleetLights.size() == 8 && heads == 4 && tails == 4 &&
                near(fleetLights[2].position.x, -6.02, 1e-6) &&
                near(fleetLights[6].position.x, -6.02, 1e-6) &&
                near(fleetLights[6].position.z, 9.0, 0.5),
            "each train has its own headlights and tail lights");
    // Locomotive renversée sur le flanc (N3.6) : ses phares restent allumés, couchés avec sa
    // caisse ; un véhicule déraillé n'a pas de feux rouges.
    VehicleBody toppled{{0.0, 0.45, 0.0}, east, box, true};
    toppled.derailed = true;
    toppled.tilt = {east, 0.0, std::acos(-1.0) / 2.0};
    const std::array<VehicleBody, 1> wreck{toppled};
    const auto wreckLights = trainLights(wreck);
    require(wreckLights.size() == 2 && wreckLights[0].color == kHeadlightColor &&
                wreckLights[1].color == kHeadlightColor,
            "a toppled locomotive keeps its headlights, without tail lights");
    // Couchée vers sa gauche, les deux phares sont l'un au-dessus de l'autre, au ras du sol.
    require(!near(wreckLights[0].position.y, wreckLights[1].position.y, 0.1) &&
                near(wreckLights[0].position.x, 2.02, 1e-6) &&
                std::min(wreckLights[0].position.y, wreckLights[1].position.y) < 0.45,
            "toppled headlights follow the body");
    // Vapeur (N2.2, N2.4) : phare unique sur la boîte à fumée et lueur vacillante du foyer.
    VehicleBody steam{{0.0, 0.0, 0.0}, east, box, true};
    steam.headlamp = tinytracks::core::Vec3{0.0, 0.93, -1.36};
    steam.firebox = tinytracks::core::Vec3{0.0, 0.63, 0.73};
    steam.fireLevel = fireboxFlicker(1.7);
    const std::array<VehicleBody, 2> steamTrain{steam, bodies[1]};
    const auto steamLights = trainLights(steamTrain);
    require(steamLights.size() == 4 && steamLights[0].color == kFireboxColor &&
                steamLights[0].nightOnly && steamLights[0].casts &&
                near(steamLights[0].position.x, -0.73, 1e-6) &&
                steamLights[1].color == kHeadlightColor &&
                near(steamLights[1].position.x, 1.36, 1e-6) &&
                near(steamLights[1].position.y, 0.93, 1e-6) &&
                near(steamLights[1].position.z, 0.0, 1e-9) && steamLights[1].coneCos > 0.5F &&
                steamLights[1].aim.x > steamLights[1].castFrom.x &&
                steamLights[2].color == kTaillightColor,
            "steam headlamp, firebox glow and tail lights");
    for (int sample = 0; sample < 1000; ++sample) {
        const float level = fireboxFlicker(sample * 0.013);
        require(level >= 0.6F && level <= 1.0F, "firebox flicker bounded");
    }
    require(fireboxFlicker(0.1) != fireboxFlicker(0.3) &&
                near(fireboxFlicker(std::numeric_limits<double>::infinity()), 0.8, 1e-6),
            "firebox flickers, steady when time is unknown");
    const std::array<CarLamps, 2> cars{
        {{{0.0, 0.06, 0.0}, 0.0, 1.4, false, false}, {{5.0, 0.06, 0.0}, 0.0, 2.5, true, true}}};
    const auto lamps = carLights(cars);
    require(lamps.size() == 8 && near(lamps[0].position.z, -0.72, 1e-6) &&
                near(lamps[2].position.z, 0.72, 1e-6) && lamps[0].casts && lamps[0].aim.z < -0.7 &&
                lamps[6].position.y > lamps[2].position.y,
            "car headlights in front, tail lights behind, higher on the bus");
    require(lamps[2].nightOnly && !lamps[6].nightOnly && nightLightLevel(lamps[6], 0.0F) == 1.0F &&
                nightLightLevel(lamps[2], 0.0F) == 0.0F &&
                nightLightLevel(lamps[0], 0.0F) == 0.0F &&
                nightLightLevel(lamps[0], 1.0F) == 1.0F && nightLightLevel(lamps[0], 0.4F) > 0.0F &&
                nightLightLevel(lamps[0], 0.4F) < 1.0F,
            "lights fade in at dusk, brake lights by day");
    // Clignotant à droite : deux feux orange du côté +X (cap 0), visibles de jour.
    const std::array<CarLamps, 1> turning{{{{0.0, 0.06, 0.0}, 0.0, 1.4, false, false, 1}}};
    const auto blinking = carLights(turning);
    require(blinking.size() == 6 && blinking[4].color == kIndicatorColor &&
                blinking[4].position.x > 0.3 && blinking[5].position.x > 0.3 &&
                blinking[4].position.z < 0.0 && blinking[5].position.z > 0.0 &&
                nightLightLevel(blinking[4], 0.0F) == 1.0F,
            "right indicator: front and rear amber lights on the right");
    require(indicatorPhase(0.1) && !indicatorPhase(0.5) && indicatorPhase(0.9) &&
                !indicatorPhase(std::nan("")),
            "indicator blinks every 0.8 s");
    const auto glow = glowSource({1.0, 1.5, 2.0}, kLampColor, 2.4F, 0.9F);
    require(glow.radius == 0.0F && glow.casts && glow.coneCos < -1.0F && near(glow.castFrom.z, 2.0),
            "invisible glow source of a traffic light or a garland");
    const auto lamp = lampLight({3.0, 2.6, -1.0});
    require(lamp.casts && lamp.coneCos < -1.0F && lamp.range > 4.0F && lamp.color == kLampColor,
            "street lamp is a point light");
    // Choix des lumières : seules celles qui éclairent et sont allumées, les plus proches d'abord.
    std::vector<NightLight> all(train.begin(), train.end());
    all.insert(all.end(), lamps.begin(), lamps.end());
    all.push_back(lamp);
    require(localLightsFor(all, 0.0F, {0.0, 0.0, 0.0}, 16).empty(), "no light by day");
    const auto chosen = localLightsFor(all, 1.0F, {0.0, 0.0, 0.0}, 16);
    // Phares et feux arrière du train et des deux voitures, lanterne : sept sources ; la plus
    // proche est le phare de la voiture, puis son feu arrière, la locomotive, la lanterne.
    require(chosen.size() == 7 && chosen[0].coneCos > 0.8F && chosen[1].coneCos < -1.0F &&
                chosen[3].coneCos < -1.0F && near(chosen[3].position.x, 3.0) &&
                near(chosen[0].axis.x * chosen[0].axis.x + chosen[0].axis.y * chosen[0].axis.y +
                         chosen[0].axis.z * chosen[0].axis.z,
                     1.0, 1e-9) &&
                chosen[0].axis.y < 0.0 && chosen[0].color.r > 0.0F,
            "headlight spots aimed at the ground, tail lights and lamp as points, nearest first");
    require(localLightsFor(all, 1.0F, {0.0, 0.0, 0.0}, 2).size() == 2, "capped to the maximum");
    // N1.1 : les variantes à liste réutilisée ajoutent ou remplissent exactement la même chose.
    std::vector<NightLight> appended(1, lamp);
    appendTrainLights(bodies, appended);
    appendCarLights(cars, appended);
    require(appended.size() == 1 + train.size() + lamps.size() &&
                near(appended[1].position.x, train[0].position.x) &&
                near(appended.back().position.z, lamps.back().position.z),
            "appended lights keep the existing ones and match the lists");
    std::vector<std::pair<double, LocalLight>> ranked(5);
    std::vector<LocalLight> reused(9);
    localLightsInto(all, 1.0F, {0.0, 0.0, 0.0}, 16, ranked, reused);
    require(reused.size() == chosen.size() && near(reused[3].position.x, chosen[3].position.x) &&
                reused[0].coneCos == chosen[0].coneCos,
            "reused local light list matches localLightsFor");
    localLightsInto(all, 0.0F, {0.0, 0.0, 0.0}, 16, ranked, reused);
    require(reused.empty(), "reused list cleared by day");
}

/**
 * @brief Vérifie le cycle jour/nuit (P8.B1) : nuit lisible et bleue, moments clés retrouvés,
 *        transitions continues, ombres estompées au crépuscule, horloge qui boucle.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkDayCycle() {
    using namespace tinytracks::rendering;
    const auto night = nightAmbience();
    require(night.sunColor.b > night.sunColor.r && night.skyColor.b > night.skyColor.r &&
                night.skyColor.b > 0.4 && night.nightGlow == 1.0F && night.emissiveBoost > 1.5F &&
                night.backgroundTint.b > night.backgroundTint.r,
            "blue, still readable night with brighter lights");
    require(near(dayCycleAmbience(2.0).sunColor.b, night.sunColor.b) &&
                near(ambienceFor(AmbiencePreset::Night).skyColor.g, night.skyColor.g) &&
                near(dayCycleAmbience(15.5).sunAzimuthDegrees,
                     ambienceFor(AmbiencePreset::GoldenAfternoon).sunAzimuthDegrees) &&
                near(dayCycleAmbience(18.0).sunElevationDegrees,
                     ambienceFor(AmbiencePreset::LateDay).sunElevationDegrees) &&
                near(dayCycleAmbience(8.5).sunAzimuthDegrees,
                     ambienceFor(AmbiencePreset::SoftMorning).sunAzimuthDegrees),
            "key moments of the day");
    require(dayCycleAmbience(12.5).sunElevationDegrees > 55.0F &&
                dayCycleAmbience(19.5).shadowStrength < 0.6F &&
                dayCycleAmbience(12.5).shadowStrength == 1.0F &&
                dayCycleAmbience(12.5).nightGlow == 0.0F,
            "high noon sun, shadows fading at dusk");
    // Continuité : d'une minute à la suivante, aucune grandeur ne saute.
    auto previous = dayCycleAmbience(0.0);
    for (int minute = 1; minute <= 24 * 60; ++minute) {
        const auto current = dayCycleAmbience(minute / 60.0);
        const float turn = std::abs(
            std::fmod(current.sunAzimuthDegrees - previous.sunAzimuthDegrees + 540.0F, 360.0F) -
            180.0F);
        require(turn < 6.0F &&
                    std::abs(current.sunElevationDegrees - previous.sunElevationDegrees) < 2.0F &&
                    std::abs(current.sunColor.r - previous.sunColor.r) < 0.02F &&
                    std::abs(current.skyColor.b - previous.skyColor.b) < 0.02F &&
                    std::abs(current.nightGlow - previous.nightGlow) < 0.02F,
                "smooth day cycle");
        require(current.sunElevationDegrees >= 12.0F - 1e-4F, "sun never grazes the board");
        previous = current;
    }
    const auto halfway = blendAmbience(ambienceFor(AmbiencePreset::LateDay), night, 0.5F);
    require(near(halfway.sunColor.r, (0.86 + 0.30) / 2.0) &&
                near(blendAmbience(night, night, 0.3F).sunAzimuthDegrees, 150.0) &&
                near(blendAmbience(night, ambienceFor(AmbiencePreset::LateDay), 2.0F).wrap,
                     ambienceFor(AmbiencePreset::LateDay).wrap),
            "blend halfway, clamped");
    // De -100 à 150 degrés, le plus court chemin passe par -180.
    Ambience west = night;
    west.sunAzimuthDegrees = -100.0F;
    require(near(blendAmbience(west, night, 0.5F).sunAzimuthDegrees, -155.0),
            "shortest azimuth turn");
    require(near(advanceDayClock(10.0, 25.0, 600.0), 11.0) &&
                near(advanceDayClock(23.5, 75.0, 600.0), 2.5) &&
                near(advanceDayClock(6.0, -5.0, 600.0), 6.0) &&
                near(advanceDayClock(6.0, 5.0, 0.0), 6.0) &&
                near(advanceDayClock(std::nan(""), 0.0, 600.0), kDayStartHours),
            "world clock wraps at midnight");
    require(requireValue(parseAmbiencePreset("night"), "night") == AmbiencePreset::Night &&
                requireValue(parseAmbiencePreset("cycle"), "cycle") == AmbiencePreset::DayCycle,
            "night and cycle names");
}

/**
 * @brief Vérifie les trois niveaux de qualité et les réglages par défaut des plateformes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkQuality() {
    using namespace tinytracks::rendering;
    const auto high = qualitySettingsFor(RenderQuality::High);
    const auto medium = qualitySettingsFor(RenderQuality::Medium);
    const auto low = qualitySettingsFor(RenderQuality::Low);
    require(high.shadowMapSize == 2048 && high.pcfSamples == kMaxPcfSamples &&
                high.blurDivisor == 2 && high.msaaSamples == 4,
            "high quality matches the validated research");
    require(medium.shadowMapSize == 1024 && medium.pcfSamples == 8 && medium.msaaSamples == 4,
            "medium quality");
    require(low.shadowMapSize == 1024 && low.pcfSamples == 4 && low.blurDivisor == 4 &&
                low.msaaSamples == 0,
            "low quality");
    for (const auto quality : {high, medium, low}) {
        const int size = quality.shadowMapSize;
        require(size >= 512 && (size & (size - 1)) == 0, "power-of-two shadow map");
        require(quality.pcfSamples >= 1 && quality.pcfSamples <= kMaxPcfSamples, "PCF bounds");
    }
    require(high.pcfSamples >= medium.pcfSamples && medium.pcfSamples >= low.pcfSamples,
            "decreasing PCF cost");
    const auto desktop = defaultRenderSettings(false);
    const auto constrained = defaultRenderSettings(true);
    require(desktop.quality == RenderQuality::High && desktop.ambience == AmbiencePreset::DayCycle,
            "desktop default");
    require(constrained.quality == RenderQuality::Medium, "mobile and web default");
    require(requireValue(parseRenderQuality("low"), "low") == RenderQuality::Low &&
                !parseRenderQuality("ultra"),
            "quality names");
    require(near(tiltRadiusForHeight(6.0F, 900), 6.0) &&
                near(tiltRadiusForHeight(6.0F, 450), 3.0) &&
                near(tiltRadiusForHeight(6.0F, 600), 4.0, 1e-5),
            "tilt radius follows the window height");
    require(tiltRadiusForHeight(6.0F, 0) == 0.0F && tiltRadiusForHeight(-1.0F, 900) == 0.0F &&
                near(tiltRadiusForHeight(6.0F, 100000), 24.0),
            "tilt radius bounds");
    // Règle du flou de profondeur : réglage seul juge, la qualité ne change que sa résolution.
    require(defaultRenderSettings(false).depthBlur && defaultRenderSettings(true).depthBlur,
            "depth blur on by default");
    for (const auto level : {RenderQuality::High, RenderQuality::Medium, RenderQuality::Low}) {
        const RenderSettings blurred{AmbiencePreset::GoldenAfternoon, level, true};
        const RenderSettings sharp{AmbiencePreset::GoldenAfternoon, level, false};
        require(effectiveTiltStrength(blurred, 1.0F) == 1.0F &&
                    near(effectiveTiltStrength(blurred, 0.55F), 0.55),
                "blur kept at every quality");
        require(effectiveTiltStrength(sharp, 1.0F) == 0.0F &&
                    effectiveTiltStrength(sharp, 0.55F) == 0.0F,
                "disabled blur skipped at every quality");
    }
    const RenderSettings standard{};
    require(effectiveTiltStrength(standard, 3.0F) == 1.0F &&
                effectiveTiltStrength(standard, -1.0F) == 0.0F &&
                effectiveTiltStrength(standard, NAN) == 0.0F,
            "tilt strength bounds");
}

/**
 * @brief Construit l'entrée de cadrage d'une caméra de jeu ciblant un point donné.
 * @param target Cible au sol de la caméra.
 * @param verticalSize Hauteur visible en unités du monde.
 * @return Entrée de cadrage pour une carte 2048² et le plateau de 128 unités.
 */
tinytracks::rendering::ShadowFitInput gameInput(tinytracks::core::Vec3 target,
                                                double verticalSize) {
    tinytracks::rendering::CameraController controller;
    auto view = controller.view();
    const tinytracks::core::Vec3 offset{view.position.x - view.target.x,
                                        view.position.y - view.target.y,
                                        view.position.z - view.target.z};
    view.target = target;
    view.position = {target.x + offset.x, target.y + offset.y, target.z + offset.z};
    view.verticalSize = verticalSize;
    tinytracks::rendering::ShadowFitInput input;
    input.camera = view;
    input.aspect = 16.0 / 9.0;
    input.towardSun = tinytracks::rendering::sunDirection(
        tinytracks::rendering::ambienceFor(tinytracks::rendering::AmbiencePreset::GoldenAfternoon));
    input.sceneMin = {-64.0, -0.5, -64.0};
    input.sceneMax = {64.0, 3.0, 64.0};
    input.mapSize = 2048;
    return input;
}

/**
 * @brief Vérifie le cadrage de la carte d'ombre : couverture, profondeur et alignement texel.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkShadowFit() {
    using namespace tinytracks::rendering;
    require(near(quantizeShadowExtent(16.0), 16.0) && near(quantizeShadowExtent(1.0), 1.0),
            "exact steps are kept");
    for (double extent = 0.3; extent < 300.0; extent *= 1.37) {
        const double step = quantizeShadowExtent(extent);
        require(step >= extent && step <= extent * std::exp2(0.25) + 1e-9, "quantized step");
    }
    require(quantizeShadowExtent(0.0) == 0.0 && quantizeShadowExtent(-2.0) == 0.0,
            "invalid extent");

    const auto base = requireValue(fitShadowFrustum(gameInput({3.0, 0.0, -2.0}, 12.0)), "fit");
    require(near(base.right - base.left, base.top - base.bottom) && base.texelSize > 0.0 &&
                near(base.texelSize * 2048.0, base.right - base.left),
            "square map and texel size");
    require(base.farDepth > base.nearDepth, "depth range");
    // Les points visibles (coins de l'écran à 98 %, au sol et au toit des véhicules) sont dans
    // la carte : rayons orthographiques de la caméra coupés par les plans Y = 0 et Y = 1,6.
    const auto input = gameInput({3.0, 0.0, -2.0}, 12.0);
    const auto &eye = input.camera.position;
    const auto &aim = input.camera.target;
    const double length =
        std::sqrt((aim.x - eye.x) * (aim.x - eye.x) + (aim.y - eye.y) * (aim.y - eye.y) +
                  (aim.z - eye.z) * (aim.z - eye.z));
    const tinytracks::core::Vec3 forward{(aim.x - eye.x) / length, (aim.y - eye.y) / length,
                                         (aim.z - eye.z) / length};
    const double flat = std::sqrt(forward.x * forward.x + forward.z * forward.z);
    const tinytracks::core::Vec3 right{-forward.z / flat, 0.0, forward.x / flat};
    const tinytracks::core::Vec3 up{right.y * forward.z - right.z * forward.y,
                                    right.z * forward.x - right.x * forward.z,
                                    right.x * forward.y - right.y * forward.x};
    for (const double sx : {-0.98, 0.0, 0.98}) {
        for (const double sy : {-0.98, 0.0, 0.98}) {
            for (const double plane : {0.0, 1.6}) {
                const double u = sx * 6.0 * input.aspect;
                const double v = sy * 6.0;
                const tinytracks::core::Vec3 origin{eye.x + right.x * u + up.x * v,
                                                    eye.y + right.y * u + up.y * v,
                                                    eye.z + right.z * u + up.z * v};
                const double t = (plane - origin.y) / forward.y;
                const auto ndc = projectToShadowMap(
                    base, {origin.x + forward.x * t, plane, origin.z + forward.z * t});
                require(std::abs(ndc.x) < 1.0 && std::abs(ndc.y) < 1.0 && std::abs(ndc.z) < 1.0,
                        "visible receiver inside the shadow map");
            }
        }
    }
    // Un projeteur haut placé entre un receveur visible et le soleil reste dans la profondeur.
    const auto sun = gameInput({}, 12.0).towardSun;
    const double reach = 3.0 / sun.y;
    const auto caster = projectToShadowMap(base, {3.0 + sun.x * reach, 3.0, -2.0 + sun.z * reach});
    require(std::abs(caster.z) < 1.0 && caster.z < projectToShadowMap(base, {3.0, 0.0, -2.0}).z,
            "high caster is nearer to the sun and inside the depth range");
    require(near(depthBiasFor(base, 0.015), 0.015 / (base.farDepth - base.nearDepth)) &&
                normalOffsetFor(base, 0.02) >= 0.02,
            "bias conversions");

    // Stabilité : un point fixe du monde garde la même position sous-texel quand la caméra
    // glisse d'une distance quelconque, et la taille de la carte ne change pas.
    const tinytracks::core::Vec3 probe{1.234, 0.0, -0.777};
    const auto texelOf = [&probe](const ShadowFrustum &frustum) {
        const auto ndc = projectToShadowMap(frustum, probe);
        return std::array<double, 2>{(ndc.x * 0.5 + 0.5) * 2048.0, (ndc.y * 0.5 + 0.5) * 2048.0};
    };
    const auto reference = texelOf(base);
    for (const auto delta :
         {std::array<double, 2>{0.1234, 0.0}, std::array<double, 2>{-0.987, 0.31},
          std::array<double, 2>{2.71828, -1.41421}}) {
        const auto moved = requireValue(
            fitShadowFrustum(gameInput({3.0 + delta[0], 0.0, -2.0 + delta[1]}, 12.0)), "moved");
        require(near(moved.right - moved.left, base.right - base.left, 1e-9),
                "extent stable under translation");
        const double shiftX = (moved.left - base.left) / base.texelSize;
        const double shiftY = (moved.bottom - base.bottom) / base.texelSize;
        require(near(shiftX, std::round(shiftX), 1e-6) && near(shiftY, std::round(shiftY), 1e-6),
                "bounds move by whole texels");
        const auto texel = texelOf(moved);
        const auto fraction = [](double value) { return value - std::floor(value); };
        require(near(fraction(texel[0]), fraction(reference[0]), 1e-4) &&
                    near(fraction(texel[1]), fraction(reference[1]), 1e-4),
                "fixed world point keeps its sub-texel position");
    }
    // Zoom très large : la carte couvre la scène entière, pas plus.
    const auto wide = requireValue(fitShadowFrustum(gameInput({}, 400.0)), "wide fit");
    require(wide.right - wide.left <= 2.0 * 128.0 * std::exp2(0.25) + 1e-6, "scene-bounded map");
    auto invalid = gameInput({}, 12.0);
    invalid.mapSize = 2047;
    require(!fitShadowFrustum(invalid), "odd map size rejected");
    invalid = gameInput({}, 12.0);
    invalid.aspect = 0.0;
    require(!fitShadowFrustum(invalid), "invalid aspect rejected");
    invalid = gameInput({}, 12.0);
    invalid.towardSun = {0.0, -1.0, 0.0};
    require(!fitShadowFrustum(invalid), "sun below the horizon rejected");
    invalid = gameInput({}, 12.0);
    invalid.camera.verticalSize = std::nan("");
    require(!fitShadowFrustum(invalid), "non-finite camera rejected");
}

/**
 * @brief Vérifie la palette de matières (N1.2) : primitives concaténées dans l'ordre, matière
 *        recopiée sur chaque sommet, indices décalés, découpage à la limite des indices 16 bits,
 *        refus des entrées invalides, et teinte exacte du shader comparée au produit entier.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkPalette() {
    using namespace tinytracks::rendering;
    const std::vector<float> triangle{0, 0, 0, 1, 0, 0, 0, 0, 1};
    const std::vector<float> up{0, 1, 0, 0, 1, 0, 0, 1, 0};
    const std::vector<float> quad{0, 1, 0, 1, 1, 0, 1, 1, 1, 0, 1, 1};
    const std::vector<float> quadUp{0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0};
    const std::vector<std::uint16_t> quadIndices{0, 1, 2, 0, 2, 3};
    PaletteMaterial red;
    red.color = {200, 30, 20, 255};
    red.metallic = 0.25F;
    red.roughness = 0.5F;
    PaletteMaterial lamp;
    lamp.color = {250, 240, 200, 255};
    lamp.emissive = {1.0F, 0.9F, 0.5F};
    const std::array<PalettePrimitive, 2> primitives{
        {{triangle, up, {}, red}, {quad, quadUp, quadIndices, lamp}}};
    const auto chunks = buildPaletteChunks(primitives);
    require(chunks && chunks->size() == 1, "two small primitives fit in one mesh");
    const auto &chunk = chunks->front();
    require(chunk.positions.size() == 21 && chunk.normals.size() == 21 &&
                chunk.colors.size() == 28 && chunk.materials.size() == 14 &&
                chunk.emissive.size() == 28,
            "one material per vertex");
    require(chunk.indices == std::vector<std::uint16_t>{0, 1, 2, 3, 4, 5, 3, 5, 6},
            "triangle order kept, quad indices shifted");
    require(chunk.colors[0] == 200 && chunk.colors[11] == 255 && chunk.colors[12] == 250 &&
                chunk.materials[0] == 0.25F && chunk.materials[1] == 0.5F &&
                chunk.materials[6] == 0.0F && chunk.emissive[12] == 1.0F &&
                chunk.emissive[14] == 0.5F && chunk.emissive[15] == 0.0F &&
                chunk.positions[9] == 0.0F && chunk.positions[10] == 1.0F,
            "material copied to the vertices of its primitive");
    const auto split = buildPaletteChunks(primitives, 5);
    require(split && split->size() == 2 && split->at(1).indices.front() == 0 &&
                split->at(1).positions.size() == 12,
            "a primitive never straddles two meshes");
    const std::array<PalettePrimitive, 1> tooBig{{{quad, quadUp, quadIndices, lamp}}};
    const std::vector<std::uint16_t> outside{0, 1, 4};
    const std::array<PalettePrimitive, 1> badIndex{{{triangle, up, outside, red}}};
    const std::array<PalettePrimitive, 1> badNormals{{{triangle, quadUp, {}, red}}};
    require(!buildPaletteChunks(tooBig, 3) && !buildPaletteChunks(badIndex) &&
                !buildPaletteChunks(badNormals) && !buildPaletteChunks({}),
            "invalid primitives are refused");
    // Teinte du shader : identique au produit tronqué de DrawModelEx pour toutes les paires.
    int mismatches = 0;
    for (int base = 0; base < 256; ++base) {
        for (int tint = 0; tint < 256; ++tint) {
            const float shader = paletteTintChannel(static_cast<float>(base) / 255.0F,
                                                    static_cast<float>(tint) / 255.0F);
            const auto expected = static_cast<float>((base * tint) / 255) / 255.0F;
            mismatches += shader == expected ? 0 : 1;
        }
    }
    require(mismatches == 0, "shader tint equals the 8-bit product of DrawModelEx");
}

/**
 * @brief Vérifie l'emballage des instances (N1.3) : reconstruction exacte des matrices et de la
 *        teinte comme dans toy.vs, refus des projections et transformations non affines.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkInstancePacking() {
    using namespace tinytracks::rendering;
    ColumnMatrix mvp{};
    ColumnMatrix model{};
    ColumnMatrix normal{};
    for (std::size_t index = 0; index < 16; ++index) {
        mvp[index] = 0.5F + static_cast<float>(index);
        model[index] = -2.0F + 0.25F * static_cast<float>(index);
        normal[index] = 10.0F + static_cast<float>(index);
    }
    for (auto *matrix : {&mvp, &model}) {
        (*matrix)[3] = 0.0F;
        (*matrix)[7] = 0.0F;
        (*matrix)[11] = 0.0F;
        (*matrix)[15] = 1.0F;
    }
    const std::array<float, 4> tint{1.0F, 0.5F, 0.25F, 0.75F};
    const auto data = packInstance(mvp, model, normal, tint);
    require(data.has_value(), "affine instance packed");
    const auto &v = *data;
    // Reconstruction de toy.vs : colonnes xyz, quatrième ligne (0, 0, 0, 1).
    bool same = true;
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            const float expectedW = column == 3 ? 1.0F : 0.0F;
            const float clip = row < 3 ? v[column * 4 + row] : expectedW;
            const float world = row < 3 ? v[16 + column * 4 + row] : expectedW;
            same = same && clip == mvp[column * 4 + row] && world == model[column * 4 + row];
        }
    }
    const std::array<float, 9> normals{v[3], v[7], v[11], v[15], v[32], v[33], v[34], v[35], v[36]};
    for (std::size_t column = 0; column < 3; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            same = same && normals[column * 3 + row] == normal[column * 4 + row];
        }
    }
    require(same, "matrices rebuilt exactly as in toy.vs");
    require(v[19] == 1.0F && v[23] == 0.5F && v[27] == 0.25F && v[31] == 0.75F && v[37] == 0.0F &&
                v[39] == 0.0F,
            "tint carried by the free row of the model matrix");
    ColumnMatrix perspective = mvp;
    perspective[11] = -1.0F;
    ColumnMatrix projective = model;
    projective[15] = 2.0F;
    require(!packInstance(perspective, model, normal, tint) &&
                !packInstance(mvp, projective, normal, tint),
            "non affine matrices are drawn alone");
}

/**
 * @brief Vérifie le volume vu par une passe (N1.5) : sphères dedans, dehors, à cheval sur un
 *        bord, volume illimité, sphères englobantes transformées prudentes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkViewVolume() {
    using namespace tinytracks::rendering;
    // Projection orthographique : x dans [-10, 10], y dans [-5, 5], z (profondeur -Z) dans
    // [1, 101], en colonnes.
    ColumnMatrix ortho{};
    ortho[0] = 2.0F / 20.0F;
    ortho[5] = 2.0F / 10.0F;
    ortho[10] = -2.0F / 100.0F;
    ortho[14] = -(101.0F + 1.0F) / 100.0F;
    ortho[15] = 1.0F;
    const ViewVolume volume(ortho);
    require(volume.mayContain({0.0F, 0.0F, -50.0F, 0.1F}) &&
                volume.mayContain({10.4F, 0.0F, -50.0F, 0.5F}) &&
                volume.mayContain({0.0F, -5.2F, -50.0F, 0.3F}),
            "inside or straddling spheres are kept");
    require(!volume.mayContain({10.6F, 0.0F, -50.0F, 0.5F}) &&
                !volume.mayContain({0.0F, 6.0F, -50.0F, 0.5F}) &&
                !volume.mayContain({0.0F, 0.0F, 1.0F, 0.5F}) &&
                !volume.mayContain({0.0F, 0.0F, -102.0F, 0.5F}),
            "spheres beyond a plane are culled");
    require(ViewVolume{}.mayContain({1e6F, 0.0F, 0.0F, 1.0F}) &&
                volume.mayContain({std::nanf(""), 0.0F, 0.0F, 1.0F}),
            "unbounded volume and non finite spheres keep everything");
    const auto box = sphereAroundBox({-1.0F, 0.0F, -2.0F}, {1.0F, 2.0F, 2.0F});
    require(near(box.x, 0.0) && near(box.y, 1.0) && near(box.radius, std::sqrt(6.0), 1e-6),
            "sphere around a box");
    // Rotation d'un quart de tour autour de Y, échelle 2, translation (5, 0, 0).
    ColumnMatrix turn{};
    turn[2] = -2.0F;
    turn[5] = 2.0F;
    turn[8] = 2.0F;
    turn[12] = 5.0F;
    turn[15] = 1.0F;
    const auto placed = transformSphere({1.0F, 0.0F, 0.0F, 1.0F}, turn);
    require(near(placed.x, 5.0, 1e-6) && near(placed.z, -2.0, 1e-6) && placed.radius >= 2.0F &&
                placed.radius < 2.001F,
            "rotated and scaled sphere");
    // Cisaillement : la plus longue colonne (racine de 2) sous-estimerait l'allongement (1,618).
    ColumnMatrix shear{};
    shear[0] = 1.0F;
    shear[4] = 1.0F;
    shear[5] = 1.0F;
    shear[10] = 1.0F;
    shear[15] = 1.0F;
    require(transformSphere({0.0F, 0.0F, 0.0F, 1.0F}, shear).radius >= 1.618F,
            "sheared sphere stays conservative");
    // N1.7 : lumières dont la portée n'atteint pas le volume écartées, ordre des autres gardé.
    std::array<LocalLight, 4> lights{};
    lights[0].position = {30.0, 0.0, -50.0};
    lights[0].range = 5.0F;
    lights[1].position = {0.0, 0.0, -50.0};
    lights[1].range = 2.0F;
    lights[2].position = {12.0, 0.0, -50.0};
    lights[2].range = 3.0F;
    lights[3].position = {-3.0, 1.0, -40.0};
    lights[3].range = 1.0F;
    const auto kept = keepLightsInView(lights, volume);
    require(kept == 3 && near(lights[0].position.x, 0.0) && near(lights[1].position.x, 12.0) &&
                near(lights[2].position.x, -3.0),
            "lights reaching the view kept in order, the others dropped");
    require(keepLightsInView(lights, ViewVolume{}) == lights.size(), "unbounded volume keeps all");
}

/**
 * @brief Vérifie les normales plates d'un triangle, d'un cube indexé et les refus.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkFlatNormals() {
    using tinytracks::rendering::buildFlatTriangles;
    // Sens trigonométrique vu de dessus (+Y) : normale +Y, comme une face avant glTF.
    const std::array<float, 9> triangle{0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 1.0F, 0.0F, 0.0F};
    const auto single = requireValue(buildFlatTriangles(triangle, {}), "single triangle");
    require(single.positions.size() == 9 && single.normals.size() == 9, "one triangle");
    for (std::size_t k = 0; k < 3; ++k) {
        require(near(single.normals[k * 3 + 1], 1.0) && near(single.normals[k * 3], 0.0) &&
                    near(single.normals[k * 3 + 2], 0.0),
                "upward normal on each vertex");
    }
    // Cube unité indexé : 8 sommets partagés, 12 triangles orientés vers l'extérieur.
    const std::array<float, 24> corners{-1, -1, -1, 1, -1, -1, 1, 1, -1, -1, 1, -1,
                                        -1, -1, 1,  1, -1, 1,  1, 1, 1,  -1, 1, 1};
    const std::array<std::uint16_t, 36> indices{0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7,
                                                0, 1, 5, 0, 5, 4, 3, 6, 2, 3, 7, 6,
                                                0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5};
    const auto cube = requireValue(buildFlatTriangles(corners, indices), "cube");
    require(cube.positions.size() == 36 * 3 && cube.normals.size() == 36 * 3, "de-indexed cube");
    for (std::size_t vertex = 0; vertex < 36; ++vertex) {
        const double nx = cube.normals[vertex * 3];
        const double ny = cube.normals[vertex * 3 + 1];
        const double nz = cube.normals[vertex * 3 + 2];
        require(near(nx * nx + ny * ny + nz * nz, 1.0, 1e-6), "unit normal");
        // Normale axiale et sortante : même signe que la coordonnée du sommet sur cet axe.
        const double px = cube.positions[vertex * 3];
        const double py = cube.positions[vertex * 3 + 1];
        const double pz = cube.positions[vertex * 3 + 2];
        require(near(std::abs(nx) + std::abs(ny) + std::abs(nz), 1.0, 1e-6) &&
                    nx * px + ny * py + nz * pz > 0.0,
                "axis-aligned outward normal");
    }
    const std::array<float, 9> degenerate{1, 1, 1, 1, 1, 1, 1, 1, 1};
    const auto flatDegenerate = requireValue(buildFlatTriangles(degenerate, {}), "degenerate");
    require(near(flatDegenerate.normals[1], 1.0) && std::isfinite(flatDegenerate.normals[0]),
            "degenerate triangle gets a finite upward normal");
    const std::array<std::uint16_t, 3> outOfRange{0, 1, 3};
    require(!buildFlatTriangles(triangle, outOfRange), "out-of-range index rejected");
    const std::array<std::uint16_t, 2> partial{0, 1};
    require(!buildFlatTriangles(triangle, partial), "partial triangle rejected");
    const std::array<float, 4> ragged{0, 0, 0, 1};
    require(!buildFlatTriangles(ragged, {}), "ragged positions rejected");
    require(!buildFlatTriangles({}, {}), "empty mesh rejected");
}

/**
 * @brief Extrait le document JSON d'un GLB versionné.
 * @param path Chemin du GLB.
 * @return Document JSON du premier bloc.
 */
nlohmann::json readGlbJson(const std::filesystem::path &path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "GLB readable");
    const std::vector<unsigned char> bytes(std::istreambuf_iterator<char>{stream}, {});
    require(bytes.size() > 20, "GLB header");
    const auto word = [&bytes](std::size_t offset) {
        return static_cast<std::uint32_t>(bytes[offset]) |
               (static_cast<std::uint32_t>(bytes[offset + 1]) << 8U) |
               (static_cast<std::uint32_t>(bytes[offset + 2]) << 16U) |
               (static_cast<std::uint32_t>(bytes[offset + 3]) << 24U);
    };
    const std::size_t length = word(12);
    require(word(0) == 0x46546C67U && 20 + length <= bytes.size(), "GLB magic and JSON chunk");
    return nlohmann::json::parse(bytes.begin() + 20,
                                 bytes.begin() + 20 + static_cast<std::ptrdiff_t>(length));
}

/**
 * @brief Vérifie la relecture des facteurs glTF, leurs valeurs par défaut et les refus.
 * @param models Dossier assets/models contenant les GLB versionnés.
 * @return Aucun (void).
 */
void checkMaterialFactors(const std::filesystem::path &models) {
    using tinytracks::rendering::readMaterialFactors;
    const auto document = nlohmann::json::parse(R"({
        "materials": [
            {"name": "body", "pbrMetallicRoughness": {"metallicFactor": 0.25,
                                                      "roughnessFactor": 0.45}},
            {"name": "light", "emissiveFactor": [1.0, 0.92, 0.7]},
            {"name": "tie", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1]}},
            {}
        ]
    })");
    const auto factors = requireValue(readMaterialFactors(document), "factors");
    require(factors.size() == 4, "one entry per material");
    require(near(factors[0].metallic, 0.25) && near(factors[0].roughness, 0.45),
            "explicit factors");
    require(near(factors[1].metallic, 1.0) && near(factors[1].roughness, 1.0) &&
                near(factors[1].emissive[1], 0.92) && near(factors[1].emissive[2], 0.7),
            "glTF defaults and emissive");
    require(near(factors[2].metallic, 1.0), "named material with defaults");
    require(near(factors[3].emissive[0], 0.0), "empty material");
    require(requireValue(readMaterialFactors(nlohmann::json::object()), "none").empty(),
            "no materials");
    for (const char *bad :
         {R"({"materials": [{"pbrMetallicRoughness": {"metallicFactor": 1.5}}]})",
          R"({"materials": [{"pbrMetallicRoughness": {"roughnessFactor": "0.5"}}]})",
          R"({"materials": [{"emissiveFactor": [1, 1]}]})",
          R"({"materials": [{"emissiveFactor": [1, -0.1, 0]}]})", R"({"materials": {}})",
          R"({"materials": [3]})", R"({"materials": [{"name": 4}]})"}) {
        require(!readMaterialFactors(nlohmann::json::parse(bad)), "invalid factors rejected");
    }
    // GLB versionnés : phares émissifs et métal de la locomotive, traverses des rails.
    const auto loco = requireValue(readMaterialFactors(readGlbJson(models / "loco_diesel.glb")),
                                   "locomotive factors");
    const auto materials = readGlbJson(models / "loco_diesel.glb")["materials"];
    bool light = false;
    bool metal = false;
    for (std::size_t index = 0; index < loco.size(); ++index) {
        const auto name = materials[index].value("name", std::string());
        light = light || (name == "light" && near(loco[index].emissive[1], 0.92, 1e-6));
        metal = metal || (name == "metal" && near(loco[index].metallic, 0.6, 1e-6) &&
                          near(loco[index].roughness, 0.35, 1e-6));
    }
    require(light && metal, "locomotive light and metal factors");
    // Locomotive à vapeur (N2.1) : phare émissif et laiton métallique.
    const auto steamDocument = readGlbJson(models / "loco_steam.glb");
    const auto steam = requireValue(readMaterialFactors(steamDocument), "steam factors");
    bool steamLight = false;
    bool brass = false;
    for (std::size_t index = 0; index < steam.size(); ++index) {
        const auto name = steamDocument["materials"][index].value("name", std::string());
        steamLight = steamLight || (name == "light" && near(steam[index].emissive[1], 0.92, 1e-6));
        brass = brass || (name == "brass" && near(steam[index].metallic, 0.7, 1e-6) &&
                          near(steam[index].roughness, 0.3, 1e-6));
    }
    require(steamLight && brass, "steam locomotive light and brass factors");
    const auto straight =
        requireValue(readMaterialFactors(readGlbJson(models / "straight.glb")), "straight factors");
    require(straight.size() == 3 && near(straight[2].metallic, 0.65, 1e-6),
            "rail tie, chair and rail factors");
}

/** @brief Attente d'ombrage pour un GLB versionné. */
struct NormalExpectation {
    /** @brief Nom du fichier dans assets/models. */
    const char *file;
    /** @brief Vrai si toutes les primitives sont à ombrage plat (matériel roulant). */
    bool allFaceted;
};

/**
 * @brief Vérifie que les GLB générés exportent leurs normales et leurs arêtes vives.
 *
 * Toute primitive porte l'attribut NORMAL ; celles à ombrage plat (tout le matériel roulant,
 * les arbres de N4.1, traverses et patins des rails) ont des sommets propres à chaque triangle,
 * donc autant de sommets que d'indices.
 * @param models Dossier assets/models contenant les GLB versionnés.
 * @return Aucun (void).
 */
void checkExportedNormals(const std::filesystem::path &models) {
    constexpr NormalExpectation kFiles[] = {{"loco_diesel.glb", true},
                                            {"wagon_container.glb", true},
                                            {"wagon_open.glb", true},
                                            {"bogie.glb", true},
                                            {"wheelset.glb", true},
                                            {"straight.glb", false},
                                            {"curve_r40.glb", false},
                                            {"crossing_90.glb", false},
                                            {"turnout_r40_left.glb", false},
                                            {"turnout_r40_right_animated.glb", false},
                                            {"loco_steam.glb", true},
                                            {"steam_tender.glb", true},
                                            {"steam_driver_wheelset.glb", true},
                                            {"steam_pony_wheelset.glb", true},
                                            {"steam_tender_wheelset.glb", true},
                                            {"steam_coupling_rod.glb", true},
                                            {"steam_connecting_rod.glb", true},
                                            {"steam_crosshead.glb", true},
                                            {"steam_return_crank.glb", true},
                                            {"steam_eccentric_rod.glb", true},
                                            {"steam_valve_rod.glb", true},
                                            {"wagon_tank.glb", true},
                                            {"wagon_coal.glb", true},
                                            {"coach_passenger.glb", true},
                                            {"tree_oak_a_wood.glb", true},
                                            {"tree_oak_b_leaves.glb", true},
                                            {"tree_birch_c_wood.glb", true},
                                            {"tree_fruit_b_blossom.glb", true},
                                            {"tree_fruit_c_fruit.glb", true},
                                            {"tree_fir_a_snow.glb", true},
                                            {"tree_umbrella_pine_b_leaves.glb", true},
                                            {"tree_bush_c_fruit.glb", true},
                                            {"tree_leaf_carpet.glb", true},
                                            {"decor_tree_random.glb", true}};
    for (const auto &expectation : kFiles) {
        const auto document = readGlbJson(models / expectation.file);
        bool sawFacetedTie = expectation.allFaceted;
        for (const auto &mesh : document.at("meshes")) {
            for (const auto &primitive : mesh.at("primitives")) {
                const auto &attributes = primitive.at("attributes");
                require(attributes.contains("NORMAL"), expectation.file);
                const auto name = document.at("materials")
                                      .at(primitive.at("material").get<std::size_t>())
                                      .value("name", std::string());
                const bool faceted = expectation.allFaceted || name == "tie" || name == "chair";
                if (!faceted) {
                    continue;
                }
                const auto &accessors = document.at("accessors");
                const auto vertices =
                    accessors.at(attributes.at("POSITION").get<std::size_t>()).at("count");
                const auto indices =
                    accessors.at(primitive.at("indices").get<std::size_t>()).at("count");
                require(vertices == indices, "faceted primitive has one vertex per corner");
                sawFacetedTie = sawFacetedTie || name == "tie";
            }
        }
        require(sawFacetedTie, "rail model has faceted ties");
    }
}

/**
 * @brief Vérifie le mélange des poses : détection des maillages mobiles, interpolation des
 *        positions et normales renormalisées, bornes et tailles incohérentes.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void checkVertexBlend() {
    using namespace tinytracks::rendering;
    const std::vector<float> from{0.0F, 0.0F, 0.0F, 1.0F, 2.0F, 3.0F};
    const std::vector<float> to{1.0F, 0.0F, -1.0F, 1.0F, 2.0F, 3.0F};
    require(posesDiffer(from, to) && !posesDiffer(from, from), "mobile mesh detection");
    require(!posesDiffer(from, std::vector<float>{0.0F}), "size mismatch is not a mobile mesh");
    std::vector<float> out(6);
    require(blendPositions(from, to, 0.25, out) && near(out[0], 0.25) && near(out[2], -0.25) &&
                near(out[4], 2.0),
            "positions interpolated");
    require(blendPositions(from, to, 3.0, out) && near(out[0], 1.0), "blend clamped to 1");
    require(blendPositions(from, to, -1.0, out) && near(out[0], 0.0), "blend clamped to 0");
    std::vector<float> wrong(3);
    require(!blendPositions(from, to, 0.5, wrong), "size mismatch refused");
    const std::vector<float> up{0.0F, 1.0F, 0.0F, 1.0F, 0.0F, 0.0F};
    const std::vector<float> side{1.0F, 0.0F, 0.0F, -1.0F, 0.0F, 0.0F};
    require(blendNormals(up, side, 0.5, out), "normals interpolated");
    require(near(out[0], std::sqrt(0.5), 1e-6) && near(out[1], std::sqrt(0.5), 1e-6),
            "blended normal renormalised");
    require(near(out[3], 1.0) || near(out[3], -1.0), "opposite normals keep a unit normal");
    require(blendNormals(up, side, 0.0, out) && near(out[1], 1.0), "normal at the first pose");
}

/**
 * @brief Vérifie que les deux poses statiques de chaque aiguillage ont la même structure
 *        (mêmes maillages, mêmes nombres de sommets et d'indices), condition du mélange.
 * @param models Dossier assets/models contenant les GLB versionnés.
 * @return Aucun (void).
 */
void checkTurnoutPoses(const std::filesystem::path &models) {
    for (const auto *hand : {"left", "right"}) {
        const std::string stem = std::string("turnout_r40_") + hand;
        const auto straight = readGlbJson(models / (stem + ".glb"));
        const auto diverging = readGlbJson(models / (stem + "_diverging.glb"));
        const auto &meshesA = straight.at("meshes");
        const auto &meshesB = diverging.at("meshes");
        require(meshesA.size() == meshesB.size(), "same mesh count in both poses");
        std::size_t moving = 0;
        for (std::size_t index = 0; index < meshesA.size(); ++index) {
            const auto &primitivesA = meshesA.at(index).at("primitives");
            const auto &primitivesB = meshesB.at(index).at("primitives");
            require(primitivesA.size() == primitivesB.size(), "same primitives");
            for (std::size_t primitive = 0; primitive < primitivesA.size(); ++primitive) {
                const auto &a = primitivesA.at(primitive);
                const auto &b = primitivesB.at(primitive);
                const auto count = [](const nlohmann::json &document, const nlohmann::json &item,
                                      const char *attribute) {
                    const auto accessor =
                        attribute == nullptr
                            ? item.at("indices").get<std::size_t>()
                            : item.at("attributes").at(attribute).get<std::size_t>();
                    return document.at("accessors").at(accessor).at("count").get<std::size_t>();
                };
                require(count(straight, a, "POSITION") == count(diverging, b, "POSITION") &&
                            count(straight, a, nullptr) == count(diverging, b, nullptr),
                        "same vertex and index counts in both poses");
                const auto bounds = [](const nlohmann::json &document, const nlohmann::json &item) {
                    const auto &accessor =
                        document.at("accessors")
                            .at(item.at("attributes").at("POSITION").get<std::size_t>());
                    return std::pair{accessor.at("min"), accessor.at("max")};
                };
                if (bounds(straight, a) != bounds(diverging, b)) {
                    ++moving;
                }
            }
        }
        // Lames, tringle et levier : au moins trois maillages bougent (une lame peut garder sa
        // boîte englobante), le reste de la pièce est identique.
        require(moving >= 3 && moving <= 4, "only the mechanism differs between the poses");
    }
}

} // namespace

/**
 * @brief Exécute la recette de la logique du rendu « jouet ».
 * @param argc Nombre d'arguments.
 * @param argv Dossier assets/models en premier argument.
 * @return Zéro si toutes les vérifications passent.
 */
int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "Usage: toy_render_logic_test assets/models\n";
        return 2;
    }
    try {
        checkAmbiences();
        checkDayCycle();
        checkNightLights();
        checkContemplation();
        checkOverviewFraming();
        checkCameraGlide();
        checkOnboardCamera();
        checkChaseCamera();
        checkCameraReturn();
        checkZoomTowardPointer();
        checkQuality();
        checkShadowFit();
        checkFlatNormals();
        checkPalette();
        checkInstancePacking();
        checkViewVolume();
        checkMaterialFactors(argv[1]);
        checkExportedNormals(argv[1]);
        checkVertexBlend();
        checkTurnoutPoses(argv[1]);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "toy render logic: ok\n";
    return 0;
}
