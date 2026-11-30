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

// nanosvg besteht aus zwei Kopfdateien; hier (und nur hier) wird ihr Code übersetzt.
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

struct Symbole::Eintrag {
    std::string name;
    NSVGimage* bild = nullptr;
    std::map<int, Texture2D> texturen; // nach Höhe in Pixeln
};

namespace {

NSVGrasterizer* g_maler = nullptr;

// Hohe Raster-Stufen (mindestens 2x Überabtastung + Mipmaps + Trilinear-Filter):
// So bleiben Medaillen-, Waffen- und Menü-Symbole in jeder Größe gestochen scharf,
// und Pop-Animationen legen nicht in jedem Bild eine neue Textur an.
int rasterHoehe(float hoehe) {
    if (hoehe <= 64.0f) return 128;
    if (hoehe <= 128.0f) return 256;
    if (hoehe <= 256.0f) return 512;
    return 1024;
}

} // namespace

Image ladeSvgBild(const std::string& datei, int groesse) {
    Image leer{};
    std::ifstream ein(datei, std::ios::binary);
    if (!ein || groesse < 1) return leer;
    std::stringstream inhalt;
    inhalt << ein.rdbuf();
    const std::string text = inhalt.str();
    std::vector<char> kopie(text.begin(), text.end()); // nsvgParse verändert den Text
    kopie.push_back('\0');
    NSVGimage* bild = nsvgParse(kopie.data(), "px", 96.0f);
    if (!bild) return leer;
    if (bild->width <= 0.0f || bild->height <= 0.0f || !bild->shapes) {
        nsvgDelete(bild);
        return leer;
    }
    NSVGrasterizer* maler = nsvgCreateRasterizer();
    const float mass = static_cast<float>(groesse) / std::max(bild->width, bild->height);
    Image ergebnis = GenImageColor(groesse, groesse, Color{0, 0, 0, 0});
    ImageFormat(&ergebnis, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const float dx = (static_cast<float>(groesse) - bild->width * mass) * 0.5f;
    const float dy = (static_cast<float>(groesse) - bild->height * mass) * 0.5f;
    nsvgRasterize(maler, bild, dx, dy, mass, static_cast<unsigned char*>(ergebnis.data), groesse, groesse, groesse * 4);
    nsvgDeleteRasterizer(maler);
    nsvgDelete(bild);
    return ergebnis;
}

int Symbole::lade(const std::string& ordner) {
    beende();
    std::error_code ec;
    std::vector<std::filesystem::path> dateien;
    for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(ordner), ec)) {
        if (e.is_regular_file() && e.path().extension() == ".svg") dateien.push_back(e.path());
    }
    std::sort(dateien.begin(), dateien.end());
    // Die Dateien haben englische Namen; das Spiel verlangt die Symbole über seine Kennungen (z. B. "waffe_mp").
    // ids.toml im selben Ordner ordnet zu: kennung = "dateiname". Ohne Eintrag gilt der Dateiname als Kennung.
    std::unordered_map<std::string, std::string> kennungZuDatei;
    {
        std::ifstream zuordnung(std::filesystem::path(ordner) / "ids.toml");
        std::string zeile;
        while (std::getline(zuordnung, zeile)) {
            const std::size_t gleich = zeile.find('=');
            const std::size_t auf = zeile.find('"');
            const std::size_t zu = zeile.rfind('"');
            if (zeile.empty() || zeile[0] == '#' || gleich == std::string::npos || auf == std::string::npos || zu <= auf) continue;
            std::string kennung = zeile.substr(0, gleich);
            while (!kennung.empty() && (kennung.back() == ' ' || kennung.back() == '\t')) kennung.pop_back();
            if (!kennung.empty()) kennungZuDatei[zeile.substr(auf + 1, zu - auf - 1)] = kennung;
        }
    }
    for (const std::filesystem::path& pfad : dateien) {
        std::ifstream datei(pfad, std::ios::binary);
        if (!datei) continue;
        std::stringstream inhalt;
        inhalt << datei.rdbuf();
        std::string text = inhalt.str();
        // nsvgParse verändert den Text beim Lesen: Es bekommt eine eigene Kopie.
        std::vector<char> kopie(text.begin(), text.end());
        kopie.push_back('\0');
        NSVGimage* bild = nsvgParse(kopie.data(), "px", 96.0f);
        if (!bild) continue;
        if (bild->width <= 0.0f || bild->height <= 0.0f || !bild->shapes) {
            nsvgDelete(bild);
            continue;
        }
        Eintrag* e = new Eintrag;
        e->name = pfad.stem().string(); // die Dateinamen der Symbole sind reines ASCII
        if (const auto zu = kennungZuDatei.find(e->name); zu != kennungZuDatei.end()) e->name = zu->second;
        e->bild = bild;
        liste_.push_back(e);
        index_.emplace(e->name, e);
    }
    return static_cast<int>(liste_.size());
}

