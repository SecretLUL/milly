// Main client input handling: held and newly pressed keys including hold/toggle for aiming,
// crouching, and sprinting; plus live mouse look per frame.
#include "client/main_internal.h"

#include "client/aim_math.h"
#include "client/hud_extras.h"
#include "client/keys.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/settings.h"
#include "client/menu_nav.h"
#include "core/fortress.h"
#include "core/game.h"
#include "core/ks_airstrike.h"
#include "core/map.h"

#include <algorithm>
#include <cmath>

namespace milly::main_internal {

namespace {

bool hasHigherPriorityInteractNearby(const GameState& gs, const Map& map) {
    const PlayerState& ps = gs.player;
    for (const TeammateState& tm : gs.teammates) {
        if (tm.active && tm.downed && !tm.bledOut && horizontalDistance(ps.pos, tm.pos) <= 2.6f) return true;
    }
    for (const WorldObject& wo : gs.worldObjects) {
        if (horizontalDistance(ps.pos, wo.pos) <= 2.6f && std::fabs(ps.pos.y - wo.pos.y) <= 2.2f) return true;
    }
    if (gs.overdrive.crateActive && horizontalDistance(ps.pos, gs.overdrive.cratePos) <= 2.8f) return true;
    if (gs.fortress.fortificationOnline && gs.fortress.sectorUnlockTokens > 0) {
        for (const SectorDef& sec : map.sectors) {
            if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
            if ((gs.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u) continue;
            if (std::fabs(ps.pos.y - sec.gatePromptPos.y) > 2.2f) continue;
            if (horizontalDistance(ps.pos, sec.gatePromptPos) <= 3.4f ||
                horizontalDistance(ps.pos, sec.gateBlock.center) <= 3.8f) {
                return true;
            }
        }
    }
    return false;
}

int findInteractableBuildPad(const AppState& a, const GameState& gs, const Map& map) {
    if (!gs.fortress.fortificationOnline && !a.sandbox) return -1;
    const PlayerState& ps = gs.player;
    const Vec3 eye = ps.pos + Vec3{0.0f, ps.eyeHeight, 0.0f};
    const Vec3 look = lookDirection(a.liveYaw, a.livePitch);

    int bestPad = -1;
    float bestScore = 1.0e9f;
    for (const PadDef& pad : map.pads) {
        if (pad.padId >= FORTRESS_PAD_COUNT) continue;
        const bool sectorOpen =
            pad.sectorId < 0 ||
            (((gs.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << pad.sectorId)) != 0u) &&
             ((gs.fortress.sectorLostMask & static_cast<std::uint8_t>(1u << pad.sectorId)) == 0u));
        if (!sectorOpen) continue;
        if (std::fabs(ps.pos.y - pad.pos.y) > 2.4f) continue;
        const float rawDist = horizontalDistance(ps.pos, pad.pos);
        const bool isMainWall = isMainBaseWallPadDef(pad.sectorId, pad.padType);
        const float dist = isMainWall ? std::max(0.0f, rawDist - FORTRESS_MAIN_BASE_WALL_HALF_EXTENT) : rawDist;
        if (dist > 4.5f) continue;
        const Vec3 toPad = (pad.pos + Vec3{0.0f, 0.75f, 0.0f}) - eye;
        const float d3 = length(toPad);
        const float align = d3 > 0.05f ? dot(toPad * (1.0f / d3), look) : 1.0f;
        if (dist > 2.3f && align < 0.42f) continue;
        const float score = dist - 1.4f * align;
        if (score < bestScore) {
            bestScore = score;
            bestPad = static_cast<int>(pad.padId);
        }
    }
    return bestPad;
}

// Handles In-World [E] Pad Quick-Popup open/close anytime (even during active wave combat!).
void updateFortressQuickPadInput(AppState& a) {
    if (!a.live || !a.isGame || !a.world || !a.world->game() || !a.scene || *a.scene != Scene::Fortress) {
        a.ui.shopState.quickPadId = -1;
        return;
    }
    const GameState& gs = a.world->state().game;
    const PlayerState& ps = gs.player;
    const bool pvp = gs.pvp.active;
    const bool alive = !ps.dead && !ps.downed && !ps.bledOut;
    const bool otherOverlay = a.ui.inMainMenu || a.wb.open || a.ui.pauseOpen || a.ui.settingsOpen ||
                              a.ui.soundTestOpen || a.ui.progressOpen || a.ui.sandboxMenuOpen || a.ui.resultsOpen ||
                              a.ui.loadoutDropPickerOpen || a.ui.coopConnectOpen || a.online.accountOpen;
    const Map& map = a.world->game()->map();
    const bool interactPressed =
        IsWindowFocused() && isKeyCodePressed(a.settings.keys[static_cast<std::size_t>(KeyAction::Plate)]);

    if (a.ui.shopState.quickPadId >= 0) {
        const bool escPressed = menuBackPressed();
        const bool shopKeyPressed =
            isKeyCodePressed(a.settings.keys[static_cast<std::size_t>(KeyAction::Workbench)]) ||
            (a.sandbox && IsKeyPressed(KEY_N));
        bool tooFar = false;
        if (a.ui.shopState.quickPadId < static_cast<int>(map.pads.size())) {
            const PadDef& pd = map.pads[static_cast<std::size_t>(a.ui.shopState.quickPadId)];
            const float maxCloseDist = isMainBaseWallPadDef(pd.sectorId, pd.padType)
                                           ? (7.5f + FORTRESS_MAIN_BASE_WALL_HALF_EXTENT)
                                           : 7.5f;
            tooFar = horizontalDistance(ps.pos, pd.pos) > maxCloseDist;
        } else {
            tooFar = true;
        }
        const bool roundOver = gs.waves.phase == WavePhase::End;
        if (otherOverlay || pvp || !alive || roundOver || a.isNapalmTabletOpen() || escPressed || interactPressed ||
            shopKeyPressed || tooFar) {
            a.ui.shopState.quickPadId = -1;
            if (!otherOverlay && (interactPressed || tooFar || escPressed)) {
                a.ui.shopOpen = false;
            }
            if (interactPressed && a.audioOn) a.audio->play(SoundId::MenuClick);
        } else {
            // Keep overlay active (and cursor unlocked) even during active Wave Combat.
            a.ui.shopOpen = true;
        }
        return;
    }

    if (interactPressed && !a.isOverlayOpen() && !a.isNapalmTabletOpen() && !otherOverlay && !pvp && alive &&
        gs.waves.phase != WavePhase::End && !hasHigherPriorityInteractNearby(gs, map)) {
        const int padId = findInteractableBuildPad(a, gs, map);
        if (padId >= 0) {
            a.ui.shopState.quickPadId = padId;
            a.ui.shopOpen = true;
            a.keysRemembered = 0;
            a.clickAnglesRemembered = false;
            a.toggle.clear();
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        }
    }
}

} // namespace

// Keys currently held (rebindable via settings.keys).
std::uint32_t heldKeys(const Settings& s, bool isProbe, const ToggleState& ts) {
    std::uint32_t keys = 0;
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
        const KeyAction act = static_cast<KeyAction>(i);
        const std::uint32_t bit = actionToGameBit(act);
        if (bit == 0u || act == KeyAction::WeaponCycle) continue;
        if (act == KeyAction::OverdriveChoice1 || act == KeyAction::OverdriveChoice2 ||
            act == KeyAction::OverdriveChoice3) {
            if ((keys & BTN_CHOICE_MASK) == 0u && isKeyCodeDown(s.keys[static_cast<std::size_t>(i)])) {
                keys = mergeInputChoice(keys, bit);
            }
            continue;
        }
        if (act == KeyAction::Aim && s.toggleAds) {
            if (ts.aim) keys |= bit;
            continue;
        }
        if (act == KeyAction::Crouch && s.toggleCrouch) {
            if (ts.crouch) keys |= bit;
            continue;
        }
        if (act == KeyAction::Sprint && s.toggleSprint) {
            // While aiming, Sprint holds breath (continue holding); otherwise toggle.
            if (ts.sprint || ((keys & BTN_AIM) && isKeyCodeDown(s.keys[static_cast<std::size_t>(i)]))) {
                keys |= bit;
            }
            continue;
        }
        if (isKeyCodeDown(s.keys[static_cast<std::size_t>(i)])) keys |= bit;
    }
    if (isProbe && IsKeyDown(KEY_T)) keys |= BTN_TEST_SOUND;
    else if (!isProbe && IsKeyDown(KEY_T) && gameBitsForCode(s.keys, KEY_T) == 0u) keys |= BTN_PING;
    return keys;
}

