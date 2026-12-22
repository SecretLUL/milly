// Frame rendering pipeline: prepare the scene for a single pass —
// build scene (game, workbench, check bench, menu scene), append effects and test shapes,
// and draw the HUD overlay (debug lines, messages, toasts, notifications).
#include "client/main_internal.h"

#include "client/coop_client.h"
#include "client/effects.h"
#include "client/hud.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/scene_extras.h"
#include "client/settings.h"
#include "client/shop_overlay.h"
#include "client/style.h"
#include "client/text.h"
#include "core/build.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace milly::main_internal {

namespace {

void syncWorkbenchStage(WorkbenchView& view, WorkbenchPage page, bool instant, float dt) {
    WorkbenchStageMode target = WorkbenchStageMode::Loadout;
    switch (page) {
    case WorkbenchPage::Loadout: target = WorkbenchStageMode::Loadout; break;
    case WorkbenchPage::WeaponSwitcher: target = WorkbenchStageMode::Switcher; break;
    case WorkbenchPage::Modify: target = WorkbenchStageMode::Modify; break;
    case WorkbenchPage::Skins: target = WorkbenchStageMode::Skins; break;
    }
    if (view.stageMode != target) setWorkbenchStageMode(view, target, instant);
    updateWorkbenchStage(view, dt, instant);
}

} // namespace

