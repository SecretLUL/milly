// Tests für Track D (Mega-Update v9+):
// 5 Trophäen-Anhänger (inkl. Alt-Spielstand-Bereinigung) sowie Hardcore-Modus im echten Spiel-Takt
// (HP, Panzerung, Schaden, keine Regeneration, +200 % XP, Friendly Fire, Hardcore-Welle).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace milly;
using namespace testhilfe;

namespace {

FortschrittsEreignis killEvent(GegnerTyp typ, KillQuelle quelle = KillQuelle::Waffe, int waffe = 0, int xp = 100,
                               bool hardcore = false) {
    FortschrittsEreignis e;
    e.art = FortschrittsEreignis::Art::Kill;
    e.gegner = typ;
    e.quelle = quelle;
    e.waffe = quelle == KillQuelle::Waffe ? waffe : -1;
    e.xp = xp;
    e.hardcore = hardcore;
    return e;
}

FortschrittsEreignis welleEvent(int welle, bool hardcore) {
    FortschrittsEreignis e;
    e.art = FortschrittsEreignis::Art::Welle;
    e.welle = welle;
    e.hardcore = hardcore;
    return e;
}

bool hatMeldungArt(const std::vector<FortschrittsMeldung>& liste, FortschrittsMeldung::Art art) {
    return std::any_of(liste.begin(), liste.end(), [&](const FortschrittsMeldung& m) { return m.art == art; });
}

Karte leereWellenKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

} // namespace

