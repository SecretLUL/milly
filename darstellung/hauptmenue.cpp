// Hauptmenü, Pause-Menü und Rückfragen (M5d, Schritt 14; PLAN.md, Entscheidung 14).
// Gehört zur Klasse Menue (menue.h); liegt in einer eigenen Datei, damit menue.cpp nicht weiter wächst.
#include "darstellung/menue.h"

#include "darstellung/anzeige.h"
#include "darstellung/menue_hilfe.h"
#include "darstellung/profil_karte.h"
#include "darstellung/stil.h"
#include "darstellung/text.h"
#include "darstellung/update_start.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

namespace {

// Zahl mit Tausenderpunkt, z. B. 12.345
std::string mitPunkten(long long zahl) {
    std::string ziffern = std::to_string(zahl < 0 ? -zahl : zahl);
    std::string text;
    for (std::size_t i = 0; i < ziffern.size(); ++i) {
        if (i > 0 && (ziffern.size() - i) % 3 == 0) text += '.';
        text += ziffern[i];
    }
    return zahl < 0 ? "-" + text : text;
}

constexpr ImGuiWindowFlags VOLLFLAECHE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

// Ein Fenster über das ganze Bild, ohne Rahmen und Rand. Gibt die Größe des Bildes zurück.
ImVec2 beginneVollflaeche(const char* name) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(name, nullptr, VOLLFLAECHE);
    ImGui::PopStyleVar(2);
    return vp->Size;
}

// Schmaler Balken mit Füllung (XP, Aufgaben).
void balken(ImDrawList* d, ImVec2 a, float breite, float hoehe, float anteil, const ImVec4& farbe) {
    const Stil& s = stil();
    d->AddRectFilled(a, ImVec2(a.x + breite, a.y + hoehe), stilFarbe(s.flaeche));
    const float voll = breite * std::clamp(anteil, 0.0f, 1.0f);
    if (voll > 0.5f) d->AddRectFilled(a, ImVec2(a.x + voll, a.y + hoehe), stilFarbe(farbe));
}

// Kleines Kästchen mit Haken (erledigte Aufgabe) oder leer.
void kaestchen(ImDrawList* d, ImVec2 a, float g, bool erledigt) {
    const Stil& s = stil();
    d->AddRect(a, ImVec2(a.x + g, a.y + g), stilFarbe(erledigt ? s.gut : s.linie), 0.0f, 0, std::max(1.0f, s.mass));
    if (erledigt) {
        const float dicke = std::max(1.5f, 2.0f * s.mass);
        d->AddLine(ImVec2(a.x + 0.22f * g, a.y + 0.52f * g), ImVec2(a.x + 0.43f * g, a.y + 0.74f * g), stilFarbe(s.gut), dicke);
        d->AddLine(ImVec2(a.x + 0.43f * g, a.y + 0.74f * g), ImVec2(a.x + 0.80f * g, a.y + 0.26f * g), stilFarbe(s.gut), dicke);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Rückfrage („Wirklich beenden?“). 1 = ja, -1 = nein, 0 = noch offen.
// ---------------------------------------------------------------------------
int Menue::zeichneFrage(const char* titel, const char* text, const char* ja, const char* nein) {
    const Stil& s = stil();
    const float m = s.mass;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float breiteFenster = std::round(520.0f * m);
    const float rand = std::round(26.0f * m);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(breiteFenster, 0.0f));
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(rand, std::round(22.0f * m)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##frage", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);
    // Erst der Inhalt (Ebene 1), danach dahinter (Ebene 0) die Abdunklung des ganzen Bildes und die Tafel:
    // So passt die Tafel genau um den Inhalt.
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->ChannelsSplit(2);
    d->ChannelsSetCurrent(1);
    int antwort = 0;
    stilUeberschrift(titel, 1.35f);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(s.blass, "%s", text);
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 10.0f * m));
    const float breite = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x));
    if (stilKnopf(ja, ImVec2(breite, std::round(44.0f * m)), true)) antwort = 1;
    ImGui::SameLine();
    if (stilKnopf(nein, ImVec2(breite, std::round(44.0f * m)))) antwort = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) antwort = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) antwort = 1;

    const ImVec2 a = ImGui::GetWindowPos();
    const ImVec2 b(a.x + breiteFenster, ImGui::GetItemRectMax().y + std::round(22.0f * m));
    d->ChannelsSetCurrent(0);
    d->PushClipRectFullScreen();
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(0, 0, 0, 130));
    stilTafel(d, a, b, 1.06f);
    d->PopClipRect();
    d->ChannelsMerge();
    ImGui::End();
    ImGui::PopStyleVar(2);
    return antwort;
}

