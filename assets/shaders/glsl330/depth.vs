/**
 * @file depth.vs
 * @brief Passe de profondeur vue du soleil : transforme seulement les positions.
 *
 * mvp vaut matModel × (vue × projection du soleil), fourni par DrawMesh de Raylib.
 */
#version 330

in vec3 vertexPosition;
uniform mat4 mvp;

void main()
{
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
