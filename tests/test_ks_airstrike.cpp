// Gruppe „luftschlag“ (Welle 2, 29.11.2026): Tests für Stör-Impuls (EMP-Überflug) und Napalm-Schlag.
// Diese Datei gehört der Gruppe „luftschlag“. Geprüft wird die Spielwirkung offline, im Koop-Spielkern des Servers
// und echt über das Netz (lokaler KoopServer auf 127.0.0.1:27972 mit zwei Netz-Clients; der zweite ist nicht Host).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/net_bytes.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte luftWellenKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return k;
}

Loadout luftLoadout() {
    Loadout lo;
    lo.killstreaks = {KillstreakArt::StoerImpuls, KillstreakArt::Napalm, KillstreakArt::Uav};
    return lo;
}

int zaehleArt(const std::vector<Ereignis>& liste, EreignisArt art) {
    int n = 0;
    for (const Ereignis& e : liste) n += e.art == art ? 1 : 0;
    return n;
}

const SoldatZustand& gegner(const Spiel& spiel, int nummer) {
    return spiel.zustand().soldaten[static_cast<std::size_t>(nummer)];
}

// Zieht das Napalm-Zielgerät (Platz 2 = TASTE_STREAK_2) mit festem Blick und liefert die Eingabe-Hilfe.
struct NapalmBlick {
    float gier = 0.0f, neigung = 0.0f;
    Eingabe e(std::uint32_t tasten) const { return {tasten, gier, neigung}; }
};

NapalmBlick zieheNapalm(Spiel& spiel, Vec3 ziel) {
    const Blick b = zieleAuf(spiel, ziel);
    NapalmBlick nb{b.gier, b.neigung};
    spiel.schritt(nb.e(0));
    spiel.schritt(nb.e(TASTE_STREAK_2));
    spiel.schritt(nb.e(0));
    return nb;
}

} // namespace

TEST_CASE("KS Luftschlag: Kennungen, Werte und Netz-Block (Maske, Zeiten auf 1/100 s) von Stoer-Impuls und Napalm") {
    CHECK(killstreakAusKennung(killstreakKennung(KillstreakArt::StoerImpuls)) == KillstreakArt::StoerImpuls);
    CHECK(killstreakAusKennung(killstreakKennung(KillstreakArt::Napalm)) == KillstreakArt::Napalm);
    const auto werte = ladeTestWerte();
    CHECK(killstreakKills(werte->killstreaks, KillstreakArt::StoerImpuls) == werte->killstreaks.stoerImpuls.kills);
    CHECK(werte->killstreaks.napalm.dauer > 0.0f);
    CHECK(werte->killstreaks.napalm.spielerSchadenFaktor == doctest::Approx(0.0f));

    PaketFeldKsWelt p;
    KsLuftschlagWelt& w = p.welt.luftschlag;
    w.stoerImpulsAnflug = 1.37f;
    w.stoerImpulsRest = 9.53f;
    w.stoerImpulsBesitzer = 3;
    w.stoerMaske = {0x81u, 0x00u, 0x04u}; // Gegner 0, 7 und 18
    NapalmFlaeche f;
    f.besitzer = 2;
    f.mitte = {12.5f, 0.25f, -8.0f};
    f.richtung = 1.1f;
    f.laenge = 22.0f;
    f.breite = 6.0f;
    f.vorwarnung = 0.83f;
    f.alter = 3.47f;
    f.dauer = 12.0f;
    w.napalm.push_back(f);
    const auto roh = packeFeldKsWelt(p);
    PaketFeldKsWelt r;
    REQUIRE(entpackeFeldKsWelt(roh.data(), roh.size(), r));
    const KsLuftschlagWelt& rw = r.welt.luftschlag;
    CHECK(rw.stoerImpulsAnflug == doctest::Approx(1.37f).epsilon(0.001));
    CHECK(rw.stoerImpulsRest == doctest::Approx(9.53f).epsilon(0.001));
    CHECK(rw.stoerImpulsBesitzer == 3);
    CHECK(rw.stoerMaske == w.stoerMaske);
    CHECK(stoerImpulsBetroffen(rw, 0));
    CHECK(stoerImpulsBetroffen(rw, 7));
    CHECK(stoerImpulsBetroffen(rw, 18));
    CHECK_FALSE(stoerImpulsBetroffen(rw, 1));
    CHECK_FALSE(stoerImpulsBetroffen(rw, 400));
    REQUIRE(rw.napalm.size() == 1);
    CHECK(rw.napalm[0].vorwarnung == doctest::Approx(0.83f).epsilon(0.001));
    CHECK(rw.napalm[0].alter == doctest::Approx(3.47f).epsilon(0.001));
    CHECK(rw.napalm[0].mitte.x == doctest::Approx(12.5f));
    CHECK(rw.napalm[0].richtung == doctest::Approx(1.1f).epsilon(0.001));

    // Teppich-Geometrie: Länge in Blickrichtung, Breite quer dazu.
    NapalmFlaeche g;
    g.mitte = {0.0f, 0.0f, 10.0f};
    g.richtung = 0.0f; // +Z
    g.laenge = 22.0f;
    g.breite = 6.0f;
    CHECK(imNapalmTeppich(g, {0.0f, 0.0f, 20.5f}));
    CHECK_FALSE(imNapalmTeppich(g, {0.0f, 0.0f, 21.5f}));
    CHECK(imNapalmTeppich(g, {2.9f, 0.0f, 10.0f}));
    CHECK_FALSE(imNapalmTeppich(g, {3.2f, 0.0f, 10.0f}));
    CHECK(napalmZellenLaengs(g) == 11);
    CHECK(napalmZellenQuer(g) == 3);
}

