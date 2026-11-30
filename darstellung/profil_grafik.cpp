// Spieler-Profil (30.11.2026): Profilbilder und Banner zeichnen (siehe profil_grafik.h).
#include "darstellung/profil_grafik.h"

#include "darstellung/symbole.h"
#include "darstellung/waffenmodell.h"
#include "darstellung/zeichner.h"
#include "kern/bau.h"
#include "kern/fortschritt.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

// Die Banner-Texturen des Zeichners sind 512 x 128 Pixel (siehe Zeichner::aktualisiereSkinVorschauen).
constexpr float BANNER_TEX_B = 512.0f;
constexpr float BANNER_TEX_H = 128.0f;
// Eigene Farb-SVGs werden einmal in dieser Größe ausgemalt (mit Mipmaps für kleine Darstellungen).
constexpr int BILD_TEX = 256;

// Das Standard-Bild „Rekrut“ und das Standard-Banner „Dienstgrau“ (leere Kennung, nicht im Katalog).
constexpr const char* STANDARD_SYMBOL = "person";
constexpr unsigned int STANDARD_BILD_FARBE = 0xC8CED6, STANDARD_BILD_GRUND = 0x2A3340;
constexpr unsigned int STANDARD_BANNER_FARBE = 0x39424E;

struct BildTextur {
    Texture2D textur{};
    bool versucht = false;
};
std::unordered_map<std::string, BildTextur>& bildTexturen() {
    static std::unordered_map<std::string, BildTextur> t;
    return t;
}
std::vector<std::string>& fehlende() {
    static std::vector<std::string> f;
    return f;
}

// Die Textur einer eigenen Farb-SVG aus assets/profil (id 0, wenn die Datei fehlt oder unlesbar ist).
Texture2D bildTextur(const std::string& datei) {
    BildTextur& b = bildTexturen()[datei];
    if (b.versucht) return b.textur;
    b.versucht = true;
    Image bild = ladeSvgBild("assets/profil/" + datei, BILD_TEX);
    if (!bild.data) {
        if (std::find(fehlende().begin(), fehlende().end(), datei) == fehlende().end()) fehlende().push_back(datei);
        return b.textur;
    }
    b.textur = LoadTextureFromImage(bild);
    UnloadImage(bild);
    if (b.textur.id != 0) {
        GenTextureMipmaps(&b.textur);
        SetTextureFilter(b.textur, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(b.textur, TEXTURE_WRAP_CLAMP);
    }
    return b.textur;
}

unsigned int skaliert(unsigned int rgb, float faktor) {
    const float f = std::clamp(faktor, 0.0f, 2.0f);
    const auto k = [f](unsigned int v) { return static_cast<unsigned int>(std::clamp(static_cast<float>(v) * f, 0.0f, 255.0f)); };
    return (k((rgb >> 16) & 0xFFu) << 16) | (k((rgb >> 8) & 0xFFu) << 8) | k(rgb & 0xFFu);
}

ImU32 imFarbe(unsigned int rgb, float helligkeit, float deckkraft = 1.0f) {
    const unsigned int c = skaliert(rgb, helligkeit);
    const float a = std::clamp(deckkraft, 0.0f, 1.0f) * ImGui::GetStyle().Alpha;
    return IM_COL32((c >> 16) & 0xFFu, (c >> 8) & 0xFFu, c & 0xFFu, static_cast<int>(a * 255.0f));
}

Color rlFarbe(unsigned int rgb, float deckkraft) {
    return Color{static_cast<unsigned char>((rgb >> 16) & 0xFFu), static_cast<unsigned char>((rgb >> 8) & 0xFFu),
                 static_cast<unsigned char>(rgb & 0xFFu),
                 static_cast<unsigned char>(std::clamp(deckkraft, 0.0f, 1.0f) * 255.0f)};
}

// Was vom Bild zu zeichnen ist: Symbol + Farben oder eine eigene Datei, dazu der Rahmen.
struct BildStil {
    std::string symbol = STANDARD_SYMBOL;
    std::string datei;
    unsigned int farbe = STANDARD_BILD_FARBE, grund = STANDARD_BILD_GRUND;
    ProfilRahmen rahmen = ProfilRahmen::Grau;
};
BildStil bildStil(const Werte& werte, const std::string& bildId) {
    BildStil s;
    const ProfilTeilWerte* p = findeProfilTeil(werte, bildId);
    if (!p || p->art != ProfilArt::Bild) return s;
    s.symbol = p->symbol;
    s.datei = p->datei;
    s.farbe = p->farbe;
    s.grund = p->grund;
    s.rahmen = p->rahmen;
    return s;
}

// Welcher Ausschnitt der 4:1-Banner-Textur ein Rechteck mit diesem Seitenverhältnis füllt (mittig beschnitten).
void bannerAusschnitt(float breite, float hoehe, float* u0, float* u1, float* v0, float* v1) {
    const float ziel = breite / std::max(hoehe, 1.0f);
    const float tex = BANNER_TEX_B / BANNER_TEX_H;
    *u0 = 0.0f;
    *u1 = 1.0f;
    *v0 = 0.0f;
    *v1 = 1.0f;
    if (ziel < tex) {
        const float halb = 0.5f * ziel / tex;
        *u0 = 0.5f - halb;
        *u1 = 0.5f + halb;
    } else {
        const float halb = 0.5f * tex / ziel;
        *v0 = 0.5f - halb;
        *v1 = 0.5f + halb;
    }
}

// Muster und Grundfarbe eines Banners; textur = 0, wenn es einfarbig ist oder die Textur (noch) fehlt.
struct BannerStil {
    unsigned int farbe = STANDARD_BANNER_FARBE;
    unsigned int textur = 0;
};
BannerStil bannerStil(const Werte& werte, const std::string& bannerId, const ProfilTexturen* texturen) {
    BannerStil s;
    const ProfilTeilWerte* p = findeProfilTeil(werte, bannerId);
    if (!p || p->art != ProfilArt::Banner) return s;
    s.farbe = p->farbe;
    if (p->muster.empty()) return s;
    if (const AttachmentWerte* a = findeAttachment(werte, p->muster, WaffenKlasse::Sturmgewehr)) {
        if (a->hatFarbe) s.farbe = a->farbe; // bis die Textur da ist: die Grundfarbe des Musters
    }
    if (texturen) {
        const auto it = texturen->find(profilBannerSchluessel(p->muster));
        if (it != texturen->end()) s.textur = it->second;
    }
    return s;
}

} // namespace

