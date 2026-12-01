// Tests für das Scharfschützengewehr (Sniper-Einschub, PLAN.md, Abschnitt 11, „Festlegungen für den
// Sniper-Einschub“): Repetieren, fest eingebautes Zielfernrohr, Wackeln und Atem anhalten, Durchschuss durch
// Gegner, Helm-Regel mit panzerbrechender Munition, Chambern, die eigenen Teile und die Freischaltung.
// Die Tests prüfen, was die Waffe ausmacht; die Zahlen kommen aus config\ (zum Feintunen).
// (Ohne Umlaute in den Testnamen, damit jede Konsole sie richtig zeigt.)
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

constexpr WaffenKlasse SNIPER = WaffenKlasse::Scharfschuetze, STURM = WaffenKlasse::Sturmgewehr;
const Vec3 BRUST{0.0f, 1.25f, 0.0f};

template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte w = *ladeTestWerte();
    w.soldat.anzahl = 0;
    aenderung(w);
    return std::make_shared<const Werte>(w);
}
std::shared_ptr<const Werte> grund() {
    static const std::shared_ptr<const Werte> w = werteMit([](Werte&) {});
    return w;
}
// Ohne Wackeln: für Tests, die genau treffen müssen.
std::shared_ptr<const Werte> ruhig() {
    static const std::shared_ptr<const Werte> w = werteMit([](Werte& x) { x.grundwaffe(SNIPER).wackeln = 0.0f; });
    return w;
}

Bau bauMit(const Werte& werte, std::initializer_list<const char*> ids, WaffenKlasse klasse = SNIPER) {
    Bau bau;
    for (const char* id : ids) {
        const AttachmentWerte* a = findeAttachment(werte, id, klasse);
        REQUIRE_MESSAGE(a != nullptr, "Teil fehlt: " << id << " an " << waffenKennung(klasse));
        bau.in(a->slot) = id;
    }
    return bau;
}

Loadout mit(WaffenKlasse primaer, const Bau& bau = {}) {
    Loadout l;
    l.primaer = primaer;
    l.bauVon(primaer) = bau;
    return l;
}

// Leere Fläche im Wellen-Modus (echte Gegner), ohne Wellen; der Spieler ist unverwundbar.
std::unique_ptr<Spiel> wellenSpiel(std::shared_ptr<const Werte> werte, const Loadout& loadout) {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 60.0f}, {60.0f, 0.0f, 0.0f}};
    auto spiel = std::make_unique<Spiel>(std::move(k), werte, 7, loadout);
    spiel->stoppeWellen();
    spiel->setzeUnverwundbar(true);
    return spiel;
}

Vec3 teilMitte(const Spiel& spiel, int gegner, TeilArt art) {
    const FigurPose pose = berechnePose(spiel.zustand().soldaten[static_cast<std::size_t>(gegner)].figur);
    return transformierePunkt(pose[static_cast<std::size_t>(art)].welt, {0.0f, 0.0f, 0.0f});
}

// Wartet, bis repetiert ist, geht ins Visier und schießt genau einmal auf ein Teil des Gegners.
void schiesseAufTeil(Spiel& spiel, int gegner, TeilArt art) {
    Blick blick = zieleAuf(spiel, teilMitte(spiel, gegner, art));
    laufe(spiel, TASTE_ZIELEN, sekunden(60.0f / spiel.waffe().feuerrate + spiel.waffe().zielzeit) + 3, blick.gier,
          blick.neigung);
    blick = zieleAuf(spiel, teilMitte(spiel, gegner, art));
    const int vorher = spiel.zustand().waffe.schussNummer;
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    REQUIRE(spiel.zustand().waffe.schussNummer == vorher + 1);
}

bool lebt(const Spiel& spiel, int gegner) {
    return spiel.zustand().soldaten[static_cast<std::size_t>(gegner)].lebt;
}

