// Grundgerüst 29.11.2026 (Worker „basis“): 3 neue Feld-Ausrüstungen & 5 neue Killserien.
// Prüft Kennungen (Loadout-Text hin und zurück), ordneKillstreaks, Freischalt-Level, Werte laden & prüfen,
// Netz-Protokoll v14 (Feldart 3 Bit, Killserie-Zähler > 255, Gruppen-Blöcke, Mitspieler-Bits) und die
// Paketgrößen im schlimmsten Fall (Snapshot < 1350 B, eigenes Paket FeldKsWelt < 1350 B).
#include <doctest/doctest.h>

#include "hilfe.h"
#include "kern/bau.h"
#include "kern/fortschritt.h"
#include "kern/koop_server.h"
#include "kern/netz.h"

#include <chrono>
#include <set>
#include <string>
#include <thread>

using namespace milly;
using namespace testhilfe;

TEST_CASE("Grundgeruest Feld & Killserien: alle Kennungen hin und zurueck, Zahlenwerte unveraendert") {
    // Bestehende Zahlenwerte stehen in Spielständen/Loadouts: nie verschieben.
    CHECK(static_cast<int>(FeldAusruestungArt::Munitionskiste) == 0);
    CHECK(static_cast<int>(FeldAusruestungArt::Plattenkiste) == 1);
    CHECK(static_cast<int>(KillstreakArt::Uav) == 0);
    CHECK(static_cast<int>(KillstreakArt::Moerserschlag) == 1);
    CHECK(static_cast<int>(KillstreakArt::Overdrive) == 2);
    CHECK(FELD_ANZAHL == 5);
    CHECK(KILLSTREAK_ANZAHL == 8);

    std::set<std::string> feldKennungen, feldSymbole;
    for (int i = 0; i < FELD_ANZAHL; ++i) {
        const auto art = static_cast<FeldAusruestungArt>(i);
        const std::string k = feldKennung(art);
        CHECK(feldAusKennung(k) == art);
        CHECK(std::string(feldInfo(art).kennung) == k);
        feldKennungen.insert(k);
        feldSymbole.insert(feldInfo(art).symbol);
        // Loadout-Text hin und zurück
        Loadout l;
        l.feld = art;
        CHECK(loadoutAusText(alsText(l)).feld == art);
    }
    CHECK(feldKennungen.size() == static_cast<std::size_t>(FELD_ANZAHL));
    CHECK(feldSymbole.size() == static_cast<std::size_t>(FELD_ANZAHL));

    std::set<std::string> ksKennungen, ksSymbole;
    for (int i = 0; i < KILLSTREAK_ANZAHL; ++i) {
        const auto art = static_cast<KillstreakArt>(i);
        const std::string k = killstreakKennung(art);
        CHECK(killstreakAusKennung(k) == art);
        CHECK(killstreakInfo(art).art == art);
        CHECK(std::string(killstreakInfo(art).kennung) == k);
        ksKennungen.insert(k);
        ksSymbole.insert(killstreakInfo(art).symbol);
    }
    CHECK(ksKennungen.size() == static_cast<std::size_t>(KILLSTREAK_ANZAHL));
    CHECK(ksSymbole.size() == static_cast<std::size_t>(KILLSTREAK_ANZAHL));
    // Alte Kennung „moerserschlag“ (vor dem Werkbank-Redesign) gilt weiter.
    CHECK(killstreakAusKennung("moerserschlag") == KillstreakArt::Moerserschlag);

    // Drei neue Killserien auf den Plätzen: Loadout-Text hin und zurück.
    Loadout l;
    l.killstreaks = {KillstreakArt::JuggernautAnzug, KillstreakArt::StoerImpuls, KillstreakArt::Napalm};
    const std::string text = alsText(l);
    CHECK(text.find("killstreaks=juggernaut_anzug,stoer_impuls,napalm") != std::string::npos);
    CHECK(loadoutAusText(text).killstreaks == l.killstreaks);
    l.killstreaks = {KillstreakArt::SpielerSentry, KillstreakArt::JaegerDrohnen, KillstreakArt::Uav};
    CHECK(loadoutAusText(alsTextMitgenommen(l)).killstreaks == l.killstreaks);
}

