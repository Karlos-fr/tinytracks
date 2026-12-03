#version 300 es
/**
 * @file toy.vs
 * @brief Sommets des modèles en rendu « jouet » : position et normale dans le monde, matière
 *        des maillages palette (N1.2).
 *
 * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis glsl330/toy.vs :
 * ne pas modifier à la main.
 */
precision highp float;
precision highp int;

// Attributs fournis par Raylib (noms par défaut de rlgl).
in vec3 vertexPosition;
in vec3 vertexNormal;
// Matière portée par les sommets d'un maillage palette (N1.2), ignorée sinon (uPaletteOn = 0).
in vec4 vertexColor;     // couleur de base de la primitive, octets normalisés
in vec2 vertexTexCoord2; // x = métal, y = rugosité de la primitive
in vec4 vertexTangent;   // rgb = émissif de la primitive

// Matrices fournies automatiquement par DrawMesh.
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;

// Position et normale dans le repère du monde (X/Z au sol, Y vers le haut).
out vec3 vWorldPos;
out vec3 vNormal;
// Constantes sur chaque primitive : non interpolées, donc transmises exactement.
flat out vec4 vBaseColor;
flat out vec2 vMaterial;
flat out vec3 vEmissive;

void main()
{
    vec4 world = matModel * vec4(vertexPosition, 1.0);
    vWorldPos = world.xyz;
    // matNormal = transposée de l'inverse de matModel (calculée par Raylib).
    vNormal = normalize(mat3(matNormal) * vertexNormal);
    vBaseColor = vertexColor;
    vMaterial = vertexTexCoord2;
    vEmissive = vertexTangent.rgb;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
