/**
 * @file camera_bar.hpp
 * @brief Colonne de boutons ronds des fonctions de caméra (N8), au bord droit de l'écran :
 *        disposition, capture du pointeur, appui long, survol et animations, sans Raylib.
 */
#pragma once

#include "core/geometry.hpp"
#include "platform/common/input.hpp"
#include "ui/rect.hpp"
#include "ui/speedometer.hpp"
#include "ui/theme.hpp"
#include "ui/tween.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Bouton de la colonne de caméra, de haut en bas. */
enum class CameraButton : std::uint8_t {
    /** @brief Vue d'ensemble : tout le circuit vu du dessus (N8.1). */
    Overview,
    /** @brief Caméra embarquée sur le véhicule choisi, ou le suivant (N8.2). */
    Onboard,
    /** @brief Poursuite du train actif de loin (N8.3). */
    Chase,
};

/** @brief Nombre de boutons de la colonne de caméra. */
inline constexpr std::size_t kCameraButtonCount{3};

/** @brief Diamètre d'un bouton de caméra, à l'échelle 1, en pixels logiques. */
inline constexpr double kCameraButtonSize{40.0};
/** @brief Espace entre deux boutons de la colonne, à l'échelle 1. */
inline constexpr double kCameraButtonGap{6.0};
/** @brief Marge intérieure du panneau autour des boutons, à l'échelle 1. */
inline constexpr double kCameraPanelPadding{6.0};
/** @brief Échelle d'un bouton survolé. */
inline constexpr double kCameraHoverScale{1.1};
/** @brief Échelle d'un bouton enfoncé. */
inline constexpr double kCameraPressScale{0.9};
/** @brief Durée du fondu d'apparition ou de disparition de la colonne, en secondes. */
inline constexpr double kCameraFadeSeconds{0.2};

/**
 * @brief Donne l'index d'un bouton dans les tableaux de la colonne.
 * @param button Bouton connu.
 * @return Rang de haut en bas.
 */
[[nodiscard]] constexpr std::size_t cameraButtonIndex(CameraButton button) noexcept {
    return static_cast<std::size_t>(button);
}

/** @brief Géométrie de la colonne de caméra, recalculée selon le viewport. */
struct CameraBarLayout {
    /** @brief Faux si la surface est trop petite pour l'afficher. */
    bool visible{};
    /** @brief Facteur d'échelle appliqué aux dimensions de référence. */
    double scale{1.0};
    /** @brief Panneau arrondi qui contient les boutons. */
    Rect panel{};
    /** @brief Carré de chaque bouton rond, de haut en bas. */
    std::array<Rect, kCameraButtonCount> buttons{};
};

/**
 * @brief Place la colonne au bord droit, au-dessus du compteur de vitesse et sous la bande de
 *        la barre d'outils.
 *
 * L'échelle est celle de la hauteur de la fenêtre (theme::heightScale), réduite si la colonne
 * ne tient pas entre la barre d'outils et le compteur.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
[[nodiscard]] inline CameraBarLayout makeCameraBarLayout(core::Viewport viewport) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 120.0 || viewport.height < 80.0) {
        return {};
    }
    constexpr auto kCount = static_cast<double>(kCameraButtonCount);
    constexpr double kColumnHeight =
        2.0 * kCameraPanelPadding + kCount * kCameraButtonSize + (kCount - 1.0) * kCameraButtonGap;
    // Bandes réservées à l'échelle 1 : barre d'outils en haut, compteur de vitesse en bas.
    constexpr double kTopBand =
        2.0 * theme::kMargin + theme::kTileSize + 2.0 * theme::kPanelPadding + theme::kMargin;
    constexpr double kBottomBand = 2.0 * (theme::kMargin + kDialInset + kDialRadius);
    double scale = theme::heightScale(viewport.height);
    scale = std::min(scale, viewport.height / (kTopBand + kColumnHeight + kBottomBand));
    scale = std::max(scale, theme::kNarrowScale);
    CameraBarLayout layout{};
    layout.visible = true;
    layout.scale = scale;
    const double width = (kCameraButtonSize + 2.0 * kCameraPanelPadding) * scale;
    const double height = kColumnHeight * scale;
    const double x = viewport.width - theme::kMargin * scale - width;
    const double y = std::max(kTopBand * scale, viewport.height - kBottomBand * scale - height);
    layout.panel = {x, y, width, height};
    const double size = kCameraButtonSize * scale;
    double top = y + kCameraPanelPadding * scale;
    for (auto &button : layout.buttons) {
        button = {x + kCameraPanelPadding * scale, top, size, size};
        top += size + kCameraButtonGap * scale;
    }
    return layout;
}

/**
 * @brief Donne un indicateur vrai pour chaque bouton de la colonne.
 * @param none Aucun paramètre.
 * @return Tableau entièrement vrai, valeur par défaut de la disponibilité des boutons.
 */
