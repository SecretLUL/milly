#include "darstellung/ladebild.h"

#include "darstellung/schrift.h"
#include "darstellung/stil.h"
#include "darstellung/text.h"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

Ladebild::Ladebild(int schriftKandidat, int akzent) {
    const float m = static_cast<float>(GetRenderHeight()) / 1080.0f;
    const unsigned int a = akzentRgb(akzent);
    akzent_ = Color{static_cast<unsigned char>((a >> 16) & 0xFF), static_cast<unsigned char>((a >> 8) & 0xFF),
                    static_cast<unsigned char>(a & 0xFF), 255};
    gross_ = static_cast<int>(std::round(150.0f * m));
    const std::string datei = schriftDatei(schriftKandidat, true);
    if (!datei.empty()) {
        std::vector<int> zeichen;
        for (int c = 32; c <= 255; ++c) {
            if (c < 127 || c > 160) zeichen.push_back(c);
        }
        zeichen.push_back(0x2026); // …
        zeichen.push_back(0x2013); // –
        zeichen.push_back(0x00B7); // ·
        schrift_ = LoadFontEx(datei.c_str(), gross_, zeichen.data(), static_cast<int>(zeichen.size()));
        eigene_ = schrift_.texture.id != 0 && schrift_.glyphCount > 0;
        if (eigene_) {
            GenTextureMipmaps(&schrift_.texture);
            SetTextureFilter(schrift_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        const int kleinPx = std::clamp(static_cast<int>(std::round(40.0f * m)), 24, 72);
        schriftKlein_ = LoadFontEx(datei.c_str(), kleinPx, zeichen.data(), static_cast<int>(zeichen.size()));
        eigeneKlein_ = schriftKlein_.texture.id != 0 && schriftKlein_.glyphCount > 0;
        if (eigeneKlein_) {
            GenTextureMipmaps(&schriftKlein_.texture);
            SetTextureFilter(schriftKlein_.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }
    if (!eigene_) schrift_ = GetFontDefault();
    if (!eigeneKlein_) schriftKlein_ = schrift_;
}

Ladebild::~Ladebild() {
    if (eigene_) UnloadFont(schrift_);
    if (eigeneKlein_) UnloadFont(schriftKlein_);
}

bool Ladebild::zeichne(const char* text, float anteil, const char* klein, const char* bildDatei) {
    bool gespeichert = bildDatei == nullptr;
    const int breite = GetRenderWidth(), hoehe = GetRenderHeight();
    const float m = static_cast<float>(hoehe) / 1080.0f;
    BeginDrawing();
    ClearBackground(Color{9, 12, 15, 255});
    const char* titel = "MILLY";
    const float titelGroesse = static_cast<float>(gross_);
    const Vector2 mass = MeasureTextEx(schrift_, titel, titelGroesse, 0.0f);
    const float x = 0.5f * (static_cast<float>(breite) - mass.x);
    const float y = 0.5f * static_cast<float>(hoehe) - 0.62f * mass.y;
    DrawTextEx(schrift_, titel, Vector2{x, y}, titelGroesse, 0.0f, Color{233, 236, 239, 255});
    const float strichY = y + mass.y * 1.0f;
    DrawRectangleRec(Rectangle{x + 0.03f * mass.x, strichY, 0.30f * mass.x, std::max(3.0f, std::round(6.0f * m))}, akzent_);
    const float links = x + 0.03f * mass.x;
    const float textGroesse = std::round(26.0f * m);
    float zeileY = strichY + 26.0f * m;
    DrawTextEx(schriftKlein_, text, Vector2{links, zeileY}, textGroesse, 0.0f, Color{142, 153, 166, 255});
    zeileY += textGroesse * 1.45f;
    if (anteil >= 0.0f) {
        // Balken so breit wie der Titel (bei langen Texten ragt der Text darüber hinaus, das ist in Ordnung).
        const float balkenB = std::max(mass.x * 0.94f, 420.0f * m);
        const float balkenH = std::max(4.0f, std::round(8.0f * m));
        DrawRectangleRec(Rectangle{links, zeileY, balkenB, balkenH}, Color{38, 44, 52, 255});
        DrawRectangleRec(Rectangle{links, zeileY, balkenB * std::clamp(anteil, 0.0f, 1.0f), balkenH}, akzent_);
        zeileY += balkenH + 14.0f * m;
    }
    if (klein) {
        DrawTextEx(schriftKlein_, klein, Vector2{links, zeileY}, std::round(20.0f * m), 0.0f, Color{104, 114, 126, 255});
    }
    if (bildDatei) {
        rlDrawRenderBatchActive();
        Image bild = LoadImageFromScreen();
        gespeichert = bild.data != nullptr && ExportImage(bild, bildDatei);
        if (bild.data) UnloadImage(bild);
    }
    EndDrawing();
    return gespeichert;
}

bool zeigeLadebild(int schriftKandidat, int akzent, const char* bildDatei) {
    Ladebild bild(schriftKandidat, akzent);
    // Zweimal zeichnen: Bei doppeltem Bildpuffer steht das Bild dann sicher im sichtbaren Puffer.
    const char* text = T("start.laedt", "Wird geladen …");
    bild.zeichne(text);
    return bild.zeichne(text, -1.0f, nullptr, bildDatei);
}

} // namespace milly
