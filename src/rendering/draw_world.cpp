/**
 * @file draw_world.cpp
 * @brief Dessine le contenu 3D du plateau : rails, supports, ponts, matériel roulant, voitures,
 *        lisses, grille, repères de pose et groupe soulevé.
 */
#include "rendering/draw_world.hpp"

#include "railway/altitude.hpp"
#include "railway/rail_pose.hpp"
#include "railway/supports.hpp"
#include "rendering/draw_helpers.hpp"
#include "simulation/derailment.hpp"
#include "simulation/train.hpp"
#include "ui/theme.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

namespace {

/** @brief Opacité du halo miel additif des pièces sélectionnées, de 0 à 1. */
constexpr double kSelectionGlow = 0.22;

/** @brief Intensité maximale du halo sauge des rails que la commande pont changerait. */
constexpr double kBridgeHintGlow = 0.45;

/** @brief Intensité maximale de la lueur rose terre d'une pièce qui refuse une commande. */
constexpr double kRefusalGlow = 0.55;
/** @brief Intensité du léger halo crème qui désigne le train actif (N3.4). */
constexpr double kActiveTrainGlow = 0.16;
/** @brief Opacité de la plaque miel pâle posée sous les caisses du train actif (N3.4). */
constexpr double kActivePadAlpha = 0.55;

/**
 * @brief Compose la transformation de DrawModelEx : échelle, rotation autour de Y, translation.
 * @param position Position de l'origine du modèle, en unités du monde.
 * @param angleDegrees Rotation autour de Y, en degrés (convention Raylib).
 * @param scale Échelle selon chaque axe.
 * @return Matrice du monde à appliquer après model.transform.
 */
Matrix placement(Vector3 position, float angleDegrees, Vector3 scale) noexcept {
    return MatrixMultiply(MatrixMultiply(MatrixScale(scale.x, scale.y, scale.z),
                                         MatrixRotateY(angleDegrees * DEG2RAD)),
                          MatrixTranslate(position.x, position.y, position.z));
}

/**
 * @brief Convertit un cap du monde en angle de rotation Raylib autour de Y.
 * @param radians Cap en radians, horaire vu de dessus depuis -Z (convention des rails).
 * @return Angle Raylib en degrés, de signe opposé (sens trigonométrique de Raylib).
 */
float raylibYawDegrees(double radians) noexcept {
    return -static_cast<float>(radians * 180.0 / std::numbers::pi);
}

/**
 * @brief Donne la teinte de l'aperçu de pose et de ses supports.
 * @param allowed Vrai si la pose est possible.
 * @return Sauge translucide si la pose est possible, rose terre translucide sinon.
 */
Color previewTint(bool allowed) noexcept {
    return toColor(allowed ? ui::theme::kSage : ui::theme::kRose, 0.75);
}

/**
 * @brief Choisit le modèle à dessiner pour une pièce : statique, ou aiguillage posé entre ses
 *        deux positions.
 * @param frame Image contenant la pose des aiguillages.
 * @param models Cache des modèles statiques (voie directe sous l'identifiant du type, voie
 *        déviée sous l'identifiant suivi de kDivergingModelSuffix).
 * @param animator Copies de travail des aiguillages, posées à la demande.
 * @param rail Pièce à dessiner.
 * @param posed Vrai pour une pièce posée ou soulevée dont l'état est connu ; faux pour un aperçu
 *        ou un fantôme de collage, toujours en voie directe.
 * @return Modèle valable jusqu'au prochain appel, ou nullptr si le type n'est pas chargé.
 */
const Model *railModel(const RenderFrame &frame, const ResourceCache &models,
                       TurnoutAnimator &animator, const railway::PlacedRail &rail, bool posed) {
    constexpr double kRestTolerance{1e-4};
    const Model *straight = findModel(models, rail.type.value);
    if (straight == nullptr || !posed) {
        return straight;
    }
    const auto view = std::ranges::find(frame.turnouts, rail.id, &TurnoutView::rail);
    if (view == frame.turnouts.end() ||
        (view->blend <= kRestTolerance && view->right <= kRestTolerance &&
         view->fourth <= kRestTolerance)) {
        return straight;
    }
    if (view->blend < 1.0 - kRestTolerance && view->right < 1.0 - kRestTolerance &&
        view->fourth < 1.0 - kRestTolerance) {
        if (const Model *animated =
                animator.pose(rail.type.value, view->blend, view->right, view->fourth)) {
            return animated;
        }
    }
    // Pose déviée au repos, ou repli sans animation : la pose statique la plus proche.
    if (view->fourth >= 0.5) {
        if (const Model *fourth =
                findModel(models, rail.type.value + std::string(kDivergingFarModelSuffix))) {
            return fourth;
        }
    }
    if (view->right >= 0.5) {
        if (const Model *right =
                findModel(models, rail.type.value + std::string(kDivergingRightModelSuffix))) {
            return right;
        }
    }
    if (view->blend >= 0.5) {
        if (const Model *diverging =
                findModel(models, rail.type.value + std::string(kDivergingModelSuffix))) {
            return diverging;
        }
    }
    return straight;
}

/**
 * @brief Donne le modèle de travée ou de panneau d'un rail ponté.
 * @param bridges Modèles du pont du style actif.
 * @param deck Rail ponté, son gabarit et ses ports d'about.
 * @return Modèle à dessiner avec la pose du rail, ou nullptr s'il manque.
 */
const Model *deckModel(const BridgeModels &bridges, const railway::BridgeDeck &deck) {
    const auto kind = static_cast<std::size_t>(deck.kind);
    const auto panel =
        static_cast<std::size_t>(railway::trussPanel(deck.entryAbutment, deck.exitAbutment));
    return kind < bridges.decks.size() && panel < bridges.decks[kind].size()
               ? bridges.decks[kind][panel]
               : nullptr;
}

/**
 * @brief Multiplie deux couleurs composante par composante (teinte d'une partie et de la pièce).
 * @param first Première couleur.
 * @param second Seconde couleur.
 * @return Produit normalisé sur 255, opacité comprise.
 */
Color multiplyColor(Color first, Color second) noexcept {
    const auto product = [](unsigned char a, unsigned char b) {
        return static_cast<unsigned char>((static_cast<unsigned>(a) * b + 127U) / 255U);
    };
    return {product(first.r, second.r), product(first.g, second.g), product(first.b, second.b),
            product(first.a, second.a)};
}

/**
 * @brief Dessine un arbre posé par les parties de sa variante (N4.2) : bois, feuillage teinté,
 *        fleurs, fruits et neige à la mesure de la saison, tapis de feuilles au pied.
 *
 * Toutes les parties d'une variante partagent leurs modèles : seuls la transformation et la
 * teinte changent d'un arbre à l'autre, ce qui permet le dessin instancié (N1.3). Une partie qui
 * disparaît (feuilles qui tombent, fleurs fanées) se rassemble vers le centre du houppier.
 * @param view Paramètres de l'arbre.
 * @param variant Modèles de sa variante.
 * @param carpet Modèle du tapis de feuilles, ou nullptr.
 * @param base Transformation de la pose (pivot, cap, rebond de pose).
 * @param tint Teinte de la pièce : blanc, miel de la sélection, ou couleur du halo.
 * @param style Style de dessin ; Flat désigne la passe additive du halo, où chaque partie prend
 *        la teinte du halo.
 * @param shadowPass Vrai pendant la passe d'ombre : sans balancement ni tapis, parts arrondies
 *        au trente-deuxième pour que la carte d'ombre reste réutilisable (N1.6).
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @return Vrai si l'arbre a été dessiné ; faux sans modèle de bois (l'appelant dessine l'aperçu).
 */
bool drawTree(const TreeView &view, const TreeVariantModels &variant, const Model *carpet,
              const Matrix &base, Color tint, DrawStyle style, bool shadowPass,
              ToyPipeline &painter) {
    const Model *wood = variant.parts[static_cast<std::size_t>(world::TreePart::Wood)];
    if (wood == nullptr) {
        return false;
    }
    const bool halo = style == DrawStyle::Flat;
    float leanX = view.tilt * std::cos(view.tiltHeading);
    float leanZ = view.tilt * std::sin(view.tiltHeading);
    if (!shadowPass) {
        leanX += view.swayX;
        leanZ += view.swayZ;
    }
    // Inclinaison vers (leanX, leanZ) : rotation autour de l'axe horizontal perpendiculaire.
    Matrix lean = MatrixIdentity();
    const float angle = std::hypot(leanX, leanZ);
    if (angle > 1e-5F) {
        lean = MatrixRotate({leanZ / angle, 0.0F, -leanX / angle}, angle);
    }
    const Matrix whole = MatrixMultiply(
        MatrixMultiply(MatrixMultiply(MatrixScale(view.spread, view.height, view.spread),
                                      MatrixRotateY(view.yaw)),
                       lean),
        base);
    painter.drawModel(*wood, whole, tint, style);
    const auto drawPart = [&](world::TreePart part, float amount, Color color) {
        const Model *model = variant.parts[static_cast<std::size_t>(part)];
        if (shadowPass) {
            amount = std::round(amount * 32.0F) / 32.0F;
        }
        if (model == nullptr || amount <= 0.01F) {
            return;
        }
        Matrix shrink = MatrixIdentity();
        if (amount < 0.999F) {
            const Vector3 &crown = variant.crown;
            shrink = MatrixMultiply(MatrixMultiply(MatrixTranslate(-crown.x, -crown.y, -crown.z),
                                                   MatrixScale(amount, amount, amount)),
                                    MatrixTranslate(crown.x, crown.y, crown.z));
        }
        painter.drawModel(*model, MatrixMultiply(shrink, whole),
                          halo ? tint : multiplyColor(color, tint), style);
    };
    const Color leaves{view.leafColor[0], view.leafColor[1], view.leafColor[2], 255};
    drawPart(world::TreePart::Leaves, view.leaves, leaves);
    drawPart(world::TreePart::Blossom, view.blossom, WHITE);
    drawPart(world::TreePart::Fruit, view.fruit, WHITE);
    drawPart(world::TreePart::Snow, view.snow, WHITE);
    if (shadowPass || carpet == nullptr || view.carpet <= 0.01F) {
        return true;
    }
    // Tapis au pied, droit même sous un arbre penché : il grandit depuis le tronc.
    const float radius = 0.85F * variant.reach * view.spread * view.carpet;
    const Color ground{view.carpetColor[0], view.carpetColor[1], view.carpetColor[2], 255};
    painter.drawModel(
        *carpet,
        MatrixMultiply(MatrixMultiply(MatrixScale(radius, 1.0F, radius), MatrixRotateY(view.yaw)),
                       base),
        halo ? tint : multiplyColor(ground, tint), style);
    return true;
}

/**
 * @brief Dessine les instances ferroviaires, leurs travées de pont, leurs rebonds de pose et
 *        l'aperçu animé.
 *
 * La travée (ou le panneau à treillis) d'un rail ponté se pose exactement avec la pose du rail :
 * elle suit ses rebonds, secousses, clins d'œil et sa surbrillance de sélection.
 * @param frame Image contenant instances, sélection, rebonds, secousses et aperçu.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @param bridges Modèles du pont du style actif.
 * @param trees Modèles des arbres (N4.2).
 * @param shadowPass Vrai pendant la passe d'ombre (arbres sans balancement).
 * @param decks Liste de travail réutilisée, remplie de la travée de chaque rail.
 * @param treeOf Liste de travail réutilisée, remplie de la vue d'arbre de chaque rail.
 * @return Aucun (void).
 */
void drawRails(const RenderFrame &frame, const ResourceCache &models, TurnoutAnimator &animator,
               ToyPipeline &painter, const BridgeModels &bridges, const TreeModels &trees,
               bool shadowPass, std::vector<const Model *> &decks,
               std::vector<const TreeView *> &treeOf) {
    // Travée de chaque rail, par index dans frame.rails (les travées sont dans l'ordre de la
    // liste, mais l'index est vérifié contre l'identifiant).
    decks.assign(frame.rails.size(), nullptr);
    for (const auto &deck : frame.bridgeDecks) {
        if (deck.rail < frame.rails.size() && frame.rails[deck.rail].id == deck.id) {
            decks[deck.rail] = deckModel(bridges, deck);
        }
    }
    // Arbre de chaque rail (N4.2), par index dans frame.rails.
    treeOf.assign(frame.rails.size(), nullptr);
    for (const auto &tree : frame.trees) {
        if (tree.rail < frame.rails.size() && tree.species < world::kTreeSpeciesCount &&
            tree.variant < world::kTreeVariantCount) {
            treeOf[tree.rail] = &tree;
        }
    }
    // Dessine un rail et son éventuelle travée (deck, nul sinon) avec la même transformation :
    // pivot (x, z), rotation de angleDegrees et mise à l'échelle autour du centre (centerX,
    // centerZ) ; le modèle a son origine au pivot, d'où le décalage du pivot. Sa hauteur est
    // l'altitude de sa pose, en plaques converties en unités de monde. Une rampe est inclinée
    // dans son propre modèle (haut des rails sur le profil linéaire de sa route, port bas au
    // pivot) : elle est dessinée sans rotation supplémentaire. Un aiguillage posé est dessiné à
    // la pose de son mécanisme ; l'aperçu reste en voie directe.
    const auto drawRail = [&frame, &models, &animator, &painter, &trees, shadowPass](
                              const railway::PlacedRail &rail, const Model *deck, Color tint,
                              float angleDegrees, double x, double z, double scale, double centerX,
                              double centerZ, DrawStyle style, bool posed = true,
                              const TreeView *tree = nullptr) {
        const Vector3 position{static_cast<float>(centerX + (x - centerX) * scale),
                               static_cast<float>(railway::plateHeight(rail.pose.altitude)),
                               static_cast<float>(centerZ + (z - centerZ) * scale)};
        const auto factor = static_cast<float>(scale);
        const Matrix transform = placement(position, angleDegrees, {factor, factor, factor});
        // Arbre posé (N4.2) : ses parties remplacent l'aperçu du catalogue.
        if (tree != nullptr &&
            drawTree(*tree, trees.variants[tree->species][tree->variant], trees.carpet, transform,
                     tint, style, shadowPass, painter)) {
            return;
        }
        if (const Model *model = railModel(frame, models, animator, rail, posed)) {
            painter.drawModel(*model, transform, tint, style);
        }
        if (deck != nullptr) {
            painter.drawModel(*deck, transform, tint, style);
        }
    };
    namespace theme = ui::theme;
    // Pulsation lente et légère : le miel de la sélection respire vers le miel pâle.
    const double wave = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * theme::kSelectionPulseHz *
                                             frame.animationSeconds);
    const Color selected =
        mixColor(theme::kHoney, theme::kHoneyLight, theme::kSelectionPulseAmount * wave);
    for (std::size_t railIndex = 0; railIndex < frame.rails.size(); ++railIndex) {
        const auto &rail = frame.rails[railIndex];
        const Model *deck = decks[railIndex];
        const TreeView *tree = treeOf[railIndex];
        // Une pièce soulevée est dessinée plus loin, à sa pose animée.
        const auto liftedId = [](const LiftedRail &lifted) { return lifted.rail.id; };
        // Les identifiants provisoires d'un fantôme de collage ne désignent aucune pièce posée.
        if (!frame.liftGhost &&
            std::ranges::find(frame.liftedRails, rail.id, liftedId) != frame.liftedRails.end()) {
            continue;
        }
        double x = static_cast<double>(rail.pose.x) / static_cast<double>(railway::kPoseScale);
        double z = static_cast<double>(rail.pose.z) / static_cast<double>(railway::kPoseScale);
        const auto shake = std::ranges::find(frame.shakes, rail.id, &RailShake::rail);
        if (shake != frame.shakes.end()) {
            x += shake->offsetX;
            z += shake->offsetZ;
        }
        const float angle = -static_cast<float>(rail.pose.heading) * 360.0F /
                            static_cast<float>(railway::kHeadingCount);
        const auto pulse = std::ranges::find(frame.placementPulses, rail.id, &PlacementPulse::rail);
        const bool bouncing = pulse != frame.placementPulses.end();
        const bool chosen = std::ranges::find(frame.selection, rail.id) != frame.selection.end();
        const auto wink = std::ranges::find(frame.winks, rail.id, &RailWink::rail);
        if (wink != frame.winks.end() && !bouncing) {
            // Clin d'œil de copie : léger gonflement autour du centre, puis une seconde passe
            // additive miel, sans éclairage, qui illumine la pièce (une teinte multiplicative ne
            // peut qu'assombrir).
            const double scale = 1.0 + theme::kWinkScale * wink->amount;
            drawRail(rail, deck, chosen ? selected : WHITE, angle, x, z, scale, wink->centerX,
                     wink->centerZ, DrawStyle::GroundLit, true, tree);
            // Les pièces opaques en attente (N1.3) sont dessinées avant le mélange additif.
            painter.flush();
            BeginBlendMode(BLEND_ADDITIVE);
            drawRail(rail, deck, toColor(theme::kHoney, theme::kWinkGlow * wink->amount), angle, x,
                     z, scale, wink->centerX, wink->centerZ, DrawStyle::Flat, true, tree);
            EndBlendMode();
            continue;
        }
        const double scale = bouncing ? pulse->scale : 1.0;
        const double centerX = bouncing ? pulse->centerX : x;
        const double centerZ = bouncing ? pulse->centerZ : z;
        // Un seul halo additif par pièce, par priorité : rose terre d'un refus qui s'éteint avec
        // la secousse, sauge des rails que la commande pont ou viaduc changerait, miel pulsant
        // de la sélection (la seule teinte multiplicative la rendrait brun foncé sous
        // l'éclairage stylisé). Sous un halo rose ou sauge, la pièce garde sa couleur propre.
        const bool hinted =
            std::ranges::find(frame.bridgeHints, rail.id) != frame.bridgeHints.end();
        const double refusal = shake != frame.shakes.end() ? shake->glow : 0.0;
        const bool honey = chosen && !hinted && refusal <= 0.0;
        drawRail(rail, deck, honey ? selected : WHITE, angle, x, z, scale, centerX, centerZ,
                 DrawStyle::GroundLit, true, tree);
        std::optional<Color> halo;
        if (refusal > 0.0) {
            halo = toColor(theme::kRose, kRefusalGlow * refusal);
        } else if (hinted) {
            halo = toColor(theme::kSage, kBridgeHintGlow * (0.6 + 0.4 * wave));
        } else if (chosen) {
            halo = toColor(theme::kHoney, kSelectionGlow * (0.6 + 0.4 * wave));
        }
        if (halo) {
            painter.flush();
            BeginBlendMode(BLEND_ADDITIVE);
            drawRail(rail, deck, *halo, angle, x, z, scale, centerX, centerZ, DrawStyle::Flat, true,
                     tree);
            EndBlendMode();
        }
    }
    if (frame.preview) {
        // Teintes douces de la palette : sauge si la pose est possible, rose terre sinon. La
        // position, l'angle et l'échelle affichés sont animés par la session. L'aperçu est
        // éclairé mais ne projette pas d'ombre, pour rester léger.
        drawRail(*frame.preview, nullptr, previewTint(frame.previewAllowed),
                 raylibYawDegrees(frame.previewAngle), frame.previewX, frame.previewZ,
                 frame.previewScale, frame.previewX + frame.previewCenterOffsetX,
                 frame.previewZ + frame.previewCenterOffsetZ, DrawStyle::LitNoCast, false,
                 frame.previewTree);
    }
}

