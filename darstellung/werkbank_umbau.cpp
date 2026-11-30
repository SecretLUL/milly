// Werkbank – Ansicht 3: Waffen-Umbau („Taktische Blaupause“).
//
// Frei schwebende Callout-Karten ober- und unterhalb der 3D-Waffe, verbunden über präzise
// 45°-Führungslinien mit den echten 3D-Anbaupunkten. Klick auf eine Karte öffnet das schwebende
// Auswahl-Popover neben der Karte (ohne die Waffe zu verdecken) mit Live-3D-Vorschau und
// grünen/roten Wirkungs-Chips. Unten: kompakte PRAXIS-DATEN-Leiste mit Live-Delta-Pfeilen,
// aufklappbarem „Alle Werte“-Overlay (alle 20 Detail-Balken + komplette Praxis-Tabelle) sowie
// „Zufalls-Bau“ und „Alles abbauen“.
#include "darstellung/werkbank_intern.h"
#include "darstellung/szenenbild.h"

#include "darstellung/menue_hilfe.h"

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

// Zeichnet ein kleines grünes ▲ oder rotes ▼ Dreieck neben Praxis-Zahlen.
void zeichneDeltaDreieck(ImDrawList* dl, float x, float mitteY, float groesse, bool besser) {
    const ImU32 farbe = besser ? GRUEN : ROT_TON;
    const float h = groesse * 0.55f;
    const float b = groesse * 0.48f;
    if (besser) {
        dl->AddTriangleFilled(ImVec2(x + b, mitteY - h), ImVec2(x, mitteY + h), ImVec2(x + 2.0f * b, mitteY + h), farbe);
    } else {
        dl->AddTriangleFilled(ImVec2(x, mitteY - h), ImVec2(x + 2.0f * b, mitteY - h), ImVec2(x + b, mitteY + h), farbe);
    }
}

std::string formatTtk(float sek) {
    if (sek <= 0.004f) return T("werkbank_praxis.sofort", "Sofort");
    return zahlText(sek, 2) + " s";
}

} // namespace