[[nodiscard]] constexpr std::array<bool, kCameraButtonCount> allCameraButtons() noexcept {
    std::array<bool, kCameraButtonCount> flags{};
    for (auto &flag : flags) {
        flag = true;
    }
    return flags;
}

/** @brief État du jeu dont dépend l'apparence de la colonne. */
struct CameraBarContext {
    /** @brief Vrai si la colonne doit s'effacer (menu Options visible). */
    bool hidden{};
    /** @brief Disponibilité de chaque bouton ; un bouton grisé n'émet rien. */
    std::array<bool, kCameraButtonCount> enabled{allCameraButtons()};
    /** @brief Bouton entouré de miel : mode de caméra en cours. */
    std::array<bool, kCameraButtonCount> active{};
};

/** @brief Commandes produites par la colonne pendant une image. */
struct CameraBarActions {
    /** @brief Vrai si le pointeur appartient à la colonne : le monde ne doit pas le traiter. */
    bool consumed{};
    /** @brief Bouton cliqué (appui puis relâchement sur lui), ou absence. */
    std::optional<CameraButton> clicked;
};

/** @brief Apparence animée d'un bouton pour l'image courante. */
struct CameraButtonView {
    /** @brief Carré du bouton au repos, avant échelle. */
    Rect bounds{};
    /** @brief Échelle animée autour du centre (1 au repos). */
    double scale{1.0};
    /** @brief Vrai si le pointeur survole le bouton. */
    bool hovered{};
    /** @brief Vrai pour le mode de caméra en cours (anneau miel). */
    bool active{};
    /** @brief Faux pour une commande indisponible, dessinée grisée. */
    bool enabled{true};
};

/** @brief Vue en lecture seule de la colonne, transmise au renderer. */
struct CameraBarView {
    /** @brief Disposition de l'image. */
    CameraBarLayout layout{};
    /** @brief Opacité de toute la colonne, de 0 (cachée) à 1. */
    double alpha{};
    /** @brief Apparence de chaque bouton, de haut en bas. */
    std::array<CameraButtonView, kCameraButtonCount> buttons{};
    /** @brief Bouton décrit par l'info-bulle, conservé pendant son fondu, ou absence. */
    std::optional<CameraButton> tooltip;
    /** @brief Opacité de l'info-bulle, de 0 à 1. */
    double tooltipAlpha{};
};

/**
 * @brief Contrôleur de la colonne de caméra : capture, clics, survol, info-bulle et ressorts.
 *
 * Un geste commencé sur la colonne lui appartient jusqu'au relâchement ; un geste commencé
 * ailleurs qui la traverse n'est pas capté (glissement de caméra, rectangle de sélection).
 */
class CameraBarController {
public:
    /**
     * @brief Traite les entrées de l'image et fait avancer les animations.
     * @param context Disponibilité, mode en cours et effacement de la colonne.
     * @param input Actions normalisées de l'image.
     * @param viewport Dimensions de la surface, en pixels logiques.
     * @param seconds Durée réelle de l'image, en secondes.
     * @return Bouton cliqué et indication de capture du pointeur.
     */
    [[nodiscard]] CameraBarActions update(const CameraBarContext &context,
                                          const platform::InputActions &input,
                                          core::Viewport viewport, double seconds) noexcept {
        const double dt = std::isfinite(seconds) && seconds > 0.0 ? seconds : 0.0;
        const auto layout = makeCameraBarLayout(viewport);
        const bool shown = layout.visible && !context.hidden;
        alpha_ = approachLinear(alpha_, shown ? 1.0 : 0.0, kCameraFadeSeconds, dt);
        CameraBarActions result{};
        const auto hit = shown ? hitTest(layout, input.pointer) : Hit{};
        if (input.pressed && hit.inside) {
            capturing_ = true;
            capture_ = hit.button;
        }
        if (capturing_) {
            result.consumed = true;
            if (input.released || !input.down) {
                if (input.released && capture_ && hit.button == capture_ &&
                    context.enabled[cameraButtonIndex(*capture_)]) {
                    result.clicked = capture_;
                }
                capturing_ = false;
                capture_.reset();
            }
        } else if (hit.inside && !input.down && !input.released) {
            // Survol sans geste en cours : la molette et l'aperçu ne traversent pas la colonne.
            result.consumed = true;
        }
        updateHover(capturing_ || !input.down ? hit.button : std::nullopt, dt);
        for (std::size_t index = 0; index < kCameraButtonCount; ++index) {
            const auto button = static_cast<CameraButton>(index);
            double wanted = 1.0;
            if (hit.button == button && context.enabled[index]) {
                wanted = capturing_ && capture_ == button ? kCameraPressScale : kCameraHoverScale;
            }
            advanceSpring(springs_[index], wanted, theme::kSpringStiffness, theme::kSpringDamping,
                          dt);
            auto &view = view_.buttons[index];
            view.bounds = layout.buttons[index];
            view.scale = springs_[index].value;
            view.hovered = hit.button == button;
            view.active = context.active[index];
            view.enabled = context.enabled[index];
        }
        view_.layout = layout;
        view_.alpha = alpha_;
        return result;
    }

