#include "kern/physik.h"
#include "kern/pruefsumme.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>

namespace milly {

namespace {

// Kollisionsebenen: Was stößt mit was zusammen?
namespace Ebene {
constexpr JPH::ObjectLayer FEST = 0;            // die feste Map (blockiert Figuren, Körper und Strahlen)
constexpr JPH::ObjectLayer LEICHE = 1;          // umfallende Körper: stoßen an Map, Stufen, Geländer und aneinander
constexpr JPH::ObjectLayer FIGUR = 2;           // die Spielfigur: stößt an Map, Geländer und glatte Treppen-Rampen
constexpr JPH::ObjectLayer GELAENDER = 3;       // offene Geländer: blockieren Figuren & Körper, nicht Schüsse/Strahlen
constexpr JPH::ObjectLayer TREPPE_STUFE = 4;    // echte Treppenstufen: blockieren Körper & Strahlen, nicht die Spielfigur
constexpr JPH::ObjectLayer TREPPE_SCHRAEGE = 5; // glatte Treppen-Gleitrampe: nur für Spielfiguren (ruckelfreies Steigen)
constexpr JPH::uint ANZAHL = 6;
} // namespace Ebene

// Strahlen (Schüsse, Sichtlinien, Granaten, Schritt-Material, Klettern) treffen immer die echte Map
// inkl. der sichtbaren Treppenstufen (TREPPE_STUFE), aber niemals die unsichtbaren Gleitrampen (TREPPE_SCHRAEGE).
class StrahlEbenenFilter final : public JPH::ObjectLayerFilter {
public:
    explicit StrahlEbenenFilter(bool mitGelaender) : mitGelaender_(mitGelaender) {}

