// Szenenbild: Figuren. Farben der Gegner und Mitspieler, Treffer-Reaktion, Posen, Körperteile und Schild; dazu
// die Waffen der Figuren (Gegnerwaffen, Mitspieler-Waffen, Kampfmesser, ruhende Waffenmodelle) und die Lobby-Figur.
#include "darstellung/szenenbild.h"
#include "darstellung/farbe.h"

#include "darstellung/industrie_welt.h"
#include "darstellung/szene_extras.h"
#include "darstellung/szenenbild_intern.h"
#include "darstellung/waffenmodell.h"
#include "kern/figuren.h"
#include "kern/netz.h"
#include "kern/spiel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace szene_intern;

namespace {

// Söldner (Szene Spiel): dunkle Kleidung mit brauner Weste, gut sichtbar vor der grauen Map.
unsigned int farbeSoeldner(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC99B77;
    case TeilArt::Helm: return 0x26282A;
    case TeilArt::Brust: return 0x6B4F36;
    case TeilArt::Huefte: return 0x2F3133;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x3A3D40;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x45484B;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x33363A;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x2B2E31;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x17181A;
    case TeilArt::Waffe: return 0x101011;
    }
    return 0xFF00FF;
}

// Stürmer (M3): hellere Kleidung, rotes Kopftuch statt Helm, leichte Weste.
unsigned int farbeStuermer(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC99B77;
    case TeilArt::Helm: return 0x9A2A22;
    case TeilArt::Brust: return 0x8A7350;
    case TeilArt::Huefte: return 0x4A4E3A;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x5A5F48;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0xC08F6C;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x4A4E3A;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x3F4232;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x1D1D1B;
    case TeilArt::Waffe: return 0x141414;
    }
    return 0xFF00FF;
}

// Gepanzerter (M3): fast schwarz, schwere Platten, dunkler Helm mit Visier.
unsigned int farbeGepanzerter(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xB8906F;
    case TeilArt::Helm: return 0x1A1D22;
    case TeilArt::Brust: return 0x23282F;
    case TeilArt::Huefte: return 0x1E2228;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x2A3038;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x30363E;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x262B32;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x2E333A;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x121314;
    case TeilArt::Waffe: return 0x0E0E0F;
    }
    return 0xFF00FF;
}

// --- Neue Gegner (24.11.2026) ---------------------------------------------------------

// Juggernaut: furchteinflößender schwerstgepanzerter Koloss in dunklem Schmiedeeisen-Graphit
// mit blutroten Akzenten, Warnstreifen und glühendem rotem Visier.
unsigned int farbeJuggernaut(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xA88466;
    case TeilArt::Helm: return 0x22211F;
    case TeilArt::Brust: return 0x2B2A27;
    case TeilArt::Huefte: return 0x232220;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x302F2B;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x282724;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x2A2926;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x242320;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x131312;
    case TeilArt::Waffe: return 0x121315;
    }
    return 0xFF00FF;
}

// Infiltrator: schlank und schwarz, das Gesicht unter einer Sturmhaube.
unsigned int farbeInfiltrator(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0x1A1D20;
    case TeilArt::Helm: return 0x121416;
    case TeilArt::Brust: return 0x1C2126;
    case TeilArt::Huefte: return 0x16191C;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x1F2429;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x23292E;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x191C20;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x15181B;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x0E0F10;
    case TeilArt::Waffe: return 0x101011;
    }
    return 0xFF00FF;
}

// Grenadier: olivgrün.
unsigned int farbeGrenadier(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC99B77;
    case TeilArt::Helm: return 0x3D4A2C;
    case TeilArt::Brust: return 0x55623A;
    case TeilArt::Huefte: return 0x3A4229;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x4A5634;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x556140;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x3F4A2E;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x353E27;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x1B1C17;
    case TeilArt::Waffe: return 0x141414;
    }
    return 0xFF00FF;
}

// Sniper: Tarnanzug in Moos- und Erdtönen, das Gesicht getarnt.
unsigned int farbeSniper(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0x6A6A45;
    case TeilArt::Helm: return 0x4B5230;
    case TeilArt::Brust: return 0x5A5C36;
    case TeilArt::Huefte: return 0x4A4A2E;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x646238;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x55582F;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x4E5030;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x45462B;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x232218;
    case TeilArt::Waffe: return 0x2A2C1C;
    }
    return 0xFF00FF;
}

// Sprengläufer (Bomber): dunkle Söldner-Kleidung mit markantem rotem Stirnband & Sprengstoffweste.
unsigned int farbeBomber(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC99B77;
    case TeilArt::Helm: return 0x9E201A; // rotes Stirnband
    case TeilArt::Brust: return 0x3A3732;
    case TeilArt::Huefte: return 0x2F2C27;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x45413A;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0xB88B68; // hochgekrempelte Ärmel
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x36342F;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x2C2A26;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x18191B;
    case TeilArt::Waffe: return 0x141414;
    }
    return 0xFF00FF;
}

// Schildträger (Breacher): dunkle taktische Einsatz-Montur in Schieferblau/Anthrazit mit großem ballistischem Schild.
unsigned int farbeSchildtraeger(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC89C7A;
    case TeilArt::Helm: return 0x1A2028;
    case TeilArt::Brust: return 0x252D38;
    case TeilArt::Huefte: return 0x1E252E;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x2A323E;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x222831;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x242B34;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x1B2027;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x111316;
    case TeilArt::Waffe: return 0x16181B;
    }
    return 0xFF00FF;
}

// --- Boss-Offensive Phase 1 (28.11.2026) -----------------------------------------------

// Pyromane: gelb-schwarzer Hitzeschutz-Anzug mit hoher Signalwirkung.
unsigned int farbePyromane(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0x202226;          // dunkle Atemschutz-Kopfhaube
    case TeilArt::Helm: return 0xE2A816;          // leuchtend gelber Hitzeschutz-Helm
    case TeilArt::Brust: return 0xDFA414;         // gelber Hitzeschutz-Anzug
    case TeilArt::Huefte: return 0x1D1F23;        // schwarzer Hitzeschutz-Gurt
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0xD89E14;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x222428; // schwarze Hitzeschutz-Stulpen
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0xCFA018;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x1E2024;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x121315;
    case TeilArt::Waffe: return 0x26292E;
    }
    return 0xFF00FF;
}

// Phantom: schlanker Elite-Kommandosoldat in dunkler Nacht-Stealth-Rüstung.
unsigned int farbePhantom(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0x13161C;
    case TeilArt::Helm: return 0x151922;
    case TeilArt::Brust: return 0x1A202B;
    case TeilArt::Huefte: return 0x141820;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x191F29;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x141922;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x161B24;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x12161E;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x0D1016;
    case TeilArt::Waffe: return 0x111419;
    }
    return 0xFF00FF;
}

// Techniker / Pionier: Söldner-Ingenieur in Taktik-Schiefergrau/Oliv mit Werkzeug-Akzenten.
unsigned int farbeTechniker(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC49674;
    case TeilArt::Helm: return 0x2B343E;
    case TeilArt::Brust: return 0x3D4952;
    case TeilArt::Huefte: return 0x2B3036;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x47524A;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x343B42;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x30363C;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x262B31;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x15171A;
    case TeilArt::Waffe: return 0x1A1E24;
    }
    return 0xFF00FF;
}

// Kommandant VEX (Phase 2 BIG BOSS): dunkle Titan-/Obsidian-Exo-Rüstung mit metallischen Gelenken.
unsigned int farbeKommandantVex(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0x161A22;
    case TeilArt::Helm: return 0x1D232D;
    case TeilArt::Brust: return 0x222934;
    case TeilArt::Huefte: return 0x1B212A;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x262E3A;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x1E2530;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x232A35;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x1B212A;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x12151B;
    case TeilArt::Waffe: return 0x181C24;
    }
    return 0xFF00FF;
}

} // namespace

namespace szene_intern {

// Grundfarbe eines Körperteils je Gegnertyp.
unsigned int farbeGegner(GegnerTyp typ, TeilArt art) {
    switch (typ) {
    case GegnerTyp::Stuermer: return farbeStuermer(art);
    case GegnerTyp::Gepanzerter: return farbeGepanzerter(art);
    case GegnerTyp::Juggernaut: return farbeJuggernaut(art);
    case GegnerTyp::Infiltrator: return farbeInfiltrator(art);
    case GegnerTyp::Grenadier: return farbeGrenadier(art);
    case GegnerTyp::Sniper: return farbeSniper(art);
    case GegnerTyp::Bomber: return farbeBomber(art);
    case GegnerTyp::Schildtraeger: return farbeSchildtraeger(art);
    case GegnerTyp::Pyromane: return farbePyromane(art);
    case GegnerTyp::Phantom: return farbePhantom(art);
    case GegnerTyp::Techniker: return farbeTechniker(art);
    case GegnerTyp::KommandantVex: return farbeKommandantVex(art);
    case GegnerTyp::Soldat: break;
    }
    return farbeSoeldner(art);
}

// Spezialeinheit (Koop-Mitspieler): klares dunkles Taktik-Blaugrau mit hellem Visier — sofort von Söldnern unterscheidbar.
unsigned int farbeMitspieler(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xC99B77;
    case TeilArt::Helm: return 0x1E3D5C;
    case TeilArt::Brust: return 0x284B6E;
    case TeilArt::Huefte: return 0x222B36;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x314254;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x3A4E62;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x25303C;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x1E2630;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x14171A;
    case TeilArt::Waffe: return 0x141618;
    }
    return 0x3A86FF;
}

} // namespace szene_intern

namespace {

// Drehung um eine beliebige Achse (Länge 1), Rechte-Hand-Regel.
Mat4 drehungUm(Vec3 a, float winkel) {
    const float c = std::cos(winkel), s = std::sin(winkel), t = 1.0f - c;
    Mat4 r;
    r.m[0] = c + a.x * a.x * t;
    r.m[1] = a.y * a.x * t + a.z * s;
    r.m[2] = a.z * a.x * t - a.y * s;
    r.m[4] = a.x * a.y * t - a.z * s;
    r.m[5] = c + a.y * a.y * t;
    r.m[6] = a.z * a.y * t + a.x * s;
    r.m[8] = a.x * a.z * t + a.y * s;
    r.m[9] = a.y * a.z * t - a.x * s;
    r.m[10] = c + a.z * a.z * t;
    return r;
}

// Treffer-Reaktion (M5a, PLAN.md „Festlegungen für M5“, Bereich „Treffer am Gegner“): Die Pose eines lebenden
// Gegners wird kurz verbogen, je nach getroffener Stelle. Kopf: ruckt in Schussrichtung. Rumpf: biegt sich
// nach hinten. Arm: die Schulter dreht weg. Bein: das Knie knickt ein, der Körper sackt zur Seite. Schrot und
// Explosionen (Wucht ab 0,6) lassen ihn zusätzlich taumeln. Das ist nur Bewegung fürs Auge: Die Trefferzonen
// im Spielkern bleiben, wo sie sind, deshalb sind die Ausschläge klein: Der sichtbare Kopf liegt nach einem
// Gewehrtreffer höchstens etwa 12 cm neben der Trefferzone, beim Taumeln bis etwa 30 cm (gleich beim Treffer).
constexpr float REAKTION_DAUER = 0.28f, TAUMEL_DAUER = 0.45f;
// Reduzierte Treffer-Ausschläge (~55 % kleiner), damit der sichtbare Kopf bei Dauerfeuer zuverlässig in der Trefferzone bleibt.
constexpr float REAKTION_KOPF = 0.17f, REAKTION_RUMPF = 0.055f, REAKTION_SCHULTER = 0.14f, REAKTION_ARM = 0.16f;
constexpr float REAKTION_KNIE = 0.32f, REAKTION_SACKEN = 0.035f, TAUMEL_KIPPEN = 0.045f, TAUMEL_SCHRITT = 0.02f;

// Wie stark die Reaktion gerade ist: sofort voll, dann weich zurück. Kein Anlauf: Bei Dauerfeuer setzt jeder
// neue Treffer die Zeit zurück, und ein Anlauf würde die Figur dabei jedes Mal erst zur Ruhelage zurückziehen.
float reaktionsHuelle(float alter, float dauer) {
    if (alter < 0.0f || alter >= dauer) return 0.0f;
    const float rest = 1.0f - alter / dauer;
    return rest * rest;
}

} // namespace

namespace szene_intern {

void reagiereAufTreffer(FigurPose& pose, const SoldatZustand& s) {
    const bool juggernaut = s.typ == GegnerTyp::Juggernaut;
    const bool istVex = s.typ == GegnerTyp::KommandantVex;
    const bool hatReaktion = s.reaktionTeil >= 0 && s.reaktionTeil < TEILE_PRO_FIGUR;
    if (!hatReaktion && !s.taumelt) return;
    // Juggernaut & Kommandant VEX zucken bei normalen Kugeln kaum; bei Modulbruch (s.taumelt) taumelt VEX aber klar sichtbar.
    const float h =
        hatReaktion ? reaktionsHuelle(s.reaktionAlter, REAKTION_DAUER) * ((juggernaut || istVex) ? 0.16f : 1.0f) : 0.0f;
    float taumel = (hatReaktion && !juggernaut && !istVex && s.reaktionStaerke >= 0.6f)
                       ? reaktionsHuelle(s.reaktionAlter, TAUMEL_DAUER)
                       : 0.0f;
    if (s.taumelt && !juggernaut) taumel = std::max(taumel, 0.85f);
    if (h <= 0.0f && taumel <= 0.0f) return;

    const Vec3 oben{0.0f, 1.0f, 0.0f};
    Vec3 r{s.reaktionRichtung.x, 0.0f, s.reaktionRichtung.z};
    r = laenge(r) > 1.0e-3f ? normiert(r) : Vec3{-std::sin(s.figur.richtung), 0.0f, -std::cos(s.figur.richtung)};
    const Vec3 kipp = normiert(kreuz(oben, r)); // Drehung darum kippt nach oben Liegendes in Richtung r
    auto lage = [&](TeilArt t) -> Mat4& { return pose[static_cast<std::size_t>(t)].welt; };
    auto drehe = [&](std::initializer_list<TeilArt> teile, Vec3 punkt, Vec3 achse, float winkel) {
        if (std::fabs(winkel) < 1.0e-5f) return;
        const Mat4 m = verschiebung(punkt) * drehungUm(achse, winkel) * verschiebung(-punkt);
        for (TeilArt t : teile) lage(t) = m * lage(t);
    };
    const auto OBERKOERPER = {TeilArt::Brust,         TeilArt::Kopf,           TeilArt::Helm,
                              TeilArt::OberarmLinks,  TeilArt::UnterarmLinks,  TeilArt::OberarmRechts,
                              TeilArt::UnterarmRechts, TeilArt::Waffe};
    const auto ALLES = {TeilArt::Kopf,          TeilArt::Helm,           TeilArt::Brust,
                        TeilArt::Huefte,        TeilArt::OberarmLinks,   TeilArt::UnterarmLinks,
                        TeilArt::OberarmRechts, TeilArt::UnterarmRechts, TeilArt::OberschenkelLinks,
                        TeilArt::UnterschenkelLinks, TeilArt::FussLinks, TeilArt::OberschenkelRechts,
                        TeilArt::UnterschenkelRechts, TeilArt::FussRechts, TeilArt::Waffe};
    const Vec3 hueftPunkt = transformierePunkt(lage(TeilArt::Brust), {0.0f, -0.5f, 0.0f});
    const Vec3 halsPunkt = transformierePunkt(lage(TeilArt::Kopf), {0.0f, -0.5f, 0.0f});

    if (h > 0.0f && hatReaktion) {
        const TeilArt teil = static_cast<TeilArt>(s.reaktionTeil);
        switch (teil) {
        case TeilArt::Kopf:
        case TeilArt::Helm:
            drehe(OBERKOERPER, hueftPunkt, kipp, 0.02f * h);
            drehe({TeilArt::Kopf, TeilArt::Helm}, halsPunkt, kipp, REAKTION_KOPF * h);
            break;
        case TeilArt::Brust:
        case TeilArt::Huefte:
            drehe(OBERKOERPER, hueftPunkt, kipp, REAKTION_RUMPF * h);
            drehe({TeilArt::Kopf, TeilArt::Helm}, halsPunkt, kipp, 0.045f * h);
            break;
        case TeilArt::OberarmLinks:
        case TeilArt::UnterarmLinks:
        case TeilArt::OberarmRechts:
        case TeilArt::UnterarmRechts:
        case TeilArt::Waffe: {
            const bool links = teil == TeilArt::OberarmLinks || teil == TeilArt::UnterarmLinks;
            const TeilArt oberarm = links ? TeilArt::OberarmLinks : TeilArt::OberarmRechts;
            const TeilArt unterarm = links ? TeilArt::UnterarmLinks : TeilArt::UnterarmRechts;
            // Die getroffene Schulter dreht in Schussrichtung weg (um die Hochachse durch die Wirbelsäule).
            const Vec3 schulter = transformierePunkt(lage(oberarm), {0.0f, 0.5f, 0.0f});
            Vec3 d = schulter - hueftPunkt;
            d.y = 0.0f;
            const float seite = skalar(kreuz(oben, d), r) >= 0.0f ? 1.0f : -1.0f;
            drehe(OBERKOERPER, hueftPunkt, oben, seite * REAKTION_SCHULTER * h);
            const Vec3 schulterNeu = transformierePunkt(lage(oberarm), {0.0f, 0.5f, 0.0f});
            drehe({oberarm, unterarm}, schulterNeu, kipp, REAKTION_ARM * h);
            break;
        }
        default: {
            // Bein: Das getroffene Knie knickt ein, der Körper sackt über dem anderen Fuß zur getroffenen Seite.
            const bool links = teil == TeilArt::OberschenkelLinks || teil == TeilArt::UnterschenkelLinks || teil == TeilArt::FussLinks;
            const TeilArt ober = links ? TeilArt::OberschenkelLinks : TeilArt::OberschenkelRechts;
            const TeilArt unter = links ? TeilArt::UnterschenkelLinks : TeilArt::UnterschenkelRechts;
            const TeilArt fuss = links ? TeilArt::FussLinks : TeilArt::FussRechts;
            const TeilArt andererFuss = links ? TeilArt::FussRechts : TeilArt::FussLinks;
            const Vec3 knie = transformierePunkt(lage(unter), {0.0f, 0.5f, 0.0f});
            const Vec3 x = normiert(Vec3{lage(ober).m[0], lage(ober).m[1], lage(ober).m[2]});
            drehe({unter, fuss}, knie, x, REAKTION_KNIE * h);
            Vec3 stand = ortVon(lage(andererFuss));
            stand.y = s.figur.pos.y;
            Vec3 seite = ortVon(lage(fuss)) - stand;
            seite.y = 0.0f;
            if (laenge(seite) > 1.0e-3f) drehe(ALLES, stand, normiert(kreuz(oben, normiert(seite))), REAKTION_SACKEN * h);
            break;
        }
        }
    }

    // Taumeln (Schrot, Explosion, Boss-Stagger nach Tank-/Drohnen-Zerstörung): Körper kippt sichtbar.
    if (taumel > 0.0f) {
        const float kippFaktor = s.taumelt ? 2.4f : 1.0f;
        drehe(ALLES, s.figur.pos, kipp, TAUMEL_KIPPEN * kippFaktor * taumel);
        if (s.taumelt) {
            drehe(OBERKOERPER, hueftPunkt, kipp, 0.16f * taumel);
            drehe({TeilArt::Kopf, TeilArt::Helm}, halsPunkt, kipp, 0.18f * taumel);
        }
        const Mat4 schritt = verschiebung(r * (TAUMEL_SCHRITT * taumel));
        for (TeilArt t : ALLES) lage(t) = schritt * lage(t);
    }
}

} // namespace szene_intern

