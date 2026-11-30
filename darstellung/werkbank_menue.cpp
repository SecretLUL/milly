// Werkbank (Taste B): Routing der 4 Ansichten, gemeinsame Kopfzeile, Zeichen-Bausteine und Statistik-Helfer.
//   Ansicht 1: Loadout-Hauptmenü   (darstellung/werkbank_loadout.cpp)
//   Ansicht 2: Waffen-Wechsler     (darstellung/werkbank_wechsler.cpp)
//   Ansicht 3: Waffen-Umbau        (darstellung/werkbank_umbau.cpp)
//   Ansicht 4: Skins & Anhänger    (darstellung/werkbank_skins.cpp)
#include "darstellung/werkbank_intern.h"
#include "darstellung/szenenbild.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly {

namespace werkbank {

// --- Kontext-Helfer --------------------------------------------------------------------------

bool WerkbankKontext::teilIstFrei(WaffenKlasse k, const std::string& id) const {
    return !fortschritt || teilFrei(werte, *fortschritt, k, id);
}

std::string WerkbankKontext::teilSperrGrund(WaffenKlasse k, const std::string& id) const {
    return fortschritt ? sperrGrund(werte, *fortschritt, k, id) : std::string();
}

bool WerkbankKontext::waffeIstFrei(WaffenKlasse k) const {
    return !fortschritt || waffeFrei(werte, *fortschritt, k);
}

bool WerkbankKontext::istNeuEintrag(const std::string& schluessel) const {
    return fortschritt && istNeu(*fortschritt, schluessel);
}

void WerkbankKontext::markiereGesehen(const std::string& schluessel) const {
    if (istNeuEintrag(schluessel) &&
        std::find(ergebnis.gesehen.begin(), ergebnis.gesehen.end(), schluessel) == ergebnis.gesehen.end()) {
        ergebnis.gesehen.push_back(schluessel);
    }
}

void WerkbankKontext::merkeOrt(const std::string& name) const {
    if (!daten.merkeOrte) return;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    daten.orte.push_back({name, 0.5f * (a.x + b.x), 0.5f * (a.y + b.y)});
}

void WerkbankKontext::merkeOrtPunkt(const std::string& name, float x, float y) const {
    if (!daten.merkeOrte) return;
    daten.orte.push_back({name, x, y});
}

// --- Schriften & Fach-Helfer -----------------------------------------------------------------

ImFont* schriftFett() {
    return stil().fett ? stil().fett : ImGui::GetFont();
}

ImFont* schriftNormal() {
    return stil().normal ? stil().normal : ImGui::GetFont();
}

std::string slotSymbol(Slot s) {
    if (s == Slot::UmbauKit) return "slot_umbau";
    return std::string("slot_") + slotKennung(s);
}

const char* kategorieKurzText(WaffenKategorie kat) {
    switch (kat) {
    case WaffenKategorie::Sturmgewehre: return T("werkbank.kat_kurz_ar", kategorieKurzName(kat));
    case WaffenKategorie::Maschinenpistolen: return T("werkbank.kat_kurz_smg", kategorieKurzName(kat));
    case WaffenKategorie::Schrotflinten: return T("werkbank.kat_kurz_schrot", kategorieKurzName(kat));
    case WaffenKategorie::Dmr: return T("werkbank.kat_kurz_dmr", kategorieKurzName(kat));
    case WaffenKategorie::Scharfschuetzengewehre: return T("werkbank.kat_kurz_sniper", kategorieKurzName(kat));
    case WaffenKategorie::Lmgs: return T("werkbank.kat_kurz_lmg", kategorieKurzName(kat));
    case WaffenKategorie::Pistolen: return T("werkbank.kat_kurz_pistole", kategorieKurzName(kat));
    case WaffenKategorie::Spezialwaffen: return T("werkbank.kat_kurz_spezial", kategorieKurzName(kat));
    }
    return kategorieKurzName(kat);
}

std::vector<Wirkung> wirkungenVon(const AttachmentWerte& a) {
    std::vector<Wirkung> liste;
    auto prozent = [&](const char* symbol, const char* name, float wert, bool mehrIstBesser) {
        if (wert == 0.0f) return;
        char kurz[32], text[96];
        std::snprintf(kurz, sizeof kurz, "%+.0f %%", static_cast<double>(wert * 100.0f));
        std::snprintf(text, sizeof text, "%s %+.0f %%", name, static_cast<double>(wert * 100.0f));
        liste.push_back({symbol, kurz, text, (wert > 0.0f) == mehrIstBesser ? 1 : -1});
    };
    auto vorteil = [&](const std::string& text) { liste.push_back({nullptr, {}, text, 1}); };

    if (a.optik == OptikArt::Rotpunkt) vorteil(T("werkbank.wirkung_rotpunkt", "Leuchtpunkt, freies Sichtbild"));
    if (a.optik == OptikArt::Holo) vorteil(T("werkbank.wirkung_holo", "Kreis mit Punkt"));
    if (a.optik == OptikArt::Waermebild) vorteil(T("werkbank.wirkung_waermebild", "Wärmebild: Gegner leuchten hell"));
    if (a.zoom > 0.0f) {
        liste.push_back({"wert_zoom", zahlText(a.zoom, 1) + "x", Tf("werkbank.wirkung_zoom", "Zoom {0}x", {zahlText(a.zoom, 1)}), 1});
    }
    if (a.unterlauf == UnterlaufArt::Granatwerfer) vorteil(T("werkbank.wirkung_granatwerfer", "Zweite Waffe: Granatwerfer"));
    if (a.unterlauf == UnterlaufArt::Schrotflinte) vorteil(T("werkbank.wirkung_schrot", "Zweite Waffe: Schrot"));
    if (a.schalldaempfer) vorteil(T("werkbank.wirkung_schalldaempfer", "Gedämpfter Schuss"));
    if (a.feuermodi) vorteil(T("werkbank.wirkung_feuermodi", "Feuermodi wählbar"));
    if (a.ohnePumpe) vorteil(T("werkbank.wirkung_ohne_pumpe", "Kein Pumpen: schießt so schnell du klickst"));
    if (a.keinEinzelnNachladen) vorteil(T("werkbank.wirkung_schnelllader", "Lädt die ganze Trommel auf einmal"));
    if (a.kugeln == 1) vorteil(T("werkbank.wirkung_slug", "Eine Kugel statt Schrot: trifft weit und genau"));
    if (a.schnellePatronen > 0 && a.schnellesNachladen < 0.0f) {
        vorteil(Tf("werkbank.wirkung_schnelle_patronen", "Die ersten {0} Patronen {1} % schneller",
                   {std::to_string(a.schnellePatronen), zahlText(-a.schnellesNachladen * 100.0f, 0)}));
    }
    if (a.laser) vorteil(T("werkbank.wirkung_laser", "Laserstrahl"));
    if (a.lampe) vorteil(T("werkbank.wirkung_lampe", "Lichtkegel nach vorn"));
    if (a.leuchtspurAus) vorteil(T("werkbank.wirkung_keine_leuchtspur", "Keine Leuchtspur"));
    if (a.hatProjektilWirkung) {
        if (a.projektilWirkung == ProjektilWirkung::Sprengbolzen) {
            vorteil(Tf("werkbank.wirkung_sprengbolzen", "Sprengspitze: klebt und explodiert nach {0} s",
                       {zahlText(a.projektilZuender > 0.0f ? a.projektilZuender : 0.45f, 2)}));
        } else if (a.projektilWirkung == ProjektilWirkung::Blendbolzen) {
            vorteil(T("werkbank.wirkung_blendbolzen", "Blendspitze: blendet Gegner im Umfeld"));
        } else if (a.projektilWirkung == ProjektilWirkung::Rauchbolzen) {
            vorteil(T("werkbank.wirkung_rauchbolzen", "Rauchspitze: zündet eine Rauchwolke"));
        } else if (a.projektilWirkung == ProjektilWirkung::Rakete) {
            vorteil(T("ausruestung.wirkung_rakete", "Panzerbrechende Rakete mit großer Druckwelle"));
        }
    }
    if (a.explosionsRadiusFest > 0.0f) {
        const std::string rm = zahlText(a.explosionsRadiusFest, 1);
        liste.push_back({"explosion", rm + " m", Tf("werkbank.wirkung_explosionsradius_fest", "Explosionsradius {0} m", {rm}), 1});
    }

    prozent("wert_schaden", T("werkbank.wirkung_schaden", "Schaden"), a.schaden, true);
    prozent("gegner_soldat", T("werkbank.wirkung_schaden_ungepanzert", "Schaden gegen Ungepanzerte"), a.schadenUngepanzert, true);
    prozent("platte", T("werkbank.wirkung_schaden_gepanzert", "Schaden gegen Panzerung"), a.schadenGepanzert, true);
    prozent("wert_feuerrate", T("werkbank.wirkung_feuerrate", "Feuerrate"), a.feuerrate, true);
    prozent("wert_feuerrate", T("werkbank.wirkung_feuerrate_stoss", "Feuerrate im Feuerstoß"), a.feuerstossFeuerrate, true);
    prozent("wert_reichweite", T("werkbank.wirkung_reichweite", "Reichweite"), a.reichweite, true);
    prozent("wert_rueckstoss", T("werkbank.wirkung_rueckstoss_hoch", "Rückstoß nach oben"), a.rueckstossHoch, false);
    prozent("wert_rueckstoss_seite", T("werkbank.wirkung_rueckstoss_seite", "Rückstoß zur Seite"), a.rueckstossSeite, false);
    prozent("zweibein", T("werkbank.wirkung_zweibein", "Rückstoß, wenn aufgelegt"), a.zweibeinRueckstoss, false);
    prozent("wert_streuung", T("werkbank.wirkung_hueftstreuung", "Hüftstreuung"), a.streuungHuefte, false);
    prozent("wert_zielzeit", T("werkbank.wirkung_zielstreuung", "Streuung im Visier"), a.streuungZiel, false);
    prozent("wert_zielzeit", T("werkbank.wirkung_zielzeit", "Zielzeit"), a.zielzeit, false);
    prozent("wert_sprint", T("werkbank.wirkung_sprint", "Sprint zu Schuss"), a.sprintZuSchuss, false);
    prozent("wert_tempo", T("werkbank.wirkung_tempo", "Lauftempo"), a.laufTempo, true);
    prozent("wert_tempo", T("werkbank.wirkung_ziel_tempo", "Tempo im Visier"), a.zielTempo, true);
    prozent("wert_sprint", T("werkbank.wirkung_rutsch_tempo", "Rutsch-Tempo"), a.rutschTempo, true);
    prozent("wert_zielzeit", T("werkbank.wirkung_wackeln", "Wackeln im Visier"), a.wackeln, false);
    prozent("wert_nachladen", T("werkbank.wirkung_nachladen", "Nachladezeit"), a.nachladezeit, false);
    if (a.schnellePatronen == 0) prozent("wert_nachladen", T("werkbank.wirkung_doppelmagazin", "Jedes zweite Nachladen"), a.schnellesNachladen, false);
    prozent("wert_streuung", T("werkbank.wirkung_schrotstreuung", "Streuung der Schrotkugeln"), a.schrotStreuung, false);
    prozent("wert_ziehen", T("werkbank.wirkung_ziehen", "Waffe ziehen"), a.ziehen, false);
    prozent("magazin", T("werkbank.wirkung_magazin", "Magazin"), a.magazin, true);
    prozent("wert_lautstaerke", T("werkbank.wirkung_lautstaerke", "Lautstärke"), a.lautstaerke, false);
    prozent("explosion", T("werkbank.wirkung_muendungsfeuer", "Mündungsfeuer"), a.muendungsfeuer, false);
    prozent("explosion", T("werkbank.wirkung_explosionsradius", "Explosionsradius"), a.explosionsRadius, true);
    prozent("wert_reichweite", T("werkbank.wirkung_projektiltempo", "Flugtempo"), a.projektilTempo, true);
    if (a.durchschlag > 0.0f) {
        const std::string cm = zahlText(a.durchschlag * 100.0f, 0);
        liste.push_back({"wert_durchschlag", cm + " cm", Tf("werkbank.wirkung_durchschlag", "Durchschlägt {0} cm Wand", {cm}), 1});
    }
    if (a.durchschlag < 0.0f) liste.push_back({"wert_durchschlag", "0", T("werkbank.wirkung_kein_durchschlag", "Kein Durchschlag"), -1});
    if (a.brandDauer > 0.0f) {
        vorteil(Tf("werkbank.wirkung_brand", "Brennt {0} s nach ({1} Schaden pro Sekunde)",
                   {zahlText(a.brandDauer, 0), zahlText(a.brandSchadenProSekunde, 0)}));
    }
    if (a.gewichtKg != 0.0f) {
        const std::string kurz = std::string(a.gewichtKg > 0.0f ? "+" : "") + zahlText(a.gewichtKg, 2) + " kg";
        liste.push_back({"wert_gewicht", kurz, Tf("werkbank.wirkung_gewicht", "Gewicht {0}", {kurz}), a.gewichtKg < 0.0f ? 1 : -1});
    }
    if (liste.empty()) liste.push_back({nullptr, {}, T("werkbank.wirkung_nur_aussehen", "Nur Aussehen"), 0});
    return liste;
}

const char* kennzahlSymbol(const char* name) {
    struct Paar {
        const char* name;
        const char* symbol;
    };
    static const Paar PAARE[] = {
        {"Schaden", "wert_schaden"},          {"Feuerrate", "wert_feuerrate"},      {"Reichweite", "wert_reichweite"},
        {"Rückstoß hoch", "wert_rueckstoss"}, {"Rückstoß seitlich", "wert_rueckstoss_seite"},
        {"Hüftstreuung", "wert_streuung"},    {"Zielzeit", "wert_zielzeit"},        {"Sprint zu Schuss", "wert_sprint"},
        {"Lauftempo", "wert_tempo"},          {"Tempo im Visier", "wert_tempo"},    {"Rutsch-Tempo", "wert_sprint"},
        {"Nachladezeit", "wert_nachladen"},   {"Magazin", "magazin"},
        {"Lautstärke", "wert_lautstaerke"},   {"Durchschlag", "wert_durchschlag"},  {"Gegen Ungepanzerte", "gegner_soldat"},
        {"Gegen Panzerung", "platte"},        {"Zoom", "wert_zoom"},                {"Ziehen", "wert_ziehen"},
        {"Gewicht", "wert_gewicht"},          {"Explosionsradius", "explosion"},    {"Flugtempo", "wert_reichweite"},
    };
    for (const Paar& p : PAARE) {
        if (std::string(p.name) == name) return p.symbol;
    }
    return "ziel";
}

std::string kurzerSperrStand(const Werte& werte, const Fortschritt* f, WaffenKlasse klasse, const std::string& id) {
    const int abWaffe = teilAbWaffenlevel(werte, klasse, id);
    if (abWaffe > 1) return Tf("allgemein.level_kurz", "Lv {0}", {std::to_string(abWaffe)});
    const int abSpieler = teilAbSpielerlevel(werte, id);
    if (abSpieler > 0) return Tf("allgemein.spielerlevel_kurz", "SLv {0}", {std::to_string(abSpieler)});
    if (!f) return {};
    for (const TarnAufgabe& t : werte.fortschritt.tarnmuster) {
        if (t.teil != id) continue;
        if (t.goldAlle) {
            int stand = 0;
            if (!t.nach.empty()) {
                for (const WaffenFortschritt& wf : f->waffen) {
                    bool alle = true;
                    for (const std::string& req : t.nach) {
                        if (std::find(wf.tarnFrei.begin(), wf.tarnFrei.end(), req) == wf.tarnFrei.end()) {
                            alle = false;
                            break;
                        }
                    }
                    stand += alle ? 1 : 0;
                }
            }
            return std::to_string(stand) + "/" + std::to_string(WAFFEN_ANZAHL);
        }
        const WaffenFortschritt& wf = f->waffe(klasse);
        for (const std::string& vorher : t.nach) {
            if (std::find(wf.tarnFrei.begin(), wf.tarnFrei.end(), vorher) == wf.tarnFrei.end()) return {};
        }
        int stand = 0;
        for (const auto& [tid, n] : wf.tarnStand) {
            if (tid == t.teil) stand = n;
        }
        return tausender(stand) + "/" + tausender(std::max(t.anzahl, 1));
    }
    return {};
}

bool hatNeueTeileFuerWaffe(const WerkbankKontext& ctx, WaffenKlasse klasse) {
    if (!ctx.fortschritt) return false;
    if (ctx.istNeuEintrag(neuSchluesselWaffe(klasse))) return true;
    for (const AttachmentWerte* a : teileFuer(ctx.werte, klasse)) {
        if (ctx.istNeuEintrag(neuSchluessel(klasse, a->id))) return true;
    }
    return false;
}

bool hatNeueTeileFuerSlot(const WerkbankKontext& ctx, WaffenKlasse klasse, Slot slot) {
    if (!ctx.fortschritt) return false;
    for (const AttachmentWerte* a : teileFuer(ctx.werte, klasse)) {
        if (a->slot == slot && ctx.istNeuEintrag(neuSchluessel(klasse, a->id))) return true;
    }
    return false;
}

// --- Gemeinsame UI-Bausteine -----------------------------------------------------------------

void zeichneTafelRahmen(ImDrawList* dl, ImVec2 a, ImVec2 b, float rund, float deckkraft, bool akzent, float randStaerke) {
    const Stil& s = stil();
    const int bgA = static_cast<int>(std::clamp(deckkraft, 0.0f, 1.0f) * 255.0f);
    const ImU32 bg = akzent ? IM_COL32(34, 30, 24, bgA) : IM_COL32(16, 21, 28, bgA);
    dl->AddRectFilled(a, b, bg, rund);
    // Feiner oberer Lichtkanten-Schimmer für Tiefe wie in den Mockups.
    dl->AddLine(ImVec2(a.x + rund, a.y + 0.5f), ImVec2(b.x - rund, a.y + 0.5f),
                akzent ? stilFarbe(s.akzentHell, 0.45f) : IM_COL32(255, 255, 255, 22), 1.0f);
    dl->AddRect(a, b, akzent ? stilFarbe(s.akzent, 0.95f) : KARTE_RAND, rund, 0, randStaerke);
}

void zeichneNeuMarke(ImDrawList* dl, float x, float y, float hoehe) {
    const Stil& s = stil();
    const float b = symbole().breite("neu", 0.62f * hoehe) + 0.5f * hoehe;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + b, y + hoehe), stilFarbe(s.akzent), 0.22f * hoehe);
    menueSymbolBei(dl, "neu", x + 0.25f * hoehe, y + 0.19f * hoehe, 0.62f * hoehe, SCHRIFT_DUNKEL);
}

