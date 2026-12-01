// Tests fuer Serien, Medaillen und Kill-Feed (M5a, PLAN.md „Festlegungen fuer M5“):
// Fuer jede Serie und jede Medaille, wann sie zaehlt und wann nicht, mit den XP aus
// config\player.toml. Ob etwas eine Medaille ist, entscheidet der Spielkern.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/net.h"

#include <cmath>
#include <memory>
#include <set>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

const Vec3 BRUST{0.0f, 1.25f, 0.0f};
const Vec3 KOPF{0.0f, 1.66f, 0.0f};

// Echte Werte, aber Puppen fallen beim ersten Treffer um und stehen nicht wieder auf.
template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte w = *ladeTestWerte();
    w.soldat.anzahl = 0;
    w.puppe.gesundheit = 1.0f;
    w.puppe.wiederkehrNach = 1000.0f;
    aenderung(w);
    return std::make_shared<const Werte>(w);
}
std::shared_ptr<const Werte> zerbrechlich() {
    return werteMit([](Werte&) {});
}

// Puppen auf einer leeren Flaeche; der Spieler steht im Nullpunkt und schaut nach +Z.
Karte puppenKarte(const std::vector<Vec3>& orte) {
    Karte karte = baueLeereKarte();
    for (const Vec3& ort : orte) karte.puppen.push_back({ort, PI, false});
    return karte;
}

// Leere Flaeche im Wellen-Modus (fuer echte Gegner und Faesser), ohne Wellen, Spieler unverwundbar.
std::unique_ptr<Spiel> wellenSpiel(std::shared_ptr<const Werte> werte, std::vector<Vec3> faesser = {}, Bau bau = {}) {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    k.faesser = std::move(faesser);
    auto spiel = std::make_unique<Spiel>(std::move(k), werte, 7, bau);
    spiel->stoppeWellen();
    spiel->setzeUnverwundbar(true);
    return spiel;
}

// Geht ins Visier, zielt auf einen Punkt und gibt genau einen Schuss ab.
void schiesseAuf(Spiel& spiel, Vec3 punkt, std::uint32_t extra = 0) {
    const Blick blick = zieleAuf(spiel, punkt);
    laufe(spiel, TASTE_ZIELEN | extra, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN | extra, blick.gier, blick.neigung});
}

// Ereignisse einer Art im letzten Takt, mit ihrem Wert (Serie: Kills, Medaille: welche).
std::vector<int> werteVon(const Spiel& spiel, EreignisArt art) {
    std::vector<int> werte;
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art == art) werte.push_back(e.wert);
    }
    return werte;
}

int medaillen(const Spiel& spiel, Medaille m) {
    return spiel.zustand().anzeige.medaillen[static_cast<std::size_t>(m)];
}

// Genau diese Medaillen (mit dieser Anzahl) wurden vergeben, und keine anderen.
void nurDiese(const Spiel& spiel, std::initializer_list<std::pair<Medaille, int>> erwartet = {}) {
    for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
        int soll = 0;
        for (const auto& [medaille, anzahl] : erwartet) {
            if (static_cast<int>(medaille) == m) soll = anzahl;
        }
        CAPTURE(medaillenName(static_cast<Medaille>(m)));
        CHECK(spiel.zustand().anzeige.medaillen[static_cast<std::size_t>(m)] == soll);
    }
}

int bonusXp(const Spiel& spiel) {
    int xp = 0;
    for (const FortschrittsEreignis& e : spiel.fortschrittsEreignisse()) {
        if (e.art == FortschrittsEreignis::Art::Serie || e.art == FortschrittsEreignis::Art::Medaille) xp += e.xp;
    }
    return xp;
}

} // namespace

TEST_CASE("Serien: Doppel-, Dreifach-, Vierfach-Kill, Rampage und Unaufhaltsam, mit Bonus-XP") {
    const auto werte = zerbrechlich();
    std::vector<Vec3> orte;
    for (int i = 0; i < 7; ++i) orte.push_back({-3.0f + static_cast<float>(i), 0.0f, 10.0f});
    Spiel spiel(puppenKarte(orte), werte, 1);
    const SerienWerte& s = werte->serien;
    const int erwartetXp[8] = {0, 0, s.xpDoppel, s.xpDreifach, s.xpVierfach, s.xpRampage, s.xpUnaufhaltsam, s.xpUnaufhaltsam};
    int summeBonus = 0;
    for (int i = 0; i < 7; ++i) {
        schiesseAuf(spiel, orte[static_cast<std::size_t>(i)] + BRUST);
        const int kills = i + 1;
        CAPTURE(kills);
        REQUIRE(spiel.zustand().anzeige.kills == kills);
        CHECK(spiel.zustand().anzeige.serie == kills);
        const std::vector<int> serien = werteVon(spiel, EreignisArt::Serie);
        if (kills == 1) {
            CHECK(serien.empty());
        } else {
            REQUIRE(serien.size() == 1);
            CHECK(serien[0] == kills);
            CHECK(bonusXp(spiel) == erwartetXp[kills]);
            summeBonus += erwartetXp[kills];
        }
    }
    CHECK(std::string(serienName(2)) == "Double Kill");
    CHECK(std::string(serienName(5)) == "Rampage");
    CHECK(std::string(serienName(7)) == "Unstoppable");
    CHECK(spiel.zustand().anzeige.besteSerie == 7);
    // Gesamt-XP: sieben Kills plus die Bonus-XP der Serien (keine Medaille dabei).
    CHECK(spiel.zustand().anzeige.xpGesamt == 7 * werte->soldat.xpKill + summeBonus);
    nurDiese(spiel);
}

