// Automatische Tests für Track C (Mega-Update v9):
// 1. Kontextsensitives Ping-System (Gegner-Tracking & Tod, Fass, Kiste, Beute, Weltgeometrie,
//    Sperrzeit & Ersetzen pro Spieler, Koop-Snapshot-v9-Roundtrip).
// 2. Am-Boden-Pistole / Last Stand im Koop (vorhandene Pistole vs. Spezialwaffe sichern & Ersatz-Glock,
//    Schießen/Nachladen/Kill am Boden, blockierte Bewegung/Granaten/Waffenwechsel, saubere Wiederherstellung beim Aufheben).
#include "kern/karte.h"
#include "kern/netz.h"
#include "kern/spiel.h"
#include "kern/werte.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <memory>
#include <string>

namespace {

std::shared_ptr<const milly::Werte> testWerte() {
    static std::shared_ptr<const milly::Werte> cache;
    if (!cache) {
        std::string fehler;
        auto w = milly::ladeWerte(std::string(MILLY_QUELLORDNER) + "/werte", &fehler);
        REQUIRE_MESSAGE(w.has_value(), fehler);
        cache = std::make_shared<const milly::Werte>(*w);
    }
    return cache;
}

void blickAuf(milly::Vec3 auge, milly::Vec3 ziel, float* gier, float* neigung) {
    const milly::Vec3 d = ziel - auge;
    const float horiz = std::hypot(d.x, d.z);
    *gier = std::atan2(d.x, d.z);
    *neigung = std::atan2(d.y, std::max(horiz, 1.0e-4f));
}

void spieleSpieler0ZuBoden(milly::Spiel& spiel, const std::array<bool, milly::MAX_KOOP_SPIELER>& aktiv) {
    std::array<milly::Eingabe, milly::MAX_KOOP_SPIELER> eing{};
    for (int gr = 0; gr < 5; ++gr) {
        eing[0].tasten = milly::TASTE_GRANATE;
        for (int t = 0; t < 210; ++t) {
            spiel.schrittKoop(eing, aktiv);
            if (spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) return;
        }
        eing[0].tasten = 0;
        spiel.schrittKoop(eing, aktiv);
        if (spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) return;
    }
}

void hebeSpieler0Auf(milly::Spiel& spiel, const std::array<bool, milly::MAX_KOOP_SPIELER>& aktiv) {
    std::array<milly::Eingabe, milly::MAX_KOOP_SPIELER> eing{};
    for (int t = 0; t < 90; ++t) {
        const milly::Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;
        const milly::Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;
        if (milly::laenge(o0 - o1) < 1.8f) break;
        eing[1].gier = std::atan2(o0.x - o1.x, o0.z - o1.z);
        eing[1].tasten = milly::TASTE_VOR;
        spiel.schrittKoop(eing, aktiv);
    }
    eing[1].tasten = milly::TASTE_PLATTE;
    for (int t = 0; t < 220; ++t) {
        spiel.schrittKoop(eing, aktiv);
        if (!spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
    }
}

} // namespace

TEST_CASE("Ping-System: Gegner-Tracking, Tod, Fass, Kiste, Beute, Weltgeometrie und Ersetzen pro Spieler") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 42, lo);
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(true);

    // Spieler auf eine freie Fläche setzen.
    const Vec3 spielerOrt{0.0f, 0.0f, 0.0f};
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    spiel.schritt(Eingabe{});
    const Vec3 auge = spiel.zustand().spieler.ort + Vec3{0.0f, spiel.zustand().spieler.augenhoehe, 0.0f};

    // 1. Gegner pingen -> erkennt PingArt::Gegner, verfolgt Bewegung, verschwindet beim Tod.
    const Vec3 gegnerStart{0.0f, 0.0f, 9.0f};
    const int gIdx = spiel.setzeGegner(GegnerTyp::Soldat, gegnerStart, PI);
    REQUIRE(gIdx >= 0);

    Eingabe e;
    blickAuf(auge, gegnerStart + Vec3{0.0f, 1.3f, 0.0f}, &e.gier, &e.neigung);
    e.tasten = TASTE_PING;
    spiel.schritt(e);

    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].art == PingArt::Gegner);
    CHECK(spiel.zustand().pings[0].zielIndex == gIdx);
    CHECK(spiel.zustand().pings[0].dauer == doctest::Approx(8.0f));
    bool hatPingEreignis = false;
    for (const Ereignis& ev : spiel.ereignisse()) {
        if (ev.art == EreignisArt::Ping && ev.wert == static_cast<int>(PingArt::Gegner)) hatPingEreignis = true;
    }
    CHECK(hatPingEreignis);

    // Bewegt sich der Gegner, wandert der Ping mit.
    const Vec3 ortVorher = spiel.zustand().pings[0].ort;
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(gIdx)].figur.pos = {3.5f, 0.0f, 11.0f};
    e.tasten = 0;
    spiel.schritt(e);
    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].ort.x == doctest::Approx(3.5f).epsilon(0.25));
    CHECK(laenge(spiel.zustand().pings[0].ort - ortVorher) > 2.5f);

    // Stirbt der verfolgte Gegner, wird der Ping sofort aufgeräumt.
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(gIdx)].lebt = false;
    spiel.schritt(e);
    CHECK(spiel.zustand().pings.empty());

    // Sperrzeit (0,5 s) abwarten.
    for (int t = 0; t < 35; ++t) spiel.schritt(e);

    // 2. Rotes Fass pingen -> PingArt::Fass.
    REQUIRE_FALSE(spiel.zustand().faesser.empty());
    spiel.zustandVeraenderbar().faesser[0].ort = {0.0f, 0.0f, 6.0f};
    spiel.zustandVeraenderbar().faesser[0].steht = true;
    blickAuf(auge, {0.0f, 0.45f, 6.0f}, &e.gier, &e.neigung);
    e.tasten = TASTE_PING;
    spiel.schritt(e);
    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].art == PingArt::Fass);

    // Sperrzeit greift: sofortiger zweiter Ping-Druck ersetzt noch nichts.
    e.tasten = 0;
    spiel.schritt(e);
    blickAuf(auge, {0.0f, 0.0f, -6.0f}, &e.gier, &e.neigung);
    e.tasten = TASTE_PING;
    spiel.schritt(e);
    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].art == PingArt::Fass);

    // Nach Ablauf der Sperrzeit: Kiste pingen ersetzt den alten Ping desselben Spielers -> weiterhin genau 1 Ping.
    e.tasten = 0;
    for (int t = 0; t < 35; ++t) spiel.schritt(e);
    WeltObjekt kiste;
    kiste.art = WeltObjektArt::Munitionskiste;
    kiste.ort = {-4.0f, 0.0f, 5.0f};
    spiel.zustandVeraenderbar().weltObjekte.push_back(kiste);
    blickAuf(auge, {-4.0f, 0.35f, 5.0f}, &e.gier, &e.neigung);
    e.tasten = TASTE_PING;
    spiel.schritt(e);
    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].art == PingArt::Kiste);

    // 4. Beute pingen -> PingArt::Beute.
    e.tasten = 0;
    for (int t = 0; t < 35; ++t) spiel.schritt(e);
    Beute drop;
    drop.art = BEUTE_PLATTE;
    drop.ort = {4.0f, 0.0f, 5.0f};
    drop.seltenheit = BeuteSeltenheit::Episch;
    spiel.zustandVeraenderbar().beute.push_back(drop);
    blickAuf(auge, {4.0f, 0.28f, 5.0f}, &e.gier, &e.neigung);
    e.tasten = TASTE_PING;
    spiel.schritt(e);
    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].art == PingArt::Beute);

    // 5. Weltgeometrie (Boden) pingen -> PingArt::Ort.
    e.tasten = 0;
    for (int t = 0; t < 35; ++t) spiel.schritt(e);
    blickAuf(auge, {0.0f, 0.0f, -6.0f}, &e.gier, &e.neigung);
    e.tasten = TASTE_PING;
    spiel.schritt(e);
    REQUIRE(spiel.zustand().pings.size() == 1);
    CHECK(spiel.zustand().pings[0].art == PingArt::Ort);
    CHECK(spiel.zustand().pings[0].dauer == doctest::Approx(10.0f));
    CHECK(spiel.zustand().pings[0].ort.y == doctest::Approx(0.06f).epsilon(0.25));
}