// ---------------------------------------------------------------------------
// Hauptmenü
// ---------------------------------------------------------------------------
MenueAktion Menue::zeichneHauptmenue(const HauptmenueDaten& daten) {
    MenueAktion aktion = MenueAktion::Keine;
    if (!bereit_) return aktion;
    const Stil& s = stil();
    const float m = s.mass;

    const ImVec2 bild = beginneVollflaeche("##hauptmenue");
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), daten.ohneEigenesEinblenden ? 1.0f : 0.0f);
    }
    const float einblenden = daten.ohneEigenesEinblenden ? 1.0f : stilWeich(ImGui::GetID("einblenden"), 1.0f, 3.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);

    // Das Bild dahinter links abdunkeln (dort steht das Menü) und oben und unten leicht.
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(215.0f * einblenden));
    const ImU32 klar = IM_COL32(4, 6, 9, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.56f * bild.x, bild.y), dunkel, klar, klar, dunkel);
    const ImU32 randDunkel = IM_COL32(4, 6, 9, static_cast<int>(150.0f * einblenden));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(bild.x, 0.16f * bild.y), randDunkel, randDunkel, klar, klar);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.80f * bild.y), ImVec2(bild.x, bild.y), klar, klar, randDunkel, randDunkel);

    const float links = std::round(0.062f * bild.x);
    const bool gesperrt = frage_ != 0; // solange eine Rückfrage offen ist, reagiert das Menü dahinter nicht

    // --- Update-Banner oben, falls im laufenden Spiel ein neuer Stand erschienen ist ---
    const HintergrundUpdateStatus upd = hintergrundUpdateStatus();
    if (upd.verfuegbar || upd.laedtGerade || upd.bereitZumNeustart) {
        const float bannerH = std::round(48.0f * m);
        const float bannerB = std::min(bild.x - 2.0f * links, std::round(980.0f * m));
        const ImVec2 ba(links, std::round(0.022f * bild.y));
        const ImVec2 bb(ba.x + bannerB, ba.y + bannerH);
        const bool hatFehler = !upd.fehler.empty() && !upd.laedtGerade;
        const ImU32 akzentCol = upd.bereitZumNeustart
                                    ? IM_COL32(72, 214, 128, 255)
                                    : (hatFehler ? IM_COL32(238, 86, 74, 255) : IM_COL32(255, 168, 52, 255));
        const ImU32 bgCol = upd.bereitZumNeustart
                                ? IM_COL32(14, 42, 24, 238)
                                : (hatFehler ? IM_COL32(54, 18, 18, 238) : IM_COL32(48, 22, 10, 236));
        d->AddRectFilled(ba, bb, bgCol, 3.0f * m);
        d->AddRect(ba, bb, akzentCol, 3.0f * m, 0, std::max(1.5f, 1.8f * m));
        d->AddRectFilled(ba, ImVec2(ba.x + std::round(5.0f * m), bb.y), akzentCol);
        const float symH = std::round(22.0f * m);
        menueSymbolBei(d, "warnung", ba.x + 14.0f * m, ba.y + 0.5f * (bannerH - symH), symH, akzentCol);

        auto formatMb = [](std::uint64_t bytes) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(bytes) / (1024.0 * 1024.0));
            for (char& c : buf) {
                if (c == '.') c = ',';
            }
            return std::string(buf);
        };
        const std::string standLabel = !upd.versionNeu.empty() ? upd.versionNeu
                                                               : (upd.standNeu > 0 ? std::to_string(upd.standNeu) : std::string());
        std::string bannerText;
        float ladeAnteil = -1.0f;
        if (upd.laedtGerade) {
            if (upd.gesamtBytes > 0) {
                ladeAnteil = std::clamp(static_cast<float>(static_cast<double>(upd.geladenBytes) / static_cast<double>(upd.gesamtBytes)), 0.0f, 1.0f);
                bannerText = Tf("start.update_banner_laden", "Update wird geladen … {0} %  ({1} / {2} MB)",
                                {std::to_string(static_cast<int>(ladeAnteil * 100.0f)), formatMb(upd.geladenBytes),
                                 formatMb(upd.gesamtBytes)});
            } else {
                bannerText = T("start.update_banner_pruefen", "Update wird vorbereitet …");
            }
        } else if (upd.bereitZumNeustart) {
            bannerText = !standLabel.empty()
                             ? Tf("start.update_banner_bereit", "Update bereit ({0}) – Neustart richtet es sofort ein!", {standLabel})
                             : std::string(T("start.update_banner_bereit_kurz", "Update bereit – Neustart richtet es sofort ein!"));
        } else if (hatFehler) {
            bannerText = Tf("start.update_banner_fehler", "Update-Fehler: {0}", {Tw(upd.fehler)});
        } else {
            bannerText = !standLabel.empty()
                             ? Tf("start.update_banner_stand", "Neues Update verfügbar (Stand {0}) – jetzt direkt aktualisieren!", {standLabel})
                             : std::string(T("start.update_banner_allgemein", "Neues Update verfügbar – jetzt direkt aktualisieren!"));
        }

        const float knopfH = std::round(34.0f * m);
        const float knopfY = ba.y + 0.5f * (bannerH - knopfH);
        const float rechtsPad = 8.0f * m;
        float knopfLinksX = bb.x - rechtsPad;
        ImGui::BeginDisabled(gesperrt);
        if (upd.laedtGerade) {
            const float abbrB = std::round(150.0f * m);
            knopfLinksX = bb.x - abbrB - rechtsPad;
            ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
            if (stilKnopf(T("start.update_abbrechen_knopf", "ABBRECHEN"), ImVec2(abbrB, knopfH), false) && !daten.gesperrt) {
                brecheInMenueUpdateDownloadAb();
            }
        } else if (upd.bereitZumNeustart) {
            const float einrB = std::round(270.0f * m);
            knopfLinksX = bb.x - einrB - rechtsPad;
            ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
            if (stilKnopf(T("start.update_einrichten_knopf", "NEU STARTEN & EINRICHTEN"), ImVec2(einrB, knopfH), true) &&
                !daten.gesperrt) {
                fordereUpdateNeustartAn();
            }
        } else if (hatFehler) {
            const float neuB = std::round(156.0f * m);
            const float retryB = std::round(188.0f * m);
            const float neuX = bb.x - neuB - rechtsPad;
            const float retryX = neuX - retryB - 8.0f * m;
            knopfLinksX = retryX;
            ImGui::SetCursorScreenPos(ImVec2(retryX, knopfY));
            if (stilKnopf(T("start.update_nochmal_knopf", "ERNEUT VERSUCHEN"), ImVec2(retryB, knopfH), true) && !daten.gesperrt) {
                starteInMenueUpdateDownload();
            }
            ImGui::SetCursorScreenPos(ImVec2(neuX, knopfY));
            if (stilKnopf(T("start.update_neustart_kurz", "NEU STARTEN"), ImVec2(neuB, knopfH), false) && !daten.gesperrt) {
                fordereUpdateNeustartAn();
            }
        } else {
            const float updB = std::round(220.0f * m);
            knopfLinksX = bb.x - updB - rechtsPad;
            ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
            if (stilKnopf(T("start.update_laden_knopf", "JETZT UPDATEN"), ImVec2(updB, knopfH), true) && !daten.gesperrt) {
                starteInMenueUpdateDownload();
            }
        }
        ImGui::EndDisabled();

        const float tx = ba.x + 14.0f * m + symH + 10.0f * m;
        const float textRechts = knopfLinksX - 14.0f * m;
        const float g = s.schrift * 0.94f;
        const float textY = upd.laedtGerade && ladeAnteil >= 0.0f ? (ba.y + 7.0f * m) : (ba.y + 0.5f * (bannerH - g));
        d->PushClipRect(ImVec2(tx, ba.y), ImVec2(std::max(tx, textRechts), bb.y), true);
        d->AddText(s.fett, g, ImVec2(tx, textY), IM_COL32(255, 236, 198, 255), bannerText.c_str());
        d->PopClipRect();
        if (upd.laedtGerade && ladeAnteil >= 0.0f && textRechts > tx + 40.0f * m) {
            balken(d, ImVec2(tx, bb.y - 11.0f * m), textRechts - tx, std::round(5.0f * m), ladeAnteil,
                   ImVec4(1.0f, 0.68f, 0.22f, 1.0f));
        }
    }

    // --- Titel ---------------------------------------------------------------
    const float titelGroesse = std::round(118.0f * m);
    const float titelY = std::round(0.115f * bild.y);
    d->AddText(s.fett, titelGroesse, ImVec2(links - 0.04f * titelGroesse, titelY), stilFarbe(s.text), "MILLY");
    const float strichY = titelY + titelGroesse * 1.02f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 150.0f * m, strichY + std::round(5.0f * m)), stilFarbe(s.akzent));
    // Der Name der Gegner steht an einer Stelle (darstellung/anzeige.h, Entscheidung 16).
    const std::string untertitel = Tf("hauptmenue.untertitel", "Halte das Gelände gegen die {0}.", {Tw(GEGNER_FRAKTION)});
    d->AddText(s.normal, std::round(22.0f * m), ImVec2(links, strichY + 16.0f * m), stilFarbe(s.blass), untertitel.c_str());

    // --- Die Einträge ----------------------------------------------------------
    struct Eintrag {
        const char* text;
        const char* hinweis;
        MenueAktion aktion;
        bool betont;
    };
    // Hauptliste und die Seite „Spielen“ (Ammar, 24.11.2026: Solo, Koop, Schießstand und Sandkasten an einem Ort).
    // Keine = Abstand; Weiter = „Spielen“ aufklappen bzw. zurück zur Hauptliste.
    const Eintrag hauptliste[] = {
        {T("hauptmenue.spielen", "SPIELEN"), T("hauptmenue.spielen_hinweis", "Solo, Koop, Schießstand oder Sandkasten"), MenueAktion::Weiter, true},
        {T("hauptmenue.werkbank", "WERKBANK"), T("hauptmenue.werkbank_hinweis", "Waffen umbauen und Loadout wählen"), MenueAktion::Werkbank, false},
        {T("hauptmenue.fortschritt", "FORTSCHRITT"), T("hauptmenue.fortschritt_hinweis", "Level, Tarnmuster, Aufgaben und Statistik"), MenueAktion::Fortschritt, false},
        {T("hauptmenue.einstellungen", "EINSTELLUNGEN"), T("hauptmenue.einstellungen_hinweis", "Steuerung, Bild und Ton"), MenueAktion::Einstellungen, false},
        {nullptr, nullptr, MenueAktion::Keine, false},
        {T("hauptmenue.beenden", "BEENDEN"), T("allgemein.zurueck_zu_windows", "Zurück zu Windows"), MenueAktion::Beenden, false},
    };
    const Eintrag spielen[] = {
        {daten.online ? T("hauptmenue.solo", "SOLO") : T("hauptmenue.solo_offline", "SOLO (OFFLINE)"),
         daten.online ? T("hauptmenue.solo_online_hinweis", "Wellen-Modus auf dem Server (mit Pause, cheat-sicher)")
                      : T("hauptmenue.solo_offline_hinweis", "Lokaler Offline-Wellen-Modus (eigener lokaler Stand)"),
         MenueAktion::Spielen, true},
        {T("hauptmenue.koop_beitreten", "KOOP BEITRETEN"), T("hauptmenue.koop_beitreten_hinweis", "Mit bis zu vier Spielern gegen die Wellen"), MenueAktion::Koop, false},
        {T("hauptmenue.schiessstand", "SCHIESSSTAND"), T("hauptmenue.schiessstand_hinweis", "Waffen und Teile in Ruhe ausprobieren"), MenueAktion::Schiessstand, false},
        {T("hauptmenue.sandkasten", "SANDKASTEN"), T("hauptmenue.sandkasten_hinweis", "Alles frei zum Ausprobieren, nichts wird gespeichert"), MenueAktion::Sandkasten, false},
        {nullptr, nullptr, MenueAktion::Keine, false},
        {T("allgemein.zurueck", "ZURÜCK"), T("allgemein.zum_hauptmenue_esc", "Zum Hauptmenü (Esc)"), MenueAktion::Weiter, false},
    };
    const bool seiteSpielen = hauptSeite_ == 1;
    const float listeY = std::round(strichY + 78.0f * m);
    float eintraegeY = listeY;
    if (seiteSpielen) {
        d->AddText(s.normal, s.schrift * 0.86f, ImVec2(links + 18.0f * m, listeY - 4.0f * m), stilFarbe(s.akzent),
                   T("hauptmenue.spielen", "SPIELEN"));
        eintraegeY = listeY + 26.0f * m;
        // Hardcore-Modus Schalter (v9): direkt sichtbar und umschaltbar auf der Seite „Spielen“.
        if (daten.hardcore != nullptr) {
            const bool hcAn = *daten.hardcore;
            const float hcB = std::round(520.0f * m);
            const float hcH = std::round(56.0f * m);
            const ImVec2 ha(links, eintraegeY);
            const ImVec2 hb(ha.x + hcB, ha.y + hcH);
            ImGui::BeginDisabled(gesperrt);
            ImGui::SetCursorScreenPos(ha);
            const bool klick = ImGui::InvisibleButton("##hardcore_toggle", ImVec2(hcB, hcH));
            const bool ueber = ImGui::IsItemHovered();
            ImGui::EndDisabled();
            if (klick && !daten.gesperrt) *daten.hardcore = !hcAn;
            const float t = stilWeich(ImGui::GetItemID(), hcAn ? 1.0f : (ueber ? 0.45f : 0.0f));
            const ImVec4 bg = hcAn ? ImVec4(0.32f, 0.08f, 0.07f, 0.90f)
                                   : ImVec4(s.flaeche.x, s.flaeche.y, s.flaeche.z, 0.68f + 0.18f * t);
            d->AddRectFilled(ha, hb, stilFarbe(bg));
            d->AddRect(ha, hb, hcAn ? IM_COL32(235, 76, 62, 210) : stilFarbe(s.linie, 0.55f + 0.30f * t));
            d->AddRectFilled(ha, ImVec2(ha.x + std::round(4.0f * m), hb.y),
                             hcAn ? IM_COL32(235, 76, 62, 255) : stilFarbe(s.linie, 0.6f + 0.4f * t));
            const float symH = std::round(24.0f * m);
            menueSymbolBei(d, "hardcore", ha.x + 14.0f * m, ha.y + 0.5f * (hcH - symH), symH,
                           hcAn ? IM_COL32(255, 110, 92, 255) : stilFarbe(s.blass));
            const float tx = ha.x + 14.0f * m + symH + 12.0f * m;
            const std::string titelHc = hcAn ? std::string(T("hardcore.an", "HARDCORE: AN"))
                                             : std::string(T("hardcore.aus", "HARDCORE: AUS"));
            d->AddText(s.fett, s.schrift * 0.98f, ImVec2(tx, ha.y + 8.0f * m),
                       hcAn ? IM_COL32(255, 224, 216, 255) : stilFarbe(s.text), titelHc.c_str());
            const char* xpBonus = T("hardcore.xp_bonus", "+200 % XP");
            const ImVec2 xpM = s.fett->CalcTextSizeA(s.schrift * 0.84f, 10000.0f, 0.0f, xpBonus);
            const ImVec2 pa(hb.x - xpM.x - 22.0f * m, ha.y + 8.0f * m);
            const ImVec2 pb(hb.x - 10.0f * m, pa.y + s.schrift * 0.84f + 6.0f * m);
            d->AddRectFilled(pa, pb, hcAn ? IM_COL32(215, 58, 46, 220) : stilFarbe(s.grund, 0.7f), 3.0f * m);
            d->AddText(s.fett, s.schrift * 0.84f, ImVec2(pa.x + 6.0f * m, pa.y + 3.0f * m),
                       hcAn ? IM_COL32(255, 245, 235, 255) : stilFarbe(s.blass), xpBonus);
            d->PushClipRect(ImVec2(tx, ha.y + 28.0f * m), ImVec2(hb.x - 10.0f * m, hb.y), true);
            d->AddText(s.normal, s.schrift * 0.78f, ImVec2(tx, ha.y + 31.0f * m),
                       hcAn ? IM_COL32(245, 190, 180, 235) : stilFarbe(s.blass),
                       T("hardcore.kurz_info", "Halbe HP & Panzerung · Keine Regen · Friendly Fire · Minimal-HUD · +200 % XP"));
            d->PopClipRect();
            if (ueber) ImGui::SetTooltip("%s", T("hardcore.tooltip", "Hardcore-Modus (Friendly Fire · +200 % XP)"));
            eintraegeY += hcH + std::round(12.0f * m);
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(links, eintraegeY));
    ImGui::PushID(seiteSpielen ? "spielen" : "haupt");
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(2.0f * m)));
    ImGui::BeginDisabled(gesperrt);
    bool seiteWechseln = false;
    for (const Eintrag& e : (seiteSpielen ? spielen : hauptliste)) {
        if (!e.text) {
            ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
            continue;
        }
        if (!stilMenueZeile(e.text, e.hinweis, std::round(520.0f * m), e.betont)) continue;
        if (e.aktion == MenueAktion::Weiter) seiteWechseln = true;
        else aktion = e.aktion;
    }
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    ImGui::PopID();
    bool escVerbraucht = false;
    if (seiteSpielen && !gesperrt && !daten.gesperrt && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        seiteWechseln = true;
        escVerbraucht = true;
    }
    if (seiteWechseln && !daten.gesperrt) hauptSeite_ = seiteSpielen ? 0 : 1;

    // --- Rechts oben: Konto-Status, Spielerlevel und die Aufgaben von heute ------------------
    if (daten.fortschritt && daten.werte) {
        const Fortschritt& f = *daten.fortschritt;
        const LevelStand level = spielerLevel(daten.werte->fortschritt, f.spielerXp);
        const float breite = std::round(430.0f * m);
        const float rand = std::round(22.0f * m);
        const float zeile = std::round(s.schrift * 1.28f);
        const float kontoH = profilKarteHoehe(m);
        const float kontoAbstand = std::round(10.0f * m);
        const ImVec2 ka(bild.x - links - breite, std::round(0.115f * bild.y));
        const ImVec2 kb(ka.x + breite, ka.y + kontoH);
        // Spieler-Profil (30.11.2026): Profilkarte mit Bild und Banner statt der schmalen Konto-Leiste. Ein Klick
        // öffnet die Profil-Seite. Offline sitzt auf der Karte zusätzlich der Knopf ANMELDEN (das Anmelden soll nicht
        // versteckt sein); die Konto-Einstellungen sind online über die Profil-Seite erreichbar.
        const float knopfB = std::round(118.0f * m);
        const float knopfH = std::round(30.0f * m);
        ImGui::BeginDisabled(gesperrt);
        bool anmeldenGeklickt = false;
        if (!daten.online) {
            ImGui::SetCursorScreenPos(ImVec2(kb.x - knopfB - std::round(10.0f * m), ka.y + std::round(10.0f * m)));
            d->ChannelsSplit(2);
            d->ChannelsSetCurrent(1); // der Knopf liegt über der Karte
            anmeldenGeklickt = stilKnopf(T("konto.knopf_anmelden", "ANMELDEN"), ImVec2(knopfB, knopfH), true);
            d->ChannelsSetCurrent(0);
        }
        const bool knopfUeber = !daten.online && ImGui::IsItemHovered();
        ImGui::SetCursorScreenPos(ka);
        ImGui::SetNextItemAllowOverlap();
        const bool karteGeklickt = ImGui::InvisibleButton("##profilkarte", ImVec2(breite, kontoH)) && !knopfUeber;
        const bool karteUeber = ImGui::IsItemHovered() && !knopfUeber;
        const float karteT = stilWeich(ImGui::GetItemID(), karteUeber ? 1.0f : 0.0f);
        ProfilKarte karte;
        karte.werte = daten.werte;
        if (daten.aussehen) karte.aussehen = *daten.aussehen;
        karte.texturen = daten.profilTexturen;
        karte.name = daten.online ? daten.kontoName : std::string(T("profil.name_offline", "Spieler"));
        karte.status = daten.online ? T("konto.online", "Online") : T("konto.offline_stand", "Offline-Stand");
        karte.statusGut = daten.online;
        karte.level = level.level;
        karte.rechtsFrei = daten.online ? 0.0f : knopfB + std::round(10.0f * m);
        zeichneProfilKarte(d, ka, kb, karte, karteT);
        if (!daten.online) d->ChannelsMerge();
        if (karteUeber) ImGui::SetTooltip("%s", T("profil.karte_hinweis", "Profil öffnen: Bild, Banner, Skin und Accessoires"));
        ImGui::EndDisabled();
        if (anmeldenGeklickt) aktion = MenueAktion::Konto;
        else if (karteGeklickt) aktion = MenueAktion::Profil;

        const int aufgaben = static_cast<int>(std::min<std::size_t>(f.taeglich.size(), 4));
        const float hoehe = rand * 2.0f + 96.0f * m + (aufgaben > 0 ? 50.0f * m + static_cast<float>(aufgaben) * (zeile + 16.0f * m) : 0.0f) +
                            (f.statistik.besteWelle > 0 ? zeile + 8.0f * m : 0.0f);
        const ImVec2 a(bild.x - links - breite, kb.y + kontoAbstand);
        const ImVec2 b(a.x + breite, a.y + hoehe);
        stilTafel(d, a, b, 0.86f);
        float x = a.x + rand + 4.0f * m, y = a.y + rand;
        const float innen = breite - 2.0f * rand - 4.0f * m;

        d->AddText(s.normal, s.schrift * 0.86f, ImVec2(x, y), stilFarbe(s.blass), T("hauptmenue.spielerlevel", "SPIELERLEVEL"));
        const std::string levelText = std::to_string(level.level);
        d->AddText(s.fett, std::round(54.0f * m), ImVec2(x, y + 16.0f * m), stilFarbe(s.akzent), levelText.c_str());
        const std::string xpText = level.hoechstes ? std::string(T("allgemein.hoechstes_level", "höchstes Level"))
                                                   : mitPunkten(level.xpImLevel) + " / " + mitPunkten(level.xpFuersLevel) + " XP";
        const ImVec2 xpMass = s.normal->CalcTextSizeA(s.schrift * 0.9f, 10000.0f, 0.0f, xpText.c_str());
        d->AddText(s.normal, s.schrift * 0.9f, ImVec2(x + innen - xpMass.x, y + 46.0f * m), stilFarbe(s.text), xpText.c_str());
        const float anteil = level.hoechstes || level.xpFuersLevel <= 0
                                 ? 1.0f
                                 : static_cast<float>(level.xpImLevel) / static_cast<float>(level.xpFuersLevel);
        balken(d, ImVec2(x, y + 78.0f * m), innen, std::round(7.0f * m), anteil, s.akzent);
        y += 96.0f * m;

        if (f.statistik.besteWelle > 0) {
            const std::string beste = Tf("hauptmenue.bestwelle_kills", "Bestwelle {0}   ·   {1} Kills",
                                         {std::to_string(f.statistik.besteWelle), mitPunkten(f.statistik.kills)});
            d->AddText(s.normal, s.schrift * 0.9f, ImVec2(x, y + 4.0f * m), stilFarbe(s.blass), beste.c_str());
            y += zeile + 8.0f * m;
        }

        if (aufgaben > 0) {
            y += 14.0f * m;
            d->AddLine(ImVec2(x, y), ImVec2(x + innen, y), stilFarbe(s.linie));
            y += 12.0f * m;
            d->AddText(s.normal, s.schrift * 0.86f, ImVec2(x, y), stilFarbe(s.blass), T("hauptmenue.aufgaben_heute", "AUFGABEN VON HEUTE"));
            y += 24.0f * m;
            for (int i = 0; i < aufgaben; ++i) {
                const AufgabeStand& auf = f.taeglich[static_cast<std::size_t>(i)];
                const float g = std::round(0.78f * s.schrift);
                kaestchen(d, ImVec2(x, y + 0.5f * (zeile - g)), g, auf.erledigt);
                const std::string text = Tw(aufgabenText(auf, *daten.werte));
                const std::string stand = auf.erledigt ? std::string(T("allgemein.erledigt", "erledigt"))
                                                       : std::to_string(auf.stand) + " / " + std::to_string(auf.vorlage.anzahl);
                const ImVec2 standMass = s.normal->CalcTextSizeA(s.schrift * 0.9f, 10000.0f, 0.0f, stand.c_str());
                const float textX = x + g + 10.0f * m;
                ImGui::PushClipRect(ImVec2(textX, y), ImVec2(x + innen - standMass.x - 10.0f * m, y + zeile), true);
                d->AddText(s.normal, s.schrift * 0.95f, ImVec2(textX, y + 0.5f * (zeile - s.schrift * 0.95f)),
                           stilFarbe(auf.erledigt ? s.blass : s.text), text.c_str());
                ImGui::PopClipRect();
                d->AddText(s.normal, s.schrift * 0.9f, ImVec2(x + innen - standMass.x, y + 0.5f * (zeile - s.schrift * 0.9f)),
                           stilFarbe(auf.erledigt ? s.gut : s.blass), stand.c_str());
                const float anteilAufgabe =
                    auf.erledigt ? 1.0f : static_cast<float>(auf.stand) / static_cast<float>(std::max(auf.vorlage.anzahl, 1));
                balken(d, ImVec2(textX, y + zeile + 2.0f * m), innen - g - 10.0f * m, std::round(3.0f * m), anteilAufgabe,
                       auf.erledigt ? s.gut : s.akzent);
                y += zeile + 16.0f * m;
            }
        }
    }

    // --- Rechts unten: die Waffe, die sich im Bild dreht --------------------------
    if (!daten.waffe.empty()) {
        const std::string waffeAnzeige = Tw(daten.waffe);
        const float gross = std::round(34.0f * m);
        const ImVec2 mass = s.fett->CalcTextSizeA(gross, 10000.0f, 0.0f, waffeAnzeige.c_str());
        const float x = bild.x - links - mass.x;
        const float y = bild.y - std::round(0.105f * bild.y) - gross;
        d->AddText(s.fett, gross, ImVec2(x, y), stilFarbe(s.text), waffeAnzeige.c_str());
        const std::string unter = daten.waffenLevel > 0
                                      ? Tf("hauptmenue.deine_waffe_level", "DEINE WAFFE   ·   WAFFENLEVEL {0}", {std::to_string(daten.waffenLevel)})
                                      : std::string(T("hauptmenue.deine_waffe", "DEINE WAFFE"));
        const ImVec2 unterMass = s.normal->CalcTextSizeA(s.schrift * 0.86f, 10000.0f, 0.0f, unter.c_str());
        d->AddText(s.normal, s.schrift * 0.86f, ImVec2(bild.x - links - unterMass.x, y - 22.0f * m), stilFarbe(s.blass),
                   unter.c_str());
        d->AddRectFilled(ImVec2(bild.x - links - 44.0f * m, y + gross + 8.0f * m),
                         ImVec2(bild.x - links, y + gross + 8.0f * m + std::round(3.0f * m)), stilFarbe(s.akzent));
    }

    // --- Unten links: Stand + manueller Update-Prüfknopf (nur im Freunde-Paket) ------
    if (!daten.stand.empty()) {
        const float standG = s.schrift * 0.82f;
        const float standY = bild.y - std::round(0.052f * bild.y);
        d->AddText(s.normal, standG, ImVec2(links, standY), stilFarbe(s.blass, 0.8f), daten.stand.c_str());
        if (upd.istPaket && !upd.laedtGerade) {
            const ImVec2 standMass = s.normal->CalcTextSizeA(standG, 10000.0f, 0.0f, daten.stand.c_str());
            const float btnX = links + standMass.x + 18.0f * m;
            const float btnH = std::round(30.0f * m);
            const float btnY = standY + 0.5f * (standG - btnH);
            const char* btnLabel = upd.prueftGerade ? T("start.update_sucht_knopf", "Suche …")
                                                    : T("start.update_suchen_knopf", "Nach Updates suchen");
            const ImVec2 lblMass = s.fett->CalcTextSizeA(s.schrift, 10000.0f, 0.0f, btnLabel);
            const float btnB = std::max(std::round(168.0f * m), lblMass.x + 28.0f * m);
            ImGui::BeginDisabled(gesperrt || upd.prueftGerade);
            ImGui::SetCursorScreenPos(ImVec2(btnX, btnY));
            if (stilKnopf(btnLabel, ImVec2(btnB, btnH), false) && !daten.gesperrt) {
                fordereUpdatePruefungAn(true);
            }
            ImGui::EndDisabled();
            if (!upd.prueftGerade && !upd.verfuegbar && upd.hatGeprueft) {
                const char* infoTxt = upd.letztePruefungOk ? T("start.update_aktuell_kurz", "Aktuell")
                                                           : T("start.update_offline_kurz", "Server nicht erreichbar");
                const ImVec4 infoCol = upd.letztePruefungOk ? s.gut : s.warnung;
                d->AddText(s.normal, standG, ImVec2(btnX + btnB + 12.0f * m, standY), stilFarbe(infoCol, 0.85f), infoTxt);
            }
        }
    }

    ImGui::PopStyleVar();
    ImGui::End();

    if (daten.gesperrt) return MenueAktion::Keine;

    // --- Beenden: erst nachfragen ----------------------------------------------------
    if (aktion == MenueAktion::Beenden) {
        frage_ = 1;
        aktion = MenueAktion::Keine;
    } else if (!gesperrt && !escVerbraucht && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        frage_ = 1;
    } else if (frage_ == 1) {
        const int antwort = zeichneFrage(T("hauptmenue.beenden_titel", "Spiel beenden?"),
                                         T("hauptmenue.beenden_text", "Dein Fortschritt ist gespeichert."),
                                         T("allgemein.beenden", "Beenden"), T("allgemein.abbrechen", "Abbrechen"));
        if (antwort != 0) frage_ = 0;
        if (antwort == 1) aktion = MenueAktion::Beenden;
    }
    return aktion;
}