void Symbole::beende() {
    for (Eintrag* e : liste_) {
        for (auto& [hoehe, t] : e->texturen) {
            if (t.id != 0) UnloadTexture(t);
        }
        if (e->bild) nsvgDelete(e->bild);
        delete e;
    }
    liste_.clear();
    index_.clear();
    fehlend_.clear();
    if (g_maler) {
        nsvgDeleteRasterizer(g_maler);
        g_maler = nullptr;
    }
}

Symbole::Eintrag* Symbole::finde(std::string_view name) const {
    const auto it = index_.find(name);
    return it != index_.end() ? it->second : nullptr;
}

bool Symbole::gibt(std::string_view name) const {
    return finde(name) != nullptr;
}

int Symbole::anzahl() const {
    return static_cast<int>(liste_.size());
}

std::vector<std::string> Symbole::namen() const {
    std::vector<std::string> n;
    for (const Eintrag* e : liste_) n.push_back(e->name);
    return n;
}

float Symbole::verhaeltnis(std::string_view name) const {
    const Eintrag* e = finde(name);
    return e ? e->bild->width / e->bild->height : 1.0f;
}

float Symbole::breite(std::string_view name, float hoehe) const {
    return hoehe * verhaeltnis(name);
}

Texture2D Symbole::textur(std::string_view name, float hoehe) {
    return texturVon(finde(name), name, hoehe);
}

Texture2D Symbole::texturVon(Eintrag* e, std::string_view name, float hoehe) {
    if (!e) {
        if (std::find(fehlend_.begin(), fehlend_.end(), name) == fehlend_.end()) fehlend_.emplace_back(name);
        return Texture2D{};
    }
    const int h = rasterHoehe(hoehe);
    const auto gefunden = e->texturen.find(h);
    if (gefunden != e->texturen.end()) return gefunden->second;

    if (!g_maler) g_maler = nsvgCreateRasterizer();
    float mass = static_cast<float>(h) / e->bild->height;
    int b = std::max(1, static_cast<int>(std::ceil(e->bild->width * mass - 0.01f)));
    int rh = h;
    if (b > 2048) {
        mass = 2048.0f / e->bild->width;
        b = 2048;
        rh = std::max(1, static_cast<int>(std::ceil(e->bild->height * mass - 0.01f)));
    }
    std::vector<unsigned char> punkte(static_cast<std::size_t>(b) * static_cast<std::size_t>(rh) * 4, 0);
    if (g_maler) nsvgRasterize(g_maler, e->bild, 0.0f, 0.0f, mass, punkte.data(), b, rh, b * 4);
    // Nur die Form zählt: weiß mit der Deckkraft des Symbols. Die Farbe kommt beim Zeichnen dazu.
    // Da RGB überall 255 ist, erzeugen Mipmaps keinerlei dunkle Ränder.
    for (std::size_t i = 0; i + 3 < punkte.size(); i += 4) {
        punkte[i] = punkte[i + 1] = punkte[i + 2] = 255;
    }
    Image bild{};
    bild.data = punkte.data();
    bild.width = b;
    bild.height = rh;
    bild.mipmaps = 1;
    bild.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    Texture2D t = LoadTextureFromImage(bild);
    if (t.id != 0) {
        GenTextureMipmaps(&t);
        SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    }
    e->texturen[h] = t;
    return t;
}

float Symbole::zeichne(std::string_view name, float x, float y, float hoehe, Color farbe) {
    Eintrag* e = finde(name); // einmal suchen statt je einmal für Textur und Breite
    const Texture2D t = texturVon(e, name, hoehe);
    const float b = hoehe * (e ? e->bild->width / e->bild->height : 1.0f);
    if (t.id == 0) {
        // Fehlt die Datei, bleibt ein dünner Rahmen: So fällt es im Bild auf, statt still zu fehlen.
        DrawRectangleLinesEx(Rectangle{x, y, hoehe, hoehe}, 1.0f, farbe);
        return hoehe;
    }
    DrawTexturePro(t, Rectangle{0.0f, 0.0f, static_cast<float>(t.width), static_cast<float>(t.height)},
                   Rectangle{std::round(x), std::round(y), b, hoehe}, Vector2{0.0f, 0.0f}, 0.0f, farbe);
    return b;
}

