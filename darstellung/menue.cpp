#include "darstellung/menue.h"

#include "darstellung/stil.h"
#include "darstellung/text.h"
#include "darstellung/ton.h"

#include <imgui.h>
#include <imgui_internal.h> // GetHoveredID (Überfahr-Ton)
#include <raylib.h>
#include <rlImGui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace milly {

void Menue::starte(int fensterHoehe, int schrift, int akzent) {
    // Bei kleinen Fenstern (unter 1080 Pixeln Höhe) schrumpft das Menü mit, aber nicht unter 2/3.
    mass_ = std::max(0.67f, static_cast<float>(fensterHoehe) / 1080.0f);

    rlImGuiBeginInitImGui();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // keine eigene Datei für Fensterpositionen anlegen
    // Den Mauszeiger schaltet das Spiel selbst ein und aus.
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    // Eigene, mitgelieferte Schrift (M5d); fehlt sie, die von Windows, sonst die eingebaute von ImGui.
    ladeStilSchriften(schrift, mass_);
    wendeStilAn(akzent, mass_);
    rlImGuiEndInitImGui();
    bereit_ = true;
}

void Menue::aktualisiereMass(int fensterHoehe, int akzent) {
    if (!bereit_ || fensterHoehe <= 0) return;
    const float neu = std::max(0.67f, static_cast<float>(fensterHoehe) / 1080.0f);
    if (std::abs(neu - mass_) < 0.01f) return;
    mass_ = neu;
    wendeStilAn(akzent, mass_);
}

void Menue::setzeAkzent(int akzent) {
    if (bereit_) wendeStilAn(akzent, mass_);
}

void Menue::beende() {
    if (bereit_) rlImGuiShutdown();
    bereit_ = false;
}

void Menue::beginne() {
    uiDeckkraft_ = 1.0f;
    uiInteraktiv_ = true;
    if (bereit_) rlImGuiBegin();
}

void Menue::setzeUiDeckkraft(float deckkraft, bool interaktiv) {
    uiDeckkraft_ = std::clamp(deckkraft, 0.0f, 1.0f);
    uiInteraktiv_ = interaktiv;
}

void Menue::ende() {
    if (!bereit_) return;
    // Überfahr- und Klick-Ton für alle Menüs an einer Stelle: Sobald die Maus auf etwas Neues kommt, das man
    // anklicken kann, und bei jedem Klick darauf. Während reiner UI-Ausblendungen keine Töne auslösen.
    if (uiInteraktiv_) {
        const ImGuiID ueber = ImGui::GetHoveredID();
        if (ueber != 0 && ueber != ueberVorher_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) klaenge_.ueberfahren = true;
        if (ueber != 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) klaenge_.klick = true;
        ueberVorher_ = ueber;
    } else {
        ueberVorher_ = 0;
    }
    if (uiDeckkraft_ < 0.999f) {
        const float faktor = std::clamp(uiDeckkraft_, 0.0f, 1.0f);
        auto skaliereListe = [faktor](ImDrawList* dl) {
            if (!dl) return;
            for (ImDrawVert& v : dl->VtxBuffer) {
                const unsigned int a = (v.col >> 24) & 0xFFu;
                const unsigned int neuA = static_cast<unsigned int>(std::lround(static_cast<float>(a) * faktor));
                v.col = (v.col & 0x00FFFFFFu) | ((neuA & 0xFFu) << 24);
            }
        };
        if (ImGuiContext* g = ImGui::GetCurrentContext()) {
            for (ImGuiWindow* w : g->Windows) {
                if (!w || !w->Active || w->Hidden || w->LastFrameActive != g->FrameCount) continue;
                if (w->Name && std::strcmp(w->Name, "Debug (F3)") == 0) continue;
                skaliereListe(w->DrawList);
            }
        }
        skaliereListe(ImGui::GetBackgroundDrawList());
        skaliereListe(ImGui::GetForegroundDrawList());
    }
    uiDeckkraft_ = 1.0f;
    uiInteraktiv_ = true;
    rlImGuiEnd();
}

MenueKlaenge Menue::nehmeKlaenge() {
    const MenueKlaenge k = klaenge_;
    klaenge_ = MenueKlaenge{};
    return k;
}

void Menue::zeichneDebug(const std::vector<std::string>& zeilen) {
    if (!bereit_) return;
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.65f);
    ImGui::Begin("Debug (F3)", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing);
    for (const std::string& zeile : zeilen) ImGui::TextUnformatted(zeile.c_str());
    ImGui::End();
}

