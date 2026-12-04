/**
 * @file edit_feedback.cpp
 * @brief Implémente les animations de l'édition et leur traduction en vues pour le renderer.
 */
#include "app/edit_feedback.hpp"

#include "railway/rail_catalog.hpp"
#include "railway/route_geometry.hpp"
#include "railway/turnout_board.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

/** @brief Tour complet, en radians. */
constexpr double kFullTurn{2.0 * std::numbers::pi};
/** @brief Écart en deçà duquel un ressort de position ou d'angle est considéré au repos. */
constexpr double kSettleTolerance{0.01};

/**
 * @brief Tourne un point d'un angle continu, avec la convention de rotateRailPoint.
 * @param point Point relatif au centre de rotation.
 * @param angle Angle horaire en radians.
 * @return Point tourné.
 */
tinytracks::railway::RailPoint rotateBy(tinytracks::railway::RailPoint point,
                                        double angle) noexcept {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {point.x * c - point.z * s, point.x * s + point.z * c};
}

/**
 * @brief Donne le pivot d'une pose, en unités du monde.
 * @param pose Pose quantifiée.
 * @return Point X/Z du pivot.
 */
tinytracks::railway::RailPoint pivotOf(tinytracks::railway::RailPose pose) noexcept {
    return {static_cast<double>(pose.x) / tinytracks::railway::kPoseScale,
            static_cast<double>(pose.z) / tinytracks::railway::kPoseScale};
}

/**
 * @brief Construit la clé d'aimantation de l'aperçu : port visé et variante affichée.
 * @param editor État d'édition de l'image.
 * @return Clé vide en pose libre ; change dès que le port ou la variante change.
 */
std::string magnetKey(const tinytracks::editor::EditorController &editor) {
    const auto port = editor.magnetPort();
    if (!port) {
        return {};
    }
    return std::to_string(port->reference.rail.value) + '/' + port->reference.port + '/' +
           std::to_string(editor.magnetVariant());
}

/**
 * @brief Construit la clé d'aimantation du groupe en main : ports raccordés et rotation.
 * @param editor État d'édition de l'image.
 * @return Clé vide en pose libre ; change dès que la paire aimantée change.
 */
std::string liftSnapKey(const tinytracks::editor::EditorController &editor) {
    const auto snap = editor.moveSnap();
    if (!snap) {
        return {};
    }
    return std::to_string(snap->groupPort.rail.value) + '/' + snap->groupPort.port + '>' +
           std::to_string(snap->target.reference.rail.value) + '/' + snap->target.reference.port +
           '/' + std::to_string(editor.moveRotation());
}

/**
 * @brief Borne la durée d'une image pour les animations.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Durée finie dans [0, kMaxAnimationStep].
 */
double animationStep(double seconds) noexcept {
    return std::isfinite(seconds) && seconds > 0.0
               ? std::min(seconds, tinytracks::ui::kMaxAnimationStep)
               : 0.0;
}

} // namespace

