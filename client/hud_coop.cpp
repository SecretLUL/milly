// Koop-HUD & Scoreboard: 3D-Mitspieler-Markierungen, Team-Karten oben links (voll & kompakt),
// Aufheben-/Am-Boden-/Zuschauer-Hinweise und die Tab-Übersicht (Scoreboard).
#include "client/hud_internal.h"

#include "client/profile_graphics.h"
#include "client/scene_frame.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace milly::hud_intern {

namespace {

// 1. 3D-projizierte Marken über Mitspielern
void zeichneMitspielerMarken(const HudFrame& f) {
    const float seitenverh = static_cast<float>(f.breite) / std::max(static_cast<float>(f.hoehe), 1.0f);
    for (const MitspielerZustand& mp : f.z.mitspieler) {
        if (!mp.aktiv || mp.ausgeblutet || mp.tot) continue;
        if (f.zuschauerZiel && f.zusatz.zuschauerFirstPerson && mp.platz == f.zuschauerZiel->platz) continue;
        const Vec3 kopfOrt = mp.ort + Vec3{0.0f, mp.amBodenLiegt ? 1.25f : 2.08f, 0.0f};
        float px = 0.0f, py = 0.0f;
        if (!projiziere(f.kamera, seitenverh, kopfOrt, &px, &py)) continue;
        const float sx = px * static_cast<float>(f.breite);
        const float sy = py * static_cast<float>(f.hoehe);
        if (sx < -120.0f || sx > f.breite + 120.0f || sy < -60.0f || sy > f.hoehe + 60.0f) continue;

        const float entf = laenge(mp.ort - f.z.spieler.ort);
        if (mp.amBodenLiegt) {
            const float puls = 0.70f + 0.30f * std::sin(static_cast<float>(f.spielzeit) * 10.0f);
            const std::string titel = Tw("[E] AUFHEBEN  ") + mp.name + "  (" +
                                      std::to_string(static_cast<int>(std::ceil(std::max(mp.ausblutRest, 0.0f)))) + "s, " +
                                      std::to_string(static_cast<int>(std::lround(entf))) + "m)";
            const float tw = f.anzeige.textBreite(titel, f.klein);
            DrawRectangleRec(
                Rectangle{sx - 0.5f * tw - 8.0f * f.m, sy - f.klein - 6.0f * f.m, tw + 16.0f * f.m, f.klein + 12.0f * f.m},
                mitDeckkraft(Color{150, 28, 20, 225}, puls));
            f.anzeige.text(titel, sx - 0.5f * tw, sy - f.klein, f.klein, mitDeckkraft(f.gelb, puls));
            if (mp.aufhebeFortschritt > 0.01f) {
                const float bw = 120.0f * f.m, bh = 7.0f * f.m;
                DrawRectangleRec(Rectangle{sx - 0.5f * bw, sy + 6.0f * f.m, bw, bh}, SCHATTEN);
                DrawRectangleRec(Rectangle{sx - 0.5f * bw, sy + 6.0f * f.m, bw * mp.aufhebeFortschritt, bh},
                                 Color{80, 215, 255, 255});
            }
        } else {
            const float g = f.klein * 0.88f;
            const float tw = f.anzeige.textBreite(mp.name, g);
            const float bw = 56.0f * f.m, bh = 4.5f * f.m;
            const float hpAnt = std::clamp(mp.gesundheit / std::max(mp.gesundheitMax, 1.0f), 0.0f, 1.0f);
            const float hpY = sy - 5.0f * f.m;
            DrawRectangleRec(Rectangle{sx - 0.5f * bw - 1.0f, hpY - 1.0f, bw + 2.0f, bh + 2.0f}, Color{0, 0, 0, 150});
            DrawRectangleRec(Rectangle{sx - 0.5f * bw, hpY, bw * hpAnt, bh}, Color{110, 235, 130, 235});
            float oberkanteY = hpY;
            if (mp.panzerungMax > 0.0f) {
                const int platten = std::clamp(static_cast<int>(std::lround(mp.panzerungMax / f.punkteProPlatte)), 1, 5);
                const float proPlatte = mp.panzerungMax / static_cast<float>(platten);
                const float gap = 2.5f * f.m;
                const float ph = 3.2f * f.m;
                const float pb = (bw - gap * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                const float py = hpY - ph - 3.0f * f.m;
                for (int i = 0; i < platten; ++i) {
                    const float ppx = sx - 0.5f * bw + static_cast<float>(i) * (pb + gap);
                    const float voll = std::clamp((mp.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{ppx - 0.8f, py - 0.8f, pb + 1.6f, ph + 1.6f}, Color{0, 0, 0, 145});
                    if (voll > 0.005f) {
                        DrawRectangleRec(Rectangle{ppx, py, pb * voll, ph}, mitDeckkraft(PANZERFARBE, 0.92f));
                    }
                }
                oberkanteY = py;
            }
            f.anzeige.text(mp.name, sx - 0.5f * tw, oberkanteY - g - 4.0f * f.m, g, Color{125, 220, 255, 235});
        }
    }
}

void zeichneTeamKartenVoll(const HudFrame& f, const std::vector<const MitspielerZustand*>& aktivListe) {
    float ty = f.rand;
    const float boxB = 256.0f * f.m, boxH = 54.0f * f.m;
    for (const MitspielerZustand* mpPtr : aktivListe) {
        const MitspielerZustand& mp = *mpPtr;
        const bool zusch = mp.ausgeblutet || mp.tot;
        const bool beobachtet = f.zuschauerZiel && mp.platz == f.zuschauerZiel->platz;
        const Color hinter = mp.amBodenLiegt ? Color{95, 22, 18, 188} : Color{12, 18, 26, 178};
        const Color akzentLeiste = mp.amBodenLiegt ? Color{255, 110, 70, 240}
                                                   : (zusch ? Color{140, 148, 160, 150}
                                                            : (beobachtet ? Color{255, 200, 105, 240} : Color{110, 200, 255, 220}));
        DrawRectangleRec(Rectangle{f.rand, ty, boxB, boxH}, hinter);
        DrawRectangleRec(Rectangle{f.rand, ty, std::max(2.5f, 3.0f * f.m), boxH}, akzentLeiste);
        DrawRectangleLinesEx(Rectangle{f.rand, ty, boxB, boxH}, beobachtet ? 1.5f : 1.0f,
                             beobachtet ? Color{255, 200, 105, 185} : Color{255, 255, 255, 26});

        const float textX = f.rand + 10.0f * f.m;
        const float nameG = f.klein * 0.84f;
        const std::string zeile = mp.name + "  (" + std::to_string(mp.kills) + " K)";
        f.anzeige.text(zeile, textX, ty + 5.0f * f.m, nameG, Color{168, 228, 255, 255});

        if (!mp.amBodenLiegt && !zusch) {
            float rx = f.rand + boxB - 8.0f * f.m;
            if (mp.panzerungMax > 0.0f) {
                const float eg = f.klein * 0.72f;
                const float eh = std::round(13.5f * f.m);
                const std::string ersStr = std::to_string(std::max(mp.ersatzPlatten, 0));
                const Color ersFarbe = mp.ersatzPlatten > 0 ? PANZERFARBE : mitDeckkraft(WEISS, 0.36f);
                rx -= f.anzeige.textBreite(ersStr, eg);
                f.anzeige.text(ersStr, rx, ty + 6.5f * f.m, eg, ersFarbe);
                rx -= f.sym.breite("platte", eh) + 3.0f * f.m;
                f.sym.zeichneMitSchatten("platte", rx, ty + 5.5f * f.m, eh, ersFarbe);
                rx -= 8.0f * f.m;
            }
            if (mp.aufhebSchutzRest > 0.01f) {
                const float shS = std::round(14.0f * f.m);
                f.sym.zeichneMitSchatten("platte", rx - shS, ty + 5.0f * f.m, shS, Color{160, 240, 255, 255});
            }
        }

        if (mp.amBodenLiegt) {
            const std::string st = Tw("AM BODEN! ") + std::to_string(static_cast<int>(std::ceil(mp.ausblutRest))) + "s";
            f.anzeige.text(st, textX, ty + 28.0f * f.m, f.klein * 0.80f, Color{255, 195, 75, 255});
        } else if (zusch) {
            f.anzeige.text(Tw("Zuschauer (naechste Welle)"), textX, ty + 28.0f * f.m, f.klein * 0.76f, Color{210, 165, 165, 220});
        } else {
            const float bw = boxB - 18.0f * f.m;
            if (mp.panzerungMax > 0.0f) {
                const int platten = std::clamp(static_cast<int>(std::lround(mp.panzerungMax / f.punkteProPlatte)), 1, 5);
                const float proPlatte = mp.panzerungMax / static_cast<float>(platten);
                const float gap = 4.0f * f.m;
                const float ph = 7.0f * f.m;
                const float pb = (bw - gap * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                const float py = ty + 27.5f * f.m;
                for (int i = 0; i < platten; ++i) {
                    const float px = textX + static_cast<float>(i) * (pb + gap);
                    const float voll = std::clamp((mp.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{5, 9, 14, 190});
                    if (voll > 0.005f) {
                        DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, PANZERFARBE);
                        DrawRectangleRec(Rectangle{px, py, pb * voll, std::max(1.0f, 1.5f * f.m)},
                                         Color{198, 236, 255, 155});
                    }
                    DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f,
                                         voll > 0.005f ? Color{150, 220, 255, 140} : Color{110, 200, 255, 58});
                }
            }
            const float bh = 6.0f * f.m;
            const float hy = ty + 39.0f * f.m;
            const float hpAnt = std::clamp(mp.gesundheit / std::max(mp.gesundheitMax, 1.0f), 0.0f, 1.0f);
            const Color hpFarbe = hpAnt > 0.5f ? Color{110, 235, 130, 240} : (hpAnt > 0.25f ? f.gelb : ROT);
            DrawRectangleRec(Rectangle{textX, hy, bw, bh}, Color{0, 0, 0, 165});
            DrawRectangleRec(Rectangle{textX, hy, bw * hpAnt, bh}, hpFarbe);
        }
        ty += boxH + 6.0f * f.m;
    }
    f.anzeige.belegeObenLinksBis(ty + 6.0f * f.m);
}

void zeichneTeamKartenKompakt(const HudFrame& f, const std::vector<const MitspielerZustand*>& aktivListe) {
    // Kompakt-Modus: 4..5 Mitspieler (5..6 Spieler) = 1 Spalte; 6..9 Mitspieler (7..10 Spieler) = 2 Spalten.
    const int anzMit = static_cast<int>(aktivListe.size());
    const int spalten = anzMit >= 6 ? 2 : 1;
    const int zeilenProSpalte = (anzMit + spalten - 1) / spalten;
    const float boxB = (spalten == 2 ? 202.0f : 244.0f) * f.m;
    const float boxH = 34.0f * f.m;
    const float spGap = 6.0f * f.m;
    const float zGap = 4.0f * f.m;
    for (int idx = 0; idx < anzMit; ++idx) {
        const MitspielerZustand& mp = *aktivListe[static_cast<std::size_t>(idx)];
        const int sp = idx / zeilenProSpalte;
        const int zl = idx % zeilenProSpalte;
        const float bx = f.rand + static_cast<float>(sp) * (boxB + spGap);
        const float by = f.rand + static_cast<float>(zl) * (boxH + zGap);
        const bool zusch = mp.ausgeblutet || mp.tot;
        const bool beobachtet = f.zuschauerZiel && mp.platz == f.zuschauerZiel->platz;
        const Color hinter = mp.amBodenLiegt ? Color{95, 22, 18, 192} : Color{12, 18, 26, 174};
        const Color akzentLeiste = mp.amBodenLiegt ? Color{255, 110, 70, 245}
                                                   : (zusch ? Color{140, 148, 160, 150}
                                                            : (beobachtet ? Color{255, 200, 105, 245} : Color{110, 200, 255, 220}));
        DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, hinter);
        DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 2.5f * f.m), boxH}, akzentLeiste);
        DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, beobachtet ? 1.5f : 1.0f,
                             beobachtet ? Color{255, 200, 105, 185} : Color{255, 255, 255, 24});

        const float tx = bx + 8.0f * f.m;
        const float nameG = f.klein * 0.72f;
        float rx = bx + boxB - 6.0f * f.m;
        if (mp.amBodenLiegt) {
            const std::string st = Tw("BODEN ") + std::to_string(static_cast<int>(std::ceil(mp.ausblutRest))) + "s";
            rx -= f.anzeige.textBreite(st, nameG * 0.92f);
            f.anzeige.text(st, rx, by + 3.5f * f.m, nameG * 0.92f, Color{255, 195, 75, 255});
            rx -= 6.0f * f.m;
        } else if (zusch) {
            const std::string st = Tw("ZUSCH.");
            rx -= f.anzeige.textBreite(st, nameG * 0.90f);
            f.anzeige.text(st, rx, by + 3.5f * f.m, nameG * 0.90f, Color{210, 165, 165, 220});
            rx -= 6.0f * f.m;
        } else if (mp.panzerungMax > 0.0f) {
            const float eg = f.klein * 0.64f;
            const float eh = std::round(11.0f * f.m);
            const std::string ersStr = std::to_string(std::max(mp.ersatzPlatten, 0));
            const Color ersFarbe = mp.ersatzPlatten > 0 ? PANZERFARBE : mitDeckkraft(WEISS, 0.36f);
            rx -= f.anzeige.textBreite(ersStr, eg);
            f.anzeige.text(ersStr, rx, by + 4.0f * f.m, eg, ersFarbe);
            rx -= f.sym.breite("platte", eh) + 2.0f * f.m;
            f.sym.zeichneMitSchatten("platte", rx, by + 3.5f * f.m, eh, ersFarbe);
            rx -= 6.0f * f.m;
        }
        // Name links sauber kürzen, damit er nie in Status/Platten läuft.
        std::string kurzName = mp.name;
        const float maxNameB = std::max(rx - tx - 4.0f * f.m, 24.0f * f.m);
        const std::string killZusatz = " (" + std::to_string(mp.kills) + ")";
        if (f.anzeige.textBreite(kurzName + killZusatz, nameG) <= maxNameB) {
            kurzName += killZusatz;
        } else {
            while (kurzName.size() > 3 && f.anzeige.textBreite(kurzName + "…", nameG) > maxNameB) kurzName.pop_back();
            if (kurzName != mp.name) kurzName += "…";
        }
        f.anzeige.text(kurzName, tx, by + 3.0f * f.m, nameG, Color{168, 228, 255, 255});

        // Schlanke Panzerplatten- & HP-Leisten in der unteren Hälfte.
        const float bw = boxB - 14.0f * f.m;
        if (!mp.amBodenLiegt && !zusch) {
            if (mp.panzerungMax > 0.0f) {
                const int platten = std::clamp(static_cast<int>(std::lround(mp.panzerungMax / f.punkteProPlatte)), 1, 5);
                const float proPlatte = mp.panzerungMax / static_cast<float>(platten);
                const float gap = 2.5f * f.m;
                const float ph = 4.0f * f.m;
                const float pb = (bw - gap * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                const float py = by + 19.5f * f.m;
                for (int i = 0; i < platten; ++i) {
                    const float px = tx + static_cast<float>(i) * (pb + gap);
                    const float voll = std::clamp((mp.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{5, 9, 14, 190});
                    if (voll > 0.005f) DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, PANZERFARBE);
                }
            }
            const float bh = 4.0f * f.m;
            const float hy = by + 26.0f * f.m;
            const float hpAnt = std::clamp(mp.gesundheit / std::max(mp.gesundheitMax, 1.0f), 0.0f, 1.0f);
            const Color hpFarbe = hpAnt > 0.5f ? Color{110, 235, 130, 240} : (hpAnt > 0.25f ? f.gelb : ROT);
            DrawRectangleRec(Rectangle{tx, hy, bw, bh}, Color{0, 0, 0, 165});
            DrawRectangleRec(Rectangle{tx, hy, bw * hpAnt, bh}, hpFarbe);
        } else if (mp.amBodenLiegt) {
            const float bh = 5.0f * f.m;
            const float hy = by + 23.0f * f.m;
            const float ant = std::clamp(mp.ausblutRest / KOOP_AUSBLUT_DAUER, 0.0f, 1.0f);
            DrawRectangleRec(Rectangle{tx, hy, bw, bh}, Color{0, 0, 0, 175});
            DrawRectangleRec(Rectangle{tx, hy, bw * ant, bh}, Color{255, 115, 65, 240});
        }
    }
    const float gesamtUnten = f.rand + static_cast<float>(zeilenProSpalte) * (boxH + zGap) + 6.0f * f.m;
    f.anzeige.belegeObenLinksBis(gesamtUnten);
}

