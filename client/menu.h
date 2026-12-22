// All game menus, built with Dear ImGui: Main Menu & Pause, Settings (F1),
// Debug overlay (F3), Workbench (B), Progress, Results, Sound Test, and Co-op windows.
// Shared appearance (colors, typography, widgets) lives in client/style.h.
#pragma once

#include "client/settings.h"
#include "core/build.h"
#include "core/game_state.h"
#include "core/net.h"
#include "core/progress.h"
#include "core/values.h"

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace milly {

// Forward-declared so pure menu files do not pull in the scene renderer, raylib, or co-op server.
struct WorkbenchView;
class Audio;

// Extra data the Settings menu needs alongside Settings itself.
struct SettingsData {
    const Values* values = nullptr;
    bool inCoop = false;
    bool inLobbyOrGame = false; // in active round or lobby: account name cannot be changed
    int monitorWidth = 2560;
    int monitorHeight = 1440;
    int frameWidth = 1600;
    int frameHeight = 900;
    std::string activeAudioDevice;
    std::vector<std::string> audioDevices;
    double deltaSec = 0.016; // real frame time for the 15-second confirmation
    // Account tab (username for the entire account)
    bool online = false;
    std::string accountName;
    bool changingName = false;
    std::string nameError;
    std::string nameSuccess;
};

struct MenuResult {
    bool close = false;              // "Back" / Esc pressed
    bool changed = false;            // a setting was modified
    bool displayChanged = false;     // window mode or resolution changed (apply immediately + 15s confirm)
    bool displayReverted = false;    // 15s confirmation declined or expired (restore previous display)
    bool audioDeviceChanged = false; // different output device selected
    bool refreshAudioDevices = false;// "Rescan" clicked for audio devices
    bool soundTest = false;          // "Open Sound Test" clicked in Audio tab
    // Account actions in "Account" tab
    bool changeName = false;
    std::string newName;
    bool logout = false;
};

struct CoopConnectResult {
    bool connect = false;
    bool cancel = false;
    bool singleplayer = false;
    bool quit = false;
    bool changed = false;
    bool openAccount = false;
    // Online rooms (when logged in)
    bool createRoom = false;
    bool privateRoom = false;
    bool joinRoom = false;
    std::string roomCode;
    bool refreshRooms = false;
    // Hardcore toggle when creating an online co-op room
    bool hardcore = false;
    // Operation Fortress mode flag when creating an online co-op room
    bool fortress = false;
    // Mirror Random Weapon (Gunfight) toggle when creating a 1v1 PvP room
    bool mirrorRandom = false;
};

struct CoopOnlineData {
    bool loggedIn = false;
    std::string username;
    bool loadingRooms = false;
    std::vector<OpenRoomInfo> rooms;
};

// What the co-op lobby needs for drawing (nameplates below 3D figures).
struct CoopLobbyData {
    const PacketLobbyState* lobby = nullptr;
    int ownSlot = -1;
    bool ready = false;
    const Values* values = nullptr;
    // Where each slot's figure stands on screen: point between feet in pixels.
    float figureX[MAX_COOP_PLAYERS] = {}, figureY[MAX_COOP_PLAYERS] = {};
    bool figureOnScreen[MAX_COOP_PLAYERS] = {};
    float figureSpacing = 200.0f; // spacing between two figures on screen in pixels
    // Banner textures from the renderer for profile picture and banner in the squad list.
    const std::unordered_map<std::string, unsigned int>* profileTextures = nullptr;
    // Own progression (optional): used in the 1v1 Face-Off lobby to display own PvP W/L & K/D.
    const Progress* progress = nullptr;
};

struct CoopLobbyResult {
    bool toggleReady = false;
    bool start = false;
    bool workbench = false;
    bool progress = false;
    bool settings = false;
    bool disconnect = false;
    bool quit = false;
    // Toggle Hardcore mode in lobby (Host / Slot 0)
    bool toggleHardcore = false;
    // Toggle Operation Fortress mode in PvE lobby (Host / Slot 0)
    bool toggleFortress = false;
    // Toggle Mirror Random Weapon (Gunfight) mode in 1v1 PvP lobby (Host / Slot 0)
    bool toggleMirrorRandom = false;
};

struct SoundTestResult {
    bool close = false;
    bool changed = false;
    float reverbOverride = -1.0f; // >= 0: reverb amount selected in room test
    int ambientOverride = -1;     // >= 0: 0=Off, 1=Yard, 2=Containers, 3=Large Hall
    int musicPreview = -1;        // -1=unchanged, 0=Stop, 1=Play
};

// --- Main Menu and Pause --------------------------------------------------------------------
enum class MenuAction {
    None,
    Play,             // new round in Classic Wave mode
    Coop,             // Classic Co-op connection window
    FortressPlay,     // new round in Operation Fortress (Solo)
    FortressCoop,     // Operation Fortress Co-op connection window
    FortressSandbox,  // Operation Fortress Sandbox (everything unlocked)
    Pvp,              // 1v1 PvP connection window
    Workbench,
    Range,
    Sandbox,          // Classic Wave Sandbox (everything unlocked, nothing saved)
    Progress,    // Progress menu (main menu, pause)
    Settings,
    Account,     // Login / Manage account / Switch to offline
    Profile,     // Player profile: choose picture, banner, skin, and accessories
    Quit,        // Quit game (confirmation already answered)
    Resume,      // Close pause menu
    SandboxMenu, // Open sandbox experiment menu (F4)
    EndRound,    // End current round now (Waves: results; otherwise: main menu)
    MainMenu,    // internal / test flow: straight to main menu
};

struct MainMenuData {
    const Values* values = nullptr;
    const Progress* progress = nullptr; // nullptr = no save (top-right panel omitted)
    std::string weapon;                 // name of primary weapon rotating on screen
    int weaponLevel = 0;                // 0 = do not show
    std::string versionText;            // small line at bottom-left
    // Online account status at top-right
    bool online = false;
    std::string accountName;
    // Hardcore toggle on the "Play" page (directly editable)
    bool* hardcore = nullptr;
    // Last selection on the "Play" page (PLAY_MODE_* / PLAY_PARTY_*, directly editable)
    int* playMode = nullptr;
    int* playParty = nullptr;
    // Smooth fade-out/in on transition to workbench (no clicks during fade-out).
    bool locked = false;
    bool skipFadeIn = false;
    // Player profile card at top-right (picture + banner). nullptr = default appearance.
    const Appearance* appearance = nullptr;
    const std::unordered_map<std::string, unsigned int>* profileTextures = nullptr;
};

// "Play" page (client/play_menu.cpp). Drawn inside the main menu window between `left` and `right` (pixels).
struct PlayPageResult {
    MenuAction action = MenuAction::None;
    bool back = false;
};
PlayPageResult drawPlayPage(const MainMenuData& data, float left, float top, float right);

// Player profile page: choose profile picture, banner, skin, and accessories.
struct ProfileMenuData {
    const Values* values = nullptr;
    const Progress* progress = nullptr; // nullptr = all unlocked (no save)
    Appearance* appearance = nullptr;   // current selection; modified directly
    std::string name;                   // name on the card
    bool online = false;
    const std::unordered_map<std::string, unsigned int>* textures = nullptr;
    float* yaw = nullptr;               // figure rotation in 3D preview (drag with mouse)
};
struct ProfileMenuResult {
    bool close = false;   // "Back" or Esc
    bool changed = false; // selection changed (save)
    bool account = false; // ACCOUNT / LOGIN button
    std::vector<std::string> seen; // "NEW" badges just viewed by the player
};

// Login & Account window (Login, Register, Play Offline, Logout).
struct AccountMenuData {
    bool loggedIn = false;
    bool working = false;
    bool atStartup = false; // true = directly at startup (shows "Play Offline" instead of "Back")
    std::string accountName;
    std::string statusText;
    std::string error;
    std::string apiUrl; // currently saved server address (prefills input field on open)
};

struct AccountMenuResult {
    bool login = false;
    bool registerAccount = false;
    bool logout = false;
    bool playOffline = false;
    bool close = false;
    std::string name;
    std::string password;
    std::string apiUrl; // entered server address (trimmed, with "https://" if scheme missing)
};

struct PauseData {
    bool coop = false;        // in co-op the game keeps running
    bool roundRunning = false; // wave mode, round not yet over
    bool sandbox = false;     // sandbox active (offers direct access to sandbox menu)
    std::string location;     // e.g. "Wave Mode · Wave 3"
};

struct SandboxData {
    int currentWave = 0;
    WavePhase phase = WavePhase::Prep;
    int enemiesAlive = 0;
    int enemiesRemaining = 0;
    bool wavesPaused = false;
    bool invulnerable = false;
    bool overdriveActive = false;
    ChaosMutator overdriveMutator1 = ChaosMutator::None;
    ChaosMutator overdriveMutator2 = ChaosMutator::None;
    MidWaveEvent overdriveMidEvent = MidWaveEvent::None;
    int overdriveUpgradeTiers = 0;
    // v4.0 Operation Fortress sandbox status
    bool fortressMode = false;
    int fortressCash = 0;
    int fortressSectorsUnlocked = 0;
    int fortressDamagedPads = 0;
    bool fortressBaseInvulnerable = false;
};

struct SandboxResult {
    bool close = false;
    bool openWorkbench = false;
    int startWave = 0;        // > 0: cleanly start this wave
    bool nextWave = false;
    bool toggleWavesPause = false;
    int spawnEnemy = -1;      // >= 0: EnemyType as int
    int spawnCount = 1;       // 1, 3, or 5 (Enemies tab spawn multiplier)
    bool clearAllEnemies = false;
    bool toggleInvulnerable = false;
    bool healAndPlates = false;
    bool ammoAndGrenades = false;
    bool allKillstreaks = false;
    // v3.0 Overdrive (M1/M2 sandbox hooks)
    bool toggleOverdrive = false;
    bool cycleMutator1 = false;
    bool cycleMutator2 = false;
    bool cycleMidEvent = false;
    bool grantNextUpgrade = false;
    bool triggerUpgradeDraft = false;
    bool triggerEvacVote = false;
    bool startEvac = false;
    bool spawnMysteryCrate = false;
    int spawnMysteryForce = 0; // 0=random, 1=treat, 2=trick
    bool startDuel = false;
    bool grantCrown = false;
    bool armNuke = false;
    bool triggerVexMode = false;
    bool triggerDictator = false;
    bool resetOverdrive = false;
    // v4.0 Operation Fortress sandbox tools
    bool fortressAddCash = false;
    bool fortressUnlockAllSectors = false;
    bool fortressRepairAllPads = false;
    bool fortressToggleBaseInvulnerable = false;
};

// Which sounds the menu triggers this frame (main program plays them).
struct MenuSounds {
    bool hover = false; // mouse entered a new button or row
    bool click = false; // something was clicked
};

// The 4 views of the workbench (Loadout Home -> Switcher / Modify / Skins).
enum class WorkbenchPage : int {
    Loadout = 0,        // View 1: Loadout main menu (always home)
    WeaponSwitcher = 1, // View 2: Weapon switcher with text categories
    Modify = 2,         // View 3: Weapon modify (tactical blueprint)
    Skins = 3,          // View 4: Skins & charms (visual catalog dock)
};

// Slots on the Loadout page that open the shared picker: equipment 0..2, perks 3..5, killstreaks 6..8.
inline constexpr int GEAR_EQUIPMENT = 0;
inline constexpr int GEAR_PERK = 3;
inline constexpr int GEAR_KILLSTREAK = 6;

// What the workbench needs for drawing. Loadout and BuildStore are modified directly.
struct WorkbenchData {
    const Values* values = nullptr;
    Loadout* loadout = nullptr;
    WeaponClass* weapon = nullptr;     // weapon currently shown and modified
    BuildStore* store = nullptr;
    WorkbenchView* view = nullptr;     // rotation and zoom of the weapon
    bool inRange = false;
    bool inWaveMode = false;
    const Progress* progress = nullptr; // nullptr = all unlocked (sandbox, test runs)
    bool sandbox = false;
    bool pvpMode = false;               // opened from 1v1 PvP lobby: hide banned/inactive PvE items & sections
    // Where weapon slots currently lie on screen (in pixels).
    float slotX[SLOT_COUNT] = {}, slotY[SLOT_COUNT] = {};
    bool slotVisible[SLOT_COUNT] = {};
    float weaponCenterY = 0.0f;

    // Only for tests with real inputs: workbench records clickable coordinates here.
    struct Coord {
        std::string name;
        float x = 0.0f, y = 0.0f;
    };
    bool recordCoords = false;
    std::vector<Coord> coords;
    bool fromMainMenu = false; // opened from main menu (only "Back" available)
    bool testButton = false;   // offer "Test in Range" button
    int placeholderWeapons = 0; // extra placeholder rows per weapon category (for test images)
    std::string testPreviewPart; // simulate hovering over this part in active slot (empty = off, "-" = empty slot)
    bool testPopoverOpen = false;
    bool testAllStats = false;
    bool testCharms = false;
    bool displayOnly = false; // during 0.15 s fade-out: draw only, no clicks/camera
    const std::unordered_map<std::string, unsigned int>* skinPreviews = nullptr;
    const KeyBindings* keys = nullptr; // player's actual key bindings for killstreak slots
};

struct WorkbenchResult {
    bool close = false;        // resume game
    bool range = false;        // switch to firing range
    bool testmap = false;      // switch to testmap
    bool waves = false;        // start a new round in wave mode
    bool quit = false;
    bool buildChanged = false; // a part was attached or detached
    bool storeChanged = false; // a preset slot was auto-saved, added, or deleted
    bool storeAdded = false;   // a new loadout slot was added via "+"
    bool storeDeleted = false; // a loadout slot was deleted (red trash, second click)
    bool rangeTest = false;    // "Test in Range": go to range with this build, B brings back
    bool installed = false;    // a part was just attached (brief install animation + click)
    int installedSlot = -1;
    // Preview: mouse points at a part (or "empty"); center weapon should show it.
    bool previewActive = false;
    int previewSlot = -1;
    std::string previewPart;
    // Preview in weapon switcher: show hovered/highlighted weapon live in 3D without equipping yet.
    bool previewWeaponActive = false;
    WeaponClass previewWeapon = WeaponClass::AssaultRifle;
    // Newly unlocked items just viewed by the player: "NEW" badge disappears (keys as in core/progress.h).
    std::vector<std::string> seen;
};

// Progress menu: Overview, Weapons, Statistics. Read-only display.
struct ProgressMenuData {
    const Values* values = nullptr;
    const Progress* progress = nullptr; // nullptr = no save
    bool sandbox = false;               // sandbox or co-op with "all unlocked": nothing is counted
    int today = 0;                      // day number (when new weekly challenges appear)
    bool inCoop = false;                // in co-op the round continues behind the menu
};
struct ProgressMenuResult {
    bool close = false; // "Back" pressed
};

// Results screen at the end of a wave-mode round.
struct ResultsData {
    int wave = 0;
    float time = 0.0f; // seconds
    int kills = 0, headshots = 0, shots = 0, hits = 0, xp = 0;
    int bestStreak = 0;
    std::array<int, MEDAL_COUNT> medals{};
    const Values* values = nullptr;
    const Progress* before = nullptr; // state at start of round
    const Progress* after = nullptr;
    std::vector<std::string> messages; // what happened in this round
    bool toMainMenu = false;           // last button says "Main Menu" instead of "Quit"
    float longestShot = 0.0f;          // longest hit of the round in meters
    int damage = 0;                    // damage dealt to enemies this round
    std::vector<NextGoal> goals;       // goals closest to completion (closest first)
    // Co-op: team table in results
    bool coop = false;
    std::string ownName;
    int ownRevives = 0;
    int ownAssists = 0;
    int ownSaviorKills = 0;
    int ownExplosionKills = 0;
    int ownSpecialistKills = 0;
    int ownDamageTaken = 0;
    std::vector<TeammateState> team;
    Appearance ownProfile;
    std::array<Appearance, MAX_COOP_PLAYERS> teamProfile;
    bool hardcore = false;
    bool evacVictory = false;
    int evacBonusXp = 0;
    int ownDuelWins = 0;
    int ownMysteryCrates = 0;
    int ownMaxCrownStacks = 0;
    // v4.0 Operation Fortress round award stats (own + per-slot teammate)
    int ownFortressStructures = 0;
    int ownFortressKills = 0;
    int ownHeavyCannonKills = 0;
    std::array<int, MAX_COOP_PLAYERS> teamFortressStructures{};
    std::array<int, MAX_COOP_PLAYERS> teamFortressKills{};
    std::array<int, MAX_COOP_PLAYERS> teamHeavyCannonKills{};
    bool fortressBaseDestroyed = false;
    int fortressDestroyedSector = -1;
    bool fortressVictory = false;
    bool fortressEndless = false;
    // 1v1 PvP match results
    bool isPvp1v1 = false;
    int pvpOwnScore = 0;
    int pvpEnemyScore = 0;
    int pvpDeaths = 0;
    bool pvpWon = false;
    bool pvpCancelled = false;
    bool pvpMirrorRandom = false;
    bool pvpOwnRematchVoted = false;
    bool pvpEnemyRematchVoted = false;
    bool pvpOpponentPresent = false;
    std::string pvpOpponentName;
};
struct ResultsResult {
    bool again = false, workbench = false, quit = false, returnToLobby = false, rematch = false;
    bool levelSound = false; // an XP bar crossed a level in this frame (play sound)
};

// First-run setup result.
struct FirstRunResult {
    bool changed = false; // a value was adjusted (takes effect immediately)
    bool done = false;    // "Let's Go": proceed to main menu
};

class Menu {
public:
    void start(int windowHeight, int font = 0, int accent = 0);
    void updateScale(int windowHeight, int accent);
    void setAccent(int accent);
    void shutdown();

    void begin();
    // Scales overall menu opacity (incl. ImDrawList elements) for smooth 0.15 s transitions.
    // Applies to current frame until end() (debug window unaffected).
    void setUiAlpha(float alpha, bool interactive = true);
    void end();

    MenuAction drawMainMenu(const MainMenuData& data);
    MenuAction drawPause(const PauseData& data);
    SandboxResult drawSandbox(const SandboxData& data);
    void setSandboxTab(int tab);
    int sandboxTab() const { return sandboxTab_; }
    FirstRunResult drawFirstRun(Settings& s);
    AccountMenuResult drawAccount(const AccountMenuData& data);
    void clearAccountPasswords();
    ProfileMenuResult drawProfile(const ProfileMenuData& data);
    void openProfile(int tab = 0, int slot = 0);
    int profileTab() const { return profileTab_; }
    Appearance profilePreview(const Appearance& selection) const;
    bool isPromptOpen() const { return prompt_ != 0; }
    void closePrompt() { prompt_ = 0; }
    void resetMainMenu() { mainPage_ = 0; }
    void showMainMenuPage(int page) { mainPage_ = page >= 1 ? 1 : 0; }
    int mainMenuPage() const { return mainPage_; }
    void openQuitPrompt() { prompt_ = 1; }
    MenuSounds consumeSounds();

    MenuResult drawSettings(Settings& settings, const SettingsData& data);
    void setSettingsTab(int tab) { settingsTab_ = tab; }
    void setAccountTab(int tab) { accountTab_ = tab == 1 ? 1 : 0; } // 0 = Login, 1 = Create Account
    bool settingsCapturesEsc() const {
        return waitingKey_ >= 0 || conflictTarget_ >= 0 || settingsResetPrompt_ || displayConfirmOpen_;
    }
    bool isDisplayConfirmActive() const { return displayConfirmOpen_; }
    double displayConfirmRemaining() const { return displayConfirmRem_; }
    void startDisplayConfirm(int oldMode, int oldWidth, int oldHeight);
    void clearSettingsState();
    void openTestKeyConflict();
    void openTestResetPrompt();

    CoopConnectResult drawCoopConnect(Settings& settings, bool connecting, const std::string& status,
                                      const std::string& error, bool backToMainMenu,
                                      const CoopOnlineData* online = nullptr, bool pvpMode = false,
                                      bool fortressMode = false);
    CoopLobbyResult drawCoopLobby(const CoopLobbyData& data);
    ServerStatus coopServerStatus() const { return coopServer_.shown; }
    SoundTestResult drawSoundTest(Audio& audio, Settings& settings, float currentReverb,
                                  int ambientZone, bool musicPreview);
    void drawDebug(const std::vector<std::string>& lines);
    WorkbenchResult drawWorkbench(WorkbenchData& data);
    ResultsResult drawResults(const ResultsData& data);

    int workbenchSlot() const { return slot_; }
    void setWorkbenchSlot(int slot) { slot_ = slot; }
    WorkbenchPage workbenchPage() const { return workbenchPage_; }
    void setWorkbenchPage(WorkbenchPage page);
    void openWorkbenchFresh();
    bool workbenchHandleEsc();
    int workbenchSwitcherSlot() const { return switcherSlot_; }
    void setWorkbenchSwitcherSlot(int slot);
    void setWorkbenchPopoverOpen(bool open) { workbenchPopoverOpen_ = open; }
    void setWorkbenchAllStats(bool open) { workbenchAllStatsOpen_ = open; }
    void setWorkbenchCharms(bool on) { workbenchCharmMode_ = on; }
    void setWorkbenchGearSelect(int gearSlot) { openGearSlot_ = gearSlot; }
    bool workbenchCharmMode() const { return workbenchCharmMode_; }
    void setWorkbenchTab(int tab) { setWorkbenchPage(tab == 1 ? WorkbenchPage::Loadout : WorkbenchPage::Modify); }
    ProgressMenuResult drawProgress(const ProgressMenuData& data);
    void setProgressTab(int tab) { progressTab_ = tab; }
    void setProgressWeapon(int weapon) { progressWeapon_ = weapon; }
    void armDelete(int slot);
    int workbenchTab() const {
        return (workbenchPage_ == WorkbenchPage::Modify || workbenchPage_ == WorkbenchPage::Skins) ? 0 : 1;
    }
    bool workbenchUiHidden() const { return workbenchUiHidden_; }
    void setWorkbenchUiHidden(bool off) { workbenchUiHidden_ = off; }

private:
    int drawPrompt(const char* title, const char* text, const char* yes, const char* no);

    struct ServerRow {
        ServerQuery query;
        ServerStatus shown;
        double queriedAt = -1000.0;
    };
    void updateServerRow(ServerRow& row, const std::string& address, int port, double now, double earliest);
    ServerRow coopServer_;
    std::array<ServerRow, COOP_FAVORITES_MAX> coopFavorite_;
    double coopEditedAt_ = -1000.0;
    char coopFavoriteName_[32] = {};

    bool ready_ = false;
    float scale_ = 1.0f;
    float uiAlpha_ = 1.0f;
    bool uiInteractive_ = true;
    int mainPage_ = 0; // Main menu: 0 = main list, 1 = "Play"
    int prompt_ = 0;   // open prompt: 0 none, 1 quit game, 2 to main menu, 3 end round
    unsigned int prevHover_ = 0;
    MenuSounds sounds_;
    // Settings
    int settingsTab_ = 0; // 0 = Controls, 1 = Video, 2 = Audio, 3 = Display
    int waitingKey_ = -1;
    int waitingKeySkip_ = 0;
    int conflictTarget_ = -1;
    int conflictOther_ = -1;
    int conflictCode_ = 0;
    bool settingsResetPrompt_ = false;
    bool displayConfirmOpen_ = false;
    double displayConfirmRem_ = 0.0;
    int displayOldMode_ = 0;
    int displayOldWidth_ = 0;
    int displayOldHeight_ = 0;
    int slot_ = 0;
    WorkbenchPage workbenchPage_ = WorkbenchPage::Loadout;
    int switcherSlot_ = 0;
    int switcherCategory_ = -1;
    int switcherSelectedWeapon_ = -1;
    int activeLoadoutTab_ = 0;
    int openGearSlot_ = -1; // Loadout: slot with open picker (GEAR_* + index)
    bool workbenchPopoverOpen_ = false;
    bool workbenchAllStatsOpen_ = false;
    int skinCategoryFilter_ = -1;
    bool workbenchCharmMode_ = false;
    std::string workbenchSkinSelectedId_;
    bool workbenchUiHidden_ = false;
    std::uint64_t randomBuildCounter_ = 1;
    int deleteArmed_ = -1;
    double deleteArmedSince_ = 0.0;
    int progressTab_ = 0;
    int progressWeapon_ = -1;
    int progressCamoFilter_ = -1;
    int resultsLastFrame_ = -10;
    double resultsStart_ = 0.0;
    std::array<int, 1 + WEAPON_COUNT> resultsLevel_{};
    std::array<double, 1 + WEAPON_COUNT> resultsLevelUpAt_{};
    // Account & online room inputs
    int accountTab_ = 0; // 0 = Login, 1 = Create Account
    char accountName_[24] = {};
    char accountPassword_[130] = {};
    char accountPassword2_[130] = {};
    char accountApi_[256] = {};
    std::string accountLocalError_;
    char coopRoomCode_[8] = {};
    bool coopRoomPrivate_ = false;
    double coopRoomsQueriedAt_ = -1000.0;
    char settingsAccountName_[24] = {};
    std::string settingsAccountNameLast_;
    std::string settingsAccountError_;
    int sandboxWave_ = 1;
    int sandboxTab_ = 0;        // 0 = Waves, 1 = Enemies, 2 = Player, 3 = Overdrive
    int sandboxSpawnCount_ = 1; // 1, 3, or 5
    // Player profile
    int profileTab_ = 0; // 0 = Picture, 1 = Banner, 2 = Skin, 3 = Accessories
    int profileSlot_ = 0; // Accessories: 0 = Head, 1 = Face, 2 = Back
    bool profilePreviewOn_ = false;
    int profilePreviewKind_ = 0;
    int profilePreviewSlot_ = 0;
    std::string profilePreviewId_;
};

} // namespace milly
