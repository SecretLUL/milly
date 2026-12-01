// Status-HUD: XP-Kette, Medaillen, Serien, Plattenbruch, Gesundheit & Panzerung, Munition & Loadout,
// Wellenstatus (Kompass, Wellenrisiko, Banner, Countdown, Zwischenziel), Punktestand, Kill-Feed und Hinweise.
#include "client/hud_internal.h"

#include "client/effects.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly::hud_intern {

namespace {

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

Color serienFarbe(int kills, Color gelb) {
    if (kills <= 2) return WEISS;
    if (kills == 3) return gelb;
    if (kills == 4) return Color{255, 160, 60, 255};
    if (kills == 5) return ROT;
    return Color{205, 130, 255, 255};
}

// Farbe des Abzeichens einer Medaille (das Symbol kommt aus assets/icons: medaille_<kennung>.svg).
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

// --- XP-Liste unter dem Fadenkreuz (M5a, Schritt 6) ---
void zeichneXpKette(const HudFrame& f) {
    if (f.zusatz.xpSumme <= 0 || f.zusatz.xpSeit < 0.0f || f.zusatz.xpSeit >= XP_KETTE + 0.5f) return;

    const AnzeigeZustand& a = f.z.anzeige;
    const float sichtbarXp = 1.0f - sanft((f.zusatz.xpSeit - XP_KETTE) / 0.5f);
    const float pop = 1.0f + 0.30f * (1.0f - sanft(f.zusatz.xpSeit / 0.12f));
    const std::string summe = "+" + std::to_string(f.zusatz.xpSumme);
    const float g = f.mittel * pop;
    float y = f.my + 38.0f * f.m;
    // Steht rechts unter der Mitte der Atem-Balken (Scharfschützengewehr im Visier), rückt die Liste nach links.
    const bool atemBalken = f.waffe.wackeln > 0.0f && f.z.spieler.zielAnteil > 0.5f;
    auto xLinks = [&](float b) { return atemBalken ? f.mx - 14.0f * f.m - b : f.mx - 0.5f * b; };
    f.anzeige.text(summe, xLinks(f.anzeige.textBreite(summe, g)), y - 0.5f * (g - f.mittel), g,
                   mitDeckkraft(Color{255, 236, 170, 255}, sichtbarXp));
    y += f.mittel + 4.0f * f.m;
    const std::size_t von = a.xp.size() > 3 ? a.xp.size() - 3 : 0;
    for (std::size_t i = von; i < a.xp.size(); ++i) {
        const XpMeldung& xp = a.xp[i];
        const float deck = sanft(xp.alter / 0.08f) * (1.0f - sanft((xp.alter - 1.3f) / 0.5f));
        const char* was = "Kill";
        Color farbe = WEISS;
        switch (xp.art) {
        case XpArt::Kopfschuss: was = Tw("Kopfschuss"); farbe = f.gelb; break;
        case XpArt::Messer: was = Tw("Messer"); break;
        case XpArt::Zwischenziel: was = Tw("Zwischenziel"); farbe = Color{150, 255, 150, 255}; break;
        case XpArt::Serie: was = Tw("Serie"); farbe = Color{255, 170, 80, 255}; break;
        case XpArt::Medaille: was = Tw("Medaille"); farbe = Color{150, 205, 255, 255}; break;
        case XpArt::Vorlage: was = T("koop_hud.xp_vorlage", "Vorlage"); farbe = Color{120, 225, 255, 255}; break;
        case XpArt::Retter: was = T("koop_hud.xp_retter", "Retter"); farbe = Color{140, 255, 180, 255}; break;
        case XpArt::Sanitaeter: was = T("koop_hud.xp_sanitaeter", "Sanitäter"); farbe = Color{110, 240, 220, 255}; break;
        case XpArt::WellenRisiko: was = T("koop_hud.xp_wellen_risiko", "Risiko-Bonus"); farbe = f.gelb; break;
        case XpArt::Auftrag: was = T("koop_hud.xp_auftrag", "Auftrag"); farbe = Color{150, 255, 160, 255}; break;
        case XpArt::Killstreak: was = T("koop_hud.xp_killstreak", "Killstreak"); farbe = Color{255, 185, 95, 255}; break;
        case XpArt::Beute: was = T("koop_hud.xp_beute", "Beute"); farbe = Color{220, 170, 255, 255}; break;
        case XpArt::HardcoreBonus: was = T("koop_hud.xp_hardcore", "Hardcore"); farbe = Color{255, 115, 95, 255}; break;
        case XpArt::BossKill: was = T("bosse.xp_boss_kill", "Boss-Abschuss"); farbe = Color{255, 110, 75, 255}; break;
        case XpArt::Kill: break;
        }
        const std::string zeile = "+" + std::to_string(xp.punkte) + "  " + was;
        f.anzeige.text(zeile, xLinks(f.anzeige.textBreite(zeile, f.klein)), y, f.klein, mitDeckkraft(farbe, 0.9f * deck));
        y += f.klein + 2.0f * f.m;
    }
}

// --- Medaillen (M5a, Schritt 6; Symbole seit M5d; Stapeln ab 2x am 30.11.2026) ---
void zeichneMedaillen(const HudFrame& f) {
    struct MedaillenStapel {
        Medaille medaille = Medaille::Kollateral;
        int anzahl = 0;
        int xpSumme = 0;
        float alter = 4.0f;
    };
    std::vector<MedaillenStapel> stapel;
    for (const Auszeichnung& md : f.z.anzeige.auszeichnungen) {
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
        const float r = 23.0f * f.m * pop;
        const Vector2 mitte{f.mx + 108.0f * f.m, f.my - 62.0f * f.m + static_cast<float>(i) * 66.0f * f.m};
        const Color rahmenFarbe = abzeichenRahmenFarbe(st.medaille);
        const float rahmenDicke =
            medaillenStufe(st.medaille) == MedaillenStufe::Gold ? std::max(2.0f, 2.7f * f.m) : std::max(1.5f, 2.1f * f.m);
        f.anzeige.zeichneMedailleAA(mitte, r, rahmenDicke, 4.0f * f.m,
                                    mitDeckkraft(abzeichenFarbe(st.medaille), 0.97f * deck),
                                    mitDeckkraft(rahmenFarbe, deck), deck);
        f.sym.zeichneMitte(medaillenSymbol(st.medaille), mitte.x, mitte.y, 1.12f * r, mitDeckkraft(WEISS, deck));
        if (st.anzahl >= 2) {
            const std::string zaehler = std::to_string(st.anzahl) + "x";
            const float zg = 0.82f * f.klein;
            const float zb = f.anzeige.textBreite(zaehler, zg) + 9.0f * f.m;
            const float zh = zg + 4.0f * f.m;
            const Rectangle badge{mitte.x + 0.55f * r - 2.0f * f.m, mitte.y + 0.38f * r, zb, zh};
            DrawRectangleRounded(badge, 0.45f, 6, mitDeckkraft(Color{18, 22, 28, 255}, 0.92f * deck));
            DrawRectangleRoundedLinesEx(badge, 0.45f, 6, std::max(1.0f, 1.4f * f.m), mitDeckkraft(rahmenFarbe, 0.95f * deck));
            f.anzeige.textKontur(zaehler, badge.x + 4.5f * f.m, badge.y + 2.0f * f.m, zg, mitDeckkraft(rahmenFarbe, deck));
        }
        f.anzeige.textKontur(Tw(medaillenName(st.medaille)), mitte.x + 34.0f * f.m, mitte.y - 0.5f * f.klein - 9.0f * f.m,
                             f.klein, mitDeckkraft(WEISS, deck));
        if (st.xpSumme > 0) {
            f.anzeige.textKontur("+" + std::to_string(st.xpSumme) + " XP", mitte.x + 34.0f * f.m, mitte.y + 3.0f * f.m,
                                 0.85f * f.klein, mitDeckkraft(Color{150, 205, 255, 255}, 0.95f * deck));
        }
    }
}

// --- Serien (M5a, Schritt 6): große Einblendung oben in der Mitte, die neueste Serie ---
void zeichneSerien(const HudFrame& f) {
    const Auszeichnung* serie = nullptr;
    for (const Auszeichnung& md : f.z.anzeige.auszeichnungen) {
        if (md.serie && md.alter < 2.6f) serie = &md;
    }
    if (!serie || f.z.spieler.tot) return;

    const float deck = sanft(serie->alter / 0.05f) * (1.0f - sanft((serie->alter - 2.0f) / 0.6f));
    const float pop = 1.0f + 0.45f * (1.0f - sanft(serie->alter / 0.15f));
    std::string titel = serienTitel(serie->kills);
    if (serie->kills >= 6) titel += "  " + std::to_string(serie->kills);
    const float g = f.gross * pop;
    // Unter der Ansage „Zwischenziel erreicht!“, falls die gerade läuft.
    const float y = (f.z.wellen.seitZwischenziel < 4.0f ? 0.42f : 0.29f) * static_cast<float>(f.hoehe);
    f.anzeige.textKontur(titel, f.mx - 0.5f * f.anzeige.textBreite(titel, g), y - 0.5f * (g - f.gross), g,
                         mitDeckkraft(serienFarbe(serie->kills, f.gelb), deck));
    if (serie->xp > 0) {
        const std::string zeile = "+" + std::to_string(serie->xp) + " XP";
        f.anzeige.textKontur(zeile, f.mx - 0.5f * f.anzeige.textBreite(zeile, f.mittel), y + f.gross + 4.0f * f.m, f.mittel,
                             mitDeckkraft(f.gelb, deck));
    }
}

// --- Platte zerbrochen (M5a, Schritt 6): blauer Splitter-Blitz am Rand ---
void zeichnePlattenBruchBlitz(const HudFrame& f) {
    if (f.zusatz.plattenBruchSeit < 0.0f || f.zusatz.plattenBruchSeit >= 0.5f || f.z.spieler.tot) return;

    const float t = f.zusatz.plattenBruchSeit / 0.5f;
    const float deck = 1.0f - sanft(t);
    const Color aussen = mitDeckkraft(Color{70, 160, 255, 255}, 0.45f * deck);
    const Color innen = Color{70, 160, 255, 0};
    const int dicke = static_cast<int>(0.13f * static_cast<float>(f.hoehe));
    DrawRectangleGradientV(0, 0, f.breite, dicke, aussen, innen);
    DrawRectangleGradientV(0, f.hoehe - dicke, f.breite, dicke, innen, aussen);
    DrawRectangleGradientH(0, 0, dicke, f.hoehe, aussen, innen);
    DrawRectangleGradientH(f.breite - dicke, 0, dicke, f.hoehe, innen, aussen);
    // Splitter: Dreiecke rings am Rand, die nach außen wegfliegen (feste Lage, jedes Mal gleich).
    for (int i = 0; i < 22; ++i) {
        const float w = 6.2832f * (static_cast<float>(i) + 0.37f * static_cast<float>(i % 3)) / 22.0f;
        const float rx = 0.44f * static_cast<float>(f.breite) + 0.06f * static_cast<float>(f.breite) * t;
        const float ry = 0.40f * static_cast<float>(f.hoehe) + 0.06f * static_cast<float>(f.hoehe) * t;
        const Vector2 p{f.mx + std::cos(w) * rx, f.my + std::sin(w) * ry};
        const float g = (12.0f + 9.0f * static_cast<float>((i * 7) % 4)) * f.m;
        const float dreh = w + 1.3f * static_cast<float>(i) + 2.0f * t;
        const Vector2 e1{p.x + std::cos(dreh) * g, p.y + std::sin(dreh) * g};
        const Vector2 e2{p.x + std::cos(dreh + 2.3f) * 0.6f * g, p.y + std::sin(dreh + 2.3f) * 0.6f * g};
        const Vector2 e3{p.x + std::cos(dreh + 4.1f) * 0.8f * g, p.y + std::sin(dreh + 4.1f) * 0.8f * g};
        const Color splitter = mitDeckkraft(Color{185, 230, 255, 255}, 0.9f * deck);
        f.anzeige.zeichneDreieckAA(e1, e2, e3, splitter);
    }
}

// --- Gesundheit & Panzerung unten links (seit M5d mit Symbolen; im Hardcore ausgeblendet) ---
void zeichneGesundheitUndPanzerung(const HudFrame& f) {
    if (f.hc) return;

    const bool ringAn = !f.e || f.e->fortschrittsring;
    const float b = 300.0f * f.m, h = 14.0f * f.m, x = f.rand, y = static_cast<float>(f.hoehe) - f.rand - h;
    const float sh = std::round(0.56f * f.gross);
    const float zahlY = y - f.gross - 4.0f * f.m;
    if (f.empAktiv) {
        // EMP HUD-Blackout unten links: gestörte Cyan-Balken & "---" statt echter HP-/Plattenwerte
        const float fl = 0.45f + 0.40f * std::fabs(std::sin(f.empTakt * 6.3f));
        const Color empCyan = mitDeckkraft(Color{74, 224, 255, 255}, fl);
        DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, b + 4.0f, h + 4.0f}, SCHATTEN);
        for (int seg = 0; seg < 6; ++seg) {
            if (((static_cast<int>(f.empTakt) + seg) % 3) == 0) continue;
            DrawRectangleRec(Rectangle{x + static_cast<float>(seg) * (b / 6.0f) + 2.0f * f.m, y + 2.0f * f.m,
                                       b / 6.0f - 4.0f * f.m, h - 4.0f * f.m},
                             empCyan);
        }
        f.sym.zeichneMitSchatten("gesundheit", x, zahlY + 0.5f * (f.gross - sh) + 1.0f * f.m, sh, empCyan);
        f.anzeige.text("---", x + sh + 10.0f * f.m, zahlY, f.gross, empCyan);
        f.anzeige.belegeUntenLinksBis(zahlY - 6.0f * f.m);
        if (f.hs.panzerungMax > 0.0f) {
            const float luecke = 6.0f * f.m, ph = 10.0f * f.m;
            const float pb = (b - luecke * 2.0f) / 3.0f;
            const float py = y - f.gross - 22.0f * f.m;
            for (int i = 0; i < 3; ++i) {
                const float px = x + static_cast<float>(i) * (pb + luecke);
                DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pb + 4.0f, ph + 4.0f}, SCHATTEN);
                DrawRectangleRec(Rectangle{px, py, pb * (0.2f + 0.5f * std::fabs(std::sin(f.empTakt * 4.1f + i))), ph},
                                 mitDeckkraft(Color{74, 224, 255, 255}, 0.38f));
            }
            f.anzeige.belegeUntenLinksBis(py - 10.0f * f.m);
        }
    } else {
        const float anteil = std::clamp(f.hs.gesundheit / std::max(f.hs.gesundheitMax, 1.0f), 0.0f, 1.0f);
        const Color farbe = anteil > 0.5f ? WEISS : (anteil > 0.25f ? f.gelb : ROT);
        DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, b + 4.0f, h + 4.0f}, SCHATTEN);
        DrawRectangleRec(Rectangle{x, y, b * anteil, h}, farbe);
        f.sym.zeichneMitSchatten("gesundheit", x, zahlY + 0.5f * (f.gross - sh) + 1.0f * f.m, sh, farbe);
        f.anzeige.text(std::to_string(static_cast<int>(std::ceil(f.hs.gesundheit))), x + sh + 10.0f * f.m, zahlY, f.gross,
                       farbe);
        f.anzeige.belegeUntenLinksBis(zahlY - 6.0f * f.m);

        // Panzerung (M3): die Stücke der Weste über der Zahl, darüber die Ersatzplatten als Symbole.
        if (f.hs.panzerungMax > 0.0f) {
            const int platten = std::max(1, static_cast<int>(std::lround(f.hs.panzerungMax / f.punkteProPlatte)));
            const float proPlatte = f.hs.panzerungMax / static_cast<float>(platten);
            const float luecke = 6.0f * f.m, ph = 10.0f * f.m;
            const float pb = (b - luecke * static_cast<float>(platten - 1)) / static_cast<float>(platten);
            const float py = y - f.gross - 22.0f * f.m;
            for (int i = 0; i < platten; ++i) {
                const float px = x + static_cast<float>(i) * (pb + luecke);
                const float voll = std::clamp((f.hs.panzerung - proPlatte * static_cast<float>(i)) / proPlatte, 0.0f, 1.0f);
                DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pb + 4.0f, ph + 4.0f}, SCHATTEN);
                DrawRectangleRec(Rectangle{px, py, pb * voll, ph}, PANZERFARBE);
            }
            // Ersatzplatten: ein Symbol je Platte (ab fünf: ein Symbol und die Zahl), dahinter die Taste.
            const float ih = std::round(1.25f * f.klein);
            const float iy = py - ih - 8.0f * f.m;
            float ix = x;
            const Color plattenFarbe = f.hs.ersatzPlatten > 0 ? PANZERFARBE : mitDeckkraft(WEISS, 0.35f);
            if (f.hs.ersatzPlatten <= 4) {
                for (int i = 0; i < std::max(f.hs.ersatzPlatten, 1); ++i) {
                    ix += f.sym.zeichneMitSchatten("platte", ix, iy, ih, plattenFarbe) + 4.0f * f.m;
                }
            } else {
                ix += f.sym.zeichneMitSchatten("platte", ix, iy, ih, plattenFarbe) + 6.0f * f.m;
                const std::string n = "×" + std::to_string(f.hs.ersatzPlatten);
                f.anzeige.text(n, ix, iy + 0.5f * (ih - f.klein), f.klein, plattenFarbe);
                ix += f.anzeige.textBreite(n, f.klein) + 4.0f * f.m;
            }
            // Die Taste nur, wenn eine Platte fehlt und eine da ist (dann hilft sie), sonst blass.
            const bool fehlt = f.hs.panzerung < f.hs.panzerungMax - 0.5f && f.hs.ersatzPlatten > 0;
            zeichneKappe(f, tasteKurz(f, Aktion::Platte), ix + 6.0f * f.m, iy + 0.5f * (ih - 1.24f * 0.8f * f.klein),
                         0.8f * f.klein, fehlt ? 1.0f : 0.4f);
            f.anzeige.belegeUntenLinksBis(iy - 10.0f * f.m);
        }
    }
    if (f.hs.plattenAnteil > 0.0f && (!ringAn || (f.zuschauerHud && !f.zusatz.zuschauerFirstPerson))) {
        const float pb = 220.0f * f.m, ph = 8.0f * f.m, px = f.mx - 0.5f * pb, py = f.my + 150.0f * f.m;
        DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pb + 4.0f, ph + 4.0f}, SCHATTEN);
        DrawRectangleRec(Rectangle{px, py, pb * std::clamp(f.hs.plattenAnteil, 0.0f, 1.0f), ph}, PANZERFARBE);
    }
    // Koop-Aufheb-Schutz: kompakter Schild-Hinweis mit Restzeit über der Panzerungs-Leiste.
    if (f.hs.aufhebSchutzRest > 0.01f && !f.hs.tot && !f.hs.amBodenLiegt && !f.hs.ausgeblutet) {
        const float dauer = f.zusatz.werte ? std::max(f.zusatz.werte->koop.aufhebSchutzDauer, 0.1f) : 3.0f;
        const float anteilSchutz = std::clamp(f.hs.aufhebSchutzRest / dauer, 0.0f, 1.0f);
        const float puls = 0.85f + 0.15f * std::sin(static_cast<float>(f.spielzeit) * 10.0f);
        const Color randBlau = mitDeckkraft(PANZERFARBE, 0.14f * anteilSchutz * puls);
        const Color randKlar = Color{110, 200, 255, 0};
        const int dicke = static_cast<int>(0.08f * static_cast<float>(f.hoehe));
        DrawRectangleGradientV(0, 0, f.breite, dicke, randBlau, randKlar);
        DrawRectangleGradientV(0, f.hoehe - dicke, f.breite, dicke, randKlar, randBlau);

        const int zehntel = static_cast<int>(std::ceil(f.hs.aufhebSchutzRest * 10.0f));
        const std::string zeitStr = std::to_string(zehntel / 10) + "," + std::to_string(zehntel % 10);
        const std::string label = Tf("koop_hud.aufheb_schutz", "AUFHEB-SCHUTZ  {0} s", {zeitStr});
        const float sg = 0.88f * f.klein;
        const float ish = std::round(1.05f * sg);
        const float padX = 12.0f * f.m;
        const float boxH = std::round(34.0f * f.m);
        const float boxB = std::max(b, padX * 2.0f + f.sym.breite("platte", ish) + 8.0f * f.m + f.anzeige.textBreite(label, sg) +
                                           6.0f * f.m);
        const float sy = f.anzeige.untenLinksBis() - boxH;
        DrawRectangleRec(Rectangle{x, sy, boxB, boxH}, Color{10, 22, 34, 205});
        DrawRectangleRec(Rectangle{x, sy, std::max(3.0f, 4.0f * f.m), boxH}, PANZERFARBE);
        DrawRectangleLinesEx(Rectangle{x, sy, boxB, boxH}, std::max(1.0f, f.m), mitDeckkraft(PANZERFARBE, 0.6f));
        float sx = x + padX + 4.0f * f.m;
        sx += f.sym.zeichneMitSchatten("platte", sx, sy + 0.5f * (boxH - ish) - 2.0f * f.m, ish, PANZERFARBE) + 8.0f * f.m;
        f.anzeige.text(label, sx, sy + 0.5f * (boxH - sg) - 2.0f * f.m, sg, Color{200, 238, 255, 255});
        DrawRectangleRec(Rectangle{x, sy + boxH - 4.0f * f.m, boxB * anteilSchutz, 4.0f * f.m}, PANZERFARBE);
        f.anzeige.belegeUntenLinksBis(sy - 8.0f * f.m);
    }
}

