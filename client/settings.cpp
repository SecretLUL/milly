#include "client/settings.h"

#include "client/text.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace milly {

void applyGraphicsQuality(Settings& s, int level) {
    switch (level) {
    case GRAPHICS_LOW:
        s.graphicsQuality = GRAPHICS_LOW;
        s.shadowResolution = 1024;
        s.distantShadows = false;
        s.msaa = 1;
        s.effectDensity = 0;
        s.postEffects = false;
        s.ssao = false;
        s.renderScalePercent = 85;
        return;
    case GRAPHICS_MEDIUM:
        s.graphicsQuality = GRAPHICS_MEDIUM;
        s.shadowResolution = 2048;
        s.distantShadows = true;
        s.msaa = 2;
        s.effectDensity = 1;
        s.postEffects = true;
        s.ssao = false;
        s.renderScalePercent = 100;
        return;
    case GRAPHICS_ULTRA:
        s.graphicsQuality = GRAPHICS_ULTRA;
        s.shadowResolution = 4096;
        s.distantShadows = true;
        s.msaa = 4;
        s.effectDensity = 2;
        s.postEffects = true;
        s.ssao = true;
        s.renderScalePercent = 100;
        return;
    case GRAPHICS_HIGH:
    default:
        s.graphicsQuality = GRAPHICS_HIGH;
        s.shadowResolution = 2048;
        s.distantShadows = true;
        s.msaa = 4;
        s.effectDensity = 2;
        s.postEffects = true;
        s.ssao = true;
        s.renderScalePercent = 100;
        return;
    }
}

int detectGraphicsQuality(const Settings& s) {
    for (int level = GRAPHICS_LOW; level <= GRAPHICS_ULTRA; ++level) {
        Settings cmp;
        applyGraphicsQuality(cmp, level);
        if (s.shadowResolution == cmp.shadowResolution && s.distantShadows == cmp.distantShadows &&
            s.msaa == cmp.msaa && s.effectDensity == cmp.effectDensity &&
            s.postEffects == cmp.postEffects && s.ssao == cmp.ssao &&
            s.renderScalePercent == cmp.renderScalePercent) {
            return level;
        }
    }
    return GRAPHICS_CUSTOM;
}

const char* graphicsQualityName(int level) {
    switch (level) {
    case GRAPHICS_LOW: return T("settings.graphics_low", "Low");
    case GRAPHICS_MEDIUM: return T("settings.graphics_medium", "Medium");
    case GRAPHICS_HIGH: return T("settings.graphics_high", "High");
    case GRAPHICS_ULTRA: return T("settings.graphics_ultra", "Ultra");
    default: return T("settings.graphics_custom", "Custom");
    }
}

const char* windowModeName(int mode) {
    switch (mode) {
    case WINDOW_FULLSCREEN: return T("settings.window_fullscreen", "Fullscreen");
    case WINDOW_BORDERLESS: return T("settings.window_borderless", "Borderless Window");
    case WINDOW_WINDOWED: return T("settings.window_windowed", "Window");
    default: return T("settings.window_borderless", "Borderless Window");
    }
}

const char* crosshairShapeName(int shape) {
    switch (shape) {
    case CROSSHAIR_CROSS: return T("settings.cross", "Cross");
    case CROSSHAIR_DOT: return T("settings.dot", "Dot");
    case CROSSHAIR_T_SHAPE: return T("settings.t_shape", "T-Shape");
    case CROSSHAIR_CIRCLE: return T("settings.circle", "Circle");
    default: return T("settings.cross", "Cross");
    }
}

const char* crosshairColorName(int color) {
    switch (color) {
    case 0: return T("settings.white", "White");
    case 1: return T("settings.green", "Green");
    case 2: return T("settings.cyan", "Cyan");
    case 3: return T("settings.yellow", "Yellow");
    case 4: return T("settings.red", "Red");
    case 5: return T("settings.amber", "Amber");
    case 6: return T("settings.neon_green", "Neon Green");
    case 7: return T("settings.magenta", "Magenta");
    case 8: return T("settings.orange", "Orange");
    case 9: return T("settings.violet", "Violet");
    case 10: return T("settings.light_blue", "Light Blue");
    case 11: return T("settings.black", "Black");
    default: return T("settings.white", "White");
    }
}

