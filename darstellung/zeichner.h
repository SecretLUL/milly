// Der Zeichner: bringt die Grundformen (Quader, Zylinder, Keil, abgefaster Quader, Kegel, Kegelstumpf)
// mit Sonnenlicht, Nah- und Fern-Schatten, kurzen Lichtblitzen, Eckenschatten (SSAO),
// Leuchten (Bloom), abgestimmten Farben (Tone Mapping) und Kantenglättung aufs Bild.
// Alle Teile derselben Form gehen in EINEM Rutsch an die Grafikkarte (Instancing).
#pragma once

#include "darstellung/gl_extra.h"
#include "darstellung/zeichner_typen.h"

#include <raylib.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace milly {

struct ZeichnerEinstellung {
    int breite = 1280;
    int hoehe = 720;
    int kantenglaettung = 4;       // MSAA-Stufe (1 = aus, 2, 4)
    int schattenAufloesung = 2048; // Nah-Schattenkarte (1024, 2048, 4096)
    bool fernSchatten = true;      // zweite Schattenkarte für die Ferne (M5b)
    bool bildeffekte = true;       // Leuchten (Bloom) und kurze Lichtblitze (M5b)
    bool eckenschatten = true;     // Eckenschatten / SSAO (M5b)
    int bildGroesseProzent = 100;  // 3D-Auflösung in Prozent (50..100, HUD bleibt immer scharf)
    float helligkeit = 1.0f;       // Bild-Helligkeit (0.5..1.5; M5d, Schritt 15.3)
    std::string shaderOrdner = "assets/shader";
};

// Auftrag für eine echte GPU-gerenderte Skin-Vorschau-Kachel (szene.fs + Tone Mapping).
struct SkinVorschauWunsch {
    std::string id;                           // "" = Standard (ungetarnter Waffenstahl), sonst Attachment-ID
    unsigned int farbe = 0x2B2F36u;           // Basisfarbe 0xRRGGBB
    InstanzArt art = InstanzArt::WaffenStahl; // echtes Shader-Material / Tarnmuster
    bool animiert = false;                    // true bei animierten/reaktiven Skins (läuft live mit skinZeit/Hitze/Stufe)
    // Spieler-Profil (30.11.2026): breites Banner (512x128, flach von vorn) statt Katalog-Kachel. Die id trägt dann
    // die Vorsilbe "banner:" (siehe profilBannerSchluessel), damit Kachel und Banner desselben Musters nebeneinander leben.
    bool banner = false;
};

class Zeichner {
public:
    bool starte(const ZeichnerEinstellung& einstellung, std::string* fehler);
    // Übernimmt geänderte Grafik-Einstellungen im laufenden Spiel (baut nur nötige Puffer neu).
    bool aktualisiere(const ZeichnerEinstellung& einstellung, std::string* fehler);
    void beende();

    // Rendert echte GPU-Vorschau-Texturen (256x144 sRGB) direkt mit szene.fs + Tone Mapping.
    // Statische Skins werden gecacht; animierte/reaktive Skins laufen live, solange sie angefordert werden.
    void aktualisiereSkinVorschauen(const std::vector<SkinVorschauWunsch>& wuensche, float skinZeit,
                                    float skinHitze, float skinStufe);
    const std::unordered_map<std::string, unsigned int>& skinVorschauTexturen() const { return skinVorschauIds_; }

    // Zeichnet die 3D-Szene samt Schatten, Eckenschatten, weichen Teilchen, Waffe und Nachbearbeitung.
    // Danach darf mit raylib-Befehlen Text (HUD) in voller Auflösung darübergelegt werden, bis beendeBild() kommt.
    void beginneBild(const KameraDaten& kamera, const std::vector<Instanz>& instanzen, Vec3 schattenMitte,
                     float schattenRadius, const std::vector<Instanz>* nah = nullptr, float nahSichtfeldGrad = 50.0f,
                     const BildEffekte* effekte = nullptr, const std::vector<WeichesTeilchen>* weich = nullptr,
                     const Stimmung* stimmung = nullptr);
    void beendeBild();

    // Bringt das fertige Bild ins Fenster.
    void zeigeImFenster();

    // Liest das fertige Bild aus (für Screenshots). Der Aufrufer gibt es mit UnloadImage frei.
    Image leseBild() const;

