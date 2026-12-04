/**
 * @file draw_interface.cpp
 * @brief Dessine l'interface 2D : barre d'outils, menu déroulant, info-bulle, colonne de
 *        caméra, menu Options, message bref, compteur de vitesse, horloge du ciel et rectangle de
 *        sélection.
 */
#include "rendering/draw_interface.hpp"

#include "rendering/draw_helpers.hpp"
#include "ui/theme.hpp"
#include "ui/tween.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

namespace {

/**
 * @brief Élargissement de chaque couche des ombres douces, en pixels à l'échelle 1 : des couches
 *        de plus en plus larges et transparentes font un flou bon marché, sans shader.
 */
constexpr std::array<float, 3> kSoftShadowSpread{0.0F, 1.5F, 3.0F};

/** @brief Poids de l'opacité de chaque couche des ombres douces, dans l'ordre de kSoftShadowSpread. */
constexpr std::array<double, 3> kSoftShadowWeight{0.5, 0.3, 0.2};

/**
 * @brief Construit un rectangle de taille donnée centré sur un point.
 * @param center Centre en pixels logiques.
 * @param width Largeur en pixels logiques.
 * @param height Hauteur en pixels logiques.
 * @return Rectangle Raylib centré.
 */
Rectangle centeredRect(Vector2 center, float width, float height) noexcept {
    return {center.x - width * 0.5F, center.y - height * 0.5F, width, height};
}

/**
 * @brief Dessine un rectangle aux coins arrondis d'un rayon exprimé en pixels.
 * @param rect Rectangle à remplir.
 * @param radius Rayon des coins en pixels, réduit si le rectangle est trop petit.
 * @param color Couleur de remplissage.
 * @return Aucun (void).
 */
void fillRounded(Rectangle rect, float radius, Color color) {
    const float shortest = std::min(rect.width, rect.height);
    if (shortest <= 0.0F || color.a == 0) {
        return;
    }
    DrawRectangleRounded(rect, std::min(1.0F, 2.0F * radius / shortest), 24, color);
}

/**
 * @brief Dessine une ombre portée douce sous un rectangle arrondi, en trois couches.
 * @param rect Rectangle qui projette l'ombre.
 * @param radius Rayon des coins en pixels.
 * @param scale Échelle de l'interface, pour le décalage et le flou.
 * @param alpha Opacité globale de l'élément, de 0 à 1.
 * @return Aucun (void).
 */
void drawSoftShadow(Rectangle rect, float radius, float scale, double alpha) {
    namespace theme = ui::theme;
    const float offset = static_cast<float>(theme::kShadowOffset) * scale;
    for (std::size_t layer = 0; layer < kSoftShadowSpread.size(); ++layer) {
        const float spread = kSoftShadowSpread[layer] * scale;
        fillRounded({rect.x - spread, rect.y + offset - spread * 0.5F, rect.width + 2.0F * spread,
                     rect.height + 2.0F * spread},
                    radius + spread,
                    toColor(theme::kShadow, alpha * kSoftShadowWeight[layer] * 1.6));
    }
}

/**
 * @brief Dessine une ombre portée douce sous un disque.
 * @param center Centre du disque.
 * @param radius Rayon du disque en pixels.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité globale, de 0 à 1.
 * @return Aucun (void).
 */
void drawSoftCircleShadow(Vector2 center, float radius, float scale, double alpha) {
    namespace theme = ui::theme;
    const float offset = static_cast<float>(theme::kShadowOffset) * scale;
    for (std::size_t layer = 0; layer < kSoftShadowSpread.size(); ++layer) {
        DrawCircleV({center.x, center.y + offset}, radius + kSoftShadowSpread[layer] * scale,
                    toColor(theme::kShadow, alpha * kSoftShadowWeight[layer] * 1.6));
    }
}

/**
 * @brief Dessine un triangle quel que soit le sens de ses sommets.
 *
 * Raylib élimine les triangles 2D dans le sens horaire ; dessiner les deux ordres évite d'avoir
 * à raisonner sur l'orientation, un seul des deux étant effectivement rasterisé.
 * @param first Premier sommet.
 * @param second Deuxième sommet.
 * @param third Troisième sommet.
 * @param color Couleur de remplissage.
 * @return Aucun (void).
 */
void fillTriangle(Vector2 first, Vector2 second, Vector2 third, Color color) {
    DrawTriangle(first, second, third, color);
    DrawTriangle(first, third, second, color);
}

/** @brief Alignement horizontal d'un libellé dans sa case. */
enum class TextAlign : std::uint8_t {
    /** @brief Aligné à gauche de la case. */
    Left,
    /** @brief Centré dans la case. */
    Center,
};

/**
 * @brief Arrondit une taille de texte de référence à l'échelle de l'interface.
 * @param reference Taille à l'échelle 1, en pixels logiques.
 * @param scale Échelle de l'interface.
 * @return Taille entière en pixels, au moins 1.
 */
float uiTextSize(double reference, float scale) noexcept {
    return std::max(1.0F, std::round(static_cast<float>(reference) * scale));
}

/**
 * @brief Agrandit ou réduit un rectangle d'interface autour de son centre.
 * @param bounds Rectangle au repos, en pixels logiques.
 * @param scale Facteur d'échelle animé (1 au repos).
 * @return Rectangle Raylib mis à l'échelle.
 */
Rectangle scaledAround(ui::Rect bounds, double scale) noexcept {
    const auto center = bounds.center();
    return centeredRect({static_cast<float>(center.x), static_cast<float>(center.y)},
                        static_cast<float>(bounds.width * scale),
                        static_cast<float>(bounds.height * scale));
}

/**
 * @brief Dessine un libellé sur une ligne, réduit si nécessaire pour tenir dans sa case.
 * @param font Police de l'interface.
 * @param text Texte UTF-8 à dessiner ; rien n'est dessiné s'il est vide.
 * @param box Case qui contient le texte, centré verticalement.
 * @param size Taille souhaitée, en pixels.
 * @param minSize Taille minimale acceptée avant débordement.
 * @param color Couleur du texte.
 * @param align Alignement horizontal dans la case.
 * @return Aucun (void).
 */
void drawFittedText(const Font &font, const std::string &text, Rectangle box, float size,
                    float minSize, Color color, TextAlign align) {
    if (text.empty() || color.a == 0) {
        return;
    }
    float fitted = size;
    Vector2 measured = MeasureTextEx(font, text.c_str(), fitted, 0.0F);
    while (measured.x > box.width && fitted > minSize) {
        fitted = std::max(minSize, fitted - 1.0F);
        measured = MeasureTextEx(font, text.c_str(), fitted, 0.0F);
    }
    const float x = align == TextAlign::Center ? box.x + (box.width - measured.x) * 0.5F : box.x;
    const float y = box.y + (box.height - measured.y) * 0.5F;
    DrawTextEx(font, text.c_str(), {std::round(x), std::round(y)}, fitted, 0.0F, color);
}

/**
 * @brief Dessine un message sur une ou deux lignes centrées, coupé entre deux mots.
 * @param font Police de l'interface.
 * @param text Texte UTF-8 du message.
 * @param box Zone du message.
 * @param size Taille souhaitée, en pixels.
 * @param color Couleur du texte.
 * @return Aucun (void).
 */
void drawWrappedText(const Font &font, const std::string &text, Rectangle box, float size,
                     Color color) {
    if (text.empty() || color.a == 0) {
        return;
    }
    if (MeasureTextEx(font, text.c_str(), size, 0.0F).x <= box.width) {
        drawFittedText(font, text, box, size, size, color, TextAlign::Center);
        return;
    }
    // Coupure à l'espace le plus proche du milieu : deux lignes de longueurs voisines.
    const std::size_t middle = text.size() / 2;
    std::size_t cut = std::string::npos;
    for (std::size_t offset = 0; offset < middle; ++offset) {
        if (text[middle + offset] == ' ') {
            cut = middle + offset;
            break;
        }
        if (text[middle - offset] == ' ') {
            cut = middle - offset;
            break;
        }
    }
    if (cut == std::string::npos) {
        drawFittedText(font, text, box, size, size * 0.6F, color, TextAlign::Center);
        return;
    }
    const float lineSize = std::max(1.0F, std::round(size * 0.9F));
    const float half = box.height * 0.5F;
    drawFittedText(font, text.substr(0, cut), {box.x, box.y, box.width, half}, lineSize,
                   lineSize * 0.7F, color, TextAlign::Center);
    drawFittedText(font, text.substr(cut + 1), {box.x, box.y + half, box.width, half}, lineSize,
                   lineSize * 0.7F, color, TextAlign::Center);
}

/**
 * @brief Dessine un trait aux extrémités arrondies, comme une graduation de jouet.
 * @param from Première extrémité.
 * @param to Seconde extrémité.
 * @param thickness Épaisseur en pixels.
 * @param color Couleur du trait.
 * @return Aucun (void).
 */
void drawRoundedLine(Vector2 from, Vector2 to, float thickness, Color color) {
    DrawLineEx(from, to, thickness, color);
    DrawCircleV(from, thickness * 0.5F, color);
    DrawCircleV(to, thickness * 0.5F, color);
}

/**
 * @brief Dessine un texte centré sur un point.
 * @param font Police de l'interface.
 * @param text Texte UTF-8, rien n'est dessiné s'il est vide.
 * @param center Centre du texte, en pixels.
 * @param size Taille en pixels.
 * @param color Couleur du texte.
 * @return Aucun (void).
 */
void drawCenteredText(const Font &font, const std::string &text, Vector2 center, float size,
                      Color color) {
    if (text.empty() || color.a == 0) {
        return;
    }
    const Vector2 measured = MeasureTextEx(font, text.c_str(), size, 0.0F);
    DrawTextEx(font, text.c_str(),
               {std::round(center.x - measured.x * 0.5F), std::round(center.y - measured.y * 0.5F)},
               size, 0.0F, color);
}

/**
 * @brief Dessine l'icône du bouton rond : un petit tronçon de voie stylisé (rails et traverses).
 * @param center Centre du bouton.
 * @param size Échelle d'affichage du bouton (échelle d'interface × animation).
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawRailIcon(Vector2 center, float size, Color color) {
    const float tieWidth = 4.0F * size;
    const float tieHeight = 20.0F * size;
    for (const float offset : {-9.0F, 0.0F, 9.0F}) {
        fillRounded(centeredRect({center.x + offset * size, center.y}, tieWidth, tieHeight),
                    tieWidth * 0.5F, color);
    }
    const float railLength = 28.0F * size;
    const float railThickness = 3.6F * size;
    for (const float offset : {-5.5F, 5.5F}) {
        fillRounded(centeredRect({center.x, center.y + offset * size}, railLength, railThickness),
                    railThickness * 0.5F, color);
    }
}

/**
 * @brief Dessine une flèche circulaire tournant dans le sens horaire.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawRotateIcon(Vector2 center, float size, Color color) {
    const float radius = 10.0F * size;
    const float thickness = 3.6F * size;
    constexpr float kStart = 20.0F;
    constexpr float kEnd = 290.0F;
    DrawRing(center, radius - thickness * 0.5F, radius + thickness * 0.5F, kStart, kEnd, 40, color);
    DrawCircleV({center.x + radius * std::cos(kStart * DEG2RAD),
                 center.y + radius * std::sin(kStart * DEG2RAD)},
                thickness * 0.5F, color);
    // Pointe de flèche à l'extrémité de l'arc, orientée selon la tangente (sens horaire à l'écran).
    const float angle = kEnd * DEG2RAD;
    const Vector2 radial{std::cos(angle), std::sin(angle)};
    const Vector2 tangent{-radial.y, radial.x};
    const Vector2 base{center.x + radial.x * radius, center.y + radial.y * radius};
    const float head = 6.5F * size;
    const float length = 7.0F * size;
    fillTriangle({base.x + radial.x * head, base.y + radial.y * head},
                 {base.x - radial.x * head, base.y - radial.y * head},
                 {base.x + tangent.x * length, base.y + tangent.y * length}, color);
}

/**
 * @brief Dessine une petite corbeille aux formes arrondies.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond, utilisée pour creuser les rainures du corps.
 * @return Aucun (void).
 */
void drawTrashIcon(Vector2 center, float size, Color color, Color background) {
    const Rectangle body =
        centeredRect({center.x, center.y + 3.5F * size}, 17.0F * size, 19.0F * size);
    fillRounded(body, 4.0F * size, color);
    fillRounded(centeredRect({center.x, center.y - 8.5F * size}, 24.0F * size, 4.0F * size),
                2.0F * size, color);
    fillRounded(centeredRect({center.x, center.y - 11.5F * size}, 9.0F * size, 5.0F * size),
                2.0F * size, color);
    for (const float offset : {-4.0F, 0.0F, 4.0F}) {
        fillRounded(centeredRect({center.x + offset * size, center.y + 4.0F * size}, 2.0F * size,
                                 11.0F * size),
                    1.0F * size, background);
    }
}

/**
 * @brief Dessine une feuille arrondie à bord épais : contour d'encre et intérieur du fond.
 * @param sheet Rectangle extérieur de la feuille, en pixels.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur du contour.
 * @param background Couleur de l'intérieur, qui masque ce qui est dessous.
 * @return Aucun (void).
 */
void drawIconSheet(Rectangle sheet, float size, Color color, Color background) {
    const float border = 3.0F * size;
    fillRounded(sheet, 3.5F * size, color);
    fillRounded({sheet.x + border, sheet.y + border, sheet.width - 2.0F * border,
                 sheet.height - 2.0F * border},
                1.5F * size, background);
}

/**
 * @brief Dessine l'icône Copier : deux feuilles décalées, la seconde portant deux lignes.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond, utilisée pour évider les feuilles.
 * @return Aucun (void).
 */
void drawCopyIcon(Vector2 center, float size, Color color, Color background) {
    drawIconSheet(
        centeredRect({center.x - 4.5F * size, center.y - 4.5F * size}, 15.0F * size, 18.0F * size),
        size, color, background);
    const Vector2 front{center.x + 4.5F * size, center.y + 4.5F * size};
    drawIconSheet(centeredRect(front, 15.0F * size, 18.0F * size), size, color, background);
    for (const float offset : {-2.5F, 2.5F}) {
        fillRounded(centeredRect({front.x, front.y + offset * size}, 7.0F * size, 2.2F * size),
                    1.1F * size, color);
    }
}

/**
 * @brief Dessine l'icône Pont / viaduc : une poutre en treillis trapézoïdale sur son tablier,
 *        portée par deux piles.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawBridgeIcon(Vector2 center, float size, Color color) {
    const float bar = 2.4F * size;
    const auto at = [center, size](float x, float y) {
        return Vector2{center.x + x * size, center.y + y * size};
    };
    // Tablier et deux piles trapues.
    fillRounded(centeredRect(at(0.0F, 4.0F), 32.0F * size, 3.6F * size), 1.6F * size, color);
    for (const float side : {-10.0F, 10.0F}) {
        fillRounded(centeredRect(at(side, 10.5F), 4.6F * size, 10.0F * size), 1.4F * size, color);
    }
    // Treillis : montants inclinés, membrure haute et V de Warren.
    const std::array<Vector2, 7> nodes{at(-15.0F, 3.0F), at(-8.0F, -8.0F), at(-4.0F, 3.0F),
                                       at(0.0F, -8.0F),  at(4.0F, 3.0F),   at(8.0F, -8.0F),
                                       at(15.0F, 3.0F)};
    for (std::size_t index = 0; index + 1 < nodes.size(); ++index) {
        DrawLineEx(nodes[index], nodes[index + 1], bar, color);
    }
    DrawLineEx(nodes[1], nodes[5], bar, color);
    for (const auto &node : nodes) {
        DrawCircleV(node, bar * 0.5F, color);
    }
}

/**
 * @brief Dessine l'icône Voitures : une petite voiture de profil, habitacle et deux roues.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond de la tuile, pour les vitres et les moyeux.
 * @return Aucun (void).
 */
void drawCarIcon(Vector2 center, float size, Color color, Color background) {
    const auto at = [center, size](float x, float y) {
        return Vector2{center.x + x * size, center.y + y * size};
    };
    fillRounded(centeredRect(at(0.0F, 2.5F), 30.0F * size, 9.0F * size), 3.5F * size, color);
    fillRounded(centeredRect(at(-1.0F, -4.0F), 17.0F * size, 8.0F * size), 3.0F * size, color);
    fillRounded(centeredRect(at(-1.0F, -3.5F), 12.5F * size, 4.6F * size), 1.6F * size, background);
    for (const float side : {-8.5F, 8.5F}) {
        DrawCircleV(at(side, 7.5F), 4.4F * size, color);
        DrawCircleV(at(side, 7.5F), 1.8F * size, background);
    }
}

/**
 * @brief Dessine l'icône Annuler ou Rétablir : un arc en demi-cercle terminé par une pointe,
 *        à gauche pour revenir en arrière, à droite pour aller de l'avant.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param forward Vrai pour Rétablir (pointe à droite), faux pour Annuler (pointe à gauche).
 * @return Aucun (void).
 */
void drawHistoryIcon(Vector2 center, float size, Color color, bool forward) {
    const Vector2 hub{center.x, center.y + 3.0F * size};
    const float radius = 8.5F * size;
    const float thickness = 2.6F * size;
    // Demi-cercle supérieur (les angles de Raylib croissent vers le bas de l'écran).
    DrawRing(hub, radius - thickness * 0.5F, radius + thickness * 0.5F, 180.0F, 360.0F, 24, color);
    const float side = forward ? 1.0F : -1.0F;
    // Pointe à l'extrémité choisie, tournée vers le bas ; l'autre bout reçoit un arrondi.
    const Vector2 tip{hub.x + side * radius, hub.y};
    fillTriangle({tip.x - 5.0F * size, tip.y - 0.5F * size},
                 {tip.x + 5.0F * size, tip.y - 0.5F * size}, {tip.x, tip.y + 6.5F * size}, color);
    DrawCircleV({hub.x - side * radius, hub.y}, thickness * 0.5F, color);
}

/**
 * @brief Dessine l'icône Coller : une planchette à pince portant une flèche vers le bas.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param background Couleur du fond, utilisée pour évider la planchette.
 * @return Aucun (void).
 */
void drawPasteIcon(Vector2 center, float size, Color color, Color background) {
    drawIconSheet(centeredRect({center.x, center.y + 2.0F * size}, 21.0F * size, 24.0F * size),
                  size, color, background);
    // Pince : une barrette pleine à cheval sur le bord supérieur, évidée en son milieu.
    const Rectangle clip =
        centeredRect({center.x, center.y - 10.0F * size}, 11.0F * size, 6.0F * size);
    fillRounded(clip, 2.5F * size, color);
    fillRounded(centeredRect({center.x, center.y - 10.5F * size}, 4.0F * size, 2.0F * size),
                1.0F * size, background);
    // Flèche vers le bas : la copie se dépose sur le plateau.
    const float shaft = 2.6F * size;
    fillRounded(centeredRect({center.x, center.y + 0.5F * size}, shaft, 8.0F * size), shaft * 0.5F,
                color);
    fillTriangle({center.x - 5.0F * size, center.y + 3.5F * size},
                 {center.x + 5.0F * size, center.y + 3.5F * size},
                 {center.x, center.y + 9.0F * size}, color);
}

/**
 * @brief Dessine une tuile de la barre : fond, anneau actif et contenu (vignette ou icône).
 * @param tile Apparence animée de la tuile.
 * @param thumbnail Vignette de la pièce, ou nullptr pour une commande.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu du panneau, de 0 à 1.
 * @return Aucun (void).
 */
void drawTile(const ui::ToolbarTileView &tile, const Texture2D *thumbnail, float scale,
              double alpha) {
    namespace theme = ui::theme;
    using ui::ToolKind;
    const auto center = tile.bounds.center();
    const float zoom = static_cast<float>(tile.scale);
    const Vector2 middle{static_cast<float>(center.x), static_cast<float>(center.y - tile.lift)};
    const float side = static_cast<float>(tile.bounds.width) * zoom;
    const Rectangle rect = centeredRect(middle, side, side);
    const float radius = static_cast<float>(theme::kCornerRadius) * scale * zoom;
    if (tile.hovered || tile.active) {
        drawSoftShadow(rect, radius, scale * 0.7F, alpha);
    }
    const auto background = tile.active ? theme::kHoneyLight : theme::kCreamLight;
    fillRounded(rect, radius, toColor(background, alpha));
    if (tile.active) {
        const float ring = 3.0F * scale;
        DrawRectangleRoundedLinesEx(
            {rect.x + ring * 0.5F, rect.y + ring * 0.5F, rect.width - ring, rect.height - ring},
            std::min(1.0F, 2.0F * radius / side), 24, ring, toColor(theme::kHoney, alpha));
    }
    const float iconScale = scale * zoom;
    if (tile.kind == ToolKind::Piece) {
        if (thumbnail != nullptr) {
            const float inner = side * 0.86F;
            const auto width = static_cast<float>(thumbnail->width);
            const auto height = static_cast<float>(thumbnail->height);
            // Les RenderTexture sont stockées à l'envers : hauteur source négative.
            DrawTexturePro(*thumbnail, {0.0F, 0.0F, width, -height},
                           centeredRect(middle, inner, inner), {0.0F, 0.0F}, 0.0F,
                           toColor({255, 255, 255, 255}, alpha));
        }
        return;
    }
    if (tile.kind == ToolKind::Rotate) {
        drawRotateIcon(middle, iconScale, toColor(theme::kTextBrown, alpha));
        return;
    }
    if (tile.kind == ToolKind::Bridge) {
        drawBridgeIcon(middle, iconScale,
                       toColor(tile.enabled ? theme::kTextBrown : theme::kDisabled, alpha));
        return;
    }
    if (tile.kind == ToolKind::Car) {
        drawCarIcon(middle, iconScale, toColor(theme::kTextBrown, alpha),
                    toColor(background, alpha));
        return;
    }
    if (tile.kind == ToolKind::Undo || tile.kind == ToolKind::Redo) {
        drawHistoryIcon(middle, iconScale,
                        toColor(tile.enabled ? theme::kTextBrown : theme::kDisabled, alpha),
                        tile.kind == ToolKind::Redo);
        return;
    }
    if (tile.kind == ToolKind::Copy || tile.kind == ToolKind::Paste) {
        const auto ink = tile.enabled ? theme::kTextBrown : theme::kDisabled;
        if (tile.kind == ToolKind::Copy) {
            drawCopyIcon(middle, iconScale, toColor(ink, alpha), toColor(background, alpha));
        } else {
            drawPasteIcon(middle, iconScale, toColor(ink, alpha), toColor(background, alpha));
        }
        return;
    }
    const auto ink = !tile.enabled  ? theme::kDisabled
                     : tile.hovered ? theme::kRose
                                    : theme::kTextBrown;
    drawTrashIcon(middle, iconScale, toColor(ink, alpha), toColor(background, alpha));
}

/**
 * @brief Recherche la vignette d'une pièce de la palette.
 * @param frame Image contenant les identifiants catalogue des pièces.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param piece Index de la pièce dans la palette.
 * @return Texture non propriétaire, ou nullptr si la pièce ou sa vignette manquent.
 */
const Texture2D *
pieceThumbnail(const RenderFrame &frame,
               const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
               std::size_t piece) {
    if (piece >= frame.pieceModels.size()) {
        return nullptr;
    }
    const auto found = thumbnails.find(frame.pieceModels[piece]);
    return found == thumbnails.end() ? nullptr : &found->second.texture;
}

/**
 * @brief Dessine l'étiquette de rayon d'une pièce groupée, en pastille en bas à droite de sa
 *        tuile.
 * @param text Étiquette traduite ; rien n'est dessiné si elle est vide.
 * @param tile Rectangle de la tuile à son échelle animée.
 * @param scale Échelle de l'interface multipliée par celle de la tuile.
 * @param font Police de l'interface.
 * @param alpha Opacité, de 0 à 1.
 * @return Aucun (void).
 */
void drawBadge(std::string_view text, Rectangle tile, float scale, const Font &font, double alpha) {
    namespace theme = ui::theme;
    if (text.empty() || alpha <= 0.0) {
        return;
    }
    const std::string label(text);
    const float size =
        std::max(1.0F, std::round(static_cast<float>(theme::kBadgeTextSize) * scale));
    const Vector2 measured = MeasureTextEx(font, label.c_str(), size, 0.0F);
    const float padX = 4.0F * scale;
    const float padY = 1.0F * scale;
    const float inset = 3.0F * scale;
    const Rectangle pill{std::round(tile.x + tile.width - inset - measured.x - 2.0F * padX),
                         std::round(tile.y + tile.height - inset - measured.y - 2.0F * padY),
                         std::round(measured.x + 2.0F * padX),
                         std::round(measured.y + 2.0F * padY)};
    fillRounded(pill, pill.height * 0.5F, toColor(theme::kSageDark, alpha));
    DrawTextEx(font, label.c_str(), {pill.x + padX, pill.y + padY}, size, 0.0F,
               toColor(theme::kCreamLight, alpha));
}

/**
 * @brief Dessine le chevron centré sous une tuile de groupe, qui pivote vers le haut à
 *        l'ouverture du menu.
 * @param tile Rectangle de la tuile à son échelle animée.
 * @param turn Rotation de 0 (pointe en bas) à 1 (pointe en haut), dépassement compris.
 * @param scale Échelle de l'interface multipliée par celle de la tuile.
 * @param alpha Opacité, de 0 à 1.
 * @return Aucun (void).
 */
void drawChevron(Rectangle tile, double turn, float scale, double alpha) {
    namespace theme = ui::theme;
    // Sous la tuile, dans la marge du panneau : la vignette ne le masque jamais.
    const Vector2 center{tile.x + tile.width * 0.5F, tile.y + tile.height + 4.0F * scale};
    const float half = 3.5F * scale;
    const auto angle = static_cast<float>(turn * std::numbers::pi);
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    // Triangle pointe en bas tourné autour de son centre (sens trigonométrique écran).
    const auto rotate = [&](float x, float y) {
        return Vector2{center.x + x * cosine - y * sine, center.y + x * sine + y * cosine};
    };
    fillTriangle(rotate(-half, -half * 0.5F), rotate(half, -half * 0.5F), rotate(0.0F, half * 0.7F),
                 toColor(theme::kSageDark, alpha));
}

/**
 * @brief Dessine le menu déroulant du groupe ouvert : panneau qui s'allonge sous sa tuile et
 *        variantes qui tombent en cascade.
 * @param frame Image contenant la vue de la barre, les pièces et leurs étiquettes.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawFlyout(const RenderFrame &frame,
                const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
                const Font &font) {
    namespace theme = ui::theme;
    const auto &flyout = frame.toolbar.flyout;
    if (flyout.alpha <= 0.0 || flyout.count == 0 || flyout.panel.height <= 0.0) {
        return;
    }
    const auto scale = static_cast<float>(frame.toolbar.layout.scale);
    const Rectangle panel = toRaylib(flyout.panel);
    const float radius = static_cast<float>(theme::kCornerRadius + theme::kFlyoutPadding) * scale;
    drawSoftShadow(panel, std::min(radius, panel.height * 0.5F), scale, flyout.alpha);
    fillRounded(panel, std::min(radius, panel.height * 0.5F), toColor(theme::kCream, flyout.alpha));
    // Découpe au panneau, élargie pour laisser respirer une tuile grossie par le survol.
    const float spill = 6.0F * scale;
    BeginScissorMode(static_cast<int>(panel.x - spill), static_cast<int>(panel.y - spill),
                     static_cast<int>(std::ceil(panel.width + 2.0F * spill)),
                     static_cast<int>(std::ceil(panel.height + 2.0F * spill)));
    for (const bool front : {false, true}) {
        for (std::size_t index = 0; index < flyout.count; ++index) {
            const auto &item = flyout.items[index];
            const bool raised = item.hovered || item.scale > 1.001;
            if (raised != front || item.alpha <= 0.0) {
                continue;
            }
            ui::ToolbarTileView tile{};
            tile.bounds = item.bounds;
            tile.scale = item.scale;
            tile.lift = item.lift;
            tile.hovered = item.hovered;
            tile.active = item.active;
            tile.piece = item.piece;
            const double alpha = flyout.alpha * item.alpha;
            drawTile(tile, pieceThumbnail(frame, thumbnails, item.piece), scale, alpha);
            const auto center = item.bounds.center();
            const auto side = static_cast<float>(item.bounds.width * item.scale);
            const Rectangle rect = centeredRect(
                {static_cast<float>(center.x), static_cast<float>(center.y - item.lift)}, side,
                side);
            if (item.piece < frame.pieceBadges.size()) {
                drawBadge(frame.pieceBadges[item.piece], rect,
                          scale * static_cast<float>(item.scale), font, alpha);
            }
        }
    }
    EndScissorMode();
}

/**
 * @brief Dessine une icône de section ou d'onglet du menu Options, trait épais aux bouts ronds.
 * @param section Section illustrée (Keys : touche de clavier).
 * @param center Centre de l'icône, en pixels.
 * @param size Côté de l'icône, en pixels.
 * @param ink Couleur du trait.
 * @return Aucun (void).
 */
void drawOptionsIcon(ui::OptionsSection section, Vector2 center, float size, Color ink) {
    using ui::OptionsSection;
    const float r = size * 0.5F;
    const float line = std::max(1.5F, size * 0.11F);
    const auto stroke = [&](Vector2 from, Vector2 to) { drawRoundedLine(from, to, line, ink); };
    const auto ring = [&](Vector2 at, float radius) {
        DrawRing(at, radius - line * 0.5F, radius + line * 0.5F, 0.0F, 360.0F, 36, ink);
    };
    switch (section) {
    case OptionsSection::Language: {
        // Globe : cercle, méridien en ellipse, équateur et deux parallèles.
        ring(center, r * 0.82F);
        DrawEllipseLines(static_cast<int>(center.x), static_cast<int>(center.y), r * 0.36F,
                         r * 0.82F, ink);
        DrawEllipseLines(static_cast<int>(center.x), static_cast<int>(center.y), r * 0.37F,
                         r * 0.83F, ink);
        stroke({center.x - r * 0.8F, center.y}, {center.x + r * 0.8F, center.y});
        stroke({center.x - r * 0.62F, center.y - r * 0.42F},
               {center.x + r * 0.62F, center.y - r * 0.42F});
        stroke({center.x - r * 0.62F, center.y + r * 0.42F},
               {center.x + r * 0.62F, center.y + r * 0.42F});
        break;
    }
    case OptionsSection::Circuit:
        // Bout de voie : deux rails et trois traverses.
        for (const float dy : {-0.5F, 0.0F, 0.5F}) {
            stroke({center.x - r * 0.75F, center.y + dy * r * 1.2F},
                   {center.x + r * 0.75F, center.y + dy * r * 1.2F});
        }
        stroke({center.x - r * 0.4F, center.y - r * 0.85F},
               {center.x - r * 0.4F, center.y + r * 0.85F});
        stroke({center.x + r * 0.4F, center.y - r * 0.85F},
               {center.x + r * 0.4F, center.y + r * 0.85F});
        break;
    case OptionsSection::Ambience:
        // Soleil : disque et huit rayons.
        DrawCircleV(center, r * 0.4F, ink);
        for (int ray = 0; ray < 8; ++ray) {
            const float angle = static_cast<float>(ray) * std::numbers::pi_v<float> / 4.0F;
            const Vector2 dir{std::cos(angle), std::sin(angle)};
            stroke({center.x + dir.x * r * 0.62F, center.y + dir.y * r * 0.62F},
                   {center.x + dir.x * r * 0.88F, center.y + dir.y * r * 0.88F});
        }
        break;
    case OptionsSection::DayLength:
        // Horloge : cadran et deux aiguilles.
        ring(center, r * 0.82F);
        stroke(center, {center.x, center.y - r * 0.52F});
        stroke(center, {center.x + r * 0.38F, center.y + r * 0.12F});
        break;
    case OptionsSection::Weather:
        // Nuage : trois bosses sur une base arrondie.
        DrawCircleV({center.x - r * 0.38F, center.y + r * 0.12F}, r * 0.36F, ink);
        DrawCircleV({center.x + r * 0.05F, center.y - r * 0.18F}, r * 0.48F, ink);
        DrawCircleV({center.x + r * 0.45F, center.y + r * 0.14F}, r * 0.34F, ink);
        DrawRectangleRounded({center.x - r * 0.72F, center.y + r * 0.05F, r * 1.48F, r * 0.44F},
                             1.0F, 12, ink);
        break;
    case OptionsSection::Season: {
        // Feuille : limbe en amande, nervure et pétiole.
        const Vector2 tip{center.x + r * 0.62F, center.y - r * 0.62F};
        const Vector2 base{center.x - r * 0.5F, center.y + r * 0.5F};
        const Vector2 side{-(tip.y - base.y) * 0.32F, (tip.x - base.x) * 0.32F};
        const Vector2 middle{(tip.x + base.x) * 0.5F, (tip.y + base.y) * 0.5F};
        // Sommets dans le sens trigonométrique à l'écran (y vers le bas), sinon Raylib les élimine.
        DrawTriangle(tip, base, {middle.x + side.x, middle.y + side.y}, ink);
        DrawTriangle(tip, {middle.x - side.x, middle.y - side.y}, base, ink);
        DrawCircleV({middle.x + side.x * 0.55F, middle.y + side.y * 0.55F}, r * 0.3F, ink);
        DrawCircleV({middle.x - side.x * 0.55F, middle.y - side.y * 0.55F}, r * 0.3F, ink);
        stroke(base, {center.x - r * 0.82F, center.y + r * 0.82F});
        break;
    }
    case OptionsSection::Quality: {
        // Étincelles : une grande étoile à quatre branches et une petite.
        const auto sparkle = [&](Vector2 at, float radius) {
            DrawTriangle({at.x, at.y - radius}, {at.x - radius * 0.28F, at.y},
                         {at.x + radius * 0.28F, at.y}, ink);
            DrawTriangle({at.x - radius * 0.28F, at.y}, {at.x, at.y + radius},
                         {at.x + radius * 0.28F, at.y}, ink);
            DrawTriangle({at.x - radius, at.y}, {at.x, at.y + radius * 0.28F},
                         {at.x, at.y - radius * 0.28F}, ink);
            DrawTriangle({at.x, at.y - radius * 0.28F}, {at.x, at.y + radius * 0.28F},
                         {at.x + radius, at.y}, ink);
        };
        sparkle({center.x - r * 0.15F, center.y + r * 0.1F}, r * 0.75F);
        sparkle({center.x + r * 0.55F, center.y - r * 0.55F}, r * 0.32F);
        break;
    }
    case OptionsSection::Structures:
        // Pont : tablier et arche.
        stroke({center.x - r * 0.85F, center.y - r * 0.3F},
               {center.x + r * 0.85F, center.y - r * 0.3F});
        DrawRing({center.x, center.y + r * 0.55F}, r * 0.55F - line * 0.5F, r * 0.55F + line * 0.5F,
                 180.0F, 360.0F, 24, ink);
        stroke({center.x - r * 0.85F, center.y - r * 0.3F},
               {center.x - r * 0.85F, center.y + r * 0.6F});
        stroke({center.x + r * 0.85F, center.y - r * 0.3F},
               {center.x + r * 0.85F, center.y + r * 0.6F});
        break;
    case OptionsSection::DepthBlur:
        // Objectif : bague, lentille et reflet.
        ring(center, r * 0.82F);
        DrawCircleV(center, r * 0.42F, ink);
        DrawCircleV({center.x - r * 0.14F, center.y - r * 0.14F}, r * 0.12F,
                    Color{255, 251, 244, ink.a});
        break;
    case OptionsSection::Keys:
        // Touche de clavier : cabochon arrondi et sa lettre.
        DrawRectangleRoundedLinesEx({center.x - r * 0.8F, center.y - r * 0.7F, r * 1.6F, r * 1.4F},
                                    0.4F, 12, line, ink);
        stroke({center.x - r * 0.3F, center.y + r * 0.2F},
               {center.x + r * 0.3F, center.y + r * 0.2F});
        break;
    }
}

/**
 * @brief Donne la couleur du médaillon de l'icône d'une section.
 * @param section Section illustrée.
 * @return Couleur du thème, chaude ou fraîche selon le sujet.
 */
ui::theme::Rgba optionsIconTint(ui::OptionsSection section) noexcept {
    namespace theme = ui::theme;
    using ui::OptionsSection;
    switch (section) {
    case OptionsSection::Language:
        return theme::kSage;
    case OptionsSection::Circuit:
        return theme::kWood;
    case OptionsSection::Ambience:
        return theme::kHoney;
    case OptionsSection::DayLength:
        return theme::kRose;
    case OptionsSection::Weather:
        return theme::kSky;
    case OptionsSection::Season:
        return theme::kSage;
    case OptionsSection::Quality:
        return theme::kBrass;
    case OptionsSection::Structures:
        return theme::kBrick;
    case OptionsSection::DepthBlur:
        return theme::kSageDark;
    case OptionsSection::Keys:
        break;
    }
    return theme::kSage;
}

/**
 * @brief Dessine l'anneau de focus clavier autour d'un élément du menu.
 * @param rect Élément mis à l'échelle.
 * @param radius Rayon des coins de l'élément, en pixels.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @return Aucun (void).
 */
void drawFocusRing(Rectangle rect, float radius, float scale, double alpha) {
    namespace theme = ui::theme;
    const float gap = 3.0F * scale;
    const Rectangle ring{rect.x - gap, rect.y - gap, rect.width + 2.0F * gap,
                         rect.height + 2.0F * gap};
    const float shortest = std::min(ring.width, ring.height);
    DrawRectangleRoundedLinesEx(ring, std::min(1.0F, 2.0F * (radius + gap) / shortest), 24,
                                2.0F * scale, toColor(theme::kSageDark, alpha));
}

/**
 * @brief Dessine un bouton Circuit du menu Options (pilule crème, miel quand il est choisi).
 * @param item Apparence animée du bouton.
 * @param label Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawCircuitButton(const ui::OptionsItemView &item, const std::string &label, const Font &font,
                       float scale, double alpha, bool keyboardFocus) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    if (item.hovered || item.selected) {
        drawSoftShadow(rect, radius, scale * 0.6F, alpha * (item.selected ? 0.8 : 0.6));
    }
    const auto fill = item.selected  ? theme::kHoneyLight
                      : item.hovered ? theme::kCreamLight
                                     : theme::kCream;
    fillRounded(rect, radius, toColor(fill, alpha));
    const float shortest = std::min(rect.width, rect.height);
    if (item.selected) {
        const float ring = 2.5F * scale;
        DrawRectangleRoundedLinesEx(
            {rect.x + ring * 0.5F, rect.y + ring * 0.5F, rect.width - ring, rect.height - ring},
            1.0F, 24, ring, toColor(theme::kHoney, alpha));
    } else {
        DrawRectangleRoundedLinesEx(rect, std::min(1.0F, 2.0F * radius / shortest), 24,
                                    1.5F * scale, toColor(theme::kWood, alpha * 0.55));
    }
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 8.0F * scale;
    drawFittedText(font, label, {rect.x + pad, rect.y, rect.width - 2.0F * pad, rect.height},
                   uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
                   uiTextSize(theme::kOptionsMinTextSize, scale), toColor(theme::kTextBrown, alpha),
                   TextAlign::Center);
}

/**
 * @brief Dessine une case de touche en forme de touche de clavier, pulsante pendant la capture.
 * @param item Apparence animée de la case.
 * @param label Libellé de la combinaison, du message de capture ou de l'absence de touche.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @param pulse Pulsation de la capture, de 0 à 1.
 * @return Aucun (void).
 */
void drawKeycap(const ui::OptionsItemView &item, const std::string &label, const Font &font,
                float scale, double alpha, bool keyboardFocus, double pulse) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = static_cast<float>(theme::kOptionsKeyRadius) * scale;
    const float depth = static_cast<float>(theme::kKeycapDepth) * scale;
    // Socle plus sombre sous la touche, visible sous son bord inférieur.
    fillRounded(rect, radius, toColor(theme::kWood, alpha * 0.8));
    const Rectangle top{rect.x, rect.y, rect.width, rect.height - depth};
    Color face = toColor(item.hovered ? theme::kCreamLight : theme::kCream, alpha);
    if (item.capturing) {
        face = mixColor(theme::kHoneyLight, theme::kHoney, 0.25 + 0.45 * pulse);
        face.a = static_cast<unsigned char>(std::lround(255.0 * std::clamp(alpha, 0.0, 1.0)));
    }
    fillRounded(top, radius, face);
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const bool unbound = !item.chord && !item.capturing;
    const auto ink = unbound ? theme::kDisabled : theme::kTextBrown;
    const float pad = 6.0F * scale;
    if (item.capturing) {
        // L'invitation est plus longue qu'une touche : elle passe sur deux lignes au besoin.
        drawWrappedText(font, label, {top.x + pad, top.y, top.width - 2.0F * pad, top.height},
                        uiTextSize(theme::kOptionsSectionTextSize, scale), toColor(ink, alpha));
        return;
    }
    drawFittedText(font, label, {top.x + pad, top.y, top.width - 2.0F * pad, top.height},
                   uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
                   uiTextSize(theme::kOptionsMinTextSize, scale), toColor(ink, alpha),
                   TextAlign::Center);
}

