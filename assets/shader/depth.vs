#version 330


layout(location = 0) in vec3 vertexPosition;
layout(location = 10) in mat4 instanceTransform;
layout(location = 14) in vec4 instanceColor;

uniform mat4 lightViewProjection;

out float fragKind;

void main()
{
    fragKind = instanceColor.a;
    gl_Position = lightViewProjection*instanceTransform*vec4(vertexPosition, 1.0);
}