TEST_CASE("Serien: Mehr als 3 s zwischen zwei Kills beendet die Serie, knapp darunter nicht") {
    const auto werte = zerbrechlich();
    const std::vector<Vec3> orte = {{-1.0f, 0.0f, 10.0f}, {0.0f, 0.0f, 10.0f}, {1.0f, 0.0f, 10.0f}};
    Spiel spiel(puppenKarte(orte), werte, 1);
    schiesseAuf(spiel, orte[0] + BRUST);
    REQUIRE(spiel.zustand().anzeige.kills == 1);
    // 3,2 s warten (dazu kommt noch das Zielen): keine Serie mehr.
    laufe(spiel, 0, sekunden(3.2f));
    CHECK(spiel.zustand().anzeige.serie == 0);
    schiesseAuf(spiel, orte[1] + BRUST);
    REQUIRE(spiel.zustand().anzeige.kills == 2);
    CHECK(werteVon(spiel, EreignisArt::Serie).empty());
    CHECK(spiel.zustand().anzeige.serie == 1);
    // 2 s warten plus Zielen bleibt unter 3 s: Doppel-Kill.
    laufe(spiel, 0, sekunden(2.0f));
    schiesseAuf(spiel, orte[2] + BRUST);
    REQUIRE(spiel.zustand().anzeige.kills == 3);
    CHECK(werteVon(spiel, EreignisArt::Serie) == std::vector<int>{2});
}

TEST_CASE("Kill-Feed: Waffe, Gegner und Kopfschuss stehen drin, hoechstens fuenf Zeilen, jede 5 s") {
    const auto werte = zerbrechlich();
    std::vector<Vec3> orte;
    for (int i = 0; i < 6; ++i) orte.push_back({-2.5f + static_cast<float>(i), 0.0f, 10.0f});
    Spiel spiel(puppenKarte(orte), werte, 1);
    schiesseAuf(spiel, orte[0] + KOPF);
    REQUIRE(spiel.zustand().anzeige.killFeed.size() == 1);
    const KillMeldung& k = spiel.zustand().anzeige.killFeed[0];
    CHECK(k.quelle == KillQuelle::Waffe);
    CHECK(k.waffe == static_cast<int>(WaffenKlasse::Sturmgewehr));
    CHECK(k.gegner == GegnerTyp::Soldat);
    CHECK(k.puppe);
    CHECK(k.kopf);
    CHECK_FALSE(k.durchWand);
    for (int i = 1; i < 6; ++i) schiesseAuf(spiel, orte[static_cast<std::size_t>(i)] + BRUST);
    REQUIRE(spiel.zustand().anzeige.kills == 6);
    CHECK(spiel.zustand().anzeige.killFeed.size() == 5);
    CHECK_FALSE(spiel.zustand().anzeige.killFeed.back().kopf);
    laufe(spiel, 0, sekunden(5.1f));
    CHECK(spiel.zustand().anzeige.killFeed.empty());
    nurDiese(spiel); // ein Kopfschuss allein ist noch kein Kopfjäger
}

TEST_CASE("Kill-Ereignis: sagt, ob es ein Kopfschuss war (M5a, Schritt 6: Ruck und eigener Ton)") {
    const auto werte = zerbrechlich();
    const std::vector<Vec3> orte = {{-1.0f, 0.0f, 10.0f}, {1.0f, 0.0f, 10.0f}};
    Spiel spiel(puppenKarte(orte), werte, 1);
    schiesseAuf(spiel, orte[0] + KOPF);
    CHECK(werteVon(spiel, EreignisArt::Kill) == std::vector<int>{1});
    schiesseAuf(spiel, orte[1] + BRUST);
    CHECK(werteVon(spiel, EreignisArt::Kill) == std::vector<int>{0});
    CHECK(spiel.zustand().anzeige.kills == 2);
}

TEST_CASE("Medaille Kopfjaeger: drei Kopfschuss-Kills hintereinander, ein Koerpertreffer dazwischen setzt zurueck") {
    const auto werte = zerbrechlich();
    std::vector<Vec3> orte;
    for (int i = 0; i < 7; ++i) orte.push_back({-3.0f + static_cast<float>(i), 0.0f, 10.0f});
    Spiel spiel(puppenKarte(orte), werte, 1);
    const Vec3 stelle[7] = {KOPF, KOPF, KOPF, BRUST, KOPF, KOPF, KOPF};
    const int erwartet[7] = {0, 0, 1, 1, 1, 1, 2};
    for (int i = 0; i < 7; ++i) {
        schiesseAuf(spiel, orte[static_cast<std::size_t>(i)] + stelle[i]);
        CAPTURE(i);
        REQUIRE(spiel.zustand().anzeige.kills == i + 1);
        CHECK(medaillen(spiel, Medaille::Kopfjaeger) == erwartet[i]);
    }
    CHECK(spiel.zustand().anzeige.kopfschuesse == 6);
    nurDiese(spiel, {{Medaille::Kopfjaeger, 2}});
}

