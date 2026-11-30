#version 330

// Prozeduraler Himmel mit Verlauf, Sonne und Wolken (M5b, Schritt 8).
// Rein deterministisch ohne Zeit: Abspielen bleibt 100% pixelgleich.

in vec2 uv;

uniform mat4 sichtProjektionInvers;
uniform vec3 lichtRichtung;
uniform vec3 horizontFarbe;  // entspricht nebelFarbe fuer nahtlosen Horizont
uniform vec3 zenitFarbe;
uniform vec3 sonneFarbe;
uniform vec3 wolkenFarbe;
uniform vec3 wolkenSchatten;
uniform float wolkenDeckung; // 0 = klar, 0.5 = locker, 0.8 = bedeckt
uniform float sonneStaerke;  // 0 = unsichtbar (bedeckt), 1 = volle Sonne

out vec4 finalColor;

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx)*0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y)*p3.z);
}

float rauschen(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f*f*(3.0 - 2.0*f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), u.x),
               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), u.x), u.y);
}

float fbm(vec2 p)
{
    float v = 0.0;
    float a = 0.52;
    for (int i = 0; i < 4; ++i)
    {
        v += a*rauschen(p);
        p = mat2(0.80, -0.60, 0.60, 0.80)*p*2.04 + vec2(7.3, 13.1);
        a *= 0.5;
    }
    return v;
}

void main()
{
    vec4 pNah = sichtProjektionInvers*vec4(uv*2.0 - 1.0, -1.0, 1.0);
    vec4 pFern = sichtProjektionInvers*vec4(uv*2.0 - 1.0, 1.0, 1.0);
    vec3 strahl = normalize(pFern.xyz/pFern.w - pNah.xyz/pNah.w);

    float h = clamp(strahl.y, 0.0, 1.0);
    vec3 farbe = mix(horizontFarbe, zenitFarbe, pow(h, 0.52));
    if (strahl.y < 0.0)
    {
        farbe = mix(horizontFarbe, horizontFarbe*0.55, clamp(-strahl.y*4.0, 0.0, 1.0));
    }

    // Sonne und Atmosphaeren-Leuchten am Horizont.
    vec3 zumLicht = normalize(-lichtRichtung);
    float sd = max(dot(strahl, zumLicht), 0.0);
    if (sonneStaerke > 0.01)
    {
        float horizontGlow = pow(1.0 - h, 4.0)*pow(sd, 3.0);
        farbe += sonneFarbe*sonneStaerke*(0.24*horizontGlow + 0.16*pow(sd, 12.0) + 0.55*pow(sd, 96.0));
        float scheibe = smoothstep(0.9991, 0.9997, sd);
        farbe += sonneFarbe*sonneStaerke*scheibe*2.6;
    }

    // Prozedurale Wolken ueber dem Horizont (ohne Zeit -> pixelgleich).
    if (strahl.y > 0.015 && wolkenDeckung > 0.01)
    {
        vec2 wuv = strahl.xz/(strahl.y + 0.14);
        float w1 = fbm(wuv*0.42 + vec2(2.7, 5.1));
        float w2 = fbm(wuv*0.95 + vec2(11.3, 3.9));
        float dichte = smoothstep(1.0 - wolkenDeckung, 1.0 - wolkenDeckung + 0.34, w1*0.75 + w2*0.25);
        float horizontFade = smoothstep(0.015, 0.24, strahl.y);
        float wolkenAnteil = dichte*horizontFade*0.88;
        float lichtRand = clamp(0.35 + 0.65*pow(sd, 4.0)*sonneStaerke + 0.25*(1.0 - w2), 0.0, 1.0);
        vec3 wFarbe = mix(wolkenSchatten, wolkenFarbe, lichtRand);
        farbe = mix(farbe, wFarbe, wolkenAnteil);
    }

    finalColor = vec4(max(farbe, vec3(0.0)), 1.0);
}
