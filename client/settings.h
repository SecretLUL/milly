// Player settings (Controls, Video, Audio, Display, Co-op).
// Stored in `settings.toml` in the project directory and editable in-game via
// the Settings menu (four tabs).
#pragma once

#include "client/aim_math.h"
#include "client/keys.h"

#include <map>
#include <string>
#include <vector>

namespace milly {

// Graphics quality presets.
inline constexpr int GRAPHICS_LOW = 0;
inline constexpr int GRAPHICS_MEDIUM = 1;
inline constexpr int GRAPHICS_HIGH = 2;
inline constexpr int GRAPHICS_ULTRA = 3;
inline constexpr int GRAPHICS_CUSTOM = 4;

// Window modes.
inline constexpr int WINDOW_FULLSCREEN = 0;
inline constexpr int WINDOW_BORDERLESS = 1;
inline constexpr int WINDOW_WINDOWED = 2;

// Crosshair shapes and colors.
inline constexpr int CROSSHAIR_CROSS = 0;
inline constexpr int CROSSHAIR_DOT = 1;
inline constexpr int CROSSHAIR_T_SHAPE = 2;
inline constexpr int CROSSHAIR_CIRCLE = 3;
inline constexpr int CROSSHAIR_SHAPES = 4;

inline constexpr int CROSSHAIR_COLORS = 12; // White, Green, Cyan, Yellow, Red, Amber, NeonGreen, Magenta, Orange, Violet, LightBlue, Black

// Compact performance overlay in the corner.
inline constexpr int PERF_OFF = 0;
inline constexpr int PERF_FPS = 1;
inline constexpr int PERF_FULL = 2; // FPS + frame time + ping (in co-op)

// Official public server (Always-Free OCI EU) + Co-op server mode selector.
inline constexpr const char* OFFICIAL_SERVER_HOST = "play.milly.ammarnashar.dev";
inline constexpr int OFFICIAL_SERVER_PORT = 27015;
inline constexpr const char* OFFICIAL_ACCOUNT_API = "https://play.milly.ammarnashar.dev";
inline constexpr int COOP_MODE_OFFICIAL = 0;
inline constexpr int COOP_MODE_SELF_HOSTED = 1;

// A saved co-op server favorite.
struct CoopFavorite {
    std::string name;
    std::string address;
    int port = 27015;
};
inline constexpr int COOP_FAVORITES_MAX = 5;

// Last selection on the "Play" page.
enum PlayMode : int { PLAY_MODE_WAVES = 0, PLAY_MODE_FORTRESS, PLAY_MODE_PVP, PLAY_MODE_RANGE, PLAY_MODE_COUNT };
enum PlayParty : int { PLAY_PARTY_SOLO = 0, PLAY_PARTY_COOP, PLAY_PARTY_SANDBOX, PLAY_PARTY_COUNT };

struct Settings {
    // --- Tab 1: Controls ---
    float mouseSensitivity = 1.0f; // 1.0 = default; higher = faster
    float adsSensitivity = 1.0f;   // additional multiplier while aiming
    float adsMonitorCoeff = DEFAULT_ADS_MONITOR_COEFF; // vertical monitor distance coeff (0 = center, 1.33 = CS2/BF, 1.78 = Valorant)
    std::map<int, float> zoomSensitivity; // key = zoom in tenths (e.g. 10 = 1x, 25 = 2.5x); 1.0 = default
    bool invertMouse = false;
    bool toggleAds = false;        // false = hold, true = toggle
    bool toggleCrouch = false;
    bool toggleSprint = false;
    KeyBindings keys = defaultKeys();

    // --- Tab 2: Video ---
    int windowMode = WINDOW_BORDERLESS; // 0 = Fullscreen, 1 = Borderless, 2 = Windowed
    int resolutionWidth = 0;            // 0 = monitor resolution
    int resolutionHeight = 0;           // 0 = monitor resolution
    float fov = 90.0f;                  // horizontal, in degrees
    float brightness = 1.0f;            // 0.5 to 1.5 (1.0 = 100%)
    int fpsLimit = 330;                 // 0 = unlimited; default: 2x monitor refresh rate
    bool vsync = false;
    int graphicsQuality = GRAPHICS_HIGH;
    int shadowResolution = 2048;        // 1024, 2048, or 4096
    bool distantShadows = true;         // shadows in the distance (cascade 2)
    int msaa = 4;                       // 1 = off, 2 = 2x, 4 = 4x
    int effectDensity = 2;              // 0 = Low (35%), 1 = Medium (65%), 2 = Full (100%)
    bool postEffects = true;            // bloom and brief light flashes
    bool ssao = true;                   // screen-space ambient occlusion
    int renderScalePercent = 100;       // 50 to 100 (3D resolution; HUD stays crisp)