TEST_CASE("Medaille Weitschuss: Kill aus mindestens 50 m, aus 30 m nicht") {
    // Im Schießstand stehen Puppen auf 30 und 60 m (die leere Fläche ist dafür zu klein).
    const auto werte = zerbrechlich();
    const Karte stand = baueSchiessstand();
    const Vec3 puppe30 = stand.puppen[schiessstand::PUPPE_30M].ort;
    const Vec3 puppe60 = stand.puppen[schiessstand::PUPPE_60M].ort;

    Spiel nah(stand, werte, 1);
    REQUIRE(laenge(puppe30 - nah.zustand().spieler.ort) < werte->medaillen.weitschussAb);
    schiesseAuf(nah, puppe30 + BRUST);
    REQUIRE(nah.zustand().anzeige.kills == 1);
    nurDiese(nah);

    Spiel weit(stand, werte, 1);
    REQUIRE(laenge(puppe60 - weit.zustand().spieler.ort) >= werte->medaillen.weitschussAb);
    schiesseAuf(weit, puppe60 + BRUST);
    REQUIRE(weit.zustand().anzeige.kills == 1);
    CHECK(medaillen(weit, Medaille::Weitschuss) == 1);
    CHECK(werteVon(weit, EreignisArt::Medaille) == std::vector<int>{static_cast<int>(Medaille::Weitschuss)});
    CHECK(bonusXp(weit) == werte->medaillen.xpFuer(Medaille::Weitschuss));
    nurDiese(weit, {{Medaille::Weitschuss, 1}});
}

TEST_CASE("Medaille Wandkill: Kill durch eine durchschlagene Wand, ohne Wand nicht") {
    const auto werte = zerbrechlich();
    Bau ap;
    const AttachmentWerte* teil = findeAttachment(*werte, "armor_piercing", WaffenKlasse::Sturmgewehr);
    REQUIRE(teil != nullptr);
    ap.in(teil->slot) = "armor_piercing";
    const Vec3 puppe{0.0f, 0.0f, 12.0f};

    Karte mitWand = puppenKarte({puppe});
    mitWand.bloecke.push_back(wand({0.0f, 1.5f, 10.0f}, {4.0f, 3.0f, schiessstand::DUENNE_WAND}));
    Spiel durch(mitWand, werte, 1, ap);
    schiesseAuf(durch, puppe + BRUST);
    REQUIRE(durch.zustand().anzeige.kills == 1);
    CHECK(durch.zustand().anzeige.killFeed.back().durchWand);
    nurDiese(durch, {{Medaille::Wandkill, 1}});

    Spiel frei(puppenKarte({puppe}), werte, 1, ap);
    schiesseAuf(frei, puppe + BRUST);
    REQUIRE(frei.zustand().anzeige.kills == 1);
    nurDiese(frei);
}

TEST_CASE("Medaille Kollateral: ein Schuss der Schrotflinte, zwei Kills; ein Kill allein zaehlt nicht") {
    const auto werte = werteMit([](Werte& w) { w.grundwaffe(WaffenKlasse::Schrotflinte).schrotStreuung = 6.0f; });
    Loadout schrot;
    schrot.primaer = WaffenKlasse::Schrotflinte;
    // Zwei Puppen Schulter an Schulter, gezielt wird genau zwischen sie.
    const std::vector<Vec3> zwei = {{-0.3f, 0.0f, 4.0f}, {0.3f, 0.0f, 4.0f}};
    Spiel spiel(puppenKarte(zwei), werte, 3, schrot);
    schiesseAuf(spiel, Vec3{0.0f, 0.0f, 4.0f} + BRUST);
    REQUIRE(spiel.zustand().waffe.schussNummer == 1);
    MESSAGE("Kills mit einem Schuss: " << spiel.zustand().anzeige.kills);
    CHECK(spiel.zustand().anzeige.kills == 2);
    // Die beiden Kills im selben Schuss sind auch ein Doppel-Kill.
    CHECK(werteVon(spiel, EreignisArt::Serie) == std::vector<int>{2});
    nurDiese(spiel, {{Medaille::Kollateral, 1}});

    Spiel allein(puppenKarte({{0.0f, 0.0f, 4.0f}}), werte, 3, schrot);
    schiesseAuf(allein, Vec3{0.0f, 0.0f, 4.0f} + BRUST);
    REQUIRE(allein.zustand().anzeige.kills == 1);
    nurDiese(allein);
}

