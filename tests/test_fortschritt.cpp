// Tests für M4b „Grind“ (PLAN.md, Abschnitt 11, „Festlegungen für M4“): Spieler- und
// Waffenlevel, Freischaltungen, Perks, Tarnmuster, tägliche und wöchentliche Aufgaben,
// Speicherstand mit Sicherung, und wofür ein Kill zählt.
// Die Tests prüfen bewusst kaum feste Startwerte, damit Feintunen in werte\ sie nicht rot macht.
#include <doctest/doctest.h>

#include "hilfe.h"
#include "kern/bau.h"
#include "kern/fortschritt.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace milly;
using namespace testhilfe;

namespace {

constexpr WaffenKlasse STURM = WaffenKlasse::Sturmgewehr, MP = WaffenKlasse::Mp, SCHROT = WaffenKlasse::Schrotflinte,
                       PISTOLE = WaffenKlasse::Pistole, SNIPER = WaffenKlasse::Scharfschuetze;

std::shared_ptr<const Werte> grundwerte() {
    static const std::shared_ptr<const Werte> werte = [] {
        Werte w = *ladeTestWerte();
        w.soldat.anzahl = 0;
        return std::make_shared<const Werte>(w);
    }();
    return werte;
}

// XP, die man für dieses Level insgesamt braucht.
int xpFuerSpielerlevel(const Werte& w, int level) {
    return level <= 1 ? 0 : w.fortschritt.spielerXp[static_cast<std::size_t>(level - 2)];
}
int xpFuerWaffenlevel(const Werte& w, int level) {
    return level <= 1 ? 0 : w.fortschritt.waffenXp[static_cast<std::size_t>(level - 2)];
}

FortschrittsEreignis kill(int waffe, bool kopf = false, GegnerTyp typ = GegnerTyp::Soldat,
                          KillQuelle quelle = KillQuelle::Waffe, int xp = 100) {
    FortschrittsEreignis e;
    e.art = FortschrittsEreignis::Art::Kill;
    e.gegner = typ;
    e.quelle = quelle;
    e.waffe = quelle == KillQuelle::Waffe ? waffe : -1;
    e.kopf = kopf;
    e.xp = xp;
    return e;
}

std::string tmpOrdner(const std::string& name) {
    const std::filesystem::path p = std::filesystem::temp_directory_path() / ("milly_test_" + name);
    std::filesystem::remove_all(p);
    std::filesystem::create_directories(p);
    return p.string();
}

std::string liesText(const std::string& datei) {
    std::ifstream ein(datei, std::ios::binary);
    std::ostringstream inhalt;
    inhalt << ein.rdbuf();
    return inhalt.str();
}

void schreibeText(const std::string& datei, const std::string& text) {
    std::ofstream(datei, std::ios::binary) << text;
}

} // namespace

// ---------------------------------------------------------------------------
// Werte-Dateien
// ---------------------------------------------------------------------------

// (Seit dem 24.11.2026: „Waffenmeister“; seit dem 29.11.2026: „Sanitäter“ -> elf Perks.)
TEST_CASE("Fortschritt: perks.toml hat die elf Perks; zwei sind von Anfang an frei, die anderen bis Level 50") {
    const Werte& w = *grundwerte();
    REQUIRE(w.perks.size() == 11);
    int vonAnfang = 0, spaetestens = 0;
    for (const PerkWerte& p : w.perks) {
        CAPTURE(p.id);
        CHECK_FALSE(p.name.empty());
        CHECK_FALSE(p.beschreibung.empty());
        vonAnfang += p.abSpielerlevel == 1 ? 1 : 0;
        spaetestens = std::max(spaetestens, p.abSpielerlevel);
    }
    CHECK(vonAnfang == 2);
    CHECK(spaetestens <= 50);
    for (const char* id : {"schnelle_haende", "granatenguertel", "sprintreflex", "schwere_weste", "plattenprofi",
                           "leisetreter", "munitionsgurt", "zaeh", "sanitaeter", "pluenderer", "waffenmeister"}) {
        CAPTURE(id);
        CHECK(findePerk(w, id) != nullptr);
    }
    const PerkWerte* sani = findePerk(w, "sanitaeter");
    REQUIRE(sani != nullptr);
    CHECK(sani->platz == 3);
    CHECK(sani->abSpielerlevel == 32);
    CHECK(sani->aufhebenDauer == doctest::Approx(-0.50f));
    // Nur „Waffenmeister“ öffnet den dritten Waffenplatz; er bringt für jede Spezialwaffe Bonus-Munition mit.
    for (const PerkWerte& p : w.perks) {
        CAPTURE(p.id);
        CHECK(p.dritterWaffenplatz == (p.id == "waffenmeister"));
    }
    const PerkWerte* wm = findePerk(w, "waffenmeister");
    REQUIRE(wm != nullptr);
    int spezialSumme = 0;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse kl = static_cast<WaffenKlasse>(k);
        if (!istSpezial(kl)) continue;
        CAPTURE(waffenKennung(kl));
        const int bonus = wm->reserveSpezialFuer(kl);
        CHECK(bonus >= 0);
        spezialSumme += bonus;
    }
    CHECK(spezialSumme > 0);
}

TEST_CASE("Fortschritt: jedes Teil jeder Waffe wird genau einmal freigeschaltet, jedes Waffenlevel bringt etwas") {
    const Werte& w = *grundwerte();
    const FortschrittWerte& fw = w.fortschritt;
    REQUIRE(fw.geladen);
    CHECK(hoechstesWaffenLevel(fw) == 20);
    CHECK(hoechstesSpielerLevel(fw) == 100);
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
        CAPTURE(waffenKennung(klasse));
        std::map<std::string, int> level;
        for (const auto& [teil, l] : fw.teilAbLevel[static_cast<std::size_t>(k)]) level[teil] = l;
        int vonAnfang = 0;
        for (const AttachmentWerte* a : teileFuer(w, klasse)) {
            CAPTURE(a->id);
            if (a->slot == Slot::Anhaenger) {
                bool gefunden = false;
                for (const auto& [teil, l] : fw.anhaengerAbLevel) gefunden = gefunden || teil == a->id;
                for (const TrophaeenAufgabe& tr : fw.trophaeen) gefunden = gefunden || tr.teil == a->id;
                CHECK(gefunden);
                continue;
            }
            bool spielerSkin = false;
            for (const auto& [teil, l] : fw.skinAbLevel) spielerSkin = spielerSkin || teil == a->id;
            if (spielerSkin) {
                CHECK(a->slot == Slot::Kosmetik);
                CHECK(level.count(a->id) == 0);
                bool auchAufgabe = false;
                for (const TarnAufgabe& t : fw.tarnmuster) auchAufgabe = auchAufgabe || t.teil == a->id;
                CHECK_FALSE(auchAufgabe);
                continue;
            }
            bool herausforderung = false;
            for (const TarnAufgabe& t : fw.tarnmuster) herausforderung = herausforderung || t.teil == a->id;
            if (herausforderung) {
                CHECK(level.count(a->id) == 0);
                continue;
            }
            REQUIRE(level.count(a->id) == 1); // steht in [freischaltung.<waffe>]
            vonAnfang += level[a->id] == 1 ? 1 : 0;
        }
        CHECK(vonAnfang >= 1);
        CHECK(vonAnfang <= 2); // „wenige Teile“ von Anfang an
        // Jedes Level 2 bis 20 bringt ein bis drei Teile (die drei Tarnfarben mitgezählt).
        for (int l = 2; l <= hoechstesWaffenLevel(fw); ++l) {
            int neu = 0;
            for (const auto& [teil, ab] : fw.teilAbLevel[static_cast<std::size_t>(k)]) neu += ab == l ? 1 : 0;
            CAPTURE(l);
            CHECK(neu >= 1);
            CHECK(neu <= 3);
        }
        // Die drei Tarnfarben aus M2 gibt es über das Waffenlevel.
        for (const char* tarn : {"tarn_oliv", "tarn_sand", "tarn_stadt"}) CHECK(level.count(tarn) == 1);
    }
}

TEST_CASE("Fortschritt: Spielerlevel schaltet Waffen, Rauchgranate, Perk-Plätze und Anhänger frei") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    CHECK(waffeFrei(w, f, STURM));
    CHECK(waffeFrei(w, f, PISTOLE));
    CHECK_FALSE(waffeFrei(w, f, MP));
    CHECK_FALSE(waffeFrei(w, f, SCHROT));
    CHECK_FALSE(rauchFrei(w, f));
    CHECK(perkPlaetze(w, f) == 1);
    CHECK_FALSE(teilFrei(w, f, STURM, "anhaenger"));
    // Spielerlevel 100: alles frei.
    f.spielerXp = xpFuerSpielerlevel(w, 100);
    CHECK(spielerLevel(w.fortschritt, f.spielerXp).level == 100);
    CHECK(spielerLevel(w.fortschritt, f.spielerXp).hoechstes);
    CHECK(waffeFrei(w, f, MP));
    CHECK(waffeFrei(w, f, SCHROT));
    CHECK(rauchFrei(w, f));
    CHECK(perkPlaetze(w, f) == PERK_PLAETZE);
    for (const PerkWerte& p : w.perks) CHECK(perkFrei(w, f, p.id));
    for (const char* a : {"anhaenger", "anhaenger_marke", "anhaenger_wuerfel", "anhaenger_stern"}) CHECK(teilFrei(w, f, MP, a));
    // Genau an der Grenze: MP ab ihrem Level, eins darunter noch nicht.
    const int mpAb = w.fortschritt.waffeAbLevel[static_cast<std::size_t>(MP)];
    f.spielerXp = xpFuerSpielerlevel(w, mpAb) - 1;
    CHECK_FALSE(waffeFrei(w, f, MP));
    f.spielerXp += 1;
    CHECK(waffeFrei(w, f, MP));
}

TEST_CASE("Fortschritt: Level aus XP, mit XP im Level und bis zum nächsten") {
    FortschrittWerte fw;
    fw.waffenXp = {100, 300, 600};
    CHECK(waffenLevel(fw, 0).level == 1);
    CHECK(waffenLevel(fw, 0).xpFuersLevel == 100);
    CHECK(waffenLevel(fw, 99).level == 1);
    CHECK(waffenLevel(fw, 100).level == 2);
    CHECK(waffenLevel(fw, 250).xpImLevel == 150);
    CHECK(waffenLevel(fw, 250).xpFuersLevel == 200);
    CHECK(waffenLevel(fw, 600).level == 4);
    CHECK(waffenLevel(fw, 600).hoechstes);
    CHECK(waffenLevel(fw, 99999).level == 4);
}

// ---------------------------------------------------------------------------
// Gesperrt und wirksam
// ---------------------------------------------------------------------------

