#include "kern/navigation.h"
#include "kern/pruefsumme.h"

#include <DetourCommon.h>
#include <DetourCrowd.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <Recast.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

namespace {

constexpr int MAX_LAEUFER = 96;
constexpr int MAX_WEG = 512;
constexpr float SUCH_HOEHE = 2.0f;
constexpr unsigned short FLAG_BEGEHBAR = 1;
// Flächenstücke im Grundriss eines Gebäudes (Karte::gebaeude). Läufer, die Gebäude meiden (der Sniper), dürfen
// sie nicht betreten; für alle anderen ändert sich nichts.
constexpr unsigned short FLAG_GEBAEUDE = 2;
// Kletter-Verbindungen (Off-Mesh-Links) sowie erhöhte Flächen (z. B. einzelne Containerdächer), die nur per
// Klettern erreichbar sind. Nur kletterfähige Gegner (Stürmer, Soldat, Infiltrator, Bomber) nutzen dieses Flag.
constexpr unsigned short FLAG_KLETTERN = 4;
// Flächen-Arten für Treppen, zu denen es eine zweite gibt (Karte::aufgaenge): Seite 1 und Seite 2.
constexpr unsigned char FLAECHE_SEITE_1 = 1;
constexpr unsigned char FLAECHE_SEITE_2 = 2;
// Flächen-Arten für Kletter-Verbindungen (Off-Mesh-Links).
constexpr unsigned char FLAECHE_KLETTERN = 3;
constexpr unsigned char FLAECHE_UEBERSTEIGEN = 4;
// Um so viel länger zählt ein Meter auf einer Treppe der gemiedenen Seite. Eine Büro-Treppe ist gut 5 m lang:
// Der Läufer nimmt also bis zu etwa 25 m Umweg in Kauf, um über „seine“ Treppe zu gehen.
constexpr float KOSTEN_GEMIEDEN = 6.0f;
// Kletter-Kosten: etwas höher als normaler Boden, damit Gegner nicht unnötig über Kleinkram klettern, wenn ein
// kurzer Umweg frei ist – aber sofort über Sperren/Kanten und auf Container klettern, wenn es lohnt oder nötig ist.
constexpr float KOSTEN_KLETTERN = 3.2f;
constexpr float KOSTEN_UEBERSTEIGEN = 2.6f;
// Abstand halten: so stark (in m/s) drängen Läufer einander weg. Muss klar unter dem Tempo des langsamsten
// Gegners liegen (Gepanzerter: 1,8 m/s). Mit dem früheren Wert 2,0 hoben sich Laufen und Wegdrängen genau auf:
// Zwei langsame Gegner, die von zwei Seiten zur selben Tür wollten, blieben 1,5 m voreinander für immer stehen.
constexpr float ABSTAND_HALTEN = 0.5f;
// Enge Stelle: Die Lauffläche ist dort schmaler als so viele Meter (die echte Öffnung ist 0,8 m breiter,
// weil die Lauffläche zu jeder Wand Abstand hält). Trifft auf Treppen (1,2 m), Türen (0,6 m) und schmale Gänge zu.
constexpr float ENG_BREITE = 1.9f;
// Stau: Der Läufer hat ein Ziel, verlässt aber einen Kreis mit diesem Radius (Meter) nicht.
constexpr float STAU_KREIS = 0.8f;

// Zufall für findRandomPointAroundCircle (die Bibliothek erwartet eine Funktion ohne Zustand).
thread_local Zufall* aktuellerZufall = nullptr;
float zufallsZahl() { return aktuellerZufall ? aktuellerZufall->einheit() : 0.5f; }

struct NavMeshLoeschen {
    void operator()(dtNavMesh* n) const { dtFreeNavMesh(n); }
};
struct QueryLoeschen {
    void operator()(dtNavMeshQuery* q) const { dtFreeNavMeshQuery(q); }
};
struct CrowdLoeschen {
    void operator()(dtCrowd* c) const { dtFreeCrowd(c); }
};

void alsFeld(Vec3 v, float* f) {
    f[0] = v.x;
    f[1] = v.y;
    f[2] = v.z;
}
Vec3 alsVec(const float* f) { return {f[0], f[1], f[2]}; }

// Ein Recast-Kontext ohne Protokoll und ohne Zeitmessung.
class StillerKontext : public rcContext {
public:
    StillerKontext() : rcContext(false) {}
};

// Metadaten einer Off-Mesh-Kletterverbindung (über userId im NavMesh verknüpft).
struct KletterLink {
    Vec3 a;
    Vec3 b;
    Vec3 wand;                // Punkt direkt an der Kletterwand (~0,30 m vor der Fläche)
    float kantenHoehe = 0.0f; // Oberkante des Hindernisses / Containers
    bool uebersteigen = false; // true = über niedrige Sperre/Kiste, false = auf/von Kante/Container
};

// Laufender Klettervorgang eines einzelnen Läufers (deterministisch, ohne Wanduhr).
struct KletterZustand {
    bool aktiv = false;
    Vec3 von;
    Vec3 wand;
    Vec3 nach;
    Vec3 ziel;
    bool hatteZiel = false;
    dtPolyRef endRef = 0;
    float zeit = 0.0f;
    float dauer = 0.6f;
    float richtung = 0.0f;
    float kantenHoehe = 0.0f;
    bool hoch = true;
    bool uebersteigen = false;
};

// Sucht im erodierten Recast-Höhenfeld an (wunsch.x, wunsch.z) eine begehbare Fläche im Höhenbereich [minY, maxY],
// die zu einer echten NavMesh-Region gehört (reg != 0). Liefert den exakten Mittelpunkt dieser Zelle.
bool findeLaufHoehe(const rcCompactHeightfield& chf, Vec3 wunsch, float minY, float maxY, float zielY, Vec3* aus) {
    const int gx0 = static_cast<int>(std::floor((wunsch.x - chf.bmin[0]) / chf.cs));
    const int gz0 = static_cast<int>(std::floor((wunsch.z - chf.bmin[2]) / chf.cs));
    static constexpr int VERSATZ[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    bool gefunden = false;
    float besterAbstand = 1.0e9f;
    Vec3 besterOrt{};
    for (int v = 0; v < 5; ++v) {
        const int gx = gx0 + VERSATZ[v][0];
        const int gz = gz0 + VERSATZ[v][1];
        if (gx < 0 || gz < 0 || gx >= chf.width || gz >= chf.height) continue;
        const rcCompactCell& zelle = chf.cells[static_cast<std::size_t>(gx + gz * chf.width)];
        for (int s = static_cast<int>(zelle.index), ende = static_cast<int>(zelle.index + zelle.count); s < ende; ++s) {
            if (chf.areas[s] == RC_NULL_AREA || chf.spans[s].reg == 0) continue;
            const float y = chf.bmin[1] + static_cast<float>(chf.spans[s].y) * chf.ch;
            if (y < minY || y > maxY) continue;
            const float dy = std::fabs(y - zielY) + (v == 0 ? 0.0f : 0.05f);
            if (dy < besterAbstand) {
                besterAbstand = dy;
                besterOrt = {chf.bmin[0] + (static_cast<float>(gx) + 0.5f) * chf.cs, y,
                             chf.bmin[2] + (static_cast<float>(gz) + 0.5f) * chf.cs};
                gefunden = true;
            }
        }
        if (v == 0 && gefunden) break; // exakte Zelle gefunden
    }
    if (gefunden && aus) *aus = besterOrt;
    return gefunden;
}

// Prüft, ob die Strecke von a nach b frei von festen Quadern (inkl. Geländern) ist.
bool streckeFreiVonBloecken(Vec3 a, Vec3 b, const std::vector<Block>& bloecke, const std::vector<Mat4>& lagen) {
    const Vec3 d = b - a;
    const float l = laenge(d);
    if (l < 1.0e-4f) return true;
    const Vec3 dir = d * (1.0f / l);
    for (std::size_t idx = 0; idx < bloecke.size(); ++idx) {
        if (bloecke[idx].art == BlockArt::Markierung) continue;
        const float t = strahlTrifftQuader(a, dir, lagen[idx]);
        if (t >= 0.0f && t <= l) return false;
    }
    return true;
}

// Erzeugt deterministische Off-Mesh-Kletterlinks (auf Container/Podeste/Rampen und über hüfthohe Sperren).
void erzeugeKletterLinks(const std::vector<Block>& bloecke, const rcCompactHeightfield& chf, const NavMasse& masse,
                         std::vector<KletterLink>& links) {
    links.clear();
    if (!masse.kletternAktiv) return;
    std::vector<Mat4> lagen;
    lagen.reserve(bloecke.size());
    for (const Block& b : bloecke) lagen.push_back(b.lage());

    auto doppelt = [&](Vec3 a, Vec3 b) {
        for (const KletterLink& e : links) {
            const bool gleich = (laenge(e.a - a) < 1.15f && laenge(e.b - b) < 1.15f) ||
                                (laenge(e.a - b) < 1.15f && laenge(e.b - a) < 1.15f);
            if (gleich) return true;
        }
        return false;
    };

    const Vec3 normalen[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
    constexpr float RASTER = 2.0f;
    constexpr float ECK_ABSTAND = 0.55f;
    constexpr float AUSSEN_ABSTAND = 0.55f;
    constexpr float INNEN_ABSTAND = 0.55f;

    for (const Block& block : bloecke) {
        if (block.art == BlockArt::Boden || block.art == BlockArt::Gelaender || block.art == BlockArt::Markierung ||
            block.art == BlockArt::Rampe) {
            continue;
        }
        if (std::fabs(block.kippen) > 1.0e-3f) continue;
        if (block.groesse.y < masse.kletterMinHoehe) continue;

        const Mat4 lage = block.ortUndDrehung();
        const float unten = block.mitte.y - 0.5f * block.groesse.y;
        const float oben = block.mitte.y + 0.5f * block.groesse.y;

        for (int ni = 0; ni < 4; ++ni) {
            const Vec3 nl = normalen[ni];
            const float halbNormal = nl.x != 0.0f ? 0.5f * block.groesse.x : 0.5f * block.groesse.z;
            const float halbLaenge = nl.x != 0.0f ? 0.5f * block.groesse.z : 0.5f * block.groesse.x;
            if (halbLaenge < 0.35f) continue;
            const Vec3 entlangLokal = nl.x != 0.0f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
            const Vec3 aussen = normiert(transformiereRichtung(lage, nl));

            const float spannweite = std::max(0.0f, 2.0f * halbLaenge - 2.0f * ECK_ABSTAND);
            const int anzahl = spannweite > 0.1f ? std::max(1, static_cast<int>(std::floor(spannweite / RASTER)) + 1) : 1;

            for (int k = 0; k < anzahl; ++k) {
                const float t = anzahl == 1 ? 0.0f
                                            : -0.5f * spannweite + spannweite * static_cast<float>(k) /
                                                                       static_cast<float>(anzahl - 1);
                const Vec3 flaechenPunkt = transformierePunkt(lage, nl * halbNormal + entlangLokal * t);

                // --- Typ A: Auf Oberseite des Blocks klettern (Container, Podest, Rampe, Mulde, Generator, Kiosk) ---
                if (halbNormal >= 0.50f) {
                    const Vec3 wunschUnten{flaechenPunkt.x + aussen.x * AUSSEN_ABSTAND, unten,
                                           flaechenPunkt.z + aussen.z * AUSSEN_ABSTAND};
                    const Vec3 wunschOben{flaechenPunkt.x - aussen.x * INNEN_ABSTAND, oben,
                                          flaechenPunkt.z - aussen.z * INNEN_ABSTAND};
                    Vec3 pUnten{}, pOben{};
                    if (findeLaufHoehe(chf, wunschOben, oben - 0.30f, oben + 0.30f, oben, &pOben) &&
                        findeLaufHoehe(chf, wunschUnten, pOben.y - masse.kletterMaxHoehe,
                                       pOben.y - masse.kletterMinHoehe, unten, &pUnten)) {
                        const float dy = pOben.y - pUnten.y;
                        const float flach = std::hypot(pOben.x - pUnten.x, pOben.z - pUnten.z);
                        if (dy >= masse.kletterMinHoehe && dy <= masse.kletterMaxHoehe && flach <= 1.8f) {
                            // Kopffreiheit beim Hochziehen und Überklettern der Kante prüfen (auch gegen Geländer!).
                            const bool hochFrei = streckeFreiVonBloecken(
                                {pUnten.x, pUnten.y + 0.35f, pUnten.z}, {pUnten.x, pOben.y + 1.60f, pUnten.z},
                                bloecke, lagen);
                            const bool ueberKanteTief = streckeFreiVonBloecken(
                                {pUnten.x, pOben.y + 0.35f, pUnten.z}, {pOben.x, pOben.y + 0.35f, pOben.z},
                                bloecke, lagen);
                            const bool ueberKanteHoch = streckeFreiVonBloecken(
                                {pUnten.x, pOben.y + 1.55f, pUnten.z}, {pOben.x, pOben.y + 1.55f, pOben.z},
                                bloecke, lagen);
                            if (hochFrei && ueberKanteTief && ueberKanteHoch && !doppelt(pUnten, pOben)) {
                                const Vec3 wandPunkt{flaechenPunkt.x + aussen.x * 0.30f, pUnten.y,
                                                     flaechenPunkt.z + aussen.z * 0.30f};
                                links.push_back({pUnten, pOben, wandPunkt, pOben.y, false});
                            }
                        }
                    }
                }

                // --- Typ B: Hüfthohes Hindernis (Betonsperre, niedrige Kiste/Mauer) in einem Zug übersteigen ---
                if ((ni == 0 || ni == 2) && block.groesse.y >= masse.kletterMinHoehe && block.groesse.y <= 1.35f &&
                    2.0f * halbNormal >= 0.15f && 2.0f * halbNormal <= 1.50f) {
                    const Vec3 gegenPunkt = transformierePunkt(lage, nl * (-halbNormal) + entlangLokal * t);
                    const Vec3 wunschA{flaechenPunkt.x + aussen.x * AUSSEN_ABSTAND, unten,
                                       flaechenPunkt.z + aussen.z * AUSSEN_ABSTAND};
                    const Vec3 wunschB{gegenPunkt.x - aussen.x * AUSSEN_ABSTAND, unten,
                                       gegenPunkt.z - aussen.z * AUSSEN_ABSTAND};
                    Vec3 pA{}, pB{};
                    if (findeLaufHoehe(chf, wunschA, oben - 1.45f, oben - 0.40f, unten, &pA) &&
                        findeLaufHoehe(chf, wunschB, oben - 1.45f, oben - 0.40f, unten, &pB)) {
                        const float maxDy = oben - std::min(pA.y, pB.y);
                        const float minDy = oben - std::max(pA.y, pB.y);
                        const float flach = std::hypot(pB.x - pA.x, pB.z - pA.z);
                        if (maxDy >= masse.kletterMinHoehe && maxDy <= 1.45f && minDy >= 0.40f && flach <= 2.85f) {
                            const bool freiA = streckeFreiVonBloecken(
                                {pA.x, pA.y + 0.35f, pA.z}, {pA.x, oben + 1.60f, pA.z}, bloecke, lagen);
                            const bool freiB = streckeFreiVonBloecken(
                                {pB.x, pB.y + 0.35f, pB.z}, {pB.x, oben + 1.60f, pB.z}, bloecke, lagen);
                            const bool freiUeberTief = streckeFreiVonBloecken(
                                {pA.x, oben + 0.25f, pA.z}, {pB.x, oben + 0.25f, pB.z}, bloecke, lagen);
                            const bool freiUeberHoch = streckeFreiVonBloecken(
                                {pA.x, oben + 1.55f, pA.z}, {pB.x, oben + 1.55f, pB.z}, bloecke, lagen);
                            if (freiA && freiB && freiUeberTief && freiUeberHoch && !doppelt(pA, pB)) {
                                links.push_back({pA, pB, mische(pA, pB, 0.5f), oben, true});
                            }
                        }
                    }
                }
            }
        }
    }
}

} // namespace

struct Navigation::Innen {
    std::unique_ptr<dtNavMesh, NavMeshLoeschen> netz;
    std::unique_ptr<dtNavMeshQuery, QueryLoeschen> anfrage;
    std::unique_ptr<dtCrowd, CrowdLoeschen> menge;
    dtQueryFilter filter;
    dtQueryFilter filterDraussen;         // wie filter, aber ohne Flächenstücke in Gebäuden
    dtQueryFilter filterKlettern;         // wie filter, erlaubt aber zusätzlich FLAG_KLETTERN
    dtQueryFilter filterKletternDraussen; // draußen + FLAG_KLETTERN
    NavMasse masse;
    int flaechen = 0;
    std::vector<KletterLink> kletterLinks;
    static constexpr int MAX_HINDERNISSE = 10;
    int hindernisse[MAX_HINDERNISSE] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}; // Läufer, die Spieler darstellen
    bool aktiv[MAX_LAEUFER] = {};
    float stau[MAX_LAEUFER] = {}; // so lange kommt der Läufer trotz Ziel nicht voran (Sekunden)
    float stauOrt[MAX_LAEUFER][3] = {}; // Mitte des Kreises, den er dabei nicht verlassen hat
    float planZiel[MAX_LAEUFER][3] = {}; // Ziel bei der letzten vollen Wegsuche
    KletterZustand klettern[MAX_LAEUFER] = {};
    int naechsteSeite = 0;        // wechselt ab, wenn beide Seiten gleich oft gemieden werden

    bool istHindernis(int nummer) const {
        for (int h : hindernisse) {
            if (h == nummer) return true;
        }
        return false;
    }

    // Ist die Lauffläche an dieser Stelle schmal (Wände auf zwei gegenüberliegenden Seiten)?
    bool engBei(dtPolyRef ref, const float* ort) const {
        if (!anfrage || ref == 0) return false;
        float abstand = 0.0f, wandOrt[3] = {ort[0], ort[1], ort[2]}, normale[3] = {0.0f, 0.0f, 0.0f};
        if (dtStatusFailed(anfrage->findDistanceToWall(ref, ort, ENG_BREITE, &filter, &abstand, wandOrt, normale))) {
            return false;
        }
        if (abstand >= ENG_BREITE - 0.01f) return false; // weit und breit keine Wand
        if (abstand < 0.01f) return true;                // steht direkt an der Kante: sicherheitshalber eng
        // Von der nächsten Wand weg schauen: Kommt gleich wieder eine Wand, ist es ein schmaler Durchgang.
        const float weite = ENG_BREITE - abstand;
        const float ende[3] = {ort[0] + normale[0] * weite, ort[1], ort[2] + normale[2] * weite};
        float t = 0.0f, n[3];
        dtPolyRef polys[16];
        int anzahl = 0;
        if (dtStatusFailed(anfrage->raycast(ref, ort, ende, &filter, &t, n, polys, &anzahl, 16))) return false;
        return t < 1.0f;
    }

    dtPolyRef findeMitFilter(Vec3 ort, float weite, float* punkt, const dtQueryFilter* f) const {
        if (!anfrage || !f) return 0;
        const float halb[3] = {weite, SUCH_HOEHE, weite};
        float mitte[3];
        alsFeld(ort, mitte);
        dtPolyRef ref = 0;
        if (dtStatusFailed(anfrage->findNearestPoly(mitte, halb, f, &ref, punkt)) || ref == 0) return 0;
        return ref;
    }

    dtPolyRef finde(Vec3 ort, float weite, float* punkt, bool draussen = false, bool mitKlettern = false) const {
        const dtQueryFilter* f = mitKlettern ? (draussen ? &filterKletternDraussen : &filterKlettern)
                                             : (draussen ? &filterDraussen : &filter);
        return findeMitFilter(ort, weite, punkt, f);
    }

    // Beginnt für Läufer `n` einen flüssigen Klettervorgang über die Off-Mesh-Verbindung `offMeshRef`.
    bool starteKlettern(int n, dtCrowdAgent* a, dtPolyRef offMeshRef) {
        dtPolyRef refs[2] = {};
        float startPos[3] = {}, endPos[3] = {};
        if (!a->corridor.moveOverOffmeshConnection(offMeshRef, refs, startPos, endPos, anfrage.get())) return false;
        KletterZustand& kl = klettern[n];
        kl.aktiv = true;
        kl.von = alsVec(a->npos);
        kl.nach = alsVec(endPos);
        // Wichtig: moveOverOffmeshConnection liefert in refs[1] das Off-Mesh-Poly selbst und schiebt
        // m_path[0] (getFirstPoly) auf das echte Ziel-Flächenstück am Ende der Verbindung!
        const dtPolyRef zielPoly = a->corridor.getFirstPoly();
        kl.endRef = (zielPoly != 0 && netz->getOffMeshConnectionByRef(zielPoly) == nullptr) ? zielPoly : 0;
        kl.hatteZiel = a->targetState == DT_CROWDAGENT_TARGET_VALID ||
                       a->targetState == DT_CROWDAGENT_TARGET_REQUESTING ||
                       a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_QUEUE ||
                       a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_PATH;
        if (kl.hatteZiel) kl.ziel = alsVec(a->targetPos);
        kl.zeit = 0.0f;
        kl.uebersteigen = false;
        kl.kantenHoehe = std::max(kl.von.y, kl.nach.y);
        kl.wand = mische(kl.von, kl.nach, 0.45f);
        if (const dtOffMeshConnection* con = netz->getOffMeshConnectionByRef(offMeshRef)) {
            if (con->userId < kletterLinks.size()) {
                const KletterLink& link = kletterLinks[con->userId];
                kl.uebersteigen = link.uebersteigen;
                kl.kantenHoehe = link.kantenHoehe;
                kl.wand = link.wand;
            }
        }
        const float dy = kl.nach.y - kl.von.y;
        kl.hoch = kl.uebersteigen || dy > 0.15f;
        const float flach = std::hypot(kl.nach.x - kl.von.x, kl.nach.z - kl.von.z);
        if (kl.uebersteigen) {
            const float hub = std::max(kl.kantenHoehe - std::min(kl.von.y, kl.nach.y), 0.5f);
            kl.dauer = std::clamp(0.42f + 0.18f * hub + 0.10f * flach, 0.50f, 0.95f);
        } else if (kl.hoch) {
            kl.dauer = std::clamp(0.32f + 0.28f * dy + 0.08f * flach, 0.50f, 1.35f);
        } else {
            kl.dauer = std::clamp(0.28f + 0.11f * std::fabs(dy) + 0.08f * flach, 0.35f, 0.72f);
        }
        const float dxWand = kl.nach.x - kl.wand.x;
        const float dzWand = kl.nach.z - kl.wand.z;
        if (!kl.uebersteigen && kl.hoch && std::hypot(dxWand, dzWand) > 0.05f) {
            kl.richtung = std::atan2(dxWand, dzWand);
        } else if (flach > 1.0e-3f) {
            kl.richtung = std::atan2(kl.nach.x - kl.von.x, kl.nach.z - kl.von.z);
        }
        // Crowd-Agent während des Kletterns ruhen lassen (keine Detour-Standard-Teleport-Animation).
        a->state = DT_CROWDAGENT_STATE_INVALID;
        a->ncorners = 0;
        a->nneis = 0;
        dtVset(a->vel, 0.0f, 0.0f, 0.0f);
        dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
        dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
        stau[n] = 0.0f;
        return true;
    }

    // Rechnet Position und Tempo während des Kletterns (eng an der Wand hoch, dann über die Kante – kein Schweben/Clipping).
    Vec3 berechneKletterOrt(const KletterZustand& kl, float t) const {
        t = std::clamp(t, 0.0f, 1.0f);
        if (kl.uebersteigen) {
            const Vec3 mitte = mische(kl.von, kl.nach, 0.5f);
            const float gipfelY = kl.kantenHoehe + 0.05f;
            if (t < 0.5f) {
                const float u = t / 0.5f;
                const float hoch = sanft(u / 0.85f);
                const float weit = sanft(u);
                return {mische(kl.von.x, mitte.x, weit), mische(kl.von.y, gipfelY, hoch), mische(kl.von.z, mitte.z, weit)};
            }
            const float u = (t - 0.5f) / 0.5f;
            const float weit = sanft(u);
            const float runter = sanft(std::max(0.0f, (u - 0.15f) / 0.85f));
            return {mische(mitte.x, kl.nach.x, weit), mische(gipfelY, kl.nach.y, runter), mische(mitte.z, kl.nach.z, weit)};
        }
        if (kl.hoch) {
            // Phase 1 (0..0.24): direkt an die Wand herantreten; Phase 2 (0.10..0.76): eng an der Wand hochziehen;
            // Phase 3 (0.72..1.00): sauber über die Oberkante aufs Containerdach schwingen.
            const float anWand = sanft(t / 0.24f);
            const float ueberKante = sanft((t - 0.72f) / 0.28f);
            const float x = mische(mische(kl.von.x, kl.wand.x, anWand), kl.nach.x, ueberKante);
            const float z = mische(mische(kl.von.z, kl.wand.z, anWand), kl.nach.z, ueberKante);
            const float hochWand = sanft((t - 0.08f) / 0.70f);
            const float hochEnde = sanft((t - 0.72f) / 0.28f);
            const float yWand = std::max(kl.von.y, kl.nach.y - 0.18f);
            const float y = mische(mische(kl.von.y, yWand, hochWand), kl.nach.y, hochEnde);
            return {x, y, z};
        }
        // Herunterklettern / Abspringen: erst über die Kante (0..0.38), dann eng an der Wand nach unten (0.30..1.0).
        const float anKante = sanft(t / 0.38f);
        const float ab = sanft((t - 0.38f) / 0.62f);
        const float runter = sanft((t - 0.30f) / 0.70f);
        return {mische(mische(kl.von.x, kl.wand.x, anKante), kl.nach.x, ab),
                mische(kl.von.y, kl.nach.y, runter),
                mische(mische(kl.von.z, kl.wand.z, anKante), kl.nach.z, ab)};
    }
};

Navigation::Navigation() : innen_(std::make_unique<Innen>()) {
    innen_->filter.setIncludeFlags(FLAG_BEGEHBAR);
    innen_->filter.setExcludeFlags(FLAG_KLETTERN);
    innen_->filterDraussen.setIncludeFlags(FLAG_BEGEHBAR);
    innen_->filterDraussen.setExcludeFlags(FLAG_GEBAEUDE | FLAG_KLETTERN);
    innen_->filterKlettern.setIncludeFlags(FLAG_BEGEHBAR | FLAG_KLETTERN);
    innen_->filterKlettern.setExcludeFlags(0);
    innen_->filterKlettern.setAreaCost(FLAECHE_KLETTERN, KOSTEN_KLETTERN);
    innen_->filterKlettern.setAreaCost(FLAECHE_UEBERSTEIGEN, KOSTEN_UEBERSTEIGEN);
    innen_->filterKletternDraussen.setIncludeFlags(FLAG_BEGEHBAR | FLAG_KLETTERN);
    innen_->filterKletternDraussen.setExcludeFlags(FLAG_GEBAEUDE);
    innen_->filterKletternDraussen.setAreaCost(FLAECHE_KLETTERN, KOSTEN_KLETTERN);
    innen_->filterKletternDraussen.setAreaCost(FLAECHE_UEBERSTEIGEN, KOSTEN_UEBERSTEIGEN);
}

Navigation::~Navigation() = default;

bool Navigation::bereit() const {
    return innen_->netz != nullptr;
}

int Navigation::flaechen() const {
    return innen_->flaechen;
}

int Navigation::kletterLinks() const {
    return static_cast<int>(innen_->kletterLinks.size());
}

bool Navigation::baue(const std::vector<Block>& bloecke, const NavMasse& masse, std::string* fehler,
                      const std::vector<Aufgang>& aufgaenge, const std::vector<Gebaeude>& gebaeude) {
    Innen& i = *innen_;
    i.menge.reset();
    i.anfrage.reset();
    i.netz.reset();
    i.flaechen = 0;
    i.kletterLinks.clear();
    for (int& h : i.hindernisse) h = -1;
    std::fill(std::begin(i.aktiv), std::end(i.aktiv), false);
    std::fill(std::begin(i.stau), std::end(i.stau), 0.0f);
    for (KletterZustand& kl : i.klettern) kl = KletterZustand{};
    i.naechsteSeite = 0;
    i.masse = masse;
    auto scheitern = [&](const char* text) {
        if (fehler) *fehler = text;
        i.menge.reset();
        i.anfrage.reset();
        i.netz.reset();
        return false;
    };

    // --- Dreiecke aus allen Quadern (jede Fläche zeigt nach außen) ---------------
    std::vector<float> punkte;
    std::vector<int> dreiecke;
    punkte.reserve(bloecke.size() * 24);
    dreiecke.reserve(bloecke.size() * 36);
    // Ecken des Einheitswürfels und seine sechs Seiten (je vier Ecken).
    const Vec3 ecken[8] = {{-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f},
                           {-0.5f, -0.5f, 0.5f},  {0.5f, -0.5f, 0.5f},  {0.5f, 0.5f, 0.5f},  {-0.5f, 0.5f, 0.5f}};
    const int seiten[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}};
    for (const Block& block : bloecke) {
        const Mat4 lage = block.lage();
        const Vec3 mitte = transformierePunkt(lage, {0.0f, 0.0f, 0.0f});
        const int basis = static_cast<int>(punkte.size() / 3);
        Vec3 welt[8];
        for (int e = 0; e < 8; ++e) {
            welt[e] = transformierePunkt(lage, ecken[e]);
            punkte.push_back(welt[e].x);
            punkte.push_back(welt[e].y);
            punkte.push_back(welt[e].z);
        }
        for (const auto& seite : seiten) {
            const Vec3 a = welt[seite[0]], b = welt[seite[1]], c = welt[seite[2]], d = welt[seite[3]];
            const Vec3 aussen = (a + b + c + d) * 0.25f - mitte;
            // Recast sieht eine Fläche als begehbar an, wenn (b-a) x (c-a) nach oben zeigt.
            const bool umdrehen = skalar(kreuz(b - a, c - a), aussen) < 0.0f;
            const int q[4] = {seite[0], seite[1], seite[2], seite[3]};
            const int t[2][3] = {{q[0], q[1], q[2]}, {q[0], q[2], q[3]}};
            for (const auto& tri : t) {
                dreiecke.push_back(basis + tri[0]);
                dreiecke.push_back(basis + (umdrehen ? tri[2] : tri[1]));
                dreiecke.push_back(basis + (umdrehen ? tri[1] : tri[2]));
            }
        }
    }
    const int punktAnzahl = static_cast<int>(punkte.size() / 3);
    const int dreieckAnzahl = static_cast<int>(dreiecke.size() / 3);
    if (dreieckAnzahl == 0) return scheitern("Die Map hat keine Quader.");

