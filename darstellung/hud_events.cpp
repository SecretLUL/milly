// Track B (Events & Killstreaks): 2D-HUD für Spezial-Wellen-Banner, Mid-Wave Mini-Aufträge
// (HVT + Nachschub-Kiste inkl. 3D-Markierung & Randpfeil), seltene Beute-Hinweise & Buff-Timer,
// Killstreak-Leiste ([4] UAV, [5] Mörser, [6] Overdrive) und UAV-Radar/Wallhack-Rauten.
#include "darstellung/hud_extras.h"

#include "darstellung/symbole.h"
#include "darstellung/szene_extras.h"
#include "darstellung/text.h"
#include "kern/mathe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly {

namespace {

struct SpezialInfo {
    const char* symbol = "event_stromausfall";
    std::string name;
    std::string untertitel;
    std::string kurz;
    int xpProzent = 25;
    Color akzent{255, 72, 58, 255};
};

SpezialInfo spezialInfos(SpezialWelle w, const Werte* werte) {
    const SpezialWellenWerte def{};
    const SpezialWellenWerte& sw = werte ? werte->spezialWellen : def;
    SpezialInfo info;
    switch (w) {
    case SpezialWelle::Stromausfall:
        info.symbol = "event_stromausfall";
        info.xpProzent = static_cast<int>(std::lround(sw.stromausfallXpBonus * 100.0f));
        info.name = T("events.stromausfall_name", "Stromausfall");
        info.untertitel = Tf("events.stromausfall_untertitel",
                             "Dunkelheit auf dem Gelände – Taschenlampe & Notlicht aktiv (+{0} % XP)",
                             {std::to_string(info.xpProzent)});
        info.kurz = T("events.stromausfall_kurz", "Eingeschränkte Sicht · Notbeleuchtung");
        info.akzent = Color{255, 68, 56, 255};
        break;
    case SpezialWelle::Ueberfall:
        info.symbol = "event_ueberfall";
        info.xpProzent = static_cast<int>(std::lround(sw.ueberfallXpBonus * 100.0f));
        info.name = T("events.ueberfall_name", "Überfall");
        info.untertitel = Tf("events.ueberfall_untertitel",
                             "Schnelle Sturmtruppen greifen in hoher Taktung an (+{0} % XP)",
                             {std::to_string(info.xpProzent)});
        info.kurz = T("events.ueberfall_kurz", "Schnelle Wellen · Mehr Stürmer");
        info.akzent = Color{255, 152, 52, 255};
        break;
    case SpezialWelle::JuggernautEinsatz:
        info.symbol = "event_juggernaut";
        info.xpProzent = static_cast<int>(std::lround(sw.juggernautXpBonus * 100.0f));
        info.name = T("events.juggernaut_name", "Juggernaut-Einsatz");
        info.untertitel = Tf("events.juggernaut_untertitel",
                             "Schwere Juggernaut-Einheiten rücken vor (+{0} % XP)",
                             {std::to_string(info.xpProzent)});
        info.kurz = T("events.juggernaut_kurz", "Schwere Panzerung · Hohe Belohnung");
        info.akzent = Color{255, 206, 62, 255};
        break;
    case SpezialWelle::Keine:
        break;
    }
    return info;
}

Color seltenheitFarbe(BeuteSeltenheit s, int art) {
    if (art == BEUTE_LEIHWAFFE || s == BeuteSeltenheit::Legendaer) return Color{255, 204, 52, 255};
    if (art == BEUTE_BUFF_SCHADEN) return Color{230, 96, 255, 255};
    if (s == BeuteSeltenheit::Episch) return Color{190, 112, 255, 255};
    return Color{86, 198, 255, 255};
}

std::string seltenheitName(BeuteSeltenheit s, int art) {
    if (art == BEUTE_LEIHWAFFE || s == BeuteSeltenheit::Legendaer) return T("events.beute_legendaer", "Legendär");
    if (s == BeuteSeltenheit::Episch) return T("events.beute_episch", "Episch");
    return T("events.beute_selten", "Selten");
}

void zeichneWeltMarkierung(const HudKontext& ctx, Vec3 weltOrt, const char* symbolName, const std::string& label,
                           Color farbe, float puls, bool dezent = false) {
    const float seitenverh = static_cast<float>(ctx.breite) / std::max(static_cast<float>(ctx.hoehe), 1.0f);
    const float dist = laenge(weltOrt - ctx.kamera.auge);
    const std::string distText = std::to_string(static_cast<int>(std::lround(dist))) + " m";

    float px = 0.0f, py = 0.0f;
    const bool vorn = projiziere(ctx.kamera, seitenverh, weltOrt, &px, &py);
    const float rand = (dezent ? 54.0f : 46.0f) * ctx.m;
    const float sx = px * static_cast<float>(ctx.breite);
    const float sy = py * static_cast<float>(ctx.hoehe);
    const bool imBild = vorn && sx >= rand && sx <= static_cast<float>(ctx.breite) - rand && sy >= rand &&
                        sy <= static_cast<float>(ctx.hoehe) - rand;

    Symbole& sym = symbole();
    const float symH = std::round((dezent ? 16.0f : 24.0f) * ctx.m);

    if (imBild) {
        if (dezent) {
            // Dezente, ziel-freundliche HVT-Markierung: blendet nahe der Bildmitte / beim Zielen sanft ab,
            // damit der Kopf des Ziels niemals verdeckt wird; Label sitzt sauber ÜBER dem kleinen Marker.
            const float mx = 0.5f * static_cast<float>(ctx.breite);
            const float my = 0.5f * static_cast<float>(ctx.hoehe);
            const float mitteAbst = std::hypot(sx - mx, sy - my);
            float deck = std::clamp((mitteAbst - 26.0f * ctx.m) / (78.0f * ctx.m), 0.24f, 0.88f);
            if (ctx.z.spieler.zielAnteil > 0.25f) {
                const float adsFade = std::clamp((mitteAbst - 48.0f * ctx.m) / (110.0f * ctx.m), 0.18f, 1.0f);
                deck *= adsFade;
            }
            const float r = 9.0f * ctx.m;
            const Color linienFarbe = mitDeckkraft(farbe, deck * (0.86f + 0.14f * puls));
            const float d = std::max(1.2f, 1.35f * ctx.m);
            const Vector2 oben{sx, sy - r};
            const Vector2 rechts{sx + r, sy};
            const Vector2 unten{sx, sy + r};
            const Vector2 links{sx - r, sy};
            ctx.anzeige.zeichneLinieAA(oben, rechts, d, linienFarbe);
            ctx.anzeige.zeichneLinieAA(rechts, unten, d, linienFarbe);
            ctx.anzeige.zeichneLinieAA(unten, links, d, linienFarbe);
            ctx.anzeige.zeichneLinieAA(links, oben, d, linienFarbe);
            sym.zeichneMitte(symbolName, sx, sy, symH * 0.82f, mitDeckkraft(farbe, deck));

            const float g = std::max(12.0f, std::round(0.66f * ctx.klein));
            const std::string zeile = label + " · " + distText;
            const float tw = ctx.anzeige.textBreite(zeile, g);
            const float boxH = g + 5.0f * ctx.m;
            const float boxY = sy - r - boxH - 4.0f * ctx.m;
            DrawRectangleRec(Rectangle{sx - 0.5f * tw - 6.0f * ctx.m, boxY, tw + 12.0f * ctx.m, boxH},
                             mitDeckkraft(Color{8, 12, 18, 145}, deck));
            ctx.anzeige.text(zeile, sx - 0.5f * tw, boxY + 2.5f * ctx.m, g,
                             mitDeckkraft(Color{240, 218, 152, 255}, deck));
        } else {
            // Pulsierender Rauten-Rahmen + Symbol + Label + Distanz
            const float r = 18.0f * ctx.m * (0.94f + 0.08f * puls);
            const Vector2 oben{sx, sy - r};
            const Vector2 rechts{sx + r, sy};
            const Vector2 unten{sx, sy + r};
            const Vector2 links{sx - r, sy};
            const float d = std::max(2.0f, 2.2f * ctx.m);
            ctx.anzeige.zeichneLinieAA(oben, rechts, d, farbe);
            ctx.anzeige.zeichneLinieAA(rechts, unten, d, farbe);
            ctx.anzeige.zeichneLinieAA(unten, links, d, farbe);
            ctx.anzeige.zeichneLinieAA(links, oben, d, farbe);
            sym.zeichneMitte(symbolName, sx, sy, symH * 0.85f, farbe);

            const float g = 0.78f * ctx.klein;
            const std::string zeile = label + " · " + distText;
            const float tw = ctx.anzeige.textBreite(zeile, g);
            DrawRectangleRec(Rectangle{sx - 0.5f * tw - 7.0f * ctx.m, sy + r + 4.0f * ctx.m, tw + 14.0f * ctx.m, g + 6.0f * ctx.m},
                             Color{8, 12, 18, 190});
            ctx.anzeige.text(zeile, sx - 0.5f * tw, sy + r + 7.0f * ctx.m, g, farbe);
        }
    } else {
        // Offscreen-Richtungspfeil am Bildschirmrand
        const float mx = 0.5f * static_cast<float>(ctx.breite);
        const float my = 0.5f * static_cast<float>(ctx.hoehe);
        float dx = sx - mx;
        float dy = sy - my;
        if (!vorn) {
            dx = -dx;
            dy = -dy;
        }
        const float len = std::hypot(dx, dy);
        if (len < 1.0e-3f) {
            dx = 0.0f;
            dy = -1.0f;
        } else {
            dx /= len;
            dy /= len;
        }
        const float limX = mx - rand;
        const float limY = my - rand;
        const float scaleX = std::fabs(dx) > 1.0e-4f ? limX / std::fabs(dx) : 1.0e9f;
        const float scaleY = std::fabs(dy) > 1.0e-4f ? limY / std::fabs(dy) : 1.0e9f;
        const float tRand = std::min(scaleX, scaleY);
        const float ex = mx + dx * tRand;
        const float ey = my + dy * tRand;

        const float spitzeLen = (dezent ? 10.5f : 15.0f) * ctx.m;
        const float basisLen = (dezent ? 4.0f : 6.0f) * ctx.m;
        const float basisBreit = (dezent ? 6.0f : 9.0f) * ctx.m;
        const float iconVersatz = (dezent ? 13.0f : 16.0f) * ctx.m;
        const float deck = dezent ? 0.78f : 0.92f;

        const Vector2 spitze{ex + dx * spitzeLen, ey + dy * spitzeLen};
        const Vector2 basisA{ex - dx * basisLen - dy * basisBreit, ey - dy * basisLen + dx * basisBreit};
        const Vector2 basisB{ex - dx * basisLen + dy * basisBreit, ey - dy * basisLen - dx * basisBreit};
        ctx.anzeige.zeichneDreieckAA(spitze, basisA, basisB, mitDeckkraft(farbe, deck));
        sym.zeichneMitte(symbolName, ex - dx * iconVersatz, ey - dy * iconVersatz,
                         symH * (dezent ? 0.85f : 0.78f), mitDeckkraft(farbe, deck));
        const float g = (dezent ? 0.64f : 0.72f) * ctx.klein;
        const float tw = ctx.anzeige.textBreite(distText, g);
        ctx.anzeige.text(distText, ex - dx * iconVersatz - 0.5f * tw,
                         ey - dy * iconVersatz + (dezent ? 10.5f : 13.0f) * ctx.m, g, mitDeckkraft(farbe, deck));
    }
}

} // namespace

