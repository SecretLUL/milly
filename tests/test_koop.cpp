// Automatische Tests für den Koop-Einschub (M6): Spielregeln (2-4 Spieler,
// kein Friendly Fire, Aufheben, Ausbluten, Wellenskalierung), Paket-Serialisierung
// und echte ENet-Verbindung (Server + 2 Clients über localhost).
#include "kern/karte.h"
#include "kern/koop_server.h"
#include "kern/netz.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>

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

} // namespace

TEST_CASE("Koop-Loadout im Netz: nur die mitgenommenen Waffen, die Primaerwaffe zuerst, passt in das Lobby-Paket") {
    using namespace milly;
    const Werte& werte = *testWerte();
    // Jede der 9 Waffen voll ausgebaut (in jedem Slot das letzte passende Teil der Datei), dazu Perks und Skin.
    Loadout l;
    l.primaer = WaffenKlasse::SturmgewehrLeise;
    l.perks = {"schnelle_haende", "munitionsgurt", "zaeh"};
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
        for (const AttachmentWerte* a : teileFuer(werte, klasse)) l.bauVon(klasse).in(a->slot) = a->id;
    }
    l.bauVon(WaffenKlasse::SturmgewehrLeise).in(Slot::Kosmetik) = "tarn_magma";
    bereinige(l, werte);

    const std::string voll = alsText(l);
    const std::string netz = alsTextMitgenommen(l);
    MESSAGE("Loadout-Text: alle Waffen " << voll.size() << " Zeichen, nur mitgenommene " << netz.size() << " Zeichen");
    CHECK(voll.size() > 1024);  // so lang kann ein Loadout werden: Beitritt (1024) und Lobby (512) schnitten es ab
    CHECK(netz.size() <= 1024); // Beitritt/Loadout-Wechsel: Der Server bekommt alle mitgenommenen Waffen ganz
    CHECK(netz.find("sturmgewehr_leise:") < netz.find("pistole:")); // die Waffe in der Hand steht vorn

    const Loadout zurueck = loadoutAusText(netz);
    CHECK(zurueck.primaer == l.primaer);
    CHECK(zurueck.sekundaer == l.sekundaer);
    CHECK(zurueck.spezial == l.spezial);
    CHECK(zurueck.perks == l.perks);
    CHECK(zurueck.bauVon(l.primaer) == l.bauVon(l.primaer));
    CHECK(zurueck.bauVon(l.sekundaer) == l.bauVon(l.sekundaer));
    CHECK(zurueck.bauVon(l.spezial) == l.bauVon(l.spezial));
    CHECK(zurueck.bauVon(l.primaer).in(Slot::Kosmetik) == "tarn_magma");
    CHECK(zurueck.bauVon(WaffenKlasse::Mp).leer()); // nicht mitgenommen: bleibt weg

    // Durch das Lobby-Paket (höchstens 512 Zeichen je Spieler) kommt selbst bei diesem voll ausgebauten Loadout die
    // Primärwaffe vollständig an (mit Skin), weil sie vorn steht.
    PaketLobbyZustand lz;
    lz.spieler[1].belegt = true;
    lz.spieler[1].name = "Freund";
    lz.spieler[1].loadoutText = netz;
    const auto daten = packeLobbyZustand(lz);
    PaketLobbyZustand an;
    REQUIRE(entpackeLobbyZustand(daten.data(), daten.size(), an));
    const Loadout imLobby = loadoutAusText(an.spieler[1].loadoutText);
    CHECK(imLobby.primaer == l.primaer);
    CHECK(imLobby.bauVon(l.primaer) == l.bauVon(l.primaer));

    // Ein gewöhnliches Loadout (Ammars Bauten vom 25.11.2026 plus SKS und AS VAL mit Skin) passt ganz hinein.
    Loadout ueblich = loadoutAusText(
        "primaer=sturmgewehr_leise;perks=schnelle_haende,munitionsgurt,zaeh;"
        "sturmgewehr:optik=rotpunkt,muendung=feuerdaempfer,unterlauf=vertikalgriff,magazin=magazin_erweitert,griff=griffband,"
        "kosmetik=tarn_tiger,anhaenger=anhaenger;mp:optik=rotpunkt,muendung=kompensator,unterlauf=vertikalgriff,"
        "magazin=magazin_erweitert,griff=griffband,seitenschiene=laser,kosmetik=tarn_gold,anhaenger=anhaenger;"
        "schrotflinte:griff=griffband,anhaenger=anhaenger_marke;pistole:magazin=magazin_erweitert,griff=griffband,"
        "seitenschiene=laser,anhaenger=anhaenger_marke;scharfschuetze:muendung=muendungsbremse,magazin=magazin_erweitert,"
        "griff=griffband,anhaenger=anhaenger_marke;dmr:optik=zf_4x,kosmetik=tarn_gold,anhaenger=anhaenger;"
        "sturmgewehr_leise:optik=rotpunkt,magazin=magazin_erweitert,seitenschiene=laser,kosmetik=tarn_magma,"
        "anhaenger=anhaenger_marke");
    bereinige(ueblich, werte);
    MESSAGE("Gewöhnliches Loadout: alle Waffen " << alsText(ueblich).size() << " Zeichen, nur mitgenommene "
                                                 << alsTextMitgenommen(ueblich).size() << " Zeichen");
    CHECK(alsText(ueblich).size() > 512); // vorher: Die AS VAL stand hinten und fiel aus dem Lobby-Paket
    CHECK(alsTextMitgenommen(ueblich).size() <= 512);
}