unsigned int crosshairColorRgb(int color) {
    switch (color) {
    case 1: return 0x4CE664;
    case 2: return 0x45E6F5;
    case 3: return 0xFFE048;
    case 4: return 0xFF453A;
    case 5: return 0xF2A93B;
    case 6: return 0x9BFF26;
    case 7: return 0xFF4FD8;
    case 8: return 0xFF8A2B;
    case 9: return 0xB26BFF;
    case 10: return 0x5CA8FF;
    case 11: return 0x14161A;
    case 0:
    default: return 0xF5F5F5;
    }
}

const char* perfOverlayName(int mode) {
    switch (mode) {
    case PERF_FPS: return T("settings.fps_only", "FPS only");
    case PERF_FULL: return T("settings.fps_frame_time_ping", "FPS + frame time + ping");
    case PERF_OFF:
    default: return T("common.off", "Off");
    }
}

void resetDefaultControls(Settings& s) {
    const Settings def;
    s.mouseSensitivity = def.mouseSensitivity;
    s.adsSensitivity = def.adsSensitivity;
    s.adsMonitorCoeff = def.adsMonitorCoeff;
    s.zoomSensitivity.clear();
    s.invertMouse = def.invertMouse;
    s.toggleAds = def.toggleAds;
    s.toggleCrouch = def.toggleCrouch;
    s.toggleSprint = def.toggleSprint;
    s.keys = def.keys;
}

void resetDefaultVideo(Settings& s) {
    const Settings def;
    s.windowMode = def.windowMode;
    s.resolutionWidth = def.resolutionWidth;
    s.resolutionHeight = def.resolutionHeight;
    s.fov = def.fov;
    s.brightness = def.brightness;
    s.fpsLimit = def.fpsLimit;
    s.vsync = def.vsync;
    applyGraphicsQuality(s, def.graphicsQuality);
}

void resetDefaultAudio(Settings& s) {
    const Settings def;
    s.masterVolume = def.masterVolume;
    s.sfxVolume = def.sfxVolume;
    s.hitVolume = def.hitVolume;
    s.musicVolume = def.musicVolume;
    s.menuVolume = def.menuVolume;
    s.muteInBackground = def.muteInBackground;
    s.subtitles = def.subtitles;
    s.overdriveMusic = def.overdriveMusic;
    s.audioDevice = def.audioDevice;
}

void resetDefaultDisplay(Settings& s) {
    const Settings def;
    s.crosshairShape = def.crosshairShape;
    s.crosshairColor = def.crosshairColor;
    s.crosshairSize = def.crosshairSize;
    s.crosshairDot = def.crosshairDot;
    s.crosshairOutline = def.crosshairOutline;
    s.crosshairOutlineThickness = def.crosshairOutlineThickness;
    s.hitmarkerEnabled = def.hitmarkerEnabled;
    s.damageNumbers = def.damageNumbers;
    s.killFeedEnabled = def.killFeedEnabled;
    s.compassEnabled = def.compassEnabled;
    s.blood = def.blood;
    s.cameraShake = def.cameraShake;
    s.hudScale = def.hudScale;
    s.progressRing = def.progressRing;
    s.perfOverlay = def.perfOverlay;
}