/**
 * @brief Dessine la pile d'un support : chaque élément à sa base, tourné selon le cap de la voie.
 *
 * Les éléments ont leur origine au milieu de l'axe de la voie, au bas de l'élément, et suivent
 * la voie le long de Z : le cap se dessine donc comme celui d'un rail (angle Raylib -cap).
 * @param elements Modèles des six éléments du style actif, dans l'ordre de SupportElement ;
 *        un élément absent (nullptr) n'est pas dessiné.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @param height Hauteur du dessus du support, en plaques.
 * @param x Abscisse du centre du support, en unités du monde.
 * @param z Ordonnée Z du centre du support, en unités du monde.
 * @param angleDegrees Rotation autour de Y, en degrés (convention Raylib).
 * @param scale Échelle uniforme (rebond de l'aperçu), 1 au repos.
 * @param tint Teinte multipliée à la couleur des modèles.
 * @param style Style de dessin de la passe.
 * @return Aucun (void).
 */
void drawSupportStack(std::span<const Model *const> elements, ToyPipeline &painter,
                      railway::Plates height, double x, double z, float angleDegrees, double scale,
                      Color tint, DrawStyle style) {
    const auto factor = static_cast<float>(scale);
    for (const auto &layer : railway::composeSupport(height)) {
        const auto index = static_cast<std::size_t>(layer.element);
        const Model *model = index < elements.size() ? elements[index] : nullptr;
        if (model == nullptr) {
            continue;
        }
        const Vector3 position{static_cast<float>(x),
                               static_cast<float>(railway::plateHeight(layer.base) * scale),
                               static_cast<float>(z)};
        painter.drawModel(*model, placement(position, angleDegrees, {factor, factor, factor}), tint,
                          style);
    }
}