void zeichneHudEvents(const HudKontext& ctx) {
    if (ctx.schiessstand) return;
    const SpielZustand& z = ctx.z;
    const WellenZustand& wz = z.wellen;
    const SpielerZustand& s = z.spieler;
    if (wz.phase == WellenPhase::Aus || wz.phase == WellenPhase::Ende) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float rand = 26.0f * m;
    const float t = static_cast<float>(ctx.spielzeit);
    const float puls = 0.5f + 0.5f * std::sin(t * 5.2f);
    const Color WEISS{245, 245, 245, 255};
    const Color DUNKEL{10, 14, 20, 214};

    // -------------------------------------------------------------------------
    // 0. Dezenter Stromausfall- oder Overdrive-Randglanz
    // -------------------------------------------------------------------------
    if (wz.phase == WellenPhase::Kampf && istStromausfallAktiv(z)) {
        const float staerke = wz.bossStromausfallRest > 0.0f ? 1.0f : std::clamp(wz.seitWellenStart / 1.2f, 0.0f, 1.0f);
        const float rahmen = 10.0f * m;
        const Color c = mitDeckkraft(Color{200, 28, 22, 255}, 0.14f * staerke * (0.65f + 0.35f * puls));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, static_cast<float>(ctx.breite), rahmen}, c);
        DrawRectangleRec(Rectangle{0.0f, static_cast<float>(ctx.hoehe) - rahmen, static_cast<float>(ctx.breite), rahmen}, c);
    }
    if (!s.ausgeblutet && !s.tot && (s.overdriveRest > 0.05f || (s.buffMaske & (1u << 2)) != 0)) {
        const float rahmen = 8.0f * m;
        const Color gold = mitDeckkraft(Color{255, 204, 48, 255}, 0.22f * (0.6f + 0.4f * puls));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, static_cast<float>(ctx.breite), rahmen}, gold);
        DrawRectangleRec(Rectangle{0.0f, static_cast<float>(ctx.hoehe) - rahmen, static_cast<float>(ctx.breite), rahmen}, gold);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, rahmen, static_cast<float>(ctx.hoehe)}, gold);
        DrawRectangleRec(Rectangle{static_cast<float>(ctx.breite) - rahmen, 0.0f, rahmen, static_cast<float>(ctx.hoehe)}, gold);
    }

    // -------------------------------------------------------------------------
    // 1. Spezial-Welle: dramatischer Countdown-Banner (Pause) & kompakter Aktiv-Badge (Kampf)
    // -------------------------------------------------------------------------
    if ((wz.phase == WellenPhase::Pause || wz.phase == WellenPhase::Vorbereitung) &&
        wz.spezialVorschau != SpezialWelle::Keine) {
        const SpezialInfo sp = spezialInfos(wz.spezialVorschau, ctx.zusatz.werte);
        const std::string titel = Tf("events.spezial_ankuendigung", "SPEZIAL-WELLE  ·  {0}", {sp.name});
        const int restSek = std::max(1, static_cast<int>(std::ceil(wz.rest)));
        const std::string countdown =
            Tf("events.spezial_countdown", "Nächste Welle: {0} in {1} s", {sp.name, std::to_string(restSek)});

        const float g1 = 1.02f * ctx.klein;
        const float g2 = 0.82f * ctx.klein;
        const float symH = std::round(32.0f * m);
        const float symB = sym.breite(sp.symbol, symH) + 14.0f * m;
        const float textB = std::max(ctx.anzeige.textBreite(titel, g1), ctx.anzeige.textBreite(sp.untertitel, g2));
        const float rechtsB = ctx.anzeige.textBreite(countdown, g2) + 18.0f * m;
        const float padX = 16.0f * m;
        const float boxB =
            std::min(static_cast<float>(ctx.breite) - 80.0f * m, padX * 2.0f + 5.0f * m + symB + textB + 22.0f * m + rechtsB);
        const float boxH = std::round(62.0f * m);
        const float bx = mx - 0.5f * boxB;
        const float by = ctx.anzeige.obenBelegtBis() + 6.0f * m;

        DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, DUNKEL);
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, sp.akzent);
        DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, std::max(1.2f, 1.4f * m),
                             mitDeckkraft(sp.akzent, 0.50f + 0.35f * puls));

        const float ix = bx + padX + 4.0f * m;
        sym.zeichneMitSchatten(sp.symbol, ix, by + 0.5f * (boxH - symH), symH, sp.akzent);
        const float tx = ix + symB;
        ctx.anzeige.text(titel, tx, by + 9.0f * m, g1, sp.akzent);
        ctx.anzeige.text(sp.untertitel, tx, by + 13.0f * m + g1, g2, mitDeckkraft(WEISS, 0.92f));
        const float cw = ctx.anzeige.textBreite(countdown, g2);
        ctx.anzeige.text(countdown, bx + boxB - padX - cw, by + 0.5f * (boxH - g2), g2, Color{255, 224, 130, 255});
        ctx.anzeige.belegeObenBis(by + boxH + 6.0f * m);
    } else if (wz.phase == WellenPhase::Kampf && wz.spezialAktiv != SpezialWelle::Keine) {
        const SpezialInfo sp = spezialInfos(wz.spezialAktiv, ctx.zusatz.werte);
        const std::string aktivText = Tf("events.spezial_aktiv", "AKTIV: {0}", {sp.name}) + "  ·  +" +
                                      std::to_string(sp.xpProzent) + " % XP";
        const float g = 0.86f * ctx.klein;
        const float symH = std::round(1.12f * g);
        const float padX = 12.0f * m;
        const float pb = padX * 2.0f + 4.0f * m + sym.breite(sp.symbol, symH) + 8.0f * m +
                         ctx.anzeige.textBreite(aktivText, g);
        const float ph = std::round(29.0f * m);
        const float px = mx - 0.5f * pb;
        const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;

        DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{12, 16, 22, 204});
        DrawRectangleRec(Rectangle{px, py, std::max(2.5f, 3.5f * m), ph}, sp.akzent);
        DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, std::max(1.0f, m), mitDeckkraft(sp.akzent, 0.62f));
        float sx = px + padX + 3.0f * m;
        sx += sym.zeichneMitSchatten(sp.symbol, sx, py + 0.5f * (ph - symH), symH, sp.akzent) + 8.0f * m;
        ctx.anzeige.text(aktivText, sx, py + 0.5f * (ph - g), g, sp.akzent);
        ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
    }

    // -------------------------------------------------------------------------
    // 2. Mid-Wave Mini-Auftrag: Objektiv-Karte oben links + 3D-Weltmarkierung
    // -------------------------------------------------------------------------
    if (wz.auftragAktiv && wz.auftragArt != MiniAuftragArt::Keiner) {
        const bool istHvt = wz.auftragArt == MiniAuftragArt::Hvt;
        const char* symName = istHvt ? "auftrag_hvt" : "auftrag_nachschub";
        const Color farbe = istHvt ? Color{226, 186, 86, 255} : Color{74, 232, 255, 255};
        const std::string kopf = T("events.auftrag_titel", "MINI-AUFTRAG");
        const std::string name = istHvt ? T("events.auftrag_hvt_name", "Hochwertziel (HVT)")
                                        : T("events.auftrag_nachschub_name", "Nachschub-Kiste");
        const std::string info = istHvt ? T("events.auftrag_hvt_info", "Schalte das markierte Hochwertziel aus!")
                                        : T("events.auftrag_nachschub_info", "Sichere die abgeworfene Nachschub-Kiste!");
        const int sek = std::max(0, static_cast<int>(std::ceil(wz.auftragRest)));
        const std::string zeitStr = Tf("events.auftrag_zeit", "Noch {0} s", {std::to_string(sek)});

        // Im Koop sauber unter die Team-Boxen rücken, im Sandkasten unter den Sandkasten-Badge.
        float oy = std::max(rand + 4.0f * m, ctx.anzeige.obenLinksBis());
        if (ctx.zusatz.sandkasten && !ctx.zusatz.koopAktiv) {
            oy = std::max(oy, 92.0f * m);
        }
        const float boxB = (istHvt ? 266.0f : 300.0f) * m;
        const float boxH = (istHvt ? 68.0f : 80.0f) * m;
        const float bx = 36.0f * m;

        DrawRectangleRec(Rectangle{bx, oy, boxB, boxH}, istHvt ? Color{10, 14, 20, 174} : DUNKEL);
        DrawRectangleRec(Rectangle{bx, oy, std::max(2.0f, (istHvt ? 2.6f : 3.5f) * m), boxH},
                         istHvt ? mitDeckkraft(farbe, 0.85f) : farbe);
        DrawRectangleLinesEx(Rectangle{bx, oy, boxB, boxH}, std::max(1.0f, m),
                             mitDeckkraft(farbe, istHvt ? 0.30f : 0.48f));

        const float symH = std::round((istHvt ? 19.0f : 23.0f) * m);
        sym.zeichneMitSchatten(symName, bx + 11.0f * m, oy + (istHvt ? 8.0f : 10.0f) * m, symH,
                               istHvt ? mitDeckkraft(farbe, 0.90f) : farbe);
        const float tx = bx + 11.0f * m + sym.breite(symName, symH) + 8.0f * m;
        const float gKopf = (istHvt ? 0.64f : 0.72f) * ctx.klein;
        const float gName = (istHvt ? 0.82f : 0.88f) * ctx.klein;
        const float gInfo = (istHvt ? 0.66f : 0.72f) * ctx.klein;
        ctx.anzeige.text(kopf, tx, oy + 6.0f * m, gKopf, mitDeckkraft(farbe, istHvt ? 0.82f : 0.92f));
        const float zw = ctx.anzeige.textBreite(zeitStr, gKopf);
        ctx.anzeige.text(zeitStr, bx + boxB - 10.0f * m - zw, oy + 6.0f * m, gKopf,
                         sek <= 10 ? Color{255, 86, 72, 255} : mitDeckkraft(WEISS, 0.88f));
        ctx.anzeige.text(name, tx, oy + (istHvt ? 20.0f : 23.0f) * m, gName, mitDeckkraft(WEISS, 0.95f));
        ctx.anzeige.text(info, bx + 11.0f * m, oy + (istHvt ? 40.0f : 46.0f) * m, gInfo,
                         mitDeckkraft(WEISS, istHvt ? 0.70f : 0.82f));

        // Restzeit-Fortschrittsbalken am unteren Rand der Karte
        const float anteil = std::clamp(wz.auftragRest / std::max(wz.auftragDauer, 1.0f), 0.0f, 1.0f);
        const float barH = (istHvt ? 3.2f : 4.5f) * m;
        const float barY = oy + boxH - barH - 5.0f * m;
        const float barB = boxB - 22.0f * m;
        DrawRectangleRec(Rectangle{bx + 11.0f * m, barY, barB, barH}, Color{0, 0, 0, 145});
        DrawRectangleRec(Rectangle{bx + 11.0f * m, barY, barB * anteil, barH},
                         sek <= 10 ? Color{255, 86, 72, 255} : mitDeckkraft(farbe, istHvt ? 0.85f : 1.0f));

        // 3D-Markierung in der Welt + Offscreen-Randpfeil (für HVT bewusst dezent und kopf-frei)
        float hvtHoehe = 2.68f;
        if (istHvt && wz.auftragZielIndex >= 0 &&
            static_cast<std::size_t>(wz.auftragZielIndex) < z.soldaten.size() &&
            z.soldaten[static_cast<std::size_t>(wz.auftragZielIndex)].typ == GegnerTyp::Juggernaut) {
            hvtHoehe = 2.88f;
        }
        const Vec3 zielOrt = wz.auftragOrt + Vec3{0.0f, istHvt ? hvtHoehe : 1.55f, 0.0f};
        zeichneWeltMarkierung(ctx, zielOrt, symName, istHvt ? "HVT" : name, farbe, puls, istHvt);

        // Nachschub-Sicherungs-Fortschritt in der Bildschirmmitte
        if (!istHvt && wz.auftragFortschritt > 0.01f) {
            const float bw = 270.0f * m;
            const float bh = 12.0f * m;
            const float px = mx - 0.5f * bw;
            const float py = 0.5f * static_cast<float>(ctx.hoehe) + 124.0f * m;
            DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, bw + 4.0f, bh + 4.0f}, Color{0, 0, 0, 185});
            DrawRectangleRec(Rectangle{px, py, bw * std::clamp(wz.auftragFortschritt, 0.0f, 1.0f), bh}, farbe);
            const float lw = ctx.anzeige.textBreite(name, ctx.klein);
            ctx.anzeige.text(name, mx - 0.5f * lw, py + 17.0f * m, ctx.klein, farbe);
        }
    }

    // -------------------------------------------------------------------------
    // 3. [E]-Interaktions-Hinweis (Nachschub-Kiste & Seltene Beute / Leih-Waffe)
    // -------------------------------------------------------------------------
    if (!s.amBodenLiegt && !s.ausgeblutet && !s.kannAufheben) {
        const std::string tasteE = tasteFuer(ctx.zusatz, Aktion::Platte);
        const float promptY = 0.5f * static_cast<float>(ctx.hoehe) + 86.0f * m;

        if (s.kannInteragieren && s.interaktionArt == 3 && wz.auftragAktiv &&
            wz.auftragArt == MiniAuftragArt::Nachschub) {
            const std::string hinweis = Tf("events.auftrag_nachschub_halten", "[{0}] Nachschub-Kiste sichern", {tasteE});
            const float g = 0.92f * ctx.klein;
            const float symH = std::round(22.0f * m);
            const float tw = ctx.anzeige.textBreite(hinweis, g);
            const float bw = 24.0f * m + sym.breite("auftrag_nachschub", symH) + 10.0f * m + tw;
            const float bh = 36.0f * m;
            const float bx = mx - 0.5f * bw;
            DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{10, 18, 28, 212});
            DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), Color{74, 232, 255, 220});
            float ix = bx + 12.0f * m;
            ix += sym.zeichneMitSchatten("auftrag_nachschub", ix, promptY + 0.5f * (bh - symH), symH,
                                         Color{74, 232, 255, 255}) + 10.0f * m;
            ctx.anzeige.text(hinweis, ix, promptY + 0.5f * (bh - g), g, WEISS);
        } else if (s.kannInteragieren && s.interaktionArt == 4) {
            // Nächste seltene Beute / Leih-Waffe in Reichweite suchen (2,4 m exakt wie im Kern; Leih-Waffe hat Vorrang).
            const Beute* nahBeute = nullptr;
            float bestDist = 2.4f;
            bool hatLeihKandidat = false;
            for (const Beute& b : z.beute) {
                if (b.art < BEUTE_BUFF_SCHADEN) continue;
                if (std::fabs(b.ort.y - s.ort.y) > 1.8f) continue;
                const float d = std::hypot(b.ort.x - s.ort.x, b.ort.z - s.ort.z);
                if (d >= 2.4f) continue;
                const bool istLeih = (b.art == BEUTE_LEIHWAFFE);
                if (istLeih && !hatLeihKandidat) {
                    hatLeihKandidat = true;
                    bestDist = d;
                    nahBeute = &b;
                } else if (istLeih == hatLeihKandidat && d < bestDist) {
                    bestDist = d;
                    nahBeute = &b;
                }
            }
            if (nahBeute) {
                const Color rf = seltenheitFarbe(nahBeute->seltenheit, nahBeute->art);
                const std::string rName = seltenheitName(nahBeute->seltenheit, nahBeute->art);
                std::string hinweis;
                if (nahBeute->art == BEUTE_LEIHWAFFE) {
                    std::string wName = T("events.buff_leihwaffe", "Leih-Waffe");
                    if (ctx.zusatz.werte && nahBeute->waffe >= 0 && nahBeute->waffe < WAFFEN_ANZAHL) {
                        wName = Tw(ctx.zusatz.werte->grundwaffe(static_cast<WaffenKlasse>(nahBeute->waffe)).name);
                    }
                    hinweis = Tf("events.beute_leihwaffe_aufheben", "[{0}] Leih-Waffe: {1} ({2})", {tasteE, wName, rName});
                } else {
                    std::string bName = T("events.buff_titan_platten", "Titan-Platten");
                    if (nahBeute->art == BEUTE_BUFF_TEMPO) bName = T("events.buff_adrenalin", "Adrenalin");
                    else if (nahBeute->art == BEUTE_BUFF_SCHADEN) bName = T("events.buff_ueberladung", "Überladung");
                    hinweis = Tf("events.beute_aufheben", "[{0}] {1} aufnehmen ({2})", {tasteE, bName, rName});
                }
                const float g = 0.90f * ctx.klein;
                const float symH = std::round(22.0f * m);
                const float tw = ctx.anzeige.textBreite(hinweis, g);
                const float bw = 24.0f * m + sym.breite("beute_kiste", symH) + 10.0f * m + tw;
                const float bh = 36.0f * m;
                const float bx = mx - 0.5f * bw;
                DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{12, 14, 22, 218});
                DrawRectangleRec(Rectangle{bx, promptY, std::max(3.0f, 3.5f * m), bh}, rf);
                DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), mitDeckkraft(rf, 0.78f));
                float ix = bx + 12.0f * m;
                ix += sym.zeichneMitSchatten("beute_kiste", ix, promptY + 0.5f * (bh - symH), symH, rf) + 10.0f * m;
                ctx.anzeige.text(hinweis, ix, promptY + 0.5f * (bh - g), g, rf);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. Aktive Buff-Timer & Leih-Waffe-Badge (unten links über HP/Panzerung/Stim)
    // -------------------------------------------------------------------------
    if (!s.ausgeblutet && !s.tot) {
        float bx = 36.0f * m;
        const float chipH = 30.0f * m;
        const float by = ctx.anzeige.untenLinksBis() - chipH;
        const float g = 0.78f * ctx.klein;
        const float symH = std::round(17.0f * m);
        const float buffMax = ctx.zusatz.werte ? std::max(ctx.zusatz.werte->beute.buffDauer, 1.0f) : 45.0f;
        bool chipGezeichnet = false;

        auto zeichneBuffChip = [&](const char* symName, const std::string& textStr, float anteil, Color farbe) {
            chipGezeichnet = true;
            const float bw = 18.0f * m + sym.breite(symName, symH) + 7.0f * m + ctx.anzeige.textBreite(textStr, g);
            DrawRectangleRec(Rectangle{bx, by, bw, chipH}, Color{10, 14, 20, 208});
            DrawRectangleRec(Rectangle{bx, by, std::max(2.5f, 3.0f * m), chipH}, farbe);
            DrawRectangleLinesEx(Rectangle{bx, by, bw, chipH}, 1.0f, mitDeckkraft(farbe, 0.65f));
            float ix = bx + 9.0f * m;
            ix += sym.zeichneMitSchatten(symName, ix, by + 0.5f * (chipH - symH) - 2.0f * m, symH, farbe) + 7.0f * m;
            ctx.anzeige.text(textStr, ix, by + 0.5f * (chipH - g) - 2.0f * m, g, farbe);
            if (anteil >= 0.0f) {
                DrawRectangleRec(Rectangle{bx + 3.0f * m, by + chipH - 4.0f * m,
                                           (bw - 6.0f * m) * std::clamp(anteil, 0.0f, 1.0f), 3.0f * m},
                                 farbe);
            }
            bx += bw + 8.0f * m;
        };

        if (s.overdriveRest > 0.05f || (s.buffMaske & (1u << 2)) != 0) {
            const float rest = s.overdriveRest > 0.05f ? s.overdriveRest : std::min(s.buffSchadenRest, s.buffTempoRest);
            const float maxOd = ctx.zusatz.werte ? std::max(ctx.zusatz.werte->killstreaks.overdriveDauer, 1.0f) : 15.0f;
            const std::string txt = Tf("events.streak_aktiv", "{0} AKTIV  ·  {1} s",
                                       {T("events.streak_overdrive_kurz", "Overdrive"),
                                        std::to_string(std::max(1, static_cast<int>(std::ceil(rest))))});
            zeichneBuffChip("streak_overdrive", txt, rest / maxOd, Color{255, 208, 54, 255});
        }
        if (s.buffSchadenRest > 0.05f) {
            const std::string txt = Tf("events.buff_aktiv_rest", "{0}  {1} s",
                                       {T("events.buff_ueberladung", "Überladung"),
                                        std::to_string(static_cast<int>(std::ceil(s.buffSchadenRest)))});
            zeichneBuffChip("beute_kiste", txt, s.buffSchadenRest / buffMax, Color{230, 96, 255, 255});
        }
        if (s.buffTempoRest > 0.05f) {
            const std::string txt = Tf("events.buff_aktiv_rest", "{0}  {1} s",
                                       {T("events.buff_adrenalin", "Adrenalin"),
                                        std::to_string(static_cast<int>(std::ceil(s.buffTempoRest)))});
            zeichneBuffChip("beute_kiste", txt, s.buffTempoRest / buffMax, Color{180, 120, 255, 255});
        }
        if (s.hatLeihwaffe) {
            zeichneBuffChip("beute_kiste", T("events.buff_leihwaffe", "Leih-Waffe"), -1.0f, Color{255, 204, 52, 255});
        }
        if (chipGezeichnet) ctx.anzeige.belegeUntenLinksBis(by - 8.0f * m);
    }

    // -------------------------------------------------------------------------
    // 5. Killstreak-Stapel (rechter Rand, Mitte) & UAV-Timer / Wallhack / Kompass
    // -------------------------------------------------------------------------
    if (!s.ausgeblutet && !s.tot) {
        const KillstreakWerte defKs{};
        const KillstreakWerte& ks = ctx.zusatz.werte ? ctx.zusatz.werte->killstreaks : defKs;
        const bool eigenerUavAktiv =
            wz.uavRest > 0.05f && (!ctx.zusatz.koopAktiv || wz.uavBesitzer == ctx.zusatz.eigenerPlatz);
        bool eigenerMoerserAktiv = false;
        for (const MoerserZiel& mz : z.moerserZiele) {
            if (mz.rest > 0.0f && mz.besitzer == ctx.zusatz.eigenerPlatz) {
                eigenerMoerserAktiv = true;
                break;
            }
        }
        const bool eigenerOverdriveAktiv = s.overdriveRest > 0.05f || (s.buffMaske & (1u << 2)) != 0;

        struct StreakSlot {
            KillstreakArt art;
            const char* symbol;
            std::string name;
            std::string taste;
            int schwelle;
            bool bereit;
            bool aktiv;
            Color farbe;
        };
        static constexpr std::array<Aktion, KILLSTREAK_PLAETZE> STREAK_AKTIONEN = {
            Aktion::Killstreak1,
            Aktion::Killstreak2,
            Aktion::Killstreak3,
        };
        std::array<StreakSlot, KILLSTREAK_PLAETZE> slots{};
        for (int i = 0; i < KILLSTREAK_PLAETZE; ++i) {
            const KillstreakArt art = ctx.zusatz.killstreaks[static_cast<std::size_t>(i)];
            const std::string taste = tasteFuer(ctx.zusatz, STREAK_AKTIONEN[static_cast<std::size_t>(i)]);
            const bool bereit = (s.streakBereitMaske & static_cast<std::uint8_t>(1u << i)) != 0;
            const int schwelle = killstreakKills(ks, art);
            switch (art) {
            case KillstreakArt::Uav:
                slots[static_cast<std::size_t>(i)] = {
                    art, "streak_uav", T("events.streak_uav_kurz", "UAV"), taste, schwelle, bereit, eigenerUavAktiv,
                    Color{72, 232, 255, 255}};
                break;
            case KillstreakArt::Moerserschlag:
                slots[static_cast<std::size_t>(i)] = {
                    art, "streak_moerser", T("events.streak_moerser_kurz", "Mörser"), taste, schwelle, bereit,
                    eigenerMoerserAktiv, Color{255, 132, 54, 255}};
                break;
            case KillstreakArt::Overdrive:
                slots[static_cast<std::size_t>(i)] = {
                    art, "streak_overdrive", T("events.streak_overdrive_kurz", "Overdrive"), taste, schwelle, bereit,
                    eigenerOverdriveAktiv, Color{255, 208, 52, 255}};
                break;
            default: {
                // Grundgerüst 29.11.2026: die fünf neuen Killserien (Symbol, Kurzname & Farbe aus killstreakInfo;
                // „AKTIV“ meldet die jeweilige Feature-Gruppe über killserieHudAktiv).
                const KillstreakInfo info = killstreakInfo(art);
                const Color farbe{static_cast<unsigned char>((info.farbe >> 16) & 0xFFu),
                                  static_cast<unsigned char>((info.farbe >> 8) & 0xFFu),
                                  static_cast<unsigned char>(info.farbe & 0xFFu), 255};
                slots[static_cast<std::size_t>(i)] = {art,      info.symbol, T(info.kurzSchluessel, info.kurzStandard),
                                                      taste,    schwelle,    bereit,
                                                      killserieHudAktiv(art, ctx), farbe};
                break;
            }
            }
        }

        const float slotB = 148.0f * m;
        const float slotH = 40.0f * m;
        const float luecke = 6.0f * m;
        const float sx = static_cast<float>(ctx.breite) - 36.0f * m - slotB;
        float sy = 0.46f * static_cast<float>(ctx.hoehe) - 1.5f * (slotH + luecke);

        // Kompakter Serien-Zähler über den 3 Killstreak-Karten (im Hardcore ausblenden, nur bereite Icons zeigen).
        if (!ctx.hardcore) {
            const std::string serieStr = Tf("events.streak_zaehler", "Serie {0}", {std::to_string(s.killstreak)});
            const float g = 0.76f * ctx.klein;
            const float tw = ctx.anzeige.textBreite(serieStr, g);
            DrawRectangleRec(Rectangle{sx, sy - 24.0f * m, slotB, 20.0f * m}, Color{10, 14, 20, 185});
            ctx.anzeige.text(serieStr, sx + slotB - tw - 8.0f * m, sy - 22.0f * m, g, Color{255, 224, 128, 255});
        }

        const bool empGesperrt = s.empRest > 0.01f;
        for (int i = 0; i < KILLSTREAK_PLAETZE; ++i) {
            const StreakSlot& st = slots[static_cast<std::size_t>(i)];
            // „ZIELT“ / „AUFSTELLEN“: Mörser-, Napalm-Zielgerät oder Sentry-Aufstell-Modus aktiv.
            const bool zieltSlot = (st.art == KillstreakArt::Moerserschlag && s.moerserZielt) ||
                                   (st.art == KillstreakArt::Napalm && s.ksLuftschlag.napalmZielt) ||
                                   (st.art == KillstreakArt::SpielerSentry && s.ksGeschuetz.sentryVorschau);
            if (ctx.hardcore && !st.bereit && !st.aktiv && !zieltSlot) {
                sy += slotH + luecke;
                continue;
            }
            const Color zielGruen{56, 245, 118, 255};
            const Color empCyan{96, 185, 238, 215};
            const float deck = empGesperrt ? 0.42f : ((st.bereit || st.aktiv || zieltSlot) ? 1.0f : 0.46f);
            const Color kante = empGesperrt
                                    ? empCyan
                                    : (zieltSlot ? zielGruen
                                                 : (st.bereit ? st.farbe
                                                              : (st.aktiv ? Color{140, 255, 155, 255}
                                                                          : Color{95, 110, 128, 170})));
            const Color bg = empGesperrt ? Color{10, 18, 28, 185}
                                         : (zieltSlot ? Color{12, 30, 20, 228}
                                                      : (st.bereit ? Color{16, 24, 34, 224} : Color{10, 14, 20, 165}));
            DrawRectangleRec(Rectangle{sx, sy, slotB, slotH}, bg);
            DrawRectangleRec(Rectangle{sx + slotB - std::max(3.0f, 3.5f * m), sy, std::max(3.0f, 3.5f * m), slotH},
                             mitDeckkraft(kante, (!empGesperrt && (st.bereit || zieltSlot)) ? (0.72f + 0.28f * puls) : deck));
            DrawRectangleLinesEx(Rectangle{sx, sy, slotB, slotH},
                                 (!empGesperrt && (st.bereit || zieltSlot)) ? std::max(1.4f, 1.5f * m) : 1.0f,
                                 mitDeckkraft(kante, (!empGesperrt && (st.bereit || zieltSlot)) ? (0.55f + 0.45f * puls) : 0.35f));

            // Tastenkappe links
            const float gk = 0.72f * ctx.klein;
            const std::string kap = "[" + st.taste + "]";
            ctx.anzeige.text(kap, sx + 8.0f * m, sy + 0.5f * (slotH - gk), gk,
                             empGesperrt ? mitDeckkraft(empCyan, 0.58f)
                                         : (zieltSlot ? zielGruen : (st.bereit ? st.farbe : mitDeckkraft(WEISS, 0.55f))));

            // Symbol
            const float symH = std::round(22.0f * m);
            const float ix = sx + 36.0f * m;
            sym.zeichneMitSchatten(st.symbol, ix, sy + 0.5f * (slotH - symH), symH,
                                   mitDeckkraft(empGesperrt ? empCyan
                                                            : (zieltSlot ? zielGruen : (st.bereit || st.aktiv ? st.farbe : WEISS)),
                                                deck));

            // Name & Fortschritt
            const float tx = ix + sym.breite(st.symbol, symH) + 8.0f * m;
            const float gn = 0.78f * ctx.klein;
            ctx.anzeige.text(st.name, tx, sy + 5.0f * m, gn,
                             mitDeckkraft(empGesperrt ? WEISS : (zieltSlot ? zielGruen : (st.bereit ? st.farbe : WEISS)), deck));
            const float subG = 0.66f * ctx.klein;
            if (empGesperrt && (st.bereit || st.aktiv || zieltSlot)) {
                ctx.anzeige.text(T("bosse.emp_gesperrt", "EMP"), tx, sy + 21.0f * m, subG,
                                 mitDeckkraft(empCyan, 0.85f));
            } else if (zieltSlot) {
                const char* statusTxt = (st.art == KillstreakArt::SpielerSentry)
                                            ? T("events.streak_aufstellen", "AUFSTELLEN")
                                            : T("events.streak_zielt", "ZIELT");
                ctx.anzeige.text(statusTxt, tx, sy + 21.0f * m, subG,
                                 mitDeckkraft(zielGruen, 0.85f + 0.15f * puls));
            } else if (st.bereit) {
                ctx.anzeige.text(Tw("BEREIT"), tx, sy + 21.0f * m, subG,
                                 mitDeckkraft(st.farbe, 0.80f + 0.20f * puls));
            } else if (st.aktiv) {
                ctx.anzeige.text(Tw("AKTIV"), tx, sy + 21.0f * m, subG, Color{140, 255, 160, 255});
            } else {
                // Bugfix 29.11.2026: Nach dem Einsatz zählt der Platz bis zum nächsten Vielfachen neu hoch (statt „5/5“).
                const int fortschritt = killstreakFortschritt(s.killstreak, st.schwelle);
                const std::string zahl = std::to_string(fortschritt) + "/" + std::to_string(st.schwelle);
                ctx.anzeige.text(zahl, tx, sy + 21.0f * m, subG, mitDeckkraft(WEISS, 0.58f));
            }
            sy += slotH + luecke;
        }
    }

    // -------------------------------------------------------------------------
    // 6. UAV aktiv: Timer-Balken (mit Auslöser-Zuordnung im Koop) + Gegner-Wallhack + Kompass
    // -------------------------------------------------------------------------
    if (wz.uavRest > 0.05f) {
        const bool empRadarAus = s.empRest > 0.01f;
        const float uavMax = ctx.zusatz.werte ? std::max(ctx.zusatz.werte->killstreaks.uavDauer, 1.0f) : 25.0f;
        const float anteil = std::clamp(wz.uavRest / uavMax, 0.0f, 1.0f);
        const std::string sekStr = std::to_string(std::max(1, static_cast<int>(std::ceil(wz.uavRest))));
        const bool fremdUav = ctx.zusatz.koopAktiv && wz.uavBesitzer >= 0 && wz.uavBesitzer != ctx.zusatz.eigenerPlatz;
        std::string uavText;
        if (empRadarAus) {
            uavText = T("bosse.emp_kein_signal", "EMP · KEIN SIGNAL");
        } else if (fremdUav) {
            std::string ausloeser;
            for (const MitspielerZustand& ms : z.mitspieler) {
                if (ms.platz == wz.uavBesitzer && !ms.name.empty()) {
                    ausloeser = ms.name;
                    break;
                }
            }
            if (ausloeser.empty()) ausloeser = Tw("Team");
            uavText = Tf("events.streak_uav_team", "TEAM-UAV ({0})  ·  {1} s", {ausloeser, sekStr});
        } else {
            uavText = Tf("events.streak_aktiv", "{0} AKTIV  ·  {1} s", {T("events.streak_uav_kurz", "UAV"), sekStr});
        }
        const float g = 0.80f * ctx.klein;
        const float symH = std::round(18.0f * m);
        const float pb = 22.0f * m + sym.breite("streak_uav", symH) + 8.0f * m + ctx.anzeige.textBreite(uavText, g);
        const float ph = 28.0f * m;
        const float px = mx - 0.5f * pb;
        const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;
        const Color cyan = empRadarAus ? Color{110, 178, 225, 200} : Color{68, 232, 255, 255};
        DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{8, 18, 26, 206});
        DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, mitDeckkraft(cyan, 0.70f));
        float ix = px + 10.0f * m;
        ix += sym.zeichneMitSchatten("streak_uav", ix, py + 0.5f * (ph - symH) - 1.5f * m, symH, cyan) + 8.0f * m;
        ctx.anzeige.text(uavText, ix, py + 0.5f * (ph - g) - 1.5f * m, g, cyan);
        DrawRectangleRec(Rectangle{px + 2.0f * m, py + ph - 4.0f * m, (pb - 4.0f * m) * anteil, 3.0f * m}, cyan);
        ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);

        // Gegner-Wallhack-Rauten im Sichtfeld + Kompass-Ticks (unter EMP komplett blockiert!)
        if (!empRadarAus) {
        const float seitenverh = static_cast<float>(ctx.breite) / std::max(static_cast<float>(ctx.hoehe), 1.0f);
        const float radarWelle = 0.62f + 0.38f * std::sin(t * 4.8f);
        for (std::size_t i = 0; i < z.soldaten.size(); ++i) {
            const SoldatZustand& gSoldat = z.soldaten[i];
            if (!gSoldat.lebt) continue;
            const bool istHvt = wz.auftragAktiv && wz.auftragArt == MiniAuftragArt::Hvt &&
                                wz.auftragZielIndex == static_cast<int>(i);
            const Color rauteFarbe =
                istHvt ? mitDeckkraft(Color{226, 186, 86, 255}, 0.72f)
                       : mitDeckkraft(Color{255, 76, 62, 255}, 0.85f * radarWelle);

            float sxNorm = 0.0f, syNorm = 0.0f;
            const float rauteY =
                gSoldat.typ == GegnerTyp::KommandantVex ? (1.25f * std::max(1.0f, gSoldat.figur.fuelle)) : 1.32f;
            if (projiziere(ctx.kamera, seitenverh, gSoldat.figur.pos + Vec3{0.0f, rauteY, 0.0f}, &sxNorm, &syNorm)) {
                const float x = sxNorm * static_cast<float>(ctx.breite);
                const float y = syNorm * static_cast<float>(ctx.hoehe);
                if (x >= 16.0f && x <= static_cast<float>(ctx.breite) - 16.0f && y >= 16.0f &&
                    y <= static_cast<float>(ctx.hoehe) - 16.0f) {
                    const float dist = std::max(laenge(gSoldat.figur.pos - ctx.kamera.auge), 2.0f);
                    const float rad = std::clamp(220.0f / dist, 7.5f, 18.0f) * m;
                    const float dicke = std::max(1.6f, 1.8f * m);
                    ctx.anzeige.zeichneLinieAA({x, y - rad}, {x + rad, y}, dicke, rauteFarbe);
                    ctx.anzeige.zeichneLinieAA({x + rad, y}, {x, y + rad}, dicke, rauteFarbe);
                    ctx.anzeige.zeichneLinieAA({x, y + rad}, {x - rad, y}, dicke, rauteFarbe);
                    ctx.anzeige.zeichneLinieAA({x - rad, y}, {x, y - rad}, dicke, rauteFarbe);
                }
            }

            // Kompass-Tick oben in der Mitte (außer Hardcore)
            if (!ctx.hardcore) {
                const float zielGier = gierZu(ctx.kamera.auge, gSoldat.figur.pos);
                const float diff = winkelUnterschied(ctx.kamera.gier, zielGier);
                const float halbKompass = gradZuBogen(72.0f);
                if (std::fabs(diff) <= halbKompass) {
                    const float kBreite = 340.0f * m;
                    const float kx = mx + (diff / halbKompass) * (0.5f * kBreite);
                    const float ky = 22.0f * m;
                    ctx.anzeige.zeichneKreisAA({kx, ky}, 3.6f * m, rauteFarbe);
                }
            }
        }
        }
    }

    // -------------------------------------------------------------------------
    // 6b. Koop Team-Killstreak-Hinweis (dezent oben mittig, zeigt klar wer ausgelöst hat)
    // -------------------------------------------------------------------------
    if (ctx.zusatz.koopAktiv && ctx.zusatz.teamStreakSeit >= 0.0f && ctx.zusatz.teamStreakSeit < 2.6f &&
        ctx.zusatz.teamStreakArt >= 0 && ctx.zusatz.teamStreakArt < KILLSTREAK_ANZAHL && !ctx.zusatz.scoreboardOffen) {
        const float seit = ctx.zusatz.teamStreakSeit;
        const float ein = std::clamp(seit / 0.14f, 0.0f, 1.0f);
        const float aus = 1.0f - std::clamp((seit - 2.10f) / 0.50f, 0.0f, 1.0f);
        const float deck = ein * aus;
        if (deck > 0.01f) {
            const char* symName = ctx.zusatz.teamStreakArt == 0
                                      ? "streak_uav"
                                      : (ctx.zusatz.teamStreakArt == 1 ? "streak_moerser" : "streak_overdrive");
            std::string streakName = ctx.zusatz.teamStreakArt == 0
                                         ? T("events.streak_uav_kurz", "UAV")
                                         : (ctx.zusatz.teamStreakArt == 1
                                                ? T("events.streak_moerser_name", "Mörserschlag")
                                                : T("events.streak_overdrive_name", "Kampf-Overdrive"));
            Color akzent = ctx.zusatz.teamStreakArt == 0
                               ? Color{72, 232, 255, 255}
                               : (ctx.zusatz.teamStreakArt == 1 ? Color{255, 168, 66, 255} : Color{255, 208, 52, 255});
            if (ctx.zusatz.teamStreakArt >= static_cast<int>(KillstreakArt::StoerImpuls)) {
                // Grundgerüst 29.11.2026: die 5 neuen Killserien aus killstreakInfo
                const KillstreakInfo ki = killstreakInfo(static_cast<KillstreakArt>(ctx.zusatz.teamStreakArt));
                symName = ki.symbol;
                streakName = T(ki.nameSchluessel, ki.nameStandard);
                akzent = Color{static_cast<unsigned char>((ki.farbe >> 16) & 0xFFu),
                               static_cast<unsigned char>((ki.farbe >> 8) & 0xFFu),
                               static_cast<unsigned char>(ki.farbe & 0xFFu), 255};
            }
            const std::string textStr = Tf("events.streak_team_aktiviert", "{0} aktiviert {1}",
                                           {ctx.zusatz.teamStreakName.empty() ? std::string(Tw("Team")) : ctx.zusatz.teamStreakName,
                                            streakName});
            const float g = 0.78f * ctx.klein;
            const float symH = std::round(17.0f * m);
            const float pb = 22.0f * m + sym.breite(symName, symH) + 8.0f * m + ctx.anzeige.textBreite(textStr, g);
            const float ph = 26.0f * m;
            const float px = mx - 0.5f * pb;
            const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;
            DrawRectangleRec(Rectangle{px, py, pb, ph}, mitDeckkraft(Color{10, 15, 22, 204}, deck));
            DrawRectangleRec(Rectangle{px, py, std::max(2.5f, 3.0f * m), ph}, mitDeckkraft(akzent, deck));
            DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, mitDeckkraft(akzent, 0.55f * deck));
            float ix = px + 10.0f * m;
            ix += sym.zeichneMitSchatten(symName, ix, py + 0.5f * (ph - symH), symH, mitDeckkraft(akzent, deck)) + 8.0f * m;
            ctx.anzeige.text(textStr, ix, py + 0.5f * (ph - g), g, mitDeckkraft(WEISS, 0.94f * deck));
            ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
        }
    }

    // -------------------------------------------------------------------------
    // 6c. Hardcore-Koop Friendly-Fire-Warnbanner (sichtbar auch im Minimal-HUD!)
    // -------------------------------------------------------------------------
    if (ctx.zusatz.koopAktiv && ctx.zusatz.friendlyFireSeit >= 0.0f && !ctx.zusatz.scoreboardOffen) {
        const float dauer = ctx.zusatz.friendlyFireAmBoden ? 3.0f : 2.1f;
        const float seit = ctx.zusatz.friendlyFireSeit;
        if (seit < dauer) {
            const float ein = std::clamp(seit / 0.10f, 0.0f, 1.0f);
            const float aus = 1.0f - std::clamp((seit - (dauer - 0.45f)) / 0.45f, 0.0f, 1.0f);
            const float deck = ein * aus;
            if (deck > 0.01f) {
                const bool opfer = ctx.zusatz.friendlyFireAlsOpfer;
                const bool boden = ctx.zusatz.friendlyFireAmBoden;
                const std::string name = ctx.zusatz.friendlyFireName.empty() ? std::string(Tw("Mitspieler")) : ctx.zusatz.friendlyFireName;
                const std::string titel = opfer ? T("hardcore.ff_opfer_titel", "EIGENBESCHUSS!")
                                                : T("hardcore.ff_warnung", "FRIENDLY FIRE!");
                const std::string sub = opfer
                                            ? (boden ? Tf("hardcore.ff_opfer_boden", "Von {0} durch Friendly Fire zu Boden gebracht!", {name})
                                                     : Tf("hardcore.ff_opfer_info", "Getroffen von {0} (Friendly Fire)", {name}))
                                            : (boden ? Tf("hardcore.ff_schuetze_boden", "{0} durch Friendly Fire am Boden!", {name})
                                                     : Tf("hardcore.ff_schuetze_info", "Vorsicht! Du hast {0} getroffen!", {name}));
                const Color akzent = (opfer || boden) ? Color{255, 68, 56, 255} : Color{255, 168, 52, 255};
                const Color bg = (opfer || boden) ? Color{44, 10, 10, 224} : Color{38, 22, 8, 220};
                const float g1 = 0.96f * ctx.klein;
                const float g2 = 0.76f * ctx.klein;
                const float symH = std::round(22.0f * m);
                const float symB = sym.breite("hardcore", symH) + 10.0f * m;
                const float textB = std::max(ctx.anzeige.textBreite(titel, g1), ctx.anzeige.textBreite(sub, g2));
                const float boxB = std::max(280.0f * m, 28.0f * m + symB + textB);
                const float boxH = std::round(48.0f * m);
                const float bx = mx - 0.5f * boxB;
                const float by = ctx.anzeige.obenBelegtBis() + 5.0f * m;
                DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, mitDeckkraft(bg, deck));
                DrawRectangleRec(Rectangle{bx, by, std::max(3.0f, 4.0f * m), boxH}, mitDeckkraft(akzent, deck));
                DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, std::max(1.2f, 1.4f * m), mitDeckkraft(akzent, 0.78f * deck));
                const float ix = bx + 13.0f * m;
                sym.zeichneMitSchatten("hardcore", ix, by + 0.5f * (boxH - symH), symH, mitDeckkraft(akzent, deck));
                ctx.anzeige.text(titel, ix + symB, by + 6.0f * m, g1, mitDeckkraft(akzent, deck));
                ctx.anzeige.text(sub, ix + symB, by + 9.0f * m + g1, g2, mitDeckkraft(Color{255, 236, 226, 255}, 0.95f * deck));
                ctx.anzeige.belegeObenBis(by + boxH + 5.0f * m);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 7. Mörser-Gefahrenwarnung: nur bei echter Gefahr (VEX, eigener Einschlag oder Hardcore-FF)
    // -------------------------------------------------------------------------
    for (const MoerserZiel& mz : z.moerserZiele) {
        if (mz.rest <= 0.0f) continue;
        const bool gefahr = (mz.besitzer < 0) || (mz.besitzer == ctx.zusatz.eigenerPlatz) || wz.hardcore;
        if (!gefahr) continue;
        const float d = std::hypot(mz.ort.x - ctx.kamera.auge.x, mz.ort.z - ctx.kamera.auge.z);
        if (d <= mz.radius + 2.5f) {
            const std::string warn = T("events.streak_moerser_warnung", "MÖRSEREINSCHLAG!");
            const float g = 1.05f * ctx.klein;
            const float tw = ctx.anzeige.textBreite(warn, g);
            const float bw = tw + 30.0f * m;
            const float bh = 34.0f * m;
            const float bx = mx - 0.5f * bw;
            const float by = 0.5f * static_cast<float>(ctx.hoehe) - 110.0f * m;
            const float pWarn = 0.55f + 0.45f * std::sin(t * 16.0f);
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, mitDeckkraft(Color{150, 18, 14, 225}, pWarn));
            DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.5f, 1.8f * m), Color{255, 195, 72, 255});
            ctx.anzeige.text(warn, mx - 0.5f * tw, by + 0.5f * (bh - g), g, Color{255, 232, 140, 255});
            break;
        }
    }

    // -------------------------------------------------------------------------
    // 8. Mörser-Ziellaser-HUD (Laser-Absehen, Distanz, Dach-Warnung & Bedien-Leiste)
    // -------------------------------------------------------------------------
    if (!s.tot && !s.amBodenLiegt && !s.ausgeblutet && s.moerserZielt) {
        bool gueltig = s.moerserZielGueltig;
        bool dachBlockiert = s.moerserDachBlockiert;
        float distanz = gueltig ? laenge(s.moerserZielOrt - ctx.kamera.auge) : 0.0f;
        if (ctx.zusatz.welt) {
            const MoerserVorschau mv = berechneMoerserVorschau(*ctx.zusatz.welt, z, ctx.kamera);
            gueltig = mv.gueltig;
            dachBlockiert = mv.dachBlockiert;
            distanz = mv.entfernung;
        }

        const float my = 0.5f * static_cast<float>(ctx.hoehe);
        const Color zielGruen{60, 250, 122, 255};
        const Color warnOrange{255, 174, 42, 255};
        const Color aktivFarbe = !gueltig ? Color{150, 220, 175, 185} : (dachBlockiert ? warnOrange : zielGruen);

        // Zentrales Laser-Absehen (Ring + 4 Außenstriche + Mittelpunkt)
        const float r = 16.0f * m;
        const float dicke = std::max(1.5f, 1.8f * m);
        ctx.anzeige.zeichneRingAA(Vector2{mx, my}, r - dicke, r, 0.0f, 360.0f, mitDeckkraft(aktivFarbe, 0.90f));
        const float strichInnen = r + 3.0f * m;
        const float strichAussen = r + 9.0f * m;
        ctx.anzeige.zeichneLinieAA({mx - strichAussen, my}, {mx - strichInnen, my}, dicke, aktivFarbe);
        ctx.anzeige.zeichneLinieAA({mx + strichInnen, my}, {mx + strichAussen, my}, dicke, aktivFarbe);
        ctx.anzeige.zeichneLinieAA({mx, my - strichAussen}, {mx, my - strichInnen}, dicke, aktivFarbe);
        ctx.anzeige.zeichneLinieAA({mx, my + strichInnen}, {mx, my + strichAussen}, dicke, aktivFarbe);
        ctx.anzeige.zeichneKreisAA(Vector2{mx, my}, 2.4f * m, aktivFarbe);

        if (gueltig) {
            const std::string distTxt = std::to_string(static_cast<int>(std::lround(distanz))) + " m";
            const float gd = 0.80f * ctx.klein;
            const float dw = ctx.anzeige.textBreite(distTxt, gd);
            const float dx = mx + strichAussen + 14.0f * m;
            const float dy = my - 0.5f * gd;
            DrawRectangleRec(Rectangle{dx - 6.0f * m, dy - 3.0f * m, dw + 12.0f * m, gd + 6.0f * m},
                             Color{8, 14, 12, 175});
            ctx.anzeige.text(distTxt, dx, dy, gd, aktivFarbe);
        } else {
            const std::string hinw = T("events.moerser_ziel_waehlen", "Zielpunkt am Boden markieren");
            const float gh = 0.84f * ctx.klein;
            const float tw = ctx.anzeige.textBreite(hinw, gh);
            const float bw = tw + 22.0f * m;
            const float bh = 28.0f * m;
            DrawRectangleRec(Rectangle{mx - 0.5f * bw, my + 44.0f * m, bw, bh}, Color{10, 16, 14, 196});
            DrawRectangleLinesEx(Rectangle{mx - 0.5f * bw, my + 44.0f * m, bw, bh}, 1.2f,
                                 mitDeckkraft(aktivFarbe, 0.65f));
            ctx.anzeige.text(hinw, mx - 0.5f * tw, my + 44.0f * m + 0.5f * (bh - gh), gh, WEISS);
        }

        if (gueltig && dachBlockiert) {
            const std::string dachWarn = T("events.moerser_kein_himmel", "KEIN FREIER HIMMEL – Dach im Weg");
            const float gw = 0.90f * ctx.klein;
            const float tw = ctx.anzeige.textBreite(dachWarn, gw);
            const float bw = tw + 28.0f * m;
            const float bh = 32.0f * m;
            const float bx = mx - 0.5f * bw;
            const float by = my - 68.0f * m;
            const float pDach = 0.72f + 0.28f * std::sin(t * 9.0f);
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{28, 18, 8, 220});
            DrawRectangleRec(Rectangle{bx, by, std::max(3.0f, 3.5f * m), bh}, warnOrange);
            DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.3f, 1.5f * m), mitDeckkraft(warnOrange, pDach));
            ctx.anzeige.text(dachWarn, mx - 0.5f * tw, by + 0.5f * (bh - gw), gw, Color{255, 212, 118, 255});
        }

        // Bedien-Leiste unten mittig
        const std::string tFeuern = tasteFuer(ctx.zusatz, Aktion::Feuern);
        const std::string tAbbrechen = tasteFuer(ctx.zusatz, Aktion::Zielen);
        const std::string bedienTxt =
            Tf("events.moerser_hinweis", "[{0}] Anfordern  ·  [{1}] Abbrechen", {tFeuern, tAbbrechen});
        const float gb = 0.86f * ctx.klein;
        const float symH = std::round(20.0f * m);
        const float tw = ctx.anzeige.textBreite(bedienTxt, gb);
        const float bw = 26.0f * m + sym.breite("streak_moerser", symH) + 10.0f * m + tw;
        const float bh = 34.0f * m;
        const float bx = mx - 0.5f * bw;
        const float by = static_cast<float>(ctx.hoehe) - rand - (s.hatC4Aktiv ? 162.0f : 86.0f) * m;
        const Color rahmen = dachBlockiert ? warnOrange : zielGruen;
        ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{10, 18, 14, 210},
                                          mitDeckkraft(rahmen, 0.85f));
        float ix = bx + 11.0f * m;
        ix += sym.zeichneMitSchatten("streak_moerser", ix, by + 0.5f * (bh - symH), symH, rahmen) + 10.0f * m;
        ctx.anzeige.text(bedienTxt, ix, by + 0.5f * (bh - gb), gb, WEISS);
    }
}