void Settings::clamp() {
    mouseSensitivity = std::clamp(mouseSensitivity, 0.1f, 5.0f);
    adsSensitivity = std::clamp(adsSensitivity, 0.1f, 3.0f);
    adsMonitorCoeff = std::clamp(adsMonitorCoeff, MIN_ADS_MONITOR_COEFF, MAX_ADS_MONITOR_COEFF);
    for (auto it = zoomSensitivity.begin(); it != zoomSensitivity.end();) {
        if (it->first < 10 || it->first > 400) {
            it = zoomSensitivity.erase(it);
        } else {
            it->second = std::clamp(it->second, 0.1f, 3.0f);
            ++it;
        }
    }
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
        int& code = keys[static_cast<std::size_t>(i)];
        if (code <= 0 || code > KEY_CODE_WHEEL_DOWN) code = defaultKey(static_cast<KeyAction>(i));
    }

    windowMode = std::clamp(windowMode, WINDOW_FULLSCREEN, WINDOW_WINDOWED);
    if (resolutionWidth <= 0 || resolutionHeight <= 0) {
        resolutionWidth = 0;
        resolutionHeight = 0;
    } else {
        resolutionWidth = std::clamp(resolutionWidth, 800, 7680);
        resolutionHeight = std::clamp(resolutionHeight, 600, 4320);
    }
    fov = std::clamp(fov, 90.0f, 140.0f);
    brightness = std::clamp(brightness, 0.5f, 1.5f);
    fpsLimit = fpsLimit <= 0 ? 0 : std::clamp(fpsLimit, 30, 1000);

    if (shadowResolution <= 1024) shadowResolution = 1024;
    else if (shadowResolution <= 2048) shadowResolution = 2048;
    else shadowResolution = 4096;

    if (msaa <= 1) msaa = 1;
    else if (msaa <= 2) msaa = 2;
    else msaa = 4;

    effectDensity = std::clamp(effectDensity, 0, 2);
    blood = std::clamp(blood, 0, 2);
    renderScalePercent = std::clamp(((renderScalePercent + 2) / 5) * 5, 50, 100);
    graphicsQuality = detectGraphicsQuality(*this);

    masterVolume = std::clamp(masterVolume, 0.0f, 1.0f);
    sfxVolume = std::clamp(sfxVolume, 0.0f, 1.0f);
    hitVolume = std::clamp(hitVolume, 0.0f, 1.0f);
    musicVolume = std::clamp(musicVolume, 0.0f, 1.0f);
    menuVolume = std::clamp(menuVolume, 0.0f, 1.0f);

    crosshairShape = std::clamp(crosshairShape, 0, CROSSHAIR_SHAPES - 1);
    crosshairColor = std::clamp(crosshairColor, 0, CROSSHAIR_COLORS - 1);
    crosshairSize = std::clamp(crosshairSize, 0.5f, 2.0f);
    crosshairOutlineThickness = std::clamp(crosshairOutlineThickness, 0.5f, 3.0f);
    cameraShake = std::clamp(cameraShake, 0.0f, 1.5f);
    hudScale = std::clamp(hudScale, 0.75f, 1.50f);
    perfOverlay = std::clamp(perfOverlay, PERF_OFF, PERF_FULL);

    font = std::clamp(font, 0, 2);
    accent = std::clamp(accent, 0, 2);
    playMode = std::clamp(playMode, 0, PLAY_MODE_COUNT - 1);
    playParty = std::clamp(playParty, 0, PLAY_PARTY_COUNT - 1);
    if (language != "de") language = "en";
    if (playerName.empty()) playerName = "Player";
    if (static_cast<int>(coopFavorites.size()) > COOP_FAVORITES_MAX) coopFavorites.resize(COOP_FAVORITES_MAX);
    for (CoopFavorite& f : coopFavorites) {
        f.port = std::clamp(f.port, 1, 65535);
        if (f.name.empty()) f.name = f.address;
    }
    if (playerName.size() > 24) playerName.resize(24);
    coopServerMode = std::clamp(coopServerMode, COOP_MODE_OFFICIAL, COOP_MODE_SELF_HOSTED);
    if (coopServer.empty()) coopServer = "127.0.0.1";
    coopPort = std::clamp(coopPort, 1, 65535);
}

std::string Settings::activeCoopServer() const {
    return coopServerMode == COOP_MODE_OFFICIAL ? std::string(OFFICIAL_SERVER_HOST) : coopServer;
}

int Settings::activeCoopPort() const {
    return coopServerMode == COOP_MODE_OFFICIAL ? OFFICIAL_SERVER_PORT : coopPort;
}

namespace {

std::string stripQuotes(std::string value) {
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') return value.substr(1, value.size() - 2);
    return value;
}

std::string sanitizeText(std::string text) {
    text.erase(std::remove_if(text.begin(), text.end(),
                              [](char c) { return c == '"' || c == '#' || c == '\n' || c == '\r'; }),
               text.end());
    return text;
}

} // namespace

