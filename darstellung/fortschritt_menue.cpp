// Fortschritt-Menü: ein eigenes Menü mit drei Reitern (Ammar, 24.11.2026: „Fortschritt soll bitte ein komplett
// eigenes Menü bekommen und nicht mehr durch Werkbank erreichbar sein. Das Menü soll übersichtlich und aufgeräumt
// sein.“). Vorher waren „Fortschritt“ und „Statistik“ zwei Reiter der Werkbank.
//   0: Übersicht  Spielerlevel, die nächsten Freischaltungen, Aufgaben von heute und der Woche, „Fast geschafft“
//   1: Waffen     links alle Waffen nach Kategorie, rechts alles zur gewählten Waffe: Level, Tarnmuster, Zahlen
//   2: Statistik  Bestwerte und die Medaillen-Vitrine
// Jede Angabe steht an genau einer Stelle. Das Menü zeigt nur an: Es ändert nichts am Spielstand.
// Gehört zur Klasse Menue (menue.h); der Rahmen (Tafel, Reiter, Fußzeile) ist derselbe wie bei den Einstellungen.
#include "darstellung/menue.h"

#include "darstellung/menue_hilfe.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr ImGuiWindowFlags VOLLFLAECHE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

constexpr int REITER_ANZAHL = 3;
const char* fortschrittReiterName(int r) {
    switch (r) {
    case 0: return T("fortschritt.reiter_uebersicht", "ÜBERSICHT");
    case 1: return T("fortschritt.reiter_waffen", "WAFFEN");
    default: return T("fortschritt.reiter_statistik", "STATISTIK");
    }
}

ImFont* fett() {
    return stil().fett ? stil().fett : ImGui::GetFont();
}

ImFont* normal() {
    return stil().normal ? stil().normal : ImGui::GetFont();
}

float textBreite(ImFont* f, float g, const std::string& t) {
    return f->CalcTextSizeA(g, 10000.0f, 0.0f, t.c_str()).x;
}

void schreibe(ImDrawList* d, ImFont* f, float g, float x, float y, ImU32 farbe, const std::string& t) {
    d->AddText(f, g, ImVec2(std::round(x), std::round(y)), farbe, t.c_str());
}

void schreibeRechts(ImDrawList* d, ImFont* f, float g, float xRechts, float y, ImU32 farbe, const std::string& t) {
    schreibe(d, f, g, xRechts - textBreite(f, g, t), y, farbe, t);
}

void schreibeMitte(ImDrawList* d, ImFont* f, float g, float xMitte, float y, ImU32 farbe, const std::string& t) {
    schreibe(d, f, g, xMitte - 0.5f * textBreite(f, g, t), y, farbe, t);
}

// Kürzt einen Text auf diese Breite (mit „…“ am Ende). Entfernt immer ganze Zeichen, auch Umlaute.
std::string kuerze(ImFont* f, float g, std::string t, float breite) {
    if (textBreite(f, g, t) <= breite) return t;
    while (!t.empty()) {
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
        if (!t.empty()) t.pop_back();
        if (textBreite(f, g, t + "…") <= breite) break;
    }
    return t + "…";
}

// Eine Fläche, die nur einen Hinweis beim Überfahren zeigt (kein Knopf: kein Ton, kein Klick).
bool ueberFlaeche(ImVec2 a, ImVec2 b) {
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(ImVec2(b.x - a.x, b.y - a.y));
    return ImGui::IsItemHovered();
}

float kartenRand() {
    return std::round(18.0f * stil().mass);
}

// Karte: ruhige Fläche mit dünnem Rand und kleinem Titel oben links (auf Wunsch ein blasser Text oben rechts).
// Liefert die Höhe, ab der der Inhalt beginnt.
float karte(ImDrawList* d, ImVec2 a, ImVec2 b, const char* titel, const std::string& rechts = {}) {
    const Stil& s = stil();
    const float m = s.mass;
    d->AddRectFilled(a, b, stilFarbe(s.flaeche, 0.55f));
    d->AddRect(a, b, stilFarbe(s.linie, 0.55f));
    const float g = s.schrift * 0.82f;
    schreibe(d, fett(), g, a.x + kartenRand(), a.y + 12.0f * m, stilFarbe(s.blass), titel);
    if (!rechts.empty()) schreibeRechts(d, normal(), g, b.x - kartenRand(), a.y + 12.0f * m, stilFarbe(s.blass), rechts);
    return std::round(a.y + 12.0f * m + g + 12.0f * m);
}

// --- Was wird wann frei? ---------------------------------------------------------------------------

struct Freischaltung {
    std::string symbol, name;
};

// Was mit diesem Spielerlevel frei wird (Waffen, Rauchgranate, Perk-Plätze, Perks, Anhänger).
std::vector<Freischaltung> freischaltungenBei(const Werte& werte, int level) {
    const FortschrittWerte& fw = werte.fortschritt;
    std::vector<Freischaltung> neu;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
        if (fw.waffeAbLevel[static_cast<std::size_t>(k)] == level) neu.push_back({waffenSymbolName(klasse), Tw(werte.grundwaffe(klasse).name)});
    }
    if (fw.rauchAbLevel == level) neu.push_back({"granate_rauch", T("werkbank.rauch_lang", "Rauchgranate")});
    for (int i = 1; i < PERK_PLAETZE; ++i) {
        if (fw.perkPlatzAbLevel[static_cast<std::size_t>(i)] == level) {
            neu.push_back({"menue_loadout", Tf("fortschritt.perk_platz", "Perk-Platz „{0}“", {Tw(perkPlatzName(i))})});
        }
    }
    for (const PerkWerte& p : werte.perks) {
        if (p.abSpielerlevel == level) neu.push_back({"perk_" + p.id, Tf("fortschritt.perk_prefix", "Perk {0}", {Tw(p.name)})});
    }
    for (const auto& [teil, ab] : fw.anhaengerAbLevel) {
        if (ab != level) continue;
        const AttachmentWerte* a = findeAttachment(werte, teil, WaffenKlasse::Sturmgewehr);
        neu.push_back({"slot_anhaenger", Tf("fortschritt.anhaenger_prefix", "Anhänger {0}", {Tw(a ? a->name : teil)})});
    }
    for (const auto& [teil, ab] : fw.skinAbLevel) {
        if (ab != level) continue;
        const AttachmentWerte* a = findeAttachment(werte, teil, WaffenKlasse::Sturmgewehr);
        neu.push_back({"slot_kosmetik", Tf("fortschritt.skin_prefix", "Skin {0}", {Tw(a ? a->name : teil)})});
    }
    return neu;
}

// Die Teile, die an dieser Waffe mit diesem Waffenlevel frei werden.
std::string teileBei(const Werte& werte, WaffenKlasse k, int level) {
    std::string text;
    for (const auto& [teil, ab] : werte.fortschritt.teilAbLevel[static_cast<std::size_t>(k)]) {
        if (ab != level) continue;
        const AttachmentWerte* a = findeAttachment(werte, teil, k);
        text += (text.empty() ? "" : ", ") + Tw(a ? a->name : teil);
    }
    return text;
}

const char* aufgabenSymbol(AufgabenArt art) {
    switch (art) {
    case AufgabenArt::Kills:
    case AufgabenArt::KillsWaffe: return "kill";
    case AufgabenArt::Kopfschuesse: return "kopfschuss";
    case AufgabenArt::Messer: return "messer";
    case AufgabenArt::Granaten: return "granate_splitter";
    case AufgabenArt::Faesser: return "fass";
    case AufgabenArt::Gepanzerte: return "gegner_gepanzert";
    case AufgabenArt::Stuermer: return "gegner_stuermer";
    case AufgabenArt::Welle: return "welle";
    case AufgabenArt::Spezialisten: return "gegner_gepanzert";
    case AufgabenArt::Infiltrator: return "gegner_infiltrator";
    case AufgabenArt::Grenadier: return "gegner_grenadier";
    case AufgabenArt::Sniper: return "gegner_sniper";
    case AufgabenArt::Juggernaut: return "gegner_juggernaut";
    case AufgabenArt::Serie: return "serie";
    case AufgabenArt::InBewegung: return "medaille_in_bewegung";
    case AufgabenArt::Bomber: return "gegner_bomber";
    case AufgabenArt::Schildtraeger: return "gegner_schildtraeger";
    case AufgabenArt::HardcoreWelle: return "hardcore";
    }
    return "aufgabe";
}

int trophaeeStandAktuell(const Fortschritt& f, const TrophaeenAufgabe& ta) {
    int stand = 0;
    for (const auto& [tid, n] : f.trophaeenStand) {
        if (tid == ta.teil) {
            stand = n;
            break;
        }
    }
    return std::clamp(stand, 0, std::max(ta.anzahl, 1));
}

std::string trophaeeAnzeigeNameUi(const Werte& werte, const std::string& id) {
    const std::string key = "trophaeen." + id + "_name";
    const AttachmentWerte* a = findeAttachment(werte, id, WaffenKlasse::Sturmgewehr);
    return Tw(std::string(T(key.c_str(), a ? a->name.c_str() : id.c_str())));
}

std::string trophaeeAnzeigeInfoUi(const TrophaeenAufgabe& ta) {
    const std::string key = "trophaeen." + ta.teil + "_info";
    return Tf(key.c_str(), "Erreiche {0} für diese Trophäe.", {std::to_string(std::max(ta.anzahl, 1))});
}

