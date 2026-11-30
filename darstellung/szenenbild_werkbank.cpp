// Szenenbild: Werkbank-Bühne (Profile, Werkstatt, Slot-Projektion, Tisch-Loadout, Kamera), Waffenform- und
// Waffen-Prüfbild samt Prüfbank-Sonderwaffe.
#include "darstellung/szenenbild.h"
#include "darstellung/farbe.h"

#include "darstellung/industrie_welt.h"
#include "darstellung/szene_extras.h"
#include "darstellung/szenenbild_intern.h"
#include "darstellung/waffenmodell.h"
#include "kern/figuren.h"
#include "kern/netz.h"
#include "kern/spiel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace szene_intern;

// --- Werkbank ----------------------------------------------------------------

namespace {

// Mittelpunkt der frei schwebenden Waffe direkt unter dem warmen Werkstatt-Decken-Spotlight.
const Vec3 WERKBANK_WAFFE{0.0f, 1.30f, -2.00f};
// Ruheposition der Waffe auf der Gummimatte im abgedunkelten Loadout-Hauptmenü (Fallback ohne Loadout).
const Vec3 WERKBANK_TISCH_ORT{-0.20f, 0.877f, -2.36f};
constexpr float WERKBANK_MATTE_OBEN = 0.832f;  // Oberkante der Gummimatte (identisch zur Menü-Szene)
constexpr float WERKBANK_MODUS_DAUER = 0.32f;  // Sekunden für weiche Bühnen-Übergänge
constexpr float WERKBANK_DETAILS_DAUER = 0.24f; // Sekunden, bis die Waffe für die Details-Spalte zur Seite gerückt ist

struct BuehnenProfil {
    Vec3 auge;
    float gier = PI;
    float neigung = 0.0f;
    float basisSichtfeld = 34.0f;
    float tischAnteil = 0.0f;      // 1 = liegt ruhig auf der Werkbank-Matte (Loadout), 0 = schwebt im Spotlight
    float lichtFaktor = 1.0f;      // Helligkeit der Studio-Lichter (Loadout abgedunkelt)
    float kegelDeckkraft = 0.085f; // Stärke des volumetrischen Spotlight-Kegels
    float waffenDrehOffset = 0.0f; // optionale leichte Schrägstellung im Wechsler
    float waffenKippOffset = 0.0f;
    float skaliereFaktor = 1.0f;
};

BuehnenProfil profilFuer(WerkbankBuehnenModus modus) {
    switch (modus) {
    case WerkbankBuehnenModus::Loadout: {
        // Ansicht 1 („Taktik-Tisch“): Kamera schwenkt leicht nach oben und kippt etwas steiler auf die
        // Tischplatte. Das komplette Loadout bleibt auf der Matte liegen, die Werkstatt dunkelt drumherum ab.
        BuehnenProfil p;
        p.auge = {-0.04f, 1.92f, -0.96f};
        p.gier = PI;
        p.neigung = -0.706f;
        p.basisSichtfeld = 48.0f;
        p.tischAnteil = 1.0f;
        p.lichtFaktor = 0.56f;
        p.kegelDeckkraft = 0.042f;
        p.skaliereFaktor = 1.0f;
        return p;
    }
    case WerkbankBuehnenModus::Wechsler: {
        // Ansicht 2 (Waffen-Wechsler): links ~45 % für Waffen-Karten, rechts ~55 % Spotlight-Bühne;
        // Waffe sitzt im oberen rechten Spotlight (x ~ 0.72, y ~ 0.36) sauber über der Werte-Karte unten rechts.
        BuehnenProfil p;
        p.auge = {0.0f, 1.28f, 0.24f};
        p.gier = PI + 0.255f;
        p.neigung = -0.080f;
        p.basisSichtfeld = 36.0f;
        p.tischAnteil = 0.0f;
        p.lichtFaktor = 1.02f;
        p.kegelDeckkraft = 0.058f;
        p.waffenDrehOffset = -0.10f;
        p.waffenKippOffset = 0.03f;
        p.skaliereFaktor = 0.96f;
        return p;
    }
    case WerkbankBuehnenModus::Skins: {
        // Ansicht 4 (Skins & Anhänger Dock): Waffe horizontal mittig, im oberen ~60 %-Bereich (y ~ 0.345),
        // sodass das untere ~38 %-Katalog-Dock die Waffe niemals verdeckt.
        BuehnenProfil p;
        p.auge = {0.0f, 1.28f, 0.02f};
        p.gier = PI;
        p.neigung = -0.084f;
        p.basisSichtfeld = 33.5f;
        p.tischAnteil = 0.0f;
        p.lichtFaktor = 1.04f;
        p.kegelDeckkraft = 0.048f;
        p.skaliereFaktor = 1.02f;
        return p;
    }
    case WerkbankBuehnenModus::Umbau:
    default: {
        // Ansicht 3 (Taktische Blaupause): volle Schärfe, Waffe exakt horizontal & vertikal zentriert,
        // großzügiger Freiraum oben und unten für Callout-Karten, 45°-Linien, Kopfzeile, Knopfzeile und Waffenwerte-Karte.
        BuehnenProfil p;
        p.auge = {0.0f, 1.30f, 0.0f};
        p.gier = PI;
        p.neigung = 0.0f;
        p.basisSichtfeld = 34.0f;
        p.tischAnteil = 0.0f;
        p.lichtFaktor = 1.0f;
        p.kegelDeckkraft = 0.052f;
        p.skaliereFaktor = 1.0f;
        return p;
    }
    }
}

BuehnenProfil mischeProfil(const BuehnenProfil& a, const BuehnenProfil& b, float t) {
    const float u = sanft(t);
    BuehnenProfil p;
    p.auge = mische(a.auge, b.auge, u);
    p.gier = mische(a.gier, b.gier, u);
    p.neigung = mische(a.neigung, b.neigung, u);
    p.basisSichtfeld = mische(a.basisSichtfeld, b.basisSichtfeld, u);
    p.tischAnteil = mische(a.tischAnteil, b.tischAnteil, u);
    p.lichtFaktor = mische(a.lichtFaktor, b.lichtFaktor, u);
    p.kegelDeckkraft = mische(a.kegelDeckkraft, b.kegelDeckkraft, u);
    p.waffenDrehOffset = mische(a.waffenDrehOffset, b.waffenDrehOffset, u);
    p.waffenKippOffset = mische(a.waffenKippOffset, b.waffenKippOffset, u);
    p.skaliereFaktor = mische(a.skaliereFaktor, b.skaliereFaktor, u);
    return p;
}

BuehnenProfil aktivesBuehnenProfil(const WerkbankAnsicht& ansicht) {
    const BuehnenProfil ziel = profilFuer(ansicht.buehnenModus);
    if (ansicht.modusUebergang >= 0.999f || ansicht.vorherigerModus == ansicht.buehnenModus) return ziel;
    return mischeProfil(profilFuer(ansicht.vorherigerModus), ziel, ansicht.modusUebergang);
}

// Lage der Waffe in der Werkbank: Die Kamera schaut nach -Z, die Mündung zeigt nach rechts.
// Kleine Waffen werden größer gezeigt, damit man die Teile sieht (M4).
// Um welchen Punkt sich die Waffe in der Werkbank dreht und wie groß sie gezeigt wird.
void werkbankMasse(WaffenKlasse klasse, Vec3* drehpunktAus, float* groesseAus) {
    Vec3 drehpunkt{0.0f, -0.03f, 0.13f}; // ungefähr die Mitte der Waffe
    float groesse = 1.04f;
    if (klasse == WaffenKlasse::Mp) {
        drehpunkt = {0.0f, -0.03f, 0.06f};
        groesse = 1.18f;
    } else if (klasse == WaffenKlasse::Schrotflinte) {
        drehpunkt = {0.0f, -0.02f, 0.10f};
        groesse = 0.88f;
    } else if (klasse == WaffenKlasse::Pistole) {
        drehpunkt = {0.0f, -0.04f, 0.06f};
        groesse = 2.25f;
    } else if (klasse == WaffenKlasse::Scharfschuetze) {
        drehpunkt = {0.0f, -0.02f, 0.26f}; // langes Gewehr inkl. Schalldämpfer sauber im Rahmen
        groesse = 0.76f;
    } else if (klasse == WaffenKlasse::Lmg) {
        drehpunkt = {0.0f, -0.03f, 0.14f};
        groesse = 0.88f;
    } else if (klasse == WaffenKlasse::Granatwerfer) {
        drehpunkt = {0.0f, 0.00f, 0.04f};
        groesse = 1.04f;
    } else if (klasse == WaffenKlasse::Dmr) {
        drehpunkt = {0.0f, -0.02f, 0.15f};
        groesse = 0.90f;
    } else if (klasse == WaffenKlasse::SturmgewehrLeise) {
        drehpunkt = {0.0f, -0.02f, 0.12f};
        groesse = 0.96f;
    } else if (klasse == WaffenKlasse::Deagle) {
        drehpunkt = {0.0f, -0.04f, 0.08f};
        groesse = 1.98f;
    } else if (klasse == WaffenKlasse::Revolver) {
        drehpunkt = {0.0f, -0.03f, 0.08f};
        groesse = 2.02f;
    } else if (klasse == WaffenKlasse::Aa12) {
        drehpunkt = {0.0f, -0.02f, 0.12f};
        groesse = 0.90f;
    } else if (klasse == WaffenKlasse::P90) {
        drehpunkt = {0.0f, -0.02f, 0.04f};
        groesse = 1.24f;
    } else if (klasse == WaffenKlasse::Vector) {
        drehpunkt = {0.0f, -0.04f, 0.05f};
        groesse = 1.16f;
    } else if (klasse == WaffenKlasse::Armbrust) {
        drehpunkt = {0.0f, -0.02f, 0.11f};
        groesse = 0.90f;
    } else if (klasse == WaffenKlasse::Rpg) {
        drehpunkt = {0.0f, 0.01f, 0.08f};
        groesse = 0.80f;
    } else if (klasse == WaffenKlasse::Flammenwerfer) {
        drehpunkt = {0.0f, -0.02f, 0.08f};
        groesse = 0.94f;
    }
    *drehpunktAus = drehpunkt;
    *groesseAus = groesse;
}

Mat4 werkbankLageMitProfil(const WerkbankAnsicht& ansicht, WaffenKlasse klasse, const BuehnenProfil& profil) {
    Vec3 drehpunkt;
    float groesse = 1.0f;
    werkbankMasse(klasse, &drehpunkt, &groesse);
    const float frei = 1.0f - std::clamp(profil.tischAnteil, 0.0f, 1.0f);
    const float g = mische(1.0f, groesse * profil.skaliereFaktor, frei);

    Vec3 ort = mische(WERKBANK_TISCH_ORT, WERKBANK_WAFFE, frei);
    float kipp = (ansicht.kippen + profil.waffenKippOffset) * frei;
    const float dreh = 0.5f * PI + mische(0.08f, ansicht.drehung + profil.waffenDrehOffset, frei);
    const float flachZ = -0.5f * PI * (1.0f - frei);

    // Einbau-Bewegung (M5d): Die Waffe sackt kurz ein Stück nach unten und kippt leicht, dann federt sie zurück.
    if (ansicht.einbau > 0.0f && frei > 0.01f) {
        const float e = std::clamp(ansicht.einbau, 0.0f, 1.0f);
        const float ruck = e * e * std::sin(e * 3.14159265f);
        ort.y -= 0.022f * ruck * frei;
        kipp += 0.05f * ruck * frei;
    }

    Mat4 m = verschiebung(ort) * drehungX(kipp) * drehungY(dreh);
    if (std::fabs(flachZ) > 1.0e-5f) m = m * drehungZ(flachZ);
    if (std::fabs(g - 1.0f) > 1.0e-5f) m = m * skalierung({g, g, g});
    return m * verschiebung(drehpunkt * -1.0f);
}

Mat4 werkbankLage(const WerkbankAnsicht& ansicht, WaffenKlasse klasse) {
    return werkbankLageMitProfil(ansicht, klasse, aktivesBuehnenProfil(ansicht));
}

// Gemeinsamer Cache für das aktuelle Werkbank-Waffenmodell (genutzt von baueWerkbankBild & projiziereWerkbankSlots).
const WaffenModell& werkbankModellCache(const Werte& werte, const Bau& bau, WaffenKlasse klasse) {
    static WaffenModell modell;
    static Bau gemerkterBau;
    static WaffenKlasse gemerkteKlasse = WaffenKlasse::Sturmgewehr;
    static std::uint64_t gemerkteWerte = 0;
    static bool gemerkt = false;
    if (!gemerkt || klasse != gemerkteKlasse || werte.pruefsumme != gemerkteWerte || !(bau == gemerkterBau)) {
        WaffenHaltung haltung;
        haltung.haende = false;
        baueWaffenModell(teileVon(werte, bau, klasse), haltung, modell, klasse);
        gemerkt = true;
        gemerkterBau = bau;
        gemerkteKlasse = klasse;
        gemerkteWerte = werte.pruefsumme;
    }
    return modell;
}

// Baut die 3D-Werkstatt-Kulisse (dunkle taktische Rückwand, Stahl-/Holz-Werkbank, Deckenlampe)
// und richtet das Studio-Licht-Rig (warmes Decken-Spotlight, kühles Kanten-/Rim-Licht, Fülllicht,
// volumetrischer Lichtkegel) exakt passend zum aktuellen Bühnen-Profil ein.
void fuegeWerkstattMitProfilHinzu(Szenenbild& bild, const BuehnenProfil& profil) {
    const float lf = std::clamp(profil.lichtFaktor, 0.25f, 1.35f);

    // --- 1. Dunkle, edle Werkstatt-Wände & Boden (Anthrazit / Gunmetal statt hellem Grau) -------------
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 1.6f, -3.50f}) * skalierung({14.0f, 8.0f, 0.20f}), 0x1E232B,
                                     InstanzArt::Beton)); // dunkle Beton-Rückwand
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, -0.05f, -1.50f}) * skalierung({14.0f, 0.10f, 6.0f}), 0x181C22,
                                     InstanzArt::Beton)); // dunkler Werkstattboden
    bild.welt.push_back(macheInstanz(verschiebung({-3.6f, 1.6f, -1.50f}) * skalierung({0.20f, 8.0f, 6.0f}), 0x1A1F27,
                                     InstanzArt::Beton)); // dunkle Seitenwand links
    // Architektonische Stahl-Wandpfeiler an der Rückwand für subtile Tiefe (wie in den Ziel-Mockups)
    for (const float px : {-2.25f, -1.72f, 1.72f, 2.25f}) {
        bild.welt.push_back(macheInstanz(verschiebung({px, 1.6f, -3.37f}) * skalierung({0.11f, 3.6f, 0.08f}), 0x14181F,
                                         InstanzArt::Gitterrost, Form::Fase));
    }
    // Horizontale Sockelleiste & dunkler Kabelkanal hinten
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 0.14f, -3.38f}) * skalierung({8.0f, 0.28f, 0.05f}), 0x14181E,
                                     InstanzArt::Gitterrost));
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 2.38f, -3.38f}) * skalierung({7.5f, 0.06f, 0.06f}), 0x171C24,
                                     InstanzArt::Gitterrost));

    // --- 2. Dunkle taktische Werkzeug-/Lochwand im Stahlrahmen (zentriert, kontrastreich) --------------
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 1.56f, -3.375f}) * skalierung({3.24f, 1.30f, 0.035f}), 0x13171D,
                                     InstanzArt::Gitterrost, Form::Quader)); // dunkler Stahlrahmen
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 1.56f, -3.348f}) * skalierung({3.12f, 1.18f, 0.03f}), 0x242A34,
                                     InstanzArt::Gitterrost, Form::Quader)); // dunkle Gunmetal-Lochwand
    // Dezente vertikale Feld-Trenner auf der Werkzeugwand (ruhige Blaupausen-Struktur ohne Unruhe)
    for (const float tx : {-1.04f, 1.04f}) {
        bild.welt.push_back(macheInstanz(verschiebung({tx, 1.56f, -3.328f}) * skalierung({0.018f, 1.18f, 0.014f}), 0x161B22,
                                         InstanzArt::Gitterrost));
    }
    // Oberes massives dunkles Holz-Regalbrett mit Stahlwinkeln (hoch genug, damit kein Schatten die Wand teilt)
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 2.38f, -3.24f}) * skalierung({3.28f, 0.055f, 0.28f}), 0x3D2D20,
                                     InstanzArt::Holz, Form::Quader));
    for (const float wx : {-1.30f, 1.30f}) {
        bild.welt.push_back(macheInstanz(verschiebung({wx, 2.28f, -3.31f}) * skalierung({0.035f, 0.16f, 0.16f}), 0x161B22,
                                         InstanzArt::Gitterrost, Form::Fase));
    }
    // Gedämpfte Regal-Requisiten oben (sattes Dunkel-Oliv, altes Messing, gedecktes Dunkelrot)
    bild.welt.push_back(macheInstanz(verschiebung({-1.22f, 2.54f, -3.24f}) * skalierung({0.42f, 0.26f, 0.24f}), 0x263022,
                                     InstanzArt::Normal, Form::Fase));
    bild.welt.push_back(macheInstanz(verschiebung({-0.78f, 2.50f, -3.22f}) * skalierung({0.13f, 0.18f, 0.13f}), 0x735622,
                                     InstanzArt::Rost, Form::Zylinder));
    bild.welt.push_back(macheInstanz(verschiebung({-0.54f, 2.52f, -3.24f}) * skalierung({0.26f, 0.22f, 0.22f}), 0x4E1C18,
                                     InstanzArt::Normal, Form::Fase));
    bild.welt.push_back(macheInstanz(verschiebung({1.18f, 2.53f, -3.24f}) * skalierung({0.46f, 0.24f, 0.24f}), 0x20262E,
                                     InstanzArt::Gitterrost, Form::Fase));
    // Werkzeuge links an der Lochwand (außerhalb der zentralen Waffen-Silhouette)
    bild.welt.push_back(macheInstanz(verschiebung({-1.36f, 1.72f, -3.31f}) * drehungZ(0.08f) * skalierung({0.030f, 0.28f, 0.016f}),
                                     0x58606A, InstanzArt::Gitterrost, Form::Fase)); // Schraubenschlüssel
    bild.welt.push_back(macheInstanz(verschiebung({-1.23f, 1.70f, -3.31f}) * skalierung({0.024f, 0.22f, 0.024f}), 0x5A1D18,
                                     InstanzArt::Normal, Form::Zylinder));           // Schraubendreher-Griff
    bild.welt.push_back(macheInstanz(verschiebung({-1.23f, 1.50f, -3.31f}) * skalierung({0.008f, 0.18f, 0.008f}), 0x6E7680,
                                     InstanzArt::Gitterrost, Form::Zylinder));       // Klinge
    bild.welt.push_back(macheInstanz(verschiebung({-1.08f, 1.66f, -3.31f}) * skalierung({0.028f, 0.30f, 0.018f}), 0x3D2D1E,
                                     InstanzArt::Holz, Form::Fase));                 // Hammerstiel
    bild.welt.push_back(macheInstanz(verschiebung({-1.08f, 1.82f, -3.31f}) * skalierung({0.11f, 0.040f, 0.035f}), 0x20252C,
                                     InstanzArt::Gitterrost, Form::Fase));           // Hammerkopf

    // --- 3. Verwitterte Dunkelholz- & Stahl-Werkbank mit Schubladen-Unterbau & Gummimatte --------------
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 0.78f, -2.35f}) * skalierung({3.55f, 0.085f, 1.75f}), 0x3C2C1E,
                                     InstanzArt::Holz, Form::Quader)); // tiefes verwittertes Dunkelholz
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 0.78f, -1.465f}) * skalierung({3.57f, 0.092f, 0.032f}), 0x222830,
                                     InstanzArt::Gitterrost, Form::Fase)); // Stahl-Vorderkante der Werkbank
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 0.828f, -2.18f}) * skalierung({1.62f, 0.012f, 0.74f}), 0x15191F,
                                     InstanzArt::Normal, Form::Quader)); // dunkle taktische Gummimatte
    // Schwerer dunkler Stahl-Unterbau mit Schubladen-Fronten und Metallgriffen (wie Mockups 3 & 4)
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 0.37f, -2.42f}) * skalierung({3.24f, 0.74f, 1.44f}), 0x181D24,
                                     InstanzArt::Gitterrost, Form::Quader));
    for (const float sx : {-1.02f, 0.0f, 1.02f}) {
        for (const float sy : {0.58f, 0.34f}) {
            bild.welt.push_back(macheInstanz(verschiebung({sx, sy, -1.69f}) * skalierung({0.88f, 0.20f, 0.03f}), 0x1F252E,
                                             InstanzArt::Gitterrost, Form::Fase)); // Schubladenfront
            bild.welt.push_back(macheInstanz(verschiebung({sx, sy + 0.025f, -1.665f}) * skalierung({0.26f, 0.022f, 0.024f}),
                                             0x4A535E, InstanzArt::Gitterrost, Form::Fase)); // Schubladengriff
        }
    }
    // Werkbank-Requisiten links außen (Schraubstock wie in Mockup 4, Werkzeugkasten, Munitionskiste, Ölkanne)
    // Schraubstock links vorn an der Tischkante:
    bild.welt.push_back(macheInstanz(verschiebung({-1.36f, 0.875f, -1.72f}) * drehungY(0.18f) * skalierung({0.14f, 0.10f, 0.20f}),
                                     0x222831, InstanzArt::Gitterrost, Form::Fase)); // Schraubstock-Körper
    bild.welt.push_back(macheInstanz(verschiebung({-1.36f, 0.945f, -1.76f}) * drehungY(0.18f) * skalierung({0.15f, 0.06f, 0.04f}),
                                     0x303842, InstanzArt::Gitterrost, Form::Fase)); // feste Backe
    bild.welt.push_back(macheInstanz(verschiebung({-1.34f, 0.945f, -1.66f}) * drehungY(0.18f) * skalierung({0.15f, 0.06f, 0.04f}),
                                     0x303842, InstanzArt::Gitterrost, Form::Fase)); // bewegliche Backe
    bild.welt.push_back(macheInstanz(verschiebung({-1.33f, 0.885f, -1.59f}) * drehungY(0.18f) * drehungZ(0.5f * PI) *
                                         skalierung({0.016f, 0.22f, 0.016f}),
                                     0x5E6874, InstanzArt::Gitterrost, Form::Zylinder)); // Spindel-Knebel
    // Gedämpfter Werkzeugkasten, Munitionskiste & Ölkanne links hinten:
    bild.welt.push_back(macheInstanz(verschiebung({-1.42f, 0.96f, -2.56f}) * drehungY(0.22f) * skalierung({0.46f, 0.28f, 0.26f}),
                                     0x4D1A16, InstanzArt::Normal, Form::Fase)); // dunkler roter Werkzeugkasten
    bild.welt.push_back(macheInstanz(verschiebung({-1.42f, 1.12f, -2.56f}) * drehungY(0.22f) * skalierung({0.18f, 0.03f, 0.03f}),
                                     0x181C22, InstanzArt::Gitterrost, Form::Fase)); // Griff
    bild.welt.push_back(macheInstanz(verschiebung({-1.18f, 0.90f, -2.04f}) * drehungY(-0.32f) * skalierung({0.28f, 0.16f, 0.15f}),
                                     0x242D1F, InstanzArt::Normal, Form::Fase)); // Munitionskiste
    bild.welt.push_back(macheInstanz(verschiebung({-0.98f, 0.89f, -2.50f}) * skalierung({0.09f, 0.15f, 0.09f}), 0x6F5322,
                                     InstanzArt::Rost, Form::Zylinder)); // Ölkanne
    bild.welt.push_back(macheInstanz(verschiebung({-0.88f, 0.848f, -2.14f}) * drehungY(0.52f) * drehungZ(1.5708f) *
                                         skalierung({0.032f, 0.16f, 0.065f}),
                                     0x1A1E24, InstanzArt::Normal, Form::Fase)); // Ersatzmagazin auf der Matte

    // --- 4. Dramatisches Studio-/Werkstatt-Licht-Rig (Key-Spotlight, Kanten-Rim, Fill, Lichtkegel) ----
    // 4a) Punktlichter (mit Glanzlichtern für Waffenstahl, Polymer, Linsen & alle 41 Skins ohne Überbelichtung):
    bild.effekte.lichterAnzahl = 3;
    // [0] Warmes Decken-Hauptlicht (knapper Radius für natürlichen Studio-Vignette-Abfall zu den Rändern)
    bild.effekte.lichter[0].ort = {0.0f, 2.10f, -1.50f};
    bild.effekte.lichter[0].farbe[0] = 1.26f * lf;
    bild.effekte.lichter[0].farbe[1] = 1.04f * lf;
    bild.effekte.lichter[0].farbe[2] = 0.76f * lf;
    bild.effekte.lichter[0].radius = 3.70f;
    // [1] Kühles Kanten-/Rim-Licht seitlich-oben-rechts (nah an der Waffenebene -> scharfe Kontur, kein Fleck auf Rückwand)
    bild.effekte.lichter[1].ort = {1.15f, 1.76f, -2.14f};
    bild.effekte.lichter[1].farbe[0] = 0.36f * lf;
    bild.effekte.lichter[1].farbe[1] = 0.50f * lf;
    bild.effekte.lichter[1].farbe[2] = 0.72f * lf;
    bild.effekte.lichter[1].radius = 3.15f;
    // [2] Sanftes neutral-kühles Aufhell-Licht von vorn-links-unten: hält Griff, Magazin & Unterlauf lesbar
    bild.effekte.lichter[2].ort = {-1.12f, 1.08f, -1.06f};
    bild.effekte.lichter[2].farbe[0] = 0.36f * lf;
    bild.effekte.lichter[2].farbe[1] = 0.42f * lf;
    bild.effekte.lichter[2].farbe[2] = 0.52f * lf;
    bild.effekte.lichter[2].radius = 3.30f;

    // 4b) Gerichtete Spotlights (GegnerLampe) für warmen Lichtkegel auf Rückwand & Tisch:
    bild.effekte.gegnerLampenAnzahl = 2;
    // Warmer Decken-Spot direkt auf die Waffe & Tischmitte
    bild.effekte.gegnerLampen[0].ort = {0.0f, 2.28f, -1.80f};
    bild.effekte.gegnerLampen[0].richtung = normiert({0.0f, -0.86f, -0.51f});
    bild.effekte.gegnerLampen[0].weite = 4.2f;
    bild.effekte.gegnerLampen[0].staerke = 1.80f * lf;
    bild.effekte.gegnerLampen[0].farbe[0] = 1.00f;
    bild.effekte.gegnerLampen[0].farbe[1] = 0.78f;
    bild.effekte.gegnerLampen[0].farbe[2] = 0.48f;
    bild.effekte.gegnerLampen[0].randCos = 0.62f;
    // Weicher Kontrast-Halo direkt auf der dunklen Werkzeugwand hinter der Waffe (klare Silhouette!)
    bild.effekte.gegnerLampen[1].ort = {0.0f, 1.50f, -1.70f};
    bild.effekte.gegnerLampen[1].richtung = {0.0f, 0.0f, -1.0f};
    bild.effekte.gegnerLampen[1].weite = 3.2f;
    bild.effekte.gegnerLampen[1].staerke = 0.95f * lf;
    bild.effekte.gegnerLampen[1].farbe[0] = 0.80f;
    bild.effekte.gegnerLampen[1].farbe[1] = 0.78f;
    bild.effekte.gegnerLampen[1].farbe[2] = 0.82f;
    bild.effekte.gegnerLampen[1].randCos = 0.58f;

    // 4c) Weicher, warmer volumetrischer Lichtkegel unter der Werkstatt-Deckenlampe (wie in den 4 Mockups):
    if (profil.kegelDeckkraft > 0.002f) {
        const float kegelFarbe[3] = {1.00f, 0.74f, 0.38f};
        bild.effekte.lichtKegel[0] = macheLichtKegel({0.0f, 2.30f, -2.02f}, normiert({0.0f, -0.98f, -0.18f}),
                                                     2.35f, 1.48f, kegelFarbe, profil.kegelDeckkraft);
        bild.effekte.lichtKegelAnzahl = 1;
    }
}

