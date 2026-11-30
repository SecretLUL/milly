// Werkbank – gemeinsame Waffenwerte-Bausteine für den Waffen-Wechsler (Ansicht 2) und den Umbau (Ansicht 3):
//   - die sechs Übersichts-Balken; mit einem Vergleichs-Bau zeigen sie grün, was besser wird, und rot, was
//     schlechter wird (im Wechsler: gewählte gegen ausgerüstete Waffe, im Umbau: Teil unter der Maus),
//   - die Zeilen „Außerdem“: alles, was ein Teil ändert und in keinem Balken steckt (Lautstärke, Magazin, Laser …),
//   - die Liste aller genauen Werte für die Details-Spalte im Umbau.
// Gerechnet wird im Spielkern (kern/bau.h: kernBalken, weitereAenderungen, kennzahlen), hier wird nur gezeichnet.
#include "darstellung/werkbank_intern.h"

#include "darstellung/menue_hilfe.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace milly::werkbank {

namespace {

const char* balkenName(const KernBalken& b) {
    switch (b.art) {
    case KernBalkenArt::Schaden: return T("werkbank.wirkung_schaden", "Schaden");
    case KernBalkenArt::Feuerrate: return T("werkbank.wirkung_feuerrate", "Feuerrate");
    case KernBalkenArt::Reichweite:
        return b.flugtempo ? T("werkbank.wirkung_projektiltempo", "Flugtempo") : T("werkbank.wirkung_reichweite", "Reichweite");
    case KernBalkenArt::Kontrolle: return T("werkbank.wechsler_stat_kontrolle", "Kontrolle");
    case KernBalkenArt::Mobilitaet: return T("werkbank.wechsler_stat_mobilitaet", "Mobilität");
    case KernBalkenArt::Handhabung: return T("werkbank.stat_handhabung", "Handhabung");
    }
    return "";
}

const char* balkenErklaerung(const KernBalken& b) {
    switch (b.art) {
    case KernBalkenArt::Schaden: return T("werkbank.balken_tip_schaden", "Schaden pro Schuss auf kurze Entfernung.");
    case KernBalkenArt::Feuerrate: return T("werkbank.balken_tip_feuerrate", "Schüsse pro Minute.");
    case KernBalkenArt::Reichweite:
        return b.flugtempo ? T("werkbank.balken_tip_flugtempo", "So schnell fliegt das Geschoss.")
                           : T("werkbank.balken_tip_reichweite", "Bis zu dieser Entfernung macht die Waffe vollen Schaden.");
    case KernBalkenArt::Kontrolle:
        return T("werkbank.balken_tip_kontrolle", "Wie ruhig die Waffe bleibt: Rückstoß, Streuung und Wackeln im Visier.");
    case KernBalkenArt::Mobilitaet:
        return T("werkbank.balken_tip_mobilitaet", "Wie schnell du mit der Waffe bist: Laufen, Bewegen im Visier, Rutschen.");
    case KernBalkenArt::Handhabung:
        return T("werkbank.balken_tip_handhabung", "Wie schnell die Waffe schussbereit ist: Zielen, Sprint zu Schuss, Ziehen, Nachladen.");
    }
    return "";
}

std::string balkenWertText(const KernBalken& b) {
    switch (b.art) {
    case KernBalkenArt::Schaden:
        if (b.kugeln > 1) return zahlText(b.zahl / static_cast<float>(b.kugeln), 0) + "\xC3\x97" + std::to_string(b.kugeln);
        return zahlText(b.zahl, 0);
    case KernBalkenArt::Feuerrate: return zahlText(b.zahl, 0) + "/min";
    case KernBalkenArt::Reichweite: return zahlText(b.zahl, 0) + (b.flugtempo ? " m/s" : " m");
    default: return zahlText(b.zahl, 0);
    }
}

// „+3“, „-12“; kleine Änderungen mit einer Nachkommastelle („-0,4“), damit auch ein leichtes Teil sichtbar bleibt.
std::string deltaText(float d) {
    const std::string betrag = zahlText(std::fabs(d), std::fabs(d) < 0.95f ? 1 : 0);
    return (d > 0.0f ? "+" : "-") + betrag;
}

// Zeichnet rechtsbündig „alt → neu“: alt blass, Pfeil, neu fett in `farbe`. Wird es breiter als maxBreite, schrumpft
// die Schrift ein Stück. Liefert die linke Kante (dort endet der Platz für die Beschriftung).
float zeichneAltNeu(ImDrawList* dl, const Stil& s, float m, float rechtsX, float mitteY, float groesse, const std::string& alt,
                    const std::string& neu, ImU32 farbe, float maxBreite) {
    float g = groesse;
    const float pad = 4.0f * m;
    auto messe = [&](float gg, float* pfeilH, float* pfeilB, ImVec2* sAlt, ImVec2* sNeu) {
        *pfeilH = std::round(0.74f * gg);
        *pfeilB = symbole().breite("pfeil_rechts", *pfeilH);
        *sAlt = schriftNormal()->CalcTextSizeA(gg, 10000.0f, 0.0f, alt.c_str());
        *sNeu = schriftFett()->CalcTextSizeA(gg, 10000.0f, 0.0f, neu.c_str());
        return sAlt->x + *pfeilB + 2.0f * pad + sNeu->x;
    };
    float pfeilH = 0.0f, pfeilB = 0.0f;
    ImVec2 sAlt{}, sNeu{};
    float ges = messe(g, &pfeilH, &pfeilB, &sAlt, &sNeu);
    if (ges > maxBreite && ges > 1.0f) {
        g *= std::max(0.72f, maxBreite / ges);
        ges = messe(g, &pfeilH, &pfeilB, &sAlt, &sNeu);
    }
    const float xNeu = rechtsX - sNeu.x;
    const float xPfeil = xNeu - pad - pfeilB;
    const float xAlt = xPfeil - pad - sAlt.x;
    dl->AddText(schriftNormal(), g, ImVec2(std::round(xAlt), std::round(mitteY - 0.5f * sAlt.y)), BLASS, alt.c_str());
    menueSymbolBei(dl, "pfeil_rechts", std::round(xPfeil), std::round(mitteY - 0.5f * pfeilH), pfeilH, stilFarbe(s.akzentHell));
    dl->AddText(schriftFett(), g, ImVec2(std::round(xNeu), std::round(mitteY - 0.5f * sNeu.y)), farbe, neu.c_str());
    return xAlt;
}

// Anzeige-Namen der „Außerdem“-Zeilen (Kennung aus kern/bau.cpp: weitereAenderungen).
struct AenderungName {
    const char* kennung;
    const char* schluessel;
    const char* standard;
};
const AenderungName AENDERUNG_NAMEN[] = {
    {"magazin", "werkbank_aenderung.magazin", "Magazin"},
    {"lautstaerke", "werkbank_aenderung.lautstaerke", "Lautstärke"},
    {"muendungsfeuer", "werkbank_aenderung.muendungsfeuer", "Mündungsfeuer"},
    {"gegen_panzerung", "werkbank_aenderung.gegen_panzerung", "Schaden gegen Panzerung"},
    {"gegen_ungepanzerte", "werkbank_aenderung.gegen_ungepanzerte", "Schaden gegen Ungepanzerte"},
    {"durchschlag", "werkbank_aenderung.durchschlag", "Durchschlag"},
    {"explosionsradius", "werkbank_aenderung.explosionsradius", "Explosionsradius"},
    {"zoom", "werkbank_aenderung.zoom", "Zoom"},
    {"kugeln", "werkbank_aenderung.kugeln", "Kugeln pro Schuss"},
    {"brandschaden", "werkbank_aenderung.brandschaden", "Brandschaden"},
    {"zweibein", "werkbank_aenderung.zweibein", "Rückstoß, wenn aufgelegt"},
    {"zweites_nachladen", "werkbank_aenderung.zweites_nachladen", "Jedes zweite Nachladen"},
    {"feuerstoss", "werkbank_aenderung.feuerstoss", "Feuerrate im Feuerstoß"},
    {"schnelle_patronen", "werkbank_aenderung.schnelle_patronen", "Schnell geladene Patronen"},
    {"optik_rotpunkt", "werkbank_aenderung.optik_rotpunkt", "Rotpunkt-Visier"},
    {"optik_holo", "werkbank_aenderung.optik_holo", "Holo-Visier"},
    {"optik_waermebild", "werkbank_aenderung.optik_waermebild", "Wärmebild"},
    {"unterlauf_granatwerfer", "werkbank_aenderung.unterlauf_granatwerfer", "Zweite Waffe: Granatwerfer"},
    {"unterlauf_schrot", "werkbank_aenderung.unterlauf_schrot", "Zweite Waffe: Schrot"},
    {"sprengbolzen", "werkbank_aenderung.sprengbolzen", "Sprengspitze"},
    {"blendbolzen", "werkbank_aenderung.blendbolzen", "Blendspitze"},
    {"rauchbolzen", "werkbank_aenderung.rauchbolzen", "Rauchspitze"},
    {"laser", "werkbank_aenderung.laser", "Laserstrahl"},
    {"lampe", "werkbank_aenderung.lampe", "Taschenlampe"},
    {"feuermodi", "werkbank_aenderung.feuermodi", "Feuermodi wählbar"},
    {"keine_leuchtspur", "werkbank_aenderung.keine_leuchtspur", "Keine Leuchtspur"},
    {"helm_durchschlag", "werkbank_aenderung.helm_durchschlag", "Durchschlägt Helme"},
    {"ohne_pumpe", "werkbank_aenderung.ohne_pumpe", "Schießt ohne Pumpen"},
    {"trommel_nachladen", "werkbank_aenderung.trommel_nachladen", "Lädt alles auf einmal"},
};

const char* aenderungName(const char* kennung) {
    for (const AenderungName& n : AENDERUNG_NAMEN) {
        if (std::strcmp(n.kennung, kennung) == 0) return T(n.schluessel, n.standard);
    }
    return kennung;
}

std::string mitEinheit(float wert, int stellen, const char* einheit) {
    std::string t = zahlText(wert, stellen);
    if (einheit && einheit[0] != '\0') {
        // „%“ und „x“ stehen wie überall in der Werkbank mit Abstand, „/s“ direkt an der Zahl.
        if (einheit[0] != '/') t += ' ';
        t += einheit;
    }
    return t;
}

} // namespace

