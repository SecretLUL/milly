// Track C (Mega-Update v9): Kontextsensitives Ping-System (Solo & Koop) und
// Am-Boden-Pistole (Downed Pistol / Last Stand) im Koop-Modus.
#include "core/game.h"

#include "core/figures.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr float PING_SPERRDAUER = 0.5f;
constexpr float PING_MAX_WEITE = 120.0f;
constexpr float PING_DAUER_WELT = 10.0f;
constexpr float PING_DAUER_GEGNER = 8.0f;
constexpr std::size_t MAX_AKTIVE_PINGS = static_cast<std::size_t>(MAX_KOOP_SPIELER);

// Markierungs-Offset für p_.waffeVorBoden: Werte >= 100 bedeuten „Am-Boden-Pistole ist aktiv“
// und codieren den ursprünglichen aktiven Waffenplatz als (p_.waffeVorBoden - 100).
constexpr int BODEN_WAFFE_MARKIERUNG = 100;

float strahlZuPunktAbstand(Vec3 start, Vec3 richtung, Vec3 punkt, float* entlangAus) {
    const Vec3 diff = punkt - start;
    const float entlang = skalar(diff, richtung);
    *entlangAus = entlang;
    if (entlang <= 0.0f) return 1.0e9f;
    return laenge(punkt - (start + richtung * entlang));
}

Vec3 gegnerPingOrt(const SoldatZustand& g) {
    const float vexSkala = g.typ == GegnerTyp::KommandantVex ? std::max(1.0f, g.figur.fuelle) : 1.0f;
    const float stehend = g.typ == GegnerTyp::KommandantVex ? (2.22f * vexSkala)
                          : (g.typ == GegnerTyp::Juggernaut ? 1.98f : 1.72f);
    const float geduckt = g.typ == GegnerTyp::KommandantVex ? (1.50f * vexSkala)
                          : (g.typ == GegnerTyp::Juggernaut ? 1.35f : 1.15f);
    return g.figur.pos + Vec3{0.0f, mische(stehend, geduckt, g.figur.ducken), 0.0f};
}

bool istPingbareKiste(WeltObjektArt art) {
    return art == WeltObjektArt::NachschubKiste || art == WeltObjektArt::Munitionskiste ||
           art == WeltObjektArt::Plattenkiste;
}

} // namespace