// Build the scene for this frame: weapon check bench, weapon shape, workbench, menu scene, or the game.
void buildFrameScene(AppState& a, FrameContext& f) {
    if (a.wb.open && a.o.testWeaponBench) {
        // Weapon check bench: 8 calibrated views with neutral studio lighting (incl. studio hands view).
        const WeaponCheckMeta m = buildWeaponCheckFrame(*a.values, a.wb.loadout.buildOf(a.wb.weapon), a.wb.weapon,
                                                        a.test.benchStep, a.aspectRatio, a.frame, &f.workbenchLight);
        f.hasWorkbenchLight = true;
        if (a.test.benchStep == 0) a.test.benchMetaLeft = m;
    } else if (a.wb.open && a.o.testWeaponShape != 0) {
        // Template for weapon icons: bare weapon side view only (tools\icons_from_model.py).
        buildWeaponShapeFrame(*a.values, a.wb.weapon, a.frame, a.o.testWeaponShape == 1);
    } else if (a.wb.open) {
        // Sync workbench stage mode and show preview weapon/part live.
        const bool instantStage = (a.test.menuTest && a.o.testImage != "flyby") || a.test.flowTest || a.o.testWorkbench;
        syncWorkbenchStage(a.wb.view, a.menu->workbenchPage(), instantStage, f.uiDt);
        if (a.menu->workbenchPage() != a.wb.prevPage) {
            a.wb.prevPage = a.menu->workbenchPage();
            if (!instantStage) a.wb.uiAlpha = 0.0f;
        }
        if (instantStage) a.wb.uiAlpha = 1.0f;
        else if (a.wb.uiAlpha < 1.0f) a.wb.uiAlpha = std::min(1.0f, a.wb.uiAlpha + f.uiDt / UI_FADE_DURATION);
        const WeaponClass showClass = a.wb.previewWeaponActive ? a.wb.previewWeapon : a.wb.weapon;
        a.wb.returnWeapon = showClass;
        Build showBuild = a.wb.loadout.buildOf(showClass);
        if (!a.wb.previewWeaponActive && a.wb.previewActive && a.wb.previewSlot >= 0 && a.wb.previewSlot < SLOT_COUNT) {
            showBuild.in(static_cast<Slot>(a.wb.previewSlot)) = a.wb.previewPart;
            sanitize(showBuild, *a.values, showClass);
        }
        buildWorkbenchFrame(*a.values, showBuild, a.wb.view, a.frame, showClass, &f.workbenchLight,
                            a.wb.imageOnly ? nullptr : &a.wb.loadout);
        f.hasWorkbenchLight = true;
    } else if (f.menuScene) {
        MenuView view = MenuView::Table;
        if (f.lobbyPhase) view = MenuView::Lobby;
        else if (a.ui.workbenchAfterGlide >= 0) view = MenuView::Workbench;
        else if (a.ui.profileOpen) view = MenuView::Profile;
        else if (a.menu->mainMenuPage() >= 1 || f.coopOverlay) view = MenuView::Gate;
        // Tactical table (Main Menu <-> Loadout): snappy ~0.35 s; direct exit from Modify/Skins/Switcher: ~0.42 s.
        const bool workbenchGlide = (view == MenuView::Workbench) ||
                                    (a.ui.menuCamera.target() == MenuView::Workbench && view != MenuView::Workbench);
        const float glideDuration = workbenchGlide ? (workbenchTableRatio(a.wb.view) > 0.5f ? 0.35f : 0.42f) : 0.75f;
        a.ui.menuCamera.moveTo(view, glideDuration);
        // Cap at 50 ms per frame so the glide doesn't jump after a stall or test screenshot save.
        a.ui.menuCamera.step(f.uiDt);
        MenuSceneData md;
        md.world = a.world.get();
        md.state = &a.frameState;
        md.settings = &a.settings;
        md.values = a.values.get();
        md.loadout = a.ui.workbenchAfterGlide >= 0 ? &a.wb.loadout : &a.playerLoadout;
        md.aspectRatio = a.aspectRatio;
        md.time = f.runtime;
        md.workbenchView = a.wb.view;
        md.workbenchWeapon = a.ui.workbenchAfterGlide >= 0 ? a.wb.weapon : a.wb.returnWeapon;
        // Player profile: own figure in front of the gate, with the selected (or previewed) appearance.
        md.profileFigure = a.ui.profileOpen;
        md.profileAppearance = a.menu->profilePreview(a.buildStore.appearance);
        md.profileYaw = a.ui.profileYaw;
        md.profileClose = a.ui.profileOpen && a.menu->profileTab() >= 2; // Skin and accessories: closer to the figure
        if (f.lobbyPhase) {
            const bool testPvpLobby =
                a.test.menuTest && (a.o.testImage == "pvp_lobby" || a.o.testImage == "pvp_lobby_wait");
            md.lobbyPvp = a.coop->isPvp1v1() || testPvpLobby;
            if (testPvpLobby) {
                md.lobby[0].occupied = true;
                md.lobby[0].loadout = effectiveLoadout(a.playerLoadout, *a.values, nullptr);
                md.lobby[0].loadout.primary = WeaponClass::AssaultRifle;
                md.lobby[0].appearance = a.buildStore.appearance;
                if (a.o.testImage == "pvp_lobby") {
                    md.lobby[1].occupied = true;
                    md.lobby[1].loadout = md.lobby[0].loadout;
                    md.lobby[1].loadout.primary = WeaponClass::Vector;
                    md.lobby[1].appearance = Appearance{};
                    for (const ProfileItemValues& pi : a.values->progress.profileItems) {
                        if (pi.kind == ProfileKind::Skin && !pi.id.empty()) {
                            md.lobby[1].appearance.skin = pi.id;
                            break;
                        }
                    }
                }
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    const std::size_t i = static_cast<std::size_t>(p);
                    const LobbyPlayerInfo& info = a.coop->lobby().players[i];
                    md.lobby[i].occupied = info.occupied;
                    if (!info.occupied) continue;
                    if (a.ui.lobbyLoadoutText[i] != info.loadoutText || info.loadoutText.empty()) {
                        a.ui.lobbyLoadoutText[i] = info.loadoutText;
                        a.ui.lobbyLoadout[i] = loadoutFromText(info.loadoutText);
                        sanitize(a.ui.lobbyLoadout[i], *a.values);
                    }
                    md.lobby[i].loadout = a.ui.lobbyLoadout[i];
                    md.lobby[i].appearance = appearanceFromNet(*a.values, info.appearance); // Player profile: skin and accessories
                }
            }
        }
        buildMenuFrame(md, a.ui.menuCamera, a.frame, &a.ui.menuLight);
        // Smooth 0.15 s fade-out of main menu (going in) or workbench (coming back).
        if (a.ui.mainMenuFadingOut) {
            a.ui.mainMenuUiAlpha = std::max(0.0f, a.ui.mainMenuUiAlpha - f.uiDt / UI_FADE_DURATION);
            if (a.ui.mainMenuUiAlpha <= 0.001f) {
                a.ui.mainMenuUiAlpha = 0.0f;
                a.ui.mainMenuFadingOut = false;
            }
        }
        if (a.wb.fadingOut) {
            a.wb.uiAlpha = std::max(0.0f, a.wb.uiAlpha - f.uiDt / UI_FADE_DURATION);
            if (a.wb.uiAlpha <= 0.001f) {
                a.wb.uiAlpha = 0.0f;
                a.wb.fadingOut = false;
            }
        }
        // Camera arrived at the workbench: open it now (always on the Loadout start page).
        if (a.ui.workbenchAfterGlide >= 0 && a.ui.menuCamera.arrived()) {
            a.wb.open = true;
            a.menu->openWorkbenchFresh();
            a.wb.prevPage = WorkbenchPage::Loadout;
            a.ui.workbenchAfterGlide = -1;
            a.ui.mainMenuFadingOut = false;
            a.ui.mainMenuUiAlpha = 0.0f;
            a.wb.fadingOut = false;
            a.wb.uiAlpha = (a.test.menuTest && a.o.testImage != "flyby") ? 1.0f : 0.0f;
            a.log.line("Workbench opened (from main menu)");
        }
    } else {
        buildSceneFrame(*a.world, a.frameState, a.settings, a.aspectRatio, f.look, a.frame);
    }
}