TEST_CASE("Grundgeruest Feld & Killserien: ordneKillstreaks und setzeKillstreakPlatz mit den neuen Arten") {
    // Doppelte werden ersetzt (durch die erste unbenutzte Art), gültige neue Arten bleiben auf ihrem Platz.
    std::array<KillstreakArt, KILLSTREAK_PLAETZE> ks = {KillstreakArt::Napalm, KillstreakArt::Napalm,
                                                         KillstreakArt::SpielerSentry};
    CHECK(ordneKillstreaks(ks) == 1);
    CHECK(ks[0] == KillstreakArt::Napalm);
    CHECK(ks[1] == KillstreakArt::Uav);
    CHECK(ks[2] == KillstreakArt::SpielerSentry);
    // Ungültige Zahl (z. B. aus einem kaputten Spielstand) wird ersetzt.
    ks = {static_cast<KillstreakArt>(200), KillstreakArt::JuggernautAnzug, KillstreakArt::Uav};
    CHECK(ordneKillstreaks(ks) == 1);
    CHECK(ks[0] == KillstreakArt::Moerserschlag);

    Loadout l;
    setzeKillstreakPlatz(l, 0, KillstreakArt::JaegerDrohnen);
    CHECK(l.killstreaks[0] == KillstreakArt::JaegerDrohnen);
    setzeKillstreakPlatz(l, 2, KillstreakArt::JaegerDrohnen); // tauscht mit Platz 0
    CHECK(l.killstreaks[2] == KillstreakArt::JaegerDrohnen);
    CHECK(l.killstreaks[0] == KillstreakArt::Overdrive);
    std::set<KillstreakArt> eindeutig(l.killstreaks.begin(), l.killstreaks.end());
    CHECK(eindeutig.size() == 3);
}

TEST_CASE("Grundgeruest Feld & Killserien: Werte laden, Kill-Zahlen ohne Gleichstand, Freischalt-Level") {
    const auto werte = ladeTestWerte();
    const KillstreakWerte& ks = werte->killstreaks;
    // Startwerte laut Auftrag (Ammar, 29.11.2026).
    CHECK(ks.stoerImpuls.kills == 6);
    CHECK(ks.sentry.kills == 7);
    CHECK(ks.drohnen.kills == 8);
    CHECK(ks.napalm.kills == 10);
    CHECK(ks.juggernaut.kills == 15);
    std::set<int> kills;
    for (int i = 0; i < KILLSTREAK_ANZAHL; ++i) {
        const int n = killstreakKills(ks, static_cast<KillstreakArt>(i));
        CHECK(n > 0);
        kills.insert(n);
    }
    CHECK(kills.size() == static_cast<std::size_t>(KILLSTREAK_ANZAHL)); // kein Gleichstand
    CHECK(werte->sanitaeter.radius == doctest::Approx(4.5f));
    CHECK(werte->sanitaeter.dauer == doctest::Approx(19.0f));
    CHECK(werte->spezialMagazin.schadenFaktor == doctest::Approx(1.37f));
    CHECK(werte->feld.cooldownAdrenalin == doctest::Approx(150.0f));
    CHECK(ks.sentry.dauer == doctest::Approx(45.0f));
    CHECK(ks.sentry.schuss == 120);
    CHECK(ks.drohnen.anzahl == 3);
    CHECK(ks.napalm.dauer == doctest::Approx(12.0f));
    CHECK(ks.juggernaut.munition == 300); // Welle 2 juggernaut: Ammar #37 (vorher 250)
    CHECK(ks.stoerImpuls.debuffDauer == doctest::Approx(15.0f));
    for (int i = 0; i < FELD_ANZAHL; ++i) {
        CHECK(feldCooldownSekunden(werte->feld, static_cast<FeldAusruestungArt>(i)) >= 1.0f);
    }

    // Freischalt-Level: alte Einträge unverändert frei, neue später.
    const FortschrittWerte& fw = werte->fortschritt;
    CHECK(fw.feldAbLevel[0] == 1);
    CHECK(fw.feldAbLevel[1] == 9);
    for (int i = 2; i < FELD_ANZAHL; ++i) CHECK(fw.feldAbLevel[static_cast<std::size_t>(i)] > 1);
    for (int i = 0; i < 3; ++i) CHECK(fw.killstreakAbLevel[static_cast<std::size_t>(i)] == 1);
    for (int i = 3; i < KILLSTREAK_ANZAHL; ++i) CHECK(fw.killstreakAbLevel[static_cast<std::size_t>(i)] > 1);

    // Ein frischer Spielstand (Level 1) darf die neuen Sachen noch nicht nutzen: wirksamesLoadout ersetzt sie.
    Fortschritt neu;
    CHECK_FALSE(killstreakFrei(*werte, neu, KillstreakArt::JuggernautAnzug));
    CHECK(killstreakFrei(*werte, neu, KillstreakArt::Uav));
    Loadout l;
    l.feld = FeldAusruestungArt::NotfallAdrenalin;
    l.killstreaks = {KillstreakArt::JuggernautAnzug, KillstreakArt::Napalm, KillstreakArt::Uav};
    const Loadout w = wirksamesLoadout(l, *werte, &neu);
    CHECK(w.feld == FeldAusruestungArt::Munitionskiste);
    for (KillstreakArt a : w.killstreaks) CHECK(killstreakFrei(*werte, neu, a));
    CHECK(w.killstreaks[2] == KillstreakArt::Uav);
    // Mit genug XP bleibt alles stehen.
    Fortschritt profi;
    profi.spielerXp = 100000000;
    const Loadout w2 = wirksamesLoadout(l, *werte, &profi);
    CHECK(w2.feld == FeldAusruestungArt::NotfallAdrenalin);
    CHECK(w2.killstreaks == l.killstreaks);
}

