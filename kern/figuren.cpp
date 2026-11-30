#include "kern/figuren.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

// Maße der Figur in Metern.
constexpr float HUEFT_HOEHE = 0.92f;
constexpr float OBERSCHENKEL = 0.42f;
constexpr float UNTERSCHENKEL = 0.42f;
constexpr float BEIN_ABSTAND = 0.095f;
constexpr float SCHULTER_ABSTAND = 0.25f;
constexpr float SCHULTER_HOEHE = 0.40f; // über dem unteren Rand des Oberkörpers
constexpr float OBERARM = 0.30f;

// Laufbewegung.
constexpr float BEIN_SCHWUNG = 0.45f; // wie weit die Oberschenkel ausschwingen
constexpr float KNIE_GRUND = 0.10f;
constexpr float KNIE_BEUGUNG = 0.85f;

// Ein Quader, der von einem Gelenk nach unten hängt.
Mat4 haengenderQuader(const Mat4& gelenk, float laengeY, float breiteX, float tiefeZ) {
    return gelenk * verschiebung({0.0f, -laengeY * 0.5f, 0.0f}) * skalierung({breiteX, laengeY, tiefeZ});
}

struct BeinTeile {
    Mat4 oberschenkel, unterschenkel, fuss;
};

// Maß eines Teils je nach Statur: normal bei fuelle 0, dick bei fuelle 1 (Juggernaut). Bei fuelle 0 kommt
// genau der alte Wert heraus (alle bisherigen Figuren bleiben, wie sie waren).
float mass(float fuelle, float normal, float dick) {
    return fuelle > 0.0f ? normal + (dick - normal) * fuelle : normal;
}

// Die drei Teile eines Beins an ihren Gelenken, mit den Maßen der Statur.
BeinTeile beinTeile(const Mat4& hueftGelenk, const Mat4& knieGelenk, const Mat4& knoechel, float fuelle,
                    float breitFaktor = 1.0f, float tiefFaktor = 1.0f) {
    const float oberschenkelL = mass(fuelle, OBERSCHENKEL, 0.48f);
    const float unterschenkelL = mass(fuelle, UNTERSCHENKEL, 0.48f);
    BeinTeile bein;
    bein.oberschenkel = haengenderQuader(hueftGelenk, oberschenkelL + 0.02f, mass(fuelle, 0.15f, 0.25f) * breitFaktor,
                                         mass(fuelle, 0.16f, 0.26f) * tiefFaktor);
    bein.unterschenkel = haengenderQuader(knieGelenk, unterschenkelL + 0.02f, mass(fuelle, 0.125f, 0.205f) * breitFaktor,
                                          mass(fuelle, 0.135f, 0.21f) * tiefFaktor);
    bein.fuss = knoechel * verschiebung({0.0f, mass(fuelle, -0.035f, -0.045f), mass(fuelle, 0.06f, 0.075f)}) *
                skalierung({mass(fuelle, 0.125f, 0.185f) * breitFaktor, mass(fuelle, 0.09f, 0.13f),
                            mass(fuelle, 0.27f, 0.34f) * tiefFaktor});
    return bein;
}

// Abstand der Beine von der Mitte: Der Juggernaut steht breiter und imposanter.
float beinAbstand(float fuelle) {
    return mass(fuelle, BEIN_ABSTAND, 0.145f);
}

// Beugung der Beine in der Hocke (Bogenmaß): Oberschenkel nach vorn, Knie nach hinten.
constexpr float HOCKE_OBERSCHENKEL = 1.1f;
constexpr float HOCKE_KNIE = 1.9f;
constexpr float KNOECHEL_HOEHE = 0.08f;

