// Werkbank – Ansicht 4: Skins & Anhänger Katalog-Dock.
//
// Obere ~60 %: vollständig freie 3D-Waffenbühne (freies Drehen & Zoomen für alle 41 Tarnmuster
// inkl. animierter/reaktiver Skins sowie alle 3D-Anhänger und Trophäen).
// Untere ~38 %: vollbreites halbtransparentes Katalog-Dock mit Kategorie-Pills
// (ALLE, TAKTIK, DESIGN, METALL, ANIMIERT, REAKTIV), Umschalter „Tarnmuster | Anhänger“,
// großem 2×6-Vorschau-Kachelraster mit prozeduralen Muster-Vorschauen (ImDrawList) und
// rechtem Info-/Fortschritts-/Ausrüsten-Feld.
#include "darstellung/werkbank_intern.h"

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

// Kürzt einen UTF-8-Text sauber mit „…“, falls er breiter als maxBreite ist.
std::string kuerzeDockText(ImFont* font, float groesse, const std::string& text, float maxBreite) {
    if (maxBreite <= 4.0f || text.empty()) return {};
    if (font->CalcTextSizeA(groesse, 10000.0f, 0.0f, text.c_str()).x <= maxBreite) return text;
    static const char* ELLIPSE = "\xE2\x80\xA6";
    const float ellB = font->CalcTextSizeA(groesse, 10000.0f, 0.0f, ELLIPSE).x;
    if (ellB >= maxBreite) return ELLIPSE;
    std::size_t ende = text.size();
    while (ende > 0) {
        --ende;
        while (ende > 0 && (static_cast<unsigned char>(text[ende]) & 0xC0u) == 0x80u) --ende;
        const std::string teil = text.substr(0, ende) + ELLIPSE;
        if (font->CalcTextSizeA(groesse, 10000.0f, 0.0f, teil.c_str()).x <= maxBreite) return teil;
    }
    return ELLIPSE;
}

inline ImU32 rgbaSkal(int r, int g, int b, int a, float dim) {
    const int rr = std::clamp(static_cast<int>(static_cast<float>(r) * dim), 0, 255);
    const int gg = std::clamp(static_cast<int>(static_cast<float>(g) * dim), 0, 255);
    const int bb = std::clamp(static_cast<int>(static_cast<float>(b) * dim), 0, 255);
    return IM_COL32(rr, gg, bb, std::clamp(a, 0, 255));
}

inline ImU32 hexSkal(unsigned int hex, float faktor, int alpha = 255) {
    const int r = static_cast<int>((hex >> 16) & 0xFFu);
    const int g = static_cast<int>((hex >> 8) & 0xFFu);
    const int b = static_cast<int>(hex & 0xFFu);
    return rgbaSkal(r, g, b, alpha, faktor);
}

// Echte GPU-Skin-Vorschau-Kachel (aus Zeichner::aktualisiereSkinVorschauen) oder fallback.
void zeichneSkinKachelEcht(ImDrawList* dl, ImVec2 a, ImVec2 b, unsigned int texId, bool offen, float rundung) {
    if (texId != 0) {
        const ImU32 tint = offen ? IM_COL32(255, 255, 255, 255) : IM_COL32(126, 126, 126, 255);
        dl->AddImageRounded(ImTextureID(static_cast<std::uintptr_t>(texId)), a, b,
                            ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), tint, rundung);
    } else {
        dl->AddRectFilled(a, b, offen ? IM_COL32(34, 40, 48, 255) : IM_COL32(20, 24, 30, 255), rundung);
    }
}

// Prozedurale Vorschau-Kachel für Anhänger & Trophäen-Anhänger.
void zeichneAnhaengerKachelMuster(ImDrawList* dl, ImVec2 a, ImVec2 b, const AttachmentWerte* teil, bool offen) {
    const float w = b.x - a.x;
    const float h = b.y - a.y;
    const float dim = offen ? 1.0f : 0.48f;
    const float mx = 0.5f * (a.x + b.x);
    const float my = a.y + 0.42f * h;

    dl->PushClipRect(a, b, true);
    dl->AddRectFilledMultiColor(a, b, rgbaSkal(28, 35, 46, 255, dim), rgbaSkal(20, 26, 36, 255, dim),
                                rgbaSkal(12, 16, 24, 255, dim), rgbaSkal(18, 24, 32, 255, dim));

    if (!teil) {
        dl->AddCircle(ImVec2(mx, my), h * 0.20f, rgbaSkal(130, 142, 158, 120, dim), 24, 1.5f);
        menueSymbolMitte(dl, "kreuz", mx, my, h * 0.22f, rgbaSkal(155, 166, 180, 180, dim));
        dl->PopClipRect();
        return;
    }

    const unsigned int hex = teil->hatFarbe ? teil->farbe : 0xD4AF37u;
    const bool istTrophaee = teil->id.rfind("trophaee_", 0) == 0;
    // Sanfter Hintergrund-Halo in der Anhängerfarbe.
    dl->AddCircleFilled(ImVec2(mx, my), h * 0.30f, hexSkal(hex, dim, 52), 28);
    dl->AddCircle(ImVec2(mx, my), h * 0.26f, hexSkal(hex, dim, istTrophaee ? 190 : 120), 28, istTrophaee ? 1.8f : 1.2f);

    const char* sym = "slot_anhaenger";
    if (teil->id == "trophaee_juggernaut_helm") sym = "gegner_juggernaut";
    else if (teil->id == "trophaee_rotes_fass") sym = "fass";
    else if (teil->id == "trophaee_sniper_patrone") sym = "gegner_sniper";
    else if (teil->id == "trophaee_bomber_zuender") sym = "gegner_bomber";
    else if (teil->id == "trophaee_hardcore_schaedel") sym = "hardcore";
    else if (istTrophaee) sym = "trophaee";

    menueSymbolMitte(dl, sym, mx, my, h * 0.36f, hexSkal(hex, dim, 255));
    if (istTrophaee) {
        const float th = std::max(12.0f, h * 0.14f);
        menueSymbolBei(dl, "trophaee", a.x + 8.0f, a.y + 8.0f, th, rgbaSkal(246, 198, 72, 230, dim));
    }
    dl->PopClipRect();
}