TEST_CASE("Fortschritt: Neuanfang - gesperrte Teile, Waffe, Rauchgranate und Perks werden weggelassen") {
    const Werte& w = *grundwerte();
    // Ammars Bau vor M4b: Schrotflinte als Primärwaffe, Rauchgranate, viele Teile.
    const std::string alt =
        "primaer=schrotflinte;taktisch=rauch;sturmgewehr:optik=waermebild,muendung=kompensator,lauf=lauf_lang,unterlauf="
        "granatwerfer,magazin=magazin_trommel,schaft=schaft_schwer,griff=griff_ergonomisch,seitenschiene=laser,abzug="
        "match_abzug,umbau_kit=kaliber_umbau,kosmetik=tarn_sand;schrotflinte:optik=rotpunkt,muendung=choke_eng;pistole:"
        "optik=rotpunkt,muendung=schalldaempfer,magazin=magazin_trommel,griff=griffband";
    Loadout wunsch = loadoutAusText(alt);
    CHECK(bereinige(wunsch, w) == 0);
    Fortschritt f; // Spielerlevel 1, alle Waffen auf Level 1
    const Loadout l = wirksamesLoadout(wunsch, w, &f);
    CHECK(l.primaer == STURM); // die Schrotflinte ist noch gesperrt
    CHECK_FALSE(l.rauch);      // die Rauchgranate auch
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        for (const std::string& teil : l.baue[static_cast<std::size_t>(k)].teil) {
            CAPTURE(teil);
            if (!teil.empty()) CHECK(teilFrei(w, f, static_cast<WaffenKlasse>(k), teil));
        }
    }
    CHECK(l.bauVon(PISTOLE).in(Slot::Griff) == "griffband"); // Level-1-Teil bleibt dran
    CHECK(l.bauVon(PISTOLE).in(Slot::Muendung).empty());
    // Mit allem frei bleibt alles dran.
    f.spielerXp = xpFuerSpielerlevel(w, 100);
    for (WaffenFortschritt& wf : f.waffen) wf.xp = xpFuerWaffenlevel(w, 20);
    CHECK(wirksamesLoadout(wunsch, w, &f) == wunsch);
    // Ohne Fortschritt (Sandkasten): alles, wie es ist.
    Fortschritt neu;
    CHECK(wirksamesLoadout(wunsch, w, nullptr) == wunsch);
    (void)neu;
}

TEST_CASE("Fortschritt: Perks im Loadout (Text, Bereinigen, Plätze und Sperren)") {
    const Werte& w = *grundwerte();
    // Seit M5d (Schritt 16.4) gehört jeder Perk fest zu einem Platz: Zäh und Leisetreter sind beide „Überleben“
    // (Platz 3). Ein altes Loadout mit beiden behält den ersten.
    Loadout l = loadoutAusText("primaer=mp;perks=zaeh,leisetreter,zaeh,gibtesnicht;mp:optik=holo");
    CHECK(l.perks[0] == "zaeh"); // direkt nach dem Lesen: Reihenfolge des Textes
    CHECK(bereinige(l, w) == 2); // Leisetreter (derselbe Platz) und das doppelte Zäh (der vierte passt gar nicht erst hinein)
    CHECK(l.perks[0].empty());
    CHECK(l.perks[1].empty());
    CHECK(l.perks[2] == "zaeh");
    CHECK(alsText(l) == "primaer=mp;perks=zaeh;mp:optik=holo");
    Loadout wieder = loadoutAusText(alsText(l));
    bereinige(wieder, w);
    CHECK(wieder == l);
    // Ohne Perks steht nichts davon im Text (alte Aufnahmen und Bauten bleiben gleich).
    CHECK(alsText(loadoutAusText("primaer=mp;mp:optik=holo")) == "primaer=mp;mp:optik=holo");
    // Level 1: ein Platz, nur die beiden Start-Perks.
    Fortschritt f;
    Loadout drei = loadoutAusText("perks=zaeh,schnelle_haende,sprintreflex");
    bereinige(drei, w);
    const Loadout wirksam = wirksamesLoadout(drei, w, &f);
    int anzahl = 0;
    for (const std::string& p : wirksam.perks) anzahl += p.empty() ? 0 : 1;
    CHECK(anzahl == 1);
    CHECK(perkFrei(w, f, wirksam.perks[0]));
}

TEST_CASE("Perk-Plätze (M5d, Schritt 16.4): jeder Perk hat seinen Platz, je Platz genau einer") {
    const Werte& w = *grundwerte();
    // Die Aufteilung aus PLAN.md (Klärung 4).
    const char* const TEMPO[] = {"schnelle_haende", "sprintreflex", "plattenprofi"};
    // (Seit dem 24.11.2026 hat „Ausrüstung“ einen vierten Perk: „Waffenmeister“.)
    const char* const AUSRUESTUNG[] = {"granatenguertel", "munitionsgurt", "pluenderer", "waffenmeister"};
    const char* const UEBERLEBEN[] = {"zaeh", "sanitaeter", "schwere_weste", "leisetreter"};
    REQUIRE(w.perks.size() == 11);
    // Jeder Perk gehört in genau einen der drei Plätze.
    for (const PerkWerte& p : w.perks) {
        CAPTURE(p.id);
        CHECK(p.platz >= 1);
        CHECK(p.platz <= 3);
    }
    for (const char* id : TEMPO) {
        REQUIRE(findePerk(w, id));
        CHECK(findePerk(w, id)->platz == 1);
    }
    for (const char* id : AUSRUESTUNG) {
        REQUIRE(findePerk(w, id));
        CHECK(findePerk(w, id)->platz == 2);
    }
    for (const char* id : UEBERLEBEN) CHECK(findePerk(w, id)->platz == 3);
    CHECK(std::string(perkPlatzName(0)) == "Tempo");
    CHECK(std::string(perkPlatzName(1)) == "Ausrüstung");
    CHECK(std::string(perkPlatzName(2)) == "Überleben");

    // Ein Perk passt nur in seinen eigenen Platz.
    CHECK(perkPasstInPlatz(w, "sprintreflex", 0));
    CHECK_FALSE(perkPasstInPlatz(w, "sprintreflex", 1));
    CHECK_FALSE(perkPasstInPlatz(w, "sprintreflex", 2));
    CHECK(perkPasstInPlatz(w, "pluenderer", 1));
    CHECK_FALSE(perkPasstInPlatz(w, "pluenderer", 0));
    CHECK(perkPasstInPlatz(w, "schwere_weste", 2));
    CHECK_FALSE(perkPasstInPlatz(w, "gibtesnicht", 0));

    // Falscher Platz wird abgelehnt: Wer einen Perk von Hand in einen fremden Platz schreibt, bekommt ihn dort nicht.
    Loadout falsch;
    falsch.perks = {"zaeh", "sprintreflex", "pluenderer"}; // alle drei im falschen Platz
    CHECK(bereinige(falsch, w) == 0);                      // keiner fällt weg, aber jeder rückt auf seinen Platz
    CHECK(falsch.perks[0] == "sprintreflex");
    CHECK(falsch.perks[1] == "pluenderer");
    CHECK(falsch.perks[2] == "zaeh");

    // Altes Loadout mit zwei Perks aus derselben Gruppe: Der erste bleibt (PLAN.md, 16.4).
    Loadout alt = loadoutAusText("perks=schnelle_haende,plattenprofi");
    CHECK(bereinige(alt, w) == 1);
    CHECK(alt.perks[0] == "schnelle_haende");
    CHECK(alt.perks[1].empty());
    CHECK(alt.perks[2].empty());
    Loadout alt3 = loadoutAusText("perks=pluenderer,munitionsgurt,granatenguertel");
    CHECK(bereinige(alt3, w) == 2);
    CHECK(alt3.perks[0].empty());
    CHECK(alt3.perks[1] == "pluenderer");
    CHECK(alt3.perks[2].empty());

    // Die Wirkung zählt je Platz höchstens einen Perk, auch wenn das Loadout nicht bereinigt ankommt.
    Loadout roh = loadoutAusText("perks=schnelle_haende,plattenprofi,sprintreflex");
    const PerkWirkung wirkung = perkWirkung(w, roh);
    CHECK(wirkung.nachladeFaktor == doctest::Approx(0.75f)); // Schnelle Hände wirkt
    CHECK(wirkung.platteFaktor == doctest::Approx(1.0f));    // Plattenprofi nicht (derselbe Platz)
    CHECK(wirkung.sprintZuSchussFaktor == doctest::Approx(1.0f));
    Loadout gut = loadoutAusText("perks=schnelle_haende,granatenguertel,schwere_weste");
    bereinige(gut, w);
    const PerkWirkung alle = perkWirkung(w, gut);
    CHECK(alle.nachladeFaktor == doctest::Approx(0.75f));
    CHECK(alle.splitterGranaten == 1);
    CHECK(alle.westenPlatten == 1);
    CHECK(alle.aufhebenFaktor == doctest::Approx(1.0f));

    // Perk „Sanitäter“ (Platz 3 „Überleben“) halbiert die Aufhebezeit im Koop.
    CHECK(perkPasstInPlatz(w, "sanitaeter", 2));
    CHECK_FALSE(perkPasstInPlatz(w, "sanitaeter", 0));
    Loadout mitSani = loadoutAusText("perks=sanitaeter");
    bereinige(mitSani, w);
    CHECK(mitSani.perks[2] == "sanitaeter");
    CHECK(perkWirkung(w, mitSani).aufhebenFaktor == doctest::Approx(0.50f));

    // Die Plätze 2 und 3 kommen über das Spielerlevel (fortschritt.toml: 5 und 10, seit dem 24.11.2026).
    Fortschritt f;
    CHECK(perkPlatzFrei(w, f, 0));
    CHECK_FALSE(perkPlatzFrei(w, f, 1));
    CHECK_FALSE(perkPlatzFrei(w, f, 2));
    CHECK_FALSE(perkPlatzFrei(w, f, 3));
    // Level 1: Ein Perk aus Platz 3 zählt nicht, auch wenn er der einzige ist (sein Platz ist noch zu).
    Loadout nurDrei = loadoutAusText("perks=leisetreter");
    bereinige(nurDrei, w);
    const Loadout w1 = wirksamesLoadout(nurDrei, w, &f);
    CHECK(w1.perks[0].empty());
    CHECK(w1.perks[1].empty());
    CHECK(w1.perks[2].empty());
    // Ohne Spielstand (Sandkasten) bleibt alles.
    CHECK(wirksamesLoadout(gut, w, nullptr) == gut);

    // Perks ohne `platz` (alte perks.toml) passen weiter in jeden Platz.
    Werte ohne = w;
    for (PerkWerte& p : ohne.perks) p.platz = 0;
    Loadout frei = loadoutAusText("perks=zaeh,leisetreter,zaeh");
    CHECK(bereinige(frei, ohne) == 1);
    CHECK(frei.perks[0] == "zaeh");
    CHECK(frei.perks[1] == "leisetreter");
    CHECK(frei.perks[2].empty());
    CHECK(perkPasstInPlatz(ohne, "zaeh", 0));
}

