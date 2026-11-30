// Automatische Kern-Tests für Boss-Offensive Phase 1:
// Pyromane (Flammenwerfer, Feuerfelder, Brandgranaten, Rückentank-Explosion),
// Das Phantom (Zickzack-3er-Shuriken-Salve, Teleport-Katana-Konter, Rauch, 0,5 s Stun, Cooldown),
// Der Techniker / Pionier (Schutz-Drohne + Regen, 3 Sentry Guns mit rotem Laser, EMP-Granaten,
// Drohnen-Explosion & Sentry-Aggro-Twist inkl. Koop-Mehrspieler-Fall),
// Wellen-Integration, Determinismus und Koop-Snapshot-MTU (< 1350 B).
#include "kern/bau.h"
#include "kern/figuren.h"
#include "kern/karte.h"
#include "kern/netz.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <string>

namespace {

std::shared_ptr<const milly::Werte> ladeBossWerte() {
    static std::shared_ptr<const milly::Werte> cache;
    if (!cache) {
        std::string fehler;
        auto w = milly::ladeWerte(std::string(MILLY_QUELLORDNER) + "/werte", &fehler);
        REQUIRE_MESSAGE(w.has_value(), fehler);
        cache = std::make_shared<const milly::Werte>(*w);
    }
    return cache;
}

float abstandXZ(milly::Vec3 a, milly::Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

// Schaut den Spieler exakt auf einen Weltpunkt an (Gier + Neigung, inkl. Rückstoß-Ausgleich).
milly::Eingabe zieleAuf(const milly::Spiel& spiel, milly::Vec3 ziel, std::uint32_t tasten = 0) {
    const milly::SpielerZustand& s = spiel.zustand().spieler;
    const milly::Vec3 auge = s.ort + milly::Vec3{0.0f, s.augenhoehe, 0.0f};
    const milly::Vec3 d = ziel - auge;
    const float flach = std::max(std::hypot(d.x, d.z), 1.0e-4f);
    milly::Eingabe e;
    e.tasten = tasten;
    e.gier = std::atan2(d.x, d.z) - s.rueckstossGier;
    e.neigung = std::clamp(std::atan2(d.y, flach) - s.rueckstossNeigung, -1.4f, 1.4f);
    return e;
}

} // namespace

TEST_CASE("Phase-1-Bosse: Werte-Grenzen, Wellen-Spawns und Sandkasten-API") {
    using namespace milly;
    const auto w = ladeBossWerte();

    CHECK(w->pyromane.gesundheit >= 900.0f);
    CHECK(w->pyromane.gesundheit <= 1100.0f);
    CHECK(w->phantom.gesundheit >= 300.0f);
    CHECK(w->phantom.gesundheit <= 750.0f);
    CHECK(w->phantom.shurikenAnzahl == 3);
    CHECK(w->phantom.shurikenSalveAbstand > 0.0f);
    CHECK(w->phantom.shurikenSchaden > 0.0f);
    CHECK(w->phantom.shurikenTempo > 10.0f);
    CHECK(w->phantom.shurikenPause > 0.1f);
    CHECK(w->phantom.shurikenReichweite > 10.0f);
    CHECK(w->phantom.betaebungDauer == doctest::Approx(0.50f));
    CHECK(w->techniker.gesundheit == doctest::Approx(850.0f));
    CHECK(w->techniker.sentryMax == 3);

    CHECK(istBossGegner(GegnerTyp::Pyromane));
    CHECK(istBossGegner(GegnerTyp::Phantom));
    CHECK(istBossGegner(GegnerTyp::Techniker));
    CHECK(istSpezialistGegner(GegnerTyp::Pyromane));
    CHECK(istSpezialistGegner(GegnerTyp::Phantom));
    CHECK(istSpezialistGegner(GegnerTyp::Techniker));

    // Sandkasten-Spawn funktioniert für alle 3 neuen Bosse.
    Spiel spiel(baueIndustriegelaende(), w, 42);
    spiel.stoppeWellen();
    const int iPyro = spiel.spawneGegnerImSandkasten(GegnerTyp::Pyromane);
    const int iPhan = spiel.spawneGegnerImSandkasten(GegnerTyp::Phantom);
    const int iTech = spiel.spawneGegnerImSandkasten(GegnerTyp::Techniker);
    REQUIRE(iPyro >= 0);
    REQUIRE(iPhan >= 0);
    REQUIRE(iTech >= 0);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(iPyro)].tankIntakt);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(iTech)].drohneAktiv);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(iTech)].schildFeldAktiv);

    // Wellen-Modus ab Welle 6/7/9: alle 3 Bosse sind in wellen.toml aktiviert und erscheinen.
    CHECK(w->wellen.pyromaneAbWelle <= 8);
    CHECK(w->wellen.phantomAbWelle <= 8);
    CHECK(w->wellen.technikerAbWelle <= 10);
    CHECK(w->wellen.pyromaneMax >= 1);
    CHECK(w->wellen.phantomMax >= 1);
    CHECK(w->wellen.technikerMax >= 1);
}