/**
 * @brief Dessine le bouton « Réinitialiser les touches » en pilule sauge.
 * @param item Apparence animée du bouton.
 * @param label Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawOptionsButton(const ui::OptionsItemView &item, const std::string &label, const Font &font,
                       float scale, double alpha, bool keyboardFocus) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    drawSoftShadow(rect, radius, scale * 0.7F, alpha * (item.hovered ? 0.9 : 0.6));
    fillRounded(rect, radius, toColor(item.hovered ? theme::kSageDark : theme::kSage, alpha));
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 12.0F * scale;
    drawFittedText(font, label, {rect.x + pad, rect.y, rect.width - 2.0F * pad, rect.height},
                   uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
                   uiTextSize(theme::kOptionsMinTextSize, scale),
                   toColor(theme::kCreamLight, alpha), TextAlign::Center);
}

/**
 * @brief Dessine le bouton rond Fermer, marqué d'une croix aux bouts arrondis.
 * @param item Apparence animée du bouton.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawCloseButton(const ui::OptionsItemView &item, float scale, double alpha,
                     bool keyboardFocus) {
    namespace theme = ui::theme;
    const auto center = item.bounds.center();
    const Vector2 middle{static_cast<float>(center.x), static_cast<float>(center.y)};
    const float radius =
        static_cast<float>(std::min(item.bounds.width, item.bounds.height) * 0.5 * item.scale);
    drawSoftCircleShadow(middle, radius, scale * 0.7F, alpha * 0.7);
    DrawCircleV(middle, radius, toColor(item.hovered ? theme::kRose : theme::kCreamLight, alpha));
    if (item.focused && keyboardFocus) {
        DrawRing(middle, radius + 2.0F * scale, radius + 4.0F * scale, 0.0F, 360.0F, 32,
                 toColor(theme::kSageDark, alpha));
    }
    const float arm = radius * 0.38F;
    const float thick = 3.0F * scale;
    const Color ink = toColor(item.hovered ? theme::kCreamLight : theme::kTextBrown, alpha);
    for (const float sign : {1.0F, -1.0F}) {
        const Vector2 from{middle.x - arm, middle.y - sign * arm};
        const Vector2 to{middle.x + arm, middle.y + sign * arm};
        drawRoundedLine(from, to, thick, ink);
    }
}

/**
 * @brief Dessine le plateau des onglets et la pastille miel de l'onglet actif, qui glisse d'un
 *        onglet à l'autre avec un léger rebond.
 * @param view Vue du menu (plateau, pastille animée).
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @return Aucun (void).
 */