TEST_CASE("Zähler für Auswertung und Statistik (M5d, Schritt 16): Buchen, Speichern, alte Spielstände") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    // Kopfschuss-Kills je Waffe.
    FortschrittsEreignis kill;
    kill.art = FortschrittsEreignis::Art::Kill;
    kill.quelle = KillQuelle::Waffe;
    kill.waffe = static_cast<int>(WaffenKlasse::Mp);
    kill.xp = 10;
    kill.kopf = true;
    bucheEreignis(f, w, kill);
    kill.kopf = false;
    bucheEreignis(f, w, kill);
    CHECK(f.waffe(WaffenKlasse::Mp).kills == 2);
    CHECK(f.waffe(WaffenKlasse::Mp).kopfKills == 1);
    CHECK(f.waffe(WaffenKlasse::Sturmgewehr).kopfKills == 0);

    // Rundenende: Schüsse und Treffer je Waffe, Bestwerte.
    AnzeigeZustand runde;
    runde.kills = 17;
    runde.laengsterTreffer = 118.4f;
    runde.schadenSumme = 2345.0f;
    runde.waffen[static_cast<std::size_t>(WaffenKlasse::Mp)] = {200, 96};
    runde.waffen[static_cast<std::size_t>(WaffenKlasse::Pistole)] = {12, 5};
    bucheRundenEnde(f, 6, 300.0f, runde);
    CHECK(f.statistik.runden == 1);
    CHECK(f.statistik.besteWelle == 6);
    CHECK(f.statistik.besteKills == 17);
    CHECK(f.statistik.laengsterTreffer == doctest::Approx(118.4f));
    CHECK(f.waffe(WaffenKlasse::Mp).schuesse == 200);
    CHECK(f.waffe(WaffenKlasse::Mp).treffer == 96);
    CHECK(f.waffe(WaffenKlasse::Pistole).schuesse == 12);
    // Eine schwächere Runde senkt die Bestwerte nicht, die Schüsse zählen weiter.
    AnzeigeZustand zweite;
    zweite.kills = 3;
    zweite.laengsterTreffer = 20.0f;
    zweite.waffen[static_cast<std::size_t>(WaffenKlasse::Mp)] = {50, 10};
    bucheRundenEnde(f, 2, 60.0f, zweite);
    CHECK(f.statistik.besteKills == 17);
    CHECK(f.statistik.laengsterTreffer == doctest::Approx(118.4f));
    CHECK(f.waffe(WaffenKlasse::Mp).schuesse == 250);
    CHECK(f.waffe(WaffenKlasse::Mp).treffer == 106);

    // Speichern und Laden.
    f.neu = {"mp:holo", "perk:zaeh"};
    Fortschritt gelesen;
    std::string fehler;
    REQUIRE(fortschrittAusText(alsText(f), &gelesen, &fehler));
    CHECK(gelesen.waffe(WaffenKlasse::Mp).kopfKills == 1);
    CHECK(gelesen.waffe(WaffenKlasse::Mp).schuesse == 250);
    CHECK(gelesen.waffe(WaffenKlasse::Mp).treffer == 106);
    CHECK(gelesen.statistik.besteKills == 17);
    CHECK(gelesen.statistik.laengsterTreffer == doctest::Approx(118.4f));
    CHECK(gelesen.neu == f.neu);

    // Ein alter Spielstand (ohne die neuen Felder) wird weiter gelesen; die neuen Zähler beginnen bei 0.
    const std::string alt =
        "version = 1\nspieler_xp = 9250\nsaat = 5\n"
        "[waffen.mp]\nxp = 700\nkills = 31\ntarnmuster = [\"tarn_wald\"]\n"
        "[statistik]\nrunden = 4\nkills = 80\nkopfschuesse = 12\nbeste_welle = 7\nspielzeit_sekunden = 1234.5\nbeste_serie = 4\n"
        "[statistik.medaillen]\nweitschuss = 2\n";
    Fortschritt altGelesen;
    REQUIRE(fortschrittAusText(alt, &altGelesen, &fehler));
    CHECK(altGelesen.spielerXp == 9250);
    CHECK(altGelesen.waffe(WaffenKlasse::Mp).kills == 31);
    CHECK(altGelesen.waffe(WaffenKlasse::Mp).kopfKills == 0);
    CHECK(altGelesen.waffe(WaffenKlasse::Mp).killsVorKopfzaehlung == 31); // die alten Kills zählen nicht für die Quote
    CHECK(gelesen.waffe(WaffenKlasse::Mp).killsVorKopfzaehlung == 0);
    CHECK(altGelesen.waffe(WaffenKlasse::Mp).schuesse == 0);
    CHECK(altGelesen.waffe(WaffenKlasse::Mp).treffer == 0);
    CHECK(altGelesen.statistik.besteWelle == 7);
    CHECK(altGelesen.statistik.besteKills == 0);
    CHECK(altGelesen.statistik.laengsterTreffer == doctest::Approx(0.0f));
    CHECK(altGelesen.statistik.medaillen[static_cast<std::size_t>(Medaille::Weitschuss)] == 2);
    CHECK(altGelesen.neu.empty()); // nichts schon Freigeschaltetes gilt nachträglich als „neu“
}

TEST_CASE("Marke NEU (M5d, Schritt 16.3): nur frisch Freigeschaltetes, verschwindet nach dem Ansehen") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    CHECK(f.neu.empty());
    // Genug XP mit der MP für mehrere Waffenlevel: Die Teile dieser Level sind danach „neu“.
    FortschrittsEreignis kill;
    kill.art = FortschrittsEreignis::Art::Kill;
    kill.quelle = KillQuelle::Waffe;
    kill.waffe = static_cast<int>(WaffenKlasse::Sturmgewehr);
    kill.xp = 100;
    for (int i = 0; i < 60; ++i) bucheEreignis(f, w, kill);
    const int level = waffenLevel(w.fortschritt, f.waffe(WaffenKlasse::Sturmgewehr).xp).level;
    REQUIRE(level >= 2);
    int erwartet = 0;
    for (const auto& [teil, ab] : w.fortschritt.teilAbLevel[static_cast<std::size_t>(WaffenKlasse::Sturmgewehr)]) {
        if (ab >= 2 && ab <= level) {
            ++erwartet;
            CHECK(istNeu(f, neuSchluessel(WaffenKlasse::Sturmgewehr, teil)));
        } else {
            CHECK_FALSE(istNeu(f, neuSchluessel(WaffenKlasse::Sturmgewehr, teil))); // von Anfang an frei oder noch gesperrt
        }
    }
    CHECK(erwartet > 0);
    // Ansehen nimmt die Marke weg, genau einmal.
    const std::string erster = f.neu.front();
    CHECK(nimmNeu(f, erster));
    CHECK_FALSE(istNeu(f, erster));
    CHECK_FALSE(nimmNeu(f, erster));
}

TEST_CASE("Fast geschafft (M5d, Schritt 16.5): das nächste Ziel steht vorn") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    // Neuer Spielstand: Es gibt immer das nächste Spielerlevel.
    std::vector<NaechstesZiel> ziele = naechsteZiele(f, w, 3);
    REQUIRE_FALSE(ziele.empty());
    bool hatSpieler = false;
    for (const NaechstesZiel& z : ziele) hatSpieler = hatSpieler || z.art == NaechstesZiel::Art::SpielerLevel;
    CHECK(hatSpieler);
    for (std::size_t i = 1; i < ziele.size(); ++i) CHECK(ziele[i - 1].anteil >= ziele[i].anteil);

    // Kurz vor dem nächsten Spielerlevel: Dieses Ziel steht ganz vorn, mit den fehlenden XP im Text.
    const LevelStand eins = spielerLevel(w.fortschritt, 0);
    REQUIRE(eins.xpFuersLevel > 10);
    f.spielerXp = eins.xpFuersLevel - 7;
    ziele = naechsteZiele(f, w, 3);
    REQUIRE_FALSE(ziele.empty());
    CHECK(ziele.front().art == NaechstesZiel::Art::SpielerLevel);
    CHECK(ziele.front().fehlt == 7);
    CHECK(ziele.front().text == "7 XP bis Spielerlevel 2");

    // Ein Tarnmuster, dem nur noch ein Kill fehlt, schlägt alles andere.
    const TarnAufgabe* erste = nullptr;
    for (const TarnAufgabe& t : w.fortschritt.tarnmuster) {
        if (!t.goldAlle && t.nach.empty() && t.art == AufgabenArt::Kills && !erste) erste = &t;
    }
    REQUIRE(erste);
    Fortschritt g;
    g.waffe(WaffenKlasse::Sturmgewehr).kills = erste->anzahl - 1;
    g.waffe(WaffenKlasse::Sturmgewehr).tarnStand.push_back({erste->teil, erste->anzahl - 1});
    ziele = naechsteZiele(g, w, 3);
    REQUIRE_FALSE(ziele.empty());
    CHECK(ziele.front().art == NaechstesZiel::Art::Tarnmuster);
    CHECK(ziele.front().fehlt == 1);
    CHECK(ziele.front().waffe == static_cast<int>(WaffenKlasse::Sturmgewehr));
    CHECK(ziele.front().text.rfind("Nur noch 1 Kill bis ", 0) == 0);
    // Höchstens so viele, wie verlangt.
    CHECK(naechsteZiele(g, w, 2).size() <= 2);
}

// ---------------------------------------------------------------------------
// Buchen: XP, Level, Meldungen
// ---------------------------------------------------------------------------

TEST_CASE("Fortschritt: Kill mit Waffe gibt Spieler- und Waffen-XP, Granate und Messer nur Spieler-XP") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    bucheEreignis(f, w, kill(static_cast<int>(MP), true, GegnerTyp::Soldat, KillQuelle::Waffe, 150));
    CHECK(f.spielerXp == 150);
    CHECK(f.waffe(MP).xp == 150);
    CHECK(f.waffe(STURM).xp == 0);
    bucheEreignis(f, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Granate, 100));
    bucheEreignis(f, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Messer, 100));
    bucheEreignis(f, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Fass, 100));
    CHECK(f.spielerXp == 450);
    CHECK(f.waffe(MP).xp == 150);
    CHECK(f.statistik.kills == 4);
    CHECK(f.statistik.kopfschuesse == 1);
    FortschrittsEreignis bonus;
    bonus.art = FortschrittsEreignis::Art::Zwischenziel;
    bonus.xp = 500;
    bucheEreignis(f, w, bonus);
    CHECK(f.spielerXp == 950);
}