TEST_CASE("KS Luftschlag: Stoer-Impuls betaeubt alle Gegner kurz, dann 15 s ungenauer & langsamer; Bosse abgeschwaecht") {
    const auto werte = ladeTestWerte();
    const StoerImpulsWerte& sw = werte->killstreaks.stoerImpuls;
    Spiel spiel(luftWellenKarte(), werte, 41, luftLoadout());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    const int soldat = spiel.setzeGegner(GegnerTyp::Soldat, {-4.0f, 0.0f, 14.0f}, PI);
    const int stuermer = spiel.setzeGegner(GegnerTyp::Stuermer, {0.0f, 0.0f, 22.0f}, PI);
    const int schild = spiel.setzeGegner(GegnerTyp::Schildtraeger, {4.0f, 0.0f, 14.0f}, PI);
    const int jugger = spiel.setzeGegner(GegnerTyp::Juggernaut, {8.0f, 0.0f, 18.0f}, PI);
    const int sniper = spiel.setzeGegner(GegnerTyp::Sniper, {-10.0f, 0.0f, 25.0f}, PI);
    const int pyro = spiel.setzeGegner(GegnerTyp::Pyromane, {-12.0f, 0.0f, 16.0f}, PI);
    const int phantom = spiel.setzeGegner(GegnerTyp::Phantom, {12.0f, 0.0f, 20.0f}, PI);
    const int techniker = spiel.setzeGegner(GegnerTyp::Techniker, {-14.0f, 0.0f, 28.0f}, PI);
    REQUIRE(pyro >= 0);
    REQUIRE(phantom >= 0);
    REQUIRE(techniker >= 0);
    const std::vector<int> bosse = {jugger, pyro, phantom, techniker};
    REQUIRE(soldat >= 0);
    REQUIRE(stuermer >= 0);
    REQUIRE(schild >= 0);
    REQUIRE(jugger >= 0);
    REQUIRE(sniper >= 0);
    const std::vector<int> normale = {soldat, stuermer, schild, sniper};

    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x7u;
    spiel.schritt({});
    const int xpVorher = spiel.zustand().anzeige.xpGesamt;
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(zaehle(spiel, EreignisArt::StoerImpulsAnflug) == 1);
    CHECK(spiel.zustand().anzeige.xpGesamt == xpVorher); // Auslösen gibt kein XP (Ammar, 29.11.2026)
    for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) CHECK(fe.xp == 0);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u); // verbraucht
    const KsLuftschlagWelt& lw = spiel.zustand().feldKs.luftschlag;
    CHECK(lw.stoerImpulsAnflug > 0.0f);
    CHECK(lw.stoerImpulsBesitzer == 0);
    // Im Anflug wirkt noch nichts.
    CHECK(KsLuftschlagLogik::debuffRest(spiel, static_cast<std::size_t>(soldat)) == doctest::Approx(0.0f));
    CHECK(KsLuftschlagLogik::trefferFaktor(spiel, static_cast<std::size_t>(soldat)) == doctest::Approx(1.0f));
    CHECK(gegner(spiel, soldat).geblendet == doctest::Approx(0.0f));

    // Ein zweiter Stör-Impuls während des Überflugs wird nicht verbraucht (Platz bleibt bereit).
    spiel.schritt({});
    spiel.zustandVeraenderbar().spieler.streakBereitMaske |= 1u;
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(zaehle(spiel, EreignisArt::StoerImpulsAnflug) == 0);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
    spiel.zustandVeraenderbar().spieler.streakBereitMaske &= static_cast<std::uint8_t>(~1u);

    // Überflug bis zum kartenweiten Impuls.
    int takte = 3;
    int treffer = 0;
    int betroffen = -1;
    while (spiel.zustand().feldKs.luftschlag.stoerImpulsAnflug > 0.0f && takte < 600) {
        spiel.schritt({});
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::StoerImpulsTreffer) {
                ++treffer;
                betroffen = e.wert;
            }
        }
        ++takte;
    }
    CHECK(treffer == 1);
    CHECK(betroffen == 8);
    CHECK(static_cast<float>(takte) / 60.0f == doctest::Approx(sw.vorwarnung).epsilon(0.05));

    // Alle normalen Gegner: kurz betäubt (geblendet), 15 s Debuff, Faktoren laut Werte-Datei, Bit in der Maske.
    for (int n : normale) {
        INFO("Gegner " << n);
        const auto i = static_cast<std::size_t>(n);
        CHECK(gegner(spiel, n).geblendet > sw.stunDauer - 0.05f);
        CHECK(KsLuftschlagLogik::debuffRest(spiel, i) == doctest::Approx(sw.debuffDauer).epsilon(0.01));
        CHECK(KsLuftschlagLogik::trefferFaktor(spiel, i) == doctest::Approx(sw.genauigkeitFaktor));
        CHECK(KsLuftschlagLogik::tempoFaktor(spiel, i) == doctest::Approx(sw.tempoFaktor));
        CHECK(stoerImpulsBetroffen(lw, i));
    }
    // Bosse (Juggernaut, Pyromane, Phantom, Techniker): nur boss_faktor der Zeiten.
    for (int b : bosse) {
        INFO("Boss " << b);
        const auto bi = static_cast<std::size_t>(b);
        CHECK(gegner(spiel, b).geblendet > 0.0f);
        CHECK(gegner(spiel, b).geblendet <= sw.stunDauer * sw.bossFaktor + 0.01f);
        CHECK(KsLuftschlagLogik::debuffRest(spiel, bi) == doctest::Approx(sw.debuffDauer * sw.bossFaktor).epsilon(0.01));
        CHECK(stoerImpulsBetroffen(lw, bi));
    }
    // Spezialist: Der Schildträger öffnet seinen Schild.
    CHECK(gegner(spiel, schild).schildOffen >= 0.85f);
    CHECK(lw.stoerImpulsRest == doctest::Approx(sw.debuffDauer).epsilon(0.01));

    // Wer nach dem Impuls erscheint, ist nicht betroffen.
    const int neu = spiel.setzeGegner(GegnerTyp::Soldat, {-7.0f, 0.0f, 12.0f}, PI);
    REQUIRE(neu >= 0);
    spiel.schritt({});
    CHECK(KsLuftschlagLogik::debuffRest(spiel, static_cast<std::size_t>(neu)) == doctest::Approx(0.0f));
    CHECK(KsLuftschlagLogik::trefferFaktor(spiel, static_cast<std::size_t>(neu)) == doctest::Approx(1.0f));
    CHECK(KsLuftschlagLogik::tempoFaktor(spiel, static_cast<std::size_t>(neu)) == doctest::Approx(1.0f));
    CHECK_FALSE(stoerImpulsBetroffen(lw, static_cast<std::size_t>(neu)));
    CHECK(gegner(spiel, neu).geblendet == doctest::Approx(0.0f));

    // Nach dem Kurz-Stun: nicht mehr betäubt, aber noch langsamer & ungenauer.
    float seit = 1.0f / 60.0f;
    auto warteBis = [&](float sekunden) {
        while (seit < sekunden) {
            spiel.schritt({});
            seit += 1.0f / 60.0f;
        }
    };
    warteBis(sw.stunDauer + 0.1f);
    CHECK(gegner(spiel, soldat).geblendet == doctest::Approx(0.0f));
    CHECK(KsLuftschlagLogik::trefferFaktor(spiel, static_cast<std::size_t>(soldat)) == doctest::Approx(sw.genauigkeitFaktor));

    // Der Boss-Debuff endet nach debuff_dauer × boss_faktor, der normale läuft weiter.
    warteBis(sw.debuffDauer * sw.bossFaktor + 0.1f);
    for (int b : bosse) {
        INFO("Boss " << b);
        const auto bi = static_cast<std::size_t>(b);
        REQUIRE(gegner(spiel, b).lebt);
        CHECK(KsLuftschlagLogik::debuffRest(spiel, bi) == doctest::Approx(0.0f));
        CHECK(KsLuftschlagLogik::trefferFaktor(spiel, bi) == doctest::Approx(1.0f));
        CHECK(KsLuftschlagLogik::tempoFaktor(spiel, bi) == doctest::Approx(1.0f));
        CHECK_FALSE(stoerImpulsBetroffen(lw, bi));
    }
    CHECK(KsLuftschlagLogik::debuffRest(spiel, static_cast<std::size_t>(soldat)) > 0.0f);
    CHECK(stoerImpulsBetroffen(lw, static_cast<std::size_t>(soldat)));

    // Nach debuff_dauer ist alles vorbei.
    warteBis(sw.debuffDauer + 0.1f);
    for (int n : normale) {
        CHECK(KsLuftschlagLogik::debuffRest(spiel, static_cast<std::size_t>(n)) == doctest::Approx(0.0f));
        CHECK(KsLuftschlagLogik::trefferFaktor(spiel, static_cast<std::size_t>(n)) == doctest::Approx(1.0f));
        CHECK(KsLuftschlagLogik::tempoFaktor(spiel, static_cast<std::size_t>(n)) == doctest::Approx(1.0f));
    }
    CHECK(lw.stoerImpulsRest == doctest::Approx(0.0f));
    CHECK(lw.stoerMaske.empty());
    CHECK(lw.stoerImpulsBesitzer == -1);
    CHECK(spiel.zustand().feldKs.leer());
}