void zeichneWerkbankUmbau(WerkbankKontext& ctx) {
    const Werte& werte = ctx.werte;
    const Stil& s = ctx.stil;
    const WaffenKlasse klasse = ctx.waffe;
    Bau& bau = ctx.loadout.bauVon(klasse);
    const float m = ctx.m;
    const float W = ctx.fensterGroesse.x;
    const float H = ctx.fensterGroesse.y;
    const bool waffeGesperrt = !ctx.waffeIstFrei(klasse);

    // 1. Gemeinsame Waffen-Kopfzeile (← LOADOUT | M4A1 · AR · LV 14 | UMBAU / SKINS & ANHÄNGER | [H] · Schießstand · ZURÜCK [B])
    const float headerH = zeichneWaffenHeader(ctx);

    // 2. Exakte 3D-zu-2D-Projektion aller funktionalen Slots & der Waffen-Ausdehnung berechnen.
    const WerkbankProjektion proj = projiziereWerkbankSlots(werte, bau, ctx.ansicht, klasse, W, H);

    std::vector<CalloutKarte> obenKarten;
    std::vector<CalloutKarte> untenKarten;
    int ersterFunktionalerSlot = -1;
    bool aktiverSlotGueltig = false;

    const float padX = std::round(28.0f * m);
    const float footerH = std::round(74.0f * m);
    const float footerUntenPad = std::round(14.0f * m);
    const float footerTop = H - footerH - footerUntenPad;
    const float buehneMitteX = proj.hatWaffenRahmen ? proj.waffeMitteX : (0.5f * W);
    const float buehneMitteY = proj.hatWaffenRahmen
                                   ? proj.waffeMitteY
                                   : (ctx.daten.waffeMitteY > headerH + 20.0f && ctx.daten.waffeMitteY < footerTop - 20.0f
                                          ? ctx.daten.waffeMitteY
                                          : 0.5f * (headerH + footerTop));

    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        const Slot sl = static_cast<Slot>(i);
        if (istKosmetik(sl)) continue;
        if (!hatSlot(werte, klasse, sl)) continue;
        if (ersterFunktionalerSlot < 0) ersterFunktionalerSlot = i;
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
            k.anker = ImVec2(buehneMitteX + norm * 0.26f * W, buehneMitteY + (k.oben ? -40.0f * m : 40.0f * m));
        }
        if (k.oben) {
            obenKarten.push_back(k);
        } else {
            untenKarten.push_back(k);
        }
    }

    if (!aktiverSlotGueltig && ersterFunktionalerSlot >= 0) {
        ctx.aktiverSlot = ersterFunktionalerSlot;
    }

    // Test-Schalter auswerten (für automatische Prüfbilder).
    const bool popoverAktiv = (ctx.popoverOffen || ctx.daten.testPopoverOffen) && ersterFunktionalerSlot >= 0;
    const bool alleWerteAktiv = ctx.alleWerteOffen || ctx.daten.testAlleWerte;
    if (ctx.daten.testPopoverOffen && !ctx.popoverOffen) {
        ctx.popoverOffen = true;
    }
    if (ctx.daten.testAlleWerte && !ctx.alleWerteOffen) {
        ctx.alleWerteOffen = true;
    }

    // Jede Zeile streng nach Anker-X von links nach rechts sortieren (kreuzungsfreie Linien!).
    auto nachAnkerX = [](const CalloutKarte& a, const CalloutKarte& b) {
        if (std::fabs(a.anker.x - b.anker.x) > 1.5f) return a.anker.x < b.anker.x;
        return slotAnatomieRang(a.slot) < slotAnatomieRang(b.slot);
    };
    std::sort(obenKarten.begin(), obenKarten.end(), nachAnkerX);
    std::sort(untenKarten.begin(), untenKarten.end(), nachAnkerX);

    // 3. Überlappungsfreies Layout für obere und untere Kartenreihe berechnen (hält die 3D-Waffe frei).
    const float kartenH = std::round(62.0f * m);
    const float kartenLuecke = std::round(12.0f * m);
    const float verfuegbarB = W - 2.0f * padX;
    const int maxInReihe = std::max<int>(1, static_cast<int>(std::max(obenKarten.size(), untenKarten.size())));
    const float idealKartenB = std::clamp(std::round(228.0f * m), 160.0f * m, 250.0f * m);
    const float maxPassendB = std::floor((verfuegbarB - kartenLuecke * static_cast<float>(maxInReihe - 1)) /
                                         static_cast<float>(maxInReihe));
    const float kartenB = std::min(idealKartenB, std::max(80.0f * m, maxPassendB));

    float obenReiheY = headerH + std::round(22.0f * m);
    float untenReiheY = footerTop - kartenH - std::round(20.0f * m);
    if (proj.hatWaffenRahmen) {
        // Karten bleiben stets oberhalb bzw. unterhalb der 3D-Waffe, ohne Header oder Fußleiste zu berühren.
        const float maxObenY = proj.waffeMinY - kartenH - std::round(18.0f * m);
        obenReiheY = std::clamp(obenReiheY, headerH + std::round(12.0f * m), std::max(headerH + std::round(12.0f * m), maxObenY));
        const float minUntenY = proj.waffeMaxY + std::round(18.0f * m);
        untenReiheY = std::clamp(untenReiheY, std::min(footerTop - kartenH - std::round(12.0f * m), minUntenY),
                                 footerTop - kartenH - std::round(12.0f * m));
    }

    loeseReihenLayout(obenKarten, padX, W - padX, obenReiheY, kartenH, kartenB, kartenLuecke);
    loeseReihenLayout(untenKarten, padX, W - padX, untenReiheY, kartenH, kartenB, kartenLuecke);

    // 4. Vollbild-Overlay-Fenster für die Callout-Karten + 45°-Führungslinien (durchsichtig, keine Seitenwände!).
    const ImGuiWindowFlags buehneFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing;

    const ImVec2 maus = ImGui::GetIO().MousePos;
    const bool overlayBlockiertKarten = alleWerteAktiv;
    const CalloutKarte* aktiveKarte = nullptr;
    bool mausAufKarte = false;

    ImGui::SetNextWindowPos(ImVec2(0.0f, headerH));
    ImGui::SetNextWindowSize(ImVec2(W, std::max(1.0f, footerTop - headerH)));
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

                // Interaktive Schaltfläche exakt über der Karte (nur wenn kein Vollbild-Overlay davor liegt).
                bool klick = false;
                bool ueber = false;
                if (!overlayBlockiertKarten) {
                    ImGui::SetCursorScreenPos(k.rectMin);
                    ImGui::PushID(2000 + k.slotIndex);
                    klick = ImGui::InvisibleButton("##callout", ImVec2(k.rectMax.x - k.rectMin.x, k.rectMax.y - k.rectMin.y));
                    ImGui::PopID();
                    ueber = ImGui::IsItemHovered();
                }
                k.hovered = ueber;
                if (ueber) mausAufKarte = true;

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
                        ctx.alleWerteOffen = false;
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

                const std::string slotKopf = grossDeutsch(slotTitel(k.slot)) + " \xC2\xB7";
                const std::string kopfKurz = kuerzeText(schriftFett(), titelG, slotKopf, std::max(24.0f, kopfRechts - textX));
                dl->AddText(schriftFett(), titelG, ImVec2(std::round(textX), std::round(zeile1Y)), kopfFarbe, kopfKurz.c_str());

                // Untere Zeile: Name des angebauten Teils oder „Standard“.
                const float zeile2Y = k.rectMax.y - teilG - std::round(10.0f * m);
                const std::string teilName = teil ? teil->name : std::string(T("werkbank.slot_standard", "Standard"));
                const ImU32 teilFarbe = k.aktiv ? HELL : (belegt ? HELL : stilFarbe(s.blass, 0.72f));
                const std::string teilKurz = kuerzeText(belegt ? schriftFett() : schriftNormal(), teilG, teilName,
                                                        std::max(30.0f, (k.rectMax.x - k.rectMin.x) - 2.0f * kartenPadX));
                dl->AddText(belegt ? schriftFett() : schriftNormal(), teilG,
                            ImVec2(std::round(k.rectMin.x + kartenPadX), std::round(zeile2Y)), teilFarbe, teilKurz.c_str());

                if (k.aktiv) aktiveKarte = &k;
            }
        };

        zeichneReihe(obenKarten);
        zeichneReihe(untenKarten);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Falls kein Callout-Treffer, aktiveKarte aus dem aktuellen Slot bestimmen.
    if (popoverAktiv && !aktiveKarte) {
        for (const CalloutKarte& k : obenKarten) {
            if (k.slotIndex == ctx.aktiverSlot) aktiveKarte = &k;
        }
        for (const CalloutKarte& k : untenKarten) {
            if (k.slotIndex == ctx.aktiverSlot) aktiveKarte = &k;
        }
    }

    // 5. Schwebendes Auswahl-Popover neben der gewählten Callout-Karte (verdeckt die Waffe nicht!).
    const Slot aktiverSlotEnum = static_cast<Slot>(std::clamp(ctx.aktiverSlot, 0, SLOT_ANZAHL - 1));
    std::string vorschauTeil = bau.in(aktiverSlotEnum);
    bool hatVorschau = false;
    bool mausAufPopover = false;

    if (popoverAktiv && aktiveKarte && !alleWerteAktiv) {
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
        const float maxPopH = std::min(std::round(416.0f * m), std::max(210.0f * m, footerTop - headerH - 28.0f * m));
        const float maxListeH = std::max(std::round(105.0f * m), maxPopH - kopfH - infoH - 2.0f * padInnen - 8.0f * m);
        const float listeH = std::min(listeWunschH, maxListeH);
        const float popH = std::min(maxPopH, kopfH + listeH + infoH + 2.0f * padInnen + 8.0f * m);

        // Intelligente Positionierung neben der aktiven Karte (weg vom Waffenzentrum, sicher im Bildschirm).
        const float abstandX = std::round(12.0f * m);
        const float xLinks = aktiveKarte->rectMin.x - popW - abstandX;
        const float xRechts = aktiveKarte->rectMax.x + abstandX;
        const bool linksPasst = xLinks >= padX;
        const bool rechtsPasst = xRechts + popW <= W - padX;
        const float karteMitteX = 0.5f * (aktiveKarte->rectMin.x + aktiveKarte->rectMax.x);

        float popX = padX;
        if (linksPasst && rechtsPasst) {
            // Karten in der linken Hälfte öffnen nach links (wie OPTIK in Mockup 3), rechte Hälfte nach rechts.
            popX = (karteMitteX <= 0.52f * W) ? xLinks : xRechts;
        } else if (linksPasst) {
            popX = xLinks;
        } else if (rechtsPasst) {
            popX = xRechts;
        } else {
            popX = std::clamp(karteMitteX - 0.5f * popW, padX, W - padX - popW);
        }

        float popY = aktiveKarte->oben ? aktiveKarte->rectMin.y : (aktiveKarte->rectMax.y - popH);
        popY = std::clamp(popY, headerH + std::round(10.0f * m), footerTop - popH - std::round(10.0f * m));

        const ImVec2 popMin(std::round(popX), std::round(popY));
        const ImVec2 popMax(popMin.x + popW, popMin.y + popH);
        mausAufPopover = maus.x >= popMin.x && maus.x <= popMax.x && maus.y >= popMin.y && maus.y <= popMax.y;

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
                        stilFarbe(s.akzentHell), grossDeutsch(slotTitel(aktiverSlotEnum)).c_str());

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
                        vorschauTeil.clear();
                        hatVorschau = true;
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
                        vorschauTeil = a.id;
                        hatVorschau = true;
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
                    const std::string kurzName = kuerzeText(angebaut ? schriftFett() : schriftNormal(), textG, a.name,
                                                            std::max(32.0f, rechtsX - linksX));
                    ldl->AddText(angebaut ? schriftFett() : schriftNormal(), textG,
                                 ImVec2(std::round(linksX), std::round(ra.y + 0.5f * (zeileH - textG))),
                                 nameFarbe, kurzName.c_str());

                    if (ueber) {
                        if (!offen) {
                            ImGui::SetTooltip("%s", Tf("werkbank.gesperrt_grund", "Gesperrt: {0}",
                                                       {waffeGesperrt ? std::string(T("werkbank.waffe_gesperrt", "Waffe gesperrt"))
                                                                      : ctx.teilSperrGrund(klasse, a.id)})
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
            if (!hatVorschau && !ctx.daten.testVorschauTeil.empty() && ctx.daten.testVorschauTeil != "ui_aus") {
                if (ctx.daten.testVorschauTeil == "-") {
                    vorschauTeil.clear();
                    hatVorschau = true;
                } else if (const AttachmentWerte* tp = findeAttachment(werte, ctx.daten.testVorschauTeil, klasse);
                           tp && tp->slot == aktiverSlotEnum) {
                    vorschauTeil = tp->id;
                    hatVorschau = true;
                }
            }

            // Kompakte Beschreibung & Wirkungs-Zeile des überfahrenen/angebauten Teils unten im Popover.
            const float infoY = trennY + 6.0f * m + listeH + 4.0f * m;
            dl->AddLine(ImVec2(popMin.x + padInnen, infoY - 3.0f * m), ImVec2(popMax.x - padInnen, infoY - 3.0f * m),
                        IM_COL32(60, 72, 88, 150));

            const float infoB = popW - 2.0f * padInnen;
            const float descG = 0.78f * s.schrift;
            if (const AttachmentWerte* infoTeil = findeAttachment(werte, vorschauTeil, klasse)) {
                dl->PushClipRect(ImVec2(popMin.x + padInnen, infoY), ImVec2(popMax.x - padInnen, popMax.y - padInnen), true);
                const std::string& besch = infoTeil->beschreibung;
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
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !mausAufPopover && !mausAufKarte &&
            maus.y > headerH && maus.y < footerTop) {
            ctx.popoverOffen = false;
        }
    }

    // Testbild-Vorschau simulieren, falls per CLI angefordert.
    if (!hatVorschau && !ctx.daten.testVorschauTeil.empty() && ctx.daten.testVorschauTeil != "ui_aus") {
        if (ctx.daten.testVorschauTeil == "-") {
            vorschauTeil.clear();
            hatVorschau = true;
        } else if (const AttachmentWerte* tp = findeAttachment(werte, ctx.daten.testVorschauTeil, klasse);
                   tp && tp->slot == aktiverSlotEnum) {
            vorschauTeil = tp->id;
            hatVorschau = true;
        }
    }

    if (hatVorschau) {
        ctx.ergebnis.vorschauAktiv = true;
        ctx.ergebnis.vorschauSlot = ctx.aktiverSlot;
        ctx.ergebnis.vorschauTeil = vorschauTeil;
    }

    // 6. Waffenwerte für Praxis-Fußleiste & „Alle Werte“-Overlay berechnen.
    Bau vorschauBau = bau;
    if (hatVorschau) vorschauBau.in(aktiverSlotEnum) = vorschauTeil;
    const WaffenWerte wNackt = berechneWaffe(werte, Bau{}, klasse);
    const WaffenWerte wJetzt = berechneWaffe(werte, bau, klasse);
    const WaffenWerte wDann = berechneWaffe(werte, vorschauBau, klasse);
    const PraxisWerte pNackt = berechnePraxisWerte(werte, wNackt);
    const PraxisWerte pJetzt = berechnePraxisWerte(werte, wJetzt);
    const PraxisWerte pDann = berechnePraxisWerte(werte, wDann);

    // 7. Schwebendes „Alle Werte“-Overlay (alle 20 Detail-Balken + komplette Praxis-Tabelle).
    bool mausAufAlleWerte = false;
    if (alleWerteAktiv) {
        const float ovW = std::min(W - 2.0f * padX, std::round(1180.0f * m));
        const float ovMaxH = std::max(280.0f * m, footerTop - headerH - std::round(28.0f * m));
        const float ovH = std::min(ovMaxH, std::round(505.0f * m));
        const ImVec2 ovMin(std::round(0.5f * (W - ovW)), std::round(footerTop - ovH - 10.0f * m));
        const ImVec2 ovMax(ovMin.x + ovW, ovMin.y + ovH);
        mausAufAlleWerte = maus.x >= ovMin.x && maus.x <= ovMax.x && maus.y >= ovMin.y && maus.y <= ovMax.y;

        const ImGuiWindowFlags ovFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

        ImGui::SetNextWindowPos(ovMin);
        ImGui::SetNextWindowSize(ImVec2(ovW, ovH));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        if (ImGui::Begin("##werkbank_alle_werte_overlay", nullptr, ovFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float pad = std::round(16.0f * m);
            dl->AddRectFilled(ImVec2(ovMin.x + 4.0f * m, ovMin.y + 6.0f * m),
                              ImVec2(ovMax.x + 4.0f * m, ovMax.y + 6.0f * m), IM_COL32(0, 0, 0, 145), 8.0f * m);
            dl->AddRectFilled(ovMin, ovMax, IM_COL32(13, 18, 25, 244), 8.0f * m);
            dl->AddRect(ovMin, ovMax, stilFarbe(s.akzent, 0.65f), 8.0f * m, 0, 1.4f * m);

            const float kopfG = 0.90f * s.schrift;
            const float kopfY = ovMin.y + pad;
            const float spLuecke = std::round(22.0f * m);
            const float inhaltB = ovW - 2.0f * pad;
            const float linksSpB = std::floor((inhaltB - spLuecke) * 0.56f);
            const float rechtsSpX = ovMin.x + pad + linksSpB + spLuecke;
            const float rechtsSpB = inhaltB - linksSpB - spLuecke;

            dl->AddText(schriftFett(), kopfG, ImVec2(ovMin.x + pad, kopfY), stilFarbe(s.akzentHell),
                        T("werkbank.detailwerte_titel", "DETAILWERTE"));
            dl->AddText(schriftFett(), kopfG, ImVec2(rechtsSpX, kopfY), stilFarbe(s.akzentHell),
                        T("werkbank.praxis_tabelle_titel", "PRAXIS-TABELLE"));

            // Schließen-Button rechts oben im Overlay.
            const float zuKante = std::round(24.0f * m);
            const ImVec2 zuPos(ovMax.x - pad - zuKante, kopfY - 2.0f * m);
            ImGui::SetCursorScreenPos(zuPos);
            if (ImGui::InvisibleButton("##alle_werte_zu", ImVec2(zuKante, zuKante))) {
                ctx.alleWerteOffen = false;
            }
            const bool zuUeber = ImGui::IsItemHovered();
            dl->AddRectFilled(zuPos, ImVec2(zuPos.x + zuKante, zuPos.y + zuKante),
                              zuUeber ? IM_COL32(55, 65, 80, 220) : IM_COL32(28, 36, 46, 175), 4.0f * m);
            menueSymbolMitte(dl, "kreuz", zuPos.x + 0.5f * zuKante, zuPos.y + 0.5f * zuKante, 0.52f * zuKante,
                             zuUeber ? HELL : BLASS);

            const float linieY = kopfY + kopfG + std::round(8.0f * m);
            dl->AddLine(ImVec2(ovMin.x + pad, linieY), ImVec2(ovMax.x - pad, linieY), IM_COL32(58, 70, 86, 180));
            dl->AddLine(ImVec2(rechtsSpX - 0.5f * spLuecke, linieY + 6.0f * m),
                        ImVec2(rechtsSpX - 0.5f * spLuecke, ovMax.y - pad), IM_COL32(58, 70, 86, 145));

            const float kindY = linieY + std::round(10.0f * m);
            const float kindH = std::max(60.0f, ovMax.y - pad - kindY);

            // Links: alle 20 Detail-Balken.
            ImGui::SetCursorScreenPos(ImVec2(ovMin.x + pad, kindY));
            if (ImGui::BeginChild("##alle_werte_balken_child", ImVec2(linksSpB, kindH), false)) {
                zeichneAlleWerteBalken(ctx, wNackt, wJetzt, wDann, hatVorschau);
            }
            ImGui::EndChild();

            // Rechts: komplette Praxis-Tabelle.
            ImGui::SetCursorScreenPos(ImVec2(rechtsSpX, kindY));
            if (ImGui::BeginChild("##alle_werte_praxis_child", ImVec2(rechtsSpB, kindH), false)) {
                zeichnePraxisTabelle(ctx, wNackt, wJetzt, wDann, hatVorschau);
            }
            ImGui::EndChild();
        }
        ImGui::End();
        ImGui::PopStyleVar(2);

        // Klick außerhalb des „Alle Werte“-Overlays auf die freie Bühne schließt es.
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !mausAufAlleWerte &&
            maus.y > headerH && maus.y < footerTop) {
            ctx.alleWerteOffen = false;
        }
    }

    // 8. Kompakte Fußleiste: PRAXIS-DATEN + „Alle Werte ▴“ + „Zufalls-Bau“ + „Alles abbauen“.
    const ImGuiWindowFlags fussFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::SetNextWindowPos(ImVec2(padX, footerTop));
    ImGui::SetNextWindowSize(ImVec2(W - 2.0f * padX, footerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_fuss", nullptr, fussFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float gesamtB = W - 2.0f * padX;
        const float knopfLuecke = std::round(10.0f * m);
        const float aktionKnopfB = std::clamp(std::round(156.0f * m), 118.0f * m, 185.0f * m);
        const float aktionenGesB = 2.0f * aktionKnopfB + knopfLuecke;
        const float praxisB = gesamtB - aktionenGesB - std::round(18.0f * m);

        const float kopfTabH = std::round(28.0f * m);
        const float datenY = footerTop + kopfTabH;
        const float datenH = footerH - kopfTabH;

        // Oberer Tab-Reiter „PRAXIS-DATEN“ (abgeschrägt wie in Mockup 3) + „Alle Werte ▴“ rechtsbündig.
        {
            const char* praxisTitel = T("werkbank.praxis_daten_titel", "PRAXIS-DATEN");
            const float ptG = 0.80f * s.schrift;
            const float tabB = std::max(std::round(170.0f * m), schriftFett()->CalcTextSizeA(ptG, 10000.0f, 0.0f, praxisTitel).x + 42.0f * m);
            const ImVec2 tabPts[4] = {
                ImVec2(padX, footerTop),
                ImVec2(padX + tabB - 14.0f * m, footerTop),
                ImVec2(padX + tabB, datenY),
                ImVec2(padX, datenY),
            };
            dl->AddConvexPolyFilled(tabPts, 4, IM_COL32(28, 36, 46, 232));
            dl->AddPolyline(tabPts, 4, IM_COL32(78, 92, 110, 185), ImDrawFlags_Closed, 1.0f);
            dl->AddText(schriftFett(), ptG, ImVec2(std::round(padX + 14.0f * m), std::round(footerTop + 0.5f * (kopfTabH - ptG))),
                        HELL, praxisTitel);

            // Knopf „Alle Werte“ mit geometrischem Auf-/Zuklapp-Dreieck (ohne fehlende Unicode-Pfeilglyphe).
            const char* awText = T("werkbank.alle_werte", "Alle Werte");
            const float awG = 0.78f * s.schrift;
            const ImVec2 awTs = schriftFett()->CalcTextSizeA(awG, 10000.0f, 0.0f, awText);
            const float awTriW = std::round(8.0f * m);
            const float awTriGap = std::round(6.0f * m);
            const float awB = std::max(std::round(112.0f * m), awTs.x + awTriGap + awTriW + 24.0f * m);
            const float awH = std::round(24.0f * m);
            const ImVec2 awPos(padX + praxisB - awB, datenY - awH);
            ImGui::SetCursorScreenPos(awPos);
            if (ImGui::InvisibleButton("##alle_werte_knopf", ImVec2(awB, awH))) {
                ctx.alleWerteOffen = !ctx.alleWerteOffen;
                if (ctx.alleWerteOffen) ctx.popoverOffen = false;
            }
            ctx.merkeOrt("alle_werte");
            const bool awUeber = ImGui::IsItemHovered();
            const ImU32 awBg = alleWerteAktiv ? stilFarbe(s.akzent, 0.28f)
                                              : (awUeber ? IM_COL32(42, 52, 66, 230) : IM_COL32(24, 31, 40, 220));
            const ImU32 awFarbe = alleWerteAktiv ? stilFarbe(s.akzentHell) : (awUeber ? HELL : BLASS);
            dl->AddRectFilled(awPos, ImVec2(awPos.x + awB, awPos.y + awH), awBg, 4.0f * m);
            dl->AddRect(awPos, ImVec2(awPos.x + awB, awPos.y + awH),
                        alleWerteAktiv || awUeber ? stilFarbe(s.akzent, 0.90f) : IM_COL32(78, 92, 110, 185), 4.0f * m);
            const float inhaltB = awTs.x + awTriGap + awTriW;
            const float tx = std::round(awPos.x + 0.5f * (awB - inhaltB));
            dl->AddText(schriftFett(), awG, ImVec2(tx, std::round(awPos.y + 0.5f * (awH - awTs.y))), awFarbe, awText);
            const float triX = tx + awTs.x + awTriGap;
            const float triMitteY = awPos.y + 0.5f * awH;
            const float triH = std::round(3.5f * m);
            if (alleWerteAktiv) {
                dl->AddTriangleFilled(ImVec2(triX, triMitteY - triH), ImVec2(triX + awTriW, triMitteY - triH),
                                      ImVec2(triX + 0.5f * awTriW, triMitteY + triH), awFarbe);
            } else {
                dl->AddTriangleFilled(ImVec2(triX + 0.5f * awTriW, triMitteY - triH), ImVec2(triX, triMitteY + triH),
                                      ImVec2(triX + awTriW, triMitteY + triH), awFarbe);
            }
        }

        // Hauptleiste mit den 6 Kern-Praxiswerten.
        const ImVec2 leisteMin(padX, datenY);
        const ImVec2 leisteMax(padX + praxisB, footerTop + footerH);
        dl->AddRectFilled(leisteMin, leisteMax, IM_COL32(14, 19, 27, 232), 5.0f * m);
        dl->AddRect(leisteMin, leisteMax, IM_COL32(72, 86, 104, 190), 5.0f * m, 0, 1.1f * m);

        struct PraxisEintrag {
            const char* label;
            std::string wert;
            std::string nacktTxt;
            std::string jetztTxt;
            bool zeigeDelta = false;
            bool besser = true;
            bool istVorschau = false;
        };

        auto macheEintrag = [&](const char* label, const std::string& nTxt, const std::string& jTxt, const std::string& dTxt,
                                float nVal, float jVal, float dVal, bool hoeherBesser, float eps) -> PraxisEintrag {
            PraxisEintrag e;
            e.label = label;
            e.nacktTxt = nTxt;
            e.jetztTxt = jTxt;
            const bool vAnders = hatVorschau && std::fabs(dVal - jVal) >= eps;
            const bool nAnders = std::fabs(jVal - nVal) >= eps;
            if (vAnders) {
                e.wert = dTxt;
                e.zeigeDelta = true;
                e.besser = hoeherBesser ? (dVal > jVal) : (dVal < jVal);
                e.istVorschau = true;
            } else {
                e.wert = jTxt;
                e.zeigeDelta = nAnders;
                e.besser = hoeherBesser ? (jVal > nVal) : (jVal < nVal);
            }
            return e;
        };

        const std::array<PraxisEintrag, 6> eintraege = {
            macheEintrag(T("werkbank.stat_schaden", "SCHADEN"),
                         zahlText(pNackt.schadenNah, 0), zahlText(pJetzt.schadenNah, 0), zahlText(pDann.schadenNah, 0),
                         pNackt.schadenNah, pJetzt.schadenNah, pDann.schadenNah, true, 0.4f),
            macheEintrag(T("werkbank.stat_feuerrate", "FEUERRATE"),
                         zahlText(wNackt.feuerrate, 0) + "/min", zahlText(wJetzt.feuerrate, 0) + "/min",
                         zahlText(wDann.feuerrate, 0) + "/min",
                         wNackt.feuerrate, wJetzt.feuerrate, wDann.feuerrate, true, 0.5f),
            macheEintrag(T("werkbank.stat_ttk_25m", "TTK 25m"),
                         formatTtk(pNackt.ttkKoerper25m), formatTtk(pJetzt.ttkKoerper25m), formatTtk(pDann.ttkKoerper25m),
                         pNackt.ttkKoerper25m, pJetzt.ttkKoerper25m, pDann.ttkKoerper25m, false, 0.005f),
            macheEintrag(T("werkbank.stat_treffer", "TREFFER"),
                         std::to_string(pNackt.koerperTreffer25m), std::to_string(pJetzt.koerperTreffer25m),
                         std::to_string(pDann.koerperTreffer25m),
                         static_cast<float>(pNackt.koerperTreffer25m), static_cast<float>(pJetzt.koerperTreffer25m),
                         static_cast<float>(pDann.koerperTreffer25m), false, 0.5f),
            macheEintrag(T("werkbank.stat_nachladen", "NACHLADEN"),
                         zahlText(pNackt.nachladenTaktisch, 1) + " s", zahlText(pJetzt.nachladenTaktisch, 1) + " s",
                         zahlText(pDann.nachladenTaktisch, 1) + " s",
                         pNackt.nachladenTaktisch, pJetzt.nachladenTaktisch, pDann.nachladenTaktisch, false, 0.04f),
            macheEintrag(T("werkbank.stat_gewicht", "GEWICHT"),
                         zahlText(pNackt.gewichtKg, 1) + " kg", zahlText(pJetzt.gewichtKg, 1) + " kg",
                         zahlText(pDann.gewichtKg, 1) + " kg",
                         pNackt.gewichtKg, pJetzt.gewichtKg, pDann.gewichtKg, false, 0.04f),
        };

        // Automatische Schriftgröße, damit alle 6 Praxis-Einträge auch bei 1280×720 luftig passen.
        float lblG = 0.78f * s.schrift;
        float valG = 0.88f * s.schrift;
        const float innenPad = std::round(16.0f * m);
        const float triG = std::round(9.0f * m);
        auto berechneBreite = [&](float lg, float vg) -> float {
            float sum = 2.0f * innenPad;
            for (std::size_t i = 0; i < eintraege.size(); ++i) {
                if (i > 0) sum += std::round(18.0f * m);
                sum += schriftNormal()->CalcTextSizeA(lg, 10000.0f, 0.0f, eintraege[i].label).x + std::round(6.0f * m);
                sum += schriftFett()->CalcTextSizeA(vg, 10000.0f, 0.0f, eintraege[i].wert.c_str()).x;
                if (eintraege[i].zeigeDelta) sum += triG + std::round(5.0f * m);
            }
            return sum;
        };
        const float wunschB = berechneBreite(lblG, valG);
        if (wunschB > praxisB && wunschB > 1.0f) {
            const float skal = std::max(0.72f, (praxisB - 8.0f * m) / wunschB);
            lblG *= skal;
            valG *= skal;
        }

        const float echteB = berechneBreite(lblG, valG);
        const float extraProLuecke = eintraege.size() > 1
                                         ? std::max(0.0f, (praxisB - echteB) / static_cast<float>(eintraege.size() - 1))
                                         : 0.0f;
        const float mitteY = datenY + 0.5f * datenH;
        float x = padX + innenPad;

        for (std::size_t i = 0; i < eintraege.size(); ++i) {
            const PraxisEintrag& e = eintraege[i];
            if (i > 0) {
                const float punktX = x + 0.5f * (std::round(18.0f * m) + extraProLuecke);
                dl->AddCircleFilled(ImVec2(punktX, mitteY), std::max(1.5f, 1.8f * m), IM_COL32(105, 118, 136, 175), 8);
                x += std::round(18.0f * m) + extraProLuecke;
            }
            const float startX = x;
            const ImVec2 lTs = schriftNormal()->CalcTextSizeA(lblG, 10000.0f, 0.0f, e.label);
            const ImVec2 vTs = schriftFett()->CalcTextSizeA(valG, 10000.0f, 0.0f, e.wert.c_str());

            dl->AddText(schriftNormal(), lblG, ImVec2(std::round(x), std::round(mitteY - 0.5f * lTs.y)), BLASS, e.label);
            x += lTs.x + std::round(6.0f * m);

            const ImU32 valFarbe = e.istVorschau ? (e.besser ? GRUEN : ROT_TON) : HELL;
            dl->AddText(schriftFett(), valG, ImVec2(std::round(x), std::round(mitteY - 0.5f * vTs.y)), valFarbe, e.wert.c_str());
            x += vTs.x;

            if (e.zeigeDelta) {
                x += std::round(5.0f * m);
                zeichneDeltaDreieck(dl, x, mitteY, triG, e.besser);
                x += triG;
            }

            // Tooltip mit Nackt / Aktuell / Vorschau beim Überfahren.
            ImGui::SetCursorScreenPos(ImVec2(startX, datenY));
            ImGui::Dummy(ImVec2(std::max(10.0f, x - startX), datenH));
            if (ImGui::IsItemHovered()) {
                std::string tip = std::string(e.label) + ": " + e.jetztTxt;
                if (e.nacktTxt != e.jetztTxt) {
                    tip += Tf("werkbank_praxis.nackt_hinweis", "\nNackte Waffe: {0}", {e.nacktTxt});
                }
                if (e.istVorschau) {
                    tip += Tf("werkbank_praxis.vorschau_hinweis", "\nMit dem Teil unter der Maus: {0}", {e.wert});
                }
                ImGui::SetTooltip("%s", tip.c_str());
            }
        }

        // Rechte Aktionsknöpfe: „Zufalls-Bau“ & „Alles abbauen“.
        const float aktionX = padX + praxisB + std::round(18.0f * m);
        const float knopfH = datenH;
        ImGui::SetCursorScreenPos(ImVec2(aktionX, datenY));
        if (zeichnePillKnopf("##umbau_zufall", T("werkbank_praxis.zufalls_bau", "Zufalls-Bau"),
                             ImVec2(aktionKnopfB, knopfH), false, false, waffeGesperrt, nullptr, nullptr, 0.86f)) {
            wendeZufallsBauAn(ctx);
        }
        ctx.merkeOrt("zufalls_bau");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", waffeGesperrt
                                        ? T("werkbank_praxis.zufalls_bau_gesperrt_tip", "Die Waffe ist noch gesperrt.")
                                        : T("werkbank_praxis.zufalls_bau_tip",
                                            "Wählt zufällig freigeschaltete Teile für diese Waffe aus."));
        }

        ImGui::SetCursorScreenPos(ImVec2(aktionX + aktionKnopfB + knopfLuecke, datenY));
        if (zeichnePillKnopf("##umbau_alles_abbauen", T("werkbank.alles_abbauen", "Alles abbauen"),
                             ImVec2(aktionKnopfB, knopfH), false, false, bau.leer(), nullptr, nullptr, 0.86f)) {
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

    // 9. Freies Drehen & Zoomen der 3D-Waffe per Maus auf der freien Bühne.
    if (!mausAufKarte && !mausAufPopover && !mausAufAlleWerte) {
        verarbeiteWaffenKamera(ctx, ImVec2(0.0f, headerH), ImVec2(W, footerTop));
    }
}

} // namespace milly::werkbank