TEST_CASE("Fortschritt: Levelaufstieg meldet die neuen Teile, z. B. 'Waffe Level 2 - neu: ...'") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    const int bisLevel2 = xpFuerWaffenlevel(w, 2);
    const std::vector<FortschrittsMeldung> m = bucheEreignis(f, w, kill(static_cast<int>(STURM), false, GegnerTyp::Soldat, KillQuelle::Waffe, bisLevel2));
    bool waffenMeldung = false;
    for (const FortschrittsMeldung& meldung : m) {
        if (meldung.art != FortschrittsMeldung::Art::WaffenLevel) continue;
        waffenMeldung = true;
        CHECK(meldung.level == 2);
        CHECK(meldung.text.find(w.sturmgewehr.name + " Level 2") == 0);
        // Alle Teile von Level 2 stehen im Text.
        for (const auto& [teil, ab] : w.fortschritt.teilAbLevel[static_cast<std::size_t>(STURM)]) {
            if (ab == 2) CHECK(meldung.text.find(findeAttachment(w, teil, STURM)->name) != std::string::npos);
        }
    }
    CHECK(waffenMeldung);
    // Spielerlevel bis zur MP: Die Meldung nennt die MP.
    const int mpAb = w.fortschritt.waffeAbLevel[static_cast<std::size_t>(MP)];
    Fortschritt g;
    g.spielerXp = xpFuerSpielerlevel(w, mpAb) - 1;
    const std::vector<FortschrittsMeldung> m2 = bucheEreignis(g, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Messer, 1));
    REQUIRE(m2.size() >= 1);
    CHECK(m2[0].art == FortschrittsMeldung::Art::SpielerLevel);
    CHECK(m2[0].text.find(w.mp.name) != std::string::npos);
    // Viele XP auf einmal: jede Stufe bekommt eine eigene Meldung.
    Fortschritt h;
    const std::vector<FortschrittsMeldung> m3 = bucheEreignis(h, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Messer, xpFuerSpielerlevel(w, 4)));
    int stufen = 0;
    for (const FortschrittsMeldung& meldung : m3) stufen += meldung.art == FortschrittsMeldung::Art::SpielerLevel ? 1 : 0;
    CHECK(stufen == 3);
}

// ---------------------------------------------------------------------------
// Tarnmuster
// ---------------------------------------------------------------------------

TEST_CASE("Tarnmuster: Flecktarn, Tigerstreifen, Digital, dann Gold, und Diamant für Gold an allen Waffen") {
    const Werte& w = *grundwerte();
    const FortschrittWerte& fw = w.fortschritt;
    auto aufgabe = [&](const char* id) {
        for (const TarnAufgabe& t : fw.tarnmuster) {
            if (t.teil == id) return t;
        }
        FAIL("Tarnmuster fehlt: " << id);
        return TarnAufgabe{};
    };
    const int kills = aufgabe("tarn_flecken").anzahl, kopf = aufgabe("tarn_tiger").anzahl;
    const int gepanzerte = aufgabe("tarn_digital").anzahl, gold = aufgabe("tarn_gold").anzahl;
    Fortschritt f;
    const int m = static_cast<int>(MP);
    CHECK_FALSE(teilFrei(w, f, MP, "tarn_flecken"));
    CHECK(sperrGrund(w, f, MP, "tarn_flecken").find("(0/" + std::to_string(kills) + ")") != std::string::npos);
    // Kopfschüsse vor dem Gold zählen nicht fürs Gold.
    for (int i = 0; i < kills - 1; ++i) bucheEreignis(f, w, kill(m, i < kopf));
    CHECK_FALSE(teilFrei(w, f, MP, "tarn_flecken"));
    CHECK(teilFrei(w, f, MP, "tarn_tiger") == (kills - 1 >= kopf));
    const std::vector<FortschrittsMeldung> meldungen = bucheEreignis(f, w, kill(m));
    CHECK(teilFrei(w, f, MP, "tarn_flecken"));
    bool gemeldet = false;
    for (const FortschrittsMeldung& meldung : meldungen) gemeldet = gemeldet || meldung.art == FortschrittsMeldung::Art::Tarnmuster;
    CHECK(gemeldet);
    CHECK_FALSE(teilFrei(w, f, STURM, "tarn_flecken")); // gilt nur für diese Waffe
    for (int i = 0; i < kopf; ++i) bucheEreignis(f, w, kill(m, true));
    CHECK(teilFrei(w, f, MP, "tarn_tiger"));
    CHECK(sperrGrund(w, f, MP, "tarn_gold").find("erst") == 0); // Digital fehlt noch
    for (int i = 0; i < gepanzerte; ++i) bucheEreignis(f, w, kill(m, false, GegnerTyp::Gepanzerter));
    CHECK(teilFrei(w, f, MP, "tarn_digital"));
    CHECK_FALSE(teilFrei(w, f, MP, "tarn_gold"));
    for (int i = 0; i < gold - 1; ++i) bucheEreignis(f, w, kill(m, true));
    CHECK_FALSE(teilFrei(w, f, MP, "tarn_gold"));
    bucheEreignis(f, w, kill(m, true));
    CHECK(teilFrei(w, f, MP, "tarn_gold"));
    // Diamant: erst, wenn alle Waffen Gold haben (alle 17 Waffen).
    CHECK_FALSE(teilFrei(w, f, MP, "tarn_diamant"));
    REQUIRE(WAFFEN_ANZAHL == 17);
    const WaffenKlasse GL = WaffenKlasse::Granatwerfer;
    const std::string von = "/" + std::to_string(WAFFEN_ANZAHL) + ")";
    CHECK(sperrGrund(w, f, MP, "tarn_diamant").find("(1" + von) != std::string::npos);
    // Gold an den übrigen Waffen außer Pistole und Granatwerfer reicht noch nicht.
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse k = static_cast<WaffenKlasse>(i);
        if (k == MP || k == PISTOLE || k == GL) continue;
        f.waffe(k).tarnFrei = {"tarn_flecken", "tarn_tiger", "tarn_digital", "tarn_gold"};
    }
    f.waffe(PISTOLE).tarnFrei = {"tarn_flecken", "tarn_tiger", "tarn_digital"};
    f.waffe(PISTOLE).tarnStand = {{"tarn_gold", gold - 1}};
    CHECK(sperrGrund(w, f, MP, "tarn_diamant").find("(" + std::to_string(WAFFEN_ANZAHL - 2) + von) != std::string::npos);
    bucheEreignis(f, w, kill(static_cast<int>(PISTOLE), true));
    CHECK(teilFrei(w, f, PISTOLE, "tarn_gold"));
    CHECK(sperrGrund(w, f, MP, "tarn_diamant").find("(" + std::to_string(WAFFEN_ANZAHL - 1) + von) != std::string::npos);
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) CHECK_FALSE(teilFrei(w, f, static_cast<WaffenKlasse>(k), "tarn_diamant"));
    // Die letzte Waffe ist der Granatwerfer: Seinem Gold fehlt noch ein Treffer.
    f.waffe(GL).tarnFrei = {"tarn_flecken", "tarn_tiger", "tarn_digital"};
    f.waffe(GL).tarnStand = {{"tarn_gold", gold - 1}};
    bucheEreignis(f, w, kill(static_cast<int>(GL), true));
    CHECK(teilFrei(w, f, GL, "tarn_gold"));
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        CAPTURE(k);
        CHECK(teilFrei(w, f, static_cast<WaffenKlasse>(k), "tarn_diamant"));
    }
}

