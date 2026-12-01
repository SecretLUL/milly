// Gruppe „feld“ (Welle 2, 29.11.2026): Tests der Spielwirkung von Sanitäter-Station, Spezial-Magazin und
// Notfall-Adrenalin – offline (Solo), im Koop-Spielkern des Servers und echt über das Netz (lokaler KoopServer auf
// 127.0.0.1:27971 mit zwei Netz-Clients; der zweite ist NICHT der Host).
// Diese Datei gehört der Gruppe „feld“.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/figures.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/net_bytes.h"

#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte feldKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}};
    return k;
}

Loadout feldLoadout(FeldAusruestungArt art) {
    Loadout l;
    l.feld = art;
    return l;
}

std::unique_ptr<Spiel> feldSpiel(FeldAusruestungArt art, std::shared_ptr<const Werte> werte, std::uint64_t saat = 11,
                                 Loadout l = {}) {
    l.feld = art;
    auto s = std::make_unique<Spiel>(feldKarte(), std::move(werte), saat, l);
    s->stoppeWellen();
    s->setzeGegnerStehen(true);
    s->zustandVeraenderbar().spieler.feldLadung = 1.0f;
    return s;
}

int zaehleArt(const std::vector<Ereignis>& liste, EreignisArt art, int wert = -9999) {
    int n = 0;
    for (const Ereignis& e : liste) n += (e.art == art && (wert == -9999 || e.wert == wert)) ? 1 : 0;
    return n;
}

const SoldatZustand& gegner(const Spiel& spiel, int nummer) {
    return spiel.zustand().soldaten[static_cast<std::size_t>(nummer)];
}

Vec3 teilMitte(const SoldatZustand& g, TeilArt teil, Vec3 versatz = {0.0f, 0.0f, 0.0f}) {
    const FigurPose pose = berechnePose(g.figur);
    return transformierePunkt(pose[static_cast<std::size_t>(teil)].welt, versatz);
}

// Ein Schuss im Visier auf einen Punkt; liefert den Schaden am Gegner.
float schussAuf(Spiel& spiel, int g, Vec3 punkt) {
    const Blick blick = zieleAuf(spiel, punkt);
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 30, blick.gier, blick.neigung);
    const float vorher = gegner(spiel, g).gesundheit;
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    laufe(spiel, TASTE_ZIELEN, 2, blick.gier, blick.neigung);
    return vorher - gegner(spiel, g).gesundheit;
}

} // namespace

TEST_CASE("Feld neu: Kennungen, Werte und Netz-Block der drei neuen Feld-Ausruestungen") {
    for (FeldAusruestungArt art : {FeldAusruestungArt::SanitaeterStation, FeldAusruestungArt::SpezialMagazin,
                                   FeldAusruestungArt::NotfallAdrenalin}) {
        CHECK(feldAusKennung(feldKennung(art)) == art);
        CHECK_FALSE(istFeldKiste(art));
    }
    const auto werte = ladeTestWerte();
    CHECK(werte->sanitaeter.radius == doctest::Approx(4.5f));
    CHECK(werte->sanitaeter.dauer == doctest::Approx(19.0f));
    CHECK(werte->sanitaeter.explosionSchaden > 0.0f);
    CHECK(werte->spezialMagazin.schadenFaktor == doctest::Approx(1.37f));
    CHECK(werte->feld.cooldownAdrenalin == doctest::Approx(150.0f));
    CHECK(werte->adrenalin.hpAnteil > 0.0f);

    PaketSnapshot snap;
    snap.spieler.feldNeu.spezialMagazinSchuss = 12;
    snap.spieler.feldNeu.imHeilRing = true;
    const auto roh = packeSnapshot(snap);
    PaketSnapshot r;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), r));
    CHECK(r.spieler.feldNeu == snap.spieler.feldNeu);
    // Netz-Bytes des eigenen Blocks im schlimmsten Fall: Flags + Varint(Schuss <= 16383) + Schutz + Aufstehen = 5 B.
    netzbytes::Schreiber w(0);
    FeldNeuSpieler voll;
    voll.spezialMagazinSchuss = 16383;
    voll.adrenalinSchutzRest = 25.0f;
    voll.aufstehAnteil = 1.0f;
    voll.imHeilRing = true;
    schreibeFeldNeuSpieler(w, voll);
    CHECK(w.buf.size() == 1 + 5); // 1 B = Paket-Art des Test-Schreibers
}

TEST_CASE("Sanitaeter-Station: heilt im Ring in der Regenerationspause, auch im Hardcore, und nach 19 s nicht mehr") {
    const auto werte = ladeTestWerte();
    const SanitaeterWerte& sw = werte->sanitaeter;
    REQUIRE(werte->spieler.regenerationVerzoegerung > 2.5f);

    for (const bool hardcore : {false, true}) {
        CAPTURE(hardcore);
        auto spiel = feldSpiel(FeldAusruestungArt::SanitaeterStation, werte);
        if (hardcore) spiel->setzeHardcore(true);
        spiel->schritt({});
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
        CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::SanitaeterAufgestellt) == 1);
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(0.0f));
        const SanitaeterStation st = spiel->zustand().feldKs.feld.stationen[0];
        CHECK(st.dauer == doctest::Approx(sw.dauer));
        CHECK(st.gesundheit == doctest::Approx(sw.stationHp));
        CHECK(laenge(st.ort - spiel->zustand().spieler.ort) < 1.5f);

        // Treffer: Die normale Regeneration pausiert jetzt 4 s; im Ring heilt die Station trotzdem.
        spiel->setzePanzerung(0.0f);
        spiel->schadeSpieler(60.0f, {0.0f, 0.0f, 10.0f});
        const float hpNachTreffer = spiel->zustand().spieler.gesundheit;
        REQUIRE(hpNachTreffer < spiel->zustand().spieler.gesundheitMax - 30.0f);
        laufe(*spiel, 0, sekunden(2.0f));
        CHECK(spiel->zustand().spieler.feldNeu.imHeilRing);
        CHECK(spiel->zustand().spieler.gesundheit == doctest::Approx(hpNachTreffer + 2.0f * sw.heilungProSek).epsilon(0.03));

        // Station läuft nach 19 s ab (Ereignis „aus“), der Ring-Hinweis verschwindet.
        bool ausGesehen = false;
        for (int t = 0; t < sekunden(sw.dauer) && !spiel->zustand().feldKs.feld.stationen.empty(); ++t) {
            spiel->schritt({});
            ausGesehen = ausGesehen || zaehleArt(spiel->ereignisse(), EreignisArt::SanitaeterAus, 0) > 0;
        }
        CHECK(spiel->zustand().feldKs.feld.stationen.empty());
        CHECK(ausGesehen);
        spiel->schritt({});
        CHECK_FALSE(spiel->zustand().spieler.feldNeu.imHeilRing);

        // Erneuter Treffer: ohne Station keine Heilung in der Regenerationspause.
        spiel->setzePanzerung(0.0f);
        spiel->schadeSpieler(40.0f, {0.0f, 0.0f, 10.0f});
        const float hp2 = spiel->zustand().spieler.gesundheit;
        laufe(*spiel, 0, sekunden(2.0f));
        CHECK(spiel->zustand().spieler.gesundheit == doctest::Approx(hp2));
    }

    // Gegenprobe ohne Station: In den ersten 2 s nach einem Treffer heilt nichts.
    auto ohne = feldSpiel(FeldAusruestungArt::SanitaeterStation, werte);
    ohne->schritt({});
    ohne->setzePanzerung(0.0f);
    ohne->schadeSpieler(60.0f, {0.0f, 0.0f, 10.0f});
    const float hp = ohne->zustand().spieler.gesundheit;
    laufe(*ohne, 0, sekunden(2.0f));
    CHECK(ohne->zustand().spieler.gesundheit == doctest::Approx(hp));
    CHECK_FALSE(ohne->zustand().spieler.feldNeu.imHeilRing);
}

