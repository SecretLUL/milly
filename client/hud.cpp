#include "client/hud.h"

#include "client/font.h"
#include "client/hud_extras.h"
#include "client/hud_internal.h"
#include "client/icons.h"
#include "client/scene_frame.h"
#include "client/style.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

using hud_intern::heller;
using hud_intern::hexFarbe;
using hud_intern::ROT;
using hud_intern::SCHATTEN;
using hud_intern::WEISS;

// Analytischer SDF-Fragment-Shader für alle gekrümmten/diagonalen 2D-HUD-Formen (Reload-Ring, Medaillen,
// Zielfernrohr, Holo-Visier, Kreis-Fadenkreuz, Hitmarker, Schadensbögen, Tastenkappen, Dreiecke).
// Weil das HUD auf fertig_ (ohne MSAA) liegt, sorgt dieser Shader für pixelgenaues Antialiasing in jeder Auflösung.
const char* const HUD_FORM_FS = R"GLSL(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

uniform int uModus;
uniform vec2 uGroesse;
uniform vec4 uP1;
uniform vec4 uP2;
uniform vec4 uFarbe2;

const float PI = 3.14159265359;

vec4 ueber(vec4 dst, vec4 src) {
    float a = src.a + dst.a * (1.0 - src.a);
    vec3 rgb = (a > 1e-5) ? (src.rgb * src.a + dst.rgb * dst.a * (1.0 - src.a)) / a : vec3(0.0);
    return vec4(rgb, a);
}

float sdHexPointy(vec2 p, float R) {
    float h = R * 0.866025404;
    const vec3 k = vec3(-0.866025404, 0.5, 0.577350269);
    vec2 hp = abs(p.yx);
    hp -= 2.0 * min(dot(k.xy, hp), 0.0) * k.xy;
    hp -= vec2(clamp(hp.x, -k.z * h, k.z * h), h);
    return length(hp) * sign(hp.y);
}

float sdTriangle(vec2 p, vec2 p0, vec2 p1, vec2 p2) {
    vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / max(dot(e0, e0), 1e-6), 0.0, 1.0);
    vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / max(dot(e1, e1), 1e-6), 0.0, 1.0);
    vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / max(dot(e2, e2), 1e-6), 0.0, 1.0);
    float s = sign(e0.x * e2.y - e0.y * e2.x);
    vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                     vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                     vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
    return -sqrt(d.x) * sign(d.y);
}

void main() {
    vec2 p = (fragTexCoord - 0.5) * uGroesse;
    float aa = 0.72;
    vec4 outCol = vec4(0.0);

    if (uModus == 0) {
        // Ring / Kreis / Bogen: uP1 = (rInnen, rAussen, startRad, sweepRad), uP2.x = weich
        float rIn = uP1.x;
        float rOut = uP1.y;
        float startRad = uP1.z;
        float sweep = uP1.w;
        float r = length(p);
        float dRad = (rIn > 0.001) ? max(rIn - r, r - rOut) : (r - rOut);
        float d = dRad;
        if (sweep < 2.0 * PI - 0.001) {
            float halb = max(0.0005, 0.5 * sweep);
            float mid = startRad + halb;
            float cm = cos(mid), sm = sin(mid);
            vec2 q = vec2(cm * p.x + sm * p.y, -sm * p.x + cm * p.y);
            q.y = abs(q.y);
            float ang = atan(q.y, q.x);
            vec2 sc = vec2(cos(halb), sin(halb));
            float proj = clamp(dot(q, sc), rIn, rOut);
            float dCap = length(q - proj * sc);
            d = (ang > halb) ? dCap : (dRad > 0.0 ? dRad : max(dRad, -dCap));
        }
        float w = max(aa, uP2.x);
        float alpha = 1.0 - smoothstep(-w, w, d);
        outCol = vec4(fragColor.rgb, fragColor.a * alpha);
    } else if (uModus == 1) {
        // Medaillen-Sechseck: uP1 = (R, rahmenDicke, schattenBreite, deckkraft)
        float R = uP1.x;
        float rahmen = uP1.y;
        float schatten = uP1.z;
        float deck = uP1.w;
        float d = sdHexPointy(p, R);
        float dSch = sdHexPointy(p - vec2(0.0, 0.35 * schatten), R);
        float aSch = (1.0 - smoothstep(-aa, schatten + aa, dSch)) * 0.62 * deck;
        vec4 col = vec4(0.0, 0.0, 0.0, aSch);
        float aFuell = (1.0 - smoothstep(-aa, aa, d)) * fragColor.a;
        float licht = clamp(1.0 - 0.14 * (p.y / max(R, 1.0)), 0.86, 1.12);
        col = ueber(col, vec4(clamp(fragColor.rgb * licht, 0.0, 1.0), aFuell));
        if (rahmen > 0.01 && uFarbe2.a > 0.001) {
            float dRahmen = abs(d + 0.35 * rahmen) - 0.5 * rahmen;
            float aRahmen = (1.0 - smoothstep(-aa, aa, dRahmen)) * uFarbe2.a;
            col = ueber(col, vec4(uFarbe2.rgb, aRahmen));
        }
        outCol = col;
    } else if (uModus == 2) {
        // Abgerundetes Rechteck: uP1 = (halbB, halbH, eckRadius, rahmenDicke)
        vec2 b = uP1.xy;
        float rad = min(uP1.z, min(b.x, b.y));
        float rahmen = uP1.w;
        vec2 q = abs(p) - (b - rad);
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rad;
        vec4 col = vec4(fragColor.rgb, (1.0 - smoothstep(-aa, aa, d)) * fragColor.a);
        if (rahmen > 0.01 && uFarbe2.a > 0.001) {
            float dRahmen = abs(d + 0.5 * rahmen) - 0.5 * rahmen;
            float aRahmen = (1.0 - smoothstep(-aa, aa, dRahmen)) * uFarbe2.a;
            col = ueber(col, vec4(uFarbe2.rgb, aRahmen));
        }
        outCol = col;
    } else if (uModus == 3) {
        // Scharfe Linie mit optionalem Schatten: uP1 = (ax, ay, bx, by), uP2 = (dicke, schattenDicke, 0, 0)
        vec2 a = uP1.xy, b = uP1.zw;
        vec2 ab = b - a;
        float len = max(length(ab), 0.001);
        vec2 dir = ab / len;
        vec2 perp = vec2(-dir.y, dir.x);
        vec2 rel = p - 0.5 * (a + b);
        vec2 loc = vec2(abs(dot(rel, dir)), abs(dot(rel, perp)));
        vec4 col = vec4(0.0);
        if (uP2.y > 0.01 && uFarbe2.a > 0.001) {
            float extra = 0.5 * (uP2.y - uP2.x);
            vec2 qs = loc - vec2(0.5 * len + extra, 0.5 * uP2.y);
            float ds = length(max(qs, 0.0)) + min(max(qs.x, qs.y), 0.0);
            col = vec4(uFarbe2.rgb, (1.0 - smoothstep(-aa, aa, ds)) * uFarbe2.a);
        }
        vec2 q = loc - vec2(0.5 * len, 0.5 * uP2.x);
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        col = ueber(col, vec4(fragColor.rgb, (1.0 - smoothstep(-aa, aa, d)) * fragColor.a));
        outCol = col;
    } else if (uModus == 4) {
        // Zielfernrohr-Blende: uP1 = (radius, deckkraft, parallaxX, parallaxY)
        float R = uP1.x;
        float deck = uP1.y;
        float r = length(p);
        float aussen = smoothstep(R - aa, R + aa, r);
        // Kontinuierlicher Augenabstand-Schatten direkt in der Blende (kein abgeschnittener Zusatzring, kein Flackern).
        float rPar = length(p - uP1.zw);
        float t = clamp((rPar - 0.85 * R) / max(0.15 * R, 1.0), 0.0, 1.0);
        float vign = t * t * (3.0 - 2.0 * t) * 0.78;
        outCol = vec4(0.0, 0.0, 0.0, max(aussen, vign) * deck);
    } else if (uModus == 5) {
        // Scharfes Dreieck: uP1 = (v0.x, v0.y, v1.x, v1.y), uP2 = (v2.x, v2.y, 0, 0)
        float d = sdTriangle(p, uP1.xy, uP1.zw, uP2.xy);
        float alpha = 1.0 - smoothstep(-aa, aa, d);
        outCol = vec4(fragColor.rgb, fragColor.a * alpha);
    }

    if (outCol.a <= 0.001) discard;
    finalColor = outCol;
}
)GLSL";

