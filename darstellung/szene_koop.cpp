// Track C (Koop & Ping): 3D-Ping-Markierungen und Pistole am Boden (Downed / Last Stand).
#include "darstellung/szene_extras.h"

#include "darstellung/waffenmodell.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace milly {

namespace {

unsigned int pingFarbeHex(PingArt art) {
    switch (art) {
    case PingArt::Gegner: return 0xFF3630;
    case PingArt::Fass: return 0xFF8A22;
    case PingArt::Kiste: return 0x3CE078;
    case PingArt::Beute: return 0xFFD24A;
    case PingArt::Ort: return 0x4CE4FF;
    }
    return 0x4CE4FF;
}

Mat4 ladeInstanzMat(const Instanz& inst) {
    Mat4 m;
    std::memcpy(m.m, inst.lage, sizeof(m.m));
    return m;
}

void schreibeInstanzMat(Instanz& inst, const Mat4& m) {
    std::memcpy(inst.lage, m.m, sizeof(m.m));
}

} // namespace

void ergaenzeSzeneKoop(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                       Szenenbild& bild, std::vector<Instanz>& ohneSchatten, int verdeckterMitspielerPlatz) {
    const float t = static_cast<float>(spielzeit);

    // 1. 3D-Ping-Markierungen (leuchtender Pin + pulsierender Basisring + rotierender Diamant, ohne Schatten).
    for (const WeltPing& ping : z.pings) {
        const unsigned int farbe = pingFarbeHex(ping.art);
        const float ein = sanft(ping.alter / 0.14f);
        const float aus = sanft((ping.dauer - ping.alter) / 0.55f);
        const float entf = laenge(ping.ort - kamera.auge);
        const float s = std::clamp(0.75f + entf * 0.018f, 0.75f, 2.25f) * ein * aus;
        if (s <= 0.02f) continue;

        const float puls = 0.88f + 0.16f * std::sin(t * 7.0f + static_cast<float>(ping.spieler) * 1.1f);
        const float hub = 0.10f * std::sin(t * 4.4f);

        // Schlanker senkrechter Licht-Pin
        const float pinHoehe = (ping.art == PingArt::Gegner ? 0.95f : 1.35f) * s;
        ohneSchatten.push_back(macheInstanz(
            verschiebung(ping.ort + Vec3{0.0f, 0.5f * pinHoehe, 0.0f}) * skalierung({0.032f * s, pinHoehe, 0.032f * s}),
            farbe, InstanzArt::Leuchtend, Form::Zylinder));

        // Schwebender, rotierender Diamant / Raute über dem Pin
        const float diamantGroesse = 0.21f * s * puls;
        ohneSchatten.push_back(macheInstanz(
            verschiebung(ping.ort + Vec3{0.0f, pinHoehe + (0.24f + hub) * s, 0.0f}) * drehungY(t * 2.5f) *
                drehungZ(0.7854f) * drehungX(0.6155f) * skalierung({diamantGroesse, diamantGroesse, diamantGroesse}),
            farbe, InstanzArt::Leuchtend, Form::Fase));

        // Taktischer Basis-Ring (Mittelscheibe + 4 pulsierende Ring-Segmente)
        const float ringRadius = (0.26f + 0.15f * (0.5f + 0.5f * std::sin(t * 5.2f))) * s;
        ohneSchatten.push_back(macheInstanz(
            verschiebung(ping.ort + Vec3{0.0f, 0.035f, 0.0f}) * skalierung({0.20f * s, 0.030f, 0.20f * s}),
            farbe, InstanzArt::Leuchtend, Form::Zylinder));
        for (int seg = 0; seg < 4; ++seg) {
            const float w = t * 1.6f + static_cast<float>(seg) * (0.5f * PI);
            const Vec3 pos = ping.ort + Vec3{std::sin(w) * ringRadius, 0.055f, std::cos(w) * ringRadius};
            ohneSchatten.push_back(macheInstanz(
                verschiebung(pos) * drehungY(w) * skalierung({0.22f * s, 0.032f, 0.042f * s}),
                farbe, InstanzArt::Leuchtend, Form::Fase));
        }
    }

    // 2. 3.-Person-Pistole für am Boden liegende Koop-Mitspieler (gecacht je Waffenklasse).
    const Werte* werte = welt.werte();
    if (!werte) return;
    struct PistolenCache {
        bool gebaut = false;
        std::uint64_t werteSumme = 0;
        WaffenModell modell;
    };
    static PistolenCache pistolenCache[WAFFEN_ANZAHL];
    const std::uint64_t werteSumme = werte->pruefsumme;
    for (const MitspielerZustand& m : z.mitspieler) {
        if (!m.aktiv || m.ausgeblutet || m.tot || !m.amBodenLiegt) continue;
        if (m.platz == verdeckterMitspielerPlatz) continue;
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(m.aktiveWaffeKlasse);
        if (!istPistole(klasse)) continue;

        const int idx = std::clamp(static_cast<int>(klasse), 0, WAFFEN_ANZAHL - 1);
        PistolenCache& eintrag = pistolenCache[idx];
        if (!eintrag.gebaut || eintrag.werteSumme != werteSumme) {
            WaffenHaltung haltung;
            haltung.haende = false;
            baueWaffenModell(teileVon(*werte, Bau{}, klasse), haltung, eintrag.modell, klasse);
            eintrag.gebaut = true;
            eintrag.werteSumme = werteSumme;
        }
        const WaffenModell& modell = eintrag.modell;

        // Gekippte Last-Stand-Haltung direkt vor der Brust/Hand des am Boden liegenden Mitspielers.
        const Mat4 rahmen = verschiebung(m.ort + Vec3{0.0f, 0.64f, 0.0f}) * drehungY(m.gier) * drehungX(-m.neigung) *
                            verschiebung({-0.14f, -0.02f, 0.38f}) * drehungZ(0.20f) * skalierung({1.15f, 1.15f, 1.15f});
        for (const WaffenQuader& q : modell.quader) {
            bild.welt.push_back(macheInstanz(rahmen * q.lage, q.farbe, q.art, q.form));
        }
        if (m.muendungsfeuer > 0.05f) {
            const float f = std::clamp(m.muendungsfeuer, 0.0f, 1.0f);
            ohneSchatten.push_back(macheInstanz(
                rahmen * verschiebung(modell.muendung + Vec3{0.0f, 0.0f, 0.06f}) *
                    skalierung({0.11f * f, 0.11f * f, 0.18f * f}),
                0xFFD884, InstanzArt::Leuchtend));
        }
    }
}

