// Ansicht 2 der Werkbank: Waffen-Wechsler (nach Klick auf „WECHSELN“ im Loadout-Hauptmenü).
//   Kopfzeile: ← ZURÜCK ZUM LOADOUT, Platz-Titel, reine TEXT-Kategorien (ohne Icons!), ZURÜCK [B]
//   Links:     Scrollbare Waffen-Karten (Silhouette, Name, Level, Teile-Anzahl, IM LOADOUT, NEU, Schloss)
//   Rechts:    Freie 3D-Vorschau im Spotlight + kompakte Vergleichskarte (5 Kern-Balken + TTK/Treffer/Magazin)
//              + AUSRÜSTEN / AUSRÜSTEN & UMBAUEN (bei gesperrten Waffen kein Umbauen-Knopf)
#include "darstellung/werkbank_intern.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly::werkbank {

namespace {

struct KernBalken {
    const char* name = "";
    float wert = 0.0f;      // normalisiert 0..1
    float vergleich = 0.0f; // normalisiert 0..1 der aktuell ausgerüsteten Waffe
    std::string text;
};

// Rechnet die 5 kompakten Vergleichs-Balken aus Mockup 2 (Schaden, Feuerrate, Kontrolle, Mobilität, Reichweite).
std::vector<KernBalken> berechneKernBalken(const WaffenWerte& w, const WaffenWerte& basis) {
    auto schadenWert = [](const WaffenWerte& x) {
        return x.schaden * static_cast<float>(std::max(x.kugeln, 1));
    };
    auto kontrolleAnteil = [](const WaffenWerte& x) {
        const float rueck = x.rueckstossHoch + 0.7f * x.rueckstossSeite + 0.35f * x.streuungHuefte;
        return std::clamp(1.0f - (rueck / 7.5f), 0.12f, 0.98f);
    };
    auto mobilitaetAnteil = [](const WaffenWerte& x) {
        const float tempo = std::clamp((x.laufTempoFaktor - 0.65f) / 0.45f, 0.0f, 1.0f);
        const float ads = std::clamp(1.0f - (x.zielzeit - 0.12f) / 0.42f, 0.0f, 1.0f);
        return std::clamp(0.55f * tempo + 0.45f * ads, 0.12f, 0.98f);
    };

    const float sW = schadenWert(w), sB = schadenWert(basis);
    const std::string schadenTxt = w.kugeln > 1
                                       ? (zahlText(w.schaden, 0) + "×" + std::to_string(w.kugeln))
                                       : zahlText(w.schaden, 0);
    const float kW = kontrolleAnteil(w), kB = kontrolleAnteil(basis);
    const float mW = mobilitaetAnteil(w), mB = mobilitaetAnteil(basis);

    return {
        {T("werkbank.wirkung_schaden", "Schaden"), std::clamp(sW / 160.0f, 0.05f, 1.0f),
         std::clamp(sB / 160.0f, 0.05f, 1.0f), schadenTxt},
        {T("werkbank.wirkung_feuerrate", "Feuerrate"), std::clamp(w.feuerrate / 1200.0f, 0.04f, 1.0f),
         std::clamp(basis.feuerrate / 1200.0f, 0.04f, 1.0f), zahlText(w.feuerrate, 0) + "/min"},
        {T("werkbank.wechsler_stat_kontrolle", "Kontrolle"), kW, kB,
         std::to_string(static_cast<int>(std::lround(kW * 100.0f))) + "%"},
        {T("werkbank.wechsler_stat_mobilitaet", "Mobilität"), mW, mB,
         std::to_string(static_cast<int>(std::lround(mW * 100.0f))) + "%"},
        {T("werkbank.wirkung_reichweite", "Reichweite"), std::clamp(w.reichweiteVoll / 85.0f, 0.06f, 1.0f),
         std::clamp(basis.reichweiteVoll / 85.0f, 0.06f, 1.0f), zahlText(w.reichweiteVoll, 0) + "m"},
    };
}

// Welche Kategorien sind für den aktuellen Loadout-Platz zulässig?
std::vector<WaffenKategorie> erlaubteKategorien(const WerkbankKontext& ctx) {
    const bool hatDrei = anzahlWaffenPlaetze(ctx.loadout, ctx.werte) >= 3;
    std::vector<WaffenKategorie> liste;
    if (ctx.wechslerPlatz == 0) {
        for (int i = 0; i < KATEGORIE_ANZAHL; ++i) {
            const WaffenKategorie k = static_cast<WaffenKategorie>(i);
            if (istPrimaerKategorie(k)) liste.push_back(k);
        }
    } else if (ctx.wechslerPlatz == 2) {
        liste.push_back(WaffenKategorie::Spezialwaffen);
    } else {
        liste.push_back(WaffenKategorie::Pistolen);
        if (!hatDrei) liste.push_back(WaffenKategorie::Spezialwaffen);
    }
    return liste;
}

WaffenKlasse aktuellePlatzWaffe(const WerkbankKontext& ctx) {
    return ctx.loadout.waffeImPlatz(std::clamp(ctx.wechslerPlatz, 0, 2));
}

void ruesteWaffeAus(WerkbankKontext& ctx, WaffenKlasse w) {
    if (ctx.wechslerPlatz == 0) {
        if (ctx.loadout.primaer != w) ctx.ergebnis.bauGeaendert = true;
        ctx.loadout.primaer = w;
    } else if (ctx.wechslerPlatz == 2) {
        if (ctx.loadout.spezial != w) ctx.ergebnis.bauGeaendert = true;
        ctx.loadout.spezial = w;
    } else {
        if (ctx.loadout.sekundaer != w) ctx.ergebnis.bauGeaendert = true;
        ctx.loadout.sekundaer = w;
    }
    ctx.waffe = w;
}

} // namespace

