// Effekte: Juggernaut und Phase-1-Bosse (Pyromane, Phantom, Techniker mit Sentry und Drohne, EMP-Granate).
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

void Effekte::bossEreignis(const Welt& welt, const Ereignis& e, double zeit, bool fremderSpieler) {
    switch (e.art) {
    case EreignisArt::PyroFlamme: {
        // Flammenwerfer-Strahl (Pyromane-Boss & Spieler-M2-Flammenwerfer): strömende weiche Feuerwolken + Funken + Licht.
        const bool istSpielerFlamme = e.wert == static_cast<int>(WaffenKlasse::Flammenwerfer);
        const Vec3 dir = laenge(e.richtung) > 1.0e-3f ? normiert(e.richtung) : Vec3{0.0f, 0.0f, 1.0f};
        const float weite = std::clamp(e.staerke, 3.0f, 16.0f);
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.14f;
        bl.ort = e.ort + dir * (istSpielerFlamme ? 2.0f : 1.6f);
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.46f;
        bl.farbe[2] = 0.10f;
        bl.staerke = 3.2f;
        bl.radius = 9.5f;
        lichter_.push_back(bl);
        const int wolken = istSpielerFlamme ? 3 : 4;
        for (int k = 0; k < wolken; ++k) {
            Schwaden& f = neuesFeuer(zeit + 0.012 * static_cast<double>(k));
            f.dauer = bereich(0.24f, 0.44f);
            f.ort = e.ort + dir * ((istSpielerFlamme ? 0.40f : 0.25f) + 0.35f * static_cast<float>(k));
            f.tempo = normiert(dir + zufallsRichtung() * (istSpielerFlamme ? 0.16f : 0.20f)) *
                      (weite * bereich(1.45f, 2.05f));
            f.bremse = 2.6f;
            f.auftrieb = 1.6f;
            f.r0 = istSpielerFlamme ? 0.12f : 0.16f;
            f.r1 = bereich(0.50f, 0.80f);
            f.wachsen = 1.8f;
            linearAus(0xFFE064, f.farbe0);
            linearAus(0xC8280A, f.farbe1);
            f.farbWechsel = 0.65f;
            f.deckung = 2.1f;
            f.leuchten0 = 1.0f;
            f.leuchten1 = 0.7f;
            f.aufhellen = 0.55f;
            f.rauschen = 0.78f;
            f.einblenden = 0.05f;
            f.ausblenden = 0.55f;
            f.dreh = bereich(0.0f, 6.28f);
        }
        for (int k = 0; k < 4; ++k) {
            Teilchen& funke = teilchen_.emplace_back();
            funke.start = zeit;
            funke.dauer = bereich(0.24f, 0.52f);
            funke.ort = e.ort + dir * 0.3f;
            funke.tempo = normiert(dir + zufallsRichtung() * 0.32f) * bereich(7.0f, 14.0f);
            funke.bremse = 1.8f;
            funke.schwere = 1.8f;
            funke.form = {0.010f, 0.010f, 0.048f};
            funke.art = InstanzArt::Leuchtend;
            funke.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFE27Au : 0xFF6618u, funke.farbe);
        }
        break;
    }
    case EreignisArt::PyroTankExplosion: {
        // Massive Kraftstofftank-Detonation: große Feuerball-Explosion + Napalm-Stichflamme + orange-rote Trümmer!
        const float rad = std::clamp(e.staerke > 0.5f ? e.staerke : 6.5f, 4.0f, 12.0f);
        explosion(welt, e.ort, rad, EXPLOSION_PYRO_TANK, zeit);
        break;
    }
    case EreignisArt::GegnerDmr: {
        // Phantom: Legacy/ungenutzt
        break;
    }
    case EreignisArt::PhantomShurikenWurf: {
        // Kurzer metallisch-türkiser Handgelenks-Funkenblitz beim 3er-Shuriken-Wurf
        const Vec3 dir = laenge(e.richtung) > 1.0e-3f ? normiert(e.richtung) : Vec3{0.0f, 0.0f, 1.0f};
        for (int k = 0; k < 6; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit + static_cast<double>(k) * 0.008;
            t.dauer = bereich(0.10f, 0.22f);
            t.ort = e.ort;
            t.tempo = normiert(dir + zufallsRichtung() * 0.55f) * bereich(3.5f, 7.5f);
            t.bremse = 2.6f;
            t.schwere = 1.4f;
            t.form = {0.007f, 0.007f, 0.055f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(k % 2 == 0 ? 0x9AF8FFu : 0xE6FFFFu, t.farbe);
        }
        break;
    }
    case EreignisArt::PhantomTeleport: {
        // Markanter Teleport-VFX: dunkler Schatten-Rauch + elektrische Cyan-/Violett-Funken an Absprung- & Landepunkt!
        const Vec3 landung = e.ort;
        const Vec3 absprung = laenge(e.normale) > 0.05f ? e.normale : e.ort;
        for (const Vec3& punkt : {absprung, landung}) {
            BlitzLicht bl;
            bl.start = zeit;
            bl.dauer = 0.22f;
            bl.ort = punkt + Vec3{0.0f, 1.15f, 0.0f};
            bl.farbe[0] = 0.20f;
            bl.farbe[1] = 0.98f;
            bl.farbe[2] = 0.92f;
            bl.staerke = 3.2f;
            bl.radius = 8.5f;
            lichter_.push_back(bl);
            for (int k = 0; k < 6; ++k) {
                Schwaden& w = neuerRauch(zeit + 0.01 * static_cast<double>(k));
                w.dauer = bereich(0.65f, 1.15f);
                w.ort = punkt + Vec3{bereich(-0.35f, 0.35f), bereich(0.35f, 1.65f), bereich(-0.35f, 0.35f)};
                w.tempo = {bereich(-1.6f, 1.6f), bereich(0.4f, 1.4f), bereich(-1.6f, 1.6f)};
                w.bremse = 3.2f;
                w.auftrieb = 0.35f;
                w.r0 = 0.22f;
                w.r1 = bereich(0.65f, 0.95f);
                w.wachsen = 2.0f;
                linearAus(0x101C24, w.farbe0);
                linearAus(0x1E3A44, w.farbe1);
                w.deckung = 1.15f;
                w.leuchten0 = 0.35f;
                w.leuchten1 = 0.0f;
                w.rauschen = 0.85f;
                w.einblenden = 0.04f;
                w.ausblenden = 0.65f;
                w.dreh = bereich(0.0f, 6.28f);
            }
            for (int k = 0; k < 14; ++k) {
                Teilchen& t = teilchen_.emplace_back();
                t.start = zeit;
                t.dauer = bereich(0.18f, 0.45f);
                t.ort = punkt + Vec3{bereich(-0.25f, 0.25f), bereich(0.4f, 1.6f), bereich(-0.25f, 0.25f)};
                t.tempo = zufallsRichtung() * bereich(3.5f, 9.0f);
                t.bremse = 2.2f;
                t.schwere = 1.2f;
                t.form = {0.010f, 0.010f, 0.065f};
                t.art = InstanzArt::Leuchtend;
                t.verlauf = 2;
                linearAus(zufall() < 0.65f ? 0x38FFE8u : 0x7E4BFFu, t.farbe);
            }
        }
        break;
    }
    case EreignisArt::PhantomKatanaZiehen: {
        // Heller metallisch-türkiser Klingenblitz beim Ziehen des Katanas!
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.14f;
        bl.ort = e.ort + Vec3{0.0f, 1.45f, 0.0f};
        bl.farbe[0] = 0.35f;
        bl.farbe[1] = 1.0f;
        bl.farbe[2] = 0.92f;
        bl.staerke = 2.6f;
        bl.radius = 6.5f;
        lichter_.push_back(bl);
        for (int k = 0; k < 8; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.12f, 0.26f);
            t.ort = e.ort + Vec3{0.0f, 1.42f, 0.0f};
            t.tempo = zufallsRichtung() * bereich(2.8f, 6.5f);
            t.bremse = 2.5f;
            t.schwere = 2.0f;
            t.form = {0.008f, 0.008f, 0.055f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xB8FFF6u : 0x3CFFE0u, t.farbe);
        }
        break;
    }
    case EreignisArt::PhantomKatanaHieb: {
        // Weiter Katana-Schwung: leuchtende Klingen-Funken im Bogen + kräftiger Kamera-Ruck bei Treffer!
        const Vec3 dir = laenge(e.richtung) > 1.0e-3f ? normiert(e.richtung) : Vec3{0.0f, 0.0f, 1.0f};
        const Vec3 quer{-dir.z, 0.0f, dir.x};
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.16f;
        bl.ort = e.ort;
        bl.farbe[0] = 0.42f;
        bl.farbe[1] = 1.0f;
        bl.farbe[2] = 0.92f;
        bl.staerke = 3.2f;
        bl.radius = 7.5f;
        lichter_.push_back(bl);
        for (int k = 0; k < 16; ++k) {
            const float u = static_cast<float>(k) / 15.0f;
            const float w = (u - 0.5f) * 2.2f;
            const Vec3 pos = e.ort + (dir * std::cos(w) + quer * std::sin(w)) * 0.85f;
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit + static_cast<double>(u) * 0.04;
            t.dauer = bereich(0.16f, 0.32f);
            t.ort = pos;
            t.tempo = normiert(dir * 0.6f + quer * (u < 0.5f ? -1.0f : 1.0f) + zufallsRichtung() * 0.35f) *
                      bereich(3.5f, 8.0f);
            t.bremse = 3.0f;
            t.schwere = 1.5f;
            t.form = {0.011f, 0.011f, 0.085f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(e.wert == 1 && k % 3 == 0 ? 0xFF3A3A : (k % 2 == 0 ? 0x52FFE8 : 0xE6FFFF), t.farbe);
        }
        if (e.wert == 1 && !fremderSpieler) {
            Ruck r;
            r.start = zeit;
            r.dauer = 0.34f;
            r.rolle = gradZuBogen(1.85f) * (zufall() < 0.5f ? -1.0f : 1.0f);
            r.sichtfeld = 0.038f;
            rucke_.push_back(r);
        }
        break;
    }
    case EreignisArt::SentryAufbau: {
        // Techniker platziert Sentry Gun: kurzer bläulicher Aktivierungsimpuls + Montagefunken
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.18f;
        bl.ort = e.ort + Vec3{0.0f, 0.75f, 0.0f};
        bl.farbe[0] = 0.25f;
        bl.farbe[1] = 0.85f;
        bl.farbe[2] = 1.0f;
        bl.staerke = 2.4f;
        bl.radius = 6.5f;
        lichter_.push_back(bl);
        for (int k = 0; k < 8; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.18f, 0.36f);
            t.ort = e.ort + Vec3{0.0f, 0.55f, 0.0f};
            t.tempo = zufallsRichtung() * bereich(2.2f, 5.5f) + Vec3{0.0f, 1.2f, 0.0f};
            t.bremse = 1.6f;
            t.schwere = SCHWERE;
            t.form = {0.008f, 0.008f, 0.042f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0x54E8FFu : 0xFFAE38u, t.farbe);
        }
        break;
    }
    case EreignisArt::SentryZiel: {
        // Lock-On-Blitz am Sentry (besonders grell-rot bei Aggro-Priorität nach Drohnen-Zerstörung!)
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = e.wert == 1 ? 0.25f : 0.14f;
        bl.ort = e.ort + Vec3{0.0f, SENTRY_HOEHE, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = e.wert == 1 ? 0.12f : 0.24f;
        bl.farbe[2] = 0.08f;
        bl.staerke = e.wert == 1 ? 3.4f : 1.8f;
        bl.radius = e.wert == 1 ? 8.5f : 5.5f;
        lichter_.push_back(bl);
        break;
    }
    case EreignisArt::SentrySchuss: {
        // Sentry Gun feuert: kräftiger Mündungsblitz + Funken
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.075f;
        bl.ort = e.ort;
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.62f;
        bl.farbe[2] = 0.20f;
        bl.staerke = 2.4f;
        bl.radius = 8.0f;
        lichter_.push_back(bl);
        for (int k = 0; k < 3; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.10f, 0.22f);
            t.ort = e.ort;
            t.tempo = zufallsRichtung() * bereich(2.8f, 6.2f);
            t.bremse = 1.8f;
            t.schwere = SCHWERE;
            t.form = {0.006f, 0.006f, 0.036f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFD472u : 0xFF7A28u, t.farbe);
        }
        break;
    }
    case EreignisArt::DrohneExplosion: {
        // Techniker-Schutz-Drohne explodiert über ihm: elektrischer Cyan-Feuer-Burst + Metalltrümmer + Funken!
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.36f;
        bl.ort = e.ort;
        bl.farbe[0] = 0.38f;
        bl.farbe[1] = 0.88f;
        bl.farbe[2] = 1.0f;
        bl.staerke = 5.4f;
        bl.radius = 13.0f;
        lichter_.push_back(bl);
        explosion(welt, e.ort, 3.6f, EXPLOSION_DROHNE, zeit);
        for (int k = 0; k < 24; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.28f, 0.68f);
            t.ort = e.ort;
            t.tempo = zufallsRichtung() * bereich(4.5f, 12.0f);
            t.bremse = 1.4f;
            t.schwere = SCHWERE * 0.7f;
            t.form = {0.011f, 0.011f, 0.072f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.65f ? 0x42F2FFu : 0xFFA838u, t.farbe);
        }
        break;
    }
    case EreignisArt::EmpExplosion: {
        // EMP-Granate detoniert: großer elektrischer Cyan-Blau-Impulsring + knisternde Blitze + Kamera-Stoß!
        const float rad = std::clamp(e.staerke > 0.5f ? e.staerke : 6.0f, 3.0f, 12.0f);
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.42f;
        bl.ort = e.ort + Vec3{0.0f, 0.5f, 0.0f};
        bl.farbe[0] = 0.25f;
        bl.farbe[1] = 0.80f;
        bl.farbe[2] = 1.0f;
        bl.staerke = 6.2f;
        bl.radius = std::max(rad * 2.4f, 14.0f);
        lichter_.push_back(bl);

        // Leuchtende blaue EMP-Kernkugel (verfliegt blitzartig nach außen)
        {
            Schwaden& k = neuesFeuer(zeit);
            k.dauer = 0.30f;
            k.ort = e.ort + Vec3{0.0f, 0.35f, 0.0f};
            k.r0 = 0.45f;
            k.r1 = rad * 0.85f;
            k.wachsen = 3.2f;
            k.form = {1.0f, 0.55f, 1.0f};
            linearAus(0x88F4FF, k.farbe0);
            linearAus(0x1C6EFF, k.farbe1);
            k.deckung = 1.8f;
            k.leuchten0 = 1.0f;
            k.leuchten1 = 0.8f;
            k.aufhellen = 0.85f;
            k.rauschen = 0.35f;
            k.einblenden = 0.02f;
            k.ausblenden = 0.75f;
        }
        // Schnell expandierender Ring aus 28 elektrischen EMP-Funken-Strichen!
        for (int i = 0; i < 28; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 28.0f) + bereich(-0.08f, 0.08f);
            const Vec3 rDir{std::cos(w), bereich(0.05f, 0.35f), std::sin(w)};
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.28f, 0.52f);
            t.ort = e.ort + Vec3{0.0f, 0.28f, 0.0f};
            t.tempo = normiert(rDir) * (rad * bereich(2.2f, 3.4f));
            t.bremse = 2.6f;
            t.schwere = 1.5f;
            t.form = {0.016f, 0.016f, 0.14f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(i % 2 == 0 ? 0x52F0FFu : 0x3A86FFu, t.farbe);
        }
        // Aufwärts schießende elektrische Entladungsfunken
        for (int i = 0; i < 14; ++i) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit + static_cast<double>(bereich(0.0f, 0.08f));
            t.dauer = bereich(0.32f, 0.70f);
            t.ort = e.ort + Vec3{bereich(-0.5f, 0.5f), 0.25f, bereich(-0.5f, 0.5f)};
            t.tempo = {bereich(-2.5f, 2.5f), bereich(4.0f, 9.5f), bereich(-2.5f, 2.5f)};
            t.bremse = 1.8f;
            t.schwere = SCHWERE * 0.5f;
            t.form = {0.012f, 0.012f, 0.09f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xB6F8FFu : 0x36D4FFu, t.farbe);
        }
        const SpielerZustand& spieler = welt.zustand().spiel.spieler;
        if (!spieler.tot) {
            const float d = laenge(e.ort - (spieler.ort + Vec3{0.0f, 1.4f, 0.0f}));
            const float n = std::clamp(1.0f - d / (rad * 2.2f + 4.0f), 0.0f, 1.0f);
            if (n > 0.0f) {
                const bool imRadius = d <= rad + 1.5f;
                Stoss st;
                st.start = zeit;
                st.staerke = imRadius ? 0.85f : (0.55f * n * n);
                for (float& p : st.phase) p = bereich(0.0f, 6.2832f);
                stoesse_.push_back(st);
                if (imRadius) {
                    Ruck r;
                    r.start = zeit;
                    r.dauer = 0.24f;
                    r.rolle = 0.032f;
                    r.sichtfeld = 0.030f;
                    rucke_.push_back(r);
                }
            }
        }
        break;
    }
    default: break;
    }
}