TEST_CASE("KS Luftschlag: Napalm-Zielgeraet - Abbrechen verbraucht nichts, Bestaetigen schon, die Waffe schiesst dabei nicht") {
    const auto werte = ladeTestWerte();
    Spiel spiel(luftWellenKarte(), werte, 43, luftLoadout());
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schritt({});
    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x7u;
    const Vec3 ziel{0.0f, 0.0f, 14.0f};
    const SpielerZustand& s = spiel.zustand().spieler;
    const KsLuftschlagSpieler& k = s.ksLuftschlag;

    NapalmBlick nb = zieheNapalm(spiel, ziel);
    REQUIRE(k.napalmZielt);
    CHECK((s.streakBereitMaske & 2u) != 0u); // Ziehen verbraucht nichts
    CHECK(k.napalmZielGueltig);
    CHECK_FALSE(k.napalmDachBlockiert);
    CHECK(std::hypot(k.napalmZielOrt.x - ziel.x, k.napalmZielOrt.z - ziel.z) < 0.4f);
    CHECK(k.napalmRichtung == doctest::Approx(nb.gier).epsilon(0.001));
    // Während des Zielens: keine Waffe im Anschlag, kein Schuss.
    const int mun0 = spiel.zustand().waffe.munition;
    for (int i = 0; i < 10; ++i) spiel.schritt(nb.e(0));
    CHECK(spiel.zustand().waffe.munition == mun0);

    // 1) Rechtsklick bricht ab.
    spiel.schritt(nb.e(TASTE_ZIELEN));
    CHECK_FALSE(k.napalmZielt);
    CHECK((s.streakBereitMaske & 2u) != 0u);
    CHECK(s.zielAnteil == doctest::Approx(0.0f));
    CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());

    // 2) Erneuter Druck auf die Killserien-Taste bricht ab.
    spiel.schritt(nb.e(0));
    spiel.schritt(nb.e(TASTE_STREAK_2));
    REQUIRE(k.napalmZielt);
    spiel.schritt(nb.e(0));
    spiel.schritt(nb.e(TASTE_STREAK_2));
    CHECK_FALSE(k.napalmZielt);
    CHECK((s.streakBereitMaske & 2u) != 0u);

    // 3) Waffenwechsel bricht ab.
    spiel.schritt(nb.e(0));
    spiel.schritt(nb.e(TASTE_STREAK_2));
    REQUIRE(k.napalmZielt);
    spiel.schritt(nb.e(0));
    spiel.schritt(nb.e(TASTE_WAFFE_2));
    CHECK_FALSE(k.napalmZielt);
    CHECK((s.streakBereitMaske & 2u) != 0u);
    CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());
    laufe(spiel, 0, 120, nb.gier, nb.neigung);
    spiel.schritt(nb.e(TASTE_WAFFE_1));
    laufe(spiel, 0, 120, nb.gier, nb.neigung);

    // 4) Linksklick bestätigt: Platz verbraucht, Teppich angefordert, die Waffe schießt nicht mit.
    nb = zieheNapalm(spiel, ziel);
    REQUIRE(k.napalmZielt);
    for (int i = 0; i < 20; ++i) spiel.schritt(nb.e(0));
    const int mun = spiel.zustand().waffe.munition;
    REQUIRE(mun > 0);
    const int xpVorher = spiel.zustand().anzeige.xpGesamt;
    spiel.schritt(nb.e(TASTE_FEUERN));
    CHECK_FALSE(k.napalmZielt);
    CHECK((s.streakBereitMaske & 2u) == 0u);
    CHECK(zaehle(spiel, EreignisArt::NapalmAnforderung) == 1);
    CHECK(spiel.zustand().anzeige.xpGesamt == xpVorher); // Bestätigen gibt kein XP (Ammar, 29.11.2026)
    for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) CHECK(fe.xp == 0);
    CHECK(spiel.zustand().waffe.munition == mun);
    spiel.schritt(nb.e(TASTE_FEUERN)); // gehalten: kurze Sperre wie beim Mörser
    CHECK(spiel.zustand().waffe.munition == mun);
    const auto& liste = spiel.zustand().feldKs.luftschlag.napalm;
    REQUIRE(liste.size() == 1u);
    CHECK(liste[0].besitzer == 0);
    CHECK(std::hypot(liste[0].mitte.x - ziel.x, liste[0].mitte.z - ziel.z) < 0.4f);
    CHECK(liste[0].richtung == doctest::Approx(nb.gier).epsilon(0.001));
    CHECK(liste[0].laenge == doctest::Approx(werte->killstreaks.napalm.laenge));
    CHECK(liste[0].breite == doctest::Approx(werte->killstreaks.napalm.breite));
    CHECK(liste[0].vorwarnung > 0.0f);

    // Danach ist die Waffe wieder normal einsatzbereit.
    laufe(spiel, 0, 30, nb.gier, nb.neigung);
    laufe(spiel, TASTE_FEUERN, 20, nb.gier, nb.neigung);
    CHECK(spiel.zustand().waffe.munition < mun);

    // Ohne bereiten Platz zieht die Taste kein Zielgerät.
    spiel.schritt(nb.e(0));
    spiel.schritt(nb.e(TASTE_STREAK_2));
    CHECK_FALSE(k.napalmZielt);
}

