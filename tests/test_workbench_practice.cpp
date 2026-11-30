// Unit-Tests für Werkbank Praxis-Zahlen und den Zufalls-Bau (core/build.cpp & core/progress.cpp).
// Ohne Umlaute in den Testnamen, damit jede Konsole sie sauber anzeigt.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/random.h"

#include <cmath>
#include <set>
#include <string>

using namespace milly;
using namespace testhilfe;

TEST_CASE("Werkbank Praxis-Zahlen: berechnen sich dynamisch fuer alle Waffen und reagieren auf Attachments") {
    const auto wertePtr = ladeTestWerte();
    REQUIRE(wertePtr != nullptr);
    const Werte& werte = *wertePtr;

    // Alle Waffen muessen gueltige, positive, endliche Praxis-Werte liefern (generisch fuer 9+ Waffen).
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse k = static_cast<WaffenKlasse>(i);
        const WaffenWerte w = berechneWaffe(werte, Bau{}, k);
        const PraxisWerte p = berechnePraxisWerte(werte, w);
        CAPTURE(waffenKennung(k));
        CHECK(p.soldatGesundheit == doctest::Approx(werte.soldat.gesundheit));
        CHECK(p.koerperTrefferNah >= 1);
        CHECK(p.koerperTrefferFern >= p.koerperTrefferNah);
        CHECK(p.kopfTrefferNah >= 1);
        CHECK(p.kopfTrefferFern >= p.kopfTrefferNah);
        CHECK(p.dps > 0.0f);
        CHECK(std::isfinite(p.dps));
        CHECK(p.ttkKoerper25m >= 0.0f);
        CHECK(p.ttkKopf25m >= 0.0f);
        CHECK(p.nachladenTaktisch > 0.0f);
        CHECK(p.nachladenLeer >= p.nachladenTaktisch);
        CHECK(p.magazin == w.magazin);
        CHECK(p.gewichtKg == doctest::Approx(w.gewichtGesamt));
        CHECK(p.hoerweiteMeter >= 0.0f);
    }

    // Konkrete Pruefung fuer M4A1 (nackt vs. Schalldaempfer + Hohlspitz):
    const WaffenWerte m4Nackt = berechneWaffe(werte, Bau{}, WaffenKlasse::Sturmgewehr);
    const PraxisWerte pNackt = berechnePraxisWerte(werte, m4Nackt);
    // M4A1: 28 Schaden gegen 100 HP Soldat -> 4 Koerpertreffer nah, 1 Kopftreffer nah (28 * 3.6 = 100.8).
    CHECK(pNackt.koerperTrefferNah == 4);
    CHECK(pNackt.kopfTrefferNah == 1);
    CHECK(pNackt.ttkKopf25m == doctest::Approx(0.0f));
    CHECK(pNackt.ttkKoerper25m == doctest::Approx(3.0f * (60.0f / m4Nackt.feuerrate)));
    CHECK(pNackt.dps == doctest::Approx(m4Nackt.schaden * m4Nackt.feuerrate / 60.0f));
    CHECK(pNackt.hoerweiteMeter == doctest::Approx(werte.wahrnehmung.hoerweiteSchuss * m4Nackt.lautstaerke));
    CHECK(pNackt.nachladenLeer == doctest::Approx(m4Nackt.nachladezeit + m4Nackt.nachladenLeer));

    // Mit Schalldaempfer sinkt die Schuss-Hoerweite deutlich.
    Bau mitSchall;
    mitSchall.in(Slot::Muendung) = "schalldaempfer";
    const PraxisWerte pSchall = berechnePraxisWerte(werte, berechneWaffe(werte, mitSchall, WaffenKlasse::Sturmgewehr));
    CHECK(pSchall.hoerweiteMeter < pNackt.hoerweiteMeter);

    // Aendert sich soldat.gesundheit (z. B. aus enemies.toml), steigen die noetigen Treffer automatisch.
    Werte mehrHp = werte;
    mehrHp.soldat.gesundheit = 200.0f;
    const PraxisWerte p200 = berechnePraxisWerte(mehrHp, m4Nackt);
    CHECK(p200.koerperTrefferNah > pNackt.koerperTrefferNah);
    CHECK(p200.ttkKoerper25m > pNackt.ttkKoerper25m);

    // Einzelnachladen (Remington 870): volles Nachladen aus leer > 1 Patrone.
    const WaffenWerte schrot = berechneWaffe(werte, Bau{}, WaffenKlasse::Schrotflinte);
    const PraxisWerte pSchrot = berechnePraxisWerte(werte, schrot);
    CHECK(pSchrot.einzelnNachladen);
    CHECK(pSchrot.nachladenLeer > pSchrot.nachladenTaktisch);
    CHECK(pSchrot.koerperTrefferNah == 1);

    // Einzelschuss-Projektilwaffe (echte Taktische Armbrust, Magazin = 1, lautlos): DPS nutzt Nachladezyklus, TTK inkl. Flugzeit.
    CHECK(WAFFEN_ANZAHL == 17);
    const WaffenWerte armbrust = berechneWaffe(werte, Bau{}, WaffenKlasse::Armbrust);
    const PraxisWerte pArmbrust = berechnePraxisWerte(werte, armbrust, 25.0f);
    CHECK(pArmbrust.koerperTrefferNah == 1);
    CHECK(pArmbrust.kopfTrefferNah == 1);
    CHECK(pArmbrust.hoerweiteMeter == doctest::Approx(0.0f));
    CHECK(pArmbrust.ttkKoerper25m == doctest::Approx(25.0f / armbrust.projektilTempo));
    CHECK(pArmbrust.dps == doctest::Approx(armbrust.schaden / std::max(60.0f / armbrust.feuerrate, armbrust.nachladezeit)));

    // Weitere neue Waffen (AA-12, Revolver, Deagle, P90, Vector): realistische Praxis-Zahlen.
    const PraxisWerte pAa12 = berechnePraxisWerte(werte, berechneWaffe(werte, Bau{}, WaffenKlasse::Aa12));
    CHECK_FALSE(pAa12.einzelnNachladen);
    CHECK(pAa12.koerperTrefferNah == 1);
    const PraxisWerte pRev = berechnePraxisWerte(werte, berechneWaffe(werte, Bau{}, WaffenKlasse::Revolver));
    CHECK(pRev.einzelnNachladen);
    CHECK(pRev.kopfTrefferNah == 1);
    CHECK(pRev.nachladenLeer > pRev.nachladenTaktisch);
    const PraxisWerte pDeagle = berechnePraxisWerte(werte, berechneWaffe(werte, Bau{}, WaffenKlasse::Deagle));
    CHECK(pDeagle.kopfTrefferNah == 1);
    CHECK(pDeagle.koerperTrefferNah == 2);
    const PraxisWerte pVector = berechnePraxisWerte(werte, berechneWaffe(werte, Bau{}, WaffenKlasse::Vector));
    const PraxisWerte pP90 = berechnePraxisWerte(werte, berechneWaffe(werte, Bau{}, WaffenKlasse::P90));
    CHECK(pVector.dps > pP90.dps); // 1200/min vs 950/min bei aehnlichem Schaden
}