void drawOptionsTabBar(const ui::OptionsMenuView &view, float scale, double alpha) {
    namespace theme = ui::theme;
    const Rectangle tray = toRaylib(view.layout.tabBar);
    const float trayRadius = tray.height * 0.5F;
    // Plateau en creux : crème un peu plus sombre, liseré bois discret.
    fillRounded(tray, trayRadius, toColor(theme::kCream, alpha));
    DrawRectangleRoundedLinesEx(tray, 1.0F, 24, 1.5F * scale, toColor(theme::kWood, alpha * 0.45));
    const Rectangle pill = toRaylib(view.tabIndicator);
    const float radius = pill.height * 0.5F;
    drawSoftShadow(pill, radius, scale * 0.6F, alpha * 0.8);
    fillRounded(pill, radius, toColor(theme::kHoneyLight, alpha));
    const float ring = 2.5F * scale;
    DrawRectangleRoundedLinesEx(
        {pill.x + ring * 0.5F, pill.y + ring * 0.5F, pill.width - ring, pill.height - ring}, 1.0F,
        24, ring, toColor(theme::kHoney, alpha));
}

/**
 * @brief Dessine une languette d'onglet : fond au survol, anneau de focus et nom.
 * @param item Apparence animée de la languette.
 * @param label Nom traduit de l'onglet.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawOptionsTab(const ui::OptionsItemView &item, const std::string &label, const Font &font,
                    float scale, double alpha, bool keyboardFocus) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    // L'onglet actif est porté par la pastille miel animée ; les autres s'éclairent au survol.
    if (item.hovered && !item.selected) {
        fillRounded(rect, radius, toColor(theme::kCreamLight, alpha));
    }
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 8.0F * scale;
    const auto ink = item.selected ? theme::kTextBrown : theme::kSageDark;
    // Petite icône devant le nom : rail (Général), soleil (Graphismes), touche (Touches).
    constexpr std::array<ui::OptionsSection, ui::kOptionsTabCount> kIcons{
        ui::OptionsSection::Circuit, ui::OptionsSection::Ambience, ui::OptionsSection::Keys};
    const float icon = 15.0F * scale * static_cast<float>(item.scale);
    const Vector2 measured = MeasureTextEx(
        font, label.c_str(),
        uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)), 0.0F);
    const float block = std::min(rect.width - 2.0F * pad, icon + 6.0F * scale + measured.x);
    const float start = rect.x + (rect.width - block) * 0.5F;
    if (item.item.index < kIcons.size()) {
        drawOptionsIcon(kIcons[item.item.index], {start + icon * 0.5F, rect.y + rect.height * 0.5F},
                        icon, toColor(ink, alpha));
    }
    const float textLeft = start + icon + 6.0F * scale;
    drawFittedText(
        font, label, {textLeft, rect.y, rect.x + rect.width - pad - textLeft, rect.height},
        uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
        uiTextSize(theme::kOptionsMinTextSize, scale), toColor(ink, alpha), TextAlign::Left);
}

/**
 * @brief Dessine une ligne de réglage : carte crème, médaillon d'icône qui respire doucement
 *        et libellé ; le contrôle est dessiné ensuite par son élément.
 * @param row Ligne complète.
 * @param label Zone du libellé.
 * @param section Section de la ligne.
 * @param text Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param seconds Temps d'animation, en secondes (respiration du médaillon).
 * @return Aucun (void).
 */