// Wie weit das Bild im Visier wackelt: größter Ausschlag (Bogenmaß) über so viele Takte.
float wackelAusschlag(Spiel& spiel, std::uint32_t tasten, int takte) {
    float groesster = 0.0f;
    for (int i = 0; i < takte; ++i) {
        spiel.schritt({tasten, 0.0f, 0.0f});
        const SpielerZustand& s = spiel.zustand().spieler;
        groesster = std::max(groesster, std::hypot(s.wackelGier, s.wackelNeigung));
    }
    return groesster;
}

} // namespace

// ---------------------------------------------------------------------------
// Werte, Teile, Freischaltung
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: Repetierer mit fest eingebautem Zielfernrohr, Name nur in weapons.toml") {
    const Werte& w = *grund();
    const WaffenWerte& g = w.grundwaffe(SNIPER);
    CHECK(WAFFEN_ANZAHL == 17);
    CHECK(waffenKennung(SNIPER) == std::string("sniper_rifle"));
    CHECK(g.klasse == SNIPER);
    CHECK_FALSE(g.name.empty());
    CHECK(istPrimaer(SNIPER));
    CHECK(g.pumpe);             // nach jedem Schuss wird repetiert
    CHECK_FALSE(g.automatisch);
    CHECK_FALSE(g.einzelnNachladen);
    CHECK(g.kugeln == 1);
    CHECK(g.optik == OptikArt::Zielfernrohr);
    CHECK(g.zoom >= 6.0f);
    CHECK(g.wackeln > 0.0f);
    CHECK(g.durchschussGegner >= 1);
    CHECK(g.nachladenLeer > 0.0f);
    // Ein Brusttreffer tötet Soldat und Stürmer, ein Kopftreffer auch die Gesundheit des Gepanzerten.
    CHECK(g.schaden * g.koerperFaktor >= w.soldat.gesundheit);
    CHECK(g.schaden * g.koerperFaktor >= w.stuermer.gesundheit);
    CHECK(g.schaden * g.kopfFaktor >= w.gepanzerter.gesundheit);
    // Hinter einem Gegner reicht der Schaden noch für einen zweiten Soldaten (Brust).
    CHECK(g.schaden * g.koerperFaktor * g.durchschussFaktor >= w.soldat.gesundheit);

    // Nackt: das eingebaute Zielfernrohr mit seinem Zoom.
    const WaffenWerte nackt = berechneWaffe(w, Bau{}, SNIPER);
    CHECK(nackt.optik == OptikArt::Zielfernrohr);
    CHECK(nackt.zielSichtfeld == doctest::Approx(1.0f / g.zoom));
    // Eine angebaute Optik ersetzt es, auch ohne Zoom (Rotpunkt).
    const WaffenWerte rot = berechneWaffe(w, bauMit(w, {"red_dot"}), SNIPER);
    CHECK(rot.optik == OptikArt::Rotpunkt);
    CHECK(rot.zoom == 0.0f);
    CHECK(rot.zielSichtfeld == doctest::Approx(g.zielSichtfeld));
    CHECK(rot.zielzeit < nackt.zielzeit);
    CHECK(rot.gewichtGesamt < nackt.gewichtGesamt);
    const WaffenWerte vier = berechneWaffe(w, bauMit(w, {"scope_4x"}), SNIPER);
    CHECK(vier.zoom == doctest::Approx(4.0f));
    CHECK(vier.zielzeit < nackt.zielzeit);
    // Die anderen Waffen haben weiter Kimme und Korn, auch mit Rotpunkt kein Zoom.
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse k = static_cast<WaffenKlasse>(i);
        if (k == SNIPER) continue;
        CAPTURE(waffenKennung(k));
        CHECK(berechneWaffe(w, Bau{}, k).zoom == 0.0f);
        CHECK(berechneWaffe(w, Bau{}, k).optik == OptikArt::Keine);
        CHECK(berechneWaffe(w, bauMit(w, {"red_dot"}, k), k).zoom == 0.0f);
        CHECK(berechneWaffe(w, Bau{}, k).wackeln == 0.0f);
    }
}

