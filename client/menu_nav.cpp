// Keyboard and gamepad control for all menus (see menu_nav.h).
// The gamepad is translated to the keyboard keys ImGui already understands, so there is only one path to test.
// rlImGui's own gamepad support stays off: it swaps B with X and Start with Back.
#include "client/menu_nav.h"

#include <raylib.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace milly {

namespace {

enum PadInput { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CONFIRM, PAD_BACK, PAD_TAB_PREV, PAD_TAB_NEXT, PAD_COUNT };

struct NavKey {
    ImGuiKey imgui;
    int keyboard; // same key on the keyboard, 0 = none
};
constexpr NavKey NAV_KEYS[PAD_COUNT] = {
    {ImGuiKey_UpArrow, KEY_UP},       {ImGuiKey_DownArrow, KEY_DOWN}, {ImGuiKey_LeftArrow, KEY_LEFT},
    {ImGuiKey_RightArrow, KEY_RIGHT}, {ImGuiKey_Space, KEY_SPACE},    {ImGuiKey_Escape, KEY_ESCAPE},
    {ImGuiKey_GamepadL1, 0},          {ImGuiKey_GamepadR1, 0},
};

struct NavState {
    bool pad[PAD_COUNT] = {};
    double lastFrame = -1.0;
    ImGuiID item = 0; // highlighted item of the previous frame
    bool moved = false;
    bool focusRequested = false; // menuFocusLastItem was called in this frame
};
NavState g_nav;

int padIndex() {
    for (int i = 0; i < 4; ++i) {
        if (IsGamepadAvailable(i)) return i;
    }
    return -1;
}

void readPad(bool (&down)[PAD_COUNT]) {
    const int pad = IsWindowFocused() ? padIndex() : -1;
    if (pad < 0) return;
    // The stick needs less deflection to stay pressed than to become pressed, so it does not flicker at the edge.
    const float x = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X), y = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y);
    const bool horizontal = std::fabs(x) > std::fabs(y);
    auto stick = [](float value, bool held) { return value > (held ? 0.35f : 0.55f); };
    down[PAD_UP] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_UP) || (!horizontal && stick(-y, g_nav.pad[PAD_UP]));
    down[PAD_DOWN] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_DOWN) || (!horizontal && stick(y, g_nav.pad[PAD_DOWN]));
    down[PAD_LEFT] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_LEFT) || (horizontal && stick(-x, g_nav.pad[PAD_LEFT]));
    down[PAD_RIGHT] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) || (horizontal && stick(x, g_nav.pad[PAD_RIGHT]));
    down[PAD_CONFIRM] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    down[PAD_BACK] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
    down[PAD_TAB_PREV] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
    down[PAD_TAB_NEXT] = IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
}

// A clickable surface drawn in this frame.
struct Hotspot {
    ImGuiID id;
    ImGuiID scope;
    ImGuiWindow* window;
    ImRect rect;
    bool visible; // not scrolled out of its list
};
std::vector<Hotspot> g_hotspots;

// Recently highlighted items per window (newest last), so going back continues where the player left off.
std::unordered_map<ImGuiID, std::vector<ImGuiID>> g_history;
ImGuiID g_focusedRoot = 0;

const Hotspot* findHotspot(ImGuiID id) {
    for (const Hotspot& h : g_hotspots) {
        if (h.id == id) return &h;
    }
    return nullptr;
}

// The workbench pages consist of several windows side by side; the arrow keys cross between them.
bool isWorkbenchWindow(const ImGuiWindow* w) {
    return std::strncmp(w->Name, "##werkbank_", 11) == 0 || std::strncmp(w->Name, "##workbench_", 12) == 0;
}

// Screens made only of hotspots use our own search: ImGui's favors large diagonal cards over the direct neighbor.
// Screens with sliders, text fields etc. (settings, account, co-op) stay with ImGui, which knows those items too.
bool usesOwnSearch(const ImGuiWindow* root) {
    constexpr const char* NAMES[] = {"##main_menu", "##pause", "##progress_full", "##profile_full"};
    if (isWorkbenchWindow(root)) return true;
    return std::any_of(std::begin(NAMES), std::end(NAMES), [&](const char* n) { return std::strcmp(root->Name, n) == 0; });
}

