// Gemeinsamer Waffen-Bauer & Hilfsfunktionen für alle 16 Waffen unter darstellung/waffen/.
// Enthält relatives „LEGO-Andocken“ (TeilBox + darueber/darunter/davor/dahinter/linksAn/rechtsAn),
// Geometrie-Helfer (bogen, kegel*, kegelstumpf*) sowie explizite Hinweise für den 3D-Geometrie-Prüfer.
#pragma once

#include "darstellung/arm_farben.h"
#include "darstellung/farbe.h"
#include "darstellung/waffenmodell.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

// Gemeinsame Material-Farbpalette für Waffenmodelle.
inline constexpr unsigned int STAHL = 0x2F3338, DUNKEL = 0x1E2024, POLYMER = 0x363A40, GUMMI = 0x191B1E;
// Hände und Ärmel: feste „Marken“ (= Standard-Skin). Die Ich-Ansicht tauscht sie erst beim Zeichnen gegen die
// Farben des Charakter-Skins (darstellung/arm_farben.h) – Tarnmuster und Prüfer sehen immer nur diese Werte.
inline constexpr unsigned int HANDSCHUH = ARM_STANDARD.handschuh, KNOECHEL = ARM_STANDARD.knoechel,
                              AERMEL = ARM_STANDARD.aermel, MANSCHETTE = ARM_STANDARD.manschette;
inline constexpr unsigned int GLAS = 0x1E3A4A;
inline constexpr unsigned int VERSCHLUSS = 0x8A9098; // blanker Maschinenstahl (Verschluss, Patronenlager)
inline constexpr unsigned int STIFT = 0x6F757E;      // blanke Schrauben, Stifte, Klemmen
inline constexpr unsigned int BRONZE = 0x826842, SCHWARZ = 0x0C0D0F, GELB = 0xD9A441;

// Standard-Überlappung (1 mm) beim LEGO-Andocken, damit garantiert keine Luftspalte entstehen.
inline constexpr float ANDOCK_UEBERLAPP = 0.001f;

// dunkler(...) steht in darstellung/farbe.h (für getarnte Grundfarben immer Bauer::ton(...) benutzen).

// Bringt einen Punkt des Sturmgewehrs (vonM4) an einen Ort einer anderen Waffe (nach),
// mit Größe und Drehung um diesen Punkt.
inline Mat4 versetze(Vec3 vonM4, Vec3 nach, float groesse = 1.0f, const Mat4& drehung = Mat4{}) {
    return verschiebung(nach) * drehung * skalierung({groesse, groesse, groesse}) * verschiebung(-vonM4);
}

// Anbaupunkte des Sturmgewehrs: Dort sitzen die gemeinsamen Teile.
inline constexpr Vec3 M4_OPTIK{0.0f, 0.049f, -0.01f};     // Oberkante der Schiene, Mitte der Optik
inline constexpr Vec3 M4_UNTERLAUF{0.0f, -0.024f, 0.24f}; // Unterseite des Handschutzes
inline constexpr Vec3 M4_SEITE{-0.038f, 0.012f, 0.30f};   // Seitenschiene links
inline constexpr Vec3 M4_SCHAFT{0.0f, -0.004f, -0.12f};   // hinteres Ende des Gehäuses
inline constexpr Vec3 M4_GRIFF{0.0f, -0.078f, -0.075f};   // Pistolengriff
inline constexpr Vec3 M4_ABZUG{0.0f, -0.050f, -0.022f};   // Abzug
inline constexpr Vec3 M4_MAGAZIN{0.0f, -0.060f, 0.040f};  // Magazinschacht
inline constexpr Vec3 M4_MARKE{-0.0245f, 0.014f, 0.070f}; // Marke links am Gehäuse
inline constexpr Vec3 M4_ANHAENGER{-0.026f, -0.030f, -0.095f};

// Was die Waffen-Bauer gemeinsam aus den angebauten Attachments lesen.
struct Teile {
    const AttachmentWerte* slot[SLOT_ANZAHL] = {};
    const std::string& form(Slot s) const {
        static const std::string LEER;
        const AttachmentWerte* a = slot[static_cast<int>(s)];
        return a ? a->modell : LEER;
    }
    unsigned int farbeVon(Slot s, unsigned int standard) const {
        const AttachmentWerte* a = slot[static_cast<int>(s)];
        return (a && a->hatFarbe) ? a->farbe : standard;
    }
    bool hat(Slot s) const { return slot[static_cast<int>(s)] != nullptr; }
    TarnMuster muster() const {
        const AttachmentWerte* a = slot[static_cast<int>(Slot::Kosmetik)];
        return a ? a->muster : TarnMuster::Keins;
    }
};

