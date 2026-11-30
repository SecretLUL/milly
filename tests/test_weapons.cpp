// Tests für die Waffen aus M4 (PLAN.md, Abschnitt 11, „Festlegungen für M4“):
// Loadout mit Primärwaffe und Pistole, Waffenwechsel, Pistole, Pump-Schrotflinte
// mit Patronen-Nachladen und die Teile, die es nur an einer Waffe gibt.
// (Ohne Umlaute in den Testnamen, damit jede Konsole sie richtig zeigt.)
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using namespace milly;
using namespace testhilfe;

namespace {

const Vec3 BRUST{0.0f, 1.25f, 0.0f};
constexpr WaffenKlasse STURM = WaffenKlasse::Sturmgewehr, MP = WaffenKlasse::Mp, SCHROT = WaffenKlasse::Schrotflinte,
                       PISTOLE = WaffenKlasse::Pistole;

template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte werte = *ladeTestWerte();
    werte.soldat.anzahl = 0;
    aenderung(werte);
    return std::make_shared<const Werte>(werte);
}

std::shared_ptr<const Werte> grundwerte() {
    static const std::shared_ptr<const Werte> werte = werteMit([](Werte&) {});
    return werte;
}

Bau bauMit(const Werte& werte, std::initializer_list<const char*> ids, WaffenKlasse klasse) {
    Bau bau;
    for (const char* id : ids) {
        const AttachmentWerte* a = findeAttachment(werte, id, klasse);
        REQUIRE_MESSAGE(a != nullptr, "Teil fehlt: " << id << " an " << waffenKennung(klasse));
        bau.in(a->slot) = id;
    }
    return bau;
}

// Loadout mit dieser Primärwaffe (und deren Bau); die Pistole ist nackt, wenn nicht anders angegeben.
// Die Pistole selbst kann nicht Primärwaffe sein (das Spiel macht daraus das Sturmgewehr); wer sie messen will,
// nimmt sie mit nimmInDieHand aus dem zweiten Platz.
Loadout loadout(WaffenKlasse primaer, const Bau& bau = {}, const Bau& pistole = {}) {
    REQUIRE(istPrimaer(primaer));
    Loadout l;
    l.primaer = primaer;
    l.bauVon(PISTOLE) = pistole;
    l.bauVon(primaer) = bau;
    return l;
}

// Drückt eine Taste für genau einen Takt (danach losgelassen).
void tippe(Spiel& spiel, std::uint32_t taste) {
    spiel.schritt({taste, 0.0f, 0.0f});
    spiel.schritt({0, 0.0f, 0.0f});
}

// Takte vom Druck auf die Wechseltaste, bis die neue Waffe schussbereit ist.
int messeWechsel(Spiel& spiel, std::uint32_t taste) {
    spiel.schritt({taste, 0.0f, 0.0f});
    int takte = 1;
    while (spiel.zustand().spieler.wechselAnteil > 0.0f && takte < 600) {
        spiel.schritt({0, 0.0f, 0.0f});
        ++takte;
    }
    return takte;
}

Karte karteMitPuppe(float entfernung) {
    Karte karte = baueLeereKarte();
    karte.puppen.push_back({{0.0f, 0.0f, entfernung}, PI, false});
    return karte;
}

} // namespace

// ---------------------------------------------------------------------------
// Werte und Loadout
// ---------------------------------------------------------------------------

// Bewusst ohne feste Zahlen: Die Werte sind zum Feintunen da (Ammar ändert sie in
// config\weapons.toml), die Tests prüfen nur, was die Waffen grundsätzlich ausmacht.
TEST_CASE("Waffen: vier Waffen mit Namen aus weapons.toml und ihren Eigenheiten") {
    const Werte& w = *grundwerte();
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenWerte& g = w.grundwaffe(static_cast<WaffenKlasse>(i));
        CHECK(g.klasse == static_cast<WaffenKlasse>(i));
        CHECK_FALSE(g.name.empty());
        CHECK(g.reserveMagazine > 0);
        CHECK(g.ziehen > 0.0f);
    }
    CHECK(w.mp.name != w.sturmgewehr.name);
    CHECK(w.sturmgewehr.automatisch);
    CHECK(w.mp.automatisch);
    // Schrotflinte: mehrere Kugeln im Kegel, Pumpe, Patrone für Patrone, ein Schuss pro Klick.
    CHECK(w.schrotflinte.kugeln > 1);
    CHECK(w.schrotflinte.schrotStreuung > 0.0f);
    CHECK(w.schrotflinte.pumpe);
    CHECK(w.schrotflinte.einzelnNachladen);
    CHECK_FALSE(w.schrotflinte.automatisch);
    // Pistole: ein Schuss pro Klick, wird schneller gezogen als die Primärwaffen (PLAN.md: 0,35 s gegen 0,5 s).
    CHECK_FALSE(w.pistole.automatisch);
    CHECK(w.pistole.ziehen < w.sturmgewehr.ziehen);
    CHECK(w.pistole.ziehen < w.mp.ziehen);
    CHECK(w.pistole.ziehen < w.schrotflinte.ziehen);
}

TEST_CASE("Bauten: eine alte builds.toml (vor M4) wird als Loadout mit dem Bau des Sturmgewehrs gelesen") {
    namespace fs = std::filesystem;
    const Werte& werte = *grundwerte();
    const fs::path datei = fs::temp_directory_path() / "milly_test_alte_bauten.toml";
    {
        std::ofstream aus(datei, std::ios::binary);
        aus << "# Bauten (Loadouts) von Milly. Wird von der Werkbank geschrieben (Taste B im Spiel).\n";
        aus << "aktuell = \"optik=waermebild,muendung=kompensator,unterlauf=granatwerfer,taktisch=rauch\"\n";
        aus << "platz_1 = \"optik=rotpunkt,muendung=schalldaempfer\"\n";
    }
    const BauSpeicher speicher = ladeBauSpeicher(datei.string(), werte);
    CHECK(speicher.aktuell.primaer == STURM);
    CHECK(speicher.aktuell.rauch);
    CHECK(speicher.aktuell.bauVon(STURM).in(Slot::Optik) == "waermebild");
    CHECK(speicher.aktuell.bauVon(STURM).in(Slot::Unterlauf) == "granatwerfer");
    CHECK(speicher.aktuell.bauVon(PISTOLE).leer());
    CHECK(speicher.belegt[0]);
    CHECK_FALSE(speicher.platz[0].rauch);
    CHECK(speicher.platz[0].bauVon(STURM).in(Slot::Muendung) == "schalldaempfer");
    CHECK_FALSE(speicher.belegt[1]);
    // Wieder gespeichert, steht es im neuen Format und bleibt gleich.
    REQUIRE(speichereBauSpeicher(speicher, datei.string()));
    const BauSpeicher wieder = ladeBauSpeicher(datei.string(), werte);
    CHECK(wieder.aktuell == speicher.aktuell);
    CHECK(wieder.platz[0] == speicher.platz[0]);
    fs::remove(datei);
}

