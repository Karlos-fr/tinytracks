/**
 * @file post.vs
 * @brief Sommets des passes plein écran : rectangle 2D dessiné par Raylib (DrawRectangle).
 *
 * Les fragment shaders lisent gl_FragCoord ; aucune coordonnée de texture n'est transmise.
 */
#version 330

in vec3 vertexPosition;
uniform mat4 mvp;

void main()
{
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
