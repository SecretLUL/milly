// Regressionstest zum Killserien-Fehler (Ammar, 29.11.2026: „Obwohl die Kills erreicht sind, kann man sie nicht nutzen“).
//
// Ursache: Jede Killserie ließ sich pro „Leben“ nur ein einziges Mal verdienen. Die Serie zählte nach dem Einsatz weiter
// (Anzeige z. B. „5/5“), der Platz wurde aber nie wieder bereit, bis man starb oder am Boden lag. Im Solo stirbt man
// im Wellen-Modus nur einmal (dann ist die Runde vorbei), also gab es jede Killserie praktisch nur einmal pro Runde.
// Geprüft wird offline (Spielkern allein), im Koop-Spielkern des Servers und echt über das Netz
// (lokaler KoopServer + Netz-Client auf 127.0.0.1, wie Ammars Online-Solo gegen den NAS-Server).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/coop_server.h"
#include "core/net.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte offeneWellenKarteKs() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return k;
}

int zaehleEreignis(const std::vector<Ereignis>& liste, EreignisArt art, int wert = -1) {
    int n = 0;
    for (const Ereignis& e : liste) n += (e.art == art && (wert < 0 || e.wert == wert)) ? 1 : 0;
    return n;
}

// Offline: Ein Messerstich von hinten tötet einen frisch gesetzten Soldaten; liefert die gesehenen
// KillstreakBereit-Ereignisse (nur die mit diesem Wert = KillstreakArt + 1, bei -1 alle).
int messerKillOffline(Spiel& spiel, const Werte& werte, int nummer, int bereitWert = -1) {
    const Vec3 ort{static_cast<float>((nummer % 6) * 3), 0.0f, 8.0f + static_cast<float>(nummer / 6) * 3.0f};
    const int g = spiel.setzeGegner(GegnerTyp::Soldat, ort, 0.0f);
    REQUIRE(g >= 0);
    spiel.versetzeSpieler(ort + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
    int bereit = 0;
    for (int t = 0; t < 2; ++t) {
        spiel.schritt({});
        bereit += zaehleEreignis(spiel.ereignisse(), EreignisArt::KillstreakBereit, bereitWert);
    }
    spiel.schritt({TASTE_MESSER, 0.0f, 0.0f});
    bereit += zaehleEreignis(spiel.ereignisse(), EreignisArt::KillstreakBereit, bereitWert);
    for (int t = 0; t < sekunden(werte.messer.dauer) + 3; ++t) {
        spiel.schritt({});
        bereit += zaehleEreignis(spiel.ereignisse(), EreignisArt::KillstreakBereit, bereitWert);
    }
    return bereit;
}

} // namespace

