// Gruppe „juggernaut“: Darstellung des Juggernaut-Anzugs mit der neuen Minigun (darstellung/waffen/minigun.cpp).
//   - 1.-Person: Minigun an der Hüfte, Hände am Pistolengriff und am Tragebügel, Läufe drehen mit dem Anlauf,
//     Mündungsfeuer, Anlege-Geste (die Minigun kommt von unten hoch) (zeichneErstePersonKsJuggernaut)
//   - 3.-Person: Koop-Mitspieler im Anzug tragen dieselbe Minigun (zeichneMitspielerWaffeKsJuggernaut)
//   - Gegner-Juggernaut: dieselbe Minigun, mit Hitzeglühen, rotem Ziel-Laser-Auge und Mündungsfeuer (zeichneGegnerMinigun)
//   - Lichter: Mündungsblitz des eigenen Anzugs und der Mitspieler (ergaenzeKsJuggernautLichter)
//   - HUD: Visier-Rahmen am Bildschirmrand, Minigun-Munition, Anzug-Panzerung und Anlauf (zeichneHudKsJuggernaut)
//   - Ton: synthetische Klänge AnzugAn/AnzugAus/AnzugSchritt/MinigunAnlauf/Schuss/Auslauf/Leer (ton.h, reserviert)
// Diese Datei gehört der Gruppe „juggernaut“.
//
// Das Minigun-Modell wird je Variante (mit/ohne Hände) einmal gebaut. Welche Teile zum drehenden Laufbündel gehören,
// ergibt sich aus dem Vergleich zweier Bauten bei verschiedener Laufdrehung; beim Zeichnen wird nur dieses Bündel um
// die Laufachse (Z) gedreht – kein Neubau pro Bild.
#include "darstellung/arm_farben.h"
#include "darstellung/hud_extras.h"
#include "darstellung/symbole.h"
#include "darstellung/szene_extras.h"
#include "darstellung/tasten.h"
#include "darstellung/text.h"
#include "darstellung/ton_extras.h"
#include "darstellung/waffenmodell.h"
#include "darstellung/zeichner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

// Lage des Minigun-Modells im Waffen-Rahmen des Gegner-Juggernauts (darstellung/waffen/minigun.cpp, Gruppe juggernaut).
Mat4 gegnerMinigunLage();