TEST_CASE("KS Luftschlag: Napalm brennt Gegner im Teppich nieder, nicht daneben; Kills zaehlen als Killserie") {
    const auto werte = ladeTestWerte();
    const NapalmWerte& nw = werte->killstreaks.napalm;
    Spiel spiel(luftWellenKarte(), werte, 47, luftLoadout());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schritt({});
    const Vec3 ziel{0.0f, 0.0f, 16.0f};
    const int mitte = spiel.setzeGegner(GegnerTyp::Soldat, ziel, PI);
    const int hinten = spiel.setzeGegner(GegnerTyp::Soldat, ziel + Vec3{1.0f, 0.0f, 9.5f}, PI);
    const int daneben = spiel.setzeGegner(GegnerTyp::Soldat, ziel + Vec3{0.5f * nw.breite + 3.0f, 0.0f, 0.0f}, PI);
    const int dahinter = spiel.setzeGegner(GegnerTyp::Soldat, ziel + Vec3{0.0f, 0.0f, 0.5f * nw.laenge + 3.0f}, PI);
    const int jugger = spiel.setzeGegner(GegnerTyp::Juggernaut, ziel + Vec3{-1.5f, 0.0f, -3.0f}, PI);
    REQUIRE(mitte >= 0);
    REQUIRE(hinten >= 0);
    REQUIRE(daneben >= 0);
    REQUIRE(dahinter >= 0);
    REQUIRE(jugger >= 0);
    const float juggerHp = gegner(spiel, jugger).gesundheit;

    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
    NapalmBlick nb = zieheNapalm(spiel, ziel);
    REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
    REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielGueltig);
    spiel.schritt(nb.e(TASTE_FEUERN));
    REQUIRE(spiel.zustand().feldKs.luftschlag.napalm.size() == 1u);
    const int serieVorher = spiel.zustand().spieler.killstreak;

    // Während der Vorwarnung (Jet im Anflug) brennt noch nichts.
    int einschlaege = 0, killstreakKills = 0, andereKills = 0, brenntMeldungen = 0, feedNapalm = 0;
    float seit = 1.0f / 60.0f;
    auto takt = [&]() {
        spiel.schritt(nb.e(0));
        seit += 1.0f / 60.0f;
        einschlaege += zaehle(spiel, EreignisArt::NapalmEinschlag);
        brenntMeldungen += zaehle(spiel, EreignisArt::NapalmBrennt);
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art != FortschrittsEreignis::Art::Kill) continue;
            if (fe.quelle == KillQuelle::Killstreak) {
                ++killstreakKills;
                // Kill-Feed (Integration, Board #35): die neue Zeile trägt die Killserien-Art Napalm.
                const KillMeldung& k = spiel.zustand().anzeige.killFeed.back();
                feedNapalm += (k.quelle == KillQuelle::Killstreak && k.waffe == static_cast<int>(KillstreakArt::Napalm)) ? 1 : 0;
            } else {
                ++andereKills;
            }
        }
    };
    while (seit < nw.vorwarnung - 0.1f) takt();
    CHECK(einschlaege == 0);
    CHECK(gegner(spiel, mitte).gesundheit == doctest::Approx(100.0f));
    CHECK(gegner(spiel, mitte).brennt == doctest::Approx(0.0f));

    // Einschlag, Feuer-Front, 3 s Brand.
    while (seit < nw.vorwarnung + NAPALM_ZUENDDAUER + 3.0f) takt();
    CHECK(einschlaege == 1);
    CHECK(brenntMeldungen >= 1);
    CHECK_FALSE(gegner(spiel, mitte).lebt);
    CHECK_FALSE(gegner(spiel, hinten).lebt);
    CHECK(gegner(spiel, daneben).lebt);
    CHECK(gegner(spiel, daneben).gesundheit == doctest::Approx(100.0f));
    CHECK(gegner(spiel, daneben).brennt == doctest::Approx(0.0f));
    CHECK(gegner(spiel, dahinter).lebt);
    CHECK(gegner(spiel, dahinter).gesundheit == doctest::Approx(100.0f));
    CHECK(gegner(spiel, jugger).lebt); // Boss mit viel HP brennt, überlebt aber 3 s
    CHECK(gegner(spiel, jugger).brennt > 0.0f);
    CHECK(gegner(spiel, jugger).gesundheit < juggerHp);
    CHECK(killstreakKills == 2);
    CHECK(feedNapalm == 2); // Integration: Kill-Feed-Symbol „streak_napalm“
    CHECK(andereKills == 0);
    CHECK(spiel.zustand().spieler.killstreak == serieVorher); // Napalm-Kills laden die Serie nicht auf

    // Nach `dauer` ist der Teppich weg, und nichts brennt mehr nach.
    while (seit < nw.vorwarnung + nw.dauer + 1.0f) takt();
    CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());
    CHECK(spiel.zustand().feldKs.leer());
    if (gegner(spiel, jugger).lebt) CHECK(gegner(spiel, jugger).brennt == doctest::Approx(0.0f));
}

TEST_CASE("KS Luftschlag: Napalm schadet Spielern nicht (spieler_schaden_faktor 0), mit Faktor > 0 schon") {
    for (const float faktor : {0.0f, 0.5f}) {
        CAPTURE(faktor);
        auto w = std::make_shared<Werte>(*ladeTestWerte());
        w->killstreaks.napalm.spielerSchadenFaktor = faktor;
        Spiel spiel(luftWellenKarte(), w, 53, luftLoadout());
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.schritt({});
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
        // 8 m voraus: Der 22 m lange Teppich reicht bis hinter den Spieler, er steht mitten im Feuer.
        NapalmBlick nb = zieheNapalm(spiel, {0.0f, 0.0f, 8.0f});
        REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielGueltig);
        spiel.schritt(nb.e(TASTE_FEUERN));
        REQUIRE(spiel.zustand().feldKs.luftschlag.napalm.size() == 1u);
        REQUIRE(imNapalmTeppich(spiel.zustand().feldKs.luftschlag.napalm[0], spiel.zustand().spieler.ort));
        const float vorher = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
        laufe(spiel, 0, sekunden(w->killstreaks.napalm.vorwarnung + 3.0f), nb.gier, nb.neigung);
        const float nachher = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
        if (faktor <= 0.0f) {
            CHECK(nachher == doctest::Approx(vorher));
        } else {
            CHECK(nachher < vorher - 10.0f);
        }
    }
}

