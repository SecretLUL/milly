// Track B (Events & Killstreaks): 3D-Elemente & dynamische Punktlichter für
// Stromausfall-Notlichter, HVT-Krone, Nachschub-Kiste + Signalrauch, seltene Beute-Strahlen,
// kreisende Aufklärungsdrohne (UAV) und Mörser-Warnringe + anfliegende Granaten.
#include "darstellung/farbe.h"
#include "darstellung/szene_extras.h"

#include "kern/mathe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace milly {

namespace {

// Die 8 festen Lampen-/Notlicht-Positionen auf dem Industriegelände (synchron zu haupt.cpp).
constexpr std::array<Vec3, 8> NOTLICHT_ORTE = {{
    {-6.0f, 5.6f, -14.2f},  // Hallentor außen
    {8.7f, 3.0f, -14.2f},   // Seitentür Halle
    {-8.0f, 7.8f, -27.0f},  // Halle innen West
    {6.0f, 7.8f, -27.0f},   // Halle innen Ost
    {22.0f, 5.6f, -25.0f},  // Rohrbrücke / Container
    {32.0f, 4.5f, -5.0f},   // Containerhof
    {-34.0f, 4.5f, -7.2f},  // Büro-Eingang
    {0.0f, 4.5f, 4.0f},     // Hof-Flutlicht
}};

unsigned int beuteFarbe(const Beute& b) {
    if (b.art == BEUTE_LEIHWAFFE || b.seltenheit == BeuteSeltenheit::Legendaer) return 0xFFC824; // Gold
    if (b.art == BEUTE_BUFF_SCHADEN) return 0xE244FF;                                          // Magenta-Violett
    if (b.art == BEUTE_BUFF_TEMPO || b.seltenheit == BeuteSeltenheit::Episch) return 0xB855FF; // Episch Violett
    return 0x3CB8FF;                                                                           // Selten Blau
}

float beuteStrahlHoehe(const Beute& b) {
    if (b.art == BEUTE_LEIHWAFFE || b.seltenheit == BeuteSeltenheit::Legendaer) return 7.4f;
    if (b.seltenheit == BeuteSeltenheit::Episch) return 5.2f;
    return 3.8f;
}

void zeichneLeuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente,
                       unsigned int farbe, float drehOffset) {
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float segLaenge = 2.0f * radius * std::sin(0.5f * schritt) * 0.86f;
    for (int i = 0; i < segmente; ++i) {
        const float w = drehOffset + static_cast<float>(i) * schritt;
        const Vec3 p = mitte + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        const Mat4 m = verschiebung(p) * drehungY(-w) * skalierung({dicke, dicke * 0.6f, segLaenge});
        ziel.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, Form::Quader));
    }
}

} // namespace

MoerserVorschau berechneMoerserVorschau(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera) {
    MoerserVorschau mv;
    const Vec3 vorn = blickrichtung(kamera.gier, kamera.neigung);
    float naechste = 120.0f;
    auto pruefeBlockStrahl = [&](Vec3 start, Vec3 richtung, float weiteste) {
        float beste = weiteste;
        for (const Block& block : welt.bloecke()) {
            if (block.art == BlockArt::Gelaender || block.art == BlockArt::Markierung) continue;
            const float d = strahlTrifftQuader(start, richtung, block.lage());
            if (d >= 0.0f && d < beste) beste = d;
        }
        return beste;
    };
    naechste = pruefeBlockStrahl(kamera.auge, vorn, naechste);

    auto pruefe = [&](const Mat4& lage) {
        const float d = strahlTrifftQuader(kamera.auge, vorn, lage);
        if (d >= 0.0f && d < naechste) naechste = d;
    };
    for (const Fass& fass : z.faesser) {
        if (!fass.steht) continue;
        const Mat4 mitte = verschiebung(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f});
        const float b = 2.0f * FASS_RADIUS * 0.84f;
        pruefe(mitte * skalierung({b, FASS_HOEHE, b}));
        pruefe(mitte * drehungY(0.7854f) * skalierung({b, FASS_HOEHE, b}));
    }
    for (const SoldatZustand& soldat : z.soldaten) {
        if (!soldat.lebt) continue;
        const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
        const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, istVex ? 1.15f : 0.9f, 0.0f};
        const float breitRadius = istVex ? 2.8f : 2.0f;
        const float entlang = skalar(mitte - kamera.auge, vorn);
        if (entlang < -breitRadius || entlang > naechste + breitRadius ||
            laenge(mitte - (kamera.auge + vorn * entlang)) > breitRadius) {
            continue;
        }
        const bool ohneHelm = istSchwerGepanzert(soldat.typ) && !soldat.helm;
        for (const FigurTeil& teil : berechnePose(soldat.figur)) {
            if (teil.art == TeilArt::Waffe || (ohneHelm && teil.art == TeilArt::Helm)) continue;
            pruefe(teil.welt);
        }
        if (soldat.typ == GegnerTyp::Schildtraeger) {
            const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
            pruefe(sg.platteUnten);
            pruefe(sg.platteOben);
            pruefe(sg.platteLinks);
            pruefe(sg.platteRechts);
            if (soldat.schildFenster) pruefe(sg.fenster);
        } else if (soldat.typ == GegnerTyp::Pyromane && soldat.tankIntakt) {
            pruefe(berechnePyroTank(soldat.figur).quader);
        } else if (soldat.typ == GegnerTyp::Techniker && soldat.drohneAktiv) {
            pruefe(berechneTechnikerDrohne(soldat.figur).quader);
        } else if (istVex) {
            const std::uint8_t maske = z.vex.aktiv ? z.vex.modulMaske : 0x0Fu;
            if (maske & 0x01u) pruefe(berechneVexRaketenwerfer(soldat.figur).quader);
            if (maske & 0x02u) pruefe(berechneVexEnergieModul(soldat.figur, true).quader);
            if (maske & 0x04u) pruefe(berechneVexEnergieModul(soldat.figur, false).quader);
            if (maske & 0x08u) pruefe(berechneVexPanzerung(soldat.figur).quader);
        }
    }
    for (const SentryZustand& sg : z.sentries) {
        const float b = 2.0f * SENTRY_RADIUS;
        pruefe(verschiebung(sg.ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f}) * skalierung({b, SENTRY_HOEHE, b}));
    }

    if (naechste < 2.0f || naechste >= 119.9f) return mv;
    mv.gueltig = true;
    mv.entfernung = naechste;
    mv.laserTreffer = kamera.auge + vorn * naechste;

    // Bodenpunkt unter dem Laser-Treffer finden (für den Bodenring & die Dach-Prüfung).
    const Vec3 bodenStart = mv.laserTreffer - vorn * 0.18f + Vec3{0.0f, 0.30f, 0.0f};
    const float bodenDist = pruefeBlockStrahl(bodenStart, Vec3{0.0f, -1.0f, 0.0f}, 24.0f);
    mv.bodenOrt = bodenDist < 23.9f ? (bodenStart + Vec3{0.0f, -bodenDist, 0.0f}) : mv.laserTreffer;

    // Freier Himmel über dem Bodenpunkt? (Hallen-/Bürodach & Überhänge)
    const float dachDist = pruefeBlockStrahl(mv.bodenOrt + Vec3{0.0f, 0.35f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}, 50.0f);
    mv.dachBlockiert = dachDist < 49.9f;
    return mv;
}