TEST_CASE("Loadout: als Text und zurueck, auch alte Bauten von vor M4") {
    const Werte& werte = *grundwerte();
    Loadout l = loadout(SCHROT, bauMit(werte, {"choke_eng", "patronenhalter"}, SCHROT),
                        bauMit(werte, {"schalldaempfer", "karabiner_kit"}, PISTOLE));
    l.bauVon(MP) = bauMit(werte, {"rotpunkt"}, MP); // jede Waffe merkt sich ihren Bau
    l.rauch = true;
    const std::string text = alsText(l);
    CHECK(text.find(' ') == std::string::npos); // ohne Leerzeichen (für die Aufnahme)
    CHECK(loadoutAusText(text) == l);

    // Ein alter Bau-Text (vor M4) ist der Bau des Sturmgewehrs, mit nackter Pistole.
    const Loadout alt = loadoutAusText("optik=rotpunkt,muendung=schalldaempfer,taktisch=rauch");
    CHECK(alt.primaer == STURM);
    CHECK(alt.rauch);
    CHECK(alt.bauVon(STURM).in(Slot::Optik) == "rotpunkt");
    CHECK(alt.bauVon(PISTOLE).leer());
    CHECK(loadoutAusText("-") == Loadout{});

    // Teile, die an eine Waffe nicht passen, fallen beim Bereinigen ab.
    Loadout falsch;
    falsch.bauVon(PISTOLE).in(Slot::Unterlauf) = "granatwerfer";
    falsch.bauVon(PISTOLE).in(Slot::Optik) = "zf_8x";
    falsch.bauVon(SCHROT).in(Slot::Abzug) = "feuermodus_umbau";
    CHECK(bereinige(falsch, werte) == 3);
    CHECK(falsch == Loadout{});
}

// ---------------------------------------------------------------------------
// Waffenwechsel
// ---------------------------------------------------------------------------

TEST_CASE("Waffenwechsel: Taste 2 nimmt die Pistole, Taste 1 die Primaerwaffe, das Mausrad die andere") {
    const Werte& werte = *grundwerte();
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(MP));
    CHECK(spiel.zustand().aktiveWaffe == 0);
    CHECK(spiel.waffe().klasse == MP);

    // Zur Pistole: dauert so lange, wie die Pistole zum Ziehen braucht.
    const int zurPistole = messeWechsel(spiel, TASTE_WAFFE_2);
    CHECK(spiel.zustand().aktiveWaffe == 1);
    CHECK(spiel.waffe().klasse == PISTOLE);
    CHECK(spiel.zustand().waffe.klasse == static_cast<int>(PISTOLE));
    CHECK(std::abs(zurPistole - sekunden(werte.pistole.ziehen)) <= 1);

    // Noch einmal Taste 2: nichts passiert.
    tippe(spiel, TASTE_WAFFE_2);
    CHECK(spiel.zustand().spieler.wechselAnteil == 0.0f);
    CHECK(spiel.waffe().klasse == PISTOLE);

    // Zurück mit Taste 1: dauert so lange wie das Ziehen der MP.
    const int zurueck = messeWechsel(spiel, TASTE_WAFFE_1);
    CHECK(spiel.waffe().klasse == MP);
    CHECK(std::abs(zurueck - sekunden(werte.mp.ziehen)) <= 1);
    CHECK(zurueck > zurPistole);

    // Mausrad: durch alle Feuerwaffen und das ausgerüstete Kampfmesser, dann zurück zu Platz 0.
    messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
    CHECK(spiel.waffe().klasse == PISTOLE);
    CHECK_FALSE(spiel.zustand().spieler.messerAusgeruestet);
    messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
    CHECK(spiel.zustand().spieler.messerAusgeruestet);
    messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
    CHECK_FALSE(spiel.zustand().spieler.messerAusgeruestet);
    CHECK(spiel.waffe().klasse == MP);
}

TEST_CASE("Waffenwechsel: jede Waffe behaelt ihre Munition, Nachladen bricht ab, waehrend des Wechsels kein Schuss") {
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(STURM));
    laufe(spiel, TASTE_FEUERN, 30); // ein paar Schüsse aus dem Sturmgewehr
    const int restSturm = spiel.zustand().waffe.munition;
    REQUIRE(restSturm < 30);
    // Nachladen beginnen und mittendrin wechseln: Das Nachladen ist abgebrochen.
    tippe(spiel, TASTE_NACHLADEN);
    REQUIRE(spiel.zustand().waffe.laedtNach);
    spiel.schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);

    // Während des Wechsels fällt kein Schuss, auch wenn die Taste gedrückt ist.
    const int schuesse = spiel.zustand().waffe.schussNummer;
    for (int i = 0; i < sekunden(0.3f); ++i) spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.schussNummer == 0); // die Pistole hat noch nicht geschossen
    (void)schuesse;
    laufe(spiel, 0, 30);
    REQUIRE(spiel.waffe().klasse == PISTOLE);
    CHECK(spiel.zustand().waffe.munition == 17);
    CHECK(spiel.zustand().ruhendeWaffe.munition == restSturm); // das Sturmgewehr hat ihre Munition behalten

    tippe(spiel, TASTE_FEUERN);
    CHECK(spiel.zustand().waffe.munition == 16);
    messeWechsel(spiel, TASTE_WAFFE_1);
    CHECK(spiel.zustand().waffe.munition == restSturm);
    CHECK(spiel.zustand().ruhendeWaffe.munition == 16);
}

TEST_CASE("Waffenwechsel: Anschlagschaft und Karabiner-Kit machen das Ziehen der Pistole langsamer") {
    const Werte& werte = *grundwerte();
    for (const char* id : {"anschlagschaft", "karabiner_kit"}) {
        CAPTURE(id);
        const Bau bau = bauMit(werte, {id}, PISTOLE);
        const WaffenWerte w = berechneWaffe(werte, bau, PISTOLE);
        CHECK(w.ziehen > werte.pistole.ziehen);
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(STURM, {}, bau));
        CHECK(std::abs(messeWechsel(spiel, TASTE_WAFFE_2) - sekunden(w.ziehen)) <= 1);
    }
}

// ---------------------------------------------------------------------------
// Pistole
// ---------------------------------------------------------------------------