    int breite() const { return einstellung_.breite; }
    int hoehe() const { return einstellung_.hoehe; }
    int breite3d() const { return breite3d_; }
    int hoehe3d() const { return hoehe3d_; }
    int kantenglaettung() const { return msaa_.proben; }
    int schattenAufloesung() const { return einstellung_.schattenAufloesung; }
    bool fernSchatten() const { return einstellung_.fernSchatten; }
    bool bildeffekte() const { return einstellung_.bildeffekte; }
    bool eckenschatten() const { return einstellung_.eckenschatten; }
    int bildGroesseProzent() const { return einstellung_.bildGroesseProzent; }
    int letzteInstanzen() const { return letzteInstanzen_; }
    int letzteWeiche() const { return letzteWeiche_; }
    int letzteLichter() const { return letzteLichter_; }
    bool weichOk() const { return weichOk_; }

private:
    struct GpuInstanz {
        float lage[16];
        float farbe[4];
    };

    bool erzeugeBildPuffer(std::string* fehler);
    void loescheBildPuffer();
    bool erzeugeSchattenPuffer(std::string* fehler);
    void loescheSchattenPuffer();

    void ladeInstanzen(const std::vector<Instanz>& instanzen, int ohneSchatten);
    void zeichneInstanzen(bool nurSchatten);
    void zeichneWeich(const std::vector<WeichesTeilchen>& weich, const KameraDaten& kamera, const Matrix& sichtProjektion,
                      bool waermebild);
    void zeichneKegel(const BildEffekte& effekte, const KameraDaten& kamera, const Matrix& sichtProjektion);
    void berechneUndWendeSsaoAn(const KameraDaten& kamera, const Matrix& sichtProjektion);
    void berechneBloom();
    void fuehreNachbearbeitungAus(bool waermebild);
    void ladePunktLichter(const BildEffekte* effekte, bool erlaubt);
    void ladeGegnerLampen(const BildEffekte* effekte, bool erlaubt);
    void zeichneHimmel(const Matrix& sichtProjektion, const Stimmung& s);

    ZeichnerEinstellung einstellung_;
    int breite3d_ = 1280;
    int hoehe3d_ = 720;

    MsaaZiel msaa_;
    FarbZiel hdrBild_;
    RenderTexture2D fertig_{}; // finales sRGB-Bild in voller Auflösung (Quelle für Fenster und Screenshot)

    // Zwei Schatten-Kaskaden: [0] Nah (scharf), [1] Fern (ganze Map).
    unsigned int schattenFbo_[2] = {0, 0};
    unsigned int schattenTiefe_[2] = {0, 0};
    int schattenGroesse_[2] = {0, 0};

    // Eckenschatten (SSAO) in halber 3D-Auflösung und Bloom-Pyramide (4 Stufen).
    static constexpr int BLOOM_STUFEN = 4;
    FarbZiel ssaoRoh_;
    FarbZiel ssaoWeich_;
    FarbZiel bloom_[BLOOM_STUFEN];
    unsigned int vollbildVao_ = 0;

    Shader szene_{};
    Shader tiefe_{};
    Shader ssao_{};
    Shader ssaoWeichShader_{};
    Shader ssaoAnwenden_{};
    Shader bloomRunter_{};
    Shader bloomHoch_{};
    Shader nachbearbeitung_{};
    Shader himmel_{};

    Mesh formen_[FORM_ANZAHL]{};
    unsigned int instanzPuffer_[FORM_ANZAHL] = {};
    int instanzPlatz_[FORM_ANZAHL] = {};
    std::vector<GpuInstanz> gruppen_[FORM_ANZAHL];
    int schattenAnzahl_[FORM_ANZAHL] = {};
    int gesamtAnzahl_[FORM_ANZAHL] = {};
    int letzteInstanzen_ = 0;
    int letzteLichter_ = 0;

