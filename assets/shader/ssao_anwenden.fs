#version 330

// Wendet die geglaetteten Eckenschatten multiplikativ auf die Welt an (M5b, Schritt 7).
in vec2 uv;

uniform sampler2D ssaoKarte;

out vec4 finalColor;

void main()
{
    float ao = texture(ssaoKarte, uv).r;
    finalColor = vec4(ao, ao, ao, 1.0);
}
