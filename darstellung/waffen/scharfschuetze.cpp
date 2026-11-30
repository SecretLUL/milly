#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 5. Scharfschützengewehr (L115A3 / AWM): FDE-/Coyote-Tan-AICS-Chassis mit
//    massivem Klappschaft, kompaktem Daumenloch, schwarzer Wangenauflage,
//    schlankem Vorderschaft, Stahlmagazin, gerilltem Lauf & 8x-Zielfernrohr
// ---------------------------------------------------------------------------

namespace sniper {
const float LAUF_Y = 0.014f, LAUF_ANFANG = 0.16f;
const Vec3 OPTIK{0.0f, 0.049f, 0.03f};
const Vec3 UNTERLAUF{0.0f, -0.030f, 0.38f};
const Vec3 SEITE{-0.030f, -0.010f, 0.36f};
const Vec3 GRIFF{0.0f, -0.080f, -0.088f};
const Vec3 ABZUG{0.0f, -0.052f, -0.030f};
const Vec3 MAGAZIN{0.0f, -0.066f, 0.065f};
const Vec3 MARKE{-0.0195f, 0.014f, 0.075f};
const Vec3 ANHAENGER{-0.024f, -0.032f, -0.125f};
const Vec3 SCHARNIER{-0.024f, -0.012f, -0.148f};
constexpr unsigned int FDE = 0x7E623F; // echtes L115A3 Coyote Tan / Flat Dark Earth
} // namespace sniper