TEST_CASE("Medaille Lautlos: Messer von hinten, unentdeckt; von vorn nicht") {
    const auto werte = ladeTestWerte();
    {
        auto spiel = wellenSpiel(werte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 1.5f}, 0.0f); // schaut weg
        laufe(*spiel, 0, 2);
        REQUIRE_FALSE(spiel->gegnerImKampf(g));
        laufe(*spiel, TASTE_MESSER, 1);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2);
        REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
        CHECK(spiel->zustand().anzeige.killFeed.back().quelle == KillQuelle::Messer);
        nurDiese(*spiel, {{Medaille::Lautlos, 1}});
    }
    {
        auto spiel = wellenSpiel(werte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 1.5f}, PI); // schaut her
        laufe(*spiel, 0, 2);
        laufe(*spiel, TASTE_MESSER, 1);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2);
        REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt); // 150 Schaden > 100
        nurDiese(*spiel);
    }
    {
        // Der Gegner hat den Spieler schon entdeckt (Kampf); dann geht der Spieler hinter ihn.
        auto spiel = wellenSpiel(werte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 5.0f}, PI); // schaut zum Spieler
        for (int t = 0; t < sekunden(6.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({0, 0.0f, 0.0f});
        REQUIRE(spiel->gegnerImKampf(g));
        const Vec3 gegner = spiel->zustand().soldaten[static_cast<std::size_t>(g)].figur.pos;
        spiel->versetzeSpieler(gegner + Vec3{0.0f, 0.0f, 1.4f}, PI);
        laufe(*spiel, TASTE_MESSER, 1, PI);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2, PI);
        REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
        nurDiese(*spiel); // im Kampf gibt es kein „Lautlos“, auch nicht von hinten
    }
}

TEST_CASE("Medaille Feuerwerk: ein Fass, zwei Kills; ein Fass mit nur einem Kill zaehlt nicht") {
    const auto werte = werteMit([](Werte& w) { w.fass.gesundheit = 1.0f; });
    {
        auto spiel = wellenSpiel(werte, {{0.0f, 0.0f, 12.0f}});
        const int a = spiel->setzeGegner(GegnerTyp::Soldat, {-1.2f, 0.0f, 12.5f}, 0.0f);
        const int b = spiel->setzeGegner(GegnerTyp::Soldat, {1.2f, 0.0f, 12.5f}, 0.0f);
        schiesseAuf(*spiel, {0.0f, 0.45f, 12.0f});
        laufe(*spiel, 0, 3);
        REQUIRE_FALSE(spiel->zustand().faesser[0].steht);
        CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(a)].lebt);
        CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(b)].lebt);
        CHECK(spiel->zustand().anzeige.killFeed.back().quelle == KillQuelle::Fass);
        nurDiese(*spiel, {{Medaille::Feuerwerk, 1}});
    }
    {
        auto spiel = wellenSpiel(werte, {{0.0f, 0.0f, 12.0f}});
        const int a = spiel->setzeGegner(GegnerTyp::Soldat, {-1.2f, 0.0f, 12.5f}, 0.0f);
        schiesseAuf(*spiel, {0.0f, 0.45f, 12.0f});
        laufe(*spiel, 0, 3);
        REQUIRE_FALSE(spiel->zustand().faesser[0].steht);
        REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(a)].lebt);
        nurDiese(*spiel);
    }
}

TEST_CASE("Medaille Volltreffer: eine Splittergranate, mehrere Kills; mit nur einem Kill nicht") {
    const auto werte = ladeTestWerte();
    // Wirft eine Granate (1 s gehalten) und wartet bis zur Explosion.
    auto werfen = [&](Spiel& spiel) {
        const float neigung = -0.05f;
        laufe(spiel, TASTE_GRANATE, sekunden(1.0f), 0.0f, neigung);
        int explosionen = 0;
        for (int t = 0; t < sekunden(werte->handgranate.zuender) && explosionen == 0; ++t) {
            spiel.schritt({0, 0.0f, neigung});
            explosionen += zaehle(spiel, EreignisArt::Explosion);
        }
        return explosionen;
    };
    {
        auto spiel = wellenSpiel(werte);
        for (float z = 6.0f; z <= 18.0f; z += 2.0f) spiel->setzeGegner(GegnerTyp::Soldat, {0.6f, 0.0f, z}, 0.0f);
        REQUIRE(werfen(*spiel) == 1);
        REQUIRE(spiel->zustand().anzeige.kills >= 2);
        CHECK(spiel->zustand().anzeige.killFeed.back().quelle == KillQuelle::Granate);
        nurDiese(*spiel, {{Medaille::Volltreffer, 1}});
    }
    {
        // Nur ein Gegner nah an der Stelle, an der die Granate liegen bleibt (etwa 12,8 m vor dem Spieler).
        auto spiel = wellenSpiel(werte);
        spiel->setzeGegner(GegnerTyp::Soldat, {0.6f, 0.0f, 12.0f}, 0.0f);
        REQUIRE(werfen(*spiel) == 1);
        REQUIRE(spiel->zustand().anzeige.kills == 1);
        nurDiese(*spiel);
    }
}