// Append effects (impacts, particles, shake, kick) and test shapes to the scene frame.
void appendFrameExtras(AppState& a, const FrameContext& f, const HudExtras& hudExtras) {
    const WorldState& state = a.frameState;
    if (a.isGame && !a.wb.open && !f.menuScene && !a.o.testNoEffects) {
        const std::size_t beforeEffects = a.frame.world.size();
        const float spectatorAdsRatio =
            (a.online.spectatorFirstPerson && f.spectatorTargetPtr)
                ? ((state.game.spectator.active && state.game.spectator.slot == f.spectatorTargetPtr->slot)
                       ? state.game.spectator.player.adsRatio
                       : f.spectatorTargetPtr->adsRatio)
                : 0.0f;
        const PlayerState& ownPs = state.game.player;
        const bool ownNoOptic = ownPs.knifeEquipped || ownPs.mortarAiming || ownPs.ksAirstrike.napalmAiming ||
                                ownPs.ksAirstrike.a10Aiming || ownPs.ksJuggernaut.suitActive ||
                                ownPs.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
        const bool spectatorNoOptic =
            (a.online.spectatorFirstPerson && f.spectatorTargetPtr) &&
            ((state.game.spectator.active && state.game.spectator.slot == f.spectatorTargetPtr->slot)
                 ? (state.game.spectator.player.knifeEquipped || state.game.spectator.player.mortarAiming ||
                    state.game.spectator.player.ksAirstrike.napalmAiming ||
                    state.game.spectator.player.ksAirstrike.a10Aiming ||
                    state.game.spectator.player.ksJuggernaut.suitActive ||
                    state.game.spectator.player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun)
                 : (f.spectatorTargetPtr->knifeEquipped || (f.spectatorTargetPtr->ksJuggernautBits & 1u) != 0u));
        // No flying casings when looking through a scope (including 1st-person spectator).
        const bool throughOptic =
            (a.world->weapon() && !ownNoOptic && opticImageRatio(*a.world->weapon(), ownPs.adsRatio) >= 0.6f) ||
            (a.online.spectatorFirstPerson && hudExtras.hasSpectatorWeapon && !spectatorNoOptic &&
             opticImageRatio(hudExtras.spectatorWeapon, spectatorAdsRatio) >= 0.6f);
        a.effects->draw(f.visualTime, a.frame.world, !throughOptic);
        a.stats.effectBoxesInFrame = static_cast<int>(a.frame.world.size() - beforeEffects);
        a.frame.effects.shadowlessCount += a.stats.effectBoxesInFrame;
        // Fire, smoke, dust, and scorch marks as soft particles.
        // Also hide barrel smoke while aiming normally so it never floats in front of the sight.
        const std::size_t beforeSoft = a.frame.soft.size();
        a.effects->drawSoft(f.visualTime, a.frame.soft,
                            throughOptic || state.game.player.adsRatio > 0.35f || spectatorAdsRatio > 0.35f,
                            a.frame.effects.thermal);
        a.stats.effectSoftInFrame = static_cast<int>(a.frame.soft.size() - beforeSoft);
        // Brief light flashes from muzzle flash and explosions.
        a.effects->lights(f.visualTime, a.frame.effects, a.frame.camera.eye);
        // Camera shake after explosions: visual only, does not move aim. Smaller through a scope
        // (proportional to FOV) so the image doesn't jump. Disabled for free test camera.
        if (!a.o.testCamera) {
            float sy = 0.0f, sp = 0.0f, sr = 0.0f;
            a.effects->shake(f.visualTime, &sy, &sp, &sr);
            const float normal = verticalFov(a.settings.fov, a.aspectRatio);
            const float factor =
                a.settings.cameraShake * std::min(a.frame.camera.fovDeg / std::max(normal, 1.0f), 1.0f);
            a.frame.camera.yaw += sy * factor;
            a.frame.camera.pitch += sp * factor;
            a.frame.camera.roll += sr * factor;
            a.stats.lastShake[0] = sy * factor;
            a.stats.lastShake[1] = sp * factor;
            a.stats.lastShake[2] = sr * factor;
            // Camera kick (headshot kill, taking damage): roll and FOV pulse only; center stays on target.
            float kr = 0.0f, sf = 1.0f;
            a.effects->kick(f.visualTime, &kr, &sf);
            a.frame.camera.roll += kr * factor;
            a.frame.camera.fovDeg *= 1.0f + (sf - 1.0f) * a.settings.cameraShake;
            a.stats.lastShake[3] = kr * factor;
            a.stats.lastShake[4] = (sf - 1.0f) * a.settings.cameraShake;
        }
    }
    if (a.o.testShapes && !a.wb.open) {
        // Place all six primitive shapes (box, cylinder, wedge, chamfered box, cone, frustum) 5.8 m in front of camera.
        const Vec3 forward = lookDirection(a.frame.camera.yaw, 0.0f);
        const Vec3 right{-std::cos(a.frame.camera.yaw), 0.0f, std::sin(a.frame.camera.yaw)};
        const Vec3 center = {a.frame.camera.eye.x + forward.x * 5.8f, 0.0f, a.frame.camera.eye.z + forward.z * 5.8f};
        const Shape shapeList[6] = {Shape::Box, Shape::Cylinder, Shape::Wedge, Shape::Bevel, Shape::Cone, Shape::Frustum};
        const unsigned int colorList[6] = {0x9C9FA3, 0xC43B2E, 0x3E6A8C, 0xD2A03B, 0x4E9A5A, 0x9C55A8};
        const float xOffsets[6] = {-3.0f, -1.8f, -0.6f, 0.6f, 1.8f, 3.0f};
        const std::size_t insertPos =
            a.frame.world.size() - static_cast<std::size_t>(std::clamp(a.frame.effects.shadowlessCount, 0, static_cast<int>(a.frame.world.size())));
        std::vector<Instance> demo;
        for (int k = 0; k < 6; ++k) {
            const Vec3 p = center + right * xOffsets[k] + Vec3{0.0f, 0.65f, 0.0f};
            const Mat4 pose = translation(p) * rotationY(a.frame.camera.yaw + 0.45f) * scaling({0.95f, 1.3f, 0.95f});
            demo.push_back(makeInstance(pose, colorList[k], InstanceKind::Normal, shapeList[k]));
        }
        // Small glowing cylinder (torch/lamp) between wedge and chamfer for bloom verification.
        const Vec3 lightPos = center + right * 1.5f + Vec3{0.0f, 1.55f, 0.0f};
        demo.push_back(makeInstance(translation(lightPos) * scaling({0.22f, 0.22f, 0.22f}), 0xFFE6A0,
                                    InstanceKind::Emissive, Shape::Cylinder));
        a.frame.world.insert(a.frame.world.begin() + static_cast<std::ptrdiff_t>(insertPos), demo.begin(), demo.end());
        if (a.frame.effects.lightCount < MAX_LIGHTS) {
            PointLight l;
            l.pos = lightPos;
            l.color[0] = 3.2f;
            l.color[1] = 2.0f;
            l.color[2] = 0.75f;
            l.radius = 7.0f;
            a.frame.effects.lights[a.frame.effects.lightCount++] = l;
        }
    }
}

