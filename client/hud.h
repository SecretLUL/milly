// Everything overlaid on the 3D image: crosshair, hitmarkers, ammo, health,
// XP popups, damage direction, performance overlay, and notifications.
// Only draws what is in the game state, so a played-back recording looks identical to live play.
#pragma once

#include "client/renderer.h"
#include "client/settings.h"
#include "core/build.h"
#include "core/game_state.h"
#include "core/values.h"

#include <raylib.h>

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace milly {

// In-game unlock / progression notification with optional cosmetic visual preview.
enum class UnlockToastKind : std::uint8_t {
    PlayerLevel,
    WeaponLevel,
    Challenge,
    Camo,
    Trophy,
    Profile,
};

struct HudUnlockToast {
    std::string text;
    Color color = RAYWHITE;
    float age = 0.0f;
    float duration = 4.5f;
    UnlockToastKind kind = UnlockToastKind::PlayerLevel;
    std::string itemId; // camo, charm/trophy, or profile item id for visual preview
    int weapon = -1;    // WeaponClass as int when relevant
};

struct HudCashPopup {
    int amount = 0;   // signed $ delta (+60, +350, -1500)
    float age = 0.0f; // seconds since triggered
};

class World;

// Extra data the HUD needs beyond the game state. Computed per tick from events (client/effects)
// so a played-back frame looks identical to the recorded one.
struct HudExtras {
    const World* world = nullptr;
    const Values* values = nullptr;           // weapon names for kill feed
    const Settings* settings = nullptr;       // display options (crosshair, scale, hitmarker, kill feed ...)
    int xpSum = 0;                            // XP of the active chain below the crosshair
    float xpSince = 100.0f;                   // seconds since the last entry in the chain
    float plateBreakSince = 100.0f;           // seconds since an armor plate broke
    // Co-op & Scoreboard
    bool coopActive = false;
    bool onlineSolo = false;
    int pingMs = 0;
    bool allUnlocked = false;
    bool spectatorFirstPerson = true;
    int spectatorIndex = 0;
    bool scoreboardOpen = false;
    std::string ownName;
    // Contextual control hints (instead of four lines at round start); only active in early rounds.
    bool hints = false;
    // Active perks (ids from perks.toml, one per slot) for scoreboard: own and teammates by slot 0..3.
    std::array<std::string, 3> perks;
    std::array<std::array<std::string, 3>, MAX_COOP_PLAYERS> teammatePerks;
    // Player profile: picture and banner for scoreboard (own and teammates by slot).
    const Values* profileValues = nullptr; // nullptr = do not draw profile pictures
    const std::unordered_map<std::string, unsigned int>* profileTextures = nullptr;
    Appearance ownProfile;
    std::array<Appearance, MAX_COOP_PLAYERS> teammateProfiles;
    // Sandbox mode: subtle hint for F4 (menu) and B (workbench) plus active toggles.
    bool sandbox = false;
    bool wavesPaused = false;
    bool invulnerable = false;
    bool baseInvulnerable = false; // Operation Fortress sandbox
    // Co-op slot & spectator weapon (scope/optic in 1st-person spectator mode)
    std::int8_t ownSlot = 0;
    std::string roomCode;
    bool hasSpectatorWeapon = false;
    WeaponValues spectatorWeapon{};
    // Killstreaks: configured order (workbench) & team callout in co-op
    std::array<KillstreakKind, KILLSTREAK_SLOTS> killstreaks = DEFAULT_KILLSTREAKS;
    std::array<KillstreakKind, KILLSTREAK_SLOTS> spectatorKillstreaks = DEFAULT_KILLSTREAKS;
    float teamStreakSince = 100.0f;         // seconds since last teammate killstreak
    int teamStreakKind = -1;                // KillstreakKind as int (-1 = none)
    std::string teamStreakName;             // display name of triggering teammate
    // Hardcore Friendly Fire (co-op): warning banner
    float friendlyFireSince = 100.0f;       // seconds since last friendly-fire hit
    bool friendlyFireAsVictim = false;      // true = hit by teammate, false = hit teammate
    bool friendlyFireDowned = false;        // true = downed by friendly fire
    std::string friendlyFireName;           // name of involved teammate
    // In firing range (launched from a menu): minimal hint on the right ("ESC Back").
    bool rangeBack = false;
    // Phase-1 bosses: weak-point feedback (Pyro tank / Technician drone)
    float tankDestroyedSince = 100.0f;
    float droneDestroyedSince = 100.0f;
    bool droneSelfDestroyed = false;        // true if local player destroyed the drone
    // Phase-2 BIG BOSS (Commander VEX): event timers & callouts
    float vexAnnounceSince = 100.0f;
    float vexPhaseChangeSince = 100.0f;
    int vexPhaseChangeNum = 0;              // 2 or 3
    float vexShieldBreakSince = 100.0f;
    float vexModuleDestroyedSince = 100.0f;
    int vexModuleDestroyedPart = -1;        // PART_VEX_*
    float vexBodyguardSince = 100.0f;
    int vexBodyguardType = -1;              // EnemyType as int
    float vexDefeatedSince = 100.0f;
    int vexDefeatedBuff = 0;                // VexBuffKind as int
    int vexSubtitleLine = 0;                // 1..10 (active VEX voice line, 0 = none)
    float vexSubtitleSince = -1.0f;         // seconds since voice line start (< 0 = waiting for delay)
    float vexSubtitleDuration = 0.0f;       // total duration incl. fade-out
    // v3.0 Overdrive & Evacuation banners (M2/M3)
    float overdriveEngagedSince = 100.0f;
    int overdriveEngagedKind = 0;
    float evacStartSince = 100.0f;
    float mutatorAnnounceSince = 100.0f;
    int mutatorAnnounceCode = 0;
    float midWaveStartSince = 100.0f;
    int midWaveStartKind = 0;
    float rouletteSwapSince = 100.0f;
    int rouletteSwapWeapon = -1;
    // v3.0 M4 Run-Upgrades toast
    float upgradeToastSince = 100.0f;
    int upgradeToastCode = 0; // upgIdx | (tier << 8)
    bool upgradeToastLost = false;
    // v3.0 M5 Mystery Crate banners
    float mysterySpawnSince = 100.0f;
    float mysteryOutcomeSince = 100.0f;
    int mysteryOutcomeKind = 0;
    int mysteryOutcomePlayer = -1;
    // v3.0 M6 30s Duels / Solo Challenges banners
    float duelStartSince = 100.0f;
    int duelStartKind = 0;
    int duelStartReward = 0;
    float duelEndSince = 100.0f;
    int duelEndReward = 0;
    bool duelEndWon = false;
    bool duelEndSolo = false;
    std::string duelEndWinner;
    float dictatorChosenSince = 100.0f;
    int dictatorChosenMutator = 0;
    float nukeDetonateSince = 100.0f;
    int nukeDetonateKills = 0;
    // Napalm Tactical Map Tablet (client/scene_ks_airstrike.cpp)
    bool napalmTabletCursorValid = false; // true when live mouse cursor is active on the tablet
    float napalmCursorX = 0.0f;           // render-space cursor X
    float napalmCursorY = 0.0f;           // render-space cursor Y
    float napalmTabletDir = 0.0f;         // carpet flight yaw (radians)
    // Multi-kill streak chain tracking (v2)
    int streakChainXp = 0;                // cumulative bonus XP across the active streak chain
    float streakClutchSince = 100.0f;     // seconds since last-second (< 0.65 s left) clutch save
    float streakNewRecordSince = 100.0f;  // seconds since personal all-time best streak was broken
    int streakNewRecordKills = 0;         // streak count holding the new record in this chain
    // v4.0 Operation Fortress HUD data
    std::vector<HudCashPopup> cashPopups;
    float fortressOnlineSince = 100.0f;
    float fortressSectorUnlockSince = 100.0f;
    int fortressSectorUnlockId = -1;
};

// Enemy faction name in one place; announcements and menus use it from here.
inline constexpr const char* ENEMY_FACTION = "Basalt Group";

class Hud {
public:
    // frameHeight: image height in pixels (determines font sizes).
    // fontCandidate: which bundled font to use (client/font.h).
    void start(int frameHeight, int fontCandidate = 0);
    // Adjusts scale after a resolution change (reloads fonts only if needed).
    void updateSize(int frameHeight, int fontCandidate = 0);
    void shutdown();

    // Draws the HUD for Game and Range scenes.
    void drawGame(const GameState& s, const WeaponValues& weapon, const CameraData& camera, int width, int height,
                  double gameTime, bool isRange, const std::string& otherWeapon = {},
                  const HudExtras& extras = {});

    // Compact performance overlay in top-left corner: Off / FPS only / FPS + frame time + ping.
    // frameHeight > 0 scales to that target height (e.g. window height over menus); xOffset shifts it
    // right past a left sidebar (workbench).
    void drawPerf(int mode, double fps, double frameMs, bool coop, int pingMs, unsigned int accentRgbHex,
                  int frameHeight = 0, float xOffset = 0.0f);

    // Brief toast in bottom-right with icon (e.g. "Screenshot saved" after F12).
    // age: seconds since notification (fades out after ~2.5 s).
    void drawToast(const std::string& content, const char* icon, float age, int width, int height, unsigned int accentRgbHex);

    // In-game unlock / progression banners with real skin/charm/profile previews (top-center, non-overlapping).
    void drawUnlockToasts(const std::vector<HudUnlockToast>& toasts, const Values* values,
                          const std::unordered_map<std::string, unsigned int>* skinTextures, int width, int height,
                          float hudScale, double gameTime);

    // Compact left-edge active status bar (active killstreak durations & active buffs).
    // Queued during drawHudExtensions and flushed cleanly below all top-left cards (perf, sandbox, squad,
    // mini-contract) and strictly above bottom-left HP/armor so ordering can never cause overlaps.
    // ratio < 0 omits the progress strip.
    bool drawLeftStatusBar(const char* icon, const std::string& label, const std::string& rightText, float ratio,
                           Color accent, float m, float fontSize);

    // Text with drop shadow, for notifications and test mode lines.
    void text(const std::string& content, float x, float y, float size, Color color);
    // Text without shadow (e.g. inside keycaps with their own border).
    void textNoShadow(const std::string& content, float x, float y, float size, Color color) const;
    // Text with dark outline: stays legible against bright sky (waves, streaks, medals).
    void textOutline(const std::string& content, float x, float y, float size, Color color);
    float textWidth(const std::string& content, float size) const;
    // Same family in regular (non-bold) weight, with soft shadow – for body text such as subtitles.
    void textRegular(const std::string& content, float x, float y, float size, Color color);
    float textWidthRegular(const std::string& content, float size) const;
    // Extra-bold (bold font with subtle double-strike), e.g. for speaker name in subtitles.
    void textExtraBold(const std::string& content, float x, float y, float size, Color color);
    float textWidthExtraBold(const std::string& content, float size) const;
    float lineHeight() const { return smallSize_; }
    bool isCustomFont() const { return customFont_; }
    // Highest Y (pixels from top) occupied in the top-center by drawGame (wave banner, boss bar, etc.).
    float topOccupiedUntil() const { return topOccupiedUntil_; }
    void occupyTopUntil(float y) {
        if (y > topOccupiedUntil_) topOccupiedUntil_ = y;
    }
    // Highest Y (pixels from top) occupied in the top-left HUD column (perf, sandbox, co-op team cards, mini-contract).
    float topLeftUntil() const { return topLeftOccupiedUntil_; }
    void occupyTopLeftUntil(float y) {
        if (y > topLeftOccupiedUntil_) topLeftOccupiedUntil_ = y;
        if (y > leftRailCursor_) leftRailCursor_ = y;
    }
    // Lowest Y (pixels from top, growing upward) already occupied in the bottom-left HUD column.
    float bottomLeftUntil() const { return bottomLeftFreeFrom_; }
    void occupyBottomLeftUntil(float y) {
        if (y < bottomLeftFreeFrom_) bottomLeftFreeFrom_ = y;
    }
    // Highest Y (pixels from top) occupied in the top-right HUD column (score & kill feed).
    float topRightUntil() const { return topRightOccupiedUntil_; }
    void occupyTopRightUntil(float y) {
        if (y > topRightOccupiedUntil_) topRightOccupiedUntil_ = y;
    }
    // Lowest Y (pixels from top, growing upward) already occupied in the bottom-right HUD column.
    float bottomRightUntil() const { return bottomRightFreeFrom_; }
    void occupyBottomRightUntil(float y) {
        if (y < bottomRightFreeFrom_) bottomRightFreeFrom_ = y;
    }
    // Lowest Y (pixels from top, growing upward) already occupied in the bottom-center HUD stack.
    float bottomCenterUntil() const { return bottomCenterFreeFrom_; }
    void occupyBottomCenterUntil(float y) {
        if (y < bottomCenterFreeFrom_) bottomCenterFreeFrom_ = y;
    }
    // Highest Y (pixels from top) occupied in the lower-center below-crosshair stack (XP, [E] prompts, reload).
    float belowCrosshairUntil() const { return belowCrosshairOccupiedUntil_; }
    void occupyBelowCrosshairUntil(float y) {
        if (y > belowCrosshairOccupiedUntil_) belowCrosshairOccupiedUntil_ = y;
    }
    // Lowest Y (pixels from top, growing upward) occupied in the upper-center above-crosshair warning stack.
    float aboveCrosshairUntil() const { return aboveCrosshairFreeFrom_; }
    void occupyAboveCrosshairUntil(float y) {
        if (y < aboveCrosshairFreeFrom_) aboveCrosshairFreeFrom_ = y;
    }
    // Compass bar geometry for aligned enemy radar blips.
    void setCompassBounds(float centerY, float width) {
        compassCenterY_ = centerY;
        compassWidth_ = width;
    }
    float compassCenterY() const { return compassCenterY_; }
    float compassWidth() const { return compassWidth_; }

    // SDF anti-aliased drawing helpers (also used by HUD extension modules in hud_extras.h).
    void drawRingAA(Vector2 center, float rInner, float rOuter, float startDeg, float endDeg, Color color,
                    float softness = 0.0f) const;
    void drawCircleAA(Vector2 center, float radius, Color color) const;
    void drawMedalAA(Vector2 center, float radius, float borderThickness, float shadowWidth, Color fillColor,
                     Color borderColor, float alpha) const;
    void drawRoundedRectAA(Rectangle r, float cornerRatio, float borderThickness, Color fillColor, Color borderColor) const;
    void drawLineAA(Vector2 from, Vector2 to, float thickness, Color color, float shadowThickness = 0.0f,
                    Color shadowColor = Color{0, 0, 0, 0}) const;
    void drawOpticVignetteAA(Vector2 center, float radius, int width, int height, float alpha,
                             Vector2 parallax = Vector2{0.0f, 0.0f}) const;
    void drawTriangleAA(Vector2 a, Vector2 b, Vector2 c, Color color) const;

private:
    const Font& pickFont(float size) const;
    const Font& pickFontRegular(float size) const;
    void drawShapeQuad(Rectangle dest, int mode, const float p1[4], const float p2[4], Color color,
                       Color color2 = Color{0, 0, 0, 0}) const;
    void flushLeftStatusRail();

    struct LeftStatusItem {
        std::string icon;
        std::string label;
        std::string rightText;
        float ratio = -1.0f;
        Color accent{255, 255, 255, 255};
        float m = 1.0f;
        float fontSize = 20.0f;
    };
    std::vector<LeftStatusItem> leftRailQueue_;

    float topOccupiedUntil_ = 0.0f;
    float topLeftOccupiedUntil_ = 0.0f;
    float leftRailCursor_ = 0.0f;
    float bottomLeftFreeFrom_ = 0.0f;
    float topRightOccupiedUntil_ = 0.0f;
    float bottomRightFreeFrom_ = 0.0f;
    float bottomCenterFreeFrom_ = 0.0f;
    float belowCrosshairOccupiedUntil_ = 0.0f;
    float aboveCrosshairFreeFrom_ = 0.0f;
    float compassCenterY_ = 0.0f;
    float compassWidth_ = 0.0f;
    int lastWidth_ = 0;
    int lastHeight_ = 0;
    Font fontSmall_{};   // native font for small/medium HUD text (kill feed, scoreboard, keycaps)
    Font font_{};
    Font fontLarge_{};   // high-res title font for large wave announcements & countdown
    Font fontRegular_{}; // regular (non-bold) weight for subtitle body text
    bool customFontRegular_ = false;
    bool customFontSmall_ = false;
    bool customFont_ = false;
    bool customFontLarge_ = false;
    Shader shapeShader_{}; // analytical SDF anti-aliasing for all 2D HUD shapes
    Texture2D whiteTex_{}; // 1x1 white texture for clean TexCoords in SDF shader
    int locMode_ = -1;
    int locSize_ = -1;
    int locP1_ = -1;
    int locP2_ = -1;
    int locColor2_ = -1;
    int loadedHeight_ = 0;
    float scale_ = 1.0f;     // 1.0 at 1080p height
    float smallSize_ = 20.0f; // font sizes in pixels
    float mediumSize_ = 30.0f;
    float largeSize_ = 56.0f;
};

} // namespace milly
