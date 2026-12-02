#version 300 es
/**
 * @file grade.fs
 * @brief Composition finale : mélange net/flou du tilt-shift, étalonnage chaud (teinte miel,
 *        contraste et saturation doux), vignettage discret et tramage anti-bandes.
 *
 * Dessinée dans le tampon de l'écran avant l'interface 2D, qui reste ainsi nette.
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/grade.fs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;
precision mediump sampler2D;
precision highp sampler2DShadow;

uniform sampler2D uSharp;      // image nette (résolution pleine, MSAA résolu)
uniform sampler2D uBlurred;    // image floutée (résolution réduite, rayon variable)
uniform vec2 uOutSize;         // taille de la cible en pixels
uniform float uFocusCenter;
uniform float uFocusHalf;
uniform float uFocusFalloff;
uniform float uTiltOn;         // force du flou de maquette, 0 (aucun) à 1
uniform vec3 uTint;            // multiplicateur de teinte (miel)
uniform vec3 uLift;            // relèvement chaud des noirs
uniform float uContrast;       // 0 = neutre, 1 = courbe en S complète
uniform float uSaturation;     // 1 = neutre
uniform float uVignette;       // force du vignettage, 0..1
uniform vec3 uVignetteColor;   // teinte vers laquelle tirent les bords (brun chaud)
uniform float uGradeOn;        // 0 : pas d'étalonnage ni vignettage

out vec4 finalColor;

void main()
{
    vec2 uv = gl_FragCoord.xy / uOutSize;
    vec3 color = texture(uSharp, uv).rgb;
    float amount = smoothstep(uFocusHalf, uFocusHalf + uFocusFalloff, abs(uv.y - uFocusCenter));
    // Le flou à rayon variable prend le relais dès le début de la transition.
    color = mix(color, texture(uBlurred, uv).rgb, clamp(amount * 4.0, 0.0, 1.0) * uTiltOn);

    if (uGradeOn > 0.5) {
        color *= uTint;
        color = uLift + color * (1.0 - uLift);
        float luma = dot(color, vec3(0.299, 0.587, 0.114));
        color = mix(vec3(luma), color, uSaturation);
        vec3 clamped = clamp(color, 0.0, 1.0);
        color = mix(color, clamped * clamped * (3.0 - 2.0 * clamped), uContrast);
        float aspect = uOutSize.x / uOutSize.y;
        vec2 centered = (uv - 0.5) * vec2(aspect, 1.0);
        float edge = length(centered) / length(vec2(aspect, 1.0) * 0.5);
        float vignette = smoothstep(0.55, 1.05, edge) * uVignette;
        color = mix(color, color * uVignetteColor, vignette);
    }
    // Tramage d'un demi-niveau sur 8 bits : supprime les bandes des dégradés doux.
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    color += (noise - 0.5) / 255.0;
    finalColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
