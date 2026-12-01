#version 330

// Die Schattenkarte braucht keine Farbe. Die Tiefe schreibt die Grafikkarte selbst.
// Ausgeblendete Koerper (M5a) lassen dasselbe Punktmuster aus wie im Bild.

in float fragKind;

float ausblendSchwelle(vec2 pixel)
{
    const float muster[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    int x = int(mod(pixel.x, 4.0));
    int y = int(mod(pixel.y, 4.0));
    return (muster[x + 4*y] + 0.5)/16.0;
}

void main()
{
    if (fragKind > 9.5 && fragKind < 11.5 && ausblendSchwelle(gl_FragCoord.xy) < (fragKind - 10.0)/0.9) discard;
}
