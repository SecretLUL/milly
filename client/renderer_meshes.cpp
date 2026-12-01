// Bau der prozeduralen Grundformen-Meshes (aus client/renderer.cpp ausgelagert).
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

// --- Bau der Grundformen (M5b, Entscheidung 7) -------------------------------
struct NetzBauer {
    std::vector<float> pos;
    std::vector<float> norm;

    void ecke(Vec3 p, Vec3 n) {
        pos.push_back(p.x);
        pos.push_back(p.y);
        pos.push_back(p.z);
        norm.push_back(n.x);
        norm.push_back(n.y);
        norm.push_back(n.z);
    }

    // Fügt ein Dreieck hinzu und stellt sicher, dass seine Wicklung (CCW) zur Außennormale passt.
    void dreieck(Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc, Vec3 aussen) {
        if (skalar(kreuz(b - a, c - a), aussen) < 0.0f) {
            std::swap(b, c);
            std::swap(nb, nc);
        }
        ecke(a, na);
        ecke(b, nb);
        ecke(c, nc);
    }

    void dreieckFlach(Vec3 a, Vec3 b, Vec3 c, Vec3 aussen) {
        const Vec3 n = normiert(aussen);
        dreieck(a, b, c, n, n, n, n);
    }

    void viereckFlach(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 aussen) {
        const Vec3 n = normiert(aussen);
        dreieck(a, b, c, n, n, n, n);
        dreieck(a, c, d, n, n, n, n);
    }

    Mesh fertig() const {
        Mesh m{};
        const int ecken = static_cast<int>(pos.size() / 3);
        m.vertexCount = ecken;
        m.triangleCount = ecken / 3;
        m.vertices = static_cast<float*>(std::malloc(pos.size() * sizeof(float)));
        m.normals = static_cast<float*>(std::malloc(norm.size() * sizeof(float)));
        m.indices = static_cast<unsigned short*>(std::malloc(static_cast<std::size_t>(ecken) * sizeof(unsigned short)));
        std::memcpy(m.vertices, pos.data(), pos.size() * sizeof(float));
        std::memcpy(m.normals, norm.data(), norm.size() * sizeof(float));
        for (int i = 0; i < ecken; ++i) m.indices[i] = static_cast<unsigned short>(i);
        UploadMesh(&m, false);
        return m;
    }
};

} // namespace

// Zylinder entlang Y (Durchmesser 1, Höhe 1, 16 Seiten): weiche Mantel-Normalen, scharfe Deckel.
Mesh erzeugeZylinder(int seiten) {
    NetzBauer b;
    const float r = 0.5f;
    for (int i = 0; i < seiten; ++i) {
        const float w0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(seiten);
        const float w1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(seiten);
        const Vec3 n0{std::cos(w0), 0.0f, std::sin(w0)};
        const Vec3 n1{std::cos(w1), 0.0f, std::sin(w1)};
        const Vec3 mitteN = normiert(n0 + n1);
        const Vec3 u0{r * n0.x, -0.5f, r * n0.z};
        const Vec3 u1{r * n1.x, -0.5f, r * n1.z};
        const Vec3 o0{r * n0.x, 0.5f, r * n0.z};
        const Vec3 o1{r * n1.x, 0.5f, r * n1.z};

        b.dreieck(u0, o0, o1, n0, n0, n1, mitteN);
        b.dreieck(u0, o1, u1, n0, n1, n1, mitteN);
        b.dreieckFlach({0.0f, 0.5f, 0.0f}, o0, o1, {0.0f, 1.0f, 0.0f});
        b.dreieckFlach({0.0f, -0.5f, 0.0f}, u1, u0, {0.0f, -1.0f, 0.0f});
    }
    return b.fertig();
}

// Keil (Dreiecksprisma): Boden y=-0.5, Rückwand z=+0.5, Schräge von (y=-0.5, z=-0.5) nach (y=+0.5, z=+0.5).
Mesh erzeugeKeil() {
    NetzBauer b;
    const Vec3 lvf{-0.5f, -0.5f, -0.5f};
    const Vec3 rvf{0.5f, -0.5f, -0.5f};
    const Vec3 lhf{-0.5f, -0.5f, 0.5f};
    const Vec3 rhf{0.5f, -0.5f, 0.5f};
    const Vec3 lho{-0.5f, 0.5f, 0.5f};
    const Vec3 rho{0.5f, 0.5f, 0.5f};

    b.viereckFlach(lvf, rvf, rhf, lhf, {0.0f, -1.0f, 0.0f}); // Boden
    b.viereckFlach(lhf, rhf, rho, lho, {0.0f, 0.0f, 1.0f});  // Rückwand
    b.viereckFlach(lvf, lho, rho, rvf, {0.0f, 1.0f, -1.0f}); // Schräge
    b.dreieckFlach(lvf, lhf, lho, {-1.0f, 0.0f, 0.0f});      // Links
    b.dreieckFlach(rvf, rho, rhf, {1.0f, 0.0f, 0.0f});       // Rechts
    return b.fertig();
}