void zeichneHudBosse(const HudKontext& ctx) {
    if (ctx.schiessstand) return;
    const SpielZustand& z = ctx.z;
    const SpielerZustand& s = z.spieler;
    if (z.wellen.phase == WellenPhase::Ende) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.breite);
    const float h = static_cast<float>(ctx.hoehe);
    const float mx = 0.5f * w;
    const float my = 0.5f * h;
    const float rand = 26.0f * m;
    const float t = static_cast<float>(ctx.spielzeit);
    const float puls = 0.5f + 0.5f * std::sin(t * 7.5f);
    const float seitenverh = w / std::max(h, 1.0f);
    const Color WEISS{245, 248, 252, 255};

    // -------------------------------------------------------------------------
    // 1. Kompakte Boss-Plaketten (Name, HP-Balken & Schwachstellen-Status) & Sentry-Marken
    //    Blendet nahe der Bildmitte / im ADS weich ab, damit Kopfschüsse nie verdeckt werden.
    // -------------------------------------------------------------------------
    if (!ctx.hardcore && !ctx.zusatz.scoreboardOffen) {
        for (const SoldatZustand& g : z.soldaten) {
            if (!g.lebt || g.puppe || !istBossGegner(g.typ)) continue;
            const float dist = laenge(g.figur.pos - ctx.kamera.auge);
            if (dist > 34.0f) continue;

            const float kopfY = g.typ == GegnerTyp::KommandantVex
                                    ? (2.20f * std::max(1.0f, g.figur.fuelle))
                                    : (g.typ == GegnerTyp::Juggernaut ? 2.44f
                                    : (g.typ == GegnerTyp::Pyromane ? 2.34f : 2.24f));
            float px = 0.0f, py = 0.0f;
            if (!projiziere(ctx.kamera, seitenverh, g.figur.pos + Vec3{0.0f, kopfY, 0.0f}, &px, &py)) continue;
            const float sx = px * w;
            const float sy = py * h;
            if (sx < 50.0f * m || sx > w - 50.0f * m || sy < 40.0f * m || sy > h - 60.0f * m) continue;

            const float mitteAbst = std::hypot(sx - mx, sy - my);
            // Nahe am Blickfeld oder gerade getroffen -> sichtbar; ganz weit am Rand sanft abblenden.
            const float sichtRadius = 0.44f * w;
            if (mitteAbst > sichtRadius && g.trefferBlitz <= 0.01f) continue;

            float deck = std::clamp(1.0f - (dist - 22.0f) / 12.0f, 0.40f, 0.92f);
            if (s.zielAnteil > 0.30f && mitteAbst < 110.0f * m) {
                deck *= std::clamp((mitteAbst - 30.0f * m) / (80.0f * m), 0.22f, 1.0f);
            }

            const char* icon = "gegner_juggernaut";
            std::string name = T("sandkasten.gegner_juggernaut", "Juggernaut");
            Color akzent{255, 206, 72, 255};
            std::string zusatzStatus;
            Color zusatzFarbe = WEISS;
            float miniBalken = -1.0f;
            if (g.typ == GegnerTyp::Pyromane) {
                icon = "gegner_pyromane";
                name = T("bosse.pyromane_name", "Pyromane");
                akzent = Color{255, 138, 52, 255};
                zusatzStatus = g.tankIntakt ? T("bosse.tank_intakt", "Tank intakt")
                                            : T("bosse.tank_defekt", "Tank zerstört");
                zusatzFarbe = g.tankIntakt ? Color{255, 162, 68, 255} : Color{168, 174, 184, 215};
            } else if (g.typ == GegnerTyp::Phantom) {
                icon = "gegner_phantom";
                name = T("bosse.phantom_name", "Phantom");
                akzent = Color{96, 245, 200, 255};
            } else if (g.typ == GegnerTyp::Techniker) {
                icon = "gegner_techniker";
                name = T("bosse.techniker_name", "Techniker");
                akzent = Color{88, 198, 255, 255};
                zusatzStatus = g.drohneAktiv ? T("bosse.drohne_schild", "Schutz-Drohne")
                                             : T("bosse.drohne_aus", "Drohne zerstört");
                zusatzFarbe = g.drohneAktiv ? Color{102, 226, 255, 255} : Color{255, 136, 118, 220};
                if (g.drohneAktiv) miniBalken = std::clamp(g.drohneHpAnteil, 0.0f, 1.0f);
            } else if (g.typ == GegnerTyp::KommandantVex) {
                if (z.vex.aktiv) continue; // Kommandant VEX nutzt die große Endboss-Lebensleiste oben am Bildschirm.
                icon = "gegner_vex";
                name = T("bosse.vex_name", "Kommandant VEX");
                akzent = Color{255, 68, 52, 255};
            }

            const float gName = std::max(12.0f, std::round(0.68f * ctx.klein));
            const float gSub = std::max(10.5f, std::round(0.56f * ctx.klein));
            const float symH = std::round(13.5f * m);
            const float hpAnteil = std::clamp(g.gesundheit / std::max(g.maxGesundheit, 1.0f), 0.0f, 1.0f);
            const float kopfB = sym.breite(icon, symH) + 5.0f * m + ctx.anzeige.textBreite(name, gName);
            const float subB = zusatzStatus.empty() ? 0.0f : ctx.anzeige.textBreite(zusatzStatus, gSub);
            const float boxB = std::max({104.0f * m, kopfB + 16.0f * m, subB + 16.0f * m});
            const float boxH = (zusatzStatus.empty() ? 27.0f : (miniBalken >= 0.0f ? 42.0f : 38.0f)) * m;
            const float bx = sx - 0.5f * boxB;
            const float by = sy - boxH - 4.0f * m;

            DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, mitDeckkraft(Color{9, 13, 19, 178}, deck));
            DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 2.5f * m), boxH}, mitDeckkraft(akzent, deck));
            DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, 1.0f, mitDeckkraft(akzent, 0.45f * deck));

            float ix = bx + 7.0f * m;
            ix += sym.zeichneMitSchatten(icon, ix, by + 3.5f * m, symH, mitDeckkraft(akzent, deck)) + 5.0f * m;
            ctx.anzeige.text(name, ix, by + 3.0f * m, gName, mitDeckkraft(WEISS, deck));

            const float barX = bx + 7.0f * m;
            const float barY = by + 18.5f * m;
            const float barB = boxB - 14.0f * m;
            const float barH = std::max(3.5f, 4.0f * m);
            DrawRectangleRec(Rectangle{barX, barY, barB, barH}, mitDeckkraft(Color{0, 0, 0, 175}, deck));
            DrawRectangleRec(Rectangle{barX, barY, barB * hpAnteil, barH}, mitDeckkraft(akzent, deck));

            if (!zusatzStatus.empty()) {
                const float subY = barY + barH + 3.0f * m;
                ctx.anzeige.text(zusatzStatus, barX, subY, gSub, mitDeckkraft(zusatzFarbe, deck));
                if (miniBalken >= 0.0f) {
                    const float dY = subY + gSub + 2.0f * m;
                    DrawRectangleRec(Rectangle{barX, dY, barB, std::max(2.0f, 2.5f * m)}, mitDeckkraft(Color{0, 0, 0, 160}, deck));
                    DrawRectangleRec(Rectangle{barX, dY, barB * miniBalken, std::max(2.0f, 2.5f * m)},
                                     mitDeckkraft(Color{102, 226, 255, 255}, deck));
                }
            }
        }

        // Aktive Sentry Guns: dezente, rahmenlose Mikro-HP-Leiste (nur bei Schaden, Treffer oder im Zielbereich,
        // damit mehrere Geschütze niemals den Bildschirm verdecken; 3D-Laser, Bake & Aggro-Halo markieren das Geschütz).
        for (const SentryZustand& sg : z.sentries) {
            if (sg.gesundheit <= 0.0f) continue;
            const bool prio = sg.prioAktiv;
            const float dist = laenge(sg.ort - ctx.kamera.auge);
            const float maxDist = prio ? 26.0f : 22.0f;
            if (dist > maxDist) continue;
            float px = 0.0f, py = 0.0f;
            if (!projiziere(ctx.kamera, seitenverh, sg.ort + Vec3{0.0f, SENTRY_HOEHE + 0.22f, 0.0f}, &px, &py)) continue;
            const float sx = px * w;
            const float sy = py * h;
            if (sx < 36.0f * m || sx > w - 36.0f * m || sy < 36.0f * m || sy > h - 36.0f * m) continue;

            const float hpAnt = std::clamp(sg.gesundheit / std::max(sg.gesundheitMax, 1.0f), 0.0f, 1.0f);
            const float mitteAbst = std::hypot(sx - mx, sy - my);
            const bool beschaedigt = hpAnt < 0.995f;
            const bool getroffen = sg.trefferBlitz > 0.01f;
            const bool anvisiert = mitteAbst <= 110.0f * m && dist <= 18.0f;
            if (!beschaedigt && !getroffen && !anvisiert) continue;
            if (!getroffen && mitteAbst > 0.34f * w) continue;

            const float distFaktor = std::clamp(1.0f - (dist - 6.0f) / std::max(maxDist - 6.0f, 1.0f), 0.0f, 1.0f);
            float deck = (beschaedigt || getroffen) ? (0.42f + 0.36f * distFaktor) : (0.28f + 0.34f * distFaktor);
            if (!beschaedigt && !getroffen && s.zielAnteil > 0.30f && mitteAbst < 70.0f * m) {
                deck *= 0.65f;
            }
            const Color sFarbe = prio ? Color{255, 72, 62, 255} : Color{255, 152, 74, 255};
            const float barB = (28.0f + 14.0f * distFaktor) * m;
            const float barH = std::max(2.5f, 3.2f * m);
            const float bx = sx - 0.5f * barB;
            const float by = sy - barH;
            DrawRectangleRec(Rectangle{bx - 1.0f, by - 1.0f, barB + 2.0f, barH + 2.0f},
                             mitDeckkraft(Color{8, 10, 14, 150}, deck));
            DrawRectangleRec(Rectangle{bx, by, barB * hpAnt, barH}, mitDeckkraft(sFarbe, deck));
        }
    }

    // -------------------------------------------------------------------------
    // 2. EMP-Störung (Techniker): Scanlines, Glitch-Balken, HUD-Störung & Warnbanner
    // -------------------------------------------------------------------------
    if (!s.tot && !s.ausgeblutet && s.empRest > 0.01f) {
        const float empStaerke = std::clamp(s.empRest / 0.70f, 0.0f, 1.0f);
        const float empRaster = std::floor(t * 22.0f);
        const float flacker = 0.72f + 0.28f * std::sin(t * 43.0f);
        const Color cyan{68, 224, 255, 255};
        const Color blau{26, 128, 225, 255};

        // Dezente bläulich-elektrische Tönung + Scanlines über den gesamten Bildschirm
        DrawRectangle(0, 0, ctx.breite, ctx.hoehe, mitDeckkraft(blau, 0.075f * empStaerke * flacker));
        const int schritt = std::max(6, static_cast<int>(std::round(8.0f * m)));
        const int versatz = static_cast<int>(std::fmod(t * 95.0f, static_cast<float>(schritt)));
        const Color scanFarbe = mitDeckkraft(Color{130, 235, 255, 255}, 0.075f * empStaerke);
        for (int y = versatz; y < ctx.hoehe; y += schritt) {
            DrawRectangle(0, y, ctx.breite, std::max(1, static_cast<int>(std::round(1.5f * m))), scanFarbe);
        }

        // Deterministische horizontale Glitch-Störstreifen (Cyan / Weiß / Violett)
        for (int i = 0; i < 8; ++i) {
            const float hSeed = std::sin(empRaster * 4.17f + static_cast<float>(i) * 11.31f);
            const float yNorm = 0.5f + 0.46f * hSeed;
            const float gy = yNorm * h;
            const float gh = (2.5f + static_cast<float>((i * 5) % 4) * 2.2f) * m;
            const float xShift = std::cos(empRaster * 6.7f + static_cast<float>(i) * 5.9f) * 0.22f * w;
            const float gb = (0.28f + 0.35f * std::fabs(std::sin(empRaster * 2.3f + static_cast<float>(i)))) * w;
            const float gx = std::clamp(0.5f * (w - gb) + xShift, 0.0f, w - gb);
            const Color gFarbe = (i % 3 == 0) ? Color{185, 248, 255, 255}
                                              : ((i % 3 == 1) ? cyan : Color{158, 122, 255, 255});
            DrawRectangleRec(Rectangle{gx, gy, gb, gh}, mitDeckkraft(gFarbe, (0.14f + 0.14f * empStaerke) * flacker));
        }

        // Dezentes HUD-Störflackern über den unteren HUD-Ecken (Gesundheit & Munition)
        const float eckB = 340.0f * m;
        const float eckH = 120.0f * m;
        for (int i = 0; i < 4; ++i) {
            const float dy = std::fabs(std::sin(empRaster * 8.3f + static_cast<float>(i) * 3.7f)) * eckH;
            const float sh = (3.0f + static_cast<float>(i % 2) * 3.0f) * m;
            DrawRectangleRec(Rectangle{rand, h - rand - eckH + dy, eckB * (0.55f + 0.45f * (i % 2)), sh},
                             mitDeckkraft(cyan, 0.18f * empStaerke * flacker));
            DrawRectangleRec(Rectangle{w - rand - eckB, h - rand - eckH + (eckH - dy), eckB * (0.60f + 0.35f * ((i + 1) % 2)), sh},
                             mitDeckkraft(cyan, 0.18f * empStaerke * flacker));
        }

        // Elektrische Rand-Vignette & gezackte blaue/türkise Blitz-Linien an den Bildschirmrändern
        const int randVig = static_cast<int>(0.085f * h);
        const Color empRand = mitDeckkraft(cyan, 0.22f * empStaerke * flacker);
        const Color empKlar{68, 224, 255, 0};
        DrawRectangleGradientV(0, 0, ctx.breite, randVig, empRand, empKlar);
        DrawRectangleGradientV(0, ctx.hoehe - randVig, ctx.breite, randVig, empKlar, empRand);
        DrawRectangleGradientH(0, 0, randVig, ctx.hoehe, empRand, empKlar);
        DrawRectangleGradientH(ctx.breite - randVig, 0, randVig, ctx.hoehe, empKlar, empRand);

        for (int b = 0; b < 6; ++b) {
            const bool links = (b % 2 == 0);
            const float basisY = (0.14f + 0.14f * static_cast<float>(b)) * h;
            const float startX = links ? 0.0f : w;
            const float dirX = links ? 1.0f : -1.0f;
            Vector2 prev{startX, basisY};
            for (int seg = 1; seg <= 4; ++seg) {
                const float dx = (14.0f + 12.0f * std::fabs(std::sin(empRaster * 3.9f + static_cast<float>(b * 5 + seg)))) * m;
                const float dy = std::cos(empRaster * 7.1f + static_cast<float>(b * 3 + seg * 7)) * 18.0f * m;
                const Vector2 next{prev.x + dirX * dx, prev.y + dy};
                ctx.anzeige.zeichneLinieAA(prev, next, (2.4f - 0.35f * static_cast<float>(seg)) * m,
                                           mitDeckkraft(seg % 2 == 0 ? Color{185, 250, 255, 255} : cyan,
                                                        0.65f * empStaerke * flacker));
                prev = next;
            }
        }

        // EMP-STÖRUNG Hinweis-Karte oben mittig (sauber unter obenBelegtBis)
        const int zehntel = std::max(1, static_cast<int>(std::ceil(s.empRest * 10.0f)));
        const std::string zeitStr = std::to_string(zehntel / 10) + "," + std::to_string(zehntel % 10);
        const std::string titel = T("bosse.emp_titel", "EMP-STÖRUNG");
        const std::string sub = Tf("bosse.emp_hinweis", "Optiken, HUD & Gadgets gestört  ·  {0} s", {zeitStr});
        const float g1 = 0.98f * ctx.klein;
        const float g2 = 0.78f * ctx.klein;
        const float symH = std::round(24.0f * m);
        const float symB = sym.breite("warnung", symH) + 10.0f * m;
        const float textB = std::max(ctx.anzeige.textBreite(titel, g1), ctx.anzeige.textBreite(sub, g2));
        const float padX = 16.0f * m;
        const float boxB = std::max(270.0f * m, padX * 2.0f + 5.0f * m + symB + textB);
        const float boxH = std::round(54.0f * m);
        const float glitchX = std::sin(empRaster * 17.3f) * 3.0f * m * empStaerke;
        const float bx = mx - 0.5f * boxB + glitchX;
        const float by = std::max(rand, ctx.anzeige.obenBelegtBis() + 6.0f * m);

        DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, Color{6, 16, 26, 224});
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), boxH}, cyan);
        DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, std::max(1.3f, 1.5f * m), mitDeckkraft(cyan, 0.65f + 0.35f * flacker));
        const float ix = bx + padX + 3.0f * m;
        sym.zeichneMitSchatten("warnung", ix, by + 0.5f * (boxH - symH) - 2.0f * m, symH, cyan);
        ctx.anzeige.text(titel, ix + symB, by + 7.0f * m, g1, Color{155, 242, 255, 255});
        ctx.anzeige.text(sub, ix + symB, by + 10.0f * m + g1, g2, mitDeckkraft(WEISS, 0.90f));
        const float maxEmp = ctx.zusatz.werte ? std::max(ctx.zusatz.werte->techniker.empDauer, 0.5f) : 2.5f;
        const float empAnteil = std::clamp(s.empRest / maxEmp, 0.0f, 1.0f);
        DrawRectangleRec(Rectangle{bx + 4.0f * m, by + boxH - 4.0f * m, (boxB - 8.0f * m) * empAnteil, 3.5f * m}, cyan);
        ctx.anzeige.belegeObenBis(by + boxH + 6.0f * m);
    }

    // -------------------------------------------------------------------------
    // 3. Techniker-Aggro-Twist: SENTRY-PRIORITÄTSZIEL! (roter Warnrahmen + Banner)
    // -------------------------------------------------------------------------
    if (!s.tot && !s.ausgeblutet && s.sentryZielAktiv) {
        const float rotPuls = 0.55f + 0.45f * std::sin(t * 11.5f);
        const Color alarmRot{255, 48, 42, 255};
        const Color alarmHell{255, 206, 118, 255};

        // Roter Warnrahmen am Bildschirmrand + taktische Zielerfassungs-Ecken
        const int vig = static_cast<int>(0.085f * h);
        const Color randAussen = mitDeckkraft(alarmRot, 0.32f * rotPuls);
        const Color randInnen{255, 48, 42, 0};
        DrawRectangleGradientV(0, 0, ctx.breite, vig, randAussen, randInnen);
        DrawRectangleGradientV(0, ctx.hoehe - vig, ctx.breite, vig, randInnen, randAussen);
        DrawRectangleGradientH(0, 0, vig, ctx.hoehe, randAussen, randInnen);
        DrawRectangleGradientH(ctx.breite - vig, 0, vig, ctx.hoehe, randInnen, randAussen);

        const float eckAbst = 22.0f * m;
        const float eckLen = 38.0f * m;
        const float eckDicke = std::max(2.5f, 3.0f * m);
        const Color eckFarbe = mitDeckkraft(alarmRot, 0.65f + 0.35f * rotPuls);
        // Oben links, oben rechts, unten links, unten rechts
        DrawRectangleRec(Rectangle{eckAbst, eckAbst, eckLen, eckDicke}, eckFarbe);
        DrawRectangleRec(Rectangle{eckAbst, eckAbst, eckDicke, eckLen}, eckFarbe);
        DrawRectangleRec(Rectangle{w - eckAbst - eckLen, eckAbst, eckLen, eckDicke}, eckFarbe);
        DrawRectangleRec(Rectangle{w - eckAbst - eckDicke, eckAbst, eckDicke, eckLen}, eckFarbe);
        DrawRectangleRec(Rectangle{eckAbst, h - eckAbst - eckDicke, eckLen, eckDicke}, eckFarbe);
        DrawRectangleRec(Rectangle{eckAbst, h - eckAbst - eckLen, eckDicke, eckLen}, eckFarbe);
        DrawRectangleRec(Rectangle{w - eckAbst - eckLen, h - eckAbst - eckDicke, eckLen, eckDicke}, eckFarbe);
        DrawRectangleRec(Rectangle{w - eckAbst - eckDicke, h - eckAbst - eckLen, eckDicke, eckLen}, eckFarbe);

        // Prominentes Warnbanner oben mittig
        const std::string titel = T("bosse.sentry_ziel_titel", "SENTRY-PRIORITÄTSZIEL!");
        const std::string sub = T("bosse.sentry_ziel_hinweis", "Alle aktiven Sentry Guns visieren dich an!");
        const float g1 = 1.00f * ctx.klein;
        const float g2 = 0.78f * ctx.klein;
        const float symH = std::round(24.0f * m);
        const float symB = sym.breite("ziel", symH) + 10.0f * m;
        const float textB = std::max(ctx.anzeige.textBreite(titel, g1), ctx.anzeige.textBreite(sub, g2));
        const float padX = 16.0f * m;
        const float boxB = std::max(310.0f * m, padX * 2.0f + 5.0f * m + symB + textB);
        const float boxH = std::round(52.0f * m);
        const float bx = mx - 0.5f * boxB;
        const float by = std::max(rand, ctx.anzeige.obenBelegtBis() + 6.0f * m);

        DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, Color{34, 8, 10, 228});
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, alarmRot);
        DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, std::max(1.5f, 1.8f * m), mitDeckkraft(alarmRot, 0.70f + 0.30f * rotPuls));
        const float ix = bx + padX + 4.0f * m;
        sym.zeichneMitSchatten("ziel", ix, by + 0.5f * (boxH - symH), symH, alarmRot);
        ctx.anzeige.text(titel, ix + symB, by + 7.0f * m, g1, Color{255, 112, 98, 255});
        ctx.anzeige.text(sub, ix + symB, by + 10.0f * m + g1, g2, alarmHell);
        ctx.anzeige.belegeObenBis(by + boxH + 6.0f * m);
    }

    // -------------------------------------------------------------------------
    // 4. Phantom-Betäubung (0,5 s Stun nach Teleport-Überfall): Rand-Vignette, Flash & „BETÄUBT“
    // -------------------------------------------------------------------------
    if (!s.tot && !s.ausgeblutet && s.betaebtRest > 0.01f) {
        const float stunMax = ctx.zusatz.werte ? std::max(ctx.zusatz.werte->phantom.betaebungDauer, 0.2f) : 0.5f;
        const float anteil = std::clamp(s.betaebtRest / stunMax, 0.0f, 1.0f);
        const float blitz = std::clamp((anteil - 0.65f) / 0.35f, 0.0f, 1.0f);

        // Kurzer Blend-/Schock-Blitz + dunkle Desorientierungs-Vignette an allen Rändern
        if (blitz > 0.01f) {
            DrawRectangle(0, 0, ctx.breite, ctx.hoehe, mitDeckkraft(Color{195, 255, 240, 255}, 0.20f * blitz));
        }
        const int vig = static_cast<int>(0.20f * h);
        const Color randDunkel = mitDeckkraft(Color{10, 28, 34, 255}, 0.78f * anteil);
        const Color randKlar{10, 28, 34, 0};
        DrawRectangleGradientV(0, 0, ctx.breite, vig, randDunkel, randKlar);
        DrawRectangleGradientV(0, ctx.hoehe - vig, ctx.breite, vig, randKlar, randDunkel);
        DrawRectangleGradientH(0, 0, vig, ctx.hoehe, randDunkel, randKlar);
        DrawRectangleGradientH(ctx.breite - vig, 0, vig, ctx.hoehe, randKlar, randDunkel);

        // Desorientierungs-Doppelring um die Bildmitte (lässt Mitte frei, um den Katana-Angriff zu sehen!)
        const float rRing = (0.14f + 0.04f * (1.0f - anteil)) * h;
        const Color schockCyan = mitDeckkraft(Color{110, 250, 212, 255}, 0.42f * anteil);
        ctx.anzeige.zeichneRingAA(Vector2{mx, my}, rRing, rRing + 4.0f * m, 0.0f, 360.0f, schockCyan, 2.5f * m);
        ctx.anzeige.zeichneRingAA(Vector2{mx, my}, rRing + 10.0f * m, rRing + 12.5f * m, 0.0f, 360.0f,
                                  mitDeckkraft(Color{230, 255, 248, 255}, 0.25f * anteil), 1.5f * m);

        // Prägnanter „BETÄUBT“-Hinweis über dem Fadenkreuz
        const std::string titel = T("bosse.betaebt_titel", "BETÄUBT");
        const std::string sub = T("bosse.betaebt_hinweis", "Phantom-Überfall!");
        const float g1 = 1.15f * ctx.mittel;
        const float g2 = 0.88f * ctx.klein;
        const float tw1 = ctx.anzeige.textBreite(titel, g1);
        const float tw2 = ctx.anzeige.textBreite(sub, g2);
        const float boxB = std::max(tw1, tw2) + 42.0f * m;
        const float boxH = g1 + g2 + 26.0f * m;
        const float bx = mx - 0.5f * boxB;
        const float by = my - 155.0f * m - 0.5f * boxH;
        const Color akzent{96, 245, 200, 255};
        ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, boxB, boxH}, 0.22f, std::max(1.5f, 1.8f * m),
                                          mitDeckkraft(Color{8, 20, 24, 224}, 0.85f + 0.15f * anteil),
                                          mitDeckkraft(akzent, 0.90f));
        ctx.anzeige.textKontur(titel, mx - 0.5f * tw1, by + 8.0f * m, g1, akzent);
        ctx.anzeige.text(sub, mx - 0.5f * tw2, by + 11.0f * m + g1, g2, WEISS);
        DrawRectangleRec(Rectangle{bx + 12.0f * m, by + boxH - 6.0f * m, (boxB - 24.0f * m) * anteil, 3.5f * m}, akzent);
    }

    // -------------------------------------------------------------------------
    // 5. Schwachstellen-Callouts: „TANK ZERSTÖRT!“ (Pyromane) & „DROHNE ZERSTÖRT!“ (Techniker)
    // -------------------------------------------------------------------------
    auto zeichneSchwachstellenBanner = [&](float seit, const std::string& titel, const std::string& info, Color farbe,
                                           float yVersatz) {
        if (seit < 0.0f || seit >= 3.0f) return;
        const float ein = std::clamp(seit / 0.14f, 0.0f, 1.0f);
        const float aus = 1.0f - std::clamp((seit - 2.35f) / 0.65f, 0.0f, 1.0f);
        const float deck = ein * aus;
        if (deck <= 0.01f) return;

        const float g1 = 1.02f * ctx.klein;
        const float g2 = 0.80f * ctx.klein;
        const float symH = std::round(24.0f * m);
        const float symB = sym.breite("explosion", symH) + 10.0f * m;
        const float textB = std::max(ctx.anzeige.textBreite(titel, g1), ctx.anzeige.textBreite(info, g2));
        const float padX = 16.0f * m;
        const float boxB = padX * 2.0f + 5.0f * m + symB + textB;
        const float boxH = std::round(50.0f * m);
        const float bx = mx - 0.5f * boxB;
        const float by = my - 196.0f * m + yVersatz - (1.0f - ein) * 14.0f * m;

        DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, mitDeckkraft(Color{14, 14, 20, 224}, deck));
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), boxH}, mitDeckkraft(farbe, deck));
        DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, std::max(1.2f, 1.4f * m), mitDeckkraft(farbe, 0.82f * deck));
        const float ix = bx + padX + 3.0f * m;
        sym.zeichneMitSchatten("explosion", ix, by + 0.5f * (boxH - symH), symH, mitDeckkraft(farbe, deck));
        ctx.anzeige.textKontur(titel, ix + symB, by + 6.0f * m, g1, mitDeckkraft(farbe, deck));
        ctx.anzeige.text(info, ix + symB, by + 9.0f * m + g1, g2, mitDeckkraft(WEISS, 0.92f * deck));
    };

    float calloutY = 0.0f;
    if (ctx.zusatz.tankZerstoertSeit >= 0.0f && ctx.zusatz.tankZerstoertSeit < 3.0f) {
        zeichneSchwachstellenBanner(ctx.zusatz.tankZerstoertSeit, T("bosse.tank_zerstoert", "TANK ZERSTÖRT!"),
                                    T("bosse.tank_zerstoert_info", "Pyromane taumelt · Flammenwerfer ausgefallen"),
                                    Color{255, 148, 52, 255}, calloutY);
        calloutY -= 58.0f * m;
    }
    if (ctx.zusatz.drohneZerstoertSeit >= 0.0f && ctx.zusatz.drohneZerstoertSeit < 3.0f) {
        zeichneSchwachstellenBanner(ctx.zusatz.drohneZerstoertSeit, T("bosse.drohne_zerstoert", "DROHNE ZERSTÖRT!"),
                                    T("bosse.drohne_zerstoert_info", "Techniker verwundbar · Sentry-Aggro ausgelöst!"),
                                    ctx.zusatz.drohneSelbstZerstoert ? Color{255, 84, 68, 255} : Color{88, 212, 255, 255},
                                    calloutY);
    }
}