TEST_CASE("Sanitaeter-Station: hoechstens eine eigene Station, Heil-Ring nur im Radius, Explosionen zerstoeren sie") {
    const auto werte = ladeTestWerte();
    auto spiel = feldSpiel(FeldAusruestungArt::SanitaeterStation, werte);
    spiel->setzeUnverwundbar(true);
    spiel->schritt({});
    spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
    REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
    // Zweite Station ersetzt die erste.
    spiel->zustandVeraenderbar().spieler.feldLadung = 1.0f;
    laufe(*spiel, 0, 20);
    spiel->schritt({TASTE_FELD_AUSRUESTUNG, PI, 0.0f});
    CHECK(spiel->zustand().feldKs.feld.stationen.size() == 1);
    CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::SanitaeterAus) == 1);
    CHECK(spiel->zustand().feldKs.feld.stationen[0].alter < 0.05f);

    // Außerhalb des Radius kein Ring.
    const Vec3 ort = spiel->zustand().feldKs.feld.stationen[0].ort;
    spiel->versetzeSpieler(ort + Vec3{werte->sanitaeter.radius + 1.0f, 0.0f, 0.0f}, 0.0f);
    spiel->schritt({});
    CHECK_FALSE(spiel->zustand().spieler.feldNeu.imHeilRing);
    spiel->versetzeSpieler(ort + Vec3{werte->sanitaeter.radius - 0.5f, 0.0f, 0.0f}, 0.0f);
    spiel->schritt({});
    CHECK(spiel->zustand().spieler.feldNeu.imHeilRing);

    // Eigene Splittergranaten in der Hand gekocht, direkt neben der Station: Explosionen beschädigen sie bis „zerstört“.
    spiel->versetzeSpieler(ort + Vec3{0.8f, 0.0f, 0.0f}, 0.0f);
    bool zerstoert = false;
    for (int g = 0; g < 4 && !zerstoert; ++g) {
        spiel->zustandVeraenderbar().spieler.splitterGranaten = 2;
        for (int t = 0; t < 300 && !zerstoert; ++t) {
            spiel->schritt({TASTE_GRANATE, 0.0f, 0.0f});
            zerstoert = zaehleArt(spiel->ereignisse(), EreignisArt::SanitaeterAus, 1) > 0;
            if (!spiel->zustand().feldKs.feld.stationen.empty()) {
                CHECK(spiel->zustand().feldKs.feld.stationen[0].gesundheit <= werte->sanitaeter.stationHp);
            }
        }
        spiel->schritt({});
        zerstoert = zerstoert || zaehleArt(spiel->ereignisse(), EreignisArt::SanitaeterAus, 1) > 0;
    }
    CHECK(zerstoert);
    CHECK(spiel->zustand().feldKs.feld.stationen.empty());
}

TEST_CASE("Sanitaeter-Station (Koop-Spielkern): Aufheben im Ring ist schneller, verletzter Mitspieler wird geheilt") {
    Werte wk = *ladeTestWerte();
    wk.splitter.eigenschadenFaktor = 2.5f; // eine gekochte Granate legt den Spieler um (wie test_ausruestung_neu)
    const auto werte = std::make_shared<const Werte>(wk);
    const Loadout l = feldLoadout(FeldAusruestungArt::SanitaeterStation);

    // Liefert den Aufhebe-Fortschritt nach `takte` Takten [E]; mitStation: Station zwischen beiden Spielern.
    auto aufhebeFortschritt = [&](bool mitStation, int takte) {
        auto spiel = std::make_unique<Spiel>(feldKarte(), werte, 77, l);
        spiel->aktiviereKoop(true);
        spiel->stoppeWellen();
        REQUIRE(spiel->fuegeKoopSpielerHinzu(0, "Alpha", l, false));
        REQUIRE(spiel->fuegeKoopSpielerHinzu(1, "Bravo", l, false));
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true};
        std::array<Eingabe, MAX_KOOP_SPIELER> eHin{};
        eHin[0].gier = PI * 0.5f;
        eHin[0].tasten = TASTE_VOR;
        for (int t = 0; t < 20; ++t) spiel->schrittKoop(eHin, aktiv);
        for (int g = 0; g < 3 && !spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++g) {
            std::array<Eingabe, MAX_KOOP_SPIELER> eGran{};
            eGran[1].tasten = TASTE_GRANATE;
            for (int t = 0; t < 200 && !spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++t) spiel->schrittKoop(eGran, aktiv);
            spiel->schrittKoop({}, aktiv);
        }
        REQUIRE(spiel->zustandFuerSpieler(1).spieler.amBodenLiegt);
        if (mitStation) {
            SanitaeterStation st;
            st.besitzer = 0;
            st.ort = spiel->zustandFuerSpieler(1).spieler.ort;
            st.dauer = werte->sanitaeter.dauer;
            st.gesundheit = werte->sanitaeter.stationHp;
            spiel->zustandVeraenderbar().feldKs.feld.stationen.push_back(st);
            spiel->schrittKoop({}, aktiv);
            CHECK(spiel->zustandFuerSpieler(1).spieler.feldNeu.imHeilRing); // auch am Boden: Ring-Hinweis
            CHECK(spiel->zustandFuerSpieler(1).spieler.gesundheit == doctest::Approx(0.0f)); // heilt Liegende nicht hoch
        }
        std::array<Eingabe, MAX_KOOP_SPIELER> eHeb{};
        eHeb[0].tasten = TASTE_PLATTE;
        for (int t = 0; t < takte; ++t) spiel->schrittKoop(eHeb, aktiv);
        return spiel->zustandFuerSpieler(1).spieler.aufhebeFortschritt;
    };
    const int takte = 30;
    const float ohne = aufhebeFortschritt(false, takte);
    const float mit = aufhebeFortschritt(true, takte);
    REQUIRE(ohne > 0.0f);
    MESSAGE("Aufhebe-Fortschritt nach 0,5 s: ohne Station " << ohne << ", im Ring " << mit);
    CHECK(mit == doctest::Approx(ohne / werte->sanitaeter.aufhebenFaktor).epsilon(0.03));

    // Ein verletzter (stehender) Mitspieler im Ring wird geheilt, auch in seiner Regenerationspause.
    Werte wl = *ladeTestWerte();
    wl.splitter.eigenschadenFaktor = 2.0f; // eine Granate (~210-300) frisst die Panzerung (180) und verletzt, legt aber nicht um
    const auto werteLeicht = std::make_shared<const Werte>(wl);
    auto spiel = std::make_unique<Spiel>(feldKarte(), werteLeicht, 78, l);
    spiel->aktiviereKoop(true);
    spiel->stoppeWellen();
    REQUIRE(spiel->fuegeKoopSpielerHinzu(0, "Alpha", l, false));
    REQUIRE(spiel->fuegeKoopSpielerHinzu(1, "Bravo", l, false));
    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true};
    std::array<Eingabe, MAX_KOOP_SPIELER> eGran{};
    eGran[1].tasten = TASTE_GRANATE;
    float hp1 = spiel->zustandFuerSpieler(1).spieler.gesundheit + spiel->zustandFuerSpieler(1).spieler.panzerung;
    for (int t = 0; t < 240; ++t) {
        spiel->schrittKoop(eGran, aktiv);
        const SpielerZustand& s1 = spiel->zustandFuerSpieler(1).spieler;
        if (s1.gesundheit < s1.gesundheitMax - 10.0f) break;
    }
    spiel->schrittKoop({}, aktiv);
    const SpielerZustand s1 = spiel->zustandFuerSpieler(1).spieler;
    REQUIRE_FALSE(s1.amBodenLiegt);
    REQUIRE(s1.gesundheit < s1.gesundheitMax - 10.0f);
    hp1 = s1.gesundheit;
    // Spieler 0 stellt die Station mit [C] auf (Blick zu Spieler 1).
    std::array<Eingabe, MAX_KOOP_SPIELER> eC{};
    eC[0].tasten = TASTE_FELD_AUSRUESTUNG;
    eC[0].gier = PI * 0.5f;
    spiel->schrittKoop(eC, aktiv);
    REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
    CHECK(spiel->zustand().feldKs.feld.stationen[0].besitzer == 0);
    for (int t = 0; t < sekunden(1.0f); ++t) spiel->schrittKoop({}, aktiv);
    const SpielZustand z1 = spiel->zustandFuerSpieler(1);
    CHECK(z1.spieler.feldNeu.imHeilRing);
    CHECK(z1.spieler.gesundheit == doctest::Approx(hp1 + werte->sanitaeter.heilungProSek).epsilon(0.05));
    // Mitspieler-Bits: Spieler 0 sieht Spieler 1 „im Heil-Ring“ (Bit 1).
    const SpielZustand z0 = spiel->zustandFuerSpieler(0);
    REQUIRE(z0.mitspieler.size() == 1);
    CHECK((z0.mitspieler[0].feldNeuBits & 2u) != 0u);
}

