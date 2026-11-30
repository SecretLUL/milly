#version 330

// Weiche Teilchen (M5a, Schritt 5). Die Dichte in der Kugel faellt von der Mitte zum Rand weich auf 0
// (1 - (r/R)^2). Mit einem Kern k ist sie bis k*R voll und faellt erst danach auf 0 (Rauchwolke). Entlang des Sehstrahls wird sie aufsummiert (geschlossene Formel, ohne Schleife), und
// zwar nur bis zur naechsten Flaeche der Welt (aus der kopierten Tiefe): So enden Rauch und Feuer weich
// an Boden und Waenden, statt mit harter Kante hineinzustechen. Daraus folgt die Deckkraft.
// Alles haengt nur von den Teilchen und der Kamera ab (nicht von der Uhr): Abspielen bleibt pixelgleich.

in vec3 fragWelt;
in vec3 fragLokal;
flat in vec3 augeLokal;
flat in vec4 farbe;
flat in vec4 extra;
flat in float kern;
flat in vec3 normalenSpalte0;
flat in vec3 normalenSpalte1;
flat in vec3 normalenSpalte2;

uniform mat4 sichtProjektionInvers;
uniform vec3 augPosition;
uniform sampler2D tiefeKarte;   // Tiefe der Welt (ohne Kantenglaettung kopiert)
uniform vec2 bildGroesse;
uniform vec3 lichtRichtung;
uniform vec3 lichtFarbe;
uniform vec3 himmelFarbe;
uniform vec3 bodenFarbe;
uniform vec3 nebelFarbe;
uniform float nebelDichte;
uniform float waermebild;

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

// Strecke im Teilchen, gewichtet mit (4 rr - 4 q): Integral auf dem Strahl zwischen lo und hi, nur innerhalb
// der Kugel mit dem Quadrat des Radius rr (im Raum des Wuerfels). q = qMin + a (s - sMitte)^2.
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
    // Sehstrahl im Raum des Wuerfels: p(s) = E + s*D, s = 0 am Auge, s = 1 hier auf der Rueckseite.
    vec3 E = augeLokal;
    vec3 D = fragLokal - augeLokal;
    float a = dot(D, D);
    // Naechster Punkt des Strahls zur Mitte (so gerechnet, dass auch ferne, kleine Teilchen genau bleiben).
    float sMitte = -dot(E, D)/a;
    vec3 naechster = E + D*sMitte;
    float qMin = dot(naechster, naechster);
    if (qMin >= 0.25) discard; // der Strahl verfehlt die Kugel
    float h = sqrt((0.25 - qMin)/a);

    // Wie weit liegt die Welt auf diesem Strahl? (Tiefe zurueck in einen Ort der Welt rechnen.)
    vec2 uv = gl_FragCoord.xy/bildGroesse;
    float tiefe = texture(tiefeKarte, uv).r;
    vec4 szene = sichtProjektionInvers*vec4(uv*2.0 - 1.0, tiefe*2.0 - 1.0, 1.0);
    szene.xyz /= szene.w;
    float fragAbstand = length(fragWelt - augPosition);
    float sSzene = length(szene.xyz - augPosition)/fragAbstand;

    float lo = max(sMitte - h, 0.0);
    float hi = min(sMitte + h, sSzene);
    if (hi <= lo) discard;

    // Aufsummierte Dichte: Integral der Dichte entlang des Strahls (geschlossen), mal Meter pro s.
    // Ohne Kern: 1 - 4q. Mit Kern k: min(1, (1 - 4q)/(1 - k^2)) = ((1 - 4q) - max(k^2 - 4q, 0))/(1 - k^2).
    float summe = strecke(qMin, a, sMitte, 0.25, lo, hi);
    if (kern > 0.0) summe = (summe - strecke(qMin, a, sMitte, 0.25*kern*kern, lo, hi))/(1.0 - kern*kern);
    float meter = max(summe, 0.0)*fragAbstand;

    // Gewoelkt: Rauschen an zwei Stellen des Strahls in der Kugel (wandert mit dem Teilchen).
    vec3 versatz = extra.w*vec3(1.0, 0.77, 1.31);
    vec3 p1 = E + D*mix(lo, hi, 0.33);
    vec3 p2 = E + D*mix(lo, hi, 0.67);
    float n = 0.5*(wolkig(p1*3.1 + versatz) + wolkig(p2*3.1 + versatz));
    float faktor = mix(1.0, max(0.12 + 1.76*n, 0.0), extra.z);

    float deck = 1.0 - exp(-farbe.a*meter*faktor);
    if (deck < 0.002) discard;

    // Licht: Normale der Kugel dort, wo der Strahl hineingeht (bzw. am Auge, wenn es darin steckt).
    vec3 eintritt = E + D*lo;
    vec3 nLokal = length(eintritt) > 1.0e-4 ? eintritt : vec3(0.0, 1.0, 0.0);
    vec3 normale = normalize(mat3(normalenSpalte0, normalenSpalte1, normalenSpalte2)*nLokal);
    float nl = dot(normale, -lichtRichtung);
    vec3 umgebung = mix(bodenFarbe, himmelFarbe, normale.y*0.5 + 0.5);
    vec3 beleuchtet = farbe.rgb*(umgebung*1.25 + lichtFarbe*clamp(0.68 + 0.32*nl, 0.0, 1.0)*0.7);
    vec3 farbeJetzt = mix(beleuchtet, farbe.rgb, extra.x);

    // Dunst in der Ferne (wie bei der Welt), an der Mitte des Stuecks im Teilchen.
    float abstand = mix(lo, hi, 0.5)*fragAbstand;
    float nebel = 1.0 - exp(-abstand*nebelDichte);
    farbeJetzt = mix(farbeJetzt, nebelFarbe, nebel*(1.0 - 0.6*extra.x));

    if (waermebild > 0.5) farbeJetzt = vec3(dot(farbeJetzt, vec3(0.30, 0.59, 0.11))*1.3);
    else if (extra.x > 0.5) farbeJetzt *= (1.0 + 1.1*extra.y); // Feuer glueht im HDR-Bild fuer Bloom

    // Lineare HDR-Ausgabe, vormultipliziert: Feuer (extra.y = 1) hellt nur auf, Rauch (extra.y = 0) deckt ab.
    vec3 g = max(farbeJetzt, vec3(0.0));
    finalColor = vec4(g*deck, deck*(1.0 - extra.y));
}
