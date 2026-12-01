// Erweiterungspunkte fuer 3D-Szene & dynamische Lichter (Mega-Update v9 + Boss-Offensive Phase 1).
// Jeder Track besitzt seine eigene .cpp-Datei (scene_equipment.cpp, scene_bosses.cpp, scene_events.cpp, scene_coop.cpp),
// sodass scene_frame.cpp und main.cpp konfliktfrei bleiben.
#pragma once

#include "client/scene_frame.h"
#include "core/game_state.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace milly {

// --- Gemeinsame Szenen-Helfer (Refactoring Phase 3: vorher als Kopien in szene_bosse/vex/ks_geschuetz/...) ---
// Leuchtender Strich (dünner Quader) von `von` nach `bis` (Laser, Leitstrahlen, Warnlinien).
inline void fuegeStrichHinzu(std::vector<Instanz>& ziel, Vec3 von, Vec3 bis, float dicke, unsigned int farbe,
                             Form form = Form::Quader) {
    const Vec3 d = bis - von;
    const float l = laenge(d);
    if (l < 1.0e-4f) return;
    const Vec3 z = d * (1.0f / l);
    Vec3 x = kreuz(std::fabs(z.y) > 0.92f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    const Vec3 mitte = (von + bis) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * dicke, m.m[1] = x.y * dicke, m.m[2] = x.z * dicke;
    m.m[4] = y.x * dicke, m.m[5] = y.y * dicke, m.m[6] = y.z * dicke;
    m.m[8] = z.x * l, m.m[9] = z.y * l, m.m[10] = z.z * l;
    m.m[12] = mitte.x, m.m[13] = mitte.y, m.m[14] = mitte.z;
    ziel.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend, form));
}

// Segmentierter Leuchtring in der XZ-Ebene um `mitte`.
inline void fuegeLeuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente,
                            unsigned int farbe, float drehOffset, float hoehenFaktor = 0.7f, float luecke = 0.88f) {
    if (radius <= 0.02f || segmente < 3) return;
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float segLaenge = 2.0f * radius * std::sin(0.5f * schritt) * luecke;
    for (int i = 0; i < segmente; ++i) {
        const float w = drehOffset + static_cast<float>(i) * schritt;
        const Vec3 p = mitte + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        ziel.push_back(macheInstanz(verschiebung(p) * drehungY(-w) * skalierung({dicke, dicke * hoehenFaktor, segLaenge}),
                                    farbe, InstanzArt::Leuchtend, Form::Quader));
    }
}

struct LaserPunktStil {
    float abstandFaktor = 0.0028f;
    float minGroesse = 0.012f;
    float maxGroesse = 0.16f;
    float minDicke = 0.004f;
    float versatzFaktor = 0.32f;
    float minVersatz = 0.008f;
    float kernAnteil = 0.50f;
};

// Leuchtender Laserpunkt (äußere Scheibe + heller Kern) senkrecht zum Strahl.
inline void fuegeLaserPunkt(std::vector<Instanz>& ziel, Vec3 punkt, Vec3 richtung, float abstandKamera,
                            unsigned int aussen, unsigned int kern, float skala = 1.0f,
                            const LaserPunktStil& stil = {}) {
    const float g = std::clamp(stil.abstandFaktor * abstandKamera, stil.minGroesse, stil.maxGroesse) * skala;
    const Vec3 z = normiert(richtung * -1.0f);
    Vec3 x = kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    auto scheibe = [&](Vec3 ort, float d, float t) {
        Mat4 m;
        m.m[0] = x.x * d, m.m[1] = x.y * d, m.m[2] = x.z * d;
        m.m[4] = y.x * d, m.m[5] = y.y * d, m.m[6] = y.z * d;
        m.m[8] = z.x * t, m.m[9] = z.y * t, m.m[10] = z.z * t;
        m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
        return m;
    };
    const float dicke = std::max(0.32f * g, stil.minDicke);
    const Vec3 p = punkt + z * std::max(stil.versatzFaktor * g, stil.minVersatz);
    ziel.push_back(macheInstanz(scheibe(p, g, dicke), aussen, InstanzArt::Leuchtend, Form::Fase));
    ziel.push_back(macheInstanz(scheibe(p + z * (0.55f * dicke), stil.kernAnteil * g, 0.55f * dicke), kern,
                                InstanzArt::Leuchtend, Form::Fase));
}