unsigned int profilRahmenFarbe(ProfilRahmen rahmen) {
    switch (rahmen) {
    case ProfilRahmen::Grau: return 0x5A6470;
    case ProfilRahmen::Bronze: return 0xB87A45;
    case ProfilRahmen::Silber: return 0xC9D1DA;
    case ProfilRahmen::Gold: return 0xE8B93A;
    }
    return 0x5A6470;
}

std::string profilBannerSchluessel(const std::string& musterId) {
    return "banner:" + musterId;
}

void sammleBannerWunsch(const Werte& werte, const std::string& bannerId, std::vector<SkinVorschauWunsch>& wuensche) {
    const ProfilTeilWerte* p = findeProfilTeil(werte, bannerId);
    if (!p || p->art != ProfilArt::Banner || p->muster.empty()) return;
    const AttachmentWerte* a = findeAttachment(werte, p->muster, WaffenKlasse::Sturmgewehr);
    if (!a) return;
    const std::string schluessel = profilBannerSchluessel(p->muster);
    for (const SkinVorschauWunsch& w : wuensche) {
        if (w.id == schluessel) return; // schon verlangt (zwei Spieler mit demselben Banner)
    }
    SkinVorschauWunsch w;
    w.id = schluessel;
    w.farbe = a->hatFarbe ? a->farbe : 0x5E6670u;
    w.art = a->muster == TarnMuster::Keins ? InstanzArt::WaffenStahl : tarnMusterZuInstanzArt(a->muster);
    w.animiert = a->skinKategorie == SkinKategorie::Animiert || a->skinKategorie == SkinKategorie::Reaktiv;
    w.banner = true;
    wuensche.push_back(std::move(w));
}

void menueProfilBild(ImDrawList* d, const Werte& werte, const std::string& bildId, float x, float y, float groesse,
                     float helligkeit) {
    if (!d || groesse < 2.0f) return;
    const BildStil s = bildStil(werte, bildId);
    const ImVec2 a(std::round(x), std::round(y));
    const ImVec2 b(a.x + std::round(groesse), a.y + std::round(groesse));
    const float g = b.x - a.x;
    const float rahmenDicke = std::max(1.5f, std::round(0.045f * g));
    bool gezeichnet = false;
    if (!s.datei.empty()) {
        const Texture2D t = bildTextur(s.datei);
        if (t.id != 0) {
            d->AddRectFilled(a, b, imFarbe(0x10141A, helligkeit));
            d->AddImage(ImTextureID(static_cast<std::uintptr_t>(t.id)), a, b, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                        imFarbe(0xFFFFFF, helligkeit));
            gezeichnet = true;
        }
    }
    if (!gezeichnet) {
        // Emblem: Grund mit leichtem Verlauf (oben heller), darauf das Symbol.
        d->AddRectFilledMultiColor(a, b, imFarbe(s.grund, 1.18f * helligkeit), imFarbe(s.grund, 1.18f * helligkeit),
                                   imFarbe(s.grund, 0.78f * helligkeit), imFarbe(s.grund, 0.78f * helligkeit));
        const char* symbol = s.symbol.empty() ? STANDARD_SYMBOL : s.symbol.c_str();
        const float v = std::max(symbole().verhaeltnis(symbol), 0.01f);
        const float hoehe = v > 1.0f ? 0.62f * g / v : 0.62f * g; // breite Symbole passen in die Breite
        menueSymbolMitte(d, symbol, 0.5f * (a.x + b.x), 0.5f * (a.y + b.y), hoehe, imFarbe(s.farbe, helligkeit));
    }
    const float halb = 0.5f * rahmenDicke;
    d->AddRect(ImVec2(a.x + halb, a.y + halb), ImVec2(b.x - halb, b.y - halb),
               imFarbe(profilRahmenFarbe(s.rahmen), helligkeit), 0.0f, 0, rahmenDicke);
}