// 2. Team-Status oben links: bis 4 Spieler (<= 3 Mitspieler) volle Karten; ab 5+ Spielern schlanke Karten.
void zeichneTeamStatus(const HudFrame& f) {
    if (f.z.mitspieler.empty()) return;
    std::vector<const MitspielerZustand*> aktivListe;
    aktivListe.reserve(f.z.mitspieler.size());
    for (const MitspielerZustand& mp : f.z.mitspieler) {
        if (mp.aktiv) aktivListe.push_back(&mp);
    }
    const int anzMit = static_cast<int>(aktivListe.size());
    if (anzMit > 0 && anzMit <= 3) {
        zeichneTeamKartenVoll(f, aktivListe);
    } else if (anzMit >= 4) {
        zeichneTeamKartenKompakt(f, aktivListe);
    }
}

// 3. Eigene Koop-Hinweise in der Mitte (Aufheben / Am Boden / Zuschauer)
void zeichneKoopHinweise(const HudFrame& f) {
    const SpielerZustand& s = f.z.spieler;
    const WellenZustand& wz = f.z.wellen;

    if (f.hs.hebeAufAnteil > 0.01f && !f.hs.tot) {
        const float bw = 260.0f * f.m, bh = 12.0f * f.m, bx = f.mx - 0.5f * bw, by = f.my + 105.0f * f.m;
        DrawRectangleRec(Rectangle{bx - 2.0f, by - 2.0f, bw + 4.0f, bh + 4.0f}, SCHATTEN);
        DrawRectangleRec(Rectangle{bx, by, bw * f.hs.hebeAufAnteil, bh}, Color{90, 220, 255, 255});
        const std::string t = Tw("Hebe Mitspieler auf ...");
        f.anzeige.text(t, f.mx - 0.5f * f.anzeige.textBreite(t, f.klein), by + 18.0f * f.m, f.klein,
                       Color{150, 235, 255, 255});
    } else if (!f.zuschauerHud && s.kannAufheben && !s.amBodenLiegt && !s.ausgeblutet && !s.tot) {
        const std::string t = Tw("[E] gedrückt halten — Mitspieler aufheben");
        const float tw = f.anzeige.textBreite(t, f.mittel * 0.82f);
        DrawRectangleRec(Rectangle{f.mx - 0.5f * tw - 12.0f * f.m, f.my + 95.0f * f.m, tw + 24.0f * f.m, f.mittel + 8.0f * f.m},
                         Color{10, 25, 40, 180});
        f.anzeige.text(t, f.mx - 0.5f * tw, f.my + 100.0f * f.m, f.mittel * 0.82f, f.gelb);
    }

    if (s.amBodenLiegt && wz.phase != WellenPhase::Ende) {
        DrawRectangle(0, 0, f.breite, f.hoehe, Color{90, 10, 10, 75});
        const std::string oben = s.aufhebeFortschritt > 0.01f ? Tw("WIRST AUFGEHOBEN ...") : Tw("AM BODEN!");
        const std::string unten =
            s.aufhebeFortschritt > 0.01f
                ? Tw("Halte durch!")
                : (Tw("Verblutet in ") + std::to_string(static_cast<int>(std::ceil(std::max(s.ausblutRest, 0.0f)))) +
                   Tw(" s  —  Mitspieler kann dich mit [E] aufheben"));
        f.anzeige.text(oben, f.mx - 0.5f * f.anzeige.textBreite(oben, f.gross), 0.24f * static_cast<float>(f.hoehe), f.gross,
                       s.aufhebeFortschritt > 0.01f ? Color{110, 230, 255, 255} : ROT);
        f.anzeige.text(unten, f.mx - 0.5f * f.anzeige.textBreite(unten, f.mittel * 0.8f),
                       0.24f * static_cast<float>(f.hoehe) + f.gross + 8.0f * f.m, f.mittel * 0.8f, WEISS);
        if (s.aufhebeFortschritt > 0.01f) {
            const float bw = 300.0f * f.m, bh = 14.0f * f.m;
            DrawRectangleRec(Rectangle{f.mx - 0.5f * bw, f.my + 60.0f * f.m, bw, bh}, SCHATTEN);
            DrawRectangleRec(Rectangle{f.mx - 0.5f * bw, f.my + 60.0f * f.m, bw * s.aufhebeFortschritt, bh},
                             Color{90, 225, 255, 255});
        }
    } else if (s.ausgeblutet && wz.phase != WellenPhase::Ende) {
        const std::string ansicht = f.zusatz.zuschauerFirstPerson ? Tw("1. Person") : Tw("3. Person");
        const std::string oben = f.zuschauerZiel ? (Tw("ZUSCHAUER: ") + f.zuschauerZiel->name + "  [" + ansicht + "]")
                                                 : Tw("AUSGEBLUTET (ZUSCHAUER)");
        const std::string unten =
            Tw("Leertaste: Ansicht wechseln  |  Klick: Spieler wechseln  |  Wiedereinstieg nächste Welle");
        const float twOben = f.anzeige.textBreite(oben, f.mittel);
        const float twUnten = f.anzeige.textBreite(unten, f.klein);
        const float boxB = std::max(twOben, twUnten) + 32.0f * f.m;
        DrawRectangleRec(
            Rectangle{f.mx - 0.5f * boxB, static_cast<float>(f.hoehe) - f.rand - 102.0f * f.m, boxB, 82.0f * f.m},
            Color{10, 15, 22, 175});
        f.anzeige.text(oben, f.mx - 0.5f * twOben, static_cast<float>(f.hoehe) - f.rand - 94.0f * f.m, f.mittel,
                       Color{255, 200, 105, 255});
        f.anzeige.text(unten, f.mx - 0.5f * twUnten, static_cast<float>(f.hoehe) - f.rand - 52.0f * f.m, f.klein, WEISS);
    }
}