// Draw HUD overlay over the 3D image: debug lines, top-center message, toasts, and bottom-right notification.
void drawHudOverlay(AppState& a, const FrameContext& f, const HudExtras& hudExtras) {
    Hud& hud = *a.hud;
    const Renderer& renderer = *a.renderer;
    const WorldState& state = a.frameState;
    const float lineH = hud.lineHeight();
    const float margin = 1.6f * lineH;
    float y = margin;
    float messageTop = 2.5f * lineH; // where top-center messages start
    auto line = [&](const std::string& content, Color color) {
        hud.text(content, margin, y, lineH, color);
        y += lineH * 1.3f;
    };

    if (a.wb.open || a.o.testNoHud || f.coopOverlay || a.ui.inMainMenu) {
        // In the workbench and co-op lobby, overlays are drawn inside the menu (above the image).
    } else if (a.isGame && !a.o.testCamera) {
        const double gameTime = static_cast<double>(a.world->state().tick) * TICK_DURATION;
        const int weaponCount = std::max(state.game.weaponCount, 1);
        const std::string other = Tw(a.world->game()->weaponAtSlot((state.game.activeWeapon + 1) % weaponCount).name);
        if (a.ui.resultsOpen) {
            // While results are open, hide the in-game HUD behind them and darken the round image.
            DrawRectangle(0, 0, renderer.width(), renderer.height(), Color{8, 10, 14, 165});
        } else {
            hud.drawGame(state.game, *a.world->weapon(), a.frame.camera, renderer.width(), renderer.height(),
                         gameTime, *a.scene == Scene::Range, other, hudExtras);
            // Push top-center messages below the wave banner so texts don't overlap.
            if (hud.topOccupiedUntil() > 0.0f) messageTop = std::max(messageTop, hud.topOccupiedUntil() + 0.7f * lineH);
        }
    } else {
        line(TextFormat("Milly  |  Scene: %s  |  Tick %llu", a.sceneName.c_str(),
                        static_cast<unsigned long long>(a.world->state().tick)),
             RAYWHITE);
    }
    if (!f.staticOnly) {
        // Menu test screenshots (--test-image) should look like normal play: hide FPS counter there.
        if ((!a.isGame || !a.live) && !a.test.menuTest) line(TextFormat("FPS: %.0f", a.stats.fpsDisplay), RAYWHITE);
        if (a.stressTest) {
            line(TextFormat("%d figures with %d parts each, %d boxes per frame",
                            static_cast<int>(state.figures.size()), PARTS_PER_FIGURE,
                            renderer.lastInstances()),
                 RAYWHITE);
            if (a.o.duration > 0.0) {
                line(TextFormat("Stress test: %.0f s left  (Esc to abort)",
                                std::max(0.0, a.o.duration - f.runtime)),
                     Color{255, 230, 120, 255});
            }
        }
        if (a.live && !a.isGame) {
            line(a.rawMouse.active() ? "Raw mouse: active" : "Raw mouse: NOT active",
                 a.rawMouse.active() ? Color{140, 255, 140, 255} : Color{255, 120, 120, 255});
            line("Mouse: look | WASD: move | Shift: sprint | T: test tone | F12: screenshot | Esc: quit",
                 RAYWHITE);
        }
        if (a.playback) {
            line(TextFormat("Playing recording: tick %llu of %zu",
                            static_cast<unsigned long long>(a.world->state().tick), a.playback->ticks.size()),
                 Color{255, 230, 120, 255});
        }
        // Level up, challenge completed, camo/charm/profile unlocked (4.5 s each, max 4 at once).
        std::erase_if(a.ui.toasts, [&](const Toast& t) { return f.runtime - t.start > 4.5; });
        if (!a.ui.message.empty() && a.ui.messageUntil <= 0.0) a.ui.messageUntil = f.runtime + 8.0;
        if (!a.wb.open && !a.ui.message.empty() && f.runtime < a.ui.messageUntil) {
            // Multi-line message at top center (advances topOccupiedUntil so unlock previews never overlap it).
            float my = messageTop;
            std::size_t start = 0;
            while (start <= a.ui.message.size()) {
                std::size_t lineEnd = a.ui.message.find('\n', start);
                if (lineEnd == std::string::npos) lineEnd = a.ui.message.size();
                const std::string part = a.ui.message.substr(start, lineEnd - start);
                hud.text(part,
                         0.5f * (static_cast<float>(renderer.width()) - hud.textWidth(part, lineH)),
                         my, lineH, a.ui.messageColor);
                my += lineH * 1.3f;
                start = lineEnd + 1;
            }
            hud.occupyTopUntil(my + 4.0f);
        }
    }
    // Unlock & progression toast cards with visual skin/charm/profile previews (shown in live play & test screenshots).
    if (!a.wb.open && !a.o.testNoHud && !a.o.testWeaponBench && !f.coopOverlay && !a.ui.inMainMenu && !a.ui.resultsOpen &&
        !hudExtras.scoreboardOpen && !a.ui.toasts.empty()) {
        std::erase_if(a.ui.toasts, [&](const Toast& t) { return f.runtime - t.start > 4.5; });
        std::vector<HudUnlockToast> hudToasts;
        hudToasts.reserve(a.ui.toasts.size());
        for (const Toast& t : a.ui.toasts) {
            HudUnlockToast ht;
            ht.text = t.text;
            ht.color = t.color;
            ht.age = static_cast<float>(std::max(0.0, f.runtime - t.start));
            ht.duration = 4.5f;
            ht.kind = static_cast<UnlockToastKind>(static_cast<std::uint8_t>(t.kind));
            ht.itemId = t.itemId;
            ht.weapon = t.weapon;
            hudToasts.push_back(std::move(ht));
        }
        hud.drawUnlockToasts(hudToasts, a.values.get(), hudExtras.profileTextures, renderer.width(), renderer.height(),
                             a.settings.hudScale, f.visualTime);
    }
    // Brief notification at bottom right (screenshot saved).
    if (!a.ui.toastText.empty()) {
        hud.drawToast(a.ui.toastText, "camera", static_cast<float>(f.runtime - a.ui.toastStart), renderer.width(),
                      renderer.height(), accentRgb(a.settings.accent));
        if (f.runtime - a.ui.toastStart > 3.0) a.ui.toastText.clear();
    }
}