// --- Munition unten rechts (seit M5d mit Symbolen; im Hardcore ausgeblendet) ---
void zeichneMunitionUndWaffen(const HudFrame& f) {
    if (f.hc || (f.zuschauerHud && !f.hatVollZuschauer)) return;

    const bool ringAn = !f.e || f.e->fortschrittsring;
    // Groß steht die Waffe, die gerade gewählt ist: Messer, Gewehr oder Unterlauf-Waffe.
    const bool messerAktiv = f.hs.messerAusgeruestet;
    const bool unterlauf = !messerAktiv && f.hw.unterlaufAktiv && f.hw.unterlaufArt != 0;
    const int munition = unterlauf ? f.hw.unterlaufMunition : f.hw.munition;
    const int magazin = unterlauf ? f.hw.unterlaufMagazin : f.hw.magazin;
    const int reserve = unterlauf ? f.hw.unterlaufReserve : f.hw.reserve; // -1 = unbegrenzt
    // Juggernaut-Anzug (Integration, Board #35): Die Minigun ist die einzige Waffe, man kann nicht nachladen. Dann
    // keine Munitions-/Nachlade-Warnungen der Loadout-Waffe („[R] Nachladen“, roter Zähler, Reserve-Warnung).
    const bool imAnzug = f.hs.ksJuggernaut.anzugAktiv;
    const bool knapp = !messerAktiv && !imAnzug && (unterlauf ? munition == 0 : munition <= magazin / 4);
    // Knappe Reserve (M5d): höchstens noch ein Magazin in der Tasche.
    const bool reserveKnapp = !messerAktiv && !imAnzug && reserve >= 0 && reserve <= magazin;
    const float rechts = static_cast<float>(f.breite) - f.rand;
    const float unten = static_cast<float>(f.hoehe) - f.rand;
    const float puls = 0.72f + 0.28f * std::sin(static_cast<float>(f.spielzeit) * 9.0f);
    const float wh = std::round(34.0f * f.m);
    float zeileY = unten - f.gross - wh - 8.0f * f.m;
    const float ih = std::round(26.0f * f.m);
    const float tg = 0.78f * f.klein;

    if (messerAktiv) {
        const std::string messerTitel = T("hud.messer_gross", "MESSER");
        const float gMesser = std::round(0.76f * f.gross);
        const float bm = f.anzeige.textBreite(messerTitel, gMesser);
        f.anzeige.text(messerTitel, rechts - bm, unten - gMesser - 4.0f * f.m, gMesser, f.gelb);
        const float mh = std::round(36.0f * f.m);
        const float mb = f.sym.breite("messer", mh);
        zeileY = unten - gMesser - mh - 10.0f * f.m;
        f.sym.zeichneMitSchatten("messer", rechts - mb, zeileY, mh, WEISS);
    } else if (f.empAktiv) {
        const float empFl = 0.48f + 0.42f * std::fabs(std::sin(f.empTakt * 5.9f));
        const Color empCyan = mitDeckkraft(Color{74, 224, 255, 255}, empFl);
        const std::string zahl = "--";
        const std::string voll = " / --";
        const float bVoll = f.anzeige.textBreite(voll, f.mittel), bZahl = f.anzeige.textBreite(zahl, f.gross);
        f.anzeige.text(voll, rechts - bVoll, unten - f.mittel - 4.0f * f.m, f.mittel, empCyan);
        f.anzeige.text(zahl, rechts - bVoll - bZahl, unten - f.gross, f.gross, empCyan);
        const char* waffeSym = waffenSymbol(f.hw.klasse);
        const float wb = f.sym.breite(waffeSym, wh);
        f.sym.zeichneMitSchatten(waffeSym, rechts - wb, zeileY, wh, empCyan);
    } else {
        const std::string zahl = std::to_string(munition);
        // Begrenzte Munition (Wellen-Modus): hinter dem Schrägstrich steht die Reserve.
        const std::string voll = " / " + std::to_string(reserve >= 0 ? reserve : magazin);
        const float bVoll = f.anzeige.textBreite(voll, f.mittel), bZahl = f.anzeige.textBreite(zahl, f.gross);
        const Color reserveFarbe = reserve == 0 ? ROT : (reserveKnapp ? f.gelb : mitDeckkraft(WEISS, 0.8f));
        f.anzeige.text(voll, rechts - bVoll, unten - f.mittel - 4.0f * f.m, f.mittel, reserveFarbe);
        f.anzeige.text(zahl, rechts - bVoll - bZahl, unten - f.gross, f.gross,
                       knapp && !f.hs.tot ? mitDeckkraft(ROT, f.hw.laedtNach ? 1.0f : puls) : WEISS);
        if (reserveKnapp && !f.hs.tot) {
            // Warnzeichen links neben der Zahl: Die Reserve geht zur Neige.
            const float warnH = std::round(0.9f * f.mittel);
            f.sym.zeichneMitSchatten("warnung", rechts - bVoll - bZahl - warnH - 12.0f * f.m,
                                     unten - f.mittel - 2.0f * f.m, warnH, reserve == 0 ? ROT : f.gelb);
        }

        // Darüber die Waffe als Symbol; links daneben Feuermodus, Unterlauf-Waffe und Zweibein.
        const char* waffeSym = waffenSymbol(f.hw.klasse);
        const float wb = f.sym.breite(waffeSym, wh);
        f.sym.zeichneMitSchatten(waffeSym, rechts - wb, zeileY, wh, unterlauf ? mitDeckkraft(WEISS, 0.5f) : WEISS);
        float xl = rechts - wb - 16.0f * f.m;
        auto symbolMitTaste = [&](const char* name, Aktion aktion, Color farbe, const std::string& zusatzText) {
            // Von rechts nach links: Symbol, davor die Taste, dahinter (falls gewünscht) eine kleine Zahl.
            if (!zusatzText.empty()) {
                xl -= f.anzeige.textBreite(zusatzText, tg);
                f.anzeige.text(zusatzText, xl, zeileY + 0.5f * (wh - tg), tg, farbe);
                xl -= 5.0f * f.m;
            }
            xl -= f.sym.breite(name, ih);
            f.sym.zeichneMitSchatten(name, xl, zeileY + 0.5f * (wh - ih), ih, farbe);
            const std::string taste = tasteKurz(f, aktion);
            xl -= kappenBreite(f, taste, tg) + 6.0f * f.m;
            zeichneKappe(f, taste, xl, zeileY + 0.5f * (wh - 1.24f * tg), tg, 0.55f);
            xl -= 16.0f * f.m;
        };
        if (f.hwWerte.feuermodi) {
            const char* modus = f.hw.feuermodus == FEUERMODUS_EINZEL ? "feuer_einzel"
                                : (f.hw.feuermodus == FEUERMODUS_FEUERSTOSS ? "feuer_stoss" : "feuer_auto");
            symbolMitTaste(modus, Aktion::Feuermodus, unterlauf ? mitDeckkraft(WEISS, 0.45f) : WEISS, {});
        }
        if (f.hw.unterlaufArt != 0) {
            const char* ul = f.hw.unterlaufArt == 1 ? "unterlauf_granatwerfer" : "unterlauf_schrot";
            symbolMitTaste(ul, Aktion::Unterlauf, unterlauf ? f.gelb : mitDeckkraft(WEISS, 0.8f),
                           unterlauf ? std::string() : std::to_string(f.hw.unterlaufMunition));
        }
        if (f.hw.zweibeinAufgelegt) {
            xl -= f.sym.breite("zweibein", ih);
            f.sym.zeichneMitSchatten("zweibein", xl, zeileY + 0.5f * (wh - ih), ih, GRUEN);
            xl -= 16.0f * f.m;
        }
    }

    // Die anderen Waffen des Loadouts (2 oder mit Waffenmeister 3 Plätze) + Messer-Platz [4]: kleines Symbol, Munition und Taste.
    auto aktionFuerPlatz = [](int platz) {
        return platz == 0 ? Aktion::Waffe1 : (platz == 1 ? Aktion::Waffe2 : Aktion::Waffe3);
    };
    const int waffenAnzahl = std::clamp(f.hwAnzahl, 1, ZUSTAND_WAFFEN_PLAETZE);
    {
        const float rh = std::round((waffenAnzahl >= 3 || messerAktiv ? 18.0f : 20.0f) * f.m);
        const float abstandY = (waffenAnzahl >= 3 || messerAktiv ? 7.0f : 10.0f) * f.m;
        if (!messerAktiv) {
            // Kompakter [4] Messer-Slot unten in der Waffenliste.
            zeileY -= rh + abstandY;
            const std::string tasteM = tasteKurz(f, Aktion::WaffeMesser);
            const std::string labelM = T("hud.messer_gross", "MESSER");
            float xm = rechts - kappenBreite(f, tasteM, tg);
            zeichneKappe(f, tasteM, xm, zeileY + 0.5f * (rh - 1.24f * tg), tg, 0.5f);
            xm -= f.anzeige.textBreite(labelM, tg) + 8.0f * f.m;
            f.anzeige.text(labelM, xm, zeileY + 0.5f * (rh - tg), tg, mitDeckkraft(WEISS, 0.55f));
            xm -= f.sym.breite("messer", rh) + 8.0f * f.m;
            f.sym.zeichneMitSchatten("messer", xm, zeileY, rh, mitDeckkraft(WEISS, 0.55f));
        }
        if (!f.andereWaffe.empty() || waffenAnzahl > 1 || messerAktiv) {
            for (int platz = waffenAnzahl - 1; platz >= 0; --platz) {
                if (!messerAktiv && platz == f.hwAktiv) continue;
                const WaffenZustand& r = f.hwPlaetze[static_cast<std::size_t>(platz)];
                zeileY -= rh + abstandY;
                const std::string stand = std::to_string(r.munition) + " / " + std::to_string(r.reserve >= 0 ? r.reserve : r.magazin);
                const std::string taste = tasteKurz(f, aktionFuerPlatz(platz));
                const char* rs = waffenSymbol(r.klasse);
                float x = rechts - kappenBreite(f, taste, tg);
                zeichneKappe(f, taste, x, zeileY + 0.5f * (rh - 1.24f * tg), tg, 0.5f);
                x -= f.anzeige.textBreite(stand, tg) + 8.0f * f.m;
                f.anzeige.text(stand, x, zeileY + 0.5f * (rh - tg), tg, mitDeckkraft(WEISS, 0.6f));
                x -= f.sym.breite(rs, rh) + 8.0f * f.m;
                f.sym.zeichneMitSchatten(rs, x, zeileY, rh, mitDeckkraft(WEISS, 0.6f));
            }
        }
    }
    // Granaten (M3): Symbol, Anzahl und Taste für Splitter und die taktische Granate.
    if (f.hs.panzerungMax > 0.0f) {
        const float gh = std::round(26.0f * f.m);
        zeileY -= gh + 12.0f * f.m;
        float x = rechts;
        auto granate = [&](const char* name, int anzahl, Aktion aktion) {
            const std::string taste = tasteKurz(f, aktion);
            const std::string n = std::to_string(anzahl);
            const Color farbe = anzahl > 0 ? WEISS : mitDeckkraft(WEISS, 0.35f);
            x -= kappenBreite(f, taste, tg);
            zeichneKappe(f, taste, x, zeileY + 0.5f * (gh - 1.24f * tg), tg, anzahl > 0 ? 0.55f : 0.3f);
            x -= f.anzeige.textBreite(n, f.klein) + 7.0f * f.m;
            f.anzeige.text(n, x, zeileY + 0.5f * (gh - f.klein), f.klein, farbe);
            x -= f.sym.breite(name, gh) + 4.0f * f.m;
            f.sym.zeichneMitSchatten(name, x, zeileY, gh, farbe);
            x -= 20.0f * f.m;
        };
        const char* taktikSym = f.hs.taktischArt == GRANATE_STIM
                                    ? "taktik_stim"
                                    : (f.hs.taktischArt == GRANATE_RAUCH ? "granate_rauch" : "granate_blend");
        const char* toedlichSym = "granate_splitter";
        switch (static_cast<ToedlichArt>(std::clamp(static_cast<int>(f.hs.toedlichArt), 0, TOEDLICH_ANZAHL - 1))) {
        case ToedlichArt::Molotov: toedlichSym = "granate_molotov"; break;
        case ToedlichArt::C4: toedlichSym = "granate_c4"; break;
        case ToedlichArt::Claymore: toedlichSym = "granate_claymore"; break;
        case ToedlichArt::Splitter: break;
        }
        granate(taktikSym, f.hs.taktischeGranaten, Aktion::Taktisch);
        granate(toedlichSym, f.hs.splitterGranaten, Aktion::Granate);
    }
    f.anzeige.belegeUntenRechtsBis(zeileY - 14.0f * f.m);
    if (f.hw.laedtNach && !imAnzug) {
        if (!ringAn || (f.zuschauerHud && !f.zusatz.zuschauerFirstPerson)) {
            const float b = 220.0f * f.m, h = 8.0f * f.m, x = f.mx - 0.5f * b, y = f.my + 150.0f * f.m;
            DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, b + 4.0f, h + 4.0f}, SCHATTEN);
            DrawRectangleRec(Rectangle{x, y, b * f.hw.nachladeAnteil, h}, WEISS);
        }
    } else if (knapp && !f.hs.tot && f.hs.plattenAnteil <= 0.0f && (!f.zuschauerHud || f.zusatz.zuschauerFirstPerson)) {
        // Deutliche Warnung unter dem Fadenkreuz: Taste und was zu tun ist, auf dunklem Grund.
        const bool leer = f.hw.munition == 0;
        const bool nichtsMehr = leer && f.hw.reserve == 0;
        std::string hinweis = nichtsMehr ? Tw("Keine Munition mehr") : (leer ? Tw("Magazin leer") : Tw("Nachladen"));
        std::string taste = (nichtsMehr || f.zuschauerHud) ? std::string() : tasteKurz(f, Aktion::Nachladen);
        // Leer und ohne Reserve: Eine andere Waffe im Loadout hat vielleicht noch Munition.
        if (nichtsMehr && (!f.andereWaffe.empty() || waffenAnzahl > 1)) {
            for (int platz = 0; platz < waffenAnzahl; ++platz) {
                if (platz == f.hwAktiv) continue;
                const WaffenZustand& r = f.hwPlaetze[static_cast<std::size_t>(platz)];
                if (r.munition > 0 || r.reserve != 0) {
                    if (!f.zuschauerHud) taste = tasteKurz(f, aktionFuerPlatz(platz));
                    hinweis += platz == 0 ? Tw("  ·  Primärwaffe ziehen")
                                          : (platz == 1 ? Tw("  ·  Sekundärwaffe ziehen") : Tw("  ·  Spezialwaffe ziehen"));
                    break;
                }
            }
        }
        const float kb = taste.empty() ? 0.0f : kappenBreite(f, taste, f.klein) + 10.0f * f.m;
        const float gesamt = kb + f.anzeige.textBreite(hinweis, f.klein);
        const float x = f.mx - 0.5f * gesamt, y = f.my + 146.0f * f.m;
        const Color farbe = leer ? ROT : f.gelb;
        DrawRectangleRec(Rectangle{x - 14.0f * f.m, y - 7.0f * f.m, gesamt + 28.0f * f.m, 1.24f * f.klein + 14.0f * f.m},
                         mitDeckkraft(Color{10, 14, 19, 150}, leer ? puls : 1.0f));
        if (!taste.empty()) zeichneKappe(f, taste, x, y, f.klein, 1.0f);
        f.anzeige.text(hinweis, x + kb, y + 0.12f * f.klein, f.klein, farbe);
    }
}

