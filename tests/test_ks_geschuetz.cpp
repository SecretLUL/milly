// Gruppe „geschuetz“ (Welle 2, 29.11.2026): Tests für Selbstschuss-Geschütz (Spieler-Sentry) und Jäger-Drohnen.
// Diese Datei gehört der Gruppe „geschuetz“. Geprüft wird die Spielwirkung im Spielkern (offline, Koop-Spielkern)
// und echt über das Netz (lokaler KoopServer auf 127.0.0.1:27973 + Netz-Client).
#include <doctest/doctest.h>

#include "hilfe.h"
#include "kern/koop_server.h"
#include "kern/netz.h"
#include "kern/netz_bytes.h"

#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte offeneWellenKarteGeschuetz() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return k;
}

Loadout loadoutGeschuetz() {
    Loadout lo;
    lo.killstreaks = {KillstreakArt::SpielerSentry, KillstreakArt::JaegerDrohnen, KillstreakArt::Uav};
    return lo;
}

// Macht einen Killserien-Platz bereit (nur Testaufbau; die Regel zum Verdienen prüft test_killserien_nutzen.cpp).
void macheBereit(Spiel& spiel, int platz) {
    spiel.zustandVeraenderbar().spieler.streakBereitMaske =
        static_cast<std::uint8_t>(spiel.zustand().spieler.streakBereitMaske | (1u << platz));
}

void drueckeTaste(Spiel& spiel, std::uint32_t taste, float gier = 0.0f) {
    spiel.schritt({0u, gier, 0.0f});
    spiel.schritt({taste, gier, 0.0f});
}

// Ammar (29.11.2026): Geschütz nutzt 2-Schritt-Aufstell-Modus (Killserien-Taste -> Vorschau -> [LMB] Aufstellen).
void stelleSentryAufTest(Spiel& spiel, float gier = 0.0f) {
    drueckeTaste(spiel, TASTE_STREAK_1, gier);
    drueckeTaste(spiel, TASTE_FEUERN, gier);
}

int zaehleEv(const Spiel& spiel, EreignisArt art, int wert = -9999) {
    int n = 0;
    for (const Ereignis& e : spiel.ereignisse()) n += (e.art == art && (wert == -9999 || e.wert == wert)) ? 1 : 0;
    return n;
}

int killstreakKills(const Spiel& spiel) {
    int n = 0;
    for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
        if (fe.art == FortschrittsEreignis::Art::Kill && fe.quelle == KillQuelle::Killstreak) ++n;
    }
    return n;
}

void blende(Spiel& spiel, int nummer) {
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(nummer)].geblendet = 1000.0f;
}

// Ein Platz etwa `abstand` m vom Geschütz, den es frei sieht (im Industriegelände stehen Deckungen im Hof).
Vec3 freierZielPlatz(Spiel& spiel, const SpielerSentry& se, float abstand) {
    const Vec3 m = se.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f};
    for (int i = 0; i < 24; ++i) {
        const float w = se.gier + static_cast<float>((i % 2 == 0) ? i / 2 : -(i + 1) / 2) * 0.2618f;
        for (float d : {abstand, abstand * 0.7f, abstand * 1.3f}) {
            const Vec3 p = se.ort + Vec3{std::sin(w) * d, 0.0f, std::cos(w) * d};
            const StrahlTreffer boden = spiel.physik().strahl(p + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 1.6f);
            if (!boden.getroffen || std::fabs(boden.ort.y - se.ort.y) > 0.3f) continue;
            const Vec3 r = boden.ort + Vec3{0.0f, 1.15f, 0.0f} - m;
            if (spiel.physik().strahl(m, normiert(r), laenge(r)).getroffen) continue;
            if (!spiel.physik().figurPasst(boden.ort, false)) continue;
            return boden.ort;
        }
    }
    return se.ort + Vec3{0.0f, 0.0f, -abstand};
}

Block wandBlock(Vec3 mitte, Vec3 groesse) {
    Block b = wand(mitte, groesse);
    b.art = BlockArt::Wand;
    return b;
}

} // namespace

TEST_CASE("KS Geschuetz: Kennungen, Werte und Netz-Block von Sentry und Jaeger-Drohnen") {
    CHECK(killstreakAusKennung(killstreakKennung(KillstreakArt::SpielerSentry)) == KillstreakArt::SpielerSentry);
    CHECK(killstreakAusKennung(killstreakKennung(KillstreakArt::JaegerDrohnen)) == KillstreakArt::JaegerDrohnen);
    const auto werte = ladeTestWerte();
    CHECK(werte->killstreaks.sentry.schuss == 120);
    CHECK(werte->killstreaks.sentry.dauer == doctest::Approx(45.0f));
    CHECK(werte->killstreaks.drohnen.anzahl == 3);
    CHECK(werte->killstreaks.drohnen.flugHoehe > 0.6f);
    CHECK(werte->killstreaks.drohnen.flugHoehe < 2.0f); // Türen sind 2,3 m hoch

    PaketFeldKsWelt p;
    SpielerSentry s;
    s.id = 7;
    s.besitzer = 2;
    s.munition = 99;
    p.welt.geschuetz.sentries.push_back(s);
    const auto roh = packeFeldKsWelt(p);
    PaketFeldKsWelt r;
    REQUIRE(entpackeFeldKsWelt(roh.data(), roh.size(), r));
    REQUIRE(r.welt.geschuetz.sentries.size() == 1);
    CHECK(r.welt.geschuetz.sentries[0].munition == 99);

    // Eigener Spieler-Block: alle Felder in genau einem Byte.
    for (std::uint8_t h = 0; h < 4; ++h) {
        KsGeschuetzSpieler a;
        a.sentryVorschau = (h & 1u) != 0u;
        a.vorschauFrei = true;
        a.hinweis = h;
        netzbytes::Schreiber w(0x55); // Kopf-Byte (der Leser erwartet eine Paket-Art)
        schreibeKsGeschuetzSpieler(w, a);
        CHECK(w.buf.size() == 2); // Kopf + genau 1 Byte
        netzbytes::Leser l(w.buf.data(), w.buf.size(), 0x55);
        KsGeschuetzSpieler b;
        REQUIRE(leseKsGeschuetzSpieler(l, b));
        CHECK(b == a);
    }
}