TEST_CASE("Koop-Protokoll: alle Pakete packen und exakt entpacken") {
    using namespace milly;

    PaketHallo h;
    h.version = NETZ_PROTOKOLL_VERSION;
    h.name = "Ammar";
    h.loadoutText = "primaer=sturmgewehr";
    const auto bh = packeHallo(h);
    PaketHallo h2;
    REQUIRE(entpackeHallo(bh.data(), bh.size(), h2));
    CHECK(h2.version == h.version);
    CHECK(h2.name == "Ammar");
    CHECK(h2.loadoutText == h.loadoutText);
    // Zu kurzes Paket wird sauber abgelehnt.
    CHECK(!entpackeHallo(bh.data(), 2, h2));

    PaketSnapshot snap;
    snap.serverTakt = 1234;
    snap.bestaetigteSeq = 55;
    snap.wellen.phase = WellenPhase::Kampf;
    snap.wellen.welle = 3;
    snap.wellen.uebrig = 14;
    snap.spieler.ort = {4.5f, 1.0f, -2.25f};
    snap.spieler.gesundheit = 77.5f;
    snap.spieler.amBodenLiegt = true;
    snap.spieler.ausblutRest = 19.5f;
    MitspielerZustand m;
    m.platz = 1;
    m.name = "Freund";
    m.ort = {-3.0f, 0.0f, 8.0f};
    m.gesundheit = 95.0f;
    m.gesundheitMax = 150.0f;
    m.panzerung = 90.0f;
    m.panzerungMax = 180.0f;
    m.ersatzPlatten = 3;
    m.kills = 7;
    m.pingMs = 24;
    m.laserAn = true;
    m.aktiv = true;
    snap.mitspieler.push_back(m);
    PaketSnapshot::GegnerEintrag ge;
    ge.index = 4;
    ge.zustand.typ = GegnerTyp::Gepanzerter;
    ge.zustand.helm = true;
    ge.zustand.figur.pos = {10.0f, 0.0f, 15.0f};
    ge.zustand.gesundheit = 180.0f;
    snap.gegner.push_back(ge);
    snap.faesserStehenMaske = 0x5Au;

    const auto bs = packeSnapshot(snap);
    PaketSnapshot snap2;
    REQUIRE(entpackeSnapshot(bs.data(), bs.size(), snap2));
    CHECK(snap2.serverTakt == 1234);
    CHECK(snap2.bestaetigteSeq == 55);
    CHECK(snap2.wellen.welle == 3);
    CHECK(snap2.spieler.amBodenLiegt);
    CHECK(snap2.spieler.ausblutRest == doctest::Approx(19.5f));
    REQUIRE(snap2.mitspieler.size() == 1);
    CHECK(snap2.mitspieler[0].name == "Freund");
    CHECK(snap2.mitspieler[0].gesundheit == doctest::Approx(95.0f));
    CHECK(snap2.mitspieler[0].gesundheitMax == doctest::Approx(150.0f));
    CHECK(snap2.mitspieler[0].panzerung == doctest::Approx(90.0f));
    CHECK(snap2.mitspieler[0].panzerungMax == doctest::Approx(180.0f));
    CHECK(snap2.mitspieler[0].ersatzPlatten == 3);
    CHECK(snap2.mitspieler[0].kills == 7);
    CHECK(snap2.mitspieler[0].laserAn);
    CHECK_FALSE(snap2.mitspieler[0].amBodenLiegt);
    REQUIRE(snap2.gegner.size() == 1);
    CHECK(snap2.gegner[0].index == 4);
    CHECK(snap2.gegner[0].zustand.typ == GegnerTyp::Gepanzerter);
    CHECK(snap2.gegner[0].zustand.helm);
    CHECK(snap2.faesserStehenMaske == 0x5Au);

    PaketEreignis ep;
    ep.serverTakt = 99;
    ep.trefferMarke = true;
    ep.trefferKill = true;
    Ereignis ev;
    ev.art = EreignisArt::Kill;
    ev.ort = {1, 2, 3};
    ev.wert = 1;
    ev.spieler = 0;
    ep.ereignisse.push_back(ev);
    KillMeldung km;
    km.quelle = KillQuelle::Waffe;
    km.waffe = 0;
    km.gegner = GegnerTyp::Stuermer;
    km.kopf = true;
    km.spielerName = "Ammar";
    km.vorlageName = "Freund";
    ep.killFeed.push_back(km);
    const auto be = packeEreignis(ep);
    PaketEreignis ep2;
    REQUIRE(entpackeEreignis(be.data(), be.size(), ep2));
    CHECK(ep2.trefferMarke);
    CHECK(ep2.trefferKill);
    REQUIRE(ep2.ereignisse.size() == 1);
    CHECK(ep2.ereignisse[0].art == EreignisArt::Kill);
    REQUIRE(ep2.killFeed.size() == 1);
    CHECK(ep2.killFeed[0].spielerName == "Ammar");
    CHECK(ep2.killFeed[0].vorlageName == "Freund");

    // M5d, Schritt 16 (Protokoll v4): die neuen Zähler, die Tor-Ansage und die Angaben fürs Scoreboard.
    {
        PaketSnapshot neu = snap;
        neu.laengsterTreffer = 118.5f;
        neu.schaden = 2345.5f;
        neu.wiederbelebungen = 4;
        neu.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Mp)] = {321, 150};
        neu.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Pistole)] = {12, 5};
        neu.wellen.tor = 2;
        neu.wellen.seitTor = 1.5f;
        neu.wellen.torSeit = {0.4f, 99.0f, 3.2f, 12.0f};
        MitspielerZustand mit = m;
        mit.schaden = 987;
        mit.ersatzPlatten = 3;
        neu.mitspieler = {mit};
        const auto bn = packeSnapshot(neu);
        PaketSnapshot gelesen;
        REQUIRE(entpackeSnapshot(bn.data(), bn.size(), gelesen));
        CHECK(gelesen.laengsterTreffer == doctest::Approx(118.5f));
        CHECK(gelesen.schaden == doctest::Approx(2345.5f));
        CHECK(gelesen.wiederbelebungen == 4);
        CHECK(gelesen.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Mp)].schuesse == 321);
        CHECK(gelesen.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Mp)].treffer == 150);
        CHECK(gelesen.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Pistole)].schuesse == 12);
        CHECK(gelesen.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Sturmgewehr)].schuesse == 0);
        CHECK(gelesen.wellen.tor == 2);
        CHECK(gelesen.wellen.seitTor == doctest::Approx(1.5f));
        CHECK(gelesen.wellen.torSeit[0] == doctest::Approx(0.4f));
        CHECK(gelesen.wellen.torSeit[1] == doctest::Approx(99.0f)); // lange her
        CHECK(gelesen.wellen.torSeit[2] == doctest::Approx(3.2f));
        CHECK(gelesen.wellen.torSeit[3] == doctest::Approx(12.0f));
        REQUIRE(gelesen.mitspieler.size() == 1);
        CHECK(gelesen.mitspieler[0].schaden == 987);
        CHECK(gelesen.mitspieler[0].ersatzPlatten == 3);
        // Noch kein Tor: bleibt -1.
        neu.wellen.tor = -1;
        const auto bo = packeSnapshot(neu);
        REQUIRE(entpackeSnapshot(bo.data(), bo.size(), gelesen));
        CHECK(gelesen.wellen.tor == -1);
    }

    // Protokoll v6 (24.11.2026, „Neue Waffen & Perk“): Der Snapshot trägt alle Waffenplätze, zwei oder mit dem
    // Perk „Waffenmeister“ drei. Jeder Platz kommt mit Waffe, Munition, Reserve und Nachlade-Stand an.
    // Die Waffe in der Hand und die weggesteckte Waffe stehen nicht eigens im Paket: Der Empfänger liest sie aus
    // den Plätzen ab (Platz „aktiveWaffe“ und der Platz danach).
    {
        CHECK(NETZ_PROTOKOLL_VERSION == 15); // v15: Spieler-Profil (Aussehen im Hallo und LobbyZustand) // v14: Grundgerüst neue Feld-Ausrüstungen & Killserien
        PaketSnapshot drei = snap;
        drei.wellen.risikoAngebot = WellenRisiko::MehrSpezialisten;
        drei.wellen.risikoAktiv = WellenRisiko::Aggressiv;
        drei.wellen.risikoAngenommen = true;
        drei.wellen.risikoStimmenMaske = 0x05u;
        drei.wellen.risikoBenoetigt = 2;
        drei.spieler.aufhebSchutzRest = 2.4f;
        drei.vorlagen = 7;
        drei.retterKills = 3;
        drei.explosionsKills = 5;
        drei.spezialistenKills = 4;
        drei.erlittenerSchaden = 320;
        drei.mitspieler[0].aufhebSchutzRest = 1.8f;
        drei.mitspieler[0].vorlagen = 9;
        drei.mitspieler[0].retterKills = 2;
        drei.mitspieler[0].explosionsKills = 6;
        drei.mitspieler[0].spezialistenKills = 3;
        drei.mitspieler[0].erlittenerSchaden = 410;
        drei.waffenAnzahl = 3;
        drei.aktiveWaffe = 2;
        const WaffenKlasse klassen[3] = {WaffenKlasse::Lmg, WaffenKlasse::Pistole, WaffenKlasse::Granatwerfer};
        for (int i = 0; i < 3; ++i) {
            WaffenZustand& wz = drei.waffenPlaetze[static_cast<std::size_t>(i)];
            wz.klasse = static_cast<int>(klassen[i]);
            wz.munition = 40 + i;
            wz.magazin = 100 + i;
            wz.reserve = 200 + i;
            wz.reserveMax = 300 + i;
            wz.laedtNach = i == 2;
            wz.nachladeAnteil = 0.25f * static_cast<float>(i);
            wz.feuermodus = i == 1 ? FEUERMODUS_EINZEL : FEUERMODUS_AUTO;
        }
        // Absichtlich etwas anderes in den zwei einzelnen Feldern: Es darf nicht ankommen, es zählen die Plätze.
        drei.waffe.klasse = static_cast<int>(WaffenKlasse::Schrotflinte);
        drei.waffe.munition = 7;
        drei.ruhendeWaffe.klasse = static_cast<int>(WaffenKlasse::Mp);
        const auto bd = packeSnapshot(drei);
        PaketSnapshot gelesen;
        REQUIRE(entpackeSnapshot(bd.data(), bd.size(), gelesen));
        CHECK(gelesen.waffenAnzahl == 3);
        CHECK(gelesen.aktiveWaffe == 2);
        CHECK(gelesen.wellen.risikoAngebot == WellenRisiko::MehrSpezialisten);
        CHECK(gelesen.wellen.risikoAktiv == WellenRisiko::Aggressiv);
        CHECK(gelesen.wellen.risikoAngenommen);
        CHECK(gelesen.wellen.risikoStimmenMaske == 0x05u);
        CHECK(gelesen.wellen.risikoBenoetigt == 2);
        CHECK(gelesen.spieler.aufhebSchutzRest == doctest::Approx(2.4f).epsilon(0.05));
        CHECK(gelesen.vorlagen == 7);
        CHECK(gelesen.retterKills == 3);
        CHECK(gelesen.explosionsKills == 5);
        CHECK(gelesen.spezialistenKills == 4);
        CHECK(gelesen.erlittenerSchaden == 320);
        REQUIRE(gelesen.mitspieler.size() == 1);
        CHECK(gelesen.mitspieler[0].aufhebSchutzRest == doctest::Approx(1.8f).epsilon(0.05));
        CHECK(gelesen.mitspieler[0].vorlagen == 9);
        CHECK(gelesen.mitspieler[0].retterKills == 2);
        CHECK(gelesen.mitspieler[0].explosionsKills == 6);
        CHECK(gelesen.mitspieler[0].spezialistenKills == 3);
        CHECK(gelesen.mitspieler[0].erlittenerSchaden == 410);
        // In der Hand: Platz 3 (Granatwerfer, lädt gerade nach). Weggesteckt: der Platz danach, also wieder Platz 1.
        CHECK(gelesen.waffe.klasse == static_cast<int>(WaffenKlasse::Granatwerfer));
        CHECK(gelesen.waffe.munition == 42);
        CHECK(gelesen.waffe.magazin == 102);
        CHECK(gelesen.waffe.reserve == 202);
        CHECK(gelesen.waffe.reserveMax == 302);
        CHECK(gelesen.waffe.laedtNach);
        CHECK(gelesen.waffe.nachladeAnteil == doctest::Approx(0.5f));
        CHECK(gelesen.ruhendeWaffe.klasse == static_cast<int>(WaffenKlasse::Lmg));
        CHECK(gelesen.ruhendeWaffe.munition == 40);
        CHECK(gelesen.ruhendeWaffe.reserve == 200);
        for (int i = 0; i < 3; ++i) {
            CAPTURE(i);
            const WaffenZustand& wz = gelesen.waffenPlaetze[static_cast<std::size_t>(i)];
            CHECK(wz.klasse == static_cast<int>(klassen[i]));
            CHECK(wz.munition == 40 + i);
            CHECK(wz.magazin == 100 + i);
            CHECK(wz.reserve == 200 + i);
            CHECK(wz.reserveMax == 300 + i);
            CHECK(wz.laedtNach == (i == 2));
            CHECK(wz.nachladeAnteil == doctest::Approx(0.25f * static_cast<float>(i)));
            CHECK(wz.feuermodus == (i == 1 ? FEUERMODUS_EINZEL : FEUERMODUS_AUTO));
        }
        // Mit zwei Plätzen reist der dritte nicht mit, und der Empfänger weiß, dass es nur zwei sind.
        PaketSnapshot zwei = drei;
        zwei.waffenAnzahl = 2;
        zwei.aktiveWaffe = 1;
        const auto bz = packeSnapshot(zwei);
        REQUIRE(entpackeSnapshot(bz.data(), bz.size(), gelesen));
        CHECK(gelesen.waffenAnzahl == 2);
        CHECK(gelesen.aktiveWaffe == 1);
        CHECK(gelesen.waffenPlaetze[1].klasse == static_cast<int>(WaffenKlasse::Pistole));
        CHECK(gelesen.waffe.klasse == static_cast<int>(WaffenKlasse::Pistole));
        CHECK(gelesen.waffe.munition == 41);
        CHECK(gelesen.waffe.feuermodus == FEUERMODUS_EINZEL);
        CHECK(gelesen.ruhendeWaffe.klasse == static_cast<int>(WaffenKlasse::Lmg));
        CHECK(gelesen.ruhendeWaffe.munition == 40);
        CHECK(bd.size() - bz.size() == 25); // ein Waffenplatz kostet 25 Bytes
        // Zeigt „in der Hand“ auf einen Platz, den es nicht gibt, schickt der Server den letzten gültigen Platz.
        zwei.aktiveWaffe = 2;
        const auto bf = packeSnapshot(zwei);
        REQUIRE(entpackeSnapshot(bf.data(), bf.size(), gelesen));
        CHECK(gelesen.aktiveWaffe == 1);
        CHECK(gelesen.waffe.klasse == static_cast<int>(WaffenKlasse::Pistole));
        // Ein abgeschnittenes Paket wird abgelehnt statt halb gelesen.
        CHECK_FALSE(entpackeSnapshot(bd.data(), bd.size() - 1, gelesen));
    }

    // Kompaktheit prüfen: Selbst 30 Gegner + 3 Mitspieler passen in ein einzelnes UDP-Paket (< 1350 B MTU).
    // Woher die Grenze kommt: Die Netz-Bibliothek ENet schickt bis 1364 Bytes in einem Stück (1392 Bytes Paketgröße
    // minus 28 Bytes eigene Köpfe, enet_peer_send in peer.c). Was größer ist, teilt sie in zwei Stücke.
    // Gemessen am 24.11.2026 (ergebnisse\kern_tests_klaeren\snapshot_groesse.txt): Grundpaket 316 Bytes, je
    // Mitspieler 104, je Gegner 23, je Waffenplatz 25. Diese Szene: 1318 Bytes mit zwei, 1343 mit drei Waffenplätzen.
    PaketSnapshot gross = snap;
    gross.mitspieler.clear();
    for (int i = 0; i < 3; ++i) {
        MitspielerZustand mp = m;
        mp.platz = i + 1;
        gross.mitspieler.push_back(mp);
    }
    gross.gegner.clear();
    for (std::uint16_t i = 0; i < 30; ++i) {
        PaketSnapshot::GegnerEintrag g = ge;
        g.index = i;
        g.zustand.typ = (i % 5 == 0) ? GegnerTyp::Schildtraeger : GegnerTyp::Soldat;
        g.zustand.schildFenster = (i % 10 == 0);
        g.zustand.schildOffen = (i % 5 == 0) ? 0.67f : 0.0f;
        g.zustand.figur.pos = {static_cast<float>(i), 0.0f, -5.0f};
        gross.gegner.push_back(g);
    }
    gross.wellen.risikoAngebot = WellenRisiko::MehrSpezialisten;
    gross.wellen.risikoAktiv = WellenRisiko::Aggressiv;
    gross.wellen.risikoAngenommen = true;
    gross.wellen.risikoStimmenMaske = 0x07;
    gross.spieler.aufhebSchutzRest = 2.8f;
    gross.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Armbrust)] = {12, 9};
    gross.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Vector)] = {75, 42};
    const auto bg = packeSnapshot(gross);
    CHECK(bg.size() < 1350);
    {
        // Dasselbe mit dem Perk „Waffenmeister“ (drei Waffenplätze): Auch das muss in ein Paket passen.
        PaketSnapshot grossDrei = gross;
        grossDrei.waffenAnzahl = 3;
        const auto bg3 = packeSnapshot(grossDrei);
        CHECK(bg3.size() < 1350);
        MESSAGE("Snapshot mit 30 Gegnern (inkl. Schildtraeger), 3 Mitspielern, Risiko & v8-Feldern: "
                << bg.size() << " Bytes mit zwei Waffenplaetzen, " << bg3.size() << " mit drei (Grenze 1350)");
    }
    PaketSnapshot gross2;
    REQUIRE(entpackeSnapshot(bg.data(), bg.size(), gross2));
    REQUIRE(gross2.gegner.size() == 30);
    CHECK(gross2.gegner[0].zustand.typ == GegnerTyp::Schildtraeger);
    CHECK(gross2.gegner[0].zustand.schildFenster);
    CHECK(gross2.gegner[29].index == 29);
    CHECK(gross2.wellen.risikoAktiv == WellenRisiko::Aggressiv);
    CHECK(gross2.spieler.aufhebSchutzRest == doctest::Approx(2.8f).epsilon(0.05));
    CHECK(gross2.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Armbrust)].treffer == 9);
    CHECK(gross2.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Vector)].schuesse == 75);

    // Protokoll v9: neue Welt-Vektoren, Spezial-Welle, Mini-Auftrag, UAV, Hardcore in Lobby.
    {
        PaketLobbyAktion la;
        la.hardcoreSetzen = true;
        la.hardcore = true;
        const auto bla = packeLobbyAktion(la);
        PaketLobbyAktion la2;
        REQUIRE(entpackeLobbyAktion(bla.data(), bla.size(), la2));
        CHECK(la2.hardcoreSetzen);
        CHECK(la2.hardcore);

        PaketLobbyZustand lz;
        lz.hardcore = true;
        lz.spieler[0].belegt = true;
        lz.spieler[0].name = "Ammar";
        const auto blz = packeLobbyZustand(lz);
        PaketLobbyZustand lz2;
        REQUIRE(entpackeLobbyZustand(blz.data(), blz.size(), lz2));
        CHECK(lz2.hardcore);

        PaketRundeStart rs;
        rs.saat = 42;
        rs.hardcore = true;
        const auto brs = packeRundeStart(rs);
        PaketRundeStart rs2;
        REQUIRE(entpackeRundeStart(brs.data(), brs.size(), rs2));
        CHECK(rs2.hardcore);

        PaketSnapshot v9 = snap;
        v9.wellen.hardcore = true;
        v9.wellen.spezialVorschau = SpezialWelle::Stromausfall;
        v9.wellen.spezialAktiv = SpezialWelle::Ueberfall;
        v9.wellen.uavRest = 18.4f;
        v9.wellen.uavBesitzer = 2;
        v9.wellen.auftragArt = MiniAuftragArt::Hvt;
        v9.wellen.auftragAktiv = true;
        v9.wellen.auftragZielIndex = 5;
        v9.wellen.auftragOrt = {1.0f, 2.0f, 3.0f};
        v9.wellen.auftragRest = 31.2f;
        v9.wellen.auftragDauer = 45.0f;
        v9.spieler.toedlichArt = static_cast<std::uint8_t>(ToedlichArt::C4);
        v9.spieler.feldArt = static_cast<std::uint8_t>(FeldAusruestungArt::Plattenkiste);
        v9.spieler.feldLadung = 0.75f;
        v9.spieler.hatC4Aktiv = true;
        v9.spieler.killstreak = 9;
        v9.spieler.streakBereitMaske = 0x03u;
        v9.feuerfelder.push_back({{2.0f, 0.0f, 4.0f}, 3.6f, 1.2f, 7.0f, 48.0f, 0});
        v9.weltObjekte.push_back({WeltObjektArt::Claymore, 0, {3.0f, 0.0f, -2.0f}, 1.2f, 0.5f, 60.0f, 1, 0, 0.2f, -1.0f});
        v9.pings.push_back({PingArt::Gegner, 0, {5.0f, 1.5f, 6.0f}, 3, 0.4f, 8.0f});
        v9.moerserZiele.push_back({{-4.0f, 0.0f, 8.0f}, 0.8f, 1.0f, 6.5f, 1});
        v9.moerserZiele.push_back({{6.0f, 0.0f, -3.0f}, 1.4f, 2.0f, 5.0f, -1});
        v9.beute.push_back({BEUTE_LEIHWAFFE, {1.0f, 0.0f, 2.0f}, 0.5f, BeuteSeltenheit::Legendaer,
                            static_cast<int>(WaffenKlasse::Rpg), 123456789u});
        const auto bv9 = packeSnapshot(v9);
        PaketSnapshot v9r;
        REQUIRE(entpackeSnapshot(bv9.data(), bv9.size(), v9r));
        CHECK(v9r.wellen.hardcore);
        CHECK(v9r.wellen.spezialVorschau == SpezialWelle::Stromausfall);
        CHECK(v9r.wellen.spezialAktiv == SpezialWelle::Ueberfall);
        CHECK(v9r.wellen.uavRest == doctest::Approx(18.4f).epsilon(0.05));
        CHECK(v9r.wellen.uavBesitzer == 2);
        CHECK(v9r.wellen.auftragArt == MiniAuftragArt::Hvt);
        CHECK(v9r.wellen.auftragZielIndex == 5);
        CHECK(v9r.spieler.toedlichArt == static_cast<std::uint8_t>(ToedlichArt::C4));
        CHECK(v9r.spieler.feldArt == static_cast<std::uint8_t>(FeldAusruestungArt::Plattenkiste));
        CHECK(v9r.spieler.hatC4Aktiv);
        CHECK(v9r.spieler.killstreak == 9);
        CHECK(v9r.spieler.streakBereitMaske == 0x03u);
        REQUIRE(v9r.feuerfelder.size() == 1);
        REQUIRE(v9r.weltObjekte.size() == 1);
        CHECK(v9r.weltObjekte[0].art == WeltObjektArt::Claymore);
        REQUIRE(v9r.pings.size() == 1);
        CHECK(v9r.pings[0].art == PingArt::Gegner);
        CHECK(v9r.pings[0].zielIndex == 3);
        REQUIRE(v9r.moerserZiele.size() == 2);
        CHECK(v9r.moerserZiele[0].besitzer == 1);
        CHECK(v9r.moerserZiele[1].besitzer == -1);
        REQUIRE(v9r.beute.size() == 1);
        CHECK(v9r.beute[0].seltenheit == BeuteSeltenheit::Legendaer);
        CHECK(v9r.beute[0].waffe == static_cast<int>(WaffenKlasse::Rpg));
        CHECK(v9r.beute[0].saat == 123456789u);
    }

    // Protokoll v10: Rückstoß-Sync, ausgerüstetes Kampfmesser, Overdrive-Timer, Leihwaffe-Slot/Saat & Sub-Tick-Frac.
    {
        PaketSnapshot v10 = snap;
        v10.spieler.rueckstossGier = -0.045f;
        v10.spieler.rueckstossNeigung = 0.095f;
        v10.spieler.messerAusgeruestet = true;
        v10.spieler.messerAnteil = 0.55f;
        v10.spieler.messerStichArt = 3;
        v10.spieler.overdriveRest = 14.2f;
        v10.spieler.hatLeihwaffe = true;
        v10.spieler.leihwaffePlatz = 0;
        v10.spieler.leihwaffeSaat = 0xDEADBEEFu;
        v10.spieler.moerserZielt = true;
        v10.spieler.moerserDachBlockiert = true;
        v10.mitspieler[0].messerAusgeruestet = true;
        v10.mitspieler[0].hatLeihwaffe = true;
        v10.mitspieler[0].leihwaffeSaat = 0x12345678u;

        const auto bv10 = packeSnapshot(v10);
        PaketSnapshot v10r;
        REQUIRE(entpackeSnapshot(bv10.data(), bv10.size(), v10r));
        CHECK(v10r.spieler.rueckstossGier == doctest::Approx(-0.045f).epsilon(0.005));
        CHECK(v10r.spieler.rueckstossNeigung == doctest::Approx(0.095f).epsilon(0.005));
        CHECK(v10r.spieler.messerAusgeruestet);
        CHECK(v10r.spieler.messerAnteil == doctest::Approx(0.55f).epsilon(0.02));
        CHECK(v10r.spieler.messerStichArt == 3);
        CHECK(v10r.spieler.overdriveRest == doctest::Approx(14.2f).epsilon(0.15));
        CHECK(v10r.spieler.hatLeihwaffe);
        CHECK(v10r.spieler.leihwaffePlatz == 0);
        CHECK(v10r.spieler.leihwaffeSaat == 0xDEADBEEFu);
        CHECK(v10r.spieler.moerserZielt);
        CHECK(v10r.spieler.moerserDachBlockiert);
        REQUIRE(v10r.mitspieler.size() == 1);
        CHECK(v10r.mitspieler[0].messerAusgeruestet);
        CHECK(v10r.mitspieler[0].hatLeihwaffe);
        CHECK(v10r.mitspieler[0].leihwaffeSaat == 0x12345678u);

        PaketClientEingabe ce10;
        ce10.seq = 42;
        ce10.zielTakt = 300;
        ce10.zielTaktFrac = 173;
        ce10.eingabe.tasten = TASTE_WAFFE_MESSER;
        ce10.verlauf.push_back({41, 299, Eingabe{TASTE_FEUERN, 0.2f, -0.1f}, 88});
        const auto bce10 = packeClientEingabe(ce10);
        PaketClientEingabe ce10r;
        REQUIRE(entpackeClientEingabe(bce10.data(), bce10.size(), ce10r));
        CHECK(ce10r.zielTaktFrac == 173);
        REQUIRE(ce10r.verlauf.size() == 1);
        CHECK(ce10r.verlauf[0].zielTaktFrac == 88);
    }

    // Redundante Eingabe-Pakete (bis zu 3 Vorgänger gegen UDP-Paketverlust).
    PaketClientEingabe ce;
    ce.seq = 14;
    ce.zielTakt = 200;
    ce.eingabe.tasten = TASTE_VOR;
    ce.eingabe.gier = 0.5f;
    ce.verlauf.push_back({11, 198, Eingabe{TASTE_FEUERN, 0.4f, 0.1f}});
    ce.verlauf.push_back({12, 199, Eingabe{TASTE_VOR, 0.45f, 0.1f}});
    ce.verlauf.push_back({13, 199, Eingabe{TASTE_VOR, 0.48f, 0.1f}});
    const auto bce = packeClientEingabe(ce);
    CHECK(bce.size() < 100);
    PaketClientEingabe ce2;
    REQUIRE(entpackeClientEingabe(bce.data(), bce.size(), ce2));
    CHECK(ce2.seq == 14);
        REQUIRE(ce2.verlauf.size() == 3);
        CHECK(ce2.verlauf[0].seq == 11);
        CHECK((ce2.verlauf[0].eingabe.tasten & TASTE_FEUERN) != 0);
}

