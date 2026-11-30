#include "darstellung/industrie_welt.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

// Farbpalette fürs Industriegelände (natürlicher und wärmer als die graue Testmap).
constexpr unsigned int ASPHALT_BODEN = 0x454A51;
constexpr unsigned int BETON_ZAUN = 0x73767A;
constexpr unsigned int BETON_HALLE = 0x80878E;
constexpr unsigned int BETON_BUERO = 0xBDB4A3;
constexpr unsigned int BETON_DECKE = 0x9B9588;
constexpr unsigned int BETON_SPERRE = 0x919496;
constexpr unsigned int STAHL_DUNKEL = 0x4A515A;
constexpr unsigned int STAHL_HELL = 0x6B727C;
constexpr unsigned int GELAENDER_GELB = 0xD4A12A;
constexpr unsigned int HOLZ_HELL = 0xA8885C;
constexpr unsigned int HOLZ_DUNKEL = 0x876B45;
constexpr unsigned int ROHR_ROST = 0x7E5E42;
constexpr unsigned int TANK_FARBE = 0xC4C2B8;
constexpr unsigned int WARN_GELB = 0xE2AE28;
constexpr unsigned int WARN_SCHWARZ = 0x1F2124;
constexpr unsigned int WARN_ROT = 0xB8322A;
constexpr unsigned int LAMPE_WARM = 0xFFE6B0;

void teil(std::vector<Instanz>& liste, const Mat4& lage, unsigned int farbe, InstanzArt art = InstanzArt::Normal,
          Form form = Form::Quader) {
    liste.push_back(macheInstanz(lage, farbe, art, form));
}

void box(std::vector<Instanz>& liste, Vec3 mitte, Vec3 groesse, unsigned int farbe, InstanzArt art = InstanzArt::Normal,
         Form form = Form::Quader, float drehenY = 0.0f) {
    Mat4 m = verschiebung(mitte);
    if (std::fabs(drehenY) > 1.0e-4f) m = m * drehungY(drehenY);
    teil(liste, m * skalierung(groesse), farbe, art, form);
}

// Zylinder von Punkt a nach Punkt b mit Durchmesser d.
void rohrStrecke(std::vector<Instanz>& liste, Vec3 a, Vec3 b, float durchmesser, unsigned int farbe,
                 InstanzArt art = InstanzArt::Rost) {
    const Vec3 d = b - a;
    const float l = laenge(d);
    if (l < 1.0e-3f) return;
    const Vec3 y = d * (1.0f / l);
    Vec3 x = kreuz(std::fabs(y.y) > 0.95f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, y);
    x = normiert(x);
    const Vec3 z = kreuz(x, y);
    const Vec3 mitte = (a + b) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * durchmesser, m.m[1] = x.y * durchmesser, m.m[2] = x.z * durchmesser;
    m.m[4] = y.x * l, m.m[5] = y.y * l, m.m[6] = y.z * l;
    m.m[8] = z.x * durchmesser, m.m[9] = z.y * durchmesser, m.m[10] = z.z * durchmesser;
    m.m[12] = mitte.x, m.m[13] = mitte.y, m.m[14] = mitte.z;
    teil(liste, m, farbe, art, Form::Zylinder);
}

// Ersetzt einen massiven Geländer-Block durch ein echtes offenes Stahl-Geländer.
void baueOffenesGelaender(std::vector<Instanz>& liste, const Block& b) {
    const bool entlangX = b.groesse.x >= b.groesse.z;
    const float laengeG = entlangX ? b.groesse.x : b.groesse.z;
    const float unten = b.mitte.y - 0.5f * b.groesse.y;
    const float oben = b.mitte.y + 0.5f * b.groesse.y;
    const Vec3 dir = entlangX ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 a = Vec3{b.mitte.x, 0.0f, b.mitte.z} - dir * (0.5f * laengeG);
    const Vec3 e = Vec3{b.mitte.x, 0.0f, b.mitte.z} + dir * (0.5f * laengeG);

    // Handlauf oben, Mittelstange und schmale Fußleiste unten.
    rohrStrecke(liste, a + Vec3{0, oben - 0.03f, 0}, e + Vec3{0, oben - 0.03f, 0}, 0.055f, GELAENDER_GELB, InstanzArt::Normal);
    rohrStrecke(liste, a + Vec3{0, unten + 0.52f, 0}, e + Vec3{0, unten + 0.52f, 0}, 0.035f, GELAENDER_GELB, InstanzArt::Normal);
    // Fußleiste minimal kürzer, damit rechtwinklig aneinanderstoßende Geländer an der Ecke nicht flackern.
    const float leisteLaenge = std::max(laengeG - 0.04f, 0.04f);
    box(liste, {b.mitte.x, unten + 0.06f, b.mitte.z},
        entlangX ? Vec3{leisteLaenge, 0.12f, 0.04f} : Vec3{0.04f, 0.12f, leisteLaenge}, STAHL_DUNKEL, InstanzArt::Gitterrost);

    // Senkrechte Pfosten alle ca. 1,8 m.
    const int felder = std::max(1, static_cast<int>(std::round(laengeG / 1.8f)));
    for (int i = 0; i <= felder; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(felder);
        const Vec3 p = a + dir * (laengeG * u);
        rohrStrecke(liste, p + Vec3{0, unten, 0}, p + Vec3{0, oben - 0.02f, 0}, 0.045f, GELAENDER_GELB, InstanzArt::Normal);
    }
}

