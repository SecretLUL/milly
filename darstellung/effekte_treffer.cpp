// Effekte: Treffer auf Flächen und Gegner (Löcher, Teilchen, Blut) sowie Hülsen und leere Magazine.
#include "darstellung/effekte.h"

#include "darstellung/effekte_intern.h"
#include "darstellung/einstellungen.h"
#include "darstellung/farbe.h"
#include "darstellung/szenenbild.h"
#include "kern/ereignis.h"
#include "kern/figuren.h"
#include "kern/takt.h"
#include "kern/welt.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace effekte_intern;

namespace {

// Lage auf einer Fläche: z zeigt aus der Fläche heraus, x und y liegen in ihr.
Mat4 flaechenBasis(Vec3 ort, Vec3 normale) {
    const Vec3 z = normiert(normale);
    const Vec3 x = normiert(kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z));
    const Vec3 y = kreuz(z, x);
    Mat4 m;
    m.m[0] = x.x, m.m[1] = x.y, m.m[2] = x.z;
    m.m[4] = y.x, m.m[5] = y.y, m.m[6] = y.z;
    m.m[8] = z.x, m.m[9] = z.y, m.m[10] = z.z;
    m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
    return m;
}

// Normale der Seite eines Quaders, die dem Punkt am nächsten liegt (für das Austrittsloch).
Vec3 naechsteSeite(const Block& b, Vec3 p) {
    Vec3 achse[3];
    achsenVon(b, achse);
    const float halb[3] = {0.5f * b.groesse.x, 0.5f * b.groesse.y, 0.5f * b.groesse.z};
    int beste = 0;
    float besterAnteil = -1.0f;
    float vorzeichen = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float w = skalar(p - b.mitte, achse[i]) / std::max(halb[i], 1.0e-4f);
        if (std::fabs(w) > besterAnteil) {
            besterAnteil = std::fabs(w);
            beste = i;
            vorzeichen = w < 0.0f ? -1.0f : 1.0f;
        }
    }
    return achse[beste] * vorzeichen;
}

float huelsenRadius(int typ) {
    if (typ == 3) return 0.0065f; // Sniper-Einschub
    return typ == 2 ? 0.0105f : 0.0049f;
}

} // namespace

Flaeche flaecheVon(BlockArt art) {
    switch (art) {
    case BlockArt::Metall:
    case BlockArt::Gelaender: return Flaeche::Metall;
    case BlockArt::Kiste: return Flaeche::Holz;
    case BlockArt::Zielscheibe:
    case BlockArt::Zielwand: return Flaeche::Ziel;
    case BlockArt::Boden:
    case BlockArt::Wand:
    case BlockArt::Rampe:
    case BlockArt::Kletterwand:
    case BlockArt::Markierung: return Flaeche::Beton;
    }
    return Flaeche::Beton;
}

void Effekte::blutfleck(const Mat4& basis, float breite, float laenge, float drehung, float wachsen, bool stern,
                        double start) {
    Blutfleck f;
    f.start = start;
    f.basis = basis;
    f.breite = breite;
    f.laenge = laenge;
    f.drehung = drehung;
    f.hoehe = bereich(0.0016f, 0.0042f);
    f.wachsen = wachsen;
    f.stern = stern;
    blutflecken_.push_back(f);
}