// Kompass-Leiste (Entscheidung 13; im Hardcore ausgeblendet): unter EMP "EMP · KEIN SIGNAL".
void zeichneKompass(const HudFrame& f, float& oben) {
    if (f.hc || (f.e && !f.e->kompassAn) || !f.hudAktiv || f.hs.tot) return;

    const WellenZustand& wz = f.z.wellen;
    const float kb = 440.0f * f.m, kh = std::round(24.0f * f.m);
    const float kx = f.mx - 0.5f * kb;
    if (f.empAktiv) {
        DrawRectangleRec(Rectangle{kx, oben, kb, kh}, Color{8, 16, 24, 195});
        DrawRectangleRec(Rectangle{kx, oben + kh - std::max(1.0f, f.m), kb, std::max(1.0f, f.m)},
                         mitDeckkraft(Color{74, 224, 255, 255}, 0.55f));
        const std::string sig = T("bosse.emp_kein_signal", "EMP · KEIN SIGNAL");
        const float sg = 0.78f * f.klein;
        f.anzeige.text(sig, f.mx - 0.5f * f.anzeige.textBreite(sig, sg), oben + 0.5f * (kh - sg) - 1.0f * f.m, sg,
                       mitDeckkraft(Color{110, 238, 255, 255}, 0.72f + 0.25f * std::sin(f.empTakt * 7.1f)));
        oben += kh + 12.0f * f.m;
        return;
    }

    const float gradBreite = 140.0f; // so viele Grad passen auf die Leiste
    // Blickrichtung als Kompass-Winkel: 0 = Nord (-Z), 90 = Ost (+X).
    const float blick = std::atan2(std::sin(f.kameraGier), -std::cos(f.kameraGier)) * 180.0f / PI;
    auto versatz = [&](float grad) { // -180..180: wie weit die Richtung rechts von der Mitte liegt
        float d = std::fmod(grad - blick, 360.0f);
        if (d > 180.0f) d -= 360.0f;
        if (d < -180.0f) d += 360.0f;
        return d;
    };
    DrawRectangleRec(Rectangle{kx, oben, kb, kh}, Color{10, 14, 19, 120});
    DrawRectangleRec(Rectangle{kx, oben + kh - std::max(1.0f, f.m), kb, std::max(1.0f, f.m)}, Color{255, 255, 255, 60});
    static const char* const NAMEN[8] = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
    for (int g = 0; g < 360; g += 15) {
        const float d = versatz(static_cast<float>(g));
        if (std::abs(d) > 0.5f * gradBreite) continue;
        const float x = f.mx + d / gradBreite * kb;
        const float rand01 = 1.0f - sanft((std::abs(d) / (0.5f * gradBreite) - 0.75f) / 0.25f); // zum Rand hin blasser
        if (g % 45 == 0) {
            const bool haupt = g % 90 == 0;
            const std::string n = Tw(NAMEN[g / 45]);
            const float ng = haupt ? 0.92f * f.klein : 0.72f * f.klein;
            f.anzeige.text(n, x - 0.5f * f.anzeige.textBreite(n, ng), oben + 0.5f * (kh - ng) - 1.0f * f.m, ng,
                           mitDeckkraft(g == 0 ? f.gelb : WEISS, (haupt ? 1.0f : 0.6f) * rand01));
        } else {
            DrawRectangleRec(
                Rectangle{x - 0.5f * std::max(1.0f, f.m), oben + 0.55f * kh, std::max(1.0f, 1.3f * f.m), 0.28f * kh},
                mitDeckkraft(WEISS, 0.45f * rand01));
        }
    }
    // Marke in der Mitte: dorthin schaust du.
    f.anzeige.zeichneDreieckAA(Vector2{f.mx - 5.0f * f.m, oben + kh + 1.0f * f.m}, Vector2{f.mx, oben + kh + 7.0f * f.m},
                               Vector2{f.mx + 5.0f * f.m, oben + kh + 1.0f * f.m}, mitDeckkraft(WEISS, 0.9f));
    // Tor-Marken: an welchen Toren zuletzt Gegner erschienen sind (jede bleibt 10 s stehen, dann blendet sie
    // aus). Liegt ein Tor außerhalb der Leiste, sitzt seine Marke am Rand: Dorthin musst du dich drehen.
    for (int tor = 0; tor < 4 && wz.phase == WellenPhase::Kampf; ++tor) {
        const float seit = wz.torSeit[static_cast<std::size_t>(tor)];
        if (seit >= 10.0f) continue;
        const float d = std::clamp(versatz(90.0f * static_cast<float>(tor)), -0.5f * gradBreite, 0.5f * gradBreite);
        const float x = f.mx + d / gradBreite * kb;
        const float deck = 1.0f - sanft((seit - 8.0f) / 2.0f);
        const float th = std::round(0.95f * kh);
        DrawRectangleRec(Rectangle{x - 0.5f * th - 3.0f * f.m, oben, th + 6.0f * f.m, kh},
                         mitDeckkraft(Color{150, 26, 20, 215}, deck));
        f.sym.zeichneMitte("tor", x, oben + 0.5f * kh, 0.8f * th, mitDeckkraft(WEISS, deck));
    }
    oben += kh + 12.0f * f.m;
}