float neuMarkeBreite(float hoehe) {
    return symbole().breite("neu", 0.62f * hoehe) + 0.5f * hoehe;
}

void zeichneXpBalken(ImDrawList* dl, ImVec2 a, float breite, float hoehe, float anteil) {
    const Stil& s = stil();
    const float rund = 0.5f * hoehe;
    dl->AddRectFilled(a, ImVec2(a.x + breite, a.y + hoehe), IM_COL32(36, 42, 52, 235), rund);
    const float fb = breite * std::clamp(anteil, 0.0f, 1.0f);
    if (fb > 1.0f) {
        dl->AddRectFilled(a, ImVec2(a.x + fb, a.y + hoehe), stilFarbe(s.akzent), rund);
    }
}

bool zeichnePillKnopf(const char* id, const char* text, ImVec2 groesse, bool aktiv, bool betont,
                      bool deaktiviert, const char* symbolLinks, const char* symbolRechts, float schriftFaktor) {
    const Stil& s = stil();
    const float m = s.mass;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + groesse.x, a.y + groesse.y);
    const bool klick = ImGui::InvisibleButton(id, groesse);
    const bool ueber = !deaktiviert && ImGui::IsItemHovered();
    const float t = stilWeich(ImGui::GetItemID(), (aktiv || ueber) ? 1.0f : 0.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rund = std::round(6.0f * m);

    if (betont && !deaktiviert) {
        const ImVec4 c(s.akzent.x + (s.akzentHell.x - s.akzent.x) * (0.30f * t),
                       s.akzent.y + (s.akzentHell.y - s.akzent.y) * (0.30f * t),
                       s.akzent.z + (s.akzentHell.z - s.akzent.z) * (0.30f * t), 1.0f);
        dl->AddRectFilled(a, b, stilFarbe(c), rund);
        dl->AddRect(a, b, stilFarbe(s.akzentHell, 0.55f + 0.45f * t), rund, 0, 1.0f);
    } else if (aktiv && !deaktiviert) {
        dl->AddRectFilled(a, b, stilFarbe(s.akzent, 0.96f), rund);
        dl->AddRect(a, b, stilFarbe(s.akzentHell, 0.85f), rund, 0, 1.0f);
    } else {
        const float bgA = deaktiviert ? 0.38f : (0.76f + 0.18f * t);
        dl->AddRectFilled(a, b, IM_COL32(24, 30, 39, static_cast<int>(bgA * 255.0f)), rund);
        dl->AddRect(a, b, deaktiviert ? IM_COL32(70, 78, 90, 95) : (ueber ? stilFarbe(s.akzent, 0.90f) : KARTE_RAND),
                    rund, 0, ueber ? std::max(1.2f, 1.4f * m) : 1.0f);
    }

    const ImU32 fg = deaktiviert
                         ? IM_COL32(130, 136, 146, 150)
                         : ((betont || aktiv) ? SCHRIFT_DUNKEL : (ueber ? stilFarbe(s.akzentHell) : HELL));

    const float g = schriftFaktor * s.schrift;
    const float iconH = std::round(0.86f * g);
    const float iconPad = std::round(7.0f * m);
    const float bLinks = symbolLinks ? (symbole().breite(symbolLinks, iconH) + iconPad) : 0.0f;
    const float bRechts = symbolRechts ? (symbole().breite(symbolRechts, iconH) + iconPad) : 0.0f;
    ImVec2 ts = schriftFett()->CalcTextSizeA(g, 10000.0f, 0.0f, text);
    float gesB = bLinks + ts.x + bRechts;
    float effektG = g;
    const float maxB = groesse.x - 14.0f * m;
    if (gesB > maxB && ts.x > 1.0f) {
        const float zielTs = std::max(16.0f, maxB - bLinks - bRechts);
        effektG = g * std::clamp(zielTs / ts.x, 0.68f, 1.0f);
        ts = schriftFett()->CalcTextSizeA(effektG, 10000.0f, 0.0f, text);
        gesB = bLinks + ts.x + bRechts;
    }

    float x = std::round(a.x + 0.5f * (groesse.x - gesB));
    const float my = a.y + 0.5f * groesse.y;
    dl->PushClipRect(ImVec2(a.x + 3.0f, a.y), ImVec2(b.x - 3.0f, b.y), true);
    if (symbolLinks) {
        menueSymbolBei(dl, symbolLinks, x, std::round(my - 0.5f * iconH), iconH, fg);
        x += bLinks;
    }
    dl->AddText(schriftFett(), effektG, ImVec2(std::round(x), std::round(my - 0.5f * ts.y)), fg, text);
    x += ts.x;
    if (symbolRechts) {
        x += iconPad;
        menueSymbolBei(dl, symbolRechts, x, std::round(my - 0.5f * iconH), iconH, fg);
    }
    dl->PopClipRect();
    return klick && !deaktiviert;
}

