#include "client/loading_screen.h"

#include "client/font.h"
#include "client/style.h"
#include "client/text.h"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

LoadingScreen::LoadingScreen(int fontCandidate, int accent) {
    const float m = static_cast<float>(GetRenderHeight()) / 1080.0f;
    const unsigned int a = accentRgb(accent);
    accent_ = Color{static_cast<unsigned char>((a >> 16) & 0xFF), static_cast<unsigned char>((a >> 8) & 0xFF),
                    static_cast<unsigned char>(a & 0xFF), 255};
    large_ = static_cast<int>(std::round(150.0f * m));
    const std::string file = fontFile(fontCandidate, true);
    if (!file.empty()) {
        std::vector<int> chars;
        for (int c = 32; c <= 255; ++c) {
            if (c < 127 || c > 160) chars.push_back(c);
        }
        chars.push_back(0x2026); // ...
        chars.push_back(0x2013); // –
        chars.push_back(0x00B7); // ·
        font_ = LoadFontEx(file.c_str(), large_, chars.data(), static_cast<int>(chars.size()));
        owned_ = font_.texture.id != 0 && font_.glyphCount > 0;
        if (owned_) {
            GenTextureMipmaps(&font_.texture);
            SetTextureFilter(font_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        const int smallPx = std::clamp(static_cast<int>(std::round(40.0f * m)), 24, 72);
        fontSmall_ = LoadFontEx(file.c_str(), smallPx, chars.data(), static_cast<int>(chars.size()));
        ownedSmall_ = fontSmall_.texture.id != 0 && fontSmall_.glyphCount > 0;
        if (ownedSmall_) {
            GenTextureMipmaps(&fontSmall_.texture);
            SetTextureFilter(fontSmall_.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }
    if (!owned_) font_ = GetFontDefault();
    if (!ownedSmall_) fontSmall_ = font_;
}

LoadingScreen::~LoadingScreen() {
    if (owned_) UnloadFont(font_);
    if (ownedSmall_) UnloadFont(fontSmall_);
}

bool LoadingScreen::draw(const char* text, float ratio, const char* subtext, const char* imageFile) {
    bool saved = imageFile == nullptr;
    const int width = GetRenderWidth(), height = GetRenderHeight();
    const float m = static_cast<float>(height) / 1080.0f;
    BeginDrawing();
    ClearBackground(Color{9, 12, 15, 255});
    const char* title = "MILLY";
    const float titleSize = static_cast<float>(large_);
    const Vector2 dim = MeasureTextEx(font_, title, titleSize, 0.0f);
    const float x = 0.5f * (static_cast<float>(width) - dim.x);
    const float y = 0.5f * static_cast<float>(height) - 0.62f * dim.y;
    DrawTextEx(font_, title, Vector2{x, y}, titleSize, 0.0f, Color{233, 236, 239, 255});
    const float barY = y + dim.y * 1.0f;
    DrawRectangleRec(Rectangle{x + 0.03f * dim.x, barY, 0.30f * dim.x, std::max(3.0f, std::round(6.0f * m))}, accent_);
    const float left = x + 0.03f * dim.x;
    const float textSize = std::round(26.0f * m);
    float lineY = barY + 26.0f * m;
    DrawTextEx(fontSmall_, text, Vector2{left, lineY}, textSize, 0.0f, Color{142, 153, 166, 255});
    lineY += textSize * 1.45f;
    if (ratio >= 0.0f) {
        const float barW = std::max(dim.x * 0.94f, 420.0f * m);
        const float barH = std::max(4.0f, std::round(8.0f * m));
        DrawRectangleRec(Rectangle{left, lineY, barW, barH}, Color{38, 44, 52, 255});
        DrawRectangleRec(Rectangle{left, lineY, barW * std::clamp(ratio, 0.0f, 1.0f), barH}, accent_);
        lineY += barH + 14.0f * m;
    }
    if (subtext) {
        DrawTextEx(fontSmall_, subtext, Vector2{left, lineY}, std::round(20.0f * m), 0.0f, Color{104, 114, 126, 255});
    }
    if (imageFile) {
        rlDrawRenderBatchActive();
        Image img = LoadImageFromScreen();
        saved = img.data != nullptr && ExportImage(img, imageFile);
        if (img.data) UnloadImage(img);
    }
    EndDrawing();
    return saved;
}

bool showLoadingScreen(int fontCandidate, int accent, const char* imageFile) {
    LoadingScreen screen(fontCandidate, accent);
    // Draw twice: with double buffering, this guarantees the image is in the visible buffer.
    const char* text = T("startup.loading", "Loading ...");
    screen.draw(text);
    return screen.draw(text, -1.0f, nullptr, imageFile);
}

} // namespace milly
