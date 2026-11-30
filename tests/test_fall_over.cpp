// Tests fuer das Umfallen (M5a, Schritt 3; PLAN.md „Festlegungen fuer M5“, Bereich „Umfallen“):
// Gelenke mit Grenzen (nichts verdreht sich mehr), der Koerper faellt in Schussrichtung, Schrot wirft
// staerker, Koerper bleiben 30 s liegen. Der Spielablauf darf sich dabei nicht aendern: Der Platz eines
// toten Gegners wird so frei wie vorher.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/physics.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

constexpr float DT_TEST = static_cast<float>(TAKT_DAUER);
// So weit darf ein Gelenk ueber seine Grenze hinaus: waehrend des Fallens (der Aufprall federt kurz nach)
// und wenn der Koerper liegt (dann bleibt nichts verdreht). Bogenmass bzw. Meter beim Abstand der Gelenkpunkte.
constexpr float TOLERANZ_FALLEN = 0.30f, TOLERANZ_LIEGT = 0.08f;
constexpr float RISS_FALLEN = 0.08f, RISS_LIEGT = 0.02f;
constexpr int LIEGT_AB_TAKT = 270; // nach 4,5 s

// Die Gelenke des Koerpers (wie in physics.cpp): Kind, Eltern, Gelenkpunkt im Einheitswuerfel des Kindes.
struct GelenkTest {
    TeilArt kind, eltern;
    Vec3 anker;
};
const GelenkTest GELENKE[] = {
    {TeilArt::Kopf, TeilArt::Brust, {0.0f, -0.5f, 0.0f}},
    {TeilArt::Brust, TeilArt::Huefte, {0.0f, -0.5f, 0.0f}},
    {TeilArt::OberarmLinks, TeilArt::Brust, {0.0f, 0.5f, 0.0f}},
    {TeilArt::UnterarmLinks, TeilArt::OberarmLinks, {0.0f, 0.5f, 0.0f}},
    {TeilArt::OberarmRechts, TeilArt::Brust, {0.0f, 0.5f, 0.0f}},
    {TeilArt::UnterarmRechts, TeilArt::OberarmRechts, {0.0f, 0.5f, 0.0f}},
    {TeilArt::OberschenkelLinks, TeilArt::Huefte, {0.0f, 0.5f, 0.0f}},
    {TeilArt::UnterschenkelLinks, TeilArt::OberschenkelLinks, {0.0f, 0.5f, 0.0f}},
    {TeilArt::FussLinks, TeilArt::UnterschenkelLinks, {0.0f, 0.39f, -0.22f}},
    {TeilArt::OberschenkelRechts, TeilArt::Huefte, {0.0f, 0.5f, 0.0f}},
    {TeilArt::UnterschenkelRechts, TeilArt::OberschenkelRechts, {0.0f, 0.5f, 0.0f}},
    {TeilArt::FussRechts, TeilArt::UnterschenkelRechts, {0.0f, 0.39f, -0.22f}},
};

const Mat4& teil(const LeichenTeile& t, TeilArt a) { return t[static_cast<std::size_t>(a)]; }
const Mat4& teil(const FigurPose& p, TeilArt a) { return p[static_cast<std::size_t>(a)].welt; }

Vec3 achse(const Mat4& m, int i) { return normiert(Vec3{m.m[4 * i], m.m[4 * i + 1], m.m[4 * i + 2]}); }
// Richtung in den Achsen eines Teils (ohne seine Groesse).
Vec3 inTeil(const Mat4& m, Vec3 r) { return {skalar(r, achse(m, 0)), skalar(r, achse(m, 1)), skalar(r, achse(m, 2))}; }
float winkel(Vec3 a, Vec3 b) { return std::acos(std::clamp(skalar(normiert(a), normiert(b)), -1.0f, 1.0f)); }

