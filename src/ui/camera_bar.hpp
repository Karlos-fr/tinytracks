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
    /** @brief Point de vue mémorisé 1 : clic pour y revenir, appui long pour l'enregistrer. */
    View1,
    /** @brief Point de vue mémorisé 2. */
    View2,
    /** @brief Point de vue mémorisé 3. */
    View3,
    /** @brief Point de vue mémorisé 4. */
    View4,
};

/** @brief Nombre de boutons de la colonne de caméra. */
inline constexpr std::size_t kCameraButtonCount{7};
/** @brief Nombre de boutons de points de vue, dans la colonne de gauche (N8.5). */
inline constexpr std::size_t kCameraViewButtons{4};
/** @brief Durée d'un appui long sur un bouton (enregistrement d'un point de vue), en secondes. */
inline constexpr double kCameraHoldSeconds{0.6};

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

/**
 * @brief Donne l'emplacement de point de vue d'un bouton (N8.5).
 * @param button Bouton connu.
 * @return Emplacement de 1 à kCameraViewButtons, ou absence pour les autres boutons.
 */
[[nodiscard]] constexpr std::optional<int> cameraViewSlot(CameraButton button) noexcept {
    const auto index = cameraButtonIndex(button);
    const auto first = cameraButtonIndex(CameraButton::View1);
    if (index < first || index >= first + kCameraViewButtons) {
        return std::nullopt;
    }
    return static_cast<int>(index - first) + 1;
}

/** @brief Géométrie de la colonne de caméra, recalculée selon le viewport. */
struct CameraBarLayout {
    /** @brief Faux si la surface est trop petite pour l'afficher. */
    bool visible{};
    /** @brief Facteur d'échelle appliqué aux dimensions de référence. */
    double scale{1.0};
    /** @brief Panneau arrondi des trois fonctions de caméra, au bord droit. */
    Rect panel{};
    /** @brief Panneau arrondi des points de vue mémorisés, à gauche du premier (N8.5). */
    Rect viewsPanel{};
    /** @brief Carré de chaque bouton rond, dans l'ordre de CameraButton. */
    std::array<Rect, kCameraButtonCount> buttons{};
};

/**
 * @brief Place les colonnes de caméra au bord droit, au-dessus du compteur de vitesse et sous la
 *        bande de la barre d'outils : les trois fonctions contre le bord, les quatre points de
 *        vue juste à gauche, toutes deux alignées en bas.
 *
 * Les bandes réservées suivent l'échelle de la barre d'outils et du compteur
 * (theme::heightScale) ; seule l'échelle des colonnes est réduite si la plus haute ne tient pas
 * entre les deux.
 * @param viewport Dimensions de la surface affichée, en pixels logiques.
 * @return Disposition visible, ou invisible sur une surface trop petite ou invalide.
 */
[[nodiscard]] inline CameraBarLayout makeCameraBarLayout(core::Viewport viewport) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 120.0 || viewport.height < 80.0) {
        return {};
    }
    constexpr auto kMainCount = static_cast<double>(kCameraButtonCount - kCameraViewButtons);
    constexpr auto kViewCount = static_cast<double>(kCameraViewButtons);
    constexpr double kMainHeight = 2.0 * kCameraPanelPadding + kMainCount * kCameraButtonSize +
                                   (kMainCount - 1.0) * kCameraButtonGap;
    constexpr double kViewsHeight = 2.0 * kCameraPanelPadding + kViewCount * kCameraButtonSize +
                                    (kViewCount - 1.0) * kCameraButtonGap;
    constexpr double kTallest = std::max(kMainHeight, kViewsHeight);
    // Bandes réservées à l'échelle 1 : barre d'outils en haut, compteur de vitesse en bas.
    constexpr double kTopBand =
        2.0 * theme::kMargin + theme::kTileSize + 2.0 * theme::kPanelPadding + theme::kMargin;
    constexpr double kBottomBand = 2.0 * (theme::kMargin + kDialInset + kDialRadius);
    // La barre d'outils et le compteur ne dépassent jamais cette échelle.
    const double bandScale = std::max(theme::heightScale(viewport.height), theme::kNarrowScale);
    const double top = kTopBand * bandScale;
    const double bottom = viewport.height - kBottomBand * bandScale;
    double scale = std::min(bandScale, (bottom - top) / kTallest);
    scale = std::max(scale, theme::kNarrowScale);
    CameraBarLayout layout{};
    layout.visible = true;
    layout.scale = scale;
    const double width = (kCameraButtonSize + 2.0 * kCameraPanelPadding) * scale;
    const double x = viewport.width - theme::kMargin * scale - width;
    const double mainHeight = kMainHeight * scale;
    layout.panel = {x, std::max(top, bottom - mainHeight), width, mainHeight};
    const double viewsHeight = kViewsHeight * scale;
    layout.viewsPanel = {x - kCameraButtonGap * scale - width, std::max(top, bottom - viewsHeight),
                         width, viewsHeight};
    const double size = kCameraButtonSize * scale;
    const double step = size + kCameraButtonGap * scale;
    const double inset = kCameraPanelPadding * scale;
    for (std::size_t index = 0; index < kCameraButtonCount; ++index) {
        const bool view = cameraViewSlot(static_cast<CameraButton>(index)).has_value();
        const Rect &owner = view ? layout.viewsPanel : layout.panel;
        const std::size_t row = view ? index - cameraButtonIndex(CameraButton::View1) : index;
        layout.buttons[index] = {owner.x + inset, owner.y + inset + static_cast<double>(row) * step,
                                 size, size};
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
    /** @brief Bouton au cadre plein : point de vue enregistré (N8.5). */
    std::array<bool, kCameraButtonCount> marked{};
};

/** @brief Commandes produites par la colonne pendant une image. */
struct CameraBarActions {
    /** @brief Vrai si le pointeur appartient à la colonne : le monde ne doit pas le traiter. */
    bool consumed{};
    /** @brief Bouton cliqué (appui puis relâchement sur lui), ou absence. */
    std::optional<CameraButton> clicked;
    /**
     * @brief Bouton tenu kCameraHoldSeconds sans quitter le disque (équivalent tactile de
     *        Ctrl+chiffre), ou absence ; le relâchement qui suit n'est pas un clic.
     */
    std::optional<CameraButton> held;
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
    /** @brief Vrai pour un point de vue enregistré, dessiné en cadre plein. */
    bool marked{};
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
            holdSeconds_ = 0.0;
            held_ = false;
        }
        if (capturing_) {
            result.consumed = true;
            const bool onCapture =
                capture_ && hit.button == capture_ && context.enabled[cameraButtonIndex(*capture_)];
            // Appui long : le doigt ou le bouton reste sur le disque ; le quitter recommence.
            holdSeconds_ = onCapture && input.down ? holdSeconds_ + dt : 0.0;
            if (!held_ && holdSeconds_ >= kCameraHoldSeconds) {
                held_ = true;
                result.held = capture_;
            }
            if (input.released || !input.down) {
                if (input.released && onCapture && !held_) {
                    result.clicked = capture_;
                }
                capturing_ = false;
                capture_.reset();
                held_ = false;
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
            view.marked = context.marked[index];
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
        if (!layout.panel.contains(pointer) && !layout.viewsPanel.contains(pointer)) {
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
    /** @brief Durée de l'appui en cours sur le bouton capté, en secondes. */
    double holdSeconds_{};
    /** @brief Vrai si l'appui en cours a déjà émis un appui long. */
    bool held_{};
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
