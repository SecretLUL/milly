// Werkbank – Ansicht 3: Waffen-Umbau („Taktische Blaupause“).
//
// Frei schwebende Callout-Karten ober- und unterhalb der 3D-Waffe, verbunden über präzise
// 45°-Führungslinien mit den echten 3D-Anbaupunkten. Klick auf eine Karte öffnet das schwebende
// Auswahl-Popover neben der Karte (ohne die Waffe zu verdecken) mit Live-3D-Vorschau und
// grünen/roten Wirkungs-Chips. Unten rechts: die Waffenwerte-Karte mit denselben sechs Balken wie im
// Waffen-Wechsler; liegt die Maus auf einem Teil, zeigen die Balken grün/rot, was es ändert. Mit [1] oder dem
// Knopf „Details“ klappt die Karte zur Spalte mit Praxis-Tabelle und allen genauen Werten auf; die Waffe rückt
// dafür nach links, Karten und Auswahl bleiben bedienbar. Unten links: „Details“, „Zufalls-Bau“, „Alles abbauen“.
#include "client/workbench_internal.h"
#include "client/scene_frame.h"

#include "client/menu_helpers.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly::werkbank {

namespace {

// Wandelt deutsche Beschriftungen sauber in Großbuchstaben um (inkl. UTF-8-Umlaute ä/ö/ü).
std::string grossDeutsch(const std::string& eingabe) {
    std::string out;
    out.reserve(eingabe.size());
    for (std::size_t i = 0; i < eingabe.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(eingabe[i]);
        if (c >= 'a' && c <= 'z') {
            out.push_back(static_cast<char>(c - ('a' - 'A')));
        } else if (c == 0xC3u && i + 1 < eingabe.size()) {
            const unsigned char c2 = static_cast<unsigned char>(eingabe[i + 1]);
            if (c2 == 0xA4u) { // ä -> Ä
                out.push_back(static_cast<char>(0xC3u));
                out.push_back(static_cast<char>(0x84u));
                ++i;
            } else if (c2 == 0xB6u) { // ö -> Ö
                out.push_back(static_cast<char>(0xC3u));
                out.push_back(static_cast<char>(0x96u));
                ++i;
            } else if (c2 == 0xBCu) { // ü -> Ü
                out.push_back(static_cast<char>(0xC3u));
                out.push_back(static_cast<char>(0x9Cu));
                ++i;
            } else {
                out.push_back(static_cast<char>(c));
            }
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

// Kürzt einen UTF-8-Text sauber mit „…“, falls er breiter als maxBreite ist.
std::string kuerzeText(ImFont* font, float groesse, const std::string& text, float maxBreite) {
    if (maxBreite <= 4.0f || text.empty()) return {};
    if (font->CalcTextSizeA(groesse, 10000.0f, 0.0f, text.c_str()).x <= maxBreite) return text;
    static const char* ELLIPSE = "\xE2\x80\xA6";
    const float ellB = font->CalcTextSizeA(groesse, 10000.0f, 0.0f, ELLIPSE).x;
    if (ellB >= maxBreite) return ELLIPSE;
    std::size_t ende = text.size();
    while (ende > 0) {
        // UTF-8-Zeichenanfang suchen.
        --ende;
        while (ende > 0 && (static_cast<unsigned char>(text[ende]) & 0xC0u) == 0x80u) --ende;
        const std::string teil = text.substr(0, ende) + ELLIPSE;
        if (font->CalcTextSizeA(groesse, 10000.0f, 0.0f, teil.c_str()).x <= maxBreite) return teil;
    }
    return ELLIPSE;
}

// Bevorzugte Zeile (oben vs. unten) je funktionalem Slot – passend zur Anatomie der Waffe
// und dem Blaupausen-Layout (max. 5 oben, max. 6 unten).
bool slotGehortOben(Slot s) {
    switch (s) {
    case Slot::Optik:
    case Slot::Lauf:
    case Slot::Seitenschiene:
    case Slot::Muendung:
    case Slot::UmbauKit:
        return true;
    default:
        return false;
    }
}

// Anatomische Fallback-Reihenfolge von links (Schaft) nach rechts (Mündung), falls ein 3D-Anker
// nicht projizierbar ist oder zwei Anker exakt dieselbe X-Koordinate haben.
int slotAnatomieRang(Slot s) {
    switch (s) {
    case Slot::Schaft:        return 0;
    case Slot::UmbauKit:      return 1;
    case Slot::Griff:         return 2;
    case Slot::Abzug:         return 3;
    case Slot::Optik:         return 4;
    case Slot::Magazin:       return 5;
    case Slot::Lauf:          return 6;
    case Slot::Unterlauf:     return 7;
    case Slot::Seitenschiene: return 8;
    case Slot::Munition:      return 9;
    case Slot::Muendung:      return 10;
    default:                  return 11;
    }
}

// Zeichnet eine taktische Callout-Karte mit abgeschrägter Ecke rechts oben (Blaupausen-Look).
void zeichneCalloutForm(ImDrawList* dl, ImVec2 a, ImVec2 b, float ecke, ImU32 fuellung, ImU32 rand, float randStaerke,
                        ImU32 scheinFarbe = 0, float scheinBreite = 0.0f) {
    const float k = std::clamp(ecke, 0.0f, std::min(b.x - a.x, b.y - a.y) * 0.35f);
    const ImVec2 punkte[5] = {
        ImVec2(a.x, a.y),
        ImVec2(b.x - k, a.y),
        ImVec2(b.x, a.y + k),
        ImVec2(b.x, b.y),
        ImVec2(a.x, b.y),
    };
    if (scheinFarbe != 0 && scheinBreite > 0.5f) {
        dl->AddPolyline(punkte, 5, scheinFarbe, ImDrawFlags_Closed, scheinBreite);
    }
    dl->AddConvexPolyFilled(punkte, 5, fuellung);
    dl->AddPolyline(punkte, 5, rand, ImDrawFlags_Closed, randStaerke);
}

struct CalloutKarte {
    Slot slot = Slot::Optik;
    int slotIndex = 0;
    bool oben = true;
    bool ankerGueltig = false;
    ImVec2 anker{};
    ImVec2 rectMin{};
    ImVec2 rectMax{};
    bool hovered = false;
    bool aktiv = false;
};

// Deterministischer, garantiert überlappungsfreier 1D-Layout-Löser für eine Kartenzeile.
// Erhält die Links-nach-Rechts-Reihenfolge der Anker (kreuzungsfreie Führungslinien) und
// spreizt kompakte Waffen (z. B. Glock 17, RPG-7) sauber ohne Karten-Überdeckung.
void loeseReihenLayout(std::vector<CalloutKarte>& zeile, float linksRand, float rechtsRand, float yOben,
                       float kartenH, float kartenW, float lueckeX) {
    if (zeile.empty()) return;
    const int n = static_cast<int>(zeile.size());
    const float halbeB = 0.5f * kartenW;
    const float minCx = linksRand + halbeB;
    const float maxCx = rechtsRand - halbeB;
    const float schritt = kartenW + lueckeX;

    // Ziel-Mittelpunkte aus den 3D-Ankern bestimmen.
    std::vector<float> cx(static_cast<std::size_t>(n));
    float zielSumme = 0.0f;
    for (int i = 0; i < n; ++i) {
        cx[static_cast<std::size_t>(i)] = std::clamp(zeile[static_cast<std::size_t>(i)].anker.x, minCx, maxCx);
        zielSumme += cx[static_cast<std::size_t>(i)];
    }
    const float zielMitte = zielSumme / static_cast<float>(n);

    // Vorwärts-Sweep: Mindestabstand strikt erzwingen.
    for (int i = 1; i < n; ++i) {
        const float minErlaubt = cx[static_cast<std::size_t>(i - 1)] + schritt;
        if (cx[static_cast<std::size_t>(i)] < minErlaubt) {
            cx[static_cast<std::size_t>(i)] = minErlaubt;
        }
    }

    // Rechten Rand einhalten (bei Bedarf nach links schieben).
    if (cx[static_cast<std::size_t>(n - 1)] > maxCx) {
        const float ueberhang = cx[static_cast<std::size_t>(n - 1)] - maxCx;
        for (int i = 0; i < n; ++i) cx[static_cast<std::size_t>(i)] -= ueberhang;
    }

    // Rückwärts-Sweep: nach Korrektur Mindestabstand linksseitig garantieren.
    if (cx[0] < minCx) {
        cx[0] = minCx;
        for (int i = 1; i < n; ++i) {
            const float minErlaubt = cx[static_cast<std::size_t>(i - 1)] + schritt;
            if (cx[static_cast<std::size_t>(i)] < minErlaubt) {
                cx[static_cast<std::size_t>(i)] = minErlaubt;
            }
        }
    }

    // Sanftes Zentrieren des gesamten Blocks auf den Schwerpunkt der Anker,
    // falls alle Karten dicht gedrängt waren (z. B. kompakte Pistole in Bildmitte).
    const float blockMitte = 0.5f * (cx[0] + cx[static_cast<std::size_t>(n - 1)]);
    const float wunschShift = zielMitte - blockMitte;
    const float maxLinksShift = minCx - cx[0];
    const float maxRechtsShift = maxCx - cx[static_cast<std::size_t>(n - 1)];
    const float shift = std::clamp(wunschShift, maxLinksShift, maxRechtsShift);
    for (int i = 0; i < n; ++i) {
        const float mX = std::round(cx[static_cast<std::size_t>(i)] + shift);
        zeile[static_cast<std::size_t>(i)].rectMin = ImVec2(mX - halbeB, yOben);
        zeile[static_cast<std::size_t>(i)].rectMax = ImVec2(mX + halbeB, yOben + kartenH);
    }
}

// Zeichnet eine präzise 45°-Führungslinie vom 3D-Anker zur Callout-Karte.
void zeichneFuehrungslinie(ImDrawList* dl, const CalloutKarte& k, bool belegt, float m, const Stil& s, float einbauPuls) {
    const ImVec2 a = k.anker;
    const float kanteY = k.oben ? k.rectMax.y : k.rectMin.y;
    const float pad = std::round(18.0f * m);
    const float kanteX = std::clamp(a.x, k.rectMin.x + pad, k.rectMax.x - pad);

    const bool betont = k.aktiv || k.hovered || einbauPuls > 0.05f;
    const ImU32 linienFarbe = betont ? stilFarbe(s.akzentHell, 0.96f)
                                     : (belegt ? IM_COL32(190, 206, 224, 165) : IM_COL32(138, 152, 170, 110));
    const ImU32 schattenFarbe = IM_COL32(6, 10, 16, betont ? 190 : 130);
    const float dicke = (betont ? 1.85f : 1.25f) * m;

    // 45°-Abknickung berechnen:
    // Vom Anker aus erst sauber im 45°-Winkel, dann gerader Anschluss an die Kartenkante.
    const float dy = std::fabs(kanteY - a.y);
    const float dx = kanteX - a.x;
    const float absDx = std::fabs(dx);
    const float richtungY = k.oben ? -1.0f : 1.0f;
    const float stiel = std::min(std::round(10.0f * m), dy * 0.28f);
    const float einstiegY = kanteY - richtungY * stiel;
    const float restY = std::max(0.0f, std::fabs(einstiegY - a.y));

    ImVec2 pts[4];
    int anzahl = 0;
    if (dy < 4.0f * m) {
        pts[0] = a;
        pts[1] = ImVec2(kanteX, kanteY);
        anzahl = 2;
    } else if (absDx <= 5.0f * m) {
        // Fast senkrecht: eine klare gerade Linie ohne Mini-Zickzack.
        pts[0] = a;
        pts[1] = ImVec2(kanteX, kanteY);
        anzahl = 2;
    } else if (absDx <= restY) {
        // 45°-Diagonale vom Anker zur Karten-X-Linie, dann senkrecht in die Karte.
        const ImVec2 knick(kanteX, a.y + richtungY * absDx);
        pts[0] = a;
        pts[1] = knick;
        pts[2] = ImVec2(kanteX, kanteY);
        anzahl = 3;
    } else {
        // 45°-Diagonale bis kurz vor die Kartenreihe, dann waagrecht + kurzer Stiel.
        const float diagX = a.x + (dx > 0.0f ? restY : -restY);
        pts[0] = a;
        pts[1] = ImVec2(diagX, einstiegY);
        pts[2] = ImVec2(kanteX, einstiegY);
        pts[3] = ImVec2(kanteX, kanteY);
        anzahl = 4;
    }

    dl->AddPolyline(pts, anzahl, schattenFarbe, 0, dicke + 1.8f * m);
    dl->AddPolyline(pts, anzahl, linienFarbe, 0, dicke);

    // Leuchtpunkt direkt am 3D-Ankerpunkt auf der Waffe.
    const float dotR = (betont ? 3.8f : 2.9f) * m * (1.0f + 0.35f * einbauPuls);
    dl->AddCircleFilled(a, dotR + 2.2f * m, IM_COL32(6, 10, 16, 195), 20);
    if (betont) {
        dl->AddCircleFilled(a, dotR + 4.8f * m, stilFarbe(s.akzent, 0.28f), 20);
    }
    dl->AddCircleFilled(a, dotR, betont ? stilFarbe(s.akzentHell) : (belegt ? IM_COL32(232, 238, 246, 235) : IM_COL32(162, 174, 190, 195)), 20);
    if (einbauPuls > 0.02f) {
        dl->AddCircle(a, dotR + 12.0f * m * (1.0f - einbauPuls), stilFarbe(s.akzentHell, einbauPuls), 24, 1.8f * m);
    }
}

// Kompakte Effekt-Chips (max. 2–3 prägnante Prozent-/Zahlen-Pills) für jede Popover-Zeile.
struct MiniChip {
    std::string text;
    int wertung = 0; // +1 grün, -1 rot, 0 neutral
};

std::vector<MiniChip> sammelMiniChips(const AttachmentWerte& a) {
    const std::vector<Wirkung> alle = wirkungenVon(a);
    std::vector<MiniChip> gut, schlecht;
    for (const Wirkung& w : alle) {
        if (!w.symbol || w.kurz.empty()) continue;
        // Leerzeichen vor % entfernen für kompakte Pills wie „+10%“ / „-4%“ (Mockup 3).
        std::string kompakt = w.kurz;
        const std::size_t pos = kompakt.find(" %");
        if (pos != std::string::npos) kompakt.erase(pos, 1);
        if (w.wertung > 0) {
            gut.push_back({kompakt, 1});
        } else if (w.wertung < 0) {
            schlecht.push_back({kompakt, -1});
        }
    }
    std::vector<MiniChip> ergebnis;
    if (!gut.empty()) ergebnis.push_back(gut.front());
    if (!schlecht.empty()) ergebnis.push_back(schlecht.front());
    if (ergebnis.size() < 2 && gut.size() > 1) ergebnis.push_back(gut[1]);
    if (ergebnis.size() < 2 && schlecht.size() > 1) ergebnis.push_back(schlecht[1]);
    return ergebnis;
}

struct UmbauLayout {
    float headerH = 0.0f;
    float padX = 0.0f;
    float footerH = 0.0f;
    float footerTop = 0.0f;
    bool alleWerteAktiv = false;
    float karteLuecke = 0.0f;
    float karteB = 0.0f;
    float kartePad = 0.0f;
    float karteTitelH = 0.0f;
    float karteInfoZeileH = 0.0f;
    int karteInfoZeilen = 3;
    float karteBlockH = 0.0f;
    float karteX = 0.0f;
    float karteUnten = 0.0f;
    float karteOben = 0.0f;
    float detailsAnteil = 0.0f;
    float buehneRechtsUnten = 0.0f;
    float buehneRechtsOben = 0.0f;
    float buehneMitteX = 0.0f;
    float buehneMitteY = 0.0f;
};

struct CalloutSammlung {
    std::vector<CalloutKarte> oben;
    std::vector<CalloutKarte> unten;
    int ersterFunktionalerSlot = -1;
};

struct BuehneErgebnis {
    const CalloutKarte* aktiveKarte = nullptr;
    bool mausAufKarte = false;
};

struct PopoverErgebnis {
    std::string vorschauTeil;
    bool hatVorschau = false;
    bool mausAufPopover = false;
};

CalloutSammlung sammleUndOrdneCallouts(WerkbankKontext& ctx, const WerkbankProjektion& proj, const UmbauLayout& layout) {
    CalloutSammlung ergebnis;
    const float m = ctx.m;
    const float W = ctx.fensterGroesse.x;
    const WaffenKlasse klasse = ctx.waffe;
    bool aktiverSlotGueltig = false;

    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        const Slot sl = static_cast<Slot>(i);
        if (istKosmetik(sl)) continue;
        if (!hatSlot(ctx.werte, klasse, sl)) continue;
        if (ergebnis.ersterFunktionalerSlot < 0) ergebnis.ersterFunktionalerSlot = i;
        if (ctx.aktiverSlot == i) aktiverSlotGueltig = true;

        const WerkbankSlotProjektion& sp = proj.slots[static_cast<std::size_t>(i)];
        CalloutKarte k;
        k.slot = sl;
        k.slotIndex = i;
        k.oben = sp.verfuegbar ? sp.empfohlenOben : slotGehortOben(sl);
        k.ankerGueltig = sp.sichtbar;
        if (sp.sichtbar) {
            k.anker = ImVec2(sp.bildX, sp.bildY);
        } else if (ctx.daten.slotSichtbar[i]) {
            k.ankerGueltig = true;
            k.anker = ImVec2(ctx.daten.slotX[i], ctx.daten.slotY[i]);
        } else {
            // Deterministischer anatomischer Fallback, falls Anker hinter der Kamera liegt.
            const float norm = (static_cast<float>(slotAnatomieRang(sl)) - 5.0f) / 5.5f;
            k.anker = ImVec2(layout.buehneMitteX + norm * 0.26f * W, layout.buehneMitteY + (k.oben ? -40.0f * m : 40.0f * m));
        }
        if (k.oben) {
            ergebnis.oben.push_back(k);
        } else {
            ergebnis.unten.push_back(k);
        }
    }

    if (!aktiverSlotGueltig && ergebnis.ersterFunktionalerSlot >= 0) {
        ctx.aktiverSlot = ergebnis.ersterFunktionalerSlot;
    }

    // Jede Zeile streng nach Anker-X von links nach rechts sortieren (kreuzungsfreie Linien!).
    auto nachAnkerX = [](const CalloutKarte& a, const CalloutKarte& b) {
        if (std::fabs(a.anker.x - b.anker.x) > 1.5f) return a.anker.x < b.anker.x;
        return slotAnatomieRang(a.slot) < slotAnatomieRang(b.slot);
    };
    std::sort(ergebnis.oben.begin(), ergebnis.oben.end(), nachAnkerX);
    std::sort(ergebnis.unten.begin(), ergebnis.unten.end(), nachAnkerX);

    // Überlappungsfreies Layout für obere und untere Kartenreihe berechnen (hält die 3D-Waffe frei).
    const float kartenH = std::round(62.0f * m);
    const float kartenLuecke = std::round(12.0f * m);
    const float idealKartenB = std::clamp(std::round(228.0f * m), 160.0f * m, 250.0f * m);
    auto kartenBreiteFuer = [&](std::size_t anzahl, float rechtsRand) {
        const int n = std::max<int>(1, static_cast<int>(anzahl));
        const float passend = std::floor((rechtsRand - layout.padX - kartenLuecke * static_cast<float>(n - 1)) / static_cast<float>(n));
        return std::min(idealKartenB, std::max(80.0f * m, passend));
    };
    const float kartenBOben = kartenBreiteFuer(ergebnis.oben.size(), layout.buehneRechtsOben);
    const float kartenBUnten = kartenBreiteFuer(ergebnis.unten.size(), layout.buehneRechtsUnten);

    float obenReiheY = layout.headerH + std::round(22.0f * m);
    float untenReiheY = layout.footerTop - kartenH - std::round(20.0f * m);
    if (proj.hatWaffenRahmen) {
        // Karten bleiben stets oberhalb bzw. unterhalb der 3D-Waffe, ohne Header oder Fußleiste zu berühren.
        const float maxObenY = proj.waffeMinY - kartenH - std::round(18.0f * m);
        obenReiheY = std::clamp(obenReiheY, layout.headerH + std::round(12.0f * m),
                                std::max(layout.headerH + std::round(12.0f * m), maxObenY));
        const float minUntenY = proj.waffeMaxY + std::round(18.0f * m);
        untenReiheY = std::clamp(untenReiheY, std::min(layout.footerTop - kartenH - std::round(12.0f * m), minUntenY),
                                 layout.footerTop - kartenH - std::round(12.0f * m));
    }

    loeseReihenLayout(ergebnis.oben, layout.padX, layout.buehneRechtsOben, obenReiheY, kartenH, kartenBOben, kartenLuecke);
    loeseReihenLayout(ergebnis.unten, layout.padX, layout.buehneRechtsUnten, untenReiheY, kartenH, kartenBUnten, kartenLuecke);
    return ergebnis;
}

BuehneErgebnis zeichneCalloutBuehne(WerkbankKontext& ctx, const UmbauLayout& layout, bool popoverAktiv,
                                    std::vector<CalloutKarte>& obenKarten, std::vector<CalloutKarte>& untenKarten) {
    BuehneErgebnis ergebnis;
    const Werte& werte = ctx.werte;
    const Stil& s = ctx.stil;
    const WaffenKlasse klasse = ctx.waffe;
    const Bau& bau = ctx.loadout.bauVon(klasse);
    const float m = ctx.m;
    const float W = ctx.fensterGroesse.x;

    const ImGuiWindowFlags buehneFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing;

    ImGui::SetNextWindowPos(ImVec2(0.0f, layout.headerH));
    ImGui::SetNextWindowSize(ImVec2(W, std::max(1.0f, layout.footerTop - layout.headerH)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_buehne", nullptr, buehneFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float ecke = std::round(9.0f * m);
        const float titelG = 0.72f * s.schrift;
        const float teilG = 0.94f * s.schrift;
        const float iconH = std::round(13.5f * m);
        const float kartenPadX = std::round(12.0f * m);

        auto zeichneReihe = [&](std::vector<CalloutKarte>& reihe) {
            for (CalloutKarte& k : reihe) {
                k.aktiv = popoverAktiv && ctx.aktiverSlot == k.slotIndex;
                const AttachmentWerte* teil = findeAttachment(werte, bau.in(k.slot), klasse);
                const bool belegt = teil != nullptr;
                const float einbauPuls = (ctx.ansicht.einbauSlot == k.slotIndex) ? std::clamp(ctx.ansicht.einbau, 0.0f, 1.0f) : 0.0f;

                // Interaktive Schaltfläche exakt über der Karte (auch bei offener Details-Spalte bedienbar).
                ImGui::SetCursorScreenPos(k.rectMin);
                ImGui::PushID(2000 + k.slotIndex);
                const bool klick = ImGui::InvisibleButton("##callout", ImVec2(k.rectMax.x - k.rectMin.x, k.rectMax.y - k.rectMin.y));
                ImGui::PopID();
                const bool ueber = ImGui::IsItemHovered();
                k.hovered = ueber;
                if (ueber) ergebnis.mausAufKarte = true;

                // Klickpunkte für automatische Tests registrieren.
                const float mx = 0.5f * (k.rectMin.x + k.rectMax.x);
                const float my = 0.5f * (k.rectMin.y + k.rectMax.y);
                ctx.merkeOrtPunkt(std::string("slot_") + slotKennung(k.slot), mx, my);
                ctx.merkeOrtPunkt(std::string("punkt_") + slotKennung(k.slot), mx, my);

                if (klick) {
                    if (ctx.popoverOffen && ctx.aktiverSlot == k.slotIndex) {
                        ctx.popoverOffen = false;
                    } else {
                        ctx.aktiverSlot = k.slotIndex;
                        ctx.popoverOffen = true;
                    }
                    k.aktiv = ctx.popoverOffen && ctx.aktiverSlot == k.slotIndex;
                }

                // 45°-Führungslinie hinter der Karte zeichnen.
                zeichneFuehrungslinie(dl, k, belegt, m, s, einbauPuls);

                // Karten-Hintergrund & Rand (Gold-Glow bei Auswahl/Hover, sauberer Stahl-Ton sonst).
                const float anim = stilWeich(ImGui::GetID((std::string("co_") + slotKennung(k.slot)).c_str()),
                                             (k.aktiv || ueber) ? 1.0f : 0.0f);
                const ImVec4 bgVec = k.aktiv
                                         ? ImVec4(s.flaeche.x * 0.52f + s.akzent.x * 0.20f,
                                                  s.flaeche.y * 0.52f + s.akzent.y * 0.20f,
                                                  s.flaeche.z * 0.52f + s.akzent.z * 0.20f, 0.90f)
                                         : ImVec4(0.068f + 0.045f * anim, 0.088f + 0.045f * anim, 0.118f + 0.045f * anim,
                                                  0.84f + 0.08f * anim);
                const ImU32 randFarbe = k.aktiv ? stilFarbe(s.akzentHell, 0.98f)
                                                : (ueber ? stilFarbe(s.akzent, 0.90f)
                                                         : (belegt ? IM_COL32(94, 110, 132, 205) : IM_COL32(62, 74, 90, 165)));
                const float randDicke = k.aktiv ? std::max(1.8f, 2.0f * m) : (ueber ? 1.5f * m : 1.0f);
                const ImU32 schein = k.aktiv ? stilFarbe(s.akzent, 0.24f) : (einbauPuls > 0.05f ? stilFarbe(s.akzentHell, 0.28f * einbauPuls) : 0);

                zeichneCalloutForm(dl, k.rectMin, k.rectMax, ecke, stilFarbe(bgVec), randFarbe, randDicke, schein, 5.0f * m);

                // Obere Zeile: Slot-Symbol + Großbuchstaben-Titel + optionales NEU-Abzeichen.
                const float zeile1Y = k.rectMin.y + std::round(9.0f * m);
                const float iconX = k.rectMin.x + kartenPadX;
                const ImU32 kopfFarbe = k.aktiv ? stilFarbe(s.akzentHell) : (belegt ? IM_COL32(166, 178, 194, 240) : BLASS);
                menueSymbolBei(dl, slotSymbol(k.slot).c_str(), iconX, zeile1Y + 0.5f * (titelG - iconH), iconH,
                               k.aktiv ? stilFarbe(s.akzentHell) : (belegt ? stilFarbe(s.akzent, 0.85f) : BLASS));

                const float iconB = symbole().breite(slotSymbol(k.slot), iconH);
                const float textX = iconX + iconB + std::round(7.0f * m);
                float kopfRechts = k.rectMax.x - kartenPadX - std::round(4.0f * m);

                if (hatNeueTeileFuerSlot(ctx, klasse, k.slot)) {
                    const float nh = std::round(0.64f * s.schrift);
                    const float nb = neuMarkeBreite(nh);
                    zeichneNeuMarke(dl, kopfRechts - nb, zeile1Y + 0.5f * (titelG - nh), nh);
                    kopfRechts -= nb + std::round(6.0f * m);
                }

                const std::string slotKopf = grossDeutsch(Tw(slotTitel(k.slot))) + " \xC2\xB7";
                const std::string kopfKurz = kuerzeText(schriftFett(), titelG, slotKopf, std::max(24.0f, kopfRechts - textX));
                dl->AddText(schriftFett(), titelG, ImVec2(std::round(textX), std::round(zeile1Y)), kopfFarbe, kopfKurz.c_str());

                // Untere Zeile: Name des angebauten Teils oder „Standard“.
                const float zeile2Y = k.rectMax.y - teilG - std::round(10.0f * m);
                const std::string teilName = teil ? Tw(teil->name) : std::string(T("werkbank.slot_standard", "Standard"));
                const ImU32 teilFarbe = k.aktiv ? HELL : (belegt ? HELL : stilFarbe(s.blass, 0.72f));
                const std::string teilKurz = kuerzeText(belegt ? schriftFett() : schriftNormal(), teilG, teilName,
                                                        std::max(30.0f, (k.rectMax.x - k.rectMin.x) - 2.0f * kartenPadX));
                dl->AddText(belegt ? schriftFett() : schriftNormal(), teilG,
                            ImVec2(std::round(k.rectMin.x + kartenPadX), std::round(zeile2Y)), teilFarbe, teilKurz.c_str());

                if (k.aktiv) ergebnis.aktiveKarte = &k;
            }
        };

        zeichneReihe(obenKarten);
        zeichneReihe(untenKarten);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Falls kein Callout-Treffer, aktiveKarte aus dem aktuellen Slot bestimmen.
    if (popoverAktiv && !ergebnis.aktiveKarte) {
        for (const CalloutKarte& k : obenKarten) {
            if (k.slotIndex == ctx.aktiverSlot) ergebnis.aktiveKarte = &k;
        }
        for (const CalloutKarte& k : untenKarten) {
            if (k.slotIndex == ctx.aktiverSlot) ergebnis.aktiveKarte = &k;
        }
    }
    return ergebnis;
}

PopoverErgebnis zeichneAuswahlPopover(WerkbankKontext& ctx, const UmbauLayout& layout, const CalloutKarte* aktiveKarte,
                                      bool popoverAktiv, bool waffeGesperrt, bool mausAufKarte, bool mausAufWerteKarte) {
    const Werte& werte = ctx.werte;
    const Stil& s = ctx.stil;
    const WaffenKlasse klasse = ctx.waffe;
    Bau& bau = ctx.loadout.bauVon(klasse);
    const float m = ctx.m;
    const float W = ctx.fensterGroesse.x;
    const Slot aktiverSlotEnum = static_cast<Slot>(std::clamp(ctx.aktiverSlot, 0, SLOT_ANZAHL - 1));

    PopoverErgebnis ergebnis;
    ergebnis.vorschauTeil = bau.in(aktiverSlotEnum);
    if (!popoverAktiv || !aktiveKarte) return ergebnis;

    const std::vector<const AttachmentWerte*> alleTeile = teileFuer(werte, klasse);
    std::vector<const AttachmentWerte*> slotTeile;
    for (const AttachmentWerte* a : alleTeile) {
        if (a->slot == aktiverSlotEnum) slotTeile.push_back(a);
    }

    const float popW = std::clamp(std::round(368.0f * m), 296.0f * m, 430.0f * m);
    const float zeileH = std::round(34.0f * m);
    const float kopfH = std::round(32.0f * m);
    const float infoH = std::round(78.0f * m);
    const float padInnen = std::round(10.0f * m);
    const float listeWunschH = static_cast<float>(1 + slotTeile.size()) * (zeileH + std::round(3.0f * m)) + 4.0f * m;
    const float maxPopH = std::min(std::round(416.0f * m), std::max(210.0f * m, layout.footerTop - layout.headerH - 28.0f * m));
    const float maxListeH = std::max(std::round(105.0f * m), maxPopH - kopfH - infoH - 2.0f * padInnen - 8.0f * m);
    const float listeH = std::min(listeWunschH, maxListeH);
    const float popH = std::min(maxPopH, kopfH + listeH + infoH + 2.0f * padInnen + 8.0f * m);

    // Intelligente Positionierung neben der aktiven Karte (weg vom Waffenzentrum, sicher im Bildschirm).
    float popY = aktiveKarte->oben ? aktiveKarte->rectMin.y : (aktiveKarte->rectMax.y - popH);
    popY = std::clamp(popY, layout.headerH + std::round(10.0f * m), layout.footerTop - popH - std::round(10.0f * m));

    // Die Waffenwerte-Karte bleibt immer frei: Genau dort steht, was das Teil unter der Maus ändert.
    const bool nebenWerteKarte = popY + popH > layout.karteOben - layout.karteLuecke;
    const float popRechtsRand = nebenWerteKarte ? layout.karteX - layout.karteLuecke : W - layout.padX;
    const float abstandX = std::round(12.0f * m);
    const float xLinks = aktiveKarte->rectMin.x - popW - abstandX;
    const float xRechts = aktiveKarte->rectMax.x + abstandX;
    const bool linksPasst = xLinks >= layout.padX;
    const bool rechtsPasst = xRechts + popW <= popRechtsRand;
    const float karteMitteX = 0.5f * (aktiveKarte->rectMin.x + aktiveKarte->rectMax.x);

    float popX = layout.padX;
    if (linksPasst && rechtsPasst) {
        // Karten in der linken Hälfte der Bühne öffnen nach links (wie OPTIK in Mockup 3), rechte Hälfte nach rechts.
        popX = (karteMitteX <= 0.52f * (layout.padX + popRechtsRand)) ? xLinks : xRechts;
    } else if (linksPasst) {
        popX = xLinks;
    } else if (rechtsPasst) {
        popX = xRechts;
    } else {
        popX = std::clamp(karteMitteX - 0.5f * popW, layout.padX, std::max(layout.padX, popRechtsRand - popW));
    }

    const ImVec2 maus = ImGui::GetIO().MousePos;
    const ImVec2 popMin(std::round(popX), std::round(popY));
    const ImVec2 popMax(popMin.x + popW, popMin.y + popH);
    ergebnis.mausAufPopover = maus.x >= popMin.x && maus.x <= popMax.x && maus.y >= popMin.y && maus.y <= popMax.y;

    const ImGuiWindowFlags popFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::SetNextWindowPos(popMin);
    ImGui::SetNextWindowSize(ImVec2(popW, popH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padInnen, padInnen));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_popover", nullptr, popFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // Schatten & Rahmen (Taktische Blaupause-Glasoptik).
        dl->AddRectFilled(ImVec2(popMin.x + 3.0f * m, popMin.y + 5.0f * m),
                          ImVec2(popMax.x + 3.0f * m, popMax.y + 5.0f * m), IM_COL32(0, 0, 0, 125), 8.0f * m);
        dl->AddRectFilled(popMin, popMax, IM_COL32(14, 19, 27, 240), 7.0f * m);
        dl->AddRect(popMin, popMax, IM_COL32(82, 96, 116, 215), 7.0f * m, 0, 1.25f * m);

        // Kopfzeile im Popover: Slot-Icon + Titel + Schließen-Knopf.
        const float titelG = 0.86f * s.schrift;
        const float sh = std::round(15.0f * m);
        const ImVec2 kopfPos(popMin.x + padInnen, popMin.y + padInnen);
        menueSymbolBei(dl, slotSymbol(aktiverSlotEnum).c_str(), kopfPos.x, kopfPos.y + 0.5f * (kopfH - sh - 4.0f * m), sh,
                       stilFarbe(s.akzentHell));
        const float symB = symbole().breite(slotSymbol(aktiverSlotEnum), sh);
        dl->AddText(schriftFett(), titelG,
                    ImVec2(std::round(kopfPos.x + symB + 8.0f * m), std::round(kopfPos.y + 0.5f * (kopfH - titelG - 4.0f * m))),
                    stilFarbe(s.akzentHell), grossDeutsch(Tw(slotTitel(aktiverSlotEnum))).c_str());

        const float zuKante = std::round(22.0f * m);
        const ImVec2 zuPos(popMax.x - padInnen - zuKante, popMin.y + padInnen + 1.0f * m);
        ImGui::SetCursorScreenPos(zuPos);
        if (ImGui::InvisibleButton("##pop_schliessen", ImVec2(zuKante, zuKante))) {
            ctx.popoverOffen = false;
        }
        const bool zuUeber = ImGui::IsItemHovered();
        dl->AddRectFilled(zuPos, ImVec2(zuPos.x + zuKante, zuPos.y + zuKante),
                          zuUeber ? IM_COL32(55, 65, 80, 220) : IM_COL32(30, 38, 48, 160), 4.0f * m);
        menueSymbolMitte(dl, "kreuz", zuPos.x + 0.5f * zuKante, zuPos.y + 0.5f * zuKante, 0.52f * zuKante,
                         zuUeber ? HELL : BLASS);

        const float trennY = popMin.y + padInnen + kopfH - 2.0f * m;
        dl->AddLine(ImVec2(popMin.x + padInnen, trennY), ImVec2(popMax.x - padInnen, trennY), IM_COL32(60, 72, 88, 165));

        // Scrollbare Teile-Liste.
        ImGui::SetCursorScreenPos(ImVec2(popMin.x + padInnen, trennY + 4.0f * m));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(3.0f * m)));
        if (ImGui::BeginChild("##pop_teile_liste", ImVec2(popW - 2.0f * padInnen, listeH), false)) {
            ImDrawList* ldl = ImGui::GetWindowDrawList();
            const float zeilenB = ImGui::GetContentRegionAvail().x;
            const float chipG = 0.74f * s.schrift;
            const float chipH = std::round(20.0f * m);
            const float textG = 0.90f * s.schrift;

            // Eintrag 0: „Leer“
            {
                const bool istLeer = bau.in(aktiverSlotEnum).empty();
                const ImVec2 ra = ImGui::GetCursorScreenPos();
                const ImVec2 rb(ra.x + zeilenB, ra.y + zeileH);
                if (ImGui::InvisibleButton("##teil_leer", ImVec2(zeilenB, zeileH))) {
                    if (!istLeer) {
                        bau.in(aktiverSlotEnum).clear();
                        ctx.ergebnis.bauGeaendert = true;
                    }
                }
                ctx.merkeOrt("teil_nichts");
                const bool ueber = ImGui::IsItemHovered();
                if (ueber) {
                    ergebnis.vorschauTeil.clear();
                    ergebnis.hatVorschau = true;
                }
                const ImU32 bg = istLeer ? stilFarbe(s.akzent, 0.94f)
                                         : (ueber ? IM_COL32(42, 52, 66, 225) : IM_COL32(22, 28, 38, 160));
                ldl->AddRectFilled(ra, rb, bg, 5.0f * m);
                const ImU32 tf = istLeer ? SCHRIFT_DUNKEL : (ueber ? HELL : BLASS);
                ldl->AddText(istLeer ? schriftFett() : schriftNormal(), textG,
                             ImVec2(std::round(ra.x + 10.0f * m), std::round(ra.y + 0.5f * (zeileH - textG))),
                             tf, T("werkbank.slot_leer", "Leer"));
            }

            // Alle kompatiblen Teile dieses Slots.
            for (const AttachmentWerte* teil : slotTeile) {
                const AttachmentWerte& a = *teil;
                const bool angebaut = bau.in(aktiverSlotEnum) == a.id;
                const bool offen = ctx.teilIstFrei(klasse, a.id) && !waffeGesperrt;
                const ImVec2 ra = ImGui::GetCursorScreenPos();
                const ImVec2 rb(ra.x + zeilenB, ra.y + zeileH);

                ImGui::PushID(a.id.c_str());
                const bool klick = ImGui::InvisibleButton("##teil_btn", ImVec2(zeilenB, zeileH));
                ImGui::PopID();
                ctx.merkeOrt("teil_" + a.id);

                const bool ueber = ImGui::IsItemHovered();
                const std::string neuKey = neuSchluessel(klasse, a.id);
                if (ueber) {
                    ergebnis.vorschauTeil = a.id;
                    ergebnis.hatVorschau = true;
                    ctx.markiereGesehen(neuKey);
                }
                if (klick && offen) {
                    if (angebaut) {
                        // Bestehende Milly-UX: Erneuter Klick auf das ausgerüstete Teil baut es ab.
                        bau.in(aktiverSlotEnum).clear();
                        ctx.ergebnis.bauGeaendert = true;
                    } else {
                        bau.in(aktiverSlotEnum) = a.id;
                        ctx.ergebnis.bauGeaendert = true;
                        ctx.ergebnis.eingebaut = true;
                        ctx.ergebnis.eingebautSlot = ctx.aktiverSlot;
                    }
                }

                // Zeilen-Hintergrund: ausgerüstet = warmes Gold-Pill wie in Mockup 3.
                const ImU32 bg = angebaut ? stilFarbe(s.akzent, 0.96f)
                                          : (!offen ? (ueber ? IM_COL32(34, 40, 50, 210) : IM_COL32(18, 23, 31, 145))
                                                    : (ueber ? IM_COL32(44, 54, 70, 230) : IM_COL32(22, 29, 39, 175)));
                ldl->AddRectFilled(ra, rb, bg, 5.0f * m);
                if (ueber && !angebaut) {
                    ldl->AddRect(ra, rb, stilFarbe(s.akzent, 0.72f), 5.0f * m, 0, 1.0f);
                }

                // Rechtsbündig: entweder Sperr-Hinweis + Schloss ODER grüne/rote Effekt-Pills.
                float rechtsX = rb.x - std::round(8.0f * m);
                if (!offen) {
                    const float lh = std::round(13.5f * m);
                    rechtsX -= lh;
                    menueSymbolBei(ldl, "schloss", rechtsX, ra.y + 0.5f * (zeileH - lh), lh, BLASS);
                    const std::string stand = !waffeGesperrt ? kurzerSperrStand(werte, ctx.fortschritt, klasse, a.id) : std::string();
                    if (!stand.empty()) {
                        const ImVec2 stG = schriftFett()->CalcTextSizeA(chipG, 10000.0f, 0.0f, stand.c_str());
                        rechtsX -= stG.x + std::round(6.0f * m);
                        ldl->AddText(schriftFett(), chipG,
                                     ImVec2(std::round(rechtsX), std::round(ra.y + 0.5f * (zeileH - stG.y))),
                                     BLASS, stand.c_str());
                    }
                    rechtsX -= std::round(6.0f * m);
                } else {
                    const std::vector<MiniChip> chips = sammelMiniChips(a);
                    for (int ci = static_cast<int>(chips.size()) - 1; ci >= 0; --ci) {
                        const MiniChip& ch = chips[static_cast<std::size_t>(ci)];
                        const ImVec2 ts = schriftFett()->CalcTextSizeA(chipG, 10000.0f, 0.0f, ch.text.c_str());
                        const float cb = std::max(std::round(40.0f * m), std::ceil(ts.x) + std::round(12.0f * m));
                        rechtsX -= cb;
                        const ImVec2 ca(rechtsX, std::round(ra.y + 0.5f * (zeileH - chipH)));
                        const ImVec2 cc(ca.x + cb, ca.y + chipH);
                        const ImU32 chipBg = ch.wertung > 0 ? IM_COL32(72, 188, 92, 240) : IM_COL32(216, 72, 66, 240);
                        const ImU32 chipTx = ch.wertung > 0 ? IM_COL32(12, 26, 14, 255) : IM_COL32(252, 244, 244, 255);
                        ldl->AddRectFilled(ca, cc, chipBg, chipH * 0.48f);
                        ldl->AddText(schriftFett(), chipG,
                                     ImVec2(std::round(ca.x + 0.5f * (cb - ts.x)), std::round(ca.y + 0.5f * (chipH - ts.y))),
                                     chipTx, ch.text.c_str());
                        rechtsX -= std::round(5.0f * m);
                    }
                }

                // Links: optionales NEU-Abzeichen + Teilname.
                float linksX = ra.x + std::round(10.0f * m);
                if (offen && ctx.istNeuEintrag(neuKey)) {
                    const float nh = std::round(0.62f * s.schrift);
                    zeichneNeuMarke(ldl, linksX, ra.y + 0.5f * (zeileH - nh), nh);
                    linksX += neuMarkeBreite(nh) + std::round(6.0f * m);
                }
                const ImU32 nameFarbe = angebaut ? SCHRIFT_DUNKEL : (offen ? HELL : stilFarbe(s.blass, 0.68f));
                const std::string kurzName = kuerzeText(angebaut ? schriftFett() : schriftNormal(), textG, Tw(a.name),
                                                        std::max(32.0f, rechtsX - linksX));
                ldl->AddText(angebaut ? schriftFett() : schriftNormal(), textG,
                             ImVec2(std::round(linksX), std::round(ra.y + 0.5f * (zeileH - textG))),
                             nameFarbe, kurzName.c_str());

                if (ueber) {
                    if (!offen) {
                        ImGui::SetTooltip("%s", Tf("werkbank.gesperrt_grund", "Gesperrt: {0}",
                                                   {waffeGesperrt ? std::string(T("werkbank.waffe_gesperrt", "Waffe gesperrt"))
                                                                  : Tw(ctx.teilSperrGrund(klasse, a.id))})
                                                    .c_str());
                    } else if (angebaut) {
                        ImGui::SetTooltip("%s", T("werkbank.popover_abwaehlen", "Klicken zum Abbauen"));
                    }
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        // Testbild-Vorschau bereits hier auflösen, damit auch der Info-Streifen im Popover das Vorschau-Teil zeigt.
        if (!ergebnis.hatVorschau && !ctx.daten.testVorschauTeil.empty() && ctx.daten.testVorschauTeil != "ui_aus") {
            if (ctx.daten.testVorschauTeil == "-") {
                ergebnis.vorschauTeil.clear();
                ergebnis.hatVorschau = true;
            } else if (const AttachmentWerte* tp = findeAttachment(werte, ctx.daten.testVorschauTeil, klasse);
                       tp && tp->slot == aktiverSlotEnum) {
                ergebnis.vorschauTeil = tp->id;
                ergebnis.hatVorschau = true;
            }
        }

        // Kompakte Beschreibung & Wirkungs-Zeile des überfahrenen/angebauten Teils unten im Popover.
        const float infoY = trennY + 6.0f * m + listeH + 4.0f * m;
        dl->AddLine(ImVec2(popMin.x + padInnen, infoY - 3.0f * m), ImVec2(popMax.x - padInnen, infoY - 3.0f * m),
                    IM_COL32(60, 72, 88, 150));

        const float infoB = popW - 2.0f * padInnen;
        const float descG = 0.78f * s.schrift;
        if (const AttachmentWerte* infoTeil = findeAttachment(werte, ergebnis.vorschauTeil, klasse)) {
            dl->PushClipRect(ImVec2(popMin.x + padInnen, infoY), ImVec2(popMax.x - padInnen, popMax.y - padInnen), true);
            const std::string besch = Tw(infoTeil->beschreibung);
            if (!besch.empty()) {
                dl->AddText(schriftNormal(), descG, ImVec2(popMin.x + padInnen, infoY + 1.0f * m), BLASS,
                            besch.c_str(), nullptr, infoB);
            }
            // Kompakte Detail-Wirkungen ganz unten im Info-Streifen.
            const std::vector<Wirkung> wirk = wirkungenVon(*infoTeil);
            float wx = popMin.x + padInnen;
            const float wy = popMax.y - padInnen - std::round(19.0f * m);
            const float wSh = std::round(13.0f * m);
            for (const Wirkung& w : wirk) {
                if (!w.symbol || w.kurz.empty()) continue;
                const ImVec2 ts = schriftFett()->CalcTextSizeA(descG, 10000.0f, 0.0f, w.kurz.c_str());
                const float wb = wSh + ts.x + 12.0f * m;
                if (wx + wb > popMax.x - padInnen) break;
                const ImU32 wf = w.wertung > 0 ? GRUEN : (w.wertung < 0 ? ROT_TON : BLASS);
                menueSymbolBei(dl, w.symbol, wx, wy + 0.5f * (18.0f * m - wSh), wSh, wf);
                dl->AddText(schriftFett(), descG, ImVec2(std::round(wx + wSh + 4.0f * m), std::round(wy + 1.0f * m)), wf, w.kurz.c_str());
                wx += wb + 4.0f * m;
            }
            dl->PopClipRect();
        } else {
            dl->AddText(schriftNormal(), descG, ImVec2(popMin.x + padInnen, infoY + 8.0f * m), BLASS,
                        T("werkbank.slot_leer_hinweis", "In diesem Slot steckt nichts."));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Klick auf leere Bühne außerhalb von Popover & Karten schließt das Popover.
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ergebnis.mausAufPopover && !mausAufKarte && !mausAufWerteKarte &&
        maus.y > layout.headerH && maus.y < layout.footerTop) {
        ctx.popoverOffen = false;
    }
    return ergebnis;
}

void zeichneUmbauWerteKarte(WerkbankKontext& ctx, const UmbauLayout& layout, const WaffenWerte& wJetzt,
                            const WaffenWerte& wDann, bool zeigtVorschau, const std::string& vorschauTeil) {
    const Werte& werte = ctx.werte;
    const Stil& s = ctx.stil;
    const WaffenKlasse klasse = ctx.waffe;
    const float m = ctx.m;

    const ImGuiWindowFlags werteFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::SetNextWindowPos(ImVec2(layout.karteX, layout.karteOben));
    ImGui::SetNextWindowSize(ImVec2(layout.karteB, layout.karteUnten - layout.karteOben));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_werte", nullptr, werteFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 ka(layout.karteX, layout.karteOben);
        const ImVec2 kb(layout.karteX + layout.karteB, layout.karteUnten);
        zeichneTafelRahmen(dl, ka, kb, std::round(12.0f * m), 0.92f, layout.alleWerteAktiv, 1.2f);
        const float innenX = layout.karteX + layout.kartePad;
        const float innenB = layout.karteB - 2.0f * layout.kartePad;
        const float blockOben = layout.karteUnten - layout.kartePad - layout.karteBlockH;

        // 7a. Details: Praxis-Tabelle und alle genauen Werte (nur solange die Spalte offen ist bzw. aufklappt).
        if (layout.detailsAnteil > 0.02f) {
            const float kopfG = 0.90f * s.schrift;
            const float kopfY = layout.karteOben + layout.kartePad;
            dl->AddText(schriftFett(), kopfG, ImVec2(innenX, kopfY), stilFarbe(s.akzentHell), T("werkbank.details_titel", "DETAILS"));

            const float zuKante = std::round(24.0f * m);
            const ImVec2 zuPos(kb.x - layout.kartePad - zuKante, kopfY - 3.0f * m);
            ImGui::SetCursorScreenPos(zuPos);
            if (ImGui::InvisibleButton("##details_zu", ImVec2(zuKante, zuKante))) {
                ctx.alleWerteOffen = false;
            }
            const bool zuUeber = ImGui::IsItemHovered();
            dl->AddRectFilled(zuPos, ImVec2(zuPos.x + zuKante, zuPos.y + zuKante),
                              zuUeber ? IM_COL32(55, 65, 80, 220) : IM_COL32(28, 36, 46, 175), 4.0f * m);
            menueSymbolMitte(dl, "kreuz", zuPos.x + 0.5f * zuKante, zuPos.y + 0.5f * zuKante, 0.52f * zuKante,
                             zuUeber ? HELL : BLASS);

            const float kindY = kopfY + kopfG + std::round(14.0f * m);
            const float trennY = blockOben - std::round(9.0f * m);
            const float kindH = trennY - std::round(8.0f * m) - kindY;
            if (kindH > 40.0f * m) {
                ImGui::SetCursorScreenPos(ImVec2(innenX, kindY));
                // Zeilen dicht an dicht: So passen Praxis-Tabelle und alle Werte ohne Scrollen in die Spalte.
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(1.0f * m)));
                if (ImGui::BeginChild("##umbau_details", ImVec2(innenB, kindH), false)) {
                    auto abschnitt = [&](const char* titel) {
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        ImGui::GetWindowDrawList()->AddText(schriftFett(), 0.78f * s.schrift, p, BLASS, titel);
                        ImGui::Dummy(ImVec2(1.0f, std::round(22.0f * m)));
                    };
                    abschnitt(T("werkbank.praxis_tabelle_titel", "PRAXIS"));
                    // (Vergleich mit der nackten Waffe ist aus: Farbe gehört allein der Vorschau.)
                    zeichnePraxisTabelle(ctx, wJetzt, wJetzt, wDann, zeigtVorschau);
                    ImGui::Dummy(ImVec2(1.0f, std::round(8.0f * m)));
                    abschnitt(T("werkbank.detailwerte_titel", "ALLE WERTE"));
                    zeichneAlleWerteListe(ctx, wJetzt, wDann, zeigtVorschau);
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
            }
            dl->AddLine(ImVec2(innenX, trennY), ImVec2(innenX + innenB, trennY), IM_COL32(58, 70, 86, 180));
        }

        // 7b. Fester Block am unteren Rand: Titel, sechs Balken, darunter „Außerdem“ bzw. die Praxis-Kurzzeile.
        const float titelG = 0.90f * s.schrift;
        const char* werteTitel = T("werkbank.waffenwerte_titel", "WAFFENWERTE");
        dl->AddText(schriftFett(), titelG, ImVec2(innenX, blockOben + 2.0f * m), stilFarbe(s.akzentHell), werteTitel);
        if (zeigtVorschau) {
            // Rechts neben dem Titel: Für welches Teil die Vorschau gerade gilt.
            const AttachmentWerte* vt = findeAttachment(werte, vorschauTeil, klasse);
            const std::string voll = Tf("werkbank.vorschau_mit", "Vorschau: {0}",
                                        {vt ? Tw(vt->name) : std::string(T("werkbank.slot_leer", "Leer"))});
            const float titelB = schriftFett()->CalcTextSizeA(titelG, 10000.0f, 0.0f, werteTitel).x;
            const float vG = 0.80f * s.schrift;
            const std::string kurz = kuerzeText(schriftNormal(), vG, voll, innenB - titelB - 16.0f * m);
            const ImVec2 vGr = schriftNormal()->CalcTextSizeA(vG, 10000.0f, 0.0f, kurz.c_str());
            dl->AddText(schriftNormal(), vG,
                        ImVec2(std::round(innenX + innenB - vGr.x), std::round(blockOben + 2.0f * m + 0.5f * (titelG - vG))),
                        HELL, kurz.c_str());
        }

        const float balkenY = blockOben + layout.karteTitelH;
        zeichneKernBalkenBlock(ctx, dl, ImVec2(innenX, balkenY), innenB, wDann, zeigtVorschau ? &wJetzt : nullptr, true);

        const float infoTrennY = balkenY + kernBalkenBlockHoehe(ctx) + std::round(5.0f * m);
        dl->AddLine(ImVec2(innenX, infoTrennY), ImVec2(innenX + innenB, infoTrennY), IM_COL32(58, 70, 86, 150));
        const ImVec2 infoOrt(innenX, balkenY + kernBalkenBlockHoehe(ctx) + std::round(12.0f * m));
        const float infoG = 0.82f * s.schrift;
        auto infoZeile = [&](int zeile, ImU32 farbe, const std::string& text) {
            float g = infoG;
            ImVec2 gr = schriftNormal()->CalcTextSizeA(g, 10000.0f, 0.0f, text.c_str());
            if (gr.x > innenB && gr.x > 1.0f) {
                g *= std::clamp(innenB / gr.x, 0.72f, 1.0f);
                gr = schriftNormal()->CalcTextSizeA(g, 10000.0f, 0.0f, text.c_str());
            }
            const float mitteY = infoOrt.y + (static_cast<float>(zeile) + 0.5f) * layout.karteInfoZeileH;
            dl->AddText(schriftNormal(), g, ImVec2(infoOrt.x, std::round(mitteY - 0.5f * gr.y)), farbe, text.c_str());
        };
        if (zeigtVorschau) {
            if (zeichneWeitereAenderungen(ctx, dl, infoOrt, innenB, wJetzt, wDann, layout.karteInfoZeilen) == 0) {
                infoZeile(0, BLASS, T("werkbank.aenderung_keine", "Sonst ändert sich nichts."));
            }
        } else {
            const PraxisWerte pw = berechnePraxisWerte(werte, wJetzt);
            const std::string ttk = pw.ttkKoerper25m <= 0.004f ? std::string(T("werkbank_praxis.sofort", "Sofort"))
                                                               : (zahlText(pw.ttkKoerper25m, 2) + " s");
            infoZeile(0, HELL, Tf("werkbank.wechsler_praxis_zeile", "TTK 25m: {0} · {1} Treffer · Magazin: {2}",
                                  {ttk, std::to_string(pw.koerperTreffer25m), std::to_string(pw.magazin)}));
            infoZeile(1, BLASS, T("werkbank.vorschau_hinweis", "Maus über ein Teil: Die Balken zeigen, was es ändert."));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void zeichneUmbauFussleiste(WerkbankKontext& ctx, const UmbauLayout& layout, bool waffeGesperrt) {
    Bau& bau = ctx.loadout.bauVon(ctx.waffe);
    const float m = ctx.m;
    const ImGuiWindowFlags fussFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    const float knopfLuecke = std::round(10.0f * m);
    const float knopfB = std::clamp(std::floor((layout.buehneRechtsUnten - layout.padX - 2.0f * knopfLuecke) / 3.0f),
                                    110.0f * m, 176.0f * m);

    ImGui::SetNextWindowPos(ImVec2(layout.padX, layout.footerTop));
    ImGui::SetNextWindowSize(ImVec2(3.0f * knopfB + 2.0f * knopfLuecke, layout.footerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_fuss", nullptr, fussFlags)) {
        ImGui::SetCursorScreenPos(ImVec2(layout.padX, layout.footerTop));
        if (zeichnePillKnopf("##umbau_details", T("werkbank.details_knopf", "[1] Details"), ImVec2(knopfB, layout.footerH),
                             layout.alleWerteAktiv, false, false, nullptr, nullptr, 0.86f)) {
            ctx.alleWerteOffen = !ctx.alleWerteOffen;
        }
        ctx.merkeOrt("details");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("werkbank.details_tip",
                                      "Alle genauen Werte der Waffe ein- und ausblenden (Taste 1).\n"
                                      "Teile lassen sich dabei weiter wechseln."));
        }

        ImGui::SetCursorScreenPos(ImVec2(layout.padX + knopfB + knopfLuecke, layout.footerTop));
        if (zeichnePillKnopf("##umbau_zufall", T("werkbank_praxis.zufalls_bau", "Zufalls-Bau"),
                             ImVec2(knopfB, layout.footerH), false, false, waffeGesperrt, nullptr, nullptr, 0.86f)) {
            wendeZufallsBauAn(ctx);
        }
        ctx.merkeOrt("zufalls_bau");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", waffeGesperrt
                                        ? T("werkbank_praxis.zufalls_bau_gesperrt_tip", "Die Waffe ist noch gesperrt.")
                                        : T("werkbank_praxis.zufalls_bau_tip",
                                            "Wählt zufällig freigeschaltete Teile für diese Waffe aus."));
        }

        ImGui::SetCursorScreenPos(ImVec2(layout.padX + 2.0f * (knopfB + knopfLuecke), layout.footerTop));
        if (zeichnePillKnopf("##umbau_alles_abbauen", T("werkbank.alles_abbauen", "Alles abbauen"),
                             ImVec2(knopfB, layout.footerH), false, false, bau.leer(), nullptr, nullptr, 0.86f)) {
            if (!bau.leer()) {
                bau = Bau{};
                ctx.ergebnis.bauGeaendert = true;
            }
        }
        ctx.merkeOrt("alles_abbauen");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", T("werkbank_praxis.alles_abbauen_tip", "Alle angebauten Teile von dieser Waffe entfernen."));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace

void zeichneWerkbankUmbau(WerkbankKontext& ctx) {
    const Werte& werte = ctx.werte;
    const WaffenKlasse klasse = ctx.waffe;
    Bau& bau = ctx.loadout.bauVon(klasse);
    const float m = ctx.m;
    const float W = ctx.fensterGroesse.x;
    const float H = ctx.fensterGroesse.y;
    const bool waffeGesperrt = !ctx.waffeIstFrei(klasse);

    // 1. Gemeinsame Waffen-Kopfzeile & 3D-zu-2D-Projektion aller funktionalen Slots.
    UmbauLayout layout;
    layout.headerH = zeichneWaffenHeader(ctx);
    const WerkbankProjektion proj = projiziereWerkbankSlots(werte, bau, ctx.ansicht, klasse, W, H);

    // 2. Layout-Geometrie für Bühne, Waffenwerte-Karte/Details-Spalte und Fußleiste berechnen.
    layout.padX = std::round(28.0f * m);
    layout.footerH = std::round(46.0f * m);
    const float footerUntenPad = std::round(14.0f * m);
    layout.footerTop = H - layout.footerH - footerUntenPad;

    if (ctx.daten.testAlleWerte) ctx.alleWerteOffen = true;
    layout.alleWerteAktiv = ctx.alleWerteOffen;
    layout.karteLuecke = std::round(12.0f * m);
    layout.karteB = std::round(std::clamp(0.27f * W, 380.0f * m, 504.0f * m));
    layout.kartePad = std::round(18.0f * m);
    layout.karteTitelH = std::round(34.0f * m);
    layout.karteInfoZeileH = std::round(22.0f * m);
    layout.karteInfoZeilen = 3;
    layout.karteBlockH = layout.karteTitelH + kernBalkenBlockHoehe(ctx) + std::round(12.0f * m) +
                         static_cast<float>(layout.karteInfoZeilen) * layout.karteInfoZeileH;
    layout.karteX = W - layout.padX - layout.karteB;
    layout.karteUnten = H - footerUntenPad;
    const float karteObenZu = layout.karteUnten - layout.karteBlockH - 2.0f * layout.kartePad;
    const float karteObenAuf = layout.headerH + std::round(12.0f * m);
    // Die Kamera rückt die Waffe um die halbe Spaltenbreite nach links (scene_frame.h: WerkbankAnsicht).
    ctx.ansicht.detailsOffen = layout.alleWerteAktiv;
    ctx.ansicht.detailsVersatz = 0.5f * (layout.karteB + layout.karteLuecke) / std::max(H, 1.0f);
    layout.detailsAnteil = sanft(std::clamp(ctx.ansicht.detailsAnteil, 0.0f, 1.0f));
    layout.karteOben = std::round(karteObenZu + (karteObenAuf - karteObenZu) * layout.detailsAnteil);
    layout.buehneRechtsUnten = layout.karteX - layout.karteLuecke;
    layout.buehneRechtsOben = W - layout.padX - layout.detailsAnteil * (layout.karteB + layout.karteLuecke);
    layout.buehneMitteX = proj.hatWaffenRahmen ? proj.waffeMitteX : (0.5f * W);
    layout.buehneMitteY = proj.hatWaffenRahmen
                              ? proj.waffeMitteY
                              : (ctx.daten.waffeMitteY > layout.headerH + 20.0f && ctx.daten.waffeMitteY < layout.footerTop - 20.0f
                                     ? ctx.daten.waffeMitteY
                                     : 0.5f * (layout.headerH + layout.footerTop));

    // 3. Callout-Karten sammeln, sortieren und überlappungsfrei anordnen.
    CalloutSammlung callouts = sammleUndOrdneCallouts(ctx, proj, layout);
    const bool popoverAktiv = (ctx.popoverOffen || ctx.daten.testPopoverOffen) && callouts.ersterFunktionalerSlot >= 0;
    if (ctx.daten.testPopoverOffen && !ctx.popoverOffen) {
        ctx.popoverOffen = true;
    }

    // 4. Callout-Karten + 45°-Führungslinien und schwebendes Auswahl-Popover zeichnen.
    const ImVec2 maus = ImGui::GetIO().MousePos;
    const bool mausAufWerteKarte = maus.x >= layout.karteX && maus.x <= layout.karteX + layout.karteB &&
                                   maus.y >= layout.karteOben && maus.y <= layout.karteUnten;
    const BuehneErgebnis buehne = zeichneCalloutBuehne(ctx, layout, popoverAktiv, callouts.oben, callouts.unten);
    PopoverErgebnis popover = zeichneAuswahlPopover(ctx, layout, buehne.aktiveKarte, popoverAktiv, waffeGesperrt,
                                                    buehne.mausAufKarte, mausAufWerteKarte);

    // Testbild-Vorschau simulieren, falls per CLI angefordert.
    const Slot aktiverSlotEnum = static_cast<Slot>(std::clamp(ctx.aktiverSlot, 0, SLOT_ANZAHL - 1));
    if (!popover.hatVorschau && !ctx.daten.testVorschauTeil.empty() && ctx.daten.testVorschauTeil != "ui_aus") {
        if (ctx.daten.testVorschauTeil == "-") {
            popover.vorschauTeil.clear();
            popover.hatVorschau = true;
        } else if (const AttachmentWerte* tp = findeAttachment(werte, ctx.daten.testVorschauTeil, klasse);
                   tp && tp->slot == aktiverSlotEnum) {
            popover.vorschauTeil = tp->id;
            popover.hatVorschau = true;
        }
    }
    if (popover.hatVorschau) {
        ctx.ergebnis.vorschauAktiv = true;
        ctx.ergebnis.vorschauSlot = ctx.aktiverSlot;
        ctx.ergebnis.vorschauTeil = popover.vorschauTeil;
    }

    // 5. Waffenwerte-Karte/Details-Spalte und Fußleiste zeichnen.
    Bau vorschauBau = bau;
    if (popover.hatVorschau) vorschauBau.in(aktiverSlotEnum) = popover.vorschauTeil;
    const WaffenWerte wJetzt = berechneWaffe(werte, bau, klasse);
    const WaffenWerte wDann = berechneWaffe(werte, vorschauBau, klasse);
    const bool zeigtVorschau = popover.hatVorschau && popover.vorschauTeil != bau.in(aktiverSlotEnum);

    zeichneUmbauWerteKarte(ctx, layout, wJetzt, wDann, zeigtVorschau, popover.vorschauTeil);
    zeichneUmbauFussleiste(ctx, layout, waffeGesperrt);

    // 6. Freies Drehen & Zoomen der 3D-Waffe per Maus auf der freien Bühne.
    if (!buehne.mausAufKarte && !popover.mausAufPopover && !mausAufWerteKarte) {
        verarbeiteWaffenKamera(ctx, ImVec2(0.0f, layout.headerH), ImVec2(W, layout.footerTop));
    }
}

} // namespace milly::werkbank