TEST_CASE("Spezial-Magazin: +37 % Schaden, voller Panzer- und Helmdurchschlag, nach dem Nachladen weg") {
    const auto werte = ladeTestWerte();
    const SpezialMagazinWerte& sm = werte->spezialMagazin;
    const auto& gewehr = werte->sturmgewehr;
    const JuggernautWerte& j = werte->juggernaut;
    REQUIRE(sm.schadenFaktor == doctest::Approx(1.37f));

    // Hilfsfunktion: [C] löst jetzt die echte Nachlade-Animation aus (Ammar, 29.11.2026) und setzt das
    // Spezial-Magazin beim Abschluss ein.
    auto ladeSpezialFertig = [&](Spiel& sp) {
        sp.schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(sp.zustand().waffe.laedtNach);
        int geladenEv = 0;
        for (int t = 0; t < sekunden(6.0f) && sp.zustand().waffe.laedtNach; ++t) {
            sp.schritt({});
            geladenEv += zaehleArt(sp.ereignisse(), EreignisArt::SpezialMagazinGeladen);
        }
        REQUIRE_FALSE(sp.zustand().waffe.laedtNach);
        return geladenEv;
    };

    // Ungepanzerter Soldat, Brust: genau +37 %.
    auto brustSchaden = [&](GegnerTyp typ, bool spezial) {
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 21);
        spiel->setzeUnverwundbar(true);
        const int g = spiel->setzeGegner(typ, {0.0f, 0.0f, 8.0f}, 0.0f);
        REQUIRE(g >= 0);
        spiel->schritt({});
        if (spezial) {
            const int ev = ladeSpezialFertig(*spiel);
            REQUIRE(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == spiel->zustand().waffe.munition);
            CHECK(ev == 1);
            CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(0.0f));
        } else {
            spiel->schritt({});
        }
        const int vorher = spiel->zustand().spieler.feldNeu.spezialMagazinSchuss;
        const float schaden = schussAuf(*spiel, g, teilMitte(gegner(*spiel, g), TeilArt::Brust, {0.0f, 0.1f, 0.0f}));
        if (spezial) CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == vorher - 1);
        return schaden;
    };
    const float soldatNormal = brustSchaden(GegnerTyp::Soldat, false);
    const float soldatSpezial = brustSchaden(GegnerTyp::Soldat, true);
    MESSAGE("Soldat Brust: normal " << soldatNormal << ", Spezial " << soldatSpezial);
    CHECK(soldatNormal == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor));
    CHECK(soldatSpezial == doctest::Approx(soldatNormal * sm.schadenFaktor));

    // Juggernaut, Brust: Körperpanzer schützt normal (panzer_faktor), Spezialmunition schlägt voll durch.
    const float juggNormal = brustSchaden(GegnerTyp::Juggernaut, false);
    const float juggSpezial = brustSchaden(GegnerTyp::Juggernaut, true);
    MESSAGE("Juggernaut Brust: normal " << juggNormal << ", Spezial " << juggSpezial);
    CHECK(juggNormal == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * j.panzerFaktor));
    CHECK(juggSpezial == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * sm.schadenFaktor));

    // Helm: Ein normaler Kopftreffer prallt am Helm ab; ein Spezial-Kopftreffer reißt ihn weg und trifft voll.
    for (const bool spezial : {false, true}) {
        CAPTURE(spezial);
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 22);
        spiel->setzeUnverwundbar(true);
        const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 12.0f}, 0.0f);
        REQUIRE(gegner(*spiel, g).helm);
        spiel->schritt({});
        if (spezial) (void)ladeSpezialFertig(*spiel);
        else spiel->schritt({});
        const float schaden = schussAuf(*spiel, g, teilMitte(gegner(*spiel, g), TeilArt::Kopf));
        if (spezial) {
            CHECK_FALSE(gegner(*spiel, g).helm);
            CHECK(schaden == doctest::Approx(gewehr.schaden * gewehr.kopfFaktor * sm.schadenFaktor).epsilon(0.02));
        } else {
            CHECK(gegner(*spiel, g).helm);
            CHECK(schaden == doctest::Approx(0.0f));
        }
    }

    // Nach dem Nachladen ist die Wirkung weg.
    auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 23);
    spiel->setzeUnverwundbar(true);
    const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 8.0f}, 0.0f);
    spiel->schritt({});
    (void)ladeSpezialFertig(*spiel);
    const Vec3 brust = teilMitte(gegner(*spiel, g), TeilArt::Brust, {0.0f, 0.1f, 0.0f});
    CHECK(schussAuf(*spiel, g, brust) == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * sm.schadenFaktor));
    REQUIRE(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss > 0);
    spiel->schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    REQUIRE(spiel->zustand().waffe.laedtNach);
    for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) spiel->schritt({});
    REQUIRE_FALSE(spiel->zustand().waffe.laedtNach);
    CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0);
    CHECK(schussAuf(*spiel, g, brust) == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * j.panzerFaktor));
}