TEST_CASE("Phase-1-Boss Pyromane: Flammenwerfer, Feuerfelder und zerstörbarer Rückentank") {
    using namespace milly;
    const auto w = ladeBossWerte();
    Spiel spiel(baueIndustriegelaende(), w, 101);
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(false);

    // Offener Platz auf dem Industriegelände.
    const Vec3 spielerOrt{0.0f, 0.0f, -6.0f};
    const Vec3 pyroOrt{0.0f, 0.0f, 1.5f};
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    const int idx = spiel.setzeGegner(GegnerTyp::Pyromane, pyroOrt, PI); // schaut zum Spieler (-Z)
    REQUIRE(idx >= 0);
    spiel.setzeGegnerStehen(true);

    // 1. Flammenwerfer + Feuerfeld prüfen: Pyromane sieht Spieler auf 7,5 m und sprüht Feuer.
    const float hpStart = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
    bool sahFlamme = false;
    bool sahFlammeEvent = false;
    bool sahFeuerfeld = false;
    Eingabe ruhig = zieleAuf(spiel, pyroOrt + Vec3{0.0f, 1.2f, 0.0f}, 0);
    for (int t = 0; t < 210; ++t) {
        spiel.schritt(ruhig);
        if (spiel.zustand().soldaten[static_cast<std::size_t>(idx)].flammeAktiv) sahFlamme = true;
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::PyroFlamme) sahFlammeEvent = true;
        }
        for (const Feuerfeld& ff : spiel.zustand().feuerfelder) {
            if (ff.besitzer < 0) sahFeuerfeld = true;
        }
        if (sahFlamme && sahFlammeEvent && sahFeuerfeld) break;
    }
    CHECK(sahFlamme);
    CHECK(sahFlammeEvent);
    CHECK(sahFeuerfeld);
    CHECK(spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung < hpStart);

    // 2. Rückentank-Schwachstelle: Spieler flankiert direkt hinter den Pyromanen und zerschießt den Tank.
    // Daneben ein normaler Soldat als Umgebungs-Testziel für die Tank-Explosion.
    spiel.heileUndPlattenVoll();
    spiel.setzeUnverwundbar(true);
    // Werte VOR setzeGegner kopieren (push_back auf z_.soldaten kann den Vektor umlegen!).
    const Vec3 pyroPos = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur.pos;
    const float pyroDir = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur.richtung;
    const Vec3 pyroVorn{std::sin(pyroDir), 0.0f, std::cos(pyroDir)};
    const Vec3 pyroRechts{-std::cos(pyroDir), 0.0f, std::sin(pyroDir)};
    const int nebenIdx = spiel.setzeGegner(GegnerTyp::Soldat, pyroPos + pyroRechts * 2.5f, pyroDir);
    REQUIRE(nebenIdx >= 0);
    const float nebenHpVorher = spiel.zustand().soldaten[static_cast<std::size_t>(nebenIdx)].gesundheit;

    // Spieler flankiert 4,5 m direkt hinter dem Rücken des Pyromanen und zielt exakt auf Tank-Mitte.
    const Vec3 flankOrt = pyroPos - pyroVorn * 4.5f;
    spiel.versetzeSpieler(flankOrt, pyroDir);
    const float pyroHpVorher = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].gesundheit;
    bool tankExplodiert = false;
    for (int t = 0; t < 180 && !tankExplodiert; ++t) {
        const SoldatZustand& p = spiel.zustand().soldaten[static_cast<std::size_t>(idx)];
        const Vec3 tankMitte = berechnePyroTank(p.figur).mitte;
        const Eingabe schuss = zieleAuf(spiel, tankMitte, TASTE_FEUERN | TASTE_ZIELEN);
        spiel.schritt(schuss);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::PyroTankExplosion) tankExplodiert = true;
        }
    }
    REQUIRE(tankExplodiert);
    const SoldatZustand& pyroNach = spiel.zustand().soldaten[static_cast<std::size_t>(idx)];
    CHECK_FALSE(pyroNach.tankIntakt);
    CHECK_FALSE(pyroNach.flammeAktiv);
    CHECK(pyroNach.taumelt);
    CHECK(pyroNach.gesundheit <= pyroHpVorher - w->pyromane.tankExplosionSchaden + 1.0f);
    // Umgebungsschaden hat den nahen Soldaten getroffen!
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(nebenIdx)].gesundheit < nebenHpVorher);

    // 3. Nach dem Taumeln bleibt der Flammenwerfer dauerhaft aus -> wechselt auf Reserve-Pistole.
    bool flammeWiederAn = false;
    bool reserveSchuss = false;
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    for (int t = 0; t < 360; ++t) {
        spiel.schritt(zieleAuf(spiel, pyroOrt + Vec3{0.0f, 1.2f, 0.0f}, 0));
        if (spiel.zustand().soldaten[static_cast<std::size_t>(idx)].flammeAktiv) flammeWiederAn = true;
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::GegnerPistole) reserveSchuss = true;
        }
        if (reserveSchuss) break;
    }
    CHECK_FALSE(flammeWiederAn);
    CHECK(reserveSchuss);
}

TEST_CASE("Phase-1-Boss Phantom: Teleport-Katana-Konter, Rauch, 0,5 s Betäubung & Cooldown") {
    using namespace milly;
    const auto w = ladeBossWerte();
    Spiel spiel(baueIndustriegelaende(), w, 202);
    spiel.stoppeWellen();

    // Spieler schaut nach +Z (gier = 0), Phantom steht 12 m vor ihm. Hinter dem Spieler ist freier Raum.
    const Vec3 spielerOrt{0.0f, 0.0f, -2.0f};
    const Vec3 phantomOrt{0.0f, 0.0f, 10.0f};
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    const int idx = spiel.setzeGegner(GegnerTyp::Phantom, phantomOrt, PI);
    REQUIRE(idx >= 0);

    const std::size_t rauchVorher = spiel.zustand().rauch.size();
    bool sahTeleport = false;
    bool sahKatanaZiehen = false;

    // Spieler schießt das Phantom an -> sofortiger Teleport hinter den Schützen!
    for (int t = 0; t < 30 && !sahTeleport; ++t) {
        const Vec3 brust = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur.pos + Vec3{0.0f, 1.2f, 0.0f};
        spiel.schritt(zieleAuf(spiel, brust, TASTE_FEUERN | TASTE_ZIELEN));
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::PhantomTeleport) sahTeleport = true;
            if (ev.art == EreignisArt::PhantomKatanaZiehen) sahKatanaZiehen = true;
        }
    }
    REQUIRE(sahTeleport);
    CHECK(sahKatanaZiehen);

    const SoldatZustand& ph = spiel.zustand().soldaten[static_cast<std::size_t>(idx)];
    // Direkt hinter dem Schützen (Spieler schaut +Z -> Phantom landet bei z < spielerOrt.z) und gültige Physik-Position!
    CHECK(ph.figur.pos.z < spielerOrt.z);
    CHECK(abstandXZ(ph.figur.pos, spielerOrt) < 3.5f);
    CHECK(spiel.physik().figurPasst(ph.figur.pos, false));
    CHECK(ph.teleportEffekt > 0.5f);
    CHECK(ph.katanaAnteil > 0.0f);
    // Rauchwolke neben Spieler gesetzt!
    CHECK(spiel.zustand().rauch.size() > rauchVorher);
    // Spieler genau für 0,5 s betäubt!
    CHECK(spiel.zustand().spieler.betaebtRest == doctest::Approx(0.50f).epsilon(0.05));

    // Während der 0,5 s Betäubung kann der Spieler nicht feuern, und das Phantom schlägt mit gewaltigem Katana-Schaden zu!
    const float hpVorHieb = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
    const int munitionVorStun = spiel.zustand().waffe.munition;
    bool sahKatanaHieb = false;
    bool schossImStun = false;
    for (int t = 0; t < 45; ++t) {
        Eingabe e;
        e.gier = 0.0f;
        e.tasten = (t < 15) ? TASTE_FEUERN : 0; // versucht während Betäubung zu feuern
        spiel.schritt(e);
        if (t < 15 && spiel.zustand().waffe.munition < munitionVorStun) schossImStun = true;
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::PhantomKatanaHieb && ev.wert == 1) sahKatanaHieb = true;
        }
    }
    CHECK_FALSE(schossImStun);
    CHECK(sahKatanaHieb);
    CHECK(spiel.zustand().spieler.betaebtRest == doctest::Approx(0.0f));
    const float schadenErlitten = hpVorHieb - (spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung);
    CHECK(schadenErlitten >= 100.0f); // gewaltiger Katana-Schaden (~135)

    // Cooldown-Prüfung: unmittelbar nach dem Überfall löst ein weiterer Treffer KEINEN zweiten Teleport aus!
    spiel.heileUndPlattenVoll();
    bool zweiterTeleport = false;
    for (int t = 0; t < 45; ++t) {
        const Vec3 brust = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur.pos + Vec3{0.0f, 1.2f, 0.0f};
        spiel.schritt(zieleAuf(spiel, brust, TASTE_FEUERN | TASTE_ZIELEN));
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::PhantomTeleport) zweiterTeleport = true;
        }
    }
    CHECK_FALSE(zweiterTeleport);
}