// Keys newly pressed since the last frame so clicks shorter than one tick are never lost.
// Also updates toggle state.
std::uint32_t newlyPressedKeys(const Settings& s, bool isProbe, ToggleState& ts) {
    std::uint32_t keys = 0;
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
        const KeyAction act = static_cast<KeyAction>(i);
        const std::uint32_t bit = actionToGameBit(act);
        if (bit == 0u) continue;
        const bool pressed = isKeyCodePressed(s.keys[static_cast<std::size_t>(i)]);
        if (act == KeyAction::OverdriveChoice1 || act == KeyAction::OverdriveChoice2 ||
            act == KeyAction::OverdriveChoice3) {
            if ((keys & BTN_CHOICE_MASK) == 0u && pressed) {
                keys = mergeInputChoice(keys, bit);
            }
            continue;
        }
        if (act == KeyAction::Aim && s.toggleAds) {
            if (pressed) ts.aim = !ts.aim;
            continue;
        }
        if (act == KeyAction::Crouch && s.toggleCrouch) {
            if (pressed) ts.crouch = !ts.crouch;
            continue;
        }
        if (act == KeyAction::Sprint && s.toggleSprint) {
            const bool aiming = s.toggleAds ? ts.aim
                                            : isKeyCodeDown(s.keys[static_cast<std::size_t>(KeyAction::Aim)]);
            if (pressed && !aiming) ts.sprint = !ts.sprint;
            else if (pressed && aiming) keys |= bit; // hold breath while aiming
            continue;
        }
        if (pressed) keys |= bit;
    }
    // Natural automatic release of toggle states (FPS feel):
    if (s.toggleCrouch && (keys & BTN_JUMP)) ts.crouch = false;
    if (s.toggleAds &&
        (keys & (BTN_RELOAD | BTN_WEAPON_1 | BTN_WEAPON_2 | BTN_WEAPON_3 | BTN_WEAPON_SWAP | BTN_KNIFE))) {
        ts.aim = false;
    }
    if (s.toggleSprint) {
        const bool forward = isKeyCodeDown(s.keys[static_cast<std::size_t>(KeyAction::Forward)]);
        const bool aiming = s.toggleAds ? ts.aim
                                        : isKeyCodeDown(s.keys[static_cast<std::size_t>(KeyAction::Aim)]);
        const bool crouching = s.toggleCrouch ? ts.crouch
                                              : isKeyCodeDown(s.keys[static_cast<std::size_t>(KeyAction::Crouch)]);
        const bool firing = isKeyCodeDown(s.keys[static_cast<std::size_t>(KeyAction::Fire)]);
        if (!forward || aiming || crouching || firing) ts.sprint = false;
    }
    if (isProbe && IsKeyPressed(KEY_T)) keys |= BTN_TEST_SOUND;
    else if (!isProbe && IsKeyPressed(KEY_T) && gameBitsForCode(s.keys, KEY_T) == 0u) keys |= BTN_PING;
    return keys;
}