namespace {

// --- Modell: feste Teile und drehendes Laufbündel ------------------------------------------------------------------
struct MinigunTeile {
    std::vector<WaffenQuader> fest;
    std::vector<WaffenQuader> drehend;
    std::vector<bool> istLauf; // je drehendem Teil: einer der 6 Läufe (für das Hitzeglühen)
    Vec3 muendung{0.0f, 0.0f, 0.55f};
};

bool gleicheLage(const Mat4& a, const Mat4& b) {
    for (int i = 0; i < 16; ++i) {
        if (std::fabs(a.m[i] - b.m[i]) > 1.0e-5f) return false;
    }
    return true;
}

const MinigunTeile& minigunTeile(bool haende) {
    static MinigunTeile teile[2];
    static bool gebaut[2] = {false, false};
    const int i = haende ? 1 : 0;
    if (!gebaut[i]) {
        gebaut[i] = true;
        WaffenHaltung h;
        h.haende = haende;
        WaffenModell a, b;
        baueMinigun(h, a, 0.0f);
        baueMinigun(h, b, 1.0f);
        MinigunTeile& t = teile[i];
        for (std::size_t k = 0; k < a.quader.size() && k < b.quader.size(); ++k) {
            const WaffenQuader& q = a.quader[k];
            if (gleicheLage(q.lage, b.quader[k].lage)) {
                t.fest.push_back(q);
            } else {
                t.drehend.push_back(q);
                // Ein Lauf ist ein langer Zylinder (Länge = zweite Spalte der Lage, siehe Bauer::zylinderZ).
                const float l = laenge(Vec3{q.lage.m[4], q.lage.m[5], q.lage.m[6]});
                t.istLauf.push_back(q.form == Form::Zylinder && l > 0.4f);
            }
        }
        t.muendung = a.muendung;
    }
    return teile[i];
}

Instanz instanz(const Mat4& lage, unsigned int farbe, InstanzArt art, Form form, float ausblendung) {
    return ausblendung > 0.0f ? macheInstanzAusgeblendet(lage, farbe, ausblendung, form) : macheInstanz(lage, farbe, art, form);
}

// Zeichnet das Modell an `basis` (Waffenraum -> Welt). drehung: Winkel des Laufbündels; hitze 0..1 färbt die Läufe.
// ichAnsicht: Die Hände am Modell bekommen die Farben des Charakter-Skins (darstellung/arm_farben.h).
void zeichneMinigunModell(std::vector<Instanz>& ziel, const MinigunTeile& t, const Mat4& basis, const Mat4& festBasis,
                          bool mitFest, float drehung, float hitze, float ausblendung, bool ichAnsicht = false) {
    if (mitFest) {
        for (const WaffenQuader& q : t.fest) {
            ziel.push_back(instanz(festBasis * q.lage, ichAnsicht ? armFarbe(q.farbe) : q.farbe, q.art, q.form, ausblendung));
        }
    }
    const Mat4 dreh = basis * drehungZ(drehung);
    const bool heiss = ausblendung <= 0.0f && hitze > 0.15f;
    const bool stark = ausblendung <= 0.0f && hitze > 0.65f;
    for (std::size_t k = 0; k < t.drehend.size(); ++k) {
        const WaffenQuader& q = t.drehend[k];
        unsigned int farbe = q.farbe;
        if (heiss && t.istLauf[k]) farbe = stark ? 0x6E2412u : 0x45221Au;
        ziel.push_back(instanz(dreh * q.lage, farbe, q.art, q.form, ausblendung));
        if (heiss && t.istLauf[k]) {
            // Glühende Laufspitzen vor der Mündungsplatte (zwischen den vorderen Klammern sichtbar)
            const Vec3 mitte{q.lage.m[12], q.lage.m[13], 0.0f};
            const float gluh = 0.10f + 0.16f * std::clamp(hitze, 0.0f, 1.0f);
            const unsigned int gf = stark ? ((k & 1) ? 0xFF8C2Cu : 0xFF5A16u) : 0xCC2E10u;
            ziel.push_back(macheInstanz(dreh * verschiebung({mitte.x, mitte.y, 0.512f - 0.5f * gluh}) * drehungX(0.5f * PI) *
                                            skalierung({0.0228f, gluh, 0.0228f}),
                                        gf, InstanzArt::Leuchtend, Form::Zylinder));
        }
    }
}

// Rotary-Mündungsfeuer: Stern aus leuchtenden Zacken plus heller Kern, flackert über `zeit`.
void zeichneMuendungsfeuer(std::vector<Instanz>& ziel, const Mat4& muendung, float staerke, float zeit) {
    const float f = std::clamp(staerke, 0.0f, 1.5f) * (0.80f + 0.30f * std::sin(zeit * 61.0f));
    for (int k = 0; k < 4; ++k) {
        const float w = zeit * 23.0f + static_cast<float>(k) * (0.25f * PI);
        ziel.push_back(macheInstanz(muendung * verschiebung({0.0f, 0.0f, 0.06f}) * drehungZ(w) *
                                        skalierung({0.24f * f, 0.032f * f, 0.20f * f}),
                                    k % 2 == 0 ? 0xFFB84Cu : 0xFF6820u, InstanzArt::Leuchtend));
    }
    ziel.push_back(macheInstanz(muendung * verschiebung({0.0f, 0.0f, 0.03f}) * skalierung({0.09f * f, 0.09f * f, 0.12f * f}),
                                0xFFF0C8u, InstanzArt::Leuchtend, Form::Fase));
}

// Spielzeit der Szene (für Animationen ohne eigene Zeitangabe, z. B. Mitspieler-Läufe).
double gSzenenZeit = 0.0;

// Koop-Mitspieler im Anzug: Lage im Figuren-Waffenrahmen. Der Griff sitzt etwa an der rechten Hand der Figur
// (-0.13 hinter der Waffenmitte), der Tragebügel nahe der linken; Größe 0.9 (wirkt neben der Figur wie 86 cm).
Mat4 mitspielerMinigunLage() {
    constexpr float S = 0.90f;
    return verschiebung({0.0f, -0.155f, 0.2165f}) * skalierung({S, S, S});
}

struct MitspielerDrehung {
    float winkel = 0.0f, tempo = 0.0f;
    double zeit = -1.0;
};
std::array<MitspielerDrehung, MAX_KOOP_SPIELER> gMitspielerDrehung{};

} // namespace

void ergaenzeSzeneKsJuggernaut(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                               Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    (void)welt;
    (void)z;
    (void)kamera;
    (void)bild;
    (void)ohneSchatten;
    gSzenenZeit = spielzeit;
}

void ergaenzeKsJuggernautLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);
    auto licht = [&](Vec3 ort, float staerke) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) return;
        const float f = staerke * (0.75f + 0.25f * std::sin(t * 57.0f));
        PunktLicht l;
        l.ort = ort;
        l.farbe[0] = 3.4f * f;
        l.farbe[1] = 1.75f * f;
        l.farbe[2] = 0.45f * f;
        l.radius = 9.0f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    };
    const SpielerZustand& s = z.spieler;
    if (s.ksJuggernaut.anzugAktiv && s.ksJuggernaut.feuert && !s.tot) {
        const Vec3 blick = blickrichtung(s.gier, s.neigung);
        const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
        licht(bild.kamera.auge + blick * 1.0f + rechts * 0.14f + Vec3{0.0f, -0.30f, 0.0f}, 1.0f);
    }
    for (const MitspielerZustand& m : z.mitspieler) {
        if (!m.aktiv || m.tot || (m.ksJuggernautBits & 3u) != 3u) continue;
        licht(m.ort + Vec3{0.0f, 1.20f, 0.0f} + blickrichtung(m.gier, m.neigung) * 1.1f, 0.85f);
    }
}

bool zeichneErstePersonKsJuggernaut(const Welt& welt, const SpielZustand& zSicht, const KameraDaten& kamera,
                                    double zielZeit, Szenenbild& bild) {
    const SpielerZustand& s = zSicht.spieler;
    const KsJuggernautSpieler& j = s.ksJuggernaut;
    static bool warAktiv = false;
    static double anlegeStart = 0.0, letzteZeit = -1.0;
    static float winkel = 0.0f, hitze = 0.0f;
    if (!j.anzugAktiv) {
        warAktiv = false;
        hitze = 0.0f;
        return false;
    }
    // Das Mörser-Zielgerät (eigene Killserie) hat Vorrang; die Minigun hängt dann aus dem Bild.
    if (s.moerserZielt) return false;
    const double dt = letzteZeit < 0.0 ? 0.0 : std::clamp(zielZeit - letzteZeit, 0.0, 0.1);
    letzteZeit = zielZeit;
    if (!warAktiv) {
        warAktiv = true;
        anlegeStart = zielZeit;
    }
    const float anlegeDauer = welt.werte() ? std::max(welt.werte()->killstreaks.juggernaut.anlegeZeit, 0.05f) : 0.8f;
    const float anlege = sanft(std::clamp(static_cast<float>((zielZeit - anlegeStart) / anlegeDauer), 0.0f, 1.0f));
    winkel = std::fmod(winkel + 24.0f * std::clamp(j.anlauf, 0.0f, 1.0f) * static_cast<float>(dt), 2.0f * PI);
    // Läufe erhitzen sich erst nach längerem Dauerfeuer (voll nach ~10 s, die ganze Minigun reicht für ~14 s).
    hitze = j.feuert ? std::min(hitze + static_cast<float>(dt) / 10.0f, 1.0f) : std::max(hitze - static_cast<float>(dt) / 4.0f, 0.0f);

    // Hüft-Anschlag rechts unten; Laufwippen, Nachziehen beim Umsehen, Sprint, Rückstoß-Zittern, Anlege-Geste.
    const AnsichtZustand& a = zSicht.ansicht;
    const float spr = sanft(std::clamp(s.sprintAnteil, 0.0f, 1.0f));
    const float zeit = static_cast<float>(zielZeit);
    Vec3 ort{0.22f, -0.285f, 0.42f};
    ort.x += 0.012f * std::sin(a.wippPhase) * a.wippStaerke + 0.20f * a.schwankGier + 0.05f * spr;
    ort.y += 0.010f * std::cos(2.0f * a.wippPhase) * a.wippStaerke - 0.03f * a.landung - 0.07f * spr - 0.42f * (1.0f - anlege);
    ort.z -= 0.014f * a.waffenRuck + 0.03f * spr;
    if (j.feuert) {
        ort.x += 0.0030f * std::sin(zeit * 97.0f);
        ort.y += 0.0030f * std::sin(zeit * 83.0f + 1.3f);
    }
    const float gier = -0.10f - 0.40f * spr + 1.0f * a.schwankGier;
    const float nick = -0.11f + 0.55f * (1.0f - anlege) + 0.12f * spr + 0.9f * a.schwankNeigung;
    const float roll = 0.08f + 0.10f * spr;
    const Mat4 lage = kameraLage(kamera) * verschiebung(ort) * drehungY(gier) * drehungX(nick) * drehungZ(roll);

    const MinigunTeile& t = minigunTeile(true);
    zeichneMinigunModell(bild.nah, t, lage, lage, true, winkel, std::max(hitze - 0.25f, 0.0f) * 1.33f, 0.0f, true);
    if (j.feuert) zeichneMuendungsfeuer(bild.nah, lage * verschiebung(t.muendung), 0.55f, zeit);
    return true;
}