struct ScoreboardZeile {
    std::string name;
    std::string status;
    Color statusFarbe{};
    int kills = 0, vorlagen = 0, kopf = 0, revives = 0, ping = 0, schaden = 0;
    int waffe = 0, platten = 0, plattenMax = 0, ersatz = 0;
    std::array<std::string, 3> perks;
    bool ich = false;
    Aussehen profil; // Spieler-Profil: Bild und Banner dieser Zeile
};

void setzeScoreboardStatus(bool zuschauer, bool amBoden, ScoreboardZeile& zl) {
    if (zuschauer) {
        zl.status = Tw("Zuschauer");
        zl.statusFarbe = Color{210, 145, 145, 255};
    } else if (amBoden) {
        zl.status = Tw("Am Boden");
        zl.statusFarbe = Color{255, 185, 70, 255};
    } else {
        zl.status = Tw("Aktiv");
        zl.statusFarbe = Color{125, 235, 145, 255};
    }
}

std::vector<ScoreboardZeile> sammleScoreboardZeilen(const HudFrame& f) {
    const SpielerZustand& s = f.z.spieler;
    const WaffenZustand& w = f.z.waffe;
    const AnzeigeZustand& a = f.z.anzeige;
    std::vector<ScoreboardZeile> zeilen;
    {
        ScoreboardZeile ich;
        ich.name = f.zusatz.eigenerName.empty() ? Tw("Du") : f.zusatz.eigenerName;
        ich.ich = true;
        ich.kills = a.kills;
        ich.vorlagen = a.vorlagen;
        ich.kopf = a.kopfschuesse;
        ich.revives = a.wiederbelebungen;
        ich.ping = f.zusatz.pingMs;
        ich.schaden = static_cast<int>(a.schadenSumme + 0.5f);
        ich.waffe = w.klasse;
        ich.plattenMax = static_cast<int>(std::lround(s.panzerungMax / f.punkteProPlatte));
        ich.platten = static_cast<int>(std::ceil(s.panzerung / f.punkteProPlatte - 0.01f));
        ich.ersatz = s.ersatzPlatten;
        ich.perks = f.zusatz.perks;
        ich.profil = f.zusatz.eigenesProfil;
        setzeScoreboardStatus(s.ausgeblutet || s.tot, s.amBodenLiegt, ich);
        zeilen.push_back(std::move(ich));
    }
    if (f.zusatz.koopAktiv) {
        for (const MitspielerZustand& mp : f.z.mitspieler) {
            if (!mp.aktiv) continue;
            ScoreboardZeile mz;
            mz.name = mp.name;
            mz.kills = mp.kills;
            mz.vorlagen = mp.vorlagen;
            mz.kopf = mp.kopfschuesse;
            mz.revives = mp.wiederbelebungen;
            mz.ping = mp.pingMs;
            mz.schaden = mp.schaden;
            mz.waffe = mp.aktiveWaffeKlasse;
            mz.plattenMax = static_cast<int>(std::lround(mp.panzerungMax / f.punkteProPlatte));
            mz.platten = static_cast<int>(std::ceil(mp.panzerung / f.punkteProPlatte - 0.01f));
            mz.ersatz = mp.ersatzPlatten;
            if (mp.platz >= 0 && mp.platz < MAX_KOOP_SPIELER) {
                mz.perks = f.zusatz.mitspielerPerks[static_cast<std::size_t>(mp.platz)];
                mz.profil = f.zusatz.mitspielerProfil[static_cast<std::size_t>(mp.platz)];
            }
            setzeScoreboardStatus(mp.ausgeblutet || mp.tot, mp.amBodenLiegt, mz);
            zeilen.push_back(std::move(mz));
        }
    }
    std::stable_sort(zeilen.begin(), zeilen.end(), [](const ScoreboardZeile& a1, const ScoreboardZeile& b1) {
        if (a1.kills != b1.kills) return a1.kills > b1.kills;
        return a1.kopf > b1.kopf;
    });
    return zeilen;
}

} // namespace

