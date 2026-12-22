// Player profile (30.11.2026): draw profile pictures and banners (see profile_graphics.h).
#include "client/profile_graphics.h"

#include "client/icons.h"
#include "client/scene_frame.h"
#include "client/style.h"
#include "client/weapon_model.h"
#include "client/renderer.h"
#include "core/build.h"
#include "core/progress.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

// The renderer's banner textures are 512 x 128 pixels (see Renderer::updateSkinPreviews).
constexpr float BANNER_TEX_W = 512.0f;
constexpr float BANNER_TEX_H = 128.0f;
// The renderer's 3D accessory preview textures are 256 x 192 pixels (see Renderer::updateAccessoryPreviews).
constexpr float ACCESSORY_TEX_W = 256.0f;
constexpr float ACCESSORY_TEX_H = 192.0f;
// Studio backdrop matching clearColorAndDepthLinear(0.014, 0.018, 0.026) after ACES tone mapping + gamma.
constexpr unsigned int ACCESSORY_STUDIO_BG = 0x151921u;
// Custom color SVGs are rasterized once at this size (with mipmaps for small previews).
constexpr int PICTURE_TEX_SIZE = 256;

// Default picture "Recruit" and default banner "Service Gray" (empty ID, not in catalog).
constexpr const char* DEFAULT_ICON = "person";
constexpr unsigned int DEFAULT_PIC_COLOR = 0xC8CED6, DEFAULT_PIC_BG = 0x2A3340;
constexpr unsigned int DEFAULT_BANNER_COLOR = 0x39424E;

struct PictureTexture {
    Texture2D texture{};
    bool attempted = false;
};
std::unordered_map<std::string, PictureTexture>& pictureTextures() {
    static std::unordered_map<std::string, PictureTexture> t;
    return t;
}
std::vector<std::string>& missingFiles() {
    static std::vector<std::string> f;
    return f;
}

// Texture of a custom color SVG from assets/profile (id 0 if file is missing or unreadable).
Texture2D pictureTexture(const std::string& file) {
    PictureTexture& b = pictureTextures()[file];
    if (b.attempted) return b.texture;
    b.attempted = true;
    Image img = loadSvgImage("assets/profile/" + file, PICTURE_TEX_SIZE);
    if (!img.data) {
        if (std::find(missingFiles().begin(), missingFiles().end(), file) == missingFiles().end()) missingFiles().push_back(file);
        return b.texture;
    }
    b.texture = LoadTextureFromImage(img);
    UnloadImage(img);
    if (b.texture.id != 0) {
        GenTextureMipmaps(&b.texture);
        SetTextureFilter(b.texture, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(b.texture, TEXTURE_WRAP_CLAMP);
    }
    return b.texture;
}

unsigned int scaledRgb(unsigned int rgb, float factor) {
    const float f = std::clamp(factor, 0.0f, 2.0f);
    const auto k = [f](unsigned int v) { return static_cast<unsigned int>(std::clamp(static_cast<float>(v) * f, 0.0f, 255.0f)); };
    return (k((rgb >> 16) & 0xFFu) << 16) | (k((rgb >> 8) & 0xFFu) << 8) | k(rgb & 0xFFu);
}

ImU32 imColor(unsigned int rgb, float brightness, float alpha = 1.0f) {
    const unsigned int c = scaledRgb(rgb, brightness);
    const float a = std::clamp(alpha, 0.0f, 1.0f) * ImGui::GetStyle().Alpha;
    return IM_COL32((c >> 16) & 0xFFu, (c >> 8) & 0xFFu, c & 0xFFu, static_cast<int>(a * 255.0f));
}

Color rlColor(unsigned int rgb, float alpha) {
    return Color{static_cast<unsigned char>((rgb >> 16) & 0xFFu), static_cast<unsigned char>((rgb >> 8) & 0xFFu),
                 static_cast<unsigned char>(rgb & 0xFFu),
                 static_cast<unsigned char>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f)};
}