// Beugung eines Scharniers wie in figures.cpp gezaehlt: positiv = das Kind-Teil schwingt nach hinten (Knie).
float beugung(const Mat4& eltern, const Mat4& kind) {
    const Vec3 a = achse(eltern, 0);
    Vec3 u = -achse(eltern, 1), v = -achse(kind, 1);
    u = normiert(u - a * skalar(u, a));
    v = normiert(v - a * skalar(v, a));
    return std::atan2(skalar(kreuz(u, v), a), skalar(u, v));
}
// Wie weit das Kind-Teil seitlich aus der Ebene des Scharniers kippt (0 = gar nicht).
float seitlich(const Mat4& eltern, const Mat4& kind) {
    return std::asin(std::clamp(std::fabs(skalar(achse(kind, 1), achse(eltern, 0))), 0.0f, 1.0f));
}
// Laengsachse vom Gelenk ins Kind-Teil.
Vec3 laengs(const Mat4& kind, Vec3 anker) { return normiert(ortVon(kind) - transformierePunkt(kind, anker)); }

bool endlich(const LeichenTeile& t) {
    for (const Mat4& m : t) {
        for (float f : m.m) {
            if (!std::isfinite(f)) return false;
        }
    }
    return true;
}

// Eine Flaeche als Boden, darauf ein Koerper aus einer Haltung. Liefert die Physik.
std::unique_ptr<Physik> bodenPhysik() {
    auto p = std::make_unique<Physik>();
    p->baueKarte({wand({0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f})});
    return p;
}

struct Haltung {
    std::string name;
    Figur figur;
};
std::vector<Haltung> haltungen() {
    std::vector<Haltung> h;
    Figur f;
    f.pos = {0.0f, 0.0f, 0.0f};
    f.schrittWeite = 0.0f;
    h.push_back({"steht", f});
    for (float phase : {0.0f, 1.2f, 2.5f, 4.0f, 5.5f}) {
        Figur l = f;
        l.schrittWeite = 1.0f;
        l.laufPhase = phase;
        h.push_back({"laeuft, Phase " + std::to_string(phase), l});
    }
    Figur a = f;
    a.anschlag = 1.0f;
    a.zucken = 1.0f;
    h.push_back({"im Anschlag, zuckt", a});
    for (float phase : {0.0f, 2.0f}) {
        Figur d = f;
        d.ducken = 1.0f;
        d.schrittWeite = 1.0f;
        d.laufPhase = phase;
        h.push_back({"geduckt, Phase " + std::to_string(phase), d});
    }
    // Juggernaut (24.11.2026): die dicke Figur (Figur::fuelle = 1) muss genauso sauber umfallen.
    Figur j = f;
    j.fuelle = 1.0f;
    h.push_back({"Juggernaut, steht", j});
    Figur jl = j;
    jl.schrittWeite = 1.0f;
    jl.laufPhase = 1.2f;
    jl.anschlag = 1.0f;
    h.push_back({"Juggernaut, laeuft im Anschlag", jl});
    return h;
}

} // namespace

