// Tests fuer das Attachment-System (M2, PLAN.md Abschnitt 5):
// Jede Wirkung jedes Teils wird im laufenden Spielkern nachgemessen.
// (Ohne Umlaute in den Testnamen, damit jede Konsole sie richtig zeigt.)
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

const float DT = static_cast<float>(TAKT_DAUER);
const Vec3 BRUST{0.0f, 1.25f, 0.0f};
const Vec3 KOPF{0.0f, 1.66f, 0.0f};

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

// Ein Bau aus den genannten Teilen (jedes landet in seinem Slot).
Bau bauMit(const Werte& werte, std::initializer_list<const char*> ids, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    Bau bau;
    for (const char* id : ids) {
        const AttachmentWerte* a = findeAttachment(werte, id, klasse);
        REQUIRE_MESSAGE(a != nullptr, "Dieses Attachment fehlt in attachments.toml: " << id << " an " << waffenKennung(klasse));
        bau.in(a->slot) = id;
    }
    return bau;
}

const AttachmentWerte& teil(const Werte& werte, const char* id, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    const AttachmentWerte* a = findeAttachment(werte, id, klasse);
    REQUIRE_MESSAGE(a != nullptr, "Dieses Attachment fehlt in attachments.toml: " << id << " an " << waffenKennung(klasse));
    return *a;
}

// Ein Loadout, in dem genau diese Waffe (mit diesem Bau) steckt (M4). Die Pistole steckt wie im Spiel im
// zweiten Platz (tests/helpers.h, loadoutMitWaffe); nach dem Start nimmt nimmInDieHand sie in die Hand.
Loadout loadoutMit(WaffenKlasse klasse, const Bau& bau) {
    return loadoutMitWaffe(klasse, bau);
}

// Alle vier Waffen: großes Magazin, damit Messungen nicht vom Nachladen gestört
// werden, und Schrot fast ohne Streuung, damit alle Kugeln dasselbe Teil treffen.
void fuerMessungen(Werte& w) {
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        WaffenWerte& g = w.grundwaffe(static_cast<WaffenKlasse>(i));
        g.magazin = 300;
        if (g.kugeln > 1) g.schrotStreuung = 0.005f;
    }
}

// Leere Flaeche mit Puppen. Der Spieler startet im Nullpunkt und schaut nach +Z.
Karte karteMitPuppen(std::initializer_list<PuppenPlatz> puppen) {
    Karte karte = baueLeereKarte();
    for (const PuppenPlatz& p : puppen) karte.puppen.push_back(p);
    return karte;
}

// Geht ins Visier, zielt auf einen Punkt und gibt genau einen Schuss ab.
void schiesseAuf(Spiel& spiel, Vec3 punkt) {
    const Blick blick = zieleAuf(spiel, punkt);
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
}

// Feuert: Dauerfeuer bei automatischen Waffen, sonst so schnell geklickt wie möglich
// (jeden zweiten Takt). So misst man bei jeder Waffe die Feuerrate.
std::uint32_t feuerTaste(const Spiel& spiel, int takt) {
    if (spiel.waffe().automatisch || spiel.zustand().waffe.feuermodus == FEUERMODUS_AUTO) return TASTE_FEUERN;
    return (takt % 2 == 0) ? TASTE_FEUERN : 0u;
}

// Rueckstoss nach sechs Schuessen aus der Huefte (hoch und seitlich, Bogenmass).
// Die Erholung ist fuer die Messung fast abgeschaltet: So zaehlt nur, wie weit
// die Waffe gestiegen ist, egal wie schnell sie feuert.
struct Rueckstoss {
    float hoch = 0.0f, seite = 0.0f;
};
Rueckstoss messeRueckstoss(const Bau& bau, std::uint32_t zusatzTasten = 0, int vorlauf = 0,
                           WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    const auto werte = werteMit([](Werte& w) {
        fuerMessungen(w);
        for (int i = 0; i < WAFFEN_ANZAHL; ++i) w.grundwaffe(static_cast<WaffenKlasse>(i)).rueckstossErholung = 0.0001f;
    });
    Spiel spiel(baueLeereKarte(), werte, 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    laufe(spiel, zusatzTasten, vorlauf);
    for (int takt = 0; spiel.zustand().waffe.schussNummer < 6 && takt < 3000; ++takt) {
        spiel.schritt({feuerTaste(spiel, takt) | zusatzTasten, 0.0f, 0.0f});
    }
    laufe(spiel, zusatzTasten, 18); // der letzte Stoss kommt noch an
    return {spiel.zustand().spieler.rueckstossNeigung, -spiel.zustand().spieler.rueckstossGier};
}

// Schuesse in drei Sekunden Dauerfeuer (oder schnellem Klicken).
int messeSchuesse(const Bau& bau, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    const auto werte = werteMit([](Werte& w) { fuerMessungen(w); });
    Spiel spiel(baueLeereKarte(), werte, 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    for (int takt = 0; takt < 180; ++takt) spiel.schritt({feuerTaste(spiel, takt), 0.0f, 0.0f});
    return spiel.zustand().waffe.schussNummer;
}

// Takte zwischen dem ersten und zweiten Schuss, wenn in jedem Takt neu geklickt
// wird (für Waffen mit einem Schuss pro Klick).
int messeSchussAbstand(const Bau& bau, WaffenKlasse klasse) {
    const auto werte = werteMit([](Werte& w) { fuerMessungen(w); });
    Spiel spiel(baueLeereKarte(), werte, 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    int erster = -1;
    for (int takt = 0; takt < 600; ++takt) {
        // Abwechselnd drücken und loslassen ergibt in jedem zweiten Takt einen Klick;
        // dazwischen bleibt ein Klick gemerkt, bis die Waffe wieder schießen kann.
        spiel.schritt({(takt % 2 == 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
        const int n = spiel.zustand().waffe.schussNummer;
        if (n == 1 && erster < 0) erster = takt;
        if (n == 2) return takt - erster;
    }
    return -1;
}

// Takte vom Druck auf R bis das Magazin wieder voll ist.
int messeNachladen(Spiel& spiel) {
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, 60); // die Schrotflinte pumpt erst noch
    int takte = 0;
    spiel.schritt({TASTE_NACHLADEN, 0.0f, 0.0f}); // in diesem Takt beginnt das Nachladen
    while (spiel.zustand().waffe.laedtNach && takte < 2000) {
        spiel.schritt({0, 0.0f, 0.0f});
        ++takte;
    }
    return takte;
}

int messeZielen(const Bau& bau, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    int takte = 0;
    while (spiel.zustand().spieler.zielAnteil < 1.0f && takte < 2000) {
        spiel.schritt({TASTE_ZIELEN, 0.0f, 0.0f});
        ++takte;
    }
    return takte;
}

int messeSprintZuSchuss(const Bau& bau, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 90);
    int takte = 0;
    while (spiel.zustand().waffe.schussNummer == 0 && takte < 2000) {
        spiel.schritt({TASTE_VOR | TASTE_SPRINTEN | TASTE_FEUERN, 0.0f, 0.0f});
        ++takte;
    }
    return takte;
}

float messeLauftempo(const Bau& bau, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    laufe(spiel, TASTE_VOR, 120);
    return tempoFlach(spiel);
}

// Schaden eines Brusttreffers an einer Puppe (Schrot: alle Kugeln zusammen).
float messeSchaden(const Bau& bau, float entfernung, bool gepanzert, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr) {
    const auto werte = werteMit([](Werte& w) {
        w.puppe.gesundheit = 10000.0f;
        fuerMessungen(w);
    });
    const Vec3 ort{0.0f, 0.0f, entfernung};
    Spiel spiel(karteMitPuppen({{ort, PI, gepanzert}}), werte, 1, loadoutMit(klasse, bau));
    REQUIRE(nimmInDieHand(spiel, klasse));
    schiesseAuf(spiel, ort + BRUST);
    return 10000.0f - spiel.zustand().soldaten[0].gesundheit;
}

// Wie das Gewicht eines Teils die Waffe bremst.
float gewichtFaktor(float proKg, float gewicht) {
    return 1.0f + proKg * gewicht;
}

} // namespace

// ---------------------------------------------------------------------------
// Die Datei
// ---------------------------------------------------------------------------

TEST_CASE("Attachments: die Datei enthaelt 42 Teile plus Kosmetik in allen 13 Slots fuer das Sturmgewehr") {
    const Werte& werte = *grundwerte();
    // 42 Teile (inkl. 7 Movement- & Quickscope-Teile), 41 Tarnmuster, 9 Anhaenger.
    CHECK(teileFuer(werte, WaffenKlasse::Sturmgewehr).size() == 92);
    std::map<Slot, int> proSlot;
    for (const AttachmentWerte* a : teileFuer(werte, WaffenKlasse::Sturmgewehr)) ++proSlot[a->slot];
    CHECK(proSlot.size() == SLOT_ANZAHL);
    CHECK(proSlot[Slot::Optik] == 7);
    CHECK(proSlot[Slot::Muendung] == 4);
    CHECK(proSlot[Slot::Lauf] == 4);
    CHECK(proSlot[Slot::Unterlauf] == 6);
    CHECK(proSlot[Slot::Magazin] == 4);
    CHECK(proSlot[Slot::Munition] == 4);
    CHECK(proSlot[Slot::Schaft] == 4);
    CHECK(proSlot[Slot::Griff] == 3);
    CHECK(proSlot[Slot::Seitenschiene] == 3);
    CHECK(proSlot[Slot::Abzug] == 2);
    CHECK(proSlot[Slot::UmbauKit] == 1);
    CHECK(proSlot[Slot::Kosmetik] == 41);
    CHECK(proSlot[Slot::Anhaenger] == 9);
    for (const AttachmentWerte& a : werte.attachments) {
        CAPTURE(a.id);
        CAPTURE(waffenKennung(a.klasse));
        CHECK_FALSE(a.name.empty());
        CHECK_FALSE(a.beschreibung.empty());
        CHECK_FALSE(a.modell.empty()); // jedes Teil ist an der Waffe sichtbar
    }
}

TEST_CASE("Attachments: MP 38, Schrotflinte 33 und Pistole 23 Teile (plus Kosmetik)") {
    const Werte& werte = *grundwerte();
    auto ohneKosmetik = [&](WaffenKlasse k) {
        int n = 0;
        for (const AttachmentWerte* a : teileFuer(werte, k)) n += istKosmetik(a->slot) ? 0 : 1;
        return n;
    };
    CHECK(ohneKosmetik(WaffenKlasse::Sturmgewehr) == 42);
    CHECK(ohneKosmetik(WaffenKlasse::Mp) == 38);
    CHECK(ohneKosmetik(WaffenKlasse::Schrotflinte) == 33);
    CHECK(ohneKosmetik(WaffenKlasse::Pistole) == 23);
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        CHECK(teileFuer(werte, static_cast<WaffenKlasse>(i)).size() - ohneKosmetik(static_cast<WaffenKlasse>(i)) == 50);
    }
    // Die Pistole hat keinen Unterlauf-Slot; die Schrotflinte keinen Feuermodus-Umbau.
    CHECK_FALSE(hatSlot(werte, WaffenKlasse::Pistole, Slot::Unterlauf));
    CHECK(findeAttachment(werte, "feuermodus_umbau", WaffenKlasse::Schrotflinte) == nullptr);
    CHECK(findeAttachment(werte, "zf_8x", WaffenKlasse::Mp) == nullptr);
    CHECK(findeAttachment(werte, "zweibein", WaffenKlasse::Mp) == nullptr);
    CHECK(findeAttachment(werte, "granatwerfer", WaffenKlasse::Mp) == nullptr);
    // Teile, die es nur an einer Waffe gibt.
    for (const char* id : {"choke_eng", "choke_weit", "roehrenverlaengerung", "patronenhalter", "flintenlaufgeschoss",
                           "drachenatem", "flechette", "halbautomatik_umbau"}) {
        CAPTURE(id);
        CHECK(findeAttachment(werte, id, WaffenKlasse::Schrotflinte) != nullptr);
        CHECK(findeAttachment(werte, id, WaffenKlasse::Sturmgewehr) == nullptr);
    }
    for (const char* id : {"anschlagschaft", "vollautomatik_umbau", "karabiner_kit"}) {
        CAPTURE(id);
        CHECK(findeAttachment(werte, id, WaffenKlasse::Pistole) != nullptr);
        CHECK(findeAttachment(werte, id, WaffenKlasse::Sturmgewehr) == nullptr);
    }
    // Abweichungen pro Waffe (Unterabschnitte wie [magazin_erweitert.mp]) kommen an.
    CHECK(teil(werte, "magazin_erweitert", WaffenKlasse::Mp).magazin != teil(werte, "magazin_erweitert").magazin);
    CHECK(teil(werte, "magazin_erweitert", WaffenKlasse::Pistole).magazin != teil(werte, "magazin_erweitert").magazin);
    CHECK(teil(werte, "kaliber_umbau", WaffenKlasse::Mp).name != teil(werte, "kaliber_umbau").name);
    CHECK(teil(werte, "rotpunkt", WaffenKlasse::Pistole).modell == "rotpunkt_mini");
    CHECK(teil(werte, "rotpunkt").modell == "rotpunkt");
}

TEST_CASE("Attachments: jedes Teil hat mindestens einen Vorteil (Kosmetik ausgenommen)") {
    for (const AttachmentWerte& a : grundwerte()->attachments) {
        CAPTURE(a.id);
        CAPTURE(waffenKennung(a.klasse));
        if (istKosmetik(a.slot)) {
            CHECK(a.gewichtKg == 0.0f); // Kosmetik aendert nichts
            CHECK(berechneWaffe(*grundwerte(), bauMit(*grundwerte(), {a.id.c_str()}, a.klasse), a.klasse).zielzeit ==
                  grundwerte()->grundwaffe(a.klasse).zielzeit);
        } else {
            CHECK(hatVorteil(a));
        }
    }
}

TEST_CASE("Attachments: Tippfehler in der Datei werden mit verstaendlicher Meldung abgelehnt") {
    const std::string spieler = liesDatei("player.toml"), waffen = liesDatei("weapons.toml");
    const std::string gegner = liesDatei("enemies.toml"), gut = liesDatei("attachments.toml");
    std::string fehler;
    REQUIRE(ladeWerteAusText(spieler, waffen, gegner, gut, &fehler).has_value());

    auto lade = [&](const std::string& zusatz) {
        fehler.clear();
        return ladeWerteAusText(spieler, waffen, gegner, gut + zusatz, &fehler).has_value();
    };
    const std::string w = "waffen = [\"sturmgewehr\"]\n";
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\n" + w + "rueckstos_hoch = -0.1\n")); // Tippfehler im Namen
    CHECK(fehler.find("rueckstos_hoch") != std::string::npos);
    CHECK(fehler.find("[kaputt]") != std::string::npos);
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendng\"\n" + w)); // unbekannter Slot
    CHECK(fehler.find("muendng") != std::string::npos);
    CHECK_FALSE(lade("\n[kaputt]\nslot = \"muendung\"\n" + w)); // Name fehlt
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\n" + w + "schaden = 99\n")); // ausserhalb des Bereichs
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\n" + w + "optik = \"holo\"\n")); // Optik im falschen Slot
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"kosmetik\"\n" + w + "farbe = \"gruen\"\n"));
    // M4: Die Liste der Waffen fehlt, nennt eine unbekannte Waffe, oder eine Abweichung passt nicht.
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\nrueckstoss_hoch = -0.1\n"));
    CHECK(fehler.find("waffen") != std::string::npos);
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\nwaffen = [\"bazooka\"]\nrueckstoss_hoch = -0.1\n"));
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\n" + w + "rueckstoss_hoch = -0.1\n[kaputt.pistole]\nrueckstoss_hoch = -0.2\n"));
    CHECK_FALSE(lade("\n[kaputt]\nname = \"X\"\nslot = \"muendung\"\n" + w + "rueckstoss_hoch = -0.1\n[kaputt.sturmgewehr]\nrueckstos_hoch = -0.2\n"));
    CHECK(fehler.find("kaputt.sturmgewehr") != std::string::npos);
}

