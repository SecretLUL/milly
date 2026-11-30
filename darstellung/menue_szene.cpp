#include "darstellung/menue_szene.h"

#include "darstellung/waffenmodell.h"
#include "kern/mathe.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

namespace {

// --- Maße der Werkstatt (der Raum selbst steht in szenenbild.cpp, fuegeWerkstattHinzu) ----------------------
constexpr float WAND_RECHTS = 4.2f;   // die Wand mit dem Tor
constexpr float WAND_VORN = 1.5f;     // die Wand hinter der Kamera
constexpr float WAND_HINTEN = -3.5f;  // die Rückwand (gibt es schon)
constexpr float WAND_LINKS = -3.6f;   // die linke Wand (gibt es schon)
constexpr float DECKE = 2.85f;        // Unterkante der Decke
const Vec3 PROFIL_FIGUR_ORT{2.5f, 0.0f, -0.20f}; // Spieler-Profil: hier steht die eigene Figur (unter der Lampe vor dem Tor)
constexpr float TOR_Z0 = -3.1f, TOR_Z1 = 0.3f, TOR_HOEHE = 2.6f;
constexpr float RAMPE_ENDE = 7.0f;    // so weit reicht der Boden vor dem Tor (Laderampe)

// Wo die Werkstatt über dem Gelände „hängt“: Dieser Punkt der Map liegt im Nullpunkt der Werkstatt, und die Map
// ist um die Hochachse gedreht. So blickt man durch das Tor von einer Laderampe im Obergeschoss über den Hof.
// Von der Südseite des Hofs nach Norden: vorn der Hof, dahinter die Halle.
constexpr Vec3 GELAENDE_ORT{6.0f, 7.0f, 34.0f};
constexpr float GELAENDE_DREHUNG = -0.5f * PI + 0.12f;

constexpr float FAHRT_DAUER = 0.75f; // Sekunden für eine Kamerafahrt

float winkelMische(float a, float b, float t) {
    float d = std::fmod(b - a, 2.0f * PI);
    if (d > PI) d -= 2.0f * PI;
    if (d < -PI) d += 2.0f * PI;
    return a + d * t;
}

KameraDaten blickAuf(Vec3 auge, Vec3 ziel, float sichtfeld) {
    KameraDaten k;
    k.auge = auge;
    const Vec3 d = ziel - auge;
    k.gier = std::atan2(d.x, d.z);
    k.neigung = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    k.sichtfeldGrad = sichtfeld;
    return k;
}

// Die Kamera einer Ansicht. zeit: für das ruhige Schweben über dem Tisch.
KameraDaten kameraVon(MenueAnsicht ansicht, const MenueSzeneDaten& daten) {
    const float t = static_cast<float>(daten.zeit);
    // Bei schmalem Bild (4:3, 16:10) geht die Kamera etwas zurück, damit das Loadout im Bild bleibt.
    const float schmal = std::clamp((16.0f / 9.0f) / std::max(daten.seitenverhaeltnis, 0.5f), 1.0f, 1.45f);
    switch (ansicht) {
    case MenueAnsicht::Tisch: {
        const Vec3 schweben{0.035f * std::sin(0.23f * t), 0.018f * std::sin(0.31f * t + 1.0f), 0.02f * std::sin(0.17f * t)};
        const Vec3 auge = Vec3{-0.42f, 1.68f + 0.30f * (schmal - 1.0f), -0.74f + 0.9f * (schmal - 1.0f)} + schweben;
        return blickAuf(auge, {-0.50f, 0.93f, -2.2f}, 48.0f);
    }
    case MenueAnsicht::Tor: {
        const Vec3 schweben{0.0f, 0.012f * std::sin(0.29f * t), 0.02f * std::sin(0.21f * t)};
        return blickAuf(Vec3{0.35f - 0.8f * (schmal - 1.0f), 1.55f, -1.15f} + schweben, {WAND_RECHTS, 1.15f, -2.4f}, 50.0f);
    }
    case MenueAnsicht::Lobby:
        // Bis zu 10 Figuren in 2 versetzten Reihen (5 vorne, 5 hinten) frei zwischen linkem Menü und rechter Trupp-Liste.
        return blickAuf({-1.75f - 1.3f * (schmal - 1.0f), 1.66f, -1.05f}, {3.20f, 0.96f, -1.18f}, 55.0f);
    case MenueAnsicht::Profil: {
        // Die Figur steht bei PROFIL_FIGUR_ORT; die Kamera blickt gerade an ihr vorbei, damit sie im rechten
        // Bilddrittel steht (links liegt die Profil-Seite). Bei Skin und Accessoires rückt die Kamera näher.
        const float seite = daten.profilNah ? 0.72f : 0.98f;
        const float abstand = (daten.profilNah ? 2.15f : 2.95f) + 1.2f * (schmal - 1.0f);
        const float hoehe = daten.profilNah ? 1.32f : 1.08f;
        const float z = PROFIL_FIGUR_ORT.z - seite; // Kamera links an der Figur vorbei: Die Figur steht rechts im Bild
        return blickAuf({PROFIL_FIGUR_ORT.x - abstand, hoehe + 0.12f, z}, {PROFIL_FIGUR_ORT.x, hoehe, z}, 40.0f);
    }
    case MenueAnsicht::Werkbank: break;
    }
    return werkbankKamera(daten.werkbankAnsicht);
}

KameraDaten mischeKamera(const KameraDaten& a, const KameraDaten& b, float t) {
    KameraDaten k;
    k.auge = mische(a.auge, b.auge, t);
    k.gier = winkelMische(a.gier, b.gier, t);
    k.neigung = mische(a.neigung, b.neigung, t);
    k.rolle = mische(a.rolle, b.rolle, t);
    k.sichtfeldGrad = mische(a.sichtfeldGrad, b.sichtfeldGrad, t);
    return k;
}

void mischeFeld(float* ziel, const float* a, const float* b, float t) {
    for (int i = 0; i < 3; ++i) ziel[i] = mische(a[i], b[i], t);
}

// Licht der Menü-Szene: später Nachmittag wie auf dem Gelände, die Sonne steht aber rechts hinter der Kamera
// (über dem Tor), damit ihr warmes Licht von der Torseite auf den Tisch fällt. Auf dem Weg zur Werkbank
// blendet es nahtlos in die dunkle Studio-/Werkstatt-Stimmung der Werkbank über.
Stimmung menueStimmung(float werkbankAnteil, const WerkbankAnsicht& werkbankAnsicht) {
    Stimmung a = stimmungNachmittag();
    a.lichtRichtung = normiert({-0.62f, -0.58f, -0.52f});
    const Stimmung b = werkbankStimmung(werkbankAnsicht);
    const float t = sanft(werkbankAnteil);
    Stimmung s = a;
    s.lichtRichtung = normiert(mische(a.lichtRichtung, b.lichtRichtung, t));
    mischeFeld(s.lichtFarbe, a.lichtFarbe, b.lichtFarbe, t);
    mischeFeld(s.himmelFarbe, a.himmelFarbe, b.himmelFarbe, t);
    mischeFeld(s.bodenFarbe, a.bodenFarbe, b.bodenFarbe, t);
    mischeFeld(s.nebelFarbe, a.nebelFarbe, b.nebelFarbe, t);
    s.nebelDichte = mische(a.nebelDichte, b.nebelDichte, t);
    s.sonneStaerke = mische(a.sonneStaerke, b.sonneStaerke, t);
    return s;
}

void schiebe(std::vector<Instanz>& ziel, const Mat4& lage, unsigned int farbe, InstanzArt art = InstanzArt::Normal,
             Form form = Form::Quader) {
    ziel.push_back(macheInstanz(lage, farbe, art, form));
}

// Die Wände, die Decke und die Laderampe um den Raum der Werkbank (dort fehlen sie, weil die Kamera der Werkbank
// sie nie sieht). Sie werfen keinen Schatten: So bleibt das Licht auf dem Tisch dasselbe wie in der Werkbank.
void fuegeRaumHinzu(std::vector<Instanz>& z) {
    const unsigned int beton = 0x3A414B, betonDunkel = 0x262C34, stahl = 0x1E232A, gelb = 0xC6921A;
    const float tiefe = WAND_VORN - WAND_HINTEN;
    const float mitteZ = 0.5f * (WAND_VORN + WAND_HINTEN);
    // Wand rechts mit dem Tor: zwei Pfeiler und ein Sturz.
    schiebe(z, verschiebung({WAND_RECHTS, 1.6f, 0.5f * (WAND_HINTEN + TOR_Z0)}) * skalierung({0.3f, 8.0f, TOR_Z0 - WAND_HINTEN}),
            beton, InstanzArt::Beton);
    schiebe(z, verschiebung({WAND_RECHTS, 1.6f, 0.5f * (TOR_Z1 + WAND_VORN)}) * skalierung({0.3f, 8.0f, WAND_VORN - TOR_Z1}), beton,
            InstanzArt::Beton);
    schiebe(z, verschiebung({WAND_RECHTS, 0.5f * (TOR_HOEHE + 5.6f), 0.5f * (TOR_Z0 + TOR_Z1)}) *
                   skalierung({0.3f, 5.6f - TOR_HOEHE, TOR_Z1 - TOR_Z0}),
            beton, InstanzArt::Beton);
    // Stahlrahmen des Tors und das hochgerollte Tor darüber.
    schiebe(z, verschiebung({WAND_RECHTS - 0.05f, 0.5f * TOR_HOEHE, TOR_Z0 + 0.06f}) * skalierung({0.42f, TOR_HOEHE, 0.12f}), stahl,
            InstanzArt::Gitterrost);
    schiebe(z, verschiebung({WAND_RECHTS - 0.05f, 0.5f * TOR_HOEHE, TOR_Z1 - 0.06f}) * skalierung({0.42f, TOR_HOEHE, 0.12f}), stahl,
            InstanzArt::Gitterrost);
    schiebe(z, verschiebung({WAND_RECHTS - 0.12f, TOR_HOEHE + 0.02f, 0.5f * (TOR_Z0 + TOR_Z1)}) *
                   skalierung({0.5f, 0.36f, TOR_Z1 - TOR_Z0 + 0.1f}),
            0x4A525C, InstanzArt::Gitterrost, Form::Fase);
    // Gelb-schwarze Warnkante am Boden unter dem Tor.
    for (int i = 0; i < 12; ++i) {
        const float zz = TOR_Z0 + (static_cast<float>(i) + 0.5f) * (TOR_Z1 - TOR_Z0) / 12.0f;
        schiebe(z, verschiebung({WAND_RECHTS, 0.004f, zz}) * skalierung({0.32f, 0.012f, (TOR_Z1 - TOR_Z0) / 12.0f}),
                i % 2 == 0 ? gelb : 0x1C1E22);
    }
    // Wand hinter der Kamera und die Decke.
    schiebe(z, verschiebung({0.5f * (WAND_LINKS + WAND_RECHTS), 1.6f, WAND_VORN + 0.1f}) *
                   skalierung({WAND_RECHTS - WAND_LINKS + 0.4f, 8.0f, 0.2f}),
            betonDunkel, InstanzArt::Beton);
    schiebe(z, verschiebung({0.5f * (WAND_LINKS + WAND_RECHTS), DECKE + 0.15f, mitteZ}) *
                   skalierung({WAND_RECHTS - WAND_LINKS + 0.4f, 0.3f, tiefe + 0.4f}),
            0x242A32, InstanzArt::Beton);
    // Zwei Stahlträger unter der Decke und eine zweite Lampe vor dem Tor.
    for (const float xx : {-1.6f, 2.2f}) {
        schiebe(z, verschiebung({xx, DECKE - 0.09f, mitteZ}) * skalierung({0.16f, 0.18f, tiefe}), stahl, InstanzArt::Gitterrost);
    }
    schiebe(z, verschiebung({2.6f, DECKE - 0.30f, -1.4f}) * skalierung({0.03f, 0.6f, 0.03f}), 0x262A30, InstanzArt::Normal,
            Form::Zylinder);
    schiebe(z, verschiebung({2.6f, DECKE - 0.62f, -1.4f}) * skalierung({0.30f, 0.09f, 0.95f}), 0x2E343B, InstanzArt::Gitterrost,
            Form::Fase);
    schiebe(z, verschiebung({2.6f, DECKE - 0.675f, -1.4f}) * skalierung({0.18f, 0.025f, 0.84f}), 0xFFF2D2, InstanzArt::Leuchtend,
            Form::Fase);
    // Laderampe vor dem Tor mit Geländer.
    const float rampeMitte = 0.5f * (WAND_RECHTS + RAMPE_ENDE);
    schiebe(z, verschiebung({rampeMitte, -0.2f, 0.5f * (TOR_Z0 + TOR_Z1)}) *
                   skalierung({RAMPE_ENDE - WAND_RECHTS + 0.1f, 0.3f, TOR_Z1 - TOR_Z0 + 1.6f}),
            0x4E545C, InstanzArt::Gitterrost);
    for (int i = 0; i <= 4; ++i) {
        const float zz = TOR_Z0 - 0.7f + static_cast<float>(i) * (TOR_Z1 - TOR_Z0 + 1.4f) / 4.0f;
        schiebe(z, verschiebung({RAMPE_ENDE - 0.08f, 0.52f, zz}) * skalierung({0.05f, 1.05f, 0.05f}), gelb, InstanzArt::Gitterrost);
    }
    for (const float yy : {0.55f, 1.04f}) {
        schiebe(z, verschiebung({RAMPE_ENDE - 0.08f, yy, 0.5f * (TOR_Z0 + TOR_Z1)}) *
                       skalierung({0.045f, 0.045f, TOR_Z1 - TOR_Z0 + 1.45f}),
                gelb, InstanzArt::Gitterrost);
    }
    // Ein paar Dinge an der rechten Wand, damit der Raum bewohnt wirkt: Spind, Kisten, Fass.
    schiebe(z, verschiebung({3.72f, 1.0f, 0.95f}) * skalierung({0.55f, 2.0f, 0.9f}), 0x3D5266, InstanzArt::Gitterrost, Form::Fase);
    schiebe(z, verschiebung({3.43f, 1.35f, 0.95f}) * skalierung({0.02f, 0.5f, 0.02f}), 0x9AA2AB, InstanzArt::Gitterrost);
    schiebe(z, verschiebung({3.6f, 0.3f, -3.25f}) * drehungY(0.2f) * skalierung({0.7f, 0.6f, 0.35f}), 0x4A583E, InstanzArt::Normal,
            Form::Fase);
    schiebe(z, verschiebung({-3.0f, 0.45f, 0.7f}) * skalierung({0.58f, 0.9f, 0.58f}), 0x2F5E8C, InstanzArt::Rost, Form::Zylinder);
}

MenueSzeneZahlen g_zahlen;

} // namespace