// --- Wellenrisiko („Doppelt oder Nichts“): Banner in der Pause & kleine Anzeige im Kampf ---
void zeichneWellenRisiko(const HudFrame& f, float& oben) {
    const WellenZustand& wz = f.z.wellen;
    const SpielerZustand& s = f.z.spieler;
    const WellenRisikoWerte wr = f.zusatz.werte ? f.zusatz.werte->wellenRisiko : WellenRisikoWerte{};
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
        const float puls = 0.5f + 0.5f * std::sin(static_cast<float>(f.spielzeit) * 5.2f);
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
            !angenommen && f.zusatz.eigenerPlatz >= 0 && f.zusatz.eigenerPlatz < MAX_KOOP_SPIELER &&
            (wz.risikoStimmenMaske & (1u << f.zusatz.eigenerPlatz)) != 0u;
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

        const float g1 = 1.12f * f.klein;
        const float g2 = 0.85f * f.klein;
        const float gBel = 0.85f * f.klein;
        const float gt = 0.92f * f.klein;
        const std::string tasteStr = tasteKurz(f, Aktion::WellenRisiko);
        const bool zeigeTaste = !angenommen && !selbstGestimmt;
        const float kappeB =
            zeigeTaste ? (std::max(f.anzeige.textBreite(tasteStr, gt * 1.04f) + 0.78f * gt, 1.48f * gt) + 10.0f * f.m) : 0.0f;
        const float ctaPadX = 14.0f * f.m;
        const float ctaInhaltB = kappeB + f.anzeige.textBreite(aktionText, gt);
        const float ctaB = std::max(ctaInhaltB + ctaPadX * 2.0f, (benoetigt > 1 ? 185.0f : 140.0f) * f.m);

        const float belSymH = std::round(15.0f * f.m);
        const float belSymB = f.sym.breite("xp", belSymH) + 5.0f * f.m;
        const float infoZeileB = f.anzeige.textBreite(rInfo, g2) + 16.0f * f.m + belSymB + f.anzeige.textBreite(belLabel, gBel);
        const float linksB = std::max(f.anzeige.textBreite(zeile1, g1), infoZeileB);
        const float medGroesse = std::round(46.0f * f.m);
        const float padX = 18.0f * f.m;
        const float trennerGap = 24.0f * f.m;
        const float boxB = std::min(static_cast<float>(f.breite) - 72.0f * f.m,
                                    padX * 2.0f + 6.0f * f.m + medGroesse + 14.0f * f.m + linksB + trennerGap + ctaB);
        const float boxH = std::round((benoetigt > 1 ? 86.0f : 78.0f) * f.m);
        const float bx = f.mx - 0.5f * boxB;
        const float by = oben + 8.0f * f.m;

        // Sanft pulsierender Außen-Schein (Amber/Gold im Angebot, Smaragd nach Annahme).
        const float scheinA = angenommen ? (0.14f + 0.06f * puls) : (0.18f + 0.16f * puls);
        const float scheinB = angenommen ? (0.07f + 0.03f * puls) : (0.08f + 0.09f * puls);
        f.anzeige.zeichneRundRechteckAA(Rectangle{bx - 6.0f * f.m, by - 6.0f * f.m, boxB + 12.0f * f.m, boxH + 12.0f * f.m},
                                        0.20f, 0.0f, mitDeckkraft(kante, scheinB), BLANK);
        f.anzeige.zeichneRundRechteckAA(Rectangle{bx - 2.5f * f.m, by - 2.5f * f.m, boxB + 5.0f * f.m, boxH + 5.0f * f.m},
                                        0.17f, 0.0f, mitDeckkraft(kante, scheinA), BLANK);

        // Kontrastreiche taktische Karte mit dezenter Kopf-Tönung und klarem Gold/Smaragd-Rahmen.
        const float rahmenDicke = std::max(1.5f, (angenommen ? 1.8f : (1.8f + 0.7f * puls)) * f.m);
        const Color rahmenFarbe = angenommen ? mitDeckkraft(smaragd, 0.88f)
                                             : mitDeckkraft(goldHell, 0.78f + 0.22f * puls);
        f.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, boxB, boxH}, 0.14f, rahmenDicke,
                                        Color{11, 15, 22, 236}, rahmenFarbe);
        // Dezente warme Oberkanten-Tönung im Inneren der Karte.
        DrawRectangleRec(Rectangle{bx + 5.0f * f.m, by + rahmenDicke, boxB - 10.0f * f.m, boxH * 0.44f},
                         mitDeckkraft(kante, angenommen ? 0.09f : (0.11f + 0.05f * puls)));
        // Markante linke Akzent-Leiste.
        DrawRectangleRec(Rectangle{bx + 1.0f, by + 5.0f * f.m, std::max(4.0f, 5.0f * f.m), boxH - 10.0f * f.m}, kante);

        // Linkes Symbol-Medaillon.
        const float medX = bx + padX + 4.0f * f.m;
        const float medY = by + 0.5f * (boxH - medGroesse);
        f.anzeige.zeichneRundRechteckAA(Rectangle{medX, medY, medGroesse, medGroesse}, 0.24f, std::max(1.0f, 1.4f * f.m),
                                        mitDeckkraft(kante, angenommen ? 0.18f : (0.16f + 0.09f * puls)),
                                        mitDeckkraft(kante, 0.65f));
        const float symH = std::round(28.0f * f.m);
        const char* iconName = angenommen ? "haken" : "warnung";
        const float symW = f.sym.breite(iconName, symH);
        f.sym.zeichneMitSchatten(iconName, medX + 0.5f * (medGroesse - symW), medY + 0.5f * (medGroesse - symH),
                                 symH, angenommen ? smaragd : goldHell);

        // Titel, Risiko-Info und hervorgehobene Belohnung.
        const float tx = medX + medGroesse + 14.0f * f.m;
        const float textOben = by + (benoetigt > 1 ? 15.0f : 13.0f) * f.m;
        f.anzeige.textKontur(zeile1, tx, textOben, g1, angenommen ? smaragd : goldHell);

        const float zeile2Y = textOben + g1 + 9.0f * f.m;
        f.anzeige.text(rInfo, tx, zeile2Y, g2, mitDeckkraft(WEISS, 0.92f));
        const float belX = tx + f.anzeige.textBreite(rInfo, g2) + 12.0f * f.m;
        const float belPillB = belSymB + f.anzeige.textBreite(belLabel, gBel) + 14.0f * f.m;
        const float belPillH = std::round(gBel + 8.0f * f.m);
        if (belX + belPillB < bx + boxB - padX - ctaB - 8.0f * f.m) {
            f.anzeige.zeichneRundRechteckAA(Rectangle{belX, zeile2Y - 4.0f * f.m, belPillB, belPillH}, 0.30f,
                                            std::max(1.0f, f.m), mitDeckkraft(gold, 0.15f), mitDeckkraft(gold, 0.45f));
            f.sym.zeichneMitSchatten("xp", belX + 7.0f * f.m, zeile2Y - 4.0f * f.m + 0.5f * (belPillH - belSymH),
                                     belSymH, goldHell);
            f.anzeige.text(belLabel, belX + 7.0f * f.m + belSymB, zeile2Y, gBel, goldHell);
        } else {
            f.anzeige.text("·  " + belLabel, belX - 4.0f * f.m, zeile2Y, gBel, goldHell);
        }

        // Rechte Aktions-Box: prominenter [H]-Knopf + Koop-Stimmensegmente.
        const float ctaX = bx + boxB - padX - ctaB;
        const float ctaH = std::round((benoetigt > 1 ? 42.0f : 44.0f) * f.m);
        const float ctaY = by + (benoetigt > 1 ? 11.0f * f.m : 0.5f * (boxH - ctaH));
        const Color ctaRahmen = (angenommen || selbstGestimmt) ? mitDeckkraft(smaragd, 0.80f)
                                                               : mitDeckkraft(goldHell, 0.85f + 0.15f * puls);
        const Color ctaFuellung = (angenommen || selbstGestimmt)
                                      ? mitDeckkraft(smaragd, 0.16f)
                                      : mitDeckkraft(gold, 0.18f + 0.10f * puls);
        f.anzeige.zeichneRundRechteckAA(Rectangle{ctaX, ctaY, ctaB, ctaH}, 0.22f, std::max(1.3f, 1.6f * f.m),
                                        ctaFuellung, ctaRahmen);

        const float inhaltX = ctaX + 0.5f * (ctaB - ctaInhaltB);
        if (zeigeTaste) {
            const float kb = std::max(f.anzeige.textBreite(tasteStr, gt * 1.04f) + 0.78f * gt, 1.48f * gt);
            const float kh = std::round(1.34f * gt);
            const Rectangle kr{std::round(inhaltX), std::round(ctaY + 0.5f * (ctaH - kh)), std::round(kb), kh};
            f.anzeige.zeichneRundRechteckAA(kr, 0.28f, std::max(1.4f, 1.6f * f.m), Color{24, 19, 8, 240}, goldHell);
            const float tbb = f.anzeige.textBreite(tasteStr, gt * 1.04f);
            f.anzeige.textOhneSchatten(tasteStr, kr.x + 0.5f * (kr.width - tbb), kr.y + 0.12f * gt, gt * 1.04f, goldHell);
            f.anzeige.textKontur(aktionText, inhaltX + kappeB, ctaY + 0.5f * (ctaH - gt), gt, WEISS);
        } else {
            f.anzeige.textKontur(aktionText, inhaltX, ctaY + 0.5f * (ctaH - gt), gt, smaragd);
        }

        // Koop-Abstimmungs-Segmente (z. B. 0/2, 1/3, 2/4) sauber unter der Aktions-Box.
        if (benoetigt > 1) {
            const float segGap = 5.0f * f.m;
            const float segH = std::round(8.0f * f.m);
            const float segY = ctaY + ctaH + 8.0f * f.m;
            const float segB = (ctaB - segGap * static_cast<float>(benoetigt - 1)) / static_cast<float>(benoetigt);
            for (int i = 0; i < benoetigt; ++i) {
                const bool voll = i < stimmen;
                const Rectangle sr{ctaX + static_cast<float>(i) * (segB + segGap), segY, segB, segH};
                const Color sFuell = voll ? (angenommen ? smaragd : gold) : Color{255, 255, 255, 26};
                const Color sRand = voll ? (angenommen ? mitDeckkraft(smaragd, 0.95f) : goldHell) : Color{255, 255, 255, 70};
                f.anzeige.zeichneRundRechteckAA(sr, 0.45f, std::max(1.0f, f.m), sFuell, sRand);
            }
        }
        oben = by + boxH + 8.0f * f.m;
    } else if (wz.phase == WellenPhase::Kampf && wz.risikoAktiv != WellenRisiko::Keins && !s.tot) {
        std::string rName, rInfo, rBel, rKurz;
        risikoInfos(wz.risikoAktiv, rName, rInfo, rBel, rKurz);
        const std::string pillText = Tf("wellen_risiko.aktiv_kurz", "RISIKO AKTIV: {0}  ·  {1}", {rName, rKurz});
        const Color gold = Color{255, 196, 56, 255};
        const Color goldHell = Color{255, 224, 118, 255};
        const float pg = 0.86f * f.klein;
        const float psh = std::round(1.10f * pg);
        const float padX = 14.0f * f.m;
        const float pb = padX * 2.0f + 4.0f * f.m + f.sym.breite("warnung", psh) + 8.0f * f.m + f.anzeige.textBreite(pillText, pg);
        const float ph = std::round(30.0f * f.m);
        const float px = f.mx - 0.5f * pb;
        const float py = oben + 4.0f * f.m;
        f.anzeige.zeichneRundRechteckAA(Rectangle{px, py, pb, ph}, 0.24f, std::max(1.2f, 1.3f * f.m),
                                        Color{14, 18, 26, 222}, mitDeckkraft(gold, 0.78f));
        DrawRectangleRec(Rectangle{px + 1.0f, py + 4.0f * f.m, std::max(3.0f, 3.5f * f.m), ph - 8.0f * f.m}, gold);
        float sx = px + padX + 3.0f * f.m;
        sx += f.sym.zeichneMitSchatten("warnung", sx, py + 0.5f * (ph - psh), psh, goldHell) + 8.0f * f.m;
        f.anzeige.textKontur(pillText, sx, py + 0.5f * (ph - pg), pg, goldHell);
        oben = py + ph + 5.0f * f.m;
    }
}