TEST_CASE("Attachments: ein neuer Abschnitt in der Datei ist ein neues Teil, ohne Aenderung am Programm") {
    const std::string neu = "\n[testbremse]\nname = \"Testbremse\"\nslot = \"muendung\"\nwaffen = [\"sturmgewehr\", \"pistole\"]\n"
                            "rueckstoss_hoch = -0.40\ngewicht_kg = 0.5\n[testbremse.pistole]\nrueckstoss_hoch = -0.20\n";
    std::string fehler;
    auto geladen = ladeWerteAusText(liesDatei("player.toml"), liesDatei("weapons.toml"), liesDatei("enemies.toml"),
                                    liesDatei("attachments.toml") + neu, &fehler);
    REQUIRE_MESSAGE(geladen.has_value(), fehler);
    geladen->soldat.anzahl = 0;
    const auto werte = std::make_shared<const Werte>(*geladen);
    CHECK(teileFuer(*werte, WaffenKlasse::Sturmgewehr).size() == 93);
    CHECK(teileFuer(*werte, WaffenKlasse::Sturmgewehr).back()->id == "testbremse"); // Reihenfolge wie in der Datei

    const WaffenWerte nackt = berechneWaffe(*werte, Bau{});
    const WaffenWerte mit = berechneWaffe(*werte, bauMit(*werte, {"testbremse"}));
    CHECK(mit.rueckstossHoch == doctest::Approx(nackt.rueckstossHoch * 0.6f));
    CHECK(mit.gewichtGesamt == doctest::Approx(nackt.gewichtGesamt + 0.5f));
    // An der Pistole gilt die Abweichung aus [testbremse.pistole], das Gewicht aus dem Hauptabschnitt.
    const WaffenKlasse P = WaffenKlasse::Pistole;
    const WaffenWerte pistole = berechneWaffe(*werte, bauMit(*werte, {"testbremse"}, P), P);
    CHECK(pistole.rueckstossHoch == doctest::Approx(werte->pistole.rueckstossHoch * 0.8f));
    CHECK(pistole.gewichtGesamt == doctest::Approx(werte->pistole.gewichtKg + 0.5f));
}

// ---------------------------------------------------------------------------
// Jede Zahl jedes Teils, im laufenden Spiel nachgemessen
// ---------------------------------------------------------------------------

// Misst jede Wirkung jedes Teils einer Waffe im laufenden Spiel nach. Liefert,
// wie viele Wirkungen gemessen wurden.
int pruefeAlleTeile(WaffenKlasse klasse) {
    const Werte& werte = *grundwerte();
    const WaffenWerte& basis = werte.grundwaffe(klasse);
    const GewichtWerte& gw = werte.gewicht;
    const float kugeln = static_cast<float>(basis.kugeln);

    // Messwerte der nackten Waffe.
    const Bau nackt;
    const Rueckstoss rueckNackt = messeRueckstoss(nackt, 0, 0, klasse);
    const int schuesseNackt = messeSchuesse(nackt, klasse);
    const float tempoNackt = messeLauftempo(nackt, klasse);
    const float schadenNah = messeSchaden(nackt, 3.0f, false, klasse);
    const float schadenPanzer = messeSchaden(nackt, 3.0f, true, klasse);
    REQUIRE(rueckNackt.hoch > 0.0f);
    CHECK(schadenNah == doctest::Approx(basis.schaden * kugeln * basis.koerperFaktor));
    CHECK(schadenPanzer == doctest::Approx(schadenNah * werte.puppe.panzerFaktor));
    CHECK(std::abs(messeZielen(nackt, klasse) - sekunden(basis.zielzeit)) <= 1);
    // Entfernung im Schadensabfall der nackten Waffe (für die Reichweite).
    // (Die leere Testkarte reicht nur bis 40 m.)
    const float abfallOrt = std::min(basis.reichweiteVoll + 0.6f * (basis.reichweiteMin - basis.reichweiteVoll), 36.0f);
    // Die Kugel trifft die Brust etwas vor dem Mittelpunkt der Puppe. Wie weit genau,
    // zeigt der Schadensabfall der nackten Waffe; damit rechnen die Erwartungen.
    const float anteilNackt = (1.0f - messeSchaden(nackt, abfallOrt, false, klasse) / schadenNah) /
                              (1.0f - basis.schadenMinFaktor);
    const float trefferEntfernung = basis.reichweiteVoll + anteilNackt * (basis.reichweiteMin - basis.reichweiteVoll);
    REQUIRE(anteilNackt > 0.05f);
    REQUIRE(anteilNackt < 0.95f);

    int geprueft = 0;
    for (const AttachmentWerte* teil : teileFuer(werte, klasse)) {
        const AttachmentWerte& a = *teil;
        CAPTURE(a.id);
        const Bau bau = bauMit(werte, {a.id.c_str()}, klasse);
        const WaffenWerte w = berechneWaffe(werte, bau, klasse);
        // Teile, die Kugeln zusammenfassen (Flintenlaufgeschoss), verteilen den Schaden neu.
        const float kugelFaktor = a.kugeln > 0 ? kugeln / static_cast<float>(a.kugeln) : 1.0f;
        CHECK(w.gewichtGesamt == doctest::Approx(basis.gewichtKg + a.gewichtKg));

        if (a.rueckstossHoch != 0.0f || a.rueckstossSeite != 0.0f) {
            const Rueckstoss r = messeRueckstoss(bau, 0, 0, klasse);
            CHECK(r.hoch == doctest::Approx(rueckNackt.hoch * (1.0f + a.rueckstossHoch)).epsilon(0.01));
            // Bei Waffen mit einem Schuss pro Klick hängt das seitliche Muster davon ab, wie
            // schnell die Schüsse folgen; ändert das Teil die Feuerrate, zählt nur der Wert.
            if (basis.automatisch || a.feuerrate == 0.0f) {
                CHECK(r.seite == doctest::Approx(rueckNackt.seite * (1.0f + a.rueckstossSeite)).epsilon(0.01).scale(0.01));
            } else {
                CHECK(w.rueckstossSeite == doctest::Approx(basis.rueckstossSeite * (1.0f + a.rueckstossSeite)));
            }
            ++geprueft;
        }
        // Die Feuerrate einer Pistole hängt vom Klicken ab; ihr Vollautomatik-Umbau wird eigens geprüft.
        if (a.feuerrate != 0.0f && basis.automatisch) {
            const float erwartet = static_cast<float>(schuesseNackt) * (1.0f + a.feuerrate);
            CHECK(std::fabs(static_cast<float>(messeSchuesse(bau, klasse)) - erwartet) <= 1.01f);
            ++geprueft;
        } else if (a.feuerrate != 0.0f) {
            // Ein Schuss pro Klick: Der Abstand zweier Schüsse ist mindestens 60 / Feuerrate.
            const float abstand = 60.0f / (basis.feuerrate * (1.0f + a.feuerrate));
            const int takte = messeSchussAbstand(bau, klasse);
            CHECK(takte >= sekunden(abstand) - 1);
            CHECK(takte <= sekunden(abstand) + 2);
            CHECK(w.feuerrate == doctest::Approx(basis.feuerrate * (1.0f + a.feuerrate)));
            ++geprueft;
        }
        if (a.magazin != 0.0f) {
            Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
            REQUIRE(nimmInDieHand(spiel, klasse));
            CHECK(spiel.zustand().waffe.munition ==
                  static_cast<int>(std::lround(static_cast<float>(basis.magazin) * (1.0f + a.magazin))));
            CHECK(spiel.zustand().waffe.magazin == spiel.zustand().waffe.munition);
            ++geprueft;
        }
        if (a.nachladezeit != 0.0f) {
            Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
            REQUIRE(nimmInDieHand(spiel, klasse));
            // Schrotflinte: eine Patrone nachladen (es wurde ein Schuss abgegeben).
            const int erwartet = sekunden(basis.nachladezeit * (1.0f + a.nachladezeit));
            CHECK(std::abs(messeNachladen(spiel) - erwartet) <= 1);
            ++geprueft;
        }
        if (a.zielzeit != 0.0f || a.gewichtKg != 0.0f) {
            const float zeit = basis.zielzeit * (1.0f + a.zielzeit) * gewichtFaktor(gw.zielzeitProKg, a.gewichtKg);
            CHECK(w.zielzeit == doctest::Approx(zeit));
            CHECK(std::abs(messeZielen(bau, klasse) - sekunden(zeit)) <= 1);
            ++geprueft;
        }
        if (a.sprintZuSchuss != 0.0f || a.gewichtKg != 0.0f) {
            const float zeit =
                basis.sprintZuSchuss * (1.0f + a.sprintZuSchuss) * gewichtFaktor(gw.sprintZuSchussProKg, a.gewichtKg);
            CHECK(w.sprintZuSchuss == doctest::Approx(zeit));
            const int takte = messeSprintZuSchuss(bau, klasse);
            CHECK(takte >= sekunden(zeit));
            CHECK(takte <= sekunden(zeit) + 2);
            ++geprueft;
        }
        if (a.laufTempo != 0.0f || a.gewichtKg != 0.0f) {
            const float erwartet = tempoNackt * (1.0f + a.laufTempo) * (1.0f - gw.laufTempoProKg * a.gewichtKg);
            CHECK(messeLauftempo(bau, klasse) == doctest::Approx(erwartet).epsilon(0.005));
            ++geprueft;
        }
        if (a.streuungHuefte != 0.0f || a.streuungZiel != 0.0f) {
            Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
            REQUIRE(nimmInDieHand(spiel, klasse));
            laufe(spiel, 0, 5);
            CHECK(spiel.zustand().waffe.streuungGrad == doctest::Approx(basis.streuungHuefte * (1.0f + a.streuungHuefte)));
            laufe(spiel, TASTE_ZIELEN, sekunden(w.zielzeit) + 3);
            CHECK(spiel.zustand().waffe.streuungGrad == doctest::Approx(basis.streuungZiel * (1.0f + a.streuungZiel)));
            ++geprueft;
        }
        if (a.schaden != 0.0f || a.schadenUngepanzert != 0.0f || a.schadenGepanzert != 0.0f) {
            // Brandmunition: Im Takt des Treffers brennt das Ziel schon einen Takt lang.
            const float brand = a.brandDauer > 0.0f ? a.brandSchadenProSekunde * DT : 0.0f;
            const float faktor = (1.0f + a.schaden) * kugelFaktor;
            CHECK(messeSchaden(bau, 3.0f, false, klasse) ==
                  doctest::Approx(schadenNah * faktor / kugelFaktor * (1.0f + a.schadenUngepanzert) + brand).epsilon(0.001));
            CHECK(messeSchaden(bau, 3.0f, true, klasse) ==
                  doctest::Approx(schadenPanzer * faktor / kugelFaktor * (1.0f + a.schadenGepanzert) + brand).epsilon(0.001));
            ++geprueft;
        }
        if (a.reichweite != 0.0f) {
            const float voll = basis.reichweiteVoll * (1.0f + a.reichweite), min = basis.reichweiteMin * (1.0f + a.reichweite);
            const float anteil = std::clamp((trefferEntfernung - voll) / (min - voll), 0.0f, 1.0f);
            const float erwartet = schadenNah * (1.0f + a.schaden) * mische(1.0f, basis.schadenMinFaktor, anteil);
            const float brand = a.brandDauer > 0.0f ? a.brandSchadenProSekunde * DT : 0.0f;
            CHECK(messeSchaden(bau, abfallOrt, false, klasse) == doctest::Approx(erwartet + brand).epsilon(0.002));
            CHECK((messeSchaden(bau, abfallOrt, false, klasse) > messeSchaden(nackt, abfallOrt, false, klasse)) ==
                  (a.reichweite > 0.0f));
            ++geprueft;
        }
        if (a.lautstaerke != 0.0f) {
            CHECK(w.lautstaerke == doctest::Approx(basis.lautstaerke * (1.0f + a.lautstaerke)));
            ++geprueft;
        }
        if (a.durchschlag > 0.0f) {
            CHECK(w.durchschlag == doctest::Approx(basis.durchschlag + a.durchschlag));
            ++geprueft;
        }
        if (a.zoom > 0.0f) {
            CHECK(w.zoom == a.zoom);
            CHECK(w.zielSichtfeld == doctest::Approx(1.0f / a.zoom)); // das Bild wird beim Zielen enger
            CHECK(w.zielEmpfindlichkeit < basis.zielEmpfindlichkeit);  // und die Maus langsamer
            ++geprueft;
        }
        if (a.ziehen != 0.0f) {
            CHECK(w.ziehen == doctest::Approx(basis.ziehen * (1.0f + a.ziehen)));
            ++geprueft;
        }
        if (a.schrotStreuung != 0.0f) {
            CHECK(w.schrotStreuung == doctest::Approx(basis.schrotStreuung * (1.0f + a.schrotStreuung)));
            ++geprueft;
        }
    }
    return geprueft;
}

