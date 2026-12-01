// UI icons: custom SVG files from `assets/icons/`, parsed with nanosvg.
// Each file is monochrome; the game uses only the alpha/shape and tints it when drawing.
// Rasterized at the exact pixel size needed (cached once), so icons stay crisp at any resolution.
//
// Files can be edited with any vector editor (e.g. Inkscape). Supported: paths, rects, circles,
// ellipses, lines, polygons, and groups with fill or stroke. Unsupported: text (convert to paths),
// masks, image gradients, and `<use>`.
#pragma once

#include <raylib.h>

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct ImDrawList;
struct ImVec2;

namespace milly {

class Icons {
public:
    // Reads all *.svg from the directory (call after InitWindow). Returns count loaded.
    int load(const std::string& dir);
    void shutdown();

    bool has(std::string_view name) const;
    int count() const;
    // All names (filename without .svg), sorted alphabetically.
    std::vector<std::string> names() const;
    // Names requested by the game that have no matching file (for logging).
    const std::vector<std::string>& missing() const { return missing_; }
    // Width divided by height (1 for square icons; weapons are wider).
    float aspectRatio(std::string_view name) const;
    // Width in pixels at this height.
    float width(std::string_view name, float height) const;

    // The icon at this height as a texture (id 0 if the icon does not exist).
    Texture2D texture(std::string_view name, float height);

    // Draws with raylib: (x, y) is the top-left corner. Returns width.
    float draw(std::string_view name, float x, float y, float height, Color color);
    // Draws with raylib centered at (cx, cy).
    void drawCentered(std::string_view name, float cx, float cy, float height, Color color);
    // With dark drop shadow underneath (for in-game HUD, legible against bright sky).
    float drawWithShadow(std::string_view name, float x, float y, float height, Color color);

private:
    struct Entry;
    // Hash-table lookup directly with string_view (no temporary std::string per call).
    struct NameHash {
        using is_transparent = void;
        std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
    };
    std::vector<Entry*> list_;
    std::unordered_map<std::string, Entry*, NameHash, std::equal_to<>> index_;
    std::vector<std::string> missing_;
    Entry* find(std::string_view name) const;
    Texture2D textureFrom(Entry* e, std::string_view name, float height);
};

// Rasterizes an SVG file in its own colors and returns a square image of the given size.
// Used for the application icon (assets/milly.svg). On error `data` is empty. Does not need a window.
Image loadSvgImage(const std::string& file, int size);

// The game's icon registry (shared by HUD and menus).
Icons& icons();

// Test image (--test-image icons): all icons on one sheet, large and at HUD size, with filenames
// underneath. Draws into the window and saves as PNG.
bool saveIconOverview(int fontCandidate, int accent, const char* imageFile);

// --- For menus (Dear ImGui) ------------------------------------------------------------------
// Icon as an inline element in the current row (like text). color 0 = text color.
void menuIcon(const char* name, float height, unsigned int color = 0);
// Icon at a fixed position (top-left corner) in a draw list.
void menuIconAt(ImDrawList* d, const char* name, float x, float y, float height, unsigned int color);
// Icon centered at (cx, cy).
void menuIconCentered(ImDrawList* d, const char* name, float cx, float cy, float height, unsigned int color);

} // namespace milly