TEST_CASE("Werkbank Zufalls-Bau: deterministisch, respektiert Freischaltungen, Sandkasten und Abwechslung") {
    const auto wertePtr = ladeTestWerte();
    REQUIRE(wertePtr != nullptr);
    const Werte& werte = *wertePtr;

    // 1. Determinismus: gleiche Saat liefert exakt denselben Bau.
    Zufall z1(1337), z2(1337);
    const Bau a = erzeugeZufallsBau(werte, WaffenKlasse::Sturmgewehr, nullptr, z1);
    const Bau b = erzeugeZufallsBau(werte, WaffenKlasse::Sturmgewehr, nullptr, z2);
    CHECK(a == b);
    CHECK_FALSE(a.leer());

    // 2. Verschiedene Saaten erzeugen Abwechslung (und auch mal leere Slots).
    std::set<std::string> varianten;
    bool hatteLeerenSlot = false;
    for (std::uint64_t saat = 1; saat <= 24; ++saat) {
        Zufall gen(saat * 97 + 3);
        const Bau bau = erzeugeZufallsBau(werte, WaffenKlasse::Sturmgewehr, nullptr, gen, true, 0.25f);
        Bau kopie = bau;
        CHECK(bereinige(kopie, werte, WaffenKlasse::Sturmgewehr) == 0); // 100 % gueltig
        CHECK(kopie == bau);
        varianten.insert(alsText(bau));
        for (int s = 0; s < SLOT_ANZAHL; ++s) {
            const Slot sl = static_cast<Slot>(s);
            if (!istKosmetik(sl) && hatSlot(werte, WaffenKlasse::Sturmgewehr, sl) && bau.in(sl).empty()) {
                hatteLeerenSlot = true;
            }
        }
    }
    CHECK(varianten.size() >= 10);
    CHECK(hatteLeerenSlot);

    // 3. Respektiert Freischaltungen (frischer Spielstand: Level 1 -> nur ab Level 1 freie Teile, gesperrte Waffe leer).
    Fortschritt frisch;
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse k = static_cast<WaffenKlasse>(i);
        Zufall gen(100 + static_cast<std::uint64_t>(i));
        const Bau bau = erzeugeZufallsBau(werte, k, &frisch, gen, true, 0.0f);
        if (!waffeFrei(werte, frisch, k)) {
            CHECK(bau.leer());
            continue;
        }
        for (int s = 0; s < SLOT_ANZAHL; ++s) {
            const std::string& id = bau.teil[static_cast<std::size_t>(s)];
            if (id.empty()) continue;
            CAPTURE(waffenKennung(k));
            CAPTURE(id);
            CHECK(teilFrei(werte, frisch, k, id));
            const AttachmentWerte* att = findeAttachment(werte, id, k);
            REQUIRE(att != nullptr);
            CHECK(att->slot == static_cast<Slot>(s));
        }
        // wirksamesLoadout darf nichts mehr herauswerfen.
        Loadout lo;
        lo.bauVon(k) = bau;
        const Loadout wirksam = wirksamesLoadout(lo, werte, &frisch);
        CHECK(wirksam.bauVon(k) == bau);
    }

    // 4. Sandkasten (f == nullptr): alle Waffen (auch sonst gesperrte) koennen zufaellig gebaut werden.
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse k = static_cast<WaffenKlasse>(i);
        Zufall gen(500 + static_cast<std::uint64_t>(i));
        const Bau bau = erzeugeZufallsBau(werte, k, nullptr, gen, false, 0.0f);
        CHECK_FALSE(bau.leer());
        for (int s = 0; s < SLOT_ANZAHL; ++s) {
            const Slot sl = static_cast<Slot>(s);
            if (istKosmetik(sl)) CHECK(bau.in(sl).empty());
        }
    }
}