bool zeichneSymbolKachel(const char* kennung, const char* symbol, ImVec2 groesse, int zustand,
                         float symbolHoehe, const char* unterzeile) {
    const Stil& s = stil();
    const float m = s.mass;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + groesse.x, a.y + groesse.y);
    const bool klick = ImGui::InvisibleButton(kennung, groesse);
    const bool ueber = ImGui::IsItemHovered();
    const float t = stilWeich(ImGui::GetItemID(), ueber && zustand != 2 ? 1.0f : 0.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const bool gewaehlt = zustand == 1;
    const float rund = std::round(8.0f * m);

    if (gewaehlt) {
        const ImU32 fill = IM_COL32(58, 44, 22, 232);
        d->AddRectFilled(a, b, fill, rund);
        d->AddRect(a, b, stilFarbe(s.akzent, 1.0f), rund, 0, std::max(1.8f, 2.0f * m));
    } else {
        const int alpha = zustand == 2 ? 115 : static_cast<int>((0.76f + 0.18f * t) * 255.0f);
        d->AddRectFilled(a, b, IM_COL32(22, 28, 36, alpha), rund);
        d->AddRect(a, b, zustand == 2 ? IM_COL32(62, 70, 82, 110) : (ueber ? stilFarbe(s.akzent, 0.72f) : KARTE_RAND),
                   rund, 0, 1.0f);
    }

    const float unterH = unterzeile ? 0.92f * s.schrift : 0.0f;
    const float my = a.y + 0.5f * (groesse.y - unterH) - (unterzeile ? 1.0f * m : 0.0f);
    const ImVec4 farbe = zustand == 2 ? s.blass : (gewaehlt ? s.text : (ueber ? s.akzentHell : s.text));
    const float deck = zustand == 2 ? 0.42f : (zustand == 3 ? 0.55f : 0.95f);
    const float v = symbole().verhaeltnis(symbol);
    const float sh = std::min(symbolHoehe, (groesse.x - 14.0f * m) / std::max(v, 0.1f));
    menueSymbolMitte(d, symbol, 0.5f * (a.x + b.x), my, sh, stilFarbe(farbe, deck));

    if (unterzeile) {
        float g = 0.76f * s.schrift;
        ImVec2 ts = schriftNormal()->CalcTextSizeA(g, 10000.0f, 0.0f, unterzeile);
        if (ts.x > groesse.x - 8.0f * m && ts.x > 1.0f) {
            g *= std::clamp((groesse.x - 8.0f * m) / ts.x, 0.72f, 1.0f);
            ts = schriftNormal()->CalcTextSizeA(g, 10000.0f, 0.0f, unterzeile);
        }
        d->PushClipRect(ImVec2(a.x + 3.0f, a.y), ImVec2(b.x - 3.0f, b.y), true);
        d->AddText(schriftNormal(), g,
                   ImVec2(std::round(std::max(a.x + 3.0f, 0.5f * (a.x + b.x) - 0.5f * ts.x)), b.y - ts.y - 6.0f * m),
                   stilFarbe(zustand == 2 ? s.blass : (gewaehlt ? s.text : s.blass), zustand == 2 ? 0.5f : 0.95f), unterzeile);
        d->PopClipRect();
    }
    if (zustand == 2) {
        const float lh = 0.78f * s.schrift;
        menueSymbolBei(d, "schloss", b.x - lh - 5.0f * m, a.y + 5.0f * m, lh, stilFarbe(s.blass, 0.8f));
    }
    return klick && zustand != 2;
}

