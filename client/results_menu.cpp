// Auswertung am Ende einer Runde (M5d, Schritt 16.5). Die Statistik steht im Fortschritt-Menü (progress_menu.cpp).
//
// Auswertung: große Kennzahlen mit Symbolen, Medaillen der Runde, zwei bis drei Highlight-Karten, XP-Balken,
// die sich sichtbar füllen (ein Levelaufstieg meldet sich mit Ton und Aufleuchten), „Neue Bestwelle!“ und die
// Box „Fast geschafft!“ mit dem Ziel, dem der Spieler am nächsten ist.
#include "client/menu.h"

#include "client/profile_graphics.h"

#include "client/menu_helpers.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

ImFont* fett() {
    return stil().fett ? stil().fett : ImGui::GetFont();
}

ImFont* normal() {
    return stil().normal ? stil().normal : ImGui::GetFont();
}

// Karte „Highlight“: links ein Symbol, daneben Titel und Wert.
void highlightKarte(const char* symbol, const std::string& titel, const std::string& wert, float breite, float hoehe) {
    const Stil& s = stil();
    const float m = s.mass;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    stilTafel(d, p, ImVec2(p.x + breite, p.y + hoehe), 0.95f, true);
    const float sh = std::round(0.52f * hoehe);
    const float iconMitteX = p.x + std::min(0.15f * breite, 28.0f * m);
    menueSymbolMitte(d, symbol, iconMitteX, p.y + 0.5f * hoehe, sh, stilFarbe(s.akzent));
    const float x = p.x + std::min(0.28f * breite, 56.0f * m);
    const float verfuegbar = std::max(24.0f, p.x + breite - x - 10.0f * m);
    auto passendeGroesse = [&](ImFont* schrift, float wunsch, const std::string& t) {
        const float tb = schrift->CalcTextSizeA(wunsch, 10000.0f, 0.0f, t.c_str()).x;
        if (tb <= verfuegbar || tb <= 1.0f) return wunsch;
        return std::max(s.schrift * 0.72f, wunsch * (verfuegbar / tb));
    };
    const float titelG = passendeGroesse(normal(), s.schrift * 0.82f, titel);
    const float wertG = passendeGroesse(fett(), s.schrift * 1.2f, wert);
    d->PushClipRect(ImVec2(x, p.y), ImVec2(p.x + breite - 6.0f * m, p.y + hoehe), true);
    d->AddText(normal(), titelG, ImVec2(x, p.y + 0.16f * hoehe), stilFarbe(s.blass), titel.c_str());
    d->AddText(fett(), wertG, ImVec2(x, p.y + 0.44f * hoehe + 0.5f * (s.schrift * 1.2f - wertG)), stilFarbe(s.text), wert.c_str());
    d->PopClipRect();
    ImGui::Dummy(ImVec2(breite, hoehe));
}

struct Highlight {
    const char* symbol;
    std::string titel, wert;
};

} // namespace