/** @brief Orchestration commune du socle applicatif. */
namespace tinytracks::app {

/**
 * @brief Calcule le centre de l'empreinte d'une pièce posée.
 * @param catalog Catalogue des pièces.
 * @param rail Instance ou aperçu.
 * @return Centre X/Z en unités du monde ; le pivot si le type est inconnu.
 */
railway::RailPoint railCenter(const railway::RailCatalog &catalog,
                              const railway::PlacedRail &rail) {
    const auto *piece = railway::findCatalogPiece(catalog, rail.type.value);
    if (piece == nullptr) {
        return pivotOf(rail.pose);
    }
    return railway::footprintCenter(*piece, rail.pose);
}

/**
 * @brief Calcule la hauteur de la voie d'une pièce posée à l'aplomb d'un point.
 * @param catalog Catalogue des pièces.
 * @param rail Instance posée.
 * @param point Point X/Z en unités du monde.
 * @return Hauteur Y en unités du monde.
 */
double railHeight(const railway::RailCatalog &catalog, const railway::PlacedRail &rail,
                  railway::RailPoint point) {
    const auto *piece = railway::findCatalogPiece(catalog, rail.type.value);
    if (piece == nullptr) {
        return railway::plateHeight(static_cast<double>(rail.pose.altitude));
    }
    return railway::trackHeightAt(*piece, rail.pose, point);
}

/**
 * @brief Oublie toutes les animations attachées aux pièces du circuit en cours.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditFeedback::reset() noexcept {
    previewAngleValid_ = false;
    previewMagnetKey_.clear();
    previewGlide_ = false;
    previewVisible_ = false;
    pulses_.clear();
    portHints_.clear();
    animationSeconds_ = 0.0;
    clearLift();
    shakeTimers_.clear();
    shakes_.clear();
    winkTimer_.reset();
    winkRails_.clear();
    winks_.clear();
    hoveredLever_.reset();
    leverCues_.clear();
    turnoutViews_.clear();
}

/**
 * @brief Démarre le rebond et éventuellement l'anneau d'une pièce qui vient d'être posée.
 * @param editor Circuit courant.
 * @param placed Instance posée ou déplacée.
 * @param ringPoint Centre de l'anneau ; à défaut, le centre de la pièce.
 * @param showRing Vrai si cette pièce dessine l'anneau du « clac ».
 * @return Aucun (void).
 */
void EditFeedback::startPlacementPulse(const editor::EditorController &editor,
                                       core::InstanceId placed,
                                       std::optional<railway::RailPoint> ringPoint, bool showRing) {
    constexpr std::size_t kMaxPulses{64};
    const auto *rail = editor.railList().find(placed);
    if (rail == nullptr) {
        return;
    }
    const auto center = railCenter(editor.catalog(), *rail);
    const auto ring = ringPoint.value_or(center);
    if (pulses_.size() >= kMaxPulses) {
        pulses_.erase(pulses_.begin());
    }
    pulses_.push_back({placed, ui::theme::kPlaceBounceScale, center.x, center.z, ring.x, ring.z,
                       0.0, showRing, railway::plateHeight(rail->pose.altitude)});
}

/**
 * @brief Démarre (ou relance) la secousse d'une pièce.
 * @param rail Instance à secouer.
 * @return Aucun (void).
 */
void EditFeedback::startShake(core::InstanceId rail) {
    const auto found = std::ranges::find(shakeTimers_, rail, &ShakeTimer::rail);
    if (found != shakeTimers_.end()) {
        found->elapsed = 0.0;
        return;
    }
    shakeTimers_.push_back({rail, 0.0});
}

/**
 * @brief Secoue le fantôme du collage.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditFeedback::shakeGhost() noexcept {
    ghostShake_ = 0.0;
}

/**
 * @brief Démarre le clin d'œil des pièces copiées.
 * @param copied Pièces copiées.
 * @return Aucun (void).
 */
void EditFeedback::startWink(std::span<const core::InstanceId> copied) {
    winkRails_.assign(copied.begin(), copied.end());
    winkTimer_ = 0.0;
}

/**
 * @brief Prépare l'affichage du groupe soulevé ou pris en main pour un collage.
 * @param editor Éditeur dont le groupe en main vient de commencer.
 * @param appearAt Position initiale affichée du point saisi, ou le point saisi lui-même.
 * @param glide Vrai pour que le groupe rejoigne le pointeur en glissant.
 * @return Aucun (void).
 */
void EditFeedback::startLift(const editor::EditorController &editor,
                             std::optional<railway::RailPoint> appearAt, bool glide) {
    liftOrigin_.assign(editor.moveOrigin().begin(), editor.moveOrigin().end());
    liftAnchor_ = editor.moveGrab();
    const auto start = appearAt.value_or(liftAnchor_);
    liftX_ = {start.x, 0.0};
    liftZ_ = {start.z, 0.0};
    liftGhost_ = editor.pasting();
    ghostShake_.reset();
    ghostShakeOffset_ = {};
    liftAngle_ = {0.0, 0.0};
    liftHeight_ = {0.0, 0.0};
    liftScale_ = {1.0, 0.0};
    liftReturning_ = false;
    liftGlide_ = glide;
    liftSnapKey_.clear();
    liftAllowed_ = true;
    railway::RailPoint sum;
    for (const auto &rail : liftOrigin_) {
        const auto center = railCenter(editor.catalog(), rail);
        sum.x += center.x;
        sum.z += center.z;
    }
    const auto count = static_cast<double>(std::max<std::size_t>(liftOrigin_.size(), 1));
    liftOriginCenter_ = {sum.x / count, sum.z / count};
    // Travées du groupe en main : ses ports d'about sont ceux du groupe seul, rigide.
    liftDecks_ = railway::computeBridgeLayout(editor.catalog(), liftOrigin_).decks;
}

/**
 * @brief Ramène en douceur le groupe affiché à sa place d'origine.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditFeedback::returnLift() noexcept {
    liftReturning_ = true;
}

/**
 * @brief Oublie l'affichage du groupe soulevé, posé à sa nouvelle place.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditFeedback::dropLift() noexcept {
    clearLift();
}

/**
 * @brief Reprend un instant le fantôme au ras du sol après une copie posée.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditFeedback::stampGhost() noexcept {
    liftHeight_ = {0.0, 0.0};
    liftScale_ = {1.0, 0.0};
}

/**
 * @brief Donne le centre affiché du groupe en main.
 * @param none Aucun paramètre.
 * @return Centre X/Z en unités du monde.
 */
railway::RailPoint EditFeedback::liftCenter() const noexcept {
    return liftCenter_;
}

/**
 * @brief Expose les pièces en main à leurs poses animées.
 * @param none Aucun paramètre.
 * @return Vue valable jusqu'à la prochaine image.
 */
std::span<const rendering::LiftedRail> EditFeedback::lifted() const noexcept {
    return lifted_;
}

/**
 * @brief Donne le temps réel cumulé des animations.
 * @param none Aucun paramètre.
 * @return Temps en secondes.
 */
double EditFeedback::animationSeconds() const noexcept {
    return animationSeconds_;
}

/**
 * @brief Désigne le levier survolé à cette image.
 * @param rail Aiguillage dont le levier est sous le pointeur, ou absence.
 * @return Aucun (void).
 */
void EditFeedback::hoverLever(std::optional<core::InstanceId> rail) {
    hoveredLever_ = rail;
}

/**
 * @brief Fait luire le levier d'un aiguillage qui refuse de basculer.
 * @param rail Aiguillage concerné.
 * @param shake Vrai pour faire trembler le levier.
 * @return Aucun (void).
 */
void EditFeedback::refuseLever(core::InstanceId rail, bool shake) {
    auto &cue = leverCue(rail);
    cue.refusal = 0.0;
    cue.shake = shake;
}

/**
 * @brief Fait avancer toutes les animations de l'image.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param editor Circuit et état d'édition de l'image.
 * @param camera Caméra de l'image.
 * @param turnouts Position des lames des aiguillages.
 * @return Aucun (void).
 */
void EditFeedback::update(double seconds, const editor::EditorController &editor,
                          const rendering::CameraController &camera,
                          const railway::TurnoutBoard &turnouts) {
    updatePreviewAngle(seconds, editor);
    updatePreviewMotion(seconds, editor);
    updatePlacementPulses(seconds);
    // Les secousses précèdent le groupe en main : celle du fantôme s'y applique aussitôt.
    updateShakes(seconds, camera);
    updateLiftMotion(seconds, editor);
    updateWinks(seconds, editor);
    updateLeverCues(seconds, editor, turnouts);
}

/**
 * @brief Fait suivre à l'angle affiché de l'aperçu le cap de sa pose.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param editor État d'édition de l'image.
 * @return Aucun (void).
 */
void EditFeedback::updatePreviewAngle(double seconds, const editor::EditorController &editor) {
    const auto &preview = editor.preview();
    if (!preview) {
        previewAngleValid_ = false;
        return;
    }
    double target = preview->pose.heading * kFullTurn / railway::kHeadingCount;
    if (!previewAngleValid_) {
        previewAngle_ = {target, 0.0};
        previewAngleValid_ = true;
        return;
    }
    target += kFullTurn * std::round((previewAngle_.value - target) / kFullTurn);
    ui::advanceSpring(previewAngle_, target, ui::theme::kSpringStiffness, ui::theme::kSpringDamping,
                      seconds);
}

/**
 * @brief Anime la position et l'échelle de l'aperçu et prépare les ports à signaler.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param editor État d'édition de l'image.
 * @return Aucun (void).
 */
void EditFeedback::updatePreviewMotion(double seconds, const editor::EditorController &editor) {
    animationSeconds_ += animationStep(seconds);
    portHints_.clear();
    std::optional<railway::FreePort> magnet = editor.magnetPort();
    if (editor.moving() || editor.pasting()) {
        const auto snap = editor.moveSnap();
        magnet = snap ? std::optional<railway::FreePort>{snap->target} : std::nullopt;
    }
    for (const auto &port : editor.nearbyFreePorts()) {
        const bool aimed = magnet && magnet->reference.rail == port.reference.rail &&
                           magnet->reference.port == port.reference.port;
        portHints_.push_back({port.geometry.point.x, port.geometry.point.z, aimed,
                              railway::plateHeight(port.geometry.altitude)});
    }
    const auto &preview = editor.preview();
    const auto key = magnetKey(editor);
    const bool changed = key != previewMagnetKey_;
    previewMagnetKey_ = key;
    if (!preview) {
        previewVisible_ = false;
        previewGlide_ = false;
        previewScale_ = {1.0, 0.0};
        return;
    }
    const auto pivot = pivotOf(preview->pose);
    const auto center = railCenter(editor.catalog(), *preview);
    previewCenterOffset_ = {center.x - pivot.x, center.z - pivot.z};
    // Un aperçu qui vient d'apparaître se place directement, sans glisser depuis l'ancien.
    const bool appeared = !previewVisible_;
    previewVisible_ = true;
    if (appeared || (changed && key.empty())) {
        previewGlide_ = false;
    } else if (changed) {
        previewGlide_ = true;
        previewScale_ = {ui::theme::kMagnetBounceScale, 0.0};
    }
    if (previewGlide_) {
        ui::advanceSpring(previewX_, pivot.x, ui::theme::kSpringStiffness,
                          ui::theme::kSpringDamping, seconds);
        ui::advanceSpring(previewZ_, pivot.z, ui::theme::kSpringStiffness,
                          ui::theme::kSpringDamping, seconds);
        previewGlide_ = !ui::isSpringSettled(previewX_, pivot.x, kSettleTolerance) ||
                        !ui::isSpringSettled(previewZ_, pivot.z, kSettleTolerance);
    }
    if (!previewGlide_) {
        previewX_ = {pivot.x, 0.0};
        previewZ_ = {pivot.z, 0.0};
    }
    ui::advanceSpring(previewScale_, 1.0, ui::theme::kSpringStiffness, ui::theme::kSpringDamping,
                      seconds);
}

/**
 * @brief Fait avancer les rebonds de pose et retire ceux qui sont terminés.
 * @param seconds Durée réelle de l'image, en secondes.
 * @return Aucun (void).
 */
void EditFeedback::updatePlacementPulses(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return;
    }
    const double step = animationStep(seconds) / ui::theme::kPlaceBounceSeconds;
    for (auto &pulse : pulses_) {
        pulse.progress = std::min(1.0, pulse.progress + step);
        // easeOutBack dépasse 1 puis y revient : l'échelle part de kPlaceBounceScale, passe
        // brièvement sous 1 puis se pose à 1, comme une pièce qui s'enclenche.
        const double overshoot = 1.0 - ui::easeOutBack(pulse.progress);
        pulse.scale = 1.0 + (ui::theme::kPlaceBounceScale - 1.0) * overshoot;
    }
    std::erase_if(pulses_,
                  [](const rendering::PlacementPulse &pulse) { return pulse.progress >= 1.0; });
}

