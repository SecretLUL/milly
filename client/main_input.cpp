// Main client input handling: held and newly pressed keys including hold/toggle for aiming,
// crouching, and sprinting; plus live mouse look per frame.
#include "client/main_internal.h"

#include "client/hud_extras.h"
#include "client/keys.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/settings.h"
#include "core/game.h"
#include "core/ks_airstrike.h"

#include <algorithm>
#include <cmath>

namespace milly::main_internal {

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
                    const float ease = aimRatio * aimRatio * (3.0f - 2.0f * aimRatio);
                    const float baseFov = degToRad(verticalFov(a.settings.fov, a.aspectRatio));
                    const float zoomNow = std::pow(customAdsFov, ease);
                    const float curFov = std::clamp(baseFov * zoomNow, 0.03f, 2.9f);
                    const float fovScale = std::tan(0.5f * curFov) / std::max(std::tan(0.5f * baseFov), 0.01f);
                    sens *= fovScale * lerp(1.0f, a.settings.adsSensitivity, ease);
                } else if (a.world->weapon()) {
                    const WeaponValues& wv = *a.world->weapon();
                    const float zoomFactor = a.settings.zoomFactor(wv.zoom);
                    if (wv.optic == OpticKind::Scope || wv.optic == OpticKind::Thermal) {
                        // Zoom-matched sensitivity (focal length ratio tan(curFov/2) / tan(hipFov/2)).
                        const float ease = aimRatio * aimRatio * (3.0f - 2.0f * aimRatio);
                        const float baseFov = degToRad(verticalFov(a.settings.fov, a.aspectRatio));
                        const float zoomNow = std::pow(std::clamp(wv.adsFov, 0.05f, 1.0f), ease);
                        const float curFov = std::clamp(baseFov * zoomNow, 0.03f, 2.9f);
                        const float fovScale = std::tan(0.5f * curFov) / std::max(std::tan(0.5f * baseFov), 0.01f);
                        const float adsTotal = a.settings.adsSensitivity * zoomFactor;
                        sens *= fovScale * lerp(1.0f, adsTotal, ease);
                    } else {
                        const float adsFactor = wv.adsSensitivity * a.settings.adsSensitivity * zoomFactor;
                        sens *= lerp(1.0f, adsFactor, aimRatio);
                    }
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