// ---------------------------------------------------------------------------
// Pause-Menü (Esc im Spiel)
// ---------------------------------------------------------------------------
MenueAktion Menue::zeichnePause(const PauseDaten& daten) {
    MenueAktion aktion = MenueAktion::Keine;
    if (!bereit_) return aktion;
    const Stil& s = stil();
    const float m = s.mass;

    const ImVec2 bild = beginneVollflaeche("##pause");
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 9.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(225.0f * einblenden));
    const ImU32 halb = IM_COL32(4, 6, 9, static_cast<int>(110.0f * einblenden));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(bild.x, bild.y), dunkel, halb, halb, dunkel);

    const float links = std::round(0.062f * bild.x);
    const bool gesperrt = frage_ != 0;
    const float titelGroesse = std::round(76.0f * m);
    const float titelY = std::round(0.17f * bild.y);
    d->AddText(s.fett, titelGroesse, ImVec2(links - 0.03f * titelGroesse, titelY), stilFarbe(s.text), T("pause.titel", "PAUSE"));
    const float strichY = titelY + titelGroesse * 1.04f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 96.0f * m, strichY + std::round(4.0f * m)), stilFarbe(s.akzent));
    if (!daten.ort.empty()) {
        d->AddText(s.normal, std::round(21.0f * m), ImVec2(links, strichY + 14.0f * m), stilFarbe(s.blass), Tw(daten.ort).c_str());
    }

    ImGui::SetCursorScreenPos(ImVec2(links, std::round(strichY + 70.0f * m)));
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(2.0f * m)));
    ImGui::BeginDisabled(gesperrt);
    const float breite = std::round(520.0f * m);
    if (stilMenueZeile(T("allgemein.weiter", "WEITER"), T("pause.weiter_hinweis", "Zurück ins Spiel (Esc)"), breite, true)) aktion = MenueAktion::Weiter;
    if (daten.sandkasten) {
        if (stilMenueZeile(T("pause.sandkasten_menue", "SANDKASTEN-MENÜ"),
                           T("pause.sandkasten_menue_hinweis", "Wellen einstellen, Gegner spawnen und Ausrüstung auffüllen (F4)"),
                           breite)) {
            aktion = MenueAktion::SandkastenMenue;
        }
    }
    // Fortschritt ist seit dem 24.11.2026 ein eigenes Menü; in der Runde erreicht man es von hier.
    if (stilMenueZeile(T("hauptmenue.fortschritt", "FORTSCHRITT"),
                       T("pause.fortschritt_hinweis", "Level, Aufgaben, Tarnmuster und Statistik"), breite)) {
        aktion = MenueAktion::Fortschritt;
    }
    if (stilMenueZeile(T("hauptmenue.einstellungen", "EINSTELLUNGEN"),
                       T("hauptmenue.einstellungen_hinweis", "Steuerung, Bild und Ton"), breite)) {
        aktion = MenueAktion::Einstellungen;
    }
    ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
    const char* rundeHinweis = daten.koop
                                   ? T("pause.runde_beenden_hinweis_koop", "Trennt die Verbindung zum Koop-Server")
                                   : (daten.rundeLaeuft
                                          ? T("pause.runde_beenden_hinweis", "Die Runde endet jetzt und wird ausgewertet")
                                          : T("pause.runde_beenden_hinweis_frei", "Verlässt die Runde und kehrt ins Hauptmenü zurück"));
    if (stilMenueZeile(T("pause.runde_beenden", "RUNDE BEENDEN"), rundeHinweis, breite)) {
        if (daten.rundeLaeuft || daten.koop) frage_ = 3;
        else aktion = MenueAktion::RundeBeenden;
    }
    if (stilMenueZeile(T("pause.spiel_beenden", "SPIEL BEENDEN"), T("allgemein.zurueck_zu_windows", "Zurück zu Windows"), breite)) frage_ = 1;
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    if (daten.koop) {
        // Klarer roter Hinweis (Ammar, 24.11.2026): Im Koop hält die Pause die Zeit nicht an.
        const char* hinweis = T("pause.koop_hinweis", "KOOP: DIE RUNDE LÄUFT WEITER  ·  Du kannst getroffen werden, solange dieses Menü offen ist.");
        const float g = std::round(s.schrift * 1.02f);
        const ImVec2 hm = s.fett->CalcTextSizeA(g, 10000.0f, 0.0f, hinweis);
        const ImVec2 ha(links, std::round(0.085f * bild.y));
        d->AddRectFilled(ImVec2(ha.x - 12.0f * m, ha.y - 8.0f * m), ImVec2(ha.x + hm.x + 14.0f * m, ha.y + hm.y + 8.0f * m),
                         stilFarbe(ImVec4(0.42f, 0.07f, 0.06f, 0.92f)));
        d->AddRectFilled(ImVec2(ha.x - 12.0f * m, ha.y - 8.0f * m), ImVec2(ha.x - 12.0f * m + std::round(4.0f * m), ha.y + hm.y + 8.0f * m),
                         stilFarbe(s.schlecht));
        d->AddText(s.fett, g, ha, stilFarbe(ImVec4(1.0f, 0.86f, 0.84f, 1.0f)), hinweis);
    }
    if (const HintergrundUpdateStatus upd = hintergrundUpdateStatus(); upd.verfuegbar) {
        const char* updHinweis = T("start.update_pause_hinweis", "Neues Update verfügbar – nach der Runde neu starten");
        const float ug = std::round(s.schrift * 0.90f);
        const float symH = std::round(18.0f * m);
        const ImVec2 um = s.fett->CalcTextSizeA(ug, 10000.0f, 0.0f, updHinweis);
        const float padX = std::round(12.0f * m);
        const float chipH = std::round(34.0f * m);
        const ImVec2 ua(links, bild.y - std::round(0.075f * bild.y));
        const ImVec2 ub(ua.x + padX * 2.0f + symH + 8.0f * m + um.x + 4.0f * m, ua.y + chipH);
        d->AddRectFilled(ua, ub, IM_COL32(42, 22, 10, 220), 3.0f * m);
        d->AddRectFilled(ua, ImVec2(ua.x + std::round(4.0f * m), ub.y), IM_COL32(255, 172, 56, 255));
        d->AddRect(ua, ub, IM_COL32(255, 172, 56, 170), 3.0f * m);
        menueSymbolBei(d, "warnung", ua.x + padX + 2.0f * m, ua.y + 0.5f * (chipH - symH), symH, IM_COL32(255, 204, 82, 255));
        d->AddText(s.fett, ug, ImVec2(ua.x + padX + 2.0f * m + symH + 8.0f * m, ua.y + 0.5f * (chipH - ug)),
                   IM_COL32(255, 232, 188, 255), updHinweis);
    }
    ImGui::PopStyleVar();
    ImGui::End();

    if (frage_ != 0 && gesperrt) {
        const char* gespeichert = daten.rundeLaeuft
                                      ? T("pause.gespeichert_runde", "Die laufende Runde endet. Was du bis hier verdient hast, wird gespeichert.")
                                      : T("pause.gespeichert_frei", "Dein Fortschritt ist gespeichert.");
        int antwort = 0;
        if (frage_ == 1) {
            antwort = zeichneFrage(T("hauptmenue.beenden_titel", "Spiel beenden?"), gespeichert, T("allgemein.beenden", "Beenden"),
                                   T("allgemein.abbrechen", "Abbrechen"));
        } else {
            antwort = zeichneFrage(T("pause.runde_beenden_titel", "Runde beenden?"),
                                   daten.koop ? T("pause.zum_hauptmenue_koop", "Du verlässt die Koop-Runde und trennst die Verbindung.")
                                              : T("pause.runde_beenden_text", "Die Runde endet jetzt und wird ausgewertet."),
                                   T("pause.runde_beenden_ja", "Runde beenden"), T("allgemein.abbrechen", "Abbrechen"));
        }
        if (antwort == 1) {
            aktion = frage_ == 1 ? MenueAktion::Beenden : MenueAktion::RundeBeenden;
        }
        if (antwort != 0) frage_ = 0;
    }
    return aktion;
}