/**
 * @brief Fait avancer les secousses.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param camera Caméra, dont l'axe horizontal de l'écran.
 * @return Aucun (void).
 */
void EditFeedback::updateShakes(double seconds, const rendering::CameraController &camera) {
    const double step = animationStep(seconds);
    for (auto &timer : shakeTimers_) {
        timer.elapsed += step;
    }
    std::erase_if(shakeTimers_, [](const ShakeTimer &timer) {
        return timer.elapsed >= ui::theme::kShakeSeconds;
    });
    shakes_.clear();
    const auto right = camera.screenRight();
    const auto offsetAt = [](double elapsed) {
        const double progress = elapsed / ui::theme::kShakeSeconds;
        return ui::theme::kShakeAmplitude * (1.0 - progress) *
               std::sin(2.0 * std::numbers::pi * ui::theme::kShakeCycles * progress);
    };
    for (const auto &timer : shakeTimers_) {
        const double offset = offsetAt(timer.elapsed);
        const double glow = 1.0 - timer.elapsed / ui::theme::kShakeSeconds;
        shakes_.push_back({timer.rail, right.x * offset, right.z * offset, glow * glow});
    }
    ghostShakeOffset_ = {};
    if (ghostShake_) {
        *ghostShake_ += step;
        if (*ghostShake_ >= ui::theme::kShakeSeconds) {
            ghostShake_.reset();
        } else {
            const double offset = offsetAt(*ghostShake_);
            ghostShakeOffset_ = {right.x * offset, right.z * offset};
        }
    }
}

