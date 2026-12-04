/**
 * @file theme.hpp
 * @brief Palette « cosy » et dimensions de référence de l'interface, sans dépendance graphique.
 */
#pragma once

#include <algorithm>
#include <cstdint>

/** @brief Thème visuel commun de l'interface, exprimé en données neutres. */
namespace tinytracks::ui::theme {

/** @brief Couleur RGBA sur 8 bits par composante, convertie par le backend graphique. */
struct Rgba {
    /** @brief Composante rouge, de 0 à 255. */
    std::uint8_t r{};
    /** @brief Composante verte, de 0 à 255. */
    std::uint8_t g{};
    /** @brief Composante bleue, de 0 à 255. */
    std::uint8_t b{};
    /** @brief Opacité, de 0 (transparent) à 255 (opaque). */
    std::uint8_t a{255};
};

/** @brief Crème des panneaux (#FFF6E8), légèrement translucide. */
inline constexpr Rgba kCream{255, 246, 232, 240};
/** @brief Crème plus clair du fond des tuiles et des info-bulles. */
inline constexpr Rgba kCreamLight{255, 251, 244, 255};
/** @brief Fond de la fenêtre : crème un peu plus soutenu que les panneaux. */
inline constexpr Rgba kBackground{240, 228, 208, 255};
/** @brief Vert sauge (#8FB996) du bouton principal. */
inline constexpr Rgba kSage{143, 185, 150, 255};
/** @brief Vert sauge foncé (#5E8C6A) du bouton lorsque la barre est ouverte. */
inline constexpr Rgba kSageDark{94, 140, 106, 255};
/** @brief Bois clair (#C9A27E) des séparateurs. */
inline constexpr Rgba kWood{201, 162, 126, 255};
/** @brief Miel (#F2B544), accent de l'élément actif. */
inline constexpr Rgba kHoney{242, 181, 68, 255};
/** @brief Fond miel pâle d'une tuile active. */
inline constexpr Rgba kHoneyLight{255, 236, 200, 255};
/** @brief Brun (#4A3F35) des textes et icônes. */
inline constexpr Rgba kTextBrown{74, 63, 53, 255};
/** @brief Rose terre doux (#E58A7B) de la suppression survolée. */
inline constexpr Rgba kRose{229, 138, 123, 255};
/** @brief Brun très atténué d'une commande indisponible. */
inline constexpr Rgba kDisabled{74, 63, 53, 80};
/** @brief Ombre portée brune translucide. */
inline constexpr Rgba kShadow{60, 45, 30, 55};
/** @brief Laiton miel (#D9A957) de la lunette du compteur de vitesse. */
inline constexpr Rgba kBrass{217, 169, 87, 255};
/** @brief Laiton foncé (#A87A3E) des reliefs, rivets et graduations du compteur. */
inline constexpr Rgba kBrassDark{168, 122, 62, 255};
/** @brief Rouge brique (#C2553F) de l'aiguille du compteur. */
inline constexpr Rgba kBrick{194, 85, 63, 255};
/** @brief Bleu ciel doux (icône de la météo). */
inline constexpr Rgba kSky{126, 172, 210, 255};
/** @brief Crème plus soutenue des cartes de réglage du menu Options. */
inline constexpr Rgba kCreamDeep{250, 238, 218, 255};
/** @brief Gris tendre de l'interrupteur éteint. */
inline constexpr Rgba kSwitchOff{214, 200, 182, 255};
/**
 * @brief Vert sapin (#3D7451) de la locomotive du logo : caisse et chaudière, mesuré sur
 *        assets/branding/logo_wordmark.png.
 */
inline constexpr Rgba kFir{61, 116, 81, 255};
/** @brief Vert sapin clair (#55946D) des reflets de la locomotive du logo. */
inline constexpr Rgba kFirLight{85, 148, 109, 255};
/** @brief Corail (#EF5F4A) du toit de la cabine et des roues de la locomotive du logo. */
inline constexpr Rgba kCoral{239, 95, 74, 255};
/**
 * @brief Jaune miel vif (#FCCF59) de la locomotive du logo : chapeau de cheminée, cerclage,
 *        face avant, chasse-pierres et moyeux.
 */
inline constexpr Rgba kHoneyBright{252, 207, 89, 255};
/** @brief Crème beurre (#FDE9B0) de la fenêtre de la cabine de la locomotive du logo. */
inline constexpr Rgba kButter{253, 233, 176, 255};

#if defined(__ANDROID__)
/**
 * @brief Hauteur d'écran, en pixels, pour laquelle l'échelle de l'interface vaut 1 ; plus basse
 *        sous Android (N7.3) pour que tuiles, boutons et menu aient la taille d'un doigt sur un
 *        écran dense (environ 140 pixels par tuile sur 1 080 pixels de haut).
 */
inline constexpr double kReferenceHeight{440.0};
#else
/** @brief Hauteur de fenêtre, en pixels, pour laquelle l'échelle de l'interface vaut 1. */
inline constexpr double kReferenceHeight{600.0};
#endif
/** @brief Échelle minimale de l'interface sur une petite fenêtre. */
inline constexpr double kMinScale{0.75};
#if defined(__ANDROID__)
/** @brief Échelle maximale de l'interface sur un écran tactile dense (N7.3). */
inline constexpr double kMaxScale{2.6};
#else
/** @brief Échelle maximale de l'interface sur une grande fenêtre. */
inline constexpr double kMaxScale{1.6};
#endif
/**
 * @brief Échelle plancher imposée par une fenêtre trop étroite : la barre de 17 tuiles tient dans
 *        400 pixels.
 */
inline constexpr double kNarrowScale{0.32};
/**
 * @brief Calcule l'échelle de l'interface selon la hauteur de la fenêtre : 1 pour
 *        kReferenceHeight pixels, bornée à [kMinScale, kMaxScale].
 * @param height Hauteur de la surface affichée, en pixels logiques, finie.
 * @return Échelle commune de la barre, du compteur, de l'horloge et du menu, avant la réduction
 *         en largeur propre à chacun.
 */
[[nodiscard]] constexpr double heightScale(double height) noexcept {
    return std::clamp(height / kReferenceHeight, kMinScale, kMaxScale);
}

/** @brief Marge extérieure du panneau, en pixels à l'échelle 1. */
inline constexpr double kMargin{10.0};
/** @brief Diamètre du bouton rond, en pixels à l'échelle 1. */
inline constexpr double kButtonDiameter{52.0};
/** @brief Côté d'une tuile carrée, en pixels à l'échelle 1. */
inline constexpr double kTileSize{58.0};
/** @brief Espace entre deux tuiles, en pixels à l'échelle 1. */
inline constexpr double kTileGap{8.0};
/** @brief Marge intérieure verticale du panneau autour des tuiles, à l'échelle 1. */
inline constexpr double kPanelPadding{8.0};
/** @brief Marge intérieure droite du panneau, plus large pour l'extrémité arrondie. */
inline constexpr double kPanelEndPadding{12.0};
/** @brief Épaisseur du séparateur vertical, en pixels à l'échelle 1. */
inline constexpr double kSeparatorWidth{2.0};
/** @brief Rayon des coins arrondis des tuiles et bulles, en pixels à l'échelle 1. */
inline constexpr double kCornerRadius{14.0};
/** @brief Décalage vertical de l'ombre portée, en pixels à l'échelle 1. */
inline constexpr double kShadowOffset{3.0};
/** @brief Taille nominale du texte des info-bulles, en pixels à l'échelle 1. */
inline constexpr double kTooltipTextSize{18.0};
/** @brief Écart entre le panneau et la pointe de l'info-bulle, à l'échelle 1. */
inline constexpr double kTooltipGap{4.0};
/** @brief Glissement vertical de l'info-bulle pendant son fondu, à l'échelle 1. */
inline constexpr double kTooltipSlide{4.0};
/** @brief Remontée d'une tuile survolée, en pixels à l'échelle 1. */
inline constexpr double kTileLift{2.0};

/** @brief Écart entre le bas de la barre et le menu déroulant d'un groupe, à l'échelle 1. */
inline constexpr double kFlyoutGap{8.0};
/** @brief Marge intérieure du menu déroulant autour de ses tuiles, à l'échelle 1. */
inline constexpr double kFlyoutPadding{6.0};
/** @brief Hauteur dont chaque tuile du menu déroulant tombe à son apparition, à l'échelle 1. */
inline constexpr double kFlyoutDrop{18.0};
/** @brief Échelle d'une tuile du menu déroulant au début de son apparition. */
inline constexpr double kFlyoutStartScale{0.6};
/** @brief Retard d'apparition d'une tuile sur la précédente, en part de l'ouverture. */
inline constexpr double kFlyoutStagger{0.35};
/** @brief Taille du texte des étiquettes de rayon des tuiles, en pixels à l'échelle 1. */
inline constexpr double kBadgeTextSize{12.0};

/** @brief Durée du dépliement ou du repli de la barre, en secondes. */
inline constexpr double kUnfoldSeconds{0.28};
/** @brief Durée de l'ouverture ou de la fermeture du menu déroulant, en secondes. */
inline constexpr double kFlyoutSeconds{0.3};
/** @brief Délai de survol avant l'apparition d'une info-bulle, en secondes. */
inline constexpr double kTooltipDelay{0.35};
/** @brief Durée du fondu d'une info-bulle, en secondes. */
inline constexpr double kTooltipFadeSeconds{0.14};
/** @brief Échelle du bouton rond survolé. */
inline constexpr double kButtonHoverScale{1.08};
/** @brief Échelle du bouton rond enfoncé, avant son rebond. */
inline constexpr double kButtonPressScale{0.92};
/** @brief Échelle d'une tuile survolée. */
inline constexpr double kTileHoverScale{1.1};
/** @brief Échelle d'une tuile enfoncée. */
inline constexpr double kTilePressScale{0.95};
/** @brief Amplitude relative de la respiration de la tuile active. */
inline constexpr double kBreathAmplitude{0.02};
/** @brief Période de la respiration de la tuile active, en secondes. */
inline constexpr double kBreathPeriod{2.6};
/** @brief Raideur des ressorts des widgets, en s^-2. */
inline constexpr double kSpringStiffness{420.0};
/** @brief Amortissement des ressorts des widgets, en s^-1 (rapport d'amortissement ~0,55). */
inline constexpr double kSpringDamping{22.0};

/** @brief Fréquence de pulsation des ports libres signalés, en hertz. */
inline constexpr double kPortPulseHz{1.5};
/** @brief Rayon nominal du disque d'un port libre signalé, en unités du monde. */
inline constexpr double kPortHintRadius{0.22};
/** @brief Rayon nominal du disque du port sur lequel l'aperçu est aimanté, en unités du monde. */
inline constexpr double kPortMagnetRadius{0.30};
/** @brief Amplitude relative de la pulsation du rayon des disques de ports. */
inline constexpr double kPortPulseAmplitude{0.15};
/** @brief Échelle de départ du rebond de l'aperçu qui s'aimante. */
inline constexpr double kMagnetBounceScale{1.06};
/** @brief Échelle de départ du rebond d'une pièce posée. */
inline constexpr double kPlaceBounceScale{1.12};
/** @brief Durée du rebond et de l'anneau d'une pièce posée, en secondes. */
inline constexpr double kPlaceBounceSeconds{0.25};
/** @brief Rayon final de l'anneau du « clac » de pose, en unités du monde. */
inline constexpr double kPlaceRingRadius{0.9};

/** @brief Fréquence de la pulsation douce des pièces sélectionnées, en hertz. */
inline constexpr double kSelectionPulseHz{0.8};
/** @brief Part maximale de miel pâle mêlée au miel des pièces sélectionnées, de 0 à 1. */
inline constexpr double kSelectionPulseAmount{0.35};
/** @brief Opacité du remplissage du rectangle de sélection, de 0 à 1. */
inline constexpr double kSelectionBoxFill{0.13};
/** @brief Épaisseur du bord du rectangle de sélection, en pixels à l'échelle 1. */
inline constexpr double kSelectionBoxBorder{2.0};
/** @brief Rayon des coins du rectangle de sélection, en pixels à l'échelle 1. */
inline constexpr double kSelectionBoxRadius{8.0};
/** @brief Hauteur de soulèvement d'un groupe glissé, en unités du monde. */
inline constexpr double kLiftHeight{0.15};
/** @brief Échelle d'un groupe soulevé autour de son centre. */
inline constexpr double kLiftScale{1.03};
/** @brief Opacité maximale de l'ombre au sol d'un groupe soulevé, de 0 à 1. */
inline constexpr double kLiftShadowAlpha{0.38};
/** @brief Amortissement du retour d'un groupe refusé, proche du critique : sans rebond, en s^-1. */
inline constexpr double kReturnSpringDamping{38.0};
/** @brief Durée de la secousse d'une pièce qui refuse d'être soulevée, en secondes. */
inline constexpr double kShakeSeconds{0.3};
/** @brief Amplitude initiale de la secousse latérale, en unités du monde. */
inline constexpr double kShakeAmplitude{0.12};
/** @brief Nombre d'allers-retours de la secousse pendant sa durée. */
inline constexpr double kShakeCycles{3.0};
/** @brief Opacité du fantôme d'un groupe collé, de 0 à 1. */
inline constexpr double kGhostAlpha{0.78};
/** @brief Durée du clin d'œil des pièces copiées, en secondes. */
inline constexpr double kWinkSeconds{0.42};
/** @brief Nombre d'éclats du clin d'œil pendant sa durée. */
inline constexpr double kWinkFlashes{2.0};
/** @brief Intensité de la lueur miel additive au sommet d'un éclat, de 0 à 1. */
inline constexpr double kWinkGlow{0.7};
/** @brief Intensité de la lueur additive qui éclaircit le fantôme d'un collage, de 0 à 1. */
inline constexpr double kGhostGlow{0.35};
/** @brief Gonflement relatif maximal d'une pièce copiée au sommet d'un éclat. */
inline constexpr double kWinkScale{0.05};
/** @brief Durée d'apparition ou de disparition de la mise en évidence d'un levier survolé. */
inline constexpr double kLeverHoverSeconds{0.12};
/** @brief Durée du refus d'un levier (tremblement et lueur rose terre), en secondes. */
inline constexpr double kLeverRefusalSeconds{0.45};
/** @brief Amplitude du tremblement d'un levier refusé, en fraction de la course des lames. */
inline constexpr double kLeverWiggleAmount{0.14};
/** @brief Nombre d'à-coups du levier refusé pendant sa durée. */
inline constexpr double kLeverWiggleCycles{3.0};
/** @brief Rayon minimal de la zone de clic d'un levier à l'écran, en pixels logiques. */
inline constexpr double kLeverMinPickPixels{20.0};
/** @brief Rayon du disque miel qui signale un levier survolé, en unités du monde. */
inline constexpr double kLeverCueRadius{0.26};

/** @brief Voile brun chaud posé sur le jeu derrière le menu Options (opacité maximale). */
inline constexpr Rgba kVeil{58, 44, 32, 120};
/** @brief Rayon des coins du panneau Options à l'échelle 1, en pixels logiques. */
inline constexpr double kOptionsPanelRadius{24.0};
/** @brief Rayon des coins des cases de touche du menu Options à l'échelle 1. */
inline constexpr double kOptionsKeyRadius{12.0};
/** @brief Taille du titre du menu Options à l'échelle 1, en pixels logiques. */
inline constexpr double kOptionsTitleTextSize{32.0};
/** @brief Taille des intitulés de section du menu à l'échelle 1. */
inline constexpr double kOptionsSectionTextSize{16.0};
/** @brief Taille des libellés des champs, entrées, actions et boutons à l'échelle 1. */
inline constexpr double kOptionsTextSize{17.0};
/** @brief Taille minimale d'un libellé réduit pour tenir dans sa case, à l'échelle 1. */
inline constexpr double kOptionsMinTextSize{11.0};
/** @brief Épaisseur du « socle » des cases de touche, qui évoque une touche de clavier. */
inline constexpr double kKeycapDepth{3.0};
/** @brief Taille du texte du message bref affiché en haut de l'écran, à l'échelle 1. */
inline constexpr double kToastTextSize{16.0};

} // namespace tinytracks::ui::theme