// seite: +1 = links (+X), -1 = rechts. phase: Laufphase dieses Beins.
BeinTeile berechneBein(const Mat4& becken, float seite, float phase, float schrittWeite, float ducken, float fuelle,
                       float klettern = 0.0f, float breitFaktor = 1.0f, float tiefFaktor = 1.0f) {
    // Positiver Schwung = Bein nach vorn. Eine Drehung um +X bewegt ein
    // herabhängendes Teil nach hinten, deshalb das Minus.
    const float laufAnteil = 1.0f - klettern;
    const float schwung = BEIN_SCHWUNG * std::sin(phase) * schrittWeite * laufAnteil;
    // Das Knie beugt sich, während das Bein nach vorn schwingt.
    const float knie = KNIE_GRUND + KNIE_BEUGUNG * std::max(0.0f, std::cos(phase + 0.3f)) * schrittWeite * laufAnteil;

    // Beim Klettern zieht die Figur abwechselnd die Knie hoch an (Tritt suchen / Hochdrücken).
    const float klHoch = std::max(0.0f, std::sin(phase));
    const float kletterO = (0.48f + 0.88f * klHoch) * klettern;
    const float kletterK = (0.72f + 1.15f * klHoch) * klettern;

    const float oberschenkelL = mass(fuelle, OBERSCHENKEL, 0.48f);
    const float unterschenkelL = mass(fuelle, UNTERSCHENKEL, 0.48f);
    const float hockeO = HOCKE_OBERSCHENKEL * ducken * laufAnteil, hockeK = HOCKE_KNIE * ducken * laufAnteil;
    const float gesamtO = schwung + hockeO + kletterO;
    const float gesamtK = knie + hockeK + kletterK;
    const Mat4 hueftGelenk =
        becken * verschiebung({seite * beinAbstand(fuelle) * breitFaktor, 0.0f, 0.0f}) *
        drehungZ(seite * 0.10f * klettern) * drehungX(-gesamtO);
    const Mat4 knieGelenk = hueftGelenk * verschiebung({0.0f, -oberschenkelL, 0.0f}) * drehungX(gesamtK);
    // Der Fuß gleicht die Beindrehung größtenteils aus und bleibt etwa waagerecht.
    const Mat4 knoechel =
        knieGelenk * verschiebung({0.0f, -unterschenkelL, 0.0f}) *
        drehungX(-(knie - schwung) * 0.8f - (hockeK - hockeO) - (kletterK - kletterO) * 0.65f);
    return beinTeile(hueftGelenk, knieGelenk, knoechel, fuelle, breitFaktor, tiefFaktor);
}

struct RumpfRahmen {
    Mat4 becken;
    Mat4 rumpf;
    float fuelle = 0.0f;
    float skala = 1.0f;
};

RumpfRahmen berechneRumpfRahmen(const Figur& figur) {
    const float p = figur.laufPhase;
    const float weite = std::clamp(figur.schrittWeite, 0.0f, 1.0f);
    const float zucken = std::clamp(figur.zucken, 0.0f, 1.0f);
    const float ducken = std::clamp(figur.ducken, 0.0f, 1.0f);
    const float fuelle = std::clamp(figur.fuelle, 0.0f, 1.0f);
    const float skala = figur.fuelle > 1.0f ? std::clamp(figur.fuelle, 1.0f, VEX_SKALA_MAX) : 1.0f;
    const float klettern = std::clamp(figur.klettern, 0.0f, 1.0f);
    const float laufAnteil = 1.0f - klettern;

    // Der Körper sinkt leicht ab, wenn beide Beine weit ausgestellt sind.
    const float wippen = -0.045f * std::sin(p) * std::sin(p) * weite * laufAnteil - 0.08f * klettern;
    // In der Hocke steht das Becken so hoch, wie die gebeugten Beine reichen.
    // Der Juggernaut (fuelle 1) ist deutlich größer (~2,07 m statt ~1,82 m); Kommandant VEX (~5,48 m Gigant) skaliert ab Wurzel.
    const float oberschenkelL = mass(fuelle, OBERSCHENKEL, 0.48f);
    const float unterschenkelL = mass(fuelle, UNTERSCHENKEL, 0.48f);
    const float knoechelH = mass(fuelle, KNOECHEL_HOEHE, 0.095f);
    const float hockeO = HOCKE_OBERSCHENKEL * ducken * laufAnteil, hockeK = HOCKE_KNIE * ducken * laufAnteil;
    const float hueftHoehe =
        knoechelH + oberschenkelL * std::cos(hockeO) + unterschenkelL * std::cos(hockeO - hockeK);
    const Mat4 wurzel = verschiebung({figur.pos.x, figur.pos.y + wippen * skala, figur.pos.z}) *
                        drehungY(figur.richtung) * skalierung({skala, skala, skala});
    const Mat4 becken = wurzel * verschiebung({0.0f, hueftHoehe, 0.0f});
    const Mat4 rumpf = becken * verschiebung({0.0f, mass(fuelle, 0.15f, 0.17f), 0.0f}) *
                       drehungX(0.07f + 0.25f * ducken * laufAnteil + 0.24f * klettern - 0.30f * zucken) *
                       drehungY((0.10f * weite * laufAnteil + 0.12f * klettern) * std::sin(p)) *
                       drehungZ(0.10f * zucken + 0.05f * std::sin(p) * klettern);
    return {becken, rumpf, fuelle, skala};
}

} // namespace

