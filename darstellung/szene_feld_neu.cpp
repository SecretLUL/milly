// Gruppe „feld“ (Welle 2, 29.11.2026): Darstellung von Sanitäter-Station, Spezial-Magazin und Notfall-Adrenalin.
//   - Welt & Lichter: Sanitäter-Koffer mit grünem, pulsierendem Heil-Ring (z.feldKs.feld.stationen), aufsteigende
//     Heil-Funken, grünes Punktlicht; helle orange Spezial-Leuchtspur aus den Ereignissen SpezialMagazinSchuss
//     (eigene und Mitspieler; auch für Waffen ohne Leuchtspur-Munition).
//   - HUD: Heil-Ring-Hinweis + grüner Bildrand, Stations-Marken in der Welt, eingefärbter Munitionszähler
//     „PANZERBRECHEND“, Hinweis „nicht mit dieser Waffe“, Adrenalin „BEREIT“/„GESTÖRT (EMP)“ und Herzschlag-Puls am
//     Bildrand nach dem Selbst-Aufstehen.
//   - Ton: Klang::SanitaeterAufstellen … Klang::AdrenalinAufstehen (ton.h, im Code erzeugt). Ausgehen der Station,
//     leeres Magazin und „Adrenalin bereit“ nutzen dieselben Klänge mit anderer Tonhöhe/Lautstärke.
// Diese Datei gehört der Gruppe „feld“. Das Feld-Kreis-HUD (Symbol, Ladung, Abklingzeit) zeichnet hud_ausruestung.cpp.
#include "darstellung/farbe.h"
#include "darstellung/hud_extras.h"
#include "darstellung/szene_extras.h"
#include "darstellung/symbole.h"
#include "darstellung/text.h"
#include "darstellung/ton_extras.h"

#include "kern/mathe.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr unsigned int GRUEN_RING = 0x3CF07A;
constexpr unsigned int GRUEN_HELL = 0xB8FFD0;
constexpr unsigned int SPEZIAL_ORANGE = 0xFF8A2E;
constexpr unsigned int SPEZIAL_KERN = 0xFFF0C8;

void linie(std::vector<Instanz>& ziel, Vec3 von, Vec3 bis, float dicke, unsigned int farbe) {
    const Vec3 d = bis - von;
    const float l = laenge(d);
    if (l < 1.0e-4f) return;
    const Vec3 dir = d * (1.0f / l);
    const float gier = std::atan2(dir.x, dir.z);
    const float neig = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    const Mat4 lage = verschiebung((von + bis) * 0.5f) * drehungY(gier) * drehungX(neig) * skalierung({dicke, dicke, l});
    ziel.push_back(macheInstanz(lage, farbe, InstanzArt::Leuchtend, Form::Quader));
}

void leuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente, unsigned int farbe,
                float drehOffset, float luecke = 0.86f) {
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float segLaenge = 2.0f * radius * std::sin(0.5f * schritt) * luecke;
    for (int i = 0; i < segmente; ++i) {
        const float w = drehOffset + static_cast<float>(i) * schritt;
        const Vec3 p = mitte + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        const Mat4 m = verschiebung(p) * drehungY(-w) * skalierung({dicke, dicke * 0.5f, segLaenge});
        ziel.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, Form::Quader));
    }
}

// Helle Spezial-Leuchtspuren (nur Darstellung): aus den Ereignissen des letzten Takts gesammelt, kurz sichtbar.
struct SpezialSpur {
    Vec3 von, richtung;
    float laenge = 0.0f;
    double start = 0.0;
};
std::vector<SpezialSpur>& spezialSpuren() {
    static std::vector<SpezialSpur> spuren;
    return spuren;
}
std::uint64_t& spezialSpurTakt() {
    static std::uint64_t takt = ~0ull;
    return takt;
}
constexpr double SPEZIAL_SPUR_DAUER = 0.11;

float strahlLaenge(const Welt& welt, Vec3 start, Vec3 richtung, float weiteste) {
    float beste = weiteste;
    for (const Block& block : welt.bloecke()) {
        if (block.art == BlockArt::Gelaender || block.art == BlockArt::Markierung) continue;
        const Vec3 diff = block.mitte - start;
        const float r = 0.5f * laenge(block.groesse) + beste;
        if (skalar(diff, diff) > r * r) continue;
        const float d = strahlTrifftQuader(start, richtung, block.lage());
        if (d >= 0.0f && d < beste) beste = d;
    }
    return beste;
}