// Achsenparallele Hüllbox im aktuellen Bauer-Raum (vor `basis`).
// Jedes gebaute Teil liefert seine TeilBox zurück, sodass Folgeteile per LEGO-Andocken direkt anknüpfen.
struct TeilBox {
    Vec3 min{0.0f, 0.0f, 0.0f};
    Vec3 max{0.0f, 0.0f, 0.0f};

    Vec3 mitte() const { return (min + max) * 0.5f; }
    Vec3 groesse() const { return max - min; }
    float links() const { return min.x; }
    float rechts() const { return max.x; }
    float unten() const { return min.y; }
    float oben() const { return max.y; }
    float hinten() const { return min.z; }
    float vorn() const { return max.z; }
    float breite() const { return max.x - min.x; }
    float hoehe() const { return max.y - min.y; }
    float laenge() const { return max.z - min.z; }

    TeilBox vereint(const TeilBox& o) const {
        return {
            {std::min(min.x, o.min.x), std::min(min.y, o.min.y), std::min(min.z, o.min.z)},
            {std::max(max.x, o.max.x), std::max(max.y, o.max.y), std::max(max.z, o.max.z)},
        };
    }
};

// Berechnet die lokale AABB der Einheitsform [-0.5 .. +0.5]^3 nach der Matrix `lage`.
TeilBox berechneTeilBox(const Mat4& lage);

// Baut Teile in das Modell. `basis` versetzt alles, was danach kommt: So sitzen
// Teile, die für das Sturmgewehr gezeichnet sind, an den Anbaupunkten der anderen Waffen (M4).
struct Bauer {
    WaffenModell& modell;
    Mat4 basis{};
    bool eins = true; // basis ist die Einheitsmatrix (Sturmgewehr): dann genau wie vor M4 rechnen
    // Tarnmuster (M4b): Teile in diesen Farben (inkl. über ton() abgedunkelter Akzenttöne) bekommen das Muster.
    InstanzArt tarnArt = InstanzArt::Normal;
    unsigned int tarnFarbe[16] = {};
    int tarnFarbenAnzahl = 0;
    // Letzte gebaute Box (im aktuellen lokalen Raum) & aktiver Prüfer-Hinweis.
    TeilBox letzteBox{};
    std::uint8_t aktiverHinweis = TEIL_STANDARD;
    // Eigene Grundfarben einer Waffe, mit denen ein abgedunkelter Skin-Akzentton nicht zusammenfallen darf
    // (z. B. die RPG mit ihrer eigenen Palette). nullptr = die gemeinsame Palette oben.
    const unsigned int* eigenePalette = nullptr;
    int eigenePaletteAnzahl = 0;

    // RAII-Bereich für explizite Prüfer-Hinweise (z. B. absichtlich schwebende Teile beim Nachladen).
    struct HinweisScope {
        Bauer& b;
        std::uint8_t alt;
        HinweisScope(Bauer& bauer, std::uint8_t flag) : b(bauer), alt(bauer.aktiverHinweis) {
            b.aktiverHinweis = static_cast<std::uint8_t>(alt | flag);
        }
        ~HinweisScope() { b.aktiverHinweis = alt; }
        HinweisScope(const HinweisScope&) = delete;
        HinweisScope& operator=(const HinweisScope&) = delete;
    };

    HinweisScope schwebend() { return HinweisScope{*this, TEIL_DARF_SCHWEBEN}; }
    HinweisScope mitHinweis(std::uint8_t flag) { return HinweisScope{*this, flag}; }

    bool istGetarnt() const { return tarnArt != InstanzArt::Normal; }
    bool istTarnFarbe(unsigned int farbe) const {
        for (int i = 0; i < tarnFarbenAnzahl; ++i) {
            if (tarnFarbe[i] == farbe) return true;
        }
        return false;
    }

