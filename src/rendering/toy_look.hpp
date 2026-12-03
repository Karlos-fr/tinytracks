/**
 * @file toy_look.hpp
 * @brief Déclare les ambiances du rendu « jouet » et les niveaux de qualité, sans Raylib.
 *
 * Les valeurs proviennent de la recherche d'ambiance P5.A validée par le propriétaire le
 * 2 décembre 2026 : « après-midi doré » en référence, « matin doux » et « fin de journée » en
 * variantes ; la nuit et le cycle jour/nuit (P8.B1) en dérivent. Les couleurs sont des facteurs sans unité appliqués directement aux couleurs des
 * GLB (pas de conversion sRGB/linéaire, comme le rendu validé).
 */
#pragma once

#include "core/geometry.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

/** @brief Couleur ou facteur RVB en virgule flottante, sans unité, généralement dans [0, 1]. */
struct ColorRgb {
    /** @brief Composante rouge. */
    float r{};
    /** @brief Composante verte. */
    float g{};
    /** @brief Composante bleue. */
    float b{};
};

/**
 * @brief Mélange linéairement deux couleurs, composante par composante.
 * @param from Couleur de départ (t = 0).
 * @param to Couleur d'arrivée (t = 1).
 * @param t Avancement, normalement dans [0, 1] ; il n'est pas borné.
 * @return Couleur intermédiaire.
 */
[[nodiscard]] constexpr ColorRgb lerp(ColorRgb from, ColorRgb to, float t) noexcept {
    return {from.r + (to.r - from.r) * t, from.g + (to.g - from.g) * t,
            from.b + (to.b - from.b) * t};
}

/** @brief Ambiances lumineuses prédéfinies, choisies dans le menu Options. */
enum class AmbiencePreset : std::uint8_t {
    /**
     * @brief Après-midi doré : ambiance de référence, d'où dérivent les autres ; défaut des
     *        réglages hors plateforme (la plateforme choisit DayCycle à l'ouverture).
     */
    GoldenAfternoon,
    /** @brief Matin doux : soleil pâle venant de l'est, contraste réduit. */
    SoftMorning,
    /** @brief Fin de journée : soleil bas orangé, ombres longues, liseré plus marqué. */
    LateDay,
    /** @brief Nuit (P8.B1) : clair de lune bleu, lumières vives. */
    Night,
    /**
     * @brief Cycle jour/nuit (P8.B1) : l'ambiance suit l'horloge du monde, transmise à chaque
     *        image ; hors du jeu, celle de kDayStartHours.
     */
    DayCycle,
};