Settings loadSettings(const std::string& file) {
    Settings s;
    std::ifstream in(file);
    std::string line;
    bool presetRead = false;
    bool individualGraphicsRead = false;
    bool weaponKnifeKeyRead = false;
    int readPreset = GRAPHICS_HIGH;
    while (std::getline(in, line)) {
        // Simple format: "name = value", comments with #.
        // For quoted strings, only strip comments after the closing quote.
        bool inQuotes = false;
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '"') inQuotes = !inQuotes;
            else if (line[i] == '#' && !inQuotes) {
                line.erase(i);
                break;
            }
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string name = line.substr(0, eq), value = line.substr(eq + 1);
        auto trim = [](std::string& text) {
            const std::size_t a = text.find_first_not_of(" \t\r"), b = text.find_last_not_of(" \t\r");
            text = a == std::string::npos ? std::string() : text.substr(a, b - a + 1);
        };
        trim(name);
        trim(value);
        if (value.empty()) continue;

        const float num = static_cast<float>(std::atof(value.c_str()));
        const std::string text = stripQuotes(value);

        // --- Controls ---
        if (name == "mouse_sensitivity") s.mouseSensitivity = num;
        else if (name == "ads_sensitivity") s.adsSensitivity = num;
        else if (name == "ads_monitor_coeff") s.adsMonitorCoeff = num;
        else if (name.rfind("zoom_sensitivity_", 0) == 0) {
            const int key = parseZoomKeyFromTomlName(name.substr(17));
            char* end = nullptr;
            const float f = std::strtof(value.c_str(), &end);
            if (key >= 10 && end != value.c_str()) {
                s.zoomSensitivity[key] = f;
            }
        }
        else if (name == "invert_mouse") s.invertMouse = value == "true";
        else if (name == "toggle_aim") s.toggleAds = value == "true";
        else if (name == "toggle_crouch") s.toggleCrouch = value == "true";
        else if (name == "toggle_sprint") s.toggleSprint = value == "true";
        else if (name.rfind("key_", 0) == 0) {
            const std::string id = name.substr(4);
            if (id == "weapon_knife") weaponKnifeKeyRead = true;
            for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
                if (id == actionId(static_cast<KeyAction>(i))) {
                    const int code = keyCodeFromText(text);
                    if (code > 0) s.keys[static_cast<std::size_t>(i)] = code;
                    break;
                }
            }
        }
        // --- Video ---
        else if (name == "window_mode" || name == "fenster_modus") {
            if (text == "fullscreen" || text == "0") s.windowMode = WINDOW_FULLSCREEN;
            else if (text == "borderless" || text == "1") s.windowMode = WINDOW_BORDERLESS;
            else if (text == "window" || text == "2") s.windowMode = WINDOW_WINDOWED;
        } else if (name == "resolution_width") s.resolutionWidth = static_cast<int>(num);
        else if (name == "resolution_height") s.resolutionHeight = static_cast<int>(num);
        else if (name == "fov") s.fov = num;
        else if (name == "brightness") s.brightness = num;
        else if (name == "fps_limit") s.fpsLimit = static_cast<int>(num);
        else if (name == "vsync") s.vsync = value == "true";
        else if (name == "graphics_preset") {
            presetRead = true;
            if (text == "low" || text == "0") readPreset = GRAPHICS_LOW;
            else if (text == "medium" || text == "1") readPreset = GRAPHICS_MEDIUM;
            else if (text == "high" || text == "2") readPreset = GRAPHICS_HIGH;
            else if (text == "ultra" || text == "3") readPreset = GRAPHICS_ULTRA;
            else readPreset = GRAPHICS_CUSTOM;
            if (readPreset <= GRAPHICS_ULTRA && !individualGraphicsRead) applyGraphicsQuality(s, readPreset);
        } else if (name == "shadow_resolution") {
            s.shadowResolution = static_cast<int>(num);
            individualGraphicsRead = true;
        } else if (name == "far_shadows") {
            s.distantShadows = value == "true";
            individualGraphicsRead = true;
        } else if (name == "msaa") {
            s.msaa = static_cast<int>(num);
            individualGraphicsRead = true;
        } else if (name == "effect_quality") {
            s.effectDensity = static_cast<int>(num);
            individualGraphicsRead = true;
        } else if (name == "post_effects") {
            s.postEffects = value == "true";
            individualGraphicsRead = true;
        } else if (name == "ssao") {
            s.ssao = value == "true";
            individualGraphicsRead = true;
        } else if (name == "render_scale_percent") {
            s.renderScalePercent = static_cast<int>(num);
            individualGraphicsRead = true;
        }
        // --- Audio ---
        else if (name == "volume") s.masterVolume = num;
        else if (name == "volume_effects") s.sfxVolume = num;
        else if (name == "volume_hits") s.hitVolume = num;
        else if (name == "volume_music") s.musicVolume = num;
        else if (name == "volume_menu") s.menuVolume = num;
        else if (name == "mute_in_background") s.muteInBackground = value == "true";
        else if (name == "subtitles") s.subtitles = value == "true";
        else if (name == "overdrive_music") s.overdriveMusic = value == "true";
        else if (name == "audio_device" || name == "ton_geraet") s.audioDevice = text;
        // --- Display ---
        else if (name == "crosshair_shape" || name == "fadenkreuz_form") {
            if (text == "cross" || text == "0") s.crosshairShape = CROSSHAIR_CROSS;
            else if (text == "dot" || text == "1") s.crosshairShape = CROSSHAIR_DOT;
            else if (text == "t_shape" || text == "tform" || text == "2") s.crosshairShape = CROSSHAIR_T_SHAPE;
            else if (text == "circle" || text == "3") s.crosshairShape = CROSSHAIR_CIRCLE;
        } else if (name == "crosshair_color") s.crosshairColor = static_cast<int>(num);
        else if (name == "crosshair_size") s.crosshairSize = num;
        // Legacy setting (removed): crosshair gap always reflects actual weapon spread.
        else if (name == "crosshair_gap") { /* intentionally ignored */ }
        else if (name == "crosshair_dot") s.crosshairDot = value == "true";
        // Legacy switch (removed): dynamic crosshair is always enabled for normal weapons.
        else if (name == "crosshair_dynamic") { /* intentionally ignored */ }
        else if (name == "crosshair_outline") s.crosshairOutline = value == "true";
        else if (name == "crosshair_outline_thickness") s.crosshairOutlineThickness = num;
        else if (name == "hitmarker") s.hitmarkerEnabled = value == "true";
        else if (name == "damage_numbers") s.damageNumbers = value == "true";
        else if (name == "kill_feed") s.killFeedEnabled = value == "true";
        else if (name == "compass") s.compassEnabled = value == "true";
        else if (name == "blood") s.blood = static_cast<int>(num);
        // Legacy switch (before M5d): "off" stays off, "on" becomes the new default.
        else if (name == "hit_cloud") { if (value != "true") s.blood = 0; }
        else if (name == "camera_shake") s.cameraShake = num;
        else if (name == "hud_scale") s.hudScale = num;
        else if (name == "progress_ring") s.progressRing = value == "true";
        else if (name == "perf_overlay") s.perfOverlay = static_cast<int>(num);
        // --- Appearance & Co-op ---
        else if (name == "font") s.font = static_cast<int>(num);
        else if (name == "accent") s.accent = static_cast<int>(num);
        else if (name == "play_mode") s.playMode = static_cast<int>(num);
        else if (name == "play_party") s.playParty = static_cast<int>(num);
        else if (name == "language" || name == "sprache") s.language = text;
        // Offline has no custom player name (always default "Player"); online names come from the account server.
        else if (name == "player_name") { /* intentionally ignored */ }
        else if (name == "coop_server_mode") {
            s.coopServerMode = (text == "self_hosted" || text == "1") ? COOP_MODE_SELF_HOSTED : COOP_MODE_OFFICIAL;
        }
        else if (name == "coop_server" || name == "koop_server") s.coopServer = text;
        else if (name == "coop_port") s.coopPort = static_cast<int>(num);
        else if (name == "account_api" || name == "konto_api") s.accountApi = text;
        else if (name == "diagnostics_reports") s.diagnosticsReports = value == "true";
        else if (name == "coop_favorites") {
            // File explicitly lists favorites: use its list (even if empty) instead of defaults.
            s.coopFavorites.clear();
        } else if (name.rfind("coop_favorite_", 0) == 0) {
            // "Name;Address;Port"
            const std::size_t second = text.rfind(';');
            const std::size_t first =
                second == std::string::npos || second == 0 ? std::string::npos : text.rfind(';', second - 1);
            if (first != std::string::npos && static_cast<int>(s.coopFavorites.size()) < COOP_FAVORITES_MAX) {
                CoopFavorite f;
                f.name = text.substr(0, first);
                f.address = text.substr(first + 1, second - first - 1);
                f.port = std::atoi(text.substr(second + 1).c_str());
                if (!f.address.empty()) s.coopFavorites.push_back(f);
            }
        }
    }
    if (presetRead && !individualGraphicsRead && readPreset <= GRAPHICS_ULTRA) {
        applyGraphicsQuality(s, readPreset);
    }
    // Migration (v10): cleanly remap existing settings.toml without weapon_knife key
    // so key 4 (equip knife) doesn't collide with Killstreak 1 and C4 doesn't collide with Wave Risk (H).
    if (!weaponKnifeKeyRead) {
        const int code4 = keyCodeFromText("4");
        const int code5 = keyCodeFromText("5");
        const int code6 = keyCodeFromText("6");
        const int code7 = keyCodeFromText("7");
        const int codeH = keyCodeFromText("H");
        const int codeJ = keyCodeFromText("J");
        int& ks1 = s.keys[static_cast<std::size_t>(KeyAction::Killstreak1)];
        int& ks2 = s.keys[static_cast<std::size_t>(KeyAction::Killstreak2)];
        int& ks3 = s.keys[static_cast<std::size_t>(KeyAction::Killstreak3)];
        if (ks1 == code4 && ks2 == code5 && ks3 == code6) {
            ks1 = code5;
            ks2 = code6;
            ks3 = code7;
        }
        int& c4 = s.keys[static_cast<std::size_t>(KeyAction::DetonateC4)];
        const int risk = s.keys[static_cast<std::size_t>(KeyAction::WaveRisk)];
        if (c4 == codeH && risk == codeH) {
            c4 = codeJ;
        }
    }
    s.clamp();
    return s;
}

