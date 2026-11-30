#include "darstellung/zeichner.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace milly {

namespace {

// Plätze der Instanz-Daten im Shader (siehe assets/shader/szene.vs).
constexpr unsigned int PLATZ_LAGE = 10; // belegt 10 bis 13
constexpr unsigned int PLATZ_FARBE = 14;
constexpr unsigned int PLATZ_EXTRA = 15; // nur weiche Teilchen (assets/shader/weich.vs)
constexpr unsigned int PLATZ_ZUSATZ = 9; // nur weiche Teilchen
constexpr int SCHATTEN_TEXTUR_PLATZ = 10;
constexpr int TIEFE_TEXTUR_PLATZ = 11;
constexpr int SCHATTEN_FERN_PLATZ = 12;
constexpr int POST_TEXTUR_A = 13;
constexpr int POST_TEXTUR_B = 14;

// Sonne: steht schräg vorn und seitlich, die Schatten fallen dadurch gut
// sichtbar zur Kamera hin (Blick der Startszenen geht nach +Z).
const Vector3 LICHT_RICHTUNG = Vector3Normalize(Vector3{0.55f, -0.80f, -0.40f});
constexpr float LICHT_FARBE[3] = {1.00f, 0.96f, 0.88f};
constexpr float HIMMEL_FARBE[3] = {0.34f, 0.40f, 0.48f};
constexpr float BODEN_FARBE[3] = {0.16f, 0.15f, 0.13f};
constexpr float NEBEL_FARBE[3] = {0.52f, 0.66f, 0.82f}; // linear; ergibt den Himmelston
constexpr float NEBEL_DICHTE = 0.006f;

Vector3 zuRaylib(Vec3 v) {
    return Vector3{v.x, v.y, v.z};
}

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

// Berechnet die Sicht-Projektions-Matrix der Sonne, gerundet auf Schatten-Texel gegen Flimmern.
Matrix berechneLichtVP(Vec3 mitteWelt, float radius, int aufloesung, Vec3 lichtRichtung) {
    const Vector3 vor = Vector3Normalize(zuRaylib(lichtRichtung));
    const Vector3 rechts = Vector3Normalize(Vector3CrossProduct(vor, Vector3{0.0f, 1.0f, 0.0f}));
    const Vector3 oben = Vector3CrossProduct(rechts, vor);
    const float texelWelt = 2.0f * radius / static_cast<float>(std::max(aufloesung, 1));
    Vector3 mitte = zuRaylib(mitteWelt);
    const float mr = std::floor(Vector3DotProduct(mitte, rechts) / texelWelt) * texelWelt;
    const float mo = std::floor(Vector3DotProduct(mitte, oben) / texelWelt) * texelWelt;
    const float mv = Vector3DotProduct(mitte, vor);
    mitte = Vector3Add(Vector3Add(Vector3Scale(rechts, mr), Vector3Scale(oben, mo)), Vector3Scale(vor, mv));

    const float abstand = std::max(radius * 2.0f, 60.0f);
    const Vector3 lichtAuge = Vector3Subtract(mitte, Vector3Scale(vor, abstand));
    const Matrix lichtSicht = MatrixLookAt(lichtAuge, mitte, oben);
    const Matrix lichtProjektion = MatrixOrtho(-radius, radius, -radius, radius, 0.5, abstand * 2.5);
    return MatrixMultiply(lichtSicht, lichtProjektion);
}

// Die drei Achsen der Kamera in der Welt.
struct KameraAchsen {
    Vec3 rechts, oben, vorn;
};
KameraAchsen kameraAchsen(const KameraDaten& kamera) {
    KameraAchsen a;
    a.vorn = blickrichtung(kamera.gier, kamera.neigung);
    const Vec3 rechtsEben{-std::cos(kamera.gier), 0.0f, std::sin(kamera.gier)};
    const Vec3 obenGerade = kreuz(rechtsEben, a.vorn);
    const float c = std::cos(kamera.rolle), s = std::sin(kamera.rolle);
    a.rechts = rechtsEben * c + obenGerade * s;
    a.oben = obenGerade * c - rechtsEben * s;
    return a;
}

} // namespace

Stimmung stimmungStandard() {
    Stimmung s;
    s.lichtRichtung = normiert({0.55f, -0.80f, -0.40f});
    return s;
}

Stimmung stimmungNachmittag() {
    Stimmung s;
    s.lichtRichtung = normiert({0.78f, -0.42f, -0.46f});
    s.lichtFarbe[0] = 1.25f;
    s.lichtFarbe[1] = 0.94f;
    s.lichtFarbe[2] = 0.64f;
    s.himmelFarbe[0] = 0.25f;
    s.himmelFarbe[1] = 0.34f;
    s.himmelFarbe[2] = 0.48f;
    s.bodenFarbe[0] = 0.16f;
    s.bodenFarbe[1] = 0.13f;
    s.bodenFarbe[2] = 0.10f;
    s.nebelFarbe[0] = 0.68f;
    s.nebelFarbe[1] = 0.60f;
    s.nebelFarbe[2] = 0.54f;
    s.nebelDichte = 0.0052f;
    s.himmelShader = true;
    s.zenitFarbe[0] = 0.09f;
    s.zenitFarbe[1] = 0.23f;
    s.zenitFarbe[2] = 0.54f;
    s.sonneFarbe[0] = 1.55f;
    s.sonneFarbe[1] = 0.92f;
    s.sonneFarbe[2] = 0.42f;
    s.wolkenFarbe[0] = 1.12f;
    s.wolkenFarbe[1] = 0.90f;
    s.wolkenFarbe[2] = 0.72f;
    s.wolkenSchatten[0] = 0.26f;
    s.wolkenSchatten[1] = 0.30f;
    s.wolkenSchatten[2] = 0.42f;
    s.wolkenDeckung = 0.54f;
    s.sonneStaerke = 1.0f;
    return s;
}

Stimmung stimmungBedeckt() {
    Stimmung s;
    s.lichtRichtung = normiert({0.45f, -0.82f, -0.35f});
    s.lichtFarbe[0] = 0.72f;
    s.lichtFarbe[1] = 0.78f;
    s.lichtFarbe[2] = 0.86f;
    s.himmelFarbe[0] = 0.42f;
    s.himmelFarbe[1] = 0.48f;
    s.himmelFarbe[2] = 0.56f;
    s.bodenFarbe[0] = 0.17f;
    s.bodenFarbe[1] = 0.18f;
    s.bodenFarbe[2] = 0.19f;
    s.nebelFarbe[0] = 0.48f;
    s.nebelFarbe[1] = 0.55f;
    s.nebelFarbe[2] = 0.63f;
    s.nebelDichte = 0.0078f;
    s.himmelShader = true;
    s.zenitFarbe[0] = 0.26f;
    s.zenitFarbe[1] = 0.33f;
    s.zenitFarbe[2] = 0.42f;
    s.sonneFarbe[0] = 0.85f;
    s.sonneFarbe[1] = 0.90f;
    s.sonneFarbe[2] = 0.96f;
    s.wolkenFarbe[0] = 0.68f;
    s.wolkenFarbe[1] = 0.73f;
    s.wolkenFarbe[2] = 0.78f;
    s.wolkenSchatten[0] = 0.34f;
    s.wolkenSchatten[1] = 0.38f;
    s.wolkenSchatten[2] = 0.45f;
    s.wolkenDeckung = 0.78f;
    s.sonneStaerke = 0.18f;
    return s;
}

Stimmung stimmungDaemmerung() {
    Stimmung s;
    s.lichtRichtung = normiert({0.84f, -0.22f, -0.49f});
    s.lichtFarbe[0] = 0.78f;
    s.lichtFarbe[1] = 0.42f;
    s.lichtFarbe[2] = 0.20f;
    s.himmelFarbe[0] = 0.10f;
    s.himmelFarbe[1] = 0.15f;
    s.himmelFarbe[2] = 0.27f;
    s.bodenFarbe[0] = 0.06f;
    s.bodenFarbe[1] = 0.07f;
    s.bodenFarbe[2] = 0.11f;
    s.nebelFarbe[0] = 0.22f;
    s.nebelFarbe[1] = 0.20f;
    s.nebelFarbe[2] = 0.28f;
    s.nebelDichte = 0.0075f;
    s.himmelShader = true;
    s.zenitFarbe[0] = 0.025f;
    s.zenitFarbe[1] = 0.045f;
    s.zenitFarbe[2] = 0.14f;
    s.sonneFarbe[0] = 1.65f;
    s.sonneFarbe[1] = 0.56f;
    s.sonneFarbe[2] = 0.16f;
    s.wolkenFarbe[0] = 0.68f;
    s.wolkenFarbe[1] = 0.32f;
    s.wolkenFarbe[2] = 0.20f;
    s.wolkenSchatten[0] = 0.08f;
    s.wolkenSchatten[1] = 0.10f;
    s.wolkenSchatten[2] = 0.18f;
    s.wolkenDeckung = 0.50f;
    s.sonneStaerke = 0.85f;
    return s;
}

Stimmung stimmungStromausfall() {
    Stimmung s;
    s.lichtRichtung = normiert({0.35f, -0.85f, -0.35f});
    s.lichtFarbe[0] = 0.06f;
    s.lichtFarbe[1] = 0.08f;
    s.lichtFarbe[2] = 0.13f;
    s.himmelFarbe[0] = 0.022f;
    s.himmelFarbe[1] = 0.030f;
    s.himmelFarbe[2] = 0.052f;
    s.bodenFarbe[0] = 0.014f;
    s.bodenFarbe[1] = 0.015f;
    s.bodenFarbe[2] = 0.020f;
    s.nebelFarbe[0] = 0.015f;
    s.nebelFarbe[1] = 0.020f;
    s.nebelFarbe[2] = 0.032f;
    s.nebelDichte = 0.015f;
    s.himmelShader = true;
    s.zenitFarbe[0] = 0.008f;
    s.zenitFarbe[1] = 0.014f;
    s.zenitFarbe[2] = 0.035f;
    s.sonneFarbe[0] = 0.18f;
    s.sonneFarbe[1] = 0.24f;
    s.sonneFarbe[2] = 0.38f;
    s.wolkenFarbe[0] = 0.05f;
    s.wolkenFarbe[1] = 0.07f;
    s.wolkenFarbe[2] = 0.11f;
    s.wolkenSchatten[0] = 0.015f;
    s.wolkenSchatten[1] = 0.020f;
    s.wolkenSchatten[2] = 0.035f;
    s.wolkenDeckung = 0.62f;
    s.sonneStaerke = 0.0f;
    return s;
}