TEST_CASE("Sniper: 33 Teile, zwei davon nur fuer die L115A3, jedes wird auf einem Waffenlevel frei") {
    const Werte& w = *grund();
    int teile = 0;
    std::vector<std::string> ids;
    for (const AttachmentWerte* a : teileFuer(w, SNIPER)) {
        if (istKosmetik(a->slot)) continue;
        ++teile;
        ids.push_back(a->id);
        CAPTURE(a->id);
        CHECK(hatVorteil(*a));
    }
    CHECK(teile == 33);
    // Nur für die L115A3: Geradezug-Verschluss; der Halbautomatik-Umbau hat hier eigene Werte.
    CHECK(findeAttachment(w, "straight_pull", SNIPER) != nullptr);
    CHECK(findeAttachment(w, "straight_pull", STURM) == nullptr);
    CHECK(findeAttachment(w, "semi_auto_conversion", SNIPER) != nullptr);
    // Kein Unterlauf außer dem Zweibein, kein 8x als Teil (es ist fest dran).
    CHECK(findeAttachment(w, "bipod", SNIPER) != nullptr);
    for (const char* nicht : {"vertical_grip", "angled_grip", "grenade_launcher", "underbarrel_shotgun", "scope_8x", "holo",
                              "compensator", "mag_drum", "dual_mag", "fire_mode_conversion", "caliber_conversion"}) {
        CAPTURE(nicht);
        CHECK(findeAttachment(w, nicht, SNIPER) == nullptr);
    }
    // Freischaltung (M4b): sofort frei; jedes Teil steht genau einmal in der Liste der Waffenlevel.
    REQUIRE(w.fortschritt.geladen);
    CHECK(w.fortschritt.waffeAbLevel[static_cast<std::size_t>(SNIPER)] == 1);
    const auto& liste = w.fortschritt.teilAbLevel[static_cast<std::size_t>(SNIPER)];
    for (const std::string& id : ids) {
        CAPTURE(id);
        CHECK(std::count_if(liste.begin(), liste.end(), [&](const auto& e) { return e.first == id; }) == 1);
    }
}

// ---------------------------------------------------------------------------
// Repetieren, Chambern
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: nach jedem Schuss wird repetiert, man bleibt im Visier, der naechste Schuss kommt danach") {
    const auto werte = ruhig();
    const WaffenWerte& g = werte->grundwaffe(SNIPER);
    Spiel spiel(baueLeereKarte(), werte, 1, mit(SNIPER));
    laufe(spiel, TASTE_ZIELEN, sekunden(g.zielzeit) + 5);
    REQUIRE(spiel.zustand().spieler.zielAnteil > 0.99f);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, 0.0f, 0.0f});
    REQUIRE(spiel.zustand().waffe.schussNummer == 1);
    int repetieren = 0, zweiter = -1;
    float groessterHub = 0.0f, kleinstesZielen = 1.0f;
    for (int takt = 1; takt < 150; ++takt) {
        spiel.schritt({TASTE_ZIELEN | ((takt % 2 == 0) ? TASTE_FEUERN : 0u), 0.0f, 0.0f}); // ständig klicken
        repetieren += zaehle(spiel, EreignisArt::Pumpen);
        groessterHub = std::max(groessterHub, spiel.zustand().waffe.pumpAnteil);
        if (spiel.zustand().waffe.schussNummer == 1) {
            kleinstesZielen = std::min(kleinstesZielen, spiel.zustand().spieler.zielAnteil);
        }
        if (spiel.zustand().waffe.schussNummer == 2 && zweiter < 0) zweiter = takt;
    }
    MESSAGE("Zweiter Schuss nach " << zweiter << " Takten");
    CHECK(repetieren >= 1);
    CHECK(groessterHub > 0.5f);
    CHECK(kleinstesZielen > 0.99f); // beim Repetieren bleibt man im Zielfernrohr
    CHECK(zweiter >= sekunden(60.0f / g.feuerrate) - 1);
    CHECK(zweiter <= sekunden(60.0f / g.feuerrate) + 2);
}