bool saveSettings(const Settings& s, const std::string& file) {
    std::ofstream out(file, std::ios::binary);
    if (!out) return false;
    const char* presetText = s.graphicsQuality == GRAPHICS_LOW    ? "low"
                             : s.graphicsQuality == GRAPHICS_MEDIUM ? "medium"
                             : s.graphicsQuality == GRAPHICS_HIGH   ? "high"
                             : s.graphicsQuality == GRAPHICS_ULTRA  ? "ultra"
                                                                    : "custom";
    const char* windowText = s.windowMode == WINDOW_BORDERLESS ? "borderless"
                             : s.windowMode == WINDOW_WINDOWED ? "window"
                                                               : "fullscreen";
    const char* crosshairText = s.crosshairShape == CROSSHAIR_DOT     ? "dot"
                                : s.crosshairShape == CROSSHAIR_T_SHAPE ? "t_shape"
                                : s.crosshairShape == CROSSHAIR_CIRCLE  ? "circle"
                                                                        : "cross";

    out << "# Milly settings. Editable in-game via the Settings menu (F1 / Pause).\n\n";
    out << "# --- Controls ---\n";
    out << "mouse_sensitivity = " << s.mouseSensitivity << "   # 1.0 = default, higher = faster\n";
    out << "ads_sensitivity = " << s.adsSensitivity << "   # additional multiplier while aiming\n";
    out << "ads_monitor_coeff = " << s.adsMonitorCoeff
        << "   # Uniform aiming coefficient (0 = center, 1.33 = CS2/BF, 1.78 = Valorant)\n";
    for (const auto& [key, factor] : s.zoomSensitivity) {
        out << zoomKeyToTomlName(key) << " = " << factor
            << "   # Zoom sensitivity (" << zoomKeyToText(key) << ")\n";
    }
    out << "invert_mouse = " << (s.invertMouse ? "true" : "false") << "         # Invert mouse vertically\n";
    out << "toggle_aim = " << (s.toggleAds ? "true" : "false") << "     # false = hold, true = toggle\n";
    out << "toggle_crouch = " << (s.toggleCrouch ? "true" : "false") << "\n";
    out << "toggle_sprint = " << (s.toggleSprint ? "true" : "false") << "\n";
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
        const KeyAction a = static_cast<KeyAction>(i);
        out << "key_" << actionId(a) << " = \"" << keyCodeToText(s.keys[static_cast<std::size_t>(i)]) << "\"\n";
    }

    out << "\n# --- Video ---\n";
    out << "window_mode = \"" << windowText << "\"   # fullscreen, borderless, window\n";
    out << "resolution_width = " << s.resolutionWidth << "       # 0 = monitor resolution\n";
    out << "resolution_height = " << s.resolutionHeight << "\n";
    out << "fov = " << s.fov << "              # horizontal, in degrees (90 to 140)\n";
    out << "brightness = " << s.brightness << "            # 0.5 to 1.5 (1 = 100%)\n";
    out << "fps_limit = " << s.fpsLimit << "               # 0 = unlimited\n";
    out << "vsync = " << (s.vsync ? "true" : "false") << "\n";
    out << "graphics_preset = " << presetText << "          # low, medium, high, ultra, custom\n";
    out << "shadow_resolution = " << s.shadowResolution << " # 1024, 2048, or 4096\n";
    out << "far_shadows = " << (s.distantShadows ? "true" : "false") << "        # Distant shadows\n";
    out << "msaa = " << s.msaa << "        # 1 (off), 2, or 4\n";
    out << "effect_quality = " << s.effectDensity << "           # 0 = Low, 1 = Medium, 2 = Full\n";
    out << "post_effects = " << (s.postEffects ? "true" : "false") << "         # Bloom and brief light flashes\n";
    out << "ssao = " << (s.ssao ? "true" : "false") << "       # Screen-space ambient occlusion (SSAO)\n";
    out << "render_scale_percent = " << s.renderScalePercent << " # 3D resolution in percent (50 to 100)\n";

    out << "\n# --- Audio ---\n";
    out << "volume = " << s.masterVolume << "           # Master, 0 to 1\n";
    out << "volume_effects = " << s.sfxVolume << "   # Weapons, explosions, footsteps, world (0 to 1)\n";
    out << "volume_hits = " << s.hitVolume << "   # Hitmarkers, headshots, kills, streaks, medals (0 to 1)\n";
    out << "volume_music = " << s.musicVolume << "     # Music in menu and workbench (0 to 1)\n";
    out << "volume_menu = " << s.menuVolume << "     # Menu clicks, announcements, level-up (0 to 1)\n";
    out << "mute_in_background = " << (s.muteInBackground ? "true" : "false") << " # Mute when alt-tabbed\n";
    out << "subtitles = " << (s.subtitles ? "true" : "false") << "         # Subtitles for boss voice lines\n";
    out << "overdrive_music = " << (s.overdriveMusic ? "true" : "false") << " # Industrial synth combat music in Overdrive\n";
    out << "audio_device = \"" << sanitizeText(s.audioDevice) << "\"\n";

    out << "\n# --- Display ---\n";
    out << "crosshair_shape = \"" << crosshairText << "\"   # cross, dot, t_shape, circle\n";
    out << "crosshair_color = " << s.crosshairColor << "        # 0 to 11\n";
    out << "crosshair_size = " << s.crosshairSize << "      # 0.5 to 2.0\n";
    out << "crosshair_dot = " << (s.crosshairDot ? "true" : "false") << "\n";
    out << "crosshair_outline = " << (s.crosshairOutline ? "true" : "false") << "    # Black outline on/off\n";
    out << "crosshair_outline_thickness = " << s.crosshairOutlineThickness << " # Outline thickness in pixels (0.5 to 3.0)\n";
    out << "hitmarker = " << (s.hitmarkerEnabled ? "true" : "false") << "\n";
    out << "damage_numbers = " << (s.damageNumbers ? "true" : "false") << "      # In wave mode (always on in firing range)\n";
    out << "kill_feed = " << (s.killFeedEnabled ? "true" : "false") << "\n";
    out << "compass = " << (s.compassEnabled ? "true" : "false") << "\n";
    out << "blood = " << s.blood << "                   # Blood on enemy hits: 0 = Off, 1 = Low, 2 = High\n";
    out << "camera_shake = " << s.cameraShake << "     # Shake on explosions, 0 to 1.5 (steps of 0.25)\n";
    out << "hud_scale = " << s.hudScale << "    # 0.75 to 1.50 (steps of 0.25)\n";
    out << "progress_ring = " << (s.progressRing ? "true" : "false") << "\n";
    out << "perf_overlay = " << s.perfOverlay << "      # 0 = Off, 1 = FPS only, 2 = FPS + frame time + ping\n";

    out << "\n# --- Appearance & Co-op ---\n";
    out << "font = " << s.font << "                # Font: 0 = Barlow Semi Condensed, 1 = Rajdhani, 2 = Chakra Petch\n";
    out << "accent = " << s.accent << "                 # Menu accent color: 0 = Amber, 1 = Ice Blue, 2 = Signal Red\n";
    out << "language = \"" << (s.language == "de" ? "de" : "en") << "\"             # Language: en = English, de = German\n";
    out << "play_mode = " << s.playMode << "           # Last mode: 0 = Classic Waves, 1 = Operation Fortress, 2 = PvP 1v1, 3 = Shooting Range\n";
    out << "play_party = " << s.playParty << "          # Last party: 0 = Solo, 1 = Co-op, 2 = Sandbox\n";
    out << "coop_server_mode = \"" << (s.coopServerMode == COOP_MODE_SELF_HOSTED ? "self_hosted" : "official") << "\"   # official, self_hosted\n";
    out << "coop_server = \"" << sanitizeText(s.coopServer) << "\"\n";
    out << "coop_port = " << s.coopPort << "\n";
    out << "account_api = \"" << sanitizeText(s.accountApi) << "\"\n";
    out << "diagnostics_reports = " << (s.diagnosticsReports ? "true" : "false") << " # Send anonymous crash & freeze reports\n";
    // Co-op tab favorites: "Name;Address;Port". Characters that would break the format are stripped.
    out << "coop_favorites = " << s.coopFavorites.size() << "\n";
    for (std::size_t i = 0; i < s.coopFavorites.size(); ++i) {
        auto cleanFav = [](std::string t) {
            t.erase(std::remove_if(t.begin(), t.end(),
                                   [](char c) { return c == ';' || c == '"' || c == '#' || c == '\n' || c == '\r'; }),
                    t.end());
            return t;
        };
        const CoopFavorite& f = s.coopFavorites[i];
        out << "coop_favorite_" << (i + 1) << " = \"" << cleanFav(f.name) << ";" << cleanFav(f.address) << ";" << f.port << "\"\n";
    }
    return static_cast<bool>(out);
}