TEST_CASE("Attachments: jede Wirkung jedes Teils kommt im Spiel genau so an, wie sie in der Datei steht (Sturmgewehr)") {
    CHECK(pruefeAlleTeile(WaffenKlasse::Sturmgewehr) >= 60); // es wurde wirklich gemessen
}

TEST_CASE("Attachments: jede Wirkung jedes Teils kommt im Spiel genau so an (MP)") {
    CHECK(pruefeAlleTeile(WaffenKlasse::Mp) >= 45);
}

TEST_CASE("Attachments: jede Wirkung jedes Teils kommt im Spiel genau so an (Schrotflinte)") {
    CHECK(pruefeAlleTeile(WaffenKlasse::Schrotflinte) >= 35);
}

TEST_CASE("Attachments: jede Wirkung jedes Teils kommt im Spiel genau so an (Pistole)") {
    CHECK(pruefeAlleTeile(WaffenKlasse::Pistole) >= 25);
}

TEST_CASE("Attachments: Muendungsbremse senkt den Rueckstoss nach oben um den Wert aus der Datei (15 %)") {
    const Werte& werte = *grundwerte();
    const AttachmentWerte& bremse = teil(werte, "muendungsbremse");
    REQUIRE(bremse.rueckstossHoch < 0.0f);
    const Rueckstoss ohne = messeRueckstoss(Bau{});
    const Rueckstoss mit = messeRueckstoss(bauMit(werte, {"muendungsbremse"}));
    CHECK(mit.hoch == doctest::Approx(ohne.hoch * (1.0f + bremse.rueckstossHoch)).epsilon(0.01));
    CHECK(mit.hoch < ohne.hoch);
    CHECK(mit.seite == doctest::Approx(ohne.seite).epsilon(0.01)); // seitlich aendert sie nichts

    // Der Kompensator wirkt umgekehrt: seitlich weniger, nach oben gleich.
    const Rueckstoss komp = messeRueckstoss(bauMit(werte, {"kompensator"}));
    CHECK(std::fabs(komp.seite) < std::fabs(ohne.seite));
    CHECK(komp.hoch == doctest::Approx(ohne.hoch).epsilon(0.01));
}

// ---------------------------------------------------------------------------
// Gewicht und Vollausbau
// ---------------------------------------------------------------------------

TEST_CASE("Gewicht: alle Slots gleichzeitig belegt, die Waffe wird schwer und dadurch langsamer") {
    const Werte& werte = *grundwerte();
    const Bau voll = bauMit(werte, {"zf_4x", "schalldaempfer", "lauf_schwer", "granatwerfer", "magazin_trommel",
                                    "panzerbrechend", "schaft_schwer", "griff_ergonomisch", "laser",
                                    "feuermodus_umbau", "kaliber_umbau", "tarn_oliv", "anhaenger"});
    CHECK(voll.anzahl() == SLOT_ANZAHL);
    const WaffenWerte nackt = berechneWaffe(werte, Bau{});
    const WaffenWerte w = berechneWaffe(werte, voll);

    float gewicht = werte.sturmgewehr.gewichtKg;
    for (const AttachmentWerte* a : teileVon(werte, voll)) gewicht += a->gewichtKg;
    CHECK(w.gewichtGesamt == doctest::Approx(gewicht));
    CHECK(w.gewichtGesamt > nackt.gewichtGesamt + 3.0f);

    // Der Preis fuers Vollpacken: langsamer zielen, langsamer schussbereit, langsamer laufen.
    CHECK(messeZielen(voll) > messeZielen(Bau{}));
    CHECK(messeSprintZuSchuss(voll) > messeSprintZuSchuss(Bau{}));
    CHECK(messeLauftempo(voll) < messeLauftempo(Bau{}) - 0.1f);

    // Nur das Gewicht allein (zwei Teile ohne eigene Zielzeit-Aenderung):
    const Bau schwer = bauMit(werte, {"lauf_schwer", "magazin_trommel"});
    const float mehr = teil(werte, "lauf_schwer").gewichtKg + teil(werte, "magazin_trommel").gewichtKg;
    CHECK(berechneWaffe(werte, schwer).zielzeit ==
          doctest::Approx(nackt.zielzeit * (1.0f + werte.gewicht.zielzeitProKg * mehr)));

    // Ein leichteres Teil macht entsprechend schneller.
    CHECK(teil(werte, "schaft_ohne").gewichtKg < 0.0f);
    CHECK(messeLauftempo(bauMit(werte, {"schaft_ohne"})) > messeLauftempo(Bau{}));
}

TEST_CASE("Movement & Quick-Scoping: Tempo im Visier, Rutsch-Schub und Sniper-Quickscope-Bau wirken messbar") {
    const Werte& werte = *grundwerte();

    // 1. Tempo im Visier (ADS-Strafe): Sturm-Skelettschaft + Skelett-Handstopp machen beim Zielen deutlich schneller.
    auto messeZielLauftempo = [&](const Bau& bau, WaffenKlasse klasse) {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(klasse, bau));
        REQUIRE(nimmInDieHand(spiel, klasse));
        laufe(spiel, TASTE_ZIELEN | TASTE_RECHTS, 120);
        return tempoFlach(spiel);
    };
    const Bau strafeBau = bauMit(werte, {"schaft_sturm", "handstopp"});
    const float adsNackt = messeZielLauftempo(Bau{}, WaffenKlasse::Sturmgewehr);
    const float adsBau = messeZielLauftempo(strafeBau, WaffenKlasse::Sturmgewehr);
    CHECK(adsBau > adsNackt * 1.30f);

    // 2. Rutsch-Tempo: Sturm-Skelettschaft + Skelett-Handstopp starten schneller ins Rutschen und gleiten weiter.
    auto messeRutschen = [&](const Bau& bau, float* maxTempo) {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, loadoutMit(WaffenKlasse::Sturmgewehr, bau));
        laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 90);
        const Vec3 start = spiel.zustand().spieler.ort;
        *maxTempo = 0.0f;
        for (int t = 0; t < 120; ++t) {
            spiel.schritt({TASTE_VOR | TASTE_DUCKEN, 0.0f, 0.0f});
            *maxTempo = std::max(*maxTempo, tempoFlach(spiel));
            if (t > 5 && !spiel.zustand().spieler.rutscht) break;
        }
        return std::hypot(spiel.zustand().spieler.ort.x - start.x, spiel.zustand().spieler.ort.z - start.z);
    };
    float maxNackt = 0.0f, maxMove = 0.0f;
    const float streckeNackt = messeRutschen(Bau{}, &maxNackt);
    const float streckeMove = messeRutschen(strafeBau, &maxMove);
    CHECK(maxMove > maxNackt * 1.20f);
    CHECK(streckeMove > streckeNackt * 1.30f);

    // 3. Sniper Quick-Scoping: voller Quickscope-Bau auf der L115A3 senkt Zielzeit und Sprint-zu-Schuss drastisch.
    const Bau qsBau = bauMit(werte,
                             {"schnellziel_visier", "lauf_carbon", "handstopp", "magazin_kompakt", "schaft_sturm",
                              "schnellziel_griff", "taktik_laser"},
                             WaffenKlasse::Scharfschuetze);
    const WaffenWerte snNackt = berechneWaffe(werte, Bau{}, WaffenKlasse::Scharfschuetze);
    const WaffenWerte snQs = berechneWaffe(werte, qsBau, WaffenKlasse::Scharfschuetze);
    CHECK(snQs.zoom == doctest::Approx(5.0f));
    CHECK(snQs.laser);
    CHECK(snQs.zielzeit < 0.14f);
    CHECK(snQs.zielzeit < 0.35f * snNackt.zielzeit);
    CHECK(snQs.sprintZuSchuss < 0.14f);
    CHECK(messeZielen(qsBau, WaffenKlasse::Scharfschuetze) < messeZielen(Bau{}, WaffenKlasse::Scharfschuetze) / 2);
    CHECK(messeSprintZuSchuss(qsBau, WaffenKlasse::Scharfschuetze) <
          messeSprintZuSchuss(Bau{}, WaffenKlasse::Scharfschuetze) / 2);

    // 4. Taktik-Laser: senkt Zielzeit, Sprint-zu-Schuss und Wackeln auf der L115A3.
    const WaffenWerte snLaser = berechneWaffe(werte, bauMit(werte, {"taktik_laser"}, WaffenKlasse::Scharfschuetze),
                                              WaffenKlasse::Scharfschuetze);
    CHECK(snLaser.laser);
    CHECK(snLaser.zielzeit < snNackt.zielzeit);
    CHECK(snLaser.sprintZuSchuss < snNackt.sprintZuSchuss);
    CHECK(snLaser.wackeln < snNackt.wackeln);
}