TEST_CASE("Phase-1-Boss Phantom: 3er-Shuriken-Salve statt Schusswaffe, Pause, Rotation & Treffer") {
    using namespace milly;
    const auto w = ladeBossWerte();
    Spiel spiel(baueIndustriegelaende(), w, 209);
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(false);

    const Vec3 spielerOrt{0.0f, 0.0f, -6.0f};
    const Vec3 phantomOrt{0.0f, 0.0f, 6.0f};
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    const int idx = spiel.setzeGegner(GegnerTyp::Phantom, phantomOrt, PI);
    REQUIRE(idx >= 0);
    spiel.setzeGegnerStehen(true);

    const float hpStart = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
    std::vector<int> wurfTakte;
    std::vector<int> wurfWerte;
    bool sahDmrEvent = false;
    bool sahGegnerSpur = false;
    bool drehungGesehen = false;
    float letzteDrehung = -1.0f;

    Eingabe ruhig = zieleAuf(spiel, phantomOrt + Vec3{0.0f, 1.2f, 0.0f}, 0);
    for (int t = 0; t < 180; ++t) {
        spiel.schritt(ruhig);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::PhantomShurikenWurf) {
                wurfTakte.push_back(t);
                wurfWerte.push_back(ev.wert);
            }
            if (ev.art == EreignisArt::GegnerDmr) sahDmrEvent = true;
        }
        for (const Leuchtspur& sp : spiel.zustand().spuren) {
            if (!sp.vomSpieler) sahGegnerSpur = true;
        }
        for (const Granate& g : spiel.zustand().granaten) {
            if (g.art == GRANATE_SHURIKEN) {
                if (letzteDrehung >= 0.0f && g.drehung > letzteDrehung + 0.1f) drehungGesehen = true;
                letzteDrehung = g.drehung;
            }
        }
        if (wurfTakte.size() >= 3 && (t - wurfTakte.back()) >= 30) break;
    }

    CHECK_FALSE(sahDmrEvent);
    CHECK_FALSE(sahGegnerSpur);
    REQUIRE(wurfTakte.size() == 3);
    CHECK(wurfWerte[0] == 1);
    CHECK(wurfWerte[1] == 2);
    CHECK(wurfWerte[2] == 3);

    // Die 3 Shurikens kommen kurz hintereinander (~shurikenSalveAbstand), nicht alle im selben Takt.
    const int erwTakte = static_cast<int>(std::lround(w->phantom.shurikenSalveAbstand * 60.0f));
    CHECK(wurfTakte[1] - wurfTakte[0] >= std::max(erwTakte - 2, 2));
    CHECK(wurfTakte[1] - wurfTakte[0] <= erwTakte + 2);
    CHECK(wurfTakte[2] - wurfTakte[1] >= std::max(erwTakte - 2, 2));
    CHECK(wurfTakte[2] - wurfTakte[1] <= erwTakte + 2);

    // Shurikens rotieren im Flug und treffen den Spieler.
    CHECK(drehungGesehen);
    CHECK(spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung < hpStart);

    // Nach Entfernen des Phantoms fliegen vorhandene Shurikens sauber aus und bleiben nicht hängen.
    spiel.entferneAlleGegner();
    for (int t = 0; t < 240; ++t) spiel.schritt(ruhig);
    int restShurikens = 0;
    for (const Granate& g : spiel.zustand().granaten) {
        if (g.art == GRANATE_SHURIKEN) ++restShurikens;
    }
    CHECK(restShurikens == 0);
}