Stimmung mischeStimmung(Stimmung a, Stimmung b, float t) {
    const float u = std::clamp(t, 0.0f, 1.0f);
    if (u <= 0.0f) return a;
    if (u >= 1.0f) return b;
    Stimmung s;
    s.lichtRichtung = normiert(mische(a.lichtRichtung, b.lichtRichtung, u));
    auto mische3 = [&](const float x[3], const float y[3], float aus[3]) {
        for (int i = 0; i < 3; ++i) aus[i] = x[i] + (y[i] - x[i]) * u;
    };
    mische3(a.lichtFarbe, b.lichtFarbe, s.lichtFarbe);
    mische3(a.himmelFarbe, b.himmelFarbe, s.himmelFarbe);
    mische3(a.bodenFarbe, b.bodenFarbe, s.bodenFarbe);
    mische3(a.nebelFarbe, b.nebelFarbe, s.nebelFarbe);
    s.nebelDichte = a.nebelDichte + (b.nebelDichte - a.nebelDichte) * u;
    s.himmelShader = a.himmelShader || b.himmelShader;
    mische3(a.zenitFarbe, b.zenitFarbe, s.zenitFarbe);
    mische3(a.sonneFarbe, b.sonneFarbe, s.sonneFarbe);
    mische3(a.wolkenFarbe, b.wolkenFarbe, s.wolkenFarbe);
    mische3(a.wolkenSchatten, b.wolkenSchatten, s.wolkenSchatten);
    s.wolkenDeckung = a.wolkenDeckung + (b.wolkenDeckung - a.wolkenDeckung) * u;
    s.sonneStaerke = a.sonneStaerke + (b.sonneStaerke - a.sonneStaerke) * u;
    return s;
}

Instanz macheInstanz(const Mat4& lage, unsigned int farbeRGB, InstanzArt art, Form form) {
    Instanz instanz;
    std::memcpy(instanz.lage, lage.m, sizeof instanz.lage);
    instanz.farbe[0] = linearKanal((farbeRGB >> 16) & 0xFFu);
    instanz.farbe[1] = linearKanal((farbeRGB >> 8) & 0xFFu);
    instanz.farbe[2] = linearKanal(farbeRGB & 0xFFu);
    instanz.farbe[3] = static_cast<float>(static_cast<int>(art));
    instanz.form = form;
    return instanz;
}

WeichesTeilchen macheWeich(const Mat4& lage, const float farbe[3], float dichte, float leuchten, float aufhellen,
                           float rauschen, float versatz, float kern) {
    WeichesTeilchen w;
    std::memcpy(w.lage, lage.m, sizeof w.lage);
    w.farbe[0] = farbe[0];
    w.farbe[1] = farbe[1];
    w.farbe[2] = farbe[2];
    w.farbe[3] = std::max(dichte, 0.0f);
    w.extra[0] = std::clamp(leuchten, 0.0f, 1.0f);
    w.extra[1] = std::clamp(aufhellen, 0.0f, 1.0f);
    w.extra[2] = std::clamp(rauschen, 0.0f, 1.0f);
    w.extra[3] = versatz;
    w.zusatz[0] = std::clamp(kern, 0.0f, 0.95f);
    w.zusatz[1] = w.zusatz[2] = w.zusatz[3] = 0.0f;
    return w;
}

Instanz macheInstanzAusgeblendet(const Mat4& lage, unsigned int farbeRGB, float ausblendung, Form form) {
    Instanz instanz = macheInstanz(lage, farbeRGB, InstanzArt::Normal, form);
    if (ausblendung > 0.0f) instanz.farbe[3] = 10.0f + 0.9f * std::min(ausblendung, 1.0f);
    return instanz;
}

LichtKegel macheLichtKegel(Vec3 ort, Vec3 richtung, float laenge, float endRadius, const float farbe[3], float staerke) {
    LichtKegel k;
    const Vec3 z = normiert(richtung);
    const Vec3 hilf = std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
    const Vec3 x = normiert(kreuz(hilf, z));
    const Vec3 y = kreuz(z, x);
    const float r = std::max(endRadius, 0.05f);
    const float l = std::max(laenge, 0.1f);
    Mat4 m;
    m.m[0] = x.x * r, m.m[1] = x.y * r, m.m[2] = x.z * r;
    m.m[4] = y.x * r, m.m[5] = y.y * r, m.m[6] = y.z * r;
    m.m[8] = z.x * l, m.m[9] = z.y * l, m.m[10] = z.z * l;
    m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
    std::memcpy(k.lage, m.m, sizeof k.lage);
    k.farbe[0] = farbe[0];
    k.farbe[1] = farbe[1];
    k.farbe[2] = farbe[2];
    k.farbe[3] = std::max(staerke, 0.0f);
    return k;
}

float senkrechtesSichtfeld(float waagerechtGrad, float seitenverhaeltnis) {
    const float begrenzt = std::clamp(waagerechtGrad, 10.0f, 170.0f);
    const float halb = std::tan(gradZuBogen(begrenzt) * 0.5f) / std::max(seitenverhaeltnis, 0.1f);
    return 2.0f * std::atan(halb) * 180.0f / PI;
}

Mat4 kameraLage(const KameraDaten& kamera) {
    const KameraAchsen a = kameraAchsen(kamera);
    Mat4 m;
    m.m[0] = a.rechts.x, m.m[1] = a.rechts.y, m.m[2] = a.rechts.z;
    m.m[4] = a.oben.x, m.m[5] = a.oben.y, m.m[6] = a.oben.z;
    m.m[8] = a.vorn.x, m.m[9] = a.vorn.y, m.m[10] = a.vorn.z;
    m.m[12] = kamera.auge.x, m.m[13] = kamera.auge.y, m.m[14] = kamera.auge.z;
    return m;
}

bool Zeichner::erzeugeBildPuffer(std::string* fehler) {
    auto scheitere = [&](const std::string& text) {
        if (fehler) *fehler = text;
        return false;
    };
    const int prozent = std::clamp(einstellung_.bildGroesseProzent, 50, 100);
    breite3d_ = std::max(64, (einstellung_.breite * prozent + 50) / 100);
    hoehe3d_ = std::max(64, (einstellung_.hoehe * prozent + 50) / 100);

    msaa_ = erzeugeMsaaZiel(breite3d_, hoehe3d_, einstellung_.kantenglaettung, true);
    if (msaa_.fbo == 0) return scheitere("Das HDR-Zeichenziel mit Kantenglättung konnte nicht angelegt werden.");
    hdrBild_ = erzeugeFarbZiel(breite3d_, hoehe3d_, true, false);
    if (hdrBild_.fbo == 0) return scheitere("Das HDR-Zwischenbild konnte nicht angelegt werden.");
    fertig_ = LoadRenderTexture(einstellung_.breite, einstellung_.hoehe);
    if (fertig_.id == 0) return scheitere("Das Zeichenziel für das fertige Bild konnte nicht angelegt werden.");
    SetTextureFilter(fertig_.texture, TEXTURE_FILTER_BILINEAR);

    tiefeKopie_ = erzeugeTiefenKopie(breite3d_, hoehe3d_);
    if (tiefeKopie_.fbo == 0) return scheitere("Die Tiefen-Kopie für Rauch und Eckenschatten konnte nicht angelegt werden.");

    const int halbB = std::max(breite3d_ / 2, 1);
    const int halbH = std::max(hoehe3d_ / 2, 1);
    ssaoRoh_ = erzeugeFarbZiel(halbB, halbH, false, true);
    ssaoWeich_ = erzeugeFarbZiel(halbB, halbH, false, true);
    if (ssaoRoh_.fbo == 0 || ssaoWeich_.fbo == 0) {
        return scheitere("Die Puffer für Eckenschatten (SSAO) konnten nicht angelegt werden.");
    }

    int bb = halbB, bh = halbH;
    for (int i = 0; i < BLOOM_STUFEN; ++i) {
        bloom_[i] = erzeugeFarbZiel(bb, bh, true, false);
        if (bloom_[i].fbo == 0) return scheitere("Die Puffer für Leuchten (Bloom) konnten nicht angelegt werden.");
        bb = std::max(bb / 2, 1);
        bh = std::max(bh / 2, 1);
    }

    const float bildGroesse[2] = {static_cast<float>(breite3d_), static_cast<float>(hoehe3d_)};
    if (weich_.id && ortWBild_ >= 0) {
        SetShaderValue(weich_, ortWBild_, bildGroesse, SHADER_UNIFORM_VEC2);
    }
    if (kegel_.id && ortKBild_ >= 0) {
        SetShaderValue(kegel_, ortKBild_, bildGroesse, SHADER_UNIFORM_VEC2);
    }
    return true;
}

void Zeichner::loescheBildPuffer() {
    for (int i = 0; i < BLOOM_STUFEN; ++i) loescheFarbZiel(bloom_[i]);
    loescheFarbZiel(ssaoWeich_);
    loescheFarbZiel(ssaoRoh_);
    loescheTiefenKopie(tiefeKopie_);
    if (fertig_.id) UnloadRenderTexture(fertig_);
    fertig_ = RenderTexture2D{};
    loescheFarbZiel(hdrBild_);
    loescheMsaaZiel(msaa_);
}

