/**
 * @file vehicle_instance.hpp
 * @brief Décrit une pièce de matériel roulant à dessiner, indépendante du moteur graphique.
 */
#pragma once

#include <cstdint>
#include <string_view>

/** @brief Types et outils fondamentaux du jeu, sans dépendance au moteur ni aux autres modules. */
namespace tinytracks::core {

/** @brief Pièce de matériel roulant positionnée dans le monde (caisse, bogie ou essieu monté). */
struct VehicleInstance {
    /** @brief Identifiant du modèle dans le cache de ressources, par exemple loco_diesel. */
    std::string_view model;
    /** @brief Abscisse monde de l'origine du modèle. */
    double x{};
    /** @brief Hauteur monde de l'origine du modèle. */
    double y{};
    /** @brief Ordonnée monde de l'origine du modèle. */
    double z{};
    /** @brief Cap en radians, horaire vu de dessus depuis -Z (direction (sin yaw, -cos yaw)). */
    double yaw{};
    /**
     * @brief Angle de roulis autour de l'axe X local, en radians dans [0, 2 pi).
     *
     * Positif quand le véhicule avance vers son avant : le haut de la roue se déplace alors vers
     * l'avant. Zéro pour les pièces qui ne tournent pas.
     */
    double roll{};
    /**
     * @brief Tangage en radians, appliqué après le roulis autour de l'axe X local : positif quand
     *        l'avant du modèle (-Z local) monte, comme sur une rampe gravie.
     */
    double pitch{};
    /**
     * @brief Numéro du convoi qui porte la pièce (N3.5), à partir de 1 dans l'ordre de la
     *        flotte ; zéro pour une pièce isolée (vignette, fantôme). Les feux de nuit en
     *        déduisent l'arrière de chaque train.
     */
    std::uint32_t convoy{};
    /**
     * @brief Dévers en radians autour de l'axe avant du modèle (N3.6), appliqué après le roulis
     *        et avant le tangage : un véhicule déraillé couché sur le flanc vaut plus ou moins
     *        pi / 2 ; zéro sur la voie.
     */
    double bank{};
    /** @brief Vrai pour la pièce d'un véhicule déraillé, hors de la voie (N3.6). */
    bool derailed{};
};

} // namespace tinytracks::core