TEST_CASE("Werkbank Kategorie-Kuerzel: alle 8 Kategorien und alle 16 Waffen liefern exakte Text-Kuerzel") {
    CHECK(KATEGORIE_ANZAHL == 8);
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Sturmgewehre)) == "AR");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Maschinenpistolen)) == "SMG");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Schrotflinten)) == "SCHROT");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Dmr)) == "DMR");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Scharfschuetzengewehre)) == "SNIPER");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Lmgs)) == "LMG");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Pistolen)) == "PISTOLE");
    CHECK(std::string(kategorieKurzName(WaffenKategorie::Spezialwaffen)) == "SPEZIAL");

    // Alle 16 Waffen muessen ein gueltiges, nicht-leeres Kuerzel liefern.
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Sturmgewehr)) == "AR");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::SturmgewehrLeise)) == "AR");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Mp)) == "SMG");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::P90)) == "SMG");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Vector)) == "SMG");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Schrotflinte)) == "SCHROT");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Aa12)) == "SCHROT");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Dmr)) == "DMR");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Scharfschuetze)) == "SNIPER");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Lmg)) == "LMG");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Pistole)) == "PISTOLE");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Deagle)) == "PISTOLE");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Revolver)) == "PISTOLE");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Granatwerfer)) == "SPEZIAL");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Armbrust)) == "SPEZIAL");
    CHECK(std::string(waffenKategorieKurzName(WaffenKlasse::Rpg)) == "SPEZIAL");

    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse k = static_cast<WaffenKlasse>(i);
        const std::string kurz = waffenKategorieKurzName(k);
        CHECK_FALSE(kurz.empty());
        CHECK(kurz == kategorieKurzName(waffenKategorie(k)));
    }
}