void zeichneWerkbankWechsler(WerkbankKontext& ctx) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const float B = ctx.fensterGroesse.x;
    const float H = ctx.fensterGroesse.y;
    const float randX = std::round(32.0f * m);
    const float headerH = std::round(82.0f * m);

    const bool hatDrei = anzahlWaffenPlaetze(ctx.loadout, ctx.werte) >= 3;
    const WaffenKlasse ausgeruestet = aktuellePlatzWaffe(ctx);
    const std::vector<WaffenKategorie> kategorien = erlaubteKategorien(ctx);
    if (kategorien.empty()) return;

    // Initiale Kategorie synchronisieren (Waffenliste folgt nach der Kopfzeile, damit Kategorie-Klicks
    // noch im selben Frame greifen).
    if (ctx.wechslerKategorie < 0 ||
        std::find(kategorien.begin(), kategorien.end(), static_cast<WaffenKategorie>(ctx.wechslerKategorie)) == kategorien.end()) {
        const WaffenKategorie wKat = waffenKategorie(ausgeruestet);
        if (std::find(kategorien.begin(), kategorien.end(), wKat) != kategorien.end()) {
            ctx.wechslerKategorie = static_cast<int>(wKat);
        } else {
            ctx.wechslerKategorie = static_cast<int>(kategorien.front());
        }
    }
    const WaffenKategorie aktiveKat = static_cast<WaffenKategorie>(ctx.wechslerKategorie);

    // ===================== 1. KOPFZEILE (Zurück + Titel + reine Text-Kategorien + ZURÜCK [B]) =====================
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(B, headerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags festFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                       ImGuiWindowFlags_NoBackground;
    if (ImGui::Begin("##werkbank_wechsler_header", nullptr, festFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(B, headerH),
                                    IM_COL32(8, 12, 17, 232), IM_COL32(8, 12, 17, 232),
                                    IM_COL32(8, 12, 17, 130), IM_COL32(8, 12, 17, 130));

        const float knopfH = std::round(42.0f * m);
        const float ky = std::round(0.5f * (headerH - knopfH));

        // Links: ← ZURÜCK ZUM LOADOUT
        const float backB = std::round(224.0f * m);
        ImGui::SetCursorScreenPos(ImVec2(randX, ky));
        if (zeichnePillKnopf("##wechsler_zurueck_loadout", T("werkbank.wechsler_zurueck_lang", "ZURÜCK ZUM LOADOUT"),
                             ImVec2(backB, knopfH), false, false, false, "pfeil_links", nullptr, 0.84f)) {
            ctx.seite = WerkbankSeite::Loadout;
        }
        ctx.merkeOrt("zurueck_loadout");

        // Titel: PRIMÄRWAFFE WÄHLEN / SEKUNDÄRWAFFE WÄHLEN / PISTOLE WÄHLEN / SPEZIALWAFFE WÄHLEN
        const char* titelTxt = T("werkbank.wechsler_titel_primaer", "PRIMÄRWAFFE WÄHLEN");
        if (ctx.wechslerPlatz == 2) {
            titelTxt = T("werkbank.wechsler_titel_spezial", "SPEZIALWAFFE WÄHLEN");
        } else if (ctx.wechslerPlatz == 1) {
            titelTxt = hatDrei ? T("werkbank.wechsler_titel_pistole", "PISTOLE WÄHLEN")
                               : T("werkbank.wechsler_titel_sekundaer", "SEKUNDÄRWAFFE WÄHLEN");
        }
        const float titelG = 1.62f * s.schrift;
        const ImVec2 titelGr = schriftFett()->CalcTextSizeA(titelG, 10000.0f, 0.0f, titelTxt);
        const float titelX = randX + backB + std::round(22.0f * m);
        dl->AddText(schriftFett(), titelG, ImVec2(titelX, std::round(0.5f * (headerH - titelGr.y))), HELL, titelTxt);

        // Rechts: ZURÜCK [B]
        const float zurueckB = std::round(154.0f * m);
        const float zurueckX = B - randX - zurueckB;
        ImGui::SetCursorScreenPos(ImVec2(zurueckX, ky));
        if (zeichnePillKnopf("##wechsler_schliessen", T("werkbank.loadout_zurueck_taste", "ZURÜCK [B]"),
                             ImVec2(zurueckB, knopfH), false, true, false, nullptr, nullptr, 0.88f)) {
            ctx.ergebnis.schliessen = true;
        }
        ctx.merkeOrt("weiter");

        // Mitte-rechts: REINE TEXT-KATEGORIEN (OHNE ICONS!) in dunkler Pill-Leiste
        const float pillG = 0.88f * s.schrift;
        const float pillPadX = std::round(15.0f * m);
        const float pillH = std::round(34.0f * m);
        const float pillGap = std::round(4.0f * m);
        std::vector<float> pillBreiten(kategorien.size());
        float gesPillB = 0.0f;
        for (std::size_t i = 0; i < kategorien.size(); ++i) {
            const char* lbl = kategorieKurzText(kategorien[i]);
            pillBreiten[i] = std::ceil(schriftFett()->CalcTextSizeA(pillG, 10000.0f, 0.0f, lbl).x) + 2.0f * pillPadX;
            gesPillB += pillBreiten[i] + (i > 0 ? pillGap : 0.0f);
        }
        const float barPad = std::round(5.0f * m);
        const float barB = gesPillB + 2.0f * barPad;
        const float barH = pillH + 2.0f * barPad;
        const float maxBarRechts = zurueckX - std::round(24.0f * m);
        const float minBarLinks = titelX + titelGr.x + std::round(24.0f * m);
        const float barX = std::max(minBarLinks, maxBarRechts - barB);
        const float barY = std::round(0.5f * (headerH - barH));

        dl->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barB, barY + barH), IM_COL32(18, 24, 32, 224), 8.0f * m);
        dl->AddRect(ImVec2(barX, barY), ImVec2(barX + barB, barY + barH), KARTE_RAND, 8.0f * m);

        float px = barX + barPad;
        for (std::size_t i = 0; i < kategorien.size(); ++i) {
            const WaffenKategorie kat = kategorien[i];
            const char* lbl = kategorieKurzText(kat);
            const bool aktiv = kat == aktiveKat;
            const float pb = pillBreiten[i];
            const ImVec2 pa(px, barY + barPad);
            const ImVec2 pc(px + pb, pa.y + pillH);
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(5100 + static_cast<int>(i));
            const bool klick = ImGui::InvisibleButton("##wechsler_kat", ImVec2(pb, pillH));
            ImGui::PopID();
            ctx.merkeOrt(std::string("kategorie_") + kategorieKennung(kat));
            const bool ueber = ImGui::IsItemHovered();
            if (klick && !aktiv) {
                ctx.wechslerKategorie = static_cast<int>(kat);
                ctx.wechslerAuswahlWaffe = -1;
            }
            if (aktiv) {
                dl->AddRectFilled(pa, pc, stilFarbe(s.akzent), 6.0f * m);
            } else if (ueber) {
                dl->AddRectFilled(pa, pc, IM_COL32(42, 50, 62, 180), 6.0f * m);
            }
            const ImVec2 ts = schriftFett()->CalcTextSizeA(pillG, 10000.0f, 0.0f, lbl);
            dl->AddText(schriftFett(), pillG,
                        ImVec2(std::round(pa.x + 0.5f * (pb - ts.x)), std::round(pa.y + 0.5f * (pillH - ts.y))),
                        aktiv ? SCHRIFT_DUNKEL : (ueber ? HELL : BLASS), lbl);

            // Dezenter NEU-Punkt, wenn eine Waffe dieser Kategorie frisch freigeschaltet wurde
            if (ctx.fortschritt && !aktiv) {
                bool katNeu = false;
                for (int wIdx = 0; wIdx < WAFFEN_ANZAHL; ++wIdx) {
                    const WaffenKlasse wk = static_cast<WaffenKlasse>(wIdx);
                    if (waffenKategorie(wk) == kat && ctx.istNeuEintrag(neuSchluesselWaffe(wk))) {
                        katNeu = true;
                        break;
                    }
                }
                if (katNeu) {
                    dl->AddCircleFilled(ImVec2(pc.x - 5.0f * m, pa.y + 5.0f * m), 3.0f * m, stilFarbe(s.akzent), 10);
                }
            }
            if (ueber) ImGui::SetTooltip("%s", kategorieName(kat));
            px += pb + pillGap;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Waffenliste & Auswahl nach einem eventuellen Kategorie-Klick sofort für diesen Frame aktualisieren.
    const WaffenKategorie listeKat = static_cast<WaffenKategorie>(ctx.wechslerKategorie);
    std::vector<WaffenKlasse> waffen;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse w = static_cast<WaffenKlasse>(k);
        if (waffenKategorie(w) == listeKat) waffen.push_back(w);
    }
    if (waffen.empty()) waffen.push_back(ausgeruestet);

    if (ctx.wechslerAuswahlWaffe < 0 || ctx.wechslerAuswahlWaffe >= WAFFEN_ANZAHL ||
        std::find(waffen.begin(), waffen.end(), static_cast<WaffenKlasse>(ctx.wechslerAuswahlWaffe)) == waffen.end()) {
        if (std::find(waffen.begin(), waffen.end(), ausgeruestet) != waffen.end()) {
            ctx.wechslerAuswahlWaffe = static_cast<int>(ausgeruestet);
        } else {
            ctx.wechslerAuswahlWaffe = static_cast<int>(waffen.front());
        }
    }

    // ===================== 2. LINKS: SCROLLBARE WAFFEN-KARTEN =====================
    const float linksX = randX + std::round(12.0f * m);
    const float linksY = headerH + std::round(24.0f * m);
    const float linksB = std::clamp(std::round(B * 0.435f), std::round(440.0f * m), std::round(760.0f * m));
    const float linksH = H - linksY - std::round(28.0f * m);

    int hoverWaffe = -1;

    ImGui::SetNextWindowPos(ImVec2(linksX, linksY));
    ImGui::SetNextWindowSize(ImVec2(linksB, linksH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(16.0f * m)));
    const ImGuiWindowFlags listeFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                        ImGuiWindowFlags_NoBackground;
    if (ImGui::Begin("##werkbank_wechsler_liste", nullptr, listeFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float kartenB = ImGui::GetContentRegionAvail().x - std::round(8.0f * m);
        const float kartenH = std::round(154.0f * m);
        const float rund = std::round(12.0f * m);

        for (std::size_t idx = 0; idx < waffen.size(); ++idx) {
            const WaffenKlasse w = waffen[idx];
            const int wInt = static_cast<int>(w);
            const bool offen = ctx.waffeIstFrei(w);
            const bool imLoadout = w == ausgeruestet;
            const bool ausgewaehlt = ctx.wechslerAuswahlWaffe == wInt;
            const int abLevel = ctx.werte.fortschritt.waffeAbLevel[static_cast<std::size_t>(wInt)];
            const int teileAnzahl = static_cast<int>(teileVon(ctx.werte, ctx.loadout.bauVon(w), w).size());
            const bool istFrisch = ctx.fortschritt && ctx.istNeuEintrag(neuSchluesselWaffe(w));

            const ImVec2 ka = ImGui::GetCursorScreenPos();
            const ImVec2 kb(ka.x + kartenB, ka.y + kartenH);
            ImGui::PushID(5400 + wInt);

            // Hintergrund-Klickfläche der Karte ZUERST mit AllowOverlap, damit der innere Aktionsknopf
            // obenauf sauber Hover und Klicks entgegennimmt.
            const float btnB = std::round(142.0f * m);
            const float btnH = std::round(36.0f * m);
            const ImVec2 btnPos(kb.x - 18.0f * m - btnB, kb.y - 18.0f * m - btnH);

            ImGui::SetCursorScreenPos(ka);
            ImGui::SetNextItemAllowOverlap();
            const bool karteKlick = ImGui::InvisibleButton("##waffe_karte", ImVec2(kartenB, kartenH));
            ctx.merkeOrt(std::string("waffe_") + waffenKennung(w));

            const bool karteUeber = ImGui::IsMouseHoveringRect(ka, kb) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
            if (karteUeber) {
                hoverWaffe = wInt;
                if (istFrisch) ctx.markiereGesehen(neuSchluesselWaffe(w));
            }
            const bool betont = ausgewaehlt || imLoadout;
            zeichneTafelRahmen(dl, ka, kb, rund, !offen ? 0.80f : (betont ? 0.92f : 0.86f),
                               ausgewaehlt && offen, ausgewaehlt && offen ? 2.0f : (karteUeber ? 1.5f : 1.0f));
            if (ausgewaehlt && offen) {
                // Dezenter goldener Glüh-Rahmen wie im Mockup 2
                dl->AddRect(ImVec2(ka.x - 1.0f, ka.y - 1.0f), ImVec2(kb.x + 1.0f, kb.y + 1.0f),
                            stilFarbe(s.akzent, 0.35f), rund + 1.0f, 0, 3.0f);
            }

            // Linke Hälfte: Waffen-Silhouette + LV X unten links
            const float silBereichB = std::round(kartenB * 0.43f);
            const float silH = std::round(78.0f * m);
            const char* sym = waffenSymbolName(w);
            const float ver = symbole().verhaeltnis(sym);
            const float drawH = std::min(silH, (silBereichB - 28.0f * m) / std::max(ver, 0.1f));
            const float silMitteX = ka.x + 18.0f * m + 0.5f * (silBereichB - 18.0f * m);
            const float silMitteY = ka.y + 0.48f * kartenH;
            menueSymbolMitte(dl, sym, silMitteX, silMitteY, drawH,
                             offen ? IM_COL32(236, 240, 246, 250) : IM_COL32(150, 158, 170, 96));
            if (!offen) {
                menueSymbolMitte(dl, "schloss", silMitteX, silMitteY + 6.0f * m, std::round(32.0f * m),
                                 IM_COL32(224, 230, 240, 235));
            } else if (ctx.fortschritt && ctx.werte.fortschritt.geladen) {
                const LevelStand wl = waffenLevel(ctx.werte.fortschritt, ctx.fortschritt->waffe(w).xp);
                const std::string lvStr = "LV " + std::to_string(wl.level);
                dl->AddText(schriftFett(), 0.84f * s.schrift, ImVec2(ka.x + 18.0f * m, kb.y - 30.0f * m),
                            stilFarbe(s.akzentHell), lvStr.c_str());
            }

            // Rechte Hälfte: Waffenname + Badges + Teile-Anzahl
            const float textX = ka.x + silBereichB + std::round(14.0f * m);
            const float nameG = 1.62f * s.schrift;
            const std::string wName = ctx.werte.grundwaffe(w).name;
            const ImVec2 nameGr = schriftFett()->CalcTextSizeA(nameG, 10000.0f, 0.0f, wName.c_str());
            const float nameY = ka.y + std::round(24.0f * m);
            dl->AddText(schriftFett(), nameG, ImVec2(textX, nameY),
                        offen ? HELL : IM_COL32(168, 175, 186, 210), wName.c_str());

            float badgeX = textX + nameGr.x + std::round(14.0f * m);
            if (imLoadout) {
                const char* badgeTxt = T("werkbank.wechsler_im_loadout", "IM LOADOUT");
                const float bgG = 0.74f * s.schrift;
                const ImVec2 bGr = schriftFett()->CalcTextSizeA(bgG, 10000.0f, 0.0f, badgeTxt);
                const float bh = std::round(26.0f * m);
                const float bb = bGr.x + 18.0f * m;
                const ImVec2 ba(badgeX, nameY + 0.5f * (nameGr.y - bh));
                dl->AddRectFilled(ba, ImVec2(ba.x + bb, ba.y + bh), stilFarbe(s.akzent), 5.0f * m);
                dl->AddText(schriftFett(), bgG, ImVec2(std::round(ba.x + 9.0f * m), std::round(ba.y + 0.5f * (bh - bGr.y))),
                            SCHRIFT_DUNKEL, badgeTxt);
                badgeX += bb + 8.0f * m;
            }
            if (istFrisch || (offen && hatNeueTeileFuerWaffe(ctx, w))) {
                const float nh = 0.68f * s.schrift;
                zeichneNeuMarke(dl, badgeX, nameY + 0.5f * (nameGr.y - nh), nh);
            }

            // Unterzeile (Teile-Anzahl oder Gesperrt-Hinweis)
            const float infoY = kb.y - std::round(42.0f * m);
            if (!offen) {
                const std::string spTxt = Tf("werkbank.wechsler_gesperrt_level", "GESPERRT · AB LEVEL {0}", {std::to_string(abLevel)});
                dl->AddText(schriftFett(), 0.88f * s.schrift, ImVec2(textX, nameY + nameGr.y + 10.0f * m),
                            IM_COL32(166, 174, 184, 215), spTxt.c_str());
            } else {
                const std::string teileTxt =
                    teileAnzahl == 0
                        ? T("werkbank.waffe_keine_teile", "Keine Teile angebaut")
                        : (teileAnzahl == 1
                               ? T("werkbank.waffe_teil_eins", "1 Teil angebaut")
                               : Tf("werkbank.waffe_teile_anzahl", "{0} Teile angebaut", {std::to_string(teileAnzahl)}));
                dl->AddText(schriftNormal(), 0.90f * s.schrift, ImVec2(textX, infoY), BLASS, teileTxt.c_str());
            }

            // Aktionsknopf auf der Karte (nur bei freigeschalteten Waffen!)
            bool aktionGeklickt = false;
            if (offen) {
                ImGui::SetCursorScreenPos(btnPos);
                if (imLoadout) {
                    if (zeichnePillKnopf("##karte_umbauen", T("werkbank.knopf_umbauen", "UMBAUEN"), ImVec2(btnB, btnH),
                                         false, false, false, nullptr, "slot_umbau", 0.82f)) {
                        ctx.waffe = w;
                        ctx.seite = WerkbankSeite::Umbau;
                        ctx.popoverOffen = false;
                        ctx.alleWerteOffen = false;
                        aktionGeklickt = true;
                    }
                    ctx.merkeOrt(std::string("wechsler_umbauen_") + waffenKennung(w));
                } else {
                    if (zeichnePillKnopf("##karte_ausruesten", T("werkbank.wechsler_auswaehlen", "AUSWÄHLEN"), ImVec2(btnB, btnH),
                                         false, false, false, nullptr, nullptr, 0.82f)) {
                        ruesteWaffeAus(ctx, w);
                        ctx.seite = WerkbankSeite::Loadout;
                        aktionGeklickt = true;
                    }
                    ctx.merkeOrt(std::string("wechsler_ausruesten_") + waffenKennung(w));
                }
            }

            if (karteKlick && !aktionGeklickt) {
                ctx.wechslerAuswahlWaffe = wInt;
                ctx.waffe = w;
                if (istFrisch) ctx.markiereGesehen(neuSchluesselWaffe(w));
            }
            // Cursor sauber ans Ende der Karte setzen, damit die nächste Karte korrekt anschließt.
            ImGui::SetCursorScreenPos(ImVec2(ka.x, kb.y));
            ImGui::Dummy(ImVec2(0.0f, 0.0f));
            ImGui::PopID();
        }

        // Nur für Testbilder (--test-viele-waffen): Platzhalter-Karten für Scroll-Nachweis.
        for (int i = 0; i < ctx.daten.platzhalterWaffen; ++i) {
            const ImVec2 ka = ImGui::GetCursorScreenPos();
            const ImVec2 kb(ka.x + kartenB, ka.y + kartenH);
            zeichneTafelRahmen(dl, ka, kb, rund, 0.55f);
            const std::string pName = "Platzhalter " + std::to_string(i + 1);
            dl->AddText(schriftFett(), 1.3f * s.schrift, ImVec2(ka.x + 24.0f * m, ka.y + 30.0f * m), BLASS, pName.c_str());
            ImGui::Dummy(ImVec2(kartenB, kartenH));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);

    // ===================== 3. RECHTS: 3D-VORSCHAU IM SPOTLIGHT + KOMPAKTE VERGLEICHSKARTE =====================
    const int zeigeIdx = (hoverWaffe >= 0 && hoverWaffe < WAFFEN_ANZAHL)
                             ? hoverWaffe
                             : ((ctx.wechslerAuswahlWaffe >= 0 && ctx.wechslerAuswahlWaffe < WAFFEN_ANZAHL)
                                    ? ctx.wechslerAuswahlWaffe
                                    : static_cast<int>(ausgeruestet));
    const WaffenKlasse zeigeWaffe = static_cast<WaffenKlasse>(std::clamp(zeigeIdx, 0, WAFFEN_ANZAHL - 1));
    ctx.ergebnis.vorschauWaffeAktiv = true;
    ctx.ergebnis.vorschauWaffe = zeigeWaffe;

    const float buehneX = linksX + linksB + std::round(24.0f * m);
    const float buehneB = B - randX - buehneX;
    const float karteB = std::clamp(std::round(buehneB * 0.68f), std::round(360.0f * m), std::round(500.0f * m));
    const float karteH = std::round(372.0f * m);
    const float karteX = B - randX - karteB;
    const float karteY = H - std::round(32.0f * m) - karteH;

    // Freies Drehen & Zoomen auf der oberen rechten 3D-Bühne
    verarbeiteWaffenKamera(ctx, ImVec2(buehneX, headerH), ImVec2(B, karteY - 8.0f * m));

    // Kompakte Vergleichskarte unten rechts (genau wie Mockup 2)
    ImGui::SetNextWindowPos(ImVec2(karteX, karteY));
    ImGui::SetNextWindowSize(ImVec2(karteB, karteH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_wechsler_werte", nullptr, festFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wa(karteX, karteY);
        const ImVec2 wb(karteX + karteB, karteY + karteH);
        const float pad = std::round(22.0f * m);
        zeichneTafelRahmen(dl, wa, wb, std::round(12.0f * m), 0.90f, false, 1.2f);

        const bool zeigeFrei = ctx.waffeIstFrei(zeigeWaffe);
        const std::string kopf = ctx.werte.grundwaffe(zeigeWaffe).name + " · " + kategorieName(waffenKategorie(zeigeWaffe));
        float kopfG = 1.22f * s.schrift;
        ImVec2 kGr = schriftFett()->CalcTextSizeA(kopfG, 10000.0f, 0.0f, kopf.c_str());
        if (kGr.x > karteB - 2.0f * pad && kGr.x > 1.0f) {
            kopfG *= std::clamp((karteB - 2.0f * pad) / kGr.x, 0.72f, 1.0f);
            kGr = schriftFett()->CalcTextSizeA(kopfG, 10000.0f, 0.0f, kopf.c_str());
        }
        dl->AddText(schriftFett(), kopfG, ImVec2(wa.x + pad, wa.y + std::round(18.0f * m)), HELL, kopf.c_str());

        const WaffenWerte wZeige = berechneWaffe(ctx.werte, ctx.loadout.bauVon(zeigeWaffe), zeigeWaffe);
        const WaffenWerte wBasis = berechneWaffe(ctx.werte, ctx.loadout.bauVon(ausgeruestet), ausgeruestet);
        const bool vergleiche = zeigeWaffe != ausgeruestet;
        const std::vector<KernBalken> balken = berechneKernBalken(wZeige, wBasis);

        float y = wa.y + std::round(62.0f * m);
        const float zeilenH = std::round(34.0f * m);
        const float labelB = std::round(108.0f * m);
        const float wertB = std::round(78.0f * m);
        const float barX = wa.x + pad + labelB;
        const float barB = std::max(60.0f * m, karteB - 2.0f * pad - labelB - wertB - 12.0f * m);
        const float barH = std::round(7.0f * m);

        for (const KernBalken& kb : balken) {
            const float textY = std::round(y + 0.5f * (zeilenH - ctx.zeile));
            dl->AddText(schriftNormal(), 0.90f * s.schrift, ImVec2(wa.x + pad, textY), HELL, kb.name);

            const float by = std::round(y + 0.5f * (zeilenH - barH));
            dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + barB, by + barH), IM_COL32(46, 52, 62, 235), 3.0f);

            const float wPx = barB * std::clamp(kb.wert, 0.0f, 1.0f);
            if (!vergleiche || std::fabs(kb.wert - kb.vergleich) < 0.005f) {
                dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + wPx, by + barH), stilFarbe(s.akzent), 3.0f);
            } else {
                const float bPx = barB * std::clamp(kb.vergleich, 0.0f, 1.0f);
                const float minPx = std::min(wPx, bPx);
                const float maxPx = std::max(wPx, bPx);
                dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + minPx, by + barH), stilFarbe(s.akzent), 3.0f);
                dl->AddRectFilled(ImVec2(barX + minPx, by), ImVec2(barX + maxPx, by + barH),
                                  kb.wert > kb.vergleich ? GRUEN : ROT_TON, 3.0f);
            }

            const ImVec2 wGr = schriftNormal()->CalcTextSizeA(0.90f * s.schrift, 10000.0f, 0.0f, kb.text.c_str());
            const ImU32 wFarbe = (!vergleiche || std::fabs(kb.wert - kb.vergleich) < 0.005f)
                                     ? HELL
                                     : (kb.wert > kb.vergleich ? GRUEN : ROT_TON);
            dl->AddText(schriftNormal(), 0.90f * s.schrift, ImVec2(wb.x - pad - wGr.x, textY), wFarbe, kb.text.c_str());
            y += zeilenH;
        }

        // Praxis-Kurzfassung: TTK 25m · Treffer · Magazin
        const PraxisWerte pw = berechnePraxisWerte(ctx.werte, wZeige);
        const std::string ttkStr = pw.ttkKoerper25m <= 0.004f ? T("werkbank_praxis.sofort", "Sofort")
                                                              : (zahlText(pw.ttkKoerper25m, 2) + " s");
        const std::string praxisZeile = Tf("werkbank.wechsler_praxis_zeile", "TTK 25m: {0} · {1} Treffer · Magazin: {2}",
                                           {ttkStr, std::to_string(pw.koerperTreffer25m), std::to_string(pw.magazin)});
        float pG = 0.84f * s.schrift;
        ImVec2 pGr = schriftNormal()->CalcTextSizeA(pG, 10000.0f, 0.0f, praxisZeile.c_str());
        if (pGr.x > karteB - 2.0f * pad && pGr.x > 1.0f) {
            pG *= std::clamp((karteB - 2.0f * pad) / pGr.x, 0.72f, 1.0f);
        }
        dl->AddText(schriftNormal(), pG, ImVec2(wa.x + pad, y + std::round(12.0f * m)), HELL, praxisZeile.c_str());

        // Aktionsknöpfe unten: AUSRÜSTEN & UMBAUEN (und AUSRÜSTEN) — bei gesperrter Waffe KEIN Umbauen-Knopf!
        const float btnH = std::round(46.0f * m);
        const float btnY = wb.y - pad - btnH;
        const float availBtnB = karteB - 2.0f * pad;
        if (zeigeFrei) {
            if (zeigeWaffe != ausgeruestet) {
                const float gapBtn = std::round(10.0f * m);
                const float ausruestenB = std::round(availBtnB * 0.36f);
                const float umbauenB = availBtnB - ausruestenB - gapBtn;
                ImGui::SetCursorScreenPos(ImVec2(wa.x + pad, btnY));
                if (zeichnePillKnopf("##wechsler_ausruesten_unten", T("werkbank.wechsler_ausruesten", "AUSRÜSTEN"),
                                     ImVec2(ausruestenB, btnH), false, false, false, nullptr, nullptr, 0.86f)) {
                    ruesteWaffeAus(ctx, zeigeWaffe);
                    ctx.seite = WerkbankSeite::Loadout;
                }
                ctx.merkeOrt("wechsler_ausruesten");
                ImGui::SetCursorScreenPos(ImVec2(wa.x + pad + ausruestenB + gapBtn, btnY));
                if (zeichnePillKnopf("##wechsler_umbauen_unten", T("werkbank.wechsler_ausruesten_umbauen", "AUSRÜSTEN & UMBAUEN"),
                                     ImVec2(umbauenB, btnH), false, true, false, nullptr, nullptr, 0.86f)) {
                    ruesteWaffeAus(ctx, zeigeWaffe);
                    ctx.seite = WerkbankSeite::Umbau;
                    ctx.popoverOffen = false;
                    ctx.alleWerteOffen = false;
                }
                ctx.merkeOrt("wechsler_ausruesten_umbauen");
            } else {
                ImGui::SetCursorScreenPos(ImVec2(wa.x + pad, btnY));
                if (zeichnePillKnopf("##wechsler_umbauen_voll", T("werkbank.wechsler_ausruesten_umbauen", "AUSRÜSTEN & UMBAUEN"),
                                     ImVec2(availBtnB, btnH), false, true, false, nullptr, nullptr, 0.92f)) {
                    ctx.waffe = zeigeWaffe;
                    ctx.seite = WerkbankSeite::Umbau;
                    ctx.popoverOffen = false;
                    ctx.alleWerteOffen = false;
                }
                ctx.merkeOrt("wechsler_ausruesten_umbauen");
            }
        } else {
            // Gesperrte Waffe: Schloss-Banner, KEIN Umbauen-Knopf!
            const int abLvl = ctx.werte.fortschritt.waffeAbLevel[static_cast<std::size_t>(zeigeWaffe)];
            const std::string sperrTxt = Tf("werkbank.wechsler_gesperrt_level", "GESPERRT · AB LEVEL {0}", {std::to_string(abLvl)});
            const ImVec2 ba(wa.x + pad, btnY);
            const ImVec2 bb(wa.x + pad + availBtnB, btnY + btnH);
            dl->AddRectFilled(ba, bb, IM_COL32(28, 34, 42, 210), 6.0f * m);
            dl->AddRect(ba, bb, IM_COL32(74, 82, 94, 150), 6.0f * m);
            const float sh = 0.86f * s.schrift;
            const ImVec2 tGr = schriftFett()->CalcTextSizeA(0.86f * s.schrift, 10000.0f, 0.0f, sperrTxt.c_str());
            const float ges = sh + 10.0f * m + tGr.x;
            const float sx = std::round(ba.x + 0.5f * (availBtnB - ges));
            menueSymbolBei(dl, "schloss", sx, std::round(ba.y + 0.5f * (btnH - sh)), sh, BLASS);
            dl->AddText(schriftFett(), 0.86f * s.schrift, ImVec2(sx + sh + 10.0f * m, std::round(ba.y + 0.5f * (btnH - tGr.y))),
                        BLASS, sperrTxt.c_str());
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace milly::werkbank
