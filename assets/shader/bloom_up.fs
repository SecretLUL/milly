#version 330

// Leuchten (Bloom) - Hochrechnen mit weichem 9-Tap-Zeltfilter (M5b, Schritt 7).
in vec2 uv;

uniform sampler2D sourceTex;
uniform vec2 texelSize;

out vec4 finalColor;

void main()
{
    vec2 t = texelSize*1.2;
    vec3 s = vec3(0.0);
    s += texture(sourceTex, uv + vec2(-t.x,  t.y)).rgb*1.0;
    s += texture(sourceTex, uv + vec2( 0.0,  t.y)).rgb*2.0;
    s += texture(sourceTex, uv + vec2( t.x,  t.y)).rgb*1.0;
    s += texture(sourceTex, uv + vec2(-t.x,  0.0)).rgb*2.0;
    s += texture(sourceTex, uv                   ).rgb*4.0;
    s += texture(sourceTex, uv + vec2( t.x,  0.0)).rgb*2.0;
    s += texture(sourceTex, uv + vec2(-t.x, -t.y)).rgb*1.0;
    s += texture(sourceTex, uv + vec2( 0.0, -t.y)).rgb*2.0;
    s += texture(sourceTex, uv + vec2( t.x, -t.y)).rgb*1.0;
    finalColor = vec4(s*(1.0/16.0), 1.0);
}