TEST_CASE("Grundgeruest Feld & Killserien: Werte-Pruefung meldet Gleichstand bei den Kill-Zahlen") {
    std::string spieler = liesDatei("spieler.toml");
    const std::string alt = "[ks_sentry]\nkills         = 7";
    const std::size_t pos = spieler.find(alt);
    REQUIRE(pos != std::string::npos);
    spieler.replace(pos, alt.size(), "[ks_sentry]\nkills         = 6"); // wie der Stör-Impuls
    std::string fehler;
    const std::string wellen = liesDatei("wellen.toml");
    const std::string perks = liesDatei("perks.toml");
    const std::string fortschritt = liesDatei("fortschritt.toml");
    const auto w = ladeWerteAusText(spieler, liesDatei("waffen.toml"), liesDatei("gegner.toml"),
                                    liesDatei("attachments.toml"), &fehler, &wellen, &perks, &fortschritt);
    CHECK_FALSE(w.has_value());
    CHECK(fehler.find("gleich viele Kills") != std::string::npos);
}

TEST_CASE("Grundgeruest Feld & Killserien: Protokoll v14 eigener Spieler, Mitspieler-Bits, Zaehler > 255") {
    PaketSnapshot snap;
    snap.serverTakt = 77;
    snap.wellen.phase = WellenPhase::Kampf;
    snap.spieler.feldArt = static_cast<std::uint8_t>(FeldAusruestungArt::NotfallAdrenalin);
    snap.spieler.killstreak = 300;
    snap.spieler.streakBereitMaske = 0x05;
    snap.spieler.feldNeu.spezialMagazinSchuss = 30;
    snap.spieler.feldNeu.adrenalinSchutzRest = 1.5f;
    snap.spieler.feldNeu.imHeilRing = true;
    snap.spieler.ksLuftschlag.napalmZielt = true;
    snap.spieler.ksLuftschlag.napalmZielGueltig = true;
    snap.spieler.ksLuftschlag.napalmZielOrt = {12.5f, 0.0f, -8.25f};
    snap.spieler.ksLuftschlag.napalmRichtung = 1.2f;
    snap.spieler.ksGeschuetz.sentryVorschau = true;
    snap.spieler.ksGeschuetz.vorschauFrei = true; // Welle 2 geschuetz: alle Felder in 1 Byte
    snap.spieler.ksGeschuetz.hinweis = KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL;
    snap.spieler.ksJuggernaut.anzugAktiv = true;
    snap.spieler.ksJuggernaut.munition = 250;
    snap.spieler.ksJuggernaut.panzerung = 600.0f;
    snap.spieler.ksJuggernaut.panzerungMax = 600.0f;
    snap.spieler.ksJuggernaut.anlauf = 1.0f;
    snap.spieler.ksJuggernaut.feuert = true; // Welle 2 juggernaut: Bit 1 im vorhandenen Flag-Byte (0 B mehr)
    snap.hatFeldKs = true;
    MitspielerZustand m;
    m.platz = 3;
    m.name = "Bravo";
    m.feldNeuBits = 3;
    m.ksLuftschlagBits = 1;
    m.ksGeschuetzBits = 2;
    m.ksJuggernautBits = 3;
    snap.mitspieler.push_back(m);

    const auto roh = packeSnapshot(snap);
    PaketSnapshot r;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), r));
    CHECK(r.spieler.feldArt == static_cast<std::uint8_t>(FeldAusruestungArt::NotfallAdrenalin));
    CHECK(r.spieler.killstreak == 300);
    CHECK(r.spieler.streakBereitMaske == 0x05);
    CHECK(r.spieler.feldNeu.spezialMagazinSchuss == 30);
    CHECK(r.spieler.feldNeu.adrenalinSchutzRest == doctest::Approx(1.5f));
    CHECK(r.spieler.feldNeu.imHeilRing);
    CHECK(r.spieler.ksLuftschlag.napalmZielt);
    CHECK(r.spieler.ksLuftschlag.napalmZielGueltig);
    CHECK(r.spieler.ksLuftschlag.napalmZielOrt.x == doctest::Approx(12.5f));
    CHECK(r.spieler.ksLuftschlag.napalmRichtung == doctest::Approx(1.2f).epsilon(0.001));
    CHECK(r.spieler.ksGeschuetz.sentryVorschau);
    CHECK(r.spieler.ksGeschuetz.vorschauFrei);
    CHECK(r.spieler.ksGeschuetz.hinweis == KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL);
    CHECK(r.spieler.ksJuggernaut.anzugAktiv);
    CHECK(r.spieler.ksJuggernaut.munition == 250);
    CHECK(r.spieler.ksJuggernaut.panzerung == doctest::Approx(600.0f));
    CHECK(r.spieler.ksJuggernaut.feuert); // Welle 2 juggernaut
    CHECK(r.hatFeldKs);
    REQUIRE(r.mitspieler.size() == 1);
    CHECK(r.mitspieler[0].feldNeuBits == 3);
    CHECK(r.mitspieler[0].ksLuftschlagBits == 1);
    CHECK(r.mitspieler[0].ksGeschuetzBits == 2);
    CHECK(r.mitspieler[0].ksJuggernautBits == 3);

    // Ohne Wirkung kosten die Gruppen-Blöcke nichts außer dem einen flags3-Byte.
    PaketSnapshot leer;
    leer.spieler.feldArt = 4;
    PaketSnapshot leerR;
    const auto rohLeer = packeSnapshot(leer);
    REQUIRE(entpackeSnapshot(rohLeer.data(), rohLeer.size(), leerR));
    CHECK(leerR.spieler.feldArt == 4);
    CHECK(leerR.spieler.feldNeu == FeldNeuSpieler{});
    CHECK(leerR.spieler.ksJuggernaut == KsJuggernautSpieler{});
    CHECK_FALSE(leerR.hatFeldKs);
}

