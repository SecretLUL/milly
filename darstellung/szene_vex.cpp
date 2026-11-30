// Phase 2 BIG BOSS: Kommandant VEX – 3D-Exo-Anzug-Extras, 4 absprengbare Module (exakt an Kern-OBBs),
// schweres Kombi-Gewehr, Raketendüsen-Abstieg, Phase-3-Overdrive, Exo-Sprung, Warn-Laser,
// 3er-Raketen-Ziel-Laser, Verstärkungs-Fackel, Schild-Überladungs-Kuppel, Napalm-Feuerlinie & Lichter.
#include "darstellung/farbe.h"
#include "darstellung/szene_extras.h"

#include "kern/figuren.h"
#include "kern/mathe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

void fuegeLeuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente, unsigned int farbe,
                     float drehOffset, float hoehenFaktor = 0.7f) {
    if (radius <= 0.02f || segmente < 3) return;
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float segLaenge = 2.0f * radius * std::sin(0.5f * schritt) * 0.88f;
    for (int i = 0; i < segmente; ++i) {
        const float w = drehOffset + static_cast<float>(i) * schritt;
        const Vec3 p = mitte + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        ziel.push_back(macheInstanz(verschiebung(p) * drehungY(-w) * skalierung({dicke, dicke * hoehenFaktor, segLaenge}),
                                    farbe, InstanzArt::Leuchtend, Form::Quader));
    }
}

void fuegeLaserPunkt(std::vector<Instanz>& ziel, Vec3 punkt, Vec3 richtung, float abstandKamera, unsigned int aussen,
                     unsigned int kern, float skala = 1.0f) {
    const float g = std::clamp(0.0034f * abstandKamera, 0.024f, 0.24f) * skala;
    const Vec3 z = normiert(richtung * -1.0f);
    Vec3 x = kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    auto scheibe = [&](Vec3 ort, float d, float t) {
        Mat4 m;
        m.m[0] = x.x * d, m.m[1] = x.y * d, m.m[2] = x.z * d;
        m.m[4] = y.x * d, m.m[5] = y.y * d, m.m[6] = y.z * d;
        m.m[8] = z.x * t, m.m[9] = z.y * t, m.m[10] = z.z * t;
        m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
        return m;
    };
    const float dicke = std::max(0.32f * g, 0.005f);
    const Vec3 p = punkt + z * std::max(0.30f * g, 0.010f);
    ziel.push_back(macheInstanz(scheibe(p, g, dicke), aussen, InstanzArt::Leuchtend, Form::Fase));
    ziel.push_back(macheInstanz(scheibe(p + z * (0.55f * dicke), 0.52f * g, 0.55f * dicke), kern, InstanzArt::Leuchtend,
                                Form::Fase));
}

float bodenHoeheUnter(const Welt& welt, Vec3 ort, float maxTiefe = 32.0f) {
    const Vec3 start = ort + Vec3{0.0f, 0.45f, 0.0f};
    float beste = maxTiefe;
    bool gefunden = false;
    for (const Block& b : welt.bloecke()) {
        if (b.art == BlockArt::Gelaender || b.art == BlockArt::Markierung) continue;
        const Vec3 diff = start - b.mitte;
        const float halb = 0.5f * std::max(b.groesse.x, b.groesse.z) + 0.5f * b.groesse.y;
        if (std::fabs(diff.x) > halb + 0.2f || std::fabs(diff.z) > halb + 0.2f) continue;
        const float d = strahlTrifftQuader(start, {0.0f, -1.0f, 0.0f}, b.lage());
        if (d >= 0.0f && d < beste) {
            beste = d;
            gefunden = true;
        }
    }
    return gefunden ? (start.y - beste) : 0.0f;
}

const SoldatZustand* findeVexSoldat(const SpielZustand& z) {
    if (z.vex.soldatIndex >= 0 && static_cast<std::size_t>(z.vex.soldatIndex) < z.soldaten.size()) {
        const SoldatZustand& s = z.soldaten[static_cast<std::size_t>(z.vex.soldatIndex)];
        if (s.lebt && s.typ == GegnerTyp::KommandantVex) return &s;
    }
    for (const SoldatZustand& s : z.soldaten) {
        if (s.lebt && s.typ == GegnerTyp::KommandantVex) return &s;
    }
    return nullptr;
}

} // namespace