/**
 * @brief Anime le groupe soulevé ou le fantôme du collage.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param editor État d'édition de l'image.
 * @return Aucun (void).
 */
void EditFeedback::updateLiftMotion(double seconds, const editor::EditorController &editor) {
    if (liftOrigin_.empty()) {
        return;
    }
    double targetX = liftAnchor_.x;
    double targetZ = liftAnchor_.z;
    double targetAngle = 0.0;
    double targetHeight = 0.0;
    double targetScale = 1.0;
    const auto group = editor.moveGroup();
    const bool holding = editor.moving() || editor.pasting();
    if (holding && liftGhost_ == editor.pasting() && group.size() == liftOrigin_.size()) {
        const auto &origin = liftOrigin_.front();
        const auto &current = group.front();
        const unsigned steps =
            (current.pose.heading + railway::kHeadingCount - origin.pose.heading) %
            railway::kHeadingCount;
        targetAngle = steps * kFullTurn / railway::kHeadingCount;
        const auto originPivot = pivotOf(origin.pose);
        const auto offset =
            rotateBy({liftAnchor_.x - originPivot.x, liftAnchor_.z - originPivot.z}, targetAngle);
        const auto currentPivot = pivotOf(current.pose);
        targetX = currentPivot.x + offset.x;
        targetZ = currentPivot.z + offset.z;
        targetHeight = ui::theme::kLiftHeight;
        targetScale = ui::theme::kLiftScale;
        liftAllowed_ = editor.moveAllowed();
        // Une nouvelle aimantation fait glisser le groupe ; en pose libre il suit le pointeur.
        const auto key = liftSnapKey(editor);
        if (key != liftSnapKey_) {
            liftGlide_ = !key.empty();
            if (liftGlide_) {
                liftScale_.value = ui::theme::kLiftScale * ui::theme::kMagnetBounceScale;
            }
            liftSnapKey_ = key;
        }
    } else if (liftReturning_) {
        liftGlide_ = true;
        liftAllowed_ = true;
    } else {
        clearLift();
        return;
    }
    // L'angle visé est ramené au tour le plus proche : rotation par le plus court chemin.
    targetAngle += kFullTurn * std::round((liftAngle_.value - targetAngle) / kFullTurn);
    // Le retour à l'origine est amorti sans rebond : la pièce se repose en douceur.
    const double damping =
        liftReturning_ ? ui::theme::kReturnSpringDamping : ui::theme::kSpringDamping;
    ui::advanceSpring(liftAngle_, targetAngle, ui::theme::kSpringStiffness, damping, seconds);
    ui::advanceSpring(liftHeight_, targetHeight, ui::theme::kSpringStiffness, damping, seconds);
    ui::advanceSpring(liftScale_, targetScale, ui::theme::kSpringStiffness, damping, seconds);
    if (liftGlide_) {
        ui::advanceSpring(liftX_, targetX, ui::theme::kSpringStiffness, damping, seconds);
        ui::advanceSpring(liftZ_, targetZ, ui::theme::kSpringStiffness, damping, seconds);
        const bool settled = ui::isSpringSettled(liftX_, targetX, kSettleTolerance) &&
                             ui::isSpringSettled(liftZ_, targetZ, kSettleTolerance);
        if (settled && !liftReturning_) {
            liftGlide_ = false;
        }
    } else {
        liftX_ = {targetX, 0.0};
        liftZ_ = {targetZ, 0.0};
    }
    if (liftReturning_ && ui::isSpringSettled(liftX_, targetX, kSettleTolerance) &&
        ui::isSpringSettled(liftZ_, targetZ, kSettleTolerance) &&
        ui::isSpringSettled(liftAngle_, targetAngle, kSettleTolerance) &&
        ui::isSpringSettled(liftHeight_, 0.0, kSettleTolerance * 0.5)) {
        clearLift();
        return;
    }
    lifted_.clear();
    // La secousse d'un collage refusé décale tout le fantôme, sans toucher à son suivi.
    const double shiftX = liftX_.value + ghostShakeOffset_.x;
    const double shiftZ = liftZ_.value + ghostShakeOffset_.z;
    for (const auto &rail : liftOrigin_) {
        const auto pivot = pivotOf(rail.pose);
        const auto turned =
            rotateBy({pivot.x - liftAnchor_.x, pivot.z - liftAnchor_.z}, liftAngle_.value);
        lifted_.push_back(
            {rail, shiftX + turned.x, shiftZ + turned.z,
             rail.pose.heading * kFullTurn / railway::kHeadingCount + liftAngle_.value});
    }
    const auto center =
        rotateBy({liftOriginCenter_.x - liftAnchor_.x, liftOriginCenter_.z - liftAnchor_.z},
                 liftAngle_.value);
    liftCenter_ = {shiftX + center.x, shiftZ + center.z};
}