void highlight(const Hotspot& h) {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    ImGui::NavMoveRequestCancel();
    g.NavInitRequest = false;
    g.NavInitResult.ID = 0;
    if (g.NavWindow != h.window) ImGui::FocusWindow(h.window);
    ImGui::SetNavID(h.id, ImGuiNavLayer_Main, h.scope, ImGui::WindowRectAbsToRel(h.window, h.rect));
    ImGui::ScrollToRectEx(h.window, h.rect);
    ImGui::SetNavCursorVisible(true);
    g.NavHighlightItemUnderNav = true;
}

// Next surface in a direction: must lie beyond the current edge; surfaces in the same row/column win.
const Hotspot* findNeighbor(const Hotspot& from, ImGuiDir dir) {
    const ImRect& a = from.rect;
    const ImGuiWindow* root = from.window->RootWindow;
    const bool vertical = dir == ImGuiDir_Up || dir == ImGuiDir_Down;
    const float tolerance = 4.0f;
    const Hotspot* best = nullptr;
    float bestCost = FLT_MAX;
    for (const Hotspot& h : g_hotspots) {
        const ImGuiWindow* otherRoot = h.window->RootWindow;
        if (h.id == from.id || (otherRoot != root && !(isWorkbenchWindow(root) && isWorkbenchWindow(otherRoot)))) continue;
        if (h.window != from.window && !h.visible) continue;
        const ImRect& b = h.rect;
        // A small button on a card: right enters it, left returns to the card.
        if (a.Contains(b)) {
            if (dir == ImGuiDir_Right) return &h;
            continue;
        }
        if (b.Contains(a)) {
            if (dir == ImGuiDir_Left) return &h;
            continue;
        }
        const float gap = dir == ImGuiDir_Left    ? a.Min.x - b.Max.x
                          : dir == ImGuiDir_Right ? b.Min.x - a.Max.x
                          : dir == ImGuiDir_Up    ? a.Min.y - b.Max.y
                                                  : b.Min.y - a.Max.y;
        if (gap < -tolerance) continue;
        const float side = vertical ? std::max(b.Min.x - a.Max.x, a.Min.x - b.Max.x) : std::max(b.Min.y - a.Max.y, a.Min.y - b.Max.y);
        const ImVec2 ca = a.GetCenter(), cb = b.GetCenter();
        const float offset = vertical ? std::fabs(ca.x - cb.x) : std::fabs(ca.y - cb.y);
        const float cost = std::max(0.0f, gap) + 4.0f * std::max(0.0f, side) + 0.1f * offset;
        if (cost < bestCost) {
            bestCost = cost;
            best = &h;
        }
    }
    return best;
}

} // namespace

void menuNavBegin(bool capturingKey) {
    g_hotspots.clear();
    ImGuiIO& io = ImGui::GetIO();
    const bool active = !IsCursorHidden() && !capturingKey;
    if (active) io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    else io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;

    bool down[PAD_COUNT] = {};
    if (!IsCursorHidden()) readPad(down);
    for (int i = 0; i < PAD_COUNT; ++i) {
        const bool keyboard = NAV_KEYS[i].keyboard != 0 && IsKeyDown(NAV_KEYS[i].keyboard);
        if (down[i] && !g_nav.pad[i]) io.AddKeyEvent(NAV_KEYS[i].imgui, true);
        // Also releases keys whose release was missed because no menu was drawn at that moment.
        else if (!down[i] && !keyboard) io.AddKeyEvent(NAV_KEYS[i].imgui, false);
        g_nav.pad[i] = down[i];
    }
    if (!IsKeyDown(KEY_ENTER)) io.AddKeyEvent(ImGuiKey_Enter, false);

    // Mouse in use, or a menu was just opened from gameplay: no leftover highlight that Space could confirm.
    const Vector2 mouse = GetMouseDelta();
    const double now = GetTime();
    const bool reopened = g_nav.lastFrame >= 0.0 && now - g_nav.lastFrame > 0.25;
    if (reopened || !active || std::fabs(mouse.x) + std::fabs(mouse.y) > 3.0f) ImGui::SetNavCursorVisible(false);
    g_nav.lastFrame = now;
}