void drawSettingRow(Rectangle row, Rectangle label, ui::OptionsSection section,
                    const std::string &text, const Font &font, float scale, double alpha,
                    double seconds) {
    namespace theme = ui::theme;
    fillRounded(row, 14.0F * scale, toColor(theme::kCreamDeep, alpha));
    const float badge = 17.0F * scale;
    // Chaque médaillon respire avec sa propre phase : le panneau vit sans s'agiter.
    const double phase = static_cast<double>(static_cast<int>(section)) * 0.9;
    const float breath =
        1.0F + 0.04F * static_cast<float>(std::sin(seconds * 2.0 * std::numbers::pi / 3.2 + phase));
    const Vector2 center{row.x + 8.0F * scale + badge, row.y + row.height * 0.5F};
    drawSoftCircleShadow(center, badge * breath, scale * 0.5F, alpha * 0.6);
    DrawCircleV(center, badge * breath, toColor(optionsIconTint(section), alpha));
    drawOptionsIcon(section, center, badge * 1.3F * breath, toColor(theme::kCreamLight, alpha));
    drawFittedText(font, text, label, uiTextSize(theme::kOptionsTextSize, scale),
                   uiTextSize(theme::kOptionsMinTextSize, scale), toColor(theme::kTextBrown, alpha),
                   TextAlign::Left);
}

/**
 * @brief Dessine le champ d'une liste déroulante : pilule crème, valeur courante et chevron
 *        qui pivote quand la liste se déplie.
 * @param item Apparence animée du champ.
 * @param label Valeur courante traduite.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @param turn Déroulé de la liste de ce champ, de 0 à 1 (0 si une autre est dépliée) ; le
 *        rebond du ressort peut le porter un peu au-delà de 1.
 * @return Aucun (void).
 */