TEST_CASE("Spezial-Magazin: Waffenwechsel parkt die Spezialpatronen, leer endet es, Projektilwaffen nicht auslösbar") {
    const auto werte = ladeTestWerte();
    const auto& gewehr = werte->sturmgewehr;
    // Wechsel zur Pistole und zurück: Die Spezialpatronen stecken weiter im Gewehr-Magazin.
    {
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 31);
        spiel->setzeUnverwundbar(true);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, 0.0f);
        spiel->schritt({});
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) spiel->schritt({});
        const int geladen = spiel->zustand().spieler.feldNeu.spezialMagazinSchuss;
        REQUIRE(geladen > 0);
        REQUIRE(nimmInDieHand(*spiel, spiel->waffeImPlatz(1).klasse));
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0); // Pistole: normale Munition
        spiel->schritt({TASTE_WAFFE_1, 0.0f, 0.0f});
        for (int t = 0; t < 120 && spiel->zustand().spieler.wechselAnteil > 0.0f; ++t) spiel->schritt({});
        REQUIRE(spiel->waffe().klasse == WaffenKlasse::Sturmgewehr);
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == geladen);
        const float schaden = schussAuf(*spiel, g, teilMitte(gegner(*spiel, g), TeilArt::Brust, {0.0f, 0.1f, 0.0f}));
        CHECK(schaden == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * werte->spezialMagazin.schadenFaktor));
    }
    // Magazin leer schießen: Ende mit Ereignis „leer“.
    {
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 32);
        spiel->setzeUnverwundbar(true);
        spiel->schritt({});
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) spiel->schritt({});
        laufe(*spiel, 0, 10);
        int leer = 0, spezialSchuesse = 0;
        for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.munition > 0; ++t) {
            spiel->schritt({TASTE_FEUERN, 0.0f, 0.3f});
            leer += zaehleArt(spiel->ereignisse(), EreignisArt::SpezialMagazinLeer, 0);
            spezialSchuesse += zaehleArt(spiel->ereignisse(), EreignisArt::SpezialMagazinSchuss);
        }
        spiel->schritt({});
        leer += zaehleArt(spiel->ereignisse(), EreignisArt::SpezialMagazinLeer, 0);
        CHECK(spezialSchuesse >= gewehr.magazin);
        CHECK(leer == 1);
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0);
    }
    // Armbrust (Projektil) und RPG-7: nicht auslösbar, Ladung bleibt voll, kurzer Klick als Rückmeldung.
    for (const WaffenKlasse klasse : {WaffenKlasse::Armbrust, WaffenKlasse::Rpg}) {
        CAPTURE(static_cast<int>(klasse));
        Loadout l;
        l.sekundaer = klasse;
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 33, l);
        spiel->setzeUnverwundbar(true);
        REQUIRE(nimmInDieHand(*spiel, klasse));
        spiel->zustandVeraenderbar().spieler.feldLadung = 1.0f;
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(1.0f));
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0);
        CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::SpezialMagazinLeer, 1) == 1);
    }
}

TEST_CASE("Notfall-Adrenalin (Solo): faengt einen toedlichen Treffer ab, kein zweites Mal, nach dem Cooldown wieder") {
    Werte wk = *ladeTestWerte();
    const float cooldownEcht = wk.feld.cooldownAdrenalin;
    wk.feld.cooldownAdrenalin = 10.0f; // Testlauf: kurze Abklingzeit, damit der Test schnell bleibt
    const auto werte = std::make_shared<const Werte>(wk);
    const AdrenalinWerte& aw = werte->adrenalin;
    CHECK(cooldownEcht == doctest::Approx(150.0f));

    auto spiel = feldSpiel(FeldAusruestungArt::NotfallAdrenalin, werte, 41);
    spiel->starteWelle(1); // Kampf: Die Feld-Ladung lädt nur in Kampfwellen
    spiel->setzeUnverwundbar(true);
    laufe(*spiel, 0, 5);
    spiel->zustandVeraenderbar().spieler.feldLadung = 1.0f;
    spiel->zustandVeraenderbar().spieler.betaebtRest = 1.0f; // Phantom-Betäubung läuft gerade
    spiel->setzePanzerung(0.0f);
    spiel->setzeUnverwundbar(false);

    // 1. Tödlicher Treffer: abgefangen, steht mit 50 % HP, Ladung leer, kurz unverwundbar.
    spiel->schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
    const SpielerZustand& s = spiel->zustand().spieler;
    REQUIRE_FALSE(s.tot);
    CHECK_FALSE(s.amBodenLiegt);
    CHECK(s.gesundheit == doctest::Approx(s.gesundheitMax * aw.hpAnteil));
    CHECK(s.feldLadung == doctest::Approx(0.0f));
    CHECK(s.feldNeu.adrenalinSchutzRest == doctest::Approx(aw.unverwundbar));
    CHECK(s.feldNeu.aufstehAnteil == doctest::Approx(1.0f));
    CHECK(s.betaebtRest == doctest::Approx(0.0f));
    CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::AdrenalinAufstehen) == 1);
    // Während der Unverwundbarkeit: kein Schaden.
    const float hpGeschuetzt = s.gesundheit;
    spiel->schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
    CHECK_FALSE(s.tot);
    CHECK(s.gesundheit == doctest::Approx(hpGeschuetzt));

    // 2. Nach dem Schutz, Ladung noch nicht voll: Ein tödlicher Treffer tötet (kein zweites Mal).
    {
        auto zweit = feldSpiel(FeldAusruestungArt::NotfallAdrenalin, werte, 42);
        zweit->starteWelle(1);
        zweit->zustandVeraenderbar().spieler.feldLadung = 1.0f;
        zweit->setzePanzerung(0.0f);
        zweit->schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
        REQUIRE_FALSE(zweit->zustand().spieler.tot);
        zweit->setzeUnverwundbar(true);
        laufe(*zweit, 0, sekunden(aw.unverwundbar + 0.3f));
        CHECK(zweit->zustand().spieler.feldNeu.adrenalinSchutzRest == doctest::Approx(0.0f));
        REQUIRE(zweit->zustand().spieler.feldLadung < 0.999f);
        zweit->setzeUnverwundbar(false);
        zweit->setzePanzerung(0.0f);
        zweit->schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
        CHECK(zweit->zustand().spieler.tot);
        CHECK(zaehleArt(zweit->ereignisse(), EreignisArt::AdrenalinAufstehen) == 0);
    }

    // 3. Nach der Abklingzeit (Kampfwelle) wieder bereit („bereit“-Meldung) und fängt erneut ab.
    spiel->setzeUnverwundbar(true);
    int bereitMeldungen = 0;
    for (int t = 0; t < sekunden(werte->feld.cooldownAdrenalin + 0.5f); ++t) {
        spiel->schritt({});
        bereitMeldungen += zaehleArt(spiel->ereignisse(), EreignisArt::AdrenalinBereit);
    }
    REQUIRE(spiel->zustand().wellen.phase == WellenPhase::Kampf);
    CHECK(spiel->zustand().spieler.feldLadung >= 0.999f);
    CHECK(bereitMeldungen == 1);
    spiel->setzeUnverwundbar(false);
    spiel->setzePanzerung(0.0f);
    spiel->schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
    CHECK_FALSE(spiel->zustand().spieler.tot);
    CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::AdrenalinAufstehen) == 1);
    spiel->setzeUnverwundbar(true);
}