TEST_CASE("KS Geschuetz: Sentry steht vor dem Spieler, schiesst nur auf Gegner und nicht durch Waende") {
    const auto werte = ladeTestWerte();
    Karte k = offeneWellenKarteGeschuetz();
    k.bloecke.push_back(wandBlock({9.0f, 2.0f, 12.5f}, {0.5f, 4.0f, 15.0f})); // Wand zwischen Geschütz und Gegner B
    Spiel spiel(k, werte, 77, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    const int a = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 15.0f}, PI);
    const int b = spiel.setzeGegner(GegnerTyp::Soldat, {12.0f, 0.0f, 12.0f}, -0.5f * PI);
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    blende(spiel, a);
    const float hpB = spiel.zustand().soldaten[static_cast<std::size_t>(b)].gesundheit;

    macheBereit(spiel, 0);
    spiel.schritt({});
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau); // nur bereit: noch kein Bodenring!
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(spiel.zustand().spieler.ksGeschuetz.sentryVorschau); // Aufstell-Modus aktiv ...
    CHECK(spiel.zustand().spieler.ksGeschuetz.vorschauFrei);   // ... und Platz frei
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u); // noch nicht verbraucht
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    CHECK(zaehleEv(spiel, EreignisArt::SpielerSentryAufbau) == 1);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u); // Platz verbraucht
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
    REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    const SpielerSentry se0 = spiel.zustand().feldKs.geschuetz.sentries[0];
    CHECK(se0.ort.z == doctest::Approx(werte->killstreaks.sentry.aufstellAbstand).epsilon(0.05));
    CHECK(std::fabs(se0.ort.x) < 0.05f);
    CHECK(se0.ort.y == doctest::Approx(0.0f).epsilon(0.05));
    CHECK(se0.munition == werte->killstreaks.sentry.schuss);
    CHECK(se0.besitzer == 0);

    int kills = 0, schuesse = 0, schuesseImAufbau = 0, feedArt = -2;
    bool zielteAufB = false;
    for (int t = 0; t < sekunden(6.0f); ++t) {
        spiel.schritt({});
        const int neu = killstreakKills(spiel);
        kills += neu;
        if (neu > 0) feedArt = spiel.zustand().anzeige.killFeed.back().waffe; // Integration: Kill-Feed-Symbol
        const int n = zaehleEv(spiel, EreignisArt::SpielerSentrySchuss);
        schuesse += n;
        if (!spiel.zustand().feldKs.geschuetz.sentries.empty()) {
            const SpielerSentry& se = spiel.zustand().feldKs.geschuetz.sentries[0];
            if (se.aufbauAnteil < 1.0f) schuesseImAufbau += n;
            if (se.zielGegner == b) zielteAufB = true;
        }
    }
    CHECK(schuesseImAufbau == 0);
    CHECK(schuesse > 0);
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(a)].lebt); // A sichtbar: erledigt
    CHECK(kills == 1);
    CHECK(feedArt == static_cast<int>(KillstreakArt::SpielerSentry)); // Kill-Feed zeigt „streak_sentry“, nicht den Mörser
    CHECK_FALSE(zielteAufB);                                                  // B hinter der Wand: nie anvisiert
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(b)].lebt);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(b)].gesundheit == doctest::Approx(hpB));
    // Geschütz-Kills zählen nicht für die eigene Serie.
    CHECK(spiel.zustand().spieler.killstreak == 0);
    REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    CHECK(spiel.zustand().feldKs.geschuetz.sentries[0].munition == werte->killstreaks.sentry.schuss - schuesse);
}

TEST_CASE("KS Geschuetz: Sentry endet nach 120 Schuss bzw. nach 45 s") {
    SUBCASE("120 Schuss") {
        Werte w = *ladeTestWerte();
        w.killstreaks.sentry.hp = 100000.0f; // nur die Munition soll es beenden
        const auto werte = std::make_shared<const Werte>(w);
        Spiel spiel(offeneWellenKarteGeschuetz(), werte, 5, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        macheBereit(spiel, 0);
        stelleSentryAufTest(spiel);
        REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
        int schuesse = 0, leer = 0, kaputt = 0;
        int takte = 0;
        for (; takte < sekunden(44.0f) && !spiel.zustand().feldKs.geschuetz.sentries.empty(); ++takte) {
            // Immer ein Gegner vor dem Geschütz
            bool lebt = false;
            for (const SoldatZustand& g : spiel.zustand().soldaten) lebt = lebt || g.lebt;
            if (!lebt) {
                const int g = spiel.setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 14.0f}, PI);
                REQUIRE(g >= 0);
                blende(spiel, g);
            }
            spiel.schritt({});
            schuesse += zaehleEv(spiel, EreignisArt::SpielerSentrySchuss);
            leer += zaehleEv(spiel, EreignisArt::SpielerSentryKaputt, 2);
            kaputt += zaehleEv(spiel, EreignisArt::SpielerSentryKaputt, 1);
        }
        MESSAGE("Geschütz leer nach " << takte / 60.0f << " s");
        CHECK(spiel.zustand().feldKs.geschuetz.sentries.empty());
        CHECK(schuesse == 120);
        CHECK(leer == 1);
        CHECK(kaputt == 0);
    }
    SUBCASE("45 s") {
        const auto werte = ladeTestWerte();
        Spiel spiel(offeneWellenKarteGeschuetz(), werte, 6, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        macheBereit(spiel, 0);
        stelleSentryAufTest(spiel);
        REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
        const float gesamt = werte->killstreaks.sentry.aufbauZeit + werte->killstreaks.sentry.dauer;
        int leer = 0;
        for (int t = 0; t < sekunden(gesamt - 0.5f); ++t) {
            spiel.schritt({});
            leer += zaehleEv(spiel, EreignisArt::SpielerSentryKaputt);
        }
        REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1); // kurz vorher arbeitet es noch
        CHECK(spiel.zustand().feldKs.geschuetz.sentries[0].munition == 120); // ohne Gegner kein Schuss
        for (int t = 0; t < sekunden(1.0f); ++t) {
            spiel.schritt({});
            leer += zaehleEv(spiel, EreignisArt::SpielerSentryKaputt, 2);
        }
        CHECK(spiel.zustand().feldKs.geschuetz.sentries.empty());
        CHECK(leer == 1);
    }
}

