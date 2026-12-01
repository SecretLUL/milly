#include "client/menu.h"

#include "client/style.h"
#include "client/text.h"
#include "client/audio.h"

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

// Die Werkbank steht seit M5d (Schritt 16.3) in client/workbench_menu.cpp, die Auswertung in
// client/results_menu.cpp, Fortschritt und Statistik in client/progress_menu.cpp.

KlangprobeErgebnis Menue::zeichneKlangprobe(Ton& ton, Einstellungen& e, float aktuellerHall,
                                            int umgebungZone, bool musikVorschau) {
    KlangprobeErgebnis ergebnis;
    if (!bereit_) return ergebnis;

    const ImGuiViewport* fenster = ImGui::GetMainViewport();
    const ImVec2 groesse = fenster->Size;
    ImGui::SetNextWindowPos(fenster->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(groesse.x * 0.78f, 1180.0f), std::min(groesse.y * 0.84f, 820.0f)));
    ImGui::Begin(T("sound_preview.milly_sound_test_m5c_old", "Milly - Sound Test (M5c: Old vs. New)"), nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);

    const TonStatus ts = ton.status();
    ImGui::TextWrapped("%s", T("sound_preview.here_you_can_click_each", "Here you can click each sound individually and compare Old vs. New. Test with headphones; the game is paused."
                               "Test with headphones; the game is paused."));
    ImGui::Spacing();

    // Compact level meter and volume controls
    ImGui::ProgressBar(std::clamp(ts.aktuellerPegel, 0.0f, 1.0f), ImVec2(240.0f, 0.0f),
                       TextFormat("Output %.0f %% (Peak %.2f)", ts.aktuellerPegel * 100.0f, ts.spitzeNachBegrenzer));
    ImGui::SameLine();
    ImGui::TextDisabled("Reverb: %.0f %%  |  Limiter: %s (%d engagements)", aktuellerHall * 100.0f,
                        ts.begrenzerBereit ? "active" : "off", ts.begrenzerEingriffe);

    ImGui::PushItemWidth(135.0f);
    float ges = e.lautstaerke * 100.0f;
    if (ImGui::SliderFloat("Master##kp", &ges, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerke = ges / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::SameLine();
    float eff = e.lautstaerkeEffekte * 100.0f;
    if (ImGui::SliderFloat("Effects##kp", &eff, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerkeEffekte = eff / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::SameLine();
    float trf = e.lautstaerkeTreffer * 100.0f;
    if (ImGui::SliderFloat("Hits##kp", &trf, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerkeTreffer = trf / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::SameLine();
    float mus = e.lautstaerkeMusik * 100.0f;
    if (ImGui::SliderFloat("Music##kp", &mus, 0.0f, 100.0f, "%.0f %%")) {
        e.lautstaerkeMusik = mus / 100.0f;
        ergebnis.geaendert = true;
    }
    ImGui::PopItemWidth();
    ImGui::Spacing();

    // Place listener at origin facing +Z (left = +X, right = -X in world coordinates).
    auto zeileNeuAlt = [&](const char* titel, const char* id, Klang neu, Klang alt, bool hatAlt = true, float pitch = 1.0f) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(titel);
        ImGui::TableNextColumn();
        if (ImGui::Button((std::string("New##n_") + id).c_str(), ImVec2(95.0f, 0.0f))) ton.spiele(neu, nullptr, 1.0f, pitch);
        ImGui::TableNextColumn();
        if (hatAlt) {
            if (ImGui::Button((std::string("Old##a_") + id).c_str(), ImVec2(95.0f, 0.0f))) ton.spiele(alt, nullptr, 1.0f, pitch);
        } else {
            ImGui::TextDisabled("—");
        }
    };

    if (ImGui::BeginTabBar("SoundPreviewTabs")) {
        if (ImGui::BeginTabItem(T("sound_preview.hits_kills_dopamine", "Hits & Kills (Dopamine)"))) {
            if (ImGui::BeginChild("kp_hits", ImVec2(0.0f, -46.0f), false)) {
                if (ImGui::BeginTable("tbl_feedback", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Sound", ImGuiTableColumnFlags_WidthStretch, 2.8f);
                    ImGui::TableSetupColumn("New", ImGuiTableColumnFlags_WidthFixed, 115.0f);
                    ImGui::TableSetupColumn("Previous (Old)", ImGuiTableColumnFlags_WidthFixed, 115.0f);
                    ImGui::TableHeadersRow();
                    zeileNeuAlt("Hitmarker (normal hit)", "hit", Klang::Hitmarker, Klang::AltHitmarker);
                    zeileNeuAlt("Armor hit (vest / helmet)", "armor", Klang::HitmarkerPanzer, Klang::AltHitmarker);
                    zeileNeuAlt("Headshot hit", "head", Klang::Kopfschuss, Klang::AltKopfschuss);
                    zeileNeuAlt("Normal kill", "kill", Klang::Kill, Klang::AltKill);
                    zeileNeuAlt("Headshot kill", "hskill", Klang::KopfschussKill, Klang::AltKopfschussKill);
                    zeileNeuAlt("Streak: Double Kill (2x)", "s2", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(2));
                    zeileNeuAlt("Streak: Triple Kill (3x)", "s3", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(3));
                    zeileNeuAlt("Streak: Quad Kill (4x)", "s4", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(4));
                    zeileNeuAlt("Streak: Rampage (5x)", "s5", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(5));
                    zeileNeuAlt("Streak: Unstoppable (6x+)", "s6", Klang::Serie, Klang::AltSerie, true, serienTonhoehe(6));
                    zeileNeuAlt("Medal", "med", Klang::Medaille, Klang::AltMedaille);
                    zeileNeuAlt("Level-up fanfare", "lvl", Klang::LevelAufstieg, Klang::WelleEnde);
                    zeileNeuAlt("Heartbeat (low health)", "heart", Klang::Herzschlag, Klang::AltHerzschlag);
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.weapons_layered", "Weapons (Layered)"))) {
            if (ImGui::BeginChild("kp_weapons", ImVec2(0.0f, -46.0f), false)) {
                if (ImGui::BeginTable("tbl_weapons", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Weapon", ImGuiTableColumnFlags_WidthStretch, 2.2f);
                    ImGui::TableSetupColumn("New", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableSetupColumn("Old", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableSetupColumn("Extras", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                    ImGui::TableHeadersRow();

                    auto waffenZeile = [&](const char* name, const char* id, Klang neu, Klang alt, bool hatAlt, Klang gedaempft,
                                           bool magTest) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted(name);
                        ImGui::TableNextColumn();
                        if (ImGui::Button((std::string("New##wn_") + id).c_str(), ImVec2(90.0f, 0.0f))) ton.spiele(neu);
                        ImGui::TableNextColumn();
                        if (hatAlt) {
                            if (ImGui::Button((std::string("Old##wa_") + id).c_str(), ImVec2(90.0f, 0.0f))) ton.spiele(alt);
                        } else {
                            ImGui::TextDisabled("(confirmed)");
                        }
                        ImGui::TableNextColumn();
                        if (ImGui::Button((std::string("Suppressed##wd_") + id).c_str())) ton.spiele(gedaempft);
                        if (magTest) {
                            ImGui::SameLine();
                            if (ImGui::Button((std::string("Last round##wm_") + id).c_str())) {
                                ton.spiele(neu);
                                ton.spiele(Klang::MagazinKnapp, nullptr, 0.55f, 1.12f, 0.008f);
                            }
                        }
                    };
                    waffenZeile("M4A1 (Assault Rifle)", "m4", Klang::Schuss, Klang::AltSchuss, true, Klang::SchussGedaempft, true);
                    waffenZeile("MP5 (SMG)", "mp5", Klang::SchussMp, Klang::AltSchussMp, true, Klang::SchussMpGedaempft, true);
                    waffenZeile("Remington 870 (Shotgun)", "rem", Klang::SchussSchrot, Klang::AltSchussSchrot, true,
                                Klang::SchussSchrotGedaempft, false);
                    waffenZeile("Glock 17 (Pistol)", "glock", Klang::SchussPistole, Klang::AltSchussPistole, true,
                                Klang::SchussPistoleGedaempft, true);
                    waffenZeile("L115A3 (Sniper Rifle)", "awm", Klang::SchussSniper, Klang::SchussSniper, false,
                                Klang::SchussSniperGedaempft, false);
                    waffenZeile("M249 (LMG)", "m249", Klang::SchussLmg, Klang::SchussLmg, false, Klang::SchussLmgGedaempft, true);
                    waffenZeile("M32 GL (Grenade Launcher)", "m32", Klang::SchussGranatwerfer, Klang::GranatAbschuss, true,
                                Klang::SchussGranatwerfer, false);
                    waffenZeile("SKS (DMR)", "sks", Klang::SchussDmr, Klang::SchussDmr, false, Klang::SchussDmrGedaempft, true);
                    waffenZeile("AS VAL (Suppressed Assault Rifle)", "asval", Klang::SchussVal, Klang::SchussVal, false,
                                Klang::SchussVal, true);
                    waffenZeile("Desert Eagle (Pistol)", "deagle", Klang::SchussDeagle, Klang::SchussDeagle, false,
                                Klang::SchussDeagleGedaempft, true);
                    waffenZeile(".357 Revolver (Pistol)", "revolver", Klang::SchussRevolver, Klang::SchussRevolver, false,
                                Klang::SchussRevolver, false);
                    waffenZeile("AA-12 (Shotgun)", "aa12", Klang::SchussAa12, Klang::SchussAa12, false,
                                Klang::SchussAa12Gedaempft, true);
                    waffenZeile("P90 (SMG)", "p90", Klang::SchussP90, Klang::SchussP90, false,
                                Klang::SchussP90Gedaempft, true);
                    waffenZeile("KRISS Vector (SMG)", "vector", Klang::SchussVector, Klang::SchussVector, false,
                                Klang::SchussVectorGedaempft, true);
                    waffenZeile("Tactical Crossbow (Special Weapon)", "crossbow", Klang::SchussArmbrust, Klang::SchussArmbrust,
                                false, Klang::SchussArmbrust, false);
                    waffenZeile("RPG-7 (Special Weapon)", "rpg", Klang::SchussRpg, Klang::SchussRpg,
                                false, Klang::SchussRpg, false);
                    ImGui::EndTable();
                }
                ImGui::Spacing();
                ImGui::SeparatorText("Mechanics & Breathing");
                if (ImGui::Button("Rack bolt (charging handle)")) {
                    ton.spiele(Klang::DurchladenZurueck);
                    ton.spiele(Klang::DurchladenVor, nullptr, 1.0f, 1.0f, 0.22f);
                }
                ImGui::SameLine();
                if (ImGui::Button("Low magazine (click only)")) ton.spiele(Klang::MagazinKnapp);
                ImGui::SameLine();
                if (ImGui::Button("Hold breath")) ton.spiele(Klang::AtemEin);
                ImGui::SameLine();
                if (ImGui::Button("Exhale")) ton.spiele(Klang::AtemAus);
                ImGui::Spacing();
                ImGui::SeparatorText("Bomber");
                if (ImGui::Button("Scream (\"AAAAAAAA\")")) ton.spiele(Klang::BomberSchrei);
                ImGui::SameLine();
                if (ImGui::Button("Callout (\"FOR OUR LEADER\")")) ton.spiele(Klang::BomberRuf);
                ImGui::SameLine();
                if (ImGui::Button("Fuse beep")) ton.spiele(Klang::BomberPiep);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.combat_world_new", "Combat & World (New)"))) {
            if (ImGui::BeginChild("kp_world", ImVec2(0.0f, -46.0f), false)) {
                auto gruppe = [](const char* titel) {
                    ImGui::Spacing();
                    ImGui::SeparatorText(titel);
                };
                gruppe("Shell Casings");
                if (ImGui::Button("Brass casing (Rifle)")) ton.spiele(Klang::HuelseMessing, nullptr, 0.9f, 1.0f);
                ImGui::SameLine();
                if (ImGui::Button("Brass casing (9 mm)")) ton.spiele(Klang::HuelseMessing, nullptr, 0.9f, 1.14f);
                ImGui::SameLine();
                if (ImGui::Button("Brass casing (Sniper)")) ton.spiele(Klang::HuelseMessing, nullptr, 0.9f, 0.85f);
                ImGui::SameLine();
                if (ImGui::Button("Shotgun shell")) ton.spiele(Klang::HuelseSchrot, nullptr, 0.9f, 1.0f);

                gruppe("Impacts & Ricochets");
                if (ImGui::Button("Concrete / Stone")) ton.spiele(Klang::Einschlag);
                ImGui::SameLine();
                if (ImGui::Button("Metal (Container)")) ton.spiele(Klang::EinschlagMetall);
                ImGui::SameLine();
                if (ImGui::Button("Wood (Crate)")) ton.spiele(Klang::EinschlagHolz);
                ImGui::SameLine();
                if (ImGui::Button("Ricochet")) ton.spiele(Klang::Querschlaeger);

                gruppe("Combat & Movement");
                if (ImGui::Button("Bullet whizz left")) {
                    const Vec3 p{1.4f, 0.0f, 0.0f};
                    ton.setzeHoerer({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                    ton.spiele(Klang::KugelZisch, &p);
                }
                ImGui::SameLine();
                if (ImGui::Button("Bullet whizz right")) {
                    const Vec3 p{-1.4f, 0.0f, 0.0f};
                    ton.setzeHoerer({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                    ton.spiele(Klang::KugelZisch, &p);
                }
                ImGui::SameLine();
                if (ImGui::Button("Body fall")) ton.spiele(Klang::KoerperFall);
                ImGui::SameLine();
                if (ImGui::Button("Weapon drop")) ton.spiele(Klang::WaffeFall);

                if (ImGui::Button("Cloth rustle (Sprint)")) ton.spiele(Klang::StoffSprint, nullptr, 1.0f);
                ImGui::SameLine();
                if (ImGui::Button("Slide")) ton.spiele(Klang::Rutschen);
                ImGui::SameLine();
                if (ImGui::Button("Menu click")) ton.spiele(Klang::MenueKlick);
                ImGui::SameLine();
                if (ImGui::Button("Menu hover")) ton.spiele(Klang::MenueHover);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.room_reverb_damping", "Room, Reverb & Damping"))) {
            if (ImGui::BeginChild("kp_space", ImVec2(0.0f, -46.0f), false)) {
                ImGui::TextWrapped("Select an environment for reverb, then trigger a shot or explosion:");
                ImGui::Spacing();
                if (ImGui::Button("Open yard (dry, 5 %)")) ergebnis.hallOverride = 0.05f;
                ImGui::SameLine();
                if (ImGui::Button("Container yard (24 %)")) ergebnis.hallOverride = 0.24f;
                ImGui::SameLine();
                if (ImGui::Button("Indoor office (32 %)")) ergebnis.hallOverride = 0.32f;
                ImGui::SameLine();
                if (ImGui::Button("Large hall (50 %)")) ergebnis.hallOverride = 0.50f;
                ImGui::SameLine();
                if (ImGui::Button("Heavy reverb (80 %)")) ergebnis.hallOverride = 0.80f;

                ImGui::Spacing();
                ImGui::SeparatorText("Test sounds in this environment");
                if (ImGui::Button("Player shot (M4A1)")) ton.spiele(Klang::Schuss);
                ImGui::SameLine();
                if (ImGui::Button("Player shot (L115A3)")) ton.spiele(Klang::SchussSniper);
                ImGui::SameLine();
                if (ImGui::Button("Explosion (close)")) ton.spiele(Klang::Explosion);

                ImGui::Spacing();
                ImGui::SeparatorText("Distance & wall occlusion");
                ton.setzeHoerer({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                if (ImGui::Button("Enemy shot (clear, 10 m)")) {
                    const Vec3 p{0.0f, 0.0f, 10.0f};
                    ton.spiele(Klang::GegnerSchuss, &p, 1.0f, 1.0f, 0.0f, false);
                }
                ImGui::SameLine();
                if (ImGui::Button("Enemy shot (behind wall, 10 m)")) {
                    const Vec3 p{0.0f, 0.0f, 10.0f};
                    ton.spiele(Klang::GegnerSchuss, &p, 1.0f, 1.0f, 0.0f, true);
                }
                ImGui::SameLine();
                if (ImGui::Button("Enemy shot (distant, 45 m)")) {
                    const Vec3 p{0.0f, 0.0f, 45.0f};
                    ton.spiele(Klang::GegnerSchuss, &p, 1.0f, 1.0f, 0.0f, false);
                }

                ImGui::Spacing();
                ImGui::SeparatorText("Live meters");
                ImGui::Text("Reverb output (RMS): %.1f dBFS  |  Active reverb mix: %.0f %%", ts.hallRmsDb, ts.hallAnteil * 100.0f);
                ImGui::Text("Peak pre-limiter: %.3f  |  post-limiter: %.3f (limit < 1.000)",
                            ts.spitzeVorBegrenzer, ts.spitzeNachBegrenzer);
                ImGui::Text("Bus loudness (RMS): Effects %.1f dB  |  Hits %.1f dB  |  Music %.1f dB  |  Menu %.1f dB",
                            ts.gruppenRmsDb[0], ts.gruppenRmsDb[1], ts.gruppenRmsDb[2], ts.gruppenRmsDb[3]);
                if (ImGui::SmallButton("Reset meters")) ton.zuruecksetzeMessung();
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.ambience_music_voices_new", "Ambience, Music & Voices (New)"))) {
            if (ImGui::BeginChild("kp_ambience", ImVec2(0.0f, -46.0f), false)) {
                ImGui::SeparatorText("Menu & workbench music (always off in combat)");
                ImGui::TextDisabled("\"Pondering the Cosmos\" (Ruskerdax, CC0) - plays in menus, workbench, lobby and results.");
                if (musikVorschau) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.28f, 1.0f));
                if (ImGui::Button(musikVorschau ? "[Playing] Play menu music" : "Play menu music")) {
                    ergebnis.musikVorschau = 1;
                }
                if (musikVorschau) ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::Button("Stop music")) ergebnis.musikVorschau = 0;

                ImGui::Spacing();
                ImGui::SeparatorText("Short musical stingers (matched to menu music)");
                if (ImGui::Button("Wave cleared (New)")) ton.spiele(Klang::AkzentWelle);
                ImGui::SameLine();
                if (ImGui::Button("Wave cleared (Old)")) ton.spiele(Klang::WelleEnde);
                ImGui::SameLine();
                if (ImGui::Button("Match over (New)")) ton.spiele(Klang::AkzentEnde);

                ImGui::Spacing();
                ImGui::SeparatorText("Ambient soundscape (never silent - smooth crossfade per zone)");
                auto umgKnopf = [&](const char* label, int z) {
                    const bool aktiv = umgebungZone == z;
                    if (aktiv) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.42f, 0.56f, 1.0f));
                    if (ImGui::Button(label)) ergebnis.umgebungOverride = z;
                    if (aktiv) ImGui::PopStyleColor();
                };
                umgKnopf("Open yard (wind + distant hum)", 1);
                ImGui::SameLine();
                umgKnopf("Container yard (industrial)", 2);
                ImGui::SameLine();
                umgKnopf("Large hall (indoor)", 3);
                ImGui::SameLine();
                umgKnopf("Mute (compare)", 0);
                ImGui::TextDisabled("Current mix: Wind %.0f %%  |  Industrial %.0f %%  |  Hall %.0f %%",
                                    ts.umgebungPegel[0] * 100.0f, ts.umgebungPegel[1] * 100.0f, ts.umgebungPegel[2] * 100.0f);

                ImGui::Spacing();
                ImGui::SeparatorText("Enemy radio voices (English) & gear foley");
                ImGui::TextDisabled("Each click plays the next variant (with subtle pitch & helmet variations).");
                if (ImGui::Button("Radio: Contact (7 variants)")) ton.spiele(Klang::GegnerFunkKontakt);
                ImGui::SameLine();
                if (ImGui::Button("Radio: Grenade! (5 variants)")) ton.spiele(Klang::GegnerFunkGranate);
                ImGui::SameLine();
                if (ImGui::Button("Radio: Combat (10 variants)")) ton.spiele(Klang::GegnerFunkKampf);
                if (ImGui::Button("Hit / Pain (8 variants, no radio)")) ton.spiele(Klang::GegnerSchmerz);
                ImGui::SameLine();
                if (ImGui::Button("Gear rattle (3 variants)")) ton.spiele(Klang::GegnerAusruestung);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    if (ImGui::Button(T("sound_preview.back_to_settings_esc", "Back to Settings (Esc)"))) ergebnis.schliessen = true;
    ImGui::End();
    e.begrenze();
    return ergebnis;
}

} // namespace milly