TEST_CASE("Ping-System: Koop-Snapshot v9 Roundtrip erhaelt mehrere Spieler-Pings exakt") {
    using namespace milly;
    PaketSnapshot snap;
    snap.serverTakt = 512;
    snap.pings.push_back({PingArt::Gegner, 0, {12.5f, 1.7f, -4.0f}, 7, 1.2f, 8.0f});
    snap.pings.push_back({PingArt::Fass, 1, {-3.0f, 1.0f, 8.2f}, 2, 0.5f, 10.0f});
    snap.pings.push_back({PingArt::Kiste, 2, {1.0f, 0.6f, 2.0f}, -1, 2.0f, 10.0f});
    snap.pings.push_back({PingArt::Beute, 3, {0.0f, 0.4f, -9.5f}, -1, 0.1f, 10.0f});

    const auto bytes = packeSnapshot(snap);
    PaketSnapshot gelesen;
    REQUIRE(entpackeSnapshot(bytes.data(), bytes.size(), gelesen));
    REQUIRE(gelesen.pings.size() == 4);
    CHECK(gelesen.pings[0].art == PingArt::Gegner);
    CHECK(gelesen.pings[0].spieler == 0);
    CHECK(gelesen.pings[0].zielIndex == 7);
    CHECK(gelesen.pings[0].ort.x == doctest::Approx(12.5f).epsilon(0.1));
    CHECK(gelesen.pings[1].art == PingArt::Fass);
    CHECK(gelesen.pings[1].spieler == 1);
    CHECK(gelesen.pings[2].art == PingArt::Kiste);
    CHECK(gelesen.pings[2].spieler == 2);
    CHECK(gelesen.pings[3].art == PingArt::Beute);
    CHECK(gelesen.pings[3].spieler == 3);
}