// --- Wellen-Modus (M3; seit M5d mit Kompass, Symbolen, Countdown und bewegten Ansagen) -------------
void zeichneWellenStatus(const HudFrame& f) {
    const WellenZustand& wz = f.z.wellen;
    if (wz.phase == WellenPhase::Aus) return;

    float oben = f.rand;
    zeichneKompass(f, oben);

    // Welle und verbleibende Gegner als eine Zeile mit Symbolen (umrandet, damit sie vor dem Himmel lesbar ist).
    const int rest = static_cast<int>(std::ceil(std::max(wz.rest, 0.0f)));
    std::string titel;
    Color titelFarbe = WEISS;
    if (wz.pausiert) {
        titel = wz.welle >= 1 ? (Tw("Welle ") + std::to_string(wz.welle) + Tw(" · Gestoppt")) : Tw("Wellen gestoppt");
        titelFarbe = f.gelb;
    } else if (wz.phase == WellenPhase::Vorbereitung) {
        titel = Tw("Vorbereitung");
    } else if (wz.phase == WellenPhase::Pause) {
        titel = Tw("Welle ") + std::to_string(wz.welle) + Tw(" geschafft");
        titelFarbe = GRUEN;
    } else {
        titel = Tw("Welle ") + std::to_string(wz.welle);
    }
    const float sh = std::round(0.82f * f.mittel);
    std::string zusatzText;
    const char* zusatzSymbol = nullptr;
    if (wz.phase == WellenPhase::Kampf && !f.hc) {
        zusatzText = std::to_string(wz.uebrig);
        zusatzSymbol = "gegner_soldat";
    } else if (!wz.pausiert && (wz.phase == WellenPhase::Vorbereitung || wz.phase == WellenPhase::Pause)) {
        zusatzText = TextFormat("%d:%02d", rest / 60, rest % 60);
        zusatzSymbol = "uhr";
    } else if (wz.pausiert) {
        int aktiv = 0;
        for (const SoldatZustand& g : f.z.soldaten) aktiv += (g.lebt && !g.puppe) ? 1 : 0;
        if (aktiv > 0) {
            zusatzText = std::to_string(aktiv);
            zusatzSymbol = "gegner_soldat";
        }
    }
    const float bTitel = f.anzeige.textBreite(titel, f.mittel);
    const float bZusatz =
        zusatzSymbol ? 26.0f * f.m + f.sym.breite(zusatzSymbol, sh) + 7.0f * f.m + f.anzeige.textBreite(zusatzText, f.mittel)
                     : 0.0f;
    float x = f.mx - 0.5f * (f.sym.breite("welle", sh) + 9.0f * f.m + bTitel + bZusatz);
    x += f.sym.zeichneMitSchatten("welle", x, oben + 0.5f * (f.mittel - sh), sh, titelFarbe) + 9.0f * f.m;
    f.anzeige.textKontur(titel, x, oben, f.mittel, titelFarbe);
    x += bTitel;
    if (zusatzSymbol) {
        x += 26.0f * f.m;
        const Color zf = wz.phase == WellenPhase::Kampf ? Color{255, 125, 105, 255} : WEISS;
        x += f.sym.zeichneMitSchatten(zusatzSymbol, x, oben + 0.5f * (f.mittel - sh), sh, zf) + 7.0f * f.m;
        f.anzeige.textKontur(zusatzText, x, oben, f.mittel, zf);
    }
    oben += f.mittel + 4.0f * f.m;
    // Tor-Ansage: „Gegner am Nordtor“ (4 s lang, sobald Gegner an einem anderen Tor erscheinen).
    if (wz.phase == WellenPhase::Kampf && wz.tor >= 0 && wz.seitTor < 4.0f && wz.seitWellenStart >= 3.5f) {
        const float deck = sanft(wz.seitTor / 0.2f) * (1.0f - sanft((wz.seitTor - 3.3f) / 0.7f));
        const std::string ansage = std::string(Tw("Gegner am ")) + Tw(torName(wz.tor));
        f.anzeige.textKontur(ansage, f.mx - 0.5f * f.anzeige.textBreite(ansage, f.klein), oben, f.klein,
                             mitDeckkraft(Color{255, 150, 130, 255}, deck));
        oben += f.klein + 4.0f * f.m;
    } else if (wz.phase == WellenPhase::Pause && wz.rest > 0.0f && wz.seitWellenStart > 0.0f) {
        const std::string info = Tw("Munition, Panzerung und Granaten aufgefüllt");
        f.anzeige.textKontur(info, f.mx - 0.5f * f.anzeige.textBreite(info, 0.9f * f.klein), oben, 0.9f * f.klein,
                             mitDeckkraft(WEISS, 0.8f));
        oben += f.klein + 4.0f * f.m;
    }
    zeichneWellenRisiko(f, oben);
    f.anzeige.belegeObenBis(oben);

    // Große Ansage zu Beginn einer Welle: Der Titel schnellt herein, ein Akzentstrich wächst darunter.
    // In einer Kommandant-VEX-Endboss-Welle übernimmt die eigene Boss-Ankündigung (kein Überlappen).
    if (wz.phase == WellenPhase::Kampf && wz.seitWellenStart < 3.6f && !f.z.vex.aktiv) {
        const float t = wz.seitWellenStart;
        const float deck = sanft(t / 0.18f) * (1.0f - sanft((t - 2.9f) / 0.7f));
        const float pop = 1.0f + 0.9f * (1.0f - sanft(t / 0.28f));
        const std::string gross1 = Tw("WELLE ") + std::to_string(wz.welle);
        const float g = 1.35f * f.gross * pop;
        const float y = 0.22f * static_cast<float>(f.hoehe);
        f.anzeige.textKontur(gross1, f.mx - 0.5f * f.anzeige.textBreite(gross1, g), y - 0.5f * (g - 1.35f * f.gross), g,
                             mitDeckkraft(WEISS, deck));
        const float strich = 0.5f * f.anzeige.textBreite(gross1, 1.35f * f.gross) * sanft((t - 0.1f) / 0.45f);
        const float sy = y + 1.35f * f.gross + 4.0f * f.m;
        DrawRectangleRec(Rectangle{f.mx - strich, sy, 2.0f * strich, std::max(3.0f, 5.0f * f.m)}, mitDeckkraft(f.akzent, deck));
        std::string zeile = std::string(Tw("Die ")) + Tw(GEGNER_FRAKTION) + Tw(" greift an");
        if (wz.tor >= 0) zeile += std::string("  ·  ") + Tw(torName(wz.tor));
        const float zdeck = deck * sanft((t - 0.35f) / 0.3f);
        f.anzeige.textKontur(zeile, f.mx - 0.5f * f.anzeige.textBreite(zeile, f.mittel), sy + 16.0f * f.m, f.mittel,
                             mitDeckkraft(WEISS, zdeck));
    }
    // Countdown vor der nächsten Welle: die letzten fünf Sekunden groß in der Mitte, jede Zahl springt herein.
    if (!wz.pausiert && (wz.phase == WellenPhase::Vorbereitung || wz.phase == WellenPhase::Pause) && wz.rest > 0.0f &&
        wz.rest <= 5.0f && !f.z.spieler.tot) {
        const float bruch = static_cast<float>(rest) - wz.rest; // 0 direkt nach dem Wechsel der Zahl, wächst bis 1
        const float pop = 1.0f + 0.55f * (1.0f - sanft(bruch / 0.22f));
        const float deck = 1.0f - 0.55f * sanft((bruch - 0.55f) / 0.45f);
        const std::string zahl = std::to_string(rest);
        const float g = 1.9f * f.gross * pop;
        const float y = 0.20f * static_cast<float>(f.hoehe);
        const std::string kopf = Tw("Welle ") + std::to_string(wz.welle + 1) + Tw(" in");
        f.anzeige.textKontur(kopf, f.mx - 0.5f * f.anzeige.textBreite(kopf, f.mittel), y, f.mittel, mitDeckkraft(WEISS, 0.9f));
        f.anzeige.textKontur(zahl, f.mx - 0.5f * f.anzeige.textBreite(zahl, g),
                             y + f.mittel + 6.0f * f.m - 0.5f * (g - 1.9f * f.gross), g,
                             mitDeckkraft(rest <= 3 ? f.gelb : WEISS, deck));
    }
    // Zwischenziel alle 5 Wellen.
    if (wz.seitZwischenziel < 4.0f) {
        const float deckkraft = sanft(wz.seitZwischenziel / 0.3f) * (1.0f - sanft((wz.seitZwischenziel - 3.3f) / 0.7f));
        const float pop = 1.0f + 0.4f * (1.0f - sanft(wz.seitZwischenziel / 0.2f));
        const std::string gross1 = Tw("Zwischenziel erreicht!");
        const std::string zeile = "+" + std::to_string(wz.zwischenzielXp) + Tw(" Bonus-XP");
        const float g = f.gross * pop;
        const float y = 0.30f * static_cast<float>(f.hoehe);
        f.anzeige.textKontur(gross1, f.mx - 0.5f * f.anzeige.textBreite(gross1, g), y - 0.5f * (g - f.gross), g,
                             mitDeckkraft(f.gelb, deckkraft));
        f.anzeige.textKontur(zeile, f.mx - 0.5f * f.anzeige.textBreite(zeile, f.mittel), y + f.gross + 6.0f * f.m, f.mittel,
                             mitDeckkraft(f.gelb, deckkraft));
    }
}