// What to draw for the picture: icon + colors or a custom file, plus the frame.
struct PictureStyle {
    std::string icon = DEFAULT_ICON;
    std::string file;
    unsigned int color = DEFAULT_PIC_COLOR, bg = DEFAULT_PIC_BG;
    ProfileFrame frame = ProfileFrame::Gray;
};
PictureStyle pictureStyle(const Values& values, const std::string& pictureId) {
    PictureStyle s;
    const ProfileItemValues* p = findProfileItem(values, pictureId);
    if (!p || p->kind != ProfileKind::Picture) return s;
    s.icon = p->icon;
    s.file = p->file;
    s.color = p->color;
    s.bg = p->background;
    s.frame = p->frame;
    return s;
}

// Which sub-rect of the 4:1 banner texture fills a rectangle with this aspect ratio (center-cropped).
void bannerCrop(float width, float height, float* u0, float* u1, float* v0, float* v1) {
    const float target = width / std::max(height, 1.0f);
    const float tex = BANNER_TEX_W / BANNER_TEX_H;
    *u0 = 0.0f;
    *u1 = 1.0f;
    *v0 = 0.0f;
    *v1 = 1.0f;
    if (target < tex) {
        const float half = 0.5f * target / tex;
        *u0 = 0.5f - half;
        *u1 = 0.5f + half;
    } else {
        const float half = 0.5f * tex / target;
        *v0 = 0.5f - half;
        *v1 = 0.5f + half;
    }
}

// Pattern and base color of a banner; texture = 0 if solid-colored or if the texture is not ready yet.
struct BannerStyle {
    unsigned int color = DEFAULT_BANNER_COLOR;
    unsigned int texture = 0;
};
BannerStyle bannerStyle(const Values& values, const std::string& bannerId, const ProfileTextures* textures) {
    BannerStyle s;
    const ProfileItemValues* p = findProfileItem(values, bannerId);
    if (!p || p->kind != ProfileKind::Banner) return s;
    s.color = p->color;
    if (p->pattern.empty()) return s;
    if (const AttachmentValues* a = findAttachment(values, p->pattern, WeaponClass::AssaultRifle)) {
        if (a->hasColor) s.color = a->color; // until the texture is ready: the base color of the pattern
    }
    if (textures) {
        const auto it = textures->find(profileBannerKey(p->pattern));
        if (it != textures->end()) s.texture = it->second;
    }
    return s;
}

} // namespace

unsigned int profilRahmenFarbe(ProfileFrame frame) {
    switch (frame) {
    case ProfileFrame::Gray: return 0x5A6470;
    case ProfileFrame::Bronze: return 0xB87A45;
    case ProfileFrame::Silver: return 0xC9D1DA;
    case ProfileFrame::Gold: return 0xE8B93A;
    }
    return 0x5A6470;
}

std::string profileBannerKey(const std::string& patternId) {
    return "banner:" + patternId;
}

std::string profileAccessoryKey(std::string_view accessoryId) {
    return "acc:" + std::string(accessoryId);
}

unsigned int accessoryPreviewTexture(const ProfileTextures* textures, std::string_view accessoryId) {
    if (!textures || accessoryId.empty()) return 0;
    const auto it = textures->find(profileAccessoryKey(accessoryId));
    return it != textures->end() ? it->second : 0;
}

void collectAccessoryRequests(const Values& values, std::vector<AccessoryPreviewRequest>& requests) {
    for (const ProfileItemValues& p : values.progress.profileItems) {
        if (p.kind != ProfileKind::Accessory) continue;
        AccessoryPreviewRequest req;
        req.key = profileAccessoryKey(p.id);
        req.color = p.color;
        if (!buildAccessoryModel(values, p.id, req.instances, &req.center)) continue;
        // Flattering 3/4 studio camera per slot: Head/Face from front-right-above, Back from rear-right-above
        // (back accessories face -Z on the player's back).
        switch (p.slot) {
        case ProfileSlot::Head:
            req.yawDeg = 28.0f;
            req.pitchDeg = 18.0f;
            break;
        case ProfileSlot::Face:
            req.yawDeg = 24.0f;
            req.pitchDeg = 10.0f;
            break;
        case ProfileSlot::Back:
            req.yawDeg = 154.0f;
            req.pitchDeg = 14.0f;
            break;
        }
        requests.push_back(std::move(req));
    }
}