void menuNavEnd() {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const bool enabled = (g.IO.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) != 0;
    ImGuiWindow* root = g.NavWindow ? g.NavWindow->RootWindow : nullptr;

    // Another window or page is showing: continue at the item used there last, otherwise at the first one.
    const ImGuiID rootId = root ? root->ID : 0;
    const bool windowChanged = rootId != g_focusedRoot;
    g_focusedRoot = rootId;
    if (enabled && root && g.NavCursorVisible && g.ActiveId == 0 && !g_nav.focusRequested && usesOwnSearch(root) &&
        (windowChanged || !findHotspot(g.NavId))) {
        const Hotspot* target = nullptr;
        const std::vector<ImGuiID>& history = g_history[rootId];
        for (auto it = history.rbegin(); it != history.rend() && !target; ++it) target = findHotspot(*it);
        for (const Hotspot& h : g_hotspots) {
            if (!target && h.window->RootWindow == root) target = &h;
        }
        if (target) highlight(*target);
    }

    if (enabled && root && g.ActiveId == 0 && !g_nav.focusRequested && usesOwnSearch(root)) {
        constexpr ImGuiDir DIRS[4] = {ImGuiDir_Up, ImGuiDir_Down, ImGuiDir_Left, ImGuiDir_Right}; // order of PadInput
        for (int i = 0; i < 4; ++i) {
            if (!ImGui::IsKeyPressed(NAV_KEYS[i].imgui)) continue;
            const Hotspot* from = findHotspot(g.NavId);
            if (!from) break; // nothing highlighted yet: ImGui picks the first item
            const Hotspot* next = findNeighbor(*from, DIRS[i]);
            highlight(next ? *next : *from);
            break;
        }
    }

    g_nav.moved = g.NavCursorVisible && g.NavId != 0 && g.NavId != g_nav.item;
    g_nav.item = g.NavId;
    if (g_nav.moved && root) {
        std::vector<ImGuiID>& history = g_history[root->ID];
        history.erase(std::remove(history.begin(), history.end(), g.NavId), history.end());
        history.push_back(g.NavId);
        if (history.size() > 16) history.erase(history.begin());
    }
    g_nav.focusRequested = false;
}

void menuNavRegister() {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    if ((g.LastItemData.ItemFlags & ImGuiItemFlags_Disabled) != 0) return;
    const ImRect& rect = g.LastItemData.Rect;
    g_hotspots.push_back({g.LastItemData.ID, g.CurrentFocusScopeId, g.CurrentWindow, rect, g.CurrentWindow->ClipRect.Overlaps(rect)});
}

bool menuNavMoved() { return g_nav.moved; }

bool menuNavConfirmed() { return ImGui::GetCurrentContext()->NavActivatePressedId != 0; }

bool menuNavVisible() {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    return g.NavCursorVisible && g.NavId != 0;
}

bool menuBackPressed() {
    if (IsKeyPressed(KEY_ESCAPE)) return true;
    const int pad = !IsCursorHidden() && IsWindowFocused() ? padIndex() : -1;
    return pad >= 0 && IsGamepadButtonPressed(pad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
}

bool menuEnterPressed() {
    return !menuNavVisible() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
}

int menuTabStep() {
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return 0;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) return -1;
    return ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) ? 1 : 0;
}

void menuFocusLastItem() {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    if (!g.NavCursorVisible) return;
    ImGui::FocusItem();
    g_nav.focusRequested = true;
    g.NavHighlightItemUnderNav = true;
}

} // namespace milly
