// Track A (Ausrüstung): HUD für Feld-Ausrüstung ([C] Ladungsbalken & Bereit-Glow),
// [E] Kisten-Interaktionshinweis, C4-Fernzünder-Hinweis, aktive C4/Claymore-Zähler,
// Stim-Adrenalin-Vignette & Timer sowie 3D-Kisten-Symbole im Team.
#include "darstellung/hud_extras.h"

#include "darstellung/symbole.h"
#include "darstellung/text.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

namespace {

// Wie tasteFuer (hud_extras.h), aber ohne Taste bleibt der Text leer statt "?".
std::string tasteOhneErsatz(const AnzeigeZusatz& zusatz, Aktion aktion) {
    const int code = zusatz.einstellungen ? zusatz.einstellungen->tasten[static_cast<std::size_t>(aktion)]
                                          : standardTaste(aktion);
    return tasteKurzName(code);
}

// Grundgerüst 29.11.2026: Symbol & Akzentfarbe für alle 5 Feld-Ausrüstungen (Symbol aus feldInfo in kern/werte.cpp).
const char* feldSymbol(std::uint8_t art) {
    return feldInfo(static_cast<FeldAusruestungArt>(std::clamp<int>(art, 0, FELD_ANZAHL - 1))).symbol;
}

Color feldAkzent(std::uint8_t art, Color munition, Color platten) {
    switch (static_cast<FeldAusruestungArt>(std::clamp<int>(art, 0, FELD_ANZAHL - 1))) {
    case FeldAusruestungArt::Munitionskiste: return munition;
    case FeldAusruestungArt::Plattenkiste: return platten;
    case FeldAusruestungArt::SanitaeterStation: return Color{72, 230, 120, 255};
    case FeldAusruestungArt::SpezialMagazin: return Color{255, 118, 58, 255};
    case FeldAusruestungArt::NotfallAdrenalin: return Color{255, 86, 150, 255};
    }
    return munition;
}

} // namespace