float doppelAnschlag(float groesse) {
    return std::max(0.75f, groesse * 0.035f);
}

const MitspielerZustand* findeZuschauerZiel(const SpielZustand& z, const AnzeigeZusatz& zusatz) {
    if (!zusatz.koopAktiv || !z.spieler.ausgeblutet) return nullptr;
    std::vector<const MitspielerZustand*> lebende;
    for (const MitspielerZustand& mp : z.mitspieler) {
        if (mp.aktiv && !mp.ausgeblutet && !mp.tot) lebende.push_back(&mp);
    }
    if (lebende.empty()) return nullptr;
    const int n = static_cast<int>(lebende.size());
    const int idx = ((zusatz.zuschauerIndex % n) + n) % n;
    return lebende[static_cast<std::size_t>(idx)];
}

void fuelleZuschauerFallback(const MitspielerZustand& ziel, SpielerZustand& sp, WaffenZustand& wf) {
    sp.ort = ziel.ort;
    sp.augenhoehe = ziel.amBodenLiegt ? 0.65f : 1.65f;
    sp.gier = ziel.gier;
    sp.neigung = ziel.neigung;
    sp.duckAnteil = ziel.duckAnteil;
    sp.sprintAnteil = ziel.sprintAnteil;
    sp.zielAnteil = ziel.zielAnteil;
    sp.amBoden = ziel.amBoden;
    sp.rutscht = ziel.rutscht;
    sp.klettert = ziel.klettert;
    sp.amBodenLiegt = ziel.amBodenLiegt;
    sp.ausblutRest = ziel.ausblutRest;
    sp.aufhebeFortschritt = ziel.aufhebeFortschritt;
    sp.aufhebSchutzRest = ziel.aufhebSchutzRest;
    sp.gesundheit = ziel.gesundheit;
    sp.gesundheitMax = ziel.gesundheitMax;
    sp.panzerung = ziel.panzerung;
    sp.panzerungMax = ziel.panzerungMax;
    sp.ersatzPlatten = ziel.ersatzPlatten;
    sp.messerAusgeruestet = ziel.messerAusgeruestet;
    wf.klasse = ziel.aktiveWaffeKlasse;
    wf.laserAn = ziel.laserAn;
}