void Effekte::gegnerTreffer(const Welt& welt, Vec3 ort, Vec3 richtung, float staerke, int art, int blut, double zeit) {
    const bool panzer = (art & 1) != 0, puppe = (art & 4) != 0;
    const bool kopf = (art & 2) != 0, kill = (art & 8) != 0;
    const bool wolke = blut >= 1;
    const Vec3 flug = laenge(richtung) > 1.0e-4f ? normiert(richtung) : Vec3{0.0f, 0.0f, 1.0f};
    const float menge = std::clamp(staerke, 0.3f, 1.0f);
    auto anzahl = [&](float grund) { return std::max(1, static_cast<int>(std::lround(grund * (0.6f + 0.6f * menge)))); };
    auto neu = [&](float dauer) -> Teilchen& {
        Teilchen& t = teilchen_.emplace_back();
        t.start = zeit;
        t.dauer = dauer;
        t.ort = ort;
        return t;
    };

    if (panzer) {
        // Funken: kurzer Blitz und helle Striche, die zum Schützen hin abprallen.
        Teilchen& blitz = neu(0.05f);
        blitz.schwere = 0.0f;
        blitz.form = {0.06f, 0.06f, 0.06f};
        blitz.art = InstanzArt::Leuchtend;
        blitz.verlauf = 3;
        linearAus(0xFFF2CC, blitz.farbe);
        for (int i = 0; i < anzahl(7.0f); ++i) {
            Teilchen& t = neu(bereich(0.10f, 0.26f));
            t.tempo = normiert(-flug * 0.8f + zufallsRichtung() * 0.75f) * bereich(3.0f, 7.0f);
            t.bremse = 1.4f;
            t.schwere = SCHWERE;
            t.form = {0.0055f, 0.0055f, 0.03f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFE7A6 : 0xFFB24E, t.farbe);
        }
        // Ein tödlicher Treffer durch die Panzerung blutet trotzdem (M5e, nur bei „Viel“).
        if (!(kill && blut >= 2 && !puppe)) return;
    }
    if (puppe) {
        // Übungspuppe: ein Wölkchen Staub und ein paar helle Stofffetzen.
        for (int i = 0; i < anzahl(3.0f); ++i) {
            Teilchen& t = neu(bereich(0.35f, 0.6f));
            t.tempo = normiert(-flug * 0.5f + zufallsRichtung() * 0.7f) * bereich(0.5f, 1.4f);
            t.bremse = 4.5f;
            t.schwere = -0.3f;
            const float g = bereich(0.04f, 0.07f);
            t.form = {g, g, g};
            t.verlauf = 1;
            t.dreh = bereich(0.0f, 6.0f);
            t.drehTempo = bereich(-2.5f, 2.5f);
            linearAus(0xD8CDB4, t.farbe);
        }
        for (int i = 0; i < anzahl(4.0f); ++i) {
            Teilchen& t = neu(bereich(0.35f, 0.6f));
            t.tempo = normiert(flug * 0.6f + zufallsRichtung() * 0.8f) * bereich(1.0f, 2.5f);
            t.bremse = 2.5f;
            t.schwere = 3.0f;
            t.form = {bereich(0.015f, 0.03f), 0.004f, bereich(0.015f, 0.03f)};
            t.dreh = bereich(0.0f, 6.0f);
            t.drehTempo = bereich(-9.0f, 9.0f);
            linearAus(zufall() < 0.5f ? 0xE07A2E : 0xC9B99A, t.farbe);
        }
        return;
    }
    if (!wolke) return; // in den Einstellungen abgeschaltet
    // Rote Wolke aus kleinen, eckigen Teilchen: ein Teil spritzt in Flugrichtung weiter, ein Teil zurück.
    // Sie wächst kurz und ist nach einer Viertelsekunde weg; nichts bleibt an Boden oder Wand.
    static const unsigned int ROT[3] = {0x9E1A1A, 0x7A1010, 0xB82424};
    for (int i = 0; i < anzahl(7.0f); ++i) {
        Teilchen& t = neu(bereich(0.14f, 0.26f));
        const Vec3 grund = zufall() < 0.6f ? flug : -flug * 0.7f;
        t.tempo = normiert(grund + zufallsRichtung() * 0.7f) * bereich(0.8f, 2.4f) * (0.7f + 0.5f * menge);
        t.bremse = 7.0f;
        t.schwere = 1.5f;
        const float g = bereich(0.025f, 0.05f) * (0.8f + 0.4f * menge);
        t.form = {g, g, g};
        t.verlauf = 1;
        t.dreh = bereich(0.0f, 6.0f);
        t.drehTempo = bereich(-4.0f, 4.0f);
        linearAus(ROT[static_cast<int>(zufall() * 2.999f)], t.farbe);
    }
    if (blut < 2) return;

    // ----- M5e, Einstellung „Viel“: Spritzer, Blutstoß beim Kill, Flecken an Boden und Wand ---------------------
    const std::vector<Block>& bloecke = welt.bloecke();
    float boden = 0.0f;
    const bool mitBoden = bodenUnter(bloecke, ort + Vec3{0.0f, 0.2f, 0.0f}, &boden) && ort.y - boden < 3.0f;
    Vec3 flach{flug.x, 0.0f, flug.z};
    flach = laenge(flach) > 0.15f ? normiert(flach) : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 quer{flach.z, 0.0f, -flach.x};

    // Tropfen: fliegen in Schussrichtung weiter, fallen und bleiben kurz am Boden liegen.
    auto tropfen = [&](int n, float tempoMin, float tempoMax, float streuung, float hoch, float gMin, float gMax) {
        for (int i = 0; i < n; ++i) {
            Teilchen& t = neu(bereich(0.45f, 0.95f));
            t.tempo = normiert(flug + zufallsRichtung() * streuung) * bereich(tempoMin, tempoMax) +
                      Vec3{0.0f, bereich(0.0f, hoch), 0.0f};
            t.bremse = 0.9f;
            t.schwere = SCHWERE;
            if (mitBoden) t.bodenY = boden + 0.012f;
            const float g = bereich(gMin, gMax);
            t.form = {g, g, 1.5f * g};
            t.dreh = bereich(0.0f, 6.0f);
            t.drehTempo = bereich(-7.0f, 7.0f);
            linearAus(ROT[static_cast<int>(zufall() * 2.999f)], t.farbe);
        }
    };
    if (kill) {
        tropfen(anzahl(22.0f), 2.2f, 6.5f, 0.55f, 1.8f, 0.026f, 0.055f);
        // Kurzer roter Stoß: größere Teilchen, die schnell vergehen.
        for (int i = 0; i < anzahl(10.0f); ++i) {
            Teilchen& t = neu(bereich(0.30f, 0.50f));
            t.tempo = normiert(flug + zufallsRichtung() * 0.6f) * bereich(1.2f, 4.2f);
            t.bremse = 5.0f;
            t.schwere = 2.5f;
            const float g = bereich(0.08f, 0.15f);
            t.form = {g, g, g};
            t.verlauf = 1;
            t.dreh = bereich(0.0f, 6.0f);
            t.drehTempo = bereich(-4.0f, 4.0f);
            linearAus(ROT[static_cast<int>(zufall() * 2.999f)], t.farbe);
        }
        // Kopfschuss-Kill: dazu ein Schwall nach oben und hinten.
        if (kopf) {
            for (int i = 0; i < anzahl(10.0f); ++i) {
                Teilchen& t = neu(bereich(0.5f, 0.95f));
                t.tempo = normiert(flug * 0.5f + Vec3{0.0f, 1.0f, 0.0f} + zufallsRichtung() * 0.55f) * bereich(2.0f, 4.6f);
                t.bremse = 0.9f;
                t.schwere = SCHWERE;
                if (mitBoden) t.bodenY = boden + 0.012f;
                const float g = bereich(0.024f, 0.050f);
                t.form = {g, g, 1.5f * g};
                t.dreh = bereich(0.0f, 6.0f);
                t.drehTempo = bereich(-7.0f, 7.0f);
                linearAus(ROT[static_cast<int>(zufall() * 2.999f)], t.farbe);
            }
        }
    } else {
        tropfen(anzahl(6.0f), 1.4f, 4.0f, 0.45f, 1.0f, 0.016f, 0.030f);
    }

    // Flecken am Boden: beim Kill ein großer dort, wo der Körper hinfällt, und Spritzer in Schussrichtung.
    // Die Achsen der Bodenfläche: x zeigt nach +Z der Welt, y nach +X (siehe flaechenBasis).
    auto bodenFleck = [&](Vec3 p, float breite, float lang, float drehung, float wachsen, bool stern, float spaeter) {
        float h = 0.0f;
        if (!bodenUnter(bloecke, {p.x, ort.y + 0.2f, p.z}, &h) || ort.y - h > 3.0f) return;
        // Auf einer Rampe liegt der Fleck schräg auf (Oberseite des Quaders darunter).
        Vec3 n{0.0f, 1.0f, 0.0f};
        if (const Block* unten = blockAn(bloecke, {p.x, h - 0.01f, p.z})) {
            const Vec3 seite = naechsteSeite(*unten, {p.x, h, p.z});
            if (seite.y > 0.5f) n = seite;
        }
        blutfleck(flaechenBasis({p.x, h, p.z}, n), breite, lang, drehung, wachsen, stern, zeit + static_cast<double>(spaeter));
    };
    const float inSchussrichtung = std::atan2(-flach.z, flach.x); // dreht die lange Seite eines Flecks in Schussrichtung
    if (kill) {
        const float gross = bereich(0.34f, 0.50f);
        bodenFleck(ort + flach * bereich(0.5f, 0.9f), gross, gross * bereich(0.8f, 1.15f), bereich(0.0f, 3.0f), 0.9f, true,
                   0.25f);
        const int spritzer = 4 + static_cast<int>(zufall() * 3.999f);
        for (int i = 0; i < spritzer; ++i) {
            const float weit = bereich(0.6f, 2.8f);
            const float b = bereich(0.05f, 0.13f);
            bodenFleck(ort + flach * weit + quer * (bereich(-0.3f, 0.3f) * weit), b, b * bereich(1.4f, 2.6f),
                       inSchussrichtung + bereich(-0.25f, 0.25f), 0.06f, zufall() < 0.5f, 0.22f + 0.07f * weit);
        }
    } else if (zufall() < 0.45f) {
        const float b = bereich(0.035f, 0.07f);
        bodenFleck(ort + flach * bereich(0.3f, 1.1f) + quer * bereich(-0.25f, 0.25f), b, b * bereich(1.0f, 1.8f),
                   inSchussrichtung, 0.05f, false, 0.4f);
    }

    // Spritzer an der Wand (oder am Boden) hinter dem Getroffenen: die nächste Fläche in Schussrichtung.
    const float reichweite = kill ? 3.6f : 1.8f;
    float naechste = reichweite;
    const Block* wand = nullptr;
    for (const Block& b : bloecke) {
        const Vec3 d = b.mitte - ort;
        const float radius = 0.5f * laenge(b.groesse) + reichweite;
        if (skalar(d, d) > radius * radius) continue;
        const float abstand = strahlTrifftQuader(ort, flug, b.lage());
        if (abstand >= 0.05f && abstand < naechste) {
            naechste = abstand;
            wand = &b;
        }
    }
    if (wand) {
        const Vec3 treffer = ort + flug * naechste;
        const Vec3 n = naechsteSeite(*wand, treffer);
        const Mat4 basis = flaechenBasis(treffer, n);
        const Vec3 bx{basis.m[0], basis.m[1], basis.m[2]}, by{basis.m[4], basis.m[5], basis.m[6]};
        const bool senkrecht = std::fabs(n.y) < 0.6f; // eine Wand: Dort läuft es nach unten
        const float nah = 1.0f - naechste / reichweite;  // je näher die Fläche, desto mehr kommt an
        const double an = zeit + static_cast<double>(0.05f * naechste);
        auto anDerWand = [&](float streuung, float bMin, float bMax, bool stern) {
            const float b = bereich(bMin, bMax);
            const bool laeuft = senkrecht && zufall() < 0.45f;
            const float lang = b * (laeuft ? bereich(1.8f, 3.2f) : bereich(0.8f, 1.3f));
            Vec3 p = treffer + bx * bereich(-streuung, streuung) + by * bereich(-streuung, streuung);
            // by zeigt an einer Wand nach oben oder unten; ein laufender Tropfen hängt unter seinem Anfang.
            if (laeuft) p = p - Vec3{0.0f, 0.3f * lang, 0.0f};
            blutfleck(flaechenBasis(p, n), b, lang, laeuft ? 0.0f : bereich(0.0f, 3.0f), 0.07f, stern && !laeuft, an);
        };
        if (kill) {
            anDerWand(0.06f, 0.16f + 0.14f * nah, 0.22f + 0.18f * nah, true);
            const int kleine = 3 + static_cast<int>(std::lround(5.0f * nah));
            for (int i = 0; i < kleine; ++i) anDerWand(0.22f + 0.12f * naechste, 0.04f, 0.12f, zufall() < 0.4f);
        } else {
            anDerWand(0.08f + 0.08f * naechste, 0.03f, 0.075f, false);
            if (zufall() < nah) anDerWand(0.10f + 0.08f * naechste, 0.025f, 0.05f, false);
        }
    }
    // Ein paar Tröpfchen, die nach hinten wegfliegen und schrumpfen, bevor sie irgendwo ankommen.
    for (int i = 0; i < anzahl(3.0f); ++i) {
        Teilchen& t = neu(bereich(0.16f, 0.24f));
        t.tempo = normiert(flug + zufallsRichtung() * 0.5f) * bereich(2.5f, 4.5f);
        t.bremse = 2.0f;
        t.schwere = SCHWERE;
        const float g = bereich(0.010f, 0.018f);
        t.form = {g, g, g};
        t.dreh = bereich(0.0f, 6.0f);
        t.drehTempo = bereich(-8.0f, 8.0f);
        linearAus(0x6E0C0C, t.farbe);
    }
}