TEST_CASE("Werkbank: die Werte-Balken aendern sich mit jedem Teil, das etwas bewirkt") {
    const Werte& werte = *grundwerte();
    for (int w = 0; w < WAFFEN_ANZAHL; ++w) {
    const WaffenKlasse klasse = static_cast<WaffenKlasse>(w);
    // (Als std::string, damit im Protokoll der Name steht und nicht nur „1“.)
    const std::string waffe = waffenKennung(klasse);
    CAPTURE(waffe);
    const std::vector<Kennzahl> nackt = kennzahlen(berechneWaffe(werte, Bau{}, klasse));
    REQUIRE(nackt.size() >= 14);
    bool hatGewicht = false;
    for (const Kennzahl& k : nackt) {
        const std::string balken = k.name;
        CAPTURE(balken);
        CHECK(k.min < k.max);
        CHECK(k.wert >= k.min);
        CHECK(k.wert <= k.max);
        hatGewicht = hatGewicht || std::string(k.name) == "Gewicht";
    }
    CHECK(hatGewicht);

    for (const AttachmentWerte* teil : teileFuer(werte, klasse)) {
        const AttachmentWerte& a = *teil;
        CAPTURE(a.id);
        const std::vector<Kennzahl> mit = kennzahlen(berechneWaffe(werte, bauMit(werte, {a.id.c_str()}, klasse), klasse));
        REQUIRE(mit.size() == nackt.size());
        int geaendert = 0;
        for (std::size_t i = 0; i < mit.size(); ++i) geaendert += mit[i].wert != nackt[i].wert ? 1 : 0;
        // Kein einzelnes Teil schiebt einen Wert über das Ende seines Balkens hinaus.
        for (const Kennzahl& kz : mit) {
            const std::string balken = kz.name;
            CAPTURE(balken);
            CAPTURE(kz.min);
            CAPTURE(kz.max);
            CHECK(kz.wert >= kz.min);
            CHECK(kz.wert <= kz.max);
        }
        // Teile, die nur Verhalten aendern (z. B. Laser-Strahl, Feuermodi) oder nur Aussehen,
        // bewegen keinen Balken; alle anderen muessen mindestens einen bewegen.
        const bool nurVerhalten = istKosmetik(a.slot) || a.id == "feuermodus_umbau" || a.id == "patronenhalter";
        if (!nurVerhalten) CHECK(geaendert >= 1);
    }

    // Die Bereiche der Balken reichen auch fuer den schwersten und den leichtesten Bau.
    Bau schwerster, leichtester;
    for (const AttachmentWerte* teil : teileFuer(werte, klasse)) {
        const AttachmentWerte& a = *teil;
        const AttachmentWerte* bisher = findeAttachment(werte, schwerster.in(a.slot), klasse);
        if (!bisher || a.gewichtKg > bisher->gewichtKg) schwerster.in(a.slot) = a.id;
        const AttachmentWerte* leicht = findeAttachment(werte, leichtester.in(a.slot), klasse);
        if (a.gewichtKg < 0.0f && (!leicht || a.gewichtKg < leicht->gewichtKg)) leichtester.in(a.slot) = a.id;
    }
    for (const Bau& bau : {schwerster, leichtester}) {
        for (const Kennzahl& kz : kennzahlen(berechneWaffe(werte, bau, klasse))) {
            const std::string balken = kz.name;
            CAPTURE(balken);
            CAPTURE(kz.wert);
            CAPTURE(kz.max);
            CHECK(kz.wert >= kz.min);
            CHECK(kz.wert <= kz.max);
        }
    }
    }
}

TEST_CASE("Werkbank: jedes Teil bewegt einen Uebersichts-Balken oder steht unter Ausserdem") {
    const Werte& werte = *grundwerte();
    for (int w = 0; w < WAFFEN_ANZAHL; ++w) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(w);
        const std::string waffe = waffenKennung(klasse);
        CAPTURE(waffe);
        const WaffenWerte nackt = berechneWaffe(werte, Bau{}, klasse);
        const auto nacktBalken = kernBalken(nackt);
        // Kein Balken steht am Anschlag: Nach oben und unten bleibt Platz fuer Aenderungen.
        for (const KernBalken& b : nacktBalken) {
            CAPTURE(static_cast<int>(b.art));
            CHECK(b.anteil > 0.03f);
            CHECK(b.anteil < 0.97f);
        }
        CHECK(weitereAenderungen(nackt, nackt).empty());

        for (const AttachmentWerte* teil : teileFuer(werte, klasse)) {
            const AttachmentWerte& a = *teil;
            if (istKosmetik(a.slot)) continue;
            CAPTURE(a.id);
            const WaffenWerte mit = berechneWaffe(werte, bauMit(werte, {a.id.c_str()}, klasse), klasse);
            const auto mitBalken = kernBalken(mit);
            int bewegt = 0;
            for (int i = 0; i < KERNBALKEN_ANZAHL; ++i) {
                const std::size_t k = static_cast<std::size_t>(i);
                CHECK(mitBalken[k].anteil > 0.0f);
                CHECK(mitBalken[k].anteil < 1.0f);
                // Dieselbe Schwelle wie die Anzeige: Nur was die Werkbank farbig zeigt, zählt als bewegt.
                if (std::fabs(mitBalken[k].zahl - nacktBalken[k].zahl) >= KERNBALKEN_SCHWELLE) {
                    ++bewegt;
                    // Balken und Zahl laufen immer in dieselbe Richtung.
                    CHECK((mitBalken[k].anteil > nacktBalken[k].anteil) == (mitBalken[k].zahl > nacktBalken[k].zahl));
                }
            }
            CHECK(bewegt + static_cast<int>(weitereAenderungen(nackt, mit).size()) >= 1);
        }
    }

    // Der Schalldaempfer am M4A1: weniger Reichweite im Balken, die leisere Waffe steht gruen unter „Ausserdem“.
    const WaffenWerte m4 = berechneWaffe(werte, Bau{}, WaffenKlasse::Sturmgewehr);
    const WaffenWerte leise = berechneWaffe(werte, bauMit(werte, {"schalldaempfer"}), WaffenKlasse::Sturmgewehr);
    const std::size_t reichweite = static_cast<std::size_t>(KernBalkenArt::Reichweite);
    CHECK(kernBalken(leise)[reichweite].zahl < kernBalken(m4)[reichweite].zahl);
    bool leiser = false;
    for (const WeitereAenderung& ae : weitereAenderungen(m4, leise)) {
        if (std::string(ae.kennung) == "lautstaerke") leiser = ae.wertung > 0 && ae.nachher < ae.vorher;
    }
    CHECK(leiser);
    // Umgekehrt (Teil abbauen) dreht sich die Wertung um.
    for (const WeitereAenderung& ae : weitereAenderungen(leise, m4)) {
        if (std::string(ae.kennung) == "lautstaerke") CHECK(ae.wertung < 0);
    }
}

// ---------------------------------------------------------------------------
// Teile, die das Verhalten aendern
// ---------------------------------------------------------------------------

TEST_CASE("Schalldaempfer: gedaempfter Schuss, kein Muendungsfeuer; Unterschall: keine Leuchtspur") {
    const Werte& werte = *grundwerte();
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1);
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        CHECK(zaehle(spiel, EreignisArt::Schuss) == 1);
        CHECK(zaehle(spiel, EreignisArt::SchussGedaempft) == 0);
        CHECK(spiel.zustand().waffe.muendungsfeuerStaerke == doctest::Approx(1.0f));
        CHECK(spiel.zustand().spuren.size() == 1);
    }
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, bauMit(werte, {"schalldaempfer"}));
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        CHECK(zaehle(spiel, EreignisArt::Schuss) == 0);
        CHECK(zaehle(spiel, EreignisArt::SchussGedaempft) == 1); // eigener, gedaempfter Klang
        CHECK(spiel.zustand().waffe.muendungsfeuerStaerke == doctest::Approx(0.0f));
        CHECK(spiel.waffe().lautstaerke < 0.5f * werte.sturmgewehr.lautstaerke);
    }
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, bauMit(werte, {"feuerdaempfer"}));
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        CHECK(spiel.zustand().waffe.muendungsfeuerStaerke < 0.2f);
        CHECK(zaehle(spiel, EreignisArt::Schuss) == 1);
    }
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, bauMit(werte, {"unterschall"}));
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        CHECK(spiel.zustand().spuren.empty());
        CHECK(spiel.zustand().waffe.schussNummer == 1);
    }
}

TEST_CASE("Zweibein: geduckt im Visier fast kein Rueckstoss, im Stehen ohne Auflage kein Vorteil") {
    const Werte& werte = *grundwerte();
    const AttachmentWerte& zweibein = teil(werte, "zweibein");
    REQUIRE(zweibein.zweibeinRueckstoss < -0.5f);
    const Bau bau = bauMit(werte, {"zweibein"});
    const int vorlauf = sekunden(berechneWaffe(werte, bau).zielzeit) + 20;

    const Rueckstoss stehend = messeRueckstoss(bau, TASTE_ZIELEN, vorlauf);
    const Rueckstoss stehendOhne = messeRueckstoss(Bau{}, TASTE_ZIELEN, vorlauf);
    CHECK(stehend.hoch == doctest::Approx(stehendOhne.hoch).epsilon(0.01)); // nicht aufgelegt

    const Rueckstoss geduckt = messeRueckstoss(bau, TASTE_ZIELEN | TASTE_DUCKEN, vorlauf);
    const Rueckstoss geducktOhne = messeRueckstoss(Bau{}, TASTE_ZIELEN | TASTE_DUCKEN, vorlauf);
    CHECK(geduckt.hoch == doctest::Approx(geducktOhne.hoch * (1.0f + zweibein.zweibeinRueckstoss)).epsilon(0.01));
    CHECK(geduckt.hoch < 0.25f * stehend.hoch);

    // Der Zustand zeigt es an (die Darstellung klappt die Beine aus), und es gibt ein Ereignis dazu.
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, bau);
    int ausgeklappt = 0;
    for (int t = 0; t < vorlauf; ++t) {
        spiel.schritt({TASTE_ZIELEN | TASTE_DUCKEN, 0.0f, 0.0f});
        ausgeklappt += zaehle(spiel, EreignisArt::ZweibeinAuf);
    }
    CHECK(spiel.zustand().waffe.zweibeinAufgelegt);
    CHECK(spiel.zustand().waffe.zweibeinAnteil == doctest::Approx(1.0f));
    CHECK(ausgeklappt == 1);
    laufe(spiel, 0, 30); // aufstehen und Visier verlassen
    CHECK_FALSE(spiel.zustand().waffe.zweibeinAufgelegt);
    CHECK(spiel.zustand().waffe.zweibeinAnteil == doctest::Approx(0.0f));

    // Ohne Zweibein nie.
    Spiel ohne(baueLeereKarte(), grundwerte(), 1);
    laufe(ohne, TASTE_ZIELEN | TASTE_DUCKEN, vorlauf);
    CHECK_FALSE(ohne.zustand().waffe.zweibeinAufgelegt);
}

TEST_CASE("Zweibein: im Stehen aufgelegt, wenn man beim Zielen vor einer Kante steht (Auflage im Schiessstand)") {
    const Werte& werte = *grundwerte();
    const Bau bau = bauMit(werte, {"zweibein"});
    Spiel spiel(baueSchiessstand(), grundwerte(), 1, bau);

    const float gier = schiessstand::SCHUSSRICHTUNG_GIER; // Blick die Bahnen entlang (nach -Z)

    // Am Start steht man frei: nicht aufgelegt.
    laufe(spiel, TASTE_ZIELEN, 60, gier);
    CHECK_FALSE(spiel.zustand().waffe.zweibeinAufgelegt);

    // Vor die Auflage stellen und bis an sie heranlaufen, dann zielen.
    spiel.versetzeSpieler({schiessstand::AUFLAGE.x, 0.0f, schiessstand::AUFLAGE.z + 2.0f}, gier);
    laufe(spiel, TASTE_VOR, 90, gier);
    CHECK(spiel.zustand().spieler.ort.z < schiessstand::AUFLAGE.z + 1.0f); // er ist herangelaufen ...
    CHECK(spiel.zustand().spieler.ort.z > schiessstand::AUFLAGE.z);        // ... und steht davor
    laufe(spiel, TASTE_ZIELEN, 60, gier);
    CHECK(spiel.zustand().spieler.duckAnteil == doctest::Approx(0.0f)); // er steht
    CHECK(spiel.zustand().waffe.zweibeinAufgelegt);

    // Laeuft man los, ist die Waffe nicht mehr aufgelegt.
    laufe(spiel, TASTE_ZIELEN | TASTE_ZURUECK, 40, gier);
    CHECK_FALSE(spiel.zustand().waffe.zweibeinAufgelegt);
}