    // --- Recast: Lauffläche berechnen -------------------------------------------
    rcConfig cfg{};
    cfg.cs = masse.radius >= 1.2f ? 0.25f : 0.2f; // Zellgröße waagerecht
    cfg.ch = masse.radius >= 1.2f ? 0.2f : 0.1f;  // Zellgröße senkrecht
    cfg.walkableSlopeAngle = masse.neigungGrad;
    cfg.walkableHeight = static_cast<int>(std::ceil(masse.hoehe / cfg.ch));
    cfg.walkableClimb = static_cast<int>(std::floor(masse.stufe / cfg.ch));
    cfg.walkableRadius = static_cast<int>(std::ceil(masse.radius / cfg.cs));
    cfg.maxEdgeLen = static_cast<int>(12.0f / cfg.cs);
    cfg.maxSimplificationError = 1.3f;
    cfg.minRegionArea = 6 * 6;
    cfg.mergeRegionArea = 20 * 20;
    cfg.maxVertsPerPoly = 6;
    cfg.detailSampleDist = 6.0f * cfg.cs;
    cfg.detailSampleMaxError = 1.0f * cfg.ch;
    rcCalcBounds(punkte.data(), punktAnzahl, cfg.bmin, cfg.bmax);
    rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);

    StillerKontext ktx;
    rcHeightfield* feld = rcAllocHeightfield();
    rcCompactHeightfield* kompakt = rcAllocCompactHeightfield();
    rcContourSet* umrisse = rcAllocContourSet();
    rcPolyMesh* flaechen = rcAllocPolyMesh();
    rcPolyMeshDetail* feinheit = rcAllocPolyMeshDetail();
    auto aufraeumen = [&]() {
        rcFreeHeightField(feld);
        rcFreeCompactHeightfield(kompakt);
        rcFreeContourSet(umrisse);
        rcFreePolyMesh(flaechen);
        rcFreePolyMeshDetail(feinheit);
    };
    std::vector<unsigned char> bereiche(static_cast<std::size_t>(dreieckAnzahl), 0);
    bool ok = feld && kompakt && umrisse && flaechen && feinheit &&
              rcCreateHeightfield(&ktx, *feld, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch);
    if (ok) {
        rcMarkWalkableTriangles(&ktx, cfg.walkableSlopeAngle, punkte.data(), punktAnzahl, dreiecke.data(),
                                dreieckAnzahl, bereiche.data());
        ok = rcRasterizeTriangles(&ktx, punkte.data(), punktAnzahl, dreiecke.data(), bereiche.data(), dreieckAnzahl,
                                  *feld, cfg.walkableClimb);
    }
    if (ok) {
        rcFilterLowHangingWalkableObstacles(&ktx, cfg.walkableClimb, *feld);
        rcFilterLedgeSpans(&ktx, cfg.walkableHeight, cfg.walkableClimb, *feld);
        rcFilterWalkableLowHeightSpans(&ktx, cfg.walkableHeight, *feld);
        ok = rcBuildCompactHeightfield(&ktx, cfg.walkableHeight, cfg.walkableClimb, *feld, *kompakt) &&
             rcErodeWalkableArea(&ktx, cfg.walkableRadius, *kompakt);
        if (ok) {
            // Treppen mit einer zweiten Treppe als Ausweich-Weg bekommen eine eigene Flächen-Art (Seite 1 oder 2).
            for (const Aufgang& a : aufgaenge) {
                float von[3], bis[3];
                alsFeld(a.von, von);
                alsFeld(a.bis, bis);
                rcMarkBoxArea(&ktx, von, bis, a.seite == 2 ? FLAECHE_SEITE_2 : FLAECHE_SEITE_1, *kompakt);
            }
        }
        ok = ok && rcBuildDistanceField(&ktx, *kompakt) &&
             rcBuildRegions(&ktx, *kompakt, 0, cfg.minRegionArea, cfg.mergeRegionArea) &&
             rcBuildContours(&ktx, *kompakt, cfg.maxSimplificationError, cfg.maxEdgeLen, *umrisse) &&
             rcBuildPolyMesh(&ktx, *umrisse, cfg.maxVertsPerPoly, *flaechen) &&
             rcBuildPolyMeshDetail(&ktx, *flaechen, *kompakt, cfg.detailSampleDist, cfg.detailSampleMaxError,
                                   *feinheit);
    }
    if (!ok || flaechen->npolys == 0) {
        aufraeumen();
        return scheitern("Aus der Map ließ sich keine Lauffläche berechnen.");
    }
    for (int p = 0; p < flaechen->npolys; ++p) {
        flaechen->flags[p] = flaechen->areas[p] != RC_NULL_AREA ? FLAG_BEGEHBAR : 0;
        if (flaechen->flags[p] == 0 || gebaeude.empty()) continue;
        // Liegt die Mitte des Flächenstücks im Grundriss eines Gebäudes? Dann ist es für den Sniper gesperrt.
        // (Nur eine Markierung: Die Lauffläche selbst und die Wege aller anderen bleiben, wie sie sind.)
        const unsigned short* polyEcken = &flaechen->polys[static_cast<std::size_t>(p) * flaechen->nvp * 2];
        Vec3 mitte{};
        int anzahl = 0;
        for (int e = 0; e < flaechen->nvp && polyEcken[e] != RC_MESH_NULL_IDX; ++e) {
            const unsigned short* v = &flaechen->verts[static_cast<std::size_t>(polyEcken[e]) * 3];
            mitte.x += flaechen->bmin[0] + static_cast<float>(v[0]) * flaechen->cs;
            mitte.z += flaechen->bmin[2] + static_cast<float>(v[2]) * flaechen->cs;
            ++anzahl;
        }
        if (anzahl == 0) continue;
        mitte.x /= static_cast<float>(anzahl);
        mitte.z /= static_cast<float>(anzahl);
        const float gebRand = masse.radius >= 1.0f ? masse.radius * 0.5f : 0.0f;
        for (const Gebaeude& geb : gebaeude) {
            if (mitte.x >= geb.x0 - gebRand && mitte.x <= geb.x1 + gebRand && mitte.z >= geb.z0 - gebRand &&
                mitte.z <= geb.z1 + gebRand) {
                flaechen->flags[p] = FLAG_BEGEHBAR | FLAG_GEBAEUDE;
            }
        }
    }

    // --- Off-Mesh-Kletterlinks aus Quadern + kompaktem Höhenfeld erzeugen --------
    erzeugeKletterLinks(bloecke, *kompakt, masse, i.kletterLinks);
    std::vector<float> offVerts;
    std::vector<float> offRad;
    std::vector<unsigned short> offFlags;
    std::vector<unsigned char> offAreas;
    std::vector<unsigned char> offDir;
    std::vector<unsigned int> offUserId;
    offVerts.reserve(i.kletterLinks.size() * 6);
    offRad.reserve(i.kletterLinks.size());
    offFlags.reserve(i.kletterLinks.size());
    offAreas.reserve(i.kletterLinks.size());
    offDir.reserve(i.kletterLinks.size());
    offUserId.reserve(i.kletterLinks.size());
    for (std::size_t idx = 0; idx < i.kletterLinks.size(); ++idx) {
        const KletterLink& link = i.kletterLinks[idx];
        offVerts.push_back(link.a.x);
        offVerts.push_back(link.a.y);
        offVerts.push_back(link.a.z);
        offVerts.push_back(link.b.x);
        offVerts.push_back(link.b.y);
        offVerts.push_back(link.b.z);
        offRad.push_back(0.60f);
        offFlags.push_back(FLAG_KLETTERN);
        offAreas.push_back(link.uebersteigen ? FLAECHE_UEBERSTEIGEN : FLAECHE_KLETTERN);
        offDir.push_back(DT_OFFMESH_CON_BIDIR);
        offUserId.push_back(static_cast<unsigned int>(idx));
    }

    // --- Detour: Daten für die Wegsuche ------------------------------------------
    dtNavMeshCreateParams p{};
    p.verts = flaechen->verts;
    p.vertCount = flaechen->nverts;
    p.polys = flaechen->polys;
    p.polyAreas = flaechen->areas;
    p.polyFlags = flaechen->flags;
    p.polyCount = flaechen->npolys;
    p.nvp = flaechen->nvp;
    p.detailMeshes = feinheit->meshes;
    p.detailVerts = feinheit->verts;
    p.detailVertsCount = feinheit->nverts;
    p.detailTris = feinheit->tris;
    p.detailTriCount = feinheit->ntris;
    if (!i.kletterLinks.empty()) {
        p.offMeshConVerts = offVerts.data();
        p.offMeshConRad = offRad.data();
        p.offMeshConFlags = offFlags.data();
        p.offMeshConAreas = offAreas.data();
        p.offMeshConDir = offDir.data();
        p.offMeshConUserID = offUserId.data();
        p.offMeshConCount = static_cast<int>(i.kletterLinks.size());
    }
    p.walkableHeight = masse.hoehe;
    p.walkableRadius = masse.radius;
    p.walkableClimb = masse.stufe;
    rcVcopy(p.bmin, flaechen->bmin);
    rcVcopy(p.bmax, flaechen->bmax);
    p.cs = cfg.cs;
    p.ch = cfg.ch;
    p.buildBvTree = true;
    unsigned char* daten = nullptr;
    int datenGroesse = 0;
    ok = dtCreateNavMeshData(&p, &daten, &datenGroesse);
    i.flaechen = flaechen->npolys;
    aufraeumen();
    if (!ok) return scheitern("Die Daten für die Wegsuche ließen sich nicht anlegen.");

    i.netz.reset(dtAllocNavMesh());
    if (!i.netz || dtStatusFailed(i.netz->init(daten, datenGroesse, DT_TILE_FREE_DATA))) {
        if (!i.netz) dtFree(daten);
        return scheitern("Die Wegsuche ließ sich nicht starten.");
    }
    i.anfrage.reset(dtAllocNavMeshQuery());
    if (!i.anfrage || dtStatusFailed(i.anfrage->init(i.netz.get(), 4096))) {
        return scheitern("Die Wegsuche ließ sich nicht starten.");
    }
    i.menge.reset(dtAllocCrowd());
    const float maxAgentRadius = std::max(0.6f, masse.radius + 0.1f);
    if (!i.menge || !i.menge->init(MAX_LAEUFER, maxAgentRadius, i.netz.get())) {
        return scheitern("Die Läufer ließen sich nicht anlegen.");
    }
    // Ausweichen: mittlere Qualität (wie im Beispiel der Bibliothek).
    dtObstacleAvoidanceParams ausweichen;
    std::memcpy(&ausweichen, i.menge->getObstacleAvoidanceParams(0), sizeof(ausweichen));
    ausweichen.velBias = 0.5f;
    ausweichen.adaptiveDivs = 7;
    ausweichen.adaptiveRings = 2;
    ausweichen.adaptiveDepth = 3;
    i.menge->setObstacleAvoidanceParams(0, &ausweichen);
    // Sechs Sorten Läufer (jeweils paarweise für Treppen-Seite 1/2):
    //   0/1: normale Nicht-Kletterer (Gepanzerter, Juggernaut, Grenadier, Schildträger)
    //   2/3: draußen bleibende Nicht-Kletterer (Sniper)
    //   4/5: kletterfähige Gegner (Stürmer, Soldat, Infiltrator, Bomber)
    for (int sorte = 0; sorte < 6; ++sorte) {
        dtQueryFilter* f = i.menge->getEditableFilter(sorte);
        const bool kletterer = sorte >= 4;
        const bool draussen = sorte == 2 || sorte == 3;
        f->setIncludeFlags(kletterer ? (FLAG_BEGEHBAR | FLAG_KLETTERN) : FLAG_BEGEHBAR);
        f->setExcludeFlags((draussen ? FLAG_GEBAEUDE : 0) | (kletterer ? 0 : FLAG_KLETTERN));
        f->setAreaCost(sorte % 2 == 0 ? FLAECHE_SEITE_1 : FLAECHE_SEITE_2, KOSTEN_GEMIEDEN);
        if (kletterer) {
            f->setAreaCost(FLAECHE_KLETTERN, KOSTEN_KLETTERN);
            f->setAreaCost(FLAECHE_UEBERSTEIGEN, KOSTEN_UEBERSTEIGEN);
        }
    }
    return true;
}