    // Dunkelt eine Farbe ab. Ist die Ausgangsfarbe selbst getarnt, bleibt der Akzentton ebenfalls
    // getarnt (sonst blieben z. B. Zuführdeckel, Schaftstreben, Griff-Felder oder Griffringe bei
    // „Serien-Energie“ flach in der Basis-Akzentfarbe statt reaktiv mitzuglühen).
    unsigned int ton(unsigned int farbe, float faktor) {
        const unsigned int aus = dunkler(farbe, faktor);
        if (tarnArt == InstanzArt::Normal || !istTarnFarbe(farbe)) return aus;
        // Erweiterte Shader-Skins (ab 21) ignorieren fragFarbe; tarnFarbe[1] vermeidet jede Farb-Kollision.
        if (static_cast<int>(tarnArt) >= 21) return tarnFarbe[1];
        const bool kollision =
            eigenePalette ? std::find(eigenePalette, eigenePalette + eigenePaletteAnzahl, aus) != eigenePalette + eigenePaletteAnzahl
                          : (aus == STAHL || aus == DUNKEL || aus == POLYMER || aus == GUMMI || aus == SCHWARZ ||
                             aus == HANDSCHUH || aus == KNOECHEL || aus == AERMEL || aus == MANSCHETTE ||
                             aus == VERSCHLUSS || aus == STIFT);
        if (kollision) return tarnFarbe[1];
        if (!istTarnFarbe(aus) && tarnFarbenAnzahl < 16) tarnFarbe[tarnFarbenAnzahl++] = aus;
        return aus;
    }

    TeilBox teil(Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{},
                 InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Quader) {
        const Mat4 lage = verschiebung(mitte) * drehung * skalierung(groesse);
        const bool tarnbar =
            art == InstanzArt::Normal || art == InstanzArt::WaffenStahl || art == InstanzArt::WaffenPolymer;
        if (tarnbar && tarnArt != InstanzArt::Normal && istTarnFarbe(farbe)) {
            art = tarnArt;
        }
        modell.quader.push_back({eins ? lage : basis * lage, farbe, art, form, aktiverHinweis});
        letzteBox = berechneTeilBox(lage);
        return letzteBox;
    }

    TeilBox stahl(Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{}, Form form = Form::Fase) {
        return teil(mitte, groesse, farbe, drehung, InstanzArt::WaffenStahl, form);
    }
    TeilBox polymer(Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{}, Form form = Form::Fase) {
        return teil(mitte, groesse, farbe, drehung, InstanzArt::WaffenPolymer, form);
    }
    TeilBox blank(Vec3 mitte, Vec3 groesse, unsigned int farbe = VERSCHLUSS, const Mat4& drehung = Mat4{},
                  Form form = Form::Fase) {
        return teil(mitte, groesse, farbe, drehung, InstanzArt::WaffenBlank, form);
    }
    TeilBox keil(Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{},
                 InstanzArt art = InstanzArt::WaffenStahl) {
        return teil(mitte, groesse, farbe, drehung, art, Form::Keil);
    }

    // Runder Zylinder entlang der Z-Achse (Läufe, Schalldämpfer, Zielfernrohre, Taschenlampen).
    TeilBox zylinderZ(Vec3 mitte, float durchmesser, float laenge, unsigned int farbe,
                      InstanzArt art = InstanzArt::WaffenStahl) {
        return teil(mitte, {durchmesser, laenge, durchmesser}, farbe, drehungX(0.5f * PI), art, Form::Zylinder);
    }
    // Runder Zylinder entlang der X-Achse (Trommelmagazine, Verstelltürme, Stifte).
    TeilBox zylinderX(Vec3 mitte, float durchmesser, float laenge, unsigned int farbe,
                      InstanzArt art = InstanzArt::WaffenStahl) {
        return teil(mitte, {durchmesser, laenge, durchmesser}, farbe, drehungZ(0.5f * PI), art, Form::Zylinder);
    }
    // Runder Zylinder entlang der Y-Achse (Höhenverstellung, Vertikalgriff, stehende Patronen).
    TeilBox zylinderY(Vec3 mitte, float durchmesser, float hoehe, unsigned int farbe,
                      InstanzArt art = InstanzArt::WaffenStahl) {
        return teil(mitte, {durchmesser, hoehe, durchmesser}, farbe, Mat4{}, art, Form::Zylinder);
    }

    // Geschlossener Kegel entlang Z / Y / X (Spitze standardmäßig nach +Z / +Y / +X).
    TeilBox kegelZ(Vec3 mitte, float durchmesser, float laenge, unsigned int farbe, bool spitzeNachHinten = false,
                   InstanzArt art = InstanzArt::WaffenStahl) {
        const Mat4 dreh = drehungX(spitzeNachHinten ? -0.5f * PI : 0.5f * PI);
        return teil(mitte, {durchmesser, laenge, durchmesser}, farbe, dreh, art, Form::Kegel);
    }
    TeilBox kegelY(Vec3 mitte, float durchmesser, float hoehe, unsigned int farbe, bool spitzeNachUnten = false,
                   InstanzArt art = InstanzArt::WaffenStahl) {
        const Mat4 dreh = spitzeNachUnten ? drehungX(PI) : Mat4{};
        return teil(mitte, {durchmesser, hoehe, durchmesser}, farbe, dreh, art, Form::Kegel);
    }
    TeilBox kegelX(Vec3 mitte, float durchmesser, float laenge, unsigned int farbe, bool spitzeNachLinks = false,
                   InstanzArt art = InstanzArt::WaffenStahl) {
        const Mat4 dreh = drehungZ(spitzeNachLinks ? 0.5f * PI : -0.5f * PI);
        return teil(mitte, {durchmesser, laenge, durchmesser}, farbe, dreh, art, Form::Kegel);
    }