FigurPose berechnePose(const Figur& figur) {
    const float p = figur.laufPhase;
    const float weite = std::clamp(figur.schrittWeite, 0.0f, 1.0f);
    const float anschlag = std::clamp(figur.anschlag, 0.0f, 1.0f);
    const float zucken = std::clamp(figur.zucken, 0.0f, 1.0f);
    const float ducken = std::clamp(figur.ducken, 0.0f, 1.0f);
    const float klettern = std::clamp(figur.klettern, 0.0f, 1.0f);
    const float laufAnteil = 1.0f - klettern;
    const RumpfRahmen rr = berechneRumpfRahmen(figur);
    const float fuelle = rr.fuelle;
    const float bF = rr.skala > 1.0f ? VEX_BREIT_FAKTOR : 1.0f;
    const float tF = rr.skala > 1.0f ? VEX_TIEFE_FAKTOR : 1.0f;
    const float aF = rr.skala > 1.0f ? 1.15f : 1.0f;
    const Mat4& becken = rr.becken;
    const Mat4& rumpf = rr.rumpf;
    const Mat4 kopfGelenk = rumpf * verschiebung({0.0f, mass(fuelle, 0.47f, 0.55f), 0.0f}) *
                            drehungX(-0.07f - 0.34f * klettern + 0.20f * zucken);

    // Arme halten die Waffe vor dem Körper; beim Klettern greifen sie abwechselnd weit nach oben vorn.
    const float armWippen = 0.04f * std::sin(2.0f * p) * weite * laufAnteil;
    const float schulterAbstand = mass(fuelle, SCHULTER_ABSTAND, 0.39f) * bF; // massiver breiter Oberkörper
    const float schulterHoehe = mass(fuelle, SCHULTER_HOEHE, 0.47f);
    const float oberarmL = mass(fuelle, OBERARM, 0.34f);
    const float unterarmL = mass(fuelle, 0.30f, 0.34f);
    const float greifR = std::sin(p), greifL = -greifR;
    const float schulterRX = mische(-0.70f - 0.45f * anschlag + armWippen, -2.45f + 0.32f * greifR, klettern);
    const float ellbogenRX = mische(-1.05f - 0.25f * anschlag, -0.45f - 0.30f * std::max(0.0f, -greifR), klettern);
    const float schulterLX = mische(-1.05f - 0.35f * anschlag + armWippen, -2.45f + 0.32f * greifL, klettern);
    const float ellbogenLX = mische(-0.55f, -0.45f - 0.30f * std::max(0.0f, -greifL), klettern);
    const Mat4 schulterRechts =
        rumpf * verschiebung({-schulterAbstand, schulterHoehe, 0.0f}) * drehungZ(mische(0.22f, 0.26f, klettern)) *
        drehungX(schulterRX);
    const Mat4 ellbogenRechts = schulterRechts * verschiebung({0.0f, -oberarmL, 0.0f}) * drehungX(ellbogenRX);
    const Mat4 schulterLinks =
        rumpf * verschiebung({schulterAbstand, schulterHoehe, 0.0f}) * drehungZ(mische(-0.40f, -0.26f, klettern)) *
        drehungX(schulterLX);
    const Mat4 ellbogenLinks = schulterLinks * verschiebung({0.0f, -oberarmL, 0.0f}) * drehungX(ellbogenLX);

    const BeinTeile beinLinks = berechneBein(becken, +1.0f, p, weite, ducken, fuelle, klettern, bF, tF);
    const BeinTeile beinRechts = berechneBein(becken, -1.0f, p + PI, weite, ducken, fuelle, klettern, bF, tF);

    FigurPose pose;
    int i = 0;
    auto teil = [&](TeilArt art, const Mat4& welt) { pose[static_cast<std::size_t>(i++)] = FigurTeil{art, welt}; };

    teil(TeilArt::Kopf, kopfGelenk * verschiebung({0.0f, mass(fuelle, 0.11f, 0.12f), 0.0f}) *
                            skalierung({mass(fuelle, 0.20f, 0.22f), mass(fuelle, 0.22f, 0.24f), mass(fuelle, 0.21f, 0.23f)}));
    // Der Helm sitzt normal als flache Kappe auf dem Kopf. Der Helm des Juggernauts (fuelle 1) ist ein
    // schwerer geschlossener Vollhelm um den ganzen Kopf: Solange er sitzt, trifft jeder Kopfschuss zuerst ihn.
    teil(TeilArt::Helm, kopfGelenk * verschiebung({0.0f, mass(fuelle, 0.195f, 0.115f), mass(fuelle, -0.005f, 0.0f)}) *
                            skalierung({mass(fuelle, 0.24f, 0.35f), mass(fuelle, 0.11f, 0.35f), mass(fuelle, 0.25f, 0.35f)}));
    teil(TeilArt::Brust, rumpf * verschiebung({0.0f, mass(fuelle, 0.23f, 0.27f), 0.0f}) *
                             skalierung({mass(fuelle, 0.40f, 0.62f) * bF, mass(fuelle, 0.48f, 0.58f),
                                         mass(fuelle, 0.23f, 0.42f) * tF}));
    teil(TeilArt::Huefte, becken * verschiebung({0.0f, mass(fuelle, 0.07f, 0.055f), 0.0f}) *
                              skalierung({mass(fuelle, 0.34f, 0.52f) * bF, mass(fuelle, 0.22f, 0.31f),
                                          mass(fuelle, 0.20f, 0.36f) * tF}));
    const float oberarmBreit = mass(fuelle, 0.11f, 0.20f) * aF, oberarmTief = mass(fuelle, 0.12f, 0.21f) * aF;
    const float unterarmBreit = mass(fuelle, 0.095f, 0.155f) * aF, unterarmTief = mass(fuelle, 0.10f, 0.16f) * aF;
    teil(TeilArt::OberarmLinks, haengenderQuader(schulterLinks, oberarmL + 0.02f, oberarmBreit, oberarmTief));
    teil(TeilArt::UnterarmLinks, haengenderQuader(ellbogenLinks, unterarmL, unterarmBreit, unterarmTief));
    teil(TeilArt::OberarmRechts, haengenderQuader(schulterRechts, oberarmL + 0.02f, oberarmBreit, oberarmTief));
    teil(TeilArt::UnterarmRechts, haengenderQuader(ellbogenRechts, unterarmL, unterarmBreit, unterarmTief));
    teil(TeilArt::OberschenkelLinks, beinLinks.oberschenkel);
    teil(TeilArt::UnterschenkelLinks, beinLinks.unterschenkel);
    teil(TeilArt::FussLinks, beinLinks.fuss);
    teil(TeilArt::OberschenkelRechts, beinRechts.oberschenkel);
    teil(TeilArt::UnterschenkelRechts, beinRechts.unterschenkel);
    teil(TeilArt::FussRechts, beinRechts.fuss);
    teil(TeilArt::Waffe,
         rumpf * verschiebung({mass(fuelle, -0.09f, -0.18f) * bF,
                               mass(fuelle, 0.21f, 0.10f) + mass(fuelle, 0.17f, 0.06f) * anschlag,
                               mass(fuelle, 0.40f, 0.56f) + 0.04f * anschlag + (rr.skala > 1.0f ? 0.04f : 0.0f)}) *
             skalierung({mass(fuelle, 0.055f, 0.16f), mass(fuelle, 0.13f, 0.20f), mass(fuelle, 0.80f, 1.18f)}));
    return pose;
}

