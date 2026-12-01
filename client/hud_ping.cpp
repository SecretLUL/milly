// Track C (Koop & Ping): 2D-HUD für 3D-Pings, Bildschirmrand-Pfeile, Distanzen und Downed-Pistole.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/text.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

namespace {

struct PingStil {
    const char* symbol = "ping_location";
    const char* textSchluessel = "ping.position";
    const char* textErsatz = "Position";
    Color farbe = {90, 228, 255, 255};
};

PingStil stilFuerPing(PingArt art) {
    switch (art) {
    case PingArt::Gegner: return {"ping_danger", "ping.enemy", "Gegner", Color{255, 76, 66, 255}};
    case PingArt::Fass: return {"ping_barrel", "ping.barrel", "Fass", Color{255, 152, 54, 255}};
    case PingArt::Kiste: return {"ping_location", "ping.crate", "Kiste", Color{82, 232, 134, 255}};
    case PingArt::Beute: return {"ping_loot", "ping.loot", "Beute", Color{255, 214, 78, 255}};
    case PingArt::Ort: return {"ping_location", "ping.position", "Position", Color{90, 228, 255, 255}};
    }
    return {};
}

std::string spielerNameFuerPing(const HudKontext& ctx, int platz) {
    if (!ctx.zusatz.koopAktiv && ctx.z.mitspieler.empty()) return {};
    for (const MitspielerZustand& mp : ctx.z.mitspieler) {
        if (mp.aktiv && mp.platz == platz) return mp.name;
    }
    return ctx.zusatz.eigenerName;
}

} // namespace