bool zeichneSymbolKnopf(const char* kennung, const char* symbol, float kante, const char* hinweis, bool rot, bool scharf) {
    const Stil& s = stil();
    const float m = s.mass;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool klick = ImGui::InvisibleButton(kennung, ImVec2(kante, kante));
    const bool ueber = ImGui::IsItemHovered();
    const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 b(a.x + kante, a.y + kante);
    const float rund = std::round(6.0f * m);
    if (rot) {
        d->AddRectFilled(a, b, scharf ? stilFarbe(s.schlecht, 0.95f) : IM_COL32(24, 30, 39, 210), rund);
        d->AddRect(a, b, stilFarbe(s.schlecht, scharf ? 1.0f : 0.55f + 0.45f * t), rund);
        menueSymbolMitte(d, symbol, a.x + 0.5f * kante, a.y + 0.5f * kante, 0.54f * kante,
                         scharf ? IM_COL32(255, 255, 255, 255) : stilFarbe(s.schlecht, 0.85f + 0.15f * t));
    } else {
        d->AddRectFilled(a, b, IM_COL32(24, 30, 39, 210), rund);
        d->AddRect(a, b, ueber ? stilFarbe(s.akzent, 0.95f) : KARTE_RAND, rund);
        menueSymbolMitte(d, symbol, a.x + 0.5f * kante, a.y + 0.5f * kante, 0.52f * kante, stilFarbe(ueber ? s.akzentHell : s.text));
    }
    if (ueber && hinweis) ImGui::SetTooltip("%s", hinweis);
    return klick;
}

// --- Gemeinsame Kopfzeile für View 3 (Umbau) und View 4 (Skins & Anhänger) -------------------

float zeichneWaffenHeader(WerkbankKontext& ctx) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const float B = ctx.fensterGroesse.x;
    const float headerH = std::round(68.0f * m);
    const float randX = std::round(28.0f * m);
    const float knopfH = std::round(40.0f * m);
    const float knopfY = std::round(0.5f * (headerH - knopfH));

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(B, headerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBackground;
    if (ImGui::Begin("##werkbank_waffen_header", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(B, headerH),
                                    IM_COL32(10, 14, 20, 232), IM_COL32(10, 14, 20, 232),
                                    IM_COL32(10, 14, 20, 165), IM_COL32(10, 14, 20, 165));
        dl->AddLine(ImVec2(0.0f, headerH - 1.0f), ImVec2(B, headerH - 1.0f), IM_COL32(255, 255, 255, 22), 1.0f);

        // Links: ← LOADOUT + Waffenname · Kategorie · LV N
        const float zurueckB = std::round(136.0f * m);
        ImGui::SetCursorScreenPos(ImVec2(randX, knopfY));
        if (zeichnePillKnopf("##hdr_loadout", T("werkbank.reiter_loadout", "LOADOUT"), ImVec2(zurueckB, knopfH),
                             false, false, false, "pfeil_links", nullptr, 0.88f)) {
            ctx.seite = WerkbankSeite::Loadout;
            ctx.popoverOffen = false;
            ctx.alleWerteOffen = false;
        }
        ctx.merkeOrt("zurueck_loadout");

        const WaffenKlasse k = ctx.waffe;
        const std::string waffenName = ctx.werte.grundwaffe(k).name;
        const char* katKurz = kategorieKurzText(waffenKategorie(k));
        std::string info = waffenName + "  ·  " + katKurz;
        const bool gesperrt = !ctx.waffeIstFrei(k);
        std::string lvText;
        if (!gesperrt && ctx.fortschritt && ctx.werte.fortschritt.geladen) {
            const LevelStand wl = waffenLevel(ctx.werte.fortschritt, ctx.fortschritt->waffe(k).xp);
            lvText = "  ·  LV " + std::to_string(wl.level);
        }
        const float titelG = 1.24f * s.schrift;
        const float tx = randX + zurueckB + 18.0f * m;
        const ImVec2 nameGr = schriftFett()->CalcTextSizeA(titelG, 10000.0f, 0.0f, info.c_str());
        const float ty = std::round(0.5f * (headerH - nameGr.y));
        dl->AddText(schriftFett(), titelG, ImVec2(tx, ty), HELL, info.c_str());
        if (!lvText.empty()) {
            dl->AddText(schriftFett(), titelG, ImVec2(tx + nameGr.x, ty), BLASS, lvText.c_str());
        } else if (gesperrt) {
            const float sh = 0.86f * titelG;
            menueSymbolBei(dl, "schloss", tx + nameGr.x + 10.0f * m, std::round(0.5f * (headerH - sh)), sh, stilFarbe(s.akzent));
        }

        // Mitte: genau 2 Unter-Reiter: UMBAU | SKINS & ANHÄNGER
        const char* tabText[2] = {
            T("werkbank.reiter_umbau", "UMBAU"),
            T("werkbank.reiter_skins_anhaenger", "SKINS & ANHÄNGER"),
        };
        const char* tabOrte[2] = {"reiter_umbau", "reiter_skins"};
        const float tabG = 0.94f * s.schrift;
        const float tabPad = std::round(24.0f * m);
        const float tabGap = std::round(28.0f * m);
        const float b0 = schriftFett()->CalcTextSizeA(tabG, 10000.0f, 0.0f, tabText[0]).x + 2.0f * tabPad;
        const float b1 = schriftFett()->CalcTextSizeA(tabG, 10000.0f, 0.0f, tabText[1]).x + 2.0f * tabPad;
        const float gesTabB = b0 + tabGap + b1;
        float tabX = std::round(0.5f * (B - gesTabB));
        for (int i = 0; i < 2; ++i) {
            const float tb = (i == 0) ? b0 : b1;
            const bool aktiv = (i == 0 && ctx.seite == WerkbankSeite::Umbau) ||
                               (i == 1 && ctx.seite == WerkbankSeite::Skins);
            const ImVec2 pa(tabX, 0.0f);
            const ImVec2 pb(tabX + tb, headerH);
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(8100 + i);
            const bool klick = ImGui::InvisibleButton("##waffen_subtab", ImVec2(tb, headerH));
            ImGui::PopID();
            ctx.merkeOrt(tabOrte[i]);
            const bool ueber = ImGui::IsItemHovered();
            const float t = stilWeich(ImGui::GetItemID(), aktiv ? 1.0f : (ueber ? 0.5f : 0.0f));
            if (klick) {
                ctx.seite = (i == 0) ? WerkbankSeite::Umbau : WerkbankSeite::Skins;
                ctx.popoverOffen = false;
                ctx.alleWerteOffen = false;
                if (i == 1) ctx.aktiverSlot = static_cast<int>(ctx.anhaengerModus ? Slot::Anhaenger : Slot::Kosmetik);
            }
            const ImVec2 ts = schriftFett()->CalcTextSizeA(tabG, 10000.0f, 0.0f, tabText[i]);
            dl->AddText(schriftFett(), tabG,
                        ImVec2(std::round(tabX + 0.5f * (tb - ts.x)), std::round(0.5f * (headerH - ts.y))),
                        stilFarbe(aktiv ? s.akzentHell : (ueber ? s.text : s.blass)), tabText[i]);
            if (t > 0.01f) {
                const float strichH = std::max(2.0f, std::round(3.0f * m));
                dl->AddRectFilled(ImVec2(tabX + 6.0f * m, headerH - strichH),
                                  ImVec2(tabX + tb - 6.0f * m, headerH),
                                  stilFarbe(s.akzent, aktiv ? 1.0f : 0.5f * t));
            }
            tabX += tb + tabGap;
        }

        // Rechts: [H] UI ausblenden | Schießstand | ZURÜCK [B]
        const float gapR = std::round(10.0f * m);
        const char* zurueckLabel = T("werkbank.loadout_zurueck_taste", "ZURÜCK [B]");
        const float zurueckKnopfB = std::round(142.0f * m);
        const char* schiessLabel = T("werkbank.knopf_schiessstand", "Schießstand");
        const bool zeigeSchiess = ctx.daten.testKnopf || (!ctx.daten.vomHauptmenue && !ctx.daten.imSchiessstand);
        const float schiessKnopfB = zeigeSchiess ? std::round(138.0f * m) : 0.0f;
        const char* uiAusLabel = T("werkbank.ui_ausblenden_kurz", "[H] UI ausblenden");
        const float uiAusB = std::round(176.0f * m);

        float rx = B - randX - zurueckKnopfB;
        ImGui::SetCursorScreenPos(ImVec2(rx, knopfY));
        if (zeichnePillKnopf("##hdr_zurueck", zurueckLabel, ImVec2(zurueckKnopfB, knopfH), false, true, false, nullptr, nullptr, 0.88f)) {
            ctx.ergebnis.schliessen = true;
        }
        ctx.merkeOrt("weiter");

        if (zeigeSchiess) {
            rx -= gapR + schiessKnopfB;
            ImGui::SetCursorScreenPos(ImVec2(rx, knopfY));
            if (zeichnePillKnopf("##hdr_schiessstand", schiessLabel, ImVec2(schiessKnopfB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                if (ctx.daten.testKnopf) ctx.ergebnis.schiessstandTest = true;
                else ctx.ergebnis.schiessstand = true;
            }
            ctx.merkeOrt(ctx.daten.testKnopf ? "schiessstand_testen" : "zum_schiessstand");
            if (ctx.daten.testKnopf && ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", T("werkbank.schiessstand_testen_tip",
                                          "Mit diesem Umbau auf den Schießstand.\nEsc oder B bringt dich genau hierher zurück."));
            }
        }

        rx -= gapR + uiAusB;
        ImGui::SetCursorScreenPos(ImVec2(rx, knopfY));
        if (zeichnePillKnopf("##hdr_ui_aus", uiAusLabel, ImVec2(uiAusB, knopfH), false, false, false, nullptr, nullptr, 0.82f)) {
            ctx.uiAusgeblendet = true;
        }
        ctx.merkeOrt("ui_ausblenden");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("werkbank.ui_ausblenden_tip",
                                      "Alle UI-Elemente ausblenden, um die Waffe frei anzusehen (Taste H).\n"
                                      "Ziehen: drehen · Mausrad: zoomen · H oder Esc: UI wieder einblenden"));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return headerH;
}