TEST_CASE("Medaille Auf Messers Schneide: Kill mit weniger als 20 Gesundheit") {
    const auto werte = zerbrechlich();
    const Vec3 puppe{0.0f, 0.0f, 10.0f};
    Spiel gesund(puppenKarte({puppe}), werte, 1);
    schiesseAuf(gesund, puppe + BRUST);
    REQUIRE(gesund.zustand().anzeige.kills == 1);
    nurDiese(gesund);

    Spiel knapp(puppenKarte({puppe}), werte, 1);
    // Bis auf 15 Gesundheit herunter (die Gesundheit steht in config\player.toml).
    knapp.schadeSpieler(knapp.zustand().spieler.panzerung + knapp.zustand().spieler.gesundheitMax - 15.0f,
                        {0.0f, 0.0f, -5.0f});
    REQUIRE(knapp.zustand().spieler.gesundheit < werte->medaillen.messersSchneideUnter);
    REQUIRE_FALSE(knapp.zustand().spieler.tot);
    schiesseAuf(knapp, puppe + BRUST);
    REQUIRE(knapp.zustand().anzeige.kills == 1);
    nurDiese(knapp, {{Medaille::MessersSchneide, 1}});
}

TEST_CASE("Medaille In Bewegung: Kill im Sprung und im Rutschen; im Stehen nicht") {
    const auto werte = zerbrechlich();
    {
        const Vec3 puppe{0.0f, 0.0f, 6.0f};
        Spiel spiel(puppenKarte({puppe}), werte, 1);
        const Blick blick = zieleAuf(spiel, puppe + BRUST);
        laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
        laufe(spiel, TASTE_ZIELEN | TASTE_SPRINGEN, 1, blick.gier, blick.neigung);
        laufe(spiel, TASTE_ZIELEN, 8, blick.gier, blick.neigung);
        REQUIRE_FALSE(spiel.zustand().spieler.amBoden);
        const Blick inDerLuft = zieleAuf(spiel, puppe + BRUST);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, inDerLuft.gier, inDerLuft.neigung});
        REQUIRE(spiel.zustand().anzeige.kills == 1);
        nurDiese(spiel, {{Medaille::InBewegung, 1}});
    }
    {
        // Anlauf im Sprint, dann ducken: Der Spieler rutscht und schießt dabei aus der Hüfte.
        const Vec3 puppe{0.0f, 0.0f, 16.0f};
        Spiel spiel(puppenKarte({puppe}), werte, 1);
        laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, sekunden(1.0f));
        laufe(spiel, TASTE_VOR | TASTE_SPRINTEN | TASTE_DUCKEN, 2);
        REQUIRE(spiel.zustand().spieler.rutscht);
        int schuesse = 0;
        while (spiel.zustand().spieler.rutscht && spiel.zustand().anzeige.kills == 0 && schuesse < 30) {
            const Blick blick = zieleAuf(spiel, puppe + BRUST);
            spiel.schritt({TASTE_DUCKEN | TASTE_FEUERN, blick.gier, blick.neigung});
            ++schuesse;
        }
        REQUIRE(spiel.zustand().anzeige.kills == 1);
        nurDiese(spiel, {{Medaille::InBewegung, 1}});
    }
}

TEST_CASE("Medaille Dosenoeffner: Gepanzerter per Kopfschuss, wenn der Helm weg ist") {
    const auto werte = werteMit([](Werte& w) { w.gepanzerter.gesundheit = 1.0f; });
    auto spiel = wellenSpiel(werte);
    const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 12.0f}, 0.0f);
    const SoldatZustand& gz = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
    int schuesse = 0;
    while (gz.lebt && schuesse < 15) {
        const FigurPose pose = berechnePose(gz.figur);
        const Vec3 kopf = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Kopf)].welt, {0.0f, 0.0f, 0.0f});
        schiesseAuf(*spiel, kopf);
        ++schuesse;
    }
    REQUIRE_FALSE(gz.lebt);
    CHECK(spiel->zustand().anzeige.kopfschuesse == 1);
    nurDiese(*spiel, {{Medaille::Dosenoeffner, 1}});
}

TEST_CASE("Medaille Dosenoeffner zaehlt nicht: Gepanzerter per Koerpertreffer, Soldat per Kopfschuss") {
    const auto werte = werteMit([](Werte& w) {
        w.gepanzerter.gesundheit = 1.0f;
        w.soldat.gesundheit = 1.0f;
    });
    {
        auto spiel = wellenSpiel(werte);
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 12.0f}, 0.0f);
        schiesseAuf(*spiel, spiel->zustand().soldaten[static_cast<std::size_t>(g)].figur.pos + BRUST);
        REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
        nurDiese(*spiel);
    }
    {
        auto spiel = wellenSpiel(werte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 12.0f}, 0.0f);
        const SoldatZustand& gz = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
        const FigurPose pose = berechnePose(gz.figur);
        schiesseAuf(*spiel, transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Kopf)].welt, {0.0f, 0.0f, 0.0f}));
        REQUIRE_FALSE(gz.lebt);
        CHECK(spiel->zustand().anzeige.kopfschuesse == 1);
        nurDiese(*spiel);
    }
}

