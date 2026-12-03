#version 300 es
/**
 * @file toy.fs
 * @brief Éclairage stylisé « jouet en plastique » : hémisphère deux tons, soleil enveloppant,
 *        liseré, spéculaire Blinn-Phong piloté par la rugosité, ombre PCF et ombres de contact ;
 *        lumières locales de nuit (lanternes et phares, P8.B2) ; neige sur le dessus des objets et
 *        sol mouillé (P8.B4).
 *
 * Les couleurs des GLB (baseColorFactor) sont utilisées telles quelles, comme le rendu validé
 * lors de la recherche d'ambiance P5.A : le calcul se fait directement sur ces valeurs, sans
 * conversion sRGB/linéaire, pour conserver les teintes validées par le propriétaire. Pas de PBR
 * physique. L'opacité de colDiffuse (aperçus translucides) est conservée en sortie.
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/toy.fs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;
precision mediump sampler2D;
precision highp sampler2DShadow;

in vec3 vWorldPos;
in vec3 vNormal;
flat in vec4 vBaseColor;      // palette : baseColorFactor de la primitive
flat in vec2 vMaterial;       // palette : metallicFactor, roughnessFactor
flat in vec3 vEmissive;       // palette : emissiveFactor
flat in vec4 vTint;           // teinte : colDiffuse, ou teinte de l'instance (N1.3)

// --- Matériau : un appel par primitive du GLB, ou un appel par maillage palette (N1.2) ---
uniform vec4 colDiffuse;      // primitive : baseColorFactor × teinte ; palette : teinte (vTint)
uniform float uMetallic;      // metallicFactor, 0..1 (primitive)
uniform float uRoughness;     // roughnessFactor, 0..1 (primitive)
uniform vec3 uEmissive;       // emissiveFactor (phares), 0..1 (primitive)
uniform float uPaletteOn;     // 1 : matière lue sur les sommets (palette), 0 : uniformes

// --- Ambiance ---
uniform vec3 uSunDir;         // direction normalisée VERS le soleil
uniform vec3 uSunColor;       // couleur * intensité du soleil
uniform vec3 uSkyColor;       // ambiance venant du haut (chaude)
uniform vec3 uGroundColor;    // ambiance venant du bas (plus froide)
uniform float uWrap;          // enveloppement : 0 = Lambert, 1 = half-Lambert complet
uniform vec3 uRimColor;       // couleur * intensité du liseré
uniform float uSpecStrength;  // force globale du reflet spéculaire
uniform vec3 uViewDir;        // direction normalisée VERS la caméra (orthographique : constante)
uniform vec3 uShadowFill;     // lumière chaude ajoutée dans l'ombre (évite les ombres noires)
uniform float uEmissiveBoost; // multiplicateur de l'émissif
uniform float uShadowStrength; // force des ombres projetées, 0 (effacées) à 1 (pleines)
uniform float uSnowCover;     // neige tenue sur le dessus des objets, 0..1 (P8.B4)
uniform float uWetness;       // sol mouillé par la pluie, 0..1 (P8.B4)
uniform sampler2D uSnowTracks; // traces des roues dans la neige, r : 0 intact, 1 dégagé
uniform int uTracksOn;         // 0 : pas de carte des traces
uniform float uTrackHalf;      // demi-côté du plateau couvert par la carte, en unités

// --- Ombre du soleil ---
uniform int uShadowsOn;              // 0 : pas d'ombre projetée
uniform sampler2DShadow uShadowMap;  // profondeur vue du soleil, comparaison matérielle
uniform mat4 uLightVP;               // vue * projection orthographique du soleil
uniform vec2 uShadowTexel;           // 1 / taille de la carte d'ombre
uniform float uShadowRadius;         // rayon du filtrage PCF, en texels de la carte
uniform int uPcfSamples;             // nombre d'échantillons PCF utilisés, 1..12 (qualité)
uniform float uDepthBias;            // biais constant de profondeur (espace [0,1])
uniform float uNormalOffset;         // décalage le long de la normale, en unités du monde

// --- Ombres de contact analytiques (boîtes arrondies sous les véhicules) ---
uniform vec4 uContactBox[4];  // xy = centre XZ, zw = axe avant XZ normalisé
uniform vec2 uContactHalf[4]; // demi-longueur, demi-largeur
uniform float uContactBase[4]; // hauteur monde de la voie sous la caisse
uniform int uContactCount;
uniform float uContactStrength;
uniform float uContactReceive; // 1 pour le sol et les rails, 0 pour les véhicules

// --- Lumières locales (P8.B2) : lanternes ponctuelles et phares en projecteurs ---
uniform int uLightCount;        // nombre de lumières actives, 0..32
uniform vec4 uLightPos[32];     // xyz = position monde, w = portée en unités
uniform vec4 uLightColor[32];   // rgb = couleur * intensité
uniform vec4 uLightSpot[32];    // xyz = axe du faisceau, w = cos du demi-angle (< -1 : ponctuelle)

out vec4 finalColor;

// Disque de Poisson à 12 points (rayon unité) pour le PCF. Ordre choisi pour que les préfixes
// de 4 et 8 points restent répartis dans les quatre quadrants (niveaux de qualité réduits).
const vec2 kPoisson[12] = vec2[12](
    vec2(-0.326, -0.406), vec2(0.519, 0.767), vec2(-0.696, 0.457), vec2(0.473, -0.480),
    vec2(-0.840, -0.074), vec2(0.896, 0.412), vec2(-0.203, 0.621), vec2(0.185, -0.893),
    vec2(0.962, -0.195), vec2(-0.792, -0.598), vec2(0.507, 0.064), vec2(-0.322, -0.933));

// Bruit de gradient entrelacé : fait tourner le disque d'un pixel à l'autre (évite les bandes).
float interleavedNoise(vec2 pixel)
{
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

// Visibilité du soleil (1 = éclairé) par PCF à uPcfSamples échantillons comparés et filtrés.
float sunVisibility(vec3 worldPos, vec3 normal, float ndl)
{
    // Décalage normal plus fort sur les faces rasantes : supprime l'acné sans décoller l'ombre.
    vec3 offsetPos = worldPos + normal * uNormalOffset * (1.5 - ndl);
    vec4 lightClip = uLightVP * vec4(offsetPos, 1.0);
    vec3 coords = lightClip.xyz / lightClip.w * 0.5 + 0.5;
    if (coords.x <= 0.0 || coords.x >= 1.0 || coords.y <= 0.0 || coords.y >= 1.0 || coords.z >= 1.0) {
        return 1.0;
    }
    float angle = 6.2831853 * interleavedNoise(gl_FragCoord.xy);
    float c = cos(angle);
    float s = sin(angle);
    mat2 rotation = mat2(c, s, -s, c);
    float reference = coords.z - uDepthBias;
    int count = clamp(uPcfSamples, 1, 12);
    float sum = 0.0;
    for (int i = 0; i < 12; ++i) {
        if (i >= count) {
            break;
        }
        vec2 offset = rotation * kPoisson[i] * uShadowRadius * uShadowTexel;
        sum += texture(uShadowMap, vec3(coords.xy + offset, reference));
    }
    return sum / float(count);
}

// Distance signée à un rectangle arrondi centré (demi-tailles halfSize, rayon de coin radius).
float roundedBoxDistance(vec2 p, vec2 halfSize, float radius)
{
    vec2 q = abs(p) - halfSize + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

// Occlusion de contact (0 = aucune, 1 = maximale) sous les caisses des véhicules.
float contactOcclusion(vec3 worldPos)
{
    float occlusion = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= uContactCount) {
            break;
        }
        vec2 rel = worldPos.xz - uContactBox[i].xy;
        vec2 forward = uContactBox[i].zw;
        vec2 local = vec2(dot(rel, vec2(-forward.y, forward.x)), dot(rel, forward));
        float d = roundedBoxDistance(local, vec2(uContactHalf[i].y, uContactHalf[i].x), 0.25);
        // Ne concerne que ce qui est près de la voie qui porte la caisse (traverses, rails,
        // plateau au sol) : rien au-dessous d'un train posé en hauteur.
        float height = worldPos.y - uContactBase[i];
        float heightFade = (1.0 - smoothstep(0.02, 0.30, height)) * step(-0.05, height);
        // Tache floue : pleine sous la caisse, s'estompe sur ~0,35 unité autour.
        occlusion = max(occlusion, (1.0 - smoothstep(-0.25, 0.35, d)) * heightFade);
    }
    return occlusion * uContactReceive;
}

// Somme des lumières locales : décroissance douce jusqu'à la portée, léger enveloppement, cône
// adouci pour les phares.
vec3 localLights(vec3 p, vec3 n)
{
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 32; ++i) {
        if (i >= uLightCount) {
            break;
        }
        vec3 toLight = uLightPos[i].xyz - p;
        float range = uLightPos[i].w;
        // Hors de portée : écartée avant la racine carrée (N1.7) ; la contribution serait nulle.
        if (dot(toLight, toLight) >= range * range) {
            continue;
        }
        float d = length(toLight);
        if (d >= range) {
            continue;
        }
        vec3 dir = toLight / max(d, 1e-4);
        float falloff = 1.0 - (d * d) / (range * range);
        falloff *= falloff;
        float facing = clamp((dot(n, dir) + 0.3) / 1.3, 0.0, 1.0);
        float cone = 1.0;
        if (uLightSpot[i].w > -1.5) {
            cone = smoothstep(uLightSpot[i].w, uLightSpot[i].w + 0.12, dot(-dir, uLightSpot[i].xyz));
        }
        sum += uLightColor[i].rgb * falloff * facing * cone;
    }
    return sum;
}

// Bruit de valeur lissé (pseudo-aléatoire stable dans le monde) : donne des plaques de neige.
float valueNoise(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = fract(sin(dot(cell, vec2(127.1, 311.7))) * 43758.5453);
    float b = fract(sin(dot(cell + vec2(1.0, 0.0), vec2(127.1, 311.7))) * 43758.5453);
    float c = fract(sin(dot(cell + vec2(0.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
    float d = fract(sin(dot(cell + vec2(1.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Teinte d'une couleur de palette, identique au produit entier tronqué de DrawModelEx
// (base × teinte / 255 sur 8 bits) que reçoit colDiffuse dans le dessin par primitive.
vec4 paletteTint(vec4 base, vec4 tint)
{
    vec4 b = floor(base * 255.0 + 0.5);
    vec4 t = floor(tint * 255.0 + 0.5);
    return floor((b * t + 0.5) / 255.0) / 255.0;
}

// Épaule douce au-dessus de 0,8 : les reflets ne saturent pas brutalement.
vec3 softClip(vec3 c)
{
    vec3 over = max(c - 0.8, 0.0);
    return min(c, 0.8) + 0.2 * (1.0 - exp(-over / 0.2));
}

void main()
{
    vec3 n = normalize(vNormal);
    vec3 l = normalize(uSunDir);
    vec3 v = normalize(uViewDir);
    bool palette = uPaletteOn > 0.5;
    vec4 surface = palette ? paletteTint(vBaseColor, vTint) : colDiffuse;
    float metallic = palette ? vMaterial.x : uMetallic;
    float roughness = palette ? vMaterial.y : uRoughness;
    vec3 emissive = palette ? vEmissive : uEmissive;
    vec3 albedo = surface.rgb;
    float metal = clamp(metallic, 0.0, 1.0);
    // Métal mat : la rugosité effective des métaux est relevée (rails, roues).
    float rough = mix(clamp(roughness, 0.05, 1.0), max(roughness, 0.62), metal);

    // Neige (P8.B4) : elle tient sur les faces tournées vers le haut, d'abord par plaques puis
    // partout ; elle couvre la couleur, le métal et le vernis.
    float upFacing = smoothstep(0.45, 0.85, n.y);
    // Plaques ancrées au monde pour le sol et les objets posés ; un véhicule qui roule les ferait
    // défiler sur son toit : il reçoit une couche uniforme qui épaissit avec la neige tenue.
    float ground = step(0.5, uContactReceive);
    float patches = valueNoise(vWorldPos.xz * 1.7) * 0.6 + valueNoise(vWorldPos.xz * 5.3) * 0.4;
    float groundSnow = smoothstep(patches - 0.15, patches + 0.05, uSnowCover * 1.25 - 0.1);
    float bodySnow = smoothstep(0.15, 0.85, uSnowCover);
    float snowMask = upFacing * mix(bodySnow, groundSnow, ground);
    // Traces des roues : seulement au ras du sol (chaussée, herbe), jamais sur un véhicule.
    float tracks = 0.0;
    if (uTracksOn != 0 && ground > 0.5 && vWorldPos.y < 0.25) {
        tracks = texture(uSnowTracks, (vWorldPos.xz + uTrackHalf) / (2.0 * uTrackHalf)).r;
    }
    snowMask *= 1.0 - 0.85 * tracks;
    albedo = mix(albedo, vec3(0.93, 0.95, 0.98), snowMask);
    metal *= 1.0 - snowMask;
    rough = mix(rough, 0.85, snowMask);
    // Sol mouillé : dessus plus sombres et plus brillants, sauf là où la neige a tenu.
    // Le fond des traces est de la neige tassée et fondue : il brille comme un sol mouillé.
    float wet = max(uWetness, 0.7 * tracks * uSnowCover) * upFacing * (1.0 - snowMask);
    albedo *= 1.0 - 0.28 * wet;
    rough = mix(rough, rough * 0.35, wet);

    float ndl = dot(n, l);
    float ndv = max(dot(n, v), 0.0);

    // Soleil enveloppant (wrap lighting), au carré pour un dégradé doux vers le terminateur.
    float wrapped = clamp((ndl + uWrap) / (1.0 + uWrap), 0.0, 1.0);
    wrapped *= wrapped;

    // Ombre projetée : ignorée sur les faces tournées vers l'arrière (déjà sombres par le wrap),
    // ce qui évite l'acné au terminateur.
    float visibility = 1.0;
    if (uShadowsOn != 0) {
        float facing = smoothstep(-0.05, 0.25, ndl);
        visibility = mix(1.0, sunVisibility(vWorldPos, n, max(ndl, 0.0)), facing * uShadowStrength);
    }
    float contact = contactOcclusion(vWorldPos);
    float ambientOcclusion = 1.0 - uContactStrength * contact;
    visibility *= 1.0 - 0.6 * uContactStrength * contact;

    // Ambiance hémisphérique à deux tons.
    vec3 hemi = mix(uGroundColor, uSkyColor, n.y * 0.5 + 0.5);

    vec3 sun = uSunColor * wrapped;
    vec3 light = hemi * ambientOcclusion + sun * visibility + uShadowFill * wrapped * (1.0 - visibility);
    light += localLights(vWorldPos, n) * ambientOcclusion;
    vec3 diffuse = albedo * (1.0 - 0.45 * metal) * light;

    // Spéculaire Blinn-Phong : net pour le plastique, large et teinté pour le métal mat.
    vec3 h = normalize(l + v);
    float ndh = max(dot(n, h), 0.0);
    float shininess = exp2(10.0 * (1.0 - rough) + 1.0);
    float specular = pow(ndh, shininess) * smoothstep(0.0, 0.15, ndl);
    vec3 plasticTint = mix(vec3(1.0), albedo, 0.15);
    vec3 metalTint = mix(vec3(1.0), albedo, 0.6) * 0.55;
    vec3 specColor = mix(plasticTint, metalTint, metal) * uSunColor;
    vec3 spec = specColor * specular * uSpecStrength * (1.0 - rough * 0.7) * visibility;
    // Le sol mouillé reflète un peu le ciel voilé même sans soleil direct.
    spec += uSkyColor * wet * 0.12 * pow(ndh, 8.0);

    // Reflet du ciel sur le plastique vernis (Fresnel approché) et liseré lumineux.
    float fresnel = pow(1.0 - ndv, 4.0);
    vec3 sheen = uSkyColor * fresnel * (1.0 - rough) * (1.0 - metal) * 0.35;
    float rimMask = smoothstep(0.45, 1.0, 1.0 - ndv) * (0.35 + 0.65 * clamp(n.y * 0.5 + 0.5, 0.0, 1.0));
    vec3 rim = uRimColor * rimMask * mix(0.6, 1.0, visibility);

    vec3 color = diffuse + spec + sheen * ambientOcclusion + rim * ambientOcclusion;
    color += emissive * uEmissiveBoost;
    finalColor = vec4(softClip(color), surface.a);
}