    bool ShouldCollide(JPH::ObjectLayer ebene) const override {
        if (ebene == Ebene::FEST || ebene == Ebene::TREPPE_STUFE) return true;
        return mitGelaender_ && ebene == Ebene::GELAENDER;
    }

private:
    bool mitGelaender_ = false;
};

struct BlockAabb {
    float x0 = 0.0f, x1 = 0.0f;
    float y0 = 0.0f, y1 = 0.0f;
    float z0 = 0.0f, z1 = 0.0f;
};

bool istTreppenKandidat(const Block& b) {
    if (std::fabs(b.drehen) > 1.0e-4f || std::fabs(b.kippen) > 1.0e-4f) return false;
    if (b.art == BlockArt::Boden || b.art == BlockArt::Gelaender || b.art == BlockArt::Markierung) return false;
    return b.groesse.x >= 0.10f && b.groesse.y >= 0.05f && b.groesse.z >= 0.10f;
}

BlockAabb blockAabb(const Block& b) {
    return {
        b.mitte.x - 0.5f * b.groesse.x, b.mitte.x + 0.5f * b.groesse.x,
        b.mitte.y - 0.5f * b.groesse.y, b.mitte.y + 0.5f * b.groesse.y,
        b.mitte.z - 0.5f * b.groesse.z, b.mitte.z + 0.5f * b.groesse.z,
    };
}

struct ErkannteTreppe {
    std::size_t von = 0; // erster Stufen-Block (inklusiv)
    std::size_t bis = 0; // nach dem letzten Stufen-Block (exklusiv)
    bool entlangZ = true;
    float quer0 = 0.0f, quer1 = 0.0f;
    float laufUnten = 0.0f, laufOben = 0.0f;
    float yUnten = 0.0f, yOben = 0.0f;
};

// Erkennt zusammenhängende Treppen-Läufe (>= 3 achsenparallele Stufen mit gleicher Basis,
// gleicher Breite/Stufentiefe und gleichmäßigem Höhenanstieg), damit die Spielfigur statt
// über 25-cm-Kanten zu holpern auf einem exakten, unsichtbaren Gleitkeil läuft und sprintet.
bool erkenneTreppeAb(const std::vector<Block>& bloecke, std::size_t start, ErkannteTreppe& aus) {
    if (start + 2 >= bloecke.size()) return false;
    if (!istTreppenKandidat(bloecke[start]) || !istTreppenKandidat(bloecke[start + 1])) return false;

    constexpr float EPS = 2.0e-3f;
    const BlockAabb a = blockAabb(bloecke[start]);
    const BlockAabb b = blockAabb(bloecke[start + 1]);
    if (std::fabs(a.y0 - b.y0) > EPS) return false;

    const float dy = b.y1 - a.y1;
    if (std::fabs(dy) < 0.05f || std::fabs(dy) > 0.40f) return false;

    for (bool entlangZ : {true, false}) {
        const float qa0 = entlangZ ? a.x0 : a.z0;
        const float qa1 = entlangZ ? a.x1 : a.z1;
        const float qb0 = entlangZ ? b.x0 : b.z0;
        const float qb1 = entlangZ ? b.x1 : b.z1;
        if (std::fabs(qa0 - qb0) > EPS || std::fabs(qa1 - qb1) > EPS) continue;
        if (qa1 - qa0 < 0.8f) continue;

        const float ta0 = entlangZ ? a.z0 : a.x0;
        const float ta1 = entlangZ ? a.z1 : a.x1;
        const float tb0 = entlangZ ? b.z0 : b.x0;
        const float tb1 = entlangZ ? b.z1 : b.x1;
        const float tiefe = ta1 - ta0;
        if (tiefe < 0.15f || tiefe > 1.20f) continue;
        if (std::fabs((tb1 - tb0) - tiefe) > EPS) continue;

        int dir = 0;
        if (std::fabs(tb0 - ta1) <= EPS) dir = 1;
        else if (std::fabs(tb1 - ta0) <= EPS) dir = -1;
        else continue;

        std::size_t ende = start + 2;
        BlockAabb vorher = b;
        while (ende < bloecke.size() && istTreppenKandidat(bloecke[ende])) {
            const BlockAabb c = blockAabb(bloecke[ende]);
            const float qc0 = entlangZ ? c.x0 : c.z0;
            const float qc1 = entlangZ ? c.x1 : c.z1;
            const float tc0 = entlangZ ? c.z0 : c.x0;
            const float tc1 = entlangZ ? c.z1 : c.x1;
            const float vp0 = entlangZ ? vorher.z0 : vorher.x0;
            const float vp1 = entlangZ ? vorher.z1 : vorher.x1;
            const bool angrenzend = dir > 0 ? (std::fabs(tc0 - vp1) <= EPS) : (std::fabs(tc1 - vp0) <= EPS);
            if (std::fabs(qc0 - qa0) > EPS || std::fabs(qc1 - qa1) > EPS || std::fabs(c.y0 - a.y0) > EPS ||
                std::fabs((tc1 - tc0) - tiefe) > EPS || !angrenzend || std::fabs((c.y1 - vorher.y1) - dy) > EPS) {
                break;
            }
            vorher = c;
            ++ende;
        }

        if (ende - start < 3) continue;

        const BlockAabb& erster = a;
        const BlockAabb& letzter = vorher;
        const float te0 = entlangZ ? erster.z0 : erster.x0;
        const float te1 = entlangZ ? erster.z1 : erster.x1;
        const float tl0 = entlangZ ? letzter.z0 : letzter.x0;
        const float tl1 = entlangZ ? letzter.z1 : letzter.x1;

        float laufUnten = 0.0f, laufOben = 0.0f;
        float yUnten = 0.0f, yOben = 0.0f;
        if (dy > 0.0f) {
            yUnten = erster.y0;
            yOben = letzter.y1;
            laufUnten = dir > 0 ? te0 : te1;
            laufOben = dir > 0 ? tl1 : tl0;
        } else {
            yUnten = letzter.y0;
            yOben = erster.y1;
            laufUnten = dir > 0 ? tl1 : tl0;
            laufOben = dir > 0 ? te0 : te1;
        }

        const float gesamtHoehe = yOben - yUnten;
        const float gesamtLauf = std::fabs(laufOben - laufUnten);
        if (gesamtHoehe <= 0.1f || gesamtLauf <= 0.1f) continue;
        // Nur begehbare Treppen-Neigungen (<= 48°, sicher unter mMaxSlopeAngle = 50°) als Gleitkeil.
        if (gesamtHoehe / gesamtLauf > std::tan(JPH::DegreesToRadians(48.0f))) continue;

        aus = {start, ende, entlangZ, qa0, qa1, laufUnten, laufOben, yUnten, yOben};
        return true;
    }
    return false;
}

namespace Grob {
constexpr JPH::BroadPhaseLayer FEST(0);
constexpr JPH::BroadPhaseLayer BEWEGLICH(1);
constexpr JPH::uint ANZAHL = 2;
} // namespace Grob

// Umfallende Körper fallen etwas schneller als in echt; das wirkt im Spiel knackiger.
constexpr float LEICHEN_SCHWERKRAFT = 16.0f;
constexpr float LEICHEN_REIBUNG = 1.0f; // mit der Map (0,2) zusammen etwa 0,45

// Gewicht der Einzelteile in Kilogramm (Reihenfolge wie TeilArt).
constexpr float TEIL_GEWICHT[TEILE_PRO_FIGUR] = {5.0f, 1.0f, 26.0f, 12.0f, 2.5f, 2.0f, 2.5f, 2.0f,
                                                 8.0f, 4.0f, 1.5f,  8.0f,  4.0f, 1.5f, 3.5f};

// Gelenke: welches Teil hängt an welchem, wo (im Einheitswürfel des Kind-Teils) und wie weit
// es sich bewegen darf (M5a: Gelenke mit Grenzen, damit sich nichts mehr verdreht).
//
// Zwei Arten:
// - Kegel (Hals, Rücken, Schultern, Hüften): Das Kind-Teil darf höchstens um `kegel` von einer
//   Mittelachse abweichen und sich höchstens um `drehung` um die eigene Längsachse drehen. Die
//   Mittelachse steht im Eltern-Teil fest (`mitte`, Richtung vom Gelenk ins Kind-Teil). Ist `mitte`
//   null, gilt die Lage beim Tod als Mitte (Hals und Rücken: die lebende Haltung ist dort immer
//   nah an der Ruhelage).
// - Scharnier (Ellbogen, Knie, Knöchel): Drehung nur um die x-Achse des Eltern-Teils, zwischen
//   `min` und `max`. Gezählt wird wie in figuren.cpp: Eine positive Drehung bewegt ein herabhängendes
//   Teil nach hinten (Knie), eine negative nach vorn (Ellbogen).
// Liegt die Haltung beim Tod außerhalb der Grenzen, werden die Grenzen so weit geöffnet, dass sie
// hineinpasst (sonst würde das Teil im ersten Takt springen).
enum class GelenkArt : std::uint8_t { Kegel, Scharnier };
struct Gelenk {
    TeilArt kind;
    TeilArt eltern;
    Vec3 anker;
    GelenkArt art;
    Vec3 mitte;           // Kegel: Mittelachse im Eltern-Teil (null: Lage beim Tod)
    float kegel = 0.0f;   // Kegel: halber Öffnungswinkel
    float drehung = 0.0f; // Kegel: Drehung um die Längsachse, plus und minus
    float min = 0.0f, max = 0.0f; // Scharnier
};
// Schultern: Mitte schräg nach vorn unten und etwas nach außen; Hüften: etwas nach vorn.
constexpr Vec3 SCHULTER_MITTE_LINKS{0.25f, -0.707f, 0.707f}, SCHULTER_MITTE_RECHTS{-0.25f, -0.707f, 0.707f};
constexpr Vec3 HUEFT_MITTE_LINKS{0.10f, -0.88f, 0.48f}, HUEFT_MITTE_RECHTS{-0.10f, -0.88f, 0.48f};
const Gelenk GELENKE[] = {
    {TeilArt::Kopf, TeilArt::Brust, {0.0f, -0.5f, 0.0f}, GelenkArt::Kegel, {}, 0.60f, 0.70f},
    {TeilArt::Brust, TeilArt::Huefte, {0.0f, -0.5f, 0.0f}, GelenkArt::Kegel, {}, 0.45f, 0.35f},
    {TeilArt::OberarmLinks, TeilArt::Brust, {0.0f, 0.5f, 0.0f}, GelenkArt::Kegel, SCHULTER_MITTE_LINKS, 1.30f, 0.60f},
    {TeilArt::UnterarmLinks, TeilArt::OberarmLinks, {0.0f, 0.5f, 0.0f}, GelenkArt::Scharnier, {}, 0, 0, -2.60f, 0.05f},
    {TeilArt::OberarmRechts, TeilArt::Brust, {0.0f, 0.5f, 0.0f}, GelenkArt::Kegel, SCHULTER_MITTE_RECHTS, 1.30f, 0.60f},
    {TeilArt::UnterarmRechts, TeilArt::OberarmRechts, {0.0f, 0.5f, 0.0f}, GelenkArt::Scharnier, {}, 0, 0, -2.60f, 0.05f},
    {TeilArt::OberschenkelLinks, TeilArt::Huefte, {0.0f, 0.5f, 0.0f}, GelenkArt::Kegel, HUEFT_MITTE_LINKS, 1.15f, 0.50f},
    {TeilArt::UnterschenkelLinks, TeilArt::OberschenkelLinks, {0.0f, 0.5f, 0.0f}, GelenkArt::Scharnier, {}, 0, 0, -0.05f, 2.95f},
    {TeilArt::FussLinks, TeilArt::UnterschenkelLinks, {0.0f, 0.39f, -0.22f}, GelenkArt::Scharnier, {}, 0, 0, -1.00f, 0.60f},
    {TeilArt::OberschenkelRechts, TeilArt::Huefte, {0.0f, 0.5f, 0.0f}, GelenkArt::Kegel, HUEFT_MITTE_RECHTS, 1.15f, 0.50f},
    {TeilArt::UnterschenkelRechts, TeilArt::OberschenkelRechts, {0.0f, 0.5f, 0.0f}, GelenkArt::Scharnier, {}, 0, 0, -0.05f, 2.95f},
    {TeilArt::FussRechts, TeilArt::UnterschenkelRechts, {0.0f, 0.39f, -0.22f}, GelenkArt::Scharnier, {}, 0, 0, -1.00f, 0.60f},
};

// Wie der Stoß einer Kugel auf den Körper verteilt wird: ein Teil auf das getroffene Teil (der Kopf
// ruckt, das Bein knickt weg), der Rest auf Brust und Hüfte, damit der ganze Körper in Schussrichtung fällt.
// Ein leichtes Teil (Unterarm, Fuß) würde von einem vollen Schrot-Stoß aus dem Gelenk gerissen; es bekommt
// deshalb höchstens so viel, dass es TEIL_HOECHSTENS schnell wird, und der Rest geht auf den Rumpf.
constexpr float STOSS_AUF_TEIL = 0.4f;
constexpr float STOSS_AUF_BRUST = 0.4f;
constexpr float STOSS_AUF_HUEFTE = 0.2f;
constexpr float TEIL_HOECHSTENS = 6.0f; // m/s
// Die Gelenke werden genauer nachgerechnet als die Physik sonst (Standard: 10 und 2 Durchgänge).
// Gemessen am 22.11.2026 (tests	est_umfallen.cpp, Server 20 Minuten Wellen-Modus): Mit der höheren Reibung
// der Körper braucht es 24/10, damit kein Gelenk beim Aufprall mehr als etwa 15 Grad über seine Grenze federt;
// mit den Standardwerten sind es bis 30 Grad. Kosten: im Schnitt etwa 0,2 ms pro Takt mit vielen Körpern.
constexpr JPH::uint GELENK_DURCHGAENGE_TEMPO = 24;
constexpr JPH::uint GELENK_DURCHGAENGE_LAGE = 10;
// Auspendeln bremsen (24.11.2026). Ein Arm oder Bein, das frei in der Luft hängt, pendelt sonst über 15 Sekunden
// lang aus: Liegt der dicke Juggernaut auf der Seite, hängt sein oberer Arm frei (bei den schmalen Figuren liegt die
// Hand dann auf dem Boden); dasselbe gilt für jedes Teil, das über eine Kante hängt. Deshalb: Sobald der Rumpf
// (Brust und Hüfte) RUHE_TAKTE Takte lang fast still liegt, werden alle Teile dieses Körpers stärker gebremst
// (LIEGT_BREMSE_* statt FAELLT_BREMSE_*). Das Umfallen selbst bleibt dadurch genau, wie es war; gebremst wird nur,
// was danach noch nachschwingt. Kommt der Rumpf wieder in Bewegung, gilt wieder die normale Bremse.
// Eine Bremse, die mit dem Tempo wächst, kann nichts festhalten: Ein Bein, das senkrecht in der Luft steht, kippt
// weiter um. (Reibung in den Gelenken hielt in einem Test genau so ein Bein fest und ist deshalb nicht gebaut.)
constexpr float FAELLT_BREMSE_TEMPO = 0.25f, FAELLT_BREMSE_DREHUNG = 0.75f; // wie seit M5a
constexpr float LIEGT_BREMSE_TEMPO = 3.0f, LIEGT_BREMSE_DREHUNG = 5.0f;
constexpr float RUHE_TEMPO = 0.25f;   // m/s: langsamer gilt der Rumpf als still
constexpr float RUHE_DREHUNG = 1.0f;  // rad/s
constexpr int RUHE_TAKTE = 15;        // eine Viertelsekunde

JPH::Vec3 zuJolt(Vec3 v) {
    return JPH::Vec3(v.x, v.y, v.z);
}
Vec3 vonJolt(JPH::Vec3Arg v) {
    return {v.GetX(), v.GetY(), v.GetZ()};
}

// Zerlegt eine Lage-Matrix in Ort, Drehung und Größe.
void zerlege(const Mat4& lage, JPH::Vec3& ort, JPH::Quat& drehung, Vec3& groesse) {
    const Vec3 s0{lage.m[0], lage.m[1], lage.m[2]};
    const Vec3 s1{lage.m[4], lage.m[5], lage.m[6]};
    const Vec3 s2{lage.m[8], lage.m[9], lage.m[10]};
    groesse = {laenge(s0), laenge(s1), laenge(s2)};
    const Vec3 n0 = normiert(s0), n1 = normiert(s1), n2 = normiert(s2);
    const JPH::Mat44 dreh(JPH::Vec4(n0.x, n0.y, n0.z, 0.0f), JPH::Vec4(n1.x, n1.y, n1.z, 0.0f),
                          JPH::Vec4(n2.x, n2.y, n2.z, 0.0f), JPH::Vec4(0.0f, 0.0f, 0.0f, 1.0f));
    drehung = dreh.GetQuaternion().Normalized();
    ort = JPH::Vec3(lage.m[12], lage.m[13], lage.m[14]);
}

// Achse i (0 = x, 1 = y, 2 = z) einer Lage-Matrix, ohne Größe.
Vec3 achse(const Mat4& lage, int i) {
    return normiert(Vec3{lage.m[4 * i], lage.m[4 * i + 1], lage.m[4 * i + 2]});
}

// Dreht v mit der kürzesten Drehung, die `von` auf `nach` bringt (beide Länge 1).
Vec3 drehtWieVonNach(Vec3 v, Vec3 von, Vec3 nach) {
    const Vec3 k = kreuz(von, nach);
    const float s = laenge(k), c = skalar(von, nach);
    if (s < 1.0e-6f) return c > 0.0f ? v : -v;
    const Vec3 a = k * (1.0f / s);
    // Rodrigues: v cos + (a x v) sin + a (a.v)(1 - cos)
    return v * c + kreuz(a, v) * s + a * (skalar(a, v) * (1.0f - c));
}

// Winkel von u nach v um die Achse a (Rechte-Hand-Regel), u und v senkrecht zu a.
float winkelUm(Vec3 u, Vec3 v, Vec3 a) {
    return std::atan2(skalar(kreuz(u, v), a), skalar(u, v));
}

Mat4 alsMat4(JPH::Mat44Arg m) {
    Mat4 r;
    m.StoreFloat4x4(reinterpret_cast<JPH::Float4*>(r.m));
    return r;
}

void joltMeldung(const char* format, ...) {
    va_list argumente;
    va_start(argumente, format);
    char text[1024];
    std::vsnprintf(text, sizeof text, format, argumente);
    va_end(argumente);
    std::fprintf(stderr, "Jolt: %s\n", text);
}

#ifdef JPH_ENABLE_ASSERTS
bool joltPruefungFehlgeschlagen(const char* ausdruck, const char* meldung, const char* datei, JPH::uint zeile) {
    std::fprintf(stderr, "Jolt-Prüfung fehlgeschlagen: %s:%u: (%s) %s\n", datei, zeile, ausdruck,
                 meldung ? meldung : "");
    return true; // anhalten
}
#endif

// Jolt braucht eine einmalige Anmeldung pro Programm. Mehrere Welten teilen sie sich.
int joltNutzer = 0;
void joltAnmelden() {
    if (joltNutzer++ > 0) return;
    JPH::RegisterDefaultAllocator();
    JPH::Trace = joltMeldung;
    JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = joltPruefungFehlgeschlagen;)
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
}
void joltAbmelden() {
    if (--joltNutzer > 0) return;
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

struct Leiche {
    JPH::BodyID koerper[TEILE_PRO_FIGUR]; // der Helm hat keinen eigenen Körper
    bool hatKoerper[TEILE_PRO_FIGUR] = {};
    Vec3 groesse[TEILE_PRO_FIGUR];
    Mat4 helmAmKopf; // Lage des Helms relativ zum Kopf
    std::vector<JPH::Ref<JPH::Constraint>> gelenke;
    int ruheTakte = 0;     // so viele Takte liegt der Rumpf schon fast still
    bool gebremst = false; // die stärkere Bremse für liegende Körper ist an
};

} // namespace

struct Physik::Innen {
    JPH::BroadPhaseLayerInterfaceTable grobEbenen{Ebene::ANZAHL, Grob::ANZAHL};
    JPH::ObjectLayerPairFilterTable ebenenPaare{Ebene::ANZAHL};
    std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> ebeneGegenGrob;
    std::unique_ptr<JPH::TempAllocatorImpl> zwischenspeicher;
    std::unique_ptr<JPH::JobSystemSingleThreaded> arbeit;
    std::unique_ptr<JPH::PhysicsSystem> system;

