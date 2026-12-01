#version 330


in vec2 uv;

uniform sampler2D hdrTex;
uniform sampler2D bloomTex;
uniform float bloomStrength;
uniform float toneMapping;
uniform float brightness;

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
    vec3 color = max(texture(hdrTex, uv).rgb, vec3(0.0));
    if (bloomStrength > 0.0)
    {
        color += max(texture(bloomTex, uv).rgb, vec3(0.0))*bloomStrength;
    }

    if (toneMapping > 0.5)
    {
        color = acesFilmisch(color*0.78*brightness);
        float grau = dot(color, vec3(0.2126, 0.7152, 0.0722));
        color = mix(vec3(grau), color, 1.06);
        color = clamp(color, 0.0, 1.0);
    }
    else
    {
        color = clamp(color*brightness, 0.0, 1.0);
    }

    finalColor = vec4(pow(color, vec3(1.0/2.2)), 1.0);
}