// Kurzer Name für die Skin-Kategorie-Filter im Fortschritt-Menü (-1 = Alle, 0..4 = SkinKategorie).
const char* skinKategorieFilterKurz(int filter) {
    switch (filter) {
    case 0: return T("werkbank.skin_kat_taktik", "Taktik");
    case 1: return T("werkbank.skin_kat_design", "Design");
    case 2: return T("werkbank.skin_kat_metall", "Metall");
    case 3: return T("werkbank.skin_kat_animiert", "Animiert");
    case 4: return T("werkbank.skin_kat_reaktiv", "Reaktiv");
    default: return T("werkbank.skin_kat_alle", "Alle");
    }
}

// --- Tarnmuster ------------------------------------------------------------------------------------

struct TarnStand {
    bool frei = false;   // an dieser Waffe schon freigeschaltet
    bool bereit = false; // zählt schon (die Muster davor sind frei)
    int stand = 0, ziel = 1;
};

TarnStand tarnStand(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse, const TarnAufgabe& t) {
    TarnStand ts;
    const WaffenFortschritt& wf = f.waffe(klasse);
    ts.frei = teilFrei(werte, f, klasse, t.teil);
    if (t.goldAlle) {
        // Diamant / Dunkle Materie: frei, sobald alle Waffen ALLE Muster aus t.nach haben. Gezählt werden die Waffen.
        ts.bereit = true;
        ts.ziel = WAFFEN_ANZAHL;
        if (!t.nach.empty()) {
            for (const WaffenFortschritt& w : f.waffen) {
                bool alle = true;
                for (const std::string& req : t.nach) {
                    if (std::find(w.tarnFrei.begin(), w.tarnFrei.end(), req) == w.tarnFrei.end()) {
                        alle = false;
                        break;
                    }
                }
                ts.stand += alle ? 1 : 0;
            }
        }
        return ts;
    }
    ts.bereit = true;
    for (const std::string& vorher : t.nach) {
        ts.bereit = ts.bereit && std::find(wf.tarnFrei.begin(), wf.tarnFrei.end(), vorher) != wf.tarnFrei.end();
    }
    ts.ziel = std::max(t.anzahl, 1);
    for (const auto& [id, n] : wf.tarnStand) ts.stand = id == t.teil ? n : ts.stand;
    return ts;
}

const AttachmentWerte* findeTarnAttachment(const Werte& werte, WaffenKlasse klasse, const std::string& teil) {
    const AttachmentWerte* a = findeAttachment(werte, teil, klasse);
    if (!a) a = findeAttachment(werte, teil, WaffenKlasse::Sturmgewehr);
    return a;
}

std::string tarnName(const Werte& werte, WaffenKlasse klasse, const std::string& teil) {
    const AttachmentWerte* a = findeTarnAttachment(werte, klasse, teil);
    return a ? Tw(a->name) : teil;
}

// Wofür es das Muster gibt, z. B. „15 Gepanzerte“ oder „Gold & Galaxie an allen Waffen“.
std::string tarnBedingung(const Werte& werte, WaffenKlasse klasse, const TarnAufgabe& t) {
    if (t.goldAlle) {
        std::string basis;
        if (t.nach.empty()) {
            basis = T("fortschritt.tarn_alle_muster", "Alle Muster");
        } else {
            for (std::size_t i = 0; i < t.nach.size(); ++i) {
                if (i > 0) basis += (i + 1 == t.nach.size()) ? " & " : ", ";
                basis += tarnName(werte, klasse, t.nach[i]);
            }
        }
        return Tf("fortschritt.tarn_alle_waffen", "{0} an allen Waffen", {basis});
    }
    const std::string n = tausender(t.anzahl);
    switch (t.art) {
    case AufgabenArt::Kopfschuesse:
        if (werte.grundwaffe(klasse).projektil) return Tf("fortschritt.tarn_direkttreffer", "{0} Direkttreffer", {n});
        return Tf("fortschritt.tarn_kopfschuesse", "{0} Kopfschüsse", {n});
    case AufgabenArt::Gepanzerte: return Tf("fortschritt.tarn_gepanzerte", "{0} Gepanzerte", {n});
    case AufgabenArt::Stuermer: return Tf("fortschritt.tarn_stuermer", "{0} Stürmer", {n});
    case AufgabenArt::Spezialisten: return Tf("fortschritt.tarn_spezialisten", "{0} Spezialisten", {n});
    case AufgabenArt::Infiltrator: return Tf("fortschritt.tarn_infiltrator", "{0} Infiltratoren", {n});
    case AufgabenArt::Grenadier: return Tf("fortschritt.tarn_grenadier", "{0} Grenadiere", {n});
    case AufgabenArt::Sniper: return Tf("fortschritt.tarn_sniper", "{0} Sniper", {n});
    case AufgabenArt::Juggernaut: return Tf("fortschritt.tarn_juggernaut", "{0} Juggernauts", {n});
    case AufgabenArt::Serie: return Tf("fortschritt.tarn_serie", "{0} Serien", {n});
    case AufgabenArt::InBewegung: return Tf("fortschritt.tarn_in_bewegung", "{0} Kills in Bewegung", {n});
    default: return Tf("fortschritt.tarn_kills", "{0} Kills", {n});
    }
}

int tarnFreiAnzahl(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse) {
    int frei = 0;
    for (const TarnAufgabe& t : werte.fortschritt.tarnmuster) frei += teilFrei(werte, f, klasse, t.teil) ? 1 : 0;
    return frei;
}

// Meistgespielte Waffe: die mit den meisten Kills (bei Gleichstand die mit den meisten Schüssen). -1 = noch keine.
int meistgespielteWaffe(const Fortschritt& f) {
    int meist = -1;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenFortschritt& wf = f.waffen[static_cast<std::size_t>(k)];
        if (wf.kills <= 0 && wf.schuesse <= 0) continue;
        if (meist < 0) {
            meist = k;
            continue;
        }
        const WaffenFortschritt& b = f.waffen[static_cast<std::size_t>(meist)];
        if (wf.kills > b.kills || (wf.kills == b.kills && wf.schuesse > b.schuesse)) meist = k;
    }
    return meist;
}

// ===================================================================================================
// Reiter 0: Übersicht
// ===================================================================================================

void aufgabenKarte(ImDrawList* d, ImVec2 a, ImVec2 b, const char* titel, const std::string& rechts, const std::vector<AufgabeStand>& liste,
                   const Werte& werte, bool woche) {
    const Stil& s = stil();
    const float m = s.mass;
    const float rand = kartenRand();
    const float y0 = karte(d, a, b, titel, rechts);
    if (liste.empty()) {
        schreibe(d, normal(), s.schrift, a.x + rand, y0, stilFarbe(s.blass), T("fortschritt.keine_aufgaben", "Keine Aufgaben."));
        return;
    }
    const float zh = std::min(56.0f * m, (b.y - 8.0f * m - y0) / static_cast<float>(liste.size()));
    const bool kompakt = zh < 42.0f * m;
    const float textG = kompakt ? s.schrift * 0.88f : s.schrift;
    const float topPad = kompakt ? 1.0f * m : 4.0f * m;
    for (std::size_t i = 0; i < liste.size(); ++i) {
        const AufgabeStand& auf = liste[i];
        const float y = y0 + static_cast<float>(i) * zh;
        const bool fertig = auf.erledigt;
        const float sh = std::round((kompakt ? 16.0f : 20.0f) * m);
        menueSymbolMitte(d, fertig ? "haken" : aufgabenSymbol(auf.vorlage.art), a.x + rand + 0.5f * sh, y + topPad + 0.5f * textG, sh,
                         stilFarbe(fertig ? s.gut : s.blass));
        const float tx = a.x + rand + sh + 10.0f * m, rx = b.x - rand;
        const std::string stand = fertig ? std::string(T("allgemein.erledigt", "erledigt")) : tausender(auf.stand) + " / " + tausender(auf.vorlage.anzahl);
        schreibeRechts(d, fett(), textG, rx, y + topPad, stilFarbe(fertig ? s.gut : s.text), stand);
        const std::string xp = "+" + tausender(aufgabenXp(auf, werte, woche)) + " XP";
        const float xpRechts = rx - (kompakt ? 96.0f : 112.0f) * m;
        const float xpG = textG * 0.86f;
        schreibeRechts(d, normal(), xpG, xpRechts, y + topPad + 2.0f * m, stilFarbe(s.blass), xp);
        const float nameB = xpRechts - textBreite(normal(), xpG, xp) - 12.0f * m - tx;
        schreibe(d, normal(), textG, tx, y + topPad, stilFarbe(fertig ? s.blass : s.text), kuerze(normal(), textG, Tw(aufgabenText(auf, werte)), nameB));
        const float anteil = fertig ? 1.0f : static_cast<float>(auf.stand) / static_cast<float>(std::max(auf.vorlage.anzahl, 1));
        menueBalken(d, ImVec2(tx, std::round(y + topPad + textG + (kompakt ? 4.0f : 7.0f) * m)), rx - tx, std::round((kompakt ? 4.5f : 6.0f) * m), anteil,
                    stilFarbe(fertig ? s.gut : s.akzent));
    }
}