TEST_CASE("Notfall-Adrenalin: unter Techniker-EMP gestoert, im Koop statt Am-Boden sofort wieder stehen") {
    const auto werte = ladeTestWerte();
    // EMP: fängt nichts ab (die Ladung bleibt voll, der Spieler stirbt).
    {
        auto spiel = feldSpiel(FeldAusruestungArt::NotfallAdrenalin, werte, 51);
        spiel->schritt({});
        spiel->testSetzeBossEffekte(3.0f, 0.0f);
        spiel->zustandVeraenderbar().spieler.feldLadung = 1.0f;
        spiel->setzePanzerung(0.0f);
        spiel->schadeSpieler(9999.0f, {0.0f, 0.0f, 10.0f});
        CHECK(spiel->zustand().spieler.tot);
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(1.0f));
    }
    // Koop: Spieler 1 kocht eine Granate in der Hand. Mit voller Adrenalin-Ladung geht er nicht zu Boden.
    Werte wk = *ladeTestWerte();
    wk.splitter.eigenschadenFaktor = 2.5f;
    const auto werteKoop = std::make_shared<const Werte>(wk);
    const Loadout l = feldLoadout(FeldAusruestungArt::NotfallAdrenalin);
    auto spiel = std::make_unique<Spiel>(feldKarte(), werteKoop, 52, l);
    spiel->aktiviereKoop(true);
    spiel->stoppeWellen();
    REQUIRE(spiel->fuegeKoopSpielerHinzu(0, "Alpha", l, false));
    REQUIRE(spiel->fuegeKoopSpielerHinzu(1, "Bravo", l, false));
    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true};
    REQUIRE(spiel->zustandFuerSpieler(1).spieler.feldLadung >= 0.999f);
    std::array<Eingabe, MAX_KOOP_SPIELER> eGran{};
    eGran[1].tasten = TASTE_GRANATE;
    bool aufgestanden = false;
    for (int t = 0; t < 240 && !aufgestanden; ++t) {
        spiel->schrittKoop(eGran, aktiv);
        for (const Ereignis& e : spiel->ereignisse()) {
            if (e.art == EreignisArt::AdrenalinAufstehen && e.spieler == 1) aufgestanden = true;
        }
        REQUIRE_FALSE(spiel->zustandFuerSpieler(1).spieler.amBodenLiegt);
    }
    CHECK(aufgestanden);
    const SpielZustand z1 = spiel->zustandFuerSpieler(1);
    CHECK_FALSE(z1.spieler.amBodenLiegt);
    CHECK(z1.spieler.feldLadung == doctest::Approx(0.0f));
    CHECK(z1.spieler.feldNeu.adrenalinSchutzRest > 0.0f);
    CHECK(spiel->zustandFuerSpieler(0).spieler.feldLadung >= 0.999f); // Spieler 0 unberührt
}


TEST_CASE("Spezial-Magazin (Koop-Spielkern): Am Boden ist die Spezialmunition vorbei, auch nach dem Aufheben") {
    Werte wk = *ladeTestWerte();
    wk.splitter.eigenschadenFaktor = 2.5f; // eine gekochte Granate legt den Spieler um
    const auto werte = std::make_shared<const Werte>(wk);
    const Loadout l = feldLoadout(FeldAusruestungArt::SpezialMagazin);
    auto spiel = std::make_unique<Spiel>(feldKarte(), werte, 61, l);
    spiel->aktiviereKoop(true);
    spiel->stoppeWellen();
    REQUIRE(spiel->fuegeKoopSpielerHinzu(0, "Alpha", l, false));
    REQUIRE(spiel->fuegeKoopSpielerHinzu(1, "Bravo", l, false));
    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true};
    std::array<Eingabe, MAX_KOOP_SPIELER> eC{};
    eC[1].tasten = TASTE_FELD_AUSRUESTUNG;
    spiel->schrittKoop(eC, aktiv);
    for (int t = 0; t < sekunden(6.0f) && spiel->zustandFuerSpieler(1).waffe.laedtNach; ++t) spiel->schrittKoop({}, aktiv);
    REQUIRE(spiel->zustandFuerSpieler(1).spieler.feldNeu.spezialMagazinSchuss > 0);
    std::array<Eingabe, MAX_KOOP_SPIELER> eHin{};
    eHin[0].gier = PI * 0.5f;
    eHin[0].tasten = TASTE_VOR;
    for (int t = 0; t < 20; ++t) spiel->schrittKoop(eHin, aktiv);
    for (int g = 0; g < 3 && !spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++g) {
        std::array<Eingabe, MAX_KOOP_SPIELER> eGran{};
        eGran[1].tasten = TASTE_GRANATE;
        for (int t = 0; t < 200 && !spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++t) spiel->schrittKoop(eGran, aktiv);
        spiel->schrittKoop({}, aktiv);
    }
    REQUIRE(spiel->zustandFuerSpieler(1).spieler.amBodenLiegt);
    CHECK(spiel->zustandFuerSpieler(1).spieler.feldNeu.spezialMagazinSchuss == 0);
    // Mitspieler-Bit „Spezial-Magazin“ ist aus (keine helle Spur an der Am-Boden-Pistole).
    const SpielZustand z0 = spiel->zustandFuerSpieler(0);
    REQUIRE(z0.mitspieler.size() == 1);
    CHECK((z0.mitspieler[0].feldNeuBits & 1u) == 0u);
    // Aufheben: danach steckt normale Munition im Magazin.
    std::array<Eingabe, MAX_KOOP_SPIELER> eHeb{};
    eHeb[0].tasten = TASTE_PLATTE;
    for (int t = 0; t < sekunden(KOOP_AUFHEBE_DAUER) + 10 && spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++t) {
        spiel->schrittKoop(eHeb, aktiv);
    }
    REQUIRE_FALSE(spiel->zustandFuerSpieler(1).spieler.amBodenLiegt);
    for (int t = 0; t < 40; ++t) spiel->schrittKoop({}, aktiv);
    CHECK(spiel->zustandFuerSpieler(1).spieler.feldNeu.spezialMagazinSchuss == 0);
}

namespace {

// Zwei echte Netz-Clients (ENet) gegen einen lokalen KoopServer auf 127.0.0.1:27971 (Port der Gruppe „feld“).
// Client 0 tritt zuerst bei (Host), Client 1 danach (Gast, NICHT der Host).
struct NetzTestClient {
    NetzClient netz;
    std::string name, loadout;
    int platz = -1;
    bool runde = false, hatSnapshot = false, hatFeldKs = false;
    PaketSnapshot snap;
    PaketFeldKsWelt feldKs;
    std::vector<Ereignis> ereignisse;
    std::uint32_t seq = 1, tasten = 0;
    float gier = 0.0f;
};

struct NetzTestRunde {
    static constexpr std::uint16_t PORT = 27971;
    KoopServer server;
    std::array<NetzTestClient, 2> c;
    std::vector<NetzClient::Nachricht> msgs;

    explicit NetzTestRunde(std::shared_ptr<const Werte> w) : server(std::move(w), true) {}

