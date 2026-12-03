#version 300 es
/**
 * @file toy.vs
 * @brief Sommets des modèles en rendu « jouet » : position et normale dans le monde, matière
 *        des maillages palette (N1.2), dessin isolé ou instancié (N1.3).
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

// Instance (N1.3, uInstanced = 1) : dix vec4 emballés par packInstance (instance_data.hpp).
// Colonnes xyz de la MVP puis du modèle, dont la quatrième ligne vaut (0, 0, 0, 1) ; leurs
// composantes w portent la matrice des normales et la teinte.
layout(location = 6) in vec4 instance0;
layout(location = 7) in vec4 instance1;
layout(location = 8) in vec4 instance2;
layout(location = 9) in vec4 instance3;
layout(location = 10) in vec4 instance4;
layout(location = 11) in vec4 instance5;
layout(location = 12) in vec4 instance6;
layout(location = 13) in vec4 instance7;
layout(location = 14) in vec4 instance8;
layout(location = 15) in vec4 instance9;

// Matrices et teinte fournies automatiquement par DrawMesh (dessin isolé).
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform vec4 colDiffuse;
uniform float uInstanced;     // 1 : matrices et teinte lues dans les attributs d'instance

// Position et normale dans le repère du monde (X/Z au sol, Y vers le haut).
out vec3 vWorldPos;
out vec3 vNormal;
// Constantes sur chaque primitive : non interpolées, donc transmises exactement.
flat out vec4 vBaseColor;
flat out vec2 vMaterial;
flat out vec3 vEmissive;
flat out vec4 vTint;

void main()
{
    mat4 clip = mvp;
    mat4 model = matModel;
    // matNormal = transposée de l'inverse de matModel (calculée par Raylib).
    mat3 normalMatrix = mat3(matNormal);
    vec4 tint = colDiffuse;
    if (uInstanced > 0.5) {
        clip = mat4(vec4(instance0.xyz, 0.0), vec4(instance1.xyz, 0.0),
                    vec4(instance2.xyz, 0.0), vec4(instance3.xyz, 1.0));
        model = mat4(vec4(instance4.xyz, 0.0), vec4(instance5.xyz, 0.0),
                     vec4(instance6.xyz, 0.0), vec4(instance7.xyz, 1.0));
        normalMatrix = mat3(vec3(instance0.w, instance1.w, instance2.w),
                            vec3(instance3.w, instance8.x, instance8.y),
                            vec3(instance8.z, instance8.w, instance9.x));
        tint = vec4(instance4.w, instance5.w, instance6.w, instance7.w);
    }
    vec4 world = model * vec4(vertexPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = normalize(normalMatrix * vertexNormal);
    vBaseColor = vertexColor;
    vMaterial = vertexTexCoord2;
    vEmissive = vertexTangent.rgb;
    vTint = tint;
    gl_Position = clip * vec4(vertexPosition, 1.0);
}