AuswertungErgebnis Menue::zeichneAuswertung(const AuswertungDaten& d) {
    AuswertungErgebnis ergebnis;
    if (!bereit_) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;
    const ImVec2 groesse = ImGui::GetIO().DisplaySize;

    // Die Bewegung (Balken füllen sich) beginnt neu, sobald die Auswertung nach einer Pause wieder erscheint.
    const int bildNr = ImGui::GetFrameCount();
    if (bildNr - auswertungBildZuletzt_ > 2) {
        auswertungStart_ = ImGui::GetTime();
        auswertungLevel_.fill(-1);
    }
    auswertungBildZuletzt_ = bildNr;
    const float seit = static_cast<float>(ImGui::GetTime() - auswertungStart_);

    const float breite = std::min(1500.0f * m, 0.94f * groesse.x);
    ImGui::SetNextWindowPos(ImVec2(0.5f * groesse.x, 0.5f * groesse.y), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(breite, 0.0f), ImVec2(breite, 0.96f * groesse.y));
    ImGui::SetNextWindowBgAlpha(0.95f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26.0f * m, 20.0f * m));
    ImGui::Begin("Auswertung", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    ImDrawList* zl = ImGui::GetWindowDrawList();
    {
        // Akzentkante oben über die ganze Breite.
        const ImVec2 a = ImGui::GetWindowPos();
        zl->AddRectFilled(a, ImVec2(a.x + ImGui::GetWindowWidth(), a.y + std::max(3.0f, std::round(4.0f * m))), stilFarbe(s.akzent));
    }

    const bool hatFortschritt = d.werte && d.vorher && d.nachher && d.werte->fortschritt.geladen;
    const bool bestwelle = hatFortschritt && d.welle > 0 && d.welle > d.vorher->statistik.besteWelle;
    stilUeberschrift(T("auswertung.titel", "RUNDE VORBEI"), 1.7f, true);
    if (d.hardcore) {
        const ImVec2 wp = ImGui::GetWindowPos();
        const float g = s.schrift * 0.96f;
        const float sh = std::round(20.0f * m);
        const char* hcText = T("hardcore.auswertung_bonus", "Hardcore-Bonus (+200 % XP)");
        const ImVec2 ts = fett()->CalcTextSizeA(g, 10000.0f, 0.0f, hcText);
        const float bx = wp.x + 26.0f * m + fett()->CalcTextSizeA(s.schrift * 1.7f, 10000.0f, 0.0f, T("auswertung.titel", "RUNDE VORBEI")).x + 22.0f * m;
        const float by = wp.y + 24.0f * m;
        const float bh = std::round(32.0f * m);
        const float bw = sh + ts.x + 26.0f * m;
        zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(150, 28, 22, 225), 3.0f * m);
        zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::round(4.0f * m), by + bh), IM_COL32(245, 78, 62, 255));
        menueSymbolBei(zl, "hardcore", bx + 10.0f * m, by + 0.5f * (bh - sh), sh, IM_COL32(255, 220, 210, 255));
        zl->AddText(fett(), g, ImVec2(bx + 16.0f * m + sh, by + 0.5f * (bh - g)), IM_COL32(255, 236, 228, 255), hcText);
    }
    if (bestwelle) {
        // „Neue Bestwelle!“ rechts neben der Überschrift: Pokal und Text in der Akzentfarbe, pulsiert leicht.
        const float puls = 0.82f + 0.18f * std::sin(seit * 5.0f);
        const std::string text = T("auswertung.neue_bestwelle", "Neue Bestwelle!");
        const float g = s.schrift * 1.3f;
        const ImVec2 ts = fett()->CalcTextSizeA(g, 10000.0f, 0.0f, text.c_str());
        const ImVec2 wp = ImGui::GetWindowPos();
        const float x = wp.x + ImGui::GetWindowWidth() - 26.0f * m - ts.x;
        const float y = wp.y + 26.0f * m;
        menueSymbolBei(zl, "pokal", x - 1.5f * g, y - 0.1f * g, 1.2f * g, stilFarbe(s.akzent, puls));
        zl->AddText(fett(), g, ImVec2(x, y), stilFarbe(s.akzentHell, puls), text.c_str());
    }

    const float spaltenLuecke = 26.0f * m;
    const float inhalt = ImGui::GetContentRegionAvail().x;
    const float linksB = hatFortschritt ? std::floor(0.52f * (inhalt - spaltenLuecke)) : inhalt;
    const float rechtsB = inhalt - linksB - spaltenLuecke;

    // ===================== links: Kennzahlen, Medaillen, Highlights =====================
    ImGui::BeginGroup();
    {
        const int minuten = static_cast<int>(d.zeit) / 60, sekunden = static_cast<int>(d.zeit) % 60;
        const float treffsicherheit = d.schuesse > 0 ? 100.0f * static_cast<float>(d.treffer) / static_cast<float>(d.schuesse) : 0.0f;
        const float luecke = 8.0f * m;
        const int proZeile = 4;
        const float kb = std::floor((linksB - luecke * static_cast<float>(proZeile - 1)) / static_cast<float>(proZeile));
        const float kh = std::round(112.0f * m);
        char zeit[24];
        std::snprintf(zeit, sizeof zeit, "%d:%02d", minuten, sekunden);
        char treffer[24];
        std::snprintf(treffer, sizeof treffer, "%.0f %%", static_cast<double>(treffsicherheit));
        const ImU32 hell = stilFarbe(s.text);
        const ImU32 akz = stilFarbe(s.akzent);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(luecke, luecke));
        menueKachel("welle", std::to_string(d.welle), T("auswertung.welle_erreicht", "Welle erreicht"), kb, kh, akz, bestwelle);
        ImGui::SameLine();
        menueKachel("uhr", zeit, T("auswertung.zeit", "Zeit"), kb, kh, hell);
        ImGui::SameLine();
        menueKachel("kill", std::to_string(d.kills), T("auswertung.kills", "Kills"), kb, kh, hell);
        ImGui::SameLine();
        menueKachel("kopfschuss", std::to_string(d.kopfschuesse), T("auswertung.kopfschuesse", "Kopfschüsse"), kb, kh, akz);
        menueKachel("ziel", treffer, T("auswertung.treffsicherheit", "Treffsicherheit"), kb, kh, hell);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Tf("auswertung.treffer_tip", "{0} von {1} Schuss haben getroffen",
                                       {std::to_string(d.treffer), std::to_string(d.schuesse)})
                                        .c_str());
        }
        ImGui::SameLine();
        menueKachel("serie", std::to_string(d.besteSerie), T("auswertung.laengste_serie", "Längste Serie"), kb, kh, hell);
        ImGui::SameLine();
        menueKachel("explosion", tausender(d.schaden), T("auswertung.schaden", "Schaden"), kb, kh, hell);
        ImGui::SameLine();
        menueKachel("xp", tausender(d.xp), T("auswertung.xp", "XP"), kb, kh, IM_COL32(150, 205, 255, 255));
        ImGui::PopStyleVar();

        // Medaillen dieser Runde: Abzeichen mit Zähler, der Name steht beim Überfahren.
        int medaillenArten = 0;
        for (int i = 0; i < MEDAILLEN_ANZAHL; ++i) medaillenArten += d.medaillen[static_cast<std::size_t>(i)] > 0 ? 1 : 0;
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        stilFett(T("auswertung.medaillen", "MEDAILLEN"), 0.9f, &s.blass);
        if (medaillenArten == 0) {
            ImGui::TextDisabled("%s", T("auswertung.keine_medaillen", "Keine in dieser Runde."));
        } else {
            // Die Medaillen bleiben in der linken Spalte (rechts steht der Fortschritt) und brechen dort um. Bei sehr
            // vielen Arten (33 Medaillen seit Protokoll v16) werden sie schrittweise kleiner (bis 75 %), damit es möglichst bei
            // zwei Zeilen bleibt; erst darüber kommt eine dritte Zeile dazu.
            float klein = 1.0f;
            int proZeile = 1;
            for (;; klein -= 0.05f) {
                proZeile = std::max(1, static_cast<int>((linksB + 6.0f * m) / ((2.0f * 25.0f + 46.0f) * m * klein)));
                if (medaillenArten <= 2 * proZeile || klein <= 0.75f) break; // kleiner wird der Zähler unleserlich
            }
            const float r = 25.0f * m * klein;
            const float schritt = 2.0f * r + 46.0f * m * klein;
            const float zeilenHoehe = 2.0f * r + 8.0f * m;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            int n = 0;
            for (int i = 0; i < MEDAILLEN_ANZAHL; ++i) {
                const int anzahl = d.medaillen[static_cast<std::size_t>(i)];
                if (anzahl <= 0) continue;
                const Medaille md = static_cast<Medaille>(i);
                // Jede Medaille erscheint kurz nach der vorigen (kleines Aufspringen).
                const float t = seit - 0.25f - 0.12f * static_cast<float>(n);
                const float pop = 1.0f + 0.5f * (1.0f - sanft(t / 0.2f));
                const float deck = sanft(t / 0.1f);
                const int spalte = n % proZeile;
                const int zeile = n / proZeile;
                const float mx = p.x + r + static_cast<float>(spalte) * schritt;
                const float my = p.y + r + 2.0f * m + static_cast<float>(zeile) * zeilenHoehe;
                menueAbzeichen(zl, md, mx, my, r * pop, false, deck);
                const std::string mal = "×" + std::to_string(anzahl);
                zl->AddText(fett(), s.schrift * 1.05f * klein, ImVec2(mx + r + 7.0f * m * klein, my - 0.5f * s.schrift * klein),
                            stilFarbe(s.text, deck), mal.c_str());
                ImGui::SetCursorScreenPos(ImVec2(mx - r, my - r));
                ImGui::Dummy(ImVec2(schritt - 6.0f * m, 2.0f * r)); // nur eine Fläche für den Hinweis, kein Knopf
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s (%s)\n%s", Tw(medaillenName(md)), medaillenStufeName(md), medaillenErklaerung(md));
                }
                ++n;
            }
            const int zeilen = std::max(1, (n + proZeile - 1) / proZeile);
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + static_cast<float>(zeilen) * zeilenHoehe));
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
        }

        // Auszeichnungen am Rundenende: 2–4 prägnante Titel-Karten aus den echten Rundenstatistiken (Koop & Solo).
        std::vector<Highlight> karten;
        {
            std::vector<RundenAuszeichnungSpieler> teilnehmer;
            const std::string ichName = d.eigenerName.empty() ? std::string(T("auswertung.du", "Du"))
                                                              : Tf("auswertung.du_klammer", "{0} (Du)", {d.eigenerName});
            teilnehmer.push_back({ichName, d.kills, d.kopfschuesse, d.eigeneWiederbelebungen, d.eigeneVorlagen,
                                  d.eigeneRetterKills, d.eigeneExplosionsKills, d.eigeneSpezialistenKills, d.schaden,
                                  d.eigenerErlittenerSchaden, d.welle});
            if (d.koop) {
                for (const MitspielerZustand& mp : d.team) {
                    if (mp.aktiv) {
                        teilnehmer.push_back({mp.name, mp.kills, mp.kopfschuesse, mp.wiederbelebungen, mp.vorlagen,
                                              mp.retterKills, mp.explosionsKills, mp.spezialistenKills, mp.schaden,
                                              mp.erlittenerSchaden, d.welle});
                    }
                }
            }
            const std::vector<RundenAuszeichnung> auszeichnungen = berechneRundenAuszeichnungen(teilnehmer, d.koop, 4);
            for (const RundenAuszeichnung& a : auszeichnungen) {
                switch (a.art) {
                case RundenAuszeichnungArt::Sanitaeter:
                    karten.push_back({"aufheben", T("auswertung.aw_sanitaeter", "Sanitäter"),
                                      Tf("auswertung.aw_sanitaeter_wert", "{0}: {1}× aufgehoben",
                                         {a.spielerName, std::to_string(a.wert)})});
                    break;
                case RundenAuszeichnungArt::Teamplayer:
                    karten.push_back({"menue_koop", T("auswertung.aw_teamplayer", "Teamplayer"),
                                      a.nebenWert > 0
                                          ? Tf("auswertung.aw_teamplayer_wert_retter", "{0}: {1} Vorl. · {2} Retter",
                                               {a.spielerName, std::to_string(a.wert), std::to_string(a.nebenWert)})
                                          : Tf("auswertung.aw_teamplayer_wert", "{0}: {1} Vorlagen",
                                               {a.spielerName, std::to_string(a.wert)})});
                    break;
                case RundenAuszeichnungArt::Kopfjaeger:
                    karten.push_back({"kopfschuss", T("auswertung.aw_kopfjaeger", "Kopfjäger"),
                                      d.koop ? Tf("auswertung.aw_kopfjaeger_wert", "{0}: {1} Kopfschüsse",
                                                  {a.spielerName, std::to_string(a.wert)})
                                             : Tf("auswertung.aw_kopfjaeger_solo", "{0} Kopfschüsse",
                                                  {std::to_string(a.wert)})});
                    break;
                case RundenAuszeichnungArt::Sprengmeister:
                    karten.push_back({"granate_splitter", T("auswertung.aw_sprengmeister", "Sprengmeister"),
                                      d.koop ? Tf("auswertung.aw_sprengmeister_wert", "{0}: {1} Explosions-Kills",
                                                  {a.spielerName, std::to_string(a.wert)})
                                             : Tf("auswertung.aw_sprengmeister_solo", "{0} Explosions-Kills",
                                                  {std::to_string(a.wert)})});
                    break;
                case RundenAuszeichnungArt::SpezialistenJaeger:
                    karten.push_back({"gegner_gepanzert", T("auswertung.aw_spezialisten", "Spezialisten-Jäger"),
                                      d.koop ? Tf("auswertung.aw_spezialisten_wert", "{0}: {1} Spezialisten",
                                                  {a.spielerName, std::to_string(a.wert)})
                                             : Tf("auswertung.aw_spezialisten_solo", "{0} Spezialisten",
                                                  {std::to_string(a.wert)})});
                    break;
                case RundenAuszeichnungArt::Unkaputtbar:
                    karten.push_back({"platte", T("auswertung.aw_unkaputtbar", "Unkaputtbar"),
                                      d.koop ? Tf("auswertung.aw_unkaputtbar_wert", "{0}: nur {1} Schaden erlitten",
                                                  {a.spielerName, tausender(a.wert)})
                                             : Tf("auswertung.aw_unkaputtbar_solo", "Nur {0} Schaden erlitten",
                                                  {tausender(a.wert)})});
                    break;
                case RundenAuszeichnungArt::SchadenSpitzenreiter:
                    karten.push_back({"explosion", T("auswertung.aw_schaden", "Schaden-Spitzenreiter"),
                                      d.koop ? Tf("auswertung.aw_schaden_wert", "{0}: {1} Schaden",
                                                  {a.spielerName, tausender(a.wert)})
                                             : Tf("auswertung.aw_schaden_solo", "{0} Schaden", {tausender(a.wert)})});
                    break;
                }
            }
        }
        // Klassische Solo-Highlights ergänzen, falls weniger als 3 Karten vorhanden sind.
        if (karten.size() < 3 && d.laengsterTreffer >= 1.0f) {
            karten.push_back({"medaille_weitschuss", T("auswertung.hl_weitschuss", "Längster Treffer"),
                              std::to_string(static_cast<int>(std::lround(d.laengsterTreffer))) + " m"});
        }
        if (karten.size() < 3 && d.kills >= 4 && d.kopfschuesse * 4 >= d.kills) {
            const int prozent = static_cast<int>(std::lround(100.0f * static_cast<float>(d.kopfschuesse) / static_cast<float>(d.kills)));
            karten.push_back({"kopfschuss", T("auswertung.hl_scharfschuetze", "Scharfschütze"),
                              Tf("auswertung.hl_scharfschuetze_wert", "{0} % Kopfschüsse", {std::to_string(prozent)})});
        }
        if (karten.size() < 3 && d.schuesse >= 20 && treffsicherheit >= 50.0f) {
            karten.push_back({"ziel", T("auswertung.hl_ruhige_hand", "Ruhige Hand"),
                              Tf("auswertung.hl_ruhige_hand_wert", "{0} % Treffer", {std::to_string(static_cast<int>(std::lround(treffsicherheit)))})});
        }
        if (karten.size() < 3 && d.besteSerie >= 3) {
            karten.push_back({"serie", T("auswertung.hl_serie", "Serie"),
                              Tf("auswertung.hl_serie_wert", "{0} Kills in Folge", {std::to_string(d.besteSerie)})});
        }
        if (karten.size() < 3 && d.kills > 0 && d.zeit > 30.0f) {
            karten.push_back({"uhr", T("auswertung.hl_tempo", "Tempo"),
                              Tf("auswertung.hl_tempo_wert", "{0} Kills pro Minute", {zahlText(static_cast<float>(d.kills) / (d.zeit / 60.0f), 1)})});
        }
        if (!karten.empty()) {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
            stilFett(T("auswertung.auszeichnungen", "AUSZEICHNUNGEN"), 0.9f, &s.blass);
            const std::size_t zeigen = std::min<std::size_t>(karten.size(), 4);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(luecke, luecke));
            if (zeigen == 4) {
                const float hb = std::floor((linksB - luecke) / 2.0f);
                const float hh = std::round(60.0f * m);
                for (std::size_t i = 0; i < 4; ++i) {
                    if (i % 2 == 1) ImGui::SameLine();
                    highlightKarte(karten[i].symbol, karten[i].titel, karten[i].wert, hb, hh);
                }
            } else {
                const int spalten = std::max(2, static_cast<int>(zeigen));
                const float hb = std::floor((linksB - luecke * static_cast<float>(spalten - 1)) / static_cast<float>(spalten));
                const float hh = std::round(68.0f * m);
                for (std::size_t i = 0; i < zeigen; ++i) {
                    if (i > 0) ImGui::SameLine();
                    highlightKarte(karten[i].symbol, karten[i].titel, karten[i].wert, hb, hh);
                }
            }
            ImGui::PopStyleVar();
        }

        if (d.koop) {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
            stilFett(T("auswertung.team", "TEAM"), 0.9f, &s.blass);
            int teamZeilen = 1;
            for (const MitspielerZustand& mp : d.team) teamZeilen += mp.aktiv ? 1 : 0;
            const bool scrollen = teamZeilen > 4;
            const ImGuiTableFlags tabFlags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp |
                                             (scrollen ? (ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg) : 0);
            const ImVec2 tabGroesse(linksB, scrollen ? std::min(static_cast<float>(teamZeilen) * 28.0f * m + 34.0f * m, 185.0f * m) : 0.0f);
            if (ImGui::BeginTable("koop_team", 6, tabFlags, tabGroesse)) {
                ImGui::TableSetupColumn(T("auswertung.spalte_spieler", "Spieler"), ImGuiTableColumnFlags_WidthStretch, 2.0f);
                ImGui::TableSetupColumn(T("auswertung.kills", "Kills"), ImGuiTableColumnFlags_WidthStretch, 0.7f);
                ImGui::TableSetupColumn(T("auswertung.spalte_vorlagen", "Vorlagen"), ImGuiTableColumnFlags_WidthStretch, 0.9f);
                ImGui::TableSetupColumn(T("auswertung.kopfschuesse", "Kopfschüsse"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(T("auswertung.spalte_aufgehoben", "Aufgehoben"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(T("auswertung.schaden", "Schaden"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableHeadersRow();
                auto zeile = [&](const std::string& name, int kills, int vorlagen, int kopf, int revives, int schaden, bool ich,
                                 const Aussehen& profil) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    // Spieler-Profil (v15): kleines Profilbild vor dem Namen.
                    if (d.werte) {
                        const float bg = ImGui::GetTextLineHeight();
                        const ImVec2 bp = ImGui::GetCursorScreenPos();
                        menueProfilBild(ImGui::GetWindowDrawList(), *d.werte, profil.bild, bp.x, bp.y, bg);
                        ImGui::Dummy(ImVec2(bg, bg));
                        ImGui::SameLine(0.0f, 6.0f * m);
                    }
                    if (ich) ImGui::TextColored(s.akzentHell, "%s", name.c_str());
                    else ImGui::TextUnformatted(name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", kills);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", vorlagen);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", kopf);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", revives);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(tausender(schaden).c_str());
                };
                zeile(Tf("auswertung.du_klammer", "{0} (Du)", {d.eigenerName.empty() ? std::string(T("auswertung.du", "Du")) : d.eigenerName}),
                      d.kills, d.eigeneVorlagen, d.kopfschuesse, d.eigeneWiederbelebungen, d.schaden, true, d.eigenesProfil);
                for (const MitspielerZustand& mp : d.team) {
                    if (!mp.aktiv) continue;
                    const Aussehen profil = mp.platz >= 0 && mp.platz < MAX_KOOP_SPIELER ? d.teamProfil[static_cast<std::size_t>(mp.platz)]
                                                                                    : Aussehen{};
                    zeile(mp.name, mp.kills, mp.vorlagen, mp.kopfschuesse, mp.wiederbelebungen, mp.schaden, false, profil);
                }
                ImGui::EndTable();
            }
        }
    }
    ImGui::EndGroup();

    // ===================== rechts: Fortschritt, Neues, „Fast geschafft!“ =====================
    if (hatFortschritt) {
        ImGui::SameLine(0.0f, spaltenLuecke);
        ImGui::BeginGroup();
        const FortschrittWerte& fw = d.werte->fortschritt;
        stilFett(T("auswertung.fortschritt", "FORTSCHRITT"), 0.9f, &s.blass);
        // Die Balken füllen sich sichtbar: Die XP laufen in 1,6 s vom Stand vor der Runde zum Stand danach.
        const float lauf = sanft((seit - 0.35f) / 1.6f);
        int zeilenNr = 0;
        auto zeile = [&](const char* symbol, const std::string& name, bool waffe, int xpVor, int xpNach) {
            const int dazu = xpNach - xpVor;
            const int xpJetzt = xpVor + static_cast<int>(std::lround(static_cast<float>(dazu) * lauf));
            const LevelStand vor = waffe ? waffenLevel(fw, xpVor) : spielerLevel(fw, xpVor);
            const LevelStand jetzt = waffe ? waffenLevel(fw, xpJetzt) : spielerLevel(fw, xpJetzt);
            const LevelStand nach = waffe ? waffenLevel(fw, xpNach) : spielerLevel(fw, xpNach);
            // Levelaufstieg im laufenden Balken: Ton (einmal je Level) und kurzes Aufleuchten.
            int& gezeigt = auswertungLevel_[static_cast<std::size_t>(std::min(zeilenNr, static_cast<int>(auswertungLevel_.size()) - 1))];
            if (gezeigt < 0) gezeigt = vor.level;
            if (jetzt.level > gezeigt) {
                gezeigt = jetzt.level;
                ergebnis.levelTon = true;
                auswertungAufstieg_[static_cast<std::size_t>(std::min(zeilenNr, static_cast<int>(auswertungAufstieg_.size()) - 1))] = ImGui::GetTime();
            }
            const float seitAufstieg = static_cast<float>(
                ImGui::GetTime() - auswertungAufstieg_[static_cast<std::size_t>(std::min(zeilenNr, static_cast<int>(auswertungAufstieg_.size()) - 1))]);
            const float blitz = nach.level > vor.level ? 1.0f - sanft(seitAufstieg / 0.9f) : 0.0f;

            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float zh = std::round(46.0f * m);
            const float sh = waffe ? std::round(18.0f * m) : std::round(24.0f * m);
            const float symbolB = std::round(66.0f * m);
            menueSymbolBei(zl, symbol, p.x + (waffe ? 0.0f : 0.5f * (symbolB - sh) - 12.0f * m), p.y + 0.5f * (zh - sh) - 6.0f * m, sh,
                           stilFarbe(waffe ? s.text : s.akzent));
            const float x = p.x + symbolB;
            std::string titel = name + "  ·  " + Tf("allgemein.level_lang", "Level {0}", {std::to_string(jetzt.level)});
            zl->AddText(fett(), s.schrift, ImVec2(x, p.y), stilFarbe(blitz > 0.02f ? s.akzentHell : s.text), titel.c_str());
            if (nach.level > vor.level) {
                const std::string auf = "  " + Tf("allgemein.level_gross", "LEVEL {0}", {std::to_string(nach.level)}) + "!";
                const ImVec2 tb = fett()->CalcTextSizeA(s.schrift, 10000.0f, 0.0f, titel.c_str());
                if (jetzt.level == nach.level) zl->AddText(fett(), s.schrift, ImVec2(x + tb.x, p.y), stilFarbe(s.akzent, 0.55f + 0.45f * blitz), auf.c_str());
            }
            const std::string plus = "+" + tausender(dazu) + " XP";
            const ImVec2 pb = fett()->CalcTextSizeA(s.schrift, 10000.0f, 0.0f, plus.c_str());
            zl->AddText(fett(), s.schrift, ImVec2(p.x + rechtsB - pb.x, p.y), IM_COL32(150, 205, 255, 255), plus.c_str());
            const float by = p.y + s.schrift + 7.0f * m, bh = std::round(9.0f * m);
            const float bb = rechtsB - symbolB;
            menueBalken(zl, ImVec2(x, by), bb, bh, levelAnteil(jetzt), stilFarbe(blitz > 0.02f ? s.akzentHell : s.akzent));
            if (blitz > 0.02f) zl->AddRect(ImVec2(x - 2.0f, by - 2.0f), ImVec2(x + bb + 2.0f, by + bh + 2.0f), stilFarbe(s.akzentHell, blitz), 2.0f, 0, 2.0f);
            ImGui::Dummy(ImVec2(rechtsB, zh));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", levelText(nach).c_str());
            ++zeilenNr;
        };
        zeile("menue_fortschritt", T("auswertung.spieler", "Spieler"), false, d.vorher->spielerXp, d.nachher->spielerXp);
        for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
            const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
            if (d.nachher->waffe(klasse).xp - d.vorher->waffe(klasse).xp <= 0) continue;
            zeile(waffenSymbolName(klasse), Tw(d.werte->grundwaffe(klasse).name), true, d.vorher->waffe(klasse).xp, d.nachher->waffe(klasse).xp);
        }

        if (!d.meldungen.empty()) {
            ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
            stilFett(T("auswertung.neu_in_runde", "NEU IN DIESER RUNDE"), 0.9f, &s.blass);
            const std::size_t zeigen = std::min<std::size_t>(d.meldungen.size(), 5);
            for (std::size_t i = 0; i < zeigen; ++i) {
                menueSymbol("haken", 0.8f * s.schrift, stilFarbe(s.gut));
                ImGui::SameLine(0.0f, 8.0f * m);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + rechtsB - 30.0f * m);
                ImGui::TextUnformatted(Tw(d.meldungen[i]).c_str());
                ImGui::PopTextWrapPos();
            }
            if (d.meldungen.size() > zeigen) {
                ImGui::TextDisabled("%s", Tf("auswertung.und_weitere", "… und {0} weitere",
                                             {std::to_string(static_cast<int>(d.meldungen.size() - zeigen))})
                                              .c_str());
            }
        }

        // „Fast geschafft!“: das Ziel, dem der Spieler am nächsten ist (und das zweitnächste), mit Balken.
        if (!d.ziele.empty()) {
            ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
            const std::size_t zeigen = std::min<std::size_t>(d.ziele.size(), 2);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float zeileH = std::round(44.0f * m);
            const float kastenH = std::round(40.0f * m) + static_cast<float>(zeigen) * zeileH + 8.0f * m;
            stilTafel(zl, p, ImVec2(p.x + rechtsB, p.y + kastenH), 0.98f, true);
            zl->AddText(fett(), s.schrift * 1.15f, ImVec2(p.x + 18.0f * m, p.y + 9.0f * m), stilFarbe(s.akzentHell),
                        T("auswertung.fast_geschafft", "Fast geschafft!"));
            for (std::size_t i = 0; i < zeigen; ++i) {
                const NaechstesZiel& z = d.ziele[i];
                const float y = p.y + 40.0f * m + static_cast<float>(i) * zeileH;
                const char* symbol = z.art == NaechstesZiel::Art::SpielerLevel ? "menue_fortschritt"
                                     : z.art == NaechstesZiel::Art::WaffenLevel ? "xp"
                                     : z.art == NaechstesZiel::Art::Tarnmuster ? "slot_kosmetik"
                                                                                : "aufgabe";
                menueSymbolBei(zl, symbol, p.x + 18.0f * m, y + 2.0f * m, std::round(22.0f * m), stilFarbe(s.akzent));
                zl->PushClipRect(ImVec2(p.x + 50.0f * m, y - 2.0f * m), ImVec2(p.x + rechtsB - 12.0f * m, y + zeileH), true);
                zl->AddText(normal(), s.schrift * 0.95f, ImVec2(p.x + 50.0f * m, y), stilFarbe(s.text), Tw(z.text).c_str());
                zl->PopClipRect();
                menueBalken(zl, ImVec2(p.x + 50.0f * m, y + s.schrift + 5.0f * m), rechtsB - 68.0f * m, std::round(6.0f * m),
                            z.anteil * sanft((seit - 0.5f) / 1.0f), stilFarbe(s.akzent));
            }
            ImGui::Dummy(ImVec2(rechtsB, kastenH));
        }
        ImGui::EndGroup();
    }

    // ===================== Knöpfe =====================
    ImGui::Dummy(ImVec2(0.0f, 10.0f * m));
    const ImVec2 knopf(std::round(210.0f * m), std::round(46.0f * m));
    if (d.koop) {
        if (stilKnopf(T("auswertung.zurueck_lobby", "Zurück zur Lobby"), knopf, true)) ergebnis.zurueckZurLobby = true;
    } else {
        if (stilKnopf(T("auswertung.nochmal", "Nochmal"), knopf, true)) ergebnis.nochmal = true;
        ImGui::SameLine(0.0f, 12.0f * m);
        if (stilKnopf(T("auswertung.werkbank", "Werkbank"), knopf)) ergebnis.werkbank = true;
    }
    ImGui::SameLine(0.0f, 12.0f * m);
    if (stilKnopf(d.zumHauptmenue ? T("auswertung.hauptmenue", "Hauptmenü") : T("allgemein.beenden", "Beenden"), knopf)) {
        ergebnis.beenden = true;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return ergebnis;
}

} // namespace milly