int Navigation::entferneInseln(Vec3 saat) {
    Innen& i = *innen_;
    if (!i.netz) return 0;
    float punkt[3];
    const dtPolyRef start = i.finde(saat, 3.0f, punkt);
    if (start == 0) return 0;
    const dtNavMesh& netz = *i.netz;
    const dtMeshTile* kachel = netz.getTile(0);
    if (!kachel || !kachel->header) return 0;
    const dtPolyRef basis = netz.getPolyRefBase(kachel);
    const int anzahl = kachel->header->polyCount;

    // Durchgang 1: Nur zu Fuß erreichbare Flächenstücke (ohne Off-Mesh-Kletterlinks).
    std::vector<char> zuFuss(static_cast<std::size_t>(anzahl), 0);
    std::vector<dtPolyRef> offen{start};
    zuFuss[static_cast<std::size_t>(start - basis)] = 1;
    while (!offen.empty()) {
        const dtPolyRef ref = offen.back();
        offen.pop_back();
        const dtPoly& poly = kachel->polys[ref - basis];
        for (unsigned int k = poly.firstLink; k != DT_NULL_LINK; k = kachel->links[k].next) {
            const dtPolyRef nachbar = kachel->links[k].ref;
            if (nachbar == 0 || nachbar < basis || nachbar - basis >= static_cast<dtPolyRef>(anzahl)) continue;
            const dtPoly& np = kachel->polys[nachbar - basis];
            if (np.getType() == DT_POLYTYPE_OFFMESH_CONNECTION || (np.flags & FLAG_KLETTERN) != 0) continue;
            char& markiert = zuFuss[static_cast<std::size_t>(nachbar - basis)];
            if (markiert) continue;
            markiert = 1;
            offen.push_back(nachbar);
        }
    }

    // Durchgang 2: Ab allen zu-Fuß-Flächen auch über Kletter-Links fluten (Containerdächer, Mulden usw.).
    std::vector<char> mitKlettern = zuFuss;
    for (int p = 0; p < anzahl; ++p) {
        if (zuFuss[static_cast<std::size_t>(p)]) offen.push_back(basis | static_cast<dtPolyRef>(p));
    }
    while (!offen.empty()) {
        const dtPolyRef ref = offen.back();
        offen.pop_back();
        const dtPoly& poly = kachel->polys[ref - basis];
        for (unsigned int k = poly.firstLink; k != DT_NULL_LINK; k = kachel->links[k].next) {
            const dtPolyRef nachbar = kachel->links[k].ref;
            if (nachbar == 0 || nachbar < basis || nachbar - basis >= static_cast<dtPolyRef>(anzahl)) continue;
            char& markiert = mitKlettern[static_cast<std::size_t>(nachbar - basis)];
            if (markiert) continue;
            markiert = 1;
            offen.push_back(nachbar);
        }
    }

    int uebrig = 0;
    for (int p = 0; p < anzahl; ++p) {
        const dtPolyRef ref = basis | static_cast<dtPolyRef>(p);
        if (zuFuss[static_cast<std::size_t>(p)]) {
            ++uebrig;
        } else if (mitKlettern[static_cast<std::size_t>(p)]) {
            // Nur per Klettern erreichbar (Containerdach oder Off-Mesh-Kletterlink):
            // bleibt für Nicht-Kletterer gesperrt, für Kletterer voll nutzbar.
            const unsigned short geb = static_cast<unsigned short>(kachel->polys[p].flags & FLAG_GEBAEUDE);
            i.netz->setPolyFlags(ref, static_cast<unsigned short>(FLAG_KLETTERN | geb));
        } else {
            i.netz->setPolyFlags(ref, 0);
        }
    }
    i.flaechen = uebrig;
    return uebrig;
}

