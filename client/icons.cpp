#include "client/icons.h"

#include "client/font.h"
#include "client/style.h"

#include <unordered_map>
#include <imgui.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

// nanosvg consists of two header-only libraries; their implementation is compiled here (and only here).
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvg.h>
#include <nanosvgrast.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace milly {

struct Icons::Entry {
    std::string name;
    NSVGimage* image = nullptr;
    std::map<int, Texture2D> textures; // keyed by rasterized height in pixels
};

namespace {

NSVGrasterizer* g_rasterizer = nullptr;

// High raster buckets (at least 2x supersampling + mipmaps + trilinear filtering):
// Keeps medal, weapon, and menu icons crisp at any size without creating a new texture every frame during pop animations.
int rasterHeight(float height) {
    if (height <= 64.0f) return 128;
    if (height <= 128.0f) return 256;
    if (height <= 256.0f) return 512;
    return 1024;
}

} // namespace

Image loadSvgImage(const std::string& file, int size) {
    Image empty{};
    std::ifstream in(file, std::ios::binary);
    if (!in || size < 1) return empty;
    std::stringstream content;
    content << in.rdbuf();
    const std::string text = content.str();
    std::vector<char> copy(text.begin(), text.end()); // nsvgParse mutates the buffer
    copy.push_back('\0');
    NSVGimage* image = nsvgParse(copy.data(), "px", 96.0f);
    if (!image) return empty;
    if (image->width <= 0.0f || image->height <= 0.0f || !image->shapes) {
        nsvgDelete(image);
        return empty;
    }
    NSVGrasterizer* rasterizer = nsvgCreateRasterizer();
    const float scale = static_cast<float>(size) / std::max(image->width, image->height);
    Image result = GenImageColor(size, size, Color{0, 0, 0, 0});
    ImageFormat(&result, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const float dx = (static_cast<float>(size) - image->width * scale) * 0.5f;
    const float dy = (static_cast<float>(size) - image->height * scale) * 0.5f;
    nsvgRasterize(rasterizer, image, dx, dy, scale, static_cast<unsigned char*>(result.data), size, size, size * 4);
    nsvgDeleteRasterizer(rasterizer);
    nsvgDelete(image);
    return result;
}

int Icons::load(const std::string& dir) {
    shutdown();
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(dir), ec)) {
        if (e.is_regular_file() && e.path().extension() == ".svg") files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& path : files) {
        std::ifstream file(path, std::ios::binary);
        if (!file) continue;
        std::stringstream content;
        content << file.rdbuf();
        std::string text = content.str();
        // nsvgParse mutates the input string while parsing, so give it its own copy.
        std::vector<char> copy(text.begin(), text.end());
        copy.push_back('\0');
        NSVGimage* image = nsvgParse(copy.data(), "px", 96.0f);
        if (!image) continue;
        if (image->width <= 0.0f || image->height <= 0.0f || !image->shapes) {
            nsvgDelete(image);
            continue;
        }
        Entry* e = new Entry;
        e->name = path.stem().string(); // icon filenames are pure ASCII
        e->image = image;
        list_.push_back(e);
        index_.emplace(e->name, e);
    }
    return static_cast<int>(list_.size());
}

void Icons::shutdown() {
    for (Entry* e : list_) {
        for (auto& [height, t] : e->textures) {
            if (t.id != 0) UnloadTexture(t);
        }
        if (e->image) nsvgDelete(e->image);
        delete e;
    }
    list_.clear();
    index_.clear();
    missing_.clear();
    if (g_rasterizer) {
        nsvgDeleteRasterizer(g_rasterizer);
        g_rasterizer = nullptr;
    }
}

Icons::Entry* Icons::find(std::string_view name) const {
    const auto it = index_.find(name);
    return it != index_.end() ? it->second : nullptr;
}

bool Icons::has(std::string_view name) const {
    return find(name) != nullptr;
}

