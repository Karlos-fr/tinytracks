/**
 * @file menu.hpp
 * @brief Layout et capture des entrées du menu de démonstration bilingue.
 */
#pragma once

#include "platform/common/input.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

/** @brief Composants d'interface indépendants du moteur graphique. */
namespace tinytracks::ui {

/** @brief Rectangle en pixels logiques. */
struct Rect {
    /** @brief Abscisse du bord gauche. */
    double x{};
    /** @brief Ordonnée du bord supérieur. */
    double y{};
    /** @brief Largeur du rectangle. */
    double width{};
    /** @brief Hauteur du rectangle. */
    double height{};

    /**
     * @brief Teste si un point est dans le rectangle semi-ouvert.
     * @param point Position écran.
     * @return Vrai si le point est à l'intérieur.
     */
    [[nodiscard]] bool contains(core::Vec2 point) const noexcept {
        return point.x >= x && point.y >= y && point.x < x + width && point.y < y + height;
    }
};

/** @brief Géométrie du menu recalculée selon le viewport. */
struct MenuLayout {
    /** @brief Visibilité du menu si le viewport est assez grand. */
    bool visible{};
    /** @brief Taille de texte recommandée, en pixels logiques. */
    double textSize{};
    /** @brief Fond et zone de capture. */
    Rect panel{};
    /** @brief Titre. */
    Rect title{};
    /** @brief Bouton de langue. */
    Rect language{};
    /** @brief Bouton de recentrage. */
    Rect recenter{};
    /** @brief Bouton d'orbite accessible au tactile. */
    Rect orbit{};
    /** @brief Libellé du zoom. */
    Rect zoomLabel{};
    /** @brief Piste interactive du curseur de zoom. */
    Rect zoomTrack{};
    /** @brief Visibilité des commandes de l'éditeur sur une surface assez haute. */
    bool editorVisible{};
    /** @brief Libellé de la palette de rails. */
    Rect paletteTitle{};
    /** @brief Boutons des cinq pièces du kit, dans l'ordre de la palette. */
    std::array<Rect, 5> pieces{};
    /** @brief Bouton de rotation de l'aperçu. */
    Rect rotatePiece{};
    /** @brief Bouton de suppression de la sélection. */
    Rect deletePiece{};
};

/**
 * @brief Dimensionne le menu sans dépasser les limites du viewport.
 * @param viewport Dimensions de la surface affichée.
 * @return Layout visible ou vide sur une surface insuffisante.
 */
inline MenuLayout makeMenuLayout(core::Viewport viewport) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 150.0 || viewport.height < 130.0) {
        return {};
    }
    const double scale = std::min({1.25, viewport.width / 280.0, viewport.height / 250.0});
    const double width = 224.0 * scale;
    const auto row = [scale, width](double y, double height) {
        return Rect{18.0 * scale, y * scale, width, height * scale};
    };
    // Le bas du panneau éditeur est à 468 × scale, soit 585 pixels à l'échelle maximale.
    const bool editorVisible = viewport.height >= 590.0;
    return {
        true,
        18.0 * scale,
        {8.0 * scale, 8.0 * scale, 244.0 * scale, (editorVisible ? 460.0 : 228.0) * scale},
        row(18.0, 25.0),
        row(47.0, 36.0),
        row(88.0, 36.0),
        row(129.0, 36.0),
        row(172.0, 20.0),
        row(195.0, 28.0),
        editorVisible,
        row(228.0, 18.0),
        {row(248.0, 26.0), row(278.0, 26.0), row(308.0, 26.0), row(338.0, 26.0), row(368.0, 26.0)},
        row(398.0, 28.0),
        row(430.0, 28.0)};
}

/** @brief Commandes produites par les widgets et indication de capture. */
struct MenuActions {
    /** @brief Vrai si les actions caméra/monde ne doivent pas être appliquées. */
    bool consumed{};
    /** @brief Bascule de langue demandée. */
    bool toggleLanguage{};
    /** @brief Recentrage demandé. */
    bool recenter{};
    /** @brief Rotation ponctuelle demandée. */
    bool orbit{};
    /** @brief Nouvelle valeur normalisée du curseur, si modifiée. */
    std::optional<double> zoom;
    /** @brief Index du type choisi dans la palette, si activé. */
    std::optional<std::size_t> piece;
    /** @brief Rotation de l'aperçu demandée. */
    bool rotatePiece{};
    /** @brief Suppression de la sélection demandée. */
    bool deletePiece{};
};