// Detaillierter Low-Poly-Gabelstapler (innerhalb der Block-Hülle).
void baueGabelstapler(std::vector<Instanz>& liste, Vec3 bodenMitte) {
    const float x = bodenMitte.x, y = bodenMitte.y, z = bodenMitte.z;
    // Körper & Gegengewicht
    box(liste, {x, y + 0.62f, z - 0.15f}, {1.12f, 0.72f, 1.55f}, GELAENDER_GELB, InstanzArt::Normal, Form::Fase);
    box(liste, {x, y + 0.55f, z - 0.85f}, {1.16f, 0.68f, 0.36f}, STAHL_DUNKEL, InstanzArt::Rost, Form::Fase);
    // 4 runde Räder (entlang X gedreht)
    for (float sx : {-0.54f, 0.54f}) {
        for (float sz : {-0.62f, 0.48f}) {
            const float r = sz > 0 ? 0.54f : 0.44f;
            rohrStrecke(liste, {x + sx - 0.10f, y + 0.5f * r, z + sz}, {x + sx + 0.10f, y + 0.5f * r, z + sz}, r,
                        WARN_SCHWARZ, InstanzArt::Normal);
            rohrStrecke(liste, {x + sx - 0.11f, y + 0.5f * r, z + sz}, {x + sx + 0.11f, y + 0.5f * r, z + sz}, r * 0.46f,
                        STAHL_HELL, InstanzArt::Gitterrost);
        }
    }
    // Sitz & Lenkrad
    box(liste, {x, y + 1.10f, z - 0.32f}, {0.48f, 0.16f, 0.44f}, WARN_SCHWARZ, InstanzArt::Normal, Form::Fase);
    box(liste, {x, y + 1.38f, z - 0.52f}, {0.46f, 0.46f, 0.12f}, WARN_SCHWARZ, InstanzArt::Normal, Form::Fase);
    rohrStrecke(liste, {x, y + 0.96f, z + 0.18f}, {x, y + 1.38f, z + 0.02f}, 0.05f, STAHL_DUNKEL, InstanzArt::Normal);
    // Überrollkäfig (4 Pfosten + Dach + gelbe Warnleuchte)
    for (float sx : {-0.48f, 0.48f}) {
        rohrStrecke(liste, {x + sx, y + 0.95f, z - 0.72f}, {x + sx, y + 1.96f, z - 0.60f}, 0.055f, WARN_SCHWARZ, InstanzArt::Normal);
        rohrStrecke(liste, {x + sx, y + 0.95f, z + 0.42f}, {x + sx, y + 1.96f, z + 0.32f}, 0.055f, WARN_SCHWARZ, InstanzArt::Normal);
    }
    box(liste, {x, y + 1.98f, z - 0.14f}, {1.04f, 0.06f, 1.04f}, WARN_SCHWARZ, InstanzArt::Gitterrost);
    box(liste, {x, y + 2.07f, z - 0.56f}, {0.13f, 0.14f, 0.13f}, WARN_GELB, InstanzArt::Leuchtend, Form::Zylinder);
    // Hubmast vorn (+Z) + 2 Gabeln
    for (float sx : {-0.34f, 0.34f}) {
        box(liste, {x + sx, y + 1.15f, z + 0.66f}, {0.10f, 1.95f, 0.12f}, STAHL_DUNKEL, InstanzArt::Gitterrost);
        box(liste, {x + sx * 0.95f, y + 0.10f, z + 1.00f}, {0.12f, 0.05f, 0.62f}, STAHL_HELL, InstanzArt::Rost);
    }
    box(liste, {x, y + 0.42f, z + 0.70f}, {0.82f, 0.48f, 0.08f}, STAHL_DUNKEL, InstanzArt::Gitterrost);
}