TEST_CASE("Sniper: Nachladen aus leer dauert laenger (repetieren), sonst passt eine Patrone mehr hinein") {
    const auto werte = ruhig();
    const WaffenWerte& g = werte->grundwaffe(SNIPER);
    Spiel spiel(baueLeereKarte(), werte, 1, mit(SNIPER));
    // Leer schießen; nach dem letzten Schuss entfällt das leere Repetieren und die Waffe lädt nach ~0,30 s von selbst nach.
    int letzterSchuss = -1, start = -1;
    for (int takt = 0; !spiel.zustand().waffe.laedtNach && takt < 3000; ++takt) {
        const int vorher = spiel.zustand().waffe.schussNummer;
        spiel.schritt({(takt % 2 == 0 && spiel.zustand().waffe.munition > 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
        if (spiel.zustand().waffe.schussNummer != vorher) letzterSchuss = takt;
        if (spiel.zustand().waffe.laedtNach) start = takt;
    }
    REQUIRE(spiel.zustand().waffe.munition == 0);
    MESSAGE("Nachladen beginnt " << start - letzterSchuss << " Takte nach dem letzten Schuss");
    CHECK(start - letzterSchuss >= sekunden(0.25f));
    CHECK(start - letzterSchuss <= sekunden(0.45f));
    int takte = 0, durchladen = 0;
    while (spiel.zustand().waffe.laedtNach && takte < 2000) {
        spiel.schritt({0, 0.0f, 0.0f});
        durchladen += zaehle(spiel, EreignisArt::Durchladen);
        ++takte;
    }
    CHECK(std::abs(takte - sekunden(g.nachladezeit + g.nachladenLeer)) <= 2);
    CHECK(durchladen == 2); // Kammerstängel zurück und vor
    CHECK(spiel.zustand().waffe.munition == g.magazin);

    // Ein Schuss, dann nachladen: Eine Patrone steckt noch im Lauf (+1).
    laufe(spiel, 0, sekunden(1.0f));
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, sekunden(60.0f / g.feuerrate) + 3);
    spiel.schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    REQUIRE(spiel.zustand().waffe.laedtNach);
    laufe(spiel, 0, sekunden(g.nachladezeit) + 3);
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.munition == g.magazin + 1);
}

TEST_CASE("Sniper: Halbautomatik-Umbau schiesst ohne Repetieren, 10 Schuss, weniger Schaden") {
    const auto werte = ruhig();
    const Werte& w = *werte;
    auto klicke = [&](const Bau& bau, int* repetieren) {
        Spiel spiel(baueLeereKarte(), werte, 1, mit(SNIPER, bau));
        for (int takt = 0; takt < 120; ++takt) {
            spiel.schritt({(takt % 2 == 0) ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
            for (const Ereignis& e : spiel.ereignisse()) *repetieren += (e.art == EreignisArt::Pumpen && e.wert != 1) ? 1 : 0;
        }
        return spiel.zustand().waffe.schussNummer;
    };
    int ohneRep = 0, mitRep = 0;
    const int ohne = klicke({}, &ohneRep);
    const int mitUmbau = klicke(bauMit(w, {"semi_auto_conversion"}), &mitRep);
    CHECK(ohneRep > 0);
    CHECK(mitRep == 0);
    CHECK(mitUmbau > ohne);
    const WaffenWerte halb = berechneWaffe(w, bauMit(w, {"semi_auto_conversion"}), SNIPER);
    CHECK(halb.magazin == 2 * w.grundwaffe(SNIPER).magazin);
    CHECK(halb.schaden * halb.koerperFaktor < w.soldat.gesundheit); // ein Brusttreffer tötet keinen Soldaten mehr
    // Geradezug: repetiert schneller (kürzerer Abstand zwischen zwei Schüssen).
    CHECK(berechneWaffe(w, bauMit(w, {"straight_pull"}), SNIPER).feuerrate > w.grundwaffe(SNIPER).feuerrate * 1.5f);
}

// ---------------------------------------------------------------------------
// Treffer: Brust, Bein, Durchschuss, Helm, Wände
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: ein Brusttreffer toetet Soldat und Stuermer, ein Beintreffer nur den Stuermer") {
    auto spiel = wellenSpiel(ruhig(), mit(SNIPER));
    const int soldat = spiel->setzeGegner(GegnerTyp::Soldat, {-3.0f, 0.0f, 30.0f}, PI);
    const int stuermer = spiel->setzeGegner(GegnerTyp::Stuermer, {3.0f, 0.0f, 30.0f}, PI);
    REQUIRE(soldat >= 0);
    REQUIRE(stuermer >= 0);
    schiesseAufTeil(*spiel, soldat, TeilArt::OberschenkelLinks);
    CHECK(lebt(*spiel, soldat));
    schiesseAufTeil(*spiel, stuermer, TeilArt::OberschenkelLinks);
    CHECK_FALSE(lebt(*spiel, stuermer));
    schiesseAufTeil(*spiel, soldat, TeilArt::Brust);
    CHECK_FALSE(lebt(*spiel, soldat));
}

TEST_CASE("Sniper: die Kugel geht durch einen Gegner hindurch, zwei Kills geben Kollateral") {
    // Zwei Übungspuppen hintereinander (sie stehen still), Gesundheit wie ein Soldat.
    const auto werte = werteMit([](Werte& w) {
        w.grundwaffe(SNIPER).wackeln = 0.0f;
        w.puppe.gesundheit = w.soldat.gesundheit;
        w.puppe.wiederkehrNach = 1000.0f;
    });
    auto zweiPuppen = []() {
        Karte karte = baueLeereKarte();
        karte.puppen.push_back({{0.0f, 0.0f, 20.0f}, PI, false});
        karte.puppen.push_back({{0.0f, 0.0f, 26.0f}, PI, false});
        return karte;
    };
    Spiel spiel(zweiPuppen(), werte, 1, mit(SNIPER));
    const Blick blick = zieleAuf(spiel, Vec3{0.0f, 0.0f, 20.0f} + BRUST);
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    CHECK_FALSE(lebt(spiel, 0));
    CHECK_FALSE(lebt(spiel, 1));
    CHECK(spiel.zustand().anzeige.kills == 2);
    CHECK(spiel.zustand().anzeige.medaillen[static_cast<std::size_t>(Medaille::Kollateral)] == 1);

    // Mit der M4A1 bleibt die Kugel wie bisher im ersten Gegner stecken.
    const auto zaeh = werteMit([](Werte& w) { w.puppe.gesundheit = 10000.0f; });
    Spiel m4(zweiPuppen(), zaeh, 1, mit(STURM));
    laufe(m4, TASTE_ZIELEN, sekunden(m4.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    m4.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    CHECK(m4.zustand().soldaten[0].gesundheit < 10000.0f);
    CHECK(m4.zustand().soldaten[1].gesundheit == 10000.0f);
}

TEST_CASE("Sniper: der Helm haelt den ersten Kopftreffer ab, mit panzerbrechender Munition nicht") {
    const auto werte = ruhig();
    {
        auto spiel = wellenSpiel(werte, mit(SNIPER));
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 15.0f}, PI);
        REQUIRE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].helm);
        schiesseAufTeil(*spiel, g, TeilArt::Kopf);
        CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].helm);
        CHECK(lebt(*spiel, g));
        CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(g)].gesundheit == doctest::Approx(werte->gepanzerter.gesundheit));
        schiesseAufTeil(*spiel, g, TeilArt::Kopf); // ohne Helm reicht der zweite
        CHECK_FALSE(lebt(*spiel, g));
    }
    {
        auto spiel = wellenSpiel(werte, mit(SNIPER, bauMit(*werte, {"armor_piercing"})));
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 15.0f}, PI);
        schiesseAufTeil(*spiel, g, TeilArt::Kopf);
        CHECK_FALSE(lebt(*spiel, g));
        CHECK(spiel->zustand().helme.size() == 1); // der Helm fliegt trotzdem weg
        CHECK(spiel->zustand().anzeige.medaillen[static_cast<std::size_t>(Medaille::Dosenoeffner)] == 1);
    }
    {
        // Die M4A1 mit panzerbrechender Munition: unverändert, der Helm fängt alles ab.
        auto spiel = wellenSpiel(werte, mit(STURM, bauMit(*werte, {"armor_piercing"}, STURM)));
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 15.0f}, PI);
        schiesseAufTeil(*spiel, g, TeilArt::Kopf);
        CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(g)].gesundheit == doctest::Approx(werte->gepanzerter.gesundheit));
    }
}

