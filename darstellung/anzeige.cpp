#include "darstellung/anzeige.h"

#include "darstellung/effekte.h"
#include "darstellung/hud_extras.h"
#include "darstellung/profil_grafik.h"
#include "darstellung/schrift.h"
#include "darstellung/stil.h"
#include "darstellung/symbole.h"
#include "darstellung/szenenbild.h"
#include "darstellung/text.h"
#include "kern/mathe.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

const Color WEISS = {245, 245, 245, 255};
// Die Farbe für Hervorhebungen. Seit M5d (Schritt 16.2) ist das die Akzentfarbe der Menüs (etwas aufgehellt,
// damit Schrift vor dunklem Grund gut lesbar bleibt); zeichneSpiel setzt sie in jedem Bild.
Color GELB = {255, 222, 110, 255};
Color AKZENT = {242, 169, 59, 255};
const Color GRUEN = {150, 255, 150, 255};
const Color DUNKEL = {10, 14, 19, 255};
const Color ROT = {255, 62, 52, 255};
const Color SCHATTEN = {0, 0, 0, 170};
const Color BRANDFARBE = {255, 150, 60, 255};
const Color PANZERFARBE = {110, 200, 255, 255};

// Schadenszahl ohne unnötige Nachkommastellen: "28" oder "22,4".
std::string schadenText(float schaden) {
    const int zehntel = static_cast<int>(std::lround(schaden * 10.0f));
    std::string text = std::to_string(zehntel / 10);
    if (zehntel % 10 != 0) text += "," + std::to_string(zehntel % 10);
    return text;
}

// --- M5a, Schritt 6: Kill-Feed, Serien, Medaillen ---------------------------------------

const char* gegnerName(GegnerTyp typ, bool puppe) {
    if (puppe) return Tw("Übungspuppe");
    if (typ == GegnerTyp::Stuermer) return Tw("Stürmer");
    if (typ == GegnerTyp::Gepanzerter) return Tw("Gepanzerter");
    if (typ == GegnerTyp::Juggernaut) return Tw("Juggernaut");
    if (typ == GegnerTyp::Infiltrator) return Tw("Infiltrator");
    if (typ == GegnerTyp::Grenadier) return Tw("Grenadier");
    if (typ == GegnerTyp::Sniper) return Tw("Sniper");
    if (typ == GegnerTyp::Bomber) return Tw("Sprengläufer");
    if (typ == GegnerTyp::Schildtraeger) return T("schildtraeger.name", "Schildträger");
    if (typ == GegnerTyp::Pyromane) return T("bosse.pyromane_name", "Pyromane");
    if (typ == GegnerTyp::Phantom) return T("bosse.phantom_name", "Phantom");
    if (typ == GegnerTyp::Techniker) return T("bosse.techniker_name", "Techniker");
    if (typ == GegnerTyp::KommandantVex) return T("bosse.vex_name", "Kommandant VEX");
    return Tw("Söldner");
}

Color gegnerAkzentFarbe(GegnerTyp typ) {
    if (typ == GegnerTyp::Pyromane) return Color{255, 138, 52, 255};
    if (typ == GegnerTyp::Phantom) return Color{96, 245, 200, 255};
    if (typ == GegnerTyp::Techniker) return Color{88, 198, 255, 255};
    if (typ == GegnerTyp::KommandantVex) return Color{255, 68, 52, 255};
    if (typ == GegnerTyp::Juggernaut) return Color{255, 206, 72, 255};
    return Color{255, 125, 105, 255};
}

const char* serienTitel(int kills) {
    if (kills == 2) return Tw("DOPPEL-KILL");
    if (kills == 3) return Tw("DREIFACH-KILL");
    if (kills == 4) return Tw("VIERFACH-KILL");
    if (kills == 5) return Tw("RAMPAGE");
    return Tw("UNAUFHALTSAM");
}

Color serienFarbe(int kills) {
    if (kills <= 2) return WEISS;
    if (kills == 3) return GELB;
    if (kills == 4) return Color{255, 160, 60, 255};
    if (kills == 5) return ROT;
    return Color{205, 130, 255, 255};
}

// Farbe des Abzeichens einer Medaille (das Symbol kommt aus assets/symbole: medaille_<kennung>.svg).
Color abzeichenFarbe(Medaille m) {
    switch (m) {
    case Medaille::Kollateral: return Color{235, 140, 50, 255};
    case Medaille::Weitschuss: return Color{80, 150, 235, 255};
    case Medaille::Wandkill: return Color{128, 132, 142, 255};
    case Medaille::Kopfjaeger: return Color{214, 172, 48, 255};
    case Medaille::Lautlos: return Color{140, 90, 200, 255};
    case Medaille::Feuerwerk: return Color{220, 60, 50, 255};
    case Medaille::Volltreffer: return Color{70, 165, 85, 255};
    case Medaille::MessersSchneide: return Color{160, 34, 46, 255};
    case Medaille::InBewegung: return Color{48, 170, 182, 255};
    case Medaille::Dosenoeffner: return Color{120, 134, 150, 255};
    case Medaille::LetztePatrone: return Color{184, 115, 51, 255};
    case Medaille::EinSchussWunder: return Color{200, 100, 70, 255};
    case Medaille::Blitzschuss: return Color{86, 180, 233, 255};
    case Medaille::Schnellzieher: return Color{158, 120, 84, 255};
    case Medaille::Rauchgeist: return Color{100, 136, 170, 255};
    case Medaille::UnterlaufAss: return Color{120, 152, 82, 255};
    case Medaille::Entschaerft: return Color{78, 168, 138, 255};
    case Medaille::Kettenreaktion: return Color{230, 120, 40, 255};
    case Medaille::DurchsVisier: return Color{90, 124, 194, 255};
    case Medaille::Gegensniper: return Color{72, 144, 184, 255};
    case Medaille::TankKnacker: return Color{232, 88, 40, 255};
    case Medaille::Kurzschluss: return Color{60, 184, 176, 255};
    case Medaille::Demontiert: return Color{216, 154, 40, 255};
    case Medaille::TodVonOben: return Color{138, 100, 70, 255};
    case Medaille::Parkour: return Color{70, 152, 150, 255};
    case Medaille::Geblendet: return Color{200, 168, 56, 255};
    case Medaille::Falle: return Color{152, 104, 68, 255};
    case Medaille::Feuerteufel: return Color{216, 76, 40, 255};
    case Medaille::Unantastbar: return Color{56, 136, 216, 255};
    case Medaille::Nachtjaeger: return Color{98, 80, 184, 255};
    case Medaille::RisikoSieger: return Color{200, 70, 120, 255};
    case Medaille::Schutzengel: return Color{72, 176, 104, 255};
    case Medaille::LetzterAtemzug: return Color{184, 50, 72, 255};
    }
    return WEISS;
}

Color abzeichenRahmenFarbe(Medaille m) {
    switch (medaillenStufe(m)) {
    case MedaillenStufe::Bronze: return Color{214, 148, 84, 255};
    case MedaillenStufe::Silber: return Color{220, 230, 242, 255};
    case MedaillenStufe::Gold: return Color{255, 212, 77, 255};
    }
    return WEISS;
}

std::string medaillenSymbol(Medaille m) {
    return std::string("medaille_") + medaillenKennung(m);
}

// Symbol einer Waffe: `waffe_<kennung>.svg` (vom Waffenmodell abgezeichnet).
const char* waffenSymbol(int klasse) {
    static std::string namen[WAFFEN_ANZAHL];
    if (klasse < 0 || klasse >= WAFFEN_ANZAHL) klasse = 0;
    std::string& name = namen[static_cast<std::size_t>(klasse)];
    if (name.empty()) name = std::string("waffe_") + waffenKennung(static_cast<WaffenKlasse>(klasse));
    return name.c_str();
}

const char* gegnerSymbol(GegnerTyp typ, bool puppe) {
    if (puppe) return "puppe";
    if (typ == GegnerTyp::Stuermer) return "gegner_stuermer";
    if (typ == GegnerTyp::Gepanzerter) return "gegner_gepanzert";
    if (typ == GegnerTyp::Juggernaut) return "gegner_juggernaut";
    if (typ == GegnerTyp::Infiltrator) return "gegner_infiltrator";
    if (typ == GegnerTyp::Grenadier) return "gegner_grenadier";
    if (typ == GegnerTyp::Sniper) return "gegner_sniper";
    if (typ == GegnerTyp::Bomber) return "gegner_bomber";
    if (typ == GegnerTyp::Schildtraeger) return "gegner_schildtraeger";
    if (typ == GegnerTyp::Pyromane) return "gegner_pyromane";
    if (typ == GegnerTyp::Phantom) return "gegner_phantom";
    if (typ == GegnerTyp::Techniker) return "gegner_techniker";
    if (typ == GegnerTyp::KommandantVex) return "gegner_vex";
    return "gegner_soldat";
}

const char* quellenSymbol(const KillMeldung& k) {
    switch (k.quelle) {
    case KillQuelle::Waffe: return waffenSymbol(k.waffe);
    case KillQuelle::Messer: return "messer";
    case KillQuelle::Granate: return "granate_splitter";
    case KillQuelle::Fass: return "fass";
    case KillQuelle::Killstreak:
        // Integration 29.11.2026: `waffe` trägt die KillstreakArt (-1 = alter Server: Mörser wie bisher).
        switch (k.waffe) {
        case static_cast<int>(KillstreakArt::Napalm): return "streak_napalm";
        case static_cast<int>(KillstreakArt::SpielerSentry): return "streak_sentry";
        case static_cast<int>(KillstreakArt::JaegerDrohnen): return "streak_drohnen";
        case static_cast<int>(KillstreakArt::JuggernautAnzug): return "waffe_minigun";
        case static_cast<int>(KillstreakArt::StoerImpuls): return "streak_stoerimpuls";
        default: return "streak_moerser";
        }
    case KillQuelle::Sonstiges: break;
    }
    return "explosion";
}

Color hexFarbe(unsigned int hex, unsigned char a = 255) {
    return Color{static_cast<unsigned char>((hex >> 16) & 0xFF), static_cast<unsigned char>((hex >> 8) & 0xFF),
                 static_cast<unsigned char>(hex & 0xFF), a};
}

Color heller(Color f, float t) {
    auto zu = [t](unsigned char c) { return static_cast<unsigned char>(static_cast<float>(c) + (255.0f - static_cast<float>(c)) * t); };
    return Color{zu(f.r), zu(f.g), zu(f.b), f.a};
}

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

} // namespace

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
    const Color akzent{static_cast<unsigned char>((akzentRgbHex >> 16) & 0xFF),
                       static_cast<unsigned char>((akzentRgbHex >> 8) & 0xFF),
                       static_cast<unsigned char>(akzentRgbHex & 0xFF), 255};
    DrawRectangleRec(box, Color{10, 14, 19, 210});
    DrawRectangleLinesEx(box, 1.0f, Color{255, 255, 255, 34});
    DrawRectangleRec(Rectangle{x, y, streifenB, box.height}, akzent);
    const Color farbe = fpsGanz >= 120 || fpsGanz == 0 ? WEISS : (fpsGanz >= 60 ? GELB : ROT);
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

namespace {
float doppelAnschlag(float groesse) { return std::max(0.75f, groesse * 0.035f); }
} // namespace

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