void Symbole::zeichneMitte(std::string_view name, float mx, float my, float hoehe, Color farbe) {
    Eintrag* e = finde(name);
    const Texture2D t = texturVon(e, name, hoehe);
    const float b = hoehe * (e ? e->bild->width / e->bild->height : 1.0f);
    if (t.id == 0) {
        DrawRectangleLinesEx(Rectangle{mx - 0.5f * hoehe, my - 0.5f * hoehe, hoehe, hoehe}, 1.0f, farbe);
        return;
    }
    // Ohne Ganzzahl-Rundung, damit zentrierte Pop-Animationen (z. B. Medaillen) ruhig und ohne 1-px-Sprünge skalieren.
    DrawTexturePro(t, Rectangle{0.0f, 0.0f, static_cast<float>(t.width), static_cast<float>(t.height)},
                   Rectangle{mx - 0.5f * b, my - 0.5f * hoehe, b, hoehe}, Vector2{0.0f, 0.0f}, 0.0f, farbe);
}

float Symbole::zeichneMitSchatten(std::string_view name, float x, float y, float hoehe, Color farbe) {
    const float versatz = std::max(1.0f, hoehe * 0.05f);
    const Color schatten{0, 0, 0, static_cast<unsigned char>(170 * static_cast<int>(farbe.a) / 255)};
    zeichne(name, x + versatz, y + versatz, hoehe, schatten);
    return zeichne(name, x, y, hoehe, farbe);
}

Symbole& symbole() {
    static Symbole s;
    return s;
}

bool speichereSymbolUebersicht(int schriftKandidat, int akzent, const char* bildDatei) {
    Symbole& s = symbole();
    const int breite = GetRenderWidth(), hoehe = GetRenderHeight();
    const float m = static_cast<float>(hoehe) / 1080.0f;
    const unsigned int a = akzentRgb(akzent);
    const Color akzentFarbe{static_cast<unsigned char>((a >> 16) & 0xFF), static_cast<unsigned char>((a >> 8) & 0xFF),
                            static_cast<unsigned char>(a & 0xFF), 255};

    Font schrift{};
    bool eigene = false;
    const std::string datei = schriftDatei(schriftKandidat, false);
    const int schriftPx = std::max(12, static_cast<int>(std::round(17.0f * m)));
    if (!datei.empty()) {
        std::vector<int> zeichen;
        for (int c = 32; c <= 255; ++c) {
            if (c < 127 || c > 160) zeichen.push_back(c);
        }
        schrift = LoadFontEx(datei.c_str(), schriftPx * 2, zeichen.data(), static_cast<int>(zeichen.size()));
        eigene = schrift.texture.id != 0 && schrift.glyphCount > 0;
        if (eigene) SetTextureFilter(schrift.texture, TEXTURE_FILTER_BILINEAR);
    }
    if (!eigene) schrift = GetFontDefault();

    // Reihenfolge: nach Gruppen (Anfang des Dateinamens), in jeder Gruppe nach dem Alphabet.
    static const char* const GRUPPEN[] = {"waffe_",      "kategorie_", "messer",
                                          "granate_",    "fass",       "explosion",    "platte",  "magazin",        "zweibein",
                                          "kill",        "kopfschuss", "wandkill",     "gegner_", "puppe",          "feuer_",
                                          "unterlauf_",  "slot_",      "wert_",        "perk_",   "medaille_",      "menue_"};
    const int gruppenAnzahl = static_cast<int>(sizeof GRUPPEN / sizeof GRUPPEN[0]);
    auto gruppe = [&](const std::string& name) {
        for (int g = 0; g < gruppenAnzahl; ++g) {
            if (name.rfind(GRUPPEN[g], 0) == 0) return g;
        }
        return gruppenAnzahl;
    };
    std::vector<std::string> namen = s.namen();
    std::stable_sort(namen.begin(), namen.end(), [&](const std::string& x, const std::string& y) { return gruppe(x) < gruppe(y); });

    const int spalten = 12;
    const int zeilen = std::max(1, (static_cast<int>(namen.size()) + spalten - 1) / spalten);
    const float rand = 18.0f * m, kopf = 52.0f * m;
    const float zb = (static_cast<float>(breite) - 2.0f * rand) / static_cast<float>(spalten);
    const float zh = (static_cast<float>(hoehe) - kopf - rand) / static_cast<float>(zeilen);
    const float gross = std::min(46.0f * m, 0.50f * zh), klein = std::round(22.0f * m);

    bool gespeichert = false;
    for (int durchgang = 0; durchgang < 2; ++durchgang) {
        BeginDrawing();
        ClearBackground(Color{14, 18, 23, 255});
        const std::string titel = "Milly · Symbole (assets/icons, " + std::to_string(namen.size()) +
                                  " Dateien)  ·  groß: wie in den Menüs, klein daneben: wie in der Anzeige";
        DrawTextEx(schrift, titel.c_str(), Vector2{rand, 14.0f * m}, 1.35f * static_cast<float>(schriftPx), 0.0f,
                   Color{233, 236, 239, 255});
        DrawRectangleRec(Rectangle{rand, 44.0f * m, 120.0f * m, std::max(2.0f, 3.0f * m)}, akzentFarbe);
        for (std::size_t i = 0; i < namen.size(); ++i) {
            const int sp = static_cast<int>(i) % spalten, ze = static_cast<int>(i) / spalten;
            const float x = rand + static_cast<float>(sp) * zb, y = kopf + static_cast<float>(ze) * zh;
            DrawRectangleRec(Rectangle{x + 3.0f * m, y + 3.0f * m, zb - 6.0f * m, zh - 6.0f * m}, Color{26, 32, 40, 255});
            const float v = s.verhaeltnis(namen[i]);
            const bool breit = v > 1.5f;
            // Breite Symbole (Waffen) werden so hoch gezeichnet, dass sie in das Feld passen; das kleine Muster steht darunter.
            const float h = breit ? std::max(8.0f, std::min(0.72f * gross, (zb - 22.0f * m) / v)) : gross;
            const float gesamt = breit ? h * v : h * v + 12.0f * m + klein * v;
            const float x0 = x + 0.5f * (zb - gesamt);
            const float my = y + 9.0f * m + 0.5f * gross;
            if (breit) {
                s.zeichne(namen[i], x0, y + 9.0f * m, h, Color{238, 240, 242, 255});
                s.zeichne(namen[i], x + 0.5f * (zb - klein * v), y + 13.0f * m + h, klein, akzentFarbe);
            } else {
                s.zeichne(namen[i], x0, my - 0.5f * h, h, Color{238, 240, 242, 255});
                s.zeichne(namen[i], x0 + h * v + 12.0f * m, my - 0.5f * klein, klein, akzentFarbe);
            }
            const float tg = static_cast<float>(schriftPx) * (namen[i].size() > 20 ? 0.82f : 0.95f);
            const Vector2 tm = MeasureTextEx(schrift, namen[i].c_str(), tg, 0.0f);
            DrawTextEx(schrift, namen[i].c_str(), Vector2{x + 0.5f * (zb - tm.x), y + zh - tm.y - 9.0f * m}, tg, 0.0f,
                       Color{160, 170, 182, 255});
        }
        if (bildDatei && durchgang == 1) {
            rlDrawRenderBatchActive();
            Image bild = LoadImageFromScreen();
            gespeichert = bild.data != nullptr && ExportImage(bild, bildDatei);
            if (bild.data) UnloadImage(bild);
        }
        EndDrawing();
    }
    if (eigene) UnloadFont(schrift);
    return gespeichert;
}