// Großer runder Industrie-Tank (ersetzt das 6-Quader-Achteck im Tanklager rein optisch).
void baueRundenTank(std::vector<Instanz>& liste, float x, float z, float radius, float hoehe) {
    // Hauptkörper (Zylinder) + oberer Rand + flaches Dach + Sockelring
    box(liste, {x, 0.18f, z}, {2.0f * radius + 0.30f, 0.36f, 2.0f * radius + 0.30f}, BETON_SPERRE, InstanzArt::Beton,
        Form::Zylinder);
    box(liste, {x, 0.5f * hoehe, z}, {2.0f * radius, hoehe, 2.0f * radius}, TANK_FARBE, InstanzArt::Rost, Form::Zylinder);
    box(liste, {x, hoehe + 0.15f, z}, {2.0f * radius * 0.92f, 0.30f, 2.0f * radius * 0.92f}, STAHL_HELL, InstanzArt::Rost,
        Form::Zylinder);
    // Warnband und Verstärkungsringe
    box(liste, {x, 1.35f, z}, {2.0f * radius + 0.07f, 0.32f, 2.0f * radius + 0.07f}, WARN_ROT, InstanzArt::Normal, Form::Zylinder);
    for (float ry : {3.8f, 6.2f}) {
        box(liste, {x, ry, z}, {2.0f * radius + 0.06f, 0.10f, 2.0f * radius + 0.06f}, STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
    }
    // Vertikale Steigleiter auf der Westseite (-X)
    const float lx = x - radius - 0.10f;
    rohrStrecke(liste, {lx, 0.2f, z - 0.22f}, {lx, hoehe + 0.9f, z - 0.22f}, 0.04f, STAHL_DUNKEL, InstanzArt::Gitterrost);
    rohrStrecke(liste, {lx, 0.2f, z + 0.22f}, {lx, hoehe + 0.9f, z + 0.22f}, 0.04f, STAHL_DUNKEL, InstanzArt::Gitterrost);
    for (float sy = 0.6f; sy < hoehe + 0.5f; sy += 0.45f) {
        rohrStrecke(liste, {lx, sy, z - 0.22f}, {lx, sy, z + 0.22f}, 0.025f, STAHL_HELL, InstanzArt::Normal);
    }
    // Dach-Entlüftungsrohr
    box(liste, {x + 0.6f, hoehe + 0.75f, z - 0.4f}, {0.36f, 0.95f, 0.36f}, STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
}

// Stapel von Holzpaletten (flache Deko ohne Kollision neben Kisten und auf der Rampe).
void bauePalettenStapel(std::vector<Instanz>& liste, float x, float y, float z, int anzahl, float drehen) {
    for (int i = 0; i < anzahl; ++i) {
        const float py = y + 0.14f * static_cast<float>(i);
        const Mat4 basis = verschiebung({x, py, z}) * drehungY(drehen + 0.04f * static_cast<float>(i));
        for (float sx : {-0.48f, 0.0f, 0.48f}) {
            teil(liste, basis * verschiebung({sx, 0.045f, 0.0f}) * skalierung({0.10f, 0.09f, 0.96f}), HOLZ_DUNKEL, InstanzArt::Holz);
        }
        for (float sz : {-0.40f, -0.20f, 0.0f, 0.20f, 0.40f}) {
            teil(liste, basis * verschiebung({0.0f, 0.11f, sz}) * skalierung({1.16f, 0.03f, 0.14f}), HOLZ_HELL, InstanzArt::Holz);
        }
    }
}

// Gelb-schwarzer Schutzpoller (Zylinder).
void bauePoller(std::vector<Instanz>& liste, float x, float y, float z) {
    box(liste, {x, y + 0.45f, z}, {0.16f, 0.90f, 0.16f}, WARN_GELB, InstanzArt::Normal, Form::Zylinder);
    box(liste, {x, y + 0.66f, z}, {0.175f, 0.14f, 0.175f}, WARN_SCHWARZ, InstanzArt::Normal, Form::Zylinder);
    box(liste, {x, y + 0.26f, z}, {0.175f, 0.14f, 0.175f}, WARN_SCHWARZ, InstanzArt::Normal, Form::Zylinder);
}

// Industrie-Generator / Trafogehäuse (3,2 x 2,2 x 1,7 m, passt exakt in den Kollisionsblock).
void baueGenerator(std::vector<Instanz>& liste, const Block& b) {
    const Mat4 basis = b.ortUndDrehung();
    // Stahlsockel bündig am Boden (-1,10 .. -0,86)
    teil(liste, basis * verschiebung({0.0f, -0.98f, 0.0f}) * skalierung({3.20f, 0.24f, 1.70f}),
         STAHL_DUNKEL, InstanzArt::Rost, Form::Fase);
    // Hauptgehäuse (-0,86 .. +1,06)
    teil(liste, basis * verschiebung({0.0f, 0.10f, 0.0f}) * skalierung({3.06f, 1.92f, 1.56f}),
         0x5A6E58, InstanzArt::Normal, Form::Fase);
    // Regenhaube oben (+1,06 .. +1,10)
    teil(liste, basis * verschiebung({0.0f, 1.08f, 0.0f}) * skalierung({3.14f, 0.04f, 1.64f}),
         STAHL_DUNKEL, InstanzArt::Rost);
    // Lüftungsgitter & gelbe Warnstreifen auf beiden Längsseiten
    for (float sz : {-1.0f, 1.0f}) {
        for (float gx : {-0.75f, 0.55f}) {
            teil(liste, basis * verschiebung({gx, 0.20f, sz * 0.80f}) * skalierung({0.95f, 0.85f, 0.04f}),
                 WARN_SCHWARZ, InstanzArt::Gitterrost);
        }
        teil(liste, basis * verschiebung({0.0f, -0.66f, sz * 0.80f}) * skalierung({2.88f, 0.14f, 0.03f}),
             WARN_GELB, InstanzArt::Normal);
    }
    // Schaltfeld + grüne Betriebs-LED an der Stirnseite (+X)
    teil(liste, basis * verschiebung({1.55f, 0.15f, 0.0f}) * skalierung({0.04f, 0.72f, 0.68f}),
         STAHL_HELL, InstanzArt::Gitterrost);
    teil(liste, basis * verschiebung({1.58f, 0.36f, 0.18f}) * skalierung({0.03f, 0.07f, 0.07f}),
         0x44E066, InstanzArt::Leuchtend);
    // Auspuff-Schalldämpfer + kurzes Abgasrohr oben auf dem Dach
    teil(liste, basis * verschiebung({-0.70f, 1.26f, 0.0f}) * drehungZ(0.5f * PI) * skalierung({0.28f, 0.84f, 0.28f}),
         ROHR_ROST, InstanzArt::Rost, Form::Zylinder);
    teil(liste, basis * verschiebung({-1.02f, 1.32f, 0.0f}) * skalierung({0.12f, 0.44f, 0.12f}),
         STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
    teil(liste, basis * verschiebung({-0.38f, 1.16f, 0.0f}) * skalierung({0.10f, 0.14f, 0.10f}),
         STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
}

// Abrollmulde / Industrie-Schuttcontainer (3,6 x 1,55 x 1,8 m, exakt in der Kollisionshülle).
void baueMulde(std::vector<Instanz>& liste, const Block& b) {
    const Mat4 basis = b.ortUndDrehung();
    // Zwei Stahlkufen am Boden (-0,775 .. -0,655)
    for (float sz : {-0.62f, 0.62f}) {
        teil(liste, basis * verschiebung({0.0f, -0.715f, sz}) * skalierung({3.52f, 0.12f, 0.16f}),
             STAHL_DUNKEL, InstanzArt::Rost);
    }
    // Muldenkörper (-0,655 .. +0,695)
    teil(liste, basis * verschiebung({0.0f, 0.02f, 0.0f}) * skalierung({3.44f, 1.35f, 1.68f}),
         0x3D6278, InstanzArt::Rost, Form::Fase);
    // Oberer Stahlrahmen ohne Eck-Überlappung (+0,695 .. +0,775)
    for (float sz : {-0.84f, 0.84f}) {
        teil(liste, basis * verschiebung({0.0f, 0.735f, sz}) * skalierung({3.56f, 0.08f, 0.10f}),
             STAHL_DUNKEL, InstanzArt::Rost);
    }
    for (float sx : {-1.73f, 1.73f}) {
        teil(liste, basis * verschiebung({sx, 0.735f, 0.0f}) * skalierung({0.10f, 0.08f, 1.58f}),
             STAHL_DUNKEL, InstanzArt::Rost);
    }
    // Dunkle Schutt-/Schrott-Füllung knapp unter dem Rand
    teil(liste, basis * verschiebung({0.0f, 0.62f, 0.0f}) * skalierung({3.26f, 0.12f, 1.48f}),
         0x363A3F, InstanzArt::Beton);
    // Senkrechte Versteifungsrippen an beiden Längsseiten
    for (float sz : {-0.86f, 0.86f}) {
        for (float rx : {-1.20f, -0.60f, 0.0f, 0.60f, 1.20f}) {
            teil(liste, basis * verschiebung({rx, 0.02f, sz}) * skalierung({0.08f, 1.26f, 0.05f}),
                 0x335368, InstanzArt::Rost);
        }
    }
    // Gelber Hakenbügel an der Stirnseite (+X)
    teil(liste, basis * verschiebung({1.76f, -0.10f, 0.0f}) * skalierung({0.08f, 0.72f, 0.36f}),
         WARN_GELB, InstanzArt::Normal);
}

// Große stehende Holz-Kabeltrommel (1,6 x 1,65 x 1,1 m, exakt in der Kollisionshülle).
void baueKabeltrommel(std::vector<Instanz>& liste, const Block& b) {
    const Mat4 basis = b.ortUndDrehung();
    // Zwei runde Holz-Flanschscheiben (entlang lokaler Z-Achse)
    for (float sz : {-0.45f, 0.45f}) {
        teil(liste, basis * verschiebung({0.0f, -0.025f, sz}) * drehungX(0.5f * PI) * skalierung({1.60f, 0.14f, 1.60f}),
             HOLZ_HELL, InstanzArt::Holz, Form::Zylinder);
    }
    // Aufgewickeltes dunkles Starkstromkabel dazwischen
    teil(liste, basis * verschiebung({0.0f, -0.025f, 0.0f}) * drehungX(0.5f * PI) * skalierung({1.16f, 0.76f, 1.16f}),
         0x26292E, InstanzArt::Wellblech, Form::Zylinder);
    // Mittlere Stahlachse
    teil(liste, basis * verschiebung({0.0f, -0.025f, 0.0f}) * drehungX(0.5f * PI) * skalierung({0.26f, 1.08f, 0.26f}),
         STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
    // Zwei Holzkeile am Boden gegen Wegrollen
    for (float sx : {-0.58f, 0.58f}) {
        teil(liste, basis * verschiebung({sx, -0.745f, 0.0f}) * skalierung({0.26f, 0.16f, 0.92f}),
             HOLZ_DUNKEL, InstanzArt::Holz);
    }
}

// Mannhohe Beton-Trennwand mit Stahlschiene und gelbem Warnstreifen (Breite beliebig, 2,2 x 0,5 m).
void baueBetonWand(std::vector<Instanz>& liste, const Block& b) {
    const Mat4 basis = b.ortUndDrehung();
    const float l = b.groesse.x;
    teil(liste, basis * verschiebung({0.0f, -0.98f, 0.0f}) * skalierung({l, 0.24f, 0.50f}),
         BETON_SPERRE, InstanzArt::Beton);
    teil(liste, basis * verschiebung({0.0f, 0.06f, 0.0f}) * skalierung({l - 0.04f, 1.84f, 0.42f}),
         BETON_HALLE, InstanzArt::Beton, Form::Fase);
    teil(liste, basis * verschiebung({0.0f, 1.04f, 0.0f}) * skalierung({l, 0.12f, 0.46f}),
         STAHL_DUNKEL, InstanzArt::Rost);
    for (float sz : {-0.225f, 0.225f}) {
        teil(liste, basis * verschiebung({0.0f, 0.76f, sz}) * skalierung({l - 0.30f, 0.14f, 0.03f}),
             WARN_GELB, InstanzArt::Normal);
    }
}

// Kompaktes Industrie-Schalthaus / Technik-Häuschen (3,6 x 2,8 x 2,6 m).
void baueKiosk(std::vector<Instanz>& liste, const Block& b) {
    const Mat4 basis = b.ortUndDrehung();
    // Betonsockel (-1,40 .. -1,20)
    teil(liste, basis * verschiebung({0.0f, -1.30f, 0.0f}) * skalierung({3.60f, 0.20f, 2.60f}),
         BETON_SPERRE, InstanzArt::Beton);
    // Wellblech-Kabine (-1,20 .. +1,10)
    teil(liste, basis * verschiebung({0.0f, -0.05f, 0.0f}) * skalierung({3.48f, 2.30f, 2.48f}),
         0x7A828A, InstanzArt::Wellblech, Form::Fase);
    // Überstehendes Flachdach (+1,10 .. +1,40)
    teil(liste, basis * verschiebung({0.0f, 1.25f, 0.0f}) * skalierung({3.74f, 0.30f, 2.74f}),
         STAHL_DUNKEL, InstanzArt::Rost, Form::Fase);
    // Stahltür + Lampe + Lüftung + Warnschild an der +Z-Front
    teil(liste, basis * verschiebung({-0.65f, -0.15f, 1.26f}) * skalierung({0.95f, 2.05f, 0.05f}),
         STAHL_HELL, InstanzArt::Gitterrost);
    teil(liste, basis * verschiebung({-0.65f, 1.00f, 1.30f}) * skalierung({0.38f, 0.10f, 0.08f}),
         LAMPE_WARM, InstanzArt::Leuchtend);
    teil(liste, basis * verschiebung({0.85f, 0.35f, 1.26f}) * skalierung({0.85f, 0.55f, 0.04f}),
         WARN_SCHWARZ, InstanzArt::Gitterrost);
    teil(liste, basis * verschiebung({0.85f, -0.22f, 1.26f}) * skalierung({0.34f, 0.34f, 0.03f}),
         WARN_GELB, InstanzArt::Normal);
}

// Sichtbares Industrie-Portal-Tor über einer der vier 6-m-Zaunöffnungen.
void baueSchleusenTor(std::vector<Instanz>& liste, bool entlangX, float lage, float von, float bis, unsigned int schildFarbe) {
    const float mitte = 0.5f * (von + bis);
    const float breite = bis - von;
    const float h = 4.5f;
    auto pt = [&](float a, float y, float quer) -> Vec3 {
        return entlangX ? Vec3{a, y, lage + quer} : Vec3{lage + quer, y, a};
    };
    auto sz = [&](float laengs, float hoehe, float dick) -> Vec3 {
        return entlangX ? Vec3{laengs, hoehe, dick} : Vec3{dick, hoehe, laengs};
    };
    // Schwere Stahlpfeiler links und rechts + Querbalken oben
    box(liste, pt(von - 0.15f, 0.5f * h, 0.0f), sz(0.32f, h, 0.55f), STAHL_DUNKEL, InstanzArt::Rost, Form::Fase);
    box(liste, pt(bis + 0.15f, 0.5f * h, 0.0f), sz(0.32f, h, 0.55f), STAHL_DUNKEL, InstanzArt::Rost, Form::Fase);
    box(liste, pt(mitte, h - 0.22f, 0.0f), sz(breite + 0.9f, 0.44f, 0.58f), STAHL_DUNKEL, InstanzArt::Gitterrost, Form::Fase);
    // Gelb-schwarzer Warnbalken + farbcodiertes Tor-Schild oben
    box(liste, pt(mitte, h - 0.50f, 0.0f), sz(breite, 0.14f, 0.46f), WARN_GELB, InstanzArt::Normal);
    box(liste, pt(mitte, h + 0.35f, 0.0f), sz(2.6f, 0.72f, 0.12f), schildFarbe, InstanzArt::Normal, Form::Fase);
    // Aufgeschobene Wellblech-Torflügel seitlich neben der Öffnung (verdecken nichts im Weg!)
    box(liste, pt(von - 1.55f, 1.55f, 0.32f), sz(2.6f, 2.95f, 0.12f), STAHL_HELL, InstanzArt::Wellblech);
    box(liste, pt(bis + 1.55f, 1.55f, 0.32f), sz(2.6f, 2.95f, 0.12f), STAHL_HELL, InstanzArt::Wellblech);
    // Kleine gelbe Warnleuchte oben
    box(liste, pt(von - 0.15f, h + 0.18f, 0.0f), {0.18f, 0.24f, 0.18f}, WARN_GELB, InstanzArt::Leuchtend, Form::Zylinder);
    box(liste, pt(bis + 0.15f, h + 0.18f, 0.0f), {0.18f, 0.24f, 0.18f}, WARN_GELB, InstanzArt::Leuchtend, Form::Zylinder);
}

// Zaun-Krone auf der 3-m-Betonmauer ringsum (Pfosten, Rahmen, schräge Stacheldraht-Ausleger).
void baueZaunKrone(std::vector<Instanz>& liste) {
    auto abschnitt = [&](bool entlangX, float lage, float a0, float a1, float innenVorzeichen) {
        const float l = a1 - a0;
        if (l < 0.5f) return;
        const float y0 = 3.0f, y1 = 4.15f;
        auto pt = [&](float a, float y, float quer) -> Vec3 {
            return entlangX ? Vec3{a, y, lage + quer} : Vec3{lage + quer, y, a};
        };
        // Oberer und mittlerer Draht/Holm + Stacheldraht-Ausleger
        rohrStrecke(liste, pt(a0, y1, 0.0f), pt(a1, y1, 0.0f), 0.04f, STAHL_HELL, InstanzArt::Rost);
        rohrStrecke(liste, pt(a0, 3.55f, 0.0f), pt(a1, 3.55f, 0.0f), 0.025f, STAHL_HELL, InstanzArt::Rost);
        rohrStrecke(liste, pt(a0, y1 + 0.32f, innenVorzeichen * 0.32f), pt(a1, y1 + 0.32f, innenVorzeichen * 0.32f), 0.025f,
                    STAHL_HELL, InstanzArt::Normal);
        const int n = std::max(1, static_cast<int>(std::round(l / 4.0f)));
        for (int i = 0; i <= n; ++i) {
            const float a = a0 + l * (static_cast<float>(i) / static_cast<float>(n));
            rohrStrecke(liste, pt(a, y0, 0.0f), pt(a, y1, 0.0f), 0.055f, STAHL_DUNKEL, InstanzArt::Rost);
            rohrStrecke(liste, pt(a, y1, 0.0f), pt(a, y1 + 0.34f, innenVorzeichen * 0.34f), 0.04f, STAHL_DUNKEL, InstanzArt::Rost);
        }
    };
    // Nord (z = -45, Tor 20..26), innen = +Z
    abschnitt(true, -45.0f, -60.0f, 19.8f, 1.0f);
    abschnitt(true, -45.0f, 26.2f, 60.0f, 1.0f);
    // Süd (z = +45, Tor -8..-2), innen = -Z
    abschnitt(true, 45.0f, -60.0f, -8.2f, -1.0f);
    abschnitt(true, 45.0f, -1.8f, 60.0f, -1.0f);
    // West (x = -60, Tor 3..9), innen = +X
    abschnitt(false, -60.0f, -45.0f, 2.8f, 1.0f);
    abschnitt(false, -60.0f, 9.2f, 45.0f, 1.0f);
    // Ost (x = +60, Tor 16..22), innen = -X
    abschnitt(false, 60.0f, -45.0f, 15.8f, -1.0f);
    abschnitt(false, 60.0f, 22.2f, 45.0f, -1.0f);
}

// Hoher Flutlicht-Mast an den Hof-Ecken (Zylinder + Querträger + 3 Scheinwerfer).
void baueFlutlichtMast(std::vector<Instanz>& liste, float x, float z, float drehenY) {
    box(liste, {x, 0.35f, z}, {0.65f, 0.70f, 0.65f}, BETON_SPERRE, InstanzArt::Beton, Form::Fase);
    box(liste, {x, 6.2f, z}, {0.26f, 12.0f, 0.26f}, STAHL_HELL, InstanzArt::Rost, Form::Zylinder);
    const Mat4 kopf = verschiebung({x, 12.1f, z}) * drehungY(drehenY);
    teil(liste, kopf * skalierung({2.2f, 0.16f, 0.18f}), STAHL_DUNKEL, InstanzArt::Gitterrost);
    for (float sx : {-0.75f, 0.0f, 0.75f}) {
        teil(liste, kopf * verschiebung({sx, 0.18f, 0.10f}) * drehungX(0.32f) * skalierung({0.42f, 0.28f, 0.24f}),
             STAHL_DUNKEL, InstanzArt::Normal, Form::Fase);
        teil(liste, kopf * verschiebung({sx, 0.16f, 0.23f}) * drehungX(0.32f) * skalierung({0.34f, 0.20f, 0.04f}),
             LAMPE_WARM, InstanzArt::Leuchtend);
    }
}

// Deko in und um Halle, Büro, Hof, Lkw und Verladerampe.
void baueGelaendeDeko(std::vector<Instanz>& liste) {
    baueZaunKrone(liste);
    baueSchleusenTor(liste, true, -45.0f, 20.0f, 26.0f, 0x3A6B9C); // Nord (blau)
    baueSchleusenTor(liste, true, 45.0f, -8.0f, -2.0f, 0xB84A32);  // Süd (rot-orange)
    baueSchleusenTor(liste, false, -60.0f, 3.0f, 9.0f, 0x4E7D4A);  // West (grün)
    baueSchleusenTor(liste, false, 60.0f, 16.0f, 22.0f, 0xC98C28); // Ost (gelb-ocker)

    // --- Große Halle: Hängelampen, Brückenkran, Wand-Rohre, Poller ---
    for (float x : {-20.0f, -12.0f, -4.0f, 4.0f, 12.0f}) {
        for (float z : {-33.0f, -21.0f}) {
            rohrStrecke(liste, {x, 8.4f, z}, {x, 7.65f, z}, 0.04f, STAHL_DUNKEL, InstanzArt::Normal);
            box(liste, {x, 7.55f, z}, {0.65f, 0.22f, 0.65f}, STAHL_DUNKEL, InstanzArt::Gitterrost, Form::Zylinder);
            box(liste, {x, 7.42f, z}, {0.46f, 0.08f, 0.46f}, LAMPE_WARM, InstanzArt::Leuchtend, Form::Zylinder);
        }
    }
    // Gelber Hallen-Brückenkran hoch oben bei x = -8..+2
    for (float z : {-38.4f, -15.6f}) {
        box(liste, {-4.0f, 7.55f, z}, {39.0f, 0.35f, 0.30f}, STAHL_DUNKEL, InstanzArt::Rost);
    }
    box(liste, {-7.6f, 7.98f, -27.0f}, {0.55f, 0.50f, 23.2f}, GELAENDER_GELB, InstanzArt::Rost, Form::Fase);
    box(liste, {-6.4f, 7.98f, -27.0f}, {0.55f, 0.50f, 23.2f}, GELAENDER_GELB, InstanzArt::Rost, Form::Fase);
    box(liste, {-7.0f, 7.48f, -25.0f}, {1.6f, 0.45f, 1.4f}, STAHL_DUNKEL, InstanzArt::Gitterrost, Form::Fase);
    // Außenlampe über dem Hallentor + Schutzpoller
    box(liste, {-6.0f, 5.45f, -14.55f}, {1.8f, 0.16f, 0.35f}, STAHL_DUNKEL, InstanzArt::Normal);
    box(liste, {-6.0f, 5.36f, -14.50f}, {1.4f, 0.07f, 0.22f}, LAMPE_WARM, InstanzArt::Leuchtend);
    bauePoller(liste, -10.35f, 0.0f, -14.45f);
    bauePoller(liste, -1.65f, 0.0f, -14.45f);
    // Wand-Rohrleitung entlang der Hallen-Südseite außen (mit sauberem Wandabstand, damit nichts clippt)
    rohrStrecke(liste, {-23.8f, 6.2f, -14.56f}, {15.8f, 6.2f, -14.56f}, 0.24f, ROHR_ROST, InstanzArt::Rost);
    rohrStrecke(liste, {-23.8f, 5.75f, -14.56f}, {15.8f, 5.75f, -14.56f}, 0.16f, STAHL_HELL, InstanzArt::Rost);

    // --- Bürogebäude: Dach-Lüftung, Vordach, Fensterrahmen, Dachkappe (bündig an den Ecken ohne Überlappung) ---
    box(liste, {-42.0f, 8.04f, -8.0f}, {24.4f, 0.10f, 0.42f}, STAHL_DUNKEL, InstanzArt::Rost);
    box(liste, {-42.0f, 8.04f, -24.0f}, {24.4f, 0.10f, 0.42f}, STAHL_DUNKEL, InstanzArt::Rost);
    box(liste, {-54.0f, 8.04f, -16.0f}, {0.42f, 0.10f, 15.56f}, STAHL_DUNKEL, InstanzArt::Rost);
    box(liste, {-30.0f, 8.04f, -16.0f}, {0.42f, 0.10f, 15.56f}, STAHL_DUNKEL, InstanzArt::Rost);
    // Lüftungsrohre auf dem Dach
    rohrStrecke(liste, {-41.2f, 7.65f, -18.0f}, {-46.5f, 7.65f, -18.0f}, 0.42f, STAHL_HELL, InstanzArt::Gitterrost);
    box(liste, {-46.5f, 7.40f, -18.0f}, {0.55f, 0.85f, 0.55f}, STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
    // Schräges Vordach (Keil) über dem südlichen Büro-Eingang (x -40..-38.6, z = -8)
    teil(liste, verschiebung({-39.3f, 2.55f, -7.35f}) * drehungY(PI) * skalierung({2.2f, 0.35f, 1.1f}),
         STAHL_DUNKEL, InstanzArt::Wellblech, Form::Keil);
    box(liste, {-39.3f, 2.38f, -7.65f}, {0.65f, 0.06f, 0.14f}, LAMPE_WARM, InstanzArt::Leuchtend);
    // Fensterbänke außen an der Büro-Südwand
    for (float fy : {0.98f, 4.48f}) {
        for (float fx : {-49.5f, -44.5f, -34.5f}) {
            box(liste, {fx, fy, -7.80f}, {3.15f, 0.08f, 0.22f}, STAHL_DUNKEL, InstanzArt::Normal);
            box(liste, {fx, fy + 1.24f, -7.82f}, {3.15f, 0.08f, 0.16f}, STAHL_DUNKEL, InstanzArt::Normal);
        }
    }

    // --- Lkw im Hof (x 17.75..20.25, z 5..17): Räder, Windschutzscheibe, Scheinwerfer, Auspuff ---
    for (float sx : {17.75f, 20.25f}) {
        for (float sz : {6.4f, 14.5f, 15.7f}) {
            rohrStrecke(liste, {sx - 0.18f, 0.55f, sz}, {sx + 0.18f, 0.55f, sz}, 1.08f, WARN_SCHWARZ, InstanzArt::Normal);
            rohrStrecke(liste, {sx - 0.20f, 0.55f, sz}, {sx + 0.20f, 0.55f, sz}, 0.52f, STAHL_HELL, InstanzArt::Gitterrost);
        }
    }
    // Windschutzscheibe & Kühlergrill am Führerhaus vorn (z = 5.0)
    box(liste, {19.0f, 2.45f, 4.96f}, {2.1f, 0.85f, 0.08f}, 0x26384A, InstanzArt::Gitterrost);
    box(liste, {19.0f, 1.35f, 4.96f}, {1.6f, 0.65f, 0.08f}, WARN_SCHWARZ, InstanzArt::Gitterrost);
    box(liste, {18.1f, 1.15f, 4.95f}, {0.32f, 0.18f, 0.06f}, LAMPE_WARM, InstanzArt::Leuchtend);
    box(liste, {19.9f, 1.15f, 4.95f}, {0.32f, 0.18f, 0.06f}, LAMPE_WARM, InstanzArt::Leuchtend);
    rohrStrecke(liste, {17.65f, 1.2f, 7.75f}, {17.65f, 3.85f, 7.75f}, 0.12f, STAHL_HELL, InstanzArt::Rost);

    // --- Lkw-Anhänger an der Verladerampe: runde Räder statt grauer Klötze ---
    for (float ax : {-46.0f, -40.0f, -34.0f}) {
        for (float sx : {-1.15f, 1.15f}) {
            for (float sz : {26.45f, 27.60f}) {
                rohrStrecke(liste, {ax + sx - 0.16f, 0.54f, sz}, {ax + sx + 0.16f, 0.54f, sz}, 1.06f, WARN_SCHWARZ, InstanzArt::Normal);
                rohrStrecke(liste, {ax + sx - 0.18f, 0.54f, sz}, {ax + sx + 0.18f, 0.54f, sz}, 0.48f, STAHL_HELL, InstanzArt::Gitterrost);
            }
        }
        // Warnstreifen hinten am Anhänger
        box(liste, {ax, 1.32f, 17.46f}, {2.40f, 0.16f, 0.06f}, WARN_ROT, InstanzArt::Normal);
    }

    // --- Flutlicht-Masten an strategischen Ecken (weit weg von Laufwegen!) ---
    baueFlutlichtMast(liste, -26.5f, -38.5f, 0.55f);
    baueFlutlichtMast(liste, 28.5f, -38.5f, -0.55f);
    baueFlutlichtMast(liste, -23.0f, 36.0f, 2.35f);
    baueFlutlichtMast(liste, 29.0f, 36.0f, -2.35f);

    // --- Holzpaletten & Poller als bodennahe Details ---
    bauePalettenStapel(liste, -12.6f, 0.0f, -5.8f, 3, 0.12f);
    bauePalettenStapel(liste, 3.5f, 0.0f, -11.2f, 2, -0.25f);
    bauePalettenStapel(liste, -48.0f, 1.2f, 35.5f, 4, 0.08f);
    bauePalettenStapel(liste, -34.0f, 1.2f, 36.2f, 3, 0.40f);
    bauePalettenStapel(liste, -17.0f, 0.0f, -19.2f, 2, 0.18f);
    bauePoller(liste, -24.2f, 0.0f, 29.7f);
    bauePoller(liste, -53.8f, 0.0f, 29.7f);
    bauePoller(liste, 29.6f, 0.0f, -31.3f);
    bauePoller(liste, 29.6f, 0.0f, 8.3f);
    // Zusätzliche Paletten & Schutzpoller an den neuen Hof- und Rand-Deckungen
    bauePalettenStapel(liste, -31.0f, 0.0f, 5.5f, 3, 0.22f);
    bauePalettenStapel(liste, 4.9f, 0.0f, 37.4f, 2, -0.18f);
    bauePalettenStapel(liste, 27.4f, 0.0f, -2.6f, 3, 0.15f);
    bauePalettenStapel(liste, -40.0f, 0.0f, 43.2f, 2, 0.05f);
    bauePoller(liste, -15.95f, 0.0f, 30.45f);
    bauePoller(liste, -12.05f, 0.0f, 30.45f);
    bauePoller(liste, -53.05f, 0.0f, -34.05f);
}

// Kulisse weit außerhalb des Zauns (kein Schattenwurf, null Kollision): Industrie-Skyline & Hügel.
void baueKulisse(std::vector<Instanz>& kulisse) {
    // Weite Umgebungs-Fläche (damit man nicht ins Leere schaut)
    box(kulisse, {0.0f, -0.58f, 0.0f}, {520.0f, 0.16f, 520.0f}, 0x52504A, InstanzArt::Beton);

    // 3 hohe Fabrikschornsteine (Nordwest, Nordost, Südost) mit rot-weißen Warnringen
    struct Schornstein {
        float x, z, h, r;
    };
    const Schornstein schornsteine[] = {
        {-82.0f, -86.0f, 48.0f, 2.6f},
        {-72.0f, -92.0f, 38.0f, 2.1f},
        {94.0f, -72.0f, 54.0f, 2.9f},
    };
    for (const Schornstein& s : schornsteine) {
        box(kulisse, {s.x, 0.5f * s.h, s.z}, {2.0f * s.r, s.h, 2.0f * s.r}, 0x7A7874, InstanzArt::Beton, Form::Zylinder);
        box(kulisse, {s.x, s.h - 4.0f, s.z}, {2.0f * s.r + 0.16f, 2.8f, 2.0f * s.r + 0.16f}, WARN_ROT, InstanzArt::Normal, Form::Zylinder);
        box(kulisse, {s.x, s.h - 9.5f, s.z}, {2.0f * s.r + 0.16f, 2.8f, 2.0f * s.r + 0.16f}, 0xE2DFD8, InstanzArt::Normal, Form::Zylinder);
        box(kulisse, {s.x, s.h - 15.0f, s.z}, {2.0f * s.r + 0.16f, 2.8f, 2.0f * s.r + 0.16f}, WARN_ROT, InstanzArt::Normal, Form::Zylinder);
    }

    // Großer gelber Turmkran im Nordosten hinter dem Containerhof
    {
        const float kx = 88.0f, kz = -26.0f, kh = 38.0f;
        box(kulisse, {kx, 0.5f * kh, kz}, {2.4f, kh, 2.4f}, GELAENDER_GELB, InstanzArt::Gitterrost);
        box(kulisse, {kx, kh - 2.0f, kz}, {3.2f, 3.0f, 3.2f}, STAHL_DUNKEL, InstanzArt::Normal, Form::Fase);
        // Ausleger (dreht leicht über das Gelände)
        const Mat4 oben = verschiebung({kx, kh, kz}) * drehungY(-0.42f);
        teil(kulisse, oben * verschiebung({-12.0f, 0.0f, 0.0f}) * skalierung({42.0f, 1.8f, 1.8f}), GELAENDER_GELB, InstanzArt::Gitterrost);
        teil(kulisse, oben * verschiebung({11.0f, -0.4f, 0.0f}) * skalierung({4.5f, 2.4f, 2.4f}), BETON_SPERRE, InstanzArt::Beton);
        teil(kulisse, oben * verschiebung({0.0f, 3.6f, 0.0f}) * skalierung({2.2f, 6.0f, 2.2f}), GELAENDER_GELB, InstanzArt::Normal, Form::Keil);
        // Krankabel
        rohrStrecke(kulisse, {kx, kh + 6.0f, kz}, {kx - 28.0f, kh + 0.5f, kz + 12.0f}, 0.14f, WARN_SCHWARZ, InstanzArt::Normal);
    }

    // Nachbar-Industriehallen mit Sheddächern (Form::Keil) ringsum
    auto nachbarHalle = [&](float x, float z, float bx, float by, float bz, unsigned int farbe, float dreh = 0.0f) {
        const Mat4 b = verschiebung({x, 0.0f, z}) * drehungY(dreh);
        teil(kulisse, b * verschiebung({0.0f, 0.5f * by, 0.0f}) * skalierung({bx, by, bz}), farbe, InstanzArt::Wellblech);
        // 3 Sheddach-Keile oben drauf
        const float teilZ = bz / 3.0f;
        for (int i = -1; i <= 1; ++i) {
            teil(kulisse, b * verschiebung({0.0f, by + 1.8f, static_cast<float>(i) * teilZ}) * skalierung({bx, 3.6f, teilZ}),
                 STAHL_DUNKEL, InstanzArt::Wellblech, Form::Keil);
        }
    };
    nachbarHalle(-45.0f, -88.0f, 52.0f, 14.0f, 28.0f, 0x6D747C, 0.04f);
    nachbarHalle(32.0f, -92.0f, 44.0f, 12.0f, 24.0f, 0x7A7770, -0.06f);
    nachbarHalle(-102.0f, -10.0f, 34.0f, 13.0f, 48.0f, 0x727880, 0.0f);
    nachbarHalle(-96.0f, 52.0f, 42.0f, 11.0f, 26.0f, 0x867E72, 0.12f);
    nachbarHalle(104.0f, 30.0f, 36.0f, 12.0f, 34.0f, 0x6C737B, -0.08f);
    nachbarHalle(10.0f, 92.0f, 56.0f, 11.0f, 24.0f, 0x787A7C, 0.02f);

    // Silo-Batterie im Südosten hinter dem Tanklager
    for (int i = 0; i < 4; ++i) {
        const float sx = 78.0f + 9.0f * static_cast<float>(i);
        box(kulisse, {sx, 11.0f, 74.0f}, {7.4f, 22.0f, 7.4f}, 0xB8B5AC, InstanzArt::Rost, Form::Zylinder);
        box(kulisse, {sx, 22.4f, 74.0f}, {6.8f, 0.9f, 6.8f}, STAHL_DUNKEL, InstanzArt::Rost, Form::Zylinder);
    }

    // Ferne Low-Poly-Hügelkette rund um den Horizont (175..235 m)
    struct Huegel {
        float x, z, b, h, t, dreh;
    };
    const Huegel huegel[] = {
        {-150, -185, 130, 26, 75, 0.25f}, {0, -195, 150, 32, 85, -0.15f}, {165, -180, 140, 28, 80, 0.35f},
        {215, -40, 130, 24, 90, 1.35f},   {210, 110, 145, 30, 85, 1.75f}, {95, 195, 140, 25, 80, 2.95f},
        {-75, 195, 155, 29, 85, -2.85f},  {-205, 115, 135, 24, 80, -1.65f}, {-215, -45, 145, 28, 85, -1.30f},
    };
    for (const Huegel& g : huegel) {
        box(kulisse, {g.x, 0.35f * g.h, g.z}, {g.b, g.h, g.t}, 0x5B6064, InstanzArt::Normal, Form::Keil, g.dreh);
    }
}

bool istTankBlock(const Block& b) {
    // Die 3 Tanks liegen im Südosten (x 33..52, z 25..43), Höhe 8 m oder Band bei y 1.2..1.5
    if (b.mitte.x < 33.0f || b.mitte.x > 52.5f || b.mitte.z < 25.5f || b.mitte.z > 43.0f) return false;
    return b.farbe == 0xC8C8C0 || (b.art == BlockArt::Markierung && b.farbe == 0x8C6F4E);
}

bool istGabelstaplerBlock(const Block& b) {
    // Alle sechs Kollisions-Blöcke jedes Gabelstaplers (Metall in Geländer-Gelb).
    return b.art == BlockArt::Metall && b.farbe == 0xC9A43A;
}

bool istGabelstaplerKoerper(const Block& b) {
    return std::fabs(b.groesse.x - 1.16f) < 0.05f && std::fabs(b.groesse.z - 1.65f) < 0.05f;
}

bool istContainerBlock(const Block& b) {
    if (b.art != BlockArt::Metall || std::fabs(b.groesse.y - 2.6f) > 0.1f) return false;
    const bool zLang = std::fabs(b.groesse.x - 2.44f) < 0.1f && b.groesse.z > 3.5f;
    const bool xLang = std::fabs(b.groesse.z - 2.44f) < 0.1f && b.groesse.x > 3.5f;
    return zLang || xLang;
}

bool istLkwReifenBlock(const Block& b) {
    return b.farbe == 0x3A3C40;
}

} // namespace

void fuegeIndustrieWeltHinzu(const std::vector<Block>& bloecke, std::vector<Instanz>& ziel,
                             std::vector<Instanz>& kulisseOhneSchatten) {
    // Einmalig cachen: Die statische Welt ändert sich während der Runde nie.
    static std::vector<Instanz> statisch;
    static std::vector<Instanz> kulisse;
    static std::size_t gebautFuerAnzahl = 0;

    if (statisch.empty() || gebautFuerAnzahl != bloecke.size()) {
        statisch.clear();
        kulisse.clear();
        statisch.reserve(bloecke.size() + 1100);
        kulisse.reserve(128);
        gebautFuerAnzahl = bloecke.size();

        for (const Block& b : bloecke) {
            // Optisch ersetzte Sonderobjekte (Kollision im Kern passt exakt zu den sichtbaren Teilen)
            if (istTankBlock(b)) continue;
            if (istGabelstaplerBlock(b)) {
                if (istGabelstaplerKoerper(b)) {
                    baueGabelstapler(statisch, {b.mitte.x, b.mitte.y - 0.48f, b.mitte.z + 0.205f});
                }
                continue;
            }
            if (b.art == BlockArt::Gelaender) {
                baueOffenesGelaender(statisch, b);
                continue;
            }
            if (istLkwReifenBlock(b)) {
                // Die groben Reifen-Klötze werden durch runde Zylinder-Räder (in baueGelaendeDeko) ersetzt.
                continue;
            }
            if (b.art == BlockArt::Metall && b.farbe == 0x5A6E58) {
                baueGenerator(statisch, b);
                continue;
            }
            if (b.art == BlockArt::Metall && b.farbe == 0x3D6278) {
                baueMulde(statisch, b);
                continue;
            }
            if (b.art == BlockArt::Kiste && b.farbe == 0xB08A54) {
                baueKabeltrommel(statisch, b);
                continue;
            }
            if (b.art == BlockArt::Wand && b.farbe == 0x8C9196) {
                baueBetonWand(statisch, b);
                continue;
            }
            if (b.art == BlockArt::Wand && b.farbe == 0x7A828A) {
                baueKiosk(statisch, b);
                continue;
            }

            // Boden: dunkler Industrie-Asphalt mit Markierungen
            if (b.art == BlockArt::Boden) {
                teil(statisch, b.lage(), ASPHALT_BODEN, InstanzArt::Asphalt, Form::Quader);
                continue;
            }

            // Rohre (braune Balken an Rohrbrücke & Tanklager) -> runde rostige Zylinder + Flansche!
            if (b.farbe == 0x8C6F4E) {
                const bool entlangX = b.groesse.x >= b.groesse.z;
                const float l = entlangX ? b.groesse.x : b.groesse.z;
                const float d = std::max(b.groesse.y, 0.36f);
                const Vec3 dir = entlangX ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
                rohrStrecke(statisch, b.mitte - dir * (0.5f * l), b.mitte + dir * (0.5f * l), d, ROHR_ROST, InstanzArt::Rost);
                // Flanschringe alle 3,5 m
                const int ringe = std::max(1, static_cast<int>(l / 3.5f));
                for (int i = 1; i < ringe; ++i) {
                    const float u = static_cast<float>(i) / static_cast<float>(ringe) - 0.5f;
                    const Vec3 p = b.mitte + dir * (l * u);
                    rohrStrecke(statisch, p - dir * 0.06f, p + dir * 0.06f, d * 1.24f, STAHL_DUNKEL, InstanzArt::Rost);
                }
                continue;
            }

            // Container -> Wellblech mit abgefasten Kanten + dunkler Stahlrahmen an den Enden (auch gedreht)
            if (istContainerBlock(b)) {
                teil(statisch, b.lage(), b.farbe, InstanzArt::Wellblech, Form::Fase);
                const Mat4 basis = b.ortUndDrehung();
                const bool zLang = b.groesse.z >= b.groesse.x;
                const float l = zLang ? b.groesse.z : b.groesse.x;
                const float w = zLang ? b.groesse.x : b.groesse.z;
                const float rand = 0.5f * l - 0.09f;
                for (float s : {-rand, rand}) {
                    const Vec3 versatz = zLang ? Vec3{0.0f, 0.0f, s} : Vec3{s, 0.0f, 0.0f};
                    const Vec3 groesse = zLang ? Vec3{w + 0.04f, b.groesse.y + 0.02f, 0.14f}
                                               : Vec3{0.14f, b.groesse.y + 0.02f, w + 0.04f};
                    teil(statisch, basis * verschiebung(versatz) * skalierung(groesse), STAHL_DUNKEL, InstanzArt::Rost);
                }
                continue;
            }

            // Holzkisten -> Holz-Oberfläche mit abgefasten Kanten
            if (b.art == BlockArt::Kiste) {
                const unsigned int f = (b.farbe == 0xA7A39A) ? HOLZ_HELL : (b.farbe == 0x8F8B82 ? HOLZ_DUNKEL : b.farbe);
                teil(statisch, b.lage(), f, InstanzArt::Holz, Form::Fase);
                continue;
            }

            // Lkw & Anhänger -> abgeschrägte Kanten + Wellblech/Metall
            if (b.art == BlockArt::Metall && (b.farbe == 0xD8D8D0 || b.farbe == 0x3E6A8C)) {
                teil(statisch, b.lage(), b.farbe, b.farbe == 0xD8D8D0 ? InstanzArt::Wellblech : InstanzArt::Normal, Form::Fase);
                continue;
            }

            // Laufsteg, Rohrbrücke & Metalltreppen -> Gitterrost
            if (b.art == BlockArt::Metall) {
                teil(statisch, b.lage(), STAHL_DUNKEL, InstanzArt::Gitterrost, Form::Quader);
                continue;
            }

            // Wände, Büro, Sperren, Rampen, Halle -> Beton mit Fugen & Flecken
            unsigned int farbe = b.farbe;
            if (b.farbe == 0x6F7276) farbe = BETON_ZAUN;
            else if (b.farbe == 0x7D8A96) farbe = BETON_HALLE;
            else if (b.farbe == 0xB5AFA2) farbe = BETON_BUERO;
            else if (b.farbe == 0x9E998D) farbe = BETON_DECKE;
            else if (b.farbe == 0x9C9FA3) farbe = BETON_SPERRE;
            const InstanzArt art = (b.farbe == 0x5F6670 || b.farbe == 0x4F5A66) ? InstanzArt::Gitterrost : InstanzArt::Beton;
            teil(statisch, b.lage(), farbe, art, Form::Quader);
        }

        // Die drei runden Industrie-Tanks im Tanklager (exakte Orte aus karte_industrie.cpp)
        baueRundenTank(statisch, 38.0f, 30.0f, 3.35f, 8.0f);
        baueRundenTank(statisch, 48.0f, 30.0f, 3.35f, 8.0f);
        baueRundenTank(statisch, 43.0f, 38.5f, 3.35f, 8.0f);

        // Deko auf dem Gelände + Kulisse am Horizont
        baueGelaendeDeko(statisch);
        baueKulisse(kulisse);
    }

    ziel.insert(ziel.end(), statisch.begin(), statisch.end());
    kulisseOhneSchatten.insert(kulisseOhneSchatten.end(), kulisse.begin(), kulisse.end());
}

void fuegeHallenStaubHinzu(std::vector<WeichesTeilchen>& weich, bool waermebild) {
    if (waermebild) return;
    // Warme, ganz dezente Licht-Staubwolken unter den Dachträgern und Hallenlampen.
    // Fest im Raum (ohne Zeit -> 100 % pixelgleich beim Abspielen).
    float warm[3];
    linearAus(0xFFE5B8, warm);
    struct LichtFleck {
        float x, y, z, rx, ry, rz, saat;
    };
    const LichtFleck flecken[] = {
        {-16.0f, 5.2f, -31.0f, 5.5f, 4.2f, 5.5f, 1.3f},
        {-4.0f, 5.0f, -29.0f, 6.0f, 4.4f, 6.0f, 4.7f},
        {7.5f, 5.2f, -28.0f, 5.5f, 4.2f, 5.5f, 8.1f},
        {-9.0f, 4.6f, -21.0f, 6.5f, 4.0f, 5.5f, 12.4f},
        {4.0f, 4.8f, -21.0f, 6.0f, 4.0f, 5.5f, 17.9f},
    };
    for (const LichtFleck& f : flecken) {
        const Mat4 lage = verschiebung({f.x, f.y, f.z}) * skalierung({2.0f * f.rx, 2.0f * f.ry, 2.0f * f.rz});
        // Hauchzarte Dichte (0,0055 pro Meter), rein atmosphärisch – stört die Sicht in der Halle nicht.
        weich.push_back(macheWeich(lage, warm, 0.0055f, 0.80f, 0.65f, 0.55f, f.saat));
    }
}

} // namespace milly