TEST_CASE("Pistole: ein Schuss pro Klick, mit Vollautomatik-Umbau auf Taste V auch Dauerfeuer") {
    const Werte& werte = *grundwerte();
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(STURM));
        REQUIRE(nimmInDieHand(spiel, PISTOLE));
        CHECK_FALSE(spiel.waffe().automatisch);
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_EINZEL);
        laufe(spiel, TASTE_FEUERN, 60); // gedrückt halten
        CHECK(spiel.zustand().waffe.schussNummer == 1);
        laufe(spiel, 0, 2);
        laufe(spiel, TASTE_FEUERN, 2);
        CHECK(spiel.zustand().waffe.schussNummer == 2);
        // Ohne Umbau wechselt V nichts.
        tippe(spiel, TASTE_FEUERMODUS);
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_EINZEL);
    }
    {
        const Bau bau = bauMit(werte, {"vollautomatik_umbau"}, PISTOLE);
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(STURM, {}, bau));
        REQUIRE(nimmInDieHand(spiel, PISTOLE));
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_EINZEL); // beginnt im Einzelfeuer
        tippe(spiel, TASTE_FEUERMODUS);
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_AUTO);
        laufe(spiel, TASTE_FEUERN, 30); // eine halbe Sekunde halten
        const float erwartet = 0.5f * berechneWaffe(werte, bau, PISTOLE).feuerrate / 60.0f;
        CHECK(std::fabs(static_cast<float>(spiel.zustand().waffe.schussNummer) - erwartet) <= 1.5f);
        CHECK(spiel.zustand().waffe.schussNummer > 2);
        tippe(spiel, TASTE_FEUERMODUS);
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_EINZEL); // nur zwei Modi
    }
}

// ---------------------------------------------------------------------------
// Schrotflinte
// ---------------------------------------------------------------------------

TEST_CASE("Schrotflinte: mehrere Kugeln pro Schuss, danach wird gepumpt, erst dann der naechste Schuss") {
    const Werte& werte = *grundwerte();
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(SCHROT));
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.schussNummer == 1);
    // Eine Leuchtspur pro Kugel.
    CHECK(spiel.zustand().spuren.size() == static_cast<std::size_t>(werte.schrotflinte.kugeln));
    int pumpen = 0, takt = 0, zweiterSchuss = -1;
    for (takt = 1; takt < 120; ++takt) {
        spiel.schritt({(takt % 2 == 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f}); // ständig klicken
        pumpen += zaehle(spiel, EreignisArt::Pumpen);
        if (spiel.zustand().waffe.schussNummer == 2 && zweiterSchuss < 0) zweiterSchuss = takt;
    }
    CHECK(pumpen >= 1);
    // Der nächste Schuss kommt frühestens nach 60 / Feuerrate Sekunden (0,6 s).
    CHECK(zweiterSchuss >= sekunden(60.0f / werte.schrotflinte.feuerrate) - 1);
    CHECK(zweiterSchuss <= sekunden(60.0f / werte.schrotflinte.feuerrate) + 2);
}

TEST_CASE("Schrotflinte: Nachladen Patrone fuer Patrone, ein Klick bricht ab und schiesst sofort") {
    const Werte& werte = *grundwerte();
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(SCHROT));
    // Drei Schüsse.
    for (int takt = 0; spiel.zustand().waffe.schussNummer < 3 && takt < 600; ++takt) {
        spiel.schritt({(takt % 2 == 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
    }
    laufe(spiel, 0, 60); // fertig pumpen
    const int magazin = werte.schrotflinte.magazin;
    REQUIRE(magazin >= 4);
    REQUIRE(spiel.zustand().waffe.munition == magazin - 3);

    // Nachladen: jede Patrone dauert nachladezeit.
    spiel.schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    REQUIRE(spiel.zustand().waffe.laedtNach);
    int takte = 0, patronen = 0;
    while (spiel.zustand().waffe.munition < magazin - 1 && takte < 600) {
        spiel.schritt({0, 0.0f, 0.0f});
        patronen += zaehle(spiel, EreignisArt::PatroneRein);
        ++takte;
    }
    CHECK(patronen == 2);
    CHECK(std::abs(takte - 2 * sekunden(werte.schrotflinte.nachladezeit)) <= 2);
    CHECK(spiel.zustand().waffe.laedtNach); // lädt noch die letzte

    // Klick: Nachladen bricht ab, der Schuss fällt sofort.
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.schussNummer == 4);
    CHECK(spiel.zustand().waffe.munition == magazin - 2);
}

TEST_CASE("Schrotflinte: Patronenhalter macht die ersten Patronen jedes Nachladens schneller") {
    const Werte& werte = *grundwerte();
    const int magazin = werte.schrotflinte.magazin;
    auto ladeVoll = [&](const Bau& bau) {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(SCHROT, bau));
        // Leer schießen; dann lädt die Flinte von selbst nach (erst nach dem Pumpen).
        for (int takt = 0; !spiel.zustand().waffe.laedtNach && takt < 2000; ++takt) {
            spiel.schritt({(takt % 2 == 0 && spiel.zustand().waffe.munition > 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
        }
        REQUIRE(spiel.zustand().waffe.munition == 0);
        int takte = 0;
        // Aus leer (M5a): erst eine Patrone, dann einmal pumpen (Chambern), dann die übrigen.
        while (spiel.zustand().waffe.munition < magazin && takte < 2000) {
            spiel.schritt({0, 0.0f, 0.0f});
            ++takte;
        }
        return takte;
    };
    const int ohne = ladeVoll({});
    const AttachmentWerte* halter = findeAttachment(werte, "patronenhalter", SCHROT);
    REQUIRE(halter != nullptr);
    const int mit = ladeVoll(bauMit(werte, {"patronenhalter"}, SCHROT));
    const float t = werte.schrotflinte.nachladezeit;
    const float leer = werte.schrotflinte.nachladenLeer;
    const int schnell = std::min(halter->schnellePatronen, magazin);
    CHECK(std::abs(ohne - sekunden(static_cast<float>(magazin) * t + leer)) <= magazin);
    CHECK(std::abs(mit - sekunden(static_cast<float>(schnell) * (1.0f + halter->schnellesNachladen) * t +
                                  static_cast<float>(magazin - schnell) * t + leer)) <= magazin);
    CHECK(mit < ohne);
}

TEST_CASE("Schrotflinte: Halbautomatik-Umbau schiesst ohne Pumpen, Flintenlaufgeschoss ist eine Kugel") {
    const Werte& werte = *grundwerte();
    {
        // In zwei Sekunden ständigen Klickens: ohne Pumpen kein Pumpen-Klang und mehr Schüsse.
        auto klicke = [&](const Bau& bau, int* pumpen) {
            Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(SCHROT, bau));
            for (int takt = 0; takt < 120; ++takt) {
                spiel.schritt({(takt % 2 == 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
                // Gezählt wird das Pumpen nach dem Schuss; das Pumpen beim Chambern aus leer (wert 1, M5a) nicht.
                for (const Ereignis& e : spiel.ereignisse()) *pumpen += (e.art == EreignisArt::Pumpen && e.wert != 1) ? 1 : 0;
            }
            return spiel.zustand().waffe.schussNummer;
        };
        int pumpenOhne = 0, pumpenMit = 0;
        const int ohne = klicke({}, &pumpenOhne);
        const int mit = klicke(bauMit(werte, {"halbautomatik_umbau"}, SCHROT), &pumpenMit);
        CHECK(pumpenOhne > 0);
        CHECK(pumpenMit == 0);
        CHECK(mit > ohne);
    }
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(SCHROT, bauMit(werte, {"flintenlaufgeschoss"}, SCHROT)));
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        CHECK(spiel.zustand().spuren.size() == 1);
        // Auf 18 m trifft das Flintenlaufgeschoss viel härter als Schrot.
        auto schadenAuf18m = [&](const Bau& bau) {
            const auto w = werteMit([](Werte& x) { x.puppe.gesundheit = 10000.0f; });
            Spiel s(karteMitPuppe(18.0f), w, 1, loadout(SCHROT, bau));
            const Blick blick = zieleAuf(s, Vec3{0.0f, 0.0f, 18.0f} + BRUST);
            laufe(s, TASTE_ZIELEN, 30, blick.gier, blick.neigung);
            s.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
            return 10000.0f - s.zustand().soldaten[0].gesundheit;
        };
        CHECK(schadenAuf18m(bauMit(werte, {"flintenlaufgeschoss"}, SCHROT)) > 2.0f * schadenAuf18m({}));
    }
}

TEST_CASE("Schrotflinte: ein Schrotschuss zaehlt in der Treffsicherheit nur einmal") {
    const auto werte = werteMit([](Werte& w) {
        w.puppe.gesundheit = 10000.0f;
        w.schrotflinte.schrotStreuung = 0.01f;
    });
    Karte karte = karteMitPuppe(4.0f);
    karte.wellen = false;
    Spiel spiel(karte, werte, 1, loadout(SCHROT));
    const Blick blick = zieleAuf(spiel, Vec3{0.0f, 0.0f, 4.0f} + BRUST);
    spiel.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
    CHECK(spiel.zustand().wellen.schuesse == 1);
    CHECK(spiel.zustand().wellen.treffer == 1);
    const WaffenWerte& s = werte->schrotflinte;
    CHECK(10000.0f - spiel.zustand().soldaten[0].gesundheit ==
          doctest::Approx(static_cast<float>(s.kugeln) * s.schaden * s.koerperFaktor));
}

// ---------------------------------------------------------------------------
// Munition im Wellen-Modus
// ---------------------------------------------------------------------------

TEST_CASE("Munition: jede Waffe hat ihre eigene Reserve, die Wellenpause fuellt beide") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueKarte("wellen"), werte, 1, loadout(SCHROT));
    const SpielZustand& z = spiel.zustand();
    CHECK(z.waffe.reserve == werte->schrotflinte.magazin * werte->schrotflinte.reserveMagazine);
    CHECK(z.ruhendeWaffe.reserve == werte->pistole.magazin * werte->pistole.reserveMagazine);
    CHECK(z.ruhendeWaffe.klasse == static_cast<int>(PISTOLE));
}

TEST_CASE("Waffen: der Bot spielt den Wellen-Modus mit MP, Schrotflinte und Pistole, und die Aufnahme laeuft gleich ab") {
    const auto werte = ladeTestWerte();
    for (WaffenKlasse primaer : {MP, SCHROT}) {
        CAPTURE(waffenKennung(primaer));
        const int takte = 60 * 50; // 50 Sekunden: Vorbereitung und ein Stück Welle 1
        const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 11, takte, "wellen", loadout(primaer));
        CHECK(loadoutAusText(aufnahme.bau).primaer == primaer);
        // Abspielen: gleiche Prüfsumme wie beim Aufnehmen.
        Spiel a(baueKarte("wellen"), werte, aufnahme.saat, loadoutAusText(aufnahme.bau));
        Spiel b(baueKarte("wellen"), werte, aufnahme.saat, loadoutAusText(aufnahme.bau));
        for (const Eingabe& e : aufnahme.takte) {
            a.schritt(e);
            b.schritt(e);
        }
        CHECK(a.pruefsumme() == b.pruefsumme());
        CHECK(a.zustand().waffe.schussNummer + a.zustand().ruhendeWaffe.schussNummer > 0);
    }
}

