#version 330


in vec3 fragWorld;
in vec3 fragNormal;
in float fragDepthNorm;
flat in vec4 color;

uniform mat4 invViewProjection;
uniform vec3 eyePosition;
uniform sampler2D depthMap;
uniform vec2 screenSize;

out vec4 finalColor;

void main()
{
    vec3 zumAuge = eyePosition - fragWorld;
    float fragAbstand = length(zumAuge);
    if (fragAbstand < 0.05) discard;
    vec3 V = zumAuge/fragAbstand;
    vec3 N = normalize(fragNormal);

    float rand = pow(abs(dot(N, V)), 1.8);

    float ein = smoothstep(0.0, 0.04, fragDepthNorm);
    float aus = pow(max(1.0 - fragDepthNorm, 0.0), 1.85);

    float nearFade = smoothstep(0.45, 2.2, fragAbstand);

    vec2 uv = gl_FragCoord.xy/screenSize;
    float depth = texture(depthMap, uv).r;
    vec4 szene = invViewProjection*vec4(uv*2.0 - 1.0, depth*2.0 - 1.0, 1.0);
    szene.xyz /= max(abs(szene.w), 1.0e-5);
    float szeneAbstand = length(szene.xyz - eyePosition);
    float tiefenFade = smoothstep(0.0, 1.35, szeneAbstand - fragAbstand);

    float deck = color.a*ein*aus*rand*nearFade*tiefenFade;
    if (deck < 0.0015) discard;

    finalColor = vec4(color.rgb*deck, 0.0);
}