/**
 * @brief Fait avancer le clin d'œil de copie.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param editor Circuit courant.
 * @return Aucun (void).
 */
void EditFeedback::updateWinks(double seconds, const editor::EditorController &editor) {
    winks_.clear();
    if (!winkTimer_) {
        return;
    }
    *winkTimer_ += animationStep(seconds);
    const double progress = *winkTimer_ / ui::theme::kWinkSeconds;
    if (progress >= 1.0) {
        winkTimer_.reset();
        winkRails_.clear();
        return;
    }
    const double wave = std::sin(std::numbers::pi * ui::theme::kWinkFlashes * progress);
    const double amount = wave * wave;
    for (const auto id : winkRails_) {
        const auto *rail = editor.railList().find(id);
        if (rail == nullptr) {
            continue;
        }
        const auto center = railCenter(editor.catalog(), *rail);
        winks_.push_back({id, amount, center.x, center.z});
    }
}

/**
 * @brief Retourne les repères du levier d'un aiguillage, créés au besoin.
 * @param rail Aiguillage concerné.
 * @return Référence valable jusqu'à la prochaine modification de leverCues_.
 */
LeverCue &EditFeedback::leverCue(core::InstanceId rail) {
    const auto found = std::ranges::find(leverCues_, rail, &LeverCue::rail);
    if (found != leverCues_.end()) {
        return *found;
    }
    return leverCues_.emplace_back(LeverCue{rail, 0.0, std::nullopt, false});
}