TEST_CASE("Sniper: duenne Waende schafft sie immer, Buerowaende nur mit panzerbrechender Munition") {
    const auto werte = werteMit([](Werte& w) {
        w.grundwaffe(SNIPER).wackeln = 0.0f;
        w.puppe.gesundheit = 10000.0f;
    });
    auto schaden = [&](float dicke, const Bau& bau) {
        Karte karte = baueLeereKarte();
        karte.puppen.push_back({{0.0f, 0.0f, 12.0f}, PI, false});
        karte.bloecke.push_back(wand({0.0f, 1.5f, 8.0f}, {3.0f, 3.0f, dicke}));
        Spiel spiel(karte, werte, 1, mit(SNIPER, bau));
        const Blick blick = zieleAuf(spiel, Vec3{0.0f, 0.0f, 12.0f} + BRUST);
        laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        return 10000.0f - spiel.zustand().soldaten[0].gesundheit;
    };
    const Bau ap = bauMit(*werte, {"armor_piercing"});
    CHECK(schaden(0.12f, {}) > 0.0f);  // Holzwand im Schießstand
    CHECK(schaden(0.30f, {}) == 0.0f); // Bürowand
    CHECK(schaden(0.30f, ap) > 0.0f);
    CHECK(schaden(0.40f, ap) == 0.0f); // Zaunmauer (davor erscheinen die Gegner)
    CHECK(schaden(0.45f, ap) == 0.0f); // dicke Betonwand im Schießstand
}

