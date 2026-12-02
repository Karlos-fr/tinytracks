#version 300 es
/**
 * @file tiltshift.fs
 * @brief Flou de maquette séparable (une direction par passe) dont le rayon dépend de la
 *        distance verticale à la bande nette, au centre de l'écran.
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/tiltshift.fs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;
precision mediump sampler2D;
precision highp sampler2DShadow;

uniform sampler2D uSource;     // image à flouter (filtrage bilinéaire)
uniform vec2 uDirection;       // (1,0) passe horizontale, (0,1) passe verticale
uniform vec2 uOutSize;         // taille en pixels de la cible de cette passe
uniform vec2 uSourceTexel;     // 1 / taille de la source
uniform float uFocusCenter;    // centre de la bande nette (0 = bas, 1 = haut de l'écran)
uniform float uFocusHalf;      // demi-hauteur de la bande nette (fraction d'écran)
uniform float uFocusFalloff;   // hauteur de la transition vers le flou maximal
uniform float uMaxRadius;      // rayon maximal du flou, en pixels de la source

out vec4 finalColor;

void main()
{
    vec2 uv = gl_FragCoord.xy / uOutSize;
    float amount = smoothstep(uFocusHalf, uFocusHalf + uFocusFalloff, abs(uv.y - uFocusCenter));
    float radius = amount * uMaxRadius;
    vec3 sum = vec3(0.0);
    float weightSum = 0.0;
    // 13 échantillons gaussiens répartis sur [-rayon, +rayon].
    for (int i = -6; i <= 6; ++i) {
        float t = float(i) / 6.0;
        float weight = exp(-2.5 * t * t);
        sum += texture(uSource, uv + uDirection * uSourceTexel * radius * t).rgb * weight;
        weightSum += weight;
    }
    finalColor = vec4(sum / weightSum, 1.0);
}
