// Das Industriegelände (M3). Wie alle Maps aus Quadern im Code gebaut.
// Aufbau nach der Skizze vom 20.11.2026 (PLAN.md, „Festlegungen für M3“).
// Norden ist -Z, Osten +X. Der Zaun liegt bei |x| = 60 und |z| = 45.
#include "kern/karte.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace milly {

namespace {

constexpr std::uint32_t BODEN = 0x8A8D90;
constexpr std::uint32_t ZAUN = 0x6F7276;
constexpr std::uint32_t HALLE = 0x7D8A96;
constexpr std::uint32_t STAHL = 0x5F6670;
constexpr std::uint32_t GELAENDER = 0xC9A43A;
constexpr std::uint32_t REGAL = 0x4F5A66;
constexpr std::uint32_t BUERO = 0xB5AFA2;
constexpr std::uint32_t BUERO_DECKE = 0x9E998D;
constexpr std::uint32_t BETON = 0x9C9FA3;
constexpr std::uint32_t KISTE = 0xA7A39A;
constexpr std::uint32_t KISTE_DUNKEL = 0x8F8B82;
constexpr std::uint32_t TANK = 0xC8C8C0;
constexpr std::uint32_t ROHR = 0x8C6F4E;
constexpr std::uint32_t ANHAENGER = 0xD8D8D0;
constexpr std::uint32_t LKW = 0x3E6A8C;
constexpr std::uint32_t REIFEN = 0x3A3C40;
constexpr std::uint32_t GENERATOR = 0x5A6E58;
constexpr std::uint32_t MULDE = 0x3D6278;
constexpr std::uint32_t TROMMEL = 0xB08A54;
constexpr std::uint32_t BETONWAND = 0x8C9196;
constexpr std::uint32_t KIOSK = 0x7A828A;
constexpr std::uint32_t CONTAINER_FARBEN[5] = {0xA34A3A, 0x3E6A8C, 0x4F7A4A, 0xC07A35, 0x7A7F86};

constexpr float CONTAINER_BREITE = 2.44f, CONTAINER_LAENGE = 6.1f, CONTAINER_HOEHE = 2.6f;

void quader(Karte& k, Vec3 mitte, Vec3 groesse, std::uint32_t farbe, BlockArt art, float drehen = 0.0f) {
    Block b;
    b.mitte = mitte;
    b.groesse = groesse;
    b.farbe = farbe;
    b.art = art;
    b.drehen = drehen;
    k.bloecke.push_back(b);
}

// Quader zwischen zwei Ecken (ohne Drehung).
void bereich(Karte& k, float x0, float x1, float y0, float y1, float z0, float z1, std::uint32_t farbe,
             BlockArt art = BlockArt::Wand) {
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    if (z1 < z0) std::swap(z0, z1);
    if (x1 - x0 < 1.0e-3f || y1 - y0 < 1.0e-3f || z1 - z0 < 1.0e-3f) return;
    quader(k, {0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1)}, {x1 - x0, y1 - y0, z1 - z0}, farbe, art);
}

// Quader mit Mitte (x, z) auf dem Boden `boden`.
void stehend(Karte& k, float x, float z, Vec3 groesse, std::uint32_t farbe, BlockArt art, float boden = 0.0f) {
    quader(k, {x, boden + 0.5f * groesse.y, z}, groesse, farbe, art);
}

// Öffnung in einer Wand: von/bis entlang der Wand, unten/oben in der Höhe.
struct Oeffnung {
    float von, bis, unten, oben;
};

// Wand mit Öffnungen (Türen, Fenster, Tore). entlangX: Die Wand verläuft
// entlang X bei z = lage, sonst entlang Z bei x = lage.
void wand(Karte& k, bool entlangX, float lage, float dicke, float a0, float a1, float y0, float y1,
          std::vector<Oeffnung> oeffnungen, std::uint32_t farbe, BlockArt art = BlockArt::Wand) {
    std::sort(oeffnungen.begin(), oeffnungen.end(), [](const Oeffnung& a, const Oeffnung& b) { return a.von < b.von; });
    auto stueck = [&](float von, float bis, float unten, float oben) {
        if (entlangX) bereich(k, von, bis, unten, oben, lage - 0.5f * dicke, lage + 0.5f * dicke, farbe, art);
        else bereich(k, lage - 0.5f * dicke, lage + 0.5f * dicke, unten, oben, von, bis, farbe, art);
    };
    float bisher = a0;
    for (const Oeffnung& o : oeffnungen) {
        if (o.von > bisher) stueck(bisher, o.von, y0, y1);
        if (o.unten > y0) stueck(o.von, o.bis, y0, o.unten);
        if (o.oben < y1) stueck(o.von, o.bis, o.oben, y1);
        bisher = std::max(bisher, o.bis);
    }
    if (bisher < a1) stueck(bisher, a1, y0, y1);
}