void drawDropdownField(const ui::OptionsItemView &item, const std::string &label, const Font &font,
                       float scale, double alpha, bool keyboardFocus, double turn) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    drawSoftShadow(rect, radius, scale * 0.5F, alpha * (item.hovered || item.selected ? 0.9 : 0.5));
    fillRounded(
        rect, radius,
        toColor(item.hovered || item.selected ? theme::kHoneyLight : theme::kCreamLight, alpha));
    const float border = (item.selected ? 2.5F : 1.5F) * scale;
    DrawRectangleRoundedLinesEx(
        {rect.x + border * 0.5F, rect.y + border * 0.5F, rect.width - border, rect.height - border},
        1.0F, 24, border,
        toColor(item.selected ? theme::kHoney : theme::kWood, alpha * (item.selected ? 1.0 : 0.6)));
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float pad = 14.0F * scale;
    const float chevronZone = 26.0F * scale;
    drawFittedText(
        font, label,
        {rect.x + pad, rect.y, rect.width - pad - chevronZone - 4.0F * scale, rect.height},
        uiTextSize(theme::kOptionsTextSize, scale * static_cast<float>(item.scale)),
        uiTextSize(theme::kOptionsMinTextSize, scale), toColor(theme::kTextBrown, alpha),
        TextAlign::Left);
    // Chevron : pointe en bas, retourné (pointe en haut) quand la liste est dépliée.
    const Vector2 tip{rect.x + rect.width - pad - 4.0F * scale, rect.y + rect.height * 0.5F};
    const float arm = 5.0F * scale;
    const float flip = static_cast<float>(1.0 - 2.0 * std::clamp(turn, 0.0, 1.2));
    const Color ink = toColor(theme::kSageDark, alpha);
    const float thick = 2.5F * scale;
    const Vector2 left{tip.x - arm, tip.y - arm * 0.5F * flip};
    const Vector2 right{tip.x + arm, tip.y - arm * 0.5F * flip};
    const Vector2 point{tip.x, tip.y + arm * 0.5F * flip};
    drawRoundedLine(left, point, thick, ink);
    drawRoundedLine(point, right, thick, ink);
}

/**
 * @brief Dessine l'interrupteur du flou de profondeur : piste sauge quand il est allumé, bouton
 *        crème qui glisse avec un ressort et s'étire un peu en chemin.
 * @param item Apparence de l'interrupteur.
 * @param position Position du bouton, de 0 (éteint) à 1 (allumé) ; le ressort peut la porter
 *        un peu au-delà des deux bornes.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawSwitch(const ui::OptionsItemView &item, double position, float scale, double alpha,
                bool keyboardFocus) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    const float radius = rect.height * 0.5F;
    const double on = std::clamp(position, 0.0, 1.0);
    Color track = mixColor(theme::kSwitchOff, theme::kSage, on);
    track.a = static_cast<unsigned char>(std::lround(255.0 * std::clamp(alpha, 0.0, 1.0)));
    fillRounded(rect, radius, track);
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, radius, scale, alpha);
    }
    const float knob = radius - 3.5F * scale;
    const float travel = rect.width - 2.0F * radius;
    // Le bouton s'étire pendant la course (dépassement du ressort compris).
    const float stretch =
        1.0F +
        0.35F * static_cast<float>(std::sin(std::clamp(position, -0.2, 1.2) * std::numbers::pi));
    const float x = rect.x + radius + travel * static_cast<float>(position);
    const Rectangle body{x - knob * stretch, rect.y + radius - knob, 2.0F * knob * stretch,
                         2.0F * knob};
    drawSoftShadow(body, knob, scale * 0.5F, alpha * 0.8);
    fillRounded(body, knob, toColor(theme::kCreamLight, alpha));
}

/**
 * @brief Dessine la piste du sélecteur d'ouvrage et sa pastille miel glissante.
 * @param view Vue du menu (segments et pastille animée).
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @return Aucun (void).
 */
void drawSegmentTrack(const ui::OptionsMenuView &view, float scale, double alpha) {
    namespace theme = ui::theme;
    const auto &first = view.layout.structureSegments.front();
    const auto &last = view.layout.structureSegments.back();
    const Rectangle track{static_cast<float>(first.x), static_cast<float>(first.y),
                          static_cast<float>(last.x + last.width - first.x),
                          static_cast<float>(first.height)};
    fillRounded(track, track.height * 0.5F, toColor(theme::kCream, alpha));
    DrawRectangleRoundedLinesEx(track, 1.0F, 24, 1.5F * scale, toColor(theme::kWood, alpha * 0.5));
    const float inset = 3.0F * scale;
    const Rectangle pill = toRaylib(view.segmentIndicator);
    const Rectangle inner{pill.x + inset, pill.y + inset, pill.width - 2.0F * inset,
                          pill.height - 2.0F * inset};
    drawSoftShadow(inner, inner.height * 0.5F, scale * 0.5F, alpha * 0.8);
    fillRounded(inner, inner.height * 0.5F, toColor(theme::kHoneyLight, alpha));
    DrawRectangleRoundedLinesEx(inner, 1.0F, 24, 2.0F * scale, toColor(theme::kHoney, alpha));
}

/**
 * @brief Dessine un segment du sélecteur d'ouvrage : libellé seul, la pastille est commune.
 * @param item Apparence animée du segment.
 * @param label Libellé traduit.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du contenu, de 0 à 1.
 * @param keyboardFocus Vrai si le focus clavier doit être souligné.
 * @return Aucun (void).
 */
void drawSegment(const ui::OptionsItemView &item, const std::string &label, const Font &font,
                 float scale, double alpha, bool keyboardFocus) {
    namespace theme = ui::theme;
    const Rectangle rect = scaledAround(item.bounds, item.scale);
    if (item.focused && keyboardFocus) {
        drawFocusRing(rect, rect.height * 0.5F, scale, alpha);
    }
    const float pad = 8.0F * scale;
    drawFittedText(
        font, label, {rect.x + pad, rect.y, rect.width - 2.0F * pad, rect.height},
        uiTextSize(theme::kOptionsSectionTextSize, scale * static_cast<float>(item.scale)),
        uiTextSize(theme::kOptionsMinTextSize, scale),
        toColor(item.selected ? theme::kTextBrown : theme::kSageDark, alpha), TextAlign::Center);
}

/**
 * @brief Dessine la liste déroulante dépliée : carte crème qui se déroule depuis son champ avec
 *        un rebond, entrées qui apparaissent en cascade, valeur courante cochée.
 * @param view Vue du menu (liste dépliée, déroulé, entrées en fin de items).
 * @param text Textes traduits, au même rang que les éléments.
 * @param font Police de l'interface.
 * @param scale Échelle de l'interface.
 * @param alpha Opacité du menu, de 0 à 1.
 * @return Aucun (void).
 */
void drawDropdownList(const ui::OptionsMenuView &view, const ui::OptionsMenuText &text,
                      const Font &font, float scale, double alpha) {
    namespace theme = ui::theme;
    if (!view.dropdown) {
        return;
    }
    const auto slot = static_cast<std::size_t>(*view.dropdown);
    const Rectangle list = toRaylib(view.layout.dropdownLists[slot]);
    const Rectangle field = toRaylib(view.layout.dropdownFields[slot]);
    const double progress = std::max(0.0, view.dropdownProgress);
    const auto unfold = static_cast<float>(progress);
    // La liste se déroule depuis le bord collé au champ (dessous ou dessus).
    const bool below = list.y >= field.y;
    const float anchor = below ? list.y : list.y + list.height;
    rlPushMatrix();
    rlTranslatef(0.0F, anchor, 0.0F);
    rlScalef(1.0F, 0.6F + 0.4F * unfold, 1.0F);
    rlTranslatef(0.0F, -anchor, 0.0F);
    const double listAlpha = alpha * std::clamp(progress * 1.6, 0.0, 1.0);
    const float radius = 14.0F * scale;
    drawSoftShadow(list, radius, scale * 1.2F, listAlpha);
    fillRounded(list, radius, toColor(theme::kCreamLight, listAlpha));
    DrawRectangleRoundedLinesEx(list,
                                std::min(1.0F, 2.0F * radius / std::min(list.width, list.height)),
                                24, 1.5F * scale, toColor(theme::kHoney, listAlpha * 0.7));
    std::size_t rank = 0;
    for (std::size_t index = 0; index < view.itemCount; ++index) {
        const auto &entry = view.items[index];
        if (entry.item.kind != ui::OptionsItemKind::DropdownEntry) {
            continue;
        }
        // Cascade : chaque entrée suit la précédente de quelques centièmes de seconde.
        const double cascade =
            std::clamp(progress * 1.8 - static_cast<double>(rank) * 0.12, 0.0, 1.0);
        ++rank;
        const double entryAlpha = listAlpha * cascade;
        Rectangle rect = toRaylib(entry.bounds);
        rect.x += (1.0F - static_cast<float>(cascade)) * 10.0F * scale;
        if (entry.focused || entry.hovered) {
            fillRounded(rect, rect.height * 0.5F, toColor(theme::kHoneyLight, entryAlpha));
        }
        const float pad = 14.0F * scale;
        drawFittedText(font, text.items[index],
                       {rect.x + pad, rect.y, rect.width - 2.0F * pad - 16.0F * scale, rect.height},
                       uiTextSize(theme::kOptionsTextSize, scale),
                       uiTextSize(theme::kOptionsMinTextSize, scale),
                       toColor(entry.selected ? theme::kTextBrown : theme::kSageDark, entryAlpha),
                       TextAlign::Left);
        if (entry.selected) {
            // Coche douce : petit disque miel au bout de la ligne.
            DrawCircleV({rect.x + rect.width - pad, rect.y + rect.height * 0.5F}, 5.0F * scale,
                        toColor(theme::kHoney, entryAlpha));
        }
    }
    rlPopMatrix();
}

/**
 * @brief Point du cadran à un angle et un rayon donnés.
 * @param center Centre du cadran, en pixels.
 * @param angle Angle en radians : 0 en haut, positif dans le sens horaire.
 * @param radius Distance au centre, en pixels.
 * @return Position à l'écran.
 */
Vector2 dialPoint(Vector2 center, double angle, float radius) noexcept {
    return {center.x + radius * static_cast<float>(std::sin(angle)),
            center.y - radius * static_cast<float>(std::cos(angle))};
}

/**
 * @brief Convertit un angle de cadran en degrés Raylib (0 vers la droite, sens horaire).
 * @param angle Angle en radians : 0 en haut, positif dans le sens horaire.
 * @return Angle en degrés attendu par DrawRing.
 */
float ringDegrees(double angle) noexcept {
    return static_cast<float>(angle * 180.0 / std::numbers::pi - 90.0);
}

/**
 * @brief Dessine l'icône Vue d'ensemble : un plan carré (quatre coins de cadre) et un petit
 *        circuit ovale au centre.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawOverviewIcon(Vector2 center, float size, Color color) {
    const float bar = 2.6F * size;
    const float half = 11.0F * size;
    const float arm = 5.5F * size;
    for (const float sx : {-1.0F, 1.0F}) {
        for (const float sy : {-1.0F, 1.0F}) {
            const Vector2 corner{center.x + sx * half, center.y + sy * half};
            drawRoundedLine(corner, {corner.x - sx * arm, corner.y}, bar, color);
            drawRoundedLine(corner, {corner.x, corner.y - sy * arm}, bar, color);
        }
    }
    DrawRing(center, 4.0F * size, 4.0F * size + bar, 0.0F, 360.0F, 24, color);
}

/**
 * @brief Dessine l'icône Caméra embarquée : un volant (couronne, moyeu et trois branches).
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawOnboardIcon(Vector2 center, float size, Color color) {
    const float bar = 2.6F * size;
    const float radius = 11.0F * size;
    DrawRing(center, radius - bar, radius, 0.0F, 360.0F, 32, color);
    DrawCircleV(center, 3.2F * size, color);
    // Branches à gauche, à droite et vers le bas, comme un volant vu du siège.
    for (const float degrees : {180.0F, 0.0F, 90.0F}) {
        const float radians = degrees * std::numbers::pi_v<float> / 180.0F;
        const Vector2 tip{center.x + std::cos(radians) * (radius - bar * 0.5F),
                          center.y + std::sin(radians) * (radius - bar * 0.5F)};
        drawRoundedLine(center, tip, bar, color);
    }
}

/**
 * @brief Dessine l'icône Poursuite : une locomotive vue de dessus (rectangle arrondi) suivie de
 *        deux chevrons, comme une caméra qui la talonne.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @return Aucun (void).
 */