TEST_CASE("Killserien (Bugfix 29.11.2026): offline nach dem Einsatz erneut verdienen und nutzen (echte Kill-Zahlen)") {
    const auto werte = ladeTestWerte();
    const KillstreakWerte& ks = werte->killstreaks;
    const int nUav = ks.uavKills;
    REQUIRE(nUav > 0);

    Spiel spiel(offeneWellenKarteKs(), werte, 29);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    const std::array<KillstreakArt, KILLSTREAK_PLAETZE> plaetze = spiel.loadout().killstreaks;
    REQUIRE(plaetze[0] == KillstreakArt::Uav);

    // nUav Kills (Standard 5) -> UAV (Platz 0) bereit.
    int nummer = 0;
    for (int k = 0; k < nUav; ++k) messerKillOffline(spiel, *werte, nummer++);
    CHECK(spiel.zustand().spieler.killstreak == nUav);
    REQUIRE((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);

    // UAV einsetzen: Platz leer, Anzeige zählt von 0 neu (vorher: blieb für immer auf „5/5“ stehen).
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(zaehleEreignis(spiel.ereignisse(), EreignisArt::UavAktiv) == 1);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u);
    CHECK(killstreakFortschritt(spiel.zustand().spieler.killstreak, nUav) == 0);
    spiel.schritt({});

    // nUav weitere Kills: Die UAV muss wieder bereit sein.
    for (int k = 0; k < nUav; ++k) {
        messerKillOffline(spiel, *werte, nummer++);
        if (k + 1 < nUav) {
            CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u);
            CHECK(killstreakFortschritt(spiel.zustand().spieler.killstreak, nUav) == k + 1);
        }
    }
    const int serie = spiel.zustand().spieler.killstreak;
    CHECK(serie == 2 * nUav);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
    // Die anderen (noch nie benutzten) Plätze sind genau dann bereit, wenn ihre Kill-Zahl erreicht ist.
    for (int p = 1; p < KILLSTREAK_PLAETZE; ++p) {
        const int n = killstreakKills(ks, plaetze[static_cast<std::size_t>(p)]);
        const bool bereit = (spiel.zustand().spieler.streakBereitMaske & (1u << p)) != 0u;
        CHECK(bereit == (n > 0 && serie >= n));
    }

    // Erneut einsetzen geht.
    spiel.schritt({});
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(zaehleEreignis(spiel.ereignisse(), EreignisArt::UavAktiv) == 1);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u);

    // Wer eine bereite Serie hält, bekommt beim nächsten Vielfachen keine zweite (kein Stapeln, kein doppeltes Ereignis).
    for (int k = 0; k < nUav; ++k) messerKillOffline(spiel, *werte, nummer++);
    REQUIRE((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
    int uavBereitEv = 0;
    for (int k = 0; k < nUav; ++k) {
        uavBereitEv += messerKillOffline(spiel, *werte, nummer++, static_cast<int>(KillstreakArt::Uav) + 1);
    }
    CHECK(uavBereitEv == 0);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(zaehleEreignis(spiel.ereignisse(), EreignisArt::UavAktiv) == 1);

    // Tod setzt die Serie wie bisher auf 0 (bereite Plätze bleiben erhalten).
    spiel.setzeUnverwundbar(false);
    spiel.schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
    spiel.schritt({});
    CHECK(spiel.zustand().spieler.killstreak == 0);
}

TEST_CASE("Killserien (Bugfix 29.11.2026): Anzeige-Fortschritt x/N zaehlt nach jedem Vielfachen neu") {
    CHECK(killstreakFortschritt(0, 5) == 0);
    CHECK(killstreakFortschritt(3, 5) == 3);
    CHECK(killstreakFortschritt(5, 5) == 0);
    CHECK(killstreakFortschritt(7, 5) == 2);
    CHECK(killstreakFortschritt(7, 0) == 0);
    CHECK(killstreakFortschritt(-1, 5) == 0);
}

TEST_CASE("Killserien (Bugfix 29.11.2026): Kills des Moerserschlags zaehlen nicht fuer die Serie (kein Selbst-Aufladen)") {
    Werte w = *ladeTestWerte();
    w.killstreaks.uavKills = 1;
    w.killstreaks.moerserKills = 2;
    w.killstreaks.overdriveKills = 50;
    w.killstreaks.moerserVorwarnung = 0.4f;
    w.killstreaks.moerserDauer = 0.6f;
    w.killstreaks.moerserStreuung = 1.0f;
    const auto werte = std::make_shared<const Werte>(w);

    Spiel spiel(offeneWellenKarteKs(), werte, 31);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();

    messerKillOffline(spiel, *werte, 0);
    messerKillOffline(spiel, *werte, 1);
    REQUIRE(spiel.zustand().spieler.killstreak == 2);
    REQUIRE((spiel.zustand().spieler.streakBereitMaske & 2u) != 0u); // Mörser (Platz 1) bereit
    // UAV (Platz 0, 1 Kill) halten wir bereit; sie darf durch Mörser-Kills nicht „nachgeladen“ werden.
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    REQUIRE((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u);

    // Mörserschlag auf zwei Gegner (wie test_waves_events.cpp).
    const int ziel1 = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 18.0f}, PI);
    const int ziel2 = spiel.setzeGegner(GegnerTyp::Soldat, {0.8f, 0.0f, 18.5f}, PI);
    REQUIRE(ziel1 >= 0);
    REQUIRE(ziel2 >= 0);
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schritt({0, 0.0f, -0.09f});
    spiel.schritt({TASTE_STREAK_2, 0.0f, -0.09f});
    REQUIRE(spiel.zustand().spieler.moerserZielt);
    spiel.schritt({TASTE_FEUERN, 0.0f, -0.09f});
    int moerserKills = 0, feedMoerser = 0;
    for (int t = 0; t < sekunden(2.5f); ++t) {
        spiel.schritt({});
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art == FortschrittsEreignis::Art::Kill && fe.quelle == KillQuelle::Killstreak) ++moerserKills;
        }
    }
    // Kill-Feed (Integration, Board #35): Mörser-Kills tragen die Killserien-Art (Symbol „streak_moerser“).
    for (const KillMeldung& k : spiel.zustand().anzeige.killFeed) {
        feedMoerser += (k.quelle == KillQuelle::Killstreak && k.waffe == static_cast<int>(KillstreakArt::Moerserschlag)) ? 1 : 0;
    }
    CHECK(moerserKills == 2);
    CHECK(feedMoerser == 2);
    // Serie unverändert bei 2: weder UAV noch Mörser haben sich durch die eigenen Mörser-Kills wieder aufgeladen.
    CHECK(spiel.zustand().spieler.killstreak == 2);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 3u) == 0u);

    // Ein eigener Kill zählt wieder normal: Serie 3 -> UAV (1) wieder bereit, Mörser (2) noch nicht.
    messerKillOffline(spiel, *werte, 2);
    CHECK(spiel.zustand().spieler.killstreak == 3);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) == 0u);
}

