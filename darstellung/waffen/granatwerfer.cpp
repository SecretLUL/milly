#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 7. Granatwerfer (M32 GL / Milkor M32A1): hohe gerade Rückenstange mit kurzer
//    Oberschiene, massige tiefliegende 6-Kammer-Trommel zwischen rundem Front-
//    und Heckring, schräges Abzugsgehäuse, hoher Vltor-/M32-Klappschaft und
//    belüfteter Quad-Rail-Handschutz vor dem dicken 40mm-Lauf (Vorlage: Ammar)
// ---------------------------------------------------------------------------

namespace gw {
const float LAUF_Y = 0.036f, LAUF_ANFANG = 0.154f; // fluchtet exakt mit der obersten Trommelkammer
const Vec3 TROMMEL{0.0f, -0.012f, 0.045f};
const Vec3 SCHARNIER{-0.058f, -0.072f, 0.045f};
const Vec3 OPTIK{0.0f, 0.094f, 0.036f};
const Vec3 UNTERLAUF{0.0f, 0.000f, 0.265f};
const Vec3 SEITE{-0.042f, 0.036f, 0.260f};
const Vec3 SCHAFT{0.0f, 0.042f, -0.106f};
const Vec3 GRIFF{0.0f, -0.088f, -0.125f};
const Vec3 ABZUG{0.0f, -0.026f, -0.068f};
const Vec3 MARKE{-0.024f, 0.066f, -0.076f};
const Vec3 ANHAENGER{-0.024f, 0.032f, -0.102f};
} // namespace gw