void zeichneSanitaeterKoffer(Szenenbild& bild, std::vector<Instanz>& ohneSchatten, const SanitaeterStation& st, float t,
                             float sichtbar) {
    const Mat4 basis = verschiebung(st.ort) * drehungY(st.gier);
    // Robuster, dunkel-oliver Sanitäts-Hartschalenkoffer mit weißem Deckelfeld und Kreuz.
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.15f, 0.0f}) * skalierung({0.56f, 0.28f, 0.38f}),
                                     0x34402F, InstanzArt::WaffenPolymer, Form::Fase));
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.305f, 0.0f}) * skalierung({0.58f, 0.05f, 0.40f}),
                                     0x2A3326, InstanzArt::WaffenStahl, Form::Fase));
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.333f, 0.0f}) * skalierung({0.30f, 0.008f, 0.26f}),
                                     0xE8ECE6, InstanzArt::Normal, Form::Quader));
    // Rotes Kreuz auf dem weißen Feld
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.339f, 0.0f}) * skalierung({0.20f, 0.006f, 0.06f}),
                                     0xC8281E, InstanzArt::Normal, Form::Quader));
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.339f, 0.0f}) * skalierung({0.06f, 0.006f, 0.20f}),
                                     0xC8281E, InstanzArt::Normal, Form::Quader));
    // Tragegriff & Schnallen
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.37f, -0.12f}) * drehungZ(0.5f * PI) *
                                         skalierung({0.028f, 0.20f, 0.028f}),
                                     0x1C1F22, InstanzArt::WaffenPolymer, Form::Zylinder));
    for (float sx : {-0.11f, 0.11f}) {
        bild.welt.push_back(macheInstanz(basis * verschiebung({sx, 0.345f, -0.12f}) * skalierung({0.02f, 0.05f, 0.02f}),
                                         0x1C1F22, InstanzArt::WaffenPolymer, Form::Quader));
        bild.welt.push_back(macheInstanz(basis * verschiebung({sx * 1.9f, 0.24f, 0.195f}) * skalierung({0.05f, 0.07f, 0.02f}),
                                         0x6C747E, InstanzArt::WaffenBlank, Form::Fase));
    }
    // Leuchtendes grünes Kreuz vorn + pulsierende Signal-Kuppel (ohne Schatten)
    const float puls = (0.65f + 0.35f * std::sin(t * 5.2f)) * sichtbar;
    const unsigned int gruen = skaliereRgbGerundet(GRUEN_RING, 0.55f + 0.45f * puls);
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, 0.16f, 0.193f}) * skalierung({0.14f, 0.04f, 0.006f}),
                                        gruen, InstanzArt::Leuchtend, Form::Quader));
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, 0.16f, 0.193f}) * skalierung({0.04f, 0.14f, 0.006f}),
                                        gruen, InstanzArt::Leuchtend, Form::Quader));
    bild.welt.push_back(macheInstanz(basis * verschiebung({0.20f, 0.36f, 0.12f}) * skalierung({0.05f, 0.04f, 0.05f}),
                                     0x23262A, InstanzArt::WaffenStahl, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.20f, 0.395f, 0.12f}) * skalierung({0.04f, 0.04f, 0.04f}),
                                        skaliereRgbGerundet(GRUEN_HELL, 0.45f + 0.55f * puls), InstanzArt::Leuchtend,
                                        Form::Kegelstumpf));
}

} // namespace