TEST_CASE("Grundgeruest Feld & Killserien: schlimmster 10-Spieler-Boss-Snapshot mit allen neuen Feldern < 1350 B") {
    PaketSnapshot snap;
    snap.serverTakt = 9001;
    snap.bestaetigteSeq = 9000;
    snap.wellen.phase = WellenPhase::Kampf;
    snap.wellen.welle = 10;
    snap.wellen.risikoAngebot = WellenRisiko::OhneRegeneration;
    snap.wellen.risikoAktiv = WellenRisiko::MehrSpezialisten;
    snap.wellen.risikoAngenommen = true;
    snap.wellen.risikoStimmenMaske = static_cast<std::uint16_t>((1u << 0) | (1u << 5) | (1u << 8) | (1u << 9));
    snap.wellen.risikoBenoetigt = 6;
    snap.waffenAnzahl = 3;
    for (int p = 1; p < MAX_KOOP_SPIELER; ++p) {
        MitspielerZustand m;
        m.platz = p;
        m.name = "Team" + std::to_string(p);
        m.ort = {static_cast<float>(p) * 2.0f, 0.0f, -3.0f};
        m.tempo = {1.5f, 0.0f, -0.5f};
        m.gesundheit = 150.0f;
        m.gesundheitMax = 150.0f;
        m.panzerung = 180.0f;
        m.panzerungMax = 180.0f;
        m.ersatzPlatten = 3;
        m.kills = p * 7;
        m.pingMs = 20 + p;
        m.aktiv = true;
        m.feldNeuBits = 3;
        m.ksLuftschlagBits = 1;
        m.ksGeschuetzBits = 1;
        m.ksJuggernautBits = 3;
        snap.mitspieler.push_back(m);
    }
    for (std::uint16_t i = 0; i < 25; ++i) {
        PaketSnapshot::GegnerEintrag ge;
        ge.index = i;
        ge.zustand.typ = (i == 0) ? GegnerTyp::KommandantVex : GegnerTyp::Soldat;
        ge.zustand.gesundheit = 120.0f;
        ge.zustand.figur.pos = {static_cast<float>(i), 0.0f, 10.0f};
        snap.gegner.push_back(ge);
    }
    snap.vex.aktiv = true;
    snap.vex.soldatIndex = 0;
    snap.vex.phase = 2;
    snap.vex.gesundheit = 60600.0f;
    snap.vex.gesundheitMax = 60600.0f;
    snap.vex.schild = 2400.0f;
    snap.vex.schildMax = 2400.0f;
    snap.vex.modulMaske = 0x0Fu;
    // Alle neuen Felder des eigenen Spielers gleichzeitig (in Wirklichkeit nie alle auf einmal).
    snap.spieler.feldArt = 2;
    snap.spieler.killstreak = 999;
    snap.spieler.feldNeu.spezialMagazinSchuss = 200;
    snap.spieler.feldNeu.adrenalinSchutzRest = 1.5f;
    snap.spieler.feldNeu.aufstehAnteil = 0.5f;
    snap.spieler.feldNeu.imHeilRing = true;
    snap.spieler.ksLuftschlag.napalmZielt = true;
    snap.spieler.ksGeschuetz.sentryVorschau = true;
    snap.spieler.ksGeschuetz.vorschauFrei = true; // Welle 2 geschuetz: weiter genau 1 Byte
    snap.spieler.ksGeschuetz.hinweis = KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL;
    snap.spieler.ksJuggernaut.anzugAktiv = true;
    snap.spieler.ksJuggernaut.munition = 250;
    snap.spieler.ksJuggernaut.panzerung = 600.0f;
    snap.spieler.ksJuggernaut.panzerungMax = 600.0f;
    snap.spieler.ksJuggernaut.anlauf = 1.0f;
    snap.spieler.ksJuggernaut.rest = 30.0f;
    snap.spieler.ksJuggernaut.feuert = true; // Welle 2 juggernaut: kein Byte mehr (Bit im Flag-Byte)
    snap.hatFeldKs = true;

    const auto roh = packeSnapshot(snap);
    MESSAGE("Protokoll v14 10-Spieler-Boss-Snapshot (9 Mitspieler + 25 Gegner + VEX + alle neuen Felder): " << roh.size()
                                                                                                          << " Bytes");
    CHECK(roh.size() < 1350);
    PaketSnapshot r;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), r));
    CHECK(r.mitspieler.size() == 9);
    CHECK(r.spieler.killstreak == 999);
    CHECK(r.spieler.ksJuggernaut.rest == doctest::Approx(30.0f));
    CHECK(r.spieler.ksJuggernaut.feuert); // Welle 2 juggernaut
}