    std::vector<JPH::BodyID> karte;
    std::map<int, JPH::BodyID> zusatz; // Quader, die wieder verschwinden können (Fässer)
    int naechsterZusatz = 1;

    static constexpr int MAX_FIGUREN = 10;
    std::array<JPH::Ref<JPH::CharacterVirtual>, MAX_FIGUREN> figuren;
    std::array<bool, MAX_FIGUREN> geduckt{};
    int aktiveFigur = 0;
    JPH::RefConst<JPH::Shape> formStehend, formGeduckt;

    JPH::Ref<JPH::GroupFilterTable> leichenFilter;
    std::map<int, Leiche> leichen; // geordnet, damit die Reihenfolge immer gleich ist
    int naechsteLeiche = 1;

    JPH::RefConst<JPH::Shape> macheFigurForm(float hoehe, float radius) const {
        const float halb = std::max(0.5f * hoehe - radius, 0.01f);
        JPH::RotatedTranslatedShapeSettings einstellung(JPH::Vec3(0.0f, 0.5f * hoehe, 0.0f), JPH::Quat::sIdentity(),
                                                        new JPH::CapsuleShape(halb, radius));
        return einstellung.Create().Get();
    }
};

Physik::Physik() {
    // Reihenfolge wichtig: Jolt muss angemeldet sein, bevor irgendein Jolt-Objekt entsteht.
    joltAnmelden();
    innen_ = std::make_unique<Innen>();
    Innen& i = *innen_;

    i.grobEbenen.MapObjectToBroadPhaseLayer(Ebene::FEST, Grob::FEST);
    i.grobEbenen.MapObjectToBroadPhaseLayer(Ebene::GELAENDER, Grob::FEST);
    i.grobEbenen.MapObjectToBroadPhaseLayer(Ebene::TREPPE_STUFE, Grob::FEST);
    i.grobEbenen.MapObjectToBroadPhaseLayer(Ebene::TREPPE_SCHRAEGE, Grob::FEST);
    i.grobEbenen.MapObjectToBroadPhaseLayer(Ebene::LEICHE, Grob::BEWEGLICH);
    i.grobEbenen.MapObjectToBroadPhaseLayer(Ebene::FIGUR, Grob::BEWEGLICH);
    i.ebenenPaare.EnableCollision(Ebene::FEST, Ebene::LEICHE);
    i.ebenenPaare.EnableCollision(Ebene::GELAENDER, Ebene::LEICHE);
    i.ebenenPaare.EnableCollision(Ebene::TREPPE_STUFE, Ebene::LEICHE);
    i.ebenenPaare.EnableCollision(Ebene::LEICHE, Ebene::LEICHE);
    i.ebenenPaare.EnableCollision(Ebene::FEST, Ebene::FIGUR);
    i.ebenenPaare.EnableCollision(Ebene::GELAENDER, Ebene::FIGUR);
    i.ebenenPaare.EnableCollision(Ebene::TREPPE_SCHRAEGE, Ebene::FIGUR);
    i.ebeneGegenGrob = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(i.grobEbenen, Grob::ANZAHL,
                                                                                 i.ebenenPaare, Ebene::ANZAHL);

    i.zwischenspeicher = std::make_unique<JPH::TempAllocatorImpl>(8 * 1024 * 1024);
    // Ein einzelner Arbeitsfaden: einfach und bei jedem Lauf gleich.
    i.arbeit = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);

