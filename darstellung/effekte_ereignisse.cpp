// Effekte: verarbeite() verteilt die Ereignisse eines Takts auf die Ereignis-Gruppen; dazu die kleineren
// Gruppen und die Arbeit pro Takt (XP-Kette, Magazin, Aufprall-Klänge, Zischen, Aufräumen).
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

void Effekte::verarbeite(const Welt& welt, const Einstellungen& einstellungen, float seitenverhaeltnis, int eigenerPlatz) {
    klaenge_.clear();
    const double ende = static_cast<double>(welt.zustand().takt) * TAKT_DAUER;
    const double beginn = ende - TAKT_DAUER;

    for (const Ereignis& e : welt.ereignisse()) {
        const double zeit = beginn + static_cast<double>(e.verzoegerung);
        const bool fremderSpieler = eigenerPlatz >= 0 && e.spieler >= 0 && e.spieler != eigenerPlatz;
        switch (e.art) {
        case EreignisArt::Einschlag: einschlag(welt, e.ort, e.normale, e.richtung, e.staerke, false, zeit); break;
        case EreignisArt::Austritt: einschlag(welt, e.ort, e.normale, e.richtung, e.staerke, true, zeit); break;
        case EreignisArt::Explosion: explosion(welt, e.ort, e.staerke, e.wert, zeit); break;
        // M5a, Schritt 6: Rucke beim Kopfschuss-Kill, Sniper-Kill und bei eigenem Schaden, Plattenbruch für die Anzeige.
        case EreignisArt::Kill:
        case EreignisArt::Medaille:
        case EreignisArt::SpielerSchaden:
            ruckEreignis(welt, e, zeit, fremderSpieler);
            break;
        case EreignisArt::PlatteBruch: plattenBruch_ = zeit; break;
        case EreignisArt::Schuss:
        case EreignisArt::SchussGedaempft:
        case EreignisArt::SchrotSchuss:
            schussEreignis(welt, e, einstellungen, seitenverhaeltnis, zeit, fremderSpieler);
            break;
        case EreignisArt::GegnerLmg:
        case EreignisArt::GegnerSchrittSchwer:
        case EreignisArt::GegnerSniper:
        case EreignisArt::GegnerSchuss:
            gegnerSchussEreignis(welt, e, zeit);
            break;
        case EreignisArt::Pumpen:
            // Beim Chambern aus leer (wert 1, M5a) wird gepumpt, ohne dass eine Hülse herauskommt.
            if (!fremderSpieler && e.wert != 1) {
                const int k = e.waffe == static_cast<std::uint8_t>(WaffenKlasse::Scharfschuetze)
                                  ? static_cast<int>(WaffenKlasse::Scharfschuetze)
                                  : static_cast<int>(WaffenKlasse::Schrotflinte);
                // Sniper: Die Hülse fliegt heraus, wenn der Kammerstängel ganz hinten ist (etwa 0,3 s später).
                huelse(welt, k, einstellungen, seitenverhaeltnis, zeit + (k == static_cast<int>(WaffenKlasse::Schrotflinte) ? 0.0 : 0.30));
            }
            break;
        case EreignisArt::GegnerTreffer:
            gegnerTreffer(welt, e.ort, e.richtung, e.staerke, e.wert, einstellungen.blut, zeit);
            break;
        case EreignisArt::MolotovBruch:
        case EreignisArt::RaketeAbschuss:
            molotovRaketeEreignis(welt, e, zeit);
            break;
        // --- Boss-Offensive Phase 1: Pyromane, Phantom, Techniker/Pionier ---
        case EreignisArt::PyroFlamme:
        case EreignisArt::PyroTankExplosion:
        case EreignisArt::GegnerDmr:
        case EreignisArt::PhantomShurikenWurf:
        case EreignisArt::PhantomTeleport:
        case EreignisArt::PhantomKatanaZiehen:
        case EreignisArt::PhantomKatanaHieb:
        case EreignisArt::SentryAufbau:
        case EreignisArt::SentryZiel:
        case EreignisArt::SentrySchuss:
        case EreignisArt::DrohneExplosion:
        case EreignisArt::EmpExplosion:
            bossEreignis(welt, e, zeit, fremderSpieler);
            break;
        // --- Phase 2 BIG BOSS: Kommandant VEX ---
        case EreignisArt::VexLandung:
        case EreignisArt::VexPhaseWechsel:
        case EreignisArt::VexModulZerstoert:
        case EreignisArt::VexExoSprung:
        case EreignisArt::VexSchildBruch:
        case EreignisArt::VexFackel:
        case EreignisArt::VexRaketenFaecher:
        case EreignisArt::VexBesiegt:
            vexEreignis(welt, e, zeit);
            break;
        default: break;
        }
    }

    zaehleXp(welt, ende);

    // M5a, Schritt 5: brennende Gegner, Juggernaut- & Phase-1-Boss-Effekte und Rauch aus dem Lauf.
    brennendeGegner(welt, beginn);
    verfolgeJuggernauts(welt, beginn, ende);
    verfolgeBosse(welt, beginn, ende);
    laufRauch(welt, einstellungen, seitenverhaeltnis, beginn, ende);

    feuerfelderUndRaketen(welt, beginn);
    magazinFaellt(welt, einstellungen, seitenverhaeltnis, ende);
    aufprallKlaenge(beginn, ende);
    zischenUndFallen(welt);
    aufraeumen(einstellungen, beginn, ende);
}