TEST_CASE("Am-Boden-Pistole im Koop: vorhandene Pistole ziehen, Gegner toeten, Einschraenkungen & Wiederherstellung") {
    using namespace milly;
    auto werte = std::make_shared<Werte>(*testWerte());
    werte->handgranate.splitterAnzahl = 5;
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;
    lo.sekundaer = WaffenKlasse::Deagle;

    Spiel spiel(baueIndustriegelaende(), werte, 77, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel.stoppeWellen();

    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    // Spieler 1 kurz ein Stück beiseite laufen lassen, damit er außerhalb der Selbst-Granate bleibt.
    eing[1].tasten = TASTE_RECHTS;
    for (int t = 0; t < 15; ++t) spiel.schrittKoop(eing, aktiv);
    eing[1].tasten = 0;

    REQUIRE(spiel.zustandFuerSpieler(0).aktiveWaffe == 0);
    REQUIRE(spiel.zustandFuerSpieler(0).waffe.klasse == static_cast<int>(WaffenKlasse::Sturmgewehr));

    // Spieler 0 geht zu Boden -> zieht sofort seine vorhandene Deagle in Platz 1!
    spieleSpieler0ZuBoden(spiel, aktiv);
    const SpielZustand zDown = spiel.zustandFuerSpieler(0);
    REQUIRE(zDown.spieler.amBodenLiegt);
    CHECK(zDown.aktiveWaffe == 1);
    CHECK(zDown.waffe.klasse == static_cast<int>(WaffenKlasse::Deagle));
    // Mitspieler sieht am Boden ebenfalls die Pistole als aktive Waffe.
    const SpielZustand z1 = spiel.zustandFuerSpieler(1);
    REQUIRE(z1.mitspieler.size() == 1);
    CHECK(z1.mitspieler[0].amBodenLiegt);
    CHECK(z1.mitspieler[0].aktiveWaffeKlasse == static_cast<int>(WaffenKlasse::Deagle));

    // Kriechen (~1,35 m/s) ist am Boden erlaubt; Sprint, Springen, Granaten und Waffenwechsel bleiben blockiert!
    const Vec3 ortAmBoden = zDown.spieler.ort;
    const int granatenVorher = zDown.spieler.splitterGranaten;
    eing[0].tasten = TASTE_VOR | TASTE_SPRINTEN | TASTE_SPRINGEN | TASTE_WAFFE_1 | TASTE_GRANATE;
    for (int t = 0; t < 20; ++t) spiel.schrittKoop(eing, aktiv);
    const SpielZustand zBlock = spiel.zustandFuerSpieler(0);
    const float kriechWeg = laenge(zBlock.spieler.ort - ortAmBoden);
    CHECK(kriechWeg > 0.15f);
    CHECK(kriechWeg < 0.75f);
    CHECK(zBlock.spieler.sprintAnteil == doctest::Approx(0.0f));
    CHECK(zBlock.aktiveWaffe == 1);
    CHECK(zBlock.waffe.klasse == static_cast<int>(WaffenKlasse::Deagle));
    CHECK(zBlock.spieler.granateInHand == 0);
    CHECK(zBlock.spieler.splitterGranaten == granatenVorher);

    // Ping funktioniert auch am Boden!
    eing[0].tasten = TASTE_PING;
    spiel.schrittKoop(eing, aktiv);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).pings.empty());

    // Am Boden mit der Pistole auf einen nahen Gegner zielen, schießen und töten!
    const Vec3 gOrt = zBlock.spieler.ort + Vec3{0.0f, 0.0f, 4.5f};
    const int gIdx = spiel.setzeGegner(GegnerTyp::Soldat, gOrt, PI);
    REQUIRE(gIdx >= 0);
    spiel.setzeGegnerStehen(true);
    const int killsVorher = spiel.zustandFuerSpieler(0).anzeige.kills;
    const int xpVorher = spiel.zustandFuerSpieler(0).anzeige.xpGesamt;
    const int muniVorher = spiel.zustandFuerSpieler(0).waffe.munition;

    const Vec3 augeDown = zBlock.spieler.ort + Vec3{0.0f, 0.65f, 0.0f};
    blickAuf(augeDown, gOrt + Vec3{0.0f, 1.25f, 0.0f}, &eing[0].gier, &eing[0].neigung);
    for (int schuss = 0; schuss < 8; ++schuss) {
        eing[0].tasten = TASTE_ZIELEN | TASTE_FEUERN;
        spiel.schrittKoop(eing, aktiv);
        eing[0].tasten = TASTE_ZIELEN;
        for (int w = 0; w < 20; ++w) spiel.schrittKoop(eing, aktiv);
        if (!spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].lebt) break;
    }
    const SpielZustand zNachKill = spiel.zustandFuerSpieler(0);
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].lebt);
    CHECK(zNachKill.waffe.munition < muniVorher);
    CHECK(zNachKill.anzeige.kills == killsVorher + 1);
    CHECK(zNachKill.anzeige.xpGesamt > xpVorher);
    CHECK(zNachKill.spieler.amBodenLiegt); // bleibt am Boden bis zum Aufheben!

    // Aufheben durch Spieler 1 -> stellt ursprüngliche Primärwaffe (Sturmgewehr, Platz 0) wieder her.
    hebeSpieler0Auf(spiel, aktiv);
    const SpielZustand zAufgehoben = spiel.zustandFuerSpieler(0);
    REQUIRE_FALSE(zAufgehoben.spieler.amBodenLiegt);
    CHECK(zAufgehoben.aktiveWaffe == 0);
    CHECK(zAufgehoben.waffe.klasse == static_cast<int>(WaffenKlasse::Sturmgewehr));
}