TEST_CASE("Phase-1-Boss Techniker: Schutz-Drohne (Schutz + Regen), 3 Sentry Guns, EMP & Koop-Aggro-Twist") {
    using namespace milly;
    const auto w = ladeBossWerte();

    // --- Teil A: Schutzfeld, Regeneration, Sentry-Zerstörung & EMP im Solo ---
    {
        Spiel spiel(baueIndustriegelaende(), w, 303);
        spiel.stoppeWellen();
        spiel.setzeUnverwundbar(true);

        const Vec3 spielerOrt{0.0f, 0.0f, -10.0f};
        const Vec3 techOrt{0.0f, 0.0f, 2.0f};
        spiel.versetzeSpieler(spielerOrt, 0.0f);
        const int tIdx = spiel.setzeGegner(GegnerTyp::Techniker, techOrt, PI);
        REQUIRE(tIdx >= 0);
        spiel.setzeGegnerStehen(true);

        // Brusttreffer bei aktiver Drohne: Schaden ist durch drohneSchutzFaktor (0.55) reduziert.
        const float hpVoll = spiel.zustand().soldaten[static_cast<std::size_t>(tIdx)].gesundheit;
        const Vec3 brust = techOrt + Vec3{0.0f, 1.25f, 0.0f};
        for (int t = 0; t < 5; ++t) {
            spiel.schritt(zieleAuf(spiel, brust, t == 0 ? (TASTE_FEUERN | TASTE_ZIELEN) : TASTE_ZIELEN));
        }
        const float hpNachTreffer = spiel.zustand().soldaten[static_cast<std::size_t>(tIdx)].gesundheit;
        REQUIRE(hpNachTreffer < hpVoll);

        // 2 Sekunden warten: Schutz-Drohne regeneriert HP des Technikers!
        for (int t = 0; t < 120; ++t) spiel.schritt(zieleAuf(spiel, brust, 0));
        CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(tIdx)].gesundheit > hpNachTreffer + 5.0f);

        // Sentry Gun platzieren, roten Ziel-Laser & Schüsse prüfen, danach zerstören!
        const int sIdx = spiel.spawneSentryFuerTest(tIdx, Vec3{2.5f, 0.0f, -2.0f}, PI);
        REQUIRE(sIdx >= 0);
        bool sahLaser = false;
        bool sahSentrySchuss = false;
        for (int t = 0; t < 120; ++t) {
            spiel.schritt(zieleAuf(spiel, brust, 0));
            if (!spiel.zustand().sentries.empty() && spiel.zustand().sentries[0].laserAn) sahLaser = true;
            for (const Ereignis& ev : spiel.ereignisse()) {
                if (ev.art == EreignisArt::SentrySchuss) sahSentrySchuss = true;
            }
            if (sahLaser && sahSentrySchuss) break;
        }
        CHECK(sahLaser);
        CHECK(sahSentrySchuss);

        // Spieler zerschießt die Sentry Gun -> verschwindet sauber aus z_.sentries.
        for (int t = 0; t < 120 && !spiel.zustand().sentries.empty(); ++t) {
            const Vec3 sMitte = spiel.zustand().sentries[0].ort + Vec3{0.0f, 0.55f, 0.0f};
            spiel.schritt(zieleAuf(spiel, sMitte, TASTE_FEUERN | TASTE_ZIELEN));
        }
        CHECK(spiel.zustand().sentries.empty());

        // EMP-Granate vom Techniker trifft Spieler -> empRest > 0 & EmpExplosion-Ereignis!
        spiel.setzeGegnerStehen(false);
        bool sahEmp = false;
        for (int t = 0; t < 500 && !sahEmp; ++t) {
            spiel.schritt(zieleAuf(spiel, brust, 0));
            for (const Ereignis& ev : spiel.ereignisse()) {
                if (ev.art == EreignisArt::EmpExplosion) sahEmp = true;
            }
        }
        CHECK(sahEmp);
        CHECK(spiel.zustand().spieler.empRest > 0.5f);
    }

    // --- Teil B: Koop-Aggro-Twist (2 Spieler): Spieler 1 zerstört Drohne -> ALLE Sentry Guns visieren Spieler 1 an! ---
    {
        Spiel spiel(baueIndustriegelaende(), w, 404);
        spiel.aktiviereKoop(true);
        spiel.stoppeWellen();
        Loadout lo;
        REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Spieler0", lo));
        REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Spieler1", lo));

        // Techniker & 2 Sentry Guns direkt in freier Sichtlinie vor dem Koop-Startpunkt platzieren.
        const Vec3 start0 = spiel.zustandFuerSpieler(0).spieler.ort;
        const Vec3 start1 = spiel.zustandFuerSpieler(1).spieler.ort;
        const Vec3 mitte = (start0 + start1) * 0.5f;
        const Vec3 techOrt = mitte + Vec3{0.0f, 0.0f, 10.0f};
        const Vec3 s0Ort = mitte + Vec3{-2.2f, 0.0f, 6.0f};
        const Vec3 s1Ort = mitte + Vec3{2.2f, 0.0f, 6.0f};
        const int tIdx = spiel.setzeGegner(GegnerTyp::Techniker, techOrt, PI);
        REQUIRE(tIdx >= 0);
        spiel.setzeGegnerStehen(true);
        REQUIRE(spiel.spawneSentryFuerTest(tIdx, s0Ort, PI) >= 0);
        REQUIRE(spiel.spawneSentryFuerTest(tIdx, s1Ort, PI) >= 0);
        REQUIRE(spiel.zustand().sentries.size() == 2);

        // Spieler 1 schießt die Drohne ab -> beide Sentries müssen sofort Spieler 1 anvisieren!
        std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};

        // Einmal kurz ticken lassen, damit Sentries initial laufen.
        for (int t = 0; t < 5; ++t) spiel.schrittKoop(eing, aktiv);

        // Spieler 1 zielt exakt auf die schwebende Schutz-Drohne über der Schulter des Technikers und zerschießt sie!
        bool drohneExplodiert = false;
        int zerstoererWert = -1;
        const float techHpVorDrohne = spiel.zustand().soldaten[static_cast<std::size_t>(tIdx)].gesundheit;
        for (int t = 0; t < 180 && !drohneExplodiert; ++t) {
            const SoldatZustand& tk = spiel.zustand().soldaten[static_cast<std::size_t>(tIdx)];
            const Vec3 drohneMitte = berechneTechnikerDrohne(tk.figur).mitte;
            const SpielZustand z1 = spiel.zustandFuerSpieler(1);
            const Vec3 auge1 = z1.spieler.ort + Vec3{0.0f, z1.spieler.augenhoehe, 0.0f};
            const Vec3 d1 = drohneMitte - auge1;
            const float f1 = std::max(std::hypot(d1.x, d1.z), 1.0e-4f);
            eing[0] = Eingabe{};
            eing[1] = Eingabe{};
            eing[1].gier = std::atan2(d1.x, d1.z) - z1.spieler.rueckstossGier;
            eing[1].neigung = std::clamp(std::atan2(d1.y, f1) - z1.spieler.rueckstossNeigung, -1.4f, 1.4f);
            eing[1].tasten = TASTE_FEUERN | TASTE_ZIELEN;
            spiel.schrittKoop(eing, aktiv);
            for (const Ereignis& ev : spiel.ereignisse()) {
                if (ev.art == EreignisArt::DrohneExplosion && ev.wert >= 0) {
                    drohneExplodiert = true;
                    zerstoererWert = ev.wert;
                }
            }
        }
        REQUIRE(drohneExplodiert);
        CHECK(zerstoererWert == 1);

        const SoldatZustand& tkNach = spiel.zustand().soldaten[static_cast<std::size_t>(tIdx)];
        CHECK_FALSE(tkNach.drohneAktiv);
        CHECK_FALSE(tkNach.schildFeldAktiv);
        CHECK(tkNach.taumelt);
        CHECK(tkNach.gesundheit <= techHpVorDrohne - w->techniker.drohneExplosionSchaden + 1.0f);

        // Beide Sentries müssen sofort Spieler 1 als Prioritätsziel anvisieren!
        REQUIRE(spiel.zustand().sentries.size() == 2);
        for (const SentryZustand& s : spiel.zustand().sentries) {
            CHECK(s.prioAktiv);
            CHECK(s.prioSpielerId == 1);
            CHECK(s.zielSpieler == 1);
        }
        CHECK_FALSE(spiel.zustandFuerSpieler(0).spieler.sentryZielAktiv);
        CHECK(spiel.zustandFuerSpieler(1).spieler.sentryZielAktiv);
    }
}