void zeichneHudPing(const HudKontext& ctx) {
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.breite);
    const float h = static_cast<float>(ctx.hoehe);
    const float seitenverh = w / std::max(h, 1.0f);
    const float halb = std::tan(gradZuBogen(ctx.kamera.sichtfeldGrad) * 0.5f);
    const Mat4 kamLage = kameraLage(ctx.kamera);
    const Vec3 rechts{kamLage.m[0], kamLage.m[1], kamLage.m[2]};
    const Vec3 oben{kamLage.m[4], kamLage.m[5], kamLage.m[6]};
    const Vec3 vorn{kamLage.m[8], kamLage.m[9], kamLage.m[10]};

    Symbole& sym = symbole();

    // 1. Kontextsensitive 3D->2D Ping-Markierungen (im Bild oder am Bildschirmrand mit Richtungspfeil).
    for (const WeltPing& ping : ctx.z.pings) {
        const PingStil stil = stilFuerPing(ping.art);
        const float ein = std::clamp(ping.alter / 0.14f, 0.0f, 1.0f);
        const float aus = std::clamp((ping.dauer - ping.alter) / 0.55f, 0.0f, 1.0f);
        const float deck = ein * aus;
        if (deck <= 0.02f) continue;

        const float entf = laenge(ping.ort - ctx.kamera.auge);
        const int meter = std::max(1, static_cast<int>(std::lround(entf)));
        const std::string distText = Tf("ping.m", "{0} m", {std::to_string(meter)});
        const std::string typText = T(stil.textSchluessel, stil.textErsatz);
        const std::string spielerTag = spielerNameFuerPing(ctx, ping.spieler);

        const Vec3 d = ping.ort - ctx.kamera.auge;
        const float tiefe = skalar(d, vorn);
        const float rx = skalar(d, rechts);
        const float ry = skalar(d, oben);

        bool imBild = false;
        float sx = 0.5f * w;
        float sy = 0.5f * h;
        if (tiefe > 0.08f) {
            const float nx = 0.5f + 0.5f * rx / (tiefe * halb * std::max(seitenverh, 0.1f));
            const float ny = 0.5f - 0.5f * ry / (tiefe * halb);
            sx = nx * w;
            sy = ny * h;
            imBild = (nx >= 0.04f && nx <= 0.96f && ny >= 0.06f && ny <= 0.92f);
        }

        const float puls = 0.85f + 0.15f * std::sin(static_cast<float>(ctx.spielzeit) * 7.5f);
        const Color farbe = mitDeckkraft(stil.farbe, deck);
        const Color hinter = mitDeckkraft(Color{10, 15, 22, 195}, deck);

        if (imBild) {
            const float iconH = 22.0f * m;
            const float ringR = 17.5f * m;
            const float markerY = sy - 18.0f * m;

            // Pulsierender äußerer SDF-Ring + dunkle Scheibe + scharfes SVG-Symbol
            ctx.anzeige.zeichneKreisAA(Vector2{sx, markerY}, ringR, hinter);
            ctx.anzeige.zeichneRingAA(Vector2{sx, markerY}, ringR - 2.2f * m, ringR + 1.0f * m, 0.0f, 360.0f,
                                      mitDeckkraft(stil.farbe, deck * puls));
            sym.zeichneMitte(stil.symbol, sx, markerY, iconH, farbe);

            // Typ + Entfernung darunter als kompakte Plakette
            const std::string zeile = typText + " · " + distText;
            const float g = ctx.klein * 0.80f;
            const float tw = ctx.anzeige.textBreite(zeile, g);
            const float padX = 8.0f * m;
            const float pillB = tw + 2.0f * padX;
            const float pillH = g + 6.0f * m;
            const float pillY = markerY + ringR + 5.0f * m;
            ctx.anzeige.zeichneRundRechteckAA(Rectangle{sx - 0.5f * pillB, pillY, pillB, pillH}, 0.28f, 1.2f * m,
                                              hinter, mitDeckkraft(stil.farbe, deck * 0.72f));
            ctx.anzeige.text(zeile, sx - 0.5f * tw, pillY + 3.0f * m, g, mitDeckkraft(Color{245, 248, 252, 255}, deck));

            // Im Koop dezent den Namen des Spielers über dem Marker einblenden
            if (!spielerTag.empty()) {
                const float gName = ctx.klein * 0.68f;
                const float nw = ctx.anzeige.textBreite(spielerTag, gName);
                ctx.anzeige.text(spielerTag, sx - 0.5f * nw, markerY - ringR - gName - 4.0f * m, gName,
                                 mitDeckkraft(Color{195, 225, 245, 225}, deck));
            }
        } else {
            // Außerhalb des Sichtfelds: an den Bildschirmrand klemmen und Richtungspfeil zeichnen.
            float dirX = rx / std::max(halb * seitenverh, 0.1f);
            float dirY = -ry / std::max(halb, 0.1f);
            const float norm = std::hypot(dirX, dirY);
            if (norm > 1.0e-4f) {
                dirX /= norm;
                dirY /= norm;
            } else {
                dirX = 0.0f;
                dirY = 1.0f;
            }
            const float cx = 0.5f * w;
            const float cy = 0.5f * h;
            const float randX = 56.0f * m;
            const float randY = 66.0f * m;
            const float maxX = std::max(cx - randX, 10.0f);
            const float maxY = std::max(cy - randY, 10.0f);
            const float tX = std::fabs(dirX) > 1.0e-4f ? maxX / std::fabs(dirX) : 1.0e9f;
            const float tY = std::fabs(dirY) > 1.0e-4f ? maxY / std::fabs(dirY) : 1.0e9f;
            const float skal = std::min(tX, tY);
            const float ex = cx + dirX * skal;
            const float ey = cy + dirY * skal;

            const float r = 16.0f * m;
            ctx.anzeige.zeichneKreisAA(Vector2{ex, ey}, r, hinter);
            ctx.anzeige.zeichneRingAA(Vector2{ex, ey}, r - 2.0f * m, r + 0.8f * m, 0.0f, 360.0f,
                                      mitDeckkraft(stil.farbe, deck * puls));
            sym.zeichneMitte(stil.symbol, ex, ey, 19.0f * m, farbe);

            // Richtungspfeil (Dreieck) am äußeren Rand des Kreises Richtung Ping
            const float perpX = -dirY;
            const float perpY = dirX;
            const Vector2 spitze{ex + dirX * (r + 12.0f * m), ey + dirY * (r + 12.0f * m)};
            const Vector2 links{ex + dirX * (r + 3.0f * m) + perpX * (6.5f * m),
                                ey + dirY * (r + 3.0f * m) + perpY * (6.5f * m)};
            const Vector2 rechtsP{ex + dirX * (r + 3.0f * m) - perpX * (6.5f * m),
                                  ey + dirY * (r + 3.0f * m) - perpY * (6.5f * m)};
            ctx.anzeige.zeichneDreieckAA(spitze, links, rechtsP, farbe);

            // Distanz kompakt unter dem Rand-Badge
            const float g = ctx.klein * 0.72f;
            const float dw = ctx.anzeige.textBreite(distText, g);
            ctx.anzeige.text(distText, ex - 0.5f * dw, ey + r + 4.0f * m, g, mitDeckkraft(Color{240, 244, 248, 255}, deck));
        }
    }

    // 2. Last-Stand-Hinweis für die Am-Boden-Pistole (sauber über dem Ausblut-/Aufhebe-Bereich, ohne das Fadenkreuz zu verdecken).
    const SpielerZustand& s = ctx.z.spieler;
    if (s.amBodenLiegt && !s.ausgeblutet && !s.tot && istPistole(static_cast<WaffenKlasse>(ctx.z.waffe.klasse))) {
        const std::string titel = T("coop_hud.downed_pistol_ready", "Downed – Pistol ready!");
        const float mx = 0.5f * w;
        const float bannerY = 0.365f * h;

        if (ctx.hardcore) {
            // Hardcore: minimalistische einzeilige Plakette ohne Munitions- oder Zusatztext.
            const float g = ctx.klein * 0.90f;
            const float tw = ctx.anzeige.textBreite(titel, g);
            const float boxB = tw + 24.0f * m;
            const float boxH = g + 12.0f * m;
            ctx.anzeige.zeichneRundRechteckAA(Rectangle{mx - 0.5f * boxB, bannerY, boxB, boxH}, 0.25f, 1.4f * m,
                                              Color{18, 12, 12, 165}, Color{255, 195, 75, 190});
            ctx.anzeige.text(titel, mx - 0.5f * tw, bannerY + 6.0f * m, g, Color{255, 208, 92, 235});
        } else {
            const std::string hinweis =
                T("coop_hud.shooting_reloading_possible_teammate_can", "Shooting & reloading possible · Teammate can revive you");
            const float gTitel = ctx.mittel * 0.78f;
            const float gHinweis = ctx.klein * 0.84f;
            const float wTitel = ctx.anzeige.textBreite(titel, gTitel);
            const float wHinweis = ctx.anzeige.textBreite(hinweis, gHinweis);
            const float boxB = std::max(wTitel, wHinweis) + 34.0f * m;
            const float boxH = gTitel + gHinweis + 22.0f * m;
            const float bx = mx - 0.5f * boxB;

            ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, bannerY, boxB, boxH}, 0.22f, 1.8f * m,
                                              Color{18, 14, 16, 205}, Color{255, 195, 75, 225});
            ctx.anzeige.text(titel, mx - 0.5f * wTitel, bannerY + 7.0f * m, gTitel, Color{255, 212, 95, 255});
            ctx.anzeige.text(hinweis, mx - 0.5f * wHinweis, bannerY + 11.0f * m + gTitel, gHinweis,
                             Color{232, 238, 244, 240});
        }
    }
}

} // namespace milly