TEST_CASE("Am-Boden-Pistole im Koop: Spezialwaffe (RPG-7/M32 GL) in Platz 1 sichern, Ersatz-Glock ziehen und wiederherstellen") {
    using namespace milly;
    auto werte = std::make_shared<Werte>(*testWerte());
    werte->handgranate.splitterAnzahl = 5;
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;
    lo.sekundaer = WaffenKlasse::Rpg;

    Spiel spiel(baueIndustriegelaende(), werte, 108, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel.stoppeWellen();

    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    eing[1].tasten = TASTE_RECHTS;
    for (int t = 0; t < 15; ++t) spiel.schrittKoop(eing, aktiv);
    eing[1].tasten = 0;

    // Vorher: Platz 1 enthält die RPG-7.
    REQUIRE(spiel.zustandFuerSpieler(0).waffenPlaetze[1].klasse == static_cast<int>(WaffenKlasse::Rpg));
    const int rpgMuniVorher = spiel.zustandFuerSpieler(0).waffenPlaetze[1].munition;
    const int rpgReserveVorher = spiel.zustandFuerSpieler(0).waffenPlaetze[1].reserve;

    // Spieler 0 geht zu Boden -> RPG-7 wird gesichert, Platz 1 bekommt eine Standard-Glock mit vollem Magazin + 2 Reserve-Magazinen!
    spieleSpieler0ZuBoden(spiel, aktiv);
    const SpielZustand zDown = spiel.zustandFuerSpieler(0);
    REQUIRE(zDown.spieler.amBodenLiegt);
    CHECK(zDown.aktiveWaffe == 1);
    CHECK(zDown.waffe.klasse == static_cast<int>(WaffenKlasse::Pistole));
    CHECK(zDown.waffe.munition == zDown.waffe.magazin);
    CHECK(zDown.waffe.magazin > 0);
    CHECK(zDown.waffe.reserve == zDown.waffe.magazin * 2);

    // Ein paar Schüsse mit der Ersatz-Glock abfeuern und nachladen.
    eing[0].tasten = TASTE_FEUERN;
    spiel.schrittKoop(eing, aktiv);
    eing[0].tasten = 0;
    for (int t = 0; t < 15; ++t) spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustandFuerSpieler(0).waffe.munition == zDown.waffe.magazin - 1);

    // Nach dem Aufheben durch Spieler 1: ursprüngliche Waffe (Sturmgewehr) in der Hand UND gesicherte RPG-7 in Platz 1 exakt wiederhergestellt!
    hebeSpieler0Auf(spiel, aktiv);
    const SpielZustand zAuf = spiel.zustandFuerSpieler(0);
    REQUIRE_FALSE(zAuf.spieler.amBodenLiegt);
    CHECK(zAuf.aktiveWaffe == 0);
    CHECK(zAuf.waffe.klasse == static_cast<int>(WaffenKlasse::Sturmgewehr));
    CHECK(zAuf.waffenPlaetze[1].klasse == static_cast<int>(WaffenKlasse::Rpg));
    CHECK(zAuf.waffenPlaetze[1].munition == rpgMuniVorher);
    CHECK(zAuf.waffenPlaetze[1].reserve == rpgReserveVorher);
}