void Effekte::verfolgeJuggernauts(const Welt& welt, double beginn, double ende) {
    if (!hatSpielregeln(welt.szene())) return;
    const SpielZustand& sp = welt.zustand().spiel;
    const std::vector<SoldatZustand>& soldaten = sp.soldaten;
    if (juggernauts_.size() != soldaten.size()) juggernauts_.resize(soldaten.size());
    const float dt = static_cast<float>(TAKT_DAUER);
    const Vec3 spielerOrt = sp.spieler.ort;
    for (std::size_t i = 0; i < soldaten.size(); ++i) {
        const SoldatZustand& g = soldaten[i];
        JuggernautEffekt& je = juggernauts_[i];
        if (g.typ != GegnerTyp::Juggernaut) {
            je = JuggernautEffekt{};
            continue;
        }
        je.anlaufSperre = std::max(je.anlaufSperre - dt, 0.0f);
        je.dampfRest = std::max(je.dampfRest - dt, 0.0f);
        if (!g.lebt) {
            // Kurzschluss-Funken & dunkler Rauch, wenn ein Juggernaut endlich fällt!
            if (je.warLebend) {
                const Vec3 kopfOrt = g.figur.pos + Vec3{0.0f, 1.85f, 0.0f};
                for (int k = 0; k < 14; ++k) {
                    Teilchen& t = teilchen_.emplace_back();
                    t.start = beginn;
                    t.dauer = bereich(0.22f, 0.55f);
                    t.ort = kopfOrt;
                    t.tempo = zufallsRichtung() * bereich(2.5f, 6.5f) + Vec3{0.0f, 1.6f, 0.0f};
                    t.bremse = 1.4f;
                    t.schwere = SCHWERE;
                    t.form = {0.008f, 0.008f, 0.05f};
                    t.art = InstanzArt::Leuchtend;
                    t.verlauf = 2;
                    linearAus(zufall() < 0.55f ? 0xFF3A1E : 0xFFC05C, t.farbe);
                }
            }
            je = JuggernautEffekt{};
            continue;
        }

        const Vec3 kopfOrt = g.figur.pos + Vec3{0.0f, 1.88f, 0.0f};
        const float abstand = laenge(g.figur.pos - spielerOrt);

        // 1. Düsteres Kriegshorn einmalig beim ersten Erfassen oder wenn der Koloss in bedrohliche Nähe kommt.
        if (!je.hornGespielt && (g.figur.anschlag > 0.30f || abstand < 28.0f)) {
            je.hornGespielt = true;
            EffektKlang horn;
            horn.klang = Klang::JuggernautHorn;
            horn.ort = kopfOrt;
            horn.lautstaerke = 0.90f;
            horn.tonhoehe = 0.96f + 0.08f * klangZufall01();
            klaenge_.push_back(horn);
        }

        // 2. Minigun-Anlauf-Warnsignal & Hochdrehen, sobald er in die Anlauf-Phase (>= 0.58) eintritt.
        if (g.figur.anschlag >= 0.58f && je.letzterAnschlag < 0.58f && je.anlaufSperre <= 0.0f) {
            je.anlaufSperre = 1.2f;
            EffektKlang anlauf;
            anlauf.klang = Klang::JuggernautAnlauf;
            anlauf.ort = g.figur.pos + Vec3{0.0f, 1.35f, 0.0f};
            anlauf.lautstaerke = 0.95f;
            anlauf.tonhoehe = 0.97f + 0.06f * klangZufall01();
            klaenge_.push_back(anlauf);
        }

        // 3. Nach langem Dauerfeuer zischt Dampf aus den glühenden Minigun-Läufen.
        if (je.letzterAnschlag >= 0.92f && g.figur.anschlag < 0.60f) {
            je.dampfRest = 2.0f;
        }
        if (je.dampfRest > 0.0f && zufall() < 0.35f) {
            const Vec3 vorn{std::sin(g.figur.richtung), 0.0f, std::cos(g.figur.richtung)};
            const Vec3 rechts{-vorn.z, 0.0f, vorn.x};
            Schwaden& w = neuesFeuer(beginn + static_cast<double>(bereich(0.0f, dt)));
            w.dauer = bereich(0.55f, 0.95f);
            w.ort = g.figur.pos + Vec3{0.0f, 1.28f, 0.0f} + vorn * 0.95f + rechts * 0.16f;
            w.tempo = {bereich(-0.2f, 0.2f), bereich(0.6f, 1.1f), bereich(-0.2f, 0.2f)};
            w.bremse = 1.6f;
            w.auftrieb = 0.45f;
            w.r0 = 0.05f;
            w.r1 = 0.22f;
            w.wachsen = 1.4f;
            linearAus(0xCFCBC4, w.farbe0);
            linearAus(0x908C86, w.farbe1);
            w.deckung = 0.35f * std::min(je.dampfRest, 1.0f);
            w.rauschen = 0.85f;
            w.einblenden = 0.12f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }

        // 4. Bedrohliches pulsierendes rotes Warnlicht um Visier & Brust (leuchtet Wände/Kisten unheimlich rot an!).
        if (abstand < 36.0f) {
            const float puls = 0.78f + 0.22f * std::sin(static_cast<float>(ende) * 5.2f + 1.9f * static_cast<float>(i));
            const float aktivBoost = g.figur.anschlag >= 0.58f ? 1.35f : 1.0f;
            BlitzLicht aura;
            aura.start = beginn;
            aura.dauer = 0.036f; // überbrückt sauber die Zeit bis zum nächsten Takt
            aura.ort = kopfOrt + Vec3{std::sin(g.figur.richtung) * 0.28f, -0.08f, std::cos(g.figur.richtung) * 0.28f};
            aura.farbe[0] = 1.0f;
            aura.farbe[1] = 0.10f;
            aura.farbe[2] = 0.05f;
            aura.staerke = 1.15f * puls * aktivBoost;
            aura.radius = 4.6f;
            lichter_.push_back(aura);
        }

        je.warLebend = true;
        je.letzterAnschlag = g.figur.anschlag;
    }
}

