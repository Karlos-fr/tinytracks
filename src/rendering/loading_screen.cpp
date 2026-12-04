/**
 * @file loading_screen.cpp
 * @brief Implémente l'animation de l'écran de chargement : avancement lissé, pièces qui se
 *        posent, train, vapeur, placement du logo et fondu.
 */
#include "rendering/loading_screen.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Place le logo de l'écran de chargement, centré et proportionné.
 * @param screenWidth Largeur de l'écran, en pixels.
 * @param top Bord haut voulu du logo, en pixels.
 * @param scale Échelle de l'écran de chargement.
 * @param aspect Largeur divisée par la hauteur de l'image.
 * @return Rectangle du logo, vide si une valeur est invalide.
 */
LoadingLogoBox loadingLogoBox(float screenWidth, float top, float scale, float aspect) noexcept {
    if (!std::isfinite(screenWidth) || !std::isfinite(top) || !std::isfinite(scale) ||
        !std::isfinite(aspect) || screenWidth <= 0.0F || scale <= 0.0F || aspect <= 0.0F) {
        return {};
    }
    const float width = std::min(kLoadingLogoWidth * scale, kLoadingLogoMaxShare * screenWidth);
    return {(screenWidth - width) * 0.5F, top, width, width / aspect};
}

/**
 * @brief Donne l'avancement réel du chargement.
 * @param target Part chargée, de 0 à 1.
 * @return Aucun (void).
 */
void LoadingAnimation::setProgress(double target) noexcept {
    if (std::isfinite(target)) {
        target_ = std::max(target_, std::clamp(target, 0.0, 1.0));
    }
}

/**
 * @brief Signale la fin du chargement.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void LoadingAnimation::finish() noexcept {
    finished_ = true;
    target_ = 1.0;
}

/**
 * @brief Fait avancer l'animation.
 * @param seconds Durée écoulée, en secondes.
 * @return Aucun (void).
 */
void LoadingAnimation::update(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.0) {
        return;
    }
    const double dt = std::min(seconds, kLoadingMaxStep);
    elapsed_ += dt;
    // L'avancement affiché rattrape le réel en douceur, sans jamais finir le rond avant la durée
    // minimale : même un chargement instantané laisse voir chaque pièce se poser.
    const double cap = elapsed_ / (0.8 * kLoadingMinimumSeconds);
    const double goal = std::min(target_, cap);
    shown_ =
        std::min(goal, shown_ + std::max((goal - shown_) * std::min(1.0, dt * 10.0), dt * 0.25));
    shown_ = std::clamp(shown_, 0.0, 1.0);
    const auto built = builtSegments();
    for (std::size_t segment = 0; segment < built; ++segment) {
        if (builtAt_[segment] < 0.0) {
            builtAt_[segment] = elapsed_;
        }
    }
    // Le train démarre en douceur puis tourne à vitesse constante.
    const double speed = 2.0 * std::numbers::pi / kLoadingLapSeconds;
    trainAngle_ += dt * speed * std::min(1.0, elapsed_ / 0.6);
    for (auto &puff : puffs_) {
        puff.age += dt;
    }
    std::erase_if(puffs_, [](const SteamPuff &puff) { return puff.age >= kLoadingPuffLifetime; });
    puffClock_ += dt;
    if (puffClock_ >= kLoadingPuffPeriod) {
        puffClock_ -= kLoadingPuffPeriod;
        puffs_.push_back({trainAngle_, 0.0});
    }
    if (fadeStart_ < 0.0 && finished_ && shown_ >= 1.0 && elapsed_ >= kLoadingMinimumSeconds) {
        fadeStart_ = elapsed_;
    }
}

/**
 * @brief Donne le nombre de pièces du rond déjà posées.
 * @param none Aucun paramètre.
 * @return De 0 à kLoadingSegments.
 */
std::size_t LoadingAnimation::builtSegments() const noexcept {
    const double pieces = shown_ * static_cast<double>(kLoadingSegments);
    return std::min(kLoadingSegments, static_cast<std::size_t>(std::floor(pieces + 1e-9)));
}

/**
 * @brief Donne l'avancement du rebond d'une pièce posée.
 * @param segment Rang de la pièce.
 * @return De 0 à 1.
 */
double LoadingAnimation::segmentPop(std::size_t segment) const noexcept {
    if (segment >= kLoadingSegments || builtAt_[segment] < 0.0) {
        return 0.0;
    }
    return std::clamp((elapsed_ - builtAt_[segment]) / kLoadingPopSeconds, 0.0, 1.0);
}

/**
 * @brief Donne l'opacité de l'écran par-dessus le plateau.
 * @param none Aucun paramètre.
 * @return De 1 à 0.
 */
double LoadingAnimation::overlayAlpha() const noexcept {
    if (fadeStart_ < 0.0) {
        return 1.0;
    }
    return std::clamp(1.0 - (elapsed_ - fadeStart_) / kLoadingFadeSeconds, 0.0, 1.0);
}

} // namespace tinytracks::rendering