TEST_CASE("KS Luftschlag: Napalm unter einem Dach laesst sich nicht bestaetigen; unter dem Dach brennt es nicht") {
    const auto werte = ladeTestWerte();
    Karte k = luftWellenKarte();
    k.bloecke.push_back(wand({0.0f, 4.2f, 15.0f}, {12.0f, 0.4f, 10.0f})); // Dach über z = 10 … 20 in 4 m Höhe
    Spiel spiel(k, werte, 59, luftLoadout());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schritt({});
    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;

    NapalmBlick nb = zieheNapalm(spiel, {0.0f, 0.0f, 15.0f});
    const KsLuftschlagSpieler& ks = spiel.zustand().spieler.ksLuftschlag;
    REQUIRE(ks.napalmZielt);
    CHECK(ks.napalmZielGueltig);
    CHECK(ks.napalmDachBlockiert);
    spiel.schritt(nb.e(TASTE_FEUERN));
    CHECK(zaehle(spiel, EreignisArt::LeerKlick) == 1);
    CHECK(ks.napalmZielt); // bleibt gezogen, nichts verbraucht
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0u);
    CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());
    spiel.schritt(nb.e(TASTE_ZIELEN));
    CHECK_FALSE(ks.napalmZielt);

    // Ziel im Freien vor dem Dach: Der Teppich reicht unter das Dach, dort landet das Napalm aber auf dem Dach.
    const int imFreien = spiel.setzeGegner(GegnerTyp::Soldat, {1.0f, 0.0f, 5.0f}, PI);
    const int unterDach = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 13.0f}, PI);
    REQUIRE(imFreien >= 0);
    REQUIRE(unterDach >= 0);
    spiel.schritt(nb.e(0));
    nb = zieheNapalm(spiel, {0.0f, 0.0f, 6.0f});
    REQUIRE(ks.napalmZielGueltig);
    REQUIRE_FALSE(ks.napalmDachBlockiert);
    spiel.schritt(nb.e(TASTE_FEUERN));
    REQUIRE(spiel.zustand().feldKs.luftschlag.napalm.size() == 1u);
    const NapalmFlaeche f = spiel.zustand().feldKs.luftschlag.napalm[0];
    REQUIRE(imNapalmTeppich(f, gegner(spiel, unterDach).figur.pos));
    const std::vector<float> h = KsLuftschlagLogik::napalmHoehen(spiel, 0);
    REQUIRE(h.size() == static_cast<std::size_t>(napalmZellenLaengs(f) * napalmZellenQuer(f)));
    CHECK(*std::max_element(h.begin(), h.end()) > 4.0f);  // Zellen unter dem Dach: Aufschlag auf dem Dach
    CHECK(*std::min_element(h.begin(), h.end()) < 0.5f);  // Zellen im Freien: am Boden
    laufe(spiel, 0, sekunden(werte->killstreaks.napalm.vorwarnung + NAPALM_ZUENDDAUER + 3.0f), nb.gier, nb.neigung);
    CHECK_FALSE(gegner(spiel, imFreien).lebt);
    CHECK(gegner(spiel, unterDach).lebt);
    CHECK(gegner(spiel, unterDach).gesundheit == doctest::Approx(100.0f));
}

TEST_CASE("KS Luftschlag: Zielgeraet verschwindet bei EMP und am Boden; Spiel bleibt deterministisch") {
    const auto werte = ladeTestWerte();
    auto lauf = [&](bool mitEmp) {
        Spiel spiel(luftWellenKarte(), werte, 61, luftLoadout());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.schritt({});
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x3u;
        NapalmBlick nb = zieheNapalm(spiel, {0.0f, 0.0f, 12.0f});
        REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
        if (mitEmp) {
            spiel.testSetzeBossEffekte(2.0f, 0.0f);
            spiel.schritt(nb.e(0));
            CHECK_FALSE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
            CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0u);
        }
        spiel.schritt(nb.e(TASTE_ZIELEN));
        laufe(spiel, 0, 5, nb.gier, nb.neigung);
        spiel.schritt(nb.e(TASTE_STREAK_1));
        laufe(spiel, 0, 400, nb.gier, nb.neigung);
        return spiel.pruefsumme();
    };
    CHECK(lauf(false) == lauf(false));
    CHECK(lauf(true) == lauf(true));

    // Tod: Das Zielgerät verschwindet ebenfalls, ohne den Platz zu verbrauchen.
    Spiel spiel(luftWellenKarte(), werte, 62, luftLoadout());
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schritt({});
    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
    NapalmBlick nb = zieheNapalm(spiel, {0.0f, 0.0f, 12.0f});
    REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
    spiel.schadeSpieler(99999.0f, {0.0f, 0.0f, 10.0f});
    spiel.schritt(nb.e(0));
    CHECK(spiel.zustand().spieler.tot);
    CHECK_FALSE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
    CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());
}

TEST_CASE("KS Luftschlag: Koop-Client-Vorhersage (0 ms) - Ziehen, Abbrechen, Bestaetigen ohne Schuss, Dach, Moerser-Taste") {
    const auto werte = ladeTestWerte();
    // 1) Ziehen, Bestätigen (lokal nur wegstecken), Rechtsklick
    {
        Spiel spiel(luftWellenKarte(), werte, 67, luftLoadout());
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
        const Blick b = zieleAuf(spiel, {0.0f, 0.0f, 14.0f});
        auto vs = [&](std::uint32_t t) { spiel.schrittClientVorhersage({t, b.gier, b.neigung}); };
        const KsLuftschlagSpieler& k = spiel.zustand().spieler.ksLuftschlag;
        vs(0);
        vs(TASTE_STREAK_2);
        REQUIRE(k.napalmZielt);
        CHECK(zaehle(spiel, EreignisArt::WaffeZiehen) == 1);
        vs(0);
        CHECK(k.napalmZielGueltig);
        CHECK_FALSE(k.napalmDachBlockiert);
        const int mun = spiel.zustand().waffe.munition;
        for (int i = 0; i < 10; ++i) vs(0);
        vs(TASTE_FEUERN);
        CHECK_FALSE(k.napalmZielt);
        CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0u); // Bit kommt vom Server
        CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());       // Fläche kommt vom Server
        CHECK(spiel.zustand().waffe.munition == mun);
        vs(TASTE_FEUERN);
        CHECK(spiel.zustand().waffe.munition == mun);
        for (int i = 0; i < 30; ++i) vs(0);
        vs(TASTE_STREAK_2);
        REQUIRE(k.napalmZielt);
        vs(0);
        vs(TASTE_ZIELEN);
        CHECK_FALSE(k.napalmZielt);
        CHECK(spiel.zustand().spieler.zielAnteil == doctest::Approx(0.0f));
    }
    // 2) Dach: Bestätigen wird auch lokal abgelehnt (Leerklick hörbar), das Gerät bleibt.
    {
        Karte kd = luftWellenKarte();
        kd.bloecke.push_back(wand({0.0f, 4.2f, 15.0f}, {12.0f, 0.4f, 10.0f}));
        Spiel spiel(kd, werte, 68, luftLoadout());
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
        const Blick b = zieleAuf(spiel, {0.0f, 0.0f, 15.0f});
        auto vs = [&](std::uint32_t t) { spiel.schrittClientVorhersage({t, b.gier, b.neigung}); };
        vs(0);
        vs(TASTE_STREAK_2);
        vs(0);
        REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
        CHECK(spiel.zustand().spieler.ksLuftschlag.napalmDachBlockiert);
        vs(TASTE_FEUERN);
        CHECK(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
        CHECK(zaehle(spiel, EreignisArt::LeerKlick) == 1);
    }
    // 3) Mörser-Taste beim Napalm-Zielen: Client und Server wechseln gleich zum Mörser-Zielgerät.
    Loadout lo;
    lo.killstreaks = {KillstreakArt::StoerImpuls, KillstreakArt::Napalm, KillstreakArt::Moerserschlag};
    for (const bool client : {true, false}) {
        CAPTURE(client);
        Spiel spiel(luftWellenKarte(), werte, 69, lo);
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x6u;
        const Blick b = zieleAuf(spiel, {0.0f, 0.0f, 14.0f});
        auto takt = [&](std::uint32_t t) {
            if (client) spiel.schrittClientVorhersage({t, b.gier, b.neigung});
            else spiel.schritt({t, b.gier, b.neigung});
        };
        takt(0);
        takt(TASTE_STREAK_2);
        REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
        takt(0);
        takt(TASTE_STREAK_3);
        CHECK_FALSE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
        CHECK(spiel.zustand().spieler.moerserZielt);
        CHECK((spiel.zustand().spieler.streakBereitMaske & 6u) == 6u);
    }
}

