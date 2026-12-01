// Kampf-HUD: Optiken (Zielfernrohr, Wärmebild, Rotpunkt, Holo), Sniper-Atem,
// Schadenszahlen, Schadensrand, Richtungs-/Granaten-/Letzte-3-Gegner-Indikatoren,
// Fadenkreuz, Fortschrittsring und Hitmarker.
#include "client/hud_internal.h"

#include "client/scene_frame.h"
#include "client/style.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly::hud_intern {

namespace {

// Schadenszahl ohne unnötige Nachkommastellen: "28" oder "22,4".
std::string schadenText(float schaden) {
    const int zehntel = static_cast<int>(std::lround(schaden * 10.0f));
    std::string text = std::to_string(zehntel / 10);
    if (zehntel % 10 != 0) text += "," + std::to_string(zehntel % 10);
    return text;
}

// --- Zielfernrohr und Wärmebild: rundes Bild mit dunklem Rand und Fadenkreuz (auch im 1.-Person-Zuschauermodus) ---
void zeichneZielfernrohr(const HudFrame& f) {
    if (f.optikBild <= 0.01f) return;

    const WaffenWerte& sichtWaffe = f.hwWerte;
    const bool waerme = sichtWaffe.optik == OptikArt::Waermebild;
    const float basisRadius = 0.44f * static_cast<float>(f.hoehe);
    // Weiches Hineinziehen der Blende beim Einblenden statt hartem Ploppen,
    // inkl. nahtlosem Augenabstand-Parallax direkt im SDF-Shader (ohne springenden Zusatzring).
    const float radius = basisRadius * mische(1.35f, 1.0f, sanft(f.optikBild));
    Vector2 parallax{0.0f, 0.0f};
    if (!f.zuschauerSicht || f.hatVollZuschauer) {
        const float maxPar = 16.0f * f.m * sanft(f.optikBild);
        parallax.x = std::clamp(-f.ha.schwankGier * 110.0f * f.m, -maxPar, maxPar);
        parallax.y = std::clamp(f.ha.schwankNeigung * 110.0f * f.m + std::sin(f.hw.pumpAnteil * PI) * 10.0f * f.m,
                                -maxPar, maxPar);
    }
    f.anzeige.zeichneOptikBlendeAA(Vector2{f.mx, f.my}, radius, f.breite, f.hoehe, f.optikBild, parallax);
    if (waerme && f.empAktiv) {
        // Wärmebild-Optik unter EMP: komplett ausgefallen -> dichtes deterministisches Schnee-/Rauschbild + "EMP · KEIN SIGNAL"
        f.anzeige.zeichneKreisAA(Vector2{f.mx, f.my}, radius, Color{12, 18, 24, 244});
        const int streifen = 28;
        for (int i = 0; i < streifen; ++i) {
            const float yRel = -0.94f + 1.88f * (static_cast<float>(i) / static_cast<float>(streifen - 1));
            const float sy = f.my + yRel * radius;
            const float halbB = std::sqrt(std::max(0.0f, radius * radius - (sy - f.my) * (sy - f.my)));
            if (halbB < 4.0f) continue;
            const float rausch = 0.5f + 0.5f * std::sin(f.empTakt * 5.7f + static_cast<float>(i) * 9.13f);
            const float sh = std::max(2.0f, (2.5f + 3.5f * rausch) * f.m);
            const Color c = (i % 4 == 0) ? Color{85, 225, 255, 255} : Color{155, 175, 190, 255};
            DrawRectangleRec(Rectangle{f.mx - halbB, sy - 0.5f * sh, 2.0f * halbB, sh},
                             mitDeckkraft(c, (0.14f + 0.32f * rausch) * f.optikBild));
        }
        for (int i = 0; i < 42; ++i) {
            const float a1 = std::sin(f.empTakt * 11.3f + static_cast<float>(i) * 4.71f);
            const float a2 = std::cos(f.empTakt * 7.9f + static_cast<float>(i) * 6.23f);
            const float sx = f.mx + a1 * 0.72f * radius;
            const float sy = f.my + a2 * 0.72f * radius;
            if ((sx - f.mx) * (sx - f.mx) + (sy - f.my) * (sy - f.my) > radius * radius * 0.85f) continue;
            const float sb = (12.0f + 28.0f * std::fabs(a2)) * f.m;
            const float sh = (3.0f + 4.0f * std::fabs(a1)) * f.m;
            DrawRectangleRec(Rectangle{sx - 0.5f * sb, sy - 0.5f * sh, sb, sh},
                             mitDeckkraft(i % 3 == 0 ? Color{70, 235, 255, 255} : WEISS, 0.35f * f.optikBild));
        }
        const std::string keinSig = T("bosse.emp_kein_signal", "EMP · KEIN SIGNAL");
        const float sg = std::max(14.0f, 1.05f * f.mittel);
        f.anzeige.text(keinSig, f.mx - 0.5f * f.anzeige.textBreite(keinSig, sg), f.my - 0.5f * sg, sg,
                       mitDeckkraft(Color{110, 240, 255, 255}, 0.92f * f.optikBild));
    } else {
        const float ox = f.mx + (f.empAktiv ? f.empZitterX * 0.65f : 0.0f);
        const float oy = f.my + (f.empAktiv ? f.empZitterY * 0.65f : 0.0f);
        // Fadenkreuz: dünne Linien mit Lücke in der Mitte, dazu Striche für den Vorhalt.
        const float optikDeck = f.optikBild * (f.empAussetzer ? 0.35f : 1.0f);
        const Color linie = mitDeckkraft(waerme ? Color{235, 235, 235, 255} : Color{10, 10, 10, 255}, optikDeck);
        const float dick = std::max(2.0f, 2.0f * f.m), duenn = std::max(1.0f, 1.2f * f.m);
        const float luecke = 0.035f * radius;
        DrawRectangleRec(Rectangle{ox - radius, oy - 0.5f * dick, radius * 0.55f, dick}, linie);
        DrawRectangleRec(Rectangle{ox + radius * 0.45f, oy - 0.5f * dick, radius * 0.55f, dick}, linie);
        DrawRectangleRec(Rectangle{ox - 0.5f * dick, oy + radius * 0.45f, dick, radius * 0.55f}, linie);
        DrawRectangleRec(Rectangle{ox - radius * 0.45f, oy - 0.5f * duenn, radius * 0.45f - luecke, duenn}, linie);
        DrawRectangleRec(Rectangle{ox + luecke, oy - 0.5f * duenn, radius * 0.45f - luecke, duenn}, linie);
        DrawRectangleRec(Rectangle{ox - 0.5f * duenn, oy + luecke, duenn, radius * 0.45f - luecke}, linie);
        DrawRectangleRec(Rectangle{ox - 0.5f * duenn, oy - radius * 0.30f, duenn, radius * 0.30f - luecke}, linie);
        for (int i = 1; i <= 4; ++i) { // Striche unter der Mitte
            const float y = oy + 0.07f * radius * static_cast<float>(i);
            const float halb = (0.030f - 0.004f * static_cast<float>(i)) * radius;
            DrawRectangleRec(Rectangle{ox - halb, y - 0.5f * duenn, 2.0f * halb, duenn}, linie);
        }
        f.anzeige.zeichneKreisAA(
            Vector2{ox, oy}, std::max(2.0f, 2.2f * f.m),
            mitDeckkraft(f.empAktiv ? Color{80, 235, 255, 255} : (waerme ? Color{255, 255, 255, 255} : ROT), optikDeck));
        if (f.empAktiv) {
            // Elektronische Störstreifen im Visierglas während EMP
            for (int i = 0; i < 6; ++i) {
                const float ny = std::sin(f.empTakt * 3.1f + static_cast<float>(i) * 2.17f) * 0.82f;
                const float sy = f.my + ny * radius;
                const float halbB = std::sqrt(std::max(0.0f, radius * radius - (sy - f.my) * (sy - f.my)));
                const float sh = std::max(2.0f, (2.0f + static_cast<float>(i % 3) * 1.5f) * f.m);
                DrawRectangleRec(Rectangle{f.mx - halbB, sy, 2.0f * halbB, sh},
                                 mitDeckkraft(Color{95, 225, 255, 255}, (0.14f + 0.14f * f.empStaerke) * f.optikBild));
            }
        }
        const std::string zoom = TextFormat("%.1fx", sichtWaffe.zoom > 0.0f ? sichtWaffe.zoom : 1.0f);
        f.anzeige.text(zoom, f.mx + 0.55f * basisRadius, f.my + 0.62f * basisRadius, f.klein,
                       mitDeckkraft(waerme ? WEISS : Color{200, 200, 200, 255}, 0.8f * optikDeck));
    }
}

// --- Sniper-Einschub: Atem. Im Visier einer wackelnden Waffe zeigt ein schmaler Balken unter der Mitte, wie
// viel Luft zum Anhalten (Sprint-Taste) da ist: blau beim Anhalten, rot, wenn sie ausgegangen ist.
void zeichneSniperAtem(const HudFrame& f) {
    const WaffenWerte& sichtWaffe = f.hwWerte;
    const float sichtZielAnteil = f.hs.zielAnteil;
    if (!f.sichtAktiv || (f.zuschauerHud && !f.hatVollZuschauer) || sichtWaffe.wackeln <= 0.0f || sichtZielAnteil <= 0.5f) {
        return;
    }

    const float sichtbar = sanft((sichtZielAnteil - 0.5f) / 0.3f);
    const float b = 120.0f * f.m, h = std::max(3.0f, 5.0f * f.m);
    // Rechts unter der Mitte, neben dem senkrechten Strich (frei von Hilfetext und Munitionsanzeige).
    const float r = 0.44f * static_cast<float>(f.hoehe);
    const float x = f.mx + 0.10f * r, y = f.my + 0.22f * r;
    const Color farbe = f.hs.atemHaelt       ? Color{120, 190, 255, 255}
                        : f.hs.atemNot > 0.0f ? Color{230, 70, 60, 255}
                                              : Color{225, 225, 225, 255};
    DrawRectangleRec(Rectangle{x - 1.0f, y - 1.0f, b + 2.0f, h + 2.0f}, mitDeckkraft(Color{0, 0, 0, 255}, 0.55f * sichtbar));
    DrawRectangleRec(Rectangle{x, y, b * std::clamp(f.hs.atem, 0.0f, 1.0f), h}, mitDeckkraft(farbe, 0.85f * sichtbar));
    if (!f.zuschauerHud && !f.hs.atemHaelt && f.hs.atemNot <= 0.0f) {
        const int sprintCode = f.e ? f.e->tasten[static_cast<std::size_t>(Aktion::Sprinten)] : standardTaste(Aktion::Sprinten);
        const std::string atemText = Tf("hud.atem_anhalten", "{0}: Atem anhalten", {tasteAnzeigeName(sprintCode)});
        f.anzeige.text(atemText, x, y + h + 4.0f * f.m, f.klein, mitDeckkraft(Color{210, 210, 210, 255}, 0.6f * sichtbar));
    }
}

// --- Rotpunkt und Holo: Leuchtpunkt in der Bildmitte, sobald man durch das Visier schaut (bei EMP erloschen!) ---
void zeichneRotpunktUndHolo(const HudFrame& f) {
    const WaffenWerte& sichtWaffe = f.hwWerte;
    if (!f.sichtAktiv || f.empAktiv || (sichtWaffe.optik != OptikArt::Rotpunkt && sichtWaffe.optik != OptikArt::Holo)) {
        return;
    }

    const float sichtbarPunkt =
        sanft((f.hs.zielAnteil - 0.55f) / 0.35f) * ((!f.zuschauerSicht || f.hatVollZuschauer) && f.hw.laedtNach ? 0.0f : 1.0f);
    if (sichtbarPunkt <= 0.01f) return;

    const float empPunktDeck = f.empAktiv ? (f.empAussetzer ? 0.14f : (0.65f + 0.35f * (1.0f - f.empStaerke))) : 1.0f;
    const float rx = f.mx + f.empZitterX;
    const float ry = f.my + f.empZitterY;
    const Color hell = mitDeckkraft(Color{255, 40, 30, 255}, sichtbarPunkt * empPunktDeck);
    if (sichtWaffe.optik == OptikArt::Holo) {
        // Ammar, 24.11.2026, mit einem Bild als Vorlage: „Mach das Bild auch so bitte und verkleinere es
        // deutlich vom jetzigen Stand“. Der Kreis ist unten links und rechts offen, dazwischen sitzt ein
        // kurzer Bogen mit dem unteren Strich; in der Mitte der Zielpunkt und ein zweiter Punkt darunter.
        // Halbmesser HOLO_RADIUS statt 20: Der Kreis mit seinen Strichen passt so in das neue flache Fenster.
        // (raylib misst Winkel ab „rechts“ im Uhrzeigersinn: 90 Grad ist unten.)
        constexpr float HOLO_RADIUS = 10.0f;
        const float r = HOLO_RADIUS * f.m;
        const float dicke = std::max(1.5f, 0.11f * r);
        const Vector2 mitte{rx, ry};
        if (f.empAktiv && !f.empAussetzer) {
            const Color geist = mitDeckkraft(Color{70, 225, 255, 255}, sichtbarPunkt * 0.45f * f.empStaerke);
            f.anzeige.zeichneRingAA(Vector2{rx - f.empZitterX * 1.5f, ry}, r - 0.5f * dicke, r + 0.5f * dicke, 125.0f, 415.0f, geist);
        }
        f.anzeige.zeichneRingAA(mitte, r - 0.5f * dicke, r + 0.5f * dicke, 125.0f, 415.0f, hell);
        f.anzeige.zeichneRingAA(mitte, r - 0.5f * dicke, r + 0.5f * dicke, 77.0f, 103.0f, hell);
        for (int i = 0; i < 4; ++i) { // vier kurze Striche am Kreis
            const float wx = i == 0 ? 1.0f : (i == 1 ? -1.0f : 0.0f), wy = i == 2 ? 1.0f : (i == 3 ? -1.0f : 0.0f);
            f.anzeige.zeichneLinieAA(Vector2{rx + wx * r, ry + wy * r}, Vector2{rx + wx * 1.24f * r, ry + wy * 1.24f * r},
                                     dicke, hell);
        }
        const float punkt = std::max(1.2f, 0.07f * r);
        f.anzeige.zeichneKreisAA(mitte, punkt, hell);
        // Bei kleinen Auflösungen (1920 x 1080) flössen die zwei Punkte sonst ineinander.
        f.anzeige.zeichneKreisAA(Vector2{rx, ry + std::max(0.31f * r, 2.0f * punkt + 1.6f)}, punkt, hell);
    } else {
        // Ammar, 22.11.2026: Der Punkt war viel zu dick (Halbmesser 3,4 plus Schein 7) und verdeckte auf
        // Entfernung das Ziel. Jetzt ein kleiner, scharfer Punkt ohne Schein (der Schein ließ ihn blass wirken).
        // So klein wird ein Kreis nur lückenhaft gezeichnet (er sah durchsichtig aus); deshalb ein voll
        // deckendes Quadrat, genau auf die Bildpunkte gelegt (Ammar: „ein kleines bisschen dicker“; bei
        // 2560 x 1440 jetzt 4 x 4 statt 3 x 3 Punkte).
        const float d = std::max(3.0f, std::round(3.0f * f.m));
        if (f.empAktiv && !f.empAussetzer) {
            DrawRectangleRec(Rectangle{std::floor(rx - f.empZitterX * 1.6f - 0.5f * d), std::floor(ry - 0.5f * d), d, d},
                             mitDeckkraft(Color{70, 225, 255, 255}, sichtbarPunkt * 0.55f * f.empStaerke));
        }
        DrawRectangleRec(Rectangle{std::floor(rx - 0.5f * d), std::floor(ry - 0.5f * d), d, d}, hell);
    }
}

// --- Schadenszahlen (im Schießstand immer, im Wellen-Modus wenn in den Einstellungen an) ---
void zeichneSchadenszahlen(const HudFrame& f) {
    if (!f.schiessstand && !(f.e && f.e->schadenszahlen)) return;

    for (const SchadenZahl& zahl : f.z.anzeige.zahlen) {
        float bx = 0.0f, by = 0.0f;
        if (!projiziere(f.kamera, f.seitenverhaeltnis, zahl.ort + Vec3{0.0f, 0.15f + 0.5f * zahl.alter, 0.0f}, &bx, &by)) {
            continue;
        }
        const float deckkraft = 1.0f - sanft((zahl.alter - 0.7f) / 0.4f);
        const float groesse = (zahl.kill ? 1.25f : 1.0f) * f.mittel * (1.0f + 0.35f * (1.0f - sanft(zahl.alter / 0.12f)));
        const std::string inhalt = schadenText(zahl.schaden);
        const Color farbe = zahl.brand ? BRANDFARBE : (zahl.kill ? ROT : (zahl.kopf ? f.gelb : WEISS));
        // Zahlen an verschiedenen Zielen leicht versetzen, damit sie sich in der Ferne nicht überdecken.
        const float stufe = static_cast<float>((zahl.ziel < 0 ? 0 : zahl.ziel) % 4);
        f.anzeige.text(inhalt, bx * static_cast<float>(f.breite) - 0.5f * f.anzeige.textBreite(inhalt, groesse),
                       by * static_cast<float>(f.hoehe) - groesse * (1.0f + 0.9f * stufe), groesse,
                       mitDeckkraft(farbe, deckkraft));
    }
}

// --- Rotes Aufblitzen und roter Rand bei Schaden und wenig Gesundheit ---
void zeichneSchadensRand(const HudFrame& f) {
    const float verlust = 1.0f - f.hs.gesundheit / std::max(f.hs.gesundheitMax, 1.0f);
    const float rotRand =
        std::clamp((verlust - 0.25f) * 0.9f, 0.0f, 0.6f) + (f.zuschauerHud ? 0.0f : 0.30f * f.z.anzeige.schadenBlitz);
    if (rotRand <= 0.01f || !f.hudAktiv || f.hs.tot) return;

    const Color aussen = mitDeckkraft(Color{190, 0, 0, 255}, rotRand);
    const Color innen = Color{190, 0, 0, 0};
    const int dicke = static_cast<int>(0.20f * static_cast<float>(f.hoehe));
    DrawRectangleGradientV(0, 0, f.breite, dicke, aussen, innen);
    DrawRectangleGradientV(0, f.hoehe - dicke, f.breite, dicke, innen, aussen);
    DrawRectangleGradientH(0, 0, dicke, f.hoehe, aussen, innen);
    DrawRectangleGradientH(f.breite - dicke, 0, dicke, f.hoehe, innen, aussen);
}

// --- Schadensrichtung & Entdeckt-Marken (fallen unter EMP aus) ---
void zeichneSchadensUndEntdecktBogen(const HudFrame& f) {
    if (f.empAktiv) return;

    for (const SchadenRichtung& schaden : f.z.anzeige.schaden) {
        const float d = winkelUnterschied(f.kameraGier, schaden.gier); // plus = der Schütze steht links
        // Bildschirm: oben = vor mir, links = links von mir. raylib misst Winkel ab "rechts" im Uhrzeigersinn.
        const float bildWinkel = std::atan2(-std::cos(d), -std::sin(d)) * 180.0f / PI;
        const float deckkraft = 0.85f * (1.0f - sanft(schaden.alter / 1.2f));
        const float radius = 0.17f * static_cast<float>(f.hoehe);
        f.anzeige.zeichneRingAA(Vector2{f.mx, f.my}, radius, radius + 14.0f * f.m, bildWinkel - 16.0f, bildWinkel + 16.0f,
                                mitDeckkraft(ROT, deckkraft));
    }

    // --- Entdeckt (M3): gelbe Marke in Richtung des Gegners, der dich gerade bemerkt hat ---
    for (const SchadenRichtung& marke : f.z.anzeige.entdeckt) {
        const float d = winkelUnterschied(f.kameraGier, marke.gier);
        const float bildWinkel = std::atan2(-std::cos(d), -std::sin(d)) * 180.0f / PI;
        const float deckkraft = 0.9f * (1.0f - sanft((marke.alter - 0.8f) / 0.7f));
        const float radius = 0.21f * static_cast<float>(f.hoehe);
        f.anzeige.zeichneRingAA(Vector2{f.mx, f.my}, radius, radius + 9.0f * f.m, bildWinkel - 9.0f, bildWinkel + 9.0f,
                                mitDeckkraft(f.gelb, deckkraft));
    }
}

// --- Granatwarnung (M3): eine Gegnergranate liegt in der Nähe ----------------------
void zeichneGranatWarnung(const HudFrame& f) {
    bool warnung = false;
    for (const Granate& g : f.z.granaten) {
        // Nur Handgranaten der Gegner bekommen die HUD-Warnung – Werfer-Granaten des Grenadiers und Shurikens
        // des Phantoms erkennt man an Klang, Spur und Projektil.
        if (!g.vomGegner || g.art == GRANATE_WERFER || g.art == GRANATE_SHURIKEN || !f.hudAktiv || f.hs.tot) continue;
        const Vec3 d3 = g.ort - f.hs.ort;
        const float entfernung = laenge(d3);
        if (entfernung > 10.0f) continue;
        warnung = true;
        const float d = winkelUnterschied(f.kameraGier, std::atan2(d3.x, d3.z));
        const float bild = std::atan2(-std::cos(d), -std::sin(d));
        const float r = 0.26f * static_cast<float>(f.hoehe);
        const Vector2 p{f.mx + std::cos(bild) * r, f.my + std::sin(bild) * r};
        const float blinken = 0.65f + 0.35f * std::sin(static_cast<float>(f.spielzeit) * 18.0f);
        f.anzeige.zeichneKreisAA(p, 17.0f * f.m, mitDeckkraft(Color{40, 20, 10, 200}, blinken));
        f.anzeige.zeichneRingAA(p, 15.0f * f.m, 18.0f * f.m, 0.0f, 360.0f, mitDeckkraft(ROT, blinken));
        f.anzeige.text("!", p.x - 0.5f * f.anzeige.textBreite("!", f.mittel), p.y - 0.55f * f.mittel, f.mittel,
                       mitDeckkraft(f.gelb, blinken));
    }
    if (warnung) {
        const std::string t = Tw("Granate!");
        f.anzeige.text(t, f.mx - 0.5f * f.anzeige.textBreite(t, f.mittel), f.my - 120.0f * f.m, f.mittel, ROT);
    }
}

// --- Letzte 3 Gegner: kleine, klare Pfeilindikation (im Bild über dem Gegner, außerhalb am Ring; im Hardcore & während Kommandant VEX ausgeblendet) ---
void zeichneLetzteDreiGegner(const HudFrame& f) {
    const bool vexAnkuendigungAktiv =
        f.zusatz.vexAnkuendigungSeit >= 0.0f && f.zusatz.vexAnkuendigungSeit < 5.0f &&
        !(f.zusatz.vexBesiegtSeit >= 0.0f && f.zusatz.vexBesiegtSeit < f.zusatz.vexAnkuendigungSeit);
    if (f.hc || !f.hudAktiv || f.hs.tot || f.zusatz.scoreboardOffen || f.z.vex.aktiv || f.z.vex.landungAktiv ||
        vexAnkuendigungAktiv || f.z.wellen.phase != WellenPhase::Kampf || f.z.wellen.uebrig <= 0 || f.z.wellen.uebrig > 3) {
        return;
    }

    int lebende = 0;
    bool vexLebt = false;
    for (const SoldatZustand& g : f.z.soldaten) {
        if (!g.lebt || g.puppe) continue;
        if (g.typ == GegnerTyp::KommandantVex) {
            vexLebt = true;
            break;
        }
        ++lebende;
    }
    if (vexLebt || lebende <= 0 || lebende > 3) return;

    const Mat4 camMat = kameraLage(f.kamera);
    const Vec3 camRechts{camMat.m[0], camMat.m[1], camMat.m[2]};
    const Vec3 camOben{camMat.m[4], camMat.m[5], camMat.m[6]};
    const Vec3 camVorn{camMat.m[8], camMat.m[9], camMat.m[10]};
    const float halb = std::tan(gradZuBogen(f.kamera.sichtfeldGrad) * 0.5f);
    const float aspekt = std::max(f.seitenverhaeltnis, 0.1f);
    const float randMarginX = 64.0f * f.m;
    const float randMarginY = 64.0f * f.m;
    const float rxRing = std::min(0.37f * static_cast<float>(f.breite), 0.43f * static_cast<float>(f.breite) - 70.0f * f.m);
    const float ryRing = 0.35f * static_cast<float>(f.hoehe);
    const Color pfeilFarbe{255, 114, 62, 238};
    const Color pfeilRand{12, 16, 22, 200};
    const Color distFarbe{255, 228, 205, 230};
    const float distG = std::max(13.0f, std::round(0.74f * f.klein));

    for (const SoldatZustand& g : f.z.soldaten) {
        if (!g.lebt || g.puppe) continue;
        const float kopfY = g.typ == GegnerTyp::KommandantVex
                                ? (2.22f * std::max(1.0f, g.figur.fuelle))
                                : (g.typ == GegnerTyp::Juggernaut ? 2.26f
                                : (g.typ == GegnerTyp::Pyromane ? 2.18f : 2.08f));
        const Vec3 zielOrt = g.figur.pos + Vec3{0.0f, kopfY, 0.0f};
        const float entf = laenge(g.figur.pos - f.hs.ort);
        const std::string entfText = std::to_string(static_cast<int>(std::lround(entf))) + "m";
        const Vec3 d = zielOrt - f.kamera.auge;
        const float rx = skalar(d, camRechts);
        const float ry = skalar(d, camOben);
        const float rz = skalar(d, camVorn);

        bool imBild = false;
        float sx = 0.0f, sy = 0.0f;
        if (rz > 0.1f) {
            const float nx = rx / (rz * halb * aspekt);
            const float ny = ry / (rz * halb);
            sx = (0.5f + 0.5f * nx) * static_cast<float>(f.breite);
            sy = (0.5f - 0.5f * ny) * static_cast<float>(f.hoehe);
            if (sx >= randMarginX && sx <= static_cast<float>(f.breite) - randMarginX &&
                sy >= randMarginY && sy <= static_cast<float>(f.hoehe) - randMarginY) {
                imBild = true;
            }
        }

        if (imBild) {
            // Im Sichtfeld: kleiner Pfeil nach unten über dem Gegner (auch durch Wände sichtbar) + Entfernung.
            const float mitteAbst = std::hypot(sx - f.mx, sy - f.my);
            const float deck = std::clamp((mitteAbst - 18.0f * f.m) / (48.0f * f.m), 0.30f, 1.0f);
            const float halbB = 6.5f * f.m;
            const float hPfeil = 9.0f * f.m;
            const float tipY = sy - 6.0f * f.m;
            f.anzeige.zeichneDreieckAA(Vector2{sx, tipY + 2.0f * f.m},
                                       Vector2{sx - halbB - 2.0f * f.m, tipY - hPfeil - 1.5f * f.m},
                                       Vector2{sx + halbB + 2.0f * f.m, tipY - hPfeil - 1.5f * f.m},
                                       mitDeckkraft(pfeilRand, deck));
            f.anzeige.zeichneDreieckAA(Vector2{sx, tipY},
                                       Vector2{sx - halbB, tipY - hPfeil},
                                       Vector2{sx + halbB, tipY - hPfeil},
                                       mitDeckkraft(pfeilFarbe, deck));
            const float tb = f.anzeige.textBreite(entfText, distG);
            f.anzeige.text(entfText, sx - 0.5f * tb, tipY - hPfeil - distG - 3.0f * f.m, distG, mitDeckkraft(distFarbe, deck));
        } else {
            // Außerhalb des Sichtfelds (links, rechts, oben, unten, hinter der Kamera):
            // Scharfer Richtungspfeil auf einem elliptischen HUD-Ring.
            float dirX = 0.0f, dirY = 1.0f;
            if (rz > 0.05f) {
                dirX = rx / (rz * halb * aspekt);
                dirY = -ry / (rz * halb);
            } else {
                dirX = rx / aspekt;
                dirY = -ry;
                if (std::hypot(dirX, dirY) < 0.25f * std::fabs(rz)) {
                    dirY = std::max(dirY, 0.35f * std::fabs(rz));
                }
            }
            const float len = std::hypot(dirX, dirY);
            if (len > 1.0e-4f) {
                dirX /= len;
                dirY /= len;
            } else {
                dirX = 0.0f;
                dirY = 1.0f;
            }
            const Vector2 pos{f.mx + dirX * rxRing, f.my + dirY * ryRing};
            const Vector2 fwd{dirX, dirY};
            const Vector2 perp{-dirY, dirX};
            const float lVorn = 11.5f * f.m;
            const float lHinten = 6.5f * f.m;
            const float halbB = 7.5f * f.m;
            const Vector2 tipS{pos.x + fwd.x * (lVorn + 2.2f * f.m), pos.y + fwd.y * (lVorn + 2.2f * f.m)};
            const Vector2 lS{pos.x - fwd.x * (lHinten + 1.6f * f.m) + perp.x * (halbB + 2.2f * f.m),
                             pos.y - fwd.y * (lHinten + 1.6f * f.m) + perp.y * (halbB + 2.2f * f.m)};
            const Vector2 rS{pos.x - fwd.x * (lHinten + 1.6f * f.m) - perp.x * (halbB + 2.2f * f.m),
                             pos.y - fwd.y * (lHinten + 1.6f * f.m) - perp.y * (halbB + 2.2f * f.m)};
            f.anzeige.zeichneDreieckAA(tipS, lS, rS, pfeilRand);
            const Vector2 tip{pos.x + fwd.x * lVorn, pos.y + fwd.y * lVorn};
            const Vector2 lP{pos.x - fwd.x * lHinten + perp.x * halbB, pos.y - fwd.y * lHinten + perp.y * halbB};
            const Vector2 rP{pos.x - fwd.x * lHinten - perp.x * halbB, pos.y - fwd.y * lHinten - perp.y * halbB};
            f.anzeige.zeichneDreieckAA(tip, lP, rP, pfeilFarbe);
            const float tb = f.anzeige.textBreite(entfText, distG);
            const Vector2 txtPos{pos.x - fwd.x * (21.0f * f.m), pos.y - fwd.y * (21.0f * f.m)};
            f.anzeige.text(entfText, txtPos.x - 0.5f * tb, txtPos.y - 0.5f * distG, distG, distFarbe);
        }
    }
}

// --- Fadenkreuz: Form, Farbe, Größe, Lücke, Mittelpunkt, statisch oder dynamisch (M5d, Schritt 15.5; im Hardcore aus) ---
void zeichneFadenkreuz(const HudFrame& f) {
    const float fkZiel = f.hs.zielAnteil;
    const float fkSprint = f.hs.sprintAnteil;
    const float fkStreuung =
        (f.zuschauerSicht && !f.hatVollZuschauer) ? 1.6f : (f.hs.messerAusgeruestet ? 1.1f : f.hw.streuungGrad);
    const float sichtbar = (1.0f - sanft(fkZiel * 1.7f)) * (1.0f - 0.75f * sanft(fkSprint)) *
                           ((!f.zuschauerSicht || f.hatVollZuschauer) && f.hw.laedtNach ? 0.45f : 1.0f) *
                           ((!f.zuschauerSicht || f.hatVollZuschauer) && (f.hs.klettert || f.hs.moerserZielt) ? 0.0f : 1.0f) *
                           (1.0f - f.optikBild);
    if (f.hc || sichtbar <= 0.02f) return;

    const int fkForm = f.e ? f.e->fadenkreuzForm : FADENKREUZ_KREUZ;
    const int fkFarbe = f.e ? f.e->fadenkreuzFarbe : 0;
    const float fkGroesse = f.e ? f.e->fadenkreuzGroesse : 1.0f;
    const float fkLuecke = f.e ? f.e->fadenkreuzLuecke : 1.0f;
    const bool fkPunkt = f.e ? f.e->fadenkreuzPunkt : true;
    const bool fkDynamisch = f.e ? f.e->fadenkreuzDynamisch : true;
    const bool fkUmriss = f.e ? f.e->fadenkreuzUmriss : true;
    const float fkUmrissDicke = fkUmriss ? (f.e ? std::clamp(f.e->fadenkreuzUmrissDicke, 0.5f, 3.0f) : 1.0f) : 0.0f;
    const unsigned int hex = fadenkreuzFarbeRgb(fkFarbe);
    const Color grundFarbe = hexFarbe(hex);
    const float halbesSichtfeld = std::tan(gradZuBogen(std::max(f.sichtfeldGrad, 1.0f)) * 0.5f);
    const float basisLuecke =
        fkDynamisch ? std::max(5.0f * f.m, std::tan(gradZuBogen(fkStreuung)) / halbesSichtfeld * f.my) : 6.0f * f.m;
    const float luecke = basisLuecke * fkLuecke;
    const float laenge = 11.0f * f.m * fkGroesse;
    const float dicke = std::max(2.0f, std::round(2.2f * f.m * (0.65f + 0.35f * fkGroesse)));
    const float fkSichtbar = sichtbar * (f.empAussetzer ? 0.28f : (f.empAktiv ? 0.85f : 1.0f));
    const Color fkTint =
        f.empAktiv
            ? Color{static_cast<unsigned char>(mische(static_cast<float>(grundFarbe.r), 85.0f, 0.45f * f.empStaerke)),
                    static_cast<unsigned char>(mische(static_cast<float>(grundFarbe.g), 232.0f, 0.45f * f.empStaerke)),
                    static_cast<unsigned char>(mische(static_cast<float>(grundFarbe.b), 255.0f, 0.45f * f.empStaerke)),
                    255}
            : grundFarbe;
    const Color farbe = mitDeckkraft(fkTint, 0.9f * fkSichtbar);
    const Color dunkel = mitDeckkraft(SCHATTEN, 0.7f * fkSichtbar);
    const float fkx = f.mx + f.empZitterX;
    const float fky = f.my + f.empZitterY;
    auto balken = [&](float x, float y, float b, float h) {
        if (fkUmrissDicke > 0.0f) {
            DrawRectangleRec(
                Rectangle{x - fkUmrissDicke, y - fkUmrissDicke, b + 2.0f * fkUmrissDicke, h + 2.0f * fkUmrissDicke},
                dunkel);
        }
        DrawRectangleRec(Rectangle{x, y, b, h}, farbe);
    };
    if (fkForm == FADENKREUZ_KREUZ || fkForm == FADENKREUZ_TFORM) {
        balken(fkx - luecke - laenge, fky - 0.5f * dicke, laenge, dicke);
        balken(fkx + luecke, fky - 0.5f * dicke, laenge, dicke);
        if (fkForm == FADENKREUZ_KREUZ) balken(fkx - 0.5f * dicke, fky - luecke - laenge, dicke, laenge);
        balken(fkx - 0.5f * dicke, fky + luecke, dicke, laenge);
        if (fkPunkt) balken(fkx - 0.5f * dicke, fky - 0.5f * dicke, dicke, dicke);
    } else if (fkForm == FADENKREUZ_PUNKT) {
        const float punkt = std::max(3.0f, std::round(3.2f * f.m * fkGroesse));
        balken(fkx - 0.5f * punkt, fky - 0.5f * punkt, punkt, punkt);
    } else if (fkForm == FADENKREUZ_KREIS) {
        const float r = std::max(4.0f * f.m, luecke + 0.35f * laenge);
        if (fkUmrissDicke > 0.0f) {
            f.anzeige.zeichneRingAA(Vector2{fkx, fky}, std::max(0.5f, r - 0.5f * dicke - fkUmrissDicke),
                                    r + 0.5f * dicke + fkUmrissDicke, 0.0f, 360.0f, dunkel);
        }
        f.anzeige.zeichneRingAA(Vector2{fkx, fky}, std::max(0.5f, r - 0.5f * dicke), r + 0.5f * dicke, 0.0f, 360.0f, farbe);
        if (fkPunkt) balken(fkx - 0.5f * dicke, fky - 0.5f * dicke, dicke, dicke);
    }
}

// --- Hauchdünner Fortschrittsring am Fadenkreuz (Nachladen, Platte, Aufheben; im Hardcore nur Aufheben) ---
void zeichneFortschrittsring(const HudFrame& f) {
    if ((f.z.spieler.tot && !(f.zuschauerSicht && f.hatVollZuschauer)) || f.hs.tot ||
        (f.e && !f.e->fortschrittsring) || f.optikBild >= 0.5f) {
        return;
    }

    float anteilRing = 0.0f;
    Color ringFarbe = WEISS;
    if (f.hs.hebeAufAnteil > 0.01f) {
        anteilRing = std::clamp(f.hs.hebeAufAnteil, 0.0f, 1.0f);
        ringFarbe = Color{90, 220, 255, 240};
    } else if (!f.hc && f.hs.plattenAnteil > 0.01f) {
        anteilRing = std::clamp(f.hs.plattenAnteil, 0.0f, 1.0f);
        ringFarbe = mitDeckkraft(PANZERFARBE, 0.94f);
    } else if (!f.hc && f.hw.laedtNach && f.hw.nachladeAnteil > 0.01f && !f.hs.ksJuggernaut.anzugAktiv) {
        anteilRing = std::clamp(f.hw.nachladeAnteil, 0.0f, 1.0f);
        ringFarbe = mitDeckkraft(WEISS, 0.94f);
    }
    if (anteilRing <= 0.01f) return;

    const float rInnen = 21.0f * f.m;
    const float rAussen = 23.6f * f.m;
    f.anzeige.zeichneRingAA(Vector2{f.mx, f.my}, rInnen - 1.2f * f.m, rAussen + 1.2f * f.m, 0.0f, 360.0f,
                            Color{0, 0, 0, 135}, 0.9f * f.m);
    f.anzeige.zeichneRingAA(Vector2{f.mx, f.my}, rInnen, rAussen, -90.0f, -90.0f + 360.0f * anteilRing, ringFarbe);
}

// --- Hitmarker: kompakt, fein und sauber (weiß Treffer, gelb Kopf, blau Panzerung, rot Kill) ---
void zeichneHitmarker(const HudFrame& f) {
    const AnzeigeZustand& a = f.z.anzeige;
    if (f.z.spieler.tot || (f.e && !f.e->hitmarkerAn) || a.trefferMarke <= 0.0f) return;

    const float t = a.trefferMarke;
    const float deckkraft = std::min(1.0f, t * 2.0f);
    const float innen = (a.trefferMarkeKill ? 5.0f + 2.0f * t : 4.5f + 1.5f * t) * f.m;
    const float laenge = (a.trefferMarkeKill ? 8.5f : (a.trefferMarkeKopf ? 7.0f : 6.0f)) * f.m;
    const float dicke = (a.trefferMarkeKill ? 1.9f : 1.6f) * f.m;
    // M5a: blau bei Treffern auf Panzerung oder Helm (die Kugel richtet dort weniger aus).
    const Color grund = a.trefferMarkeKill ? ROT : (a.trefferMarkePanzer ? PANZERFARBE : (a.trefferMarkeKopf ? f.gelb : WEISS));
    const Color farbe = mitDeckkraft(grund, deckkraft);
    const Color dunkel = mitDeckkraft(Color{0, 0, 0, 115}, deckkraft);
    const float schattenDicke = dicke + 1.2f * f.m;
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f;
        const Vector2 von{f.mx + sx * innen, f.my + sy * innen};
        const Vector2 bis{f.mx + sx * (innen + laenge), f.my + sy * (innen + laenge)};
        f.anzeige.zeichneLinieAA(von, bis, dicke, farbe, schattenDicke, dunkel);
        // Kopfschuss (und Kopfschuss-Kill): feiner zweiter Außenstrich statt riesiger Balken.
        if (a.trefferMarkeKopf) {
            const float luecke = innen + laenge + 2.4f * f.m;
            const float kurz = 3.0f * f.m;
            const Vector2 v2{f.mx + sx * luecke, f.my + sy * luecke};
            const Vector2 b2{f.mx + sx * (luecke + kurz), f.my + sy * (luecke + kurz)};
            f.anzeige.zeichneLinieAA(v2, b2, dicke, farbe, schattenDicke, dunkel);
        }
    }
}

} // namespace

void zeichneHudKampf(const HudFrame& f) {
    zeichneZielfernrohr(f);
    zeichneSniperAtem(f);
    zeichneRotpunktUndHolo(f);
    zeichneSchadenszahlen(f);
    zeichneSchadensRand(f);
    zeichneSchadensUndEntdecktBogen(f);
    zeichneGranatWarnung(f);
    zeichneLetzteDreiGegner(f);
    if (!f.z.spieler.tot || f.zuschauerSicht) {
        zeichneFadenkreuz(f);
        zeichneFortschrittsring(f);
        zeichneHitmarker(f);
    }
}

} // namespace milly::hud_intern