// Hängende Industrie-Deckenlampe (wird am Ende ohne Schattenwurf eingefügt, damit ihr Schirm keinen
// diagonalen harten Schatten quer über die dunkle Werkzeugwand hinter der Waffe wirft).
void fuegeWerkstattDeckenlampeHinzu(Szenenbild& bild, const BuehnenProfil& profil) {
    const float lf = std::clamp(profil.lichtFaktor, 0.25f, 1.35f);
    const std::size_t vor = bild.welt.size();
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 2.58f, -2.00f}) * skalierung({0.028f, 0.62f, 0.028f}), 0x1A1E24,
                                     InstanzArt::Normal, Form::Zylinder)); // Pendelstange
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 2.28f, -2.00f}) * skalierung({0.64f, 0.11f, 0.36f}), 0x1B2027,
                                     InstanzArt::Gitterrost, Form::Fase)); // mattschwarzer Lampenschirm
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 2.215f, -2.00f}) * skalierung({0.74f, 0.032f, 0.44f}), 0x262C34,
                                     InstanzArt::Gitterrost, Form::Fase)); // Schirm-Randkragen
    const unsigned int lampenLeuchtFarbe = lf < 0.70f ? 0xD8A866 : 0xFFE2AD;
    bild.welt.push_back(macheInstanz(verschiebung({0.0f, 2.192f, -2.00f}) * skalierung({0.56f, 0.022f, 0.26f}),
                                     lampenLeuchtFarbe, InstanzArt::Leuchtend, Form::Fase));
    bild.effekte.ohneSchatten += static_cast<int>(bild.welt.size() - vor);
}