void menueProfilBanner(ImDrawList* d, const Werte& werte, const std::string& bannerId, const ProfilTexturen* texturen,
                       float ax, float ay, float bx, float by, float rundung, float helligkeit) {
    if (!d || bx - ax < 2.0f || by - ay < 2.0f) return;
    const BannerStil s = bannerStil(werte, bannerId, texturen);
    const ImVec2 a(ax, ay), b(bx, by);
    if (s.textur != 0) {
        float u0, u1, v0, v1;
        bannerAusschnitt(bx - ax, by - ay, &u0, &u1, &v0, &v1);
        // Die Textur steht auf dem Kopf (OpenGL): oben und unten tauschen, wie bei den Skin-Kacheln der Werkbank.
        d->AddImageRounded(ImTextureID(static_cast<std::uintptr_t>(s.textur)), a, b, ImVec2(u0, 1.0f - v0),
                           ImVec2(u1, 1.0f - v1), imFarbe(0xFFFFFF, helligkeit), rundung);
        return;
    }
    if (rundung > 0.5f) {
        d->AddRectFilled(a, b, imFarbe(s.farbe, 0.92f * helligkeit), rundung);
    } else {
        d->AddRectFilledMultiColor(a, b, imFarbe(s.farbe, 1.15f * helligkeit), imFarbe(s.farbe, 0.80f * helligkeit),
                                   imFarbe(s.farbe, 0.62f * helligkeit), imFarbe(s.farbe, 0.95f * helligkeit));
    }
}

void zeichneProfilBild(const Werte& werte, const std::string& bildId, float x, float y, float groesse, float deckkraft) {
    if (groesse < 2.0f) return;
    const BildStil s = bildStil(werte, bildId);
    const Rectangle r{std::round(x), std::round(y), std::round(groesse), std::round(groesse)};
    const float rahmenDicke = std::max(1.5f, std::round(0.045f * r.width));
    bool gezeichnet = false;
    if (!s.datei.empty()) {
        const Texture2D t = bildTextur(s.datei);
        if (t.id != 0) {
            DrawRectangleRec(r, rlFarbe(0x10141A, deckkraft));
            DrawTexturePro(t, Rectangle{0.0f, 0.0f, static_cast<float>(t.width), static_cast<float>(t.height)}, r,
                           Vector2{0.0f, 0.0f}, 0.0f, rlFarbe(0xFFFFFF, deckkraft));
            gezeichnet = true;
        }
    }
    if (!gezeichnet) {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height),
                               rlFarbe(skaliert(s.grund, 1.18f), deckkraft), rlFarbe(skaliert(s.grund, 0.78f), deckkraft));
        const std::string symbol = s.symbol.empty() ? STANDARD_SYMBOL : s.symbol;
        const float v = std::max(symbole().verhaeltnis(symbol), 0.01f);
        const float hoehe = v > 1.0f ? 0.62f * r.width / v : 0.62f * r.width;
        symbole().zeichneMitte(symbol, r.x + 0.5f * r.width, r.y + 0.5f * r.height, hoehe, rlFarbe(s.farbe, deckkraft));
    }
    DrawRectangleLinesEx(r, rahmenDicke, rlFarbe(profilRahmenFarbe(s.rahmen), deckkraft));
}

void zeichneProfilBanner(const Werte& werte, const std::string& bannerId, const ProfilTexturen* texturen, Rectangle r,
                         float deckkraft) {
    if (r.width < 2.0f || r.height < 2.0f) return;
    const BannerStil s = bannerStil(werte, bannerId, texturen);
    if (s.textur != 0) {
        float u0, u1, v0, v1;
        bannerAusschnitt(r.width, r.height, &u0, &u1, &v0, &v1);
        Texture2D t{};
        t.id = s.textur;
        t.width = static_cast<int>(BANNER_TEX_B);
        t.height = static_cast<int>(BANNER_TEX_H);
        t.mipmaps = 1;
        t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        // Negative Höhe: Die Textur steht auf dem Kopf (OpenGL).
        const Rectangle quelle{u0 * BANNER_TEX_B, v0 * BANNER_TEX_H, (u1 - u0) * BANNER_TEX_B, -(v1 - v0) * BANNER_TEX_H};
        DrawTexturePro(t, quelle, r, Vector2{0.0f, 0.0f}, 0.0f, rlFarbe(0xFFFFFF, deckkraft));
        return;
    }
    DrawRectangleGradientH(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height),
                           rlFarbe(skaliert(s.farbe, 1.10f), deckkraft), rlFarbe(skaliert(s.farbe, 0.70f), deckkraft));
}

const std::vector<std::string>& profilGrafikFehlende() {
    return fehlende();
}

void beendeProfilGrafik() {
    for (auto& [datei, b] : bildTexturen()) {
        if (b.textur.id != 0) UnloadTexture(b.textur);
    }
    bildTexturen().clear();
}

} // namespace milly