bool zeichneMitspielerWaffeKsJuggernaut(std::vector<Instanz>& instanzen, const MitspielerZustand& m, const Mat4& rahmen) {
    if ((m.ksJuggernautBits & 1u) == 0u) return false;
    const bool feuert = (m.ksJuggernautBits & 2u) != 0u;
    MitspielerDrehung& d = gMitspielerDrehung[static_cast<std::size_t>(std::clamp(m.platz, 0, MAX_KOOP_SPIELER - 1))];
    const float dt = d.zeit < 0.0 ? 0.0f : static_cast<float>(std::clamp(gSzenenZeit - d.zeit, 0.0, 0.1));
    d.zeit = gSzenenZeit;
    d.tempo = naehere(d.tempo, feuert ? 24.0f : 0.0f, dt * (feuert ? 55.0f : 26.0f));
    d.winkel = std::fmod(d.winkel + d.tempo * dt, 2.0f * PI);
    const Mat4 lage = rahmen * mitspielerMinigunLage();
    const MinigunTeile& t = minigunTeile(false);
    zeichneMinigunModell(instanzen, t, lage, lage, true, d.winkel, feuert ? 0.4f : 0.0f, 0.0f);
    if (feuert) zeichneMuendungsfeuer(instanzen, lage * verschiebung(t.muendung), 1.0f, static_cast<float>(gSzenenZeit) + 0.7f * static_cast<float>(m.platz));
    return true;
}

void zeichneGegnerMinigun(std::vector<Instanz>& instanzen, const Werte* werte, const Mat4& rahmen, float ausblendung,
                          float spinWinkel, float hitze) {
    (void)werte;
    // Dasselbe Modell wie beim Spieler im Anzug (Ammar, Board #5), eingepasst an die festen Hand-Punkte des Gegners.
    static std::vector<WaffenQuader> fest;
    if (fest.empty()) baueGegnerMinigunGehaeuse(fest); // feste Teile schon im Figuren-Rahmen, mit Ziel-Laser-Modul
    for (const WaffenQuader& q : fest) instanzen.push_back(instanz(rahmen * q.lage, q.farbe, q.art, q.form, ausblendung));
    const Mat4 modell = rahmen * gegnerMinigunLage();
    zeichneMinigunModell(instanzen, minigunTeile(false), modell, modell, false, spinWinkel, hitze, ausblendung);
    if (ausblendung > 0.0f) return;
    // Rotes Laser-Linsenauge vorn am Ziel-Laser-Modul (dort beginnt der rote Strahl aus szenenbild.cpp)
    instanzen.push_back(macheInstanz(rahmen * verschiebung({0.0f, -0.095f, 0.1405f}) * skalierung({0.016f, 0.016f, 0.004f}),
                                     0xFF2014, InstanzArt::Leuchtend, Form::Zylinder));
    // Lodernder Rotary-Mündungsfeuer-Stern im aktiven Dauerfeuer
    if (hitze > 0.85f) zeichneMuendungsfeuer(instanzen, modell * verschiebung(minigunTeile(false).muendung), 1.25f, spinWinkel * 0.37f);
}