TEST_CASE("Fortschritt: Serien und Medaillen bringen Spieler-XP (nicht Waffen-XP) und werden gezaehlt") {
    const auto werte = zerbrechlich();
    Fortschritt f;
    FortschrittsEreignis serie;
    serie.art = FortschrittsEreignis::Art::Serie;
    serie.serie = 3;
    serie.xp = 100;
    FortschrittsEreignis medaille;
    medaille.art = FortschrittsEreignis::Art::Medaille;
    medaille.medaille = Medaille::Wandkill;
    medaille.xp = 75;
    bucheEreignis(f, *werte, serie);
    bucheEreignis(f, *werte, medaille);
    bucheEreignis(f, *werte, medaille);
    CHECK(f.spielerXp == 250);
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) CHECK(f.waffen[static_cast<std::size_t>(k)].xp == 0);
    CHECK(f.statistik.besteSerie == 3);
    CHECK(f.statistik.medaillen[static_cast<std::size_t>(Medaille::Wandkill)] == 2);

    // Beides steht im Spielstand und ist nach dem Laden wieder da.
    Fortschritt geladen;
    std::string fehler;
    REQUIRE(fortschrittAusText(alsText(f), &geladen, &fehler));
    CHECK(geladen.statistik.besteSerie == 3);
    CHECK(geladen.statistik.medaillen[static_cast<std::size_t>(Medaille::Wandkill)] == 2);
    CHECK(geladen.statistik.medaillen[static_cast<std::size_t>(Medaille::Kollateral)] == 0);
    for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) CHECK(std::string(medaillenName(static_cast<Medaille>(m))) != "?");
}

TEST_CASE("Zähler der Runde (M5d, Schritt 16): Schüsse, Treffer, weitester Treffer und Schaden zählen im Spielkern mit") {
    const auto werte = werteMit([](Werte& w) { w.soldat.gesundheit = 1000.0f; });
    auto spiel = wellenSpiel(werte);
    const AnzeigeZustand& a = spiel->zustand().anzeige;
    const std::size_t gewehr = static_cast<std::size_t>(WaffenKlasse::Sturmgewehr);
    CHECK(a.waffen[gewehr].schuesse == 0);
    CHECK(a.laengsterTreffer == doctest::Approx(0.0f));
    CHECK(a.schadenSumme == doctest::Approx(0.0f));

    // Ein Schuss daneben: zählt als Schuss, nicht als Treffer.
    schiesseAuf(*spiel, Vec3{8.0f, 6.0f, 20.0f});
    CHECK(a.waffen[gewehr].schuesse == 1);
    CHECK(a.waffen[gewehr].treffer == 0);
    CHECK(a.laengsterTreffer == doctest::Approx(0.0f));

    // Ein Gegner in 20 m: Der Treffer zählt, die Entfernung und der Schaden werden gemerkt.
    const int nah = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 20.0f}, PI);
    REQUIRE(nah >= 0);
    const float vorher = spiel->zustand().soldaten[static_cast<std::size_t>(nah)].gesundheit;
    schiesseAuf(*spiel, Vec3{0.0f, 0.0f, 20.0f} + BRUST);
    CHECK(a.waffen[gewehr].schuesse == 2);
    CHECK(a.waffen[gewehr].treffer == 1);
    CHECK(a.laengsterTreffer == doctest::Approx(20.0f).epsilon(0.08));
    const float verlust = vorher - spiel->zustand().soldaten[static_cast<std::size_t>(nah)].gesundheit;
    CHECK(verlust > 0.0f);
    CHECK(a.schadenSumme == doctest::Approx(verlust));
    // Die anderen Waffen bleiben bei 0, und die Summe der Runde (Treffsicherheit) stimmt mit der Waffe überein.
    CHECK(a.waffen[static_cast<std::size_t>(WaffenKlasse::Pistole)].schuesse == 0);
    CHECK(spiel->zustand().wellen.schuesse == 2);
    CHECK(spiel->zustand().wellen.treffer == 1);

    // Ein näherer Treffer senkt den weitesten Treffer nicht.
    const int ganzNah = spiel->setzeGegner(GegnerTyp::Soldat, {3.0f, 0.0f, 8.0f}, PI);
    REQUIRE(ganzNah >= 0);
    schiesseAuf(*spiel, Vec3{3.0f, 0.0f, 8.0f} + BRUST);
    CHECK(a.waffen[gewehr].treffer == 2);
    CHECK(a.laengsterTreffer == doctest::Approx(20.0f).epsilon(0.08));
    CHECK(a.schadenSumme > verlust);

    // Übungspuppen zählen weder für den weitesten Treffer noch für den Schaden.
    const std::vector<Vec3> orte = {{0.0f, 0.0f, 30.0f}};
    Spiel stand(puppenKarte(orte), zerbrechlich(), 1);
    schiesseAuf(stand, orte[0] + BRUST);
    CHECK(stand.zustand().anzeige.kills == 1);
    CHECK(stand.zustand().anzeige.laengsterTreffer == doctest::Approx(0.0f));
    CHECK(stand.zustand().anzeige.schadenSumme == doctest::Approx(0.0f));
}