void zeichneHudAusruestung(const HudKontext& ctx) {
    const SpielZustand& z = ctx.z;
    const SpielerZustand& s = z.spieler;
    Anzeige& anz = ctx.anzeige;
    Symbole& sym = symbole();
    const float m = ctx.m;
    const float klein = ctx.klein;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float my = 0.5f * static_cast<float>(ctx.hoehe);
    const float rand = 26.0f * m;
    const float puls = 0.72f + 0.28f * std::sin(static_cast<float>(ctx.spielzeit) * 6.5f);

    const Color WEISS{244, 246, 250, 255};
    const Color HINTERGRUND{10, 14, 20, 175};
    const Color STIM_FARBE{62, 238, 192, 255};
    const Color GOLD_TON{245, 194, 66, 255};
    const Color BLAU{82, 196, 255, 255};
    const Color WARN_ROT{246, 98, 72, 255};

    // --- 1. Stim-Adrenalin-Vignette am Bildschirmrand + Aktiv-Timer ---
    if (s.stimRest > 0.0f || s.stimAnteil > 0.0f) {
        const float staerke = std::clamp(std::max(s.stimRest / 5.0f, s.stimAnteil), 0.0f, 1.0f);
        const float saum = 28.0f * m;
        const Color randFarbe = mitDeckkraft(STIM_FARBE, 0.24f * staerke * (0.85f + 0.15f * puls));
        DrawRectangleGradientV(0, 0, ctx.breite, static_cast<int>(saum), randFarbe, Color{62, 238, 192, 0});
        DrawRectangleGradientV(0, ctx.hoehe - static_cast<int>(saum), ctx.breite, static_cast<int>(saum),
                               Color{62, 238, 192, 0}, randFarbe);
        DrawRectangleGradientH(0, 0, static_cast<int>(saum), ctx.hoehe, randFarbe, Color{62, 238, 192, 0});
        DrawRectangleGradientH(ctx.breite - static_cast<int>(saum), 0, static_cast<int>(saum), ctx.hoehe,
                               Color{62, 238, 192, 0}, randFarbe);

        if (s.stimRest > 0.01f) {
            const std::string text = Tf("ausruestung.hud_stim_aktiv", "STIM AKTIV  {0} s", {formatSekunden(s.stimRest)});
            const float ih = std::round(22.0f * m);
            const float tg = std::round(0.88f * klein);
            const float tw = anz.textBreite(text, tg);
            const float boxW = sym.breite("taktik_stim", ih) + tw + 28.0f * m;
            const float boxH = 34.0f * m;
            const float bx = 36.0f * m;
            const float by = anz.untenLinksBis() - boxH;
            anz.zeichneRundRechteckAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.5f * m, HINTERGRUND,
                                      mitDeckkraft(STIM_FARBE, 0.85f));
            sym.zeichneMitSchatten("taktik_stim", bx + 9.0f * m, by + 0.5f * (boxH - ih), ih, STIM_FARBE);
            anz.text(text, bx + 16.0f * m + sym.breite("taktik_stim", ih), by + 0.5f * (boxH - tg), tg, STIM_FARBE);
            anz.belegeUntenLinksBis(by - 8.0f * m);
        }
    }

    // --- 2. [E]-Interaktionshinweis für Munitionskiste / Plattenkiste ---
    if (s.kannInteragieren && (s.interaktionArt == 1 || s.interaktionArt == 2)) {
        const bool platten = s.interaktionArt == 2;
        const std::string taste = tasteOhneErsatz(ctx.zusatz, Aktion::Platte);
        const std::string hinweis = platten
                                        ? Tf("ausruestung.hud_platten_nutzen", "[{0}] Plattenkiste nutzen", {taste})
                                        : Tf("ausruestung.hud_munition_nutzen", "[{0}] Munitionskiste nutzen", {taste});
        const char* icon = platten ? "feld_platten" : "feld_munition";
        const Color akzent = platten ? BLAU : GOLD_TON;
        const float ih = std::round(24.0f * m);
        const float tw = anz.textBreite(hinweis, klein);
        const float boxW = sym.breite(icon, ih) + tw + 34.0f * m;
        const float boxH = 38.0f * m;
        const float bx = mx - 0.5f * boxW;
        const float by = my + 92.0f * m;
        anz.zeichneRundRechteckAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.8f * m, Color{10, 14, 20, 205},
                                  mitDeckkraft(akzent, 0.90f));
        sym.zeichneMitSchatten(icon, bx + 12.0f * m, by + 0.5f * (boxH - ih), ih, akzent);
        anz.text(hinweis, bx + 20.0f * m + sym.breite(icon, ih), by + 0.5f * (boxH - klein), klein, WEISS);
    }

    // --- 3. C4-Fernzünder-Hinweis (wenn eigenes C4 in der Welt klebt) ---
    if (s.hatC4Aktiv) {
        const std::string taste = tasteOhneErsatz(ctx.zusatz, Aktion::C4Zuenden);
        const std::string label = Tf("ausruestung.hud_c4_zuenden", "[{0}] C4 zünden", {taste});
        const float ih = std::round(22.0f * m);
        const float tg = std::round(0.90f * klein);
        const float tw = anz.textBreite(label, tg);
        const float boxW = sym.breite("granate_c4", ih) + tw + 30.0f * m;
        const float boxH = 34.0f * m;
        const float bx = mx - 0.5f * boxW;
        const float by = static_cast<float>(ctx.hoehe) - rand - 120.0f * m;
        anz.zeichneRundRechteckAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.8f * m, Color{24, 12, 12, 200},
                                  mitDeckkraft(WARN_ROT, puls));
        sym.zeichneMitSchatten("granate_c4", bx + 10.0f * m, by + 0.5f * (boxH - ih), ih, WARN_ROT);
        anz.text(label, bx + 18.0f * m + sym.breite("granate_c4", ih), by + 0.5f * (boxH - tg), tg, WEISS);
    }

    // --- 4. Feld-Ausrüstung: kompakter runder Fortschrittsring unten rechts über dem Waffen-Element ---
    const float feldLadungWert = std::clamp(s.feldLadung, 0.0f, 1.0f);
    const bool feldBereit = feldLadungWert >= 0.999f;
    if ((!ctx.hardcore || feldBereit) && (s.panzerungMax > 0.0f || s.feldLadung > 0.0f)) {
        const bool empGesperrt = s.empRest > 0.01f;
        const float ladung = feldLadungWert;
        const bool bereit = feldBereit && !empGesperrt;
        const bool platten = static_cast<FeldAusruestungArt>(s.feldArt) == FeldAusruestungArt::Plattenkiste;
        const Color akzent = empGesperrt ? Color{74, 224, 255, 255} : feldAkzent(s.feldArt, GOLD_TON, BLAU);
        const char* fSym = feldSymbol(s.feldArt);
        const std::string tasteC = tasteOhneErsatz(ctx.zusatz, Aktion::FeldAusruestung);

        // Rechtsbündig genau über dem Waffen-/Granaten-Block (anzeige.cpp nutzt rand = 36 * m).
        const float rechtsHud = static_cast<float>(ctx.breite) - 36.0f * m;
        const float rAussen = 27.0f * m;
        const float ringDicke = 4.2f * m;
        const float rInnen = rAussen - ringDicke;
        const float ktg = std::max(12.0f, std::round(0.64f * klein));
        const float kh = std::round(ktg + 4.5f * m);
        const float kb = std::max(anz.textBreite(tasteC, ktg) + 11.0f * m, 22.0f * m);
        const float kappeUeberstand = 0.55f * kh;

        const float cx = rechtsHud - rAussen - 2.0f * m;
        const float cy = anz.untenRechtsBis() - rAussen - kappeUeberstand;
        const Vector2 mitte{cx, cy};

        // 4a. Sanfter äußerer Bereit-Glow bei 100 %
        if (bereit) {
            anz.zeichneRingAA(mitte, rAussen - 1.5f * m, rAussen + 6.5f * m, 0.0f, 360.0f,
                              mitDeckkraft(akzent, 0.24f + 0.18f * puls), 5.5f * m);
        }

        // 4b. Dunkle halbtransparente Rückplatte + feiner innerer Schattenrand
        anz.zeichneKreisAA(mitte, rAussen + 2.0f * m, Color{5, 8, 13, 150});
        anz.zeichneKreisAA(mitte, rAussen, bereit ? Color{14, 21, 30, 224} : Color{10, 14, 21, 198});
        if (bereit) {
            anz.zeichneKreisAA(mitte, rInnen - 0.8f * m, mitDeckkraft(akzent, 0.12f + 0.08f * puls));
        }
        anz.zeichneRingAA(mitte, rInnen - 1.2f * m, rInnen - 0.2f * m, 0.0f, 360.0f,
                          Color{255, 255, 255, static_cast<unsigned char>(bereit ? 52 : 24)});

        // 4c. Kreisförmige Hintergrund-Rille & Lade-Bogen (im Uhrzeigersinn ab 12 Uhr = -90°)
        anz.zeichneRingAA(mitte, rInnen, rAussen, 0.0f, 360.0f, Color{255, 255, 255, 34});
        if (ladung > 0.005f) {
            const Color arcFarbe = bereit ? mitDeckkraft(akzent, 0.88f + 0.12f * puls) : mitDeckkraft(akzent, 0.94f);
            anz.zeichneRingAA(mitte, rInnen, rAussen, -90.0f, -90.0f + 360.0f * ladung, arcFarbe);
            if (!bereit) {
                const float rad = (-90.0f + 360.0f * ladung) * (3.14159265f / 180.0f);
                const float rMit = 0.5f * (rInnen + rAussen);
                anz.zeichneKreisAA(Vector2{cx + std::cos(rad) * rMit, cy + std::sin(rad) * rMit}, 2.2f * m,
                                   Color{255, 255, 255, 225});
            } else {
                anz.zeichneRingAA(mitte, rAussen - 0.7f * m, rAussen + 0.6f * m, 0.0f, 360.0f,
                                  mitDeckkraft(WEISS, 0.36f + 0.24f * puls));
            }
        }

        // 4d. Zentrales Ausrüstungs-Icon in der Mitte des Kreises (bei Abklingzeit abgedimmt mit Sekunden-Countdown)
        const float ih = std::round(23.0f * m);
        const float iconY = cy - 1.5f * m;
        if (empGesperrt) {
            sym.zeichneMitte(fSym, cx, iconY, ih, mitDeckkraft(akzent, 0.30f));
            const std::string empTxt = T("bosse.emp_gesperrt", "EMP");
            const float stg = std::max(11.0f, std::round(0.72f * klein));
            const float stw = anz.textBreite(empTxt, stg);
            anz.text(empTxt, cx - 0.5f * stw, iconY - 0.5f * stg - 0.5f * m, stg, Color{110, 238, 255, 235});
        } else if (bereit) {
            sym.zeichneMitte(fSym, cx + 1.2f * m, iconY + 1.2f * m, ih, Color{0, 0, 0, 150});
            sym.zeichneMitte(fSym, cx, iconY, ih, akzent);
        } else {
            sym.zeichneMitte(fSym, cx, iconY, ih, mitDeckkraft(WEISS, 0.28f));
            const auto feldArtEnum = static_cast<FeldAusruestungArt>(std::clamp<int>(s.feldArt, 0, FELD_ANZAHL - 1));
            const float cooldownSek = ctx.zusatz.werte
                                          ? feldCooldownSekunden(ctx.zusatz.werte->feld, feldArtEnum)
                                          : (platten ? 75.0f : 60.0f);
            const int restSek = std::max(1, static_cast<int>(std::ceil((1.0f - ladung) * cooldownSek)));
            const std::string sekText = std::to_string(restSek) + "s";
            const float stg = std::max(13.0f, std::round(0.84f * klein));
            const float stw = anz.textBreite(sekText, stg);
            anz.text(sekText, cx - 0.5f * stw, iconY - 0.5f * stg - 0.5f * m, stg, Color{244, 248, 255, 245});
        }

        // 4e. Dezente Tastenkappe [C] am unteren Rand des Kreises
        const Rectangle kRect{std::round(cx - 0.5f * kb), std::round(cy + rAussen - 0.45f * kh), std::round(kb), kh};
        anz.zeichneRundRechteckAA(kRect, 0.34f, std::max(1.0f, 1.3f * m),
                                  bereit ? Color{18, 25, 34, 242} : Color{11, 15, 22, 225},
                                  bereit ? mitDeckkraft(akzent, 0.96f) : Color{220, 228, 236, 118});
        const float twC = anz.textBreite(tasteC, ktg);
        anz.text(tasteC, kRect.x + 0.5f * (kRect.width - twC), kRect.y + 0.5f * (kRect.height - ktg), ktg,
                 bereit ? akzent : mitDeckkraft(WEISS, 0.78f));

        anz.belegeUntenRechtsBis(cy - rAussen - 10.0f * m);

        // Aktive C4-/Claymore-Zähler sauber links neben dem Kreis (ohne Überlappung mit Waffen oder Killstreaks)
        if (!ctx.hardcore) {
            int c4Aktiv = 0, claymoreAktiv = 0;
            for (const WeltObjekt& o : z.weltObjekte) {
                if (o.besitzer != ctx.zusatz.eigenerPlatz) continue;
                if (o.art == WeltObjektArt::C4) ++c4Aktiv;
                else if (o.art == WeltObjektArt::Claymore) ++claymoreAktiv;
            }
            if (c4Aktiv > 0 || claymoreAktiv > 0) {
                const float tg = std::round(0.74f * klein);
                float rx = cx - rAussen - 14.0f * m;
                const float pillH = std::round(tg + 10.0f * m);
                const float pillY = cy - 0.5f * pillH;
                auto zeichneZaehler = [&](const char* icon, const std::string& txt, Color farbe) {
                    const float sh = std::round(16.0f * m);
                    const float pw = 16.0f * m + sym.breite(icon, sh) + 6.0f * m + anz.textBreite(txt, tg);
                    rx -= pw;
                    anz.zeichneRundRechteckAA(Rectangle{rx, pillY, pw, pillH}, 0.25f, 1.0f, Color{10, 14, 20, 185},
                                              mitDeckkraft(farbe, 0.55f));
                    const float ix = rx + 8.0f * m;
                    sym.zeichneMitSchatten(icon, ix, pillY + 0.5f * (pillH - sh), sh, farbe);
                    anz.text(txt, ix + sym.breite(icon, sh) + 6.0f * m, pillY + 0.5f * (pillH - tg), tg, farbe);
                    rx -= 8.0f * m;
                };
                if (claymoreAktiv > 0) {
                    zeichneZaehler("granate_claymore",
                                   Tf("ausruestung.hud_claymore_aktiv", "{0} Claymore scharf", {std::to_string(claymoreAktiv)}),
                                   GOLD_TON);
                }
                if (c4Aktiv > 0) {
                    zeichneZaehler("granate_c4",
                                   Tf("ausruestung.hud_c4_aktiv", "{0} C4 platziert", {std::to_string(c4Aktiv)}),
                                   WARN_ROT);
                }
            }
        }
    }

    // --- 5. Dezente 3D-Weltmarkierung über benutzbaren Team-Kisten (bis 18 m) ---
    if (!ctx.hardcore && ctx.breite > 0 && ctx.hoehe > 0) {
        const float seitenverh = static_cast<float>(ctx.breite) / static_cast<float>(ctx.hoehe);
        const int platz = std::clamp(static_cast<int>(ctx.zusatz.eigenerPlatz), 0, MAX_KOOP_SPIELER - 1);
        const std::uint16_t eigenBit = static_cast<std::uint16_t>(1u << platz);
        for (const WeltObjekt& obj : z.weltObjekte) {
            if (obj.art != WeltObjektArt::Munitionskiste && obj.art != WeltObjektArt::Plattenkiste) continue;
            if (obj.ladungen <= 0) continue;
            if ((obj.benutztMaske & eigenBit) != 0u) continue;
            const float dist = laenge(obj.ort - s.ort);
            if (dist > 18.0f || dist < 1.2f) continue;
            float px = 0.0f, py = 0.0f;
            if (!projiziere(ctx.kamera, seitenverh, obj.ort + Vec3{0.0f, 0.78f, 0.0f}, &px, &py)) continue;
            if (px < 0.05f || px > 0.95f || py < 0.08f || py > 0.92f) continue;
            const bool platten = obj.art == WeltObjektArt::Plattenkiste;
            const float deck = std::clamp(1.0f - (dist - 12.0f) / 6.0f, 0.25f, 0.90f);
            const float ih = std::round(20.0f * m);
            sym.zeichneMitte(platten ? "feld_platten" : "feld_munition", px * static_cast<float>(ctx.breite),
                             py * static_cast<float>(ctx.hoehe), ih, mitDeckkraft(platten ? BLAU : GOLD_TON, deck));
        }
    }
}

} // namespace milly