// --- Punktestand oben rechts: XP, Kills, Kopfschüsse als Symbol mit Zahl (im Hardcore ausgeblendet) ---
void zeichnePunktestand(const HudFrame& f) {
    if (f.hc) return;

    const AnzeigeZustand& a = f.z.anzeige;
    const float sh = std::round(1.05f * f.klein);
    float x = static_cast<float>(f.breite) - f.rand;
    auto posten = [&](const char* name, const std::string& wert, Color farbe) {
        x -= f.anzeige.textBreite(wert, f.klein);
        f.anzeige.text(wert, x, f.rand, f.klein, farbe);
        x -= f.sym.breite(name, sh) + 6.0f * f.m;
        f.sym.zeichneMitSchatten(name, x, f.rand + 0.5f * (f.klein - sh), sh, farbe);
        x -= 22.0f * f.m;
    };
    if (f.zusatz.koopAktiv) {
        if (f.zusatz.allesFrei) {
            const std::string frei = Tw("Alles frei");
            x -= f.anzeige.textBreite(frei, 0.85f * f.klein);
            f.anzeige.text(frei, x, f.rand + 0.08f * f.klein, 0.85f * f.klein, f.gelb);
            x -= 22.0f * f.m;
        }
        posten("ping", std::to_string(f.zusatz.pingMs) + " ms", mitDeckkraft(WEISS, 0.8f));
    }
    posten("kopfschuss", std::to_string(a.kopfschuesse), f.gelb);
    posten("kill", std::to_string(a.kills), WEISS);
    posten("xp", std::to_string(a.xpGesamt), Color{150, 205, 255, 255});
}