    // Konischer Übergang / Kegelstumpf mit beliebigen Enddurchmessern (nutzt Form::Kegel / Form::Kegelstumpf).
    TeilBox kegelstumpfZ(Vec3 mitte, float dHinten, float dVorn, float laenge, unsigned int farbe,
                         InstanzArt art = InstanzArt::WaffenStahl);
    TeilBox kegelstumpfY(Vec3 mitte, float dUnten, float dOben, float hoehe, unsigned int farbe,
                         InstanzArt art = InstanzArt::WaffenStahl);
    TeilBox kegelstumpfX(Vec3 mitte, float dLinks, float dRechts, float laenge, unsigned int farbe,
                         InstanzArt art = InstanzArt::WaffenStahl);

    // Rundes Rohr von a nach e (beide mit demselben x), z. B. schräge Schaft-Rohre: Die Enden sitzen genau dort.
    TeilBox rohr(Vec3 a, Vec3 e, float durchmesser, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl) {
        const float dy = e.y - a.y, dz = e.z - a.z;
        const float l = std::sqrt(dy * dy + dz * dz);
        return teil((a + e) * 0.5f, {durchmesser, l, durchmesser}, farbe,
                    drehungX(std::atan2(-dy, dz)) * drehungX(0.5f * PI), art, Form::Zylinder);
    }
    // Flache Strebe von a nach e (beide mit demselben x): breite quer (x), dicke senkrecht zur Strebe.
    TeilBox strebe(Vec3 a, Vec3 e, float breite, float dicke, unsigned int farbe,
                   InstanzArt art = InstanzArt::WaffenStahl) {
        const float dy = e.y - a.y, dz = e.z - a.z;
        return teil((a + e) * 0.5f, {breite, dicke, std::sqrt(dy * dy + dz * dz)}, farbe,
                    drehungX(std::atan2(-dy, dz)), art, Form::Fase);
    }

    // Quadratische Bézier-Kurve in 3D (z. B. gebogene Magazine, Abzugsbügel, Griffbögen, Armbrust-Wurfarme).
    // Verbindet alle Segmente mit 1,5 mm Überlappung und vermeidet koplanares Seiten-Z-Fighting automatisch.
    TeilBox bogen(Vec3 start, Vec3 kontrolle, Vec3 ende, float breite, float dicke, int segmente, unsigned int farbe,
                  InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase);

    // --- LEGO-Andocken (Standard: 1 mm Überlappung gegen Luftspalte) ---
    TeilBox darueber(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                     InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                     float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return teil({m.x + versatz.x, anker.oben() + 0.5f * groesse.y - ueberlapp + versatz.y, m.z + versatz.z},
                    groesse, farbe, Mat4{}, art, form);
    }
    TeilBox aufOberkante(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                         InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                         float ueberlapp = ANDOCK_UEBERLAPP) {
        return darueber(anker, groesse, farbe, versatz, art, form, ueberlapp);
    }
    TeilBox darunter(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                     InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                     float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return teil({m.x + versatz.x, anker.unten() - 0.5f * groesse.y + ueberlapp + versatz.y, m.z + versatz.z},
                    groesse, farbe, Mat4{}, art, form);
    }
    TeilBox unterUnterkante(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                            InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                            float ueberlapp = ANDOCK_UEBERLAPP) {
        return darunter(anker, groesse, farbe, versatz, art, form, ueberlapp);
    }
    TeilBox davor(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                  InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                  float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return teil({m.x + versatz.x, m.y + versatz.y, anker.vorn() + 0.5f * groesse.z - ueberlapp + versatz.z},
                    groesse, farbe, Mat4{}, art, form);
    }
    TeilBox dahinter(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                     InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                     float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return teil({m.x + versatz.x, m.y + versatz.y, anker.hinten() - 0.5f * groesse.z + ueberlapp + versatz.z},
                    groesse, farbe, Mat4{}, art, form);
    }
    TeilBox linksAn(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                    InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                    float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return teil({anker.links() - 0.5f * groesse.x + ueberlapp + versatz.x, m.y + versatz.y, m.z + versatz.z},
                    groesse, farbe, Mat4{}, art, form);
    }
    TeilBox rechtsAn(const TeilBox& anker, Vec3 groesse, unsigned int farbe, Vec3 versatz = {},
                     InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase,
                     float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return teil({anker.rechts() + 0.5f * groesse.x - ueberlapp + versatz.x, m.y + versatz.y, m.z + versatz.z},
                    groesse, farbe, Mat4{}, art, form);
    }
    TeilBox rohrDavor(const TeilBox& anker, float durchmesser, float laenge, unsigned int farbe, Vec3 versatz = {},
                      InstanzArt art = InstanzArt::WaffenStahl, float ueberlapp = ANDOCK_UEBERLAPP) {
        const Vec3 m = anker.mitte();
        return zylinderZ({m.x + versatz.x, m.y + versatz.y, anker.vorn() + 0.5f * laenge - ueberlapp + versatz.z},
                         durchmesser, laenge, farbe, art);
    }

