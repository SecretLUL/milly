// Track A (Ausrüstung & RPG): 3D-Weltmodelle für Molotov-Feuerfelder, C4, Claymore,
// Munitions-/Plattenkisten, fliegende RPG-Raketen/Molotovs/C4, Stim-Spritze (1. Person) & dynamische Feuerlichter.
#include "darstellung/arm_farben.h"
#include "darstellung/szene_extras.h"

#include "kern/mathe.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

void fuegeLinieHinzu(std::vector<Instanz>& ziel, Vec3 von, Vec3 bis, float dicke, unsigned int farbe) {
    const Vec3 d = bis - von;
    const float l = laenge(d);
    if (l < 1.0e-4f) return;
    const Vec3 dir = d * (1.0f / l);
    const float gier = std::atan2(dir.x, dir.z);
    const float neig = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    const Mat4 lage = verschiebung((von + bis) * 0.5f) * drehungY(gier) * drehungX(neig) * skalierung({dicke, dicke, l});
    ziel.push_back(macheInstanz(lage, farbe, InstanzArt::Leuchtend, Form::Quader));
}

} // namespace

void ergaenzeSzeneAusruestung(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                              Szenenbild& bild, std::vector<Instanz>& ohneSchatten, bool zuschauerFirstPerson) {
    const float t = static_cast<float>(spielzeit);

    // --- 1. Molotov-Feuerfelder: glühender Brandkern am Boden + flackernde weiche Flammen & Funken ---
    for (std::size_t idx = 0; idx < z.feuerfelder.size(); ++idx) {
        const Feuerfeld& ff = z.feuerfelder[idx];
        const float rest = std::clamp((ff.dauer - ff.alter) / 1.4f, 0.0f, 1.0f);
        const float aufbau = std::clamp(ff.alter / 0.25f, 0.0f, 1.0f);
        const float staerke = rest * aufbau;
        if (staerke <= 0.01f) continue;

        const float r = ff.radius * (0.45f + 0.55f * aufbau);
        // Verkohlte Brandstelle + glühende Glutadern auf dem Boden
        bild.welt.push_back(macheInstanz(verschiebung(ff.ort + Vec3{0.0f, 0.008f, 0.0f}) *
                                             skalierung({1.75f * r, 0.016f, 1.75f * r}),
                                         0x1C1410, InstanzArt::Normal, Form::Zylinder));
        const float glutPuls = 0.78f + 0.22f * std::sin(t * 9.0f + static_cast<float>(idx) * 2.1f);
        ohneSchatten.push_back(macheInstanz(verschiebung(ff.ort + Vec3{0.0f, 0.014f, 0.0f}) *
                                                skalierung({1.25f * r * glutPuls, 0.012f, 1.25f * r * glutPuls}),
                                            0xFF5A14, InstanzArt::Leuchtend, Form::Zylinder));

        // 7 flackernde weiche Flammenzungen verteilt im Feuerfeld
        float fHell[3], fWarm[3];
        linearAus(0xFFCC44, fHell);
        linearAus(0xE84412, fWarm);
        for (int k = 0; k < 7; ++k) {
            const float fk = static_cast<float>(k);
            const float ang = fk * 0.8976f + static_cast<float>(idx) * 1.7f + 0.15f * std::sin(t * 2.4f + fk);
            const float dist = k == 0 ? 0.0f : r * (0.28f + 0.52f * hash01(fk, static_cast<float>(idx)));
            const float flackern = 0.78f + 0.28f * std::sin(t * (11.0f + fk * 1.7f) + fk * 2.3f);
            const float b = (0.48f + 0.26f * hash01(fk + 3.0f, static_cast<float>(idx))) * staerke * flackern;
            const float h = (0.75f + 0.48f * flackern) * staerke;
            const Vec3 pos = ff.ort + Vec3{std::cos(ang) * dist, 0.42f * h, std::sin(ang) * dist};
            const float* farbe = (k % 2 == 0) ? fHell : fWarm;
            bild.weich.push_back(macheWeich(verschiebung(pos) * drehungY(ang + t * 0.7f) * skalierung({b, h, b}),
                                            farbe, 1.9f * staerke, 1.0f, 0.55f, 0.85f, t * 1.8f + fk * 3.1f));
        }
    }

    // --- 2. Platzierte Welt-Objekte (C4, Claymore, Munitionskiste, Plattenkiste) ---
    for (std::size_t idx = 0; idx < z.weltObjekte.size(); ++idx) {
        const WeltObjekt& obj = z.weltObjekte[idx];
        switch (obj.art) {
        case WeltObjektArt::C4: {
            const bool anWand = obj.ladungen == 1;
            const Mat4 basis = anWand
                                   ? (verschiebung(obj.ort) * drehungY(obj.gier) * drehungX(0.5f * PI))
                                   : (verschiebung(obj.ort + Vec3{0.0f, 0.045f, 0.0f}) * drehungY(obj.gier));
            // Olives/Sandfarbenes C4-Paket + schwarze Gurte + Fernzünder-Modul + blinkende rote LED
            bild.welt.push_back(macheInstanz(basis * skalierung({0.20f, 0.075f, 0.14f}), 0x8F8362, InstanzArt::WaffenPolymer,
                                             Form::Fase));
            bild.welt.push_back(macheInstanz(basis * verschiebung({-0.055f, 0.0f, 0.0f}) * skalierung({0.022f, 0.080f, 0.146f}),
                                             0x1C1E22, InstanzArt::WaffenPolymer, Form::Quader));
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.055f, 0.0f, 0.0f}) * skalierung({0.022f, 0.080f, 0.146f}),
                                             0x1C1E22, InstanzArt::WaffenPolymer, Form::Quader));
            // Zünderblock & Antenne oben drauf
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.048f, 0.0f}) * skalierung({0.095f, 0.026f, 0.075f}),
                                             0x282C32, InstanzArt::WaffenStahl, Form::Fase));
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.035f, 0.085f, -0.020f}) * skalierung({0.008f, 0.075f, 0.008f}),
                                             0x181A1E, InstanzArt::WaffenStahl, Form::Zylinder));
            // Blinkende rote HDR-LED (ohne Schattenwurf)
            const bool blink = std::fmod(t + static_cast<float>(idx) * 0.23f, 0.70f) < 0.30f;
            ohneSchatten.push_back(macheInstanz(basis * verschiebung({-0.020f, 0.064f, 0.012f}) * skalierung({0.022f, 0.014f, 0.022f}),
                                                blink ? 0xFF2818 : 0x5A120E,
                                                blink ? InstanzArt::Leuchtend : InstanzArt::Normal, Form::Zylinder));
            break;
        }
        case WeltObjektArt::Claymore: {
            const Mat4 basis = verschiebung(obj.ort) * drehungY(obj.gier);
            // Vier schlanke Scherenbeine im Boden
            for (float sx : {-0.075f, 0.075f}) {
                for (float sz : {-0.035f, 0.035f}) {
                    bild.welt.push_back(macheInstanz(basis * verschiebung({sx, 0.065f, sz}) *
                                                         drehungZ(sx > 0.0f ? -0.22f : 0.22f) *
                                                         drehungX(sz > 0.0f ? 0.26f : -0.26f) *
                                                         skalierung({0.012f, 0.14f, 0.012f}),
                                                     0x26292C, InstanzArt::WaffenStahl, Form::Quader));
                }
            }
            // Gebogener dunkeloliver Claymore-Körper (3 Segmente bilden typischen Bogen)
            const unsigned int oliv = 0x384630;
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.165f, 0.012f}) * skalierung({0.11f, 0.115f, 0.044f}),
                                             oliv, InstanzArt::WaffenPolymer, Form::Fase));
            bild.welt.push_back(macheInstanz(basis * verschiebung({-0.088f, 0.165f, -0.002f}) * drehungY(-0.28f) *
                                                 skalierung({0.085f, 0.112f, 0.042f}),
                                             oliv, InstanzArt::WaffenPolymer, Form::Fase));
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.088f, 0.165f, -0.002f}) * drehungY(0.28f) *
                                                 skalierung({0.085f, 0.112f, 0.042f}),
                                             oliv, InstanzArt::WaffenPolymer, Form::Fase));
            // Zünderkappen & Peilvisier oben
            bild.welt.push_back(macheInstanz(basis * verschiebung({-0.055f, 0.232f, 0.004f}) * skalierung({0.020f, 0.024f, 0.020f}),
                                             0x23262A, InstanzArt::WaffenStahl, Form::Zylinder));
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.055f, 0.232f, 0.004f}) * skalierung({0.020f, 0.024f, 0.020f}),
                                             0x23262A, InstanzArt::WaffenStahl, Form::Zylinder));
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.230f, 0.012f}) * skalierung({0.026f, 0.016f, 0.018f}),
                                             0x1C1E22, InstanzArt::WaffenStahl, Form::Quader));
            // Zwei glühende rote Laser-Stolperdrähte nach vorn (scharf sobald armRest <= 0; gegen nahe Wände geclippt, ohne Schatten)
            if (obj.armRest <= 0.0f) {
                const bool alarm = obj.ausloeseRest >= 0.0f;
                const unsigned int laserFarbe = alarm ? 0xFF7030 : 0xFF2018;
                const float dicke = alarm ? 0.010f : 0.0055f;
                const float strahlLen = 3.1f;
                const std::vector<Block>& bloecke = welt.bloecke();
                for (float winkel : {-0.38f, 0.38f}) {
                    const Vec3 start = obj.ort + Vec3{0.0f, 0.185f, 0.0f} +
                                       Vec3{std::sin(obj.gier + winkel * 0.3f) * 0.05f, 0.0f,
                                            std::cos(obj.gier + winkel * 0.3f) * 0.05f};
                    const Vec3 dir{std::sin(obj.gier + winkel), 0.0f, std::cos(obj.gier + winkel)};
                    float len = strahlLen;
                    for (const Block& b : bloecke) {
                        const Vec3 diff = b.mitte - start;
                        const float r = 0.5f * laenge(b.groesse) + len;
                        if (skalar(diff, diff) > r * r) continue;
                        const float d = strahlTrifftQuader(start, dir, b.lage());
                        if (d >= 0.02f && d < len) len = d;
                    }
                    if (len > 0.04f) fuegeLinieHinzu(ohneSchatten, start, start + dir * len, dicke, laserFarbe);
                }
            }
            break;
        }
        case WeltObjektArt::Munitionskiste:
        case WeltObjektArt::Plattenkiste: {
            const bool platten = obj.art == WeltObjektArt::Plattenkiste;
            const Mat4 basis = verschiebung(obj.ort) * drehungY(obj.gier);
            const unsigned int koerperFarbe = platten ? 0x2B3B4E : 0x3D4A34;
            const unsigned int rahmenFarbe = 0x1D2024;
            const unsigned int leuchtFarbe = platten ? 0x3CB8FF : 0xF5B432;
            const unsigned int innenFarbe = platten ? 0x486280 : 0xB89438;

            // Hauptkörper der taktischen Kiste
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.19f, 0.0f}) * skalierung({0.62f, 0.36f, 0.42f}),
                                             koerperFarbe, InstanzArt::WaffenPolymer, Form::Fase));
            // Verstärkter Deckel + Metall-Spannverschlüsse vorn/hinten
            bild.welt.push_back(macheInstanz(basis * verschiebung({0.0f, 0.39f, 0.0f}) * skalierung({0.66f, 0.07f, 0.46f}),
                                             platten ? 0x223040 : 0x2F3A28, InstanzArt::WaffenStahl, Form::Fase));
            for (float sx : {-0.28f, 0.28f}) {
                // Eck-Schutzleisten & seitliche Tragegriffe
                bild.welt.push_back(macheInstanz(basis * verschiebung({sx, 0.19f, 0.0f}) * skalierung({0.075f, 0.37f, 0.44f}),
                                                 rahmenFarbe, InstanzArt::WaffenStahl, Form::Fase));
                bild.welt.push_back(macheInstanz(basis * verschiebung({sx * 1.15f, 0.24f, 0.0f}) * skalierung({0.03f, 0.03f, 0.16f}),
                                                 0x4A5058, InstanzArt::WaffenStahl, Form::Zylinder));
            }
            // Schnallen vorn & hinten
            for (float sx : {-0.14f, 0.14f}) {
                for (float sz : {-0.215f, 0.215f}) {
                    bild.welt.push_back(macheInstanz(basis * verschiebung({sx, 0.34f, sz}) * skalierung({0.055f, 0.085f, 0.022f}),
                                                     0x6C747E, InstanzArt::WaffenBlank, Form::Fase));
                }
            }
            // Sichtbarer Inhalt / Markierungsaufsatz oben (Panzerplatten-Stapel bzw. Patronen-Einschub)
            for (int k = -1; k <= 1; ++k) {
                bild.welt.push_back(macheInstanz(basis * verschiebung({0.14f * static_cast<float>(k), 0.44f, 0.0f}) *
                                                     skalierung(platten ? Vec3{0.10f, 0.05f, 0.28f} : Vec3{0.08f, 0.05f, 0.24f}),
                                                 innenFarbe, InstanzArt::WaffenStahl, Form::Fase));
            }
            // Leuchtender HDR-Statusstreifen rund um die Kiste (gut erkennbar im Gefecht & Stromausfall, ohne Schatten!)
            ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, 0.34f, 0.0f}) * skalierung({0.67f, 0.026f, 0.465f}),
                                                leuchtFarbe, InstanzArt::Leuchtend, Form::Quader));
            break;
        }
        default:
            break;
        }
    }

    // --- 3. Fliegende Track-A-Projektile (RPG-Rakete, Molotov-Flasche, geworfenes C4) ---
    const Mat4 kamBasis = kameraLage(kamera);
    const Vec3 camRechts{kamBasis.m[0], kamBasis.m[1], kamBasis.m[2]};
    const Vec3 camOben{kamBasis.m[4], kamBasis.m[5], kamBasis.m[6]};
    const std::string rpgMun = (welt.bau() && z.waffe.klasse == static_cast<int>(WaffenKlasse::Rpg))
                                   ? welt.bau()->in(Slot::Munition)
                                   : std::string{};
    for (const Granate& g : z.granaten) {
        if (g.art == GRANATE_RAKETE) {
            // Distanzprüfung statt g.alter < 0.015f (g.alter wird im Koop-Snapshot nicht übertragen!).
            const float dist = laenge(g.ort - kamera.auge);
            if (dist < 0.28f) continue;
            const Vec3 dir = laenge(g.tempo) > 0.1f ? normiert(g.tempo) : Vec3{0.0f, 0.0f, 1.0f};
            // Beim eigenen Abschuss aus der Hüfte weich von der RPG-Rohrmündung auf die exakte Flugbahn einblenden,
            // damit die PG-7V-Rakete sichtbar direkt vorn aus dem Werferrohr herausfliegt.
            Vec3 zeigeOrt = g.ort;
            if (!g.vomGegner && z.waffe.klasse == static_cast<int>(WaffenKlasse::Rpg) && dist < 5.5f) {
                const float u = std::clamp(1.0f - (dist - 0.70f) / 4.80f, 0.0f, 1.0f);
                const float glatt = u * u * (3.0f - 2.0f * u);
                const float huefte = 1.0f - std::clamp(z.spieler.zielAnteil, 0.0f, 1.0f);
                const Vec3 versatz =
                    camRechts * (0.130f * huefte) + camOben * (-0.105f * huefte - 0.068f * (1.0f - huefte));
                zeigeOrt = zeigeOrt + versatz * glatt;
            }
            const float gierR = std::atan2(dir.x, dir.z);
            const float neigR = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
            const Mat4 rm = verschiebung(zeigeOrt) * drehungY(gierR) * drehungX(neigR);

            const bool tandem = !g.vomGegner && rpgMun == "rakete_tandem";
            const bool thermobar = !g.vomGegner && rpgMun == "rakete_thermobar";
            const bool schnell = !g.vomGegner && rpgMun == "rakete_schnell";
            const unsigned int kopfFarbe = tandem ? 0x2A3035 : (thermobar ? 0x5E3E2E : (schnell ? 0x354D66 : 0x445235));
            const unsigned int kopfHals = tandem ? 0x22262B : (thermobar ? 0x463024 : (schnell ? 0x293B4E : 0x323E27));
            const unsigned int bandFarbe = tandem ? 0xE2AE28 : (thermobar ? 0xE85828 : (schnell ? 0x6CB6F0 : 0u));
            const float maxD = thermobar ? 0.104f : (schnell ? 0.078f : 0.094f);

            // Treibsatz-Rohr + ausgeklappte Stabilisierungsflossen hinten
            bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, -0.14f}) * drehungX(0.5f * PI) *
                                                 skalierung({0.036f, 0.34f, 0.036f}),
                                             kopfHals, InstanzArt::WaffenStahl, Form::Zylinder));
            bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, -0.27f}) * skalierung({0.15f, 0.007f, 0.085f}),
                                             0x282C30, InstanzArt::WaffenStahl, Form::Quader));
            bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, -0.27f}) * skalierung({0.007f, 0.15f, 0.085f}),
                                             0x282C30, InstanzArt::WaffenStahl, Form::Quader));

            // Echte PG-7V-Gefechtskopf-Silhouette (passend zum 3D-Modell am RPG-7!)
            bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, 0.08f}) * drehungX(-0.5f * PI) *
                                                 skalierung({maxD, 0.12f, maxD}),
                                             kopfFarbe, InstanzArt::WaffenStahl, Form::Kegelstumpf));
            if (bandFarbe != 0u) {
                bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, 0.145f}) * drehungX(0.5f * PI) *
                                                     skalierung({maxD + 0.004f, 0.018f, maxD + 0.004f}),
                                                 bandFarbe, InstanzArt::WaffenStahl, Form::Zylinder));
            }
            bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, 0.235f}) * drehungX(0.5f * PI) *
                                                 skalierung({maxD, 0.19f, maxD}),
                                             kopfFarbe, InstanzArt::WaffenStahl, Form::Kegel));
            bild.welt.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, 0.325f}) * drehungX(0.5f * PI) *
                                                 skalierung({0.014f, 0.030f, 0.014f}),
                                             0xC6CCD4, InstanzArt::WaffenBlank, Form::Zylinder));

            // Glühender konischer Raketen-Triebwerksstrahl hinten (ohne Schattenwurf)
            const float flack = 0.86f + 0.28f * std::sin(t * 48.0f + g.ort.x * 7.0f + g.ort.z * 7.0f);
            ohneSchatten.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, -0.45f}) * drehungX(-0.5f * PI) *
                                                    skalierung({0.082f * flack, 0.28f * flack, 0.082f * flack}),
                                                0xFF7B20, InstanzArt::Leuchtend, Form::Kegel));
            ohneSchatten.push_back(macheInstanz(rm * verschiebung({0.0f, 0.0f, -0.40f}) * drehungX(-0.5f * PI) *
                                                    skalierung({0.046f * flack, 0.17f * flack, 0.046f * flack}),
                                                0xFFF2A8, InstanzArt::Leuchtend, Form::Kegel));
        } else if (g.art == GRANATE_MOLOTOV) {
            const Mat4 mm = verschiebung(g.ort) * drehungY(g.drehung) * drehungX(g.drehung * 1.4f);
            // Braunglas-Flasche + brennender Lappen am Flaschenhals
            bild.welt.push_back(macheInstanz(mm * skalierung({0.072f, 0.17f, 0.072f}), 0x8A4E1E, InstanzArt::Glas, Form::Zylinder));
            bild.welt.push_back(macheInstanz(mm * verschiebung({0.0f, 0.11f, 0.0f}) * skalierung({0.032f, 0.075f, 0.032f}),
                                             0x784218, InstanzArt::Glas, Form::Zylinder));
            ohneSchatten.push_back(macheInstanz(mm * verschiebung({0.0f, 0.17f, 0.0f}) * skalierung({0.055f, 0.085f, 0.055f}),
                                                0xFF9428, InstanzArt::Leuchtend, Form::Fase));
        } else if (g.art == GRANATE_C4) {
            const Mat4 cm = verschiebung(g.ort) * drehungY(g.drehung) * drehungX(g.drehung * 0.9f);
            bild.welt.push_back(macheInstanz(cm * skalierung({0.18f, 0.07f, 0.13f}), 0x8F8362, InstanzArt::WaffenPolymer,
                                             Form::Fase));
            ohneSchatten.push_back(macheInstanz(cm * verschiebung({0.0f, 0.045f, 0.0f}) * skalierung({0.03f, 0.02f, 0.03f}),
                                                0xFF2818, InstanzArt::Leuchtend, Form::Zylinder));
        }
    }

    // --- 4. Erste-Person Stim-Spritze (kurze, knackige Auto-Injektor-Animation in der linken Hand) ---
    const SpielerZustand& stimSp =
        (z.spieler.ausgeblutet && zuschauerFirstPerson && z.zuschauer.aktiv) ? z.zuschauer.spieler : z.spieler;
    if (stimSp.stimAnteil > 0.01f && !stimSp.tot && !stimSp.amBodenLiegt && !stimSp.ausgeblutet) {
        const float u = 1.0f - std::clamp(stimSp.stimAnteil, 0.0f, 1.0f); // 0 -> 1
        const float rein = std::sin(std::clamp(u, 0.0f, 1.0f) * PI);
        const float stoss = std::clamp((u - 0.30f) / 0.35f, 0.0f, 1.0f);
        const Mat4 kam = kameraLage(kamera);
        const Mat4 spritze = kam *
                             verschiebung({-0.14f + 0.06f * rein, -0.22f + 0.13f * rein - 0.03f * stoss, 0.32f + 0.06f * rein}) *
                             drehungY(0.32f) * drehungX(-0.55f + 0.25f * stoss) * drehungZ(-0.42f);
        // Gehäuse der taktischen Auto-Injektor-Spritze
        bild.nah.push_back(macheInstanz(spritze * skalierung({0.026f, 0.115f, 0.026f}), 0x262C32, InstanzArt::WaffenPolymer,
                                        Form::Zylinder));
        // Leuchtende Cyan-Grüne Adrenalin-Ampulle (leert sich beim Eindrücken!)
        const float fuellung = 1.0f - 0.75f * stoss;
        bild.nah.push_back(macheInstanz(spritze * verschiebung({0.0f, -0.012f * stoss, 0.0f}) *
                                            skalierung({0.029f, 0.056f * fuellung, 0.029f}),
                                        0x2CF0B8, InstanzArt::Leuchtend, Form::Zylinder));
        // Nadelspitze & Auslöse-Kolben oben
        bild.nah.push_back(macheInstanz(spritze * verschiebung({0.0f, -0.072f, 0.0f}) * skalierung({0.008f, 0.032f, 0.008f}),
                                        0xC8D0D8, InstanzArt::WaffenBlank, Form::Zylinder));
        bild.nah.push_back(macheInstanz(spritze * verschiebung({0.0f, 0.072f - 0.026f * stoss, 0.0f}) *
                                            skalierung({0.022f, 0.030f, 0.022f}),
                                        0xD84830, InstanzArt::WaffenPolymer, Form::Zylinder));
        // Linke Hand / Handschuh an der Spritze
        bild.nah.push_back(macheInstanz(spritze * verschiebung({-0.024f, 0.005f, -0.018f}) *
                                            skalierung({0.052f, 0.068f, 0.052f}),
                                        armFarben().handschuh, InstanzArt::WaffenPolymer, Form::Fase));
    }
}

void ergaenzeAusruestungLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);

    // Flackernde warme Feuerlichter für alle aktiven Molotov-Feuerfelder.
    for (std::size_t idx = 0; idx < z.feuerfelder.size(); ++idx) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        const Feuerfeld& ff = z.feuerfelder[idx];
        const float rest = std::clamp((ff.dauer - ff.alter) / 1.4f, 0.0f, 1.0f);
        const float aufbau = std::clamp(ff.alter / 0.20f, 0.0f, 1.0f);
        const float staerke = rest * aufbau;
        if (staerke <= 0.02f) continue;

        const float fIdx = static_cast<float>(idx);
        const float flackern = 0.84f + 0.16f * std::sin(t * 17.3f + fIdx * 2.7f) +
                               0.08f * std::sin(t * 31.1f + fIdx * 5.3f);
        PunktLicht l;
        l.ort = ff.ort + Vec3{0.08f * std::sin(t * 9.5f + fIdx), 0.72f, 0.08f * std::cos(t * 8.1f + fIdx)};
        l.farbe[0] = 3.4f * staerke * flackern;
        l.farbe[1] = 1.45f * staerke * flackern;
        l.farbe[2] = 0.30f * staerke * flackern;
        l.radius = std::max(ff.radius * 2.8f, 7.5f);
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }

    // Helles Triebwerkslicht an jeder fliegenden RPG-7-Rakete.
    for (const Granate& g : z.granaten) {
        if (g.art != GRANATE_RAKETE) continue;
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        PunktLicht l;
        l.ort = g.ort;
        l.farbe[0] = 3.6f;
        l.farbe[1] = 1.85f;
        l.farbe[2] = 0.45f;
        l.radius = 8.5f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }
}

} // namespace milly