int Icons::count() const {
    return static_cast<int>(list_.size());
}

std::vector<std::string> Icons::names() const {
    std::vector<std::string> n;
    for (const Entry* e : list_) n.push_back(e->name);
    return n;
}

float Icons::aspectRatio(std::string_view name) const {
    const Entry* e = find(name);
    return e ? e->image->width / e->image->height : 1.0f;
}

float Icons::width(std::string_view name, float height) const {
    return height * aspectRatio(name);
}

Texture2D Icons::texture(std::string_view name, float height) {
    return textureFrom(find(name), name, height);
}

Texture2D Icons::textureFrom(Entry* e, std::string_view name, float height) {
    if (!e) {
        if (std::find(missing_.begin(), missing_.end(), name) == missing_.end()) missing_.emplace_back(name);
        return Texture2D{};
    }
    const int h = rasterHeight(height);
    const auto found = e->textures.find(h);
    if (found != e->textures.end()) return found->second;

    if (!g_rasterizer) g_rasterizer = nsvgCreateRasterizer();
    float scale = static_cast<float>(h) / e->image->height;
    int w = std::max(1, static_cast<int>(std::ceil(e->image->width * scale - 0.01f)));
    int rh = h;
    if (w > 2048) {
        scale = 2048.0f / e->image->width;
        w = 2048;
        rh = std::max(1, static_cast<int>(std::ceil(e->image->height * scale - 0.01f)));
    }
    std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(rh) * 4, 0);
    if (g_rasterizer) nsvgRasterize(g_rasterizer, e->image, 0.0f, 0.0f, scale, pixels.data(), w, rh, w * 4);
    // Only the shape matters: white with the icon's alpha. Color is applied when drawing.
    // Because RGB is 255 everywhere, mipmaps produce no dark fringes.
    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
        pixels[i] = pixels[i + 1] = pixels[i + 2] = 255;
    }
    Image image{};
    image.data = pixels.data();
    image.width = w;
    image.height = rh;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    Texture2D t = LoadTextureFromImage(image);
    if (t.id != 0) {
        GenTextureMipmaps(&t);
        SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    }
    e->textures[h] = t;
    return t;
}

float Icons::draw(std::string_view name, float x, float y, float height, Color color) {
    Entry* e = find(name); // single lookup instead of separate lookups for texture and width
    const Texture2D t = textureFrom(e, name, height);
    const float w = height * (e ? e->image->width / e->image->height : 1.0f);
    if (t.id == 0) {
        // If the file is missing, draw a thin outline so it stands out instead of failing silently.
        DrawRectangleLinesEx(Rectangle{x, y, height, height}, 1.0f, color);
        return height;
    }
    DrawTexturePro(t, Rectangle{0.0f, 0.0f, static_cast<float>(t.width), static_cast<float>(t.height)},
                   Rectangle{std::round(x), std::round(y), w, height}, Vector2{0.0f, 0.0f}, 0.0f, color);
    return w;
}

void Icons::drawCentered(std::string_view name, float cx, float cy, float height, Color color) {
    Entry* e = find(name);
    const Texture2D t = textureFrom(e, name, height);
    const float w = height * (e ? e->image->width / e->image->height : 1.0f);
    if (t.id == 0) {
        DrawRectangleLinesEx(Rectangle{cx - 0.5f * height, cy - 0.5f * height, height, height}, 1.0f, color);
        return;
    }
    // No integer rounding so centered pop animations (e.g. medals) scale smoothly without 1-px jitter.
    DrawTexturePro(t, Rectangle{0.0f, 0.0f, static_cast<float>(t.width), static_cast<float>(t.height)},
                   Rectangle{cx - 0.5f * w, cy - 0.5f * height, w, height}, Vector2{0.0f, 0.0f}, 0.0f, color);
}

