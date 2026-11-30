// Spieler-Profil (30.11.2026): die Figur des Spielers in der dritten Person – Skin (Farben der Körperteile und
// der Ausrüstung) und Accessoires (Kopf, Gesicht, Rücken). Benutzt von den Koop-Mitspielern in der Runde, den
// Figuren der Lobby und der Vorschau auf der Profil-Seite. Gegner zeichnet weiter szenenbild_figuren.cpp.
//
// Die Trefferzonen kommen aus dem Spielkern (kern/figuren.cpp) und ändern sich durch nichts hier: Hüte, Ohren und
// Umhänge sind reines Aussehen.
#include "darstellung/szenenbild.h"

#include "darstellung/farbe.h"
#include "darstellung/szenenbild_intern.h"
#include "kern/fortschritt.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

// Farben des Standard-Skins „Spezialeinheit“ (so sahen Mitspieler schon immer aus), in der Reihenfolge der
// palette in fortschritt.toml: Helm, Oberkörper, Hüfte, Oberarm, Unterarm, Oberschenkel, Unterschenkel,
// Weste, Taschen, Rucksack, Ausrüstung.
constexpr unsigned int STANDARD_PALETTE[SpielerOptik::FARBEN] = {0x1E3D5C, 0x284B6E, 0x222B36, 0x314254, 0x3A4E62, 0x25303C,
                                                                 0x1E2630, 0x5D4530, 0x463424, 0x3C352B, 0x1D1E21};
constexpr unsigned int HAUT = 0xC99B77, SOHLE = 0x14171A;

unsigned int grundFarbe(const SpielerOptik& o, TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return HAUT;
    case TeilArt::Helm: return o.palette[0];
    case TeilArt::Brust: return o.palette[1];
    case TeilArt::Huefte: return o.palette[2];
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return o.palette[3];
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return o.palette[4];
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return o.palette[5];
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return o.palette[6];
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return SOHLE;
    case TeilArt::Waffe: return 0x141618;
    }
    return o.palette[1];
}

// Die Lage eines Körperteils ohne seine Größe: ein Rahmen in Metern, dessen Ursprung in der Mitte des Teils liegt
// (x = links der Figur, y = oben, z = vorn). Daran docken die Accessoires an.
Mat4 rahmenVon(const Mat4& lage) {
    const Vec3 sx{lage.m[0], lage.m[1], lage.m[2]}, sy{lage.m[4], lage.m[5], lage.m[6]}, sz{lage.m[8], lage.m[9], lage.m[10]};
    return lage * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f), 1.0f / std::max(laenge(sy), 1.0e-4f),
                              1.0f / std::max(laenge(sz), 1.0e-4f)});
}

// Kleiner Baukasten für Accessoires: Teile in Metern im Rahmen eines Körperteils.
struct Anbau {
    std::vector<Instanz>& welt;
    std::vector<Instanz>& leuchtend;
    Mat4 rahmen;
    void teil(Vec3 ort, Vec3 groesse, unsigned int farbe, Form form = Form::Fase) {
        welt.push_back(macheInstanz(rahmen * verschiebung(ort) * skalierung(groesse), farbe, InstanzArt::Warm, form));
    }
    void gedreht(Vec3 ort, const Mat4& drehung, Vec3 groesse, unsigned int farbe, Form form = Form::Fase) {
        welt.push_back(macheInstanz(rahmen * verschiebung(ort) * drehung * skalierung(groesse), farbe, InstanzArt::Warm, form));
    }
    void glas(Vec3 ort, Vec3 groesse, unsigned int farbe) {
        welt.push_back(macheInstanz(rahmen * verschiebung(ort) * skalierung(groesse), farbe, InstanzArt::Glas, Form::Fase));
    }
    void licht(Vec3 ort, const Mat4& drehung, Vec3 groesse, unsigned int farbe, Form form = Form::Quader) {
        leuchtend.push_back(macheInstanz(rahmen * verschiebung(ort) * drehung * skalierung(groesse), farbe, InstanzArt::Leuchtend, form));
    }
};

const Mat4 OHNE_DREHUNG = drehungY(0.0f);

