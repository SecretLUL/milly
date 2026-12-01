#version 330

// Zeichnet viele gleiche Quader in einem Rutsch (Instancing).
// Jeder Quader bringt seine eigene Lage und Farbe mit.

layout(location = 0) in vec3 vertexPosition;
layout(location = 2) in vec3 vertexNormal;
layout(location = 10) in mat4 instanzLage;   // belegt die Plaetze 10 bis 13
layout(location = 14) in vec4 instanzFarbe;  // rgb = Farbe, a = Art (0 leuchtend, 1 normal, 2 Map mit Raster, 3 warm, 4-8 Tarnmuster)

uniform mat4 viewProjection;
uniform mat4 weaponInvMatrix;    // bringt Weltpunkte zurueck in den gemeinsamen Waffenraum (M5b)
uniform float weaponCamoEnabled; // 1 = Tarnmuster laufen nahtlos ueber alle Teil-Kanten der Waffe

out vec3 fragPos;
out vec3 fragNormal;
out vec3 fragColor;
out float fragKind;
out vec3 fragLocal;          // Ort in Metern (Tarnmuster haften so nahtlos an der Waffe)
out vec3 fragLocalNormal;   // Seite

void main()
{
    vec4 welt = instanzLage*vec4(vertexPosition, 1.0);
    fragPos = welt.xyz;
    fragColor = instanzFarbe.rgb;
    fragKind = instanzFarbe.a;

    // Normale richtig drehen, auch wenn der Quader in die Laenge gezogen ist.
    vec3 s0 = instanzLage[0].xyz;
    vec3 s1 = instanzLage[1].xyz;
    vec3 s2 = instanzLage[2].xyz;
    mat3 normalenMatrix = mat3(s0/dot(s0, s0), s1/dot(s1, s1), s2/dot(s2, s2));
    fragNormal = normalize(normalenMatrix*vertexNormal);

    // Tarnmuster (M4b/M5b), Waffen-Oberflaechen (18..20) und erweiterte Skins (21..51): im gemeinsamen Raum der Waffe,
    // sodass Muster, Metallschliff, Polymer-Koernung und animierte/reaktive Skins nahtlos und massstabsgetreu haften.
    if (weaponCamoEnabled > 0.5 && ((instanzFarbe.a > 3.5 && instanzFarbe.a < 8.5) || instanzFarbe.a > 17.5))
    {
        fragLocal = (weaponInvMatrix*welt).xyz;
        fragLocalNormal = normalize(mat3(weaponInvMatrix)*fragNormal);
    }
    else
    {
        vec3 groesse = vec3(length(s0), length(s1), length(s2));
        fragLocal = vertexPosition*groesse + fract(groesse*vec3(97.13, 57.31, 31.79))*vec3(3.1, 2.3, 1.7);
        fragLocalNormal = vertexNormal;
    }

    gl_Position = viewProjection*welt;
}