TEST_CASE("Skins: 39 Skins in 5 Kategorien, Spielerlevel-Skins, neue Herausforderungen und Dunkle Materie") {
    const Werte& w = *grundwerte();
    const FortschrittWerte& fw = w.fortschritt;
    REQUIRE(fw.geladen);

    // 1. Alle 5 Skin-Kategorien haben Kennung und Namen.
    CHECK(std::string(skinKategorieKennung(SkinKategorie::Taktik)) == "taktik");
    CHECK(std::string(skinKategorieKennung(SkinKategorie::Design)) == "design");
    CHECK(std::string(skinKategorieKennung(SkinKategorie::Metall)) == "metall");
    CHECK(std::string(skinKategorieKennung(SkinKategorie::Animiert)) == "animiert");
    CHECK(std::string(skinKategorieKennung(SkinKategorie::Reaktiv)) == "reaktiv");
    CHECK(std::string(skinKategorieName(SkinKategorie::Metall)) == "Metall & Kristall");

    // 2. Alle 39 Skins existieren für alle 7 Waffen mit erwarteten Kategorien.
    std::array<int, SKIN_KATEGORIE_ANZAHL> proKat{};
    int skinsAnSturm = 0;
    for (const AttachmentWerte* a : teileFuer(w, STURM)) {
        if (a->slot != Slot::Kosmetik) continue;
        ++skinsAnSturm;
        ++proKat[static_cast<std::size_t>(a->skinKategorie)];
        CHECK_FALSE(a->name.empty());
        CHECK_FALSE(a->beschreibung.empty());
        for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
            CHECK(findeAttachment(w, a->id, static_cast<WaffenKlasse>(k)) != nullptr);
        }
    }
    CHECK(skinsAnSturm == 41);
    CHECK(proKat[static_cast<std::size_t>(SkinKategorie::Taktik)] == 12);
    CHECK(proKat[static_cast<std::size_t>(SkinKategorie::Design)] == 8);
    CHECK(proKat[static_cast<std::size_t>(SkinKategorie::Metall)] == 9);
    CHECK(proKat[static_cast<std::size_t>(SkinKategorie::Animiert)] == 10);
    CHECK(proKat[static_cast<std::size_t>(SkinKategorie::Reaktiv)] == 2);
    const AttachmentWerte* leo = findeAttachment(w, "tarn_leopard", STURM);
    const AttachmentWerte* leoPink = findeAttachment(w, "tarn_leopard_pink", STURM);
    REQUIRE(leo != nullptr);
    REQUIRE(leoPink != nullptr);
    CHECK(leo->muster == TarnMuster::Leopard);
    CHECK(leo->skinKategorie == SkinKategorie::Design);
    CHECK(leoPink->muster == TarnMuster::LeopardPink);
    CHECK(leoPink->skinKategorie == SkinKategorie::Design);

    // 3. [skins_spielerlevel]: 8 Skins, teilAbSpielerlevel, teilAbWaffenlevel, sperrGrund, Meldung & NEU.
    CHECK(fw.skinAbLevel.size() == 8);
    CHECK(teilAbSpielerlevel(w, "tarn_arktis") == 2);
    CHECK(teilAbSpielerlevel(w, "tarn_quecksilber") == 95);
    CHECK(teilAbSpielerlevel(w, "anhaenger") == 10);
    CHECK(teilAbSpielerlevel(w, "tarn_flecken") == 0);
    CHECK(teilAbWaffenlevel(w, STURM, "tarn_arktis") == 0);

    Fortschritt sl;
    CHECK_FALSE(teilFrei(w, sl, STURM, "tarn_arktis"));
    CHECK(sperrGrund(w, sl, STURM, "tarn_arktis") == "ab Spielerlevel 2");
    const std::vector<FortschrittsMeldung> lvl2 =
        bucheEreignis(sl, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Messer, xpFuerSpielerlevel(w, 2)));
    CHECK(teilFrei(w, sl, STURM, "tarn_arktis"));
    CHECK(teilFrei(w, sl, PISTOLE, "tarn_arktis"));
    CHECK(istNeu(sl, neuSchluessel(STURM, "tarn_arktis")));
    bool meldetArktis = false;
    for (const FortschrittsMeldung& m : lvl2) {
        if (m.art == FortschrittsMeldung::Art::SpielerLevel && m.text.find("Arktis") != std::string::npos) meldetArktis = true;
    }
    CHECK(meldetArktis);

    // 4. Neue Herausforderungen: Stürmer, Spezialisten, Infiltrator, Grenadier, Sniper, Juggernaut, Serie, InBewegung.
    auto aufgabe = [&](const char* id) {
        for (const TarnAufgabe& t : fw.tarnmuster) {
            if (t.teil == id) return t;
        }
        FAIL("Tarnmuster fehlt: " << id);
        return TarnAufgabe{};
    };
    Fortschritt f;
    const int m = static_cast<int>(MP);
    // Stürmer -> tarn_warnung
    const int warnungN = aufgabe("tarn_warnung").anzahl;
    for (int i = 0; i < warnungN; ++i) bucheEreignis(f, w, kill(m, false, GegnerTyp::Stuermer));
    CHECK(teilFrei(w, f, MP, "tarn_warnung"));
    // Spezialisten zählen für tarn_damast, Soldat & Stürmer nicht.
    CHECK(sperrGrund(w, f, MP, "tarn_damast").find("(0/") != std::string::npos);
    bucheEreignis(f, w, kill(m, false, GegnerTyp::Soldat));
    CHECK(sperrGrund(w, f, MP, "tarn_damast").find("(0/") != std::string::npos);
    // Infiltrator, Grenadier, Sniper, Juggernaut -> eigene Skins + Spezialisten.
    for (int i = 0; i < aufgabe("tarn_viper").anzahl; ++i) bucheEreignis(f, w, kill(m, false, GegnerTyp::Infiltrator));
    CHECK(teilFrei(w, f, MP, "tarn_viper"));
    for (int i = 0; i < aufgabe("tarn_endzeit").anzahl; ++i) bucheEreignis(f, w, kill(m, false, GegnerTyp::Grenadier));
    CHECK(teilFrei(w, f, MP, "tarn_endzeit"));
    CHECK(teilFrei(w, f, MP, "tarn_damast")); // 10 Infiltrator + 10 Grenadier = 20 Spezialisten!
    for (int i = 0; i < aufgabe("tarn_titan").anzahl; ++i) bucheEreignis(f, w, kill(m, false, GegnerTyp::Sniper));
    CHECK(teilFrei(w, f, MP, "tarn_titan"));
    for (int i = 0; i < aufgabe("tarn_obsidian").anzahl; ++i) bucheEreignis(f, w, kill(m, false, GegnerTyp::Juggernaut));
    CHECK(teilFrei(w, f, MP, "tarn_obsidian"));
    CHECK(teilFrei(w, f, MP, "tarn_smaragd")); // 35 Spezialisten erreicht!

    // Serie -> tarn_marmor (nur mit Waffe und serie >= 2)
    FortschrittsEreignis serieMesser;
    serieMesser.art = FortschrittsEreignis::Art::Serie;
    serieMesser.quelle = KillQuelle::Messer;
    serieMesser.waffe = -1;
    serieMesser.serie = 2;
    bucheEreignis(f, w, serieMesser);
    CHECK(sperrGrund(w, f, MP, "tarn_marmor").find("(0/") != std::string::npos);
    FortschrittsEreignis serieWaffe;
    serieWaffe.art = FortschrittsEreignis::Art::Serie;
    serieWaffe.quelle = KillQuelle::Waffe;
    serieWaffe.waffe = m;
    serieWaffe.serie = 2;
    for (int i = 0; i < aufgabe("tarn_marmor").anzahl; ++i) bucheEreignis(f, w, serieWaffe);
    CHECK(teilFrei(w, f, MP, "tarn_marmor"));
    CHECK_FALSE(teilFrei(w, f, STURM, "tarn_marmor"));

    // InBewegung -> tarn_splatter (nur Medaille::InBewegung mit Waffe)
    FortschrittsEreignis andereMedaille;
    andereMedaille.art = FortschrittsEreignis::Art::Medaille;
    andereMedaille.quelle = KillQuelle::Waffe;
    andereMedaille.waffe = m;
    andereMedaille.medaille = Medaille::Weitschuss;
    bucheEreignis(f, w, andereMedaille);
    CHECK(sperrGrund(w, f, MP, "tarn_splatter").find("(0/") != std::string::npos);
    FortschrittsEreignis bewegtMedaille;
    bewegtMedaille.art = FortschrittsEreignis::Art::Medaille;
    bewegtMedaille.quelle = KillQuelle::Waffe;
    bewegtMedaille.waffe = m;
    bewegtMedaille.medaille = Medaille::InBewegung;
    for (int i = 0; i < aufgabe("tarn_splatter").anzahl; ++i) bucheEreignis(f, w, bewegtMedaille);
    CHECK(teilFrei(w, f, MP, "tarn_splatter"));

    // 5. Dunkle Materie: gold_alle mit mehreren Voraussetzungen ["tarn_gold", "tarn_galaxie"].
    Fortschritt dm;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        dm.waffen[static_cast<std::size_t>(k)].tarnFrei = {"tarn_gold"};
    }
    CHECK_FALSE(teilFrei(w, dm, STURM, "tarn_dunkle_materie"));
    const std::string dmGrund = sperrGrund(w, dm, STURM, "tarn_dunkle_materie");
    CHECK(dmGrund.find("Gold") != std::string::npos);
    CHECK(dmGrund.find("Galaxie") != std::string::npos);
    CHECK(dmGrund.find("(0/" + std::to_string(WAFFEN_ANZAHL) + ")") != std::string::npos);
    for (int k = 0; k < WAFFEN_ANZAHL - 1; ++k) {
        dm.waffen[static_cast<std::size_t>(k)].tarnFrei.push_back("tarn_galaxie");
    }
    CHECK(sperrGrund(w, dm, STURM, "tarn_dunkle_materie")
              .find("(" + std::to_string(WAFFEN_ANZAHL - 1) + "/" + std::to_string(WAFFEN_ANZAHL) + ")") !=
          std::string::npos);
    const int galaxieN = aufgabe("tarn_galaxie").anzahl;
    const WaffenKlasse letzte = static_cast<WaffenKlasse>(WAFFEN_ANZAHL - 1);
    dm.waffe(letzte).tarnStand = {{"tarn_galaxie", galaxieN - 1}};
    bucheEreignis(dm, w, kill(static_cast<int>(letzte)));
    CHECK(teilFrei(w, dm, letzte, "tarn_galaxie"));
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        CHECK(teilFrei(w, dm, static_cast<WaffenKlasse>(k), "tarn_dunkle_materie"));
    }
}

// ---------------------------------------------------------------------------
// Tägliche und wöchentliche Aufgaben
// ---------------------------------------------------------------------------

TEST_CASE("Aufgaben: Kalender - Tag, Montag der Woche, Datum") {
    const int tag = tagNummer(2026, 11, 21); // ein Samstag
    CHECK(datumText(tag) == "21.11.2026");
    CHECK(datumText(montagDerWoche(tag)) == "16.11.2026");
    CHECK(montagDerWoche(tagNummer(2026, 11, 16)) == tagNummer(2026, 11, 16));
    CHECK(montagDerWoche(tagNummer(2026, 11, 22)) == tagNummer(2026, 11, 16)); // Sonntag
    CHECK(montagDerWoche(tagNummer(2026, 11, 23)) == tagNummer(2026, 11, 23));
    CHECK(tagNummer(1970, 1, 1) == 0);
    CHECK(datumText(tagNummer(2028, 2, 29)) == "29.02.2028");
}

TEST_CASE("Aufgaben: je drei, keine doppelt, nur mit freien Waffen; neuer Tag, neue Aufgaben") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    f.saat = 12345;
    const int heute = tagNummer(2026, 11, 21);
    CHECK(aktualisiereAufgaben(f, w, heute));
    CHECK(f.taeglich.size() == static_cast<std::size_t>(w.fortschritt.taeglichAnzahl));
    CHECK(f.woechentlich.size() == static_cast<std::size_t>(w.fortschritt.woechentlichAnzahl));
    std::set<std::string> texte;
    for (const AufgabeStand& a : f.taeglich) {
        texte.insert(aufgabenText(a, w));
        CHECK(a.vorlage.xp > 0);
        if (a.vorlage.art == AufgabenArt::KillsWaffe) CHECK(waffeFrei(w, f, static_cast<WaffenKlasse>(a.vorlage.waffe)));
    }
    CHECK(texte.size() == f.taeglich.size());
    // Gleicher Tag: nichts Neues. Neuer Tag: neue tägliche, gleiche wöchentliche.
    const std::vector<AufgabeStand> woche = f.woechentlich;
    CHECK_FALSE(aktualisiereAufgaben(f, w, heute));
    CHECK(aktualisiereAufgaben(f, w, heute + 1)); // Sonntag
    CHECK(f.woechentlich.size() == woche.size());
    for (std::size_t i = 0; i < woche.size(); ++i) CHECK(aufgabenText(f.woechentlich[i], w) == aufgabenText(woche[i], w));
    // Montag: neue wöchentliche.
    f.woechentlich[0].stand = 3;
    CHECK(aktualisiereAufgaben(f, w, heute + 2));
    for (const AufgabeStand& a : f.woechentlich) CHECK(a.stand == 0);
    // Mit Spielerlevel 1 werden nie Aufgaben für MP oder Schrotflinte gezogen (viele Tage probieren).
    for (int t = 0; t < 200; ++t) {
        aktualisiereAufgaben(f, w, heute + 10 + t);
        for (const AufgabeStand& a : f.taeglich) {
            if (a.vorlage.art == AufgabenArt::KillsWaffe) CHECK(waffeFrei(w, f, static_cast<WaffenKlasse>(a.vorlage.waffe)));
        }
    }
}

