/**
 * @file snow_tracks.hpp
 * @brief Déclare la carte des traces dans la neige (P8.B4) : les roues des voitures y creusent
 *        leurs sillons, la neige qui tombe les rebouche peu à peu. Image en niveaux de gris
 *        couvrant tout le plateau, lue par le shader ; sans Raylib.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Côté de la carte des traces, en texels (16 texels par unité sur 128 unités). */
inline constexpr std::size_t kSnowTrackResolution{2048};
/** @brief Durée pour qu'une neige pleine rebouche complètement une trace, en secondes. */
inline constexpr double kSnowTrackRefillSeconds{45.0};
/** @brief Période des rebouchages, en secondes : toute la carte change d'un coup. */
inline constexpr double kSnowTrackRefillPeriod{1.0};

/** @brief Plage de lignes de la carte modifiées depuis le dernier envoi au GPU. */
struct SnowTrackRows {
    /** @brief Première ligne modifiée. */
    std::size_t first{};
    /** @brief Nombre de lignes modifiées ; zéro si rien n'a changé. */
    std::size_t count{};
};

/** @brief Carte des traces dans la neige : 0 = neige intacte, 255 = sol dégagé. */
class SnowTrackMap {
public:
    /**
     * @brief Crée une carte vierge couvrant un plateau carré centré sur l'origine.
     * @param halfExtent Demi-côté du plateau, en unités (positif).
     * @return Aucun (constructeur).
     */
    explicit SnowTrackMap(double halfExtent);

    /**
     * @brief Creuse une trace ronde à bord doux, sans jamais combler une trace plus marquée.
     * @param x Abscisse monde du centre.
     * @param z Ordonnée monde du centre.
     * @param radius Rayon de la trace, en unités ; non fini, négatif ou hors du plateau : rien.
     * @return Aucun (void).
     */
    void stamp(double x, double z, double radius) noexcept;

    /**
     * @brief Creuse une trace continue entre deux points (tampons espacés d'un demi-rayon).
     * @param fromX Abscisse monde de départ.
     * @param fromZ Ordonnée monde de départ.
     * @param toX Abscisse monde d'arrivée.
     * @param toZ Ordonnée monde d'arrivée.
     * @param radius Rayon de la trace, en unités.
     * @return Aucun (void).
     */
    void stampSegment(double fromX, double fromZ, double toX, double toZ, double radius) noexcept;

    /**
     * @brief Fait reboucher les traces par la neige qui tombe, par paliers de
     *        kSnowTrackRefillPeriod.
     * @param seconds Durée écoulée, en secondes ; négative ou non finie : rien.
     * @param snowfall Intensité de la neige qui tombe, de 0 à 1 (0 : les traces restent).
     * @return Aucun (void).
     */
    void refill(double seconds, double snowfall) noexcept;

    /**
     * @brief Efface toutes les traces (la neige a fondu).
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear() noexcept;

    /**
     * @brief Donne la valeur d'un point du monde, pour les tests et l'inspection (le shader lit
     *        la texture entière).
     * @param x Abscisse monde.
     * @param z Ordonnée monde.
     * @return Valeur du texel (0 intact, 255 dégagé), 0 hors du plateau.
     */
    [[nodiscard]] std::uint8_t at(double x, double z) const noexcept;

    /**
     * @brief Donne l'image, ligne par ligne selon Z croissant, colonnes selon X croissant.
     * @param none Aucun paramètre.
     * @return Texels de la carte.
     */
    [[nodiscard]] std::span<const std::uint8_t> texels() const noexcept {
        return texels_;
    }

    /**
     * @brief Donne et oublie les lignes modifiées depuis l'appel précédent.
     * @param none Aucun paramètre.
     * @return Plage de lignes à envoyer au GPU.
     */
    [[nodiscard]] SnowTrackRows takeDirtyRows() noexcept;

    /**
     * @brief Indique s'il reste au moins une trace.
     * @param none Aucun paramètre.
     * @return Vrai si un texel n'est pas nul.
     */
    [[nodiscard]] bool hasTracks() const noexcept {
        return marked_;
    }

    /**
     * @brief Donne le demi-côté du plateau couvert par la carte, pour convertir une position du
     *        monde en coordonnée de texture.
     * @param none Aucun paramètre.
     * @return Demi-côté du plateau, en unités.
     */
    [[nodiscard]] double halfExtent() const noexcept {
        return halfExtent_;
    }

private:
    /**
     * @brief Ajoute des lignes à la plage modifiée.
     * @param first Première ligne.
     * @param last Dernière ligne (incluse).
     * @return Aucun (void).
     */
    void markRows(std::size_t first, std::size_t last) noexcept;

    /** @brief Demi-côté du plateau, en unités. */
    double halfExtent_{};
    /** @brief Texels par unité. */
    double texelsPerUnit_{};
    /** @brief Texels de la carte. */
    std::vector<std::uint8_t> texels_;
    /** @brief Neige tombée et pas encore appliquée, en niveaux (fraction comprise). */
    double pendingRefill_{};
    /** @brief Temps écoulé depuis le dernier rebouchage, en secondes. */
    double refillClock_{};
    /** @brief Vrai s'il reste au moins une trace. */
    bool marked_{};
    /** @brief Première ligne modifiée non envoyée. */
    std::size_t dirtyFirst_{kSnowTrackResolution};
    /** @brief Dernière ligne modifiée non envoyée (incluse). */
    std::size_t dirtyLast_{0};
};

} // namespace tinytracks::rendering
