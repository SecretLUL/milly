// Effekte: Explosionen, Feuer und Rauch (auch Molotov, RPG-Abschuss, Feuerfelder, Raketen und brennende Gegner).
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

// ---------------------------------------------------------------------------------------------
// M5a, Schritt 5: Explosionen, Feuer, Rauch
// ---------------------------------------------------------------------------------------------

Effekte::Schwaden& Effekte::neuesFeuer(double zeit) {
    Schwaden& s = feuer_.emplace_back();
    s.start = zeit;
    s.saat = bereich(0.0f, 100.0f);
    return s;
}

Effekte::Schwaden& Effekte::neuerRauch(double zeit) {
    Schwaden& s = rauch_.emplace_back();
    s.start = zeit;
    s.saat = bereich(0.0f, 100.0f);
    return s;
}

void Effekte::explosion(const Welt& welt, Vec3 ort, float radius, int quelle, double zeit) {
    const float r = std::clamp(radius, 2.0f, 12.0f);
    const float s = r / 7.0f; // Größe im Verhältnis zur Splittergranate (7 m)
    const bool fass = quelle == EXPLOSION_FASS || quelle == EXPLOSION_PYRO_TANK;
    const bool drohne = quelle == EXPLOSION_DROHNE;
    const std::vector<Block>& bloecke = welt.bloecke();
    float boden = 0.0f;
    const bool mitBoden = bodenUnter(bloecke, ort + Vec3{0.0f, 0.3f, 0.0f}, &boden) && ort.y - boden < 1.6f;
    const float bodenY = mitBoden ? boden : -1.0e6f;

    // Blitz: eine helle Kugel, die in gut einer Zehntelsekunde wieder weg ist.
    {
        // M5b, Schritt 7: starker, warmer Lichtblitz der Explosion auf die Umgebung.
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = fass ? 0.50f : 0.38f;
        bl.ort = ort + Vec3{0.0f, 0.55f * s, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = fass ? 0.52f : 0.60f;
        bl.farbe[2] = 0.16f;
        bl.staerke = fass ? 7.0f : 5.2f;
        bl.radius = std::max(radius * 2.6f, fass ? 17.0f : 13.0f);
        lichter_.push_back(bl);

        Schwaden& b = neuesFeuer(zeit);
        b.dauer = 0.13f;
        b.ort = ort;
        b.r0 = 0.8f * s;
        b.r1 = 1.8f * s;
        b.wachsen = 4.0f;
        linearAus(0xFFF1C8, b.farbe0);
        linearAus(0xFFB860, b.farbe1);
        b.deckung = 2.0f;
        b.leuchten0 = b.leuchten1 = 1.0f;
        b.aufhellen = 1.0f;
        b.rauschen = 0.3f;
        b.einblenden = 0.01f;
        b.ausblenden = 0.8f;
    }
    // Feuerball: mehrere leuchtende Bäusche, die auseinanderquellen, aufsteigen und von Gelb über Orange
    // zu dunklem Rot werden.
    const int kugeln = fass ? 9 : 7;
    for (int i = 0; i < kugeln; ++i) {
        Vec3 richtung = zufallsRichtung();
        if (richtung.y < 0.0f) richtung.y *= -0.4f;
        Schwaden& f = neuesFeuer(zeit + static_cast<double>(bereich(0.0f, 0.04f)));
        f.dauer = bereich(0.45f, 0.8f);
        f.ort = ort + richtung * (bereich(0.1f, 0.5f) * s);
        f.tempo = richtung * (bereich(2.5f, 6.0f) * s) + Vec3{0.0f, bereich(0.5f, 2.0f), 0.0f};
        f.bremse = 3.5f;
        f.auftrieb = 2.5f;
        f.bodenY = bodenY + 0.3f * s;
        f.r0 = bereich(0.6f, 0.9f) * s;
        f.r1 = bereich(1.3f, 1.9f) * s;
        f.wachsen = 3.0f;
        f.form = {1.0f, bereich(0.9f, 1.25f), 1.0f};
        linearAus(0xFFB347, f.farbe0);
        linearAus(0x6E1E0A, f.farbe1);
        f.farbWechsel = 0.55f;
        f.deckung = 2.6f;
        f.leuchten0 = 1.0f;
        f.leuchten1 = 0.6f;
        f.aufhellen = 0.3f;
        f.rauschen = 0.75f;
        f.einblenden = 0.03f;
        f.ausblenden = 0.55f;
        f.dreh = bereich(0.0f, 6.28f);
        f.drehTempo = bereich(-1.5f, 1.5f);
    }
    // Feuerzungen: kleine Flammen, die schnell nach außen fliegen und verlöschen.
    for (int i = 0; i < 6; ++i) {
        Vec3 richtung = zufallsRichtung();
        richtung.y = std::fabs(richtung.y) * 0.8f + 0.15f;
        richtung = normiert(richtung);
        Schwaden& f = neuesFeuer(zeit);
        f.dauer = bereich(0.22f, 0.36f);
        f.ort = ort + richtung * (0.3f * s);
        f.tempo = richtung * (bereich(9.0f, 15.0f) * s);
        f.bremse = 6.0f;
        f.auftrieb = 1.0f;
        f.bodenY = bodenY + 0.1f;
        f.r0 = 0.30f * s;
        f.r1 = 0.10f * s;
        f.wachsen = 1.0f;
        linearAus(0xFFC45A, f.farbe0);
        linearAus(0xB8361A, f.farbe1);
        f.deckung = 2.2f;
        f.leuchten0 = f.leuchten1 = 1.0f;
        f.aufhellen = 0.45f;
        f.rauschen = 0.5f;
        f.einblenden = 0.02f;
        f.ausblenden = 0.5f;
    }
    // Rauch: dunkle Wolken, die nach dem Feuer aufsteigen, wachsen und langsam vergehen.
    const int wolken = fass ? 12 : 9;
    for (int i = 0; i < wolken; ++i) {
        Vec3 richtung = zufallsRichtung();
        richtung.y = std::fabs(richtung.y);
        Schwaden& w = neuerRauch(zeit + static_cast<double>(bereich(0.12f, 0.35f)));
        w.dauer = bereich(3.5f, 6.0f) * (fass ? 1.3f : 1.0f);
        w.ort = ort + richtung * (bereich(0.2f, 1.0f) * s) + Vec3{0.0f, 0.3f * s, 0.0f};
        w.tempo = richtung * (bereich(0.8f, 2.2f) * s) + Vec3{0.0f, bereich(0.6f, 1.4f), 0.0f};
        w.bremse = 0.9f;
        w.auftrieb = 0.25f;
        w.bodenY = bodenY + 0.5f * s;
        w.r0 = bereich(0.6f, 0.9f) * s;
        w.r1 = bereich(1.6f, 2.4f) * s;
        w.wachsen = 1.6f;
        linearAus(fass ? 0x1E1C1B : 0x2E2B28, w.farbe0);
        linearAus(fass ? 0x3E3B39 : 0x5C5853, w.farbe1);
        w.farbWechsel = 0.7f;
        // Halb durchsichtig: Gegner sehen durch diesen Rauch hindurch (nur die Rauchgranate blockiert die Sicht),
        // also sollst du sie dahinter auch noch erkennen (Lesbarkeit geht vor Effekt).
        w.deckung = fass ? 0.9f : 0.7f;
        w.rauschen = 0.85f;
        w.einblenden = 0.08f;
        w.ausblenden = 0.6f;
        w.dreh = bereich(0.0f, 6.28f);
        w.drehTempo = bereich(-0.3f, 0.3f);
    }
    // Staubring am Boden: läuft nach außen und legt sich.
    if (mitBoden) {
        const Block* unten = blockAn(bloecke, {ort.x, boden - 0.01f, ort.z});
        const unsigned int staub = mischeFarbe(unten ? unten->farbe : 0x8A8580u, 0xCFC6B4, 0.6f);
        for (int i = 0; i < 10; ++i) {
            const float winkel = 0.6283f * static_cast<float>(i) + bereich(0.0f, 0.5f);
            const Vec3 richtung{std::cos(winkel), 0.0f, std::sin(winkel)};
            Schwaden& d = neuerRauch(zeit + static_cast<double>(bereich(0.0f, 0.05f)));
            d.dauer = bereich(1.3f, 2.2f);
            d.ort = Vec3{ort.x, boden + 0.25f * s, ort.z} + richtung * (0.5f * s);
            d.tempo = richtung * (bereich(6.0f, 10.0f) * s) + Vec3{0.0f, 0.5f, 0.0f};
            d.bremse = 2.8f;
            d.auftrieb = 0.15f;
            d.bodenY = boden + 0.15f;
            d.r0 = 0.35f * s;
            d.r1 = bereich(0.9f, 1.3f) * s;
            d.form = {1.0f, 0.6f, 1.0f};
            linearAus(staub, d.farbe0);
            linearAus(mischeFarbe(staub, 0xFFFFFF, 0.1f), d.farbe1);
            d.deckung = 0.8f;
            d.rauschen = 0.8f;
            d.einblenden = 0.05f;
            d.ausblenden = 0.7f;
            d.dreh = bereich(0.0f, 6.28f);
        }
    }
    // Trümmer (feste Brocken, beim Fass rote Blechstücke), jeder zweite zieht eine Rauchspur hinter sich her.
    const int truemmer = fass ? 16 : 12;
    for (int i = 0; i < truemmer; ++i) {
        Vec3 richtung = zufallsRichtung();
        richtung.y = std::fabs(richtung.y) * 0.9f + 0.25f;
        richtung = normiert(richtung);
        Teilchen t;
        t.start = zeit;
        t.dauer = bereich(1.2f, 2.0f);
        t.ort = ort + richtung * (0.2f * s);
        t.tempo = richtung * (bereich(6.0f, 13.0f) * std::sqrt(s));
        t.bremse = 0.6f;
        t.schwere = SCHWERE;
        t.bodenY = mitBoden ? boden + 0.03f : -1.0e6f;
        const float g = bereich(0.04f, 0.10f) * s;
        t.form = fass && i % 3 != 2 ? Vec3{1.4f * g, 0.25f * g, g} : Vec3{g, 0.7f * g, 1.2f * g};
        linearAus(fass ? (i % 3 != 2 ? (quelle == EXPLOSION_PYRO_TANK ? 0xEE4214u : 0xA82E25u) : 0x2A2725u)
                    : (drohne ? (i % 2 == 0 ? 0x263440u : 0x42D8FFu) : (zufall() < 0.5f ? 0x3A3530u : 0x56504Au)),
               t.farbe);
        t.dreh = bereich(0.0f, 6.0f);
        t.drehTempo = bereich(-14.0f, 14.0f);
        teilchen_.push_back(t);
        if (i % 2 != 0) continue;
        for (int k = 1; k <= 14; ++k) {
            const float tk = 0.03f * static_cast<float>(k);
            if (tk > 0.8f * t.dauer) break;
            const Vec3 pk = teilchenOrt(t, tk, nullptr);
            Schwaden& spur = neuesFeuer(zeit + static_cast<double>(tk));
            spur.dauer = bereich(0.7f, 1.1f);
            spur.ort = pk;
            spur.tempo = {0.0f, 0.3f, 0.0f};
            spur.bremse = 1.0f;
            spur.auftrieb = 0.2f;
            spur.r0 = std::max(0.07f * s, 0.05f);
            spur.r1 = 0.30f * s;
            spur.wachsen = 1.5f;
            linearAus(0x3A3734, spur.farbe0);
            linearAus(0x5E5A56, spur.farbe1);
            spur.deckung = 0.45f;
            spur.rauschen = 0.8f;
            spur.einblenden = 0.08f;
            spur.ausblenden = 0.7f;
            spur.dreh = bereich(0.0f, 6.28f);
        }
    }
    // Funken: helle Striche, die weit fliegen und fallen.
    for (int i = 0; i < (fass ? 22 : 16); ++i) {
        Vec3 richtung = zufallsRichtung();
        richtung.y = std::fabs(richtung.y) * 0.8f + 0.1f;
        Teilchen t;
        t.start = zeit;
        t.dauer = bereich(0.4f, 0.9f);
        t.ort = ort;
        t.tempo = normiert(richtung) * bereich(7.0f, 16.0f);
        t.bremse = 1.0f;
        t.schwere = SCHWERE;
        t.bodenY = bodenY;
        t.form = {0.008f, 0.008f, 0.05f};
        t.art = InstanzArt::Leuchtend;
        t.verlauf = 2;
        linearAus(zufall() < 0.5f ? 0xFFD27Au : 0xFFB04Au, t.farbe);
        teilchen_.push_back(t);
    }
    // Fass: eine Stichflamme schießt nach oben, dahinter dichter schwarzer Rauch.
    if (fass) {
        for (int k = 0; k < 8; ++k) {
            Schwaden& f = neuesFeuer(zeit + 0.02 * k);
            f.dauer = bereich(0.45f, 0.7f);
            f.ort = ort + Vec3{bereich(-0.1f, 0.1f), 0.2f, bereich(-0.1f, 0.1f)};
            f.tempo = {bereich(-0.6f, 0.6f), bereich(8.0f, 11.0f), bereich(-0.6f, 0.6f)};
            f.bremse = 2.6f;
            f.auftrieb = 1.5f;
            f.r0 = 0.30f;
            f.r1 = bereich(0.55f, 0.8f);
            f.wachsen = 2.0f;
            f.form = {1.0f, 1.8f, 1.0f};
            linearAus(0xFFD27A, f.farbe0);
            linearAus(0xA82E14, f.farbe1);
            f.farbWechsel = 0.6f;
            f.deckung = 2.4f;
            f.leuchten0 = 1.0f;
            f.leuchten1 = 0.7f;
            f.aufhellen = 0.4f;
            f.rauschen = 0.7f;
            f.einblenden = 0.03f;
            f.ausblenden = 0.5f;
            f.dreh = bereich(0.0f, 6.28f);
        }
        for (int k = 0; k < 5; ++k) {
            Schwaden& w = neuerRauch(zeit + 0.25 + 0.05 * k);
            w.dauer = bereich(3.0f, 5.0f);
            w.ort = ort + Vec3{bereich(-0.3f, 0.3f), 1.0f + 0.5f * static_cast<float>(k), bereich(-0.3f, 0.3f)};
            w.tempo = {bereich(-0.4f, 0.4f), bereich(5.0f, 7.0f), bereich(-0.4f, 0.4f)};
            w.bremse = 1.2f;
            w.auftrieb = 0.3f;
            w.r0 = 0.5f;
            w.r1 = bereich(1.4f, 1.9f);
            w.wachsen = 1.6f;
            linearAus(0x161514, w.farbe0);
            linearAus(0x34312F, w.farbe1);
            w.deckung = 0.9f;
            w.rauschen = 0.85f;
            w.einblenden = 0.1f;
            w.ausblenden = 0.6f;
            w.dreh = bereich(0.0f, 6.28f);
        }
    }
    // Brandfleck am Boden (nur, wenn die Explosion nah am Boden war).
    if (mitBoden) brandfleck({ort.x, boden, ort.z}, 0.20f * r * (1.0f - 0.4f * (ort.y - boden) / 1.6f), zeit);

    // Kamera-Stoß: je näher, desto stärker; ab 8 m plus dreimal dem Radius nichts mehr.
    const SpielerZustand& spieler = welt.zustand().spiel.spieler;
    if (!spieler.tot) {
        const float d = laenge(ort - (spieler.ort + Vec3{0.0f, 1.5f, 0.0f}));
        const float n = std::clamp(1.0f - d / (8.0f + 3.0f * r), 0.0f, 1.0f);
        if (n > 0.0f) {
            Stoss st;
            st.start = zeit;
            st.staerke = n * n * std::clamp(r / 6.0f, 0.5f, 1.3f);
            for (float& p : st.phase) p = bereich(0.0f, 6.2832f);
            stoesse_.push_back(st);
        }
    }
}

void Effekte::brandfleck(Vec3 ort, float radius, double zeit) {
    radius = std::clamp(radius, 0.4f, 2.5f);
    // Fässer stehen nach jeder Wellenpause wieder an derselben Stelle: Der neue Fleck ersetzt den alten,
    // statt dass sie sich übereinanderlegen.
    std::erase_if(flecken_, [&](const Schwaden& f) {
        const float dx = f.ort.x - ort.x, dz = f.ort.z - ort.z;
        return std::sqrt(dx * dx + dz * dz) < 0.8f * std::max(radius, f.r1) && std::fabs(f.ort.y - ort.y) < 0.3f;
    });
    Schwaden f;
    f.start = zeit;
    f.dauer = BRANDFLECK_LIEGT;
    f.ort = ort;
    f.r0 = 0.6f * radius;
    f.r1 = radius;
    f.wachsen = 40.0f; // in einem Augenblick fast ganz groß
    f.form = {1.0f, 0.06f / radius, 1.0f}; // flach: 12 cm hoch, die untere Hälfte steckt im Boden
    linearAus(0x15110E, f.farbe0);
    linearAus(0x15110E, f.farbe1);
    f.deckung = 4.0f; // von oben gesehen etwa 2 (die Hälfte liegt unter dem Boden)
    f.rauschen = 0.85f;
    f.saat = bereich(0.0f, 100.0f);
    f.einblenden = 0.005f;
    f.ausblenden = 3.0f / BRANDFLECK_LIEGT;
    f.dreh = bereich(0.0f, 6.28f);
    flecken_.push_back(f);
    if (flecken_.size() > static_cast<std::size_t>(EFFEKT_MAX_BRANDFLECKEN)) flecken_.erase(flecken_.begin());
}

void Effekte::flamme(Vec3 ort, float groesse, double zeit) {
    Schwaden& f = neuesFeuer(zeit);
    f.dauer = bereich(0.25f, 0.42f);
    f.ort = ort;
    f.tempo = {bereich(-0.15f, 0.15f), bereich(0.9f, 1.6f), bereich(-0.15f, 0.15f)};
    f.bremse = 1.5f;
    f.auftrieb = 1.5f;
    f.r0 = groesse;
    f.r1 = 0.35f * groesse;
    f.wachsen = 1.2f;
    f.form = {0.8f, 2.4f, 0.8f};
    linearAus(0xFFC864, f.farbe0);
    linearAus(0xC8301A, f.farbe1);
    f.farbWechsel = 0.7f;
    f.deckung = 2.2f;
    f.leuchten0 = f.leuchten1 = 1.0f;
    f.aufhellen = 0.5f;
    f.rauschen = 0.85f;
    f.einblenden = 0.1f;
    f.ausblenden = 0.4f;
    f.dreh = bereich(0.0f, 6.28f);
}

void Effekte::brennendeGegner(const Welt& welt, double beginn) {
    const std::vector<SoldatZustand>& soldaten = welt.zustand().spiel.soldaten;
    brannte_.resize(soldaten.size(), 0.0f);
    nachbrennen_.resize(soldaten.size(), -1.0);
    const float dt = static_cast<float>(TAKT_DAUER);
    for (std::size_t i = 0; i < soldaten.size(); ++i) {
        const SoldatZustand& g = soldaten[i];
        if (g.lebt) {
            nachbrennen_[i] = -1.0;
            if (g.brennt > 0.0f) {
                // Zwei Flammen pro Takt an zufälligen Stellen des Körpers, dazu Rauch über dem Kopf.
                // In der letzten halben Sekunde der Brandzeit werden es weniger.
                const FigurPose pose = berechnePose(g.figur);
                const float staerke = std::clamp(g.brennt / 0.5f, 0.2f, 1.0f);
                for (int k = 0; k < 2; ++k) {
                    const int nummer = static_cast<int>(zufall() * 13.999f);
                    const FigurTeil& teil = pose[static_cast<std::size_t>(nummer)];
                    if (teil.art == TeilArt::Waffe || zufall() > staerke) continue;
                    const Vec3 lokal{bereich(-0.5f, 0.5f), bereich(-0.3f, 0.5f), bereich(-0.5f, 0.5f)};
                    flamme(transformierePunkt(teil.welt, lokal), bereich(0.06f, 0.10f),
                           beginn + static_cast<double>(bereich(0.0f, dt)));
                }
                if (zufall() < 0.35f * staerke) {
                    Schwaden& w = neuerRauch(beginn + static_cast<double>(bereich(0.0f, dt)));
                    w.dauer = bereich(1.2f, 1.8f);
                    w.ort = g.figur.pos + Vec3{bereich(-0.15f, 0.15f), 1.75f, bereich(-0.15f, 0.15f)};
                    w.tempo = {bereich(-0.2f, 0.2f), bereich(0.9f, 1.4f), bereich(-0.2f, 0.2f)};
                    w.bremse = 0.8f;
                    w.auftrieb = 0.2f;
                    w.r0 = 0.08f;
                    w.r1 = bereich(0.3f, 0.4f);
                    w.wachsen = 1.5f;
                    linearAus(0x2F2C2A, w.farbe0);
                    linearAus(0x5A5652, w.farbe1);
                    w.deckung = 0.9f;
                    w.rauschen = 0.7f;
                    w.einblenden = 0.1f;
                    w.ausblenden = 0.6f;
                }
            }
        } else if (g.leiche) {
            // Brannte er im Takt davor noch? Dann brennt der Körper kurz nach.
            if (brannte_[i] > 0.0f && nachbrennen_[i] < beginn) nachbrennen_[i] = beginn + static_cast<double>(NACHBRENNEN);
            if (nachbrennen_[i] > beginn) {
                const float rest = static_cast<float>((nachbrennen_[i] - beginn) / static_cast<double>(NACHBRENNEN));
                for (int k = 0; k < 2; ++k) {
                    if (zufall() > rest) continue;
                    const int nummer = static_cast<int>(zufall() * 13.999f); // ohne die Waffe (das letzte Teil)
                    const Vec3 lokal{bereich(-0.5f, 0.5f), bereich(-0.5f, 0.5f), bereich(-0.5f, 0.5f)};
                    flamme(transformierePunkt(g.teile[static_cast<std::size_t>(nummer)], lokal),
                           bereich(0.05f, 0.09f) * (0.5f + 0.5f * rest), beginn + static_cast<double>(bereich(0.0f, dt)));
                }
            }
        }
        brannte_[i] = g.lebt ? g.brennt : 0.0f;
    }
}

void Effekte::molotovRaketeEreignis(const Welt& welt, const Ereignis& e, double zeit) {
    switch (e.art) {
    case EreignisArt::MolotovBruch: {
        // Zerschellendes Glas, sofortige Feuerwolke, Brandfleck & warmer Lichtblitz.
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.28f;
        bl.ort = e.ort + Vec3{0.0f, 0.35f, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.56f;
        bl.farbe[2] = 0.16f;
        bl.staerke = 3.2f;
        bl.radius = 9.0f;
        lichter_.push_back(bl);
        for (int k = 0; k < 14; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.35f, 0.75f);
            t.ort = e.ort + Vec3{0.0f, 0.12f, 0.0f};
            Vec3 r = zufallsRichtung();
            r.y = std::fabs(r.y) * 0.7f + 0.25f;
            t.tempo = normiert(r) * bereich(3.5f, 8.5f);
            t.bremse = 1.2f;
            t.schwere = SCHWERE;
            t.form = {0.016f, 0.008f, 0.022f};
            t.art = k < 6 ? InstanzArt::Leuchtend : InstanzArt::Glas;
            linearAus(k < 6 ? 0xFFA832u : 0xB88446u, t.farbe);
            t.dreh = bereich(0.0f, 6.28f);
            t.drehTempo = bereich(-14.0f, 14.0f);
        }
        for (int k = 0; k < 6; ++k) {
            Schwaden& f = neuesFeuer(zeit + 0.015 * static_cast<double>(k));
            f.dauer = bereich(0.35f, 0.58f);
            f.ort = e.ort + Vec3{bereich(-0.5f, 0.5f), 0.18f, bereich(-0.5f, 0.5f)};
            f.tempo = {bereich(-2.2f, 2.2f), bereich(1.4f, 3.0f), bereich(-2.2f, 2.2f)};
            f.bremse = 3.2f;
            f.auftrieb = 1.4f;
            f.r0 = 0.24f;
            f.r1 = 0.62f;
            f.wachsen = 1.8f;
            linearAus(0xFFD25A, f.farbe0);
            linearAus(0xCC3410, f.farbe1);
            f.deckung = 2.1f;
            f.leuchten0 = f.leuchten1 = 1.0f;
            f.aufhellen = 0.5f;
            f.rauschen = 0.8f;
            f.einblenden = 0.04f;
            f.ausblenden = 0.55f;
            f.dreh = bereich(0.0f, 6.28f);
        }
        float boden = e.ort.y;
        if (bodenUnter(welt.bloecke(), e.ort + Vec3{0.0f, 0.4f, 0.0f}, &boden)) {
            brandfleck({e.ort.x, boden, e.ort.z}, 1.85f, zeit);
        }
        break;
    }
    case EreignisArt::RaketeAbschuss: {
        // RPG-7 Abschuss: kräftiger Lichtblitz, Treibladungs-Rauch und Funken!
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.14f;
        bl.ort = e.ort;
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.68f;
        bl.farbe[2] = 0.24f;
        bl.staerke = 3.6f;
        bl.radius = 11.0f;
        lichter_.push_back(bl);
        for (int k = 0; k < 5; ++k) {
            Schwaden& w = neuerRauch(zeit + 0.01 * static_cast<double>(k));
            w.dauer = bereich(0.9f, 1.5f);
            w.ort = e.ort + Vec3{bereich(-0.25f, 0.25f), bereich(-0.15f, 0.20f), bereich(-0.25f, 0.25f)};
            w.tempo = {bereich(-1.4f, 1.4f), bereich(0.3f, 1.0f), bereich(-1.4f, 1.4f)};
            w.bremse = 2.6f;
            w.auftrieb = 0.3f;
            w.r0 = 0.18f;
            w.r1 = 0.72f;
            w.wachsen = 1.8f;
            linearAus(0x88847C, w.farbe0);
            linearAus(0xB8B4AC, w.farbe1);
            w.deckung = 0.55f;
            w.rauschen = 0.85f;
            w.einblenden = 0.05f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }
        for (int k = 0; k < 10; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.18f, 0.42f);
            t.ort = e.ort;
            t.tempo = zufallsRichtung() * bereich(3.5f, 9.0f);
            t.bremse = 1.6f;
            t.schwere = SCHWERE;
            t.form = {0.008f, 0.008f, 0.045f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFD27Au : 0xFF7A28u, t.farbe);
        }
        break;
    }
    default: break;
    }
}

