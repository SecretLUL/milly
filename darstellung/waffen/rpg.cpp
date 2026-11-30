// RPG-7: Detailliertes Low-Poly-3D-Waffenmodell & Slot-Anker für WaffenKlasse::Rpg.
// Orientiert am klassischen RPG-7V mit PG-7V-Gefechtskopf, rotbraunem Holzhitzeschutz
// im hinteren Rohrbereich, zwei Holzgriffen mit Nieten, Klappvisieren und Venturi-Düse.
// Seit dem Refactoring (Phase 4, 29.11.2026) mit dem gemeinsamen Bauer (darstellung/waffen/bauer.h) statt eines
// eigenen Parallel-Bauers: So bekommt die RPG automatisch alle gemeinsamen Teile, z. B. jeden Trophäen-Anhänger.
#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

namespace milly {

namespace {

constexpr unsigned int ROHR_MATT = 0x22252A;     // mattschwarzer Werferstahl
constexpr unsigned int ROHR_DUNKEL = 0x17191D;   // tiefer brünierter Stahl (Gehäuse, Schellen)
constexpr unsigned int STAHL_RING = 0x353A42;    // gebürstete Rohrschellen & Beschläge
// Eigene RPG-Töne (RPG_…), die sich von der gemeinsamen Palette in bauer.h leicht unterscheiden.
constexpr unsigned int RPG_DUNKEL = 0x1A1C20;
constexpr unsigned int RPG_STAHL = 0x2D3138;
constexpr unsigned int RPG_STIFT = 0x8A929C;     // blanke Schrauben, Nieten, Stifte
constexpr unsigned int BLANK_STAHL = 0xC6CCD4;   // blanker Stahl / Piezo-Zünderspitze
constexpr unsigned int RPG_SCHWARZ = 0x090A0C;   // tiefe Lauf-/Düsenöffnung
constexpr unsigned int RPG_GUMMI = 0x181A1E;

// Typisches russisches RPG-7-Holz (sattes warmes Rotbraun / Kastanie) & PG-7V-Olivgrün.
constexpr unsigned int HOLZ_ROT = 0x73301A;
constexpr unsigned int HOLZ_DUNKEL = 0x4E1E10;
constexpr unsigned int OLIV_KOPF = 0x445235;
constexpr unsigned int OLIV_KOPF_DUNKEL = 0x323E27;

// Handschuhe & Ärmel (HANDSCHUH, KNOECHEL, AERMEL, MANSCHETTE) und GLAS kommen aus bauer.h.

// Öse des Anhängers links an der vorderen Hitzeschutz-Schelle – und wo zeichneAnhaenger (gemeinsam.cpp) seine
// Öse im Sturmgewehr-Raum zeichnet.
constexpr Vec3 RPG_ANHAENGER_OESE{-0.036f, -0.006f, -0.020f};
constexpr Vec3 ANHAENGER_OESE_M4{-0.026f, -0.016f, -0.095f};

// Mit diesen RPG-Grundfarben darf ein abgedunkelter Skin-Akzentton nicht zusammenfallen (Bauer::ton).
constexpr unsigned int RPG_PALETTE[] = {ROHR_MATT,  ROHR_DUNKEL, STAHL_RING, RPG_DUNKEL, RPG_STAHL,
                                        RPG_STIFT,  BLANK_STAHL, RPG_SCHWARZ, RPG_GUMMI, OLIV_KOPF,
                                        OLIV_KOPF_DUNKEL, HANDSCHUH, KNOECHEL, AERMEL, MANSCHETTE};

// Glatter, konischer Übergang aus überlappenden Zylindern entlang Z (von z0 nach z1).
void konusZ(Bauer& b, float y, float z0, float d0, float z1, float d1, int schritte, unsigned int farbe,
            InstanzArt art = InstanzArt::WaffenStahl) {
    const float dz = (z1 - z0) / static_cast<float>(schritte);
    const float segL = std::fabs(dz) * 1.18f;
    for (int i = 0; i < schritte; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(schritte);
        const float z = z0 + (z1 - z0) * t;
        const float d = d0 + (d1 - d0) * t;
        b.zylinderZ({0.0f, y, z}, d, segL, farbe, art);
    }
}

// Metall-Halteband um den Holzhitzeschutz inkl. oberer/unterer Spannlasche & blankem Schraubbolzen.
void zeichneHolzBand(Bauer& b, float y0, float z, float durchm, unsigned int ringFarbe) {
    b.zylinderZ({0.0f, y0, z}, durchm, 0.013f, ringFarbe, InstanzArt::WaffenStahl);
    const float r = 0.5f * durchm;
    // Spannlasche oben tief ins Band eingebettet (keine Luftspalte)
    b.stahl({0.0f, y0 + r + 0.0025f, z}, {0.010f, 0.012f, 0.011f}, RPG_DUNKEL);
    b.zylinderX({0.0f, y0 + r + 0.0045f, z}, 0.0055f, 0.013f, RPG_STIFT, InstanzArt::WaffenBlank);
    // Kleine untere Spannlasche fest eingebettet
    b.stahl({0.0f, y0 - r - 0.0015f, z}, {0.009f, 0.008f, 0.010f}, RPG_DUNKEL);
}

} // namespace

Vec3 slotAnkerRpg(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.095f, 0.055f};
    case Slot::Muendung: return {0.0f, 0.020f, 0.390f};
    case Slot::Lauf: return {0.0f, 0.020f, 0.285f};
    case Slot::Unterlauf: return {0.0f, -0.038f, 0.305f};
    case Slot::Magazin: return {0.0f, 0.020f, 0.430f};
    case Slot::Munition: return {0.0f, 0.020f, 0.560f};
    case Slot::Schaft: return {0.0f, 0.020f, -0.495f};
    case Slot::Griff: return {0.0f, -0.092f, 0.188f};
    case Slot::Seitenschiene: return {-0.044f, 0.020f, 0.310f};
    case Slot::Abzug: return {0.0f, -0.038f, 0.250f};
    case Slot::UmbauKit: return {0.0f, 0.044f, 0.365f};
    case Slot::Kosmetik: return {0.0f, 0.020f, -0.180f};
    case Slot::Anhaenger: return RPG_ANHAENGER_OESE;
    }
    return {0.0f, 0.020f, 0.080f};
}