namespace {

std::string vexBuffText(VexBuffArt art) {
    switch (art) {
    case VexBuffArt::Schaden: return T("vex.buff_schaden", "+25 % Schaden");
    case VexBuffArt::Tempo: return T("vex.buff_tempo", "+20 % Lauftempo");
    case VexBuffArt::Feuerrate: return T("vex.buff_feuerrate", "+20 % Feuerrate");
    case VexBuffArt::Nachladen: return T("vex.buff_nachladen", "+30 % Nachladetempo");
    case VexBuffArt::Keiner: break;
    }
    return T("vex.buff_unbekannt", "Kampf-Bonus");
}

std::string vexLeibwaechterName(int typ) {
    switch (static_cast<GegnerTyp>(typ)) {
    case GegnerTyp::Pyromane: return T("bosse.pyromane_name", "Pyromane");
    case GegnerTyp::Phantom: return T("bosse.phantom_name", "Phantom");
    case GegnerTyp::Techniker: return T("bosse.techniker_name", "Techniker");
    case GegnerTyp::Juggernaut: return T("sandkasten.gegner_juggernaut", "Juggernaut");
    default: return T("bosse.boss_tag", "BOSS");
    }
}

std::string vexModulName(int teil) {
    if (teil == TEIL_VEX_RAKETENWERFER) return T("vex.modul_raketen", "RAKETEN");
    if (teil == TEIL_VEX_MODUL_LINKS) return T("vex.modul_links", "ENERGIE L");
    if (teil == TEIL_VEX_MODUL_RECHTS) return T("vex.modul_rechts", "ENERGIE R");
    if (teil == TEIL_VEX_PANZERUNG) return T("vex.modul_panzerung", "PANZERUNG");
    return T("vex.name", "Kommandant VEX");
}

std::string vexUntertitelText(int linie) {
    switch (linie) {
    case 1: return T("vex.stimme_landung", "Commander VEX on the ground. Eliminate them.");
    case 2: return T("vex.stimme_phase2", "Enough games. Purging armor. Siege protocol active.");
    case 3: return T("vex.stimme_phase3", "Overdrive engaged. I will crush you myself!");
    case 4: return T("vex.stimme_laser", "Target locked. Nowhere to hide.");
    case 5: return T("vex.stimme_raketen", "Missiles away.");
    case 6: return T("vex.stimme_stromausfall", "Cut the power. Fight in the dark.");
    case 7: return T("vex.stimme_schild", "Shields at maximum.");
    case 8: return T("vex.stimme_modul", "Critical hit... that won't save you.");
    case 9: return T("vex.stimme_leibwaechter", "Escort unit, deploy! Finish them!");
    case 10: return T("vex.stimme_tod", "Reactor... failing... impossible!");
    default: return {};
    }
}

} // namespace