TEST_CASE("Killserien (Bugfix 29.11.2026): Koop-Spielkern des Servers (Online-Solo) – erneut verdienen und nutzen") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.uavKills = 2;
    w->killstreaks.moerserKills = 30;
    w->killstreaks.overdriveKills = 40;

    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), w, 4711, lo);
    spiel.aktiviereKoop(true);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    spiel.stoppeWellen();

    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = true;
    std::array<Eingabe, MAX_KOOP_SPIELER> e{};
    e[0].gier = PI;
    spiel.schrittKoop(e, aktiv);
    const Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;

    auto messerKill = [&]() {
        const int g = spiel.setzeGegner(GegnerTyp::Soldat, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(g >= 0);
        e[0].tasten = TASTE_MESSER;
        spiel.schrittKoop(e, aktiv);
        e[0].tasten = 0;
        for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 6; ++t) spiel.schrittKoop(e, aktiv);
    };

    messerKill();
    messerKill();
    CHECK(spiel.zustandFuerSpieler(0).spieler.killstreak == 2);
    REQUIRE((spiel.zustandFuerSpieler(0).spieler.streakBereitMaske & 1u) != 0u);

    e[0].tasten = TASTE_STREAK_1;
    spiel.schrittKoop(e, aktiv);
    e[0].tasten = 0;
    CHECK(spiel.zustandFuerSpieler(0).wellen.uavRest > 0.0f);
    CHECK((spiel.zustandFuerSpieler(0).spieler.streakBereitMaske & 1u) == 0u);
    spiel.schrittKoop(e, aktiv);

    messerKill();
    messerKill();
    CHECK(spiel.zustandFuerSpieler(0).spieler.killstreak == 4);
    CHECK((spiel.zustandFuerSpieler(0).spieler.streakBereitMaske & 1u) != 0u);
}