    i.system = std::make_unique<JPH::PhysicsSystem>();
    // Platz für die Map und viele liegende Körper (M5a: Körper liegen 30 s, je 14 Teile).
    i.system->Init(4096, 0, 8192, 4096, i.grobEbenen, *i.ebeneGegenGrob, i.ebenenPaare);
    i.system->SetGravity(JPH::Vec3(0.0f, -LEICHEN_SCHWERKRAFT, 0.0f));

    // Teile desselben Körpers stoßen nicht aneinander.
    i.leichenFilter = new JPH::GroupFilterTable(TEILE_PRO_FIGUR);
    for (JPH::uint a = 0; a < TEILE_PRO_FIGUR; ++a) {
        for (JPH::uint b = a + 1; b < TEILE_PRO_FIGUR; ++b) i.leichenFilter->DisableCollision(a, b);
    }
}

Physik::~Physik() {
    Innen& i = *innen_;
    JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    for (auto& [nummer, leiche] : i.leichen) {
        (void)nummer;
        for (auto& gelenk : leiche.gelenke) i.system->RemoveConstraint(gelenk);
        for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
            if (!leiche.hatKoerper[t]) continue;
            koerper.RemoveBody(leiche.koerper[t]);
            koerper.DestroyBody(leiche.koerper[t]);
        }
    }
    i.leichen.clear();
    for (auto& f : i.figuren) f = nullptr;
    for (auto& [nummer, id] : i.zusatz) {
        (void)nummer;
        koerper.RemoveBody(id);
        koerper.DestroyBody(id);
    }
    i.zusatz.clear();
    for (JPH::BodyID id : i.karte) {
        koerper.RemoveBody(id);
        koerper.DestroyBody(id);
    }
    i.formStehend = nullptr;
    i.formGeduckt = nullptr;
    i.leichenFilter = nullptr;
    i.system.reset();
    innen_.reset();
    joltAbmelden();
}