void Effekte::magazin(const Welt& welt, int klasse, const Einstellungen& einstellungen, float seitenverhaeltnis,
                      double zeit) {
    Auswurf a;
    if (!magazinPunkt(welt, welt.zustand().spiel, einstellungen, seitenverhaeltnis, &a)) return;
    const WaffenKlasse k = static_cast<WaffenKlasse>(klasse);
    Magazin m;
    m.start = zeit;
    m.typ = istPistole(k)                                                            ? 2
            : (k == WaffenKlasse::Mp || k == WaffenKlasse::P90 || k == WaffenKlasse::Vector) ? 1
            : k == WaffenKlasse::Scharfschuetze                                              ? 3
            : k == WaffenKlasse::Lmg                                                         ? 4
                                                                                             : 0;
    m.p0 = a.ort;
    // Es fällt nach unten, etwas zur Seite und mit dem Tempo des Spielers.
    m.v0 = a.oben * bereich(-0.6f, -0.2f) + a.rechts * bereich(-0.15f, 0.25f) + a.vorn * bereich(0.0f, 0.3f) +
           welt.zustand().spiel.spieler.bewegt;
    m.gier = std::atan2(a.vorn.x, a.vorn.z) + bereich(-0.4f, 0.4f);
    m.kippTempo = bereich(4.0f, 7.0f) * (zufall() < 0.5f ? -1.0f : 1.0f);
    const float r = m.typ == 2 ? 0.012f : 0.015f; // halbe Dicke: so hoch liegt die Mitte über dem Boden
    float boden = 0.0f;
    m.landet = bodenUnter(welt.bloecke(), m.p0 + Vec3{0.0f, 0.05f, 0.0f}, &boden);
    if (m.landet) {
        const float hoehe = std::max(m.p0.y - (boden + r), 0.0f);
        const float t1 = (m.v0.y + std::sqrt(m.v0.y * m.v0.y + 2.0f * SCHWERE * hoehe)) / SCHWERE;
        m.tLande = std::max(t1, 0.02f);
        m.p1 = {m.p0.x + m.v0.x * m.tLande, boden + r, m.p0.z + m.v0.z * m.tLande};
        const float aufprall = std::fabs(m.v0.y - SCHWERE * m.tLande);
        m.v1 = {m.v0.x * 0.3f, aufprall * 0.18f, m.v0.z * 0.3f};
        const float d = 2.0f * m.v1.y / SCHWERE;
        m.tLiegt = m.tLande + d;
        m.p2 = {m.p1.x + m.v1.x * d, boden + r, m.p1.z + m.v1.z * d};
    }
    magazine_.push_back(m);
}

