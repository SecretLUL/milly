#version 330

// Bildfuellendes Dreieck ohne Vertex-Puffer (M5b, Schritt 7).
out vec2 uv;

void main()
{
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    uv = pos*0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
