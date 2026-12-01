#version 330


layout(location = 0) in vec3 vertexPosition;
layout(location = 2) in vec3 vertexNormal;
layout(location = 10) in mat4 instanceTransform;
layout(location = 14) in vec4 instanceColor;

uniform mat4 viewProjection;
uniform mat4 weaponInvMatrix;
uniform float weaponCamoEnabled;

out vec3 fragPos;
out vec3 fragNormal;
out vec3 fragColor;
out float fragKind;
out vec3 fragLocal;
out vec3 fragLocalNormal;   // Seite

void main()
{
    vec4 welt = instanceTransform*vec4(vertexPosition, 1.0);
    fragPos = welt.xyz;
    fragColor = instanceColor.rgb;
    fragKind = instanceColor.a;

    vec3 s0 = instanceTransform[0].xyz;
    vec3 s1 = instanceTransform[1].xyz;
    vec3 s2 = instanceTransform[2].xyz;
    mat3 normalenMatrix = mat3(s0/dot(s0, s0), s1/dot(s1, s1), s2/dot(s2, s2));
    fragNormal = normalize(normalenMatrix*vertexNormal);

    if (weaponCamoEnabled > 0.5 && ((instanceColor.a > 3.5 && instanceColor.a < 8.5) || instanceColor.a > 17.5))
    {
        fragLocal = (weaponInvMatrix*welt).xyz;
        fragLocalNormal = normalize(mat3(weaponInvMatrix)*fragNormal);
    }
    else
    {
        vec3 groesse = vec3(length(s0), length(s1), length(s2));
        fragLocal = vertexPosition*groesse + fract(groesse*vec3(97.13, 57.31, 31.79))*vec3(3.1, 2.3, 1.7);
        fragLocalNormal = vertexNormal;
    }

    gl_Position = viewProjection*welt;
}