TEST_CASE("Waffen: der Testmap-Bot wechselt mit Loadout auch die Waffe, und die Aufnahme laeuft gleich ab") {
    const auto werte = werteMitSoldaten(6);
    const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 5, 2000, "spiel", loadout(MP));
    CHECK(aufnahme == erzeugeKampfAufnahme(werte, 5, 2000, "spiel", loadout(MP)));
    Spiel spiel(baueKarte("spiel"), werte, aufnahme.saat, loadoutAusText(aufnahme.bau));
    int wechsel = 0;
    for (const Eingabe& e : aufnahme.takte) {
        spiel.schritt(e);
        wechsel += zaehle(spiel, EreignisArt::WaffeZiehen);
    }
    CHECK(wechsel >= 2);
}

// Ammar, 22.11.2026 (nach dem Sniper-Einschub): Der Klick, der den letzten Schuss auslöst, ist kein Klick ins Leere.
// Vorher spielte er zusammen mit dem Schuss einen leeren Klick und startete sofort das Nachladen; die Remington pumpte
// dann nach dem letzten Schuss nicht mehr (keine Hülse).
TEST_CASE("Letzter Schuss: Remington pumpt erst, Glock klickt nicht ins Leere, dann wird von selbst nachgeladen") {
    for (WaffenKlasse klasse : {SCHROT, PISTOLE}) {
        CAPTURE(waffenKennung(klasse));
        const Werte& werte = *grundwerte();
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(klasse == PISTOLE ? STURM : klasse));
        if (klasse == PISTOLE) messeWechsel(spiel, TASTE_WAFFE_2);
        REQUIRE(spiel.waffe().klasse == klasse);
        int letzterSchuss = -1, start = -1, leerKlicks = 0, pumpenDanach = 0;
        for (int takt = 0; takt < 2000 && start < 0; ++takt) {
            // Ein Klick genau dann, wenn die Waffe wieder schussbereit ist (wie ein Spieler, der zügig weiterschießt).
            const bool klick = spiel.zustand().waffe.munition > 0 && spiel.zustand().waffe.pumpAnteil == 0.0f && takt % 40 == 0;
            const int vorher = spiel.zustand().waffe.schussNummer;
            spiel.schritt({klick ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
            if (spiel.zustand().waffe.schussNummer != vorher) letzterSchuss = takt;
            leerKlicks += zaehle(spiel, EreignisArt::LeerKlick);
            if (letzterSchuss >= 0 && spiel.zustand().waffe.munition == 0) {
                for (const Ereignis& e : spiel.ereignisse()) pumpenDanach += (e.art == EreignisArt::Pumpen && e.wert != 1) ? 1 : 0;
            }
            if (spiel.zustand().waffe.laedtNach) start = takt;
        }
        REQUIRE(start > 0);
        CHECK(leerKlicks == 0);
        CHECK(start - letzterSchuss >= sekunden(0.25f));
        if (klasse == SCHROT) {
            CHECK(pumpenDanach == 1); // nach dem letzten Schuss wird gepumpt, die Hülse fliegt heraus
            CHECK(start - letzterSchuss >= sekunden(60.0f / werte.schrotflinte.feuerrate) - 1);
        }
    }
}

TEST_CASE("Waffen-Kategorien (M5d): jede Waffe hat eine Kategorie, Primärwaffen und Pistolen passen dazu") {
    int proKategorie[KATEGORIE_ANZAHL] = {};
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
        const WaffenKategorie kategorie = waffenKategorie(klasse);
        REQUIRE(static_cast<int>(kategorie) < KATEGORIE_ANZAHL);
        ++proKategorie[static_cast<int>(kategorie)];
        // Der Platz im Loadout (Primärwaffe oder Pistole) folgt aus der Kategorie.
        CHECK(istPrimaerKategorie(kategorie) == istPrimaer(klasse));
    }
    // Keine Kategorie ist leer (sonst stünde im Menü ein Reiter ohne Waffe).
    for (int i = 0; i < KATEGORIE_ANZAHL; ++i) {
        CHECK(proKategorie[i] >= 1);
        CHECK(std::string(kategorieKennung(static_cast<WaffenKategorie>(i))).size() > 3);
        CHECK(std::string(kategorieName(static_cast<WaffenKategorie>(i))).size() > 3);
    }
    CHECK(waffenKategorie(WaffenKlasse::Sturmgewehr) == WaffenKategorie::Sturmgewehre);
    CHECK(waffenKategorie(WaffenKlasse::SturmgewehrLeise) == WaffenKategorie::Sturmgewehre);
    CHECK(waffenKategorie(WaffenKlasse::Dmr) == WaffenKategorie::Dmr);
    CHECK(waffenKategorie(WaffenKlasse::Pistole) == WaffenKategorie::Pistolen);
    CHECK(std::string(kategorieName(WaffenKategorie::Dmr)) == "DMRs");
    CHECK(std::string(kategorieKennung(WaffenKategorie::Dmr)) == "dmrs");
    CHECK(std::string(kategorieName(WaffenKategorie::Scharfschuetzengewehre)) == "Scharfschützengewehre");
    CHECK(std::string(kategorieKennung(WaffenKategorie::Maschinenpistolen)) == "maschinenpistolen");
    CHECK(proKategorie[static_cast<int>(WaffenKategorie::Sturmgewehre)] >= 2);
}