TEST_CASE("Am-Boden-Messer-Bug (ShiShi): Mitten im Messerschwung zu Boden und Aufheben setzt Messer sauber auf 0") {
    using namespace milly;
    auto werte = std::make_shared<Werte>(*testWerte());
    werte->handgranate.splitterAnzahl = 5;
    werte->splitter.schaden = 1200.0f;
    werte->splitter.eigenschadenFaktor = 1.0f;
    werte->splitter.radius = 2.0f;
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;
    lo.sekundaer = WaffenKlasse::Pistole;

    Spiel spiel(baueIndustriegelaende(), werte, 141, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "ShiShi", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Retter", lo));
    spiel.stoppeWellen();

    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    // Retter kurz beiseite laufen lassen.
    eing[1].tasten = TASTE_RECHTS;
    for (int t = 0; t < 20; ++t) spiel.schrittKoop(eing, aktiv);
    eing[1].tasten = 0;

    // Spieler 0 kocht eine Granate fast bis zum Ende und wirft sie sich direkt vor die Füße.
    const int kochTakte = static_cast<int>(std::lround((werte->handgranate.zuender - 0.30f) * 60.0f));
    eing[0].neigung = -1.35f;
    eing[0].tasten = TASTE_GRANATE;
    for (int t = 0; t < kochTakte; ++t) spiel.schrittKoop(eing, aktiv);
    // Loslassen -> Granate landet vor den Füßen (~0,30 s Restzünder).
    eing[0].tasten = 0;
    for (int t = 0; t < 4; ++t) spiel.schrittKoop(eing, aktiv);

    // Jetzt mitten vor der Explosion einen Messerschwung starten!
    eing[0].neigung = 0.0f;
    eing[0].tasten = TASTE_MESSER;
    spiel.schrittKoop(eing, aktiv);
    eing[0].tasten = 0;
    bool hatteMesserAnteil = spiel.zustandFuerSpieler(0).spieler.messerAnteil > 0.0f;
    for (int t = 0; t < 45; ++t) {
        spiel.schrittKoop(eing, aktiv);
        if (!spiel.zustandFuerSpieler(0).spieler.amBodenLiegt && spiel.zustandFuerSpieler(0).spieler.messerAnteil > 0.0f) {
            hatteMesserAnteil = true;
        }
        if (spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
    }
    REQUIRE(hatteMesserAnteil);
    REQUIRE(spiel.zustandFuerSpieler(0).spieler.amBodenLiegt);
    // Sofort am Boden muss das Messer sauber abgebrochen sein!
    CHECK(spiel.zustandFuerSpieler(0).spieler.messerAnteil == doctest::Approx(0.0f));
    CHECK_FALSE(spiel.zustandFuerSpieler(0).spieler.messerAusgeruestet);

    // Nach dem Aufheben durch Spieler 1 bleiben messerAnteil == 0 & messerAusgeruestet == false, und LMB schießt normal!
    hebeSpieler0Auf(spiel, aktiv);
    const SpielZustand zAuf = spiel.zustandFuerSpieler(0);
    REQUIRE_FALSE(zAuf.spieler.amBodenLiegt);
    CHECK(zAuf.spieler.messerAnteil == doctest::Approx(0.0f));
    CHECK_FALSE(zAuf.spieler.messerAusgeruestet);

    const int schuesseVorher = zAuf.waffe.schussNummer;
    eing[0].tasten = TASTE_FEUERN;
    spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustandFuerSpieler(0).waffe.schussNummer == schuesseVorher + 1);
    CHECK(spiel.zustandFuerSpieler(0).spieler.messerAnteil == doctest::Approx(0.0f));
}

TEST_CASE("Am-Boden-Kriechen im Koop: Kriechen moeglich und pausiert waehrend aktivem Aufheben") {
    using namespace milly;
    auto werte = std::make_shared<Werte>(*testWerte());
    werte->handgranate.splitterAnzahl = 5;
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 152, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel.stoppeWellen();

    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    eing[1].tasten = TASTE_RECHTS;
    for (int t = 0; t < 20; ++t) spiel.schrittKoop(eing, aktiv);
    eing[1].tasten = 0;

    spieleSpieler0ZuBoden(spiel, aktiv);
    REQUIRE(spiel.zustandFuerSpieler(0).spieler.amBodenLiegt);

    // 1. Ohne aktives Aufheben kriecht Spieler 0 mit ~1,35 m/s (0,5 s -> ~0,675 m).
    const Vec3 startKriech = spiel.zustandFuerSpieler(0).spieler.ort;
    eing[0].tasten = TASTE_VOR;
    for (int t = 0; t < 30; ++t) spiel.schrittKoop(eing, aktiv);
    const float strecke = laenge(spiel.zustandFuerSpieler(0).spieler.ort - startKriech);
    CHECK(strecke > 0.35f);
    CHECK(strecke < 0.95f);

    // 2. Spieler 1 läuft heran und hält [E] (Aufheben aktiv) -> Spieler 0 friert trotz TASTE_VOR ein!
    eing[0].tasten = 0;
    for (int t = 0; t < 90; ++t) {
        const Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;
        const Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;
        if (laenge(o0 - o1) < 1.5f) break;
        eing[1].gier = std::atan2(o0.x - o1.x, o0.z - o1.z);
        eing[1].tasten = TASTE_VOR;
        spiel.schrittKoop(eing, aktiv);
    }
    eing[1].tasten = TASTE_PLATTE;
    spiel.schrittKoop(eing, aktiv);
    spiel.schrittKoop(eing, aktiv);
    REQUIRE(spiel.zustandFuerSpieler(0).spieler.aufhebeFortschritt > 0.0f);

    const Vec3 ortBeimAufheben = spiel.zustandFuerSpieler(0).spieler.ort;
    eing[0].tasten = TASTE_VOR;
    for (int t = 0; t < 25; ++t) spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustandFuerSpieler(0).spieler.aufhebeFortschritt > 0.1f);
    CHECK(laenge(spiel.zustandFuerSpieler(0).spieler.ort - ortBeimAufheben) < 0.05f);
}