TEST_CASE("Trophaeen: Alle 5 Trophaeen-Anhaenger schalten gezielt frei und bleiben beim Speichern erhalten") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    REQUIRE(w.fortschritt.trophaeen.size() == 5);

    Fortschritt f;
    const char* alleIds[5] = {
        "trophaee_juggernaut_helm",
        "trophaee_rotes_fass",
        "trophaee_sniper_patrone",
        "trophaee_bomber_zuender",
        "trophaee_hardcore_schaedel",
    };

    for (const char* id : alleIds) {
        CAPTURE(id);
        CHECK_FALSE(trophaeeFrei(w, f, id));
        CHECK_FALSE(teilFrei(w, f, WaffenKlasse::Sturmgewehr, id));
        CHECK_FALSE(trophaeeSperrGrund(w, f, id).empty());
    }

    // 1. Juggernaut-Helm: 10 Juggernaut-Kills
    for (int i = 0; i < 9; ++i) {
        auto m = bucheEreignis(f, w, killEvent(GegnerTyp::Juggernaut));
        CHECK_FALSE(trophaeeFrei(w, f, "trophaee_juggernaut_helm"));
        CHECK_FALSE(hatMeldungArt(m, FortschrittsMeldung::Art::Trophaee));
    }
    CHECK(trophaeeSperrGrund(w, f, "trophaee_juggernaut_helm").find("9 / 10") != std::string::npos);
    {
        auto m = bucheEreignis(f, w, killEvent(GegnerTyp::Juggernaut));
        CHECK(trophaeeFrei(w, f, "trophaee_juggernaut_helm"));
        CHECK(teilFrei(w, f, WaffenKlasse::Sturmgewehr, "trophaee_juggernaut_helm"));
        CHECK(hatMeldungArt(m, FortschrittsMeldung::Art::Trophaee));
        CHECK(trophaeeSperrGrund(w, f, "trophaee_juggernaut_helm").empty());
    }

    // 2. Rotes Fass: 25 Fass-Kills
    for (int i = 0; i < 24; ++i) bucheEreignis(f, w, killEvent(GegnerTyp::Soldat, KillQuelle::Fass));
    CHECK_FALSE(trophaeeFrei(w, f, "trophaee_rotes_fass"));
    {
        auto m = bucheEreignis(f, w, killEvent(GegnerTyp::Soldat, KillQuelle::Fass));
        CHECK(trophaeeFrei(w, f, "trophaee_rotes_fass"));
        CHECK(hatMeldungArt(m, FortschrittsMeldung::Art::Trophaee));
    }

    // 3. Sniper-Patrone: 15 Sniper-Kills
    for (int i = 0; i < 14; ++i) bucheEreignis(f, w, killEvent(GegnerTyp::Sniper));
    CHECK_FALSE(trophaeeFrei(w, f, "trophaee_sniper_patrone"));
    {
        auto m = bucheEreignis(f, w, killEvent(GegnerTyp::Sniper));
        CHECK(trophaeeFrei(w, f, "trophaee_sniper_patrone"));
        CHECK(hatMeldungArt(m, FortschrittsMeldung::Art::Trophaee));
    }

    // 4. Bomber-Zünder: 20 Bomber-Kills
    for (int i = 0; i < 19; ++i) bucheEreignis(f, w, killEvent(GegnerTyp::Bomber));
    CHECK_FALSE(trophaeeFrei(w, f, "trophaee_bomber_zuender"));
    {
        auto m = bucheEreignis(f, w, killEvent(GegnerTyp::Bomber));
        CHECK(trophaeeFrei(w, f, "trophaee_bomber_zuender"));
        CHECK(hatMeldungArt(m, FortschrittsMeldung::Art::Trophaee));
    }

    // 5. Hardcore-Schädel: normale Welle 10 zählt NICHT, Hardcore-Welle 10 schaltet frei
    bucheEreignis(f, w, welleEvent(10, false));
    CHECK_FALSE(trophaeeFrei(w, f, "trophaee_hardcore_schaedel"));
    bucheEreignis(f, w, welleEvent(9, true));
    CHECK_FALSE(trophaeeFrei(w, f, "trophaee_hardcore_schaedel"));
    {
        auto m = bucheEreignis(f, w, welleEvent(10, true));
        CHECK(trophaeeFrei(w, f, "trophaee_hardcore_schaedel"));
        CHECK(hatMeldungArt(m, FortschrittsMeldung::Art::Trophaee));
    }

    // Speichern und Laden (Roundtrip)
    const std::string text = alsText(f);
    CHECK(text.find("trophaeen_frei") != std::string::npos);
    CHECK(text.find("trophaeen_stand") != std::string::npos);

    Fortschritt geladen;
    std::string fehler;
    REQUIRE(fortschrittAusText(text, &geladen, &fehler));
    for (const char* id : alleIds) {
        CAPTURE(id);
        CHECK(trophaeeFrei(w, geladen, id));
    }
    CHECK(geladen.trophaeenStand.size() == f.trophaeenStand.size());

    // Abwärtskompatibilität: Alt-Spielstand mit entfernten Prestige-Feldern wird sauber geladen & bereinigt
    const std::string altText =
        "version = 1\n"
        "spieler_xp = 52443\n"
        "prestige = 1\n"
        "prestige_tokens = 2\n"
        "dauerhaft_frei = ['waffe:mp']\n"
        "neu = ['sturmgewehr:trophaee_prestige_stern', 'mp:holo']\n"
        "trophaeen_frei = ['trophaee_rotes_fass', 'trophaee_prestige_stern']\n"
        "[trophaeen_stand]\n"
        "trophaee_rotes_fass = 25\n"
        "trophaee_prestige_stern = 1\n";
    Fortschritt alt;
    REQUIRE(fortschrittAusText(altText, &alt, &fehler));
    CHECK(alt.spielerXp == 52443);
    CHECK(trophaeeFrei(w, alt, "trophaee_rotes_fass"));
    CHECK(alt.trophaeenFrei.size() == 1);
    CHECK(alt.trophaeenStand.size() == 1);
    CHECK(alt.neu.size() == 1);
    CHECK(alt.neu[0] == "mp:holo");
    const std::string neuText = alsText(alt);
    CHECK(neuText.find("prestige") == std::string::npos);
    CHECK(neuText.find("dauerhaft_frei") == std::string::npos);
}