    /**
     * @brief Consulte l'état à dessiner, calculé lors du dernier update.
     * @param none Aucun paramètre.
     * @return Vue en lecture seule, valable jusqu'au prochain update.
     */
    [[nodiscard]] const CameraBarView &view() const noexcept {
        return view_;
    }

    /**
     * @brief Revient à l'état initial : rien de capté, animations au repos, colonne cachée.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        *this = CameraBarController{};
    }

private:
    /** @brief Élément de la colonne désigné par le pointeur. */
    struct Hit {
        /** @brief Vrai si le pointeur est sur le panneau (bouton ou fond). */
        bool inside{};
        /** @brief Bouton sous le pointeur, ou absence sur le fond du panneau. */
        std::optional<CameraButton> button;
    };

    /**
     * @brief Détermine l'élément de la colonne sous le pointeur.
     * @param layout Disposition de l'image, visible.
     * @param pointer Position du pointeur en pixels logiques.
     * @return Bouton (disque) ou fond du panneau, ou rien hors du panneau.
     */
    [[nodiscard]] static Hit hitTest(const CameraBarLayout &layout, core::Vec2 pointer) noexcept {
        Hit hit{};
        if (!layout.panel.contains(pointer)) {
            return hit;
        }
        hit.inside = true;
        for (std::size_t index = 0; index < kCameraButtonCount; ++index) {
            const auto &bounds = layout.buttons[index];
            const auto center = bounds.center();
            if (std::hypot(pointer.x - center.x, pointer.y - center.y) <= bounds.width * 0.5) {
                hit.button = static_cast<CameraButton>(index);
            }
        }
        return hit;
    }

    /**
     * @brief Met à jour le survol, sa minuterie et le fondu de l'info-bulle.
     * @param hovered Bouton survolé, ou absence.
     * @param dt Durée réelle de l'image, en secondes.
     * @return Aucun (void).
     */
    void updateHover(std::optional<CameraButton> hovered, double dt) noexcept {
        if (hovered != hovered_) {
            hovered_ = hovered;
            hoverSeconds_ = 0.0;
        } else {
            hoverSeconds_ += dt;
        }
        const bool show = hovered_.has_value() && hoverSeconds_ >= theme::kTooltipDelay;
        if (show) {
            view_.tooltip = hovered_;
        }
        view_.tooltipAlpha =
            approachLinear(view_.tooltipAlpha, show ? 1.0 : 0.0, theme::kTooltipFadeSeconds, dt);
        if (view_.tooltipAlpha <= 0.0) {
            view_.tooltip.reset();
        }
    }

    /**
     * @brief Construit les ressorts des boutons au repos (échelle 1, vitesse nulle).
     * @param none Aucun paramètre.
     * @return Un ressort par bouton.
     */
    [[nodiscard]] static constexpr std::array<SpringState, kCameraButtonCount>
    restingButtons() noexcept {
        std::array<SpringState, kCameraButtonCount> springs{};
        for (auto &spring : springs) {
            spring = SpringState{1.0, 0.0};
        }
        return springs;
    }

    /** @brief Opacité courante de la colonne. */
    double alpha_{};
    /** @brief Vrai si un geste commencé sur la colonne est en cours. */
    bool capturing_{};
    /** @brief Bouton où le geste capté a commencé, ou absence (fond du panneau). */
    std::optional<CameraButton> capture_;
    /** @brief Bouton survolé à l'image précédente. */
    std::optional<CameraButton> hovered_;
    /** @brief Durée de survol continu de hovered_, en secondes. */
    double hoverSeconds_{};
    /** @brief Ressorts de l'échelle des boutons. */
    std::array<SpringState, kCameraButtonCount> springs_{restingButtons()};
    /** @brief Vue calculée lors du dernier update. */
    CameraBarView view_{};
};

} // namespace tinytracks::ui