void Physik::baueKarte(const std::vector<Block>& bloecke) {
    Innen& i = *innen_;
    JPH::BodyInterface& koerper = i.system->GetBodyInterface();

    // Treppen-Läufe erkennen und für Spielfiguren jeweils als glatten, soliden Gleitkeil
    // (Ebene::TREPPE_SCHRAEGE) anlegen. Die einzelnen Stufen bleiben auf Ebene::TREPPE_STUFE
    // für Schüsse, Sichtlinien, Granaten, Schritt-Material und umfallende Körper exakt erhalten.
    std::vector<bool> istTreppenStufe(bloecke.size(), false);
    for (std::size_t idx = 0; idx < bloecke.size();) {
        ErkannteTreppe treppe;
        if (!erkenneTreppeAb(bloecke, idx, treppe)) {
            ++idx;
            continue;
        }
        const float qMid = 0.5f * (treppe.quer0 + treppe.quer1);
        const float tMid = 0.5f * (treppe.laufUnten + treppe.laufOben);
        const float yMid = 0.5f * (treppe.yUnten + treppe.yOben);
        const float dq0 = treppe.quer0 - qMid, dq1 = treppe.quer1 - qMid;
        const float dtU = treppe.laufUnten - tMid, dtO = treppe.laufOben - tMid;
        const float dy0 = treppe.yUnten - yMid, dy1 = treppe.yOben - yMid;

        JPH::Vec3 ort;
        JPH::Vec3 punkte[6];
        if (treppe.entlangZ) {
            ort = JPH::Vec3(qMid, yMid, tMid);
            punkte[0] = JPH::Vec3(dq0, dy0, dtU);
            punkte[1] = JPH::Vec3(dq1, dy0, dtU);
            punkte[2] = JPH::Vec3(dq0, dy0, dtO);
            punkte[3] = JPH::Vec3(dq1, dy0, dtO);
            punkte[4] = JPH::Vec3(dq0, dy1, dtO);
            punkte[5] = JPH::Vec3(dq1, dy1, dtO);
        } else {
            ort = JPH::Vec3(tMid, yMid, qMid);
            punkte[0] = JPH::Vec3(dtU, dy0, dq0);
            punkte[1] = JPH::Vec3(dtU, dy0, dq1);
            punkte[2] = JPH::Vec3(dtO, dy0, dq0);
            punkte[3] = JPH::Vec3(dtO, dy0, dq1);
            punkte[4] = JPH::Vec3(dtO, dy1, dq0);
            punkte[5] = JPH::Vec3(dtO, dy1, dq1);
        }
        JPH::ConvexHullShapeSettings keilEinstellung(punkte, 6, 0.0f);
        const JPH::ShapeSettings::ShapeResult keilErgebnis = keilEinstellung.Create();
        if (keilErgebnis.IsValid()) {
            JPH::BodyCreationSettings einstellung(keilErgebnis.Get().GetPtr(), ort, JPH::Quat::sIdentity(),
                                                  JPH::EMotionType::Static, Ebene::TREPPE_SCHRAEGE);
            i.karte.push_back(koerper.CreateAndAddBody(einstellung, JPH::EActivation::DontActivate));
            for (std::size_t k = treppe.von; k < treppe.bis; ++k) istTreppenStufe[k] = true;
        }
        idx = treppe.bis;
    }

    for (std::size_t idx = 0; idx < bloecke.size(); ++idx) {
        const Block& block = bloecke[idx];
        JPH::Vec3 ort;
        JPH::Quat drehung;
        Vec3 groesse;
        zerlege(block.lage(), ort, drehung, groesse);
        const JPH::Vec3 halb(0.5f * groesse.x, 0.5f * groesse.y, 0.5f * groesse.z);
        const JPH::ObjectLayer ebene =
            block.art == BlockArt::Gelaender ? Ebene::GELAENDER
                                             : (istTreppenStufe[idx] ? Ebene::TREPPE_STUFE : Ebene::FEST);
        JPH::BodyCreationSettings einstellung(new JPH::BoxShape(halb, 0.0f), ort, drehung, JPH::EMotionType::Static,
                                              ebene);
        i.karte.push_back(koerper.CreateAndAddBody(einstellung, JPH::EActivation::DontActivate));
    }
    i.system->OptimizeBroadPhase();
}

int Physik::neuerQuader(const Block& block) {
    Innen& i = *innen_;
    JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    JPH::Vec3 ort;
    JPH::Quat drehung;
    Vec3 groesse;
    zerlege(block.lage(), ort, drehung, groesse);
    const JPH::Vec3 halb(0.5f * groesse.x, 0.5f * groesse.y, 0.5f * groesse.z);
    const JPH::ObjectLayer ebene = block.art == BlockArt::Gelaender ? Ebene::GELAENDER : Ebene::FEST;
    JPH::BodyCreationSettings einstellung(new JPH::BoxShape(halb, 0.0f), ort, drehung, JPH::EMotionType::Static,
                                          ebene);
    const int nummer = i.naechsterZusatz++;
    i.zusatz[nummer] = koerper.CreateAndAddBody(einstellung, JPH::EActivation::DontActivate);
    return nummer;
}

void Physik::entferneQuader(int nummer) {
    Innen& i = *innen_;
    const auto it = i.zusatz.find(nummer);
    if (it == i.zusatz.end()) return;
    JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    koerper.RemoveBody(it->second);
    koerper.DestroyBody(it->second);
    i.zusatz.erase(it);
}

void Physik::waehleFigur(int platz) {
    innen_->aktiveFigur = std::clamp(platz, 0, Innen::MAX_FIGUREN - 1);
}

void Physik::erzeugeFigur(const FigurForm& form, Vec3 ort) {
    erzeugeFigurAnPlatz(innen_->aktiveFigur, form, ort);
}

void Physik::erzeugeFigurAnPlatz(int platz, const FigurForm& form, Vec3 ort) {
    Innen& i = *innen_;
    platz = std::clamp(platz, 0, Innen::MAX_FIGUREN - 1);
    i.formStehend = i.macheFigurForm(form.hoeheStehend, form.radius);
    i.formGeduckt = i.macheFigurForm(form.hoeheGeduckt, form.radius);
    i.geduckt[static_cast<std::size_t>(platz)] = false;

    JPH::CharacterVirtualSettings einstellung;
    einstellung.mShape = i.formStehend;
    einstellung.mMaxSlopeAngle = JPH::DegreesToRadians(50.0f);
    einstellung.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -form.radius);
    einstellung.mMass = 80.0f;
    einstellung.mEnhancedInternalEdgeRemoval = true; // kein Hängenbleiben an Stoßkanten zwischen Quadern
    i.figuren[static_cast<std::size_t>(platz)] =
        new JPH::CharacterVirtual(&einstellung, zuJolt(ort), JPH::Quat::sIdentity(), 0, i.system.get());
}

void Physik::entferneFigurAnPlatz(int platz) {
    Innen& i = *innen_;
    if (platz < 0 || platz >= Innen::MAX_FIGUREN) return;
    i.figuren[static_cast<std::size_t>(platz)] = nullptr;
    i.geduckt[static_cast<std::size_t>(platz)] = false;
}