float kernBalkenBlockHoehe(const WerkbankKontext& ctx) {
    return static_cast<float>(KERNBALKEN_ANZAHL) * std::round(32.0f * ctx.m);
}

void zeichneKernBalkenBlock(WerkbankKontext& ctx, ImDrawList* dl, ImVec2 ort, float breite, const WaffenWerte& gezeigt,
                            const WaffenWerte* vergleich, bool mitDelta) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const auto balken = kernBalken(gezeigt);
    const auto basis = vergleich ? kernBalken(*vergleich) : balken;

    const float zh = std::round(32.0f * m);
    const float textG = 0.90f * s.schrift;
    const float deltaG = 0.80f * s.schrift;
    const float labelB = std::round(112.0f * m);
    const float deltaB = mitDelta ? std::round(50.0f * m) : 0.0f;
    const float wertB = std::round(80.0f * m) + deltaB;
    const float barX = ort.x + labelB;
    const float barB = std::max(40.0f * m, breite - labelB - wertB - 12.0f * m);
    const float barH = std::round(7.0f * m);
    const float minStueck = std::max(4.0f, std::round(7.0f * m)); // so breit ist das farbige Stück mindestens

    for (int i = 0; i < KERNBALKEN_ANZAHL; ++i) {
        const KernBalken& b = balken[static_cast<std::size_t>(i)];
        const KernBalken& v = basis[static_cast<std::size_t>(i)];
        const float y = ort.y + static_cast<float>(i) * zh;
        const float differenz = b.zahl - v.zahl;
        // Meter gegen Meter pro Sekunde (Projektilwaffe gegen Kugelwaffe im Wechsler) lässt sich nicht vergleichen.
        const bool anders = vergleich && b.flugtempo == v.flugtempo && std::fabs(differenz) >= KERNBALKEN_SCHWELLE;
        const bool besser = differenz > 0.0f;
        const ImU32 farbe = besser ? GRUEN : ROT_TON;

        const ImVec2 nameGr = schriftNormal()->CalcTextSizeA(textG, 10000.0f, 0.0f, balkenName(b));
        const float textY = std::round(y + 0.5f * (zh - nameGr.y));
        dl->AddText(schriftNormal(), textG, ImVec2(ort.x, textY), HELL, balkenName(b));

        const float by = std::round(y + 0.5f * (zh - barH));
        dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + barB, by + barH), IM_COL32(46, 52, 62, 235), 3.0f);
        const float wPx = barB * std::clamp(b.anteil, 0.0f, 1.0f);
        if (!anders) {
            dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + wPx, by + barH), stilFarbe(s.akzent), 3.0f);
        } else {
            // Bis zum kleineren Wert bleibt der Balken wie er ist; das Stück dazwischen ist der Gewinn (grün) bzw.
            // der Verlust (rot). Auch eine winzige Änderung bekommt ein sichtbares Stück.
            const float vPx = barB * std::clamp(v.anteil, 0.0f, 1.0f);
            float von = std::min(wPx, vPx), bis = std::max(wPx, vPx);
            if (bis - von < minStueck) {
                bis = std::min(barB, von + minStueck);
                von = std::max(0.0f, bis - minStueck);
            }
            dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + von, by + barH), stilFarbe(s.akzent), 3.0f);
            dl->AddRectFilled(ImVec2(barX + von, by), ImVec2(barX + bis, by + barH), farbe, 3.0f);
        }

        const std::string wert = balkenWertText(b);
        const ImVec2 wGr = schriftNormal()->CalcTextSizeA(textG, 10000.0f, 0.0f, wert.c_str());
        const float rechts = ort.x + breite;
        dl->AddText(schriftNormal(), textG, ImVec2(std::round(rechts - deltaB - wGr.x), textY), anders ? farbe : HELL, wert.c_str());
        if (anders && mitDelta) {
            const std::string delta = deltaText(differenz);
            const ImVec2 dGr = schriftFett()->CalcTextSizeA(deltaG, 10000.0f, 0.0f, delta.c_str());
            dl->AddText(schriftFett(), deltaG, ImVec2(std::round(rechts - dGr.x), std::round(y + 0.5f * (zh - dGr.y))), farbe,
                        delta.c_str());
        }

        // Erklärung beim Überfahren: was der Balken bedeutet und (bei einer Vorschau) der Wert davor.
        ImGui::SetCursorScreenPos(ImVec2(ort.x, y));
        ImGui::PushID(9200 + i);
        ImGui::Dummy(ImVec2(breite, zh));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) {
            std::string tip = std::string(balkenName(b)) + ": " + wert + "\n" + balkenErklaerung(b);
            if (anders) tip += Tf("werkbank.balken_tip_vorher", "\nBisher: {0}", {balkenWertText(v)});
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
}