void zeichneSniperSchaft(Bauer& b, const std::string& schaft, unsigned int kunststoff) {
    const bool leicht = schaft == "schaft_leicht", schwer = schaft == "schaft_schwer", sturm = schaft == "schaft_sturm";
    const float d = sturm ? 0.024f : (leicht ? 0.028f : (schwer ? 0.044f : 0.040f));

    // Schwarzes Klappschaft-Scharnier direkt hinter dem Daumenloch-Obersteg
    b.stahl({0.0f, -0.010f, -0.150f}, {d + 0.004f, 0.044f, 0.030f}, DUNKEL);
    b.zylinderY({-0.5f * d - 0.002f, -0.010f, -0.150f}, 0.011f, 0.046f, STAHL);

    if (sturm) {
        // Kompakter Quickscope-Draht-Skelettschaft (doppelte Metallstangen & schlanke Kappe)
        b.zylinderZ({-0.014f, -0.012f, -0.255f}, 0.009f, 0.195f, VERSCHLUSS, InstanzArt::WaffenBlank);
        b.zylinderZ({0.014f, -0.012f, -0.255f}, 0.009f, 0.195f, VERSCHLUSS, InstanzArt::WaffenBlank);
        b.polymer({0.0f, -0.048f, -0.354f}, {0.034f, 0.104f, 0.018f}, kunststoff);
        b.polymer({0.0f, -0.048f, -0.366f}, {0.036f, 0.108f, 0.010f}, GUMMI);
        return;
    }

    // Kompakte Daumenloch-Rückbrücke (steigt vom Griffboden sauber nach hinten oben in den Kolben!)
    b.polymer({0.0f, -0.095f, -0.184f}, {d - 0.002f, 0.030f, 0.068f}, kunststoff, drehungX(0.56f));

    if (leicht) {
        // Skelett-Variante: schlanker oberer & unterer Holm mit Strebe (klar vom Standardschaft unterscheidbar)
        b.polymer({0.0f, -0.010f, -0.295f}, {d, 0.034f, 0.275f}, kunststoff);
        b.polymer({0.0f, -0.098f, -0.310f}, {d, 0.022f, 0.245f}, kunststoff, drehungX(0.06f));
        b.zylinderY({0.0f, -0.054f, -0.340f}, 0.012f, 0.082f, DUNKEL);
        b.polymer({0.0f, -0.054f, -0.422f}, {d + 0.002f, 0.128f, 0.026f}, kunststoff);
    } else {
        // Massiver AICS-Hinterschaft wie bei der echten L115A3:
        // voller Korpus mit abgeschrägtem Übergang hinter dem Daumenloch und Monopod-Aussparung vor der Kappe
        b.polymer({0.0f, -0.032f, -0.296f}, {d, 0.078f, 0.268f}, kunststoff);
        // Vorderer Bauch-Block vor der hinteren Aussparung
        b.polymer({0.0f, -0.080f, -0.280f}, {d - 0.002f, 0.030f, 0.120f}, kunststoff);
        // Schräger Abschluss vorn am Bauch (schließt glatt an die steigende Daumenloch-Brücke an)
        b.keil({0.0f, -0.080f, -0.205f}, {d - 0.003f, 0.030f, 0.034f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
        // Massiver Fersen-Steg direkt vor der Gummi-Schaftkappe (bildet die typische Unterseiten-Kerbe!)
        b.polymer({0.0f, -0.084f, -0.410f}, {d, 0.056f, 0.038f}, kunststoff);
        // Runde schwarze Wangen-Verstellbuchse & seitliche Chassis-Schrauben (ikonisches L115A3-Detail)
        b.zylinderX({0.0f, -0.016f, -0.295f}, 0.022f, d + 0.003f, DUNKEL);
        b.zylinderX({0.0f, -0.016f, -0.295f}, 0.010f, d + 0.005f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({0.0f, -0.018f, -0.215f}, 0.007f, d + 0.003f, DUNKEL);
        b.zylinderX({0.0f, -0.018f, -0.382f}, 0.007f, d + 0.003f, DUNKEL);
        b.zylinderX({0.0f, -0.072f, -0.398f}, 0.007f, d + 0.003f, DUNKEL);
    }

    // Flache schwarze Wangenauflage oben auf zwei blanken Führungsstangen (bei der echten L115A3 immer schwarz!)
    const float wangenY = schwer ? 0.026f : 0.015f;
    b.polymer({0.0f, wangenY, -0.320f}, {d - 0.002f, schwer ? 0.020f : 0.014f, 0.155f}, GUMMI);
    b.zylinderY({0.0f, 0.006f, -0.275f}, 0.007f, schwer ? 0.032f : 0.018f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderY({0.0f, 0.006f, -0.365f}, 0.007f, schwer ? 0.032f : 0.018f, STIFT, InstanzArt::WaffenBlank);
    if (schwer) b.zylinderX({0.010f, 0.026f, -0.255f}, 0.013f, 0.014f, STAHL);

    // Distanzscheiben + dicke konturierte Gummi-Schaftkappe
    b.polymer({0.0f, -0.056f, -0.434f}, {d + 0.004f, 0.130f, 0.008f}, DUNKEL);
    b.polymer({0.0f, -0.056f, -0.451f}, {d + 0.006f, 0.138f, 0.026f}, GUMMI);
    for (int i = 0; i < 4; ++i) {
        b.polymer({0.0f, -0.098f + 0.028f * static_cast<float>(i), -0.465f}, {d - 0.002f, 0.007f, 0.005f}, SCHWARZ,
                  Mat4{}, Form::Quader);
    }
    if (schwer) {
        // Ausfahrbarer Monopod direkt in der Unterseiten-Aussparung vor der Schaftkappe (wie beim Original!)
        b.zylinderY({0.0f, -0.105f, -0.365f}, 0.014f, 0.068f, DUNKEL);
        b.zylinderY({0.0f, -0.142f, -0.365f}, 0.024f, 0.010f, STAHL);
        b.zylinderY({0.0f, -0.152f, -0.365f}, 0.030f, 0.010f, GUMMI, InstanzArt::WaffenPolymer);
    }
}

void baueScharfschuetze(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = sniper::FDE, gehaeuse = STAHL;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "tarnfarbe") {
        kunststoff = t.farbeVon(Slot::Kosmetik, sniper::FDE);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const std::string& umbau = t.form(Slot::UmbauKit);
    const bool halbautomatik = umbau == "halbautomatik", geradezug = umbau == "geradezug";

    // --- FDE-AICS-Chassis (schlanker Vorderschaft, schräger Übergang zum Magazinschacht, runde Systemhülse) ---
    // Mittel-Chassis um Systemhülse und Magazinschacht
    b.polymer({0.0f, -0.024f, 0.015f}, {0.048f, 0.046f, 0.300f}, kunststoff);
    // Fließender schräger Bauch-Übergang vom Magazinschacht hoch zum schlanken Vorderschaft (wie auf dem Foto!)
    b.keil({0.0f, -0.036f, 0.210f}, {0.044f, 0.024f, 0.095f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
    // Schlanker, gerader Vorderschaft bis unter den Lauf (mit runder Seiten-Öse vorn und dezenten Schrauben)
    b.polymer({0.0f, -0.012f, 0.315f}, {0.044f, 0.034f, 0.320f}, kunststoff);
    b.keil({0.0f, -0.016f, 0.484f}, {0.042f, 0.026f, 0.022f}, kunststoff, drehungY(PI), InstanzArt::WaffenPolymer);
    b.zylinderX({0.0f, -0.008f, 0.458f}, 0.013f, 0.0455f, DUNKEL); // vordere Riemenbuchse
    b.zylinderZ({0.0f, -0.015f, 0.494f}, 0.010f, 0.012f, STIFT, InstanzArt::WaffenBlank); // Zweibein-Zapfen
    // Schwarze Alu-Schiene schmal unter dem Vorderschaft
    b.stahl({0.0f, -0.031f, 0.365f}, {0.024f, 0.005f, 0.200f}, DUNKEL);
    // Feine dunkle AICS-Chassis-Schrauben entlang der Flanken (wie im Original)
    for (float z : {-0.085f, -0.005f, 0.130f, 0.295f, 0.415f}) {
        b.zylinderX({0.0f, -0.016f, z}, 0.0065f, 0.0495f, DUNKEL);
    }

    // Runde + seitlich gefräste schwarze Stahl-Systemhülse mit blanker Gravur-Flanke
    b.stahl({0.0f, 0.014f, 0.040f}, {0.036f, 0.038f, 0.242f}, gehaeuse);
    b.zylinderZ({0.0f, 0.026f, 0.040f}, 0.035f, 0.240f, gehaeuse);
    b.blank({-0.0185f, 0.014f, 0.045f}, {0.0015f, 0.011f, 0.115f}, STIFT, Mat4{}, Form::Quader); // gefräste Seitenfläche
    b.stahl({0.0f, 0.042f, 0.040f}, {0.022f, 0.009f, 0.270f}, DUNKEL);
    zeichneSchienenKerben(b, 0.0475f, -0.075f, 0.155f, 0.018f);

    modell.auswurf = {0.020f, 0.024f, 0.050f};
    b.teil({0.0185f, 0.024f, 0.050f}, {0.002f, 0.017f, 0.062f}, SCHWARZ, Mat4{}, InstanzArt::Normal);

    // --- Kammer (Verschluss) mit blankem gefluteten Körper & Kammerstängel -------
    float handKnauf = 0.0f, heben = 0.0f, zurueck = 0.0f;
    if (halbautomatik) {
        zurueck = haltung.verschluss;
    } else {
        const float p = haltung.pumpAnteil;
        handKnauf = sanft(p / 0.25f);
        heben = sanft((p - 0.15f) / 0.25f);
        zurueck = sanft((p - 0.35f) / 0.65f);
        handKnauf = std::max(handKnauf, haltung.handSpannen);
        heben = std::max(heben, haltung.handSpannen);
        zurueck = std::max(zurueck, haltung.spannhebel);
        if (geradezug) heben = 0.0f;
    }
    const float hub = 0.105f * std::clamp(zurueck, 0.0f, 1.0f);
    b.zylinderZ({0.0f, sniper::LAUF_Y, -0.094f - hub}, 0.030f, 0.026f, DUNKEL); // Kammerhülse hinten
    b.zylinderZ({0.0f, sniper::LAUF_Y, -0.109f - hub}, 0.008f, 0.006f, 0xC8372B); // roter Spannanzeiger hinten
    if (hub > 0.001f) b.zylinderZ({0.0f, sniper::LAUF_Y, -0.081f - 0.5f * hub}, 0.022f, hub, VERSCHLUSS, InstanzArt::WaffenBlank);
    if (hub < 0.055f) b.blank({0.0190f, 0.025f, 0.062f - hub}, {0.0025f, 0.012f, 0.026f}, VERSCHLUSS, Mat4{}, Form::Quader);
    Vec3 knauf{0.07f, 0.0f, -0.06f};
    if (halbautomatik) {
        b.stahl({0.020f, 0.022f, 0.120f}, {0.014f, 0.010f, 0.022f}, STAHL);
        b.stahl({0.0f, 0.036f, -0.010f}, {0.030f, 0.008f, 0.12f}, BRONZE);
        b.stahl({0.0f, -0.048f, 0.065f}, {0.040f, 0.010f, 0.095f}, BRONZE);
    } else {
        const Vec3 drehpunkt{0.016f, sniper::LAUF_Y, -0.052f - hub};
        const Mat4 stiel = verschiebung(drehpunkt) * drehungZ(geradezug ? -0.10f : -0.55f + 1.40f * heben);
        b.roh(stiel * verschiebung({0.028f, 0.0f, 0.0f}) * drehungZ(0.5f * PI) * skalierung({0.009f, 0.056f, 0.009f}),
              VERSCHLUSS, InstanzArt::WaffenBlank, Form::Zylinder);
        if (geradezug) {
            b.roh(stiel * verschiebung({0.060f, 0.0f, 0.0f}) * skalierung({0.026f, 0.026f, 0.026f}), BRONZE,
                  InstanzArt::WaffenBlank, Form::Fase);
            b.stahl({0.0f, 0.040f, -0.060f - hub}, {0.026f, 0.010f, 0.050f}, BRONZE);
        } else {
            b.roh(stiel * verschiebung({0.060f, 0.0f, 0.0f}) * skalierung({0.022f, 0.022f, 0.022f}), GUMMI,
                  InstanzArt::WaffenPolymer, Form::Fase);
        }
        knauf = transformierePunkt(stiel, {0.060f, 0.0f, 0.0f});
    }

    // --- Lauf: schwerer, rund gefluteter Matchlauf mit 3-Kammer-Bremse ----------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.66f, laufDicke = 0.026f;
    if (lauf == "lauf_kurz") laufLaenge = 0.50f;
    else if (lauf == "lauf_carbon") {
        laufLaenge = 0.54f;
        laufDicke = 0.024f;
    } else if (lauf == "lauf_lang") laufLaenge = 0.78f;
    else if (lauf == "lauf_schwer") laufDicke = 0.034f;
    const float laufEnde = sniper::LAUF_ANFANG + laufLaenge;
    b.zylinderZ({0.0f, sniper::LAUF_Y, sniper::LAUF_ANFANG + 0.030f}, laufDicke + 0.008f, 0.060f, DUNKEL); // Laufansatz
    b.zylinderZ({0.0f, sniper::LAUF_Y, sniper::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge,
                lauf == "lauf_carbon" ? 0x22252A : DUNKEL);
    if (lauf == "lauf_carbon") {
        for (int i = 0; i < 4; ++i) {
            b.zylinderZ({0.0f, sniper::LAUF_Y, sniper::LAUF_ANFANG + 0.25f + 0.065f * static_cast<float>(i)},
                        laufDicke + 0.0025f, 0.005f, VERSCHLUSS, InstanzArt::WaffenBlank);
        }
    }
    {
        const float von = sniper::LAUF_ANFANG + 0.24f, bis = laufEnde - 0.08f, mitte = 0.5f * (von + bis), l = bis - von;
        const float r = 0.5f * laufDicke + 0.0004f;
        b.teil({r, sniper::LAUF_Y, mitte}, {0.002f, 0.006f, l}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({-r, sniper::LAUF_Y, mitte}, {0.002f, 0.006f, l}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, sniper::LAUF_Y + r, mitte}, {0.006f, 0.002f, l}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, sniper::LAUF_Y - r, mitte}, {0.006f, 0.002f, l}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }
    if (halbautomatik) {
        b.stahl({0.0f, sniper::LAUF_Y - 0.004f, 0.52f}, {0.034f, 0.044f, 0.030f}, DUNKEL);
    }
    const std::string& muendung = t.form(Slot::Muendung);
    if (muendung.empty()) {
        b.zylinderZ({0.0f, sniper::LAUF_Y, laufEnde + 0.004f}, laufDicke + 0.005f, 0.009f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({0.0f, sniper::LAUF_Y, laufEnde + 0.038f}, {0.040f, 0.032f, 0.068f}, STAHL);
        for (int i = 0; i < 3; ++i) {
            b.teil({0.0f, sniper::LAUF_Y, laufEnde + 0.018f + 0.019f * static_cast<float>(i)}, {0.043f, 0.012f, 0.008f},
                   SCHWARZ, Mat4{}, InstanzArt::Normal);
        }
        b.zylinderZ({0.0f, sniper::LAUF_Y, laufEnde + 0.073f}, 0.016f, 0.003f, SCHWARZ, InstanzArt::Normal);
        modell.muendung = {0.0f, sniper::LAUF_Y, laufEnde + 0.072f};
    } else {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, sniper::LAUF_Y, laufEnde}, 1.3f));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    }

    // --- Schaft, integrierte Griff-Unterbrücke, FDE-Abzugsbügel, Griff, Abzug ---
    // Vordere Daumenloch-Unterbrücke direkt hinter dem Griff (bleibt auch beim Klappschaft am Rahmen)
    b.polymer({0.0f, -0.114f, -0.132f}, {0.036f, 0.026f, 0.068f}, kunststoff);
    // Geformter Abzugsbügel in Chassis-Farbe (wie bei der echten L115A3)
    b.polymer({0.0f, -0.074f, -0.025f}, {0.018f, 0.007f, 0.062f}, kunststoff);
    b.polymer({0.0f, -0.058f, 0.006f}, {0.018f, 0.034f, 0.008f}, kunststoff, drehungX(0.18f));
    const std::string& schaft = t.form(Slot::Schaft);
    if (schaft == "schaft_ohne") {
        b.setze(verschiebung(sniper::SCHARNIER) * drehungY(PI) * verschiebung(sniper::SCHARNIER * -1.0f));
        zeichneSniperSchaft(b, "", kunststoff);
        b.zuruecksetzen();
    } else if (haltung.schaftSichtbar) {
        zeichneSniperSchaft(b, schaft, kunststoff);
    }
    b.setze(versetze(M4_GRIFF, sniper::GRIFF, 1.05f));
    zeichneGriff(b, t.form(Slot::Griff), kunststoff);
    b.setze(versetze(M4_ABZUG, sniper::ABZUG));
    zeichneAbzug(b, t.form(Slot::Abzug));
    b.zuruecksetzen();
    if (t.form(Slot::Abzug) == "abzug_match") {
        b.zylinderX({-0.0280f, -0.030f, -0.030f}, 0.014f, 0.004f, 0xC8372B);
        b.stahl({-0.0280f, -0.030f, -0.010f}, {0.004f, 0.007f, 0.026f}, 0xC8372B, Mat4{}, Form::Quader);
    }

    // --- Fest eingebautes 8x-Präzisions-Zielfernrohr mit weichen Übergängen -----
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        const float y = 0.096f, mz = 0.030f;
        b.zylinderZ({0.0f, y, mz}, 0.033f, 0.295f, DUNKEL);                                     // 34mm-Hauptrohr
        // Abgestufter Übergang zum Objektiv + Objektiv-Sonnenblende + glänzende Linse
        b.zylinderZ({0.0f, y, mz + 0.146f}, 0.043f, 0.020f, DUNKEL);
        b.zylinderZ({0.0f, y, mz + 0.188f}, 0.054f, 0.070f, DUNKEL);
        b.zylinderZ({0.0f, y, mz + 0.223f}, 0.047f, 0.004f, GLAS, InstanzArt::Glas);
        // Abgestuftes Okular mit Zoom-Ring, kleinem Verstellhebel & Gummi-Augenmuschel
        b.zylinderZ({0.0f, y, mz - 0.146f}, 0.040f, 0.016f, STAHL);
        b.stahl({0.018f, y + 0.016f, mz - 0.146f}, {0.006f, 0.016f, 0.006f}, STIFT, drehungZ(-0.6f)); // Zoom-Hebel
        b.zylinderZ({0.0f, y, mz - 0.172f}, 0.044f, 0.042f, DUNKEL);
        b.zylinderZ({0.0f, y, mz - 0.196f}, 0.047f, 0.012f, GUMMI, InstanzArt::WaffenPolymer); // Augenmuschel (endet bei -0.202)
        b.zylinderZ({0.0f, y, mz - 0.2025f}, 0.041f, 0.002f, SCHWARZ, InstanzArt::Normal);    // dunkler Linsen-Rand
        b.zylinderZ({0.0f, y, mz - 0.2035f}, 0.037f, 0.003f, GLAS, InstanzArt::Glas);         // offene glänzende Okularlinse
        // Verstelltürme mit silbernen Skalenringen
        b.zylinderY({0.0f, y + 0.026f, mz + 0.02f}, 0.024f, 0.022f, STAHL);
        b.zylinderY({0.0f, y + 0.019f, mz + 0.02f}, 0.0252f, 0.003f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({0.026f, y, mz + 0.02f}, 0.024f, 0.022f, STAHL);
        b.zylinderX({0.019f, y, mz + 0.02f}, 0.0252f, 0.003f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({-0.026f, y, mz + 0.02f}, 0.022f, 0.020f, DUNKEL); // Parallaxe
        b.zylinderX({-0.019f, y, mz + 0.02f}, 0.0232f, 0.0025f, STIFT, InstanzArt::WaffenBlank);
        // Schwere Montageringe mit Klemmschrauben
        for (float z : {mz - 0.070f, mz + 0.100f}) {
            b.stahl({0.0f, 0.063f, z}, {0.028f, 0.026f, 0.022f}, STAHL);
            b.zylinderZ({0.0f, y, z}, 0.041f, 0.022f, STAHL);
            b.zylinderX({-0.016f, 0.058f, z}, 0.007f, 0.005f, STIFT, InstanzArt::WaffenBlank);
            b.zylinderY({-0.019f, y + 0.015f, z}, 0.005f, 0.012f, STIFT, InstanzArt::WaffenBlank);
            b.zylinderY({0.019f, y + 0.015f, z}, 0.005f, 0.012f, STIFT, InstanzArt::WaffenBlank);
        }
        modell.visierHoehe = y;
    } else {
        b.setze(versetze(M4_OPTIK, sniper::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Magazin (5 Schuss, erweitert 10, kompakt 3): blankes Stahl-Kastenmagazin wie im Original ---
    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.03f * tief};
    const bool gross = t.form(Slot::Magazin) == "magazin_erweitert";
    const bool kurz = t.form(Slot::Magazin) == "magazin_kompakt";
    const float hoehe = gross ? 0.116f : (kurz ? 0.044f : 0.070f);
    const float oben = sniper::MAGAZIN.y + 0.030f, unten = oben - hoehe;
    if (!haltung.magazinWeg) {
        b.blank(Vec3{0.0f, 0.5f * (oben + unten), sniper::MAGAZIN.z} + versatz, {0.029f, hoehe, 0.084f}, 0x767C84);
        b.stahl(Vec3{0.0f, 0.5f * (oben + unten), sniper::MAGAZIN.z} + versatz, {0.031f, hoehe - 0.018f, 0.014f}, STAHL,
                Mat4{}, Form::Quader);
        b.stahl(Vec3{0.0f, unten - 0.004f, sniper::MAGAZIN.z} + versatz, {0.033f, 0.009f, 0.088f}, DUNKEL);
        if (t.hat(Slot::Munition)) {
            b.polymer(Vec3{0.0f, unten - 0.010f, sniper::MAGAZIN.z} + versatz, {0.026f, 0.006f, 0.060f},
                      t.farbeVon(Slot::Munition, 0xC8A23C));
        }
    }
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, sniper::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }

    // --- Unterlauf (Zweibein), Seitenschiene, Anhänger --------------------------
    b.setze(versetze(M4_UNTERLAUF, sniper::UNTERLAUF, 1.15f));
    zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff);
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, sniper::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, sniper::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Hände: rechts am Griff (beim Repetieren am Knauf), links unter dem Vorderschaft ---
    if (haltung.haende) {
        Vec3 rechteHand = sniper::GRIFF + Vec3{0.004f, 0.006f, 0.007f};
        if (handKnauf > 0.0f) rechteHand = mische(rechteHand, knauf + Vec3{0.012f, -0.014f, -0.012f}, handKnauf);
        Vec3 linkeHand{-0.004f, -0.050f, 0.30f};
        const float zumMagazin = sanft(tief * 2.5f);
        if (zumMagazin > 0.0f) {
            linkeHand = mische(linkeHand, Vec3{-0.004f, unten - 0.022f, sniper::MAGAZIN.z} + versatz, zumMagazin);
        }
        zeichneHaendeLangwaffe(b, rechteHand, linkeHand);
    }
}

Vec3 slotAnkerScharfschuetze(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.130f, 0.03f};
    case Slot::Muendung: return {0.0f, sniper::LAUF_Y, 0.86f};
    case Slot::Lauf: return {0.0f, 0.045f, 0.62f};
    case Slot::Unterlauf: return {0.0f, -0.075f, 0.47f};
    case Slot::Magazin: return {0.0f, -0.125f, 0.065f};
    case Slot::Munition: return {-0.024f, 0.014f, 0.075f};
    case Slot::Schaft: return {0.0f, -0.010f, -0.34f};
    case Slot::Griff: return {0.0f, -0.125f, -0.10f};
    case Slot::Seitenschiene: return {-0.036f, -0.010f, 0.36f};
    case Slot::Abzug: return {0.0f, -0.062f, -0.030f};
    case Slot::UmbauKit: return {0.075f, 0.0f, -0.06f};
    case Slot::Kosmetik: return {0.0f, -0.020f, 0.30f};
    case Slot::Anhaenger: return sniper::ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