// --- Kill-Feed oben rechts (M5a; seit M5d mit Symbolen statt Text): Waffe, Kopfschuss, „durch die Wand“, Gegner ---
void zeichneKillFeed(const HudFrame& f) {
    if (f.e && !f.e->killFeedAn) return;

    float y = f.rand + f.klein + 16.0f * f.m;
    const float rechts = static_cast<float>(f.breite) - f.rand;
    const float zh = std::round(1.5f * f.klein);  // Höhe einer Zeile
    const float wh = std::round(0.92f * f.klein); // Waffen sind breit: etwas niedriger
    const float ih = std::round(1.08f * f.klein);
    for (const KillMeldung& k : f.z.anzeige.killFeed) {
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
        const float bossTagG = std::max(11.0f, std::round(0.68f * f.klein));
        const float bossTagB = istBoss ? (f.anzeige.textBreite(bossTag, bossTagG) + 10.0f * f.m) : 0.0f;
        const char* quelle = quellenSymbol(k);
        const bool waffe = k.quelle == KillQuelle::Waffe;
        const float qh = waffe ? wh : ih;
        const float luecke = 9.0f * f.m;
        float gesamt = (spieler.empty() ? 0.0f : f.anzeige.textBreite(spieler, f.klein)) + f.sym.breite(quelle, qh) + luecke;
        if (k.kopf) gesamt += ih + luecke;
        if (k.durchWand) gesamt += ih + luecke;
        if (istBoss) gesamt += bossTagB + 6.0f * f.m;
        gesamt += f.sym.breite(gegnerSymbol(k.gegner, k.puppe), ih) + 6.0f * f.m + f.anzeige.textBreite(gegner, f.klein);
        const Color bossAkzent = gegnerAkzentFarbe(k.gegner);
        float x = rechts - gesamt + (1.0f - ein) * 40.0f * f.m;
        DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, gesamt + 20.0f * f.m, zh},
                         mitDeckkraft(istBoss ? Color{18, 16, 22, 175} : Color{10, 14, 19, 135}, deck));
        DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, std::max(2.0f, (istBoss ? 3.5f : 3.0f) * f.m), zh},
                         mitDeckkraft(k.kopf ? f.gelb : (istBoss ? bossAkzent : WEISS), 0.9f * deck));
        const float ty = y + 0.5f * (zh - f.klein);
        if (!spieler.empty()) {
            f.anzeige.text(spieler, x, ty, f.klein, mitDeckkraft(Color{110, 215, 255, 255}, deck));
            x += f.anzeige.textBreite(spieler, f.klein);
        }
        x += f.sym.zeichne(quelle, x, y + 0.5f * (zh - qh), qh, mitDeckkraft(WEISS, deck)) + luecke;
        if (k.kopf) x += f.sym.zeichne("kopfschuss", x, y + 0.5f * (zh - ih), ih, mitDeckkraft(f.gelb, deck)) + luecke;
        if (k.durchWand) x += f.sym.zeichne("wandkill", x, y + 0.5f * (zh - ih), ih, mitDeckkraft(PANZERFARBE, deck)) + luecke;
        const Color gf = mitDeckkraft(bossAkzent, deck);
        if (istBoss) {
            const float pillH = bossTagG + 4.0f * f.m;
            const float pillY = y + 0.5f * (zh - pillH);
            DrawRectangleRec(Rectangle{x, pillY, bossTagB, pillH}, mitDeckkraft(bossAkzent, 0.22f * deck));
            DrawRectangleLinesEx(Rectangle{x, pillY, bossTagB, pillH}, 1.0f, mitDeckkraft(bossAkzent, 0.85f * deck));
            f.anzeige.text(bossTag, x + 5.0f * f.m, pillY + 2.0f * f.m, bossTagG, gf);
            x += bossTagB + 6.0f * f.m;
        }
        x += f.sym.zeichne(gegnerSymbol(k.gegner, k.puppe), x, y + 0.5f * (zh - ih), ih, gf) + 6.0f * f.m;
        f.anzeige.text(gegner, x, ty, f.klein, gf);
        y += zh + 6.0f * f.m;
    }
}