void Effekte::ruckEreignis(const Welt& welt, const Ereignis& e, double zeit, bool fremderSpieler) {
    switch (e.art) {
    case EreignisArt::Kill: {
        const bool istSniper =
            !fremderSpieler && welt.waffe() && welt.waffe()->klasse == WaffenKlasse::Scharfschuetze;
        if (e.wert == 1) {
            Ruck r;
            r.start = zeit;
            r.dauer = istSniper ? 0.26f : 0.22f;
            r.rolle = gradZuBogen(istSniper ? 0.95f : 0.6f) * (zufall() < 0.5f ? -1.0f : 1.0f);
            r.sichtfeld = istSniper ? -0.075f : -0.05f; // kräftigerer Snap bei Sniper-Kopfschuss
            rucke_.push_back(r);
            if (istSniper) {
                BlitzLicht bl;
                bl.start = zeit;
                bl.dauer = 0.09f;
                bl.ort = e.ort + Vec3{0.0f, 0.25f, 0.0f};
                bl.farbe[0] = 1.0f;
                bl.farbe[1] = 0.88f;
                bl.farbe[2] = 0.58f;
                bl.staerke = 2.6f;
                bl.radius = 6.5f;
                lichter_.push_back(bl);
            }
        } else if (istSniper) {
            // Auch ein Sniper-Körper-Kill bekommt einen knackigen, belohnenden FOV-Snap!
            Ruck r;
            r.start = zeit;
            r.dauer = 0.18f;
            r.rolle = gradZuBogen(0.42f) * (zufall() < 0.5f ? -1.0f : 1.0f);
            r.sichtfeld = -0.042f;
            rucke_.push_back(r);
        }
        break;
    }
    case EreignisArt::Medaille:
        if (!fremderSpieler && hatSpielregeln(welt.szene())) {
            bool kollateral = false;
            for (const Auszeichnung& aus : welt.zustand().spiel.anzeige.auszeichnungen) {
                if (!aus.serie && aus.medaille == Medaille::Kollateral && aus.alter <= static_cast<float>(TAKT_DAUER) * 1.5f) {
                    kollateral = true;
                    break;
                }
            }
            if (kollateral) {
                Ruck r;
                r.start = zeit;
                r.dauer = 0.30f;
                r.rolle = gradZuBogen(1.1f) * (zufall() < 0.5f ? -1.0f : 1.0f);
                r.sichtfeld = -0.085f;
                rucke_.push_back(r);
            }
        }
        break;
    case EreignisArt::SpielerSchaden: {
        Ruck r;
        r.start = zeit;
        r.dauer = 0.25f;
        r.rolle = gradZuBogen(bereich(0.8f, 1.3f)) * std::clamp(e.staerke, 0.3f, 1.0f) * (zufall() < 0.5f ? -1.0f : 1.0f);
        r.sichtfeld = 0.02f * std::clamp(e.staerke, 0.3f, 1.0f); // kurz etwas weiter (zurückgestoßen)
        rucke_.push_back(r);
        break;
    }
    default: break;
    }
}