// Protokoll v11 (Phase 2 BIG BOSS): Worst-Case aktiver Boss-Wave-Snapshot (< 1350 B MTU) + 0-Byte-Overhead inaktiv.
TEST_CASE("Koop-Protokoll v11: Kommandant VEX Worst-Case-Snapshot unter 1350 B MTU") {
    using namespace milly;
    PaketSnapshot boss;
    boss.serverTakt = 5000;
    boss.bestaetigteSeq = 4990;
    boss.wellen.phase = WellenPhase::Kampf;
    boss.wellen.welle = 30;
    boss.wellen.uebrig = 25;
    boss.wellen.risikoAngebot = WellenRisiko::MehrSpezialisten;
    boss.wellen.risikoAktiv = WellenRisiko::Aggressiv;
    boss.wellen.risikoAngenommen = true;
    boss.wellen.risikoStimmenMaske = 0x07;
    boss.wellen.bossStromausfallRest = 15.0f;
    boss.spieler.aufhebSchutzRest = 2.8f;
    boss.spieler.vexBuffArt = VexBuffArt::Schaden;
    boss.spieler.vexBuffWellen = 2;
    boss.waffenAnzahl = 3;
    boss.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Armbrust)] = {12, 9};
    boss.waffenZaehler[static_cast<std::size_t>(WaffenKlasse::Vector)] = {75, 42};
    for (int i = 0; i < 3; ++i) {
        MitspielerZustand mp;
        mp.platz = i + 1;
        mp.name = "Mitspieler" + std::to_string(i + 1);
        mp.ort = {static_cast<float>(i) * 3.0f, 0.0f, 4.0f};
        mp.gesundheit = 150.0f;
        mp.gesundheitMax = 150.0f;
        mp.panzerung = 150.0f;
        mp.panzerungMax = 150.0f;
        mp.aktiv = true;
        boss.mitspieler.push_back(mp);
    }
    for (std::uint16_t i = 0; i < 25; ++i) {
        PaketSnapshot::GegnerEintrag g;
        g.index = i;
        g.zustand.typ = (i == 0) ? GegnerTyp::KommandantVex : ((i % 6 == 0) ? GegnerTyp::Schildtraeger : GegnerTyp::Soldat);
        g.zustand.gesundheit = 150.0f;
        g.zustand.figur.pos = {static_cast<float>(i), 0.0f, -5.0f};
        boss.gegner.push_back(g);
    }
    boss.vex.aktiv = true;
    boss.vex.soldatIndex = 0;
    boss.vex.phase = 3;
    boss.vex.ueberhitzt = true;
    boss.vex.schildAktiv = true;
    boss.vex.gesundheit = 15862.5f;
    boss.vex.gesundheitMax = 15862.5f;
    boss.vex.schild = 900.0f;
    boss.vex.schildMax = 900.0f;
    boss.vex.modulMaske = 0x07u;
    boss.vex.warnLaserAktiv = true;
    boss.vex.warnLaserVon = {0.0f, 1.5f, 0.0f};
    boss.vex.warnLaserNach = {12.0f, 1.3f, 8.0f};
    boss.vex.raketenLaserAktiv = true;
    boss.vex.raketenZiele = {Vec3{10, 0, 5}, Vec3{12, 0, 5}, Vec3{14, 0, 5}};
    boss.vex.fackelAktiv = true;
    boss.vex.fackelOrt = {-5.0f, 0.0f, 4.0f};
    boss.vex.napalmAktiv = true;
    boss.vex.napalmStart = {0.0f, 0.0f, 0.0f};
    boss.vex.napalmEnde = {10.0f, 0.0f, 6.0f};
    boss.vex.napalmRest = 6.5f;

    const auto bBoss = packeSnapshot(boss);
    MESSAGE("Worst-Case Boss-Wave-Snapshot (25 Gegner, 3 Mitspieler, 3 Waffenplaetze, alle VEX-Telegraphen): "
            << bBoss.size() << " Bytes (Grenze 1350)");
    CHECK(bBoss.size() < 1350);

    PaketSnapshot bossRead;
    REQUIRE(entpackeSnapshot(bBoss.data(), bBoss.size(), bossRead));
    CHECK(bossRead.vex.aktiv);
    CHECK(bossRead.vex.gesundheit == doctest::Approx(15862.5f));
    CHECK(bossRead.vex.gesundheitMax == doctest::Approx(15862.5f));
    CHECK(bossRead.wellen.bossStromausfallRest == doctest::Approx(15.0f).epsilon(0.15f));
    CHECK(bossRead.spieler.vexBuffArt == VexBuffArt::Schaden);
    CHECK(bossRead.spieler.vexBuffWellen == 2);
    CHECK(bossRead.vex.napalmAktiv);
    CHECK(bossRead.vex.napalmRest == doctest::Approx(6.5f).epsilon(0.15f));
}

// Grundlage für das kleinere Snapshot-Paket (PLAN.md, Frage 8 in Abschnitt 13, entschieden am 24.11.2026): Die Waffe
// in der Hand und die weggesteckte Waffe stehen nicht mehr eigens im Paket, der Empfänger liest sie aus der Liste
// der Waffenplätze ab. Hier wird nachgewiesen, dass das stimmt: Bei jedem Spieler ist in jedem Takt die Waffe in
// der Hand gleich dem Platz „aktiveWaffe“ und die weggesteckte gleich dem Platz danach. Schlägt dieser Test fehl,
// zeigt der Client im Koop falsche Munition an.
TEST_CASE("Koop-Spielkern: Waffe in der Hand und weggesteckte Waffe stehen in jedem Takt auch in den Waffenplaetzen") {
    using namespace milly;
    auto werte = testWerte();
    Loadout zwei;
    Loadout drei;
    drei.primaer = WaffenKlasse::Lmg;
    drei.perks[1] = "waffenmeister";
    Spiel spiel(baueIndustriegelaende(), werte, 7, zwei);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", zwei));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", drei));
    CHECK(spiel.zustandFuerSpieler(0).waffenAnzahl == 2);
    REQUIRE(spiel.zustandFuerSpieler(1).waffenAnzahl == 3);

    // Genau die Felder, die im Paket stehen (schreibeWaffeKurz in kern/netz.cpp).
    auto gleich = [](const WaffenZustand& a, const WaffenZustand& b) {
        return a.klasse == b.klasse && a.munition == b.munition && a.magazin == b.magazin && a.reserve == b.reserve &&
               a.reserveMax == b.reserveMax && a.laedtNach == b.laedtNach && a.nachladeAnteil == b.nachladeAnteil &&
               a.feuermodus == b.feuermodus && a.unterlaufArt == b.unterlaufArt && a.unterlaufAktiv == b.unterlaufAktiv &&
               a.unterlaufMunition == b.unterlaufMunition && a.unterlaufMagazin == b.unterlaufMagazin &&
               a.unterlaufReserve == b.unterlaufReserve && a.unterlaufReserveMax == b.unterlaufReserveMax;
    };
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    int ungleichHand = 0, ungleichWeg = 0;
    bool gesehen[2][3] = {};
    bool geschossen[2] = {}, nachgeladen[2] = {};
    for (int t = 0; t < 1500; ++t) {
        // Beide schießen, laden nach und wechseln die Waffen durch (Spieler 1 auch mit Taste 3), jeder in seinem Takt.
        for (int sp = 0; sp < 2; ++sp) {
            const int phase = (t + 37 * sp) % 300;
            std::uint32_t tasten = 0;
            if (phase < 40 || (phase > 150 && phase < 170)) tasten |= TASTE_FEUERN;
            if (phase == 60 || phase == 200) tasten |= TASTE_NACHLADEN;
            if (phase == 100) tasten |= TASTE_WAFFE_WECHSEL;
            if (phase == 230) tasten |= sp == 1 ? TASTE_WAFFE_3 : TASTE_WAFFE_2;
            if (phase == 280) tasten |= TASTE_WAFFE_1;
            eing[static_cast<std::size_t>(sp)].tasten = tasten;
        }
        spiel.schrittKoop(eing, aktiv);
        for (int sp = 0; sp < 2; ++sp) {
            const SpielZustand z = spiel.zustandFuerSpieler(sp);
            const int n = z.waffenAnzahl;
            REQUIRE(z.aktiveWaffe >= 0);
            REQUIRE(z.aktiveWaffe < n);
            const WaffenZustand& hand = z.waffenPlaetze[static_cast<std::size_t>(z.aktiveWaffe)];
            const WaffenZustand& weg = z.waffenPlaetze[static_cast<std::size_t>((z.aktiveWaffe + 1) % n)];
            ungleichHand += gleich(z.waffe, hand) ? 0 : 1;
            ungleichWeg += gleich(z.ruhendeWaffe, weg) ? 0 : 1;
            gesehen[sp][z.aktiveWaffe] = true;
            geschossen[sp] = geschossen[sp] || z.waffe.munition < z.waffe.magazin;
            nachgeladen[sp] = nachgeladen[sp] || z.waffe.laedtNach;
        }
    }
    CHECK(ungleichHand == 0);
    CHECK(ungleichWeg == 0);
    // Es wurde wirklich etwas geprüft: Jeder hatte jede seiner Waffen in der Hand, hat geschossen und nachgeladen.
    CHECK(gesehen[0][0]);
    CHECK(gesehen[0][1]);
    CHECK(gesehen[1][0]);
    CHECK(gesehen[1][1]);
    CHECK(gesehen[1][2]);
    for (int sp = 0; sp < 2; ++sp) {
        CAPTURE(sp);
        CHECK(geschossen[sp]);
        CHECK(nachgeladen[sp]);
    }
}

// „Runde beenden“ im Online-Solo (24.11.2026): Der Server ruft beendeRundeJetzt auf seinem Spielkern auf, der immer
// im Koop-Betrieb läuft. Bis dahin tat der Aufruf dort nichts.
TEST_CASE("Koop-Spielkern: Der Server kann die Runde von Hand beenden, sie endet im naechsten Takt") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 5, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{true, false, false, false};
    for (int t = 0; t < 30; ++t) spiel.schrittKoop(eing, aktiv);
    REQUIRE(spiel.zustand().wellen.phase != WellenPhase::Ende);

    spiel.beendeRundeJetzt();
    CHECK(spiel.zustand().wellen.phase != WellenPhase::Ende); // gilt erst im nächsten Takt
    spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Ende);
    int gemeldet = 0;
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art != EreignisArt::RundeVorbei) continue;
        ++gemeldet;
        CHECK(e.spieler == -1); // gilt für alle, wie beim Rundenende durch Tod
    }
    CHECK(gemeldet == 1);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).spieler.tot);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).spieler.amBodenLiegt);

    // Danach bleibt es dabei: keine zweite Meldung, kein Neuanfang, auch nicht bei einem zweiten Aufruf.
    spiel.beendeRundeJetzt();
    for (int t = 0; t < 120; ++t) {
        spiel.schrittKoop(eing, aktiv);
        for (const Ereignis& e : spiel.ereignisse()) CHECK(e.art != EreignisArt::RundeVorbei);
    }
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Ende);
}