int zoomToKey(float zoom) {
    if (zoom <= 1.05f) return 10;
    return std::clamp(static_cast<int>(std::lround(zoom * 10.0f)), 10, 400);
}

std::string zoomKeyToText(int tenths) {
    const int z = std::clamp(tenths, 10, 400);
    const int whole = z / 10;
    const int rem = z % 10;
    if (rem == 0) return std::to_string(whole) + "x";
    return std::to_string(whole) + "," + std::to_string(rem) + "x";
}

std::string zoomKeyToTomlName(int tenths) {
    const int z = std::clamp(tenths, 10, 400);
    const int whole = z / 10;
    const int rem = z % 10;
    if (rem == 0) return "zoom_sensitivity_" + std::to_string(whole) + "x";
    return "zoom_sensitivity_" + std::to_string(whole) + "_" + std::to_string(rem) + "x";
}

int parseZoomKeyFromTomlName(const std::string& suffix) {
    if (suffix.size() < 2) return 0;
    const char last = suffix.back();
    if (last != 'x' && last != 'X') return 0;
    const std::string core = suffix.substr(0, suffix.size() - 1);
    if (core.empty()) return 0;

    std::size_t sep = std::string::npos;
    for (std::size_t i = 0; i < core.size(); ++i) {
        if (core[i] == '_' || core[i] == '.') {
            if (sep != std::string::npos) return 0;
            sep = i;
        } else if (!std::isdigit(static_cast<unsigned char>(core[i]))) {
            return 0;
        }
    }

    int tenths = 0;
    if (sep == std::string::npos) {
        if (core.size() > 3) return 0;
        tenths = std::atoi(core.c_str()) * 10;
    } else {
        if (sep == 0 || sep + 1 >= core.size()) return 0;
        const std::string left = core.substr(0, sep);
        const std::string right = core.substr(sep + 1);
        if (left.size() > 3 || right.size() != 1) return 0;
        tenths = std::atoi(left.c_str()) * 10 + std::atoi(right.c_str());
    }
    if (tenths < 10 || tenths > 400) return 0;
    return tenths;
}

float Settings::zoomFactor(float zoom) const {
    return zoomFactorKey(zoomToKey(zoom));
}

float Settings::zoomFactorKey(int tenths) const {
    const auto it = zoomSensitivity.find(tenths);
    if (it == zoomSensitivity.end()) return 1.0f;
    return std::clamp(it->second, 0.1f, 3.0f);
}

void Settings::setZoomFactorKey(int tenths, float factor) {
    if (tenths < 10 || tenths > 400) return;
    zoomSensitivity[tenths] = std::clamp(factor, 0.1f, 3.0f);
}

} // namespace milly