void ergaenzeSzeneFeldNeu(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                          Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const float t = static_cast<float>(spielzeit);
    const float radius = welt.werte() ? std::max(welt.werte()->sanitaeter.radius, 0.5f) : 4.5f;

    // --- 1. Sanitäter-Stationen: Koffer, grüner pulsierender Heil-Ring am Boden, Puls-Welle, Heil-Funken ---
    for (std::size_t idx = 0; idx < z.feldKs.feld.stationen.size(); ++idx) {
        const SanitaeterStation& st = z.feldKs.feld.stationen[idx];
        const float fi = static_cast<float>(idx);
        const float rest = st.dauer - st.alter;
        const float aufbau = std::clamp(st.alter / 0.35f, 0.0f, 1.0f);
        // In den letzten 3 s blinkt der Ring (gleich aus).
        const bool warnung = rest < 3.0f;
        const float blink = warnung ? (std::fmod(t * 4.0f, 1.0f) < 0.55f ? 1.0f : 0.35f) : 1.0f;
        const float sichtbar = std::clamp(rest / 0.4f, 0.0f, 1.0f) * aufbau;
        if (sichtbar <= 0.01f) continue;
        zeichneSanitaeterKoffer(bild, ohneSchatten, st, t + fi, sichtbar);

        const float puls = 0.72f + 0.28f * std::sin(t * 3.2f + fi);
        const float r = radius * (0.25f + 0.75f * aufbau * aufbau * (3.0f - 2.0f * aufbau));
        const Vec3 boden = st.ort + Vec3{0.0f, 0.035f, 0.0f};
        // Äußerer Ring (kräftig) + feiner innerer Ring + langsam drehender gestrichelter Mittelring
        leuchtRing(ohneSchatten, boden, r, 0.085f, 64, skaliereRgbGerundet(GRUEN_RING, (0.55f + 0.45f * puls) * blink * sichtbar),
                   t * 0.15f, 0.92f);
        leuchtRing(ohneSchatten, boden + Vec3{0.0f, 0.004f, 0.0f}, r - 0.16f, 0.03f, 48,
                   skaliereRgbGerundet(GRUEN_HELL, 0.35f * puls * blink * sichtbar), -t * 0.2f, 0.80f);
        leuchtRing(ohneSchatten, boden, r * 0.55f, 0.04f, 20, skaliereRgbGerundet(GRUEN_RING, 0.45f * blink * sichtbar), t * 0.6f,
                   0.45f);
        // Puls-Welle: läuft alle 1,2 s von der Mitte nach außen und verblasst
        const float wellenT = std::fmod(t + fi * 0.37f, 1.2f) / 1.2f;
        const float wellenR = 0.45f + (r - 0.45f) * wellenT;
        leuchtRing(ohneSchatten, boden + Vec3{0.0f, 0.006f, 0.0f}, wellenR, 0.05f, 40,
                   skaliereRgbGerundet(GRUEN_HELL, (1.0f - wellenT) * 0.85f * sichtbar), 0.0f, 0.75f);
        // Ganz leicht grün getönte, flache Bodenscheibe als ruhiger Untergrund des Rings
        bild.welt.push_back(macheInstanz(verschiebung(st.ort + Vec3{0.0f, 0.012f, 0.0f}) *
                                             skalierung({2.0f * r, 0.01f, 2.0f * r}),
                                         0x3E4C42, InstanzArt::Normal, Form::Zylinder));
        // Aufsteigende weiche Heil-Funken im Ring
        float farbe[3];
        linearAus(GRUEN_HELL, farbe);
        for (int k = 0; k < 9; ++k) {
            const float fk = static_cast<float>(k);
            const float phase = std::fmod(t * 0.45f + hash01(fk, fi + 1.0f), 1.0f);
            const float ang = fk * 2.399f + fi;
            const float dist = r * (0.15f + 0.8f * hash01(fk + 7.0f, fi));
            const Vec3 pos = st.ort + Vec3{std::cos(ang) * dist, 0.15f + 1.9f * phase, std::sin(ang) * dist};
            const float groesse = 0.07f + 0.05f * (1.0f - phase);
            bild.weich.push_back(macheWeich(verschiebung(pos) * skalierung({groesse, groesse, groesse}), farbe,
                                            1.6f * (1.0f - phase) * sichtbar, 1.0f, 0.6f, 0.2f, fk));
        }
    }

    // --- 2. Helle Spezial-Leuchtspuren (Ereignisse SpezialMagazinSchuss des letzten Takts) ---
    std::vector<SpezialSpur>& spuren = spezialSpuren();
    const std::uint64_t takt = welt.zustand().takt;
    if (takt != spezialSpurTakt()) {
        spezialSpurTakt() = takt;
        for (const Ereignis& e : welt.ereignisse()) {
            if (e.art != EreignisArt::SpezialMagazinSchuss) continue;
            const float l = laenge(e.richtung);
            if (l < 0.5f) continue;
            const Vec3 dir = e.richtung * (1.0f / l);
            const float weite = strahlLaenge(welt, e.ort, dir, 160.0f);
            Vec3 von = e.ort;
            if (laenge(e.ort - kamera.auge) < 0.6f) {
                // Eigener Schuss: wie die normale Leuchtspur ab der Mündung (aus der Hüfte rechts unten), sonst sähe man
                // die Spur genau von hinten und nur als Punkt im Fadenkreuz.
                const Mat4 kam = kameraLage(kamera);
                const Vec3 rechts{kam.m[0], kam.m[1], kam.m[2]};
                const Vec3 oben{kam.m[4], kam.m[5], kam.m[6]};
                const float huefte = 1.0f - std::clamp(z.spieler.zielAnteil, 0.0f, 1.0f);
                von = e.ort + dir * 0.9f + rechts * (0.11f * huefte) + oben * (-0.05f - 0.07f * huefte);
            }
            const Vec3 ziel = e.ort + dir * weite;
            const Vec3 d = ziel - von;
            const float dl = laenge(d);
            if (dl < 0.5f) continue;
            spuren.push_back({von, d * (1.0f / dl), dl, spielzeit});
        }
        if (spuren.size() > 64) spuren.erase(spuren.begin(), spuren.begin() + static_cast<std::ptrdiff_t>(spuren.size() - 64));
    }
    std::erase_if(spuren, [spielzeit](const SpezialSpur& s) {
        return spielzeit - s.start > SPEZIAL_SPUR_DAUER || spielzeit < s.start - 1.0;
    });
    for (const SpezialSpur& s : spuren) {
        const float alter = static_cast<float>(std::max(spielzeit - s.start, 0.0));
        const float anfang = std::clamp(2.2f + alter * 480.0f, 0.0f, s.laenge);
        const float ende = std::clamp(anfang + 26.0f, 0.0f, s.laenge);
        if (ende - anfang < 0.3f) continue;
        const Vec3 a = s.von + s.richtung * anfang;
        const Vec3 b = s.von + s.richtung * ende;
        linie(ohneSchatten, a, b, 0.032f, SPEZIAL_ORANGE);
        linie(ohneSchatten, a + s.richtung * 0.5f, b, 0.013f, SPEZIAL_KERN);
    }
}

void ergaenzeFeldNeuLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);
    int lichter = 0;
    for (const SanitaeterStation& st : z.feldKs.feld.stationen) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER || lichter >= 2) break;
        const float rest = std::clamp((st.dauer - st.alter) / 0.5f, 0.0f, 1.0f);
        const float puls = 0.8f + 0.2f * std::sin(t * 3.2f);
        PunktLicht l;
        l.ort = st.ort + Vec3{0.0f, 0.9f, 0.0f};
        l.farbe[0] = 0.25f * rest * puls;
        l.farbe[1] = 1.55f * rest * puls;
        l.farbe[2] = 0.55f * rest * puls;
        l.radius = 7.5f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        ++lichter;
    }
}

// =====================================================================================================================
// HUD
// =====================================================================================================================
namespace {

void randLeuchten(int breite, int hoehe, float saum, Color farbe) {
    const Color leer{farbe.r, farbe.g, farbe.b, 0};
    const int s = static_cast<int>(saum);
    DrawRectangleGradientV(0, 0, breite, s, farbe, leer);
    DrawRectangleGradientV(0, hoehe - s, breite, s, leer, farbe);
    DrawRectangleGradientH(0, 0, s, hoehe, farbe, leer);
    DrawRectangleGradientH(breite - s, 0, s, hoehe, leer, farbe);
}

// Rechtsbündige Pille über dem Feld-Kreis (stapelt sich über allem, was unten rechts schon steht).
void pilleUntenRechts(const HudKontext& ctx, const char* symbol, const std::string& txt, Color akzent, Color textFarbe) {
    Anzeige& anz = ctx.anzeige;
    Symbole& sym = symbole();
    const float m = ctx.m;
    const float tg = std::round(0.78f * ctx.klein);
    const float sh = std::round(18.0f * m);
    const float h = std::round(tg + 12.0f * m);
    const float w = 12.0f * m + sym.breite(symbol, sh) + 7.0f * m + anz.textBreite(txt, tg) + 12.0f * m;
    const float x = static_cast<float>(ctx.breite) - 36.0f * m - w;
    const float y = anz.untenRechtsBis() - h - 2.0f * m;
    anz.zeichneRundRechteckAA(Rectangle{x, y, w, h}, 0.3f, 1.4f * m, Color{10, 14, 20, 200}, mitDeckkraft(akzent, 0.9f));
    sym.zeichneMitSchatten(symbol, x + 12.0f * m, y + 0.5f * (h - sh), sh, akzent);
    anz.text(txt, x + 19.0f * m + sym.breite(symbol, sh), y + 0.5f * (h - tg), tg, textFarbe);
    anz.belegeUntenRechtsBis(y - 8.0f * m);
}

} // namespace