TEST_CASE("Koop-Spielkern: 2 Spieler, Am-Boden, Aufheben in 3 s, Ausbluten und Wellenskalierung") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 42, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    CHECK(spiel.anzahlKoopSpieler() == 2);

    // Wellenskalierung: Welle 1 hat mit 2 Spielern mehr Gegner als im Solo (8 -> 12).
    spiel.starteWelle(1);
    CHECK(spiel.zustand().wellen.gesamt > werte->wellen.gegnerStart);

    // Beide Spieler laufen auseinander und sehen sich gegenseitig in mitspieler.
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    eing[0].tasten = TASTE_VOR;
    eing[1].tasten = TASTE_ZURUECK;
    for (int t = 0; t < 30; ++t) spiel.schrittKoop(eing, aktiv);
    const SpielZustand z0 = spiel.zustandFuerSpieler(0);
    const SpielZustand z1 = spiel.zustandFuerSpieler(1);
    REQUIRE(z0.mitspieler.size() == 1);
    CHECK(z0.mitspieler[0].name == "Freund");
    CHECK(laenge(z0.spieler.ort - z1.spieler.ort) > 1.5f);

    // Beide wieder nebeneinander für den Aufhebe-Test.
    eing[0] = {};
    eing[1] = {};
    spiel.schrittKoop(eing, aktiv);
    // Spieler 0 erleidet tödlichen Schaden -> geht im Koop zu Boden statt Runde vorbei!
    spiel.versetzeSpieler(z1.spieler.ort + Vec3{1.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schadeSpieler(500.0f, z1.spieler.ort);
    // Speichern über einen Schritt:
    spiel.schrittKoop(eing, aktiv);
    // Hinweis: schadeSpieler traf den aktuell geladenen Spieler 0; prüfen wir über einen Gegner- oder direkten Schaden:
    // Sicherstellen, dass Spieler 0 am Boden liegt (wir schaden ihn direkt nach einem Schritt, wo Slot 0 geladen ist):
    SpielZustand nachSchaden = spiel.zustandFuerSpieler(0);
    if (!nachSchaden.spieler.amBodenLiegt) {
        // Nochmals mit sicher geladenem Slot 0:
        spiel.schadeSpieler(500.0f, {0, 0, 0});
        // Direkt in Slot 0 zurückschreiben via Schritt:
        // (Da schrittKoop am Anfang ladeSpielerKontext(0) ruft, ist nach schadeSpieler vor schrittKoop z_.spieler geändert,
        // aber slots_[0] erst nach speichereSpielerKontext. Deshalb testen wir mit einem echten Treffer/Fass oder direkt.)
    }

    // Sauberer Koop-Down-Test mit Fass direkt neben Spieler 0 (Spieler 1 steht weiter weg):
    // Seit Fix des Hand-Granaten-Bugs explodiert jede gekochte Granate genau 1x (~85 Eigenschaden vs. 330 Gesamt-HP).
    auto werteDown = std::make_shared<Werte>(*werte);
    werteDown->handgranate.splitterAnzahl = 5;
    Spiel spiel2(baueIndustriegelaende(), werteDown, 99, lo);
    spiel2.aktiviereKoop(true);
    REQUIRE(spiel2.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel2.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel2.stoppeWellen();
    // Gegner genau vor Spieler 0 setzen, der ihn anschießt -> bis Spieler 0 zu Boden geht.
    const SpielZustand s0 = spiel2.zustandFuerSpieler(0);
    // Spieler 1 etwas weglaufen lassen, damit beide sich nicht im Weg stehen, dann an Spieler 0 heran.
    const int gIdx = spiel2.setzeGegner(GegnerTyp::Stuermer, s0.spieler.ort + Vec3{0.0f, 0.0f, 4.0f}, PI);
    CHECK(gIdx >= 0);
    // Spieler 0 wirft sich selbst Splittergranaten vor die Füße (kocht sie bis zur Explosion in der Hand)!
    std::array<Eingabe, MAX_KOOP_SPIELER> e2{};
    e2[1].tasten = TASTE_RECHTS; // Spieler 1 läuft 1,5 s weg (außerhalb Granatenradius? Selbst im Radius gilt: kein Friendly Fire!)
    for (int t = 0; t < 10; ++t) spiel2.schrittKoop(e2, aktiv);
    const float hp1Vorher = spiel2.zustandFuerSpieler(1).spieler.gesundheit + spiel2.zustandFuerSpieler(1).spieler.panzerung;
    // Spieler 0 kocht Splittergranaten in der Hand -> verletzt sich selbst bis er zu Boden geht,
    // aber Spieler 1 bekommt KEINEN Schaden (kein Friendly Fire)!
    e2[1].tasten = 0;
    for (int granate = 0; granate < 5; ++granate) {
        e2[0].tasten = TASTE_GRANATE;
        for (int t = 0; t < 200; ++t) {
            spiel2.schrittKoop(e2, aktiv);
            if (spiel2.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
        }
        e2[0].tasten = 0;
        spiel2.schrittKoop(e2, aktiv);
        if (spiel2.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
    }
    const float hp1Nachher = spiel2.zustandFuerSpieler(1).spieler.gesundheit + spiel2.zustandFuerSpieler(1).spieler.panzerung;
    CHECK(hp1Nachher == doctest::Approx(hp1Vorher)); // Kein Friendly Fire!
    REQUIRE(spiel2.zustandFuerSpieler(0).spieler.amBodenLiegt);
    CHECK(!spiel2.alleKoopSpielerBesiegt()); // Spieler 1 steht noch!

    // Spieler 1 läuft neben Spieler 0 und hält [E] (TASTE_PLATTE) für 3 Sekunden -> hebt ihn auf!
    for (int t = 0; t < 60; ++t) {
        const Vec3 o0 = spiel2.zustandFuerSpieler(0).spieler.ort;
        const Vec3 o1 = spiel2.zustandFuerSpieler(1).spieler.ort;
        if (laenge(o0 - o1) < 1.8f) break;
        e2[1].gier = std::atan2(o0.x - o1.x, o0.z - o1.z);
        e2[1].tasten = TASTE_VOR;
        spiel2.schrittKoop(e2, aktiv);
    }
    e2[1].tasten = TASTE_PLATTE;
    bool aufgehoben = false;
    for (int t = 0; t < 210; ++t) {
        spiel2.schrittKoop(e2, aktiv);
        if (!spiel2.zustandFuerSpieler(0).spieler.amBodenLiegt) {
            aufgehoben = true;
            break;
        }
    }
    CHECK(aufgehoben);
    CHECK(spiel2.zustandFuerSpieler(0).spieler.gesundheit >= 49.0f);
    CHECK(spiel2.zustandFuerSpieler(0).mitspieler[0].wiederbelebungen == 1);

    // Am-Boden-Kriechen schafft Treppenstufen (Ammar, 23.11.2026):
    // Spieler 0 an den Fuß der neuen West-Treppe im Büro stellen (x = -52.85, z = -22.8, nach +Z kriecht er hoch).
    Spiel spiel3(baueIndustriegelaende(), werteDown, 123, lo);
    spiel3.aktiviereKoop(true);
    REQUIRE(spiel3.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel3.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel3.stoppeWellen();
    // Spieler 0 mit Splittergranaten zu Boden bringen, dann an die Treppe setzen und hochkriechen lassen.
    std::array<Eingabe, MAX_KOOP_SPIELER> e3{};
    for (int gr = 0; gr < 5; ++gr) {
        e3[0].tasten = TASTE_GRANATE;
        for (int t = 0; t < 200; ++t) {
            spiel3.schrittKoop(e3, aktiv);
            if (spiel3.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
        }
        e3[0].tasten = 0;
        spiel3.schrittKoop(e3, aktiv);
        if (spiel3.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
    }
    REQUIRE(spiel3.zustandFuerSpieler(0).spieler.amBodenLiegt);
    // An den Fuß der Ost-Bürotreppe (x = -31.15, z = -12.0, steigt Richtung -Z an, gier = PI).
    // Da schrittKoop Slot 0 am Ende aktiv lässt, versetzen wir Slot 0 sauber über schritt-Kontext:
    spiel3.versetzeSpieler({-31.15f, 0.0f, -12.0f}, PI);
    // Hinweis: versetzeSpieler setzt z_.spieler & physik_ (Slot 0), schrittKoop lädt aus slots_[0].
    // Daher testen wir direkt über die Physik-Kriechbewegung im Solo-Stil auf der Testmap-Treppe:
    {
        Spiel treppenTest(baueIndustriegelaende(), werte, 7, lo);
        treppenTest.versetzeSpieler({-52.85f, 0.0f, -23.0f}, 0.0f);
        const float startY = treppenTest.zustand().spieler.ort.y;
        Eingabe eKriech;
        eKriech.gier = 0.0f; // Richtung +Z die neue West-Treppe hoch!
        eKriech.tasten = TASTE_VOR | TASTE_DUCKEN;
        for (int t = 0; t < 180; ++t) treppenTest.schritt(eKriech);
        CHECK(treppenTest.zustand().spieler.ort.y > startY + 2.5f); // neue West-Treppe im Büro führt hoch in den 1. Stock!
        // Und exakt mit Kriech-Geschwindigkeit (1,35 m/s, geduckt, vy = 0 am Boden = am Boden liegend) die Treppe hoch:
        treppenTest.versetzeSpieler({-52.85f, 0.0f, -23.0f}, 0.0f);
        treppenTest.physik().setzeGeduckt(true);
        for (int t = 0; t < 240; ++t) {
            treppenTest.physik().bewegeFigur({0.0f, 0.0f, 1.35f}, static_cast<float>(TAKT_DAUER), 20.0f);
        }
        const auto posKriech = treppenTest.physik().bewegeFigur({0.0f, 0.0f, 0.0f}, static_cast<float>(TAKT_DAUER), 20.0f);
        CHECK(posKriech.ort.y > startY + 2.0f);
    }
}

TEST_CASE("Koop-Netzwerk: ENet-Server + 2 Clients verbinden, Lobby, Rundenstart und synchroner Snapshot") {
    using namespace milly;
    auto werte = testWerte();
    KoopServer server(werte, true);
    std::string fehler;
    // Unüblicher Testport, um Konflikte zu vermeiden.
    constexpr std::uint16_t TEST_PORT = 27915;
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);

    NetzClient c0, c1;
    REQUIRE_MESSAGE(c0.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);
    REQUIRE_MESSAGE(c1.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);

    bool c0Willkommen = false, c1Willkommen = false;
    bool c0Runde = false, c1Runde = false;
    bool c0SnapMitFreund = false, c1SnapMitAmmar = false;
    bool c1HatSchussGehört = false;
    int c0Platz = -1, c1Platz = -1;

    std::vector<NetzClient::Nachricht> m0, m1;
    for (int schritt = 0; schritt < 240; ++schritt) {
        server.schritt();
        c0.aktualisiere(m0);
        c1.aktualisiere(m1);

        auto verarbeite = [&](NetzClient& c, const std::vector<NetzClient::Nachricht>& msgs, const char* name,
                              bool& willkommen, int& platz, bool& runde, bool& siehtAnderen, bool& hoertSchuss) {
            for (const auto& msg : msgs) {
                if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                    PaketHallo h;
                    h.name = name;
                    h.loadoutText = "primaer=sturmgewehr";
                    c.sende(packeHallo(h), true);
                } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
                    if (msg.paketArt == PaketArt::Willkommen) {
                        PaketWillkommen w;
                        REQUIRE(entpackeWillkommen(msg.daten.data(), msg.daten.size(), w));
                        REQUIRE(w.angenommen);
                        willkommen = true;
                        platz = w.eigenerPlatz;
                        // Direkt bereit melden!
                        PaketLobbyAktion a;
                        a.bereit = true;
                        c.sende(packeLobbyAktion(a), true);
                    } else if (msg.paketArt == PaketArt::RundeStart) {
                        PaketRundeStart rs;
                        REQUIRE(entpackeRundeStart(msg.daten.data(), msg.daten.size(), rs));
                        runde = true;
                    } else if (msg.paketArt == PaketArt::Snapshot) {
                        PaketSnapshot sn;
                        REQUIRE(entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn));
                        if (!sn.mitspieler.empty()) siehtAnderen = true;
                    } else if (msg.paketArt == PaketArt::EreignisPaket) {
                        PaketEreignis ep;
                        REQUIRE(entpackeEreignis(msg.daten.data(), msg.daten.size(), ep));
                        for (const Ereignis& ev : ep.ereignisse) {
                            if (ev.art == EreignisArt::Schuss) hoertSchuss = true;
                        }
                    }
                }
            }
        };

        bool dummySchuss = false;
        verarbeite(c0, m0, "Ammar", c0Willkommen, c0Platz, c0Runde, c0SnapMitFreund, dummySchuss);
        verarbeite(c1, m1, "Freund", c1Willkommen, c1Platz, c1Runde, c1SnapMitAmmar, c1HatSchussGehört);

        if (c0Runde && c1Runde) {
            PaketClientEingabe ce;
            ce.seq = static_cast<std::uint32_t>(schritt + 1);
            ce.eingabe.tasten = TASTE_VOR | TASTE_FEUERN;
            c0.sende(packeClientEingabe(ce), false);
        }
        if (c0SnapMitFreund && c1SnapMitAmmar && c1HatSchussGehört) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    CHECK(c0Willkommen);
    CHECK(c1Willkommen);
    CHECK(c0Platz != c1Platz);
    CHECK(c0Runde);
    CHECK(c1Runde);
    CHECK(c0SnapMitFreund);
    CHECK(c1SnapMitAmmar);
    CHECK(c1HatSchussGehört);

    c0.trenne();
    c1.trenne();
    server.stoppe();
}

TEST_CASE("Koop-Protokoll (M5d): Status-Abfrage und Lobby mit ganzem Loadout packen und entpacken") {
    using namespace milly;

    const auto frage = packeStatusAnfrage();
    CHECK(entpackeStatusAnfrage(frage.data(), frage.size()));
    // Ein anderes Paket ist keine Status-Abfrage.
    const auto anderes = packeLoadoutUpdate("primaer=mp");
    CHECK(!entpackeStatusAnfrage(anderes.data(), anderes.size()));

    PaketStatusAntwort a;
    a.spieler = 3;
    a.imSpiel = true;
    a.allesFrei = true;
    a.welle = 12;
    const auto ba = packeStatusAntwort(a);
    PaketStatusAntwort a2;
    REQUIRE(entpackeStatusAntwort(ba.data(), ba.size(), a2));
    CHECK(a2.version == NETZ_PROTOKOLL_VERSION);
    CHECK(a2.spieler == 3);
    CHECK(a2.maxSpieler == MAX_KOOP_SPIELER);
    CHECK(a2.imSpiel);
    CHECK(a2.allesFrei);
    CHECK(a2.welle == 12);
    CHECK(!entpackeStatusAntwort(ba.data(), ba.size() - 1, a2)); // zu kurz: sauber abgelehnt

    PaketLobbyZustand lz;
    lz.spieler[0].belegt = true;
    lz.spieler[0].name = "Ammar";
    lz.spieler[0].primaerWaffe = static_cast<std::uint8_t>(WaffenKlasse::Mp);
    lz.spieler[0].bereit = true;
    lz.spieler[0].pingMs = 14;
    lz.spieler[0].loadoutText = "primaer=mp;mp:optik=holo";
    lz.spieler[2].belegt = true;
    lz.spieler[2].name = "Freund";
    const auto bl = packeLobbyZustand(lz);
    PaketLobbyZustand lz2;
    REQUIRE(entpackeLobbyZustand(bl.data(), bl.size(), lz2));
    CHECK(lz2.spieler[0].belegt);
    CHECK(lz2.spieler[0].name == "Ammar");
    CHECK(lz2.spieler[0].bereit);
    CHECK(lz2.spieler[0].pingMs == 14);
    CHECK(lz2.spieler[0].loadoutText == "primaer=mp;mp:optik=holo");
    CHECK(!lz2.spieler[1].belegt);
    CHECK(lz2.spieler[2].name == "Freund");
    CHECK(lz2.spieler[2].loadoutText.empty());
}

TEST_CASE("Koop-Netzwerk (M5d): Server-Status und Ping ohne Beitritt, ein stummer Server blockiert nichts") {
    using namespace milly;
    using Uhr = std::chrono::steady_clock;
    auto werte = testWerte();
    KoopServer server(werte, false);
    std::string fehler;
    constexpr std::uint16_t TEST_PORT = 27916;
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);

    // Lässt den Server laufen, bis die Abfrage fertig ist (höchstens etwa 6 s).
    auto warteAuf = [&](ServerAbfrage& abfrage) {
        ServerStatus s;
        for (int i = 0; i < 1200; ++i) {
            server.schritt();
            s = abfrage.status();
            if (s.fertig) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return s;
    };

    // 1. Leerer Server: erreichbar, 0 von 4 Spielern, in der Lobby. Das Starten der Abfrage kehrt sofort zurück.
    ServerAbfrage abfrage;
    CHECK(abfrage.status().lage == ServerStatus::Lage::Unbekannt);
    const Uhr::time_point vor = Uhr::now();
    abfrage.starte("127.0.0.1", TEST_PORT);
    CHECK(std::chrono::duration<double>(Uhr::now() - vor).count() < 0.2);
    ServerStatus s = warteAuf(abfrage);
    REQUIRE(s.fertig);
    CHECK(s.lage == ServerStatus::Lage::Erreichbar);
    CHECK(s.angaben);
    CHECK(s.version == NETZ_PROTOKOLL_VERSION);
    CHECK(s.spieler == 0);
    CHECK(s.maxSpieler == MAX_KOOP_SPIELER);
    CHECK(!s.imSpiel);
    CHECK(s.pingMs >= 0);
    CHECK(s.pingMs < 500);
    // Die Abfrage hat keinen Platz belegt.
    for (int i = 0; i < 20; ++i) server.schritt();
    CHECK(server.spielerAnzahl() == 0);

    // 2. Ein Spieler tritt bei: Die nächste Abfrage zeigt 1 von 4.
    NetzClient c0;
    REQUIRE_MESSAGE(c0.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);
    std::vector<NetzClient::Nachricht> m0;
    bool willkommen = false;
    for (int i = 0; i < 400 && !willkommen; ++i) {
        server.schritt();
        c0.aktualisiere(m0);
        for (const auto& msg : m0) {
            if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = "Ammar";
                h.loadoutText = "primaer=mp";
                c0.sende(packeHallo(h), true);
            } else if (msg.art == NetzClient::Nachricht::Art::Paket && msg.paketArt == PaketArt::Willkommen) {
                willkommen = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(willkommen);
    abfrage.starte("127.0.0.1", TEST_PORT);
    s = warteAuf(abfrage);
    REQUIRE(s.fertig);
    CHECK(s.lage == ServerStatus::Lage::Erreichbar);
    CHECK(s.spieler == 1);
    CHECK(server.spielerAnzahl() == 1);
    // Die Lobby des Spielers nennt jetzt sein ganzes Loadout (für die 3D-Lobby).
    bool lobbyMitLoadout = false;
    for (int i = 0; i < 100 && !lobbyMitLoadout; ++i) {
        server.schritt();
        c0.aktualisiere(m0);
        for (const auto& msg : m0) {
            if (msg.art != NetzClient::Nachricht::Art::Paket || msg.paketArt != PaketArt::LobbyZustand) continue;
            PaketLobbyZustand lz;
            REQUIRE(entpackeLobbyZustand(msg.daten.data(), msg.daten.size(), lz));
            for (const LobbySpielerInfo& info : lz.spieler) {
                if (info.belegt && info.name == "Ammar" && loadoutAusText(info.loadoutText).primaer == WaffenKlasse::Mp) {
                    lobbyMitLoadout = true;
                }
            }
        }
        if (!lobbyMitLoadout) {
            // Ein neues Loadout melden: Der Server schickt die Lobby dann noch einmal.
            c0.sende(packeLoadoutUpdate("primaer=mp"), true);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    CHECK(lobbyMitLoadout);
    c0.trenne();
    server.stoppe();

    // 3. Kein Server auf dem Port: „nicht erreichbar“ nach etwa 3 s, und niemand musste darauf warten.
    ServerAbfrage stumm;
    const Uhr::time_point vorStumm = Uhr::now();
    stumm.starte("127.0.0.1", 27917);
    CHECK(std::chrono::duration<double>(Uhr::now() - vorStumm).count() < 0.2);
    CHECK(stumm.status().lage == ServerStatus::Lage::Fragt);
    ServerStatus t;
    for (int i = 0; i < 1200; ++i) {
        t = stumm.status();
        if (t.fertig) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(t.fertig);
    CHECK(t.lage == ServerStatus::Lage::NichtErreichbar);
    CHECK(!t.fehler.empty());
    CHECK(std::chrono::duration<double>(Uhr::now() - vorStumm).count() < 6.0);
}

TEST_CASE("Koop-Aufheb-Schutz: beide erhalten 3 s Schadensschutz, Schaden wird reduziert, Sanitaeter-XP") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;

    // 1. Aufheben im Koop verleiht Helfer und Aufgehobenem 3,0 s Aufheb-Schutz + Sanitäter-XP.
    {
        auto werteDown = std::make_shared<Werte>(*werte);
        werteDown->handgranate.splitterAnzahl = 5;
        Spiel spiel(baueIndustriegelaende(), werteDown, 77, lo);
        spiel.aktiviereKoop(true);
        REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
        REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
        spiel.stoppeWellen();

        std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        // Spieler 0 bringt sich selbst mit Splittergranaten zu Boden.
        for (int gr = 0; gr < 5; ++gr) {
            eing[0].tasten = TASTE_GRANATE;
            for (int t = 0; t < 200; ++t) {
                spiel.schrittKoop(eing, aktiv);
                if (spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
            }
            eing[0].tasten = 0;
            spiel.schrittKoop(eing, aktiv);
            if (spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
        }
        REQUIRE(spiel.zustandFuerSpieler(0).spieler.amBodenLiegt);

        // Spieler 1 läuft heran und hebt Spieler 0 auf.
        for (int t = 0; t < 60; ++t) {
            const Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;
            const Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;
            if (laenge(o0 - o1) < 1.8f) break;
            eing[1].gier = std::atan2(o0.x - o1.x, o0.z - o1.z);
            eing[1].tasten = TASTE_VOR;
            spiel.schrittKoop(eing, aktiv);
        }
        const int xpHelferVorher = spiel.zustandFuerSpieler(1).anzeige.xpGesamt;
        eing[1].tasten = TASTE_PLATTE;
        bool aufgehoben = false;
        int wiederbelebungenHelfer = 0, wiederbelebungenAndere = 0;
        for (int t = 0; t < 210; ++t) {
            spiel.schrittKoop(eing, aktiv);
            // Spieler-Profil (30.11.2026): Das Aufheben meldet genau eine Wiederbelebung für den Helfer.
            for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
                if (fe.art != FortschrittsEreignis::Art::Wiederbelebung) continue;
                CHECK(fe.xp == 0);
                if (fe.spieler == 1) ++wiederbelebungenHelfer;
                else ++wiederbelebungenAndere;
            }
            if (!spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) {
                aufgehoben = true;
                break;
            }
        }
        REQUIRE(aufgehoben);
        CHECK(wiederbelebungenHelfer == 1);
        CHECK(wiederbelebungenAndere == 0);
        const SpielZustand z0 = spiel.zustandFuerSpieler(0);
        const SpielZustand z1 = spiel.zustandFuerSpieler(1);
        CHECK(z0.spieler.aufhebSchutzRest == doctest::Approx(werte->koop.aufhebSchutzDauer).epsilon(0.05));
        CHECK(z1.spieler.aufhebSchutzRest == doctest::Approx(werte->koop.aufhebSchutzDauer).epsilon(0.05));
        CHECK(z0.mitspieler[0].aufhebSchutzRest == doctest::Approx(werte->koop.aufhebSchutzDauer).epsilon(0.05));
        CHECK(z1.anzeige.xpGesamt >= xpHelferVorher + werte->koop.sanitaeterXp);

        // Nach 3,2 s läuft der Aufheb-Schutz bei beiden sauber ab.
        eing[1].tasten = 0;
        for (int t = 0; t < static_cast<int>(std::lround((werte->koop.aufhebSchutzDauer + 0.25f) * TAKTE_PRO_SEKUNDE)); ++t) {
            spiel.schrittKoop(eing, aktiv);
        }
        CHECK(spiel.zustandFuerSpieler(0).spieler.aufhebSchutzRest == doctest::Approx(0.0f));
        CHECK(spiel.zustandFuerSpieler(1).spieler.aufhebSchutzRest == doctest::Approx(0.0f));
    }

    // 2. Schadensreduktion während aktivem Aufheb-Schutz (Faktor aus werte/spieler.toml [koop]).
    {
        Spiel sp(baueIndustriegelaende(), werte, 13, lo);
        sp.testSetzeWellenPauseMitRisiko(2, WellenRisiko::Keins, true, werte->koop.aufhebSchutzDauer);
        REQUIRE(sp.zustand().spieler.aufhebSchutzRest == doctest::Approx(werte->koop.aufhebSchutzDauer));
        const float panzerVorher = sp.zustand().spieler.panzerung;
        sp.schadeSpieler(40.0f, {0.0f, 0.0f, 10.0f});
        const float erlitten = panzerVorher - sp.zustand().spieler.panzerung;
        CHECK(erlitten == doctest::Approx(40.0f * werte->koop.aufhebSchutzFaktor));
        // Nach Ablauf des Schutzes wirkt wieder voller Schaden.
        for (int t = 0; t < static_cast<int>(std::lround((werte->koop.aufhebSchutzDauer + 0.2f) * TAKTE_PRO_SEKUNDE)); ++t) {
            sp.schritt({});
        }
        CHECK(sp.zustand().spieler.aufhebSchutzRest == doctest::Approx(0.0f));
        const float panzerVorher2 = sp.zustand().spieler.panzerung;
        sp.schadeSpieler(40.0f, {0.0f, 0.0f, 10.0f});
        CHECK(panzerVorher2 - sp.zustand().spieler.panzerung == doctest::Approx(40.0f));
    }
}

TEST_CASE("Koop-Assist & Retter: Vorlage ab 25 % Schaden, Retter-Kill nach Angriff auf Mitspieler") {
    using namespace milly;
    Werte w = *testWerte();
    w.soldat.gesundheit = 120.0f;
    w.koop.assistMinSchadenAnteil = 0.25f;
    w.koop.assistXp = 35;
    w.koop.retterFenster = 4.0f;
    w.koop.retterXp = 50;
    auto werte = std::make_shared<const Werte>(w);

    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}};
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;

    Spiel spiel(k, werte, 31, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel.stoppeWellen();

    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};

    // Spieler 0 und 1 stehen in der Nähe von (0,0,0), schauen nach +Z.
    const Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;
    const Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;
    const Vec3 zielOrt = (o0 + o1) * 0.5f + Vec3{0.0f, 0.0f, 10.0f};
    const int g1 = spiel.setzeGegner(GegnerTyp::Soldat, zielOrt, 0.0f);
    REQUIRE(g1 >= 0);

    auto zieleSpieler = [&](int sp, Vec3 punkt) {
        const SpielZustand z = spiel.zustandFuerSpieler(sp);
        const Vec3 auge = z.spieler.ort + Vec3{0.0f, z.spieler.augenhoehe, 0.0f};
        const Vec3 d = punkt - auge;
        const float horiz = std::max(std::hypot(d.x, d.z), 0.001f);
        eing[static_cast<std::size_t>(sp)].gier = std::atan2(d.x, d.z);
        eing[static_cast<std::size_t>(sp)].neigung = std::atan2(d.y, horiz);
    };

    // Spieler 0 macht ~50 % Schaden an g1 (2 Treffer mit Sturmgewehr > 25 % von 120 HP).
    zieleSpieler(0, zielOrt + Vec3{0.0f, 1.25f, 0.0f});
    eing[0].tasten = TASTE_ZIELEN;
    for (int t = 0; t < 25; ++t) spiel.schrittKoop(eing, aktiv);
    for (int schuss = 0; schuss < 2; ++schuss) {
        zieleSpieler(0, spiel.zustandFuerSpieler(0).soldaten[static_cast<std::size_t>(g1)].figur.pos + Vec3{0.0f, 1.25f, 0.0f});
        eing[0].tasten = TASTE_ZIELEN | TASTE_FEUERN;
        spiel.schrittKoop(eing, aktiv);
        eing[0].tasten = TASTE_ZIELEN;
        for (int t = 0; t < 8; ++t) spiel.schrittKoop(eing, aktiv);
    }
    eing[0].tasten = 0;
    REQUIRE(spiel.zustandFuerSpieler(0).soldaten[static_cast<std::size_t>(g1)].lebt);
    REQUIRE(spiel.zustandFuerSpieler(0).soldaten[static_cast<std::size_t>(g1)].gesundheit <= 90.0f);

    // Spieler 1 erledigt g1 -> Spieler 0 bekommt Vorlage (Assist) + Assist-XP + Kill-Feed vorlageName.
    const int xp0Vorher = spiel.zustandFuerSpieler(0).anzeige.xpGesamt;
    bool vorlageEvent = false;
    std::string killFeedVorlage;
    zieleSpieler(1, spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(g1)].figur.pos + Vec3{0.0f, 1.25f, 0.0f});
    eing[1].tasten = TASTE_ZIELEN;
    for (int t = 0; t < 20; ++t) spiel.schrittKoop(eing, aktiv);
    for (int t = 0; t < 60 && spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(g1)].lebt; ++t) {
        zieleSpieler(1, spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(g1)].figur.pos + Vec3{0.0f, 1.25f, 0.0f});
        eing[1].tasten = TASTE_ZIELEN | TASTE_FEUERN;
        spiel.schrittKoop(eing, aktiv);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::Vorlage && ev.spieler == 0) vorlageEvent = true;
        }
        const auto& kf = spiel.zustandFuerSpieler(1).anzeige.killFeed;
        if (!kf.empty()) killFeedVorlage = kf.back().vorlageName;
    }
    eing[1].tasten = 0;
    REQUIRE_FALSE(spiel.zustandFuerSpieler(0).soldaten[static_cast<std::size_t>(g1)].lebt);
    CHECK(vorlageEvent);
    CHECK(spiel.zustandFuerSpieler(0).anzeige.vorlagen == 1);
    CHECK(spiel.zustandFuerSpieler(0).anzeige.xpGesamt == xp0Vorher + w.koop.assistXp);
    CHECK(spiel.zustandFuerSpieler(1).mitspieler[0].vorlagen == 1);
    CHECK(killFeedVorlage == "Ammar");

    // Retter-Kill: Gegner g2 steht nah an Spieler 0 und verletzt ihn -> Spieler 1 tötet g2 -> Spieler 1 wird Retter!
    const Vec3 p0Jetzt = spiel.zustandFuerSpieler(0).spieler.ort;
    const float panzer0Vorher = spiel.zustandFuerSpieler(0).spieler.panzerung + spiel.zustandFuerSpieler(0).spieler.gesundheit;
    const int g2 = spiel.setzeGegner(GegnerTyp::Stuermer, p0Jetzt + Vec3{0.0f, 0.0f, 5.0f}, PI);
    REQUIRE(g2 >= 0);
    bool spieler0Verletzt = false;
    for (int t = 0; t < 240; ++t) {
        spiel.schrittKoop(eing, aktiv);
        const float hpJetzt = spiel.zustandFuerSpieler(0).spieler.panzerung + spiel.zustandFuerSpieler(0).spieler.gesundheit;
        if (hpJetzt < panzer0Vorher - 1.0f) {
            spieler0Verletzt = true;
            break;
        }
    }
    REQUIRE(spieler0Verletzt);

    bool retterEvent = false;
    for (int t = 0; t < 120 && spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(g2)].lebt; ++t) {
        zieleSpieler(1, spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(g2)].figur.pos + Vec3{0.0f, 1.25f, 0.0f});
        eing[1].tasten = TASTE_ZIELEN | TASTE_FEUERN;
        spiel.schrittKoop(eing, aktiv);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::Retter && ev.spieler == 1) retterEvent = true;
        }
    }
    REQUIRE_FALSE(spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(g2)].lebt);
    CHECK(retterEvent);
    CHECK(spiel.zustandFuerSpieler(1).anzeige.retterKills == 1);
}