TEST_CASE("KS Geschuetz: Gegner beschiessen die Sentry und zerstoeren sie") {
    Werte w = *ladeTestWerte();
    w.killstreaks.sentry.schaden = 0.0f; // das Geschütz soll den Gegner hier nicht erledigen
    w.killstreaks.sentry.hp = 90.0f;
    w.killstreaks.sentry.schuss = 5000; // es schießt ohne Schaden; leer werden soll es hier nicht
    const auto werte = std::make_shared<const Werte>(w);
    Spiel spiel(offeneWellenKarteGeschuetz(), werte, 9, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    macheBereit(spiel, 0);
    stelleSentryAufTest(spiel);
    REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    spiel.versetzeSpieler({0.0f, 0.0f, -9.0f}, 0.0f); // der Spieler geht zurück, das Geschütz steht näher am Gegner
    const int g = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 12.0f}, PI);
    REQUIRE(g >= 0);
    int kaputt = 0, gegnerSchuesse = 0;
    float hpMin = 1.0e9f;
    for (int t = 0; t < sekunden(30.0f) && kaputt == 0; ++t) {
        spiel.schritt({});
        kaputt += zaehleEv(spiel, EreignisArt::SpielerSentryKaputt, 1);
        gegnerSchuesse += zaehleEv(spiel, EreignisArt::GegnerSchuss);
        for (const SpielerSentry& se : spiel.zustand().feldKs.geschuetz.sentries) hpMin = std::min(hpMin, se.gesundheit);
    }
    MESSAGE("Gegner-Schüsse bis zur Zerstörung: " << gegnerSchuesse);
    CHECK(kaputt == 1);
    CHECK(spiel.zustand().feldKs.geschuetz.sentries.empty());
    CHECK(hpMin < 90.0f);
}

TEST_CASE("KS Geschuetz: kein Platz vor dem Spieler = nichts verbraucht, HUD-Hinweis; nur ein Geschuetz je Spieler") {
    const auto werte = ladeTestWerte();
    Karte k = offeneWellenKarteGeschuetz();
    k.bloecke.push_back(wandBlock({0.0f, 2.0f, 1.0f}, {6.0f, 4.0f, 0.4f})); // Wand 0,8 m vor dem Spieler
    Spiel spiel(k, werte, 11, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    macheBereit(spiel, 0);
    spiel.schritt({});
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau); // noch nicht ausgewählt -> kein Ring
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.vorschauFrei); // Vorschau zeigt rot
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    CHECK(spiel.zustand().feldKs.geschuetz.sentries.empty());
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u); // nicht verbraucht
    CHECK(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);     // bleibt im Aufstell-Modus
    CHECK(spiel.zustand().spieler.ksGeschuetz.hinweis == KS_GESCHUETZ_HINWEIS_KEIN_PLATZ);
    for (int t = 0; t < sekunden(3.0f); ++t) spiel.schritt({});
    CHECK(spiel.zustand().spieler.ksGeschuetz.hinweis == KS_GESCHUETZ_HINWEIS_KEINER);

    // Umdrehen (Blick nach -Z, dort ist Platz): jetzt klappt [LMB] direkt aus dem Aufstell-Modus.
    spiel.schritt({0u, PI, 0.0f});
    CHECK(spiel.zustand().spieler.ksGeschuetz.vorschauFrei);
    spiel.schritt({TASTE_FEUERN, PI, 0.0f});
    REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    CHECK(spiel.zustand().feldKs.geschuetz.sentries[0].ort.z < -1.0f);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0u);
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);

    // Zweites Geschütz, solange das erste arbeitet: nicht verbraucht, kein Aufstell-Modus, Hinweis „steht noch“.
    macheBereit(spiel, 0);
    spiel.schritt({0u, PI, 0.0f});
    spiel.schritt({TASTE_STREAK_1, PI, 0.0f});
    CHECK(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
    CHECK(spiel.zustand().spieler.ksGeschuetz.hinweis == KS_GESCHUETZ_HINWEIS_STEHT_NOCH);
}

TEST_CASE("KS Geschuetz: Jaeger-Drohnen waehlen nach Prioritaet (HVT, Sniper, Grenadier, Boss) je ein anderes Ziel") {
    const auto werte = ladeTestWerte();
    Spiel spiel(offeneWellenKarteGeschuetz(), werte, 21, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    const int nah = spiel.setzeGegner(GegnerTyp::Soldat, {-3.0f, 0.0f, 7.0f}, PI);     // am nächsten, normal
    const int hvt = spiel.setzeGegner(GegnerTyp::Soldat, {4.0f, 0.0f, 11.0f}, PI);     // wird HVT
    const int sniper = spiel.setzeGegner(GegnerTyp::Sniper, {-9.0f, 0.0f, 18.0f}, PI);
    const int grenadier = spiel.setzeGegner(GegnerTyp::Grenadier, {10.0f, 0.0f, 17.0f}, PI);
    const int boss = spiel.setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 16.0f}, PI);
    for (int g : {nah, hvt, sniper, grenadier, boss}) {
        REQUIRE(g >= 0);
        blende(spiel, g);
    }
    spiel.testSetzeMiniAuftrag(MiniAuftragArt::Hvt, spiel.zustand().soldaten[static_cast<std::size_t>(hvt)].figur.pos, hvt,
                               60.0f);
    macheBereit(spiel, 1);
    drueckeTaste(spiel, TASTE_STREAK_2);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) == 0u);

    std::map<std::uint16_t, int> erstesZiel; // Drohnen-id -> erstes Ziel
    std::vector<std::uint16_t> reihenfolge;
    int starts = 0;
    starts += zaehleEv(spiel, EreignisArt::JaegerDrohneStart);
    for (int t = 0; t < sekunden(1.4f); ++t) {
        spiel.schritt({});
        starts += zaehleEv(spiel, EreignisArt::JaegerDrohneStart);
        for (const JaegerDrohne& d : spiel.zustand().feldKs.geschuetz.drohnen) {
            if (std::find(reihenfolge.begin(), reihenfolge.end(), d.id) == reihenfolge.end()) reihenfolge.push_back(d.id);
            if (d.zielGegner >= 0 && !erstesZiel.count(d.id)) erstesZiel[d.id] = d.zielGegner;
        }
    }
    CHECK(starts == 3);
    REQUIRE(reihenfolge.size() == 3);
    REQUIRE(erstesZiel.size() == 3);
    CHECK(erstesZiel[reihenfolge[0]] == hvt);
    CHECK(erstesZiel[reihenfolge[1]] == sniper);
    CHECK(erstesZiel[reihenfolge[2]] == grenadier);

    // Ohne HVT: Sniper, Grenadier, dann der Boss (Juggernaut) vor dem nahen normalen Soldaten.
    Spiel spiel2(offeneWellenKarteGeschuetz(), werte, 22, loadoutGeschuetz());
    spiel2.setzeUnverwundbar(true);
    spiel2.setzeGegnerStehen(true);
    spiel2.stoppeWellen();
    spiel2.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    const int n2 = spiel2.setzeGegner(GegnerTyp::Soldat, {-3.0f, 0.0f, 7.0f}, PI);
    const int s2 = spiel2.setzeGegner(GegnerTyp::Sniper, {-9.0f, 0.0f, 18.0f}, PI);
    const int g2 = spiel2.setzeGegner(GegnerTyp::Grenadier, {10.0f, 0.0f, 17.0f}, PI);
    const int b2 = spiel2.setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 22.0f}, PI);
    for (int g : {n2, s2, g2, b2}) blende(spiel2, g);
    macheBereit(spiel2, 1);
    drueckeTaste(spiel2, TASTE_STREAK_2);
    std::set<int> ziele;
    for (int t = 0; t < sekunden(1.4f); ++t) {
        spiel2.schritt({});
        for (const JaegerDrohne& d : spiel2.zustand().feldKs.geschuetz.drohnen) {
            if (d.zielGegner >= 0) ziele.insert(d.zielGegner);
        }
    }
    CHECK(ziele.count(s2) == 1);
    CHECK(ziele.count(g2) == 1);
    CHECK(ziele.count(b2) == 1);
    CHECK(ziele.count(n2) == 0);
}