    void verarbeite(NetzTestClient& k) {
        k.netz.aktualisiere(msgs);
        for (const auto& msg : msgs) {
            if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = k.name;
                h.loadoutText = k.loadout;
                k.netz.sende(packeHallo(h), true);
            } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
                if (msg.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    if (entpackeWillkommen(msg.daten.data(), msg.daten.size(), wk) && wk.angenommen) {
                        k.platz = wk.eigenerPlatz;
                        PaketLobbyAktion a;
                        a.bereit = true;
                        k.netz.sende(packeLobbyAktion(a), true);
                    }
                } else if (msg.paketArt == PaketArt::RundeStart) {
                    k.runde = true;
                } else if (msg.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn)) {
                        k.snap = std::move(sn);
                        k.hatSnapshot = true;
                    }
                } else if (msg.paketArt == PaketArt::FeldKsWelt) {
                    PaketFeldKsWelt fk;
                    if (entpackeFeldKsWelt(msg.daten.data(), msg.daten.size(), fk)) {
                        k.feldKs = std::move(fk);
                        k.hatFeldKs = true;
                    }
                } else if (msg.paketArt == PaketArt::EreignisPaket) {
                    PaketEreignis pe;
                    if (entpackeEreignis(msg.daten.data(), msg.daten.size(), pe)) {
                        for (const Ereignis& e : pe.ereignisse) k.ereignisse.push_back(e);
                    }
                }
            }
        }
    }

    void takt() {
        for (NetzTestClient& k : c) {
            if (!k.runde) continue;
            PaketClientEingabe ce;
            ce.seq = k.seq++;
            ce.eingabe.tasten = k.tasten;
            ce.eingabe.gier = k.gier;
            k.netz.sende(packeClientEingabe(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        for (NetzTestClient& k : c) verarbeite(k);
    }

    // Startet Server und beide Clients, bis beide in der Runde sind. Liefert den Spielkern des Servers.
    Spiel* starte(const std::string& loadoutHost, const std::string& loadoutGast) {
        std::string fehler;
        REQUIRE_MESSAGE(server.starte(PORT, &fehler), fehler);
        c[0].name = "Host";
        c[0].loadout = loadoutHost;
        c[1].name = "Gast";
        c[1].loadout = loadoutGast;
        REQUIRE_MESSAGE(c[0].netz.verbinde("127.0.0.1", PORT, &fehler), fehler);
        for (int i = 0; i < 100 && c[0].platz < 0; ++i) takt();
        REQUIRE(c[0].platz >= 0);
        REQUIRE_MESSAGE(c[1].netz.verbinde("127.0.0.1", PORT, &fehler), fehler);
        for (int i = 0; i < 600 && !(c[0].runde && c[1].runde && c[0].hatSnapshot && c[1].hatSnapshot); ++i) takt();
        REQUIRE(c[1].runde);
        REQUIRE(c[1].hatSnapshot);
        REQUIRE(c[1].platz >= 0);
        CHECK(c[1].platz != c[0].platz);
        Spiel* sp = const_cast<Spiel*>(server.spiel());
        REQUIRE(sp != nullptr);
        sp->setzeGegnerStehen(true);
        sp->stoppeWellen();
        for (int i = 0; i < 10; ++i) takt();
        return sp;
    }

    void beende() {
        for (NetzTestClient& k : c) k.netz.trenne();
        server.stoppe();
    }
};

} // namespace

TEST_CASE("Feld neu (Netz): zweiter Client (nicht Host) sieht Station, Heil-Ring, Spezial-Magazin und helle Spur") {
    NetzTestRunde r(std::make_shared<Werte>(*ladeTestWerte()));
    Spiel* sp = r.starte("primary=assault_rifle;field=sanitaeter_station", "primary=assault_rifle;field=spezial_magazin");
    sp->setzeUnverwundbar(true);
    NetzTestClient& host = r.c[0];
    NetzTestClient& gast = r.c[1];
    const Vec3 o0 = sp->zustandFuerSpieler(host.platz).spieler.ort;
    const Vec3 o1 = sp->zustandFuerSpieler(gast.platz).spieler.ort;
    REQUIRE(sp->zustandFuerSpieler(host.platz).spieler.feldLadung >= 0.999f);
    REQUIRE(sp->zustandFuerSpieler(gast.platz).spieler.feldLadung >= 0.999f);

    // Host stellt mit [C] die Station auf (Blick zum Gast); Gast startet mit [C] die Spezial-Magazin-Nachlade-Animation.
    host.gier = std::atan2(o1.x - o0.x, o1.z - o0.z);
    host.tasten = TASTE_FELD_AUSRUESTUNG;
    gast.tasten = TASTE_FELD_AUSRUESTUNG;
    r.takt();
    host.tasten = gast.tasten = 0;
    // Warten bis die Nachlade-Animation des Gasts (~2,2 s = ~132 Takte) abgeschlossen ist.
    for (int i = 0; i < 190; ++i) r.takt();

    REQUIRE(gast.hatFeldKs);
    REQUIRE(gast.feldKs.welt.feld.stationen.size() == 1);
    CHECK(gast.feldKs.welt.feld.stationen[0].besitzer == host.platz);
    CHECK(gast.feldKs.welt.feld.stationen[0].alter > 0.0f);
    CHECK(gast.snap.hatFeldKs);
    CHECK(gast.snap.spieler.feldNeu.imHeilRing);               // HUD: „im Heil-Ring“
    CHECK(gast.snap.spieler.feldNeu.spezialMagazinSchuss > 0); // HUD: eingefärbter Zähler
    CHECK(gast.snap.spieler.feldNeu.spezialMagazinSchuss == gast.snap.waffe.munition);
    CHECK(gast.snap.spieler.feldLadung < 0.01f);
    bool aufgestellt = false, summen = false, geladen = false;
    for (const Ereignis& e : gast.ereignisse) {
        aufgestellt = aufgestellt || e.art == EreignisArt::SanitaeterAufgestellt;
        summen = summen || e.art == EreignisArt::SanitaeterHeilt;
        geladen = geladen || (e.art == EreignisArt::SpezialMagazinGeladen && e.spieler == gast.platz);
    }
    CHECK(aufgestellt);
    CHECK(geladen);
    // Summ-Puls alle 1,2 s: nach weiteren 1,5 s ist einer beim Gast angekommen.
    for (int i = 0; i < 90 && !summen; ++i) {
        r.takt();
        for (const Ereignis& e : gast.ereignisse) summen = summen || e.art == EreignisArt::SanitaeterHeilt;
    }
    CHECK(summen);
    // Der Gast sieht den Host als Mitspieler mit dem Bit „im Heil-Ring“ (Host steht neben seiner Station).
    bool hostImRing = false;
    for (const MitspielerZustand& m : gast.snap.mitspieler) {
        if (m.platz == host.platz) hostImRing = (m.feldNeuBits & 2u) != 0u;
    }
    CHECK(hostImRing);

    // Gast schießt: Beide Clients bekommen SpezialMagazinSchuss mit Richtung (daraus zeichnen sie die helle Spur),
    // und der Host sieht beim Gast das Mitspieler-Bit „Spezial-Magazin“.
    gast.ereignisse.clear();
    host.ereignisse.clear();
    gast.tasten = TASTE_FEUERN;
    for (int i = 0; i < 20; ++i) r.takt();
    gast.tasten = 0;
    for (int i = 0; i < 6; ++i) r.takt();
    int spurenGast = 0, spurenHost = 0;
    for (const Ereignis& e : gast.ereignisse) {
        if (e.art != EreignisArt::SpezialMagazinSchuss || e.spieler != gast.platz) continue;
        ++spurenGast;
        CHECK(laenge(e.richtung) == doctest::Approx(1.0f).epsilon(0.01));
    }
    for (const Ereignis& e : host.ereignisse) {
        if (e.art == EreignisArt::SpezialMagazinSchuss && e.spieler == gast.platz) ++spurenHost;
    }
    MESSAGE("Spezial-Schüsse des Gasts: beim Gast " << spurenGast << ", beim Host " << spurenHost);
    CHECK(spurenGast >= 3);
    CHECK(spurenHost == spurenGast);
    bool gastSpezialBit = false;
    for (const MitspielerZustand& m : host.snap.mitspieler) {
        if (m.platz == gast.platz) gastSpezialBit = (m.feldNeuBits & 1u) != 0u;
    }
    CHECK(gastSpezialBit);
    CHECK(gast.snap.spieler.feldNeu.spezialMagazinSchuss == gast.snap.waffe.munition);
    r.beende();
}

TEST_CASE("Feld neu (Netz): Notfall-Adrenalin des Gasts faengt das Zu-Boden-Gehen ab (lokaler KoopServer)") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->splitter.eigenschadenFaktor = 5.0f; // die gekochte Granate ist sicher tödlich (würde zu Boden legen), egal wo sie hochgeht
    NetzTestRunde r(w);
    Spiel* sp = r.starte("primary=assault_rifle", "primary=assault_rifle;field=notfall_adrenalin");
    NetzTestClient& gast = r.c[1];
    REQUIRE(gast.snap.spieler.feldLadung >= 0.999f);
    REQUIRE(sp->zustandFuerSpieler(gast.platz).spieler.feldArt ==
            static_cast<std::uint8_t>(FeldAusruestungArt::NotfallAdrenalin));
    gast.tasten = TASTE_GRANATE; // Granate in der Hand kochen, bis sie hochgeht
    bool aufgestanden = false;
    for (int i = 0; i < 260 && !aufgestanden; ++i) {
        r.takt();
        for (const Ereignis& e : gast.ereignisse) {
            aufgestanden = aufgestanden || (e.art == EreignisArt::AdrenalinAufstehen && e.spieler == gast.platz);
        }
        REQUIRE_FALSE(sp->zustandFuerSpieler(gast.platz).spieler.amBodenLiegt);
    }
    gast.tasten = 0;
    REQUIRE(aufgestanden);
    for (int i = 0; i < 4; ++i) r.takt();
    // Der Gast sieht im eigenen Snapshot: steht, Ladung leer, Schutz läuft (HUD: Herzschlag-Puls + „Unverwundbar“).
    CHECK_FALSE(gast.snap.spieler.amBodenLiegt);
    CHECK_FALSE(gast.snap.spieler.tot);
    CHECK(gast.snap.spieler.feldLadung < 0.01f);
    CHECK(gast.snap.spieler.feldNeu.adrenalinSchutzRest > 0.0f);
    CHECK(gast.snap.spieler.gesundheit == doctest::Approx(gast.snap.spieler.gesundheitMax * w->adrenalin.hpAnteil).epsilon(0.02));
    r.beende();
}