// Empfohlene Seite (über vs. unter der Waffe) für einen Slot in der Taktischen Blaupause.
bool slotEmpfohlenOben(Slot slot, WaffenKlasse klasse, Vec3 lokalAnker) {
    // Spezialfälle nach Waffen-Geometrie:
    if (klasse == WaffenKlasse::P90 && slot == Slot::Magazin) return true; // Top-Magazin auf dem Rücken der P90
    if (klasse == WaffenKlasse::Armbrust && slot == Slot::Munition) return true; // Bolzen oben auf der Schiene
    if ((klasse == WaffenKlasse::Pistole || klasse == WaffenKlasse::Deagle || klasse == WaffenKlasse::Revolver) &&
        slot == Slot::Seitenschiene) {
        return false; // Unterlauf-Schiene bei Pistolen
    }
    switch (slot) {
    case Slot::Optik:
    case Slot::Lauf:
    case Slot::Seitenschiene:
    case Slot::Muendung:
    case Slot::UmbauKit:
        return true;
    case Slot::Schaft:
    case Slot::Griff:
    case Slot::Abzug:
    case Slot::Magazin:
    case Slot::Unterlauf:
    case Slot::Munition:
        return false;
    case Slot::Kosmetik:
    case Slot::Anhaenger:
        return lokalAnker.y >= 0.0f;
    }
    return lokalAnker.y >= 0.0f;
}