void Effekte::schussEreignis(const Welt& welt, const Ereignis& e, const Einstellungen& einstellungen,
                             float seitenverhaeltnis, double zeit, bool fremderSpieler) {
    switch (e.art) {
    case EreignisArt::Schuss:
    case EreignisArt::SchussGedaempft:
    case EreignisArt::SchrotSchuss: {
        const bool gedaempft = e.art == EreignisArt::SchussGedaempft;
        const bool schrot = e.art == EreignisArt::SchrotSchuss;
        // M5b, Schritt 7: kurzer Lichtblitz des Mündungsfeuers auf Umgebung und Waffe.
        if (fremderSpieler) {
            // Koop: Schüsse von Mitspielern blitzen am Mitspieler — nicht an der eigenen Waffe
            // und heizen auch nicht den eigenen Lauf auf!
            BlitzLicht bl;
            bl.start = zeit;
            bl.dauer = gedaempft ? 0.05f : 0.075f;
            bl.ort = e.ort;
            bl.farbe[0] = 1.0f;
            bl.farbe[1] = 0.72f;
            bl.farbe[2] = 0.28f;
            bl.staerke = gedaempft ? 0.55f : 2.1f;
            bl.radius = gedaempft ? 3.8f : 7.5f;
            lichter_.push_back(bl);
            break;
        }
        {
            Auswurf a;
            if (muendungsPunkt(welt, welt.zustand().spiel, einstellungen, seitenverhaeltnis, &a)) {
                BlitzLicht bl;
                bl.start = zeit;
                bl.dauer = gedaempft ? 0.055f : 0.08f;
                bl.ort = a.ort + a.vorn * 0.20f;
                bl.farbe[0] = 1.0f;
                bl.farbe[1] = 0.72f;
                bl.farbe[2] = 0.28f;
                bl.staerke = gedaempft ? 0.65f : (schrot ? 3.2f : 2.4f);
                bl.radius = gedaempft ? 4.2f : (schrot ? 10.0f : 8.5f);
                lichter_.push_back(bl);
            }
        }
        if (schrot) break;
        // Sniper: lange, helle Überschall-Leuchtspur (0,18 s) aus der frischen Spielkern-Spur dieses Takts erzeugen.
        if (e.waffe == static_cast<std::uint8_t>(WaffenKlasse::Scharfschuetze) && hatSpielregeln(welt.szene())) {
            for (const Leuchtspur& l : welt.zustand().spiel.spuren) {
                if (!l.vomSpieler || l.alter > static_cast<float>(TAKT_DAUER) * 1.5f) continue;
                SniperSpur sp;
                sp.start = zeit;
                sp.dauer = 0.18f;
                sp.von = l.von;
                sp.nach = l.nach;
                sniperSpuren_.push_back(sp);
            }
        }
        // Der Lauf wird heiß (M5a, Schritt 5: Rauch aus dem Lauf nach langem Dauerfeuer).
        hitze_ = std::min(hitze_ + ((e.waffe == static_cast<std::uint8_t>(WaffenKlasse::Schrotflinte) ||
                                     e.waffe == static_cast<std::uint8_t>(WaffenKlasse::Scharfschuetze))
                                        ? 2.0f
                                        : 1.0f),
                          40.0f);
        letzterSchuss_ = zeit;
        // Die Schrotflinte wirft ihre Hülse erst beim Pumpen aus, das Repetiergewehr beim Repetieren
        // (Sniper-Einschub; mit Halbautomatik-Umbau wie ein Gewehr beim Schuss). Granatwerfer, Revolver und Armbrust werfen keine Hülse.
        if (e.waffe != static_cast<std::uint8_t>(WaffenKlasse::Schrotflinte) &&
            e.waffe != static_cast<std::uint8_t>(WaffenKlasse::Granatwerfer) &&
            e.waffe != static_cast<std::uint8_t>(WaffenKlasse::Revolver) &&
            e.waffe != static_cast<std::uint8_t>(WaffenKlasse::Armbrust) &&
            e.waffe != static_cast<std::uint8_t>(WaffenKlasse::Rpg) &&
            e.waffe != static_cast<std::uint8_t>(WaffenKlasse::Flammenwerfer) &&
            !(e.waffe == static_cast<std::uint8_t>(WaffenKlasse::Scharfschuetze) && welt.waffe() && welt.waffe()->pumpe)) {
            huelse(welt, e.waffe, einstellungen, seitenverhaeltnis, zeit);
        }
        break;
    }
    default: break;
    }
}