TEST_CASE("Spezial-Magazin: Nachladen der Unterlauf-Waffe laesst die Spezialmunition im Hauptmagazin (Pruefer-1, Fehler 4)") {
    const auto werte = ladeTestWerte();
    const Loadout l = loadoutAusText("primary=assault_rifle;assault_rifle:unterlauf=unterlauf_schrotflinte;field=spezial_magazin");
    auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 71, l);
    spiel->setzeUnverwundbar(true);
    REQUIRE(spiel->waffe().unterlauf == UnterlaufArt::Schrotflinte);
    spiel->schritt({});
    spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
    for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) spiel->schritt({});
    const int geladen = spiel->zustand().spieler.feldNeu.spezialMagazinSchuss;
    REQUIRE(geladen > 0);
    laufe(*spiel, 0, 30);

    // Auf die Unterlauf-Schrotflinte umschalten, einmal schießen, sie nachladen.
    spiel->schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    laufe(*spiel, 0, 30);
    REQUIRE(spiel->zustand().waffe.unterlaufAktiv);
    const int ulVoll = spiel->zustand().waffe.unterlaufMunition;
    spiel->schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(*spiel, 0, 30);
    REQUIRE(spiel->zustand().waffe.unterlaufMunition < ulVoll);
    spiel->schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    REQUIRE(spiel->zustand().waffe.laedtNach);
    for (int t = 0; t < sekunden(8.0f) && spiel->zustand().waffe.laedtNach; ++t) {
        spiel->schritt({});
        REQUIRE(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == geladen); // Hauptmagazin bleibt drin
    }
    REQUIRE_FALSE(spiel->zustand().waffe.laedtNach);
    CHECK(spiel->zustand().waffe.unterlaufMunition == ulVoll);
    CHECK(spiel->zustand().waffe.munition == geladen);

    // Zurück zum Gewehr: Die Spezialmunition wirkt weiter (Treffer +37 %).
    spiel->schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    laufe(*spiel, 0, 30);
    REQUIRE_FALSE(spiel->zustand().waffe.unterlaufAktiv);
    CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == geladen);
    const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, 0.0f);
    REQUIRE(g >= 0);
    const float schaden = schussAuf(*spiel, g, teilMitte(gegner(*spiel, g), TeilArt::Brust, {0.0f, 0.1f, 0.0f}));
    const auto& gewehr = werte->sturmgewehr;
    CHECK(schaden == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * werte->spezialMagazin.schadenFaktor));

    // Echtes Nachladen der Hauptwaffe beendet die Wirkung weiterhin.
    spiel->schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    REQUIRE(spiel->zustand().waffe.laedtNach);
    for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) spiel->schritt({});
    CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0);
}

TEST_CASE("Sanitaeter-Station: jede Explosion zaehlt genau einmal, auch zwei am selben Ort kurz nacheinander (Pruefer-1, Fehler 2)") {
    const auto werte = ladeTestWerte();
    const float voll = werte->sanitaeter.explosionSchaden;
    REQUIRE(voll > 0.0f);
    auto neueStation = [&](std::uint64_t saat) {
        auto spiel = feldSpiel(FeldAusruestungArt::SanitaeterStation, werte, saat);
        spiel->setzeUnverwundbar(true);
        spiel->schritt({});
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
        return spiel;
    };
    // Explosion 1 m neben der Mitte des Koffers, Radius 8 m: Schaden = voll * (1 - 1/8).
    constexpr float RADIUS = 8.0f;
    const float einTreffer = voll * (1.0f - 1.0f / RADIUS);
    REQUIRE(2.0f * einTreffer > werte->sanitaeter.stationHp); // zwei Treffer zerstören die Station
    REQUIRE(einTreffer < werte->sanitaeter.stationHp);

    // Eine Explosion zählt genau einmal, auch wenn sie noch viele Takte in der Liste steht.
    {
        auto spiel = neueStation(81);
        const SanitaeterStation st = spiel->zustand().feldKs.feld.stationen[0];
        const Vec3 ort = st.ort + Vec3{1.0f, 0.25f, 0.0f};
        spiel->zustandVeraenderbar().explosionen.push_back({ort, RADIUS, 0.0f});
        spiel->schritt({});
        REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
        const float nachEins = spiel->zustand().feldKs.feld.stationen[0].gesundheit;
        CHECK(nachEins == doctest::Approx(st.gesundheit - einTreffer));
        laufe(*spiel, 0, 40); // die Explosion altert und verschwindet (0,6 s)
        REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
        CHECK(spiel->zustand().feldKs.feld.stationen[0].gesundheit == doctest::Approx(nachEins));
    }
    // Zwei Explosionen bitgleich am selben Ort mit gleichem Radius, einen Takt nacheinander: beide zählen.
    {
        auto spiel = neueStation(82);
        const SanitaeterStation st = spiel->zustand().feldKs.feld.stationen[0];
        const Vec3 ort = st.ort + Vec3{1.0f, 0.25f, 0.0f};
        spiel->zustandVeraenderbar().explosionen.push_back({ort, RADIUS, 0.0f});
        spiel->schritt({});
        REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
        CHECK(spiel->zustand().feldKs.feld.stationen[0].gesundheit == doctest::Approx(st.gesundheit - einTreffer));
        spiel->zustandVeraenderbar().explosionen.push_back({ort, RADIUS, 0.0f});
        spiel->schritt({});
        CHECK(spiel->zustand().feldKs.feld.stationen.empty());
        CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::SanitaeterAus, 1) == 1);
    }
}
TEST_CASE("Sanitaeter-Station: Ring heilt nur mit freier Sicht, eine Wand unterbricht Heilung und HUD-Hinweis (Ammar, Board #45)") {
    const auto werte = ladeTestWerte();
    const SanitaeterWerte& sw = werte->sanitaeter;
    Karte k = feldKarte();
    // Wand quer zwischen Spieler (z = 2) und Koffer (z = 5): 6 m breit, 3 m hoch, 0,3 m dick.
    k.bloecke.push_back(wand({0.0f, 1.5f, 3.5f}, {6.0f, 3.0f, 0.3f}));
    Loadout l;
    l.feld = FeldAusruestungArt::SanitaeterStation;
    auto spiel = std::make_unique<Spiel>(k, werte, 91, l);
    spiel->stoppeWellen();
    spiel->setzeGegnerStehen(true);
    SanitaeterStation st;
    st.besitzer = 0;
    st.ort = {0.0f, 0.0f, 5.0f};
    st.dauer = sw.dauer;
    st.gesundheit = sw.stationHp;
    spiel->zustandVeraenderbar().feldKs.feld.stationen.push_back(st);

    // Hinter der Wand, aber im Radius (3 m): kein Ring, keine Heilung in der Regenerationspause.
    spiel->versetzeSpieler({0.0f, 0.0f, 2.0f}, 0.0f);
    spiel->schritt({});
    REQUIRE(spiel->zustand().feldKs.feld.stationen.size() == 1);
    REQUIRE(laenge(spiel->zustand().spieler.ort - st.ort) < sw.radius);
    spiel->setzePanzerung(0.0f);
    spiel->schadeSpieler(60.0f, {0.0f, 0.0f, 10.0f});
    const float hpHinterWand = spiel->zustand().spieler.gesundheit;
    laufe(*spiel, 0, sekunden(2.0f));
    CHECK_FALSE(spiel->zustand().spieler.feldNeu.imHeilRing);
    CHECK(spiel->zustand().spieler.gesundheit == doctest::Approx(hpHinterWand));

    // Seitlich neben dem Koffer, gleicher Abstand, freie Sicht: Ring und Heilung.
    spiel->versetzeSpieler({3.0f, 0.0f, 5.0f}, 0.0f);
    spiel->schritt({});
    spiel->setzePanzerung(0.0f);
    spiel->schadeSpieler(20.0f, {0.0f, 0.0f, 10.0f}); // Regenerationspause neu starten
    const float hpFrei = spiel->zustand().spieler.gesundheit;
    laufe(*spiel, 0, sekunden(2.0f));
    CHECK(spiel->zustand().spieler.feldNeu.imHeilRing);
    CHECK(spiel->zustand().spieler.gesundheit == doctest::Approx(hpFrei + 2.0f * sw.heilungProSek).epsilon(0.03));

    // Zurück hinter die Wand: sofort wieder kein Ring.
    spiel->versetzeSpieler({0.0f, 0.0f, 2.0f}, 0.0f);
    spiel->schritt({});
    CHECK_FALSE(spiel->zustand().spieler.feldNeu.imHeilRing);
}