void zeichneHudFeldNeu(const HudKontext& ctx) {
    const SpielZustand& z = ctx.z;
    const SpielerZustand& s = z.spieler;
    const FeldNeuSpieler& f = s.feldNeu;
    Anzeige& anz = ctx.anzeige;
    Symbole& sym = symbole();
    const float m = ctx.m;
    const float klein = ctx.klein;
    const float zeit = static_cast<float>(ctx.spielzeit);
    const Werte* werte = ctx.zusatz.werte;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float my = 0.5f * static_cast<float>(ctx.hoehe);
    const Color WEISS{244, 246, 250, 255};
    const Color GRUEN{72, 230, 120, 255};
    const Color SM_ORANGE{255, 138, 46, 255};
    const Color ADR_PINK{255, 86, 150, 255};
    const Color EMP_CYAN{74, 224, 255, 255};
    const bool lebt = !s.tot && !s.ausgeblutet;
    const auto feldArt = static_cast<FeldAusruestungArt>(std::clamp<int>(s.feldArt, 0, FELD_ANZAHL - 1));

    // --- 1. Notfall-Adrenalin ausgelöst: Herzschlag-Puls am Bildrand + Einblendung ---
    if (lebt && (f.adrenalinSchutzRest > 0.01f || f.aufstehAnteil > 0.005f)) {
        const float schutzDauer = werte ? std::max(werte->adrenalin.unverwundbar, 0.1f) : 1.5f;
        const float anteil = std::clamp(std::max(f.adrenalinSchutzRest / schutzDauer, f.aufstehAnteil), 0.0f, 1.0f);
        // Doppelter Herzschlag (lub-dub) alle 0,75 s
        const float phase = std::fmod(zeit, 0.75f) / 0.75f;
        const float schlag = std::exp(-phase * 18.0f) + 0.7f * std::exp(-std::max(phase - 0.22f, 0.0f) * 18.0f) *
                                                            (phase > 0.22f ? 1.0f : 0.0f);
        const float staerke = std::clamp(0.30f + 0.70f * schlag, 0.0f, 1.0f) * (0.45f + 0.55f * anteil);
        randLeuchten(ctx.breite, ctx.hoehe, (70.0f + 50.0f * schlag) * m, mitDeckkraft(Color{255, 40, 90, 255}, 0.55f * staerke));
        const std::string titel = T("ausruestung.feldneu_adrenalin_titel", "NOTFALL-ADRENALIN");
        const float tg = std::round(1.35f * ctx.mittel);
        const float tw = anz.textBreite(titel, tg);
        const float ty = my - 150.0f * m;
        anz.text(titel, mx - 0.5f * tw + 2.0f * m, ty + 2.0f * m, tg, Color{0, 0, 0, 160});
        anz.text(titel, mx - 0.5f * tw, ty, tg, mitDeckkraft(ADR_PINK, 0.75f + 0.25f * schlag));
        if (f.adrenalinSchutzRest > 0.01f) {
            const std::string unter =
                Tf("ausruestung.feldneu_adrenalin_schutz", "Unverwundbar {0} s", {formatSekunden(f.adrenalinSchutzRest)});
            const float ug = std::round(1.0f * klein);
            const float uw = anz.textBreite(unter, ug);
            anz.text(unter, mx - 0.5f * uw, ty + tg + 6.0f * m, ug, WEISS);
        }
    }

    // --- 2. Im Heil-Ring: grüner Bildrand + Hinweis unten links ---
    if (lebt && f.imHeilRing) {
        const float puls = 0.75f + 0.25f * std::sin(zeit * 3.2f);
        randLeuchten(ctx.breite, ctx.hoehe, 34.0f * m, mitDeckkraft(GRUEN, 0.20f * puls));
        const int heilung = werte ? static_cast<int>(std::lround(werte->sanitaeter.heilungProSek)) : 14;
        const std::string txt = s.amBodenLiegt
                                    ? T("ausruestung.feldneu_ring_aufheben", "HEIL-RING · Aufheben schneller")
                                    : Tf("ausruestung.feldneu_ring_heilt", "HEIL-RING · +{0} HP/s", {std::to_string(heilung)});
        const float ih = std::round(22.0f * m);
        const float tg = std::round(0.88f * klein);
        const float boxW = sym.breite("feld_sanitaeter", ih) + anz.textBreite(txt, tg) + 28.0f * m;
        const float boxH = 34.0f * m;
        const float bx = 36.0f * m;
        const float by = anz.untenLinksBis() - boxH;
        anz.zeichneRundRechteckAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.5f * m, Color{10, 20, 14, 190},
                                  mitDeckkraft(GRUEN, 0.85f));
        sym.zeichneMitSchatten("feld_sanitaeter", bx + 9.0f * m, by + 0.5f * (boxH - ih), ih, GRUEN);
        anz.text(txt, bx + 16.0f * m + sym.breite("feld_sanitaeter", ih), by + 0.5f * (boxH - tg), tg,
                 Color{214, 255, 226, 255});
        anz.belegeUntenLinksBis(by - 8.0f * m);
    }

    // --- 3. Stationen in der Welt: grünes Symbol + Restzeit (bis 45 m) ---
    if (!ctx.hardcore && ctx.breite > 0 && ctx.hoehe > 0) {
        const float seitenverh = static_cast<float>(ctx.breite) / static_cast<float>(ctx.hoehe);
        for (const SanitaeterStation& st : z.feldKs.feld.stationen) {
            const float dist = laenge(st.ort - s.ort);
            if (dist > 45.0f || dist < 1.0f) continue;
            float px = 0.0f, py = 0.0f;
            if (!projiziere(ctx.kamera, seitenverh, st.ort + Vec3{0.0f, 1.05f, 0.0f}, &px, &py)) continue;
            if (px < 0.04f || px > 0.96f || py < 0.06f || py > 0.94f) continue;
            const float deck = std::clamp(1.0f - (dist - 30.0f) / 15.0f, 0.35f, 0.95f);
            const float ih = std::round(20.0f * m);
            const float sx = px * static_cast<float>(ctx.breite), sy = py * static_cast<float>(ctx.hoehe);
            sym.zeichneMitte("feld_sanitaeter", sx, sy, ih, mitDeckkraft(GRUEN, deck));
            const std::string rest = std::to_string(std::max(1, static_cast<int>(std::ceil(st.dauer - st.alter)))) + "s";
            const float rg = std::round(0.66f * klein);
            anz.text(rest, sx - 0.5f * anz.textBreite(rest, rg), sy + 0.5f * ih + 2.0f * m, rg,
                     mitDeckkraft(WEISS, deck));
        }
    }

    // --- 4. Spezial-Magazin: Munitionszähler orange + „PANZERBRECHEND“ (wie anzeige.cpp: rand = 36 * m) ---
    const WaffenZustand& w = z.waffe;
    const bool unterlauf = !s.messerAusgeruestet && w.unterlaufAktiv && w.unterlaufArt != 0;
    // Koop-Client: Die Munition ist lokal vorhergesagt, die Spezialpatronen kommen mit dem Server-Snapshot (etwas später).
    // Angezeigt wird darum höchstens so viel, wie im Magazin steckt.
    const int spezialAnzeige = std::min(f.spezialMagazinSchuss, z.waffe.munition);
    if (lebt && spezialAnzeige > 0 && !ctx.hardcore && !s.messerAusgeruestet && !unterlauf && s.empRest <= 0.01f) {
        const float rand = 36.0f * m;
        const float rechts = static_cast<float>(ctx.breite) - rand;
        const float unten = static_cast<float>(ctx.hoehe) - rand;
        const int reserve = w.reserve;
        const std::string zahl = std::to_string(w.munition);
        const std::string voll = " / " + std::to_string(reserve >= 0 ? reserve : w.magazin);
        const float bVoll = anz.textBreite(voll, ctx.mittel), bZahl = anz.textBreite(zahl, ctx.gross);
        const float glanz = 0.85f + 0.15f * std::sin(zeit * 7.0f);
        // Die Zahl wird in Orange übermalt (gleiche Stelle, gleiche Größe).
        anz.text(zahl, rechts - bVoll - bZahl, unten - ctx.gross, ctx.gross, mitDeckkraft(SM_ORANGE, glanz));
        // Links daneben das Kennzeichen (bei knapper Reserve steht dort das Warnzeichen: weiter links).
        const bool reserveKnapp = reserve >= 0 && reserve <= w.magazin;
        const float warnPlatz = reserveKnapp ? std::round(0.9f * ctx.mittel) + 12.0f * m : 0.0f;
        const std::string ap = Tf("ausruestung.feldneu_spezial_hud", "PANZERBRECHEND {0}", {std::to_string(spezialAnzeige)});
        const float tg = std::round(0.70f * klein);
        const float sh = std::round(17.0f * m);
        const float pw = 10.0f * m + sym.breite("feld_spezialmagazin", sh) + 6.0f * m + anz.textBreite(ap, tg) + 10.0f * m;
        const float ph = std::round(tg + 10.0f * m);
        const float px = rechts - bVoll - bZahl - warnPlatz - 14.0f * m - pw;
        const float py = unten - 0.5f * ctx.gross - 0.5f * ph;
        anz.zeichneRundRechteckAA(Rectangle{px, py, pw, ph}, 0.3f, 1.3f * m, Color{26, 14, 8, 205},
                                  mitDeckkraft(SM_ORANGE, 0.95f));
        sym.zeichneMitSchatten("feld_spezialmagazin", px + 10.0f * m, py + 0.5f * (ph - sh), sh, SM_ORANGE);
        anz.text(ap, px + 16.0f * m + sym.breite("feld_spezialmagazin", sh), py + 0.5f * (ph - tg), tg,
                 Color{255, 226, 196, 255});
    }

    // --- 5. Hinweise am Feld-Kreis: Adrenalin bereit / gestört, Spezial-Magazin nicht mit dieser Waffe ---
    if (lebt && !s.amBodenLiegt && s.feldLadung >= 0.999f) {
        if (feldArt == FeldAusruestungArt::NotfallAdrenalin) {
            if (s.empRest > 0.01f) {
                pilleUntenRechts(ctx, "feld_adrenalin", T("ausruestung.feldneu_adrenalin_emp", "NOTFALL-ADRENALIN GESTÖRT (EMP)"),
                                 EMP_CYAN, Color{200, 246, 255, 255});
            } else {
                const float puls = 0.7f + 0.3f * std::sin(zeit * 6.5f);
                pilleUntenRechts(ctx, "feld_adrenalin", T("ausruestung.feldneu_adrenalin_bereit", "NOTFALL-ADRENALIN BEREIT · passiv"),
                                 mitDeckkraft(ADR_PINK, puls), Color{255, 222, 236, 255});
            }
        } else if (feldArt == FeldAusruestungArt::SpezialMagazin && !ctx.waffe.projektil &&
                   ctx.waffe.klasse != WaffenKlasse::Flammenwerfer && ctx.waffe.klasse != WaffenKlasse::Rpg &&
                   !s.messerAusgeruestet) {
            // passt: kein Hinweis
        } else if (feldArt == FeldAusruestungArt::SpezialMagazin) {
            pilleUntenRechts(ctx, "feld_spezialmagazin",
                             T("ausruestung.feldneu_spezial_nicht", "SPEZIAL-MAG.: nicht mit dieser Waffe"),
                             Color{170, 150, 140, 255}, Color{226, 216, 208, 255});
        }
    }
}