void Effekte::gegnerSchussEreignis(const Welt& welt, const Ereignis& e, double zeit) {
    switch (e.art) {
    case EreignisArt::GegnerLmg: { // Juggernaut: schweres Rotary-Minigun-Feuer mit Funken, Rauch & Lichtblitz
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.085f;
        bl.ort = e.ort;
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.48f;
        bl.farbe[2] = 0.14f;
        bl.staerke = 3.2f;
        bl.radius = 10.5f;
        lichter_.push_back(bl);
        // Wuchtiger Rotary-Druck zusätzlich zum LMG-Grundklang
        EffektKlang schuss;
        schuss.klang = Klang::JuggernautSchuss;
        schuss.ort = e.ort;
        schuss.lautstaerke = 0.80f;
        schuss.tonhoehe = 0.94f + 0.12f * klangZufall01();
        schuss.verzoegerung = e.verzoegerung;
        klaenge_.push_back(schuss);
        // Glühende Mündungsfunken aus den rotierenden Läufen
        for (int k = 0; k < 4; ++k) {
            Teilchen& t = teilchen_.emplace_back();
            t.start = zeit;
            t.dauer = bereich(0.12f, 0.26f);
            t.ort = e.ort;
            t.tempo = zufallsRichtung() * bereich(3.2f, 7.5f) + Vec3{0.0f, bereich(0.4f, 1.8f), 0.0f};
            t.bremse = 2.0f;
            t.schwere = SCHWERE;
            t.form = {0.007f, 0.007f, 0.045f};
            t.art = InstanzArt::Leuchtend;
            t.verlauf = 2;
            linearAus(zufall() < 0.5f ? 0xFFB84C : 0xFF6A20, t.farbe);
        }
        if (zufall() < 0.45f) {
            Schwaden& w = neuesFeuer(zeit);
            w.dauer = bereich(0.35f, 0.60f);
            w.ort = e.ort;
            w.tempo = {bereich(-0.4f, 0.4f), bereich(0.5f, 1.1f), bereich(-0.4f, 0.4f)};
            w.bremse = 2.5f;
            w.auftrieb = 0.4f;
            w.r0 = 0.08f;
            w.r1 = 0.28f;
            w.wachsen = 1.6f;
            linearAus(0x36322E, w.farbe0);
            linearAus(0x64605C, w.farbe1);
            w.deckung = 0.45f;
            w.rauschen = 0.8f;
            w.einblenden = 0.08f;
            w.ausblenden = 0.65f;
            w.dreh = bereich(0.0f, 6.28f);
        }
        break;
    }
    case EreignisArt::GegnerSchrittSchwer: { // Juggernaut: schwerer Metall-Stampf + Bodenbeben + Staub
        EffektKlang schritt;
        schritt.klang = Klang::JuggernautSchritt;
        schritt.ort = e.ort;
        schritt.lautstaerke = 0.96f;
        schritt.tonhoehe = 0.93f + 0.14f * klangZufall01();
        schritt.verzoegerung = 0.0f;
        klaenge_.push_back(schritt);
        // Spürbares Kamera-Beben, je näher der Koloss heranstampft (bis 18 m).
        const SpielerZustand& sp = welt.zustand().spiel.spieler;
        if (!sp.tot) {
            const float d = laenge(e.ort - sp.ort);
            if (d < 18.0f) {
                const float nah = 1.0f - d / 18.0f;
                Stoss st;
                st.start = zeit;
                st.staerke = 0.28f * std::pow(nah, 1.6f);
                for (float& p : st.phase) p = bereich(0.0f, 6.2832f);
                stoesse_.push_back(st);
            }
        }
        // Staubwölkchen unter den schweren Panzerstiefeln.
        for (int k = 0; k < 2; ++k) {
            Schwaden& d = neuesFeuer(zeit);
            d.dauer = bereich(0.45f, 0.75f);
            d.ort = e.ort + Vec3{bereich(-0.18f, 0.18f), 0.08f, bereich(-0.18f, 0.18f)};
            d.tempo = {bereich(-0.9f, 0.9f), bereich(0.25f, 0.55f), bereich(-0.9f, 0.9f)};
            d.bremse = 3.5f;
            d.auftrieb = 0.15f;
            d.r0 = 0.10f;
            d.r1 = 0.30f;
            d.wachsen = 1.6f;
            linearAus(0x6E6A63, d.farbe0);
            linearAus(0x8E8980, d.farbe1);
            d.deckung = 0.35f;
            d.rauschen = 0.8f;
            d.einblenden = 0.10f;
            d.ausblenden = 0.65f;
            d.dreh = bereich(0.0f, 6.28f);
        }
        break;
    }
    case EreignisArt::GegnerSniper: // Sniper
    case EreignisArt::GegnerSchuss: {
        // M5b, Schritt 7: kurzer Lichtblitz bei Gegnerschüssen.
        BlitzLicht bl;
        bl.start = zeit;
        bl.dauer = 0.075f;
        bl.ort = e.ort + Vec3{0.0f, 1.35f, 0.0f};
        bl.farbe[0] = 1.0f;
        bl.farbe[1] = 0.66f;
        bl.farbe[2] = 0.24f;
        bl.staerke = 2.0f;
        bl.radius = 7.5f;
        lichter_.push_back(bl);
        break;
    }
    default: break;
    }
}

