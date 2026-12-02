// Player profile: drawing profile pictures and banners in one place for every screen
// where they appear (main menu profile card, profile page, lobby list, scoreboard, results).
//
//  - Profile picture as emblem: an icon from assets/icons in a color on a colored background with frame.
//    Drawn directly each time (no separate texture), so it stays sharp at any size.
//  - Profile picture as custom color SVG from assets/profile: rasterized once, then cached as a texture.
//  - Banner: the camo pattern as a real GPU preview (Renderer::updateSkinPreviews with banner = true);
//    solid color when no pattern is set.
//
// Available items are defined in config/progress.toml ([profile.<id>]); empty id is the default item.
#pragma once

#include "core/progress.h" // (pulls in core/math.h before raylib: raylib defines PI as a macro)
#include "core/values.h"

#include <raylib.h>

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct ImDrawList;

namespace milly {

struct SkinPreviewRequest;
struct AccessoryPreviewRequest;

// Textures from the renderer (key -> OpenGL texture): Renderer::skinPreviewTextures().
using ProfileTextures = std::unordered_map<std::string, unsigned int>;

// Key under which a camo pattern's banner is stored in the renderer's textures.
std::string profileBannerKey(const std::string& patternId);
// Key under which an accessory's 3D GPU preview is stored in the renderer's textures.
std::string profileAccessoryKey(std::string_view accessoryId);
// Cached OpenGL texture ID for an accessory's 3D GPU preview (0 if not yet generated).
unsigned int accessoryPreviewTexture(const ProfileTextures* textures, std::string_view accessoryId);
// Appends the request for this profile item's banner (no-op for solid banners and unknown items).
// Call every frame while the banner is visible: static patterns are rendered once, animated ones
// keep updating while requested.
void collectBannerRequest(const Values& values, const std::string& bannerId, std::vector<SkinPreviewRequest>& requests);
// Appends GPU 3D preview requests for all catalog accessories (actual 3D geometry from scene_frame_player.cpp).
void collectAccessoryRequests(const Values& values, std::vector<AccessoryPreviewRequest>& requests);

// --- For menus (Dear ImGui) ------------------------------------------------------------------------
// Square profile picture with top-left corner (x, y). brightness < 1 darkens it (locked).
void menuProfilePicture(ImDrawList* d, const Values& values, const std::string& pictureId, float x, float y, float size,
                        float brightness = 1.0f);
// Banner in rectangle (ax, ay)-(bx, by); pattern is center-cropped, never stretched.
void menuProfileBanner(ImDrawList* d, const Values& values, const std::string& bannerId, const ProfileTextures* textures,
                       float ax, float ay, float bx, float by, float rounding = 0.0f, float brightness = 1.0f);
// Real 3D GPU-rendered accessory preview inside rectangle (ax, ay)-(bx, by), aspect-preserved on studio backdrop.
// Returns true if the 3D GPU texture was drawn; falls back to false so caller can draw a fallback if needed.
bool drawAccessoryPreview(ImDrawList* d, const Values& values, std::string_view accessoryId,
                          const ProfileTextures* textures, float ax, float ay, float bx, float by,
                          float brightness = 1.0f);

// --- For in-round HUD (raylib) ---------------------------------------------------------------------
void drawProfilePicture(const Values& values, const std::string& pictureId, float x, float y, float size, float alpha = 1.0f);
void drawProfileBanner(const Values& values, const std::string& bannerId, const ProfileTextures* textures, Rectangle r,
                       float alpha = 1.0f);
// Real 3D GPU-rendered accessory preview inside rectangle r (e.g. in-game unlock popup), aspect-preserved.
bool drawProfileAccessory(const Values& values, std::string_view accessoryId, const ProfileTextures* textures,
                          Rectangle r, float alpha = 1.0f);

// Color of a frame as 0xRRGGBB.
unsigned int profileFrameColor(ProfileFrame frame);
// Files from assets/profile requested by the game that are missing or unreadable (for logging).
const std::vector<std::string>& missingProfileGraphics();
// Releases cached textures (call before CloseWindow).
void shutdownProfileGraphics();

} // namespace milly