// =====================================================================================================================
// Ton
// =====================================================================================================================
namespace {

constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
constexpr double ZWEI_PI = 6.28318530717958647692;

} // namespace

bool erzeugeTrackKlangFeldNeu(Klang klang, TonPcm& aus) {
    aus.kanaele = 1;
    aus.daten.clear();
    switch (klang) {
    case Klang::SanitaeterAufstellen: {
        // Koffer setzt dumpf auf + Verschluss-Klack + aufsteigender, freundlicher Zwei-Ton-Gong (Heil-Feld an).
        constexpr double DAUER = 0.95;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        LcgRauschen r(0x5A417Au);
        double tief = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.naechstes();
            tief += 0.08 * (rr - tief);
            const double aufsetzen = 0.9 * std::exp(-t * 30.0) * std::sin(ZWEI_PI * 92.0 * t) + 0.5 * std::exp(-t * 60.0) * tief;
            const double klack = t > 0.07 ? 0.45 * std::exp(-(t - 0.07) * 160.0) * rr : 0.0;
            const double g1 = t > 0.16 ? 0.32 * std::exp(-(t - 0.16) * 5.5) * std::sin(ZWEI_PI * 660.0 * (t - 0.16)) : 0.0;
            const double g2 = t > 0.32 ? 0.30 * std::exp(-(t - 0.32) * 4.5) *
                                             (std::sin(ZWEI_PI * 990.0 * (t - 0.32)) + 0.3 * std::sin(ZWEI_PI * 1980.0 * (t - 0.32)))
                                       : 0.0;
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * (aufsetzen + klack + g1 + g2)) * einAus(t, DAUER, 0.002, 0.12));
        }
        normalisiere(aus.daten, 0.85f);
        return true;
    }
    case Klang::SanitaeterSummen: {
        // Leises, warmes Heil-Summen (1,3 s, weich ein- und ausgeblendet; Pulse alle 1,2 s überlappen sich).
        constexpr double DAUER = 1.3;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double trem = 0.75 + 0.25 * std::sin(ZWEI_PI * 3.0 * t);
            const double ton = 0.55 * std::sin(ZWEI_PI * 196.0 * t) + 0.30 * std::sin(ZWEI_PI * 294.0 * t) +
                               0.12 * std::sin(ZWEI_PI * 588.0 * t + 0.4 * std::sin(ZWEI_PI * 2.0 * t));
            const double huelle = std::sin(3.14159265358979 * std::clamp(t / DAUER, 0.0, 1.0));
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(ton * trem * huelle * huelle);
        }
        normalisiere(aus.daten, 0.55f);
        return true;
    }
    case Klang::SpezialMagazinLaden: {
        // Magazin-Schlag + metallisches Einrasten + kurzes, aufsteigendes elektrisches Aufladen.
        constexpr double DAUER = 0.55;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        LcgRauschen r(0xA9A9u);
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.naechstes();
            const double schlag = 0.8 * std::exp(-t * 55.0) * (0.6 * rr + 0.6 * std::sin(ZWEI_PI * 180.0 * t));
            const double rast = t > 0.09 ? 0.6 * std::exp(-(t - 0.09) * 90.0) *
                                               (std::sin(ZWEI_PI * 2400.0 * (t - 0.09)) + 0.5 * rr)
                                         : 0.0;
            const double f = 420.0 + 2200.0 * std::clamp((t - 0.14) / 0.35, 0.0, 1.0);
            phase += ZWEI_PI * f / RATE;
            const double lade = t > 0.14 ? 0.22 * std::sin(phase) * std::sin(3.14159265 * std::clamp((t - 0.14) / 0.40, 0.0, 1.0)) : 0.0;
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * (schlag + rast + lade)) * einAus(t, DAUER, 0.001, 0.06));
        }
        normalisiere(aus.daten, 0.85f);
        return true;
    }
    case Klang::SpezialMagazinSchuss: {
        // Heller, harter „Peitschen“-Zusatz über dem normalen Schuss (panzerbrechend, metallisch).
        constexpr double DAUER = 0.16;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        LcgRauschen r(0x7A11u);
        double hoch = 0.0, vor = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.naechstes();
            hoch = 0.85 * (hoch + rr - vor);
            vor = rr;
            const double knall = 0.9 * std::exp(-t * 70.0) * hoch;
            const double ring = 0.35 * std::exp(-t * 28.0) * std::sin(ZWEI_PI * (3100.0 - 6000.0 * t) * t);
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.3 * (knall + ring)) * einAus(t, DAUER, 0.0005, 0.03));
        }
        normalisiere(aus.daten, 0.80f);
        return true;
    }
    case Klang::AdrenalinAufstehen: {
        // Zwei tiefe Herzschläge + tiefes Einatmen + aufsteigender Ton (das Adrenalin schießt ein).
        constexpr double DAUER = 1.25;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        LcgRauschen r(0xADE2u);
        double luft = 0.0, phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.naechstes();
            auto herz = [&](double ab, double staerke) {
                if (t < ab) return 0.0;
                const double u = t - ab;
                return staerke * std::exp(-u * 16.0) * std::sin(ZWEI_PI * (58.0 - 18.0 * u) * u);
            };
            const double herzen = herz(0.0, 1.0) + herz(0.17, 0.75) + herz(0.70, 0.8) + herz(0.87, 0.6);
            luft += 0.05 * (rr - luft);
            const double atem = 0.5 * luft * std::sin(3.14159265 * std::clamp((t - 0.05) / 0.6, 0.0, 1.0));
            const double f = 220.0 + 440.0 * std::clamp(t / 1.1, 0.0, 1.0);
            phase += ZWEI_PI * f / RATE;
            const double steigen = 0.16 * std::sin(phase) * std::clamp(t / 0.3, 0.0, 1.0);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.4 * (herzen + atem + steigen)) * einAus(t, DAUER, 0.002, 0.2));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }
    default:
        return false;
    }
}