void collectBannerRequest(const Values& values, const std::string& bannerId, std::vector<SkinPreviewRequest>& requests) {
    const ProfileItemValues* p = findProfileItem(values, bannerId);
    if (!p || p->kind != ProfileKind::Banner || p->pattern.empty()) return;
    const AttachmentValues* a = findAttachment(values, p->pattern, WeaponClass::AssaultRifle);
    if (!a) return;
    const std::string key = profileBannerKey(p->pattern);
    for (const SkinPreviewRequest& w : requests) {
        if (w.id == key) return; // already requested (two players with the same banner)
    }
    SkinPreviewRequest w;
    w.id = key;
    w.color = a->hasColor ? a->color : 0x5E6670u;
    w.kind = a->pattern == CamoPattern::None ? InstanceKind::WeaponSteel : camoPatternToInstanceKind(a->pattern);
    w.animated = a->skinCategory == SkinCategory::Animated || a->skinCategory == SkinCategory::Reactive;
    w.banner = true;
    requests.push_back(std::move(w));
}

void menuProfilePicture(ImDrawList* d, const Values& values, const std::string& pictureId, float x, float y, float size,
                        float brightness) {
    if (!d || size < 2.0f) return;
    const PictureStyle s = pictureStyle(values, pictureId);
    const ImVec2 a(std::round(x), std::round(y));
    const ImVec2 b(a.x + std::round(size), a.y + std::round(size));
    const float g = b.x - a.x;
    const float borderThickness = std::max(1.5f, std::round(0.045f * g));
    bool drawn = false;
    if (!s.file.empty()) {
        const Texture2D t = pictureTexture(s.file);
        if (t.id != 0) {
            d->AddRectFilled(a, b, imColor(0x10141A, brightness));
            d->AddImage(ImTextureID(static_cast<std::uintptr_t>(t.id)), a, b, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                        imColor(0xFFFFFF, brightness));
            drawn = true;
        }
    }
    if (!drawn) {
        // Emblem: background with subtle gradient (brighter at top), icon on top.
        d->AddRectFilledMultiColor(a, b, imColor(s.bg, 1.18f * brightness), imColor(s.bg, 1.18f * brightness),
                                   imColor(s.bg, 0.78f * brightness), imColor(s.bg, 0.78f * brightness));
        const char* icon = s.icon.empty() ? DEFAULT_ICON : s.icon.c_str();
        const float v = std::max(icons().aspectRatio(icon), 0.01f);
        const float height = v > 1.0f ? 0.62f * g / v : 0.62f * g; // wide icons fit within width
        menuIconCentered(d, icon, 0.5f * (a.x + b.x), 0.5f * (a.y + b.y), height, imColor(s.color, brightness));
    }
    const float half = 0.5f * borderThickness;
    d->AddRect(ImVec2(a.x + half, a.y + half), ImVec2(b.x - half, b.y - half),
               imColor(profilRahmenFarbe(s.frame), brightness), 0.0f, 0, borderThickness);
}