// --- Dear ImGui ---------------------------------------------------------------------------------

void menueSymbolBei(ImDrawList* d, const char* name, float x, float y, float hoehe, unsigned int farbe) {
    if (!d || !name) return;
    Symbole& s = symbole();
    const Texture2D t = s.textur(name, hoehe);
    const float b = s.breite(name, hoehe);
    const ImVec2 a(std::round(x), std::round(y));
    if (t.id == 0) {
        d->AddRect(a, ImVec2(a.x + hoehe, a.y + hoehe), farbe);
        return;
    }
    d->AddImage(ImTextureID(t.id), a, ImVec2(a.x + b, a.y + hoehe), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), farbe);
}

void menueSymbolMitte(ImDrawList* d, const char* name, float mx, float my, float hoehe, unsigned int farbe) {
    if (!d || !name) return;
    Symbole& s = symbole();
    const Texture2D t = s.textur(name, hoehe);
    const float b = s.breite(name, hoehe);
    const ImVec2 a(mx - 0.5f * b, my - 0.5f * hoehe);
    if (t.id == 0) {
        d->AddRect(a, ImVec2(a.x + hoehe, a.y + hoehe), farbe);
        return;
    }
    d->AddImage(ImTextureID(t.id), a, ImVec2(a.x + b, a.y + hoehe), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), farbe);
}

void menueSymbol(const char* name, float hoehe, unsigned int farbe) {
    if (!name) return;
    const float b = symbole().breite(name, hoehe);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    // In einer Textzeile sitzt das Symbol auf der Mitte der Zeile.
    const float zeile = ImGui::GetTextLineHeight();
    const float versatz = hoehe < zeile ? 0.5f * (zeile - hoehe) : 0.0f;
    const unsigned int f = farbe != 0 ? farbe : ImGui::GetColorU32(ImGuiCol_Text);
    menueSymbolBei(ImGui::GetWindowDrawList(), name, p.x, p.y + versatz, hoehe, f);
    ImGui::Dummy(ImVec2(b, std::max(hoehe, zeile)));
}

} // namespace milly