TEST_CASE("Phase-1-Bosse: Determinismus und Koop-Snapshot-Sync unter 1350 B MTU") {
    using namespace milly;
    const auto w = ladeBossWerte();

    // 1. Determinismus: Zwei identische Läufe mit allen 3 Bossen + Sentry Gun liefern bitgleiche Prüfsumme.
    auto simuliere = [&]() {
        Spiel s(baueIndustriegelaende(), w, 7777);
        s.stoppeWellen();
        s.versetzeSpieler({0.0f, 0.0f, -8.0f}, 0.0f);
        s.setzeGegner(GegnerTyp::Pyromane, {-4.0f, 0.0f, 4.0f}, PI);
        s.setzeGegner(GegnerTyp::Phantom, {0.0f, 0.0f, 6.0f}, PI);
        const int tIdx = s.setzeGegner(GegnerTyp::Techniker, {4.0f, 0.0f, 5.0f}, PI);
        s.spawneSentryFuerTest(tIdx, {3.0f, 0.0f, 2.0f}, PI);
        Eingabe e{};
        for (int t = 0; t < 90; ++t) {
            e.tasten = (t == 15) ? TASTE_FEUERN : 0;
            s.schritt(e);
        }
        return s.pruefsumme();
    };
    CHECK(simuliere() == simuliere());

    // 2. Koop-Snapshot Roundtrip & MTU-Check (< 1350 B) mit allen 4 Mini-Bossen, 3 Sentries, 9 Mitspielern + 20 Gegnern!
    CHECK(NETZ_PROTOKOLL_VERSION == 15); // v15: Spieler-Profil (Aussehen im Hallo und LobbyZustand) // v14: Grundgerüst neue Feld-Ausrüstungen & Killserien
    PaketSnapshot snap;
    snap.serverTakt = 555;
    snap.spieler.betaebtRest = 0.48f;
    snap.spieler.empRest = 3.50f;
    snap.spieler.sentryZielAktiv = true;
    for (int p = 1; p < MAX_KOOP_SPIELER; ++p) {
        MitspielerZustand m;
        m.platz = p;
        m.name = "Mit" + std::to_string(p);
        m.aktiv = true;
        snap.mitspieler.push_back(m);
    }
    // Alle 4 Mini-Bosse (Pyromane, Phantom, Techniker, Juggernaut inkl. HVT/High-HP) + 20 reguläre Gegner
    {
        PaketSnapshot::GegnerEintrag py;
        py.index = 0;
        py.zustand.typ = GegnerTyp::Pyromane;
        py.zustand.tankIntakt = true;
        py.zustand.flammeAktiv = true;
        py.zustand.taumelt = false;
        py.zustand.gesundheit = 950.0f;
        py.zustand.maxGesundheit = 1600.0f; // z. B. HVT-skalierter Pyromane
        snap.gegner.push_back(py);

        PaketSnapshot::GegnerEintrag ph;
        ph.index = 1;
        ph.zustand.typ = GegnerTyp::Phantom;
        ph.zustand.katanaAnteil = 0.6f;
        ph.zustand.teleportEffekt = 0.85f;
        ph.zustand.gesundheit = 340.0f;
        ph.zustand.maxGesundheit = 680.0f;
        snap.gegner.push_back(ph);

        PaketSnapshot::GegnerEintrag tk;
        tk.index = 2;
        tk.zustand.typ = GegnerTyp::Techniker;
        tk.zustand.drohneAktiv = true;
        tk.zustand.schildFeldAktiv = true;
        tk.zustand.drohneHpAnteil = 0.75f;
        tk.zustand.gesundheit = 610.0f;
        tk.zustand.maxGesundheit = 850.0f;
        snap.gegner.push_back(tk);

        PaketSnapshot::GegnerEintrag jg;
        jg.index = 3;
        jg.zustand.typ = GegnerTyp::Juggernaut;
        jg.zustand.helm = true;
        jg.zustand.gesundheit = 7200.0f;
        jg.zustand.maxGesundheit = 15000.0f; // > 6500 HP ohne 6500-Clamp
        snap.gegner.push_back(jg);
    }
    for (int i = 4; i < 24; ++i) {
        PaketSnapshot::GegnerEintrag ge;
        ge.index = static_cast<std::uint16_t>(i);
        ge.zustand.typ = GegnerTyp::Soldat;
        ge.zustand.gesundheit = 100.0f;
        snap.gegner.push_back(ge);
    }
    // 3 aktive Sentry Guns mit rotem Ziel-Laser & Aggro-Priorität
    for (int i = 0; i < 3; ++i) {
        SentryZustand s;
        s.id = static_cast<std::uint16_t>(10 + i);
        s.besitzerTechniker = 2;
        s.ort = {static_cast<float>(i) * 3.0f, 0.0f, 4.0f};
        s.gier = 1.2f;
        s.neigung = -0.1f;
        s.gesundheit = 115.0f;
        s.gesundheitMax = 130.0f;
        s.laserAn = true;
        s.laserEnde = {0.0f, 1.2f, -6.0f};
        s.zielSpieler = 1;
        s.prioSpielerId = 1;
        s.prioAktiv = true;
        s.aufbauAnteil = 1.0f;
        snap.sentries.push_back(s);
    }

    const auto roh = packeSnapshot(snap);
    MESSAGE("Boss-Koop-Snapshot (4 Mini-Bosse + 20 Gegner + 3 Sentries + " << snap.mitspieler.size() << " Mitspieler): " << roh.size()
                                                                         << " Bytes");
    CHECK(roh.size() < 1350);

    PaketSnapshot aus;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), aus));
    CHECK(aus.spieler.betaebtRest == doctest::Approx(0.48f).epsilon(0.03));
    CHECK(aus.spieler.empRest == doctest::Approx(3.50f).epsilon(0.06));
    CHECK(aus.spieler.sentryZielAktiv);
    REQUIRE(aus.gegner.size() == 24);
    CHECK(aus.gegner[0].zustand.typ == GegnerTyp::Pyromane);
    CHECK(aus.gegner[0].zustand.tankIntakt);
    CHECK(aus.gegner[0].zustand.flammeAktiv);
    CHECK(aus.gegner[0].zustand.gesundheit == doctest::Approx(950.0f));
    CHECK(aus.gegner[0].zustand.maxGesundheit == doctest::Approx(1600.0f));
    CHECK(aus.gegner[1].zustand.typ == GegnerTyp::Phantom);
    CHECK(aus.gegner[1].zustand.katanaAnteil == doctest::Approx(0.6f).epsilon(0.08));
    CHECK(aus.gegner[1].zustand.teleportEffekt > 0.7f);
    CHECK(aus.gegner[1].zustand.gesundheit == doctest::Approx(340.0f));
    CHECK(aus.gegner[1].zustand.maxGesundheit == doctest::Approx(680.0f));
    CHECK(aus.gegner[2].zustand.typ == GegnerTyp::Techniker);
    CHECK(aus.gegner[2].zustand.drohneAktiv);
    CHECK(aus.gegner[2].zustand.schildFeldAktiv);
    CHECK(aus.gegner[2].zustand.drohneHpAnteil == doctest::Approx(0.75f).epsilon(0.05));
    CHECK(aus.gegner[2].zustand.gesundheit == doctest::Approx(610.0f));
    CHECK(aus.gegner[2].zustand.maxGesundheit == doctest::Approx(850.0f));
    CHECK(aus.gegner[3].zustand.typ == GegnerTyp::Juggernaut);
    CHECK(aus.gegner[3].zustand.helm);
    CHECK(aus.gegner[3].zustand.gesundheit == doctest::Approx(7200.0f));
    CHECK(aus.gegner[3].zustand.maxGesundheit == doctest::Approx(15000.0f));
    REQUIRE(aus.sentries.size() == 3);
    CHECK(aus.sentries[0].id == 10);
    CHECK(aus.sentries[0].laserAn);
    CHECK(aus.sentries[0].prioAktiv);
    CHECK(aus.sentries[0].prioSpielerId == 1);
    CHECK(aus.sentries[0].zielSpieler == 1);
    CHECK(aus.sentries[0].laserEnde.z == doctest::Approx(-6.0f).epsilon(0.02));

    // 3. v13: VEX 10-Spieler-Koop-Schild (> 6500 HP) bleibt im Snapshot ungekürzt erhalten.
    {
        PaketSnapshot vexSnap;
        vexSnap.vex.aktiv = true;
        vexSnap.vex.soldatIndex = 0;
        vexSnap.vex.phase = 2;
        vexSnap.vex.schildAktiv = true;
        vexSnap.vex.gesundheit = 24000.0f;
        vexSnap.vex.gesundheitMax = 39000.0f;
        vexSnap.vex.schild = 9850.0f;
        vexSnap.vex.schildMax = 11700.0f;
        const auto vexRoh = packeSnapshot(vexSnap);
        PaketSnapshot vexAus;
        REQUIRE(entpackeSnapshot(vexRoh.data(), vexRoh.size(), vexAus));
        CHECK(vexAus.vex.schild == doctest::Approx(9850.0f));
        CHECK(vexAus.vex.schildMax == doctest::Approx(11700.0f));
    }

    // 3b. Koop-Snapshot mit 3 fliegenden Shurikens bleibt unter 1350 B MTU und überträgt Drehung & Typ sauber.
    {
        PaketSnapshot shSnap = snap;
        if (shSnap.gegner.size() > 18) shSnap.gegner.resize(18);
        for (int k = 0; k < 3; ++k) {
            Granate sh;
            sh.art = GRANATE_SHURIKEN;
            sh.ort = {static_cast<float>(k - 1) * 0.6f, 1.35f, 3.0f};
            sh.tempo = {static_cast<float>(k - 1) * 4.0f, -0.2f, -33.0f};
            sh.vomGegner = true;
            sh.drehung = 1.2f + static_cast<float>(k) * 0.9f;
            shSnap.granaten.push_back(sh);
        }
        const auto shRoh = packeSnapshot(shSnap);
        MESSAGE("Boss-Koop-Snapshot + 3 Shurikens: " << shRoh.size() << " Bytes");
        CHECK(shRoh.size() < 1350);
        PaketSnapshot shAus;
        REQUIRE(entpackeSnapshot(shRoh.data(), shRoh.size(), shAus));
        REQUIRE(shAus.granaten.size() == 3);
        for (int k = 0; k < 3; ++k) {
            CHECK(shAus.granaten[static_cast<std::size_t>(k)].art == GRANATE_SHURIKEN);
            CHECK(shAus.granaten[static_cast<std::size_t>(k)].vomGegner);
            CHECK(shAus.granaten[static_cast<std::size_t>(k)].drehung ==
                  doctest::Approx(1.2f + static_cast<float>(k) * 0.9f).epsilon(0.01));
        }
    }

    // 4. Bug #9: HVT-Mini-Auftrag auf Mini-Boss aktualisiert auch SoldatZustand::maxGesundheit (Solo & Koop).
    {
        Spiel s(baueIndustriegelaende(), w, 909u);
        s.stoppeWellen();
        const int pyIdx = s.setzeGegner(GegnerTyp::Pyromane, {0.0f, 0.0f, 6.0f}, PI);
        REQUIRE(pyIdx >= 0);
        const float basisHp = s.zustand().soldaten[static_cast<std::size_t>(pyIdx)].gesundheit;
        const float hvtFaktor = std::max(w->miniAuftrag.hvtHpFaktor, 1.0f);
        s.testSetzeMiniAuftrag(MiniAuftragArt::Hvt, s.zustand().soldaten[static_cast<std::size_t>(pyIdx)].figur.pos, pyIdx, 45.0f);
        const SoldatZustand& hvt = s.zustand().soldaten[static_cast<std::size_t>(pyIdx)];
        CHECK(hvt.gesundheit == doctest::Approx(basisHp * hvtFaktor));
        CHECK(hvt.maxGesundheit == doctest::Approx(basisHp * hvtFaktor));
        CHECK(hvt.maxGesundheit >= hvt.gesundheit);
    }
}