namespace {

// Baut eine rechtshändige Gliedmaßen-Matrix von obenPunkt (+Y) bis untenPunkt (-Y).
Mat4 gliedMatrix(Vec3 obenPunkt, Vec3 untenPunkt, Vec3 vornHint, float breiteX, float tiefeZ) {
    const Vec3 d = obenPunkt - untenPunkt;
    const float l = std::max(laenge(d), 0.01f);
    const Vec3 y = d * (1.0f / l);
    Vec3 x = kreuz(y, vornHint);
    x = laenge(x) > 1.0e-3f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 z = kreuz(x, y);
    const Vec3 m = (obenPunkt + untenPunkt) * 0.5f;
    Mat4 r;
    r.m[0] = x.x * breiteX, r.m[1] = x.y * breiteX, r.m[2] = x.z * breiteX;
    r.m[4] = y.x * l, r.m[5] = y.y * l, r.m[6] = y.z * l;
    r.m[8] = z.x * tiefeZ, r.m[9] = z.y * tiefeZ, r.m[10] = z.z * tiefeZ;
    r.m[12] = m.x, r.m[13] = m.y, r.m[14] = m.z;
    return r;
}

// 2-Gelenk-Arm (Schulter -> Ellbogen -> Hand) mit exakter Länge: beide Hände greifen sauber an die Waffe (M5b).
void setzeArmIK(Mat4& oberarm, Mat4& unterarm, Vec3 schulter, Vec3 handZiel, Vec3 ellbogenHinweis, Vec3 vornHint,
                float dicke = 1.0f, float skala = 1.0f) {
    const float streck = std::max(dicke - 1.0f, 0.0f);
    const float L1 = (0.30f + 0.055f * streck) * skala;
    const float L2 = (0.29f + 0.055f * streck) * skala;
    const Vec3 diff = handZiel - schulter;
    const float distRoh = laenge(diff);
    const float dist = std::clamp(distRoh, 0.12f * skala, L1 + L2 - 0.008f * skala);
    const Vec3 dir = distRoh > 1.0e-4f ? diff * (1.0f / distRoh) : Vec3{0.0f, -1.0f, 0.0f};
    const Vec3 hand = schulter + dir * dist;
    Vec3 quer = ellbogenHinweis - dir * skalar(ellbogenHinweis, dir);
    quer = laenge(quer) > 1.0e-3f ? normiert(quer) : Vec3{0.0f, -1.0f, 0.0f};
    const float entlang = (L1 * L1 - L2 * L2 + dist * dist) / (2.0f * dist);
    const float abstand = std::sqrt(std::max(L1 * L1 - entlang * entlang, 0.0f));
    const Vec3 ellbogen = schulter + dir * entlang + quer * abstand;
    // dicke: Die Arme des Juggernauts sind so dick wie seine Trefferzonen (kern/figuren.cpp, fuelle 1).
    const float dSkala = dicke * skala;
    oberarm = gliedMatrix(schulter, ellbogen, vornHint, 0.11f * dSkala, 0.12f * dSkala);
    unterarm = gliedMatrix(ellbogen, hand, vornHint, 0.095f * dSkala, 0.10f * dSkala);
}

} // namespace