void drawChaseIcon(Vector2 center, float size, Color color) {
    const float bar = 2.6F * size;
    DrawRectangleRounded(
        {center.x - 4.5F * size, center.y - 11.0F * size, 9.0F * size, 10.0F * size}, 0.4F, 6,
        color);
    for (const float row : {3.5F, 9.0F}) {
        const Vector2 tip{center.x, center.y + (row - 1.5F) * size};
        drawRoundedLine({center.x - 6.0F * size, center.y + (row + 3.0F) * size}, tip, bar, color);
        drawRoundedLine({center.x + 6.0F * size, center.y + (row + 3.0F) * size}, tip, bar, color);
    }
}

/**
 * @brief Dessine l'icône d'un point de vue mémorisé (N8.5) : son chiffre dans un petit cadre
 *        arrondi, plein si le point de vue est enregistré, en pointillé sinon.
 * @param center Centre de l'icône.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param slot Emplacement, de 1 à 4.
 * @param marked Vrai si un point de vue est enregistré dans l'emplacement.
 * @param font Police de l'interface, pour le chiffre.
 * @return Aucun (void).
 */
void drawViewIcon(Vector2 center, float size, Color color, int slot, bool marked,
                  const Font &font) {
    const float half = 11.0F * size;
    const Rectangle frame{center.x - half, center.y - half, 2.0F * half, 2.0F * half};
    Color ink = color;
    if (marked) {
        // Cadre plein : l'emplacement garde un point de vue, le chiffre se détache en clair.
        DrawRectangleRounded(frame, 0.35F, 6, color);
        ink = toColor(ui::theme::kCreamLight, static_cast<double>(color.a) / 255.0);
    } else {
        // Cadre en pointillé : quatre coins seulement, l'emplacement attend un point de vue.
        const float arm = 4.0F * size;
        for (const float sx : {-1.0F, 1.0F}) {
            for (const float sy : {-1.0F, 1.0F}) {
                const Vector2 corner{center.x + sx * half, center.y + sy * half};
                drawRoundedLine(corner, {corner.x - sx * arm, corner.y}, 2.0F * size, color);
                drawRoundedLine(corner, {corner.x, corner.y - sy * arm}, 2.0F * size, color);
            }
        }
    }
    drawFittedText(font, std::to_string(slot), frame, 19.0F * size, 8.0F, ink, TextAlign::Center);
}

/**
 * @brief Dessine l'icône d'un bouton de la colonne de caméra.
 * @param button Bouton dessiné.
 * @param center Centre du bouton.
 * @param size Échelle d'affichage de l'icône.
 * @param color Couleur de l'icône.
 * @param marked Vrai pour un point de vue enregistré (boutons de points de vue).
 * @param font Police de l'interface, pour les chiffres des points de vue.
 * @return Aucun (void).
 */
void drawCameraIcon(ui::CameraButton button, Vector2 center, float size, Color color, bool marked,
                    const Font &font) {
    if (const auto slot = ui::cameraViewSlot(button)) {
        drawViewIcon(center, size, color, *slot, marked, font);
        return;
    }
    switch (button) {
    case ui::CameraButton::Overview:
        drawOverviewIcon(center, size, color);
        break;
    case ui::CameraButton::Onboard:
        drawOnboardIcon(center, size, color);
        break;
    case ui::CameraButton::Chase:
        drawChaseIcon(center, size, color);
        break;
    case ui::CameraButton::View1:
    case ui::CameraButton::View2:
    case ui::CameraButton::View3:
    case ui::CameraButton::View4:
        break;
    }
}

/**
 * @brief Dessine l'info-bulle d'un bouton de caméra, à gauche de la colonne, pointe à droite.
 * @param frame Image contenant la vue de la colonne et le texte traduit.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawCameraTooltip(const RenderFrame &frame, const Font &font) {
    namespace theme = ui::theme;
    const auto &view = *frame.cameraBar;
    if (!view.tooltip || view.tooltipAlpha <= 0.0 || frame.cameraTooltip.empty()) {
        return;
    }
    const auto scale = static_cast<float>(view.layout.scale);
    const double alpha = view.tooltipAlpha * view.alpha;
    const std::string text(frame.cameraTooltip);
    const float fontSize = std::round(static_cast<float>(theme::kTooltipTextSize) * scale);
    const Vector2 measured = MeasureTextEx(font, text.c_str(), fontSize, 0.0F);
    const float padX = 12.0F * scale;
    const float padY = 6.0F * scale;
    const float tip = 7.0F * scale;
    const float margin = 4.0F * scale;
    const float radius = 10.0F * scale;
    const float width = measured.x + 2.0F * padX;
    const float height = measured.y + 2.0F * padY;
    const auto &bounds = view.layout.buttons[ui::cameraButtonIndex(*view.tooltip)];
    // L'info-bulle s'ouvre à gauche des deux colonnes pour ne masquer aucun bouton.
    const auto anchorX = static_cast<float>(view.layout.viewsPanel.x) - 2.0F * scale;
    const auto anchorY = static_cast<float>(bounds.center().y);
    const float bottom = std::max(margin, static_cast<float>(GetScreenHeight()) - height - margin);
    const Rectangle bubble{std::round(std::max(margin, anchorX - tip - width)),
                           std::round(std::clamp(anchorY - height * 0.5F, margin, bottom)),
                           std::round(width), std::round(height)};
    const Color fill = toColor(theme::kCreamLight, alpha);
    drawSoftShadow(bubble, radius, scale * 0.8F, alpha);
    fillRounded(bubble, radius, fill);
    const float edge = bubble.x + bubble.width - 1.0F;
    fillTriangle({anchorX - 0.5F, anchorY}, {edge, anchorY - tip}, {edge, anchorY + tip}, fill);
    DrawTextEx(font, text.c_str(), {bubble.x + padX, std::round(bubble.y + padY)}, fontSize, 0.0F,
               toColor(theme::kTextBrown, alpha));
}

/**
 * @brief Dessine la colonne des boutons de caméra (N8) : panneau crème arrondi, boutons ronds
 *        avec leur icône, anneau miel du mode en cours, puis l'info-bulle.
 * @param frame Image contenant la vue de la colonne ; rien n'est dessiné sans elle.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawCameraBar(const RenderFrame &frame, const Font &font) {
    namespace theme = ui::theme;
    if (frame.cameraBar == nullptr) {
        return;
    }
    const auto &view = *frame.cameraBar;
    if (!view.layout.visible || view.alpha <= 0.0) {
        return;
    }
    const auto scale = static_cast<float>(view.layout.scale);
    const double alpha = view.alpha;
    // Deux panneaux : fonctions de caméra au bord, points de vue mémorisés à leur gauche.
    for (const auto &bounds : {view.layout.panel, view.layout.viewsPanel}) {
        const Rectangle panel = toRaylib(bounds);
        const float panelRadius = panel.width * 0.5F;
        drawSoftShadow(panel, panelRadius, scale, alpha);
        fillRounded(panel, panelRadius, toColor(theme::kCream, alpha));
    }
    for (std::size_t index = 0; index < view.buttons.size(); ++index) {
        const auto &button = view.buttons[index];
        const auto middle = button.bounds.center();
        const Vector2 center{static_cast<float>(middle.x), static_cast<float>(middle.y)};
        const float zoom = static_cast<float>(button.scale);
        const float radius = static_cast<float>(button.bounds.width) * 0.5F * zoom;
        if (button.hovered || button.active) {
            drawSoftCircleShadow(center, radius, scale * 0.7F, alpha);
        }
        const auto background = button.active ? theme::kHoneyLight : theme::kCreamLight;
        DrawCircleV(center, radius, toColor(background, alpha));
        if (button.active) {
            const float ring = 3.0F * scale;
            DrawRing(center, radius - ring, radius, 0.0F, 360.0F, 40,
                     toColor(theme::kHoney, alpha));
        }
        const auto ink = !button.enabled  ? theme::kDisabled
                         : button.hovered ? theme::kSageDark
                                          : theme::kTextBrown;
        drawCameraIcon(static_cast<ui::CameraButton>(index), center, scale * zoom * 0.8F,
                       toColor(ink, alpha), button.marked, font);
    }
    drawCameraTooltip(frame, font);
}

} // namespace

/**
 * @brief Dessine le rectangle de sélection : remplissage miel très transparent, bord arrondi.
 * @param frame Image contenant le rectangle en pixels logiques.
 * @return Aucun (void).
 */
void drawSelectionBox(const RenderFrame &frame) {
    namespace theme = ui::theme;
    if (!frame.selectionBox || frame.selectionBox->width < 1.0 ||
        frame.selectionBox->height < 1.0) {
        return;
    }
    const Rectangle rect = toRaylib(*frame.selectionBox);
    const double layoutScale = frame.toolbar.layout.scale;
    const auto scale = static_cast<float>(layoutScale > 0.0 ? layoutScale : 1.0);
    const float radius = static_cast<float>(theme::kSelectionBoxRadius) * scale;
    fillRounded(rect, radius, toColor(theme::kHoney, theme::kSelectionBoxFill));
    const float shortest = std::min(rect.width, rect.height);
    DrawRectangleRoundedLinesEx(rect, std::min(1.0F, 2.0F * radius / shortest), 24,
                                static_cast<float>(theme::kSelectionBoxBorder) * scale,
                                toColor(theme::kHoney, 0.9));
}

/**
 * @brief Dessine l'info-bulle traduite, avec sa pointe : sous l'élément survolé, ou à droite
 *        d'une variante du menu déroulant.
 * @param frame Image contenant la vue de la barre et le texte traduit.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawTooltip(const RenderFrame &frame, const Font &font) {
    namespace theme = ui::theme;
    const auto &view = frame.toolbar;
    if (view.tooltipAlpha <= 0.0 || frame.tooltip.empty()) {
        return;
    }
    const auto scale = static_cast<float>(view.layout.scale);
    const double alpha = view.tooltipAlpha;
    const std::string text(frame.tooltip);
    const float fontSize = std::round(static_cast<float>(theme::kTooltipTextSize) * scale);
    const Vector2 measured = MeasureTextEx(font, text.c_str(), fontSize, 0.0F);
    const float padX = 12.0F * scale;
    const float padY = 6.0F * scale;
    const float tip = 7.0F * scale;
    const float width = measured.x + 2.0F * padX;
    const float height = measured.y + 2.0F * padY;
    const float margin = 4.0F * scale;
    const float radius = 10.0F * scale;
    const Color fill = toColor(theme::kCreamLight, alpha);
    if (view.tooltipBeside) {
        // Bulle à droite d'une variante du menu déroulant, pointe vers la gauche.
        const auto anchorX = static_cast<float>(view.tooltipAnchor.x + view.tooltipOffset);
        const auto anchorY = static_cast<float>(view.tooltipAnchor.y);
        const float bottom =
            std::max(margin, static_cast<float>(GetScreenHeight()) - height - margin);
        const float y = std::clamp(anchorY - height * 0.5F, margin, bottom);
        const Rectangle bubble{std::round(anchorX + tip), std::round(y), std::round(width),
                               std::round(height)};
        drawSoftShadow(bubble, radius, scale * 0.8F, alpha);
        fillRounded(bubble, radius, fill);
        fillTriangle({anchorX + 0.5F, anchorY}, {bubble.x + 1.0F, anchorY + tip},
                     {bubble.x + 1.0F, anchorY - tip}, fill);
        DrawTextEx(font, text.c_str(), {bubble.x + padX, std::round(bubble.y + padY)}, fontSize,
                   0.0F, toColor(theme::kTextBrown, alpha));
        return;
    }
    const auto anchorX = static_cast<float>(view.tooltipAnchor.x);
    const auto anchorY = static_cast<float>(view.tooltipAnchor.y + view.tooltipOffset);
    const float right = std::max(margin, static_cast<float>(GetScreenWidth()) - width - margin);
    const float x = std::clamp(anchorX - width * 0.5F, margin, right);
    const Rectangle bubble{std::round(x), std::round(anchorY + tip), std::round(width),
                           std::round(height)};
    drawSoftShadow(bubble, radius, scale * 0.8F, alpha);
    fillRounded(bubble, radius, fill);
    fillTriangle({anchorX, anchorY + 0.5F}, {anchorX - tip, bubble.y + 1.0F},
                 {anchorX + tip, bubble.y + 1.0F}, fill);
    DrawTextEx(font, text.c_str(), {bubble.x + padX, std::round(bubble.y + padY)}, fontSize, 0.0F,
               toColor(theme::kTextBrown, alpha));
}

/**
 * @brief Dessine la colonne des boutons de caméra (N8), puis le panneau dépliable, ses tuiles,
 *        son menu déroulant et le bouton rond par-dessus.
 * @param frame Image contenant la vue de la barre, les identifiants et étiquettes des pièces.
 * @param thumbnails Vignettes des pièces indexées par identifiant catalogue.
 * @param font Police de l'interface, pour les étiquettes de rayon.
 * @return Aucun (void).
 */
