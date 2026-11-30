#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 13. P90 (FN Herstal PDW, Bullpup): mattschwarzes Polymer-Chassis mit zwei
//     gerundeten Daumenloch-Bögen & Fingerstopp, geschwungener vorderer
//     Optikbrücke mit Picatinny-Schiene & Fenster, bündigem rauchgetöntem
//     50-Schuss-Obermagazin mit sichtbaren Messingpatronen & Schrägkompensator
// ---------------------------------------------------------------------------

namespace p90 {
const float LAUF_Y = 0.015f, LAUF_ANFANG = 0.210f;
const Vec3 OPTIK{0.0f, 0.0955f, 0.130f};
const Vec3 SEITE{-0.0245f, 0.074f, 0.148f};
const Vec3 MARKE{-0.025f, 0.008f, 0.005f};
const Vec3 ANHAENGER{-0.026f, -0.024f, -0.155f};
} // namespace p90

void baueP90(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    unsigned int kunststoff = 0x26292E, gehaeuse = 0x1E2025;
    if (getarnt) {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const unsigned int kunststoffHell = getarnt ? b.ton(kunststoff, 0.90f) : 0x2E3238;
    const unsigned int fuge = getarnt ? SCHWARZ : 0x15171A;
    const bool kaliber = !t.form(Slot::UmbauKit).empty();

    // Helfer: weicher gebogener Polymer-Steg entlang einer Punktkette (für die beiden ikonischen P90-Bögen!)
    auto bogen = [&](std::initializer_list<Vec3> punkte, float breite, float dicke, unsigned int farbe) {
        Vec3 prev{};
        bool erster = true;
        for (Vec3 p : punkte) {
            if (!erster) {
                b.strebe(prev, p, breite, dicke, farbe, InstanzArt::WaffenPolymer);
                b.zylinderX(p, dicke * 0.98f, breite * 0.98f, farbe, InstanzArt::WaffenPolymer);
            } else {
                b.zylinderX(p, dicke * 0.98f, breite * 0.98f, farbe, InstanzArt::WaffenPolymer);
                erster = false;
            }
            prev = p;
        }
    };
    auto schraube = [&](float y, float z) {
        b.zylinderX({0.0f, y, z}, 0.0072f, 0.0492f, DUNKEL);
        b.zylinderX({0.0f, y, z}, 0.0036f, 0.0500f, STIFT, InstanzArt::WaffenBlank);
    };

    // --- 1) Durchgehendes Obergehäuse & geschwungener Bullpup-Hinterschaft ------
    const std::string& schaft = t.form(Slot::Schaft);
    const float schaftExtra = schaft == "schaft_schwer"
                                  ? 0.032f
                                  : (schaft == "schaft_leicht" ? -0.022f : (schaft == "schaft_sturm" ? -0.028f : 0.0f));
    const float schaftHinten = -0.222f - schaftExtra;
    const float schaftMitte = 0.5f * (-0.094f + schaftHinten);
    const float schaftLaenge = -0.094f - schaftHinten;

    // Mittlerer Polymer-Rücken unter dem Magazin (bis vorn zur Mündungsstirn)
    b.polymer({0.0f, 0.008f, 0.056f}, {0.048f, 0.032f, 0.308f}, kunststoff);
    // Seitliche Magazin-Führungswangen (rahmen das Obermagazin bündig ein!)
    for (float seite : {-1.0f, 1.0f}) {
        b.polymer({seite * 0.0222f, 0.0275f, -0.015f}, {0.0046f, 0.011f, 0.168f}, kunststoff);
    }
    // Hinterer Bullpup-Kolbenblock: eleganter, geschlossener Wangenrücken + tiefer Unterblock (nahtlos!)
    b.polymer({0.0f, 0.019f, schaftMitte}, {0.048f, 0.048f, schaftLaenge}, kunststoff);
    // Dezent abgerundeter Wangenrücken oben am Hinterschaft (bündig, leicht ansteigend nach hinten)
    b.polymer({0.0f, 0.043f, schaftMitte - 0.004f}, {0.040f, 0.008f, schaftLaenge - 0.004f}, kunststoffHell,
              drehungX(-0.025f));
    b.polymer({0.0f, -0.038f, schaftMitte}, {0.046f, 0.072f, schaftLaenge}, kunststoff);
    // Weicher, spitzenfreier Übergang vom Kolben nach vorn um die hintere Daumenloch-Kurve!
    b.polymer({0.0f, -0.024f, -0.082f}, {0.045f, 0.044f, 0.032f}, kunststoff);
    b.zylinderX({0.0f, -0.044f, -0.078f}, 0.036f, 0.045f, kunststoff, InstanzArt::WaffenPolymer);
    // Untere Riemenöse / Ausschnitt hinten unten am Schaft
    b.teil({0.0f, -0.0695f, schaftHinten + 0.024f}, {0.0475f, 0.0065f, 0.024f}, SCHWARZ, Mat4{}, InstanzArt::Normal);

    // Gerippte Gummi-Schaftkappe hinten (bündig geschlossen ohne Spalt!)
    b.polymer({0.0f, -0.014f, schaftHinten - 0.006f}, {0.0485f, 0.122f, 0.018f}, GUMMI);
    for (int i = 0; i < 6; ++i) {
        b.polymer({0.0f, -0.064f + 0.020f * static_cast<float>(i), schaftHinten - 0.0155f}, {0.041f, 0.0045f, 0.003f},
                  SCHWARZ, Mat4{}, Form::Quader);
    }
    if (schaft == "schaft_schwer") {
        // Erhöhte Wangenauflage für den schweren Präzisionsschaft
        b.polymer({0.0f, 0.056f, schaftMitte}, {0.042f, 0.016f, schaftLaenge - 0.025f}, GUMMI);
    }

    // Feine horizontale Spritzguss-Trennnaht + FN-Seitenprägung + versenkte Torx-Schrauben (Referenz-Details!)
    b.teil({0.0f, -0.0065f, 0.5f * (schaftHinten + 0.210f)}, {0.0492f, 0.0016f, 0.210f - schaftHinten - 0.004f}, fuge,
           Mat4{}, InstanzArt::Normal);
    for (float seite : {-1.0f, 1.0f}) {
        // Vertieftes Schriftfeld unter dem Magazin („FN HERSTAL BELGIUM“)
        b.polymer({seite * 0.0243f, 0.0115f, -0.012f}, {0.0018f, 0.0115f, 0.098f}, kunststoffHell, Mat4{}, Form::Quader);
        b.teil({seite * 0.0245f, 0.0055f, -0.012f}, {0.0014f, 0.0014f, 0.096f}, fuge, Mat4{}, InstanzArt::Normal);
        // Rundes FN-Medaillon-Feld hinter dem Daumenloch
        b.zylinderX({seite * 0.0235f, -0.036f, -0.088f}, 0.024f, 0.0022f, kunststoffHell, InstanzArt::WaffenPolymer);
    }
    schraube(0.026f, -0.156f);
    schraube(0.016f, -0.208f);
    schraube(-0.052f, -0.118f);
    schraube(-0.064f, -0.180f);
    schraube(-0.018f, 0.200f);
    schraube(-0.018f, 0.156f);
    schraube(-0.018f, 0.056f);
    schraube(-0.072f, 0.118f);
    schraube(-0.070f, 0.028f);
    schraube(-0.074f, -0.026f);

    // --- 2) Ergonomischer Doppel-Daumenloch-Unterrahmen (kräftige weiche P90-Bögen!) -
    // Vorderer vertikaler Fingerstopp direkt unter der Mündung + weiche Fingerkehle
    b.polymer({0.0f, -0.034f, 0.199f}, {0.044f, 0.056f, 0.022f}, kunststoff);
    b.polymer({0.0f, -0.018f, 0.175f}, {0.044f, 0.028f, 0.038f}, kunststoff);
    b.polymer({0.0f, -0.026f, 0.164f}, {0.044f, 0.030f, 0.024f}, kunststoff); // bündiger Bogenanschluss vorn
    b.keil({0.0f, -0.036f, 0.185f}, {0.043f, 0.018f, 0.014f}, kunststoff, drehungZ(PI), InstanzArt::WaffenPolymer);
    // Kräftiger gerundeter vorderer Abzugsbügel-Bogen (erster Ausschnitt: satter runder Bauch wie im Foto!)
    bogen({{0.0f, -0.028f, 0.160f},
           {0.0f, -0.052f, 0.154f},
           {0.0f, -0.074f, 0.138f},
           {0.0f, -0.083f, 0.114f},
           {0.0f, -0.081f, 0.094f}},
          0.044f, 0.025f, kunststoff);
    // Saubere vertikale Hinterwand des vorderen Bügels + bündige Abzugs-/Wahlrad-Aufnahme (kein Luftspalt!)
    b.polymer({0.0f, -0.064f, 0.092f}, {0.043f, 0.038f, 0.022f}, kunststoff, drehungX(-0.14f));
    b.polymer({0.0f, -0.050f, 0.088f}, {0.044f, 0.020f, 0.034f}, kunststoff); // feste Wahlrad-Konsole direkt unter Abzug
    b.polymer({0.0f, -0.026f, 0.078f}, {0.044f, 0.042f, 0.032f}, kunststoff); // bündiges Abzugsgehäuse zwischen Griff & Abzug!

    // Mittlerer ergonomischer Pistolengriff-Steg zwischen den beiden Ausschnitten (kräftig & rund!)
    const Mat4 griffNeig = drehungX(0.32f);
    b.polymer({0.0f, -0.036f, 0.055f}, {0.044f, 0.070f, 0.040f}, kunststoff, griffNeig);
    b.zylinderX({0.0f, -0.014f, 0.068f}, 0.026f, 0.043f, kunststoff, InstanzArt::WaffenPolymer); // runde Kehle vorn
    b.zylinderX({0.0f, -0.015f, 0.036f}, 0.026f, 0.043f, kunststoff, InstanzArt::WaffenPolymer); // runde Daumenkehle

    // Kräftiger geschwungener hinterer Daumenloch-Bogen (fließt nahtlos in den Kolben!)
    bogen({{0.0f, -0.058f, 0.058f},
           {0.0f, -0.072f, 0.036f},
           {0.0f, -0.082f, 0.004f},
           {0.0f, -0.080f, -0.028f},
           {0.0f, -0.068f, -0.060f},
           {0.0f, -0.054f, -0.086f}},
          0.044f, 0.026f, kunststoff);

    // Authentischer P90-Schiebeabzug: sitzt bündig im Gehäuse (oben im Oberbau, hinten im Griffgehäuse, unten
    // direkt über der horizontalen Feuerwahlscheibe – wie im P90-Referenzbild, null Schweben!)
    const unsigned int abzugFarbe = t.form(Slot::Abzug) == "abzug_match" ? 0xC43A2E : DUNKEL;
    b.polymer({0.0f, -0.023f, 0.095f}, {0.015f, 0.036f, 0.024f}, abzugFarbe); // fester Abzugskörper bis ins Obergehäuse
    b.zylinderX({0.0f, -0.024f, 0.100f}, 0.027f, 0.015f, abzugFarbe, InstanzArt::WaffenPolymer); // gerundete P90-Abzugszunge
    // Dunkler Führungsschlitz direkt unter dem Abzug + gerippte horizontale P90-Feuerwahlscheibe (S / 1 / A)!
    b.teil({0.0f, -0.0435f, 0.096f}, {0.0450f, 0.0095f, 0.020f}, fuge, Mat4{}, InstanzArt::Normal);
    const unsigned int wahlFarbe = t.form(Slot::Abzug) == "abzug_umbau" ? GELB : 0x1D2025;
    b.stahl({0.0f, -0.0435f, 0.101f}, {0.036f, 0.0075f, 0.022f}, wahlFarbe);
    for (int i = 0; i < 4; ++i) {
        b.teil({0.0f, -0.0435f, 0.095f + 0.0042f * static_cast<float>(i)}, {0.0372f, 0.0068f, 0.0014f}, SCHWARZ,
               Mat4{}, InstanzArt::Normal);
    }

    // Griff-Attachments sauber am mittleren Pistolengriff-Steg
    if (t.form(Slot::Griff) == "griffband") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.022f - 0.016f * static_cast<float>(i), 0.058f - 0.005f * static_cast<float>(i)},
                      {0.047f, 0.009f, 0.042f}, 0x8F7F5E, griffNeig);
        }
    } else if (t.form(Slot::Griff) == "griff_schnellziel") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.022f - 0.016f * static_cast<float>(i), 0.058f - 0.005f * static_cast<float>(i)},
                      {0.047f, 0.0085f, 0.042f}, 0xC83A28, griffNeig);
        }
    } else if (t.form(Slot::Griff) == "griff_ergonomisch") {
        b.polymer({0.0f, -0.036f, 0.053f}, {0.0485f, 0.060f, 0.042f}, GUMMI, griffNeig);
    }

    // Hülsenauswurf nach unten hinten (P90-Markenzeichen!)
    modell.auswurf = {0.0f, -0.075f, -0.140f};
    b.teil({0.0f, -0.0745f, -0.140f}, {0.024f, 0.002f, 0.056f}, SCHWARZ, Mat4{}, InstanzArt::Normal);

    // --- 3) Ikonische vordere Optikbrücke mit Picatinny-Schiene, Fenster & Schrägstrebe ---
    const unsigned int brueckeFarbe = getarnt ? gehaeuse : 0x23262B;
    // Vorderer aufrechter Brückenpfeiler direkt über der Mündung (vorn oben abgeschrägt!)
    b.stahl({0.0f, 0.052f, 0.194f}, {0.040f, 0.062f, 0.026f}, brueckeFarbe);
    b.keil({0.0f, 0.082f, 0.196f}, {0.038f, 0.018f, 0.022f}, brueckeFarbe, drehungY(PI)); // schräge Frontnase
    // Vertiefte Seiten-Tasche am vorderen Brückenblock (wie im Referenzfoto!)
    for (float seite : {-1.0f, 1.0f}) {
        b.teil({seite * 0.0202f, 0.044f, 0.194f}, {0.0018f, 0.024f, 0.015f}, fuge, Mat4{}, InstanzArt::Normal);
    }
    // Waagerechter Hauptträger der Optikbrücke (vorderer geschlossener Teil: z = 0.100 .. 0.192)
    b.stahl({0.0f, 0.075f, 0.146f}, {0.038f, 0.026f, 0.092f}, brueckeFarbe);
    // Seitliche Ausfräsung + Front-Seitenrail-Klemme links/rechts (Referenzfoto!)
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.0205f, 0.074f, 0.144f}, {0.0045f, 0.014f, 0.072f}, getarnt ? gehaeuse : 0x2B2F36);
        b.teil({seite * 0.0228f, 0.074f, 0.136f}, {0.0016f, 0.0055f, 0.044f}, fuge, Mat4{}, InstanzArt::Normal);
        // Quadratischer Seitenrail-Klemmblock vorn mit Schraube
        b.stahl({seite * 0.0218f, 0.074f, 0.174f}, {0.0065f, 0.016f, 0.018f}, DUNKEL);
        b.zylinderX({seite * 0.0252f, 0.074f, 0.174f}, 0.0072f, 0.002f, STIFT, InstanzArt::WaffenBlank);
    }
    // Durchgehende obere Brückenleiste ÜBER das offene hintere Fenster hinweg (z = 0.066 .. 0.196)!
    b.stahl({0.0f, 0.0895f, 0.131f}, {0.026f, 0.0075f, 0.130f}, DUNKEL);
    // 12 scharfe Picatinny-Kerben auf der langen Oberschiene
    for (float z = 0.070f; z <= 0.188f; z += 0.0102f) {
        b.stahl({0.0f, 0.0942f, z}, {0.021f, 0.0036f, 0.0056f}, 0x2E3238, Mat4{}, Form::Quader);
    }
    // Unterer Rahmensteg unter dem offenen hinteren Brücken-Fenster (z = 0.068 .. 0.104)
    b.stahl({0.0f, 0.064f, 0.086f}, {0.034f, 0.0075f, 0.038f}, brueckeFarbe, drehungX(-0.08f));
    // Markante schräge hintere Brücken-Strebe: bündig an der Oberschiene, schwingt ÜBER dem Magazin ins Gehäuse!
    for (float seite : {-1.0f, 1.0f}) {
        b.strebe({seite * 0.0245f, 0.084f, 0.069f}, {seite * 0.0245f, 0.018f, 0.046f}, 0.0058f, 0.022f, brueckeFarbe);
        // Unterer Flansch der Brücke, greift sauber ins Gehäuse
        b.stahl({seite * 0.0245f, 0.020f, 0.048f}, {0.0062f, 0.018f, 0.034f}, brueckeFarbe);
    }
    // Oberer Querbügel der schrägen Strebe (verbindet links & rechts über dem Magazin, bündig unter Schiene!)
    b.strebe({0.0f, 0.085f, 0.069f}, {0.0f, 0.063f, 0.060f}, 0.045f, 0.009f, brueckeFarbe);

    if (kaliber) {
        // Bronze-Akzentleiste an der Brücke beim Kaliber-Umbau
        b.stahl({0.0f, 0.074f, 0.136f}, {0.0435f, 0.0065f, 0.048f}, BRONZE);
    }

    // Niedriger beidseitiger Spannhebel in der vorderen Führungsschiene (unter dem Magazin!)
    const float spZ = 0.172f - 0.042f * std::max(haltung.verschluss, haltung.spannhebel);
    for (float seite : {-1.0f, 1.0f}) {
        b.teil({seite * 0.0242f, 0.010f, 0.146f}, {0.0018f, 0.0085f, 0.080f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.stahl({seite * 0.0268f, 0.010f, spZ}, {0.0085f, 0.0115f, 0.016f}, DUNKEL);
        b.zylinderX({seite * 0.0282f, 0.010f, spZ + 0.005f}, 0.011f, 0.0075f, 0x2C3036);
    }

    // --- 4) Rauchgetöntes horizontales 50-Schuss-Obermagazin mit SICHTBAREN Messingpatronen! ---
    // Authentisches P90-Nachladen: hinten entriegeln, Heck leicht anheben (Front bleibt unter der Optikbrücke!)
    // und das Magazin NACH HINTEN Richtung Spieler/Schaft herausziehen – beim Einsetzen umgekehrt von hinten
    // nach vorn unter die Brücke einschieben und vorn/hinten sauber einrasten.
    const float tief = haltung.magazinTief;
    const bool langMag = t.form(Slot::Magazin) == "magazin_erweitert";
    const bool kurzMag = t.form(Slot::Magazin) == "magazin_kompakt";
    const float magVorn = 0.180f; // bündig bis an den vorderen Brückenpfeiler wie im Referenzfoto!
    const float magHinten = langMag ? -0.132f : (kurzMag ? -0.064f : -0.104f);
    const float magL = magVorn - magHinten;
    const float magMitteZ = 0.5f * (magVorn + magHinten);
    const float magY = 0.0395f;
    const float magHeb = sanft(tief / 0.25f);
    const float magZug = sanft((tief - 0.14f) / 0.86f);
    const float magFrei = sanft((tief - 0.56f) / 0.44f);
    const Vec3 magDrehpunkt{0.0f, magY, magVorn - 0.016f};
    const Vec3 magVersatz{-0.026f * magFrei, 0.004f * magHeb + 0.015f * magFrei, -0.255f * magZug};
    const float magKipp = 0.085f * magHeb + 0.045f * magFrei; // hebt das Magazin-Heck leicht an, Nase bleibt tief!
    const Mat4 magLage = verschiebung(magDrehpunkt + magVersatz) * drehungY(-0.08f * magFrei) * drehungX(magKipp) *
                         verschiebung(-magDrehpunkt);
    if (!haltung.magazinWeg) {
        if (tief > 0.0f) b.setze(magLage);
        const unsigned int magRauch = 0x4A4033;      // rauchgetöntes Braun-Grau-Polymer (Referenzfoto!)
        const unsigned int magKern = 0x262018;       // dunkler getönter Magazin-Innenraum
        const unsigned int messing = 0xC89638;       // goldene 5,7x28-mm-Messinghülsen
        const unsigned int kupfer =
            t.hat(Slot::Munition) ? t.farbeVon(Slot::Munition, 0xB86834) : 0xB86834; // Kupfer-Geschossspitzen!

        // Dunkler Rauch-Innenkern (hinter den Patronen, erzeugt optische Tiefe!)
        b.polymer({0.0f, magY, magMitteZ - 0.004f}, {0.027f, 0.0185f, magL - 0.020f}, magKern, Mat4{}, Form::Quader);
        // Rauchgetönter Boden & vordere geschlossene Feder-Kappe + hinterer Dreh-Zuführturm!
        b.polymer({0.0f, magY - 0.0110f, magMitteZ}, {0.041f, 0.0045f, magL}, magRauch);
        b.polymer({0.0f, magY, magVorn - 0.018f}, {0.0415f, 0.0245f, 0.036f}, magRauch);
        b.polymer({0.0f, magY + 0.003f, magVorn - 0.024f}, {0.0424f, 0.0085f, 0.018f}, 0x62584A, Mat4{},
                  Form::Quader); // heller Polymer-Zubringer vorn!
        // Runder hinterer Dreh-Zuführkopf (ikonisches P90-Magazindetail!)
        b.zylinderY({0.0f, magY + 0.0005f, magHinten + 0.018f}, 0.0415f, 0.0245f, 0x3D3429,
                    InstanzArt::WaffenPolymer);
        b.zylinderY({0.0f, magY + 0.0132f, magHinten + 0.018f}, 0.032f, 0.0022f, DUNKEL);

        // Zwei versetzte Reihen SICHTBARER 5,7x28-mm-Messing- & Kupferpatronen (seitlich UND von oben sichtbar!)
        const float patStart = magHinten + 0.036f;
        const float patEnde = magVorn - 0.038f;
        const int anzahl = std::max(8, static_cast<int>((patEnde - patStart) / 0.0108f));
        for (int i = 0; i < anzahl; ++i) {
            const float pz = patStart + 0.0108f * static_cast<float>(i);
            const bool gerade = (i % 2) == 0;
            // Obere & untere leicht versetzte Patronenreihe: Hülse (Messing) + Spitze (Kupfer)
            const float yOben = magY + 0.0046f;
            const float yUnten = magY - 0.0038f;
            b.zylinderX({gerade ? -0.003f : 0.003f, yOben, pz}, 0.0068f, 0.0345f, messing, InstanzArt::WaffenBlank);
            b.zylinderX({gerade ? 0.0135f : -0.0135f, yOben, pz}, 0.0052f, 0.0125f, kupfer, InstanzArt::WaffenBlank);
            b.zylinderX({gerade ? 0.003f : -0.003f, yUnten, pz + 0.0052f}, 0.0066f, 0.0340f, messing,
                        InstanzArt::WaffenBlank);
            b.zylinderX({gerade ? -0.0135f : 0.0135f, yUnten, pz + 0.0052f}, 0.0050f, 0.0120f, kupfer,
                        InstanzArt::WaffenBlank);
        }

        // Rauchgetönter Außenrahmen & feine Stege (warmes Rauchpolymer ohne Blaustich!)
        for (float seite : {-1.0f, 1.0f}) {
            b.polymer({seite * 0.0185f, magY + 0.0112f, magMitteZ}, {0.0055f, 0.0042f, magL}, magRauch);
            b.polymer({seite * 0.0195f, magY + 0.0134f, magMitteZ}, {0.0032f, 0.0014f, magL - 0.010f}, 0x5C4F3E,
                      Mat4{}, Form::Quader);
            // Feine vertikale Rauchpolymer-Rippen entlang der Seitenwand
            for (int r = 0; r < 5; ++r) {
                const float rz = patStart + (patEnde - patStart) * (0.14f + 0.18f * static_cast<float>(r));
                b.polymer({seite * 0.0202f, magY, rz}, {0.0022f, 0.023f, 0.0032f}, magRauch, Mat4{}, Form::Quader);
            }
        }
        // Dünner oberer Mittelsteg des Magazindeckels (lässt links & rechts die Messingreihen im Ego-Blick funkeln!)
        b.polymer({0.0f, magY + 0.0120f, magMitteZ}, {0.0075f, 0.0028f, magL - 0.018f}, magRauch, Mat4{},
                  Form::Quader);
        if (langMag) {
            // Zusätzlicher höherer Doppelstack-Rücken fürs erweiterte Magazin
            b.polymer({0.0f, magY + 0.0180f, magMitteZ - 0.024f}, {0.036f, 0.009f, magL - 0.072f}, magRauch);
        }
        if (tief > 0.0f) b.zuruecksetzen();
    }
    // Schwarzer Magazin-Entriegelungs-Schieber direkt hinter dem Obermagazin (zieht beim Entriegeln kurz nach hinten!)
    const float riegelZ = magHinten - 0.010f - 0.006f * std::sin(PI * std::clamp(tief / 0.35f, 0.0f, 1.0f));
    b.stahl({0.0f, 0.033f, riegelZ}, {0.044f, 0.015f, 0.022f}, DUNKEL);
    for (int i = 0; i < 3; ++i) {
        b.teil({0.0f, 0.033f, riegelZ - 0.006f + 0.0045f * static_cast<float>(i)}, {0.0452f, 0.011f, 0.0018f},
               SCHWARZ, Mat4{}, InstanzArt::Normal);
    }

    // --- 5) Kompakter Lauf & ikonischer P90-Schrägport-Mündungsfeuerdämpfer -----
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.026f, laufDicke = 0.0165f;
    if (lauf == "lauf_kurz") laufLaenge = 0.010f;
    else if (lauf == "lauf_carbon") laufLaenge = 0.018f;
    else if (lauf == "lauf_lang") laufLaenge = 0.145f; // langer PS90-Lauf
    else if (lauf == "lauf_schwer") laufDicke = 0.023f;
    const float laufEnde = p90::LAUF_ANFANG + laufLaenge;
    // Lauf + gerändelte Überwurfmutter am Austritt
    b.zylinderZ({0.0f, p90::LAUF_Y, p90::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge + 0.004f, DUNKEL);
    b.zylinderZ({0.0f, p90::LAUF_Y, p90::LAUF_ANFANG + 0.007f}, laufDicke + 0.0055f, 0.011f, STAHL);
    b.zylinderZ({0.0f, p90::LAUF_Y, p90::LAUF_ANFANG + 0.0135f}, laufDicke + 0.0025f, 0.003f, STIFT,
                InstanzArt::WaffenBlank);

    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, p90::LAUF_Y, laufEnde}));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        // Echter P90-Kompensator / Mündungsfeuerdämpfer: kurzer dicker Zylinder mit schräger Nase & Diagonal-Ports!
        b.zylinderZ({0.0f, p90::LAUF_Y, laufEnde + 0.004f}, 0.0225f, 0.008f, STAHL);  // gerändelter Kragen
        b.zylinderZ({0.0f, p90::LAUF_Y, laufEnde + 0.021f}, 0.0215f, 0.030f, DUNKEL); // Kompensator-Körper
        b.keil({0.0f, p90::LAUF_Y - 0.001f, laufEnde + 0.038f}, {0.0185f, 0.0195f, 0.009f}, DUNKEL,
               drehungY(PI)); // charakteristische abgeschrägte P90-Mündungsspitze!
        // Zwei schräge Gas-Ports seitlich/oben (Referenzfoto!)
        b.teil({0.0f, p90::LAUF_Y + 0.003f, laufEnde + 0.017f}, {0.0226f, 0.0042f, 0.0085f}, SCHWARZ, drehungX(0.42f),
               InstanzArt::Normal);
        b.teil({0.0f, p90::LAUF_Y + 0.003f, laufEnde + 0.029f}, {0.0226f, 0.0042f, 0.0085f}, SCHWARZ, drehungX(0.42f),
               InstanzArt::Normal);
        // Dunkle Mündungsbohrung
        b.zylinderZ({0.0f, p90::LAUF_Y - 0.001f, laufEnde + 0.041f}, 0.0130f, 0.004f, SCHWARZ, InstanzArt::Normal);
        modell.muendung = {0.0f, p90::LAUF_Y, laufEnde + 0.044f};
    }

    // --- 6) Optik oder schlankes integriertes P90-Notvisier ---------------------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        b.stahl({0.0f, 0.0968f, 0.072f}, {0.021f, 0.0035f, 0.0085f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({-0.0080f, 0.1030f, 0.072f}, {0.0040f, 0.0105f, 0.0080f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0080f, 0.1030f, 0.072f}, {0.0040f, 0.0105f, 0.0080f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({-0.0080f, 0.1040f, 0.0674f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        b.teil({0.0080f, 0.1040f, 0.0674f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        b.stahl({0.0f, 0.1022f, 0.186f}, {0.0030f, 0.011f, 0.0058f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.1062f, 0.1825f}, {0.0024f, 0.0024f, 0.0016f}, 0x52FF84, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = 0.1062f;
    } else {
        b.setze(versetze(M4_OPTIK, p90::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 7) Munitionsmarke, Seitenschiene, Anhänger & Hände ---------------------
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, p90::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, p90::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, p90::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    if (haltung.haende) {
        Vec3 linkeHand{-0.004f, -0.044f, 0.160f};
        if (tief > 0.0f) {
            // Linke Hand greift seitlich/hinten ans P90-Obermagazin und zieht es sauber nach hinten heraus
            // (bzw. führt das neue Magazin von hinten nach vorn unter die Optikbrücke ein).
            Vec3 griffPunkt = transformierePunkt(magLage, Vec3{-0.026f, magY + 0.008f, magMitteZ - 0.052f});
            if (haltung.magazinWeg) {
                griffPunkt = griffPunkt + Vec3{-0.048f, -0.068f, -0.025f};
            }
            linkeHand = mische(linkeHand, griffPunkt, sanft(tief * 2.4f));
        } else if (haltung.handSpannen > 0.0f) {
            linkeHand = mische(linkeHand, Vec3{-0.032f, 0.010f, spZ}, haltung.handSpannen);
        }
        zeichneHaendeLangwaffe(b, {0.004f, -0.044f, 0.052f}, linkeHand);
    }
}

Vec3 slotAnkerP90(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.135f, 0.130f};
    case Slot::Muendung: return {0.0f, p90::LAUF_Y, 0.275f};
    case Slot::Lauf: return {0.0f, 0.048f, 0.228f};
    case Slot::Magazin: return {0.0f, 0.064f, -0.025f};
    case Slot::Munition: return {-0.030f, 0.044f, 0.005f};
    case Slot::Schaft: return {0.0f, -0.022f, -0.215f};
    case Slot::Griff: return {0.0f, -0.064f, 0.054f};
    case Slot::Seitenschiene: return {-0.034f, 0.074f, 0.148f};
    case Slot::Abzug: return {0.0f, -0.034f, 0.095f};
    case Slot::UmbauKit: return {0.0f, 0.072f, 0.075f};
    case Slot::Kosmetik: return {0.0f, 0.006f, -0.085f};
    case Slot::Anhaenger: return p90::ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