TEST_CASE("M2 Flammenwerfer (Spezialwaffe): Kern-Vertrag, Flammenstrahl, Nachbrennen & Feuerfeld") {
    using namespace milly;
    const auto w = ladeBossWerte();

    CHECK(WAFFEN_ANZAHL == 17);
    CHECK(std::string(waffenKennung(WaffenKlasse::Flammenwerfer)) == "flammenwerfer");
    CHECK(waffeAusKennung("flammenwerfer") == WaffenKlasse::Flammenwerfer);
    CHECK(istSpezial(WaffenKlasse::Flammenwerfer));
    CHECK(waffenKategorie(WaffenKlasse::Flammenwerfer) == WaffenKategorie::Spezialwaffen);
    CHECK(w->fortschritt.waffeAbLevel[static_cast<int>(WaffenKlasse::Flammenwerfer)] >= 1);

    Loadout lo;
    lo.sekundaer = WaffenKlasse::Flammenwerfer;
    Spiel spiel(baueIndustriegelaende(), w, 505, lo);
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(true);
    const Vec3 spielerOrt{0.0f, 0.0f, -6.0f};
    const Vec3 gegnerOrt{0.0f, 0.0f, 0.5f};
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    const int gIdx = spiel.setzeGegner(GegnerTyp::Gepanzerter, gegnerOrt, PI);
    REQUIRE(gIdx >= 0);
    spiel.setzeGegnerStehen(true);

    // Auf Sekundär-/Spezialwaffe (Platz 2 -> Taste 2 = TASTE_WAFFE_2) wechseln.
    spiel.schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
    for (int t = 0; t < 60 && spiel.zustand().waffe.klasse != static_cast<int>(WaffenKlasse::Flammenwerfer); ++t) {
        spiel.schritt({});
    }
    REQUIRE(spiel.zustand().waffe.klasse == static_cast<int>(WaffenKlasse::Flammenwerfer));
    // Warten bis Ziehen abgeschlossen ist.
    for (int t = 0; t < 50; ++t) spiel.schritt({});

    const float hpVorher = spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].gesundheit;
    bool sahSchuss = false;
    bool sahFlammeEvent = false;
    for (int t = 0; t < 30; ++t) {
        const Vec3 brust = spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].figur.pos + Vec3{0.0f, 1.0f, 0.0f};
        spiel.schritt(zieleAuf(spiel, brust, TASTE_FEUERN));
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::Schuss) sahSchuss = true;
            if (ev.art == EreignisArt::PyroFlamme && ev.wert == static_cast<int>(WaffenKlasse::Flammenwerfer)) {
                sahFlammeEvent = true;
            }
        }
    }
    CHECK(sahSchuss);
    CHECK(sahFlammeEvent);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].gesundheit < hpVorher);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(gIdx)].brennt > 0.0f);
    CHECK_FALSE(spiel.zustand().feuerfelder.empty());
    CHECK(spiel.zustand().feuerfelder[0].besitzer == 0);
}

