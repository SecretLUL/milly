// Effekte: Phase-2-Boss Kommandant VEX (Landung, Phasenwechsel, Module, Exo-Sprung, Schild, Fackel, Raketen, Sieg).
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

void Effekte::vexEreignis(const Welt& welt, const Ereignis& e, double zeit) {
    switch (e.art) {
    case EreignisArt::VexLandung: {
        // Seismischer Aufschlag beim Raketendüsen-Abstieg: kräftiger mapweiter Kamera-Stoß für ALLE Spieler,
        // plus massive Staub-/Schockwellen-Schwaden, Feuer, Trümmer, Lichtblitz und Brandfleck!
        const SpielerZustand& spieler = welt.zustand().spiel.spieler;
        {
            const float d = laenge(e.ort - (spieler.ort + Vec3{0.0f, 1.4f, 0.0f}));
            const float nah = std::clamp(1.0f - d / 65.0f, 0.0f, 1.0f);
            Stoss st;
            st.start = zeit;
            st.staerke = 0.92f + 0.43f * nah; // mapweit deutlich spürbar (~1,2..3,0 Grad), bei kamera_wackeln=0 -> 0,00
            const float p0 = bereich(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f; // phasenversetzt, damit nicht alle Achsen zugleich durch 0 gehen
            st.phase[2] = p0 + 0.7854f;
            stoesse_.push_back(st);
            Ruck r;
            r.start = zeit;
            r.dauer = 0.38f;
            r.rolle = gradZuBogen(1.40f) * (zufall() < 0.5f ? -1.0f : 1.0f);
            r.sichtfeld = 0.032f;
            rucke_.push_back(r);
        }
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.54f;
        bl.ort = e.ort + Vec3{0.0f, 0.70f * sk, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.54f;
        bl.farbe[2] = 0.16f;
        bl.staerke = 8.2f;
        bl.radius = 12.0f + 5.5f * sk;
        lichter_.push_back(bl);

        float boden = e.ort.y;
        const bool mitBoden = bodenUnter(welt.bloecke(), e.ort + Vec3{0.0f, 0.5f, 0.0f}, &boden);
        const float bodenY = mitBoden ? boden : e.ort.y;
        if (mitBoden) brandfleck({e.ort.x, bodenY, e.ort.z}, 1.85f * rSk, zeit);

        // Massiver Staub- & Druckwellen-Ring am Boden (skaliert auf den ~5,5-m-Giganten)
        for (int i = 0; i < 20; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 20.0f) + bereich(-0.10f, 0.10f);
            const Vec3 rDir{std::cos(w), 0.0f, std::sin(w)};
            Schwaden& d = neuerRauch(zeit + static_cast<double>(bereich(0.0f, 0.04f)));
            d.dauer = bereich(1.8f, 2.8f);
            d.ort = Vec3{e.ort.x, bodenY + 0.30f * rSk, e.ort.z} + rDir * (0.65f * sk);
            d.tempo = rDir * (bereich(9.5f, 17.0f) * (0.70f + 0.30f * rSk)) + Vec3{0.0f, bereich(0.8f, 2.0f) * rSk, 0.0f};
            d.bremse = 2.5f;
            d.auftrieb = 0.22f;
            d.bodenY = bodenY + 0.20f * rSk;
            d.r0 = 0.45f * rSk;
            d.r1 = bereich(1.40f, 2.10f) * rSk;
            d.wachsen = 2.0f;
            d.form = {1.0f, 0.62f, 1.0f};
            linearAus(0x8C7E6E, d.farbe0);
            linearAus(0xB8AE9E, d.farbe1);
            d.deckung = 0.95f;
            d.rauschen = 0.85f;
            d.einblenden = 0.04f;
            d.ausblenden = 0.70f;
            d.dreh = bereich(0.0f, 6.28f);
        }
        // Feuer- & Düsen-Schockwelle am Aufschlagpunkt
        for (int i = 0; i < 10; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 10.0f) + bereich(-0.15f, 0.15f);
            Schwaden& f = neuesFeuer(zeit);
            f.dauer = bereich(0.38f, 0.68f);
            f.ort = Vec3{e.ort.x, bodenY + 0.25f * rSk, e.ort.z} + Vec3{std::cos(w), 0.0f, std::sin(w)} * (0.50f * sk);
            f.tempo = Vec3{std::cos(w) * bereich(5.5f, 10.5f), bereich(1.8f, 4.2f), std::sin(w) * bereich(5.5f, 10.5f)} *
                      (0.75f + 0.25f * rSk);
            f.bremse = 3.1f;
            f.auftrieb = 1.6f;
            f.r0 = 0.35f * rSk;
            f.r1 = bereich(0.90f, 1.45f) * rSk;
            f.wachsen = 2.2f;
            linearAus(0xFFD060, f.farbe0);
            linearAus(0xC82E0C, f.farbe1);
            f.deckung = 2.2f;
            f.leuchten0 = 1.0f;
            f.leuchten1 = 0.65f;
            f.aufhellen = 0.45f;
            f.rauschen = 0.78f;
            f.einblenden = 0.03f;
            f.ausblenden = 0.58f;
            f.dreh = bereich(0.0f, 6.28f);
        }
        // Hochgeschleuderte Betonbrocken & grelle Düsenfunken
        for (int i = 0; i < 32; ++i) {
            const bool funke = (i % 2 == 0);
            Vec3 dir = zufallsRichtung();
            dir.y = std::fabs(dir.y) * 0.75f + 0.22f;
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = funke ? bereich(0.40f, 0.90f) : bereich(1.2f, 2.0f);
            t.ort = Vec3{e.ort.x, bodenY + 0.22f * rSk, e.ort.z} + Vec3{dir.x, 0.0f, dir.z} * (0.35f * sk);
            t.tempo = normiert(dir) * bereich(7.0f, 18.0f);
            t.bremse = funke ? 1.2f : 0.6f;
            t.schwere = SCHWERE;
            t.bodenY = bodenY + 0.04f;
            if (funke) {
                t.form = {0.014f * rSk, 0.014f * rSk, 0.095f * rSk};
                t.art = InstanzArt::Leuchtend;
                t.verlauf = 2;
                linearAus(zufall() < 0.5f ? 0xFFD878u : 0xFF681Cu, t.farbe);
            } else {
                const float g = bereich(0.055f, 0.135f) * rSk;
                t.form = {g, 0.7f * g, 1.2f * g};
                linearAus(zufall() < 0.5f ? 0x4E4A44u : 0x6A655Eu, t.farbe);
                t.dreh = bereich(0.0f, 6.28f);
                t.drehTempo = bereich(-14.0f, 14.0f);
            }
        }
        break;
    }
    case EreignisArt::VexPhaseWechsel: {
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        const bool phase3 = (e.wert >= 3);
        const Vec3 mitte = e.ort + Vec3{0.0f, 1.32f * sk, 0.0f};
        // Deutlicher Kamera-Stoß beim Phasenübergang
        {
            const SpielerZustand& spieler = welt.zustand().spiel.spieler;
            const float d = laenge(e.ort - (spieler.ort + Vec3{0.0f, 1.4f, 0.0f}));
            const float nah = std::clamp(1.0f - d / 55.0f, 0.0f, 1.0f);
            Stoss st;
            st.start = zeit;
            st.staerke = (phase3 ? 0.52f : 0.42f) + 0.35f * nah;
            const float p0 = bereich(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f;
            st.phase[2] = p0 + 0.7854f;
            stoesse_.push_back(st);
        }
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = phase3 ? 0.56f : 0.42f;
        bl.ort = mitte;
        if (phase3) {
            bl.farbe[0] = 1.0f;
            bl.farbe[1] = 0.16f;
            bl.farbe[2] = 0.06f;
            bl.staerke = 7.8f;
            bl.radius = 14.0f + 4.5f * sk;
        } else {
            bl.farbe[0] = 0.35f;
            bl.farbe[1] = 0.88f;
            bl.farbe[2] = 1.0f;
            bl.staerke = 6.2f;
            bl.radius = 11.0f + 3.5f * sk;
        }
        lichter_.push_back(bl);

        float boden = e.ort.y;
        const bool mitBoden = bodenUnter(welt.bloecke(), e.ort + Vec3{0.0f, 0.5f, 0.0f}, &boden);
        const float bodenY = mitBoden ? boden : -1.0e6f;

        if (!phase3) {
            // Phase 2: Abgesprengte schwere Panzerplatten fliegen wirbelnd auseinander + Energie-Funken!
            for (int i = 0; i < 22; ++i) {
                Vec3 dir = zufallsRichtung();
                dir.y = std::fabs(dir.y) * 0.65f + 0.25f;
                Teilchen& t = teilchen_.emplace_back();
                t.start = zeit;
                t.dauer = bereich(1.5f, 2.4f);
                t.ort = mitte + zufallsRichtung() * (0.28f * sk);
                t.tempo = normiert(dir) * bereich(6.0f, 13.5f);
                t.bremse = 0.7f;
                t.schwere = SCHWERE;
                t.bodenY = bodenY + 0.05f;
                const float g = bereich(0.09f, 0.18f) * rSk;
                t.form = {1.5f * g, 0.26f * g, 1.1f * g};
                linearAus(i % 4 == 0 ? 0xC8962Au : 0x222933u, t.farbe);
                t.dreh = bereich(0.0f, 6.28f);
                t.drehTempo = bereich(-12.0f, 12.0f);
            }
            for (int i = 0; i < 30; ++i) {
                Teilchen& t = teilchen_.emplace_back();
                t.start = zeit;
                t.dauer = bereich(0.30f, 0.68f);
                t.ort = mitte + zufallsRichtung() * (0.20f * sk);
                t.tempo = zufallsRichtung() * bereich(5.0f, 14.5f);
                t.bremse = 1.5f;
                t.schwere = SCHWERE * 0.7f;
                t.form = {0.013f * rSk, 0.013f * rSk, 0.085f * rSk};
                t.art = InstanzArt::Leuchtend;
                t.verlauf = 2;
                linearAus(i % 2 == 0 ? 0x38EEFFu : 0xFFA430u, t.farbe);
            }
        } else {
            // Phase 3: Overdrive-Zündung – lodernde rote Feuer-Schockwelle & aufsteigende Glut-Funken!
            for (int i = 0; i < 12; ++i) {
                Vec3 dir = zufallsRichtung();
                dir.y = std::fabs(dir.y) * 0.7f + 0.15f;
                Schwaden& f = neuesFeuer(zeit + 0.015 * static_cast<double>(i));
                f.dauer = bereich(0.45f, 0.85f);
                f.ort = mitte + dir * (0.35f * sk);
                f.tempo = normiert(dir) * bereich(4.5f, 10.5f);
                f.bremse = 2.6f;
                f.auftrieb = 2.2f;
                f.r0 = 0.42f * rSk;
                f.r1 = bereich(1.15f, 1.75f) * rSk;
                f.wachsen = 2.2f;
                linearAus(0xFF6A18, f.farbe0);
                linearAus(0x9E0E08, f.farbe1);
                f.deckung = 2.4f;
                f.leuchten0 = 1.0f;
                f.leuchten1 = 0.7f;
                f.aufhellen = 0.55f;
                f.rauschen = 0.78f;
                f.einblenden = 0.03f;
                f.ausblenden = 0.60f;
                f.dreh = bereich(0.0f, 6.28f);
            }
            for (int i = 0; i < 34; ++i) {
                Teilchen& t = teilchen_.emplace_back();
                t.start = zeit;
                t.dauer = bereich(0.36f, 0.85f);
                t.ort = mitte + zufallsRichtung() * (0.32f * sk);
                t.tempo = zufallsRichtung() * bereich(6.0f, 15.5f) + Vec3{0.0f, 2.8f, 0.0f};
                t.bremse = 1.4f;
                t.schwere = SCHWERE * 0.6f;
                t.form = {0.014f * rSk, 0.014f * rSk, 0.095f * rSk};
                t.art = InstanzArt::Leuchtend;
                t.verlauf = 2;
                linearAus(i % 2 == 0 ? 0xFF2410u : 0xFFAE38u, t.farbe);
            }
        }
        break;
    }
    case EreignisArt::VexModulZerstoert: {
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        const bool istEnergie = (e.wert == TEIL_VEX_MODUL_LINKS || e.wert == TEIL_VEX_MODUL_RECHTS);
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.40f;
        bl.ort = e.ort;
        if (istEnergie) {
            bl.farbe[0] = 0.25f;
            bl.farbe[1] = 0.88f;
            bl.farbe[2] = 1.0f;
        } else {
            bl.farbe[0] = 1.0f;
            bl.farbe[1] = 0.50f;
            bl.farbe[2] = 0.14f;
        }
        bl.staerke = 6.2f;
        bl.radius = 10.0f + 3.8f * sk;
        lichter_.push_back(bl);

        for (int i = 0; i < 7; ++i) {
            Schwaden& f = neuesFeuer(zeit + 0.012 * static_cast<double>(i));
            f.dauer = bereich(0.35f, 0.62f);
            f.ort = e.ort + zufallsRichtung() * (0.20f * rSk);
            f.tempo = zufallsRichtung() * bereich(2.8f, 6.8f) + Vec3{0.0f, 1.5f, 0.0f};
            f.bremse = 3.0f;
            f.auftrieb = 1.5f;
            f.r0 = 0.28f * rSk;
            f.r1 = bereich(0.75f, 1.25f) * rSk;
            f.wachsen = 2.4f;
            linearAus(istEnergie ? 0x80F6FFu : 0xFFC854u, f.farbe0);
            linearAus(istEnergie ? 0x1C78FFu : 0xB8280Cu, f.farbe1);
            f.deckung = 2.1f;
            f.leuchten0 = 1.0f;
            f.leuchten1 = 0.6f;
            f.aufhellen = 0.55f;
            f.rauschen = 0.72f;
            f.einblenden = 0.03f;
            f.ausblenden = 0.58f;
            f.dreh = bereich(0.0f, 6.28f);
        }
        for (int i = 0; i < 6; ++i) {
            Schwaden& w = neuerRauch(zeit + 0.06 + 0.02 * static_cast<double>(i));
            w.dauer = bereich(1.5f, 2.5f);
            w.ort = e.ort + zufallsRichtung() * (0.24f * rSk);
            w.tempo = zufallsRichtung() * bereich(1.0f, 2.4f) + Vec3{0.0f, 1.2f, 0.0f};
            w.bremse = 1.2f;
            w.auftrieb = 0.35f;
            w.r0 = 0.24f * rSk;
            w.r1 = bereich(0.80f, 1.25f) * rSk;
            w.wachsen = 1.6f;
            linearAus(0x1E1D1C, w.farbe0);
            linearAus(0x4E4B48, w.farbe1);
            w.deckung = 0.72f;
            w.rauschen = 0.85f;
            w.einblenden = 0.08f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }
        for (int i = 0; i < 20; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(1.0f, 1.8f);
            t.ort = e.ort;
            t.tempo = zufallsRichtung() * bereich(4.8f, 12.0f) + Vec3{0.0f, 2.4f, 0.0f};
            t.bremse = 0.7f;
            t.schwere = SCHWERE;
            const float g = bereich(0.045f, 0.10f) * rSk;
            t.form = {1.3f * g, 0.45f * g, g};
            linearAus(istEnergie ? (i % 2 == 0 ? 0x263240u : 0x36D8FFu) : (i % 3 == 0 ? 0xC8962Au : 0x262C35u), t.farbe);
            t.dreh = bereich(0.0f, 6.28f);
            t.drehTempo = bereich(-14.0f, 14.0f);
        }
        for (int i = 0; i < 28; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.28f, 0.68f);
            t.ort = e.ort;
            t.tempo = zufallsRichtung() * bereich(5.0f, 14.0f);
            t.bremse = 1.4f;
            t.schwere = SCHWERE * 0.75f;
            t.form = {0.013f * rSk, 0.013f * rSk, 0.082f * rSk};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(istEnergie ? (i % 2 == 0 ? 0x42F2FFu : 0xC8FAFFu) : (i % 2 == 0 ? 0xFFD470u : 0xFF6218u), t.farbe);
        }
        {
            const SpielerZustand& spieler = welt.zustand().spiel.spieler;
            const float d = laenge(e.ort - (spieler.ort + Vec3{0.0f, 1.4f, 0.0f}));
            const float n = std::clamp(1.0f - d / 42.0f, 0.25f, 1.0f);
            Stoss st;
            st.start = zeit;
            st.staerke = 0.48f * n;
            for (float& p : st.phase) p = bereich(0.0f, 6.2832f);
            stoesse_.push_back(st);
        }
        break;
    }
    case EreignisArt::VexExoSprung: {
        // Phase-3 Exo-Sprung-Aufschlag: Schockwellen-Ring aus Feuer, Staub, Funken & starker Kamera-Stoß!
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.40f;
        bl.ort = e.ort + Vec3{0.0f, 0.55f * sk, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.36f;
        bl.farbe[2] = 0.12f;
        bl.staerke = 6.4f;
        bl.radius = 11.0f + 4.2f * sk;
        lichter_.push_back(bl);

        float boden = e.ort.y;
        const bool mitBoden = bodenUnter(welt.bloecke(), e.ort + Vec3{0.0f, 0.5f, 0.0f}, &boden);
        const float bodenY = mitBoden ? boden : e.ort.y;
        if (mitBoden) brandfleck({e.ort.x, bodenY, e.ort.z}, 1.50f * rSk, zeit);

        for (int i = 0; i < 18; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 18.0f) + bereich(-0.10f, 0.10f);
            const Vec3 rDir{std::cos(w), 0.0f, std::sin(w)};
            Schwaden& d = neuerRauch(zeit);
            d.dauer = bereich(1.2f, 2.0f);
            d.ort = Vec3{e.ort.x, bodenY + 0.25f * rSk, e.ort.z} + rDir * (0.55f * sk);
            d.tempo = rDir * (bereich(8.5f, 15.0f) * (0.75f + 0.25f * rSk)) + Vec3{0.0f, 0.85f * rSk, 0.0f};
            d.bremse = 2.7f;
            d.auftrieb = 0.20f;
            d.bodenY = bodenY + 0.18f * rSk;
            d.r0 = 0.38f * rSk;
            d.r1 = bereich(1.15f, 1.65f) * rSk;
            d.form = {1.0f, 0.58f, 1.0f};
            linearAus(0x8A7868, d.farbe0);
            linearAus(0xB4A898, d.farbe1);
            d.deckung = 0.88f;
            d.rauschen = 0.82f;
            d.einblenden = 0.04f;
            d.ausblenden = 0.68f;
            d.dreh = bereich(0.0f, 6.28f);
        }
        for (int i = 0; i < 28; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 28.0f);
            const Vec3 rDir{std::cos(w), bereich(0.06f, 0.32f), std::sin(w)};
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.28f, 0.54f);
            t.ort = Vec3{e.ort.x, bodenY + 0.24f * rSk, e.ort.z} + Vec3{rDir.x, 0.0f, rDir.z} * (0.40f * sk);
            t.tempo = normiert(rDir) * bereich(11.5f, 20.5f);
            t.bremse = 2.4f;
            t.schwere = 2.2f;
            t.form = {0.017f * rSk, 0.017f * rSk, 0.15f * rSk};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(i % 2 == 0 ? 0xFF3412u : 0xFFB038u, t.farbe);
        }
        {
            const SpielerZustand& spieler = welt.zustand().spiel.spieler;
            const float d = laenge(e.ort - (spieler.ort + Vec3{0.0f, 1.4f, 0.0f}));
            const float nah = std::clamp(1.0f - d / 50.0f, 0.0f, 1.0f);
            Stoss st;
            st.start = zeit;
            st.staerke = 0.48f + 0.48f * nah;
            const float p0 = bereich(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f;
            st.phase[2] = p0 + 0.7854f;
            stoesse_.push_back(st);
        }
        break;
    }
    case EreignisArt::VexSchildBruch: {
        // Zerspringender Energie-Schild: heller Cyan-Lichtblitz, Energiewelle & 40 leuchtende Schild-Splitter!
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        const Vec3 mitte = e.ort + Vec3{0.0f, 1.22f * sk, 0.0f};
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.46f;
        bl.ort = mitte;
        bl.farbe[0] = 0.24f;
        bl.farbe[1] = 0.90f;
        bl.farbe[2] = 1.0f;
        bl.staerke = 7.0f;
        bl.radius = 12.0f + 4.2f * sk;
        lichter_.push_back(bl);
        {
            Schwaden& k = neuesFeuer(zeit);
            k.dauer = 0.36f;
            k.ort = mitte;
            k.r0 = 0.85f * sk;
            k.r1 = 2.40f * sk;
            k.wachsen = 3.2f;
            linearAus(0x98F8FF, k.farbe0);
            linearAus(0x1E78FF, k.farbe1);
            k.deckung = 1.75f;
            k.leuchten0 = 1.0f;
            k.leuchten1 = 0.75f;
            k.aufhellen = 0.85f;
            k.rauschen = 0.40f;
            k.einblenden = 0.02f;
            k.ausblenden = 0.75f;
        }
        for (int i = 0; i < 40; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.32f, 0.72f);
            t.ort = mitte + zufallsRichtung() * (0.55f * sk);
            t.tempo = zufallsRichtung() * bereich(6.5f, 16.5f);
            t.bremse = 2.0f;
            t.schwere = SCHWERE * 0.45f;
            t.form = {0.018f * rSk, 0.018f * rSk, 0.13f * rSk};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(i % 2 == 0 ? 0x42F4FFu : 0xD4FFFFu, t.farbe);
        }
        {
            const SpielerZustand& spieler = welt.zustand().spiel.spieler;
            const float d = laenge(e.ort - (spieler.ort + Vec3{0.0f, 1.4f, 0.0f}));
            const float nah = std::clamp(1.0f - d / 45.0f, 0.20f, 1.0f);
            Stoss st;
            st.start = zeit;
            st.staerke = 0.46f * nah;
            for (float& p : st.phase) p = bereich(0.0f, 6.2832f);
            stoesse_.push_back(st);
        }
        break;
    }
    case EreignisArt::VexFackel: {
        // Rote Verstärkungs-Fackel zündet: roter Lichtblitz, sprühende Funken & sofortige rote Rauchwolke
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.35f;
        bl.ort = e.ort + Vec3{0.0f, 0.45f, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.18f;
        bl.farbe[2] = 0.10f;
        bl.staerke = 4.2f;
        bl.radius = 12.0f;
        lichter_.push_back(bl);
        for (int i = 0; i < 12; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.25f, 0.55f);
            t.ort = e.ort + Vec3{0.0f, 0.15f, 0.0f};
            t.tempo = Vec3{bereich(-2.5f, 2.5f), bereich(2.5f, 6.5f), bereich(-2.5f, 2.5f)};
            t.bremse = 1.8f;
            t.schwere = SCHWERE * 0.8f;
            t.form = {0.010f, 0.010f, 0.055f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(i % 2 == 0 ? 0xFF2818u : 0xFFA490u, t.farbe);
        }
        for (int i = 0; i < 6; ++i) {
            Schwaden& w = neuerRauch(zeit + 0.03 * static_cast<double>(i));
            w.dauer = bereich(1.4f, 2.2f);
            w.ort = e.ort + Vec3{bereich(-0.25f, 0.25f), 0.25f, bereich(-0.25f, 0.25f)};
            w.tempo = {bereich(-0.5f, 0.5f), bereich(1.4f, 2.4f), bereich(-0.5f, 0.5f)};
            w.bremse = 1.1f;
            w.auftrieb = 0.4f;
            w.r0 = 0.22f;
            w.r1 = bereich(0.75f, 1.15f);
            w.wachsen = 1.5f;
            linearAus(0xCC1E14, w.farbe0);
            linearAus(0xFF5644, w.farbe1);
            w.deckung = 0.72f;
            w.leuchten0 = 0.35f;
            w.leuchten1 = 0.10f;
            w.rauschen = 0.85f;
            w.einblenden = 0.08f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }
        break;
    }
    case EreignisArt::VexRaketenFaecher: {
        // 3er-Schulter-Raketen-Fächer: Start-Blitz, Treibsatz-Rauch & heiße Funken an der Schulter
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.26f;
        bl.ort = e.ort;
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.54f;
        bl.farbe[2] = 0.18f;
        bl.staerke = 4.4f;
        bl.radius = 9.0f + 2.5f * sk;
        lichter_.push_back(bl);
        for (int i = 0; i < 16; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.20f, 0.48f);
            t.ort = e.ort + zufallsRichtung() * (0.15f * rSk);
            t.tempo = zufallsRichtung() * bereich(4.0f, 11.0f);
            t.bremse = 1.6f;
            t.schwere = SCHWERE;
            t.form = {0.011f * rSk, 0.011f * rSk, 0.068f * rSk};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(i % 2 == 0 ? 0xFFD270u : 0xFF6018u, t.farbe);
        }
        for (int i = 0; i < 6; ++i) {
            Schwaden& w = neuerRauch(zeit + 0.015 * static_cast<double>(i));
            w.dauer = bereich(1.0f, 1.6f);
            w.ort = e.ort + zufallsRichtung() * (0.28f * rSk);
            w.tempo = zufallsRichtung() * bereich(1.2f, 2.8f) + Vec3{0.0f, 0.7f, 0.0f};
            w.bremse = 2.4f;
            w.auftrieb = 0.25f;
            w.r0 = 0.20f * rSk;
            w.r1 = bereich(0.65f, 1.05f) * rSk;
            w.wachsen = 1.8f;
            linearAus(0x88847C, w.farbe0);
            linearAus(0xC0BCB4, w.farbe1);
            w.deckung = 0.58f;
            w.rauschen = 0.85f;
            w.einblenden = 0.05f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }
        break;
    }
    case EreignisArt::VexBesiegt: {
        // Großer Endboss-Sieg: wuchtige Exo-Anzug-Explosion, herumfliegende Panzerung, goldene Funken & Beben!
        const float sk = [&]() -> float {
            const SpielZustand& sp = welt.zustand().spiel;
            if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
                const SoldatZustand& vs = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
                if (vs.typ == GegnerTyp::KommandantVex && vs.figur.fuelle > 1.0f) {
                    return std::clamp(vs.figur.fuelle, 1.0f, VEX_SKALA_MAX);
                }
            }
            return gegnerFuelle(GegnerTyp::KommandantVex);
        }();
        const float rSk = 0.55f + 0.45f * sk;
        const Vec3 mitte = e.ort + Vec3{0.0f, 1.25f * sk, 0.0f};
        explosion(welt, mitte, 8.0f + 2.0f * sk, EXPLOSION_FASS, zeit);
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.72f;
        bl.ort = mitte;
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.72f;
        bl.farbe[2] = 0.24f;
        bl.staerke = 8.5f;
        bl.radius = 18.0f + 4.5f * sk;
        lichter_.push_back(bl);
        for (int i = 0; i < 36; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit + static_cast<double>(bereich(0.0f, 0.14f));
            t.dauer = bereich(0.70f, 1.55f);
            t.ort = mitte + zufallsRichtung() * (0.50f * sk);
            t.tempo = Vec3{bereich(-6.0f, 6.0f), bereich(5.0f, 13.0f), bereich(-6.0f, 6.0f)};
            t.bremse = 1.2f;
            t.schwere = SCHWERE * 0.45f;
            t.form = {0.016f * rSk, 0.016f * rSk, 0.11f * rSk};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(i % 2 == 0 ? 0xFFD84Cu : 0xFF7A20u, t.farbe);
        }
        {
            Stoss st;
            st.start = zeit;
            st.staerke = 0.85f;
            const float p0 = bereich(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f;
            st.phase[2] = p0 + 0.7854f;
            stoesse_.push_back(st);
        }
        break;
    }
    default: break;
    }
}

} // namespace milly