// --- Gemeinsame 3D-Kamerasteuerung -----------------------------------------------------------

void verarbeiteWaffenKamera(WerkbankKontext& ctx, ImVec2 buehneMin, ImVec2 buehneMax) {
    if (ctx.daten.nurAnzeige) return;
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;
    const ImVec2 mp = io.MousePos;
    const bool imBereich = mp.x >= buehneMin.x && mp.x <= buehneMax.x && mp.y >= buehneMin.y && mp.y <= buehneMax.y;
    if (!imBereich && !ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) return;
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        ctx.ansicht.drehung += io.MouseDelta.x * 0.008f;
        ctx.ansicht.kippen = std::clamp(ctx.ansicht.kippen + io.MouseDelta.y * 0.006f, -0.8f, 0.8f);
    }
    if (imBereich && io.MouseWheel != 0.0f) {
        ctx.ansicht.zoom = std::clamp(ctx.ansicht.zoom * (1.0f + 0.12f * io.MouseWheel), 0.7f, 2.6f);
    }
}

// --- Gemeinsame Detail-Werte (20 Balken & Praxis-Tabelle für View 3 „Alle Werte“) ------------

void zeichneAlleWerteBalken(WerkbankKontext& ctx, const WaffenWerte& wNackt, const WaffenWerte& wJetzt,
                            const WaffenWerte& wDann, bool hatVorschau) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const float mass = ctx.mass;
    const float zeile = ctx.zeile;
    const std::vector<Kennzahl> nackt = kennzahlen(wNackt);
    const std::vector<Kennzahl> jetzt = kennzahlen(wJetzt);
    const std::vector<Kennzahl> dann = kennzahlen(wDann);

    ImDrawList* zeichnung = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float breiteGesamt = ImGui::GetContentRegionAvail().x;
    const float spaltenLuecke = 14.0f * m;
    const float sb = std::floor(0.5f * (breiteGesamt - spaltenLuecke));
    const float zh = std::round(1.30f * zeile);
    const float sh = std::round(0.92f * zeile);
    const float wertBreite = 0.42f * sb;
    const float balkenBreite = std::max(32.0f * m, sb - sh - wertBreite - 16.0f * m);
    const std::size_t proSpalte = (jetzt.size() + 1) / 2;

    for (std::size_t i = 0; i < jetzt.size(); ++i) {
        const Kennzahl& k = jetzt[i];
        const std::size_t spalte = i / proSpalte, reihe = i % proSpalte;
        const ImVec2 ort(start.x + static_cast<float>(spalte) * (sb + spaltenLuecke), start.y + static_cast<float>(reihe) * zh);
        auto anteil = [&](float wert) { return std::clamp((wert - k.min) / std::max(0.0001f, k.max - k.min), 0.0f, 1.0f); };
        const float aGrund = anteil(nackt[i].wert), aJetzt = anteil(k.wert), aDann = anteil(dann[i].wert);
        const bool besser = k.hoeherIstBesser ? k.wert > nackt[i].wert : k.wert < nackt[i].wert;
        const bool anders = k.wert != nackt[i].wert;
        const bool vorschauAnders = hatVorschau && dann[i].wert != k.wert;
        const bool vorschauBesser = k.hoeherIstBesser ? dann[i].wert > k.wert : dann[i].wert < k.wert;

        menueSymbolBei(zeichnung, kennzahlSymbol(k.name), ort.x, ort.y + 0.5f * (zh - sh), sh,
                       vorschauAnders ? (vorschauBesser ? GRUEN : ROT_TON) : (anders ? (besser ? GRUEN : ROT_TON) : BLASS));
        const float x0 = ort.x + sh + 8.0f * m, y0 = ort.y + 0.34f * zh, y1 = ort.y + 0.66f * zh;
        zeichnung->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + balkenBreite, y1), IM_COL32(40, 45, 54, 255), 2.0f);
        zeichnung->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + balkenBreite * std::min(aGrund, aJetzt), y1), IM_COL32(204, 208, 214, 255), 2.0f);
        if (anders) {
            zeichnung->AddRectFilled(ImVec2(x0 + balkenBreite * std::min(aGrund, aJetzt), y0),
                                     ImVec2(x0 + balkenBreite * std::max(aGrund, aJetzt), y1), besser ? GRUEN : ROT_TON, 2.0f);
        }
        if (vorschauAnders) {
            const float x = x0 + balkenBreite * aDann;
            zeichnung->AddRectFilled(ImVec2(x - 1.5f * mass, y0 - 3.0f * mass), ImVec2(x + 1.5f * mass, y1 + 3.0f * mass), stilFarbe(s.akzentHell));
        }
        std::string wert = zahlText(vorschauAnders ? dann[i].wert : k.wert, k.nachkommastellen) + " " + k.einheit;
        const ImU32 farbe = vorschauAnders ? (vorschauBesser ? GRUEN : ROT_TON) : (anders ? (besser ? GRUEN : ROT_TON) : HELL);
        zeichnung->AddText(ImVec2(x0 + balkenBreite + 8.0f * m, ort.y + 0.5f * (zh - zeile)), farbe, wert.c_str());

        ImGui::SetCursorScreenPos(ort);
        ImGui::Dummy(ImVec2(sb, zh));
        if (ImGui::IsItemHovered()) {
            std::string tip = std::string(k.name) + ": " + zahlText(k.wert, k.nachkommastellen) + " " + k.einheit;
            if (anders) tip += Tf("werkbank.nackte_waffe", "\nNackte Waffe: {0} {1}", {zahlText(nackt[i].wert, k.nachkommastellen), k.einheit});
            if (vorschauAnders) {
                tip += Tf("werkbank.mit_vorschau", "\nMit dem Teil unter der Maus: {0} {1}", {zahlText(dann[i].wert, k.nachkommastellen), k.einheit});
            }
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + static_cast<float>(proSpalte) * zh + 4.0f * m));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}