void Effekte::einschlag(const Welt& welt, Vec3 ort, Vec3 normale, Vec3 richtung, float staerke, bool austritt,
                        double zeit) {
    const std::vector<Block>& bloecke = welt.bloecke();
    const bool mitRichtung = laenge(richtung) > 0.5f;
    const Vec3 flug = mitRichtung ? normiert(richtung) : Vec3{0.0f, 0.0f, 1.0f};

    // Welche Fläche wurde getroffen?
    const Block* block = nullptr;
    Vec3 n = normale;
    bool mitLoch = true;
    if (austritt) {
        block = blockAn(bloecke, ort - flug * 0.01f);
        n = block ? naechsteSeite(*block, ort) : flug;
    } else if (laenge(normale) > 0.5f) {
        block = blockAn(bloecke, ort - normale * 0.01f);
    } else {
        // Keine Fläche der Map (ein Fass): nur Funken, kein Loch.
        n = flug * -1.0f;
        mitLoch = false;
    }
    n = normiert(n);
    Flaeche flaeche = block ? flaecheVon(block->art) : (mitLoch ? Flaeche::Beton : Flaeche::Metall);
    const unsigned int farbe = block ? block->farbe : 0x707070u;
    if (flaeche == Flaeche::Ziel) mitLoch = false; // Zielscheiben haben ihre eigenen Marken aus dem Spielkern

    // --- Loch -------------------------------------------------------------------------
    if (mitLoch) {
        Loch loch;
        loch.start = zeit;
        loch.basis = flaechenBasis(ort, n);
        loch.drehung = bereich(0.0f, 0.5f * PI);
        unsigned int ring = dunkler(farbe, 0.55f), mitte = 0x161616;
        switch (flaeche) {
        case Flaeche::Metall:
            loch.groesse = 0.034f;
            loch.kern = 0.45f;
            ring = 0xA7ABB0; // blank gekratztes Metall
            mitte = 0x1C1D1F;
            break;
        case Flaeche::Holz:
            loch.groesse = 0.040f;
            loch.kern = 0.45f;
            ring = mischeFarbe(farbe, 0xD9BC8C, 0.55f); // frisches, helles Holz
            mitte = 0x24180F;
            break;
        default:
            loch.groesse = 0.052f;
            loch.kern = 0.40f;
            break;
        }
        if (austritt) loch.groesse *= 1.3f; // das Austrittsloch ist ausgefranster
        loch.groesse *= bereich(0.85f, 1.15f);
        linearAus(ring, loch.ring);
        linearAus(mitte, loch.mitte);
        loecher_.push_back(loch);
    }

    // --- Teilchen -------------------------------------------------------------------------
    // Richtung, in die es spritzt: aus der Fläche heraus, beim Eintritt etwas in Richtung des Abpralls.
    const Vec3 abprall = normiert(flug - n * (2.0f * skalar(flug, n)));
    const Vec3 spritz = austritt ? flug : normiert(n * 0.75f + abprall * 0.25f);
    const float menge = std::clamp(staerke, 0.3f, 1.5f);
    auto anzahl = [&](float grund) { return std::max(1, static_cast<int>(std::lround(grund * menge))); };

    float boden = -1.0e6f;
    if (flaeche != Flaeche::Metall) {
        float h = 0.0f;
        if (bodenUnter(bloecke, ort + n * 0.05f, &h)) boden = h + 0.01f;
    }

    auto neu = [&](float dauer) -> Teilchen& {
        Teilchen& t = teilchen_.emplace_back();
        t.start = zeit;
        t.dauer = dauer;
        t.ort = ort + n * 0.02f;
        t.bodenY = boden;
        return t;
    };

    if (flaeche == Flaeche::Metall) {
        // Funken: helle Striche, die abprallen und fallen; dazu ein kurzer Blitz.
        Teilchen& blitz = neu(0.05f);
        blitz.tempo = {};
        blitz.schwere = 0.0f;
        blitz.form = {0.05f, 0.05f, 0.05f};
        blitz.art = InstanzArt::Leuchtend;
        blitz.verlauf = 3;
        linearAus(0xFFF2CC, blitz.farbe);
        for (int i = 0; i < anzahl(9.0f); ++i) {
            Teilchen& t = neu(bereich(0.12f, 0.34f));
            const Vec3 r = zufallsRichtung();
            const float tempo = bereich(3.0f, 7.5f);
            t.tempo = normiert(spritz + r * 0.65f) * tempo;
            t.bremse = 1.2f;
            t.schwere = SCHWERE;
            t.form = {0.0055f, 0.0055f, 0.03f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFE7A6 : 0xFFB24E, t.farbe);
        }
        for (int i = 0; i < anzahl(1.0f); ++i) {
            Teilchen& t = neu(bereich(0.3f, 0.5f));
            t.tempo = normiert(spritz + zufallsRichtung() * 0.5f) * bereich(0.5f, 1.2f);
            t.bremse = 4.0f;
            t.schwere = -0.2f;
            const float g = bereich(0.025f, 0.04f);
            t.form = {g, g, g};
            t.verlauf = 1;
            t.dreh = bereich(0.0f, 6.0f);
            t.drehTempo = bereich(-2.0f, 2.0f);
            linearAus(0x6A6C6E, t.farbe);
        }
        if (!austritt) {
            const float verz = static_cast<float>(zeit - (static_cast<double>(welt.zustand().takt) - 1.0) * TAKT_DAUER);
            EffektKlang klang;
            klang.klang = Klang::EinschlagMetall;
            klang.ort = ort;
            klang.lautstaerke = 0.78f * menge;
            klang.tonhoehe = 0.90f + 0.22f * klangZufall01();
            klang.verzoegerung = verz;
            klaenge_.push_back(klang);
            // M5c: Querschläger bei flachem Auftreffwinkel auf Metall (~32 %).
            const float winkel = std::fabs(skalar(normiert(richtung), normiert(normale)));
            if (winkel < 0.74f && klangZufall01() < 0.32f) {
                EffektKlang quer;
                quer.klang = Klang::Querschlaeger;
                quer.ort = ort;
                quer.lautstaerke = 0.65f * menge;
                quer.tonhoehe = 0.92f + 0.18f * klangZufall01();
                quer.verzoegerung = verz + 0.015f;
                klaenge_.push_back(quer);
            }
        }
        return;
    }

    // M5c: Einschlag-Klang passend zum Material (Holz vs. Beton/Ziel).
    if (!austritt) {
        EffektKlang klang;
        klang.klang = flaeche == Flaeche::Holz ? Klang::EinschlagHolz : Klang::Einschlag;
        klang.ort = ort;
        klang.lautstaerke = menge;
        klang.tonhoehe = 0.90f + 0.20f * klangZufall01();
        klang.verzoegerung = static_cast<float>(zeit - (static_cast<double>(welt.zustand().takt) - 1.0) * TAKT_DAUER);
        klaenge_.push_back(klang);
    }

    // Beton, Holz und Ziele: Staubwolke ...
    const unsigned int staubFarbe = flaeche == Flaeche::Holz ? mischeFarbe(farbe, 0xC9B28C, 0.6f) : mischeFarbe(farbe, 0xD6D2C8, 0.6f);
    for (int i = 0; i < anzahl(flaeche == Flaeche::Ziel ? 2.0f : 4.0f); ++i) {
        Teilchen& t = neu(bereich(0.55f, 0.95f));
        t.tempo = normiert(spritz + zufallsRichtung() * 0.6f) * bereich(0.6f, 1.9f);
        t.bremse = 4.5f;
        t.schwere = -0.35f; // steigt langsam auf
        const float g = bereich(0.045f, 0.085f);
        t.form = {g, g, g};
        t.verlauf = 1;
        t.dreh = bereich(0.0f, 6.0f);
        t.drehTempo = bereich(-2.5f, 2.5f);
        linearAus(mischeFarbe(staubFarbe, 0xFFFFFF, bereich(0.0f, 0.15f)), t.farbe);
    }
    // ... und Brocken (Beton) oder Splitter (Holz), die herausfliegen und fallen.
    const bool holz = flaeche == Flaeche::Holz;
    for (int i = 0; i < anzahl(holz ? 6.0f : (flaeche == Flaeche::Ziel ? 3.0f : 5.0f)); ++i) {
        Teilchen& t = neu(bereich(0.5f, 0.85f));
        t.tempo = normiert(spritz + zufallsRichtung() * 0.75f) * bereich(1.2f, 3.0f);
        t.bremse = 1.2f;
        t.schwere = SCHWERE;
        if (holz) {
            t.form = {0.006f, 0.006f, bereich(0.035f, 0.07f)};
            linearAus(mischeFarbe(farbe, 0xE2C796, bereich(0.4f, 0.7f)), t.farbe);
        } else {
            const float g = bereich(0.012f, 0.026f);
            t.form = {g, 0.8f * g, 1.1f * g};
            linearAus(flaeche == Flaeche::Ziel ? mischeFarbe(farbe, 0xFFFFFF, 0.4f) : dunkler(farbe, bereich(0.6f, 0.85f)), t.farbe);
        }
        t.dreh = bereich(0.0f, 6.0f);
        t.drehTempo = bereich(-18.0f, 18.0f);
    }
}