// Abgefaster Quader [-0.5, 0.5]^3 mit Fase f: 6 Hauptflächen, 12 Kanten-Fasen, 8 Ecken-Dreiecke.
Mesh erzeugeFase(float f) {
    NetzBauer b;
    const float h = 0.5f;
    const float a = h - f;

    // 6 Hauptflächen
    b.viereckFlach({-a, -a, h}, {a, -a, h}, {a, a, h}, {-a, a, h}, {0, 0, 1});
    b.viereckFlach({a, -a, -h}, {-a, -a, -h}, {-a, a, -h}, {a, a, -h}, {0, 0, -1});
    b.viereckFlach({h, -a, a}, {h, -a, -a}, {h, a, -a}, {h, a, a}, {1, 0, 0});
    b.viereckFlach({-h, -a, -a}, {-h, -a, a}, {-h, a, a}, {-h, a, -a}, {-1, 0, 0});
    b.viereckFlach({-a, h, a}, {a, h, a}, {a, h, -a}, {-a, h, -a}, {0, 1, 0});
    b.viereckFlach({-a, -h, -a}, {a, -h, -a}, {a, -h, a}, {-a, -h, a}, {0, -1, 0});

    // 12 Kanten-Fasen (je 4 entlang X, Y und Z)
    for (float sy : {-1.0f, 1.0f}) {
        for (float sz : {-1.0f, 1.0f}) {
            b.viereckFlach({-a, sy * a, sz * h}, {a, sy * a, sz * h}, {a, sy * h, sz * a}, {-a, sy * h, sz * a},
                           {0, sy, sz});
        }
    }
    for (float sx : {-1.0f, 1.0f}) {
        for (float sz : {-1.0f, 1.0f}) {
            b.viereckFlach({sx * a, -a, sz * h}, {sx * h, -a, sz * a}, {sx * h, a, sz * a}, {sx * a, a, sz * h},
                           {sx, 0, sz});
        }
    }
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            b.viereckFlach({sx * h, sy * a, -a}, {sx * h, sy * a, a}, {sx * a, sy * h, a}, {sx * a, sy * h, -a},
                           {sx, sy, 0});
        }
    }

    // 8 Ecken-Dreiecke
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            for (float sz : {-1.0f, 1.0f}) {
                b.dreieckFlach({sx * h, sy * a, sz * a}, {sx * a, sy * h, sz * a}, {sx * a, sy * a, sz * h},
                               {sx, sy, sz});
            }
        }
    }
    return b.fertig();
}

// Geschlossener Kegel oder Kegelstumpf entlang Y im Einheitsraum [-0.5 .. +0.5]^3:
// Basis bei y=-0.5 mit Radius 0.5, oben bei y=+0.5 mit Radius obenRadius (0 = Spitze, 0.25 = Kegelstumpf).
Mesh erzeugeKegelForm(int seiten, float obenRadius) {
    NetzBauer b;
    const float rUnten = 0.5f;
    const float rOben = std::clamp(obenRadius, 0.0f, 0.5f);
    const float steigungY = rUnten - rOben; // dR / dY (bei Hoehe 1.0)
    for (int i = 0; i < seiten; ++i) {
        const float w0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(seiten);
        const float w1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(seiten);
        const float c0 = std::cos(w0), s0 = std::sin(w0);
        const float c1 = std::cos(w1), s1 = std::sin(w1);
        const Vec3 n0 = normiert({c0, steigungY, s0});
        const Vec3 n1 = normiert({c1, steigungY, s1});
        const Vec3 mitteN = normiert(n0 + n1);
        const Vec3 u0{rUnten * c0, -0.5f, rUnten * s0};
        const Vec3 u1{rUnten * c1, -0.5f, rUnten * s1};
        if (rOben <= 1e-4f) {
            const Vec3 spitze{0.0f, 0.5f, 0.0f};
            b.dreieck(u0, spitze, u1, n0, mitteN, n1, mitteN);
        } else {
            const Vec3 o0{rOben * c0, 0.5f, rOben * s0};
            const Vec3 o1{rOben * c1, 0.5f, rOben * s1};
            b.dreieck(u0, o0, o1, n0, n0, n1, mitteN);
            b.dreieck(u0, o1, u1, n0, n1, n1, mitteN);
            b.dreieckFlach({0.0f, 0.5f, 0.0f}, o0, o1, {0.0f, 1.0f, 0.0f});
        }
        b.dreieckFlach({0.0f, -0.5f, 0.0f}, u1, u0, {0.0f, -1.0f, 0.0f});
    }
    return b.fertig();
}

// Offener Kegelstumpf entlang +Z (z = 0 mit kleinem Linsenradius bis z = 1 mit Radius 1) für volumetrische Lichtkegel.
Mesh erzeugeKegel(int seiten) {
    NetzBauer b;
    constexpr float R0 = 0.035f;
    constexpr float R1 = 1.0f;
    const float steigung = R1 - R0;
    for (int i = 0; i < seiten; ++i) {
        const float w0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(seiten);
        const float w1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(seiten);
        const float c0 = std::cos(w0), s0 = std::sin(w0);
        const float c1 = std::cos(w1), s1 = std::sin(w1);
        const Vec3 a0{R0 * c0, R0 * s0, 0.0f};
        const Vec3 a1{R0 * c1, R0 * s1, 0.0f};
        const Vec3 b0{R1 * c0, R1 * s0, 1.0f};
        const Vec3 b1{R1 * c1, R1 * s1, 1.0f};
        const Vec3 n0 = normiert({c0, s0, -steigung});
        const Vec3 n1 = normiert({c1, s1, -steigung});
        const Vec3 mitteN = normiert(n0 + n1);
        b.dreieck(a0, b0, b1, n0, n0, n1, mitteN);
        b.dreieck(a0, b1, a1, n0, n1, n1, mitteN);
    }
    return b.fertig();
}

} // namespace milly