void zeichneHudVex(const HudKontext& ctx) {
    if (ctx.schiessstand) return;
    const SpielZustand& z = ctx.z;
    const SpielerZustand& s = z.spieler;
    const VexZustand& vx = z.vex;
    if (z.wellen.phase == WellenPhase::Ende) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.breite);
    const float h = static_cast<float>(ctx.hoehe);
    const float mx = 0.5f * w;
    const float my = 0.5f * h;
    const float rand = 26.0f * m;
    const float t = static_cast<float>(ctx.spielzeit);
    const float puls = 0.5f + 0.5f * std::sin(t * 6.5f);
    const Color WEISS{246, 248, 252, 255};
    const Color DUNKEL{10, 13, 19, 224};

    // -------------------------------------------------------------------------
    // 1. Schlanke, moderne Endboss-Lebensleiste oben am Bildschirm (AAA-Stil:
    //    freischwebend, große lesbare Typografie, 14-px-HP-Balken mit 33%/66%-
    //    Trennkerben, bündiger Cyan-Schildstreifen & luftige 1-Zeilen-Module)
    // -------------------------------------------------------------------------
    if (vx.aktiv && !ctx.zusatz.scoreboardOffen) {
        const int phase = std::clamp<int>(vx.phase, 1, 3);
        Color phaseFarbe{255, 188, 104, 255};
        Color hpFarbe{226, 56, 44, 255};
        std::string phaseLabel = T("vex.phase_1", "PHASE 1");
        if (phase == 2) {
            phaseFarbe = Color{118, 234, 255, 255};
            hpFarbe = Color{240, 102, 42, 255};
            phaseLabel = T("vex.phase_2", "PHASE 2 · SCHILD & RAKETEN");
        } else if (phase >= 3) {
            phaseFarbe = Color{255, 102, 90, 255};
            hpFarbe = Color{255, 38, 46, 255};
            phaseLabel = T("vex.phase_3", "PHASE 3 · OVERDRIVE");
        }

        const bool zeigeSchild = vx.schildAktiv || vx.schild > 0.5f;
        const float barB = std::min(w - 140.0f * m, 680.0f * m);
        const float barX = mx - 0.5f * barB;
        const float kopfY = std::max(rand, ctx.anzeige.obenBelegtBis() + 8.0f * m);

        // Große, entspannt lesbare Kopfzeile direkt über dem Balken (Icon + Name + Phase links, HP rechts)
        const float symH = std::round(22.0f * m);
        const float gName = std::max(15.0f, std::round(23.0f * m));
        const float gHp = std::max(14.5f, std::round(21.0f * m));
        float gPhase = std::max(12.5f, std::round(16.5f * m));
        const float kopfH = std::max({symH, gName, gHp});

        const std::string bossName = T("vex.name", "Kommandant VEX");
        const float hpMax = std::max(vx.gesundheitMax, 1.0f);
        const float hpAnteil = std::clamp(vx.gesundheit / hpMax, 0.0f, 1.0f);
        const int hpJetztInt = std::max(0, static_cast<int>(std::ceil(vx.gesundheit)));
        const int hpMaxInt = std::max(1, static_cast<int>(std::lround(hpMax)));
        const std::string hpStr = std::to_string(hpJetztInt) + " / " + std::to_string(hpMaxInt);
        const float hpW = ctx.anzeige.textBreite(hpStr, gHp);
        const float hpX = barX + barB - hpW;

        // Zarter dunkler Lesbarkeits-Schleier hinter Balken & Kopfzeile (kein klobiger Kasten!)
        const float hpH = std::max(10.0f, std::round(14.0f * m));
        const float schildGap = zeigeSchild ? std::max(2.0f, std::round(2.5f * m)) : 0.0f;
        const float schildH = zeigeSchild ? std::max(5.0f, std::round(6.5f * m)) : 0.0f;
        const float gMod = std::max(12.5f, std::round(15.5f * m));
        const float hpY = kopfY + kopfH + 5.0f * m;
        const float unterBalkenY = hpY + hpH + schildGap + schildH;
        const float modY = unterBalkenY + 7.0f * m;
        const float gesamtUnten = modY + gMod;
        DrawRectangleGradientV(static_cast<int>(barX - 20.0f * m), static_cast<int>(kopfY - 7.0f * m),
                               static_cast<int>(barB + 40.0f * m),
                               static_cast<int>((gesamtUnten - kopfY) + 16.0f * m), Color{8, 11, 16, 162},
                               Color{8, 11, 16, 40});

        // Links: Symbol + großer Name + farbiger Phasen-Akzenttext (ohne Kasten drumherum)
        float lx = barX;
        lx += sym.zeichneMitSchatten("gegner_vex", lx, kopfY + 0.5f * (kopfH - symH), symH, phaseFarbe) + 9.0f * m;
        ctx.anzeige.textKontur(bossName, lx, kopfY + 0.5f * (kopfH - gName), gName, WEISS);
        lx += ctx.anzeige.textBreite(bossName, gName) + 12.0f * m;

        const std::string phaseMitTrenner = std::string("·  ") + phaseLabel;
        const float phaseFrei = hpX - lx - 14.0f * m;
        float phaseW = ctx.anzeige.textBreite(phaseMitTrenner, gPhase);
        if (phaseFrei > 30.0f * m) {
            if (phaseW > phaseFrei && phaseW > 1.0f) {
                gPhase = std::max(11.0f, gPhase * (phaseFrei / phaseW));
            }
            ctx.anzeige.textKontur(phaseMitTrenner, lx, kopfY + 0.5f * (kopfH - gPhase) + 1.0f * m, gPhase, phaseFarbe);
        }

        // Rechtsbündig: große, klar lesbare HP-Zahl (auch für 12000 / 12000 oder 45000 / 45000)
        ctx.anzeige.textKontur(hpStr, hpX, kopfY + 0.5f * (kopfH - gHp), gHp, WEISS);

        // Schlanker, edler HP-Balken (14 * m hoch) mit dezentem Schatten und 33%-/66%-Trennkerben
        if (phase >= 3 || vx.ueberhitzt) {
            DrawRectangleRec(Rectangle{barX - 2.0f * m, hpY - 2.0f * m, barB + 4.0f * m, hpH + 4.0f * m},
                             mitDeckkraft(phaseFarbe, 0.18f + 0.14f * puls));
        }
        DrawRectangleRec(Rectangle{barX, hpY + 2.0f * m, barB, hpH}, Color{0, 0, 0, 120});
        DrawRectangleRec(Rectangle{barX, hpY, barB, hpH}, Color{DUNKEL.r, DUNKEL.g, DUNKEL.b, 212});
        if (hpAnteil > 0.001f) {
            const Color fuell =
                (phase >= 3 || vx.ueberhitzt)
                    ? Color{255, static_cast<unsigned char>(38.0f + 22.0f * puls), 46, 255}
                    : hpFarbe;
            DrawRectangleRec(Rectangle{barX, hpY, barB * hpAnteil, hpH}, fuell);
            DrawRectangleRec(Rectangle{barX, hpY, barB * hpAnteil, std::max(1.5f, 2.2f * m)},
                             Color{255, 236, 220, 92});
        }
        DrawRectangleLinesEx(Rectangle{barX, hpY, barB, hpH}, 1.0f, Color{255, 255, 255, 68});

        // Zwei kontrastreiche, saubere Phasen-Trennkerben bei 33 % und 66 % (ohne winzige Zahlen!)
        const float p3Schwelle =
            ctx.zusatz.werte ? std::clamp(ctx.zusatz.werte->kommandantVex.phase3Schwelle, 0.05f, 0.85f) : 0.33f;
        const float p2Schwelle =
            ctx.zusatz.werte ? std::clamp(ctx.zusatz.werte->kommandantVex.phase2Schwelle, 0.10f, 0.90f) : 0.66f;
        const float schwellen[2] = {p3Schwelle, p2Schwelle};
        for (int i = 0; i < 2; ++i) {
            const float tx = std::round(barX + barB * schwellen[i]);
            DrawRectangleRec(Rectangle{tx - 2.0f * m, hpY - 1.5f * m, 4.0f * m, hpH + 3.0f * m}, Color{8, 10, 14, 235});
            DrawRectangleRec(Rectangle{tx - 0.9f * m, hpY - 2.0f * m, 1.8f * m, hpH + 4.0f * m},
                             Color{255, 234, 174, 242});
        }

        // Schlanker, leuchtender Cyan-Schildstreifen direkt bündig unter dem HP-Balken (ohne winzigen Text darin)
        if (zeigeSchild) {
            const float sy = hpY + hpH + schildGap;
            const float sMax = std::max(vx.schildMax, 1.0f);
            const float sAnteil = std::clamp(vx.schild / sMax, 0.0f, 1.0f);
            const Color cyan{66, 226, 255, 255};
            DrawRectangleRec(Rectangle{barX, sy, barB, schildH}, Color{8, 18, 28, 212});
            if (sAnteil > 0.001f) {
                DrawRectangleRec(Rectangle{barX, sy, barB * sAnteil, schildH}, mitDeckkraft(cyan, 0.88f + 0.12f * puls));
                DrawRectangleRec(Rectangle{barX, sy, barB * sAnteil, std::max(1.0f, 1.5f * m)},
                                 Color{220, 252, 255, 160});
            }
            DrawRectangleLinesEx(Rectangle{barX, sy, barB, schildH}, 1.0f, mitDeckkraft(cyan, 0.72f));
        }

        // Luftige, gut lesbare 1-Zeilen-Statusleiste unter dem Balken:
        // ● RAKETEN   ● ENERGIE L   ● ENERGIE R   ● PANZERUNG  (+ rechts SCHILD 2400 wenn aktiv)
        struct ModulEintrag {
            std::uint8_t bit;
            std::string label;
            Color farbe;
        };
        const ModulEintrag module[4] = {
            {0x01u, T("vex.modul_raketen", "RAKETEN"), Color{255, 146, 64, 255}},
            {0x02u, T("vex.modul_links", "ENERGIE L"), Color{78, 222, 255, 255}},
            {0x04u, T("vex.modul_rechts", "ENERGIE R"), Color{78, 222, 255, 255}},
            {0x08u, T("vex.modul_panzerung", "PANZERUNG"), Color{250, 210, 86, 255}},
        };

        std::string schildText;
        float schildTextW = 0.0f;
        if (zeigeSchild) {
            schildText = std::string(T("vex.schild_label", "SCHILD")) + " " +
                         std::to_string(std::max(0, static_cast<int>(std::ceil(vx.schild))));
            schildTextW = ctx.anzeige.textBreite(schildText, gMod);
        }

        const float dotR = std::max(3.0f, 3.8f * m);
        const float dotGap = 6.0f * m;
        float itemGap = 18.0f * m;
        float gModAkt = gMod;
        auto berechneModGesamt = [&](float g, float gap) {
            float sum = 0.0f;
            for (int i = 0; i < 4; ++i) {
                sum += dotR * 2.0f + dotGap + ctx.anzeige.textBreite(module[i].label, g);
                if (i < 3) sum += gap;
            }
            return sum;
        };
        const float modFrei = zeigeSchild ? (barB - schildTextW - 18.0f * m) : barB;
        float modGesamtB = berechneModGesamt(gModAkt, itemGap);
        if (modGesamtB > modFrei && modGesamtB > 1.0f) {
            itemGap = 11.0f * m;
            modGesamtB = berechneModGesamt(gModAkt, itemGap);
            if (modGesamtB > modFrei && modGesamtB > 1.0f) {
                gModAkt = std::max(11.0f, gModAkt * (modFrei / modGesamtB));
                modGesamtB = berechneModGesamt(gModAkt, itemGap);
            }
        }

        float mxMod = zeigeSchild ? barX : (mx - 0.5f * modGesamtB);
        const float midModY = modY + 0.5f * gModAkt;
        for (int i = 0; i < 4; ++i) {
            const bool intakt = (vx.modulMaske & module[i].bit) != 0u;
            const Color punktFarbe = intakt ? module[i].farbe : Color{112, 118, 130, 155};
            ctx.anzeige.zeichneKreisAA(Vector2{mxMod + dotR, midModY}, dotR, punktFarbe);
            mxMod += dotR * 2.0f + dotGap;
            const float tw = ctx.anzeige.textBreite(module[i].label, gModAkt);
            if (intakt) {
                ctx.anzeige.textKontur(module[i].label, mxMod, modY, gModAkt, WEISS);
            } else {
                ctx.anzeige.text(module[i].label, mxMod, modY, gModAkt, Color{156, 162, 174, 178});
                ctx.anzeige.zeichneLinieAA(Vector2{mxMod - 1.5f * m, midModY}, Vector2{mxMod + tw + 1.5f * m, midModY},
                                           std::max(1.3f, 1.5f * m), Color{226, 72, 64, 212});
            }
            mxMod += tw + itemGap;
        }
        if (zeigeSchild) {
            ctx.anzeige.textKontur(schildText, barX + barB - schildTextW, modY, gMod, Color{130, 238, 255, 255});
        }

        ctx.anzeige.belegeObenBis(gesamtUnten + 8.0f * m);
    }

    // -------------------------------------------------------------------------
    // 2. VEX Stromausfall-Hack-Badge (wenn VEX die Arena verdunkelt)
    // -------------------------------------------------------------------------
    if (z.wellen.bossStromausfallRest > 0.05f && !ctx.zusatz.scoreboardOffen) {
        const int sek = std::max(1, static_cast<int>(std::ceil(z.wellen.bossStromausfallRest)));
        const std::string hackTxt = T("vex.stromausfall_hack", "VEX STROMAUSFALL-HACK") +
                                    std::string("  ·  ") + std::to_string(sek) + " s";
        const float g = std::max(12.0f, std::round(0.80f * ctx.klein));
        const float symH = std::round(1.12f * g);
        const float padX = 12.0f * m;
        const float pb = padX * 2.0f + 4.0f * m + sym.breite("event_stromausfall", symH) + 8.0f * m +
                         ctx.anzeige.textBreite(hackTxt, g);
        const float ph = std::round(28.0f * m);
        const float px = mx - 0.5f * pb;
        const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;
        const Color rot{255, 68, 56, 255};
        DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{24, 10, 12, 218});
        DrawRectangleRec(Rectangle{px, py, std::max(3.0f, 3.5f * m), ph}, rot);
        DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, std::max(1.1f, 1.2f * m), mitDeckkraft(rot, 0.58f + 0.38f * puls));
        float ix = px + padX + 3.0f * m;
        ix += sym.zeichneMitSchatten("event_stromausfall", ix, py + 0.5f * (ph - symH), symH, rot) + 8.0f * m;
        ctx.anzeige.text(hackTxt, ix, py + 0.5f * (ph - g), g, Color{255, 198, 178, 255});
        ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
    }

    // -------------------------------------------------------------------------
    // 3. Visuelle Ankündigungs-, Leibwächter-, Phasenwechsel-, Schildbruch-,
    //    Modul- und Sieges-Banner (sauber vertikal gestapelt ohne Überlappung)
    // -------------------------------------------------------------------------
    if (!ctx.zusatz.scoreboardOffen) {
        float bannerY = std::max(ctx.anzeige.obenBelegtBis() + 10.0f * m, 0.21f * h);
        const float maxBannerY = my - 46.0f * m;

        auto zeichneVexBanner = [&](const char* symName, const std::string& titel, const std::string& sub, Color farbe,
                                    float deck, bool grossTitel) {
            if (deck <= 0.01f || bannerY > maxBannerY) return;
            const float g1 = grossTitel ? (1.12f * ctx.mittel) : (0.98f * ctx.klein);
            const float g2 = std::max(12.0f, (grossTitel ? 0.86f : 0.78f) * ctx.klein);
            const float symH = std::round((grossTitel ? 32.0f : 22.0f) * m);
            const float symB = symName ? (sym.breite(symName, symH) + 12.0f * m) : 0.0f;
            const float textB = std::max(ctx.anzeige.textBreite(titel, g1),
                                         sub.empty() ? 0.0f : ctx.anzeige.textBreite(sub, g2));
            const float padX = (grossTitel ? 22.0f : 16.0f) * m;
            const float boxB = std::min(w - 80.0f * m, std::max((grossTitel ? 420.0f : 310.0f) * m, padX * 2.0f + 5.0f * m + symB + textB));
            const float boxH = std::round((sub.empty() ? (g1 + 18.0f * m) : (g1 + g2 + (grossTitel ? 26.0f : 20.0f) * m)));
            const float bx = mx - 0.5f * boxB;
            const float by = bannerY;

            ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, boxB, boxH}, 0.14f, std::max(1.3f, 1.5f * m),
                                              mitDeckkraft(Color{14, 12, 18, 228}, deck),
                                              mitDeckkraft(farbe, 0.82f * deck));
            DrawRectangleRec(Rectangle{bx + 1.0f, by + 4.0f * m, std::max(3.5f, 4.5f * m), boxH - 8.0f * m},
                             mitDeckkraft(farbe, deck));

            const float inhaltB = symB + textB;
            float ix = bx + 0.5f * (boxB - inhaltB);
            if (symName) {
                sym.zeichneMitSchatten(symName, ix, by + 0.5f * (boxH - symH), symH, mitDeckkraft(farbe, deck));
                ix += symB;
            }
            if (sub.empty()) {
                ctx.anzeige.textKontur(titel, ix, by + 0.5f * (boxH - g1), g1, mitDeckkraft(farbe, deck));
            } else {
                const float topPad = (grossTitel ? 10.0f : 8.0f) * m;
                ctx.anzeige.textKontur(titel, ix, by + topPad, g1, mitDeckkraft(farbe, deck));
                ctx.anzeige.text(sub, ix, by + topPad + g1 + 4.0f * m, g2, mitDeckkraft(WEISS, 0.94f * deck));
            }
            bannerY += boxH + 8.0f * m;
        };

        // 3a. Boss-Ankündigung (mind. 6,0 s nach VexAnkuendigung inkl. 4,5-s-Vorlauf vor dem Abstieg, plus solange landungAktiv)
        const bool zeigeAnk = vx.landungAktiv || (ctx.zusatz.vexAnkuendigungSeit >= 0.0f && ctx.zusatz.vexAnkuendigungSeit < 6.0f);
        if (zeigeAnk) {
            float deck = 1.0f;
            if (!vx.landungAktiv) {
                const float sZeit = ctx.zusatz.vexAnkuendigungSeit;
                deck = std::clamp(sZeit / 0.22f, 0.0f, 1.0f) * (1.0f - std::clamp((sZeit - 5.15f) / 0.85f, 0.0f, 1.0f));
            }
            if (!vx.aktiv && deck > 0.01f) {
                // Dramatischer roter Warn-Randglanz während der 4,5-s-Ruhe vor dem Sturm (vor dem Abstieg)
                const float rahmen = 10.0f * m;
                const Color warnGlanz = mitDeckkraft(Color{235, 42, 34, 255}, 0.16f * deck * (0.62f + 0.38f * puls));
                DrawRectangleRec(Rectangle{0.0f, 0.0f, w, rahmen}, warnGlanz);
                DrawRectangleRec(Rectangle{0.0f, h - rahmen, w, rahmen}, warnGlanz);
            }
            zeichneVexBanner("gegner_vex", T("vex.ankuendigung_titel", "KOMMANDANT VEX"),
                             T("vex.ankuendigung_untertitel", "Schwerer Exo-Anzug im Anflug – Position halten!"),
                             Color{255, 68, 52, 255}, deck, true);
        }

        // 3b. Leibwächter-Ansage (4,2 s nach VexLeibwaechterRuf)
        if (ctx.zusatz.vexLeibwaechterSeit >= 0.0f && ctx.zusatz.vexLeibwaechterSeit < 4.2f) {
            const float sZeit = ctx.zusatz.vexLeibwaechterSeit;
            const float deck = std::clamp(sZeit / 0.15f, 0.0f, 1.0f) * (1.0f - std::clamp((sZeit - 3.5f) / 0.7f, 0.0f, 1.0f));
            const std::string sub = Tf("vex.leibwaechter_untertitel", "Kommandant VEX ruft Verstärkung: {0}",
                                       {vexLeibwaechterName(ctx.zusatz.vexLeibwaechterTyp)});
            zeichneVexBanner("gegner_vex", T("vex.leibwaechter_titel", "LEIBWACHE ANGEFORDERT!"), sub,
                             Color{255, 178, 56, 255}, deck, false);
        }

        // 3c. Phasenwechsel (3,4 s)
        if (ctx.zusatz.vexPhaseWechselSeit >= 0.0f && ctx.zusatz.vexPhaseWechselSeit < 3.4f &&
            ctx.zusatz.vexPhaseWechselNr >= 2) {
            const float sZeit = ctx.zusatz.vexPhaseWechselSeit;
            const float deck = std::clamp(sZeit / 0.15f, 0.0f, 1.0f) * (1.0f - std::clamp((sZeit - 2.75f) / 0.65f, 0.0f, 1.0f));
            const bool p3 = ctx.zusatz.vexPhaseWechselNr >= 3;
            const std::string titel = p3 ? T("vex.phase_wechsel_3", "PHASE 3 – OVERDRIVE AKTIV!")
                                         : T("vex.phase_wechsel_2", "PHASE 2 – PANZERUNG ABGEWORFEN!");
            zeichneVexBanner("gegner_vex", titel, {}, p3 ? Color{255, 58, 48, 255} : Color{78, 214, 255, 255}, deck, false);
        }

        // 3d. Schildbruch (2,8 s)
        if (ctx.zusatz.vexSchildBruchSeit >= 0.0f && ctx.zusatz.vexSchildBruchSeit < 2.8f) {
            const float sZeit = ctx.zusatz.vexSchildBruchSeit;
            const float deck = std::clamp(sZeit / 0.12f, 0.0f, 1.0f) * (1.0f - std::clamp((sZeit - 2.2f) / 0.6f, 0.0f, 1.0f));
            zeichneVexBanner("explosion", T("vex.schild_bruch", "SCHILD DURCHBROCHEN!"), {}, Color{72, 226, 255, 255},
                             deck, false);
        }

        // 3e. Modul zerstört (3,0 s)
        if (ctx.zusatz.vexModulZerstoertSeit >= 0.0f && ctx.zusatz.vexModulZerstoertSeit < 3.0f) {
            const float sZeit = ctx.zusatz.vexModulZerstoertSeit;
            const float deck = std::clamp(sZeit / 0.12f, 0.0f, 1.0f) * (1.0f - std::clamp((sZeit - 2.35f) / 0.65f, 0.0f, 1.0f));
            const std::string titel = Tf("vex.modul_zerstoert", "MODUL ZERSTÖRT: {0}",
                                         {vexModulName(ctx.zusatz.vexModulZerstoertTeil)});
            zeichneVexBanner("explosion", titel, {}, Color{255, 166, 58, 255}, deck, false);
        }

        // 3f. Kommandant VEX besiegt (4,5 s)
        if (ctx.zusatz.vexBesiegtSeit >= 0.0f && ctx.zusatz.vexBesiegtSeit < 4.5f) {
            const float sZeit = ctx.zusatz.vexBesiegtSeit;
            const float deck = std::clamp(sZeit / 0.18f, 0.0f, 1.0f) * (1.0f - std::clamp((sZeit - 3.7f) / 0.8f, 0.0f, 1.0f));
            const VexBuffArt bArt = ctx.zusatz.vexBesiegtBuff > 0 ? static_cast<VexBuffArt>(ctx.zusatz.vexBesiegtBuff)
                                                                  : s.vexBuffArt;
            const std::string sub = Tf("vex.besiegt_untertitel", "2-Wellen-Siegerbuff aktiv: {0}", {vexBuffText(bArt)});
            zeichneVexBanner("gegner_vex", T("vex.besiegt_titel", "KOMMANDANT VEX BESIEGT!"), sub,
                             Color{255, 208, 66, 255}, deck, true);
        }
    }

    // -------------------------------------------------------------------------
    // 4. 2-Wellen-Siegerbuff HUD-Karte (unten links über untenLinksBis() gestapelt)
    // -------------------------------------------------------------------------
    if (!s.tot && !s.ausgeblutet && !ctx.zusatz.scoreboardOffen && s.vexBuffArt != VexBuffArt::Keiner &&
        s.vexBuffWellen > 0) {
        const Color gold{255, 206, 68, 255};
        const Color goldHell{255, 234, 150, 255};
        const std::string kopf = T("vex.buff_titel", "VEX-SIEGERBUFF");
        const std::string wertTxt = vexBuffText(s.vexBuffArt);
        const std::string wellenTxt =
            (s.vexBuffWellen == 1)
                ? T("vex.buff_welle_eins", "1 Welle übrig")
                : Tf("vex.buff_wellen", "{0} Wellen übrig", {std::to_string(static_cast<int>(s.vexBuffWellen))});

        const float gKopf = std::max(11.0f, std::round(0.68f * ctx.klein));
        const float gWert = std::max(13.0f, std::round(0.90f * ctx.klein));
        const float gWelle = std::max(10.5f, std::round(0.66f * ctx.klein));
        const float symH = std::round(24.0f * m);
        const float symB = sym.breite("gegner_vex", symH) + 10.0f * m;
        const float zeile1B = ctx.anzeige.textBreite(kopf, gKopf) + 14.0f * m + ctx.anzeige.textBreite(wellenTxt, gWelle) + 12.0f * m;
        const float zeile2B = ctx.anzeige.textBreite(wertTxt, gWert);
        const float boxB = std::max(276.0f * m, 24.0f * m + symB + std::max(zeile1B, zeile2B));
        const float boxH = std::round(50.0f * m);
        const float bx = 36.0f * m;
        const float by = ctx.anzeige.untenLinksBis() - boxH;

        ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, boxB, boxH}, 0.16f, std::max(1.3f, 1.4f * m),
                                          Color{16, 15, 10, 224}, mitDeckkraft(gold, 0.72f + 0.22f * puls));
        DrawRectangleRec(Rectangle{bx + 1.0f, by + 4.0f * m, std::max(3.5f, 4.0f * m), boxH - 8.0f * m}, gold);

        const float ix = bx + 12.0f * m;
        sym.zeichneMitSchatten("gegner_vex", ix, by + 0.5f * (boxH - symH), symH, gold);
        const float tx = ix + symB;
        ctx.anzeige.text(kopf, tx, by + 7.0f * m, gKopf, goldHell);

        // Wellen-Badge rechts oben in der Karte
        const float pillW = ctx.anzeige.textBreite(wellenTxt, gWelle) + 10.0f * m;
        const float pillH = gWelle + 5.0f * m;
        const float pillX = bx + boxB - 10.0f * m - pillW;
        const float pillY = by + 5.0f * m;
        DrawRectangleRec(Rectangle{pillX, pillY, pillW, pillH}, mitDeckkraft(gold, 0.20f));
        DrawRectangleLinesEx(Rectangle{pillX, pillY, pillW, pillH}, 1.0f, mitDeckkraft(gold, 0.65f));
        ctx.anzeige.text(wellenTxt, pillX + 5.0f * m, pillY + 2.5f * m, gWelle, goldHell);

        ctx.anzeige.textKontur(wertTxt, tx, by + 23.0f * m, gWert, WEISS);
        ctx.anzeige.belegeUntenLinksBis(by - 8.0f * m);
    }

    // -------------------------------------------------------------------------
    // 5. VEX-Untertitel im Film-/Kampagnen-Stil: schlicht „VEX: …“ unten mittig –
    //    Sprecher fett & rot, gesprochener Satz weiß im normalen Schnitt, leicht dunkler Hintergrund.
    // -------------------------------------------------------------------------
    const bool untertitelAn = !ctx.zusatz.einstellungen || ctx.zusatz.einstellungen->untertitel;
    const float uSeit = ctx.zusatz.vexUntertitelSeit;
    const float uDauer = ctx.zusatz.vexUntertitelDauer;
    if (!ctx.zusatz.scoreboardOffen && untertitelAn &&
        ctx.zusatz.vexUntertitelLinie >= 1 && ctx.zusatz.vexUntertitelLinie <= 10 &&
        uSeit >= 0.0f && uDauer > 0.2f && uSeit < uDauer) {
        const std::string satz = vexUntertitelText(ctx.zusatz.vexUntertitelLinie);
        if (!satz.empty()) {
            auto glatt = [](float v) {
                v = std::clamp(v, 0.0f, 1.0f);
                return v * v * (3.0f - 2.0f * v);
            };
            const float ein = glatt(uSeit / 0.12f);
            const float aus = 1.0f - glatt((uSeit - std::max(0.2f, uDauer - 0.40f)) / 0.40f);
            const float deck = ein * aus;
            if (deck > 0.01f) {
                const Color SPRECHER_ROT{255, 46, 40, 255};
                const std::string sprecher = std::string(T("vex.untertitel_sprecher", "VEX")) + ":";
                const float g = std::max(16.0f, std::round(1.22f * ctx.klein));
                const float sprecherB = ctx.anzeige.textBreiteExtraFett(sprecher, g);
                const float leerB = ctx.anzeige.textBreiteNormal(" ", g);
                const float maxZeileB = std::max(220.0f, std::min(w - 120.0f * m, 980.0f * m));

                // Satz wortweise auf Zeilen verteilen (wie Film-Untertitel); Zeile 1 beginnt hinter „VEX: “.
                std::vector<std::string> zeilen;
                std::vector<float> zeilenB;
                {
                    std::string zeile;
                    float vorlauf = sprecherB + leerB;
                    std::size_t pos = 0;
                    while (pos < satz.size()) {
                        std::size_t ende = satz.find(' ', pos);
                        if (ende == std::string::npos) ende = satz.size();
                        const std::string wort = satz.substr(pos, ende - pos);
                        pos = ende + 1;
                        if (wort.empty()) continue;
                        const std::string probe = zeile.empty() ? wort : zeile + " " + wort;
                        if (!zeile.empty() && vorlauf + ctx.anzeige.textBreiteNormal(probe, g) > maxZeileB) {
                            zeilen.push_back(zeile);
                            zeilenB.push_back(vorlauf + ctx.anzeige.textBreiteNormal(zeile, g));
                            zeile = wort;
                            vorlauf = 0.0f;
                        } else {
                            zeile = probe;
                        }
                    }
                    zeilen.push_back(zeile);
                    zeilenB.push_back(vorlauf + ctx.anzeige.textBreiteNormal(zeile, g));
                }

                float blockB = 0.0f;
                for (float b : zeilenB) blockB = std::max(blockB, b);
                const float zeilenH = std::round(1.24f * g);
                const float padX = std::round(14.0f * m);
                const float padY = std::round(6.0f * m);
                const float boxB = std::round(blockB + 2.0f * padX);
                const float boxH = std::round(2.0f * padY + g + static_cast<float>(zeilen.size() - 1) * zeilenH);

                // Erste (bzw. einzige) Zeile mittig auf der Grenze des unteren Bildviertels (75 % Höhe);
                // weitere Zeilen wachsen nach oben. Über den Nachlade-/Munitions-Hinweisen (bis ~68 % Höhe) ist dort frei.
                float untenY = 0.75f * h + 0.5f * (2.0f * padY + g);
                if (s.ausgeblutet) {
                    untenY = std::min(untenY, h - 150.0f * m);
                } else if (s.moerserZielt) {
                    untenY = std::min(untenY, h - (s.hatC4Aktiv ? 198.0f : 122.0f) * m);
                }
                const float bx = std::round(mx - 0.5f * boxB);
                const float by = std::round(untenY - boxH);
                ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, boxB, boxH}, 0.18f, 0.0f,
                                                  mitDeckkraft(Color{0, 0, 0, 135}, deck), Color{0, 0, 0, 0});

                float ty = by + padY;
                for (std::size_t i = 0; i < zeilen.size(); ++i) {
                    float tx = std::round(mx - 0.5f * zeilenB[i]);
                    if (i == 0) {
                        ctx.anzeige.textExtraFett(sprecher, tx, ty, g, mitDeckkraft(SPRECHER_ROT, deck));
                        tx += sprecherB + leerB;
                    }
                    ctx.anzeige.textNormal(zeilen[i], tx, ty, g, mitDeckkraft(WEISS, deck));
                    ty += zeilenH;
                }
            }
        }
    }
}

} // namespace milly