void Effekte::zaehleXp(const Welt& welt, double ende) {
    // M5a, Schritt 6: XP-Kette für die Liste unter dem Fadenkreuz. Neue Einträge haben nach diesem Takt das Alter
    // eines Takts (der Spielkern lässt sie am Ende des Takts altern).
    for (const XpMeldung& xp : welt.zustand().spiel.anzeige.xp) {
        if (xp.alter > 1.5f * static_cast<float>(TAKT_DAUER)) continue;
        if (ende - xpKetteZuletzt_ > static_cast<double>(XP_KETTE)) xpKette_ = 0;
        xpKette_ += xp.punkte;
        xpKetteZuletzt_ = ende;
    }
}

void Effekte::magazinFaellt(const Welt& welt, const Einstellungen& einstellungen, float seitenverhaeltnis, double ende) {
    // Leeres Magazin (M5a): Es fällt in dem Takt heraus, in dem das Nachladen die Schwelle überschreitet.
    // Nicht bei der Schrotflinte (Patronen), nicht bei der Unterlauf-Waffe und nicht, wenn das Nachladen vorher
    // abgebrochen wurde (dann wird die Schwelle nie erreicht).
    {
        const SpielZustand& z = welt.zustand().spiel;
        const WaffenZustand& w = z.waffe;
        const WaffenWerte* waffe = welt.waffe();
        const bool magazinWaffe = waffe && hatSpielregeln(welt.szene()) && w.laedtNach && !w.unterlaufAktiv &&
                                  !waffe->einzelnNachladen && waffe->klasse != WaffenKlasse::Granatwerfer &&
                                  waffe->klasse != WaffenKlasse::Revolver && waffe->klasse != WaffenKlasse::Armbrust &&
                                  waffe->klasse != WaffenKlasse::Rpg && waffe->klasse != WaffenKlasse::Flammenwerfer;
        if (magazinWaffe) {
            const float schwelle = istPistole(waffe->klasse) ? MAGAZIN_FAELLT_PISTOLE : MAGAZIN_FAELLT_LANGWAFFE;
            if (letzteNachladeKlasse_ == w.klasse && letzterNachladeAnteil_ >= 0.0f && letzterNachladeAnteil_ < schwelle &&
                w.nachladeAnteil >= schwelle) {
                magazin(welt, w.klasse, einstellungen, seitenverhaeltnis, ende);
            }
            letzterNachladeAnteil_ = w.nachladeAnteil;
            letzteNachladeKlasse_ = w.klasse;
        } else {
            letzterNachladeAnteil_ = -1.0f;
            letzteNachladeKlasse_ = -1;
        }
    }
}

