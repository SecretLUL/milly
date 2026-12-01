#version 330

in vec2 uv;

uniform sampler2D ssaoMap;
uniform sampler2D depthMap;
uniform vec2 texelSize;

out float result;

float lineareTiefe(float d)
{
    float z = d*2.0 - 1.0;
    return (2.0*0.08*600.0)/(600.0 + 0.08 - z*(600.0 - 0.08));
}

void main()
{
    float d0 = texture(depthMap, uv).r;
    if (d0 >= 0.9999)
    {
        result = 1.0;
        return;
    }
    float z0 = lineareTiefe(d0);
    float sum = 0.0;
    float gewichtSumme = 0.0;

    for (int x = -2; x <= 2; ++x)
    {
        for (int y = -2; y <= 2; ++y)
        {
            vec2 k = uv + vec2(float(x), float(y))*texelSize;
            float ao = texture(ssaoMap, k).r;
            float z = lineareTiefe(texture(depthMap, k).r);
            float dz = abs(z - z0)/max(z0*0.08, 0.15);
            float w = exp(-0.18*float(x*x + y*y) - dz*dz*3.0);
            sum += ao*w;
            gewichtSumme += w;
        }
    }
    result = gewichtSumme > 0.0 ? sum/gewichtSumme : 1.0;
}