namespace szene_intern {

void verfeinereGegnerPose(FigurPose& pose, const SoldatZustand& s, const FigurBewegung& b = {}) {
    auto lage = [&](TeilArt t) -> Mat4& { return pose[static_cast<std::size_t>(t)].welt; };
    auto drehe = [&](std::initializer_list<TeilArt> teile, Vec3 punkt, Vec3 achse, float winkel) {
        if (std::fabs(winkel) < 1.0e-4f) return;
        const Mat4 m = verschiebung(punkt) * drehungUm(achse, winkel) * verschiebung(-punkt);
        for (TeilArt t : teile) lage(t) = m * lage(t);
    };

    // Achsen im Raum der Figur (wie in kern/figuren.cpp: +X = links, +Y = oben, +Z = vorn).
    const Vec3 links{std::cos(s.figur.richtung), 0.0f, -std::sin(s.figur.richtung)};
    const Vec3 rechts = links * -1.0f;
    const Vec3 vorn{std::sin(s.figur.richtung), 0.0f, std::cos(s.figur.richtung)};
    const Vec3 oben{0.0f, 1.0f, 0.0f};
    const auto OBERKOERPER = {TeilArt::Brust,          TeilArt::Kopf,           TeilArt::Helm,
                              TeilArt::OberarmLinks,   TeilArt::UnterarmLinks,  TeilArt::OberarmRechts,
                              TeilArt::UnterarmRechts, TeilArt::Waffe};

    const Vec3 huefte = transformierePunkt(lage(TeilArt::Brust), {0.0f, -0.5f, 0.0f});
    // Der Hals und die Achsen des Oberkörpers wandern mit, wenn sich der Oberkörper dreht: immer frisch ablesen.
    auto hals = [&] { return transformierePunkt(lage(TeilArt::Kopf), {0.0f, -0.5f, 0.0f}); };
    auto brustLinks = [&] { return normiert(Vec3{lage(TeilArt::Brust).m[0], lage(TeilArt::Brust).m[1], lage(TeilArt::Brust).m[2]}); };

    // 0. Laufrichtung im Raum der Figur (M5e): vor = 1 geradeaus, -1 rückwärts; seit = +1 nach links, -1 nach rechts.
    //    Ganz langsam (unter etwa einem halben Meter pro Sekunde) gilt sie weich als „geradeaus“.
    //    Beim Klettern (klettern > 0) bleiben die Kletterbeine aus berechnePose erhalten.
    const float kletterAnteil = sanft(std::clamp(s.figur.klettern, 0.0f, 1.0f));
    const float weite = std::clamp(s.figur.schrittWeite, 0.0f, 1.0f) * (1.0f - kletterAnteil);
    const float tempo = std::hypot(b.lauf.x, b.lauf.z);
    float vor = 1.0f, seit = 0.0f;
    if (tempo > 0.15f) {
        const float g = sanft((tempo - 0.15f) / 0.5f);
        vor = mische(1.0f, skalar(b.lauf, vorn) / tempo, g);
        seit = skalar(b.lauf, links) / tempo * g;
    }
    const float rennen = b.rennen >= 0.0f ? std::clamp(b.rennen, 0.0f, 1.0f) : sanft((tempo - 2.6f) / 2.0f); // 0 = geht, 1 = rennt
    if (kletterAnteil < 0.15f && weite > 0.001f && (vor < 0.999f || std::fabs(seit) > 0.001f)) {
        setzeLaufBeine(pose, s.figur, vor, seit);
    }

    // 1. Laufen mit Gewicht: in Laufrichtung lehnen (beim Rennen weiter), Schultern schwingen mit.
    if (weite > 0.05f) {
        const float p = s.figur.laufPhase;
        const float lehnen = (0.075f + 0.085f * rennen) * weite;
        drehe(OBERKOERPER, huefte, links, lehnen * (vor >= 0.0f ? vor : 0.45f * vor));
        drehe(OBERKOERPER, huefte, vorn, -0.7f * lehnen * seit);
        drehe(OBERKOERPER, huefte, vorn, (0.045f + 0.02f * rennen) * std::sin(p) * weite);
    }

    // 1b. Im Stehen (M5e): atmen und das Gewicht ganz leicht verlagern.
    const float ruhe = 1.0f - sanft(weite / 0.3f);
    if (ruhe > 0.01f && b.uhr > 0.0f) {
        drehe(OBERKOERPER, huefte, links, -0.014f * std::sin(b.uhr * 1.9f + b.saat) * ruhe);
        drehe(OBERKOERPER, huefte, vorn, 0.011f * std::sin(b.uhr * 0.63f + 1.7f * b.saat) * ruhe);
    }

    // 1c. Blick (M5e): Der Oberkörper dreht und neigt sich ein Stück zum Ziel, der Kopf deutlich weiter.
    //     Geblendet oder beim Klettern schaut er nicht zur Seite (beim Klettern schaut er nach oben zur Kante).
    const float blendAnteil = s.geblendet > 0.3f ? sanft((s.geblendet - 0.3f) / 0.45f) : 0.0f;
    const float blickSperre = (1.0f - blendAnteil) * (1.0f - kletterAnteil);
    const float blickGier = std::clamp(b.blickGier, -1.1f, 1.1f) * blickSperre;
    const float neigung = std::clamp(b.neigung, -1.0f, 1.0f) * blickSperre;
    constexpr float RUMPF_NEIGUNG = 0.22f; // so viel der Neigung übernimmt der Oberkörper
    drehe(OBERKOERPER, huefte, oben, 0.30f * blickGier);
    drehe(OBERKOERPER, huefte, brustLinks(), -RUMPF_NEIGUNG * neigung);
    drehe({TeilArt::Kopf, TeilArt::Helm}, hals(), oben, 0.55f * blickGier);
    drehe({TeilArt::Kopf, TeilArt::Helm}, hals(), brustLinks(), -0.45f * neigung);

    // 2. Waffe im Anschlag: Kopf neigt sich leicht zur Wange an den Schaft.
    //    Ein Soldat, der rennt, nimmt die Waffe dabei herunter (M5e).
    float anschlag = sanft(std::clamp(s.figur.anschlag, 0.0f, 1.0f));
    if (s.typ == GegnerTyp::Soldat || s.typ == GegnerTyp::Grenadier || s.typ == GegnerTyp::Sniper) {
        anschlag *= 1.0f - 0.55f * rennen;
    }
    if (anschlag > 0.05f && s.geblendet <= 0.3f) {
        drehe({TeilArt::Kopf, TeilArt::Helm}, hals(), links, 0.07f * anschlag);
        drehe({TeilArt::Kopf, TeilArt::Helm}, hals(), vorn, 0.11f * anschlag);
    }

    // 3. Geblendet: Kopf dreht weg und duckt leicht ab (linke Hand hebt sich unten per IK vors Gesicht).
    if (blendAnteil > 0.0f) {
        drehe({TeilArt::Kopf, TeilArt::Helm}, hals(), oben, -0.38f * blendAnteil);
        drehe({TeilArt::Kopf, TeilArt::Helm}, hals(), links, 0.15f * blendAnteil);
    }

    // 4. Granatwurf: Oberkörper dreht beim Ausholen und Durchziehen mit.
    float wurfHuelle = 0.0f, wurfSchwung = 0.0f;
    if (s.wurfAnteil > 0.01f) {
        const float u = 1.0f - std::clamp(s.wurfAnteil, 0.0f, 1.0f);
        wurfHuelle = sanft(u / 0.14f) * (1.0f - sanft((u - 0.65f) / 0.35f));
        wurfSchwung = sanft((u - 0.18f) / 0.36f);
        drehe(OBERKOERPER, huefte, oben, mische(-0.28f, 0.22f, wurfSchwung) * wurfHuelle);
    }

    // 4b. Phantom Katana-Schwung: markante Oberkörper-Drehung beim Ausholen und Durchziehen des Hiebs!
    const bool phantomKatana = s.typ == GegnerTyp::Phantom && s.katanaAnteil > 0.05f;
    float katanaSchwung = 0.0f;
    if (phantomKatana) {
        const float k = std::clamp(s.katanaAnteil, 0.0f, 1.0f);
        // 0.05..0.35: weit nach rechts ausholen; 0.35..0.75: schneller explosiver Hieb nach links-vorn; 0.75..1.0: zurück
        if (k < 0.35f) {
            katanaSchwung = -sanft((k - 0.05f) / 0.30f);
        } else if (k < 0.75f) {
            katanaSchwung = mische(-1.0f, 1.0f, sanft((k - 0.35f) / 0.40f));
        } else {
            katanaSchwung = 1.0f - sanft((k - 0.75f) / 0.25f);
        }
        drehe(OBERKOERPER, huefte, oben, 0.58f * katanaSchwung);
        drehe(OBERKOERPER, huefte, brustLinks(), 0.14f * std::fabs(katanaSchwung));
    }

    // 5. Waffe sauber an die rechte Schulter / vor die Brust legen (Low-Ready -> Anschlag)
    //    und beide Arme per 2-Gelenk-IK exakt an Pistolengriff und Handschutz setzen.
    const Mat4& brust = lage(TeilArt::Brust);
    const Vec3 bx = normiert({brust.m[0], brust.m[1], brust.m[2]}); // links der Brust
    const Vec3 by = normiert({brust.m[4], brust.m[5], brust.m[6]}); // oben der Brust
    const Vec3 bz = normiert({brust.m[8], brust.m[9], brust.m[10]}); // vorn der Brust
    const Vec3 brustMitte = ortVon(brust);
    Mat4 brustRahmen;
    brustRahmen.m[0] = bx.x, brustRahmen.m[1] = bx.y, brustRahmen.m[2] = bx.z;
    brustRahmen.m[4] = by.x, brustRahmen.m[5] = by.y, brustRahmen.m[6] = by.z;
    brustRahmen.m[8] = bz.x, brustRahmen.m[9] = bz.y, brustRahmen.m[10] = bz.z;
    brustRahmen.m[12] = brustMitte.x, brustRahmen.m[13] = brustMitte.y, brustRahmen.m[14] = brustMitte.z;

    const bool istMg = s.typ == GegnerTyp::Gepanzerter || s.typ == GegnerTyp::Juggernaut;
    const bool istSchrot = s.typ == GegnerTyp::Stuermer;
    const bool istPyroFlamme = s.typ == GegnerTyp::Pyromane && s.tankIntakt;
    const bool istPyroReserve = s.typ == GegnerTyp::Pyromane && !s.tankIntakt;
    const float waffenWippen = (0.015f + 0.02f * rennen) * std::sin(2.0f * s.figur.laufPhase) * weite;
    const float waffenSchwung = 0.014f * std::sin(s.figur.laufPhase) * weite; // M5e: schwingt beim Laufen leicht mit

    // Ruhehaltung (Low-Ready): leicht schräg vor dem Bauch, Mündung leicht gesenkt.
    // Im Anschlag (anschlag = 1): Schaft an der rechten Schulter, Lauf exakt nach vorn auf Zielhöhe.
    // Der Juggernaut trägt seine schwere Rotary-Minigun tief vor der Hüfte/Brust (Kettensägengriff oben).
    // Der Pyromane hält seinen M2-Flammenwerfer tief-mittig vor Hüfte/Brust (beidhändig an hinterem & vorderem Griff).
    const bool istJuggernaut = s.typ == GegnerTyp::Juggernaut;
    const bool istVex = s.typ == GegnerTyp::KommandantVex;
    const float dick = std::clamp(s.figur.fuelle, 0.0f, 1.0f);
    const float skala = s.figur.fuelle > 1.0f ? std::clamp(s.figur.fuelle, 1.0f, VEX_SKALA_MAX) : 1.0f;
    const float vexBreit = istVex ? VEX_BREIT_FAKTOR : 1.0f;
    const Vec3 waffeOrt =
        (istJuggernaut
             ? mische(Vec3{-0.18f + waffenSchwung, -0.15f + waffenWippen, 0.48f}, Vec3{-0.22f, -0.06f, 0.54f}, anschlag)
             : istVex
                 ? mische(Vec3{(-0.14f + waffenSchwung) * vexBreit, -0.03f + waffenWippen, 0.52f},
                          Vec3{-0.19f * vexBreit, 0.08f, 0.56f}, anschlag)
             : istPyroFlamme
                 ? mische(Vec3{-0.05f + waffenSchwung, -0.06f + waffenWippen, 0.34f}, Vec3{-0.07f, -0.01f, 0.37f},
                          std::max(anschlag, s.flammeAktiv ? 1.0f : 0.0f))
                 : (mische(Vec3{-0.08f + waffenSchwung, -0.02f + waffenWippen, 0.36f}, Vec3{-0.15f, 0.13f, 0.38f}, anschlag) +
                    Vec3{-0.03f * dick, 0.0f, 0.10f * dick})) *
        skala;
    const float waffeGier = istJuggernaut ? mische(0.20f, 0.0f, anschlag)
                            : istVex      ? mische(0.22f, 0.0f, anschlag)
                            : istPyroFlamme ? mische(0.18f, 0.0f, std::max(anschlag, s.flammeAktiv ? 1.0f : 0.0f))
                                            : mische(0.32f, 0.0f, anschlag);
    const float waffeNick = istJuggernaut ? mische(0.10f, 0.0f, anschlag)
                            : istVex      ? mische(0.08f, 0.0f, anschlag)
                            : istPyroFlamme ? mische(0.08f, -0.02f, std::max(anschlag, s.flammeAktiv ? 1.0f : 0.0f))
                                            : mische(0.14f, 0.0f, anschlag);
    // Hoch- und Runterzielen (M5e): Die Waffe dreht um die rechte Schulter. Den Teil RUMPF_NEIGUNG hat der
    // Oberkörper schon übernommen, den Rest macht die Waffe (die Arme folgen unten über die IK).
    const float waffenNeigung = (1.0f - RUMPF_NEIGUNG) * neigung * std::clamp(b.zielen, 0.0f, 1.0f);
    const Vec3 schulterDreh =
        ((istJuggernaut || istPyroFlamme) ? Vec3{-0.20f, -0.05f, 0.04f}
                                          : (istVex ? Vec3{-0.19f * vexBreit, 0.08f, 0.04f} : Vec3{-0.15f, 0.13f, 0.02f})) *
        skala;
    const Mat4 waffenRahmenNormal = brustRahmen * verschiebung(schulterDreh) * drehungX(-waffenNeigung) *
                                    verschiebung(schulterDreh * -1.0f) * verschiebung(waffeOrt) * drehungY(waffeGier) *
                                    drehungX(waffeNick);
    // Beim Klettern hängt die Waffe schräg über dem Rücken, damit beide Hände frei greifen können.
    const Mat4 waffenRahmenRuecken =
        brustRahmen * verschiebung(Vec3{0.02f, 0.05f, -0.22f - 0.06f * dick} * skala) * drehungY(0.5f * PI) *
        drehungX(0.55f);
    const Mat4 waffenRahmen =
        kletterAnteil > 0.01f ? mische(waffenRahmenNormal, waffenRahmenRuecken, kletterAnteil) : waffenRahmenNormal;
    lage(TeilArt::Waffe) =
        waffenRahmen * (istJuggernaut ? skalierung({0.16f * skala, 0.20f * skala, 1.18f * skala})
                        : istVex      ? skalierung({0.11f * skala, 0.18f * skala, 1.12f * skala})
                        : istPyroFlamme ? skalierung({0.11f * skala, 0.18f * skala, 0.96f * skala})
                        : istPyroReserve ? skalierung({0.04f * skala, 0.10f * skala, 0.28f * skala})
                                         : skalierung({0.055f * skala, 0.13f * skala, 0.80f * skala}));

    // Griff-Punkte im Raum der Waffe (passend zu den skalierten Gegnerwaffen-Modellen).
    Vec3 griffLokal = istMg ? Vec3{0.0f, -0.065f, -0.15f} : (istSchrot ? Vec3{0.0f, -0.055f, -0.16f} : Vec3{0.0f, -0.065f, -0.13f});
    Vec3 handLokal = istMg ? Vec3{0.02f, -0.045f, 0.15f} : (istSchrot ? Vec3{0.01f, -0.035f, 0.12f} : Vec3{0.01f, -0.030f, 0.12f});
    // Neue Gegner (24.11.2026) & Phase-1/2-Bosse: Rotary-Minigun, Kombi-Gewehr, M2-Flammenwerfer, DMR, MP.
    if (istJuggernaut) {
        griffLokal = {-0.02f, 0.03f, -0.34f}; // hinterer Abzugsgriff der Minigun
        handLokal = {0.06f, 0.15f, 0.04f};    // oberer Kettensägen-Tragebügel
    } else if (istVex) {
        griffLokal = {0.0f, -0.085f, -0.22f}; // Pistolengriff des Kombi-Gewehrs
        handLokal = {0.01f, -0.065f, 0.16f};  // vorderer Griff des Kombi-Gewehrs
    } else if (istPyroFlamme) {
        griffLokal = {0.0f, -0.10f, -0.27f};  // hinterer M2-Sicherheitsgriff
        handLokal = {0.01f, -0.09f, 0.12f};   // vorderer M2-Pistolengriff
    } else if (istPyroReserve) {
        griffLokal = {0.0f, -0.055f, -0.05f};
        handLokal = {0.01f, -0.055f, -0.03f};
    } else if (s.typ == GegnerTyp::Infiltrator || s.typ == GegnerTyp::Techniker) {
        griffLokal = {0.0f, -0.060f, -0.10f};
        handLokal = {0.01f, -0.035f, 0.07f};
    } else if (s.typ == GegnerTyp::Grenadier) {
        griffLokal = {0.0f, -0.070f, -0.12f};
        handLokal = {0.01f, -0.050f, 0.11f};
    } else if (s.typ == GegnerTyp::Sniper) {
        griffLokal = {0.0f, -0.065f, -0.17f};
        handLokal = {0.01f, -0.030f, 0.16f};
    }
    Vec3 zielRechts = transformierePunkt(waffenRahmen, griffLokal * skala);
    Vec3 zielLinks = transformierePunkt(waffenRahmen, handLokal * skala);

    const float schulterWeit = (0.24f + 0.15f * dick) * vexBreit * skala; // breiter Rumpf: Schultern weiter außen (passend zu figuren.cpp)
    const float schulterHoch = (0.18f + 0.05f * dick) * skala;
    const Vec3 schulterR = brustMitte + bx * -schulterWeit + by * schulterHoch;
    const Vec3 schulterL = brustMitte + bx * schulterWeit + by * schulterHoch;
    // Mit den breiten Schultern reicht die linke Hand bei Nicht-Minigun/Flamme/VEX-Waffen weiter hinten.
    if (dick > 0.0f && !istJuggernaut && !istVex && !istPyroFlamme && !istPyroReserve) {
        zielLinks = transformierePunkt(waffenRahmen, (handLokal + Vec3{0.03f * dick, 0.0f, -0.16f * dick}) * skala);
    }

    // Geblendet: linke Hand hebt sich schützend vors Gesicht.
    if (blendAnteil > 0.0f) {
        const Vec3 vorGesicht = transformierePunkt(lage(TeilArt::Kopf), {0.15f, 0.08f, 0.95f});
        zielLinks = mische(zielLinks, vorGesicht, blendAnteil);
    }
    // Granatwurf: rechte Hand holt weit hinter dem Kopf aus und schwingt dann nach vorn durch.
    if (wurfHuelle > 0.0f) {
        const Vec3 hintenOben = schulterR + (rechts * 0.16f + oben * 0.36f - vorn * 0.22f) * skala;
        const Vec3 vornDurch = schulterR + (rechts * 0.06f + oben * 0.12f + vorn * 0.48f) * skala;
        zielRechts = mische(zielRechts, mische(hintenOben, vornDurch, wurfSchwung), wurfHuelle);
    }

    const Vec3 ellbogenR = rechts * 0.55f - by * 0.80f - bz * 0.20f;
    const Vec3 ellbogenL = links * 0.38f - by * 0.88f - bz * 0.10f;
    const float armDicke = (1.0f + 0.72f * dick) * (istVex ? 1.15f : 1.0f);
    if (kletterAnteil > 0.01f) {
        // Kletter-Haltung: Beide Hände greifen abwechselnd schulterbreit nach vorn-oben an die Containerwand/Kante,
        // Ellbogen eng nach unten-außen gebeugt (kein Jubeln in die Luft), Waffe auf dem Rücken geschultert.
        const float greif = std::sin(s.figur.laufPhase);
        const Vec3 kletterRechts =
            schulterR + (bx * -0.02f + by * (0.20f + 0.14f * greif) + bz * (0.42f + 0.04f * greif)) * skala;
        const Vec3 kletterLinks =
            schulterL + (bx * 0.02f + by * (0.20f - 0.14f * greif) + bz * (0.42f - 0.04f * greif)) * skala;
        const Vec3 zielR = mische(zielRechts, kletterRechts, kletterAnteil);
        const Vec3 zielL = mische(zielLinks, kletterLinks, kletterAnteil);
        const Vec3 ellR = mische(ellbogenR, rechts * 0.36f - by * 0.68f - bz * 0.24f, kletterAnteil);
        const Vec3 ellL = mische(ellbogenL, links * 0.36f - by * 0.68f - bz * 0.24f, kletterAnteil);
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, zielR, ellR, bz, armDicke, skala);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, zielL, ellL, bz, armDicke, skala);
    } else if (s.typ == GegnerTyp::Bomber) {
        // Sprengläufer: beide Arme beim Rennen weit hochgerissen, mit hektischem Schwingen!
        const float hoch = 0.72f + 0.28f * anschlag;
        const float phase = s.figur.laufPhase;
        const float schwing = std::sin(phase) * weite;
        const float wipp = std::cos(phase) * weite;
        const Vec3 bomberRechts =
            schulterR + bx * (-0.18f - 0.08f * schwing) + by * (0.50f * hoch + 0.07f * wipp) + bz * (0.14f + 0.04f * schwing);
        const Vec3 bomberLinks =
            schulterL + bx * (0.18f + 0.08f * schwing) + by * (0.50f * hoch - 0.07f * wipp) + bz * (0.14f - 0.04f * schwing);
        const Vec3 ellR = rechts * 0.85f + by * 0.25f + bz * 0.15f;
        const Vec3 ellL = links * 0.85f + by * 0.25f + bz * 0.15f;
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, bomberRechts, ellR, bz, armDicke);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, bomberLinks, ellL, bz, armDicke);
    } else if (s.typ == GegnerTyp::Schildtraeger) {
        // Schildträger: linker Arm hält den ballistischen Schild am hinteren Griff, rechter Arm führt die Pistole
        // sauber an der rechten Schildkante vorbei. Beim Taumeln (schildOffen) öffnet sich die Deckung deutlich.
        const SchildGeometrie sg = berechneSchild(s.figur, s.schildOffen);
        const Vec3 schildGriff = transformierePunkt(sg.rahmen, {0.06f, 0.04f, -0.09f});
        const float offen = std::clamp(s.schildOffen, 0.0f, 1.0f);
        const Vec3 pistoleOrt =
            mische(Vec3{-0.33f, 0.00f + waffenWippen, 0.34f}, Vec3{-0.35f, 0.13f, 0.44f}, anschlag * (1.0f - offen));
        const Mat4 pistoleRahmen =
            brustRahmen * verschiebung(pistoleOrt) * drehungY(-0.08f * (1.0f - anschlag) - 0.35f * offen) *
            drehungX(0.28f * (1.0f - anschlag) + 0.45f * offen);
        lage(TeilArt::Waffe) = pistoleRahmen * skalierung({0.04f, 0.10f, 0.28f});
        const Vec3 handRechts = transformierePunkt(pistoleRahmen, {0.0f, -0.055f, -0.05f});
        const Vec3 ellR = rechts * 0.65f - by * 0.72f - bz * 0.15f;
        const Vec3 ellL = links * 0.70f - by * 0.65f - bz * 0.18f;
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, handRechts, ellR, bz, armDicke);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, schildGriff, ellL, bz, armDicke);
    } else if (phantomKatana) {
        // Phantom Katana-Überfall: rechter Arm holt weit nach rechts-oben aus und zieht die Klinge wuchtig durch;
        // linker Arm gleicht dynamisch aus. lage(TeilArt::Waffe) wird auf die exakte Katana-Griff-Basis gesetzt.
        const float u = 0.5f * (katanaSchwung + 1.0f); // 0 = Ausholen rechts-oben, 1 = Durchziehen links-unten
        const Vec3 katHand = mische(Vec3{-0.46f, 0.28f, 0.14f}, Vec3{0.34f, -0.12f, 0.44f}, u);
        const Mat4 katRahmen = brustRahmen * verschiebung(katHand) * drehungY(mische(-1.25f, 1.35f, u)) *
                               drehungX(mische(-0.55f, 0.22f, u)) * drehungZ(mische(0.55f, -0.85f, u));
        lage(TeilArt::Waffe) = katRahmen * skalierung({0.04f, 0.04f, 0.95f});
        const Vec3 handR = transformierePunkt(katRahmen, {0.0f, 0.0f, -0.08f});
        const Vec3 handL = brustMitte + bx * (0.30f + 0.12f * u) + by * (0.04f - 0.10f * u) + bz * (0.24f - 0.18f * u);
        const Vec3 ellR = rechts * 0.75f + by * (0.20f - 0.50f * u) - bz * 0.15f;
        const Vec3 ellL = links * 0.68f - by * 0.65f - bz * 0.25f;
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, handR, ellR, bz, armDicke);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, handL, ellL, bz, armDicke);
    } else if (s.typ == GegnerTyp::Phantom) {
        // Ninja-Kampfhaltung ohne Schusswaffe: rechts 3 aufgefächerte Shurikens bereit / schneller Peitschenwurf,
        // linker Arm in agiler Ninja-Deckung (oder Ausgleich beim Wurf).
        const float wipp = 0.02f * std::sin(2.0f * s.figur.laufPhase) * weite;
        Vec3 handRLokal{-0.22f, 0.04f + wipp, 0.34f};
        Vec3 handLLokal{0.28f, 0.10f - wipp, 0.28f};
        float handGier = -0.20f;
        float handNick = 1.05f;
        float handRoll = -0.25f;
        if (s.wurfAnteil > 0.01f) {
            const float u = 1.0f - std::clamp(s.wurfAnteil, 0.0f, 1.0f);
            if (u < 0.35f) {
                const float k = sanft(u / 0.35f);
                handRLokal = mische(Vec3{0.14f, 0.12f, 0.34f}, Vec3{-0.44f, 0.06f, 0.44f}, k);
                handLLokal = mische(Vec3{0.28f, 0.10f, 0.28f}, Vec3{0.36f, -0.02f, 0.18f}, k);
                handGier = mische(0.55f, -0.65f, k);
                handRoll = mische(0.35f, -0.55f, k);
            } else {
                const float k = sanft((u - 0.35f) / 0.65f);
                handRLokal = mische(Vec3{-0.44f, 0.06f, 0.44f}, handRLokal, k);
                handLLokal = mische(Vec3{0.36f, -0.02f, 0.18f}, handLLokal, k);
                handGier = mische(-0.65f, handGier, k);
                handRoll = mische(-0.55f, handRoll, k);
            }
        }
        const Mat4 handRahmen = brustRahmen * verschiebung(handRLokal) * drehungY(handGier) * drehungX(handNick) *
                                drehungZ(handRoll);
        lage(TeilArt::Waffe) = handRahmen * skalierung({0.20f, 0.04f, 0.20f});
        const Vec3 handR = transformierePunkt(handRahmen, {0.0f, 0.0f, 0.0f});
        const Vec3 handL = transformierePunkt(brustRahmen, handLLokal);
        const Vec3 ellR = rechts * 0.68f - by * 0.65f - bz * 0.18f;
        const Vec3 ellL = links * 0.64f - by * 0.62f - bz * 0.15f;
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, handR, ellR, bz, armDicke);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, handL, ellL, bz, armDicke);
    } else if (s.typ == GegnerTyp::Techniker && anschlag < 0.72f) {
        // Techniker bedient sein taktisches Arm-Tablet mit der linken Hand, während rechts die MP bereit hängt.
        const Vec3 tabletHandL = brustMitte + bx * 0.16f + by * 0.08f + bz * 0.36f;
        const Vec3 ellL = links * 0.48f - by * 0.80f - bz * 0.18f;
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, zielRechts, ellbogenR, bz, armDicke, skala);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, tabletHandL, ellL, bz, armDicke, skala);
    } else {
        setzeArmIK(lage(TeilArt::OberarmRechts), lage(TeilArt::UnterarmRechts), schulterR, zielRechts, ellbogenR, bz, armDicke, skala);
        setzeArmIK(lage(TeilArt::OberarmLinks), lage(TeilArt::UnterarmLinks), schulterL, zielLinks, ellbogenL, bz, armDicke, skala);
    }
}