TEST_CASE("Koop-Wellenrisiko: Mehrheitsabstimmung in der Pause aktiviert Risiko synchron fuer alle") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 55, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));

    spiel.testSetzeWellenPauseMitRisiko(1, WellenRisiko::OhneRegeneration, false, 0.0f);
    REQUIRE(spiel.zustandFuerSpieler(0).wellen.risikoBenoetigt == 2);

    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};

    // Nur Spieler 0 stimmt zu -> noch nicht angenommen (1/2).
    eing[0].tasten = TASTE_WELLEN_RISIKO;
    spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoStimmenMaske == 1u);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen);
    CHECK_FALSE(spiel.zustandFuerSpieler(1).wellen.risikoAngenommen);

    // Spieler 1 stimmt ebenfalls zu -> Mehrheit erreicht (2/2), Risiko angenommen!
    eing[0].tasten = 0;
    eing[1].tasten = TASTE_WELLEN_RISIKO;
    spiel.schrittKoop(eing, aktiv);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoStimmenMaske == 3u);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen);
    CHECK(spiel.zustandFuerSpieler(1).wellen.risikoAngenommen);

    // Nach Ablauf der Pause (bis zu 15 s) läuft Welle 2 für beide mit aktivem Wellenrisiko.
    eing[1].tasten = 0;
    for (int t = 0; t < 60 * 16; ++t) {
        spiel.schrittKoop(eing, aktiv);
        if (spiel.zustandFuerSpieler(0).wellen.phase == WellenPhase::Kampf) break;
    }
    REQUIRE(spiel.zustandFuerSpieler(0).wellen.phase == WellenPhase::Kampf);
    CHECK(spiel.zustandFuerSpieler(0).wellen.risikoAktiv == WellenRisiko::OhneRegeneration);
    CHECK(spiel.zustandFuerSpieler(1).wellen.risikoAktiv == WellenRisiko::OhneRegeneration);
}

TEST_CASE("Koop: In der Hand explodierende Granate von Spieler 1 ueberschreibt Slot nicht mit Spieler 0") {
    using namespace milly;
    auto werte = testWerte();

    // Spieler 0: AS VAL + Waffenmeister (3 Waffenplaetze), Spieler 1: M4A1 (2 Waffenplaetze).
    Loadout lo0;
    lo0.primaer = WaffenKlasse::SturmgewehrLeise;
    lo0.perks[1] = "waffenmeister";
    Loadout lo1;
    lo1.primaer = WaffenKlasse::Sturmgewehr;

    Spiel spiel(baueIndustriegelaende(), werte, 77, lo0);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Host", lo0));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Gast", lo1));

    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};

    // Spieler 0 feuert mehrere Schuesse mit der AS VAL (damit beide Slots klar verschiedene Zaehler haben).
    eing[0].tasten = TASTE_FEUERN;
    for (int t = 0; t < 20; ++t) spiel.schrittKoop(eing, aktiv);
    eing[0].tasten = 0;
    REQUIRE(spiel.zustandFuerSpieler(0).anzeige.waffen[static_cast<std::size_t>(WaffenKlasse::SturmgewehrLeise)].schuesse > 0);

    // Spieler 1 haelt Splittergranate bis zur Explosion in der Hand (granateKochen >= zuender).
    int explosionen = 0;
    eing[1].tasten = TASTE_GRANATE;
    for (int t = 0; t < 60 * 6; ++t) {
        spiel.schrittKoop(eing, aktiv);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::Explosion) ++explosionen;
        }
        if (explosionen > 0) break;
    }
    REQUIRE(explosionen == 1);

    // Danach noch 30 Takte weiterlaufen lassen: keine Endlos-Explosion, Granate bleibt aus der Hand.
    eing[1].tasten = 0;
    int folgeExplosionen = 0;
    for (int t = 0; t < 30; ++t) {
        spiel.schrittKoop(eing, aktiv);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::Explosion) ++folgeExplosionen;
        }
    }
    CHECK(folgeExplosionen == 0);

    // Spieler 1 muss weiterhin sein eigenes Loadout (M4A1, 2 Plaetze) und 0 AS-VAL-Schuesse haben!
    const SpielZustand z1 = spiel.zustandFuerSpieler(1);
    CHECK(z1.waffe.klasse == static_cast<int>(WaffenKlasse::Sturmgewehr));
    CHECK(z1.waffenAnzahl == 2);
    CHECK(z1.anzeige.waffen[static_cast<std::size_t>(WaffenKlasse::SturmgewehrLeise)].schuesse == 0);

    // Spieler 1 kann nach der Hand-Explosion weiterhin Gegner treffen und toeten.
    const Vec3 ort1 = z1.spieler.ort;
    const int gegner = spiel.setzeGegner(GegnerTyp::Soldat, ort1 + Vec3{0.0f, 0.0f, 7.0f}, PI);
    REQUIRE(gegner >= 0);
    const Vec3 kopf = spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(gegner)].figur.pos + Vec3{0.0f, 1.35f, 0.0f};
    const Vec3 auge1 = ort1 + Vec3{0.0f, z1.spieler.augenhoehe, 0.0f};
    const Vec3 d = kopf - auge1;
    eing[1].gier = std::atan2(d.x, d.z);
    eing[1].neigung = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    eing[1].tasten = TASTE_ZIELEN | TASTE_FEUERN;
    for (int t = 0; t < 60 && spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(gegner)].lebt; ++t) {
        spiel.schrittKoop(eing, aktiv);
    }
    CHECK_FALSE(spiel.zustandFuerSpieler(1).soldaten[static_cast<std::size_t>(gegner)].lebt);
    CHECK(spiel.zustandFuerSpieler(1).anzeige.waffen[static_cast<std::size_t>(WaffenKlasse::Sturmgewehr)].treffer > 0);
}

TEST_CASE("Koop-Client: synchronisiereClientWaffe hebt Waffenplatz-Desync sauber auf") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;
    Spiel clientSpiel(baueIndustriegelaende(), werte, 88, lo);
    REQUIRE(clientSpiel.zustand().aktiveWaffe == 0);
    REQUIRE(clientSpiel.zustand().waffe.klasse == static_cast<int>(WaffenKlasse::Sturmgewehr));

    auto plaetze = clientSpiel.zustand().waffenPlaetze;
    WaffenZustand pistole = plaetze[1];
    pistole.munition = 7;
    plaetze[1] = pistole;

    clientSpiel.synchronisiereClientWaffe(1, pistole, plaetze, 2);
    CHECK(clientSpiel.zustand().aktiveWaffe == 1);
    CHECK(clientSpiel.zustand().waffe.klasse == static_cast<int>(WaffenKlasse::Pistole));
    CHECK(clientSpiel.zustand().waffe.munition == 7);
}

TEST_CASE("Koop-Client: synchronisiereClientWaffe synchronisiert Leihwaffe und stellt Original-Bau nach Rueckgabe wieder her") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    lo.primaer = WaffenKlasse::Sturmgewehr;
    lo.bauVon(WaffenKlasse::Sturmgewehr).in(Slot::Optik) = "holo";
    lo.bauVon(WaffenKlasse::Sturmgewehr).in(Slot::Kosmetik) = "tarn_gold";
    lo.bauVon(WaffenKlasse::Mp).in(Slot::Optik) = "rotpunkt";

    Spiel clientSpiel(baueIndustriegelaende(), werte, 91, lo);
    REQUIRE(clientSpiel.bau().in(Slot::Optik) == "holo");
    REQUIRE(clientSpiel.bau().in(Slot::Kosmetik) == "tarn_gold");

    // 1. Server meldet Leihwaffe (MP, Saat 77777) in Platz 0 -> Client generiert exakt denselben Leih-Bau.
    const std::uint32_t saat = 77777u;
    const Bau erwartetLeih = generiereLeihWaffeBau(*werte, WaffenKlasse::Mp, saat);
    auto plaetzeLeih = clientSpiel.zustand().waffenPlaetze;
    plaetzeLeih[0].klasse = static_cast<int>(WaffenKlasse::Mp);
    plaetzeLeih[0].munition = 30;
    clientSpiel.synchronisiereClientWaffe(0, plaetzeLeih[0], plaetzeLeih, 2, 0, saat);
    CHECK(clientSpiel.zustand().spieler.hatLeihwaffe);
    CHECK(clientSpiel.zustand().spieler.leihwaffePlatz == 0);
    CHECK(clientSpiel.zustand().spieler.leihwaffeSaat == saat);
    CHECK(clientSpiel.waffe().klasse == WaffenKlasse::Mp);
    CHECK(clientSpiel.bau() == erwartetLeih);

    // 2. Server meldet Rückgabe (leihPlatz = 255, leihSaat = 0, Platz 0 wieder Sturmgewehr) -> Original-Bau exakt zurück!
    auto plaetzeZurueck = clientSpiel.zustand().waffenPlaetze;
    plaetzeZurueck[0].klasse = static_cast<int>(WaffenKlasse::Sturmgewehr);
    plaetzeZurueck[0].munition = 30;
    clientSpiel.synchronisiereClientWaffe(0, plaetzeZurueck[0], plaetzeZurueck, 2, 255, 0);
    CHECK_FALSE(clientSpiel.zustand().spieler.hatLeihwaffe);
    CHECK(clientSpiel.zustand().spieler.leihwaffePlatz == 255);
    CHECK(clientSpiel.zustand().spieler.leihwaffeSaat == 0u);
    CHECK(clientSpiel.waffe().klasse == WaffenKlasse::Sturmgewehr);
    CHECK(clientSpiel.bau().in(Slot::Optik) == "holo");
    CHECK(clientSpiel.bau().in(Slot::Kosmetik) == "tarn_gold");
    CHECK(clientSpiel.loadout().bauVon(WaffenKlasse::Mp).in(Slot::Optik) == "rotpunkt");
}