TEST_CASE("Feuermodus-Umbau: Taste V schaltet Vollautomatik, 3er-Feuerstoss und Einzelfeuer") {
    const Werte& werte = *grundwerte();
    const AttachmentWerte& umbau = teil(werte, "feuermodus_umbau");
    const Bau bau = bauMit(werte, {"feuermodus_umbau"});

    // Ohne den Umbau bewirkt V nichts.
    {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1);
        spiel.schritt({TASTE_FEUERMODUS, 0.0f, 0.0f});
        CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_AUTO);
        CHECK(zaehle(spiel, EreignisArt::FeuermodusWechsel) == 0);
    }

    Spiel spiel(baueLeereKarte(), grundwerte(), 1, bau);
    CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_AUTO);

    // --- 3er-Feuerstoss: ein kurzer Klick ergibt genau drei Schuesse ---
    spiel.schritt({TASTE_FEUERMODUS, 0.0f, 0.0f});
    CHECK(zaehle(spiel, EreignisArt::FeuermodusWechsel) == 1);
    CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_FEUERSTOSS);
    spiel.schritt({0, 0.0f, 0.0f});
    std::vector<double> zeiten;
    for (int t = 0; t < 60; ++t) {
        spiel.schritt({t == 0 ? static_cast<std::uint32_t>(TASTE_FEUERN) : 0u, 0.0f, 0.0f});
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::Schuss) zeiten.push_back(t * TAKT_DAUER + e.verzoegerung);
        }
    }
    REQUIRE(zeiten.size() == 3);
    // Im Feuerstoss feuert die Waffe schneller als im Dauerfeuer.
    const double abstand = 60.0 / (werte.sturmgewehr.feuerrate * (1.0f + umbau.feuerstossFeuerrate));
    CHECK(zeiten[1] - zeiten[0] == doctest::Approx(abstand).epsilon(0.001));
    CHECK(zeiten[2] - zeiten[1] == doctest::Approx(abstand).epsilon(0.001));
    CHECK(umbau.feuerstossFeuerrate > 0.0f);
    // Taste halten ergibt trotzdem nur einen Feuerstoss.
    int vorher = spiel.zustand().waffe.schussNummer;
    laufe(spiel, TASTE_FEUERN, 60);
    CHECK(spiel.zustand().waffe.schussNummer == vorher + 3);
    laufe(spiel, 0, 5);

    // --- Einzelfeuer: ein Schuss pro Klick, auch wenn man die Taste haelt ---
    spiel.schritt({TASTE_FEUERMODUS, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_EINZEL);
    spiel.schritt({0, 0.0f, 0.0f});
    vorher = spiel.zustand().waffe.schussNummer;
    laufe(spiel, TASTE_FEUERN, 60);
    CHECK(spiel.zustand().waffe.schussNummer == vorher + 1);
    laufe(spiel, 0, 5);
    laufe(spiel, TASTE_FEUERN, 2);
    laufe(spiel, 0, 20);
    CHECK(spiel.zustand().waffe.schussNummer == vorher + 2);

    // --- zurueck zur Vollautomatik ---
    spiel.schritt({TASTE_FEUERMODUS, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.feuermodus == FEUERMODUS_AUTO);
    spiel.schritt({0, 0.0f, 0.0f});
    vorher = spiel.zustand().waffe.schussNummer;
    laufe(spiel, TASTE_FEUERN, 60);
    CHECK(spiel.zustand().waffe.schussNummer > vorher + 8);
}

TEST_CASE("Magazine: erweitert 45, Trommel 75, Kaliber-Umbau 20 Schuss; Doppelmagazin laedt jedes zweite Mal schnell") {
    const Werte& werte = *grundwerte();
    REQUIRE(werte.sturmgewehr.magazin == 30);
    auto magazin = [&](std::initializer_list<const char*> ids) {
        Spiel spiel(baueLeereKarte(), grundwerte(), 1, bauMit(werte, ids));
        return spiel.zustand().waffe.munition;
    };
    CHECK(magazin({"magazin_erweitert"}) == 45);
    CHECK(magazin({"magazin_trommel"}) == 75);
    CHECK(magazin({"kaliber_umbau"}) == 20);
    CHECK(magazin({"kaliber_umbau", "magazin_erweitert"}) == 30);

    // Doppelmagazin: 1. Nachladen schnell (das zweite Magazin steckt daneben), 2. normal, 3. wieder schnell.
    const AttachmentWerte& doppel = teil(werte, "doppelmagazin");
    REQUIRE(doppel.schnellesNachladen < -0.3f);
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, bauMit(werte, {"doppelmagazin"}));
    const float normal = spiel.waffe().nachladezeit;
    const int schnell = sekunden(normal * (1.0f + doppel.schnellesNachladen));
    CHECK(std::abs(messeNachladen(spiel) - schnell) <= 1);
    CHECK(std::abs(messeNachladen(spiel) - sekunden(normal)) <= 1);
    CHECK(std::abs(messeNachladen(spiel) - schnell) <= 1);
    CHECK(schnell < sekunden(normal) / 2 + 3);

    // Ohne Doppelmagazin dauert jedes Nachladen gleich lang.
    Spiel ohne(baueLeereKarte(), grundwerte(), 1);
    const int erstes = messeNachladen(ohne);
    CHECK(messeNachladen(ohne) == erstes);
}

TEST_CASE("Munition: Hohlspitz gegen Ungepanzerte, panzerbrechend gegen Panzerung") {
    const Werte& werte = *grundwerte();
    const float normalFrei = messeSchaden(Bau{}, 10.0f, false);
    const float normalPanzer = messeSchaden(Bau{}, 10.0f, true);
    CHECK(normalPanzer < normalFrei); // Panzerung schuetzt

    const Bau hohl = bauMit(werte, {"hohlspitz"});
    CHECK(messeSchaden(hohl, 10.0f, false) > normalFrei);
    CHECK(messeSchaden(hohl, 10.0f, true) < normalPanzer);

    const Bau ap = bauMit(werte, {"panzerbrechend"});
    CHECK(messeSchaden(ap, 10.0f, true) == doctest::Approx(normalFrei)); // voller Schaden trotz Panzerung
    CHECK(messeSchaden(ap, 10.0f, true) > 1.5f * normalPanzer);
    CHECK(messeSchaden(ap, 10.0f, false) < normalFrei);

    // Panzerung schuetzt Kopf und Koerper, nicht Arme und Beine.
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    const Vec3 ort{0.0f, 0.0f, 10.0f};
    auto treffer = [&](Vec3 stelle, bool gepanzert) {
        Spiel spiel(karteMitPuppen({{ort, PI, gepanzert}}), zaeh, 1);
        schiesseAuf(spiel, ort + stelle);
        return 10000.0f - spiel.zustand().soldaten[0].gesundheit;
    };
    CHECK(treffer(KOPF, true) == doctest::Approx(treffer(KOPF, false) * werte.puppe.panzerFaktor));
    CHECK(treffer({0.095f, 0.65f, 0.0f}, true) == doctest::Approx(treffer({0.095f, 0.65f, 0.0f}, false)));
}

TEST_CASE("Brandmunition: das Ziel brennt nach und verliert genau Schaden pro Sekunde mal Dauer") {
    const Werte& werte = *grundwerte();
    const AttachmentWerte& brand = teil(werte, "brandmunition");
    REQUIRE(brand.brandDauer > 0.0f);
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    const Vec3 ort{0.0f, 0.0f, 10.0f};
    Spiel spiel(karteMitPuppen({{ort, PI, false}}), zaeh, 1, bauMit(werte, {"brandmunition"}));
    schiesseAuf(spiel, ort + BRUST);
    CHECK(spiel.zustand().soldaten[0].brennt > 0.0f);
    const float direkt = werte.sturmgewehr.schaden * (1.0f + brand.schaden) * werte.sturmgewehr.koerperFaktor;

    laufe(spiel, 0, sekunden(0.5f * brand.brandDauer));
    const float halb = 10000.0f - spiel.zustand().soldaten[0].gesundheit;
    CHECK(halb > direkt + 0.4f * brand.brandSchadenProSekunde * brand.brandDauer);
    CHECK(spiel.zustand().soldaten[0].brennt > 0.0f);

    laufe(spiel, 0, sekunden(brand.brandDauer));
    const float gesamt = 10000.0f - spiel.zustand().soldaten[0].gesundheit;
    CHECK(gesamt == doctest::Approx(direkt + brand.brandSchadenProSekunde * brand.brandDauer).epsilon(0.005));
    CHECK(spiel.zustand().soldaten[0].brennt == doctest::Approx(0.0f));

    // Verbrennt eine Puppe, zaehlt das als Kill.
    Spiel knapp(karteMitPuppen({{ort, PI, false}}), werteMit([&](Werte& w) { w.puppe.gesundheit = direkt + 5.0f; }), 1,
                bauMit(werte, {"brandmunition"}));
    schiesseAuf(knapp, ort + BRUST);
    CHECK(knapp.zustand().soldaten[0].lebt);
    int kills = 0;
    for (int t = 0; t < sekunden(brand.brandDauer) && knapp.zustand().soldaten[0].lebt; ++t) {
        knapp.schritt({0, 0.0f, 0.0f});
        kills += zaehle(knapp, EreignisArt::Kill);
    }
    CHECK_FALSE(knapp.zustand().soldaten[0].lebt);
    CHECK(kills == 1);
    CHECK(knapp.zustand().anzeige.kills == 1);
}

TEST_CASE("Durchschlag: panzerbrechend und Kaliber-Umbau durchschlagen die duenne Wand, die dicke haelt") {
    const Werte& werte = *grundwerte();
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    const Vec3 puppe{0.0f, 0.0f, 12.0f};

    // Schaden an einer Puppe, die 2 m hinter einer Wand der gegebenen Dicke steht.
    auto schadenHinterWand = [&](const Bau& bau, float dicke) {
        Karte karte = karteMitPuppen({{puppe, PI, false}});
        if (dicke > 0.0f) karte.bloecke.push_back(wand({0.0f, 1.5f, 10.0f}, {4.0f, 3.0f, dicke}));
        Spiel spiel(karte, zaeh, 1, bau);
        schiesseAuf(spiel, puppe + BRUST);
        return 10000.0f - spiel.zustand().soldaten[0].gesundheit;
    };

    const float duenn = schiessstand::DUENNE_WAND, dick = schiessstand::DICKE_WAND;
    const Bau ap = bauMit(werte, {"panzerbrechend"}), kaliber = bauMit(werte, {"kaliber_umbau"});
    REQUIRE(berechneWaffe(werte, ap).durchschlag >= duenn);
    REQUIRE(berechneWaffe(werte, kaliber).durchschlag >= duenn);
    REQUIRE(berechneWaffe(werte, ap).durchschlag < dick);

    // Normale Munition: Die Wand schuetzt.
    CHECK(schadenHinterWand(Bau{}, duenn) == 0.0f);
    // Panzerbrechend: geht durch, mit dem Schadens-Faktor aus der Werte-Datei.
    const float frei = schadenHinterWand(ap, 0.0f);
    REQUIRE(frei > 0.0f);
    CHECK(schadenHinterWand(ap, duenn) == doctest::Approx(frei * werte.sturmgewehr.durchschlagSchadenFaktor));
    CHECK(schadenHinterWand(kaliber, duenn) > 0.0f);
    // Die dicke Wand haelt alles auf.
    CHECK(schadenHinterWand(ap, dick) == 0.0f);
    CHECK(schadenHinterWand(kaliber, dick) == 0.0f);
    // Hohlspitz hebt den Durchschlag auf, auch den des Kaliber-Umbaus.
    CHECK(berechneWaffe(werte, bauMit(werte, {"kaliber_umbau", "hohlspitz"})).durchschlag == 0.0f);
    CHECK(schadenHinterWand(bauMit(werte, {"kaliber_umbau", "hohlspitz"}), duenn) == 0.0f);
}

TEST_CASE("Laser: weniger Hueftstreuung, und der Punkt liegt dort, wohin die Waffe zeigt") {
    const Werte& werte = *grundwerte();
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 2.0f, 20.0f}, {10.0f, 4.0f, 1.0f}));
    Spiel spiel(karte, grundwerte(), 1, bauMit(werte, {"laser"}));
    laufe(spiel, 0, 5);
    CHECK(spiel.zustand().waffe.laserAn);
    CHECK(spiel.zustand().waffe.laserEnde.z == doctest::Approx(19.5f).epsilon(0.001));
    CHECK(spiel.zustand().waffe.laserEnde.x == doctest::Approx(0.0f));
    CHECK(spiel.zustand().waffe.streuungGrad < werte.sturmgewehr.streuungHuefte);

    Spiel ohne(karte, grundwerte(), 1);
    laufe(ohne, 0, 5);
    CHECK_FALSE(ohne.zustand().waffe.laserAn);
    // Die Taschenlampe ist anbaubar; ihre Wirkung (Blenden) kommt mit der Gegner-KI in M3.
    CHECK(berechneWaffe(werte, bauMit(werte, {"taschenlampe"})).lampe);
    CHECK(berechneWaffe(werte, bauMit(werte, {"waermebild"})).optik == OptikArt::Waermebild);
}

// ---------------------------------------------------------------------------
// Unterlauf-Waffen
// ---------------------------------------------------------------------------