float Icons::drawWithShadow(std::string_view name, float x, float y, float height, Color color) {
    const float offset = std::max(1.0f, height * 0.05f);
    const Color shadow{0, 0, 0, static_cast<unsigned char>(170 * static_cast<int>(color.a) / 255)};
    draw(name, x + offset, y + offset, height, shadow);
    return draw(name, x, y, height, color);
}

Icons& icons() {
    static Icons instance;
    return instance;
}

bool saveIconOverview(int fontCandidate, int accent, const char* imageFile) {
    Icons& ic = icons();
    const int width = GetRenderWidth(), height = GetRenderHeight();
    const float scale = static_cast<float>(height) / 1080.0f;
    const unsigned int a = accentRgb(accent);
    const Color accentColor{static_cast<unsigned char>((a >> 16) & 0xFF), static_cast<unsigned char>((a >> 8) & 0xFF),
                            static_cast<unsigned char>(a & 0xFF), 255};

    Font font{};
    bool customFont = false;
    const std::string file = fontFile(fontCandidate, false);
    const int fontPx = std::max(12, static_cast<int>(std::round(17.0f * scale)));
    if (!file.empty()) {
        std::vector<int> chars;
        for (int c = 32; c <= 255; ++c) {
            if (c < 127 || c > 160) chars.push_back(c);
        }
        font = LoadFontEx(file.c_str(), fontPx * 2, chars.data(), static_cast<int>(chars.size()));
        customFont = font.texture.id != 0 && font.glyphCount > 0;
        if (customFont) SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
    }
    if (!customFont) font = GetFontDefault();

    // Order: by group (filename prefix), alphabetically within each group.
    static const char* const GROUPS[] = {"weapon_",      "category_", "knife",
                                         "grenade_",     "barrel",    "explosion", "plate",  "magazine", "bipod",
                                         "kill",         "headshot",  "wallbang",  "enemy_", "dummy",    "fire_",
                                         "underbarrel_", "slot_",     "stat_",     "perk_",  "medal_",   "menu_",
                                         "fortress_"};
    const int groupCount = static_cast<int>(sizeof GROUPS / sizeof GROUPS[0]);
    auto groupOf = [&](const std::string& name) {
        for (int g = 0; g < groupCount; ++g) {
            if (name.rfind(GROUPS[g], 0) == 0) return g;
        }
        return groupCount;
    };
    std::vector<std::string> names = ic.names();
    std::stable_sort(names.begin(), names.end(), [&](const std::string& x, const std::string& y) { return groupOf(x) < groupOf(y); });

    const int cols = 12;
    const int rows = std::max(1, (static_cast<int>(names.size()) + cols - 1) / cols);
    const float margin = 18.0f * scale, header = 52.0f * scale;
    const float cw = (static_cast<float>(width) - 2.0f * margin) / static_cast<float>(cols);
    const float ch = (static_cast<float>(height) - header - margin) / static_cast<float>(rows);
    const float largeSize = std::min(46.0f * scale, 0.50f * ch), smallSize = std::round(22.0f * scale);

    bool saved = false;
    for (int pass = 0; pass < 2; ++pass) {
        BeginDrawing();
        ClearBackground(Color{14, 18, 23, 255});
        const std::string title = "Milly · Icons (assets/icons, " + std::to_string(names.size()) +
                                  " files)  ·  large: menu size, small: HUD size";
        DrawTextEx(font, title.c_str(), Vector2{margin, 14.0f * scale}, 1.35f * static_cast<float>(fontPx), 0.0f,
                   Color{233, 236, 239, 255});
        DrawRectangleRec(Rectangle{margin, 44.0f * scale, 120.0f * scale, std::max(2.0f, 3.0f * scale)}, accentColor);
        for (std::size_t i = 0; i < names.size(); ++i) {
            const int col = static_cast<int>(i) % cols, row = static_cast<int>(i) / cols;
            const float x = margin + static_cast<float>(col) * cw, y = header + static_cast<float>(row) * ch;
            DrawRectangleRec(Rectangle{x + 3.0f * scale, y + 3.0f * scale, cw - 6.0f * scale, ch - 6.0f * scale}, Color{26, 32, 40, 255});
            const float ratio = ic.aspectRatio(names[i]);
            const bool wide = ratio > 1.5f;
            // Wide icons (weapons) are scaled to fit the cell width; the small sample sits underneath.
            const float h = wide ? std::max(8.0f, std::min(0.72f * largeSize, (cw - 22.0f * scale) / ratio)) : largeSize;
            const float totalW = wide ? h * ratio : h * ratio + 12.0f * scale + smallSize * ratio;
            const float x0 = x + 0.5f * (cw - totalW);
            const float cy = y + 9.0f * scale + 0.5f * largeSize;
            if (wide) {
                ic.draw(names[i], x0, y + 9.0f * scale, h, Color{238, 240, 242, 255});
                ic.draw(names[i], x + 0.5f * (cw - smallSize * ratio), y + 13.0f * scale + h, smallSize, accentColor);
            } else {
                ic.draw(names[i], x0, cy - 0.5f * h, h, Color{238, 240, 242, 255});
                ic.draw(names[i], x0 + h * ratio + 12.0f * scale, cy - 0.5f * smallSize, smallSize, accentColor);
            }
            const float labelSize = static_cast<float>(fontPx) * (names[i].size() > 20 ? 0.82f : 0.95f);
            const Vector2 tm = MeasureTextEx(font, names[i].c_str(), labelSize, 0.0f);
            DrawTextEx(font, names[i].c_str(), Vector2{x + 0.5f * (cw - tm.x), y + ch - tm.y - 9.0f * scale}, labelSize, 0.0f,
                       Color{160, 170, 182, 255});
        }
        if (imageFile && pass == 1) {
            rlDrawRenderBatchActive();
            Image img = LoadImageFromScreen();
            saved = img.data != nullptr && ExportImage(img, imageFile);
            if (img.data) UnloadImage(img);
        }
        EndDrawing();
    }
    if (customFont) UnloadFont(font);
    return saved;
}