// --- Kopf: Der Rahmen liegt in der Mitte des Kopfes (20 x 22 x 21 cm). `oben` ist die Höhe, auf der etwas
// aufsitzt: auf dem Helm (14,5 cm über der Kopfmitte) oder, wenn der Hut den Helm ersetzt, auf dem Kopf (11 cm).
void baueKopfAccessoire(Anbau& a, const std::string& id, unsigned int farbe, float oben, float zeit) {
    if (id == "kopf_baerenohren") {
        for (const float seite : {-1.0f, 1.0f}) {
            a.gedreht({0.088f * seite, oben + 0.030f, 0.0f}, drehungX(0.5f * PI), {0.085f, 0.034f, 0.085f}, farbe, Form::Zylinder);
            a.gedreht({0.088f * seite, oben + 0.030f, 0.014f}, drehungX(0.5f * PI), {0.048f, 0.012f, 0.048f},
                      helleAuf(farbe, 0.55f), Form::Zylinder);
        }
    } else if (id == "kopf_basecap") {
        a.teil({0.0f, oben + 0.020f, -0.004f}, {0.218f, 0.085f, 0.228f}, farbe);                          // Kappe
        a.teil({0.0f, oben + 0.066f, -0.004f}, {0.030f, 0.014f, 0.030f}, helleAuf(farbe, 0.35f), Form::Zylinder); // Knopf
        a.gedreht({0.0f, oben - 0.012f, 0.158f}, drehungX(0.10f), {0.176f, 0.014f, 0.110f}, dunkler(farbe, 0.72f)); // Schirm
        a.teil({0.0f, oben + 0.016f, 0.112f}, {0.090f, 0.050f, 0.008f}, 0xF2F4F7);                        // Emblem vorn
    } else if (id == "kopf_partyhut") {
        // Spitzer Hut aus einem Kegel mit Ringen und Bommel.
        a.teil({0.0f, oben + 0.105f, 0.0f}, {0.150f, 0.210f, 0.150f}, farbe, Form::Kegel);
        a.teil({0.0f, oben + 0.014f, 0.0f}, {0.160f, 0.028f, 0.160f}, 0xFFD75A, Form::Zylinder);
        a.teil({0.0f, oben + 0.092f, 0.0f}, {0.094f, 0.020f, 0.094f}, 0x5FE0D0, Form::Zylinder);
        a.teil({0.0f, oben + 0.222f, 0.0f}, {0.040f, 0.040f, 0.040f}, 0xF2F4F7);
    } else if (id == "kopf_cowboyhut") {
        const unsigned int dunkel = dunkler(farbe, 0.62f);
        a.teil({0.0f, oben + 0.004f, 0.0f}, {0.400f, 0.016f, 0.400f}, farbe, Form::Zylinder);  // Krempe
        a.gedreht({0.192f, oben + 0.020f, 0.0f}, drehungZ(0.55f), {0.060f, 0.014f, 0.300f}, farbe); // hochgebogene Seiten
        a.gedreht({-0.192f, oben + 0.020f, 0.0f}, drehungZ(-0.55f), {0.060f, 0.014f, 0.300f}, farbe);
        a.teil({0.0f, oben + 0.066f, 0.0f}, {0.216f, 0.120f, 0.226f}, farbe, Form::Kegelstumpf); // Krone
        a.teil({0.0f, oben + 0.024f, 0.0f}, {0.222f, 0.026f, 0.232f}, dunkel, Form::Zylinder);  // Hutband
        a.teil({0.0f, oben + 0.024f, 0.112f}, {0.030f, 0.030f, 0.010f}, 0xE8B93A);             // Schnalle
    } else if (id == "kopf_teufelshoerner") {
        for (const float seite : {-1.0f, 1.0f}) {
            a.gedreht({0.072f * seite, oben + 0.030f, 0.030f}, drehungZ(-0.35f * seite), {0.046f, 0.070f, 0.046f}, farbe,
                      Form::Kegelstumpf);
            a.gedreht({0.094f * seite, oben + 0.082f, 0.030f}, drehungZ(-0.75f * seite), {0.026f, 0.064f, 0.026f},
                      helleAuf(farbe, 0.18f), Form::Kegel);
        }
    } else if (id == "kopf_heiligenschein") {
        // Leuchtender Ring aus zwölf Stücken, der ganz leicht über dem Kopf schwebt und sich dreht.
        const float hoehe = oben + 0.105f + 0.008f * std::sin(1.7f * zeit);
        for (int i = 0; i < 12; ++i) {
            const float w = 0.5236f * static_cast<float>(i) + 0.4f * zeit;
            a.licht({0.105f * std::sin(w), hoehe, 0.105f * std::cos(w)}, drehungY(w), {0.058f, 0.016f, 0.020f}, farbe);
        }
    } else if (id == "kopf_krone") {
        a.teil({0.0f, oben + 0.022f, 0.0f}, {0.215f, 0.044f, 0.215f}, farbe, Form::Zylinder); // Reif
        for (int i = 0; i < 6; ++i) {
            const float w = 1.0472f * static_cast<float>(i);
            const Vec3 ort{0.094f * std::sin(w), oben + 0.070f, 0.094f * std::cos(w)};
            a.gedreht(ort, drehungY(w), {0.040f, 0.056f, 0.016f}, helleAuf(farbe, 0.12f), Form::Kegel);
            a.gedreht({0.104f * std::sin(w), oben + 0.022f, 0.104f * std::cos(w)}, drehungY(w), {0.020f, 0.020f, 0.012f},
                      i % 2 == 0 ? 0xD0261E : 0x2E7BD6);
        }
    }
}