TEST_CASE("Umfallen: Gelenke bleiben in ihren Grenzen, haengen zusammen, und der Koerper kommt zur Ruhe") {
    struct Stoss {
        TeilArt teil;
        Vec3 stoss;
    };
    const float gewehr = 160.0f, schrot = 160.0f * 2.2f, explosion = 240.0f;
    const std::vector<Stoss> stoesse = {
        {TeilArt::Kopf, Vec3{0.0f, 0.1f, 1.0f} * gewehr},
        {TeilArt::Brust, Vec3{0.7f, 0.0f, -0.7f} * schrot},
        {TeilArt::OberschenkelLinks, Vec3{-1.0f, 0.2f, 0.0f} * gewehr},
        {TeilArt::UnterarmRechts, Vec3{0.0f, 0.3f, -1.0f} * schrot},
        {TeilArt::FussRechts, Vec3{1.0f, 0.0f, 0.3f} * gewehr},
        {TeilArt::Brust, normiert(Vec3{0.3f, 0.8f, 0.5f}) * explosion},
    };

    int faelle = 0;
    float schlimmsteUeberschreitung = 0.0f, groessterRiss = 0.0f, groessteBewegungAmEnde = 0.0f;
    float ueberschreitungLiegt = 0.0f, rissLiegt = 0.0f;
    int spaetesteUnruhe = 0; // letzter Takt über alle Fälle, in dem sich noch ein Teil merklich bewegt hat
    std::string spaetesterFall;
    for (const Haltung& h : haltungen()) {
        const FigurPose start = berechnePose(h.figur);
        for (const Stoss& s : stoesse) {
            CAPTURE(h.name);
            CAPTURE(static_cast<int>(s.teil));
            auto physik = bodenPhysik();
            const int nummer = physik->erzeugeLeiche(start, {0.0f, 0.0f, 1.5f}, static_cast<int>(s.teil), s.stoss);

            // Gelenkpunkte im Eltern-Teil (fuer den Test "haengt zusammen").
            std::vector<Vec3> ankerImEltern;
            for (const GelenkTest& g : GELENKE) {
                Mat4 umgekehrt;
                REQUIRE(kehreUm(teil(start, g.eltern), &umgekehrt));
                ankerImEltern.push_back(transformierePunkt(umgekehrt, transformierePunkt(teil(start, g.kind), g.anker)));
            }
            // Hals und Ruecken: Abweichung von der Lage beim Tod (im Eltern-Teil).
            const Vec3 halsStart = inTeil(teil(start, TeilArt::Brust), laengs(teil(start, TeilArt::Kopf), {0.0f, -0.5f, 0.0f}));
            const Vec3 rueckenStart = inTeil(teil(start, TeilArt::Huefte), laengs(teil(start, TeilArt::Brust), {0.0f, -0.5f, 0.0f}));
            // Knoechel: Grenzen wie in physics.cpp, geoeffnet fuer die Haltung beim Tod.
            const float knoechelL = beugung(teil(start, TeilArt::UnterschenkelLinks), teil(start, TeilArt::FussLinks));
            const float knoechelR = beugung(teil(start, TeilArt::UnterschenkelRechts), teil(start, TeilArt::FussRechts));

            // Fuer jede Pruefung die schlimmste Ueberschreitung in diesem Fall (und in welchem Takt).
            std::vector<std::pair<std::string, float>> schlimmste;
            std::vector<int> schlimmsterTakt;
            auto ueber = [&](const std::string& name0, float wert, float min, float max, int takt) {
                const float u = std::max(min - wert, wert - max);
                const std::string name = name0 + (takt >= LIEGT_AB_TAKT ? " (liegt)" : " (faellt)");
                for (std::size_t i = 0; i < schlimmste.size(); ++i) {
                    if (schlimmste[i].first != name) continue;
                    if (u > schlimmste[i].second) {
                        schlimmste[i].second = u;
                        schlimmsterTakt[i] = takt;
                    }
                    return;
                }
                schlimmste.push_back({name, u});
                schlimmsterTakt.push_back(takt);
            };
            LeichenTeile t{}, vorher{}, fenster{};
            int letzteUnruhe = 0;
            for (int takt = 0; takt < 330; ++takt) {
                physik->schritt(DT_TEST);
                REQUIRE(physik->leseLeiche(nummer, t));
                REQUIRE(endlich(t));
                // Alle halbe Sekunde: Hat sich seit dem letzten Mal ein Teil 2 cm oder mehr bewegt?
                if (takt % 30 == 29) {
                    if (takt > 29) {
                        float weg = 0.0f;
                        for (std::size_t k = 0; k < t.size(); ++k) weg = std::max(weg, laenge(ortVon(t[k]) - ortVon(fenster[k])));
                        if (weg >= 0.02f) letzteUnruhe = takt + 1;
                    }
                    fenster = t;
                }
                // Knie beugen sich nur nach hinten, Ellbogen nur nach vorn, keins seitlich.
                ueber("Knie links", beugung(teil(t, TeilArt::OberschenkelLinks), teil(t, TeilArt::UnterschenkelLinks)), -0.05f, 2.95f, takt);
                ueber("Knie rechts", beugung(teil(t, TeilArt::OberschenkelRechts), teil(t, TeilArt::UnterschenkelRechts)), -0.05f, 2.95f, takt);
                ueber("Ellbogen links", beugung(teil(t, TeilArt::OberarmLinks), teil(t, TeilArt::UnterarmLinks)), -2.60f, 0.05f, takt);
                ueber("Ellbogen rechts", beugung(teil(t, TeilArt::OberarmRechts), teil(t, TeilArt::UnterarmRechts)), -2.60f, 0.05f, takt);
                ueber("Knoechel links", beugung(teil(t, TeilArt::UnterschenkelLinks), teil(t, TeilArt::FussLinks)),
                      std::min(-1.0f, knoechelL - 0.05f), std::max(0.6f, knoechelL + 0.05f), takt);
                ueber("Knoechel rechts", beugung(teil(t, TeilArt::UnterschenkelRechts), teil(t, TeilArt::FussRechts)),
                      std::min(-1.0f, knoechelR - 0.05f), std::max(0.6f, knoechelR + 0.05f), takt);
                ueber("Knie links seitlich", seitlich(teil(t, TeilArt::OberschenkelLinks), teil(t, TeilArt::UnterschenkelLinks)), 0.0f, 0.0f, takt);
                ueber("Knie rechts seitlich", seitlich(teil(t, TeilArt::OberschenkelRechts), teil(t, TeilArt::UnterschenkelRechts)), 0.0f, 0.0f, takt);
                ueber("Ellbogen links seitlich", seitlich(teil(t, TeilArt::OberarmLinks), teil(t, TeilArt::UnterarmLinks)), 0.0f, 0.0f, takt);
                ueber("Ellbogen rechts seitlich", seitlich(teil(t, TeilArt::OberarmRechts), teil(t, TeilArt::UnterarmRechts)), 0.0f, 0.0f, takt);
                // Schultern und Hueften: im Kegel um ihre Mitte; Hals und Ruecken: nah an der Lage beim Tod.
                ueber("Schulter links", winkel(inTeil(teil(t, TeilArt::Brust), laengs(teil(t, TeilArt::OberarmLinks), {0, 0.5f, 0})), {0.25f, -0.707f, 0.707f}), 0.0f, 1.30f, takt);
                ueber("Schulter rechts", winkel(inTeil(teil(t, TeilArt::Brust), laengs(teil(t, TeilArt::OberarmRechts), {0, 0.5f, 0})), {-0.25f, -0.707f, 0.707f}), 0.0f, 1.30f, takt);
                ueber("Huefte links", winkel(inTeil(teil(t, TeilArt::Huefte), laengs(teil(t, TeilArt::OberschenkelLinks), {0, 0.5f, 0})), {0.10f, -0.88f, 0.48f}), 0.0f, 1.15f, takt);
                ueber("Huefte rechts", winkel(inTeil(teil(t, TeilArt::Huefte), laengs(teil(t, TeilArt::OberschenkelRechts), {0, 0.5f, 0})), {-0.10f, -0.88f, 0.48f}), 0.0f, 1.15f, takt);
                ueber("Hals", winkel(inTeil(teil(t, TeilArt::Brust), laengs(teil(t, TeilArt::Kopf), {0, -0.5f, 0})), halsStart), 0.0f, 0.60f, takt);
                ueber("Ruecken", winkel(inTeil(teil(t, TeilArt::Huefte), laengs(teil(t, TeilArt::Brust), {0, -0.5f, 0})), rueckenStart), 0.0f, 0.45f, takt);
                // Die Teile haengen zusammen (Abstand der beiden Gelenkpunkte, in Metern).
                for (std::size_t g = 0; g < std::size(GELENKE); ++g) {
                    const Vec3 a = transformierePunkt(teil(t, GELENKE[g].kind), GELENKE[g].anker);
                    const Vec3 b = transformierePunkt(teil(t, GELENKE[g].eltern), ankerImEltern[g]);
                    ueber("Riss Gelenk " + std::to_string(g), laenge(a - b), 0.0f, 0.0f, takt);
                }
                if (takt == 299) vorher = t;
            }
            for (std::size_t i = 0; i < schlimmste.size(); ++i) {
                CAPTURE(schlimmste[i].first);
                CAPTURE(schlimmste[i].second);
                CAPTURE(schlimmsterTakt[i]);
                const bool riss = schlimmste[i].first.rfind("Riss", 0) == 0;
                const bool liegt = schlimmste[i].first.find("(liegt)") != std::string::npos;
                const float grenze = riss ? (liegt ? RISS_LIEGT : RISS_FALLEN) : (liegt ? TOLERANZ_LIEGT : TOLERANZ_FALLEN);
                CHECK(schlimmste[i].second <= grenze);
                float& gesamt = riss ? (liegt ? rissLiegt : groessterRiss) : (liegt ? ueberschreitungLiegt : schlimmsteUeberschreitung);
                gesamt = std::max(gesamt, schlimmste[i].second);
            }
            // Nach 5 s liegt der Koerper still (in der halben Sekunde danach bewegt sich kein Teil mehr als 2 cm).
            float bewegung = 0.0f;
            for (std::size_t k = 0; k < t.size(); ++k) bewegung = std::max(bewegung, laenge(ortVon(t[k]) - ortVon(vorher[k])));
            groessteBewegungAmEnde = std::max(groessteBewegungAmEnde, bewegung);
            CHECK(bewegung < 0.02f);
            // Und zwar mit Abstand: Schon nach 4 s rührt sich nichts mehr. (Am 24.11.2026 pendelte der frei hängende
            // Arm eines Juggernauts, der auf der Seite lag, unter Linux über 15 s lang aus; seitdem bremst die Physik
            // einen Körper stärker, sobald sein Rumpf still liegt. Gemessen danach: spätestens nach 3 s Ruhe, unter
            // Windows und unter Linux.)
            CHECK(letzteUnruhe <= 240);
            if (letzteUnruhe > spaetesteUnruhe) {
                spaetesteUnruhe = letzteUnruhe;
                spaetesterFall = h.name + ", Stoss auf Teil " + std::to_string(static_cast<int>(s.teil));
            }
            // Er liegt auf dem Boden, nicht darin und nicht in der Luft.
            for (const Mat4& m : t) {
                CHECK(ortVon(m).y > -0.05f);
                CHECK(ortVon(m).y < 0.8f);
            }
            ++faelle;
        }
    }
    MESSAGE("Umfallen: " << faelle << " Faelle. Schlimmste Ueberschreitung einer Gelenkgrenze beim Fallen "
                         << schlimmsteUeberschreitung << " rad, im Liegen " << ueberschreitungLiegt
                         << " rad; groesster Abstand der Gelenkpunkte beim Fallen " << groessterRiss << " m, im Liegen "
                         << rissLiegt << " m; Bewegung nach 5 s hoechstens " << groessteBewegungAmEnde
                         << " m; der unruhigste Fall liegt nach " << spaetesteUnruhe << " Takten still (" << spaetesterFall << ")");
}