TEST_CASE("KS Geschuetz: Drohnen-Kills zaehlen als Killstreak, Spieler nehmen keinen Explosionsschaden") {
    const auto werte = ladeTestWerte();
    Spiel spiel(offeneWellenKarteGeschuetz(), werte, 31, loadoutGeschuetz());
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    // Gegner 3 m vor dem Spieler: Der Spieler steht im Sprengradius (4,5 m).
    const int g = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 3.0f}, PI);
    REQUIRE(g >= 0);
    blende(spiel, g);
    const float hp = spiel.zustand().spieler.gesundheit;
    const float panzer = spiel.zustand().spieler.panzerung;
    macheBereit(spiel, 1);
    drueckeTaste(spiel, TASTE_STREAK_2);
    int kills = 0, explosionen = 0, drohnenExplosionen = 0, feedArt = -2;
    for (int t = 0; t < sekunden(3.0f); ++t) {
        spiel.schritt({});
        const int neu = killstreakKills(spiel);
        kills += neu;
        if (neu > 0) feedArt = spiel.zustand().anzeige.killFeed.back().waffe; // Integration: Kill-Feed-Symbol
        explosionen += zaehleEv(spiel, EreignisArt::Explosion, EXPLOSION_JAEGERDROHNE);
        drohnenExplosionen += zaehleEv(spiel, EreignisArt::JaegerDrohneExplosion);
    }
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    CHECK(kills == 1);
    CHECK(feedArt == static_cast<int>(KillstreakArt::JaegerDrohnen)); // Kill-Feed zeigt „streak_drohnen“
    CHECK(explosionen >= 1);
    CHECK(drohnenExplosionen == explosionen);
    CHECK(spiel.zustand().spieler.killstreak == 0); // zählt nicht für die Serie
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(hp));
    CHECK(spiel.zustand().spieler.panzerung == doctest::Approx(panzer));
}

namespace {

// Lässt eine einzelne Drohne von `start` aus einen Gegner bei `ziel` in der Industriekarte jagen. Prüft jeden Takt,
// dass die Drohne nicht durch eine Wand geflogen ist. Liefert die Zeit bis zur Explosion (oder -1).
float drohneJagtDrinnen(Vec3 start, float gier, Vec3 ziel, std::uint64_t saat, const char* name) {
    Werte w = *ladeTestWerte();
    w.killstreaks.drohnen.anzahl = 1;
    const auto werte = std::make_shared<const Werte>(w);
    Spiel spiel(baueIndustriegelaende(), werte, saat, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler(start, gier);
    const int g = spiel.setzeGegner(GegnerTyp::Soldat, ziel, 0.0f);
    REQUIRE(g >= 0);
    blende(spiel, g);
    const Vec3 brust = spiel.zustand().soldaten[static_cast<std::size_t>(g)].figur.pos + Vec3{0.0f, 1.15f, 0.0f};
    // Kein direkter Blick vom Start aufs Ziel: Die Drohne muss um Wände herum.
    {
        const Vec3 a = start + Vec3{0.0f, 1.4f, 0.0f};
        const Vec3 d = brust - a;
        const StrahlTreffer t = spiel.physik().strahl(a, normiert(d), laenge(d), true);
        CHECK_MESSAGE(t.getroffen, "Innenraum " << std::string(name) << ": Ziel ist direkt zu sehen");
    }
    macheBereit(spiel, 1);
    drueckeTaste(spiel, TASTE_STREAK_2, gier);
    std::map<std::uint16_t, Vec3> vorher;
    int durchWand = 0;
    float bisExplosion = -1.0f;
    Vec3 explosionsOrt;
    float wegLaenge = 0.0f;
    for (int t = 0; t < sekunden(12.0f) && bisExplosion < 0.0f; ++t) {
        spiel.schritt({0u, gier, 0.0f});
        for (const JaegerDrohne& d : spiel.zustand().feldKs.geschuetz.drohnen) {
            const auto it = vorher.find(d.id);
            if (it != vorher.end()) {
                const Vec3 s = d.ort - it->second;
                const float l = laenge(s);
                wegLaenge += l;
                if (l > 1.0e-4f && spiel.physik().strahl(it->second, s * (1.0f / l), l, true).getroffen) ++durchWand;
            }
            vorher[d.id] = d.ort;
        }
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::JaegerDrohneExplosion) {
                bisExplosion = static_cast<float>(t) / 60.0f;
                explosionsOrt = e.ort;
            }
        }
    }
    MESSAGE("Innenraum " << std::string(name) << ": Explosion nach " << bisExplosion << " s, Flugweg " << wegLaenge << " m, Abstand zum Ziel "
                 << laenge(explosionsOrt - brust) << " m");
    CHECK(durchWand == 0);
    CHECK(bisExplosion > 0.0f);
    CHECK(laenge(explosionsOrt - brust) <= w.killstreaks.drohnen.zuenderAbstand + 0.3f); // am Ziel, nicht steckengeblieben
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    return bisExplosion;
}

} // namespace