    // Die Teile in diesen Farben tragen das Tarnmuster.
    void tarne(unsigned int hell, unsigned int dunkel, TarnMuster muster) {
        tarnFarbe[0] = hell;
        tarnFarbe[1] = dunkel;
        tarnFarbenAnzahl = 2;
        tarnArt = tarnMusterZuInstanzArt(muster);
    }
    TeilBox roh(const Mat4& lage, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl,
                Form form = Form::Quader) {
        modell.quader.push_back({eins ? lage : basis * lage, farbe, art, form, aktiverHinweis});
        letzteBox = berechneTeilBox(lage);
        return letzteBox;
    }
    Vec3 punkt(Vec3 p) const { return eins ? p : transformierePunkt(basis, p); }
    void setze(const Mat4& m) {
        basis = m;
        eins = false;
    }
    void zuruecksetzen() {
        basis = Mat4{};
        eins = true;
    }
};

// Gemeinsame Teile-Helfer (darstellung/waffen/gemeinsam.cpp).
void zeichneSchienenKerben(Bauer& b, float y, float zStart, float zEnde, float breite);
float zeichneMuendung(Bauer& b, const std::string& muendung, float laufEnde);
void zeichneSchaft(Bauer& b, const std::string& schaft, unsigned int kunststoff);
void zeichneGriff(Bauer& b, const std::string& griff, unsigned int kunststoff);
void zeichneAbzug(Bauer& b, const std::string& abzug);
float zeichneOptik(Bauer& b, const std::string& optik);
float zeichneMagazin(Bauer& b, const std::string& magazin, Vec3 versatz);
void zeichneMunitionsMarke(Bauer& b, unsigned int farbe);
Vec3 zeichneUnterlauf(Bauer& b, WaffenModell& modell, const std::string& unterlauf, float zweibeinAnteil,
                      unsigned int kunststoff);
Vec3 zeichneSeitenschiene(Bauer& b, const std::string& seite);
void zeichneAnhaenger(Bauer& b, const std::string& form, unsigned int farbe, float pendel, float kipp);
void zeichneSpielerUnterarm(Bauer& b, Vec3 mitte, const Mat4& drehung, float laenge, float dicke, bool links);
void zeichneHaendeLangwaffe(Bauer& b, Vec3 rechteHand, Vec3 linkeHand);

// Einzelne Waffenmodelle & Slot-Anker (1 Datei pro Waffe unter darstellung/waffen/).
void baueSturmgewehr(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerSturmgewehr(Slot slot);

void baueMp(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerMp(Slot slot);

void baueSchrotflinte(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerSchrotflinte(Slot slot);

void bauePistole(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerPistole(Slot slot);

void baueScharfschuetze(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerScharfschuetze(Slot slot);

void baueLmg(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerLmg(Slot slot);

void baueGranatwerfer(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerGranatwerfer(Slot slot);

void baueDmr(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerDmr(Slot slot);

void baueSturmgewehrLeise(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerSturmgewehrLeise(Slot slot);

void baueDeagle(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerDeagle(Slot slot);

void baueRevolver(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerRevolver(Slot slot);

void baueAa12(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerAa12(Slot slot);

void baueP90(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerP90(Slot slot);

void baueVector(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerVector(Slot slot);

void baueArmbrust(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerArmbrust(Slot slot);

void baueFlammenwerfer(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerFlammenwerfer(Slot slot);

} // namespace milly
