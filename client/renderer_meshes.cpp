// Procedural primitive mesh generation (split out from client/renderer.cpp).
#include "client/renderer_meshes.h"

#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace milly {

namespace {

// --- Primitive mesh builder --------------------------------------------------
struct MeshBuilder {
    std::vector<float> pos;
    std::vector<float> norm;

    void vertex(Vec3 p, Vec3 n) {
        pos.push_back(p.x);
        pos.push_back(p.y);
        pos.push_back(p.z);
        norm.push_back(n.x);
        norm.push_back(n.y);
        norm.push_back(n.z);
    }

    // Adds a triangle and ensures its winding (CCW) matches the outward normal.
    void triangle(Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc, Vec3 outward) {
        if (dot(cross(b - a, c - a), outward) < 0.0f) {
            std::swap(b, c);
            std::swap(nb, nc);
        }
        vertex(a, na);
        vertex(b, nb);
        vertex(c, nc);
    }

    void flatTriangle(Vec3 a, Vec3 b, Vec3 c, Vec3 outward) {
        const Vec3 n = normalized(outward);
        triangle(a, b, c, n, n, n, n);
    }

    void flatQuad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 outward) {
        const Vec3 n = normalized(outward);
        triangle(a, b, c, n, n, n, n);
        triangle(a, c, d, n, n, n, n);
    }

    Mesh finish() const {
        Mesh m{};
        const int count = static_cast<int>(pos.size() / 3);
        m.vertexCount = count;
        m.triangleCount = count / 3;
        m.vertices = static_cast<float*>(std::malloc(pos.size() * sizeof(float)));
        m.normals = static_cast<float*>(std::malloc(norm.size() * sizeof(float)));
        m.indices = static_cast<unsigned short*>(std::malloc(static_cast<std::size_t>(count) * sizeof(unsigned short)));
        std::memcpy(m.vertices, pos.data(), pos.size() * sizeof(float));
        std::memcpy(m.normals, norm.data(), norm.size() * sizeof(float));
        for (int i = 0; i < count; ++i) m.indices[i] = static_cast<unsigned short>(i);
        UploadMesh(&m, false);
        return m;
    }
};

} // namespace

// Cylinder along Y (diameter 1, height 1): smooth side normals, sharp caps.
Mesh createCylinderMesh(int sides) {
    MeshBuilder b;
    const float r = 0.5f;
    for (int i = 0; i < sides; ++i) {
        const float a0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(sides);
        const float a1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(sides);
        const Vec3 n0{std::cos(a0), 0.0f, std::sin(a0)};
        const Vec3 n1{std::cos(a1), 0.0f, std::sin(a1)};
        const Vec3 midN = normalized(n0 + n1);
        const Vec3 b0{r * n0.x, -0.5f, r * n0.z};
        const Vec3 b1{r * n1.x, -0.5f, r * n1.z};
        const Vec3 t0{r * n0.x, 0.5f, r * n0.z};
        const Vec3 t1{r * n1.x, 0.5f, r * n1.z};

        b.triangle(b0, t0, t1, n0, n0, n1, midN);
        b.triangle(b0, t1, b1, n0, n1, n1, midN);
        b.flatTriangle({0.0f, 0.5f, 0.0f}, t0, t1, {0.0f, 1.0f, 0.0f});
        b.flatTriangle({0.0f, -0.5f, 0.0f}, b1, b0, {0.0f, -1.0f, 0.0f});
    }
    return b.finish();
}

// Wedge (triangular prism): bottom y=-0.5, back z=+0.5, slope from (y=-0.5, z=-0.5) to (y=+0.5, z=+0.5).
Mesh createWedgeMesh() {
    MeshBuilder b;
    const Vec3 lfb{-0.5f, -0.5f, -0.5f};
    const Vec3 rfb{0.5f, -0.5f, -0.5f};
    const Vec3 lbb{-0.5f, -0.5f, 0.5f};
    const Vec3 rbb{0.5f, -0.5f, 0.5f};
    const Vec3 lbt{-0.5f, 0.5f, 0.5f};
    const Vec3 rbt{0.5f, 0.5f, 0.5f};

    b.flatQuad(lfb, rfb, rbb, lbb, {0.0f, -1.0f, 0.0f}); // bottom
    b.flatQuad(lbb, rbb, rbt, lbt, {0.0f, 0.0f, 1.0f});  // back
    b.flatQuad(lfb, lbt, rbt, rfb, {0.0f, 1.0f, -1.0f}); // slope
    b.flatTriangle(lfb, lbb, lbt, {-1.0f, 0.0f, 0.0f});  // left
    b.flatTriangle(rfb, rbt, rbb, {1.0f, 0.0f, 0.0f});   // right
    return b.finish();
}