// Draw the v4.0 Operation Fortress Pause-Only Tactical Shop & Warzone Loadout Drop Preset Picker
// inside the active Dear ImGui menu frame (drawMenuLayer).
void drawFortressShopOverlay(AppState& a, FrameContext& f) {
    if (!a.isGame || !a.values || !a.world) return;
    const bool victoryChoice = a.frameState.game.fortress.victoryChoiceActive;
    if (!a.ui.shopOpen && !a.ui.loadoutDropPickerOpen && !victoryChoice) return;
    if (a.ui.inMainMenu || a.wb.open || a.ui.pauseOpen || a.ui.settingsOpen || a.ui.soundTestOpen ||
        a.ui.progressOpen || a.ui.resultsOpen || f.coopOverlay) {
        return;
    }

    ShopOverlayData sd;
    sd.state = &a.frameState.game;
    sd.values = a.values.get();
    sd.map = a.world->game() ? &a.world->game()->map() : nullptr;
    sd.buildStore = &a.buildStore;
    sd.activeLoadout = a.world->game() ? &a.world->game()->loadout() : &a.playerLoadout;
    sd.lock = f.activeLock;
    sd.sandbox = a.sandbox;
    sd.coopActive = f.realCoopInGame;
    sd.coopPlayerCount = f.realCoopInGame ? (1 + static_cast<int>(a.frameState.game.teammates.size())) : 1;
    sd.ownSlot = f.coopInGame ? a.coop->ownSlot() : 0;
    sd.shopOpen = a.ui.shopOpen;
    sd.presetPickerOpen = a.ui.loadoutDropPickerOpen;

    const ShopOverlayResult res = drawFortressShopUi(sd, a.ui.shopState);
    for (const QueuedFortressCmd& qc : res.cmds) {
        a.fortressCmdQueue.push_back(qc);
    }
    if (res.pickedLoadoutPreset && res.presetIndex >= 0 && res.presetIndex < LOADOUT_PRESET_SLOTS) {
        a.playerLoadout = res.presetLoadout;
        if (f.coopInGame) {
            a.coop->sendLoadout(res.presetLoadout);
        } else if (a.world->game()) {
            std::array<Loadout, LOADOUT_PRESET_SLOTS> presets{};
            for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
                const Loadout& raw = a.buildStore.occupied[static_cast<std::size_t>(i)]
                                         ? a.buildStore.slots[static_cast<std::size_t>(i)]
                                         : a.buildStore.current;
                presets[static_cast<std::size_t>(i)] = effectiveLoadout(raw, *a.values, f.activeLock);
            }
            a.world->game()->setLoadoutDropPresets(presets);
            a.fortressCmdQueue.push_back(
                {FortressCmd::UseLoadoutDropPreset, static_cast<std::uint8_t>(res.presetIndex), 0});
        }
        a.ui.loadoutDropPickerOpen = false;
        a.ui.loadoutDropPickerDismissed = true;
    }
    if (res.openPresetPicker) {
        a.ui.shopOpen = false;
        a.ui.shopState.quickPadId = -1;
        a.ui.loadoutDropPickerOpen = true;
        a.ui.loadoutDropPickerDismissed = false;
    }
    if (res.closeShop || res.closeQuickPad) {
        a.ui.shopOpen = false;
        a.ui.shopState.quickPadId = -1;
    }
    if (res.closePresetPicker) {
        a.ui.loadoutDropPickerOpen = false;
        a.ui.loadoutDropPickerDismissed = true;
    }
}

} // namespace milly::main_internal