std::optional<Vec3> Navigation::naechsterPunkt(Vec3 ort, float weite, bool mitKlettern, bool meideGebaeude) const {
    float punkt[3];
    if (innen_->finde(ort, weite, punkt, meideGebaeude, mitKlettern) == 0) return std::nullopt;
    // Die Bibliothek sucht in einem Kasten, liefert aber den nächsten Punkt des
    // gefundenen Flächenstücks; der kann außerhalb liegen.
    if (std::hypot(punkt[0] - ort.x, punkt[2] - ort.z) > weite * 1.01f + 0.01f) return std::nullopt;
    return alsVec(punkt);
}

std::vector<Vec3> Navigation::weg(Vec3 von, Vec3 nach, bool meideGebaeude, bool mitKlettern) const {
    const Innen& i = *innen_;
    std::vector<Vec3> ergebnis;
    float start[3], ziel[3];
    const dtQueryFilter* filter = mitKlettern ? (meideGebaeude ? &i.filterKletternDraussen : &i.filterKlettern)
                                              : (meideGebaeude ? &i.filterDraussen : &i.filter);
    const dtPolyRef a = i.finde(von, 2.0f, start, meideGebaeude, mitKlettern);
    const dtPolyRef b = i.finde(nach, 2.0f, ziel, meideGebaeude, mitKlettern);
    if (a == 0 || b == 0) return ergebnis;
    dtPolyRef polys[MAX_WEG];
    int anzahl = 0;
    if (dtStatusFailed(i.anfrage->findPath(a, b, start, ziel, filter, polys, &anzahl, MAX_WEG)) || anzahl == 0) {
        return ergebnis;
    }
    // Endet der Weg nicht im Ziel-Flächenstück, ist das Ziel nicht erreichbar.
    if (polys[anzahl - 1] != b) return ergebnis;
    float ecken[MAX_WEG * 3];
    int eckenAnzahl = 0;
    if (dtStatusFailed(i.anfrage->findStraightPath(start, ziel, polys, anzahl, ecken, nullptr, nullptr, &eckenAnzahl,
                                                  MAX_WEG))) {
        return ergebnis;
    }
    for (int e = 0; e < eckenAnzahl; ++e) ergebnis.push_back(alsVec(&ecken[e * 3]));
    return ergebnis;
}

