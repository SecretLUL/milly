#version 330

// Nachbearbeitung (M5b, Schritt 7): fuegt dezentes Leuchten (Bloom) hinzu,
// stimmt die Farben ab (filmisches Tone Mapping) und rechnet in sRGB um.

in vec2 uv;

uniform sampler2D hdrBild;
uniform sampler2D bloomBild;
uniform float bloomStaerke; // 0 = aus, sonst z. B. 0.22
uniform float tonemapping;  // 1 = abgestimmte Farben, 0 = direktes Gamma (z. B. Waermebild)
uniform float helligkeit;   // 0.5 bis 1.5 (1.0 = unveraendert)

out vec4 finalColor;

vec3 acesFilmisch(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x*(a*x + b))/(x*(c*x + d) + e), 0.0, 1.0);
}

void main()
{
    vec3 farbe = max(texture(hdrBild, uv).rgb, vec3(0.0));
    if (bloomStaerke > 0.0)
    {
        farbe += max(texture(bloomBild, uv).rgb, vec3(0.0))*bloomStaerke;
    }

    if (tonemapping > 0.5)
    {
        // Belichtung so gewaehlt, dass Mitteltone natuerlich bleiben und Spitzen weich ausrollen.
        farbe = acesFilmisch(farbe*0.78*helligkeit);
        // Ganz dezente Farbabstimmung fuer klare Lesbarkeit.
        float grau = dot(farbe, vec3(0.2126, 0.7152, 0.0722));
        farbe = mix(vec3(grau), farbe, 1.06);
        farbe = clamp(farbe, 0.0, 1.0);
    }
    else
    {
        farbe = clamp(farbe*helligkeit, 0.0, 1.0);
    }

    finalColor = vec4(pow(farbe, vec3(1.0/2.2)), 1.0);
}