namespace {

// Wie weit ein Bein beim Seitwärtsgehen zur Seite ausschwingt (Bogenmaß).
constexpr float SEIT_SCHWUNG = 0.125f;

// Wie berechneBein, aber mit Laufrichtung (vor, seit). Siehe setzeLaufBeine.
BeinTeile berechneLaufBein(const Mat4& becken, float seite, float phase, float schrittWeite, float ducken, float vor,
                           float seit, float fuelle, float breitFaktor = 1.0f, float tiefFaktor = 1.0f) {
    const float s = std::sin(phase);
    // Rückwärts sind die Schritte etwas kürzer.
    const float schwungVor = BEIN_SCHWUNG * s * schrittWeite * vor * (vor < 0.0f ? 0.8f : 1.0f);
    // Seitwärts: Das Bein in Laufrichtung tritt nach außen, das andere zieht nach. Die Beine kreuzen sich nie.
    // Eine Drehung um +Z bewegt ein herabhängendes Teil nach +X (links).
    const float zurSeite = SEIT_SCHWUNG * schrittWeite * (seit * s + seite * std::fabs(seit));
    // Das Knie beugt sich, während das Bein in Laufrichtung schwingt. Rückwärts und seitwärts hebt der Fuß
    // weniger weit nach hinten ab; dafür hebt sich seitwärts der Oberschenkel etwas.
    const float gerade = std::clamp(vor, 0.0f, 1.0f);
    const float beugen = std::max(0.0f, std::cos(phase + 0.3f)) * schrittWeite;
    const float knie = KNIE_GRUND + KNIE_BEUGUNG * beugen * (0.55f + 0.45f * gerade);
    const float heben = 0.30f * beugen * (1.0f - gerade);
    const float schwung = schwungVor + heben;

    const float oberschenkelL = mass(fuelle, OBERSCHENKEL, 0.48f);
    const float unterschenkelL = mass(fuelle, UNTERSCHENKEL, 0.48f);
    const float hockeO = HOCKE_OBERSCHENKEL * ducken, hockeK = HOCKE_KNIE * ducken;
    const Mat4 hueftGelenk = becken * verschiebung({seite * beinAbstand(fuelle) * breitFaktor, 0.0f, 0.0f}) *
                             drehungZ(zurSeite) * drehungX(-(schwung + hockeO));
    const Mat4 knieGelenk = hueftGelenk * verschiebung({0.0f, -oberschenkelL, 0.0f}) * drehungX(knie + hockeK);
    // Der Fuß bleibt etwa waagerecht (gleicht Beindrehung und Seitenschwung aus).
    const Mat4 knoechel = knieGelenk * verschiebung({0.0f, -unterschenkelL, 0.0f}) *
                          drehungX(-(knie - schwung) * 0.8f - (hockeK - hockeO)) * drehungZ(-zurSeite);
    return beinTeile(hueftGelenk, knieGelenk, knoechel, fuelle, breitFaktor, tiefFaktor);
}

} // namespace