float Navigation::wegLaenge(Vec3 von, Vec3 nach) const {
    const std::vector<Vec3> w = weg(von, nach);
    if (w.empty()) return -1.0f;
    float summe = 0.0f;
    for (std::size_t e = 1; e < w.size(); ++e) summe += laenge(w[e] - w[e - 1]);
    return summe;
}

std::optional<Vec3> Navigation::zufallsPunkt(Vec3 mitte, float radius, Zufall& zufall) const {
    const Innen& i = *innen_;
    float start[3];
    const dtPolyRef ref = i.finde(mitte, 4.0f, start);
    if (ref == 0) return std::nullopt;
    aktuellerZufall = &zufall;
    dtPolyRef zielRef = 0;
    float punkt[3];
    const dtStatus status = i.anfrage->findRandomPointAroundCircle(ref, start, radius, &i.filter, zufallsZahl, &zielRef,
                                                                   punkt);
    aktuellerZufall = nullptr;
    if (dtStatusFailed(status) || zielRef == 0) return std::nullopt;
    return alsVec(punkt);
}

std::optional<Vec3> Navigation::zufallsPunktAufKarte(Zufall& zufall, bool meideGebaeude) const {
    const Innen& i = *innen_;
    if (!i.anfrage) return std::nullopt;
    const dtQueryFilter* f = meideGebaeude ? &i.filterDraussen : &i.filter;
    aktuellerZufall = &zufall;
    dtPolyRef zielRef = 0;
    float punkt[3];
    const dtStatus status = i.anfrage->findRandomPoint(f, zufallsZahl, &zielRef, punkt);
    aktuellerZufall = nullptr;
    if (dtStatusFailed(status) || zielRef == 0) return std::nullopt;
    return alsVec(punkt);
}