/**
 * @brief Fait avancer le survol et les refus des leviers, puis prépare la vue des aiguillages.
 * @param seconds Durée réelle de l'image, en secondes.
 * @param editor Circuit courant.
 * @param turnouts Position des lames des aiguillages.
 * @return Aucun (void).
 */
void EditFeedback::updateLeverCues(double seconds, const editor::EditorController &editor,
                                   const railway::TurnoutBoard &turnouts) {
    const double elapsed = animationStep(seconds);
    if (hoveredLever_) {
        static_cast<void>(leverCue(*hoveredLever_));
    }
    for (auto &cue : leverCues_) {
        const double target = hoveredLever_ && *hoveredLever_ == cue.rail ? 1.0 : 0.0;
        const double step = elapsed / ui::theme::kLeverHoverSeconds;
        cue.hover = target > cue.hover ? std::min(target, cue.hover + step)
                                       : std::max(target, cue.hover - step);
        if (cue.refusal) {
            *cue.refusal += elapsed;
            if (*cue.refusal >= ui::theme::kLeverRefusalSeconds) {
                cue.refusal.reset();
            }
        }
    }
    std::erase_if(leverCues_, [this, &editor](const LeverCue &cue) {
        const bool hovered = hoveredLever_ && *hoveredLever_ == cue.rail;
        return (cue.hover <= 0.0 && !cue.refusal && !hovered) ||
               editor.railList().find(cue.rail) == nullptr;
    });
    turnoutViews_.clear();
    for (const auto &rail : editor.rails()) {
        const auto *piece = railway::findCatalogPiece(editor.catalog(), rail.type.value);
        if (piece == nullptr) {
            continue;
        }
        const auto lever = railway::turnoutLeverPoint(*piece, rail.pose);
        if (!lever) {
            continue;
        }
        rendering::TurnoutView view{rail.id,
                                    turnouts.blend(rail.id),
                                    lever->x,
                                    lever->z,
                                    0.0,
                                    0.0,
                                    railway::plateHeight(rail.pose.altitude),
                                    turnouts.blendRight(rail.id),
                                    turnouts.blendFar(rail.id)};
        const auto cue = std::ranges::find(leverCues_, rail.id, &LeverCue::rail);
        if (cue != leverCues_.end()) {
            view.hover = cue->hover;
            if (cue->refusal) {
                const double progress = *cue->refusal / ui::theme::kLeverRefusalSeconds;
                view.refusal = 1.0 - progress;
                // À-coups du levier vers l'autre position, qui reviennent toujours contre la
                // butée : le mécanisme « résiste » sans jamais la dépasser.
                if (cue->shake) {
                    const double wiggle =
                        ui::theme::kLeverWiggleAmount * (1.0 - progress) *
                        std::abs(
                            std::sin(std::numbers::pi * ui::theme::kLeverWiggleCycles * progress));
                    if (view.right >= 0.5) {
                        // Position droite d'un aiguillage triple : à-coups vers le centre.
                        view.right = std::clamp(view.right - wiggle, 0.0, 1.0);
                    } else {
                        view.blend = std::clamp(
                            view.blend < 0.5 ? view.blend + wiggle : view.blend - wiggle, 0.0, 1.0);
                    }
                }
            }
        }
        turnoutViews_.push_back(view);
    }
}

