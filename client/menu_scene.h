// The 3D scene behind the main menu and co-op lobby.
//
// Set in the workbench workshop: the player's actual current loadout lies on the table,
// an open gate on the right looks out onto the yard, and in the co-op lobby connected players
// stand in front of that gate. The camera glides smoothly between views; the "Workbench" view
// is the exact workbench camera, so the transition into the workbench is seamless.
#pragma once

#include "client/scene_frame.h"

#include <array>

namespace milly {

enum class MenuView {
    Table,     // Main menu: camera hovers over the loadout on the table
    Gate,      // "Play" and "Co-op": view through the open gate onto the yard
    Workbench, // exact workbench camera; weapon floats as in the workbench
    Lobby,     // Co-op lobby: players stand in front of the gate
    Profile,   // Player profile: own figure stands in front of the gate, right side of frame
};

struct MenuSceneData;
class MenuCamera;
// Builds the menu scene frame. mood: lighting and sky (late afternoon; blends smoothly
// into workbench lighting on the way to the workbench).
void buildMenuFrame(const MenuSceneData& data, MenuCamera& camera, SceneFrame& frame, Mood* mood);

// Camera glide between views. Runs on real time (menus are never in recordings).
class MenuCamera {
public:
    // Glides from the current camera pose to `target` (even mid-transition).
    void moveTo(MenuView target, float duration = 0.75f);
    // Immediate snap without gliding.
    void snapTo(MenuView target);
    void step(float seconds);
    MenuView target() const { return target_; }
    bool arrived() const { return ratio_ >= 1.0f; }
    float ratio() const { return ratio_; } // 0 = start of glide, 1 = arrived

private:
    friend void buildMenuFrame(const MenuSceneData&, MenuCamera&, SceneFrame&, Mood*);
    MenuView target_ = MenuView::Table;
    float ratio_ = 1.0f;
    float duration_ = 0.75f;
    bool hasStart_ = false;
    CameraData start_;
    float startWorkbench_ = 0.0f;
    CameraData current_;
    float currentWorkbench_ = 0.0f; // 0 = weapon lies on table, 1 = floats as in workbench
    bool hasCurrent_ = false;
    bool snapped_ = false;
    bool startFromView_ = false;
    MenuView startView_ = MenuView::Table;
};

struct MenuSceneData {
    const World* world = nullptr; // yard visible through the gate
    const WorldState* state = nullptr;
    const Settings* settings = nullptr;
    const Values* values = nullptr;
    const Loadout* loadout = nullptr; // lies on the table
    float aspectRatio = 16.0f / 9.0f;
    double time = 0.0; // seconds since start (for gentle hover)
    WorkbenchView workbenchView;
    WeaponClass workbenchWeapon = WeaponClass::AssaultRifle;
    // Co-op lobby: who stands in which slot (only visible in Lobby view).
    struct LobbySlot {
        bool occupied = false;
        Loadout loadout;
        Appearance appearance;
    };
    std::array<LobbySlot, MAX_COOP_PLAYERS> lobby{};
    bool lobbyPvp = false; // 1v1 PvP Face-Off lobby: symmetric 2-player pose & Blue/Orange rim lights
    // Player profile: own figure for profile page preview (Profile view).
    bool profileFigure = false;
    Appearance profileAppearance;
    float profileYaw = 0.0f;
    bool profileClose = false; // camera closer to figure (Skin and Accessories tabs)
};

// Where a lobby slot's figure stands (point between feet): for nameplates.
Vec3 lobbyFigurePos(int slot, bool pvp = false);

// For test image logs: how many parts the table loadout had in the last frame.
struct MenuSceneCounts {
    int primary = 0, pistol = 0, grenades = 0, plates = 0, figures = 0, terrain = 0;
};
MenuSceneCounts lastMenuSceneCounts();

} // namespace milly