void zeichneHudKsJuggernaut(const HudKontext& ctx) {
    const SpielerZustand& s = ctx.z.spieler;
    const KsJuggernautSpieler& j = s.ksJuggernaut;
    static bool warAktiv = false;
    static double anlegeStart = 0.0;
    if (!j.anzugAktiv || s.tot || s.ausgeblutet) {
        warAktiv = false;
        return;
    }
    if (!warAktiv) {
        warAktiv = true;
        anlegeStart = ctx.spielzeit;
    }
    const float m = ctx.m;
    const float B = static_cast<float>(ctx.breite), H = static_cast<float>(ctx.hoehe);
    const float t = static_cast<float>(ctx.spielzeit);
    const Werte* werte = ctx.zusatz.welt ? ctx.zusatz.welt->werte() : nullptr;
    const float anlegeDauer = werte ? std::max(werte->killstreaks.juggernaut.anlegeZeit, 0.05f) : 0.8f;
    const float anlege = sanft(std::clamp(static_cast<float>(ctx.spielzeit - anlegeStart) / anlegeDauer, 0.0f, 1.0f));
    const float pzAnteil = j.panzerungMax > 0.0f ? std::clamp(j.panzerung / j.panzerungMax, 0.0f, 1.0f) : 0.0f;
    const bool kritisch = pzAnteil < 0.30f;
    const float puls = 0.55f + 0.45f * std::sin(t * 7.5f);
    const Color AMBER{255, 176, 58, 255};
    const Color ROTWARN{255, 64, 48, 255};
    const Color linie = kritisch ? mitDeckkraft(ROTWARN, 0.55f + 0.45f * puls) : mitDeckkraft(AMBER, 0.75f);
    const Color platte{10, 12, 15, 78}; // durchscheinend: Anzeigen in den Ecken (XP, Kills, Team) bleiben lesbar

    // --- Visier-Rahmen: schräge Panzerplatten in den Ecken, schieben sich beim Anlegen ins Bild ---
    {
        const float ein = 1.0f - anlege; // 1 = noch außerhalb
        const float ow = 0.15f * B, oh = 0.13f * H;
        const float uw = 0.09f * B, uh = 0.09f * H;
        const float dx = ein * 0.6f * ow, dy = ein * 0.6f * oh;
        // oben links / oben rechts
        ctx.anzeige.zeichneDreieckAA({-dx, -dy}, {-dx, oh - dy}, {ow - dx, -dy}, platte);
        ctx.anzeige.zeichneDreieckAA({B + dx, -dy}, {B - ow + dx, -dy}, {B + dx, oh - dy}, platte);
        ctx.anzeige.zeichneLinieAA({-dx, oh - dy}, {ow - dx, -dy}, std::max(1.5f, 2.2f * m), linie);
        ctx.anzeige.zeichneLinieAA({B + dx, oh - dy}, {B - ow + dx, -dy}, std::max(1.5f, 2.2f * m), linie);
        // unten links / unten rechts (kleiner, damit die normale Anzeige frei bleibt)
        ctx.anzeige.zeichneDreieckAA({-dx, H + dy}, {uw - dx, H + dy}, {-dx, H - uh + dy}, mitDeckkraft(platte, 0.8f));
        ctx.anzeige.zeichneDreieckAA({B + dx, H + dy}, {B + dx, H - uh + dy}, {B - uw + dx, H + dy}, mitDeckkraft(platte, 0.8f));
        ctx.anzeige.zeichneLinieAA({-dx, H - uh + dy}, {uw - dx, H + dy}, std::max(1.2f, 1.8f * m), linie);
        ctx.anzeige.zeichneLinieAA({B + dx, H - uh + dy}, {B - uw + dx, H + dy}, std::max(1.2f, 1.8f * m), linie);
        // dunkler Rand links und rechts (Helm-Visier)
        const int rw = static_cast<int>(0.06f * B);
        DrawRectangleGradientH(0, 0, rw, ctx.hoehe, Color{0, 0, 0, 150}, Color{0, 0, 0, 0});
        DrawRectangleGradientH(ctx.breite - rw, 0, rw, ctx.hoehe, Color{0, 0, 0, 0}, Color{0, 0, 0, 150});
        if (kritisch) {
            const unsigned char ra = static_cast<unsigned char>(60.0f + 70.0f * puls);
            DrawRectangleGradientV(0, 0, ctx.breite, static_cast<int>(0.08f * H), Color{160, 20, 12, ra}, Color{160, 20, 12, 0});
            DrawRectangleGradientV(0, ctx.hoehe - static_cast<int>(0.08f * H), ctx.breite, static_cast<int>(0.08f * H),
                                   Color{160, 20, 12, 0}, Color{160, 20, 12, ra});
        }
    }

    // --- Anzeige unten rechts: ersetzt die Munition der Loadout-Waffe, solange der Anzug an ist ---
    Symbole& sym = symbole();
    const float rand = 24.0f * m;
    const float pw = 330.0f * m, ph = ctx.gross + 92.0f * m;
    const float px = B - rand - pw + 6.0f * m, py = H - rand - ph + 6.0f * m;
    ctx.anzeige.zeichneRundRechteckAA(Rectangle{px, py, pw, ph}, 0.10f, 1.6f * m, Color{9, 11, 14, 255}, linie);
    const float innen = px + 14.0f * m;
    const float rechts = px + pw - 14.0f * m;
    float y = py + 10.0f * m;
    // Titel + Symbol
    const float symH = std::round(22.0f * m);
    float tx = innen;
    if (sym.gibt("streak_juggernaut")) tx += sym.zeichneMitSchatten("streak_juggernaut", tx, y, symH, AMBER) + 8.0f * m;
    const std::string titel = T("events.jugg_titel", "JUGGERNAUT");
    ctx.anzeige.text(titel, tx, y + 0.5f * (symH - 0.86f * ctx.klein), 0.86f * ctx.klein, AMBER);
    if (j.rest > 0.0f) {
        const std::string rest = Tf("events.jugg_rest", "{0} s", {std::to_string(static_cast<int>(std::ceil(j.rest)))});
        const float g = 0.80f * ctx.klein;
        ctx.anzeige.text(rest, rechts - ctx.anzeige.textBreite(rest, g), y + 0.5f * (symH - g), g, Color{230, 230, 230, 255});
    }
    y += symH + 8.0f * m;
    // Anzug-Panzerung
    const float bh = 10.0f * m;
    const float lg = 0.70f * ctx.klein;
    const std::string pzText = T("events.jugg_panzerung", "ANZUG");
    ctx.anzeige.text(pzText, innen, y, lg, Color{200, 214, 228, 255});
    const float bx = innen + 70.0f * m, bw = rechts - bx;
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw, bh}, Color{40, 44, 52, 255});
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw * pzAnteil, bh},
                     kritisch ? mitDeckkraft(ROTWARN, 0.7f + 0.3f * puls) : Color{120, 186, 255, 255});
    y += lg + 8.0f * m;
    // Anlauf
    const std::string alText = T("events.jugg_anlauf", "ANLAUF");
    ctx.anzeige.text(alText, innen, y, lg, Color{200, 214, 228, 255});
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw, bh}, Color{40, 44, 52, 255});
    const float anlauf = std::clamp(j.anlauf, 0.0f, 1.0f);
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw * anlauf, bh},
                     j.feuert ? Color{255, 120, 40, 255} : mitDeckkraft(AMBER, 0.9f));
    y += lg + 6.0f * m;
    // Munition groß
    const std::string zahl = std::to_string(std::max(j.munition, 0));
    const int voll = werte ? werte->killstreaks.juggernaut.munition : 300;
    const std::string vollText = " / " + std::to_string(voll);
    const float bZahl = ctx.anzeige.textBreite(zahl, ctx.gross), bVoll = ctx.anzeige.textBreite(vollText, ctx.mittel);
    const bool knapp = j.munition <= voll / 5;
    ctx.anzeige.text(vollText, rechts - bVoll, py + ph - ctx.mittel - 10.0f * m, ctx.mittel, mitDeckkraft(WHITE, 0.8f));
    ctx.anzeige.text(zahl, rechts - bVoll - bZahl, py + ph - ctx.gross - 6.0f * m, ctx.gross,
                     knapp ? mitDeckkraft(ROTWARN, 0.6f + 0.4f * puls) : WHITE);
    const float wsH = std::round(30.0f * m);
    if (sym.gibt("waffe_minigun")) {
        sym.zeichneMitSchatten("waffe_minigun", innen, py + ph - wsH - 14.0f * m, wsH, WHITE);
    } else {
        ctx.anzeige.text(T("events.jugg_munition", "MINIGUN"), innen, py + ph - lg - 16.0f * m, lg, WHITE);
    }

    // --- Hinweise in der Mitte unten: Anlegen / Feuern / leer ---
    std::string hinweis;
    Color hf = Color{235, 235, 235, 255};
    if (anlege < 0.999f) {
        hinweis = T("events.jugg_anlegen", "Anzug wird angelegt …");
        hf = AMBER;
    } else if (j.munition <= 0) {
        hinweis = T("events.jugg_leer", "MINIGUN LEER – Anzug wird abgelegt");
        hf = ROTWARN;
    } else if (j.anlauf <= 0.01f && j.munition == voll) {
        hinweis = Tf("events.jugg_hinweis", "[{0}] halten: Läufe drehen hoch, dann Dauerfeuer  ·  Im Anzug kein Sprinten",
                     {tasteFuer(ctx.zusatz, Aktion::Feuern)});
    }
    if (!hinweis.empty()) {
        const float g = 0.86f * ctx.klein;
        const float tw = ctx.anzeige.textBreite(hinweis, g);
        const float hx = 0.5f * (B - tw), hy = H - rand - 150.0f * m;
        DrawRectangleRec(Rectangle{hx - 12.0f * m, hy - 5.0f * m, tw + 24.0f * m, g + 10.0f * m}, Color{8, 10, 12, 190});
        ctx.anzeige.text(hinweis, hx, hy, g, hf);
    }
}