void Effekte::aufprallKlaenge(double beginn, double ende) {
    for (const Magazin& m : magazine_) {
        if (!m.landet) continue;
        const double wann = m.start + static_cast<double>(m.tLande);
        if (wann <= beginn || wann > ende) continue;
        EffektKlang klang;
        klang.klang = Klang::MetallKlang;
        klang.ort = m.p1;
        klang.lautstaerke = 0.38f;
        klang.tonhoehe = m.typ == 2 ? 1.25f : 0.85f;
        klang.verzoegerung = static_cast<float>(wann - beginn);
        klaenge_.push_back(klang);
    }

    // Hülsen klimpern beim ersten und zweiten Aufprall (M5c: eigene Klänge für Messing & Schrot).
    for (const Huelse& h : huelsen_) {
        if (!h.landet) continue;
        for (int k = 1; k <= 2; ++k) {
            const double wann = h.start + static_cast<double>(h.t[k]);
            if (wann <= beginn || wann > ende) continue;
            EffektKlang klang;
            klang.klang = h.typ == 2 ? Klang::HuelseSchrot : Klang::HuelseMessing;
            klang.ort = h.p[k];
            klang.lautstaerke = (k == 1 ? 0.58f : 0.28f);
            const float basis = h.typ == 2 ? 1.0f : (h.typ == 1 ? 1.12f : (h.typ == 3 ? 0.86f : 1.0f));
            klang.tonhoehe = basis * (0.94f + 0.12f * klangZufall01()) * (k == 1 ? 1.0f : 1.07f);
            klang.verzoegerung = static_cast<float>(wann - beginn);
            klaenge_.push_back(klang);
        }
    }
}

