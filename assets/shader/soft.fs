#version 330


in vec3 fragWorld;
in vec3 fragLocal;
flat in vec3 augeLokal;
flat in vec4 color;
flat in vec4 extra;
flat in float kern;
flat in vec3 normalenSpalte0;
flat in vec3 normalenSpalte1;
flat in vec3 normalenSpalte2;

uniform mat4 invViewProjection;
uniform vec3 eyePosition;
uniform sampler2D depthMap;
uniform vec2 screenSize;
uniform vec3 lightDirection;
uniform vec3 lightColor;
uniform vec3 skyColor;
uniform vec3 groundColor;
uniform vec3 fogColor;
uniform float fogDensity;
uniform float thermal;

out vec4 finalColor;

float hash13(vec3 p)
{
    p = fract(p*0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y)*p.z);
}

float rauschen3(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f*f*(3.0 - 2.0*f);
    float a = mix(hash13(i), hash13(i + vec3(1, 0, 0)), u.x);
    float b = mix(hash13(i + vec3(0, 1, 0)), hash13(i + vec3(1, 1, 0)), u.x);
    float c = mix(hash13(i + vec3(0, 0, 1)), hash13(i + vec3(1, 0, 1)), u.x);
    float d = mix(hash13(i + vec3(0, 1, 1)), hash13(i + vec3(1, 1, 1)), u.x);
    return mix(mix(a, b, u.y), mix(c, d, u.y), u.z);
}

float strecke(float qMin, float a, float sMitte, float rr, float lo, float hi)
{
    if (qMin >= rr) return 0.0;
    float h = sqrt((rr - qMin)/a);
    float l = max(sMitte - h, lo);
    float u = min(sMitte + h, hi);
    if (u <= l) return 0.0;
    float ul = l - sMitte;
    float uu = u - sMitte;
    return 4.0*(rr - qMin)*(uu - ul) - (4.0*a/3.0)*(uu*uu*uu - ul*ul*ul);
}

float wolkig(vec3 p)
{
    return 0.62*rauschen3(p) + 0.38*rauschen3(p*2.13 + 17.3);
}

void main()
{
    vec3 E = augeLokal;
    vec3 D = fragLocal - augeLokal;
    float a = dot(D, D);
    float sMitte = -dot(E, D)/a;
    vec3 naechster = E + D*sMitte;
    float qMin = dot(naechster, naechster);
    if (qMin >= 0.25) discard; // der Strahl verfehlt die Kugel
    float h = sqrt((0.25 - qMin)/a);

    vec2 uv = gl_FragCoord.xy/screenSize;
    float depth = texture(depthMap, uv).r;
    vec4 szene = invViewProjection*vec4(uv*2.0 - 1.0, depth*2.0 - 1.0, 1.0);
    szene.xyz /= szene.w;
    float fragAbstand = length(fragWorld - eyePosition);
    float sSzene = length(szene.xyz - eyePosition)/fragAbstand;

    float lo = max(sMitte - h, 0.0);
    float hi = min(sMitte + h, sSzene);
    if (hi <= lo) discard;

    // Aufsummierte Dichte: Integral der Dichte entlang des Strahls (geschlossen), mal Meter pro s.
    float sum = strecke(qMin, a, sMitte, 0.25, lo, hi);
    if (kern > 0.0) sum = (sum - strecke(qMin, a, sMitte, 0.25*kern*kern, lo, hi))/(1.0 - kern*kern);
    float meter = max(sum, 0.0)*fragAbstand;

    vec3 versatz = extra.w*vec3(1.0, 0.77, 1.31);
    vec3 p1 = E + D*mix(lo, hi, 0.33);
    vec3 p2 = E + D*mix(lo, hi, 0.67);
    float n = 0.5*(wolkig(p1*3.1 + versatz) + wolkig(p2*3.1 + versatz));
    float faktor = mix(1.0, max(0.12 + 1.76*n, 0.0), extra.z);

    float deck = 1.0 - exp(-color.a*meter*faktor);
    if (deck < 0.002) discard;

    vec3 eintritt = E + D*lo;
    vec3 nLokal = length(eintritt) > 1.0e-4 ? eintritt : vec3(0.0, 1.0, 0.0);
    vec3 normale = normalize(mat3(normalenSpalte0, normalenSpalte1, normalenSpalte2)*nLokal);
    float nl = dot(normale, -lightDirection);
    vec3 umgebung = mix(groundColor, skyColor, normale.y*0.5 + 0.5);
    vec3 beleuchtet = color.rgb*(umgebung*1.25 + lightColor*clamp(0.68 + 0.32*nl, 0.0, 1.0)*0.7);
    vec3 farbeJetzt = mix(beleuchtet, color.rgb, extra.x);

    float dist = mix(lo, hi, 0.5)*fragAbstand;
    float fog = 1.0 - exp(-dist*fogDensity);
    farbeJetzt = mix(farbeJetzt, fogColor, fog*(1.0 - 0.6*extra.x));

    if (thermal > 0.5) farbeJetzt = vec3(dot(farbeJetzt, vec3(0.30, 0.59, 0.11))*1.3);
    else if (extra.x > 0.5) farbeJetzt *= (1.0 + 1.1*extra.y);

    vec3 g = max(farbeJetzt, vec3(0.0));
    finalColor = vec4(g*deck, deck*(1.0 - extra.y));
}