TEST_CASE("Granatwerfer: Taste X schaltet um, die Granate fliegt im Bogen und trifft die ganze Gruppe") {
    const Werte& werte = *grundwerte();
    const GranatwerferWerte& g = werte.granatwerfer;
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    // Drei Puppen: am Einschlag, 3 m daneben und ausserhalb des Radius.
    const Vec3 mitte{0.0f, 0.0f, 30.0f};
    Karte karte = karteMitPuppen({{mitte, PI, false},
                                  {mitte + Vec3{3.0f, 0.0f, 0.0f}, PI, false},
                                  {mitte + Vec3{g.radius + 2.0f, 0.0f, 0.0f}, PI, false}});
    Spiel spiel(karte, zaeh, 1, bauMit(werte, {"granatwerfer"}));
    CHECK(spiel.zustand().waffe.unterlaufArt == 1);
    CHECK(spiel.zustand().waffe.unterlaufMunition == g.magazin);
    CHECK_FALSE(spiel.zustand().waffe.unterlaufAktiv);

    spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.unterlaufAktiv);
    CHECK(zaehle(spiel, EreignisArt::UnterlaufWechsel) == 1);
    laufe(spiel, 0, 30);

    // Leicht nach oben zielen: Die Granate faellt unterwegs.
    const Blick blick = zieleAuf(spiel, mitte + Vec3{0.0f, 3.0f, 0.0f});
    const int schuesseVorher = spiel.zustand().waffe.munition;
    spiel.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
    CHECK(zaehle(spiel, EreignisArt::GranatAbschuss) == 1);
    CHECK(spiel.zustand().waffe.munition == schuesseVorher); // die Hauptwaffe bleibt voll
    CHECK(spiel.zustand().waffe.unterlaufMunition == g.magazin - 1);
    REQUIRE(spiel.zustand().granaten.size() == 1);

    float hoechste = 0.0f;
    Vec3 einschlag;
    int explosionen = 0, flugTakte = 0;
    for (int t = 0; t < 300 && explosionen == 0; ++t) {
        spiel.schritt({0, blick.gier, blick.neigung});
        for (const Granate& granate : spiel.zustand().granaten) hoechste = std::max(hoechste, granate.ort.y);
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::Explosion) {
                ++explosionen;
                einschlag = e.ort;
            }
        }
        ++flugTakte;
    }
    REQUIRE(explosionen == 1);
    CHECK(spiel.zustand().granaten.empty());
    CHECK(hoechste > 1.7f);          // sie steigt erst ...
    CHECK(flugTakte > 15);           // ... und braucht Zeit (kein Sofort-Treffer)
    CHECK(laenge(einschlag - mitte) < 6.0f);

    // Schaden: am Einschlag am meisten, weiter weg weniger, ausserhalb des Radius keiner.
    const auto& puppen = spiel.zustand().soldaten;
    auto erwartet = [&](const Vec3& ort) {
        const float d = laenge(ort + Vec3{0.0f, 0.9f, 0.0f} - einschlag);
        return d < g.radius ? g.schaden * (1.0f - d / g.radius) : 0.0f;
    };
    for (std::size_t i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(10000.0f - puppen[i].gesundheit == doctest::Approx(erwartet(puppen[i].figur.pos)).epsilon(0.001));
    }
    CHECK(10000.0f - puppen[0].gesundheit > 0.0f);
    CHECK(10000.0f - puppen[1].gesundheit > 0.0f);
    CHECK(10000.0f - puppen[2].gesundheit == 0.0f);
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(werte.spieler.gesundheitMax)); // weit genug weg

    // Leer: Die Unterlauf-Waffe laedt von selbst nach, mit ihrer eigenen Nachladezeit.
    CHECK(spiel.zustand().waffe.laedtNach);
    laufe(spiel, 0, sekunden(g.nachladezeit) + 2);
    CHECK(spiel.zustand().waffe.unterlaufMunition == g.magazin);

    // X schaltet zurueck auf das Gewehr.
    spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    CHECK_FALSE(spiel.zustand().waffe.unterlaufAktiv);

    // Ohne das Teil bewirkt X nichts.
    Spiel ohne(baueLeereKarte(), grundwerte(), 1);
    ohne.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    CHECK_FALSE(ohne.zustand().waffe.unterlaufAktiv);
}

TEST_CASE("Granatwerfer: die eigene Granate verletzt auch den Spieler, eine Wand schuetzt") {
    const Werte& werte = *grundwerte();
    const GranatwerferWerte& g = werte.granatwerfer;
    const Bau bau = bauMit(werte, {"granatwerfer"});

    // Auf den Boden 3 m vor die eigenen Fuesse.
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, bau);
    spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    laufe(spiel, 0, 30);
    const Blick blick = zieleAuf(spiel, {0.0f, 0.0f, 3.0f});
    spiel.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
    laufe(spiel, 0, 30, blick.gier, blick.neigung);
    const float verlust = werte.spieler.gesundheitMax - spiel.zustand().spieler.gesundheit;
    CHECK(verlust > 0.0f);
    CHECK(verlust <= g.schaden * g.eigenschadenFaktor);
    CHECK_FALSE(spiel.zustand().anzeige.schaden.empty()); // die Schadensrichtung wird angezeigt

    // Eine Puppe hinter einer dicken Mauer bekommt nichts ab, obwohl sie im Radius steht.
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    Karte karte = karteMitPuppen({{{0.0f, 0.0f, 22.5f}, PI, false}});
    karte.bloecke.push_back(wand({0.0f, 1.5f, 21.0f}, {8.0f, 3.0f, 1.0f}));
    Spiel hinter(karte, zaeh, 1, bau);
    hinter.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    laufe(hinter, 0, 30);
    const Blick aufWand = zieleAuf(hinter, {0.0f, 1.5f, 20.5f});
    hinter.schritt({TASTE_FEUERN, aufWand.gier, aufWand.neigung});
    int explosionen = 0;
    for (int t = 0; t < 120; ++t) {
        hinter.schritt({0, aufWand.gier, aufWand.neigung});
        explosionen += zaehle(hinter, EreignisArt::Explosion);
    }
    CHECK(explosionen == 1);
    CHECK(hinter.zustand().soldaten[0].gesundheit == 10000.0f);
}

TEST_CASE("Unterlauf-Schrotflinte: viele Kugeln pro Schuss, stark in der Naehe, schwach auf Entfernung") {
    const Werte& werte = *grundwerte();
    const SchrotWerte& sch = werte.schrot;
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    const Bau bau = bauMit(werte, {"unterlauf_schrotflinte"});

    auto schuss = [&](float entfernung, int* spuren) {
        const Vec3 ort{0.0f, 0.0f, entfernung};
        Spiel spiel(karteMitPuppen({{ort, PI, false}}), zaeh, 1, bau);
        spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
        laufe(spiel, 0, 30);
        const Blick blick = zieleAuf(spiel, ort + BRUST);
        spiel.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
        if (spuren) *spuren = static_cast<int>(spiel.zustand().spuren.size());

        CHECK(zaehle(spiel, EreignisArt::SchrotSchuss) == 1);
        CHECK(zaehle(spiel, EreignisArt::TrefferKoerper) + zaehle(spiel, EreignisArt::TrefferKopf) <= 3); // nicht 8 Toene auf einmal
        CHECK(spiel.zustand().waffe.unterlaufMunition == sch.magazin - 1);
        return 10000.0f - spiel.zustand().soldaten[0].gesundheit;
    };

    int spuren = 0;
    const float nah = schuss(3.0f, &spuren);
    CHECK(spuren == sch.kugeln);
    // Auf 3 m treffen alle Kugeln mit vollem Schaden.
    CHECK(nah == doctest::Approx(static_cast<float>(sch.kugeln) * sch.schaden));
    const float fern = schuss(30.0f, nullptr);
    CHECK(fern < 0.3f * nah);

    // Ein Schuss pro Klick, mit Pause dazwischen; nach vier Schuessen ist sie leer und laedt nach.
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, bau);
    spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    laufe(spiel, 0, 30);
    laufe(spiel, TASTE_FEUERN, 60); // halten: nur ein Schuss
    CHECK(spiel.zustand().waffe.unterlaufMunition == sch.magazin - 1);
    laufe(spiel, 0, 5);
    int klicks = 0;
    while (spiel.zustand().waffe.unterlaufMunition > 0 && klicks < 20) {
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        laufe(spiel, 0, sekunden(sch.feuerabstand));
        ++klicks;
    }
    CHECK(klicks == sch.magazin - 1);
    laufe(spiel, 0, 40);
    CHECK(spiel.zustand().waffe.laedtNach);
    laufe(spiel, 0, sekunden(sch.nachladezeit));
    CHECK(spiel.zustand().waffe.unterlaufMunition == sch.magazin);
}

// ---------------------------------------------------------------------------
// Schiessstand
// ---------------------------------------------------------------------------

TEST_CASE("Schiessstand: jede Zielscheibe laesst sich vom Standplatz treffen, die Entfernungen stimmen") {
    using namespace schiessstand;
    for (int i = 0; i < SCHEIBEN_ANZAHL; ++i) {
        CAPTURE(i);
        Spiel spiel(baueSchiessstand(), grundwerte(), 1);
        spiel.versetzeSpieler(STAND_SCHEIBEN, 0.0f);
        laufe(spiel, 0, 10);
        const Vec3 mitte{SCHEIBEN_X[i], SCHEIBEN_HOEHE, -SCHEIBEN_ENTFERNUNG[i]};
        CHECK(laenge(Vec3{mitte.x, 0.0f, mitte.z} - STAND_SCHEIBEN) == doctest::Approx(SCHEIBEN_ENTFERNUNG[i]).epsilon(0.015));
        schiesseAuf(spiel, mitte);
        REQUIRE(spiel.zustand().marken.size() == 1); // der Einschuss bleibt als Marke sichtbar
        const Vec3 marke = spiel.zustand().marken[0].ort;
        CHECK(std::fabs(marke.x - mitte.x) < 0.25f);
        CHECK(std::fabs(marke.y - mitte.y) < 0.25f);
        CHECK(std::fabs(marke.z - mitte.z) < 0.1f);
        CHECK(spiel.zustand().marken[0].normale.z > 0.9f); // die Marke liegt auf der Seite zum Schuetzen
    }

    // Auch vom Startpunkt aus ist jede Scheibe frei zu sehen.
    for (int i = 0; i < SCHEIBEN_ANZAHL; ++i) {
        CAPTURE(i);
        Spiel spiel(baueSchiessstand(), grundwerte(), 1);
        schiesseAuf(spiel, {SCHEIBEN_X[i], SCHEIBEN_HOEHE, -SCHEIBEN_ENTFERNUNG[i]});
        REQUIRE(spiel.zustand().marken.size() == 1);
        CHECK(std::fabs(spiel.zustand().marken[0].ort.z + SCHEIBEN_ENTFERNUNG[i]) < 0.1f);
    }
}

TEST_CASE("Schiessstand: die Wand zeigt das Rueckstoss-Muster, mit Muendungsbremse liegt es tiefer") {
    using namespace schiessstand;
    const Werte& werte = *grundwerte();
    auto muster = [&](const Bau& bau) {
        const auto ruhig = werteMit([](Werte& w) {
            w.sturmgewehr.streuungZiel = 0.0f; // nur der Rueckstoss, keine Streuung
        });
        Spiel spiel(baueSchiessstand(), ruhig, 1, bau);
        spiel.versetzeSpieler(STAND_RUECKSTOSS, 0.0f);
        laufe(spiel, 0, 10);
        const Blick blick = zieleAuf(spiel, {RUECKSTOSS_WAND.x, 1.5f, RUECKSTOSS_WAND_VORN});
        laufe(spiel, TASTE_ZIELEN, 40, blick.gier, blick.neigung);
        while (spiel.zustand().waffe.schussNummer < 10) spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        std::vector<Vec3> orte;
        for (const Einschussmarke& marke : spiel.zustand().marken) orte.push_back(marke.ort);
        return orte;
    };
    const std::vector<Vec3> ohne = muster(Bau{});
    REQUIRE(ohne.size() == 10); // jeder Schuss hinterlaesst eine Marke
    CHECK(ohne[0].y == doctest::Approx(1.5f).epsilon(0.01)); // der erste Schuss sitzt im Zielkreuz
    for (std::size_t i = 1; i < ohne.size(); ++i) CHECK(ohne[i].y > ohne[i - 1].y); // das Muster steigt
    for (const Vec3& ort : ohne) CHECK(ort.z == doctest::Approx(RUECKSTOSS_WAND_VORN).epsilon(0.001));

    const std::vector<Vec3> mit = muster(bauMit(werte, {"muendungsbremse"}));
    REQUIRE(mit.size() == 10);
    CHECK(mit.back().y < ohne.back().y - 0.02f); // sichtbar tiefer
    CHECK(mit.back().y - 1.5f ==
          doctest::Approx((ohne.back().y - 1.5f) * (1.0f + teil(werte, "muendungsbremse").rueckstossHoch)).epsilon(0.05));

    // Die Marken werden nicht unendlich viele.
    const auto viel = werteMit([](Werte& w) { w.sturmgewehr.magazin = 1000; });
    Spiel spiel(baueSchiessstand(), viel, 1);
    spiel.versetzeSpieler(STAND_RUECKSTOSS, SCHUSSRICHTUNG_GIER);
    for (int i = 0; i < 130; ++i) { // kurze Feuerstoesse, damit das Muster auf der Wand bleibt
        laufe(spiel, TASTE_FEUERN, 20, SCHUSSRICHTUNG_GIER);
        laufe(spiel, 0, 70, SCHUSSRICHTUNG_GIER);
    }
    CHECK(spiel.zustand().waffe.schussNummer > static_cast<int>(MAX_EINSCHUSSMARKEN));
    CHECK(spiel.zustand().marken.size() == MAX_EINSCHUSSMARKEN);
}