TEST_CASE("Tor-Ansage (M5d, Schritt 16.2): Richtung eines Tors und sein Name") {
    // Norden ist -Z, Osten +X (wie die Tore des Industriegeländes).
    CHECK(himmelsrichtung({23.0f, 0.0f, -50.0f}) == 0);
    CHECK(himmelsrichtung({65.0f, 0.0f, 19.0f}) == 1);
    CHECK(himmelsrichtung({-5.0f, 0.0f, 50.0f}) == 2);
    CHECK(himmelsrichtung({-65.0f, 0.0f, 6.0f}) == 3);
    CHECK(std::string(torName(0)) == "North Gate");
    CHECK(std::string(torName(1)) == "East Gate");
    CHECK(std::string(torName(2)) == "South Gate");
    CHECK(std::string(torName(3)) == "West Gate");
    CHECK(std::string(torName(-1)).empty());
    // Die vier Eingänge des Industriegeländes liegen in vier verschiedenen Richtungen.
    const Karte gelaende = baueIndustriegelaende();
    REQUIRE(gelaende.eingaenge.size() == 4);
    int maske = 0;
    for (const Vec3& tor : gelaende.eingaenge) maske |= 1 << himmelsrichtung(tor);
    CHECK(maske == 15);
}

TEST_CASE("Koop-Auszeichnungen am Rundenende: 2-4 deterministische Titel-Karten aus echten Statistiken") {
    // 3 Koop-Spieler mit klaren Schwerpunkten -> 4 verschiedene Auszeichnungen, fair auf das Team verteilt.
    std::vector<RundenAuszeichnungSpieler> team = {
        {"Ammar (Du)", 119, 34, 3, 6, 2, 11, 8, 13480, 420, 7},
        {"Lukas", 96, 41, 1, 14, 4, 5, 6, 11920, 610, 7},
        {"Mila", 88, 22, 2, 9, 1, 16, 12, 10840, 290, 7},
    };
    const auto kartenA = berechneRundenAuszeichnungen(team, true, 4);
    const auto kartenB = berechneRundenAuszeichnungen(team, true, 4);
    REQUIRE(kartenA.size() == 4);
    REQUIRE(kartenA.size() == kartenB.size());
    for (std::size_t i = 0; i < kartenA.size(); ++i) {
        CHECK(kartenA[i].art == kartenB[i].art);
        CHECK(kartenA[i].spielerName == kartenB[i].spielerName);
        CHECK(kartenA[i].wert == kartenB[i].wert);
        CHECK(kartenA[i].nebenWert == kartenB[i].nebenWert);
    }

    // Sanitäter = Ammar (3 Revives), Teamplayer = Lukas (14 Vorlagen, 4 Retter),
    // Sprengmeister = Mila (16 Explosions-Kills), Kopfjäger = Lukas (41 Kopfschüsse) oder Spezialisten/Unkaputtbar.
    auto findeArt = [&](RundenAuszeichnungArt art) -> const RundenAuszeichnung* {
        for (const auto& a : kartenA) {
            if (a.art == art) return &a;
        }
        return nullptr;
    };
    const auto* sani = findeArt(RundenAuszeichnungArt::Sanitaeter);
    REQUIRE(sani != nullptr);
    CHECK(sani->spielerName == "Ammar (Du)");
    CHECK(sani->wert == 3);

    const auto* teamplayer = findeArt(RundenAuszeichnungArt::Teamplayer);
    REQUIRE(teamplayer != nullptr);
    CHECK(teamplayer->spielerName == "Lukas");
    CHECK(teamplayer->wert == 14);
    CHECK(teamplayer->nebenWert == 4);

    // Alle 3 Spieler sind in den 4 Karten vertreten (faire Verteilung).
    bool hatAmmar = false, hatLukas = false, hatMila = false;
    for (const auto& a : kartenA) {
        hatAmmar = hatAmmar || a.spielerName == "Ammar (Du)";
        hatLukas = hatLukas || a.spielerName == "Lukas";
        hatMila = hatMila || a.spielerName == "Mila";
    }
    CHECK(hatAmmar);
    CHECK(hatLukas);
    CHECK(hatMila);

    // AFK-Spieler (0 Kills) darf nicht „Unkaputtbar“ gewinnen.
    std::vector<RundenAuszeichnungSpieler> mitAfk = {
        {"Aktiv", 45, 5, 0, 0, 0, 0, 0, 4200, 180, 4},
        {"Afk", 0, 0, 0, 0, 0, 0, 0, 0, 0, 4},
    };
    const auto kartenAfk = berechneRundenAuszeichnungen(mitAfk, true, 4);
    REQUIRE(kartenAfk.size() >= 2);
    for (const auto& a : kartenAfk) {
        if (a.art == RundenAuszeichnungArt::Unkaputtbar) {
            CHECK(a.spielerName == "Aktiv");
            CHECK(a.wert == 180);
        }
    }

    // Im Solo werden keine Koop-Titel (Sanitäter/Teamplayer) vergeben, aber 2-4 sinnvolle Solo-Karten.
    std::vector<RundenAuszeichnungSpieler> solo = {
        {"Ammar", 80, 28, 0, 0, 0, 9, 6, 9500, 240, 6},
    };
    const auto kartenSolo = berechneRundenAuszeichnungen(solo, false, 4);
    CHECK(kartenSolo.size() >= 2);
    CHECK(kartenSolo.size() <= 4);
    for (const auto& a : kartenSolo) {
        CHECK(a.art != RundenAuszeichnungArt::Sanitaeter);
        CHECK(a.art != RundenAuszeichnungArt::Teamplayer);
    }
}