TEST_CASE("Umfallen: der Koerper faellt in Schussrichtung, Schrot wirft staerker") {
    Figur f;
    f.schrittWeite = 0.0f; // steht, schaut nach +Z
    const FigurPose pose = berechnePose(f);
    // Schuss von links auf die Brust: Stoss nach +X.
    auto seitwaerts = [&](float staerke) {
        auto physik = bodenPhysik();
        const int nummer = physik->erzeugeLeiche(pose, {}, static_cast<int>(TeilArt::Brust), Vec3{1.0f, 0.0f, 0.0f} * staerke);
        for (int i = 0; i < 120; ++i) physik->schritt(DT_TEST);
        LeichenTeile t{};
        REQUIRE(physik->leseLeiche(nummer, t));
        return ortVon(teil(t, TeilArt::Huefte)).x;
    };
    const float ohne = seitwaerts(0.0f), gewehr = seitwaerts(160.0f), schrot = seitwaerts(160.0f * 2.2f);
    MESSAGE("Huefte nach 2 s seitlich: ohne Stoss " << ohne << " m, Gewehr " << gewehr << " m, Schrot " << schrot << " m");
    CHECK(gewehr - ohne > 0.25f);
    CHECK(schrot > gewehr * 1.3f);

    // Kopfschuss von vorn (Stoss nach +Z, der Gegner schaut zum Schuetzen, also nach -Z): faellt nach hinten.
    Figur zumSchuetzen;
    zumSchuetzen.richtung = PI;
    const FigurPose p2 = berechnePose(zumSchuetzen);
    auto physik = bodenPhysik();
    const int nummer = physik->erzeugeLeiche(p2, {}, static_cast<int>(TeilArt::Kopf), Vec3{0.0f, 0.0f, 160.0f});
    for (int i = 0; i < 120; ++i) physik->schritt(DT_TEST);
    LeichenTeile t{};
    REQUIRE(physik->leseLeiche(nummer, t));
    CHECK(ortVon(teil(t, TeilArt::Kopf)).z > 0.6f); // der Kopf liegt in Schussrichtung hinter den Fuessen
}

