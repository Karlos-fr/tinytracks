#version 300 es
/**
 * @file depth.vs
 * @brief Passe de profondeur vue du soleil : transforme seulement les positions, dessin isolé
 *        ou instancié (N1.3).
 *
 * mvp vaut matModel × (vue × projection du soleil), fourni par DrawMesh de Raylib ; en dessin
 * instancié, les colonnes xyz de la même matrice arrivent par instance (voir toy.vs).
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/depth.vs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;

in vec3 vertexPosition;
layout(location = 6) in vec4 instance0;
layout(location = 7) in vec4 instance1;
layout(location = 8) in vec4 instance2;
layout(location = 9) in vec4 instance3;
uniform mat4 mvp;
uniform float uInstanced;     // 1 : MVP lue dans les attributs d'instance

void main()
{
    mat4 clip = mvp;
    if (uInstanced > 0.5) {
        clip = mat4(vec4(instance0.xyz, 0.0), vec4(instance1.xyz, 0.0),
                    vec4(instance2.xyz, 0.0), vec4(instance3.xyz, 1.0));
    }
    gl_Position = clip * vec4(vertexPosition, 1.0);
}