// Kantenlängen eines (gedrehten) Quaders aus seiner Lage-Matrix, mindestens 5 cm.
inline Vec3 oBBGroesseVon(const Mat4& quader) {
    const Vec3 sx{quader.m[0], quader.m[1], quader.m[2]};
    const Vec3 sy{quader.m[4], quader.m[5], quader.m[6]};
    const Vec3 sz{quader.m[8], quader.m[9], quader.m[10]};
    return {std::max(laenge(sx), 0.05f), std::max(laenge(sy), 0.05f), std::max(laenge(sz), 0.05f)};
}

// Pseudo-Zufall 0..1 aus zwei Zahlen (Sinus-Hash, nur für Grafik: nicht plattform-bitgleich, nie im Kern benutzen).
inline float hash01(float x, float y) {
    const float s = std::sin(x * 12.9898f + y * 78.233f) * 43758.5453f;
    return s - std::floor(s);
}


// --- Track A (Ausrüstung & RPG): Molotov-Feuerfelder, C4, Claymore, Munitions-/Plattenkisten, RPG-Rakete ---
void ergaenzeSzeneAusruestung(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                              Szenenbild& bild, std::vector<Instanz>& ohneSchatten, bool zuschauerFirstPerson = false);
// Punktlichter für Feuerfelder (nach effekte.lichter() aufgerufen, damit Mündungsfeuer/Explosionen Vorrang haben).
void ergaenzeAusruestungLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);

// --- Track B (Events & Killstreaks): Stromausfall-Lichtdrohnen, HVT-Krone, Nachschub-Kiste, seltene Beute, UAV, Mörser ---
struct MoerserVorschau {
    bool gueltig = false;
    bool dachBlockiert = false;
    Vec3 laserTreffer{};
    Vec3 bodenOrt{};
    float entfernung = 0.0f;
};
MoerserVorschau berechneMoerserVorschau(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera);
// Wiederverwendbare kleine schwebende Stromausfall-Lichtdrohne (auch für künftigen VEX-Stromausfall-Hack nutzbar).
Vec3 stromausfallDrohnenOrt(Vec3 basisOrt, float t, std::size_t index);
void zeichneStromausfallLichtdrohne(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten, Vec3 basisOrt, float t,
                                    std::size_t index);
void ergaenzeSzeneEvents(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                         Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
// Punktlichter für Stromausfall-Notbeleuchtung, Leuchtfackeln, Mörser & Bosse (nach effekte.lichter()).
void ergaenzeEventLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);

// --- Boss-Offensive Phase 1 (Pyromane, Phantom, Techniker/Pionier) ---
// 3D-Gegner-Flammenwerfer (nur Gegner-Prop im M2-Stil, keine Spieler-Waffe) & Katana.
void zeichnePyroFlammenwerferProp(std::vector<Instanz>& instanzen, std::vector<Instanz>* ohneSchatten, const Mat4& rahmen,
                                  bool tankIntakt, bool flammeAktiv, float ausblendung, double spielzeit);
void zeichneKatana(std::vector<Instanz>& ziel, std::vector<Instanz>* ohneSchatten, const Mat4& griffBasis,
                   bool aktivLeuchtend, float ausblendung = 0.0f);
void zeichneShuriken(std::vector<Instanz>& ziel, std::vector<Instanz>* ohneSchatten, const Mat4& basis, float radius,
                     bool imFlug, float ausblendung = 0.0f);
// Boss-Zusatzgeometrie an lebenden Gegnern (exakt an den Kern-Hitboxen ausgerichtet).
void fuegePyroTankHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten, const SoldatZustand& soldat,
                        const FigurPose& pose, double spielzeit);
void fuegePhantomExtrasHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten,
                             std::vector<WeichesTeilchen>& weich, const SoldatZustand& soldat, const FigurPose& pose,
                             double spielzeit, bool waermebild);
void fuegeTechnikerDrohneHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten, const SoldatZustand& soldat,
                               double spielzeit);
// Welt-Elemente der Phase-1-Bosse: Flammenwerfer-Strahl, Sentry Guns + rote Ziel-Laser, EMP-Granaten im Flug.
void ergaenzeSzeneBosse(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                        Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
// Dynamische Punktlichter der Phase-1-Bosse (Pyro-Flamme/Tank, Drohnen-Schild, Sentry-Aggro/Mündung, EMP-Granate).
void ergaenzeBossLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);