Vec3 stromausfallDrohnenOrt(Vec3 basisOrt, float t, std::size_t index) {
    const float fi = static_cast<float>(index);
    const float schwebenY = 0.09f * std::sin(t * 2.3f + fi * 1.37f);
    const float driftX = 0.045f * std::cos(t * 1.4f + fi * 2.11f);
    const float driftZ = 0.045f * std::sin(t * 1.6f + fi * 0.93f);
    return basisOrt + Vec3{driftX, schwebenY, driftZ};
}

void zeichneStromausfallLichtdrohne(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten, Vec3 basisOrt, float t,
                                    std::size_t index) {
    const float fi = static_cast<float>(index);
    const Vec3 ort = stromausfallDrohnenOrt(basisOrt, t, index);
    const float kippX = 0.06f * std::sin(t * 1.8f + fi * 1.7f);
    const float kippZ = 0.06f * std::cos(t * 1.5f + fi * 2.3f);
    const float drehY = 0.35f * std::sin(t * 0.55f + fi * 1.2f);
    const Mat4 basis = verschiebung(ort) * drehungY(drehY) * drehungX(kippX) * drehungZ(kippZ);

    const float puls = 0.62f + 0.38f * std::sin(t * 4.6f + fi * 1.15f);
    const unsigned int rotLeucht = skaliereRgbGerundet(0xFF2014, 0.65f + 0.35f * puls);
    const unsigned int rotKern = skaliereRgbGerundet(0xFF7858, 0.72f + 0.28f * puls);

    // 1. Kompakter, gepanzerter Drohnen-Kernkörper (dunkles Anthrazit + Metallkappe oben)
    welt.push_back(macheInstanz(basis * skalierung({0.34f, 0.14f, 0.34f}), 0x1D2229, InstanzArt::WaffenStahl, Form::Fase));
    welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.09f, 0.0f}) * skalierung({0.24f, 0.07f, 0.24f}),
                                0x2B323C, InstanzArt::WaffenStahl, Form::Kegelstumpf));
    // Blinkende Status-LED oben auf der Drohne
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, 0.14f, 0.0f}) * skalierung({0.065f, 0.036f, 0.065f}),
                                        rotLeucht, InstanzArt::Leuchtend, Form::Zylinder));

    // 2. 4 diagonale Ausleger + Rotorschutzringe + schnell rotierende Rotorblätter
    for (int k = 0; k < 4; ++k) {
        const float w = 0.7854f + static_cast<float>(k) * (0.5f * PI);
        const float cx = std::cos(w);
        const float cz = std::sin(w);
        constexpr float ARM_LEN = 0.34f;
        welt.push_back(macheInstanz(basis * verschiebung({cx * 0.17f, 0.03f, cz * 0.17f}) * drehungY(-w) *
                                        skalierung({ARM_LEN, 0.036f, 0.044f}),
                                    0x181D23, InstanzArt::WaffenStahl, Form::Fase));
        const Vec3 hub{cx * 0.34f, 0.06f, cz * 0.34f};
        // Rotorgehäuse + Motornabe
        welt.push_back(macheInstanz(basis * verschiebung(hub) * skalierung({0.19f, 0.042f, 0.19f}), 0x222831,
                                    InstanzArt::WaffenStahl, Form::Zylinder));
        welt.push_back(macheInstanz(basis * verschiebung(hub + Vec3{0.0f, 0.035f, 0.0f}) * skalierung({0.055f, 0.045f, 0.055f}),
                                    0x323A45, InstanzArt::WaffenStahl, Form::Zylinder));
        // Schnell drehendes Rotorblatt (deterministisch über t)
        const float rotorW = t * 26.0f * (k % 2 == 0 ? 1.0f : -1.0f) + fi * 0.9f + static_cast<float>(k);
        ohneSchatten.push_back(macheInstanz(basis * verschiebung(hub + Vec3{0.0f, 0.048f, 0.0f}) * drehungY(rotorW) *
                                                skalierung({0.25f, 0.010f, 0.034f}),
                                            0x9AA6B4, InstanzArt::Normal, Form::Quader));
        // Kleines rotes Positionslicht außen am Rotorgehäuse
        ohneSchatten.push_back(macheInstanz(basis * verschiebung({cx * 0.42f, 0.055f, cz * 0.42f}) *
                                                skalierung({0.036f, 0.028f, 0.036f}),
                                            rotLeucht, InstanzArt::Leuchtend, Form::Fase));
    }

    // 3. Nach unten gerichtetes Scheinwerfer-Gehäuse + hell glühende rote Lichtquelle / Linse
    welt.push_back(macheInstanz(basis * verschiebung({0.0f, -0.11f, 0.0f}) * drehungX(PI) *
                                    skalierung({0.24f, 0.12f, 0.24f}),
                                0x1A1E24, InstanzArt::WaffenStahl, Form::Kegelstumpf));
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, -0.175f, 0.0f}) * skalierung({0.21f, 0.045f, 0.21f}),
                                        rotLeucht, InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, -0.195f, 0.0f}) * skalierung({0.13f, 0.025f, 0.13f}),
                                        rotKern, InstanzArt::Leuchtend, Form::Zylinder));
}

