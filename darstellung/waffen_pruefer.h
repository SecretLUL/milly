// Automatischer 3D-Geometrie-Prüfer für Waffenmodelle (Waffen-Bau-Pipeline, Baustein 1).
// Prüft mathematisch ohne Grafik/Fenster:
//   1. Zusammenhang aller Bauteile (0 schwebende Inseln; Ausnahmen explizit per TEIL_DARF_SCHWEBEN)
//   2. Z-Fighting (koplanare überlappende Außenflächen, unterschieden nach kritisch vs. gleiches Material)
//   3. Skin-Abdeckung & vergessene Akzentteile (z. B. Serien-Energie / Dunkle Materie)
//   4. Alle passenden Attachments sowie bewegliche Haltungen (Verschluss, Nachladen, Pumpen, Zweibein, ADS)
#pragma once

#include "darstellung/waffenmodell.h"
#include "kern/werte.h"

#include <string>
#include <vector>

namespace milly {

struct GeometriePruefOptionen {
    float kontaktToleranz = 0.0015f;      // Meter: bis 1,5 mm OBB-Abstand gilt als verbunden
    float zFightEbenenAbstand = 0.00012f; // Meter: koplanare Außenflächen unter 0,12 mm (echtes Depth-Buffer-Flackern)
    float zFightMinFlaeche = 4.0e-6f;     // m^2: mindestens 4 mm^2 Überlappung
    float zFightMinKante = 0.0012f;       // Meter: mindestens 1,2 mm in beiden Richtungen
};

struct SchwebendeInsel {
    int teileAnzahl = 0;
    int erstesTeil = -1;
    Vec3 mitte{};
    Vec3 groesse{};
    float minAbstandMm = 0.0f;
    unsigned int farbe = 0;
    InstanzArt art = InstanzArt::Normal;
};

struct ZFightFund {
    int teilA = -1;
    int teilB = -1;
    Vec3 ort{};
    Vec3 normale{};
    float ebenenAbstandMm = 0.0f;
    float flaecheMm2 = 0.0f;
    unsigned int farbeA = 0;
    unsigned int farbeB = 0;
    InstanzArt artA = InstanzArt::Normal;
    InstanzArt artB = InstanzArt::Normal;
    bool kritisch = false; // unterschiedliche Farbe oder anderes Material -> sichtbares Flackern
};

struct SkinPruefBefund {
    std::string skinKennung;
    float abdeckungProzent = 0.0f;
    int getarnteTeile = 0;
    int gesamtTeile = 0;
    std::vector<int> vergesseneAkzentTeile; // Farbe änderte sich durch Skin, aber InstanzArt != Skin!
};

struct GeometrieBefund {
    int teileGesamt = 0;
    int teileGeprueft = 0;
    int teileSchwebendMarkiert = 0;
    int ungueltigeMatrizen = 0;
    Vec3 aabbMin{};
    Vec3 aabbMax{};
    std::vector<SchwebendeInsel> inseln;
    std::vector<ZFightFund> zFightsKritisch;
    std::vector<ZFightFund> zFightsGleich;

    bool sauber() const {
        return teileGeprueft > 0 && ungueltigeMatrizen == 0 && inseln.empty() && zFightsKritisch.empty();
    }
};

struct EinzelfallBefund {
    std::string beschreibung;
    GeometrieBefund geometrie;
};

struct WaffenKomplettBefund {
    WaffenKlasse klasse = WaffenKlasse::Sturmgewehr;
    std::string kennung;
    GeometrieBefund basis;
    std::vector<EinzelfallBefund> attachmentFehler;
    std::vector<EinzelfallBefund> haltungsFehler;
    std::vector<SkinPruefBefund> skins;
    int gepruefteAttachments = 0;
    int gepruefteHaltungen = 0;
    int gesamtZFightsKritisch = 0;
    int gesamtZFightsGleich = 0;

    bool sauber() const;
};

// Prüft ein einzelnes gebautes WaffenModell (Zusammenhang, Matrizen, Z-Fighting).
GeometrieBefund pruefeWaffenModell(const WaffenModell& modell, const GeometriePruefOptionen& opt = {});

// Prüft Skin-Abdeckung & vergessene Akzentteile für ein einzelnes Kosmetik-Attachment.
SkinPruefBefund pruefeWaffenSkin(const Werte& werte, WaffenKlasse klasse, const AttachmentWerte& skin);

// Komplette Prüfung einer Waffe: Basis + alle passenden Attachments + Vollausbau + bewegliche Haltungen + Skins.
WaffenKomplettBefund pruefeWaffeKomplett(const Werte& werte, WaffenKlasse klasse, const GeometriePruefOptionen& opt = {});

// Grundgerüst 29.11.2026: Sonderwaffe (z. B. „minigun“) prüfen: Basis + ein paar Lauf-Drehungen, keine Attachments/Skins.
WaffenKomplettBefund pruefeSonderwaffeKomplett(Sonderwaffe waffe, const GeometriePruefOptionen& opt = {});

// Formatiert einen kompakten, menschenlesbaren Bericht für eine Waffe.
std::string formatiereWaffenPruefBericht(const WaffenKomplettBefund& befund);

} // namespace milly