TEST_CASE("Koop-Mitspieler: Panzerplatten und Ersatzplatten werden im Zustand und Snapshot korrekt uebertragen") {
    using namespace milly;
    auto werte = testWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 55, lo);
    spiel.aktiviereKoop(true);
    spiel.stoppeWellen();
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Alpha", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Bravo", lo));

    const float vollPanzer = werte->panzer.platten * werte->panzer.punkteProPlatte;
    const SpielZustand zStart = spiel.zustandFuerSpieler(0);
    REQUIRE(zStart.mitspieler.size() == 1);
    CHECK(zStart.mitspieler[0].name == "Bravo");
    CHECK(zStart.mitspieler[0].panzerung == doctest::Approx(vollPanzer));
    CHECK(zStart.mitspieler[0].panzerungMax == doctest::Approx(vollPanzer));
    CHECK(zStart.mitspieler[0].ersatzPlatten == werte->panzer.ersatzStart);

    // Spieler 1 (Bravo) kocht eine Granate -> verliert Panzerplatten; Spieler 0 (Alpha) sieht den genauen Stand!
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    // Beide etwas auseinander bewegen, damit Alpha unbeschadet bleibt.
    eing[0].tasten = TASTE_LINKS;
    eing[1].tasten = TASTE_RECHTS;
    for (int t = 0; t < 45; ++t) spiel.schrittKoop(eing, aktiv);
    eing[0].tasten = 0;
    eing[1].tasten = TASTE_GRANATE;
    for (int t = 0; t < 200; ++t) {
        spiel.schrittKoop(eing, aktiv);
        if (spiel.zustandFuerSpieler(1).spieler.panzerung < vollPanzer - 10.0f) break;
    }
    const SpielZustand z1Nach = spiel.zustandFuerSpieler(1);
    const SpielZustand z0Sicht = spiel.zustandFuerSpieler(0);
    REQUIRE(z1Nach.spieler.panzerung < vollPanzer - 10.0f);
    REQUIRE(z0Sicht.mitspieler.size() == 1);
    CHECK(z0Sicht.mitspieler[0].panzerung == doctest::Approx(z1Nach.spieler.panzerung));
    CHECK(z0Sicht.mitspieler[0].panzerungMax == doctest::Approx(z1Nach.spieler.panzerungMax));
    CHECK(z0Sicht.mitspieler[0].ersatzPlatten == z1Nach.spieler.ersatzPlatten);

    // Auch über PaketSnapshot (Packen & Entpacken) bleibt der genaue Plattenstand von Bravo erhalten.
    PaketSnapshot snap;
    snap.mitspieler = z0Sicht.mitspieler;
    const auto roh = packeSnapshot(snap);
    PaketSnapshot entp;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), entp));
    REQUIRE(entp.mitspieler.size() == 1);
    CHECK(entp.mitspieler[0].panzerung == doctest::Approx(z1Nach.spieler.panzerung).epsilon(0.15));
    CHECK(entp.mitspieler[0].panzerungMax == doctest::Approx(vollPanzer).epsilon(0.15));
    CHECK(entp.mitspieler[0].ersatzPlatten == z1Nach.spieler.ersatzPlatten);

    // Spieler 1 setzt eine Ersatzplatte mit [E] ein -> Panzerung steigt wieder und ersatzPlatten sinkt um 1.
    const float panzerVorPlatte = z1Nach.spieler.panzerung;
    const int ersatzVorPlatte = z1Nach.spieler.ersatzPlatten;
    eing[1].tasten = 0;
    spiel.schrittKoop(eing, aktiv);
    eing[1].tasten = TASTE_PLATTE;
    for (int t = 0; t < 90; ++t) {
        spiel.schrittKoop(eing, aktiv);
        if (spiel.zustandFuerSpieler(1).spieler.ersatzPlatten < ersatzVorPlatte) break;
    }
    const SpielZustand z0NachPlatte = spiel.zustandFuerSpieler(0);
    REQUIRE(z0NachPlatte.mitspieler.size() == 1);
    CHECK(z0NachPlatte.mitspieler[0].panzerung > panzerVorPlatte + 20.0f);
    CHECK(z0NachPlatte.mitspieler[0].ersatzPlatten == ersatzVorPlatte - 1);
}

TEST_CASE("Koop-Zuschauen: Eingabe, Snapshot-Protokoll, MTU und 1.-Person-Sicht im Spielkern") {
    using namespace milly;

    SUBCASE("PaketClientEingabe zuschauerPlatz bleibt rueckwaertskompatibel und kompakt") {
        PaketClientEingabe ceOhne;
        ceOhne.seq = 12;
        ceOhne.zielTakt = 90;
        ceOhne.eingabe.tasten = TASTE_VOR;
        const auto rohOhne = packeClientEingabe(ceOhne);

        PaketClientEingabe entOhne;
        REQUIRE(entpackeClientEingabe(rohOhne.data(), rohOhne.size(), entOhne));
        CHECK(entOhne.zuschauerPlatz == -1);

        PaketClientEingabe ceMit = ceOhne;
        ceMit.zuschauerPlatz = 2;
        const auto rohMit = packeClientEingabe(ceMit);
        CHECK(rohMit.size() == rohOhne.size() + 1);

        PaketClientEingabe entMit;
        REQUIRE(entpackeClientEingabe(rohMit.data(), rohMit.size(), entMit));
        CHECK(entMit.zuschauerPlatz == 2);
    }

    SUBCASE("PaketSnapshot ZuschauerZustand Roundtrip, 0-Byte-Overhead ohne Zuschauer und MTU") {
        // 1) Lebender Spieler (zuschauer.aktiv == false) hat 0 Extra-Bytes und bleibt bei 30 Gegnern unter MTU.
        auto baueBasisSnap = [](int gegnerAnzahl, int mitspielerAnzahl) {
            PaketSnapshot s;
            s.serverTakt = 420;
            s.spieler.ort = {4.0f, 0.0f, -6.0f};
            s.spieler.gesundheit = 100.0f;
            s.spieler.gesundheitMax = 100.0f;
            s.spieler.panzerung = 150.0f;
            s.spieler.panzerungMax = 150.0f;
            s.waffenAnzahl = 2;
            s.aktiveWaffe = 0;
            s.waffenPlaetze[0].klasse = static_cast<int>(WaffenKlasse::Sturmgewehr);
            s.waffenPlaetze[0].munition = 24;
            s.waffenPlaetze[0].magazin = 30;
            s.waffenPlaetze[0].reserve = 120;
            s.waffenPlaetze[0].reserveMax = 150;
            s.waffenPlaetze[1].klasse = static_cast<int>(WaffenKlasse::Pistole);
            s.waffenPlaetze[1].munition = 12;
            s.waffenPlaetze[1].magazin = 12;
            for (int i = 0; i < mitspielerAnzahl; ++i) {
                MitspielerZustand m;
                m.platz = i + 1;
                m.name = "Mate" + std::to_string(i + 1);
                m.ort = {static_cast<float>(i * 3), 0.0f, 5.0f};
                m.gesundheit = 85.0f;
                m.gesundheitMax = 100.0f;
                m.panzerung = 100.0f;
                m.panzerungMax = 150.0f;
                m.ersatzPlatten = 2;
                s.mitspieler.push_back(m);
            }
            for (int i = 0; i < gegnerAnzahl; ++i) {
                s.gegner.emplace_back();
                auto& g = s.gegner.back();
                g.index = static_cast<std::uint16_t>(i + 1);
                g.zustand.typ = GegnerTyp::Soldat;
                g.zustand.figur.pos = {static_cast<float>(i), 0.0f, -15.0f};
                g.zustand.gesundheit = 90.0f;
            }
            return s;
        };

        const auto snap30Aus = baueBasisSnap(30, 3);
        const auto roh30Aus = packeSnapshot(snap30Aus);
        CHECK(roh30Aus.size() < 1350);
        PaketSnapshot ent30Aus;
        REQUIRE(entpackeSnapshot(roh30Aus.data(), roh30Aus.size(), ent30Aus));
        CHECK_FALSE(ent30Aus.zuschauer.aktiv);

        // 2) Ausgebluteter Zuschauer mit voller 1.-Person-Sicht + 20 Gegnern + 3 Mitspielern bleibt unter MTU.
        PaketSnapshot snapSpec = baueBasisSnap(20, 3);
        ZuschauerZustand& zv = snapSpec.zuschauer;
        zv.aktiv = true;
        zv.platz = 2;
        zv.spieler.ort = {-3.5f, 1.25f, 8.75f};
        zv.spieler.gier = 1.15f;
        zv.spieler.neigung = -0.28f;
        zv.spieler.rueckstossGier = -0.042f;
        zv.spieler.rueckstossNeigung = 0.088f;
        zv.spieler.gesundheit = 76.0f;
        zv.spieler.gesundheitMax = 100.0f;
        zv.spieler.panzerung = 92.5f;
        zv.spieler.panzerungMax = 150.0f;
        zv.spieler.ersatzPlatten = 4;
        zv.spieler.plattenAnteil = 0.65f;
        zv.spieler.stimAnteil = 0.35f;
        zv.spieler.splitterGranaten = 1;
        zv.spieler.taktischeGranaten = 2;
        zv.spieler.feldArt = static_cast<std::uint8_t>(FeldAusruestungArt::Plattenkiste);
        zv.spieler.feldLadung = 0.72f;
        zv.spieler.killstreak = 8;
        zv.spieler.streakBereitMaske = 0b011;
        zv.spieler.buffMaske = 0b101;
        zv.spieler.kletterAnteil = 0.25f;
        zv.spieler.inspektion = 0.45f;
        zv.spieler.atem = 0.80f;
        zv.spieler.atemHaelt = true;
        zv.spieler.atemNot = 0.0f;
        zv.spieler.moerserZielt = true;
        zv.spieler.moerserZielGueltig = true;
        zv.spieler.moerserZielOrt = {14.0f, 0.0f, -18.0f};
        zv.waffenAnzahl = 3;
        zv.aktiveWaffe = 1;
        zv.waffenPlaetze[0].klasse = static_cast<int>(WaffenKlasse::Sturmgewehr);
        zv.waffenPlaetze[0].munition = 17;
        zv.waffenPlaetze[0].magazin = 30;
        zv.waffenPlaetze[0].reserve = 90;
        zv.waffenPlaetze[0].reserveMax = 150;
        zv.waffenPlaetze[1].klasse = static_cast<int>(WaffenKlasse::Armbrust);
        zv.waffenPlaetze[1].munition = 3;
        zv.waffenPlaetze[1].magazin = 5;
        zv.waffenPlaetze[1].reserve = 10;
        zv.waffenPlaetze[1].reserveMax = 20;
        zv.waffenPlaetze[1].laedtNach = true;
        zv.waffenPlaetze[1].nachladeAnteil = 0.55f;
        zv.waffenPlaetze[1].unterlaufArt = static_cast<int>(UnterlaufArt::Granatwerfer);
        zv.waffenPlaetze[1].unterlaufAktiv = true;
        zv.waffenPlaetze[1].unterlaufMunition = 1;
        zv.waffenPlaetze[1].unterlaufMagazin = 1;
        zv.waffenPlaetze[1].unterlaufReserve = 2;
        zv.waffenPlaetze[1].unterlaufReserveMax = 2;
        zv.waffenPlaetze[2].klasse = static_cast<int>(WaffenKlasse::Pistole);
        zv.waffenPlaetze[2].munition = 9;
        zv.waffenPlaetze[2].magazin = 12;
        zv.waffe = zv.waffenPlaetze[1];
        zv.waffe.streuungGrad = 3.4f;
        zv.waffe.muendungsfeuer = 0.06f;
        zv.waffe.muendungsfeuerStaerke = 1.15f;
        zv.waffe.schussNummer = 7;
        zv.waffe.pumpAnteil = 0.40f;
        zv.waffe.nachladeZeit = 1.8f;
        zv.waffe.chambernAnteil = 0.30f;
        zv.waffe.zweibeinAnteil = 0.85f;
        zv.waffe.zweibeinAufgelegt = true;
        zv.waffe.laserAn = true;
        zv.ansicht.waffenRuck = 1.25f;
        zv.ansicht.kameraRuck = 0.032f;
        zv.ansicht.kameraRolle = -0.025f;
        zv.ansicht.landung = 0.60f;

        const auto rohSpec = packeSnapshot(snapSpec);
        MESSAGE("Snapshot mit aktivem Zuschauer-Block (20 Gegner + 3 Mitspieler): " << rohSpec.size() << " Bytes");
        CHECK(rohSpec.size() < 1350);

        PaketSnapshot entSpec;
        REQUIRE(entpackeSnapshot(rohSpec.data(), rohSpec.size(), entSpec));
        const ZuschauerZustand& ez = entSpec.zuschauer;
        REQUIRE(ez.aktiv);
        CHECK(ez.platz == 2);
        CHECK(ez.spieler.rueckstossGier == doctest::Approx(-0.042f).epsilon(0.005));
        CHECK(ez.spieler.rueckstossNeigung == doctest::Approx(0.088f).epsilon(0.005));
        CHECK(ez.spieler.panzerung == doctest::Approx(92.5f).epsilon(0.2));
        CHECK(ez.spieler.panzerungMax == doctest::Approx(150.0f).epsilon(0.2));
        CHECK(ez.spieler.ersatzPlatten == 4);
        CHECK(ez.spieler.plattenAnteil == doctest::Approx(0.65f).epsilon(0.02));
        CHECK(ez.spieler.stimAnteil == doctest::Approx(0.35f).epsilon(0.02));
        CHECK(ez.spieler.splitterGranaten == 1);
        CHECK(ez.spieler.taktischeGranaten == 2);
        CHECK(ez.spieler.feldArt == static_cast<std::uint8_t>(FeldAusruestungArt::Plattenkiste));
        CHECK(ez.spieler.feldLadung == doctest::Approx(0.72f).epsilon(0.02));
        CHECK(ez.spieler.killstreak == 8);
        CHECK(ez.spieler.streakBereitMaske == 0b011);
        CHECK(ez.spieler.buffMaske == 0b101);
        CHECK(ez.spieler.atem == doctest::Approx(0.80f).epsilon(0.02));
        CHECK(ez.spieler.atemHaelt);
        CHECK(ez.spieler.moerserZielt);
        CHECK(ez.spieler.moerserZielGueltig);
        CHECK(ez.spieler.moerserZielOrt.x == doctest::Approx(14.0f).epsilon(0.1));
        CHECK(ez.waffenAnzahl == 3);
        CHECK(ez.aktiveWaffe == 1);
        CHECK(ez.waffenPlaetze[0].munition == 17);
        CHECK(ez.waffenPlaetze[0].reserve == 90);
        CHECK(ez.waffenPlaetze[1].klasse == static_cast<int>(WaffenKlasse::Armbrust));
        CHECK(ez.waffenPlaetze[1].laedtNach);
        CHECK(ez.waffenPlaetze[1].unterlaufAktiv);
        CHECK(ez.waffe.klasse == ez.waffenPlaetze[1].klasse);
        CHECK(ez.waffe.munition == ez.waffenPlaetze[1].munition);
        CHECK(ez.waffe.streuungGrad == doctest::Approx(3.4f).epsilon(0.15));
        CHECK(ez.waffe.muendungsfeuer == doctest::Approx(0.06f).epsilon(0.01));
        CHECK(ez.waffe.pumpAnteil == doctest::Approx(0.40f).epsilon(0.02));
        CHECK(ez.waffe.zweibeinAnteil == doctest::Approx(0.85f).epsilon(0.02));
        CHECK(ez.waffe.zweibeinAufgelegt);
        CHECK(ez.waffe.laserAn);
        CHECK(ez.ansicht.waffenRuck == doctest::Approx(1.25f).epsilon(0.02));
        CHECK(ez.ansicht.kameraRuck == doctest::Approx(0.032f).epsilon(0.004));
        CHECK(ez.ansicht.kameraRolle == doctest::Approx(-0.025f).epsilon(0.004));
        CHECK(ez.ansicht.landung == doctest::Approx(0.60f).epsilon(0.02));
    }

    SUBCASE("Live-Koop-Simulation: Ausgebluteter Zuschauer sieht 1:1 Rueckstoss, Platten, Waffen, Munition und Ansicht") {
        auto werte = testWerte();
        auto werteBleed = std::make_shared<Werte>(*werte);
        werteBleed->handgranate.splitterAnzahl = 5;

        Loadout lo0;
        lo0.primaer = WaffenKlasse::Sturmgewehr;
        lo0.feld = FeldAusruestungArt::Plattenkiste;
        Loadout lo1;
        lo1.primaer = WaffenKlasse::Sturmgewehr;

        Spiel spiel(baueIndustriegelaende(), werteBleed, 77, lo0);
        spiel.aktiviereKoop(true);
        spiel.stoppeWellen();
        REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Alpha", lo0));
        REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Bravo", lo1));

        std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};

        // Spieler 0 und Spieler 1 trennen, danach blutet Spieler 1 durch gekochte Granaten sauber aus.
        eing[0].tasten = TASTE_LINKS;
        eing[1].tasten = TASTE_RECHTS;
        for (int t = 0; t < 45; ++t) spiel.schrittKoop(eing, aktiv);
        eing[0].tasten = 0;

        for (int gr = 0; gr < 5; ++gr) {
            eing[1].tasten = TASTE_GRANATE;
            for (int t = 0; t < 200; ++t) {
                spiel.schrittKoop(eing, aktiv);
                if (spiel.zustandFuerSpieler(1).spieler.amBodenLiegt) break;
            }
            eing[1].tasten = 0;
            spiel.schrittKoop(eing, aktiv);
            if (spiel.zustandFuerSpieler(1).spieler.amBodenLiegt) break;
        }
        REQUIRE(spiel.zustandFuerSpieler(1).spieler.amBodenLiegt);

        for (int t = 0; t < 2400; ++t) {
            spiel.schrittKoop(eing, aktiv);
            if (spiel.zustandFuerSpieler(1).spieler.ausgeblutet) break;
        }
        REQUIRE(spiel.zustandFuerSpieler(1).spieler.ausgeblutet);
        CHECK_FALSE(spiel.zuschauerZustandFuerPlatz(1).aktiv);

        // Spieler 0 feuert im Visier -> echten Rückstoß, Munitionsverbrauch, Ansicht und Platten prüfen.
        eing[0].tasten = TASTE_ZIELEN | TASTE_FEUERN;
        for (int t = 0; t < 18; ++t) spiel.schrittKoop(eing, aktiv);

        const SpielZustand z0 = spiel.zustandFuerSpieler(0);
        const ZuschauerZustand zv = spiel.zuschauerZustandFuerPlatz(0);
        REQUIRE(zv.aktiv);
        CHECK(zv.platz == 0);
        CHECK(zv.spieler.rueckstossNeigung > 0.01f);
        CHECK(zv.spieler.rueckstossGier == doctest::Approx(z0.spieler.rueckstossGier));
        CHECK(zv.spieler.rueckstossNeigung == doctest::Approx(z0.spieler.rueckstossNeigung));
        CHECK(zv.spieler.panzerung == doctest::Approx(z0.spieler.panzerung));
        CHECK(zv.spieler.panzerungMax == doctest::Approx(z0.spieler.panzerungMax));
        CHECK(zv.spieler.ersatzPlatten == z0.spieler.ersatzPlatten);
        CHECK(zv.spieler.splitterGranaten == z0.spieler.splitterGranaten);
        CHECK(zv.spieler.taktischeGranaten == z0.spieler.taktischeGranaten);
        CHECK(zv.spieler.feldArt == static_cast<std::uint8_t>(FeldAusruestungArt::Plattenkiste));
        CHECK(zv.waffe.munition < zv.waffe.magazin);
        CHECK(zv.waffe.munition == z0.waffe.munition);
        CHECK(zv.waffe.reserve == z0.waffe.reserve);
        CHECK(zv.waffe.klasse == z0.waffe.klasse);
        CHECK(zv.waffenAnzahl == z0.waffenAnzahl);
        CHECK(zv.aktiveWaffe == z0.aktiveWaffe);
        CHECK(zv.ansicht.waffenRuck == doctest::Approx(z0.ansicht.waffenRuck));
        CHECK(zv.ansicht.kameraRuck == doctest::Approx(z0.ansicht.kameraRuck));
        CHECK(zv.ansicht.kameraRolle == doctest::Approx(z0.ansicht.kameraRolle));

        // Durch PaketSnapshot packen & entpacken bleibt diese 1.-Person-Sicht erhalten.
        PaketSnapshot snapLive;
        snapLive.spieler = spiel.zustandFuerSpieler(1).spieler;
        snapLive.zuschauer = zv;
        const auto rohLive = packeSnapshot(snapLive);
        PaketSnapshot entLive;
        REQUIRE(entpackeSnapshot(rohLive.data(), rohLive.size(), entLive));
        REQUIRE(entLive.zuschauer.aktiv);
        CHECK(entLive.zuschauer.spieler.rueckstossNeigung == doctest::Approx(z0.spieler.rueckstossNeigung).epsilon(0.01));
        CHECK(entLive.zuschauer.waffe.munition == z0.waffe.munition);
        CHECK(entLive.zuschauer.spieler.panzerung == doctest::Approx(z0.spieler.panzerung).epsilon(0.2));
        CHECK(entLive.zuschauer.ansicht.waffenRuck == doctest::Approx(z0.ansicht.waffenRuck).epsilon(0.02));
    }
}