bool Zeichner::erzeugeSchattenPuffer(std::string* fehler) {
    auto scheitere = [&](const std::string& text) {
        if (fehler) *fehler = text;
        return false;
    };
    schattenGroesse_[0] = std::clamp(einstellung_.schattenAufloesung, 512, 4096);
    schattenGroesse_[1] = std::max(512, schattenGroesse_[0] / 2);

    for (int k = 0; k < 2; ++k) {
        schattenFbo_[k] = rlLoadFramebuffer();
        if (schattenFbo_[k] == 0) return scheitere("Die Schattenkarte konnte nicht angelegt werden.");
        rlEnableFramebuffer(schattenFbo_[k]);
        schattenTiefe_[k] = rlLoadTextureDepth(schattenGroesse_[k], schattenGroesse_[k], false);
        rlFramebufferAttach(schattenFbo_[k], schattenTiefe_[k], RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        const bool ok = rlFramebufferComplete(schattenFbo_[k]);
        rlDisableFramebuffer();
        stelleNurTiefeEin(schattenFbo_[k], schattenTiefe_[k]);
        if (!ok) return scheitere("Die Schattenkarte ist unvollständig.");
    }

    if (szene_.id) {
        const float t0 = 1.0f / static_cast<float>(schattenGroesse_[0]);
        const float t1 = 1.0f / static_cast<float>(schattenGroesse_[1]);
        if (ortSchattenTexel_ >= 0) SetShaderValue(szene_, ortSchattenTexel_, &t0, SHADER_UNIFORM_FLOAT);
        if (ortSchattenTexelFern_ >= 0) SetShaderValue(szene_, ortSchattenTexelFern_, &t1, SHADER_UNIFORM_FLOAT);
    }
    return true;
}

void Zeichner::loescheSchattenPuffer() {
    for (int k = 0; k < 2; ++k) {
        if (schattenFbo_[k]) rlUnloadFramebuffer(schattenFbo_[k]);
        if (schattenTiefe_[k]) rlUnloadTexture(schattenTiefe_[k]);
        schattenFbo_[k] = 0;
        schattenTiefe_[k] = 0;
        schattenGroesse_[k] = 0;
    }
}

bool Zeichner::starte(const ZeichnerEinstellung& einstellung, std::string* fehler) {
    einstellung_ = einstellung;
    auto scheitere = [&](const std::string& text) {
        if (fehler) *fehler = text;
        return false;
    };

    const std::string ordner = einstellung_.shaderOrdner;
    auto ladeShader = [&](const char* vs, const char* fs, const char* name) -> Shader {
        Shader s = LoadShader((ordner + "/" + vs).c_str(), (ordner + "/" + fs).c_str());
        if (s.id == 0 || s.id == rlGetShaderIdDefault()) {
            if (fehler) *fehler = std::string("Shader \"") + name + "\" in \"" + ordner + "\" konnte nicht geladen werden.";
            return Shader{};
        }
        return s;
    };

    szene_ = ladeShader("szene.vs", "szene.fs", "szene");
    if (!szene_.id) return false;
    tiefe_ = ladeShader("tiefe.vs", "tiefe.fs", "tiefe");
    if (!tiefe_.id) return false;
    weich_ = ladeShader("weich.vs", "weich.fs", "weich");
    if (!weich_.id) return false;
    kegel_ = ladeShader("kegel.vs", "kegel.fs", "kegel");
    if (!kegel_.id) return false;
    ssao_ = ladeShader("vollbild.vs", "ssao.fs", "ssao");
    if (!ssao_.id) return false;
    ssaoWeichShader_ = ladeShader("vollbild.vs", "ssao_weich.fs", "ssao_weich");
    if (!ssaoWeichShader_.id) return false;
    ssaoAnwenden_ = ladeShader("vollbild.vs", "ssao_anwenden.fs", "ssao_anwenden");
    if (!ssaoAnwenden_.id) return false;
    bloomRunter_ = ladeShader("vollbild.vs", "bloom_runter.fs", "bloom_runter");
    if (!bloomRunter_.id) return false;
    bloomHoch_ = ladeShader("vollbild.vs", "bloom_hoch.fs", "bloom_hoch");
    if (!bloomHoch_.id) return false;
    nachbearbeitung_ = ladeShader("vollbild.vs", "nachbearbeitung.fs", "nachbearbeitung");
    if (!nachbearbeitung_.id) return false;
    himmel_ = ladeShader("vollbild.vs", "himmel.fs", "himmel");
    if (!himmel_.id) return false;

    // Uniforms: Szene & Tiefe
    ortSichtProjektion_ = GetShaderLocation(szene_, "sichtProjektion");
    ortLichtRichtung_ = GetShaderLocation(szene_, "lichtRichtung");
    ortLichtFarbe_ = GetShaderLocation(szene_, "lichtFarbe");
    ortHimmel_ = GetShaderLocation(szene_, "himmelFarbe");
    ortBoden_ = GetShaderLocation(szene_, "bodenFarbe");
    ortAuge_ = GetShaderLocation(szene_, "augPosition");
    ortNebelFarbe_ = GetShaderLocation(szene_, "nebelFarbe");
    ortNebelDichte_ = GetShaderLocation(szene_, "nebelDichte");
    ortLichtVP_ = GetShaderLocation(szene_, "lichtSichtProjektion");
    ortSchattenKarte_ = GetShaderLocation(szene_, "schattenKarte");
    ortSchattenTexel_ = GetShaderLocation(szene_, "schattenTexel");
    ortSchattenWeltTexel_ = GetShaderLocation(szene_, "schattenWeltTexel");
    ortLichtVPFern_ = GetShaderLocation(szene_, "lichtSichtProjektionFern");
    ortSchattenKarteFern_ = GetShaderLocation(szene_, "schattenKarteFern");
    ortSchattenTexelFern_ = GetShaderLocation(szene_, "schattenTexelFern");
    ortSchattenWeltTexelFern_ = GetShaderLocation(szene_, "schattenWeltTexelFern");
    ortFernSchattenAn_ = GetShaderLocation(szene_, "fernSchattenAn");
    ortTiefeLichtVP_ = GetShaderLocation(tiefe_, "lichtSichtProjektion");
    ortWaermebild_ = GetShaderLocation(szene_, "waermebild");
    ortLampeOrt_ = GetShaderLocation(szene_, "lampeOrt");
    ortLampeRichtung_ = GetShaderLocation(szene_, "lampeRichtung");
    ortLampeStaerke_ = GetShaderLocation(szene_, "lampeStaerke");
    ortLichterAnzahl_ = GetShaderLocation(szene_, "punktLichterAnzahl");
    ortLichtOrtRadius_ = GetShaderLocation(szene_, "punktLichtOrtRadius");
    ortLichtFarbePunkt_ = GetShaderLocation(szene_, "punktLichtFarbe");
    ortGegnerLampenAnzahl_ = GetShaderLocation(szene_, "gegnerLampenAnzahl");
    ortGegnerLampeOrtWeite_ = GetShaderLocation(szene_, "gegnerLampeOrtWeite");
    ortGegnerLampeRichtStaerke_ = GetShaderLocation(szene_, "gegnerLampeRichtStaerke");
    ortGegnerLampeFarbe_ = GetShaderLocation(szene_, "gegnerLampeFarbe");
    ortWaffenInvers_ = GetShaderLocation(szene_, "waffenInvers");
    ortWaffenMusterAn_ = GetShaderLocation(szene_, "waffenMusterAn");
    ortSkinZeit_ = GetShaderLocation(szene_, "skinZeit");
    ortSkinHitze_ = GetShaderLocation(szene_, "skinHitze");
    ortSkinStufe_ = GetShaderLocation(szene_, "skinStufe");
    ortSkinZielen_ = GetShaderLocation(szene_, "skinZielen");
    if (ortSichtProjektion_ < 0 || ortLichtVP_ < 0 || ortTiefeLichtVP_ < 0) {
        return scheitere("Im Szenen-Shader fehlen erwartete Einstellungen (Uniforms).");
    }

    SetShaderValue(szene_, ortLichtRichtung_, &LICHT_RICHTUNG, SHADER_UNIFORM_VEC3);
    SetShaderValue(szene_, ortLichtFarbe_, LICHT_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(szene_, ortHimmel_, HIMMEL_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(szene_, ortBoden_, BODEN_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(szene_, ortNebelFarbe_, NEBEL_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(szene_, ortNebelDichte_, &NEBEL_DICHTE, SHADER_UNIFORM_FLOAT);

    // Uniforms: Weiche Teilchen
    ortWSichtProjektion_ = GetShaderLocation(weich_, "sichtProjektion");
    ortWInvers_ = GetShaderLocation(weich_, "sichtProjektionInvers");
    ortWAuge_ = GetShaderLocation(weich_, "augPosition");
    ortWTiefe_ = GetShaderLocation(weich_, "tiefeKarte");
    ortWBild_ = GetShaderLocation(weich_, "bildGroesse");
    ortWLicht_ = GetShaderLocation(weich_, "lichtRichtung");
    ortWLichtFarbe_ = GetShaderLocation(weich_, "lichtFarbe");
    ortWHimmel_ = GetShaderLocation(weich_, "himmelFarbe");
    ortWBoden_ = GetShaderLocation(weich_, "bodenFarbe");
    ortWNebel_ = GetShaderLocation(weich_, "nebelFarbe");
    ortWNebelDichte_ = GetShaderLocation(weich_, "nebelDichte");
    ortWWaermebild_ = GetShaderLocation(weich_, "waermebild");
    if (ortWSichtProjektion_ < 0 || ortWInvers_ < 0 || ortWTiefe_ < 0) {
        return scheitere("Im Shader für Rauch und Feuer fehlen erwartete Einstellungen (Uniforms).");
    }
    SetShaderValue(weich_, ortWLicht_, &LICHT_RICHTUNG, SHADER_UNIFORM_VEC3);
    SetShaderValue(weich_, ortWLichtFarbe_, LICHT_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(weich_, ortWHimmel_, HIMMEL_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(weich_, ortWBoden_, BODEN_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(weich_, ortWNebel_, NEBEL_FARBE, SHADER_UNIFORM_VEC3);
    SetShaderValue(weich_, ortWNebelDichte_, &NEBEL_DICHTE, SHADER_UNIFORM_FLOAT);

    // Uniforms: Volumetrische Lichtkegel
    ortKSichtProjektion_ = GetShaderLocation(kegel_, "sichtProjektion");
    ortKInvers_ = GetShaderLocation(kegel_, "sichtProjektionInvers");
    ortKAuge_ = GetShaderLocation(kegel_, "augPosition");
    ortKTiefe_ = GetShaderLocation(kegel_, "tiefeKarte");
    ortKBild_ = GetShaderLocation(kegel_, "bildGroesse");
    if (ortKSichtProjektion_ < 0 || ortKInvers_ < 0 || ortKTiefe_ < 0) {
        return scheitere("Im Shader für Lichtkegel fehlen erwartete Einstellungen (Uniforms).");
    }

    // Uniforms: SSAO, Bloom, Nachbearbeitung
    ortSsaoTiefe_ = GetShaderLocation(ssao_, "tiefeKarte");
    ortSsaoVP_ = GetShaderLocation(ssao_, "sichtProjektion");
    ortSsaoInvVP_ = GetShaderLocation(ssao_, "sichtProjektionInvers");
    ortSsaoAuge_ = GetShaderLocation(ssao_, "augPosition");
    ortSsaoTexel_ = GetShaderLocation(ssao_, "texelGroesse");
    ortSsaoWeichKarte_ = GetShaderLocation(ssaoWeichShader_, "ssaoKarte");
    ortSsaoWeichTiefe_ = GetShaderLocation(ssaoWeichShader_, "tiefeKarte");
    ortSsaoWeichTexel_ = GetShaderLocation(ssaoWeichShader_, "texelGroesse");
    ortSsaoAnwendenKarte_ = GetShaderLocation(ssaoAnwenden_, "ssaoKarte");
    ortBloomRunterQuelle_ = GetShaderLocation(bloomRunter_, "quelle");
    ortBloomRunterTexel_ = GetShaderLocation(bloomRunter_, "texelGroesse");
    ortBloomRunterErstes_ = GetShaderLocation(bloomRunter_, "erstesMal");
    ortBloomHochQuelle_ = GetShaderLocation(bloomHoch_, "quelle");
    ortBloomHochTexel_ = GetShaderLocation(bloomHoch_, "texelGroesse");
    ortNachHdr_ = GetShaderLocation(nachbearbeitung_, "hdrBild");
    ortNachBloom_ = GetShaderLocation(nachbearbeitung_, "bloomBild");
    ortNachBloomStaerke_ = GetShaderLocation(nachbearbeitung_, "bloomStaerke");
    ortNachTonemapping_ = GetShaderLocation(nachbearbeitung_, "tonemapping");
    ortNachHelligkeit_ = GetShaderLocation(nachbearbeitung_, "helligkeit");
    ortHimmelInvVP_ = GetShaderLocation(himmel_, "sichtProjektionInvers");
    ortHimmelLicht_ = GetShaderLocation(himmel_, "lichtRichtung");
    ortHimmelHorizont_ = GetShaderLocation(himmel_, "horizontFarbe");
    ortHimmelZenit_ = GetShaderLocation(himmel_, "zenitFarbe");
    ortHimmelSonne_ = GetShaderLocation(himmel_, "sonneFarbe");
    ortHimmelWolke_ = GetShaderLocation(himmel_, "wolkenFarbe");
    ortHimmelWolkeSchatten_ = GetShaderLocation(himmel_, "wolkenSchatten");
    ortHimmelDeckung_ = GetShaderLocation(himmel_, "wolkenDeckung");
    ortHimmelSonneStaerke_ = GetShaderLocation(himmel_, "sonneStaerke");

    // Die sechs Grundformen an die Grafikkarte schicken.
    formen_[static_cast<int>(Form::Quader)] = GenMeshCube(1.0f, 1.0f, 1.0f);
    formen_[static_cast<int>(Form::Zylinder)] = erzeugeZylinder(16);
    formen_[static_cast<int>(Form::Keil)] = erzeugeKeil();
    formen_[static_cast<int>(Form::Fase)] = erzeugeFase(0.08f);
    formen_[static_cast<int>(Form::Kegel)] = erzeugeKegelForm(16, 0.0f);
    formen_[static_cast<int>(Form::Kegelstumpf)] = erzeugeKegelForm(16, 0.25f);
    for (int f = 0; f < FORM_ANZAHL; ++f) {
        if (formen_[f].vaoId == 0) return scheitere("Eine Grundform konnte nicht an die Grafikkarte geschickt werden.");
    }
    wuerfelWeich_ = GenMeshCube(1.0f, 1.0f, 1.0f);
    if (wuerfelWeich_.vaoId == 0) return scheitere("Der Würfel für Rauch und Feuer konnte nicht angelegt werden.");
    kegelMesh_ = erzeugeKegel(14);
    if (kegelMesh_.vaoId == 0) return scheitere("Der Kegel für Lichtstrahlen konnte nicht angelegt werden.");
    vollbildVao_ = erzeugeVollbildVao();

    if (!erzeugeBildPuffer(fehler)) return false;
    if (!erzeugeSchattenPuffer(fehler)) return false;
    return true;
}

bool Zeichner::aktualisiere(const ZeichnerEinstellung& neu, std::string* fehler) {
    const bool bildNeu = neu.breite != einstellung_.breite || neu.hoehe != einstellung_.hoehe ||
                         neu.kantenglaettung != einstellung_.kantenglaettung ||
                         neu.bildGroesseProzent != einstellung_.bildGroesseProzent;
    const bool schattenNeu = neu.schattenAufloesung != einstellung_.schattenAufloesung;
    einstellung_ = neu;
    if (bildNeu) {
        loescheBildPuffer();
        if (!erzeugeBildPuffer(fehler)) return false;
    }
    if (schattenNeu) {
        loescheSchattenPuffer();
        if (!erzeugeSchattenPuffer(fehler)) return false;
    }
    return true;
}

void Zeichner::beende() {
    loescheVollbildVao(vollbildVao_);
    if (kegelPuffer_) rlUnloadVertexBuffer(kegelPuffer_);
    kegelPuffer_ = 0;
    kegelPlatz_ = 0;
    if (kegelMesh_.vaoId) UnloadMesh(kegelMesh_);
    kegelMesh_ = Mesh{};
    if (weichPuffer_) rlUnloadVertexBuffer(weichPuffer_);
    weichPuffer_ = 0;
    weichPlatz_ = 0;
    if (wuerfelWeich_.vaoId) UnloadMesh(wuerfelWeich_);
    wuerfelWeich_ = Mesh{};
    for (int f = 0; f < FORM_ANZAHL; ++f) {
        if (instanzPuffer_[f]) rlUnloadVertexBuffer(instanzPuffer_[f]);
        instanzPuffer_[f] = 0;
        instanzPlatz_[f] = 0;
        if (formen_[f].vaoId) UnloadMesh(formen_[f]);
        formen_[f] = Mesh{};
    }
    auto gibFrei = [](Shader& s) {
        if (s.id) UnloadShader(s);
        s = Shader{};
    };
    gibFrei(kegel_);
    gibFrei(weich_);
    gibFrei(himmel_);
    gibFrei(nachbearbeitung_);
    gibFrei(bloomHoch_);
    gibFrei(bloomRunter_);
    gibFrei(ssaoAnwenden_);
    gibFrei(ssaoWeichShader_);
    gibFrei(ssao_);
    gibFrei(tiefe_);
    gibFrei(szene_);
    loescheFarbZiel(skinVorschauHdr_);
    loescheFarbZiel(skinBannerHdr_);
    for (auto& [k, v] : skinVorschauen_) loescheFarbZiel(v.srgb);
    skinVorschauen_.clear();
    skinVorschauIds_.clear();
    loescheSchattenPuffer();
    loescheBildPuffer();
}

void Zeichner::aktualisiereSkinVorschauen(const std::vector<SkinVorschauWunsch>& wuensche, float skinZeit,
                                          float skinHitze, float skinStufe) {
    if (!szene_.id || !nachbearbeitung_.id || !vollbildVao_ || wuensche.empty()) return;

    constexpr int SKIN_B = 256;
    constexpr int SKIN_H = 144;
    const float helligkeit = std::clamp(einstellung_.helligkeit, 0.5f, 1.5f);

    std::vector<const SkinVorschauWunsch*> arbeit;
    arbeit.reserve(wuensche.size());
    for (const SkinVorschauWunsch& w : wuensche) {
        const auto it = skinVorschauen_.find(w.id);
        const bool neu = it == skinVorschauen_.end() || it->second.srgb.fbo == 0;
        const bool geaendert = !neu && (it->second.farbe != w.farbe || it->second.art != w.art ||
                                        std::fabs(it->second.helligkeit - helligkeit) > 1.0e-4f);
        if (neu || geaendert || w.animiert) arbeit.push_back(&w);
    }
    if (arbeit.empty()) return;

    // Spieler-Profil: Banner sind breiter (4:1) und werden flach von vorn betrachtet.
    constexpr int BANNER_B = 512;
    constexpr int BANNER_H = 128;
    bool brauchtKachel = false, brauchtBanner = false;
    for (const SkinVorschauWunsch* w : arbeit) (w->banner ? brauchtBanner : brauchtKachel) = true;
    if (brauchtKachel && skinVorschauHdr_.fbo == 0) {
        skinVorschauHdr_ = erzeugeFarbZiel(SKIN_B, SKIN_H, true);
        if (skinVorschauHdr_.fbo == 0) return;
    }
    if (brauchtBanner && skinBannerHdr_.fbo == 0) {
        skinBannerHdr_ = erzeugeFarbZiel(BANNER_B, BANNER_H, true);
        if (skinBannerHdr_.fbo == 0) return;
    }

    rlDrawRenderBatchActive();

    // Eine echte 3D-Waffen-Fläche (Seitenfläche +X im Waffenraum: Z waagerecht, Y senkrecht, Maßstab 1:1 in Metern),
    // leicht geneigt und perspektivisch betrachtet, damit Gold/Chrom/Diamant/Titan/Stahl ihren echten Glanz zeigen.
    const Vector3 kamPos{0.185f, -0.024f, -0.018f};
    const Matrix ansicht = MatrixLookAt(kamPos, Vector3{0.01f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f});
    const Matrix proj = MatrixPerspective(40.0f * DEG2RAD, static_cast<float>(SKIN_B) / static_cast<float>(SKIN_H), 0.02f, 5.0f);
    const Matrix sichtProjektion = MatrixMultiply(ansicht, proj);
    // Banner: dieselbe Fläche fast frontal, so nah, dass ein Ausschnitt von etwa 28 x 7 cm das Bild füllt
    // (gleiche Musterdichte wie auf der Waffe); die Platte dafür ist größer als der Ausschnitt.
    const Vector3 bannerKamPos{0.185f, -0.010f, -0.008f};
    const Matrix bannerAnsicht = MatrixLookAt(bannerKamPos, Vector3{0.01f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f});
    const Matrix bannerProj =
        MatrixPerspective(22.6f * DEG2RAD, static_cast<float>(BANNER_B) / static_cast<float>(BANNER_H), 0.02f, 5.0f);
    const Matrix bannerSichtProjektion = MatrixMultiply(bannerAnsicht, bannerProj);
    const Matrix schattenAus = MatrixTranslate(100.0f, 100.0f, 100.0f);

    const Vector3 lichtRicht = Vector3Normalize(Vector3{-0.76f, -0.54f, 0.36f});
    const float lichtFarbe[3] = {0.78f, 0.76f, 0.72f};
    const float himmelFarbe[3] = {0.30f, 0.33f, 0.38f};
    const float bodenFarbe[3] = {0.13f, 0.12f, 0.11f};
    const float nebelFarbe[3] = {0.0f, 0.0f, 0.0f};
    const float nullFloat = 0.0f;
    const float einsFloat = 1.0f;
    const Vector3 nullVec{0.0f, 0.0f, 0.0f};
    const Vector3 vorVec{0.0f, 0.0f, 1.0f};

    // Ein dezentes Werkstatt-Streiflicht für plastischen Metall- & Polymer-Glanz ohne Überbelichtung.
    BildEffekte studioEffekte;
    studioEffekte.lichterAnzahl = 1;
    studioEffekte.lichter[0].ort = {0.26f, 0.12f, 0.14f};
    studioEffekte.lichter[0].farbe[0] = 0.36f;
    studioEffekte.lichter[0].farbe[1] = 0.33f;
    studioEffekte.lichter[0].farbe[2] = 0.28f;
    studioEffekte.lichter[0].radius = 1.8f;

    const Matrix ident = MatrixIdentity();
    const float sHitze = std::clamp(skinHitze, 0.0f, 1.0f);
    const float sStufe = std::clamp(skinStufe, 0.0f, 1.0f);
    const Mat4 plattenLage = skalierung({0.02f, 0.16f, 0.28f});
    const Mat4 bannerLage = skalierung({0.02f, 0.30f, 0.90f});
    std::vector<Instanz> einzel(1);

    mischenAusOhneTiefe();
    rlEnableBackfaceCulling();
    rlSetCullFace(RL_CULL_FACE_BACK);

    for (const SkinVorschauWunsch* w : arbeit) {
        // Kachel (256x144) oder Banner (512x128): eigenes Ziel, eigene Kamera, sonst derselbe Weg.
        const int zielB = w->banner ? BANNER_B : SKIN_B;
        const int zielH = w->banner ? BANNER_H : SKIN_H;
        const FarbZiel& hdr = w->banner ? skinBannerHdr_ : skinVorschauHdr_;
        const Matrix& sichtProjektionJetzt = w->banner ? bannerSichtProjektion : sichtProjektion;
        const Vector3& kamPosJetzt = w->banner ? bannerKamPos : kamPos;
        SkinVorschauZiel& ziel = skinVorschauen_[w->id];
        if (ziel.srgb.fbo == 0) {
            ziel.srgb = erzeugeFarbZiel(zielB, zielH, false);
            if (ziel.srgb.fbo == 0) continue;
            skinVorschauIds_[w->id] = ziel.srgb.textur;
        }
        ziel.farbe = w->farbe;
        ziel.art = w->art;
        ziel.helligkeit = helligkeit;

        // 1. Echter szene.fs-Durchgang ins HDR-Zwischenziel.
        einzel[0] = macheInstanz(w->banner ? bannerLage : plattenLage, w->farbe, w->art, Form::Quader);
        ladeInstanzen(einzel, 0);

        bindeFbo(hdr.fbo, zielB, zielH);
        rlEnableShader(szene_.id);
        rlSetUniform(ortLichtRichtung_, &lichtRicht, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortLichtFarbe_, lichtFarbe, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortHimmel_, himmelFarbe, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortBoden_, bodenFarbe, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortNebelFarbe_, nebelFarbe, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortNebelDichte_, &nullFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniformMatrix(ortSichtProjektion_, sichtProjektionJetzt);
        rlSetUniformMatrix(ortLichtVP_, schattenAus);
        rlSetUniformMatrix(ortLichtVPFern_, schattenAus);
        if (ortFernSchattenAn_ >= 0) rlSetUniform(ortFernSchattenAn_, &nullFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(ortAuge_, &kamPosJetzt, RL_SHADER_UNIFORM_VEC3, 1);

        rlActiveTextureSlot(SCHATTEN_TEXTUR_PLATZ);
        rlEnableTexture(schattenTiefe_[0]);
        int platzNah = SCHATTEN_TEXTUR_PLATZ;
        rlSetUniform(ortSchattenKarte_, &platzNah, RL_SHADER_UNIFORM_INT, 1);
        if (ortSchattenKarteFern_ >= 0) {
            rlActiveTextureSlot(SCHATTEN_FERN_PLATZ);
            rlEnableTexture(schattenTiefe_[1]);
            int platzFern = SCHATTEN_FERN_PLATZ;
            rlSetUniform(ortSchattenKarteFern_, &platzFern, RL_SHADER_UNIFORM_INT, 1);
        }

        rlSetUniform(ortWaermebild_, &nullFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(ortLampeOrt_, &nullVec, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortLampeRichtung_, &vorVec, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(ortLampeStaerke_, &nullFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        ladePunktLichter(&studioEffekte, true);
        ladeGegnerLampen(nullptr, false);
        if (ortWaffenMusterAn_ >= 0) rlSetUniform(ortWaffenMusterAn_, &einsFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortWaffenInvers_ >= 0) rlSetUniformMatrix(ortWaffenInvers_, ident);
        if (ortSkinZeit_ >= 0) rlSetUniform(ortSkinZeit_, &skinZeit, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortSkinHitze_ >= 0) rlSetUniform(ortSkinHitze_, &sHitze, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortSkinStufe_ >= 0) rlSetUniform(ortSkinStufe_, &sStufe, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortSkinZielen_ >= 0) rlSetUniform(ortSkinZielen_, &nullFloat, RL_SHADER_UNIFORM_FLOAT, 1);

        zeichneInstanzen(false);
        rlDisableShader();

        // 2. Identisches ACES-Tone-Mapping & Gamma (nachbearbeitung.fs) ins fertige sRGB-Kachelbild.
        bindeFbo(ziel.srgb.fbo, zielB, zielH);
        rlEnableShader(nachbearbeitung_.id);
        int platzA = POST_TEXTUR_A;
        int platzB = POST_TEXTUR_B;
        rlActiveTextureSlot(POST_TEXTUR_A);
        rlEnableTexture(hdr.textur);
        rlSetUniform(ortNachHdr_, &platzA, RL_SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(POST_TEXTUR_B);
        rlEnableTexture(hdr.textur);
        rlSetUniform(ortNachBloom_, &platzB, RL_SHADER_UNIFORM_INT, 1);
        rlSetUniform(ortNachBloomStaerke_, &nullFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(ortNachTonemapping_, &einsFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(ortNachHelligkeit_, &helligkeit, RL_SHADER_UNIFORM_FLOAT, 1);
        zeichneVollbildDreieck(vollbildVao_);
        rlDisableShader();
    }

    rlActiveTextureSlot(POST_TEXTUR_B);
    rlDisableTexture();
    rlActiveTextureSlot(POST_TEXTUR_A);
    rlDisableTexture();
    rlActiveTextureSlot(SCHATTEN_FERN_PLATZ);
    rlDisableTexture();
    rlActiveTextureSlot(SCHATTEN_TEXTUR_PLATZ);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableFramebuffer();
    mischenNormalMitTiefe();
}

void Zeichner::ladeInstanzen(const std::vector<Instanz>& instanzen, int ohneSchatten) {
    const int anzahl = static_cast<int>(instanzen.size());
    letzteInstanzen_ = anzahl;
    const int schattenEnde = std::max(0, anzahl - std::clamp(ohneSchatten, 0, anzahl));

    for (int f = 0; f < FORM_ANZAHL; ++f) {
        gruppen_[f].clear();
        schattenAnzahl_[f] = 0;
        gesamtAnzahl_[f] = 0;
    }
    if (anzahl == 0) return;

    auto fuegeHinzu = [&](int i) {
        const Instanz& inst = instanzen[static_cast<std::size_t>(i)];
        const int f = std::clamp(static_cast<int>(inst.form), 0, FORM_ANZAHL - 1);
        GpuInstanz g;
        std::memcpy(g.lage, inst.lage, sizeof g.lage);
        std::memcpy(g.farbe, inst.farbe, sizeof g.farbe);
        gruppen_[f].push_back(g);
    };
    for (int i = 0; i < schattenEnde; ++i) fuegeHinzu(i);
    for (int f = 0; f < FORM_ANZAHL; ++f) schattenAnzahl_[f] = static_cast<int>(gruppen_[f].size());
    for (int i = schattenEnde; i < anzahl; ++i) fuegeHinzu(i);
    for (int f = 0; f < FORM_ANZAHL; ++f) {
        const int n = static_cast<int>(gruppen_[f].size());
        gesamtAnzahl_[f] = n;
        if (n == 0) continue;

        if (instanzPuffer_[f] == 0) {
            instanzPlatz_[f] = std::max(n + n / 2 + 64, 128);
            instanzPuffer_[f] = rlLoadVertexBuffer(nullptr, instanzPlatz_[f] * static_cast<int>(sizeof(GpuInstanz)), true);

            rlEnableVertexArray(formen_[f].vaoId);
            rlEnableVertexBuffer(instanzPuffer_[f]);
            const int schritt = static_cast<int>(sizeof(GpuInstanz));
            for (unsigned int spalte = 0; spalte < 4; ++spalte) {
                rlEnableVertexAttribute(PLATZ_LAGE + spalte);
                rlSetVertexAttribute(PLATZ_LAGE + spalte, 4, RL_FLOAT, false, schritt,
                                     static_cast<int>(spalte * 4 * sizeof(float)));
                rlSetVertexAttributeDivisor(PLATZ_LAGE + spalte, 1);
            }
            rlEnableVertexAttribute(PLATZ_FARBE);
            rlSetVertexAttribute(PLATZ_FARBE, 4, RL_FLOAT, false, schritt, static_cast<int>(16 * sizeof(float)));
            rlSetVertexAttributeDivisor(PLATZ_FARBE, 1);
            rlDisableVertexBuffer();
            rlDisableVertexArray();
        } else if (n > instanzPlatz_[f]) {
            instanzPlatz_[f] = n + n / 2 + 64;
        }
        ladePufferMitOrphaning(instanzPuffer_[f], instanzPlatz_[f] * static_cast<int>(sizeof(GpuInstanz)),
                               gruppen_[f].data(), n * static_cast<int>(sizeof(GpuInstanz)));
    }
}

void Zeichner::zeichneInstanzen(bool nurSchatten) {
    for (int f = 0; f < FORM_ANZAHL; ++f) {
        const int n = nurSchatten ? schattenAnzahl_[f] : gesamtAnzahl_[f];
        if (n <= 0) continue;
        rlEnableVertexArray(formen_[f].vaoId);
        rlDrawVertexArrayElementsInstanced(0, formen_[f].triangleCount * 3, nullptr, n);
        rlDisableVertexArray();
    }
}

void Zeichner::ladePunktLichter(const BildEffekte* effekte, bool erlaubt) {
    int n = (erlaubt && effekte) ? std::clamp(effekte->lichterAnzahl, 0, MAX_LICHTER) : 0;
    letzteLichter_ = n;
    if (ortLichterAnzahl_ >= 0) rlSetUniform(ortLichterAnzahl_, &n, RL_SHADER_UNIFORM_INT, 1);
    if (n <= 0) return;
    float ortRadius[MAX_LICHTER * 4] = {};
    float farbe[MAX_LICHTER * 4] = {};
    for (int i = 0; i < n; ++i) {
        const PunktLicht& l = effekte->lichter[i];
        ortRadius[i * 4 + 0] = l.ort.x;
        ortRadius[i * 4 + 1] = l.ort.y;
        ortRadius[i * 4 + 2] = l.ort.z;
        ortRadius[i * 4 + 3] = std::max(l.radius, 0.1f);
        farbe[i * 4 + 0] = l.farbe[0];
        farbe[i * 4 + 1] = l.farbe[1];
        farbe[i * 4 + 2] = l.farbe[2];
        farbe[i * 4 + 3] = 1.0f;
    }
    if (ortLichtOrtRadius_ >= 0) rlSetUniform(ortLichtOrtRadius_, ortRadius, RL_SHADER_UNIFORM_VEC4, n);
    if (ortLichtFarbePunkt_ >= 0) rlSetUniform(ortLichtFarbePunkt_, farbe, RL_SHADER_UNIFORM_VEC4, n);
}

void Zeichner::ladeGegnerLampen(const BildEffekte* effekte, bool erlaubt) {
    int n = (erlaubt && effekte) ? std::clamp(effekte->gegnerLampenAnzahl, 0, MAX_GEGNER_LAMPEN) : 0;
    if (ortGegnerLampenAnzahl_ >= 0) rlSetUniform(ortGegnerLampenAnzahl_, &n, RL_SHADER_UNIFORM_INT, 1);
    if (n <= 0) return;
    float ortWeite[MAX_GEGNER_LAMPEN * 4] = {};
    float richtStaerke[MAX_GEGNER_LAMPEN * 4] = {};
    float farbeRand[MAX_GEGNER_LAMPEN * 4] = {};
    for (int i = 0; i < n; ++i) {
        const GegnerLampe& g = effekte->gegnerLampen[i];
        const Vec3 dir = normiert(g.richtung);
        ortWeite[i * 4 + 0] = g.ort.x;
        ortWeite[i * 4 + 1] = g.ort.y;
        ortWeite[i * 4 + 2] = g.ort.z;
        ortWeite[i * 4 + 3] = std::max(g.weite, 1.0f);
        richtStaerke[i * 4 + 0] = dir.x;
        richtStaerke[i * 4 + 1] = dir.y;
        richtStaerke[i * 4 + 2] = dir.z;
        richtStaerke[i * 4 + 3] = std::max(g.staerke, 0.0f);
        farbeRand[i * 4 + 0] = g.farbe[0];
        farbeRand[i * 4 + 1] = g.farbe[1];
        farbeRand[i * 4 + 2] = g.farbe[2];
        farbeRand[i * 4 + 3] = std::clamp(g.randCos, 0.50f, 0.98f);
    }
    if (ortGegnerLampeOrtWeite_ >= 0) rlSetUniform(ortGegnerLampeOrtWeite_, ortWeite, RL_SHADER_UNIFORM_VEC4, n);
    if (ortGegnerLampeRichtStaerke_ >= 0) rlSetUniform(ortGegnerLampeRichtStaerke_, richtStaerke, RL_SHADER_UNIFORM_VEC4, n);
    if (ortGegnerLampeFarbe_ >= 0) rlSetUniform(ortGegnerLampeFarbe_, farbeRand, RL_SHADER_UNIFORM_VEC4, n);
}

void Zeichner::berechneUndWendeSsaoAn(const KameraDaten& kamera, const Matrix& sichtProjektion) {
    rlDrawRenderBatchActive();
    mischenAusOhneTiefe();

    // 1. SSAO in halber 3D-Auflösung berechnen.
    bindeFbo(ssaoRoh_.fbo, ssaoRoh_.breite, ssaoRoh_.hoehe);
    rlEnableShader(ssao_.id);
    rlSetUniformMatrix(ortSsaoVP_, sichtProjektion);
    rlSetUniformMatrix(ortSsaoInvVP_, MatrixInvert(sichtProjektion));
    const Vector3 auge = zuRaylib(kamera.auge);
    rlSetUniform(ortSsaoAuge_, &auge, RL_SHADER_UNIFORM_VEC3, 1);
    const float texelTiefe[2] = {1.0f / static_cast<float>(tiefeKopie_.breite), 1.0f / static_cast<float>(tiefeKopie_.hoehe)};
    rlSetUniform(ortSsaoTexel_, texelTiefe, RL_SHADER_UNIFORM_VEC2, 1);
    rlActiveTextureSlot(TIEFE_TEXTUR_PLATZ);
    rlEnableTexture(tiefeKopie_.textur);
    int platzTiefe = TIEFE_TEXTUR_PLATZ;
    rlSetUniform(ortSsaoTiefe_, &platzTiefe, RL_SHADER_UNIFORM_INT, 1);
    zeichneVollbildDreieck(vollbildVao_);

    // 2. Kantenbewusst weichzeichnen.
    bindeFbo(ssaoWeich_.fbo, ssaoWeich_.breite, ssaoWeich_.hoehe);
    rlEnableShader(ssaoWeichShader_.id);
    const float texelSsao[2] = {1.0f / static_cast<float>(ssaoRoh_.breite), 1.0f / static_cast<float>(ssaoRoh_.hoehe)};
    rlSetUniform(ortSsaoWeichTexel_, texelSsao, RL_SHADER_UNIFORM_VEC2, 1);
    rlActiveTextureSlot(POST_TEXTUR_A);
    rlEnableTexture(ssaoRoh_.textur);
    int platzA = POST_TEXTUR_A;
    rlSetUniform(ortSsaoWeichKarte_, &platzA, RL_SHADER_UNIFORM_INT, 1);
    rlSetUniform(ortSsaoWeichTiefe_, &platzTiefe, RL_SHADER_UNIFORM_INT, 1);
    zeichneVollbildDreieck(vollbildVao_);

    // 3. Multiplikativ auf die bereits gezeichnete Welt in msaa_ anwenden (vor Rauch und Waffe).
    bindeFbo(msaa_.fbo, breite3d_, hoehe3d_);
    mischenMultiplikativOhneTiefe();
    rlEnableShader(ssaoAnwenden_.id);
    rlActiveTextureSlot(POST_TEXTUR_A);
    rlEnableTexture(ssaoWeich_.textur);
    rlSetUniform(ortSsaoAnwendenKarte_, &platzA, RL_SHADER_UNIFORM_INT, 1);
    zeichneVollbildDreieck(vollbildVao_);

    rlActiveTextureSlot(POST_TEXTUR_A);
    rlDisableTexture();
    rlActiveTextureSlot(TIEFE_TEXTUR_PLATZ);
    rlDisableTexture();
    rlDisableShader();
    mischenNormalMitTiefe();
}

void Zeichner::berechneBloom() {
    mischenAusOhneTiefe();

    // Herunterrechnen: hdrBild_ -> bloom_[0] (mit Schwelle) -> bloom_[1] -> ... -> bloom_[BLOOM_STUFEN-1]
    rlEnableShader(bloomRunter_.id);
    int platzA = POST_TEXTUR_A;
    rlSetUniform(ortBloomRunterQuelle_, &platzA, RL_SHADER_UNIFORM_INT, 1);
    unsigned int quelleTex = hdrBild_.textur;
    int quelleB = hdrBild_.breite, quelleH = hdrBild_.hoehe;
    for (int i = 0; i < BLOOM_STUFEN; ++i) {
        bindeFbo(bloom_[i].fbo, bloom_[i].breite, bloom_[i].hoehe);
        const float texel[2] = {1.0f / static_cast<float>(quelleB), 1.0f / static_cast<float>(quelleH)};
        rlSetUniform(ortBloomRunterTexel_, texel, RL_SHADER_UNIFORM_VEC2, 1);
        const float erstes = (i == 0) ? 1.0f : 0.0f;
        rlSetUniform(ortBloomRunterErstes_, &erstes, RL_SHADER_UNIFORM_FLOAT, 1);
        rlActiveTextureSlot(POST_TEXTUR_A);
        rlEnableTexture(quelleTex);
        zeichneVollbildDreieck(vollbildVao_);
        quelleTex = bloom_[i].textur;
        quelleB = bloom_[i].breite;
        quelleH = bloom_[i].hoehe;
    }

    // Hochrechnen (additiv): bloom_[BLOOM_STUFEN-1] -> ... -> bloom_[0]
    mischenAdditivOhneTiefe();
    rlEnableShader(bloomHoch_.id);
    rlSetUniform(ortBloomHochQuelle_, &platzA, RL_SHADER_UNIFORM_INT, 1);
    for (int i = BLOOM_STUFEN - 1; i > 0; --i) {
        bindeFbo(bloom_[i - 1].fbo, bloom_[i - 1].breite, bloom_[i - 1].hoehe);
        const float texel[2] = {1.0f / static_cast<float>(bloom_[i].breite), 1.0f / static_cast<float>(bloom_[i].hoehe)};
        rlSetUniform(ortBloomHochTexel_, texel, RL_SHADER_UNIFORM_VEC2, 1);
        rlActiveTextureSlot(POST_TEXTUR_A);
        rlEnableTexture(bloom_[i].textur);
        zeichneVollbildDreieck(vollbildVao_);
    }

    rlActiveTextureSlot(POST_TEXTUR_A);
    rlDisableTexture();
    rlDisableShader();
}

void Zeichner::fuehreNachbearbeitungAus(bool waermebild) {
    bindeFbo(fertig_.id, einstellung_.breite, einstellung_.hoehe);
    mischenAusOhneTiefe();
    rlEnableShader(nachbearbeitung_.id);

    int platzA = POST_TEXTUR_A;
    int platzB = POST_TEXTUR_B;
    rlActiveTextureSlot(POST_TEXTUR_A);
    rlEnableTexture(hdrBild_.textur);
    rlSetUniform(ortNachHdr_, &platzA, RL_SHADER_UNIFORM_INT, 1);

    rlActiveTextureSlot(POST_TEXTUR_B);
    rlEnableTexture(bloom_[0].textur);
    rlSetUniform(ortNachBloom_, &platzB, RL_SHADER_UNIFORM_INT, 1);

    const float bloomStaerke = (einstellung_.bildeffekte && !waermebild) ? 0.22f : 0.0f;
    const float tm = waermebild ? 0.0f : 1.0f;
    const float helligkeit = std::clamp(einstellung_.helligkeit, 0.5f, 1.5f);
    rlSetUniform(ortNachBloomStaerke_, &bloomStaerke, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(ortNachTonemapping_, &tm, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(ortNachHelligkeit_, &helligkeit, RL_SHADER_UNIFORM_FLOAT, 1);

    zeichneVollbildDreieck(vollbildVao_);

    rlActiveTextureSlot(POST_TEXTUR_B);
    rlDisableTexture();
    rlActiveTextureSlot(POST_TEXTUR_A);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableShader();
    mischenNormalOhneTiefe();
    rlDisableFramebuffer();
}

void Zeichner::zeichneWeich(const std::vector<WeichesTeilchen>& weich, const KameraDaten& kamera,
                            const Matrix& sichtProjektion, bool waermebild) {
    const int anzahl = static_cast<int>(weich.size());
    letzteWeiche_ = anzahl;
    if (anzahl == 0) return;
    rlDrawRenderBatchActive();

    weichReihenfolge_.clear();
    weichReihenfolge_.reserve(weich.size());
    for (int i = 0; i < anzahl; ++i) {
        const float* m = weich[static_cast<std::size_t>(i)].lage;
        const Vec3 d{m[12] - kamera.auge.x, m[13] - kamera.auge.y, m[14] - kamera.auge.z};
        weichReihenfolge_.push_back({-skalar(d, d), i});
    }
    std::sort(weichReihenfolge_.begin(), weichReihenfolge_.end());
    weichSortiert_.resize(weich.size());
    for (int i = 0; i < anzahl; ++i) {
        weichSortiert_[static_cast<std::size_t>(i)] =
            weich[static_cast<std::size_t>(weichReihenfolge_[static_cast<std::size_t>(i)].second)];
    }

    if (weichPuffer_ == 0) {
        weichPlatz_ = std::max(anzahl + anzahl / 2 + 64, 64);
        weichPuffer_ = rlLoadVertexBuffer(nullptr, weichPlatz_ * static_cast<int>(sizeof(WeichesTeilchen)), true);
        rlEnableVertexArray(wuerfelWeich_.vaoId);
        rlEnableVertexBuffer(weichPuffer_);
        const int schritt = static_cast<int>(sizeof(WeichesTeilchen));
        for (unsigned int spalte = 0; spalte < 4; ++spalte) {
            rlEnableVertexAttribute(PLATZ_LAGE + spalte);
            rlSetVertexAttribute(PLATZ_LAGE + spalte, 4, RL_FLOAT, false, schritt, static_cast<int>(spalte * 4 * sizeof(float)));
            rlSetVertexAttributeDivisor(PLATZ_LAGE + spalte, 1);
        }
        rlEnableVertexAttribute(PLATZ_FARBE);
        rlSetVertexAttribute(PLATZ_FARBE, 4, RL_FLOAT, false, schritt, static_cast<int>(16 * sizeof(float)));
        rlSetVertexAttributeDivisor(PLATZ_FARBE, 1);
        rlEnableVertexAttribute(PLATZ_EXTRA);
        rlSetVertexAttribute(PLATZ_EXTRA, 4, RL_FLOAT, false, schritt, static_cast<int>(20 * sizeof(float)));
        rlSetVertexAttributeDivisor(PLATZ_EXTRA, 1);
        rlEnableVertexAttribute(PLATZ_ZUSATZ);
        rlSetVertexAttribute(PLATZ_ZUSATZ, 4, RL_FLOAT, false, schritt, static_cast<int>(24 * sizeof(float)));
        rlSetVertexAttributeDivisor(PLATZ_ZUSATZ, 1);
        rlDisableVertexBuffer();
        rlDisableVertexArray();
    } else if (anzahl > weichPlatz_) {
        weichPlatz_ = anzahl + anzahl / 2 + 64;
    }
    ladePufferMitOrphaning(weichPuffer_, weichPlatz_ * static_cast<int>(sizeof(WeichesTeilchen)),
                           weichSortiert_.data(), anzahl * static_cast<int>(sizeof(WeichesTeilchen)));

    rlEnableShader(weich_.id);
    rlSetUniformMatrix(ortWSichtProjektion_, sichtProjektion);
    rlSetUniformMatrix(ortWInvers_, MatrixInvert(sichtProjektion));
    const Vector3 auge = zuRaylib(kamera.auge);
    rlSetUniform(ortWAuge_, &auge, RL_SHADER_UNIFORM_VEC3, 1);
    const float wb = waermebild ? 1.0f : 0.0f;
    rlSetUniform(ortWWaermebild_, &wb, RL_SHADER_UNIFORM_FLOAT, 1);
    rlActiveTextureSlot(TIEFE_TEXTUR_PLATZ);
    rlEnableTexture(tiefeKopie_.textur);
    int platz = TIEFE_TEXTUR_PLATZ;
    rlSetUniform(ortWTiefe_, &platz, RL_SHADER_UNIFORM_INT, 1);

    weichMischenAn();
    rlSetCullFace(RL_CULL_FACE_FRONT);
    rlEnableVertexArray(wuerfelWeich_.vaoId);
    rlDrawVertexArrayElementsInstanced(0, wuerfelWeich_.triangleCount * 3, nullptr, anzahl);
    rlDisableVertexArray();
    rlSetCullFace(RL_CULL_FACE_BACK);
    weichMischenAus();

    rlActiveTextureSlot(TIEFE_TEXTUR_PLATZ);
    rlDisableTexture();
    rlActiveTextureSlot(SCHATTEN_TEXTUR_PLATZ);
    rlDisableShader();
}

void Zeichner::zeichneKegel(const BildEffekte& effekte, const KameraDaten& kamera, const Matrix& sichtProjektion) {
    const int anzahl = std::clamp(effekte.lichtKegelAnzahl, 0, MAX_LICHT_KEGEL);
    if (anzahl <= 0 || !kegel_.id || !kegelMesh_.vaoId) return;
    rlDrawRenderBatchActive();

    if (kegelPuffer_ == 0) {
        kegelPlatz_ = std::max(anzahl, MAX_LICHT_KEGEL);
        kegelPuffer_ = rlLoadVertexBuffer(nullptr, kegelPlatz_ * static_cast<int>(sizeof(LichtKegel)), true);
        rlEnableVertexArray(kegelMesh_.vaoId);
        rlEnableVertexBuffer(kegelPuffer_);
        const int schritt = static_cast<int>(sizeof(LichtKegel));
        for (unsigned int spalte = 0; spalte < 4; ++spalte) {
            rlEnableVertexAttribute(PLATZ_LAGE + spalte);
            rlSetVertexAttribute(PLATZ_LAGE + spalte, 4, RL_FLOAT, false, schritt, static_cast<int>(spalte * 4 * sizeof(float)));
            rlSetVertexAttributeDivisor(PLATZ_LAGE + spalte, 1);
        }
        rlEnableVertexAttribute(PLATZ_FARBE);
        rlSetVertexAttribute(PLATZ_FARBE, 4, RL_FLOAT, false, schritt, static_cast<int>(16 * sizeof(float)));
        rlSetVertexAttributeDivisor(PLATZ_FARBE, 1);
        rlDisableVertexBuffer();
        rlDisableVertexArray();
    } else if (anzahl > kegelPlatz_) {
        kegelPlatz_ = anzahl;
    }
    ladePufferMitOrphaning(kegelPuffer_, kegelPlatz_ * static_cast<int>(sizeof(LichtKegel)),
                           effekte.lichtKegel, anzahl * static_cast<int>(sizeof(LichtKegel)));

    rlEnableShader(kegel_.id);
    rlSetUniformMatrix(ortKSichtProjektion_, sichtProjektion);
    rlSetUniformMatrix(ortKInvers_, MatrixInvert(sichtProjektion));
    const Vector3 auge = zuRaylib(kamera.auge);
    rlSetUniform(ortKAuge_, &auge, RL_SHADER_UNIFORM_VEC3, 1);
    rlActiveTextureSlot(TIEFE_TEXTUR_PLATZ);
    rlEnableTexture(tiefeKopie_.textur);
    int platz = TIEFE_TEXTUR_PLATZ;
    rlSetUniform(ortKTiefe_, &platz, RL_SHADER_UNIFORM_INT, 1);

    // Additiv (GL_ONE, GL_ONE), Tiefentest AN, Tiefenschreiben AUS, zweiseitig.
    mischenAdditivOhneTiefe();
    rlEnableDepthTest();
    rlDisableBackfaceCulling();
    rlEnableVertexArray(kegelMesh_.vaoId);
    rlDrawVertexArrayElementsInstanced(0, kegelMesh_.triangleCount * 3, nullptr, anzahl);
    rlDisableVertexArray();
    rlEnableBackfaceCulling();
    mischenNormalMitTiefe();

    rlActiveTextureSlot(TIEFE_TEXTUR_PLATZ);
    rlDisableTexture();
    rlActiveTextureSlot(SCHATTEN_TEXTUR_PLATZ);
    rlDisableShader();
}

void Zeichner::zeichneHimmel(const Matrix& sichtProjektion, const Stimmung& s) {
    mischenAusOhneTiefe();
    rlEnableShader(himmel_.id);
    rlSetUniformMatrix(ortHimmelInvVP_, MatrixInvert(sichtProjektion));
    const Vector3 licht = Vector3Normalize(zuRaylib(s.lichtRichtung));
    rlSetUniform(ortHimmelLicht_, &licht, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmelHorizont_, s.nebelFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmelZenit_, s.zenitFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmelSonne_, s.sonneFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmelWolke_, s.wolkenFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmelWolkeSchatten_, s.wolkenSchatten, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmelDeckung_, &s.wolkenDeckung, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(ortHimmelSonneStaerke_, &s.sonneStaerke, RL_SHADER_UNIFORM_FLOAT, 1);
    zeichneVollbildDreieck(vollbildVao_);
    rlDisableShader();
    mischenNormalMitTiefe();
}

void Zeichner::beginneBild(const KameraDaten& kamera, const std::vector<Instanz>& instanzen, Vec3 schattenMitte,
                           float schattenRadius, const std::vector<Instanz>* nah, float nahSichtfeldGrad,
                           const BildEffekte* effekte, const std::vector<WeichesTeilchen>* weich,
                           const Stimmung* stimmung) {
    rlDrawRenderBatchActive();
    letzteWeiche_ = 0;
    letzteLichter_ = 0;
    const Stimmung s = stimmung ? *stimmung : stimmungStandard();
    const Vector3 lichtVec = Vector3Normalize(zuRaylib(s.lichtRichtung));
    const int ohneSchatten = effekte ? effekte->ohneSchatten : 0;
    ladeInstanzen(instanzen, ohneSchatten);
    const int anzahlWelt = static_cast<int>(instanzen.size());

    const KameraAchsen achsen = kameraAchsen(kamera);
    const bool mitFern = einstellung_.fernSchatten && schattenRadius > 5.0f;
    const float nahRadius = mitFern ? std::min(schattenRadius, 24.0f) : schattenRadius;
    Vec3 nahMitte = schattenMitte;
    if (mitFern) {
        Vec3 vornXZ{achsen.vorn.x, 0.0f, achsen.vorn.z};
        const float l = laenge(vornXZ);
        if (l > 0.01f) vornXZ = vornXZ * (1.0f / l);
        nahMitte = {kamera.auge.x + vornXZ.x * (nahRadius * 0.45f), 0.0f, kamera.auge.z + vornXZ.z * (nahRadius * 0.45f)};
    }
    const Matrix lichtVPNah = berechneLichtVP(nahMitte, nahRadius, schattenGroesse_[0], s.lichtRichtung);
    const float fernRadius = std::max(schattenRadius * 2.8f, 95.0f);
    const Matrix lichtVPFern = mitFern ? berechneLichtVP(schattenMitte, fernRadius, schattenGroesse_[1], s.lichtRichtung) : lichtVPNah;

    // --- Durchgang 1: Schattenkarten (Nah + optional Fern) -------------------
    auto zeichneSchattenKarte = [&](int k, const Matrix& vp) {
        rlEnableFramebuffer(schattenFbo_[k]);
        rlViewport(0, 0, schattenGroesse_[k], schattenGroesse_[k]);
        rlEnableDepthTest();
        rlEnableDepthMask();
        rlClearScreenBuffers();
        rlEnableShader(tiefe_.id);
        rlSetUniformMatrix(ortTiefeLichtVP_, vp);
        schattenVersatzAn();
        zeichneInstanzen(true);
        schattenVersatzAus();
        rlDisableShader();
        rlDisableFramebuffer();
    };
    zeichneSchattenKarte(0, lichtVPNah);
    if (mitFern) zeichneSchattenKarte(1, lichtVPFern);

    // --- Durchgang 2: Welt in das HDR-Zeichenziel mit Kantenglättung ---------
    const bool waermebild = effekte && effekte->waermebild;
    RenderTexture2D ziel{};
    ziel.id = msaa_.fbo;
    ziel.texture.width = breite3d_;
    ziel.texture.height = hoehe3d_;
    BeginTextureMode(ziel);
    if (waermebild) loescheFarbeUndTiefeLinear(0.035f, 0.035f, 0.035f);
    else loescheFarbeUndTiefeLinear(s.nebelFarbe[0], s.nebelFarbe[1], s.nebelFarbe[2]);

    Camera3D kam{};
    kam.position = zuRaylib(kamera.auge);
    kam.target = Vector3Add(kam.position, zuRaylib(achsen.vorn));
    kam.up = zuRaylib(achsen.oben);
    kam.fovy = kamera.sichtfeldGrad;
    kam.projection = CAMERA_PERSPECTIVE;

    rlSetClipPlanes(0.08, 600.0);
    BeginMode3D(kam);
    const Matrix sichtProjektion = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());

    // Prozeduraler Himmel (Verlauf, Sonne, Wolken) hinter der Welt.
    if (s.himmelShader && !waermebild && schattenRadius > 5.0f) {
        zeichneHimmel(sichtProjektion, s);
    }

    rlEnableShader(szene_.id);
    rlSetUniform(ortLichtRichtung_, &lichtVec, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortLichtFarbe_, s.lichtFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortHimmel_, s.himmelFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortBoden_, s.bodenFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortNebelFarbe_, s.nebelFarbe, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortNebelDichte_, &s.nebelDichte, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniformMatrix(ortSichtProjektion_, sichtProjektion);
    rlSetUniformMatrix(ortLichtVP_, lichtVPNah);
    rlSetUniformMatrix(ortLichtVPFern_, lichtVPFern);
    const float fernAn = mitFern ? 1.0f : 0.0f;
    if (ortFernSchattenAn_ >= 0) rlSetUniform(ortFernSchattenAn_, &fernAn, RL_SHADER_UNIFORM_FLOAT, 1);
    const float weltTexelNah = 2.0f * nahRadius / static_cast<float>(std::max(schattenGroesse_[0], 1));
    const float weltTexelFern = 2.0f * fernRadius / static_cast<float>(std::max(schattenGroesse_[1], 1));
    if (ortSchattenWeltTexel_ >= 0) rlSetUniform(ortSchattenWeltTexel_, &weltTexelNah, RL_SHADER_UNIFORM_FLOAT, 1);
    if (ortSchattenWeltTexelFern_ >= 0) rlSetUniform(ortSchattenWeltTexelFern_, &weltTexelFern, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(ortAuge_, &kam.position, RL_SHADER_UNIFORM_VEC3, 1);

    rlActiveTextureSlot(SCHATTEN_TEXTUR_PLATZ);
    rlEnableTexture(schattenTiefe_[0]);
    int platzNah = SCHATTEN_TEXTUR_PLATZ;
    rlSetUniform(ortSchattenKarte_, &platzNah, RL_SHADER_UNIFORM_INT, 1);

    rlActiveTextureSlot(SCHATTEN_FERN_PLATZ);
    rlEnableTexture(schattenTiefe_[1]);
    int platzFern = SCHATTEN_FERN_PLATZ;
    if (ortSchattenKarteFern_ >= 0) rlSetUniform(ortSchattenKarteFern_, &platzFern, RL_SHADER_UNIFORM_INT, 1);

    const float wbFloat = waermebild ? 1.0f : 0.0f;
    float lampeStaerke = (effekte && effekte->lampe) ? effekte->lampeStaerke : 0.0f;
    const Vector3 lampeOrt = effekte ? zuRaylib(effekte->lampeOrt) : Vector3{};
    const Vector3 lampeRichtung = effekte ? zuRaylib(effekte->lampeRichtung) : Vector3{0.0f, 0.0f, 1.0f};
    rlSetUniform(ortWaermebild_, &wbFloat, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(ortLampeOrt_, &lampeOrt, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortLampeRichtung_, &lampeRichtung, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(ortLampeStaerke_, &lampeStaerke, RL_SHADER_UNIFORM_FLOAT, 1);
    ladePunktLichter(effekte, (einstellung_.bildeffekte || schattenRadius <= 5.0f || (effekte && effekte->erzwingeLichter)) && !waermebild);
    ladeGegnerLampen(effekte, !waermebild);
    auto setzeWaffenMuster = [&](bool an, const Mat4& inv) {
        const float flag = an ? 1.0f : 0.0f;
        if (ortWaffenMusterAn_ >= 0) rlSetUniform(ortWaffenMusterAn_, &flag, RL_SHADER_UNIFORM_FLOAT, 1);
        if (an && ortWaffenInvers_ >= 0) {
            // Mat4 ist spaltenweise (m[spalte*4+zeile]), raylibs Matrix zeilenweise (m0,m4,m8,m12 = erste Zeile).
            const Matrix m{inv.m[0], inv.m[4], inv.m[8],  inv.m[12],
                           inv.m[1], inv.m[5], inv.m[9],  inv.m[13],
                           inv.m[2], inv.m[6], inv.m[10], inv.m[14],
                           inv.m[3], inv.m[7], inv.m[11], inv.m[15]};
            rlSetUniformMatrix(ortWaffenInvers_, m);
        }
    };
    auto setzeSkinUniforms = [&]() {
        const float sZeit = effekte ? effekte->skinZeit : 0.0f;
        const float sHitze = effekte ? std::clamp(effekte->skinHitze, 0.0f, 1.0f) : 0.0f;
        const float sStufe = effekte ? std::clamp(effekte->skinStufe, 0.0f, 1.0f) : 0.0f;
        const float sZielen = effekte ? std::clamp(effekte->skinZielen, 0.0f, 1.0f) : 0.0f;
        if (ortSkinZeit_ >= 0) rlSetUniform(ortSkinZeit_, &sZeit, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortSkinHitze_ >= 0) rlSetUniform(ortSkinHitze_, &sHitze, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortSkinStufe_ >= 0) rlSetUniform(ortSkinStufe_, &sStufe, RL_SHADER_UNIFORM_FLOAT, 1);
        if (ortSkinZielen_ >= 0) rlSetUniform(ortSkinZielen_, &sZielen, RL_SHADER_UNIFORM_FLOAT, 1);
    };
    setzeWaffenMuster(effekte && effekte->waffenMusterWelt, effekte ? effekte->waffenInversWelt : Mat4{});
    setzeSkinUniforms();

    zeichneInstanzen(false);
    rlDisableShader();

    // --- Tiefe kopieren für Eckenschatten (SSAO), Lichtkegel und weiche Teilchen ---
    const bool brauchtSsao = einstellung_.eckenschatten && !waermebild && schattenRadius > 5.0f;
    const bool brauchtWeich = weich && !weich->empty();
    const bool brauchtKegel = effekte && effekte->lichtKegelAnzahl > 0 && !waermebild;
    if (brauchtSsao || brauchtWeich || brauchtKegel) {
        weichOk_ = kopiereTiefe(msaa_.fbo, tiefeKopie_);
    } else {
        weichOk_ = true;
    }

    // --- Durchgang 2a: Eckenschatten (SSAO) auf die Welt (vor Kegeln, Rauch & Waffe) --
    if (brauchtSsao && weichOk_) {
        berechneUndWendeSsaoAn(kamera, sichtProjektion);
    }

    // --- Durchgang 2b: volumetrische Taschenlampen-Kegel im Stromausfall (vor Rauch) --
    if (brauchtKegel && weichOk_) {
        zeichneKegel(*effekte, kamera, sichtProjektion);
    }

    // --- Durchgang 2c: weiche Teilchen (Rauch, Feuer, Brandflecken) ----------
    if (brauchtWeich && weichOk_) {
        SetShaderValue(weich_, ortWLicht_, &lichtVec, SHADER_UNIFORM_VEC3);
        SetShaderValue(weich_, ortWLichtFarbe_, s.lichtFarbe, SHADER_UNIFORM_VEC3);
        SetShaderValue(weich_, ortWHimmel_, s.himmelFarbe, SHADER_UNIFORM_VEC3);
        SetShaderValue(weich_, ortWBoden_, s.bodenFarbe, SHADER_UNIFORM_VEC3);
        SetShaderValue(weich_, ortWNebel_, s.nebelFarbe, SHADER_UNIFORM_VEC3);
        SetShaderValue(weich_, ortWNebelDichte_, &s.nebelDichte, SHADER_UNIFORM_FLOAT);
        zeichneWeich(*weich, kamera, sichtProjektion, waermebild);
    }

    EndMode3D();

    // --- Durchgang 3: die Waffe in der Hand ----------------------------------
    if (nah && !nah->empty()) {
        rlDrawRenderBatchActive();
        loescheTiefe();
        ladeInstanzen(*nah, 0);
        kam.fovy = nahSichtfeldGrad;
        rlSetClipPlanes(0.02, 20.0);
        BeginMode3D(kam);
        const Matrix nahProjektion = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
        rlEnableShader(szene_.id);
        rlSetUniformMatrix(ortSichtProjektion_, nahProjektion);
        lampeStaerke = 0.0f;
        rlSetUniform(ortLampeStaerke_, &lampeStaerke, RL_SHADER_UNIFORM_FLOAT, 1);
        setzeWaffenMuster(effekte && effekte->waffenMusterNah, effekte ? effekte->waffenInversNah : Mat4{});
        setzeSkinUniforms();
        rlSetCullFace(RL_CULL_FACE_FRONT);
        zeichneInstanzen(false);
        rlSetCullFace(RL_CULL_FACE_BACK);
        rlDisableShader();
        EndMode3D();
        rlSetClipPlanes(0.08, 600.0);
        letzteInstanzen_ = anzahlWelt + static_cast<int>(nah->size());
    }

    rlActiveTextureSlot(SCHATTEN_FERN_PLATZ);
    rlDisableTexture();
    rlActiveTextureSlot(SCHATTEN_TEXTUR_PLATZ);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    EndTextureMode();

    // --- Durchgang 4: HDR auflösen, Leuchten (Bloom) & abgestimmte Farben ----
    loeseAuf(msaa_.fbo, hdrBild_.fbo, breite3d_, hoehe3d_);
    if (einstellung_.bildeffekte && !waermebild) berechneBloom();
    fuehreNachbearbeitungAus(waermebild);

    // --- Durchgang 5: 2D-Anzeige (HUD) in voller Auflösung auf fertig_ -------
    BeginTextureMode(fertig_);
    rlDisableDepthTest();
}

void Zeichner::beendeBild() {
    EndTextureMode();
}

void Zeichner::zeigeImFenster() {
    rlDrawRenderBatchActive();
    kopiereInsFenster(fertig_.id, einstellung_.breite, einstellung_.hoehe, GetRenderWidth(), GetRenderHeight());
}

Image Zeichner::leseBild() const {
    Image bild = LoadImageFromTexture(fertig_.texture);
    ImageFlipVertical(&bild);
    ImageFormat(&bild, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    return bild;
}

} // namespace milly