MenueSzeneZahlen letzteMenueSzeneZahlen() {
    return g_zahlen;
}

Vec3 lobbyFigurOrt(int platz) {
    const int p = std::clamp(platz, 0, MAX_KOOP_SPIELER - 1);
    const int reihe = p / 5;   // 0 = vordere 5er-Reihe, 1 = hintere versetzte 5er-Reihe
    const int spalte = p % 5;
    const float x = reihe == 0 ? 2.70f : 3.65f;
    const float zStart = reihe == 0 ? -2.72f : -2.39f;
    return {x, 0.0f, zStart + 0.66f * static_cast<float>(spalte)};
}

void MenueKamera::fahreZu(MenueAnsicht ziel, float dauer) {
    if (ziel == ziel_) return;
    dauer_ = std::max(dauer > 0.0f ? dauer : FAHRT_DAUER, 0.05f);
    if (gesprungen_) {
        // Gerade erst an eine Ansicht gesprungen: Die Fahrt beginnt genau dort.
        startAnsicht_ = ziel_;
        startAusAnsicht_ = true;
    } else if (!hatJetzt_) { // noch kein Bild gezeichnet: ohne Fahrt
        ziel_ = ziel;
        anteil_ = 1.0f;
        hatStart_ = false;
        return;
    } else {
        start_ = jetzt_;
        startWerkbank_ = jetztWerkbank_;
        startAusAnsicht_ = false;
    }
    ziel_ = ziel;
    hatStart_ = true;
    anteil_ = 0.0f;
    gesprungen_ = false;
}