// --- Gesicht: vorn am Kopf (die Vorderseite liegt bei z = +10,5 cm).
void baueGesichtAccessoire(Anbau& a, const std::string& id, unsigned int farbe) {
    if (id == "gesicht_sonnenbrille") {
        for (const float seite : {-1.0f, 1.0f}) {
            a.glas({0.050f * seite, 0.022f, 0.110f}, {0.082f, 0.048f, 0.014f}, farbe);                   // Gläser
            a.teil({0.103f * seite, 0.030f, 0.050f}, {0.010f, 0.012f, 0.124f}, 0x15171B, Form::Quader);  // Bügel
        }
        a.teil({0.0f, 0.036f, 0.110f}, {0.030f, 0.012f, 0.012f}, 0x15171B, Form::Quader);                // Steg
    } else if (id == "gesicht_schnurrbart") {
        for (const float seite : {-1.0f, 1.0f}) {
            a.gedreht({0.030f * seite, -0.046f, 0.110f}, drehungZ(-0.28f * seite), {0.060f, 0.022f, 0.016f}, farbe);
            a.gedreht({0.062f * seite, -0.040f, 0.108f}, drehungZ(0.55f * seite), {0.026f, 0.014f, 0.014f}, farbe);
        }
    } else if (id == "gesicht_clownsnase") {
        a.teil({0.0f, -0.012f, 0.124f}, {0.052f, 0.052f, 0.052f}, farbe);
        a.teil({0.012f, 0.004f, 0.148f}, {0.012f, 0.012f, 0.006f}, 0xFFFFFF, Form::Quader); // Glanzpunkt
    }
}

// --- Rücken: an der Brust (40 x 48 x 23 cm; die Rückseite liegt bei z = -11,5 cm). Ersetzt den Funk-Rucksack.
void baueRueckenAccessoire(Anbau& a, const std::string& id, unsigned int farbe, float zeit) {
    if (id == "ruecken_umhang") {
        const float wehen = 0.035f * std::sin(1.3f * zeit);
        a.teil({0.0f, 0.215f, -0.060f}, {0.440f, 0.050f, 0.200f}, dunkler(farbe, 0.80f));                  // Kragen
        a.gedreht({0.0f, -0.050f, -0.150f}, drehungX(0.10f + wehen), {0.400f, 0.520f, 0.020f}, farbe);     // oberes Tuch
        a.gedreht({0.0f, -0.500f, -0.215f + 0.3f * wehen}, drehungX(0.20f + 1.6f * wehen), {0.430f, 0.420f, 0.018f}, farbe);
        a.teil({0.0f, 0.205f, 0.062f}, {0.050f, 0.050f, 0.012f}, 0xE8B93A, Form::Zylinder);                // Spange vorn
    } else if (id == "ruecken_teddy") {
        const unsigned int hell = helleAuf(farbe, 0.42f);
        a.teil({0.0f, -0.020f, -0.180f}, {0.200f, 0.230f, 0.130f}, farbe);                     // Körper
        a.teil({0.0f, -0.030f, -0.250f}, {0.110f, 0.120f, 0.020f}, hell);                      // Bauch
        a.teil({0.0f, 0.170f, -0.185f}, {0.160f, 0.150f, 0.140f}, farbe);                      // Kopf
        a.teil({0.0f, 0.150f, -0.262f}, {0.070f, 0.055f, 0.030f}, hell);                       // Schnauze
        a.teil({0.0f, 0.162f, -0.280f}, {0.022f, 0.018f, 0.010f}, 0x15110D, Form::Quader);     // Nase
        for (const float seite : {-1.0f, 1.0f}) {
            a.gedreht({0.062f * seite, 0.250f, -0.185f}, drehungX(0.5f * PI), {0.062f, 0.030f, 0.062f}, farbe, Form::Zylinder); // Ohren
            a.teil({0.034f * seite, 0.196f, -0.258f}, {0.016f, 0.016f, 0.008f}, 0x15110D, Form::Quader);                   // Augen
            a.teil({0.118f * seite, 0.010f, -0.190f}, {0.060f, 0.150f, 0.070f}, farbe);                                    // Arme
            a.teil({0.060f * seite, -0.160f, -0.200f}, {0.074f, 0.090f, 0.090f}, farbe);                                   // Beine
            a.teil({0.110f * seite, 0.060f, 0.0f}, {0.036f, 0.400f, 0.250f}, 0x2A2622, Form::Quader);                      // Tragegurte
        }
    }
}

