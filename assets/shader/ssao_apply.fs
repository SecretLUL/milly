#version 330

in vec2 uv;

uniform sampler2D ssaoMap;

out vec4 finalColor;

void main()
{
    float ao = texture(ssaoMap, uv).r;
    finalColor = vec4(ao, ao, ao, 1.0);
}