TEST_CASE("Hardcore: HP, Panzerung, keine Regeneration, Waffenschaden, Gegnerschaden, +200% XP und Welle-Trophaee") {
    const auto werte = ladeTestWerte();
    const HardcoreWerte& hc = werte->hardcore;
    CHECK(hc.xpBonus == doctest::Approx(2.00f));
    CHECK(hc.friendlyFire);
    CHECK(hc.friendlyFireFaktor == doctest::Approx(0.50f));

    // 1. HP, Panzerung und abgeschaltete Regeneration im laufenden Spieltakt
    {
        Spiel normal(leereWellenKarte(), werte, 11);
        normal.stoppeWellen();
        Spiel hardcore(leereWellenKarte(), werte, 11);
        hardcore.stoppeWellen();
        hardcore.setzeHardcore(true);

        normal.schritt({});
        hardcore.schritt({});

        const float erwarteteHp = werte->spieler.gesundheitMax * hc.spielerHpFaktor;
        const float erwartetePz = werte->panzer.platten * werte->panzer.punkteProPlatte * hc.spielerPanzerFaktor;
        CHECK(hardcore.istHardcore());
        CHECK(hardcore.zustand().spieler.gesundheitMax == doctest::Approx(erwarteteHp));
        CHECK(hardcore.zustand().spieler.gesundheit == doctest::Approx(erwarteteHp));
        CHECK(hardcore.zustand().spieler.panzerungMax == doctest::Approx(erwartetePz));
        CHECK(hardcore.zustand().spieler.panzerung == doctest::Approx(erwartetePz));

        // Schaden an beiden (erst Panzerung wegräumen, dann HP verletzen)
        normal.setzePanzerung(0.0f);
        hardcore.setzePanzerung(0.0f);
        normal.schadeSpieler(30.0f, {0.0f, 0.0f, 10.0f});
        hardcore.schadeSpieler(30.0f, {0.0f, 0.0f, 10.0f});
        const float hpNormalNach = normal.zustand().spieler.gesundheit;
        const float hpHcNach = hardcore.zustand().spieler.gesundheit;

        // Warte deutlich länger als regenerationsVerzoegerung
        const int warteTakte = sekunden(werte->spieler.regenerationVerzoegerung + 3.0f);
        laufe(normal, 0, warteTakte);
        laufe(hardcore, 0, warteTakte);
        CHECK(normal.zustand().spieler.gesundheit > hpNormalNach + 5.0f);
        CHECK(hardcore.zustand().spieler.gesundheit == doctest::Approx(hpHcNach));
        // Max-HP und Max-Panzerung blieben über alle Takte hinweg im Hardcore-Limit
        CHECK(hardcore.zustand().spieler.gesundheitMax == doctest::Approx(erwarteteHp));
        CHECK(hardcore.zustand().spieler.panzerungMax == doctest::Approx(erwartetePz));
    }

    // 2. Spielerschaden (1.60x) & +200% XP (3x gesamt) auf Kill im echten Spiel-Takt
    {
        Spiel normal(leereWellenKarte(), werte, 19);
        normal.stoppeWellen();
        Spiel hardcore(leereWellenKarte(), werte, 19);
        hardcore.stoppeWellen();
        hardcore.setzeHardcore(true);

        const int gNorm = normal.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, PI);
        const int gHc = hardcore.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(gNorm >= 0);
        REQUIRE(gHc >= 0);
        normal.setzeGegnerStehen(true);
        hardcore.setzeGegnerStehen(true);

        const float hpStart = normal.zustand().soldaten[static_cast<std::size_t>(gNorm)].gesundheit;
        // Einen gezielten Körperschuss abgeben
        normal.schritt({TASTE_FEUERN, 0.0f, -0.05f});
        hardcore.schritt({TASTE_FEUERN, 0.0f, -0.05f});
        const float dmgNorm = hpStart - normal.zustand().soldaten[static_cast<std::size_t>(gNorm)].gesundheit;
        const float dmgHc = hpStart - hardcore.zustand().soldaten[static_cast<std::size_t>(gHc)].gesundheit;
        REQUIRE(dmgNorm > 1.0f);
        CHECK(dmgHc == doctest::Approx(dmgNorm * hc.spielerSchadenFaktor).epsilon(0.02f));

        // Gegner mit gezielten Einzelschüssen töten und +200 % XP (3x) sowie hardcore-Flag prüfen
        int xpNorm = 0, xpHc = 0;
        bool hcFlagGefunden = false;
        for (int t = 0; t < 240; ++t) {
            const float rG = normal.zustand().spieler.rueckstossGier;
            const float rN = normal.zustand().spieler.rueckstossNeigung;
            normal.schritt({TASTE_FEUERN | TASTE_ZIELEN, -rG, -0.05f - rN});
            for (const FortschrittsEreignis& e : normal.fortschrittsEreignisse()) {
                if (e.art == FortschrittsEreignis::Art::Kill) xpNorm += e.xp;
            }
            if (!normal.zustand().soldaten[static_cast<std::size_t>(gNorm)].lebt) break;
        }
        for (int t = 0; t < 240; ++t) {
            const float rG = hardcore.zustand().spieler.rueckstossGier;
            const float rN = hardcore.zustand().spieler.rueckstossNeigung;
            hardcore.schritt({TASTE_FEUERN | TASTE_ZIELEN, -rG, -0.05f - rN});
            for (const FortschrittsEreignis& e : hardcore.fortschrittsEreignisse()) {
                if (e.art == FortschrittsEreignis::Art::Kill) {
                    xpHc += e.xp;
                    if (e.hardcore) hcFlagGefunden = true;
                }
            }
            if (!hardcore.zustand().soldaten[static_cast<std::size_t>(gHc)].lebt) break;
        }
        REQUIRE(xpNorm > 0);
        CHECK(hcFlagGefunden);
        CHECK(xpHc == static_cast<int>(std::lround(static_cast<float>(xpNorm) * (1.0f + hc.xpBonus))));
        CHECK(xpHc == xpNorm * 3);
    }

    // 3. Gegnerschaden (1.75x) im echten Spiel-Takt
    {
        auto treffWerte = std::make_shared<Werte>(*werte);
        treffWerte->soldat.trefferNah = 1.0f;
        treffWerte->soldat.trefferFern = 1.0f;
        treffWerte->soldat.trefferBewegung = 1.0f;
        treffWerte->soldat.reaktionszeit = 0.0f;
        treffWerte->wahrnehmung.entdeckungNah = 0.01f;
        treffWerte->wahrnehmung.entdeckungFern = 0.01f;

        Spiel normal(leereWellenKarte(), treffWerte, 42);
        normal.stoppeWellen();
        normal.setzePanzerung(0.0f);
        Spiel hardcore(leereWellenKarte(), treffWerte, 42);
        hardcore.stoppeWellen();
        hardcore.setzeHardcore(true);
        hardcore.setzePanzerung(0.0f);

        REQUIRE(normal.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, PI) >= 0);
        REQUIRE(hardcore.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, PI) >= 0);
        normal.setzeGegnerStehen(true);
        hardcore.setzeGegnerStehen(true);

        float ersterSchadenNorm = 0.0f;
        float ersterSchadenHc = 0.0f;
        const float startNorm = normal.zustand().spieler.gesundheit;
        const float startHc = hardcore.zustand().spieler.gesundheit;
        for (int t = 0; t < 180; ++t) {
            normal.schritt({});
            if (normal.zustand().spieler.gesundheit < startNorm) {
                ersterSchadenNorm = startNorm - normal.zustand().spieler.gesundheit;
                break;
            }
        }
        for (int t = 0; t < 180; ++t) {
            hardcore.schritt({});
            if (hardcore.zustand().spieler.gesundheit < startHc) {
                ersterSchadenHc = startHc - hardcore.zustand().spieler.gesundheit;
                break;
            }
        }
        REQUIRE(ersterSchadenNorm > 0.5f);
        CHECK(ersterSchadenHc == doctest::Approx(ersterSchadenNorm * hc.gegnerSchadenFaktor).epsilon(0.02f));
    }

    // 4. Hardcore-Wellenstart markiert FortschrittsEreignis::hardcore -> Trophäe zählt hoch
    {
        Spiel hardcore(baueIndustriegelaende(), werte, 5);
        hardcore.setzeHardcore(true);
        Fortschritt f;
        bool welleHardcoreGesehen = false;
        for (int t = 0; t < sekunden(werte->wellen.vorbereitung) + 5; ++t) {
            hardcore.schritt({});
            for (const FortschrittsEreignis& e : hardcore.fortschrittsEreignisse()) {
                if (e.art == FortschrittsEreignis::Art::Welle && e.hardcore) welleHardcoreGesehen = true;
                bucheEreignis(f, *werte, e);
            }
        }
        CHECK(welleHardcoreGesehen);
        CHECK(trophaeeSperrGrund(*werte, f, "trophaee_hardcore_schaedel").find("1 / 10") != std::string::npos);
    }
}