// --- Mega-Update (v9): modulare HUD-Erweiterungen (Tracks A, B, C, Bosse, VEX, Feld/KS) ---
void zeichneHudErweiterungen(const hud_intern::HudFrame& f) {
    const SpielerZustand& s = f.z.spieler;
    const WellenZustand& wz = f.z.wellen;
    if ((s.tot && !f.zuschauerHud) || wz.phase == WellenPhase::Ende) return;

    if (f.hatVollZuschauer) {
        SpielZustand hudZ = f.z;
        hudZ.spieler = f.z.zuschauer.spieler;
        hudZ.waffe = f.z.zuschauer.waffe;
        hudZ.ruhendeWaffe = f.z.zuschauer.ruhendeWaffe;
        hudZ.waffenPlaetze = f.z.zuschauer.waffenPlaetze;
        hudZ.waffenAnzahl = f.z.zuschauer.waffenAnzahl;
        hudZ.aktiveWaffe = f.z.zuschauer.aktiveWaffe;
        hudZ.ansicht = f.z.zuschauer.ansicht;
        AnzeigeZusatz hudZusatz = f.zusatz;
        hudZusatz.eigenerPlatz = static_cast<std::int8_t>(f.z.zuschauer.platz);
        hudZusatz.killstreaks = f.zusatz.zuschauerKillstreaks;
        const HudKontext hudCtx{f.anzeige, hudZ,    f.hwWerte, f.kamera, hudZusatz, f.breite,       f.hoehe,
                                f.m,       f.klein, f.mittel,  f.gross,  f.spielzeit, f.schiessstand, wz.hardcore};
        zeichneHudAusruestung(hudCtx);
        zeichneHudEvents(hudCtx);
        zeichneHudVex(hudCtx);
        zeichneHudPing(hudCtx);
        zeichneHudBosse(hudCtx);
        zeichneHudFeldKs(hudCtx); // Grundgerüst 29.11.2026
    } else {
        const HudKontext hudCtx{f.anzeige, f.z,     f.hwWerte, f.kamera, f.zusatz,    f.breite,       f.hoehe,
                                f.m,       f.klein, f.mittel,  f.gross,  f.spielzeit, f.schiessstand, wz.hardcore};
        if (!s.tot) zeichneHudAusruestung(hudCtx);
        zeichneHudEvents(hudCtx);
        zeichneHudVex(hudCtx);
        zeichneHudPing(hudCtx);
        zeichneHudBosse(hudCtx);
        zeichneHudFeldKs(hudCtx); // Grundgerüst 29.11.2026
    }
}

// --- Tod & Blendgranate (oberste Bildschicht) ---
void zeichneHudTodUndBlendung(const hud_intern::HudFrame& f) {
    const SpielerZustand& s = f.z.spieler;
    const WellenZustand& wz = f.z.wellen;
    if (s.tot && wz.phase == WellenPhase::Aus) {
        DrawRectangle(0, 0, f.breite, f.hoehe, Color{20, 0, 0, 120});
        const std::string oben = Tw("Du bist gefallen");
        const std::string unten =
            Tw("Neustart in ") + std::to_string(static_cast<int>(std::ceil(std::max(s.neustartRest, 0.0f)))) + " …";
        f.anzeige.text(oben, f.mx - 0.5f * f.anzeige.textBreite(oben, f.gross), f.my - f.gross, f.gross, ROT);
        f.anzeige.text(unten, f.mx - 0.5f * f.anzeige.textBreite(unten, f.mittel), f.my + 12.0f * f.m, f.mittel, WEISS);
    } else if (s.tot && (!f.zusatz.koopAktiv || wz.phase == WellenPhase::Ende)) {
        // Wellen-Modus: Die Runde ist vorbei; die Auswertung kommt als Fenster darüber.
        DrawRectangle(0, 0, f.breite, f.hoehe, Color{20, 0, 0, 140});
        const std::string oben = Tw("Runde vorbei");
        f.anzeige.text(oben, f.mx - 0.5f * f.anzeige.textBreite(oben, f.gross), 0.16f * static_cast<float>(f.hoehe), f.gross, ROT);
    }

    // --- Blendgranate (M3): weißes Bild, das langsam verblasst --------------------------
    if (f.z.anzeige.blendung > 0.0f) {
        const float weiss = std::clamp(f.z.anzeige.blendung / 1.2f, 0.0f, 1.0f);
        DrawRectangle(0, 0, f.breite, f.hoehe, mitDeckkraft(Color{255, 255, 250, 255}, 0.97f * weiss));
    }
}

} // namespace

namespace hud_intern {

// Symbol einer Waffe: `waffe_<kennung>.svg` (vom Waffenmodell abgezeichnet).
const char* waffenSymbol(int klasse) {
    static std::string namen[WAFFEN_ANZAHL];
    if (klasse < 0 || klasse >= WAFFEN_ANZAHL) klasse = 0;
    std::string& name = namen[static_cast<std::size_t>(klasse)];
    if (name.empty()) name = std::string("waffe_") + waffenKennung(static_cast<WaffenKlasse>(klasse));
    return name.c_str();
}

std::string tasteKurz(const HudFrame& f, Aktion ak) {
    return tasteKurzName(f.e ? f.e->tasten[static_cast<std::size_t>(ak)] : standardTaste(ak));
}

float kappenBreite(const HudFrame& f, const std::string& t, float g) {
    return std::round(std::max(f.anzeige.textBreite(t, g) + 0.64f * g, 1.3f * g));
}

// Kleine Tastenkappe (für Hinweise wie [E]); liefert ihre Breite.
float zeichneKappe(const HudFrame& f, const std::string& t, float x, float y, float g, float deck) {
    const float tb = f.anzeige.textBreite(t, g);
    const float b = std::max(tb + 0.64f * g, 1.3f * g), h = std::round(1.24f * g);
    const Rectangle r{std::round(x), std::round(y), std::round(b), h};
    f.anzeige.zeichneRundRechteckAA(r, 0.3f, std::max(1.0f, std::round(1.3f * f.m)),
                                    mitDeckkraft(Color{12, 16, 21, 205}, deck),
                                    mitDeckkraft(Color{232, 236, 240, 150}, deck));
    f.anzeige.textOhneSchatten(t, r.x + 0.5f * (r.width - tb), r.y + 0.12f * g, g, mitDeckkraft(WEISS, deck));
    return r.width;
}

} // namespace hud_intern