// Die Werkbank steht seit M5d (Schritt 16.3) in darstellung/werkbank_menue.cpp, die Auswertung in
// darstellung/auswertung_menue.cpp, Fortschritt und Statistik in darstellung/fortschritt_menue.cpp.

KlangprobeErgebnis Menue::zeichneKlangprobe(Ton& ton, Einstellungen& e, float aktuellerHall,
                                            int umgebungZone, bool musikVorschau) {
    KlangprobeErgebnis ergebnis;
    if (!bereit_) return ergebnis;

    const ImGuiViewport* fenster = ImGui::GetMainViewport();
    const ImVec2 groesse = fenster->Size;
    ImGui::SetNextWindowPos(fenster->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(groesse.x * 0.78f, 1180.0f), std::min(groesse.y * 0.84f, 820.0f)));
    ImGui::Begin(T("klangprobe.titel", "Milly - Klangprobe (M5c: Alt vs. Neu)"), nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);

    const TonStatus ts = ton.status();
    ImGui::TextWrapped("%s", T("klangprobe.beschreibung",
                               "Hier kannst du jeden Klang einzeln anklicken und Alt gegen Neu vergleichen. "
                               "Mit Kopfhörern testen; das Spiel ist pausiert."));
    ImGui::Spacing();

    // Kompakte Pegel- und Lautstärke-Leiste oben
    ImGui::ProgressBar(std::clamp(ts.aktuellerPegel, 0.0f, 1.0f), ImVec2(240.0f, 0.0f),
                       TextFormat("Ausgang %.0f %% (Spitze %.2f)", ts.aktuellerPegel * 100.0f, ts.spitzeNachBegrenzer));
    ImGui::SameLine();
    ImGui::TextDisabled("Hall: %.0f %%  |  Begrenzer: %s (%d Eingriffe)", aktuellerHall * 100.0f,
                        ts.begrenzerBereit ? "aktiv" : "aus", ts.begrenzerEingriffe);

    ImGui::PushItemWidth(135.0f);
    float ges = e.lautstaerke * 100.0f;
    if (ImGui::SliderFloat("Gesamt##kp", &ges, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerke = ges / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::SameLine();
    float eff = e.lautstaerkeEffekte * 100.0f;
    if (ImGui::SliderFloat("Effekte##kp", &eff, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerkeEffekte = eff / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::SameLine();
    float trf = e.lautstaerkeTreffer * 100.0f;
    if (ImGui::SliderFloat("Treffer##kp", &trf, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerkeTreffer = trf / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::SameLine();
    float mus = e.lautstaerkeMusik * 100.0f;
    if (ImGui::SliderFloat("Musik##kp", &mus, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerkeMusik = mus / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::PopItemWidth();
    ImGui::Spacing();

    // Hörer für die 3D-Klangprobe in den Ursprung mit Blick nach +Z setzen (links = +X, rechts = -X im Koordinatensystem).
    auto zeileNeuAlt = [&](const char* titel, const char* id, Klang neu, Klang alt, bool hatAlt = true, float pitch = 1.0f) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(titel);
        ImGui::TableNextColumn();
        if (ImGui::Button((std::string("Neu##n_") + id).c_str(), ImVec2(95.0f, 0.0f))) ton.spiele(neu, nullptr, 1.0f, pitch);
        ImGui::TableNextColumn();
        if (hatAlt) {
            if (ImGui::Button((std::string("Alt##a_") + id).c_str(), ImVec2(95.0f, 0.0f))) ton.spiele(alt, nullptr, 1.0f, pitch);
        } else {
            ImGui::TextDisabled("—");
        }
    };

    if (ImGui::BeginTabBar("Klangprobe-Reiter")) {
        if (ImGui::BeginTabItem(T("klangprobe.reiter_treffer", "Treffer & Kills (Dopamin)"))) {
            if (ImGui::BeginChild("kp_treffer", ImVec2(0.0f, -46.0f), false)) {
                if (ImGui::BeginTable("tbl_dopamin", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Klang", ImGuiTableColumnFlags_WidthStretch, 2.8f);
                    ImGui::TableSetupColumn("M5c (Neu)", ImGuiTableColumnFlags_WidthFixed, 115.0f);
                    ImGui::TableSetupColumn("Vorher (Alt)", ImGuiTableColumnFlags_WidthFixed, 115.0f);
                    ImGui::TableHeadersRow();
                    zeileNeuAlt("Hitmarker (normaler Treffer)", "hit", Klang::Hitmarker, Klang::AltHitmarker);
                    zeileNeuAlt("Panzerungs-Treffer (Weste / Helm)", "panz", Klang::HitmarkerPanzer, Klang::AltHitmarker);
                    zeileNeuAlt("Kopfschuss-Treffer", "kopf", Klang::Kopfschuss, Klang::AltKopfschuss);
                    zeileNeuAlt("Normaler Kill", "kill", Klang::Kill, Klang::AltKill);
                    zeileNeuAlt("Kopfschuss-Kill", "kpkill", Klang::KopfschussKill, Klang::AltKopfschussKill);
                    zeileNeuAlt("Serie: Doppel-Kill (2x)", "s2", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(2));
                    zeileNeuAlt("Serie: Dreifach-Kill (3x)", "s3", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(3));
                    zeileNeuAlt("Serie: Vierfach-Kill (4x)", "s4", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(4));
                    zeileNeuAlt("Serie: Rampage (5x)", "s5", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(5));
                    zeileNeuAlt("Serie: Unaufhaltsam (6x+)", "s6", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(6));
                    zeileNeuAlt("Medaille", "med", Klang::Medaille, Klang::AltMedaille);
                    zeileNeuAlt("Levelaufstieg-Fanfare", "lvl", Klang::LevelAufstieg, Klang::WelleEnde);
                    zeileNeuAlt("Herzschlag (wenig Gesundheit)", "herz", Klang::Herzschlag, Klang::AltHerzschlag);
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("klangprobe.reiter_waffen", "Waffen (Geschichtet)"))) {
            if (ImGui::BeginChild("kp_waffen", ImVec2(0.0f, -46.0f), false)) {
                if (ImGui::BeginTable("tbl_waffen", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Waffe", ImGuiTableColumnFlags_WidthStretch, 2.2f);
                    ImGui::TableSetupColumn("Neu", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableSetupColumn("Alt", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableSetupColumn("Extras", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                    ImGui::TableHeadersRow();

                    auto waffenZeile = [&](const char* name, const char* id, Klang neu, Klang alt, bool hatAlt, Klang gedaempft,
                                           bool magTest) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted(name);
                        ImGui::TableNextColumn();
                        if (ImGui::Button((std::string("Neu##wn_") + id).c_str(), ImVec2(90.0f, 0.0f))) ton.spiele(neu);
                        ImGui::TableNextColumn();
                        if (hatAlt) {
                            if (ImGui::Button((std::string("Alt##wa_") + id).c_str(), ImVec2(90.0f, 0.0f))) ton.spiele(alt);
                        } else {
                            ImGui::TextDisabled("(bestätigt)");
                        }
                        ImGui::TableNextColumn();
                        if (ImGui::Button((std::string("Schalldämpfer##wd_") + id).c_str())) ton.spiele(gedaempft);
                        if (magTest) {
                            ImGui::SameLine();
                            if (ImGui::Button((std::string("Letzter Schuss##wm_") + id).c_str())) {
                                ton.spiele(neu);
                                ton.spiele(Klang::MagazinKnapp, nullptr, 0.55f, 1.12f, 0.008f);
                            }
                        }
                    };
                    waffenZeile("M4A1 (Sturmgewehr)", "m4", Klang::Schuss, Klang::AltSchuss, true, Klang::SchussGedaempft, true);
                    waffenZeile("MP5 (Maschinenpistole)", "mp5", Klang::SchussMp, Klang::AltSchussMp, true, Klang::SchussMpGedaempft, true);
                    waffenZeile("Remington 870 (Schrotflinte)", "rem", Klang::SchussSchrot, Klang::AltSchussSchrot, true,
                                Klang::SchussSchrotGedaempft, false);
                    waffenZeile("Glock 17 (Pistole)", "glock", Klang::SchussPistole, Klang::AltSchussPistole, true,
                                Klang::SchussPistoleGedaempft, true);
                    waffenZeile("L115A3 (Scharfschützengewehr)", "awm", Klang::SchussSniper, Klang::SchussSniper, false,
                                Klang::SchussSniperGedaempft, false);
                    waffenZeile("M249 (LMG)", "m249", Klang::SchussLmg, Klang::SchussLmg, false, Klang::SchussLmgGedaempft, true);
                    waffenZeile("M32 GL (Granatwerfer)", "m32", Klang::SchussGranatwerfer, Klang::GranatAbschuss, true,
                                Klang::SchussGranatwerfer, false);
                    waffenZeile("SKS (DMR)", "sks", Klang::SchussDmr, Klang::SchussDmr, false, Klang::SchussDmrGedaempft, true);
                    waffenZeile("AS VAL (Sturmgewehr, gedämpft)", "asval", Klang::SchussVal, Klang::SchussVal, false,
                                Klang::SchussVal, true);
                    waffenZeile("Desert Eagle (Pistole)", "deagle", Klang::SchussDeagle, Klang::SchussDeagle, false,
                                Klang::SchussDeagleGedaempft, true);
                    waffenZeile(".357 Revolver (Pistole)", "revolver", Klang::SchussRevolver, Klang::SchussRevolver, false,
                                Klang::SchussRevolver, false);
                    waffenZeile("AA-12 (Schrotflinte)", "aa12", Klang::SchussAa12, Klang::SchussAa12, false,
                                Klang::SchussAa12Gedaempft, true);
                    waffenZeile("P90 (Maschinenpistole)", "p90", Klang::SchussP90, Klang::SchussP90, false,
                                Klang::SchussP90Gedaempft, true);
                    waffenZeile("KRISS Vector (Maschinenpistole)", "vector", Klang::SchussVector, Klang::SchussVector, false,
                                Klang::SchussVectorGedaempft, true);
                    waffenZeile("Taktische Armbrust (Spezialwaffe)", "armbrust", Klang::SchussArmbrust, Klang::SchussArmbrust,
                                false, Klang::SchussArmbrust, false);
                    waffenZeile("RPG-7 (Spezialwaffe)", "rpg", Klang::SchussRpg, Klang::SchussRpg,
                                false, Klang::SchussRpg, false);
                    ImGui::EndTable();
                }
                ImGui::Spacing();
                ImGui::SeparatorText("Mechanik & Atmen");
                if (ImGui::Button("Durchladen (Spannhebel)")) {
                    ton.spiele(Klang::DurchladenZurueck);
                    ton.spiele(Klang::DurchladenVor, nullptr, 1.0f, 1.0f, 0.22f);
                }
                ImGui::SameLine();
                if (ImGui::Button("Magazin knapp (Klick allein)")) ton.spiele(Klang::MagazinKnapp);
                ImGui::SameLine();
                if (ImGui::Button("Atem anhalten")) ton.spiele(Klang::AtemEin);
                ImGui::SameLine();
                if (ImGui::Button("Ausatmen")) ton.spiele(Klang::AtemAus);
                ImGui::Spacing();
                ImGui::SeparatorText("Sprengläufer");
                if (ImGui::Button("Schrei („AAAAAAAA“)")) ton.spiele(Klang::BomberSchrei);
                ImGui::SameLine();
                if (ImGui::Button("Ruf („FOR OUR LEADER“)")) ton.spiele(Klang::BomberRuf);
                ImGui::SameLine();
                if (ImGui::Button("Zünder-Piep")) ton.spiele(Klang::BomberPiep);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("klangprobe.reiter_welt", "Kampf & Welt (Neu)"))) {
            if (ImGui::BeginChild("kp_welt", ImVec2(0.0f, -46.0f), false)) {
                auto gruppe = [](const char* titel) {
                    ImGui::Spacing();
                    ImGui::SeparatorText(titel);
                };
                gruppe("Hülsen");
                if (ImGui::Button("Messing-Hülse (Gewehr)")) ton.spiele(Klang::HuelseMessing, nullptr, 0.9f, 1.0f);
                ImGui::SameLine();
                if (ImGui::Button("Messing-Hülse (9 mm)")) ton.spiele(Klang::HuelseMessing, nullptr, 0.9f, 1.14f);
                ImGui::SameLine();
                if (ImGui::Button("Messing-Hülse (Sniper)")) ton.spiele(Klang::HuelseMessing, nullptr, 0.9f, 0.85f);
                ImGui::SameLine();
                if (ImGui::Button("Schrot-Hülse")) ton.spiele(Klang::HuelseSchrot, nullptr, 0.9f, 1.0f);

                gruppe("Einschläge & Querschläger");
                if (ImGui::Button("Beton / Stein")) ton.spiele(Klang::Einschlag);
                ImGui::SameLine();
                if (ImGui::Button("Metall (Container)")) ton.spiele(Klang::EinschlagMetall);
                ImGui::SameLine();
                if (ImGui::Button("Holz (Kiste)")) ton.spiele(Klang::EinschlagHolz);
                ImGui::SameLine();
                if (ImGui::Button("Querschläger")) ton.spiele(Klang::Querschlaeger);

                gruppe("Gefecht & Bewegung");
                if (ImGui::Button("Kugel zischt links vorbei")) {
                    const Vec3 p{1.4f, 0.0f, 0.0f};
                    ton.setzeHoerer({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                    ton.spiele(Klang::KugelZisch, &p);
                }
                ImGui::SameLine();
                if (ImGui::Button("Kugel zischt rechts vorbei")) {
                    const Vec3 p{-1.4f, 0.0f, 0.0f};
                    ton.setzeHoerer({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                    ton.spiele(Klang::KugelZisch, &p);
                }
                ImGui::SameLine();
                if (ImGui::Button("Fallender Körper")) ton.spiele(Klang::KoerperFall);
                ImGui::SameLine();
                if (ImGui::Button("Fallende Waffe")) ton.spiele(Klang::WaffeFall);

                if (ImGui::Button("Stoffrascheln (Sprint)")) ton.spiele(Klang::StoffSprint, nullptr, 1.0f);
                ImGui::SameLine();
                if (ImGui::Button("Rutschen")) ton.spiele(Klang::Rutschen);
                ImGui::SameLine();
                if (ImGui::Button("Menü-Klick")) ton.spiele(Klang::MenueKlick);
                ImGui::SameLine();
                if (ImGui::Button("Menü-Überfahren")) ton.spiele(Klang::MenueHover);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("klangprobe.reiter_raum", "Raum, Hall & Dämpfung"))) {
            if (ImGui::BeginChild("kp_raum", ImVec2(0.0f, -46.0f), false)) {
                ImGui::TextWrapped("Wähle eine Umgebung für den Hall und löse danach einen Schuss oder eine Explosion aus:");
                ImGui::Spacing();
                if (ImGui::Button("Freifläche (trocken, 5 %)")) ergebnis.hallOverride = 0.05f;
                ImGui::SameLine();
                if (ImGui::Button("Containerhof (24 %)")) ergebnis.hallOverride = 0.24f;
                ImGui::SameLine();
                if (ImGui::Button("Büro innen (32 %)")) ergebnis.hallOverride = 0.32f;
                ImGui::SameLine();
                if (ImGui::Button("Große Halle (50 %)")) ergebnis.hallOverride = 0.50f;
                ImGui::SameLine();
                if (ImGui::Button("Starker Hall (80 %)")) ergebnis.hallOverride = 0.80f;

                ImGui::Spacing();
                ImGui::SeparatorText("Test-Klänge in diesem Raum");
                if (ImGui::Button("Eigener Schuss (M4A1)")) ton.spiele(Klang::Schuss);
                ImGui::SameLine();
                if (ImGui::Button("Eigener Schuss (L115A3)")) ton.spiele(Klang::SchussSniper);
                ImGui::SameLine();
                if (ImGui::Button("Explosion (nah)")) ton.spiele(Klang::Explosion);

                ImGui::Spacing();
                ImGui::SeparatorText("Entfernung & Dämpfung hinter einer Wand");
                ton.setzeHoerer({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                if (ImGui::Button("Gegner-Schuss (frei, 10 m)")) {
                    const Vec3 p{0.0f, 0.0f, 10.0f};
                    ton.spiele(Klang::GegnerSchuss, &p, 1.0f, 1.0f, 0.0f, false);
                }
                ImGui::SameLine();
                if (ImGui::Button("Gegner-Schuss (hinter Wand, 10 m)")) {
                    const Vec3 p{0.0f, 0.0f, 10.0f};
                    ton.spiele(Klang::GegnerSchuss, &p, 1.0f, 1.0f, 0.0f, true);
                }
                ImGui::SameLine();
                if (ImGui::Button("Gegner-Schuss (fern, 45 m)")) {
                    const Vec3 p{0.0f, 0.0f, 45.0f};
                    ton.spiele(Klang::GegnerSchuss, &p, 1.0f, 1.0f, 0.0f, false);
                }

                ImGui::Spacing();
                ImGui::SeparatorText("Messwerte (live)");
                ImGui::Text("Hall-Ausgang (RMS): %.1f dBFS  |  Aktiver Hall-Anteil: %.0f %%", ts.hallRmsDb, ts.hallAnteil * 100.0f);
                ImGui::Text("Spitzenpegel vor Begrenzer: %.3f  |  nach Begrenzer: %.3f (Grenze < 1,000)",
                            ts.spitzeVorBegrenzer, ts.spitzeNachBegrenzer);
                ImGui::Text("Gruppen-Lautheit (RMS): Effekte %.1f dB  |  Treffer %.1f dB  |  Musik %.1f dB  |  Menü %.1f dB",
                            ts.gruppenRmsDb[0], ts.gruppenRmsDb[1], ts.gruppenRmsDb[2], ts.gruppenRmsDb[3]);
                if (ImGui::SmallButton("Messwerte zurücksetzen")) ton.zuruecksetzeMessung();
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("klangprobe.reiter_umgebung", "Umgebung, Musik & Stimmen (Neu)"))) {
            if (ImGui::BeginChild("kp_schritt13", ImVec2(0.0f, -46.0f), false)) {
                ImGui::SeparatorText("Menü- & Werkbank-Musik (im Gefecht immer aus)");
                ImGui::TextDisabled("„Pondering the Cosmos“ (Ruskerdax, CC0) – spielt in Menüs, Werkbank, Lobby und Auswertung.");
                if (musikVorschau) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.28f, 1.0f));
                if (ImGui::Button(musikVorschau ? "[Läuft] Menü-Musik abspielen" : "Menü-Musik abspielen")) {
                    ergebnis.musikVorschau = 1;
                }
                if (musikVorschau) ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::Button("Musik stoppen")) ergebnis.musikVorschau = 0;

                ImGui::Spacing();
                ImGui::SeparatorText("Kurze musikalische Akzente (passend zur Menü-Musik)");
                if (ImGui::Button("Welle geschafft (Neu)")) ton.spiele(Klang::AkzentWelle);
                ImGui::SameLine();
                if (ImGui::Button("Welle geschafft (Alt)")) ton.spiele(Klang::WelleEnde);
                ImGui::SameLine();
                if (ImGui::Button("Runde vorbei (Neu)")) ton.spiele(Klang::AkzentEnde);

                ImGui::Spacing();
                ImGui::SeparatorText("Umgebungs-Grundton (Nie Stille – weiche Übergänge je Zone)");
                auto umgKnopf = [&](const char* label, int z) {
                    const bool aktiv = umgebungZone == z;
                    if (aktiv) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.42f, 0.56f, 1.0f));
                    if (ImGui::Button(label)) ergebnis.umgebungOverride = z;
                    if (aktiv) ImGui::PopStyleColor();
                };
                umgKnopf("Freifläche (Wind + fernes Brummen)", 1);
                ImGui::SameLine();
                umgKnopf("Containerhof (Industrie)", 2);
                ImGui::SameLine();
                umgKnopf("Große Halle (Innenraum)", 3);
                ImGui::SameLine();
                umgKnopf("Stumm (Vergleich)", 0);
                ImGui::TextDisabled("Aktuelle Mischung: Wind %.0f %%  |  Industrie %.0f %%  |  Halle %.0f %%",
                                    ts.umgebungPegel[0] * 100.0f, ts.umgebungPegel[1] * 100.0f, ts.umgebungPegel[2] * 100.0f);

                ImGui::Spacing();
                ImGui::SeparatorText("Gegner-Funkstimmen (Englisch, deine Aufnahme) & Ausrüstung");
                ImGui::TextDisabled("Jeder Klick spielt die nächste Variante ab (inkl. leichter Stimm- & Helm-Variationen).");
                if (ImGui::Button("Funk: Kontakt (7 Varianten)")) ton.spiele(Klang::GegnerFunkKontakt);
                ImGui::SameLine();
                if (ImGui::Button("Funk: Granate! (5 Varianten)")) ton.spiele(Klang::GegnerFunkGranate);
                ImGui::SameLine();
                if (ImGui::Button("Funk: Gefecht (10 Varianten)")) ton.spiele(Klang::GegnerFunkKampf);
                if (ImGui::Button("Treffer / Schmerz (8 Varianten, ohne Funk)")) ton.spiele(Klang::GegnerSchmerz);
                ImGui::SameLine();
                if (ImGui::Button("Ausrüstungs-Klappern (3 Varianten)")) ton.spiele(Klang::GegnerAusruestung);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    if (ImGui::Button(T("klangprobe.schliessen", "Zurück zu Einstellungen (Esc)"))) ergebnis.schliessen = true;
    ImGui::End();
    e.begrenze();
    return ergebnis;
}

} // namespace milly