// Treppe, die entlang Z ansteigt: unten bei zUnten, oben bei zOben (beliebige
// Richtung). Stufen höchstens 25 cm hoch, jede Stufe reicht bis zum Boden.
// seite: 0 = einzige Treppe dorthin; 1 oder 2 = es gibt eine zweite Treppe mit der anderen Nummer,
// die Gegner teilen sich dann auf beide auf (Karte::aufgaenge).
void treppeZ(Karte& k, float x0, float x1, float zUnten, float zOben, float boden, float hoehe, std::uint32_t farbe,
             BlockArt art, int seite = 0) {
    if (seite != 0) {
        Aufgang a;
        a.von = {std::min(x0, x1), boden - 0.2f, std::min(zUnten, zOben)};
        a.bis = {std::max(x0, x1), boden + hoehe + 0.3f, std::max(zUnten, zOben)};
        a.seite = seite;
        k.aufgaenge.push_back(a);
    }
    const int stufen = static_cast<int>(std::ceil(hoehe / 0.25f - 1.0e-4f));
    const float tiefe = (zOben - zUnten) / static_cast<float>(stufen);
    for (int i = 1; i <= stufen; ++i) {
        const float a = zUnten + tiefe * static_cast<float>(i - 1);
        bereich(k, x0, x1, boden, boden + hoehe * static_cast<float>(i) / static_cast<float>(stufen), a, a + tiefe, farbe,
                art);
    }
}

// Rampe, die entlang +Z von (zUnten, boden) nach (zUnten + lauf, boden + hoehe) ansteigt.
void rampeZ(Karte& k, float x, float breite, float zUnten, float lauf, float boden, float hoehe, std::uint32_t farbe) {
    const float winkel = std::atan2(hoehe, lauf);
    const float laenge = std::sqrt(lauf * lauf + hoehe * hoehe);
    const float dicke = 0.4f;
    Block rampe;
    rampe.groesse = {breite, dicke, laenge};
    rampe.mitte = {x, boden + 0.5f * hoehe - 0.5f * dicke * std::cos(winkel),
                   zUnten + 0.5f * lauf + 0.5f * dicke * std::sin(winkel)};
    rampe.kippen = -winkel;
    rampe.farbe = farbe;
    rampe.art = BlockArt::Rampe;
    k.bloecke.push_back(rampe);
}

void container(Karte& k, float x0, float z0, int ebene, int farbe) {
    bereich(k, x0, x0 + CONTAINER_BREITE, CONTAINER_HOEHE * static_cast<float>(ebene),
            CONTAINER_HOEHE * static_cast<float>(ebene + 1), z0, z0 + CONTAINER_LAENGE,
            CONTAINER_FARBEN[farbe % 5], BlockArt::Metall);
}

void containerGedreht(Karte& k, float cx, float cz, float drehen, int farbe, float laenge = CONTAINER_LAENGE) {
    quader(k, {cx, 0.5f * CONTAINER_HOEHE, cz}, {CONTAINER_BREITE, CONTAINER_HOEHE, laenge},
           CONTAINER_FARBEN[farbe % 5], BlockArt::Metall, drehen);
}

void generator(Karte& k, float x, float z, float drehen) {
    quader(k, {x, 1.1f, z}, {3.2f, 2.2f, 1.7f}, GENERATOR, BlockArt::Metall, drehen);
}

void mulde(Karte& k, float x, float z, float drehen) {
    quader(k, {x, 0.775f, z}, {3.6f, 1.55f, 1.8f}, MULDE, BlockArt::Metall, drehen);
}

void kabeltrommel(Karte& k, float x, float z, float drehen) {
    quader(k, {x, 0.825f, z}, {1.6f, 1.65f, 1.1f}, TROMMEL, BlockArt::Kiste, drehen);
}

void betonwand(Karte& k, float x, float z, float laenge, float drehen) {
    quader(k, {x, 1.1f, z}, {laenge, 2.2f, 0.50f}, BETONWAND, BlockArt::Wand, drehen);
}

void sperre(Karte& k, float x, float z, float laenge, float drehen) {
    quader(k, {x, 0.525f, z}, {laenge, 1.05f, 0.65f}, BETON, BlockArt::Wand, drehen);
}

void kiosk(Karte& k, float x, float z, float drehen = 0.0f) {
    quader(k, {x, 1.4f, z}, {3.6f, 2.8f, 2.6f}, KIOSK, BlockArt::Wand, drehen);
}