void menuProfileBanner(ImDrawList* d, const Values& values, const std::string& bannerId, const ProfileTextures* textures,
                       float ax, float ay, float bx, float by, float rounding, float brightness) {
    if (!d || bx - ax < 2.0f || by - ay < 2.0f) return;
    const BannerStyle s = bannerStyle(values, bannerId, textures);
    const ImVec2 a(ax, ay), b(bx, by);
    if (s.texture != 0) {
        float u0, u1, v0, v1;
        bannerCrop(bx - ax, by - ay, &u0, &u1, &v0, &v1);
        // Texture is upside-down (OpenGL): flip top and bottom, same as workbench skin tiles.
        d->AddImageRounded(ImTextureID(static_cast<std::uintptr_t>(s.texture)), a, b, ImVec2(u0, 1.0f - v0),
                           ImVec2(u1, 1.0f - v1), imColor(0xFFFFFF, brightness), rounding);
    } else if (rounding > 0.5f) {
        d->AddRectFilled(a, b, imColor(s.color, 0.92f * brightness), rounding);
    } else {
        d->AddRectFilledMultiColor(a, b, imColor(s.color, 1.15f * brightness), imColor(s.color, 0.80f * brightness),
                                   imColor(s.color, 0.62f * brightness), imColor(s.color, 0.95f * brightness));
    }
    if (bannerId == "banner_overdrive") {
        const float w = bx - ax;
        const float h = by - ay;
        const float trim = std::clamp(std::round(h * 0.08f), 2.0f, 4.0f);
        d->PushClipRect(a, b, true);
        // Dark industrial vignette across the right side so white card text & hazard trim pop
        d->AddRectFilledMultiColor(ImVec2(ax + 0.25f * w, ay), b, imColor(0x0D1014, 1.0f, 0.0f),
                                   imColor(0x0D1014, 1.0f, 0.78f * brightness),
                                   imColor(0x0D1014, 1.0f, 0.82f * brightness), imColor(0x0D1014, 1.0f, 0.0f));
        d->AddRectFilled(a, ImVec2(bx, ay + trim), imColor(0xF2C220, brightness));
        d->AddRectFilled(ImVec2(ax, by - trim), b, imColor(0xF2C220, brightness));
        if (h >= 34.0f && w >= 120.0f) {
            ImFont* bold = style().bold ? style().bold : ImGui::GetFont();
            const float iconH = std::round(h * 0.34f);
            const float fSize = std::round(std::clamp(h * 0.26f, 11.0f, 18.0f));
            const char* label = "OVERDRIVE";
            const float txtW = bold->CalcTextSizeA(fSize, 10000.0f, 0.0f, label).x;
            const float padR = std::round(10.0f * std::max(style().scale, 0.7f));
            const float tx = bx - padR - txtW;
            const float ty = by - trim - fSize - std::round(4.0f * std::max(style().scale, 0.7f));
            menuIconCentered(d, "warning", tx - iconH * 0.70f, ty + 0.5f * fSize, iconH,
                             imColor(0xF2C220, brightness, 0.92f));
            d->AddText(bold, fSize, ImVec2(tx + 1.0f, ty + 1.5f), imColor(0x000000, 1.0f, 0.75f * brightness), label);
            d->AddText(bold, fSize, ImVec2(tx, ty), imColor(0xF2C220, brightness, 0.96f), label);
        }
        d->PopClipRect();
    } else if (bannerId == "banner_fortress") {
        const float w = bx - ax;
        const float h = by - ay;
        const float trim = std::clamp(std::round(h * 0.08f), 2.0f, 4.0f);
        d->PushClipRect(a, b, true);
        // Dark steel armored vignette across right side so gold/amber fortress stamp pops cleanly
        d->AddRectFilledMultiColor(ImVec2(ax + 0.18f * w, ay), b, imColor(0x0B1018, 1.0f, 0.0f),
                                   imColor(0x0B1018, 1.0f, 0.80f * brightness),
                                   imColor(0x0B1018, 1.0f, 0.84f * brightness), imColor(0x0B1018, 1.0f, 0.0f));
        d->AddRectFilled(a, ImVec2(bx, ay + trim), imColor(0xE8A638, brightness));
        d->AddRectFilled(ImVec2(ax, by - trim), b, imColor(0xE8A638, brightness));
        d->AddRectFilled(ImVec2(ax, ay + trim + 1.0f), ImVec2(bx, ay + trim + 2.0f),
                         imColor(0x52C8FF, brightness, 0.55f));
        if (h >= 34.0f && w >= 120.0f) {
            ImFont* bold = style().bold ? style().bold : ImGui::GetFont();
            const float iconH = std::round(h * 0.36f);
            const float fSize = std::round(std::clamp(h * 0.26f, 11.0f, 18.0f));
            const char* label = "FORTRESS";
            const float txtW = bold->CalcTextSizeA(fSize, 10000.0f, 0.0f, label).x;
            const float padR = std::round(10.0f * std::max(style().scale, 0.7f));
            const float tx = bx - padR - txtW;
            const float ty = by - trim - fSize - std::round(4.0f * std::max(style().scale, 0.7f));
            menuIconCentered(d, "fortress_crest", tx - iconH * 0.72f, ty + 0.5f * fSize, iconH,
                             imColor(0xE8A638, brightness, 0.94f));
            d->AddText(bold, fSize, ImVec2(tx + 1.0f, ty + 1.5f), imColor(0x000000, 1.0f, 0.78f * brightness), label);
            d->AddText(bold, fSize, ImVec2(tx, ty), imColor(0xF6C04A, brightness, 0.98f), label);
        }
        d->PopClipRect();
    }
}