/**
 * @brief Oublie l'affichage du groupe soulevé et la secousse du fantôme.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void EditFeedback::clearLift() noexcept {
    liftOrigin_.clear();
    lifted_.clear();
    liftDecks_.clear();
    liftReturning_ = false;
    liftGlide_ = false;
    liftSnapKey_.clear();
    liftGhost_ = false;
    ghostShake_.reset();
    ghostShakeOffset_ = {};
}

/**
 * @brief Prépare les supports, travées et ports d'about à dessiner, et ceux de l'aperçu.
 * @param editor Circuit et aperçu de l'image.
 * @param bridgeHovered Vrai si la tuile Pont / viaduc, disponible, est survolée.
 * @return Aucun (void).
 */
void EditFeedback::updateSupportViews(const editor::EditorController &editor, bool bridgeHovered) {
    const auto supports = editor.supports();
    const auto &bridges = editor.bridges();
    const auto rails = editor.rails();
    supportsInView_ = !lifted_.empty() && !liftGhost_;
    visibleSupports_.clear();
    visibleDecks_.clear();
    visibleAbutments_.clear();
    bridgeHints_.clear();
    if (bridgeHovered) {
        bridgeHints_ = editor.bridgeCandidates();
    }
    const auto liftedId = [this](core::InstanceId id) {
        return std::ranges::any_of(
            lifted_, [id](const rendering::LiftedRail &held) { return held.rail.id == id; });
    };
    if (supportsInView_) {
        for (const auto &deck : bridges.decks) {
            if (!liftedId(deck.id)) {
                visibleDecks_.push_back(deck);
            }
        }
        for (const auto &abutment : bridges.abutments) {
            if (!liftedId(abutment.id)) {
                visibleAbutments_.push_back(abutment);
            }
        }
        for (const auto &site : supports) {
            const bool anchored = std::ranges::any_of(site.owners, [&](std::size_t owner) {
                return owner < rails.size() && !liftedId(rails[owner].id);
            });
            if (anchored) {
                visibleSupports_.push_back(site);
            }
        }
    }
    previewSupports_.clear();
    const auto &preview = editor.preview();
    if (!preview) {
        return;
    }
    const auto *piece = railway::findCatalogPiece(editor.catalog(), preview->type.value);
    if (piece == nullptr) {
        return;
    }
    for (const auto &port : piece->ports) {
        const auto placed = railway::positionPort(port.geometry, preview->pose);
        if (!placed || placed->altitude <= 0) {
            continue;
        }
        const bool existing =
            std::ranges::any_of(supports,
                                [&placed](const railway::SupportSite &site) {
                                    return site.height == placed->altitude &&
                                           std::hypot(site.point.x - placed->point.x,
                                                      site.point.z - placed->point.z) <=
                                               railway::kJoinTolerance;
                                }) ||
            std::ranges::any_of(bridges.abutments, [&placed](
                                                       const railway::BridgeAbutment &abutment) {
                return abutment.altitude == placed->altitude &&
                       std::hypot(abutment.point.x - placed->point.x,
                                  abutment.point.z - placed->point.z) <= railway::kJoinTolerance;
            });
        if (!existing) {
            previewSupports_.push_back(
                {port.geometry.point, placed->altitude, port.geometry.heading, {}, {}, {}});
        }
    }
}