/** @brief Paramètres complets d'une ambiance : lumière, ombres et post-traitement. */
struct Ambience {
    /** @brief Cap horizontal de la direction vers le soleil, en degrés (0 = +Z, 90 = +X). */
    float sunAzimuthDegrees{};
    /** @brief Hauteur du soleil au-dessus de l'horizon, en degrés, dans ]0, 90]. */
    float sunElevationDegrees{};
    /** @brief Couleur du soleil déjà multipliée par son intensité. */
    ColorRgb sunColor{};
    /** @brief Ambiance hémisphérique venant du haut (chaude). */
    ColorRgb skyColor{};
    /** @brief Ambiance hémisphérique venant du bas (plus froide). */
    ColorRgb groundColor{};
    /** @brief Enveloppement de l'éclairage solaire : 0 = Lambert, 1 = half-Lambert complet. */
    float wrap{};
    /** @brief Couleur multipliée par l'intensité du liseré lumineux des silhouettes. */
    ColorRgb rimColor{};
    /** @brief Force globale du reflet spéculaire, sans unité. */
    float specularStrength{};
    /** @brief Lumière chaude ajoutée dans l'ombre du soleil, pour éviter les ombres noires. */
    ColorRgb shadowFill{};
    /** @brief Rayon du filtrage PCF, en texels de la carte d'ombre. */
    float shadowRadiusTexels{};
    /** @brief Force des ombres de contact sous les véhicules, dans [0, 1]. */
    float contactStrength{};
    /** @brief Multiplicateur de l'émissif des matières (phares). */
    float emissiveBoost{};
    /** @brief Centre vertical de la bande nette du tilt-shift (0 = bas, 1 = haut de l'écran). */
    float focusCenter{};
    /** @brief Demi-hauteur de la bande nette, en fraction de la hauteur d'écran. */
    float focusHalfHeight{};
    /** @brief Hauteur de la transition vers le flou maximal, en fraction de la hauteur. */
    float focusFalloff{};
    /** @brief Rayon maximal du flou pour une image de 900 pixels de haut, en pixels. */
    float tiltRadiusPixels{};
    /** @brief Multiplicateur de teinte de l'étalonnage (miel). */
    ColorRgb tint{};
    /** @brief Relèvement chaud des noirs de l'étalonnage. */
    ColorRgb lift{};
    /** @brief Contraste de l'étalonnage : 0 = neutre, 1 = courbe en S complète. */
    float contrast{};
    /** @brief Saturation de l'étalonnage : 1 = neutre. */
    float saturation{};
    /** @brief Force du vignettage, dans [0, 1]. */
    float vignette{};
    /** @brief Teinte vers laquelle tirent les bords de l'image (brun clair, jamais noir). */
    ColorRgb vignetteColor{};
    /**
     * @brief Force des ombres projetées, de 0 (effacées) à 1 (pleines) : elles s'estompent à
     *        l'aube, au crépuscule et sous la lune (P8.B1).
     */
    float shadowStrength{1.0F};
    /** @brief Part de nuit, de 0 (jour) à 1 (nuit) : halos des ampoules plus grands et vifs. */
    float nightGlow{};
    /** @brief Teinte multipliée à la couleur du fond hors du plateau (bleu nuit la nuit). */
    ColorRgb backgroundTint{1.0F, 1.0F, 1.0F};
    /** @brief Neige tenue sur le dessus des objets (P8.B4), de 0 à 1. */
    float snowCover{};
    /** @brief Sol mouillé par la pluie (P8.B4), de 0 à 1. */
    float wetness{};
};

/** @brief Nombre maximal de lumières locales envoyées au shader toy.fs (P8.B2). */
inline constexpr std::size_t kMaxLocalLights{32};

/**
 * @brief Lumière locale qui éclaire réellement la scène (P8.B2) : lanterne ponctuelle ou phare
 *        en projecteur, avec décroissance jusqu'à sa portée.
 */
struct LocalLight {
    /** @brief Position monde de la source, en unités. */
    core::Vec3 position;
    /** @brief Portée au-delà de laquelle la lumière n'éclaire plus, en unités. */
    float range{};
    /** @brief Couleur multipliée par l'intensité. */
    ColorRgb color{};
    /** @brief Axe normalisé du faisceau d'un projecteur ; ignoré pour une lumière ponctuelle. */
    core::Vec3 axis;
    /**
     * @brief Cosinus du demi-angle extérieur du faisceau ; une valeur inférieure à -1 désigne
     *        une lumière ponctuelle.
     */
    float coneCos{-2.0F};
};

/** @brief Niveaux de qualité du rendu ; Haute par défaut sur bureau. */
enum class RenderQuality : std::uint8_t {
    /** @brief Carte d'ombre 2048², PCF 12 échantillons, flou en demi-résolution, MSAA 4×. */
    High,
    /** @brief Carte d'ombre 1024², PCF 8 échantillons, flou en demi-résolution, MSAA 4×. */
    Medium,
    /** @brief Carte d'ombre 1024², PCF 4 échantillons, flou en quart de résolution, sans MSAA. */
    Low,
};

/** @brief Coût GPU concret d'un niveau de qualité. */
struct QualitySettings {
    /** @brief Côté de la carte d'ombre carrée, en texels (puissance de deux). */
    int shadowMapSize{};
    /** @brief Nombre d'échantillons du filtrage PCF, de 1 à kMaxPcfSamples. */
    int pcfSamples{};
    /** @brief Diviseur de la résolution du flou de maquette (2 = demi, 4 = quart). */
    int blurDivisor{};
    /** @brief Échantillons MSAA demandés ; 0 ou 1 désactive le lissage multiéchantillonné. */
    int msaaSamples{};
};