TEST_CASE("Koerper bleiben 30 s liegen; der Platz des Gegners wird nach 12 s frei wie bisher") {
    Werte w = *ladeTestWerte();
    w.soldat.anzahl = 0;
    w.soldat.gesundheit = 1.0f;
    const auto werte = std::make_shared<const Werte>(w);
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    Spiel spiel(std::move(k), werte, 7, Bau{});
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(true);

    const int g = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 12.0f}, 0.0f);
    REQUIRE(g >= 0);
    const Blick blick = zieleAuf(spiel, spiel.zustand().soldaten[static_cast<std::size_t>(g)].figur.pos + Vec3{0.0f, 1.25f, 0.0f});
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    REQUIRE_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(g)].leiche);

    // Kurz vor 12 s: Der Koerper liegt noch auf dem Platz des Gegners.
    laufe(spiel, 0, sekunden(11.9f));
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(g)].leiche);
    CHECK(spiel.zustand().koerper.empty());
    // Nach 12 s: Der Platz ist frei (ein neuer Gegner bekommt ihn, wie bisher), der Koerper liegt weiter.
    laufe(spiel, 0, sekunden(0.2f));
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(g)].leiche);
    REQUIRE(spiel.zustand().koerper.size() == 1);
    CHECK(spiel.zustand().koerper[0].alter == doctest::Approx(12.1f).epsilon(0.02));
    CHECK(spiel.setzeGegner(GegnerTyp::Soldat, {5.0f, 0.0f, 12.0f}, 0.0f) == g);
    CHECK(leichenAusblendung(spiel.zustand().koerper[0].alter) == 0.0f);

    // Bei 29 s blendet er aus, nach 30 s ist er weg.
    laufe(spiel, 0, sekunden(29.0f - 12.1f));
    REQUIRE(spiel.zustand().koerper.size() == 1);
    const float aus = leichenAusblendung(spiel.zustand().koerper[0].alter);
    CHECK(aus > 0.2f);
    CHECK(aus < 0.9f);
    laufe(spiel, 0, sekunden(1.1f));
    CHECK(spiel.zustand().koerper.empty());
}