// Exakter lokaler Ankerpunkt eines Slots unter Berücksichtigung angebauter Teile (Lauf-Länge, Mündung, Optik, Laser).
Vec3 lokalerSlotAnkerGenau(Slot slot, const Bau& bau, WaffenKlasse klasse, const WaffenModell& modell) {
    Vec3 a = slotAnker(slot, klasse);
    if (slot == Slot::Muendung && klasse != WaffenKlasse::Rpg && klasse != WaffenKlasse::Armbrust) {
        // Mündungs-Anker folgt automatisch langen/kurzen Läufen und Schalldämpfern/Kompensatoren.
        const bool hatMuendung = !bau.in(Slot::Muendung).empty();
        a = {modell.muendung.x, modell.muendung.y, modell.muendung.z - (hatMuendung ? 0.028f : 0.006f)};
    } else if (slot == Slot::Seitenschiene && modell.hatSeitenschiene) {
        // Anker landet direkt am Gehäuse des angebauten Lasers/Lichts.
        a = {modell.seitenschiene.x, modell.seitenschiene.y, modell.seitenschiene.z - 0.022f};
    } else if (slot == Slot::Optik && !bau.in(Slot::Optik).empty()) {
        // Bei montierter Optik sitzt der Anker sauber auf der Oberkante des Visiers.
        a.y = std::max(a.y, modell.visierHoehe + 0.018f);
    }
    return a;
}

} // namespace