    int ortSichtProjektion_ = -1, ortLichtRichtung_ = -1, ortLichtFarbe_ = -1, ortHimmel_ = -1, ortBoden_ = -1;
    int ortAuge_ = -1, ortNebelFarbe_ = -1, ortNebelDichte_ = -1;
    int ortLichtVP_ = -1, ortSchattenKarte_ = -1, ortSchattenTexel_ = -1, ortSchattenWeltTexel_ = -1;
    int ortLichtVPFern_ = -1, ortSchattenKarteFern_ = -1, ortSchattenTexelFern_ = -1, ortSchattenWeltTexelFern_ = -1;
    int ortFernSchattenAn_ = -1;
    int ortTiefeLichtVP_ = -1;
    int ortWaermebild_ = -1, ortLampeOrt_ = -1, ortLampeRichtung_ = -1, ortLampeStaerke_ = -1;
    int ortLichterAnzahl_ = -1, ortLichtOrtRadius_ = -1, ortLichtFarbePunkt_ = -1;
    int ortGegnerLampenAnzahl_ = -1, ortGegnerLampeOrtWeite_ = -1, ortGegnerLampeRichtStaerke_ = -1, ortGegnerLampeFarbe_ = -1;
    int ortWaffenInvers_ = -1, ortWaffenMusterAn_ = -1;
    int ortSkinZeit_ = -1, ortSkinHitze_ = -1, ortSkinStufe_ = -1, ortSkinZielen_ = -1;

    // Uniforms für SSAO, Bloom und Nachbearbeitung.
    int ortSsaoTiefe_ = -1, ortSsaoVP_ = -1, ortSsaoInvVP_ = -1, ortSsaoAuge_ = -1, ortSsaoTexel_ = -1;
    int ortSsaoWeichKarte_ = -1, ortSsaoWeichTiefe_ = -1, ortSsaoWeichTexel_ = -1;
    int ortSsaoAnwendenKarte_ = -1;
    int ortBloomRunterQuelle_ = -1, ortBloomRunterTexel_ = -1, ortBloomRunterErstes_ = -1;
    int ortBloomHochQuelle_ = -1, ortBloomHochTexel_ = -1;
    int ortNachHdr_ = -1, ortNachBloom_ = -1, ortNachBloomStaerke_ = -1, ortNachTonemapping_ = -1, ortNachHelligkeit_ = -1;
    int ortHimmelInvVP_ = -1, ortHimmelLicht_ = -1, ortHimmelHorizont_ = -1, ortHimmelZenit_ = -1;
    int ortHimmelSonne_ = -1, ortHimmelWolke_ = -1, ortHimmelWolkeSchatten_ = -1, ortHimmelDeckung_ = -1, ortHimmelSonneStaerke_ = -1;

    // Weiche Teilchen (M5a, Schritt 5).
    Shader weich_{};
    Mesh wuerfelWeich_{};
    unsigned int weichPuffer_ = 0;
    int weichPlatz_ = 0;
    int letzteWeiche_ = 0;
    bool weichOk_ = true;
    TiefenKopie tiefeKopie_;
    std::vector<WeichesTeilchen> weichSortiert_;
    std::vector<std::pair<float, int>> weichReihenfolge_;
    int ortWSichtProjektion_ = -1, ortWInvers_ = -1, ortWAuge_ = -1, ortWTiefe_ = -1, ortWBild_ = -1;
    int ortWLicht_ = -1, ortWLichtFarbe_ = -1, ortWHimmel_ = -1, ortWBoden_ = -1, ortWNebel_ = -1, ortWNebelDichte_ = -1;
    int ortWWaermebild_ = -1;

    // Volumetrische Taschenlampen-Kegel im Stromausfall (1 instanzierter Draw-Call).
    Shader kegel_{};
    Mesh kegelMesh_{};
    unsigned int kegelPuffer_ = 0;
    int kegelPlatz_ = 0;
    int ortKSichtProjektion_ = -1, ortKInvers_ = -1, ortKAuge_ = -1, ortKTiefe_ = -1, ortKBild_ = -1;

    // Echte GPU-gerenderte Skin-Vorschau-Texturen für den Werkbank-Katalog.
    struct SkinVorschauZiel {
        FarbZiel srgb;
        unsigned int farbe = 0;
        InstanzArt art = InstanzArt::WaffenStahl;
        float helligkeit = -1.0f;
    };
    FarbZiel skinVorschauHdr_;
    FarbZiel skinBannerHdr_; // HDR-Zwischenziel für Profil-Banner (512x128)
    std::unordered_map<std::string, SkinVorschauZiel> skinVorschauen_;
    std::unordered_map<std::string, unsigned int> skinVorschauIds_;
};

} // namespace milly