void baueGranatwerfer(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = POLYMER, gehaeuse = STAHL;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "tarnfarbe") {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const unsigned int granateFarbe = t.hat(Slot::Munition) ? t.farbeVon(Slot::Munition, 0xD2AA48) : 0xD2AA48;
    const bool schnelllader = t.form(Slot::Magazin) == "schnelllader";

    // --- Fester Außenrahmen: Vorderjoch, runde Front-/Heckringe, hohe Rückenstange ---
    // Hinterer runder Trommel-Trägerring (geschlossener Rahmen direkt hinter der Trommel)
    b.zylinderZ({0.0f, gw::TROMMEL.y, -0.032f}, 0.160f, 0.022f, DUNKEL);
    b.zylinderZ({0.0f, gw::TROMMEL.y, -0.022f}, 0.150f, 0.006f, STAHL);
    // Vorderer massiger Trommel-Kragenring (mit gestufter Vorderkante wie beim echten M32A1)
    b.zylinderZ({0.0f, gw::TROMMEL.y, 0.126f}, 0.160f, 0.034f, DUNKEL);
    b.zylinderZ({0.0f, gw::TROMMEL.y, 0.145f}, 0.140f, 0.014f, gehaeuse);
    b.zylinderZ({0.0f, gw::TROMMEL.y, 0.130f}, 0.1615f, 0.005f, STIFT, InstanzArt::WaffenBlank); // feine Skalen-Linie
    // Schlanker unterer Verbindungssteg zwischen Heckring und Frontring
    b.stahl({0.0f, -0.094f, 0.048f}, {0.038f, 0.011f, 0.172f}, DUNKEL);
    // Kleiner Schutzbügel & Federstift vorn unter dem Lauf direkt vor dem Frontring
    b.zylinderZ({0.0f, -0.008f, 0.166f}, 0.016f, 0.026f, DUNKEL);
    b.stahl({0.0f, -0.004f, 0.184f}, {0.016f, 0.005f, 0.028f}, STAHL);
    b.stahl({0.0f, -0.016f, 0.197f}, {0.016f, 0.026f, 0.005f}, STAHL);
    b.stahl({0.0f, -0.027f, 0.187f}, {0.016f, 0.005f, 0.020f}, STAHL);

    // Vorderer Brücken-Turm (verbindet Frontring & Laufansatz lückenlos mit der hohen Rückenstange)
    b.stahl({0.0f, 0.064f, 0.136f}, {0.044f, 0.056f, 0.034f}, gehaeuse);
    b.stahl({0.0f, 0.070f, 0.148f}, {0.048f, 0.044f, 0.016f}, STAHL);
    // Hohe runde Rückenstange direkt über der Trommel + kurze erhabene Picatinny-Schiene
    b.zylinderZ({0.0f, 0.072f, 0.038f}, 0.028f, 0.195f, gehaeuse);
    b.stahl({0.0f, 0.088f, 0.038f}, {0.024f, 0.009f, 0.128f}, DUNKEL);
    zeichneSchienenKerben(b, 0.0938f, -0.020f, 0.096f, 0.021f);
    // Massiver hinterer Brückenblock (nimmt Rückenstange, Schaftrohr & Abzugsgehäuse auf)
    b.stahl({0.0f, 0.062f, -0.076f}, {0.044f, 0.058f, 0.064f}, gehaeuse);
    b.zylinderX({0.0f, 0.068f, -0.062f}, 0.010f, 0.048f, STIFT, InstanzArt::WaffenBlank); // Querbolzen
    // Riemenöse unter dem hinteren Brückenblock (genau vor dem Schaftrohr)
    b.stahl({0.0f, 0.034f, -0.098f}, {0.018f, 0.014f, 0.022f}, DUNKEL);
    b.zylinderX({-0.012f, 0.032f, -0.102f}, 0.014f, 0.005f, STIFT, InstanzArt::WaffenBlank);

    // --- Schräges Milkor-Abzugsgehäuse hinter dem Heckring ----------------------
    b.stahl({0.0f, 0.010f, -0.066f}, {0.036f, 0.064f, 0.064f}, gehaeuse);                 // Hauptblock unter Brücke
    b.keil({0.0f, 0.002f, -0.116f}, {0.036f, 0.048f, 0.046f}, gehaeuse, Mat4{});          // fließende Schräge zum Griff
    b.stahl({0.0f, -0.020f, -0.110f}, {0.036f, 0.026f, 0.048f}, gehaeuse);                // Übergang zum Griffkopf
    // Sicherungshebel & Gehäusestifte links
    b.stahl({-0.020f, 0.002f, -0.094f}, {0.004f, 0.007f, 0.018f}, DUNKEL, drehungX(-0.2f));
    b.zylinderX({-0.019f, 0.014f, -0.076f}, 0.006f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({-0.019f, -0.010f, -0.072f}, 0.006f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    // Großer eckiger Abzugsbügel + gebogener Abzug (frei sichtbar vor dem Griff)
    b.stahl({0.0f, -0.052f, -0.068f}, {0.013f, 0.006f, 0.066f}, DUNKEL);                  // Bügel unten
    b.stahl({0.0f, -0.034f, -0.038f}, {0.013f, 0.036f, 0.006f}, DUNKEL);                  // Bügel vorn am Heckring
    b.stahl({0.0f, -0.038f, -0.100f}, {0.013f, 0.030f, 0.006f}, DUNKEL, drehungX(0.28f)); // Bügel hinten zum Griff
    b.stahl({0.0f, -0.032f, -0.070f}, {0.006f, 0.024f, 0.007f},
            t.form(Slot::Abzug) == "abzug_match" ? 0xC43A2E : STIFT, drehungX(-0.26f));

    // --- 6-Kammer-Revolvertrommel (schwenkt beim Nachladen seitlich aus!) -------
    float schwenk = 0.0f;
    if (haltung.patrone >= 0.0f) schwenk = 0.56f;
    else if (haltung.magazinTief > 0.0f) schwenk = 0.90f * haltung.magazinTief;

    if (schwenk > 0.001f) {
        b.setze(verschiebung(gw::SCHARNIER) * drehungZ(schwenk) * verschiebung(gw::SCHARNIER * -1.0f));
    }
    // Zentralkern & 6 dicke geflutete 40mm-Kammern (Kammer 0 fluchtet exakt mit dem Lauf!)
    b.zylinderZ(gw::TROMMEL, 0.052f, 0.132f, DUNKEL);
    b.zylinderZ(gw::TROMMEL + Vec3{0.0f, 0.0f, -0.067f}, 0.026f, 0.008f, VERSCHLUSS, InstanzArt::WaffenBlank);
    for (int i = 0; i < 6; ++i) {
        const float w = 0.5f * PI + static_cast<float>(i) * (PI / 3.0f);
        const Vec3 kOrt = gw::TROMMEL + Vec3{0.048f * std::cos(w), 0.048f * std::sin(w), 0.0f};
        b.zylinderZ(kOrt, 0.049f, 0.132f, gehaeuse);
        // Tiefe Bohrung vorn + farbige 40mm-Granatspitze sichtbar in jeder Kammer
        b.zylinderZ(kOrt + Vec3{0.0f, 0.0f, 0.064f}, 0.039f, 0.007f, SCHWARZ, InstanzArt::Normal);
        b.zylinderZ(kOrt + Vec3{0.0f, 0.0f, 0.056f}, 0.031f, 0.015f, granateFarbe, InstanzArt::WaffenBlank);
        b.zylinderZ(kOrt + Vec3{0.0f, 0.0f, -0.066f}, 0.036f, 0.005f, 0xB8933C, InstanzArt::WaffenBlank);
    }
    if (schnelllader) {
        b.zylinderZ(gw::TROMMEL + Vec3{0.0f, 0.0f, -0.072f}, 0.104f, 0.008f, BRONZE, InstanzArt::WaffenBlank);
        b.zylinderZ(gw::TROMMEL + Vec3{0.0f, 0.0f, -0.077f}, 0.030f, 0.009f, STIFT, InstanzArt::WaffenBlank);
    }
    b.zuruecksetzen();

    // --- Dicker 40mm-Lauf & belüfteter Quad-Rail-Handschutz ---------------------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.255f;
    if (lauf == "lauf_kurz") laufLaenge = 0.175f;
    else if (lauf == "lauf_lang") laufLaenge = 0.355f;
    const float laufEnde = gw::LAUF_ANFANG + laufLaenge;
    b.zylinderZ({0.0f, gw::LAUF_Y, gw::LAUF_ANFANG + 0.5f * laufLaenge}, 0.050f, laufLaenge, DUNKEL);
    b.zylinderZ({0.0f, gw::LAUF_Y, laufEnde - 0.007f}, 0.055f, 0.014f, STAHL);                  // Mündungsring
    b.zylinderZ({0.0f, gw::LAUF_Y, laufEnde + 0.001f}, 0.041f, 0.005f, SCHWARZ, InstanzArt::Normal); // 40mm-Mündung
    modell.muendung = {0.0f, gw::LAUF_Y, laufEnde + 0.005f};
    modell.auswurf = {0.048f, gw::TROMMEL.y, gw::TROMMEL.z};

    // Belüfteter M32A1-Quad-Rail-Handschutz mit schrägen Lüftungsschlitzen & feinen Rippen
    const float mantelLaenge = std::min(laufLaenge - 0.060f, 0.182f);
    const float mantelZ = gw::LAUF_ANFANG + 0.004f + 0.5f * mantelLaenge;
    const float mantelStart = gw::LAUF_ANFANG + 0.004f;
    const float mantelEnde = mantelStart + mantelLaenge;
    // Hauptkörper + abgeschrägte Ober- und Unterflanken
    b.stahl({0.0f, gw::LAUF_Y, mantelZ}, {0.056f, 0.058f, mantelLaenge}, kunststoff);
    // Oberschiene mit Kerben
    b.stahl({0.0f, gw::LAUF_Y + 0.032f, mantelZ}, {0.022f, 0.007f, mantelLaenge}, DUNKEL);
    zeichneSchienenKerben(b, gw::LAUF_Y + 0.0365f, mantelStart + 0.008f, mantelEnde - 0.008f, 0.020f);
    // Unterschiene mit Kerben (hier sitzt der Vertikalgriff / Winkelgriff!)
    b.stahl({0.0f, gw::LAUF_Y - 0.033f, mantelZ}, {0.022f, 0.007f, mantelLaenge}, DUNKEL);
    for (float z = mantelStart + 0.010f; z <= mantelEnde - 0.008f; z += 0.014f) {
        b.stahl({0.0f, gw::LAUF_Y - 0.037f, z}, {0.020f, 0.0025f, 0.006f}, STAHL, Mat4{}, Form::Quader);
    }
    // Volle seitliche Picatinny-Schienen mit feinen Querrippen + schräge Lüftungsschlitze darüber (wie auf dem Foto!)
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.031f, gw::LAUF_Y, mantelZ}, {0.008f, 0.020f, mantelLaenge}, DUNKEL);
        for (float z = mantelStart + 0.008f; z <= mantelEnde - 0.006f; z += 0.012f) {
            b.stahl({seite * 0.0355f, gw::LAUF_Y, z}, {0.003f, 0.018f, 0.0055f}, STAHL, Mat4{}, Form::Quader);
        }
        // Schräge Lüftungsschlitze oberhalb der Seitenschiene
        for (float z = mantelStart + 0.018f; z <= mantelEnde - 0.016f; z += 0.026f) {
            b.teil({seite * 0.0288f, gw::LAUF_Y + 0.020f, z}, {0.0025f, 0.013f, 0.007f}, SCHWARZ, drehungX(0.38f),
                   InstanzArt::Normal);
        }
    }
    // Seitliche Riemenöse links am Handschutz
    b.stahl({-0.037f, gw::LAUF_Y - 0.004f, mantelZ - 0.012f}, {0.006f, 0.014f, 0.026f}, STIFT);

    // --- Hoher M32A1-/Vltor-Schaft auf Höhe der Rückenstange + schräger Griff ---
    if (haltung.schaftSichtbar) {
        const std::string& schaft = t.form(Slot::Schaft);
        if (schaft.empty()) {
            // Gerades Pufferrohr direkt aus dem hinteren Brückenblock
            b.zylinderZ({0.0f, 0.056f, -0.155f}, 0.034f, 0.110f, DUNKEL);
            // Oberer zylindrischer Schaftkörper (Vltor-Stil)
            b.zylinderZ({0.0f, 0.056f, -0.292f}, 0.044f, 0.172f, kunststoff, InstanzArt::WaffenPolymer);
            b.polymer({0.0f, 0.052f, -0.292f}, {0.042f, 0.042f, 0.172f}, kunststoff);
            // Mittlere Loch-Rippe mit drei Rauten-Aussparungen (ikonisches M32-Schaft-Detail!)
            b.polymer({0.0f, 0.016f, -0.285f}, {0.030f, 0.036f, 0.156f}, b.ton(kunststoff, 0.85f));
            for (int i = 0; i < 3; ++i) {
                const float dz = -0.232f - 0.038f * static_cast<float>(i);
                b.teil({0.0f, 0.018f, dz}, {0.034f, 0.012f, 0.012f}, SCHWARZ, drehungX(0.25f * PI), InstanzArt::Normal);
            }
            // Schräge Unterstrebe hinten nach unten zur abgewinkelten Gummi-Schaftkappe (oben leicht nach hinten geneigt)
            b.keil({0.0f, -0.022f, -0.312f}, {0.028f, 0.044f, 0.088f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
            b.polymer({0.0f, 0.012f, -0.366f}, {0.046f, 0.145f, 0.022f}, GUMMI, drehungX(0.18f));
        } else {
            b.setze(versetze(M4_SCHAFT, gw::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }
    // Stark geneigter, gerippter M32-Pistolengriff (fluchtet sauber an das schräge Abzugsgehäuse)
    {
        const std::string& griff = t.form(Slot::Griff);
        const Mat4 gNeig = drehungX(0.42f);
        b.polymer({0.0f, -0.072f, -0.128f}, {0.034f, 0.104f, 0.046f}, kunststoff, gNeig);
        b.polymer({0.0f, -0.072f, -0.128f}, {0.036f, 0.072f, 0.032f}, b.ton(kunststoff, 0.80f), gNeig);
        for (int i = 0; i < 6; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.040f - 0.012f * f, -0.114f - 0.0052f * f}, {0.037f, 0.004f, 0.038f}, DUNKEL, gNeig,
                      Form::Quader);
        }
        b.polymer({0.0f, -0.122f, -0.150f}, {0.038f, 0.010f, 0.050f}, GUMMI, gNeig);
        if (griff == "griffband") {
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.048f - 0.024f * f, -0.118f - 0.010f * f}, {0.040f, 0.012f, 0.050f}, 0x8F7F5E, gNeig);
            }
            b.polymer({-0.020f, -0.014f, -0.116f}, {0.008f, 0.018f, 0.034f}, 0x8F7F5E);
        } else if (griff == "griff_ergonomisch") {
            b.polymer({0.0f, -0.072f, -0.130f}, {0.041f, 0.088f, 0.052f}, kunststoff, gNeig);
        }
    }

    // --- Optik oder flaches offenes Kampfvisier auf der kurzen Oberschiene ------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        // Flache offene Visierung direkt auf der kurzen Oberschiene (hält die saubere M32-Silhouette!)
        b.stahl({-0.009f, 0.102f, -0.016f}, {0.004f, 0.012f, 0.010f}, DUNKEL);
        b.stahl({0.009f, 0.102f, -0.016f}, {0.004f, 0.012f, 0.010f}, DUNKEL);
        b.stahl({0.0f, 0.101f, 0.094f}, {0.0032f, 0.010f, 0.006f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.1065f, 0.094f}, {0.0028f, 0.0024f, 0.004f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = 0.1070f;
    } else {
        b.setze(versetze(M4_OPTIK, gw::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, gw::MARKE, 0.85f));
        zeichneMunitionsMarke(b, granateFarbe);
        b.zuruecksetzen();
    }

    // --- Unterlauf (Vertikal-/Winkelgriff exakt wie auf dem Foto!), Seite, Anhänger ---
    b.setze(versetze(M4_UNTERLAUF, gw::UNTERLAUF));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), 0.0f, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.006f, 0.255f};
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, gw::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, gw::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Hände und 40mm-Granate beim Nachladen ----------------------------------
    if (haltung.haende) {
        Vec3 hand = linkeHand;
        if (haltung.patrone >= 0.0f) {
            const float p = haltung.patrone;
            const Vec3 unten{-0.095f, -0.180f, -0.020f}, vorKammer{-0.088f, -0.030f, -0.055f};
            const Vec3 drin{-0.078f, -0.020f, -0.005f};
            if (p < 0.22f) hand = mische(linkeHand, unten, sanft(p / 0.22f));
            else if (p < 0.45f) hand = mische(unten, vorKammer, sanft((p - 0.22f) / 0.23f));
            else if (p < 0.68f) hand = mische(vorKammer, drin, sanft((p - 0.45f) / 0.23f));
            else hand = mische(drin, linkeHand, sanft((p - 0.68f) / 0.32f));
            if (p >= 0.18f && p < 0.68f) {
                const float rein = p > 0.45f ? sanft((p - 0.45f) / 0.23f) : 0.0f;
                const Vec3 gOrt = hand + Vec3{0.012f, 0.026f, 0.025f} + Vec3{0.0f, 0.006f, 0.042f} * rein;
                b.zylinderZ(gOrt, 0.036f, 0.056f, 0xB8933C, InstanzArt::WaffenBlank);
                b.zylinderZ(gOrt + Vec3{0.0f, 0.0f, 0.038f}, 0.033f, 0.032f, granateFarbe, InstanzArt::WaffenBlank);
            }
        } else if (haltung.magazinTief > 0.0f) {
            hand = mische(linkeHand, Vec3{-0.085f, -0.045f, -0.025f}, haltung.magazinTief);
        }
        zeichneHaendeLangwaffe(b, gw::GRIFF + Vec3{0.004f, 0.012f, -0.003f}, hand);
    }
}

Vec3 slotAnkerGranatwerfer(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.145f, 0.036f};
    case Slot::Lauf: return {0.0f, 0.075f, 0.36f};
    case Slot::Unterlauf: return {0.0f, -0.045f, 0.265f};
    case Slot::Magazin: return {0.0f, -0.012f, 0.045f};
    case Slot::Munition: return {-0.072f, -0.012f, 0.085f};
    case Slot::Schaft: return {0.0f, 0.040f, -0.28f};
    case Slot::Griff: return {0.0f, -0.115f, -0.14f};
    case Slot::Seitenschiene: return {-0.042f, 0.036f, 0.26f};
    case Slot::Kosmetik: return {0.0f, 0.068f, 0.14f};
    case Slot::Anhaenger: return gw::ANHAENGER + Vec3{-0.004f, 0.035f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
