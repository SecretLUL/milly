#version 330

// Weiche Teilchen (M5a, Schritt 5): Rauch, Feuer, Staub, Brandflecken.

layout(location = 0) in vec3 vertexPosition;
layout(location = 10) in mat4 instanceTransform;
layout(location = 14) in vec4 instanceColor;
layout(location = 15) in vec4 instanzExtra;
layout(location = 9) in vec4 instanzZusatz;  // x = Kern (bis dahin voll dicht)

uniform mat4 viewProjection;
uniform vec3 eyePosition;

out vec3 fragWorld;          // Ort auf der Rueckseite, in der Welt
out vec3 fragLocal;         // derselbe Ort im Wuerfel (-0,5 bis 0,5)
flat out vec3 augeLokal;    // das Auge im Raum des Wuerfels
flat out vec4 color;
flat out vec4 extra;
flat out float kern;
flat out vec3 normalenSpalte0;
flat out vec3 normalenSpalte1;
flat out vec3 normalenSpalte2;

void main()
{
    vec4 welt = instanceTransform*vec4(vertexPosition, 1.0);
    fragWorld = welt.xyz;
    fragLocal = vertexPosition;
    augeLokal = (inverse(instanceTransform)*vec4(eyePosition, 1.0)).xyz;
    color = instanceColor;
    extra = instanzExtra;
    kern = instanzZusatz.x;
    mat3 n = transpose(inverse(mat3(instanceTransform)));
    normalenSpalte0 = n[0];
    normalenSpalte1 = n[1];
    normalenSpalte2 = n[2];
    gl_Position = viewProjection*welt;
}
