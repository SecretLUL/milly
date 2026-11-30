// Ansicht 1 der Werkbank: Loadout-Hauptmenü (immer die Startseite der Werkbank).
// Bento-Dashboard über der abgedunkelten 3D-Werkstatt:
//   Kopfzeile: WERKBANK · LOADOUT, Level/XP (bzw. Sandkasten), 5 Loadout-Presets, Schießstand, ZURÜCK [B]
//   Spalte 1:  Waffen (Primärwaffe, Sekundärwaffe, Spezialwaffe mit Waffenmeister-Badge/Hinweis)
//   Spalte 2:  Ausrüstung (Tödlich [G], Taktik [Q], Feld-Ausrüstung [C])
//   Spalte 3:  Perks (3 Plätze: Tempo, Ausrüstung, Überleben mit direktem 1-Zeilen-Effekt & Klick-Wechsel)
//   Unten:     Kill-Serien (3 echte Loadout-Plätze mit ihrer echten Taste, Standard [5]/[6]/[7], erweiterbar per Pool-Picker)
#include "darstellung/werkbank_intern.h"
#include "darstellung/szenenbild.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly::werkbank {

namespace {

// Grundgerüst 29.11.2026: Anzeige-Daten aller 8 Kill-Serien kommen aus killstreakInfo (kern/werte.cpp).
struct KsAnzeige {
    const char* symbol = "";
    const char* titel = "";
    const char* info = "";
};

KsAnzeige ksAnzeige(int ksId) {
    const KillstreakInfo ki = killstreakInfo(static_cast<KillstreakArt>(std::clamp(ksId, 0, KILLSTREAK_ANZAHL - 1)));
    return {ki.symbol, T(ki.nameSchluessel, ki.nameStandard), T(ki.beschreibungSchluessel, ki.beschreibungStandard)};
}

int leseKillstreakSlot(const Loadout& loadout, int platz) {
    const int p = std::clamp(platz, 0, KILLSTREAK_PLAETZE - 1);
    return std::clamp(static_cast<int>(loadout.killstreaks[static_cast<std::size_t>(p)]), 0, KILLSTREAK_ANZAHL - 1);
}

// Die Taste, die diesen Kill-Serien-Platz im Spiel wirklich auslöst, z. B. "[5]" (Bugfix 29.11.2026: vorher stand hier
// fest [4]/[5]/[6], obwohl [4] seit v10 das Messer ausrüstet und die Plätze standardmäßig auf 5/6/7 liegen).
std::string killstreakTaste(const WerkbankDaten& daten, int platz) {
    static constexpr std::array<Aktion, KILLSTREAK_PLAETZE> AKTIONEN = {Aktion::Killstreak1, Aktion::Killstreak2,
                                                                       Aktion::Killstreak3};
    const Aktion a = AKTIONEN[static_cast<std::size_t>(std::clamp(platz, 0, KILLSTREAK_PLAETZE - 1))];
    const int code = daten.tasten ? (*daten.tasten)[static_cast<std::size_t>(a)] : standardTaste(a);
    const std::string kurz = tasteKurzName(code);
    return "[" + (kurz.empty() ? std::string("?") : kurz) + "]";
}

void schreibeKillstreakSlot(Loadout& loadout, int platz, int wert) {
    const int p = std::clamp(platz, 0, KILLSTREAK_PLAETZE - 1);
    const int w = std::clamp(wert, 0, KILLSTREAK_ANZAHL - 1);
    setzeKillstreakPlatz(loadout, p, static_cast<KillstreakArt>(w));
}

// Kurze Zusammenfassung der angebauten funktionalen Teile einer Waffe (z. B. "Holo · Schalldämpfer · 45-Schuss").
std::string kurzeTeileListe(const Werte& werte, const Bau& bau, WaffenKlasse klasse) {
    const std::vector<const AttachmentWerte*> teile = teileVon(werte, bau, klasse);
    std::string out;
    int gezeigt = 0;
    int rest = 0;
    for (const AttachmentWerte* a : teile) {
        if (istKosmetik(a->slot)) continue;
        if (gezeigt < 3) {
            if (!out.empty()) out += " · ";
            out += Tw(a->name);
            ++gezeigt;
        } else {
            ++rest;
        }
    }
    if (rest > 0) out += " +" + std::to_string(rest);
    if (out.empty()) return T("werkbank.waffe_keine_teile", "Keine Teile angebaut");
    return out;
}

// Zeichnet ein sauberes Wechsel-Symbol (zwei gegenläufige Pfeile) für die Perk-Karten wie im Mockup.
void zeichneWechselPfeile(ImDrawList* dl, ImVec2 mitte, float groesse, ImU32 farbe) {
    const float hw = 0.45f * groesse;
    const float dy = 0.24f * groesse;
    const float sp = 0.22f * groesse;
    const float dicke = std::max(1.3f, groesse * 0.10f);
    // Oberer Pfeil nach rechts
    const float y1 = mitte.y - dy;
    dl->AddLine(ImVec2(mitte.x - hw, y1), ImVec2(mitte.x + hw, y1), farbe, dicke);
    dl->AddLine(ImVec2(mitte.x + hw - sp, y1 - sp), ImVec2(mitte.x + hw, y1), farbe, dicke);
    dl->AddLine(ImVec2(mitte.x + hw - sp, y1 + sp), ImVec2(mitte.x + hw, y1), farbe, dicke);
    // Unterer Pfeil nach links
    const float y2 = mitte.y + dy;
    dl->AddLine(ImVec2(mitte.x - hw, y2), ImVec2(mitte.x + hw, y2), farbe, dicke);
    dl->AddLine(ImVec2(mitte.x - hw + sp, y2 - sp), ImVec2(mitte.x - hw, y2), farbe, dicke);
    dl->AddLine(ImVec2(mitte.x - hw + sp, y2 + sp), ImVec2(mitte.x - hw, y2), farbe, dicke);
}

// Zeichnet eine einzelne Waffen-Karte in Spalte 1 (Primär / Sekundär / Spezial).
void zeichneWaffenKarte(WerkbankKontext& ctx, ImVec2 pos, ImVec2 gr, int platz, const char* platzTitel,
                        WaffenKlasse waffe, bool waffenmeisterBadge, bool gesperrtDurchPerk) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 ende(pos.x + gr.x, pos.y + gr.y);
    const float rund = std::round(10.0f * m);
    const float pad = std::round(16.0f * m);

    // Karte (gedimmt, wenn Spezialwaffe ohne Waffenmeister-Perk)
    zeichneTafelRahmen(dl, pos, ende, rund, gesperrtDurchPerk ? 0.62f : 0.88f, false, 1.0f);

    // Kopfzeile der Karte: z. B. "PRIMÄRWAFFE · AR"
    const char* katKurz = kategorieKurzText(waffenKategorie(waffe));
    const std::string kopfText = std::string(platzTitel) + " · " + katKurz;
    const float kopfG = 0.86f * s.schrift;
    dl->AddText(schriftFett(), kopfG, ImVec2(pos.x + pad, pos.y + std::round(11.0f * m)),
                gesperrtDurchPerk ? IM_COL32(142, 148, 158, 170) : HELL, kopfText.c_str());

    // Optionales Waffenmeister-Badge oben rechts auf der 3. Karte
    if (waffenmeisterBadge) {
        const char* badgeTxt = T("werkbank.badge_waffenmeister", "Waffenmeister");
        const float bgG = 0.72f * s.schrift;
        const ImVec2 bts = schriftNormal()->CalcTextSizeA(bgG, 10000.0f, 0.0f, badgeTxt);
        const float bpX = std::round(10.0f * m);
        const float bh = std::round(24.0f * m);
        const float bb = bts.x + 2.0f * bpX;
        const ImVec2 ba(ende.x - pad - bb, pos.y + std::round(9.0f * m));
        const ImVec2 bc(ba.x + bb, ba.y + bh);
        dl->AddRectFilled(ba, bc, gesperrtDurchPerk ? IM_COL32(34, 32, 26, 170) : IM_COL32(62, 46, 18, 220), 0.5f * bh);
        dl->AddRect(ba, bc, stilFarbe(s.akzent, gesperrtDurchPerk ? 0.45f : 0.90f), 0.5f * bh);
        dl->AddText(schriftNormal(), bgG, ImVec2(std::round(ba.x + bpX), std::round(ba.y + 0.5f * (bh - bts.y))),
                    stilFarbe(s.akzentHell, gesperrtDurchPerk ? 0.65f : 1.0f), badgeTxt);
    }

    // Inhalt darunter: links Silhouette, rechts Name + Level + Teile + Knöpfe
    const float inhaltOben = pos.y + std::round(38.0f * m);
    const float inhaltH = ende.y - inhaltOben - std::round(10.0f * m);
    const float silB = std::round(gr.x * 0.44f);
    const float silH = std::min(inhaltH - 8.0f * m, std::round(78.0f * m));
    const char* sym = waffenSymbolName(waffe);
    const float ver = symbole().verhaeltnis(sym);
    const float drawH = std::min(silH, (silB - 12.0f * m) / std::max(ver, 0.1f));
    const float silMitteX = pos.x + pad + 0.5f * silB;
    const float silMitteY = inhaltOben + 0.5f * inhaltH;
    menueSymbolMitte(dl, sym, silMitteX, silMitteY, drawH,
                     gesperrtDurchPerk ? IM_COL32(165, 172, 182, 95) : IM_COL32(226, 232, 240, 245));