void Anzeige::starte(int bildHoehe, int schriftKandidat) {
    beende();
    geladeneHoehe_ = bildHoehe;
    mass_ = static_cast<float>(bildHoehe) / 1080.0f;
    // Manche Schriften wirken bei gleicher Pixelgröße kleiner; der Ausgleich hält die Anzeige gleich gut lesbar.
    const float ausgleich = schriftMitgeliefert(schriftKandidat, true) ? schriftFamilie(schriftKandidat).ausgleich : 1.0f;
    klein_ = std::round(21.0f * mass_ * ausgleich);
    mittel_ = std::round(30.0f * mass_ * ausgleich);
    gross_ = std::round(58.0f * mass_ * ausgleich);

    // Die mitgelieferte Schrift (M5d, Schritt 14; fette Schnitte für die Anzeige). Fehlt sie, die von Windows
    // (Segoe UI), sonst die Schrift von raylib. Zeichen 32 bis 255 decken die deutschen Umlaute ab.
    const std::string pfad = schriftDatei(schriftKandidat, true);
    if (!pfad.empty()) {
        std::vector<int> zeichen;
        for (int c = 32; c <= 255; ++c) {
            if (c < 127 || c > 160) zeichen.push_back(c); // dazwischen liegen keine druckbaren Zeichen
        }
        zeichen.push_back(0x2026); // Auslassungspunkte
        for (int c : {0x2013, 0x201E, 0x201C}) zeichen.push_back(c); // – „ “ (M4b: Einblendungen)
        // Native kleine/mittlere HUD-Schrift (Kill-Feed, Scoreboard, Tastenkappen, XP, Medaillen-Namen).
        const int kleinPx = std::clamp(static_cast<int>(std::round(mittel_ * 1.15f)), 24, 64);
        schriftKlein_ = LoadFontEx(pfad.c_str(), kleinPx, zeichen.data(), static_cast<int>(zeichen.size()));
        eigeneSchriftKlein_ = schriftKlein_.texture.id != 0 && schriftKlein_.glyphCount > 0;
        if (eigeneSchriftKlein_) {
            GenTextureMipmaps(&schriftKlein_.texture);
            SetTextureFilter(schriftKlein_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        schrift_ = LoadFontEx(pfad.c_str(), static_cast<int>(gross_), zeichen.data(), static_cast<int>(zeichen.size()));
        eigeneSchrift_ = schrift_.texture.id != 0 && schrift_.glyphCount > 0;
        if (eigeneSchrift_) {
            GenTextureMipmaps(&schrift_.texture);
            SetTextureFilter(schrift_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        // Zweite, hochauflösende Titel-Schrift (bis ~240 px bei 1440p) für große Einblendungen
        // („WELLE X“, Countdown, Zwischenziel, Serien), damit große Schrift nie matschig hochskaliert wird.
        const int titelPx = std::clamp(static_cast<int>(std::round(gross_ * 3.0f)), 140, 256);
        schriftGross_ = LoadFontEx(pfad.c_str(), titelPx, zeichen.data(), static_cast<int>(zeichen.size()));
        eigeneSchriftGross_ = schriftGross_.texture.id != 0 && schriftGross_.glyphCount > 0;
        if (eigeneSchriftGross_) {
            GenTextureMipmaps(&schriftGross_.texture);
            SetTextureFilter(schriftGross_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        // Normaler Schnitt derselben Familie für Untertitel-Fließtext (Sprecher bleibt fett).
        const std::string pfadNormal = schriftDatei(schriftKandidat, false);
        if (!pfadNormal.empty()) {
            schriftNormal_ = LoadFontEx(pfadNormal.c_str(), kleinPx, zeichen.data(), static_cast<int>(zeichen.size()));
            eigeneSchriftNormal_ = schriftNormal_.texture.id != 0 && schriftNormal_.glyphCount > 0;
            if (eigeneSchriftNormal_) {
                GenTextureMipmaps(&schriftNormal_.texture);
                SetTextureFilter(schriftNormal_.texture, TEXTURE_FILTER_TRILINEAR);
            }
        }
    }
    if (!eigeneSchrift_) schrift_ = GetFontDefault();

    // Analytischer SDF-Shader + 1x1 weiße Textur für gestochen scharfe 2D-HUD-Formen.
    formShader_ = LoadShaderFromMemory(nullptr, HUD_FORM_FS);
    if (formShader_.id != 0) {
        ortModus_ = GetShaderLocation(formShader_, "uModus");
        ortGroesse_ = GetShaderLocation(formShader_, "uGroesse");
        ortP1_ = GetShaderLocation(formShader_, "uP1");
        ortP2_ = GetShaderLocation(formShader_, "uP2");
        ortFarbe2_ = GetShaderLocation(formShader_, "uFarbe2");
    }
    Image wBild = GenImageColor(1, 1, WHITE);
    weiss_ = LoadTextureFromImage(wBild);
    UnloadImage(wBild);
}

void Anzeige::aktualisiereGroesse(int bildHoehe, int schriftKandidat) {
    if (bildHoehe <= 0 || bildHoehe == geladeneHoehe_) return;
    starte(bildHoehe, schriftKandidat);
}

void Anzeige::beende() {
    if (eigeneSchriftKlein_) UnloadFont(schriftKlein_);
    if (eigeneSchrift_) UnloadFont(schrift_);
    if (eigeneSchriftGross_) UnloadFont(schriftGross_);
    if (eigeneSchriftNormal_) UnloadFont(schriftNormal_);
    if (formShader_.id != 0) UnloadShader(formShader_);
    if (weiss_.id != 0) UnloadTexture(weiss_);
    eigeneSchriftKlein_ = false;
    eigeneSchrift_ = false;
    eigeneSchriftGross_ = false;
    eigeneSchriftNormal_ = false;
    geladeneHoehe_ = 0;
    schriftKlein_ = Font{};
    schrift_ = Font{};
    schriftGross_ = Font{};
    schriftNormal_ = Font{};
    formShader_ = Shader{};
    weiss_ = Texture2D{};
    ortModus_ = ortGroesse_ = ortP1_ = ortP2_ = ortFarbe2_ = -1;
}

const Font& Anzeige::waehleSchrift(float groesse) const {
    if (eigeneSchriftGross_ && groesse > gross_ * 1.05f) return schriftGross_;
    if (eigeneSchriftKlein_ && groesse <= mittel_ * 1.15f) return schriftKlein_;
    return schrift_;
}

const Font& Anzeige::waehleSchriftNormal(float groesse) const {
    if (eigeneSchriftNormal_ && groesse <= mittel_ * 1.6f) return schriftNormal_;
    return waehleSchrift(groesse);
}

void Anzeige::zeichneFormQuad(Rectangle ziel, int modus, const float p1[4], const float p2[4], Color farbe, Color farbe2) const {
    if (formShader_.id == 0 || weiss_.id == 0 || ziel.width <= 0.0f || ziel.height <= 0.0f) return;
    const float gr[2] = {ziel.width, ziel.height};
    const float f2[4] = {static_cast<float>(farbe2.r) / 255.0f, static_cast<float>(farbe2.g) / 255.0f,
                         static_cast<float>(farbe2.b) / 255.0f, static_cast<float>(farbe2.a) / 255.0f};
    BeginShaderMode(formShader_);
    SetShaderValue(formShader_, ortModus_, &modus, SHADER_UNIFORM_INT);
    SetShaderValue(formShader_, ortGroesse_, gr, SHADER_UNIFORM_VEC2);
    SetShaderValue(formShader_, ortP1_, p1, SHADER_UNIFORM_VEC4);
    SetShaderValue(formShader_, ortP2_, p2, SHADER_UNIFORM_VEC4);
    SetShaderValue(formShader_, ortFarbe2_, f2, SHADER_UNIFORM_VEC4);
    DrawTexturePro(weiss_, Rectangle{0.0f, 0.0f, 1.0f, 1.0f}, ziel, Vector2{0.0f, 0.0f}, 0.0f, farbe);
    EndShaderMode();
}

void Anzeige::zeichneRingAA(Vector2 mitte, float rInnen, float rAussen, float startGrad, float endGrad, Color farbe, float weich) const {
    if (rAussen <= 0.0f || farbe.a == 0) return;
    float sweepGrad = endGrad - startGrad;
    if (sweepGrad <= 0.001f) return;
    if (sweepGrad > 360.0f) sweepGrad = 360.0f;
    if (formShader_.id == 0 || weiss_.id == 0) {
        DrawRing(mitte, rInnen, rAussen, startGrad, startGrad + sweepGrad, 64, farbe);
        return;
    }
    const float pad = std::max(2.0f, weich + 2.0f);
    const float halb = rAussen + pad;
    const float p1[4] = {std::max(0.0f, rInnen), rAussen, startGrad * (PI / 180.0f), sweepGrad * (PI / 180.0f)};
    const float p2[4] = {weich, 0.0f, 0.0f, 0.0f};
    zeichneFormQuad(Rectangle{mitte.x - halb, mitte.y - halb, 2.0f * halb, 2.0f * halb}, 0, p1, p2, farbe);
}

void Anzeige::zeichneKreisAA(Vector2 mitte, float radius, Color farbe) const {
    zeichneRingAA(mitte, 0.0f, radius, 0.0f, 360.0f, farbe, 0.0f);
}

void Anzeige::zeichneMedailleAA(Vector2 mitte, float radius, float rahmenDicke, float schattenBreite, Color fuellFarbe,
                                Color rahmenFarbe, float deckkraft) const {
    if (radius <= 0.0f || deckkraft <= 0.001f) return;
    if (formShader_.id == 0 || weiss_.id == 0) {
        DrawPoly(mitte, 6, radius + schattenBreite, 30.0f, mitDeckkraft(SCHATTEN, deckkraft));
        DrawPoly(mitte, 6, radius, 30.0f, fuellFarbe);
        DrawPolyLinesEx(mitte, 6, radius, 30.0f, rahmenDicke, rahmenFarbe);
        return;
    }
    const float halb = radius + schattenBreite + rahmenDicke + 3.0f;
    const float p1[4] = {radius, rahmenDicke, schattenBreite, deckkraft};
    const float p2[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    zeichneFormQuad(Rectangle{mitte.x - halb, mitte.y - halb, 2.0f * halb, 2.0f * halb}, 1, p1, p2, fuellFarbe, rahmenFarbe);
}

void Anzeige::zeichneRundRechteckAA(Rectangle r, float eckAnteil, float rahmenDicke, Color fuellFarbe, Color rahmenFarbe) const {
    if (r.width <= 0.0f || r.height <= 0.0f) return;
    if (formShader_.id == 0 || weiss_.id == 0) {
        DrawRectangleRounded(r, eckAnteil, 8, fuellFarbe);
        if (rahmenDicke > 0.0f) DrawRectangleRoundedLinesEx(r, eckAnteil, 8, rahmenDicke, rahmenFarbe);
        return;
    }
    const float pad = 2.0f;
    const float eckRadius = 0.5f * std::min(r.width, r.height) * std::clamp(eckAnteil, 0.0f, 1.0f);
    const float p1[4] = {0.5f * r.width, 0.5f * r.height, eckRadius, rahmenDicke};
    const float p2[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    zeichneFormQuad(Rectangle{r.x - pad, r.y - pad, r.width + 2.0f * pad, r.height + 2.0f * pad}, 2, p1, p2, fuellFarbe, rahmenFarbe);
}

void Anzeige::zeichneLinieAA(Vector2 von, Vector2 bis, float dicke, Color farbe, float schattenDicke, Color schattenFarbe) const {
    if (farbe.a == 0 && schattenFarbe.a == 0) return;
    if (formShader_.id == 0 || weiss_.id == 0) {
        if (schattenDicke > 0.0f && schattenFarbe.a > 0) DrawLineEx(von, bis, schattenDicke, schattenFarbe);
        DrawLineEx(von, bis, dicke, farbe);
        return;
    }
    const float rand = std::max(dicke, schattenDicke) + 3.0f;
    const float minX = std::min(von.x, bis.x) - rand;
    const float minY = std::min(von.y, bis.y) - rand;
    const float maxX = std::max(von.x, bis.x) + rand;
    const float maxY = std::max(von.y, bis.y) + rand;
    const float cx = 0.5f * (minX + maxX);
    const float cy = 0.5f * (minY + maxY);
    const float p1[4] = {von.x - cx, von.y - cy, bis.x - cx, bis.y - cy};
    const float p2[4] = {dicke, schattenDicke, 0.0f, 0.0f};
    zeichneFormQuad(Rectangle{minX, minY, maxX - minX, maxY - minY}, 3, p1, p2, farbe, schattenFarbe);
}

void Anzeige::zeichneOptikBlendeAA(Vector2 mitte, float radius, int breite, int hoehe, float deckkraft,
                                   Vector2 parallax) const {
    if (deckkraft <= 0.001f) return;
    if (formShader_.id == 0 || weiss_.id == 0) {
        const float aussen = std::sqrt(mitte.x * mitte.x + mitte.y * mitte.y) + 4.0f;
        DrawRing(mitte, radius, aussen, 0.0f, 360.0f, 128, mitDeckkraft(Color{0, 0, 0, 255}, deckkraft));
        return;
    }
    const float p1[4] = {radius, deckkraft, parallax.x, parallax.y};
    const float p2[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    zeichneFormQuad(Rectangle{0.0f, 0.0f, static_cast<float>(breite), static_cast<float>(hoehe)}, 4, p1, p2, WHITE);
}

void Anzeige::zeichneDreieckAA(Vector2 a, Vector2 b, Vector2 c, Color farbe) const {
    if (farbe.a == 0) return;
    if (formShader_.id == 0 || weiss_.id == 0) {
        DrawTriangle(a, c, b, farbe);
        DrawTriangle(a, b, c, farbe);
        return;
    }
    const float pad = 2.0f;
    const float minX = std::min({a.x, b.x, c.x}) - pad;
    const float minY = std::min({a.y, b.y, c.y}) - pad;
    const float maxX = std::max({a.x, b.x, c.x}) + pad;
    const float maxY = std::max({a.y, b.y, c.y}) + pad;
    const float cx = 0.5f * (minX + maxX);
    const float cy = 0.5f * (minY + maxY);
    const float p1[4] = {a.x - cx, a.y - cy, b.x - cx, b.y - cy};
    const float p2[4] = {c.x - cx, c.y - cy, 0.0f, 0.0f};
    zeichneFormQuad(Rectangle{minX, minY, maxX - minX, maxY - minY}, 5, p1, p2, farbe);
}

void Anzeige::zeichneLeistung(int modus, double fps, double bildMs, bool koop, int pingMs, unsigned int akzentRgbHex,
                              int bildHoehe, float xVersatz) {
    if (modus <= LEISTUNG_AUS) return;
    const float m = bildHoehe > 0 ? static_cast<float>(bildHoehe) / 1080.0f : mass_;
    const float skalierung = mass_ > 0.01f ? (m / mass_) : 1.0f;
    const float g = std::max(14.0f, std::round(klein_ * skalierung * 0.84f));
    const int fpsGanz = static_cast<int>(std::lround(std::max(0.0, fps)));
    std::string inhalt = std::to_string(fpsGanz) + " FPS";
    if (modus >= LEISTUNG_VOLL) {
        const int msZehntel = static_cast<int>(std::lround(std::max(0.0, bildMs) * 10.0));
        inhalt += "  ·  " + std::to_string(msZehntel / 10) + "," + std::to_string(msZehntel % 10) + " ms";
        if (koop) inhalt += "  ·  " + std::to_string(pingMs) + " ms Ping";
    }
    const float tb = textBreite(inhalt, g);
    const float x = std::round(xVersatz + 14.0f * m);
    const float y = std::round(8.0f * m);
    const float padX = std::round(10.0f * m);
    const float padY = std::round(4.0f * m);
    const float streifenB = std::max(2.0f, std::round(3.0f * m));
    const Rectangle box{x, y, tb + 2.0f * padX + streifenB, g + 2.0f * padY};
    const Color akzent = hexFarbe(akzentRgbHex);
    DrawRectangleRec(box, Color{10, 14, 19, 210});
    DrawRectangleLinesEx(box, 1.0f, Color{255, 255, 255, 34});
    DrawRectangleRec(Rectangle{x, y, streifenB, box.height}, akzent);
    const Color farbe = fpsGanz >= 120 || fpsGanz == 0 ? WEISS : (fpsGanz >= 60 ? heller(akzent, 0.28f) : ROT);
    text(inhalt, x + padX + streifenB, y + padY, g, farbe);
}

float Anzeige::textBreite(const std::string& inhalt, float groesse) const {
    return MeasureTextEx(waehleSchrift(groesse), inhalt.c_str(), groesse, 0.0f).x;
}

void Anzeige::text(const std::string& inhalt, float x, float y, float groesse, Color farbe) {
    const Font& f = waehleSchrift(groesse);
    const float versatz = std::max(1.0f, groesse * 0.05f);
    DrawTextEx(f, inhalt.c_str(), Vector2{x + versatz, y + versatz}, groesse, 0.0f,
               mitDeckkraft(SCHATTEN, static_cast<float>(farbe.a) / 255.0f));
    DrawTextEx(f, inhalt.c_str(), Vector2{x, y}, groesse, 0.0f, farbe);
}

void Anzeige::textOhneSchatten(const std::string& inhalt, float x, float y, float groesse, Color farbe) const {
    DrawTextEx(waehleSchrift(groesse), inhalt.c_str(), Vector2{x, y}, groesse, 0.0f, farbe);
}

float Anzeige::textBreiteNormal(const std::string& inhalt, float groesse) const {
    return MeasureTextEx(waehleSchriftNormal(groesse), inhalt.c_str(), groesse, 0.0f).x;
}

void Anzeige::textNormal(const std::string& inhalt, float x, float y, float groesse, Color farbe) {
    const Font& f = waehleSchriftNormal(groesse);
    const float versatz = std::max(1.0f, groesse * 0.045f);
    DrawTextEx(f, inhalt.c_str(), Vector2{x + versatz, y + versatz}, groesse, 0.0f,
               mitDeckkraft(SCHATTEN, static_cast<float>(farbe.a) / 255.0f));
    DrawTextEx(f, inhalt.c_str(), Vector2{x, y}, groesse, 0.0f, farbe);
}

float Anzeige::textBreiteExtraFett(const std::string& inhalt, float groesse) const {
    return textBreite(inhalt, groesse) + doppelAnschlag(groesse);
}

void Anzeige::textExtraFett(const std::string& inhalt, float x, float y, float groesse, Color farbe) {
    const Font& f = waehleSchrift(groesse);
    const float versatz = std::max(1.0f, groesse * 0.05f);
    const float dick = doppelAnschlag(groesse);
    const Color schatten = mitDeckkraft(SCHATTEN, static_cast<float>(farbe.a) / 255.0f);
    DrawTextEx(f, inhalt.c_str(), Vector2{x + versatz, y + versatz}, groesse, 0.0f, schatten);
    DrawTextEx(f, inhalt.c_str(), Vector2{x + dick + versatz, y + versatz}, groesse, 0.0f, schatten);
    DrawTextEx(f, inhalt.c_str(), Vector2{x, y}, groesse, 0.0f, farbe);
    DrawTextEx(f, inhalt.c_str(), Vector2{x + dick, y}, groesse, 0.0f, farbe);
}

void Anzeige::textKontur(const std::string& inhalt, float x, float y, float groesse, Color farbe) {
    const Font& f = waehleSchrift(groesse);
    const float deck = static_cast<float>(farbe.a) / 255.0f;
    // Feine, kreisrunde Kontur (16 Richtungen, begrenzte Dicke) + weicher Schlagschatten:
    // bleibt auch bei 200+ px Wellen-Titeln scharf ohne Treppen-Ecken.
    const float d = std::clamp(groesse * 0.032f, 1.4f, 4.5f * mass_);
    const float schatten = std::clamp(groesse * 0.05f, 2.0f, 7.0f * mass_);
    DrawTextEx(f, inhalt.c_str(), Vector2{x + schatten, y + schatten}, groesse, 0.0f,
               mitDeckkraft(Color{0, 0, 0, 150}, deck));
    const Color dunkel = mitDeckkraft(Color{0, 0, 0, 195}, deck);
    constexpr int SCHRITTE = 16;
    for (int i = 0; i < SCHRITTE; ++i) {
        const float w = (2.0f * PI * static_cast<float>(i)) / static_cast<float>(SCHRITTE);
        DrawTextEx(f, inhalt.c_str(), Vector2{x + std::cos(w) * d, y + std::sin(w) * d}, groesse, 0.0f, dunkel);
    }
    DrawTextEx(f, inhalt.c_str(), Vector2{x, y}, groesse, 0.0f, farbe);
}

void Anzeige::zeichneNotiz(const std::string& inhalt, const char* symbol, float alter, int breite, int hoehe,
                           unsigned int akzentRgbHex) {
    if (alter < 0.0f || alter > 2.6f || inhalt.empty()) return;
    const float m = mass_;
    const float deck = sanft(alter / 0.12f) * (1.0f - sanft((alter - 2.1f) / 0.5f));
    const float g = klein_;
    const float sh = std::round(1.15f * g);
    const float padX = std::round(14.0f * m), padY = std::round(9.0f * m);
    const float sb = symbol ? symbole().breite(symbol, sh) + 10.0f * m : 0.0f;
    const float b = sb + textBreite(inhalt, g) + 2.0f * padX + 4.0f * m;
    const float h = std::max(sh, g) + 2.0f * padY;
    const float x = static_cast<float>(breite) - 36.0f * m - b + (1.0f - sanft(alter / 0.18f)) * 30.0f * m;
    // Über der Munitions-Anzeige und der Feld-Ausrüstung, damit sich nichts überdeckt.
    const float y = static_cast<float>(hoehe) - 36.0f * m - 315.0f * m - h;
    DrawRectangleRec(Rectangle{x, y, b, h}, mitDeckkraft(Color{10, 14, 19, 215}, deck));
    DrawRectangleRec(Rectangle{x, y, std::max(2.0f, std::round(4.0f * m)), h}, mitDeckkraft(hexFarbe(akzentRgbHex), deck));
    if (symbol) symbole().zeichne(symbol, x + padX + 4.0f * m, y + 0.5f * (h - sh), sh, mitDeckkraft(hexFarbe(akzentRgbHex), deck));
    text(inhalt, x + padX + 4.0f * m + sb, y + 0.5f * (h - g), g, mitDeckkraft(WEISS, deck));
}

void Anzeige::zeichneSpiel(const SpielZustand& z, const WaffenWerte& waffe, const KameraDaten& kamera, int breite,
                           int hoehe, double spielzeit, bool schiessstand, const std::string& andereWaffe,
                           const AnzeigeZusatz& zusatz) {
    const SpielerZustand& s = z.spieler;
    const bool hc = z.wellen.hardcore;
    // So viele Punkte hält eine Platte (config\player.toml, im Hardcore-Modus halbiert).
    const float punkteProPlatte =
        (zusatz.werte ? std::max(zusatz.werte->panzer.punkteProPlatte, 1.0f) : 50.0f) *
        (hc && zusatz.werte ? std::max(zusatz.werte->hardcore.spielerPanzerFaktor, 0.05f) : 1.0f);
    const Einstellungen* e = zusatz.einstellungen;
    const float hudSkala = e ? std::clamp(e->anzeigeGroesse, 0.75f, 1.50f) : 1.0f;
    const float m = mass_ * hudSkala;
    const float klein = klein_ * hudSkala;
    const float mittel = mittel_ * hudSkala;
    const float gross = gross_ * hudSkala;
    const float mx = 0.5f * static_cast<float>(breite), my = 0.5f * static_cast<float>(hoehe);
    const float rand = 36.0f * m;
    const float seitenverhaeltnis = static_cast<float>(breite) / static_cast<float>(std::max(hoehe, 1));

    obenBelegtBis_ = 0.0f;
    obenLinksBelegtBis_ = rand;
    untenLinksFreiAb_ = static_cast<float>(hoehe) - rand;
    untenRechtsFreiAb_ = static_cast<float>(hoehe) - rand;

    // Akzentfarbe der Menüs (M5d): Sie ersetzt das frühere Gelb für alle Hervorhebungen.
    const Color akzent = hexFarbe(akzentRgb(e ? e->akzent : 0));
    const Color gelb = heller(akzent, 0.28f);

    // Koop-Zuschauerziel früh auflösen (wird sowohl für Scope/Visier als auch für das Koop-HUD gebraucht).
    const MitspielerZustand* zuschauerZiel = findeZuschauerZiel(z, zusatz);
    const bool zuschauerHud = zusatz.koopAktiv && s.ausgeblutet && zuschauerZiel != nullptr;
    const bool hatVollZuschauer = zuschauerHud && z.zuschauer.aktiv && z.zuschauer.platz == zuschauerZiel->platz;
    SpielerZustand zuschauerFallbackSp;
    WaffenZustand zuschauerFallbackWaffe;
    if (zuschauerHud && !hatVollZuschauer) {
        fuelleZuschauerFallback(*zuschauerZiel, zuschauerFallbackSp, zuschauerFallbackWaffe);
    }

    const SpielerZustand& hs = hatVollZuschauer ? z.zuschauer.spieler : (zuschauerHud ? zuschauerFallbackSp : s);
    const WaffenZustand& hw = hatVollZuschauer ? z.zuschauer.waffe : (zuschauerHud ? zuschauerFallbackWaffe : z.waffe);
    const WaffenWerte& hwWerte = (zuschauerHud && zusatz.hatZuschauerWaffe) ? zusatz.zuschauerWaffe : waffe;
    const AnsichtZustand& ha = hatVollZuschauer ? z.zuschauer.ansicht : z.ansicht;
    const auto& hwPlaetze = hatVollZuschauer ? z.zuschauer.waffenPlaetze : z.waffenPlaetze;
    const int hwAnzahl = hatVollZuschauer ? z.zuschauer.waffenAnzahl : (zuschauerHud ? 1 : z.waffenAnzahl);
    const int hwAktiv = hatVollZuschauer ? z.zuschauer.aktiveWaffe : (zuschauerHud ? 0 : z.aktiveWaffe);
    const bool hudAktiv = !s.tot || zuschauerHud;

    // --- EMP-Störung (Techniker): deterministisches Flackern & Zittern für Visiere & Fadenkreuz ---
    const bool empAktiv = hudAktiv && !hs.tot && hs.empRest > 0.01f;
    const float empStaerke = empAktiv ? std::clamp(hs.empRest / 0.65f, 0.0f, 1.0f) : 0.0f;
    const float empTakt = std::floor(static_cast<float>(spielzeit) * 22.0f);
    const float empZitterX = empAktiv ? std::sin(empTakt * 12.7f) * 4.5f * m * empStaerke : 0.0f;
    const float empZitterY = empAktiv ? std::cos(empTakt * 9.3f) * 3.0f * m * empStaerke : 0.0f;
    const bool empAussetzer = empAktiv && (std::sin(empTakt * 7.13f) > 0.66f);

    const bool zuschauerSicht =
        zuschauerHud && zusatz.zuschauerFirstPerson && zusatz.hatZuschauerWaffe && !hs.messerAusgeruestet && !hs.moerserZielt;
    const bool sichtAktiv = zuschauerSicht || (!s.tot && !s.messerAusgeruestet && !s.moerserZielt);
    const float optikBild = sichtAktiv ? optikBildAnteil(hwWerte, hs.zielAnteil) : 0.0f;

    const hud_intern::HudFrame frame{
        *this,
        symbole(),
        z,
        waffe,
        kamera,
        zusatz,
        andereWaffe,
        e,
        hs,
        hw,
        hwWerte,
        ha,
        hwPlaetze,
        hwAnzahl,
        hwAktiv,
        zuschauerZiel,
        zuschauerHud,
        hatVollZuschauer,
        hudAktiv,
        zuschauerSicht,
        breite,
        hoehe,
        spielzeit,
        schiessstand,
        hc,
        punkteProPlatte,
        m,
        klein,
        mittel,
        gross,
        mx,
        my,
        rand,
        kamera.gier,
        kamera.sichtfeldGrad,
        seitenverhaeltnis,
        akzent,
        gelb,
        empAktiv,
        empStaerke,
        empTakt,
        empZitterX,
        empZitterY,
        empAussetzer,
        sichtAktiv,
        optikBild,
    };

    // Exakte Z-Order der HUD-Schichten (unverändert gegenüber dem ursprünglichen zeichneSpiel)
    hud_intern::zeichneHudKampf(frame);
    hud_intern::zeichneHudStatus(frame);
    hud_intern::zeichneHudKoop(frame);
    zeichneHudErweiterungen(frame);
    hud_intern::zeichneHudScoreboard(frame);
    hud_intern::zeichneHudHinweise(frame);
    zeichneHudTodUndBlendung(frame);
}

} // namespace milly