bool spieleTrackEreignisFeldNeu(const Ereignis& e, const TonEreignisKontext& ctx) {
    const bool eigener = ctx.eigenerPlatz < 0 || e.spieler == ctx.eigenerPlatz;
    switch (e.art) {
    case EreignisArt::SanitaeterAufgestellt:
        ctx.ton.spiele(Klang::SanitaeterAufstellen, &e.ort, 0.95f, ctx.tonhoehe(0.03f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SanitaeterHeilt:
        // Summ-Puls der Station (nur in der Nähe hörbar; nahBereich 6 m in ton.cpp)
        ctx.ton.spiele(Klang::SanitaeterSummen, &e.ort, 0.70f, 1.0f, e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SanitaeterAus:
        // Ausgehen: derselbe Gong tiefer (zerstört: noch tiefer und lauter)
        ctx.ton.spiele(Klang::SanitaeterAufstellen, &e.ort, e.wert == 1 ? 0.95f : 0.70f, e.wert == 1 ? 0.55f : 0.72f,
                       e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SpezialMagazinGeladen:
        ctx.ton.spiele(Klang::SpezialMagazinLaden, eigener ? nullptr : &e.ort, 0.95f, ctx.tonhoehe(0.03f), e.verzoegerung,
                       !eigener && ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SpezialMagazinSchuss:
        ctx.ton.spiele(Klang::SpezialMagazinSchuss, eigener ? nullptr : &e.ort, eigener ? 0.55f : 0.75f,
                       ctx.tonhoehe(0.05f), e.verzoegerung, !eigener && ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SpezialMagazinLeer:
        if (!eigener) return true;
        if (e.wert == 1) {
            ctx.ton.spiele(Klang::LeerKlick, nullptr, 0.9f, 0.8f, e.verzoegerung); // nicht mit dieser Waffe
        } else {
            ctx.ton.spiele(Klang::SpezialMagazinLaden, nullptr, 0.45f, 0.62f, e.verzoegerung); // letzte Spezialpatrone
        }
        return true;
    case EreignisArt::AdrenalinAufstehen:
        ctx.ton.spiele(Klang::AdrenalinAufstehen, eigener ? nullptr : &e.ort, eigener ? 1.0f : 0.7f, 1.0f, e.verzoegerung,
                       !eigener && ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::AdrenalinBereit:
        if (eigener) ctx.ton.spiele(Klang::AdrenalinAufstehen, nullptr, 0.32f, 1.35f, e.verzoegerung);
        return true;
    default:
        return false;
    }
}

} // namespace milly