void ergaenzeSzeneEvents(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                         Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    (void)welt;
    (void)kamera;
    const float t = static_cast<float>(spielzeit);

    // -------------------------------------------------------------------------
    // 1. Stromausfall: 8 kleine schwebende Lichtdrohnen, die die Map rot ausleuchten
    //    (gilt sowohl für Spezial-Welle „Stromausfall“ als auch für VEX-Stromausfall-Hack!)
    // -------------------------------------------------------------------------
    if (istStromausfallAktiv(z)) {
        for (std::size_t i = 0; i < NOTLICHT_ORTE.size(); ++i) {
            zeichneStromausfallLichtdrohne(bild.welt, ohneSchatten, NOTLICHT_ORTE[i], t, i);
            // Dezenter abwärts gerichteter roter Scheinwerfer-Kegel unter der Lichtdrohne
            if (!bild.effekte.waermebild && bild.effekte.lichtKegelAnzahl < MAX_LICHT_KEGEL) {
                const float puls = 0.70f + 0.30f * std::sin(t * 4.6f + static_cast<float>(i) * 1.15f);
                const Vec3 dOrt = stromausfallDrohnenOrt(NOTLICHT_ORTE[i], t, i) + Vec3{0.0f, -0.20f, 0.0f};
                constexpr float fRot[3] = {1.0f, 0.16f, 0.08f};
                bild.effekte.lichtKegel[bild.effekte.lichtKegelAnzahl++] =
                    macheLichtKegel(dOrt, {0.0f, -1.0f, 0.0f}, 4.8f, 2.35f, fRot, 0.13f * puls);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. Mini-Auftrag: dezente kleine HVT-Krone über dem Hochwert-Ziel (ohne Schatten)
    // -------------------------------------------------------------------------
    if (z.wellen.auftragAktiv && z.wellen.auftragArt == MiniAuftragArt::Hvt &&
        z.wellen.auftragZielIndex >= 0 && static_cast<std::size_t>(z.wellen.auftragZielIndex) < z.soldaten.size()) {
        const SoldatZustand& hvt = z.soldaten[static_cast<std::size_t>(z.wellen.auftragZielIndex)];
        if (hvt.lebt) {
            const float kopfVersatz = hvt.typ == GegnerTyp::KommandantVex ? 2.86f
                                      : (hvt.typ == GegnerTyp::Juggernaut ? 2.62f
                                      : (hvt.typ == GegnerTyp::Pyromane ? 2.50f : 2.42f));
            const float wippen = 0.035f * std::sin(t * 2.6f);
            const Vec3 kroneOrt = hvt.figur.pos + Vec3{0.0f, kopfVersatz + wippen, 0.0f};
            const Mat4 basis = verschiebung(kroneOrt) * drehungY(t * 1.15f);
            // Kompakter, gedämpft-goldener Kronen-Reif + 4 feine Zacken (keine grelle Lichtsäule, freie Sicht auf den Kopf)
            ohneSchatten.push_back(macheInstanz(basis * skalierung({0.21f, 0.032f, 0.21f}), 0xB88E36, InstanzArt::Leuchtend,
                                                Form::Zylinder));
            for (int k = 0; k < 4; ++k) {
                const float w = static_cast<float>(k) * (0.5f * PI);
                const Mat4 zacke = basis * drehungY(w) * verschiebung({0.0f, 0.068f, 0.082f}) *
                                   skalierung({0.052f, 0.095f, 0.036f});
                ohneSchatten.push_back(macheInstanz(zacke, 0xCFA64E, InstanzArt::Leuchtend, Form::Keil));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. Mini-Auftrag: Nachschub-Kiste + Fallschirm + hohe Leuchtfackel / Signalrauch
    // -------------------------------------------------------------------------
    for (const WeltObjekt& obj : z.weltObjekte) {
        if (obj.art != WeltObjektArt::NachschubKiste) continue;
        // Kurze Lande-Animation in den ersten 2,0 Sekunden (aus synchronisiertem Auftrags-Timer, damit Koop mitlandet!)
        const float vergangen =
            (z.wellen.auftragDauer > 0.0f) ? std::max(0.0f, z.wellen.auftragDauer - z.wellen.auftragRest) : obj.alter;
        const float landeT = std::clamp(vergangen / 2.0f, 0.0f, 1.0f);
        const float fallHoehe = (1.0f - landeT) * (1.0f - landeT) * 14.0f;
        const Vec3 ort = obj.ort + Vec3{0.0f, fallHoehe, 0.0f};
        const Mat4 kisteBasis = verschiebung(ort + Vec3{0.0f, 0.38f, 0.0f}) * drehungY(obj.gier);

        // Haupt-Kiste (taktisches Oliv/Schiefer mit Stahl-Rahmen und leuchtenden Verschlüssen)
        bild.welt.push_back(macheInstanz(kisteBasis * skalierung({1.14f, 0.74f, 0.80f}), 0x334036, InstanzArt::Normal,
                                         Form::Fase));
        bild.welt.push_back(macheInstanz(kisteBasis * verschiebung({0.0f, 0.35f, 0.0f}) * skalierung({1.18f, 0.08f, 0.84f}),
                                         0x22272D, InstanzArt::Gitterrost, Form::Fase));
        bild.welt.push_back(macheInstanz(kisteBasis * verschiebung({0.0f, -0.34f, 0.0f}) * skalierung({1.20f, 0.08f, 0.86f}),
                                         0x1B1F24, InstanzArt::Normal, Form::Quader));
        // Leuchtende Cyan-Bernstein-Statusleisten an den Seiten (ohne Schatten)
        const float blink = 0.65f + 0.35f * std::sin(t * 6.0f);
        const unsigned int leisteFarbe =
            z.wellen.auftragFortschritt > 0.01f ? skaliereRgbGerundet(0x46F0FF, blink) : skaliereRgbGerundet(0xFFB732, blink);
        for (float zSeite : {-0.405f, 0.405f}) {
            ohneSchatten.push_back(macheInstanz(kisteBasis * verschiebung({0.0f, 0.08f, zSeite}) *
                                                    skalierung({0.84f, 0.09f, 0.03f}),
                                                leisteFarbe, InstanzArt::Leuchtend, Form::Quader));
        }
        // Blinkende Signal-Bake auf dem Deckel
        ohneSchatten.push_back(macheInstanz(kisteBasis * verschiebung({0.0f, 0.44f, 0.0f}) *
                                                skalierung({0.18f, 0.12f, 0.18f}),
                                            skaliereRgbGerundet(0xFF9E2C, blink), InstanzArt::Leuchtend, Form::Zylinder));

        // Fallschirm-Kappe während des Abwurfs
        if (landeT < 0.99f) {
            const float kappenSkal = 1.0f - landeT * 0.25f;
            const Vec3 schirmOrt = ort + Vec3{0.0f, 3.2f * kappenSkal, 0.0f};
            bild.welt.push_back(macheInstanz(verschiebung(schirmOrt) * skalierung({2.6f * kappenSkal, 0.45f, 2.6f * kappenSkal}),
                                             0xD8D4C6, InstanzArt::Normal, Form::Zylinder));
            for (int k = 0; k < 4; ++k) {
                const float w = static_cast<float>(k) * (0.5f * PI) + 0.7854f;
                const Vec3 ecke = ort + Vec3{std::cos(w) * 0.5f, 0.75f, std::sin(w) * 0.5f};
                const Vec3 oben = schirmOrt + Vec3{std::cos(w) * 1.15f * kappenSkal, -0.15f, std::sin(w) * 1.15f * kappenSkal};
                const Vec3 mitte = (ecke + oben) * 0.5f;
                const float h = laenge(oben - ecke);
                bild.welt.push_back(macheInstanz(verschiebung(mitte) * skalierung({0.025f, h, 0.025f}), 0x8C8A80,
                                                 InstanzArt::Normal, Form::Quader));
            }
        }

        // Hoher Leuchtstrahl (ohne Schatten) + aufsteigende Signalrauch-Säule (weiche Teilchen)
        ohneSchatten.push_back(macheInstanz(verschiebung(obj.ort + Vec3{0.0f, 8.2f, 0.0f}) *
                                                skalierung({0.09f, 16.0f, 0.09f}),
                                            skaliereRgbGerundet(0xFF9C2E, 0.75f + 0.25f * blink), InstanzArt::Leuchtend,
                                            Form::Zylinder));
        if (!bild.effekte.waermebild) {
            float rauchFarbe[3];
            linearAus(0xFF9B38, rauchFarbe);
            for (int p = 0; p < 7; ++p) {
                const float phase = std::fmod(t * 0.42f + static_cast<float>(p) / 7.0f, 1.0f);
                const float h = 0.8f + phase * 12.5f;
                const float drift = 0.45f * phase * std::sin(t * 1.3f + static_cast<float>(p) * 1.7f);
                const float rad = 0.55f + phase * 1.35f;
                const float dichte = (1.0f - phase) * 0.42f;
                const Vec3 rOrt = obj.ort + Vec3{drift, h, 0.35f * phase * std::cos(t + static_cast<float>(p))};
                bild.weich.push_back(macheWeich(verschiebung(rOrt) * skalierung({rad * 2.0f, rad * 1.8f, rad * 2.0f}),
                                                rauchFarbe, dichte, 0.35f * (1.0f - phase), 0.15f, 0.75f,
                                                static_cast<float>(p) * 2.3f));
            }
        }

        // Fortschritts-Ring am Boden beim Sichern mit [E] (ohne Schatten)
        if (z.wellen.auftragFortschritt > 0.01f) {
            const int gesamtSeg = 16;
            const int aktivSeg = std::clamp(static_cast<int>(std::ceil(z.wellen.auftragFortschritt * gesamtSeg)), 1, gesamtSeg);
            const float schritt = 2.0f * PI / static_cast<float>(gesamtSeg);
            for (int k = 0; k < aktivSeg; ++k) {
                const float w = static_cast<float>(k) * schritt;
                const Vec3 p = obj.ort + Vec3{std::cos(w) * 1.45f, 0.07f, std::sin(w) * 1.45f};
                ohneSchatten.push_back(macheInstanz(verschiebung(p) * drehungY(-w) * skalierung({0.09f, 0.05f, 0.44f}),
                                                    0x42F2FF, InstanzArt::Leuchtend, Form::Quader));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. Seltene Beute-Drops (Blau / Violett / Gold) mit Lichtsäulen & Tech-Modulen
    // -------------------------------------------------------------------------
    for (const Beute& b : z.beute) {
        if (b.art < BEUTE_BUFF_SCHADEN && b.seltenheit == BeuteSeltenheit::Normal) continue;
        const unsigned int farbe = beuteFarbe(b);
        const float strahlH = beuteStrahlHoehe(b);
        const float puls = 0.72f + 0.28f * std::sin(t * 4.5f + b.alter * 2.0f);
        const float wippen = 0.09f * std::sin(t * 3.2f + b.alter);
        const float strahlRad = (b.art == BEUTE_LEIHWAFFE) ? 0.085f : 0.058f;

        // Vertikale Rarity-Lichtsäule & Bodenring (ohne Schattenwurf!)
        ohneSchatten.push_back(macheInstanz(verschiebung(b.ort + Vec3{0.0f, 0.5f * strahlH, 0.0f}) *
                                                skalierung({strahlRad, strahlH, strahlRad}),
                                            skaliereRgbGerundet(farbe, puls), InstanzArt::Leuchtend, Form::Zylinder));
        zeichneLeuchtRing(ohneSchatten, b.ort + Vec3{0.0f, 0.05f, 0.0f}, 0.56f, 0.05f, 10, skaliereRgbGerundet(farbe, puls),
                          t * 1.1f);

        // Schwebendes rotierendes 3D-Tech-Modul bzw. Legendärer Waffen-Koffer
        const Mat4 mod = verschiebung(b.ort + Vec3{0.0f, 0.42f + wippen, 0.0f}) * drehungY(t * 1.9f + b.alter);
        if (b.art == BEUTE_LEIHWAFFE) {
            // Legendärer gold-schwarzer Waffen-Koffer mit schwebender goldener Silhouette darüber
            bild.welt.push_back(macheInstanz(mod * skalierung({0.64f, 0.20f, 0.28f}), 0x1A1E24, InstanzArt::Normal,
                                             Form::Fase));
            ohneSchatten.push_back(macheInstanz(mod * verschiebung({0.0f, 0.0f, 0.145f}) * skalierung({0.56f, 0.05f, 0.025f}),
                                                farbe, InstanzArt::Leuchtend, Form::Quader));
            ohneSchatten.push_back(macheInstanz(mod * verschiebung({0.0f, 0.0f, -0.145f}) * skalierung({0.56f, 0.05f, 0.025f}),
                                                farbe, InstanzArt::Leuchtend, Form::Quader));
            // Stilisierte schwebende Waffen-Silhouette über dem Koffer
            const Mat4 wSilhouette = mod * verschiebung({0.0f, 0.28f, 0.0f}) * drehungZ(0.08f);
            ohneSchatten.push_back(macheInstanz(wSilhouette * skalierung({0.56f, 0.075f, 0.065f}), 0xFFE066,
                                                InstanzArt::Leuchtend, Form::Fase));
            ohneSchatten.push_back(macheInstanz(wSilhouette * verschiebung({-0.06f, -0.09f, 0.0f}) * drehungZ(0.22f) *
                                                    skalierung({0.07f, 0.16f, 0.055f}),
                                                0xFFC424, InstanzArt::Leuchtend, Form::Quader));
        } else {
            // Kompaktes Tech-Boost-Modul mit leuchtendem Energiekern
            bild.welt.push_back(macheInstanz(mod * skalierung({0.38f, 0.26f, 0.38f}), 0x1D232B, InstanzArt::Normal,
                                             Form::Fase));
            ohneSchatten.push_back(macheInstanz(mod * skalierung({0.41f, 0.075f, 0.41f}), farbe, InstanzArt::Leuchtend,
                                                Form::Fase));
            ohneSchatten.push_back(macheInstanz(mod * verschiebung({0.0f, 0.24f, 0.0f}) * drehungZ(0.7854f) *
                                                    skalierung({0.11f, 0.11f, 0.11f}),
                                                skaliereRgbGerundet(farbe, puls), InstanzArt::Leuchtend, Form::Fase));
        }
    }

    // -------------------------------------------------------------------------
    // 5. Aufklärungsdrohne (UAV): kreist hoch über dem Industriegelände
    // -------------------------------------------------------------------------
    if (z.wellen.uavRest > 0.0f) {
        const float winkel = t * 0.42f;
        const float radius = 29.0f;
        const Vec3 zentrum{0.0f, 31.0f, -8.0f};
        const Vec3 ort = zentrum + Vec3{std::cos(winkel) * radius, 0.8f * std::sin(t * 0.9f), std::sin(winkel) * radius};
        // Tangential in Flugrichtung ausrichten + leichte Kurvenneigung nach innen
        const float flugGier = -winkel;
        const Mat4 drohne = verschiebung(ort) * drehungY(flugGier) * drehungZ(-0.26f);

        // Schlanker Rumpf + gepfeilte Flügel + V-Leitwerk
        bild.welt.push_back(macheInstanz(drohne * skalierung({0.52f, 0.34f, 3.10f}), 0xCDD6DF, InstanzArt::Normal,
                                         Form::Fase));
        bild.welt.push_back(macheInstanz(drohne * verschiebung({0.0f, 0.04f, -0.15f}) * skalierung({5.60f, 0.10f, 0.78f}),
                                         0xB8C4D0, InstanzArt::Normal, Form::Fase));
        bild.welt.push_back(macheInstanz(drohne * verschiebung({-0.55f, 0.32f, -1.25f}) * drehungZ(0.55f) *
                                             skalierung({0.10f, 0.75f, 0.45f}),
                                         0x9AA8B6, InstanzArt::Normal, Form::Keil));
        bild.welt.push_back(macheInstanz(drohne * verschiebung({0.55f, 0.32f, -1.25f}) * drehungZ(-0.55f) *
                                             skalierung({0.10f, 0.75f, 0.45f}),
                                         0x9AA8B6, InstanzArt::Normal, Form::Keil));
        // Leuchtender Cyan-Optik-Sensor unten + Navigationslichter an den Flügelspitzen + Triebwerk (ohne Schatten)
        const float radarPuls = 0.6f + 0.4f * std::sin(t * 6.5f);
        ohneSchatten.push_back(macheInstanz(drohne * verschiebung({0.0f, -0.26f, 0.75f}) *
                                                skalierung({0.36f, 0.24f, 0.36f}),
                                            skaliereRgbGerundet(0x42F0FF, radarPuls), InstanzArt::Leuchtend, Form::Zylinder));
        ohneSchatten.push_back(macheInstanz(drohne * verschiebung({-2.78f, 0.04f, -0.15f}) *
                                                skalierung({0.18f, 0.16f, 0.22f}),
                                            0xFF2820, InstanzArt::Leuchtend, Form::Fase));
        ohneSchatten.push_back(macheInstanz(drohne * verschiebung({2.78f, 0.04f, -0.15f}) *
                                                skalierung({0.18f, 0.16f, 0.22f}),
                                            0x32FF6A, InstanzArt::Leuchtend, Form::Fase));
        ohneSchatten.push_back(macheInstanz(drohne * verschiebung({0.0f, 0.0f, -1.62f}) *
                                                skalierung({0.26f, 0.26f, 0.26f}),
                                            0xFF9C3A, InstanzArt::Leuchtend, Form::Zylinder));
    }

    // -------------------------------------------------------------------------
    // 6. Mörserschlag: grüner Vorschau-Bodenring (beim Zielen) + Warnringe & schnelle Salve
    // -------------------------------------------------------------------------
    const SpielerZustand& sichtSp = (z.spieler.ausgeblutet && z.zuschauer.aktiv) ? z.zuschauer.spieler : z.spieler;
    if (!sichtSp.tot && !sichtSp.amBodenLiegt && !sichtSp.ausgeblutet && sichtSp.moerserZielt) {
        const MoerserVorschau mv = berechneMoerserVorschau(welt, z, kamera);
        if (mv.gueltig) {
            const float streuRad = welt.werte() ? std::max(welt.werte()->killstreaks.moerserStreuung, 2.0f) : 5.2f;
            const float puls = 0.72f + 0.28f * std::sin(t * (mv.dachBlockiert ? 9.0f : 4.2f));
            const unsigned int aussenFarbe =
                mv.dachBlockiert ? skaliereRgbGerundet(0xFFA820, puls) : skaliereRgbGerundet(0x2EFF72, puls);
            const unsigned int innenFarbe =
                mv.dachBlockiert ? skaliereRgbGerundet(0xFF6B1A, 0.90f) : skaliereRgbGerundet(0x7CFFB0, 0.92f);

            zeichneLeuchtRing(ohneSchatten, mv.bodenOrt + Vec3{0.0f, 0.06f, 0.0f}, streuRad, 0.11f, 24, aussenFarbe,
                              t * 0.45f);
            zeichneLeuchtRing(ohneSchatten, mv.bodenOrt + Vec3{0.0f, 0.08f, 0.0f}, 1.45f, 0.075f, 14, innenFarbe,
                              -t * 1.1f);
            ohneSchatten.push_back(macheInstanz(verschiebung(mv.bodenOrt + Vec3{0.0f, 0.07f, 0.0f}) *
                                                    skalierung({1.2f, 0.04f, 0.09f}),
                                                innenFarbe, InstanzArt::Leuchtend, Form::Quader));
            ohneSchatten.push_back(macheInstanz(verschiebung(mv.bodenOrt + Vec3{0.0f, 0.07f, 0.0f}) *
                                                    skalierung({0.09f, 0.04f, 1.2f}),
                                                innenFarbe, InstanzArt::Leuchtend, Form::Quader));
        }
    }

    for (const MoerserZiel& mz : z.moerserZiele) {
        if (mz.rest <= 0.0f) continue;
        const float fortschritt = 1.0f - std::clamp(mz.rest / std::max(mz.dauer, 0.1f), 0.0f, 1.0f);
        const float freq = 6.0f + fortschritt * 14.0f;
        const float puls = 0.55f + 0.45f * std::sin(t * freq);
        // Freundliche Spieler-Mörser (ohne Hardcore-FF) in warmem Bernstein-Orange, VEX-/Gefahren-Mörser in Warnrot.
        const bool freundlich = mz.besitzer >= 0 && !z.wellen.hardcore;
        const unsigned int aussenFarbe = skaliereRgbGerundet(freundlich ? 0xFF9E24 : 0xFF2418, puls);
        const unsigned int innenFarbe = freundlich ? 0xFFD25A : 0xFF7B2E;
        const unsigned int saeuleFarbe = skaliereRgbGerundet(freundlich ? 0xFFB034 : 0xFF3A18, 0.55f + 0.45f * puls);

        // Äußerer Gefahrenring + innerer Zielring + Zielkreuz + vertikale Warnsäule (ohne Schattenwurf)
        const float warnRad = std::max(mz.radius * 0.85f, 1.5f);
        zeichneLeuchtRing(ohneSchatten, mz.ort + Vec3{0.0f, 0.06f, 0.0f}, warnRad, 0.14f, 20, aussenFarbe, t * 0.8f);
        zeichneLeuchtRing(ohneSchatten, mz.ort + Vec3{0.0f, 0.08f, 0.0f}, warnRad * (1.0f - 0.75f * fortschritt), 0.095f,
                          14, innenFarbe, -t * 1.6f);
        ohneSchatten.push_back(macheInstanz(verschiebung(mz.ort + Vec3{0.0f, 0.07f, 0.0f}) * skalierung({1.6f, 0.045f, 0.14f}),
                                            aussenFarbe, InstanzArt::Leuchtend, Form::Quader));
        ohneSchatten.push_back(macheInstanz(verschiebung(mz.ort + Vec3{0.0f, 0.07f, 0.0f}) * skalierung({0.14f, 0.045f, 1.6f}),
                                            aussenFarbe, InstanzArt::Leuchtend, Form::Quader));
        // Schlanke vertikale Gefahren-Lichtsäule macht Mörserkreise (insb. von VEX) auch über Deckungen hinweg sofort lesbar
        ohneSchatten.push_back(macheInstanz(verschiebung(mz.ort + Vec3{0.0f, 3.2f, 0.0f}) * skalierung({0.075f, 6.4f, 0.075f}),
                                            saeuleFarbe, InstanzArt::Leuchtend, Form::Zylinder));

        // Ziel-Rauchfackel am Einschlagpunkt
        if (!bild.effekte.waermebild) {
            float rauchFarbe[3];
            linearAus(freundlich ? 0xFFAC38 : 0xFF3A28, rauchFarbe);
            for (int p = 0; p < 3; ++p) {
                const float phase = std::fmod(t * 0.9f + static_cast<float>(p) / 3.0f, 1.0f);
                const Vec3 rOrt = mz.ort + Vec3{0.2f * std::sin(t * 3.0f + p), 0.4f + phase * 3.2f, 0.2f * std::cos(t * 2.5f + p)};
                const float r = 0.35f + phase * 0.7f;
                bild.weich.push_back(macheWeich(verschiebung(rOrt) * skalierung({r * 2.0f, r * 2.0f, r * 2.0f}),
                                                rauchFarbe, 0.45f * (1.0f - phase), 0.35f, 0.2f, 0.7f,
                                                static_cast<float>(p) * 1.9f));
            }
        }

        // Anfliegende, leuchtende Mörsergranate im schnellen Sturzflug (letzte 0,55 s)
        if (mz.rest < 0.55f) {
            const float h = mz.rest * 92.0f;
            const Vec3 granatOrt = mz.ort + Vec3{0.0f, h, 0.0f};
            bild.welt.push_back(macheInstanz(verschiebung(granatOrt) * skalierung({0.24f, 0.78f, 0.24f}), 0x35393E,
                                             InstanzArt::Normal, Form::Zylinder));
            ohneSchatten.push_back(macheInstanz(verschiebung(granatOrt + Vec3{0.0f, 2.00f, 0.0f}) *
                                                    skalierung({0.16f, 3.80f, 0.16f}),
                                                0xFFAA30, InstanzArt::Leuchtend, Form::Zylinder));
            ohneSchatten.push_back(macheInstanz(verschiebung(granatOrt + Vec3{0.0f, 1.15f, 0.0f}) *
                                                    skalierung({0.10f, 1.90f, 0.10f}),
                                                0xFFF2B8, InstanzArt::Leuchtend, Form::Zylinder));
        }
    }
}

void ergaenzeEventLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);

    // 0) Phase 2 BIG BOSS Kommandant VEX zuerst (max. 4 Slots, damit Overdrive/Schild/Napalm/Fackel auch im Stromausfall leuchten).
    ergaenzeVexLichter(z, bild, zeitBild);

    // 1) Stromausfall (Spezial-Welle & VEX-Stromausfall-Hack): nächste rote Notlichter als dynamische Punktlichter.
    if (istStromausfallAktiv(z) && bild.effekte.lichterAnzahl < MAX_LICHTER) {
        bild.effekte.erzwingeLichter = true;
        struct DistLampe {
            float d2 = 0.0f;
            std::size_t idx = 0;
        };
        std::array<DistLampe, NOTLICHT_ORTE.size()> sortiert{};
        for (std::size_t i = 0; i < NOTLICHT_ORTE.size(); ++i) {
            const Vec3 d = NOTLICHT_ORTE[i] - bild.kamera.auge;
            sortiert[i] = {skalar(d, d), i};
        }
        std::sort(sortiert.begin(), sortiert.end(),
                  [](const DistLampe& a, const DistLampe& b) { return a.d2 < b.d2; });

        for (const DistLampe& dl : sortiert) {
            if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
            const float puls = 0.62f + 0.38f * std::sin(t * 4.6f + static_cast<float>(dl.idx) * 1.15f);
            PunktLicht l;
            l.ort = stromausfallDrohnenOrt(NOTLICHT_ORTE[dl.idx], t, dl.idx) + Vec3{0.0f, -0.35f, 0.0f};
            l.farbe[0] = 3.9f * puls;
            l.farbe[1] = 0.30f * puls;
            l.farbe[2] = 0.14f * puls;
            l.radius = 16.5f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        }
    }

    // 2) Nachschub-Kiste: warmes Signal-Leuchtlicht
    if (bild.effekte.lichterAnzahl < MAX_LICHTER) {
        for (const WeltObjekt& obj : z.weltObjekte) {
            if (obj.art != WeltObjektArt::NachschubKiste) continue;
            if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
            const float puls = 0.80f + 0.20f * std::sin(t * 6.0f);
            PunktLicht l;
            l.ort = obj.ort + Vec3{0.0f, 1.35f, 0.0f};
            l.farbe[0] = 3.2f * puls;
            l.farbe[1] = 1.65f * puls;
            l.farbe[2] = 0.42f * puls;
            l.radius = 13.0f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        }
    }

    // 3) Aktive Mörser-Gefahrenkreise: Warnschein am Boden (Bernstein-Orange für freundliche Spieler-Mörser, Rot für VEX/FF)
    for (const MoerserZiel& mz : z.moerserZiele) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        if (mz.rest <= 0.0f) continue;
        const float nah = mz.rest < 0.75f ? 1.0f : 0.62f;
        const float puls = 0.65f + 0.35f * std::sin(t * (mz.rest < 0.75f ? 18.0f : 9.0f));
        const bool freundlich = mz.besitzer >= 0 && !z.wellen.hardcore;
        PunktLicht l;
        l.ort = mz.ort + Vec3{0.0f, 0.9f, 0.0f};
        l.farbe[0] = (freundlich ? 3.8f : 4.2f) * puls * nah;
        l.farbe[1] = (freundlich ? 1.65f : 0.45f) * puls * nah;
        l.farbe[2] = (freundlich ? 0.28f : 0.18f) * puls * nah;
        l.radius = 11.0f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }

    // 3b) Mörser-Zielgerät: dezentes grünes bzw. gelb-oranges Ziel-Licht am Boden
    const SpielerZustand& lichtSp = (z.spieler.ausgeblutet && z.zuschauer.aktiv) ? z.zuschauer.spieler : z.spieler;
    if (bild.effekte.lichterAnzahl < MAX_LICHTER && lichtSp.moerserZielt && lichtSp.moerserZielGueltig) {
        PunktLicht l;
        l.ort = lichtSp.moerserZielOrt + Vec3{0.0f, 0.8f, 0.0f};
        if (lichtSp.moerserDachBlockiert) {
            l.farbe[0] = 3.0f;
            l.farbe[1] = 1.6f;
            l.farbe[2] = 0.3f;
        } else {
            l.farbe[0] = 0.4f;
            l.farbe[1] = 2.8f;
            l.farbe[2] = 0.9f;
        }
        l.radius = 7.0f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }

    // 4) Legendäre / Epische Beute: sanfter Boden-Schimmer, falls Lichtplätze frei sind
    for (const Beute& b : z.beute) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        if (b.seltenheit < BeuteSeltenheit::Episch && b.art != BEUTE_LEIHWAFFE) continue;
        PunktLicht l;
        l.ort = b.ort + Vec3{0.0f, 0.85f, 0.0f};
        if (b.art == BEUTE_LEIHWAFFE || b.seltenheit == BeuteSeltenheit::Legendaer) {
            l.farbe[0] = 2.6f;
            l.farbe[1] = 1.9f;
            l.farbe[2] = 0.35f;
        } else {
            l.farbe[0] = 1.8f;
            l.farbe[1] = 0.55f;
            l.farbe[2] = 2.4f;
        }
        l.radius = 7.0f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }

    // 5) Boss-Offensive Phase 1: dynamische Punktlichter (Pyromane-Flamme/Tank, Techniker-Drohne, EMP, Sentry)
    ergaenzeBossLichter(z, bild, zeitBild);
}

} // namespace milly