FigurBewegung Physik::bewegeFigur(Vec3 wunschTempo, float dt, float schwerkraft) {
    Innen& i = *innen_;
    auto& figur = i.figuren[static_cast<std::size_t>(i.aktiveFigur)];
    if (!figur) return {};
    const auto grobFilter = i.system->GetDefaultBroadPhaseLayerFilter(Ebene::FIGUR);
    const auto ebenenFilter = i.system->GetDefaultLayerFilter(Ebene::FIGUR);
    const JPH::Vec3 vorher = figur->GetPosition();
    const bool warAmBoden = figur->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;

    // Auf begehbaren Schrägen (Rampen & glatte Treppen-Keile) die horizontale Wunschgeschwindigkeit
    // auf die Schrägen-Ebene ausrichten, damit Bergauf-Laufen und -Sprinten ihr volles 3D-Tempo
    // behalten statt um cos²(Winkel) auszubremsen. Vorher steile Wandkontakte herausprojizieren,
    // damit man beim Drücken gegen eine Wand auf einer Treppe nicht an der Wand hochgleitet.
    JPH::Vec3 zielTempo = zuJolt(wunschTempo);
    if (warAmBoden && wunschTempo.y <= 0.01f) {
        const JPH::Vec3 bodenN = figur->GetGroundNormal();
        const float ny = bodenN.GetY();
        if (ny > 0.65f && ny < 0.999f) {
            JPH::Vec3 flach(wunschTempo.x, 0.0f, wunschTempo.z);
            for (const JPH::CharacterContact& c : figur->GetActiveContacts()) {
                if (!c.mHadCollision || c.mWasDiscarded || !figur->IsSlopeTooSteep(c.mSurfaceNormal)) continue;
                JPH::Vec3 wn = c.mContactNormal;
                wn.SetY(0.0f);
                const float wLenSq = wn.LengthSq();
                if (wLenSq <= 1.0e-12f) continue;
                const float dotW = wn.Dot(flach);
                if (dotW < 0.0f) flach -= (dotW / wLenSq) * wn;
            }
            const float flachTempo = flach.Length();
            const float bergauf = -(flach.GetX() * bodenN.GetX() + flach.GetZ() * bodenN.GetZ());
            if (flachTempo > 1.0e-4f && bergauf > 1.0e-4f) {
                const JPH::Vec3 schraeg(flach.GetX(), bergauf / ny, flach.GetZ());
                const float schraegLen = schraeg.Length();
                if (schraegLen > 1.0e-4f) zielTempo = schraeg * (flachTempo / schraegLen);
            }
        }
    }
    figur->SetLinearVelocity(zielTempo);

    JPH::CharacterVirtual::ExtendedUpdateSettings einstellung;
    einstellung.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.45f, 0.0f);
    einstellung.mWalkStairsStepUp = JPH::Vec3(0.0f, 0.42f, 0.0f);
    // Mindestens 8 cm Vorwärtsschritt (und 22 cm Testweite) für einzelne Stufen/Absätze
    // ohne Treppen-Keil, damit auch langsames Gehen oder Kriechen sauber hochkommt.
    einstellung.mWalkStairsMinStepForward = 0.08f;
    einstellung.mWalkStairsStepForwardTest = 0.22f;
    figur->ExtendedUpdate(dt, JPH::Vec3(0.0f, -schwerkraft, 0.0f), einstellung, grobFilter, ebenenFilter, {}, {},
                          *i.zwischenspeicher);

    // Beim Überqueren einer Treppen- oder Rampenkante nach oben (ohne Sprung) löst sich
    // die Kapsel durch die Aufwärtskomponente kurz vom oberen Podest. Jolts ExtendedUpdate
    // überspringt StickToFloor bei velocity.y > 0; hier legen wir die Figur sauber ans Podest an,
    // aber nur wenn darunter wirklich begehbarer Boden (OnGround) liegt.
    if (warAmBoden && wunschTempo.y <= 0.01f &&
        figur->GetGroundState() != JPH::CharacterBase::EGroundState::OnGround) {
        const JPH::RVec3 vorAnlegen = figur->GetPosition();
        if (figur->StickToFloor(einstellung.mStickToFloorStepDown, grobFilter, ebenenFilter, {}, {},
                                *i.zwischenspeicher)) {
            if (figur->GetGroundState() != JPH::CharacterBase::EGroundState::OnGround) {
                figur->SetPosition(vorAnlegen);
                figur->RefreshContacts(grobFilter, ebenenFilter, {}, {}, *i.zwischenspeicher);
            }
        }
    }

    FigurBewegung ergebnis;
    ergebnis.ort = vonJolt(figur->GetPosition());
    // Das tatsächliche Tempo ergibt sich aus der zurückgelegten Strecke. (Jolt
    // selbst meldet nur das gewünschte Tempo zurück, auch wenn eine Wand im Weg war.)
    ergebnis.tempo = dt > 0.0f ? vonJolt((figur->GetPosition() - vorher) / dt) : Vec3{};
    ergebnis.amBoden = figur->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (ergebnis.amBoden) ergebnis.bodenNormale = vonJolt(figur->GetGroundNormal());
    return ergebnis;
}

bool Physik::setzeGeduckt(bool geduckt) {
    Innen& i = *innen_;
    const std::size_t idx = static_cast<std::size_t>(i.aktiveFigur);
    auto& figur = i.figuren[idx];
    if (!figur) return false;
    if (geduckt == i.geduckt[idx]) return true;
    const JPH::Shape* form = geduckt ? i.formGeduckt.GetPtr() : i.formStehend.GetPtr();
    const bool ok = figur->SetShape(form, 1.5f * i.system->GetPhysicsSettings().mPenetrationSlop,
                                    i.system->GetDefaultBroadPhaseLayerFilter(Ebene::FIGUR),
                                    i.system->GetDefaultLayerFilter(Ebene::FIGUR), {}, {}, *i.zwischenspeicher);
    if (ok) i.geduckt[idx] = geduckt;
    return ok;
}

bool Physik::istGeduckt() const {
    return innen_->geduckt[static_cast<std::size_t>(innen_->aktiveFigur)];
}

void Physik::versetzeFigur(Vec3 ort) {
    Innen& i = *innen_;
    auto& figur = i.figuren[static_cast<std::size_t>(i.aktiveFigur)];
    if (!figur) return;
    figur->SetPosition(zuJolt(ort));
    figur->SetLinearVelocity(JPH::Vec3::sZero());
    figur->RefreshContacts(i.system->GetDefaultBroadPhaseLayerFilter(Ebene::FIGUR),
                           i.system->GetDefaultLayerFilter(Ebene::FIGUR), {}, {}, *i.zwischenspeicher);
}

bool Physik::figurPasst(Vec3 ort, bool geduckt) const {
    const Innen& i = *innen_;
    const JPH::Shape* form = geduckt ? i.formGeduckt.GetPtr() : i.formStehend.GetPtr();
    // Ein paar Zentimeter über dem Boden prüfen, damit der Boden selbst nicht als Hindernis zählt.
    const JPH::Vec3 fuss = zuJolt(ort) + JPH::Vec3(0.0f, 0.06f, 0.0f);
    const JPH::Mat44 lage = JPH::Mat44::sTranslation(fuss + form->GetCenterOfMass());
    JPH::CollideShapeSettings einstellung;
    JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> sammler;
    i.system->GetNarrowPhaseQuery().CollideShape(form, JPH::Vec3::sReplicate(1.0f), lage, einstellung,
                                                 JPH::Vec3::sZero(), sammler,
                                                 i.system->GetDefaultBroadPhaseLayerFilter(Ebene::FIGUR),
                                                 i.system->GetDefaultLayerFilter(Ebene::FIGUR));
    return !sammler.HadHit();
}

StrahlTreffer Physik::strahl(Vec3 start, Vec3 richtung, float maxEntfernung, bool mitGelaender) const {
    const Innen& i = *innen_;
    StrahlTreffer treffer;
    const JPH::RRayCast strahl(zuJolt(start), zuJolt(richtung) * maxEntfernung);
    JPH::RayCastResult ergebnis;
    const StrahlEbenenFilter filter(mitGelaender);
    const bool getroffen = i.system->GetNarrowPhaseQuery().CastRay(
        strahl, ergebnis, JPH::SpecifiedBroadPhaseLayerFilter(Grob::FEST), filter);
    if (!getroffen) return treffer;

    treffer.getroffen = true;
    treffer.entfernung = ergebnis.mFraction * maxEntfernung;
    const JPH::Vec3 ort = strahl.GetPointOnRay(ergebnis.mFraction);
    treffer.ort = vonJolt(ort);
    JPH::BodyLockRead sperre(i.system->GetBodyLockInterface(), ergebnis.mBodyID);
    if (sperre.Succeeded()) {
        treffer.normale = vonJolt(sperre.GetBody().GetWorldSpaceSurfaceNormal(ergebnis.mSubShapeID2, ort));
    } else {
        treffer.normale = -richtung;
    }
    return treffer;
}