    if (gesperrtDurchPerk) {
        const float lh = std::round(24.0f * m);
        menueSymbolMitte(dl, "schloss", silMitteX, silMitteY, lh, stilFarbe(s.akzent, 0.85f));
    }

    // Rechte Hälfte: Waffenname + Level (+ NEU-Marke)
    const float rechtsX = pos.x + pad + silB + std::round(14.0f * m);
    const float rechtsB = std::max(80.0f * m, ende.x - pad - rechtsX);

    const std::string name = Tw(ctx.werte.grundwaffe(waffe).name);
    std::string titel = name;
    if (!gesperrtDurchPerk && ctx.fortschritt && ctx.werte.fortschritt.geladen) {
        const LevelStand wl = waffenLevel(ctx.werte.fortschritt, ctx.fortschritt->waffe(waffe).xp);
        titel += " · LV " + std::to_string(wl.level);
    }
    float nameG = 1.16f * s.schrift;
    ImVec2 nameGr = schriftFett()->CalcTextSizeA(nameG, 10000.0f, 0.0f, titel.c_str());
    const bool hatNeu = !gesperrtDurchPerk && hatNeueTeileFuerWaffe(ctx, waffe);
    const float neuH = 0.68f * s.schrift;
    const float neuPlatz = hatNeu ? (neuMarkeBreite(neuH) + 8.0f * m) : 0.0f;
    if (nameGr.x + neuPlatz > rechtsB && nameGr.x > 1.0f) {
        nameG *= std::clamp((rechtsB - neuPlatz) / nameGr.x, 0.72f, 1.0f);
        nameGr = schriftFett()->CalcTextSizeA(nameG, 10000.0f, 0.0f, titel.c_str());
    }
    const float nameY = inhaltOben + std::round(2.0f * m);
    dl->PushClipRect(ImVec2(rechtsX, inhaltOben), ImVec2(ende.x - pad, ende.y), true);
    dl->AddText(schriftFett(), nameG, ImVec2(rechtsX, nameY),
                gesperrtDurchPerk ? IM_COL32(150, 156, 166, 155) : HELL, titel.c_str());
    if (hatNeu) {
        zeichneNeuMarke(dl, rechtsX + nameGr.x + 8.0f * m, nameY + 0.5f * (nameGr.y - neuH), neuH);
    }

    // Unterzeile: ausgerüstete Teile ODER Freischalt-Hinweis bei fehlendem Waffenmeister
    const float subY = nameY + nameGr.y + std::round(4.0f * m);
    const float subG = 0.76f * s.schrift;
    if (gesperrtDurchPerk) {
        const char* hinweis = T("werkbank.spezial_perk_hinweis", "Mit Perk Waffenmeister (Platz 2) freischaltbar");
        dl->AddText(schriftNormal(), subG, ImVec2(rechtsX, subY), stilFarbe(s.akzentHell, 0.85f), hinweis, nullptr, rechtsB);
    } else {
        const std::string teileTxt = kurzeTeileListe(ctx.werte, ctx.loadout.bauVon(waffe), waffe);
        dl->AddText(schriftNormal(), subG, ImVec2(rechtsX, subY), BLASS, teileTxt.c_str());
    }
    dl->PopClipRect();

    // Knöpfe unten rechts: UMBAUEN (Gold) + WECHSELN (dunkel gerahmt)
    const float knopfH = std::round(34.0f * m);
    const float knopfY = ende.y - std::round(12.0f * m) - knopfH;
    const float knopfGap = std::round(8.0f * m);
    const float knopfB = std::floor(0.5f * (rechtsB - knopfGap));

    ImGui::PushID(2000 + platz);
    ImGui::SetCursorScreenPos(ImVec2(rechtsX, knopfY));
    if (zeichnePillKnopf("##umbauen", T("werkbank.knopf_umbauen", "UMBAUEN"), ImVec2(knopfB, knopfH),
                         false, !gesperrtDurchPerk, gesperrtDurchPerk, nullptr, "slot_umbau", 0.80f)) {
        ctx.waffe = waffe;
        ctx.ansicht.drehung = 0.0f;
        ctx.ansicht.kippen = 0.0f;
        ctx.ansicht.zoom = 1.0f;
        ctx.seite = WerkbankSeite::Umbau;
        ctx.popoverOffen = false;
    }
    ctx.merkeOrt(platz == 0 ? "primaer_umbauen" : (platz == 1 ? "pistole_umbauen" : "spezial_umbauen"));

    ImGui::SetCursorScreenPos(ImVec2(rechtsX + knopfB + knopfGap, knopfY));
    if (zeichnePillKnopf("##wechseln", T("werkbank.knopf_wechseln", "WECHSELN"), ImVec2(rechtsB - knopfB - knopfGap, knopfH),
                         false, false, gesperrtDurchPerk, nullptr, nullptr, 0.80f)) {
        ctx.wechslerPlatz = platz;
        ctx.wechslerAuswahlWaffe = static_cast<int>(waffe);
        ctx.wechslerKategorie = static_cast<int>(waffenKategorie(waffe));
        ctx.waffe = waffe;
        ctx.ansicht.drehung = 0.0f;
        ctx.ansicht.kippen = 0.0f;
        ctx.ansicht.zoom = 1.0f;
        ctx.seite = WerkbankSeite::WaffenWechsler;
    }
    ctx.merkeOrt(platz == 0 ? "primaer_wechseln" : (platz == 1 ? "sekundaer_wechseln" : "spezial_wechseln"));
    ImGui::PopID();
}

} // namespace