// --- Weibliche Figur (figur = "weiblich" im Skin): reines Aussehen. Die Körperteile werden um ihre eigene Mitte
// schlanker gezeichnet; Lage und Trefferzonen (kern/figuren.cpp) bleiben, wie sie sind. Kopf und Helm bleiben
// gleich groß, damit jedes Accessoire weiter passt.
Vec3 weiblichFaktor(TeilArt art) {
    switch (art) {
    case TeilArt::Brust: return {0.97f, 1.0f, 0.92f}; // Schultern fast voll breit, sonst klaffen Lücken zu den Armen
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts:
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return {0.86f, 1.0f, 0.86f};
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return {0.92f, 1.0f, 0.92f};
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts:
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return {0.88f, 1.0f, 0.90f};
    default: return {1.0f, 1.0f, 1.0f};
    }
}

// Haare im Rahmen des Kopfes (20 x 22 x 21 cm): hinten und an den Seiten bis zum Kinn, dazu ein kurzer hoher Zopf.
// Alles bleibt unter dem Helmrand (3 cm über der Kopfmitte) und unter dem Stirnband (ab 5,3 cm), damit Helm, Hüte
// und das Freund-Band unverändert passen und sichtbar bleiben.
void baueHaare(Anbau& a, unsigned int haar, unsigned int haargummi) {
    const unsigned int dunkel = dunkler(haar, 0.84f);
    a.teil({0.0f, -0.040f, -0.106f}, {0.212f, 0.176f, 0.032f}, haar); // Hinterkopf
    for (const float seite : {-1.0f, 1.0f}) {
        a.teil({0.104f * seite, -0.040f, -0.034f}, {0.028f, 0.176f, 0.124f}, haar);   // Seite hinter dem Ohr
        a.teil({0.104f * seite, -0.022f, 0.050f}, {0.026f, 0.110f, 0.050f}, dunkel);  // Strähne vor dem Ohr
    }
    a.teil({0.0f, 0.004f, -0.134f}, {0.058f, 0.050f, 0.034f}, haargummi);                         // Haargummi
    a.gedreht({0.0f, -0.058f, -0.168f}, drehungX(0.42f), {0.072f, 0.140f, 0.054f}, haar);        // Zopf
    a.gedreht({0.0f, -0.126f, -0.196f}, drehungX(0.20f), {0.052f, 0.050f, 0.040f}, dunkel);      // Zopfspitze
}

} // namespace