TEST_CASE("Grundgeruest Feld & Killserien: Paket FeldKsWelt im schlimmsten Fall (alle Listen voll) < 1350 B") {
    PaketFeldKsWelt p;
    p.serverTakt = 1234;
    FeldKsWelt& w = p.welt;
    CHECK(w.leer());
    for (std::size_t i = 0; i < MAX_SANITAETER_STATIONEN; ++i) {
        SanitaeterStation st;
        st.besitzer = static_cast<std::int8_t>(i);
        st.ort = {static_cast<float>(i), 0.0f, 2.0f};
        st.gier = 0.5f;
        st.alter = 3.0f;
        st.dauer = 19.0f;
        st.gesundheit = 250.0f;
        w.feld.stationen.push_back(st);
    }
    w.luftschlag.stoerImpulsAnflug = 1.2f;
    w.luftschlag.stoerImpulsRest = 15.0f;
    w.luftschlag.stoerImpulsBesitzer = 4;
    w.luftschlag.stoerMaske.assign(MAX_STOER_MASKE_BYTES, 0xFFu); // Welle 2 luftschlag: volle Gegner-Maske (256 Plätze)
    for (std::size_t i = 0; i < MAX_NAPALM_FLAECHEN; ++i) {
        NapalmFlaeche f;
        f.besitzer = static_cast<std::int8_t>(i);
        f.mitte = {10.0f, 0.0f, static_cast<float>(i) * 5.0f};
        f.richtung = -0.75f;
        f.laenge = 22.0f;
        f.breite = 6.0f;
        f.vorwarnung = 0.8f;
        f.alter = 4.0f;
        f.dauer = 12.0f;
        w.luftschlag.napalm.push_back(f);
    }
    for (std::size_t i = 0; i < MAX_SPIELER_SENTRIES; ++i) {
        SpielerSentry s;
        s.id = static_cast<std::uint16_t>(100 + i);
        s.besitzer = static_cast<std::int8_t>(i);
        s.ort = {-5.0f, 0.0f, static_cast<float>(i)};
        s.gier = 2.0f;
        s.neigung = -0.1f;
        s.gesundheit = 300.0f;
        s.gesundheitMax = 400.0f;
        s.munition = 120;
        s.rest = 40.0f;
        s.aufbauAnteil = 1.0f;
        s.zielGegner = 55;
        s.muendungsfeuer = 0.5f;
        w.geschuetz.sentries.push_back(s);
    }
    for (std::size_t i = 0; i < MAX_JAEGER_DROHNEN; ++i) {
        JaegerDrohne d;
        d.id = static_cast<std::uint16_t>(500 + i);
        d.besitzer = static_cast<std::int8_t>(i % 10);
        d.ort = {1.0f, 6.0f, static_cast<float>(i)};
        d.tempo = {0.0f, -2.0f, 14.0f};
        d.zielGegner = static_cast<std::int16_t>(i);
        d.phase = 2;
        d.alter = 3.3f;
        w.geschuetz.drohnen.push_back(d);
    }
    CHECK_FALSE(w.leer());

    const auto roh = packeFeldKsWelt(p);
    MESSAGE("Protokoll v14 FeldKsWelt-Paket im schlimmsten Fall (10 Stationen, Stör-Impuls, 6 Napalm, 10 Sentries, 15 Drohnen): "
            << roh.size() << " Bytes");
    CHECK(roh.size() < 1350);

    PaketFeldKsWelt r;
    REQUIRE(entpackeFeldKsWelt(roh.data(), roh.size(), r));
    CHECK(r.serverTakt == 1234);
    REQUIRE(r.welt.feld.stationen.size() == MAX_SANITAETER_STATIONEN);
    CHECK(r.welt.feld.stationen[3].ort.x == doctest::Approx(3.0f));
    CHECK(r.welt.feld.stationen[3].dauer == doctest::Approx(19.0f));
    CHECK(r.welt.luftschlag.stoerImpulsRest == doctest::Approx(15.0f));
    CHECK(r.welt.luftschlag.stoerImpulsBesitzer == 4);
    CHECK(r.welt.luftschlag.stoerMaske.size() == MAX_STOER_MASKE_BYTES); // Welle 2 luftschlag
    REQUIRE(r.welt.luftschlag.napalm.size() == MAX_NAPALM_FLAECHEN);
    CHECK(r.welt.luftschlag.napalm[2].laenge == doctest::Approx(22.0f));
    REQUIRE(r.welt.geschuetz.sentries.size() == MAX_SPIELER_SENTRIES);
    CHECK(r.welt.geschuetz.sentries[7].munition == 120);
    CHECK(r.welt.geschuetz.sentries[7].zielGegner == 55);
    REQUIRE(r.welt.geschuetz.drohnen.size() == MAX_JAEGER_DROHNEN);
    CHECK(r.welt.geschuetz.drohnen[9].tempo.z == doctest::Approx(14.0f));

    // Leere Welt: nur Kopf (Takt + Maske).
    PaketFeldKsWelt leer;
    const auto rohLeer = packeFeldKsWelt(leer);
    CHECK(rohLeer.size() == 6u);
}