// Beveled box [-0.5, 0.5]^3 with bevel f: 6 main faces, 12 edge bevels, 8 corner triangles.
Mesh createBevelMesh(float f) {
    MeshBuilder b;
    const float h = 0.5f;
    const float a = h - f;

    // 6 main faces
    b.flatQuad({-a, -a, h}, {a, -a, h}, {a, a, h}, {-a, a, h}, {0, 0, 1});
    b.flatQuad({a, -a, -h}, {-a, -a, -h}, {-a, a, -h}, {a, a, -h}, {0, 0, -1});
    b.flatQuad({h, -a, a}, {h, -a, -a}, {h, a, -a}, {h, a, a}, {1, 0, 0});
    b.flatQuad({-h, -a, -a}, {-h, -a, a}, {-h, a, a}, {-h, a, -a}, {-1, 0, 0});
    b.flatQuad({-a, h, a}, {a, h, a}, {a, h, -a}, {-a, h, -a}, {0, 1, 0});
    b.flatQuad({-a, -h, -a}, {a, -h, -a}, {a, -h, a}, {-a, -h, a}, {0, -1, 0});

    // 12 edge bevels (4 along each of X, Y, Z)
    for (float sy : {-1.0f, 1.0f}) {
        for (float sz : {-1.0f, 1.0f}) {
            b.flatQuad({-a, sy * a, sz * h}, {a, sy * a, sz * h}, {a, sy * h, sz * a}, {-a, sy * h, sz * a},
                       {0, sy, sz});
        }
    }
    for (float sx : {-1.0f, 1.0f}) {
        for (float sz : {-1.0f, 1.0f}) {
            b.flatQuad({sx * a, -a, sz * h}, {sx * h, -a, sz * a}, {sx * h, a, sz * a}, {sx * a, a, sz * h},
                       {sx, 0, sz});
        }
    }
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            b.flatQuad({sx * h, sy * a, -a}, {sx * h, sy * a, a}, {sx * a, sy * h, a}, {sx * a, sy * h, -a},
                       {sx, sy, 0});
        }
    }

    // 8 corner triangles
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            for (float sz : {-1.0f, 1.0f}) {
                b.flatTriangle({sx * h, sy * a, sz * a}, {sx * a, sy * h, sz * a}, {sx * a, sy * a, sz * h},
                               {sx, sy, sz});
            }
        }
    }
    return b.finish();
}

// Closed cone or frustum along Y in unit space [-0.5 .. +0.5]^3:
// base at y=-0.5 with radius 0.5, top at y=+0.5 with radius topRadius (0 = tip, 0.25 = frustum).
Mesh createConeShapeMesh(int sides, float topRadius) {
    MeshBuilder b;
    const float rBottom = 0.5f;
    const float rTop = std::clamp(topRadius, 0.0f, 0.5f);
    const float slopeY = rBottom - rTop; // dR / dY (for height 1.0)
    for (int i = 0; i < sides; ++i) {
        const float a0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(sides);
        const float a1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(sides);
        const float c0 = std::cos(a0), s0 = std::sin(a0);
        const float c1 = std::cos(a1), s1 = std::sin(a1);
        const Vec3 n0 = normalized({c0, slopeY, s0});
        const Vec3 n1 = normalized({c1, slopeY, s1});
        const Vec3 midN = normalized(n0 + n1);
        const Vec3 b0{rBottom * c0, -0.5f, rBottom * s0};
        const Vec3 b1{rBottom * c1, -0.5f, rBottom * s1};
        if (rTop <= 1e-4f) {
            const Vec3 tip{0.0f, 0.5f, 0.0f};
            b.triangle(b0, tip, b1, n0, midN, n1, midN);
        } else {
            const Vec3 t0{rTop * c0, 0.5f, rTop * s0};
            const Vec3 t1{rTop * c1, 0.5f, rTop * s1};
            b.triangle(b0, t0, t1, n0, n0, n1, midN);
            b.triangle(b0, t1, b1, n0, n1, n1, midN);
            b.flatTriangle({0.0f, 0.5f, 0.0f}, t0, t1, {0.0f, 1.0f, 0.0f});
        }
        b.flatTriangle({0.0f, -0.5f, 0.0f}, b1, b0, {0.0f, -1.0f, 0.0f});
    }
    return b.finish();
}

// Open frustum along +Z (z = 0 with small lens radius to z = 1 with radius 1) for volumetric light cones.
Mesh createConeMesh(int sides) {
    MeshBuilder b;
    constexpr float R0 = 0.035f;
    constexpr float R1 = 1.0f;
    const float slope = R1 - R0;
    for (int i = 0; i < sides; ++i) {
        const float a0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(sides);
        const float a1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(sides);
        const float c0 = std::cos(a0), s0 = std::sin(a0);
        const float c1 = std::cos(a1), s1 = std::sin(a1);
        const Vec3 p0{R0 * c0, R0 * s0, 0.0f};
        const Vec3 p1{R0 * c1, R0 * s1, 0.0f};
        const Vec3 q0{R1 * c0, R1 * s0, 1.0f};
        const Vec3 q1{R1 * c1, R1 * s1, 1.0f};
        const Vec3 n0 = normalized({c0, s0, -slope});
        const Vec3 n1 = normalized({c1, s1, -slope});
        const Vec3 midN = normalized(n0 + n1);
        b.triangle(p0, q0, q1, n0, n0, n1, midN);
        b.triangle(p0, q1, p1, n0, n1, n1, midN);
    }
    return b.finish();
}

} // namespace milly
