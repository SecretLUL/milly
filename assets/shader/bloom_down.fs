#version 330


in vec2 uv;

uniform sampler2D sourceTex;
uniform vec2 texelSize;
uniform float firstPass;

out vec4 finalColor;

vec3 schwelleAnwenden(vec3 c)
{
    float hell = max(c.r, max(c.g, c.b));
    const float threshold = 1.08;
    const float knie = 0.35;
    float weich = clamp(hell - threshold + knie, 0.0, 2.0*knie);
    weich = (weich*weich)/(4.0*knie + 1.0e-5);
    float anteil = max(weich, hell - threshold)/max(hell, 1.0e-5);
    vec3 result = c*anteil;
    float maxWert = max(result.r, max(result.g, result.b));
    if (maxWert > 6.0) result *= 6.0/maxWert;
    return result;
}

vec3 lies(vec2 versatz)
{
    vec3 c = max(texture(sourceTex, uv + versatz*texelSize).rgb, vec3(0.0));
    return firstPass > 0.5 ? schwelleAnwenden(c) : c;
}

void main()
{
    vec3 a = lies(vec2(-2.0,  2.0));
    vec3 b = lies(vec2( 0.0,  2.0));
    vec3 c = lies(vec2( 2.0,  2.0));
    vec3 d = lies(vec2(-2.0,  0.0));
    vec3 e = lies(vec2( 0.0,  0.0));
    vec3 f = lies(vec2( 2.0,  0.0));
    vec3 g = lies(vec2(-2.0, -2.0));
    vec3 h = lies(vec2( 0.0, -2.0));
    vec3 i = lies(vec2( 2.0, -2.0));

    vec3 j = lies(vec2(-1.0,  1.0));
    vec3 k = lies(vec2( 1.0,  1.0));
    vec3 l = lies(vec2(-1.0, -1.0));
    vec3 m = lies(vec2( 1.0, -1.0));

    vec3 sum = e*0.125;
    sum += (a + c + g + i)*0.03125;
    sum += (b + d + f + h)*0.0625;
    sum += (j + k + l + m)*0.125;
    finalColor = vec4(sum, 1.0);
}
