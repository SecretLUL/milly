#include "client/menu.h"

#include "client/style.h"
#include "client/text.h"
#include "client/audio.h"

#include "client/menu_nav.h"

#include <imgui.h>
#include <imgui_internal.h> // GetHoveredID (hover sound)
#include <raylib.h>
#include <rlImGui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace milly {

void Menu::start(int windowHeight, int fontIndex, int accent) {
    // On small windows (below 1080px height), the menu scales down, but never below 2/3.
    scale_ = std::max(0.67f, static_cast<float>(windowHeight) / 1080.0f);

    rlImGuiBeginInitImGui();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // do not create an ini file for window positions
    // The game toggles the mouse cursor itself.
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    // Bundled font (M5d); if missing, fall back to Windows font, otherwise ImGui's built-in font.
    loadStyleFonts(fontIndex, scale_);
    applyStyle(accent, scale_);
    rlImGuiEndInitImGui();
    ready_ = true;
}

void Menu::updateScale(int windowHeight, int accent) {
    if (!ready_ || windowHeight <= 0) return;
    const float next = std::max(0.67f, static_cast<float>(windowHeight) / 1080.0f);
    if (std::abs(next - scale_) < 0.01f) return;
    scale_ = next;
    applyStyle(accent, scale_);
}

void Menu::setAccent(int accent) {
    if (ready_) applyStyle(accent, scale_);
}

void Menu::shutdown() {
    if (ready_) rlImGuiShutdown();
    ready_ = false;
}

void Menu::begin() {
    uiAlpha_ = 1.0f;
    uiInteractive_ = true;
    if (!ready_) return;
    menuNavBegin(waitingKey_ >= 0);
    rlImGuiBegin();
}

void Menu::setUiAlpha(float alpha, bool interactive) {
    uiAlpha_ = std::clamp(alpha, 0.0f, 1.0f);
    uiInteractive_ = interactive;
}

void Menu::end() {
    if (!ready_) return;
    menuNavEnd();
    // Hover and click sound for all menus in one place: whenever the mouse enters something new that
    // can be clicked, and on every click on it. Do not trigger sounds during pure UI fade-outs.
    if (uiInteractive_) {
        const ImGuiID hovered = ImGui::GetHoveredID();
        if (hovered != 0 && hovered != prevHover_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) sounds_.hover = true;
        if (hovered != 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) sounds_.click = true;
        prevHover_ = hovered;
        if (menuNavMoved()) sounds_.hover = true;
        if (menuNavConfirmed()) sounds_.click = true;
    } else {
        prevHover_ = 0;
    }
    if (uiAlpha_ < 0.999f) {
        const float factor = std::clamp(uiAlpha_, 0.0f, 1.0f);
        auto scaleDrawList = [factor](ImDrawList* dl) {
            if (!dl) return;
            for (ImDrawVert& v : dl->VtxBuffer) {
                const unsigned int a = (v.col >> 24) & 0xFFu;
                const unsigned int newA = static_cast<unsigned int>(std::lround(static_cast<float>(a) * factor));
                v.col = (v.col & 0x00FFFFFFu) | ((newA & 0xFFu) << 24);
            }
        };
        if (ImGuiContext* g = ImGui::GetCurrentContext()) {
            for (ImGuiWindow* w : g->Windows) {
                if (!w || !w->Active || w->Hidden || w->LastFrameActive != g->FrameCount) continue;
                if (w->Name && std::strcmp(w->Name, "Debug (F3)") == 0) continue;
                scaleDrawList(w->DrawList);
            }
        }
        scaleDrawList(ImGui::GetBackgroundDrawList());
        scaleDrawList(ImGui::GetForegroundDrawList());
    }
    uiAlpha_ = 1.0f;
    uiInteractive_ = true;
    rlImGuiEnd();
}

MenuSounds Menu::consumeSounds() {
    const MenuSounds s = sounds_;
    sounds_ = MenuSounds{};
    return s;
}

