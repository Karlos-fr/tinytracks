#version 300 es
/**
 * @file depth.vs
 * @brief Passe de profondeur vue du soleil : transforme seulement les positions.
 *
 * mvp vaut matModel × (vue × projection du soleil), fourni par DrawMesh de Raylib.
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/depth.vs :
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
