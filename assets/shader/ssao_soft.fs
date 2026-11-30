#version 330

// Kantenbewusster 5x5-Weichzeichner fuer die Eckenschatten (M5b, Schritt 7).
in vec2 uv;

uniform sampler2D ssaoKarte;
uniform sampler2D tiefeKarte;
uniform vec2 texelGroesse; // 1 / Groesse der ssaoKarte

out float ergebnis;

float lineareTiefe(float d)
{
    // Nah = 0.08, Fern = 600.0 (wie im Zeichner)
    float z = d*2.0 - 1.0;
    return (2.0*0.08*600.0)/(600.0 + 0.08 - z*(600.0 - 0.08));
}

void main()
{
    float d0 = texture(tiefeKarte, uv).r;
    if (d0 >= 0.9999)
    {
        ergebnis = 1.0;
        return;
    }
    float z0 = lineareTiefe(d0);
    float summe = 0.0;
    float gewichtSumme = 0.0;

    for (int x = -2; x <= 2; ++x)
    {
        for (int y = -2; y <= 2; ++y)
        {
            vec2 k = uv + vec2(float(x), float(y))*texelGroesse;
            float ao = texture(ssaoKarte, k).r;
            float z = lineareTiefe(texture(tiefeKarte, k).r);
            float dz = abs(z - z0)/max(z0*0.08, 0.15);
            float w = exp(-0.18*float(x*x + y*y) - dz*dz*3.0);
            summe += ao*w;
            gewichtSumme += w;
        }
    }
    ergebnis = gewichtSumme > 0.0 ? summe/gewichtSumme : 1.0;
}