TEST_CASE("Phase-1-Boss Techniker EMP-Overhaul: Panzer-Schock, Sprint-Sperre, Laser/Gadgets/C4/Claymore & Sentry-Synergie") {
    using namespace milly;
    const auto w = ladeBossWerte();
    REQUIRE(w->techniker.empRadius >= 7.9f);
    REQUIRE(w->techniker.empDauer >= 5.9f);
    REQUIRE(w->techniker.empPanzerSchaden == 55);
    REQUIRE(w->techniker.empSchaden == 25);
    REQUIRE(w->techniker.empSchockDauer >= 1.7f);
    REQUIRE(w->techniker.empSchockTempoFaktor < 0.8f);
    REQUIRE(w->techniker.empSentryFaktor <= 0.55f);

    // 1. EMP zerstört platziertes C4 & Claymores im Radius ohne Explosion, schaltet Laser aus,
    //    bricht Platten-Einsetzen ab, zieht Panzerung ab und sperrt Sprint/Slide/Elektronik.
    {
        Loadout lo;
        lo.primaer = WaffenKlasse::Sturmgewehr;
        lo.bauVon(WaffenKlasse::Sturmgewehr) = bauAusText("seitenschiene=laser");
        lo.toedlich = ToedlichArt::C4;
        lo.feld = FeldAusruestungArt::Munitionskiste;

        Spiel spiel(baueIndustriegelaende(), w, 777, lo);
        spiel.stoppeWellen();
        spiel.setzeUnverwundbar(false);
        spiel.heileUndPlattenVoll();
        const float hpStart = spiel.zustand().spieler.gesundheit;
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.schritt({});
        REQUIRE(spiel.zustand().waffe.laserAn);

        // C4 vor dem Spieler werfen und kleben lassen.
        spiel.schritt({TASTE_GRANATE, 0.0f, -0.25f});
        for (int t = 0; t < 120 && !spiel.zustand().spieler.hatC4Aktiv; ++t) {
            spiel.schritt({0, 0.0f, -0.25f});
        }
        REQUIRE(spiel.zustand().spieler.hatC4Aktiv);

        // Zusätzlich je eine Claymore im EMP-Radius und außerhalb platzieren.
        WeltObjekt cmNah;
        cmNah.art = WeltObjektArt::Claymore;
        cmNah.ort = {0.5f, 0.0f, 2.2f};
        cmNah.gier = 0.0f;
        cmNah.besitzer = 0;
        cmNah.armRest = 0.0f;
        spiel.zustandVeraenderbar().weltObjekte.push_back(cmNah);

        WeltObjekt cmFern = cmNah;
        cmFern.ort = {0.0f, 0.0f, w->techniker.empRadius + 4.0f};
        spiel.zustandVeraenderbar().weltObjekte.push_back(cmFern);
        REQUIRE(spiel.zustand().weltObjekte.size() == 3);

        // Panzerung leicht reduzieren & Platten-Einsetzen starten.
        spiel.zustandVeraenderbar().spieler.panzerung = 100.0f;
        for (int t = 0; t < 6; ++t) {
            spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
        }
        REQUIRE(spiel.zustand().spieler.plattenAnteil > 0.01f);

        // Gegnerische EMP-Granate kurz vor dem Spieler zünden.
        Granate emp;
        emp.art = GRANATE_EMP;
        emp.vomGegner = true;
        emp.ort = {0.0f, 0.35f, 1.4f};
        emp.liegt = true;
        emp.zuender = 0.04f;
        spiel.zustandVeraenderbar().granaten.push_back(emp);

        bool sahEmpEvent = false;
        bool sahExplosion = false;
        for (int t = 0; t < 8 && !sahEmpEvent; ++t) {
            spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
            for (const Ereignis& ev : spiel.ereignisse()) {
                if (ev.art == EreignisArt::EmpExplosion) sahEmpEvent = true;
                if (ev.art == EreignisArt::Explosion) sahExplosion = true;
            }
        }
        CHECK(sahEmpEvent);
        CHECK_FALSE(sahExplosion); // C4/Claymore dürfen beim EMP-Kurzschluss NICHT explodieren!
        CHECK(spiel.zustand().spieler.empRest > 5.0f);
        CHECK(spiel.zustand().spieler.panzerung == doctest::Approx(45.0f).epsilon(0.5)); // 100 - 55
        CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(hpStart));
        CHECK(spiel.zustand().spieler.plattenAnteil == doctest::Approx(0.0f));
        CHECK_FALSE(spiel.zustand().waffe.laserAn);
        CHECK_FALSE(spiel.zustand().spieler.hatC4Aktiv);
        REQUIRE(spiel.zustand().weltObjekte.size() == 1);
        CHECK(spiel.zustand().weltObjekte[0].ort.z > w->techniker.empRadius + 2.0f);

        // Killstreaks, Feld-Ausrüstung, Ping und C4-Fernzündung sind unter EMP blockiert.
        spiel.zustandVeraenderbar().spieler.streakBereitMaske = 0x7u;
        spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
        CHECK(spiel.zustand().wellen.uavRest == doctest::Approx(0.0f));
        CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 1u);

        spiel.zustandVeraenderbar().spieler.feldLadung = 1.0f;
        spiel.schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        CHECK(spiel.zustand().weltObjekte.size() == 1); // keine Munitionskiste gelegt

        spiel.schritt({TASTE_PING, 0.0f, 0.0f});
        CHECK(spiel.zustand().pings.empty());

        spiel.zustandVeraenderbar().weltObjekte.push_back(cmFern);
        spiel.zustandVeraenderbar().weltObjekte.back().art = WeltObjektArt::C4;
        spiel.zustandVeraenderbar().spieler.hatC4Aktiv = true;
        spiel.schritt({TASTE_C4_ZUENDEN, 0.0f, 0.0f});
        bool sahC4Zuenden = false;
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::C4Zuenden) sahC4Zuenden = true;
        }
        CHECK_FALSE(sahC4Zuenden);
        CHECK(spiel.zustand().spieler.hatC4Aktiv);

        // Während des 1,8-s-EMP-Schocks sind Sprint & Slide gesperrt und Gehen verlangsamt.
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        for (int t = 0; t < 15; ++t) {
            spiel.schritt({TASTE_VOR | TASTE_SPRINTEN, 0.0f, 0.0f});
        }
        CHECK(spiel.zustand().spieler.sprintAnteil == doctest::Approx(0.0f));
        spiel.schritt({TASTE_VOR | TASTE_SPRINTEN | TASTE_DUCKEN, 0.0f, 0.0f});
        CHECK_FALSE(spiel.zustand().spieler.rutscht);

        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const Vec3 startSchock = spiel.zustand().spieler.ort;
        for (int t = 0; t < 40; ++t) {
            spiel.schritt({TASTE_VOR, 0.0f, 0.0f});
        }
        const float wegMitSchock = laenge(Vec3{spiel.zustand().spieler.ort.x - startSchock.x, 0.0f,
                                               spiel.zustand().spieler.ort.z - startSchock.z});

        // Nach Ablauf des Schocks (~1,9 s) greifen volles Gehtempo und Sprint wieder,
        // obwohl empRest (> 2 s) weiter läuft.
        for (int t = 0; t < 80; ++t) {
            spiel.schritt({});
        }
        CHECK(spiel.zustand().spieler.empRest > 2.0f);

        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const Vec3 startNormal = spiel.zustand().spieler.ort;
        for (int t = 0; t < 40; ++t) {
            spiel.schritt({TASTE_VOR, 0.0f, 0.0f});
        }
        const float wegNormal = laenge(Vec3{spiel.zustand().spieler.ort.x - startNormal.x, 0.0f,
                                            spiel.zustand().spieler.ort.z - startNormal.z});
        CHECK(wegMitSchock < wegNormal * 0.80f);

        for (int t = 0; t < 25; ++t) {
            spiel.schritt({TASTE_VOR | TASTE_SPRINTEN, 0.0f, 0.0f});
        }
        CHECK(spiel.zustand().spieler.sprintAnteil > 0.05f);
    }

    // 2. Ohne Panzerung verursacht die EMP-Granate 25 HP-Schaden.
    {
        Spiel spiel(baueIndustriegelaende(), w, 778);
        spiel.stoppeWellen();
        spiel.setzeUnverwundbar(false);
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        spiel.zustandVeraenderbar().spieler.panzerung = 0.0f;
        spiel.zustandVeraenderbar().spieler.gesundheit = 100.0f;

        Granate emp;
        emp.art = GRANATE_EMP;
        emp.vomGegner = true;
        emp.ort = {0.0f, 0.35f, 1.2f};
        emp.liegt = true;
        emp.zuender = 0.03f;
        spiel.zustandVeraenderbar().granaten.push_back(emp);
        for (int t = 0; t < 5; ++t) spiel.schritt({});
        CHECK(spiel.zustand().spieler.empRest > 5.0f);
        CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(75.0f).epsilon(0.5));
    }

    // 3. Sentry-Synergie: EMP-gestörtes Ziel wird deutlich schneller aufgeschaltet & beschossen.
    {
        auto messeSentryTakt = [&](bool mitEmp) -> int {
            Spiel s(baueIndustriegelaende(), w, 779);
            s.stoppeWellen();
            s.setzeUnverwundbar(true);
            s.versetzeSpieler({0.0f, 0.0f, -10.0f}, 0.0f);
            const int tIdx = s.setzeGegner(GegnerTyp::Techniker, {18.0f, 0.0f, 18.0f}, PI);
            REQUIRE(tIdx >= 0);
            const int seIdx = s.spawneSentryFuerTest(tIdx, {2.5f, 0.0f, -2.0f}, PI * 0.5f);
            REQUIRE(seIdx >= 0);
            s.setzeGegnerStehen(true);
            if (mitEmp) s.testSetzeBossEffekte(5.0f, 0.0f, false);
            for (int t = 0; t < 240; ++t) {
                s.schritt({});
                for (const Ereignis& ev : s.ereignisse()) {
                    if (ev.art == EreignisArt::SentrySchuss) return t;
                }
            }
            return 999;
        };
        const int ohneEmpTakt = messeSentryTakt(false);
        const int mitEmpTakt = messeSentryTakt(true);
        REQUIRE(ohneEmpTakt < 240);
        REQUIRE(mitEmpTakt < 240);
        CHECK(mitEmpTakt < ohneEmpTakt - 10);
    }
}