TEST_CASE("Medaillen (Ausbau 30.11.2026): alle 33 Medaillen haben Namen, Kennung, Stufe und XP in player.toml") {
    const Werte& w = *ladeTestWerte();
    std::set<std::string> kennungen;
    for (int i = 0; i < MEDAILLEN_ANZAHL; ++i) {
        const Medaille m = static_cast<Medaille>(i);
        CAPTURE(i);
        CHECK(std::string(medaillenName(m)) != "?");
        const std::string k = medaillenKennung(m);
        CHECK(k != "?");
        CHECK(kennungen.insert(k).second);
        CHECK(w.medaillen.xpFuer(m) > 0);
        const MedaillenStufe st = medaillenStufe(m);
        CHECK((st == MedaillenStufe::Bronze || st == MedaillenStufe::Silber || st == MedaillenStufe::Gold));
    }
}

TEST_CASE("Medaillen (Ausbau 30.11.2026): Letzte Patrone, Ein-Schuss-Wunder und Tod von oben") {
    const auto werte = werteMit([](Werte& w) {
        w.sturmgewehr.schaden = 120.0f;
        w.sturmgewehr.magazin = 3;
        w.soldat.gesundheit = 100.0f;
    });
    // Erhöhte Plattform für den Spieler (+4 m über dem Gegner auf y = 0)
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    k.spielerStart = {0.0f, 4.0f, 0.0f};
    k.bloecke.push_back(wand({0.0f, 3.8f, 0.0f}, {4.0f, 0.4f, 4.0f}));
    Spiel spiel(std::move(k), werte, 7);
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 10.0f}, 0.0f);
    // Zwei Schüsse in die Luft, dann letzter Schuss (3. Kugel) trifft vollen Soldaten aus > 3 m Höhe
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, 10);
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, 10);
    CHECK(spiel.zustand().waffe.munition == 1);
    schiesseAuf(spiel, Vec3{0.0f, 0.0f, 10.0f} + BRUST);
    CHECK(medaillen(spiel, Medaille::LetztePatrone) == 1);
    CHECK(medaillen(spiel, Medaille::EinSchussWunder) == 1);
    CHECK(medaillen(spiel, Medaille::TodVonOben) == 1);
}

TEST_CASE("Medaillen (Ausbau 30.11.2026): Entschärft (Bomber nah) und Netzwerk-Roundtrip") {
    const auto werte = werteMit([](Werte& w) { w.sturmgewehr.schaden = 120.0f; });
    auto spiel = wellenSpiel(werte);
    // Bomber auf 3.5 m (< 5 m)
    spiel->setzeGegner(GegnerTyp::Bomber, {0.0f, 0.0f, 3.5f}, 0.0f);
    schiesseAuf(*spiel, Vec3{0.0f, 0.0f, 3.5f} + BRUST);
    CHECK(medaillen(*spiel, Medaille::Entschaerft) == 1);

    // Netzwerk-Roundtrip der sparsam codierten 33 Medaillen im Snapshot
    PaketSnapshot snap;
    snap.spieler.ort = {1.0f, 0.0f, 2.0f};
    snap.medaillen[static_cast<std::size_t>(Medaille::Unantastbar)] = 2;
    snap.medaillen[static_cast<std::size_t>(Medaille::LetzterAtemzug)] = 1;
    snap.medaillen[static_cast<std::size_t>(Medaille::Demontiert)] = 3;
    const auto paket = packeSnapshot(snap);
    PaketSnapshot entpackt;
    REQUIRE(entpackeSnapshot(paket.data(), paket.size(), entpackt));
    CHECK(entpackt.medaillen[static_cast<std::size_t>(Medaille::Unantastbar)] == 2);
    CHECK(entpackt.medaillen[static_cast<std::size_t>(Medaille::LetzterAtemzug)] == 1);
    CHECK(entpackt.medaillen[static_cast<std::size_t>(Medaille::Demontiert)] == 3);
    CHECK(entpackt.medaillen[static_cast<std::size_t>(Medaille::Kollateral)] == 0);
}
