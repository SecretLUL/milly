#version 330


layout(location = 0) in vec3 vertexPosition;
layout(location = 2) in vec3 vertexNormal;
layout(location = 10) in mat4 instanceTransform;
layout(location = 14) in vec4 instanceColor;

uniform mat4 viewProjection;

out vec3 fragWorld;
out vec3 fragNormal;
out float fragDepthNorm;
flat out vec4 color;

void main()
{
    vec4 welt = instanceTransform*vec4(vertexPosition, 1.0);
    fragWorld = welt.xyz;

    vec3 s0 = instanceTransform[0].xyz;
    vec3 s1 = instanceTransform[1].xyz;
    vec3 s2 = instanceTransform[2].xyz;
    mat3 normalenMatrix = mat3(s0/max(dot(s0, s0), 1.0e-6),
                               s1/max(dot(s1, s1), 1.0e-6),
                               s2/max(dot(s2, s2), 1.0e-6));
    fragNormal = normalize(normalenMatrix*vertexNormal);
    fragDepthNorm = clamp(vertexPosition.z, 0.0, 1.0);
    color = instanceColor;

    gl_Position = viewProjection*welt;
}
