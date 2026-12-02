#version 300 es
/**
 * @file post.vs
 * @brief Sommets des passes plein écran : rectangle 2D dessiné par Raylib (DrawRectangle).
 *
 * Les fragment shaders lisent gl_FragCoord ; aucune coordonnée de texture n'est transmise.
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/post.vs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;

in vec3 vertexPosition;
uniform mat4 mvp;

void main()
{
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
