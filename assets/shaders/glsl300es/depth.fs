#version 300 es
/**
 * @file depth.fs
 * @brief Passe de profondeur : seul le tampon de profondeur est utile, la couleur est ignorée.
 *
 * WebGL2 exige toutefois un fragment shader valide, même sans tampon de couleur attaché.
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/depth.fs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;
precision mediump sampler2D;
precision highp sampler2DShadow;

out vec4 finalColor;

void main()
{
    finalColor = vec4(1.0);
}
