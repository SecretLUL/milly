#include "kern/karte.h"

#include <cmath>
#include <initializer_list>

namespace milly {

namespace {

// Grautöne der Testmap, mit wenigen Farbakzenten zur Orientierung.
constexpr std::uint32_t BODEN = 0x8A8D90;
constexpr std::uint32_t WAND = 0x9C9FA3;
constexpr std::uint32_t RAND = 0x6F7276;
constexpr std::uint32_t KISTE = 0xA7A39A;
constexpr std::uint32_t KISTE_DUNKEL = 0x8F8B82;
constexpr std::uint32_t RAMPE = 0xB0AA98;
constexpr std::uint32_t KLETTERN = 0x7FA08A;   // grünlich: hier kommt man hoch
constexpr std::uint32_t ZU_HOCH = 0xA88080;    // rötlich: zu hoch zum Klettern
constexpr std::uint32_t MARKE = 0xD9A441;

void quader(Karte& k, Vec3 mitte, Vec3 groesse, std::uint32_t farbe, BlockArt art) {
    Block b;
    b.mitte = mitte;
    b.groesse = groesse;
    b.farbe = farbe;
    b.art = art;
    k.bloecke.push_back(b);
}

// Quader, der auf dem Boden (Höhe `boden`) steht.
void stehend(Karte& k, float x, float z, Vec3 groesse, std::uint32_t farbe, BlockArt art, float boden = 0.0f) {
    quader(k, {x, boden + groesse.y * 0.5f, z}, groesse, farbe, art);
}

void bodenUndRand(Karte& k, float halb) {
    quader(k, {0.0f, -0.5f, 0.0f}, {2.0f * halb + 10.0f, 1.0f, 2.0f * halb + 10.0f}, BODEN, BlockArt::Boden);
    const float hoehe = 4.0f;
    stehend(k, 0.0f, halb + 0.5f, {2.0f * halb + 2.0f, hoehe, 1.0f}, RAND, BlockArt::Wand);
    stehend(k, 0.0f, -halb - 0.5f, {2.0f * halb + 2.0f, hoehe, 1.0f}, RAND, BlockArt::Wand);
    stehend(k, halb + 0.5f, 0.0f, {1.0f, hoehe, 2.0f * halb}, RAND, BlockArt::Wand);
    stehend(k, -halb - 0.5f, 0.0f, {1.0f, hoehe, 2.0f * halb}, RAND, BlockArt::Wand);
}

} // namespace

Karte baueLeereKarte() {
    Karte k;
    bodenUndRand(k, 40.0f);
    k.spielerStart = {0.0f, 0.0f, 0.0f};
    return k;
}

Karte baueKarte(const std::string& szene) {
    if (szene == "schiessstand") return baueSchiessstand();
    if (szene == "wellen") return baueIndustriegelaende();
    return baueTestkarte();
}

Karte baueSchiessstand() {
    using namespace schiessstand;
    Karte k;
    k.schadenszahlen = true;

    // Gebaut wird in eigenen Koordinaten (Schussrichtung +Z, +X links); am Ende
    // wird alles um 180 Grad gedreht (siehe unten). `hier` rechnet die Orte aus
    // karte.h in diese Koordinaten um.
    auto hier = [](Vec3 v) { return Vec3{-v.x, v.y, -v.z}; };

    // --- Boden und Wände: 40 m breit, 170 m lang (seit dem Sniper-Einschub; vorher 120 m) --------
    quader(k, {0.0f, -0.5f, 77.0f}, {44.0f, 1.0f, 174.0f}, BODEN, BlockArt::Boden);
    stehend(k, 0.0f, 162.5f, {42.0f, 6.0f, 1.0f}, RAND, BlockArt::Wand); // Kugelfang
    stehend(k, 0.0f, -8.5f, {42.0f, 4.0f, 1.0f}, RAND, BlockArt::Wand);
    stehend(k, 20.5f, 77.0f, {1.0f, 4.0f, 170.0f}, RAND, BlockArt::Wand);
    stehend(k, -20.5f, 77.0f, {1.0f, 4.0f, 170.0f}, RAND, BlockArt::Wand);

    // --- Entfernungsmarken alle 10 m (rechts und links der Mittelbahn) --------
    for (int i = 1; i <= 15; ++i) {
        const float z = 10.0f * static_cast<float>(i);
        const float hoehe = (i % 5 == 0) ? 1.0f : 0.4f; // 50, 100 und 150 m sind höher
        stehend(k, 3.6f, z, {0.25f, hoehe, 0.25f}, MARKE, BlockArt::Markierung);
        stehend(k, -3.6f, z, {0.25f, hoehe, 0.25f}, MARKE, BlockArt::Markierung);
    }

    // --- Standplätze: gelbe Platten am Boden vor den Bahnen ---------------------
    for (const Vec3& platz : {STAND_SCHEIBEN, STAND_RUECKSTOSS, STAND_PUPPEN, STAND_WAENDE}) {
        const Vec3 stand = hier(platz);
        quader(k, {stand.x, 0.01f, stand.z}, {1.2f, 0.02f, 1.2f}, MARKE, BlockArt::Markierung);
    }

    // --- Bahn 1 (rechts der Mitte): Zielscheiben auf 10, 25, 50, 100 und 150 m ----------
    // Versetzt aufgestellt, damit keine Scheibe eine andere verdeckt.
    for (int i = 0; i < SCHEIBEN_ANZAHL; ++i) {
        const float x = -SCHEIBEN_X[i], z = SCHEIBEN_ENTFERNUNG[i];
        stehend(k, x, z + 0.10f, {0.10f, SCHEIBEN_HOEHE, 0.10f}, KISTE_DUNKEL, BlockArt::Wand);       // Pfosten
        quader(k, {x, SCHEIBEN_HOEHE, z}, {1.0f, 1.0f, 0.06f}, 0xECECE6, BlockArt::Zielscheibe);       // Scheibe
        quader(k, {x, SCHEIBEN_HOEHE, z - 0.035f}, {0.6f, 0.6f, 0.01f}, 0x2E3134, BlockArt::Zielscheibe); // Ring
        quader(k, {x, SCHEIBEN_HOEHE, z - 0.045f}, {0.2f, 0.2f, 0.01f}, 0xC8372B, BlockArt::Zielscheibe); // Mitte
    }

    // --- Bahn 2 (ganz rechts): Wand für das Rückstoß-Muster (15 m) --------------
    // 6 m breit, 5 m hoch, mit Maßraster. Jeder Einschuss bleibt als Marke stehen.
    const Vec3 wand = hier(RUECKSTOSS_WAND);
    quader(k, wand, {6.0f, 5.0f, 0.5f}, 0xD9D8D0, BlockArt::Zielwand);
    // Zielkreuz auf 1,5 m Höhe: Von hier steigt das Muster nach oben.
    quader(k, {wand.x, 1.5f, wand.z - 0.255f}, {0.30f, 0.04f, 0.01f}, 0xC8372B, BlockArt::Zielscheibe);
    quader(k, {wand.x, 1.5f, wand.z - 0.255f}, {0.04f, 0.30f, 0.01f}, 0xC8372B, BlockArt::Zielscheibe);

    // --- Auflage für das Zweibein (links neben dem Start, damit die Mittelbahn frei bleibt) ---
    // Sie ist 1,3 m hoch: Im Stehen liegt die Waffe darauf.
    const Vec3 auflage = hier(AUFLAGE);
    stehend(k, auflage.x, auflage.z, {2.0f, auflage.y, 0.5f}, KLETTERN, BlockArt::Kletterwand);
    // --- Mittelbahn: Puppen auf 30 und 60 m (Reichweite) ---
    k.puppen.push_back({{-1.2f, 0.0f, 30.0f}, PI, false});
    k.puppen.push_back({{1.2f, 0.0f, 60.0f}, PI, false});

    // --- Bahn 4 (links): ungepanzerte und gepanzerte Puppe nebeneinander (15 m) --
    k.puppen.push_back({{6.0f, 0.0f, 15.0f}, PI, false});
    k.puppen.push_back({{8.5f, 0.0f, 15.0f}, PI, true});

    // --- Bahn 5 (ganz links): dünne und dicke Wand, dahinter je eine Puppe -------
    stehend(k, 12.5f, 12.0f, {2.6f, 2.4f, DUENNE_WAND}, 0xB08D57, BlockArt::Wand); // Holz
    stehend(k, 16.5f, 12.0f, {2.6f, 2.4f, DICKE_WAND}, WAND, BlockArt::Wand);      // Beton
    k.puppen.push_back({{12.5f, 0.0f, 14.0f}, PI, false});
    k.puppen.push_back({{16.5f, 0.0f, 14.0f}, PI, false});

    // --- Bahn 6 (links hinten): Puppengruppe für den Granatwerfer (40 m) ---------
    k.puppen.push_back({{12.0f, 0.0f, 40.0f}, PI, false});
    k.puppen.push_back({{10.4f, 0.0f, 41.2f}, PI, false});
    k.puppen.push_back({{13.6f, 0.0f, 41.2f}, PI, false});
    k.puppen.push_back({{10.8f, 0.0f, 38.6f}, PI, false});
    k.puppen.push_back({{13.2f, 0.0f, 38.6f}, PI, false});

    // --- Mittelbahn hinten (Sniper-Einschub): Puppe auf 150 m ----------------------
    k.puppen.push_back({{0.0f, 0.0f, 150.0f}, PI, false});

    // --- Alles um 180 Grad drehen -------------------------------------------------
    // Der Spieler schaut dann nach -Z und hat die Sonne im Rücken: Scheiben, Wand
    // und Puppen sind von vorn beleuchtet statt im eigenen Schatten.
    for (Block& block : k.bloecke) block.mitte = hier(block.mitte);
    for (PuppenPlatz& puppe : k.puppen) {
        puppe.ort = hier(puppe.ort);
        puppe.richtung = 0.0f; // schaut zum Start
    }
    k.spielerStart = {0.0f, 0.0f, 0.0f};
    k.spielerStartGier = SCHUSSRICHTUNG_GIER;
    return k;
}

Karte baueTestkarte() {
    Karte k;
    bodenUndRand(k, 30.0f);
    k.spielerStart = {0.0f, 0.0f, -25.0f};
    k.spielerStartGier = 0.0f; // Blick nach +Z, in die Map hinein

    // --- Deckung vor dem Startpunkt ------------------------------------------
    // Ohne sie sehen zwei Soldaten den Startpunkt ein und beschießen den Spieler,
    // noch bevor er sich umgesehen hat. Die Mauer ist 2 m hoch: Man kann darüber
    // klettern oder außen herumlaufen.
    stehend(k, 0.0f, k.spielerStart.z + 3.0f, {14.0f, 2.0f, 0.5f}, KLETTERN, BlockArt::Kletterwand);

    // --- Entfernungsmarken entlang der Mittelbahn (alle 10 m ab dem Start) ---
    for (int i = 1; i <= 5; ++i) {
        const float z = k.spielerStart.z + 10.0f * static_cast<float>(i);
        stehend(k, 3.2f, z, {0.25f, 0.25f * static_cast<float>(i), 0.25f}, MARKE, BlockArt::Markierung);
        stehend(k, -3.2f, z, {0.25f, 0.25f * static_cast<float>(i), 0.25f}, MARKE, BlockArt::Markierung);
    }

    // --- Kletter-Strecke links vom Start (+X): Mauern mit steigender Höhe ---
    stehend(k, 13.0f, -20.0f, {5.0f, 1.0f, 0.5f}, KLETTERN, BlockArt::Kletterwand);
    stehend(k, 13.0f, -15.5f, {5.0f, 1.5f, 0.5f}, KLETTERN, BlockArt::Kletterwand);
    stehend(k, 13.0f, -11.0f, {5.0f, 2.1f, 0.5f}, KLETTERN, BlockArt::Kletterwand);
    stehend(k, 13.0f, -6.5f, {5.0f, 3.2f, 0.5f}, ZU_HOCH, BlockArt::Wand);

    // --- Kisten rechts vom Start (-X) ---
    stehend(k, -9.0f, -20.0f, {1.0f, 1.0f, 1.0f}, KISTE, BlockArt::Kiste);
    stehend(k, -11.5f, -18.0f, {1.5f, 1.5f, 1.5f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, -14.0f, -21.0f, {2.0f, 1.0f, 1.0f}, KISTE, BlockArt::Kiste);
    stehend(k, -16.0f, -16.0f, {1.5f, 1.5f, 1.5f}, KISTE, BlockArt::Kiste);
    stehend(k, -16.0f, -16.0f, {1.0f, 1.0f, 1.0f}, KISTE_DUNKEL, BlockArt::Kiste, 1.5f); // gestapelt
    stehend(k, -20.0f, -12.0f, {3.0f, 2.0f, 1.5f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, -8.0f, -12.0f, {1.0f, 1.0f, 1.0f}, KISTE, BlockArt::Kiste);

    // --- Niedriger Durchgang rechts der Mitte: nur geduckt oder rutschend ---
    // Lichte Höhe 1,25 m. Seitlich mit Mauern geschlossen, damit man durch muss.
    stehend(k, -8.5f, -2.0f, {0.5f, 2.2f, 2.0f}, WAND, BlockArt::Wand);
    stehend(k, -15.5f, -2.0f, {0.5f, 2.2f, 2.0f}, WAND, BlockArt::Wand);
    quader(k, {-12.0f, 1.25f + 0.475f, -2.0f}, {6.5f, 0.95f, 2.0f}, WAND, BlockArt::Wand);
    stehend(k, -20.5f, -2.0f, {9.5f, 2.2f, 0.5f}, WAND, BlockArt::Wand);
    stehend(k, -5.75f, -2.0f, {5.0f, 2.2f, 0.5f}, WAND, BlockArt::Wand);

    // --- Deckung in der Mitte ---
    stehend(k, 0.0f, 2.0f, {6.0f, 1.2f, 0.5f}, WAND, BlockArt::Kletterwand);
    stehend(k, 5.0f, -8.0f, {1.5f, 1.5f, 1.5f}, KISTE, BlockArt::Kiste);
    stehend(k, -2.0f, -10.0f, {2.5f, 1.0f, 1.0f}, KISTE_DUNKEL, BlockArt::Kiste);

    // --- Erhöhte Plattform links hinten (+X, +Z), Oberkante auf 2,5 m ---
    const float ph = 2.5f;
    stehend(k, 15.0f, 15.0f, {12.0f, ph, 10.0f}, WAND, BlockArt::Wand); // x 9..21, z 10..20
    // Brüstung an zwei Seiten (zum Dahinter-Ducken)
    stehend(k, 15.0f, 19.8f, {12.0f, 1.0f, 0.4f}, WAND, BlockArt::Wand, ph);
    stehend(k, 20.8f, 15.0f, {0.4f, 1.0f, 10.0f}, WAND, BlockArt::Wand, ph);

    // Rampe von vorn (-Z) auf die Plattform: 8 m lang, 3 m breit.
    {
        const float lauf = 8.0f;
        const float winkel = std::atan2(ph, lauf);
        const float laenge = std::sqrt(lauf * lauf + ph * ph);
        const float dicke = 0.4f;
        Block rampe;
        rampe.groesse = {3.0f, dicke, laenge};
        // Mitte der Oberfläche liegt bei z = 6, Höhe 1,25; die Mitte des Quaders etwas darunter.
        rampe.mitte = {11.0f, ph * 0.5f - 0.5f * dicke * std::cos(winkel), 6.0f + 0.5f * dicke * std::sin(winkel)};
        rampe.kippen = -winkel; // vorderes Ende unten, hinteres Ende oben
        rampe.farbe = RAMPE;
        rampe.art = BlockArt::Rampe;
        k.bloecke.push_back(rampe);
    }

    // Treppe von der Seite (-X) auf die Plattform: 10 Stufen zu 25 cm.
    for (int stufe = 1; stufe <= 10; ++stufe) {
        const float hoehe = 0.25f * static_cast<float>(stufe);
        const float x = 9.0f - 0.35f * static_cast<float>(10 - stufe) - 0.175f;
        stehend(k, x, 16.5f, {0.35f, hoehe, 3.0f}, RAMPE, BlockArt::Rampe);
    }

    // --- Haus rechts hinten (-X, +Z): 10 x 8 m, ohne Dach, mit Tür und Fenster ---
    {
        const float hx = -17.0f, hz = 15.0f; // Mitte
        const float wh = 3.0f, wd = 0.3f;
        // Vorderwand (zeigt nach -Z) mit Türöffnung in der Mitte (1,4 m breit, 2,2 m hoch)
        stehend(k, hx - 2.85f, hz - 4.0f, {4.3f, wh, wd}, WAND, BlockArt::Wand);
        stehend(k, hx + 2.85f, hz - 4.0f, {4.3f, wh, wd}, WAND, BlockArt::Wand);
        quader(k, {hx, 2.2f + 0.4f, hz - 4.0f}, {1.4f, 0.8f, wd}, WAND, BlockArt::Wand);
        // Rückwand
        stehend(k, hx, hz + 4.0f, {10.0f, wh, wd}, WAND, BlockArt::Wand);
        // Seitenwand rechts (-X), geschlossen
        stehend(k, hx - 5.0f, hz, {wd, wh, 8.0f}, WAND, BlockArt::Wand);
        // Seitenwand links (+X) mit Fenster (Brüstung 1,0 m, Öffnung 1,2 m hoch, 2 m breit)
        stehend(k, hx + 5.0f, hz - 2.5f, {wd, wh, 3.0f}, WAND, BlockArt::Wand);
        stehend(k, hx + 5.0f, hz + 2.5f, {wd, wh, 3.0f}, WAND, BlockArt::Wand);
        stehend(k, hx + 5.0f, hz, {wd, 1.0f, 2.0f}, WAND, BlockArt::Kletterwand);
        quader(k, {hx + 5.0f, 2.2f + 0.4f, hz}, {wd, 0.8f, 2.0f}, WAND, BlockArt::Wand);
        // Kiste im Haus
        stehend(k, hx - 3.0f, hz + 2.5f, {1.5f, 1.0f, 1.0f}, KISTE, BlockArt::Kiste);
    }

    // --- Container hinten in der Mitte ---
    stehend(k, 2.0f, 21.0f, {2.5f, 2.6f, 6.0f}, KISTE_DUNKEL, BlockArt::Kiste);
    stehend(k, -6.0f, 24.0f, {1.5f, 1.5f, 1.5f}, KISTE, BlockArt::Kiste);

    // --- Feste Wege der Gegner (alle frei von Hindernissen) ---
    k.patrouillen = {
        {{-6.0f, 0.0f, 8.0f}, {5.0f, 0.0f, 8.0f}},                       // Mitte, hinter der Deckung
        {{11.0f, ph, 12.5f}, {18.5f, ph, 17.5f}},                        // oben auf der Plattform
        {{-17.0f, 0.0f, 14.0f}},                                         // steht im Haus
        {{-9.0f, 0.0f, 27.0f}, {11.0f, 0.0f, 27.0f}},                    // ganz hinten
        {{-25.0f, 0.0f, 0.5f}, {-25.0f, 0.0f, 9.0f}},                    // rechts außen
        {{25.0f, 0.0f, -4.0f}, {25.0f, 0.0f, 8.0f}, {17.0f, 0.0f, 3.0f}}, // links außen
    };
    return k;
}

} // namespace milly
