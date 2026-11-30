// Direkte OpenGL-Aufrufe für das, was raylib nicht anbietet:
// HDR-Zeichenziel mit Kantenglättung (MSAA), Zwischenbilder für Bildeffekte
// (Eckenschatten, Leuchten, abgestimmte Farben), Schattenkarten und Tiefen-Kopie.
#pragma once

namespace milly {

struct MsaaZiel {
    unsigned int fbo = 0;
    unsigned int farbe = 0;
    unsigned int tiefe = 0;
    int breite = 0;
    int hoehe = 0;
    int proben = 0; // tatsächlich von der Grafikkarte gelieferte Stufe (1 = ohne MSAA, 2, 4 ...)
    bool hdr = false;
};

// Legt ein Zeichenziel an (optional mit MSAA und HDR GL_RGBA16F). Bei einem Fehler ist fbo == 0.
MsaaZiel erzeugeMsaaZiel(int breite, int hoehe, int gewuenschteProben, bool hdr = true);
void loescheMsaaZiel(MsaaZiel& ziel);

// Einfaches Textur-Zeichenziel (ohne MSAA, ohne Tiefe) für HDR-Auflösung, Bloom und SSAO.
struct FarbZiel {
    unsigned int fbo = 0;
    unsigned int textur = 0;
    int breite = 0;
    int hoehe = 0;
};
// hdr = true: GL_RGBA16F, einkanal = true: GL_R8 (für Eckenschatten), sonst GL_RGBA8.
FarbZiel erzeugeFarbZiel(int breite, int hoehe, bool hdr, bool einkanal = false);
void loescheFarbZiel(FarbZiel& ziel);

// Rechnet das geglättete Bild in ein normales Zeichenziel gleicher Größe und gleichen Formats um.
void loeseAuf(unsigned int vonFbo, unsigned int nachFbo, int breite, int hoehe);

// Kopiert ein normales Zeichenziel ins Fenster (bei anderer Größe skaliert).
void kopiereInsFenster(unsigned int vonFbo, int breite, int hoehe, int fensterBreite, int fensterHoehe);

// Lädt dynamische Instanz-/Teilchendaten mit Buffer-Orphaning (glBufferData(NULL, GL_STREAM_DRAW) + glBufferSubData),
// damit Multithread-OpenGL-Treiber bei mehreren Uploads pro Frame nicht auf alte GPU-Jobs warten oder verriegeln.
void ladePufferMitOrphaning(unsigned int vboId, int kapazitaetBytes, const void* daten, int datenBytes);

// Begrenzt per OpenGL-Fence die Anzahl vorausgerenderter Bilder (max. 2 Bilder in der GPU-Warteschlange).
struct GpuRahmenBremse {
    void* zaeune[3] = {nullptr, nullptr, nullptr};
    int platz = 0;
};
void gpuRahmenMarkierenUndBegrenzen(GpuRahmenBremse& bremse);
void loescheGpuRahmenBremse(GpuRahmenBremse& bremse);

// Schattenkarte: Zeichenziel nur mit Tiefe, ohne Farbe, mit weißem Rand (außerhalb = kein Schatten).
void stelleNurTiefeEin(unsigned int fbo, unsigned int tiefenTextur);
// Leichtes Tiefen-Versetzen beim Zeichnen der Schattenkarte gegen Schatten-Streifen (Shadow Acne).
void schattenVersatzAn();
void schattenVersatzAus();

// Löscht Farbe (in linearen Werten 0..1) und Tiefe des aktuellen Zeichenziels.
void loescheFarbeUndTiefeLinear(float r, float g, float b);

// Löscht nur die Tiefe des aktuellen Zeichenziels (die Farbe bleibt).
void loescheTiefe();

// Bindet ein Zeichenziel und setzt den Zeichenbereich.
void bindeFbo(unsigned int fbo, int breite, int hoehe);

// Leeres VAO für ein bildfüllendes Dreieck (gl_VertexID im Shader, ohne Puffer).
unsigned int erzeugeVollbildVao();
void loescheVollbildVao(unsigned int& vao);
void zeichneVollbildDreieck(unsigned int vao);

// --- Weiche Teilchen (M5a, Schritt 5) und Eckenschatten (M5b, Schritt 7) -------------
struct TiefenKopie {
    unsigned int fbo = 0;
    unsigned int textur = 0;
    int breite = 0;
    int hoehe = 0;
};
TiefenKopie erzeugeTiefenKopie(int breite, int hoehe);
void loescheTiefenKopie(TiefenKopie& kopie);
// Kopiert die Tiefe von vonFbo in die Kopie und bindet danach wieder vonFbo als Zeichenziel.
// Liefert false, wenn die Grafikkarte einen Fehler meldet (dann ist die Kopie unbrauchbar).
bool kopiereTiefe(unsigned int vonFbo, const TiefenKopie& kopie);

// Misch- und Tiefen-Zustände für Spezialeffekte und Nachbearbeitung.
void weichMischenAn();
void weichMischenAus();
void mischenAusOhneTiefe();
void mischenMultiplikativOhneTiefe();
void mischenAdditivOhneTiefe();
void mischenNormalOhneTiefe();
void mischenNormalMitTiefe();

// Liest das, was gerade im Fenster steht (RGBA, oberste Zeile zuerst).
// Der Aufrufer gibt den Speicher mit free() frei. Nur für sichtbare Fenster gedacht.
unsigned char* leseFenster(int breite, int hoehe);

// Name der Grafikkarte und der OpenGL-Version, wie der Treiber sie meldet.
const char* grafikkartenName();
const char* openglVersion();

} // namespace milly