// Zeichnet ein Körperteil eines Gegners (oder einer Puppe) samt feiner Ausrüstung (M5b, Schritt 9).
// Gilt für lebende Gegner (ausblendung == 0, InstanzArt::Warm) und liegende Körper (ausblendung >= 0) gleichermaßen.
void fuegeGegnerTeilHinzu(std::vector<Instanz>& welt, const Mat4& lage, TeilArt art, GegnerTyp typ, bool puppe,
                          bool gepanzertPuppe, bool mitHelm, unsigned int basisFarbe, float blitz, bool lebend,
                          float ausblendung, float zeit) {
    auto schiebe = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase, bool glas = false) {
        if (lebend) {
            const InstanzArt ia = glas ? InstanzArt::Glas : InstanzArt::Warm;
            welt.push_back(macheInstanz(m, glas ? farbe : helleAuf(farbe, 0.55f * blitz), ia, form));
        } else {
            welt.push_back(macheInstanzAusgeblendet(m, farbe, ausblendung, form));
        }
    };

    // Grundkörper mit abgefasten Kanten (Low-Poly mit Lichtkanten statt Bauklotz).
    schiebe(lage, basisFarbe, Form::Fase);

    if (puppe) {
        if (gepanzertPuppe && art == TeilArt::Brust) {
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.08f}) * skalierung({1.06f, 0.88f, 1.12f}), 0x223654);
        }
        return;
    }

    if (typ == GegnerTyp::Gepanzerter) {
        if (art == TeilArt::Brust) {
            // Schwere mehrschichtige Panzerplatte vorn, Rückenpack, hoher Kragen.
            schiebe(lage * skalierung({1.16f, 1.02f, 1.28f}), 0x2C333C);
            schiebe(lage * verschiebung({0.0f, 0.04f, 0.52f}) * skalierung({0.84f, 0.72f, 0.24f}), 0x1E242B);
            schiebe(lage * verschiebung({0.0f, 0.54f, -0.02f}) * skalierung({0.92f, 0.22f, 0.96f}), 0x1F242B); // Panzerkragen
            schiebe(lage * verschiebung({0.0f, 0.02f, -0.58f}) * skalierung({0.80f, 0.82f, 0.42f}), 0x1C2026); // Munitions-Rucksack
        } else if (art == TeilArt::Helm && mitHelm) {
            // Schweres Gesichtsvisier mit engem, glänzendem Sehschlitz.
            schiebe(lage * verschiebung({0.0f, -0.68f, 0.44f}) * skalierung({0.94f, 0.80f, 0.28f}), 0x161B21);
            schiebe(lage * verschiebung({0.0f, -0.52f, 0.56f}) * skalierung({0.74f, 0.24f, 0.10f}), 0x23384A, Form::Fase, true);
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            // Dicke Schulterpanzerung.
            const float seite = art == TeilArt::OberarmLinks ? 0.20f : -0.20f;
            schiebe(lage * verschiebung({seite, 0.20f, 0.0f}) * skalierung({1.35f, 0.62f, 1.32f}), 0x2A313A);
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.0f}) * skalierung({1.22f, 0.60f, 1.22f}), 0x242A32);
            schiebe(lage * verschiebung({0.0f, -0.44f, 0.0f}) * skalierung({1.08f, 0.28f, 1.08f}), 0x15171A); // Handschuh
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.16f}) * skalierung({1.24f, 0.72f, 1.12f}), 0x242A32); // Beinpanzer
        }
    } else if (typ == GegnerTyp::Stuermer) {
        if (art == TeilArt::Helm) {
            // Rotes Kopftuch mit Knoten und hängendem Zipfel hinten (sofort erkennbar auf Entfernung!).
            schiebe(lage * verschiebung({0.0f, -0.22f, 0.0f}) * skalierung({1.05f, 0.75f, 1.05f}), 0xB2261E);
            schiebe(lage * verschiebung({0.0f, -0.52f, -0.56f}) * drehungX(0.35f) * skalierung({0.26f, 0.95f, 0.18f}), 0x961D17);
            schiebe(lage * verschiebung({0.0f, -0.62f, 0.44f}) * skalierung({0.84f, 0.34f, 0.18f}), 0x1E2F3D, Form::Fase, true); // Brille
        } else if (art == TeilArt::Brust) {
            // Leichtes Chest-Rig mit vier roten Schrotpatronen auf der Brust.
            schiebe(lage * verschiebung({0.0f, -0.02f, 0.06f}) * skalierung({1.06f, 0.78f, 1.12f}), 0x7A6444);
            for (int i = 0; i < 4; ++i) {
                const float x = -0.28f + 0.185f * static_cast<float>(i);
                schiebe(lage * verschiebung({x, 0.02f, 0.56f}) * skalierung({0.10f, 0.22f, 0.12f}), 0xB8322A, Form::Zylinder);
            }
            schiebe(lage * verschiebung({0.0f, -0.44f, 0.0f}) * skalierung({1.08f, 0.16f, 1.16f}), 0x2A2622); // Gürtel
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            // Hochgekrempelte Ärmel + dunkle Handschuhe.
            schiebe(lage * verschiebung({0.0f, 0.38f, 0.0f}) * skalierung({1.14f, 0.22f, 1.14f}), 0x5A5F48);
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.08f, 0.28f, 1.08f}), 0x202225);
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.32f, 0.34f}) * skalierung({0.95f, 0.26f, 0.45f}), 0x2A2925); // Knieschoner
        }
    } else if (typ == GegnerTyp::Juggernaut) {
        // Juggernaut-Überarbeitung: bedrohlicher schwerstgepanzerter Boss-Koloss.
        // Die Körperteile selbst sind größer und breiter (Figur::fuelle = 1 in kern/figuren.cpp),
        // hier kommen mehrschichtige Panzerplatten, hoher Splitterschutz-Kragen, düstere ballistische
        // Gesichtsmaske mit glühend rotem Visier, gewaltige Schulterpanzer und Munitions-Rucksack
        // samt Zuführungs-Gurt hinzu. Im Tod erlischt das rote Leuchten.
        auto leuchte = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase) {
            if (lebend) welt.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, form));
            else welt.push_back(macheInstanzAusgeblendet(m, 0x3A1010, ausblendung, form));
        };
        if (art == TeilArt::Brust) {
            // Mehrschichtige schräge Brust-Panzerplatte + Bauchschild
            schiebe(lage * verschiebung({0.0f, 0.04f, 0.49f}) * skalierung({0.88f, 0.78f, 0.16f}), 0x20201E);
            schiebe(lage * verschiebung({0.0f, -0.34f, 0.48f}) * skalierung({0.74f, 0.26f, 0.14f}), 0x282724);
            // Blutroter Kampfstreifen + gelber Gefahrgut-Warnbalken auf der Brust
            schiebe(lage * verschiebung({0.0f, 0.27f, 0.58f}) * skalierung({0.72f, 0.10f, 0.04f}), 0x9E1914);
            schiebe(lage * verschiebung({0.0f, 0.15f, 0.58f}) * skalierung({0.58f, 0.06f, 0.035f}), 0xE2A41C);
            // Vier stählerne Brust-Bolzen/Klammern
            for (float sx : {-0.34f, 0.34f}) {
                schiebe(lage * verschiebung({sx, 0.02f, 0.57f}) * skalierung({0.10f, 0.54f, 0.06f}), 0x3A3936);
            }
            // Hoher gepanzerter Splitterschutz-Kragen rund um Hals & Kinn
            schiebe(lage * verschiebung({0.0f, 0.53f, 0.04f}) * skalierung({0.84f, 0.22f, 0.90f}), 0x1B1B19);
            schiebe(lage * verschiebung({0.0f, 0.56f, 0.45f}) * skalierung({0.68f, 0.24f, 0.14f}), 0x242320); // Kinnschild
            // Zwei glühend rote Status-LEDs an den Kragen-Ecken
            leuchte(lage * verschiebung({-0.36f, 0.48f, 0.52f}) * skalierung({0.08f, 0.07f, 0.05f}), 0xFF2214);
            leuchte(lage * verschiebung({0.36f, 0.48f, 0.52f}) * skalierung({0.08f, 0.07f, 0.05f}), 0xFF2214);
            // Gewaltiger gepanzerter Munitions- und Energie-Rucksack mit Druckzylindern & Glut-Lüftung
            schiebe(lage * verschiebung({0.0f, 0.02f, -0.62f}) * skalierung({0.82f, 0.88f, 0.34f}), 0x1F1F1D);
            for (float sx : {-0.26f, 0.26f}) {
                schiebe(lage * verschiebung({sx, 0.06f, -0.78f}) * skalierung({0.20f, 0.72f, 0.20f}), 0x343330, Form::Zylinder);
            }
            leuchte(lage * verschiebung({0.0f, 0.12f, -0.81f}) * skalierung({0.24f, 0.30f, 0.05f}), 0xFF3414); // glühender Kern
            schiebe(lage * verschiebung({0.0f, -0.26f, -0.80f}) * skalierung({0.66f, 0.08f, 0.04f}), 0xE2A41C); // Warnbalken hinten
            schiebe(lage * verschiebung({0.34f, 0.58f, -0.70f}) * skalierung({0.04f, 0.60f, 0.04f}), 0x18191B, Form::Zylinder); // Funkmast
            // Gepanzerter Munitions-Zuführschacht (rechts vom Rucksack nach vorn zur Minigun)
            schiebe(lage * verschiebung({-0.50f, -0.28f, -0.34f}) * drehungY(0.28f) * skalierung({0.16f, 0.22f, 0.62f}), 0x2D2C28);
            schiebe(lage * verschiebung({-0.52f, -0.28f, -0.34f}) * drehungY(0.28f) * skalierung({0.10f, 0.12f, 0.56f}), 0xC49A36); // Messinggurt
        } else if (art == TeilArt::Helm && mitHelm) {
            // Düstere ballistische Gesichtsplatte mit schwerer Stirnpanzerung & Atemgitter
            schiebe(lage * verschiebung({0.0f, -0.02f, 0.46f}) * skalierung({0.94f, 0.92f, 0.20f}), 0x171716);
            schiebe(lage * verschiebung({0.0f, 0.28f, 0.54f}) * skalierung({0.96f, 0.22f, 0.14f}), 0x272623); // wuchtige Stirnblende
            // Glühend roter Visierschlitz + zwei wütende, schräg gestellte Predator-Leuchtaugen
            leuchte(lage * verschiebung({0.0f, 0.04f, 0.565f}) * skalierung({0.78f, 0.12f, 0.06f}), 0xFF1A10);
            leuchte(lage * verschiebung({-0.19f, 0.05f, 0.585f}) * drehungZ(-0.18f) * skalierung({0.24f, 0.09f, 0.04f}), 0xFF8250);
            leuchte(lage * verschiebung({0.19f, 0.05f, 0.585f}) * drehungZ(0.18f) * skalierung({0.24f, 0.09f, 0.04f}), 0xFF8250);
            // Atemfilter-Gitter am Kiefer (drei dunkle Metallrippen + seitliche Filterkapseln)
            for (int r = -1; r <= 1; ++r) {
                schiebe(lage * verschiebung({0.0f, -0.26f + 0.09f * static_cast<float>(r), 0.56f}) *
                            skalierung({0.46f, 0.045f, 0.08f}),
                        0x33322F);
            }
            for (float sx : {-0.48f, 0.48f}) {
                schiebe(lage * verschiebung({sx, -0.22f, 0.26f}) * drehungZ(0.5f * PI) * skalierung({0.22f, 0.14f, 0.22f}),
                        0x262522, Form::Zylinder); // Seitenfilter
            }
            // Gepanzerter Helmkamm + blutroter Kammstreifen + rotes seitliches Warnlicht
            schiebe(lage * verschiebung({0.0f, 0.50f, -0.02f}) * skalierung({0.28f, 0.16f, 0.96f}), 0x262522);
            schiebe(lage * verschiebung({0.0f, 0.56f, -0.02f}) * skalierung({0.14f, 0.07f, 0.92f}), 0x9E1914);
            leuchte(lage * verschiebung({0.52f, 0.22f, 0.10f}) * skalierung({0.10f, 0.14f, 0.16f}), 0xFF2416);
        } else if (art == TeilArt::Huefte) {
            // Schwerer Becken- und Hüftschurz mit seitlichen Panzerschürzen
            schiebe(lage * verschiebung({0.0f, -0.10f, 0.48f}) * skalierung({0.64f, 0.92f, 0.18f}), 0x1D1D1B);
            schiebe(lage * verschiebung({0.0f, -0.34f, 0.56f}) * skalierung({0.54f, 0.14f, 0.05f}), 0x9E1914);
            for (float sx : {-0.52f, 0.52f}) {
                schiebe(lage * verschiebung({sx, -0.06f, 0.0f}) * skalierung({0.16f, 0.88f, 0.86f}), 0x262522);
            }
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            // Mehrschichtige, ausladende Schulterpanzer (Pauldrons) mit roter Markierung
            const float seite = art == TeilArt::OberarmLinks ? 0.20f : -0.20f;
            schiebe(lage * verschiebung({seite, 0.24f, 0.0f}) * skalierung({1.34f, 0.56f, 1.28f}), 0x1E1E1C);
            schiebe(lage * verschiebung({seite * 1.45f, 0.34f, 0.0f}) * skalierung({1.16f, 0.24f, 1.18f}), 0x32312D);
            schiebe(lage * verschiebung({seite * 1.90f, 0.18f, 0.0f}) * skalierung({0.14f, 0.42f, 1.04f}), 0x9E1914);
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, 0.08f, 0.0f}) * skalierung({1.18f, 0.58f, 1.18f}), 0x20201E); // Unterarm-Panzer
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.28f, 1.10f}), 0x131416); // Stahlhandschuh
        } else if (art == TeilArt::OberschenkelLinks || art == TeilArt::OberschenkelRechts) {
            const float seite = art == TeilArt::OberschenkelLinks ? 0.34f : -0.34f;
            schiebe(lage * verschiebung({seite, 0.04f, 0.08f}) * skalierung({0.46f, 0.72f, 0.82f}), 0x1F1F1D); // Oberschenkel-Platte
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.34f, 0.46f}) * skalierung({0.98f, 0.30f, 0.28f}), 0x191918); // schwerer Knieschoner
            schiebe(lage * verschiebung({0.0f, -0.06f, 0.26f}) * skalierung({1.12f, 0.66f, 0.82f}), 0x252422); // Beinschiene
            schiebe(lage * verschiebung({0.0f, -0.32f, 0.52f}) * skalierung({0.78f, 0.10f, 0.08f}), 0xE2A41C); // Warnstreifen
        } else if (art == TeilArt::FussLinks || art == TeilArt::FussRechts) {
            schiebe(lage * verschiebung({0.0f, -0.05f, 0.36f}) * skalierung({1.06f, 0.86f, 0.38f}), 0x242422); // Stahlkappe
        }
    } else if (typ == GegnerTyp::Infiltrator) {
        // Infiltrator (24.11.2026): Sturmhaube, türkis schimmernde Brille, flaches Brustgeschirr, Messer am Bein.
        if (art == TeilArt::Helm) {
            schiebe(lage * verschiebung({0.0f, -0.55f, -0.02f}) * skalierung({0.98f, 1.60f, 0.98f}), 0x101214);        // Haube
        } else if (art == TeilArt::Kopf) {
            schiebe(lage * verschiebung({0.0f, 0.14f, 0.47f}) * skalierung({0.86f, 0.22f, 0.16f}), 0x2CC7B0, Form::Fase, true); // Brille
        } else if (art == TeilArt::Brust) {
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.04f}) * skalierung({1.04f, 0.62f, 1.10f}), 0x23282D);          // Brustgeschirr
            schiebe(lage * verschiebung({0.0f, 0.12f, 0.0f}) * drehungZ(0.6f) * skalierung({1.26f, 0.09f, 1.14f}), 0x0F1113); // Schulterriemen
        } else if (art == TeilArt::OberschenkelLinks) {
            schiebe(lage * verschiebung({0.56f, 0.10f, 0.0f}) * skalierung({0.26f, 0.56f, 0.34f}), 0x0E0F10);          // Messerscheide
            schiebe(lage * verschiebung({0.56f, 0.44f, 0.0f}) * skalierung({0.20f, 0.20f, 0.24f}), 0x8C9298);          // Messergriff
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.08f, 0.28f, 1.08f}), 0x0E0F10);          // Handschuh
        }
    } else if (typ == GegnerTyp::Grenadier) {
        // Grenadier (24.11.2026): quer über der Brust ein Gurt mit 40-mm-Granaten, großer Rucksack, Gehörschutz.
        if (art == TeilArt::Brust) {
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.02f}) * skalierung({1.08f, 0.90f, 1.16f}), 0x4A5633);          // Weste
            for (int i = 0; i < 5; ++i) {
                const float t = static_cast<float>(i) - 2.0f;
                schiebe(lage * verschiebung({0.17f * t, 0.11f * t, 0.60f}) * skalierung({0.13f, 0.24f, 0.20f}), 0xB89A3C,
                        Form::Zylinder); // Granaten
            }
            schiebe(lage * verschiebung({0.0f, 0.0f, -0.66f}) * skalierung({0.86f, 0.90f, 0.52f}), 0x39422A);          // Rucksack
        } else if (art == TeilArt::Helm) {
            schiebe(lage * verschiebung({0.0f, -0.56f, 0.46f}) * skalierung({0.86f, 0.38f, 0.18f}), 0x4A3A1C, Form::Fase, true); // Brille
            for (float seite : {0.52f, -0.52f}) {
                schiebe(lage * verschiebung({seite, -0.75f, 0.0f}) * skalierung({0.16f, 0.90f, 0.46f}), 0x23271B);     // Gehörschutz
            }
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.30f, 1.10f}), 0x1D1E21);          // Handschuh
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.32f, 0.36f}) * skalierung({0.98f, 0.28f, 0.45f}), 0x23271B);          // Knieschoner
        }
    } else if (typ == GegnerTyp::Sniper) {
        // Sniper (24.11.2026): Tarnanzug mit Fransen, Schlapphut mit breiter Krempe und Nackenschleier.
        if (art == TeilArt::Helm) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.62f, 0.22f, 1.62f}), 0x4B5230);          // Krempe
            schiebe(lage * verschiebung({0.0f, -1.20f, -0.50f}) * skalierung({1.10f, 1.50f, 0.20f}), 0x55582F);        // Nackenschleier
        } else if (art == TeilArt::Brust) {
            schiebe(lage * verschiebung({0.0f, 0.30f, -0.06f}) * skalierung({1.30f, 0.50f, 1.40f}), 0x4E5030);         // Umhang über den Schultern
            for (int i = 0; i < 6; ++i) {
                const float x = -0.50f + 0.20f * static_cast<float>(i);
                const float tiefe = i % 2 == 0 ? 0.56f : -0.56f;
                const float schraeg = 0.25f * static_cast<float>(i % 3 - 1);
                schiebe(lage * verschiebung({x, -0.10f - 0.06f * static_cast<float>(i % 2), tiefe}) * drehungZ(schraeg) *
                            skalierung({0.16f, 0.55f, 0.10f}),
                        i % 2 == 0 ? 0x6A6A3A : 0x3F4526); // Fransen
            }
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            schiebe(lage * verschiebung({0.0f, 0.10f, 0.0f}) * skalierung({1.30f, 0.70f, 1.30f}), 0x5F6036);
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.08f, 0.28f, 1.08f}), 0x2A2B1E);          // Handschuh
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.20f, 0.10f}) * skalierung({1.20f, 0.40f, 1.20f}), 0x55582F);
        }
    } else if (typ == GegnerTyp::Bomber) {
        // Sprengläufer: dunkle Sprengstoffweste mit C4-Blöcken, Kabeln, leuchtender roter LED, Stirnband & Handzünder.
        auto leuchte = [&](const Mat4& m, unsigned int farbe) {
            if (lebend) welt.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, Form::Fase));
            else welt.push_back(macheInstanzAusgeblendet(m, farbe, ausblendung, Form::Fase));
        };
        if (art == TeilArt::Brust) {
            // Schwere dunkle Trägerweste
            schiebe(lage * verschiebung({0.0f, 0.00f, 0.02f}) * skalierung({1.10f, 0.92f, 1.18f}), 0x232529);
            // Vier helle C4-Sprengstoffblöcke quer über die Brust + Haltegurte
            for (int i = 0; i < 4; ++i) {
                const float x = -0.32f + 0.213f * static_cast<float>(i);
                schiebe(lage * verschiebung({x, -0.04f, 0.62f}) * skalierung({0.17f, 0.46f, 0.22f}), 0xA99662);
            }
            schiebe(lage * verschiebung({0.0f, 0.10f, 0.66f}) * skalierung({0.98f, 0.09f, 0.18f}), 0x16181B); // Haltegurt oben
            schiebe(lage * verschiebung({0.0f, -0.20f, 0.66f}) * skalierung({0.98f, 0.09f, 0.18f}), 0x16181B); // Haltegurt unten
            // Rote und gelbe Zündkabel über die Blöcke
            schiebe(lage * verschiebung({0.0f, 0.24f, 0.66f}) * skalierung({0.78f, 0.05f, 0.10f}), 0xD42820);
            schiebe(lage * verschiebung({0.0f, -0.04f, 0.72f}) * skalierung({0.72f, 0.04f, 0.06f}), 0xE2B224);
            // Zentraler Zünderkasten mit hell leuchtender roter Warn-LED auf der Brust
            schiebe(lage * verschiebung({0.0f, 0.28f, 0.64f}) * skalierung({0.26f, 0.20f, 0.18f}), 0x141618);
            leuchte(lage * verschiebung({0.0f, 0.29f, 0.75f}) * skalierung({0.12f, 0.10f, 0.06f}), 0xFF2818);
            // Zwei zusätzliche Sprengpakete am Rücken
            schiebe(lage * verschiebung({-0.18f, -0.02f, -0.64f}) * skalierung({0.28f, 0.50f, 0.24f}), 0x9C8957);
            schiebe(lage * verschiebung({0.18f, -0.02f, -0.64f}) * skalierung({0.28f, 0.50f, 0.24f}), 0x9C8957);
            schiebe(lage * verschiebung({0.0f, 0.00f, -0.72f}) * skalierung({0.76f, 0.08f, 0.12f}), 0x16181B);
        } else if (art == TeilArt::Helm) {
            // Rotes Stirnband mit Knoten & flatterndem Band hinten
            schiebe(lage * verschiebung({0.0f, -0.35f, 0.0f}) * skalierung({1.06f, 0.58f, 1.06f}), 0xA8221B);
            schiebe(lage * verschiebung({0.0f, -0.62f, -0.58f}) * drehungX(0.45f) * skalierung({0.24f, 1.05f, 0.16f}), 0x8F1B15);
        } else if (art == TeilArt::UnterarmRechts) {
            // Dunkler Handschuh + Handzünder mit rotem Knopf in der erhobenen rechten Hand
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.30f, 1.10f}), 0x1A1C1F);
            schiebe(lage * verschiebung({0.0f, -0.62f, 0.10f}) * skalierung({0.46f, 0.36f, 0.36f}), 0x16181B);
            leuchte(lage * verschiebung({0.0f, -0.74f, 0.24f}) * skalierung({0.20f, 0.16f, 0.16f}), 0xFF2818);
        } else if (art == TeilArt::UnterarmLinks) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.30f, 1.10f}), 0x1A1C1F);
        }
    } else if (typ == GegnerTyp::Schildtraeger) {
        // Schildträger (Breacher): taktische Einsatzweste, Schulterschutz, dunkler Einsatzhelm mit Brille, Knieschoner.
        if (art == TeilArt::Brust) {
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.02f}) * skalierung({1.10f, 0.94f, 1.18f}), 0x1C222B); // taktische Weste
            schiebe(lage * verschiebung({0.0f, 0.04f, -0.58f}) * skalierung({0.76f, 0.72f, 0.34f}), 0x171C23); // Rückenpack
            schiebe(lage * verschiebung({0.0f, 0.50f, -0.02f}) * skalierung({0.88f, 0.18f, 0.92f}), 0x151A21); // Kragen
        } else if (art == TeilArt::Helm) {
            schiebe(lage * verschiebung({0.0f, -0.54f, 0.46f}) * skalierung({0.86f, 0.36f, 0.18f}), 0x2A4C66, Form::Fase, true); // Brille
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.50f}) * skalierung({0.32f, 0.42f, 0.14f}), 0x13171D); // NVG-Halter
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            const float seite = art == TeilArt::OberarmLinks ? 0.16f : -0.16f;
            schiebe(lage * verschiebung({seite, 0.22f, 0.0f}) * skalierung({1.24f, 0.52f, 1.20f}), 0x1E252F); // Schulterschutz
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.08f, 0.28f, 1.08f}), 0x141619); // Handschuh
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.32f, 0.36f}) * skalierung({0.98f, 0.28f, 0.45f}), 0x1A2028); // Knieschoner
            schiebe(lage * verschiebung({0.0f, -0.34f, 0.0f}) * skalierung({1.08f, 0.34f, 1.08f}), 0x14171B); // Stiefelschaft
        }
    } else if (typ == GegnerTyp::Pyromane) {
        // Pyromane (Phase 1 Boss): auffälliger gelb-schwarzer Hitzeschutz-Anzug, Helm mit dunklem getöntem Visier,
        // Atemschlauch, schwarze Gefahrgut-Streifen & schwere Hitzeschutz-Handschuhe (Rückentank separat in szene_bosse.cpp!).
        if (art == TeilArt::Brust) {
            // Gelb-schwarze Hitzeschutz-Brustpanzerung + hoher isolierter Kragen + schwarze Warnbalken
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.03f}) * skalierung({1.10f, 0.94f, 1.16f}), 0xE2A816);
            schiebe(lage * verschiebung({0.0f, 0.04f, 0.54f}) * skalierung({0.82f, 0.72f, 0.16f}), 0x1B1D20); // schwarze Frontplatte
            schiebe(lage * verschiebung({0.0f, 0.24f, 0.62f}) * skalierung({0.72f, 0.10f, 0.05f}), 0xF2B818); // gelber Bruststreifen
            schiebe(lage * verschiebung({0.0f, -0.14f, 0.62f}) * skalierung({0.72f, 0.10f, 0.05f}), 0xF2B818);
            schiebe(lage * verschiebung({0.0f, 0.52f, 0.02f}) * skalierung({0.90f, 0.20f, 0.94f}), 0x1E2024); // isolierter Kragen
            // Schwarze Schultergurte (halten den schweren Drucktank auf dem Rücken!)
            for (float sx : {-0.30f, 0.30f}) {
                schiebe(lage * verschiebung({sx, 0.08f, 0.0f}) * skalierung({0.14f, 0.96f, 1.24f}), 0x181A1D);
            }
            // Gerippter Atemschlauch vorn rechts hoch zur Maske
            schiebe(lage * verschiebung({-0.20f, 0.38f, 0.54f}) * drehungZ(0.28f) * skalierung({0.12f, 0.42f, 0.12f}),
                    0x17191C, Form::Zylinder);
        } else if (art == TeilArt::Helm) {
            // Geschlossener gelber Hitzeschutz-Helm mit großem dunklem/getöntem Visier & Gasmasken-Filtern
            schiebe(lage * verschiebung({0.0f, -0.26f, 0.02f}) * skalierung({1.08f, 1.48f, 1.10f}), 0xE2A816);
            schiebe(lage * verschiebung({0.0f, -0.34f, 0.52f}) * skalierung({0.90f, 0.78f, 0.22f}), 0x17191C); // Visierrahmen
            // Großes dunkel getöntes Hitzeschutz-Visier (glänzendes Glas!)
            schiebe(lage * verschiebung({0.0f, -0.18f, 0.62f}) * skalierung({0.80f, 0.48f, 0.10f}), 0x2B2012, Form::Fase, true);
            // Schwarzer Helmkamm + zwei seitliche Atemschutz-Filterkapseln
            schiebe(lage * verschiebung({0.0f, 0.48f, -0.02f}) * skalierung({0.26f, 0.18f, 0.96f}), 0x1B1D20);
            for (float sx : {-0.50f, 0.50f}) {
                schiebe(lage * verschiebung({sx, -0.60f, 0.36f}) * drehungZ(0.5f * PI) * skalierung({0.26f, 0.18f, 0.26f}),
                        0x202226, Form::Zylinder);
            }
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            const float seite = art == TeilArt::OberarmLinks ? 0.18f : -0.18f;
            schiebe(lage * verschiebung({seite, 0.22f, 0.0f}) * skalierung({1.26f, 0.52f, 1.24f}), 0x1B1D20); // schwarzer Schulterpanzer
            schiebe(lage * verschiebung({seite * 1.4f, 0.22f, 0.0f}) * skalierung({0.20f, 0.18f, 1.10f}), 0xF0B618);
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.26f, 0.0f}) * skalierung({1.16f, 0.56f, 1.16f}), 0x17191C); // Hitzeschutz-Stulpe
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.32f, 0.38f}) * skalierung({1.02f, 0.30f, 0.44f}), 0x17191C); // Knieschoner
            schiebe(lage * verschiebung({0.0f, -0.24f, 0.0f}) * skalierung({1.12f, 0.46f, 1.12f}), 0x191B1E); // Stiefelschaft
            schiebe(lage * verschiebung({0.0f, -0.12f, 0.48f}) * skalierung({0.84f, 0.10f, 0.10f}), 0xE2A816); // gelber Streifen
        }
    } else if (typ == GegnerTyp::Phantom) {
        // Phantom (Phase 1 Boss): schlanke dunkle Elite-Kommando-Rüstung + markantes glühendes 3-fach Nachtsicht-Visier (NVG)!
        auto leuchte = [&](const Mat4& m, unsigned int farbe, Form form = Form::Zylinder) {
            if (lebend) welt.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, form));
            else welt.push_back(macheInstanzAusgeblendet(m, 0x102824, ausblendung, form));
        };
        if (art == TeilArt::Helm) {
            // Dunkler Stealth-Helm mit Sturmhaube + markante 3-fach NVG-Röhren vorn (grün-cyan glühend!)
            schiebe(lage * verschiebung({0.0f, -0.45f, -0.02f}) * skalierung({1.02f, 1.50f, 1.02f}), 0x12151C);
            // NVG-Montagebrücke auf der Stirn
            schiebe(lage * verschiebung({0.0f, -0.22f, 0.52f}) * skalierung({0.92f, 0.24f, 0.24f}), 0x1C222D);
            // 3 markante glühende NVG-Optik-Linsen (Mitte leicht höher, links/rechts flankierend -> ikonische Silhouette!)
            const float nvgX[3] = {-0.28f, 0.0f, 0.28f};
            const float nvgY[3] = {-0.38f, -0.20f, -0.38f};
            for (int n = 0; n < 3; ++n) {
                schiebe(lage * verschiebung({nvgX[n], nvgY[n], 0.60f}) * drehungX(0.5f * PI) *
                            skalierung({0.24f, 0.28f, 0.24f}),
                        0x151922, Form::Zylinder);
                leuchte(lage * verschiebung({nvgX[n], nvgY[n], 0.74f}) * drehungX(0.5f * PI) *
                            skalierung({0.19f, 0.06f, 0.19f}),
                        n == 1 ? 0x4CFFE0 : 0x26FFAE, Form::Zylinder);
            }
        } else if (art == TeilArt::Brust) {
            // Schlanke dunkle Komposit-Rüstung + hoher Taktik-Kragen + dezenter Cyan-Akzent
            schiebe(lage * verschiebung({0.0f, 0.04f, 0.03f}) * skalierung({1.06f, 0.88f, 1.14f}), 0x1B222E);
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.54f}) * skalierung({0.78f, 0.64f, 0.14f}), 0x141922);
            schiebe(lage * verschiebung({0.0f, 0.48f, 0.04f}) * skalierung({0.84f, 0.18f, 0.88f}), 0x11141B); // Stealth-Schal/Kragen
            leuchte(lage * verschiebung({0.0f, 0.24f, 0.62f}) * skalierung({0.24f, 0.045f, 0.04f}), 0x28FFCC, Form::Quader);
            schiebe(lage * verschiebung({0.0f, -0.44f, 0.0f}) * skalierung({1.08f, 0.14f, 1.16f}), 0x0F1218); // Gürtel
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            const float seite = art == TeilArt::OberarmLinks ? 0.15f : -0.15f;
            schiebe(lage * verschiebung({seite, 0.20f, 0.0f}) * skalierung({1.16f, 0.46f, 1.14f}), 0x161C26);
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.0f}) * skalierung({1.14f, 0.56f, 1.14f}), 0x181F2A); // Armschiene
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.06f, 0.28f, 1.06f}), 0x0E1015);
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.30f, 0.34f}) * skalierung({0.94f, 0.26f, 0.40f}), 0x161B24);
            schiebe(lage * verschiebung({0.0f, -0.14f, 0.18f}) * skalierung({1.08f, 0.54f, 0.90f}), 0x141820);
        }
    } else if (typ == GegnerTyp::Techniker) {
        // Techniker / Pionier (Phase 1 Boss): Söldner-Ingenieur mit Antennen-Rucksack (blinkende LED!),
        // taktischem Tablet-Arm (leuchtendes Display links!) und Technik-Visier am Helm.
        auto leuchte = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase) {
            if (lebend) welt.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, form));
            else welt.push_back(macheInstanzAusgeblendet(m, 0x12262E, ausblendung, form));
        };
        const bool ledAn = std::fmod(zeit, 0.85f) < 0.45f;
        if (art == TeilArt::Brust) {
            // Ingenieur-Einsatzweste mit Werkzeug-/Gadget-Taschen vorn
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.03f}) * skalierung({1.10f, 0.92f, 1.18f}), 0x36424B);
            for (int i = -1; i <= 1; ++i) {
                schiebe(lage * verschiebung({0.26f * static_cast<float>(i), -0.12f, 0.58f}) * skalierung({0.20f, 0.30f, 0.20f}),
                        i == 0 ? 0x8A6F3E : 0x262E36); // Werkzeug- & Modultaschen
            }
            schiebe(lage * verschiebung({0.0f, 0.22f, 0.58f}) * skalierung({0.58f, 0.10f, 0.06f}), 0xD89820); // gelb-oranger Pionier-Streifen
            // Markanter Antennen-Rucksack (Funk- & Drohnen-Relais mit 2 Antennen + blinkender LED!)
            schiebe(lage * verschiebung({0.0f, 0.02f, -0.66f}) * skalierung({0.84f, 0.88f, 0.48f}), 0x232A32);
            schiebe(lage * verschiebung({0.0f, 0.10f, -0.90f}) * skalierung({0.64f, 0.52f, 0.14f}), 0x323C46); // Relais-Modul
            leuchte(lage * verschiebung({-0.18f, 0.26f, -0.97f}) * skalierung({0.14f, 0.09f, 0.05f}),
                    ledAn ? 0x32E8FF : 0x145066); // blinkende Relais-LED
            leuchte(lage * verschiebung({0.18f, 0.26f, -0.97f}) * skalierung({0.14f, 0.09f, 0.05f}), 0xFF9C24);
            // Lange Funkantenne (links oben) + dickere Drohnen-Steuerantenne (rechts oben) mit blinkender Spitze
            schiebe(lage * verschiebung({0.30f, 0.85f, -0.74f}) * skalierung({0.05f, 1.15f, 0.05f}), 0x16191D, Form::Zylinder);
            leuchte(lage * verschiebung({0.30f, 1.44f, -0.74f}) * skalierung({0.10f, 0.10f, 0.10f}),
                    ledAn ? 0x3AF0FF : 0xFF8C1A, Form::Zylinder);
            schiebe(lage * verschiebung({-0.28f, 0.68f, -0.74f}) * skalierung({0.08f, 0.72f, 0.08f}), 0x1D232A, Form::Zylinder);
        } else if (art == TeilArt::Helm) {
            // Ingenieur-Helm mit Gehörschutz-Headset & leuchtendem taktischem HUD-Monokel vorn rechts
            schiebe(lage * verschiebung({0.0f, 0.06f, 0.50f}) * skalierung({0.36f, 0.36f, 0.16f}), 0x1C222A);
            for (float seite : {0.52f, -0.52f}) {
                schiebe(lage * verschiebung({seite, -0.68f, 0.0f}) * skalierung({0.16f, 0.82f, 0.44f}), 0x1F252C); // Headset
            }
            // Taktisches Cyan-HUD-Visier / Monokel vor dem Auge
            leuchte(lage * verschiebung({-0.24f, -0.52f, 0.52f}) * skalierung({0.42f, 0.26f, 0.12f}), 0x36EAFF, Form::Fase);
            schiebe(lage * verschiebung({0.24f, -0.52f, 0.48f}) * skalierung({0.38f, 0.26f, 0.14f}), 0x223848, Form::Fase, true);
        } else if (art == TeilArt::UnterarmLinks) {
            // Taktischer Tablet-Arm: robustes Arm-Tablet mit großem leuchtendem Cyan-Display!
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.28f, 1.10f}), 0x1B1E22); // Handschuh
            schiebe(lage * verschiebung({0.46f, 0.02f, 0.26f}) * drehungY(0.55f) * skalierung({0.42f, 0.72f, 1.25f}),
                    0x1D232B); // robustes Tablet-Gehäuse
            leuchte(lage * verschiebung({0.64f, 0.02f, 0.34f}) * drehungY(0.55f) * skalierung({0.14f, 0.58f, 1.06f}),
                    0x2EE8FF, Form::Fase); // helles Cyan-Taktik-Display
            leuchte(lage * verschiebung({0.70f, 0.14f, 0.38f}) * drehungY(0.55f) * skalierung({0.06f, 0.12f, 0.72f}),
                    0xB8FBFF, Form::Quader); // Datenzeile auf Display
        } else if (art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.28f, 1.10f}), 0x1B1E22); // Handschuh
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.32f, 0.36f}) * skalierung({1.00f, 0.28f, 0.46f}), 0x222830); // Knieschoner
            schiebe(lage * verschiebung({0.0f, -0.34f, 0.0f}) * skalierung({1.08f, 0.34f, 1.08f}), 0x1A1E24); // Stiefelschaft
        }
    } else if (typ == GegnerTyp::KommandantVex) {
        // Kommandant VEX (Phase 2 BIG BOSS, ~5,5 m Gigant-Exo-Anzug): massiver Torso, Twin-Jetpack-Triebwerke,
        // hydraulische Exo-Beinstreben, breite Schulterplatten & gepanzerter Helm (skaliert sauber über `lage`).
        // Das phasenabhängige glühende Visier, Overdrive-Glühen und die 4 absprengbaren Module zeichnet szene_vex.cpp!
        if (art == TeilArt::Brust) {
            // Massiver innerer Exo-Rahmen + hoher gepanzerter Kommandanten-Kragen
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.02f}) * skalierung({1.06f, 0.96f, 1.08f}), 0x1E2530);
            schiebe(lage * verschiebung({0.0f, 0.54f, 0.02f}) * skalierung({0.90f, 0.24f, 0.94f}), 0x161B23); // Kragen
            schiebe(lage * verschiebung({0.0f, 0.55f, 0.46f}) * skalierung({0.70f, 0.22f, 0.14f}), 0x242C38); // Kinnschutz
            // Schweres Rücken-Jetpack mit 2 schrägen Raketendüsen-Triebwerken + Rücken-Kühlrippen
            schiebe(lage * verschiebung({0.0f, 0.04f, -0.62f}) * skalierung({0.88f, 0.92f, 0.40f}), 0x1A2029);
            for (float sx : {-0.28f, 0.28f}) {
                schiebe(lage * verschiebung({sx, 0.02f, -0.78f}) * skalierung({0.26f, 0.66f, 0.26f}), 0x2A323F, Form::Zylinder);
                schiebe(lage * verschiebung({sx, -0.38f, -0.78f}) * skalierung({0.30f, 0.24f, 0.30f}), 0x151920, Form::Kegelstumpf);
            }
            schiebe(lage * verschiebung({0.0f, 0.18f, -0.84f}) * skalierung({0.34f, 0.42f, 0.08f}), 0x323B48); // Reaktor-Deckel hinten
            schiebe(lage * verschiebung({0.36f, 0.64f, -0.72f}) * skalierung({0.045f, 0.66f, 0.045f}), 0x161A20, Form::Zylinder); // Kommando-Antenne
        } else if (art == TeilArt::Helm) {
            // Gepanzerter Kommandanten-Exo-Helm: markante Stirnblende, Wangenpanzer, Helmkamm & Atemgitter
            schiebe(lage * verschiebung({0.0f, -0.02f, 0.47f}) * skalierung({0.94f, 0.92f, 0.20f}), 0x151920);
            schiebe(lage * verschiebung({0.0f, 0.30f, 0.54f}) * skalierung({0.98f, 0.24f, 0.18f}), 0x262F3C); // Stirnpanzer
            schiebe(lage * verschiebung({0.0f, 0.52f, -0.02f}) * skalierung({0.26f, 0.20f, 0.98f}), 0x2B3442); // Kommandanten-Helmkamm
            schiebe(lage * verschiebung({0.0f, 0.60f, -0.02f}) * skalierung({0.12f, 0.07f, 0.92f}), 0xC8962A); // goldener Rang-Kamm
            // Abgeschaltetes dunkles Visier-Glas für tote Körper (lebend übermalt fuegeVexExoExtrasHinzu mit Phasen-Glühen)
            if (!lebend) {
                schiebe(lage * verschiebung({0.0f, 0.05f, 0.58f}) * skalierung({0.80f, 0.16f, 0.06f}), 0x221614);
            }
            // Kiefer-Panzerung & seitliche Atem-Module
            for (int r = -1; r <= 1; ++r) {
                schiebe(lage * verschiebung({0.0f, -0.26f + 0.085f * static_cast<float>(r), 0.57f}) *
                            skalierung({0.48f, 0.045f, 0.08f}),
                        0x303946);
            }
            for (float sx : {-0.48f, 0.48f}) {
                schiebe(lage * verschiebung({sx, -0.20f, 0.28f}) * drehungZ(0.5f * PI) * skalierung({0.22f, 0.14f, 0.22f}),
                        0x242C38, Form::Zylinder);
            }
        } else if (art == TeilArt::Huefte) {
            // Schwerer Exo-Hüftgurt + gepanzerter Frontschurz + seitliche Hydraulik-Gelenke
            schiebe(lage * verschiebung({0.0f, -0.08f, 0.48f}) * skalierung({0.66f, 0.94f, 0.18f}), 0x181E27);
            schiebe(lage * verschiebung({0.0f, -0.32f, 0.57f}) * skalierung({0.56f, 0.12f, 0.05f}), 0xC8962A);
            for (float sx : {-0.54f, 0.54f}) {
                schiebe(lage * verschiebung({sx, -0.04f, 0.0f}) * skalierung({0.18f, 0.88f, 0.88f}), 0x252D39);
            }
        } else if (art == TeilArt::OberarmLinks || art == TeilArt::OberarmRechts) {
            // Ausladende mehrschichtige Kommandanten-Schulterplatten mit Gold-Trim
            const float seite = art == TeilArt::OberarmLinks ? 0.22f : -0.22f;
            schiebe(lage * verschiebung({seite, 0.24f, 0.0f}) * skalierung({1.40f, 0.58f, 1.32f}), 0x1D242E);
            schiebe(lage * verschiebung({seite * 1.45f, 0.34f, 0.0f}) * skalierung({1.18f, 0.24f, 1.22f}), 0x2F3846);
            schiebe(lage * verschiebung({seite * 1.92f, 0.18f, 0.0f}) * skalierung({0.14f, 0.44f, 1.06f}), 0xC8962A);
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, 0.08f, 0.0f}) * skalierung({1.22f, 0.62f, 1.22f}), 0x222934);
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.12f, 0.28f, 1.12f}), 0x14171D);
        } else if (art == TeilArt::OberschenkelLinks || art == TeilArt::OberschenkelRechts) {
            // Hydraulische Exo-Beinstrebe außen + Oberschenkel-Panzerplatte
            const float seite = art == TeilArt::OberschenkelLinks ? 0.46f : -0.46f;
            schiebe(lage * verschiebung({seite * 0.72f, 0.02f, 0.12f}) * skalierung({0.48f, 0.76f, 0.86f}), 0x1E2530);
            schiebe(lage * verschiebung({seite * 1.18f, 0.0f, 0.0f}) * skalierung({0.20f, 0.96f, 0.22f}), 0x4C5664, Form::Zylinder); // Hydraulik-Kolben
            schiebe(lage * verschiebung({seite * 1.18f, 0.18f, 0.0f}) * skalierung({0.28f, 0.42f, 0.28f}), 0x252D38, Form::Zylinder); // Zylinder-Hülse
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            // Exo-Beinschiene, schwerer Kniepanzer & äußere Hydraulik-Strebe
            const float seite = art == TeilArt::UnterschenkelLinks ? 0.50f : -0.50f;
            schiebe(lage * verschiebung({0.0f, 0.34f, 0.46f}) * skalierung({1.02f, 0.32f, 0.30f}), 0x181D25); // Kniepanzer
            schiebe(lage * verschiebung({0.0f, -0.06f, 0.26f}) * skalierung({1.16f, 0.68f, 0.86f}), 0x242C38); // Beinschiene
            schiebe(lage * verschiebung({seite, -0.02f, -0.04f}) * skalierung({0.20f, 0.94f, 0.20f}), 0x525D6C, Form::Zylinder); // Exo-Strebe
            schiebe(lage * verschiebung({0.0f, -0.32f, 0.54f}) * skalierung({0.80f, 0.10f, 0.08f}), 0xC8962A); // Gold-Warnstreifen
        } else if (art == TeilArt::FussLinks || art == TeilArt::FussRechts) {
            // Schwere Exo-Sprungstiefel mit Schubdüsen-Sohle
            schiebe(lage * verschiebung({0.0f, -0.04f, 0.36f}) * skalierung({1.10f, 0.88f, 0.42f}), 0x252D38);
            schiebe(lage * verschiebung({0.0f, -0.18f, -0.32f}) * skalierung({0.88f, 0.52f, 0.38f}), 0x1B212A);
        }
    } else {
        // Söldner: taktische Weste mit 3 Magazintaschen, Funk-Rucksack, Helm mit Halterung & Brille, Handschuhe, Knieschoner.
        if (art == TeilArt::Brust) {
            schiebe(lage * verschiebung({0.0f, 0.02f, 0.02f}) * skalierung({1.08f, 0.88f, 1.16f}), 0x5D4530); // Weste
            for (int i = -1; i <= 1; ++i) {
                schiebe(lage * verschiebung({0.25f * static_cast<float>(i), -0.10f, 0.58f}) * skalierung({0.20f, 0.32f, 0.22f}),
                        0x463424); // Magazintaschen
            }
            schiebe(lage * verschiebung({0.0f, 0.04f, -0.58f}) * skalierung({0.66f, 0.66f, 0.34f}), 0x3C352B); // Kleiner Rucksack
            schiebe(lage * verschiebung({0.26f, 0.46f, -0.62f}) * skalierung({0.04f, 0.62f, 0.06f}), 0x1A1B1C, Form::Zylinder); // Antenne
        } else if (art == TeilArt::Helm) {
            schiebe(lage * verschiebung({0.0f, 0.04f, 0.50f}) * skalierung({0.30f, 0.46f, 0.16f}), 0x17191B); // Nachtsicht-Halterung
            schiebe(lage * verschiebung({0.0f, -0.56f, 0.46f}) * skalierung({0.86f, 0.38f, 0.18f}), 0x1B2D3B, Form::Fase, true); // Brille
        } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
            schiebe(lage * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.30f, 1.10f}), 0x1D1E21); // Handschuh
        } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
            schiebe(lage * verschiebung({0.0f, 0.32f, 0.36f}) * skalierung({0.98f, 0.28f, 0.45f}), 0x1E2022); // Knieschoner
            schiebe(lage * verschiebung({0.0f, -0.34f, 0.0f}) * skalierung({1.08f, 0.34f, 1.08f}), 0x1A1B1D); // Stiefelschaft
        }
    }
}