bool Navigation::geradeFrei(Vec3 a, Vec3 b) const {
    const Innen& i = *innen_;
    float start[3], ziel[3];
    const dtPolyRef ref = i.finde(a, 1.0f, start);
    if (ref == 0) return false;
    alsFeld(b, ziel);
    float t = 0.0f;
    float normale[3];
    dtPolyRef polys[64];
    int anzahl = 0;
    if (dtStatusFailed(i.anfrage->raycast(ref, start, ziel, &i.filter, &t, normale, polys, &anzahl, 64))) return false;
    return t >= 1.0f;
}

int Navigation::neuerLaeufer(Vec3 ort, float tempo, bool meideGebaeude, bool kannKlettern) {
    Innen& i = *innen_;
    if (!i.menge) return -1;
    const float suchWeite = std::max(3.0f, i.masse.radius + 2.0f);
    const bool erzwingeDraussen = meideGebaeude && i.masse.radius >= 1.0f;
    float punkt[3];
    const dtPolyRef startRef = i.finde(ort, suchWeite, punkt, erzwingeDraussen, kannKlettern);
    if (startRef == 0) alsFeld(ort, punkt);
    // Wer schon in einem Gebäude erscheint (von Hand hineingesetzt), darf sich dort bewegen und hinauslaufen.
    // Ausnahme: Groß-Läufer (VEX) bleiben immer draußen.
    unsigned short startFlags = 0;
    if (!erzwingeDraussen && startRef != 0 && dtStatusSucceed(i.netz->getPolyFlags(startRef, &startFlags)) &&
        (startFlags & FLAG_GEBAEUDE) != 0) {
        meideGebaeude = false;
    }
    dtCrowdAgentParams p{};
    p.radius = i.masse.radius + 0.05f;
    p.height = i.masse.hoehe;
    p.maxAcceleration = 14.0f;
    p.maxSpeed = tempo;
    p.collisionQueryRange = p.radius * 12.0f;
    p.pathOptimizationRange = p.radius * 30.0f;
    p.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO |
                    DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION;
    p.obstacleAvoidanceType = 0;
    // Welche Treppen-Seite dieser Läufer meidet: die, die gerade von weniger Läufern gemieden wird.
    // So ist immer etwa die Hälfte auf jeder Seite unterwegs, auch wenn Gegner ausfallen.
    int sorten[2] = {0, 0};
    for (int n = 0; n < MAX_LAEUFER; ++n) {
        if (i.aktiv[n] && !i.istHindernis(n)) ++sorten[i.menge->getAgent(n)->params.queryFilterType % 2 == 1 ? 1 : 0];
    }
    const int sorte = sorten[0] < sorten[1] ? 0 : (sorten[1] < sorten[0] ? 1 : i.naechsteSeite);
    if (sorten[0] == sorten[1]) i.naechsteSeite = 1 - i.naechsteSeite;
    const int basisFilter = (kannKlettern && !meideGebaeude) ? 4 : (meideGebaeude ? 2 : 0);
    p.queryFilterType = static_cast<unsigned char>(sorte + basisFilter);
    p.separationWeight = ABSTAND_HALTEN;
    const int nummer = i.menge->addAgent(punkt, &p);
    if (nummer >= 0 && nummer < MAX_LAEUFER) {
        i.aktiv[nummer] = true;
        i.stau[nummer] = 0.0f;
        i.klettern[nummer] = KletterZustand{};
        dtVcopy(i.stauOrt[nummer], punkt);
        dtVcopy(i.planZiel[nummer], punkt);
        if (startRef != 0) {
            // Sicherstellen, dass der Läufer auch auf FLAG_KLETTERN-Flächen (z. B. Containerdach) sauber startet.
            dtCrowdAgent* a = i.menge->getEditableAgent(nummer);
            if (a->state == DT_CROWDAGENT_STATE_INVALID) {
                dtVcopy(a->npos, punkt);
                a->corridor.reset(startRef, punkt);
                a->boundary.reset();
                a->state = DT_CROWDAGENT_STATE_WALKING;
            }
        }
    }
    return nummer;
}

void Navigation::entferneLaeufer(int nummer) {
    Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return;
    i.menge->removeAgent(nummer);
    i.aktiv[nummer] = false;
    i.klettern[nummer] = KletterZustand{};
}