TEST_CASE("KS Geschuetz: Jaeger-Drohne findet ein Ziel im Innenraum (Buero, Lagerhalle) ohne steckenzubleiben") {
    // Büro (x -54..-30, z -24..-8): Spieler draußen östlich, Gegner im westlichen Raum des Erdgeschosses hinter der
    // Zwischenwand (x = -42, zwei Türen).
    const float buero = drohneJagtDrinnen({-26.0f, 0.0f, -12.0f}, -0.5f * PI, {-50.0f, 0.0f, -10.0f}, 41, "Büro");
    CHECK(buero < 8.0f);
    // Büro, 1. Stock (über die Treppe): Gegner oben im Ostteil.
    const float stock = drohneJagtDrinnen({-26.0f, 0.0f, -12.0f}, -0.5f * PI, {-36.0f, 3.5f, -20.0f}, 42, "Büro 1. Stock");
    CHECK(stock < 10.0f);
    // Lagerhalle (x -24..16, z -39..-15): Spieler draußen vor dem Südtor, Gegner hinter den Regalen.
    const float halle = drohneJagtDrinnen({-6.0f, 0.0f, -8.0f}, PI, {-12.0f, 0.0f, -27.5f}, 43, "Lagerhalle");
    CHECK(halle < 8.0f);
}

TEST_CASE("KS Geschuetz: Koop-Spielkern – Sentry eines Mitspielers (nicht Platz 0) bucht Kills fuer ihren Besitzer") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.sentry.kills = 1;
    w->killstreaks.uavKills = 30;
    Loadout lo = loadoutGeschuetz();
    Spiel spiel(baueIndustriegelaende(), w, 4712, lo);
    spiel.aktiviereKoop(true);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Kumpel", lo));
    spiel.stoppeWellen();
    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = aktiv[1] = true;
    std::array<Eingabe, MAX_KOOP_SPIELER> e{};
    e[0].gier = e[1].gier = PI;
    spiel.schrittKoop(e, aktiv);
    const Vec3 o1 = spiel.zustandFuerSpieler(1).spieler.ort;

    // Ein eigener Messer-Kill von Platz 1 -> Sentry bereit.
    const int g0 = spiel.setzeGegner(GegnerTyp::Soldat, o1 + Vec3{0.0f, 0.0f, -1.15f}, 0.0f);
    REQUIRE(g0 >= 0);
    e[1].tasten = TASTE_MESSER;
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = 0;
    for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 6; ++t) spiel.schrittKoop(e, aktiv);
    REQUIRE(spiel.zustandFuerSpieler(1).spieler.killstreak == 1);
    REQUIRE((spiel.zustandFuerSpieler(1).spieler.streakBereitMaske & 1u) != 0u);
    CHECK_FALSE(spiel.zustandFuerSpieler(1).spieler.ksGeschuetz.sentryVorschau);

    e[1].tasten = TASTE_STREAK_1;
    spiel.schrittKoop(e, aktiv);
    CHECK(spiel.zustandFuerSpieler(1).spieler.ksGeschuetz.sentryVorschau);
    e[1].tasten = TASTE_FEUERN;
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = 0;
    REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    const SpielerSentry se = spiel.zustand().feldKs.geschuetz.sentries[0];
    CHECK(se.besitzer == 1);
    CHECK((spiel.zustandFuerSpieler(1).spieler.streakBereitMaske & 1u) == 0u);

    // Kein Gegner, nur Mitspieler vor dem Geschütz: Es schießt nicht auf Spieler.
    for (int t = 0; t < sekunden(3.0f); ++t) {
        spiel.schrittKoop(e, aktiv);
        CHECK(zaehleEv(spiel, EreignisArt::SpielerSentrySchuss) == 0);
    }
    REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
    CHECK(spiel.zustand().feldKs.geschuetz.sentries[0].zielGegner == -1);

    // Gegner vor das Geschütz: Kill für Platz 1, Quelle Killstreak, Serie bleibt bei 1.
    const int g1 = spiel.setzeGegner(GegnerTyp::Soldat, freierZielPlatz(spiel, se, 10.0f), 0.0f);
    REQUIRE(g1 >= 0);
    int kills1 = 0, killsAndere = 0;
    for (int t = 0; t < sekunden(5.0f); ++t) {
        spiel.schrittKoop(e, aktiv);
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art != FortschrittsEreignis::Art::Kill) continue;
            if (fe.quelle == KillQuelle::Killstreak && fe.spieler == 1) ++kills1;
            else ++killsAndere;
        }
    }
    CHECK(kills1 == 1);
    CHECK(killsAndere == 0);
    CHECK(spiel.zustandFuerSpieler(1).spieler.killstreak == 1);
}

TEST_CASE("KS Geschuetz: Jaeger-Drohnen nehmen eine Gruppe vor einem einzelnen nahen Gegner (prio_gruppe)") {
    Werte w = *ladeTestWerte();
    w.killstreaks.drohnen.anzahl = 1;
    const auto werte = std::make_shared<const Werte>(w);
    Spiel spiel(offeneWellenKarteGeschuetz(), werte, 23, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    const int allein = spiel.setzeGegner(GegnerTyp::Soldat, {-4.0f, 0.0f, 6.0f}, PI); // nah, aber allein
    const int g1 = spiel.setzeGegner(GegnerTyp::Soldat, {5.0f, 0.0f, 20.0f}, PI);     // Gruppe weiter weg
    const int g2 = spiel.setzeGegner(GegnerTyp::Soldat, {6.5f, 0.0f, 21.0f}, PI);
    const int g3 = spiel.setzeGegner(GegnerTyp::Soldat, {4.0f, 0.0f, 21.5f}, PI);
    for (int g : {allein, g1, g2, g3}) {
        REQUIRE(g >= 0);
        blende(spiel, g);
    }
    REQUIRE(werte->killstreaks.drohnen.prioGruppe > 1.0f);
    macheBereit(spiel, 1);
    drueckeTaste(spiel, TASTE_STREAK_2);
    int erstesZiel = -1;
    int kills = 0;
    for (int t = 0; t < sekunden(4.0f); ++t) {
        spiel.schritt({});
        kills += killstreakKills(spiel);
        for (const JaegerDrohne& d : spiel.zustand().feldKs.geschuetz.drohnen) {
            if (erstesZiel < 0 && d.zielGegner >= 0) erstesZiel = d.zielGegner;
        }
    }
    CHECK((erstesZiel == g1 || erstesZiel == g2 || erstesZiel == g3));
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(allein)].lebt);
    MESSAGE("Gruppe: eine Drohne erledigt " << kills << " von 3 Gegnern der Gruppe");
    CHECK(kills >= 2); // eine Drohne trifft mehrere in der Gruppe
}