TEST_CASE("Koop-Wellenrisiko: Mehrheitsschwelle (> 50 %) sowie Beitritt und Verlassen mitten in der Pause") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 163, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "P0", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "P1", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(2, "P2", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(3, "P3", lo));

    spiel.testSetzeWellenPauseMitRisiko(1, WellenRisiko::MehrSpezialisten, false, 0.0f);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoBenoetigt == 3); // 4 Spieler -> Mehrheit = 3

    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = aktiv[1] = aktiv[2] = aktiv[3] = true;

    // P0 und P1 stimmen zu -> 2/3, noch NICHT angenommen!
    eing[0].tasten = TASTE_WELLEN_RISIKO;
    eing[1].tasten = TASTE_WELLEN_RISIKO;
    spiel.schrittKoop(eing, aktiv);
    eing[0].tasten = 0;
    eing[1].tasten = 0;
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoBenoetigt == 3);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoStimmenMaske == 0x03u);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen);

    // P4 und P5 treten mitten in der Pause bei (6 Spieler) -> Mehrheit steigt auf 4 (2/4, weiterhin nicht angenommen).
    REQUIRE(spiel.fuegeKoopSpielerHinzu(4, "P4", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(5, "P5", lo));
    aktiv[4] = aktiv[5] = true;
    spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoBenoetigt == 4);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen);

    // P2..P5 verlassen mitten in der Pause (nur noch 2 Spieler) -> Mehrheit sinkt auf 2, die 2 Stimmen reichen sofort!
    for (int p = 2; p <= 5; ++p) {
        spiel.entferneKoopSpieler(p);
        aktiv[static_cast<std::size_t>(p)] = false;
    }
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoBenoetigt == 2);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen);
}

