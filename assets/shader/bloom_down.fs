#version 330

// Leuchten (Bloom) - Herunterrechnen mit 13-Tap-Filter (M5b, Schritt 7).
// Im ersten Durchgang (firstPass > 0.5) werden nur sehr helle Stellen (> schwelle) uebernommen.

in vec2 uv;

uniform sampler2D sourceTex;
uniform vec2 texelSize; // 1 / Groesse der Quelle
uniform float firstPass;   // 1 = mit Helligkeitsschwelle, 0 = normal verkleinern

out vec4 finalColor;

vec3 schwelleAnwenden(vec3 c)
{
    float hell = max(c.r, max(c.g, c.b));
    const float schwelle = 1.08;
    const float knie = 0.35;
    float weich = clamp(hell - schwelle + knie, 0.0, 2.0*knie);
    weich = (weich*weich)/(4.0*knie + 1.0e-5);
    float anteil = max(weich, hell - schwelle)/max(hell, 1.0e-5);
    // Harte Spitzen begrenzen, damit einzelne Pixel nicht unruhig aufblitzen.
    vec3 ergebnis = c*anteil;
    float maxWert = max(ergebnis.r, max(ergebnis.g, ergebnis.b));
    if (maxWert > 6.0) ergebnis *= 6.0/maxWert;
    return ergebnis;
}

vec3 lies(vec2 versatz)
{
    vec3 c = max(texture(sourceTex, uv + versatz*texelSize).rgb, vec3(0.0));
    return firstPass > 0.5 ? schwelleAnwenden(c) : c;
}

void main()
{
    vec3 a = lies(vec2(-2.0,  2.0));
    vec3 b = lies(vec2( 0.0,  2.0));
    vec3 c = lies(vec2( 2.0,  2.0));
    vec3 d = lies(vec2(-2.0,  0.0));
    vec3 e = lies(vec2( 0.0,  0.0));
    vec3 f = lies(vec2( 2.0,  0.0));
    vec3 g = lies(vec2(-2.0, -2.0));
    vec3 h = lies(vec2( 0.0, -2.0));
    vec3 i = lies(vec2( 2.0, -2.0));

    vec3 j = lies(vec2(-1.0,  1.0));
    vec3 k = lies(vec2( 1.0,  1.0));
    vec3 l = lies(vec2(-1.0, -1.0));
    vec3 m = lies(vec2( 1.0, -1.0));

    vec3 summe = e*0.125;
    summe += (a + c + g + i)*0.03125;
    summe += (b + d + f + h)*0.0625;
    summe += (j + k + l + m)*0.125;
    finalColor = vec4(summe, 1.0);
}