TEST_CASE("Killserien (Bugfix 29.11.2026): echter Netz-Client gegen lokalen KoopServer – Killserien-Taste wirkt auch beim zweiten Mal") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.uavKills = 2;
    w->killstreaks.moerserKills = 30;
    w->killstreaks.overdriveKills = 40;

    KoopServer server(w, true);
    std::string fehler;
    constexpr std::uint16_t TEST_PORT = 27943;
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);
    NetzClient client;
    REQUIRE_MESSAGE(client.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);

    bool runde = false;
    int platz = -1;
    PaketSnapshot letzter;
    bool hatSnapshot = false;
    std::uint32_t seq = 1;
    std::vector<NetzClient::Nachricht> msgs;

    auto verarbeite = [&]() {
        client.aktualisiere(msgs);
        for (const auto& msg : msgs) {
            if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = "Ammar";
                h.loadoutText = "primary=assault_rifle";
                client.sende(packeHallo(h), true);
            } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
                if (msg.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    REQUIRE(entpackeWillkommen(msg.daten.data(), msg.daten.size(), wk));
                    REQUIRE(wk.angenommen);
                    platz = wk.eigenerPlatz;
                    PaketLobbyAktion a;
                    a.bereit = true;
                    client.sende(packeLobbyAktion(a), true);
                } else if (msg.paketArt == PaketArt::RundeStart) {
                    runde = true;
                } else if (msg.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn)) {
                        letzter = std::move(sn);
                        hatSnapshot = true;
                    }
                }
            }
        }
    };
    // Ein Takt: Eingabe senden, Server rechnet, Client liest.
    auto takt = [&](std::uint32_t tasten) {
        if (runde) {
            PaketClientEingabe ce;
            ce.seq = seq++;
            ce.eingabe.tasten = tasten;
            ce.eingabe.gier = PI;
            client.sende(packeClientEingabe(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        verarbeite();
    };

    for (int i = 0; i < 400 && !(runde && hatSnapshot); ++i) takt(0);
    REQUIRE(runde);
    REQUIRE(hatSnapshot);
    REQUIRE(platz >= 0);

    // Testaufbau auf dem Server (wie test_coop.cpp: Spieler unverwundbar, Gegner stehen still, keine Wellen).
    Spiel* sp = const_cast<Spiel*>(server.spiel());
    REQUIRE(sp != nullptr);
    sp->setzeUnverwundbar(true);
    sp->setzeGegnerStehen(true);
    sp->stoppeWellen();
    for (int i = 0; i < 10; ++i) takt(0);
    const Vec3 o0 = sp->zustandFuerSpieler(platz).spieler.ort;

    auto messerKill = [&]() {
        const int g = sp->setzeGegner(GegnerTyp::Soldat, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(g >= 0);
        takt(TASTE_MESSER);
        for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 12; ++t) takt(0);
    };
    auto wartenAufSnapshot = [&]() {
        for (int t = 0; t < 12; ++t) takt(0);
    };

    messerKill();
    messerKill();
    wartenAufSnapshot();
    CHECK(letzter.spieler.killstreak == 2);
    REQUIRE((letzter.spieler.streakBereitMaske & 1u) != 0u);

    // Killserien-Taste Platz 1 (TASTE_STREAK_1, Standard [5]) über das Netz: UAV läuft, Platz leer.
    takt(TASTE_STREAK_1);
    wartenAufSnapshot();
    CHECK(letzter.wellen.uavRest > 0.0f);
    CHECK((letzter.spieler.streakBereitMaske & 1u) == 0u);

    // Zwei weitere Kills: Der Client sieht die UAV wieder bereit und kann sie erneut auslösen.
    messerKill();
    messerKill();
    wartenAufSnapshot();
    CHECK(letzter.spieler.killstreak == 4);
    CHECK((letzter.spieler.streakBereitMaske & 1u) != 0u);
    takt(TASTE_STREAK_1);
    wartenAufSnapshot();
    CHECK((letzter.spieler.streakBereitMaske & 1u) == 0u);

    client.trenne();
    server.stoppe();
}

TEST_CASE("Killserien (Integration, Ammar #32): Auslösen von UAV, Mörser und Overdrive gibt kein XP mehr") {
    // Vorher gab es beim Auslösen fest +50/75/100 XP (XpArt::Killstreak + Fortschritt „TeamBonus“). Ammar: „Auslösen
    // sollte gar kein XP geben.“ Kills durch Killserien geben weiter Punkte und XP (prüft der Mörser-Test oben).
    const auto werte = ladeTestWerte();
    Loadout lo;
    lo.killstreaks = {KillstreakArt::Uav, KillstreakArt::Moerserschlag, KillstreakArt::Overdrive};
    Spiel spiel(offeneWellenKarteKs(), werte, 31, lo);
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.schritt({});
    const int xpVorher = spiel.zustand().anzeige.xpGesamt;
    const std::size_t xpAnzeigenVorher = spiel.zustand().anzeige.xp.size();
    spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x7u;

    int teamBonusXp = 0, uav = 0, moerser = 0, overdrive = 0;
    auto takt = [&](std::uint32_t tasten) {
        spiel.schritt({tasten, 0.0f, -0.6f}); // Blick schräg nach unten: der Mörser findet Boden
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art == FortschrittsEreignis::Art::TeamBonus) teamBonusXp += fe.xp;
        }
        uav += zaehleEreignis(spiel.ereignisse(), EreignisArt::UavAktiv);
        moerser += zaehleEreignis(spiel.ereignisse(), EreignisArt::MoerserAnflug);
        overdrive += zaehleEreignis(spiel.ereignisse(), EreignisArt::OverdriveAktiv);
    };
    takt(0);
    takt(TASTE_STREAK_1); // UAV
    takt(0);
    takt(TASTE_STREAK_2); // Mörser: Zielgerät ziehen …
    for (int t = 0; t < 5; ++t) takt(0);
    takt(TASTE_FEUERN); // … und bestätigen
    for (int t = 0; t < 30; ++t) takt(0);
    takt(TASTE_STREAK_3); // Overdrive
    takt(0);

    CHECK(uav >= 1); // alle drei wurden wirklich ausgelöst
    CHECK(moerser >= 1);
    CHECK(overdrive >= 1);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 0x7u) == 0u);
    CHECK(spiel.zustand().anzeige.xpGesamt == xpVorher); // kein XP
    CHECK(teamBonusXp == 0);
    bool killstreakXp = false;
    const auto& xpListe = spiel.zustand().anzeige.xp;
    for (std::size_t i = xpAnzeigenVorher; i < xpListe.size(); ++i) killstreakXp |= xpListe[i].art == XpArt::Killstreak;
    CHECK_FALSE(killstreakXp);
}