void setzeWerkbankBuehnenModus(WerkbankAnsicht& ansicht, WerkbankBuehnenModus modus, bool sofort) {
    if (sofort) {
        ansicht.buehnenModus = modus;
        ansicht.vorherigerModus = modus;
        ansicht.modusUebergang = 1.0f;
        return;
    }
    if (ansicht.buehnenModus == modus) return;
    ansicht.vorherigerModus = ansicht.buehnenModus;
    ansicht.buehnenModus = modus;
    ansicht.modusUebergang = 0.0f;
}

void aktualisiereWerkbankBuehne(WerkbankAnsicht& ansicht, float sekunden, bool sofort) {
    if (ansicht.modusUebergang < 1.0f) {
        ansicht.modusUebergang =
            std::min(1.0f, ansicht.modusUebergang + std::max(sekunden, 0.0f) / WERKBANK_MODUS_DAUER);
    }
    // Details-Spalte im Umbau: Die Kamera fährt weich zur Seite und wieder zurück.
    const float ziel = ansicht.detailsOffen ? 1.0f : 0.0f;
    if (sofort) {
        ansicht.detailsAnteil = ziel;
    } else if (ansicht.detailsAnteil != ziel) {
        const float schritt = std::max(sekunden, 0.0f) / WERKBANK_DETAILS_DAUER;
        ansicht.detailsAnteil = ziel > ansicht.detailsAnteil ? std::min(ziel, ansicht.detailsAnteil + schritt)
                                                             : std::max(ziel, ansicht.detailsAnteil - schritt);
    }
}

Stimmung werkbankStimmung(WerkbankBuehnenModus modus) {
    // Dunkle, filmische Werkstatt-Studio-Stimmung:
    // Schräges warmes Oberlicht (keine flache Ausleuchtung der Rückwand), dunkle Gunmetal-Umgebung,
    // genug gerichtetes Licht damit Gold/Diamant/Chrom/Glas sauber glänzen ohne Spitzlichter zu übersteuern.
    const float f = (modus == WerkbankBuehnenModus::Loadout) ? 0.48f : 1.0f;
    Stimmung s;
    s.lichtRichtung = normiert({0.26f, -0.88f, -0.39f});
    s.lichtFarbe[0] = 0.62f * f;
    s.lichtFarbe[1] = 0.56f * f;
    s.lichtFarbe[2] = 0.48f * f;
    s.himmelFarbe[0] = 0.115f * f;
    s.himmelFarbe[1] = 0.140f * f;
    s.himmelFarbe[2] = 0.185f * f;
    s.bodenFarbe[0] = 0.052f * f;
    s.bodenFarbe[1] = 0.056f * f;
    s.bodenFarbe[2] = 0.066f * f;
    s.nebelFarbe[0] = 0.020f;
    s.nebelFarbe[1] = 0.025f;
    s.nebelFarbe[2] = 0.034f;
    s.nebelDichte = 0.014f;
    s.himmelShader = false;
    s.sonneStaerke = 0.0f;
    return s;
}

Stimmung werkbankStimmung(const WerkbankAnsicht& ansicht) {
    const Stimmung ziel = werkbankStimmung(ansicht.buehnenModus);
    if (ansicht.modusUebergang >= 0.999f || ansicht.vorherigerModus == ansicht.buehnenModus) return ziel;
    return mischeStimmung(werkbankStimmung(ansicht.vorherigerModus), ziel, sanft(ansicht.modusUebergang));
}

WerkbankProjektion projiziereWerkbankSlots(const Werte& werte, const Bau& bau, const WerkbankAnsicht& ansicht,
                                           WaffenKlasse klasse, float bildBreite, float bildHoehe) {
    WerkbankProjektion aus;
    const float b = std::max(bildBreite, 1.0f);
    const float h = std::max(bildHoehe, 1.0f);
    const float seitenverhaeltnis = b / h;

    aus.kamera = werkbankKamera(ansicht);
    const Mat4 kamLage = kameraLage(aus.kamera);
    const Vec3 kamVorn{kamLage.m[8], kamLage.m[9], kamLage.m[10]};
    const Mat4 lage = werkbankLage(ansicht, klasse);
    const WaffenModell& modell = werkbankModellCache(werte, bau, klasse);

    // 1. Exakte 2D-Ausdehnung (Bounding-Box) aller Quader der aktuellen 3D-Waffe berechnen.
    float minX = 1.0e9f, maxX = -1.0e9f, minY = 1.0e9f, maxY = -1.0e9f;
    bool irgendwas = false;
    for (const WaffenQuader& q : modell.quader) {
        const Mat4 welt = lage * q.lage;
        // 8 Ecken des Einheitsquaders [-0.5 .. +0.5]^3 projizieren
        for (float sx : {-0.5f, 0.5f}) {
            for (float sy : {-0.5f, 0.5f}) {
                for (float sz : {-0.5f, 0.5f}) {
                    const Vec3 ecke = transformierePunkt(welt, {sx, sy, sz});
                    float nx = 0.0f, ny = 0.0f;
                    if (projiziere(aus.kamera, seitenverhaeltnis, ecke, &nx, &ny)) {
                        const float px = nx * b;
                        const float py = ny * h;
                        minX = std::min(minX, px);
                        maxX = std::max(maxX, px);
                        minY = std::min(minY, py);
                        maxY = std::max(maxY, py);
                        irgendwas = true;
                    }
                }
            }
        }
    }
    if (irgendwas) {
        aus.hatWaffenRahmen = true;
        aus.waffeMinX = minX;
        aus.waffeMaxX = maxX;
        aus.waffeMinY = minY;
        aus.waffeMaxY = maxY;
        aus.waffeMitteX = 0.5f * (minX + maxX);
        aus.waffeMitteY = 0.5f * (minY + maxY);
    } else {
        float nx = 0.5f, ny = 0.5f;
        projiziere(aus.kamera, seitenverhaeltnis, ortVon(lage), &nx, &ny);
        aus.waffeMitteX = nx * b;
        aus.waffeMitteY = ny * h;
    }

    // 2. Alle Slots mit lauf-/optik-/laser-genauen 3D-Ankern projizieren.
    const bool starkGekippt = std::fabs(ansicht.kippen) > 0.65f;
    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        const Slot s = static_cast<Slot>(i);
        WerkbankSlotProjektion& eintrag = aus.slots[static_cast<std::size_t>(i)];
        eintrag.slot = s;
        eintrag.verfuegbar = hatSlot(werte, klasse, s);
        eintrag.funktional = (s != Slot::Kosmetik && s != Slot::Anhaenger);

        const Vec3 lokal = lokalerSlotAnkerGenau(s, bau, klasse, modell);
        eintrag.weltOrt = transformierePunkt(lage, lokal);
        eintrag.tiefe = skalar(eintrag.weltOrt - aus.kamera.auge, kamVorn);

        float nx = 0.0f, ny = 0.0f;
        eintrag.sichtbar = projiziere(aus.kamera, seitenverhaeltnis, eintrag.weltOrt, &nx, &ny);
        eintrag.normX = nx;
        eintrag.normY = ny;
        eintrag.bildX = nx * b;
        eintrag.bildY = ny * h;
        eintrag.empfohlenOben = starkGekippt ? (eintrag.bildY < aus.waffeMitteY) : slotEmpfohlenOben(s, klasse, lokal);
    }
    return aus;
}