TEST_CASE("Spezial-Magazin (Ammar #9): Nachlade-Animation bei 100 % vollem Magazin & R870, Abbruch ohne Verlust, Client-Vorhersage") {
    const auto werte = ladeTestWerte();

    SUBCASE("100 % volles Magazin (0 Reserve): echte Nachlade-Animation, danach Spezial-Magazin ohne Reserve-Abzug") {
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 95);
        spiel->setzeUnverwundbar(true);
        spiel->zustandVeraenderbar().waffe.reserve = 0; // keine Reserve!
        REQUIRE(spiel->zustand().waffe.munition == spiel->zustand().waffe.magazin); // 100 % voll!
        spiel->schritt({});

        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        CHECK(spiel->zustand().waffe.laedtNach);
        CHECK(zaehleArt(spiel->ereignisse(), EreignisArt::NachladenStart) == 1);
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(1.0f)); // erst beim Einlegen verbraucht!
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0);

        // Nach einigen Takten läuft die Nachlade-Animation sichtbar voran (0 < nachladeAnteil < 1).
        for (int t = 0; t < 20; ++t) spiel->schritt({});
        CHECK(spiel->zustand().waffe.laedtNach);
        CHECK(spiel->zustand().waffe.nachladeAnteil > 0.05f);
        CHECK(spiel->zustand().waffe.nachladeAnteil < 0.95f);

        int geladen = 0, ende = 0;
        for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) {
            spiel->schritt({});
            geladen += zaehleArt(spiel->ereignisse(), EreignisArt::SpezialMagazinGeladen);
            ende += zaehleArt(spiel->ereignisse(), EreignisArt::NachladenEnde);
        }
        CHECK_FALSE(spiel->zustand().waffe.laedtNach);
        CHECK(geladen == 1);
        CHECK(ende == 1);
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(0.0f));
        CHECK(spiel->zustand().waffe.reserve == 0);
        CHECK(spiel->zustand().waffe.munition == spiel->zustand().waffe.magazin + 1); // +1 im Lauf behalten
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == spiel->zustand().waffe.munition);
    }

    SUBCASE("Abbruch waehrend des Spezial-Nachladens (Waffenwechsel) verbraucht die Feld-Ladung nicht") {
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 96);
        spiel->setzeUnverwundbar(true);
        spiel->schritt({});
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spiel->zustand().waffe.laedtNach);
        for (int t = 0; t < 15; ++t) spiel->schritt({});
        // Abbruch per Waffenwechsel auf Sekundärwaffe:
        spiel->schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
        for (int t = 0; t < 60 && spiel->zustand().spieler.wechselAnteil > 0.0f; ++t) spiel->schritt({});
        CHECK_FALSE(spiel->zustand().waffe.laedtNach);
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(1.0f)); // KEIN Verlust!
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == 0);

        // Zweiter Versuch auf der Sekundärwaffe (Glock 17) klappt vollständig:
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spiel->zustand().waffe.laedtNach);
        for (int t = 0; t < sekunden(6.0f) && spiel->zustand().waffe.laedtNach; ++t) spiel->schritt({});
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(0.0f));
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == spiel->zustand().waffe.munition);
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss > 0);
    }

    SUBCASE("Schrotflinte R870 (einzelnNachladen) bei 100 % vollem Magazin: saubere Animation + volles Spezial-Magazin") {
        Loadout l;
        l.primaer = WaffenKlasse::Schrotflinte;
        auto spiel = feldSpiel(FeldAusruestungArt::SpezialMagazin, werte, 97, l);
        spiel->setzeUnverwundbar(true);
        REQUIRE(spiel->waffe().einzelnNachladen);
        const int resVorher = spiel->zustand().waffe.reserve;
        spiel->schritt({});
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spiel->zustand().waffe.laedtNach);
        int geladen = 0;
        for (int t = 0; t < sekunden(5.0f) && spiel->zustand().waffe.laedtNach; ++t) {
            spiel->schritt({});
            geladen += zaehleArt(spiel->ereignisse(), EreignisArt::SpezialMagazinGeladen);
        }
        CHECK_FALSE(spiel->zustand().waffe.laedtNach);
        CHECK(geladen == 1);
        CHECK(spiel->zustand().waffe.reserve == resVorher); // 0 Reserve verbraucht
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(0.0f));
        CHECK(spiel->zustand().spieler.feldNeu.spezialMagazinSchuss == spiel->zustand().waffe.munition);
    }

    SUBCASE("Koop Client-Vorhersage startet die Nachlade-Animation mit 0 ms auf [C]") {
        Loadout l;
        l.feld = FeldAusruestungArt::SpezialMagazin;
        Spiel client(feldKarte(), werte, 98, l);
        client.zustandVeraenderbar().spieler.feldArt = static_cast<std::uint8_t>(FeldAusruestungArt::SpezialMagazin);
        client.zustandVeraenderbar().spieler.feldLadung = 1.0f;
        client.schrittClientVorhersage({});
        REQUIRE_FALSE(client.zustand().waffe.laedtNach);
        client.schrittClientVorhersage({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        CHECK(client.zustand().waffe.laedtNach);
        CHECK(zaehleArt(client.ereignisse(), EreignisArt::NachladenStart) == 1);
    }
}