void zeichneHudKoop(const HudFrame& f) {
    if (!f.zusatz.koopAktiv) return;
    zeichneMitspielerMarken(f);
    zeichneTeamStatus(f);
    zeichneKoopHinweise(f);
}

// --- Scoreboard bei gedrückter Tab-Taste (Koop & Solo; seit M5d im Stil der Menüs, mit Symbolen) ---
void zeichneHudScoreboard(const HudFrame& f) {
    const WellenZustand& wz = f.z.wellen;
    if (!f.zusatz.scoreboardOffen || wz.phase == WellenPhase::Ende) return;

    const std::vector<ScoreboardZeile> zeilen = sammleScoreboardZeilen(f);
    const bool koop = f.zusatz.koopAktiv;
    const float tafelB = (koop ? 1220.0f : 980.0f) * f.m;
    const float zeilenH = (zeilen.size() > 6 ? 38.0f : 46.0f) * f.m;
    const float kopfH = 108.0f * f.m;
    const float tafelH = kopfH + static_cast<float>(zeilen.size()) * zeilenH + 24.0f * f.m;
    const float tx = f.mx - 0.5f * tafelB;
    const float ty = f.my - 0.5f * tafelH;

    DrawRectangleRec(Rectangle{tx, ty, tafelB, tafelH}, Color{10, 14, 19, 236});
    DrawRectangleRec(Rectangle{tx, ty, tafelB, std::max(3.0f, 4.0f * f.m)}, f.akzent);
    DrawRectangleLinesEx(Rectangle{tx, ty, tafelB, tafelH}, std::max(1.0f, f.m), Color{255, 255, 255, 34});

    const int sek = static_cast<int>(wz.zeit);
    const bool hatRaumCode = koop && !f.zusatz.raumCode.empty() && f.zusatz.raumCode != "LOKAL" && f.zusatz.raumCode != "SOLO";
    const std::string titel = koop ? (hatRaumCode ? (Tw("KOOP  ·  RAUM ") + f.zusatz.raumCode) : std::string("KOOP"))
                                   : (wz.phase != WellenPhase::Aus ? Tw("WELLEN-MODUS") : Tw("SCHIESSSTAND"));
    f.anzeige.text(titel, tx + 24.0f * f.m, ty + 18.0f * f.m, f.mittel, f.gelb);
    if (f.hc) {
        const float bx = tx + 24.0f * f.m + f.anzeige.textBreite(titel, f.mittel) + 16.0f * f.m;
        const float by = ty + 19.0f * f.m;
        const float bg = 0.82f * f.klein;
        const float bsh = std::round(1.05f * bg);
        const std::string hcBadge =
            std::string(T("hardcore.abzeichen", "HARDCORE")) +
            (koop ? (std::string("  ·  ") + T("hardcore.ff_kurz", "FRIENDLY FIRE")) : std::string()) +
            "  ·  " + T("hardcore.xp_bonus", "+200 % XP");
        const float bw = f.sym.breite("hardcore", bsh) + f.anzeige.textBreite(hcBadge, bg) + 22.0f * f.m;
        const float bh = std::round(bg + 10.0f * f.m);
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{155, 28, 22, 230});
        DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 3.0f * f.m), bh}, Color{255, 82, 66, 255});
        const float iconB = f.sym.zeichne("hardcore", bx + 9.0f * f.m, by + 0.5f * (bh - bsh), bsh, Color{255, 220, 210, 255});
        f.anzeige.text(hcBadge, bx + 9.0f * f.m + iconB + 6.0f * f.m, by + 0.5f * (bh - bg), bg, Color{255, 238, 230, 255});
    }
    if (wz.phase != WellenPhase::Aus) {
        // Rechts oben: Welle, Gegner und Zeit als Symbole mit Zahl.
        const float sh = std::round(1.05f * f.klein);
        float x = tx + tafelB - 24.0f * f.m;
        auto meta = [&](const char* name, const std::string& wert) {
            x -= f.anzeige.textBreite(wert, f.klein);
            f.anzeige.text(wert, x, ty + 24.0f * f.m, f.klein, WEISS);
            x -= f.sym.breite(name, sh) + 7.0f * f.m;
            f.sym.zeichne(name, x, ty + 24.0f * f.m + 0.5f * (f.klein - sh), sh, mitDeckkraft(WEISS, 0.75f));
            x -= 26.0f * f.m;
        };
        meta("uhr", TextFormat("%d:%02d", sek / 60, sek % 60));
        meta("gegner_soldat", std::to_string(std::max(wz.uebrig, 0)));
        meta("welle", std::to_string(wz.welle));
    }

    // Spalten: links Name und Status, dann Waffe, Platten, Perks; rechts die Zahlen unter ihren Symbolen.
    const float spName = tx + 24.0f * f.m;
    const float spStatus = tx + 222.0f * f.m;
    const float spWaffe = tx + 330.0f * f.m;
    const float spPlatten = tx + 440.0f * f.m;
    const float spPerks = tx + 560.0f * f.m;
    struct Spalte {
        const char* symbol;
        float x;
    };
    std::vector<Spalte> zahlen;
    float zx = tx + tafelB - 54.0f * f.m;
    auto spalteLinks = [&](const char* symbol, float breiteSp) {
        zahlen.push_back({symbol, zx});
        zx -= breiteSp;
    };
    // Von rechts nach links.
    if (koop) spalteLinks("ping", 86.0f * f.m);
    spalteLinks(koop ? "explosion" : "xp", 98.0f * f.m);
    if (koop) spalteLinks("aufheben", 68.0f * f.m);
    spalteLinks("kopfschuss", 68.0f * f.m);
    if (koop) spalteLinks("menue_koop", 68.0f * f.m);
    spalteLinks("kill", 68.0f * f.m);

    const float hdrY = ty + 70.0f * f.m;
    const Color KOPF_GRAU{150, 162, 176, 235};
    const float hg = 0.8f * f.klein;
    f.anzeige.text(Tw("SPIELER"), spName, hdrY, hg, KOPF_GRAU);
    f.anzeige.text(Tw("WAFFE"), spWaffe, hdrY, hg, KOPF_GRAU);
    f.anzeige.text(Tw("PLATTEN"), spPlatten, hdrY, hg, KOPF_GRAU);
    f.anzeige.text(Tw("PERKS"), spPerks, hdrY, hg, KOPF_GRAU);
    const float hs = std::round(1.1f * f.klein);
    for (const Spalte& sp : zahlen) f.sym.zeichneMitte(sp.symbol, sp.x, hdrY + 0.5f * hg, hs, KOPF_GRAU);
    DrawRectangleRec(Rectangle{tx + 18.0f * f.m, ty + kopfH - 8.0f * f.m, tafelB - 36.0f * f.m, std::max(1.0f, 1.5f * f.m)},
                     Color{255, 255, 255, 40});

    float ry = ty + kopfH + 2.0f * f.m;
    for (const ScoreboardZeile& zl : zeilen) {
        DrawRectangleRec(Rectangle{tx + 12.0f * f.m, ry, tafelB - 24.0f * f.m, zeilenH - 5.0f * f.m},
                         zl.ich ? mitDeckkraft(f.akzent, 0.16f) : Color{255, 255, 255, 10});
        if (zl.ich) {
            DrawRectangleRec(Rectangle{tx + 12.0f * f.m, ry, std::max(2.0f, 3.0f * f.m), zeilenH - 5.0f * f.m}, f.akzent);
        }
        const float mitteY = ry + 0.5f * (zeilenH - 5.0f * f.m);
        const float tyZ = mitteY - 0.5f * f.klein;
        // Spieler-Profil: das Banner blass hinter Name und Status, davor das Profilbild; der Name rückt nach rechts.
        float nameX = spName;
        if (f.zusatz.profilWerte) {
            const float zh = zeilenH - 5.0f * f.m;
            const Rectangle bannerR{tx + 12.0f * f.m, ry, spWaffe - 14.0f * f.m - (tx + 12.0f * f.m), zh};
            zeichneProfilBanner(*f.zusatz.profilWerte, zl.profil.banner, f.zusatz.profilTexturen, bannerR, 0.42f);
            DrawRectangleGradientH(static_cast<int>(bannerR.x), static_cast<int>(bannerR.y), static_cast<int>(bannerR.width),
                                   static_cast<int>(bannerR.height), Color{10, 14, 19, 120}, Color{10, 14, 19, 235});
            if (zl.ich) DrawRectangleRec(Rectangle{tx + 12.0f * f.m, ry, std::max(2.0f, 3.0f * f.m), zh}, f.akzent);
            const float bg = std::round(zh - 6.0f * f.m);
            zeichneProfilBild(*f.zusatz.profilWerte, zl.profil.bild, spName - 6.0f * f.m, ry + 3.0f * f.m, bg);
            nameX = spName - 6.0f * f.m + bg + 9.0f * f.m;
        }
        BeginScissorMode(static_cast<int>(nameX), static_cast<int>(ry),
                         static_cast<int>(std::max(spStatus - 8.0f * f.m - nameX, 1.0f)), static_cast<int>(zeilenH));
        f.anzeige.text(zl.name, nameX, tyZ, f.klein, zl.ich ? f.gelb : WEISS);
        EndScissorMode();
        f.anzeige.text(zl.status, spStatus, tyZ + 0.08f * f.klein, 0.85f * f.klein, zl.statusFarbe);
        const float whh = std::round(19.0f * f.m);
        f.sym.zeichne(waffenSymbol(zl.waffe), spWaffe, mitteY - 0.5f * whh, whh, mitDeckkraft(WEISS, 0.92f));
        // Platten: die Stücke der Weste (voll oder leer), dahinter die Ersatzplatten als Zahl.
        const float ph = std::round(20.0f * f.m);
        float px = spPlatten;
        for (int i = 0; i < std::clamp(zl.plattenMax, 0, 5); ++i) {
            px += f.sym.zeichne("platte", px, mitteY - 0.5f * ph, ph, i < zl.platten ? PANZERFARBE : mitDeckkraft(WEISS, 0.22f)) +
                  2.0f * f.m;
        }
        if (zl.plattenMax > 0) {
            f.anzeige.text("+" + std::to_string(zl.ersatz), px + 5.0f * f.m, tyZ + 0.1f * f.klein, 0.82f * f.klein,
                           mitDeckkraft(WEISS, 0.7f));
        }
        // Perks: je Platz ein Symbol (leerer Platz: blasser Punkt).
        const float kh = std::round(24.0f * f.m);
        float kx = spPerks;
        for (const std::string& perk : zl.perks) {
            if (perk.empty()) {
                f.anzeige.zeichneKreisAA(Vector2{kx + 0.5f * kh, mitteY}, 2.5f * f.m, mitDeckkraft(WEISS, 0.25f));
            } else {
                f.sym.zeichne("perk_" + perk, kx, mitteY - 0.5f * kh, kh, f.gelb);
            }
            kx += kh + 10.0f * f.m;
        }
        std::size_t n = 0;
        auto wert = [&](const std::string& t, Color farbe) {
            if (n >= zahlen.size()) return;
            f.anzeige.text(t, zahlen[n].x - 0.5f * f.anzeige.textBreite(t, f.klein), tyZ, f.klein, farbe);
            ++n;
        };
        if (koop) {
            const Color pFarbe = zl.ping < 45 ? Color{120, 235, 145, 255}
                                              : (zl.ping < 95 ? Color{255, 215, 95, 255} : Color{255, 115, 100, 255});
            wert(std::to_string(zl.ping), pFarbe);
            wert(std::to_string(zl.schaden), mitDeckkraft(WEISS, 0.85f));
            wert(std::to_string(zl.revives), Color{125, 220, 255, 255});
        } else {
            wert(std::to_string(f.z.anzeige.xpGesamt), Color{150, 205, 255, 255});
        }
        wert(std::to_string(zl.kopf), f.gelb);
        if (koop) wert(std::to_string(zl.vorlagen), Color{120, 225, 255, 255});
        wert(std::to_string(zl.kills), WEISS);
        ry += zeilenH;
    }
}

} // namespace milly::hud_intern