int zeichneWeitereAenderungen(WerkbankKontext& ctx, ImDrawList* dl, ImVec2 ort, float breite, const WaffenWerte& jetzt,
                              const WaffenWerte& dann, int maxZeilen) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const std::vector<WeitereAenderung> liste = weitereAenderungen(jetzt, dann);
    const float zh = std::round(22.0f * m);
    const float nameG = 0.82f * s.schrift;
    const float wertG = 0.84f * s.schrift;
    if (liste.empty() || maxZeilen <= 0) return 0;

    const int anzahl = static_cast<int>(liste.size());
    // Passt nicht alles hin, nennt die letzte Zeile, wie viele noch fehlen (alle stehen in den Details).
    const int voll = anzahl <= maxZeilen ? anzahl : maxZeilen - 1;
    for (int i = 0; i < voll; ++i) {
        const WeitereAenderung& ae = liste[static_cast<std::size_t>(i)];
        const float mitteY = ort.y + (static_cast<float>(i) + 0.5f) * zh;
        const ImU32 farbe = ae.wertung > 0 ? GRUEN : (ae.wertung < 0 ? ROT_TON : HELL);
        const float rechts = ort.x + breite;
        float wertLinks = rechts;
        if (ae.schalter) {
            const char* zustand = ae.nachher > 0.5f ? T("werkbank.aenderung_dazu", "kommt dazu") : T("werkbank.aenderung_weg", "entfällt");
            const ImVec2 zGr = schriftFett()->CalcTextSizeA(wertG, 10000.0f, 0.0f, zustand);
            wertLinks = rechts - zGr.x;
            dl->AddText(schriftFett(), wertG, ImVec2(std::round(wertLinks), std::round(mitteY - 0.5f * zGr.y)), farbe, zustand);
        } else {
            wertLinks = zeichneAltNeu(dl, s, m, rechts, mitteY, wertG, zahlText(ae.vorher, ae.nachkommastellen),
                                      mitEinheit(ae.nachher, ae.nachkommastellen, ae.einheit), farbe, 0.50f * breite);
        }
        const char* name = aenderungName(ae.kennung);
        const ImVec2 nGr = schriftNormal()->CalcTextSizeA(nameG, 10000.0f, 0.0f, name);
        dl->PushClipRect(ImVec2(ort.x, mitteY - 0.5f * zh), ImVec2(std::max(ort.x + 20.0f, wertLinks - 8.0f * m), mitteY + 0.5f * zh), true);
        dl->AddText(schriftNormal(), nameG, ImVec2(ort.x, std::round(mitteY - 0.5f * nGr.y)), HELL, name);
        dl->PopClipRect();
    }
    if (voll < anzahl) {
        const std::string rest = Tf("werkbank.aenderung_weitere", "+ {0} weitere (siehe Details)", {std::to_string(anzahl - voll)});
        const ImVec2 rGr = schriftNormal()->CalcTextSizeA(nameG, 10000.0f, 0.0f, rest.c_str());
        const float mitteY = ort.y + (static_cast<float>(voll) + 0.5f) * zh;
        dl->AddText(schriftNormal(), nameG, ImVec2(ort.x, std::round(mitteY - 0.5f * rGr.y)), BLASS, rest.c_str());
        return voll + 1;
    }
    return voll;
}

