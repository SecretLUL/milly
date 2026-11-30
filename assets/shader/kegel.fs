#version 330

// Volumetrischer Taschenlampen-Lichtkegel im dunklen Nebel (additiv GL_ONE, GL_ONE).
// Weicher Laengs-Abfall, samtiger Fresnel-Rand, Depth-Soft-Fade gegen tiefeKarte und Kamera-Nah-Fade.

in vec3 fragWelt;
in vec3 fragNormale;
in float fragTiefeNorm;
flat in vec4 farbe;

uniform mat4 sichtProjektionInvers;
uniform vec3 augPosition;
uniform sampler2D tiefeKarte;
uniform vec2 bildGroesse;

out vec4 finalColor;

void main()
{
    vec3 zumAuge = augPosition - fragWelt;
    float fragAbstand = length(zumAuge);
    if (fragAbstand < 0.05) discard;
    vec3 V = zumAuge/fragAbstand;
    vec3 N = normalize(fragNormale);

    // Samtiger Fresnel-Rand: weiche volumetrische Kante statt harter Kegel-Geometrie.
    float rand = pow(abs(dot(N, V)), 1.8);

    // Sanftes Einblenden direkt an der Linse + weicher Laengs-Abfall bis zum Kegelende.
    float ein = smoothstep(0.0, 0.04, fragTiefeNorm);
    float aus = pow(max(1.0 - fragTiefeNorm, 0.0), 1.85);

    // Kamera-Nah-Fade: blendet sanft aus, wenn der Kegel direkt durch die Kamera schneidet.
    float nahFade = smoothstep(0.45, 2.2, fragAbstand);

    // Depth-Soft-Fade gegen die kopierte Welt-Tiefe (kein hartes Clipping an Waenden/Boden).
    vec2 uv = gl_FragCoord.xy/bildGroesse;
    float tiefe = texture(tiefeKarte, uv).r;
    vec4 szene = sichtProjektionInvers*vec4(uv*2.0 - 1.0, tiefe*2.0 - 1.0, 1.0);
    szene.xyz /= max(abs(szene.w), 1.0e-5);
    float szeneAbstand = length(szene.xyz - augPosition);
    float tiefenFade = smoothstep(0.0, 1.35, szeneAbstand - fragAbstand);

    float deck = farbe.a*ein*aus*rand*nahFade*tiefenFade;
    if (deck < 0.0015) discard;

    finalColor = vec4(farbe.rgb*deck, 0.0);
}