void setzeLaufBeine(FigurPose& pose, const Figur& figur, float vor, float seit) {
    // Das Becken genau wie in berechnePose.
    const float p = figur.laufPhase;
    const float weite = std::clamp(figur.schrittWeite, 0.0f, 1.0f);
    const float ducken = std::clamp(figur.ducken, 0.0f, 1.0f);
    const float fuelle = std::clamp(figur.fuelle, 0.0f, 1.0f);
    const float skala = figur.fuelle > 1.0f ? std::clamp(figur.fuelle, 1.0f, VEX_SKALA_MAX) : 1.0f;
    const float bF = skala > 1.0f ? VEX_BREIT_FAKTOR : 1.0f;
    const float tF = skala > 1.0f ? VEX_TIEFE_FAKTOR : 1.0f;
    const float wippen = -0.045f * std::sin(p) * std::sin(p) * weite;
    const float oberschenkelL = mass(fuelle, OBERSCHENKEL, 0.48f);
    const float unterschenkelL = mass(fuelle, UNTERSCHENKEL, 0.48f);
    const float knoechelH = mass(fuelle, KNOECHEL_HOEHE, 0.095f);
    const float hockeO = HOCKE_OBERSCHENKEL * ducken, hockeK = HOCKE_KNIE * ducken;
    const float hueftHoehe =
        knoechelH + oberschenkelL * std::cos(hockeO) + unterschenkelL * std::cos(hockeO - hockeK);
    const Mat4 becken = verschiebung({figur.pos.x, figur.pos.y + wippen * skala, figur.pos.z}) *
                        drehungY(figur.richtung) * skalierung({skala, skala, skala}) *
                        verschiebung({0.0f, hueftHoehe, 0.0f});

    const BeinTeile links = berechneLaufBein(becken, +1.0f, p, weite, ducken, vor, seit, fuelle, bF, tF);
    const BeinTeile rechts = berechneLaufBein(becken, -1.0f, p + PI, weite, ducken, vor, seit, fuelle, bF, tF);
    auto setze = [&](TeilArt art, const Mat4& welt) { pose[static_cast<std::size_t>(art)].welt = welt; };
    setze(TeilArt::OberschenkelLinks, links.oberschenkel);
    setze(TeilArt::UnterschenkelLinks, links.unterschenkel);
    setze(TeilArt::FussLinks, links.fuss);
    setze(TeilArt::OberschenkelRechts, rechts.oberschenkel);
    setze(TeilArt::UnterschenkelRechts, rechts.unterschenkel);
    setze(TeilArt::FussRechts, rechts.fuss);
}