void Spiel::bedienePing(const Eingabe& e) {
    p_.pingSperre = std::max(p_.pingSperre - DT, 0.0f);
    const SpielerZustand& s = z_.spieler;
    // Pings funktionieren auch am Boden (Downed), aber nicht tot/ausgeblutet oder unter EMP-Störung.
    if (s.tot || s.ausgeblutet || s.empRest > 0.0f) return;
    if (p_.pingSperre > 0.0f || !neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_PING)) return;

    const Vec3 start = auge();
    const float gier = s.gier + s.rueckstossGier;
    const float neigung = std::clamp(s.neigung + s.rueckstossNeigung, -MAX_NEIGUNG, MAX_NEIGUNG);
    const Vec3 richtung = blickrichtung(gier, neigung);

    const StrahlTreffer wand = physik_.strahl(start, richtung, PING_MAX_WEITE);
    const float wandWeite = wand.getroffen ? wand.entfernung : PING_MAX_WEITE;

    PingArt art = PingArt::Ort;
    Vec3 ort = wand.getroffen ? (wand.ort + wand.normale * 0.06f) : (start + richtung * PING_MAX_WEITE);
    int zielIndex = -1;
    float dauer = PING_DAUER_WELT;

    // Priorität 1: Lebender Gegner (exakter Hitbox-Treffer bevorzugt, sonst enger Zielkegel mit freier Sicht).
    int besterGegner = -1;
    bool gegnerDirekt = false;
    float besteGegnerWertung = 1.0e9f;
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        const SoldatZustand& g = z_.soldaten[i];
        if (!g.lebt) continue;
        const Vec3 mitte = g.figur.pos + Vec3{0.0f, 1.05f, 0.0f};
        float entlang = 0.0f;
        const float quer = strahlZuPunktAbstand(start, richtung, mitte, &entlang);
        if (entlang < 0.25f || entlang > wandWeite + 0.65f || entlang > PING_MAX_WEITE) continue;
        const float maxQuer = 0.58f + 0.014f * entlang;
        if (quer > maxQuer && quer > 1.8f) continue;

        float direktD = -1.0f;
        const FigurPose pose = berechnePose(g.figur);
        for (const FigurTeil& teil : pose) {
            if (teil.art == TeilArt::Waffe) continue;
            const float d = strahlTrifftQuader(start, richtung, teil.welt);
            if (d >= 0.0f && d <= wandWeite + 0.45f && (direktD < 0.0f || d < direktD)) {
                direktD = d;
            }
        }
        if (direktD >= 0.0f) {
            if (!gegnerDirekt || direktD < besteGegnerWertung) {
                gegnerDirekt = true;
                besteGegnerWertung = direktD;
                besterGegner = static_cast<int>(i);
            }
        } else if (!gegnerDirekt && quer <= maxQuer) {
            // Sichtprüfung gegen Weltgeometrie, damit kein Gegner durch dicke Wände gepingt wird.
            const Vec3 kopf = gegnerPingOrt(g);
            const Vec3 zumGegner = kopf - start;
            const float dKopf = laenge(zumGegner);
            bool verdeckt = false;
            if (dKopf > 0.2f) {
                const StrahlTreffer sicht = physik_.strahl(start, zumGegner * (1.0f / dKopf), dKopf);
                verdeckt = sicht.getroffen && sicht.entfernung < dKopf - 0.45f;
            }
            if (!verdeckt && quer < besteGegnerWertung) {
                besteGegnerWertung = quer;
                besterGegner = static_cast<int>(i);
            }
        }
    }

    if (besterGegner >= 0) {
        art = PingArt::Gegner;
        zielIndex = besterGegner;
        ort = gegnerPingOrt(z_.soldaten[static_cast<std::size_t>(besterGegner)]);
        dauer = PING_DAUER_GEGNER;
    } else {
        // Priorität 2: Unexplodiertes rotes Fass.
        int fassIdx = -1;
        const float fassD = strahlTrifftFass(start, richtung, std::min(wandWeite + 0.55f, PING_MAX_WEITE), &fassIdx);
        if (fassD < 0.0f) {
            float besterQuer = 1.0e9f;
            for (std::size_t i = 0; i < z_.faesser.size(); ++i) {
                const Fass& f = z_.faesser[i];
                if (!f.steht) continue;
                const Vec3 mitte = f.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f};
                float entlang = 0.0f;
                const float quer = strahlZuPunktAbstand(start, richtung, mitte, &entlang);
                if (entlang < 0.2f || entlang > wandWeite + 0.55f || entlang > PING_MAX_WEITE) continue;
                const float toleranz = 0.45f + 0.010f * entlang;
                if (quer <= toleranz && quer < besterQuer) {
                    besterQuer = quer;
                    fassIdx = static_cast<int>(i);
                }
            }
        }

        if (fassIdx >= 0) {
            art = PingArt::Fass;
            zielIndex = fassIdx;
            ort = z_.faesser[static_cast<std::size_t>(fassIdx)].ort + Vec3{0.0f, FASS_HOEHE + 0.12f, 0.0f};
            dauer = PING_DAUER_WELT;
        } else {
            // Priorität 3: Welt-Kiste (Nachschub-, Munitions- oder Plattenkiste).
            int kisteIdx = -1;
            float besterKisteQuer = 1.0e9f;
            for (std::size_t i = 0; i < z_.weltObjekte.size(); ++i) {
                const WeltObjekt& obj = z_.weltObjekte[i];
                if (!istPingbareKiste(obj.art)) continue;
                const Vec3 mitte = obj.ort + Vec3{0.0f, 0.36f, 0.0f};
                float entlang = 0.0f;
                const float quer = strahlZuPunktAbstand(start, richtung, mitte, &entlang);
                if (entlang < 0.2f || entlang > wandWeite + 0.60f || entlang > PING_MAX_WEITE) continue;
                const float toleranz = 0.65f + 0.012f * entlang;
                if (quer <= toleranz && quer < besterKisteQuer) {
                    besterKisteQuer = quer;
                    kisteIdx = static_cast<int>(i);
                }
            }

            if (kisteIdx >= 0) {
                art = PingArt::Kiste;
                zielIndex = -1;
                ort = z_.weltObjekte[static_cast<std::size_t>(kisteIdx)].ort + Vec3{0.0f, 0.65f, 0.0f};
                dauer = PING_DAUER_WELT;
            } else {
                // Priorität 4: Beute-Drop (normal oder selten).
                int beuteIdx = -1;
                float besterBeuteQuer = 1.0e9f;
                for (std::size_t i = 0; i < z_.beute.size(); ++i) {
                    const Beute& b = z_.beute[i];
                    const Vec3 mitte = b.ort + Vec3{0.0f, 0.28f, 0.0f};
                    float entlang = 0.0f;
                    const float quer = strahlZuPunktAbstand(start, richtung, mitte, &entlang);
                    if (entlang < 0.2f || entlang > wandWeite + 0.55f || entlang > PING_MAX_WEITE) continue;
                    const float toleranz = 0.55f + 0.012f * entlang;
                    if (quer <= toleranz && quer < besterBeuteQuer) {
                        besterBeuteQuer = quer;
                        beuteIdx = static_cast<int>(i);
                    }
                }

                if (beuteIdx >= 0) {
                    art = PingArt::Beute;
                    zielIndex = -1;
                    ort = z_.beute[static_cast<std::size_t>(beuteIdx)].ort + Vec3{0.0f, 0.45f, 0.0f};
                    dauer = PING_DAUER_WELT;
                }
                // Priorität 5 (Fallback): Weltgeometrie-Treffer (ort/dauer sind oben schon gesetzt).
            }
        }
    }

    const std::int8_t spielerId =
        static_cast<std::int8_t>(koopAktiv_ ? std::clamp(aktiverSpieler_, 0, MAX_KOOP_SPIELER - 1) : 0);

    // Vorherigen Ping desselben Spielers ersetzen (max. 1 Ping pro Spieler).
    std::erase_if(z_.pings, [spielerId](const WeltPing& p) { return p.spieler == spielerId; });
    while (z_.pings.size() >= MAX_AKTIVE_PINGS) {
        z_.pings.erase(z_.pings.begin());
    }

    WeltPing neu;
    neu.art = art;
    neu.spieler = spielerId;
    neu.ort = ort;
    neu.zielIndex = zielIndex;
    neu.alter = 0.0f;
    neu.dauer = dauer;
    z_.pings.push_back(neu);

    p_.pingSperre = PING_SPERRDAUER;

    melde(EreignisArt::Ping, ort);
    ereignisse_.back().wert = static_cast<int>(art);
    ereignisse_.back().spieler = spielerId;
}