TEST_CASE("Koerper bleiben liegen: Testmap (Gegner erscheint neu) und hoechstens 32, die aeltesten blenden frueher aus") {
    SUBCASE("Ohne Wellen (wie die Testmap): Der Gegner erscheint neu, sein alter Koerper bleibt liegen") {
        Werte w = *ladeTestWerte();
        w.soldat.anzahl = 1;
        w.soldat.gesundheit = 1.0f;
        w.soldat.wiederkehrNach = 2.0f;
        Karte k = baueLeereKarte();
        k.patrouillen = {{{0.0f, 0.0f, 12.0f}}}; // ein Soldat steht 12 m vor dem Spieler
        Spiel spiel(std::move(k), std::make_shared<const Werte>(w), 3, Bau{});
        spiel.setzeUnverwundbar(true);
        const SoldatZustand& s = spiel.zustand().soldaten[0];
        int schuesse = 0;
        while (s.lebt && schuesse < 40) {
            const Blick blick = zieleAuf(spiel, s.figur.pos + Vec3{0.0f, 1.25f, 0.0f});
            laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
            spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
            ++schuesse;
        }
        REQUIRE_FALSE(s.lebt);
        laufe(spiel, 0, sekunden(2.2f));
        CHECK(s.lebt); // neu erschienen, nach 2 s wie bisher
        REQUIRE(spiel.zustand().koerper.size() == 1);
        CHECK(spiel.zustand().koerper[0].alter > 2.0f);
    }
    SUBCASE("Viele Koerper: hoechstens 32 bleiben ganz sichtbar") {
        Werte w = *ladeTestWerte();
        w.soldat.anzahl = 0;
        w.soldat.gesundheit = 1.0f;
        w.sturmgewehr.magazin = 100; // ohne Nachladen, damit alle Kills in kurzer Zeit fallen
        const auto werte = std::make_shared<const Werte>(w);
        Karte k = baueLeereKarte();
        k.wellen = true;
        k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
        Spiel spiel(std::move(k), werte, 7, Bau{});
        spiel.stoppeWellen();
        spiel.setzeUnverwundbar(true);
        int kills = 0;
        int meisteSichtbar = 0, meisteGesamt = 0;
        for (int i = 0; i < 44; ++i) {
            const float x = -8.0f + static_cast<float>(i % 9) * 2.0f;
            const int g = spiel.setzeGegner(GegnerTyp::Soldat, {x, 0.0f, 12.0f}, 0.0f);
            REQUIRE(g >= 0);
            const SoldatZustand& s = spiel.zustand().soldaten[static_cast<std::size_t>(g)];
            const Blick blick = zieleAuf(spiel, s.figur.pos + Vec3{0.0f, 1.25f, 0.0f});
            laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
            spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
            kills += s.lebt ? 0 : 1;
        }
        for (int t = 0; t < sekunden(14.0f); ++t) {
            spiel.schritt({0, 0.0f, 0.0f});
            int sichtbar = 0;
            for (const LiegenderKoerper& koerper : spiel.zustand().koerper) sichtbar += koerper.alter < LEICHE_LIEGT - LEICHE_AUSBLENDEN ? 1 : 0;
            meisteSichtbar = std::max(meisteSichtbar, sichtbar);
            meisteGesamt = std::max(meisteGesamt, static_cast<int>(spiel.zustand().koerper.size()));
        }
        MESSAGE("Viele Koerper: " << kills << " Kills, hoechstens " << meisteSichtbar << " ganz sichtbar, " << meisteGesamt
                                  << " gleichzeitig in der Liste");
        CHECK(kills >= 40);
        CHECK(meisteSichtbar <= LEICHEN_MAX);
        CHECK(meisteGesamt > LEICHEN_MAX); // es waren wirklich mehr, die aeltesten blenden gerade aus
    }
}