namespace {

// Ein Netz-Client für den Koop-Test: verbindet sich, meldet sich bereit, merkt sich Snapshot, FeldKsWelt und Ereignisse.
struct TestClient {
    NetzClient netz;
    std::string name;
    bool runde = false;
    int platz = -1;
    bool hatSnapshot = false;
    PaketSnapshot letzter;
    PaketFeldKsWelt feldKs;
    int feldKsPakete = 0;
    int sentrySchuesse = 0, sentryAufbau = 0, drohnenStarts = 0, drohnenExplosionen = 0;
    bool sahFremdesGeschuetz = false, sahFremdeDrohne = false, eigenerBlockGesetzt = false;
    std::vector<NetzClient::Nachricht> msgs;

    void verarbeite() {
        netz.aktualisiere(msgs);
        for (const auto& msg : msgs) {
            if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = name;
                h.loadoutText = "primaer=sturmgewehr;killstreaks=sentry,jaeger_drohnen,uav";
                netz.sende(packeHallo(h), true);
            } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
                if (msg.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    REQUIRE(entpackeWillkommen(msg.daten.data(), msg.daten.size(), wk));
                    REQUIRE(wk.angenommen);
                    platz = wk.eigenerPlatz;
                    PaketLobbyAktion a;
                    a.bereit = true;
                    netz.sende(packeLobbyAktion(a), true);
                } else if (msg.paketArt == PaketArt::RundeStart) {
                    runde = true;
                } else if (msg.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn)) {
                        letzter = std::move(sn);
                        hatSnapshot = true;
                        if (hatKsGeschuetzSpieler(letzter.spieler.ksGeschuetz)) eigenerBlockGesetzt = true;
                    }
                } else if (msg.paketArt == PaketArt::FeldKsWelt) {
                    PaketFeldKsWelt fk;
                    if (entpackeFeldKsWelt(msg.daten.data(), msg.daten.size(), fk)) {
                        feldKs = std::move(fk);
                        ++feldKsPakete;
                        for (const SpielerSentry& se : feldKs.welt.geschuetz.sentries) {
                            if (se.besitzer != platz) sahFremdesGeschuetz = true;
                        }
                        for (const JaegerDrohne& d : feldKs.welt.geschuetz.drohnen) {
                            if (d.besitzer != platz && laenge(d.tempo) > 1.0f) sahFremdeDrohne = true;
                        }
                    }
                } else if (msg.paketArt == PaketArt::EreignisPaket) {
                    PaketEreignis ep;
                    if (entpackeEreignis(msg.daten.data(), msg.daten.size(), ep)) {
                        for (const Ereignis& ev : ep.ereignisse) {
                            sentrySchuesse += ev.art == EreignisArt::SpielerSentrySchuss ? 1 : 0;
                            sentryAufbau += ev.art == EreignisArt::SpielerSentryAufbau ? 1 : 0;
                            drohnenStarts += ev.art == EreignisArt::JaegerDrohneStart ? 1 : 0;
                            drohnenExplosionen += ev.art == EreignisArt::JaegerDrohneExplosion ? 1 : 0;
                        }
                    }
                }
            }
        }
    }
};

} // namespace

