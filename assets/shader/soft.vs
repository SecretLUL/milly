#version 330

// Weiche Teilchen (M5a, Schritt 5): Rauch, Feuer, Staub, Brandflecken.
// Jedes Teilchen ist ein Wuerfel, in dem eine Kugel liegt (mit der Lage wird daraus ein Ellipsoid).
// Gezeichnet werden die Rueckseiten des Wuerfels (auch wenn das Auge im Teilchen steckt); der
// Fragment-Shader rechnet aus, wie viel Rauch auf dem Sehstrahl in der Kugel liegt.

layout(location = 0) in vec3 vertexPosition;
layout(location = 10) in mat4 instanzLage;   // belegt die Plaetze 10 bis 13
layout(location = 14) in vec4 instanzFarbe;  // rgb = Farbe, a = Dichte pro Meter
layout(location = 15) in vec4 instanzExtra;  // x = Leuchten, y = nur aufhellen, z = Rauschen, w = Versatz des Rauschens
layout(location = 9) in vec4 instanzZusatz;  // x = Kern (bis dahin voll dicht)

uniform mat4 viewProjection;
uniform vec3 eyePosition;

out vec3 fragWorld;          // Ort auf der Rueckseite, in der Welt
out vec3 fragLocal;         // derselbe Ort im Wuerfel (-0,5 bis 0,5)
flat out vec3 augeLokal;    // das Auge im Raum des Wuerfels
flat out vec4 farbe;
flat out vec4 extra;
flat out float kern;
flat out vec3 normalenSpalte0;
flat out vec3 normalenSpalte1;
flat out vec3 normalenSpalte2;

void main()
{
    vec4 welt = instanzLage*vec4(vertexPosition, 1.0);
    fragWorld = welt.xyz;
    fragLocal = vertexPosition;
    augeLokal = (inverse(instanzLage)*vec4(eyePosition, 1.0)).xyz;
    farbe = instanzFarbe;
    extra = instanzExtra;
    kern = instanzZusatz.x;
    // Normalen aus dem Raum des Wuerfels in die Welt (auch fuer gestreckte Teilchen richtig).
    mat3 n = transpose(inverse(mat3(instanzLage)));
    normalenSpalte0 = n[0];
    normalenSpalte1 = n[1];
    normalenSpalte2 = n[2];
    gl_Position = viewProjection*welt;
}