TEST_CASE("KS Luftschlag: Napalm mit ausgeruestetem Messer - kein Zustechen beim Bestaetigen, danach wieder die Waffe") {
    const auto werte = ladeTestWerte();
    Spiel spiel(luftWellenKarte(), werte, 71, luftLoadout());
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    const Blick b = zieleAuf(spiel, {0.0f, 0.0f, 14.0f});
    spiel.schritt({0, b.gier, b.neigung});
    spiel.schritt({TASTE_WAFFE_MESSER, b.gier, b.neigung});
    laufe(spiel, 0, 90, b.gier, b.neigung);
    REQUIRE(spiel.zustand().spieler.messerAusgeruestet);
    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
    NapalmBlick nb = zieheNapalm(spiel, {0.0f, 0.0f, 14.0f});
    REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
    CHECK_FALSE(spiel.zustand().spieler.messerAusgeruestet); // Messer weggesteckt, das Gerät ist in der Hand
    int stiche = 0;
    spiel.schritt(nb.e(TASTE_FEUERN));
    stiche += zaehle(spiel, EreignisArt::MesserSchwung);
    CHECK(spiel.zustand().feldKs.luftschlag.napalm.size() == 1u);
    for (int i = 0; i < 40; ++i) {
        spiel.schritt(nb.e(0));
        stiche += zaehle(spiel, EreignisArt::MesserSchwung);
    }
    CHECK(stiche == 0);
    CHECK_FALSE(spiel.zustand().spieler.messerAusgeruestet);
    const int mun = spiel.zustand().waffe.munition;
    laufe(spiel, TASTE_FEUERN, 20, nb.gier, nb.neigung);
    CHECK(spiel.zustand().waffe.munition < mun); // die Schusswaffe ist wieder in der Hand und schießt
}

TEST_CASE("KS Luftschlag: Koop-Spielkern - Mitspieler 2 (nicht Host) loest beides aus, alle sehen Wirkung und Teppich") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.stoerImpuls.kills = 1;
    w->killstreaks.napalm.kills = 2;
    w->killstreaks.uavKills = 3;
    w->killstreaks.moerserKills = 30;
    w->killstreaks.overdriveKills = 40;
    Loadout lo = luftLoadout();
    Spiel spiel(luftWellenKarte(), w, 4712, lo);
    spiel.aktiviereKoop(true);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Kumpel", lo));
    spiel.stoppeWellen();

    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = aktiv[1] = true;
    std::array<Eingabe, MAX_KOOP_SPIELER> e{};
    e[0].gier = 0.0f;
    e[1].gier = 0.0f;
    spiel.schrittKoop(e, aktiv);
    const Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;

    // Zwei Messer-Kills durch Spieler 2 -> Stör-Impuls (1) und Napalm (2) bereit.
    for (int n = 0; n < 2; ++n) {
        const int g = spiel.setzeGegner(GegnerTyp::Soldat, o1 + Vec3{0.0f, 0.0f, 1.15f}, 0.0f);
        REQUIRE(g >= 0);
        e[1].tasten = TASTE_MESSER;
        spiel.schrittKoop(e, aktiv);
        e[1].tasten = 0;
        for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 6; ++t) spiel.schrittKoop(e, aktiv);
    }
    REQUIRE((spiel.zustandFuerSpieler(1).spieler.streakBereitMaske & 3u) == 3u);

    // Gegner weit vorne, die der Impuls treffen soll.
    const int g1 = spiel.setzeGegner(GegnerTyp::Soldat, o1 + Vec3{-3.0f, 0.0f, 25.0f}, PI);
    const int g2 = spiel.setzeGegner(GegnerTyp::Grenadier, o1 + Vec3{3.0f, 0.0f, 25.0f}, PI);
    REQUIRE(g1 >= 0);
    REQUIRE(g2 >= 0);

    e[1].tasten = TASTE_STREAK_1;
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = 0;
    bool anflugEreignisFuerHost = false;
    for (const Ereignis& ev : spiel.ereignisse()) {
        if (ev.art == EreignisArt::StoerImpulsAnflug) {
            CHECK(ev.spieler == 1);
            anflugEreignisFuerHost = true;
        }
    }
    CHECK(anflugEreignisFuerHost);
    CHECK((spiel.zustandFuerSpieler(1).spieler.streakBereitMaske & 1u) == 0u);
    CHECK(spiel.zustandFuerSpieler(0).feldKs.luftschlag.stoerImpulsAnflug > 0.0f);
    CHECK(spiel.zustandFuerSpieler(0).feldKs.luftschlag.stoerImpulsBesitzer == 1);
    for (int t = 0; t < sekunden(w->killstreaks.stoerImpuls.vorwarnung) + 2; ++t) spiel.schrittKoop(e, aktiv);
    const SpielZustand sicht0 = spiel.zustandFuerSpieler(0);
    CHECK(stoerImpulsBetroffen(sicht0.feldKs.luftschlag, static_cast<std::size_t>(g1)));
    CHECK(stoerImpulsBetroffen(sicht0.feldKs.luftschlag, static_cast<std::size_t>(g2)));
    CHECK(sicht0.feldKs.luftschlag.stoerImpulsRest > 10.0f);
    CHECK(KsLuftschlagLogik::trefferFaktor(spiel, static_cast<std::size_t>(g1)) ==
          doctest::Approx(w->killstreaks.stoerImpuls.genauigkeitFaktor));

    // Napalm: Spieler 2 zielt (Mitspieler sehen es am Bit), bestätigt; der Teppich ist für alle da.
    const Vec3 auge1 = o1 + Vec3{0.0f, spiel.zustandFuerSpieler(1).spieler.augenhoehe, 0.0f};
    const Vec3 ziel = o1 + Vec3{0.0f, 0.0f, 14.0f};
    const Vec3 d = ziel - auge1;
    e[1].gier = std::atan2(d.x, d.z);
    e[1].neigung = std::atan2(d.y, std::hypot(d.x, d.z));
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = TASTE_STREAK_2;
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = 0;
    spiel.schrittKoop(e, aktiv);
    REQUIRE(spiel.zustandFuerSpieler(1).spieler.ksLuftschlag.napalmZielt);
    bool bitBeimHost = false;
    for (const MitspielerZustand& m : spiel.zustandFuerSpieler(0).mitspieler) {
        if (m.platz == 1) bitBeimHost = (m.ksLuftschlagBits & 1u) != 0u;
    }
    CHECK(bitBeimHost);
    e[1].tasten = TASTE_FEUERN;
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = 0;
    CHECK((spiel.zustandFuerSpieler(1).spieler.streakBereitMaske & 2u) == 0u);
    REQUIRE(spiel.zustandFuerSpieler(0).feldKs.luftschlag.napalm.size() == 1u);
    CHECK(spiel.zustandFuerSpieler(0).feldKs.luftschlag.napalm[0].besitzer == 1);

    // Kills im Teppich gehören Spieler 2 und zählen als Killserie.
    const int opfer = spiel.setzeGegner(GegnerTyp::Soldat, ziel, PI);
    REQUIRE(opfer >= 0);
    int killsVon1 = 0;
    for (int t = 0; t < sekunden(w->killstreaks.napalm.vorwarnung + 3.5f); ++t) {
        spiel.schrittKoop(e, aktiv);
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art == FortschrittsEreignis::Art::Kill && fe.quelle == KillQuelle::Killstreak && fe.spieler == 1) {
                ++killsVon1;
            }
        }
    }
    CHECK(killsVon1 >= 1);
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(opfer)].lebt);
}