TEST_CASE("Aufgaben: zählen mit, sind einmal erledigt und geben Spieler-XP") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    AufgabeStand mp;
    mp.vorlage = {AufgabenArt::KillsWaffe, static_cast<int>(MP), 3, 1500};
    AufgabeStand welle;
    welle.vorlage = {AufgabenArt::Welle, -1, 6, 1500};
    AufgabeStand messer;
    messer.vorlage = {AufgabenArt::Messer, -1, 1, 6000};
    f.taeglich = {mp, welle};
    f.woechentlich = {messer};
    bucheEreignis(f, w, kill(static_cast<int>(STURM)));
    CHECK(f.taeglich[0].stand == 0);
    bucheEreignis(f, w, kill(static_cast<int>(MP)));
    bucheEreignis(f, w, kill(static_cast<int>(MP)));
    CHECK(f.taeglich[0].stand == 2);
    const int vorher = f.spielerXp;
    const std::vector<FortschrittsMeldung> m = bucheEreignis(f, w, kill(static_cast<int>(MP)));
    CHECK(f.taeglich[0].erledigt);
    CHECK(f.spielerXp == vorher + 100 + 1500);
    bool erledigt = false;
    for (const FortschrittsMeldung& meldung : m) erledigt = erledigt || meldung.art == FortschrittsMeldung::Art::Aufgabe;
    CHECK(erledigt);
    bucheEreignis(f, w, kill(static_cast<int>(MP)));
    CHECK(f.taeglich[0].stand == 3); // bleibt erledigt, zählt nicht weiter
    CHECK(f.spielerXp == vorher + 100 + 1500 + 100);
    // Welle: zählt die höchste erreichte Welle.
    FortschrittsEreignis e;
    e.art = FortschrittsEreignis::Art::Welle;
    e.welle = 5;
    bucheEreignis(f, w, e);
    CHECK(f.taeglich[1].stand == 5);
    CHECK_FALSE(f.taeglich[1].erledigt);
    e.welle = 6;
    bucheEreignis(f, w, e);
    CHECK(f.taeglich[1].erledigt);
    CHECK(f.statistik.besteWelle == 6);
    // Messer-Kill erledigt die wöchentliche.
    bucheEreignis(f, w, kill(-1, false, GegnerTyp::Soldat, KillQuelle::Messer));
    CHECK(f.woechentlich[0].erledigt);
}

// ---------------------------------------------------------------------------
// Speicherstand
// ---------------------------------------------------------------------------

TEST_CASE("Speicherstand: Neustart behält alles (Text und zurück, Datei und zurück)") {
    const Werte& w = *grundwerte();
    Fortschritt f;
    f.saat = 987654321;
    f.spielerXp = 12345;
    f.waffe(MP).xp = 777;
    f.waffe(MP).kills = 12;
    f.waffe(MP).tarnFrei = {"tarn_flecken"};
    f.waffe(MP).tarnStand = {{"tarn_tiger", 7}, {"tarn_digital", 2}};
    aktualisiereAufgaben(f, w, tagNummer(2026, 11, 21));
    f.taeglich[0].stand = 1;
    f.woechentlich[1].erledigt = true;
    f.statistik = {3, 99, 20, 8, 1234.5};

    Fortschritt zurueck;
    std::string fehler;
    REQUIRE_MESSAGE(fortschrittAusText(alsText(f), &zurueck, &fehler), fehler);
    CHECK(alsText(zurueck) == alsText(f));
    CHECK(zurueck.waffe(MP).tarnFrei == f.waffe(MP).tarnFrei);
    CHECK(zurueck.taeglich.size() == f.taeglich.size());
    CHECK(zurueck.statistik.spielzeit == doctest::Approx(1234.5));

    const std::string ordner = tmpOrdner("speichern");
    const std::string datei = ordner + "/spielstand.toml";
    bool kaputt = false;
    REQUIRE(speichereFortschritt(f, datei, &kaputt, &fehler));
    const LadeErgebnis e = ladeFortschritt(datei);
    CHECK_FALSE(e.neu);
    CHECK_FALSE(e.ausSicherung);
    CHECK(alsText(e.fortschritt) == alsText(f));
    // Beim zweiten Speichern wird die erste Fassung zur Sicherung.
    Fortschritt g = f;
    g.spielerXp = 20000;
    REQUIRE(speichereFortschritt(g, datei, &kaputt, &fehler));
    CHECK(liesText(sicherungVon(datei)) == alsText(f));
    CHECK(liesText(datei) == alsText(g));
    CHECK_FALSE(std::filesystem::exists(ordner + "/spielstand.neu.toml"));
}

TEST_CASE("Speicherstand: kaputte Datei - die Sicherung wird geladen und bleibt beim nächsten Speichern erhalten") {
    const std::string ordner = tmpOrdner("kaputt");
    const std::string datei = ordner + "/spielstand.toml";
    Fortschritt gut;
    gut.spielerXp = 5000;
    Fortschritt neuer;
    neuer.spielerXp = 6000;
    bool kaputt = false;
    std::string fehler;
    REQUIRE(speichereFortschritt(gut, datei, &kaputt, &fehler));
    REQUIRE(speichereFortschritt(neuer, datei, &kaputt, &fehler)); // Sicherung = gut
    // Der Spielstand wird beschädigt (z. B. Absturz mitten im Schreiben).
    schreibeText(datei, "version = 1\nspieler_xp = 60[[[ kaputt");
    LadeErgebnis e = ladeFortschritt(datei);
    CHECK(e.ausSicherung);
    CHECK(e.hauptKaputt);
    CHECK_FALSE(e.meldung.empty());
    CHECK(e.fortschritt.spielerXp == 5000);
    // Speichern: Die kaputte Datei wandert beiseite, die gute Sicherung bleibt.
    Fortschritt weiter = e.fortschritt;
    weiter.spielerXp = 5100;
    REQUIRE(speichereFortschritt(weiter, datei, &e.hauptKaputt, &fehler));
    CHECK_FALSE(e.hauptKaputt);
    CHECK(liesText(sicherungVon(datei)) == alsText(gut));
    CHECK(liesText(kaputtVon(datei)).find("kaputt") != std::string::npos);
    CHECK(ladeFortschritt(datei).fortschritt.spielerXp == 5100);
    // Ab jetzt wieder normal: Die nächste Fassung schiebt die vorige in die Sicherung.
    Fortschritt danach = weiter;
    danach.spielerXp = 5200;
    REQUIRE(speichereFortschritt(danach, datei, &e.hauptKaputt, &fehler));
    CHECK(liesText(sicherungVon(datei)) == alsText(weiter));
}

TEST_CASE("Speicherstand: alles kaputt oder fehlt - neuer Spielstand, die Dateien bleiben liegen") {
    const std::string ordner = tmpOrdner("leer");
    const std::string datei = ordner + "/spielstand.toml";
    LadeErgebnis e = ladeFortschritt(datei);
    CHECK(e.neu);
    CHECK(e.meldung.empty());
    schreibeText(datei, "das ist kein toml ][");
    schreibeText(sicherungVon(datei), "version = 99\nspieler_xp = 1\n");
    e = ladeFortschritt(datei);
    CHECK(e.neu);
    CHECK(e.hauptKaputt);
    CHECK(e.fortschritt.spielerXp == 0);
    CHECK(std::filesystem::exists(datei)); // nichts gelöscht
    // Nur die Sicherung ist da (Absturz zwischen den Schritten des Speicherns).
    std::filesystem::remove(datei);
    Fortschritt f;
    f.spielerXp = 42;
    schreibeText(sicherungVon(datei), alsText(f));
    e = ladeFortschritt(datei);
    CHECK(e.ausSicherung);
    CHECK(e.fortschritt.spielerXp == 42);
}

// ---------------------------------------------------------------------------
// Im Spiel: Wofür zählt ein Kill? (Spielkern)
// ---------------------------------------------------------------------------

namespace {

Karte leereWellenKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

std::unique_ptr<Spiel> wellenSpiel(const Loadout& l, Karte karte = leereWellenKarte()) {
    auto spiel = std::make_unique<Spiel>(std::move(karte), grundwerte(), 7, l);
    spiel->stoppeWellen();
    spiel->setzeUnverwundbar(true);
    return spiel;
}

// Läuft, bis ein Kill-Ereignis kommt (höchstens so viele Takte).
std::vector<FortschrittsEreignis> laufeBisKill(Spiel& spiel, std::uint32_t tasten, int takte, float gier = 0.0f,
                                                float neigung = 0.0f) {
    for (int t = 0; t < takte; ++t) {
        spiel.schritt({tasten, gier, neigung});
        // Nur die Kills (seit M5a kommen Serien und Medaillen als eigene Einträge dazu).
        std::vector<FortschrittsEreignis> kills;
        for (const FortschrittsEreignis& e : spiel.fortschrittsEreignisse()) {
            if (e.art == FortschrittsEreignis::Art::Kill) kills.push_back(e);
        }
        if (!kills.empty()) return kills;
    }
    return {};
}

} // namespace