// -----------------------------------------------------------------------------
// 1. Schweres Kommandant-VEX-Kombi-Gewehr (Sturm-/Durchschuss-Rail-Kombi)
// -----------------------------------------------------------------------------
void zeichneVexKombiGewehr(std::vector<Instanz>& instanzen, std::vector<Instanz>* ohneSchatten, const Mat4& rahmen,
                           bool ueberhitzt, bool warnLaserAktiv, float ausblendung, double spielzeit) {
    auto teil = [&](const Mat4& lokal, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl,
                    Form form = Form::Fase) {
        if (ausblendung > 0.0f) {
            instanzen.push_back(macheInstanzAusgeblendet(rahmen * lokal, farbe, ausblendung, form));
        } else {
            instanzen.push_back(macheInstanz(rahmen * lokal, farbe, art, form));
        }
    };

    const unsigned int stahlDunkel = 0x1B2028;
    const unsigned int stahlMittel = 0x2B333E;
    const unsigned int akzentGold = ueberhitzt ? 0x9E2014 : 0xC8962A;

    // 1. Schwerer Kommandanten-Schaft, Hauptgehäuse & taktischer Handschutz
    teil(verschiebung({0.0f, -0.01f, -0.37f}) * skalierung({0.070f, 0.115f, 0.24f}), 0x161A20, InstanzArt::WaffenPolymer);
    teil(verschiebung({0.0f, 0.015f, -0.05f}) * skalierung({0.095f, 0.125f, 0.44f}), stahlDunkel);
    teil(verschiebung({0.0f, 0.030f, 0.19f}) * skalierung({0.088f, 0.105f, 0.30f}), stahlMittel);
    // Seitlicher Kommandanten-Streifen am Gehäuse
    teil(verschiebung({0.0f, 0.032f, -0.04f}) * skalierung({0.102f, 0.022f, 0.34f}), akzentGold, InstanzArt::Normal);

    // 2. Pistolengriff, vorderer Griff & schweres Doppel-Kastenmagazin
    teil(verschiebung({0.0f, -0.085f, -0.22f}) * drehungX(0.18f) * skalierung({0.042f, 0.135f, 0.054f}), 0x14171C,
         InstanzArt::WaffenPolymer);
    teil(verschiebung({0.0f, -0.075f, 0.17f}) * drehungX(-0.08f) * skalierung({0.040f, 0.115f, 0.044f}), 0x14171C,
         InstanzArt::WaffenPolymer);
    teil(verschiebung({0.0f, -0.105f, -0.02f}) * drehungX(-0.08f) * skalierung({0.076f, 0.155f, 0.125f}), 0x20252E);
    teil(verschiebung({0.0f, -0.175f, -0.02f}) * skalierung({0.082f, 0.024f, 0.132f}), akzentGold, InstanzArt::Gold);

    // 3. Oberer schwerer Automatik-Lauf + wuchtige Mündungsbremse
    teil(verschiebung({0.0f, 0.042f, 0.41f}) * drehungX(0.5f * PI) * skalierung({0.044f, 0.32f, 0.044f}), 0x242A32,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(verschiebung({0.0f, 0.042f, 0.57f}) * drehungX(0.5f * PI) * skalierung({0.062f, 0.075f, 0.062f}), 0x15181D,
         InstanzArt::WaffenStahl, Form::Zylinder);

    // 4. Unterlauf-Durchschuss-Rail-/Laserkanone (charakteristische Kombi-Silhouette!)
    teil(verschiebung({0.0f, -0.032f, 0.34f}) * drehungX(0.5f * PI) * skalierung({0.056f, 0.38f, 0.056f}), 0x191E26,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(verschiebung({0.0f, -0.032f, 0.51f}) * skalierung({0.068f, 0.066f, 0.080f}), 0x28303B);

    // 5. Taktisches Zielvisier oben auf dem Gehäuse
    teil(verschiebung({0.0f, 0.105f, -0.04f}) * skalierung({0.056f, 0.058f, 0.22f}), 0x181C22);

    // 6. Glühende Energie-Schienen & Warnlaser-Mündung (reagiert auf Overdrive & Warnlaser!)
    if (ausblendung <= 0.0f) {
        const float t = static_cast<float>(spielzeit);
        const float puls = 0.78f + 0.22f * std::sin(t * (ueberhitzt ? 18.0f : 7.5f));
        const unsigned int schienenFarbe =
            (ueberhitzt || warnLaserAktiv) ? skaliereRgb(0xFF2010, puls) : skaliereRgb(0xFF7B20, puls);
        std::vector<Instanz>& leucht = ohneSchatten ? *ohneSchatten : instanzen;
        for (float sx : {-0.049f, 0.049f}) {
            leucht.push_back(macheInstanz(rahmen * verschiebung({sx, -0.025f, 0.34f}) * skalierung({0.012f, 0.018f, 0.32f}),
                                          schienenFarbe, InstanzArt::Leuchtend, Form::Quader));
        }
        // Zieloptik-Linse
        leucht.push_back(macheInstanz(rahmen * verschiebung({0.0f, 0.105f, 0.075f}) * drehungX(0.5f * PI) *
                                          skalierung({0.038f, 0.014f, 0.038f}),
                                      ueberhitzt ? 0xFF2210 : 0xFF6A1C, InstanzArt::Leuchtend, Form::Zylinder));
        // Aktiver Durchschuss-Laser-Ladekern an der Unterlauf-Mündung
        if (warnLaserAktiv) {
            const float ladePuls = 0.85f + 0.30f * std::sin(t * 32.0f);
            leucht.push_back(macheInstanz(rahmen * verschiebung({0.0f, -0.032f, 0.56f}) *
                                              skalierung({0.095f * ladePuls, 0.095f * ladePuls, 0.095f * ladePuls}),
                                          0xFF2810, InstanzArt::Leuchtend, Form::Fase));
            leucht.push_back(macheInstanz(rahmen * verschiebung({0.0f, -0.032f, 0.57f}) *
                                              skalierung({0.048f * ladePuls, 0.048f * ladePuls, 0.048f * ladePuls}),
                                          0xFFF0C8, InstanzArt::Leuchtend, Form::Fase));
        }
    }
}

// -----------------------------------------------------------------------------
// 2. Exo-Anzug-Extras an lebendem VEX: Phasen-Visier, Overdrive-Glühen, 4 Module,
//    Düsenflammen (Landung & Exo-Sprung) und Schild-Überladungs-Kuppel.
// -----------------------------------------------------------------------------
void fuegeVexExoExtrasHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten,
                            std::vector<WeichesTeilchen>& weich, const SoldatZustand& soldat, const VexZustand& vex,
                            const FigurPose& pose, double spielzeit, bool waermebild) {
    const float t = static_cast<float>(spielzeit);
    const float blitz = soldat.trefferBlitz;
    const float skala = std::clamp(std::max(1.0f, soldat.figur.fuelle), 1.0f, VEX_SKALA_MAX);
    const int phase = vex.aktiv ? std::clamp<int>(vex.phase, 1, 3) : 1;
    const bool overdrive = vex.aktiv && (vex.ueberhitzt || phase >= 3);
    const std::uint8_t maske = vex.aktiv ? vex.modulMaske : 0x0Fu;

    auto warm = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase) {
        welt.push_back(macheInstanz(m, helleAuf(farbe, 0.45f * blitz), InstanzArt::Warm, form));
    };

    // --- A) Phasenabhängiges glühendes Kommandanten-Visier am Helm ---
    {
        const Mat4& helm = pose[static_cast<std::size_t>(TeilArt::Helm)].welt;
        const float visPuls = 0.84f + 0.16f * std::sin(t * (overdrive ? 18.0f : 6.0f));
        unsigned int visierAussen = 0xFF5A16; // Phase 1: scharfes Orange-Rot
        unsigned int visierKern = 0xFFD46A;
        unsigned int stirnAkzent = 0xFF8C24;
        if (overdrive) {
            visierAussen = skaliereRgb(0xFF1408, 0.85f + 0.15f * visPuls); // Phase 3: intensives Overdrive-Rot
            visierKern = 0xFFE294;
            stirnAkzent = 0xFF2810;
        } else if (phase == 2) {
            visierAussen = skaliereRgb(0x28ECFF, 0.85f + 0.15f * visPuls); // Phase 2: energiegeladenes Cyan/Orange
            visierKern = 0xD4FFFF;
            stirnAkzent = 0xFF8C20;
        }
        // Markantes breites V-förmiges Exo-Visier sauber vor der dunklen Gesichtsplatte
        ohneSchatten.push_back(macheInstanz(helm * verschiebung({0.0f, 0.05f, 0.585f}) * skalierung({0.84f, 0.17f, 0.06f}),
                                            visierAussen, InstanzArt::Leuchtend, Form::Fase));
        ohneSchatten.push_back(macheInstanz(helm * verschiebung({-0.21f, 0.08f, 0.605f}) * drehungZ(-0.16f) *
                                                skalierung({0.34f, 0.09f, 0.04f}),
                                            visierKern, InstanzArt::Leuchtend, Form::Fase));
        ohneSchatten.push_back(macheInstanz(helm * verschiebung({0.21f, 0.08f, 0.605f}) * drehungZ(0.16f) *
                                                skalierung({0.34f, 0.09f, 0.04f}),
                                            visierKern, InstanzArt::Leuchtend, Form::Fase));
        // Stirn-Kommandanten-Leuchte & seitliche Helm-Statusbalken
        ohneSchatten.push_back(macheInstanz(helm * verschiebung({0.0f, 0.27f, 0.59f}) * skalierung({0.24f, 0.07f, 0.04f}),
                                            stirnAkzent, InstanzArt::Leuchtend, Form::Fase));
        for (float sx : {-0.53f, 0.53f}) {
            ohneSchatten.push_back(macheInstanz(helm * verschiebung({sx, 0.06f, 0.06f}) * skalierung({0.05f, 0.18f, 0.34f}),
                                                overdrive ? 0xFF2010 : stirnAkzent, InstanzArt::Leuchtend, Form::Quader));
        }
    }

    // --- B) Phase-3 Overdrive-Glühen (Kühlrippen, Fugen, Exo-Streben) vs. Phase 1/2 ---
    {
        const Mat4& brust = pose[static_cast<std::size_t>(TeilArt::Brust)].welt;
        if (overdrive) {
            const float odPuls = 0.72f + 0.28f * std::sin(t * 14.0f);
            const unsigned int odRot = skaliereRgb(0xFF1C08, odPuls);
            const unsigned int odHeiss = skaliereRgb(0xFF8824, 0.80f + 0.20f * odPuls);

            // Glühende seitliche Brust-Kühlrippen & Rückenkern (deutlicher visueller Kontrast zu Phase 1!)
            for (int r = -1; r <= 1; ++r) {
                const float y = -0.18f + 0.19f * static_cast<float>(r);
                ohneSchatten.push_back(macheInstanz(brust * verschiebung({0.0f, y, -0.78f}) * skalierung({0.66f, 0.08f, 0.08f}),
                                                    odRot, InstanzArt::Leuchtend, Form::Fase));
                for (float sx : {-0.54f, 0.54f}) {
                    ohneSchatten.push_back(macheInstanz(brust * verschiebung({sx, y, 0.08f}) * skalierung({0.08f, 0.09f, 0.62f}),
                                                        odRot, InstanzArt::Leuchtend, Form::Fase));
                }
            }
            // Glühender Kragenrand & Schulter-Überhitzungsstreifen
            ohneSchatten.push_back(macheInstanz(brust * verschiebung({0.0f, 0.56f, 0.48f}) * skalierung({0.78f, 0.09f, 0.08f}),
                                                odHeiss, InstanzArt::Leuchtend, Form::Fase));
            for (TeilArt armArt : {TeilArt::OberarmLinks, TeilArt::OberarmRechts}) {
                const Mat4& arm = pose[static_cast<std::size_t>(armArt)].welt;
                const float seite = armArt == TeilArt::OberarmLinks ? 0.68f : -0.68f;
                ohneSchatten.push_back(macheInstanz(arm * verschiebung({seite, 0.16f, 0.0f}) * skalierung({0.14f, 0.52f, 0.68f}),
                                                    odRot, InstanzArt::Leuchtend, Form::Fase));
            }
            for (TeilArt beinArt : {TeilArt::OberschenkelLinks, TeilArt::OberschenkelRechts,
                                    TeilArt::UnterschenkelLinks, TeilArt::UnterschenkelRechts}) {
                const Mat4& bein = pose[static_cast<std::size_t>(beinArt)].welt;
                const bool links = beinArt == TeilArt::OberschenkelLinks || beinArt == TeilArt::UnterschenkelLinks;
                const float seite = links ? 0.58f : -0.58f;
                ohneSchatten.push_back(macheInstanz(bein * verschiebung({seite, 0.0f, 0.18f}) * skalierung({0.10f, 0.72f, 0.16f}),
                                                    odRot, InstanzArt::Leuchtend, Form::Quader));
            }
            // Aufsteigender Hitzeflimmer-/Glut-Rauch um die Schultern im Overdrive
            if (!waermebild) {
                float glutFarbe[3];
                linearAus(0xFF3410, glutFarbe);
                for (int k = 0; k < 4; ++k) {
                    const float p = std::fmod(t * 1.4f + static_cast<float>(k) * 0.25f, 1.0f);
                    const float sx = (k % 2 == 0) ? -0.45f : 0.45f;
                    const Vec3 pos = transformierePunkt(brust, {sx, 0.45f + p * 0.95f, -0.35f});
                    const float r = (0.14f + 0.22f * p) * skala;
                    weich.push_back(macheWeich(verschiebung(pos) * skalierung({r * 2.0f, r * 2.2f, r * 2.0f}), glutFarbe,
                                               0.95f * (1.0f - p), 0.90f, 0.55f, 0.80f, t * 2.5f + static_cast<float>(k)));
                }
            }
        } else if (phase == 2) {
            // Phase 2: energiegeladene Cyan-Leitungen entlang Kragen & Seiten
            const float p2 = 0.75f + 0.25f * std::sin(t * 6.5f);
            const unsigned int cyan = skaliereRgb(0x30E4FF, p2);
            ohneSchatten.push_back(macheInstanz(brust * verschiebung({0.0f, 0.52f, 0.47f}) * skalierung({0.62f, 0.06f, 0.06f}),
                                                cyan, InstanzArt::Leuchtend, Form::Quader));
            for (float sx : {-0.53f, 0.53f}) {
                ohneSchatten.push_back(macheInstanz(brust * verschiebung({sx, 0.05f, 0.08f}) * skalierung({0.05f, 0.46f, 0.12f}),
                                                    cyan, InstanzArt::Leuchtend, Form::Quader));
            }
        }
    }

    // --- C) 4 absprengbare Module EXAKT über die Kern-OBB-Funktionen ---
    // Modul 0 (Bit 0): Schulter-Raketenwerfer mit 3 Rohren
    {
        const VexModulGeometrie rw = berechneVexRaketenwerfer(soldat.figur);
        const Vec3 dim = oBBGroesseVon(rw.quader);
        const Mat4& r = rw.rahmen;
        // Stabile Trägerstütze in die rechte Schulter
        warm(r * verschiebung({0.08f * dim.x, -0.58f * dim.y, -0.06f * dim.z}) * drehungZ(0.22f) *
                 skalierung({0.34f * dim.x, 0.44f * dim.y, 0.34f * dim.z}),
             0x1B2028, Form::Fase);
        if ((maske & 0x01u) != 0u) {
            // Intaktes 3-Rohr-Raketenwerfer-Gehäuse
            warm(r * verschiebung({0.0f, 0.0f, -0.04f * dim.z}) * skalierung({0.96f * dim.x, 0.88f * dim.y, 0.82f * dim.z}),
                 0x232A34, Form::Fase);
            warm(r * verschiebung({0.0f, 0.46f * dim.y, -0.02f * dim.z}) *
                     skalierung({0.84f * dim.x, 0.12f * dim.y, 0.72f * dim.z}),
                 0x323B48, Form::Fase);
            // Gelb-oranger Kommandanten-Warnbalken an den Seiten des Werfers
            warm(r * verschiebung({0.0f, 0.0f, -0.04f * dim.z}) * skalierung({1.02f * dim.x, 0.18f * dim.y, 0.56f * dim.z}),
                 overdrive ? 0xC82414 : 0xDE9C1E, Form::Quader);
            // 3 klar unterscheidbare Raketen-Rohre (2 oben + 1 unten mittig oder 3 nebeneinander -> 3 nebeneinander + dick!)
            const float rohrD = 0.29f * dim.x;
            for (int b = -1; b <= 1; ++b) {
                const float ox = static_cast<float>(b) * 0.31f * dim.x;
                const float oy = (b == 0) ? 0.10f * dim.y : -0.08f * dim.y;
                warm(r * verschiebung({ox, oy, 0.06f * dim.z}) * drehungX(0.5f * PI) *
                         skalierung({rohrD, 0.94f * dim.z, rohrD}),
                     0x161A20, Form::Zylinder);
                // Sichtbarer roter/glühender Raketen-Gefechtskopf in der Mündung
                const unsigned int kopfFarbe = vex.raketenLaserAktiv ? 0xFF4214 : 0xD83818;
                ohneSchatten.push_back(macheInstanz(r * verschiebung({ox, oy, 0.50f * dim.z}) * drehungX(0.5f * PI) *
                                                        skalierung({rohrD * 0.74f, 0.16f * dim.z, rohrD * 0.74f}),
                                                    kopfFarbe, InstanzArt::Leuchtend, Form::Kegel));
            }
            // Ziel-Laser-Sensor seitlich am Werfer
            warm(r * verschiebung({-0.52f * dim.x, 0.06f * dim.y, 0.14f * dim.z}) *
                     skalierung({0.18f * dim.x, 0.24f * dim.y, 0.36f * dim.z}),
                 0x171B21, Form::Fase);
            ohneSchatten.push_back(macheInstanz(r * verschiebung({-0.52f * dim.x, 0.06f * dim.y, 0.34f * dim.z}) *
                                                    drehungX(0.5f * PI) *
                                                    skalierung({0.045f * skala, 0.020f * skala, 0.045f * skala}),
                                                vex.raketenLaserAktiv ? 0xFF1A08 : 0xFF6020, InstanzArt::Leuchtend,
                                                Form::Zylinder));
        } else {
            // Abgesprengt: verkohlte, aufgerissene Halterung + kleine glimmende Restglut
            warm(r * verschiebung({0.0f, -0.26f * dim.y, -0.05f * dim.z}) * drehungZ(0.28f) *
                     skalierung({0.46f * dim.x, 0.22f * dim.y, 0.42f * dim.z}),
                 0x191716, Form::Keil);
            const float glut = 0.5f + 0.5f * std::sin(t * 9.0f);
            ohneSchatten.push_back(macheInstanz(r * verschiebung({0.0f, -0.18f * dim.y, 0.0f}) *
                                                    skalierung({0.06f * skala, 0.05f * skala, 0.06f * skala}),
                                                skaliereRgb(0xFF4A14, glut), InstanzArt::Leuchtend, Form::Fase));
        }
    }

    // Module 1 & 2 (Bits 1 & 2): Linkes & Rechtes leuchtendes Energie-Modul auf den Schulterpylonen
    for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
        const bool links = (sideIdx == 0);
        const std::uint8_t bit = links ? 0x02u : 0x04u;
        const VexModulGeometrie em = berechneVexEnergieModul(soldat.figur, links);
        const Vec3 dim = oBBGroesseVon(em.quader);
        const Mat4& r = em.rahmen;
        const float innen = links ? -1.0f : 1.0f;

        // Gepanzerter Schulterpylon-Arm verbindet das Modul fest mit dem Exo-Anzug
        warm(r * verschiebung({innen * 0.72f * dim.x, -0.28f * dim.y, 0.0f}) * drehungZ(innen * -0.45f) *
                 skalierung({0.95f * dim.x, 0.26f * dim.y, 0.36f * dim.z}),
             0x1E242D, Form::Fase);

        if ((maske & bit) != 0u) {
            const float ePuls = 0.76f + 0.24f * std::sin(t * (vex.schildAktiv ? 15.0f : 6.0f) + (links ? 0.0f : 1.8f));
            const unsigned int kernHex = overdrive ? mischeFarbe(0xFF3410, 0xFF9E2C, ePuls)
                                                   : (vex.schildAktiv ? 0x48F6FF : 0x26D8FF);
            const unsigned int kernLeucht = skaliereRgb(kernHex, 0.80f + 0.20f * ePuls);

            // Obere & untere gepanzerte Kappen
            warm(r * verschiebung({0.0f, 0.42f * dim.y, 0.0f}) * skalierung({0.92f * dim.x, 0.18f * dim.y, 0.90f * dim.z}),
                 0x222933, Form::Fase);
            warm(r * verschiebung({0.0f, -0.42f * dim.y, 0.0f}) * skalierung({0.92f * dim.x, 0.18f * dim.y, 0.90f * dim.z}),
                 0x222933, Form::Fase);
            // Schutzkäfig-Streben rund um den Energiekern
            for (float sz : {-0.38f * dim.z, 0.38f * dim.z}) {
                warm(r * verschiebung({innen * 0.34f * dim.x, 0.0f, sz}) *
                         skalierung({0.18f * dim.x, 0.84f * dim.y, 0.16f * dim.z}),
                     0x171C24, Form::Quader);
            }
            // Großer, hell glühender Energiekern-Zylinder (sofort als Schwachstelle lesbar!)
            ohneSchatten.push_back(macheInstanz(r * skalierung({0.64f * dim.x, 0.74f * dim.y, 0.64f * dim.z}), kernLeucht,
                                                InstanzArt::Leuchtend, Form::Zylinder));
            ohneSchatten.push_back(macheInstanz(r * skalierung({0.78f * dim.x, 0.16f * dim.y, 0.78f * dim.z}),
                                                overdrive ? 0xFFE080 : 0xD2FFFF, InstanzArt::Leuchtend, Form::Zylinder));
            // Obere Status-Spitze
            ohneSchatten.push_back(macheInstanz(r * verschiebung({0.0f, 0.56f * dim.y, 0.0f}) *
                                                    skalierung({0.34f * dim.x, 0.12f * dim.y, 0.34f * dim.z}),
                                                kernLeucht, InstanzArt::Leuchtend, Form::Kegel));
        } else {
            // Abgesprengt: dunkler verkohlter Pylon-Stumpf + knisternder Kurzschluss-Funke
            warm(r * verschiebung({innen * 0.12f * dim.x, -0.32f * dim.y, 0.0f}) * drehungZ(innen * 0.25f) *
                     skalierung({0.46f * dim.x, 0.26f * dim.y, 0.44f * dim.z}),
                 0x181615, Form::Keil);
            const float funk = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(t * 17.0f + (links ? 0.5f : 2.9f)));
            ohneSchatten.push_back(macheInstanz(r * verschiebung({0.0f, -0.18f * dim.y, 0.0f}) *
                                                    skalierung({0.055f * skala, 0.055f * skala, 0.055f * skala}),
                                                skaliereRgb(0x38D8FF, funk), InstanzArt::Leuchtend, Form::Fase));
        }
    }

    // Modul 3 (Bit 3): Schwere absprengbare Brust-/Schulterpanzerung (wird in Phase 2 abgeworfen!)
    {
        const VexModulGeometrie pz = berechneVexPanzerung(soldat.figur);
        const Vec3 dim = oBBGroesseVon(pz.quader);
        const Mat4& r = pz.rahmen;
        if ((maske & 0x08u) != 0u) {
            // Massive, wuchtige Kommandanten-Brustpanzerung mit ERA-Kacheln & Gold/Rot-Chevron
            warm(r * skalierung({0.96f * dim.x, 0.94f * dim.y, 0.84f * dim.z}), 0x222933, Form::Fase);
            // Oberer abgewinkelter Brust-Deflektor
            warm(r * verschiebung({0.0f, 0.34f * dim.y, 0.24f * dim.z}) * drehungX(-0.22f) *
                     skalierung({0.88f * dim.x, 0.32f * dim.y, 0.58f * dim.z}),
                 0x2C3542, Form::Fase);
            // 4 schwere ERA-Reaktivpanzer-Blöcke
            for (int k = 0; k < 4; ++k) {
                const float sx = (k % 2 == 0 ? -0.24f : 0.24f) * dim.x;
                const float sy = (k < 2 ? 0.06f : -0.26f) * dim.y;
                warm(r * verschiebung({sx, sy, 0.42f * dim.z}) * skalierung({0.38f * dim.x, 0.24f * dim.y, 0.28f * dim.z}),
                     0x1A2028, Form::Fase);
            }
            // Markantes Kommandanten-Rang-V-Chevron in Gold & Karmesinrot
            warm(r * verschiebung({-0.14f * dim.x, 0.34f * dim.y, 0.54f * dim.z}) * drehungZ(-0.42f) *
                     skalierung({0.32f * dim.x, 0.09f * dim.y, 0.14f * dim.z}),
                 0xD9A426, Form::Fase);
            warm(r * verschiebung({0.14f * dim.x, 0.34f * dim.y, 0.54f * dim.z}) * drehungZ(0.42f) *
                     skalierung({0.32f * dim.x, 0.09f * dim.y, 0.14f * dim.z}),
                 0xD9A426, Form::Fase);
            warm(r * verschiebung({0.0f, 0.18f * dim.y, 0.55f * dim.z}) * skalierung({0.64f * dim.x, 0.07f * dim.y, 0.10f * dim.z}),
                 0xB41E16, Form::Quader);
            // Zwei warme Front-Positionslichter an der Brustpanzerung
            for (float sx : {-0.38f * dim.x, 0.38f * dim.x}) {
                ohneSchatten.push_back(macheInstanz(r * verschiebung({sx, 0.36f * dim.y, 0.50f * dim.z}) *
                                                        skalierung({0.055f * skala, 0.036f * skala, 0.026f * skala}),
                                                    0xFF9A28, InstanzArt::Leuchtend, Form::Fase));
            }
        } else {
            // Panzerung abgeworfen (Phase 2/3) bzw. zerstört -> freiliegender glühender Exo-Reaktorkern!
            const float reaktorPuls = 0.78f + 0.22f * std::sin(t * (overdrive ? 18.0f : 8.5f));
            const unsigned int kernFarbe = overdrive ? skaliereRgb(0xFF1C08, reaktorPuls) : skaliereRgb(0x30ECFF, reaktorPuls);
            const unsigned int kernMitte = overdrive ? 0xFFD470 : 0xD8FFFF;
            warm(r * verschiebung({0.0f, 0.02f * dim.y, -0.34f * dim.z}) *
                     skalierung({0.46f * dim.x, 0.52f * dim.y, 0.24f * dim.z}),
                 0x14181F, Form::Fase);
            ohneSchatten.push_back(macheInstanz(r * verschiebung({0.0f, 0.02f * dim.y, -0.18f * dim.z}) * drehungX(0.5f * PI) *
                                                    skalierung({0.24f * skala, 0.05f * skala, 0.24f * skala}),
                                                kernFarbe, InstanzArt::Leuchtend, Form::Zylinder));
            ohneSchatten.push_back(macheInstanz(r * verschiebung({0.0f, 0.02f * dim.y, -0.14f * dim.z}) * drehungX(0.5f * PI) *
                                                    skalierung({0.13f * skala, 0.04f * skala, 0.13f * skala}),
                                                kernMitte, InstanzArt::Leuchtend, Form::Zylinder));
            // Seitliche freiliegende Energie-Schläuche
            for (float sx : {-0.26f * dim.x, 0.26f * dim.x}) {
                ohneSchatten.push_back(macheInstanz(r * verschiebung({sx, 0.0f, -0.24f * dim.z}) *
                                                        skalierung({0.04f * skala, 0.36f * dim.y, 0.04f * skala}),
                                                    kernFarbe, InstanzArt::Leuchtend, Form::Quader));
            }
        }
    }

    // --- D) Raketendüsen-Flammen bei Abstieg (`landungAktiv`) oder Phase-3 Exo-Sprung (`sprungAktiv`) ---
    if (vex.aktiv && (vex.landungAktiv || vex.sprungAktiv)) {
        const Mat4& brust = pose[static_cast<std::size_t>(TeilArt::Brust)].welt;
        const float flack = 0.84f + 0.24f * std::sin(t * 42.0f);
        const float schubSkala = (vex.landungAktiv ? 1.25f : 0.98f) * skala;
        const unsigned int flammeAussen = overdrive ? 0xFF2E0A : 0xFF6E14;
        const unsigned int flammeKern = 0xFFF2B2;

        // Twin-Jetpack-Triebwerke hinten an der Brust
        for (float sx : {-0.28f, 0.28f}) {
            const Vec3 duereWelt = transformierePunkt(brust, {sx, -0.45f, -0.78f});
            const Mat4 kegelBasis = verschiebung(duereWelt + Vec3{0.0f, -0.58f * schubSkala * flack, 0.0f}) * drehungX(PI);
            ohneSchatten.push_back(macheInstanz(kegelBasis * skalierung({0.26f * flack * schubSkala, 1.15f * flack * schubSkala,
                                                                         0.26f * flack * schubSkala}),
                                                flammeAussen, InstanzArt::Leuchtend, Form::Kegel));
            ohneSchatten.push_back(macheInstanz(verschiebung(duereWelt + Vec3{0.0f, -0.34f * schubSkala * flack, 0.0f}) *
                                                    drehungX(PI) * skalierung({0.14f * flack * schubSkala, 0.68f * flack * schubSkala,
                                                                               0.14f * flack * schubSkala}),
                                                flammeKern, InstanzArt::Leuchtend, Form::Kegel));
            // Weiche Feuer- & Rauchschwaden aus den Düsen
            float fFarbe[3], rFarbe[3];
            linearAus(flammeAussen, fFarbe);
            linearAus(0x5A5652, rFarbe);
            for (int k = 0; k < 4; ++k) {
                const float u = std::fmod(t * 4.5f + static_cast<float>(k) * 0.25f + (sx > 0.0f ? 0.13f : 0.0f), 1.0f);
                const Vec3 p = duereWelt + Vec3{0.18f * skala * u * std::sin(t * 12.0f + static_cast<float>(k)),
                                                -0.25f * skala - u * (2.5f * schubSkala),
                                                0.18f * skala * u * std::cos(t * 11.0f + static_cast<float>(k))};
                const float rad = (0.22f + 0.46f * u) * schubSkala;
                if (u < 0.45f) {
                    weich.push_back(macheWeich(verschiebung(p) * skalierung({rad * 2.0f, rad * 2.2f, rad * 2.0f}), fFarbe,
                                               2.2f * (1.0f - u), 1.0f, 0.65f, 0.78f, t * 5.0f + static_cast<float>(k)));
                } else if (!waermebild) {
                    weich.push_back(macheWeich(verschiebung(p) * skalierung({rad * 2.4f, rad * 2.2f, rad * 2.4f}), rFarbe,
                                               0.85f * (1.0f - u), 0.15f, 0.0f, 0.85f, t * 3.0f + static_cast<float>(k)));
                }
            }
        }
        // Stabilisierungs-Stiefeldüsen unter beiden Exo-Füßen
        for (TeilArt fussArt : {TeilArt::FussLinks, TeilArt::FussRechts}) {
            const Vec3 fussOrt = ortVon(pose[static_cast<std::size_t>(fussArt)].welt) + Vec3{0.0f, -0.06f * skala, 0.0f};
            ohneSchatten.push_back(macheInstanz(verschiebung(fussOrt + Vec3{0.0f, -0.32f * flack * skala, 0.0f}) * drehungX(PI) *
                                                    skalierung({0.16f * flack * skala, 0.64f * flack * skala, 0.16f * flack * skala}),
                                                flammeAussen, InstanzArt::Leuchtend, Form::Kegel));
            ohneSchatten.push_back(macheInstanz(verschiebung(fussOrt + Vec3{0.0f, -0.18f * flack * skala, 0.0f}) * drehungX(PI) *
                                                    skalierung({0.085f * flack * skala, 0.36f * flack * skala, 0.085f * flack * skala}),
                                                flammeKern, InstanzArt::Leuchtend, Form::Kegel));
        }
    }

    // --- E) Schild-Überladungs-Aura (`vex.schildAktiv`): segmentierte Cyan/Blau Energie-Kuppel & Hex-Ringe ---
    if (vex.aktiv && vex.schildAktiv) {
        const float schildAnteil = vex.schildMax > 1.0f ? std::clamp(vex.schild / vex.schildMax, 0.0f, 1.0f) : 1.0f;
        const float pulsFreq = schildAnteil < 0.30f ? 22.0f : 7.0f;
        const float puls = 0.72f + 0.28f * std::sin(t * pulsFreq);
        const unsigned int schildCyan = skaliereRgb(mischeFarbe(0x1E8EFF, 0x36F4FF, 0.65f), puls);
        const unsigned int schildHell = skaliereRgb(0xC2FAFF, 0.80f + 0.20f * puls);

        const Vec3 basis = soldat.figur.pos;
        // 4 gestufte rotierende Hex-/Energie-Ringe formen eine klare Schutz-Kuppel proportional zur Gigant-Skala (~3,5 m Radius, ~6,3 m Höhe)
        struct RingStufe {
            float y;
            float rad;
            float dicke;
            float dreh;
        };
        const std::array<RingStufe, 4> stufen = {{
            {0.30f * skala, 1.18f * skala, 0.044f * skala, t * 1.1f},
            {1.02f * skala, 1.32f * skala, 0.052f * skala, -t * 0.9f + 0.26f},
            {1.76f * skala, 1.18f * skala, 0.046f * skala, t * 1.3f + 0.52f},
            {2.38f * skala, 0.70f * skala, 0.038f * skala, -t * 1.6f},
        }};
        for (const RingStufe& st : stufen) {
            fuegeLeuchtRing(ohneSchatten, basis + Vec3{0.0f, st.y, 0.0f}, st.rad, st.dicke, 12, schildCyan, st.dreh, 0.85f);
            fuegeLeuchtRing(ohneSchatten, basis + Vec3{0.0f, st.y, 0.0f}, st.rad * 0.985f, st.dicke * 0.42f, 6, schildHell,
                            st.dreh + 0.25f, 0.70f);
        }
        // 6 vertikale/gebogene Hex-Kuppel-Rippen verbinden die Ringe zur halboffenen Energie-Kuppel
        for (int k = 0; k < 6; ++k) {
            const float w = t * 0.55f + static_cast<float>(k) * (PI / 3.0f);
            const Vec3 p0 = basis + Vec3{std::cos(w) * stufen[0].rad, stufen[0].y, std::sin(w) * stufen[0].rad};
            const Vec3 p1 = basis + Vec3{std::cos(w) * stufen[1].rad, stufen[1].y, std::sin(w) * stufen[1].rad};
            const Vec3 p2 = basis + Vec3{std::cos(w) * stufen[2].rad, stufen[2].y, std::sin(w) * stufen[2].rad};
            const Vec3 p3 = basis + Vec3{std::cos(w) * stufen[3].rad, stufen[3].y, std::sin(w) * stufen[3].rad};
            fuegeStrichHinzu(ohneSchatten, p0, p1, 0.032f * skala, schildCyan);
            fuegeStrichHinzu(ohneSchatten, p1, p2, 0.032f * skala, schildCyan);
            fuegeStrichHinzu(ohneSchatten, p2, p3, 0.028f * skala, schildHell);
        }
        // Energie-Versorgungsstrahlen von intakten Energie-Modulen in den Schild
        for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
            const bool links = (sideIdx == 0);
            if ((maske & (links ? 0x02u : 0x04u)) == 0u) continue;
            const VexModulGeometrie em = berechneVexEnergieModul(soldat.figur, links);
            const Vec3 krone = basis + Vec3{0.0f, stufen[3].y, 0.0f};
            fuegeStrichHinzu(ohneSchatten, em.mitte + Vec3{0.0f, 0.12f * skala, 0.0f}, krone, 0.024f * skala, schildHell);
        }
    }
}