TEST_CASE("KS Luftschlag: echter Koop gegen lokalen KoopServer (Port 27972) - der Nicht-Host loest aus, beide Clients sehen es") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.stoerImpuls.kills = 1;
    w->killstreaks.napalm.kills = 2;
    w->killstreaks.uavKills = 3;
    w->killstreaks.moerserKills = 30;
    w->killstreaks.overdriveKills = 40;

    KoopServer server(w, true);
    std::string fehler;
    constexpr std::uint16_t TEST_PORT = 27972;
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);

    struct Client {
        NetzClient netz;
        std::string name;
        bool willkommen = false;
        bool runde = false;
        int platz = -1;
        bool hatSnapshot = false;
        PaketSnapshot letzter;
        PaketFeldKsWelt feldKs;
        bool hatFeldKs = false;
        std::vector<Ereignis> ereignisse;
        std::uint32_t seq = 1;
        Eingabe eingabe;
    };
    Client host, gast;
    host.name = "Ammar";
    gast.name = "Kumpel";
    REQUIRE_MESSAGE(host.netz.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);

    bool bereitGesendet = false;
    std::vector<NetzClient::Nachricht> msgs;
    auto verarbeite = [&](Client& c) {
        c.netz.aktualisiere(msgs);
        for (const auto& msg : msgs) {
            if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = c.name;
                h.loadoutText = "primary=assault_rifle;killstreaks=jammer_pulse,napalm,uav";
                c.netz.sende(packeHallo(h), true);
            } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
                if (msg.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    REQUIRE(entpackeWillkommen(msg.daten.data(), msg.daten.size(), wk));
                    REQUIRE(wk.angenommen);
                    c.platz = wk.eigenerPlatz;
                    c.willkommen = true;
                } else if (msg.paketArt == PaketArt::RundeStart) {
                    c.runde = true;
                } else if (msg.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn)) {
                        c.letzter = std::move(sn);
                        c.hatSnapshot = true;
                    }
                } else if (msg.paketArt == PaketArt::FeldKsWelt) {
                    PaketFeldKsWelt fk;
                    if (entpackeFeldKsWelt(msg.daten.data(), msg.daten.size(), fk)) {
                        c.feldKs = std::move(fk);
                        c.hatFeldKs = true;
                    }
                } else if (msg.paketArt == PaketArt::EreignisPaket) {
                    PaketEreignis ep;
                    if (entpackeEreignis(msg.daten.data(), msg.daten.size(), ep)) {
                        for (const Ereignis& ev : ep.ereignisse) c.ereignisse.push_back(ev);
                    }
                }
            }
        }
    };
    auto sendeEingabe = [&](Client& c) {
        if (!c.runde) return;
        PaketClientEingabe ce;
        ce.seq = c.seq++;
        ce.eingabe = c.eingabe;
        c.netz.sende(packeClientEingabe(ce), false);
    };
    auto takt = [&]() {
        sendeEingabe(host);
        sendeEingabe(gast);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        verarbeite(host);
        if (gast.willkommen || gast.platz >= -1) verarbeite(gast);
    };

    for (int i = 0; i < 200 && !host.willkommen; ++i) takt();
    REQUIRE(host.willkommen);
    REQUIRE_MESSAGE(gast.netz.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);
    for (int i = 0; i < 200 && !gast.willkommen; ++i) takt();
    REQUIRE(gast.willkommen);
    REQUIRE(gast.platz != host.platz);
    if (!bereitGesendet) {
        PaketLobbyAktion a;
        a.bereit = true;
        host.netz.sende(packeLobbyAktion(a), true);
        gast.netz.sende(packeLobbyAktion(a), true);
        bereitGesendet = true;
    }
    for (int i = 0; i < 400 && !(host.runde && gast.runde && host.hatSnapshot && gast.hatSnapshot); ++i) takt();
    REQUIRE(host.runde);
    REQUIRE(gast.runde);
    REQUIRE(gast.hatSnapshot);

    Spiel* sp = const_cast<Spiel*>(server.spiel());
    REQUIRE(sp != nullptr);
    sp->setzeUnverwundbar(true);
    sp->setzeGegnerStehen(true);
    sp->stoppeWellen();
    for (int i = 0; i < 10; ++i) takt();
    const Vec3 og = sp->zustandFuerSpieler(gast.platz).spieler.ort;
    const float gierGast = sp->zustandFuerSpieler(gast.platz).spieler.gier;
    const Vec3 vorn{std::sin(gierGast), 0.0f, std::cos(gierGast)};
    gast.eingabe.gier = gierGast;
    auto warte = [&](int n) {
        for (int t = 0; t < n; ++t) takt();
    };

    // Zwei Messer-Kills des Gasts -> beide Killserien bereit.
    for (int n = 0; n < 2; ++n) {
        const int g = sp->setzeGegner(GegnerTyp::Soldat, og + vorn * 1.15f, gierGast + PI);
        REQUIRE(g >= 0);
        gast.eingabe.tasten = TASTE_MESSER;
        takt();
        gast.eingabe.tasten = 0;
        warte(static_cast<int>(w->messer.dauer * 60.0f) + 12);
    }
    warte(12);
    REQUIRE((gast.letzter.spieler.streakBereitMaske & 3u) == 3u);

    // Stör-Impuls über das Netz.
    const int g1 = sp->setzeGegner(GegnerTyp::Soldat, og + vorn * 25.0f, gierGast + PI);
    REQUIRE(g1 >= 0);
    host.ereignisse.clear();
    gast.ereignisse.clear();
    gast.eingabe.tasten = TASTE_STREAK_1;
    takt();
    gast.eingabe.tasten = 0;
    warte(6);
    CHECK((gast.letzter.spieler.streakBereitMaske & 1u) == 0u);
    REQUIRE(host.hatFeldKs);
    CHECK(host.feldKs.welt.luftschlag.stoerImpulsBesitzer == gast.platz);
    CHECK(host.feldKs.welt.luftschlag.stoerImpulsAnflug > 0.0f);
    CHECK(zaehleArt(host.ereignisse, EreignisArt::StoerImpulsAnflug) == 1);
    CHECK(zaehleArt(gast.ereignisse, EreignisArt::StoerImpulsAnflug) == 1);
    warte(sekunden(w->killstreaks.stoerImpuls.vorwarnung) + 12);
    CHECK(zaehleArt(host.ereignisse, EreignisArt::StoerImpulsTreffer) == 1);
    CHECK(zaehleArt(gast.ereignisse, EreignisArt::StoerImpulsTreffer) == 1);
    CHECK(stoerImpulsBetroffen(host.feldKs.welt.luftschlag, static_cast<std::size_t>(g1)));
    CHECK(stoerImpulsBetroffen(gast.feldKs.welt.luftschlag, static_cast<std::size_t>(g1)));
    CHECK(gast.feldKs.welt.luftschlag.stoerImpulsRest > 10.0f);
    // Der betäubte Gegner kommt im Snapshot des Hosts als „geblendet“ an (Stun sichtbar).
    bool stunImSnapshot = false;
    for (const auto& ge : host.letzter.gegner) {
        if (ge.index == static_cast<std::uint16_t>(g1)) stunImSnapshot = ge.zustand.geblendet > 0.0f;
    }
    CHECK(stunImSnapshot);

    // Napalm über das Netz: Ziel im Freien suchen (Blick nach unten, verschiedene Richtungen).
    bool zielGefunden = false;
    for (int versuch = 0; versuch < 8 && !zielGefunden; ++versuch) {
        gast.eingabe.gier = gierGast + static_cast<float>(versuch) * (PI / 4.0f);
        gast.eingabe.neigung = -0.2f;
        warte(2);
        gast.eingabe.tasten = TASTE_STREAK_2;
        takt();
        gast.eingabe.tasten = 0;
        warte(10);
        const KsLuftschlagSpieler& ks = gast.letzter.spieler.ksLuftschlag;
        if (ks.napalmZielt && ks.napalmZielGueltig && !ks.napalmDachBlockiert) {
            zielGefunden = true;
        } else if (ks.napalmZielt) {
            gast.eingabe.tasten = TASTE_ZIELEN;
            takt();
            gast.eingabe.tasten = 0;
            warte(15);
        }
    }
    REQUIRE(zielGefunden);
    bool bitBeimHost = false;
    for (const MitspielerZustand& m : host.letzter.mitspieler) {
        if (m.platz == gast.platz) bitBeimHost = (m.ksLuftschlagBits & 1u) != 0u;
    }
    CHECK(bitBeimHost);
    gast.eingabe.tasten = TASTE_FEUERN;
    takt();
    gast.eingabe.tasten = 0;
    warte(12);
    CHECK((gast.letzter.spieler.streakBereitMaske & 2u) == 0u);
    CHECK_FALSE(gast.letzter.spieler.ksLuftschlag.napalmZielt);
    REQUIRE(host.feldKs.welt.luftschlag.napalm.size() == 1u);
    REQUIRE(gast.feldKs.welt.luftschlag.napalm.size() == 1u);
    CHECK(host.feldKs.welt.luftschlag.napalm[0].besitzer == gast.platz);
    CHECK(zaehleArt(host.ereignisse, EreignisArt::NapalmAnforderung) == 1);
    warte(sekunden(w->killstreaks.napalm.vorwarnung) + 12);
    CHECK(zaehleArt(host.ereignisse, EreignisArt::NapalmEinschlag) == 1);
    CHECK(zaehleArt(gast.ereignisse, EreignisArt::NapalmEinschlag) == 1);
    CHECK(host.feldKs.welt.luftschlag.napalm[0].alter > 0.0f);

    host.netz.trenne();
    gast.netz.trenne();
    server.stoppe();
}