void Spiel::bewegePings() {
    for (WeltPing& p : z_.pings) {
        p.alter += DT;
        if (p.art == PingArt::Gegner) {
            if (p.zielIndex < 0 || p.zielIndex >= static_cast<int>(z_.soldaten.size()) ||
                !z_.soldaten[static_cast<std::size_t>(p.zielIndex)].lebt) {
                p.alter = p.dauer + 1.0f;
            } else {
                p.ort = gegnerPingOrt(z_.soldaten[static_cast<std::size_t>(p.zielIndex)]);
            }
        } else if (p.art == PingArt::Fass) {
            if (p.zielIndex >= 0 && p.zielIndex < static_cast<int>(z_.faesser.size()) &&
                !z_.faesser[static_cast<std::size_t>(p.zielIndex)].steht) {
                p.alter = p.dauer + 1.0f;
            }
        }
    }
    std::erase_if(z_.pings, [](const WeltPing& p) { return p.alter >= p.dauer; });
}

void Spiel::aktiviereBodenPistole() {
    if (p_.waffeVorBoden >= BODEN_WAFFE_MARKIERUNG) return;

    // Laufenden Waffenwechsel abbrechen und aktiven Zustand sichern.
    p_.wechselZiel = -1;
    p_.wechselZeit = 0.0f;
    p_.wechselDauer = 0.0f;
    p_.wechselGetauscht = false;
    z_.spieler.wechselAnteil = 0.0f;
    syncWaffenZustand();

    const int n = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
    const int vorher = std::clamp(z_.aktiveWaffe, 0, n - 1);
    p_.waffeVorBoden = BODEN_WAFFE_MARKIERUNG + vorher;

    if (istPistole(waffen_[1].klasse)) {
        p_.downedErsatzPistoleAktiv = false;
        if (z_.aktiveWaffe != 1) {
            tauscheWaffe(1);
        } else {
            waffe_ = waffen_[1];
            z_.waffe.laedtNach = false;
            z_.waffe.nachladeAnteil = 0.0f;
            z_.waffe.unterlaufAktiv = false;
            syncWaffenZustand();
        }
    } else {
        // Spezialwaffe (M32 GL / Armbrust / RPG-7) in Platz 1 sichern und Standard-Glock mit 1+2 Magazinen ausrüsten.
        p_.gesicherteSekundaerWaffe = waffen_[1];
        p_.gesicherterSekundaerZustand = (z_.aktiveWaffe == 1) ? z_.waffe : z_.waffenPlaetze[1];
        p_.downedErsatzPistoleAktiv = true;

        WaffenWerte glock = berechneWaffe(*werte_, Bau{}, WaffenKlasse::Pistole);
        glock.nachladezeit *= perk_.nachladeFaktor;
        glock.nachladenLeer *= perk_.nachladeFaktor;
        glock.sprintZuSchuss *= perk_.sprintZuSchussFaktor;
        waffen_[1] = glock;

        WaffenZustand gz;
        gz.klasse = static_cast<int>(WaffenKlasse::Pistole);
        gz.magazin = gz.munition = glock.magazin;
        gz.feuermodus = glock.automatisch ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
        gz.muendungsfeuerStaerke = glock.muendungsfeuerFaktor;
        gz.reserve = gz.reserveMax = karte_.wellen ? glock.magazin * 2 : -1;
        gz.unterlaufReserve = gz.unterlaufReserveMax = karte_.wellen ? 0 : -1;
        gz.schussNummer = z_.waffe.schussNummer;
        z_.waffenPlaetze[1] = gz;

        if (z_.aktiveWaffe == 1) {
            waffe_ = waffen_[1];
            z_.waffe = gz;
            p_.schussUhr = p_.nachladeRest = 0.0f;
            p_.schussImFeuerstoss = 0;
            p_.schussWunsch = 0;
            p_.unterlaufUhr = 0.0f;
            p_.patronenGeladen = 0;
            p_.pumpUhr = -1.0f;
            syncWaffenZustand();
        } else {
            tauscheWaffe(1);
        }
    }

    z_.spieler.zielAnteil = 0.0f;
    z_.spieler.sprintAnteil = 0.0f;
    z_.spieler.plattenAnteil = 0.0f;
    z_.spieler.granateInHand = 0;
    z_.spieler.granateKochen = 0.0f;
    z_.spieler.atemHaelt = false;
    p_.messerZeit = -1.0f;
    z_.spieler.messerAnteil = 0.0f;
    z_.spieler.messerAusgeruestet = false;
    z_.spieler.messerStichArt = 0;
    p_.messerZiel = -1;
    p_.messerGetroffen = false;
    p_.ausfallTempo = {};
    z_.spieler.stimAnteil = 0.0f;
    z_.spieler.stimRest = 0.0f;
    z_.spieler.inspektion = 0.0f;
    z_.spieler.inspektionZurueck = 0.0f;
    p_.ausruestungSperre = 0.0f;
    melde(EreignisArt::WaffeZiehen, auge());
}