bool drawAccessoryPreview(ImDrawList* d, const Values& values, std::string_view accessoryId,
                          const ProfileTextures* textures, float ax, float ay, float bx, float by, float brightness) {
    (void)values;
    if (!d || bx - ax < 2.0f || by - ay < 2.0f) return false;
    const unsigned int tex = accessoryPreviewTexture(textures, accessoryId);
    if (tex == 0) return false;
    const ImVec2 a(ax, ay), b(bx, by);
    d->AddRectFilled(a, b, imColor(ACCESSORY_STUDIO_BG, brightness));
    const float w = bx - ax, h = by - ay;
    const float texAspect = ACCESSORY_TEX_W / ACCESSORY_TEX_H;
    float drawW = w, drawH = h;
    if (w / std::max(h, 1.0f) > texAspect) {
        drawW = h * texAspect;
    } else {
        drawH = w / texAspect;
    }
    const ImVec2 ia(std::round(ax + 0.5f * (w - drawW)), std::round(ay + 0.5f * (h - drawH)));
    const ImVec2 ib(ia.x + std::round(drawW), ia.y + std::round(drawH));
    // OpenGL FBO texture is bottom-up: flip V (1 -> 0).
    d->AddImage(ImTextureID(static_cast<std::uintptr_t>(tex)), ia, ib, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f),
                imColor(0xFFFFFFu, brightness));
    return true;
}

void drawProfilePicture(const Values& values, const std::string& pictureId, float x, float y, float size, float alpha) {
    if (size < 2.0f) return;
    const PictureStyle s = pictureStyle(values, pictureId);
    const Rectangle r{std::round(x), std::round(y), std::round(size), std::round(size)};
    const float borderThickness = std::max(1.5f, std::round(0.045f * r.width));
    bool drawn = false;
    if (!s.file.empty()) {
        const Texture2D t = pictureTexture(s.file);
        if (t.id != 0) {
            DrawRectangleRec(r, rlColor(0x10141A, alpha));
            DrawTexturePro(t, Rectangle{0.0f, 0.0f, static_cast<float>(t.width), static_cast<float>(t.height)}, r,
                           Vector2{0.0f, 0.0f}, 0.0f, rlColor(0xFFFFFF, alpha));
            drawn = true;
        }
    }
    if (!drawn) {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height),
                               rlColor(scaledRgb(s.bg, 1.18f), alpha), rlColor(scaledRgb(s.bg, 0.78f), alpha));
        const std::string icon = s.icon.empty() ? DEFAULT_ICON : s.icon;
        const float v = std::max(icons().aspectRatio(icon), 0.01f);
        const float height = v > 1.0f ? 0.62f * r.width / v : 0.62f * r.width;
        icons().drawCentered(icon, r.x + 0.5f * r.width, r.y + 0.5f * r.height, height, rlColor(s.color, alpha));
    }
    DrawRectangleLinesEx(r, borderThickness, rlColor(profilRahmenFarbe(s.frame), alpha));
}

