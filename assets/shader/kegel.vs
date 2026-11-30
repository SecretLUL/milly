#version 330

// Volumetrische Taschenlampen-Lichtkegel im Stromausfall (1 instanzierter Draw-Call).
// Einheitskegel entlang +Z: Spitze bei z = 0 (kleiner Linsen-Radius), Basis bei z = 1 (Radius 1).

layout(location = 0) in vec3 vertexPosition;
layout(location = 2) in vec3 vertexNormal;
layout(location = 10) in mat4 instanzLage;   // belegt Plaetze 10..13
layout(location = 14) in vec4 instanzFarbe;  // rgb = lineare Lichtfarbe, a = Deckkraft/Staerke

uniform mat4 sichtProjektion;

out vec3 fragWelt;
out vec3 fragNormale;
out float fragTiefeNorm; // 0 an der Linse, 1 am Ende des Kegels
flat out vec4 farbe;

void main()
{
    vec4 welt = instanzLage*vec4(vertexPosition, 1.0);
    fragWelt = welt.xyz;

    vec3 s0 = instanzLage[0].xyz;
    vec3 s1 = instanzLage[1].xyz;
    vec3 s2 = instanzLage[2].xyz;
    mat3 normalenMatrix = mat3(s0/max(dot(s0, s0), 1.0e-6),
                               s1/max(dot(s1, s1), 1.0e-6),
                               s2/max(dot(s2, s2), 1.0e-6));
    fragNormale = normalize(normalenMatrix*vertexNormal);
    fragTiefeNorm = clamp(vertexPosition.z, 0.0, 1.0);
    farbe = instanzFarbe;

    gl_Position = sichtProjektion*welt;
}