void baueRpg(const std::vector<const AttachmentWerte*>& teile, const WaffenHaltung& haltung, WaffenModell& modell) {
    modell = WaffenModell{};
    const AttachmentWerte* slots[SLOT_ANZAHL] = {};
    for (const AttachmentWerte* a : teile) {
        if (a) slots[static_cast<int>(a->slot)] = a;
    }
    auto form = [&](Slot s) -> const std::string& {
        static const std::string LEER;
        const AttachmentWerte* a = slots[static_cast<int>(s)];
        return a ? a->modell : LEER;
    };
    auto idVon = [&](Slot s) -> const std::string& {
        static const std::string LEER;
        const AttachmentWerte* a = slots[static_cast<int>(s)];
        return a ? a->id : LEER;
    };

    Bauer b{modell};
    b.eigenePalette = RPG_PALETTE;
    b.eigenePaletteAnzahl = static_cast<int>(std::size(RPG_PALETTE));
    unsigned int rohrFarbe = ROHR_MATT;
    unsigned int rohrDunkel = ROHR_DUNKEL;
    unsigned int holzFarbe = HOLZ_ROT;
    unsigned int holzDunkel = HOLZ_DUNKEL;
    if (const AttachmentWerte* kos = slots[static_cast<int>(Slot::Kosmetik)]) {
        if (kos->hatFarbe) {
            rohrFarbe = kos->farbe;
            rohrDunkel = dunkler(rohrFarbe, 0.72f);
        }
        b.tarne(rohrFarbe, rohrDunkel, kos->muster);
        // Bei Skins tragen auch Hitzeschutz & Griffschalen sauber den Skin (inkl. animierter/reaktiver Shader-Skins).
        holzFarbe = rohrFarbe;
        holzDunkel = b.ton(rohrFarbe, 0.78f);
    }

    const std::string& lauf = form(Slot::Lauf);
    const float vornExtra = lauf == "lauf_lang" ? 0.10f : (lauf == "lauf_kurz" ? -0.07f : 0.0f);
    const float rohrVorn = 0.390f + vornExtra;
    const float rohrHinten = -0.415f;
    const float y0 = 0.020f;

    // --- 1. Haupt-Werferrohr (mattschwarzer Stahl mit gestuftem Kammer-Abschnitt & Rohrschellen) ---
    // Hinteres Innenrohr unter Hitzeschutz & Venturi-Übergang
    b.zylinderZ({0.0f, y0, 0.5f * (rohrHinten + 0.080f)}, 0.047f, 0.080f - rohrHinten, rohrFarbe);
    // Verdickte Mittelkammer unmittelbar vor dem Holzhitzeschutz (wie auf dem Referenzbild)
    b.zylinderZ({0.0f, y0, 0.028f}, 0.058f, 0.105f, rohrFarbe);
    // Saubere konische Schulter-Verjüngung vom Kammerrohr ins schlanke Vorderrohr
    konusZ(b, y0, 0.078f, 0.058f, 0.108f, 0.047f, 4, rohrDunkel);
    b.zylinderZ({0.0f, y0, 0.088f}, 0.060f, 0.011f, STAHL_RING); // markanter Kammer-Abschlussring
    // Schlankes vorderes Werferrohr bis zur Mündung
    b.zylinderZ({0.0f, y0, 0.5f * (0.104f + rohrVorn)}, 0.047f, rohrVorn - 0.104f, rohrFarbe);
    // Zwei markante Rohrschellen über dem Abzugsgehäuse (Refrenzbild: silbrig-graue Bänder)
    b.zylinderZ({0.0f, y0, 0.156f}, 0.0515f, 0.016f, STAHL_RING);
    b.zylinderZ({0.0f, y0, 0.232f}, 0.0515f, 0.016f, STAHL_RING);
    // Vorderer Mündungskragen mit Verstärkungsring & tiefer dunkler Rohröffnung
    b.zylinderZ({0.0f, y0, rohrVorn - 0.014f}, 0.0545f, 0.024f, STAHL_RING);
    b.zylinderZ({0.0f, y0, rohrVorn - 0.002f}, 0.0515f, 0.007f, RPG_DUNKEL);
    b.zylinderZ({0.0f, y0, rohrVorn + 0.001f}, 0.0405f, 0.008f, RPG_SCHWARZ, InstanzArt::Normal);
    // Obere Rastkerbe an der Mündung (Indexier-Ausschnitt für die PG-7V-Rakete)
    b.stahl({0.0f, y0 + 0.027f, rohrVorn - 0.012f}, {0.012f, 0.008f, 0.016f}, RPG_DUNKEL);

    // Optionales Umbau-Kit: Schnelllade-Rohr (verstärkter Einrast-Kragen & Führungsschienen an der Mündung)
    if (form(Slot::UmbauKit) == "schnelllader") {
        b.zylinderZ({0.0f, y0, rohrVorn - 0.028f}, 0.057f, 0.018f, RPG_DUNKEL);
        b.blank({0.0f, y0 + 0.031f, rohrVorn - 0.028f}, {0.014f, 0.007f, 0.030f}, RPG_STIFT);
        b.blank({-0.028f, y0, rohrVorn - 0.024f}, {0.006f, 0.010f, 0.036f}, RPG_STIFT);
        b.blank({0.028f, y0, rohrVorn - 0.024f}, {0.006f, 0.010f, 0.036f}, RPG_STIFT);
    }

    // --- 2. Langer rotbrauner Holzhitzeschutz in der hinteren Rohrhälfte (Referenzbild!) ---
    // Hinterer schlanker Holz-Abschnitt (-0.410 .. -0.272)
    b.zylinderZ({0.0f, y0, -0.341f}, 0.054f, 0.138f, holzFarbe, InstanzArt::WaffenPolymer);
    // Glatte konische Schwellung zur verdickten Brennkammer (-0.272 .. -0.214, 12 feine Stufen für 1.-Person-Nahsicht)
    konusZ(b, y0, -0.272f, 0.0545f, -0.214f, 0.068f, 12, holzFarbe, InstanzArt::WaffenPolymer);
    // Verdickter vorderer Holz-Bauch über der Brennkammer (-0.214 .. -0.028)
    b.zylinderZ({0.0f, y0, -0.121f}, 0.068f, 0.186f, holzFarbe, InstanzArt::WaffenPolymer);
    // Sanfte Verjüngung ganz vorn am Übergang zur Frontschelle
    konusZ(b, y0, -0.036f, 0.068f, -0.022f, 0.061f, 5, holzFarbe, InstanzArt::WaffenPolymer);
    // Feine dunkle Längsfuge der beiden Holz-Halbschalen (oben & unten)
    b.polymer({0.0f, y0 + 0.0338f, -0.121f}, {0.007f, 0.0025f, 0.184f}, holzDunkel, Mat4{}, Form::Quader);
    b.polymer({0.0f, y0 - 0.0338f, -0.121f}, {0.007f, 0.0025f, 0.184f}, holzDunkel, Mat4{}, Form::Quader);
    b.polymer({0.0f, y0 + 0.0268f, -0.341f}, {0.006f, 0.0025f, 0.136f}, holzDunkel, Mat4{}, Form::Quader);
    b.polymer({0.0f, y0 - 0.0268f, -0.341f}, {0.006f, 0.0025f, 0.136f}, holzDunkel, Mat4{}, Form::Quader);
    // Drei Metall-Haltebänder (hinten am Venturi-Hals, in der Mitte am Knick, vorn am Kammerübergang)
    zeichneHolzBand(b, y0, -0.402f, 0.0575f, STAHL_RING);
    zeichneHolzBand(b, y0, -0.274f, 0.0585f, STAHL_RING);
    zeichneHolzBand(b, y0, -0.027f, 0.0710f, STAHL_RING);

    // --- 3. Trichterförmiger schwarzer Venturi-Auslass hinten mit breitem Randflansch ---
    const std::string& schaft = form(Slot::Schaft);
    if (schaft == "schaft_ohne") {
        // Kompakter kurzer Ausstoßring
        konusZ(b, y0, rohrHinten, 0.050f, rohrHinten - 0.048f, 0.064f, 6, rohrDunkel);
        b.zylinderZ({0.0f, y0, rohrHinten - 0.052f}, 0.070f, 0.010f, RPG_DUNKEL);
        b.zylinderZ({0.0f, y0, rohrHinten - 0.057f}, 0.052f, 0.006f, RPG_SCHWARZ, InstanzArt::Normal);
    } else {
        const float trichterScale =
            schaft == "schaft_schwer" ? 1.14f : (schaft == "schaft_leicht" ? 0.90f : (schaft == "schaft_sturm" ? 0.84f : 1.0f));
        const float len = 0.155f * (schaft == "schaft_sturm" ? 0.82f : 1.0f);
        const float zEnde = rohrHinten - len;
        // Halsschelle am Übergang zum Rohr
        b.zylinderZ({0.0f, y0, rohrHinten - 0.008f}, 0.052f * trichterScale, 0.016f, RPG_DUNKEL);
        // Langer, seidenglatter schwarzer Venturi-Konus (12 Stufen)
        konusZ(b, y0, rohrHinten - 0.012f, 0.049f * trichterScale, zEnde + 0.022f, 0.079f * trichterScale, 12, rohrDunkel);
        // Markant ausgestellter hinterer Randflansch (ikonisches RPG-7-Profil!)
        konusZ(b, y0, zEnde + 0.024f, 0.080f * trichterScale, zEnde + 0.010f, 0.104f * trichterScale, 5, RPG_DUNKEL);
        b.zylinderZ({0.0f, y0, zEnde + 0.006f}, 0.108f * trichterScale, 0.012f, RPG_STAHL);          // breiter Abschlussflansch
        b.zylinderZ({0.0f, y0, zEnde - 0.001f}, 0.098f * trichterScale, 0.005f, RPG_DUNKEL);         // innere Lippe
        b.zylinderZ({0.0f, y0, zEnde - 0.004f}, 0.080f * trichterScale, 0.006f, RPG_SCHWARZ, InstanzArt::Normal); // tiefe Düse
        if (schaft == "schaft_schwer") {
            // Zusätzlicher Verstärkungsring außen am schweren Auslass
            b.zylinderZ({0.0f, y0, rohrHinten - 0.075f}, 0.074f * trichterScale, 0.014f, STAHL_RING);
        }
    }

    // --- 4. Schwarzes Abzugsgehäuse mit Abzugsbügel, vorderem Holz-Pistolengriff & zweitem vertikalen Holzgriff ---
    const std::string& griff = form(Slot::Griff);
    const unsigned int griffF = griff == "griff_ergonomisch" ? 0x24272C : holzFarbe;
    const unsigned int griffD = griff == "griff_ergonomisch" ? 0x181A1E : holzDunkel;

    // 4a) Abzugsgehäuse fest ins Vorderrohr eingebettet (z = 0.148 .. 0.242, Oberkante tief im Rohr bei y = +0.006)
    b.stahl({0.0f, -0.022f, 0.195f}, {0.027f, 0.056f, 0.092f}, RPG_DUNKEL);
    // Charakteristische obere/untere Hahn- & Sicherungssporne hinten bündig aus dem Abzugsgehäuse (keine Luftspalte!)
    b.stahl({0.0f, -0.014f, 0.146f}, {0.015f, 0.012f, 0.024f}, RPG_STAHL, drehungX(-0.24f)); // oberer Spannhahn-Sporn
    b.stahl({0.0f, -0.043f, 0.147f}, {0.018f, 0.011f, 0.024f}, RPG_DUNKEL, drehungX(0.18f)); // unterer Gehäuse-Sporn
    // Quersicherung & Gehäuseschrauben auf beiden Seiten
    b.zylinderX({0.0f, -0.018f, 0.172f}, 0.007f, 0.032f, RPG_STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.036f, 0.218f}, 0.006f, 0.030f, RPG_STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.034f, 0.168f}, 0.005f, 0.029f, STAHL_RING);

    // Obere Abzugsbrücke fest am Rohr & am Abzugsgehäuse (trägt Abzug & Vorderende des Abzugsbügels ohne Luftspalt!)
    b.stahl({0.0f, -0.008f, 0.260f}, {0.020f, 0.020f, 0.056f}, RPG_DUNKEL);
    // Geschlossener, schlanker Abzugsbügel bündig vom Abzugsgehäuse vorn hoch in die obere Brücke (z = 0.236 .. 0.285)
    b.stahl({0.0f, -0.048f, 0.258f}, {0.010f, 0.0050f, 0.048f}, RPG_DUNKEL, drehungX(-0.04f)); // Unterbogen
    b.stahl({0.0f, -0.031f, 0.281f}, {0.010f, 0.038f, 0.0055f}, RPG_DUNKEL, drehungX(0.18f));  // Vorderbogen direkt in Brücke
    // Gebogener Abzug: ragt sauber von oben aus der Abzugsbrücke in den Bügel (kein Schweben!)
    b.blank({0.0f, -0.025f, 0.254f}, {0.005f, 0.026f, 0.007f}, RPG_STIFT, drehungX(-0.22f));

    // Vorderer Holz-Pistolengriff (fast senkrecht, fest im Metallkragen, zentrale Metallniete auf beiden Seiten!)
    const Mat4 griffNeig = drehungX(0.05f);
    b.stahl({0.0f, -0.051f, 0.190f}, {0.029f, 0.014f, 0.040f}, RPG_DUNKEL, griffNeig); // Metall-Kragen überlappt Gehäuse
    b.polymer({0.0f, -0.097f, 0.188f}, {0.027f, 0.092f, 0.037f}, griffF, griffNeig, Form::Fase);
    b.polymer({0.0f, -0.141f, 0.186f}, {0.025f, 0.009f, 0.035f}, griffD, griffNeig, Form::Fase); // Griffboden
    // Glänzende Griffschalen-Schraube (beidseitig mittig, genau wie im Referenzbild)
    b.zylinderX({0.0f, -0.096f, 0.188f}, 0.0065f, 0.0295f, BLANK_STAHL, InstanzArt::WaffenBlank);
    if (griff == "griffband") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.074f - 0.022f * static_cast<float>(i), 0.189f - 0.001f * static_cast<float>(i)},
                      {0.031f, 0.011f, 0.041f}, 0x9A8662, griffNeig, Form::Fase);
        }
    } else if (griff == "griff_schnellziel") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.074f - 0.022f * static_cast<float>(i), 0.189f - 0.001f * static_cast<float>(i)},
                      {0.031f, 0.010f, 0.041f}, 0xC83A28, griffNeig, Form::Fase);
        }
    } else if (griff == "griff_ergonomisch") {
        // Ergonomische Fingerrillen vorn am Polymergriff
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.076f - 0.020f * static_cast<float>(i), 0.207f},
                      {0.025f, 0.008f, 0.007f}, RPG_GUMMI, griffNeig, Form::Fase);
        }
    }

    // 4b) Zweiter vertikaler Holzgriff hinter dem Abzug (direkt vor dem Holzhitzeschutz, z = 0.022)
    b.stahl({0.0f, -0.011f, 0.022f}, {0.028f, 0.024f, 0.038f}, RPG_DUNKEL); // Montageblock tief im Kammerrohr
    b.polymer({0.0f, -0.066f, 0.022f}, {0.025f, 0.098f, 0.034f}, griffF, Mat4{}, Form::Fase);
    b.polymer({0.0f, -0.114f, 0.022f}, {0.023f, 0.008f, 0.032f}, griffD, Mat4{}, Form::Fase);
    b.zylinderX({0.0f, -0.066f, 0.022f}, 0.0062f, 0.0275f, BLANK_STAHL, InstanzArt::WaffenBlank);

    // --- 5. Kein Unterlauf: Die RPG-7 hat schon zwei Griffe, ein dritter ergibt keinen Sinn (Ammar, 30.11.2026). ---

    // --- 6. Seitenschiene (Laser / Taktik-Laser / Taschenlampe links am Vorderrohr) ---
    const std::string& seite = form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    modell.seitenschiene = {-0.044f, y0, 0.320f};
    if (!seite.empty()) {
        b.stahl({-0.029f, y0, 0.305f}, {0.018f, 0.016f, 0.076f}, RPG_DUNKEL);
        if (seite == "laser") {
            b.stahl({-0.045f, y0, 0.305f}, {0.022f, 0.024f, 0.068f}, RPG_STAHL);
            b.zylinderZ({-0.045f, y0, 0.341f}, 0.008f, 0.005f, 0xD83024, InstanzArt::Leuchtend);
            modell.seitenschiene = {-0.045f, y0, 0.346f};
        } else if (seite == "taktik_laser") {
            b.stahl({-0.044f, y0, 0.305f}, {0.019f, 0.021f, 0.062f}, 0x826842);
            b.zylinderZ({-0.044f, y0, 0.338f}, 0.008f, 0.005f, 0x38FF68, InstanzArt::Leuchtend);
            modell.seitenschiene = {-0.044f, y0, 0.342f};
        } else {
            b.zylinderZ({-0.047f, y0, 0.305f}, 0.025f, 0.088f, RPG_DUNKEL);
            b.zylinderZ({-0.047f, y0, 0.351f}, 0.021f, 0.005f, 0xFFF2CC, InstanzArt::Leuchtend);
            modell.seitenschiene = {-0.047f, y0, 0.355f};
        }
    }

    // --- 7. Mechanische Klappvisiere (Kimme & Korn auf Sockeln wie im Referenzbild) oder Optik ---
    const std::string& optik = form(Slot::Optik);
    const float kornZ = rohrVorn - 0.042f;

    // 7a) Vorderer Kornsockel (massiver dunkler Sockel mit Durchbrüchen auf dem Vorderrohr)
    b.stahl({0.0f, 0.048f, kornZ}, {0.022f, 0.014f, 0.056f}, RPG_DUNKEL);
    b.stahl({0.0f, 0.059f, kornZ - 0.016f}, {0.020f, 0.013f, 0.010f}, RPG_DUNKEL);
    b.stahl({0.0f, 0.059f, kornZ + 0.002f}, {0.020f, 0.013f, 0.010f}, RPG_DUNKEL);
    b.stahl({0.0f, 0.059f, kornZ + 0.020f}, {0.020f, 0.013f, 0.010f}, RPG_DUNKEL);
    b.stahl({0.0f, 0.065f, kornZ + 0.002f}, {0.0225f, 0.005f, 0.048f}, RPG_STAHL);

    if (optik.empty()) {
        // Hinterer Klappkimmen-Sockel über dem zweiten Holzgriff (langer dunkler Kastenblock wie im Referenzbild!)
        b.stahl({0.0f, 0.055f, 0.048f}, {0.024f, 0.020f, 0.068f}, RPG_DUNKEL);
        b.stahl({0.0f, 0.066f, 0.054f}, {0.022f, 0.009f, 0.046f}, RPG_STAHL);
        b.zylinderX({0.0f, 0.062f, 0.022f}, 0.006f, 0.027f, RPG_STIFT, InstanzArt::WaffenBlank); // Klappscharnier-Stift

        // Aufgeklappte hintere Leiter-Kimme am hinteren Ende des Sockels (z = 0.020, frei zentriert auf y = 0.092!)
        b.stahl({-0.0095f, 0.088f, 0.020f}, {0.0040f, 0.046f, 0.008f}, RPG_DUNKEL); // linker Rahmenholm
        b.stahl({0.0095f, 0.088f, 0.020f}, {0.0040f, 0.046f, 0.008f}, RPG_DUNKEL);  // rechter Rahmenholm
        b.stahl({0.0f, 0.110f, 0.020f}, {0.023f, 0.0045f, 0.009f}, RPG_DUNKEL);     // oberer Querriegel
        b.stahl({0.0f, 0.079f, 0.020f}, {0.022f, 0.0065f, 0.009f}, RPG_STAHL);      // Verstell-Schieber unter Visierlinie
        // Kimmenausschnitt-Wangen links/rechts (lassen genau die Mitte bei y = 0.092 frei fürs klare ADS!)
        b.stahl({-0.0052f, 0.087f, 0.020f}, {0.0045f, 0.009f, 0.006f}, RPG_DUNKEL);
        b.stahl({0.0052f, 0.087f, 0.020f}, {0.0045f, 0.009f, 0.006f}, RPG_DUNKEL);

        // Aufgeklapptes vorderes Korn (leicht nach hinten/oben geneigter Schutzarm genau wie auf dem Referenzbild!)
        const Mat4 kornArm = drehungX(-0.18f);
        b.stahl({-0.0085f, 0.084f, kornZ + 0.014f}, {0.0038f, 0.044f, 0.011f}, RPG_DUNKEL, kornArm);
        b.stahl({0.0085f, 0.084f, kornZ + 0.014f}, {0.0038f, 0.044f, 0.011f}, RPG_DUNKEL, kornArm);
        b.stahl({0.0f, 0.104f, kornZ + 0.010f}, {0.020f, 0.004f, 0.010f}, RPG_DUNKEL, kornArm); // kleine Korn-Haube
        // Leuchtendes / gut ablesbares Kornstängel-Zentrum genau auf Visierlinie y = 0.092 (fest im Sockel verankert)
        b.stahl({0.0f, 0.079f, kornZ + 0.015f}, {0.0028f, 0.024f, 0.005f}, RPG_STAHL, kornArm);
        b.teil({0.0f, 0.092f, kornZ + 0.013f}, {0.0028f, 0.0055f, 0.0045f}, 0xE6C254, Mat4{},
               InstanzArt::Leuchtend, Form::Quader);
        modell.visierHoehe = 0.092f;
    } else {
        // Eingeklapptes vorderes Korn (flach auf dem Sockel, damit das Sichtfeld der Optik frei bleibt)
        b.stahl({0.0f, 0.068f, kornZ - 0.006f}, {0.016f, 0.005f, 0.032f}, RPG_DUNKEL);
        // Seitenmontage-Brücke (PGO-7 / Picatinny-Schiene fest am Kammerrohr & unter jeder Optik!)
        b.stahl({-0.024f, 0.039f, 0.052f}, {0.012f, 0.042f, 0.074f}, RPG_DUNKEL);
        b.stahl({-0.010f, 0.058f, 0.052f}, {0.034f, 0.010f, 0.095f}, RPG_DUNKEL);
        b.stahl({0.0f, 0.064f, 0.055f}, {0.022f, 0.010f, 0.132f}, RPG_STAHL);
        if (optik == "rotpunkt") {
            const float oy = 0.088f;
            b.stahl({0.0f, 0.073f, 0.055f}, {0.030f, 0.012f, 0.052f}, RPG_DUNKEL);
            b.stahl({-0.016f, oy, 0.055f}, {0.0035f, 0.024f, 0.028f}, RPG_DUNKEL);
            b.stahl({0.016f, oy, 0.055f}, {0.0035f, 0.024f, 0.028f}, RPG_DUNKEL);
            b.stahl({0.0f, oy + 0.011f, 0.055f}, {0.032f, 0.0035f, 0.028f}, RPG_DUNKEL);
            modell.visierHoehe = oy;
        } else if (optik == "holo") {
            const float oy = 0.090f;
            b.stahl({0.0f, 0.073f, 0.055f}, {0.032f, 0.014f, 0.064f}, RPG_DUNKEL);
            b.stahl({-0.015f, oy, 0.045f}, {0.004f, 0.026f, 0.032f}, RPG_STAHL);
            b.stahl({0.015f, oy, 0.045f}, {0.004f, 0.026f, 0.032f}, RPG_STAHL);
            b.stahl({0.0f, oy + 0.012f, 0.045f}, {0.032f, 0.004f, 0.032f}, RPG_STAHL);
            modell.visierHoehe = oy;
        } else if (optik == "waermebild") {
            const float oy = 0.100f;
            b.stahl({0.0f, 0.074f, 0.055f}, {0.026f, 0.016f, 0.096f}, RPG_DUNKEL); // Montagefuß ohne Luftspalt
            b.polymer({0.0f, oy, 0.055f}, {0.048f, 0.046f, 0.138f}, 0x2F3A33);
            b.zylinderZ({0.0f, oy, 0.128f}, 0.040f, 0.014f, 0x4E2E68, InstanzArt::Glas);
            b.zylinderZ({0.0f, oy, -0.018f}, 0.034f, 0.014f, RPG_GUMMI, InstanzArt::WaffenPolymer);
            modell.visierHoehe = oy;
        } else {
            // Klassische PGO-7 / 2.5x Zieloptik mit festen Montageringen, Gummimuschel & Verstellturm
            const float oy = 0.100f;
            b.stahl({0.0f, 0.080f, 0.020f}, {0.020f, 0.026f, 0.016f}, RPG_DUNKEL); // hinterer Montagering
            b.stahl({0.0f, 0.080f, 0.090f}, {0.020f, 0.026f, 0.016f}, RPG_DUNKEL); // vorderer Montagering
            b.zylinderZ({0.0f, oy, 0.055f}, 0.034f, 0.142f, RPG_DUNKEL);
            b.zylinderZ({0.0f, oy, 0.130f}, 0.044f, 0.032f, RPG_DUNKEL);
            b.zylinderZ({0.0f, oy, 0.147f}, 0.036f, 0.005f, GLAS, InstanzArt::Glas);
            b.zylinderZ({0.0f, oy, -0.020f}, 0.038f, 0.028f, RPG_GUMMI, InstanzArt::WaffenPolymer);
            b.zylinderY({0.0f, oy + 0.022f, 0.055f}, 0.016f, 0.014f, RPG_STAHL);
            modell.visierHoehe = oy;
        }
    }

    // --- 8. Markanter olivgrüner PG-7V-Gefechtskopf (verschwindet beim Abschuss, wird beim Nachladen von vorn eingeschoben) ---
    const bool raketeSichtbar = !haltung.magazinWeg;
    const float einschub = std::clamp(haltung.magazinTief, 0.0f, 1.0f) * 0.34f;
    const float anheben = haltung.patrone >= 0.0f ? std::clamp(haltung.patrone, 0.0f, 1.0f) : 0.0f;
    if (raketeSichtbar) {
        const float kopfZ = rohrVorn + einschub;
        const bool imEinschub = einschub > 0.005f || anheben > 0.005f;
        if (imEinschub) {
            b.aktiverHinweis = TEIL_DARF_SCHWEBEN;
            if (anheben > 0.001f) {
                const Vec3 pivot{0.0f, y0, kopfZ + 0.095f};
                const Vec3 versatz{-0.16f * anheben, -0.22f * anheben, -0.04f * anheben};
                b.setze(verschiebung(pivot + versatz) * drehungY(0.28f * anheben) * drehungX(0.32f * anheben) *
                        verschiebung(pivot * -1.0f));
            }
        }
        const std::string& munId = idVon(Slot::Munition);
        const bool tandem = munId == "rakete_tandem";
        const bool thermobar = munId == "rakete_thermobar";
        const bool schnell = munId == "rakete_schnell";

        const unsigned int kopfFarbe = tandem ? 0x2A3035 : (thermobar ? 0x5E3E2E : (schnell ? 0x354D66 : OLIV_KOPF));
        const unsigned int kopfHals = tandem ? 0x22262B : (thermobar ? 0x463024 : (schnell ? 0x293B4E : OLIV_KOPF_DUNKEL));
        const unsigned int bandFarbe = tandem ? 0xE2AE28 : (thermobar ? 0xE85828 : (schnell ? 0x6CB6F0 : 0u));
        const float maxD = thermobar ? 0.104f : (schnell ? 0.078f : 0.092f);

        // Hinterer Treibladungs-Schaft: im Ruhezustand kompakt im Rohr; beim Nachladen langer PG-7V-Treibsatz mit
        // angelegten Stabilisierungsflossen, der sichtbar Stück für Stück in die Mündung geschoben wird.
        if (imEinschub) {
            const float schaftHinten = std::max(kopfZ - 0.28f, rohrHinten + 0.10f);
            const float schaftLen = std::max(0.05f, kopfZ - schaftHinten);
            b.zylinderZ({0.0f, y0, kopfZ - 0.5f * schaftLen + 0.01f}, 0.031f, schaftLen + 0.02f, kopfHals);
            const float heckZ = kopfZ - 0.245f;
            if (heckZ > rohrVorn - 0.015f || anheben > 0.05f) {
                b.zylinderZ({0.0f, y0, heckZ}, 0.036f, 0.042f, RPG_DUNKEL);
                for (int i = 0; i < 4; ++i) {
                    const float w = static_cast<float>(i) * 0.5f * PI;
                    const float fx = std::cos(w) * 0.017f;
                    const float fy = std::sin(w) * 0.017f;
                    b.stahl({fx, y0 + fy, heckZ - 0.008f}, {0.004f, 0.011f, 0.048f}, STAHL_RING, drehungZ(w), Form::Quader);
                }
            }
        } else {
            b.zylinderZ({0.0f, y0, kopfZ - 0.010f}, 0.036f, 0.050f, kopfHals);
        }
        // Gerippter Übergangskragen direkt vor der Mündung (wie die Düsen-Rillen im Referenzbild)
        b.zylinderZ({0.0f, y0, kopfZ + 0.012f}, 0.046f, 0.016f, kopfHals);
        konusZ(b, y0, kopfZ + 0.018f, 0.044f, kopfZ + 0.052f, 0.052f, 4, kopfFarbe);
        // Vier kleine schräge Schubdüsen-Rippen am Raketenhals
        for (int i = 0; i < 4; ++i) {
            const float w = static_cast<float>(i) * 0.5f * PI + 0.25f * PI;
            const float rx = std::cos(w) * 0.023f;
            const float ry = std::sin(w) * 0.023f;
            b.stahl({rx, y0 + ry, kopfZ + 0.024f}, {0.0055f, 0.0055f, 0.026f}, kopfHals, drehungZ(w), Form::Quader);
        }

        if (thermobar) {
            // TBG-7V: breiterer zylindrischer Thermobar-Sprengkopf mit abgerundeter Nase & orangem Kennband
            konusZ(b, y0, kopfZ + 0.050f, 0.052f, kopfZ + 0.112f, maxD, 10, kopfFarbe);
            b.zylinderZ({0.0f, y0, kopfZ + 0.185f}, maxD, 0.148f, kopfFarbe);
            b.zylinderZ({0.0f, y0, kopfZ + 0.155f}, maxD + 0.003f, 0.016f, bandFarbe);
            konusZ(b, y0, kopfZ + 0.258f, maxD, kopfZ + 0.326f, 0.022f, 12, kopfFarbe);
            b.zylinderZ({0.0f, y0, kopfZ + 0.338f}, 0.017f, 0.020f, BLANK_STAHL, InstanzArt::WaffenBlank);
        } else {
            // Klassische PG-7V-Doppelkonus-Form (seidenglattes Heck, breite Schulter, lange spitze Nase!)
            konusZ(b, y0, kopfZ + 0.050f, 0.051f, kopfZ + 0.168f, maxD, 14, kopfFarbe);
            // Schmaler Äquator-Ring (dezente Trennfuge beim Standard-PG-7V, farbiges Band bei Spezialmunition)
            b.zylinderZ({0.0f, y0, kopfZ + 0.174f}, maxD, 0.016f, kopfFarbe);
            if (bandFarbe != 0u) {
                b.zylinderZ({0.0f, y0, kopfZ + 0.174f}, maxD + 0.003f, 0.013f, bandFarbe);
            } else {
                b.zylinderZ({0.0f, y0, kopfZ + 0.174f}, maxD + 0.0012f, 0.004f, kopfHals);
            }
            // Langer, spitz zulaufender Vorderkonus (16 glatte Stufen für messerscharfe Low-Poly-Silhouette)
            konusZ(b, y0, kopfZ + 0.182f, maxD, kopfZ + 0.340f, 0.014f, 16, kopfFarbe);

            if (tandem) {
                // Zweistufige PG-7VR-Tandem-Vorladung an der Spitze
                b.zylinderZ({0.0f, y0, kopfZ + 0.356f}, 0.036f, 0.038f, RPG_DUNKEL);
                b.zylinderZ({0.0f, y0, kopfZ + 0.364f}, 0.0375f, 0.007f, bandFarbe);
                konusZ(b, y0, kopfZ + 0.374f, 0.034f, kopfZ + 0.400f, 0.013f, 6, RPG_DUNKEL);
                b.zylinderZ({0.0f, y0, kopfZ + 0.407f}, 0.011f, 0.014f, BLANK_STAHL, InstanzArt::WaffenBlank);
            } else {
                // Schlanker silber-metallischer Piezo-Aufschlagzünder ganz vorn an der Spitze (exakt wie im Referenzbild!)
                b.zylinderZ({0.0f, y0, kopfZ + 0.343f}, 0.0145f, 0.007f, STAHL_RING);
                b.zylinderZ({0.0f, y0, kopfZ + 0.352f}, 0.0118f, 0.014f, BLANK_STAHL, InstanzArt::WaffenBlank);
                b.zylinderZ({0.0f, y0, kopfZ + 0.360f}, 0.0078f, 0.006f, BLANK_STAHL, InstanzArt::WaffenBlank);
            }
        }
        b.zuruecksetzen();
        b.aktiverHinweis = TEIL_STANDARD;
    }

    // --- 9. Anhänger links an der vorderen Hitzeschutz-Schelle (falls bestückt) ---
    // Der gemeinsame Anhänger aller Waffen (inkl. aller Trophäen); seine Öse sitzt genau an der RPG-Öse.
    if (const AttachmentWerte* anh = slots[static_cast<int>(Slot::Anhaenger)]) {
        b.setze(versetze(ANHAENGER_OESE_M4, RPG_ANHAENGER_OESE));
        zeichneAnhaenger(b, anh->modell, anh->hatFarbe ? anh->farbe : 0xD4AF37u, haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
        b.zuruecksetzen();
    }

    // --- 10. Hände & Unterarme (in der 1.-Person-Ansicht, nicht in der Werkbank) ---
    if (haltung.haende) {
        // Rechte Hand am vorderen Holz-Pistolengriff (Abzugshand, z = 0.188)
        b.polymer({0.008f, -0.095f, 0.190f}, {0.044f, 0.066f, 0.050f}, HANDSCHUH, drehungX(0.06f));
        b.polymer({0.028f, -0.092f, 0.196f}, {0.008f, 0.042f, 0.022f}, KNOECHEL, drehungX(0.06f));
        b.polymer({0.096f, -0.172f, 0.042f}, {0.062f, 0.062f, 0.31f}, AERMEL, drehungY(-0.34f) * drehungX(-0.32f));
        b.polymer({0.046f, -0.128f, 0.132f}, {0.058f, 0.058f, 0.042f}, MANSCHETTE, drehungY(-0.34f) * drehungX(-0.32f));

        // Linke Hand am zweiten vertikalen Holzgriff (z = 0.022).
        // Beim Nachladen holt sie die neue Rakete von links unten und schiebt sie gerade von vorn ins Rohr.
        const Vec3 linksZiel{-0.012f, -0.070f, 0.022f};
        Vec3 handLinks = linksZiel;
        float ladeHandAnteil = 0.0f;
        if (haltung.handTief >= 0.0f) {
            ladeHandAnteil = std::clamp(haltung.handTief, 0.0f, 1.0f);
            const Vec3 raketeGriff =
                Vec3{-0.032f, y0 - 0.032f, rohrVorn + einschub + 0.145f} +
                Vec3{-0.16f * anheben, -0.22f * anheben, -0.04f * anheben};
            handLinks = mische(linksZiel, raketeGriff, ladeHandAnteil);
        } else if (haltung.magazinTief > 0.001f) {
            ladeHandAnteil = std::clamp(haltung.magazinTief, 0.0f, 1.0f);
            handLinks = mische(linksZiel, Vec3{-0.014f, -0.018f, rohrVorn - 0.02f}, ladeHandAnteil);
        }
        b.polymer(handLinks, {0.046f, 0.062f, 0.056f}, HANDSCHUH, drehungX(0.04f));
        b.polymer(handLinks + Vec3{-0.022f, 0.004f, 0.006f}, {0.009f, 0.042f, 0.026f}, KNOECHEL, drehungX(0.04f));
        if (ladeHandAnteil > 0.001f) {
            // Natürlicher gebeugter Arm (Oberarm + Unterarm + Manschette), damit er beim weiten Vorgreifen
            // an die Mündung nicht wie ein langer starrer Balken wirkt.
            auto armSegment = [&](Vec3 a, Vec3 c, float dicke, unsigned int farbe) {
                const Vec3 d = c - a;
                const float len = std::max(laenge(d), 0.04f);
                const Vec3 dir = d * (1.0f / len);
                const Mat4 dreh = drehungY(std::atan2(dir.x, dir.z)) * drehungX(-std::asin(std::clamp(dir.y, -1.0f, 1.0f)));
                b.polymer((a + c) * 0.5f, {dicke, dicke, len + 0.025f}, farbe, dreh);
                return std::pair<Vec3, Mat4>{dir, dreh};
            };
            const Vec3 schulterL{-0.26f, -0.34f, -0.14f};
            const Vec3 ellbogenRuhe = handLinks + Vec3{-0.156f, -0.176f, -0.300f};
            const Vec3 ellbogenLaden = (schulterL + handLinks) * 0.5f + Vec3{-0.08f, -0.12f, -0.02f};
            const Vec3 ellbogen = mische(ellbogenRuhe, ellbogenLaden, ladeHandAnteil);
            armSegment(schulterL, ellbogen, 0.064f, AERMEL);
            const auto [uDir, uDreh] = armSegment(ellbogen, handLinks, 0.056f, AERMEL);
            b.polymer(handLinks - uDir * 0.048f, {0.060f, 0.060f, 0.040f}, MANSCHETTE, uDreh);
        } else {
            b.polymer(handLinks + Vec3{-0.078f, -0.088f, -0.150f}, {0.060f, 0.060f, 0.29f}, AERMEL,
                      drehungY(0.36f) * drehungX(-0.36f));
            b.polymer(handLinks + Vec3{-0.036f, -0.042f, -0.065f}, {0.056f, 0.056f, 0.040f}, MANSCHETTE,
                      drehungY(0.36f) * drehungX(-0.36f));
        }
    }

    modell.muendung = {0.0f, y0, rohrVorn + 0.015f};
    modell.auswurf = {0.0f, y0, rohrHinten - 0.165f};
}

} // namespace milly