// Zeichnet den ballistischen Schild eines lebenden Schildträgers exakt nach berechneSchild() (Trefferzonen = Aussehen).
void fuegeSchildHinzu(std::vector<Instanz>& welt, const SoldatZustand& soldat) {
    const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
    const float blitz = soldat.trefferBlitz;
    auto stahl = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase) {
        welt.push_back(macheInstanz(m, helleAuf(farbe, 0.45f * blitz), InstanzArt::Warm, form));
    };

    // Die 4 Stahlplatten-Teile rund um das Sichtfenster (identisch zu den Trefferzonen im Spielkern).
    constexpr unsigned int PLATTE = 0x1C2128;
    constexpr unsigned int RAHMEN = 0x2B333E;
    stahl(sg.platteUnten, PLATTE);
    stahl(sg.platteOben, PLATTE);
    stahl(sg.platteLinks, PLATTE);
    stahl(sg.platteRechts, PLATTE);

    // Verstärkungs-Streben, taktischer blauer/weißer Einsatzstreifen & Sichtfenster-Rahmen (sauber vor der Platte, kein Z-Fighting).
    const Mat4& r = sg.rahmen;
    stahl(r * verschiebung({0.0f, 0.345f, 0.030f}) * skalierung({0.58f, 0.032f, 0.012f}), RAHMEN);  // Querstrebe unter Fenster
    stahl(r * verschiebung({0.0f, 0.612f, 0.030f}) * skalierung({0.58f, 0.026f, 0.012f}), RAHMEN);  // Querstrebe über Fenster
    stahl(r * verschiebung({0.0f, -0.635f, 0.030f}) * skalierung({0.58f, 0.045f, 0.012f}), RAHMEN); // Fußkante
    stahl(r * verschiebung({0.0f, 0.14f, 0.030f}) * skalierung({0.56f, 0.075f, 0.008f}), 0x2E6DA4); // blauer Taktik-Streifen
    stahl(r * verschiebung({0.0f, 0.075f, 0.030f}) * skalierung({0.42f, 0.022f, 0.008f}), 0xD4DCE4);// heller Kontraststreifen
    stahl(r * verschiebung({0.0f, -0.30f, 0.030f}) * skalierung({0.48f, 0.028f, 0.010f}), RAHMEN);  // untere Rippe
    // Haltegriff auf der Rückseite (für die linke Hand).
    stahl(r * verschiebung({0.06f, 0.04f, -0.055f}) * skalierung({0.045f, 0.24f, 0.055f}), 0x13161A);

    // Sichtfenster: intakt = helles, glänzendes ballistisches Panzerglas; zerstört = offener Durchschuss-Schlitz mit Eck-Scherben.
    if (soldat.schildFenster) {
        welt.push_back(macheInstanz(sg.fenster, 0x6EBEE0, InstanzArt::Glas, Form::Fase));
        // Schräger Lichtreflex auf der Scheibe, damit das intakte Glas sofort ins Auge fällt.
        welt.push_back(macheInstanz(r * verschiebung({-0.04f, 0.48f, 0.017f}) * drehungZ(0.62f) *
                                        skalierung({0.024f, 0.15f, 0.004f}),
                                    0xB6E6FA, InstanzArt::Glas, Form::Fase));
    } else {
        // Zerbrochen: kleine Glasscherben in den unteren Ecken des Ausschnitts (Mitte komplett frei für Kopfschüsse!).
        welt.push_back(macheInstanz(r * verschiebung({0.115f, 0.395f, 0.0f}) * drehungZ(-0.35f) *
                                        skalierung({0.045f, 0.040f, 0.014f}),
                                    0x5FA8C4, InstanzArt::Glas, Form::Keil));
        welt.push_back(macheInstanz(r * verschiebung({-0.115f, 0.395f, 0.0f}) * drehungZ(0.35f) *
                                        skalierung({0.045f, 0.040f, 0.014f}),
                                    0x5FA8C4, InstanzArt::Glas, Form::Keil));
    }
}

} // namespace szene_intern