TEST_CASE("KS Luftschlag: [C] beim Napalm-Zielen wirkt wie beim Moerser-Zielen (Server und Client-Vorhersage)") {
    const auto werte = ladeTestWerte();
    Loadout lo;
    lo.killstreaks = {KillstreakArt::StoerImpuls, KillstreakArt::Napalm, KillstreakArt::Moerserschlag};
    // Server/Solo: Napalm und Mörser im Vergleich, je mit voller und halber Feld-Ladung.
    for (const bool napalm : {true, false}) {
        for (const float ladung : {1.0f, 0.5f}) {
            CAPTURE(napalm);
            CAPTURE(ladung);
            Spiel spiel(luftWellenKarte(), werte, 73, lo);
            spiel.setzeUnverwundbar(true);
            spiel.stoppeWellen();
            spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
            const Blick b = zieleAuf(spiel, {0.0f, 0.0f, 14.0f});
            spiel.schritt({0, b.gier, b.neigung});
            spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x6u;
            spiel.zustandVeraenderbar().spieler.feldLadung = ladung;
            spiel.schritt({napalm ? TASTE_STREAK_2 : TASTE_STREAK_3, b.gier, b.neigung});
            spiel.schritt({0, b.gier, b.neigung});
            auto zielt = [&]() {
                return napalm ? spiel.zustand().spieler.ksLuftschlag.napalmZielt : spiel.zustand().spieler.moerserZielt;
            };
            REQUIRE(zielt());
            const std::size_t objekteVorher = spiel.zustand().weltObjekte.size();
            spiel.schritt({TASTE_FELD_AUSRUESTUNG, b.gier, b.neigung});
            if (ladung >= 1.0f) {
                CHECK_FALSE(zielt());                                              // abgebrochen …
                CHECK((spiel.zustand().spieler.streakBereitMaske & 6u) == 6u);     // … ohne Verbrauch
                CHECK(spiel.zustand().weltObjekte.size() == objekteVorher + 1u);   // die Kiste steht
                CHECK(spiel.zustand().spieler.feldLadung == doctest::Approx(0.0f));
            } else {
                CHECK(zielt()); // Ladung nicht voll: [C] tut nichts, das Zielgerät bleibt
                CHECK(spiel.zustand().weltObjekte.size() == objekteVorher);
            }
            CHECK(spiel.zustand().feldKs.luftschlag.napalm.empty());
        }
    }
    // Koop-Client-Vorhersage: [C] mit voller Ladung steckt das Napalm-Gerät lokal weg, mit halber nicht.
    for (const float ladung : {1.0f, 0.5f}) {
        CAPTURE(ladung);
        Spiel spiel(luftWellenKarte(), werte, 74, luftLoadout());
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x2u;
        spiel.zustandVeraenderbar().spieler.feldLadung = ladung;
        const Blick b = zieleAuf(spiel, {0.0f, 0.0f, 14.0f});
        auto vs = [&](std::uint32_t t) { spiel.schrittClientVorhersage({t, b.gier, b.neigung}); };
        vs(0);
        vs(TASTE_STREAK_2);
        vs(0);
        REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
        vs(TASTE_FELD_AUSRUESTUNG);
        CHECK(spiel.zustand().spieler.ksLuftschlag.napalmZielt == (ladung < 1.0f));
        CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0u);
    }
}