void zeichneAlleWerteListe(WerkbankKontext& ctx, const WaffenWerte& wJetzt, const WaffenWerte& wDann, bool hatVorschau) {
    const Stil& s = ctx.stil;
    const float m = ctx.m;
    const std::vector<Kennzahl> jetzt = kennzahlen(wJetzt);
    const std::vector<Kennzahl> dann = kennzahlen(wDann);
    const bool vergleichbar = hatVorschau && dann.size() == jetzt.size();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float breite = ImGui::GetContentRegionAvail().x;
    // Zwei Spalten, solange Name und „alt → neu“ nebeneinander passen; in schmalen Formaten (4:3) eine Spalte.
    const int spalten = breite >= 420.0f * m ? 2 : 1;
    const float luecke = std::round(16.0f * m);
    const float sb = std::floor((breite - luecke * static_cast<float>(spalten - 1)) / static_cast<float>(spalten));
    const float zh = std::round(25.0f * m);
    const float nameG = 0.80f * s.schrift;
    const float wertG = 0.84f * s.schrift;
    const std::size_t proSpalte = (jetzt.size() + static_cast<std::size_t>(spalten) - 1) / static_cast<std::size_t>(spalten);

    for (std::size_t i = 0; i < jetzt.size(); ++i) {
        const Kennzahl& k = jetzt[i];
        const std::size_t spalte = i / proSpalte, reihe = i % proSpalte;
        const ImVec2 a(start.x + static_cast<float>(spalte) * (sb + luecke), start.y + static_cast<float>(reihe) * zh);
        const ImVec2 b(a.x + sb, a.y + zh);
        if ((reihe & 1u) == 0u) dl->AddRectFilled(a, b, stilFarbe(s.flaeche, 0.36f), 3.0f);

        const float mitteY = a.y + 0.5f * zh;
        const float rechts = b.x - 6.0f * m;
        const float schwelle = 0.5f * std::pow(10.0f, -static_cast<float>(k.nachkommastellen));
        const bool anders = vergleichbar && std::fabs(dann[i].wert - k.wert) >= schwelle;
        float wertLinks = rechts;
        if (anders) {
            const bool besser = k.hoeherIstBesser ? dann[i].wert > k.wert : dann[i].wert < k.wert;
            wertLinks = zeichneAltNeu(dl, s, m, rechts, mitteY, wertG, zahlText(k.wert, k.nachkommastellen),
                                      mitEinheit(dann[i].wert, k.nachkommastellen, k.einheit), besser ? GRUEN : ROT_TON, 0.58f * sb);
        } else {
            const std::string wert = mitEinheit(k.wert, k.nachkommastellen, k.einheit);
            const ImVec2 wGr = schriftFett()->CalcTextSizeA(wertG, 10000.0f, 0.0f, wert.c_str());
            wertLinks = rechts - wGr.x;
            dl->AddText(schriftFett(), wertG, ImVec2(std::round(wertLinks), std::round(mitteY - 0.5f * wGr.y)), HELL, wert.c_str());
        }
        const ImVec2 nGr = schriftNormal()->CalcTextSizeA(nameG, 10000.0f, 0.0f, Tw(k.name));
        dl->PushClipRect(ImVec2(a.x, a.y), ImVec2(std::max(a.x + 20.0f, wertLinks - 6.0f * m), b.y), true);
        dl->AddText(schriftNormal(), nameG, ImVec2(std::round(a.x + 6.0f * m), std::round(mitteY - 0.5f * nGr.y)), BLASS, Tw(k.name));
        dl->PopClipRect();
    }
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(breite, static_cast<float>(proSpalte) * zh));
}

} // namespace milly::werkbank