TEST_CASE("SKS (DMR) und AS VAL (gedaempftes Sturmgewehr): Werte, fest verbauter Schalldaempfer und Umbauten") {
    const Werte& werte = *grundwerte();
    const WaffenKlasse DMR = WaffenKlasse::Dmr;
    const WaffenKlasse VAL = WaffenKlasse::SturmgewehrLeise;

    // 1. SKS: eigene Kategorie DMRs, halbautomatisch, hoher Schaden & Reichweite, ab Spielerlevel 3.
    const WaffenWerte& sks = werte.grundwaffe(DMR);
    CHECK(waffenKennung(DMR) == std::string("dmr"));
    CHECK(sks.name == "SKS");
    CHECK(istPrimaer(DMR));
    CHECK_FALSE(sks.automatisch);
    CHECK(sks.magazin == 20);
    CHECK(sks.schaden > werte.sturmgewehr.schaden * 1.8f);
    CHECK(sks.reichweiteVoll > werte.sturmgewehr.reichweiteVoll);
    CHECK(werte.fortschritt.waffeAbLevel[static_cast<std::size_t>(DMR)] == 3);
    CHECK(hatSlot(werte, DMR, Slot::Muendung));
    CHECK(hatSlot(werte, DMR, Slot::Optik));
    CHECK(findeAttachment(werte, "zf_8x", DMR) != nullptr);
    CHECK(findeAttachment(werte, "zweibein", DMR) != nullptr);

    // SKS-Umbauten: Erweitertes Magazin (30), 7,62x54-Präzisionsumbau (10 Schuss, mehr Schaden), Vollautomatik-Umbau.
    {
        Bau b;
        b.in(Slot::Magazin) = "magazin_erweitert";
        CHECK(berechneWaffe(werte, b, DMR).magazin == 30);

        Bau kal;
        kal.in(Slot::UmbauKit) = "kaliber_umbau";
        const WaffenWerte wKal = berechneWaffe(werte, kal, DMR);
        CHECK(wKal.magazin == 10);
        CHECK(wKal.schaden > sks.schaden * 1.30f);
        CHECK(wKal.durchschlag >= 0.29f);

        Bau voll;
        voll.in(Slot::Abzug) = "vollautomatik_umbau";
        Loadout l;
        l.primaer = DMR;
        l.bauVon(DMR) = voll;
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, l);
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_EINZEL);
        Eingabe e{};
        e.tasten = TASTE_FEUERMODUS;
        spiel.schritt(e);
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_AUTO);
    }

    // 2. AS VAL: Kategorie Sturmgewehre, Vollautomatik, 20 Schuss, ab Spielerlevel 16, fest verbauter Schalldämpfer.
    // Seit 25.11.2026 (Ammar): langsamer als die M4A1, dafür mehr Schaden pro Schuss (3 Körpertreffer pro Soldat).
    const WaffenWerte& val = werte.grundwaffe(VAL);
    CHECK(waffenKennung(VAL) == std::string("sturmgewehr_leise"));
    CHECK(val.name == "AS VAL");
    CHECK(istPrimaer(VAL));
    CHECK(val.automatisch);
    CHECK(val.magazin == 20);
    CHECK(val.feuerrate < werte.sturmgewehr.feuerrate);
    CHECK(val.schaden > werte.sturmgewehr.schaden * 1.3f);
    CHECK(3.0f * val.schaden >= werte.soldat.gesundheit);
    CHECK(val.schalldaempfer);
    CHECK(val.muendungsfeuerFaktor == doctest::Approx(0.0f));
    CHECK(val.lautstaerke <= 0.20f);
    CHECK(werte.fortschritt.waffeAbLevel[static_cast<std::size_t>(VAL)] == 16);
    CHECK_FALSE(hatSlot(werte, VAL, Slot::Muendung)); // fest verbauter Integralschalldämpfer
    CHECK(hatSlot(werte, VAL, Slot::Lauf));

    // AS VAL schießt schon komplett nackt gedämpft (EreignisArt::SchussGedaempft).
    {
        Loadout l;
        l.primaer = VAL;
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, l);
        Eingabe e{};
        e.tasten = TASTE_FEUERN;
        spiel.schritt(e);
        bool gedaempft = false, laut = false;
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::SchussGedaempft) gedaempft = true;
            if (ev.art == EreignisArt::Schuss) laut = true;
        }
        CHECK(gedaempft);
        CHECK_FALSE(laut);
    }

    // AS VAL Umbauten: 30-Schuss-Magazin, VSS-Holzschaft, VSS-Präzisionsumbau (10 Schuss, deutlich mehr Schaden & Reichweite).
    {
        Bau b;
        b.in(Slot::Magazin) = "magazin_erweitert";
        b.in(Slot::Schaft) = "schaft_schwer";
        const WaffenWerte wMag = berechneWaffe(werte, b, VAL);
        CHECK(wMag.magazin == 30);
        CHECK(wMag.rueckstossHoch < val.rueckstossHoch);

        Bau vss;
        vss.in(Slot::UmbauKit) = "kaliber_umbau";
        const WaffenWerte wVss = berechneWaffe(werte, vss, VAL);
        CHECK(wVss.magazin == 10);
        CHECK(wVss.schaden > val.schaden * 1.40f);
        CHECK(2.0f * wVss.schaden >= werte.soldat.gesundheit);
        CHECK(wVss.reichweiteVoll > val.reichweiteVoll * 1.40f);
        CHECK(wVss.schalldaempfer);
    }
}