// --- Dear ImGui ---------------------------------------------------------------------------------

void menuIconAt(ImDrawList* d, const char* name, float x, float y, float height, unsigned int color) {
    if (!d || !name) return;
    Icons& ic = icons();
    const Texture2D t = ic.texture(name, height);
    const float w = ic.width(name, height);
    const ImVec2 a(std::round(x), std::round(y));
    if (t.id == 0) {
        d->AddRect(a, ImVec2(a.x + height, a.y + height), color);
        return;
    }
    d->AddImage(ImTextureID(t.id), a, ImVec2(a.x + w, a.y + height), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
}

void menuIconCentered(ImDrawList* d, const char* name, float cx, float cy, float height, unsigned int color) {
    if (!d || !name) return;
    Icons& ic = icons();
    const Texture2D t = ic.texture(name, height);
    const float w = ic.width(name, height);
    const ImVec2 a(cx - 0.5f * w, cy - 0.5f * height);
    if (t.id == 0) {
        d->AddRect(a, ImVec2(a.x + height, a.y + height), color);
        return;
    }
    d->AddImage(ImTextureID(t.id), a, ImVec2(a.x + w, a.y + height), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
}

void menuIcon(const char* name, float height, unsigned int color) {
    if (!name) return;
    const float w = icons().width(name, height);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    // Center the icon vertically on the current text line.
    const float lineH = ImGui::GetTextLineHeight();
    const float offset = height < lineH ? 0.5f * (lineH - height) : 0.0f;
    const unsigned int c = color != 0 ? color : ImGui::GetColorU32(ImGuiCol_Text);
    menuIconAt(ImGui::GetWindowDrawList(), name, p.x, p.y + offset, height, c);
    ImGui::Dummy(ImVec2(w, std::max(height, lineH)));
}

} // namespace milly