TEST_CASE("KillstreakArt: Metadaten, Loadout-Standardwerte, Serialisierung, builds.toml und Abwaertskompatibilitaet") {
    const auto wertePtr = ladeTestWerte();
    REQUIRE(wertePtr != nullptr);
    const Werte& werte = *wertePtr;

    // 1. Metadaten, Standard-Kills (5 / 9 / 13) und Slot-Tasten ([4] / [5] / [6])
    CHECK(KILLSTREAK_ANZAHL == 8); // Grundgerüst 29.11.2026: 5 neue Killserien
    CHECK(KILLSTREAK_PLAETZE == 3);
    CHECK(std::string(killstreakPlatzTaste(0)) == "[4]");
    CHECK(std::string(killstreakPlatzTaste(1)) == "[5]");
    CHECK(std::string(killstreakPlatzTaste(2)) == "[6]");
    CHECK(std::string(killstreakPlatzTaste(3)) == "");

    const KillstreakInfo uav = killstreakInfo(KillstreakArt::Uav);
    const KillstreakInfo moerser = killstreakInfo(KillstreakArt::Moerserschlag);
    const KillstreakInfo overdrive = killstreakInfo(KillstreakArt::Overdrive);
    CHECK(uav.standardKills == 5);
    CHECK(moerser.standardKills == 9);
    CHECK(overdrive.standardKills == 13);
    CHECK(killstreakKills(werte.killstreaks, KillstreakArt::Uav) == 5);
    CHECK(killstreakKills(werte.killstreaks, KillstreakArt::Moerserschlag) == 9);
    CHECK(killstreakKills(werte.killstreaks, KillstreakArt::Overdrive) == 13);
    CHECK(std::string(uav.kennung) == "uav");
    CHECK(std::string(moerser.kennung) == "moerser");
    CHECK(std::string(overdrive.kennung) == "overdrive");
    CHECK(std::string(uav.symbol) == "streak_uav");
    CHECK(std::string(moerser.symbol) == "streak_moerser");
    CHECK(std::string(overdrive.symbol) == "streak_overdrive");
    CHECK(killstreakAusKennung("uav") == KillstreakArt::Uav);
    CHECK(killstreakAusKennung("moerser") == KillstreakArt::Moerserschlag);
    CHECK(killstreakAusKennung("moerserschlag") == KillstreakArt::Moerserschlag);
    CHECK(killstreakAusKennung("overdrive") == KillstreakArt::Overdrive);
    CHECK_FALSE(killstreakAusKennung("unbekannt").has_value());

    // 2. Standard-Loadout hat {Uav, Moerserschlag, Overdrive} und schreibt im Standardfall KEIN ;killstreaks= (100 % abwaertskompatibel!)
    Loadout standard;
    CHECK(standard.killstreaks == STANDARD_KILLSTREAKS);
    CHECK(alsText(standard) == "primaer=sturmgewehr");
    CHECK(alsTextMitgenommen(standard) == "primaer=sturmgewehr");

    // 3. Alte --bau Texte & alte builds.toml ohne killstreaks-Feld lesen sauber den Standard
    const Loadout altLoadout = loadoutAusText("primaer=mp;taktisch=rauch;mp:optik=rotpunkt");
    CHECK(altLoadout.killstreaks == STANDARD_KILLSTREAKS);
    CHECK(alsText(altLoadout) == "primaer=mp;taktisch=rauch;mp:optik=rotpunkt");

    const Loadout vorM4 = loadoutAusText("optik=rotpunkt,taktisch=rauch");
    CHECK(vorM4.killstreaks == STANDARD_KILLSTREAKS);

    const std::string altBautenToml =
        "aktuell = \"primaer=mp;mp:optik=holo\"\n"
        "platz_1 = \"primaer=lmg;perks=zaeh\"\n";
    const BauSpeicher altSpeicher = bauSpeicherAusText(altBautenToml, werte);
    CHECK(altSpeicher.aktuell.killstreaks == STANDARD_KILLSTREAKS);
    CHECK(altSpeicher.belegt[0]);
    CHECK(altSpeicher.platz[0].killstreaks == STANDARD_KILLSTREAKS);

    // 4. Benutzerdefinierte Killstreak-Reihenfolge: Roundtrip ueber --bau Text, alsTextMitgenommen & BauSpeicher (builds.toml)
    Loadout eigen;
    eigen.primaer = WaffenKlasse::Vector;
    setzeKillstreakPlatz(eigen, 0, KillstreakArt::Overdrive);
    CHECK(eigen.killstreaks[0] == KillstreakArt::Overdrive);
    CHECK(eigen.killstreaks[1] == KillstreakArt::Moerserschlag);
    CHECK(eigen.killstreaks[2] == KillstreakArt::Uav);

    const std::string eigenText = alsText(eigen);
    CHECK(eigenText.find(";killstreaks=overdrive,moerser,uav") != std::string::npos);
    CHECK(loadoutAusText(eigenText) == eigen);
    CHECK(loadoutAusText(alsTextMitgenommen(eigen)) == eigen);

    // Standalone killstreaks=... CLI-String ohne Semikolon
    const Loadout nurKs = loadoutAusText("killstreaks=moerser,overdrive,uav");
    CHECK(nurKs.killstreaks[0] == KillstreakArt::Moerserschlag);
    CHECK(nurKs.killstreaks[1] == KillstreakArt::Overdrive);
    CHECK(nurKs.killstreaks[2] == KillstreakArt::Uav);

    // Roundtrip ueber BauSpeicher (builds.toml)
    BauSpeicher speicher;
    speicher.aktuell = eigen;
    speicher.platz[2] = nurKs;
    speicher.belegt[2] = true;
    const BauSpeicher geladen = bauSpeicherAusText(alsText(speicher), werte);
    CHECK(geladen.aktuell == eigen);
    CHECK(geladen.belegt[2]);
    CHECK(geladen.platz[2] == nurKs);

    // 5. Duplikate / ungueltige Eintraege werden in bereinige() deterministisch repariert
    Loadout doppelt = loadoutAusText("primaer=sturmgewehr;killstreaks=uav,uav,gibtesnicht");
    const int korrigiert = bereinige(doppelt, werte);
    CHECK(korrigiert >= 1);
    std::set<KillstreakArt> eindeutig(doppelt.killstreaks.begin(), doppelt.killstreaks.end());
    CHECK(eindeutig.size() == 3);
}