// ---------------------------------------------------------------------------
// Waffenplätze (Schritt „Neue Waffen & Perk“, 24.11.2026)
// ---------------------------------------------------------------------------

TEST_CASE("Waffenplaetze: Pistole und Granatwerfer stecken nie im ersten Platz, mit Waffenmeister gibt es den dritten") {
    const Werte& werte = *grundwerte();
    const WaffenKlasse GL = WaffenKlasse::Granatwerfer;

    // Ein Loadout mit Pistole oder Granatwerfer als Primärwaffe räumt das Spiel auf: Es wird das Sturmgewehr.
    for (WaffenKlasse k : {PISTOLE, GL}) {
        Loadout falsch;
        falsch.primaer = k;
        bereinige(falsch, werte);
        CHECK(falsch.primaer == STURM);
        Loadout roh;
        roh.primaer = k;
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, roh);
        CHECK(spiel.waffe().klasse == STURM);
    }
    CHECK(loadoutAusText("primaer=pistole").primaer == STURM);
    CHECK(loadoutAusText("primaer=granatwerfer").primaer == STURM);
    CHECK(loadoutAusText("primaer=lmg").primaer == WaffenKlasse::Lmg);

    // Ohne den Perk: zwei Plätze. Im zweiten steckt die Pistole oder stattdessen der Granatwerfer; Taste 3 tut nichts.
    Loadout zwei;
    zwei.sekundaer = GL;
    bereinige(zwei, werte);
    CHECK(zwei.sekundaer == GL);
    CHECK(anzahlWaffenPlaetze(zwei, werte) == 2);
    CHECK(istImLoadout(zwei, werte, GL));
    CHECK_FALSE(istImLoadout(zwei, werte, PISTOLE));
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, zwei);
        CHECK(spiel.zustand().waffenAnzahl == 2);
        messeWechsel(spiel, TASTE_WAFFE_3);
        CHECK(spiel.waffe().klasse == STURM);
        messeWechsel(spiel, TASTE_WAFFE_2);
        CHECK(spiel.waffe().klasse == GL);
    }

    // Mit „Waffenmeister“: drei Plätze. Die Pistole kommt zurück in den zweiten, der Granatwerfer in den dritten.
    Loadout drei = zwei;
    drei.perks[1] = "waffenmeister";
    bereinige(drei, werte);
    CHECK(anzahlWaffenPlaetze(drei, werte) == 3);
    CHECK(drei.primaer == STURM);
    CHECK(drei.sekundaer == PISTOLE);
    CHECK(drei.spezial == GL);
    CHECK(istImLoadout(drei, werte, PISTOLE));
    CHECK(istImLoadout(drei, werte, GL));
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, drei);
        const SpielZustand& z = spiel.zustand();
        CHECK(z.waffenAnzahl == 3);
        messeWechsel(spiel, TASTE_WAFFE_3);
        CHECK(spiel.waffe().klasse == GL);
        CHECK(z.aktiveWaffe == 2);
        CHECK(z.waffe.klasse == static_cast<int>(GL));
        messeWechsel(spiel, TASTE_WAFFE_2);
        CHECK(spiel.waffe().klasse == PISTOLE);
        messeWechsel(spiel, TASTE_WAFFE_1);
        CHECK(spiel.waffe().klasse == STURM);
        // Das Mausrad geht der Reihe nach durch alle drei Waffenplätze und das Kampfmesser.
        messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
        CHECK(spiel.waffe().klasse == PISTOLE);
        CHECK_FALSE(z.spieler.messerAusgeruestet);
        messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
        CHECK(spiel.waffe().klasse == GL);
        CHECK_FALSE(z.spieler.messerAusgeruestet);
        messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
        CHECK(z.spieler.messerAusgeruestet);
        messeWechsel(spiel, TASTE_WAFFE_WECHSEL);
        CHECK_FALSE(z.spieler.messerAusgeruestet);
        CHECK(spiel.waffe().klasse == STURM);
        // Die Anzeige kennt in jedem Takt alle drei Plätze, und der Platz in der Hand stimmt mit der Waffe überein.
        for (int platz = 0; platz < 3; ++platz) {
            CHECK(z.waffenPlaetze[static_cast<std::size_t>(platz)].klasse == static_cast<int>(drei.waffeImPlatz(platz)));
        }
        CHECK(z.waffenPlaetze[static_cast<std::size_t>(z.aktiveWaffe)].munition == z.waffe.munition);
    }
}

// ---------------------------------------------------------------------------
// 6 neue Waffen: Desert Eagle, .357 Revolver, AA-12, P90, KRISS Vector, Armbrust
// ---------------------------------------------------------------------------