TEST_CASE("Hardcore Koop: Friendly Fire (Kugeln, Downed, Anti-XP-Farm, Granate, Messer, Blendgranate, Flammenwerfer)") {
    const auto werte = ladeTestWerte();
    Loadout lo;
    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = true;
    aktiv[1] = true;

    auto zieleAufMitspieler = [](const Spiel& s, int von, int nach, float neigung = -0.10f) {
        const Vec3 a = s.zustandFuerSpieler(von).spieler.ort;
        const Vec3 b = s.zustandFuerSpieler(nach).spieler.ort;
        Eingabe e;
        e.gier = std::atan2(b.x - a.x, b.z - a.z);
        e.neigung = neigung;
        return e;
    };

    // 1. Normaler Koop (kein Hardcore): Schüsse auf Mitspieler richten KEINEN Schaden an.
    {
        Spiel normal(leereWellenKarte(), werte, 71, lo);
        normal.aktiviereKoop(true);
        REQUIRE(normal.fuegeKoopSpielerHinzu(0, "Ammar", lo));
        REQUIRE(normal.fuegeKoopSpielerHinzu(1, "Freund", lo));
        normal.stoppeWellen();

        const float gesamtVor = normal.zustandFuerSpieler(1).spieler.gesundheit + normal.zustandFuerSpieler(1).spieler.panzerung;
        std::array<Eingabe, MAX_KOOP_SPIELER> e{};
        e[0] = zieleAufMitspieler(normal, 0, 1);
        e[0].tasten = TASTE_FEUERN | TASTE_ZIELEN;
        bool ffEventGesehen = false;
        for (int t = 0; t < 15; ++t) {
            normal.schrittKoop(e, aktiv);
            for (const Ereignis& ev : normal.ereignisse()) {
                if (ev.art == EreignisArt::FriendlyFireTreffer) ffEventGesehen = true;
            }
        }
        const float gesamtNach = normal.zustandFuerSpieler(1).spieler.gesundheit + normal.zustandFuerSpieler(1).spieler.panzerung;
        CHECK(gesamtNach == doctest::Approx(gesamtVor));
        CHECK_FALSE(ffEventGesehen);
    }

    // 2. Hardcore-Koop: Kugeln schaden & bringen Mitspieler zu Boden, aber 0 Kills/XP/Killstreaks & 0 Sanitäter-XP beim Aufheben.
    {
        Spiel hc(leereWellenKarte(), werte, 73, lo);
        hc.aktiviereKoop(true);
        hc.setzeHardcore(true);
        REQUIRE(hc.fuegeKoopSpielerHinzu(0, "Ammar", lo));
        REQUIRE(hc.fuegeKoopSpielerHinzu(1, "Freund", lo));
        hc.stoppeWellen();

        const float gesamtVor = hc.zustandFuerSpieler(1).spieler.gesundheit + hc.zustandFuerSpieler(1).spieler.panzerung;
        std::array<Eingabe, MAX_KOOP_SPIELER> e{};
        bool schuetzeFf = false;
        bool opferFf = false;
        bool downFf = false;
        int ffFortschrittXp = 0;
        for (int t = 0; t < 180; ++t) {
            const SpielZustand s0 = hc.zustandFuerSpieler(0);
            e[0] = zieleAufMitspieler(hc, 0, 1, -0.10f - s0.spieler.rueckstossNeigung);
            e[0].gier -= s0.spieler.rueckstossGier;
            e[0].tasten = TASTE_FEUERN | TASTE_ZIELEN;
            hc.schrittKoop(e, aktiv);
            for (const Ereignis& ev : hc.ereignisse()) {
                if (ev.art == EreignisArt::FriendlyFireTreffer) {
                    if (ev.spieler == 0 && (ev.wert & 32) == 0) schuetzeFf = true;
                    if (ev.spieler == 1 && (ev.wert & 32) != 0) opferFf = true;
                    if ((ev.wert & 16) != 0) downFf = true;
                }
            }
            for (const FortschrittsEreignis& fe : hc.fortschrittsEreignisse()) {
                ffFortschrittXp += fe.xp;
            }
            if (hc.zustandFuerSpieler(1).spieler.amBodenLiegt) break;
        }
        const SpielZustand s0Nach = hc.zustandFuerSpieler(0);
        const SpielZustand s1Nach = hc.zustandFuerSpieler(1);
        CHECK(s1Nach.spieler.gesundheit + s1Nach.spieler.panzerung < gesamtVor);
        REQUIRE(s1Nach.spieler.amBodenLiegt);
        CHECK_FALSE(s1Nach.spieler.tot);
        CHECK_FALSE(s1Nach.spieler.ausgeblutet);
        CHECK(schuetzeFf);
        CHECK(opferFf);
        CHECK(downFf);
        // Kein Kill, keine XP, keine Treffer-Statistik, kein Killstreak-Fortschritt durch Friendly Fire!
        CHECK(s0Nach.anzeige.kills == 0);
        CHECK(s0Nach.anzeige.xpGesamt == 0);
        CHECK(s0Nach.anzeige.schadenSumme == doctest::Approx(0.0f));
        CHECK(s0Nach.wellen.treffer == 0);
        CHECK(s0Nach.spieler.killstreak == 0);
        CHECK(ffFortschrittXp == 0);

        // Weiteres Schießen auf den am Boden liegenden Mitspieler tötet ihn NICHT vorzeitig.
        for (int t = 0; t < 30; ++t) {
            e[0] = zieleAufMitspieler(hc, 0, 1, -0.35f);
            e[0].tasten = TASTE_FEUERN;
            hc.schrittKoop(e, aktiv);
        }
        CHECK(hc.zustandFuerSpieler(1).spieler.amBodenLiegt);
        CHECK_FALSE(hc.zustandFuerSpieler(1).spieler.ausgeblutet);

        // Aufheben nach Friendly-Fire-Down: Mitspieler steht wieder auf, aber 0 Sanitäter-XP (Anti-XP-Farm!).
        int reviveXp = 0;
        int reviveZaehler = 0; // Spieler-Profil: nach Friendly-Fire-Down zählt das Aufheben nicht als Wiederbelebung
        for (int t = 0; t < 260; ++t) {
            const Vec3 o0 = hc.zustandFuerSpieler(0).spieler.ort;
            const Vec3 o1 = hc.zustandFuerSpieler(1).spieler.ort;
            e[0] = {};
            e[1] = {};
            if (laenge(o1 - o0) > 1.6f) {
                e[0].gier = std::atan2(o1.x - o0.x, o1.z - o0.z);
                e[0].tasten = TASTE_VOR;
            } else {
                e[0].tasten = TASTE_PLATTE;
            }
            hc.schrittKoop(e, aktiv);
            for (const FortschrittsEreignis& fe : hc.fortschrittsEreignisse()) {
                if (fe.art == FortschrittsEreignis::Art::TeamBonus) reviveXp += fe.xp;
                if (fe.art == FortschrittsEreignis::Art::Wiederbelebung) ++reviveZaehler;
            }
            if (!hc.zustandFuerSpieler(1).spieler.amBodenLiegt) break;
        }
        CHECK_FALSE(hc.zustandFuerSpieler(1).spieler.amBodenLiegt);
        CHECK(hc.zustandFuerSpieler(0).anzeige.xpGesamt == 0);
        CHECK(reviveXp == 0);
        CHECK(reviveZaehler == 0);
    }

    // 3. Hardcore-Koop: Splittergranate, Messer, Blendgranate & Flammenwerfer wirken als Friendly Fire.
    {
        // 3a. Splittergranate
        Spiel hcGran(leereWellenKarte(), werte, 79, lo);
        hcGran.aktiviereKoop(true);
        hcGran.setzeHardcore(true);
        REQUIRE(hcGran.fuegeKoopSpielerHinzu(0, "Ammar", lo));
        REQUIRE(hcGran.fuegeKoopSpielerHinzu(1, "Freund", lo));
        hcGran.stoppeWellen();
        const float hpVor = hcGran.zustandFuerSpieler(1).spieler.gesundheit + hcGran.zustandFuerSpieler(1).spieler.panzerung;
        std::array<Eingabe, MAX_KOOP_SPIELER> e{};
        e[0] = zieleAufMitspieler(hcGran, 0, 1, -0.2f);
        e[0].tasten = TASTE_GRANATE;
        for (int t = 0; t < 240; ++t) {
            hcGran.schrittKoop(e, aktiv);
            if (hcGran.zustandFuerSpieler(1).spieler.gesundheit + hcGran.zustandFuerSpieler(1).spieler.panzerung < hpVor - 1.0f) {
                break;
            }
        }
        CHECK(hcGran.zustandFuerSpieler(1).spieler.gesundheit + hcGran.zustandFuerSpieler(1).spieler.panzerung < hpVor - 1.0f);

        // 3b. Messer (Spieler 0 läuft nah ran und sticht)
        Spiel hcMesser(leereWellenKarte(), werte, 83, lo);
        hcMesser.aktiviereKoop(true);
        hcMesser.setzeHardcore(true);
        REQUIRE(hcMesser.fuegeKoopSpielerHinzu(0, "Ammar", lo));
        REQUIRE(hcMesser.fuegeKoopSpielerHinzu(1, "Freund", lo));
        hcMesser.stoppeWellen();
        const float mVor = hcMesser.zustandFuerSpieler(1).spieler.gesundheit + hcMesser.zustandFuerSpieler(1).spieler.panzerung;
        for (int t = 0; t < 60; ++t) {
            e[0] = zieleAufMitspieler(hcMesser, 0, 1, 0.0f);
            const float dist = laenge(hcMesser.zustandFuerSpieler(1).spieler.ort - hcMesser.zustandFuerSpieler(0).spieler.ort);
            e[0].tasten = (dist > 1.5f) ? TASTE_VOR : TASTE_MESSER;
            hcMesser.schrittKoop(e, aktiv);
            if (hcMesser.zustandFuerSpieler(1).spieler.gesundheit + hcMesser.zustandFuerSpieler(1).spieler.panzerung < mVor - 1.0f) {
                break;
            }
        }
        CHECK(hcMesser.zustandFuerSpieler(1).spieler.gesundheit + hcMesser.zustandFuerSpieler(1).spieler.panzerung < mVor - 1.0f);

        // 3c. Blendgranate (Spieler 1 schaut zu Spieler 0; Zünder ~3,5 s -> kochen lassen bis Detonation vor Spieler 1)
        Loadout loBlend = lo;
        loBlend.taktik = TaktikArt::Blend;
        Spiel hcBlend(leereWellenKarte(), werte, 89, loBlend);
        hcBlend.aktiviereKoop(true);
        hcBlend.setzeHardcore(true);
        REQUIRE(hcBlend.fuegeKoopSpielerHinzu(0, "Ammar", loBlend));
        REQUIRE(hcBlend.fuegeKoopSpielerHinzu(1, "Freund", loBlend));
        hcBlend.stoppeWellen();
        bool geblendet = false;
        for (int t = 0; t < 260; ++t) {
            e[0] = zieleAufMitspieler(hcBlend, 0, 1, 0.0f);
            e[1] = zieleAufMitspieler(hcBlend, 1, 0, 0.0f);
            e[0].tasten = TASTE_TAKTISCH;
            hcBlend.schrittKoop(e, aktiv);
            if (hcBlend.zustandFuerSpieler(1).anzeige.blendung > 0.1f) {
                geblendet = true;
                break;
            }
        }
        CHECK(geblendet);

        // 3d. M2 Flammenwerfer
        Loadout loFlamme = lo;
        loFlamme.primaer = WaffenKlasse::Flammenwerfer;
        Spiel hcFlamme(leereWellenKarte(), werte, 97, loFlamme);
        hcFlamme.aktiviereKoop(true);
        hcFlamme.setzeHardcore(true);
        REQUIRE(hcFlamme.fuegeKoopSpielerHinzu(0, "Ammar", loFlamme));
        REQUIRE(hcFlamme.fuegeKoopSpielerHinzu(1, "Freund", loFlamme));
        hcFlamme.stoppeWellen();
        const float fVor = hcFlamme.zustandFuerSpieler(1).spieler.gesundheit + hcFlamme.zustandFuerSpieler(1).spieler.panzerung;
        for (int t = 0; t < 20; ++t) {
            e[0] = zieleAufMitspieler(hcFlamme, 0, 1, -0.08f);
            e[0].tasten = TASTE_FEUERN;
            hcFlamme.schrittKoop(e, aktiv);
        }
        CHECK(hcFlamme.zustandFuerSpieler(1).spieler.gesundheit + hcFlamme.zustandFuerSpieler(1).spieler.panzerung < fVor - 1.0f);
    }
}