void zeichnePraxisTabelle(WerkbankKontext& ctx, const WaffenWerte& wNackt, const WaffenWerte& wJetzt,
                          const WaffenWerte& wDann, bool hatVorschau) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const float zeile = ctx.zeile;
    const PraxisWerte pNackt = berechnePraxisWerte(ctx.werte, wNackt);
    const PraxisWerte pJetzt = berechnePraxisWerte(ctx.werte, wJetzt);
    const PraxisWerte pDann = berechnePraxisWerte(ctx.werte, wDann);

    ImDrawList* zeichnung = ImGui::GetWindowDrawList();
    const float breiteGesamt = ImGui::GetContentRegionAvail().x;
    const float unterG = 0.82f * s.schrift;
    const std::string unterText = Tf("werkbank_praxis.untertitel", "Gegen Soldat ({0} HP) · {1} m Referenz",
                                     {zahlText(pJetzt.soldatGesundheit, 0), zahlText(pJetzt.referenzDistanz, 0)});
    zeichnung->AddText(schriftNormal(), unterG, ImGui::GetCursorScreenPos(), BLASS, unterText.c_str());
    ImGui::Dummy(ImVec2(breiteGesamt, std::round(1.05f * zeile)));

    const float zh = std::round(1.32f * zeile);
    const float sh = std::round(0.88f * zeile);
    const float labelG = 0.90f * s.schrift;
    const float wertG = 0.92f * s.schrift;
    int zeilenIndex = 0;

    auto trefferPaar = [](int nah, int fern) {
        return nah == fern ? std::to_string(nah) : (std::to_string(nah) + " / " + std::to_string(fern));
    };
    auto trefferBesser = [](int nahA, int fernA, int nahB, int fernB) {
        return nahA != nahB ? (nahA < nahB) : (fernA < fernB);
    };
    auto ttkText = [](float sek) -> std::string {
        if (sek <= 0.004f) return T("werkbank_praxis.sofort", "Sofort");
        return zahlText(sek, 2) + " s";
    };
    auto nachladeText = [](float takt, float leer) -> std::string {
        if (std::fabs(takt - leer) < 0.005f) return zahlText(takt, 2) + " s";
        return zahlText(takt, 2) + " / " + zahlText(leer, 2) + " s";
    };
    auto hoerText = [](float meter) -> std::string {
        if (meter < 0.5f) return T("werkbank_praxis.lautlos", "Lautlos");
        return std::to_string(static_cast<int>(std::lround(meter))) + " m";
    };
    auto magGewText = [](int mag, float kg) -> std::string {
        return std::to_string(mag) + " · " + zahlText(kg, 2) + " kg";
    };

    auto praxisZeile = [&](const char* symbol, const std::string& titel, const std::string& jetztTxt,
                           const std::string& dannTxt, const std::string& nacktTxt, bool andersAlsNackt,
                           bool besserAlsNackt, bool vorschauAnders, bool vorschauBesser, const std::string& tipBasis) {
        const ImVec2 ort = ImGui::GetCursorScreenPos();
        const ImVec2 ende(ort.x + breiteGesamt, ort.y + zh);
        ImGui::Dummy(ImVec2(breiteGesamt, zh));
        const bool ueber = ImGui::IsItemHovered();
        if (ueber) {
            zeichnung->AddRectFilled(ort, ende, stilFarbe(s.flaeche, 0.78f), 3.0f);
            zeichnung->AddRect(ort, ende, stilFarbe(s.linie, 0.65f), 3.0f);
        } else if ((zeilenIndex & 1) == 0) {
            zeichnung->AddRectFilled(ort, ende, stilFarbe(s.flaeche, 0.36f), 3.0f);
        }
        ++zeilenIndex;

        const ImU32 akzFarbe = vorschauAnders ? (vorschauBesser ? GRUEN : ROT_TON)
                                              : (andersAlsNackt ? (besserAlsNackt ? GRUEN : ROT_TON) : HELL);
        const ImU32 symFarbe = vorschauAnders ? (vorschauBesser ? GRUEN : ROT_TON)
                                              : (andersAlsNackt ? (besserAlsNackt ? GRUEN : ROT_TON) : BLASS);
        menueSymbolBei(zeichnung, symbol, ort.x + 6.0f * m, ort.y + 0.5f * (zh - sh), sh, symFarbe);

        const float textX = ort.x + sh + 14.0f * m;
        const float rechtsRand = ende.x - 8.0f * m;
        float wertLinksX = rechtsRand;

        if (vorschauAnders) {
            float g = wertG;
            const float pfeilPad = 4.0f * m;
            float pfeilH = std::round(0.74f * g);
            float pfeilB = symbole().breite("pfeil_rechts", pfeilH);
            ImVec2 sAlt = schriftNormal()->CalcTextSizeA(g, 10000.0f, 0.0f, jetztTxt.c_str());
            ImVec2 sNeu = schriftFett()->CalcTextSizeA(g, 10000.0f, 0.0f, dannTxt.c_str());
            const float maxWertB = 0.56f * breiteGesamt;
            const float gesB = sAlt.x + pfeilB + 2.0f * pfeilPad + sNeu.x;
            if (gesB > maxWertB && gesB > 1.0f) {
                g *= std::max(0.72f, maxWertB / gesB);
                pfeilH = std::round(0.74f * g);
                pfeilB = symbole().breite("pfeil_rechts", pfeilH);
                sAlt = schriftNormal()->CalcTextSizeA(g, 10000.0f, 0.0f, jetztTxt.c_str());
                sNeu = schriftFett()->CalcTextSizeA(g, 10000.0f, 0.0f, dannTxt.c_str());
            }
            const float xNeu = rechtsRand - sNeu.x;
            const float xPfeil = xNeu - pfeilPad - pfeilB;
            const float xAlt = xPfeil - pfeilPad - sAlt.x;
            wertLinksX = xAlt;
            zeichnung->AddText(schriftNormal(), g, ImVec2(std::round(xAlt), std::round(ort.y + 0.5f * (zh - sAlt.y))), BLASS, jetztTxt.c_str());
            menueSymbolBei(zeichnung, "pfeil_rechts", std::round(xPfeil), std::round(ort.y + 0.5f * (zh - pfeilH)), pfeilH, stilFarbe(s.akzentHell));
            zeichnung->AddText(schriftFett(), g, ImVec2(std::round(xNeu), std::round(ort.y + 0.5f * (zh - sNeu.y))), akzFarbe, dannTxt.c_str());
        } else {
            const ImVec2 sWert = schriftFett()->CalcTextSizeA(wertG, 10000.0f, 0.0f, jetztTxt.c_str());
            wertLinksX = rechtsRand - sWert.x;
            zeichnung->AddText(schriftFett(), wertG, ImVec2(std::round(wertLinksX), std::round(ort.y + 0.5f * (zh - sWert.y))),
                               akzFarbe, jetztTxt.c_str());
        }

        const ImVec2 sTitel = schriftNormal()->CalcTextSizeA(labelG, 10000.0f, 0.0f, titel.c_str());
        zeichnung->PushClipRect(ImVec2(textX, ort.y), ImVec2(std::max(textX + 20.0f, wertLinksX - 8.0f * m), ende.y), true);
        zeichnung->AddText(schriftNormal(), labelG, ImVec2(std::round(textX), std::round(ort.y + 0.5f * (zh - sTitel.y))), HELL, titel.c_str());
        zeichnung->PopClipRect();

        if (ueber) {
            std::string tip = tipBasis;
            if (andersAlsNackt) tip += Tf("werkbank_praxis.nackt_hinweis", "\nNackte Waffe: {0}", {nacktTxt});
            if (vorschauAnders) tip += Tf("werkbank_praxis.vorschau_hinweis", "\nMit dem Teil unter der Maus: {0}", {dannTxt});
            ImGui::SetTooltip("%s", tip.c_str());
        }
    };

    praxisZeile("gegner_soldat", T("werkbank_praxis.koerper_treffer", "Körpertreffer (nah / fern)"),
                trefferPaar(pJetzt.koerperTrefferNah, pJetzt.koerperTrefferFern),
                trefferPaar(pDann.koerperTrefferNah, pDann.koerperTrefferFern),
                trefferPaar(pNackt.koerperTrefferNah, pNackt.koerperTrefferFern),
                pJetzt.koerperTrefferNah != pNackt.koerperTrefferNah || pJetzt.koerperTrefferFern != pNackt.koerperTrefferFern,
                trefferBesser(pJetzt.koerperTrefferNah, pJetzt.koerperTrefferFern, pNackt.koerperTrefferNah, pNackt.koerperTrefferFern),
                hatVorschau && (pDann.koerperTrefferNah != pJetzt.koerperTrefferNah || pDann.koerperTrefferFern != pJetzt.koerperTrefferFern),
                trefferBesser(pDann.koerperTrefferNah, pDann.koerperTrefferFern, pJetzt.koerperTrefferNah, pJetzt.koerperTrefferFern),
                Tf("werkbank_praxis.koerper_treffer_tip",
                   "Nötige Körpertreffer bis ein Soldat ({0} HP) fällt.\nNah (bis {1} m): {2} Schaden/Schuss ({3} Treffer)\nFern (ab {4} m): {5} Schaden/Schuss ({6} Treffer)",
                   {zahlText(pJetzt.soldatGesundheit, 0), zahlText(wJetzt.reichweiteVoll, 0), zahlText(pJetzt.schadenNah, 1),
                    std::to_string(pJetzt.koerperTrefferNah), zahlText(wJetzt.reichweiteMin, 0), zahlText(pJetzt.schadenFern, 1),
                    std::to_string(pJetzt.koerperTrefferFern)}));

    praxisZeile("kopfschuss", T("werkbank_praxis.kopf_treffer", "Kopftreffer (nah / fern)"),
                trefferPaar(pJetzt.kopfTrefferNah, pJetzt.kopfTrefferFern),
                trefferPaar(pDann.kopfTrefferNah, pDann.kopfTrefferFern),
                trefferPaar(pNackt.kopfTrefferNah, pNackt.kopfTrefferFern),
                pJetzt.kopfTrefferNah != pNackt.kopfTrefferNah || pJetzt.kopfTrefferFern != pNackt.kopfTrefferFern,
                trefferBesser(pJetzt.kopfTrefferNah, pJetzt.kopfTrefferFern, pNackt.kopfTrefferNah, pNackt.kopfTrefferFern),
                hatVorschau && (pDann.kopfTrefferNah != pJetzt.kopfTrefferNah || pDann.kopfTrefferFern != pJetzt.kopfTrefferFern),
                trefferBesser(pDann.kopfTrefferNah, pDann.kopfTrefferFern, pJetzt.kopfTrefferNah, pJetzt.kopfTrefferFern),
                Tf("werkbank_praxis.kopf_treffer_tip",
                   "Nötige Kopftreffer bis ein Soldat ({0} HP) fällt.\nNah (bis {1} m): {2} Schaden/Schuss ({3} Treffer)\nFern (ab {4} m): {5} Schaden/Schuss ({6} Treffer)",
                   {zahlText(pJetzt.soldatGesundheit, 0), zahlText(wJetzt.reichweiteVoll, 0), zahlText(pJetzt.schadenKopfNah, 1),
                    std::to_string(pJetzt.kopfTrefferNah), zahlText(wJetzt.reichweiteMin, 0), zahlText(pJetzt.schadenKopfFern, 1),
                    std::to_string(pJetzt.kopfTrefferFern)}));

    const long long jDps = static_cast<long long>(std::lround(pJetzt.dps));
    const long long dDps = static_cast<long long>(std::lround(pDann.dps));
    const long long nDps = static_cast<long long>(std::lround(pNackt.dps));
    praxisZeile("wert_schaden", T("werkbank_praxis.dps", "Schaden / Sekunde (DPS)"),
                tausender(jDps), tausender(dDps), tausender(nDps),
                jDps != nDps, jDps > nDps, hatVorschau && dDps != jDps, dDps > jDps,
                T("werkbank_praxis.dps_tip",
                  "Theoretischer Körperschaden pro Sekunde auf kurze Distanz (Schaden × Kugeln × Feuerrate/60)."));

    const std::string distTxt = zahlText(pJetzt.referenzDistanz, 0);
    praxisZeile("uhr", Tf("werkbank_praxis.ttk_koerper", "TTK {0} m (Körper)", {distTxt}),
                ttkText(pJetzt.ttkKoerper25m), ttkText(pDann.ttkKoerper25m), ttkText(pNackt.ttkKoerper25m),
                std::fabs(pJetzt.ttkKoerper25m - pNackt.ttkKoerper25m) >= 0.005f, pJetzt.ttkKoerper25m < pNackt.ttkKoerper25m,
                hatVorschau && std::fabs(pDann.ttkKoerper25m - pJetzt.ttkKoerper25m) >= 0.005f, pDann.ttkKoerper25m < pJetzt.ttkKoerper25m,
                Tf("werkbank_praxis.ttk_koerper_tip", "Zeit bis Kill auf {0} m bei Körpertreffern ({1} Treffer).",
                   {distTxt, std::to_string(pJetzt.koerperTreffer25m)}));

    praxisZeile("ziel", Tf("werkbank_praxis.ttk_kopf", "TTK {0} m (Kopf)", {distTxt}),
                ttkText(pJetzt.ttkKopf25m), ttkText(pDann.ttkKopf25m), ttkText(pNackt.ttkKopf25m),
                std::fabs(pJetzt.ttkKopf25m - pNackt.ttkKopf25m) >= 0.005f, pJetzt.ttkKopf25m < pNackt.ttkKopf25m,
                hatVorschau && std::fabs(pDann.ttkKopf25m - pJetzt.ttkKopf25m) >= 0.005f, pDann.ttkKopf25m < pJetzt.ttkKopf25m,
                Tf("werkbank_praxis.ttk_kopf_tip", "Zeit bis Kill auf {0} m bei Kopftreffern ({1} Treffer).",
                   {distTxt, std::to_string(pJetzt.kopfTreffer25m)}));

    praxisZeile("wert_nachladen",
                pJetzt.einzelnNachladen ? T("werkbank_praxis.nachladen_einzeln", "Nachladen (1 / voll)")
                                        : T("werkbank_praxis.nachladen", "Nachladen (takt. / leer)"),
                nachladeText(pJetzt.nachladenTaktisch, pJetzt.nachladenLeer),
                nachladeText(pDann.nachladenTaktisch, pDann.nachladenLeer),
                nachladeText(pNackt.nachladenTaktisch, pNackt.nachladenLeer),
                std::fabs(pJetzt.nachladenTaktisch - pNackt.nachladenTaktisch) >= 0.005f ||
                    std::fabs(pJetzt.nachladenLeer - pNackt.nachladenLeer) >= 0.005f,
                (pJetzt.nachladenTaktisch + pJetzt.nachladenLeer) < (pNackt.nachladenTaktisch + pNackt.nachladenLeer),
                hatVorschau && (std::fabs(pDann.nachladenTaktisch - pJetzt.nachladenTaktisch) >= 0.005f ||
                                std::fabs(pDann.nachladenLeer - pJetzt.nachladenLeer) >= 0.005f),
                (pDann.nachladenTaktisch + pDann.nachladenLeer) < (pJetzt.nachladenTaktisch + pJetzt.nachladenLeer),
                pJetzt.einzelnNachladen
                    ? Tf("werkbank_praxis.nachladen_einzeln_tip", "Einzelnachladen: {0} s pro Patrone\nKomplett aus leer ({1} Schuss): {2} s",
                         {zahlText(pJetzt.nachladenTaktisch, 2), std::to_string(pJetzt.magazin), zahlText(pJetzt.nachladenLeer, 2)})
                    : Tf("werkbank_praxis.nachladen_tip", "Taktisches Nachladen (Rest im Magazin): {0} s\nAus leer (inkl. Durchladen): {1} s",
                         {zahlText(pJetzt.nachladenTaktisch, 2), zahlText(pJetzt.nachladenLeer, 2)}));

    const bool magAndersN = pJetzt.magazin != pNackt.magazin;
    const bool gewAndersN = std::fabs(pJetzt.gewichtKg - pNackt.gewichtKg) >= 0.005f;
    const bool magAndersV = pDann.magazin != pJetzt.magazin;
    const bool gewAndersV = std::fabs(pDann.gewichtKg - pJetzt.gewichtKg) >= 0.005f;
    praxisZeile("magazin", T("werkbank_praxis.magazin_gewicht", "Magazin / Gewicht"),
                magGewText(pJetzt.magazin, pJetzt.gewichtKg),
                magAndersV ? magGewText(pDann.magazin, pDann.gewichtKg) : (zahlText(pDann.gewichtKg, 2) + " kg"),
                magGewText(pNackt.magazin, pNackt.gewichtKg),
                magAndersN || gewAndersN, magAndersN ? (pJetzt.magazin > pNackt.magazin) : (pJetzt.gewichtKg < pNackt.gewichtKg),
                hatVorschau && (magAndersV || gewAndersV), magAndersV ? (pDann.magazin > pJetzt.magazin) : (pDann.gewichtKg < pJetzt.gewichtKg),
                Tf("werkbank_praxis.magazin_gewicht_tip", "Magazinkapazität: {0} Schuss\nGesamtgewicht: {1} kg",
                   {std::to_string(pJetzt.magazin), zahlText(pJetzt.gewichtKg, 2)}));

    const long long jM = static_cast<long long>(std::lround(pJetzt.hoerweiteMeter));
    const long long dM = static_cast<long long>(std::lround(pDann.hoerweiteMeter));
    const long long nM = static_cast<long long>(std::lround(pNackt.hoerweiteMeter));
    praxisZeile("wert_lautstaerke", T("werkbank_praxis.hoerweite", "Schuss-Hörweite"),
                hoerText(pJetzt.hoerweiteMeter), hoerText(pDann.hoerweiteMeter), hoerText(pNackt.hoerweiteMeter),
                jM != nM, jM < nM, hatVorschau && dM != jM, dM < jM,
                Tf("werkbank_praxis.hoerweite_tip", "Entfernung, bis zu der Gegner deine Schüsse hören ({0} m).",
                   {std::to_string(jM)}));
}

