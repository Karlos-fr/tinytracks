/**
 * @file draw_effects.cpp
 * @brief Dessine les lumières de nuit, les halos, la pluie, la neige et l'écran de chargement
 *        (rond de rails, petit train et logo du jeu).
 */
#include "rendering/draw_effects.hpp"

#include "core/project_info.hpp"
#include "rendering/draw_helpers.hpp"
#include "rendering/draw_world.hpp"
#include "rendering/weather_look.hpp"
#include "simulation/train.hpp"
#include "ui/theme.hpp"
#include "ui/tween.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Fonctions de dessin Raylib internes au backend, partagées par ses unités de traduction. */
namespace tinytracks::rendering::drawing {

namespace {

/** @brief Rayon de la sphère qui englobe un panneau carré tourné vers la caméra, par unité de côté. */
constexpr float kBillboardReach = 0.7072F;

/** @brief Rayon de la sphère qui englobe un clapotis (anneau et gouttelettes), en unités. */
constexpr float kSplashReach = 0.35F;

/**
 * @brief Donne un point du rond de rails de l'écran de chargement, vu en perspective douce.
 * @param center Centre du rond, en pixels.
 * @param radiusX Demi-largeur du rond, en pixels.
 * @param radiusY Demi-hauteur du rond, en pixels.
 * @param angle Position sur le rond, en radians (0 à droite, croissant vers l'avant).
 * @return Point à l'écran.
 */
Vector2 loadingRingPoint(Vector2 center, float radiusX, float radiusY, double angle) noexcept {
    return {center.x + radiusX * static_cast<float>(std::cos(angle)),
            center.y + radiusY * static_cast<float>(std::sin(angle))};
}

/**
 * @brief Dessine la petite locomotive jouet de l'écran de chargement aux couleurs de celle du
 *        logo, vue de profil, roues sur l'origine, tournée vers les x positifs.
 * @param seconds Temps d'animation, en secondes (roues et cahots).
 * @param alpha Opacité, de 0 à 1.
 * @return Aucun (void).
 */
void drawLoadingLocomotive(double seconds, double alpha) {
    namespace theme = ui::theme;
    const float bob = 1.2F * static_cast<float>(std::sin(seconds * 14.0));
    // Couleurs de la locomotive du logo : caisse et chaudière vert sapin, toit et roues corail,
    // chapeau de cheminée, cerclage, face avant et chasse-pierres miel, fenêtre crème. Toutes
    // les coordonnées restent flottantes : rien n'est arrondi au pixel, le cahot reste fluide.
    DrawRectangleRounded({-12.0F, -27.0F + bob, 38.0F, 17.0F}, 0.6F, 12,
                         toColor(theme::kFir, alpha));
    // Reflet en haut de la chaudière, pour le volume.
    DrawRectangleRounded({-8.0F, -25.5F + bob, 30.0F, 4.0F}, 1.0F, 8,
                         toColor(theme::kFirLight, alpha));
    DrawRectangleRec({4.0F, -27.0F + bob, 4.0F, 17.0F}, toColor(theme::kHoneyBright, alpha));
    // Face avant ronde de la chaudière.
    DrawCircleV({25.5F, -18.5F + bob}, 6.0F, toColor(theme::kHoneyBright, alpha));
    DrawRectangleRounded({-29.0F, -39.0F + bob, 21.0F, 29.0F}, 0.25F, 8,
                         toColor(theme::kFir, alpha));
    DrawRectangleRounded({-24.0F, -35.0F + bob, 11.0F, 10.0F}, 0.4F, 8,
                         toColor(theme::kButter, alpha));
    DrawRectangleRounded({-32.0F, -44.0F + bob, 27.0F, 6.0F}, 0.8F, 8,
                         toColor(theme::kCoral, alpha));
    DrawRectangleRec({15.0F, -37.0F + bob, 7.0F, 11.0F}, toColor(theme::kFir, alpha));
    DrawRectangleRounded({12.5F, -41.0F + bob, 12.0F, 5.0F}, 0.8F, 8,
                         toColor(theme::kHoneyBright, alpha));
    DrawTriangle({26.0F, -12.0F + bob}, {26.0F, -3.0F}, {34.0F, -3.0F},
                 toColor(theme::kHoneyBright, alpha));
    // Roues qui tournent : bandage corail, moyeu miel, rayon miel.
    const auto spin = static_cast<float>(seconds * 9.0);
    for (const float x : {-18.0F, 0.0F, 17.0F}) {
        const float radius = x < -10.0F ? 8.5F : 7.0F;
        const Vector2 hub{x, -radius};
        DrawCircleV(hub, radius, toColor(theme::kCoral, alpha));
        DrawCircleV(hub, radius * 0.45F, toColor(theme::kHoneyBright, alpha));
        DrawLineEx(
            hub, {hub.x + radius * 0.85F * std::cos(spin), hub.y + radius * 0.85F * std::sin(spin)},
            2.0F, toColor(theme::kHoneyBright, alpha));
    }
}

/**
 * @brief Écrit le nom du jeu, chaque lettre ondulant à son tour : titre de secours de l'écran de
 *        chargement quand l'image du logo manque.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée (sinon police par défaut de Raylib).
 * @param centerX Milieu horizontal du titre, en pixels.
 * @param baseline Haut des lettres, en pixels.
 * @param scale Échelle de l'écran de chargement.
 * @param seconds Temps d'animation, en secondes.
 * @param alpha Opacité, de 0 à 1.
 * @return Bas du titre, en pixels.
 */
float drawLoadingTitle(const Font &font, bool fontReady, float centerX, float baseline, float scale,
                       double seconds, double alpha) {
    namespace theme = ui::theme;
    const std::string_view name = core::projectName();
    const Font &face = fontReady ? font : GetFontDefault();
    const float size = std::round(50.0F * scale);
    float total = 0.0F;
    std::vector<float> advances;
    for (const char letter : name) {
        const char glyph[2] = {letter, '\0'};
        advances.push_back(MeasureTextEx(face, glyph, size, 0.0F).x + 1.0F * scale);
        total += advances.back();
    }
    float x = centerX - total * 0.5F;
    for (std::size_t index = 0; index < name.size(); ++index) {
        const char glyph[2] = {name[index], '\0'};
        const float wave =
            5.0F * scale *
            static_cast<float>(std::sin(seconds * 3.2 - static_cast<double>(index) * 0.55));
        DrawTextEx(face, glyph,
                   {std::round(x + 2.0F * scale), std::round(baseline + wave + 3.0F * scale)}, size,
                   0.0F, toColor(theme::kShadow, alpha));
        DrawTextEx(face, glyph, {std::round(x), std::round(baseline + wave)}, size, 0.0F,
                   toColor(index < 4 ? theme::kSageDark : theme::kBrick, alpha));
        x += advances[index];
    }
    return baseline + size;
}

/**
 * @brief Dessine le logo du jeu sous le rond : il se pose avec un petit rebond puis flotte
 *        doucement.
 * @param logo Texture du logo détouré, d'identifiant non nul.
 * @param screenWidth Largeur de l'écran, en pixels.
 * @param top Bord haut du logo au repos, en pixels.
 * @param scale Échelle de l'écran de chargement.
 * @param seconds Temps d'animation, en secondes.
 * @param alpha Opacité, de 0 à 1.
 * @return Bas du logo au repos, en pixels.
 */
float drawLoadingLogo(const Texture2D &logo, float screenWidth, float top, float scale,
                      double seconds, double alpha) {
    const auto box = loadingLogoBox(screenWidth, top, scale,
                                    static_cast<float>(logo.width) /
                                        static_cast<float>(std::max(logo.height, 1)));
    if (box.width <= 0.0F) {
        return top;
    }
    const auto pop = static_cast<float>(ui::easeOutBack(std::clamp(seconds / 0.5, 0.0, 1.0)));
    const float bob = 3.0F * scale * static_cast<float>(std::sin(seconds * 2.4));
    const Rectangle source{0.0F, 0.0F, static_cast<float>(logo.width),
                           static_cast<float>(logo.height)};
    const Rectangle destination{box.x + box.width * 0.5F, box.y + box.height * 0.5F + bob,
                                box.width * pop, box.height * pop};
    DrawTexturePro(logo, source, destination, {destination.width * 0.5F, destination.height * 0.5F},
                   0.0F, toColor({255, 255, 255, 255}, alpha));
    return box.y + box.height;
}

} // namespace

/**
 * @brief Prépare le pinceau pour une caméra et une texture.
 * @param camera Caméra de la scène.
 * @param texture Texture des panneaux.
 * @return Aucun (constructeur).
 */
BillboardBrush::BillboardBrush(const Camera3D &camera, const Texture2D &texture) noexcept
    : texture_(texture) {
    const Matrix view = MatrixLookAt(camera.position, camera.target, camera.up);
    right_ = {view.m0, view.m4, view.m8};
}

/**
 * @brief Ajoute un panneau, comme DrawBillboard.
 * @param position Centre du panneau, en unités du monde.
 * @param scale Côté du panneau, en unités du monde.
 * @param tint Couleur multipliée à la texture.
 * @return Aucun (void).
 */
void BillboardBrush::draw(Vector3 position, float scale, Color tint) const {
    // Suite d'opérations recopiée de DrawBillboard, DrawBillboardRec et DrawBillboardPro de
    // Raylib 6.0 (sans rotation), pour produire les mêmes flottants.
    Rectangle source{0.0F, 0.0F, static_cast<float>(texture_.width),
                     static_cast<float>(texture_.height)};
    const Vector2 size{scale * std::fabs(source.width / source.height), scale};
    Vector2 origin = Vector2Scale(size, 0.5F);
    Vector3 right = Vector3Scale(right_, size.x);
    Vector3 up = Vector3Scale({0.0F, 1.0F, 0.0F}, size.y);
    if (size.x < 0.0F) {
        source.x -= size.x;
        source.width *= -1.0F;
        right = Vector3Negate(right);
        origin.x *= -1.0F;
    }
    if (size.y < 0.0F) {
        source.y -= size.y;
        source.height *= -1.0F;
        up = Vector3Negate(up);
        origin.y *= -1.0F;
    }
    const Vector3 origin3D = Vector3Add(Vector3Scale(Vector3Normalize(right), origin.x),
                                        Vector3Scale(Vector3Normalize(up), origin.y));
    std::array<Vector3, 4> points{Vector3Zero(), right, Vector3Add(up, right), up};
    for (auto &point : points) {
        point = Vector3Add(Vector3Subtract(point, origin3D), position);
    }
    const auto width = static_cast<float>(texture_.width);
    const auto height = static_cast<float>(texture_.height);
    const std::array<Vector2, 4> texcoords{
        Vector2{source.x / width, (source.y + source.height) / height},
        Vector2{(source.x + source.width) / width, (source.y + source.height) / height},
        Vector2{(source.x + source.width) / width, source.y / height},
        Vector2{source.x / width, source.y / height}};
    rlSetTexture(texture_.id);
    rlBegin(RL_QUADS);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    for (std::size_t index = 0; index < points.size(); ++index) {
        rlTexCoord2f(texcoords[index].x, texcoords[index].y);
        rlVertex3f(points[index].x, points[index].y, points[index].z);
    }
    rlEnd();
    rlSetTexture(0);
}

/**
 * @brief Dessine les ampoules des lumières de nuit (P8.B2) : petites sphères colorées ; leur
 *        halo doux est dessiné par drawGlows et la lumière qu'elles projettent par le shader
 *        (localLightsFor). Une lumière de rayon nul (source invisible) n'est pas dessinée.
 * @param lights Lumières de l'image.
 * @param nightGlow Part de nuit de l'ambiance, de 0 à 1.
 * @param volume Volume vu par la passe de scène ; une ampoule hors de lui n'est pas envoyée.
 * @return Aucun (void).
 */
void drawNightLights(std::span<const NightLight> lights, float nightGlow,
                     const ViewVolume &volume) {
    const auto channel = [](std::uint8_t value, float level) {
        return static_cast<unsigned char>(static_cast<float>(value) * (0.35F + 0.65F * level));
    };
    // Sélection et dessin dans la même boucle : aucune liste intermédiaire n'est allouée (N1.1).
    for (const auto &light : lights) {
        const float level = nightLightLevel(light, nightGlow);
        if (level <= 0.02F || light.radius <= 0.0F ||
            !volume.mayContain({static_cast<float>(light.position.x),
                                static_cast<float>(light.position.y),
                                static_cast<float>(light.position.z), light.radius})) {
            continue;
        }
        const auto &rgb = light.color;
        DrawSphereEx(
            {static_cast<float>(light.position.x), static_cast<float>(light.position.y),
             static_cast<float>(light.position.z)},
            light.radius, 6, 8,
            Color{channel(rgb[0], level), channel(rgb[1], level), channel(rgb[2], level), 255});
    }
}

/**
 * @brief Dessine le rayonnement des ampoules : un halo doux, dégradé gaussien toujours tourné
 *        vers la caméra, en mélange additif, caché par les objets placés devant (profondeur
 *        lue, pas écrite). Plus large et plus vif la nuit.
 * @param frame Image contenant les ampoules des guirlandes, feux tricolores et feux de passage
 *        à niveau.
 * @param lights Lumières de nuit de l'image (phares, feux, lanternes).
 * @param camera Caméra de la scène.
 * @param glow Texture du halo (dégradé radial blanc), ou texture vide : rien n'est dessiné.
 * @param night Part de nuit de l'ambiance, de 0 à 1.
 * @param volume Volume vu par la passe de scène ; un halo hors de lui n'est pas envoyé.
 * @return Aucun (void).
 */
void drawGlows(const RenderFrame &frame, std::span<const NightLight> lights, const Camera3D &camera,
               const Texture2D &glow, float night, const ViewVolume &volume) {
    if (glow.id == 0) {
        return;
    }
    night = std::clamp(night, 0.0F, 1.0F);
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    const float strength = 0.45F + 0.55F * night;
    const BillboardBrush brush(camera, glow);
    for (const auto &bulb : frame.bulbs) {
        const float glowLevel = std::clamp(bulb.glow, 0.0F, 1.0F) * strength;
        const float size = bulb.radius * (7.0F + 5.0F * night);
        if (glowLevel <= 0.01F ||
            !volume.mayContain({bulb.x, bulb.y, bulb.z, size * kBillboardReach})) {
            continue;
        }
        brush.draw(
            {bulb.x, bulb.y, bulb.z}, size,
            Color{bulb.red, bulb.green, bulb.blue, static_cast<unsigned char>(200.0F * glowLevel)});
    }
    for (const auto &light : lights) {
        const float level = nightLightLevel(light, night);
        const float size = light.radius * (8.0F + 6.0F * night);
        const Vector3 at{static_cast<float>(light.position.x), static_cast<float>(light.position.y),
                         static_cast<float>(light.position.z)};
        if (level <= 0.02F || light.radius <= 0.0F ||
            !volume.mayContain({at.x, at.y, at.z, size * kBillboardReach})) {
            continue;
        }
        const auto &rgb = light.color;
        brush.draw(
            at, size,
            Color{rgb[0], rgb[1], rgb[2], static_cast<unsigned char>(210.0F * level * strength)});
    }
    EndBlendMode();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

/**
 * @brief Dessine la pluie et la neige qui tombent autour du point regardé (P8.B4) : gouttes en
 *        traits fins inclinés par le vent, clapotis au sol (anneau et gouttelettes rejaillies),
 *        flocons en petits disques doux ; testés en profondeur mais sans l'écrire, après les
 *        objets opaques.
 * @param frame Image donnant les intensités, le vent, le temps d'animation et la caméra.
 * @param camera Caméra de la scène.
 * @param flake Texture de dégradé radial blanc des flocons et des gouttelettes, ou texture vide :
 *        ni neige ni gouttelettes.
 * @param night Part de nuit de l'ambiance, de 0 à 1 : pluie et neige sont plus discrètes la nuit.
 * @param scratch Listes de travail réutilisées pour les gouttes, clapotis et flocons.
 * @param volume Volume vu par la passe de scène ; une particule hors de lui n'est pas envoyée.
 * @return Aucun (void).
 */
void drawWeather(const RenderFrame &frame, const Camera3D &camera, const Texture2D &flake,
                 float night, FrameScratch &scratch, const ViewVolume &volume) {
    if (frame.rain <= 0.01F && frame.snow <= 0.01F) {
        return;
    }
    // Zone couverte proportionnelle au cadrage : la densité à l'écran reste semblable.
    const double halfWidth = std::clamp(frame.camera.verticalSize * 0.8, 6.0, 40.0);
    const FallArea area{
        {frame.camera.target.x, 0.0, frame.camera.target.z}, halfWidth, frame.windX, frame.windZ};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    // Tout part dans le lot de rlgl, dans l'ordre d'origine (N1.8) : traits des gouttes en un
    // seul bloc de lignes, panneaux par un pinceau dont le repère de caméra est calculé une fois.
    const BillboardBrush brush(camera, flake);
    if (frame.rain > 0.01F) {
        // Pluie : traînées fines et inclinées par le vent, plus pâles vers la queue ; chaque goutte
        // a sa vitesse, sa longueur et sa transparence. La nuit, elles se voient moins.
        const float base = std::clamp(170.0F - 80.0F * night, 0.0F, 255.0F);
        rainDropsInto(frame.rain, frame.animationSeconds, area, scratch.drops);
        rlBegin(RL_LINES);
        for (const auto &drop : scratch.drops) {
            const Vector3 motion = Vector3Normalize({frame.windX, -drop.speed, frame.windZ});
            const Vector3 top{static_cast<float>(drop.position.x),
                              static_cast<float>(drop.position.y),
                              static_cast<float>(drop.position.z)};
            const Vector3 middle = Vector3Add(top, Vector3Scale(motion, drop.size * 0.55F));
            const Vector3 head = Vector3Add(top, Vector3Scale(motion, drop.size));
            const Vector3 center = Vector3Lerp(top, head, 0.5F);
            if (!volume.mayContain({center.x, center.y, center.z, drop.size * 0.5F})) {
                continue;
            }
            const auto alpha = static_cast<unsigned char>(base * drop.alpha);
            // Mêmes sommets et couleurs que deux DrawLine3D successifs.
            rlColor4ub(190, 202, 220, static_cast<unsigned char>(alpha / 3));
            rlVertex3f(top.x, top.y, top.z);
            rlVertex3f(middle.x, middle.y, middle.z);
            rlColor4ub(206, 216, 232, alpha);
            rlVertex3f(middle.x, middle.y, middle.z);
            rlVertex3f(head.x, head.y, head.z);
        }
        rlEnd();
        // Clapotis : un anneau qui s'élargit et s'efface, et trois gouttelettes qui rejaillissent
        // en cloche, juste au-dessus de la chaussée des routes (0,06) et du marquage.
        rainSplashesInto(frame.rain, frame.animationSeconds, area, scratch.splashes);
        // Cercle unité de DrawCircle3D (36 segments de 10 degrés), calculé une fois par image.
        std::array<Vector2, 37> circle{};
        for (std::size_t step = 0; step < circle.size(); ++step) {
            const auto degrees = static_cast<int>(step) * 10;
            circle[step] = {sinf(DEG2RAD * static_cast<float>(degrees)),
                            cosf(DEG2RAD * static_cast<float>(degrees))};
        }
        for (const auto &splash : scratch.splashes) {
            const float age = std::clamp(splash.age, 0.0F, 1.0F);
            // Anneau discret qui s'estompe vite : on devine l'impact sans voir des bulles.
            const float fade = (1.0F - age) * (1.0F - age);
            const auto ring = static_cast<unsigned char>(base * 0.55F * fade);
            const Vector3 at{static_cast<float>(splash.position.x),
                             static_cast<float>(splash.position.y) + 0.075F,
                             static_cast<float>(splash.position.z)};
            // Anneau (rayon au plus 0,13) et gouttelettes (portée 0,16, saut 0,1, taille 0,05).
            if (!volume.mayContain({at.x, at.y, at.z, kSplashReach})) {
                continue;
            }
            // Même anneau que DrawCircle3D(at, rayon, axe X, 90 degrés), sans recalculer les
            // sinus de chaque sommet ; l'anneau garde sa place entre les gouttelettes, car
            // l'ordre du mélange compte là où ils se chevauchent.
            const float radius = 0.02F + 0.11F * age;
            rlPushMatrix();
            rlTranslatef(at.x, at.y, at.z);
            rlRotatef(90.0F, 1.0F, 0.0F, 0.0F);
            rlBegin(RL_LINES);
            for (std::size_t step = 0; step + 1 < circle.size(); ++step) {
                rlColor4ub(214, 224, 238, ring);
                rlVertex3f(circle[step].x * radius, circle[step].y * radius, 0.0F);
                rlVertex3f(circle[step + 1].x * radius, circle[step + 1].y * radius, 0.0F);
            }
            rlEnd();
            rlPopMatrix();
            if (flake.id == 0 || age > 0.7F) {
                continue;
            }
            for (int droplet = 0; droplet < 3; ++droplet) {
                const float angle = splash.seed * 6.2832F + static_cast<float>(droplet) * 2.094F;
                const float reach = 0.16F * age;
                const float hop = 0.5F * age * (1.0F - age / 0.7F);
                brush.draw(
                    {at.x + reach * std::cos(angle), at.y + hop, at.z + reach * std::sin(angle)},
                    0.05F, Color{226, 234, 246, ring});
            }
        }
    }
    if (frame.snow > 0.01F && flake.id != 0) {
        // Neige : flocons doux de tailles variées, les petits plus nombreux, chacun son opacité.
        const float level = 235.0F - 60.0F * night;
        snowFlakesInto(frame.snow, frame.animationSeconds, area, scratch.flakes);
        for (const auto &flakePosition : scratch.flakes) {
            const Vector3 at{static_cast<float>(flakePosition.position.x),
                             static_cast<float>(flakePosition.position.y),
                             static_cast<float>(flakePosition.position.z)};
            const float size = flakePosition.size * 2.6F;
            if (!volume.mayContain({at.x, at.y, at.z, size * kBillboardReach})) {
                continue;
            }
            brush.draw(
                at, size,
                Color{255, 255, 255, static_cast<unsigned char>(level * flakePosition.alpha)});
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

/**
 * @brief Dessine la fumée et la vapeur de la locomotive à vapeur (N2.4).
 * @param frame Image donnant les bouffées.
 * @param camera Caméra de la scène.
 * @param soft Texture de dégradé radial blanc, ou texture vide : rien n'est dessiné.
 * @param night Part de nuit de l'ambiance, de 0 à 1.
 * @param scratch Listes de travail réutilisées pour le classement des bouffées.
 * @param volume Volume vu par la passe de scène ; une bouffée hors de lui n'est pas envoyée.
 * @return Aucun (void).
 */
void drawSmoke(const RenderFrame &frame, const Camera3D &camera, const Texture2D &soft, float night,
               FrameScratch &scratch, const ViewVolume &volume) {
    if (frame.smoke.empty() || soft.id == 0) {
        return;
    }
    night = std::clamp(night, 0.0F, 1.0F);
    // Classement de la plus lointaine à la plus proche le long du regard : le mélange alpha
    // superpose correctement les bouffées qui se chevauchent.
    const Vector3 look = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    auto &order = scratch.smokeOrder;
    order.clear();
    for (std::size_t index = 0; index < frame.smoke.size(); ++index) {
        const auto &puff = frame.smoke[index];
        const float side = puff.radius * 2.2F;
        if (puff.opacity <= 0.005F ||
            !volume.mayContain({puff.x, puff.y, puff.z, side * kBillboardReach})) {
            continue;
        }
        const Vector3 at{puff.x, puff.y, puff.z};
        order.emplace_back(Vector3DotProduct(Vector3Subtract(at, camera.position), look), index);
    }
    std::ranges::sort(order, std::greater<>{}, &std::pair<float, std::size_t>::first);
    const auto mix = [night](float day, float dark) {
        return static_cast<unsigned char>(std::clamp(day + (dark - day) * night, 0.0F, 255.0F));
    };
    // Fumée gris perle le jour, gris ardoise la nuit ; vapeur blanche, à peine voilée la nuit.
    const Color smoke{mix(222.0F, 70.0F), mix(222.0F, 72.0F), mix(228.0F, 84.0F), 255};
    const Color steam{mix(252.0F, 176.0F), mix(252.0F, 182.0F), mix(252.0F, 196.0F), 255};
    // Poussière d'un déraillement : beige sable le jour, brun gris la nuit (N3.6).
    const Color dust{mix(214.0F, 78.0F), mix(190.0F, 70.0F), mix(150.0F, 62.0F), 255};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    const BillboardBrush brush(camera, soft);
    for (const auto &[depth, index] : order) {
        static_cast<void>(depth);
        const auto &puff = frame.smoke[index];
        const Color base = puff.dust ? dust : (puff.steam ? steam : smoke);
        const float alpha = std::clamp(puff.opacity, 0.0F, 1.0F) * 255.0F;
        const float side = puff.radius * 2.2F;
        // Un disque doux et un cœur plus clair, un peu plus haut : la bouffée paraît gonflée.
        brush.draw({puff.x, puff.y, puff.z}, side,
                   Color{base.r, base.g, base.b, static_cast<unsigned char>(alpha)});
        const auto lift = [](unsigned char channel) {
            return static_cast<unsigned char>(std::min(255, channel + 22));
        };
        brush.draw({puff.x, puff.y + puff.radius * 0.25F, puff.z}, side * 0.62F,
                   Color{lift(base.r), lift(base.g), lift(base.b),
                         static_cast<unsigned char>(alpha * 0.6F)});
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

/**
 * @brief Rassemble les lumières de nuit de l'image : feux du train d'après les boîtes des
 *        caisses, feux des voitures, puis lanternes des lampadaires et sources invisibles des
 *        guirlandes, feux tricolores et feux de passage à niveau (RenderFrame::lamps).
 * @param frame Image contenant le matériel roulant, les voitures et les lumières posées.
 * @param bodyBounds Boîtes englobantes locales des caisses, indexées par identifiant de modèle.
 * @param scratch Listes de travail réutilisées ; nightLights reçoit le résultat.
 * @return Lumières de l'image, valables jusqu'au prochain remplissage de scratch.
 */
std::span<const NightLight>
collectNightLights(const RenderFrame &frame,
                   const std::map<std::string, BoundingBox, std::less<>> &bodyBounds,
                   FrameScratch &scratch) {
    auto &bodies = scratch.bodies;
    bodies.clear();
    for (const auto &part : frame.rollingStock) {
        const auto bounds = bodyBounds.find(part.model);
        if (!isVehicleBody(part.model) || bounds == bodyBounds.end()) {
            continue;
        }
        const BoundingBox &box = bounds->second;
        VehicleBody body{{part.x, part.y, part.z},
                         part.yaw,
                         {box.min.x, box.max.x, box.min.y, box.max.y, box.min.z, box.max.z},
                         simulation::isLocomotiveModel(part.model)};
        body.convoy = part.convoy;
        body.derailed = part.derailed;
        body.tilt = {part.yaw, part.pitch, part.bank};
        if (part.model == simulation::kSteamLocomotiveModelId) {
            // Phare unique de la vapeur, sur la boîte à fumée (N2.2).
            const auto &lamp = simulation::kSteamHeadlamp;
            body.headlamp = core::Vec3{lamp[0], lamp[1], lamp[2]};
            // Lueur du foyer dans la cabine (N2.4).
            const auto &fire = simulation::kSteamFirebox;
            body.firebox = core::Vec3{fire[0], fire[1], fire[2]};
            body.fireLevel = fireboxFlicker(frame.animationSeconds);
        }
        bodies.push_back(body);
    }
    auto &lights = scratch.nightLights;
    lights.clear();
    appendTrainLights(bodies, lights);
    auto &cars = scratch.cars;
    cars.clear();
    for (const auto &car : frame.cars) {
        cars.push_back(
            {{car.x, car.y, car.z}, car.yaw, car.length, car.tall, car.braking, car.indicator});
    }
    appendCarLights(cars, lights);
    lights.insert(lights.end(), frame.lamps.begin(), frame.lamps.end());
    return lights;
}

/**
 * @brief Dessine l'écran de chargement : fond crème, rond de rails qui se pose pièce par pièce,
 *        train qui tourne en crachant de la vapeur, logo du jeu (ou, sans lui, nom du jeu qui
 *        ondule) et trois points qui sautillent ; légère prise de recul pendant le fondu.
 * @param animation État de l'animation.
 * @param font Police de l'interface.
 * @param fontReady Vrai si la police est chargée (sinon police par défaut de Raylib).
 * @param logo Texture du logo détouré ; identifiant nul : titre en texte.
 * @return Aucun (void).
 */
void drawLoadingScreen(const LoadingAnimation &animation, const Font &font, bool fontReady,
                       const Texture2D &logo) {
    namespace theme = ui::theme;
    const double alpha = animation.overlayAlpha();
    if (alpha <= 0.0) {
        return;
    }
    const auto width = static_cast<float>(GetScreenWidth());
    const auto height = static_cast<float>(GetScreenHeight());
    const double t = animation.elapsed();
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), toColor(theme::kBackground, alpha));
    const float scale =
        std::clamp(height / 600.0F, 0.6F, 2.0F) * (1.0F + 0.08F * static_cast<float>(1.0 - alpha));
    // Le logo, plus haut que le titre en texte, remonte un peu le rond.
    const Vector2 center{width * 0.5F, height * (logo.id != 0 ? 0.40F : 0.44F)};
    // Halo miel qui respire derrière le rond.
    const float glow = 230.0F * scale * (1.0F + 0.04F * static_cast<float>(std::sin(t * 2.0)));
    DrawCircleGradient(center, glow, toColor(theme::kHoneyLight, alpha * 0.9),
                       toColor(theme::kBackground, 0.0));
    const float radiusX = 150.0F * scale;
    const float radiusY = 64.0F * scale;
    DrawEllipseV({center.x, center.y + 6.0F * scale}, radiusX + 26.0F * scale,
                 radiusY + 14.0F * scale, toColor(theme::kShadow, alpha * 0.35));
    // Rond de rails : chaque pièce tombe à sa place avec un rebond quand le chargement avance.
    const double piece = 2.0 * std::numbers::pi / static_cast<double>(kLoadingSegments);
    for (std::size_t segment = 0; segment < kLoadingSegments; ++segment) {
        const double pop = animation.segmentPop(segment);
        if (pop <= 0.0) {
            continue;
        }
        const auto drop = static_cast<float>((1.0 - ui::easeOutBack(pop)) * -26.0) * scale;
        const double segmentAlpha = alpha * std::clamp(pop * 3.0, 0.0, 1.0);
        const double start = static_cast<double>(segment) * piece;
        constexpr int kSleepers = 3;
        for (int sleeper = 0; sleeper < kSleepers; ++sleeper) {
            const double angle = start + (static_cast<double>(sleeper) + 0.5) * piece / kSleepers;
            Vector2 inner =
                loadingRingPoint(center, radiusX - 15.0F * scale, radiusY - 7.0F * scale, angle);
            Vector2 outer =
                loadingRingPoint(center, radiusX + 15.0F * scale, radiusY + 7.0F * scale, angle);
            inner.y += drop;
            outer.y += drop;
            DrawLineEx(inner, outer, 6.0F * scale, toColor(theme::kWood, segmentAlpha));
        }
        constexpr int kSteps = 8;
        for (const float offset : {-8.0F, 8.0F}) {
            for (int step = 0; step < kSteps; ++step) {
                const double a0 = start + piece * step / kSteps;
                const double a1 = start + piece * (step + 1) / kSteps;
                Vector2 from = loadingRingPoint(center, radiusX + offset * scale,
                                                radiusY + offset * 0.43F * scale, a0);
                Vector2 to = loadingRingPoint(center, radiusX + offset * scale,
                                              radiusY + offset * 0.43F * scale, a1);
                from.y += drop;
                to.y += drop;
                DrawLineEx(from, to, 3.2F * scale, toColor(theme::kBrassDark, segmentAlpha));
                DrawCircleV(to, 1.6F * scale, toColor(theme::kBrassDark, segmentAlpha));
            }
        }
    }
    // Bouffées de vapeur : elles montent, gonflent et s'effacent.
    for (const auto &puff : animation.puffs()) {
        const double life = puff.age / kLoadingPuffLifetime;
        const Vector2 base = loadingRingPoint(center, radiusX, radiusY, puff.angle);
        const float facing = std::sin(puff.angle) > 0.0 ? -1.0F : 1.0F;
        const auto grow = static_cast<float>(ui::easeOutBack(std::min(1.0, life * 4.0)));
        const float radius = (5.0F + 11.0F * static_cast<float>(life)) * scale * grow;
        const Vector2 at{base.x + facing * 18.0F * scale -
                             static_cast<float>(life) * 22.0F * scale * facing,
                         base.y - (44.0F + 70.0F * static_cast<float>(life)) * scale};
        const double puffAlpha = alpha * 0.9 * std::pow(1.0 - life, 1.5);
        DrawCircleV({at.x + 1.5F * scale, at.y + 2.0F * scale}, radius,
                    toColor(theme::kShadow, puffAlpha * 0.5));
        DrawCircleV(at, radius, toColor(theme::kCreamLight, puffAlpha));
    }
    // Le petit train, un peu plus grand à l'avant du rond, tourné dans son sens de marche.
    {
        const double angle = animation.trainAngle();
        const Vector2 at = loadingRingPoint(center, radiusX, radiusY, angle);
        const float depth = static_cast<float>(std::sin(angle));
        const float facing = depth > 0.0F ? -1.0F : 1.0F;
        const float size = scale * (0.92F + 0.12F * depth);
        // Ombre en coordonnées flottantes : arrondie au pixel, elle sautillait sous le train.
        DrawEllipseV({at.x, at.y + 2.0F * scale}, 46.0F * size, 8.0F * size,
                     toColor(theme::kShadow, alpha * 0.8));
        // Le miroir inverse le sens des triangles : sans culling, le train reste visible.
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        rlPushMatrix();
        rlTranslatef(at.x, at.y, 0.0F);
        rlScalef(facing * size * 1.35F, size * 1.35F, 1.0F);
        drawLoadingLocomotive(t, alpha);
        rlPopMatrix();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
    // Logo, ou nom du jeu en secours ; trois points sautillent dessous.
    const float bottom =
        logo.id != 0
            ? drawLoadingLogo(logo, width, center.y + radiusY + 34.0F * scale, scale, t, alpha)
            : drawLoadingTitle(font, fontReady, center.x, center.y + radiusY + 58.0F * scale, scale,
                               t, alpha);
    for (int dot = 0; dot < 3; ++dot) {
        const double phase = std::fmod(t * 2.2 - dot * 0.22, 1.0);
        const float hop =
            phase < 0.5 ? static_cast<float>(std::sin(phase * 2.0 * std::numbers::pi)) : 0.0F;
        DrawCircleV({center.x + (static_cast<float>(dot) - 1.0F) * 16.0F * scale,
                     bottom + 18.0F * scale - hop * 9.0F * scale},
                    4.5F * scale, toColor(theme::kHoney, alpha));
    }
}

} // namespace tinytracks::rendering::drawing