void drawProfileBanner(const Values& values, const std::string& bannerId, const ProfileTextures* textures, Rectangle r,
                       float alpha) {
    if (r.width < 2.0f || r.height < 2.0f) return;
    const BannerStyle s = bannerStyle(values, bannerId, textures);
    if (s.texture != 0) {
        float u0, u1, v0, v1;
        bannerCrop(r.width, r.height, &u0, &u1, &v0, &v1);
        Texture2D t{};
        t.id = s.texture;
        t.width = static_cast<int>(BANNER_TEX_W);
        t.height = static_cast<int>(BANNER_TEX_H);
        t.mipmaps = 1;
        t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        // Negative height: texture is upside-down (OpenGL).
        const Rectangle src{u0 * BANNER_TEX_W, v0 * BANNER_TEX_H, (u1 - u0) * BANNER_TEX_W, -(v1 - v0) * BANNER_TEX_H};
        DrawTexturePro(t, src, r, Vector2{0.0f, 0.0f}, 0.0f, rlColor(0xFFFFFF, alpha));
    } else {
        DrawRectangleGradientH(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height),
                               rlColor(scaledRgb(s.color, 1.10f), alpha), rlColor(scaledRgb(s.color, 0.70f), alpha));
    }
    if (bannerId == "banner_overdrive") {
        const float trim = std::clamp(std::round(r.height * 0.08f), 2.0f, 4.0f);
        DrawRectangleRec(Rectangle{r.x, r.y, r.width, trim}, rlColor(0xF2C220, alpha));
        DrawRectangleRec(Rectangle{r.x, r.y + r.height - trim, r.width, trim}, rlColor(0xF2C220, alpha));
    } else if (bannerId == "banner_fortress") {
        const float trim = std::clamp(std::round(r.height * 0.08f), 2.0f, 4.0f);
        DrawRectangleRec(Rectangle{r.x, r.y, r.width, trim}, rlColor(0xE8A638, alpha));
        DrawRectangleRec(Rectangle{r.x, r.y + r.height - trim, r.width, trim}, rlColor(0xE8A638, alpha));
    }
}

bool drawProfileAccessory(const Values& values, std::string_view accessoryId, const ProfileTextures* textures,
                          Rectangle r, float alpha) {
    (void)values;
    if (r.width < 2.0f || r.height < 2.0f) return false;
    const unsigned int tex = accessoryPreviewTexture(textures, accessoryId);
    if (tex == 0) return false;
    DrawRectangleRec(r, rlColor(ACCESSORY_STUDIO_BG, alpha));
    const float texAspect = ACCESSORY_TEX_W / ACCESSORY_TEX_H;
    float drawW = r.width, drawH = r.height;
    if (r.width / std::max(r.height, 1.0f) > texAspect) {
        drawW = r.height * texAspect;
    } else {
        drawH = r.width / texAspect;
    }
    const Rectangle dst{std::round(r.x + 0.5f * (r.width - drawW)), std::round(r.y + 0.5f * (r.height - drawH)),
                        std::round(drawW), std::round(drawH)};
    Texture2D t{};
    t.id = tex;
    t.width = static_cast<int>(ACCESSORY_TEX_W);
    t.height = static_cast<int>(ACCESSORY_TEX_H);
    t.mipmaps = 1;
    t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    // Negative height: OpenGL FBO texture is bottom-up.
    const Rectangle src{0.0f, 0.0f, ACCESSORY_TEX_W, -ACCESSORY_TEX_H};
    DrawTexturePro(t, src, dst, Vector2{0.0f, 0.0f}, 0.0f, rlColor(0xFFFFFFu, alpha));
    return true;
}

const std::vector<std::string>& missingProfileGraphics() {
    return missingFiles();
}

void shutdownProfileGraphics() {
    for (auto& [file, b] : pictureTextures()) {
        if (b.texture.id != 0) UnloadTexture(b.texture);
    }
    pictureTextures().clear();
}

} // namespace milly