TEST_CASE("Schiessstand: Puppen stehen still, schiessen nicht, zeigen Schadenszahlen und stehen wieder auf") {
    using namespace schiessstand;
    const Werte& werte = *grundwerte();
    const Karte karte = baueSchiessstand();
    REQUIRE(karte.puppen.size() == 12); // seit dem Sniper-Einschub mit der Puppe auf 150 m
    CHECK(karte.schadenszahlen);
    CHECK(karte.patrouillen.empty());
    CHECK(karte.puppen[PUPPE_GEPANZERT].gepanzert);
    CHECK_FALSE(karte.puppen[PUPPE_UNGEPANZERT].gepanzert);

    Spiel spiel(karte, ladeTestWerte(), 1); // mit der normalen Soldatenzahl: Auf dem Schiessstand gibt es trotzdem nur Puppen
    REQUIRE(spiel.zustand().soldaten.size() == 12);
    for (const SoldatZustand& puppe : spiel.zustand().soldaten) CHECK(puppe.puppe);
    CHECK(spiel.zustand().soldaten[PUPPE_GEPANZERT].gepanzert);

    // Eine Minute davorstehen: kein Schuss, kein Schaden, keine Bewegung.
    const Vec3 vorher = spiel.zustand().soldaten[PUPPE_UNGEPANZERT].figur.pos;
    int gegnerSchuesse = 0;
    for (int t = 0; t < 3600; ++t) {
        spiel.schritt({0, 0.0f, 0.0f});
        gegnerSchuesse += zaehle(spiel, EreignisArt::GegnerSchuss);
    }
    CHECK(gegnerSchuesse == 0);
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(werte.spieler.gesundheitMax));
    CHECK(laenge(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].figur.pos - vorher) == 0.0f);

    // Treffer: Schadenszahl erscheint (genau der abgezogene Schaden) und verschwindet wieder.
    const Vec3 ort = karte.puppen[PUPPE_UNGEPANZERT].ort;
    schiesseAuf(spiel, ort + BRUST);
    REQUIRE(spiel.zustand().anzeige.zahlen.size() == 1);
    CHECK(spiel.zustand().anzeige.zahlen[0].schaden ==
          doctest::Approx(werte.puppe.gesundheit - spiel.zustand().soldaten[PUPPE_UNGEPANZERT].gesundheit));
    CHECK_FALSE(spiel.zustand().anzeige.zahlen[0].kopf);
    laufe(spiel, 0, 90);
    CHECK(spiel.zustand().anzeige.zahlen.empty());

    // Kopfschuss toetet; die Puppe faellt um und steht nach der Zeit aus der Werte-Datei wieder.
    schiesseAuf(spiel, ort + KOPF);
    CHECK_FALSE(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].lebt);
    CHECK(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].leiche);
    REQUIRE_FALSE(spiel.zustand().anzeige.zahlen.empty());
    CHECK(spiel.zustand().anzeige.zahlen.back().kopf);
    CHECK(spiel.zustand().anzeige.zahlen.back().kill);
    laufe(spiel, 0, sekunden(werte.puppe.wiederkehrNach) - 5);
    CHECK_FALSE(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].lebt);
    laufe(spiel, 0, 10);
    CHECK(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].lebt);
    CHECK(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].gesundheit == doctest::Approx(werte.puppe.gesundheit));
    CHECK(laenge(spiel.zustand().soldaten[PUPPE_UNGEPANZERT].figur.pos - vorher) == 0.0f); // am selben Platz

    // Schrot: Alle Kugeln eines Schusses ergeben EINE Zahl mit der Summe, nicht acht Zahlen uebereinander.
    {
        const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
        Spiel schrot(karte, zaeh, 1, bauMit(werte, {"unterlauf_schrotflinte"}));
        schrot.versetzeSpieler(ort + Vec3{0.0f, 0.0f, 3.0f}, SCHUSSRICHTUNG_GIER);
        schrot.schritt({TASTE_UNTERLAUF, SCHUSSRICHTUNG_GIER, 0.0f});
        laufe(schrot, 0, 30, SCHUSSRICHTUNG_GIER);
        const Blick blick = zieleAuf(schrot, ort + BRUST);
        schrot.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
        REQUIRE(schrot.zustand().anzeige.zahlen.size() == 1);
        CHECK(schrot.zustand().anzeige.zahlen[0].schaden ==
              doctest::Approx(static_cast<float>(werte.schrot.kugeln) * werte.schrot.schaden));
        CHECK(schrot.zustand().anzeige.zahlen[0].ziel == PUPPE_UNGEPANZERT);
    }

    // Auf der Testmap gibt es standardmaessig keine Schadenszahlen (Entscheidung 3: im Wellen-Modus aus, einschaltbar).
    Karte test = baueLeereKarte();
    test.patrouillen = {{{0.0f, 0.0f, 10.0f}}};
    Spiel kampf(test, werteMitSoldaten(1), 1);
    schiesseAuf(kampf, Vec3{0.0f, 0.0f, 10.0f} + BRUST);
    CHECK(kampf.zustand().soldaten[0].gesundheit < werte.soldat.gesundheit);
    CHECK(kampf.zustand().anzeige.zahlen.empty());

    // Eingeschaltet (M5d, Schritt 15.5): Schadenszahlen entstehen auch ausserhalb des Schiessstands,
    // ohne die Pruefsumme des Spielkerns zu veraendern.
    Spiel kampfMitZahlen(test, werteMitSoldaten(1), 1);
    kampfMitZahlen.setzeSchadenszahlen(true);
    schiesseAuf(kampfMitZahlen, Vec3{0.0f, 0.0f, 10.0f} + BRUST);
    CHECK_FALSE(kampfMitZahlen.zustand().anzeige.zahlen.empty());
    CHECK(kampfMitZahlen.pruefsumme() == kampf.pruefsumme());
}

TEST_CASE("Schiessstand: gepanzerte Puppe, Durchschlag-Waende und Puppengruppe stehen dort, wo man sie braucht") {
    using namespace schiessstand;
    const Werte& werte = *grundwerte();
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    const Karte karte = baueSchiessstand();

    auto schaden = [&](const Bau& bau, Vec3 stand, int puppe) {
        Spiel spiel(karte, zaeh, 1, bau);
        spiel.versetzeSpieler(stand, 0.0f);
        laufe(spiel, 0, 10);
        schiesseAuf(spiel, karte.puppen[static_cast<std::size_t>(puppe)].ort + BRUST);
        return 10000.0f - spiel.zustand().soldaten[static_cast<std::size_t>(puppe)].gesundheit;
    };
    const Bau ap = bauMit(werte, {"panzerbrechend"});

    // Bahn mit den zwei Puppen: Die gepanzerte haelt mit normaler Munition doppelt so viel aus.
    const float frei = schaden(Bau{}, STAND_PUPPEN, PUPPE_UNGEPANZERT);
    CHECK(frei > 0.0f);
    CHECK(schaden(Bau{}, STAND_PUPPEN, PUPPE_GEPANZERT) == doctest::Approx(frei * werte.puppe.panzerFaktor));
    CHECK(schaden(ap, STAND_PUPPEN, PUPPE_GEPANZERT) == doctest::Approx(frei));

    // Bahn mit den zwei Waenden: nur die duenne laesst sich durchschlagen, und nur mit passender Munition.
    CHECK(schaden(Bau{}, STAND_WAENDE, PUPPE_HINTER_DUENN) == 0.0f);
    CHECK(schaden(ap, STAND_WAENDE, PUPPE_HINTER_DUENN) > 0.0f);
    CHECK(schaden(ap, STAND_WAENDE, PUPPE_HINTER_DICK) == 0.0f);

    // Reichweite: Die Puppe auf 60 m nimmt weniger Schaden als die auf 30 m (vom Startpunkt aus).
    const float auf30 = schaden(Bau{}, karte.spielerStart, PUPPE_30M);
    const float auf60 = schaden(Bau{}, karte.spielerStart, PUPPE_60M);
    CHECK(auf30 > 0.0f);
    CHECK(auf60 > 0.0f);
    CHECK(auf60 < auf30);
    CHECK(schaden(bauMit(werte, {"lauf_lang"}), karte.spielerStart, PUPPE_60M) > auf60);

    // Granate in die Gruppe: mindestens vier der fuenf Puppen nehmen Schaden.
    Spiel spiel(karte, zaeh, 1, bauMit(werte, {"granatwerfer"}));
    spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    laufe(spiel, 0, 30);
    const Vec3 gruppe = karte.puppen[PUPPE_GRUPPE].ort;
    // Den Abschusswinkel suchen, bei dem die Granate bei der Gruppe landet (so wie ein Spieler sich einschiesst).
    int getroffen = 0;
    for (float hoehe = 1.0f; hoehe < 12.0f && getroffen < 4; hoehe += 0.5f) {
        Spiel versuch(karte, zaeh, 1, bauMit(werte, {"granatwerfer"}));
        versuch.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
        laufe(versuch, 0, 30);
        const Blick blick = zieleAuf(versuch, gruppe + Vec3{0.0f, hoehe, 0.0f});
        versuch.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
        laufe(versuch, 0, 240, blick.gier, blick.neigung);
        getroffen = 0;
        for (int i = PUPPE_GRUPPE; i < PUPPE_GRUPPE + 5; ++i) {
            getroffen += versuch.zustand().soldaten[static_cast<std::size_t>(i)].gesundheit < 10000.0f ? 1 : 0;
        }
    }
    CHECK(getroffen >= 4);
}

// ---------------------------------------------------------------------------
// Bau: Text, Speichern, Aufnahme
// ---------------------------------------------------------------------------

TEST_CASE("Bau: als Text und zurueck; unbekannte Teile werden entfernt") {
    const Werte& werte = *grundwerte();
    CHECK(alsText(Bau{}) == "-");
    CHECK(bauAusText("-").leer());
    CHECK(bauAusText("").leer());

    const Bau bau = bauMit(werte, {"rotpunkt", "schalldaempfer", "magazin_erweitert", "tarn_sand"});
    const std::string text = alsText(bau);
    CHECK(text == "optik=rotpunkt,muendung=schalldaempfer,magazin=magazin_erweitert,kosmetik=tarn_sand");
    CHECK(text.find(' ') == std::string::npos);
    CHECK(bauAusText(text) == bau);

    // Ein Teil, das es nicht gibt, und eines im falschen Slot: Ist sein eigener Slot frei,
    // wird es umgesteckt (M4b), sonst entfernt.
    Bau kaputt = bauAusText("optik=gibtesnicht,muendung=rotpunkt,lauf=lauf_kurz,quatsch=x");
    CHECK(bereinige(kaputt, werte) == 1);
    CHECK(alsText(kaputt) == "optik=rotpunkt,lauf=lauf_kurz");
    Bau besetzt = bauAusText("optik=holo,muendung=rotpunkt,lauf=lauf_kurz");
    CHECK(bereinige(besetzt, werte) == 1);
    CHECK(alsText(besetzt) == "optik=holo,lauf=lauf_kurz");
    // Ein alter Bau (vor M4b) mit dem Anhänger im Kosmetik-Slot: Er wandert in den eigenen Slot.
    Bau alt = bauAusText("kosmetik=anhaenger");
    CHECK(bereinige(alt, werte) == 0);
    CHECK(alsText(alt) == "anhaenger=anhaenger");

    // Pro Slot nur ein Teil: Ein zweites ersetzt das erste.
    Bau wechsel = bauMit(werte, {"rotpunkt"});
    wechsel.in(Slot::Optik) = "holo";
    CHECK(wechsel.anzahl() == 1);
    CHECK(berechneWaffe(werte, wechsel).optik == OptikArt::Holo);
}