void Menu::drawDebug(const std::vector<std::string>& lines) {
    if (!ready_) return;
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.65f);
    ImGui::Begin("Debug (F3)", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing);
    for (const std::string& line : lines) ImGui::TextUnformatted(line.c_str());
    ImGui::End();
}

// Workbench has been in client/workbench_menu.cpp since M5d (step 16.3), results in
// client/results_menu.cpp, and progression & stats in client/progress_menu.cpp.

SoundTestResult Menu::drawSoundTest(Audio& audio, Settings& settings, float currentReverb,
                                    int envZone, bool musicPreview) {
    SoundTestResult result;
    if (!ready_) return result;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 size = viewport->Size;
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(size.x * 0.78f, 1180.0f), std::min(size.y * 0.84f, 820.0f)));
    ImGui::Begin(T("sound_preview.milly_sound_test_m5c_old", "Milly - Sound Test (M5c: Old vs. New)"), nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);

    const AudioStatus ts = audio.status();
    ImGui::TextWrapped("%s", T("sound_preview.here_you_can_click_each", "Here you can click each sound individually and compare Old vs. New. Test with headphones; the game is paused."
                               "Test with headphones; the game is paused."));
    ImGui::Spacing();

    // Compact level meter and volume controls
    ImGui::ProgressBar(std::clamp(ts.currentLevel, 0.0f, 1.0f), ImVec2(240.0f, 0.0f),
                       TextFormat("Output %.0f %% (Peak %.2f)", ts.currentLevel * 100.0f, ts.peakPostLimiter));
    ImGui::SameLine();
    ImGui::TextDisabled("Reverb: %.0f %%  |  Limiter: %s (%d engagements)", currentReverb * 100.0f,
                        ts.limiterReady ? "active" : "off", ts.limiterEngagements);

    ImGui::PushItemWidth(135.0f);
    float master = settings.masterVolume * 100.0f;
    if (ImGui::SliderFloat("Master##kp", &master, 0.0f, 100.0f, "%.0f %%")) {
        settings.masterVolume = master / 100.0f;
        result.changed = true;
    }
    ImGui::SameLine();
    float sfx = settings.sfxVolume * 100.0f;
    if (ImGui::SliderFloat("Effects##kp", &sfx, 0.0f, 100.0f, "%.0f %%")) {
        settings.sfxVolume = sfx / 100.0f;
        result.changed = true;
    }
    ImGui::SameLine();
    float hit = settings.hitVolume * 100.0f;
    if (ImGui::SliderFloat("Hits##kp", &hit, 0.0f, 100.0f, "%.0f %%")) {
        settings.hitVolume = hit / 100.0f;
        result.changed = true;
    }
    ImGui::SameLine();
    float music = settings.musicVolume * 100.0f;
    if (ImGui::SliderFloat("Music##kp", &music, 0.0f, 100.0f, "%.0f %%")) {
        settings.musicVolume = music / 100.0f;
        result.changed = true;
    }
    ImGui::PopItemWidth();
    ImGui::Spacing();

    // Place listener at origin facing +Z (left = +X, right = -X in world coordinates).
    auto rowNewOld = [&](const char* title, const char* id, SoundId nextId, SoundId oldId, bool hasOld = true, float pitch = 1.0f) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(title);
        ImGui::TableNextColumn();
        if (ImGui::Button((std::string("New##n_") + id).c_str(), ImVec2(95.0f, 0.0f))) audio.play(nextId, nullptr, 1.0f, pitch);
        ImGui::TableNextColumn();
        if (hasOld) {
            if (ImGui::Button((std::string("Old##a_") + id).c_str(), ImVec2(95.0f, 0.0f))) audio.play(oldId, nullptr, 1.0f, pitch);
        } else {
            ImGui::TextDisabled("—");
        }
    };
    auto rowStreak = [&](const char* title, const char* id, int kills, bool hasOld) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(title);
        ImGui::TableNextColumn();
        if (ImGui::Button((std::string("New##n_") + id).c_str(), ImVec2(95.0f, 0.0f))) {
            audio.play(SoundId::Streak, nullptr, 1.0f, streakPitch(kills));
            const SoundId layer = streakLayerSound(kills);
            if (layer != SoundId::COUNT) audio.play(layer, nullptr, 1.0f, 1.0f);
        }
        ImGui::TableNextColumn();
        if (hasOld) {
            if (ImGui::Button((std::string("Old##a_") + id).c_str(), ImVec2(95.0f, 0.0f))) {
                audio.play(SoundId::LegacyStreak, nullptr, 1.0f, streakPitch(kills));
            }
        } else {
            ImGui::TextDisabled("—");
        }
    };

    if (ImGui::BeginTabBar("SoundPreviewTabs")) {
        if (ImGui::BeginTabItem(T("sound_preview.hits_kills_dopamine", "Hits & Kills (Dopamine)"))) {
            if (ImGui::BeginChild("kp_hits", ImVec2(0.0f, -46.0f), ImGuiChildFlags_NavFlattened)) {
                if (ImGui::BeginTable("tbl_feedback", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Sound", ImGuiTableColumnFlags_WidthStretch, 2.8f);
                    ImGui::TableSetupColumn("New", ImGuiTableColumnFlags_WidthFixed, 115.0f);
                    ImGui::TableSetupColumn("Previous (Old)", ImGuiTableColumnFlags_WidthFixed, 115.0f);
                    ImGui::TableHeadersRow();
                    rowNewOld("Hitmarker (normal hit)", "hit", SoundId::Hitmarker, SoundId::LegacyHitmarker);
                    rowNewOld("Armor hit (vest / helmet)", "armor", SoundId::HitmarkerArmor, SoundId::LegacyHitmarker);
                    rowNewOld("Headshot hit", "head", SoundId::Headshot, SoundId::LegacyHeadshot);
                    rowNewOld("Normal kill", "kill", SoundId::Kill, SoundId::LegacyKill);
                    rowNewOld("Headshot kill", "hskill", SoundId::HeadshotKill, SoundId::LegacyHeadshotKill);
                    rowStreak("Streak: Double Kill (2x)", "s2", 2, true);
                    rowStreak("Streak: Triple Kill (3x)", "s3", 3, true);
                    rowStreak("Streak: Quad Kill (4x)", "s4", 4, true);
                    rowStreak("Streak: Rampage (5x)", "s5", 5, true);
                    rowStreak("Streak: Unstoppable (6x) [Mid Stinger]", "s6", 6, true);
                    rowStreak("Streak: Dominating (7x) [Mid Stinger]", "s7", 7, false);
                    rowStreak("Streak: Mega Kill (8x) [Mid Stinger]", "s8", 8, false);
                    rowStreak("Streak: Ultra Kill (9x) [Mid Stinger]", "s9", 9, false);
                    rowStreak("Streak: Monster Kill (10x) [High Stinger]", "s10", 10, false);
                    rowStreak("Streak: Ludicrous (11x) [High Stinger]", "s11", 11, false);
                    rowStreak("Streak: Godlike (12x) [High Stinger]", "s12", 12, false);
                    rowStreak("Streak: Beyond Godlike (13x) [High Stinger]", "s13", 13, false);
                    rowStreak("Streak: Extinction (15x) [Mythic Stinger]", "s15", 15, false);
                    rowStreak("Streak: Apocalypse (20x) [Mythic Stinger]", "s20", 20, false);
                    rowStreak("Streak: Ascended (25x+) [Mythic Stinger]", "s25", 25, false);
                    rowNewOld("Medal", "med", SoundId::Medal, SoundId::LegacyMedal);
                    rowNewOld("Level-up fanfare", "lvl", SoundId::LevelUp, SoundId::WaveEnd);
                    rowNewOld("Heartbeat (low health)", "heart", SoundId::Heartbeat, SoundId::LegacyHeartbeat);
                    ImGui::EndTable();
                }
                ImGui::Spacing();
                ImGui::SeparatorText("Kill-Streak Layers & Multi-Kill Rollup");
                if (ImGui::Button("Mid Stinger (6-9x)")) audio.play(SoundId::StreakTierMid);
                ImGui::SameLine();
                if (ImGui::Button("High Stinger (10-14x)")) audio.play(SoundId::StreakTierHigh);
                ImGui::SameLine();
                if (ImGui::Button("Mythic Stinger (15x+)")) audio.play(SoundId::StreakTierMythic);
                ImGui::SameLine();
                if (ImGui::Button("Rollup (2x -> 10x)")) {
                    audio.play(SoundId::Streak, nullptr, 0.82f, streakPitch(2), 0.0f);
                    audio.play(SoundId::Streak, nullptr, 0.91f, streakPitch(6), 0.048f);
                    audio.play(SoundId::Streak, nullptr, 1.0f, streakPitch(10), 0.096f);
                    audio.play(SoundId::StreakTierHigh, nullptr, 1.0f, 1.0f, 0.096f);
                }
                ImGui::SameLine();
                if (ImGui::Button("New Record Chime")) {
                    audio.play(SoundId::Streak, nullptr, 1.0f, streakPitch(12), 0.0f);
                    audio.play(SoundId::StreakTierHigh, nullptr, 1.0f, 1.0f, 0.0f);
                    audio.play(SoundId::Medal, nullptr, 0.85f, 1.33f, 0.110f);
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.weapons_layered", "Weapons (Layered)"))) {
            if (ImGui::BeginChild("kp_weapons", ImVec2(0.0f, -46.0f), ImGuiChildFlags_NavFlattened)) {
                if (ImGui::BeginTable("tbl_weapons", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Weapon", ImGuiTableColumnFlags_WidthStretch, 2.2f);
                    ImGui::TableSetupColumn("New", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableSetupColumn("Old", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableSetupColumn("Extras", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                    ImGui::TableHeadersRow();

                    auto weaponRow = [&](const char* name, const char* id, SoundId nextId, SoundId oldId, bool hasOld, SoundId suppressedId,
                                         bool magTest) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted(name);
                        ImGui::TableNextColumn();
                        if (ImGui::Button((std::string("New##wn_") + id).c_str(), ImVec2(90.0f, 0.0f))) audio.play(nextId);
                        ImGui::TableNextColumn();
                        if (hasOld) {
                            if (ImGui::Button((std::string("Old##wa_") + id).c_str(), ImVec2(90.0f, 0.0f))) audio.play(oldId);
                        } else {
                            ImGui::TextDisabled("(confirmed)");
                        }
                        ImGui::TableNextColumn();
                        if (ImGui::Button((std::string("Suppressed##wd_") + id).c_str())) audio.play(suppressedId);
                        if (magTest) {
                            ImGui::SameLine();
                            if (ImGui::Button((std::string("Last round##wm_") + id).c_str())) {
                                audio.play(nextId);
                                audio.play(SoundId::MagLow, nullptr, 0.55f, 1.12f, 0.008f);
                            }
                        }
                    };
                    weaponRow("M4A1 (Assault Rifle)", "m4", SoundId::Shot, SoundId::LegacyShot, true, SoundId::ShotSuppressed, true);
                    weaponRow("MP5 (SMG)", "mp5", SoundId::ShotSmg, SoundId::LegacyShotSmg, true, SoundId::ShotSmgSuppressed, true);
                    weaponRow("Remington 870 (Shotgun)", "rem", SoundId::ShotShotgun, SoundId::LegacyShotShotgun, true,
                              SoundId::ShotShotgunSuppressed, false);
                    weaponRow("Glock 17 (Pistol)", "glock", SoundId::ShotPistol, SoundId::LegacyShotPistol, true,
                              SoundId::ShotPistolSuppressed, true);
                    weaponRow("L115A3 (Sniper Rifle)", "awm", SoundId::ShotSniper, SoundId::ShotSniper, false,
                              SoundId::ShotSniperSuppressed, false);
                    weaponRow("M249 (LMG)", "m249", SoundId::ShotLmg, SoundId::ShotLmg, false, SoundId::ShotLmgSuppressed, true);
                    weaponRow("M32 GL (Grenade Launcher)", "m32", SoundId::ShotGrenadeLauncher, SoundId::GrenadeLaunch, true,
                              SoundId::ShotGrenadeLauncher, false);
                    weaponRow("SKS (DMR)", "sks", SoundId::ShotDmr, SoundId::ShotDmr, false, SoundId::ShotDmrSuppressed, true);
                    weaponRow("AS VAL (Suppressed Assault Rifle)", "asval", SoundId::ShotVal, SoundId::ShotVal, false,
                              SoundId::ShotVal, true);
                    weaponRow("Desert Eagle (Pistol)", "deagle", SoundId::ShotDeagle, SoundId::ShotDeagle, false,
                              SoundId::ShotDeagleSuppressed, true);
                    weaponRow("Colt Python (Pistol)", "revolver", SoundId::ShotRevolver, SoundId::ShotRevolver, false,
                              SoundId::ShotRevolver, false);
                    weaponRow("AA-12 (Shotgun)", "aa12", SoundId::ShotAa12, SoundId::ShotAa12, false,
                              SoundId::ShotAa12Suppressed, true);
                    weaponRow("P90 (SMG)", "p90", SoundId::ShotP90, SoundId::ShotP90, false,
                              SoundId::ShotP90Suppressed, true);
                    weaponRow("KRISS Vector (SMG)", "vector", SoundId::ShotVector, SoundId::ShotVector, false,
                              SoundId::ShotVectorSuppressed, true);
                    weaponRow("Tactical Crossbow (Special Weapon)", "crossbow", SoundId::ShotCrossbow, SoundId::ShotCrossbow,
                              false, SoundId::ShotCrossbow, false);
                    weaponRow("RPG-7 (Special Weapon)", "rpg", SoundId::ShotRpg, SoundId::ShotRpg,
                              false, SoundId::ShotRpg, false);
                    ImGui::EndTable();
                }
                ImGui::Spacing();
                ImGui::SeparatorText("Mechanics & Breathing");
                if (ImGui::Button("Rack bolt (charging handle)")) {
                    audio.play(SoundId::RackBack);
                    audio.play(SoundId::RackForward, nullptr, 1.0f, 1.0f, 0.22f);
                }
                ImGui::SameLine();
                if (ImGui::Button("Low magazine (click only)")) audio.play(SoundId::MagLow);
                ImGui::SameLine();
                if (ImGui::Button("Hold breath")) audio.play(SoundId::BreatheIn);
                ImGui::SameLine();
                if (ImGui::Button("Exhale")) audio.play(SoundId::BreatheOut);
                ImGui::Spacing();
                ImGui::SeparatorText("Bomber");
                if (ImGui::Button("Scream (\"AAAAAAAA\")")) audio.play(SoundId::BomberScream);
                ImGui::SameLine();
                if (ImGui::Button("Callout (\"FOR OUR LEADER\")")) audio.play(SoundId::BomberCall);
                ImGui::SameLine();
                if (ImGui::Button("Fuse beep")) audio.play(SoundId::BomberBeep);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.combat_world_new", "Combat & World (New)"))) {
            if (ImGui::BeginChild("kp_world", ImVec2(0.0f, -46.0f), ImGuiChildFlags_NavFlattened)) {
                auto group = [](const char* title) {
                    ImGui::Spacing();
                    ImGui::SeparatorText(title);
                };
                group("Shell Casings");
                if (ImGui::Button("Brass casing (Rifle)")) audio.play(SoundId::CasingBrass, nullptr, 0.9f, 1.0f);
                ImGui::SameLine();
                if (ImGui::Button("Brass casing (9 mm)")) audio.play(SoundId::CasingBrass, nullptr, 0.9f, 1.14f);
                ImGui::SameLine();
                if (ImGui::Button("Brass casing (Sniper)")) audio.play(SoundId::CasingBrass, nullptr, 0.9f, 0.85f);
                ImGui::SameLine();
                if (ImGui::Button("Shotgun shell")) audio.play(SoundId::CasingShotgun, nullptr, 0.9f, 1.0f);

                group("Impacts & Ricochets");
                if (ImGui::Button("Concrete / Stone")) audio.play(SoundId::Impact);
                ImGui::SameLine();
                if (ImGui::Button("Metal (Container)")) audio.play(SoundId::ImpactMetal);
                ImGui::SameLine();
                if (ImGui::Button("Wood (Crate)")) audio.play(SoundId::ImpactWood);
                ImGui::SameLine();
                if (ImGui::Button("Ricochet")) audio.play(SoundId::Ricochet);

                group("Combat & Movement");
                if (ImGui::Button("Bullet whizz left")) {
                    const Vec3 p{1.4f, 0.0f, 0.0f};
                    audio.setListener({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                    audio.play(SoundId::BulletWhizz, &p);
                }
                ImGui::SameLine();
                if (ImGui::Button("Bullet whizz right")) {
                    const Vec3 p{-1.4f, 0.0f, 0.0f};
                    audio.setListener({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                    audio.play(SoundId::BulletWhizz, &p);
                }
                ImGui::SameLine();
                if (ImGui::Button("Body fall")) audio.play(SoundId::BodyFall);
                ImGui::SameLine();
                if (ImGui::Button("Weapon drop")) audio.play(SoundId::WeaponDrop);

                if (ImGui::Button("Cloth rustle (Sprint)")) audio.play(SoundId::ClothSprint, nullptr, 1.0f);
                ImGui::SameLine();
                if (ImGui::Button("Slide")) audio.play(SoundId::Slide);
                ImGui::SameLine();
                if (ImGui::Button("Menu click")) audio.play(SoundId::MenuClick);
                ImGui::SameLine();
                if (ImGui::Button("Menu hover")) audio.play(SoundId::MenuHover);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.room_reverb_damping", "Room, Reverb & Damping"))) {
            if (ImGui::BeginChild("kp_space", ImVec2(0.0f, -46.0f), ImGuiChildFlags_NavFlattened)) {
                ImGui::TextWrapped("Select an environment for reverb, then trigger a shot or explosion:");
                ImGui::Spacing();
                if (ImGui::Button("Open yard (dry, 5 %)")) result.reverbOverride = 0.05f;
                ImGui::SameLine();
                if (ImGui::Button("Container yard (24 %)")) result.reverbOverride = 0.24f;
                ImGui::SameLine();
                if (ImGui::Button("Indoor office (32 %)")) result.reverbOverride = 0.32f;
                ImGui::SameLine();
                if (ImGui::Button("Large hall (50 %)")) result.reverbOverride = 0.50f;
                ImGui::SameLine();
                if (ImGui::Button("Heavy reverb (80 %)")) result.reverbOverride = 0.80f;

                ImGui::Spacing();
                ImGui::SeparatorText("Test sounds in this environment");
                if (ImGui::Button("Player shot (M4A1)")) audio.play(SoundId::Shot);
                ImGui::SameLine();
                if (ImGui::Button("Player shot (L115A3)")) audio.play(SoundId::ShotSniper);
                ImGui::SameLine();
                if (ImGui::Button("Explosion (close)")) audio.play(SoundId::Explosion);

                ImGui::Spacing();
                ImGui::SeparatorText("Distance & wall occlusion");
                audio.setListener({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
                if (ImGui::Button("Enemy shot (clear, 10 m)")) {
                    const Vec3 p{0.0f, 0.0f, 10.0f};
                    audio.play(SoundId::EnemyShot, &p, 1.0f, 1.0f, 0.0f, false);
                }
                ImGui::SameLine();
                if (ImGui::Button("Enemy shot (behind wall, 10 m)")) {
                    const Vec3 p{0.0f, 0.0f, 10.0f};
                    audio.play(SoundId::EnemyShot, &p, 1.0f, 1.0f, 0.0f, true);
                }
                ImGui::SameLine();
                if (ImGui::Button("Enemy shot (distant, 45 m)")) {
                    const Vec3 p{0.0f, 0.0f, 45.0f};
                    audio.play(SoundId::EnemyShot, &p, 1.0f, 1.0f, 0.0f, false);
                }

                ImGui::Spacing();
                ImGui::SeparatorText("Live meters");
                ImGui::Text("Reverb output (RMS): %.1f dBFS  |  Active reverb mix: %.0f %%", ts.reverbRmsDb, ts.reverbAmount * 100.0f);
                ImGui::Text("Peak pre-limiter: %.3f  |  post-limiter: %.3f (limit < 1.000)",
                            ts.peakPreLimiter, ts.peakPostLimiter);
                ImGui::Text("Bus loudness (RMS): Effects %.1f dB  |  Hits %.1f dB  |  Music %.1f dB  |  Menu %.1f dB",
                            ts.groupRmsDb[0], ts.groupRmsDb[1], ts.groupRmsDb[2], ts.groupRmsDb[3]);
                if (ImGui::SmallButton("Reset meters")) audio.resetMeters();
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(T("sound_preview.ambience_music_voices_new", "Ambience, Music & Voices (New)"))) {
            if (ImGui::BeginChild("kp_ambience", ImVec2(0.0f, -46.0f), ImGuiChildFlags_NavFlattened)) {
                ImGui::SeparatorText("Menu & workbench music (always off in combat)");
                ImGui::TextDisabled("\"Pondering the Cosmos\" (Ruskerdax, CC0) - plays in menus, workbench, lobby and results.");
                if (musicPreview) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.28f, 1.0f));
                if (ImGui::Button(musicPreview ? "[Playing] Play menu music" : "Play menu music")) {
                    result.musicPreview = 1;
                }
                if (musicPreview) ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::Button("Stop music")) result.musicPreview = 0;

                ImGui::Spacing();
                ImGui::SeparatorText("Short musical stingers (matched to menu music)");
                if (ImGui::Button("Wave cleared (New)")) audio.play(SoundId::StingerWave);
                ImGui::SameLine();
                if (ImGui::Button("Wave cleared (Old)")) audio.play(SoundId::WaveEnd);
                ImGui::SameLine();
                if (ImGui::Button("Match over (New)")) audio.play(SoundId::StingerEnd);

                ImGui::Spacing();
                ImGui::SeparatorText("Ambient soundscape (never silent - smooth crossfade per zone)");
                auto envButton = [&](const char* label, int z) {
                    const bool active = envZone == z;
                    if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.42f, 0.56f, 1.0f));
                    if (ImGui::Button(label)) result.ambientOverride = z;
                    if (active) ImGui::PopStyleColor();
                };
                envButton("Open yard (wind + distant hum)", 1);
                ImGui::SameLine();
                envButton("Container yard (industrial)", 2);
                ImGui::SameLine();
                envButton("Large hall (indoor)", 3);
                ImGui::SameLine();
                envButton("Mute (compare)", 0);
                ImGui::TextDisabled("Current mix: Wind %.0f %%  |  Industrial %.0f %%  |  Hall %.0f %%",
                                    ts.ambientLevels[0] * 100.0f, ts.ambientLevels[1] * 100.0f, ts.ambientLevels[2] * 100.0f);

                ImGui::Spacing();
                ImGui::SeparatorText("Enemy radio voices (English) & gear foley");
                ImGui::TextDisabled("Each click plays the next variant (with subtle pitch & helmet variations).");
                if (ImGui::Button("Radio: Contact (7 variants)")) audio.play(SoundId::EnemyRadioContact);
                ImGui::SameLine();
                if (ImGui::Button("Radio: Grenade! (5 variants)")) audio.play(SoundId::EnemyRadioGrenade);
                ImGui::SameLine();
                if (ImGui::Button("Radio: Combat (10 variants)")) audio.play(SoundId::EnemyRadioCombat);
                if (ImGui::Button("Hit / Pain (8 variants, no radio)")) audio.play(SoundId::EnemyPain);
                ImGui::SameLine();
                if (ImGui::Button("Gear rattle (3 variants)")) audio.play(SoundId::EnemyGear);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    if (ImGui::Button(T("sound_preview.back_to_settings_esc", "Back to Settings (Esc)"))) result.close = true;
    ImGui::End();
    settings.clamp();
    return result;
}

} // namespace milly