// -----------------------------------------------------------------------------
// 3. Welt-Kampfeffekte von Kommandant VEX
// -----------------------------------------------------------------------------
void ergaenzeSzeneVex(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                      Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const float t = static_cast<float>(spielzeit);

    // Feindliche VEX-Raketen im Flug (zusätzlich zum RPG-Raketen-Modell aus szene_ausruestung.cpp: auffälliger roter Warn-Schweif)
    for (const Granate& g : z.granaten) {
        if (g.art != GRANATE_RAKETE || !g.vomGegner) continue;
        const Vec3 dir = laenge(g.tempo) > 0.1f ? normiert(g.tempo) : Vec3{0.0f, 0.0f, 1.0f};
        fuegeStrichHinzu(ohneSchatten, g.ort - dir * 0.35f, g.ort - dir * 2.8f, 0.042f, 0xFF4218);
        fuegeStrichHinzu(ohneSchatten, g.ort - dir * 0.30f, g.ort - dir * 1.4f, 0.020f, 0xFFE8A4);
    }

    if (!z.vex.aktiv) return;
    const SoldatZustand* vexSoldat = findeVexSoldat(z);
    const float vSkala =
        vexSoldat ? std::clamp(std::max(1.0f, vexSoldat->figur.fuelle), 1.0f, VEX_SKALA_MAX)
                  : gegnerFuelle(GegnerTyp::KommandantVex);

    // --- 1) Raketendüsen-Abstieg: Bodenziel-Markierung & Druckwellen-Ring direkt unter VEX ---
    if (z.vex.landungAktiv && vexSoldat) {
        const float bodenY = bodenHoeheUnter(welt, vexSoldat->figur.pos);
        const Vec3 boden{vexSoldat->figur.pos.x, bodenY + 0.06f, vexSoldat->figur.pos.z};
        const float puls = 0.65f + 0.35f * std::sin(t * 14.0f);
        const unsigned int rot = skaliereRgb(0xFF2810, puls);
        const unsigned int orange = skaliereRgb(0xFF8C1C, 0.80f + 0.20f * puls);

        fuegeLeuchtRing(ohneSchatten, boden, 3.0f * vSkala, 0.13f * vSkala, 24, rot, t * 1.2f);
        fuegeLeuchtRing(ohneSchatten, boden + Vec3{0.0f, 0.02f, 0.0f}, (1.55f + 0.26f * std::sin(t * 8.0f)) * vSkala,
                        0.095f * vSkala, 16, orange, -t * 2.0f);
        // Zielkreuz am Boden + vertikale Abstiegs-Leitlinie
        ohneSchatten.push_back(macheInstanz(verschiebung(boden) * skalierung({2.4f * vSkala, 0.06f, 0.12f * vSkala}), rot,
                                            InstanzArt::Leuchtend));
        ohneSchatten.push_back(macheInstanz(verschiebung(boden) * skalierung({0.12f * vSkala, 0.06f, 2.4f * vSkala}), rot,
                                            InstanzArt::Leuchtend));
        if (vexSoldat->figur.pos.y - bodenY > 0.6f) {
            fuegeStrichHinzu(ohneSchatten, boden, vexSoldat->figur.pos + Vec3{0.0f, 0.2f * vSkala, 0.0f}, 0.065f * vSkala,
                             skaliereRgb(0xFF7020, 0.70f));
        }
        // Aufwirbelnder Staub-/Glutschleier direkt am Landeort
        if (!bild.effekte.waermebild) {
            float staubFarbe[3];
            linearAus(0xB89878, staubFarbe);
            for (int k = 0; k < 8; ++k) {
                const float w = static_cast<float>(k) * (0.25f * PI) + t * 1.5f;
                const float rad = (0.95f + 2.15f * std::fmod(t * 1.6f + static_cast<float>(k) * 0.125f, 1.0f)) * vSkala;
                const Vec3 p = boden + Vec3{std::cos(w) * rad, 0.30f * vSkala, std::sin(w) * rad};
                bild.weich.push_back(macheWeich(verschiebung(p) * skalierung({1.15f * vSkala, 0.62f * vSkala, 1.15f * vSkala}),
                                                staubFarbe, 0.65f, 0.20f, 0.0f, 0.85f, t * 2.0f + static_cast<float>(k)));
            }
        }
    }

    // --- 2) Phase-3 Exo-Sprung: leuchtender Schockwellenring am Boden unter VEX ---
    if (z.vex.sprungAktiv && vexSoldat) {
        const float bodenY = bodenHoeheUnter(welt, vexSoldat->figur.pos);
        const Vec3 boden{vexSoldat->figur.pos.x, bodenY + 0.07f, vexSoldat->figur.pos.z};
        const float phase = std::fmod(t * 2.4f, 1.0f);
        const float welleRad = (1.35f + phase * 3.6f) * vSkala;
        const float puls = 0.75f + 0.25f * std::sin(t * 18.0f);
        fuegeLeuchtRing(ohneSchatten, boden, welleRad, 0.12f * vSkala * (1.0f - 0.4f * phase), 22,
                        skaliereRgb(0xFF2810, 1.0f - 0.45f * phase), t * 2.5f);
        fuegeLeuchtRing(ohneSchatten, boden + Vec3{0.0f, 0.03f, 0.0f}, 1.85f * vSkala, 0.085f * vSkala, 16,
                        skaliereRgb(0xFF9624, puls), -t * 3.0f);
        // Leuchtende Druckwelle direkt um VEX in der Luft
        fuegeLeuchtRing(ohneSchatten, vexSoldat->figur.pos + Vec3{0.0f, 0.16f * vSkala, 0.0f}, 1.32f * vSkala, 0.065f * vSkala,
                        14, 0xFF5618, t * 4.5f);
    }

    // --- 3) Roter Laser-Vorwarnstrahl (`z.vex.warnLaserAktiv`) ---
    if (z.vex.warnLaserAktiv) {
        const Vec3 von = z.vex.warnLaserVon;
        const Vec3 nach = z.vex.warnLaserNach;
        const Vec3 delta = nach - von;
        const float len = laenge(delta);
        if (len > 0.15f) {
            const Vec3 dir = delta * (1.0f / len);
            const float puls = 0.72f + 0.28f * std::sin(t * 26.0f);
            const float dicke = 0.048f + 0.018f * puls;
            const unsigned int rotAussen = mischeFarbe(0xFF1408, 0xFF4818, puls);
            // Äußerer heller roter Durchschuss-Warnlaser + heißer weiß-oranger Kern
            fuegeStrichHinzu(ohneSchatten, von, nach, dicke, rotAussen);
            fuegeStrichHinzu(ohneSchatten, von, nach, dicke * 0.40f, 0xFFE6B8);
            // Glühender Emitter-Stern am Ursprung
            const float eAussen = 0.13f * vSkala * puls;
            const float eKern = 0.065f * vSkala * puls;
            ohneSchatten.push_back(macheInstanz(verschiebung(von) * skalierung({eAussen, eAussen, eAussen}),
                                                0xFF2C10, InstanzArt::Leuchtend, Form::Fase));
            ohneSchatten.push_back(macheInstanz(verschiebung(von) * skalierung({eKern, eKern, eKern}),
                                                0xFFF2CC, InstanzArt::Leuchtend, Form::Fase));
            // Klarer Zielpunkt & pulsierender Zielring am Auftreffpunkt
            const float abstKam = laenge(nach - kamera.auge);
            fuegeLaserPunkt(ohneSchatten, nach, dir, abstKam, 0xFF1A08, 0xFFF4D0, 1.75f);
            fuegeLeuchtRing(ohneSchatten, nach, 0.34f + 0.12f * puls, 0.032f, 12, rotAussen, t * 5.0f);
        }
    }

    // --- 4) 3er-Ziel-Laser & Zielkreise am Boden (`z.vex.raketenLaserAktiv`) ---
    if (z.vex.raketenLaserAktiv) {
        Vec3 werferMitte = vexSoldat ? (berechneVexRaketenwerfer(vexSoldat->figur).mitte + Vec3{0.0f, 0.04f * vSkala, 0.0f})
                                     : (z.vex.raketenZiele[0] + Vec3{0.0f, 4.5f, 0.0f});
        Vec3 seitVektor{1.0f, 0.0f, 0.0f};
        if (vexSoldat) {
            seitVektor = {std::cos(vexSoldat->figur.richtung), 0.0f, -std::sin(vexSoldat->figur.richtung)};
        }
        const float puls = 0.70f + 0.30f * std::sin(t * 20.0f);
        for (int r = 0; r < 3; ++r) {
            const Vec3 ziel = z.vex.raketenZiele[static_cast<std::size_t>(r)];
            const Vec3 start = werferMitte + seitVektor * (static_cast<float>(r - 1) * 0.09f * vSkala);
            const Vec3 delta = ziel - start;
            const float len = laenge(delta);
            if (len > 0.15f) {
                const Vec3 dir = delta * (1.0f / len);
                const unsigned int strahlRot = mischeFarbe(0xFF2A0C, 0xFF701E, puls);
                fuegeStrichHinzu(ohneSchatten, start, ziel, 0.022f + 0.008f * puls, strahlRot);
                fuegeStrichHinzu(ohneSchatten, start, ziel, 0.009f, 0xFFE0A4);
                fuegeLaserPunkt(ohneSchatten, ziel, dir, laenge(ziel - kamera.auge), 0xFF3410, 0xFFF0C4, 1.35f);
            }
            // Deutlicher Gefahren-Zielkreis am Boden unter jedem der 3 Raketen-Ziele
            const float bodenY = bodenHoeheUnter(welt, ziel, 12.0f);
            const Vec3 kreisMitte{ziel.x, bodenY + 0.06f, ziel.z};
            fuegeLeuchtRing(ohneSchatten, kreisMitte, 2.25f, 0.11f, 16, skaliereRgb(0xFF2810, puls),
                            t * 1.4f + static_cast<float>(r) * 0.7f);
            fuegeLeuchtRing(ohneSchatten, kreisMitte + Vec3{0.0f, 0.02f, 0.0f}, 1.05f, 0.075f, 12, 0xFF9020,
                            -t * 2.2f + static_cast<float>(r));
            ohneSchatten.push_back(macheInstanz(verschiebung(kreisMitte) * skalierung({1.1f, 0.04f, 0.10f}), 0xFF3614,
                                                InstanzArt::Leuchtend));
            ohneSchatten.push_back(macheInstanz(verschiebung(kreisMitte) * skalierung({0.10f, 0.04f, 1.1f}), 0xFF3614,
                                                InstanzArt::Leuchtend));
            // Feine vertikale Ziel-Säule macht den Einschlagpunkt auch hinter niedriger Deckung lesbar
            ohneSchatten.push_back(macheInstanz(verschiebung(kreisMitte + Vec3{0.0f, 2.6f, 0.0f}) *
                                                    skalierung({0.055f, 5.2f, 0.055f}),
                                                skaliereRgb(0xFF4214, 0.65f * puls), InstanzArt::Leuchtend, Form::Zylinder));
        }
    }

    // --- 5) Rote Verstärkungs-Fackel (`z.vex.fackelAktiv`) ---
    if (z.vex.fackelAktiv) {
        const float bodenY = bodenHoeheUnter(welt, z.vex.fackelOrt, 8.0f);
        const Vec3 ort{z.vex.fackelOrt.x, bodenY, z.vex.fackelOrt.z};
        const float flack = 0.75f + 0.25f * std::sin(t * 24.0f);

        // Signalfackel-Gehäuse schräg auf dem Boden + intensiv glühende Spitze
        const Mat4 fackelM = verschiebung(ort + Vec3{0.0f, 0.06f, 0.0f}) * drehungY(0.6f) * drehungZ(1.18f);
        bild.welt.push_back(macheInstanz(fackelM * skalierung({0.065f, 0.30f, 0.065f}), 0x8A1C16, InstanzArt::WaffenPolymer,
                                         Form::Zylinder));
        ohneSchatten.push_back(macheInstanz(fackelM * verschiebung({0.0f, 0.16f, 0.0f}) *
                                                skalierung({0.12f * flack, 0.14f * flack, 0.12f * flack}),
                                            0xFF1C10, InstanzArt::Leuchtend, Form::Fase));
        ohneSchatten.push_back(macheInstanz(fackelM * verschiebung({0.0f, 0.18f, 0.0f}) *
                                                skalierung({0.065f * flack, 0.08f * flack, 0.065f * flack}),
                                            0xFFE8D8, InstanzArt::Leuchtend, Form::Fase));
        // Leuchtender Bodenring + hoher roter Signalstrahl (über die ganze Arena sichtbar!)
        fuegeLeuchtRing(ohneSchatten, ort + Vec3{0.0f, 0.05f, 0.0f}, 0.95f, 0.07f, 12, skaliereRgb(0xFF2014, flack), t * 1.8f);
        ohneSchatten.push_back(macheInstanz(verschiebung(ort + Vec3{0.0f, 5.2f, 0.0f}) * skalierung({0.08f, 10.4f, 0.08f}),
                                            skaliereRgb(0xFF2416, 0.75f * flack), InstanzArt::Leuchtend, Form::Zylinder));
        // Dicht aufsteigender roter Signalrauch (`WeichesTeilchen`)
        if (!bild.effekte.waermebild) {
            float rauchRot[3], rauchHell[3];
            linearAus(0xD81E14, rauchRot);
            linearAus(0xFF4C34, rauchHell);
            for (int k = 0; k < 9; ++k) {
                const float phase = std::fmod(t * 0.62f + static_cast<float>(k) / 9.0f, 1.0f);
                const float h = 0.25f + phase * 10.5f;
                const float dx = 0.55f * phase * std::sin(t * 2.1f + static_cast<float>(k) * 1.4f);
                const float dz = 0.45f * phase * std::cos(t * 1.8f + static_cast<float>(k) * 1.1f);
                const float rad = 0.35f + phase * 1.25f;
                const Vec3 pos = ort + Vec3{dx, h, dz};
                const float* col = (k % 2 == 0) ? rauchRot : rauchHell;
                bild.weich.push_back(macheWeich(verschiebung(pos) * skalierung({rad * 2.0f, rad * 1.9f, rad * 2.0f}), col,
                                                (1.0f - phase) * 0.85f, 0.45f * (1.0f - phase), 0.18f, 0.82f,
                                                static_cast<float>(k) * 1.9f + t * 0.8f));
            }
        }
    }

    // --- 6) Brennende Napalm-Feuerlinie (`z.vex.napalmAktiv`) ---
    if (z.vex.napalmAktiv) {
        const Vec3 start = z.vex.napalmStart;
        const Vec3 ende = z.vex.napalmEnde;
        const Vec3 delta = ende - start;
        const float len = laenge(delta);
        if (len > 0.25f) {
            const float ausblend = std::clamp(z.vex.napalmRest / 1.0f, 0.25f, 1.0f);
            const Vec3 dir = delta * (1.0f / len);
            const Vec3 quer{-dir.z, 0.0f, dir.x};
            const float gier = std::atan2(dir.x, dir.z);

            // Durchgehender verkohlter Streifen + glühender Boden-Glutstreifen entlang der gesamten Linie
            const int segs = std::clamp(static_cast<int>(std::ceil(len / 1.35f)), 6, 18);
            const float segLen = len / static_cast<float>(segs);
            float fGelb[3], fOrange[3], fRot[3], rauchDunkel[3];
            linearAus(0xFFE064, fGelb);
            linearAus(0xFF6814, fOrange);
            linearAus(0xC8240A, fRot);
            linearAus(0x221C1A, rauchDunkel);

            for (int i = 0; i < segs; ++i) {
                const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(segs);
                const Vec3 pRoh = mische(start, ende, u);
                const float yBoden = bodenHoeheUnter(welt, pRoh, 8.0f);
                const Vec3 p{pRoh.x, yBoden, pRoh.z};
                const float fi = static_cast<float>(i);
                const float flack = 0.78f + 0.22f * std::sin(t * 14.0f + fi * 1.9f);

                // Verkohlter Brandstreifen + hell glühender Napalm-Glutkern am Boden
                bild.welt.push_back(macheInstanz(verschiebung(p + Vec3{0.0f, 0.012f, 0.0f}) * drehungY(gier) *
                                                     skalierung({1.85f, 0.024f, segLen * 1.15f}),
                                                 0x1A120E, InstanzArt::Normal, Form::Quader));
                ohneSchatten.push_back(macheInstanz(verschiebung(p + Vec3{0.0f, 0.026f, 0.0f}) * drehungY(gier) *
                                                        skalierung({1.15f * flack, 0.022f, segLen * 1.08f}),
                                                    skaliereRgb(0xFF5610, ausblend * flack), InstanzArt::Leuchtend,
                                                    Form::Quader));
                ohneSchatten.push_back(macheInstanz(verschiebung(p + Vec3{0.0f, 0.036f, 0.0f}) * drehungY(gier) *
                                                        skalierung({0.55f * flack, 0.018f, segLen * 1.02f}),
                                                    skaliereRgb(0xFFBE38, ausblend * flack), InstanzArt::Leuchtend,
                                                    Form::Quader));

                // Hohe, dichte Feuer-`WeichesTeilchen` (1,4–2,4 m hoch -> auch über Deckungen hinweg gut sichtbar!)
                for (int k = 0; k < 2; ++k) {
                    const float seite = (k == 0 ? -0.34f : 0.34f) * std::sin(fi * 2.7f + static_cast<float>(k) * 3.1f);
                    const float flammeFlack = 0.80f + 0.28f * std::sin(t * (12.0f + fi * 0.9f) + fi * 2.1f + static_cast<float>(k));
                    const float breite = (0.78f + 0.24f * (k % 2)) * ausblend * flammeFlack;
                    const float hoehe = (1.55f + 0.72f * flammeFlack) * ausblend;
                    const Vec3 fOrt = p + quer * seite + Vec3{0.0f, 0.48f * hoehe, 0.0f};
                    const float* col = (k == 0) ? ((i % 2 == 0) ? fGelb : fOrange) : fRot;
                    bild.weich.push_back(macheWeich(verschiebung(fOrt) * drehungY(t * 1.2f + fi) *
                                                        skalierung({breite, hoehe, breite}),
                                                    col, 2.3f * ausblend, 1.0f, 0.60f, 0.82f,
                                                    t * 3.2f + fi * 1.7f + static_cast<float>(k) * 4.0f));
                }
                // Aufsteigende dunkle Napalm-Rauchschwaden über jeder zweiten Stelle
                if (!bild.effekte.waermebild && (i % 2 == 0)) {
                    const float rPhase = std::fmod(t * 0.55f + fi * 0.19f, 1.0f);
                    const Vec3 rOrt = p + Vec3{0.25f * std::sin(t * 1.5f + fi), 1.4f + rPhase * 3.4f, 0.25f * std::cos(t * 1.3f + fi)};
                    const float rad = (0.55f + 0.75f * rPhase) * ausblend;
                    bild.weich.push_back(macheWeich(verschiebung(rOrt) * skalierung({rad * 2.0f, rad * 1.8f, rad * 2.0f}),
                                                    rauchDunkel, 0.55f * (1.0f - rPhase) * ausblend, 0.05f, 0.0f, 0.86f,
                                                    fi * 2.3f + t));
                }
            }
        }
    }
}