void zeichneWerkbankLoadout(WerkbankKontext& ctx) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const float B = ctx.fensterGroesse.x;
    const float H = ctx.fensterGroesse.y;

    // Vollbild-Dashboard-Fenster über der weich abgedunkelten 3D-Werkstatt.
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(B, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBackground;
    if (!ImGui::Begin("##werkbank_loadout_dashboard", nullptr, flags)) {
        ImGui::End();
        ImGui::PopStyleVar(2);
        return;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Sanfte dunkle Vignette über dem Taktik-Tisch: das komplette Loadout bleibt durchscheinen, das Bento-Grid glasklar lesbar.
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(B, H),
                                IM_COL32(6, 10, 15, 148), IM_COL32(6, 10, 15, 148),
                                IM_COL32(6, 9, 14, 170), IM_COL32(6, 9, 14, 170));

    const float randX = std::round(32.0f * m);
    const float randOben = std::round(22.0f * m);
    const float randUnten = std::round(22.0f * m);
    const float gap = std::round(16.0f * m);
    const float inhaltB = B - 2.0f * randX;

    // ===================== 1. KOPFZEILE: Titel + Aktionsknöpfe + Level/XP + 5 Loadout-Tabs =====================
    const float titelG = 1.92f * s.schrift;
    const float titelH = std::round(44.0f * m);
    dl->AddText(schriftFett(), titelG, ImVec2(randX, randOben), HELL,
                T("werkbank.loadout_titel", "WERKBANK · LOADOUT"));

    // Rechte Aktionsknöpfe oben (Schießstand testen / Spielmodus + ZURÜCK [B])
    {
        const float knopfH = std::round(42.0f * m);
        const float knopfGap = std::round(10.0f * m);
        const char* zurueckTxt = T("werkbank.loadout_zurueck_taste", "ZURÜCK [B]");
        const float zurueckB = std::round(156.0f * m);
        float rx = B - randX - zurueckB;

        ImGui::SetCursorScreenPos(ImVec2(rx, randOben));
        if (zeichnePillKnopf("##loadout_zurueck", zurueckTxt, ImVec2(zurueckB, knopfH), false, true, false, nullptr, nullptr, 0.90f)) {
            ctx.ergebnis.schliessen = true;
        }
        ctx.merkeOrt("weiter");

        if (ctx.daten.testKnopf) {
            const float testB = std::round(196.0f * m);
            rx -= knopfGap + testB;
            ImGui::SetCursorScreenPos(ImVec2(rx, randOben));
            if (zeichnePillKnopf("##loadout_schiessstand_test", T("werkbank.loadout_schiessstand_kurz", "Schießstand testen"),
                                 ImVec2(testB, knopfH), false, false, false, nullptr, nullptr, 0.88f)) {
                ctx.ergebnis.schiessstandTest = true;
            }
            ctx.merkeOrt("schiessstand_testen");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", T("werkbank.schiessstand_testen_tip",
                                          "Mit diesem Umbau auf den Schießstand.\nEsc oder B bringt dich genau hierher zurück."));
            }
        } else if (!ctx.daten.vomHauptmenue) {
            const float modusB = std::round(152.0f * m);
            if (!ctx.daten.imWellenModus) {
                rx -= knopfGap + modusB;
                ImGui::SetCursorScreenPos(ImVec2(rx, randOben));
                if (zeichnePillKnopf("##loadout_wellen", T("werkbank.knopf_wellen", "Wellen-Modus"),
                                     ImVec2(modusB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                    ctx.ergebnis.wellen = true;
                }
                ctx.merkeOrt("zum_wellen_modus");
            }
            if (!ctx.daten.imSchiessstand) {
                rx -= knopfGap + modusB;
                ImGui::SetCursorScreenPos(ImVec2(rx, randOben));
                if (zeichnePillKnopf("##loadout_schiessstand", T("werkbank.knopf_schiessstand", "Schießstand"),
                                     ImVec2(modusB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                    ctx.ergebnis.schiessstand = true;
                }
                ctx.merkeOrt("zum_schiessstand");
            } else {
                rx -= knopfGap + modusB;
                ImGui::SetCursorScreenPos(ImVec2(rx, randOben));
                if (zeichnePillKnopf("##loadout_testmap", T("werkbank.knopf_testmap", "Testmap"),
                                     ImVec2(modusB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                    ctx.ergebnis.testmap = true;
                }
                ctx.merkeOrt("zur_testmap");
            }
        }
    }

    // Zeile 2 der Kopfzeile: Links Level/XP (oder Sandkasten-Marke), daneben 5 Loadout-Presets + Speichern/Löschen.
    const float subY = randOben + titelH + std::round(12.0f * m);
    const float subH = std::round(38.0f * m);
    {
        float x = randX;
        const float lvBereichB = std::round(280.0f * m);
        if (ctx.daten.sandkasten) {
            const float badgeH = std::round(30.0f * m);
            const float badgeY = subY + 0.5f * (subH - badgeH);
            const char* skTxt = T("werkbank.sandkasten", "Sandkasten");
            const float iconH = std::round(18.0f * m);
            const ImVec2 ts = schriftFett()->CalcTextSizeA(0.92f * s.schrift, 10000.0f, 0.0f, skTxt);
            const float badgeB = symbole().breite("menue_sandkasten", iconH) + ts.x + 28.0f * m;
            dl->AddRectFilled(ImVec2(x, badgeY), ImVec2(x + badgeB, badgeY + badgeH), IM_COL32(48, 38, 18, 225), 6.0f * m);
            dl->AddRect(ImVec2(x, badgeY), ImVec2(x + badgeB, badgeY + badgeH), stilFarbe(s.akzent, 0.85f), 6.0f * m);
            menueSymbolBei(dl, "menue_sandkasten", x + 10.0f * m, badgeY + 0.5f * (badgeH - iconH), iconH, stilFarbe(s.akzent));
            dl->AddText(schriftFett(), 0.92f * s.schrift,
                        ImVec2(x + 18.0f * m + symbole().breite("menue_sandkasten", iconH), badgeY + 0.5f * (badgeH - ts.y)),
                        stilFarbe(s.akzentHell), skTxt);
            ImGui::SetCursorScreenPos(ImVec2(x, badgeY));
            ImGui::Dummy(ImVec2(badgeB, badgeH));
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", T("werkbank.sandkasten_tip", "Alles frei, nichts wird gespeichert."));
            }
        } else if (ctx.fortschritt && ctx.werte.fortschritt.geladen) {
            const LevelStand sl = spielerLevel(ctx.werte.fortschritt, ctx.fortschritt->spielerXp);
            const std::string lvStr = "LV " + std::to_string(sl.level);
            const float lvG = 0.98f * s.schrift;
            const ImVec2 lvGr = schriftFett()->CalcTextSizeA(lvG, 10000.0f, 0.0f, lvStr.c_str());
            dl->AddText(schriftFett(), lvG, ImVec2(x, subY + 0.5f * (subH - lvGr.y)), HELL, lvStr.c_str());

            const float xpG = 0.84f * s.schrift;
            const ImVec2 xpGr = schriftFett()->CalcTextSizeA(xpG, 10000.0f, 0.0f, "XP");
            const float barX = x + lvGr.x + 12.0f * m;
            const float barB = std::max(80.0f * m, lvBereichB - lvGr.x - xpGr.x - 36.0f * m);
            const float barH = std::round(8.0f * m);
            zeichneXpBalken(dl, ImVec2(barX, subY + 0.5f * (subH - barH)), barB, barH, levelAnteil(sl));
            dl->AddText(schriftFett(), xpG, ImVec2(barX + barB + 10.0f * m, subY + 0.5f * (subH - xpGr.y)),
                        stilFarbe(s.akzentHell), "XP");

            ImGui::SetCursorScreenPos(ImVec2(x, subY));
            ImGui::Dummy(ImVec2(lvBereichB, subH));
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s\n%s",
                                  Tf("allgemein.spielerlevel_n", "Spielerlevel {0}", {std::to_string(sl.level)}).c_str(),
                                  levelText(sl).c_str());
            }
        } else {
            const char* pausiert = T("werkbank.spiel_pausiert", "Das Spiel ist pausiert.");
            dl->AddText(schriftNormal(), 0.90f * s.schrift, ImVec2(x, subY + 0.5f * (subH - ctx.zeile)), BLASS, pausiert);
        }

        // Dynamische Loadout-Preset-Tabs (Start mit 1 Slot, „+“ bis BAU_PLAETZE = 5; Auto-Save bei jeder Änderung)
        const int anzahl = std::clamp(anzahlLoadoutPlaetze(ctx.speicher), 1, BAU_PLAETZE);
        ctx.aktiverLoadoutTab = std::clamp(ctx.aktiverLoadoutTab, 0, anzahl - 1);
        float tx = randX + lvBereichB + std::round(16.0f * m);
        const float tabB = std::round(126.0f * m);
        const float tabGap = std::round(8.0f * m);
        for (int i = 0; i < anzahl; ++i) {
            const std::size_t idx = static_cast<std::size_t>(i);
            const bool aktiv = ctx.aktiverLoadoutTab == i;
            const std::string tabLabel = Tf("werkbank.loadout_tab", "LOADOUT {0}", {std::to_string(i + 1)});
            ImGui::SetCursorScreenPos(ImVec2(tx, subY));
            ImGui::PushID(3100 + i);
            if (zeichnePillKnopf("##loadout_tab", tabLabel.c_str(), ImVec2(tabB, subH), aktiv, false, false, nullptr, nullptr, 0.82f)) {
                if (i != ctx.aktiverLoadoutTab) {
                    const std::size_t altIdx = static_cast<std::size_t>(std::clamp(ctx.aktiverLoadoutTab, 0, anzahl - 1));
                    ctx.speicher.platz[altIdx] = ctx.loadout;
                    ctx.speicher.belegt[altIdx] = true;
                    ctx.aktiverLoadoutTab = i;
                    ctx.speicher.aktiverPlatz = i;
                    ctx.loeschenScharf = -1;
                    ctx.loadout = wirksamesLoadout(ctx.speicher.platz[idx], ctx.werte, ctx.fortschritt);
                    ctx.speicher.platz[idx] = ctx.loadout;
                    ctx.speicher.aktuell = ctx.loadout;
                    ctx.waffe = ctx.loadout.primaer;
                    ctx.ergebnis.bauGeaendert = true;
                    ctx.ergebnis.speicherGeaendert = true;
                }
            }
            ImGui::PopID();
            ctx.merkeOrt("laden_" + std::to_string(i + 1));
            if (ImGui::IsItemHovered()) {
                const Loadout& l = (i == ctx.aktiverLoadoutTab) ? ctx.loadout : ctx.speicher.platz[idx];
                std::string tip = Tf("werkbank.speicherplatz_tip", "Platz {0}: {1} ({2} Teile), {3} ({4} Teile)",
                                     {std::to_string(i + 1), Tw(ctx.werte.grundwaffe(l.primaer).name),
                                      std::to_string(static_cast<int>(teileVon(ctx.werte, l.bauVon(l.primaer), l.primaer).size())),
                                      Tw(ctx.werte.grundwaffe(l.sekundaer).name),
                                      std::to_string(static_cast<int>(teileVon(ctx.werte, l.bauVon(l.sekundaer), l.sekundaer).size()))});
                if (anzahlWaffenPlaetze(l, ctx.werte) >= 3) {
                    tip += ", " + Tw(ctx.werte.grundwaffe(l.spezial).name) + " (" +
                           std::to_string(static_cast<int>(teileVon(ctx.werte, l.bauVon(l.spezial), l.spezial).size())) + " Teile)";
                }
                ImGui::SetTooltip("%s", tip.c_str());
            }
            tx += tabB + tabGap;
        }

        // „+“-Knopf für ein neues Loadout (bis maximal BAU_PLAETZE = 5)
        if (anzahl < BAU_PLAETZE) {
            const ImVec2 pa(tx, subY);
            const ImVec2 pb(tx + subH, subY + subH);
            ImGui::SetCursorScreenPos(pa);
            const bool plusKlick = ImGui::InvisibleButton("##loadout_hinzufuegen", ImVec2(subH, subH));
            const bool plusUeber = ImGui::IsItemHovered();
            const float rundPlus = std::round(6.0f * m);
            dl->AddRectFilled(pa, pb, IM_COL32(24, 30, 39, 210), rundPlus);
            dl->AddRect(pa, pb, plusUeber ? stilFarbe(s.akzent, 0.95f) : KARTE_RAND, rundPlus);
            const float pmx = std::round(pa.x + 0.5f * subH);
            const float pmy = std::round(pa.y + 0.5f * subH);
            const float parm = std::round(0.22f * subH);
            const float pdicke = std::max(2.0f, std::round(2.4f * m));
            const ImU32 pFarbe = stilFarbe(plusUeber ? s.akzentHell : s.text);
            dl->AddRectFilled(ImVec2(pmx - parm, pmy - 0.5f * pdicke), ImVec2(pmx + parm, pmy + 0.5f * pdicke), pFarbe, 1.0f);
            dl->AddRectFilled(ImVec2(pmx - 0.5f * pdicke, pmy - parm), ImVec2(pmx + 0.5f * pdicke, pmy + parm), pFarbe, 1.0f);
            if (plusUeber) {
                ImGui::SetTooltip("%s", Tf("werkbank.loadout_hinzufuegen_tip", "Neues Loadout hinzufügen ({0}/{1})",
                                           {std::to_string(anzahl), std::to_string(BAU_PLAETZE)})
                                            .c_str());
            }
            ctx.merkeOrt("loadout_hinzufuegen");
            if (plusKlick) {
                const std::size_t altIdx = static_cast<std::size_t>(std::clamp(ctx.aktiverLoadoutTab, 0, anzahl - 1));
                ctx.speicher.platz[altIdx] = ctx.loadout;
                ctx.speicher.belegt[altIdx] = true;
                const int neuIdx = fuegeLoadoutPlatzHinzu(ctx.speicher, Loadout{});
                if (neuIdx >= 0) {
                    const std::size_t nIdx = static_cast<std::size_t>(neuIdx);
                    ctx.aktiverLoadoutTab = neuIdx;
                    ctx.loeschenScharf = -1;
                    ctx.loadout = wirksamesLoadout(ctx.speicher.platz[nIdx], ctx.werte, ctx.fortschritt);
                    ctx.speicher.platz[nIdx] = ctx.loadout;
                    ctx.speicher.aktuell = ctx.loadout;
                    ctx.waffe = ctx.loadout.primaer;
                    ctx.ergebnis.bauGeaendert = true;
                    ctx.ergebnis.speicherGeaendert = true;
                    ctx.ergebnis.speicherHinzugefuegt = true;
                }
            }
            tx += subH + tabGap;
        }

        // Zweistufiges Löschen nur anzeigen, solange mindestens 2 Loadouts vorhanden sind (das letzte bleibt erhalten).
        if (anzahl > 1) {
            const bool scharf = ctx.loeschenScharf == ctx.aktiverLoadoutTab &&
                                ImGui::GetTime() - ctx.loeschenScharfSeit < 3.0;
            ImGui::SetCursorScreenPos(ImVec2(tx, subY));
            if (zeichneSymbolKnopf("##loadout_loeschen", "leeren", subH,
                                   scharf ? T("werkbank.loeschen_scharf_tip", "Noch einmal klicken: Dieses Loadout wird gelöscht")
                                          : T("werkbank.loeschen_tip", "Dieses Loadout löschen"),
                                   true, scharf)) {
                if (scharf) {
                    if (loescheLoadoutPlatz(ctx.speicher, ctx.aktiverLoadoutTab)) {
                        ctx.aktiverLoadoutTab = ctx.speicher.aktiverPlatz;
                        const std::size_t neuAkt = static_cast<std::size_t>(ctx.aktiverLoadoutTab);
                        ctx.loadout = wirksamesLoadout(ctx.speicher.platz[neuAkt], ctx.werte, ctx.fortschritt);
                        ctx.speicher.platz[neuAkt] = ctx.loadout;
                        ctx.speicher.aktuell = ctx.loadout;
                        ctx.waffe = ctx.loadout.primaer;
                        ctx.ergebnis.bauGeaendert = true;
                        ctx.ergebnis.speicherGeaendert = true;
                        ctx.ergebnis.speicherGeloescht = true;
                    }
                    ctx.loeschenScharf = -1;
                } else {
                    ctx.loeschenScharf = ctx.aktiverLoadoutTab;
                    ctx.loeschenScharfSeit = ImGui::GetTime();
                }
            } else if (scharf && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsItemHovered()) {
                ctx.loeschenScharf = -1;
            }
            ctx.merkeOrt("loeschen_" + std::to_string(ctx.aktiverLoadoutTab + 1));
        } else {
            ctx.loeschenScharf = -1;
        }
    }

    // ===================== 2. BENTO-BEREICH: 3 Spalten oben + Kill-Serien unten =====================
    const float gridOben = subY + subH + std::round(18.0f * m);
    const float gesamtH = std::max(260.0f * m, H - gridOben - randUnten);
    const float killH = std::clamp(std::round(gesamtH * 0.22f), std::round(146.0f * m), std::round(184.0f * m));
    const float spaltenH = gesamtH - killH - gap;

    const float col1B = std::floor((inhaltB - 2.0f * gap) * 0.355f);
    const float col2B = std::floor((inhaltB - 2.0f * gap) * 0.320f);
    const float col3B = inhaltB - 2.0f * gap - col1B - col2B;
    const float col1X = randX;
    const float col2X = col1X + col1B + gap;
    const float col3X = col2X + col2B + gap;

    // --- SPALTE 1: WAFFEN (Primär, Sekundär, Spezial) ---
    {
        const bool hatWaffenmeister = anzahlWaffenPlaetze(ctx.loadout, ctx.werte) >= 3;
        const float kartenGap = std::round(12.0f * m);
        const float karteH = std::floor((spaltenH - 2.0f * kartenGap) / 3.0f);
        const float karte3H = spaltenH - 2.0f * (karteH + kartenGap);

        zeichneWaffenKarte(ctx, ImVec2(col1X, gridOben), ImVec2(col1B, karteH),
                           0, T("werkbank.primaerwaffe", "PRIMÄRWAFFE"), ctx.loadout.primaer, false, false);
        zeichneWaffenKarte(ctx, ImVec2(col1X, gridOben + karteH + kartenGap), ImVec2(col1B, karteH),
                           1, T("werkbank.sekundaerwaffe", "SEKUNDÄRWAFFE"), ctx.loadout.sekundaer, false, false);
        zeichneWaffenKarte(ctx, ImVec2(col1X, gridOben + 2.0f * (karteH + kartenGap)), ImVec2(col1B, karte3H),
                           2, T("werkbank.spezialwaffe", "SPEZIALWAFFE"), ctx.loadout.spezial, true, !hatWaffenmeister);
    }

    // --- SPALTE 2: AUSRÜSTUNG (Tödlich [G], Taktik [Q], Feld-Ausrüstung [C]) ---
    {
        const float boxGap = std::round(12.0f * m);
        const float boxH = std::floor((spaltenH - 2.0f * boxGap) / 3.0f);
        const float box3H = spaltenH - 2.0f * (boxH + boxGap);
        const float rund = std::round(10.0f * m);
        const float pad = std::round(14.0f * m);
        const float kachelGap = std::round(8.0f * m);
        const float kopfG = 0.88f * s.schrift;

        auto zeichneKopf = [&](ImVec2 pos, const char* titel, const char* taste) {
            dl->AddText(schriftFett(), kopfG, ImVec2(pos.x + pad, pos.y + std::round(11.0f * m)), HELL, titel);
            const ImVec2 ts = schriftFett()->CalcTextSizeA(kopfG, 10000.0f, 0.0f, titel);
            dl->AddText(schriftNormal(), kopfG, ImVec2(pos.x + pad + ts.x + 8.0f * m, pos.y + std::round(11.0f * m)), BLASS, taste);
        };

        // 2a: Tödlich [G] (4 Kacheln)
        {
            const ImVec2 p(col2X, gridOben);
            zeichneTafelRahmen(dl, p, ImVec2(p.x + col2B, p.y + boxH), rund, 0.88f);
            zeichneKopf(p, T("werkbank.ausruestung_toedlich_label", "TÖDLICH"), "[G]");

            struct ToedlichEintrag {
                ToedlichArt art;
                const char* id;
                const char* symbol;
                const char* kurzKey;
                const char* kurzDef;
                const char* langKey;
                const char* langDef;
                const char* infoKey;
                const char* infoDef;
            };
            static const ToedlichEintrag EINTRAG[TOEDLICH_ANZAHL] = {
                {ToedlichArt::Splitter, "splitter", "granate_splitter", "ausruestung.splitter_kurz", "Splitter",
                 "ausruestung.splitter_lang", "Splittergranate", "ausruestung.splitter_info",
                 "Klassische Splittergranate mit starkem Explosionsradius."},
                {ToedlichArt::Molotov, "molotov", "granate_molotov", "ausruestung.molotov_kurz", "Molotov",
                 "ausruestung.molotov_lang", "Molotov-Cocktail", "ausruestung.molotov_info",
                 "Entzündet beim Aufprall ein loderndes Feuerfeld für Flächenschaden."},
                {ToedlichArt::C4, "c4", "granate_c4", "ausruestung.c4_kurz", "C4",
                 "ausruestung.c4_lang", "C4-Sprengladung", "ausruestung.c4_info",
                 "Haftet an Wänden und Böden – zündet manuell per Knopfdruck."},
                {ToedlichArt::Claymore, "claymore", "granate_claymore", "ausruestung.claymore_kurz", "Claymore",
                 "ausruestung.claymore_lang", "Claymore-Mine", "ausruestung.claymore_info",
                 "Richtmine mit Laser-Auslöser zur Flankensicherung."},
            };
            const float ky = p.y + std::round(40.0f * m);
            const float kh = boxH - std::round(52.0f * m);
            const float kb = std::floor((col2B - 2.0f * pad - 3.0f * kachelGap) / 4.0f);
            for (int i = 0; i < TOEDLICH_ANZAHL; ++i) {
                const ToedlichEintrag& e = EINTRAG[i];
                const bool offen = !ctx.fortschritt || toedlichFrei(ctx.werte, *ctx.fortschritt, e.art);
                const bool aktiv = ctx.loadout.toedlich == e.art;
                const float kx = p.x + pad + static_cast<float>(i) * (kb + kachelGap);
                ImGui::SetCursorScreenPos(ImVec2(kx, ky));
                if (zeichneSymbolKachel((std::string("##toedlich_") + e.id).c_str(), e.symbol, ImVec2(kb, kh),
                                        !offen ? 2 : (aktiv ? 1 : 0), std::round(44.0f * m), T(e.kurzKey, e.kurzDef))) {
                    if (ctx.loadout.toedlich != e.art) ctx.ergebnis.bauGeaendert = true;
                    ctx.loadout.toedlich = e.art;
                }
                ctx.merkeOrt(std::string("toedlich_") + e.id);
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    const char* lang = T(e.langKey, e.langDef);
                    const char* info = T(e.infoKey, e.infoDef);
                    if (offen) ImGui::SetTooltip("%s\n%s", lang, info);
                    else {
                        const int abLvl = ctx.werte.fortschritt.toedlichAbLevel[static_cast<std::size_t>(e.art)];
                        ImGui::SetTooltip("%s\n%s\n%s", lang, info,
                                          Tf("ausruestung.gesperrt_level", "{0}: ab Spielerlevel {1}", {lang, std::to_string(abLvl)}).c_str());
                    }
                }
            }
        }

        // 2b: Taktik [Q] (3 Kacheln)
        {
            const ImVec2 p(col2X, gridOben + boxH + boxGap);
            zeichneTafelRahmen(dl, p, ImVec2(p.x + col2B, p.y + boxH), rund, 0.88f);
            zeichneKopf(p, T("werkbank.ausruestung_taktik_label", "TAKTIK"), "[Q]");

            struct TaktikEintrag {
                TaktikArt art;
                const char* id;
                const char* symbol;
                const char* kurzKey;
                const char* kurzDef;
                const char* langKey;
                const char* langDef;
                const char* infoKey;
                const char* infoDef;
            };
            static const TaktikEintrag EINTRAG[TAKTIK_ANZAHL] = {
                {TaktikArt::Blend, "blend", "granate_blend", "ausruestung.blend_kurz", "Blend",
                 "ausruestung.blend_lang", "Blendgranate", "ausruestung.blend_info",
                 "Blendet und betäubt Gegner im Explosionsbereich."},
                {TaktikArt::Rauch, "rauch", "granate_rauch", "ausruestung.rauch_kurz", "Rauch",
                 "ausruestung.rauch_lang", "Rauchgranate", "ausruestung.rauch_info",
                 "Erzeugt eine dichte Rauchwand als Sichtschutz."},
                {TaktikArt::Stim, "stim", "taktik_stim", "ausruestung.stim_kurz", "Stim",
                 "ausruestung.stim_lang", "Stim-Spritze", "ausruestung.stim_info",
                 "Heilt sofort und gibt einen kurzen Geschwindigkeitsschub."},
            };
            const TaktikArt aktuell = ctx.loadout.effektiveTaktik();
            const float ky = p.y + std::round(40.0f * m);
            const float kh = boxH - std::round(52.0f * m);
            const float kb = std::floor((col2B - 2.0f * pad - 2.0f * kachelGap) / 3.0f);
            for (int i = 0; i < TAKTIK_ANZAHL; ++i) {
                const TaktikEintrag& e = EINTRAG[i];
                const bool offen = !ctx.fortschritt || taktikFrei(ctx.werte, *ctx.fortschritt, e.art);
                const bool aktiv = aktuell == e.art;
                const float kx = p.x + pad + static_cast<float>(i) * (kb + kachelGap);
                ImGui::SetCursorScreenPos(ImVec2(kx, ky));
                if (zeichneSymbolKachel((std::string("##taktik_") + e.id).c_str(), e.symbol, ImVec2(kb, kh),
                                        !offen ? 2 : (aktiv ? 1 : 0), std::round(44.0f * m), T(e.kurzKey, e.kurzDef))) {
                    if (aktuell != e.art) ctx.ergebnis.bauGeaendert = true;
                    ctx.loadout.taktik = e.art;
                    ctx.loadout.rauch = (e.art == TaktikArt::Rauch);
                }
                ctx.merkeOrt(e.id);
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    const char* lang = T(e.langKey, e.langDef);
                    const char* info = T(e.infoKey, e.infoDef);
                    if (offen) ImGui::SetTooltip("%s\n%s", lang, info);
                    else {
                        const int abLvl = ctx.werte.fortschritt.taktikAbLevel[static_cast<std::size_t>(e.art)];
                        ImGui::SetTooltip("%s\n%s\n%s", lang, info,
                                          Tf("ausruestung.gesperrt_level", "{0}: ab Spielerlevel {1}", {lang, std::to_string(abLvl)}).c_str());
                    }
                }
            }
        }

        // 2c: Feld-Ausrüstung [C] (5 Kacheln; Grundgerüst 29.11.2026: Sanitäter, Spezial-Magazin, Adrenalin dazu)
        {
            const ImVec2 p(col2X, gridOben + 2.0f * (boxH + boxGap));
            zeichneTafelRahmen(dl, p, ImVec2(p.x + col2B, p.y + box3H), rund, 0.88f);
            zeichneKopf(p, T("werkbank.ausruestung_feld_label", "FELD-AUSRÜSTUNG"), "[C]");

            struct FeldEintrag {
                FeldAusruestungArt art;
                const char* id;
                const char* symbol;
                const char* kurzKey;
                const char* kurzDef;
                const char* langKey;
                const char* langDef;
                const char* infoKey;
                const char* infoDef;
            };
            const float ky = p.y + std::round(40.0f * m);
            const float kh = box3H - std::round(52.0f * m);
            const float kb = std::floor((col2B - 2.0f * pad - static_cast<float>(FELD_ANZAHL - 1) * kachelGap) /
                                        static_cast<float>(FELD_ANZAHL));
            for (int i = 0; i < FELD_ANZAHL; ++i) {
                const FeldInfo fi = feldInfo(static_cast<FeldAusruestungArt>(i));
                const FeldEintrag e{fi.art,           fi.kennung,     fi.symbol,         fi.kurzSchluessel, fi.kurzStandard,
                                    fi.langSchluessel, fi.langStandard, fi.infoSchluessel, fi.infoStandard};
                const bool offen = !ctx.fortschritt || feldFrei(ctx.werte, *ctx.fortschritt, e.art);
                const bool aktiv = ctx.loadout.feld == e.art;
                const float kx = p.x + pad + static_cast<float>(i) * (kb + kachelGap);
                ImGui::SetCursorScreenPos(ImVec2(kx, ky));
                if (zeichneSymbolKachel((std::string("##feld_") + e.id).c_str(), e.symbol, ImVec2(kb, kh),
                                        !offen ? 2 : (aktiv ? 1 : 0), std::round(40.0f * m), T(e.kurzKey, e.kurzDef))) {
                    if (ctx.loadout.feld != e.art) ctx.ergebnis.bauGeaendert = true;
                    ctx.loadout.feld = e.art;
                }
                ctx.merkeOrt(std::string("feld_") + e.id);
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    const char* lang = T(e.langKey, e.langDef);
                    const char* info = T(e.infoKey, e.infoDef);
                    const int cdSek = static_cast<int>(std::lround(feldCooldownSekunden(ctx.werte.feld, e.art)));
                    char killBuf[16], hebBuf[16];
                    std::snprintf(killBuf, sizeof killBuf, "%.1f", static_cast<double>(ctx.werte.feld.killBonus));
                    std::snprintf(hebBuf, sizeof hebBuf, "%.0f", static_cast<double>(ctx.werte.feld.aufhebenBonus));
                    const std::string cdText =
                        Tf("ausruestung.feld_cooldown_info", "Abklingzeit: {0} s  (Kill -{1} s · Aufheben -{2} s)",
                           {std::to_string(cdSek), killBuf, hebBuf});
                    if (offen) ImGui::SetTooltip("%s\n%s\n%s", lang, info, cdText.c_str());
                    else {
                        const int abLvl = ctx.werte.fortschritt.feldAbLevel[static_cast<std::size_t>(e.art)];
                        ImGui::SetTooltip("%s\n%s\n%s\n%s", lang, info, cdText.c_str(),
                                          Tf("ausruestung.gesperrt_level", "{0}: ab Spielerlevel {1}", {lang, std::to_string(abLvl)}).c_str());
                    }
                }
            }
        }
    }

    // --- SPALTE 3: PERKS (3 PLÄTZE) mit direktem 1-Zeilen-Effekt & Inline-Klick-Auswahl ---
    {
        const ImVec2 panelPos(col3X, gridOben);
        const ImVec2 panelEnd(col3X + col3B, gridOben + spaltenH);
        const float rund = std::round(10.0f * m);
        const float pad = std::round(16.0f * m);
        zeichneTafelRahmen(dl, panelPos, panelEnd, rund, 0.88f);
        dl->AddText(schriftFett(), 0.90f * s.schrift, ImVec2(panelPos.x + pad, panelPos.y + std::round(13.0f * m)),
                    HELL, T("werkbank.loadout_spalte_perks", "PERKS (3 PLÄTZE)"));

        const float listeY = panelPos.y + std::round(44.0f * m);
        const float listeH = spaltenH - std::round(58.0f * m);
        const float listeB = col3B - 2.0f * pad;
        const float kartenGap = std::round(12.0f * m);

        ImGui::SetCursorScreenPos(ImVec2(panelPos.x + pad, listeY));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, kartenGap));
        if (ImGui::BeginChild("##perks_spalte", ImVec2(listeB, listeH), false)) {
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            const float availB = ImGui::GetContentRegionAvail().x;
            const bool einerOffen = ctx.offenerPerkPlatz >= 0 && ctx.offenerPerkPlatz < PERK_PLAETZE;
            const float karteHNormal = std::floor((listeH - 2.0f * kartenGap) / 3.0f);
            const float karteH = einerOffen ? std::round(76.0f * m) : karteHNormal;

            for (int i = 0; i < PERK_PLAETZE; ++i) {
                const bool platzOffen = !ctx.fortschritt || perkPlatzFrei(ctx.werte, *ctx.fortschritt, i);
                const bool ausgeklappt = ctx.offenerPerkPlatz == i;
                std::string& gewaehltId = ctx.loadout.perks[static_cast<std::size_t>(i)];

                const PerkWerte* aktivPerk = nullptr;
                for (const PerkWerte& p : ctx.werte.perks) {
                    if (p.id == gewaehltId) {
                        aktivPerk = &p;
                        break;
                    }
                }

                // Prüfen, ob in diesem Platz ein neuer Perk wartet.
                bool platzNeu = false;
                for (const PerkWerte& p : ctx.werte.perks) {
                    if (perkPasstInPlatz(ctx.werte, p.id, i) && ctx.istNeuEintrag(neuSchluesselPerk(p.id))) {
                        platzNeu = true;
                        break;
                    }
                }

                const ImVec2 ka = ImGui::GetCursorScreenPos();
                const ImVec2 kb(ka.x + availB, ka.y + karteH);
                ImGui::PushID(4100 + i);
                const bool klick = ImGui::InvisibleButton("##perk_slot_card", ImVec2(availB, karteH));
                ImGui::PopID();
                ctx.merkeOrt("perk_" + std::to_string(i + 1));
                const bool ueber = ImGui::IsItemHovered();
                const float t = stilWeich(ImGui::GetItemID(), (ausgeklappt || ueber) ? 1.0f : 0.0f);
                if (klick) {
                    ctx.offenerPerkPlatz = ausgeklappt ? -1 : i;
                    ctx.offenerKillstreakPlatz = -1;
                }

                const float kRund = std::round(8.0f * m);
                pdl->AddRectFilled(ka, kb,
                                   ausgeklappt ? IM_COL32(36, 33, 25, 238)
                                               : IM_COL32(23, 30, 39, static_cast<int>((0.82f + 0.14f * t) * 255.0f)),
                                   kRund);
                pdl->AddRect(ka, kb,
                             ausgeklappt ? stilFarbe(s.akzent, 0.95f)
                                         : (ueber ? stilFarbe(s.akzent, 0.65f) : KARTE_RAND),
                             kRund, 0, ausgeklappt ? 1.6f : 1.0f);

                // Großes Perk-Symbol links
                const float symFeld = std::round(64.0f * m);
                const float symH = std::min(std::round(42.0f * m), karteH - 22.0f * m);
                const float symMitteX = ka.x + 12.0f * m + 0.5f * symFeld;
                const float symMitteY = ka.y + 0.5f * karteH;
                if (aktivPerk) {
                    menueSymbolMitte(pdl, ("perk_" + aktivPerk->id).c_str(), symMitteX, symMitteY, symH,
                                     platzOffen ? HELL : BLASS);
                } else {
                    menueSymbolMitte(pdl, platzOffen ? "aufgabe" : "schloss", symMitteX, symMitteY, 0.78f * symH,
                                     stilFarbe(s.blass, 0.65f));
                }

                // Titelzeile + 1-Zeilen-Effekt (Platzname in Großbuchstaben wie im Mockup: "1 · TEMPO — Schnelle Hände")
                const float textX = ka.x + symFeld + 22.0f * m;
                const float rechtsRand = kb.x - 36.0f * m;
                const float textB = std::max(60.0f * m, rechtsRand - textX);
                static const char* const PLATZ_GROSS[PERK_PLAETZE] = {"TEMPO", "AUSRÜSTUNG", "ÜBERLEBEN"};
                std::string kopf = std::to_string(i + 1) + " · " + Tw(PLATZ_GROSS[i]);
                if (aktivPerk) kopf += " — " + Tw(aktivPerk->name);
                else kopf += std::string(" — ") + T("werkbank.perk_frei_platz", "Kein Perk gewählt");

                float tG = 0.96f * s.schrift;
                ImVec2 tGr = schriftFett()->CalcTextSizeA(tG, 10000.0f, 0.0f, kopf.c_str());
                if (tGr.x > textB && tGr.x > 1.0f) {
                    tG *= std::clamp(textB / tGr.x, 0.74f, 1.0f);
                    tGr = schriftFett()->CalcTextSizeA(tG, 10000.0f, 0.0f, kopf.c_str());
                }
                const float effG = 0.78f * s.schrift;
                std::string effekt;
                if (!platzOffen) {
                    effekt = Tf("werkbank.perk_platz_gesperrt", "Platz „{0}“: ab Spielerlevel {1}",
                                {Tw(perkPlatzName(i)), std::to_string(ctx.werte.fortschritt.perkPlatzAbLevel[static_cast<std::size_t>(i)])});
                } else if (aktivPerk) {
                    effekt = Tw(aktivPerk->beschreibung);
                } else {
                    effekt = T("werkbank.perk_tip_wechseln", "Klicken zum Wechseln");
                }
                const ImVec2 eGr = schriftNormal()->CalcTextSizeA(effG, 10000.0f, 0.0f, effekt.c_str());
                const float blockH = tGr.y + 5.0f * m + eGr.y;
                const float startY = ka.y + 0.5f * (karteH - blockH);

                pdl->PushClipRect(ImVec2(textX, ka.y + 4.0f), ImVec2(rechtsRand, kb.y - 4.0f), true);
                pdl->AddText(schriftFett(), tG, ImVec2(textX, std::round(startY)),
                             platzOffen ? (ausgeklappt ? stilFarbe(s.akzentHell) : HELL) : BLASS, kopf.c_str());
                pdl->AddText(schriftNormal(), effG, ImVec2(textX, std::round(startY + tGr.y + 5.0f * m)),
                             platzOffen ? BLASS : stilFarbe(s.blass, 0.75f), effekt.c_str());
                pdl->PopClipRect();

                if (platzNeu) {
                    zeichneNeuMarke(pdl, ka.x + 8.0f * m, ka.y + 6.0f * m, 0.58f * s.schrift);
                }

                // Rechts: Wechsel-Pfeile (oder Schloss bei gesperrtem Platz)
                if (!platzOffen) {
                    menueSymbolMitte(pdl, "schloss", kb.x - 20.0f * m, ka.y + 0.5f * karteH, 0.86f * s.schrift, BLASS);
                } else {
                    zeichneWechselPfeile(pdl, ImVec2(kb.x - 20.0f * m, ka.y + 0.5f * karteH), 16.0f * m,
                                         ausgeklappt ? stilFarbe(s.akzentHell) : BLASS);
                }

                if (ueber && aktivPerk) {
                    ImGui::SetTooltip("%s\n%s", Tw(aktivPerk->name).c_str(), Tw(aktivPerk->beschreibung).c_str());
                }

                // Inline-Auswahl der Perks dieses Platzes, wenn aufgeklappt
                if (ausgeklappt) {
                    const float optH = std::round(50.0f * m);
                    const float optGap = std::round(5.0f * m);
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, optGap));
                    for (const PerkWerte& p : ctx.werte.perks) {
                        if (!perkPasstInPlatz(ctx.werte, p.id, i)) continue;
                        if (p.platz == 0) {
                            int ort = 0;
                            for (int j = 0; j < PERK_PLAETZE; ++j) {
                                if (ctx.loadout.perks[static_cast<std::size_t>(j)] == p.id) ort = j;
                            }
                            if (ort != i) continue;
                        }
                        const bool offen = platzOffen && (!ctx.fortschritt || perkFrei(ctx.werte, *ctx.fortschritt, p.id));
                        const bool aktiv = gewaehltId == p.id;
                        const ImVec2 oa = ImGui::GetCursorScreenPos();
                        const ImVec2 ob(oa.x + availB, oa.y + optH);
                        ImGui::PushID(p.id.c_str());
                        const bool optKlick = ImGui::InvisibleButton("##perk_opt", ImVec2(availB, optH));
                        ImGui::PopID();
                        ctx.merkeOrt("perkwahl_" + p.id);
                        const bool optUeber = ImGui::IsItemHovered();
                        if (optKlick && offen) {
                            gewaehltId = aktiv ? std::string() : p.id;
                            bereinige(ctx.loadout, ctx.werte);
                            ctx.ergebnis.bauGeaendert = true;
                            ctx.offenerPerkPlatz = -1;
                        }
                        const std::string neuKey = neuSchluesselPerk(p.id);
                        if (optUeber) ctx.markiereGesehen(neuKey);

                        const float oRund = std::round(6.0f * m);
                        pdl->AddRectFilled(oa, ob,
                                           aktiv ? IM_COL32(62, 47, 22, 236)
                                                 : (optUeber && offen ? IM_COL32(34, 42, 54, 235) : IM_COL32(16, 22, 30, 225)),
                                           oRund);
                        pdl->AddRect(oa, ob,
                                     aktiv ? stilFarbe(s.akzent, 0.95f) : (offen ? KARTE_RAND : IM_COL32(55, 62, 72, 110)),
                                     oRund);

                        const float oSymH = std::round(24.0f * m);
                        menueSymbolMitte(pdl, ("perk_" + p.id).c_str(), oa.x + 22.0f * m, oa.y + 0.5f * optH, oSymH,
                                         !offen ? stilFarbe(s.blass, 0.45f) : (aktiv ? stilFarbe(s.akzentHell) : HELL));

                        const float oTextX = oa.x + 44.0f * m;
                        const float oRechts = ob.x - (offen ? 26.0f * m : 74.0f * m);
                        pdl->PushClipRect(ImVec2(oTextX, oa.y), ImVec2(std::max(oTextX + 20.0f, oRechts), ob.y), true);
                        pdl->AddText(schriftFett(), 0.84f * s.schrift, ImVec2(oTextX, oa.y + 6.0f * m),
                                     !offen ? stilFarbe(s.blass, 0.65f) : (aktiv ? stilFarbe(s.akzentHell) : HELL), Tw(p.name).c_str());
                        pdl->AddText(schriftNormal(), 0.72f * s.schrift, ImVec2(oTextX, oa.y + 26.0f * m),
                                     !offen ? stilFarbe(s.blass, 0.55f) : BLASS, Tw(p.beschreibung).c_str());
                        pdl->PopClipRect();

                        if (ctx.istNeuEintrag(neuKey)) {
                            zeichneNeuMarke(pdl, ob.x - neuMarkeBreite(0.55f * s.schrift) - 8.0f * m, oa.y + 5.0f * m, 0.55f * s.schrift);
                        }
                        if (!offen) {
                            const std::string lvTxt = "LV " + std::to_string(!platzOffen
                                                                                  ? ctx.werte.fortschritt.perkPlatzAbLevel[static_cast<std::size_t>(i)]
                                                                                  : p.abSpielerlevel);
                            const ImVec2 lGr = schriftFett()->CalcTextSizeA(0.72f * s.schrift, 10000.0f, 0.0f, lvTxt.c_str());
                            pdl->AddText(schriftFett(), 0.72f * s.schrift,
                                         ImVec2(ob.x - lGr.x - 24.0f * m, oa.y + 0.5f * (optH - lGr.y)), BLASS, lvTxt.c_str());
                            menueSymbolMitte(pdl, "schloss", ob.x - 14.0f * m, oa.y + 0.5f * optH, 0.72f * s.schrift, BLASS);
                        } else if (aktiv) {
                            menueSymbolMitte(pdl, "haken", ob.x - 16.0f * m, oa.y + 0.5f * optH, 0.76f * s.schrift, stilFarbe(s.akzentHell));
                        }
                        if (optUeber) {
                            if (!platzOffen) {
                                ImGui::SetTooltip("%s", Tf("werkbank.perk_tip_platz", "{0}\n{1}\nPlatz „{2}“: ab Spielerlevel {3}",
                                                           {Tw(p.name), Tw(p.beschreibung), Tw(perkPlatzName(i)),
                                                            std::to_string(ctx.werte.fortschritt.perkPlatzAbLevel[static_cast<std::size_t>(i)])})
                                                            .c_str());
                            } else if (!offen) {
                                ImGui::SetTooltip("%s", Tf("werkbank.perk_tip_level", "{0}\n{1}\nAb Spielerlevel {2}",
                                                           {Tw(p.name), Tw(p.beschreibung), std::to_string(p.abSpielerlevel)})
                                                            .c_str());
                            } else {
                                ImGui::SetTooltip("%s\n%s", Tw(p.name).c_str(), Tw(p.beschreibung).c_str());
                            }
                        }
                    }
                    ImGui::PopStyleVar();
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
    }

    // ===================== 3. UNTEN VOLLE BREITE: KILL-SERIEN (3 PLÄTZE) =====================
    {
        const float killY = gridOben + spaltenH + gap;
        const ImVec2 panelA(randX, killY);
        const ImVec2 panelB(randX + inhaltB, killY + killH);
        const float rund = std::round(10.0f * m);
        const float pad = std::round(16.0f * m);
        zeichneTafelRahmen(dl, panelA, panelB, rund, 0.88f);
        dl->AddText(schriftFett(), 0.90f * s.schrift, ImVec2(panelA.x + pad, panelA.y + std::round(12.0f * m)),
                    HELL, T("werkbank.killserien_titel", "KILL-SERIEN (3 PLÄTZE)"));

        const float slotY = panelA.y + std::round(42.0f * m);
        const float slotH = killH - std::round(56.0f * m);
        const float slotGap = std::round(14.0f * m);
        const float slotB = std::floor((inhaltB - 2.0f * pad - 2.0f * slotGap) / 3.0f);

        for (int i = 0; i < 3; ++i) {
            const float sx = panelA.x + pad + static_cast<float>(i) * (slotB + slotGap);
            const ImVec2 sa(sx, slotY);
            const ImVec2 sb(sx + slotB, slotY + slotH);
            const int ksId = leseKillstreakSlot(ctx.loadout, i);
            const KsAnzeige info = ksAnzeige(ksId);
            const bool offen = ctx.offenerKillstreakPlatz == i;

            ImGui::SetCursorScreenPos(sa);
            ImGui::PushID(4500 + i);
            const bool klick = ImGui::InvisibleButton("##killstreak_slot", ImVec2(slotB, slotH));
            ImGui::PopID();
            ctx.merkeOrt("killstreak_" + std::to_string(i + 1));
            const bool ueber = ImGui::IsItemHovered();
            const float t = stilWeich(ImGui::GetItemID(), (offen || ueber) ? 1.0f : 0.0f);
            if (klick) {
                ctx.offenerKillstreakPlatz = offen ? -1 : i;
                ctx.offenerPerkPlatz = -1;
            }

            const float sRund = std::round(8.0f * m);
            dl->AddRectFilled(sa, sb,
                              offen ? IM_COL32(36, 33, 25, 238)
                                    : IM_COL32(22, 28, 37, static_cast<int>((0.82f + 0.14f * t) * 255.0f)),
                              sRund);
            dl->AddRect(sa, sb, offen ? stilFarbe(s.akzent, 0.95f) : (ueber ? stilFarbe(s.akzent, 0.65f) : KARTE_RAND),
                        sRund, 0, offen ? 1.6f : 1.0f);

            // Oben links: echte Taste des Platzes (Standard [5] / [6] / [7])
            const std::string hotkey = killstreakTaste(ctx.daten, i);
            dl->AddText(schriftNormal(), 0.84f * s.schrift, ImVec2(sa.x + 12.0f * m, sa.y + 8.0f * m), BLASS, hotkey.c_str());

            // Oben rechts: Gold-Pill "5 KILLS" / "9 KILLS" / "13 KILLS" (dynamisch aus werte/wellen.toml)
            const int benoetigteKills = killstreakKills(ctx.werte.killstreaks, static_cast<KillstreakArt>(ksId));
            const std::string killsTxt = Tf("werkbank.killserien_kills_badge", "{0} KILLS", {std::to_string(benoetigteKills)});
            const float pillG = 0.74f * s.schrift;
            const ImVec2 kts = schriftFett()->CalcTextSizeA(pillG, 10000.0f, 0.0f, killsTxt.c_str());
            const float pillH = std::round(22.0f * m);
            const float pillB = kts.x + 18.0f * m;
            const ImVec2 pa(sb.x - 10.0f * m - pillB, sa.y + 8.0f * m);
            const ImVec2 pb(pa.x + pillB, pa.y + pillH);
            dl->AddRectFilled(pa, pb, stilFarbe(s.akzent), 0.5f * pillH);
            dl->AddText(schriftFett(), pillG, ImVec2(std::round(pa.x + 9.0f * m), std::round(pa.y + 0.5f * (pillH - kts.y))),
                        SCHRIFT_DUNKEL, killsTxt.c_str());

            // Mitte-unten: Icon links, Titel + 1-Zeilen-Beschreibung rechts
            const float inhaltY = sa.y + std::round(34.0f * m);
            const float inhaltH = sb.y - inhaltY - 8.0f * m;
            const float iconH = std::min(std::round(40.0f * m), inhaltH - 4.0f * m);
            const float iconMitteX = sa.x + 38.0f * m;
            const float iconMitteY = inhaltY + 0.5f * inhaltH;
            menueSymbolMitte(dl, info.symbol, iconMitteX, iconMitteY, iconH, HELL);

            const float tx = sa.x + 74.0f * m;
            const float tb = sb.x - 12.0f * m - tx;
            const char* titelTxt = info.titel;
            const char* infoTxt = info.info;
            float tG = 0.98f * s.schrift;
            ImVec2 tGr = schriftFett()->CalcTextSizeA(tG, 10000.0f, 0.0f, titelTxt);
            if (tGr.x > tb && tGr.x > 1.0f) {
                tG *= std::clamp(tb / tGr.x, 0.74f, 1.0f);
                tGr = schriftFett()->CalcTextSizeA(tG, 10000.0f, 0.0f, titelTxt);
            }
            const float iG = 0.78f * s.schrift;
            const ImVec2 iGr = schriftNormal()->CalcTextSizeA(iG, 10000.0f, 0.0f, infoTxt);
            const float bh = tGr.y + 3.0f * m + iGr.y;
            const float ty = inhaltY + 0.5f * (inhaltH - bh);
            dl->PushClipRect(ImVec2(tx, inhaltY), ImVec2(sb.x - 10.0f * m, sb.y - 4.0f), true);
            dl->AddText(schriftFett(), tG, ImVec2(tx, std::round(ty)), HELL, titelTxt);
            dl->AddText(schriftNormal(), iG, ImVec2(tx, std::round(ty + tGr.y + 3.0f * m)), BLASS, infoTxt);
            dl->PopClipRect();

            if (ueber) {
                ImGui::SetTooltip("%s %s (%d Kills)\n%s", hotkey.c_str(), titelTxt, benoetigteKills, infoTxt);
            }
        }

        // Pool-Picker über dem angeklickten Kill-Serien-Platz (vorbereitet für künftige Kill-Serien)
        if (ctx.offenerKillstreakPlatz >= 0 && ctx.offenerKillstreakPlatz < 3) {
            const int pIdx = ctx.offenerKillstreakPlatz;
            const float popB = slotB;
            const float zeilenH = std::round(48.0f * m);
            const float popH =
                std::round(36.0f * m) + static_cast<float>(KILLSTREAK_ANZAHL) * (zeilenH + 6.0f * m) + 12.0f * m;
            const float popX = panelA.x + pad + static_cast<float>(pIdx) * (slotB + slotGap);
            const float popY = std::max(12.0f * m, slotY - popH - 8.0f * m);

            ImGui::SetNextWindowPos(ImVec2(popX, popY));
            ImGui::SetNextWindowSize(ImVec2(popB, popH));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * m, 10.0f * m));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            const ImGuiWindowFlags popFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                              ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                              ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground;
            if (ImGui::Begin("##killstreak_picker", nullptr, popFlags)) {
                ImDrawList* pdl = ImGui::GetWindowDrawList();
                const ImVec2 wa = ImGui::GetWindowPos();
                const ImVec2 wb(wa.x + popB, wa.y + popH);
                zeichneTafelRahmen(pdl, wa, wb, std::round(8.0f * m), 0.96f, true, 1.4f);

                const std::string popTitel = Tf("werkbank.killserien_platz_waehlen", "Kill-Serie für Platz {0} wählen",
                                                {std::to_string(pIdx + 1)});
                pdl->AddText(schriftFett(), 0.82f * s.schrift, ImVec2(wa.x + 12.0f * m, wa.y + 9.0f * m),
                             stilFarbe(s.akzentHell), popTitel.c_str());

                const int aktuellKs = leseKillstreakSlot(ctx.loadout, pIdx);
                float oy = wa.y + std::round(34.0f * m);
                const float optB = popB - 20.0f * m;
                for (int k = 0; k < KILLSTREAK_ANZAHL; ++k) {
                    const KsAnzeige ki = ksAnzeige(k);
                    const KillstreakArt kArt = static_cast<KillstreakArt>(k);
                    const bool frei = !ctx.fortschritt || killstreakFrei(ctx.werte, *ctx.fortschritt, kArt);
                    const bool aktiv = aktuellKs == k;
                    const ImVec2 oa(wa.x + 10.0f * m, oy);
                    const ImVec2 ob(oa.x + optB, oa.y + zeilenH);
                    ImGui::SetCursorScreenPos(oa);
                    ImGui::PushID(4700 + k);
                    const bool ok = ImGui::InvisibleButton("##ks_opt", ImVec2(optB, zeilenH));
                    ImGui::PopID();
                    const bool oUeber = ImGui::IsItemHovered();
                    ctx.merkeOrt(std::string("killstreak_wahl_") + killstreakKennung(kArt));
                    if (ok && frei) {
                        schreibeKillstreakSlot(ctx.loadout, pIdx, k);
                        ctx.ergebnis.bauGeaendert = true;
                        ctx.offenerKillstreakPlatz = -1;
                    }
                    if (oUeber && !frei) {
                        const int abLvl = ctx.werte.fortschritt.killstreakAbLevel[static_cast<std::size_t>(k)];
                        ImGui::SetTooltip("%s", Tf("ausruestung.gesperrt_level", "{0}: ab Spielerlevel {1}",
                                                   {ki.titel, std::to_string(abLvl)})
                                                    .c_str());
                    }
                    pdl->AddRectFilled(oa, ob,
                                       aktiv ? IM_COL32(62, 47, 22, 236)
                                             : (oUeber && frei ? IM_COL32(34, 42, 54, 235) : IM_COL32(18, 24, 32, 225)),
                                       6.0f * m);
                    pdl->AddRect(oa, ob, aktiv ? stilFarbe(s.akzent) : KARTE_RAND, 6.0f * m);
                    menueSymbolMitte(pdl, frei ? ki.symbol : "schloss", oa.x + 22.0f * m, oa.y + 0.5f * zeilenH, 24.0f * m,
                                     aktiv ? stilFarbe(s.akzentHell) : (frei ? HELL : BLASS));
                    const char* kt = ki.titel;
                    const std::string kdGesperrt =
                        frei ? std::string()
                             : Tf("ausruestung.gesperrt_level", "{0}: ab Spielerlevel {1}",
                                  {ki.titel, std::to_string(ctx.werte.fortschritt.killstreakAbLevel[static_cast<std::size_t>(k)])});
                    const char* kd = frei ? ki.info : kdGesperrt.c_str();
                    pdl->PushClipRect(ImVec2(oa.x + 42.0f * m, oa.y), ImVec2(ob.x - 66.0f * m, ob.y), true);
                    pdl->AddText(schriftFett(), 0.84f * s.schrift, ImVec2(oa.x + 44.0f * m, oa.y + 5.0f * m),
                                 aktiv ? stilFarbe(s.akzentHell) : (frei ? HELL : BLASS), kt);
                    pdl->AddText(schriftNormal(), 0.72f * s.schrift, ImVec2(oa.x + 44.0f * m, oa.y + 25.0f * m), BLASS, kd);
                    pdl->PopClipRect();
                    const std::string kn = std::to_string(killstreakKills(ctx.werte.killstreaks, kArt)) + " K";
                    const ImVec2 kgr = schriftFett()->CalcTextSizeA(0.76f * s.schrift, 10000.0f, 0.0f, kn.c_str());
                    pdl->AddText(schriftFett(), 0.76f * s.schrift,
                                 ImVec2(ob.x - kgr.x - 10.0f * m, oa.y + 0.5f * (zeilenH - kgr.y)),
                                 stilFarbe(s.akzentHell), kn.c_str());
                    oy += zeilenH + 6.0f * m;
                }
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
        }
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace milly::werkbank