/** @brief Réglages de rendu choisis par le joueur dans le menu Options ou par la plateforme. */
struct RenderSettings {
    /** @brief Ambiance lumineuse active. */
    AmbiencePreset ambience{AmbiencePreset::GoldenAfternoon};
    /** @brief Niveau de qualité actif. */
    RenderQuality quality{RenderQuality::High};
    /**
     * @brief Flou de profondeur (tilt-shift) voulu par le joueur ; indépendant de la qualité,
     *        qui ne change que la résolution du flou (voir effectiveTiltStrength).
     */
    bool depthBlur{true};
};

/** @brief Nombre maximal d'échantillons PCF déclarés dans le shader toy.fs. */
inline constexpr int kMaxPcfSamples{12};

/** @brief Hauteur d'image de référence des rayons de flou des ambiances, en pixels. */
inline constexpr float kReferenceImageHeight{900.0F};

/**
 * @brief Retourne les paramètres d'une ambiance prédéfinie.
 * @param preset Ambiance demandée.
 * @return Paramètres validés lors de la recherche d'ambiance.
 */
[[nodiscard]] Ambience ambienceFor(AmbiencePreset preset) noexcept;

/**
 * @brief Calcule la direction normalisée vers le soleil d'une ambiance.
 * @param ambience Ambiance dont on lit l'azimut et la hauteur en degrés.
 * @return Vecteur unitaire du monde (Y vers le haut) pointant vers le soleil.
 */
[[nodiscard]] core::Vec3 sunDirection(const Ambience &ambience) noexcept;

/**
 * @brief Retourne le coût GPU d'un niveau de qualité.
 * @param quality Niveau demandé.
 * @return Taille de carte d'ombre, échantillons PCF, diviseur du flou et MSAA.
 */
[[nodiscard]] QualitySettings qualitySettingsFor(RenderQuality quality) noexcept;

/**
 * @brief Choisit les réglages par défaut d'une plateforme.
 * @param constrainedDevice Vrai pour Android et le Web (GPU mobiles ou navigateur).
 * @return Cycle jour/nuit, qualité Haute sur bureau et Moyenne sinon.
 */
[[nodiscard]] RenderSettings defaultRenderSettings(bool constrainedDevice) noexcept;

/**
 * @brief Lit un nom d'ambiance stable (afternoon, morning, evening, night, cycle), sensible à
 *        la casse.
 * @param name Nom ASCII à reconnaître.
 * @return Ambiance correspondante, ou absence si le nom est inconnu.
 */
[[nodiscard]] std::optional<AmbiencePreset> parseAmbiencePreset(std::string_view name) noexcept;

/**
 * @brief Lit un nom de niveau de qualité stable (high, medium, low), sensible à la casse.
 * @param name Nom ASCII à reconnaître.
 * @return Niveau correspondant, ou absence si le nom est inconnu.
 */
[[nodiscard]] std::optional<RenderQuality> parseRenderQuality(std::string_view name) noexcept;

/**
 * @brief Met à l'échelle un rayon de flou défini pour 900 pixels de haut.
 * @param referenceRadius Rayon en pixels pour une image de kReferenceImageHeight pixels.
 * @param imageHeight Hauteur réelle de l'image en pixels ; une valeur non positive donne 0.
 * @return Rayon en pixels de l'image réelle, borné à [0, 4 × referenceRadius].
 */
[[nodiscard]] float tiltRadiusForHeight(float referenceRadius, int imageHeight) noexcept;

/**
 * @brief Applique la règle du flou de profondeur à une force demandée par la scène.
 *
 * Règle : le flou est calculé si et seulement si le réglage depthBlur est activé, quel que soit
 * le niveau de qualité ; la qualité Basse le garde, en quart de résolution (blurDivisor 4).
 * Désactivé, la force vaut 0 : la passe de flou est sautée et la composition garde
 * l'étalonnage et le vignettage de l'ambiance sur l'image nette.
 * @param settings Réglages de rendu actifs.
 * @param requested Force demandée (1 en jeu, réduite pendant la construction) ; une valeur non
 *        finie est traitée comme 0.
 * @return Force effective dans [0, 1].
 */
[[nodiscard]] float effectiveTiltStrength(const RenderSettings &settings, float requested) noexcept;

} // namespace tinytracks::rendering