namespace {

// Leere Flaeche im Wellen-Modus, ohne Wellen, Spieler unverwundbar; Gegner halten viel aus.
std::unique_ptr<Spiel> trefferArena(WaffenKlasse primaer = WaffenKlasse::Sturmgewehr) {
    Werte w = *ladeTestWerte();
    w.soldat.anzahl = 0;
    w.soldat.gesundheit = 5000.0f;
    w.gepanzerter.gesundheit = 5000.0f;
    w.gepanzerter.helm = 5000.0f;
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    Loadout l;
    l.primaer = primaer;
    auto spiel = std::make_unique<Spiel>(std::move(k), std::make_shared<const Werte>(w), 7, l);
    spiel->stoppeWellen();
    spiel->setzeUnverwundbar(true);
    return spiel;
}

void schiesseEinmal(Spiel& spiel, Vec3 punkt) {
    const Blick blick = zieleAuf(spiel, punkt);
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
}

std::vector<Ereignis> gegnerTreffer(const Spiel& spiel) {
    std::vector<Ereignis> liste;
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art == EreignisArt::GegnerTreffer) liste.push_back(e);
    }
    return liste;
}

Vec3 mitteVon(const SoldatZustand& s, TeilArt t) {
    return ortVon(berechnePose(s.figur)[static_cast<std::size_t>(t)].welt);
}

} // namespace