// Live look: mouse takes effect immediately every frame, not next tick; record newly pressed keys.
void updateLook(AppState& a, double runtime) {
    updateFortressQuickPadInput(a);
    const bool tabletOpen = a.live && a.isNapalmTabletOpen();
    if (tabletOpen && !a.napalmTabletWasOpen) {
        a.napalmTabletDir = a.world->state().game.player.yaw;
        a.napalmOrderPending = false;
        a.napalmCancelPending = false;
        a.keysRemembered = 0;
        a.clickAnglesRemembered = false;
        a.toggle.clear();
    } else if (!tabletOpen && a.napalmTabletWasOpen) {
        a.napalmOrderPending = false;
        a.napalmCancelPending = false;
        a.keysRemembered = 0;
        a.clickAnglesRemembered = false;
    }
    a.napalmTabletWasOpen = tabletOpen;

    if (tabletOpen) {
        a.toggle.clear();
        const float winW = static_cast<float>(std::max(GetScreenWidth(), 1));
        const float winH = static_cast<float>(std::max(GetScreenHeight(), 1));
        const float renW = a.renderer ? static_cast<float>(std::max(a.renderer->width(), 1)) : winW;
        const float renH = a.renderer ? static_cast<float>(std::max(a.renderer->height(), 1)) : winH;
        const Vector2 mp = GetMousePosition();
        a.napalmCursorX = mp.x * (renW / winW);
        a.napalmCursorY = mp.y * (renH / winH);

        if (IsWindowFocused()) {
            const float wheel = GetMouseWheelMove();
            if (std::fabs(wheel) > 0.01f) {
                a.napalmTabletDir += (wheel > 0.0f ? 1.0f : -1.0f) * degToRad(15.0f);
            }
            if (IsKeyPressed(KEY_R)) {
                a.napalmTabletDir += degToRad(15.0f);
            }
            const NapalmMapBounds bounds =
                a.world->game() ? napalmMapBounds(a.world->game()->map()) : NapalmMapBounds{};
            const NapalmTabletLayout layout =
                computeNapalmTabletLayout(static_cast<int>(renW), static_cast<int>(renH), a.settings.hudScale, bounds);
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && layout.insideMap(a.napalmCursorX, a.napalmCursorY)) {
                const Vec3 target = layout.screenToWorld(a.napalmCursorX, a.napalmCursorY);
                a.napalmOrderPending = true;
                a.napalmOrderX = target.x;
                a.napalmOrderZ = target.z;
                a.napalmOrderDir = a.napalmTabletDir;
            } else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                a.napalmCancelPending = true;
            } else {
                // Allow re-pressing streak keys or weapon select keys to cancel the tablet cleanly
                // (never mouse wheel / BTN_WEAPON_SWAP, which rotates the strike angle).
                ToggleState dummyToggle;
                const std::uint32_t pressed = newlyPressedKeys(a.settings, false, dummyToggle);
                constexpr std::uint32_t CANCEL_BITS =
                    BTN_STREAK_1 | BTN_STREAK_2 | BTN_STREAK_3 | BTN_WEAPON_1 | BTN_WEAPON_2 | BTN_WEAPON_3 |
                    BTN_EQUIP_KNIFE;
                if ((pressed & CANCEL_BITS) != 0u) {
                    a.napalmCancelPending = true;
                }
            }
        }
        return;
    }

    if (a.live && !a.isOverlayOpen()) {
        // Right after locking the cursor (startup, menu closed, window refocused) the cursor jumps
        // once to window center. Ignore that jump.
        if (!IsWindowFocused()) {
            a.mouseLockFrames = 3;
            a.toggle.clear();
        }
        if (a.isGame) {
            const PlayerState& ps = a.world->state().game.player;
            if (ps.dead) {
                a.toggle.clear();
            } else {
                if (ps.downed) {
                    a.toggle.crouch = false;
                    a.toggle.sprint = false;
                }
                if (ps.knifeEquipped) {
                    a.toggle.aim = false;
                }
            }
        }
        const Vector2 mouse = GetMouseDelta();
        if (a.mouseLockFrames > 0) {
            --a.mouseLockFrames;
        } else {
            float sens = MOUSE_BASE_SENS * a.settings.mouseSensitivity;
            if (a.isGame) {
                const PlayerState& ps = a.world->state().game.player;
                const float aimRatio = ps.adsRatio;
                const bool customZoom = ps.mortarAiming || ps.ksJuggernaut.suitActive ||
                                        ps.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
                if (customZoom) {
                    const float customAdsFov = ps.mortarAiming ? 0.78f : 0.84f;
                    const float ease = adsZoomEase(aimRatio);
                    const float zoomNow = adsOpticalZoomRatio(customAdsFov, aimRatio);
                    const float fovScale = monitorDistanceSensitivityScale(
                        a.settings.fov, a.aspectRatio, zoomNow, a.settings.adsMonitorCoeff);
                    sens *= fovScale * lerp(1.0f, a.settings.adsSensitivity, ease);
                } else if (a.world->weapon() && !ps.knifeEquipped && !ps.ksAirstrike.napalmAiming &&
                           !ps.ksAirstrike.a10Aiming) {
                    const WeaponValues& wv = *a.world->weapon();
                    // Unified Monitor Distance Vertical (Uniform Soldier Aiming) across all sights and scopes.
                    const float ease = adsZoomEase(aimRatio);
                    const float zoomNow = adsOpticalZoomRatio(wv.adsFov, aimRatio);
                    const float fovScale = monitorDistanceSensitivityScale(
                        a.settings.fov, a.aspectRatio, zoomNow, a.settings.adsMonitorCoeff);
                    const float adsTotal = a.settings.adsSensitivity * a.settings.zoomFactor(wv.zoom);
                    sens *= fovScale * lerp(1.0f, adsTotal, ease);
                }
            }
            const float yDir = a.settings.invertMouse ? -1.0f : 1.0f;
            a.liveYaw -= mouse.x * sens;
            a.livePitch = std::clamp(a.livePitch - mouse.y * sens * yDir, -MAX_PITCH, MAX_PITCH);
        }
        const std::uint32_t newKeys = newlyPressedKeys(a.settings, *a.scene == Scene::Probe, a.toggle);
        if ((newKeys & BTN_FIRE) && !a.clickAnglesRemembered) {
            a.clickAnglesRemembered = true;
            a.clickYaw = a.liveYaw;
            a.clickPitch = a.livePitch;
        }
        a.keysRemembered = mergeInputChoice(a.keysRemembered, newKeys);

        if (runtime >= a.nextRawMouseQuery) {
            a.nextRawMouseQuery = runtime + 0.25;
            a.rawMouse = queryRawMouse(GetWindowHandle());
            if (a.rawMouse.active()) a.rawMouseWasActive = true;
            if (!a.rawMouseReported && a.rawMouse.active()) {
                a.rawMouseReported = true;
                a.log.line("Raw mouse input: active (window library: yes, OS: yes)");
            }
        }
    } else {
        a.toggle.clear();
    }
}

} // namespace milly::main_internal