TEST_CASE("Sechs neue Waffen: Kategorien, Plaetze, Grundwerte und Umbauten") {
    const Werte& werte = *grundwerte();
    REQUIRE(WAFFEN_ANZAHL == 17);

    const WaffenKlasse DEAGLE = WaffenKlasse::Deagle;
    const WaffenKlasse REV = WaffenKlasse::Revolver;
    const WaffenKlasse AA12 = WaffenKlasse::Aa12;
    const WaffenKlasse P90 = WaffenKlasse::P90;
    const WaffenKlasse VEC = WaffenKlasse::Vector;
    const WaffenKlasse ARM = WaffenKlasse::Armbrust;

    // Kategorien & Waffenplätze
    CHECK(waffenKategorie(DEAGLE) == WaffenKategorie::Pistolen);
    CHECK(waffenKategorie(REV) == WaffenKategorie::Pistolen);
    CHECK(waffenKategorie(AA12) == WaffenKategorie::Schrotflinten);
    CHECK(waffenKategorie(P90) == WaffenKategorie::Maschinenpistolen);
    CHECK(waffenKategorie(VEC) == WaffenKategorie::Maschinenpistolen);
    CHECK(waffenKategorie(ARM) == WaffenKategorie::Spezialwaffen);
    CHECK(istPistole(DEAGLE));
    CHECK(istPistole(REV));
    CHECK(istSpezial(ARM));
    CHECK(istPrimaer(AA12));
    CHECK(istPrimaer(P90));
    CHECK(istPrimaer(VEC));
    CHECK_FALSE(istPrimaer(DEAGLE));
    CHECK_FALSE(istPrimaer(REV));
    CHECK_FALSE(istPrimaer(ARM));

    // Desert Eagle: 1-Schuss-Kopfschuss, guter Durchschlag, optionales Jagd-Visier & Jagd-Kit
    const WaffenWerte& deagle = werte.grundwaffe(DEAGLE);
    CHECK_FALSE(deagle.automatisch);
    CHECK(deagle.schaden * deagle.kopfFaktor >= werte.soldat.gesundheit);
    CHECK(deagle.durchschlag >= 0.10f);
    CHECK(deagle.rueckstossHoch > werte.pistole.rueckstossHoch * 2.0f);
    {
        Bau b;
        b.in(Slot::Optik) = "zf_2_5x";
        b.in(Slot::UmbauKit) = "jagd_kit";
        const WaffenWerte j = berechneWaffe(werte, b, DEAGLE);
        CHECK(j.zoom == doctest::Approx(2.5f));
        CHECK(j.schaden > deagle.schaden);
        CHECK(j.reichweiteVoll > deagle.reichweiteVoll);
    }

    // .357 Revolver: 6-Schuss-Trommel ohne Kammer, Einzelnachladen + Speedloader
    const WaffenWerte& rev = werte.grundwaffe(REV);
    CHECK(rev.magazin == 6);
    CHECK(rev.ohneKammer);
    CHECK(rev.einzelnNachladen);
    CHECK(rev.schaden * rev.kopfFaktor >= werte.soldat.gesundheit);
    CHECK(rev.durchschlag >= 0.12f);
    {
        Bau b;
        b.in(Slot::UmbauKit) = "schnelllader_trommel";
        const WaffenWerte sl = berechneWaffe(werte, b, REV);
        CHECK_FALSE(sl.einzelnNachladen);
        CHECK(sl.nachladezeit < 6.0f * rev.nachladezeit);
    }

    // AA-12: vollautomatische Magazin-Schrotflinte (8 / 12 / 20 Schuss)
    const WaffenWerte& aa12 = werte.grundwaffe(AA12);
    CHECK(aa12.automatisch);
    CHECK_FALSE(aa12.pumpe);
    CHECK_FALSE(aa12.einzelnNachladen);
    CHECK(aa12.kugeln >= 6);
    CHECK(aa12.gewichtKg > werte.schrotflinte.gewichtKg);
    {
        Bau b;
        b.in(Slot::Magazin) = "magazin_trommel";
        CHECK(berechneWaffe(werte, b, AA12).magazin == 20);
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadout(AA12));
        laufe(spiel, TASTE_FEUERN, 40);
        CHECK(spiel.zustand().waffe.schussNummer >= 3); // feuert bei gedrückter Taste automatisch weiter!
    }

    // P90: 50-Schuss-Obermagazin, hohe Feuerrate, serienmäßiger Panzerdurchschlag
    const WaffenWerte& p90 = werte.grundwaffe(P90);
    CHECK(p90.magazin == 50);
    CHECK(p90.feuerrate >= 900.0f);
    CHECK(p90.durchschlag >= 0.10f);
    CHECK(p90.schadenGepanzertFaktor > 1.2f);

    // KRISS Vector: 1100+ Schuss/min, sehr flacher Rückstoß, kompaktes Magazin
    const WaffenWerte& vec = werte.grundwaffe(VEC);
    CHECK(vec.feuerrate >= 1100.0f);
    CHECK(vec.rueckstossHoch < werte.mp.rueckstossHoch * 0.7f);
    CHECK(vec.magazin <= 25);

    // Loadout-Platzierung mit Waffenmeister: Deagle in Platz 2, Armbrust in Platz 3
    Loadout l;
    l.primaer = P90;
    l.sekundaer = DEAGLE;
    l.spezial = ARM;
    l.perks[1] = "waffenmeister";
    bereinige(l, werte);
    CHECK(l.primaer == P90);
    CHECK(l.sekundaer == DEAGLE);
    CHECK(l.spezial == ARM);
    CHECK(anzahlWaffenPlaetze(l, werte) == 3);
}

TEST_CASE("Taktische Armbrust: lautlos, schneller Projektil-Bolzen und Bolzen-Umbauten") {
    const Werte& werte = *grundwerte();
    const WaffenKlasse ARM = WaffenKlasse::Armbrust;
    const WaffenWerte& arm = werte.grundwaffe(ARM);
    CHECK(arm.projektil);
    CHECK(arm.ohneKammer);
    CHECK(arm.schalldaempfer);
    CHECK(arm.lautstaerke == doctest::Approx(0.0f));
    CHECK(arm.projektilWirkung == ProjektilWirkung::Bolzen);
    const WaffenWerte& gl = werte.grundwaffe(WaffenKlasse::Granatwerfer);
    CHECK(arm.projektilTempo > gl.projektilTempo * 1.5f);
    CHECK(arm.projektilSchwerkraft < gl.projektilSchwerkraft);

    // 1. Standard-Bolzen: lautloser Abschuss (SchussGedaempft), fliegt als GRANATE_BOLZEN und tötet Puppe auf 12 m.
    {
        Loadout l;
        l.sekundaer = ARM;
        Spiel spiel(karteMitPuppe(12.0f), grundwerte(), 1, l);
        messeWechsel(spiel, TASTE_WAFFE_2);
        REQUIRE(spiel.waffe().klasse == ARM);
        const Blick blick = zieleAuf(spiel, Vec3{0.0f, 0.0f, 12.0f} + BRUST);
        laufe(spiel, TASTE_ZIELEN, 25, blick.gier, blick.neigung);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        CHECK(zaehle(spiel, EreignisArt::SchussGedaempft) == 1);
        CHECK(zaehle(spiel, EreignisArt::Schuss) == 0);
        REQUIRE(spiel.zustand().granaten.size() == 1);
        CHECK(spiel.zustand().granaten[0].art == GRANATE_BOLZEN);
        // Nach ~0,25 s schlägt der schnelle Bolzen in die Puppe ein und tötet sie.
        laufe(spiel, 0, 20, blick.gier, blick.neigung);
        CHECK_FALSE(spiel.zustand().soldaten[0].lebt);
    }

    // 2. Sprengspitzen-Bolzen: klebt nach Einschlag für kurzen Zünder und explodiert.
    {
        Loadout l;
        l.sekundaer = ARM;
        l.bauVon(ARM).in(Slot::Munition) = "bolzen_spreng";
        const WaffenWerte sp = berechneWaffe(werte, l.bauVon(ARM), ARM);
        CHECK(sp.projektilWirkung == ProjektilWirkung::Sprengbolzen);
        CHECK(sp.explosionsRadius >= 4.0f);
        CHECK(sp.projektilZuender > 0.2f);
        Spiel spiel(karteMitPuppe(12.0f), werteMit([](Werte& w) { w.puppe.gesundheit = 1000.0f; }), 1, l);
        messeWechsel(spiel, TASTE_WAFFE_2);
        const Blick blick = zieleAuf(spiel, Vec3{0.0f, 0.0f, 12.0f} + BRUST);
        laufe(spiel, TASTE_ZIELEN, 25, blick.gier, blick.neigung);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        int explosionen = 0;
        for (int t = 0; t < 60; ++t) {
            spiel.schritt({0, blick.gier, blick.neigung});
            explosionen += zaehle(spiel, EreignisArt::Explosion);
        }
        CHECK(explosionen == 1);
    }

    // 3. Rauchbolzen: erzeugt am Einschlagpunkt eine Rauchwolke.
    {
        Loadout l;
        l.sekundaer = ARM;
        l.bauVon(ARM).in(Slot::Munition) = "bolzen_rauch";
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, l);
        messeWechsel(spiel, TASTE_WAFFE_2);
        spiel.schritt({TASTE_FEUERN, 0.0f, -0.35f}); // schräg auf den Boden
        laufe(spiel, 0, 40, 0.0f, -0.35f);
        CHECK(spiel.zustand().rauch.size() == 1);
    }

    // 4. Blendbolzen: zündet BlendKnall.
    {
        Loadout l;
        l.sekundaer = ARM;
        l.bauVon(ARM).in(Slot::Munition) = "bolzen_blend";
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, l);
        messeWechsel(spiel, TASTE_WAFFE_2);
        spiel.schritt({TASTE_FEUERN, 0.0f, -0.35f});
        int blende = 0;
        for (int t = 0; t < 40; ++t) {
            spiel.schritt({0, 0.0f, -0.35f});
            blende += zaehle(spiel, EreignisArt::BlendKnall);
        }
        CHECK(blende == 1);
    }

    // 5. Repetiermagazin: 5 Bolzen im Magazin.
    {
        Bau b;
        b.in(Slot::UmbauKit) = "repetier_magazin";
        CHECK(berechneWaffe(werte, b, ARM).magazin == 5);
    }
}