/**
 * @brief Dessine les supports automatiques du circuit, puis ceux de l'aperçu de pose.
 *
 * Les supports posés projettent une ombre comme les rails. Ceux de l'aperçu prennent sa teinte
 * (sauge ou rose terre) et suivent sa pose animée ; comme lui, ils ne projettent pas d'ombre et
 * ne sont pas dessinés dans la passe d'ombre.
 * @param frame Image contenant supports, aperçu et pose animée de l'aperçu.
 * @param elements Modèles des six éléments du style actif, dans l'ordre de SupportElement.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param shadowPass Vrai pendant la passe d'ombre.
 * @return Aucun (void).
 */
void drawSupports(const RenderFrame &frame, std::span<const Model *const> elements,
                  ToyPipeline &painter, bool shadowPass) {
    constexpr double kStepDegrees = 360.0 / railway::kHeadingCount;
    if (std::ranges::all_of(elements, [](const Model *model) { return model == nullptr; })) {
        return;
    }
    for (const auto &site : frame.supports) {
        drawSupportStack(elements, painter, site.height, site.point.x, site.point.z,
                         -static_cast<float>(site.heading * kStepDegrees), 1.0, WHITE,
                         DrawStyle::GroundLit);
    }
    if (shadowPass || !frame.preview || frame.previewSupports.empty()) {
        return;
    }
    const Color tint = previewTint(frame.previewAllowed);
    const double centerX = frame.previewX + frame.previewCenterOffsetX;
    const double centerZ = frame.previewZ + frame.previewCenterOffsetZ;
    const double c = std::cos(frame.previewAngle);
    const double s = std::sin(frame.previewAngle);
    for (const auto &site : frame.previewSupports) {
        // Même rotation que rotateRailPoint, d'angle continu : le support suit l'aperçu animé.
        const double x = frame.previewX + site.point.x * c - site.point.z * s;
        const double z = frame.previewZ + site.point.x * s + site.point.z * c;
        const double degrees =
            site.heading * kStepDegrees + frame.previewAngle * 180.0 / std::numbers::pi;
        drawSupportStack(elements, painter, site.height,
                         centerX + (x - centerX) * frame.previewScale,
                         centerZ + (z - centerZ) * frame.previewScale, -static_cast<float>(degrees),
                         frame.previewScale, tint, DrawStyle::LitNoCast);
    }
}