TEST_CASE("KillstreakArt im Spielkern: konfigurierte Plaetze aus Loadout werden auf Tasten 4/5/6 respektiert") {
    Werte w = *ladeTestWerte();
    w.killstreaks.uavKills = 1;
    w.killstreaks.moerserKills = 2;
    w.killstreaks.overdriveKills = 3;
    const auto werte = std::make_shared<const Werte>(w);

    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}};

    // Platz 0 ([4]) = Overdrive (3 Kills), Platz 1 ([5]) = UAV (1 Kill), Platz 2 ([6]) = Moerserschlag (2 Kills).
    Loadout lo;
    lo.killstreaks = {KillstreakArt::Overdrive, KillstreakArt::Uav, KillstreakArt::Moerserschlag};

    Spiel spiel(k, werte, 77, lo);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();

    // 1 Kill -> Platz 1 (Bit 1, UAV) muss bereit werden, Platz 0 (Bit 0, Overdrive) noch NICHT!
    const Vec3 ort{0.0f, 0.0f, 8.0f};
    REQUIRE(spiel.setzeGegner(GegnerTyp::Soldat, ort, 0.0f) >= 0);
    spiel.versetzeSpieler(ort + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
    laufe(spiel, 0, 2);
    spiel.schritt({TASTE_MESSER, 0.0f, 0.0f});
    laufe(spiel, 0, sekunden(werte->messer.dauer) + 3);

    CHECK(spiel.zustand().spieler.killstreak == 1);
    CHECK((spiel.zustand().spieler.streakBereitMaske & (1u << 0)) == 0);
    CHECK((spiel.zustand().spieler.streakBereitMaske & (1u << 1)) != 0);

    // Taste 5 (TASTE_STREAK_2, Platz 1) loest nun die konfigurierte UAV aus!
    spiel.schritt({TASTE_STREAK_2, 0.0f, 0.0f});
    CHECK(spiel.zustand().wellen.uavRest > 1.0f);
    CHECK((spiel.zustand().spieler.streakBereitMaske & (1u << 1)) == 0);
}