TEST_CASE("Treffer am Gegner: Reaktion je nach Stelle, Trefferwolke, Funken auf Panzerung und blauer Hitmarker") {
    SUBCASE("Bein eines Soldaten: Reaktion am Bein, rote Wolke, weisser Hitmarker") {
        auto spiel = trefferArena();
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 10.0f}, PI);
        const SoldatZustand& s = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
        const Figur vorher = s.figur;
        schiesseEinmal(*spiel, mitteVon(s, TeilArt::OberschenkelLinks));
        REQUIRE(s.lebt);
        const TeilArt teil = static_cast<TeilArt>(s.reaktionTeil);
        CHECK((teil == TeilArt::OberschenkelLinks || teil == TeilArt::OberschenkelRechts ||
               teil == TeilArt::UnterschenkelLinks || teil == TeilArt::UnterschenkelRechts));
        CHECK(s.reaktionAlter < 0.02f);
        CHECK(s.reaktionStaerke < 0.6f); // ein Gewehrtreffer: kein Taumeln
        CHECK(s.reaktionRichtung.z > 0.9f); // die Kugel flog vom Spieler weg nach +Z
        const auto e = gegnerTreffer(*spiel);
        REQUIRE(e.size() == 1);
        CHECK(e[0].wert == 0); // keine Panzerung, kein Kopf
        CHECK_FALSE(spiel->zustand().anzeige.trefferMarkePanzer);
        // Der Spielkern bewegt die Figur dafuer nicht: Ort und Richtung bleiben (die Reaktion zeichnet nur die Darstellung).
        CHECK(laenge(s.figur.pos - vorher.pos) < 1.0e-4f);
        CHECK(s.figur.richtung == doctest::Approx(vorher.richtung));
        laufe(*spiel, 0, sekunden(0.5f));
        CHECK(s.reaktionAlter > 0.45f);
    }
    SUBCASE("Gepanzerter: Brust und Helm geben Funken und den blauen Hitmarker") {
        auto spiel = trefferArena();
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 10.0f}, PI);
        const SoldatZustand& s = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
        schiesseEinmal(*spiel, mitteVon(s, TeilArt::Brust));
        auto e = gegnerTreffer(*spiel);
        REQUIRE(e.size() == 1);
        CHECK(e[0].wert == 1);
        CHECK(spiel->zustand().anzeige.trefferMarkePanzer);
        laufe(*spiel, 0, sekunden(1.0f));
        schiesseEinmal(*spiel, mitteVon(s, TeilArt::Kopf));
        e = gegnerTreffer(*spiel);
        REQUIRE(e.size() == 1);
        CHECK(e[0].wert == 3); // Helm: Panzerung und Kopf
        CHECK(spiel->zustand().anzeige.trefferMarkePanzer);
        CHECK(static_cast<TeilArt>(s.reaktionTeil) == TeilArt::Kopf);
        // Ein ungepanzertes Bein danach: wieder weiss.
        laufe(*spiel, 0, sekunden(1.0f));
        schiesseEinmal(*spiel, mitteVon(s, TeilArt::OberschenkelRechts));
        e = gegnerTreffer(*spiel);
        REQUIRE(e.size() == 1);
        CHECK(e[0].wert == 0);
        CHECK_FALSE(spiel->zustand().anzeige.trefferMarkePanzer);
    }
    SUBCASE("Schrot: viele Kugeln, eine Reaktion mit voller Wucht (taumeln), hoechstens eine Meldung je Kugel") {
        auto spiel = trefferArena(WaffenKlasse::Schrotflinte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 6.0f}, PI);
        const SoldatZustand& s = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
        schiesseEinmal(*spiel, mitteVon(s, TeilArt::Brust));
        const auto e = gegnerTreffer(*spiel);
        CHECK(e.size() >= 3);
        CHECK(e.size() <= static_cast<std::size_t>(spiel->waffe().kugeln));
        CHECK(s.reaktionStaerke >= 0.99f);
    }
}