/**
 * @brief Dessine les piles et les extrémités des ports d'about des ponts.
 *
 * La pile est centrée sur le port, orientée selon son cap, pied au plateau ; ses éléments
 * suivent composePier(pierHeight(A)). L'extrémité en bois a son repère au port, pont vers -Z :
 * elle est tournée pour que son +Z local suive la tangente sortante du port (cap - 16).
 * Le treillis n'a pas d'extrémité (models.end est nul) : son montant incliné est dans le panneau.
 * @param frame Image contenant les ports d'about à habiller.
 * @param bridges Modèles du pont du style actif.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @return Aucun (void).
 */
void drawBridgeAbutments(const RenderFrame &frame, const BridgeModels &bridges,
                         ToyPipeline &painter) {
    constexpr double kStepDegrees = 360.0 / railway::kHeadingCount;
    for (const auto &abutment : frame.bridgeAbutments) {
        const auto x = static_cast<float>(abutment.point.x);
        const auto z = static_cast<float>(abutment.point.z);
        const auto pierAngle = -static_cast<float>(abutment.heading * kStepDegrees);
        for (const auto &layer : railway::composePier(railway::pierHeight(abutment.altitude))) {
            const auto index = static_cast<std::size_t>(layer.element);
            const Model *model = index < bridges.pier.size() ? bridges.pier[index] : nullptr;
            if (model == nullptr) {
                continue;
            }
            const Vector3 position{x, static_cast<float>(railway::plateHeight(layer.base)), z};
            painter.drawModel(*model, placement(position, pierAngle, {1.0F, 1.0F, 1.0F}), WHITE,
                              DrawStyle::GroundLit);
        }
        // Une pile intermédiaire (P6.K) porte le tablier continu : pas d'extrémité de pont.
        if (bridges.end != nullptr && !abutment.intermediate) {
            const unsigned turn =
                (abutment.heading + railway::kHeadingCount / 2) % railway::kHeadingCount;
            const Vector3 position{x, static_cast<float>(railway::plateHeight(abutment.altitude)),
                                   z};
            painter.drawModel(
                *bridges.end,
                placement(position, -static_cast<float>(turn * kStepDegrees), {1.0F, 1.0F, 1.0F}),
                WHITE, DrawStyle::GroundLit);
        }
    }
}

/**
 * @brief Dessine une passe des pièces en main, soulevées et agrandies autour de leur centre.
 * @param frame Image contenant les pièces soulevées, leur hauteur et leur échelle.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param tint Teinte multipliée à la couleur de base des modèles.
 * @param style Éclairée sans ombre portée, ou plate pour une passe additive.
 * @param bridges Modèles du pont du style actif, pour les travées du groupe en main.
 * @return Aucun (void).
 */
void drawLiftedPass(const RenderFrame &frame, const ResourceCache &models,
                    TurnoutAnimator &animator, ToyPipeline &painter, Color tint, DrawStyle style,
                    const BridgeModels &bridges) {
    const double scale = frame.liftScale;
    for (std::size_t liftedIndex = 0; liftedIndex < frame.liftedRails.size(); ++liftedIndex) {
        const auto &lifted = frame.liftedRails[liftedIndex];
        // Un aiguillage déplacé garde sa position ; le fantôme d'un collage part en voie directe.
        const Model *model = railModel(frame, models, animator, lifted.rail, !frame.liftGhost);
        if (model == nullptr) {
            continue;
        }
        // Un groupe déplacé garde son altitude : le soulèvement s'y ajoute.
        const Vector3 position{
            static_cast<float>(frame.liftCenterX + (lifted.x - frame.liftCenterX) * scale),
            static_cast<float>(frame.liftHeight + railway::plateHeight(lifted.rail.pose.altitude)),
            static_cast<float>(frame.liftCenterZ + (lifted.z - frame.liftCenterZ) * scale)};
        const auto factor = static_cast<float>(scale);
        const auto transform =
            placement(position, raylibYawDegrees(lifted.angle), {factor, factor, factor});
        painter.drawModel(*model, transform, tint, style);
        // Travée d'un rail ponté du groupe : ses ports d'about sont ceux du groupe seul.
        const auto deck =
            std::ranges::find(frame.liftedDecks, liftedIndex, &railway::BridgeDeck::rail);
        if (deck != frame.liftedDecks.end()) {
            if (const Model *dress = deckModel(bridges, *deck)) {
                painter.drawModel(*dress, transform, tint, style);
            }
        }
    }
}

/**
 * @brief Dessine le groupe soulevé : ombre douce au sol puis pièces au-dessus, légèrement
 *        agrandies autour du centre du groupe.
 * @param frame Image contenant les pièces soulevées et leur hauteur.
 * @param models Cache contenant un modèle statique sous chaque identifiant de type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param bridges Modèles du pont du style actif, pour les travées du groupe en main.
 * @return Aucun (void).
 */