void drawToolbar(const RenderFrame &frame,
                 const std::map<std::string, RenderTexture2D, std::less<>> &thumbnails,
                 const Font &font) {
    namespace theme = ui::theme;
    const auto &view = frame.toolbar;
    const auto &layout = view.layout;
    // Colonne de caméra (N8) d'abord : le menu déroulant de la barre peut passer par-dessus.
    drawCameraBar(frame, font);
    if (!layout.visible) {
        return;
    }
    const auto scale = static_cast<float>(layout.scale);
    if (view.panelAlpha > 0.0) {
        const Rectangle panel = toRaylib(view.panel);
        // Pilule : l'extrémité gauche est concentrique au bouton rond.
        const float radius = panel.height * 0.5F;
        drawSoftShadow(panel, radius, scale, view.panelAlpha);
        fillRounded(panel, radius, toColor(theme::kCream, view.panelAlpha));
    }
    if (view.contentAlpha > 0.0) {
        // Découpe horizontale seulement : une tuile grossie peut dépasser en hauteur.
        BeginScissorMode(static_cast<int>(view.panel.x), 0,
                         static_cast<int>(std::ceil(view.panel.width)), GetScreenHeight());
        for (const auto &bounds : {layout.separator, layout.clipboardSeparator}) {
            const Rectangle separator = toRaylib(bounds);
            fillRounded(separator, separator.width * 0.5F,
                        toColor(theme::kWood, view.contentAlpha * 0.7));
        }
        // Les tuiles survolées sont dessinées en dernier pour passer au-dessus de leurs voisines.
        for (const bool front : {false, true}) {
            for (std::size_t index = 0; index < view.tiles.size(); ++index) {
                const auto &tile = view.tiles[index];
                const bool raised = tile.hovered || tile.scale > 1.001;
                if (raised != front) {
                    continue;
                }
                const bool piece = tile.kind == ui::ToolKind::Piece;
                drawTile(tile, piece ? pieceThumbnail(frame, thumbnails, tile.piece) : nullptr,
                         scale, view.contentAlpha);
                if (tile.group) {
                    const auto center = tile.bounds.center();
                    const auto side = static_cast<float>(tile.bounds.width * tile.scale);
                    const Rectangle rect = centeredRect(
                        {static_cast<float>(center.x), static_cast<float>(center.y - tile.lift)},
                        side, side);
                    const float zoom = scale * static_cast<float>(tile.scale);
                    if (tile.piece < frame.pieceBadges.size()) {
                        drawBadge(frame.pieceBadges[tile.piece], rect, zoom, font,
                                  view.contentAlpha);
                    }
                    drawChevron(rect, tile.chevron, zoom, view.contentAlpha);
                }
            }
        }
        EndScissorMode();
    }
    drawFlyout(frame, thumbnails, font);
    const Vector2 center{static_cast<float>(layout.buttonCenter.x),
                         static_cast<float>(layout.buttonCenter.y)};
    const float buttonScale = static_cast<float>(view.buttonScale);
    const float radius = static_cast<float>(layout.buttonRadius) * buttonScale;
    drawSoftCircleShadow(center, radius, scale, 1.0);
    DrawCircleV(center, radius, toColor(view.open ? theme::kSageDark : theme::kSage));
    drawRailIcon(center, scale * buttonScale, toColor(theme::kCreamLight));
}

/**
 * @brief Dessine le menu Options : voile, panneau crème rebondissant, titre, onglets, lignes de
 *        réglage et leurs contrôles (listes déroulantes, interrupteur, segments, boutons Circuit,
 *        touches), boutons, message et liste dépliée, selon la disposition et les animations du
 *        contrôleur.
 * @param frame Image contenant la vue du menu et ses textes traduits.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawOptionsMenu(const RenderFrame &frame, const Font &font) {
    namespace theme = ui::theme;
    using ui::OptionsItemKind;
    if (frame.options == nullptr || frame.optionsText == nullptr) {
        return;
    }
    const auto &view = *frame.options;
    const auto &text = *frame.optionsText;
    const auto &layout = view.layout;
    if (!view.visible || !layout.visible || view.alpha <= 0.0) {
        return;
    }
    const double alpha = view.alpha;
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), toColor(theme::kVeil, alpha));
    const auto scale = static_cast<float>(layout.scale);
    const auto center = layout.panel.center();
    // Le panneau grandit autour de son centre avec un léger rebond : toute la géométrie au
    // repos est dessinée sous cette transformation.
    rlPushMatrix();
    rlTranslatef(static_cast<float>(center.x), static_cast<float>(center.y), 0.0F);
    rlScalef(static_cast<float>(view.panelScale), static_cast<float>(view.panelScale), 1.0F);
    rlTranslatef(-static_cast<float>(center.x), -static_cast<float>(center.y), 0.0F);
    const Rectangle panel = toRaylib(view.panel);
    const float panelRadius = static_cast<float>(theme::kOptionsPanelRadius) * scale;
    drawSoftShadow(panel, panelRadius, scale * 1.6F, alpha);
    fillRounded(panel, panelRadius, toColor(theme::kCreamLight, alpha));
    // Liseré miel intérieur : la touche « jouet » du panneau.
    const float inset = 5.0F * scale;
    const Rectangle inner{panel.x + inset, panel.y + inset, panel.width - 2.0F * inset,
                          panel.height - 2.0F * inset};
    DrawRectangleRoundedLinesEx(
        inner, std::min(1.0F, 2.0F * (panelRadius - inset) / std::min(inner.width, inner.height)),
        24, 2.0F * scale, toColor(theme::kHoneyLight, alpha));

    // Titre précédé d'un médaillon sauge à étincelles, qui se balance doucement.
    const Rectangle title = toRaylib(layout.title);
    const float dot = 14.0F * scale;
    const Vector2 badge{title.x + dot, title.y + title.height * 0.5F};
    drawSoftCircleShadow(badge, dot, scale * 0.6F, alpha * 0.7);
    DrawCircleV(badge, dot, toColor(theme::kSage, alpha));
    rlPushMatrix();
    rlTranslatef(badge.x, badge.y, 0.0F);
    rlRotatef(8.0F * static_cast<float>(std::sin(frame.animationSeconds * 1.3)), 0.0F, 0.0F, 1.0F);
    drawOptionsIcon(ui::OptionsSection::Quality, {0.0F, 0.0F}, dot * 1.2F,
                    toColor(theme::kCreamLight, alpha));
    rlPopMatrix();
    drawFittedText(font, text.title,
                   {title.x + 2.0F * dot + 10.0F * scale, title.y,
                    title.width - 2.0F * dot - 10.0F * scale, title.height},
                   uiTextSize(theme::kOptionsTitleTextSize, scale),
                   uiTextSize(theme::kOptionsTextSize, scale), toColor(theme::kTextBrown, alpha),
                   TextAlign::Left);
    drawOptionsTabBar(view, scale, alpha);

    // Contenu de l'onglet actif : fondu et léger glissement après un changement d'onglet.
    const double contentAlpha = alpha * std::clamp(view.contentAlpha, 0.0, 1.0);
    rlPushMatrix();
    rlTranslatef(static_cast<float>(view.contentOffset), 0.0F, 0.0F);
    for (std::size_t index = 0; index < layout.sectionHeaders.size(); ++index) {
        const auto section = static_cast<ui::OptionsSection>(index);
        if (ui::optionsSectionTab(section) != view.tab || layout.sectionRows[index].width <= 0.0) {
            continue;
        }
        drawSettingRow(toRaylib(layout.sectionRows[index]), toRaylib(layout.sectionHeaders[index]),
                       section, text.sections[index], font, scale, contentAlpha,
                       frame.animationSeconds);
    }
    if (view.tab == ui::OptionsTab::Graphics) {
        drawSegmentTrack(view, scale, contentAlpha);
    }
    if (view.tab == ui::OptionsTab::Keys) {
        for (std::size_t index = 0; index < layout.bindingLabels.size(); ++index) {
            drawFittedText(font, text.actions[index], toRaylib(layout.bindingLabels[index]),
                           uiTextSize(theme::kOptionsTextSize, scale),
                           uiTextSize(theme::kOptionsMinTextSize, scale),
                           toColor(theme::kTextBrown, contentAlpha), TextAlign::Left);
        }
    }
    // Deux groupes : le contenu de l'onglet (translaté), puis languettes et Fermer, fixes. Dans
    // chaque groupe, les éléments grossis (survol) passent au-dessus de leurs voisins.
    for (const bool content : {true, false}) {
        if (!content) {
            rlPopMatrix();
        }
        const double groupAlpha = content ? contentAlpha : alpha;
        for (const bool front : {false, true}) {
            for (std::size_t index = 0; index < view.itemCount; ++index) {
                const auto &item = view.items[index];
                if ((item.scale > 1.001) != front ||
                    ui::optionsItemTab(item.item).has_value() != content) {
                    continue;
                }
                const std::string &label = text.items[index];
                switch (item.item.kind) {
                case OptionsItemKind::Tab:
                    drawOptionsTab(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::DropdownEntry:
                    // Entrées de la liste dépliée : dessinées par drawDropdownList.
                    break;
                case OptionsItemKind::Dropdown:
                    drawDropdownField(item, label, font, scale, groupAlpha, view.keyboardFocus,
                                      view.dropdown && static_cast<std::size_t>(*view.dropdown) ==
                                                           item.item.index
                                          ? view.dropdownProgress
                                          : 0.0);
                    break;
                case OptionsItemKind::Structure:
                    drawSegment(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::DepthBlur:
                    drawSwitch(item, view.switchPosition, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Circuit:
                    drawCircuitButton(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Binding:
                    drawKeycap(item, label, font, scale, groupAlpha, view.keyboardFocus,
                               view.capturePulse);
                    break;
                case OptionsItemKind::ResetKeys:
                    drawOptionsButton(item, label, font, scale, groupAlpha, view.keyboardFocus);
                    break;
                case OptionsItemKind::Close:
                    drawCloseButton(item, scale, groupAlpha, view.keyboardFocus);
                    break;
                }
            }
        }
    }
    if (!text.notice.empty() && view.notice.alpha > 0.0) {
        const double noticeAlpha = alpha * view.notice.alpha;
        const Rectangle notice = toRaylib(view.noticeArea);
        fillRounded(notice, notice.height * 0.5F, toColor(theme::kHoneyLight, noticeAlpha));
        const float pad = 14.0F * scale;
        drawWrappedText(font, text.notice,
                        {notice.x + pad, notice.y + 2.0F * scale, notice.width - 2.0F * pad,
                         notice.height - 4.0F * scale},
                        uiTextSize(theme::kOptionsSectionTextSize, scale),
                        toColor(theme::kTextBrown, noticeAlpha));
    }
    drawDropdownList(view, text, font, scale, alpha);
    rlPopMatrix();
}

/**
 * @brief Dessine le message bref de l'image (refus expliqué, échec de stockage, effet d'une
 *        commande…), en pilule crème en haut de l'écran.
 * @param frame Image contenant le texte traduit et son opacité.
 * @param font Police de l'interface.
 * @return Aucun (void).
 */