void passeWaffeAmBodenAn(const SpielZustand& z, const KameraDaten& kamera, Szenenbild& bild) {
    if (bild.nah.empty()) return;
    const Mat4 cam = kameraLage(kamera);
    Mat4 invCam;
    if (!kehreUm(cam, &invCam)) return;

    // Dramatischer Last-Stand-Kippwinkel (passt zur gekippten Boden-Kamera mit rolle += 0.18),
    // beim Zielen übers Visier (ADS) sanft geradegerichtet.
    const float ads = sanft(z.spieler.zielAnteil);
    const float kippen = mische(0.24f, 0.05f, ads);
    const float nicken = mische(0.05f, 0.0f, ads);
    const Vec3 versatz{mische(-0.035f, 0.0f, ads), mische(-0.032f, 0.0f, ads), mische(-0.022f, 0.0f, ads)};

    const Mat4 deltaLokal = verschiebung(versatz) * drehungZ(kippen) * drehungX(nicken);
    const Mat4 deltaWelt = cam * deltaLokal * invCam;

    for (Instanz& inst : bild.nah) {
        schreibeInstanzMat(inst, deltaWelt * ladeInstanzMat(inst));
    }

    Mat4 invDeltaWelt;
    if (bild.effekte.waffenMusterNah && kehreUm(deltaWelt, &invDeltaWelt)) {
        bild.effekte.waffenInversNah = bild.effekte.waffenInversNah * invDeltaWelt;
    }
}

} // namespace milly