TEST_CASE("Koop-KI Anti-Camping: Gegner verlaesst zu Boden gegangenen Spieler 0 und wechselt auf stehenden Spieler 1") {
    using namespace milly;
    auto werte = std::make_shared<Werte>(*testWerte());
    werte->handgranate.splitterAnzahl = 5;
    werte->splitter.schaden = 1200.0f;
    werte->splitter.eigenschadenFaktor = 1.0f;
    werte->splitter.radius = 0.8f;
    werte->stuermer.gesundheit = 5000.0f;
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 174, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Boden", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Stehend", lo));
    spiel.stoppeWellen();

    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    // Spieler 1 deutlich weg vom späteren Down-Ort laufen lassen (~16 m weit weg).
    eing[1].gier = 0.0f;
    eing[1].tasten = TASTE_VOR | TASTE_SPRINTEN;
    for (int t = 0; t < 160; ++t) spiel.schrittKoop(eing, aktiv);
    eing[1].tasten = 0;
    const Vec3 ort0Vorher = spiel.zustandFuerSpieler(0).spieler.ort;
    const Vec3 ort1 = spiel.zustandFuerSpieler(1).spieler.ort;
    REQUIRE(laenge(ort1 - ort0Vorher) > 12.0f);

    // Einen Stürmer direkt neben Spieler 0 setzen (ca. 3,5 m entfernt), sodass er Spieler 0 aktiv im Blick hat.
    const Vec3 richt01 = normiert(Vec3{ort1.x - ort0Vorher.x, 0.0f, ort1.z - ort0Vorher.z});
    const Vec3 gegnerStart = ort0Vorher + richt01 * 3.5f;
    const int gIdx = spiel.setzeGegner(GegnerTyp::Stuermer, gegnerStart, std::atan2(-richt01.x, -richt01.z));
    REQUIRE(gIdx >= 0);

    // Spieler 0 geht mit enger Selbst-Granate (Radius 1,2 m) zu Boden; Stürmer bleibt unverletzt am Leben!
    spieleSpieler0ZuBoden(spiel, aktiv);
    REQUIRE(spiel.zustandFuerSpieler(0).spieler.amBodenLiegt);
    REQUIRE_FALSE(spiel.zustandFuerSpieler(1).spieler.amBodenLiegt);
    REQUIRE(spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].lebt);
    const Vec3 ort0Boden = spiel.zustandFuerSpieler(0).spieler.ort;
    const float abstand1Start =
        laenge(spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].figur.pos - ort1);

    // 4 Sekunden (240 Takte) laufen lassen: Gegner darf Spieler 0 NICHT weiter becampen, sondern rückt ab Richtung Spieler 1!
    for (int t = 0; t < 240; ++t) spiel.schrittKoop(eing, aktiv);
    const Vec3 gPosNach = spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].figur.pos;
    const float abstand0Nach = laenge(Vec3{gPosNach.x - ort0Boden.x, 0.0f, gPosNach.z - ort0Boden.z});
    const float abstand1Nach = laenge(Vec3{gPosNach.x - ort1.x, 0.0f, gPosNach.z - ort1.z});
    CHECK(abstand0Nach > 6.5f);
    CHECK(abstand1Nach < abstand1Start - 3.0f);
}