void kistenStapel(Karte& k, float x, float z, float drehen = 0.0f) {
    quader(k, {x, 0.6f, z}, {2.4f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste, drehen);
    const float obenX = x - 0.5f * std::cos(drehen);
    const float obenZ = z + 0.5f * std::sin(drehen);
    quader(k, {obenX, 1.8f, obenZ}, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste, drehen);
}

// Gabelstapler mit genauen Kollisions-Teilen passend zum sichtbaren Modell,
// damit weder über den Gabeln noch durch Käfig oder Hubmast-Lücke eine unsichtbare Hitbox liegt.
void gabelstapler(Karte& k, float x, float z) {
    bereich(k, x - 0.58f, x + 0.58f, 0.0f, 0.96f, z - 1.03f, z + 0.62f, GELAENDER, BlockArt::Metall); // Körper & Räder
    bereich(k, x - 0.52f, x + 0.52f, 1.94f, 2.02f, z - 0.66f, z + 0.38f, GELAENDER, BlockArt::Metall); // Käfig-Dach
    bereich(k, x - 0.41f, x + 0.41f, 0.0f, 0.66f, z + 0.60f, z + 0.74f, GELAENDER, BlockArt::Metall); // Gabelträger unten
    bereich(k, x - 0.39f, x - 0.29f, 0.18f, 2.12f, z + 0.60f, z + 0.72f, GELAENDER, BlockArt::Metall); // Hubmast links
    bereich(k, x + 0.29f, x + 0.39f, 0.18f, 2.12f, z + 0.60f, z + 0.72f, GELAENDER, BlockArt::Metall); // Hubmast rechts
    bereich(k, x - 0.38f, x + 0.38f, 0.0f, 0.14f, z + 0.74f, z + 1.32f, GELAENDER, BlockArt::Metall); // flache Gabeln unten
}

// Tank als achteckige Säule aus sechs Quadern (zwei Balken über Kreuz und vier
// gedrehte Stücke in den Ecken).
void tank(Karte& k, float x, float z, float apothem, float hoehe) {
    const float seite = 2.0f * apothem * std::tan(0.3926991f); // Seitenlänge des Achtecks
    stehend(k, x, z, {2.0f * apothem, hoehe, seite}, TANK, BlockArt::Wand);
    stehend(k, x, z, {seite, hoehe, 2.0f * apothem}, TANK, BlockArt::Wand);
    const float m = 0.5f * (apothem + 0.5f * seite);
    const float schraeg = 0.7071068f;
    const float vx[4] = {1.0f, -1.0f, 1.0f, -1.0f};
    const float vz[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    for (int e = 0; e < 4; ++e) {
        const Vec3 normale{vx[e] * schraeg, 0.0f, vz[e] * schraeg};
        const Vec3 mitte = Vec3{x + vx[e] * m, 0.5f * hoehe, z + vz[e] * m} - normale * (0.25f * seite);
        // Gedreht um 45°: Die lokale z-Achse zeigt dann nach (+1, +1), die lokale x-Achse nach (+1, -1).
        const bool gleich = vx[e] == vz[e];
        const Vec3 groesse = gleich ? Vec3{seite, hoehe, 0.5f * seite} : Vec3{0.5f * seite, hoehe, seite};
        quader(k, mitte, groesse, TANK, BlockArt::Wand, 0.7853982f);
    }
    // Dunkles Band als Orientierung
    stehend(k, x, z, {2.0f * apothem + 0.04f, 0.3f, seite + 0.04f}, ROHR, BlockArt::Markierung, 1.2f);
}

void zaunUndTore(Karte& k) {
    using namespace industrie;
    const float h = 3.0f, d = 0.4f;
    const float xa = -ZAUN_X - 0.2f, xb = ZAUN_X + 0.2f;
    wand(k, true, -ZAUN_Z, d, xa, xb, 0.0f, h, {{20.0f, 26.0f, 0.0f, h}}, ZAUN);  // Nord, Tor bei x 20..26
    wand(k, true, ZAUN_Z, d, xa, xb, 0.0f, h, {{-8.0f, -2.0f, 0.0f, h}}, ZAUN);   // Süd, Tor bei x -8..-2
    wand(k, false, -ZAUN_X, d, -ZAUN_Z + 0.2f, ZAUN_Z - 0.2f, 0.0f, h, {{3.0f, 9.0f, 0.0f, h}}, ZAUN);   // West, z 3..9
    wand(k, false, ZAUN_X, d, -ZAUN_Z + 0.2f, ZAUN_Z - 0.2f, 0.0f, h, {{16.0f, 22.0f, 0.0f, h}}, ZAUN);  // Ost, z 16..22

    // Schleusen vor den Toren: Dort erscheinen die Gegner, ohne dass man sie von
    // innen kommen sieht (8 m tief, oben offen). Seitenwände enden bündig an Zaun und Rückwand (kein Z-Fighting).
    const float t = 8.0f;
    wand(k, false, 20.0f, d, -ZAUN_Z - t + 0.2f, -ZAUN_Z - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, false, 26.0f, d, -ZAUN_Z - t + 0.2f, -ZAUN_Z - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, true, -ZAUN_Z - t, d, 19.8f, 26.2f, 0.0f, h, {}, ZAUN);
    wand(k, false, -8.0f, d, ZAUN_Z + 0.2f, ZAUN_Z + t - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, false, -2.0f, d, ZAUN_Z + 0.2f, ZAUN_Z + t - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, true, ZAUN_Z + t, d, -8.2f, -1.8f, 0.0f, h, {}, ZAUN);
    wand(k, true, 3.0f, d, -ZAUN_X - t + 0.2f, -ZAUN_X - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, true, 9.0f, d, -ZAUN_X - t + 0.2f, -ZAUN_X - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, false, -ZAUN_X - t, d, 2.8f, 9.2f, 0.0f, h, {}, ZAUN);
    wand(k, true, 16.0f, d, ZAUN_X + 0.2f, ZAUN_X + t - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, true, 22.0f, d, ZAUN_X + 0.2f, ZAUN_X + t - 0.2f, 0.0f, h, {}, ZAUN);
    wand(k, false, ZAUN_X + t, d, 15.8f, 22.2f, 0.0f, h, {}, ZAUN);
    k.eingaenge = {{23.0f, 0.0f, -ZAUN_Z - 5.0f},
                   {-5.0f, 0.0f, ZAUN_Z + 5.0f},
                   {-ZAUN_X - 5.0f, 0.0f, 6.0f},
                   {ZAUN_X + 5.0f, 0.0f, 19.0f}};
}

// Große Halle im Norden: x -24..16, z -39..-15, 9 m hoch, oben offen (nur Dachträger).
// Innen ein Laufsteg auf 5,2 m an der Nord- und Ostwand, Treppe im Westen,
// Regale als Deckung. Die Rohrbrücke führt durch die Ostwand zu den Containern.
void halle(Karte& k) {
    const float h = 9.0f, d = 0.5f, x0 = -24.0f, x1 = 16.0f, z0 = -39.0f, z1 = -15.0f;
    const float lh = industrie::LAUFSTEG_HOEHE;
    wand(k, true, z1, d, x0 - 0.25f, x1 + 0.25f, 0.0f, h, {{-10.0f, -2.0f, 0.0f, 5.0f}, {8.0f, 9.4f, 0.0f, 2.3f}}, HALLE);
    wand(k, true, z0, d, x0 - 0.25f, x1 + 0.25f, 0.0f, h, {{-20.0f, -18.6f, 0.0f, 2.3f}, {4.0f, 5.4f, 0.0f, 2.3f}}, HALLE);
    wand(k, false, x0, d, z0 + 0.25f, z1 - 0.25f, 0.0f, h, {{-22.0f, -20.6f, 0.0f, 2.3f}}, HALLE);
    wand(k, false, x1, d, z0 + 0.25f, z1 - 0.25f, 0.0f, h,
         {{-28.0f, -26.0f, lh, lh + 2.4f}, {-20.0f, -18.6f, 0.0f, 2.3f}}, HALLE);
    k.gebaeude.push_back({x0, x1, z0, z1}); // Grundriss: Der Sniper bleibt draußen
    // Dachträger (enden bündig an den Innenkanten von Nord- und Südwand, damit sie auf y = 9 m nicht flackern)
    for (float x : {-20.0f, -12.0f, -4.0f, 4.0f, 12.0f}) {
        bereich(k, x - 0.15f, x + 0.15f, 8.4f, 9.0f, z0 + 0.25f, z1 - 0.25f, STAHL);
    }

    // Laufsteg an der Nordwand und an der Ostwand
    const float innen = 0.25f; // halbe Wanddicke
    bereich(k, x0 + innen, x1 - innen, lh - 0.2f, lh, z0 + innen, -36.75f, STAHL, BlockArt::Metall);
    bereich(k, 13.75f, x1 - innen, lh - 0.2f, lh, -36.75f, -17.0f, STAHL, BlockArt::Metall);
    // Geländer an der Innenkante (an der Treppe offen)
    bereich(k, -21.75f, 13.75f, lh, lh + 1.0f, -36.79f, -36.71f, GELAENDER, BlockArt::Gelaender);
    bereich(k, 13.71f, 13.79f, lh, lh + 1.0f, -36.75f, -17.0f, GELAENDER, BlockArt::Gelaender);
    bereich(k, 13.75f, x1 - innen, lh, lh + 1.0f, -17.04f, -16.96f, GELAENDER, BlockArt::Gelaender);
    // Stützen unter dem Laufsteg
    for (float x : {-16.0f, -6.0f, 4.0f}) bereich(k, x - 0.1f, x + 0.1f, 0.0f, lh - 0.2f, -36.95f, -36.75f, STAHL);
    for (float z : {-30.0f, -22.0f}) bereich(k, 13.75f, 13.95f, 0.0f, lh - 0.2f, z - 0.1f, z + 0.1f, STAHL);
    // Treppe an der Westwand hinauf zum Laufsteg (nach Norden ansteigend)
    treppeZ(k, x0 + innen, -21.75f, -30.45f, -36.75f, 0.0f, lh, STAHL, BlockArt::Metall);

    // Regale (3 m hoch, zum Dahinter-Verstecken)
    bereich(k, -18.0f, -6.0f, 0.0f, 3.0f, -31.6f, -30.4f, REGAL);
    bereich(k, -2.0f, 10.0f, 0.0f, 3.0f, -31.6f, -30.4f, REGAL);
    bereich(k, -18.0f, -6.0f, 0.0f, 3.0f, -24.6f, -23.4f, REGAL);
    bereich(k, -2.0f, 10.0f, 0.0f, 3.0f, -24.6f, -23.4f, REGAL);
    // Kisten und ein Gabelstapler am Tor
    stehend(k, -14.0f, -19.0f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    stehend(k, -15.2f, -19.0f, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, -14.6f, -19.0f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste, 1.2f);
    stehend(k, 5.0f, -19.5f, {2.4f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, 10.5f, -34.0f, {1.2f, 1.2f, 2.4f}, KISTE, BlockArt::Kiste);
    stehend(k, -10.0f, -34.5f, {2.4f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    // Gabelstapler an (1.0, 0.0, -20.0)
    gabelstapler(k, 1.0f, -20.0f);
}

// Rohrbrücke vom Laufsteg der Halle hinüber auf die gestapelten Container.
// Beginnt bündig an der Außenkante der Hallen-Ostwand (16,25 m), damit die Schwelle nicht mit der Wand flackert.
void rohrbruecke(Karte& k) {
    const float lh = industrie::LAUFSTEG_HOEHE;
    bereich(k, 16.25f, 30.0f, lh - 0.2f, lh, -27.75f, -26.25f, STAHL, BlockArt::Metall);
    bereich(k, 16.25f, 30.0f, lh, lh + 1.0f, -27.79f, -27.71f, GELAENDER, BlockArt::Gelaender);
    bereich(k, 16.25f, 30.0f, lh, lh + 1.0f, -26.29f, -26.21f, GELAENDER, BlockArt::Gelaender);
    bereich(k, 16.25f, 30.0f, lh - 0.75f, lh - 0.35f, -28.4f, -28.0f, ROHR); // Rohre neben der Brücke
    bereich(k, 16.25f, 30.0f, lh - 0.75f, lh - 0.35f, -26.0f, -25.6f, ROHR);
    bereich(k, 22.8f, 23.2f, 0.0f, lh - 0.75f, -28.4f, -25.6f, STAHL);         // Stütze
}

// Containerhof im Osten: x 30..58, z -31..8, Reihen mit Gassen, teils doppelt gestapelt.
void containerhof(Karte& k) {
    const float b = CONTAINER_BREITE;
    // Reihe A (Norden): Der doppelte Stapel ganz links trägt das Ende der Rohrbrücke.
    container(k, 30.0f, -31.0f, 0, 0);
    container(k, 30.0f, -31.0f, 1, 1);
    container(k, 30.0f + b, -31.0f, 0, 2);
    container(k, 30.0f + b, -31.0f, 1, 3);
    container(k, 38.0f, -31.0f, 0, 4);
    container(k, 45.5f, -31.0f, 0, 1);
    container(k, 45.5f + b, -31.0f, 0, 0);
    container(k, 45.5f + b, -31.0f, 1, 2);
    container(k, 53.0f, -31.0f, 0, 3);
    // Metalltreppe hinauf auf den doppelten Stapel (nach Norden ansteigend)
    treppeZ(k, 31.2f, 33.2f, -17.6f, -24.9f, 0.0f, industrie::LAUFSTEG_HOEHE, STAHL, BlockArt::Metall);
    // Reihe B
    container(k, 38.0f, -20.0f, 0, 2);
    container(k, 38.0f + b, -20.0f, 0, 3);
    container(k, 45.5f, -20.0f, 0, 0);
    container(k, 45.5f, -20.0f, 1, 4);
    container(k, 53.0f, -20.0f, 0, 1);
    // Reihe C
    container(k, 30.0f, -9.0f, 0, 3);
    container(k, 30.0f + b, -9.0f, 0, 1);
    container(k, 38.0f + b, -9.0f, 0, 4);
    container(k, 38.0f + b, -9.0f, 1, 0);
    container(k, 53.0f, -9.0f, 0, 2);
    // Reihe D (Süden)
    container(k, 30.0f, 2.0f, 0, 4);
    container(k, 38.0f, 2.0f, 0, 2);
    container(k, 45.5f, 2.0f, 0, 3);
    container(k, 45.5f + b, 2.0f, 0, 1);
    container(k, 45.5f + b, 2.0f, 1, 0);
    // Kisten zum Hochklettern auf einzelne Container
    stehend(k, 37.3f, -16.0f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    stehend(k, 29.3f, -5.0f, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, 52.3f, -6.0f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    stehend(k, 44.8f, 5.0f, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste);
}

// Bürogebäude im Westen: x -54..-30, z -24..-8, zwei Stockwerke und begehbares Dach.
void buero(Karte& k) {
    const float x0 = -54.0f, x1 = -30.0f, z0 = -24.0f, z1 = -8.0f, d = 0.3f, hd = 0.15f;
    const float e1 = 3.5f, dach = 7.0f; // Fußboden im 1. Stock und auf dem Dach
    k.gebaeude.push_back({x0, x1, z0, z1}); // Grundriss: Der Sniper bleibt draußen
    // Erdgeschoss (0 .. e1): Außenwände laufen bündig bis zur Oberkante e1, damit an den
    // Treppenlöchern kein 30-cm-Schlitz nach draußen entsteht; Deckenplatten liegen sauber innen.
    wand(k, true, z1, d, x0 - hd, x1 + hd, 0.0f, e1,
         {{-40.0f, -38.6f, 0.0f, 2.3f}, {-51.0f, -48.0f, 1.0f, 2.2f}, {-46.0f, -43.0f, 1.0f, 2.2f},
          {-36.0f, -33.0f, 1.0f, 2.2f}},
         BUERO);
    wand(k, true, z0, d, x0 - hd, x1 + hd, 0.0f, e1,
         {{-51.0f, -48.0f, 1.0f, 2.2f}, {-46.0f, -44.6f, 0.0f, 2.3f}, {-38.0f, -35.0f, 1.0f, 2.2f}},
         BUERO);
    wand(k, false, x0, d, z0 + hd, z1 - hd, 0.0f, e1, {{-20.0f, -17.0f, 1.0f, 2.2f}, {-14.0f, -11.0f, 1.0f, 2.2f}},
         BUERO);
    wand(k, false, x1, d, z0 + hd, z1 - hd, 0.0f, e1, {{-20.0f, -18.6f, 0.0f, 2.3f}, {-14.0f, -11.0f, 1.0f, 2.2f}},
         BUERO);
    wand(k, false, -42.0f, 0.2f, z0 + hd, z1 - hd, 0.0f, 3.2f,
         {{-21.5f, -20.1f, 0.0f, 2.3f}, {-17.0f, -15.6f, 0.0f, 2.3f}}, BUERO);
    // Decke zwischen EG und 1. Stock (innen bündig an den Außenwänden) mit zwei Treppenlöchern (Ost & West)
    bereich(k, -51.85f, -32.15f, 3.2f, e1, z0 + hd, z1 - hd, BUERO_DECKE);
    bereich(k, -32.15f, x1 - hd, 3.2f, e1, z0 + hd, -16.7f, BUERO_DECKE);
    bereich(k, -32.15f, x1 - hd, 3.2f, e1, -12.3f, z1 - hd, BUERO_DECKE);
    bereich(k, x0 + hd, -51.85f, 3.2f, e1, z0 + hd, -22.8f, BUERO_DECKE);
    bereich(k, x0 + hd, -51.85f, 3.2f, e1, -18.4f, z1 - hd, BUERO_DECKE);
    // Ost-Treppen sind Seite 1, West-Treppen Seite 2: Die Gegner teilen sich auf beide auf.
    treppeZ(k, -32.15f, x1 - hd, -12.5f, -16.7f, 0.0f, e1, BETON, BlockArt::Rampe, 1);
    treppeZ(k, x0 + hd, -51.85f, -22.6f, -18.4f, 0.0f, e1, BETON, BlockArt::Rampe, 2);
    // 1. Stock (e1 .. dach): Außenwände ebenfalls lückenlos bis Dach-Oberkante
    const float u = e1 + 1.0f, o = e1 + 2.2f;
    wand(k, true, z1, d, x0 - hd, x1 + hd, e1, dach,
         {{-51.0f, -48.0f, u, o}, {-46.0f, -43.0f, u, o}, {-36.0f, -33.0f, u, o}}, BUERO);
    wand(k, true, z0, d, x0 - hd, x1 + hd, e1, dach, {{-51.0f, -48.0f, u, o}, {-44.0f, -41.0f, u, o}, {-38.0f, -35.0f, u, o}},
         BUERO);
    wand(k, false, x0, d, z0 + hd, z1 - hd, e1, dach, {{-20.0f, -17.0f, u, o}, {-14.0f, -11.0f, u, o}}, BUERO);
    wand(k, false, x1, d, z0 + hd, z1 - hd, e1, dach, {{-22.0f, -19.0f, u, o}, {-14.0f, -11.0f, u, o}}, BUERO);
    wand(k, false, -42.0f, 0.2f, z0 + hd, z1 - hd, e1, 6.7f,
         {{-21.5f, -20.1f, e1, e1 + 2.3f}, {-12.0f, -10.6f, e1, e1 + 2.3f}}, BUERO);
    // Dach (innen bündig) mit zwei Treppenlöchern (West & Ost), Brüstung ringsum
    bereich(k, -51.85f, -32.15f, 6.7f, dach, z0 + hd, z1 - hd, BUERO_DECKE);
    bereich(k, x0 + hd, -51.85f, 6.7f, dach, z0 + hd, -16.7f, BUERO_DECKE);
    bereich(k, x0 + hd, -51.85f, 6.7f, dach, -12.3f, z1 - hd, BUERO_DECKE);
    bereich(k, -32.15f, x1 - hd, 6.7f, dach, z0 + hd, -22.8f, BUERO_DECKE);
    bereich(k, -32.15f, x1 - hd, 6.7f, dach, -18.4f, z1 - hd, BUERO_DECKE);
    treppeZ(k, x0 + hd, -51.85f, -12.5f, -16.7f, e1, dach - e1, BETON, BlockArt::Rampe, 2);
    treppeZ(k, -32.15f, x1 - hd, -22.6f, -18.4f, e1, dach - e1, BETON, BlockArt::Rampe, 1);
    wand(k, true, z1, d, x0 - hd, x1 + hd, dach, dach + 1.0f, {}, BUERO);
    wand(k, true, z0, d, x0 - hd, x1 + hd, dach, dach + 1.0f, {}, BUERO);
    wand(k, false, x0, d, z0 + hd, z1 - hd, dach, dach + 1.0f, {}, BUERO);
    wand(k, false, x1, d, z0 + hd, z1 - hd, dach, dach + 1.0f, {}, BUERO);
    // Möbel als Deckung: Schreibtische im Erdgeschoss und oben
    stehend(k, -48.0f, -13.0f, {2.0f, 0.8f, 1.0f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, -36.5f, -21.0f, {2.0f, 0.8f, 1.0f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, -47.0f, -20.0f, {1.0f, 0.8f, 2.0f}, KISTE_DUNKEL, BlockArt::Kiste, e1);
    stehend(k, -36.0f, -11.0f, {2.0f, 0.8f, 1.0f}, KISTE_DUNKEL, BlockArt::Kiste, e1);
    // Auf dem Dach: Lüftungskasten
    stehend(k, -40.0f, -18.0f, {2.0f, 1.2f, 2.0f}, STAHL, BlockArt::Kiste, dach);
}

// Verladerampe im Südwesten: 1,2 m hohe Plattform mit drei Lkw-Anhängern davor.
void verladerampe(Karte& k) {
    const float rh = 1.2f;
    bereich(k, -54.0f, -24.0f, 0.0f, rh, 30.0f, 38.0f, BETON, BlockArt::Wand);
    rampeZ(k, -52.0f, 4.0f, 24.0f, 6.0f, 0.0f, rh, BETON);
    treppeZ(k, -28.0f, -26.0f, 26.4f, 30.0f, 0.0f, rh, BETON, BlockArt::Rampe);
    for (float x : {-46.0f, -40.0f, -34.0f}) {
        bereich(k, x - 1.25f, x + 1.25f, rh, 4.0f, 17.5f, 29.9f, ANHAENGER, BlockArt::Metall);
        bereich(k, x - 1.25f, x + 1.25f, 0.0f, rh, 26.0f, 28.0f, REIFEN); // Räder hinten
        bereich(k, x - 1.0f, x - 0.8f, 0.0f, rh, 19.5f, 19.7f, STAHL);    // Stützen vorn
        bereich(k, x + 0.8f, x + 1.0f, 0.0f, rh, 19.5f, 19.7f, STAHL);
    }
    stehend(k, -50.0f, 35.0f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste, rh);
    stehend(k, -30.0f, 34.0f, {2.4f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste, rh);
    stehend(k, -38.0f, 36.0f, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste, rh);
}

// Tanklager im Südosten: drei Tanks, Rohre und ein Pumpenhaus.
void tanklager(Karte& k) {
    tank(k, 38.0f, 30.0f, 3.2f, 8.0f);
    tank(k, 48.0f, 30.0f, 3.2f, 8.0f);
    tank(k, 43.0f, 38.5f, 3.2f, 8.0f);
    bereich(k, 41.2f, 44.8f, 2.0f, 2.4f, 29.8f, 30.2f, ROHR);
    bereich(k, 40.5f, 41.0f, 2.0f, 2.4f, 33.2f, 35.3f, ROHR);
    bereich(k, 53.0f, 57.0f, 0.0f, 2.8f, 36.0f, 41.0f, BUERO); // Pumpenhaus
    bereich(k, 33.0f, 36.0f, 0.0f, 1.0f, 24.0f, 24.6f, BETON);  // Betonsperren
    bereich(k, 51.0f, 54.0f, 0.0f, 1.0f, 24.0f, 24.6f, BETON);
}

// Hof in der Mitte: Startpunkt, Deckung, ein Lkw, ein Container, Pförtnerhaus.
void hof(Karte& k) {
    // Kistenstapel und Paletten
    stehend(k, -10.0f, -6.0f, {2.4f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    stehend(k, -10.6f, -6.0f, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste, 1.2f);
    stehend(k, 8.0f, -8.0f, {1.2f, 0.9f, 1.0f}, KISTE, BlockArt::Kiste);
    stehend(k, -12.0f, -12.0f, {1.2f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, 2.0f, -11.0f, {1.2f, 1.2f, 2.4f}, KISTE, BlockArt::Kiste);
    stehend(k, 4.0f, 10.0f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    stehend(k, -3.0f, 20.0f, {2.4f, 1.2f, 1.2f}, KISTE_DUNKEL, BlockArt::Kiste);
    // Betonsperren (1 m hoch)
    bereich(k, 12.5f, 15.5f, 0.0f, 1.0f, 1.7f, 2.3f, BETON);
    bereich(k, -17.5f, -14.5f, 0.0f, 1.0f, 11.7f, 12.3f, BETON);
    bereich(k, 5.7f, 6.3f, 0.0f, 1.0f, 14.5f, 17.5f, BETON);
    bereich(k, -2.5f, 2.5f, 0.0f, 1.0f, -1.3f, -0.7f, BETON); // vor dem Start
    bereich(k, -26.3f, -25.7f, 0.0f, 1.1f, -4.0f, 0.0f, BETON);
    bereich(k, 20.0f, 23.0f, 0.0f, 1.0f, 26.0f, 26.6f, BETON);
    // Lkw: Führerhaus, Ladefläche auf Rädern (darunter kann man geduckt durch)
    bereich(k, 17.75f, 20.25f, 1.1f, 4.0f, 8.0f, 17.0f, LKW, BlockArt::Metall);
    bereich(k, 17.75f, 20.25f, 0.5f, 3.2f, 5.0f, 7.8f, LKW, BlockArt::Metall);
    bereich(k, 17.75f, 20.25f, 0.0f, 0.5f, 5.2f, 7.6f, REIFEN);
    bereich(k, 17.75f, 20.25f, 0.0f, 1.1f, 14.0f, 16.0f, REIFEN);
    // Einzelner Container im Hof
    container(k, -20.0f, 18.0f, 0, 2);
    // Pförtnerhaus am Südtor
    bereich(k, -14.0f, -10.0f, 0.0f, 2.8f, 38.0f, 42.0f, BUERO);

    // --- Zusätzliche Industrie-Deckung gegen kartenweite Sichtlinien und leere Flächen ---
    // 1) West-Hof & West-Tor-Zufahrt (bricht die Ost-West-Schneise vom West-Tor bis zum Ost-Tor)
    containerGedreht(k, -47.0f, 7.5f, 0.28f, 0);
    generator(k, -36.0f, 10.5f, -0.18f);
    kabeltrommel(k, -42.2f, 14.2f, 0.35f);
    kabeltrommel(k, -40.0f, 13.4f, -0.45f);
    gabelstapler(k, -27.5f, 13.0f);
    kistenStapel(k, -29.0f, 5.5f, 0.0f);
    sperre(k, -52.0f, 14.5f, 3.2f, 0.35f);

    // 2) Süd-Platz & Süd-Tor-Schikane (bricht die lange Nord-Süd-Achse vom Südtor in die Halle)
    containerGedreht(k, -4.5f, 33.0f, 1.45f, 1);
    kiosk(k, -14.0f, 29.0f);
    kabeltrommel(k, -10.8f, 29.3f, 0.20f);
    mulde(k, 8.5f, 25.5f, -0.30f);
    containerGedreht(k, 19.0f, 35.5f, 0.42f, 3);
    kistenStapel(k, 3.0f, 37.5f, 0.0f);
    sperre(k, 11.5f, 36.0f, 3.4f, -0.35f);

    // 3) Ost-Süd-Korridor & Ost-Tor-Zufahrt (zwischen Containerhof, Ost-Tor und Tanklager)
    containerGedreht(k, 45.5f, 17.5f, -0.25f, 2);
    generator(k, 33.0f, 15.5f, 0.22f);
    mulde(k, 53.5f, 11.5f, 0.0f);
    kabeltrommel(k, 26.2f, 19.3f, 0.50f);
    kabeltrommel(k, 28.4f, 20.3f, -0.20f);
    sperre(k, 39.5f, 12.0f, 3.2f, 0.25f);

    // 4) Nord-Ost-Allee & Nord-Tor-Zufahrt + Nordost-Rand (bricht den 70-m-Korridor am Nord-Tor)
    containerGedreht(k, 23.0f, -35.5f, 1.35f, 4, 4.0f);
    generator(k, 22.5f, -14.5f, -0.35f);
    kistenStapel(k, 25.5f, -2.5f, 0.0f);
    sperre(k, 21.0f, -5.0f, 3.0f, 0.40f);
    containerGedreht(k, 42.0f, -38.0f, 1.48f, 0);
    mulde(k, 53.5f, -37.5f, 0.15f);
    kabeltrommel(k, 34.5f, -36.5f, -0.30f);

    // 5) Nord-West-Hof, Gasse zwischen Halle & Büro und Westrand
    containerGedreht(k, -45.0f, -38.5f, 1.42f, 2);
    kiosk(k, -55.0f, -35.5f);
    mulde(k, -33.5f, -37.5f, -0.25f);
    kistenStapel(k, -29.0f, -29.0f, 1.5707963f);
    kistenStapel(k, -25.2f, -13.0f, 1.5707963f);
    kabeltrommel(k, -58.5f, -16.0f, 0.20f);
    stehend(k, -58.4f, -26.5f, {1.2f, 1.2f, 2.0f}, KISTE_DUNKEL, BlockArt::Kiste);

    // 6) Mittlerer Hof: mannhohe Deckungen auf den Flanken (Startzone und Hallentor-Gasse bleiben sauber)
    betonwand(k, 11.5f, -5.5f, 4.0f, 0.25f);
    stehend(k, 14.5f, -6.5f, {1.2f, 1.2f, 1.2f}, KISTE, BlockArt::Kiste);
    betonwand(k, -18.5f, -9.5f, 4.2f, -0.15f);
    kistenStapel(k, -15.5f, 2.5f, -0.20f);
    kabeltrommel(k, -18.2f, 3.0f, 0.40f);
    mulde(k, 10.5f, 11.5f, 0.35f);
    kistenStapel(k, -9.5f, 15.5f, 0.18f);

    // 7) Südwest-Rand hinter der Verladerampe und neben der Auffahrt
    kistenStapel(k, -38.0f, 43.2f, 0.0f);
    sperre(k, -56.5f, 19.0f, 3.0f, 0.35f);
}

} // namespace

Karte baueIndustriegelaende() {
    using namespace industrie;
    Karte k;
    k.wellen = true;
    // Boden (reicht bis in die Schleusen)
    quader(k, {0.0f, -0.5f, 0.0f}, {2.0f * ZAUN_X + 30.0f, 1.0f, 2.0f * ZAUN_Z + 30.0f}, BODEN, BlockArt::Boden);
    zaunUndTore(k);
    halle(k);
    rohrbruecke(k);
    containerhof(k);
    buero(k);
    verladerampe(k);
    tanklager(k);
    hof(k);

    k.spielerStart = START;
    k.spielerStartGier = PI; // Blick nach Norden auf die Halle; die Sonne steht im Rücken

    k.faesser = {
        {-8.3f, 0.0f, -6.0f},  {11.8f, 0.0f, 2.0f},   {-17.2f, 0.0f, 13.0f}, {16.8f, 0.0f, 9.0f},  {-20.0f, 0.0f, -18.0f},
        {12.0f, 0.0f, -33.0f}, {-4.0f, 0.0f, -27.0f}, {36.5f, 0.0f, -15.0f}, {44.0f, 0.0f, -5.0f}, {42.5f, 0.0f, 25.0f},
        {52.5f, 0.0f, 33.0f},  {-30.0f, 1.2f, 36.0f}, {-28.0f, 0.0f, -6.0f}, {18.0f, 0.0f, -42.0f},
    };
    return k;
}

} // namespace milly