// ---------------------------------------------------------------------------
// Wackeln und Atem anhalten
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: im Visier wackelt das Bild, geduckt weniger, mit Zweibein fast nicht; andere Waffen gar nicht") {
    const auto werte = grund();
    const float grad = gradZuBogen(werte->grundwaffe(SNIPER).wackeln);
    auto messe = [&](const Bau& bau, std::uint32_t tasten) {
        Spiel spiel(baueLeereKarte(), werte, 1, mit(SNIPER, bau));
        laufe(spiel, tasten, sekunden(1.5f));
        return wackelAusschlag(spiel, tasten, sekunden(6.0f));
    };
    const float stehend = messe({}, TASTE_ZIELEN);
    const float geduckt = messe({}, TASTE_ZIELEN | TASTE_DUCKEN);
    const float zweibein = messe(bauMit(*werte, {"bipod"}), TASTE_ZIELEN | TASTE_DUCKEN);
    MESSAGE("Wackeln (Grad): stehend " << stehend * 180.0f / PI << ", geduckt " << geduckt * 180.0f / PI
                                       << ", Zweibein " << zweibein * 180.0f / PI);
    CHECK(stehend > 0.5f * grad);
    CHECK(stehend < 1.4f * grad);
    CHECK(geduckt < 0.7f * stehend);
    CHECK(zweibein < 0.2f * stehend);
    // Aus der Hüfte wackelt nichts.
    {
        Spiel spiel(baueLeereKarte(), werte, 1, mit(SNIPER));
        CHECK(wackelAusschlag(spiel, 0, sekunden(2.0f)) == 0.0f);
    }
    // Die M4A1 mit 8x-Zielfernrohr wackelt nicht; der Blick bleibt bitgenau, wo er ist.
    {
        Spiel spiel(baueLeereKarte(), werte, 1, mit(STURM, bauMit(*werte, {"scope_8x"}, STURM)));
        CHECK(wackelAusschlag(spiel, TASTE_ZIELEN, sekunden(3.0f)) == 0.0f);
        CHECK(spiel.zustand().spieler.rueckstossGier == 0.0f);
        CHECK(spiel.zustand().spieler.rueckstossNeigung == 0.0f);
    }
}