void Effekte::huelse(const Welt& welt, int klasse, const Einstellungen& einstellungen, float seitenverhaeltnis,
                     double zeit) {
    Auswurf a;
    if (!hatSpielregeln(welt.szene()) || !auswurfPunkt(welt, welt.zustand().spiel, einstellungen, seitenverhaeltnis, &a)) return;
    const WaffenKlasse k = static_cast<WaffenKlasse>(klasse);

    Huelse h;
    h.start = zeit;
    h.typ = (k == WaffenKlasse::Schrotflinte || k == WaffenKlasse::Aa12) ? 2
            : k == WaffenKlasse::Scharfschuetze                          ? 3
            : (k == WaffenKlasse::Sturmgewehr || k == WaffenKlasse::Lmg || k == WaffenKlasse::Dmr ||
               k == WaffenKlasse::SturmgewehrLeise || k == WaffenKlasse::Deagle)
                ? 0
                : 1;
    // Flugrichtung: vor allem nach rechts, nur wenig nach oben (sonst steigt die Hülse direkt vor
    // dem Auge über die Waffe und verdeckt das Ziel), dazu das Tempo des Spielers.
    float rechts = bereich(2.6f, 3.4f), oben = bereich(0.45f, 0.85f), vorn = bereich(-0.35f, 0.05f);
    if (istPistole(k)) {
        rechts = bereich(2.0f, 2.8f), oben = bereich(0.8f, 1.3f), vorn = bereich(-0.3f, 0.0f);
    } else if (k == WaffenKlasse::Mp || k == WaffenKlasse::P90 || k == WaffenKlasse::Vector) {
        rechts = bereich(2.4f, 3.2f), oben = bereich(0.4f, 0.8f), vorn = bereich(-0.15f, 0.2f);
    } else if (k == WaffenKlasse::Schrotflinte || k == WaffenKlasse::Aa12) {
        rechts = bereich(1.6f, 2.2f), oben = bereich(0.5f, 0.9f), vorn = bereich(-0.2f, 0.1f);
    } else if (k == WaffenKlasse::Scharfschuetze) {
        rechts = bereich(1.5f, 2.1f), oben = bereich(0.7f, 1.1f), vorn = bereich(-0.30f, -0.05f); // Sniper-Einschub
    }
    const Vec3 v0 = a.rechts * rechts + a.oben * oben + a.vorn * vorn + welt.zustand().spiel.spieler.bewegt;
    const Vec3 p0 = a.ort;
    h.gier = std::atan2(a.vorn.x, a.vorn.z) + bereich(-0.3f, 0.3f);
    h.gierTempo = bereich(-9.0f, 9.0f);
    h.rollTempo = (zufall() < 0.5f ? -1.0f : 1.0f) * bereich(16.0f, 30.0f);
    h.tonhoehe = (h.typ == 2 ? 1.15f : (h.typ == 1 ? 3.0f : (h.typ == 3 ? 2.1f : 2.6f))) * bereich(0.93f, 1.07f);
    h.p[0] = p0;
    h.v[0] = v0;

    // Wo landet sie? Erst der Boden unter dem Auswurf, dann der unter der Landestelle.
    const float r = huelsenRadius(h.typ);
    auto landezeit = [&](float bodenY) {
        const float hoehe = std::max(p0.y - (bodenY + r), 0.0f);
        return (v0.y + std::sqrt(v0.y * v0.y + 2.0f * SCHWERE * hoehe)) / SCHWERE;
    };
    float boden = 0.0f;
    const std::vector<Block>& bloecke = welt.bloecke();
    h.landet = bodenUnter(bloecke, p0 + Vec3{0.0f, 0.05f, 0.0f}, &boden);
    if (h.landet) {
        float t1 = landezeit(boden);
        float boden2 = 0.0f;
        const Vec3 lande{p0.x + v0.x * t1, p0.y + 0.05f, p0.z + v0.z * t1};
        if (bodenUnter(bloecke, lande, &boden2) && std::fabs(boden2 - boden) > 0.01f) {
            boden = boden2;
            t1 = landezeit(boden);
        }
        // Flug, zwei Aufpraller, dann liegt sie.
        h.t[1] = std::max(t1, 0.02f);
        h.p[1] = {p0.x + v0.x * h.t[1], boden + r, p0.z + v0.z * h.t[1]};
        const float aufprall = std::fabs(v0.y - SCHWERE * h.t[1]);
        h.v[1] = {v0.x * 0.45f, aufprall * bereich(0.28f, 0.4f), v0.z * 0.45f};
        const float d1 = 2.0f * h.v[1].y / SCHWERE;
        h.t[2] = h.t[1] + d1;
        h.p[2] = {h.p[1].x + h.v[1].x * d1, boden + r, h.p[1].z + h.v[1].z * d1};
        h.v[2] = {h.v[1].x * 0.5f, h.v[1].y * 0.3f, h.v[1].z * 0.5f};
        const float d2 = 2.0f * h.v[2].y / SCHWERE;
        h.t[3] = h.t[2] + d2;
        h.p[3] = {h.p[2].x + h.v[2].x * d2, boden + r, h.p[2].z + h.v[2].z * d2};
    }
    huelsen_.push_back(h);
}

} // namespace milly
