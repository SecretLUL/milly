// Track B (Events & Killstreaks): 2D-HUD für Spezial-Wellen-Banner, Mid-Wave Mini-Aufträge
// (HVT + Nachschub-Kiste inkl. 3D-Markierung & Randpfeil), seltene Beute-Hinweise & Buff-Timer,
// Killstreak-Leiste ([5]/[6]/[7]), UAV-Radar/Wallhack-Rauten, Team-/FF-Hinweise und Mörser-Ziellaser.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

namespace {

inline constexpr Color EVENT_WEISS{245, 245, 245, 255};
inline constexpr Color EVENT_DUNKEL{10, 14, 20, 214};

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

// 0. Dezenter Stromausfall- oder Overdrive-Randglanz
void zeichneEventRandglanz(const HudKontext& ctx, float puls) {
    const WellenZustand& wz = ctx.z.wellen;
    const SpielerZustand& s = ctx.z.spieler;
    const float m = ctx.m;
    if (wz.phase == WellenPhase::Kampf && istStromausfallAktiv(ctx.z)) {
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
}

// 1. Spezial-Welle: dramatischer Countdown-Banner (Pause) & kompakter Aktiv-Badge (Kampf)
void zeichneSpezialWellenBanner(const HudKontext& ctx, float puls) {
    const WellenZustand& wz = ctx.z.wellen;
    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);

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

        DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, EVENT_DUNKEL);
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, sp.akzent);
        DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, std::max(1.2f, 1.4f * m),
                             mitDeckkraft(sp.akzent, 0.50f + 0.35f * puls));

        const float ix = bx + padX + 4.0f * m;
        sym.zeichneMitSchatten(sp.symbol, ix, by + 0.5f * (boxH - symH), symH, sp.akzent);
        const float tx = ix + symB;
        ctx.anzeige.text(titel, tx, by + 9.0f * m, g1, sp.akzent);
        ctx.anzeige.text(sp.untertitel, tx, by + 13.0f * m + g1, g2, mitDeckkraft(EVENT_WEISS, 0.92f));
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
}