bool ksJuggernautHudAktiv(KillstreakArt art, const HudKontext& ctx) {
    (void)art;
    return ctx.z.spieler.ksJuggernaut.anzugAktiv;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ton: synthetische Klänge (44,1 kHz, mono), deterministisch (eigener Rauschgenerator)
// ---------------------------------------------------------------------------------------------------------------------
namespace {

constexpr double PI_D = 3.14159265358979323846;

// Motor-Heulen mit Lauf-Rattern: Frequenz folgt f(t); rattern = Anteil des mechanischen Ratterns.
template <typename Freq>
void motor(TonPcm& aus, double dauer, Freq f, double lautHin, double lautAus, double rattern, std::uint32_t saat) {
    constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
    const int n = static_cast<int>(dauer * RATE);
    aus.daten.resize(static_cast<std::size_t>(n));
    LcgRauschen r(0x4A7C15EDu);
    r.z = saat;
    double p1 = 0.0, p2 = 0.0, pr = 0.0, tief = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double u = t / dauer;
        const double fr = f(u);
        p1 += 2.0 * PI_D * fr / RATE;
        p2 += 2.0 * PI_D * fr * 2.01 / RATE;
        pr += 2.0 * PI_D * (fr / 6.0) / RATE; // Läufe: 6 pro Umdrehung
        tief += 0.18 * (r.naechstes() - tief);
        const double heulen = 0.50 * std::sin(p1) + 0.22 * std::sin(p2) + 0.10 * std::sin(3.0 * p1);
        const double ratt = rattern * tief * (0.5 + 0.5 * std::sin(pr * 6.0));
        const double laut = lautHin + (lautAus - lautHin) * u;
        aus.daten[static_cast<std::size_t>(i)] =
            static_cast<float>(std::tanh(1.3 * laut * (heulen + ratt)) * einAus(t, dauer, 0.01, 0.06));
    }
}

} // namespace