TEST_CASE("Koop-Vorhersage: Nachladen wird durch Panzerplatte oder Messer sofort abgebrochen und synchronisiert") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;
    Spiel spiel(baueIndustriegelaende(), werte, 188, lo);
    spiel.stoppeWellen();

    // Waffe für Client-Vorhersage vorbereiten: 5 Schuss verbrauchen, Panzerung beschädigt, Ersatzplatten da.
    spiel.zustandVeraenderbar().spieler.panzerung = 0.0f;
    spiel.zustandVeraenderbar().spieler.panzerungMax = 180.0f;
    spiel.zustandVeraenderbar().spieler.ersatzPlatten = 2;

    Eingabe e{};
    e.tasten = TASTE_FEUERN;
    for (int t = 0; t < 35 && spiel.zustand().waffe.munition > 25; ++t) {
        spiel.schrittClientVorhersage(e);
    }
    const int munNachSchuss = spiel.zustand().waffe.munition;
    REQUIRE(munNachSchuss < 30);

    // 1. Nachladen starten -> laedtNach wird sofort true.
    e.tasten = TASTE_NACHLADEN;
    spiel.schrittClientVorhersage(e);
    REQUIRE(spiel.zustand().waffe.laedtNach);

    e.tasten = 0;
    for (int t = 0; t < 5; ++t) spiel.schrittClientVorhersage(e);
    REQUIRE(spiel.zustand().waffe.laedtNach);

    // 2. Taste E (Panzerplatte) während Nachladen -> Client bricht Nachladen sofort ab (kein heimliches Voll-Laden!).
    e.tasten = TASTE_PLATTE;
    spiel.schrittClientVorhersage(e);
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);

    // Selbst nach 120 Takten bleibt die Munition exakt bei munNachSchuss.
    for (int t = 0; t < 120; ++t) spiel.schrittClientVorhersage(e);
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.munition == munNachSchuss);

    // 3. Server-Snapshot mit laufender Platte (plattenAnteil > 0) blockiert/bricht Client-Nachladen ebenfalls ab.
    e.tasten = 0;
    spiel.schrittClientVorhersage(e);
    e.tasten = TASTE_NACHLADEN;
    spiel.schrittClientVorhersage(e);
    REQUIRE(spiel.zustand().waffe.laedtNach);
    spiel.zustandVeraenderbar().spieler.plattenAnteil = 0.25f;
    e.tasten = 0;
    spiel.schrittClientVorhersage(e);
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
    spiel.zustandVeraenderbar().spieler.plattenAnteil = 0.0f;

    // 4. synchronisiereClientNachladen heilt Desyncs sauber und lädt nach Restzeit zu Ende.
    spiel.synchronisiereClientNachladen(true, 0.5f, munNachSchuss);
    CHECK(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.munition == munNachSchuss);
    CHECK(spiel.zustand().waffe.nachladeAnteil == doctest::Approx(0.5f));

    for (int t = 0; t < 120; ++t) {
        spiel.schrittClientVorhersage(e);
        if (!spiel.zustand().waffe.laedtNach) break;
    }
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.munition > munNachSchuss);
}