int Physik::erzeugeLeiche(const FigurPose& pose, Vec3 tempo, int getroffenesTeil, Vec3 stoss) {
    Innen& i = *innen_;
    JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    const int nummer = i.naechsteLeiche++;
    Leiche leiche;

    const int kopf = static_cast<int>(TeilArt::Kopf);
    const int helm = static_cast<int>(TeilArt::Helm);
    Mat4 kopfOhneGroesse; // Lage des Kopfes ohne seine Größe

    for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
        JPH::Vec3 ort;
        JPH::Quat drehung;
        Vec3 groesse;
        zerlege(pose[static_cast<std::size_t>(t)].welt, ort, drehung, groesse);
        leiche.groesse[t] = groesse;
        if (t == kopf) kopfOhneGroesse = alsMat4(JPH::Mat44::sRotationTranslation(drehung, ort));
        if (t == helm) continue; // der Helm sitzt fest auf dem Kopf

        const JPH::Vec3 halb(0.5f * groesse.x, 0.5f * groesse.y, 0.5f * groesse.z);
        const float kleinste = std::min({halb.GetX(), halb.GetY(), halb.GetZ()});
        JPH::BodyCreationSettings einstellung(new JPH::BoxShape(halb, std::min(0.02f, 0.4f * kleinste)), ort, drehung,
                                              JPH::EMotionType::Dynamic, Ebene::LEICHE);
        einstellung.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        einstellung.mMassPropertiesOverride.mMass = TEIL_GEWICHT[t];
        einstellung.mLinearDamping = FAELLT_BREMSE_TEMPO;
        einstellung.mAngularDamping = FAELLT_BREMSE_DREHUNG;
        // Stoff auf Beton statt Eis (M5a): Mit der Standard-Reibung von Jolt (0,2) rutschten Körper
        // nach dem Fallen noch mehrere Meter weit.
        einstellung.mFriction = LEICHEN_REIBUNG;
        einstellung.mRestitution = 0.0f;
        einstellung.mLinearVelocity = zuJolt(tempo);
        einstellung.mCollisionGroup = JPH::CollisionGroup(i.leichenFilter, static_cast<JPH::CollisionGroup::GroupID>(nummer),
                                                          static_cast<JPH::CollisionGroup::SubGroupID>(t));
        leiche.koerper[t] = koerper.CreateAndAddBody(einstellung, JPH::EActivation::Activate);
        leiche.hatKoerper[t] = true;
    }

    // Helm: Lage relativ zum Kopf merken.
    Mat4 kopfUmgekehrt;
    if (kehreUm(kopfOhneGroesse, &kopfUmgekehrt)) {
        leiche.helmAmKopf = kopfUmgekehrt * pose[static_cast<std::size_t>(helm)].welt;
    }

    // Gelenke zwischen den Teilen, mit Grenzen (M5a). Alle Achsen in Weltkoordinaten,
    // so wie die Teile beim Tod liegen.
    const JPH::BodyLockInterfaceNoLock& sperre = i.system->GetBodyLockInterfaceNoLock();
    for (const Gelenk& g : GELENKE) {
        const int k = static_cast<int>(g.kind), e = static_cast<int>(g.eltern);
        JPH::Body* kindKoerper = sperre.TryGetBody(leiche.koerper[k]);
        JPH::Body* elternKoerper = sperre.TryGetBody(leiche.koerper[e]);
        if (!kindKoerper || !elternKoerper) continue;
        const Mat4& kindLage = pose[static_cast<std::size_t>(k)].welt;
        const Mat4& elternLage = pose[static_cast<std::size_t>(e)].welt;
        const Vec3 anker = transformierePunkt(kindLage, g.anker);
        // Längsachse des Kind-Teils, vom Gelenk ins Teil hinein.
        const Vec3 laengs = normiert(ortVon(kindLage) - anker);

        JPH::Ref<JPH::Constraint> gelenk;
        if (g.art == GelenkArt::Kegel) {
            JPH::SwingTwistConstraintSettings einstellung;
            einstellung.mSpace = JPH::EConstraintSpace::WorldSpace;
            einstellung.mPosition1 = einstellung.mPosition2 = JPH::RVec3(anker.x, anker.y, anker.z);
            // Mitte des Kegels: fest im Eltern-Teil, oder die Lage beim Tod.
            // (Die Lage-Matrix enthält die Größe des Teils; gedreht wird nur mit seinen Achsen.)
            Vec3 mitte = laengs;
            if (laenge(g.mitte) > 0.0f) {
                const Vec3 m = normiert(g.mitte);
                mitte = normiert(achse(elternLage, 0) * m.x + achse(elternLage, 1) * m.y + achse(elternLage, 2) * m.z);
            }
            // Querachse des Kind-Teils (senkrecht zur Längsachse). Für das Eltern-Teil dieselbe Achse,
            // mit der kürzesten Drehung zur Mitte gebracht: So ist die Drehung um die Längsachse beim
            // Tod null, und die Grenzen dafür gelten in beide Richtungen gleich.
            Vec3 quer = achse(kindLage, 0);
            quer = normiert(quer - laengs * skalar(quer, laengs));
            const Vec3 querEltern = normiert(drehtWieVonNach(quer, laengs, mitte));
            const float schwung = std::acos(std::clamp(skalar(laengs, mitte), -1.0f, 1.0f));
            const float kegel = std::max(g.kegel, schwung + 0.05f);
            einstellung.mTwistAxis1 = zuJolt(mitte);
            einstellung.mPlaneAxis1 = zuJolt(querEltern);
            einstellung.mTwistAxis2 = zuJolt(laengs);
            einstellung.mPlaneAxis2 = zuJolt(quer);
            einstellung.mNormalHalfConeAngle = kegel;
            einstellung.mPlaneHalfConeAngle = kegel;
            einstellung.mTwistMinAngle = -g.drehung;
            einstellung.mTwistMaxAngle = g.drehung;
            einstellung.mNumVelocityStepsOverride = GELENK_DURCHGAENGE_TEMPO;
            einstellung.mNumPositionStepsOverride = GELENK_DURCHGAENGE_LAGE;
            gelenk = einstellung.Create(*elternKoerper, *kindKoerper);
        } else {
            // Scharnier um die x-Achse des Eltern-Teils. Der Winkel ist null, wenn beide Teile in
            // dieselbe Richtung zeigen; so gelten die Grenzen unabhängig von der Haltung beim Tod.
            const Vec3 scharnier = achse(elternLage, 0);
            Vec3 elternLaengs = -achse(elternLage, 1);
            elternLaengs = normiert(elternLaengs - scharnier * skalar(elternLaengs, scharnier));
            Vec3 kindLaengs = -achse(kindLage, 1);
            kindLaengs = normiert(kindLaengs - scharnier * skalar(kindLaengs, scharnier));
            const float jetzt = winkelUm(elternLaengs, kindLaengs, scharnier);
            JPH::HingeConstraintSettings einstellung;
            einstellung.mSpace = JPH::EConstraintSpace::WorldSpace;
            einstellung.mPoint1 = einstellung.mPoint2 = JPH::RVec3(anker.x, anker.y, anker.z);
            einstellung.mHingeAxis1 = einstellung.mHingeAxis2 = zuJolt(scharnier);
            einstellung.mNormalAxis1 = zuJolt(elternLaengs);
            einstellung.mNormalAxis2 = zuJolt(kindLaengs);
            einstellung.mLimitsMin = std::min(g.min, jetzt - 0.05f);
            einstellung.mLimitsMax = std::max(g.max, jetzt + 0.05f);
            einstellung.mNumVelocityStepsOverride = GELENK_DURCHGAENGE_TEMPO;
            einstellung.mNumPositionStepsOverride = GELENK_DURCHGAENGE_LAGE;
            gelenk = einstellung.Create(*elternKoerper, *kindKoerper);
        }
        i.system->AddConstraint(gelenk);
        leiche.gelenke.push_back(gelenk);
    }

    // Stoß der Kugel: ein Teil auf das getroffene Teil, der Rest auf Brust und Hüfte, damit der
    // ganze Körper in Schussrichtung fällt.
    if (getroffenesTeil >= 0 && getroffenesTeil < TEILE_PRO_FIGUR) {
        const int ziel = leiche.hatKoerper[getroffenesTeil] ? getroffenesTeil : kopf;
        const int brust = static_cast<int>(TeilArt::Brust), huefte = static_cast<int>(TeilArt::Huefte);
        const float staerke = laenge(stoss);
        float aufTeil = STOSS_AUF_TEIL;
        if (ziel != brust && ziel != huefte && staerke > 0.0f) {
            aufTeil = std::min(aufTeil, TEIL_GEWICHT[ziel] * TEIL_HOECHSTENS / staerke);
        }
        if (ziel == brust || ziel == huefte) aufTeil = 0.0f; // der Rumpf bekommt ohnehin alles
        const float rest = 1.0f - aufTeil;
        const float zurBrust = rest * STOSS_AUF_BRUST / (STOSS_AUF_BRUST + STOSS_AUF_HUEFTE);
        if (aufTeil > 0.0f) koerper.AddImpulse(leiche.koerper[ziel], zuJolt(stoss * aufTeil));
        koerper.AddImpulse(leiche.koerper[brust], zuJolt(stoss * zurBrust));
        koerper.AddImpulse(leiche.koerper[huefte], zuJolt(stoss * (rest - zurBrust)));
    }

    i.leichen.emplace(nummer, std::move(leiche));
    return nummer;
}