// Der Raum der Werkbank mit seinem Studio-Licht-Rig (Redesign Schritt 2). Seit M5d steht hier auch das Hauptmenü:
// Es ist derselbe Raum, deshalb kann die Kamera nahtlos vom Loadout-Tisch zur Werkbank fahren.
void fuegeWerkstattHinzu(Szenenbild& bild, WerkbankBuehnenModus modus) {
    fuegeWerkstattMitProfilHinzu(bild, profilFuer(modus));
}

void fuegeWerkstattHinzu(Szenenbild& bild, const WerkbankAnsicht& ansicht) {
    fuegeWerkstattMitProfilHinzu(bild, aktivesBuehnenProfil(ansicht));
}

Mat4 werkbankWaffenLage(const WerkbankAnsicht& ansicht, WaffenKlasse klasse) {
    return werkbankLage(ansicht, klasse);
}

float werkbankTischAnteil(const WerkbankAnsicht& ansicht) {
    return std::clamp(aktivesBuehnenProfil(ansicht).tischAnteil, 0.0f, 1.0f);
}

Mat4 menueWaffenLage(const WerkbankAnsicht& ansicht, WaffenKlasse klasse, float anteil, Vec3 tischOrt, float tischDrehung) {
    Vec3 drehpunkt;
    float groesse = 1.0f;
    werkbankMasse(klasse, &drehpunkt, &groesse);
    const BuehnenProfil profil = aktivesBuehnenProfil(ansicht);
    const float t = std::clamp(anteil, 0.0f, 1.0f);
    const float g = mische(1.0f, groesse * profil.skaliereFaktor, t);
    Vec3 ort = mische(tischOrt, WERKBANK_WAFFE, t);
    float kipp = (ansicht.kippen + profil.waffenKippOffset) * t;
    const float dreh = 0.5f * PI + mische(tischDrehung, ansicht.drehung + profil.waffenDrehOffset, t);
    const float flachZ = -0.5f * PI * (1.0f - t);

    if (ansicht.einbau > 0.0f && t > 0.01f) {
        const float e = std::clamp(ansicht.einbau, 0.0f, 1.0f);
        const float ruck = e * e * std::sin(e * 3.14159265f);
        ort.y -= 0.022f * ruck * t;
        kipp += 0.05f * ruck * t;
    }

    // Auf dem Tisch liegt die Waffe auf ihrer rechten Seite (linke Seite oben), die Mündung nach rechts.
    Mat4 m = verschiebung(ort) * drehungX(kipp) * drehungY(dreh);
    if (std::fabs(flachZ) > 1.0e-5f) m = m * drehungZ(flachZ);
    if (std::fabs(g - 1.0f) > 1.0e-5f) m = m * skalierung({g, g, g});
    return m * verschiebung(drehpunkt * -1.0f);
}

TischLoadoutZahlen fuegeTischLoadoutHinzu(Szenenbild& bild, const Werte& werte, const Loadout& loadout,
                                          const WerkbankAnsicht& ansicht, WaffenKlasse fokusWaffe, float heben,
                                          const Bau* fokusBauOverride) {
    TischLoadoutZahlen zahlen;
    const float h = std::clamp(heben, 0.0f, 1.0f);
    auto schiebeBlass = [&](const Mat4& lage, unsigned int farbe, float blass, InstanzArt art = InstanzArt::Normal,
                            Form form = Form::Quader) {
        if (blass >= 0.98f) return;
        if (blass <= 0.02f) bild.welt.push_back(macheInstanz(lage, farbe, art, form));
        else bild.welt.push_back(macheInstanzAusgeblendet(lage, farbe, blass, form));
    };
    auto fuegeWaffeHinzu = [&](WaffenKlasse klasse, const Bau& bau, const Mat4& lage, float blass) -> int {
        if (blass >= 0.98f) return 0;
        const WaffenModell& modell = ruhendesWaffenModell(werte, bau, klasse);
        for (const WaffenQuader& q : modell.quader) schiebeBlass(lage * q.lage, q.farbe, blass, q.art, q.form);
        return static_cast<int>(modell.quader.size());
    };

    bool fokusGezeichnet = false;

    // Primärwaffe: liegt links-hinten auf der Matte; hebt nur ins Rampenlicht, wenn sie die Fokuswaffe ist.
    const WaffenKlasse primaer = loadout.primaer;
    const bool primaerFokus = fokusWaffe == primaer;
    if (primaerFokus) fokusGezeichnet = true;
    const Mat4 lagePrimaer = menueWaffenLage(ansicht, primaer, primaerFokus ? h : 0.0f,
                                             {-0.20f, WERKBANK_MATTE_OBEN + 0.045f, -2.36f}, 0.06f);
    const std::size_t vorPrim = bild.welt.size();
    const Bau& bauPrim = (primaerFokus && fokusBauOverride) ? *fokusBauOverride : loadout.bauVon(primaer);
    zahlen.primaer = fuegeWaffeHinzu(primaer, bauPrim, lagePrimaer, primaerFokus ? 0.0f : h);
    if (primaerFokus && bild.welt.size() > vorPrim && kehreUm(lagePrimaer, &bild.effekte.waffenInversWelt)) {
        bild.effekte.waffenMusterWelt = true;
    }

    // Sekundärwaffe rechts vorn daneben.
    const WaffenKlasse sekundaer = loadout.sekundaer;
    const bool sekFokus = !fokusGezeichnet && fokusWaffe == sekundaer;
    if (sekFokus) fokusGezeichnet = true;
    const float sekHoch = istSpezial(sekundaer) ? 0.062f : 0.022f;
    const Mat4 lageSek = menueWaffenLage(ansicht, sekundaer, sekFokus ? h : 0.0f,
                                         {0.36f, WERKBANK_MATTE_OBEN + sekHoch, -1.96f}, -0.42f);
    const std::size_t vorSek = bild.welt.size();
    const Bau& bauSek = (sekFokus && fokusBauOverride) ? *fokusBauOverride : loadout.bauVon(sekundaer);
    zahlen.pistole = fuegeWaffeHinzu(sekundaer, bauSek, lageSek, sekFokus ? 0.0f : h);
    if (sekFokus && bild.welt.size() > vorSek && kehreUm(lageSek, &bild.effekte.waffenInversWelt)) {
        bild.effekte.waffenMusterWelt = true;
    }

    // Mit Waffenmeister-Perk liegt die Spezialwaffe zusätzlich hinten rechts auf der Matte.
    if (anzahlWaffenPlaetze(loadout, werte) >= 3) {
        const WaffenKlasse spezial = loadout.spezial;
        const bool spezFokus = !fokusGezeichnet && fokusWaffe == spezial;
        if (spezFokus) fokusGezeichnet = true;
        const Mat4 lageSpez = menueWaffenLage(ansicht, spezial, spezFokus ? h : 0.0f,
                                              {0.46f, WERKBANK_MATTE_OBEN + 0.062f, -2.38f}, -0.22f);
        const std::size_t vorSpez = bild.welt.size();
        const Bau& bauSpez = (spezFokus && fokusBauOverride) ? *fokusBauOverride : loadout.bauVon(spezial);
        fuegeWaffeHinzu(spezial, bauSpez, lageSpez, spezFokus ? 0.0f : h);
        if (spezFokus && bild.welt.size() > vorSpez && kehreUm(lageSpez, &bild.effekte.waffenInversWelt)) {
            bild.effekte.waffenMusterWelt = true;
        }
    }

    // Vorschau einer nicht ausgerüsteten Waffe (z. B. beim Überfahren/Wählen im Waffen-Wechsler):
    if (!fokusGezeichnet && h > 0.01f) {
        const Mat4 lageVorschau = werkbankWaffenLage(ansicht, fokusWaffe);
        const std::size_t vorVorschau = bild.welt.size();
        const Bau& bauVorschau = fokusBauOverride ? *fokusBauOverride : loadout.bauVon(fokusWaffe);
        fuegeWaffeHinzu(fokusWaffe, bauVorschau, lageVorschau, 1.0f - h);
        if (bild.welt.size() > vorVorschau && kehreUm(lageVorschau, &bild.effekte.waffenInversWelt)) {
            bild.effekte.waffenMusterWelt = true;
        }
    }

    // Granaten: links vorn in einer Reihe, erst die Splittergranaten, dann die taktischen.
    const std::size_t vorGranaten = bild.welt.size();
    const bool istRauch = loadout.effektiveTaktik() == TaktikArt::Rauch || loadout.rauch;
    float gx = -0.74f;
    for (int i = 0; i < std::clamp(werte.handgranate.splitterAnzahl, 0, 4); ++i, gx += 0.105f) {
        const Mat4 g = verschiebung({gx, WERKBANK_MATTE_OBEN, -1.94f + 0.02f * static_cast<float>(i % 2)});
        schiebeBlass(g * verschiebung({0.0f, 0.045f, 0.0f}) * skalierung({0.065f, 0.09f, 0.065f}), 0x4B5A3A, h,
                     InstanzArt::Normal, Form::Fase);
        schiebeBlass(g * verschiebung({0.0f, 0.104f, 0.0f}) * skalierung({0.026f, 0.028f, 0.026f}), 0x8C9298, h,
                     InstanzArt::Normal, Form::Zylinder);
        schiebeBlass(g * verschiebung({0.022f, 0.085f, 0.0f}) * drehungZ(-0.35f) * skalierung({0.008f, 0.07f, 0.02f}),
                     0xA8AEB4, h, InstanzArt::Gitterrost);
    }
    gx += 0.05f;
    for (int i = 0; i < std::clamp(werte.handgranate.taktischAnzahl, 0, 4); ++i, gx += 0.105f) {
        const float hoch = istRauch ? 0.13f : 0.11f;
        const Mat4 g = verschiebung({gx, WERKBANK_MATTE_OBEN, -1.95f + 0.02f * static_cast<float>(i % 2)});
        schiebeBlass(g * verschiebung({0.0f, 0.5f * hoch, 0.0f}) * skalierung({0.065f, hoch, 0.065f}),
                     istRauch ? 0x4E5A52 : 0x646A72, h, InstanzArt::Normal, Form::Zylinder);
        schiebeBlass(g * verschiebung({0.0f, hoch + 0.012f, 0.0f}) * skalierung({0.03f, 0.024f, 0.03f}),
                     istRauch ? 0x3F8F5A : 0x3C6FB0, h, InstanzArt::Normal, Form::Zylinder);
    }
    zahlen.granaten = static_cast<int>(bild.welt.size() - vorGranaten);

    // Panzerplatten: ein kleiner Stapel der Ersatzplatten, leicht verdreht.
    const std::size_t vorPlatten = bild.welt.size();
    for (int i = 0; i < std::clamp(werte.panzer.ersatzStart, 0, 5); ++i) {
        const float verdreht = 0.22f + 0.09f * static_cast<float>((i * 7) % 3 - 1);
        const Mat4 platte =
            verschiebung({-0.04f, WERKBANK_MATTE_OBEN + 0.013f + 0.027f * static_cast<float>(i), -1.97f}) * drehungY(verdreht);
        schiebeBlass(platte * skalierung({0.24f, 0.024f, 0.30f}), 0x232D38, h, InstanzArt::Normal, Form::Fase);
        schiebeBlass(platte * verschiebung({0.0f, 0.013f, 0.0f}) * skalierung({0.17f, 0.004f, 0.22f}), 0x2C4662, h,
                     InstanzArt::Normal, Form::Fase);
    }
    zahlen.platten = static_cast<int>(bild.welt.size() - vorPlatten);
    return zahlen;
}