TEST_CASE("Sniper: Umschalt im Visier haelt den Atem an, danach wackelt es staerker; nur mit neuem Druck") {
    // Zwei Spiele im Gleichschritt: Das Wackeln hat in beiden dieselbe Form, nur die Stärke unterscheidet sich.
    const auto werte = grund();
    Spiel normal(baueLeereKarte(), werte, 1, mit(SNIPER));
    Spiel atem(baueLeereKarte(), werte, 1, mit(SNIPER));
    auto beide = [&](std::uint32_t tastenAtem) {
        normal.schritt({TASTE_ZIELEN, 0.0f, 0.0f});
        atem.schritt({TASTE_ZIELEN | tastenAtem, 0.0f, 0.0f});
        const SpielerZustand& a = normal.zustand().spieler;
        const SpielerZustand& b = atem.zustand().spieler;
        const float n = std::hypot(a.wackelGier, a.wackelNeigung);
        return n > 1.0e-5f ? std::hypot(b.wackelGier, b.wackelNeigung) / n : 1.0f;
    };
    for (int t = 0; t < sekunden(2.0f); ++t) beide(0);
    // Neuer Druck auf Umschalt, dann halten.
    beide(TASTE_SPRINTEN);
    CHECK(atem.zustand().spieler.atemHaelt);
    float groessterAnteil = 0.0f;
    for (int t = 0; t < sekunden(ATEM_DAUER) - 2; ++t) {
        const float anteil = beide(TASTE_SPRINTEN);
        if (t > sekunden(0.8f)) groessterAnteil = std::max(groessterAnteil, anteil);
    }
    CHECK(atem.zustand().spieler.atemHaelt);
    MESSAGE("Atem angehalten: höchstens " << groessterAnteil * 100.0f << " % des normalen Wackelns");
    CHECK(groessterAnteil < 0.15f);
    for (int t = 0; t < 4; ++t) beide(TASTE_SPRINTEN); // die Luft geht aus
    CHECK_FALSE(atem.zustand().spieler.atemHaelt);
    CHECK(atem.zustand().spieler.atemNot > 0.0f);
    float kleinsterAnteil = 100.0f;
    for (int t = 0; t < sekunden(ATEM_NOT) - 6; ++t) {
        const float anteil = beide(TASTE_SPRINTEN);
        if (t > sekunden(0.8f)) kleinsterAnteil = std::min(kleinsterAnteil, anteil);
    }
    MESSAGE("Danach: mindestens " << kleinsterAnteil * 100.0f << " % des normalen Wackelns");
    CHECK(kleinsterAnteil > 1.5f);
    // Nach der Erholung ist die Luft wieder voll.
    laufe(atem, TASTE_ZIELEN, sekunden(ATEM_NOT + ATEM_ERHOLUNG + 0.5f));
    CHECK(atem.zustand().spieler.atem == doctest::Approx(1.0f));

    // Wer Umschalt schon vor dem Zielen hält (z. B. vom Sprinten), hält den Atem nicht an.
    Spiel zwei(baueLeereKarte(), werte, 1, mit(SNIPER));
    laufe(zwei, TASTE_SPRINTEN, 10);
    laufe(zwei, TASTE_SPRINTEN | TASTE_ZIELEN, sekunden(1.5f));
    CHECK_FALSE(zwei.zustand().spieler.atemHaelt);
    CHECK(zwei.zustand().spieler.atem == doctest::Approx(1.0f));
}

TEST_CASE("Sniper: zwei Laeufe mit Wackeln und Atem ergeben genau denselben Spielverlauf") {
    const auto werte = grund();
    auto lauf = [&]() {
        auto spiel = wellenSpiel(werte, mit(SNIPER));
        spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 25.0f}, PI);
        for (int t = 0; t < sekunden(8.0f); ++t) {
            std::uint32_t tasten = TASTE_ZIELEN;
            if (t > 90 && t < 200) tasten |= TASTE_SPRINTEN;
            if (t % 70 == 69) tasten |= TASTE_FEUERN;
            spiel->schritt({tasten, 0.01f * std::sin(0.05f * static_cast<float>(t)), 0.0f});
        }
        return spiel->pruefsumme();
    };
    CHECK(lauf() == lauf());
}