namespace {

// Waffen der Gegner (M5a, Ammars Wunsch vom 22.11.2026): Statt eines einfachen Quaders tragen sie das Modell
// einer echten Waffe (Sturmgewehr, Schrotflinte bzw. schweres MG mit schwerem Lauf, Trommelmagazin und Zweibein).
// Nur fürs Aussehen: Im Spielkern bleibt die Waffe ein Quader; das Modell wird in diesen Quader eingepasst.
constexpr const char* MG_BAU = "lauf=lauf_schwer,magazin=magazin_trommel,unterlauf=zweibein";
// Söldner, Stürmer, Gepanzerter, Juggernaut (M249/Minigun), Infiltrator (MP+SD), Grenadier (M32 GL),
// Sniper (L115A3), Bomber (ohne Schusswaffe), Schildträger (Pistole),
// Phase-1-Bosse: Pyromane (M2-Flammenwerfer-Prop), Phantom (ohne Schusswaffe: Shurikens + Katana), Techniker (kompakte MP). Länge in Metern.
constexpr float GEGNER_WAFFEN_LAENGE[GEGNER_TYPEN] = {0.80f, 0.86f, 0.95f, 1.04f, 0.74f, 0.68f, 1.16f,
                                                      0.0f,  0.28f, 0.92f, 0.0f,  0.68f, 1.12f};
static_assert(std::size(GEGNER_WAFFEN_LAENGE) == GEGNER_TYPEN, "Jeder Gegnertyp braucht eine Waffenlaenge");
constexpr const char* MP_BAU = "muendung=schalldaempfer";
constexpr const char* TECHNIKER_MP_BAU = "optik=rotpunkt";

const std::vector<WaffenQuader>& gegnerWaffe(const Werte* werte, GegnerTyp typ) {
    // Einmal gebaut; neu, wenn sich die Werte-Dateien ändern (das MG hängt von attachments.toml ab).
    static std::uint64_t gebautFuer = 0;
    static bool gebaut = false;
    static std::vector<WaffenQuader> modelle[GEGNER_TYPEN];
    const std::uint64_t summe = werte ? werte->pruefsumme : 0;
    if (!gebaut || gebautFuer != summe) {
        gebaut = true;
        gebautFuer = summe;
        WaffenHaltung haltung;
        haltung.haende = false;
        for (int i = 0; i < GEGNER_TYPEN; ++i) {
            if (i == static_cast<int>(GegnerTyp::Bomber) || i == static_cast<int>(GegnerTyp::Phantom)) {
                modelle[i].clear();
                continue;
            }
            if (i == static_cast<int>(GegnerTyp::Juggernaut)) {
                // Grundgerüst 29.11.2026: Das Minigun-Gehäuse steht jetzt in darstellung/waffen/minigun.cpp (Gruppe
                // „juggernaut“); gezeichnet wird es samt drehender Läufe von zeichneGegnerMinigun (szene_ks_juggernaut.cpp).
                baueGegnerMinigunGehaeuse(modelle[i]);
                continue;
            }
            if (i == static_cast<int>(GegnerTyp::Pyromane)) {
                // Gegner-Flammenwerfer-Prop wird dynamisch über zeichnePyroFlammenwerferProp gezeichnet;
                // hier ein repräsentativer Quader-Eintrag, damit gegnerWaffenQuader(..., Pyromane) > 0 bleibt.
                modelle[i].clear();
                modelle[i].push_back(WaffenQuader{skalierung({0.09f, 0.16f, 0.92f}), 0x4A523B, InstanzArt::WaffenStahl,
                                                  Form::Fase});
                continue;
            }
            if (i == static_cast<int>(GegnerTyp::KommandantVex)) {
                // Schweres VEX-Kombi-Gewehr wird dynamisch über zeichneVexKombiGewehr gezeichnet (mit Overdrive/Warnlaser);
                // repräsentative Einträge halten gegnerWaffenQuader(..., KommandantVex) > 0.
                modelle[i].clear();
                modelle[i].push_back(WaffenQuader{skalierung({0.095f, 0.125f, 0.44f}), 0x1B2028, InstanzArt::WaffenStahl,
                                                  Form::Fase});
                modelle[i].push_back(WaffenQuader{verschiebung({0.0f, 0.042f, 0.41f}) * drehungX(0.5f * PI) *
                                                      skalierung({0.044f, 0.32f, 0.044f}),
                                                  0x242A32, InstanzArt::WaffenStahl, Form::Zylinder});
                modelle[i].push_back(WaffenQuader{verschiebung({0.0f, -0.032f, 0.34f}) * drehungX(0.5f * PI) *
                                                      skalierung({0.056f, 0.38f, 0.056f}),
                                                  0x191E26, InstanzArt::WaffenStahl, Form::Zylinder});
                continue;
            }
            WaffenModell modell;
            std::vector<const AttachmentWerte*> teile;
            WaffenKlasse klasse = WaffenKlasse::Sturmgewehr;
            if (i == 1) klasse = WaffenKlasse::Schrotflinte;
            if (i == 2 && werte) teile = teileVon(*werte, bauAusText(MG_BAU), klasse);
            // Neue Gegner: dieselben Waffenmodelle, die auch der Spieler tragen kann.
            if (i == static_cast<int>(GegnerTyp::Juggernaut)) klasse = WaffenKlasse::Lmg;
            if (i == static_cast<int>(GegnerTyp::Infiltrator)) {
                klasse = WaffenKlasse::Mp;
                if (werte) teile = teileVon(*werte, bauAusText(MP_BAU), klasse);
            }
            if (i == static_cast<int>(GegnerTyp::Grenadier)) klasse = WaffenKlasse::Granatwerfer;
            if (i == static_cast<int>(GegnerTyp::Sniper)) klasse = WaffenKlasse::Scharfschuetze;
            if (i == static_cast<int>(GegnerTyp::Schildtraeger)) klasse = WaffenKlasse::Pistole;
            if (i == static_cast<int>(GegnerTyp::Techniker)) {
                klasse = WaffenKlasse::Mp;
                if (werte) teile = teileVon(*werte, bauAusText(TECHNIKER_MP_BAU), klasse);
            }
            if (i == static_cast<int>(GegnerTyp::KommandantVex)) {
                klasse = WaffenKlasse::Lmg;
                if (werte) teile = teileVon(*werte, bauAusText(MG_BAU), klasse);
            }
            baueWaffenModell(teile, haltung, modell, klasse);
            // Umriss des Modells, dann so verschieben und verkleinern, dass es den Quader der Gegnerwaffe ausfüllt
            // (Mündung vorn, Mitte auf der Mitte des Quaders).
            Vec3 lo{1.0e9f, 1.0e9f, 1.0e9f}, hi{-1.0e9f, -1.0e9f, -1.0e9f};
            for (const WaffenQuader& q : modell.quader) {
                for (int e = 0; e < 8; ++e) {
                    const Vec3 p = transformierePunkt(q.lage, {(e & 1) ? 0.5f : -0.5f, (e & 2) ? 0.5f : -0.5f, (e & 4) ? 0.5f : -0.5f});
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
            }
            const float laenge = std::max(hi.z - lo.z, 0.01f);
            const float s = GEGNER_WAFFEN_LAENGE[i] / laenge;
            const Vec3 mitte = (lo + hi) * 0.5f;
            const Mat4 einpassen = skalierung({s, s, s}) * verschiebung(-mitte);
            modelle[i].clear();
            for (WaffenQuader q : modell.quader) {
                q.lage = einpassen * q.lage;
                modelle[i].push_back(q);
            }
        }
    }
    return modelle[std::clamp(static_cast<int>(typ), 0, GEGNER_TYPEN - 1)];
}

} // namespace

int gegnerWaffenQuader(const Werte* werte, GegnerTyp typ) {
    return static_cast<int>(gegnerWaffe(werte, typ).size());
}

namespace szene_intern {

// Hängt das Modell der Gegnerwaffe an. lage: der Quader der Waffe aus der Pose oder aus der Physik (mit Größe).
// Für den Juggernaut werden zusätzlich die 6 rotierenden Minigun-Läufe (samt orange-rotem Hitzeglühen und
// Mündungsfeuer-Kegel im Dauerfeuer) gezeichnet.
void zeichneGegnerWaffe(std::vector<Instanz>& instanzen, const Werte* werte, GegnerTyp typ, const Mat4& lage,
                        float ausblendung, float spinWinkel, float hitze, bool pyroTankIntakt,
                        bool pyroFlammeAktiv, double spielzeit,
                        std::vector<Instanz>* ohneSchatten, bool vexUeberhitzt,
                        bool vexWarnLaser) {
    const Vec3 sx{lage.m[0], lage.m[1], lage.m[2]}, sy{lage.m[4], lage.m[5], lage.m[6]}, sz{lage.m[8], lage.m[9], lage.m[10]};
    const Mat4 rahmen = lage * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f), 1.0f / std::max(laenge(sy), 1.0e-4f),
                                           1.0f / std::max(laenge(sz), 1.0e-4f)});
    if (typ == GegnerTyp::KommandantVex) {
        // Kombi-Gewehr proportional zur Figuren-Skala (lage-Z = 1.12f * skala) zeichnen, damit beide Hände exakt greifen.
        const float wSkala = std::clamp(laenge(sz) / 1.12f, 1.0f, VEX_SKALA_MAX);
        zeichneVexKombiGewehr(instanzen, ohneSchatten, rahmen * skalierung({wSkala, wSkala, wSkala}), vexUeberhitzt,
                              vexWarnLaser, ausblendung, spielzeit);
        return;
    }
    if (typ == GegnerTyp::Pyromane) {
        if (pyroTankIntakt) {
            zeichnePyroFlammenwerferProp(instanzen, ohneSchatten, rahmen, true, pyroFlammeAktiv, ausblendung, spielzeit);
        } else {
            // Nach Tank-Zerstörung: Flammenwerfer ausgefallen, Pyromane kämpft mit kompakter Reserve-Pistole.
            for (const WaffenQuader& q : gegnerWaffe(werte, GegnerTyp::Schildtraeger)) {
                if (ausblendung > 0.0f) instanzen.push_back(macheInstanzAusgeblendet(rahmen * q.lage, q.farbe, ausblendung, q.form));
                else instanzen.push_back(macheInstanz(rahmen * q.lage, q.farbe, q.art, q.form));
            }
        }
        return;
    }
    if (typ == GegnerTyp::Juggernaut) {
        // Grundgerüst 29.11.2026: Gegner-Minigun gehört der Gruppe „juggernaut“ (szene_ks_juggernaut.cpp); dasselbe
        // neue Modell bekommt später auch der Spieler im Anzug.
        zeichneGegnerMinigun(instanzen, werte, rahmen, ausblendung, spinWinkel, hitze);
        return;
    }
    for (const WaffenQuader& q : gegnerWaffe(werte, typ)) {
        if (ausblendung > 0.0f) instanzen.push_back(macheInstanzAusgeblendet(rahmen * q.lage, q.farbe, ausblendung, q.form));
        else instanzen.push_back(macheInstanz(rahmen * q.lage, q.farbe, q.art, q.form));
    }
}

} // namespace szene_intern