void Anzeige::zeichneNotiz(const std::string& inhalt, const char* symbol, float alter, int breite, int hoehe, unsigned int akzentRgbHex) {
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
    // So viele Punkte hält eine Platte (werte\spieler.toml, im Hardcore-Modus halbiert).
    const float punkteProPlatte =
        (zusatz.werte ? std::max(zusatz.werte->panzer.punkteProPlatte, 1.0f) : 50.0f) *
        (hc && zusatz.werte ? std::max(zusatz.werte->hardcore.spielerPanzerFaktor, 0.05f) : 1.0f);
    const WaffenZustand& w = z.waffe;
    const AnzeigeZustand& a = z.anzeige;
    const Einstellungen* e = zusatz.einstellungen;
    const float hudSkala = e ? std::clamp(e->anzeigeGroesse, 0.75f, 1.50f) : 1.0f;
    const float m = mass_ * hudSkala;
    const float klein = klein_ * hudSkala;
    const float mittel = mittel_ * hudSkala;
    const float gross = gross_ * hudSkala;
    const float mx = 0.5f * static_cast<float>(breite), my = 0.5f * static_cast<float>(hoehe);
    const float rand = 36.0f * m;
    const float kameraGier = kamera.gier, sichtfeldGrad = kamera.sichtfeldGrad;
    const float seitenverhaeltnis = static_cast<float>(breite) / static_cast<float>(std::max(hoehe, 1));
    auto tasteKurz = [&](Aktion ak) -> std::string {
        return tasteKurzName(e ? e->tasten[static_cast<std::size_t>(ak)] : standardTaste(ak));
    };
    obenBelegtBis_ = 0.0f;
    obenLinksBelegtBis_ = rand;
    untenLinksFreiAb_ = static_cast<float>(hoehe) - rand;
    untenRechtsFreiAb_ = static_cast<float>(hoehe) - rand;
    // Akzentfarbe der Menüs (M5d): Sie ersetzt das frühere Gelb für alle Hervorhebungen.
    AKZENT = hexFarbe(akzentRgb(e ? e->akzent : 0));
    GELB = heller(AKZENT, 0.28f);
    Symbole& sym = symbole();
    // Koop-Zuschauerziel früh auflösen (wird sowohl für Scope/Visier als auch für das Koop-HUD gebraucht).
    const MitspielerZustand* zuschauerZiel = nullptr;
    if (zusatz.koopAktiv && s.ausgeblutet) {
        std::vector<const MitspielerZustand*> lebende;
        for (const MitspielerZustand& mp : z.mitspieler) {
            if (mp.aktiv && !mp.ausgeblutet && !mp.tot) lebende.push_back(&mp);
        }
        if (!lebende.empty()) {
            const int n = static_cast<int>(lebende.size());
            const int idx = ((zusatz.zuschauerIndex % n) + n) % n;
            zuschauerZiel = lebende[static_cast<std::size_t>(idx)];
        }
    }
    const bool zuschauerHud = zusatz.koopAktiv && s.ausgeblutet && zuschauerZiel != nullptr;
    const bool hatVollZuschauer = zuschauerHud && z.zuschauer.aktiv && z.zuschauer.platz == zuschauerZiel->platz;
    SpielerZustand zuschauerFallbackSp;
    WaffenZustand zuschauerFallbackWaffe;
    if (zuschauerHud && !hatVollZuschauer) {
        zuschauerFallbackSp.ort = zuschauerZiel->ort;
        zuschauerFallbackSp.augenhoehe = zuschauerZiel->amBodenLiegt ? 0.65f : 1.65f;
        zuschauerFallbackSp.gier = zuschauerZiel->gier;
        zuschauerFallbackSp.neigung = zuschauerZiel->neigung;
        zuschauerFallbackSp.duckAnteil = zuschauerZiel->duckAnteil;
        zuschauerFallbackSp.sprintAnteil = zuschauerZiel->sprintAnteil;
        zuschauerFallbackSp.zielAnteil = zuschauerZiel->zielAnteil;
        zuschauerFallbackSp.amBoden = zuschauerZiel->amBoden;
        zuschauerFallbackSp.rutscht = zuschauerZiel->rutscht;
        zuschauerFallbackSp.klettert = zuschauerZiel->klettert;
        zuschauerFallbackSp.amBodenLiegt = zuschauerZiel->amBodenLiegt;
        zuschauerFallbackSp.ausblutRest = zuschauerZiel->ausblutRest;
        zuschauerFallbackSp.aufhebeFortschritt = zuschauerZiel->aufhebeFortschritt;
        zuschauerFallbackSp.aufhebSchutzRest = zuschauerZiel->aufhebSchutzRest;
        zuschauerFallbackSp.gesundheit = zuschauerZiel->gesundheit;
        zuschauerFallbackSp.gesundheitMax = zuschauerZiel->gesundheitMax;
        zuschauerFallbackSp.panzerung = zuschauerZiel->panzerung;
        zuschauerFallbackSp.panzerungMax = zuschauerZiel->panzerungMax;
        zuschauerFallbackSp.ersatzPlatten = zuschauerZiel->ersatzPlatten;
        zuschauerFallbackSp.messerAusgeruestet = zuschauerZiel->messerAusgeruestet;
        zuschauerFallbackWaffe.klasse = zuschauerZiel->aktiveWaffeKlasse;
        zuschauerFallbackWaffe.laserAn = zuschauerZiel->laserAn;
    }
    const SpielerZustand& hs = hatVollZuschauer ? z.zuschauer.spieler : (zuschauerHud ? zuschauerFallbackSp : s);
    const WaffenZustand& hw = hatVollZuschauer ? z.zuschauer.waffe : (zuschauerHud ? zuschauerFallbackWaffe : w);
    const WaffenWerte& hwWerte = (zuschauerHud && zusatz.hatZuschauerWaffe) ? zusatz.zuschauerWaffe : waffe;
    const AnsichtZustand& ha = hatVollZuschauer ? z.zuschauer.ansicht : z.ansicht;
    const auto& hwPlaetze = hatVollZuschauer ? z.zuschauer.waffenPlaetze : z.waffenPlaetze;
    const int hwAnzahl = hatVollZuschauer ? z.zuschauer.waffenAnzahl : (zuschauerHud ? 1 : z.waffenAnzahl);
    const int hwAktiv = hatVollZuschauer ? z.zuschauer.aktiveWaffe : (zuschauerHud ? 0 : z.aktiveWaffe);
    const bool hudAktiv = !s.tot || zuschauerHud;
    // Kleine Tastenkappe (für Hinweise wie [E]); liefert ihre Breite.
    auto kappe = [&](const std::string& t, float x, float y, float g, float deck) -> float {
        const float tb = textBreite(t, g);
        const float b = std::max(tb + 0.64f * g, 1.3f * g), h = std::round(1.24f * g);
        const Rectangle r{std::round(x), std::round(y), std::round(b), h};
        zeichneRundRechteckAA(r, 0.3f, std::max(1.0f, std::round(1.3f * m)),
                              mitDeckkraft(Color{12, 16, 21, 205}, deck),
                              mitDeckkraft(Color{232, 236, 240, 150}, deck));
        DrawTextEx(waehleSchrift(g), t.c_str(), Vector2{r.x + 0.5f * (r.width - tb), r.y + 0.12f * g}, g, 0.0f, mitDeckkraft(WEISS, deck));
        return r.width;
    };
    auto kappenBreite = [&](const std::string& t, float g) { return std::round(std::max(textBreite(t, g) + 0.64f * g, 1.3f * g)); };

    // --- EMP-Störung (Techniker): deterministisches Flackern & Zittern für Visiere & Fadenkreuz ---
    const bool empAktiv = hudAktiv && !hs.tot && hs.empRest > 0.01f;
    const float empStaerke = empAktiv ? std::clamp(hs.empRest / 0.65f, 0.0f, 1.0f) : 0.0f;
    const float empTakt = std::floor(static_cast<float>(spielzeit) * 22.0f);
    const float empZitterX = empAktiv ? std::sin(empTakt * 12.7f) * 4.5f * m * empStaerke : 0.0f;
    const float empZitterY = empAktiv ? std::cos(empTakt * 9.3f) * 3.0f * m * empStaerke : 0.0f;
    const bool empAussetzer = empAktiv && (std::sin(empTakt * 7.13f) > 0.66f);

    // --- Zielfernrohr und Wärmebild: rundes Bild mit dunklem Rand und Fadenkreuz (auch im 1.-Person-Zuschauermodus) ---
    const bool zuschauerSicht =
        zuschauerHud && zusatz.zuschauerFirstPerson && zusatz.hatZuschauerWaffe && !hs.messerAusgeruestet && !hs.moerserZielt;
    const WaffenWerte& sichtWaffe = hwWerte;
    const float sichtZielAnteil = hs.zielAnteil;
    const bool sichtAktiv = zuschauerSicht || (!s.tot && !s.messerAusgeruestet && !s.moerserZielt);
    const float optikBild = sichtAktiv ? optikBildAnteil(sichtWaffe, sichtZielAnteil) : 0.0f;
    if (optikBild > 0.01f) {
        const bool waerme = sichtWaffe.optik == OptikArt::Waermebild;
        const float basisRadius = 0.44f * static_cast<float>(hoehe);
        // Weiches Hineinziehen der Blende beim Einblenden statt hartem Ploppen,
        // inkl. nahtlosem Augenabstand-Parallax direkt im SDF-Shader (ohne springenden Zusatzring).
        const float radius = basisRadius * mische(1.35f, 1.0f, sanft(optikBild));
        Vector2 parallax{0.0f, 0.0f};
        if (!zuschauerSicht || hatVollZuschauer) {
            const float maxPar = 16.0f * m * sanft(optikBild);
            parallax.x = std::clamp(-ha.schwankGier * 110.0f * m, -maxPar, maxPar);
            parallax.y = std::clamp(ha.schwankNeigung * 110.0f * m + std::sin(hw.pumpAnteil * PI) * 10.0f * m,
                                    -maxPar, maxPar);
        }
        zeichneOptikBlendeAA(Vector2{mx, my}, radius, breite, hoehe, optikBild, parallax);
        if (waerme && empAktiv) {
            // Wärmebild-Optik unter EMP: komplett ausgefallen -> dichtes deterministisches Schnee-/Rauschbild + "EMP · KEIN SIGNAL"
            zeichneKreisAA(Vector2{mx, my}, radius, Color{12, 18, 24, 244});
            const int streifen = 28;
            for (int i = 0; i < streifen; ++i) {
                const float yRel = -0.94f + 1.88f * (static_cast<float>(i) / static_cast<float>(streifen - 1));
                const float sy = my + yRel * radius;
                const float halbB = std::sqrt(std::max(0.0f, radius * radius - (sy - my) * (sy - my)));
                if (halbB < 4.0f) continue;
                const float rausch = 0.5f + 0.5f * std::sin(empTakt * 5.7f + static_cast<float>(i) * 9.13f);
                const float sh = std::max(2.0f, (2.5f + 3.5f * rausch) * m);
                const Color c = (i % 4 == 0) ? Color{85, 225, 255, 255} : Color{155, 175, 190, 255};
                DrawRectangleRec(Rectangle{mx - halbB, sy - 0.5f * sh, 2.0f * halbB, sh},
                                 mitDeckkraft(c, (0.14f + 0.32f * rausch) * optikBild));
            }
            for (int i = 0; i < 42; ++i) {
                const float a1 = std::sin(empTakt * 11.3f + static_cast<float>(i) * 4.71f);
                const float a2 = std::cos(empTakt * 7.9f + static_cast<float>(i) * 6.23f);
                const float sx = mx + a1 * 0.72f * radius;
                const float sy = my + a2 * 0.72f * radius;
                if ((sx - mx) * (sx - mx) + (sy - my) * (sy - my) > radius * radius * 0.85f) continue;
                const float sb = (12.0f + 28.0f * std::fabs(a2)) * m;
                const float sh = (3.0f + 4.0f * std::fabs(a1)) * m;
                DrawRectangleRec(Rectangle{sx - 0.5f * sb, sy - 0.5f * sh, sb, sh},
                                 mitDeckkraft(i % 3 == 0 ? Color{70, 235, 255, 255} : WEISS, 0.35f * optikBild));
            }
            const std::string keinSig = T("bosse.emp_kein_signal", "EMP · KEIN SIGNAL");
            const float sg = std::max(14.0f, 1.05f * mittel);
            text(keinSig, mx - 0.5f * textBreite(keinSig, sg), my - 0.5f * sg, sg,
                 mitDeckkraft(Color{110, 240, 255, 255}, 0.92f * optikBild));
        } else {
            const float ox = mx + (empAktiv ? empZitterX * 0.65f : 0.0f);
            const float oy = my + (empAktiv ? empZitterY * 0.65f : 0.0f);
            // Fadenkreuz: dünne Linien mit Lücke in der Mitte, dazu Striche für den Vorhalt.
            const float optikDeck = optikBild * (empAussetzer ? 0.35f : 1.0f);
            const Color linie = mitDeckkraft(waerme ? Color{235, 235, 235, 255} : Color{10, 10, 10, 255}, optikDeck);
            const float dick = std::max(2.0f, 2.0f * m), duenn = std::max(1.0f, 1.2f * m);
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
            zeichneKreisAA(Vector2{ox, oy}, std::max(2.0f, 2.2f * m),
                           mitDeckkraft(empAktiv ? Color{80, 235, 255, 255} : (waerme ? Color{255, 255, 255, 255} : ROT), optikDeck));
            if (empAktiv) {
                // Elektronische Störstreifen im Visierglas während EMP
                for (int i = 0; i < 6; ++i) {
                    const float ny = std::sin(empTakt * 3.1f + static_cast<float>(i) * 2.17f) * 0.82f;
                    const float sy = my + ny * radius;
                    const float halbB = std::sqrt(std::max(0.0f, radius * radius - (sy - my) * (sy - my)));
                    const float sh = std::max(2.0f, (2.0f + static_cast<float>(i % 3) * 1.5f) * m);
                    DrawRectangleRec(Rectangle{mx - halbB, sy, 2.0f * halbB, sh},
                                     mitDeckkraft(Color{95, 225, 255, 255}, (0.14f + 0.14f * empStaerke) * optikBild));
                }
            }
            const std::string zoom = TextFormat("%.1fx", sichtWaffe.zoom > 0.0f ? sichtWaffe.zoom : 1.0f);
            text(zoom, mx + 0.55f * basisRadius, my + 0.62f * basisRadius, klein,
                 mitDeckkraft(waerme ? WEISS : Color{200, 200, 200, 255}, 0.8f * optikDeck));
        }
    }

    // --- Sniper-Einschub: Atem. Im Visier einer wackelnden Waffe zeigt ein schmaler Balken unter der Mitte, wie
    // viel Luft zum Anhalten (Sprint-Taste) da ist: blau beim Anhalten, rot, wenn sie ausgegangen ist.
    if (sichtAktiv && (!zuschauerHud || hatVollZuschauer) && sichtWaffe.wackeln > 0.0f && sichtZielAnteil > 0.5f) {
        const float sichtbar = sanft((sichtZielAnteil - 0.5f) / 0.3f);
        const float b = 120.0f * m, h = std::max(3.0f, 5.0f * m);
        // Rechts unter der Mitte, neben dem senkrechten Strich (frei von Hilfetext und Munitionsanzeige).
        const float r = 0.44f * static_cast<float>(hoehe);
        const float x = mx + 0.10f * r, y = my + 0.22f * r;
        const Color farbe = hs.atemHaelt       ? Color{120, 190, 255, 255}
                            : hs.atemNot > 0.0f ? Color{230, 70, 60, 255}
                                                : Color{225, 225, 225, 255};
        DrawRectangleRec(Rectangle{x - 1.0f, y - 1.0f, b + 2.0f, h + 2.0f}, mitDeckkraft(Color{0, 0, 0, 255}, 0.55f * sichtbar));
        DrawRectangleRec(Rectangle{x, y, b * std::clamp(hs.atem, 0.0f, 1.0f), h}, mitDeckkraft(farbe, 0.85f * sichtbar));
        if (!zuschauerHud && !hs.atemHaelt && hs.atemNot <= 0.0f) {
            const int sprintCode = e ? e->tasten[static_cast<std::size_t>(Aktion::Sprinten)] : standardTaste(Aktion::Sprinten);
            const std::string atemText = Tf("hud.atem_anhalten", "{0}: Atem anhalten", {tasteAnzeigeName(sprintCode)});
            text(atemText, x, y + h + 4.0f * m, klein, mitDeckkraft(Color{210, 210, 210, 255}, 0.6f * sichtbar));
        }
    }

    // --- Rotpunkt und Holo: Leuchtpunkt in der Bildmitte, sobald man durch das Visier schaut (bei EMP erloschen!) ---
    if (sichtAktiv && !empAktiv && (sichtWaffe.optik == OptikArt::Rotpunkt || sichtWaffe.optik == OptikArt::Holo)) {
        const float sichtbarPunkt =
            sanft((sichtZielAnteil - 0.55f) / 0.35f) * ((!zuschauerSicht || hatVollZuschauer) && hw.laedtNach ? 0.0f : 1.0f);
        if (sichtbarPunkt > 0.01f) {
            const float empPunktDeck = empAktiv ? (empAussetzer ? 0.14f : (0.65f + 0.35f * (1.0f - empStaerke))) : 1.0f;
            const float rx = mx + empZitterX;
            const float ry = my + empZitterY;
            const Color hell = mitDeckkraft(Color{255, 40, 30, 255}, sichtbarPunkt * empPunktDeck);
            if (sichtWaffe.optik == OptikArt::Holo) {
                // Ammar, 24.11.2026, mit einem Bild als Vorlage: „Mach das Bild auch so bitte und verkleinere es
                // deutlich vom jetzigen Stand“. Der Kreis ist unten links und rechts offen, dazwischen sitzt ein
                // kurzer Bogen mit dem unteren Strich; in der Mitte der Zielpunkt und ein zweiter Punkt darunter.
                // Halbmesser HOLO_RADIUS statt 20: Der Kreis mit seinen Strichen passt so in das neue flache Fenster.
                // (raylib misst Winkel ab „rechts“ im Uhrzeigersinn: 90 Grad ist unten.)
                constexpr float HOLO_RADIUS = 10.0f;
                const float r = HOLO_RADIUS * m;
                const float dicke = std::max(1.5f, 0.11f * r);
                const Vector2 mitte{rx, ry};
                if (empAktiv && !empAussetzer) {
                    const Color geist = mitDeckkraft(Color{70, 225, 255, 255}, sichtbarPunkt * 0.45f * empStaerke);
                    zeichneRingAA(Vector2{rx - empZitterX * 1.5f, ry}, r - 0.5f * dicke, r + 0.5f * dicke, 125.0f, 415.0f, geist);
                }
                zeichneRingAA(mitte, r - 0.5f * dicke, r + 0.5f * dicke, 125.0f, 415.0f, hell);
                zeichneRingAA(mitte, r - 0.5f * dicke, r + 0.5f * dicke, 77.0f, 103.0f, hell);
                for (int i = 0; i < 4; ++i) { // vier kurze Striche am Kreis
                    const float wx = i == 0 ? 1.0f : (i == 1 ? -1.0f : 0.0f), wy = i == 2 ? 1.0f : (i == 3 ? -1.0f : 0.0f);
                    zeichneLinieAA(Vector2{rx + wx * r, ry + wy * r}, Vector2{rx + wx * 1.24f * r, ry + wy * 1.24f * r}, dicke, hell);
                }
                const float punkt = std::max(1.2f, 0.07f * r);
                zeichneKreisAA(mitte, punkt, hell);
                // Bei kleinen Auflösungen (1920 x 1080) flössen die zwei Punkte sonst ineinander.
                zeichneKreisAA(Vector2{rx, ry + std::max(0.31f * r, 2.0f * punkt + 1.6f)}, punkt, hell);
            } else {
                // Ammar, 22.11.2026: Der Punkt war viel zu dick (Halbmesser 3,4 plus Schein 7) und verdeckte auf
                // Entfernung das Ziel. Jetzt ein kleiner, scharfer Punkt ohne Schein (der Schein ließ ihn blass wirken).
                // So klein wird ein Kreis nur lückenhaft gezeichnet (er sah durchsichtig aus); deshalb ein voll
                // deckendes Quadrat, genau auf die Bildpunkte gelegt (Ammar: „ein kleines bisschen dicker“; bei
                // 2560 x 1440 jetzt 4 x 4 statt 3 x 3 Punkte).
                const float d = std::max(3.0f, std::round(3.0f * m));
                if (empAktiv && !empAussetzer) {
                    DrawRectangleRec(Rectangle{std::floor(rx - empZitterX * 1.6f - 0.5f * d), std::floor(ry - 0.5f * d), d, d},
                                     mitDeckkraft(Color{70, 225, 255, 255}, sichtbarPunkt * 0.55f * empStaerke));
                }
                DrawRectangleRec(Rectangle{std::floor(rx - 0.5f * d), std::floor(ry - 0.5f * d), d, d}, hell);
            }
        }
    }

    // --- Schadenszahlen (im Schießstand immer, im Wellen-Modus wenn in den Einstellungen an) ---
    if (schiessstand || (e && e->schadenszahlen)) {
        for (const SchadenZahl& zahl : a.zahlen) {
            float bx = 0.0f, by = 0.0f;
            if (!projiziere(kamera, seitenverhaeltnis, zahl.ort + Vec3{0.0f, 0.15f + 0.5f * zahl.alter, 0.0f}, &bx, &by)) continue;
            const float deckkraft = 1.0f - sanft((zahl.alter - 0.7f) / 0.4f);
            const float groesse = (zahl.kill ? 1.25f : 1.0f) * mittel * (1.0f + 0.35f * (1.0f - sanft(zahl.alter / 0.12f)));
            const std::string inhalt = schadenText(zahl.schaden);
            const Color farbe = zahl.brand ? BRANDFARBE : (zahl.kill ? ROT : (zahl.kopf ? GELB : WEISS));
            // Zahlen an verschiedenen Zielen leicht versetzen, damit sie sich in der Ferne nicht überdecken.
            const float stufe = static_cast<float>((zahl.ziel < 0 ? 0 : zahl.ziel) % 4);
            text(inhalt, bx * static_cast<float>(breite) - 0.5f * textBreite(inhalt, groesse),
                 by * static_cast<float>(hoehe) - groesse * (1.0f + 0.9f * stufe), groesse, mitDeckkraft(farbe, deckkraft));
        }
    }

    // --- Rotes Aufblitzen und roter Rand bei Schaden und wenig Gesundheit ---
    const float verlust = 1.0f - hs.gesundheit / std::max(hs.gesundheitMax, 1.0f);
    const float rotRand = std::clamp((verlust - 0.25f) * 0.9f, 0.0f, 0.6f) + (zuschauerHud ? 0.0f : 0.30f * a.schadenBlitz);
    if (rotRand > 0.01f && hudAktiv && !hs.tot) {
        const Color aussen = mitDeckkraft(Color{190, 0, 0, 255}, rotRand);
        const Color innen = Color{190, 0, 0, 0};
        const int dicke = static_cast<int>(0.20f * static_cast<float>(hoehe));
        DrawRectangleGradientV(0, 0, breite, dicke, aussen, innen);
        DrawRectangleGradientV(0, hoehe - dicke, breite, dicke, innen, aussen);
        DrawRectangleGradientH(0, 0, dicke, hoehe, aussen, innen);
        DrawRectangleGradientH(breite - dicke, 0, dicke, hoehe, innen, aussen);
    }

    // --- Schadensrichtung: roter Bogen in Richtung des Schützen (fällt unter EMP aus) -------------
    if (!empAktiv) {
        for (const SchadenRichtung& schaden : a.schaden) {
            const float d = winkelUnterschied(kameraGier, schaden.gier); // plus = der Schütze steht links
            // Bildschirm: oben = vor mir, links = links von mir. raylib misst Winkel ab "rechts" im Uhrzeigersinn.
            const float bildWinkel = std::atan2(-std::cos(d), -std::sin(d)) * 180.0f / PI;
            const float deckkraft = 0.85f * (1.0f - sanft(schaden.alter / 1.2f));
            const float radius = 0.17f * static_cast<float>(hoehe);
            zeichneRingAA(Vector2{mx, my}, radius, radius + 14.0f * m, bildWinkel - 16.0f, bildWinkel + 16.0f,
                          mitDeckkraft(ROT, deckkraft));
        }

        // --- Entdeckt (M3): gelbe Marke in Richtung des Gegners, der dich gerade bemerkt hat ---
        for (const SchadenRichtung& marke : a.entdeckt) {
            const float d = winkelUnterschied(kameraGier, marke.gier);
            const float bildWinkel = std::atan2(-std::cos(d), -std::sin(d)) * 180.0f / PI;
            const float deckkraft = 0.9f * (1.0f - sanft((marke.alter - 0.8f) / 0.7f));
            const float radius = 0.21f * static_cast<float>(hoehe);
            zeichneRingAA(Vector2{mx, my}, radius, radius + 9.0f * m, bildWinkel - 9.0f, bildWinkel + 9.0f,
                          mitDeckkraft(GELB, deckkraft));
        }
    }

    // --- Granatwarnung (M3): eine Gegnergranate liegt in der Nähe ----------------------
    {
        bool warnung = false;
        for (const Granate& g : z.granaten) {
            // Nur Handgranaten der Gegner bekommen die HUD-Warnung – Werfer-Granaten des Grenadiers und Shurikens
            // des Phantoms erkennt man an Klang, Spur und Projektil.
            if (!g.vomGegner || g.art == GRANATE_WERFER || g.art == GRANATE_SHURIKEN || !hudAktiv || hs.tot) continue;
            const Vec3 d3 = g.ort - hs.ort;
            const float entfernung = laenge(d3);
            if (entfernung > 10.0f) continue;
            warnung = true;
            const float d = winkelUnterschied(kameraGier, std::atan2(d3.x, d3.z));
            const float bild = std::atan2(-std::cos(d), -std::sin(d));
            const float r = 0.26f * static_cast<float>(hoehe);
            const Vector2 p{mx + std::cos(bild) * r, my + std::sin(bild) * r};
            const float blinken = 0.65f + 0.35f * std::sin(static_cast<float>(spielzeit) * 18.0f);
            zeichneKreisAA(p, 17.0f * m, mitDeckkraft(Color{40, 20, 10, 200}, blinken));
            zeichneRingAA(p, 15.0f * m, 18.0f * m, 0.0f, 360.0f, mitDeckkraft(ROT, blinken));
            text("!", p.x - 0.5f * textBreite("!", mittel), p.y - 0.55f * mittel, mittel, mitDeckkraft(GELB, blinken));
        }
        if (warnung) {
            const std::string t = Tw("Granate!");
            text(t, mx - 0.5f * textBreite(t, mittel), my - 120.0f * m, mittel, ROT);
        }
    }

    // --- Letzte 3 Gegner: kleine, klare Pfeilindikation (im Bild über dem Gegner, außerhalb am Ring; im Hardcore & während Kommandant VEX ausgeblendet) ---
    const bool vexAnkuendigungAktiv =
        zusatz.vexAnkuendigungSeit >= 0.0f && zusatz.vexAnkuendigungSeit < 5.0f &&
        !(zusatz.vexBesiegtSeit >= 0.0f && zusatz.vexBesiegtSeit < zusatz.vexAnkuendigungSeit);
    if (!hc && hudAktiv && !hs.tot && !zusatz.scoreboardOffen && !z.vex.aktiv && !z.vex.landungAktiv &&
        !vexAnkuendigungAktiv && z.wellen.phase == WellenPhase::Kampf && z.wellen.uebrig > 0 && z.wellen.uebrig <= 3) {
        int lebende = 0;
        bool vexLebt = false;
        for (const SoldatZustand& g : z.soldaten) {
            if (!g.lebt || g.puppe) continue;
            if (g.typ == GegnerTyp::KommandantVex) {
                vexLebt = true;
                break;
            }
            ++lebende;
        }
        if (!vexLebt && lebende > 0 && lebende <= 3) {
            const Mat4 camMat = kameraLage(kamera);
            const Vec3 camRechts{camMat.m[0], camMat.m[1], camMat.m[2]};
            const Vec3 camOben{camMat.m[4], camMat.m[5], camMat.m[6]};
            const Vec3 camVorn{camMat.m[8], camMat.m[9], camMat.m[10]};
            const float halb = std::tan(gradZuBogen(kamera.sichtfeldGrad) * 0.5f);
            const float aspekt = std::max(seitenverhaeltnis, 0.1f);
            const float randMarginX = 64.0f * m;
            const float randMarginY = 64.0f * m;
            const float rxRing = std::min(0.37f * static_cast<float>(breite), 0.43f * static_cast<float>(breite) - 70.0f * m);
            const float ryRing = 0.35f * static_cast<float>(hoehe);
            const Color pfeilFarbe{255, 114, 62, 238};
            const Color pfeilRand{12, 16, 22, 200};
            const Color distFarbe{255, 228, 205, 230};
            const float distG = std::max(13.0f, std::round(0.74f * klein));

            for (const SoldatZustand& g : z.soldaten) {
                if (!g.lebt || g.puppe) continue;
                const float kopfY = g.typ == GegnerTyp::KommandantVex
                                        ? (2.22f * std::max(1.0f, g.figur.fuelle))
                                        : (g.typ == GegnerTyp::Juggernaut ? 2.26f
                                        : (g.typ == GegnerTyp::Pyromane ? 2.18f : 2.08f));
                const Vec3 zielOrt = g.figur.pos + Vec3{0.0f, kopfY, 0.0f};
                const float entf = laenge(g.figur.pos - hs.ort);
                const std::string entfText = std::to_string(static_cast<int>(std::lround(entf))) + "m";
                const Vec3 d = zielOrt - kamera.auge;
                const float rx = skalar(d, camRechts);
                const float ry = skalar(d, camOben);
                const float rz = skalar(d, camVorn);

                bool imBild = false;
                float sx = 0.0f, sy = 0.0f;
                if (rz > 0.1f) {
                    const float nx = rx / (rz * halb * aspekt);
                    const float ny = ry / (rz * halb);
                    sx = (0.5f + 0.5f * nx) * static_cast<float>(breite);
                    sy = (0.5f - 0.5f * ny) * static_cast<float>(hoehe);
                    if (sx >= randMarginX && sx <= static_cast<float>(breite) - randMarginX &&
                        sy >= randMarginY && sy <= static_cast<float>(hoehe) - randMarginY) {
                        imBild = true;
                    }
                }

                if (imBild) {
                    // Im Sichtfeld: kleiner Pfeil nach unten über dem Gegner (auch durch Wände sichtbar) + Entfernung.
                    const float mitteAbst = std::hypot(sx - mx, sy - my);
                    const float deck = std::clamp((mitteAbst - 18.0f * m) / (48.0f * m), 0.30f, 1.0f);
                    const float halbB = 6.5f * m;
                    const float hPfeil = 9.0f * m;
                    const float tipY = sy - 6.0f * m;
                    zeichneDreieckAA(Vector2{sx, tipY + 2.0f * m},
                                     Vector2{sx - halbB - 2.0f * m, tipY - hPfeil - 1.5f * m},
                                     Vector2{sx + halbB + 2.0f * m, tipY - hPfeil - 1.5f * m},
                                     mitDeckkraft(pfeilRand, deck));
                    zeichneDreieckAA(Vector2{sx, tipY},
                                     Vector2{sx - halbB, tipY - hPfeil},
                                     Vector2{sx + halbB, tipY - hPfeil},
                                     mitDeckkraft(pfeilFarbe, deck));
                    const float tb = textBreite(entfText, distG);
                    text(entfText, sx - 0.5f * tb, tipY - hPfeil - distG - 3.0f * m, distG, mitDeckkraft(distFarbe, deck));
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
                    const Vector2 pos{mx + dirX * rxRing, my + dirY * ryRing};
                    const Vector2 fwd{dirX, dirY};
                    const Vector2 perp{-dirY, dirX};
                    const float lVorn = 11.5f * m;
                    const float lHinten = 6.5f * m;
                    const float halbB = 7.5f * m;
                    const Vector2 tipS{pos.x + fwd.x * (lVorn + 2.2f * m), pos.y + fwd.y * (lVorn + 2.2f * m)};
                    const Vector2 lS{pos.x - fwd.x * (lHinten + 1.6f * m) + perp.x * (halbB + 2.2f * m),
                                     pos.y - fwd.y * (lHinten + 1.6f * m) + perp.y * (halbB + 2.2f * m)};
                    const Vector2 rS{pos.x - fwd.x * (lHinten + 1.6f * m) - perp.x * (halbB + 2.2f * m),
                                     pos.y - fwd.y * (lHinten + 1.6f * m) - perp.y * (halbB + 2.2f * m)};
                    zeichneDreieckAA(tipS, lS, rS, pfeilRand);
                    const Vector2 tip{pos.x + fwd.x * lVorn, pos.y + fwd.y * lVorn};
                    const Vector2 lP{pos.x - fwd.x * lHinten + perp.x * halbB, pos.y - fwd.y * lHinten + perp.y * halbB};
                    const Vector2 rP{pos.x - fwd.x * lHinten - perp.x * halbB, pos.y - fwd.y * lHinten - perp.y * halbB};
                    zeichneDreieckAA(tip, lP, rP, pfeilFarbe);
                    const float tb = textBreite(entfText, distG);
                    const Vector2 txtPos{pos.x - fwd.x * (21.0f * m), pos.y - fwd.y * (21.0f * m)};
                    text(entfText, txtPos.x - 0.5f * tb, txtPos.y - 0.5f * distG, distG, distFarbe);
                }
            }
        }
    }

    if (!s.tot || zuschauerSicht) {
        // --- Fadenkreuz: Form, Farbe, Größe, Lücke, Mittelpunkt, statisch oder dynamisch (M5d, Schritt 15.5; im Hardcore aus) ---
        const float fkZiel = hs.zielAnteil;
        const float fkSprint = hs.sprintAnteil;
        const float fkStreuung = (zuschauerSicht && !hatVollZuschauer) ? 1.6f : (hs.messerAusgeruestet ? 1.1f : hw.streuungGrad);
        const float sichtbar = (1.0f - sanft(fkZiel * 1.7f)) * (1.0f - 0.75f * sanft(fkSprint)) *
                               ((!zuschauerSicht || hatVollZuschauer) && hw.laedtNach ? 0.45f : 1.0f) *
                               ((!zuschauerSicht || hatVollZuschauer) && (hs.klettert || hs.moerserZielt) ? 0.0f : 1.0f) *
                               (1.0f - optikBild);
        if (!hc && sichtbar > 0.02f) {
            const int fkForm = e ? e->fadenkreuzForm : FADENKREUZ_KREUZ;
            const int fkFarbe = e ? e->fadenkreuzFarbe : 0;
            const float fkGroesse = e ? e->fadenkreuzGroesse : 1.0f;
            const float fkLuecke = e ? e->fadenkreuzLuecke : 1.0f;
            const bool fkPunkt = e ? e->fadenkreuzPunkt : true;
            const bool fkDynamisch = e ? e->fadenkreuzDynamisch : true;
            const bool fkUmriss = e ? e->fadenkreuzUmriss : true;
            const float fkUmrissDicke = fkUmriss ? (e ? std::clamp(e->fadenkreuzUmrissDicke, 0.5f, 3.0f) : 1.0f) : 0.0f;
            const unsigned int hex = fadenkreuzFarbeRgb(fkFarbe);
            const Color grundFarbe{static_cast<unsigned char>((hex >> 16) & 0xFF),
                                   static_cast<unsigned char>((hex >> 8) & 0xFF),
                                   static_cast<unsigned char>(hex & 0xFF), 255};
            const float halbesSichtfeld = std::tan(gradZuBogen(std::max(sichtfeldGrad, 1.0f)) * 0.5f);
            const float basisLuecke =
                fkDynamisch ? std::max(5.0f * m, std::tan(gradZuBogen(fkStreuung)) / halbesSichtfeld * my) : 6.0f * m;
            const float luecke = basisLuecke * fkLuecke;
            const float laenge = 11.0f * m * fkGroesse;
            const float dicke = std::max(2.0f, std::round(2.2f * m * (0.65f + 0.35f * fkGroesse)));
            const float fkSichtbar = sichtbar * (empAussetzer ? 0.28f : (empAktiv ? 0.85f : 1.0f));
            const Color fkTint = empAktiv ? Color{static_cast<unsigned char>(mische(static_cast<float>(grundFarbe.r), 85.0f, 0.45f * empStaerke)),
                                                  static_cast<unsigned char>(mische(static_cast<float>(grundFarbe.g), 232.0f, 0.45f * empStaerke)),
                                                  static_cast<unsigned char>(mische(static_cast<float>(grundFarbe.b), 255.0f, 0.45f * empStaerke)),
                                                  255}
                                          : grundFarbe;
            const Color farbe = mitDeckkraft(fkTint, 0.9f * fkSichtbar);
            const Color dunkel = mitDeckkraft(SCHATTEN, 0.7f * fkSichtbar);
            const float fkx = mx + empZitterX;
            const float fky = my + empZitterY;
            auto balken = [&](float x, float y, float b, float h) {
                if (fkUmrissDicke > 0.0f) {
                    DrawRectangleRec(Rectangle{x - fkUmrissDicke, y - fkUmrissDicke, b + 2.0f * fkUmrissDicke,
                                               h + 2.0f * fkUmrissDicke},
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
                const float punkt = std::max(3.0f, std::round(3.2f * m * fkGroesse));
                balken(fkx - 0.5f * punkt, fky - 0.5f * punkt, punkt, punkt);
            } else if (fkForm == FADENKREUZ_KREIS) {
                const float r = std::max(4.0f * m, luecke + 0.35f * laenge);
                if (fkUmrissDicke > 0.0f) {
                    zeichneRingAA(Vector2{fkx, fky}, std::max(0.5f, r - 0.5f * dicke - fkUmrissDicke),
                                  r + 0.5f * dicke + fkUmrissDicke, 0.0f, 360.0f, dunkel);
                }
                zeichneRingAA(Vector2{fkx, fky}, std::max(0.5f, r - 0.5f * dicke), r + 0.5f * dicke, 0.0f, 360.0f, farbe);
                if (fkPunkt) balken(fkx - 0.5f * dicke, fky - 0.5f * dicke, dicke, dicke);
            }
        }

        // --- Hauchdünner Fortschrittsring am Fadenkreuz (Nachladen, Platte, Aufheben; im Hardcore nur Aufheben) ---
        if ((!s.tot || (zuschauerSicht && hatVollZuschauer)) && !hs.tot && (!e || e->fortschrittsring) && optikBild < 0.5f) {
            float anteilRing = 0.0f;
            Color ringFarbe = WEISS;
            if (hs.hebeAufAnteil > 0.01f) {
                anteilRing = std::clamp(hs.hebeAufAnteil, 0.0f, 1.0f);
                ringFarbe = Color{90, 220, 255, 240};
            } else if (!hc && hs.plattenAnteil > 0.01f) {
                anteilRing = std::clamp(hs.plattenAnteil, 0.0f, 1.0f);
                ringFarbe = mitDeckkraft(PANZERFARBE, 0.94f);
            } else if (!hc && hw.laedtNach && hw.nachladeAnteil > 0.01f && !hs.ksJuggernaut.anzugAktiv) {
                anteilRing = std::clamp(hw.nachladeAnteil, 0.0f, 1.0f);
                ringFarbe = mitDeckkraft(WEISS, 0.94f);
            }
            if (anteilRing > 0.01f) {
                const float rInnen = 21.0f * m;
                const float rAussen = 23.6f * m;
                zeichneRingAA(Vector2{mx, my}, rInnen - 1.2f * m, rAussen + 1.2f * m, 0.0f, 360.0f,
                              Color{0, 0, 0, 135}, 0.9f * m);
                zeichneRingAA(Vector2{mx, my}, rInnen, rAussen, -90.0f, -90.0f + 360.0f * anteilRing, ringFarbe);
            }
        }

        // --- Hitmarker: kompakt, fein und sauber (weiß Treffer, gelb Kopf, blau Panzerung, rot Kill) ---
        if (!s.tot && (!e || e->hitmarkerAn) && a.trefferMarke > 0.0f) {
            const float t = a.trefferMarke;
            const float deckkraft = std::min(1.0f, t * 2.0f);
            const float innen = (a.trefferMarkeKill ? 5.0f + 2.0f * t : 4.5f + 1.5f * t) * m;
            const float laenge = (a.trefferMarkeKill ? 8.5f : (a.trefferMarkeKopf ? 7.0f : 6.0f)) * m;
            const float dicke = (a.trefferMarkeKill ? 1.9f : 1.6f) * m;
            // M5a: blau bei Treffern auf Panzerung oder Helm (die Kugel richtet dort weniger aus).
            const Color grund = a.trefferMarkeKill ? ROT : (a.trefferMarkePanzer ? PANZERFARBE : (a.trefferMarkeKopf ? GELB : WEISS));
            const Color farbe = mitDeckkraft(grund, deckkraft);
            const Color dunkel = mitDeckkraft(Color{0, 0, 0, 115}, deckkraft);
            const float schattenDicke = dicke + 1.2f * m;
            for (int i = 0; i < 4; ++i) {
                const float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f;
                const Vector2 von{mx + sx * innen, my + sy * innen};
                const Vector2 bis{mx + sx * (innen + laenge), my + sy * (innen + laenge)};
                zeichneLinieAA(von, bis, dicke, farbe, schattenDicke, dunkel);
                // Kopfschuss (und Kopfschuss-Kill): feiner zweiter Außenstrich statt riesiger Balken.
                if (a.trefferMarkeKopf) {
                    const float luecke = innen + laenge + 2.4f * m;
                    const float kurz = 3.0f * m;
                    const Vector2 v2{mx + sx * luecke, my + sy * luecke};
                    const Vector2 b2{mx + sx * (luecke + kurz), my + sy * (luecke + kurz)};
                    zeichneLinieAA(v2, b2, dicke, farbe, schattenDicke, dunkel);
                }
            }
        }

        // --- XP-Liste unter dem Fadenkreuz (M5a, Schritt 6): oben die Summe der laufenden Kette, die zusammenzählt,
        // solange alle zwei Sekunden etwas dazukommt; darunter die einzelnen Posten (die neuesten drei).
        if (!s.tot && zusatz.xpSumme > 0 && zusatz.xpSeit >= 0.0f && zusatz.xpSeit < XP_KETTE + 0.5f) {
            const float sichtbarXp = 1.0f - sanft((zusatz.xpSeit - XP_KETTE) / 0.5f);
            const float pop = 1.0f + 0.30f * (1.0f - sanft(zusatz.xpSeit / 0.12f));
            const std::string summe = "+" + std::to_string(zusatz.xpSumme);
            const float g = mittel * pop;
            float y = my + 38.0f * m;
            // Steht rechts unter der Mitte der Atem-Balken (Scharfschützengewehr im Visier), rückt die Liste nach links.
            const bool atemBalken = waffe.wackeln > 0.0f && s.zielAnteil > 0.5f;
            auto xLinks = [&](float b) { return atemBalken ? mx - 14.0f * m - b : mx - 0.5f * b; };
            text(summe, xLinks(textBreite(summe, g)), y - 0.5f * (g - mittel), g, mitDeckkraft(Color{255, 236, 170, 255}, sichtbarXp));
            y += mittel + 4.0f * m;
            const std::size_t von = a.xp.size() > 3 ? a.xp.size() - 3 : 0;
            for (std::size_t i = von; i < a.xp.size(); ++i) {
                const XpMeldung& xp = a.xp[i];
                const float deck = sanft(xp.alter / 0.08f) * (1.0f - sanft((xp.alter - 1.3f) / 0.5f));
                const char* was = "Kill";
                Color farbe = WEISS;
                switch (xp.art) {
                case XpArt::Kopfschuss: was = Tw("Kopfschuss"); farbe = GELB; break;
                case XpArt::Messer: was = Tw("Messer"); break;
                case XpArt::Zwischenziel: was = Tw("Zwischenziel"); farbe = Color{150, 255, 150, 255}; break;
                case XpArt::Serie: was = Tw("Serie"); farbe = Color{255, 170, 80, 255}; break;
                case XpArt::Medaille: was = Tw("Medaille"); farbe = Color{150, 205, 255, 255}; break;
                case XpArt::Vorlage: was = T("koop_hud.xp_vorlage", "Vorlage"); farbe = Color{120, 225, 255, 255}; break;
                case XpArt::Retter: was = T("koop_hud.xp_retter", "Retter"); farbe = Color{140, 255, 180, 255}; break;
                case XpArt::Sanitaeter: was = T("koop_hud.xp_sanitaeter", "Sanitäter"); farbe = Color{110, 240, 220, 255}; break;
                case XpArt::WellenRisiko: was = T("koop_hud.xp_wellen_risiko", "Risiko-Bonus"); farbe = GELB; break;
                case XpArt::Auftrag: was = T("koop_hud.xp_auftrag", "Auftrag"); farbe = Color{150, 255, 160, 255}; break;
                case XpArt::Killstreak: was = T("koop_hud.xp_killstreak", "Killstreak"); farbe = Color{255, 185, 95, 255}; break;
                case XpArt::Beute: was = T("koop_hud.xp_beute", "Beute"); farbe = Color{220, 170, 255, 255}; break;
                case XpArt::HardcoreBonus: was = T("koop_hud.xp_hardcore", "Hardcore"); farbe = Color{255, 115, 95, 255}; break;
                case XpArt::BossKill: was = T("bosse.xp_boss_kill", "Boss-Abschuss"); farbe = Color{255, 110, 75, 255}; break;
                case XpArt::Kill: break;
                }
                const std::string zeile = "+" + std::to_string(xp.punkte) + "  " + was;
                text(zeile, xLinks(textBreite(zeile, klein)), y, klein, mitDeckkraft(farbe, 0.9f * deck));
                y += klein + 2.0f * m;
            }
        }

        // --- Medaillen (M5a, Schritt 6; Symbole seit M5d; Stapeln ab 2x am 30.11.2026): Abzeichen mit Symbol
        // und Namen rechts neben dem Fadenkreuz, die neueste oben ---
        if (!s.tot) {
            struct MedaillenStapel {
                Medaille medaille = Medaille::Kollateral;
                int anzahl = 0;
                int xpSumme = 0;
                float alter = 4.0f;
            };
            std::vector<MedaillenStapel> stapel;
            for (const Auszeichnung& md : a.auszeichnungen) {
                if (md.serie || md.alter >= 4.0f) continue;
                auto it = std::find_if(stapel.begin(), stapel.end(),
                                       [&](const MedaillenStapel& st) { return st.medaille == md.medaille; });
                if (it == stapel.end()) {
                    stapel.push_back({md.medaille, 1, md.xp, md.alter});
                } else {
                    MedaillenStapel aktualisiert = *it;
                    aktualisiert.anzahl += 1;
                    aktualisiert.xpSumme += md.xp;
                    aktualisiert.alter = std::min(aktualisiert.alter, md.alter);
                    stapel.erase(it);
                    stapel.push_back(aktualisiert); // zuletzt errungene Art nach oben
                }
            }
            const std::size_t zeigen = std::min<std::size_t>(stapel.size(), 3);
            for (std::size_t i = 0; i < zeigen; ++i) {
                const MedaillenStapel& st = stapel[stapel.size() - 1 - i];
                const float deck = sanft(st.alter / 0.06f) * (1.0f - sanft((st.alter - 3.3f) / 0.7f));
                const float pop = 1.0f + 0.6f * (1.0f - sanft(st.alter / 0.14f));
                const float r = 23.0f * m * pop;
                const Vector2 mitte{mx + 108.0f * m, my - 62.0f * m + static_cast<float>(i) * 66.0f * m};
                const Color rahmenFarbe = abzeichenRahmenFarbe(st.medaille);
                const float rahmenDicke =
                    medaillenStufe(st.medaille) == MedaillenStufe::Gold ? std::max(2.0f, 2.7f * m) : std::max(1.5f, 2.1f * m);
                zeichneMedailleAA(mitte, r, rahmenDicke, 4.0f * m,
                                  mitDeckkraft(abzeichenFarbe(st.medaille), 0.97f * deck),
                                  mitDeckkraft(rahmenFarbe, deck), deck);
                sym.zeichneMitte(medaillenSymbol(st.medaille), mitte.x, mitte.y, 1.12f * r, mitDeckkraft(WEISS, deck));
                if (st.anzahl >= 2) {
                    const std::string zaehler = std::to_string(st.anzahl) + "x";
                    const float zg = 0.82f * klein;
                    const float zb = textBreite(zaehler, zg) + 9.0f * m;
                    const float zh = zg + 4.0f * m;
                    const Rectangle badge{mitte.x + 0.55f * r - 2.0f * m, mitte.y + 0.38f * r, zb, zh};
                    DrawRectangleRounded(badge, 0.45f, 6, mitDeckkraft(Color{18, 22, 28, 255}, 0.92f * deck));
                    DrawRectangleRoundedLinesEx(badge, 0.45f, 6, std::max(1.0f, 1.4f * m), mitDeckkraft(rahmenFarbe, 0.95f * deck));
                    textKontur(zaehler, badge.x + 4.5f * m, badge.y + 2.0f * m, zg, mitDeckkraft(rahmenFarbe, deck));
                }
                textKontur(Tw(medaillenName(st.medaille)), mitte.x + 34.0f * m, mitte.y - 0.5f * klein - 9.0f * m, klein,
                           mitDeckkraft(WEISS, deck));
                if (st.xpSumme > 0) {
                    textKontur("+" + std::to_string(st.xpSumme) + " XP", mitte.x + 34.0f * m, mitte.y + 3.0f * m, 0.85f * klein,
                               mitDeckkraft(Color{150, 205, 255, 255}, 0.95f * deck));
                }
            }
        }
    }

    // --- Serien (M5a, Schritt 6): große Einblendung oben in der Mitte, die neueste Serie ---
    {
        const Auszeichnung* serie = nullptr;
        for (const Auszeichnung& md : a.auszeichnungen) {
            if (md.serie && md.alter < 2.6f) serie = &md;
        }
        if (serie && !s.tot) {
            const float deck = sanft(serie->alter / 0.05f) * (1.0f - sanft((serie->alter - 2.0f) / 0.6f));
            const float pop = 1.0f + 0.45f * (1.0f - sanft(serie->alter / 0.15f));
            std::string titel = serienTitel(serie->kills);
            if (serie->kills >= 6) titel += "  " + std::to_string(serie->kills);
            const float g = gross * pop;
            // Unter der Ansage „Zwischenziel erreicht!“, falls die gerade läuft.
            const float y = (z.wellen.seitZwischenziel < 4.0f ? 0.42f : 0.29f) * static_cast<float>(hoehe);
            textKontur(titel, mx - 0.5f * textBreite(titel, g), y - 0.5f * (g - gross), g, mitDeckkraft(serienFarbe(serie->kills), deck));
            if (serie->xp > 0) {
                const std::string zeile = "+" + std::to_string(serie->xp) + " XP";
                textKontur(zeile, mx - 0.5f * textBreite(zeile, mittel), y + gross + 4.0f * m, mittel, mitDeckkraft(GELB, deck));
            }
        }
    }

    // --- Platte zerbrochen (M5a, Schritt 6): blauer Splitter-Blitz am Rand ---
    if (zusatz.plattenBruchSeit >= 0.0f && zusatz.plattenBruchSeit < 0.5f && !s.tot) {
        const float t = zusatz.plattenBruchSeit / 0.5f;
        const float deck = 1.0f - sanft(t);
        const Color aussen = mitDeckkraft(Color{70, 160, 255, 255}, 0.45f * deck);
        const Color innen = Color{70, 160, 255, 0};
        const int dicke = static_cast<int>(0.13f * static_cast<float>(hoehe));
        DrawRectangleGradientV(0, 0, breite, dicke, aussen, innen);
        DrawRectangleGradientV(0, hoehe - dicke, breite, dicke, innen, aussen);
        DrawRectangleGradientH(0, 0, dicke, hoehe, aussen, innen);
        DrawRectangleGradientH(breite - dicke, 0, dicke, hoehe, innen, aussen);
        // Splitter: Dreiecke rings am Rand, die nach außen wegfliegen (feste Lage, jedes Mal gleich).
        for (int i = 0; i < 22; ++i) {
            const float w = 6.2832f * (static_cast<float>(i) + 0.37f * static_cast<float>(i % 3)) / 22.0f;
            const float rx = 0.44f * static_cast<float>(breite) + 0.06f * static_cast<float>(breite) * t;
            const float ry = 0.40f * static_cast<float>(hoehe) + 0.06f * static_cast<float>(hoehe) * t;
            const Vector2 p{mx + std::cos(w) * rx, my + std::sin(w) * ry};
            const float g = (12.0f + 9.0f * static_cast<float>((i * 7) % 4)) * m;
            const float dreh = w + 1.3f * static_cast<float>(i) + 2.0f * t;
            const Vector2 e1{p.x + std::cos(dreh) * g, p.y + std::sin(dreh) * g};
            const Vector2 e2{p.x + std::cos(dreh + 2.3f) * 0.6f * g, p.y + std::sin(dreh + 2.3f) * 0.6f * g};
            const Vector2 e3{p.x + std::cos(dreh + 4.1f) * 0.8f * g, p.y + std::sin(dreh + 4.1f) * 0.8f * g};
            const Color splitter = mitDeckkraft(Color{185, 230, 255, 255}, 0.9f * deck);
            zeichneDreieckAA(e1, e2, e3, splitter);
        }
    }

    const bool ringAn = !e || e->fortschrittsring;
    // --- Gesundheit unten links (seit M5d mit Symbolen; im Hardcore ausgeblendet) ---
    if (!hc) {
        const float b = 300.0f * m, h = 14.0f * m, x = rand, y = static_cast<float>(hoehe) - rand - h;
        const float sh = std::round(0.56f * gross);
        const float zahlY = y - gross - 4.0f * m;
        if (empAktiv) {
            // EMP HUD-Blackout unten links: gestörte Cyan-Balken & "---" statt echter HP-/Plattenwerte
            const float fl = 0.45f + 0.40f * std::fabs(std::sin(empTakt * 6.3f));
            const Color empCyan = mitDeckkraft(Color{74, 224, 255, 255}, fl);
            DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, b + 4.0f, h + 4.0f}, SCHATTEN);
            for (int seg = 0; seg < 6; ++seg) {
                if (((static_cast<int>(empTakt) + seg) % 3) == 0) continue;
                DrawRectangleRec(Rectangle{x + static_cast<float>(seg) * (b / 6.0f) + 2.0f * m, y + 2.0f * m,
                                           b / 6.0f - 4.0f * m, h - 4.0f * m},
                                 empCyan);
            }
            sym.zeichneMitSchatten("gesundheit", x, zahlY + 0.5f * (gross - sh) + 1.0f * m, sh, empCyan);
            text("---", x + sh + 10.0f * m, zahlY, gross, empCyan);
            belegeUntenLinksBis(zahlY - 6.0f * m);
            if (hs.panzerungMax > 0.0f) {
                const float luecke = 6.0f * m, ph = 10.0f * m;
                const float pb = (b - luecke * 2.0f) / 3.0f;
                const float py = y - gross - 22.0f * m;
                for (int i = 0; i < 3; ++i) {
                    const float px = x + static_cast<float>(i) * (pb + luecke);
                    DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pb + 4.0f, ph + 4.0f}, SCHATTEN);
                    DrawRectangleRec(Rectangle{px, py, pb * (0.2f + 0.5f * std::fabs(std::sin(empTakt * 4.1f + i))), ph},
                                     mitDeckkraft(Color{74, 224, 255, 255}, 0.38f));
                }
                belegeUntenLinksBis(py - 10.0f * m);
            }
        } else {
            const float anteil = std::clamp(hs.gesundheit / std::max(hs.gesundheitMax, 1.0f), 0.0f, 1.0f);
            const Color farbe = anteil > 0.5f ? WEISS : (anteil > 0.25f ? GELB : ROT);
            DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, b + 4.0f, h + 4.0f}, SCHATTEN);
            DrawRectangleRec(Rectangle{x, y, b * anteil, h}, farbe);
            sym.zeichneMitSchatten("gesundheit", x, zahlY + 0.5f * (gross - sh) + 1.0f * m, sh, farbe);
            text(std::to_string(static_cast<int>(std::ceil(hs.gesundheit))), x + sh + 10.0f * m, zahlY, gross, farbe);
            belegeUntenLinksBis(zahlY - 6.0f * m);

            // Panzerung (M3): die Stücke der Weste über der Zahl, darüber die Ersatzplatten als Symbole.
            if (hs.panzerungMax > 0.0f) {
                const int platten = std::max(1, static_cast<int>(std::lround(hs.panzerungMax / punkteProPlatte)));
                const float proPlatte = hs.panzerungMax / static_cast<float>(platten);
                const float luecke = 6.0f * m, ph = 10.0f * m;
                const float pb = (b - luecke * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                const float py = y - gross - 22.0f * m;
                for (int i = 0; i < platten; ++i) {
                    const float px = x + static_cast<float>(i) * (pb + luecke);
                    const float voll = std::clamp((hs.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pb + 4.0f, ph + 4.0f}, SCHATTEN);
                    DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, PANZERFARBE);
                }
                // Ersatzplatten: ein Symbol je Platte (ab fünf: ein Symbol und die Zahl), dahinter die Taste.
                const float ih = std::round(1.25f * klein);
                const float iy = py - ih - 8.0f * m;
                float ix = x;
                const Color plattenFarbe = hs.ersatzPlatten > 0 ? PANZERFARBE : mitDeckkraft(WEISS, 0.35f);
                if (hs.ersatzPlatten <= 4) {
                    for (int i = 0; i < std::max(hs.ersatzPlatten, 1); ++i) {
                        ix += sym.zeichneMitSchatten("platte", ix, iy, ih, plattenFarbe) + 4.0f * m;
                    }
                } else {
                    ix += sym.zeichneMitSchatten("platte", ix, iy, ih, plattenFarbe) + 6.0f * m;
                    const std::string n = "×" + std::to_string(hs.ersatzPlatten);
                    text(n, ix, iy + 0.5f * (ih - klein), klein, plattenFarbe);
                    ix += textBreite(n, klein) + 4.0f * m;
                }
                // Die Taste nur, wenn eine Platte fehlt und eine da ist (dann hilft sie), sonst blass.
                const bool fehlt = hs.panzerung < hs.panzerungMax - 0.5f && hs.ersatzPlatten > 0;
                kappe(tasteKurz(Aktion::Platte), ix + 6.0f * m, iy + 0.5f * (ih - 1.24f * 0.8f * klein), 0.8f * klein, fehlt ? 1.0f : 0.4f);
                belegeUntenLinksBis(iy - 10.0f * m);
            }
        }
        if (hs.plattenAnteil > 0.0f && (!ringAn || (zuschauerHud && !zusatz.zuschauerFirstPerson))) {
            const float pb = 220.0f * m, ph = 8.0f * m, px = mx - 0.5f * pb, py = my + 150.0f * m;
            DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pb + 4.0f, ph + 4.0f}, SCHATTEN);
            DrawRectangleRec(Rectangle{px, py, pb * std::clamp(hs.plattenAnteil, 0.0f, 1.0f), ph}, PANZERFARBE);
        }
        // Koop-Aufheb-Schutz: kompakter Schild-Hinweis mit Restzeit über der Panzerungs-Leiste.
        if (hs.aufhebSchutzRest > 0.01f && !hs.tot && !hs.amBodenLiegt && !hs.ausgeblutet) {
            const float dauer = zusatz.werte ? std::max(zusatz.werte->koop.aufhebSchutzDauer, 0.1f) : 3.0f;
            const float anteilSchutz = std::clamp(hs.aufhebSchutzRest / dauer, 0.0f, 1.0f);
            const float puls = 0.85f + 0.15f * std::sin(static_cast<float>(spielzeit) * 10.0f);
            const Color randBlau = mitDeckkraft(PANZERFARBE, 0.14f * anteilSchutz * puls);
            const Color randKlar = Color{110, 200, 255, 0};
            const int dicke = static_cast<int>(0.08f * static_cast<float>(hoehe));
            DrawRectangleGradientV(0, 0, breite, dicke, randBlau, randKlar);
            DrawRectangleGradientV(0, hoehe - dicke, breite, dicke, randKlar, randBlau);

            const int zehntel = static_cast<int>(std::ceil(hs.aufhebSchutzRest * 10.0f));
            const std::string zeitStr = std::to_string(zehntel / 10) + "," + std::to_string(zehntel % 10);
            const std::string label = Tf("koop_hud.aufheb_schutz", "AUFHEB-SCHUTZ  {0} s", {zeitStr});
            const float sg = 0.88f * klein;
            const float ish = std::round(1.05f * sg);
            const float padX = 12.0f * m;
            const float boxH = std::round(34.0f * m);
            const float boxB = std::max(b, padX * 2.0f + sym.breite("platte", ish) + 8.0f * m + textBreite(label, sg) + 6.0f * m);
            const float sy = untenLinksBis() - boxH;
            DrawRectangleRec(Rectangle{x, sy, boxB, boxH}, Color{10, 22, 34, 205});
            DrawRectangleRec(Rectangle{x, sy, std::max(3.0f, 4.0f * m), boxH}, PANZERFARBE);
            DrawRectangleLinesEx(Rectangle{x, sy, boxB, boxH}, std::max(1.0f, m), mitDeckkraft(PANZERFARBE, 0.6f));
            float sx = x + padX + 4.0f * m;
            sx += sym.zeichneMitSchatten("platte", sx, sy + 0.5f * (boxH - ish) - 2.0f * m, ish, PANZERFARBE) + 8.0f * m;
            text(label, sx, sy + 0.5f * (boxH - sg) - 2.0f * m, sg, Color{200, 238, 255, 255});
            DrawRectangleRec(Rectangle{x, sy + boxH - 4.0f * m, boxB * anteilSchutz, 4.0f * m}, PANZERFARBE);
            belegeUntenLinksBis(sy - 8.0f * m);
        }
    }

    // --- Munition unten rechts (seit M5d mit Symbolen; im Hardcore ausgeblendet) ---
    if (!hc && (!zuschauerHud || hatVollZuschauer)) {
        // Groß steht die Waffe, die gerade gewählt ist: Messer, Gewehr oder Unterlauf-Waffe.
        const bool messerAktiv = hs.messerAusgeruestet;
        const bool unterlauf = !messerAktiv && hw.unterlaufAktiv && hw.unterlaufArt != 0;
        const int munition = unterlauf ? hw.unterlaufMunition : hw.munition;
        const int magazin = unterlauf ? hw.unterlaufMagazin : hw.magazin;
        const int reserve = unterlauf ? hw.unterlaufReserve : hw.reserve; // -1 = unbegrenzt
        // Juggernaut-Anzug (Integration, Board #35): Die Minigun ist die einzige Waffe, man kann nicht nachladen. Dann
        // keine Munitions-/Nachlade-Warnungen der Loadout-Waffe („[R] Nachladen“, roter Zähler, Reserve-Warnung).
        const bool imAnzug = hs.ksJuggernaut.anzugAktiv;
        const bool knapp = !messerAktiv && !imAnzug && (unterlauf ? munition == 0 : munition <= magazin / 4);
        // Knappe Reserve (M5d): höchstens noch ein Magazin in der Tasche.
        const bool reserveKnapp = !messerAktiv && !imAnzug && reserve >= 0 && reserve <= magazin;
        const float rechts = static_cast<float>(breite) - rand;
        const float unten = static_cast<float>(hoehe) - rand;
        const float puls = 0.72f + 0.28f * std::sin(static_cast<float>(spielzeit) * 9.0f);
        const float wh = std::round(34.0f * m);
        float zeileY = unten - gross - wh - 8.0f * m;
        const float ih = std::round(26.0f * m);
        const float tg = 0.78f * klein;

        if (messerAktiv) {
            const std::string messerTitel = T("hud.messer_gross", "MESSER");
            const float gMesser = std::round(0.76f * gross);
            const float bm = textBreite(messerTitel, gMesser);
            text(messerTitel, rechts - bm, unten - gMesser - 4.0f * m, gMesser, GELB);
            const float mh = std::round(36.0f * m);
            const float mb = sym.breite("messer", mh);
            zeileY = unten - gMesser - mh - 10.0f * m;
            sym.zeichneMitSchatten("messer", rechts - mb, zeileY, mh, WEISS);
        } else if (empAktiv) {
            const float empFl = 0.48f + 0.42f * std::fabs(std::sin(empTakt * 5.9f));
            const Color empCyan = mitDeckkraft(Color{74, 224, 255, 255}, empFl);
            const std::string zahl = "--";
            const std::string voll = " / --";
            const float bVoll = textBreite(voll, mittel), bZahl = textBreite(zahl, gross);
            text(voll, rechts - bVoll, unten - mittel - 4.0f * m, mittel, empCyan);
            text(zahl, rechts - bVoll - bZahl, unten - gross, gross, empCyan);
            const char* waffeSym = waffenSymbol(hw.klasse);
            const float wb = sym.breite(waffeSym, wh);
            sym.zeichneMitSchatten(waffeSym, rechts - wb, zeileY, wh, empCyan);
        } else {
            const std::string zahl = std::to_string(munition);
            // Begrenzte Munition (Wellen-Modus): hinter dem Schrägstrich steht die Reserve.
            const std::string voll = " / " + std::to_string(reserve >= 0 ? reserve : magazin);
            const float bVoll = textBreite(voll, mittel), bZahl = textBreite(zahl, gross);
            const Color reserveFarbe = reserve == 0 ? ROT : (reserveKnapp ? GELB : mitDeckkraft(WEISS, 0.8f));
            text(voll, rechts - bVoll, unten - mittel - 4.0f * m, mittel, reserveFarbe);
            text(zahl, rechts - bVoll - bZahl, unten - gross, gross, knapp && !hs.tot ? mitDeckkraft(ROT, hw.laedtNach ? 1.0f : puls) : WEISS);
            if (reserveKnapp && !hs.tot) {
                // Warnzeichen links neben der Zahl: Die Reserve geht zur Neige.
                const float warnH = std::round(0.9f * mittel);
                sym.zeichneMitSchatten("warnung", rechts - bVoll - bZahl - warnH - 12.0f * m, unten - mittel - 2.0f * m, warnH,
                                       reserve == 0 ? ROT : GELB);
            }

            // Darüber die Waffe als Symbol; links daneben Feuermodus, Unterlauf-Waffe und Zweibein.
            const char* waffeSym = waffenSymbol(hw.klasse);
            const float wb = sym.breite(waffeSym, wh);
            sym.zeichneMitSchatten(waffeSym, rechts - wb, zeileY, wh, unterlauf ? mitDeckkraft(WEISS, 0.5f) : WEISS);
            float xl = rechts - wb - 16.0f * m;
            auto symbolMitTaste = [&](const char* name, Aktion aktion, Color farbe, const std::string& zusatzText) {
                // Von rechts nach links: Symbol, davor die Taste, dahinter (falls gewünscht) eine kleine Zahl.
                if (!zusatzText.empty()) {
                    xl -= textBreite(zusatzText, tg);
                    text(zusatzText, xl, zeileY + 0.5f * (wh - tg), tg, farbe);
                    xl -= 5.0f * m;
                }
                xl -= sym.breite(name, ih);
                sym.zeichneMitSchatten(name, xl, zeileY + 0.5f * (wh - ih), ih, farbe);
                const std::string taste = tasteKurz(aktion);
                xl -= kappenBreite(taste, tg) + 6.0f * m;
                kappe(taste, xl, zeileY + 0.5f * (wh - 1.24f * tg), tg, 0.55f);
                xl -= 16.0f * m;
            };
            if (hwWerte.feuermodi) {
                const char* modus = hw.feuermodus == FEUERMODUS_EINZEL ? "feuer_einzel"
                                    : (hw.feuermodus == FEUERMODUS_FEUERSTOSS ? "feuer_stoss" : "feuer_auto");
                symbolMitTaste(modus, Aktion::Feuermodus, unterlauf ? mitDeckkraft(WEISS, 0.45f) : WEISS, {});
            }
            if (hw.unterlaufArt != 0) {
                const char* ul = hw.unterlaufArt == 1 ? "unterlauf_granatwerfer" : "unterlauf_schrot";
                symbolMitTaste(ul, Aktion::Unterlauf, unterlauf ? GELB : mitDeckkraft(WEISS, 0.8f),
                               unterlauf ? std::string() : std::to_string(hw.unterlaufMunition));
            }
            if (hw.zweibeinAufgelegt) {
                xl -= sym.breite("zweibein", ih);
                sym.zeichneMitSchatten("zweibein", xl, zeileY + 0.5f * (wh - ih), ih, GRUEN);
                xl -= 16.0f * m;
            }
        }

        // Die anderen Waffen des Loadouts (2 oder mit Waffenmeister 3 Plätze) + Messer-Platz [4]: kleines Symbol, Munition und Taste.
        auto aktionFuerPlatz = [](int platz) {
            return platz == 0 ? Aktion::Waffe1 : (platz == 1 ? Aktion::Waffe2 : Aktion::Waffe3);
        };
        const int waffenAnzahl = std::clamp(hwAnzahl, 1, ZUSTAND_WAFFEN_PLAETZE);
        {
            const float rh = std::round((waffenAnzahl >= 3 || messerAktiv ? 18.0f : 20.0f) * m);
            const float abstandY = (waffenAnzahl >= 3 || messerAktiv ? 7.0f : 10.0f) * m;
            if (!messerAktiv) {
                // Kompakter [4] Messer-Slot unten in der Waffenliste.
                zeileY -= rh + abstandY;
                const std::string tasteM = tasteKurz(Aktion::WaffeMesser);
                const std::string labelM = T("hud.messer_gross", "MESSER");
                float xm = rechts - kappenBreite(tasteM, tg);
                kappe(tasteM, xm, zeileY + 0.5f * (rh - 1.24f * tg), tg, 0.5f);
                xm -= textBreite(labelM, tg) + 8.0f * m;
                text(labelM, xm, zeileY + 0.5f * (rh - tg), tg, mitDeckkraft(WEISS, 0.55f));
                xm -= sym.breite("messer", rh) + 8.0f * m;
                sym.zeichneMitSchatten("messer", xm, zeileY, rh, mitDeckkraft(WEISS, 0.55f));
            }
            if (!andereWaffe.empty() || waffenAnzahl > 1 || messerAktiv) {
                for (int platz = waffenAnzahl - 1; platz >= 0; --platz) {
                    if (!messerAktiv && platz == hwAktiv) continue;
                    const WaffenZustand& r = hwPlaetze[static_cast<std::size_t>(platz)];
                    zeileY -= rh + abstandY;
                    const std::string stand = std::to_string(r.munition) + " / " + std::to_string(r.reserve >= 0 ? r.reserve : r.magazin);
                    const std::string taste = tasteKurz(aktionFuerPlatz(platz));
                    const char* rs = waffenSymbol(r.klasse);
                    float x = rechts - kappenBreite(taste, tg);
                    kappe(taste, x, zeileY + 0.5f * (rh - 1.24f * tg), tg, 0.5f);
                    x -= textBreite(stand, tg) + 8.0f * m;
                    text(stand, x, zeileY + 0.5f * (rh - tg), tg, mitDeckkraft(WEISS, 0.6f));
                    x -= sym.breite(rs, rh) + 8.0f * m;
                    sym.zeichneMitSchatten(rs, x, zeileY, rh, mitDeckkraft(WEISS, 0.6f));
                }
            }
        }
        // Granaten (M3): Symbol, Anzahl und Taste für Splitter und die taktische Granate.
        if (hs.panzerungMax > 0.0f) {
            const float gh = std::round(26.0f * m);
            zeileY -= gh + 12.0f * m;
            float x = rechts;
            auto granate = [&](const char* name, int anzahl, Aktion aktion) {
                const std::string taste = tasteKurz(aktion);
                const std::string n = std::to_string(anzahl);
                const Color farbe = anzahl > 0 ? WEISS : mitDeckkraft(WEISS, 0.35f);
                x -= kappenBreite(taste, tg);
                kappe(taste, x, zeileY + 0.5f * (gh - 1.24f * tg), tg, anzahl > 0 ? 0.55f : 0.3f);
                x -= textBreite(n, klein) + 7.0f * m;
                text(n, x, zeileY + 0.5f * (gh - klein), klein, farbe);
                x -= sym.breite(name, gh) + 4.0f * m;
                sym.zeichneMitSchatten(name, x, zeileY, gh, farbe);
                x -= 20.0f * m;
            };
            const char* taktikSym = hs.taktischArt == GRANATE_STIM
                                        ? "taktik_stim"
                                        : (hs.taktischArt == GRANATE_RAUCH ? "granate_rauch" : "granate_blend");
            const char* toedlichSym = "granate_splitter";
            switch (static_cast<ToedlichArt>(std::clamp(static_cast<int>(hs.toedlichArt), 0, TOEDLICH_ANZAHL - 1))) {
            case ToedlichArt::Molotov: toedlichSym = "granate_molotov"; break;
            case ToedlichArt::C4: toedlichSym = "granate_c4"; break;
            case ToedlichArt::Claymore: toedlichSym = "granate_claymore"; break;
            case ToedlichArt::Splitter: break;
            }
            granate(taktikSym, hs.taktischeGranaten, Aktion::Taktisch);
            granate(toedlichSym, hs.splitterGranaten, Aktion::Granate);
        }
        belegeUntenRechtsBis(zeileY - 14.0f * m);
        if (hw.laedtNach && !imAnzug) {
            if (!ringAn || (zuschauerHud && !zusatz.zuschauerFirstPerson)) {
                const float b = 220.0f * m, h = 8.0f * m, x = mx - 0.5f * b, y = my + 150.0f * m;
                DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, b + 4.0f, h + 4.0f}, SCHATTEN);
                DrawRectangleRec(Rectangle{x, y, b * hw.nachladeAnteil, h}, WEISS);
            }
        } else if (knapp && !hs.tot && hs.plattenAnteil <= 0.0f && (!zuschauerHud || zusatz.zuschauerFirstPerson)) {
            // Deutliche Warnung unter dem Fadenkreuz: Taste und was zu tun ist, auf dunklem Grund.
            const bool leer = hw.munition == 0;
            const bool nichtsMehr = leer && hw.reserve == 0;
            std::string hinweis = nichtsMehr ? Tw("Keine Munition mehr") : (leer ? Tw("Magazin leer") : Tw("Nachladen"));
            std::string taste = (nichtsMehr || zuschauerHud) ? std::string() : tasteKurz(Aktion::Nachladen);
            // Leer und ohne Reserve: Eine andere Waffe im Loadout hat vielleicht noch Munition.
            if (nichtsMehr && (!andereWaffe.empty() || waffenAnzahl > 1)) {
                for (int platz = 0; platz < waffenAnzahl; ++platz) {
                    if (platz == hwAktiv) continue;
                    const WaffenZustand& r = hwPlaetze[static_cast<std::size_t>(platz)];
                    if (r.munition > 0 || r.reserve != 0) {
                        if (!zuschauerHud) taste = tasteKurz(aktionFuerPlatz(platz));
                        hinweis += platz == 0 ? Tw("  ·  Primärwaffe ziehen")
                                              : (platz == 1 ? Tw("  ·  Sekundärwaffe ziehen") : Tw("  ·  Spezialwaffe ziehen"));
                        break;
                    }
                }
            }
            const float kb = taste.empty() ? 0.0f : kappenBreite(taste, klein) + 10.0f * m;
            const float gesamt = kb + textBreite(hinweis, klein);
            const float x = mx - 0.5f * gesamt, y = my + 146.0f * m;
            const Color farbe = leer ? ROT : GELB;
            DrawRectangleRec(Rectangle{x - 14.0f * m, y - 7.0f * m, gesamt + 28.0f * m, 1.24f * klein + 14.0f * m},
                             mitDeckkraft(Color{10, 14, 19, 150}, leer ? puls : 1.0f));
            if (!taste.empty()) kappe(taste, x, y, klein, 1.0f);
            text(hinweis, x + kb, y + 0.12f * klein, klein, farbe);
        }
    }

    // --- Wellen-Modus (M3; seit M5d mit Kompass, Symbolen, Countdown und bewegten Ansagen) -------------
    const WellenZustand& wz = z.wellen;
    if (wz.phase != WellenPhase::Aus) {
        float oben = rand;
        // Kompass-Leiste (Entscheidung 13; im Hardcore ausgeblendet): unter EMP "EMP · KEIN SIGNAL".
        if (!hc && (!e || e->kompassAn) && hudAktiv && !hs.tot) {
            const float kb = 440.0f * m, kh = std::round(24.0f * m);
            const float kx = mx - 0.5f * kb;
            if (empAktiv) {
                DrawRectangleRec(Rectangle{kx, oben, kb, kh}, Color{8, 16, 24, 195});
                DrawRectangleRec(Rectangle{kx, oben + kh - std::max(1.0f, m), kb, std::max(1.0f, m)},
                                 mitDeckkraft(Color{74, 224, 255, 255}, 0.55f));
                const std::string sig = T("bosse.emp_kein_signal", "EMP · KEIN SIGNAL");
                const float sg = 0.78f * klein;
                text(sig, mx - 0.5f * textBreite(sig, sg), oben + 0.5f * (kh - sg) - 1.0f * m, sg,
                     mitDeckkraft(Color{110, 238, 255, 255}, 0.72f + 0.25f * std::sin(empTakt * 7.1f)));
                oben += kh + 12.0f * m;
            } else {
            const float gradBreite = 140.0f; // so viele Grad passen auf die Leiste
            // Blickrichtung als Kompass-Winkel: 0 = Nord (-Z), 90 = Ost (+X).
            const float blick = std::atan2(std::sin(kameraGier), -std::cos(kameraGier)) * 180.0f / PI;
            auto versatz = [&](float grad) { // -180..180: wie weit die Richtung rechts von der Mitte liegt
                float d = std::fmod(grad - blick, 360.0f);
                if (d > 180.0f) d -= 360.0f;
                if (d < -180.0f) d += 360.0f;
                return d;
            };
            DrawRectangleRec(Rectangle{kx, oben, kb, kh}, Color{10, 14, 19, 120});
            DrawRectangleRec(Rectangle{kx, oben + kh - std::max(1.0f, m), kb, std::max(1.0f, m)}, Color{255, 255, 255, 60});
            static const char* const NAMEN[8] = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
            for (int g = 0; g < 360; g += 15) {
                const float d = versatz(static_cast<float>(g));
                if (std::abs(d) > 0.5f * gradBreite) continue;
                const float x = mx + d / gradBreite * kb;
                const float rand01 = 1.0f - sanft((std::abs(d) / (0.5f * gradBreite) - 0.75f) / 0.25f); // zum Rand hin blasser
                if (g % 45 == 0) {
                    const bool haupt = g % 90 == 0;
                    const std::string n = Tw(NAMEN[g / 45]);
                    const float ng = haupt ? 0.92f * klein : 0.72f * klein;
                    text(n, x - 0.5f * textBreite(n, ng), oben + 0.5f * (kh - ng) - 1.0f * m, ng,
                         mitDeckkraft(g == 0 ? GELB : WEISS, (haupt ? 1.0f : 0.6f) * rand01));
                } else {
                    DrawRectangleRec(Rectangle{x - 0.5f * std::max(1.0f, m), oben + 0.55f * kh, std::max(1.0f, 1.3f * m), 0.28f * kh},
                                     mitDeckkraft(WEISS, 0.45f * rand01));
                }
            }
            // Marke in der Mitte: dorthin schaust du.
            zeichneDreieckAA(Vector2{mx - 5.0f * m, oben + kh + 1.0f * m}, Vector2{mx, oben + kh + 7.0f * m},
                             Vector2{mx + 5.0f * m, oben + kh + 1.0f * m}, mitDeckkraft(WEISS, 0.9f));
            // Tor-Marken: an welchen Toren zuletzt Gegner erschienen sind (jede bleibt 10 s stehen, dann blendet sie
            // aus). Liegt ein Tor außerhalb der Leiste, sitzt seine Marke am Rand: Dorthin musst du dich drehen.
            for (int tor = 0; tor < 4 && wz.phase == WellenPhase::Kampf; ++tor) {
                const float seit = wz.torSeit[static_cast<std::size_t>(tor)];
                if (seit >= 10.0f) continue;
                const float d = std::clamp(versatz(90.0f * static_cast<float>(tor)), -0.5f * gradBreite, 0.5f * gradBreite);
                const float x = mx + d / gradBreite * kb;
                const float deck = 1.0f - sanft((seit - 8.0f) / 2.0f);
                const float th = std::round(0.95f * kh);
                DrawRectangleRec(Rectangle{x - 0.5f * th - 3.0f * m, oben, th + 6.0f * m, kh}, mitDeckkraft(Color{150, 26, 20, 215}, deck));
                sym.zeichneMitte("tor", x, oben + 0.5f * kh, 0.8f * th, mitDeckkraft(WEISS, deck));
            }
            oben += kh + 12.0f * m;
            }
        }

        // Welle und verbleibende Gegner als eine Zeile mit Symbolen (umrandet, damit sie vor dem Himmel lesbar ist).
        const int rest = static_cast<int>(std::ceil(std::max(wz.rest, 0.0f)));
        std::string titel;
        Color titelFarbe = WEISS;
        if (wz.pausiert) {
            titel = wz.welle >= 1 ? (Tw("Welle ") + std::to_string(wz.welle) + Tw(" · Gestoppt")) : Tw("Wellen gestoppt");
            titelFarbe = GELB;
        } else if (wz.phase == WellenPhase::Vorbereitung) titel = Tw("Vorbereitung");
        else if (wz.phase == WellenPhase::Pause) {
            titel = Tw("Welle ") + std::to_string(wz.welle) + Tw(" geschafft");
            titelFarbe = GRUEN;
        } else titel = Tw("Welle ") + std::to_string(wz.welle);
        const float sh = std::round(0.82f * mittel);
        std::string zusatzText;
        const char* zusatzSymbol = nullptr;
        if (wz.phase == WellenPhase::Kampf && !hc) {
            zusatzText = std::to_string(wz.uebrig);
            zusatzSymbol = "gegner_soldat";
        } else if (!wz.pausiert && (wz.phase == WellenPhase::Vorbereitung || wz.phase == WellenPhase::Pause)) {
            zusatzText = TextFormat("%d:%02d", rest / 60, rest % 60);
            zusatzSymbol = "uhr";
        } else if (wz.pausiert) {
            int aktiv = 0;
            for (const SoldatZustand& g : z.soldaten) aktiv += (g.lebt && !g.puppe) ? 1 : 0;
            if (aktiv > 0) {
                zusatzText = std::to_string(aktiv);
                zusatzSymbol = "gegner_soldat";
            }
        }
        const float bTitel = textBreite(titel, mittel);
        const float bZusatz = zusatzSymbol ? 26.0f * m + sym.breite(zusatzSymbol, sh) + 7.0f * m + textBreite(zusatzText, mittel) : 0.0f;
        float x = mx - 0.5f * (sym.breite("welle", sh) + 9.0f * m + bTitel + bZusatz);
        x += sym.zeichneMitSchatten("welle", x, oben + 0.5f * (mittel - sh), sh, titelFarbe) + 9.0f * m;
        textKontur(titel, x, oben, mittel, titelFarbe);
        x += bTitel;
        if (zusatzSymbol) {
            x += 26.0f * m;
            const Color zf = wz.phase == WellenPhase::Kampf ? Color{255, 125, 105, 255} : WEISS;
            x += sym.zeichneMitSchatten(zusatzSymbol, x, oben + 0.5f * (mittel - sh), sh, zf) + 7.0f * m;
            textKontur(zusatzText, x, oben, mittel, zf);
        }
        oben += mittel + 4.0f * m;
        // Tor-Ansage: „Gegner am Nordtor“ (4 s lang, sobald Gegner an einem anderen Tor erscheinen).
        if (wz.phase == WellenPhase::Kampf && wz.tor >= 0 && wz.seitTor < 4.0f && wz.seitWellenStart >= 3.5f) {
            const float deck = sanft(wz.seitTor / 0.2f) * (1.0f - sanft((wz.seitTor - 3.3f) / 0.7f));
            const std::string ansage = std::string(Tw("Gegner am ")) + Tw(torName(wz.tor));
            textKontur(ansage, mx - 0.5f * textBreite(ansage, klein), oben, klein, mitDeckkraft(Color{255, 150, 130, 255}, deck));
            oben += klein + 4.0f * m;
        } else if (wz.phase == WellenPhase::Pause && wz.rest > 0.0f && wz.seitWellenStart > 0.0f) {
            const std::string info = Tw("Munition, Panzerung und Granaten aufgefüllt");
            textKontur(info, mx - 0.5f * textBreite(info, 0.9f * klein), oben, 0.9f * klein, mitDeckkraft(WEISS, 0.8f));
            oben += klein + 4.0f * m;
        }
        // --- Wellenrisiko („Doppelt oder Nichts“): Banner in der Pause & kleine Anzeige im Kampf ---
        {
            const WellenRisikoWerte wr = zusatz.werte ? zusatz.werte->wellenRisiko : WellenRisikoWerte{};
            auto risikoInfos = [&](WellenRisiko r, std::string& name, std::string& info, std::string& belohnung, std::string& kurz) {
                switch (r) {
                case WellenRisiko::MehrSpezialisten: {
                    const std::string pct = std::to_string(static_cast<int>(std::lround(wr.spezialistenXpBonus * 100.0f)));
                    name = T("wellen_risiko.spezialisten_name", "Spezialisten-Sturm");
                    info = T("wellen_risiko.spezialisten_info", "Mehr Spezialisten in der nächsten Welle");
                    belohnung = Tf("wellen_risiko.spezialisten_belohnung", "+{0} % Waffen- & Spieler-XP", {pct});
                    kurz = Tf("wellen_risiko.spezialisten_kurz", "+{0} % XP", {pct});
                    break;
                }
                case WellenRisiko::Aggressiv: {
                    const std::string pct = std::to_string(static_cast<int>(std::lround(wr.aggressivXpBonus * 100.0f)));
                    name = T("wellen_risiko.aggressiv_name", "Sturmangriff");
                    info = T("wellen_risiko.aggressiv_info", "Schnellere & aggressivere Gegner");
                    belohnung = Tf("wellen_risiko.aggressiv_belohnung", "Garantierte Panzerplatte je Spezialist & +{0} % XP", {pct});
                    kurz = Tf("wellen_risiko.aggressiv_kurz", "Platte/Spezialist & +{0} % XP", {pct});
                    break;
                }
                case WellenRisiko::OhneRegeneration: {
                    const std::string pct = std::to_string(static_cast<int>(std::lround(wr.ohneRegenXpBonus * 100.0f)));
                    name = T("wellen_risiko.ohne_regen_name", "Keine Gnade");
                    info = T("wellen_risiko.ohne_regen_info", "Keine Auto-Regeneration & härtere Treffer");
                    belohnung = Tf("wellen_risiko.ohne_regen_belohnung", "+{0} % Waffen- & Spieler-XP", {pct});
                    kurz = Tf("wellen_risiko.ohne_regen_kurz", "+{0} % XP", {pct});
                    break;
                }
                case WellenRisiko::Keins: break;
                }
            };
            if (wz.phase == WellenPhase::Pause && wz.risikoAngebot != WellenRisiko::Keins && !s.tot) {
                std::string rName, rInfo, rBel, rKurz;
                risikoInfos(wz.risikoAngebot, rName, rInfo, rBel, rKurz);
                const bool angenommen = wz.risikoAngenommen;
                const float puls = 0.5f + 0.5f * std::sin(static_cast<float>(spielzeit) * 5.2f);
                const Color gold = Color{255, 196, 56, 255};
                const Color goldHell = Color{255, 224, 118, 255};
                const Color smaragd = Color{76, 232, 138, 255};
                const Color kante = angenommen ? smaragd : gold;
                const std::string zeile1 = angenommen
                                               ? Tf("wellen_risiko.banner_aktiviert", "WELLENRISIKO ANGENOMMEN  ·  {0}", {rName})
                                               : Tf("wellen_risiko.banner_titel", "WELLENRISIKO  ·  {0}", {rName});
                const std::string belLabel = Tf("wellen_risiko.belohnung_label", "Belohnung: {0}", {rBel});
                int stimmen = 0;
                for (int b = 0; b < MAX_KOOP_SPIELER; ++b) {
                    if ((wz.risikoStimmenMaske & (1u << b)) != 0) ++stimmen;
                }
                const int benoetigt = std::max<int>(wz.risikoBenoetigt, 1);
                const bool selbstGestimmt =
                    !angenommen && zusatz.eigenerPlatz >= 0 && zusatz.eigenerPlatz < MAX_KOOP_SPIELER &&
                    (wz.risikoStimmenMaske & (1u << zusatz.eigenerPlatz)) != 0u;
                std::string aktionText;
                if (angenommen) {
                    aktionText = T("wellen_risiko.aktiv_naechste", "Aktiv ab nächster Welle");
                } else if (selbstGestimmt && benoetigt > 1) {
                    aktionText = Tf("wellen_risiko.bereit_stimmen", "Zugestimmt ({0}/{1})",
                                    {std::to_string(stimmen), std::to_string(benoetigt)});
                } else if (benoetigt > 1) {
                    aktionText = Tf("wellen_risiko.annehmen_stimmen", "Annehmen ({0}/{1})",
                                    {std::to_string(stimmen), std::to_string(benoetigt)});
                } else {
                    aktionText = T("wellen_risiko.annehmen", "Annehmen");
                }

                const float g1 = 1.12f * klein;
                const float g2 = 0.85f * klein;
                const float gBel = 0.85f * klein;
                const float gt = 0.92f * klein;
                const std::string tasteStr = tasteKurz(Aktion::WellenRisiko);
                const bool zeigeTaste = !angenommen && !selbstGestimmt;
                const float kappeB = zeigeTaste ? (std::max(textBreite(tasteStr, gt * 1.04f) + 0.78f * gt, 1.48f * gt) + 10.0f * m) : 0.0f;
                const float ctaPadX = 14.0f * m;
                const float ctaInhaltB = kappeB + textBreite(aktionText, gt);
                const float ctaB = std::max(ctaInhaltB + ctaPadX * 2.0f, (benoetigt > 1 ? 185.0f : 140.0f) * m);

                const float belSymH = std::round(15.0f * m);
                const float belSymB = sym.breite("xp", belSymH) + 5.0f * m;
                const float infoZeileB = textBreite(rInfo, g2) + 16.0f * m + belSymB + textBreite(belLabel, gBel);
                const float linksB = std::max(textBreite(zeile1, g1), infoZeileB);
                const float medGroesse = std::round(46.0f * m);
                const float padX = 18.0f * m;
                const float trennerGap = 24.0f * m;
                const float boxB = std::min(static_cast<float>(breite) - 72.0f * m,
                                            padX * 2.0f + 6.0f * m + medGroesse + 14.0f * m + linksB + trennerGap + ctaB);
                const float boxH = std::round((benoetigt > 1 ? 86.0f : 78.0f) * m);
                const float bx = mx - 0.5f * boxB;
                const float by = oben + 8.0f * m;

                // Sanft pulsierender Außen-Schein (Amber/Gold im Angebot, Smaragd nach Annahme).
                const float scheinA = angenommen ? (0.14f + 0.06f * puls) : (0.18f + 0.16f * puls);
                const float scheinB = angenommen ? (0.07f + 0.03f * puls) : (0.08f + 0.09f * puls);
                zeichneRundRechteckAA(Rectangle{bx - 6.0f * m, by - 6.0f * m, boxB + 12.0f * m, boxH + 12.0f * m},
                                      0.20f, 0.0f, mitDeckkraft(kante, scheinB), BLANK);
                zeichneRundRechteckAA(Rectangle{bx - 2.5f * m, by - 2.5f * m, boxB + 5.0f * m, boxH + 5.0f * m},
                                      0.17f, 0.0f, mitDeckkraft(kante, scheinA), BLANK);

                // Kontrastreiche taktische Karte mit dezenter Kopf-Tönung und klarem Gold/Smaragd-Rahmen.
                const float rahmenDicke = std::max(1.5f, (angenommen ? 1.8f : (1.8f + 0.7f * puls)) * m);
                const Color rahmenFarbe = angenommen ? mitDeckkraft(smaragd, 0.88f)
                                                     : mitDeckkraft(goldHell, 0.78f + 0.22f * puls);
                zeichneRundRechteckAA(Rectangle{bx, by, boxB, boxH}, 0.14f, rahmenDicke,
                                      Color{11, 15, 22, 236}, rahmenFarbe);
                // Dezente warme Oberkanten-Tönung im Inneren der Karte.
                DrawRectangleRec(Rectangle{bx + 5.0f * m, by + rahmenDicke, boxB - 10.0f * m, boxH * 0.44f},
                                 mitDeckkraft(kante, angenommen ? 0.09f : (0.11f + 0.05f * puls)));
                // Markante linke Akzent-Leiste.
                DrawRectangleRec(Rectangle{bx + 1.0f, by + 5.0f * m, std::max(4.0f, 5.0f * m), boxH - 10.0f * m}, kante);

                // Linkes Symbol-Medaillon.
                const float medX = bx + padX + 4.0f * m;
                const float medY = by + 0.5f * (boxH - medGroesse);
                zeichneRundRechteckAA(Rectangle{medX, medY, medGroesse, medGroesse}, 0.24f, std::max(1.0f, 1.4f * m),
                                      mitDeckkraft(kante, angenommen ? 0.18f : (0.16f + 0.09f * puls)),
                                      mitDeckkraft(kante, 0.65f));
                const float symH = std::round(28.0f * m);
                const char* iconName = angenommen ? "haken" : "warnung";
                const float symW = sym.breite(iconName, symH);
                sym.zeichneMitSchatten(iconName, medX + 0.5f * (medGroesse - symW), medY + 0.5f * (medGroesse - symH),
                                       symH, angenommen ? smaragd : goldHell);

                // Titel, Risiko-Info und hervorgehobene Belohnung.
                const float tx = medX + medGroesse + 14.0f * m;
                const float textOben = by + (benoetigt > 1 ? 15.0f : 13.0f) * m;
                textKontur(zeile1, tx, textOben, g1, angenommen ? smaragd : goldHell);

                const float zeile2Y = textOben + g1 + 9.0f * m;
                text(rInfo, tx, zeile2Y, g2, mitDeckkraft(WEISS, 0.92f));
                const float belX = tx + textBreite(rInfo, g2) + 12.0f * m;
                const float belPillB = belSymB + textBreite(belLabel, gBel) + 14.0f * m;
                const float belPillH = std::round(gBel + 8.0f * m);
                if (belX + belPillB < bx + boxB - padX - ctaB - 8.0f * m) {
                    zeichneRundRechteckAA(Rectangle{belX, zeile2Y - 4.0f * m, belPillB, belPillH}, 0.30f,
                                          std::max(1.0f, m), mitDeckkraft(gold, 0.15f), mitDeckkraft(gold, 0.45f));
                    sym.zeichneMitSchatten("xp", belX + 7.0f * m, zeile2Y - 4.0f * m + 0.5f * (belPillH - belSymH),
                                           belSymH, goldHell);
                    text(belLabel, belX + 7.0f * m + belSymB, zeile2Y, gBel, goldHell);
                } else {
                    text("·  " + belLabel, belX - 4.0f * m, zeile2Y, gBel, goldHell);
                }

                // Rechte Aktions-Box: prominenter [H]-Knopf + Koop-Stimmensegmente.
                const float ctaX = bx + boxB - padX - ctaB;
                const float ctaH = std::round((benoetigt > 1 ? 42.0f : 44.0f) * m);
                const float ctaY = by + (benoetigt > 1 ? 11.0f * m : 0.5f * (boxH - ctaH));
                const Color ctaRahmen = (angenommen || selbstGestimmt) ? mitDeckkraft(smaragd, 0.80f)
                                                                       : mitDeckkraft(goldHell, 0.85f + 0.15f * puls);
                const Color ctaFuellung = (angenommen || selbstGestimmt)
                                              ? mitDeckkraft(smaragd, 0.16f)
                                              : mitDeckkraft(gold, 0.18f + 0.10f * puls);
                zeichneRundRechteckAA(Rectangle{ctaX, ctaY, ctaB, ctaH}, 0.22f, std::max(1.3f, 1.6f * m),
                                      ctaFuellung, ctaRahmen);

                const float inhaltX = ctaX + 0.5f * (ctaB - ctaInhaltB);
                if (zeigeTaste) {
                    const float kb = std::max(textBreite(tasteStr, gt * 1.04f) + 0.78f * gt, 1.48f * gt);
                    const float kh = std::round(1.34f * gt);
                    const Rectangle kr{std::round(inhaltX), std::round(ctaY + 0.5f * (ctaH - kh)), std::round(kb), kh};
                    zeichneRundRechteckAA(kr, 0.28f, std::max(1.4f, 1.6f * m),
                                          Color{24, 19, 8, 240}, goldHell);
                    const float tbb = textBreite(tasteStr, gt * 1.04f);
                    DrawTextEx(waehleSchrift(gt * 1.04f), tasteStr.c_str(),
                               Vector2{kr.x + 0.5f * (kr.width - tbb), kr.y + 0.12f * gt},
                               gt * 1.04f, 0.0f, goldHell);
                    textKontur(aktionText, inhaltX + kappeB, ctaY + 0.5f * (ctaH - gt), gt, WEISS);
                } else {
                    textKontur(aktionText, inhaltX, ctaY + 0.5f * (ctaH - gt), gt, smaragd);
                }

                // Koop-Abstimmungs-Segmente (z. B. 0/2, 1/3, 2/4) sauber unter der Aktions-Box.
                if (benoetigt > 1) {
                    const float segGap = 5.0f * m;
                    const float segH = std::round(8.0f * m);
                    const float segY = ctaY + ctaH + 8.0f * m;
                    const float segB = (ctaB - segGap * static_cast<float>(benoetigt - 1)) / static_cast<float>(benoetigt);
                    for (int i = 0; i < benoetigt; ++i) {
                        const bool voll = i < stimmen;
                        const Rectangle sr{ctaX + static_cast<float>(i) * (segB + segGap), segY, segB, segH};
                        const Color sFuell = voll ? (angenommen ? smaragd : gold) : Color{255, 255, 255, 26};
                        const Color sRand = voll ? (angenommen ? mitDeckkraft(smaragd, 0.95f) : goldHell)
                                                 : Color{255, 255, 255, 70};
                        zeichneRundRechteckAA(sr, 0.45f, std::max(1.0f, m), sFuell, sRand);
                    }
                }
                oben = by + boxH + 8.0f * m;
            } else if (wz.phase == WellenPhase::Kampf && wz.risikoAktiv != WellenRisiko::Keins && !s.tot) {
                std::string rName, rInfo, rBel, rKurz;
                risikoInfos(wz.risikoAktiv, rName, rInfo, rBel, rKurz);
                const std::string pillText = Tf("wellen_risiko.aktiv_kurz", "RISIKO AKTIV: {0}  ·  {1}", {rName, rKurz});
                const Color gold = Color{255, 196, 56, 255};
                const Color goldHell = Color{255, 224, 118, 255};
                const float pg = 0.86f * klein;
                const float psh = std::round(1.10f * pg);
                const float padX = 14.0f * m;
                const float pb = padX * 2.0f + 4.0f * m + sym.breite("warnung", psh) + 8.0f * m + textBreite(pillText, pg);
                const float ph = std::round(30.0f * m);
                const float px = mx - 0.5f * pb;
                const float py = oben + 4.0f * m;
                zeichneRundRechteckAA(Rectangle{px, py, pb, ph}, 0.24f, std::max(1.2f, 1.3f * m),
                                      Color{14, 18, 26, 222}, mitDeckkraft(gold, 0.78f));
                DrawRectangleRec(Rectangle{px + 1.0f, py + 4.0f * m, std::max(3.0f, 3.5f * m), ph - 8.0f * m}, gold);
                float sx = px + padX + 3.0f * m;
                sx += sym.zeichneMitSchatten("warnung", sx, py + 0.5f * (ph - psh), psh, goldHell) + 8.0f * m;
                textKontur(pillText, sx, py + 0.5f * (ph - pg), pg, goldHell);
                oben = py + ph + 5.0f * m;
            }
        }
        obenBelegtBis_ = oben;

        // Große Ansage zu Beginn einer Welle: Der Titel schnellt herein, ein Akzentstrich wächst darunter.
        // In einer Kommandant-VEX-Endboss-Welle übernimmt die eigene Boss-Ankündigung (kein Überlappen).
        if (wz.phase == WellenPhase::Kampf && wz.seitWellenStart < 3.6f && !z.vex.aktiv) {
            const float t = wz.seitWellenStart;
            const float deck = sanft(t / 0.18f) * (1.0f - sanft((t - 2.9f) / 0.7f));
            const float pop = 1.0f + 0.9f * (1.0f - sanft(t / 0.28f));
            const std::string gross1 = Tw("WELLE ") + std::to_string(wz.welle);
            const float g = 1.35f * gross * pop;
            const float y = 0.22f * static_cast<float>(hoehe);
            textKontur(gross1, mx - 0.5f * textBreite(gross1, g), y - 0.5f * (g - 1.35f * gross), g, mitDeckkraft(WEISS, deck));
            const float strich = 0.5f * textBreite(gross1, 1.35f * gross) * sanft((t - 0.1f) / 0.45f);
            const float sy = y + 1.35f * gross + 4.0f * m;
            DrawRectangleRec(Rectangle{mx - strich, sy, 2.0f * strich, std::max(3.0f, 5.0f * m)}, mitDeckkraft(AKZENT, deck));
            std::string zeile = std::string(Tw("Die ")) + Tw(GEGNER_FRAKTION) + Tw(" greift an");
            if (wz.tor >= 0) zeile += std::string("  ·  ") + Tw(torName(wz.tor));
            const float zdeck = deck * sanft((t - 0.35f) / 0.3f);
            textKontur(zeile, mx - 0.5f * textBreite(zeile, mittel), sy + 16.0f * m, mittel, mitDeckkraft(WEISS, zdeck));
        }
        // Countdown vor der nächsten Welle: die letzten fünf Sekunden groß in der Mitte, jede Zahl springt herein.
        if (!wz.pausiert && (wz.phase == WellenPhase::Vorbereitung || wz.phase == WellenPhase::Pause) && wz.rest > 0.0f && wz.rest <= 5.0f && !s.tot) {
            const float bruch = static_cast<float>(rest) - wz.rest; // 0 direkt nach dem Wechsel der Zahl, wächst bis 1
            const float pop = 1.0f + 0.55f * (1.0f - sanft(bruch / 0.22f));
            const float deck = 1.0f - 0.55f * sanft((bruch - 0.55f) / 0.45f);
            const std::string zahl = std::to_string(rest);
            const float g = 1.9f * gross * pop;
            const float y = 0.20f * static_cast<float>(hoehe);
            const std::string kopf = Tw("Welle ") + std::to_string(wz.welle + 1) + Tw(" in");
            textKontur(kopf, mx - 0.5f * textBreite(kopf, mittel), y, mittel, mitDeckkraft(WEISS, 0.9f));
            textKontur(zahl, mx - 0.5f * textBreite(zahl, g), y + mittel + 6.0f * m - 0.5f * (g - 1.9f * gross), g,
                       mitDeckkraft(rest <= 3 ? GELB : WEISS, deck));
        }
        // Zwischenziel alle 5 Wellen.
        if (wz.seitZwischenziel < 4.0f) {
            const float deckkraft = sanft(wz.seitZwischenziel / 0.3f) * (1.0f - sanft((wz.seitZwischenziel - 3.3f) / 0.7f));
            const float pop = 1.0f + 0.4f * (1.0f - sanft(wz.seitZwischenziel / 0.2f));
            const std::string gross1 = Tw("Zwischenziel erreicht!");
            const std::string zeile = "+" + std::to_string(wz.zwischenzielXp) + Tw(" Bonus-XP");
            const float g = gross * pop;
            const float y = 0.30f * static_cast<float>(hoehe);
            textKontur(gross1, mx - 0.5f * textBreite(gross1, g), y - 0.5f * (g - gross), g, mitDeckkraft(GELB, deckkraft));
            textKontur(zeile, mx - 0.5f * textBreite(zeile, mittel), y + gross + 6.0f * m, mittel, mitDeckkraft(GELB, deckkraft));
        }
    }

    // --- Punktestand oben rechts: XP, Kills, Kopfschüsse als Symbol mit Zahl (im Hardcore ausgeblendet) ---
    if (!hc) {
        const float sh = std::round(1.05f * klein);
        float x = static_cast<float>(breite) - rand;
        auto posten = [&](const char* name, const std::string& wert, Color farbe) {
            x -= textBreite(wert, klein);
            text(wert, x, rand, klein, farbe);
            x -= sym.breite(name, sh) + 6.0f * m;
            sym.zeichneMitSchatten(name, x, rand + 0.5f * (klein - sh), sh, farbe);
            x -= 22.0f * m;
        };
        if (zusatz.koopAktiv) {
            if (zusatz.allesFrei) {
                const std::string frei = Tw("Alles frei");
                x -= textBreite(frei, 0.85f * klein);
                text(frei, x, rand + 0.08f * klein, 0.85f * klein, GELB);
                x -= 22.0f * m;
            }
            posten("ping", std::to_string(zusatz.pingMs) + " ms", mitDeckkraft(WEISS, 0.8f));
        }
        posten("kopfschuss", std::to_string(a.kopfschuesse), GELB);
        posten("kill", std::to_string(a.kills), WEISS);
        posten("xp", std::to_string(a.xpGesamt), Color{150, 205, 255, 255});
    }

    // --- Kill-Feed oben rechts (M5a; seit M5d mit Symbolen statt Text): Waffe, Kopfschuss, „durch die Wand“, Gegner ---
    if (!e || e->killFeedAn) {
        float y = rand + klein + 16.0f * m;
        const float rechts = static_cast<float>(breite) - rand;
        const float zh = std::round(1.5f * klein);          // Höhe einer Zeile
        const float wh = std::round(0.92f * klein);         // Waffen sind breit: etwas niedriger
        const float ih = std::round(1.08f * klein);
        for (const KillMeldung& k : a.killFeed) {
            const float ein = sanft(k.alter / 0.12f);
            const float deck = ein * (1.0f - sanft((k.alter - 4.4f) / 0.6f));
            if (deck <= 0.01f) continue;
            const std::string spieler =
                k.spielerName.empty()
                    ? std::string()
                    : (k.vorlageName.empty() ? (k.spielerName + "  ") : (k.spielerName + " + " + k.vorlageName + "  "));
            const std::string gegner = gegnerName(k.gegner, k.puppe);
            const bool istBoss = !k.puppe && istBossGegner(k.gegner);
            const std::string bossTag = istBoss ? T("bosse.boss_tag", "BOSS") : std::string();
            const float bossTagG = std::max(11.0f, std::round(0.68f * klein));
            const float bossTagB = istBoss ? (textBreite(bossTag, bossTagG) + 10.0f * m) : 0.0f;
            const char* quelle = quellenSymbol(k);
            const bool waffe = k.quelle == KillQuelle::Waffe;
            const float qh = waffe ? wh : ih;
            const float luecke = 9.0f * m;
            float gesamt = (spieler.empty() ? 0.0f : textBreite(spieler, klein)) + sym.breite(quelle, qh) + luecke;
            if (k.kopf) gesamt += ih + luecke;
            if (k.durchWand) gesamt += ih + luecke;
            if (istBoss) gesamt += bossTagB + 6.0f * m;
            gesamt += sym.breite(gegnerSymbol(k.gegner, k.puppe), ih) + 6.0f * m + textBreite(gegner, klein);
            const Color bossAkzent = gegnerAkzentFarbe(k.gegner);
            float x = rechts - gesamt + (1.0f - ein) * 40.0f * m;
            DrawRectangleRec(Rectangle{x - 10.0f * m, y, gesamt + 20.0f * m, zh},
                             mitDeckkraft(istBoss ? Color{18, 16, 22, 175} : Color{10, 14, 19, 135}, deck));
            DrawRectangleRec(Rectangle{x - 10.0f * m, y, std::max(2.0f, (istBoss ? 3.5f : 3.0f) * m), zh},
                             mitDeckkraft(k.kopf ? GELB : (istBoss ? bossAkzent : WEISS), 0.9f * deck));
            const float ty = y + 0.5f * (zh - klein);
            if (!spieler.empty()) {
                text(spieler, x, ty, klein, mitDeckkraft(Color{110, 215, 255, 255}, deck));
                x += textBreite(spieler, klein);
            }
            x += sym.zeichne(quelle, x, y + 0.5f * (zh - qh), qh, mitDeckkraft(WEISS, deck)) + luecke;
            if (k.kopf) x += sym.zeichne("kopfschuss", x, y + 0.5f * (zh - ih), ih, mitDeckkraft(GELB, deck)) + luecke;
            if (k.durchWand) x += sym.zeichne("wandkill", x, y + 0.5f * (zh - ih), ih, mitDeckkraft(PANZERFARBE, deck)) + luecke;
            const Color gf = mitDeckkraft(bossAkzent, deck);
            if (istBoss) {
                const float pillH = bossTagG + 4.0f * m;
                const float pillY = y + 0.5f * (zh - pillH);
                DrawRectangleRec(Rectangle{x, pillY, bossTagB, pillH}, mitDeckkraft(bossAkzent, 0.22f * deck));
                DrawRectangleLinesEx(Rectangle{x, pillY, bossTagB, pillH}, 1.0f, mitDeckkraft(bossAkzent, 0.85f * deck));
                text(bossTag, x + 5.0f * m, pillY + 2.0f * m, bossTagG, gf);
                x += bossTagB + 6.0f * m;
            }
            x += sym.zeichne(gegnerSymbol(k.gegner, k.puppe), x, y + 0.5f * (zh - ih), ih, gf) + 6.0f * m;
            text(gegner, x, ty, klein, gf);
            y += zh + 6.0f * m;
        }
    }

    // --- Koop-Anzeigen (M6-Einschub): Mitspieler-Namen in der Welt, Team-Status, Aufheben & Am-Boden ---
    if (zusatz.koopAktiv) {
        const float seitenverh = static_cast<float>(breite) / std::max(static_cast<float>(hoehe), 1.0f);
        // 1. 3D-projizierte Marken über Mitspielern
        for (const MitspielerZustand& mp : z.mitspieler) {
            if (!mp.aktiv || mp.ausgeblutet || mp.tot) continue;
            if (zuschauerZiel && zusatz.zuschauerFirstPerson && mp.platz == zuschauerZiel->platz) continue;
            const Vec3 kopfOrt = mp.ort + Vec3{0.0f, mp.amBodenLiegt ? 1.25f : 2.08f, 0.0f};
            float px = 0.0f, py = 0.0f;
            if (!projiziere(kamera, seitenverh, kopfOrt, &px, &py)) continue;
            const float sx = px * static_cast<float>(breite);
            const float sy = py * static_cast<float>(hoehe);
            if (sx < -120.0f || sx > breite + 120.0f || sy < -60.0f || sy > hoehe + 60.0f) continue;

            const float entf = laenge(mp.ort - s.ort);
            if (mp.amBodenLiegt) {
                const float puls = 0.70f + 0.30f * std::sin(static_cast<float>(spielzeit) * 10.0f);
                const std::string titel = Tw("[E] AUFHEBEN  ") + mp.name + "  (" +
                                          std::to_string(static_cast<int>(std::ceil(std::max(mp.ausblutRest, 0.0f)))) + "s, " +
                                          std::to_string(static_cast<int>(std::lround(entf))) + "m)";
                const float tw = textBreite(titel, klein);
                DrawRectangleRec(Rectangle{sx - 0.5f * tw - 8.0f * m, sy - klein - 6.0f * m, tw + 16.0f * m, klein + 12.0f * m},
                                 mitDeckkraft(Color{150, 28, 20, 225}, puls));
                text(titel, sx - 0.5f * tw, sy - klein, klein, mitDeckkraft(GELB, puls));
                if (mp.aufhebeFortschritt > 0.01f) {
                    const float bw = 120.0f * m, bh = 7.0f * m;
                    DrawRectangleRec(Rectangle{sx - 0.5f * bw, sy + 6.0f * m, bw, bh}, SCHATTEN);
                    DrawRectangleRec(Rectangle{sx - 0.5f * bw, sy + 6.0f * m, bw * mp.aufhebeFortschritt, bh}, Color{80, 215, 255, 255});
                }
            } else {
                const float g = klein * 0.88f;
                const float tw = textBreite(mp.name, g);
                const float bw = 56.0f * m, bh = 4.5f * m;
                const float hpAnt = std::clamp(mp.gesundheit / std::max(mp.gesundheitMax, 1.0f), 0.0f, 1.0f);
                const float hpY = sy - 5.0f * m;
                DrawRectangleRec(Rectangle{sx - 0.5f * bw - 1.0f, hpY - 1.0f, bw + 2.0f, bh + 2.0f}, Color{0, 0, 0, 150});
                DrawRectangleRec(Rectangle{sx - 0.5f * bw, hpY, bw * hpAnt, bh}, Color{110, 235, 130, 235});
                float oberkanteY = hpY;
                if (mp.panzerungMax > 0.0f) {
                    const int platten = std::clamp(static_cast<int>(std::lround(mp.panzerungMax / punkteProPlatte)), 1, 5);
                    const float proPlatte = mp.panzerungMax / static_cast<float>(platten);
                    const float gap = 2.5f * m;
                    const float ph = 3.2f * m;
                    const float pb = (bw - gap * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                    const float py = hpY - ph - 3.0f * m;
                    for (int i = 0; i < platten; ++i) {
                        const float px = sx - 0.5f * bw + static_cast<float>(i) * (pb + gap);
                        const float voll = std::clamp((mp.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                        DrawRectangleRec(Rectangle{px - 0.8f, py - 0.8f, pb + 1.6f, ph + 1.6f}, Color{0, 0, 0, 145});
                        if (voll > 0.005f) {
                            DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, mitDeckkraft(PANZERFARBE, 0.92f));
                        }
                    }
                    oberkanteY = py;
                }
                text(mp.name, sx - 0.5f * tw, oberkanteY - g - 4.0f * m, g, Color{125, 220, 255, 235});
            }
        }

        // 2. Team-Status oben links: bis 4 Spieler (<= 3 Mitspieler) volle Karten wie bisher;
        //    ab 5+ Spielern (4..5 Mitspieler) schlanke 1-Zeilen-Karten, ab 7+ Spielern (>= 6 Mitspieler) in 2 Spalten.
        if (!z.mitspieler.empty()) {
            std::vector<const MitspielerZustand*> aktivListe;
            aktivListe.reserve(z.mitspieler.size());
            for (const MitspielerZustand& mp : z.mitspieler) {
                if (mp.aktiv) aktivListe.push_back(&mp);
            }
            const int anzMit = static_cast<int>(aktivListe.size());
            if (anzMit > 0 && anzMit <= 3) {
                float ty = rand;
                const float boxB = 256.0f * m, boxH = 54.0f * m;
                for (const MitspielerZustand* mpPtr : aktivListe) {
                    const MitspielerZustand& mp = *mpPtr;
                    const bool zusch = mp.ausgeblutet || mp.tot;
                    const bool beobachtet = zuschauerZiel && mp.platz == zuschauerZiel->platz;
                    const Color hinter = mp.amBodenLiegt ? Color{95, 22, 18, 188} : Color{12, 18, 26, 178};
                    const Color akzentLeiste = mp.amBodenLiegt ? Color{255, 110, 70, 240}
                                                               : (zusch ? Color{140, 148, 160, 150}
                                                                        : (beobachtet ? Color{255, 200, 105, 240} : Color{110, 200, 255, 220}));
                    DrawRectangleRec(Rectangle{rand, ty, boxB, boxH}, hinter);
                    DrawRectangleRec(Rectangle{rand, ty, std::max(2.5f, 3.0f * m), boxH}, akzentLeiste);
                    DrawRectangleLinesEx(Rectangle{rand, ty, boxB, boxH}, beobachtet ? 1.5f : 1.0f,
                                         beobachtet ? Color{255, 200, 105, 185} : Color{255, 255, 255, 26});

                    const float textX = rand + 10.0f * m;
                    const float nameG = klein * 0.84f;
                    const std::string zeile = mp.name + "  (" + std::to_string(mp.kills) + " K)";
                    text(zeile, textX, ty + 5.0f * m, nameG, Color{168, 228, 255, 255});

                    if (!mp.amBodenLiegt && !zusch) {
                        float rx = rand + boxB - 8.0f * m;
                        if (mp.panzerungMax > 0.0f) {
                            const float eg = klein * 0.72f;
                            const float eh = std::round(13.5f * m);
                            const std::string ersStr = std::to_string(std::max(mp.ersatzPlatten, 0));
                            const Color ersFarbe = mp.ersatzPlatten > 0 ? PANZERFARBE : mitDeckkraft(WEISS, 0.36f);
                            rx -= textBreite(ersStr, eg);
                            text(ersStr, rx, ty + 6.5f * m, eg, ersFarbe);
                            rx -= sym.breite("platte", eh) + 3.0f * m;
                            sym.zeichneMitSchatten("platte", rx, ty + 5.5f * m, eh, ersFarbe);
                            rx -= 8.0f * m;
                        }
                        if (mp.aufhebSchutzRest > 0.01f) {
                            const float shS = std::round(14.0f * m);
                            sym.zeichneMitSchatten("platte", rx - shS, ty + 5.0f * m, shS, Color{160, 240, 255, 255});
                        }
                    }

                    if (mp.amBodenLiegt) {
                        const std::string st = Tw("AM BODEN! ") + std::to_string(static_cast<int>(std::ceil(mp.ausblutRest))) + "s";
                        text(st, textX, ty + 28.0f * m, klein * 0.80f, Color{255, 195, 75, 255});
                    } else if (zusch) {
                        text(Tw("Zuschauer (naechste Welle)"), textX, ty + 28.0f * m, klein * 0.76f, Color{210, 165, 165, 220});
                    } else {
                        const float bw = boxB - 18.0f * m;
                        if (mp.panzerungMax > 0.0f) {
                            const int platten = std::clamp(static_cast<int>(std::lround(mp.panzerungMax / punkteProPlatte)), 1, 5);
                            const float proPlatte = mp.panzerungMax / static_cast<float>(platten);
                            const float gap = 4.0f * m;
                            const float ph = 7.0f * m;
                            const float pb = (bw - gap * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                            const float py = ty + 27.5f * m;
                            for (int i = 0; i < platten; ++i) {
                                const float px = textX + static_cast<float>(i) * (pb + gap);
                                const float voll = std::clamp((mp.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                                DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{5, 9, 14, 190});
                                if (voll > 0.005f) {
                                    DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, PANZERFARBE);
                                    DrawRectangleRec(Rectangle{px, py, pb * voll, std::max(1.0f, 1.5f * m)},
                                                     Color{198, 236, 255, 155});
                                }
                                DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f,
                                                     voll > 0.005f ? Color{150, 220, 255, 140} : Color{110, 200, 255, 58});
                            }
                        }
                        const float bh = 6.0f * m;
                        const float hy = ty + 39.0f * m;
                        const float hpAnt = std::clamp(mp.gesundheit / std::max(mp.gesundheitMax, 1.0f), 0.0f, 1.0f);
                        const Color hpFarbe = hpAnt > 0.5f ? Color{110, 235, 130, 240}
                                                           : (hpAnt > 0.25f ? GELB : ROT);
                        DrawRectangleRec(Rectangle{textX, hy, bw, bh}, Color{0, 0, 0, 165});
                        DrawRectangleRec(Rectangle{textX, hy, bw * hpAnt, bh}, hpFarbe);
                    }
                    ty += boxH + 6.0f * m;
                }
                belegeObenLinksBis(ty + 6.0f * m);
            } else if (anzMit >= 4) {
                // Kompakt-Modus: 4..5 Mitspieler (5..6 Spieler) = 1 Spalte; 6..9 Mitspieler (7..10 Spieler) = 2 Spalten.
                const int spalten = anzMit >= 6 ? 2 : 1;
                const int zeilenProSpalte = (anzMit + spalten - 1) / spalten;
                const float boxB = (spalten == 2 ? 202.0f : 244.0f) * m;
                const float boxH = 34.0f * m;
                const float spGap = 6.0f * m;
                const float zGap = 4.0f * m;
                for (int idx = 0; idx < anzMit; ++idx) {
                    const MitspielerZustand& mp = *aktivListe[static_cast<std::size_t>(idx)];
                    const int sp = idx / zeilenProSpalte;
                    const int zl = idx % zeilenProSpalte;
                    const float bx = rand + static_cast<float>(sp) * (boxB + spGap);
                    const float by = rand + static_cast<float>(zl) * (boxH + zGap);
                    const bool zusch = mp.ausgeblutet || mp.tot;
                    const bool beobachtet = zuschauerZiel && mp.platz == zuschauerZiel->platz;
                    const Color hinter = mp.amBodenLiegt ? Color{95, 22, 18, 192} : Color{12, 18, 26, 174};
                    const Color akzentLeiste = mp.amBodenLiegt ? Color{255, 110, 70, 245}
                                                               : (zusch ? Color{140, 148, 160, 150}
                                                                        : (beobachtet ? Color{255, 200, 105, 245} : Color{110, 200, 255, 220}));
                    DrawRectangleRec(Rectangle{bx, by, boxB, boxH}, hinter);
                    DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 2.5f * m), boxH}, akzentLeiste);
                    DrawRectangleLinesEx(Rectangle{bx, by, boxB, boxH}, beobachtet ? 1.5f : 1.0f,
                                         beobachtet ? Color{255, 200, 105, 185} : Color{255, 255, 255, 24});

                    const float tx = bx + 8.0f * m;
                    const float nameG = klein * 0.72f;
                    float rx = bx + boxB - 6.0f * m;
                    if (mp.amBodenLiegt) {
                        const std::string st = Tw("BODEN ") + std::to_string(static_cast<int>(std::ceil(mp.ausblutRest))) + "s";
                        rx -= textBreite(st, nameG * 0.92f);
                        text(st, rx, by + 3.5f * m, nameG * 0.92f, Color{255, 195, 75, 255});
                        rx -= 6.0f * m;
                    } else if (zusch) {
                        const std::string st = Tw("ZUSCH.");
                        rx -= textBreite(st, nameG * 0.90f);
                        text(st, rx, by + 3.5f * m, nameG * 0.90f, Color{210, 165, 165, 220});
                        rx -= 6.0f * m;
                    } else if (mp.panzerungMax > 0.0f) {
                        const float eg = klein * 0.64f;
                        const float eh = std::round(11.0f * m);
                        const std::string ersStr = std::to_string(std::max(mp.ersatzPlatten, 0));
                        const Color ersFarbe = mp.ersatzPlatten > 0 ? PANZERFARBE : mitDeckkraft(WEISS, 0.36f);
                        rx -= textBreite(ersStr, eg);
                        text(ersStr, rx, by + 4.0f * m, eg, ersFarbe);
                        rx -= sym.breite("platte", eh) + 2.0f * m;
                        sym.zeichneMitSchatten("platte", rx, by + 3.5f * m, eh, ersFarbe);
                        rx -= 6.0f * m;
                    }
                    // Name links sauber kürzen, damit er nie in Status/Platten läuft.
                    std::string kurzName = mp.name;
                    const float maxNameB = std::max(rx - tx - 4.0f * m, 24.0f * m);
                    const std::string killZusatz = " (" + std::to_string(mp.kills) + ")";
                    if (textBreite(kurzName + killZusatz, nameG) <= maxNameB) {
                        kurzName += killZusatz;
                    } else {
                        while (kurzName.size() > 3 && textBreite(kurzName + "…", nameG) > maxNameB) kurzName.pop_back();
                        if (kurzName != mp.name) kurzName += "…";
                    }
                    text(kurzName, tx, by + 3.0f * m, nameG, Color{168, 228, 255, 255});

                    // Schlanke Panzerplatten- & HP-Leisten in der unteren Hälfte.
                    const float bw = boxB - 14.0f * m;
                    if (!mp.amBodenLiegt && !zusch) {
                        if (mp.panzerungMax > 0.0f) {
                            const int platten = std::clamp(static_cast<int>(std::lround(mp.panzerungMax / punkteProPlatte)), 1, 5);
                            const float proPlatte = mp.panzerungMax / static_cast<float>(platten);
                            const float gap = 2.5f * m;
                            const float ph = 4.0f * m;
                            const float pb = (bw - gap * static_cast<float>(platten - 1)) / static_cast<float>(platten);
                            const float py = by + 19.5f * m;
                            for (int i = 0; i < platten; ++i) {
                                const float px = tx + static_cast<float>(i) * (pb + gap);
                                const float voll = std::clamp((mp.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                                DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{5, 9, 14, 190});
                                if (voll > 0.005f) DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, PANZERFARBE);
                            }
                        }
                        const float bh = 4.0f * m;
                        const float hy = by + 26.0f * m;
                        const float hpAnt = std::clamp(mp.gesundheit / std::max(mp.gesundheitMax, 1.0f), 0.0f, 1.0f);
                        const Color hpFarbe = hpAnt > 0.5f ? Color{110, 235, 130, 240}
                                                           : (hpAnt > 0.25f ? GELB : ROT);
                        DrawRectangleRec(Rectangle{tx, hy, bw, bh}, Color{0, 0, 0, 165});
                        DrawRectangleRec(Rectangle{tx, hy, bw * hpAnt, bh}, hpFarbe);
                    } else if (mp.amBodenLiegt) {
                        const float bh = 5.0f * m;
                        const float hy = by + 23.0f * m;
                        const float ant = std::clamp(mp.ausblutRest / KOOP_AUSBLUT_DAUER, 0.0f, 1.0f);
                        DrawRectangleRec(Rectangle{tx, hy, bw, bh}, Color{0, 0, 0, 175});
                        DrawRectangleRec(Rectangle{tx, hy, bw * ant, bh}, Color{255, 115, 65, 240});
                    }
                }
                const float gesamtUnten = rand + static_cast<float>(zeilenProSpalte) * (boxH + zGap) + 6.0f * m;
                belegeObenLinksBis(gesamtUnten);
            }
        }

        // 3. Eigene Koop-Hinweise in der Mitte (Aufheben / Am Boden / Zuschauer)
        if (hs.hebeAufAnteil > 0.01f && !hs.tot) {
            const float bw = 260.0f * m, bh = 12.0f * m, bx = mx - 0.5f * bw, by = my + 105.0f * m;
            DrawRectangleRec(Rectangle{bx - 2.0f, by - 2.0f, bw + 4.0f, bh + 4.0f}, SCHATTEN);
            DrawRectangleRec(Rectangle{bx, by, bw * hs.hebeAufAnteil, bh}, Color{90, 220, 255, 255});
            const std::string t = Tw("Hebe Mitspieler auf ...");
            text(t, mx - 0.5f * textBreite(t, klein), by + 18.0f * m, klein, Color{150, 235, 255, 255});
        } else if (!zuschauerHud && s.kannAufheben && !s.amBodenLiegt && !s.ausgeblutet && !s.tot) {
            const std::string t = Tw("[E] gedrückt halten — Mitspieler aufheben");
            const float tw = textBreite(t, mittel * 0.82f);
            DrawRectangleRec(Rectangle{mx - 0.5f * tw - 12.0f * m, my + 95.0f * m, tw + 24.0f * m, mittel + 8.0f * m},
                             Color{10, 25, 40, 180});
            text(t, mx - 0.5f * tw, my + 100.0f * m, mittel * 0.82f, GELB);
        }

        if (s.amBodenLiegt && wz.phase != WellenPhase::Ende) {
            DrawRectangle(0, 0, breite, hoehe, Color{90, 10, 10, 75});
            const std::string oben = s.aufhebeFortschritt > 0.01f ? Tw("WIRST AUFGEHOBEN ...") : Tw("AM BODEN!");
            const std::string unten =
                s.aufhebeFortschritt > 0.01f
                    ? Tw("Halte durch!")
                    : (Tw("Verblutet in ") + std::to_string(static_cast<int>(std::ceil(std::max(s.ausblutRest, 0.0f)))) +
                       Tw(" s  —  Mitspieler kann dich mit [E] aufheben"));
            text(oben, mx - 0.5f * textBreite(oben, gross), 0.24f * static_cast<float>(hoehe), gross,
                 s.aufhebeFortschritt > 0.01f ? Color{110, 230, 255, 255} : ROT);
            text(unten, mx - 0.5f * textBreite(unten, mittel * 0.8f), 0.24f * static_cast<float>(hoehe) + gross + 8.0f * m,
                 mittel * 0.8f, WEISS);
            if (s.aufhebeFortschritt > 0.01f) {
                const float bw = 300.0f * m, bh = 14.0f * m;
                DrawRectangleRec(Rectangle{mx - 0.5f * bw, my + 60.0f * m, bw, bh}, SCHATTEN);
                DrawRectangleRec(Rectangle{mx - 0.5f * bw, my + 60.0f * m, bw * s.aufhebeFortschritt, bh}, Color{90, 225, 255, 255});
            }
        } else if (s.ausgeblutet && wz.phase != WellenPhase::Ende) {
            const std::string ansicht = zusatz.zuschauerFirstPerson ? Tw("1. Person") : Tw("3. Person");
            const std::string oben =
                zuschauerZiel ? (Tw("ZUSCHAUER: ") + zuschauerZiel->name + "  [" + ansicht + "]")
                              : Tw("AUSGEBLUTET (ZUSCHAUER)");
            const std::string unten =
                Tw("Leertaste: Ansicht wechseln  |  Klick: Spieler wechseln  |  Wiedereinstieg nächste Welle");
            const float twOben = textBreite(oben, mittel);
            const float twUnten = textBreite(unten, klein);
            const float boxB = std::max(twOben, twUnten) + 32.0f * m;
            DrawRectangleRec(
                Rectangle{mx - 0.5f * boxB, static_cast<float>(hoehe) - rand - 102.0f * m, boxB, 82.0f * m},
                Color{10, 15, 22, 175});
            text(oben, mx - 0.5f * twOben, static_cast<float>(hoehe) - rand - 94.0f * m, mittel,
                 Color{255, 200, 105, 255});
            text(unten, mx - 0.5f * twUnten, static_cast<float>(hoehe) - rand - 52.0f * m, klein, WEISS);
        }
    }

    // --- Mega-Update (v9): modulare HUD-Erweiterungen (Tracks A, B, C) ---
    if ((!s.tot || zuschauerHud) && wz.phase != WellenPhase::Ende) {
        if (hatVollZuschauer) {
            SpielZustand hudZ = z;
            hudZ.spieler = z.zuschauer.spieler;
            hudZ.waffe = z.zuschauer.waffe;
            hudZ.ruhendeWaffe = z.zuschauer.ruhendeWaffe;
            hudZ.waffenPlaetze = z.zuschauer.waffenPlaetze;
            hudZ.waffenAnzahl = z.zuschauer.waffenAnzahl;
            hudZ.aktiveWaffe = z.zuschauer.aktiveWaffe;
            hudZ.ansicht = z.zuschauer.ansicht;
            AnzeigeZusatz hudZusatz = zusatz;
            hudZusatz.eigenerPlatz = static_cast<std::int8_t>(z.zuschauer.platz);
            hudZusatz.killstreaks = zusatz.zuschauerKillstreaks;
            const HudKontext hudCtx{*this, hudZ, hwWerte, kamera, hudZusatz, breite, hoehe, m, klein, mittel, gross,
                                    spielzeit, schiessstand, wz.hardcore};
            zeichneHudAusruestung(hudCtx);
            zeichneHudEvents(hudCtx);
            zeichneHudVex(hudCtx);
            zeichneHudPing(hudCtx);
            zeichneHudBosse(hudCtx);
            zeichneHudFeldKs(hudCtx); // Grundgerüst 29.11.2026
        } else {
            const HudKontext hudCtx{*this, z, hwWerte, kamera, zusatz, breite, hoehe, m, klein, mittel, gross,
                                    spielzeit, schiessstand, wz.hardcore};
            if (!s.tot) zeichneHudAusruestung(hudCtx);
            zeichneHudEvents(hudCtx);
            zeichneHudVex(hudCtx);
            zeichneHudPing(hudCtx);
            zeichneHudBosse(hudCtx);
            zeichneHudFeldKs(hudCtx); // Grundgerüst 29.11.2026
        }
    }

    // --- Scoreboard bei gedrückter Tab-Taste (Koop & Solo; seit M5d im Stil der Menüs, mit Symbolen) ---
    if (zusatz.scoreboardOffen && wz.phase != WellenPhase::Ende) {
        struct Zeile {
            std::string name;
            std::string status;
            Color statusFarbe;
            int kills = 0, vorlagen = 0, kopf = 0, revives = 0, ping = 0, schaden = 0;
            int waffe = 0, platten = 0, plattenMax = 0, ersatz = 0;
            std::array<std::string, 3> perks;
            bool ich = false;
            Aussehen profil; // Spieler-Profil: Bild und Banner dieser Zeile
        };
        auto statusVon = [&](bool zuschauer, bool amBoden, Zeile& zl) {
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
        };
        std::vector<Zeile> zeilen;
        {
            Zeile ich;
            ich.name = zusatz.eigenerName.empty() ? Tw("Du") : zusatz.eigenerName;
            ich.ich = true;
            ich.kills = a.kills;
            ich.vorlagen = a.vorlagen;
            ich.kopf = a.kopfschuesse;
            ich.revives = a.wiederbelebungen;
            ich.ping = zusatz.pingMs;
            ich.schaden = static_cast<int>(a.schadenSumme + 0.5f);
            ich.waffe = w.klasse;
            ich.plattenMax = static_cast<int>(std::lround(s.panzerungMax / punkteProPlatte));
            ich.platten = static_cast<int>(std::ceil(s.panzerung / punkteProPlatte - 0.01f));
            ich.ersatz = s.ersatzPlatten;
            ich.perks = zusatz.perks;
            ich.profil = zusatz.eigenesProfil;
            statusVon(s.ausgeblutet || s.tot, s.amBodenLiegt, ich);
            zeilen.push_back(std::move(ich));
        }
        if (zusatz.koopAktiv) {
            for (const MitspielerZustand& mp : z.mitspieler) {
                if (!mp.aktiv) continue;
                Zeile mz;
                mz.name = mp.name;
                mz.kills = mp.kills;
                mz.vorlagen = mp.vorlagen;
                mz.kopf = mp.kopfschuesse;
                mz.revives = mp.wiederbelebungen;
                mz.ping = mp.pingMs;
                mz.schaden = mp.schaden;
                mz.waffe = mp.aktiveWaffeKlasse;
                mz.plattenMax = static_cast<int>(std::lround(mp.panzerungMax / punkteProPlatte));
                mz.platten = static_cast<int>(std::ceil(mp.panzerung / punkteProPlatte - 0.01f));
                mz.ersatz = mp.ersatzPlatten;
                if (mp.platz >= 0 && mp.platz < MAX_KOOP_SPIELER) {
                    mz.perks = zusatz.mitspielerPerks[static_cast<std::size_t>(mp.platz)];
                    mz.profil = zusatz.mitspielerProfil[static_cast<std::size_t>(mp.platz)];
                }
                statusVon(mp.ausgeblutet || mp.tot, mp.amBodenLiegt, mz);
                zeilen.push_back(std::move(mz));
            }
        }
        std::stable_sort(zeilen.begin(), zeilen.end(), [](const Zeile& a1, const Zeile& b1) {
            if (a1.kills != b1.kills) return a1.kills > b1.kills;
            return a1.kopf > b1.kopf;
        });

        const bool koop = zusatz.koopAktiv;
        const float tafelB = (koop ? 1220.0f : 980.0f) * m;
        const float zeilenH = (zeilen.size() > 6 ? 38.0f : 46.0f) * m;
        const float kopfH = 108.0f * m;
        const float tafelH = kopfH + static_cast<float>(zeilen.size()) * zeilenH + 24.0f * m;
        const float tx = mx - 0.5f * tafelB;
        const float ty = my - 0.5f * tafelH;

        DrawRectangleRec(Rectangle{tx, ty, tafelB, tafelH}, Color{10, 14, 19, 236});
        DrawRectangleRec(Rectangle{tx, ty, tafelB, std::max(3.0f, 4.0f * m)}, AKZENT);
        DrawRectangleLinesEx(Rectangle{tx, ty, tafelB, tafelH}, std::max(1.0f, m), Color{255, 255, 255, 34});

        const int sek = static_cast<int>(wz.zeit);
        const bool hatRaumCode = koop && !zusatz.raumCode.empty() && zusatz.raumCode != "LOKAL" && zusatz.raumCode != "SOLO";
        const std::string titel = koop ? (hatRaumCode ? (Tw("KOOP  ·  RAUM ") + zusatz.raumCode) : std::string("KOOP"))
                                       : (wz.phase != WellenPhase::Aus ? Tw("WELLEN-MODUS") : Tw("SCHIESSSTAND"));
        text(titel, tx + 24.0f * m, ty + 18.0f * m, mittel, GELB);
        if (hc) {
            const float bx = tx + 24.0f * m + textBreite(titel, mittel) + 16.0f * m;
            const float by = ty + 19.0f * m;
            const float bg = 0.82f * klein;
            const float bsh = std::round(1.05f * bg);
            const std::string hcBadge =
                std::string(T("hardcore.abzeichen", "HARDCORE")) +
                (koop ? (std::string("  ·  ") + T("hardcore.ff_kurz", "FRIENDLY FIRE")) : std::string()) +
                "  ·  " + T("hardcore.xp_bonus", "+200 % XP");
            const float bw = sym.breite("hardcore", bsh) + textBreite(hcBadge, bg) + 22.0f * m;
            const float bh = std::round(bg + 10.0f * m);
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{155, 28, 22, 230});
            DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 3.0f * m), bh}, Color{255, 82, 66, 255});
            const float iconB = sym.zeichne("hardcore", bx + 9.0f * m, by + 0.5f * (bh - bsh), bsh, Color{255, 220, 210, 255});
            text(hcBadge, bx + 9.0f * m + iconB + 6.0f * m, by + 0.5f * (bh - bg), bg, Color{255, 238, 230, 255});
        }
        if (wz.phase != WellenPhase::Aus) {
            // Rechts oben: Welle, Gegner und Zeit als Symbole mit Zahl.
            const float sh = std::round(1.05f * klein);
            float x = tx + tafelB - 24.0f * m;
            auto meta = [&](const char* name, const std::string& wert) {
                x -= textBreite(wert, klein);
                text(wert, x, ty + 24.0f * m, klein, WEISS);
                x -= sym.breite(name, sh) + 7.0f * m;
                sym.zeichne(name, x, ty + 24.0f * m + 0.5f * (klein - sh), sh, mitDeckkraft(WEISS, 0.75f));
                x -= 26.0f * m;
            };
            meta("uhr", TextFormat("%d:%02d", sek / 60, sek % 60));
            meta("gegner_soldat", std::to_string(std::max(wz.uebrig, 0)));
            meta("welle", std::to_string(wz.welle));
        }

        // Spalten: links Name und Status, dann Waffe, Platten, Perks; rechts die Zahlen unter ihren Symbolen.
        const float spName = tx + 24.0f * m;
        const float spStatus = tx + 222.0f * m;
        const float spWaffe = tx + 330.0f * m;
        const float spPlatten = tx + 440.0f * m;
        const float spPerks = tx + 560.0f * m;
        struct Spalte {
            const char* symbol;
            float x;
        };
        std::vector<Spalte> zahlen;
        float zx = tx + tafelB - 54.0f * m;
        auto spalteLinks = [&](const char* symbol, float breiteSp) {
            zahlen.push_back({symbol, zx});
            zx -= breiteSp;
        };
        // Von rechts nach links.
        if (koop) spalteLinks("ping", 86.0f * m);
        spalteLinks(koop ? "explosion" : "xp", 98.0f * m);
        if (koop) spalteLinks("aufheben", 68.0f * m);
        spalteLinks("kopfschuss", 68.0f * m);
        if (koop) spalteLinks("menue_koop", 68.0f * m);
        spalteLinks("kill", 68.0f * m);

        const float hdrY = ty + 70.0f * m;
        const Color KOPF_GRAU{150, 162, 176, 235};
        const float hg = 0.8f * klein;
        text(Tw("SPIELER"), spName, hdrY, hg, KOPF_GRAU);
        text(Tw("WAFFE"), spWaffe, hdrY, hg, KOPF_GRAU);
        text(Tw("PLATTEN"), spPlatten, hdrY, hg, KOPF_GRAU);
        text(Tw("PERKS"), spPerks, hdrY, hg, KOPF_GRAU);
        const float hs = std::round(1.1f * klein);
        for (const Spalte& sp : zahlen) sym.zeichneMitte(sp.symbol, sp.x, hdrY + 0.5f * hg, hs, KOPF_GRAU);
        DrawRectangleRec(Rectangle{tx + 18.0f * m, ty + kopfH - 8.0f * m, tafelB - 36.0f * m, std::max(1.0f, 1.5f * m)}, Color{255, 255, 255, 40});

        float ry = ty + kopfH + 2.0f * m;
        for (const Zeile& zl : zeilen) {
            DrawRectangleRec(Rectangle{tx + 12.0f * m, ry, tafelB - 24.0f * m, zeilenH - 5.0f * m},
                             zl.ich ? mitDeckkraft(AKZENT, 0.16f) : Color{255, 255, 255, 10});
            if (zl.ich) DrawRectangleRec(Rectangle{tx + 12.0f * m, ry, std::max(2.0f, 3.0f * m), zeilenH - 5.0f * m}, AKZENT);
            const float mitteY = ry + 0.5f * (zeilenH - 5.0f * m);
            const float tyZ = mitteY - 0.5f * klein;
            // Spieler-Profil: das Banner blass hinter Name und Status, davor das Profilbild; der Name rückt nach rechts.
            float nameX = spName;
            if (zusatz.profilWerte) {
                const float zh = zeilenH - 5.0f * m;
                const Rectangle bannerR{tx + 12.0f * m, ry, spWaffe - 14.0f * m - (tx + 12.0f * m), zh};
                zeichneProfilBanner(*zusatz.profilWerte, zl.profil.banner, zusatz.profilTexturen, bannerR, 0.42f);
                DrawRectangleGradientH(static_cast<int>(bannerR.x), static_cast<int>(bannerR.y), static_cast<int>(bannerR.width),
                                       static_cast<int>(bannerR.height), Color{10, 14, 19, 120}, Color{10, 14, 19, 235});
                if (zl.ich) DrawRectangleRec(Rectangle{tx + 12.0f * m, ry, std::max(2.0f, 3.0f * m), zh}, AKZENT);
                const float bg = std::round(zh - 6.0f * m);
                zeichneProfilBild(*zusatz.profilWerte, zl.profil.bild, spName - 6.0f * m, ry + 3.0f * m, bg);
                nameX = spName - 6.0f * m + bg + 9.0f * m;
            }
            BeginScissorMode(static_cast<int>(nameX), static_cast<int>(ry), static_cast<int>(std::max(spStatus - 8.0f * m - nameX, 1.0f)),
                             static_cast<int>(zeilenH));
            text(zl.name, nameX, tyZ, klein, zl.ich ? GELB : WEISS);
            EndScissorMode();
            text(zl.status, spStatus, tyZ + 0.08f * klein, 0.85f * klein, zl.statusFarbe);
            const float whh = std::round(19.0f * m);
            sym.zeichne(waffenSymbol(zl.waffe), spWaffe, mitteY - 0.5f * whh, whh, mitDeckkraft(WEISS, 0.92f));
            // Platten: die Stücke der Weste (voll oder leer), dahinter die Ersatzplatten als Zahl.
            const float ph = std::round(20.0f * m);
            float px = spPlatten;
            for (int i = 0; i < std::clamp(zl.plattenMax, 0, 5); ++i) {
                px += sym.zeichne("platte", px, mitteY - 0.5f * ph, ph, i < zl.platten ? PANZERFARBE : mitDeckkraft(WEISS, 0.22f)) + 2.0f * m;
            }
            if (zl.plattenMax > 0) text("+" + std::to_string(zl.ersatz), px + 5.0f * m, tyZ + 0.1f * klein, 0.82f * klein, mitDeckkraft(WEISS, 0.7f));
            // Perks: je Platz ein Symbol (leerer Platz: blasser Punkt).
            const float kh = std::round(24.0f * m);
            float kx = spPerks;
            for (const std::string& perk : zl.perks) {
                if (perk.empty()) {
                    zeichneKreisAA(Vector2{kx + 0.5f * kh, mitteY}, 2.5f * m, mitDeckkraft(WEISS, 0.25f));
                } else {
                    sym.zeichne("perk_" + perk, kx, mitteY - 0.5f * kh, kh, GELB);
                }
                kx += kh + 10.0f * m;
            }
            std::size_t n = 0;
            auto wert = [&](const std::string& t, Color farbe) {
                if (n >= zahlen.size()) return;
                text(t, zahlen[n].x - 0.5f * textBreite(t, klein), tyZ, klein, farbe);
                ++n;
            };
            if (koop) {
                const Color pFarbe = zl.ping < 45 ? Color{120, 235, 145, 255}
                                                  : (zl.ping < 95 ? Color{255, 215, 95, 255} : Color{255, 115, 100, 255});
                wert(std::to_string(zl.ping), pFarbe);
                wert(std::to_string(zl.schaden), mitDeckkraft(WEISS, 0.85f));
                wert(std::to_string(zl.revives), Color{125, 220, 255, 255});
            } else {
                wert(std::to_string(a.xpGesamt), Color{150, 205, 255, 255});
            }
            wert(std::to_string(zl.kopf), GELB);
            if (koop) wert(std::to_string(zl.vorlagen), Color{120, 225, 255, 255});
            wert(std::to_string(zl.kills), WEISS);
            ry += zeilenH;
        }
    }

    // --- Hinweise zur Bedienung (M5d): nicht mehr vier Zeilen zu Rundenbeginn, sondern eine Zeile im passenden
    // Moment, und nur in den ersten Runden (danach kennt man die Tasten; im Menü stehen sie alle).
    if (zusatz.hinweise && !s.tot && !zusatz.scoreboardOffen && !s.moerserZielt) {
        struct Hinweis {
            std::string taste, text;
        };
        std::vector<Hinweis> liste;
        float deck = 1.0f;
        const bool wellen = wz.phase != WellenPhase::Aus;
        if (wellen && s.panzerungMax > 0.0f && s.panzerung < s.panzerungMax - 0.5f && s.ersatzPlatten > 0 && s.plattenAnteil <= 0.0f &&
            wz.phase == WellenPhase::Kampf) {
            liste.push_back({tasteKurz(Aktion::Platte), Tw("Platte einsetzen (halten: mehrere)")});
        } else if (wz.phase == WellenPhase::Vorbereitung && wz.rest > 5.0f) {
            liste.push_back({tasteKurz(Aktion::Werkbank), Tw("Werkbank")});
            liste.push_back({tasteKurz(Aktion::Scoreboard), Tw("Übersicht")});
            liste.push_back({"Esc", Tw("Pause")});
        } else if (wz.phase == WellenPhase::Kampf && wz.welle == 1 && wz.seitWellenStart > 4.0f && wz.seitWellenStart < 16.0f) {
            deck = sanft((wz.seitWellenStart - 4.0f) / 0.5f) * (1.0f - sanft((wz.seitWellenStart - 14.5f) / 1.5f));
            const char* toedlichText = Tw("Splittergranate");
            switch (static_cast<ToedlichArt>(std::clamp(static_cast<int>(s.toedlichArt), 0, TOEDLICH_ANZAHL - 1))) {
            case ToedlichArt::Molotov: toedlichText = Tw("Molotov"); break;
            case ToedlichArt::C4: toedlichText = Tw("C4-Sprengladung"); break;
            case ToedlichArt::Claymore: toedlichText = Tw("Claymore-Mine"); break;
            case ToedlichArt::Splitter: break;
            }
            const char* taktikText = s.taktischArt == GRANATE_STIM
                                         ? Tw("Stim-Spritze")
                                         : (s.taktischArt == GRANATE_RAUCH ? Tw("Rauchgranate") : Tw("Blendgranate"));
            liste.push_back({tasteKurz(Aktion::Granate), toedlichText});
            liste.push_back({tasteKurz(Aktion::Taktisch), taktikText});
            liste.push_back({tasteKurz(Aktion::Messer), Tw("Messer")});
        } else if (wz.phase == WellenPhase::Kampf && wz.welle == 2 && wz.seitWellenStart > 4.0f && wz.seitWellenStart < 14.0f &&
                   (waffe.feuermodi || w.unterlaufArt != 0)) {
            deck = sanft((wz.seitWellenStart - 4.0f) / 0.5f) * (1.0f - sanft((wz.seitWellenStart - 12.5f) / 1.5f));
            if (waffe.feuermodi) liste.push_back({tasteKurz(Aktion::Feuermodus), Tw("Feuermodus")});
            if (w.unterlaufArt != 0) liste.push_back({tasteKurz(Aktion::Unterlauf), Tw("Unterlauf-Waffe")});
            liste.push_back({tasteKurz(Aktion::Inspizieren), Tw("Waffe ansehen")});
        } else if (!wellen && spielzeit < 10.0) {
            deck = 1.0f - sanft(static_cast<float>(spielzeit - 8.5) / 1.5f);
            liste.push_back({tasteKurz(Aktion::Werkbank), Tw("Werkbank")});
            if (schiessstand) liste.push_back({"", Tw("Rechts Zielscheiben (10 bis 150 m)  ·  Mitte Puppen  ·  Links Auflage und Wände")});
        }
        if (!liste.empty() && deck > 0.01f) {
            const float g = 0.92f * klein;
            float gesamt = 0.0f;
            for (const Hinweis& h : liste) {
                gesamt += (h.taste.empty() ? 0.0f : kappenBreite(h.taste, g) + 8.0f * m) + textBreite(h.text, g) + 26.0f * m;
            }
            gesamt -= 26.0f * m;
            float x = mx - 0.5f * gesamt;
            const float y = static_cast<float>(hoehe) - rand - 96.0f * m;
            DrawRectangleRec(Rectangle{x - 16.0f * m, y - 8.0f * m, gesamt + 32.0f * m, 1.24f * g + 16.0f * m},
                             mitDeckkraft(Color{10, 14, 19, 140}, deck));
            for (const Hinweis& h : liste) {
                if (!h.taste.empty()) x += kappe(h.taste, x, y, g, deck) + 8.0f * m;
                text(h.text, x, y + 0.12f * g, g, mitDeckkraft(WEISS, 0.92f * deck));
                x += textBreite(h.text, g) + 26.0f * m;
            }
        }
    }

    // --- Minimalistischer Rückkehr-Hinweis rechts im Schießstand („ESC Zurück“) ---
    if (schiessstand && zusatz.schiessstandZurueck && !s.tot && !zusatz.scoreboardOffen && optikBild < 0.5f) {
        const float deck = 1.0f - std::clamp(optikBild * 2.0f, 0.0f, 1.0f);
        const float g = std::max(14.0f, std::round(0.84f * klein));
        const float kg = std::max(12.0f, std::round(0.84f * g));
        const std::string taste = "ESC";
        const std::string label = T("schiessstand.esc_zurueck", "Zurück");
        const float padX = std::round(10.0f * m);
        const float padY = std::round(6.0f * m);
        const float kb = kappenBreite(taste, kg);
        const float lb = textBreite(label, g);
        const float gap = std::round(8.0f * m);
        const float b = padX + kb + gap + lb + padX;
        const float h = std::round(std::max(1.24f * kg, g) + 2.0f * padY);
        const float px = std::round(static_cast<float>(breite) - rand - b);
        const float py = std::round(0.48f * static_cast<float>(hoehe) - 0.5f * h);
        zeichneRundRechteckAA(Rectangle{px, py, b, h}, 0.24f, std::max(1.0f, std::round(1.0f * m)),
                              mitDeckkraft(Color{10, 14, 19, 130}, deck),
                              mitDeckkraft(Color{232, 236, 240, 42}, deck));
        const float mitteY = py + 0.5f * h;
        const float kx = px + padX;
        kappe(taste, kx, mitteY - 0.62f * kg, kg, 0.88f * deck);
        text(label, kx + kb + gap, mitteY - 0.5f * g, g, mitDeckkraft(WEISS, 0.86f * deck));
    }

    // --- Sandkasten-Hinweis oben links (kompakt, unter der FPS-Anzeige) ---
    if (zusatz.sandkasten && !zusatz.koopAktiv && !s.tot && !zusatz.scoreboardOffen) {
        const float g = std::max(14.0f, std::round(0.82f * klein));
        const float sx = std::round(14.0f * m);
        float sy = std::round(46.0f * m);
        const float padX = std::round(10.0f * m);
        const float padY = std::round(6.0f * m);
        const float sh = std::round(1.05f * g);
        const std::string titelS = Tw("SANDKASTEN");
        const std::string tMenue = "F4";
        const std::string lMenue = Tw("Menü");
        const std::string tWerk = tasteKurz(Aktion::Werkbank);
        const std::string lWerk = Tw("Werkbank");
        const float b = 3.0f * m + padX + sym.breite("menue_sandkasten", sh) + 7.0f * m + textBreite(titelS, g) +
                        14.0f * m + kappenBreite(tMenue, 0.88f * g) + 5.0f * m + textBreite(lMenue, g) +
                        12.0f * m + kappenBreite(tWerk, 0.88f * g) + 5.0f * m + textBreite(lWerk, g) + padX;
        const float h = std::max(sh, 1.24f * 0.88f * g) + 2.0f * padY;
        DrawRectangleRec(Rectangle{sx, sy, b, h}, Color{10, 14, 19, 175});
        DrawRectangleRec(Rectangle{sx, sy, std::max(2.0f, std::round(3.0f * m)), h}, AKZENT);
        float x = sx + 3.0f * m + padX;
        const float mitteY = sy + 0.5f * h;
        x += sym.zeichne("menue_sandkasten", x, mitteY - 0.5f * sh, sh, AKZENT) + 7.0f * m;
        text(titelS, x, mitteY - 0.5f * g, g, GELB);
        x += textBreite(titelS, g) + 14.0f * m;
        x += kappe(tMenue, x, mitteY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * m;
        text(lMenue, x, mitteY - 0.5f * g, g, mitDeckkraft(WEISS, 0.90f));
        x += textBreite(lMenue, g) + 12.0f * m;
        x += kappe(tWerk, x, mitteY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * m;
        text(lWerk, x, mitteY - 0.5f * g, g, mitDeckkraft(WEISS, 0.90f));
        sy += h + 6.0f * m;
        if (zusatz.wellenPausiert || zusatz.unverwundbar) {
            float px = sx;
            auto pill = [&](const std::string& label, Color farbe) {
                const float pg = std::max(12.0f, std::round(0.74f * klein));
                const float pb = textBreite(label, pg) + 16.0f * m;
                const float ph = pg + 8.0f * m;
                DrawRectangleRec(Rectangle{px, sy, pb, ph}, Color{10, 14, 19, 175});
                DrawRectangleRec(Rectangle{px, sy, std::max(2.0f, std::round(3.0f * m)), ph}, farbe);
                text(label, px + 9.0f * m, sy + 4.0f * m, pg, farbe);
                px += pb + 8.0f * m;
            };
            if (zusatz.wellenPausiert) pill(Tw("WELLEN GESTOPPT"), GELB);
            if (zusatz.unverwundbar) pill(Tw("UNVERWUNDBAR"), PANZERFARBE);
        }
    }

    // --- Tod -----------------------------------------------------------------
    if (s.tot && wz.phase == WellenPhase::Aus) {
        DrawRectangle(0, 0, breite, hoehe, Color{20, 0, 0, 120});
        const std::string oben = Tw("Du bist gefallen");
        const std::string unten = Tw("Neustart in ") + std::to_string(static_cast<int>(std::ceil(std::max(s.neustartRest, 0.0f)))) + " …";
        text(oben, mx - 0.5f * textBreite(oben, gross), my - gross, gross, ROT);
        text(unten, mx - 0.5f * textBreite(unten, mittel), my + 12.0f * m, mittel, WEISS);
    } else if (s.tot && (!zusatz.koopAktiv || wz.phase == WellenPhase::Ende)) {
        // Wellen-Modus: Die Runde ist vorbei; die Auswertung kommt als Fenster darüber.
        DrawRectangle(0, 0, breite, hoehe, Color{20, 0, 0, 140});
        const std::string oben = Tw("Runde vorbei");
        text(oben, mx - 0.5f * textBreite(oben, gross), 0.16f * static_cast<float>(hoehe), gross, ROT);
    }

    // --- Blendgranate (M3): weißes Bild, das langsam verblasst --------------------------
    if (a.blendung > 0.0f) {
        const float weiss = std::clamp(a.blendung / 1.2f, 0.0f, 1.0f);
        DrawRectangle(0, 0, breite, hoehe, mitDeckkraft(Color{255, 255, 250, 255}, 0.97f * weiss));
    }
}

} // namespace milly