KameraDaten werkbankKamera(const WerkbankAnsicht& ansicht) {
    const BuehnenProfil profil = aktivesBuehnenProfil(ansicht);
    KameraDaten k;
    k.auge = profil.auge;
    k.gier = profil.gier;
    k.neigung = profil.neigung;
    // Im Loadout-Modus bleibt das Sichtfeld stabil (kein Benutzer-Zoom auf das Dashboard).
    const float zoomFaktor = mische(std::clamp(ansicht.zoom, 0.6f, 3.0f), 1.0f, std::clamp(profil.tischAnteil, 0.0f, 1.0f));
    k.sichtfeldGrad = profil.basisSichtfeld / std::max(zoomFaktor, 0.5f);
    // Details-Spalte im Umbau: Kamera seitlich versetzen (reine Parallelfahrt, kein Schwenk). Der Versatz ist in
    // Bildhöhen angegeben und wird über Sichtfeld und Abstand zur Waffe in Meter umgerechnet; so landet die Waffe
    // bei jedem Zoom und jedem Bildformat genau in der Mitte der freien Bühne.
    if (ansicht.detailsAnteil > 0.0f && ansicht.detailsVersatz > 0.0f) {
        const float abstand = std::fabs(WERKBANK_WAFFE.z - profil.auge.z);
        const float bildHoeheMeter = 2.0f * abstand * std::tan(0.5f * gradZuBogen(k.sichtfeldGrad));
        const float frei = 1.0f - std::clamp(profil.tischAnteil, 0.0f, 1.0f);
        k.auge.x += sanft(ansicht.detailsAnteil) * ansicht.detailsVersatz * bildHoeheMeter * frei;
    }
    return k;
}

namespace {
Sonderwaffe pruefbankSonderwaffe = Sonderwaffe::Keine; // Grundgerüst 29.11.2026 (Prüfbank & Waffenform-Bild)
} // namespace

void setzePruefbankSonderwaffe(Sonderwaffe waffe) {
    pruefbankSonderwaffe = waffe;
}

void baueWaffenformBild(const Werte& werte, WaffenKlasse klasse, Szenenbild& bild, bool mitWaffe) {
    bild.welt.clear();
    bild.nah.clear();
    bild.weich.clear();
    bild.effekte = BildEffekte{};
    // 40 m entfernt mit 1,15 Grad Sichtfeld: Das Bild ist 0,8 m hoch und 1,4 m breit, die Perspektive verzerrt
    // die Waffe um weniger als ein Tausendstel.
    KameraDaten k;
    k.auge = WERKBANK_WAFFE + Vec3{0.0f, 0.0f, 40.0f};
    k.gier = PI;
    k.neigung = 0.0f;
    k.sichtfeldGrad = 1.15f;
    bild.kamera = k;
    bild.schattenMitte = WERKBANK_WAFFE;
    bild.schattenRadius = 3.0f;
    if (!mitWaffe) return;
    WaffenHaltung haltung;
    haltung.haende = false;
    static WaffenModell modell;
    if (pruefbankSonderwaffe != Sonderwaffe::Keine) baueSonderwaffe(pruefbankSonderwaffe, haltung, modell);
    else baueWaffenModell(teileVon(werte, Bau{}, klasse), haltung, modell, klasse);
    WerkbankAnsicht neutral;
    neutral.buehnenModus = WerkbankBuehnenModus::Umbau;
    neutral.vorherigerModus = WerkbankBuehnenModus::Umbau;
    neutral.modusUebergang = 1.0f;
    const Mat4 lage = werkbankLage(neutral, klasse);
    for (const WaffenQuader& q : modell.quader) bild.welt.push_back(macheInstanz(lage * q.lage, q.farbe, q.art, q.form));
}