TEST_CASE("Bau: fuenf Speicherplaetze und der zuletzt benutzte Bau ueberstehen Speichern und Laden") {
    namespace fs = std::filesystem;
    const Werte& werte = *grundwerte();
    const fs::path datei = fs::temp_directory_path() / "milly_test_bauten.toml";
    fs::remove(datei);

    // Fehlt die Datei: nackte Waffen, alle Plaetze leer.
    const BauSpeicher leer = ladeBauSpeicher(datei.string(), werte);
    CHECK(leer.aktuell == Loadout{});
    for (bool belegt : leer.belegt) CHECK_FALSE(belegt);
    CHECK(BAU_PLAETZE == 5);

    BauSpeicher speicher;
    speicher.aktuell = loadoutMit(bauMit(werte, {"zf_4x", "zweibein", "lauf_lang"}));
    speicher.platz[0] = loadoutMit(bauMit(werte, {"rotpunkt", "schalldaempfer"}));
    speicher.belegt[0] = true;
    speicher.platz[4] = Loadout{}; // auch die nackten Waffen lassen sich speichern
    speicher.belegt[4] = true;
    REQUIRE(speichereBauSpeicher(speicher, datei.string()));

    const BauSpeicher geladen = ladeBauSpeicher(datei.string(), werte);
    CHECK(geladen.aktuell == speicher.aktuell);
    CHECK(geladen.belegt[0]);
    CHECK(geladen.platz[0] == speicher.platz[0]);
    CHECK_FALSE(geladen.belegt[1]);
    CHECK_FALSE(geladen.belegt[2]);
    CHECK_FALSE(geladen.belegt[3]);
    CHECK(geladen.belegt[4]);
    CHECK(geladen.platz[4] == Loadout{});
    fs::remove(datei);
}

TEST_CASE("Bau: dynamische Loadout-Plaetze starten bei 1, wachsen per Plus bis 5 und bleiben lueckenlos") {
    const Werte& werte = *grundwerte();

    // Leerer Speicher wird auf genau 1 aktiven Platz normalisiert.
    BauSpeicher s;
    Loadout start = loadoutMit(bauMit(werte, {"rotpunkt"}));
    normalisiereLoadoutPlaetze(s, start);
    CHECK(anzahlLoadoutPlaetze(s) == 1);
    CHECK(s.aktiverPlatz == 0);
    CHECK(s.belegt[0]);
    CHECK_FALSE(s.belegt[1]);
    CHECK(s.platz[0] == start);

    // Bis zu BAU_PLAETZE (5) hinzufuegen; der 6. Versuch scheitert mit -1.
    for (int i = 1; i < BAU_PLAETZE; ++i) {
        Loadout l;
        l.primaer = (i % 2 == 0) ? WaffenKlasse::Sturmgewehr : WaffenKlasse::Mp;
        const int idx = fuegeLoadoutPlatzHinzu(s, l);
        CHECK(idx == i);
        CHECK(anzahlLoadoutPlaetze(s) == i + 1);
        CHECK(s.aktiverPlatz == i);
        CHECK(s.aktuell == l);
    }
    CHECK(fuegeLoadoutPlatzHinzu(s, Loadout{}) == -1);
    CHECK(anzahlLoadoutPlaetze(s) == 5);

    // Loeschen in der Mitte kompaktiert und fuehrt aktiverPlatz mit.
    s.aktiverPlatz = 3;
    CHECK(loescheLoadoutPlatz(s, 1));
    CHECK(anzahlLoadoutPlaetze(s) == 4);
    CHECK(s.aktiverPlatz == 2);

    // Bis auf 1 Platz herunterloeschen; der letzte Platz darf nicht geloescht werden.
    CHECK(loescheLoadoutPlatz(s, 0));
    CHECK(loescheLoadoutPlatz(s, 0));
    CHECK(loescheLoadoutPlatz(s, 0));
    CHECK(anzahlLoadoutPlaetze(s) == 1);
    CHECK_FALSE(loescheLoadoutPlatz(s, 0));

    // Lueckenhafte Alt-Dateien (z. B. platz_2 und platz_4) werden sauber kompaktiert + aktiverPlatz erhalten.
    const std::string altText =
        "aktuell = \"primaer=scharfschuetze\"\n"
        "aktiv = 4\n"
        "platz_2 = \"primaer=mp\"\n"
        "platz_4 = \"primaer=scharfschuetze\"\n";
    BauSpeicher alt = bauSpeicherAusText(altText, werte);
    CHECK(alt.aktiverPlatz == 3);
    normalisiereLoadoutPlaetze(alt, Loadout{});
    CHECK(anzahlLoadoutPlaetze(alt) == 2);
    CHECK(alt.aktiverPlatz == 1);
    CHECK(alt.platz[0].primaer == WaffenKlasse::Mp);
    CHECK(alt.platz[1].primaer == WaffenKlasse::Scharfschuetze);

    // Roundtrip ueber alsText/bauSpeicherAusText behaelt aktiverPlatz.
    const BauSpeicher runde = bauSpeicherAusText(alsText(alt), werte);
    CHECK(anzahlLoadoutPlaetze(runde) == 2);
    CHECK(runde.aktiverPlatz == 1);
    CHECK(runde.platz[1].primaer == WaffenKlasse::Scharfschuetze);

    // Alt-Datei ohne `aktiv`-Feld erkennt den passenden Slot anhand von `aktuell`.
    const std::string ohneAktivText =
        "aktuell = \"primaer=lmg\"\n"
        "platz_1 = \"primaer=sturmgewehr\"\n"
        "platz_2 = \"primaer=lmg\"\n";
    const BauSpeicher ohneAktiv = bauSpeicherAusText(ohneAktivText, werte);
    CHECK(ohneAktiv.aktiverPlatz == 1);
}

TEST_CASE("Bau: ein neuer Bau aus der Werkbank gilt sofort, mit vollem Magazin") {
    const Werte& werte = *grundwerte();
    Spiel spiel(baueLeereKarte(), grundwerte(), 1);
    laufe(spiel, TASTE_FEUERN, 20);
    CHECK(spiel.zustand().waffe.munition < 30);

    spiel.setzeBau(bauMit(werte, {"magazin_trommel", "granatwerfer"}));
    CHECK(spiel.zustand().waffe.munition == 75);
    CHECK(spiel.zustand().waffe.magazin == 75);
    CHECK(spiel.zustand().waffe.unterlaufMunition == werte.granatwerfer.magazin);
    CHECK(alsText(spiel.bau()) == "unterlauf=granatwerfer,magazin=magazin_trommel");

    // Auch derselbe Bau noch einmal (Werkbank geoeffnet und ohne Umbau verlassen) fuellt das Magazin.
    laufe(spiel, TASTE_FEUERN, 20);
    REQUIRE(spiel.zustand().waffe.munition < 75);
    spiel.setzeBau(spiel.bau());
    CHECK(spiel.zustand().waffe.munition == 75);
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);

    // Zurueck zur nackten Waffe: Die Unterlauf-Waffe ist wieder weg.
    spiel.schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.unterlaufAktiv);
    spiel.setzeBau(Bau{});
    CHECK_FALSE(spiel.zustand().waffe.unterlaufAktiv);
    CHECK(spiel.zustand().waffe.unterlaufArt == 0);
    CHECK(spiel.zustand().waffe.munition == 30);
}

TEST_CASE("Werte live: eine geaenderte Attachment-Zahl wirkt sofort auf die angebaute Waffe") {
    const Werte& werte = *grundwerte();
    Spiel spiel(baueLeereKarte(), grundwerte(), 1, bauMit(werte, {"muendungsbremse", "magazin_erweitert"}));
    const float vorher = spiel.waffe().rueckstossHoch;
    laufe(spiel, TASTE_FEUERN, 20);
    const int munition = spiel.zustand().waffe.munition;

    spiel.setzeWerte(werteMit([](Werte& w) {
        for (AttachmentWerte& a : w.attachments) {
            if (a.id == "muendungsbremse") a.rueckstossHoch = -0.50f;
        }
    }));
    CHECK(spiel.waffe().rueckstossHoch == doctest::Approx(werte.sturmgewehr.rueckstossHoch * 0.5f));
    CHECK(spiel.waffe().rueckstossHoch < vorher);
    CHECK(spiel.zustand().waffe.munition == munition); // das Magazin wird dabei nicht aufgefuellt
    CHECK(alsText(spiel.bau()) == "muendung=muendungsbremse,magazin=magazin_erweitert");

    // Wird ein angebautes Teil aus der Datei geloescht, faellt es von der Waffe ab.
    spiel.setzeWerte(werteMit([](Werte& w) {
        std::erase_if(w.attachments, [](const AttachmentWerte& a) { return a.id == "magazin_erweitert"; });
    }));
    CHECK(alsText(spiel.bau()) == "muendung=muendungsbremse");
    CHECK(spiel.zustand().waffe.magazin == 30);
    CHECK(spiel.zustand().waffe.munition <= 30);
}

TEST_CASE("Aufnahme: der Bau der Waffe und Wechsel in der Werkbank werden mit aufgenommen") {
    Aufnahme aufnahme = erzeugeTestAufnahme(7, 50, "schiessstand");
    CHECK(aufnahme.szene == "schiessstand");
    aufnahme.bau = "optik=rotpunkt,muendung=schalldaempfer";
    aufnahme.bauWechsel.push_back({20, "-"});
    aufnahme.bauWechsel.push_back({35, "unterlauf=granatwerfer"});

    std::string fehler;
    const std::optional<Aufnahme> zurueck = ausText(alsText(aufnahme), &fehler);
    REQUIRE_MESSAGE(zurueck.has_value(), fehler);
    CHECK(*zurueck == aufnahme);
    CHECK(zurueck->bau == "optik=rotpunkt,muendung=schalldaempfer");
    REQUIRE(zurueck->bauWechsel.size() == 2);
    CHECK(zurueck->bauWechsel[1].takt == 35);

    // Alte Aufnahmen (Version 1, ohne Bau) bleiben lesbar: nackte Waffe.
    const std::string alt = "MILLY-AUFNAHME 1\nszene spiel\nsaat 3\ntakte_pro_sekunde 60\nwerte 0\ntakte 1\n128 0 0\n";
    const std::optional<Aufnahme> alte = ausText(alt, &fehler);
    REQUIRE_MESSAGE(alte.has_value(), fehler);
    CHECK(alte->bau == "-");
    CHECK(alte->bauWechsel.empty());
    CHECK(alte->takte.size() == 1);
}

TEST_CASE("Bot: kaempft im Schiessstand mit vollem Bau, benutzt Unterlauf-Waffe und Feuermodi, exakt wiederholbar") {
    const auto werte = ladeTestWerte();
    const Bau bau = bauMit(*werte, {"zf_2_5x", "muendungsbremse", "lauf_lang", "granatwerfer", "magazin_erweitert",
                                    "brandmunition", "schaft_schwer", "griffband", "laser", "feuermodus_umbau",
                                    "kaliber_umbau", "tarn_stadt"});
    const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 2026, 3000, "schiessstand", bau);
    CHECK(aufnahme.szene == "schiessstand");
    CHECK(aufnahme.bau == alsText(loadoutMit(bau)));
    CHECK(aufnahme.takte.size() == 3000);
    CHECK(aufnahme == erzeugeKampfAufnahme(werte, 2026, 3000, "schiessstand", bau)); // gleiche Saat, gleiche Aufnahme

    auto spiele = [&](const Loadout& mit, int* kills, int* explosionen, int* moduswechsel) {
        Welt welt(Szene::Schiessstand, aufnahme.saat, werte, mit);
        for (std::size_t t = 0; t < aufnahme.takte.size(); ++t) {
            welt.schritt(aufnahme.fuerTakt(t));
            for (const Ereignis& e : welt.ereignisse()) {
                if (explosionen && e.art == EreignisArt::Explosion) ++*explosionen;
                if (moduswechsel && e.art == EreignisArt::FeuermodusWechsel) ++*moduswechsel;
            }
        }
        if (kills) *kills = welt.zustand().spiel.anzeige.kills;
        return welt.pruefsumme();
    };
    int kills = 0, explosionen = 0, moduswechsel = 0;
    const std::uint64_t a = spiele(loadoutAusText(aufnahme.bau), &kills, &explosionen, &moduswechsel);
    const std::uint64_t b = spiele(loadoutAusText(aufnahme.bau), nullptr, nullptr, nullptr);
    CHECK(a == b); // zwei Laeufe, exakt derselbe Zustand
    CHECK(kills > 0);
    CHECK(explosionen > 0);
    CHECK(moduswechsel > 0);
    // Mit einer anderen Waffe laeuft dieselbe Aufnahme anders ab: Der Bau gehoert zur Aufnahme.
    CHECK(spiele(Loadout{}, nullptr, nullptr, nullptr) != a);
}