// --- Phase 2 BIG BOSS: Kommandant VEX (Exo-Anzug, 4 Module, Kombi-Gewehr, Kampfeffekte & Lichter) ---
void zeichneVexKombiGewehr(std::vector<Instanz>& instanzen, std::vector<Instanz>* ohneSchatten, const Mat4& rahmen,
                           bool ueberhitzt, bool warnLaserAktiv, float ausblendung, double spielzeit);
void fuegeVexExoExtrasHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten,
                            std::vector<WeichesTeilchen>& weich, const SoldatZustand& soldat, const VexZustand& vex,
                            const FigurPose& pose, double spielzeit, bool waermebild);
void ergaenzeSzeneVex(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                      Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
void ergaenzeVexLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);

// --- Track C (Koop & Ping): 3D-Ping-Markierungen & Pistole am Boden (Downed) ---
void ergaenzeSzeneKoop(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                       Szenenbild& bild, std::vector<Instanz>& ohneSchatten, int verdeckterMitspielerPlatz = -1);
// Optionale 1.-Person-Anpassung (z. B. gekippte Handhaltung am Boden) nach baueWaffe().
void passeWaffeAmBodenAn(const SpielZustand& z, const KameraDaten& kamera, Szenenbild& bild);

// =====================================================================================================================
// Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien. Je Gruppe eine eigene Datei; die Aufrufe stehen schon
// an den richtigen Stellen (scene_frame.cpp, main.cpp). Alles ist noch leer (keine Wirkung, nichts zu sehen).
// =====================================================================================================================
// --- Gruppe „feld“: client/scene_field_new.cpp (Sanitäter-Station, Spezial-Magazin, Notfall-Adrenalin) ---
void ergaenzeSzeneFeldNeu(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                          Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
void ergaenzeFeldNeuLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);
// --- Gruppe „luftschlag“: client/scene_ks_airstrike.cpp (Stör-Impuls, Napalm) ---
void ergaenzeSzeneKsLuftschlag(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                               Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
void ergaenzeKsLuftschlagLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);
// 1.-Person: Napalm-Laser-Zielgerät (wie baueMoerserZielgeraet). true = gezeichnet (die Waffe entfällt dann).
bool zeichneErstePersonKsLuftschlag(const Welt& welt, const SpielZustand& zSicht, const SpielZustand& zWelt,
                                    const KameraDaten& kamera, double zielZeit, Szenenbild& bild);
// --- Gruppe „geschuetz“: client/scene_ks_turret.cpp (Spieler-Sentry, Jäger-Drohnen) ---
void ergaenzeSzeneKsGeschuetz(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                              Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
void ergaenzeKsGeschuetzLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);
// --- Gruppe „juggernaut“: client/scene_ks_juggernaut.cpp (Anzug, Minigun 1./3. Person, Gegner-Minigun) ---
void ergaenzeSzeneKsJuggernaut(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                               Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
void ergaenzeKsJuggernautLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);
// 1.-Person: Minigun im Anzug. true = gezeichnet (die normale Waffe entfällt dann).
bool zeichneErstePersonKsJuggernaut(const Welt& welt, const SpielZustand& zSicht, const KameraDaten& kamera,
                                    double zielZeit, Szenenbild& bild);
// 3.-Person: Koop-Mitspieler im Anzug trägt die Minigun statt seiner Waffe (rahmen = Waffen-Rahmen ohne Skalierung).
// true = gezeichnet (die normale Mitspieler-Waffe entfällt dann).
bool zeichneMitspielerWaffeKsJuggernaut(std::vector<Instanz>& instanzen, const MitspielerZustand& m, const Mat4& rahmen);
// Gegner-Juggernaut: Minigun (Gehäuse + 6 drehende, glühende Läufe + Mündungsfeuer), bis zum neuen Modell
// unverändert aus scene_frame.cpp übernommen. rahmen = Waffen-Quader des Gegners ohne Skalierung.
void zeichneGegnerMinigun(std::vector<Instanz>& instanzen, const Werte* werte, const Mat4& rahmen, float ausblendung,
                          float spinWinkel, float hitze);

// Verteiler (scene_frame.cpp / main.cpp rufen nur diese drei)
void ergaenzeSzeneFeldKs(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                         Szenenbild& bild, std::vector<Instanz>& ohneSchatten);
void ergaenzeFeldKsLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild);
bool zeichneErstePersonFeldKs(const Welt& welt, const SpielZustand& zSicht, const SpielZustand& zWelt,
                              const KameraDaten& kamera, double zielZeit, Szenenbild& bild);

} // namespace milly