bool erzeugeTrackKlangKsJuggernaut(Klang klang, TonPcm& aus) {
    constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
    aus.kanaele = 1;
    LcgRauschen r(0x4A7C15EDu);
    switch (klang) {
    case Klang::MinigunSchuss: {
        // Kurzer, harter Rotary-Schuss: Knall-Rauschen + tiefer Druck + metallisches Klacken des Verschlusses.
        constexpr double DAUER = 0.17;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double lp = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double x = r.naechstes();
            lp += 0.35 * (x - lp);
            lp2 += 0.06 * (x - lp2);
            const double knall = (0.9 * lp + 0.4 * x * std::exp(-t * 180.0)) * std::exp(-t * 38.0);
            const double druck = 1.1 * std::sin(2.0 * PI_D * (95.0 - 40.0 * t / DAUER) * t) * std::exp(-t * 26.0);
            const double klack = 0.35 * std::sin(2.0 * PI_D * 2300.0 * t) * std::exp(-t * 120.0);
            const double rumpeln = 0.5 * lp2 * std::exp(-t * 14.0);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.6 * (knall + druck + klack + rumpeln)) * einAus(t, DAUER, 0.0005, 0.03));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }
    case Klang::MinigunAnlauf:
        // Elektromotor dreht hoch (0,45 s), das Laufbündel beginnt zu rattern.
        motor(aus, 0.50, [](double u) { return 140.0 + 760.0 * u * u * (3.0 - 2.0 * u); }, 0.45, 0.95, 0.55, 0x1111u);
        normalisiere(aus.daten, 0.82f);
        return true;
    case Klang::MinigunAuslauf:
        // Läufe drehen nach dem Loslassen aus (0,9 s), Heulen fällt ab.
        motor(aus, 0.95, [](double u) { return 120.0 + 780.0 * (1.0 - u) * (1.0 - u); }, 0.95, 0.10, 0.45, 0x2222u);
        normalisiere(aus.daten, 0.78f);
        return true;
    case Klang::MinigunLeer: {
        // Trockenes Klick-Klack der leeren Zuführung + leer drehender Motor, der abfällt.
        motor(aus, 0.70, [](double u) { return 260.0 + 520.0 * (1.0 - u); }, 0.55, 0.05, 0.85, 0x3333u);
        for (int k = 0; k < 3; ++k) {
            const int start = static_cast<int>((0.02 + 0.07 * k) * RATE);
            for (int i = 0; i < static_cast<int>(0.05 * RATE) && start + i < static_cast<int>(aus.daten.size()); ++i) {
                const double t = static_cast<double>(i) / RATE;
                aus.daten[static_cast<std::size_t>(start + i)] +=
                    static_cast<float>(0.9 * std::sin(2.0 * PI_D * 1800.0 * t) * std::exp(-t * 160.0));
            }
        }
        normalisiere(aus.daten, 0.75f);
        return true;
    }
    case Klang::AnzugAn:
    case Klang::AnzugAus: {
        // Servos fahren (An: hoch, Aus: runter), Druckluft zischt, zwei schwere Verriegelungen schlagen ein.
        const bool an = klang == Klang::AnzugAn;
        const double DAUER = an ? 1.15 : 0.85;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double ps = 0.0, hp = 0.0, vor = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DAUER;
            const double fs = an ? 220.0 + 380.0 * u : 520.0 - 330.0 * u;
            ps += 2.0 * PI_D * fs / RATE;
            const double servo = (0.30 * std::sin(ps) + 0.12 * std::sin(2.0 * ps)) * std::sin(PI_D * u);
            const double x = r.naechstes();
            hp = 0.92 * (hp + x - vor); // Hochpass: Zischen
            vor = x;
            const double zisch = 0.22 * hp * (an ? std::exp(-std::pow((t - 0.85) / 0.12, 2.0)) : std::exp(-t * 3.0));
            double schlag = 0.0;
            const double schlaege[2] = {an ? 0.42 : 0.30, an ? 0.78 : -1.0};
            for (double ts : schlaege) {
                if (ts >= 0.0 && t >= ts) {
                    const double d = t - ts;
                    schlag += (0.95 * std::sin(2.0 * PI_D * 62.0 * d) + 0.45 * std::sin(2.0 * PI_D * 410.0 * d)) *
                              std::exp(-d * 22.0);
                }
            }
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * (servo + zisch + schlag)) * einAus(t, DAUER, 0.01, 0.10));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }
    case Klang::AnzugSchritt: {
        // Dumpfer, schwerer Schritt mit metallischem Nachklang der Panzerplatten.
        constexpr double DAUER = 0.30;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            lp += 0.05 * (r.naechstes() - lp);
            const double wumm = 1.0 * std::sin(2.0 * PI_D * (58.0 - 18.0 * t / DAUER) * t) * std::exp(-t * 16.0);
            const double klirr = 0.22 * std::sin(2.0 * PI_D * 940.0 * t) * std::sin(2.0 * PI_D * 1330.0 * t) * std::exp(-t * 28.0);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.4 * (wumm + klirr + 0.6 * lp * std::exp(-t * 20.0))) * einAus(t, DAUER, 0.002, 0.05));
        }
        normalisiere(aus.daten, 0.85f);
        return true;
    }
    default:
        return false;
    }
}