void Effekte::verfolgeBosse(const Welt& welt, double beginn, double ende) {
    (void)ende;
    if (!hatSpielregeln(welt.szene())) return;
    const SpielZustand& sp = welt.zustand().spiel;
    const float dt = static_cast<float>(TAKT_DAUER);

    // 1. Lebende Phase-1-Bosse: qualmender zerstörter Pyromane-Tank + Techniker-Drohnen-Funken
    for (const SoldatZustand& g : sp.soldaten) {
        if (!g.lebt) continue;
        if (g.typ == GegnerTyp::Pyromane && !g.tankIntakt) {
            // Zerstörter Rückentank qualmt dauerhaft dunkel + sprüht vereinzelt Glut-Funken!
            const PyroTankGeometrie tg = berechnePyroTank(g.figur);
            if (zufall() < 0.42f) {
                Schwaden& w = neuerRauch(beginn + static_cast<double>(bereich(0.0f, dt)));
                w.dauer = bereich(0.95f, 1.55f);
                w.ort = tg.mitte + Vec3{bereich(-0.12f, 0.12f), 0.10f, bereich(-0.12f, 0.12f)};
                w.tempo = {bereich(-0.25f, 0.25f), bereich(0.85f, 1.45f), bereich(-0.25f, 0.25f)};
                w.bremse = 1.2f;
                w.auftrieb = 0.25f;
                w.r0 = 0.08f;
                w.r1 = bereich(0.32f, 0.48f);
                w.wachsen = 1.5f;
                linearAus(0x1E1B1A, w.farbe0);
                linearAus(0x4E4A46, w.farbe1);
                w.deckung = 0.65f;
                w.rauschen = 0.85f;
                w.einblenden = 0.10f;
                w.ausblenden = 0.65f;
                w.dreh = bereich(0.0f, 6.28f);
            }
            if (zufall() < 0.24f) {
                Teilchen& funke = teilchen_.emplace_back();
                funke.start = beginn + static_cast<double>(bereich(0.0f, dt));
                funke.dauer = bereich(0.22f, 0.48f);
                funke.ort = tg.mitte;
                funke.tempo = zufallsRichtung() * bereich(1.4f, 3.8f) + Vec3{0.0f, 1.0f, 0.0f};
                funke.bremse = 1.4f;
                funke.schwere = SCHWERE * 0.7f;
                funke.form = {0.008f, 0.008f, 0.036f};
                funke.art = InstanzArt::Leuchtend;
                funke.verlauf = 2;
                linearAus(zufall() < 0.5f ? 0xFF8C24u : 0xFFE070u, funke.farbe);
            }
        } else if (g.typ == GegnerTyp::Techniker && g.drohneAktiv) {
            // Beschädigte Schutz-Drohne sprüht elektrische Funken; aktives Schutzfeld erzeugt feine Cyan-Partikel.
            const DrohneGeometrie dg = berechneTechnikerDrohne(g.figur);
            const float funkChance = g.drohneHpAnteil < 0.50f ? 0.40f : (g.schildFeldAktiv ? 0.14f : 0.0f);
            if (zufall() < funkChance) {
                Teilchen& funke = teilchen_.emplace_back();
                funke.start = beginn + static_cast<double>(bereich(0.0f, dt));
                funke.dauer = bereich(0.18f, 0.40f);
                funke.ort = dg.mitte + Vec3{bereich(-0.14f, 0.14f), bereich(-0.08f, 0.08f), bereich(-0.14f, 0.14f)};
                funke.tempo = zufallsRichtung() * bereich(1.0f, 2.8f);
                funke.bremse = 2.4f;
                funke.schwere = g.drohneHpAnteil < 0.50f ? SCHWERE * 0.6f : -0.4f;
                funke.form = {0.007f, 0.007f, 0.034f};
                funke.art = InstanzArt::Leuchtend;
                funke.verlauf = 2;
                linearAus(g.drohneHpAnteil < 0.50f && zufall() < 0.45f ? 0xFFA232u : 0x38ECFFu, funke.farbe);
            }
        }
    }

    // 2. Schwer beschädigte Sentry Guns qualmen & funken sichtbar
    for (const SentryZustand& sg : sp.sentries) {
        const float hpAnteil = sg.gesundheitMax > 0.0f ? (sg.gesundheit / sg.gesundheitMax) : 1.0f;
        if (hpAnteil >= 0.45f) continue;
        if (zufall() < 0.28f) {
            Schwaden& w = neuerRauch(beginn + static_cast<double>(bereich(0.0f, dt)));
            w.dauer = bereich(0.75f, 1.25f);
            w.ort = sg.ort + Vec3{bereich(-0.10f, 0.10f), SENTRY_MUENDUNG_HOEHE + 0.06f, bereich(-0.10f, 0.10f)};
            w.tempo = {bereich(-0.2f, 0.2f), bereich(0.7f, 1.2f), bereich(-0.2f, 0.2f)};
            w.bremse = 1.4f;
            w.auftrieb = 0.25f;
            w.r0 = 0.06f;
            w.r1 = 0.26f;
            w.wachsen = 1.5f;
            linearAus(0x282624, w.farbe0);
            linearAus(0x5A5652, w.farbe1);
            w.deckung = 0.50f;
            w.rauschen = 0.8f;
            w.einblenden = 0.10f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }
        if (zufall() < 0.20f) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = beginn + static_cast<double>(bereich(0.0f, dt));
            t.dauer = bereich(0.16f, 0.36f);
            t.ort = sg.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f};
            t.tempo = zufallsRichtung() * bereich(1.8f, 4.2f) + Vec3{0.0f, 0.8f, 0.0f};
            t.bremse = 1.8f;
            t.schwere = SCHWERE;
            t.form = {0.007f, 0.007f, 0.036f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFB84Cu : 0x52E6FFu, t.farbe);
        }
    }

    // 3. Fliegende EMP-Granaten & Phantom-Shurikens sprühen feine Funken
    for (const Granate& g : sp.granaten) {
        if (g.art == GRANATE_SHURIKEN) {
            if (zufall() < 0.35f) {
                Teilchen& t = teilchen_.emplace_back();
                t.start = beginn + static_cast<double>(bereich(0.0f, dt));
                t.dauer = bereich(0.08f, 0.18f);
                t.ort = g.ort;
                t.tempo = zufallsRichtung() * bereich(0.8f, 2.2f);
                t.bremse = 2.8f;
                t.schwere = 0.8f;
                t.form = {0.005f, 0.005f, 0.032f};
                t.art = InstanzArt::Leuchtend;
                t.verlauf = 2;
                linearAus(zufall() < 0.5f ? 0x86F4FFu : 0xE2FCFFu, t.farbe);
            }
            continue;
        }
        if (g.art != GRANATE_EMP) continue;
        if (zufall() < 0.55f) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = beginn + static_cast<double>(bereich(0.0f, dt));
            t.dauer = bereich(0.12f, 0.26f);
            t.ort = g.ort;
            t.tempo = zufallsRichtung() * bereich(1.2f, 3.2f);
            t.bremse = 2.6f;
            t.schwere = 1.5f;
            t.form = {0.007f, 0.007f, 0.038f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0x4CEEFFu : 0xA8F6FFu, t.farbe);
        }
    }

    // 4. Phase 2 BIG BOSS (Kommandant VEX): Rauch/Funken an abgesprengten Modulen, Overdrive-Glut & Napalm-Funken
    if (sp.vex.aktiv) {
        if (sp.vex.soldatIndex >= 0 && static_cast<std::size_t>(sp.vex.soldatIndex) < sp.soldaten.size()) {
            const SoldatZustand& vex = sp.soldaten[static_cast<std::size_t>(sp.vex.soldatIndex)];
            if (vex.lebt && vex.typ == GegnerTyp::KommandantVex) {
                const float vSkala = std::clamp(std::max(1.0f, vex.figur.fuelle), 1.0f, VEX_SKALA_MAX);
                const float rSk = 0.55f + 0.45f * vSkala;
                auto modulQualm = [&](Vec3 ort, bool cyan) {
                    if (zufall() < 0.30f) {
                        Schwaden& w = neuerRauch(beginn + static_cast<double>(bereich(0.0f, dt)));
                        w.dauer = bereich(0.85f, 1.45f);
                        w.ort = ort;
                        w.tempo = {bereich(-0.28f, 0.28f), bereich(0.9f, 1.6f), bereich(-0.28f, 0.28f)};
                        w.bremse = 1.3f;
                        w.auftrieb = 0.25f;
                        w.r0 = 0.07f * rSk;
                        w.r1 = bereich(0.28f, 0.46f) * rSk;
                        w.wachsen = 1.5f;
                        linearAus(0x1E1B1A, w.farbe0);
                        linearAus(0x524E4A, w.farbe1);
                        w.deckung = 0.55f;
                        w.rauschen = 0.85f;
                        w.einblenden = 0.10f;
                        w.ausblenden = 0.65f;
                        w.dreh = bereich(0.0f, 6.28f);
                    }
                    if (zufall() < 0.22f) {
                        Teilchen& t = teilchen_.emplace_back();
                        t.start = beginn + static_cast<double>(bereich(0.0f, dt));
                        t.dauer = bereich(0.20f, 0.44f);
                        t.ort = ort;
                        t.tempo = zufallsRichtung() * bereich(1.6f, 4.4f) + Vec3{0.0f, 1.0f, 0.0f};
                        t.bremse = 1.6f;
                        t.schwere = SCHWERE * 0.7f;
                        t.form = {0.010f * rSk, 0.010f * rSk, 0.052f * rSk};
                        t.art = InstanzArt::Leuchtend;
                        t.verlauf = 2;
                        linearAus(cyan ? 0x3CEEFFu : 0xFF8C24u, t.farbe);
                    }
                };
                if ((sp.vex.modulMaske & 0x01u) == 0u) modulQualm(berechneVexRaketenwerfer(vex.figur).mitte, false);
                if ((sp.vex.modulMaske & 0x02u) == 0u) modulQualm(berechneVexEnergieModul(vex.figur, true).mitte, true);
                if ((sp.vex.modulMaske & 0x04u) == 0u) modulQualm(berechneVexEnergieModul(vex.figur, false).mitte, true);

                // Phase 3 Overdrive: glühende Hitzefunken steigen kontinuierlich vom Exo-Anzug auf
                if ((sp.vex.ueberhitzt || sp.vex.phase >= 3) && zufall() < 0.55f) {
                    Teilchen& t = teilchen_.emplace_back();
                    t.start = beginn + static_cast<double>(bereich(0.0f, dt));
                    t.dauer = bereich(0.50f, 1.05f);
                    t.ort = vex.figur.pos + Vec3{bereich(-0.42f * vSkala, 0.42f * vSkala),
                                                 bereich(0.85f * vSkala, 1.95f * vSkala),
                                                 bereich(-0.42f * vSkala, 0.42f * vSkala)};
                    t.tempo = {bereich(-0.8f, 0.8f), bereich(1.8f, 3.6f), bereich(-0.8f, 0.8f)};
                    t.bremse = 1.4f;
                    t.schwere = -0.35f;
                    t.form = {0.012f * rSk, 0.012f * rSk, 0.038f * rSk};
                    t.art = InstanzArt::Leuchtend;
                    t.verlauf = 2;
                    linearAus(zufall() < 0.5f ? 0xFF2810u : 0xFFAA30u, t.farbe);
                }
            }
        }
        // Brennende Napalm-Feuerlinie: kontinuierlich aufsteigende Glut-Funken entlang der Linie
        if (sp.vex.napalmAktiv && zufall() < 0.75f) {
            const float u = zufall();
            const Vec3 p = mische(sp.vex.napalmStart, sp.vex.napalmEnde, u) +
                           Vec3{bereich(-0.45f, 0.45f), 0.22f, bereich(-0.45f, 0.45f)};
            Teilchen& ember = teilchen_.emplace_back();
            ember.start = beginn + static_cast<double>(bereich(0.0f, dt));
            ember.dauer = bereich(0.50f, 1.05f);
            ember.ort = p;
            ember.tempo = {bereich(-0.9f, 0.9f), bereich(1.8f, 3.8f), bereich(-0.9f, 0.9f)};
            ember.bremse = 1.5f;
            ember.schwere = -0.40f;
            ember.form = {0.012f, 0.012f, 0.028f};
            ember.art = InstanzArt::Leuchtend;
            ember.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFD464u : 0xFF5A14u, ember.farbe);
        }
    }
}

} // namespace milly