namespace {

// So lang (Meter) ist die Waffe in der Hand einer Figur (Koop-Mitspieler, Figuren der Lobby), je Waffenklasse in der
// Reihenfolge von WaffenKlasse. Eine eigene Zeile für jede Waffe: Fehlt eine, war ihre Waffe unsichtbar (Größe 0, so
// geschehen bei SKS und AS VAL bis zum 25.11.2026); der static_assert fängt das jetzt schon beim Bauen ab.
constexpr float FIGUR_WAFFEN_LAENGE[] = {0.86f, 0.66f, 0.96f, 0.28f, 1.16f, 1.04f, 0.72f, 1.02f, 0.88f,
                                         0.33f, 0.31f, 0.98f, 0.56f, 0.62f, 0.84f, 1.05f, 0.82f};
static_assert(std::size(FIGUR_WAFFEN_LAENGE) == WAFFEN_ANZAHL, "Jede Waffe braucht ihre Länge in der Hand einer Figur");

// Bringt ein Waffenmodell auf die Länge in der Hand einer Figur, die Mitte der Waffe in den Ursprung. Eingepasst wird
// nach der nackten Waffe: Ein langer Lauf oder Schalldämpfer ragt dann wirklich heraus (einmal je Waffe gerechnet).
const Mat4& figurWaffeEinpassen(WaffenKlasse klasse) {
    static Mat4 einpassen[WAFFEN_ANZAHL];
    static bool fertig[WAFFEN_ANZAHL] = {};
    const int i = std::clamp(static_cast<int>(klasse), 0, WAFFEN_ANZAHL - 1);
    if (!fertig[i]) {
        fertig[i] = true;
        WaffenHaltung haltung;
        haltung.haende = false;
        WaffenModell nackt;
        baueWaffenModell({}, haltung, nackt, static_cast<WaffenKlasse>(i));
        Vec3 lo{1.0e9f, 1.0e9f, 1.0e9f}, hi{-1.0e9f, -1.0e9f, -1.0e9f};
        for (const WaffenQuader& q : nackt.quader) {
            for (int e = 0; e < 8; ++e) {
                const Vec3 p = transformierePunkt(q.lage, {(e & 1) ? 0.5f : -0.5f, (e & 2) ? 0.5f : -0.5f, (e & 4) ? 0.5f : -0.5f});
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
        }
        const float s = FIGUR_WAFFEN_LAENGE[i] / std::max(hi.z - lo.z, 0.01f);
        einpassen[i] = skalierung({s, s, s}) * verschiebung((lo + hi) * -0.5f);
    }
    return einpassen[i];
}

// Koop-Mitspieler-Waffe: genau so gebaut, wie der Mitspieler sie in seinem Loadout hat (Teile, Skin, Anhänger), für
// die Waffe, die er gerade in der Hand hält. Das Loadout kennt der Client schon aus der Lobby; es wird nur neu gebaut,
// wenn sich Loadout, Waffe oder Werte ändern (je Platz zwischengespeichert).
struct FigurWaffe {
    std::vector<WaffenQuader> quader; // schon eingepasst (Mitte der Waffe im Ursprung)
    Vec3 muendung{0.0f, 0.02f, 0.52f};
    bool hatSeitenschiene = false; // Laser oder Lampe angebaut
    Vec3 seitenschiene;            // dort beginnt der Laserstrahl (eingepasst)
};
const FigurWaffe& mitspielerWaffe(const Werte* werte, int platz, int waffeKlasse, const std::string* loadoutText,
                                  bool hatLeihwaffe = false, std::uint32_t leihwaffeSaat = 0) {
    struct Eintrag {
        bool gebaut = false;
        const Werte* werte = nullptr;
        std::uint64_t werteSumme = 0;
        int klasse = -1;
        std::string loadoutText;
        bool hatLeihwaffe = false;
        std::uint32_t leihwaffeSaat = 0;
        FigurWaffe waffe;
    };
    static Eintrag cache[MAX_KOOP_SPIELER + 1]; // der letzte Platz: Mitspieler ohne bekanntes Loadout (nackte Waffe)
    const WaffenKlasse klasse = static_cast<WaffenKlasse>(std::clamp(waffeKlasse, 0, WAFFEN_ANZAHL - 1));
    const bool leihAktiv = werte && hatLeihwaffe && leihwaffeSaat != 0u;
    const bool mitLoadout = !leihAktiv && werte && loadoutText && !loadoutText->empty() && platz >= 0 && platz < MAX_KOOP_SPIELER;
    const int cacheIdx = (platz >= 0 && platz < MAX_KOOP_SPIELER) ? platz : MAX_KOOP_SPIELER;
    Eintrag& e = cache[(leihAktiv || mitLoadout) ? cacheIdx : MAX_KOOP_SPIELER];
    const std::string& text = mitLoadout ? *loadoutText : std::string();
    const std::uint64_t summe = werte ? werte->pruefsumme : 0;
    if (e.gebaut && e.werte == werte && e.werteSumme == summe && e.klasse == static_cast<int>(klasse) &&
        e.hatLeihwaffe == leihAktiv && e.leihwaffeSaat == (leihAktiv ? leihwaffeSaat : 0u) && e.loadoutText == text) {
        return e.waffe;
    }
    e.gebaut = true;
    e.werte = werte;
    e.werteSumme = summe;
    e.klasse = static_cast<int>(klasse);
    e.loadoutText = text;
    e.hatLeihwaffe = leihAktiv;
    e.leihwaffeSaat = leihAktiv ? leihwaffeSaat : 0u;
    std::vector<const AttachmentWerte*> teile;
    if (leihAktiv) {
        const Bau leihBau = generiereLeihWaffeBau(*werte, klasse, leihwaffeSaat);
        teile = teileVon(*werte, leihBau, klasse);
    } else if (mitLoadout) {
        const Loadout loadout = loadoutAusText(text);
        teile = teileVon(*werte, loadout.bauVon(klasse), klasse);
    }
    WaffenHaltung haltung;
    haltung.haende = false;
    WaffenModell modell;
    baueWaffenModell(teile, haltung, modell, klasse);
    const Mat4& einpassen = figurWaffeEinpassen(klasse);
    e.waffe.quader.clear();
    for (WaffenQuader q : modell.quader) {
        q.lage = einpassen * q.lage;
        e.waffe.quader.push_back(q);
    }
    e.waffe.muendung = transformierePunkt(einpassen, modell.muendung);
    e.waffe.hatSeitenschiene = modell.hatSeitenschiene;
    e.waffe.seitenschiene = transformierePunkt(einpassen, modell.seitenschiene);
    return e.waffe;
}

} // namespace

namespace szene_intern {

// Liefert true, wenn an der Waffe eine Seitenschiene sitzt; *schieneWelt ist dann ihr Ort (Anfang des Laserstrahls).
bool zeichneMitspielerWaffe(std::vector<Instanz>& instanzen, const Werte* werte, const MitspielerZustand& m,
                            const std::string* loadoutText, const Mat4& lage, Vec3* schieneWelt) {
    const Vec3 sx{lage.m[0], lage.m[1], lage.m[2]}, sy{lage.m[4], lage.m[5], lage.m[6]}, sz{lage.m[8], lage.m[9], lage.m[10]};
    const Mat4 rahmen = lage * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f), 1.0f / std::max(laenge(sy), 1.0e-4f),
                                           1.0f / std::max(laenge(sz), 1.0e-4f)});
    // Grundgerüst 29.11.2026 (Gruppe „juggernaut“): Mitspieler im Anzug trägt die Minigun.
    if (zeichneMitspielerWaffeKsJuggernaut(instanzen, m, rahmen)) return false;
    const FigurWaffe& waffe =
        mitspielerWaffe(werte, m.platz, m.aktiveWaffeKlasse, loadoutText, m.hatLeihwaffe, m.leihwaffeSaat);
    for (const WaffenQuader& q : waffe.quader) {
        instanzen.push_back(macheInstanz(rahmen * q.lage, q.farbe, q.art, q.form));
    }
    if (m.muendungsfeuer > 0.05f) {
        const float f = std::clamp(m.muendungsfeuer, 0.0f, 1.0f);
        instanzen.push_back(macheInstanz(rahmen * verschiebung(waffe.muendung + Vec3{0.0f, 0.0f, 0.08f}) *
                                             skalierung({0.14f * f, 0.14f * f, 0.22f * f}),
                                         0xFFD884, InstanzArt::Leuchtend));
    }
    if (schieneWelt && waffe.hatSeitenschiene) *schieneWelt = transformierePunkt(rahmen, waffe.seitenschiene);
    return waffe.hatSeitenschiene;
}