TEST_CASE("Kill-Quelle: Waffe in der Hand, Messer, Handgranate, Fass, Granatwerfer und Brand nach dem Waffenwechsel") {
    const Werte& w = *grundwerte();
    // Waffe: Kopfschuss mit der MP aus der Nähe.
    {
        Loadout l;
        l.primaer = MP;
        auto spiel = wellenSpiel(l);
        spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 6.0f}, 0.0f);
        laufe(*spiel, 0, 2);
        const Blick b = zieleAuf(*spiel, {0.0f, 1.62f, 6.0f});
        const auto e = laufeBisKill(*spiel, TASTE_FEUERN, sekunden(3.0f), b.gier, b.neigung);
        REQUIRE(e.size() == 1);
        CHECK(e[0].quelle == KillQuelle::Waffe);
        CHECK(e[0].waffe == static_cast<int>(MP));
        CHECK(e[0].gegner == GegnerTyp::Soldat);
        CHECK(e[0].xp == w.soldat.xpKill + (e[0].kopf ? w.soldat.xpKopfschuss : 0));
    }
    // Messer von hinten.
    {
        auto spiel = wellenSpiel(Loadout{});
        spiel->setzeGegner(GegnerTyp::Stuermer, {0.0f, 0.0f, 1.5f}, 0.0f);
        laufe(*spiel, 0, 2);
        const auto e = laufeBisKill(*spiel, TASTE_MESSER, sekunden(1.5f));
        REQUIRE(e.size() == 1);
        CHECK(e[0].quelle == KillQuelle::Messer);
        CHECK(e[0].waffe == -1);
        CHECK(e[0].gegner == GegnerTyp::Stuermer);
    }
    // Handgranate: zu lange gehalten, geht beim Spieler los; Gegner direkt daneben.
    {
        auto spiel = wellenSpiel(Loadout{});
        spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 1.2f}, 0.0f);
        laufe(*spiel, 0, 2);
        const auto e = laufeBisKill(*spiel, TASTE_GRANATE, sekunden(w.handgranate.zuender + 1.0f));
        REQUIRE(e.size() >= 1);
        CHECK(e[0].quelle == KillQuelle::Granate);
        CHECK(e[0].waffe == -1);
    }
    // Fass: drei Treffer, der Gegner daneben stirbt in der Explosion.
    {
        Karte karte = leereWellenKarte();
        karte.faesser = {{0.0f, 0.0f, 12.0f}};
        auto spiel = wellenSpiel(Loadout{}, karte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {1.2f, 0.0f, 12.5f}, PI);
        const Blick b = zieleAuf(*spiel, {0.0f, 0.45f, 12.0f});
        std::vector<FortschrittsEreignis> e;
        for (int i = 0; i < 6 && e.empty(); ++i) {
            laufe(*spiel, TASTE_ZIELEN, sekunden(0.6f), b.gier, b.neigung);
            // Das Fass kann noch im selben Takt explodieren wie der Schuss.
            e = laufeBisKill(*spiel, TASTE_ZIELEN | TASTE_FEUERN, 1, b.gier, b.neigung);
            if (e.empty()) e = laufeBisKill(*spiel, TASTE_ZIELEN, sekunden(0.6f), b.gier, b.neigung);
        }
        REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
        REQUIRE(e.size() == 1);
        CHECK(e[0].quelle == KillQuelle::Fass);
    }
    // Granatwerfer unter dem Sturmgewehr: zählt für das Sturmgewehr, auch nach dem Wechsel zur Pistole.
    {
        Loadout l;
        l.bauVon(STURM).in(Slot::Unterlauf) = "granatwerfer";
        auto spiel = wellenSpiel(l);
        for (float x : {-1.0f, 0.0f, 1.0f}) spiel->setzeGegner(GegnerTyp::Soldat, {x, 0.0f, 14.0f}, 0.0f);
        laufe(*spiel, TASTE_UNTERLAUF, 1);
        laufe(*spiel, 0, sekunden(0.5f));
        const Blick b = zieleAuf(*spiel, {0.0f, 0.3f, 14.0f});
        spiel->schritt({TASTE_FEUERN, b.gier, b.neigung});
        REQUIRE(spiel->zustand().granaten.size() == 1);
        laufe(*spiel, TASTE_WAFFE_2, 1, b.gier, b.neigung); // gleich zur Pistole
        const auto e = laufeBisKill(*spiel, 0, sekunden(3.0f), b.gier, b.neigung);
        CHECK(spiel->zustand().aktiveWaffe == 1);
        REQUIRE(e.size() >= 1);
        for (const FortschrittsEreignis& k : e) {
            CHECK(k.quelle == KillQuelle::Waffe);
            CHECK(k.waffe == static_cast<int>(STURM));
        }
    }
    // Brandmunition: Der Gegner verbrennt, nachdem schon die Pistole in der Hand ist.
    {
        Loadout l;
        l.bauVon(STURM).in(Slot::Munition) = "brandmunition";
        auto spiel = wellenSpiel(l);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 20.0f}, 0.0f);
        laufe(*spiel, 0, 2);
        const Blick b = zieleAuf(*spiel, {0.0f, 1.0f, 20.0f}); // Bein/Hüfte: wenig Schaden, brennt weiter
        // Einzelne Treffer, bis der Gegner fast tot ist, dann Waffe wechseln.
        std::vector<FortschrittsEreignis> e;
        for (int i = 0; i < 40 && e.empty(); ++i) {
            if (spiel->zustand().soldaten[static_cast<std::size_t>(g)].gesundheit < 35.0f) break;
            spiel->schritt({TASTE_FEUERN, b.gier, b.neigung});
            for (const FortschrittsEreignis& f : spiel->fortschrittsEreignisse()) e.push_back(f);
            laufe(*spiel, 0, 8, b.gier, b.neigung);
        }
        if (e.empty()) {
            laufe(*spiel, TASTE_WAFFE_2, 1, PI, 0.0f); // weg vom Ziel, Pistole
            e = laufeBisKill(*spiel, 0, sekunden(5.0f), PI, 0.0f);
            REQUIRE(e.size() == 1);
            CHECK(spiel->zustand().aktiveWaffe == 1);
        }
        REQUIRE_FALSE(e.empty());
        CHECK(e[0].quelle == KillQuelle::Waffe);
        CHECK(e[0].waffe == static_cast<int>(STURM));
    }
}

TEST_CASE("Kill-Quelle: Wellen melden Beginn und Bonus-XP für den Fortschritt") {
    auto spiel = std::make_unique<Spiel>(leereWellenKarte(), grundwerte(), 7, Loadout{});
    spiel->starteWelle(5);
    // starteWelle läuft außerhalb eines Takts: Die Meldung steht bis zum nächsten Takt da.
    bool welle = false;
    for (const FortschrittsEreignis& e : spiel->fortschrittsEreignisse()) welle = welle || (e.art == FortschrittsEreignis::Art::Welle && e.welle == 5);
    CHECK(welle);
}

TEST_CASE("Kill-Quelle: Serie-Ereignisse melden quelle und waffe für Skin-Herausforderungen") {
    Loadout l;
    l.primaer = MP;
    auto spiel = wellenSpiel(l);
    spiel->setzeGegner(GegnerTyp::Soldat, {-0.4f, 0.0f, 5.0f}, 0.0f);
    spiel->setzeGegner(GegnerTyp::Soldat, {0.4f, 0.0f, 5.0f}, 0.0f);
    laufe(*spiel, 0, 2);
    bool hatSerienWaffe = false;
    for (const Vec3 ziel : {Vec3{-0.4f, 1.50f, 5.0f}, Vec3{0.4f, 1.50f, 5.0f}}) {
        for (int t = 0; t < sekunden(2.0f); ++t) {
            const SpielerZustand& sp = spiel->zustand().spieler;
            const Blick b = zieleAuf(*spiel, ziel);
            spiel->schritt({TASTE_FEUERN, b.gier - sp.rueckstossGier,
                            std::clamp(b.neigung - sp.rueckstossNeigung, -1.4f, 1.4f)});
            bool killDa = false;
            for (const FortschrittsEreignis& e : spiel->fortschrittsEreignisse()) {
                if (e.art == FortschrittsEreignis::Art::Kill) killDa = true;
                if (e.art == FortschrittsEreignis::Art::Serie) {
                    CHECK(e.quelle == KillQuelle::Waffe);
                    CHECK(e.waffe == static_cast<int>(MP));
                    hatSerienWaffe = true;
                }
            }
            if (killDa) break;
        }
    }
    CHECK(hatSerienWaffe);
}

// ---------------------------------------------------------------------------
// Perks im Spiel
// ---------------------------------------------------------------------------

namespace {

Loadout mitPerk(const char* perk, WaffenKlasse primaer = STURM) {
    Loadout l;
    l.primaer = primaer;
    l.perks[0] = perk;
    return l;
}

} // namespace

TEST_CASE("Perks: Schnelle Hände, Sprintreflex, Granatengürtel, Schwere Weste, Munitionsgurt") {
    const Werte& w = *grundwerte();
    auto ohne = wellenSpiel(Loadout{});
    {
        auto spiel = wellenSpiel(mitPerk("schnelle_haende"));
        CHECK(spiel->waffe().nachladezeit == doctest::Approx(ohne->waffe().nachladezeit * (1.0f + findePerk(w, "schnelle_haende")->nachladezeit)));
        CHECK(spiel->waffeImPlatz(1).nachladezeit < ohne->waffeImPlatz(1).nachladezeit); // auch die Pistole
        // Wirklich schneller nachgeladen: ein Schuss, dann R.
        auto zeit = [](Spiel& s) {
            laufe(s, TASTE_FEUERN, 1);
            laufe(s, 0, 10);
            laufe(s, TASTE_NACHLADEN, 1);
            int t = 0;
            while (s.zustand().waffe.laedtNach && t < 600) {
                s.schritt({});
                ++t;
            }
            return t;
        };
        CHECK(zeit(*spiel) < zeit(*ohne));
    }
    {
        auto spiel = wellenSpiel(mitPerk("sprintreflex"));
        CHECK(spiel->waffe().sprintZuSchuss < ohne->waffe().sprintZuSchuss);
    }
    {
        auto spiel = wellenSpiel(mitPerk("granatenguertel"));
        // Wellen-Modus beginnt erst, wenn nicht gestoppt: Ausrüstung zu Beginn prüfen.
        Spiel echt(leereWellenKarte(), grundwerte(), 7, mitPerk("granatenguertel"));
        Spiel normal(leereWellenKarte(), grundwerte(), 7, Loadout{});
        CHECK(echt.zustand().spieler.splitterGranaten == normal.zustand().spieler.splitterGranaten + 1);
        CHECK(echt.zustand().spieler.taktischeGranaten == normal.zustand().spieler.taktischeGranaten + 1);
    }
    {
        Spiel echt(leereWellenKarte(), grundwerte(), 7, mitPerk("schwere_weste"));
        Spiel normal(leereWellenKarte(), grundwerte(), 7, Loadout{});
        CHECK(echt.zustand().spieler.panzerungMax == doctest::Approx(normal.zustand().spieler.panzerungMax + w.panzer.punkteProPlatte));
        CHECK(echt.zustand().spieler.panzerung == doctest::Approx(echt.zustand().spieler.panzerungMax));
    }
    {
        Spiel echt(leereWellenKarte(), grundwerte(), 7, mitPerk("munitionsgurt"));
        Spiel normal(leereWellenKarte(), grundwerte(), 7, Loadout{});
        CHECK(echt.zustand().waffe.reserveMax == normal.zustand().waffe.reserveMax + 2 * normal.zustand().waffe.magazin);
        Spiel schrot(leereWellenKarte(), grundwerte(), 7, mitPerk("munitionsgurt", SCHROT));
        Loadout ohnePerk;
        ohnePerk.primaer = SCHROT;
        Spiel schrotNormal(leereWellenKarte(), grundwerte(), 7, ohnePerk);
        CHECK(schrot.zustand().waffe.reserveMax == schrotNormal.zustand().waffe.reserveMax + findePerk(w, "munitionsgurt")->reservePatronenSchrot);
    }
}