TEST_CASE("KS Geschuetz: echter Netz-Client gegen lokalen KoopServer – Besitzer und zweiter Client sehen Sentry, "
          "Schuesse und Drohnen") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.sentry.kills = 1;
    w->killstreaks.drohnen.kills = 2;
    w->killstreaks.uavKills = 30;

    KoopServer server(w, true);
    std::string fehler;
    constexpr std::uint16_t TEST_PORT = 27973; // Port der Gruppe „geschuetz“
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);
    // „zweiter“ ist der andere Client (nicht der Besitzer); er spielt nur mit und schaut zu.
    TestClient besitzer, zweiter;
    besitzer.name = "Ammar";
    zweiter.name = "Kumpel";
    REQUIRE_MESSAGE(besitzer.netz.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);
    REQUIRE_MESSAGE(zweiter.netz.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);

    std::uint32_t seq = 1;
    const float gier = PI;
    auto takt = [&](std::uint32_t tasten) {
        for (TestClient* c : {&besitzer, &zweiter}) {
            if (!c->runde) continue;
            PaketClientEingabe ce;
            ce.seq = seq;
            ce.eingabe.tasten = c == &besitzer ? tasten : 0u;
            ce.eingabe.gier = gier;
            c->netz.sende(packeClientEingabe(ce), false);
        }
        ++seq;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        besitzer.verarbeite();
        zweiter.verarbeite();
    };

    for (int i = 0; i < 600 && !(besitzer.runde && zweiter.runde && besitzer.hatSnapshot && zweiter.hatSnapshot); ++i) {
        takt(0);
    }
    REQUIRE(besitzer.runde);
    REQUIRE(zweiter.runde);
    REQUIRE(besitzer.platz >= 0);
    REQUIRE(zweiter.platz >= 0);
    REQUIRE(besitzer.platz != zweiter.platz);

    Spiel* sp = const_cast<Spiel*>(server.spiel());
    REQUIRE(sp != nullptr);
    sp->setzeUnverwundbar(true);
    sp->setzeGegnerStehen(true);
    sp->stoppeWellen();
    for (int i = 0; i < 10; ++i) takt(0);
    const Vec3 o0 = sp->zustandFuerSpieler(besitzer.platz).spieler.ort;

    auto messerKill = [&]() {
        const int g = sp->setzeGegner(GegnerTyp::Soldat, o0 + Vec3{0.0f, 0.0f, -1.15f}, 0.0f);
        REQUIRE(g >= 0);
        takt(TASTE_MESSER);
        for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 12; ++t) takt(0);
    };
    auto warte = [&](int takte) {
        for (int t = 0; t < takte; ++t) takt(0);
    };

    // 1 Kill -> Geschütz bereit (noch KEINE Vorschau); Taste startet Aufstell-Modus, [LMB] stellt auf.
    messerKill();
    warte(12);
    REQUIRE((besitzer.letzter.spieler.streakBereitMaske & 1u) != 0u);
    CHECK_FALSE(besitzer.letzter.spieler.ksGeschuetz.sentryVorschau);
    takt(TASTE_STREAK_1);
    warte(10);
    CHECK(besitzer.letzter.spieler.ksGeschuetz.sentryVorschau); // Aufstell-Modus kommt im Snapshot an
    takt(TASTE_FEUERN);
    warte(12);
    CHECK((besitzer.letzter.spieler.streakBereitMaske & 1u) == 0u);
    CHECK(besitzer.letzter.hatFeldKs);
    CHECK(zweiter.letzter.hatFeldKs);
    REQUIRE(besitzer.feldKsPakete > 0);
    REQUIRE(besitzer.feldKs.welt.geschuetz.sentries.size() == 1);
    CHECK(besitzer.feldKs.welt.geschuetz.sentries[0].besitzer == besitzer.platz);
    CHECK(besitzer.sentryAufbau >= 1);
    CHECK(zweiter.sentryAufbau >= 1);
    CHECK(zweiter.sahFremdesGeschuetz); // der zweite Client sieht das Geschütz des anderen

    // Gegner vor das Geschütz: Beide Clients sehen Schüsse und sinkende Munition.
    const SpielerSentry se = sp->zustand().feldKs.geschuetz.sentries[0];
    const int ziel = sp->setzeGegner(GegnerTyp::Juggernaut, freierZielPlatz(*sp, se, 10.0f), 0.0f);
    REQUIRE(ziel >= 0);
    warte(sekunden(4.0f));
    CHECK(besitzer.sentrySchuesse > 0);
    CHECK(zweiter.sentrySchuesse > 0);
    REQUIRE(zweiter.feldKs.welt.geschuetz.sentries.size() == 1);
    CHECK(zweiter.feldKs.welt.geschuetz.sentries[0].munition < w->killstreaks.sentry.schuss);
    MESSAGE("Zweiter Client: " << zweiter.sentrySchuesse << " Geschütz-Schüsse gesehen, Munition "
                               << zweiter.feldKs.welt.geschuetz.sentries[0].munition);

    // 2. Kill -> Drohnen bereit; beide sehen sie fliegen und explodieren.
    messerKill();
    warte(12);
    REQUIRE((besitzer.letzter.spieler.streakBereitMaske & 2u) != 0u);
    if (!sp->zustand().soldaten[static_cast<std::size_t>(ziel)].lebt) {
        REQUIRE(sp->setzeGegner(GegnerTyp::Juggernaut, freierZielPlatz(*sp, se, 10.0f), 0.0f) >= 0);
    }
    takt(TASTE_STREAK_2);
    warte(sekunden(5.0f));
    CHECK(besitzer.drohnenStarts >= 3);
    CHECK(zweiter.drohnenStarts >= 3);
    CHECK(zweiter.sahFremdeDrohne);
    CHECK(zweiter.drohnenExplosionen >= 1);
    MESSAGE("Zweiter Client: " << zweiter.drohnenStarts << " Drohnen-Starts, " << zweiter.drohnenExplosionen
                               << " Drohnen-Explosionen gesehen");
    // Der zweite Client hat selbst keine Killserie: Sein eigener Geschütz-Block bleibt leer (0 Byte im Snapshot).
    CHECK_FALSE(zweiter.eigenerBlockGesetzt);

    besitzer.netz.trenne();
    zweiter.netz.trenne();
    server.stoppe();
}

namespace {

// Phantom vor dem Spieler, frei laufend (ohne setzeGegnerStehen: dann wäre der Teleport-Konter ohnehin aus).
int setzePhantom(Spiel& spiel, Vec3 ort) {
    const int p = spiel.setzeGegner(GegnerTyp::Phantom, ort, PI);
    REQUIRE(p >= 0);
    REQUIRE(spiel.zustand().soldaten[static_cast<std::size_t>(p)].typ == GegnerTyp::Phantom);
    return p;
}

} // namespace

TEST_CASE("KS Geschuetz: Geschuetz- und Drohnen-Treffer loesen den Teleport-Konter des Phantoms nicht aus") {
    const auto werte = ladeTestWerte();

    SUBCASE("Gegenprobe: eine Kugel des Spielers loest den Konter aus") {
        Spiel spiel(offeneWellenKarteGeschuetz(), werte, 51, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const int p = setzePhantom(spiel, {0.0f, 0.0f, 12.0f});
        int teleports = 0;
        for (int t = 0; t < sekunden(3.0f) && teleports == 0; ++t) {
            const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(p)];
            const Blick b = zieleAuf(spiel, g.figur.pos + Vec3{0.0f, 1.2f, 0.0f});
            spiel.schritt({(t % 2 == 0) ? static_cast<std::uint32_t>(TASTE_FEUERN) : 0u, b.gier, b.neigung});
            teleports += zaehleEv(spiel, EreignisArt::PhantomTeleport);
        }
        CHECK(teleports >= 1);
    }

    SUBCASE("Geschuetz trifft den Phantom: Schaden ja, Teleport nein") {
        Spiel spiel(offeneWellenKarteGeschuetz(), werte, 52, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        macheBereit(spiel, 0);
        stelleSentryAufTest(spiel);
        REQUIRE(spiel.zustand().feldKs.geschuetz.sentries.size() == 1);
        for (int t = 0; t < sekunden(1.3f); ++t) spiel.schritt({}); // aufklappen lassen
        const int p = setzePhantom(spiel, {0.0f, 0.0f, 14.0f});
        const float hp = spiel.zustand().soldaten[static_cast<std::size_t>(p)].gesundheit;
        int teleports = 0, schuesse = 0;
        float hpMin = hp;
        for (int t = 0; t < sekunden(4.0f); ++t) {
            spiel.schritt({});
            teleports += zaehleEv(spiel, EreignisArt::PhantomTeleport);
            schuesse += zaehleEv(spiel, EreignisArt::SpielerSentrySchuss);
            const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(p)];
            if (g.lebt && g.typ == GegnerTyp::Phantom) hpMin = std::min(hpMin, g.gesundheit);
        }
        MESSAGE("Phantom: " << schuesse << " Geschütz-Schüsse, HP " << hp << " -> " << hpMin << ", Teleports "
                            << teleports);
        CHECK(schuesse > 0);
        CHECK(hpMin < hp); // Schaden normal
        CHECK(teleports == 0);
    }

    SUBCASE("Drohne explodiert am Phantom: Schaden ja, Teleport nein") {
        Werte w = *werte;
        w.killstreaks.drohnen.anzahl = 1;
        Spiel spiel(offeneWellenKarteGeschuetz(), std::make_shared<const Werte>(w), 53, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const int p = setzePhantom(spiel, {0.0f, 0.0f, 12.0f});
        const float hp = spiel.zustand().soldaten[static_cast<std::size_t>(p)].gesundheit;
        macheBereit(spiel, 1);
        drueckeTaste(spiel, TASTE_STREAK_2);
        int teleports = 0, explosionen = 0;
        for (int t = 0; t < sekunden(4.0f) && explosionen == 0; ++t) {
            spiel.schritt({});
            teleports += zaehleEv(spiel, EreignisArt::PhantomTeleport);
            explosionen += zaehleEv(spiel, EreignisArt::JaegerDrohneExplosion);
        }
        for (int t = 0; t < 10; ++t) {
            spiel.schritt({});
            teleports += zaehleEv(spiel, EreignisArt::PhantomTeleport);
        }
        const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(p)];
        CHECK(explosionen == 1);
        CHECK((!g.lebt || g.gesundheit < hp)); // Schaden normal
        CHECK(teleports == 0);
    }
}