// Ermittelt Fortschritt (0..1) und Kurztext für das rechte Info-Panel.
struct FreischaltStand {
    bool frei = true;
    float anteil = 1.0f;
    std::string statusText;
    std::string bedingungText;
};

FreischaltStand berechneFreischaltStand(const WerkbankKontext& ctx, WaffenKlasse klasse, const AttachmentWerte* teil, bool anhaenger) {
    FreischaltStand out;
    if (!teil) {
        out.frei = true;
        out.anteil = 1.0f;
        out.statusText = T("werkbank.status_freigeschaltet", "Freigeschaltet");
        return out;
    }

    const Werte& werte = ctx.werte;
    const Fortschritt* f = ctx.fortschritt;
    const bool waffeOffen = ctx.waffeIstFrei(klasse);
    out.frei = ctx.teilIstFrei(klasse, teil->id) && waffeOffen;
    if (out.frei || !f) {
        out.frei = true;
        out.anteil = 1.0f;
        out.statusText = T("werkbank.status_freigeschaltet", "Freigeschaltet");
        return out;
    }

    if (!waffeOffen) {
        out.anteil = 0.0f;
        out.statusText = T("werkbank.waffe_gesperrt", "Waffe gesperrt");
        out.bedingungText = ctx.teilSperrGrund(klasse, teil->id);
        return out;
    }

    // 1. Trophäen-Anhänger prüfen.
    if (anhaenger) {
        for (const TrophaeenAufgabe& ta : werte.fortschritt.trophaeen) {
            if (ta.teil != teil->id) continue;
            int stand = 0;
            for (const auto& [tid, n] : f->trophaeenStand) {
                if (tid == ta.teil) stand = n;
            }
            const int ziel = std::max(ta.anzahl, 1);
            out.anteil = std::clamp(static_cast<float>(stand) / static_cast<float>(ziel), 0.0f, 1.0f);
            out.statusText = tausender(stand) + " / " + tausender(ziel);
            out.bedingungText = trophaeeSperrGrund(werte, *f, teil->id);
            return out;
        }
    }

    // 2. Tarnmuster-Herausforderung prüfen.
    if (!anhaenger) {
        for (const TarnAufgabe& t : werte.fortschritt.tarnmuster) {
            if (t.teil != teil->id) continue;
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
                out.anteil = std::clamp(static_cast<float>(stand) / static_cast<float>(WAFFEN_ANZAHL), 0.0f, 1.0f);
                out.statusText = std::to_string(stand) + " / " + std::to_string(WAFFEN_ANZAHL);
                out.bedingungText = ctx.teilSperrGrund(klasse, teil->id);
                return out;
            }
            const WaffenFortschritt& wf = f->waffe(klasse);
            bool bereit = true;
            for (const std::string& vorher : t.nach) {
                if (std::find(wf.tarnFrei.begin(), wf.tarnFrei.end(), vorher) == wf.tarnFrei.end()) {
                    bereit = false;
                    break;
                }
            }
            if (!bereit) {
                out.anteil = 0.0f;
                out.statusText = T("fortschritt.erst_davor", "erst die Muster davor");
                out.bedingungText = ctx.teilSperrGrund(klasse, teil->id);
                return out;
            }
            int stand = 0;
            for (const auto& [tid, n] : wf.tarnStand) {
                if (tid == t.teil) stand = n;
            }
            const int ziel = std::max(t.anzahl, 1);
            out.anteil = std::clamp(static_cast<float>(stand) / static_cast<float>(ziel), 0.0f, 1.0f);
            out.statusText = tausender(stand) + " / " + tausender(ziel);
            out.bedingungText = ctx.teilSperrGrund(klasse, teil->id);
            return out;
        }
    }

    // 3. Waffenlevel- oder Spielerlevel-Freischaltung.
    const int abWaffe = teilAbWaffenlevel(werte, klasse, teil->id);
    if (abWaffe > 1) {
        const int aktuell = waffenLevel(werte.fortschritt, f->waffe(klasse).xp).level;
        out.anteil = std::clamp(static_cast<float>(aktuell) / static_cast<float>(abWaffe), 0.0f, 1.0f);
        out.statusText = ctx.teilSperrGrund(klasse, teil->id);
        return out;
    }
    const int abSpieler = teilAbSpielerlevel(werte, teil->id);
    if (abSpieler > 0) {
        const int aktuell = spielerLevel(werte.fortschritt, f->spielerXp).level;
        out.anteil = std::clamp(static_cast<float>(aktuell) / static_cast<float>(abSpieler), 0.0f, 1.0f);
        out.statusText = ctx.teilSperrGrund(klasse, teil->id);
        return out;
    }

    out.anteil = 0.0f;
    out.statusText = ctx.teilSperrGrund(klasse, teil->id);
    return out;
}

const char* skinPillText(int filter) {
    switch (filter) {
    case 0: return T("werkbank.skin_pill_taktik", "TAKTIK");
    case 1: return T("werkbank.skin_pill_design", "DESIGN");
    case 2: return T("werkbank.skin_pill_metall", "METALL");
    case 3: return T("werkbank.skin_pill_animiert", "ANIMIERT");
    case 4: return T("werkbank.skin_pill_reaktiv", "REAKTIV");
    default: return T("werkbank.skin_pill_alle", "ALLE");
    }
}

} // namespace