TEST_CASE("Perks: Zäh heilt früher, Plattenprofi setzt schneller ein, Leisetreter, Plünderer") {
    const Werte& w = *grundwerte();
    auto heiltNach = [&](const Loadout& l) {
        auto spiel = wellenSpiel(l);
        spiel->setzeUnverwundbar(false);
        spiel->schadeSpieler(200.0f, {0.0f, 0.0f, 10.0f}); // Panzerung weg, Gesundheit halb
        const float g = spiel->zustand().spieler.gesundheit;
        REQUIRE(g < w.spieler.gesundheitMax);
        int t = 0;
        while (spiel->zustand().spieler.gesundheit <= g && t < 600) {
            spiel->schritt({});
            ++t;
        }
        return t;
    };
    const int normal = heiltNach(Loadout{}), zaeh = heiltNach(mitPerk("zaeh"));
    CHECK(normal == doctest::Approx(sekunden(w.spieler.regenerationVerzoegerung)).epsilon(0.03));
    CHECK(zaeh == doctest::Approx(sekunden(w.spieler.regenerationVerzoegerung * (1.0f + findePerk(w, "zaeh")->regenerationVerzoegerung))).epsilon(0.05));

    auto platteDauert = [&](const Loadout& l) {
        auto spiel = wellenSpiel(l);
        spiel->setzeUnverwundbar(false);
        spiel->schadeSpieler(60.0f, {0.0f, 0.0f, 10.0f});
        const float vorher = spiel->zustand().spieler.panzerung;
        int t = 0;
        while (spiel->zustand().spieler.panzerung <= vorher && t < 600) {
            spiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
            ++t;
        }
        return t;
    };
    CHECK(platteDauert(mitPerk("plattenprofi")) < platteDauert(Loadout{}));

    CHECK(wellenSpiel(mitPerk("leisetreter"))->perks().schrittHoerFaktor == doctest::Approx(0.5f));
    CHECK(wellenSpiel(mitPerk("pluenderer"))->perks().beuteFaktor == doctest::Approx(2.0f));
    // Ohne Perks: alles neutral (ändert nichts am Ablauf alter Aufnahmen).
    const PerkWirkung neutral = wellenSpiel(Loadout{})->perks();
    CHECK(neutral.nachladeFaktor == 1.0f);
    CHECK(neutral.beuteFaktor == 1.0f);
    CHECK(neutral.reserveMagazine == 0);
}

TEST_CASE("Perks: Plünderer - im Mittel doppelt so viel Beute, ohne den Ablauf durcheinanderzubringen") {
    // Viele Gegner per Messer von hinten töten und die Beute zählen (gleiche Saat).
    auto beute = [](const Loadout& l) {
        int stuecke = 0;
        for (int runde = 0; runde < 30; ++runde) {
            auto spiel = std::make_unique<Spiel>(leereWellenKarte(), grundwerte(), 100 + static_cast<std::uint64_t>(runde), l);
            spiel->stoppeWellen();
            spiel->setzeUnverwundbar(true);
            spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 1.5f}, 0.0f);
            laufe(*spiel, 0, 2);
            laufeBisKill(*spiel, TASTE_MESSER, sekunden(1.5f));
            stuecke += static_cast<int>(spiel->zustand().beute.size());
        }
        return stuecke;
    };
    const int normal = beute(Loadout{}), pluenderer = beute(mitPerk("pluenderer"));
    MESSAGE("Beute aus 30 Kills: ohne Perk " << normal << ", mit Plünderer " << pluenderer);
    CHECK(pluenderer > normal);
}

TEST_CASE("Perks: Waffenmeister vergibt Bonus-Munition je Spezialwaffe aus perks.toml") {
    const Werte& w = *grundwerte();
    const PerkWerte* wm = findePerk(w, "waffenmeister");
    REQUIRE(wm != nullptr);

    // 1. Echte werte/perks.toml: Jede Spezialwaffe im 3. Platz bekommt genau ihren konfigurierten Bonus.
    for (WaffenKlasse kl : {WaffenKlasse::Granatwerfer, WaffenKlasse::Armbrust, WaffenKlasse::Rpg}) {
        CAPTURE(waffenKennung(kl));
        Loadout ohne;
        ohne.sekundaer = kl;
        Loadout mit = mitPerk("waffenmeister");
        mit.spezial = kl;

        Spiel spielOhne(leereWellenKarte(), grundwerte(), 11, ohne);
        Spiel spielMit(leereWellenKarte(), grundwerte(), 11, mit);
        const WaffenWerte& gw = w.grundwaffe(kl);
        const int basis = gw.magazin * gw.reserveMagazine;
        CHECK(spielOhne.zustand().waffenPlaetze[1].reserveMax == basis);
        CHECK(spielMit.zustand().waffenPlaetze[2].reserveMax == basis + wm->reserveSpezialFuer(kl));
        CHECK(spielMit.zustand().waffenPlaetze[2].reserve == spielMit.zustand().waffenPlaetze[2].reserveMax);
    }

    // Hilfsfunktion: lädt die echten Dateien aus werte\ und tauscht nur perks.toml gegen einen Test-Text aus.
    auto liesDatei = [](const std::string& pfad) {
        std::ifstream ein(pfad, std::ios::binary);
        REQUIRE(ein.good());
        std::ostringstream out;
        out << ein.rdbuf();
        return out.str();
    };
    const std::string ordner = std::string(MILLY_QUELLORDNER) + "/werte";
    const std::string spielerTxt = liesDatei(ordner + "/spieler.toml");
    const std::string waffenTxt = liesDatei(ordner + "/waffen.toml");
    const std::string gegnerTxt = liesDatei(ordner + "/gegner.toml");
    const std::string attTxt = liesDatei(ordner + "/attachments.toml");
    const std::string wellenTxt = liesDatei(ordner + "/wellen.toml");

    // 2. Eigene Einzelwerte + standard + explizite 0 überschreibt standard + Live-Reload über setzeWerte().
    {
        const std::string perksTxt = R"(
[waffenmeister]
name = "Waffenmeister"
beschreibung = "Test"
platz = 2
ab_spielerlevel = 1
dritter_waffenplatz = true

[waffenmeister.reserve_spezial]
standard = 3
granatwerfer = 9
rpg = 0
)";
        std::string fehler;
        const auto geladen = ladeWerteAusText(spielerTxt, waffenTxt, gegnerTxt, attTxt, &fehler, &wellenTxt, &perksTxt);
        INFO(fehler);
        REQUIRE(geladen.has_value());
        const PerkWerte* p = findePerk(*geladen, "waffenmeister");
        REQUIRE(p != nullptr);
        CHECK(p->reserveSpezialFuer(WaffenKlasse::Granatwerfer) == 9);
        CHECK(p->reserveSpezialFuer(WaffenKlasse::Armbrust) == 3); // nicht genannt -> standard
        CHECK(p->reserveSpezialFuer(WaffenKlasse::Rpg) == 0);      // explizit 0 überschreibt standard

        auto ptr1 = std::make_shared<const Werte>(*geladen);
        Loadout l;
        l.perks[1] = "waffenmeister";
        l.spezial = WaffenKlasse::Rpg;
        Spiel sp(leereWellenKarte(), ptr1, 13, l);
        const int rpgBasis = ptr1->rpg.magazin * ptr1->rpg.reserveMagazine;
        CHECK(sp.zustand().waffenPlaetze[2].reserveMax == rpgBasis);

        // Live-Reload mit höherem RPG-Bonus (rpg = 4) aktualisiert reserveMax & reserve sofort.
        const std::string perksTxt2 = R"(
[waffenmeister]
name = "Waffenmeister"
beschreibung = "Test"
platz = 2
ab_spielerlevel = 1
dritter_waffenplatz = true

[waffenmeister.reserve_spezial]
granatwerfer = 9
armbrust = 5
rpg = 4
)";
        const auto geladen2 = ladeWerteAusText(spielerTxt, waffenTxt, gegnerTxt, attTxt, &fehler, &wellenTxt, &perksTxt2);
        INFO(fehler);
        REQUIRE(geladen2.has_value());
        sp.setzeWerte(std::make_shared<const Werte>(*geladen2));
        CHECK(sp.zustand().waffenPlaetze[2].reserveMax == rpgBasis + 4);
        CHECK(sp.zustand().waffenPlaetze[2].reserve == rpgBasis + 4);
    }

    // 3. Abwärtskompatibilität: einzelne Zahl reserve_spezial = 5 gilt für alle Spezialwaffen.
    {
        const std::string perksTxt = R"(
[waffenmeister]
name = "Waffenmeister"
beschreibung = "Test"
platz = 2
ab_spielerlevel = 1
dritter_waffenplatz = true
reserve_spezial = 5
)";
        std::string fehler;
        const auto geladen = ladeWerteAusText(spielerTxt, waffenTxt, gegnerTxt, attTxt, &fehler, &wellenTxt, &perksTxt);
        INFO(fehler);
        REQUIRE(geladen.has_value());
        const PerkWerte* p = findePerk(*geladen, "waffenmeister");
        REQUIRE(p != nullptr);
        CHECK(p->reserveSpezialFuer(WaffenKlasse::Granatwerfer) == 5);
        CHECK(p->reserveSpezialFuer(WaffenKlasse::Armbrust) == 5);
        CHECK(p->reserveSpezialFuer(WaffenKlasse::Rpg) == 5);
    }

    // 4. Validierung lehnt Nicht-Spezialwaffen und ungültige Werte sauber ab.
    {
        const std::string perksFalschWaffe = R"(
[waffenmeister]
name = "Waffenmeister"
beschreibung = "Test"
platz = 2
ab_spielerlevel = 1
dritter_waffenplatz = true

[waffenmeister.reserve_spezial]
sturmgewehr = 4
)";
        std::string fehler;
        CHECK_FALSE(ladeWerteAusText(spielerTxt, waffenTxt, gegnerTxt, attTxt, &fehler, &wellenTxt, &perksFalschWaffe).has_value());
        CHECK(fehler.find("sturmgewehr") != std::string::npos);

        const std::string perksNegativ = R"(
[waffenmeister]
name = "Waffenmeister"
beschreibung = "Test"
platz = 2
ab_spielerlevel = 1
dritter_waffenplatz = true

[waffenmeister.reserve_spezial]
rpg = -1
)";
        fehler.clear();
        CHECK_FALSE(ladeWerteAusText(spielerTxt, waffenTxt, gegnerTxt, attTxt, &fehler, &wellenTxt, &perksNegativ).has_value());
        CHECK(fehler.find("rpg") != std::string::npos);
    }
}