void drawToast(const RenderFrame &frame, const Font &font) {
    namespace theme = ui::theme;
    if (frame.toast.empty() || frame.toastAlpha <= 0.0) {
        return;
    }
    const auto screenWidth = static_cast<float>(GetScreenWidth());
    const auto screenHeight = static_cast<float>(GetScreenHeight());
    const float scale =
        std::clamp(screenHeight / static_cast<float>(theme::kReferenceHeight),
                   static_cast<float>(theme::kMinScale), static_cast<float>(theme::kMaxScale));
    const std::string message(frame.toast);
    const float size = uiTextSize(theme::kToastTextSize, scale);
    const float pad = 16.0F * scale;
    const float maxWidth = std::max(1.0F, screenWidth - 4.0F * pad);
    const Vector2 measured = MeasureTextEx(font, message.c_str(), size, 0.0F);
    const float width = std::min(measured.x, maxWidth) + 2.0F * pad;
    const float height = measured.y + pad;
    // Glisse de quelques pixels vers le bas en apparaissant.
    const float slide = static_cast<float>(1.0 - frame.toastAlpha) * 8.0F * scale;
    const Rectangle pill{std::round((screenWidth - width) * 0.5F),
                         std::round(static_cast<float>(theme::kMargin) * scale - slide), width,
                         height};
    drawSoftShadow(pill, height * 0.5F, scale, frame.toastAlpha);
    fillRounded(pill, height * 0.5F, toColor(theme::kCreamLight, frame.toastAlpha));
    DrawCircleV({pill.x + pad * 0.6F, pill.y + height * 0.5F}, 4.0F * scale,
                toColor(theme::kRose, frame.toastAlpha));
    drawFittedText(font, message, {pill.x + pad, pill.y, pill.width - 2.0F * pad, height}, size,
                   uiTextSize(theme::kOptionsMinTextSize, scale),
                   toColor(theme::kTextBrown, frame.toastAlpha), TextAlign::Center);
}

/**
 * @brief Dessine l'heure du monde (P8.B1) : étiquette arrondie en laiton, crème le jour et bleu
 *        nuit la nuit, heure « HH:MM » et pastille de pause quand l'heure est figée.
 * @param frame Image contenant la vue de l'étiquette.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée ; sinon l'heure est omise.
 * @return Aucun (void).
 */
void drawSkyClock(const RenderFrame &frame, const Font &font, bool fontReady) {
    namespace theme = ui::theme;
    if (frame.skyClock == nullptr || !frame.skyClock->layout.visible) {
        return;
    }
    const auto &view = *frame.skyClock;
    const auto scale = static_cast<float>(view.layout.scale);
    const Rectangle panel = toRaylib(view.layout.panel);
    const float corner = panel.height * 0.5F;
    fillRounded({panel.x, panel.y + 2.5F * scale, panel.width, panel.height}, corner,
                toColor(theme::kShadow));
    fillRounded(panel, corner, toColor(theme::kBrass));
    const float border = 3.0F * scale;
    const Rectangle inner{panel.x + border, panel.y + border, panel.width - 2.0F * border,
                          panel.height - 2.0F * border};
    const Color face = view.night ? Color{44, 58, 104, 255} : toColor(theme::kCreamLight);
    const Color ink = view.night ? toColor(theme::kCreamLight) : toColor(theme::kTextBrown);
    fillRounded(inner, corner - border, face);
    const float shift = view.frozen ? -5.0F * scale : 0.0F;
    if (fontReady) {
        drawCenteredText(font, view.text,
                         {inner.x + inner.width * 0.5F + shift, inner.y + inner.height * 0.5F},
                         uiTextSize(18.0, scale), ink);
    }
    if (view.frozen) {
        // Pastille de pause : l'heure ne tourne pas avec une ambiance figée.
        const Vector2 pip{inner.x + inner.width - 11.0F * scale, inner.y + inner.height * 0.5F};
        for (const float side : {-2.2F, 2.2F}) {
            drawRoundedLine({pip.x + side * scale, pip.y - 4.5F * scale},
                            {pip.x + side * scale, pip.y + 4.5F * scale}, 2.2F * scale,
                            Color{ink.r, ink.g, ink.b, 190});
        }
    }
    if (fontReady && !frame.seasonLabel.empty()) {
        // Saison (N4.3) : petite étiquette crème à droite de l'heure, pastille de sa couleur.
        constexpr std::array<Color, 4> kSeasonDots{
            Color{236, 150, 176, 255}, Color{104, 168, 84, 255}, Color{222, 128, 52, 255},
            Color{150, 190, 226, 255}};
        const std::string label(frame.seasonLabel);
        const float size = uiTextSize(14.0, scale);
        const Vector2 measured = MeasureTextEx(font, label.c_str(), size, 0.0F);
        const float height = panel.height * 0.66F;
        const float dot = 4.0F * scale;
        const Rectangle tag{panel.x + panel.width + 6.0F * scale,
                            panel.y + (panel.height - height) * 0.5F,
                            measured.x + 4.0F * dot + 12.0F * scale, height};
        fillRounded(tag, height * 0.5F, toColor(theme::kCreamLight, 0.82));
        const Vector2 dotCenter{tag.x + 5.0F * scale + dot, tag.y + height * 0.5F};
        DrawCircleV(dotCenter, dot, kSeasonDots[std::min<std::size_t>(view.season, 3)]);
        drawCenteredText(font, label,
                         {dotCenter.x + dot + 4.0F * scale + measured.x * 0.5F, dotCenter.y}, size,
                         toColor(theme::kTextBrown, 0.85));
    }
}

/**
 * @brief Dessine le compteur de vitesse façon manomètre de locomotive jouet.
 *
 * Lunette en laiton, cadran crème, zone de marche avant sauge et de marche arrière rose terre,
 * graduations arrondies (une par cran), repère miel de la consigne, aiguille rouge brique sur
 * son moyeu, chiffre en Fredoka et pastille traduite de marche arrière.
 * @param frame Image contenant la vue du compteur et ses textes traduits.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée ; sinon les textes sont omis.
 * @return Aucun (void).
 */
void drawSpeedometer(const RenderFrame &frame, const Font &font, bool fontReady) {
    namespace theme = ui::theme;
    namespace ui = ui;
    if (frame.speedometer == nullptr) {
        return;
    }
    const auto &view = *frame.speedometer;
    const auto &layout = view.layout;
    if (!layout.visible || view.alpha <= 0.0 || view.scale <= 0.0) {
        return;
    }
    const double alpha = view.alpha;
    const auto scale = static_cast<float>(layout.scale * view.scale);
    const Vector2 center{static_cast<float>(layout.center.x), static_cast<float>(layout.center.y)};
    const auto radius = static_cast<float>(layout.radius * view.scale);
    const double wobble = view.wobble;

    drawSoftCircleShadow(center, radius, scale, alpha);
    DrawCircleV(center, radius, toColor(theme::kBrass, alpha));
    // Reflet de la lunette en haut à gauche, puis gorge foncée et cadran crème.
    DrawRing(center, radius * 0.9F, radius * 0.985F, 195.0F, 285.0F, 24,
             toColor({255, 228, 170, 255}, alpha * 0.8));
    DrawCircleV(center, radius * 0.9F, toColor(theme::kBrassDark, alpha));
    const float face = radius * 0.85F;
    DrawCircleV(center, face, toColor(theme::kCreamLight, alpha));
    for (const double rivet : {0.25, 0.75, 1.25, 1.75}) {
        const Vector2 at = dialPoint(center, rivet * std::numbers::pi, radius * 0.945F);
        DrawCircleV(at, 1.9F * scale, toColor(theme::kBrassDark, alpha));
        DrawCircleV({at.x - 0.5F * scale, at.y - 0.5F * scale}, 0.8F * scale,
                    toColor(theme::kCreamLight, alpha * 0.8));
    }

    // Zones colorées : sauge en marche avant, rose terre en marche arrière.
    const double sweep = ui::kDialHalfSweep;
    DrawRing(center, face * 0.8F, face * 0.9F, ringDegrees(wobble), ringDegrees(sweep + wobble), 32,
             toColor(theme::kSage, alpha * 0.75));
    DrawRing(center, face * 0.8F, face * 0.9F, ringDegrees(-sweep + wobble), ringDegrees(wobble),
             32, toColor(theme::kRose, alpha * 0.75));

    // Graduations arrondies : une par cran, plus longues tous les deux crans et au zéro.
    const int ticks = std::max(1, view.ticksPerSide);
    for (int index = -ticks; index <= ticks; ++index) {
        const double angle = sweep * index / ticks + wobble;
        const bool zero = index == 0;
        const bool major = zero || index % 2 == 0;
        const float outer = face * 0.9F;
        const float inner = face * (zero ? 0.62F : (major ? 0.7F : 0.78F));
        const float thickness = (zero ? 3.2F : (major ? 2.6F : 1.7F)) * scale;
        drawRoundedLine(dialPoint(center, angle, inner),
                        dialPoint(center, angle, outer - thickness), thickness,
                        toColor(theme::kTextBrown, alpha * (major ? 0.9 : 0.6)));
    }

    // Repère miel de la consigne, sur le pourtour : l'aiguille le rejoint en douceur.
    const double marker = view.targetAngle + wobble;
    constexpr double kMarkerHalf = 0.09;
    fillTriangle(dialPoint(center, marker, face * 0.74F),
                 dialPoint(center, marker - kMarkerHalf, face * 0.99F),
                 dialPoint(center, marker + kMarkerHalf, face * 0.99F),
                 toColor(theme::kHoney, alpha));

    if (fontReady) {
        drawCenteredText(font, std::string(frame.speedText), {center.x, center.y + face * 0.4F},
                         uiTextSize(22.0, scale), toColor(theme::kTextBrown, alpha));
        drawCenteredText(font, std::string(frame.speedUnit), {center.x, center.y + face * 0.67F},
                         uiTextSize(11.0, scale), toColor(theme::kTextBrown, alpha * 0.8));
    }

    // Aiguille rouge brique : ombre décalée, lame effilée, contrepoids et moyeu en laiton.
    const double needle = view.needleAngle + wobble;
    const Vector2 tip = dialPoint(center, needle, face * 0.86F);
    const Vector2 tail = dialPoint(center, needle + std::numbers::pi, face * 0.2F);
    const Vector2 left = dialPoint(center, needle - std::numbers::pi * 0.5, 3.0F * scale);
    const Vector2 right = dialPoint(center, needle + std::numbers::pi * 0.5, 3.0F * scale);
    const Vector2 shadow{1.5F * scale, 2.0F * scale};
    const Color shadowColor = toColor(theme::kShadow, alpha * 0.9);
    fillTriangle(Vector2Add(left, shadow), Vector2Add(right, shadow), Vector2Add(tip, shadow),
                 shadowColor);
    drawRoundedLine(Vector2Add(tail, shadow), Vector2Add(center, shadow), 4.0F * scale,
                    shadowColor);
    const Color brick = toColor(theme::kBrick, alpha);
    fillTriangle(left, right, tip, brick);
    drawRoundedLine(tail, center, 4.0F * scale, brick);
    DrawCircleV(center, 6.5F * scale, toColor(theme::kBrass, alpha));
    DrawCircleV(center, 3.2F * scale, toColor(theme::kBrassDark, alpha));
    DrawCircleV({center.x - 1.8F * scale, center.y - 1.8F * scale}, 1.5F * scale,
                toColor(theme::kCreamLight, alpha * 0.9));

    // Pastille de marche arrière, qui saute sur la lunette en bas à gauche.
    if (fontReady && view.reverseAlpha > 0.0 && !frame.reverseLabel.empty()) {
        const double pop = ui::easeOutBack(view.reverseAlpha);
        const std::string label(frame.reverseLabel);
        const float size = uiTextSize(13.0, scale);
        const Vector2 measured = MeasureTextEx(font, label.c_str(), size, 0.0F);
        const float height = (measured.y + 4.0F * scale) * static_cast<float>(pop);
        const float width =
            std::max(height, (measured.x + 12.0F * scale) * static_cast<float>(pop));
        const Vector2 at = dialPoint(center, -0.75 * std::numbers::pi, radius * 0.98F);
        const double pillAlpha = alpha * std::min(1.0, view.reverseAlpha * 2.0);
        const Rectangle pill = centeredRect(at, width, height);
        drawSoftShadow(pill, height * 0.5F, scale * 0.7F, pillAlpha);
        fillRounded(pill, height * 0.5F, toColor(theme::kRose, pillAlpha));
        if (pop > 0.6) {
            drawCenteredText(font, label, at, size * static_cast<float>(std::min(pop, 1.1)),
                             toColor(theme::kCreamLight, pillAlpha));
        }
    }
}

} // namespace tinytracks::rendering::drawing