void Effekte::feuerfelderUndRaketen(const Welt& welt, double beginn) {
    // Track A (v9): Molotov-Feuerfelder (weiche Flammen, Glut-Funken, Rauch, Knistern) & RPG-Raketen-Rauchspur.
    if (hatSpielregeln(welt.szene())) {
        const SpielZustand& sp = welt.zustand().spiel;
        const float dt = static_cast<float>(TAKT_DAUER);
        for (const Feuerfeld& ff : sp.feuerfelder) {
            const float rest = std::clamp((ff.dauer - ff.alter) / 1.2f, 0.0f, 1.0f);
            if (rest <= 0.02f) continue;
            // Pro Takt 2 weiche Flammen + gelegentliche Glut-Funken und Rauchschwaden.
            for (int k = 0; k < 2; ++k) {
                const float ang = bereich(0.0f, 6.2832f);
                const float rad = std::sqrt(zufall()) * ff.radius * 0.88f;
                const Vec3 pos = ff.ort + Vec3{std::cos(ang) * rad, 0.08f, std::sin(ang) * rad};
                flamme(pos, bereich(0.16f, 0.28f) * (0.5f + 0.5f * rest), beginn + static_cast<double>(bereich(0.0f, dt)));
            }
            if (zufall() < 0.55f * rest) {
                const float ang = bereich(0.0f, 6.2832f);
                const float rad = std::sqrt(zufall()) * ff.radius * 0.85f;
                Teilchen& ember = teilchen_.emplace_back();
                ember.start = beginn + static_cast<double>(bereich(0.0f, dt));
                ember.dauer = bereich(0.55f, 1.15f);
                ember.ort = ff.ort + Vec3{std::cos(ang) * rad, 0.14f, std::sin(ang) * rad};
                ember.tempo = {bereich(-0.8f, 0.8f), bereich(1.4f, 3.2f), bereich(-0.8f, 0.8f)};
                ember.bremse = 1.6f;
                ember.schwere = -0.35f; // steigt mit der Hitze auf
                ember.form = {0.012f, 0.012f, 0.022f};
                ember.art = InstanzArt::Leuchtend;
                ember.verlauf = 2;
                linearAus(zufall() < 0.5f ? 0xFFD264u : 0xFF6A1Cu, ember.farbe);
            }
            if (zufall() < 0.24f * rest) {
                const float ang = bereich(0.0f, 6.2832f);
                const float rad = std::sqrt(zufall()) * ff.radius * 0.75f;
                Schwaden& w = neuerRauch(beginn + static_cast<double>(bereich(0.0f, dt)));
                w.dauer = bereich(1.4f, 2.2f);
                w.ort = ff.ort + Vec3{std::cos(ang) * rad, 0.45f, std::sin(ang) * rad};
                w.tempo = {bereich(-0.35f, 0.35f), bereich(1.1f, 1.9f), bereich(-0.35f, 0.35f)};
                w.bremse = 1.1f;
                w.auftrieb = 0.25f;
                w.r0 = 0.22f;
                w.r1 = bereich(0.65f, 0.95f);
                w.wachsen = 1.5f;
                linearAus(0x221E1C, w.farbe0);
                linearAus(0x4A4440, w.farbe1);
                w.deckung = 0.48f * rest;
                w.rauschen = 0.85f;
                w.einblenden = 0.12f;
                w.ausblenden = 0.65f;
                w.dreh = bereich(0.0f, 6.28f);
            }
            // Regelmäßiges Knistern (~alle 0,65 s je Feuerfeld)
            if (ff.alter > 0.25f && static_cast<int>(ff.alter / 0.65f) != static_cast<int>((ff.alter - dt) / 0.65f)) {
                EffektKlang kn;
                kn.klang = Klang::FeuerKnistern;
                kn.ort = ff.ort + Vec3{0.0f, 0.4f, 0.0f};
                kn.lautstaerke = 0.58f * rest;
                kn.tonhoehe = 0.92f + 0.16f * klangZufall01();
                klaenge_.push_back(kn);
            }
        }
        // Fliegende RPG-7-Raketen: dichte Rauchspur + glühende Treibsatz-Funken!
        for (const Granate& g : sp.granaten) {
            if (g.art != GRANATE_RAKETE) continue;
            const Vec3 dir = laenge(g.tempo) > 0.1f ? normiert(g.tempo) : Vec3{0.0f, 0.0f, 1.0f};
            const Vec3 heck = g.ort - dir * 0.38f;
            for (int k = 0; k < 2; ++k) {
                Schwaden& w = neuerRauch(beginn + static_cast<double>(k) * 0.5 * static_cast<double>(dt));
                w.dauer = bereich(1.1f, 1.7f);
                w.ort = heck - dir * (0.28f * static_cast<float>(k));
                w.tempo = dir * -1.4f + Vec3{bereich(-0.4f, 0.4f), bereich(0.1f, 0.5f), bereich(-0.4f, 0.4f)};
                w.bremse = 2.4f;
                w.auftrieb = 0.22f;
                w.r0 = 0.12f;
                w.r1 = bereich(0.42f, 0.62f);
                w.wachsen = 1.6f;
                linearAus(0xC8C4BC, w.farbe0);
                linearAus(0x88847E, w.farbe1);
                w.deckung = 0.62f;
                w.rauschen = 0.85f;
                w.einblenden = 0.04f;
                w.ausblenden = 0.68f;
                w.dreh = bereich(0.0f, 6.28f);
            }
            Teilchen& funke = teilchen_.emplace_back();
            funke.start = beginn;
            funke.dauer = bereich(0.10f, 0.22f);
            funke.ort = heck;
            funke.tempo = dir * -bereich(4.0f, 9.0f) + zufallsRichtung() * 1.4f;
            funke.bremse = 2.0f;
            funke.schwere = 3.0f;
            funke.form = {0.010f, 0.010f, 0.045f};
            funke.art = InstanzArt::Leuchtend;
            funke.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFE28Au : 0xFF7C24u, funke.farbe);
        }
    }
}

} // namespace milly
