/**
 * @file snow_tracks.cpp
 * @brief Implémente la carte des traces dans la neige : tampons ronds, rebouchage, plage modifiée.
 */
#include "rendering/snow_tracks.hpp"

#include <algorithm>
#include <cmath>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/**
 * @brief Crée une carte vierge.
 * @param halfExtent Demi-côté du plateau, en unités.
 * @return Aucun (constructeur).
 */
SnowTrackMap::SnowTrackMap(double halfExtent)
    : halfExtent_(std::isfinite(halfExtent) && halfExtent > 0.0 ? halfExtent : 1.0),
      texelsPerUnit_(static_cast<double>(kSnowTrackResolution) / (2.0 * halfExtent_)),
      texels_(kSnowTrackResolution * kSnowTrackResolution, 0) {
}

/**
 * @brief Ajoute des lignes à la plage modifiée.
 * @param first Première ligne.
 * @param last Dernière ligne (incluse).
 * @return Aucun (void).
 */
void SnowTrackMap::markRows(std::size_t first, std::size_t last) noexcept {
    dirtyFirst_ = std::min(dirtyFirst_, first);
    dirtyLast_ = std::max(dirtyLast_, last);
}

/**
 * @brief Creuse une trace ronde à bord doux.
 * @param x Abscisse monde du centre.
 * @param z Ordonnée monde du centre.
 * @param radius Rayon de la trace, en unités.
 * @return Aucun (void).
 */
void SnowTrackMap::stamp(double x, double z, double radius) noexcept {
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) || radius <= 0.0 ||
        std::abs(x) >= halfExtent_ || std::abs(z) >= halfExtent_) {
        return;
    }
    const double cx = (x + halfExtent_) * texelsPerUnit_;
    const double cz = (z + halfExtent_) * texelsPerUnit_;
    // Rayon d'au moins un texel : la trace reste lisible même très fine.
    const double r = std::max(radius * texelsPerUnit_, 1.0);
    const double limit = static_cast<double>(kSnowTrackResolution - 1);
    const auto first = static_cast<std::size_t>(std::clamp(std::floor(cz - r - 1.0), 0.0, limit));
    const auto last = static_cast<std::size_t>(std::clamp(std::ceil(cz + r + 1.0), 0.0, limit));
    const auto left = static_cast<std::size_t>(std::clamp(std::floor(cx - r - 1.0), 0.0, limit));
    const auto right = static_cast<std::size_t>(std::clamp(std::ceil(cx + r + 1.0), 0.0, limit));
    for (std::size_t row = first; row <= last; ++row) {
        for (std::size_t column = left; column <= right; ++column) {
            const double dx = static_cast<double>(column) + 0.5 - cx;
            const double dz = static_cast<double>(row) + 0.5 - cz;
            // Plein jusqu'au rayon, puis bord adouci sur un texel.
            const double depth = std::clamp(r + 0.5 - std::sqrt(dx * dx + dz * dz), 0.0, 1.0);
            auto &texel = texels_[row * kSnowTrackResolution + column];
            texel = std::max(texel, static_cast<std::uint8_t>(std::lround(255.0 * depth)));
        }
    }
    marked_ = true;
    markRows(first, last);
}

/**
 * @brief Creuse une trace continue entre deux points.
 * @param fromX Abscisse monde de départ.
 * @param fromZ Ordonnée monde de départ.
 * @param toX Abscisse monde d'arrivée.
 * @param toZ Ordonnée monde d'arrivée.
 * @param radius Rayon de la trace, en unités.
 * @return Aucun (void).
 */
void SnowTrackMap::stampSegment(double fromX, double fromZ, double toX, double toZ,
                                double radius) noexcept {
    if (!std::isfinite(radius) || radius <= 0.0) {
        return;
    }
    const double length = std::hypot(toX - fromX, toZ - fromZ);
    if (!std::isfinite(length)) {
        return;
    }
    const double spacing = std::max(radius * 0.5, 0.5 / texelsPerUnit_);
    const auto steps = static_cast<int>(std::min(std::ceil(length / spacing), 4096.0));
    for (int step = 0; step <= steps; ++step) {
        const double t = steps == 0 ? 1.0 : static_cast<double>(step) / steps;
        stamp(fromX + (toX - fromX) * t, fromZ + (toZ - fromZ) * t, radius);
    }
}

/**
 * @brief Fait reboucher les traces par la neige qui tombe.
 * @param seconds Durée écoulée, en secondes.
 * @param snowfall Intensité de la neige qui tombe, de 0 à 1.
 * @return Aucun (void).
 */
void SnowTrackMap::refill(double seconds, double snowfall) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0 || !std::isfinite(snowfall) || !marked_) {
        return;
    }
    pendingRefill_ += 255.0 * std::clamp(snowfall, 0.0, 1.0) * seconds / kSnowTrackRefillSeconds;
    refillClock_ += seconds;
    if (refillClock_ < kSnowTrackRefillPeriod || pendingRefill_ < 1.0) {
        return;
    }
    refillClock_ = 0.0;
    const auto amount = static_cast<std::uint8_t>(std::min(std::floor(pendingRefill_), 255.0));
    pendingRefill_ -= amount;
    bool any = false;
    for (auto &texel : texels_) {
        texel = texel > amount ? static_cast<std::uint8_t>(texel - amount) : std::uint8_t{0};
        any = any || texel != 0;
    }
    marked_ = any;
    markRows(0, kSnowTrackResolution - 1);
}

/**
 * @brief Efface toutes les traces.
 * @param none Aucun paramètre.
 * @return Aucun (void).
 */
void SnowTrackMap::clear() noexcept {
    if (!marked_) {
        return;
    }
    std::ranges::fill(texels_, std::uint8_t{0});
    marked_ = false;
    pendingRefill_ = 0.0;
    markRows(0, kSnowTrackResolution - 1);
}

/**
 * @brief Donne la valeur d'un point du monde.
 * @param x Abscisse monde.
 * @param z Ordonnée monde.
 * @return Valeur du texel, 0 hors du plateau.
 */
std::uint8_t SnowTrackMap::at(double x, double z) const noexcept {
    if (!std::isfinite(x) || !std::isfinite(z) || std::abs(x) >= halfExtent_ ||
        std::abs(z) >= halfExtent_) {
        return 0;
    }
    const auto column = std::min(static_cast<std::size_t>((x + halfExtent_) * texelsPerUnit_),
                                 kSnowTrackResolution - 1);
    const auto row = std::min(static_cast<std::size_t>((z + halfExtent_) * texelsPerUnit_),
                              kSnowTrackResolution - 1);
    return texels_[row * kSnowTrackResolution + column];
}

/**
 * @brief Donne et oublie les lignes modifiées.
 * @param none Aucun paramètre.
 * @return Plage de lignes à envoyer au GPU.
 */
SnowTrackRows SnowTrackMap::takeDirtyRows() noexcept {
    if (dirtyFirst_ > dirtyLast_) {
        return {};
    }
    const SnowTrackRows rows{dirtyFirst_, dirtyLast_ - dirtyFirst_ + 1};
    dirtyFirst_ = kSnowTrackResolution;
    dirtyLast_ = 0;
    return rows;
}

} // namespace tinytracks::rendering