bool spieleTrackEreignisKsJuggernaut(const Ereignis& e, const TonEreignisKontext& ctx) {
    const bool eigener = ctx.eigenerPlatz < 0 || e.spieler < 0 || e.spieler == ctx.eigenerPlatz;
    auto spiele = [&](Klang k, float laut, float hoehe, float verzoegerung = 0.0f) {
        if (eigener) ctx.ton.spiele(k, nullptr, laut, hoehe, verzoegerung);
        else ctx.ton.spiele(k, &e.ort, laut, hoehe, verzoegerung, ctx.verdeckt(e.ort));
    };
    switch (e.art) {
    case EreignisArt::AnzugAn:
        spiele(Klang::AnzugAn, 1.0f, 1.0f);
        return true;
    case EreignisArt::AnzugAus:
        spiele(Klang::AnzugAus, 0.9f, 1.0f);
        return true;
    case EreignisArt::AnzugTreffer:
        if (e.wert == 1) {
            spiele(Klang::AnzugSchritt, 0.40f + 0.45f * std::clamp(e.staerke, 0.0f, 1.0f), ctx.tonhoehe(0.08f));
        } else {
            // Bonus-Panzerung fängt ab: dumpfer Metall-Klang, tiefer, je weniger Panzerung übrig ist.
            spiele(Klang::HelmTreffer, 0.42f, 0.62f + 0.18f * std::clamp(e.staerke, 0.0f, 1.0f));
        }
        return true;
    case EreignisArt::MinigunAnlauf:
        spiele(Klang::MinigunAnlauf, 0.95f, 1.0f);
        return true;
    case EreignisArt::MinigunSchuss:
        spiele(Klang::MinigunSchuss, 1.0f, ctx.tonhoehe(0.05f), e.verzoegerung);
        return true;
    case EreignisArt::MinigunAuslauf:
        spiele(Klang::MinigunAuslauf, 0.55f + 0.40f * std::clamp(e.staerke, 0.0f, 1.0f), 1.0f);
        return true;
    case EreignisArt::MinigunLeer:
        spiele(Klang::MinigunLeer, 0.95f, 1.0f);
        return true;
    default:
        return false;
    }
}

} // namespace milly
