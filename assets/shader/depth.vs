#version 330

// Zeichnet die Quader aus Sicht der Sonne. Gebraucht wird nur die Tiefe
// (und die Art, damit ausgeblendete Koerper auch im Schatten verschwinden, M5a).

layout(location = 0) in vec3 vertexPosition;
layout(location = 10) in mat4 instanzLage;
layout(location = 14) in vec4 instanzFarbe;  // a = Art (10 bis 10.9: zum Teil ausgeblendet)

uniform mat4 lightViewProjection;

out float fragKind;

void main()
{
    fragKind = instanzFarbe.a;
    gl_Position = lightViewProjection*instanzLage*vec4(vertexPosition, 1.0);
}