bool Navigation::setzeZiel(int nummer, Vec3 ziel) {
    Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return false;
    // Während des Kletterns nur das Anschluss-Ziel aktualisieren, nicht mitten in der Luft abbrechen!
    if (i.klettern[nummer].aktiv) {
        i.klettern[nummer].ziel = ziel;
        i.klettern[nummer].hatteZiel = true;
        return true;
    }
    dtCrowdAgent* a = i.menge->getEditableAgent(nummer);
    const dtQueryFilter* agentFilter = i.menge->getFilter(a->params.queryFilterType);
    float punkt[3];
    const dtPolyRef ref = i.findeMitFilter(ziel, 3.0f, punkt, agentFilter);
    if (ref == 0) return false;
    // Die Gegner-KI setzt ihr Ziel sehr oft neu (Stürmer alle 0,4 s auf den Ort des Spielers). Jedes Mal den
    // ganzen Weg neu zu suchen, verstopft bei vielen Gegnern die Wegsuche: Bis der neue Weg fertig ist, läuft der
    // Läufer nur grob in Richtung Ziel (auch gegen Wände). Deshalb:
    const bool suchtOderHat = a->targetState == DT_CROWDAGENT_TARGET_VALID ||
                              a->targetState == DT_CROWDAGENT_TARGET_REQUESTING ||
                              a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_QUEUE ||
                              a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_PATH;
    // 1. Dasselbe Ziel wie bisher (der Spieler steht still): Der Weg bleibt, wie er ist.
    if (suchtOderHat && a->targetRef == ref && dtVdistSqr(a->targetPos, punkt) < 0.2f * 0.2f) return true;
    // 2. Das Ziel ist nur ein Stück gewandert (der Spieler läuft): das Ende des Wegs nachziehen. Ist das Ziel seit
    //    der letzten vollen Suche weit gewandert (gemessen am Abstand des Läufers), wird doch neu gesucht, damit
    //    der Weg nicht dem Spieler „hinterherläuft“, wo es eine Abkürzung gäbe.
    if (a->targetState == DT_CROWDAGENT_TARGET_VALID && !a->partial) {
        const float gewandert = dtVdist(i.planZiel[nummer], punkt);
        const float entfernt = dtVdist(a->npos, punkt);
        if (dtVdistSqr(a->targetPos, punkt) < 3.0f * 3.0f && gewandert < std::max(2.0f, 0.25f * entfernt)) {
            if (a->corridor.moveTargetPosition(punkt, i.anfrage.get(), agentFilter) && a->corridor.getLastPoly() == ref &&
                dtVdist2DSqr(a->corridor.getTarget(), punkt) < 0.1f * 0.1f) {
                a->targetRef = ref;
                dtVcopy(a->targetPos, punkt);
                return true;
            }
        }
    }
    // 3. Sonst: neuen Weg suchen.
    alsFeld(alsVec(punkt), i.planZiel[nummer]);
    return i.menge->requestMoveTarget(nummer, ref, punkt);
}

void Navigation::halteAn(int nummer) {
    Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return;
    if (i.klettern[nummer].aktiv) {
        i.klettern[nummer].hatteZiel = false;
        return;
    }
    i.menge->resetMoveTarget(nummer);
    const float null[3] = {0.0f, 0.0f, 0.0f};
    i.menge->requestMoveVelocity(nummer, null);
}

void Navigation::setzeTempo(int nummer, float tempo) {
    Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return;
    const dtCrowdAgent* a = i.menge->getAgent(nummer);
    if (!a || a->params.maxSpeed == tempo) return;
    dtCrowdAgentParams p = a->params;
    p.maxSpeed = tempo;
    i.menge->updateAgentParameters(nummer, &p);
}

void Navigation::versetze(int nummer, Vec3 ort) {
    Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return;
    i.klettern[nummer] = KletterZustand{};
    dtCrowdAgent* a = i.menge->getEditableAgent(nummer);
    const dtQueryFilter* agentFilter = i.menge->getFilter(a->params.queryFilterType);
    float punkt[3];
    const float suchWeite = std::max(3.0f, i.masse.radius + 2.0f);
    const dtPolyRef ref = i.findeMitFilter(ort, suchWeite, punkt, agentFilter);
    if (ref == 0) return;
    dtVcopy(a->npos, punkt);
    dtVset(a->vel, 0.0f, 0.0f, 0.0f);
    dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
    dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
    a->corridor.reset(ref, punkt);
    a->boundary.reset();
    a->topologyOptTime = 0.0f;
    a->state = DT_CROWDAGENT_STATE_WALKING;
    i.menge->resetMoveTarget(nummer);
}

void Navigation::setzeHindernis(Vec3 ort, Vec3 tempo, bool aktiv) {
    setzeHindernisAnPlatz(0, ort, tempo, aktiv);
}

void Navigation::setzeHindernisAnPlatz(int platz, Vec3 ort, Vec3 tempo, bool aktiv) {
    Innen& i = *innen_;
    if (!i.menge || platz < 0 || platz >= Innen::MAX_HINDERNISSE) return;
    int& hindernis = i.hindernisse[platz];
    float punkt[3];
    // Auch wenn der Spieler auf einem einzelnen Container steht, bleibt er als Hindernis sichtbar.
    const dtPolyRef ref = aktiv ? i.finde(ort, 0.6f, punkt, false, true) : 0;
    if (ref == 0) {
        if (hindernis >= 0) {
            i.menge->removeAgent(hindernis);
            i.aktiv[hindernis] = false;
            hindernis = -1;
        }
        return;
    }
    if (hindernis < 0) {
        dtCrowdAgentParams p{};
        p.radius = 0.45f;
        p.height = 1.8f;
        p.maxAcceleration = 100.0f;
        p.maxSpeed = 0.0f; // bewegt sich nicht selbst; der Kern stellt ihn jeden Takt hin
        p.collisionQueryRange = 2.0f;
        p.pathOptimizationRange = 1.0f;
        p.updateFlags = 0;
        p.separationWeight = 0.0f;
        hindernis = i.menge->addAgent(punkt, &p);
        if (hindernis < 0) return;
        i.aktiv[hindernis] = true;
    }
    dtCrowdAgent* a = i.menge->getEditableAgent(hindernis);
    dtVcopy(a->npos, punkt);
    a->corridor.reset(ref, punkt);
    // Das Tempo des Spielers lässt die Gegner rechtzeitig ausweichen.
    a->vel[0] = tempo.x;
    a->vel[1] = 0.0f;
    a->vel[2] = tempo.z;
    dtVcopy(a->nvel, a->vel);
    dtVcopy(a->dvel, a->vel);
}