TEST_CASE("KS Geschuetz: Jaeger-Drohnen brauchen Sicht zum Zuenden (Wand blockt) und vollen Luftraum fuer 3 Drohnen") {
    auto werte = ladeTestWerte();

    SUBCASE("Annaeherungszuender zuendet nicht durch eine duenne Zwischenwand") {
        // Dünne Wand bei z = 10 (Dicke 0.3 m): Gegner steht bei z = 10.6, Drohne auf der anderen Seite bei z = 9.4
        // (Abstand 1.2 m < zuenderAbstand 1.8 m, aber ohne Sicht durch die Wand!).
        Karte k = offeneWellenKarteGeschuetz();
        k.bloecke.push_back({{0.0f, 2.0f, 10.0f}, {8.0f, 4.0f, 0.3f}, 0x969696u});
        Spiel spiel(std::move(k), werte, 61, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.setzeGegnerStehen(true);
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const int g = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 10.6f}, PI);
        REQUIRE(g >= 0);

        JaegerDrohne d;
        d.id = 901;
        d.besitzer = 0;
        d.ort = {0.0f, 1.35f, 9.4f};
        d.tempo = {0.0f, 0.0f, 0.0f};
        d.zielGegner = static_cast<std::int16_t>(g);
        d.phase = JAEGER_PHASE_ANGRIFF;
        d.alter = 1.0f;
        spiel.zustandVeraenderbar().feldKs.geschuetz.drohnen.push_back(d);

        spiel.schritt({});
        CHECK(zaehleEv(spiel, EreignisArt::JaegerDrohneExplosion) == 0);
        CHECK(spiel.zustand().feldKs.geschuetz.drohnen.size() == 1u);
        CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    }

    SUBCASE("Luftraum mit < 3 freien Plaetzen verbraucht die 8-Kill-Serie nicht") {
        Spiel spiel(offeneWellenKarteGeschuetz(), werte, 62, loadoutGeschuetz());
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        // 13 von 15 Plätzen belegt -> nur 2 frei (< 3 benötigt)
        for (std::size_t i = 0; i < MAX_JAEGER_DROHNEN - 2; ++i) {
            JaegerDrohne d;
            d.id = static_cast<std::uint16_t>(1000 + i);
            d.besitzer = 0;
            d.ort = {static_cast<float>(i) - 6.0f, 4.0f, 12.0f};
            d.phase = JAEGER_PHASE_SUCHE;
            spiel.zustandVeraenderbar().feldKs.geschuetz.drohnen.push_back(d);
        }
        macheBereit(spiel, 1);
        drueckeTaste(spiel, TASTE_STREAK_2);
        CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0u); // nicht verbraucht
        CHECK(spiel.zustand().spieler.ksGeschuetz.hinweis == KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL);
        CHECK(spiel.zustand().feldKs.geschuetz.drohnen.size() == MAX_JAEGER_DROHNEN - 2);
    }
}

TEST_CASE("KS Geschuetz: Aufstell-Modus (Ammar #9) – bereit ohne Ring, Abbruch verbraucht nichts, Client-Vorhersage 0 ms") {
    const auto werte = ladeTestWerte();
    Spiel spiel(offeneWellenKarteGeschuetz(), werte, 63, loadoutGeschuetz());
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    macheBereit(spiel, 0);
    spiel.schritt({});
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);

    // Abbruch per [RMB], erneuter Sentry-Taste und Waffenwechsel verbraucht nichts.
    for (const std::uint32_t abbruchTaste : {static_cast<std::uint32_t>(TASTE_ZIELEN),
                                             static_cast<std::uint32_t>(TASTE_STREAK_1),
                                             static_cast<std::uint32_t>(TASTE_WAFFE_2)}) {
        drueckeTaste(spiel, TASTE_STREAK_1);
        REQUIRE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
        drueckeTaste(spiel, abbruchTaste);
        CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
        CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
        CHECK(spiel.zustand().feldKs.geschuetz.sentries.empty());
        for (int t = 0; t < 60 && spiel.zustand().spieler.wechselAnteil > 0.0f; ++t) spiel.schritt({});
    }
    // Abbruch per EMP verbraucht nichts.
    drueckeTaste(spiel, TASTE_STREAK_1);
    REQUIRE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
    spiel.testSetzeBossEffekte(2.0f, 0.0f, false);
    spiel.schritt({});
    CHECK_FALSE(spiel.zustand().spieler.ksGeschuetz.sentryVorschau);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);

    // Client-Vorhersage: 0 ms Einstieg & [RMB]-Abbruch.
    Spiel client(offeneWellenKarteGeschuetz(), werte, 64, loadoutGeschuetz());
    client.zustandVeraenderbar().spieler.streakBereitMaske = 1u;
    client.schrittClientVorhersage({});
    CHECK_FALSE(client.zustand().spieler.ksGeschuetz.sentryVorschau);
    client.schrittClientVorhersage({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(client.zustand().spieler.ksGeschuetz.sentryVorschau);
    CHECK(client.zustand().spieler.ksGeschuetz.vorschauFrei);
    client.schrittClientVorhersage({TASTE_ZIELEN, 0.0f, 0.0f});
    CHECK_FALSE(client.zustand().spieler.ksGeschuetz.sentryVorschau);
}