// ---------------------------------------------------------------------------
// Sandkasten-Experimentier-Menü (F4 oder aus dem Pause-Menü)
// ---------------------------------------------------------------------------
SandkastenErgebnis Menue::zeichneSandkasten(const SandkastenDaten& daten) {
    SandkastenErgebnis erg;
    if (!bereit_) return erg;
    const Stil& s = stil();
    const float m = s.mass;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float fensterB = std::round(std::min(430.0f * m, vp->Size.x * 0.42f));
    const float rand = std::round(20.0f * m);
    const float padX = std::round(16.0f * m);
    const float padY = std::round(12.0f * m);
    const float luecke = std::round(5.0f * m);

    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + rand, vp->Pos.y + std::round(22.0f * m)), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(fensterB, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padX, padY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(luecke, std::round(4.0f * m)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##sandkasten_menue", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);

    ImDrawList* d = ImGui::GetWindowDrawList();
    d->ChannelsSplit(2);
    d->ChannelsSetCurrent(1);

    const float innenB = fensterB - 2.0f * padX;
    const float knopfH = std::round(29.0f * m);
    const float kleinH = std::round(26.0f * m);
    ImFont* fNormal = s.normal ? s.normal : ImGui::GetFont();
    ImFont* fFett = s.fett ? s.fett : ImGui::GetFont();

    // --- Kopfzeile ---
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float symH = std::round(20.0f * m);
        menueSymbolBei(d, "menue_sandkasten", p.x, p.y + 2.0f * m, symH, stilFarbe(s.akzent));
        d->AddText(fFett, std::round(s.schrift * 1.24f), ImVec2(p.x + symH + 9.0f * m, p.y), stilFarbe(s.text),
                   T("sandkasten.titel", "SANDKASTEN"));
        const char* schliessenHinweis = T("sandkasten.schliessen_hinweis", "F4 / Esc");
        const float hg = s.schrift * 0.78f;
        const ImVec2 hm = fNormal->CalcTextSizeA(hg, 10000.0f, 0.0f, schliessenHinweis);
        d->AddText(fNormal, hg, ImVec2(p.x + innenB - hm.x, p.y + 4.0f * m), stilFarbe(s.blass), schliessenHinweis);
        const float strichY = p.y + std::round(s.schrift * 1.30f) + 3.0f * m;
        d->AddRectFilled(ImVec2(p.x, strichY), ImVec2(p.x + 64.0f * m, strichY + std::round(2.5f * m)), stilFarbe(s.akzent));
        ImGui::Dummy(ImVec2(innenB, std::round(s.schrift * 1.30f) + 9.0f * m));
    }

    // Statuszeile: aktuelle Welle, Phase und aktive Gegner.
    {
        std::string phaseText;
        if (daten.wellenPausiert) phaseText = T("sandkasten.status_gestoppt", "Wellen gestoppt");
        else if (daten.phase == WellenPhase::Vorbereitung) phaseText = T("sandkasten.status_vorbereitung", "Vorbereitung");
        else if (daten.phase == WellenPhase::Pause) phaseText = T("sandkasten.status_pause", "Wellenpause");
        else if (daten.phase == WellenPhase::Kampf) phaseText = T("sandkasten.status_kampf", "Kampf");
        else phaseText = T("sandkasten.status_aus", "Inaktiv");
        const std::string status = Tf("sandkasten.status_zeile", "Welle {0}  ·  {1}  ·  {2} Gegner aktiv",
                                      {std::to_string(daten.aktuelleWelle), phaseText, std::to_string(daten.gegnerLebend)});
        ImGui::PushFont(fNormal, s.schrift * 0.84f);
        ImGui::TextColored(daten.wellenPausiert ? s.warnung : s.blass, "%s", status.c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 3.0f * m));
    }

    auto abschnitt = [&](const char* titel) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        d->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + innenB, p.y), stilFarbe(s.linie, 0.7f));
        ImGui::Dummy(ImVec2(0.0f, 3.0f * m));
        stilFett(titel, 0.82f, &s.blass);
        ImGui::Dummy(ImVec2(0.0f, 1.0f * m));
    };

    // --- 1. Wellen-Steuerung ---
    abschnitt(T("sandkasten.abschnitt_wellen", "WELLEN-STEUERUNG"));
    sandkastenWelle_ = std::clamp(sandkastenWelle_, 1, 99);
    {
        const float schrittB = std::round(42.0f * m);
        const float mitteB = innenB - 2.0f * schrittB - 2.0f * luecke;
        if (stilKnopf("-##sk_w_minus", ImVec2(schrittB, kleinH))) sandkastenWelle_ = std::max(1, sandkastenWelle_ - 1);
        ImGui::SameLine(0.0f, luecke);
        {
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + mitteB, a.y + kleinH);
            d->AddRectFilled(a, b, stilFarbe(s.flaeche, 0.85f));
            d->AddRect(a, b, stilFarbe(s.linie, 0.75f));
            const std::string label = Tf("sandkasten.ziel_welle", "Welle {0}", {std::to_string(sandkastenWelle_)});
            const float g = s.schrift * 0.98f;
            const ImVec2 tm = fFett->CalcTextSizeA(g, 10000.0f, 0.0f, label.c_str());
            d->AddText(fFett, g, ImVec2(std::round(a.x + 0.5f * (mitteB - tm.x)), std::round(a.y + 0.5f * (kleinH - tm.y))),
                       stilFarbe(s.text), label.c_str());
            ImGui::Dummy(ImVec2(mitteB, kleinH));
        }
        ImGui::SameLine(0.0f, luecke);
        if (stilKnopf("+##sk_w_plus", ImVec2(schrittB, kleinH))) sandkastenWelle_ = std::min(99, sandkastenWelle_ + 1);

        // Schnellwahl-Wellen: 1, 5, 10, 15, 20
        static const int SCHNELL[] = {1, 5, 10, 15, 20};
        const float schnellB = std::floor((innenB - 4.0f * luecke) / 5.0f);
        for (int i = 0; i < 5; ++i) {
            if (i > 0) ImGui::SameLine(0.0f, luecke);
            const std::string lbl = std::to_string(SCHNELL[i]) + "##sk_q" + std::to_string(SCHNELL[i]);
            if (stilKnopf(lbl.c_str(), ImVec2(schnellB, std::round(23.0f * m)), sandkastenWelle_ == SCHNELL[i])) {
                sandkastenWelle_ = SCHNELL[i];
            }
        }

        const float halbB = std::floor(0.5f * (innenB - luecke));
        const std::string startText = Tf("sandkasten.welle_starten", "Welle {0} starten", {std::to_string(sandkastenWelle_)});
        if (stilKnopf(startText.c_str(), ImVec2(halbB, knopfH), true)) erg.welleStarten = sandkastenWelle_;
        ImGui::SameLine(0.0f, luecke);
        if (stilKnopf(T("sandkasten.naechste_welle", "Nächste Welle"), ImVec2(halbB, knopfH))) erg.naechsteWelle = true;

        const char* pauseLabel = daten.wellenPausiert
                                     ? T("sandkasten.wellen_fortsetzen", "Wellen fortsetzen")
                                     : T("sandkasten.wellen_stoppen", "Wellen stoppen");
        if (stilKnopf(pauseLabel, ImVec2(innenB, knopfH), daten.wellenPausiert)) erg.wellenPauseUmschalten = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 3.0f * m));

    // --- 2. Gegner spawnen (alle 13 Typen inkl. Phase-1-Bosse & Endboss Kommandant VEX) ---
    abschnitt(T("sandkasten.abschnitt_gegner", "GEGNER SPAWNEN"));
    {
        struct GegnerKnopf {
            GegnerTyp typ;
            const char* symbol;
            const char* key;
            const char* standard;
        };
        static const GegnerKnopf TYPEN[GEGNER_TYPEN] = {
            {GegnerTyp::Soldat, "gegner_soldat", "sandkasten.gegner_soldat", "Söldner"},
            {GegnerTyp::Stuermer, "gegner_stuermer", "sandkasten.gegner_stuermer", "Stürmer"},
            {GegnerTyp::Gepanzerter, "gegner_gepanzert", "sandkasten.gegner_gepanzerter", "Gepanzerter"},
            {GegnerTyp::Juggernaut, "gegner_juggernaut", "sandkasten.gegner_juggernaut", "Juggernaut"},
            {GegnerTyp::Infiltrator, "gegner_infiltrator", "sandkasten.gegner_infiltrator", "Infiltrator"},
            {GegnerTyp::Grenadier, "gegner_grenadier", "sandkasten.gegner_grenadier", "Grenadier"},
            {GegnerTyp::Sniper, "gegner_sniper", "sandkasten.gegner_sniper", "Sniper"},
            {GegnerTyp::Bomber, "gegner_bomber", "sandkasten.gegner_bomber", "Sprengläufer"},
            {GegnerTyp::Schildtraeger, "gegner_schildtraeger", "sandkasten.gegner_schildtraeger", "Schildträger"},
            {GegnerTyp::Pyromane, "gegner_pyromane", "sandkasten.gegner_pyromane", "Pyromane"},
            {GegnerTyp::Phantom, "gegner_phantom", "sandkasten.gegner_phantom", "Phantom"},
            {GegnerTyp::Techniker, "gegner_techniker", "sandkasten.gegner_techniker", "Techniker"},
            {GegnerTyp::KommandantVex, "gegner_vex", "vex.sandkasten_spawn", "Kommandant VEX (Boss)"},
        };
        static_assert(std::size(TYPEN) == GEGNER_TYPEN, "Sandkasten-Gegnerliste unvollstaendig");
        const float halbB = std::floor(0.5f * (innenB - luecke));
        const float gH = std::round(27.0f * m);
        const float symH = std::round(16.0f * m);
        for (int i = 0; i < GEGNER_TYPEN; ++i) {
            const GegnerKnopf& gk = TYPEN[i];
            const bool istEnd = istEndboss(gk.typ);
            const bool istBoss = istBossGegner(gk.typ);
            if (!istEnd && (i % 2 == 1)) ImGui::SameLine(0.0f, luecke);
            const float knopfB = istEnd ? innenB : halbB;
            const float knopfHoehe = istEnd ? std::round(31.0f * m) : gH;
            const float iconH = istEnd ? std::round(19.0f * m) : symH;
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + knopfB, a.y + knopfHoehe);
            const std::string id = std::string("##sk_sp_") + std::to_string(i);
            const bool klick = ImGui::InvisibleButton(id.c_str(), ImVec2(knopfB, knopfHoehe));
            const bool ueber = ImGui::IsItemHovered();
            const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);
            if (istEnd) {
                const ImVec4 vexRot(0.95f, 0.28f, 0.22f, 1.0f);
                d->AddRectFilled(a, b, stilFarbe(ImVec4(0.24f, 0.08f, 0.09f, 0.86f + 0.14f * t)));
                d->AddRectFilled(a, ImVec2(a.x + std::max(3.5f, 4.0f * m), b.y), stilFarbe(vexRot, 0.85f + 0.15f * t));
                d->AddRect(a, b, stilFarbe(ueber ? s.akzentHell : vexRot, 0.72f + 0.28f * t));
                menueSymbolBei(d, gk.symbol, a.x + 12.0f * m, a.y + 0.5f * (knopfHoehe - iconH), iconH,
                               stilFarbe(ueber ? s.akzentHell : vexRot));
                const char* name = T(gk.key, gk.standard);
                const float g = s.schrift * 0.94f;
                d->AddText(fFett, g, ImVec2(a.x + 12.0f * m + iconH + 10.0f * m, std::round(a.y + 0.5f * (knopfHoehe - g))),
                           stilFarbe(ueber ? s.akzentHell : ImVec4(1.0f, 0.90f, 0.86f, 1.0f)), name);
            } else {
                d->AddRectFilled(a, b, stilFarbe(s.flaeche, 0.85f + 0.15f * t));
                if (istBoss) {
                    d->AddRectFilled(a, ImVec2(a.x + std::max(2.5f, 3.0f * m), b.y), stilFarbe(s.akzent, 0.78f + 0.22f * t));
                }
                d->AddRect(a, b, stilFarbe(ueber ? s.akzent : (istBoss ? s.akzent : s.linie),
                                           (ueber ? 1.0f : (istBoss ? 0.55f : 0.65f)) + 0.35f * t));
                menueSymbolBei(d, gk.symbol, a.x + 9.0f * m, a.y + 0.5f * (knopfHoehe - iconH), iconH,
                               stilFarbe(ueber ? s.akzentHell : (istBoss ? s.akzent : s.text)));
                const char* name = T(gk.key, gk.standard);
                const float g = s.schrift * 0.88f;
                d->AddText(fNormal, g, ImVec2(a.x + 9.0f * m + iconH + 7.0f * m, std::round(a.y + 0.5f * (knopfHoehe - g))),
                           stilFarbe(ueber ? s.akzentHell : s.text), name);
            }
            if (klick) erg.gegnerSpawnen = static_cast<int>(gk.typ);
        }

        ImGui::Dummy(ImVec2(0.0f, 1.0f * m));
        // Alle Gegner entfernen (rot getönt)
        {
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + innenB, a.y + knopfH);
            const bool klick = ImGui::InvisibleButton("##sk_clear", ImVec2(innenB, knopfH));
            const bool ueber = ImGui::IsItemHovered();
            const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);
            d->AddRectFilled(a, b, stilFarbe(ImVec4(0.36f, 0.09f, 0.08f, 0.72f + 0.23f * t)));
            d->AddRect(a, b, stilFarbe(s.schlecht, 0.65f + 0.35f * t));
            const char* lbl = T("sandkasten.alle_entfernen", "Alle Gegner entfernen");
            const float g = s.schrift * 0.90f;
            const ImVec2 tm = fFett->CalcTextSizeA(g, 10000.0f, 0.0f, lbl);
            d->AddText(fFett, g, ImVec2(std::round(a.x + 0.5f * (innenB - tm.x)), std::round(a.y + 0.5f * (knopfH - tm.y))),
                       stilFarbe(ImVec4(1.0f, 0.86f, 0.84f, 1.0f)), lbl);
            if (klick) erg.alleGegnerEntfernen = true;
        }
    }

    ImGui::Dummy(ImVec2(0.0f, 3.0f * m));

    // --- 3. Spieler & Ausrüstung ---
    abschnitt(T("sandkasten.abschnitt_spieler", "SPIELER & AUSRÜSTUNG"));
    {
        const std::string godLabel = daten.unverwundbar
                                         ? std::string(T("sandkasten.godmode_an", "Unverwundbarkeit (Godmode): AN"))
                                         : std::string(T("sandkasten.godmode_aus", "Unverwundbarkeit (Godmode): AUS"));
        if (stilKnopf(godLabel.c_str(), ImVec2(innenB, knopfH), daten.unverwundbar)) erg.unverwundbarUmschalten = true;

        const float halbB = std::floor(0.5f * (innenB - luecke));
        if (stilKnopf(T("sandkasten.heilen_platten", "Heilen & Platten"), ImVec2(halbB, knopfH))) erg.heilenUndPlatten = true;
        ImGui::SameLine(0.0f, luecke);
        if (stilKnopf(T("sandkasten.munition_granaten", "Munition & Granaten"), ImVec2(halbB, knopfH))) erg.munitionUndGranaten = true;

        ImGui::Dummy(ImVec2(0.0f, 1.0f * m));
        if (stilKnopf(T("sandkasten.werkbank_oeffnen", "Werkbank öffnen (B)"), ImVec2(innenB, knopfH))) erg.werkbankOeffnen = true;
        if (stilKnopf(T("sandkasten.schliessen", "Zurück ins Spiel (F4 / Esc)"), ImVec2(innenB, kleinH))) erg.schliessen = true;
    }

    // Hintergrund-Tafel genau um den Inhalt ziehen (Ebene 0).
    const ImVec2 wa = ImGui::GetWindowPos();
    const ImVec2 wb(wa.x + fensterB, ImGui::GetItemRectMax().y + padY);
    d->ChannelsSetCurrent(0);
    d->PushClipRectFullScreen();
    stilTafel(d, wa, wb, 0.94f, true);
    d->PopClipRect();
    d->ChannelsMerge();

    ImGui::End();
    ImGui::PopStyleVar(3);
    return erg;
}

} // namespace milly