Figur mische(const Figur& a, const Figur& b, float t) {
    Figur f;
    f.pos = mische(a.pos, b.pos, t);
    f.richtung = a.richtung + winkelUnterschied(a.richtung, b.richtung) * t;
    f.laufPhase = mische(a.laufPhase, b.laufPhase, t);
    f.schrittWeite = mische(a.schrittWeite, b.schrittWeite, t);
    f.anschlag = mische(a.anschlag, b.anschlag, t);
    f.zucken = mische(a.zucken, b.zucken, t);
    f.ducken = mische(a.ducken, b.ducken, t);
    f.fuelle = b.fuelle; // die Statur ändert sich nicht
    f.klettern = mische(a.klettern, b.klettern, t);
    return f;
}

SchildGeometrie berechneSchild(const Figur& figur, float offen) {
    const float p = figur.laufPhase;
    const float weite = std::clamp(figur.schrittWeite, 0.0f, 1.0f);
    const float ducken = std::clamp(figur.ducken, 0.0f, 1.0f);
    const float o = std::clamp(offen, 0.0f, 1.0f);
    const float wippen = -0.045f * std::sin(p) * std::sin(p) * weite;
    const float hockeO = HOCKE_OBERSCHENKEL * ducken, hockeK = HOCKE_KNIE * ducken;
    const float hueftHoehe =
        KNOECHEL_HOEHE + OBERSCHENKEL * std::cos(hockeO) + UNTERSCHENKEL * std::cos(hockeO - hockeK);
    const float duckAbsenkung = HUEFT_HOEHE - hueftHoehe;

    // Grundrahmen: 0,39 m vor dem Körper, Mitte auf y = 1,13 m (reicht von 0,46 m bis 1,80 m -> Füße/Schienbeine frei).
    // Beim Taumeln/Blenden (offen -> 1) schwingt der Schild um die linke Seite (+X) weit auf und gibt Brust und Kopf frei.
    const Mat4 wurzel =
        verschiebung({figur.pos.x, figur.pos.y + wippen - duckAbsenkung, figur.pos.z}) * drehungY(figur.richtung);
    const Mat4 schwenk = verschiebung({0.32f, 1.13f, 0.16f}) * drehungY(1.18f * o) * drehungZ(-0.16f * o) *
                         drehungX(0.08f * o) * verschiebung({-0.32f + 0.06f * o, -0.04f * o, 0.23f - 0.05f * o});
    const Mat4 rahmen = wurzel * schwenk;

    // Außenmaße: Breite 0,62 m (x in [-0,31; +0,31]), Höhe 1,34 m (y in [-0,67; +0,67]), Dicke 0,055 m.
    // Sichtfenster-Ausschnitt: x in [-0,14; +0,14] (Breite 0,28 m), y in [+0,37; +0,59] (Welt y 1,50..1,72 m, direkt vor dem Kopf).
    constexpr float DICKE = 0.055f;
    SchildGeometrie sg;
    sg.rahmen = rahmen;
    sg.platteUnten = rahmen * verschiebung({0.0f, -0.15f, 0.0f}) * skalierung({0.62f, 1.04f, DICKE});
    sg.platteOben = rahmen * verschiebung({0.0f, 0.63f, 0.0f}) * skalierung({0.62f, 0.08f, DICKE});
    sg.platteLinks = rahmen * verschiebung({0.225f, 0.48f, 0.0f}) * skalierung({0.17f, 0.22f, DICKE});
    sg.platteRechts = rahmen * verschiebung({-0.225f, 0.48f, 0.0f}) * skalierung({0.17f, 0.22f, DICKE});
    sg.fenster = rahmen * verschiebung({0.0f, 0.48f, 0.0f}) * skalierung({0.28f, 0.22f, 0.030f});
    return sg;
}