/** @brief Capture un geste UI jusqu'à sa fin pour éviter toute interaction avec le monde. */
class MenuController {
public:
    /**
     * @brief Traite les entrées avec priorité des widgets sur le monde.
     * @param layout Géométrie de l'image actuelle.
     * @param input Actions normalisées de cette image.
     * @return Commandes du menu et indication de capture.
     */
    [[nodiscard]] MenuActions process(const MenuLayout &layout,
                                      const platform::InputActions &input) noexcept {
        MenuActions result{};
        if (!layout.visible || input.cancel) {
            result.consumed = capture_ != Capture::None;
            reset();
            return result;
        }
        if (input.pressed && layout.panel.contains(input.pointer)) {
            capture_ = Capture::Panel;
            if (layout.language.contains(input.pointer)) {
                capture_ = Capture::Language;
            } else if (layout.recenter.contains(input.pointer)) {
                capture_ = Capture::Recenter;
            } else if (layout.orbit.contains(input.pointer)) {
                capture_ = Capture::Orbit;
            } else if (layout.zoomTrack.contains(input.pointer)) {
                capture_ = Capture::Zoom;
            } else if (layout.editorVisible) {
                for (std::size_t index = 0; index < layout.pieces.size(); ++index) {
                    if (layout.pieces[index].contains(input.pointer)) {
                        capture_ =
                            static_cast<Capture>(static_cast<unsigned>(Capture::Piece0) + index);
                    }
                }
                if (layout.rotatePiece.contains(input.pointer)) {
                    capture_ = Capture::RotatePiece;
                } else if (layout.deletePiece.contains(input.pointer)) {
                    capture_ = Capture::DeletePiece;
                }
            }
        }
        result.consumed = capture_ != Capture::None || layout.panel.contains(input.pointer);
        if (capture_ == Capture::Zoom && (input.down || input.released) &&
            std::isfinite(input.pointer.x)) {
            result.zoom = std::clamp(
                (input.pointer.x - layout.zoomTrack.x) / layout.zoomTrack.width, 0.0, 1.0);
        }
        if (input.released) {
            if (input.tap) {
                result.toggleLanguage =
                    capture_ == Capture::Language && layout.language.contains(input.pointer);
                result.recenter =
                    capture_ == Capture::Recenter && layout.recenter.contains(input.pointer);
                result.orbit = capture_ == Capture::Orbit && layout.orbit.contains(input.pointer);
                const auto captureValue = static_cast<unsigned>(capture_);
                const auto firstPiece = static_cast<unsigned>(Capture::Piece0);
                if (captureValue >= firstPiece &&
                    captureValue < firstPiece + layout.pieces.size()) {
                    const auto index = captureValue - firstPiece;
                    if (layout.pieces[index].contains(input.pointer)) {
                        result.piece = index;
                    }
                }
                result.rotatePiece =
                    capture_ == Capture::RotatePiece && layout.rotatePiece.contains(input.pointer);
                result.deletePiece =
                    capture_ == Capture::DeletePiece && layout.deletePiece.contains(input.pointer);
            }
            reset();
        }
        return result;
    }

    /**
     * @brief Libère toute capture, par exemple lors d'une suspension.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        capture_ = Capture::None;
    }

private:
    /** @brief Widget propriétaire du geste principal. */
    enum class Capture : std::uint8_t {
        /** @brief Aucun widget. */
        None,
        /** @brief Fond du menu. */
        Panel,
        /** @brief Bouton de langue. */
        Language,
        /** @brief Bouton de recentrage. */
        Recenter,
        /** @brief Bouton de rotation. */
        Orbit,
        /** @brief Curseur de zoom. */
        Zoom,
        /** @brief Première des cinq pièces de la palette. */
        Piece0,
        /** @brief Deuxième pièce de la palette. */
        Piece1,
        /** @brief Troisième pièce de la palette. */
        Piece2,
        /** @brief Quatrième pièce de la palette. */
        Piece3,
        /** @brief Cinquième pièce de la palette. */
        Piece4,
        /** @brief Rotation de l'aperçu. */
        RotatePiece,
        /** @brief Suppression de la sélection. */
        DeletePiece,
    };
    /** @brief Capture active jusqu'à la fin du geste. */
    Capture capture_{Capture::None};
};

} // namespace tinytracks::ui