// --- Hinweise zur Bedienung (M5d): eine Zeile im passenden Moment, nur in den ersten Runden ---
void zeichneBedienHinweise(const HudFrame& f) {
    const SpielerZustand& s = f.z.spieler;
    const WellenZustand& wz = f.z.wellen;
    const WaffenZustand& w = f.z.waffe;
    if (!f.zusatz.hinweise || s.tot || f.zusatz.scoreboardOffen || s.moerserZielt) return;

    struct Hinweis {
        std::string taste, text;
    };
    std::vector<Hinweis> liste;
    float deck = 1.0f;
    const bool wellen = wz.phase != WellenPhase::Aus;
    if (wellen && s.panzerungMax > 0.0f && s.panzerung < s.panzerungMax - 0.5f && s.ersatzPlatten > 0 && s.plattenAnteil <= 0.0f &&
        wz.phase == WellenPhase::Kampf) {
        liste.push_back({tasteKurz(f, Aktion::Platte), Tw("Platte einsetzen (halten: mehrere)")});
    } else if (wz.phase == WellenPhase::Vorbereitung && wz.rest > 5.0f) {
        liste.push_back({tasteKurz(f, Aktion::Werkbank), Tw("Werkbank")});
        liste.push_back({tasteKurz(f, Aktion::Scoreboard), Tw("Übersicht")});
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
        liste.push_back({tasteKurz(f, Aktion::Granate), toedlichText});
        liste.push_back({tasteKurz(f, Aktion::Taktisch), taktikText});
        liste.push_back({tasteKurz(f, Aktion::Messer), Tw("Messer")});
    } else if (wz.phase == WellenPhase::Kampf && wz.welle == 2 && wz.seitWellenStart > 4.0f && wz.seitWellenStart < 14.0f &&
               (f.waffe.feuermodi || w.unterlaufArt != 0)) {
        deck = sanft((wz.seitWellenStart - 4.0f) / 0.5f) * (1.0f - sanft((wz.seitWellenStart - 12.5f) / 1.5f));
        if (f.waffe.feuermodi) liste.push_back({tasteKurz(f, Aktion::Feuermodus), Tw("Feuermodus")});
        if (w.unterlaufArt != 0) liste.push_back({tasteKurz(f, Aktion::Unterlauf), Tw("Unterlauf-Waffe")});
        liste.push_back({tasteKurz(f, Aktion::Inspizieren), Tw("Waffe ansehen")});
    } else if (!wellen && f.spielzeit < 10.0) {
        deck = 1.0f - sanft(static_cast<float>(f.spielzeit - 8.5) / 1.5f);
        liste.push_back({tasteKurz(f, Aktion::Werkbank), Tw("Werkbank")});
        if (f.schiessstand) liste.push_back({"", Tw("Rechts Zielscheiben (10 bis 150 m)  ·  Mitte Puppen  ·  Links Auflage und Wände")});
    }
    if (liste.empty() || deck <= 0.01f) return;

    const float g = 0.92f * f.klein;
    float gesamt = 0.0f;
    for (const Hinweis& h : liste) {
        gesamt += (h.taste.empty() ? 0.0f : kappenBreite(f, h.taste, g) + 8.0f * f.m) + f.anzeige.textBreite(h.text, g) +
                  26.0f * f.m;
    }
    gesamt -= 26.0f * f.m;
    float x = f.mx - 0.5f * gesamt;
    const float y = static_cast<float>(f.hoehe) - f.rand - 96.0f * f.m;
    DrawRectangleRec(Rectangle{x - 16.0f * f.m, y - 8.0f * f.m, gesamt + 32.0f * f.m, 1.24f * g + 16.0f * f.m},
                     mitDeckkraft(Color{10, 14, 19, 140}, deck));
    for (const Hinweis& h : liste) {
        if (!h.taste.empty()) x += zeichneKappe(f, h.taste, x, y, g, deck) + 8.0f * f.m;
        f.anzeige.text(h.text, x, y + 0.12f * g, g, mitDeckkraft(WEISS, 0.92f * deck));
        x += f.anzeige.textBreite(h.text, g) + 26.0f * f.m;
    }
}

// --- Minimalistischer Rückkehr-Hinweis rechts im Schießstand („ESC Zurück“) ---
void zeichneSchiessstandZurueck(const HudFrame& f) {
    if (!f.schiessstand || !f.zusatz.schiessstandZurueck || f.z.spieler.tot || f.zusatz.scoreboardOffen || f.optikBild >= 0.5f) {
        return;
    }

    const float deck = 1.0f - std::clamp(f.optikBild * 2.0f, 0.0f, 1.0f);
    const float g = std::max(14.0f, std::round(0.84f * f.klein));
    const float kg = std::max(12.0f, std::round(0.84f * g));
    const std::string taste = "ESC";
    const std::string label = T("schiessstand.esc_zurueck", "Zurück");
    const float padX = std::round(10.0f * f.m);
    const float padY = std::round(6.0f * f.m);
    const float kb = kappenBreite(f, taste, kg);
    const float lb = f.anzeige.textBreite(label, g);
    const float gap = std::round(8.0f * f.m);
    const float b = padX + kb + gap + lb + padX;
    const float h = std::round(std::max(1.24f * kg, g) + 2.0f * padY);
    const float px = std::round(static_cast<float>(f.breite) - f.rand - b);
    const float py = std::round(0.48f * static_cast<float>(f.hoehe) - 0.5f * h);
    f.anzeige.zeichneRundRechteckAA(Rectangle{px, py, b, h}, 0.24f, std::max(1.0f, std::round(1.0f * f.m)),
                                    mitDeckkraft(Color{10, 14, 19, 130}, deck),
                                    mitDeckkraft(Color{232, 236, 240, 42}, deck));
    const float mitteY = py + 0.5f * h;
    const float kx = px + padX;
    zeichneKappe(f, taste, kx, mitteY - 0.62f * kg, kg, 0.88f * deck);
    f.anzeige.text(label, kx + kb + gap, mitteY - 0.5f * g, g, mitDeckkraft(WEISS, 0.86f * deck));
}

// --- Sandkasten-Hinweis oben links (kompakt, unter der FPS-Anzeige) ---
void zeichneSandkastenHinweis(const HudFrame& f) {
    if (!f.zusatz.sandkasten || f.zusatz.koopAktiv || f.z.spieler.tot || f.zusatz.scoreboardOffen) return;

    const float g = std::max(14.0f, std::round(0.82f * f.klein));
    const float sx = std::round(14.0f * f.m);
    float sy = std::round(46.0f * f.m);
    const float padX = std::round(10.0f * f.m);
    const float padY = std::round(6.0f * f.m);
    const float sh = std::round(1.05f * g);
    const std::string titelS = Tw("SANDKASTEN");
    const std::string tMenue = "F4";
    const std::string lMenue = Tw("Menü");
    const std::string tWerk = tasteKurz(f, Aktion::Werkbank);
    const std::string lWerk = Tw("Werkbank");
    const float b = 3.0f * f.m + padX + f.sym.breite("menue_sandkasten", sh) + 7.0f * f.m + f.anzeige.textBreite(titelS, g) +
                    14.0f * f.m + kappenBreite(f, tMenue, 0.88f * g) + 5.0f * f.m + f.anzeige.textBreite(lMenue, g) +
                    12.0f * f.m + kappenBreite(f, tWerk, 0.88f * g) + 5.0f * f.m + f.anzeige.textBreite(lWerk, g) + padX;
    const float h = std::max(sh, 1.24f * 0.88f * g) + 2.0f * padY;
    DrawRectangleRec(Rectangle{sx, sy, b, h}, Color{10, 14, 19, 175});
    DrawRectangleRec(Rectangle{sx, sy, std::max(2.0f, std::round(3.0f * f.m)), h}, f.akzent);
    float x = sx + 3.0f * f.m + padX;
    const float mitteY = sy + 0.5f * h;
    x += f.sym.zeichne("menue_sandkasten", x, mitteY - 0.5f * sh, sh, f.akzent) + 7.0f * f.m;
    f.anzeige.text(titelS, x, mitteY - 0.5f * g, g, f.gelb);
    x += f.anzeige.textBreite(titelS, g) + 14.0f * f.m;
    x += zeichneKappe(f, tMenue, x, mitteY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * f.m;
    f.anzeige.text(lMenue, x, mitteY - 0.5f * g, g, mitDeckkraft(WEISS, 0.90f));
    x += f.anzeige.textBreite(lMenue, g) + 12.0f * f.m;
    x += zeichneKappe(f, tWerk, x, mitteY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * f.m;
    f.anzeige.text(lWerk, x, mitteY - 0.5f * g, g, mitDeckkraft(WEISS, 0.90f));
    sy += h + 6.0f * f.m;
    if (f.zusatz.wellenPausiert || f.zusatz.unverwundbar) {
        float px = sx;
        auto pill = [&](const std::string& label, Color farbe) {
            const float pg = std::max(12.0f, std::round(0.74f * f.klein));
            const float pb = f.anzeige.textBreite(label, pg) + 16.0f * f.m;
            const float ph = pg + 8.0f * f.m;
            DrawRectangleRec(Rectangle{px, sy, pb, ph}, Color{10, 14, 19, 175});
            DrawRectangleRec(Rectangle{px, sy, std::max(2.0f, std::round(3.0f * f.m)), ph}, farbe);
            f.anzeige.text(label, px + 9.0f * f.m, sy + 4.0f * f.m, pg, farbe);
            px += pb + 8.0f * f.m;
        };
        if (f.zusatz.wellenPausiert) pill(Tw("WELLEN GESTOPPT"), f.gelb);
        if (f.zusatz.unverwundbar) pill(Tw("UNVERWUNDBAR"), PANZERFARBE);
    }
}

} // namespace

void zeichneHudStatus(const HudFrame& f) {
    if (!f.z.spieler.tot) {
        zeichneXpKette(f);
        zeichneMedaillen(f);
    }
    zeichneSerien(f);
    zeichnePlattenBruchBlitz(f);
    zeichneGesundheitUndPanzerung(f);
    zeichneMunitionUndWaffen(f);
    zeichneWellenStatus(f);
    zeichnePunktestand(f);
    zeichneKillFeed(f);
}

void zeichneHudHinweise(const HudFrame& f) {
    zeichneBedienHinweise(f);
    zeichneSchiessstandZurueck(f);
    zeichneSandkastenHinweis(f);
}

} // namespace milly::hud_intern