void drawLiftedRails(const RenderFrame &frame, const ResourceCache &models,
                     TurnoutAnimator &animator, ToyPipeline &painter, const BridgeModels &bridges) {
    namespace theme = ui::theme;
    if (frame.liftedRails.empty()) {
        return;
    }
    const double scale = frame.liftScale;
    const double strength = std::clamp(frame.liftHeight / theme::kLiftHeight, 0.0, 1.0);
    // Ombre : le modèle aplati au ras du sol, teinté d'un brun translucide. Une première couche
    // plus large et plus pâle adoucit son bord. Elle marque la hauteur du groupe en main, qui ne
    // projette pas d'ombre dans la carte du soleil.
    // Le sol et la grille sont dessinés en lot différé alors que DrawMesh dessine aussitôt :
    // sans vidage préalable, l'ombre se mélangerait à la couleur de fond au lieu du sol. L'ombre
    // n'écrit pas la profondeur, pour ne masquer ni le sol ni ses propres couches.
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    constexpr std::array<double, 2> kShadowSpread{1.045, 1.0};
    constexpr std::array<double, 2> kShadowWeight{0.45, 0.75};
    for (std::size_t layer = 0; layer < kShadowSpread.size(); ++layer) {
        // Noir translucide : la teinte multiplie la couleur du modèle, seule l'opacité compte.
        const auto opacity = static_cast<unsigned char>(
            std::lround(255.0 * theme::kLiftShadowAlpha * kShadowWeight[layer] * strength));
        const Color shadow{0, 0, 0, opacity};
        const double spread = scale * kShadowSpread[layer];
        for (const auto &lifted : frame.liftedRails) {
            const Model *model = findModel(models, lifted.rail.type.value);
            if (model == nullptr) {
                continue;
            }
            const Vector3 position{
                static_cast<float>(frame.liftCenterX + (lifted.x - frame.liftCenterX) * spread),
                0.012F + 0.002F * static_cast<float>(layer),
                static_cast<float>(frame.liftCenterZ + (lifted.z - frame.liftCenterZ) * spread)};
            const auto factor = static_cast<float>(spread);
            painter.drawModel(
                *model,
                placement(position, raylibYawDegrees(lifted.angle), {factor, 0.01F, factor}),
                shadow, DrawStyle::Flat);
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Groupe déplacé : miel s'il peut être posé ; fantôme de collage : sauge translucide, comme
    // l'aperçu d'une pièce de la palette. Rose terre dans les deux cas sinon.
    Color tint = frame.liftAllowed ? toColor(theme::kHoney) : toColor(theme::kRose);
    if (frame.liftGhost) {
        tint = toColor(frame.liftAllowed ? theme::kSage : theme::kRose, theme::kGhostAlpha);
    }
    drawLiftedPass(frame, models, animator, painter, tint, DrawStyle::LitNoCast, bridges);
    // Un fantôme reçoit une seconde passe additive de sa teinte : il paraît clair et léger au
    // lieu d'assombrir le bois des traverses.
    if (frame.liftGhost) {
        BeginBlendMode(BLEND_ADDITIVE);
        drawLiftedPass(frame, models, animator, painter,
                       toColor(frame.liftAllowed ? theme::kSage : theme::kRose, theme::kGhostGlow),
                       DrawStyle::Flat, bridges);
        EndBlendMode();
    }
}

/**
 * @brief Dessine un disque horizontal plat posé juste au-dessus du sol.
 * @param x Abscisse du centre, en unités du monde.
 * @param z Ordonnée Z du centre, en unités du monde.
 * @param height Hauteur du disque au-dessus du sol, en unités du monde.
 * @param radius Rayon du disque, en unités du monde.
 * @param color Couleur de remplissage, éventuellement translucide.
 * @return Aucun (void).
 */
void drawGroundDisc(double x, double z, float height, float radius, Color color) {
    if (radius <= 0.0F || color.a == 0) {
        return;
    }
    DrawCylinder({static_cast<float>(x), height, static_cast<float>(z)}, radius, radius, 0.004F, 28,
                 color);
}

/**
 * @brief Signale les ports libres proches par des disques miel pulsants et dessine les anneaux
 *        du « clac » des pièces récemment posées.
 * @param frame Image contenant les ports signalés, les rebonds et le temps d'animation.
 * @return Aucun (void).
 */
void drawPlacementCues(const RenderFrame &frame) {
    namespace theme = ui::theme;
    const double wave =
        std::sin(2.0 * std::numbers::pi * theme::kPortPulseHz * frame.animationSeconds);
    // Les disques sont dessinés par-dessus les rails : un port libre reste visible même lorsque
    // l'extrémité de la voie le recouvre en partie.
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    for (const auto &hint : frame.portHints) {
        const double base = hint.magnet ? theme::kPortMagnetRadius : theme::kPortHintRadius;
        const auto radius = static_cast<float>(base * (1.0 + theme::kPortPulseAmplitude * wave));
        const double alpha = hint.magnet ? 0.9 + 0.1 * wave : 0.55 + 0.2 * wave;
        const auto discBase = static_cast<float>(hint.y);
        drawGroundDisc(hint.x, hint.z, discBase + 0.05F, radius * 1.55F,
                       toColor(theme::kHoney, alpha * 0.3));
        drawGroundDisc(hint.x, hint.z, discBase + 0.055F, radius, toColor(theme::kHoney, alpha));
        if (hint.magnet) {
            drawGroundDisc(hint.x, hint.z, discBase + 0.06F, radius * 0.45F,
                           toColor(theme::kCreamLight, 0.85));
        }
    }
    // Leviers d'aiguillage : anneau miel au survol, rose terre lors d'un refus. L'anneau entoure
    // le boîtier sans le recouvrir.
    for (const auto &turnout : frame.turnouts) {
        const double amount = std::max(turnout.hover, turnout.refusal);
        if (amount <= 0.0) {
            continue;
        }
        const auto cue = turnout.refusal > 0.0 ? mixColor(theme::kHoney, theme::kRose,
                                                          std::min(1.0, turnout.refusal * 2.0))
                                               : toColor(theme::kHoney);
        const double breathe = 1.0 + 0.06 * wave * turnout.hover;
        const auto radius = static_cast<float>(theme::kLeverCueRadius * breathe);
        const Vector3 center{static_cast<float>(turnout.leverX),
                             static_cast<float>(turnout.leverY) + 0.07F,
                             static_cast<float>(turnout.leverZ)};
        const Color ring{cue.r, cue.g, cue.b,
                         static_cast<unsigned char>(std::lround(230.0 * amount))};
        for (int line = 0; line < 4; ++line) {
            DrawCircle3D(center, radius - 0.011F * static_cast<float>(line), {1.0F, 0.0F, 0.0F},
                         90.0F, ring);
        }
        const Color halo{cue.r, cue.g, cue.b,
                         static_cast<unsigned char>(std::lround(70.0 * amount))};
        DrawCircle3D(center, radius + 0.03F, {1.0F, 0.0F, 0.0F}, 90.0F, halo);
        DrawCircle3D(center, radius + 0.045F, {1.0F, 0.0F, 0.0F}, 90.0F, halo);
    }
    for (const auto &pulse : frame.placementPulses) {
        if (!pulse.ring) {
            continue;
        }
        const double eased = 1.0 - (1.0 - pulse.progress) * (1.0 - pulse.progress);
        const auto radius = static_cast<float>(theme::kPlaceRingRadius * (0.3 + 0.7 * eased));
        const auto color = toColor(theme::kHoney, 0.9 * (1.0 - pulse.progress));
        const Vector3 center{static_cast<float>(pulse.ringX),
                             static_cast<float>(pulse.ringY) + 0.06F,
                             static_cast<float>(pulse.ringZ)};
        for (int ring = 0; ring < 4; ++ring) {
            DrawCircle3D(center, radius - 0.012F * static_cast<float>(ring), {1.0F, 0.0F, 0.0F},
                         90.0F, color);
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthTest();
}

/**
 * @brief Dessine des pièces de matériel roulant avec une teinte et un style.
 *
 * Le lacet suit la convention des rails : un cap a se dessine avec l'angle Raylib -a autour de Y.
 * Le roulis est appliqué d'abord, autour de l'axe X local : la rotation Raylib d'angle -roulis
 * envoie le haut de la roue vers -Z, l'avant du modèle, donc la roue roule vers l'avant quand le
 * roulis croît. Le dévers d'une caisse déraillée (N3.6) tourne ensuite autour de l'axe avant
 * (Z local), puis le tangage d'une pente, avant le lacet (core::orientLocal).
 * @param parts Pièces à dessiner.
 * @param models Cache contenant leurs modèles ; une pièce sans modèle est ignorée.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @param tint Teinte multipliée (ou ajoutée en passe additive).
 * @param style Style d'éclairage de la passe.
 * @return Aucun (void).
 */
void drawStockParts(std::span<const core::VehicleInstance> parts, const ResourceCache &models,
                    ToyPipeline &painter, Color tint, DrawStyle style) {
    for (const auto &part : parts) {
        const Model *model = findModel(models, part.model);
        if (model == nullptr) {
            continue;
        }
        const float yawDegrees = raylibYawDegrees(part.yaw);
        // MatrixRotateX(+tangage) relève l'avant -Z du modèle : (0, 0, -1) devient
        // (0, sin p, -cos p), avant le lacet et la translation.
        Matrix local = MatrixRotateX(-static_cast<float>(part.roll));
        if (part.bank != 0.0) {
            local = MatrixMultiply(local, MatrixRotateZ(static_cast<float>(part.bank)));
        }
        const Matrix transform =
            MatrixMultiply(MatrixMultiply(local, MatrixRotateX(static_cast<float>(part.pitch))),
                           placement({static_cast<float>(part.x), static_cast<float>(part.y),
                                      static_cast<float>(part.z)},
                                     yawDegrees, {1.0F, 1.0F, 1.0F}));
        painter.drawModel(*model, transform, tint, style);
    }
}

/**
 * @brief Dessine sous chaque caisse une plaque translucide posée sur les rails : repère coloré
 *        du fantôme d'un véhicule (sauge ou rose) ou du train actif, lisible quelle que soit la
 *        couleur de la caisse.
 * @param parts Pièces de matériel roulant ; seules les caisses reçoivent une plaque.
 * @param color Couleur de la plaque, translucide.
 * @return Aucun (void).
 */
void drawStockPads(std::span<const core::VehicleInstance> parts, Color color) {
    if (parts.empty() || color.a == 0) {
        return;
    }
    // Plaque juste au-dessus du dessus du rail (0,1), plus large et plus longue que la caisse ;
    // elle n'écrit pas la profondeur pour ne masquer ni les roues ni les traverses.
    constexpr float kPadHeight = 0.115F;
    constexpr float kPadWidth = 1.12F;
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (const auto &part : parts) {
        if (!simulation::isBodyModel(part.model)) {
            continue;
        }
        float length = static_cast<float>(2.0 * simulation::kWagonHalfLength);
        if (part.model == simulation::kSteamLocomotiveModelId) {
            length = static_cast<float>(2.0 * simulation::kSteamHalfLength);
        } else if (part.model == simulation::kTenderModelId) {
            length = static_cast<float>(2.0 * simulation::kTenderHalfLength);
        }
        rlPushMatrix();
        rlTranslatef(static_cast<float>(part.x), static_cast<float>(part.y) + kPadHeight,
                     static_cast<float>(part.z));
        rlRotatef(raylibYawDegrees(part.yaw), 0.0F, 1.0F, 0.0F);
        rlRotatef(static_cast<float>(part.pitch * 180.0 / std::numbers::pi), 1.0F, 0.0F, 0.0F);
        rlRotatef(static_cast<float>(part.bank * 180.0 / std::numbers::pi), 0.0F, 0.0F, 1.0F);
        DrawCube({0.0F, 0.0F, 0.0F}, kPadWidth, 0.012F, length + 0.15F, color);
        rlPopMatrix();
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

/**
 * @brief Dessine les pièces de matériel roulant : caisse, bogies et essieux montés.
 * @param frame Image contenant les pièces à dessiner.
 * @param models Cache contenant les modèles de la locomotive, du wagon, du bogie et de l'essieu
 *        monté.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @return Aucun (void).
 */
void drawRollingStock(const RenderFrame &frame, const ResourceCache &models, ToyPipeline &painter) {
    drawStockParts(frame.rollingStock, models, painter, WHITE, DrawStyle::VehicleLit);
}

/**
 * @brief Dessine les retours du matériel roulant (N3.1, N3.4) : léger halo miel pâle pulsant
 *        du train actif, halo miel du véhicule sélectionné, puis fantôme translucide du véhicule
 *        en main ou du convoi soulevé (sauge s'il peut être posé, rose sinon).
 *
 * Chaque retour pose une plaque translucide de sa couleur sous les caisses (drawStockPads) ; les
 * halos ajoutent une seconde passe additive, sans éclairage, des pièces déjà dessinées, qui
 * éclaircit leurs couleurs sans les remplacer.
 * @param frame Image contenant le matériel roulant, le train actif et le fantôme.
 * @param models Cache contenant les modèles du matériel roulant.
 * @param painter Chaîne d'image qui dessine chaque modèle.
 * @return Aucun (void).
 */
void drawStockOverlays(const RenderFrame &frame, const ResourceCache &models,
                       ToyPipeline &painter) {
    namespace theme = ui::theme;
    const double wave = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * theme::kSelectionPulseHz *
                                             frame.animationSeconds);
    if (!frame.activeStock.empty() || !frame.selectedStock.empty()) {
        painter.flush();
        // Plaques sous les caisses, puis seconde passe additive qui éclaircit les caisses.
        drawStockPads(frame.activeStock,
                      toColor(theme::kHoneyLight, kActivePadAlpha * (0.75 + 0.25 * wave)));
        drawStockPads(frame.selectedStock, toColor(theme::kHoney, 0.6 + 0.3 * wave));
        BeginBlendMode(BLEND_ADDITIVE);
        drawStockParts(frame.activeStock, models, painter,
                       toColor(theme::kHoneyLight, kActiveTrainGlow * (0.7 + 0.3 * wave)),
                       DrawStyle::Flat);
        drawStockParts(frame.selectedStock, models, painter,
                       toColor(theme::kHoney, kSelectionGlow * (0.6 + 0.4 * wave)),
                       DrawStyle::Flat);
        painter.flush();
        EndBlendMode();
    }
    if (frame.vehicleGhost.empty()) {
        return;
    }
    const auto &hue = frame.vehicleGhostAllowed ? theme::kSage : theme::kRose;
    painter.flush();
    drawStockPads(frame.vehicleGhost, toColor(hue, 0.9));
    drawStockParts(frame.vehicleGhost, models, painter, toColor(hue, theme::kGhostAlpha),
                   DrawStyle::LitNoCast);
    painter.flush();
    BeginBlendMode(BLEND_ADDITIVE);
    drawStockParts(frame.vehicleGhost, models, painter, toColor(hue, theme::kGhostGlow),
                   DrawStyle::Flat);
    painter.flush();
    EndBlendMode();
}

/**
 * @brief Dessine les voitures : carrosserie teintée de la couleur de chaque voiture, puis ses
 *        détails sans teinte ; un modèle absent est ignoré.
 * @param frame Image contenant les voitures.
 * @param models Cache contenant les modèles des voitures.
 * @param painter Chaîne d'image qui dessine chaque modèle selon la passe en cours.
 * @return Aucun (void).
 */
void drawCars(const RenderFrame &frame, const ResourceCache &models, ToyPipeline &painter) {
    for (const auto &car : frame.cars) {
        const Matrix transform =
            placement({car.x, car.y, car.z}, raylibYawDegrees(car.yaw), {1.0F, 1.0F, 1.0F});
        for (const auto &[id, tint] :
             {std::pair{car.body, Color{car.red, car.green, car.blue, 255}},
              std::pair{car.trim, WHITE}}) {
            if (const Model *model = findModel(models, id)) {
                painter.drawModel(*model, transform, tint, DrawStyle::VehicleLit);
            }
        }
    }
}

/**
 * @brief Dessine les ampoules des guirlandes, des feux tricolores et des feux de passage à
 *        niveau : une petite sphère colorée non éclairée par ampoule.
 *
 * Seule l'ampoule est dessinée ici ; son rayonnement est un halo doux (drawGlows) et la
 * lumière qu'elle projette est calculée par le shader.
 * @param frame Image contenant les ampoules.
 * @param volume Volume vu par la passe ; une ampoule entièrement hors de lui n'est pas envoyée
 *        (N1.5).
 * @return Aucun (void).
 */
void drawBulbs(const RenderFrame &frame, const ViewVolume &volume) {
    for (const auto &bulb : frame.bulbs) {
        const float radius = bulb.radius * 0.8F;
        if (!volume.mayContain({bulb.x, bulb.y, bulb.z, radius})) {
            continue;
        }
        DrawSphereEx({bulb.x, bulb.y, bulb.z}, radius, 6, 8,
                     Color{bulb.red, bulb.green, bulb.blue, 255});
    }
}

/**
 * @brief Dessine les feuilles et pétales qui tombent (N4.4) : petits losanges des deux faces,
 *        couleur assombrie la nuit (ils ne sont pas éclairés par le shader).
 * @param frame Image contenant les feuilles.
 * @param volume Volume vu par la passe ; une feuille hors de lui n'est pas envoyée.
 * @param night Part de nuit de l'ambiance, de 0 (jour) à 1 (pleine nuit).
 * @return Aucun (void).
 */
void drawFallingLeaves(const RenderFrame &frame, const ViewVolume &volume, float night) {
    const float light = 1.0F - 0.7F * std::clamp(night, 0.0F, 1.0F);
    const auto channel = [light](std::uint8_t value) {
        return static_cast<unsigned char>(std::lround(static_cast<float>(value) * light));
    };
    for (const auto &leaf : frame.fallingLeaves) {
        if (!volume.mayContain({leaf.x, leaf.y, leaf.z, leaf.size})) {
            continue;
        }
        const Color color{channel(leaf.red), channel(leaf.green), channel(leaf.blue), 255};
        // Losange penché qui tourne sur lui-même pendant la chute.
        const float c = std::cos(leaf.spin);
        const float s = std::sin(leaf.spin);
        const Vector3 center{leaf.x, leaf.y, leaf.z};
        const Vector3 along{c * leaf.size, 0.35F * leaf.size, s * leaf.size};
        const Vector3 across{-s * leaf.size * 0.55F, 0.0F, c * leaf.size * 0.55F};
        const Vector3 tip = Vector3Add(center, along);
        const Vector3 tail = Vector3Subtract(center, along);
        const Vector3 left = Vector3Add(center, across);
        const Vector3 right = Vector3Subtract(center, across);
        // Les deux sens de parcours : la feuille reste visible de dessus comme de dessous.
        DrawTriangle3D(tip, left, tail, color);
        DrawTriangle3D(tail, right, tip, color);
        DrawTriangle3D(tip, tail, left, color);
        DrawTriangle3D(tail, tip, right, color);
    }
}

/**
 * @brief Dessine les lisses des passages à niveau : barreau à bandes rouges et blanches, tourné
 *        selon sa direction puis levé autour de son axe.
 * @param frame Image contenant les lisses.
 * @return Aucun (void).
 */
void drawCrossingBarriers(const RenderFrame &frame) {
    constexpr int kStripes = 7;
    constexpr float kThickness = 0.07F;
    for (const auto &barrier : frame.barriers) {
        const float stripe = barrier.length / static_cast<float>(kStripes);
        rlPushMatrix();
        rlTranslatef(barrier.x, barrier.y, barrier.z);
        rlRotatef(barrier.yawDegrees, 0.0F, 1.0F, 0.0F);
        // La lisse part vers -Z local ; une rotation positive autour de X la lève vers +Y.
        rlRotatef(barrier.raiseDegrees, 1.0F, 0.0F, 0.0F);
        for (int index = 0; index < kStripes; ++index) {
            const Color color =
                index % 2 == 0 ? Color{214, 38, 38, 255} : Color{245, 245, 240, 255};
            DrawCube({0.0F, 0.0F, -(static_cast<float>(index) + 0.5F) * stripe}, kThickness,
                     kThickness, stripe, color);
        }
        rlPopMatrix();
    }
}

/**
 * @brief Dessine la grille légère du plateau, affichée seulement en construction.
 * @param halfExtent Demi-côté du plateau, en unités du monde.
 * @param alpha Opacité de la grille, de 0 (cachée) à 1.
 * @return Aucun (void).
 */
void drawConstructionGrid(double halfExtent, float alpha) {
    if (alpha <= 0.01F || halfExtent <= 0.0) {
        return;
    }
    namespace theme = ui::theme;
    constexpr float kSpacing = 2.0F;
    constexpr float kHeight = 0.004F;
    const auto half = static_cast<float>(halfExtent);
    const int lines = static_cast<int>(std::floor(half / kSpacing));
    const Color color = toColor(theme::kCreamLight, 0.32 * static_cast<double>(alpha));
    rlBegin(RL_LINES);
    rlColor4ub(color.r, color.g, color.b, color.a);
    for (int index = -lines; index <= lines; ++index) {
        const float offset = static_cast<float>(index) * kSpacing;
        rlVertex3f(offset, kHeight, -half);
        rlVertex3f(offset, kHeight, half);
        rlVertex3f(-half, kHeight, offset);
        rlVertex3f(half, kHeight, offset);
    }
    rlEnd();
}

} // namespace

/**
 * @brief Indique si une pièce de matériel roulant est une caisse (ni bogie ni essieu monté).
 * @param model Identifiant du modèle de la pièce.
 * @return Vrai pour une locomotive ou un wagon, qui reçoit une ombre de contact et des feux.
 */
bool isVehicleBody(std::string_view model) noexcept {
    return simulation::isBodyModel(model);
}

/**
 * @brief Calcule les ombres de contact des caisses les plus proches de la cible de la caméra.
 * @param frame Image contenant le matériel roulant.
 * @param bodyBounds Boîtes englobantes locales des caisses, indexées par identifiant de modèle.
 * @param target Cible de la caméra, pour choisir les caisses visibles en priorité.
 * @param scratch Listes de travail réutilisées ; contacts reçoit le résultat.
 * @return Au plus kMaxContactShadows empreintes, de la plus proche à la plus lointaine.
 */
std::span<const ContactShadow>
collectContactShadows(const RenderFrame &frame,
                      const std::map<std::string, BoundingBox, std::less<>> &bodyBounds,
                      Vector3 target, FrameScratch &scratch) {
    auto &found = scratch.rankedContacts;
    found.clear();
    for (const auto &part : frame.rollingStock) {
        const auto bounds = bodyBounds.find(part.model);
        if (!isVehicleBody(part.model) || bounds == bodyBounds.end()) {
            continue;
        }
        const BoundingBox &box = bounds->second;
        // Le cap suit la convention des rails : avant = (sin cap, -cos cap) dans le plan X/Z.
        ContactShadow contact;
        contact.centerX = static_cast<float>(part.x);
        contact.centerZ = static_cast<float>(part.z);
        // Une caisse déraillée assombrit le plateau sous elle, pas un rail disparu.
        contact.baseY = static_cast<float>(part.derailed ? simulation::kWreckFloor : part.y);
        contact.forwardX = static_cast<float>(std::sin(part.yaw));
        contact.forwardZ = static_cast<float>(-std::cos(part.yaw));
        contact.halfLength = (box.max.z - box.min.z) * 0.5F * 0.94F;
        contact.halfWidth = (box.max.x - box.min.x) * 0.5F * 0.92F;
        const float dx = contact.centerX - target.x;
        const float dz = contact.centerZ - target.z;
        found.emplace_back(dx * dx + dz * dz, contact);
    }
    std::ranges::sort(found, {}, &std::pair<float, ContactShadow>::first);
    auto &result = scratch.contacts;
    result.clear();
    for (const auto &entry : found) {
        if (result.size() == kMaxContactShadows) {
            break;
        }
        result.push_back(entry.second);
    }
    return result;
}

/**
 * @brief Dessine le contenu 3D du plateau jouable ou du diorama, sans ouvrir le mode 3D.
 *
 * Appelée deux fois par image avec la chaîne « jouet » : passe d'ombre (projeteurs seulement,
 * sans les repères dessinés en lot) puis passe de scène ; une seule fois en rendu plat de repli.
 * @param frame Données de l'image.
 * @param prototype Modèle GPU optionnel du décor de référence.
 * @param models Cache des modèles ferroviaires indexés par leur type.
 * @param animator Copies de travail des aiguillages en mouvement.
 * @param painter Chaîne d'image qui dessine les modèles.
 * @param shadowPass Vrai pendant la passe d'ombre.
 * @param gridAlpha Opacité de la grille de construction, de 0 à 1.
 * @param supportElements Modèles des éléments de support du style actif, dans l'ordre de
 *        SupportElement ; vide ou nul si les supports ne sont pas disponibles.
 * @param bridges Modèles du pont du style actif (travées, extrémités et piles).
 * @param trees Modèles des arbres (N4.2) ; un arbre sans modèle est dessiné par son aperçu.
 * @param scratch Listes de travail réutilisées d'une image à l'autre.
 * @return Aucun (void).
 */
void drawWorldContent(const RenderFrame &frame, const Model *prototype, const ResourceCache &models,
                      TurnoutAnimator &animator, ToyPipeline &painter, bool shadowPass,
                      float gridAlpha, std::span<const Model *const> supportElements,
                      const BridgeModels &bridges, const TreeModels &trees, FrameScratch &scratch) {
    // Sauge du plateau provisoire : sous le soleil doré et l'étalonnage chaud, une base un peu
    // plus froide restitue à l'écran la teinte d'avant P5.A au lieu d'un vert-jaune délavé.
    const bool lit = painter.ready();
    const Color boardColor = lit ? Color{164, 190, 162, 255} : Color{184, 202, 158, 255};
    if (frame.scene == SceneKind::Board) {
        if (!shadowPass) {
            const float side = static_cast<float>(frame.boardHalfExtent * 2.0);
            if (lit) {
                painter.drawGroundPlane({0.0F, -0.03F, 0.0F}, side, side, boardColor);
            } else {
                DrawPlane({0.0F, -0.03F, 0.0F}, {side, side}, boardColor);
            }
            drawConstructionGrid(frame.boardHalfExtent, lit ? gridAlpha : 1.0F);
        }
        drawRails(frame, models, animator, painter, bridges, trees, shadowPass, scratch.decks,
                  scratch.trees);
        drawSupports(frame, supportElements, painter, shadowPass);
        drawBridgeAbutments(frame, bridges, painter);
        if (!shadowPass) {
            // Ombre du groupe soulevé et repères changent la profondeur et le mélange : les
            // pièces opaques en attente (N1.3) sont dessinées avant, dans l'ordre d'origine.
            painter.flush();
            drawLiftedRails(frame, models, animator, painter, bridges);
            drawPlacementCues(frame);
        }
        drawRollingStock(frame, models, painter);
        if (!shadowPass) {
            drawStockOverlays(frame, models, painter);
        }
        drawCars(frame, models, painter);
        if (!shadowPass) {
            drawCrossingBarriers(frame);
            drawBulbs(frame, painter.passVolume());
            drawFallingLeaves(frame, painter.passVolume(), painter.ambience().nightGlow);
        }
    } else {
        if (!shadowPass) {
            if (lit) {
                painter.drawBox({0.0F, -0.22F, 0.0F}, {9.0F, 0.44F, 6.0F}, boardColor);
            } else {
                DrawCube({0.0F, -0.22F, 0.0F}, 9.0F, 0.44F, 6.0F, boardColor);
            }
        }
        if (prototype != nullptr) {
            painter.drawModel(*prototype, MatrixIdentity(), WHITE, DrawStyle::GroundLit);
        } else if (!shadowPass) {
            for (int index = -8; index <= 8; ++index) {
                DrawCube({static_cast<float>(index) * 0.45F, 0.08F, 0.0F}, 0.23F, 0.16F, 1.02F,
                         Color{154, 111, 79, 255});
            }
            DrawCube({0.0F, 0.20F, -0.35F}, 8.0F, 0.10F, 0.09F, DARKGRAY);
            DrawCube({0.0F, 0.20F, 0.35F}, 8.0F, 0.10F, 0.09F, DARKGRAY);
            DrawCube({0.0F, 0.50F, 0.0F}, 1.7F, 0.30F, 0.82F, Color{67, 82, 91, 255});
            DrawCylinderEx({-0.18F, 0.94F, 0.0F}, {0.77F, 0.94F, 0.0F}, 0.30F, 0.30F, 16,
                           Color{202, 91, 72, 255});
            DrawCube({-0.55F, 0.93F, 0.0F}, 0.65F, 0.83F, 0.72F, Color{202, 91, 72, 255});
            DrawCube({-0.55F, 1.43F, 0.0F}, 0.80F, 0.16F, 0.88F, Color{67, 82, 91, 255});
            DrawCylinder({0.48F, 1.23F, 0.0F}, 0.12F, 0.10F, 0.43F, 12, DARKGRAY);
            DrawCylinder({2.4F, 0.0F, 1.8F}, 0.15F, 0.15F, 0.65F, 8, BROWN);
            DrawCylinder({2.4F, 0.40F, 1.8F}, 0.0F, 0.75F, 1.35F, 10, Color{75, 135, 95, 255});
            DrawCylinder({2.4F, 1.08F, 1.8F}, 0.0F, 0.52F, 1.06F, 10, Color{96, 156, 112, 255});
        }
    }
    // Instances encore en attente (matériel roulant, voitures, décor du diorama) : dessinées
    // avant les ampoules, halos et particules de l'appelant.
    painter.flush();
    if (frame.selectedGround && !shadowPass) {
        // Le marqueur flotte juste au-dessus du point touché : au sol, ou sur une voie en hauteur.
        auto marker = toRaylib(*frame.selectedGround);
        marker.y += 0.035F;
        DrawCircle3D(marker, 0.24F, {1.0F, 0.0F, 0.0F}, 90.0F, ORANGE);
    }
}

} // namespace tinytracks::rendering::drawing