void zeichneWerkbankSkins(WerkbankKontext& ctx) {
    const Werte& werte = ctx.werte;
    const Stil& s = ctx.stil;
    const WaffenKlasse klasse = ctx.waffe;
    Bau& bau = ctx.loadout.bauVon(klasse);
    const float m = ctx.m;
    const float W = ctx.fensterGroesse.x;
    const float H = ctx.fensterGroesse.y;
    const bool waffeGesperrt = !ctx.waffeIstFrei(klasse);

    // 1. Gemeinsame Waffen-Kopfzeile (identisch zu Ansicht 3).
    const float headerH = zeichneWaffenHeader(ctx);

    // Test-Schalter für Anhänger-Ansicht beachten.
    if (ctx.daten.testAnhaenger && !ctx.anhaengerModus) {
        ctx.anhaengerModus = true;
    }
    const Slot zielSlot = ctx.anhaengerModus ? Slot::Anhaenger : Slot::Kosmetik;
    ctx.aktiverSlot = static_cast<int>(zielSlot);
    ctx.skinKategorieFilter = std::clamp(ctx.skinKategorieFilter, -1, SKIN_KATEGORIE_ANZAHL - 1);

    // 2. Geometrie des unteren ~38-%-Katalog-Docks (obere ~60 % bleiben 100 % freie 3D-Bühne!).
    const float padX = std::round(28.0f * m);
    const float padUnten = std::round(16.0f * m);
    const float dockH = std::clamp(std::round(H * 0.385f), std::round(256.0f * m), std::round(426.0f * m));
    const float dockY = H - dockH - padUnten;
    const float dockW = W - 2.0f * padX;

    // 3. Alle Skins / Anhänger für diese Waffe einsammeln & Kategorie-Zähler berechnen.
    const std::vector<const AttachmentWerte*> alleTeile = teileFuer(werte, klasse);
    std::array<int, SKIN_KATEGORIE_ANZAHL> katGesamt{}, katFrei{};
    std::array<bool, SKIN_KATEGORIE_ANZAHL> katNeu{};
    int alleGesamt = 0, alleFrei = 0;
    bool alleNeu = false;

    std::vector<const AttachmentWerte*> gefiltert;
    for (const AttachmentWerte* a : alleTeile) {
        if (a->slot != zielSlot) continue;
        const bool offen = ctx.teilIstFrei(klasse, a->id) && !waffeGesperrt;
        const bool frisch = offen && ctx.istNeuEintrag(neuSchluessel(klasse, a->id));
        ++alleGesamt;
        if (offen) ++alleFrei;
        if (frisch) alleNeu = true;

        if (!ctx.anhaengerModus) {
            const int ki = std::clamp(static_cast<int>(a->skinKategorie), 0, SKIN_KATEGORIE_ANZAHL - 1);
            ++katGesamt[static_cast<std::size_t>(ki)];
            if (offen) ++katFrei[static_cast<std::size_t>(ki)];
            if (frisch) katNeu[static_cast<std::size_t>(ki)] = true;
            if (ctx.skinKategorieFilter >= 0 && ki != ctx.skinKategorieFilter) continue;
        }
        gefiltert.push_back(a);
    }

    // Aktuelle Auswahl im Info-Panel sinnvoll initialisieren (ausgerüstetes Teil oder erstes sichtbares).
    const std::string& ausgeruestetId = bau.in(zielSlot);
    auto idPasstZuSlot = [&](const std::string& id) -> bool {
        if (id.empty()) return true; // „Standard“ / „Kein Anhänger“
        const AttachmentWerte* a = findeAttachment(werte, id, klasse);
        return a != nullptr && a->slot == zielSlot;
    };
    if (!idPasstZuSlot(ctx.skinAuswahlId)) {
        ctx.skinAuswahlId = ausgeruestetId;
    }

    std::string vorschauId = ausgeruestetId;
    bool hatVorschau = false;
    bool hoveredStandard = false;
    const AttachmentWerte* hoveredTeil = nullptr;

    // 4. Vollbreiten-Katalog-Dock zeichnen.
    const ImGuiWindowFlags dockFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::SetNextWindowPos(ImVec2(padX, dockY));
    ImGui::SetNextWindowSize(ImVec2(dockW, dockH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_skins_dock", nullptr, dockFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 dockMin(padX, dockY);
        const ImVec2 dockMax(padX + dockW, dockY + dockH);
        const float rund = std::round(10.0f * m);

        // Dunkles halbtransparentes Dock-Gehäuse mit feinem Rahmen (wie Mockup 4).
        dl->AddRectFilled(ImVec2(dockMin.x + 2.0f * m, dockMin.y + 4.0f * m),
                          ImVec2(dockMax.x + 2.0f * m, dockMax.y + 4.0f * m), IM_COL32(0, 0, 0, 115), rund);
        dl->AddRectFilled(dockMin, dockMax, IM_COL32(15, 20, 28, 232), rund);
        dl->AddRect(dockMin, dockMax, IM_COL32(66, 78, 94, 210), rund, 0, 1.2f * m);

        const float pad = std::round(14.0f * m);
        const float kopfH = std::round(44.0f * m);
        const float trennY = dockY + kopfH;
        dl->AddLine(ImVec2(dockMin.x + 1.0f, trennY), ImVec2(dockMax.x - 1.0f, trennY), IM_COL32(58, 70, 86, 185));

        // --- Dock-Kopfzeile: links Kategorie-Pills, rechts Umschalter „Tarnmuster | Anhänger“ ---
        const float pillH = std::round(28.0f * m);
        const float pillY = dockY + std::round(0.5f * (kopfH - pillH));
        const float pillG = 0.78f * s.schrift;

        // Rechts zuerst messen, damit die Pills links immer sauber Platz haben.
        const char* lblTarn = T("werkbank.dock_tarnmuster", "Tarnmuster");
        const char* lblAnh = T("werkbank.dock_anhaenger", "Anhänger");
        const float swG = 0.84f * s.schrift;
        const float swTarnB = schriftFett()->CalcTextSizeA(swG, 10000.0f, 0.0f, lblTarn).x;
        const float swAnhB = schriftFett()->CalcTextSizeA(swG, 10000.0f, 0.0f, lblAnh).x;
        const float toggleW = std::round(44.0f * m);
        const float toggleH = std::round(22.0f * m);
        const float swGap = std::round(10.0f * m);
        const float switchGesB = swTarnB + swGap + toggleW + swGap + swAnhB;
        const float switchX = dockMax.x - pad - switchGesB;

        // Umschalter „Tarnmuster  (O  )  Anhänger“ (wie Mockup 4).
        {
            const float mitteY = dockY + 0.5f * kopfH;
            ImGui::SetCursorScreenPos(ImVec2(switchX, dockY + 4.0f * m));
            if (ImGui::InvisibleButton("##dock_tarn_btn", ImVec2(swTarnB + 4.0f * m, kopfH - 8.0f * m))) {
                if (ctx.anhaengerModus) {
                    ctx.anhaengerModus = false;
                    ctx.skinAuswahlId = bau.in(Slot::Kosmetik);
                }
            }
            ctx.merkeOrt("dock_tarnmuster");
            const bool tarnUeber = ImGui::IsItemHovered();
            dl->AddText(schriftFett(), swG, ImVec2(std::round(switchX), std::round(mitteY - 0.5f * swG)),
                        !ctx.anhaengerModus ? stilFarbe(s.akzentHell) : (tarnUeber ? HELL : BLASS), lblTarn);

            const float togX = switchX + swTarnB + swGap;
            const float togY = std::round(mitteY - 0.5f * toggleH);
            ImGui::SetCursorScreenPos(ImVec2(togX, togY));
            if (ImGui::InvisibleButton("##dock_mode_toggle", ImVec2(toggleW, toggleH))) {
                ctx.anhaengerModus = !ctx.anhaengerModus;
                ctx.skinAuswahlId = bau.in(ctx.anhaengerModus ? Slot::Anhaenger : Slot::Kosmetik);
            }
            const bool togUeber = ImGui::IsItemHovered();
            dl->AddRectFilled(ImVec2(togX, togY), ImVec2(togX + toggleW, togY + toggleH),
                              IM_COL32(28, 36, 48, 240), toggleH * 0.5f);
            dl->AddRect(ImVec2(togX, togY), ImVec2(togX + toggleW, togY + toggleH),
                        togUeber ? stilFarbe(s.akzent, 0.9f) : IM_COL32(90, 104, 122, 200), toggleH * 0.5f);
            const float knopfT = stilWeich(ImGui::GetID("dock_toggle_anim"), ctx.anhaengerModus ? 1.0f : 0.0f);
            const float kRad = 0.38f * toggleH;
            const float kx = togX + kRad + 3.5f * m + knopfT * (toggleW - 2.0f * (kRad + 3.5f * m));
            dl->AddCircleFilled(ImVec2(kx, togY + 0.5f * toggleH), kRad, stilFarbe(s.akzentHell), 18);

            const float anhX = togX + toggleW + swGap;
            ImGui::SetCursorScreenPos(ImVec2(anhX, dockY + 4.0f * m));
            if (ImGui::InvisibleButton("##dock_anh_btn", ImVec2(swAnhB + 4.0f * m, kopfH - 8.0f * m))) {
                if (!ctx.anhaengerModus) {
                    ctx.anhaengerModus = true;
                    ctx.skinAuswahlId = bau.in(Slot::Anhaenger);
                }
            }
            ctx.merkeOrt("dock_anhaenger");
            const bool anhUeber = ImGui::IsItemHovered();
            dl->AddText(schriftFett(), swG, ImVec2(std::round(anhX), std::round(mitteY - 0.5f * swG)),
                        ctx.anhaengerModus ? stilFarbe(s.akzentHell) : (anhUeber ? HELL : BLASS), lblAnh);
        }

        // Links: Kategorie-Pills (Tarnmuster-Modus) oder Anhänger-Kopfzeile.
        float px = dockMin.x + pad;
        if (!ctx.anhaengerModus) {
            const float gap = std::round(7.0f * m);
            const float maxLinksX = switchX - std::round(16.0f * m);
            for (int i = 0; i <= SKIN_KATEGORIE_ANZAHL; ++i) {
                const int filter = i - 1;
                std::string label = skinPillText(filter);
                if (filter < 0) label += " (" + std::to_string(alleGesamt) + ")";
                const ImVec2 ts = schriftFett()->CalcTextSizeA(pillG, 10000.0f, 0.0f, label.c_str());
                const float pb = std::ceil(ts.x) + std::round(22.0f * m);
                if (px + pb > maxLinksX) break;

                const ImVec2 pa(px, pillY);
                const ImVec2 pc(px + pb, pillY + pillH);
                ImGui::SetCursorScreenPos(pa);
                ImGui::PushID(7200 + i);
                const bool klick = ImGui::InvisibleButton("##skin_pill", ImVec2(pb, pillH));
                ImGui::PopID();
                if (klick) ctx.skinKategorieFilter = filter;

                const bool aktiv = ctx.skinKategorieFilter == filter;
                const bool ueber = ImGui::IsItemHovered();
                const ImU32 bg = aktiv ? stilFarbe(s.akzent, 0.96f)
                                       : (ueber ? IM_COL32(38, 48, 62, 235) : IM_COL32(22, 29, 39, 210));
                const ImU32 rand = aktiv ? stilFarbe(s.akzentHell) : (ueber ? stilFarbe(s.akzent, 0.7f) : IM_COL32(72, 84, 100, 185));
                dl->AddRectFilled(pa, pc, bg, pillH * 0.45f);
                dl->AddRect(pa, pc, rand, pillH * 0.45f, 0, 1.0f);
                dl->AddText(schriftFett(), pillG,
                            ImVec2(std::round(pa.x + 0.5f * (pb - ts.x)), std::round(pa.y + 0.5f * (pillH - ts.y))),
                            aktiv ? SCHRIFT_DUNKEL : (ueber ? HELL : BLASS), label.c_str());

                const bool hatNeu = (filter >= 0 && katNeu[static_cast<std::size_t>(filter)]) ||
                                    (filter < 0 && alleNeu && ctx.skinKategorieFilter != -1);
                if (hatNeu) {
                    dl->AddCircleFilled(ImVec2(pc.x - 4.0f * m, pa.y + 4.0f * m), 3.2f * m, stilFarbe(s.akzentHell), 10);
                }
                if (ueber) {
                    const char* voll = filter < 0 ? T("werkbank.skin_kat_alle_lang", "Alle Tarnmuster")
                                                  : Tw(skinKategorieName(static_cast<SkinKategorie>(filter)));
                    const int ges = filter < 0 ? alleGesamt : katGesamt[static_cast<std::size_t>(filter)];
                    const int fr = filter < 0 ? alleFrei : katFrei[static_cast<std::size_t>(filter)];
                    if (ctx.fortschritt) {
                        ImGui::SetTooltip("%s", Tf("werkbank.skin_kat_tip_frei", "{0}\n{1} von {2} frei",
                                                   {voll, std::to_string(fr), std::to_string(ges)})
                                                    .c_str());
                    } else {
                        ImGui::SetTooltip("%s", Tf("werkbank.skin_kat_tip_anzahl", "{0}\n{1} Tarnmuster",
                                                   {voll, std::to_string(ges)})
                                                    .c_str());
                    }
                }
                px += pb + gap;
            }
            // Kompakter Zähler „X / Y frei“, falls rechts neben den Pills noch Platz ist.
            if (ctx.fortschritt) {
                const std::string zaehler = Tf("werkbank.dock_frei_zaehler", "{0} / {1} frei",
                                               {std::to_string(alleFrei), std::to_string(alleGesamt)});
                const ImVec2 zTs = schriftNormal()->CalcTextSizeA(pillG, 10000.0f, 0.0f, zaehler.c_str());
                if (px + zTs.x + 12.0f * m < maxLinksX) {
                    dl->AddText(schriftNormal(), pillG,
                                ImVec2(std::round(px + 6.0f * m), std::round(dockY + 0.5f * (kopfH - zTs.y))),
                                BLASS, zaehler.c_str());
                }
            }
        } else {
            const std::string titel = std::string(lblAnh) + " (" + std::to_string(alleGesamt) + ")";
            dl->AddText(schriftFett(), swG, ImVec2(std::round(px), std::round(dockY + 0.5f * (kopfH - swG))),
                        stilFarbe(s.akzentHell), titel.c_str());
            if (ctx.fortschritt) {
                const float tw = schriftFett()->CalcTextSizeA(swG, 10000.0f, 0.0f, titel.c_str()).x;
                const std::string zaehler = Tf("werkbank.dock_frei_zaehler", "{0} / {1} frei",
                                               {std::to_string(alleFrei), std::to_string(alleGesamt)});
                dl->AddText(schriftNormal(), pillG,
                            ImVec2(std::round(px + tw + 14.0f * m), std::round(dockY + 0.5f * (kopfH - pillG))),
                            BLASS, zaehler.c_str());
            }
        }

        // --- Dock-Hauptbereich: links 2×6 Kachel-Raster (~76 %), rechts Info-Panel (~24 %) ---
        const float bodyY = trennY + pad;
        const float bodyH = std::max(80.0f, dockMax.y - pad - bodyY);
        const float infoW = std::clamp(std::round(dockW * 0.235f), std::round(240.0f * m), std::round(370.0f * m));
        const float trennX = dockMax.x - pad - infoW - std::round(12.0f * m);
        const float gridW = std::max(240.0f, trennX - (dockMin.x + pad) - std::round(12.0f * m));

        dl->AddLine(ImVec2(trennX, trennY + 1.0f), ImVec2(trennX, dockMax.y - 1.0f), IM_COL32(58, 70, 86, 175));

        // --- Links: 2×6 visuelles Kachelraster (12 große Karten auf einmal sichtbar, weich scrollbar) ---
        ImGui::SetCursorScreenPos(ImVec2(dockMin.x + pad, bodyY));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        if (ImGui::BeginChild("##dock_kachel_raster", ImVec2(gridW, bodyH), false)) {
            ImDrawList* gdl = ImGui::GetWindowDrawList();
            // Liste der Kacheln: Eintrag 0 = Standard (nur bei „ALLE“ oder im Anhänger-Modus), danach alle gefilterten.
            struct KachelEintrag {
                const AttachmentWerte* teil = nullptr; // nullptr = Standard / Kein Anhänger
            };
            std::vector<KachelEintrag> kacheln;
            if (ctx.anhaengerModus || ctx.skinKategorieFilter < 0) {
                kacheln.push_back({nullptr});
            }
            for (const AttachmentWerte* a : gefiltert) {
                kacheln.push_back({a});
            }

            const float availW = ImGui::GetContentRegionAvail().x;
            constexpr int SPALTEN = 6;
            const float gapX = std::round(10.0f * m);
            const float gapY = std::round(10.0f * m);
            const float scrollReserve = (kacheln.size() > 12u) ? (ImGui::GetStyle().ScrollbarSize + 2.0f * m) : 0.0f;
            const float tileW = std::floor((availW - scrollReserve - gapX * static_cast<float>(SPALTEN - 1) - 4.0f * m) /
                                           static_cast<float>(SPALTEN));
            const float tileH = std::max(std::round(74.0f * m), std::floor((bodyH - gapY - 2.0f * m) / 2.0f));
            const float zeit = static_cast<float>(ImGui::GetTime());
            const float nameG = 0.80f * s.schrift;
            const float kachelRund = std::round(7.0f * m);

            if (kacheln.empty()) {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                gdl->AddText(schriftNormal(), s.schrift * 0.94f, ImVec2(p.x + 6.0f * m, p.y + 10.0f * m), BLASS,
                             T("werkbank.skin_kat_leer", "Keine Tarnmuster in dieser Kategorie."));
            } else {
                const ImVec2 start = ImGui::GetCursorScreenPos();
                const bool hatTestFokus = !ctx.daten.testVorschauTeil.empty() && ctx.daten.testVorschauTeil != "ui_aus";
                const std::string effektiveAuswahl =
                    hatTestFokus ? (ctx.daten.testVorschauTeil == "-" ? std::string() : ctx.daten.testVorschauTeil)
                                 : (ctx.skinAuswahlId.empty() ? ausgeruestetId : ctx.skinAuswahlId);
                for (std::size_t idx = 0; idx < kacheln.size(); ++idx) {
                    const AttachmentWerte* a = kacheln[idx].teil;
                    const std::string id = a ? a->id : std::string();
                    const bool offen = !a || (ctx.teilIstFrei(klasse, id) && !waffeGesperrt);
                    const bool angebaut = ausgeruestetId == id;
                    const bool ausgewaehlt = effektiveAuswahl == id;

                    const int sp = static_cast<int>(idx % SPALTEN);
                    const int rh = static_cast<int>(idx / SPALTEN);
                    const ImVec2 ka(start.x + static_cast<float>(sp) * (tileW + gapX),
                                    start.y + static_cast<float>(rh) * (tileH + gapY));
                    const ImVec2 kb(ka.x + tileW, ka.y + tileH);

                    ImGui::SetCursorScreenPos(ka);
                    ImGui::PushID(static_cast<int>(idx));
                    const bool klick = ImGui::InvisibleButton("##skin_tile", ImVec2(tileW, tileH));
                    ImGui::PopID();
                    ctx.merkeOrt(a ? ("teil_" + id) : "teil_nichts");

                    const bool ueber = ImGui::IsItemHovered();
                    const std::string neuKey = a ? neuSchluessel(klasse, id) : std::string();
                    if (ueber) {
                        vorschauId = id;
                        hatVorschau = true;
                        hoveredTeil = a;
                        hoveredStandard = (a == nullptr);
                        if (a) ctx.markiereGesehen(neuKey);
                    }
                    if (klick) {
                        ctx.skinAuswahlId = id;
                        if (offen) {
                            if (bau.in(zielSlot) != id) {
                                bau.in(zielSlot) = id;
                                ctx.ergebnis.bauGeaendert = true;
                                if (!id.empty()) {
                                    ctx.ergebnis.eingebaut = true;
                                    ctx.ergebnis.eingebautSlot = static_cast<int>(zielSlot);
                                }
                            }
                        }
                    }

                    // Echte GPU-Skin-Textur bzw. Anhänger-Vorschau auf der gesamten Kachelfläche.
                    const ImVec2 innenA(ka.x + 1.5f, ka.y + 1.5f);
                    const ImVec2 innenB(kb.x - 1.5f, kb.y - 1.5f);
                    if (ctx.anhaengerModus) {
                        zeichneAnhaengerKachelMuster(gdl, innenA, innenB, a, offen);
                    } else {
                        zeichneSkinKachelEcht(gdl, innenA, innenB, ctx.skinVorschauTextur(id), offen,
                                              std::max(0.0f, kachelRund - 1.5f));
                    }

                    // Dunkler Verlaufsstreifen unten für scharfe Lesbarkeit des Namens.
                    const float balkenH = std::round(28.0f * m);
                    gdl->AddRectFilledMultiColor(ImVec2(innenA.x, kb.y - balkenH - 8.0f * m), innenB,
                                                 IM_COL32(8, 12, 18, 0), IM_COL32(8, 12, 18, 0),
                                                 IM_COL32(8, 12, 18, 228), IM_COL32(8, 12, 18, 228));

                    // Linker goldener Akzentbalken bei aktivem/ausgerüstetem Skin (wie Mockup 4).
                    if (angebaut || ausgewaehlt) {
                        gdl->AddRectFilled(ImVec2(innenA.x, innenA.y + 2.0f),
                                           ImVec2(innenA.x + std::max(3.0f, 4.0f * m), innenB.y - 2.0f),
                                           angebaut ? stilFarbe(s.akzentHell) : stilFarbe(s.akzent, 0.78f));
                    }

                    // Kachel-Rand (Gold-Glow bei Auswahl/Hover/Ausgerüstet).
                    const bool hervorgehoben = ueber || ausgewaehlt || angebaut;
                    if (ausgewaehlt || ueber) {
                        gdl->AddRect(ImVec2(ka.x - 1.5f, ka.y - 1.5f), ImVec2(kb.x + 1.5f, kb.y + 1.5f),
                                     stilFarbe(s.akzent, 0.28f), kachelRund + 1.0f, 0, 3.5f * m);
                    }
                    const ImU32 randCol = (ausgewaehlt || ueber) ? stilFarbe(s.akzentHell)
                                                                 : (angebaut ? stilFarbe(s.akzent, 0.92f)
                                                                             : IM_COL32(74, 88, 106, offen ? 195 : 115));
                    gdl->AddRect(ka, kb, randCol, kachelRund, 0, hervorgehoben ? std::max(1.8f, 2.0f * m) : 1.1f);

                    // Status-Badges oben rechts: Haken (ausgerüstet) oder Schloss (gesperrt).
                    if (angebaut) {
                        const float br = std::round(10.0f * m);
                        const ImVec2 bc(kb.x - br - 5.0f * m, ka.y + br + 5.0f * m);
                        gdl->AddCircleFilled(bc, br, stilFarbe(s.akzent, 0.95f), 16);
                        menueSymbolMitte(gdl, "haken", bc.x, bc.y, br * 1.15f, SCHRIFT_DUNKEL);
                    } else if (!offen) {
                        const float lh = std::round(13.0f * m);
                        const ImVec2 la(kb.x - lh - 10.0f * m, ka.y + 5.0f * m);
                        gdl->AddRectFilled(la, ImVec2(kb.x - 5.0f * m, la.y + lh + 6.0f * m), IM_COL32(10, 14, 20, 210), 4.0f * m);
                        menueSymbolBei(gdl, "schloss", la.x + 2.5f * m, la.y + 3.0f * m, lh, BLASS);
                    }

                    // NEU-Marke oben links, falls frisch freigeschaltet.
                    if (a && offen && ctx.istNeuEintrag(neuKey)) {
                        const float nh = std::round(0.58f * s.schrift);
                        zeichneNeuMarke(gdl, ka.x + 7.0f * m, ka.y + 6.0f * m, nh);
                    }

                    // Name unten links auf der Kachel.
                    const std::string kachelName =
                        a ? Tw(a->name)
                          : std::string(ctx.anhaengerModus ? T("werkbank.anhaenger_standard_name", "Kein Anhänger")
                                                           : T("werkbank.skin_standard_name", "Standard"));
                    const std::string kurzName = kuerzeDockText(schriftFett(), nameG, kachelName, tileW - 16.0f * m);
                    gdl->AddText(schriftFett(), nameG,
                                 ImVec2(std::round(ka.x + 9.0f * m), std::round(kb.y - nameG - 7.0f * m)),
                                 offen ? HELL : BLASS, kurzName.c_str());
                }
                const int reihen = static_cast<int>((kacheln.size() + SPALTEN - 1) / SPALTEN);
                const float gesamtH = static_cast<float>(reihen) * (tileH + gapY) - gapY + 4.0f * m;
                ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + gesamtH));
                ImGui::Dummy(ImVec2(1.0f, 1.0f));
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        // Testbild-Vorschau simulieren, falls per CLI angefordert.
        if (!hatVorschau && !ctx.daten.testVorschauTeil.empty() && ctx.daten.testVorschauTeil != "ui_aus") {
            if (ctx.daten.testVorschauTeil == "-") {
                vorschauId.clear();
                hatVorschau = true;
                hoveredStandard = true;
            } else if (const AttachmentWerte* tp = findeAttachment(werte, ctx.daten.testVorschauTeil, klasse);
                       tp && tp->slot == zielSlot) {
                vorschauId = tp->id;
                hatVorschau = true;
                hoveredTeil = tp;
            }
        }

        if (hatVorschau) {
            ctx.ergebnis.vorschauAktiv = true;
            ctx.ergebnis.vorschauSlot = static_cast<int>(zielSlot);
            ctx.ergebnis.vorschauTeil = vorschauId;
        }

        // --- Rechts: Info-, Fortschritts- & Ausrüsten-Panel (wie Mockup 4!) ---
        const AttachmentWerte* fokusTeil = nullptr;
        if (hatVorschau) {
            fokusTeil = hoveredStandard ? nullptr : hoveredTeil;
        } else if (!ctx.skinAuswahlId.empty()) {
            fokusTeil = findeAttachment(werte, ctx.skinAuswahlId, klasse);
            if (fokusTeil && fokusTeil->slot != zielSlot) fokusTeil = nullptr;
        } else if (!ausgeruestetId.empty()) {
            fokusTeil = findeAttachment(werte, ausgeruestetId, klasse);
        } else if (!gefiltert.empty()) {
            fokusTeil = gefiltert.front();
        }

        const std::string fokusId = fokusTeil ? fokusTeil->id : std::string();
        const float infoX = trennX + std::round(14.0f * m);
        const float infoB = dockMax.x - pad - infoX;
        float iy = bodyY;

        // 1. Großer Titel
        const std::string fokusName =
            fokusTeil ? Tw(fokusTeil->name)
                      : std::string(ctx.anhaengerModus ? T("werkbank.anhaenger_standard_name", "Kein Anhänger")
                                                       : T("werkbank.skin_standard_name", "Standard"));
        const float titelG = 1.24f * s.schrift;
        const std::string titelKurz = kuerzeDockText(schriftFett(), titelG, fokusName, infoB);
        dl->AddText(schriftFett(), titelG, ImVec2(std::round(infoX), std::round(iy)), HELL, titelKurz.c_str());
        iy += titelG + std::round(6.0f * m);

        // 2. Kategorie-/Stil-Tag
        const char* katTag = nullptr;
        if (fokusTeil) {
            if (ctx.anhaengerModus) {
                const bool istTrophaee = fokusTeil->id.rfind("trophaee_", 0) == 0;
                katTag = istTrophaee ? T("werkbank.anhaenger_typ_trophaee", "Trophäen-Anhänger")
                                     : T("werkbank.anhaenger_typ_spielerlevel", "Spielerlevel-Anhänger");
            } else {
                katTag = Tw(skinKategorieName(fokusTeil->skinKategorie));
            }
        }
        if (katTag && katTag[0] != '\0') {
            const float tagG = 0.72f * s.schrift;
            const ImVec2 tTs = schriftFett()->CalcTextSizeA(tagG, 10000.0f, 0.0f, katTag);
            const float tagH = std::round(20.0f * m);
            const float tagB = std::min(infoB, tTs.x + 14.0f * m);
            dl->AddRectFilled(ImVec2(infoX, iy), ImVec2(infoX + tagB, iy + tagH), IM_COL32(30, 38, 50, 220), 4.0f * m);
            dl->AddRect(ImVec2(infoX, iy), ImVec2(infoX + tagB, iy + tagH), stilFarbe(s.akzent, 0.55f), 4.0f * m);
            dl->AddText(schriftFett(), tagG, ImVec2(std::round(infoX + 7.0f * m), std::round(iy + 0.5f * (tagH - tTs.y))),
                        stilFarbe(s.akzentHell), katTag);
            iy += tagH + std::round(8.0f * m);
        }

        // 3. Beschreibung
        const float aktionH = std::round(42.0f * m);
        const float aktionY = dockMax.y - pad - aktionH;
        const float statusBereichH = std::round(46.0f * m);
        const float statusY = aktionY - statusBereichH - std::round(10.0f * m);

        const std::string beschreibung =
            fokusTeil ? Tw(fokusTeil->beschreibung)
                      : std::string(ctx.anhaengerModus ? T("werkbank.anhaenger_standard_info", "Kein Anhänger an der Waffe befestigt.")
                                                       : T("werkbank.skin_standard_info", "Ungetarnte Werksoberfläche der Waffe."));
        if (!beschreibung.empty() && statusY > iy + 12.0f * m) {
            dl->PushClipRect(ImVec2(infoX, iy), ImVec2(infoX + infoB, statusY - 4.0f * m), true);
            dl->AddText(schriftNormal(), 0.84f * s.schrift, ImVec2(std::round(infoX), std::round(iy)), BLASS,
                        beschreibung.c_str(), nullptr, infoB);
            dl->PopClipRect();
        }

        // 4. Freischalt-Status & Fortschrittsbalken
        const FreischaltStand stand = berechneFreischaltStand(ctx, klasse, fokusTeil, ctx.anhaengerModus);
        {
            const float stG = 0.82f * s.schrift;
            const float sh = std::round(14.0f * m);
            float sx = infoX;
            if (stand.frei) {
                menueSymbolBei(dl, "haken", sx, statusY + 0.5f * (stG - sh), sh, stilFarbe(s.akzentHell));
                sx += symbole().breite("haken", sh) + 6.0f * m;
            } else {
                menueSymbolBei(dl, "schloss", sx, statusY + 0.5f * (stG - sh), sh, BLASS);
                sx += symbole().breite("schloss", sh) + 6.0f * m;
            }
            const std::string stKurz = kuerzeDockText(schriftFett(), stG, Tw(stand.statusText), std::max(30.0f, infoX + infoB - sx));
            dl->AddText(schriftFett(), stG, ImVec2(std::round(sx), std::round(statusY)),
                        stand.frei ? stilFarbe(s.akzentHell) : HELL, stKurz.c_str());

            const float balkenY = statusY + stG + std::round(7.0f * m);
            const float balkenH = std::round(5.0f * m);
            dl->AddRectFilled(ImVec2(infoX, balkenY), ImVec2(infoX + infoB, balkenY + balkenH), IM_COL32(36, 44, 56, 235), 2.5f * m);
            const float fuellB = infoB * std::clamp(stand.anteil, 0.0f, 1.0f);
            if (fuellB > 1.0f) {
                dl->AddRectFilled(ImVec2(infoX, balkenY), ImVec2(infoX + fuellB, balkenY + balkenH),
                                  stand.frei ? stilFarbe(s.akzent) : stilFarbe(s.akzentHell, 0.85f), 2.5f * m);
            }
            if (!stand.frei && !stand.bedingungText.empty()) {
                const float bedG = 0.72f * s.schrift;
                const std::string bedKurz = kuerzeDockText(schriftNormal(), bedG, Tw(stand.bedingungText), infoB);
                dl->AddText(schriftNormal(), bedG, ImVec2(std::round(infoX), std::round(balkenY + balkenH + 4.0f * m)),
                            BLASS, bedKurz.c_str());
            }
        }

        // 5. Haupt-Aktionsknopf: AUSRÜSTEN (Gold) / ENTFERNEN / GESPERRT / AUSGERÜSTET.
        const bool fokusAusgeruestet = ausgeruestetId == fokusId;
        const bool kannAktion = stand.frei && !(fokusId.empty() && fokusAusgeruestet);
        const char* aktionText = !stand.frei
                                     ? T("werkbank.status_gesperrt", "GESPERRT")
                                     : (fokusAusgeruestet
                                            ? (fokusId.empty() ? T("werkbank.ausgeruestet", "AUSGERÜSTET")
                                                               : T("werkbank.knopf_entfernen", "ENTFERNEN"))
                                            : T("werkbank.knopf_ausruesten", "AUSRÜSTEN"));
        const bool betont = stand.frei && !fokusAusgeruestet;

        ImGui::SetCursorScreenPos(ImVec2(infoX, aktionY));
        if (zeichnePillKnopf("##dock_aktion_btn", aktionText, ImVec2(infoB, aktionH), false, betont, !kannAktion,
                             !stand.frei ? "schloss" : nullptr, nullptr, 0.94f)) {
            if (fokusAusgeruestet && !fokusId.empty()) {
                bau.in(zielSlot).clear();
                ctx.ergebnis.bauGeaendert = true;
            } else if (!fokusAusgeruestet && stand.frei) {
                bau.in(zielSlot) = fokusId;
                ctx.ergebnis.bauGeaendert = true;
                if (!fokusId.empty()) {
                    ctx.ergebnis.eingebaut = true;
                    ctx.ergebnis.eingebautSlot = static_cast<int>(zielSlot);
                }
            }
        }
        ctx.merkeOrt("dock_aktion");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 5. Freies Drehen & Zoomen der 3D-Waffe im gesamten oberen 60-%-Bühnenbereich.
    verarbeiteWaffenKamera(ctx, ImVec2(0.0f, headerH), ImVec2(W, dockY));
}

} // namespace milly::werkbank