// Detailliertes taktisches Kampfmesser (Fullered Tanto/Clip-Klinge, dunkler Handschutz, gerippter Griff, Pommel-Ring).
// Lokalraum: Griff bei (0,0,0), Klinge zeigt nach +Z, Schneide nach -Y, Rücken nach +Y.
void fuegeKampfmesserHinzu(std::vector<Instanz>& ziel, const Mat4& griffBasis) {
    // 1. Ergonomischer dunkler Taktik-Griff mit 4 umlaufenden Griffrippen
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.0f, -0.015f}) * skalierung({0.022f, 0.032f, 0.105f}),
                                0x1E2126, InstanzArt::WaffenPolymer, Form::Fase));
    for (int i = 0; i < 4; ++i) {
        const float z = -0.050f + 0.022f * static_cast<float>(i);
        ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.0f, z}) * skalierung({0.025f, 0.035f, 0.008f}),
                                    0x2C3038, InstanzArt::WaffenPolymer, Form::Fase));
    }
    // 2. Stahl-Knauf & taktischer Pommel-Ring hinten
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.0f, -0.072f}) * skalierung({0.024f, 0.033f, 0.016f}),
                                0x2A2E35, InstanzArt::WaffenStahl, Form::Fase));
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.0f, -0.090f}) * drehungZ(0.5f * PI) *
                                    skalierung({0.022f, 0.007f, 0.022f}),
                                0x353A42, InstanzArt::WaffenStahl, Form::Zylinder));
    // 3. Abgewinkelter Handschutz (Crossguard) mit Daumen-Riffelung
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, -0.004f, 0.042f}) * drehungX(0.12f) *
                                    skalierung({0.030f, 0.054f, 0.012f}),
                                0x171A1F, InstanzArt::WaffenStahl, Form::Fase));
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.016f, 0.058f}) * skalierung({0.011f, 0.006f, 0.026f}),
                                0x2A2E34, InstanzArt::WaffenStahl, Form::Quader));
    // 4. Hauptklinge aus gebürstetem Stahl, dunkler Blutrinne (Fuller), Sägezahnung & scharfer Tanto/Clip-Spitze
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.003f, 0.132f}) * skalierung({0.007f, 0.030f, 0.168f}),
                                0xB8C2CC, InstanzArt::WaffenBlank, Form::Fase));
    // Blutrinne (Fuller) auf beiden Klingenseiten
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.007f, 0.128f}) * skalierung({0.0085f, 0.008f, 0.115f}),
                                0x4E5660, InstanzArt::WaffenStahl, Form::Quader));
    // Helle geschliffene Schneide entlang -Y
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, -0.013f, 0.132f}) * skalierung({0.0032f, 0.005f, 0.166f}),
                                0xE6EDF4, InstanzArt::WaffenBlank, Form::Quader));
    // Rasiermesserscharfe Tanto/Clip-Spitze vorn
    ziel.push_back(macheInstanz(griffBasis * verschiebung({0.0f, 0.002f, 0.242f}) * drehungX(0.5f * PI) *
                                    skalierung({0.0065f, 0.054f, 0.029f}),
                                0xCED6DE, InstanzArt::WaffenBlank, Form::Keil));
}

// Ruhende Waffenmodelle ohne Hände (Loadout auf dem Tisch, Waffen der Lobby-Figuren): einmal bauen statt in jedem Bild
// (Refactoring Phase 5). Schlüssel: Werte-Objekt + Prüfsumme (Live-Reload), Waffe und kompletter Bau (inkl. Skin und
// Anhänger). Die Haltung ist fest (haende = false, sonst Ruhe), Animationen der Skins laufen im Shader.
const WaffenModell& ruhendesWaffenModell(const Werte& werte, const Bau& bau, WaffenKlasse klasse) {
    struct Eintrag {
        const Werte* werte = nullptr;
        std::uint64_t summe = 0;
        WaffenKlasse klasse = WaffenKlasse::Sturmgewehr;
        Bau bau;
        WaffenModell modell;
        std::uint64_t benutzt = 0;
    };
    constexpr std::size_t PLAETZE = 24; // 3 Tisch-Waffen + 10 Lobby-Figuren + Werkbank-Vorschauen
    static std::vector<Eintrag> cache;
    static std::uint64_t uhr = 0;
    if (cache.capacity() < PLAETZE) cache.reserve(PLAETZE); // nie umkopieren: zurückgegebene Referenzen bleiben gültig
    ++uhr;
    for (Eintrag& e : cache) {
        if (e.werte == &werte && e.summe == werte.pruefsumme && e.klasse == klasse && e.bau == bau) {
            e.benutzt = uhr;
            return e.modell;
        }
    }
    Eintrag* ziel = nullptr;
    if (cache.size() < PLAETZE) {
        ziel = &cache.emplace_back();
    } else {
        ziel = &*std::min_element(cache.begin(), cache.end(),
                                  [](const Eintrag& a, const Eintrag& b) { return a.benutzt < b.benutzt; });
    }
    WaffenHaltung haltung;
    haltung.haende = false;
    baueWaffenModell(teileVon(werte, bau, klasse), haltung, ziel->modell, klasse);
    ziel->werte = &werte;
    ziel->summe = werte.pruefsumme;
    ziel->klasse = klasse;
    ziel->bau = bau;
    ziel->benutzt = uhr;
    return ziel->modell;
}

} // namespace szene_intern

// Figur eines Koop-Spielers, wie sie im Spiel aussieht, ruhig stehend mit der Waffe vor dem Körper (M5d, 3D-Lobby).
// In der Hand hält sie die wirklich gebaute Primärwaffe mit allen Teilen, Tarnung und Anhänger.
void fuegeLobbyFigurHinzu(std::vector<Instanz>& ziel, const Werte& werte, const Loadout& loadout, Vec3 ort, float gier,
                          float atmen, const Aussehen* aussehen) {
    const SpielerOptik optik = spielerOptikVon(werte, aussehen ? *aussehen : Aussehen{});
    SoldatZustand pseudo;
    pseudo.lebt = true;
    pseudo.typ = GegnerTyp::Soldat;
    pseudo.helm = true;
    pseudo.figur.pos = ort;
    pseudo.figur.richtung = gier;
    pseudo.figur.laufPhase = 0.6f * std::sin(atmen); // ganz leichtes Wiegen
    pseudo.figur.schrittWeite = 0.04f;
    pseudo.figur.anschlag = 0.0f;
    FigurPose pose = berechnePose(pseudo.figur);
    verfeinereGegnerPose(pose, pseudo);

    // Die gebaute Waffe, auf die Länge gebracht, die Mitspieler-Waffen im Spiel haben.
    const WaffenKlasse klasse = loadout.primaer;
    const WaffenModell& modell = ruhendesWaffenModell(werte, loadout.bauVon(klasse), klasse);
    const Mat4& einpassen = figurWaffeEinpassen(klasse);

    for (const FigurTeil& teil : pose) {
        if (teil.art == TeilArt::Waffe) {
            const Mat4& lage = teil.welt;
            const Vec3 sx{lage.m[0], lage.m[1], lage.m[2]}, sy{lage.m[4], lage.m[5], lage.m[6]}, sz{lage.m[8], lage.m[9], lage.m[10]};
            const Mat4 rahmen = lage * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f), 1.0f / std::max(laenge(sy), 1.0e-4f),
                                                   1.0f / std::max(laenge(sz), 1.0e-4f)}) * einpassen;
            for (const WaffenQuader& q : modell.quader) ziel.push_back(macheInstanz(rahmen * q.lage, q.farbe, q.art, q.form));
            continue;
        }
        // Spieler-Profil: Skin und Accessoires (ohne Auswahl sieht die Figur aus wie bisher).
        fuegeSpielerTeilHinzu(ziel, ziel, teil.welt, teil.art, optik, false, atmen);
    }
}

} // namespace milly