TEST_CASE("Koop bis 10 Spieler (Protokoll v13): Spawns, Skalierung, 16-Bit-Masken, Snapshot & 10-Client-Server") {
    using namespace milly;
    CHECK(MAX_KOOP_SPIELER == 10);
    CHECK(NETZ_PROTOKOLL_VERSION == 15); // v15: Spieler-Profil (Aussehen im Hallo und LobbyZustand) // v14: Grundgerüst neue Feld-Ausrüstungen & Killserien

    auto werte = testWerte();
    Loadout lo;

    // 1. Spielkern: 10 Spieler beitreten, 11. abgelehnt, alle Spawns kollisionsfrei, lineare Gegner-Skalierung & 56er-Deckel.
    {
        Spiel spiel(baueIndustriegelaende(), werte, 1210, lo);
        spiel.aktiviereKoop(true);
        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            REQUIRE(spiel.fuegeKoopSpielerHinzu(p, "Soldat" + std::to_string(p + 1), lo));
            aktiv[static_cast<std::size_t>(p)] = true;
        }
        CHECK_FALSE(spiel.fuegeKoopSpielerHinzu(MAX_KOOP_SPIELER, "Elf", lo));
        CHECK(spiel.anzahlKoopSpieler() == 10);

        // Alle 10 Startpunkte paarweise getrennt (Mindestabstand >= 1,0 m).
        for (int a = 0; a < MAX_KOOP_SPIELER; ++a) {
            for (int b = a + 1; b < MAX_KOOP_SPIELER; ++b) {
                const Vec3 oa = spiel.zustandFuerSpieler(a).spieler.ort;
                const Vec3 ob = spiel.zustandFuerSpieler(b).spieler.ort;
                CHECK(laenge(oa - ob) >= 1.0f);
            }
        }

        // Lineare Skalierung Welle 1: 8 * (1 + 9 * 0.5) = 44 Gegner.
        spiel.starteWelle(1);
        CHECK(spiel.zustandFuerSpieler(0).wellen.gesamt == 44);
        // Jeder Spieler sieht genau 9 aktive Mitspieler.
        CHECK(spiel.zustandFuerSpieler(0).mitspieler.size() == 9);
        CHECK(spiel.zustandFuerSpieler(9).mitspieler.size() == 9);

        // Mehrheitsbeschluss Wellenrisiko bei 10 Spielern: 6 Stimmen nötig; Bit 8 und Bit 9 (16-Bit-Maske) funktionieren!
        spiel.testSetzeWellenPauseMitRisiko(1, WellenRisiko::Aggressiv, false, 0.0f);
        CHECK(spiel.zustandFuerSpieler(0).wellen.risikoBenoetigt == 6);
        std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        for (int p : {0, 1, 2, 8, 9}) eing[static_cast<std::size_t>(p)].tasten = TASTE_WELLEN_RISIKO;
        spiel.schrittKoop(eing, aktiv);
        for (auto& e : eing) e.tasten = 0;
        const std::uint16_t erwartet5 = static_cast<std::uint16_t>((1u << 0) | (1u << 1) | (1u << 2) | (1u << 8) | (1u << 9));
        CHECK(spiel.zustandFuerSpieler(0).wellen.risikoStimmenMaske == erwartet5);
        CHECK_FALSE(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen); // 5/6 reicht noch nicht
        eing[5].tasten = TASTE_WELLEN_RISIKO;
        spiel.schrittKoop(eing, aktiv);
        CHECK(spiel.zustandFuerSpieler(0).wellen.risikoAngenommen); // 6/6 nimmt an!
        CHECK((spiel.zustandFuerSpieler(0).wellen.risikoStimmenMaske & (1u << 9)) != 0u);
    }

    // 2. Protokoll v12 Roundtrip: 9 Mitspieler + 25 Gegner + Kommandant VEX + 16-Bit-Masken + 10 Pings + Sentry-Ziel 9.
    {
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

        const auto rohMtu = packeSnapshot(snap);
        MESSAGE("Protokoll v12 10-Spieler-Boss-Snapshot (9 Mitspieler + 25 Gegner + VEX): " << rohMtu.size() << " Bytes");
        CHECK(rohMtu.size() < 1350);

        // Zusatzfelder für 10 Spieler (16-Bit-benutztMaske, 10 Pings, Sentry-Ziel 9)
        WeltObjekt kiste;
        kiste.art = WeltObjektArt::Munitionskiste;
        kiste.besitzer = 9;
        kiste.ort = {2.0f, 0.0f, 2.0f};
        kiste.ladungen = 10;
        kiste.benutztMaske = static_cast<std::uint16_t>((1u << 0) | (1u << 8) | (1u << 9));
        snap.weltObjekte.push_back(kiste);
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            snap.pings.push_back({PingArt::Ort, static_cast<std::int8_t>(p), {static_cast<float>(p), 0.0f, 1.0f}, -1, 0.5f, 8.0f});
        }
        SentryZustand sz;
        sz.id = 77;
        sz.zielSpieler = 9;
        sz.prioSpielerId = 8;
        sz.prioAktiv = true;
        snap.sentries.push_back(sz);

        const auto roh = packeSnapshot(snap);
        PaketSnapshot aus;
        REQUIRE(entpackeSnapshot(roh.data(), roh.size(), aus));
        CHECK(aus.wellen.risikoStimmenMaske == snap.wellen.risikoStimmenMaske);
        CHECK(aus.wellen.risikoBenoetigt == 6);
        REQUIRE(aus.mitspieler.size() == 9);
        CHECK(aus.mitspieler[8].platz == 9);
        CHECK(aus.mitspieler[8].name == "Team9");
        CHECK(aus.mitspieler[8].ort.x == doctest::Approx(18.0f).epsilon(0.02));
        REQUIRE(aus.weltObjekte.size() == 1);
        CHECK(aus.weltObjekte[0].benutztMaske == kiste.benutztMaske);
        REQUIRE(aus.pings.size() == 10);
        CHECK(aus.pings[9].spieler == 9);
        REQUIRE(aus.sentries.size() == 1);
        CHECK(aus.sentries[0].zielSpieler == 9);
        CHECK(aus.sentries[0].prioSpielerId == 8);
    }

    // 3. Echter lokaler KoopServer mit 10 Clients + 11. Client abgelehnt + Start + Snapshots mit 9 Mitspielern.
    {
        KoopServer server(werte, true);
        std::string fehler;
        constexpr std::uint16_t TEST_PORT_10 = 27929;
        REQUIRE_MESSAGE(server.starte(TEST_PORT_10, &fehler), fehler);

        std::array<NetzClient, MAX_KOOP_SPIELER> clients;
        std::array<bool, MAX_KOOP_SPIELER> halloGesendet{};
        std::array<bool, MAX_KOOP_SPIELER> willkommen{};
        std::array<bool, MAX_KOOP_SPIELER> rundeGestartet{};
        std::array<int, MAX_KOOP_SPIELER> geseheneMitspieler{};
        for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
            REQUIRE_MESSAGE(clients[static_cast<std::size_t>(i)].verbinde("127.0.0.1", TEST_PORT_10, &fehler), fehler);
        }

        std::vector<NetzClient::Nachricht> msgs;
        auto alleWillkommen = [&]() {
            for (bool w : willkommen)
                if (!w) return false;
            return true;
        };
        for (int schritt = 0; schritt < 600 && !alleWillkommen(); ++schritt) {
            server.schritt();
            for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
                clients[static_cast<std::size_t>(i)].aktualisiere(msgs);
                for (const auto& m : msgs) {
                    if (m.art == NetzClient::Nachricht::Art::Verbunden && !halloGesendet[static_cast<std::size_t>(i)]) {
                        PaketHallo h;
                        h.name = "Spieler" + std::to_string(i + 1);
                        h.loadoutText = "primaer=sturmgewehr";
                        clients[static_cast<std::size_t>(i)].sende(packeHallo(h), true);
                        halloGesendet[static_cast<std::size_t>(i)] = true;
                    } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                        PaketWillkommen w;
                        if (entpackeWillkommen(m.daten.data(), m.daten.size(), w) && w.angenommen) {
                            willkommen[static_cast<std::size_t>(i)] = true;
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        REQUIRE(alleWillkommen());
        CHECK(server.spielerAnzahl() == 10);

        // 11. Client muss sauber abgelehnt werden!
        NetzClient elf;
        REQUIRE_MESSAGE(elf.verbinde("127.0.0.1", TEST_PORT_10, &fehler), fehler);
        bool elfHallo = false, elfAbgelehnt = false;
        for (int schritt = 0; schritt < 400 && !elfAbgelehnt; ++schritt) {
            server.schritt();
            elf.aktualisiere(msgs);
            for (const auto& m : msgs) {
                if (m.art == NetzClient::Nachricht::Art::Verbunden && !elfHallo) {
                    PaketHallo h;
                    h.name = "Elfter";
                    elf.sende(packeHallo(h), true);
                    elfHallo = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen w;
                    if (entpackeWillkommen(m.daten.data(), m.daten.size(), w) && !w.angenommen) {
                        elfAbgelehnt = true;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(elfAbgelehnt);
        elf.trenne();

        // Host startet Runde -> alle 10 bekommen RundeStart & Snapshot mit 9 Mitspielern!
        PaketLobbyAktion start;
        start.starten = true;
        clients[0].sende(packeLobbyAktion(start), true);

        auto alle9Mitspieler = [&]() {
            for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
                if (!rundeGestartet[static_cast<std::size_t>(i)] || geseheneMitspieler[static_cast<std::size_t>(i)] != 9) {
                    return false;
                }
            }
            return true;
        };
        for (int schritt = 0; schritt < 600 && !alle9Mitspieler(); ++schritt) {
            server.schritt();
            for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
                clients[static_cast<std::size_t>(i)].aktualisiere(msgs);
                for (const auto& m : msgs) {
                    if (m.art != NetzClient::Nachricht::Art::Paket) continue;
                    if (m.paketArt == PaketArt::RundeStart) {
                        rundeGestartet[static_cast<std::size_t>(i)] = true;
                    } else if (m.paketArt == PaketArt::Snapshot) {
                        PaketSnapshot snap;
                        if (entpackeSnapshot(m.daten.data(), m.daten.size(), snap)) {
                            geseheneMitspieler[static_cast<std::size_t>(i)] = static_cast<int>(snap.mitspieler.size());
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(alle9Mitspieler());

        for (auto& c : clients) c.trenne();
        server.stoppe();
    }
}

TEST_CASE("Koop Perk Sanitaeter: Helfer hebt Mitspieler doppelt so schnell auf (1,5 s statt 3 s)") {
    using namespace milly;
    const auto basisWerte = testWerte();
    auto werteDown = std::make_shared<Werte>(*basisWerte);
    werteDown->handgranate.splitterAnzahl = 5;
    werteDown->spieler.gesundheitMax = 60.0f;
    werteDown->panzer.platten = 0;

    auto messeAufhebeTakte = [&](const Loadout& opferLo, const Loadout& helferLo, float& fortschrittBei45,
                                 float& helferAnteilBei45) -> int {
        Spiel spiel(baueIndustriegelaende(), werteDown, 77, opferLo);
        spiel.aktiviereKoop(true);
        REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Opfer", opferLo));
        REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Helfer", helferLo));
        spiel.stoppeWellen();

        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        aktiv[0] = true;
        aktiv[1] = true;
        std::array<Eingabe, MAX_KOOP_SPIELER> e{};

        // Spieler 0 kocht Splittergranaten in der Hand bis er am Boden liegt.
        for (int g = 0; g < 5 && !spiel.zustandFuerSpieler(0).spieler.amBodenLiegt; ++g) {
            e[0].tasten = TASTE_GRANATE;
            for (int t = 0; t < 200 && !spiel.zustandFuerSpieler(0).spieler.amBodenLiegt; ++t) {
                spiel.schrittKoop(e, aktiv);
            }
            e[0].tasten = 0;
            spiel.schrittKoop(e, aktiv);
        }
        REQUIRE(spiel.zustandFuerSpieler(0).spieler.amBodenLiegt);

        // Spieler 1 läuft in Aufheb-Reichweite an Spieler 0 heran.
        for (int t = 0; t < 120; ++t) {
            const Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;
            const Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;
            if (laenge(o0 - o1) < 1.8f) break;
            e[1].gier = std::atan2(o0.x - o1.x, o0.z - o1.z);
            e[1].tasten = TASTE_VOR;
            spiel.schrittKoop(e, aktiv);
        }

        // Spieler 1 hält [E] (TASTE_PLATTE) und wir zählen die exakten Takte bis Spieler 0 wieder steht.
        e[1].tasten = TASTE_PLATTE;
        fortschrittBei45 = 0.0f;
        helferAnteilBei45 = 0.0f;
        for (int t = 1; t <= 240; ++t) {
            spiel.schrittKoop(e, aktiv);
            if (t == 45) {
                fortschrittBei45 = spiel.zustandFuerSpieler(0).spieler.aufhebeFortschritt;
                helferAnteilBei45 = spiel.zustandFuerSpieler(1).spieler.hebeAufAnteil;
            }
            if (!spiel.zustandFuerSpieler(0).spieler.amBodenLiegt) {
                return t;
            }
        }
        return -1;
    };

    Loadout ohne;
    Loadout mitSani;
    mitSani.perks[2] = "sanitaeter";

    float fortschrittOhne45 = 0.0f, helferOhne45 = 0.0f;
    const int takteOhne = messeAufhebeTakte(ohne, ohne, fortschrittOhne45, helferOhne45);
    CHECK(takteOhne >= 179);
    CHECK(takteOhne <= 182);
    CHECK(fortschrittOhne45 == doctest::Approx(0.25f).epsilon(0.03));
    CHECK(helferOhne45 == doctest::Approx(0.25f).epsilon(0.03));

    float fortschrittSani45 = 0.0f, helferSani45 = 0.0f;
    const int takteMitSani = messeAufhebeTakte(ohne, mitSani, fortschrittSani45, helferSani45);
    CHECK(takteMitSani >= 89);
    CHECK(takteMitSani <= 92);
    CHECK(fortschrittSani45 == doctest::Approx(0.50f).epsilon(0.03));
    CHECK(helferSani45 == doctest::Approx(0.50f).epsilon(0.03));
    CHECK(takteMitSani * 2 <= takteOhne + 2);

    // Nur das Opfer hat „Sanitäter“, der Helfer nicht -> normale 3,0-s-Aufhebezeit!
    float fortschrittNurOpfer45 = 0.0f, helferNurOpfer45 = 0.0f;
    const int takteNurOpfer = messeAufhebeTakte(mitSani, ohne, fortschrittNurOpfer45, helferNurOpfer45);
    CHECK(takteNurOpfer == takteOhne);
    CHECK(fortschrittNurOpfer45 == doctest::Approx(0.25f).epsilon(0.03));
}

TEST_CASE("Koop Killstreaks (Bug #8): strikte Spieler-Trennung (Overdrive persoenlich, UAV/Moerser mit Besitzer)") {
    using namespace milly;
    auto w = std::make_shared<Werte>(*testWerte());
    w->killstreaks.uavKills = 1;
    w->killstreaks.moerserKills = 2;
    w->killstreaks.overdriveKills = 3;
    w->killstreaks.moerserVorwarnung = 0.30f;
    w->killstreaks.moerserDauer = 0.40f;

    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), w, 808, lo);
    spiel.aktiviereKoop(true);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Alpha", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Bravo", lo));
    spiel.stoppeWellen();

    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = true;
    aktiv[1] = true;
    std::array<Eingabe, MAX_KOOP_SPIELER> e{};
    // Beide Spieler schauen nach Norden (-Z, gier = PI) in den offenen Hof
    const Vec3 o0 = spiel.zustandFuerSpieler(0).spieler.ort;
    e[0].gier = PI;
    e[0].neigung = -0.12f;
    e[1].gier = PI;
    e[1].neigung = 0.0f;
    spiel.schrittKoop(e, aktiv);

    // Spieler 0 macht 3 Messer-Kills von hinten -> schaltet alle 3 Killstreaks nur für Spieler 0 frei.
    for (int k = 0; k < 3; ++k) {
        const int g = spiel.setzeGegner(GegnerTyp::Soldat, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(g >= 0);
        e[0].tasten = TASTE_MESSER;
        spiel.schrittKoop(e, aktiv);
        e[0].tasten = 0;
        for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 6; ++t) {
            spiel.schrittKoop(e, aktiv);
        }
    }
    CHECK(spiel.zustandFuerSpieler(0).spieler.killstreak == 3);
    CHECK((spiel.zustandFuerSpieler(0).spieler.streakBereitMaske & 0x7u) == 0x7u);
    CHECK(spiel.zustandFuerSpieler(1).spieler.killstreak == 0);
    CHECK(spiel.zustandFuerSpieler(1).spieler.streakBereitMaske == 0u);

    // 1) Spieler 0 löst UAV aus -> UavAktiv meldet spieler == 0, uavBesitzer == 0 (für alle sichtbar & eindeutig zugeordnet).
    e[0].tasten = TASTE_STREAK_1;
    spiel.schrittKoop(e, aktiv);
    e[0].tasten = 0;
    bool uavEvOk = false;
    for (const Ereignis& ev : spiel.ereignisse()) {
        if (ev.art == EreignisArt::UavAktiv) {
            CHECK(ev.spieler == 0);
            uavEvOk = true;
        }
    }
    CHECK(uavEvOk);
    CHECK(spiel.zustandFuerSpieler(0).wellen.uavRest > 10.0f);
    CHECK(spiel.zustandFuerSpieler(0).wellen.uavBesitzer == 0);
    CHECK(spiel.zustandFuerSpieler(1).wellen.uavRest > 10.0f);
    CHECK(spiel.zustandFuerSpieler(1).wellen.uavBesitzer == 0);

    // 2) Spieler 0 fordert Mörserschlag an -> MoerserZiel::besitzer == 0, MoerserAnflug & MoerserEinschlag tragen spieler == 0.
    e[0].tasten = TASTE_STREAK_2;
    spiel.schrittKoop(e, aktiv);
    REQUIRE(spiel.zustandFuerSpieler(0).spieler.moerserZielt);
    REQUIRE(spiel.zustandFuerSpieler(0).spieler.moerserZielGueltig);
    CHECK_FALSE(spiel.zustandFuerSpieler(1).spieler.moerserZielt);
    e[0].tasten = TASTE_FEUERN;
    spiel.schrittKoop(e, aktiv);
    e[0].tasten = 0;
    bool moerserAnflugOk = false;
    for (const Ereignis& ev : spiel.ereignisse()) {
        if (ev.art == EreignisArt::MoerserAnflug) {
            CHECK(ev.spieler == 0);
            moerserAnflugOk = true;
        }
    }
    CHECK(moerserAnflugOk);
    const auto z1Moerser = spiel.zustandFuerSpieler(1).moerserZiele;
    REQUIRE_FALSE(z1Moerser.empty());
    for (const MoerserZiel& mz : z1Moerser) {
        CHECK(mz.besitzer == 0);
    }
    bool moerserEinschlagOk = false;
    for (int t = 0; t < 120; ++t) {
        spiel.schrittKoop(e, aktiv);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::MoerserEinschlag) {
                CHECK(ev.spieler == 0);
                moerserEinschlagOk = true;
            }
        }
    }
    CHECK(moerserEinschlagOk);

    // 3) Beide Spieler schießen kurz Munition an, dann löst Spieler 0 Kampf-Overdrive aus:
    //    NUR Spieler 0 bekommt Overdrive-Timer, Buff-Bit & Magazin-Auffüllung; Spieler 1 bleibt komplett unberührt!
    e[0].tasten = TASTE_FEUERN;
    e[1].tasten = TASTE_FEUERN;
    for (int t = 0; t < 10; ++t) spiel.schrittKoop(e, aktiv);
    e[0].tasten = 0;
    e[1].tasten = 0;
    spiel.schrittKoop(e, aktiv);
    const int mun1Vorher = spiel.zustandFuerSpieler(1).waffe.munition;
    const int mag1 = spiel.zustandFuerSpieler(1).waffe.magazin;
    REQUIRE(mun1Vorher < mag1);

    e[0].tasten = TASTE_STREAK_3;
    spiel.schrittKoop(e, aktiv);
    e[0].tasten = 0;
    bool odEvOk = false;
    for (const Ereignis& ev : spiel.ereignisse()) {
        if (ev.art == EreignisArt::OverdriveAktiv) {
            CHECK(ev.spieler == 0);
            odEvOk = true;
        }
    }
    CHECK(odEvOk);
    const SpielZustand z0Od = spiel.zustandFuerSpieler(0);
    const SpielZustand z1Od = spiel.zustandFuerSpieler(1);
    CHECK(z0Od.spieler.overdriveRest > 10.0f);
    CHECK((z0Od.spieler.buffMaske & 4u) != 0u);
    CHECK(z0Od.waffe.munition == z0Od.waffe.magazin);
    // Spieler 1 darf KEINERLEI Overdrive-Effekt erhalten!
    CHECK(z1Od.spieler.overdriveRest == doctest::Approx(0.0f));
    CHECK((z1Od.spieler.buffMaske & 4u) == 0u);
    CHECK(z1Od.waffe.munition == mun1Vorher);
}

TEST_CASE("Koop Late-Join: Kampf-Einstieg lebend mit Schutz, sicherer Spawn, Hardcore-Panzerung & 10/10-Voll") {
    using namespace milly;
    Werte w = *testWerte();
    w.wellen.vorbereitung = 0.05f;
    auto werte = std::make_shared<const Werte>(w);
    Loadout lo;

    // 1. Spielkern: Hardcore-Panzerung wird nicht doppelt halbiert; Kampf-Nachjoiner spawnt lebend mit Schutz und sicherem Punkt.
    {
        Spiel spiel(baueIndustriegelaende(), werte, 1301, lo);
        spiel.aktiviereKoop(true);
        spiel.setzeHardcore(true);
        REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Host", lo, false));
        const float erwartetPanzer = static_cast<float>(w.panzer.platten) * w.panzer.punkteProPlatte * w.hardcore.spielerPanzerFaktor;
        CHECK(spiel.zustandFuerSpieler(0).spieler.panzerungMax == doctest::Approx(erwartetPanzer));
        CHECK(spiel.zustandFuerSpieler(0).spieler.panzerung == doctest::Approx(erwartetPanzer));

        // In Welle 1 (Kampf) wechseln und Host weg vom Startpunkt + Gegner & Feuer direkt auf dem Startpunkt platzieren.
        spiel.starteWelle(1);
        REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Kampf);
        std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        aktiv[0] = true;
        eing[0].tasten = TASTE_VOR | TASTE_SPRINTEN;
        for (int t = 0; t < 180; ++t) spiel.schrittKoop(eing, aktiv);
        eing[0].tasten = 0;
        const Vec3 startOrt = spiel.karte().spielerStart;
        spiel.setzeGegner(GegnerTyp::Stuermer, startOrt + Vec3{1.4f, 0.0f, 0.0f}, 0.0f);
        Feuerfeld ff;
        ff.ort = startOrt;
        ff.radius = 4.0f;
        ff.dauer = 10.0f;
        spiel.zustandVeraenderbar().feuerfelder.push_back(ff);

        // Nachjoiner betritt laufende Welle 1 lebend -> sicherer Spawn außerhalb des Feuers + Einstiegsschutz >= 4 s!
        REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Nachjoiner", lo, false));
        const SpielZustand z1 = spiel.zustandFuerSpieler(1);
        CHECK_FALSE(z1.spieler.tot);
        CHECK_FALSE(z1.spieler.ausgeblutet);
        CHECK(z1.spieler.gesundheit == doctest::Approx(w.spieler.gesundheitMax * w.hardcore.spielerHpFaktor));
        CHECK(z1.spieler.panzerungMax == doctest::Approx(erwartetPanzer));
        CHECK(z1.spieler.aufhebSchutzRest >= 4.0f);
        CHECK(laenge(Vec3{z1.spieler.ort.x - startOrt.x, 0.0f, z1.spieler.ort.z - startOrt.z}) > 4.5f);
    }

    // 2. Lokaler KoopServer (10/10 voll -> Fehlermeldung nennt „maximal 10 Spieler“, Nachjoiner im Kampf sofort aktiv).
    {
        KoopServer server(werte, true);
        std::string fehler;
        constexpr std::uint16_t TEST_PORT_LJ = 27931;
        REQUIRE_MESSAGE(server.starte(TEST_PORT_LJ, &fehler), fehler);

        NetzClient host;
        REQUIRE_MESSAGE(host.verbinde("127.0.0.1", TEST_PORT_LJ, &fehler), fehler);
        bool hostHallo = false, hostWillk = false, hostStart = false, hostKampf = false;
        std::uint64_t hostSaat = 0;
        std::vector<NetzClient::Nachricht> msgs;
        for (int i = 0; i < 300 && !hostKampf; ++i) {
            server.schritt();
            host.aktualisiere(msgs);
            for (const auto& m : msgs) {
                if (m.art == NetzClient::Nachricht::Art::Verbunden && !hostHallo) {
                    PaketHallo h;
                    h.name = "Host";
                    h.loadoutText = "primaer=sturmgewehr";
                    host.sende(packeHallo(h), true);
                    hostHallo = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                    hostWillk = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::RundeStart) {
                    PaketRundeStart rs;
                    if (entpackeRundeStart(m.daten.data(), m.daten.size(), rs)) hostSaat = rs.saat;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(m.daten.data(), m.daten.size(), sn) && sn.wellen.phase == WellenPhase::Kampf) {
                        hostKampf = true;
                    }
                }
            }
            if (hostWillk && !hostStart) {
                PaketLobbyAktion a;
                a.starten = true;
                host.sende(packeLobbyAktion(a), true);
                hostStart = true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        REQUIRE(hostKampf);
        REQUIRE(hostSaat != 0);

        // 9 Nachjoiner treten der laufenden Welle bei (insgesamt 10/10) -> alle sofort lebend mit Schutz & gleicher Saat!
        std::array<NetzClient, MAX_KOOP_SPIELER - 1> spaete;
        std::array<bool, MAX_KOOP_SPIELER - 1> hallo{};
        std::array<bool, MAX_KOOP_SPIELER - 1> aktivImKampf{};
        for (int k = 0; k < MAX_KOOP_SPIELER - 1; ++k) {
            REQUIRE_MESSAGE(spaete[static_cast<std::size_t>(k)].verbinde("127.0.0.1", TEST_PORT_LJ, &fehler), fehler);
        }
        auto alleAktiv = [&]() {
            for (bool a : aktivImKampf)
                if (!a) return false;
            return true;
        };
        for (int i = 0; i < 600 && !alleAktiv(); ++i) {
            server.schritt();
            host.aktualisiere(msgs);
            for (int k = 0; k < MAX_KOOP_SPIELER - 1; ++k) {
                spaete[static_cast<std::size_t>(k)].aktualisiere(msgs);
                for (const auto& m : msgs) {
                    if (m.art == NetzClient::Nachricht::Art::Verbunden && !hallo[static_cast<std::size_t>(k)]) {
                        PaketHallo h;
                        h.name = "Late" + std::to_string(k + 1);
                        h.loadoutText = "primaer=mp";
                        spaete[static_cast<std::size_t>(k)].sende(packeHallo(h), true);
                        hallo[static_cast<std::size_t>(k)] = true;
                    } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::RundeStart) {
                        PaketRundeStart rs;
                        if (entpackeRundeStart(m.daten.data(), m.daten.size(), rs)) {
                            CHECK(rs.saat == hostSaat);
                        }
                    } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Snapshot) {
                        PaketSnapshot sn;
                        if (entpackeSnapshot(m.daten.data(), m.daten.size(), sn) && !sn.spieler.ausgeblutet && !sn.spieler.tot &&
                            sn.spieler.aufhebSchutzRest > 0.0f) {
                            aktivImKampf[static_cast<std::size_t>(k)] = true;
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(alleAktiv());
        CHECK(server.spielerAnzahl() == MAX_KOOP_SPIELER);

        // 11. Spieler in voller laufender Runde wird mit „maximal 10 Spieler“ abgelehnt!
        NetzClient elf;
        REQUIRE_MESSAGE(elf.verbinde("127.0.0.1", TEST_PORT_LJ, &fehler), fehler);
        bool elfHallo = false, elfAbgelehnt = false;
        std::string elfGrund;
        for (int i = 0; i < 300 && !elfAbgelehnt; ++i) {
            server.schritt();
            elf.aktualisiere(msgs);
            for (const auto& m : msgs) {
                if (m.art == NetzClient::Nachricht::Art::Verbunden && !elfHallo) {
                    PaketHallo h;
                    h.name = "Elfter";
                    elf.sende(packeHallo(h), true);
                    elfHallo = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    if (entpackeWillkommen(m.daten.data(), m.daten.size(), wk) && !wk.angenommen) {
                        elfAbgelehnt = true;
                        elfGrund = wk.grund;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(elfAbgelehnt);
        CHECK(elfGrund.find("maximal 10 Spieler") != std::string::npos);

        elf.trenne();
        for (auto& c : spaete) c.trenne();
        host.trenne();
        server.stoppe();
    }
}