void Effekte::zischenUndFallen(const Welt& welt) {
    // M5c: Zischen von Gegner-Kugeln, die knapp am Kopf vorbeifliegen (links/rechts in 3D).
    if (hatSpielregeln(welt.szene())) {
        const SpielZustand& sp = welt.zustand().spiel;
        const Vec3 auge = sp.spieler.ort + Vec3{0.0f, sp.spieler.augenhoehe, 0.0f};
        for (const Leuchtspur& l : sp.spuren) {
            if (l.vomSpieler || l.alter > static_cast<float>(TAKT_DAUER) * 1.15f) continue;
            const Vec3 bahn = l.nach - l.von;
            const float len2 = skalar(bahn, bahn);
            if (len2 < 1.0f) continue;
            const float t = skalar(auge - l.von, bahn) / len2;
            if (t <= 0.04f || t >= 0.98f) continue;
            const Vec3 nah = l.von + bahn * t;
            const float abst = laenge(nah - auge);
            if (abst > 0.22f && abst < 2.85f) {
                EffektKlang klang;
                klang.klang = Klang::KugelZisch;
                klang.ort = nah;
                klang.lautstaerke = std::clamp(1.12f - abst / 2.9f, 0.35f, 1.0f);
                klang.tonhoehe = 0.92f + 0.16f * klangZufall01();
                klang.verzoegerung = 0.0f;
                klaenge_.push_back(klang);
            }
        }

        // M5c: Fallende Körper und Waffen (beim ersten Bodenkontakt).
        const auto& soldaten = sp.soldaten;
        if (leicheAufprall_.size() != soldaten.size()) leicheAufprall_.assign(soldaten.size(), 0);
        const std::vector<Block>& bloecke = welt.bloecke();
        for (std::size_t i = 0; i < soldaten.size(); ++i) {
            const SoldatZustand& s = soldaten[i];
            if (!s.leiche || s.leichenAlter < 0.04f) {
                leicheAufprall_[i] = 0;
                continue;
            }
            if (s.leichenAlter > 2.4f || leicheAufprall_[i] == 3) continue;
            if ((leicheAufprall_[i] & 1) == 0 && s.leichenAlter >= 0.14f) {
                const Mat4& brust = s.teile[static_cast<std::size_t>(TeilArt::Brust)];
                const Vec3 ort{brust.m[12], brust.m[13], brust.m[14]};
                float boden = 0.0f;
                if (bodenUnter(bloecke, ort + Vec3{0.0f, 0.4f, 0.0f}, &boden) && ort.y <= boden + 0.44f) {
                    leicheAufprall_[i] |= 1;
                    EffektKlang klang;
                    klang.klang = Klang::KoerperFall;
                    klang.ort = ort;
                    klang.lautstaerke = 0.85f;
                    klang.tonhoehe = 0.92f + 0.16f * klangZufall01();
                    klaenge_.push_back(klang);
                }
            }
            if ((leicheAufprall_[i] & 2) == 0 && s.leichenAlter >= 0.10f) {
                const Mat4& waffe = s.teile[static_cast<std::size_t>(TeilArt::Waffe)];
                const Vec3 ort{waffe.m[12], waffe.m[13], waffe.m[14]};
                float boden = 0.0f;
                if (bodenUnter(bloecke, ort + Vec3{0.0f, 0.4f, 0.0f}, &boden) && ort.y <= boden + 0.28f) {
                    leicheAufprall_[i] |= 2;
                    EffektKlang klang;
                    klang.klang = Klang::WaffeFall;
                    klang.ort = ort;
                    klang.lautstaerke = 0.75f;
                    klang.tonhoehe = 0.92f + 0.16f * klangZufall01();
                    klaenge_.push_back(klang);
                }
            }
        }
    }
}