PyroTankGeometrie berechnePyroTank(const Figur& figur) {
    const RumpfRahmen rr = berechneRumpfRahmen(figur);

    // Großer orange-roter Drucktank direkt auf dem Rücken des Pyromanen (bündig hinter der Brust, nach hinten gut treffbar).
    PyroTankGeometrie tg;
    tg.rahmen = rr.rumpf * verschiebung({0.0f, 0.26f, -0.30f});
    tg.quader = tg.rahmen * skalierung({0.40f, 0.58f, 0.26f});
    tg.mitte = transformierePunkt(tg.rahmen, {0.0f, 0.0f, 0.0f});
    return tg;
}

DrohneGeometrie berechneTechnikerDrohne(const Figur& figur) {
    const float p = figur.laufPhase;
    const float weite = std::clamp(figur.schrittWeite, 0.0f, 1.0f);
    const float ducken = std::clamp(figur.ducken, 0.0f, 1.0f);
    const float wippen = -0.045f * std::sin(p) * std::sin(p) * weite;
    const float hockeO = HOCKE_OBERSCHENKEL * ducken, hockeK = HOCKE_KNIE * ducken;
    const float hueftHoehe =
        KNOECHEL_HOEHE + OBERSCHENKEL * std::cos(hockeO) + UNTERSCHENKEL * std::cos(hockeO - hockeK);
    const float schweben = 0.05f * std::sin(p * 1.5f);

    // Schwebt über der rechten Schulter (-X) bei ca. 1,94 m Höhe: klar sichtbar & sauber getrennt von Kopf/Rumpf.
    const Mat4 wurzel = verschiebung({figur.pos.x, figur.pos.y + wippen, figur.pos.z}) * drehungY(figur.richtung);
    DrohneGeometrie dg;
    dg.rahmen = wurzel * verschiebung({-0.52f, hueftHoehe + 1.02f + schweben, 0.06f});
    dg.quader = dg.rahmen * skalierung({0.42f, 0.28f, 0.42f});
    dg.mitte = transformierePunkt(dg.rahmen, {0.0f, 0.0f, 0.0f});
    return dg;
}

namespace {

VexModulGeometrie vexModulAusRumpf(const Figur& figur, Vec3 lokalPos, Vec3 groesse) {
    const RumpfRahmen rr = berechneRumpfRahmen(figur);
    const Mat4 modWelt = rr.rumpf * verschiebung(lokalPos);
    const float inv = 1.0f / rr.skala;
    VexModulGeometrie g;
    g.rahmen = modWelt * skalierung({inv, inv, inv});
    g.quader = modWelt * skalierung(groesse);
    g.mitte = transformierePunkt(modWelt, {0.0f, 0.0f, 0.0f});
    return g;
}

} // namespace

VexModulGeometrie berechneVexRaketenwerfer(const Figur& figur) {
    return vexModulAusRumpf(figur, {-0.43f, 0.80f, -0.06f}, {0.26f, 0.23f, 0.45f});
}

VexModulGeometrie berechneVexEnergieModul(const Figur& figur, bool links) {
    // Hoch und seitlich außen auf den Schulterpylonen montiert, damit Ober-/Unterarme (auch im Anschlag 1.0)
    // sowie Helm, Brust und Raketenwerfer die Energie-Module frontal nicht verdecken oder überlappen.
    return vexModulAusRumpf(figur, {links ? 0.76f : -0.76f, 0.68f, -0.02f}, {0.20f, 0.23f, 0.25f});
}

VexModulGeometrie berechneVexPanzerung(const Figur& figur) {
    return vexModulAusRumpf(figur, {0.0f, 0.30f, 0.33f}, {0.68f, 0.46f, 0.10f});
}

} // namespace milly