// 2. Mid-Wave Mini-Auftrag: Objektiv-Karte oben links + 3D-Weltmarkierung
void zeichneMiniAuftrag(const HudKontext& ctx, float puls) {
    const WellenZustand& wz = ctx.z.wellen;
    if (!wz.auftragAktiv || wz.auftragArt == MiniAuftragArt::Keiner) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float rand = 26.0f * m;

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

    DrawRectangleRec(Rectangle{bx, oy, boxB, boxH}, istHvt ? Color{10, 14, 20, 174} : EVENT_DUNKEL);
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
                     sek <= 10 ? Color{255, 86, 72, 255} : mitDeckkraft(EVENT_WEISS, 0.88f));
    ctx.anzeige.text(name, tx, oy + (istHvt ? 20.0f : 23.0f) * m, gName, mitDeckkraft(EVENT_WEISS, 0.95f));
    ctx.anzeige.text(info, bx + 11.0f * m, oy + (istHvt ? 40.0f : 46.0f) * m, gInfo,
                     mitDeckkraft(EVENT_WEISS, istHvt ? 0.70f : 0.82f));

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
        static_cast<std::size_t>(wz.auftragZielIndex) < ctx.z.soldaten.size() &&
        ctx.z.soldaten[static_cast<std::size_t>(wz.auftragZielIndex)].typ == GegnerTyp::Juggernaut) {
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

// 3. [E]-Interaktions-Hinweis (Nachschub-Kiste & Seltene Beute / Leih-Waffe)
void zeichneInteraktionsHinweis(const HudKontext& ctx) {
    const SpielerZustand& s = ctx.z.spieler;
    const WellenZustand& wz = ctx.z.wellen;
    if (s.amBodenLiegt || s.ausgeblutet || s.kannAufheben) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const std::string tasteE = tasteFuer(ctx.zusatz, Aktion::Platte);
    const float promptY = 0.5f * static_cast<float>(ctx.hoehe) + 86.0f * m;

    if (s.kannInteragieren && s.interaktionArt == 3 && wz.auftragAktiv && wz.auftragArt == MiniAuftragArt::Nachschub) {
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
        ctx.anzeige.text(hinweis, ix, promptY + 0.5f * (bh - g), g, EVENT_WEISS);
    } else if (s.kannInteragieren && s.interaktionArt == 4) {
        // Nächste seltene Beute / Leih-Waffe in Reichweite suchen (2,4 m exakt wie im Kern; Leih-Waffe hat Vorrang).
        const Beute* nahBeute = nullptr;
        float bestDist = 2.4f;
        bool hatLeihKandidat = false;
        for (const Beute& b : ctx.z.beute) {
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

// 4. Aktive Buff-Timer & Leih-Waffe-Badge (unten links über HP/Panzerung/Stim)
void zeichneBuffChips(const HudKontext& ctx) {
    const SpielerZustand& s = ctx.z.spieler;
    if (s.ausgeblutet || s.tot) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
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

// 5. Killstreak-Stapel (rechter Rand, Mitte)
void zeichneKillstreakStapel(const HudKontext& ctx, float puls) {
    const SpielZustand& z = ctx.z;
    const WellenZustand& wz = z.wellen;
    const SpielerZustand& s = z.spieler;
    if (s.ausgeblutet || s.tot) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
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
                                     : (zieltSlot ? zielGruen : (st.bereit ? st.farbe : mitDeckkraft(EVENT_WEISS, 0.55f))));

        // Symbol
        const float symH = std::round(22.0f * m);
        const float ix = sx + 36.0f * m;
        sym.zeichneMitSchatten(st.symbol, ix, sy + 0.5f * (slotH - symH), symH,
                               mitDeckkraft(empGesperrt ? empCyan
                                                        : (zieltSlot ? zielGruen : (st.bereit || st.aktiv ? st.farbe : EVENT_WEISS)),
                                            deck));

        // Name & Fortschritt
        const float tx = ix + sym.breite(st.symbol, symH) + 8.0f * m;
        const float gn = 0.78f * ctx.klein;
        ctx.anzeige.text(st.name, tx, sy + 5.0f * m, gn,
                         mitDeckkraft(empGesperrt ? EVENT_WEISS : (zieltSlot ? zielGruen : (st.bereit ? st.farbe : EVENT_WEISS)),
                                      deck));
        const float subG = 0.66f * ctx.klein;
        if (empGesperrt && (st.bereit || st.aktiv || zieltSlot)) {
            ctx.anzeige.text(T("bosse.emp_gesperrt", "EMP"), tx, sy + 21.0f * m, subG, mitDeckkraft(empCyan, 0.85f));
        } else if (zieltSlot) {
            const char* statusTxt = (st.art == KillstreakArt::SpielerSentry)
                                        ? T("events.streak_aufstellen", "AUFSTELLEN")
                                        : T("events.streak_zielt", "ZIELT");
            ctx.anzeige.text(statusTxt, tx, sy + 21.0f * m, subG, mitDeckkraft(zielGruen, 0.85f + 0.15f * puls));
        } else if (st.bereit) {
            ctx.anzeige.text(Tw("BEREIT"), tx, sy + 21.0f * m, subG, mitDeckkraft(st.farbe, 0.80f + 0.20f * puls));
        } else if (st.aktiv) {
            ctx.anzeige.text(Tw("AKTIV"), tx, sy + 21.0f * m, subG, Color{140, 255, 160, 255});
        } else {
            // Bugfix 29.11.2026: Nach dem Einsatz zählt der Platz bis zum nächsten Vielfachen neu hoch (statt „5/5“).
            const int fortschritt = killstreakFortschritt(s.killstreak, st.schwelle);
            const std::string zahl = std::to_string(fortschritt) + "/" + std::to_string(st.schwelle);
            ctx.anzeige.text(zahl, tx, sy + 21.0f * m, subG, mitDeckkraft(EVENT_WEISS, 0.58f));
        }
        sy += slotH + luecke;
    }
}

// 6. UAV aktiv: Timer-Balken (mit Auslöser-Zuordnung im Koop) + Gegner-Wallhack + Kompass
void zeichneUavHud(const HudKontext& ctx) {
    const SpielZustand& z = ctx.z;
    const WellenZustand& wz = z.wellen;
    const SpielerZustand& s = z.spieler;
    if (wz.uavRest <= 0.05f) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float t = static_cast<float>(ctx.spielzeit);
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
    if (empRadarAus) return;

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

// 6b. Koop Team-Killstreak-Hinweis (dezent oben mittig, zeigt klar wer ausgelöst hat)
void zeichneTeamStreakHinweis(const HudKontext& ctx) {
    if (!ctx.zusatz.koopAktiv || ctx.zusatz.teamStreakSeit < 0.0f || ctx.zusatz.teamStreakSeit >= 2.6f ||
        ctx.zusatz.teamStreakArt < 0 || ctx.zusatz.teamStreakArt >= KILLSTREAK_ANZAHL || ctx.zusatz.scoreboardOffen) {
        return;
    }

    const float seit = ctx.zusatz.teamStreakSeit;
    const float ein = std::clamp(seit / 0.14f, 0.0f, 1.0f);
    const float aus = 1.0f - std::clamp((seit - 2.10f) / 0.50f, 0.0f, 1.0f);
    const float deck = ein * aus;
    if (deck <= 0.01f) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);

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
    ctx.anzeige.text(textStr, ix, py + 0.5f * (ph - g), g, mitDeckkraft(EVENT_WEISS, 0.94f * deck));
    ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
}

// 6c. Hardcore-Koop Friendly-Fire-Warnbanner (sichtbar auch im Minimal-HUD!)
void zeichneFriendlyFireBanner(const HudKontext& ctx) {
    if (!ctx.zusatz.koopAktiv || ctx.zusatz.friendlyFireSeit < 0.0f || ctx.zusatz.scoreboardOffen) return;

    const float dauer = ctx.zusatz.friendlyFireAmBoden ? 3.0f : 2.1f;
    const float seit = ctx.zusatz.friendlyFireSeit;
    if (seit >= dauer) return;

    const float ein = std::clamp(seit / 0.10f, 0.0f, 1.0f);
    const float aus = 1.0f - std::clamp((seit - (dauer - 0.45f)) / 0.45f, 0.0f, 1.0f);
    const float deck = ein * aus;
    if (deck <= 0.01f) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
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

// 7. Mörser-Gefahrenwarnung: nur bei echter Gefahr (VEX, eigener Einschlag oder Hardcore-FF)
void zeichneMoerserGefahr(const HudKontext& ctx) {
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float t = static_cast<float>(ctx.spielzeit);
    for (const MoerserZiel& mz : ctx.z.moerserZiele) {
        if (mz.rest <= 0.0f) continue;
        const bool gefahr = (mz.besitzer < 0) || (mz.besitzer == ctx.zusatz.eigenerPlatz) || ctx.z.wellen.hardcore;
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
}

// 8. Mörser-Ziellaser-HUD (Laser-Absehen, Distanz, Dach-Warnung & Bedien-Leiste)
void zeichneMoerserZiellaser(const HudKontext& ctx) {
    const SpielerZustand& s = ctx.z.spieler;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || !s.moerserZielt) return;

    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float my = 0.5f * static_cast<float>(ctx.hoehe);
    const float rand = 26.0f * m;
    const float t = static_cast<float>(ctx.spielzeit);

    bool gueltig = s.moerserZielGueltig;
    bool dachBlockiert = s.moerserDachBlockiert;
    float distanz = gueltig ? laenge(s.moerserZielOrt - ctx.kamera.auge) : 0.0f;
    if (ctx.zusatz.welt) {
        const MoerserVorschau mv = berechneMoerserVorschau(*ctx.zusatz.welt, ctx.z, ctx.kamera);
        gueltig = mv.gueltig;
        dachBlockiert = mv.dachBlockiert;
        distanz = mv.entfernung;
    }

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
        DrawRectangleRec(Rectangle{dx - 6.0f * m, dy - 3.0f * m, dw + 12.0f * m, gd + 6.0f * m}, Color{8, 14, 12, 175});
        ctx.anzeige.text(distTxt, dx, dy, gd, aktivFarbe);
    } else {
        const std::string hinw = T("events.moerser_ziel_waehlen", "Zielpunkt am Boden markieren");
        const float gh = 0.84f * ctx.klein;
        const float tw = ctx.anzeige.textBreite(hinw, gh);
        const float bw = tw + 22.0f * m;
        const float bh = 28.0f * m;
        DrawRectangleRec(Rectangle{mx - 0.5f * bw, my + 44.0f * m, bw, bh}, Color{10, 16, 14, 196});
        DrawRectangleLinesEx(Rectangle{mx - 0.5f * bw, my + 44.0f * m, bw, bh}, 1.2f, mitDeckkraft(aktivFarbe, 0.65f));
        ctx.anzeige.text(hinw, mx - 0.5f * tw, my + 44.0f * m + 0.5f * (bh - gh), gh, EVENT_WEISS);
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
    ctx.anzeige.text(bedienTxt, ix, by + 0.5f * (bh - gb), gb, EVENT_WEISS);
}

} // namespace

void zeichneHudEvents(const HudKontext& ctx) {
    if (ctx.schiessstand) return;
    const WellenZustand& wz = ctx.z.wellen;
    if (wz.phase == WellenPhase::Aus || wz.phase == WellenPhase::Ende) return;

    const float puls = 0.5f + 0.5f * std::sin(static_cast<float>(ctx.spielzeit) * 5.2f);
    zeichneEventRandglanz(ctx, puls);
    zeichneSpezialWellenBanner(ctx, puls);
    zeichneMiniAuftrag(ctx, puls);
    zeichneInteraktionsHinweis(ctx);
    zeichneBuffChips(ctx);
    zeichneKillstreakStapel(ctx, puls);
    zeichneUavHud(ctx);
    zeichneTeamStreakHinweis(ctx);
    zeichneFriendlyFireBanner(ctx);
    zeichneMoerserGefahr(ctx);
    zeichneMoerserZiellaser(ctx);
}

} // namespace milly