void Effekte::aufraeumen(const Einstellungen& einstellungen, double beginn, double ende) {
    // Aufräumen: Abgelaufenes weg, und nie mehr als die Grenzen.
    std::erase_if(teilchen_, [&](const Teilchen& t) { return t.start + static_cast<double>(t.dauer) < ende; });
    std::erase_if(huelsen_, [&](const Huelse& h) {
        const double weg = h.landet ? static_cast<double>(h.t[3] + HUELSE_LIEGT + HUELSE_AUSBLENDEN) : 3.0;
        return h.start + weg < ende;
    });
    std::erase_if(loecher_, [&](const Loch& l) { return l.weg >= 0.0 && l.weg + LOCH_VERBLASSEN < ende; });
    // Effekt-Menge aus den Grafik-Einstellungen (M5b, Entscheidung 10: 0 = Niedrig 35 %, 1 = Mittel 65 %, 2 = Voll 100 %).
    const float mengenFaktor = einstellungen.effektMenge <= 0 ? 0.35f : (einstellungen.effektMenge == 1 ? 0.65f : 1.0f);
    const int maxLoecher = std::max(16, static_cast<int>(std::lround(EFFEKT_MAX_LOECHER * mengenFaktor)));
    const int maxTeilchen = std::max(100, static_cast<int>(std::lround(EFFEKT_MAX_TEILCHEN * mengenFaktor)));
    const int maxFeuer = std::max(100, static_cast<int>(std::lround(EFFEKT_MAX_FEUER * mengenFaktor)));
    const int maxRauch = std::max(60, static_cast<int>(std::lround(EFFEKT_MAX_RAUCH * mengenFaktor)));

    int sichtbar = 0;
    for (const Loch& l : loecher_) sichtbar += l.weg < 0.0 ? 1 : 0;
    for (Loch& l : loecher_) {
        if (sichtbar <= maxLoecher) break;
        if (l.weg < 0.0) {
            l.weg = beginn; // die ältesten verblassen
            --sichtbar;
        }
    }
    auto begrenze = [](auto& liste, std::size_t grenze) {
        if (liste.size() > grenze) liste.erase(liste.begin(), liste.begin() + static_cast<std::ptrdiff_t>(liste.size() - grenze));
    };
    begrenze(loecher_, static_cast<std::size_t>(maxLoecher + 64));
    begrenze(teilchen_, static_cast<std::size_t>(maxTeilchen));
    begrenze(huelsen_, static_cast<std::size_t>(EFFEKT_MAX_HUELSEN));
    std::erase_if(magazine_, [&](const Magazin& m) {
        return m.start + static_cast<double>((m.landet ? m.tLiegt : 3.0f) + MAGAZIN_LIEGT + 0.5f) < ende;
    });
    begrenze(magazine_, static_cast<std::size_t>(EFFEKT_MAX_MAGAZINE));
    // M5a, Schritt 5 (Teilchen, deren Start noch kommt, z. B. Rauchspuren, bleiben).
    auto abgelaufen = [&](const Schwaden& w) { return w.start + static_cast<double>(w.dauer) < ende; };
    std::erase_if(feuer_, abgelaufen);
    std::erase_if(rauch_, abgelaufen);
    std::erase_if(flecken_, abgelaufen);
    std::erase_if(blutflecken_, [&](const Blutfleck& f) { return f.start + static_cast<double>(BLUT_LIEGT) < ende; });
    begrenze(blutflecken_,
             static_cast<std::size_t>(std::max(40, static_cast<int>(std::lround(EFFEKT_MAX_BLUTFLECKEN * mengenFaktor)))));
    std::erase_if(stoesse_, [&](const Stoss& st) { return st.start + 1.5 < ende; });
    std::erase_if(rucke_, [&](const Ruck& r) { return r.start + static_cast<double>(r.dauer) < ende; });
    if (rucke_.size() > 16) rucke_.erase(rucke_.begin(), rucke_.begin() + static_cast<std::ptrdiff_t>(rucke_.size() - 16));
    std::erase_if(lichter_, [&](const BlitzLicht& bl) { return bl.start + static_cast<double>(bl.dauer) < ende; });
    begrenze(lichter_, 32);
    std::erase_if(sniperSpuren_, [&](const SniperSpur& sp) { return sp.start + static_cast<double>(sp.dauer) < ende; });
    begrenze(sniperSpuren_, 12);
    begrenze(feuer_, static_cast<std::size_t>(maxFeuer));
    begrenze(rauch_, static_cast<std::size_t>(maxRauch));
}

} // namespace milly