TEST_CASE("Integration Feld & Killserien: Kill-Feed traegt die Killserien-Art ohne Protokoll-Wechsel und ohne Zusatz-Byte") {
    // Kill-Feed-Symbol (Board #35): Bei KillQuelle::Killstreak steht die KillstreakArt im vorhandenen Feld `waffe`
    // (i8 im Ereignis-Paket). Gleiche Paketgröße wie vorher (-1), Rundreise exakt, Protokoll bleibt v14.
    CHECK(NETZ_PROTOKOLL_VERSION == 15); // v15: Spieler-Profil (Aussehen im Hallo und LobbyZustand)
    PaketEreignis alt;
    alt.serverTakt = 77;
    KillMeldung km;
    km.quelle = KillQuelle::Killstreak;
    km.waffe = -1;
    km.gegner = GegnerTyp::Sniper;
    alt.killFeed.push_back(km);
    const std::size_t groesseAlt = packeEreignis(alt).size();
    for (const KillstreakArt art : {KillstreakArt::Moerserschlag, KillstreakArt::SpielerSentry, KillstreakArt::JaegerDrohnen,
                                    KillstreakArt::Napalm, KillstreakArt::JuggernautAnzug}) {
        PaketEreignis p = alt;
        p.killFeed[0].waffe = static_cast<int>(art);
        const auto roh = packeEreignis(p);
        CHECK(roh.size() == groesseAlt);
        PaketEreignis r;
        REQUIRE(entpackeEreignis(roh.data(), roh.size(), r));
        REQUIRE(r.killFeed.size() == 1u);
        CHECK(r.killFeed[0].quelle == KillQuelle::Killstreak);
        CHECK(r.killFeed[0].waffe == static_cast<int>(art));
    }
}