WaffenPruefMeta baueWaffenPruefBild(const Werte& werte, const Bau& bau, WaffenKlasse klasse, int ansichtIndex,
                                    float seitenverhaeltnis, Szenenbild& bild, Stimmung* stimmung) {
    bild.welt.clear();
    bild.nah.clear();
    bild.weich.clear();
    bild.effekte = BildEffekte{};

    WaffenHaltung haltung;
    haltung.haende = false;
    WaffenModell modell;
    if (pruefbankSonderwaffe != Sonderwaffe::Keine) baueSonderwaffe(pruefbankSonderwaffe, haltung, modell);
    else baueWaffenModell(teileVon(werte, bau, klasse), haltung, modell, klasse);

    // Exakte AABB im Waffenraum aus allen 8 Ecken jedes Bauteils berechnen.
    Vec3 bMin{1e9f, 1e9f, 1e9f};
    Vec3 bMax{-1e9f, -1e9f, -1e9f};
    for (const WaffenQuader& q : modell.quader) {
        for (float sx : {-0.5f, 0.5f}) {
            for (float sy : {-0.5f, 0.5f}) {
                for (float sz : {-0.5f, 0.5f}) {
                    const Vec3 p = transformierePunkt(q.lage, {sx, sy, sz});
                    bMin.x = std::min(bMin.x, p.x);
                    bMin.y = std::min(bMin.y, p.y);
                    bMin.z = std::min(bMin.z, p.z);
                    bMax.x = std::max(bMax.x, p.x);
                    bMax.y = std::max(bMax.y, p.y);
                    bMax.z = std::max(bMax.z, p.z);
                }
            }
        }
    }
    if (modell.quader.empty()) {
        bMin = {-0.05f, -0.05f, -0.2f};
        bMax = {0.05f, 0.05f, 0.2f};
    }
    const Vec3 mitte = (bMin + bMax) * 0.5f;
    const Vec3 dim = bMax - bMin;
    const float aspekt = std::max(seitenverhaeltnis, 0.5f);

    float bildHoehe = 0.4f;
    Mat4 dreh{};
    switch (ansichtIndex) {
    case 0: // Links (Mündung nach rechts)
    case 1: // Leer (exakt gleiche Kamera für Pixel-Maske)
        dreh = drehungY(0.5f * PI);
        bildHoehe = std::max({dim.y * 1.32f, (dim.z * 1.24f) / aspekt, 0.16f});
        break;
    case 2: // Rechts (Mündung nach links)
        dreh = drehungY(-0.5f * PI);
        bildHoehe = std::max({dim.y * 1.32f, (dim.z * 1.24f) / aspekt, 0.16f});
        break;
    case 3: // Oben (Draufsicht, Mündung nach rechts)
        dreh = drehungX(0.5f * PI) * drehungY(0.5f * PI);
        bildHoehe = std::max({dim.x * 1.65f, (dim.z * 1.24f) / aspekt, 0.16f});
        break;
    case 4: // Unten (Unteransicht, Mündung nach rechts)
        dreh = drehungX(-0.5f * PI) * drehungY(0.5f * PI);
        bildHoehe = std::max({dim.x * 1.65f, (dim.z * 1.24f) / aspekt, 0.16f});
        break;
    case 5: // Vorne (Frontansicht auf Mündung & Querschnitt)
        dreh = Mat4{};
        bildHoehe = std::max({dim.y * 1.40f, (dim.x * 1.50f) / aspekt, 0.14f});
        break;
    default: // 6: Schräg-Nah (3/4-Perspektive links-oben-vorn)
        dreh = drehungX(0.24f) * drehungY(0.5f * PI - 0.50f);
        bildHoehe = std::max({dim.y * 1.35f, (dim.z * 1.06f) / aspekt, 0.16f});
        break;
    }

    // Kameraabstand so wählen, dass einerseits minimale Perspektivverzerrung für das 1-cm-Raster entsteht,
    // andererseits der 24-Bit-Tiefenpuffer (near = 0,08 m) feinste Sub-Millimeter-Details (< 0,4 mm)
    // wie Schlittenrillen oder Gravuren ohne Z-Fighting auflöst (bei 40 m wäre 1 Tiefenschritt ~1,2 mm!).
    const float abstand = (ansichtIndex == 6) ? 2.8f : (ansichtIndex == 5 ? 8.0f : 6.0f);
    const float sichtfeldGrad = 2.0f * std::atan(0.5f * bildHoehe / abstand) * (180.0f / PI);

    KameraDaten k;
    k.auge = WERKBANK_WAFFE + Vec3{0.0f, 0.0f, abstand};
    k.gier = PI;
    k.neigung = 0.0f;
    k.sichtfeldGrad = sichtfeldGrad;
    bild.kamera = k;
    bild.schattenMitte = WERKBANK_WAFFE;
    bild.schattenRadius = std::max({dim.x, dim.y, dim.z, 0.6f}) * 1.5f;

    if (stimmung) {
        Stimmung s = stimmungStandard();
        s.lichtRichtung = normiert({-0.38f, -0.62f, -0.68f}); // klares Studio-Frontlicht von oben-links
        s.lichtFarbe[0] = 1.18f;
        s.lichtFarbe[1] = 1.16f;
        s.lichtFarbe[2] = 1.12f;
        s.himmelFarbe[0] = 0.44f;
        s.himmelFarbe[1] = 0.47f;
        s.himmelFarbe[2] = 0.52f;
        s.bodenFarbe[0] = 0.28f;
        s.bodenFarbe[1] = 0.30f;
        s.bodenFarbe[2] = 0.34f;
        s.nebelFarbe[0] = 0.16f;
        s.nebelFarbe[1] = 0.18f;
        s.nebelFarbe[2] = 0.21f;
        s.nebelDichte = 0.0f; // kein Nebel auf 40 m Teleobjektiv-Distanz!
        s.himmelShader = false;
        *stimmung = s;
    }

    WaffenPruefMeta meta;
    meta.teileAnzahl = static_cast<int>(modell.quader.size());
    meta.aabbMin = bMin;
    meta.aabbMax = bMax;
    meta.mitte = mitte;
    meta.sichtfeldGrad = sichtfeldGrad;
    meta.bildHoeheMeter = bildHoehe;

    if (ansichtIndex == 1) return meta; // Leerbild für exakte Maske

    const Mat4 lage = verschiebung(WERKBANK_WAFFE) * dreh * verschiebung(mitte * -1.0f);
    if (kehreUm(lage, &bild.effekte.waffenInversWelt)) bild.effekte.waffenMusterWelt = true;
    for (const WaffenQuader& q : modell.quader) {
        bild.welt.push_back(macheInstanz(lage * q.lage, q.farbe, q.art, q.form));
    }
    return meta;
}

void baueWerkbankBild(const Werte& werte, const Bau& bau, const WerkbankAnsicht& ansicht, Szenenbild& bild,
                      WaffenKlasse klasse, Stimmung* stimmung, const Loadout* loadout) {
    bild.welt.clear();
    bild.nah.clear();
    bild.weich.clear();
    bild.effekte = BildEffekte{};

    const BuehnenProfil profil = aktivesBuehnenProfil(ansicht);
    bild.kamera = werkbankKamera(ansicht);
    bild.schattenMitte = WERKBANK_WAFFE;
    bild.schattenRadius = 3.0f;
    if (stimmung) *stimmung = werkbankStimmung(ansicht);

    fuegeWerkstattMitProfilHinzu(bild, profil);

    const float tischAnteil = std::clamp(profil.tischAnteil, 0.0f, 1.0f);
    if (loadout && tischAnteil > 0.005f) {
        // Idee 3 („Taktik-Tisch“): Im Loadout liegt das komplette Loadout auf der Matte; erst beim Wechsel in
        // Umbau, Wechsler oder Skins hebt sich genau die gewählte Waffe vom Tisch ins Rampenlicht.
        fuegeTischLoadoutHinzu(bild, werte, *loadout, ansicht, klasse, 1.0f - tischAnteil, &bau);
    } else {
        const WaffenModell& modell = werkbankModellCache(werte, bau, klasse);
        const Mat4 lage = werkbankLageMitProfil(ansicht, klasse, profil);
        if (kehreUm(lage, &bild.effekte.waffenInversWelt)) bild.effekte.waffenMusterWelt = true;
        for (const WaffenQuader& q : modell.quader) bild.welt.push_back(macheInstanz(lage * q.lage, q.farbe, q.art, q.form));
    }
    // Deckenlampe am Ende ohne Schattenwurf anfügen (verhindert diagonalen Lampenschirm-Schatten auf der Wand).
    fuegeWerkstattDeckenlampeHinzu(bild, profil);
}

} // namespace milly