void wendeZufallsBauAn(WerkbankKontext& ctx) {
    if (!ctx.waffeIstFrei(ctx.waffe)) return;
    Bau& bau = ctx.loadout.bauVon(ctx.waffe);
    const std::uint64_t zeitMix = static_cast<std::uint64_t>(ImGui::GetTime() * 1000000.0);
    const std::uint64_t waffeMix = static_cast<std::uint64_t>(ctx.waffe) * 0x9E3779B97F4A7C15ull;
    Bau neuBau = bau;
    for (int versuch = 0; versuch < 5; ++versuch) {
        Zufall gen((++ctx.zufallsBauZaehler) * 0xBF58476D1CE4E5B9ull ^ zeitMix ^ waffeMix);
        neuBau = erzeugeZufallsBau(ctx.werte, ctx.waffe, ctx.fortschritt, gen, true, 0.22f);
        if (neuBau != bau) break;
    }
    if (neuBau != bau) {
        bau = neuBau;
        ctx.ergebnis.bauGeaendert = true;
        ctx.ergebnis.eingebaut = true;
        ctx.ergebnis.eingebautSlot = ctx.aktiverSlot;
    }
}

} // namespace werkbank

// --- Menue-Methoden für Werkbank-Navigation & Routing ----------------------------------------

void Menue::machLoeschenScharf(int platz) {
    loeschenScharf_ = platz;
    loeschenScharfSeit_ = ImGui::GetTime();
}

void Menue::setzeWerkbankSeite(WerkbankSeite seite) {
    werkbankSeite_ = seite;
    offenerPerkPlatz_ = -1;
    offenerKillstreakPlatz_ = -1;
    if (seite != WerkbankSeite::Umbau) {
        werkbankPopoverOffen_ = false;
        werkbankAlleWerteOffen_ = false;
    }
    if (seite == WerkbankSeite::Loadout || seite == WerkbankSeite::WaffenWechsler) {
        werkbankUiAusgeblendet_ = false;
    }
}

void Menue::oeffneWerkbankFrisch() {
    werkbankSeite_ = WerkbankSeite::Loadout;
    offenerPerkPlatz_ = -1;
    offenerKillstreakPlatz_ = -1;
    werkbankPopoverOffen_ = false;
    werkbankAlleWerteOffen_ = false;
    werkbankUiAusgeblendet_ = false;
    wechslerKategorie_ = -1;
    wechslerAuswahlWaffe_ = -1;
    loeschenScharf_ = -1;
}