TEST_CASE("Integration Feld & Killserien: KoopServer Test-Option (--test-killserien-bereit / --test-gegner) fuer 2. Client") {
    auto werte = ladeTestWerte();
    KoopServer server(werte, true);
    CHECK_FALSE(server.testOptionen().killserienBereit);
    CHECK_FALSE(server.testOptionen().testGegner);
    server.setzeTestOptionen({true, true});

    std::string fehler;
    constexpr std::uint16_t TEST_PORT = 27976;
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);

    NetzClient host, gast;
    REQUIRE_MESSAGE(host.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);
    REQUIRE_MESSAGE(gast.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);

    bool hostRunde = false, gastRunde = false;
    bool hostSnapDa = false, gastSnapDa = false;
    int hostPlatz = -1, gastPlatz = -1;
    PaketSnapshot hostSnap, gastSnap;
    PaketFeldKsWelt hostFeldKs;
    bool hostHatFeldKs = false;
    std::uint32_t hostSeq = 1, gastSeq = 1;
    std::vector<NetzClient::Nachricht> msgs;

    auto pumpe = [&](NetzClient& c, const char* name, const char* bau, bool& runde, int& platz, PaketSnapshot& snap,
                     bool& snapDa, PaketFeldKsWelt* fkOut, bool* fkDa) {
        c.aktualisiere(msgs);
        for (const auto& m : msgs) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = name;
                h.loadoutText = bau;
                c.sende(packeHallo(h), true);
            } else if (m.art == NetzClient::Nachricht::Art::Paket) {
                if (m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    REQUIRE(entpackeWillkommen(m.daten.data(), m.daten.size(), wk));
                    REQUIRE(wk.angenommen);
                    platz = wk.eigenerPlatz;
                    PaketLobbyAktion a;
                    a.bereit = true;
                    c.sende(packeLobbyAktion(a), true);
                } else if (m.paketArt == PaketArt::RundeStart) {
                    runde = true;
                } else if (m.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(m.daten.data(), m.daten.size(), sn)) {
                        snap = std::move(sn);
                        snapDa = true;
                    }
                } else if (m.paketArt == PaketArt::FeldKsWelt && fkOut && fkDa) {
                    PaketFeldKsWelt fk;
                    if (entpackeFeldKsWelt(m.daten.data(), m.daten.size(), fk)) {
                        *fkOut = std::move(fk);
                        *fkDa = true;
                    }
                }
            }
        }
    };

    auto takt = [&](std::uint32_t gastTasten) {
        if (hostRunde) {
            PaketClientEingabe ce;
            ce.seq = hostSeq++;
            ce.eingabe.gier = PI;
            host.sende(packeClientEingabe(ce), false);
        }
        if (gastRunde) {
            PaketClientEingabe ce;
            ce.seq = gastSeq++;
            ce.eingabe.tasten = gastTasten;
            ce.eingabe.gier = PI;
            gast.sende(packeClientEingabe(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        pumpe(host, "Host", "primaer=sturmgewehr", hostRunde, hostPlatz, hostSnap, hostSnapDa, &hostFeldKs, &hostHatFeldKs);
        pumpe(gast, "Gast", "primaer=sturmgewehr;feld=sanitaeter_station;killstreaks=sentry,napalm,juggernaut_anzug",
              gastRunde, gastPlatz, gastSnap, gastSnapDa, nullptr, nullptr);
    };

    for (int i = 0; i < 400 && !(hostRunde && gastRunde && hostSnapDa && gastSnapDa); ++i) takt(0);
    REQUIRE(hostRunde);
    REQUIRE(gastRunde);
    REQUIRE(gastPlatz != hostPlatz);

    // Gast (Nicht-Host) bekommt sofort volle Feld-Ladung, alle 3 Killserien bereit und 5 stehende Test-Gegner.
    CHECK(gastSnap.spieler.streakBereitMaske == 0x7u);
    CHECK(gastSnap.spieler.feldLadung == doctest::Approx(1.0f));
    CHECK(gastSnap.gegner.size() == 5u);

    // Gast stellt Sanitäter-Station auf & wählt Geschütz (Aufstell-Modus), bestätigt dann per [LMB] -> Host sieht beides.
    for (int i = 0; i < 6; ++i) takt(TASTE_STREAK_1 | TASTE_FELD_AUSRUESTUNG);
    for (int i = 0; i < 6; ++i) takt(0);
    for (int i = 0; i < 6; ++i) takt(TASTE_FEUERN);
    for (int i = 0; i < 30; ++i) takt(0);

    REQUIRE(hostHatFeldKs);
    CHECK(hostFeldKs.welt.feld.stationen.size() == 1u);
    CHECK(hostFeldKs.welt.geschuetz.sentries.size() == 1u);
    CHECK((gastSnap.spieler.streakBereitMaske & 1u) == 0u);
    CHECK(gastSnap.spieler.feldLadung < 0.5f);

    gast.trenne();
    host.trenne();
    server.stoppe();
}