SpielerOptik spielerOptikVon(const Werte& werte, const Aussehen& aussehen) {
    SpielerOptik o;
    for (int i = 0; i < SpielerOptik::FARBEN; ++i) o.palette[i] = STANDARD_PALETTE[i];
    if (const ProfilTeilWerte* skin = findeProfilTeil(werte, aussehen.skin); skin && skin->art == ProfilArt::Skin) {
        for (std::size_t i = 0; i < skin->palette.size() && i < static_cast<std::size_t>(SpielerOptik::FARBEN); ++i) {
            o.palette[i] = skin->palette[i];
        }
        o.band = skin->band;
        o.weiblich = skin->weiblich;
        o.haar = skin->haar;
    }
    auto accessoire = [&](const std::string& id, ProfilSlot slot, std::string* ziel, unsigned int* farbe) {
        const ProfilTeilWerte* p = findeProfilTeil(werte, id);
        if (!p || p->art != ProfilArt::Accessoire || p->slot != slot) return;
        *ziel = id;
        *farbe = p->farbe;
        if (p->ersetztHelm) o.ersetztHelm = true;
    };
    accessoire(aussehen.kopf, ProfilSlot::Kopf, &o.kopf, &o.kopfFarbe);
    accessoire(aussehen.gesicht, ProfilSlot::Gesicht, &o.gesicht, &o.gesichtFarbe);
    accessoire(aussehen.ruecken, ProfilSlot::Ruecken, &o.ruecken, &o.rueckenFarbe);
    return o;
}

ArmFarben armFarbenVon(const Werte& werte, const Aussehen& aussehen) {
    // Reihenfolge der palette wie oben: [4] = Unterarm, [10] = Ausrüstung.
    constexpr std::size_t UNTERARM = 4, AUSRUESTUNG = 10;
    constexpr float MANSCHETTE_DUNKLER = 0.6f; // wie beim Standard: Manschette ≈ 60 % der Ärmel-Helligkeit
    ArmFarben f; // Standard-Skin: die festen Farben von früher (nicht STANDARD_PALETTE – die Arme waren nie blau)
    const ProfilTeilWerte* skin = findeProfilTeil(werte, aussehen.skin);
    if (!skin || skin->art != ProfilArt::Skin) return f;
    if (skin->palette.size() > UNTERARM) {
        f.aermel = skin->palette[UNTERARM];
        f.manschette = dunkler(f.aermel, MANSCHETTE_DUNKLER);
    }
    if (skin->palette.size() > AUSRUESTUNG) {
        f.handschuh = skin->palette[AUSRUESTUNG];
        f.knoechel = skin->palette[AUSRUESTUNG];
    }
    return f;
}

void fuegeSpielerTeilHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& leuchtend, const Mat4& lage, TeilArt art,
                           const SpielerOptik& optik, bool amBoden, float zeit) {
    if (art == TeilArt::Waffe) return;
    auto schiebe = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase, bool glas = false) {
        welt.push_back(macheInstanz(m, farbe, glas ? InstanzArt::Glas : InstanzArt::Warm, form));
    };
    // Helles Band zur schnellen Freund-Erkennung (am Boden: orange) – unabhängig von Skin und Hut.
    const unsigned int marke = amBoden ? 0xFF6B4A : optik.band; // die Farbe gehört zum Skin
    const unsigned int ausruestung = optik.palette[10];

    if (art == TeilArt::Helm && optik.ersetztHelm) return; // der Hut sitzt direkt auf dem Kopf (siehe TeilArt::Kopf)

    unsigned int f = grundFarbe(optik, art);
    if (amBoden && (art == TeilArt::Helm || art == TeilArt::Brust)) f = mischeFarbe(f, 0xD94032, 0.35f);
    // Die Zeichen-Lage des Teils: bei der weiblichen Figur schlanker als die (unveränderte) Trefferzone `lage`.
    // Accessoires docken weiter an `lage` an (rahmenVon), sitzen also bei jeder Figur gleich.
    const bool frau = optik.weiblich;
    const Mat4 gestalt = frau ? lage * skalierung(weiblichFaktor(art)) : lage;
    if (frau && art == TeilArt::Brust) {
        // Oberkörper in zwei Stücken: Brustkorb oben, darunter eine schmale Taille.
        schiebe(gestalt * verschiebung({0.0f, 0.15f, 0.0f}) * skalierung({1.0f, 0.70f, 1.0f}), f);
        schiebe(gestalt * verschiebung({0.0f, -0.32f, 0.0f}) * skalierung({0.74f, 0.36f, 0.86f}), f);
    } else {
        schiebe(gestalt, f);
    }

    if (art == TeilArt::Brust) {
        if (frau) {
            // Kurze Weste über dem Brustkorb, die Taille bleibt frei; die Taschen sitzen am unteren Westenrand.
            schiebe(gestalt * verschiebung({0.0f, 0.15f, 0.02f}) * skalierung({1.08f, 0.64f, 1.16f}), optik.palette[7]);
            for (int i = -1; i <= 1; ++i) {
                schiebe(gestalt * verschiebung({0.24f * static_cast<float>(i), -0.03f, 0.58f}) * skalierung({0.19f, 0.26f, 0.22f}),
                        optik.palette[8]);
            }
            schiebe(gestalt * verschiebung({0.0f, -0.44f, 0.0f}) * skalierung({0.80f, 0.10f, 0.94f}), optik.palette[10]); // Gürtel
        } else {
            schiebe(gestalt * verschiebung({0.0f, 0.02f, 0.02f}) * skalierung({1.08f, 0.88f, 1.16f}), optik.palette[7]); // Weste
            for (int i = -1; i <= 1; ++i) {
                schiebe(gestalt * verschiebung({0.25f * static_cast<float>(i), -0.10f, 0.58f}) * skalierung({0.20f, 0.32f, 0.22f}),
                        optik.palette[8]); // Magazintaschen
            }
        }
        if (optik.ruecken.empty()) {
            schiebe(lage * verschiebung({0.0f, 0.04f, -0.58f}) * skalierung({0.66f, 0.66f, 0.34f}), optik.palette[9]); // Rucksack
            schiebe(lage * verschiebung({0.26f, 0.46f, -0.62f}) * skalierung({0.04f, 0.62f, 0.06f}), 0x1A1B1C, Form::Zylinder); // Antenne
        } else {
            Anbau a{welt, leuchtend, rahmenVon(lage)};
            baueRueckenAccessoire(a, optik.ruecken, optik.rueckenFarbe, zeit);
        }
    } else if (art == TeilArt::Helm) {
        schiebe(lage * verschiebung({0.0f, 0.04f, 0.50f}) * skalierung({0.30f, 0.46f, 0.16f}), 0x17191B); // Nachtsicht-Halterung
        if (optik.gesicht.empty()) {
            schiebe(lage * verschiebung({0.0f, -0.56f, 0.46f}) * skalierung({0.86f, 0.38f, 0.18f}), 0x1B2D3B, Form::Fase, true); // Brille
        }
        leuchtend.push_back(macheInstanz(lage * verschiebung({0.0f, -0.05f, 0.48f}) * skalierung({0.84f, 0.26f, 0.18f}), marke,
                                         InstanzArt::Leuchtend, Form::Fase));
    } else if (art == TeilArt::UnterarmLinks || art == TeilArt::UnterarmRechts) {
        schiebe(gestalt * verschiebung({0.0f, -0.42f, 0.0f}) * skalierung({1.10f, 0.30f, 1.10f}), ausruestung); // Handschuh
    } else if (art == TeilArt::UnterschenkelLinks || art == TeilArt::UnterschenkelRechts) {
        schiebe(gestalt * verschiebung({0.0f, 0.32f, 0.36f}) * skalierung({0.98f, 0.28f, 0.45f}), ausruestung);                  // Knieschoner
        schiebe(gestalt * verschiebung({0.0f, -0.34f, 0.0f}) * skalierung({1.08f, 0.34f, 1.08f}), dunkler(ausruestung, 0.90f)); // Stiefelschaft
    } else if (art == TeilArt::Kopf) {
        Anbau a{welt, leuchtend, rahmenVon(lage)};
        if (frau) baueHaare(a, optik.haar, optik.palette[7]);
        if (optik.ersetztHelm) {
            // Ohne Helm trägt die Figur das Freund-Band als Stirnband.
            a.licht({0.0f, 0.066f, 0.0f}, OHNE_DREHUNG, {0.208f, 0.026f, 0.218f}, marke, Form::Fase);
        }
        if (!optik.kopf.empty()) baueKopfAccessoire(a, optik.kopf, optik.kopfFarbe, optik.ersetztHelm ? 0.110f : 0.145f, zeit);
        if (!optik.gesicht.empty()) baueGesichtAccessoire(a, optik.gesicht, optik.gesichtFarbe);
    }
}

} // namespace milly