/**
 * @brief Complète l'image avec les retours de l'édition.
 * @param frame Image en préparation.
 * @param editor Circuit courant.
 * @return Aucun (void).
 */
void EditFeedback::describe(rendering::RenderFrame &frame,
                            const editor::EditorController &editor) const {
    frame.previewAngle = previewAngle_.value;
    frame.previewX = previewX_.value;
    frame.previewZ = previewZ_.value;
    frame.previewScale = previewScale_.value;
    frame.previewCenterOffsetX = previewCenterOffset_.x;
    frame.previewCenterOffsetZ = previewCenterOffset_.z;
    frame.portHints = portHints_;
    frame.placementPulses = pulses_;
    frame.animationSeconds = animationSeconds_;
    frame.liftedRails = lifted_;
    frame.liftHeight = liftHeight_.value;
    frame.liftScale = liftScale_.value;
    frame.liftCenterX = liftCenter_.x;
    frame.liftCenterZ = liftCenter_.z;
    frame.liftAllowed = liftAllowed_;
    frame.liftGhost = liftGhost_;
    frame.winks = winks_;
    frame.shakes = shakes_;
    frame.turnouts = turnoutViews_;
    frame.previewSupports = previewSupports_;
    if (supportsInView_) {
        frame.supports = visibleSupports_;
        frame.bridgeDecks = visibleDecks_;
        frame.bridgeAbutments = visibleAbutments_;
    } else {
        frame.supports = editor.supports();
        frame.bridgeDecks = editor.bridges().decks;
        frame.bridgeAbutments = editor.bridges().abutments;
    }
    frame.liftedDecks = liftDecks_;
    frame.bridgeHints = bridgeHints_;
}

} // namespace tinytracks::app