TEST_CASE("Sniper: der Bot kaempft mit der L115A3, und seine Aufnahme laeuft beim Abspielen exakt gleich ab") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.primaer = SNIPER;
    for (const char* szene : {"wellen", "schiessstand"}) {
        CAPTURE(szene);
        const int takte = std::string(szene) == "wellen" ? 60 * 50 : 60 * 30;
        const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 3, takte, szene, l);
        CHECK(loadoutAusText(aufnahme.bau).primaer == SNIPER);
        auto spiele = [&](int* kills, int* schuesse) {
            Spiel spiel(baueKarte(aufnahme.szene), werte, aufnahme.saat, loadoutAusText(aufnahme.bau));
            for (int t = 0; t < takte; ++t) spiel.schritt(aufnahme.fuerTakt(static_cast<std::size_t>(t)));
            *kills = spiel.zustand().anzeige.kills;
            *schuesse = spiel.zustand().waffe.schussNummer + spiel.zustand().ruhendeWaffe.schussNummer;
            return spiel.pruefsumme();
        };
        int killsA = 0, killsB = 0, schuesseA = 0, schuesseB = 0;
        const std::uint64_t a = spiele(&killsA, &schuesseA);
        const std::uint64_t b = spiele(&killsB, &schuesseB);
        MESSAGE("Bot mit der L115A3 (" << szene << "): " << killsA << " Kills mit " << schuesseA << " Schuessen");
        CHECK(a == b);
        CHECK(killsA == killsB);
        CHECK(schuesseA > 0);
        CHECK(killsA > 0);
    }
}

TEST_CASE("Sniper: nach dem letzten Schuss wird ohne leeres Repetieren direkt nachgeladen (auch bei einzelnen Klicks)") {
    const auto werte = ruhig();
    Spiel spiel(baueLeereKarte(), werte, 1, mit(SNIPER));
    int letzterSchuss = -1, start = -1, repetierenNachLetztem = 0;
    for (int takt = 0; takt < 900 && start < 0; ++takt) {
        // Ein Klick genau dann, wenn die Waffe wieder schussbereit ist (wie ein Spieler, der zügig weiterschießt).
        const bool bereit = spiel.zustand().waffe.pumpAnteil == 0.0f && spiel.zustand().waffe.munition > 0 && takt % 80 == 20;
        const int vorher = spiel.zustand().waffe.schussNummer;
        spiel.schritt({bereit ? TASTE_FEUERN : 0u, 0.0f, 0.0f});
        if (spiel.zustand().waffe.schussNummer != vorher) letzterSchuss = takt;
        if (letzterSchuss >= 0 && spiel.zustand().waffe.munition == 0) {
            for (const Ereignis& e : spiel.ereignisse()) repetierenNachLetztem += e.art == EreignisArt::Pumpen ? 1 : 0;
        }
        if (spiel.zustand().waffe.laedtNach) start = takt;
    }
    REQUIRE(start > 0);
    CHECK(repetierenNachLetztem == 0); // kein leeres Repetieren mehr beim leeren Magazin
    CHECK(start - letzterSchuss >= sekunden(0.25f));
    CHECK(start - letzterSchuss <= sekunden(0.45f));
}

TEST_CASE("Sniper: Schiessstand mit Scheibe und Puppe auf 150 m, beide frei vom Start aus") {
    using namespace schiessstand;
    const auto werte = ruhig();
    const Karte karte = baueSchiessstand();
    REQUIRE(static_cast<int>(karte.puppen.size()) > PUPPE_150M);
    const Vec3 puppe = karte.puppen[PUPPE_150M].ort;
    CHECK(std::hypot(puppe.x, puppe.z) == doctest::Approx(150.0f).epsilon(0.01));
    CHECK(SCHEIBEN_ENTFERNUNG[SCHEIBEN_ANZAHL - 1] == 150.0f);
    // Ein Kopfschuss vom Start aus auf die Puppe in 150 m: die L115A3 trifft und tötet (Schaden fällt bis 150 m
    // nur auf 80 %).
    Spiel spiel(karte, werte, 1, mit(SNIPER));
    const Blick blick = zieleAuf(spiel, puppe + Vec3{0.0f, 1.66f, 0.0f});
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 5, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(PUPPE_150M)].lebt);
    CHECK(spiel.zustand().anzeige.medaillen[static_cast<std::size_t>(Medaille::Weitschuss)] == 1);
}