void Navigation::schritt(float dt) {
    Innen& i = *innen_;
    if (!i.menge) return;

    // 1. Off-Mesh-Kletterlinks abfangen, BEVOR dtCrowd::update sie mit seiner zu schnellen Linear-Animation startet.
    for (int n = 0; n < MAX_LAEUFER; ++n) {
        if (!i.aktiv[n] || i.istHindernis(n) || i.klettern[n].aktiv) continue;
        dtCrowdAgent* a = i.menge->getEditableAgent(n);
        if (a->state != DT_CROWDAGENT_STATE_WALKING) continue;
        if (a->targetState == DT_CROWDAGENT_TARGET_NONE || a->targetState == DT_CROWDAGENT_TARGET_VELOCITY) continue;
        const float trigger = a->params.radius * 2.65f; // größer als Detours 2.25f -> wir übernehmen immer zuerst
        dtPolyRef offMeshRef = 0;
        if (a->ncorners > 0 && (a->cornerFlags[a->ncorners - 1] & DT_STRAIGHTPATH_OFFMESH_CONNECTION) != 0) {
            const float* ecke = &a->cornerVerts[(a->ncorners - 1) * 3];
            if (dtVdist2DSqr(a->npos, ecke) <= trigger * trigger) {
                offMeshRef = a->cornerPolys[a->ncorners - 1];
            }
        } else if (a->corridor.getPathCount() >= 2) {
            const dtPolyRef naechstes = a->corridor.getPath()[1];
            if (const dtOffMeshConnection* con = i.netz->getOffMeshConnectionByRef(naechstes)) {
                const float d0 = dtVdist2DSqr(a->npos, &con->pos[0]);
                const float d1 = dtVdist2DSqr(a->npos, &con->pos[3]);
                if (std::min(d0, d1) <= trigger * trigger) offMeshRef = naechstes;
            }
        }
        if (offMeshRef != 0) i.starteKlettern(n, a, offMeshRef);
    }

    // Die Hindernisse (die Spieler) sollen nicht vom Rechnen der Bibliothek verschoben werden.
    float hindernisOrt[Innen::MAX_HINDERNISSE][3] = {};
    bool hatHindernis[Innen::MAX_HINDERNISSE] = {};
    for (int p = 0; p < Innen::MAX_HINDERNISSE; ++p) {
        if (i.hindernisse[p] >= 0) {
            hatHindernis[p] = true;
            dtVcopy(hindernisOrt[p], i.menge->getAgent(i.hindernisse[p])->npos);
        }
    }
    i.menge->update(dt, nullptr);
    for (int p = 0; p < Innen::MAX_HINDERNISSE; ++p) {
        if (hatHindernis[p]) {
            dtCrowdAgent* a = i.menge->getEditableAgent(i.hindernisse[p]);
            dtVcopy(a->npos, hindernisOrt[p]);
        }
    }

    // 2. Laufende Klettervorgänge deterministisch und flüssig weiterrechnen.
    for (int n = 0; n < MAX_LAEUFER; ++n) {
        if (!i.aktiv[n] || !i.klettern[n].aktiv) continue;
        KletterZustand& kl = i.klettern[n];
        dtCrowdAgent* a = i.menge->getEditableAgent(n);
        const Vec3 vorher = alsVec(a->npos);
        kl.zeit += dt;
        const float t = kl.dauer > 1.0e-4f ? std::min(kl.zeit / kl.dauer, 1.0f) : 1.0f;
        const Vec3 neu = i.berechneKletterOrt(kl, t);
        alsFeld(neu, a->npos);
        if (dt > 1.0e-6f) {
            const Vec3 v = (neu - vorher) * (1.0f / dt);
            alsFeld(v, a->vel);
        } else {
            dtVset(a->vel, 0.0f, 0.0f, 0.0f);
        }
        dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
        dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
        i.stau[n] = 0.0f;
        dtVcopy(i.stauOrt[n], a->npos);
        if (t >= 1.0f) {
            const bool hatteZiel = kl.hatteZiel;
            const Vec3 ziel = kl.ziel;
            const dtPolyRef endRef = kl.endRef;
            const Vec3 zielOrt = kl.nach;
            kl = KletterZustand{};
            float punkt[3];
            alsFeld(zielOrt, punkt);
            dtPolyRef ref = endRef;
            const dtQueryFilter* agentFilter = i.menge->getFilter(a->params.queryFilterType);
            if (ref == 0 || !i.anfrage->isValidPolyRef(ref, agentFilter)) {
                ref = i.findeMitFilter(zielOrt, 1.5f, punkt, agentFilter);
            }
            dtVcopy(a->npos, punkt);
            dtVset(a->vel, 0.0f, 0.0f, 0.0f);
            dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
            dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
            if (ref != 0) {
                a->corridor.reset(ref, punkt);
                a->boundary.reset();
                a->topologyOptTime = 0.0f;
                a->ncorners = 0;
                a->nneis = 0;
                a->state = DT_CROWDAGENT_STATE_WALKING;
                i.menge->resetMoveTarget(n);
                if (hatteZiel) setzeZiel(n, ziel);
            }
        }
    }

    // Stau mitzählen: Wer ein Ziel hat und trotzdem nicht von der Stelle kommt (einen Kreis von STAU_KREIS Metern
    // nicht verlässt), steht im Stau. Gemessen wird der Ort, nicht das Tempo: Im Gedränge zappeln die Läufer hin
    // und her, ohne voranzukommen.
    for (int n = 0; n < MAX_LAEUFER; ++n) {
        if (!i.aktiv[n] || i.klettern[n].aktiv) continue;
        const dtCrowdAgent* a = i.menge->getAgent(n);
        const bool willLaufen = a->targetState != DT_CROWDAGENT_TARGET_NONE &&
                                a->targetState != DT_CROWDAGENT_TARGET_FAILED &&
                                a->targetState != DT_CROWDAGENT_TARGET_VELOCITY;
        if (!willLaufen || dtVdist2DSqr(a->npos, i.stauOrt[n]) > STAU_KREIS * STAU_KREIS) {
            dtVcopy(i.stauOrt[n], a->npos);
            i.stau[n] = 0.0f;
        } else {
            i.stau[n] += dt;
        }
    }
}

Vec3 Navigation::ort(int nummer) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return {};
    return alsVec(i.menge->getAgent(nummer)->npos);
}

Vec3 Navigation::tempo(int nummer) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return {};
    return alsVec(i.menge->getAgent(nummer)->vel);
}

bool Navigation::klettert(int nummer) const {
    const Innen& i = *innen_;
    if (nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return false;
    return i.klettern[nummer].aktiv;
}

float Navigation::kletterFortschritt(int nummer) const {
    const Innen& i = *innen_;
    if (nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer] || !i.klettern[nummer].aktiv) return 0.0f;
    const KletterZustand& kl = i.klettern[nummer];
    return kl.dauer > 1.0e-4f ? std::clamp(kl.zeit / kl.dauer, 0.0f, 1.0f) : 1.0f;
}

float Navigation::kletterRichtung(int nummer) const {
    const Innen& i = *innen_;
    if (nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer] || !i.klettern[nummer].aktiv) return 0.0f;
    return i.klettern[nummer].richtung;
}

bool Navigation::klettertHoch(int nummer) const {
    const Innen& i = *innen_;
    if (nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer] || !i.klettern[nummer].aktiv) return false;
    return i.klettern[nummer].hoch;
}

bool Navigation::unterwegs(int nummer) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return false;
    if (i.klettern[nummer].aktiv) return true;
    const dtCrowdAgent* a = i.menge->getAgent(nummer);
    if (a->targetState == DT_CROWDAGENT_TARGET_NONE || a->targetState == DT_CROWDAGENT_TARGET_VELOCITY) return false;
    if (a->targetState == DT_CROWDAGENT_TARGET_FAILED) return false;
    if (a->targetState != DT_CROWDAGENT_TARGET_VALID) return true; // Weg wird gerade gesucht
    // Am Ende des Wegs angekommen?
    const float* ziel = a->corridor.getTarget();
    const float dx = ziel[0] - a->npos[0], dz = ziel[2] - a->npos[2];
    const float abstand2 = dx * dx + dz * dz;
    if (abstand2 <= 0.25f * 0.25f) return false;
    // Nah am Ziel und es geht nicht weiter (andere stehen schon dort): Das zählt als angekommen.
    // Ohne das stellten sich mehrere Gegner mit demselben Ziel im Kreis darum auf und warteten ewig.
    if (abstand2 < 3.0f * 3.0f && std::fabs(ziel[1] - a->npos[1]) < 1.0f && i.stau[nummer] > 0.8f) return false;
    return true;
}

bool Navigation::istEng(int nummer) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return false;
    const dtCrowdAgent* a = i.menge->getAgent(nummer);
    const dtPolyRef ref = a->corridor.getFirstPoly();
    if (i.engBei(ref, a->npos)) return true;
    // Gerade erst aus einer engen Stelle heraus (z. B. oben an der Treppe)? Auch dort steht er im Weg.
    const float tempo = std::hypot(a->vel[0], a->vel[2]);
    if (tempo < 0.3f) return false;
    const float zurueck = 1.3f / tempo;
    const float hinten[3] = {a->npos[0] - a->vel[0] * zurueck, a->npos[1], a->npos[2] - a->vel[2] * zurueck};
    float punkt[3];
    dtPolyRef besucht[16];
    int anzahl = 0;
    if (dtStatusFailed(i.anfrage->moveAlongSurface(ref, a->npos, hinten, &i.filter, punkt, besucht, &anzahl, 16)) ||
        anzahl == 0) {
        return false;
    }
    return i.engBei(besucht[anzahl - 1], punkt);
}

bool Navigation::andereWollenVorbei(int nummer, float umkreis) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return false;
    const dtCrowdAgent* a = i.menge->getAgent(nummer);
    for (int n = 0; n < MAX_LAEUFER; ++n) {
        if (n == nummer || !i.aktiv[n] || i.istHindernis(n)) continue;
        const dtCrowdAgent* b = i.menge->getAgent(n);
        if (b->targetState == DT_CROWDAGENT_TARGET_NONE || b->targetState == DT_CROWDAGENT_TARGET_FAILED ||
            b->targetState == DT_CROWDAGENT_TARGET_VELOCITY) {
            continue; // steht selbst
        }
        if (std::fabs(b->npos[1] - a->npos[1]) > 3.0f) continue; // anderes Stockwerk (auf der Treppe: bis 3 m tiefer)
        if (dtVdist2DSqr(a->npos, b->npos) < umkreis * umkreis) return true;
    }
    return false;
}

float Navigation::stauZeit(int nummer) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return 0.0f;
    return i.stau[nummer];
}

int Navigation::gemiedeneSeite(int nummer) const {
    const Innen& i = *innen_;
    if (!i.menge || nummer < 0 || nummer >= MAX_LAEUFER || !i.aktiv[nummer]) return 0;
    return i.menge->getAgent(nummer)->params.queryFilterType % 2 == 1 ? 2 : 1;
}

std::uint64_t Navigation::pruefsumme() const {
    const Innen& i = *innen_;
    Fnv1a fnv;
    auto bytes = [&fnv](const void* daten, std::size_t anzahl) { fnv.bytes(daten, anzahl); };
    bytes(&i.flaechen, sizeof i.flaechen);
    if (!i.menge) return fnv.h;
    for (int n = 0; n < MAX_LAEUFER; ++n) {
        if (!i.aktiv[n]) continue;
        const dtCrowdAgent* a = i.menge->getAgent(n);
        bytes(a->npos, sizeof(float) * 3);
        bytes(a->vel, sizeof(float) * 3);
        const unsigned char klAktiv = i.klettern[n].aktiv ? 1u : 0u;
        bytes(&klAktiv, sizeof klAktiv);
        if (i.klettern[n].aktiv) bytes(&i.klettern[n].zeit, sizeof(float));
    }
    return fnv.h;
}

} // namespace milly