TEST_CASE("M249 (LMG): deutlich spuerbarer Rueckstoss im Vergleich zur M4A1") {
    const Werte& werte = *grundwerte();
    const WaffenWerte& lmg = werte.grundwaffe(WaffenKlasse::Lmg);
    const WaffenWerte& m4 = werte.grundwaffe(WaffenKlasse::Sturmgewehr);
    CHECK(lmg.name == "M249");
    CHECK(lmg.rueckstossHoch >= 1.0f);
    CHECK(lmg.rueckstossHoch > m4.rueckstossHoch * 1.25f);
    CHECK(lmg.rueckstossSeite >= 0.55f);
    CHECK(lmg.rueckstossSeite > m4.rueckstossSeite * 1.3f);
    CHECK(lmg.kameraRuck > m4.kameraRuck * 1.15f);
}

TEST_CASE("Kampfmesser-Slot: Taste 4 ruft Messer auf/ab, +15 % Tempo, LMB-Hieb, RMB-Schwerstich, 1/2/3 wechseln zurueck") {
    const auto werte = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });

    // 1. Umschalten merkt sich die vorherige Feuerwaffe (Pistole in Platz 1) und Taste 1 wechselt sauber zurück.
    {
        Spiel spiel(baueLeereKarte(), werte, 1, loadout(STURM));
        messeWechsel(spiel, TASTE_WAFFE_2);
        REQUIRE(spiel.zustand().aktiveWaffe == 1);
        REQUIRE_FALSE(spiel.zustand().spieler.messerAusgeruestet);

        messeWechsel(spiel, TASTE_WAFFE_MESSER);
        CHECK(spiel.zustand().spieler.messerAusgeruestet);
        CHECK(spiel.zustand().aktiveWaffe == 1);

        // Nochmals Taste 4 -> zurück zur gemerkten Pistole!
        messeWechsel(spiel, TASTE_WAFFE_MESSER);
        CHECK_FALSE(spiel.zustand().spieler.messerAusgeruestet);
        CHECK(spiel.zustand().aktiveWaffe == 1);
        CHECK(spiel.waffe().klasse == PISTOLE);

        // Wieder Messer ausrüsten und direkt mit Taste 1 auf Primärwaffe wechseln.
        messeWechsel(spiel, TASTE_WAFFE_MESSER);
        REQUIRE(spiel.zustand().spieler.messerAusgeruestet);
        messeWechsel(spiel, TASTE_WAFFE_1);
        CHECK_FALSE(spiel.zustand().spieler.messerAusgeruestet);
        CHECK(spiel.zustand().aktiveWaffe == 0);
        CHECK(spiel.waffe().klasse == STURM);
    }

    // 2. +15 % Tempo-Bonus mit ausgerüstetem Kampfmesser gegenüber normaler Waffe.
    {
        auto messeWeg = [&](bool mitMesser) {
            Spiel s(baueLeereKarte(), werte, 2, loadout(STURM));
            if (mitMesser) messeWechsel(s, TASTE_WAFFE_MESSER);
            const Vec3 start = s.zustand().spieler.ort;
            laufe(s, TASTE_VOR, 90);
            return laenge(s.zustand().spieler.ort - start);
        };
        const float wegWaffe = messeWeg(false);
        const float wegMesser = messeWeg(true);
        CHECK(wegMesser > wegWaffe * 1.10f);
    }

    // 3. LMB-Schnellhieb (alternierend 1/2, 110 Schaden) und RMB-Schwerstich (3, 180 Schaden auf 2,8 m).
    {
        Spiel spiel(karteMitPuppe(2.0f), werte, 3, loadout(STURM));
        messeWechsel(spiel, TASTE_WAFFE_MESSER);
        REQUIRE(spiel.zustand().spieler.messerAusgeruestet);
        const float hpStart = spiel.zustand().soldaten[0].gesundheit;

        // Erster LMB-Hieb -> stichArt 1, 110 Schaden
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        const std::uint8_t art1 = spiel.zustand().spieler.messerStichArt;
        CHECK((art1 == 1 || art1 == 2));
        laufe(spiel, 0, sekunden(werte->messer.schnellDauer) + 12);
        const float hpNach1 = spiel.zustand().soldaten[0].gesundheit;
        CHECK(hpStart - hpNach1 == doctest::Approx(werte->messer.schnellSchaden));

        // Zweiter LMB-Hieb -> andere Hand (alternierend)
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        const std::uint8_t art2 = spiel.zustand().spieler.messerStichArt;
        CHECK((art2 == 1 || art2 == 2));
        CHECK(art2 != art1);
        laufe(spiel, 0, sekunden(werte->messer.schnellDauer) + 12);
        const float hpNach2 = spiel.zustand().soldaten[0].gesundheit;
        CHECK(hpNach1 - hpNach2 == doctest::Approx(werte->messer.schnellSchaden));

        // RMB-Schwerstich auf 2,8 m -> stichArt 3, 180 Schaden
        spiel.versetzeSpieler({0.0f, 0.0f, -0.8f}, 0.0f);
        spiel.schritt({0, 0.0f, 0.0f});
        spiel.schritt({TASTE_ZIELEN, 0.0f, 0.0f});
        CHECK(spiel.zustand().spieler.messerStichArt == 3);
        laufe(spiel, 0, sekunden(werte->messer.schwerDauer) + 16);
        const float hpNach3 = spiel.zustand().soldaten[0].gesundheit;
        CHECK(hpNach2 - hpNach3 == doctest::Approx(werte->messer.schwerSchaden));
        CHECK(werte->messer.schwerSchaden == doctest::Approx(180.0f));
    }
}