void Menue::setzeWerkbankWechslerPlatz(int platz) {
    wechslerPlatz_ = std::clamp(platz, 0, 2);
    wechslerKategorie_ = -1;
    wechslerAuswahlWaffe_ = -1;
}

bool Menue::werkbankVerarbeiteEsc() {
    if (werkbankUiAusgeblendet_) {
        werkbankUiAusgeblendet_ = false;
        return true;
    }
    if (werkbankSeite_ == WerkbankSeite::Umbau) {
        if (werkbankPopoverOffen_) {
            werkbankPopoverOffen_ = false;
            return true;
        }
        if (werkbankAlleWerteOffen_) {
            werkbankAlleWerteOffen_ = false;
            return true;
        }
        werkbankSeite_ = WerkbankSeite::Loadout;
        return true;
    }
    if (werkbankSeite_ == WerkbankSeite::Skins) {
        werkbankSeite_ = WerkbankSeite::Loadout;
        return true;
    }
    if (werkbankSeite_ == WerkbankSeite::WaffenWechsler) {
        werkbankSeite_ = WerkbankSeite::Loadout;
        return true;
    }
    if (offenerPerkPlatz_ >= 0) {
        offenerPerkPlatz_ = -1;
        return true;
    }
    if (offenerKillstreakPlatz_ >= 0) {
        offenerKillstreakPlatz_ = -1;
        return true;
    }
    return false;
}

WerkbankErgebnis Menue::zeichneWerkbank(WerkbankDaten& d) {
    WerkbankErgebnis ergebnis;
    if (!bereit_ || !d.werte || !d.loadout || !d.waffe || !d.speicher || !d.ansicht) return ergebnis;

    const ImGuiViewport* fenster = ImGui::GetMainViewport();
    const ImVec2 groesse = fenster->Size;
    const Stil& s = stil();

    slot_ = std::clamp(slot_, 0, SLOT_ANZAHL - 1);
    if (!hatSlot(*d.werte, *d.waffe, static_cast<Slot>(slot_))) {
        for (int i = 0; i < SLOT_ANZAHL; ++i) {
            if (hatSlot(*d.werte, *d.waffe, static_cast<Slot>(i))) {
                slot_ = i;
                break;
            }
        }
    }

    d.orte.clear();

    // Test-Flags für View 3 & View 4 anwenden.
    if (d.testPopoverOffen) werkbankPopoverOffen_ = true;
    if (d.testAlleWerte) werkbankAlleWerteOffen_ = true;
    if (d.testAnhaenger) werkbankAnhaengerModus_ = true;

    // [H] UI ausblenden (in Umbau & Skins; Taste H schaltet um).
    ImGuiIO& io = ImGui::GetIO();
    const bool uiAusMoeglich = werkbankSeite_ == WerkbankSeite::Umbau || werkbankSeite_ == WerkbankSeite::Skins;
    const bool testUiAus = d.testVorschauTeil == "ui_aus";
    if (!d.nurAnzeige && uiAusMoeglich && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_H, false)) {
        werkbankUiAusgeblendet_ = !werkbankUiAusgeblendet_;
    }

    if (d.nurAnzeige) {
        // Während des weichen 0,15-s-Ausblendens auf Kopien zeichnen, damit Klicks keinen Zustand ändern
        // und kein DisabledAlpha-Flackern entsteht.
        Loadout tmpLoadout = *d.loadout;
        WaffenKlasse tmpWaffe = *d.waffe;
        BauSpeicher tmpSpeicher = *d.speicher;
        normalisiereLoadoutPlaetze(tmpSpeicher, tmpLoadout);
        WerkbankAnsicht tmpAnsicht = *d.ansicht;
        WerkbankSeite tmpSeite = werkbankSeite_;
        int tmpWechslerPlatz = wechslerPlatz_;
        int tmpWechslerKat = wechslerKategorie_;
        int tmpWechslerWaffe = wechslerAuswahlWaffe_;
        int tmpLoadoutTab = tmpSpeicher.aktiverPlatz;
        int tmpPerk = offenerPerkPlatz_;
        int tmpKillstreak = offenerKillstreakPlatz_;
        int tmpLoeschen = loeschenScharf_;
        double tmpLoeschenSeit = loeschenScharfSeit_;
        int tmpSlot = slot_;
        bool tmpPopover = werkbankPopoverOffen_;
        bool tmpAlleWerte = werkbankAlleWerteOffen_;
        bool tmpPraxis = werkbankPraxis_;
        bool tmpUiAus = werkbankUiAusgeblendet_;
        std::uint64_t tmpZufall = zufallsBauZaehler_;
        int tmpSkinFilter = skinKategorieFilter_;
        bool tmpAnhaenger = werkbankAnhaengerModus_;
        std::string tmpSkinId = werkbankSkinAuswahlId_;
        WerkbankErgebnis tmpErg;
        werkbank::WerkbankKontext tmpCtx{
            d, *d.werte, s, tmpLoadout, tmpWaffe, tmpSpeicher, tmpAnsicht, d.fortschritt, tmpErg,
            groesse, s.mass, std::max(1.0f, groesse.y / 1080.0f), ImGui::GetTextLineHeight(),
            tmpSeite, tmpWechslerPlatz, tmpWechslerKat, tmpWechslerWaffe, tmpLoadoutTab,
            tmpPerk, tmpKillstreak, tmpLoeschen, tmpLoeschenSeit,
            tmpSlot, tmpPopover, tmpAlleWerte, tmpPraxis, tmpUiAus, tmpZufall,
            tmpSkinFilter, tmpAnhaenger, tmpSkinId,
        };
        if (!(uiAusMoeglich && tmpUiAus)) {
            switch (tmpSeite) {
            case WerkbankSeite::Loadout: werkbank::zeichneWerkbankLoadout(tmpCtx); break;
            case WerkbankSeite::WaffenWechsler: werkbank::zeichneWerkbankWechsler(tmpCtx); break;
            case WerkbankSeite::Umbau: werkbank::zeichneWerkbankUmbau(tmpCtx); break;
            case WerkbankSeite::Skins: werkbank::zeichneWerkbankSkins(tmpCtx); break;
            }
        }
        return WerkbankErgebnis{};
    }

    normalisiereLoadoutPlaetze(*d.speicher, *d.loadout);
    aktiverLoadoutTab_ = d.speicher->aktiverPlatz;

    werkbank::WerkbankKontext ctx{
        d,
        *d.werte,
        s,
        *d.loadout,
        *d.waffe,
        *d.speicher,
        *d.ansicht,
        d.fortschritt,
        ergebnis,
        groesse,
        s.mass,
        std::max(1.0f, groesse.y / 1080.0f),
        ImGui::GetTextLineHeight(),
        werkbankSeite_,
        wechslerPlatz_,
        wechslerKategorie_,
        wechslerAuswahlWaffe_,
        aktiverLoadoutTab_,
        offenerPerkPlatz_,
        offenerKillstreakPlatz_,
        loeschenScharf_,
        loeschenScharfSeit_,
        slot_,
        werkbankPopoverOffen_,
        werkbankAlleWerteOffen_,
        werkbankPraxis_,
        werkbankUiAusgeblendet_,
        zufallsBauZaehler_,
        skinKategorieFilter_,
        werkbankAnhaengerModus_,
        werkbankSkinAuswahlId_,
    };

    if ((uiAusMoeglich && werkbankUiAusgeblendet_) || testUiAus) {
        werkbank::verarbeiteWaffenKamera(ctx, ImVec2(0.0f, 0.0f), groesse);
        return ergebnis;
    }

    switch (werkbankSeite_) {
    case WerkbankSeite::Loadout:
        werkbank::zeichneWerkbankLoadout(ctx);
        break;
    case WerkbankSeite::WaffenWechsler:
        werkbank::zeichneWerkbankWechsler(ctx);
        break;
    case WerkbankSeite::Umbau:
        werkbank::zeichneWerkbankUmbau(ctx);
        break;
    case WerkbankSeite::Skins:
        werkbank::zeichneWerkbankSkins(ctx);
        break;
    }

    const int nPlaetze = std::max(1, anzahlLoadoutPlaetze(*d.speicher));
    aktiverLoadoutTab_ = std::clamp(aktiverLoadoutTab_, 0, nPlaetze - 1);
    d.speicher->aktiverPlatz = aktiverLoadoutTab_;
    if (ergebnis.bauGeaendert) {
        const std::size_t aktIdx = static_cast<std::size_t>(d.speicher->aktiverPlatz);
        d.speicher->platz[aktIdx] = *d.loadout;
        d.speicher->belegt[aktIdx] = true;
        d.speicher->aktuell = *d.loadout;
        ergebnis.speicherGeaendert = true;
    }

    if (ergebnis.schliessen || ergebnis.schiessstand || ergebnis.testmap || ergebnis.wellen ||
        ergebnis.schiessstandTest || ergebnis.beenden) {
        werkbankUiAusgeblendet_ = false;
    }
    return ergebnis;
}

} // namespace milly