// -----------------------------------------------------------------------------
// 4. Dynamische Punktlichter von Kommandant VEX
// -----------------------------------------------------------------------------
void ergaenzeVexLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    if (!z.vex.aktiv) return;
    const float t = static_cast<float>(zeitBild);
    const SoldatZustand* vexSoldat = findeVexSoldat(z);

    // Sicherstellen, dass VEX-Lichter auch bei Grafikstufe „Niedrig“ sichtbar bleiben.
    if (z.vex.ueberhitzt || z.vex.schildAktiv || z.vex.napalmAktiv || z.vex.fackelAktiv || z.vex.landungAktiv ||
        z.vex.warnLaserAktiv) {
        bild.effekte.erzwingeLichter = true;
    }

    // Maximal 4 Lichtplätze für VEX beanspruchen, damit im Stromausfall noch Platz für Notlichtdrohnen bleibt.
    int vexLichter = 0;
    auto fuegeLichtHinzu = [&](Vec3 ort, float r, float g, float b, float radius) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER || vexLichter >= 4) return;
        PunktLicht l;
        l.ort = ort;
        l.farbe[0] = r;
        l.farbe[1] = g;
        l.farbe[2] = b;
        l.radius = radius;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        ++vexLichter;
    };

    // 1. VEX-Hauptlicht: Overdrive (kräftiges Rot), Schild (helles Cyan), Landung/Sprung (Feuer-Orange) oder Phase-1-Visier
    if (vexSoldat) {
        const float vSkala = std::clamp(std::max(1.0f, vexSoldat->figur.fuelle), 1.0f, VEX_SKALA_MAX);
        const Vec3 brustOrt = vexSoldat->figur.pos + Vec3{0.0f, 1.38f * vSkala, 0.0f};
        if (z.vex.landungAktiv || z.vex.sprungAktiv) {
            const float flack = 0.85f + 0.15f * std::sin(t * 28.0f);
            fuegeLichtHinzu(vexSoldat->figur.pos + Vec3{0.0f, 0.65f * vSkala, 0.0f}, 6.4f * flack, 2.6f * flack,
                            0.55f * flack, 14.0f + 4.0f * vSkala);
        } else if (z.vex.schildAktiv) {
            const float puls = 0.80f + 0.20f * std::sin(t * 7.0f);
            fuegeLichtHinzu(brustOrt, 0.55f * puls, 3.8f * puls, 5.2f * puls, 11.0f + 3.6f * vSkala);
        } else if (z.vex.ueberhitzt || z.vex.phase >= 3) {
            const float puls = 0.78f + 0.22f * std::sin(t * 14.0f);
            fuegeLichtHinzu(brustOrt, 5.8f * puls, 0.58f * puls, 0.18f * puls, 12.0f + 3.8f * vSkala);
        } else if (z.vex.phase == 2) {
            const float puls = 0.82f + 0.18f * std::sin(t * 6.0f);
            fuegeLichtHinzu(brustOrt, 0.80f * puls, 2.4f * puls, 3.2f * puls, 8.0f + 2.4f * vSkala);
        } else {
            fuegeLichtHinzu(vexSoldat->figur.pos + Vec3{0.0f, 1.85f * vSkala, 0.0f}, 2.5f, 0.88f, 0.24f,
                            6.5f + 2.0f * vSkala);
        }
    }

    // 2. Brennende Napalm-Feuerlinie: 2 flackernde orange-rote Feuerlichter entlang der Linie
    if (z.vex.napalmAktiv) {
        const float ausblend = std::clamp(z.vex.napalmRest / 1.0f, 0.30f, 1.0f);
        for (int k = 0; k < 2; ++k) {
            const float u = (k == 0) ? 0.30f : 0.72f;
            const float flack = 0.84f + 0.16f * std::sin(t * 18.0f + static_cast<float>(k) * 2.5f);
            const Vec3 p = mische(z.vex.napalmStart, z.vex.napalmEnde, u) + Vec3{0.0f, 0.95f, 0.0f};
            fuegeLichtHinzu(p, 4.4f * ausblend * flack, 1.55f * ausblend * flack, 0.25f * ausblend * flack, 13.0f);
        }
    }

    // 3. Rote Verstärkungs-Fackel: intensives rotes Signallicht
    if (z.vex.fackelAktiv) {
        const float flack = 0.76f + 0.24f * std::sin(t * 22.0f);
        fuegeLichtHinzu(z.vex.fackelOrt + Vec3{0.0f, 0.85f, 0.0f}, 4.8f * flack, 0.38f * flack, 0.20f * flack, 14.0f);
    }

    // 4. Durchschuss-Warnlaser: rotes Punktlicht am Zielpunkt / Emitter
    if (z.vex.warnLaserAktiv) {
        const float puls = 0.75f + 0.25f * std::sin(t * 24.0f);
        const Vec3 mitte = (z.vex.warnLaserVon + z.vex.warnLaserNach) * 0.5f;
        fuegeLichtHinzu(mitte, 3.6f * puls, 0.32f * puls, 0.14f * puls, 10.0f);
    }
}

} // namespace milly
