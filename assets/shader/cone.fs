#version 330

// Volumetrischer Taschenlampen-Lichtkegel im dunklen Nebel (additiv GL_ONE, GL_ONE).
// Weicher Laengs-Abfall, samtiger Fresnel-Rand, Depth-Soft-Fade gegen depthMap und Kamera-Nah-Fade.

in vec3 fragWorld;
in vec3 fragNormal;
in float fragDepthNorm;
flat in vec4 farbe;

uniform mat4 invViewProjection;
uniform vec3 eyePosition;
uniform sampler2D depthMap;
uniform vec2 screenSize;

out vec4 finalColor;

void main()
{
    vec3 zumAuge = eyePosition - fragWorld;
    float fragAbstand = length(zumAuge);
    if (fragAbstand < 0.05) discard;
    vec3 V = zumAuge/fragAbstand;
    vec3 N = normalize(fragNormal);

    // Samtiger Fresnel-Rand: weiche volumetrische Kante statt harter Kegel-Geometrie.
    float rand = pow(abs(dot(N, V)), 1.8);

    // Sanftes Einblenden direkt an der Linse + weicher Laengs-Abfall bis zum Kegelende.
    float ein = smoothstep(0.0, 0.04, fragDepthNorm);
    float aus = pow(max(1.0 - fragDepthNorm, 0.0), 1.85);

    // Kamera-Nah-Fade: blendet sanft aus, wenn der Kegel direkt durch die Kamera schneidet.
    float nahFade = smoothstep(0.45, 2.2, fragAbstand);

    // Depth-Soft-Fade gegen die kopierte Welt-Tiefe (kein hartes Clipping an Waenden/Boden).
    vec2 uv = gl_FragCoord.xy/screenSize;
    float tiefe = texture(depthMap, uv).r;
    vec4 szene = invViewProjection*vec4(uv*2.0 - 1.0, tiefe*2.0 - 1.0, 1.0);
    szene.xyz /= max(abs(szene.w), 1.0e-5);
    float szeneAbstand = length(szene.xyz - eyePosition);
    float tiefenFade = smoothstep(0.0, 1.35, szeneAbstand - fragAbstand);

    float deck = farbe.a*ein*aus*rand*nahFade*tiefenFade;
    if (deck < 0.0015) discard;

    finalColor = vec4(farbe.rgb*deck, 0.0);
}