void MenueKamera::springeZu(MenueAnsicht ziel) {
    ziel_ = ziel;
    anteil_ = 1.0f;
    hatStart_ = false;
    startAusAnsicht_ = false;
    gesprungen_ = true;
}

void MenueKamera::schritt(float sekunden) {
    if (anteil_ < 1.0f) anteil_ = std::min(1.0f, anteil_ + std::max(sekunden, 0.0f) / std::max(dauer_, 0.05f));
}

void baueMenueBild(const MenueSzeneDaten& daten, MenueKamera& kamera, Szenenbild& bild, Stimmung* stimmung) {
    bild.welt.clear();
    bild.nah.clear();
    bild.weich.clear();
    bild.effekte = BildEffekte{};
    g_zahlen = MenueSzeneZahlen{};

    // --- Kamera: von dort, wo die Fahrt begann, weich zur Ansicht des Ziels -----------------------------------
    if (kamera.hatStart_ && kamera.startAusAnsicht_) {
        kamera.start_ = kameraVon(kamera.startAnsicht_, daten);
        kamera.startWerkbank_ = kamera.startAnsicht_ == MenueAnsicht::Werkbank ? 1.0f : 0.0f;
        kamera.startAusAnsicht_ = false;
    }
    kamera.gesprungen_ = false;
    const KameraDaten zielKamera = kameraVon(kamera.ziel_, daten);
    const float zielWerkbank = kamera.ziel_ == MenueAnsicht::Werkbank ? 1.0f : 0.0f;
    const float t = kamera.hatStart_ ? sanft(kamera.anteil_) : 1.0f;
    bild.kamera = kamera.hatStart_ ? mischeKamera(kamera.start_, zielKamera, t) : zielKamera;
    const float werkbank = kamera.hatStart_ ? mische(kamera.startWerkbank_, zielWerkbank, t) : zielWerkbank;
    kamera.jetzt_ = bild.kamera;
    kamera.jetztWerkbank_ = werkbank;
    kamera.hatJetzt_ = true;
    if (stimmung) *stimmung = menueStimmung(werkbank, daten.werkbankAnsicht);

    bild.schattenMitte = mische(Vec3{1.0f, 1.0f, -1.9f}, Vec3{0.0f, 1.30f, -2.0f}, werkbank);
    bild.schattenRadius = mische(5.5f, 3.0f, werkbank);

    // --- Der Raum der Werkbank mit seinen Lichtern -----------------------------------------------------------
    fuegeWerkstattHinzu(bild, daten.werkbankAnsicht);
    // Im Hauptmenü/Lobby das Volumen-Spotlight dezent halten, erst beim Einfahren in die Werkbank voll entfalten.
    if (bild.effekte.lichtKegelAnzahl > 0) {
        bild.effekte.lichtKegel[0].farbe[3] *= mische(0.40f, 1.0f, werkbank);
    }
    // Ein warmes Licht vor dem Tor (für die Figuren der Lobby); es verschwindet auf dem Weg zur Werkbank.
    if (bild.effekte.lichterAnzahl < MAX_LICHTER && werkbank < 0.99f) {
        PunktLicht& licht = bild.effekte.lichter[bild.effekte.lichterAnzahl++];
        licht.ort = {2.6f, DECKE - 0.8f, -1.4f};
        licht.farbe[0] = 1.35f * (1.0f - werkbank);
        licht.farbe[1] = 1.12f * (1.0f - werkbank);
        licht.farbe[2] = 0.86f * (1.0f - werkbank);
        licht.radius = 5.5f;
    }

    // --- Das Loadout auf dem Tisch ---------------------------------------------------------------------------
    if (daten.werte && daten.loadout) {
        const Werte& werte = *daten.werte;
        const Loadout& loadout = *daten.loadout;
        // Idee 3 („Taktik-Tisch“): Beim Wechsel zwischen Hauptmenü und Loadout-Tisch (tischAnteil == 1)
        // bleibt heben == 0 – das komplette Loadout bleibt auf dem Tisch liegen, nichts verschwindet.
        // Beim Direktausstieg per B aus Umbau/Skins/Wechsler (tischAnteil == 0) senkt sich genau die
        // angezeigte Waffe weich auf ihren Tischplatz ab, während das restliche Loadout wieder einblendet.
        const float buehnenTisch = werkbankTischAnteil(daten.werkbankAnsicht);
        const float heben = werkbank * (1.0f - buehnenTisch);
        const TischLoadoutZahlen tz =
            fuegeTischLoadoutHinzu(bild, werte, loadout, daten.werkbankAnsicht, daten.werkbankWaffe, heben);
        g_zahlen.primaer = tz.primaer;
        g_zahlen.pistole = tz.pistole;
        g_zahlen.granaten = tz.granaten;
        g_zahlen.platten = tz.platten;

        // --- Koop-Lobby: die Spieler vor dem Tor, mit ihren wirklich gebauten Waffen ------------------------
        const std::size_t vorFiguren = bild.welt.size();
        if (kamera.ziel_ == MenueAnsicht::Lobby || (kamera.hatStart_ && kamera.anteil_ < 1.0f)) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const MenueSzeneDaten::LobbyPlatz& platz = daten.lobby[static_cast<std::size_t>(p)];
                if (!platz.belegt) continue;
                // Leicht zur Mitte gedreht, damit beide 5er-Reihen natürlich wirken.
                const int spalte = p % 5;
                const float gier = -0.5f * PI + 0.08f * (static_cast<float>(spalte) - 2.0f);
                fuegeLobbyFigurHinzu(bild.welt, werte, platz.loadout, lobbyFigurOrt(p), gier,
                                     static_cast<float>(daten.zeit) * 0.9f + 1.7f * static_cast<float>(p), &platz.aussehen);
            }
        }
        // --- Spieler-Profil: die eigene Figur, zur Kamera gedreht (mit der Maus drehbar) ---------------------
        if (daten.profilFigur && (kamera.ziel_ == MenueAnsicht::Profil || (kamera.hatStart_ && kamera.anteil_ < 1.0f))) {
            fuegeLobbyFigurHinzu(bild.welt, werte, loadout, PROFIL_FIGUR_ORT, -0.5f * PI + daten.profilDrehung,
                                 static_cast<float>(daten.zeit) * 0.9f, &daten.profilAussehen);
        }
        g_zahlen.figuren = static_cast<int>(bild.welt.size() - vorFiguren);
    }

    // --- Ab hier wirft nichts mehr Schatten: Deckenlampe, Wände, Decke, Rampe und das Gelände vor dem Tor ----
    const std::size_t vorOhneSchatten = bild.welt.size();
    // Hängende Werkbank-Deckenlampe immer sichtbar (auch bei werkbank == 1.0f, z. B. Loadout-Hauptmenü),
    // aber ohne Schattenwurf, damit ihr Schirm keinen diagonalen Schatten über die Rückwand wirft.
    const bool lampeGedimmt = werkbank > 0.5f && daten.werkbankAnsicht.buehnenModus == WerkbankBuehnenModus::Loadout;
    schiebe(bild.welt, verschiebung({0.0f, 2.58f, -2.00f}) * skalierung({0.028f, 0.62f, 0.028f}), 0x1A1E24,
            InstanzArt::Normal, Form::Zylinder);
    schiebe(bild.welt, verschiebung({0.0f, 2.28f, -2.00f}) * skalierung({0.64f, 0.11f, 0.36f}), 0x1B2027,
            InstanzArt::Gitterrost, Form::Fase);
    schiebe(bild.welt, verschiebung({0.0f, 2.215f, -2.00f}) * skalierung({0.74f, 0.032f, 0.44f}), 0x262C34,
            InstanzArt::Gitterrost, Form::Fase);
    schiebe(bild.welt, verschiebung({0.0f, 2.192f, -2.00f}) * skalierung({0.56f, 0.022f, 0.26f}),
            lampeGedimmt ? 0xD8A866 : 0xFFE2AD, InstanzArt::Leuchtend, Form::Fase);
    if (werkbank < 0.995f) {
        fuegeRaumHinzu(bild.welt);
        if (daten.welt && daten.zustand && daten.einstellungen) {
            // Das Gelände ändert sich im Menü nicht: einmal bauen und merken (bis eine andere Welt kommt).
            static const Welt* gemerktWelt = nullptr;
            static std::uint64_t gemerktTakt = ~std::uint64_t{0};
            static std::vector<Instanz> gelaende;
            const std::uint64_t takt = static_cast<std::uint64_t>(daten.zustand->takt);
            if (gemerktWelt != daten.welt || gemerktTakt != takt) {
                gemerktWelt = daten.welt;
                gemerktTakt = takt;
                Szenenbild draussen;
                baueSzenenbild(*daten.welt, *daten.zustand, *daten.einstellungen, daten.seitenverhaeltnis, BlickLive{}, draussen);
                const Mat4 versatz = drehungY(GELAENDE_DREHUNG) * verschiebung(GELAENDE_ORT * -1.0f);
                gelaende.clear();
                gelaende.reserve(draussen.welt.size());
                for (const Instanz& teil : draussen.welt) {
                    Mat4 lage;
                    std::memcpy(lage.m, teil.lage, sizeof lage.m);
                    const Mat4 neu = versatz * lage;
                    // Was in den Raum hineinragen würde, bleibt weg (die Werkstatt hängt frei über dem Gelände).
                    const Vec3 ort = ortVon(neu);
                    if (ort.x < WAND_RECHTS + 1.0f && ort.x > WAND_LINKS - 1.0f && ort.z > WAND_HINTEN - 1.0f &&
                        ort.z < WAND_VORN + 1.0f && ort.y > -0.5f) {
                        continue;
                    }
                    Instanz kopie = teil;
                    std::memcpy(kopie.lage, neu.m, sizeof kopie.lage);
                    gelaende.push_back(kopie);
                }
            }
            bild.welt.insert(bild.welt.end(), gelaende.begin(), gelaende.end());
            g_zahlen.gelaende = static_cast<int>(gelaende.size());
        }
    }
    bild.effekte.ohneSchatten = static_cast<int>(bild.welt.size() - vorOhneSchatten);
}

} // namespace milly