    // --- Tab 3: Audio ---
    float masterVolume = 0.7f;    // Master, 0 to 1
    float sfxVolume = 1.0f;       // Weapons, explosions, footsteps, world
    float hitVolume = 1.0f;       // Hitmarkers, armor, headshot, kill, streaks, medals
    float musicVolume = 0.55f;    // Music (menu, workbench, stingers)
    float menuVolume = 0.85f;     // Menu clicks, wave announcements, level-up, warnings
    bool muteInBackground = true; // mute when alt-tabbed
    bool subtitles = true;        // dramatic subtitles for boss voice lines (e.g. Commander VEX)
    bool overdriveMusic = true;   // synthesized industrial combat music during Overdrive & Evacuation
    std::string audioDevice;      // empty = system default, otherwise output device name

    // --- Tab 4: Display ---
    int crosshairShape = CROSSHAIR_CROSS;
    int crosshairColor = 0;         // 0..11 (crosshairColorName / crosshairColorRgb)
    float crosshairSize = 1.0f;     // 0.5 to 2.0
    bool crosshairDot = true;       // center dot on/off
    bool crosshairOutline = true;   // black outline around crosshair
    float crosshairOutlineThickness = 1.0f; // outline thickness in pixels (0.5 to 3.0)
    bool hitmarkerEnabled = true;
    bool damageNumbers = false;     // off in wave mode, toggleable (always on in firing range)
    bool killFeedEnabled = true;
    bool compassEnabled = true;
    // Blood on enemy hits: 0 = Off, 1 = Low (small red hit puff only),
    // 2 = High (splatter, strong blood burst on kill, floor and wall stains).
    int blood = 2;
    float cameraShake = 1.0f;       // camera shake intensity on explosions/hits, 0 to 1.5 (steps of 0.25)
    float hudScale = 1.0f;          // HUD scale (0.75 to 1.50 in steps of 0.25)
    bool progressRing = true;       // thin progress ring at crosshair (reload, plate, revive)
    int perfOverlay = PERF_OFF;     // 0 = Off, 1 = FPS only, 2 = FPS + frame time + ping

    // Appearance of menus and HUD.
    int font = 0;                   // 0 = Barlow Semi Condensed, 1 = Rajdhani, 2 = Chakra Petch (client/font.h)
    std::string language = "en";    // UI language: "en" = English (default), "de" = German
    int accent = 0;                 // 0 = Amber, 1 = Ice Blue, 2 = Signal Red (client/style.h)

    // Last selection on the "Play" page (preselected next time)
    int playMode = PLAY_MODE_WAVES;
    int playParty = PLAY_PARTY_SOLO;

    // Co-op multiplayer & online account
    std::string playerName = "Player";
    int coopServerMode = COOP_MODE_OFFICIAL;
    std::string coopServer = "127.0.0.1";
    int coopPort = 27015;
    std::string accountApi;
    // Favorites in the co-op tab (max COOP_FAVORITES_MAX).
    std::vector<CoopFavorite> coopFavorites;
    // Sends anonymous technical reports on crashes/freezes to the account API in normal play.
    bool diagnosticsReports = true;

    // Clamps all values to valid ranges.
    void clamp();

    // Active Co-op endpoint based on coopServerMode (Official vs. Self-Hosted).
    std::string activeCoopServer() const;
    int activeCoopPort() const;

    // Per-zoom-level mouse sensitivity (0.10 to 3.00; default 1.00).
    float zoomFactor(float zoom) const;
    float zoomFactorKey(int tenths) const;
    void setZoomFactorKey(int tenths, float factor);
};

// Zoom level in tenths (10 = 1x, 25 = 2.5x, ..., 400 = 40x) and text/TOML conversion.
int zoomToKey(float zoom);
std::string zoomKeyToText(int tenths);
std::string zoomKeyToTomlName(int tenths);
int parseZoomKeyFromTomlName(const std::string& suffix);

// Sets all individual graphics switches to match one of the four presets (0..3).
void applyGraphicsQuality(Settings& s, int level);
// Detects whether the individual switches match one of the four presets (otherwise GRAPHICS_CUSTOM).
int detectGraphicsQuality(const Settings& s);
const char* graphicsQualityName(int level);
const char* windowModeName(int mode);
const char* crosshairShapeName(int shape);
const char* crosshairColorName(int color);
unsigned int crosshairColorRgb(int color);
const char* perfOverlayName(int mode);

// Resets a single tab to its default values.
void resetDefaultControls(Settings& s);
void resetDefaultVideo(Settings& s);
void resetDefaultAudio(Settings& s);
void resetDefaultDisplay(Settings& s);

// Reads the file. If missing or a value is unreadable, the default remains.
Settings loadSettings(const std::string& file);
bool saveSettings(const Settings& settings, const std::string& file);

} // namespace milly
