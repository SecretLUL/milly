#version 330

// Eckenschatten (SSAO, M5b Schritt 7) aus der Tiefenkarte der Welt.
// Deterministische 4x4-Rotation aus gl_FragCoord: Abspielen bleibt 100% pixelgleich.

in vec2 uv;

uniform sampler2D tiefeKarte;
uniform mat4 sichtProjektion;
uniform mat4 sichtProjektionInvers;
uniform vec3 augPosition;
uniform vec2 texelGroesse;  // 1 / Groesse der Tiefenkarte

out float ergebnis;

vec3 weltAusTiefe(vec2 k, float t)
{
    vec4 p = sichtProjektionInvers*vec4(k*2.0 - 1.0, t*2.0 - 1.0, 1.0);
    return p.xyz/p.w;
}

vec3 weltBei(vec2 k)
{
    return weltAusTiefe(k, texture(tiefeKarte, k).r);
}

void main()
{
    float tiefe = texture(tiefeKarte, uv).r;
    if (tiefe >= 0.9999)
    {
        ergebnis = 1.0;
        return;
    }

    vec3 p = weltAusTiefe(uv, tiefe);
    float distAuge = length(p - augPosition);
    if (distAuge > 105.0)
    {
        ergebnis = 1.0;
        return;
    }

    // Normale aus den naeheren Nachbarn rekonstruieren (keine Kanten-Artefakte).
    vec3 pR = weltBei(uv + vec2(texelGroesse.x, 0.0));
    vec3 pL = weltBei(uv - vec2(texelGroesse.x, 0.0));
    vec3 pU = weltBei(uv + vec2(0.0, texelGroesse.y));
    vec3 pD = weltBei(uv - vec2(0.0, texelGroesse.y));
    vec3 dx = (dot(pR - p, pR - p) < dot(pL - p, pL - p)) ? (pR - p) : (p - pL);
    vec3 dy = (dot(pU - p, pU - p) < dot(pD - p, pD - p)) ? (pU - p) : (p - pD);
    vec3 n = cross(dx, dy);
    float nLen = length(n);
    if (nLen < 1.0e-6)
    {
        ergebnis = 1.0;
        return;
    }
    n /= nLen;
    if (dot(n, augPosition - p) < 0.0) n = -n;

    // Tangenten-Basis um n, deterministisch rotiert nach 4x4-Raster.
    const float winkel[16] = float[16](
        0.00, 0.50, 0.125, 0.625,
        0.75, 0.25, 0.875, 0.375,
        0.1875, 0.6875, 0.0625, 0.5625,
        0.9375, 0.4375, 0.8125, 0.3125
    );
    int ix = int(mod(floor(gl_FragCoord.x), 4.0));
    int iy = int(mod(floor(gl_FragCoord.y), 4.0));
    float a = winkel[ix + 4*iy]*6.2831853;
    vec3 hilfe = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t0 = normalize(cross(hilfe, n));
    vec3 b0 = cross(n, t0);
    vec3 tangente = t0*cos(a) + b0*sin(a);
    vec3 bitangente = -t0*sin(a) + b0*cos(a);

    // 12 feste Punkte in der Halbkugel (Goldener Winkel, dichter am Zentrum).
    const vec3 proben[12] = vec3[12](
        vec3( 0.14,  0.00, 0.14),
        vec3(-0.14,  0.17, 0.18),
        vec3( 0.03, -0.26, 0.16),
        vec3( 0.24,  0.19, 0.22),
        vec3(-0.34, -0.05, 0.20),
        vec3( 0.17, -0.35, 0.28),
        vec3( 0.18,  0.42, 0.24),
        vec3(-0.46, -0.18, 0.32),
        vec3( 0.44, -0.32, 0.30),
        vec3(-0.16,  0.58, 0.36),
        vec3(-0.42, -0.52, 0.38),
        vec3( 0.66,  0.22, 0.42)
    );

    float radius = mix(0.58, 0.98, clamp(distAuge/40.0, 0.0, 1.0));
    float bias = 0.032 + 0.0022*distAuge;
    float verdeckt = 0.0;

    for (int i = 0; i < 12; ++i)
    {
        vec3 s = proben[i];
        vec3 probeWelt = p + (tangente*s.x + bitangente*s.y + n*s.z)*radius;
        vec4 clip = sichtProjektion*vec4(probeWelt, 1.0);
        if (clip.w <= 0.0) continue;
        vec2 suv = (clip.xy/clip.w)*0.5 + 0.5;
        if (suv.x <= 0.0 || suv.x >= 1.0 || suv.y <= 0.0 || suv.y >= 1.0) continue;

        float echteTiefe = texture(tiefeKarte, suv).r;
        if (echteTiefe >= 0.9999) continue;
        vec3 echtWelt = weltAusTiefe(suv, echteTiefe);

        float abstandProbe = length(probeWelt - augPosition);
        float abstandEcht = length(echtWelt - augPosition);
        float diff = abstandProbe - abstandEcht;
        if (diff > bias)
        {
            float reichweite = smoothstep(radius*1.5, radius*0.22, length(echtWelt - p));
            verdeckt += reichweite;
        }
    }

    float fernFade = 1.0 - smoothstep(55.0, 100.0, distAuge);
    float ao = 1.0 - clamp((verdeckt/12.0)*0.95, 0.0, 0.66)*fernFade;
    ergebnis = ao;
}