void trophaeenKarte(ImDrawList* d, ImVec2 a, ImVec2 b, const Werte& werte, const Fortschritt& f) {
    const Stil& s = stil();
    const float m = s.mass;
    const float rand = kartenRand();
    const auto& liste = werte.fortschritt.trophaeen;
    int freiN = 0;
    for (const TrophaeenAufgabe& ta : liste) {
        if (trophaeeFrei(werte, f, ta.teil)) ++freiN;
    }
    const std::string rechts = Tf("trophaeen.stand", "{0} von {1} Trophäen freigeschaltet",
                                  {std::to_string(freiN), std::to_string(liste.size())});
    const float y0 = karte(d, a, b, T("trophaeen.titel", "TROPHÄEN-ANHÄNGER"), rechts);
    if (liste.empty()) return;

    const int spalten = 3;
    const int reihen = std::max(1, static_cast<int>((liste.size() + spalten - 1) / spalten));
    const float gapX = std::round(8.0f * m);
    const float gapY = std::round(7.0f * m);
    const float innenB = b.x - a.x - 2.0f * rand;
    const float innenH = std::max(40.0f * m, b.y - 10.0f * m - y0);
    const float kb = std::floor((innenB - gapX * static_cast<float>(spalten - 1)) / static_cast<float>(spalten));
    const float kh = std::floor((innenH - gapY * static_cast<float>(reihen - 1)) / static_cast<float>(reihen));
    const ImU32 gold = IM_COL32(246, 198, 72, 255);

    for (std::size_t i = 0; i < liste.size(); ++i) {
        const TrophaeenAufgabe& ta = liste[i];
        const bool frei = trophaeeFrei(werte, f, ta.teil);
        const int ziel = std::max(ta.anzahl, 1);
        const int stand = frei ? ziel : trophaeeStandAktuell(f, ta);
        const float anteil = static_cast<float>(stand) / static_cast<float>(ziel);
        const int sp = static_cast<int>(i % spalten);
        const int rh = static_cast<int>(i / spalten);
        const ImVec2 ka(a.x + rand + static_cast<float>(sp) * (kb + gapX), y0 + static_cast<float>(rh) * (kh + gapY));
        const ImVec2 kc(ka.x + kb, ka.y + kh);
        d->AddRectFilled(ka, kc, stilFarbe(s.flaeche, frei ? 0.92f : 0.62f));
        d->AddRect(ka, kc, frei ? IM_COL32(246, 198, 72, 165) : stilFarbe(s.linie, 0.45f));
        if (frei) d->AddRectFilled(ka, ImVec2(ka.x + std::max(2.0f, std::round(3.0f * m)), kc.y), gold);

        const float sh = std::round(std::min(22.0f * m, kh * 0.48f));
        menueSymbolBei(d, "trophaee", ka.x + 10.0f * m, ka.y + 8.0f * m, sh, frei ? gold : stilFarbe(s.blass, 0.72f));
        const float tx = ka.x + 10.0f * m + sh + 8.0f * m;
        const float rx = kc.x - 8.0f * m;
        const float ng = s.schrift * 0.80f;
        if (frei) {
            const float hh = std::round(15.0f * m);
            const float hb = symbole().breite("haken", hh);
            schreibe(d, fett(), ng, tx, ka.y + 7.0f * m, stilFarbe(s.text),
                     kuerze(fett(), ng, trophaeeAnzeigeNameUi(werte, ta.teil), std::max(28.0f * m, rx - tx - hb - 6.0f * m)));
            menueSymbolBei(d, "haken", rx - hb, ka.y + 7.0f * m + 0.5f * (ng - hh), hh, stilFarbe(s.gut));
        } else {
            const std::string statusTxt = Tf("trophaeen.fortschritt", "{0} / {1}", {std::to_string(stand), std::to_string(ziel)});
            const float stB = textBreite(fett(), ng * 0.90f, statusTxt);
            schreibe(d, fett(), ng, tx, ka.y + 7.0f * m, stilFarbe(s.blass),
                     kuerze(fett(), ng, trophaeeAnzeigeNameUi(werte, ta.teil), std::max(28.0f * m, rx - tx - stB - 6.0f * m)));
            schreibeRechts(d, fett(), ng * 0.90f, rx, ka.y + 8.0f * m, stilFarbe(s.akzentHell), statusTxt);
        }
        menueBalken(d, ImVec2(tx, kc.y - 10.0f * m), std::max(10.0f, rx - tx), std::round(4.5f * m), anteil,
                    frei ? gold : stilFarbe(s.akzent));

        if (ueberFlaeche(ka, kc)) {
            const std::string tip = trophaeeAnzeigeNameUi(werte, ta.teil) + "\n" + trophaeeAnzeigeInfoUi(ta) + "\n" +
                                    (frei ? std::string(T("trophaeen.freigeschaltet", "Freigeschaltet"))
                                          : Tf("trophaeen.fortschritt", "{0} / {1}", {std::to_string(stand), std::to_string(ziel)}));
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
}

void zeichneUebersicht(ImDrawList* d, ImVec2 a, ImVec2 b, const Werte& werte, const Fortschritt& f,
                       const FortschrittMenueDaten& daten) {
    const Stil& s = stil();
    const float m = s.mass;
    const FortschrittWerte& fw = werte.fortschritt;
    const float rand = kartenRand();
    const float luecke = std::round(12.0f * m);
    const float breite = b.x - a.x;
    const float fastH = std::round(112.0f * m);
    const float obenU = b.y - fastH - luecke; // Unterkante der beiden Spalten
    const float linksB = std::round(0.41f * breite);
    const float rechtsX = a.x + linksB + luecke;

    // --- links oben: Spielerlevel ---
    const LevelStand level = spielerLevel(fw, f.spielerXp);
    const float levelH = std::round(134.0f * m);
    {
        const ImVec2 ka(a.x, a.y), kb(a.x + linksB, a.y + levelH);
        const float y0 = karte(d, ka, kb, T("fortschritt.spielerlevel", "SPIELERLEVEL"));
        const float lx = ka.x + rand - 2.0f * m;
        schreibe(d, fett(), std::round(48.0f * m), lx, y0 - 6.0f * m, stilFarbe(s.akzent), std::to_string(level.level));
        schreibeRechts(d, normal(), s.schrift * 0.94f, kb.x - rand, y0 + 20.0f * m, stilFarbe(s.text), levelText(level));
        const float by = std::round(y0 + 50.0f * m);
        menueBalken(d, ImVec2(ka.x + rand, by), linksB - 2.0f * rand, std::round(7.0f * m), levelAnteil(level), stilFarbe(s.akzent));
        const std::string noch = level.hoechstes
                                     ? std::string(T("fortschritt.hoechstes_erreicht", "Höchstes Level erreicht."))
                                     : Tf("fortschritt.noch_xp", "Noch {0} XP bis Level {1}",
                                          {tausender(level.xpFuersLevel - level.xpImLevel), std::to_string(level.level + 1)});
        schreibe(d, normal(), s.schrift * 0.84f, ka.x + rand, by + 13.0f * m, stilFarbe(s.blass), noch);
    }

    // --- links unten: die nächsten Level, die etwas freischalten ---
    {
        const ImVec2 ka(a.x, a.y + levelH + luecke), kb(a.x + linksB, obenU);
        const float y0 = karte(d, ka, kb, T("fortschritt.naechste_freischaltungen", "NÄCHSTE FREISCHALTUNGEN"));
        const float zh = std::round(40.0f * m);
        const int zeilenMax = std::clamp(static_cast<int>((kb.y - 6.0f * m - y0) / zh), 1, 7);
        int zeile = 0;
        for (int l = level.level + 1; l <= hoechstesSpielerLevel(fw) && zeile < zeilenMax; ++l) {
            const std::vector<Freischaltung> neu = freischaltungenBei(werte, l);
            if (neu.empty()) continue;
            const float y = y0 + static_cast<float>(zeile) * zh;
            if (zeile > 0) d->AddLine(ImVec2(ka.x + rand, y), ImVec2(kb.x - rand, y), stilFarbe(s.linie, 0.45f));
            const float ty = y + 0.5f * (zh - s.schrift * 0.92f);
            schreibe(d, fett(), s.schrift * 0.86f, ka.x + rand, ty + 1.0f * m, stilFarbe(s.akzent),
                     Tf("allgemein.level_gross", "LEVEL {0}", {std::to_string(l)}));
            float x = ka.x + rand + 96.0f * m;
            const float rx = kb.x - rand;
            d->PushClipRect(ImVec2(x, y), ImVec2(rx, y + zh), true);
            for (const Freischaltung& n : neu) {
                const float sh = std::round(18.0f * m);
                // Breite Symbole (Waffen) flacher, damit sie nicht die halbe Zeile füllen.
                const float v = symbole().verhaeltnis(n.symbol);
                const float h = std::min(sh, 54.0f * m / std::max(v, 0.1f));
                menueSymbolBei(d, n.symbol.c_str(), x, y + 0.5f * (zh - h), h, stilFarbe(s.text, 0.9f));
                x += h * v + 8.0f * m;
                schreibe(d, normal(), s.schrift * 0.92f, x, ty, stilFarbe(s.text), n.name);
                x += textBreite(normal(), s.schrift * 0.92f, n.name) + 18.0f * m;
            }
            d->PopClipRect();
            ++zeile;
        }
        if (zeile == 0) schreibe(d, normal(), s.schrift * 0.92f, ka.x + rand, y0, stilFarbe(s.blass), T("fortschritt.alles_frei", "Alles ist freigeschaltet."));
    }

    // --- rechts: Aufgaben von heute, Aufgaben der Woche, Trophäen-Anhänger ---
    {
        const float totalH = obenU - a.y;
        const float trophaeenH = std::round(156.0f * m);
        const float aufgabenH = std::floor(0.5f * (totalH - trophaeenH - 2.0f * luecke));
        aufgabenKarte(d, ImVec2(rechtsX, a.y), ImVec2(b.x, a.y + aufgabenH), T("fortschritt.aufgaben_heute", "AUFGABEN HEUTE"),
                      T("fortschritt.neue_morgen", "neue ab morgen, 0:00 Uhr"), f.taeglich, werte, false);
        aufgabenKarte(d, ImVec2(rechtsX, a.y + aufgabenH + luecke), ImVec2(b.x, a.y + 2.0f * aufgabenH + luecke),
                      T("fortschritt.aufgaben_woche", "AUFGABEN DIESER WOCHE"),
                      Tf("fortschritt.neue_montag", "neue ab Montag, {0}", {datumText(montagDerWoche(daten.heute) + 7)}),
                      f.woechentlich, werte, true);
        trophaeenKarte(d, ImVec2(rechtsX, a.y + 2.0f * aufgabenH + 2.0f * luecke), ImVec2(b.x, obenU), werte, f);
    }

    // --- unten: „Fast geschafft“ mit den drei nächsten Zielen ---
    {
        const float y = b.y - fastH;
        schreibe(d, fett(), s.schrift * 0.82f, a.x, y + 2.0f * m, stilFarbe(s.blass), T("fortschritt.fast_geschafft", "FAST GESCHAFFT"));
        const float ky = std::round(y + 28.0f * m);
        const std::vector<NaechstesZiel> ziele = naechsteZiele(f, werte, 3);
        if (ziele.empty()) {
            schreibe(d, normal(), s.schrift, a.x, ky + 6.0f * m, stilFarbe(s.blass),
                     T("fortschritt.kein_ziel", "Im Moment ist kein Ziel in Reichweite."));
        }
        const float kl = std::round(12.0f * m);
        const float kbreite = std::floor((breite - 2.0f * kl) / 3.0f);
        for (std::size_t i = 0; i < ziele.size(); ++i) {
            const NaechstesZiel& z = ziele[i];
            const ImVec2 ka(a.x + static_cast<float>(i) * (kbreite + kl), ky), kb(ka.x + kbreite, b.y);
            d->AddRectFilled(ka, kb, stilFarbe(s.flaeche, 0.85f));
            d->AddRectFilled(ka, ImVec2(ka.x + std::max(2.0f, std::round(3.0f * m)), kb.y), stilFarbe(s.akzent));
            const char* symbol = z.art == NaechstesZiel::Art::SpielerLevel ? "menue_fortschritt"
                                 : z.art == NaechstesZiel::Art::WaffenLevel ? "xp"
                                 : z.art == NaechstesZiel::Art::Tarnmuster ? "slot_kosmetik"
                                                                            : "aufgabe";
            const float sh = std::round(26.0f * m);
            menueSymbolBei(d, symbol, ka.x + 18.0f * m, ka.y + 16.0f * m, sh, stilFarbe(s.akzent));
            const float tx = ka.x + 18.0f * m + sh + 14.0f * m, rx = kb.x - 16.0f * m;
            const float g = s.schrift * 0.95f;
            const float by = std::round(kb.y - 20.0f * m);
            // Der Satz darf zwei Zeilen brauchen.
            d->PushClipRect(ImVec2(tx, ka.y), ImVec2(rx, by - 6.0f * m), true);
            d->AddText(normal(), g, ImVec2(std::round(tx), std::round(ka.y + 12.0f * m)), stilFarbe(s.text), Tw(z.text).c_str(), nullptr, rx - tx);
            d->PopClipRect();
            menueBalken(d, ImVec2(tx, by), rx - tx, std::round(6.0f * m), z.anteil, stilFarbe(s.akzent));
        }
    }
}

// ===================================================================================================
// Reiter 1: Waffen
// ===================================================================================================

void zeichneWaffen(ImDrawList* d, ImVec2 a, ImVec2 b, const Werte& werte, const Fortschritt& f, int& gewaehlt, int& tarnFilter) {
    const Stil& s = stil();
    const float m = s.mass;
    const FortschrittWerte& fw = werte.fortschritt;
    const float rand = kartenRand();
    const float luecke = std::round(16.0f * m);
    const int meist = meistgespielteWaffe(f);
    if (gewaehlt < 0 || gewaehlt >= WAFFEN_ANZAHL) gewaehlt = meist >= 0 ? meist : 0;

    // --- links: alle Waffen, nach Kategorie geordnet (rollt, sobald es viele werden) ---
    const float listeB = std::round(318.0f * m);
    const ImVec2 la(a.x, a.y), lb(a.x + listeB, b.y);
    d->AddRectFilled(la, lb, stilFarbe(s.flaeche, 0.55f));
    d->AddRect(la, lb, stilFarbe(s.linie, 0.55f));
    ImGui::SetCursorScreenPos(ImVec2(la.x + 1.0f, la.y + 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    if (ImGui::BeginChild("##fortschritt_waffenliste", ImVec2(listeB - 2.0f, lb.y - la.y - 2.0f), false)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float breite = ImGui::GetContentRegionAvail().x;
        const float zh = std::round(52.0f * m);
        for (int kat = 0; kat < KATEGORIE_ANZAHL; ++kat) {
            const WaffenKategorie kategorie = static_cast<WaffenKategorie>(kat);
            bool kopf = false;
            for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
                const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
                if (waffenKategorie(klasse) != kategorie) continue;
                if (!kopf) {
                    kopf = true;
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    ImGui::Dummy(ImVec2(breite, std::round(30.0f * m)));
                    schreibe(dl, fett(), s.schrift * 0.78f, p.x + 14.0f * m, p.y + 10.0f * m, stilFarbe(s.blass), Tw(kategorieName(kategorie)));
                }
                const bool offen = waffeFrei(werte, f, klasse);
                const bool an = gewaehlt == k;
                const ImVec2 p = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton((std::string("##fw_") + waffenKennung(klasse)).c_str(), ImVec2(breite, zh))) gewaehlt = k;
                const bool ueber = ImGui::IsItemHovered();
                const float t = stilWeich(ImGui::GetItemID(), an ? 1.0f : (ueber ? 0.5f : 0.0f));
                const ImVec2 q(p.x + breite, p.y + zh);
                if (t > 0.01f) {
                    const ImVec4 mix(s.flaeche.x + (s.akzent.x - s.flaeche.x) * 0.22f, s.flaeche.y + (s.akzent.y - s.flaeche.y) * 0.22f,
                                     s.flaeche.z + (s.akzent.z - s.flaeche.z) * 0.22f, 1.0f);
                    dl->AddRectFilled(p, q, stilFarbe(mix, 0.95f * t));
                }
                if (an) dl->AddRectFilled(p, ImVec2(p.x + std::max(2.0f, std::round(3.0f * m)), q.y), stilFarbe(s.akzent));
                const ImU32 farbe = !offen ? stilFarbe(s.blass, 0.6f) : (an ? stilFarbe(s.akzentHell) : stilFarbe(s.text));
                // Das Symbol passt sich in sein Feld ein (lange Waffen flacher, kurze höher).
                const float feldB = std::round(92.0f * m), feldH = std::round(24.0f * m);
                const float v = symbole().verhaeltnis(waffenSymbolName(klasse));
                const float sh = std::min(feldH, feldB / std::max(v, 0.1f));
                menueSymbolBei(dl, waffenSymbolName(klasse), p.x + 14.0f * m + 0.5f * (feldB - sh * v), p.y + 0.5f * (zh - sh), sh, farbe);
                const float tx = p.x + 14.0f * m + feldB + 14.0f * m;
                const float kleinG = s.schrift * 0.8f;
                const int gesamtN = static_cast<int>(fw.tarnmuster.size());
                const int freiN = offen ? tarnFreiAnzahl(werte, f, klasse) : 0;
                const std::string zaehler = std::to_string(freiN) + "/" + std::to_string(gesamtN);
                const float shTarn = std::round(15.0f * m);
                const float sbTarn = symbole().breite("slot_kosmetik", shTarn);
                const float zaehlerB = gesamtN > 0 ? (textBreite(fett(), kleinG, zaehler) + sbTarn + 5.0f * m) : 0.0f;
                const float rechtsRand = offen
                                             ? (q.x - 14.0f * m - zaehlerB - 8.0f * m)
                                             : (q.x - 14.0f * m - std::round(17.0f * m) - 8.0f * m);
                schreibe(dl, an ? fett() : normal(), s.schrift, tx, p.y + 6.0f * m, farbe,
                         kuerze(an ? fett() : normal(), s.schrift, Tw(werte.grundwaffe(klasse).name), std::max(40.0f, rechtsRand - tx)));
                if (offen) {
                    schreibe(dl, normal(), kleinG, tx, p.y + 6.0f * m + s.schrift + 1.0f * m, stilFarbe(s.blass),
                             Tf("allgemein.level_lang", "Level {0}", {std::to_string(waffenLevel(fw, f.waffe(klasse).xp).level)}));
                    // Kompakte Tarnmuster-Anzeige: Symbol + „12/28“.
                    if (gesamtN > 0) {
                        const ImU32 tarnFarbe = freiN >= gesamtN ? stilFarbe(s.gut) : (freiN > 0 ? stilFarbe(s.akzentHell) : stilFarbe(s.blass));
                        const ImU32 symFarbe = freiN >= gesamtN ? stilFarbe(s.gut) : (freiN > 0 ? stilFarbe(s.akzent) : stilFarbe(s.blass, 0.75f));
                        const float rx = q.x - 14.0f * m;
                        schreibeRechts(dl, fett(), kleinG, rx, p.y + 0.5f * (zh - kleinG), tarnFarbe, zaehler);
                        const float sx = rx - textBreite(fett(), kleinG, zaehler) - sbTarn - 5.0f * m;
                        menueSymbolBei(dl, "slot_kosmetik", sx, p.y + 0.5f * (zh - shTarn), shTarn, symFarbe);
                    }
                    if (ueber && gesamtN > 0) {
                        ImGui::SetTooltip("%s", Tf("fortschritt.tarn_liste_tip", "{0}\n{1} von {2} Tarnmustern frei",
                                                   {Tw(werte.grundwaffe(klasse).name), std::to_string(freiN), std::to_string(gesamtN)})
                                                    .c_str());
                    }
                } else {
                    schreibe(dl, normal(), kleinG, tx, p.y + 6.0f * m + s.schrift + 1.0f * m, stilFarbe(s.blass, 0.8f),
                             Tf("allgemein.ab_spielerlevel", "ab Spielerlevel {0}",
                                {std::to_string(fw.waffeAbLevel[static_cast<std::size_t>(k)])}));
                    const float lh = std::round(17.0f * m);
                    menueSymbolBei(dl, "schloss", q.x - 14.0f * m - lh, p.y + 0.5f * (zh - lh), lh, stilFarbe(s.blass, 0.8f));
                }
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    // --- rechts: alles zur gewählten Waffe ---
    const WaffenKlasse klasse = static_cast<WaffenKlasse>(gewaehlt);
    const WaffenFortschritt& wf = f.waffe(klasse);
    const bool offen = waffeFrei(werte, f, klasse);
    const LevelStand wl = waffenLevel(fw, wf.xp);
    const float x0 = lb.x + luecke;
    const float kopfH = std::round(140.0f * m), zahlenH = std::round(150.0f * m);

    // Kopf: Symbol, Name, Level, XP-Balken, was das nächste Level bringt.
    {
        const ImVec2 ka(x0, a.y), kb(b.x, a.y + kopfH);
        d->AddRectFilled(ka, kb, stilFarbe(s.flaeche, 0.55f));
        d->AddRect(ka, kb, stilFarbe(s.linie, 0.55f));
        const float feldB = std::round(250.0f * m), feldH = std::round(64.0f * m);
        const float v = symbole().verhaeltnis(waffenSymbolName(klasse));
        const float sh = std::min(feldH, feldB / std::max(v, 0.1f));
        menueSymbolBei(d, waffenSymbolName(klasse), ka.x + rand + 0.5f * (feldB - sh * v), ka.y + 0.5f * (kopfH - sh), sh,
                       stilFarbe(offen ? s.text : s.blass, offen ? 1.0f : 0.6f));
        const float tx = ka.x + rand + feldB + 26.0f * m, rx = kb.x - rand;
        const float nameG = std::round(s.schrift * 1.5f);
        const std::string name = Tw(werte.grundwaffe(klasse).name);
        schreibe(d, fett(), nameG, tx, ka.y + 16.0f * m, stilFarbe(s.text), name);
        float nx = tx + textBreite(fett(), nameG, name) + 16.0f * m;
        const float ny = ka.y + 16.0f * m + nameG - s.schrift - 3.0f * m; // kleinere Schrift auf derselben Grundlinie
        if (offen) {
            const std::string lv = Tf("allgemein.level_gross", "LEVEL {0}", {std::to_string(wl.level)});
            schreibe(d, fett(), s.schrift, nx, ny, stilFarbe(s.akzent), lv);
            nx += textBreite(fett(), s.schrift, lv) + 16.0f * m;
            if (gewaehlt == meist) schreibe(d, normal(), s.schrift * 0.86f, nx, ny + 2.0f * m, stilFarbe(s.blass), T("fortschritt.meistgespielt", "·  meistgespielt"));
            schreibeRechts(d, normal(), s.schrift, rx, ny, stilFarbe(s.text), levelText(wl));
        } else {
            const float lh = std::round(18.0f * m);
            menueSymbolBei(d, "schloss", nx, ny + 2.0f * m, lh, stilFarbe(s.akzent));
            schreibe(d, fett(), s.schrift, nx + lh + 8.0f * m, ny, stilFarbe(s.akzentHell),
                     Tf("allgemein.ab_spielerlevel", "ab Spielerlevel {0}",
                        {std::to_string(fw.waffeAbLevel[static_cast<std::size_t>(gewaehlt)])}));
        }
        const float by = std::round(ka.y + 16.0f * m + nameG + 14.0f * m);
        menueBalken(d, ImVec2(tx, by), rx - tx, std::round(8.0f * m), offen ? levelAnteil(wl) : 0.0f, stilFarbe(s.akzent));
        const float zy = by + 20.0f * m;
        if (!offen) {
            schreibe(d, normal(), s.schrift * 0.95f, tx, zy, stilFarbe(s.blass), T("fortschritt.waffe_noch_gesperrt", "Die Waffe ist noch gesperrt."));
        } else if (wl.hoechstes) {
            schreibe(d, normal(), s.schrift * 0.95f, tx, zy, stilFarbe(s.blass), T("fortschritt.alle_teile_frei", "Alle Teile sind frei."));
        } else {
            const std::string vor = Tf("fortschritt.level_bringt", "Level {0} bringt", {std::to_string(wl.level + 1)});
            schreibe(d, normal(), s.schrift * 0.95f, tx, zy, stilFarbe(s.blass), vor);
            const float vx = tx + textBreite(normal(), s.schrift * 0.95f, vor) + 12.0f * m;
            const std::string teile = teileBei(werte, klasse, wl.level + 1);
            schreibe(d, normal(), s.schrift * 0.95f, vx, zy, stilFarbe(s.text),
                     kuerze(normal(), s.schrift * 0.95f, teile.empty() ? std::string(T("fortschritt.nur_xp", "nur XP")) : teile, rx - vx));
        }
    }

    // Tarnmuster: scrollbares 4-Spalten-Kachel-Raster mit optionalem Kategorie-Filter in der Kopfzeile.
    const float tarnY = a.y + kopfH + luecke;
    const float tarnU = b.y - zahlenH - luecke;
    {
        const ImVec2 ka(x0, tarnY), kb(b.x, tarnU);
        const std::size_t n = fw.tarnmuster.size();
        const char* titel = T("fortschritt.tarnmuster", "TARNMUSTER");
        const std::string standText = n > 0 ? Tf("fortschritt.von_n_frei", "{0} von {1} frei",
                                                 {std::to_string(tarnFreiAnzahl(werte, f, klasse)), std::to_string(n)})
                                            : std::string();
        const float y0 = karte(d, ka, kb, titel, standText);

        tarnFilter = std::clamp(tarnFilter, -1, SKIN_KATEGORIE_ANZAHL - 1);
        if (n > 0) {
            // Kompakte Kategorie-Filterzeile in der Karten-Kopfzeile zwischen Titel und „X von Y frei“.
            const float kopfG = s.schrift * 0.82f;
            const float titelRechts = ka.x + rand + textBreite(fett(), kopfG, titel) + 16.0f * m;
            const float standLinks = kb.x - rand - (standText.empty() ? 0.0f : textBreite(normal(), kopfG, standText) + 16.0f * m);
            const float filterPlatz = standLinks - titelRechts;
            if (filterPlatz > 160.0f * m) {
                constexpr int PILL_ANZAHL = SKIN_KATEGORIE_ANZAHL + 1;
                const float gap = std::round(4.0f * m);
                const float padX = std::round(10.0f * m);
                float pillG = s.schrift * 0.76f;
                const char* labels[PILL_ANZAHL];
                float pb[PILL_ANZAHL];
                float gesamtB = 0.0f;
                for (int i = 0; i < PILL_ANZAHL; ++i) {
                    labels[i] = skinKategorieFilterKurz(i - 1);
                    pb[i] = std::round(textBreite(fett(), pillG, labels[i]) + padX);
                    gesamtB += pb[i] + (i > 0 ? gap : 0.0f);
                }
                if (gesamtB > filterPlatz && gesamtB > 1.0f) {
                    const float skal = std::max(0.72f, filterPlatz / gesamtB);
                    pillG *= skal;
                    gesamtB = 0.0f;
                    for (int i = 0; i < PILL_ANZAHL; ++i) {
                        pb[i] = std::round(textBreite(fett(), pillG, labels[i]) + padX * skal);
                        gesamtB += pb[i] + (i > 0 ? gap : 0.0f);
                    }
                }
                const float pillH = std::round(22.0f * m);
                const float pillY = std::round(ka.y + 12.0f * m + 0.5f * (kopfG - pillH));
                float px = std::max(titelRechts, standLinks - gesamtB);
                for (int i = 0; i < PILL_ANZAHL; ++i) {
                    const int filt = i - 1;
                    const ImVec2 pa(px, pillY), pc(px + pb[i], pillY + pillH);
                    ImGui::SetCursorScreenPos(pa);
                    ImGui::PushID(6100 + i);
                    const bool klick = ImGui::InvisibleButton("##ft_kat", ImVec2(pb[i], pillH));
                    ImGui::PopID();
                    if (klick) tarnFilter = filt;
                    const bool aktiv = tarnFilter == filt;
                    const bool ueber = ImGui::IsItemHovered();
                    const float t = stilWeich(ImGui::GetItemID(), aktiv ? 1.0f : (ueber ? 0.5f : 0.0f));
                    const ImVec4 bg = aktiv ? ImVec4(s.flaeche.x + (s.akzent.x - s.flaeche.x) * 0.24f, s.flaeche.y + (s.akzent.y - s.flaeche.y) * 0.24f,
                                                     s.flaeche.z + (s.akzent.z - s.flaeche.z) * 0.24f, 0.96f)
                                            : ImVec4(s.flaeche.x, s.flaeche.y, s.flaeche.z, 0.55f + 0.30f * t);
                    d->AddRectFilled(pa, pc, stilFarbe(bg), 3.0f * m);
                    d->AddRect(pa, pc, stilFarbe(aktiv ? s.akzent : s.linie, aktiv ? 0.9f : 0.4f + 0.35f * t), 3.0f * m);
                    schreibeMitte(d, fett(), pillG, 0.5f * (pa.x + pc.x), pa.y + 0.5f * (pillH - pillG),
                                  stilFarbe(aktiv ? s.akzentHell : (ueber ? s.text : s.blass)), labels[i]);
                    if (ueber && filt >= 0) {
                        ImGui::SetTooltip("%s", Tw(skinKategorieName(static_cast<SkinKategorie>(filt))));
                    }
                    px += pb[i] + gap;
                }
            }
        }

        if (n == 0) {
            schreibe(d, normal(), s.schrift, ka.x + rand, y0, stilFarbe(s.blass), T("fortschritt.keine_tarnmuster", "Keine Tarnmuster."));
        } else {
            std::vector<const TarnAufgabe*> sichtbar;
            sichtbar.reserve(n);
            for (const TarnAufgabe& t : fw.tarnmuster) {
                if (tarnFilter >= 0) {
                    const AttachmentWerte* att = findeTarnAttachment(werte, klasse, t.teil);
                    if (!att || static_cast<int>(att->skinKategorie) != tarnFilter) continue;
                }
                sichtbar.push_back(&t);
            }

            const float rasterX = ka.x + rand;
            const float rasterY = y0 + 2.0f * m;
            const float rasterB = kb.x - ka.x - 2.0f * rand;
            const float rasterH = std::max(40.0f * m, kb.y - 10.0f * m - rasterY);
            ImGui::SetCursorScreenPos(ImVec2(rasterX, rasterY));
            if (ImGui::BeginChild("##tarn_raster", ImVec2(rasterB, rasterH), false)) {
                ImDrawList* cdl = ImGui::GetWindowDrawList();
                const float availB = ImGui::GetContentRegionAvail().x;
                if (sichtbar.empty()) {
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    schreibe(cdl, normal(), s.schrift, p.x, p.y + 6.0f * m, stilFarbe(s.blass),
                             T("fortschritt.keine_tarnmuster_kat", "Keine Tarnmuster in dieser Kategorie."));
                } else {
                    constexpr int PRO_ZEILE = 4;
                    const float kl = std::round(10.0f * m);
                    const float tb = std::floor((availB - kl * static_cast<float>(PRO_ZEILE - 1)) / static_cast<float>(PRO_ZEILE));
                    const float th = std::round(118.0f * m);
                    const ImVec2 start = ImGui::GetCursorScreenPos();
                    for (std::size_t i = 0; i < sichtbar.size(); ++i) {
                        const TarnAufgabe& t = *sichtbar[i];
                        const TarnStand ts = tarnStand(werte, f, klasse, t);
                        const AttachmentWerte* att = findeTarnAttachment(werte, klasse, t.teil);
                        const int spalte = static_cast<int>(i % PRO_ZEILE);
                        const int reihe = static_cast<int>(i / PRO_ZEILE);
                        const ImVec2 ta(start.x + static_cast<float>(spalte) * (tb + kl), start.y + static_cast<float>(reihe) * (th + kl));
                        const ImVec2 tc(ta.x + tb, ta.y + th);
                        const float mx = 0.5f * (ta.x + tc.x);
                        // An einer gesperrten Waffe zählt noch nichts (goldAlle zählt über alle Waffen und läuft trotzdem).
                        const bool laeuft = !ts.frei && ts.bereit && (offen || t.goldAlle);
                        cdl->AddRectFilled(ta, tc, stilFarbe(s.flaeche, ts.frei || laeuft ? 0.90f : 0.50f));
                        cdl->AddRect(ta, tc, stilFarbe(ts.frei ? s.gut : (laeuft ? s.akzent : s.linie), ts.frei ? 0.55f : (laeuft ? 0.40f : 0.35f)));
                        // Farbiger Balken oben in der Skin-Farbe.
                        const float balkenH = std::max(3.0f, std::round(4.0f * m));
                        const ImU32 skinFarbe = (att && att->hatFarbe)
                                                    ? rgbZuImU32(att->farbe, ts.frei || laeuft ? 1.0f : 0.45f)
                                                    : stilFarbe(ts.frei ? s.gut : (laeuft ? s.akzent : s.linie), ts.frei || laeuft ? 1.0f : 0.85f);
                        cdl->AddRectFilled(ta, ImVec2(tc.x, ta.y + balkenH), skinFarbe);

                        const std::string name = tarnName(werte, klasse, t.teil);
                        const float nameG = s.schrift * 0.94f;
                        schreibeMitte(cdl, fett(), nameG, mx, ta.y + 11.0f * m, stilFarbe(ts.frei || laeuft ? s.text : s.blass),
                                      kuerze(fett(), nameG, name, tb - 12.0f * m));

                        const float my = ta.y + 0.48f * th;
                        if (ts.frei) {
                            const float sh = std::round(24.0f * m);
                            const float sbHaken = symbole().breite("haken", sh);
                            const std::string freiTxt = T("fortschritt.frei", "frei");
                            const float fg = s.schrift * 0.92f;
                            const float gesB = sbHaken + 7.0f * m + textBreite(fett(), fg, freiTxt);
                            const float fx = mx - 0.5f * gesB;
                            menueSymbolBei(cdl, "haken", fx, my - 0.5f * sh, sh, stilFarbe(s.gut));
                            schreibe(cdl, fett(), fg, fx + sbHaken + 7.0f * m, my - 0.5f * fg, stilFarbe(s.gut), freiTxt);
                        } else if (laeuft) {
                            const float zg = std::round(s.schrift * 1.18f);
                            schreibeMitte(cdl, fett(), zg, mx, my - 0.5f * zg - 6.0f * m, stilFarbe(s.akzentHell),
                                          tausender(ts.stand) + " / " + tausender(ts.ziel));
                            menueBalken(cdl, ImVec2(ta.x + 12.0f * m, std::round(my + 0.5f * zg)), tb - 24.0f * m, std::round(5.0f * m),
                                        static_cast<float>(ts.stand) / static_cast<float>(ts.ziel), stilFarbe(s.akzent));
                        } else {
                            menueSymbolMitte(cdl, "schloss", mx, my, std::round(24.0f * m), stilFarbe(s.blass, 0.75f));
                        }

                        // Unten: Bedingung (und bei gesperrten: was vorher kommt).
                        const float kg = s.schrift * 0.78f;
                        const std::string bedingung = tarnBedingung(werte, klasse, t);
                        const bool gesperrt = !ts.frei && !laeuft;
                        const float zeile2 = gesperrt ? kg + 2.0f * m : 0.0f;
                        schreibeMitte(cdl, normal(), kg, mx, tc.y - 9.0f * m - kg - zeile2, stilFarbe(ts.frei || gesperrt ? s.blass : s.text),
                                      kuerze(normal(), kg, bedingung, tb - 10.0f * m));
                        if (gesperrt) {
                            schreibeMitte(cdl, normal(), kg * 0.92f, mx, tc.y - 9.0f * m - kg, stilFarbe(s.blass, 0.75f),
                                          kuerze(normal(), kg * 0.92f,
                                                 !offen && !t.goldAlle ? T("werkbank.waffe_gesperrt", "Waffe gesperrt")
                                                                       : T("fortschritt.erst_davor", "erst die Muster davor"),
                                                 tb - 10.0f * m));
                        }
                        if (ueberFlaeche(ta, tc)) {
                            std::string hinweis = t.goldAlle ? Tf("fortschritt.tarn_tip_alle", "{0}: {1}.", {name, bedingung})
                                                             : Tf("fortschritt.tarn_tip_waffe", "{0}: {1} mit dieser Waffe.", {name, bedingung});
                            if (att) hinweis += std::string("\n") + Tw(skinKategorieName(att->skinKategorie));
                            if (ts.frei) hinweis += T("fortschritt.tarn_tip_frei", "\nAn dieser Waffe frei.");
                            if (!t.goldAlle && !t.nach.empty()) {
                                std::string davor;
                                for (const std::string& v : t.nach) davor += (davor.empty() ? "" : ", ") + tarnName(werte, klasse, v);
                                hinweis += Tf("fortschritt.tarn_tip_vorher", "\nZählt erst, wenn an dieser Waffe frei sind: {0}.", {davor});
                            }
                            if (t.goldAlle) hinweis += T("fortschritt.tarn_tip_gilt_alle", "\nGilt dann für alle Waffen.");
                            ImGui::SetTooltip("%s", hinweis.c_str());
                        }
                    }
                    const std::size_t reihen = (sichtbar.size() + PRO_ZEILE - 1) / PRO_ZEILE;
                    const float gesamtH = static_cast<float>(reihen) * (th + kl) - kl + 4.0f * m;
                    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + gesamtH));
                    ImGui::Dummy(ImVec2(1.0f, 1.0f));
                }
            }
            ImGui::EndChild();
        }
    }

    // Zahlen dieser Waffe.
    {
        const float y = b.y - zahlenH;
        schreibe(d, fett(), s.schrift * 0.82f, x0, y + 2.0f * m, stilFarbe(s.blass), T("fortschritt.zahlen", "ZAHLEN"));
        const float ky = std::round(y + 28.0f * m);
        const float kl = std::round(10.0f * m);
        const float kb = std::floor((b.x - x0 - 2.0f * kl) / 3.0f);
        const float kh = b.y - ky;
        const ImU32 hell = stilFarbe(s.text);
        const char* seitKurzem = T("fortschritt.seit_kurzem_waffe",
                                   "Zählt erst seit diesem Stand des Spiels (vorher wurde das je Waffe nicht mitgezählt).\n"
                                   "Mit dieser Waffe gibt es seitdem noch keine Zahlen.");
        ImGui::SetCursorScreenPos(ImVec2(x0, ky));
        menueKachel("kill", tausender(wf.kills), T("fortschritt.kills", "Kills"), kb, kh, hell);
        ImGui::SetCursorScreenPos(ImVec2(x0 + kb + kl, ky));
        const int gezaehlt = wf.kills - wf.killsVorKopfzaehlung; // Kills, seit Kopfschüsse je Waffe gezählt werden
        menueKachel("kopfschuss", gezaehlt > 0 ? std::to_string(static_cast<int>(std::lround(100.0 * wf.kopfKills / gezaehlt))) + " %" : std::string("–"),
                    T("fortschritt.kopfschuss_quote", "Kopfschuss-Quote"), kb, kh, hell);
        if (ImGui::IsItemHovered()) {
            if (gezaehlt > 0) {
                ImGui::SetTooltip("%s", Tf("fortschritt.kopfschuss_tip_waffe", "{0} Kopfschuss-Kills bei {1} Kills",
                                           {tausender(wf.kopfKills), tausender(gezaehlt)})
                                            .c_str());
            } else {
                ImGui::SetTooltip("%s", seitKurzem);
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(x0 + 2.0f * (kb + kl), ky));
        menueKachel("ziel", wf.schuesse > 0 ? std::to_string(static_cast<int>(std::lround(100.0 * wf.treffer / wf.schuesse))) + " %" : std::string("–"),
                    T("fortschritt.treffsicherheit", "Treffsicherheit"), kb, kh, hell);
        if (ImGui::IsItemHovered()) {
            if (wf.schuesse > 0) {
                ImGui::SetTooltip("%s", Tf("fortschritt.treffer_tip_waffe", "{0} Treffer bei {1} Schüssen",
                                           {tausender(wf.treffer), tausender(wf.schuesse)})
                                            .c_str());
            } else {
                ImGui::SetTooltip("%s", seitKurzem);
            }
        }
    }
}

// ===================================================================================================
// Reiter 2: Statistik
// ===================================================================================================

void zeichneStatistik(ImDrawList* d, ImVec2 a, ImVec2 b, const Fortschritt& f) {
    const Stil& s = stil();
    const float m = s.mass;
    const Statistik& st = f.statistik;
    const float breite = b.x - a.x;
    const float titelG = s.schrift * 0.82f;

    // --- Bestwerte: acht Kacheln in zwei Reihen ---
    schreibe(d, fett(), titelG, a.x, a.y + 2.0f * m, stilFarbe(s.blass), T("fortschritt.bestwerte", "BESTWERTE"));
    const float ky = std::round(a.y + 28.0f * m);
    const float kl = std::round(8.0f * m);
    const float kb = std::floor((breite - 3.0f * kl) / 4.0f);
    const float kh = std::round(112.0f * m);
    {
        const int minuten = static_cast<int>(st.spielzeit / 60.0);
        const std::string spielzeit = std::to_string(minuten / 60) + " h " + (minuten % 60 < 10 ? "0" : "") + std::to_string(minuten % 60) + " min";
        const int quote = st.kills > 0 ? static_cast<int>(std::lround(100.0 * st.kopfschuesse / st.kills)) : 0;
        const ImU32 hell = stilFarbe(s.text), akz = stilFarbe(s.akzent);
        // Diese beiden Bestwerte gibt es erst seit M5d: Solange nichts gezählt ist, steht dort ein Strich statt einer 0.
        const char* seitKurzem = T("fortschritt.seit_kurzem_stat", "Zählt erst seit diesem Stand des Spiels (vorher wurde das nicht mitgezählt).");
        const bool killsOffen = st.besteKills == 0 && st.runden > 0;
        const bool trefferOffen = st.laengsterTreffer <= 0.0f && st.runden > 0;
        auto ort = [&](int spalte, int reihe) {
            ImGui::SetCursorScreenPos(ImVec2(a.x + static_cast<float>(spalte) * (kb + kl), ky + static_cast<float>(reihe) * (kh + kl)));
        };
        ort(0, 0);
        menueKachel("pokal", std::to_string(st.besteWelle), T("fortschritt.beste_welle", "Beste Welle"), kb, kh, akz, true);
        ort(1, 0);
        menueKachel("kill", killsOffen ? std::string("–") : std::to_string(st.besteKills),
                    T("fortschritt.meiste_kills_runde", "Meiste Kills in einer Runde"), kb, kh, hell);
        if (killsOffen && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", seitKurzem);
        ort(2, 0);
        menueKachel("serie", std::to_string(st.besteSerie), T("fortschritt.laengste_serie", "Längste Serie"), kb, kh, hell);
        ort(3, 0);
        menueKachel("medaille_weitschuss", trefferOffen ? std::string("–") : std::to_string(static_cast<int>(std::lround(st.laengsterTreffer))) + " m",
                    T("fortschritt.laengster_treffer", "Längster Treffer"), kb, kh, hell);
        if (trefferOffen && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", seitKurzem);
        ort(0, 1);
        menueKachel("uhr", spielzeit, T("fortschritt.spielzeit", "Spielzeit"), kb, kh, hell);
        ort(1, 1);
        menueKachel("menue_nochmal", tausender(st.runden), T("fortschritt.runden", "Runden"), kb, kh, hell);
        ort(2, 1);
        menueKachel("kill", tausender(st.kills), T("fortschritt.kills_insgesamt", "Kills insgesamt"), kb, kh, hell);
        ort(3, 1);
        menueKachel("kopfschuss", std::to_string(quote) + " %", T("fortschritt.kopfschuss_quote", "Kopfschuss-Quote"), kb, kh, akz);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Tf("fortschritt.kopfschuss_tip_gesamt", "{0} Kopfschüsse bei {1} Kills",
                                       {tausender(st.kopfschuesse), tausender(st.kills)})
                                        .c_str());
        }
    }

    // --- Medaillen-Vitrine: alle zehn; errungene farbig mit Zähler, nie geschaffte ausgegraut ---
    const float my = std::round(ky + 2.0f * kh + kl + 24.0f * m);
    int errungen = 0;
    for (int i = 0; i < MEDAILLEN_ANZAHL; ++i) errungen += st.medaillen[static_cast<std::size_t>(i)] > 0 ? 1 : 0;
    schreibe(d, fett(), titelG, a.x, my + 2.0f * m, stilFarbe(s.blass), T("fortschritt.medaillen_vitrine", "MEDAILLEN-VITRINE"));
    schreibeRechts(d, normal(), titelG, b.x, my + 2.0f * m, stilFarbe(s.blass),
                   Tf("fortschritt.medaillen_stand", "{0} von {1} errungen  ·  Die Maus auf einer Medaille zeigt, wofür es sie gibt",
                      {std::to_string(errungen), std::to_string(MEDAILLEN_ANZAHL)}));
    const float vy = std::round(my + 28.0f * m);
    const float vitrineH = std::max(140.0f * m, b.y - vy);
    ImGui::SetCursorScreenPos(ImVec2(a.x, vy));
    ImGui::BeginChild("medaillen_vitrine", ImVec2(breite, vitrineH), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    ImDrawList* vzl = ImGui::GetWindowDrawList();
    const float nutzBreite = std::max(200.0f, ImGui::GetContentRegionAvail().x);
    const int proZeile = 6;
    const int reihen = (MEDAILLEN_ANZAHL + proZeile - 1) / proZeile;
    const float zb = std::floor((nutzBreite - kl * static_cast<float>(proZeile - 1)) / static_cast<float>(proZeile));
    const float zh = std::round(112.0f * m);
    const float r = std::round(std::min(28.0f * m, 0.25f * zh));
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    for (int i = 0; i < MEDAILLEN_ANZAHL; ++i) {
        const Medaille md = static_cast<Medaille>(i);
        const int anzahl = st.medaillen[static_cast<std::size_t>(i)];
        const ImVec2 za(p0.x + static_cast<float>(i % proZeile) * (zb + kl), p0.y + static_cast<float>(i / proZeile) * (zh + kl));
        const ImVec2 zc(za.x + zb, za.y + zh);
        const float mx = 0.5f * (za.x + zc.x);
        vzl->AddRectFilled(za, zc, stilFarbe(s.flaeche, anzahl > 0 ? 0.85f : 0.45f));
        const float ay = za.y + 0.40f * zh;
        menueAbzeichen(vzl, md, mx, ay, r, anzahl <= 0);
        const char* name = Tw(medaillenName(md));
        const float g = s.schrift * 0.82f;
        schreibeMitte(vzl, normal(), g, mx, zc.y - g - 10.0f * m, stilFarbe(anzahl > 0 ? s.text : s.blass, anzahl > 0 ? 1.0f : 0.7f), name);
        if (anzahl > 0) schreibe(vzl, fett(), s.schrift, mx + r + 6.0f * m, ay - 0.5f * s.schrift, stilFarbe(s.akzentHell), "×" + tausender(anzahl));
        if (ueberFlaeche(za, zc)) {
            const std::string titel = std::string(name) + " · " + medaillenStufeName(md);
            if (anzahl > 0) {
                ImGui::SetTooltip("%s", Tf("fortschritt.medaille_errungen_tip", "{0}\n{1}\n{2}-mal errungen",
                                           {titel, medaillenErklaerung(md), tausender(anzahl)})
                                            .c_str());
            } else {
                ImGui::SetTooltip("%s", Tf("fortschritt.medaille_offen_tip", "{0} (noch nie geschafft)\n{1}",
                                           {titel, medaillenErklaerung(md)})
                                            .c_str());
            }
        }
    }
    ImGui::Dummy(ImVec2(nutzBreite, static_cast<float>(reihen) * (zh + kl)));
    ImGui::EndChild();
}

} // namespace

FortschrittMenueErgebnis Menue::zeichneFortschritt(const FortschrittMenueDaten& daten) {
    FortschrittMenueErgebnis ergebnis;
    if (!bereit_) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 bild = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(bild);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##fortschritt_voll", nullptr, VOLLFLAECHE);
    ImGui::PopStyleVar(2);

    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    }
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);

    // Hintergrund abdunkeln, damit die Tafel ruhig lesbar bleibt.
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + bild.x, vp->Pos.y + bild.y), IM_COL32(4, 6, 9, static_cast<int>(190.0f * einblenden)));

    // Haupttafel in der Mitte; alle Maße hängen an der Fensterhöhe, deshalb passt derselbe Aufbau in jede Auflösung.
    const float tafelB = std::round(std::min(1240.0f * m, bild.x * 0.94f));
    const float tafelH = std::round(std::min(820.0f * m, bild.y * 0.90f));
    const ImVec2 ta(std::round(vp->Pos.x + 0.5f * (bild.x - tafelB)), std::round(vp->Pos.y + 0.5f * (bild.y - tafelH)));
    const ImVec2 tb(ta.x + tafelB, ta.y + tafelH);
    stilTafel(d, ta, tb, 0.95f);

    const float rand = std::round(28.0f * m);
    const float innenB = tafelB - 2.0f * rand;

    // --- Kopfzeile: Titel und Hinweis rechts ---
    const float titelG = std::round(40.0f * m);
    d->AddText(s.fett, titelG, ImVec2(ta.x + rand, ta.y + std::round(20.0f * m)), stilFarbe(s.text), T("fortschritt.titel", "FORTSCHRITT"));
    const float strichY = ta.y + std::round(20.0f * m) + titelG * 1.04f;
    d->AddRectFilled(ImVec2(ta.x + rand, strichY), ImVec2(ta.x + rand + 86.0f * m, strichY + std::round(4.0f * m)), stilFarbe(s.akzent));
    const char* hinweis = daten.imKoop ? T("allgemein.koop_warnung_kurz", "KOOP: DIE RUNDE LÄUFT WEITER")
                                       : T("allgemein.esc_schliesst", "Esc schließt");
    const ImVec2 hm = s.normal->CalcTextSizeA(s.schrift * 0.88f, 10000.0f, 0.0f, hinweis);
    d->AddText(daten.imKoop ? s.fett : s.normal, s.schrift * 0.88f, ImVec2(tb.x - rand - hm.x, ta.y + std::round(32.0f * m)),
               stilFarbe(daten.imKoop ? s.schlecht : s.blass), hinweis);

    const bool hatStand = daten.werte && daten.fortschritt && daten.werte->fortschritt.geladen && !daten.sandkasten;
    const float reiterY = strichY + std::round(18.0f * m);
    const float reiterH = std::round(42.0f * m);
    const float fussH = std::round(64.0f * m);
    fortschrittReiter_ = std::clamp(fortschrittReiter_, 0, REITER_ANZAHL - 1);

    if (hatStand) {
        // --- Drei Reiter-Knöpfe ---
        const float reiterLuecke = std::round(8.0f * m);
        const float reiterB = std::floor((innenB - static_cast<float>(REITER_ANZAHL - 1) * reiterLuecke) / static_cast<float>(REITER_ANZAHL));
        for (int r = 0; r < REITER_ANZAHL; ++r) {
            const ImVec2 ra(ta.x + rand + static_cast<float>(r) * (reiterB + reiterLuecke), reiterY);
            const ImVec2 rb(ra.x + reiterB, ra.y + reiterH);
            ImGui::SetCursorScreenPos(ra);
            ImGui::PushID(r);
            const bool klick = ImGui::InvisibleButton("##reiter", ImVec2(reiterB, reiterH));
            const bool aktiv = fortschrittReiter_ == r;
            const bool ueber = ImGui::IsItemHovered();
            const float t = stilWeich(ImGui::GetItemID(), aktiv ? 1.0f : (ueber ? 0.45f : 0.0f));
            const ImVec4 bg = aktiv ? ImVec4(s.flaeche.x + (s.akzent.x - s.flaeche.x) * 0.18f, s.flaeche.y + (s.akzent.y - s.flaeche.y) * 0.18f,
                                             s.flaeche.z + (s.akzent.z - s.flaeche.z) * 0.18f, 0.96f)
                                    : ImVec4(s.flaeche.x, s.flaeche.y, s.flaeche.z, 0.65f + 0.25f * t);
            d->AddRectFilled(ra, rb, stilFarbe(bg));
            if (t > 0.01f) d->AddRectFilled(ImVec2(ra.x, rb.y - std::round(3.0f * m)), rb, stilFarbe(s.akzent, aktiv ? 1.0f : 0.55f * t));
            const char* reiterText = fortschrittReiterName(r);
            const ImVec2 tm = s.fett->CalcTextSizeA(s.schrift * 0.96f, 10000.0f, 0.0f, reiterText);
            d->AddText(s.fett, s.schrift * 0.96f, ImVec2(std::round(ra.x + 0.5f * (reiterB - tm.x)), std::round(ra.y + 0.5f * (reiterH - tm.y))),
                       stilFarbe(aktiv ? s.akzentHell : (ueber ? s.text : s.blass)), reiterText);
            if (klick) fortschrittReiter_ = r;
            ImGui::PopID();
        }

        // --- Inhalt des Reiters: feste Fläche, nichts rollt (nur die Waffenliste, wenn es viele Waffen werden) ---
        const ImVec2 ia(ta.x + rand, std::round(reiterY + reiterH + 14.0f * m));
        const ImVec2 ib(tb.x - rand, std::round(tb.y - fussH - 12.0f * m));
        const Werte& werte = *daten.werte;
        const Fortschritt& f = *daten.fortschritt;
        if (fortschrittReiter_ == 0) zeichneUebersicht(d, ia, ib, werte, f, daten);
        else if (fortschrittReiter_ == 1) {
            zeichneWaffen(d, ia, ib, werte, f, fortschrittWaffe_, fortschrittTarnFilter_);
        } else {
            zeichneStatistik(d, ia, ib, f);
        }
    } else {
        // Ohne Spielstand (Sandkasten, Koop mit „alles frei“, Testlauf) gibt es nichts zu zeigen.
        const char* satz = daten.sandkasten ? T("fortschritt.ohne_stand_sandkasten", "Im Sandkasten ist alles frei. Hier wird nichts gezählt und nichts gespeichert.")
                                            : T("fortschritt.ohne_stand_test", "In diesem Lauf gibt es keinen Spielstand.");
        const float g = s.schrift * 1.1f;
        const ImVec2 sm = s.normal->CalcTextSizeA(g, 10000.0f, 0.0f, satz);
        d->AddText(s.normal, g, ImVec2(std::round(0.5f * (ta.x + tb.x) - 0.5f * sm.x), std::round(0.5f * (ta.y + tb.y) - 0.5f * sm.y)),
                   stilFarbe(s.blass), satz);
    }

    // --- Fußzeile: Trennlinie, kurzer Hinweis, „Zurück“ ---
    const float fussY = tb.y - fussH;
    d->AddLine(ImVec2(ta.x + rand, fussY), ImVec2(tb.x - rand, fussY), stilFarbe(s.linie, 0.8f), std::max(1.0f, m));
    const float knopfY = fussY + std::round(12.0f * m);
    const float knopfH = std::round(40.0f * m);
    if (hatStand) {
        d->AddText(s.normal, s.schrift * 0.88f, ImVec2(ta.x + rand, std::round(knopfY + 0.5f * (knopfH - s.schrift * 0.88f))), stilFarbe(s.blass),
                   T("fortschritt.xp_hinweis", "XP und Zähler gibt es nur im Wellen-Modus."));
    }
    const float zurueckB = std::round(180.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(tb.x - rand - zurueckB, knopfY));
    if (stilKnopf(T("allgemein.zurueck", "ZURÜCK"), ImVec2(zurueckB, knopfH), true)) ergebnis.schliessen = true;

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

} // namespace milly