void Spiel::beendeBodenPistole() {
    if (p_.waffeVorBoden < BODEN_WAFFE_MARKIERUNG) return;

    const int n = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
    const int zielSlot = std::clamp(p_.waffeVorBoden - BODEN_WAFFE_MARKIERUNG, 0, n - 1);
    p_.waffeVorBoden = 0;

    p_.wechselZiel = -1;
    p_.wechselZeit = 0.0f;
    p_.wechselDauer = 0.0f;
    p_.wechselGetauscht = false;
    z_.spieler.wechselAnteil = 0.0f;
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;

    if (p_.downedErsatzPistoleAktiv) {
        const int schuesseBisher = z_.waffe.schussNummer;
        waffen_[1] = p_.gesicherteSekundaerWaffe;
        z_.waffenPlaetze[1] = p_.gesicherterSekundaerZustand;
        z_.waffenPlaetze[1].schussNummer = schuesseBisher;
        p_.downedErsatzPistoleAktiv = false;
        if (z_.aktiveWaffe == 1) {
            // Direkt übernehmen, damit tauscheWaffe() die gesicherte Sekundärwaffe nicht mit der Ersatz-Glock überschreibt.
            waffe_ = waffen_[1];
            z_.waffe = z_.waffenPlaetze[1];
        }
    }

    if (z_.aktiveWaffe != zielSlot) {
        tauscheWaffe(zielSlot);
    } else {
        waffe_ = waffen_[static_cast<std::size_t>(zielSlot)];
        z_.waffe = z_.waffenPlaetze[static_cast<std::size_t>(zielSlot)];
        syncWaffenZustand();
    }

    p_.schussUhr = p_.nachladeRest = 0.0f;
    p_.schussImFeuerstoss = 0;
    p_.schussWunsch = 0;
    p_.messerZeit = -1.0f;
    z_.spieler.messerAnteil = 0.0f;
    z_.spieler.messerAusgeruestet = false;
    z_.spieler.messerStichArt = 0;
    p_.messerZiel = -1;
    p_.messerGetroffen = false;
    p_.ausfallTempo = {};
    z_.spieler.zielAnteil = 0.0f;
}

bool Spiel::istBodenHandlungsfaehig() const {
    const SpielerZustand& s = z_.spieler;
    return !s.tot && s.amBodenLiegt && !s.ausgeblutet && s.aufhebeFortschritt <= 0.0f &&
           istPistole(waffe_.klasse) && p_.wechselZiel < 0;
}

} // namespace milly