void Physik::entferneLeiche(int nummer) {
    Innen& i = *innen_;
    const auto fund = i.leichen.find(nummer);
    if (fund == i.leichen.end()) return;
    JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    for (auto& gelenk : fund->second.gelenke) i.system->RemoveConstraint(gelenk);
    for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
        if (!fund->second.hatKoerper[t]) continue;
        koerper.RemoveBody(fund->second.koerper[t]);
        koerper.DestroyBody(fund->second.koerper[t]);
    }
    i.leichen.erase(fund);
}

bool Physik::leseLeiche(int nummer, LeichenTeile& teile) const {
    const Innen& i = *innen_;
    const auto fund = i.leichen.find(nummer);
    if (fund == i.leichen.end()) return false;
    const Leiche& leiche = fund->second;
    const JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    const int kopf = static_cast<int>(TeilArt::Kopf);
    const int helm = static_cast<int>(TeilArt::Helm);
    Mat4 kopfLage;
    for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
        if (!leiche.hatKoerper[t]) continue;
        const Mat4 lage = alsMat4(koerper.GetWorldTransform(leiche.koerper[t]));
        if (t == kopf) kopfLage = lage;
        teile[static_cast<std::size_t>(t)] = lage * skalierung(leiche.groesse[t]);
    }
    teile[static_cast<std::size_t>(helm)] = kopfLage * leiche.helmAmKopf;
    return true;
}

int Physik::anzahlLeichen() const {
    return static_cast<int>(innen_->leichen.size());
}

void Physik::schritt(float dt) {
    Innen& i = *innen_;
    if (i.leichen.empty()) return; // ohne bewegliche Körper gibt es nichts zu rechnen
    // Zwei Teilschritte pro Takt: Die Gelenke der Körper bleiben so auch bei harten Aufprallen beisammen (M5a).
    i.system->Update(dt, 2, i.zwischenspeicher.get(), i.arbeit.get());

    // Liegt der Rumpf still, wird der ganze Körper stärker gebremst, damit nichts lange nachpendelt (siehe oben).
    const JPH::BodyLockInterfaceNoLock& sperre = i.system->GetBodyLockInterfaceNoLock();
    const int brust = static_cast<int>(TeilArt::Brust), huefte = static_cast<int>(TeilArt::Huefte);
    for (auto& [nummer, leiche] : i.leichen) {
        (void)nummer;
        bool still = true;
        for (int t : {brust, huefte}) {
            const JPH::Body* teil = leiche.hatKoerper[t] ? sperre.TryGetBody(leiche.koerper[t]) : nullptr;
            if (!teil) continue;
            still = still && teil->GetLinearVelocity().Length() < RUHE_TEMPO && teil->GetAngularVelocity().Length() < RUHE_DREHUNG;
        }
        leiche.ruheTakte = still ? std::min(leiche.ruheTakte + 1, RUHE_TAKTE) : 0;
        const bool bremsen = leiche.ruheTakte >= RUHE_TAKTE;
        if (bremsen == leiche.gebremst) continue;
        leiche.gebremst = bremsen;
        for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
            JPH::Body* teil = leiche.hatKoerper[t] ? sperre.TryGetBody(leiche.koerper[t]) : nullptr;
            if (!teil) continue;
            JPH::MotionProperties* bewegung = teil->GetMotionProperties();
            bewegung->SetLinearDamping(bremsen ? LIEGT_BREMSE_TEMPO : FAELLT_BREMSE_TEMPO);
            bewegung->SetAngularDamping(bremsen ? LIEGT_BREMSE_DREHUNG : FAELLT_BREMSE_DREHUNG);
        }
    }
}

std::uint64_t Physik::pruefsumme() const {
    const Innen& i = *innen_;
    Fnv1a fnv;
    auto mische64 = [&fnv](float wert) { fnv.bytes(&wert, sizeof wert); };
    auto ortDazu = [&](JPH::Vec3Arg ort) {
        mische64(ort.GetX());
        mische64(ort.GetY());
        mische64(ort.GetZ());
    };
    for (const auto& figur : i.figuren) {
        if (figur) ortDazu(figur->GetPosition());
    }
    const JPH::BodyInterface& koerper = i.system->GetBodyInterface();
    for (const auto& [nummer, leiche] : i.leichen) {
        (void)nummer;
        for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
            if (leiche.hatKoerper[t]) ortDazu(koerper.GetPosition(leiche.koerper[t]));
        }
    }
    return fnv.h;
}

} // namespace milly
