/**
 * @file depth.fs
 * @brief Passe de profondeur : seul le tampon de profondeur est utile, la couleur est ignorée.
 *
 * WebGL2 exige toutefois un fragment shader valide, même sans tampon de couleur attaché.
 */
#version 330

out vec4 finalColor;

void main()
{
    finalColor = vec4(1.0);
}
