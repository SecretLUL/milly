// Gruppe „feld“ (Welle 2, 29.11.2026): Sanitäter-Station, Spezial-Magazin, Notfall-Adrenalin.
//
// Diese Datei gehört der Gruppe „feld“. Die Andockpunkte (Spiel::feldNeu…) werden hier aufgerufen:
//   feldNeuAktiviere          kern/spiel_feld.cpp, bedieneFeldAusruestung: [C] bei voller Ladung, Art ist keine Kiste
//   feldNeuSpielerTakt        kern/spiel.cpp schritt() und kern/spiel_koop.cpp schrittKoop() je Spieler
//   feldNeuWeltTakt           einmal pro Takt im Wellen-Modus (Solo & Koop, aktiverSpieler_ = -1 im Koop)
//   feldNeuKugel              kern/spiel.cpp bei jeder eigenen Kugel (KugelWerte: schaden, helm-/panzerDurchschlag)
//   feldNeuVorDownOderTod     kern/spiel.cpp schadeSpieler, bevor der Spieler fällt oder stirbt
//   feldNeuAufhebeDauerFaktor kern/spiel_koop.cpp, Koop-Aufheben (Sanitäter-Ring beschleunigt)
//   feldNeuSchadenAbwehr      kern/spiel.cpp schadeSpieler (neben unverwundbar_): kurze Unverwundbarkeit nach dem Adrenalin
//
// Regeln (Entscheidungen im Bericht feld-1):
//   Sanitäter-Station: [C] stellt einen Koffer vor dem Spieler ab (höchstens 1 eigene Station, eine neue ersetzt die alte).
//     „Im Ring“ heißt: im Radius UND freie Sicht zum Koffer (Wände unterbrechen; Ammar, Board #45/#46).
//     Im Ring (Radius, Dauer aus [feld_sanitaeter]) heilt sie lebende Spieler um heilung_pro_sek – auch in der
//     Regenerationspause, im Hardcore und in der Risikowelle „Ohne Regeneration“. Mehrere Ringe heilen nicht doppelt.
//     Koop-Aufheben dauert im Ring aufheben_faktor-mal so lange (Helfer ODER Liegender im Ring). Explosionen beschädigen
//     die Station (explosion_schaden, Wände schützen); Gegner zielen nicht gezielt auf sie.
//   Spezial-Magazin: [C] füllt das Magazin der Waffe in der Hand sofort mit Spezialmunition (ohne Reserve-Verbrauch,
//     bricht ein Nachladen ab). Jede Patrone: Schaden × schaden_faktor, voller Helm- und Panzerdurchschlag. Die Patronen
//     stecken im Magazin DIESER Waffe: Beim Waffenwechsel bleiben sie drin und wirken nach dem Rückwechsel weiter.
//     Ende: Magazin leer, Nachladen (Start), neues Magazin (mehr Munition als vorher), andere Waffe im Platz, Tod/Am-Boden.
//     Nicht auslösbar mit Projektilwaffen (Granatwerfer, Armbrust, RPG-7), Flammenwerfer und mit dem Messer in der Hand:
//     Die Ladung bleibt voll, das HUD zeigt den Grund, ein kurzer Klick (SpezialMagazinLeer, wert 1) gibt Rückmeldung.
//   Notfall-Adrenalin: passiv. Bei voller Ladung fängt es einen tödlichen Treffer bzw. das Zu-Boden-Gehen einmal ab:
//     sofort wieder stehen mit hp_anteil der max. Gesundheit, unverwundbar für `unverwundbar` Sekunden, Waffe für
//     aufsteh_dauer gesperrt; Phantom-Betäubung endet. Danach ist die Ladung leer (Abklingzeit cooldown_adrenalin).
//     Unter Techniker-EMP (empRest > 0) ist es gestört und fängt nichts ab (wie das Feld-HUD „EMP“ zeigt).
#include "kern/spiel.h"

#include "kern/netz_bytes.h"
#include "kern/spiel_hilfe.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace netzbytes;
using namespace spielhilfe;

namespace {

constexpr float SANITAETER_SUMM_TAKT = 1.2f;   // Sekunden zwischen zwei Summ-Pulsen (Ereignis SanitaeterHeilt)
constexpr float SANITAETER_HOEHE_TOLERANZ = 2.4f; // Meter senkrecht: Ring gilt nur auf etwa gleicher Ebene

FeldAusruestungArt feldArtVon(const SpielerZustand& s) {
    return static_cast<FeldAusruestungArt>(std::clamp(static_cast<int>(s.feldArt), 0, FELD_ANZAHL - 1));
}

} // namespace

// Eigene Hilfsfunktionen der Gruppe (voller Zugriff auf Spiel, siehe friend in kern/spiel.h).
struct FeldNeuLogik {
    // Steht ein Spieler an diesem Ort im Ring einer Station? Nur mit freier Sicht zwischen Koffer und Spieler
    // (Ammar, Board #45/#46: „Ring soll nur mit freier Sicht heilen“). Wände und feste Blöcke unterbrechen den Ring wie
    // bei Explosionen (gleiche Sichtprüfung: Strahl der Physik, Geländer zählen nicht). Gilt für Heilung, HUD-Hinweis,
    // Mitspieler-Bit und schnelleres Aufheben. Ein Strahl je Station im Radius und Takt (wenige Spieler × höchstens
    // 10 Stationen): billig, darum jeden Takt geprüft – deterministisch.
    static bool imRing(const Spiel& sp, Vec3 ort, bool liegt = false) {
        const float radius = std::max(sp.werte_->sanitaeter.radius, 0.1f);
        const Vec3 brust = ort + Vec3{0.0f, liegt ? 0.45f : 1.0f, 0.0f};
        for (const SanitaeterStation& st : sp.z_.feldKs.feld.stationen) {
            if (st.alter >= st.dauer) continue;
            if (std::fabs(ort.y - st.ort.y) > SANITAETER_HOEHE_TOLERANZ) continue;
            if (abstandWaagerecht(ort, st.ort) > radius) continue;
            const Vec3 koffer = st.ort + Vec3{0.0f, 0.45f, 0.0f}; // knapp über dem Deckel
            const Vec3 d = brust - koffer;
            const float l = laenge(d);
            if (l > 0.3f) {
                const StrahlTreffer sicht = sp.physik_.strahl(koffer, d * (1.0f / l), l);
                if (sicht.getroffen && sicht.entfernung < l - 0.3f) continue; // Wand dazwischen
            }
            return true;
        }
        return false;
    }

    // Kann die Waffe in der Hand Spezialmunition laden? (Projektilwaffen & Flammenwerfer nicht, Messer/Anzug nicht.)
    static bool waffeTaugt(const Spiel& sp) {
        const SpielerZustand& s = sp.z_.spieler;
        if (s.messerAusgeruestet || s.ksJuggernaut.anzugAktiv) return false;
        const WaffenWerte& w = sp.waffe_;
        if (w.projektil || w.klasse == WaffenKlasse::Flammenwerfer || w.klasse == WaffenKlasse::Rpg) return false;
        return w.magazin > 0;
    }

    static void brichSpezialNachladenAb(FeldNeuSpielerIntern& in) {
        in.smLaedtSpezial = false;
        in.smLadePlatz = -1;
        in.smLadeKlasse = -1;
    }

    static void leereSpezialMagazin(FeldNeuSpielerIntern& in, FeldNeuSpieler& f) {
        in.smPlatz = -1;
        in.smKlasse = -1;
        in.smSchuss = 0;
        in.smMagazineRest = 0;
        in.smLetzteMunition = 0;
        in.smNachfuellen = false;
        f.spezialMagazinSchuss = 0;
    }

    static void beendeSpezialMagazin(Spiel& sp, bool leerMelden) {
        FeldNeuSpielerIntern& in = sp.feldNeuSpieler_;
        const bool warAktiv = in.smPlatz >= 0;
        leereSpezialMagazin(in, sp.z_.spieler.feldNeu);
        if (warAktiv && leerMelden) {
            sp.melde(EreignisArt::SpezialMagazinLeer, sp.auge());
            sp.ereignisse_.back().wert = 0;
        }
    }

    // Je Takt: Spezialpatronen mit dem Magazin abgleichen (Waffe in der Hand oder weggesteckt).
    static void pflegeSpezialMagazin(Spiel& sp) {
        FeldNeuSpielerIntern& in = sp.feldNeuSpieler_;
        SpielerZustand& s = sp.z_.spieler;
        // Laufende [C]-Spezial-Nachlade-Animation überwachen: Bei Abbruch (Waffenwechsel, Messer, Granate, Platte,
        // Unterlauf, Tod/Am-Boden) wird der Versuch ohne Verbrauch der Feld-Ladung zurückgesetzt.
        if (in.smLaedtSpezial) {
            const bool gueltig = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.messerAusgeruestet &&
                                 !s.ksJuggernaut.anzugAktiv && !sp.z_.waffe.unterlaufAktiv &&
                                 sp.z_.aktiveWaffe == in.smLadePlatz &&
                                 static_cast<int>(sp.waffe_.klasse) == in.smLadeKlasse &&
                                 sp.z_.waffe.laedtNach && !sp.nachladeUnterlauf_;
            if (!gueltig) brichSpezialNachladenAb(in);
        }
        if (in.smPlatz < 0) {
            s.feldNeu.spezialMagazinSchuss = 0;
            return;
        }
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
            beendeSpezialMagazin(sp, false);
            return;
        }
        const int platz = std::clamp(in.smPlatz, 0, MAX_WAFFEN_PLAETZE - 1);
        const bool inHand = !s.messerAusgeruestet && sp.z_.aktiveWaffe == platz;
        const WaffenKlasse klasse = inHand ? sp.waffe_.klasse : sp.waffen_[static_cast<std::size_t>(platz)].klasse;
        if (static_cast<int>(klasse) != in.smKlasse || platz >= sp.z_.waffenAnzahl) {
            beendeSpezialMagazin(sp, false);
            return;
        }
        if (inHand) {
            const WaffenZustand& wz = sp.z_.waffe;
            // Nur echtes reguläres Nachladen der Hauptwaffe beendet Spezialmunition – weder das Nachladen der
            // Unterlauf-Waffe (Prüfer-1, Fehler 4) noch das laufende [C]-Spezial-Nachladen selbst (Ammar, 29.11.2026).
            const bool hauptwaffeLaedtNach = wz.laedtNach && !sp.nachladeUnterlauf_ && !in.smLaedtSpezial;
            if (hauptwaffeLaedtNach && !in.smNachfuellen) {
                // Nachladen beginnt: Das Spezial-Magazin kommt heraus. Nur mit weiteren Spezial-Magazinen geht es weiter.
                if (in.smMagazineRest > 0) {
                    --in.smMagazineRest;
                    in.smNachfuellen = true;
                } else {
                    beendeSpezialMagazin(sp, false);
                    return;
                }
            }
            if (in.smNachfuellen) {
                if (!hauptwaffeLaedtNach) {
                    in.smNachfuellen = false;
                    if (wz.munition > in.smLetzteMunition) in.smSchuss = wz.munition; // neues Spezial-Magazin drin
                }
            } else if (wz.munition > in.smLetzteMunition) {
                // Mehr Munition ohne Nachladen (z. B. Auffüllen zwischen den Wellen): neues Magazin -> normale Munition.
                beendeSpezialMagazin(sp, false);
                return;
            }
            in.smSchuss = std::min(in.smSchuss, wz.munition);
            in.smLetzteMunition = wz.munition;
            if (in.smSchuss <= 0 && !in.smNachfuellen) {
                beendeSpezialMagazin(sp, true);
                return;
            }
            s.feldNeu.spezialMagazinSchuss = in.smNachfuellen ? 0 : in.smSchuss;
        } else {
            // Weggesteckt: Die Patronen bleiben im Magazin dieser Waffe (wirken nach dem Rückwechsel weiter).
            const WaffenZustand& pz = sp.z_.waffenPlaetze[static_cast<std::size_t>(platz)];
            if (pz.munition > in.smLetzteMunition && !in.smNachfuellen) {
                beendeSpezialMagazin(sp, false);
                return;
            }
            in.smSchuss = std::min(in.smSchuss, pz.munition);
            in.smLetzteMunition = pz.munition;
            if (in.smSchuss <= 0 && !in.smNachfuellen) {
                beendeSpezialMagazin(sp, false);
                return;
            }
            s.feldNeu.spezialMagazinSchuss = 0;
        }
    }

    // Explosionen seit dem letzten Welt-Takt treffen Stationen (jede Explosion genau einmal; Wände schützen).
    // z_.explosionen wird nur hinten ergänzt und altert gleichmäßig (alter += DT, weg ab 0,6 s, also immer vorn). Darum
    // stehen die schon verarbeiteten Explosionen vorn: Ihr altes Alter + DT muss bitgleich dem jetzigen entsprechen.
    // Alles dahinter ist neu – auch eine zweite Explosion am selben Ort mit demselben Radius (Prüfer-1, Fehler 2).
    static void explosionenTreffenStationen(Spiel& sp) {
        FeldNeuWeltIntern& wi = sp.feldNeuWelt_;
        const std::vector<Explosion>& alle = sp.z_.explosionen;
        std::size_t neuAb = 0;
        for (const float altesAlter : wi.explosionAlter) {
            const float jetzt = altesAlter + DT; // genau wie die Alterung im Spielkern
            if (jetzt > 0.6f) continue;         // inzwischen entfernt (spiel.cpp / spiel_koop.cpp: alter > 0.6f)
            if (neuAb >= alle.size() || alle[neuAb].alter != jetzt) break; // passt nicht (Liste neu begonnen): Rest gilt als neu
            ++neuAb;
        }
        std::vector<SanitaeterStation>& stationen = sp.z_.feldKs.feld.stationen;
        const float schadenVoll = std::max(sp.werte_->sanitaeter.explosionSchaden, 0.0f);
        for (std::size_t i = neuAb; i < alle.size(); ++i) {
            const Explosion& e = alle[i];
            if (e.alter > 1.5f * DT) continue; // Sicherheitsnetz: nur frische Explosionen
            if (stationen.empty() || schadenVoll <= 0.0f || e.radius <= 0.0f) continue;
            for (SanitaeterStation& st : stationen) {
                if (st.gesundheit <= 0.0f) continue; // unzerstörbar (station_hp = 0)
                const Vec3 mitte = st.ort + Vec3{0.0f, 0.25f, 0.0f};
                const float d = laenge(mitte - e.ort);
                if (d >= e.radius) continue;
                if (d > 0.3f) {
                    const StrahlTreffer sicht = sp.physik_.strahl(e.ort, normiert(mitte - e.ort), d);
                    if (sicht.getroffen && sicht.entfernung < d - 0.35f) continue;
                }
                st.gesundheit -= schadenVoll * (1.0f - d / e.radius);
                if (st.gesundheit <= 0.0f) {
                    st.gesundheit = -1.0f; // zerstört: wird gleich entfernt
                }
            }
        }
        wi.explosionAlter.clear();
        for (const Explosion& e : alle) wi.explosionAlter.push_back(e.alter);
    }

    // Heilt einen Spieler im Ring und setzt den HUD-Hinweis.
    static void pflegeSpielerImRing(Spiel& sp, SpielerZustand& s) {
        const bool lebt = !s.tot && !s.ausgeblutet;
        const bool drin = lebt && !sp.z_.feldKs.feld.stationen.empty() && imRing(sp, s.ort, s.amBodenLiegt);
        s.feldNeu.imHeilRing = drin;
        if (!drin || s.amBodenLiegt) return; // Liegende heilt die Station nicht hoch (dafür geht Aufheben schneller)
        if (s.gesundheit < s.gesundheitMax) {
            s.gesundheit = std::min(s.gesundheit + std::max(sp.werte_->sanitaeter.heilungProSek, 0.0f) * DT,
                                    s.gesundheitMax);
        }
    }

    static bool stelleStationAuf(Spiel& sp) {
        SpielerZustand& s = sp.z_.spieler;
        const SanitaeterWerte& sw = sp.werte_->sanitaeter;
        // Platz ca. 1,15 m vor dem Spieler auf dem Boden (wie die Feld-Kisten).
        const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
        const Vec3 start = s.ort + Vec3{0.0f, 0.85f, 0.0f};
        const StrahlTreffer wand = sp.physik_.strahl(start, vorn, 1.30f);
        const float abstand = wand.getroffen ? std::max(wand.entfernung - 0.35f, 0.35f) : 1.15f;
        Vec3 ziel = s.ort + vorn * abstand;
        const StrahlTreffer boden = sp.physik_.strahl(ziel + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.5f);
        if (boden.getroffen) ziel.y = boden.ort.y;

        std::vector<SanitaeterStation>& stationen = sp.z_.feldKs.feld.stationen;
        const std::int8_t besitzer = static_cast<std::int8_t>(std::max(sp.aktiverSpieler_, 0));
        // Höchstens eine eigene Station: Die alte geht aus.
        for (const SanitaeterStation& alt : stationen) {
            if (alt.besitzer != besitzer) continue;
            sp.melde(EreignisArt::SanitaeterAus, alt.ort);
            sp.ereignisse_.back().wert = 0;
        }
        std::erase_if(stationen, [besitzer](const SanitaeterStation& st) { return st.besitzer == besitzer; });
        if (stationen.size() >= MAX_SANITAETER_STATIONEN) stationen.erase(stationen.begin());

        SanitaeterStation st;
        st.besitzer = besitzer;
        st.ort = ziel;
        st.gier = s.gier;
        st.alter = 0.0f;
        st.dauer = std::max(sw.dauer, 1.0f);
        st.gesundheit = std::max(sw.stationHp, 0.0f);
        stationen.push_back(st);

        s.feldLadung = 0.0f;
        s.wurfAnteil = 0.75f;
        sp.ausruestungSperre_ = std::max(sp.ausruestungSperre_, 0.25f);
        sp.z_.waffe.laedtNach = false;
        sp.z_.waffe.nachladeAnteil = 0.0f;
        sp.melde(EreignisArt::SanitaeterAufgestellt, st.ort);
        sp.ereignisse_.back().wert = besitzer;
        return true;
    }

    // Ammar (29.11.2026): [C] startet die echte Nachlade-Animation der aktuellen Waffe – auch bei 100 % vollem Magazin
    // und ohne Reserve. Erst beim Abschluss der Animation wird das volle verstärkte Spezial-Magazin eingesetzt und die
    // Feld-Ladung verbraucht; bei Abbruch (Waffenwechsel, Tod, Platte …) bleibt die Feld-Ladung unberührt.
    static bool starteSpezialNachladen(Spiel& sp, bool client) {
        SpielerZustand& s = sp.z_.spieler;
        FeldNeuSpielerIntern& in = sp.feldNeuSpieler_;
        if (!waffeTaugt(sp)) {
            if (!client) {
                // Nicht mit dieser Waffe: Ladung bleibt voll, kurzer Klick als Rückmeldung (HUD zeigt den Grund).
                sp.melde(EreignisArt::SpezialMagazinLeer, sp.auge());
                sp.ereignisse_.back().wert = 1;
            }
            return false;
        }
        if (in.smLaedtSpezial) return false; // Spezial-Nachladen läuft bereits

        const WaffenWerte& w = sp.waffe_;
        WaffenZustand& wz = sp.z_.waffe;
        if (wz.unterlaufAktiv) wz.unterlaufAktiv = false; // Hauptmagazin der Waffe nachladen

        float dauer = w.einzelnNachladen ? std::max(w.nachladezeit * 2.0f, 0.9f) : w.nachladezeit;
        wz.chambernAnteil = 0.0f;
        sp.nachladenMitPatrone_ = !w.ohneKammer && wz.munition > 0;
        if (!w.einzelnNachladen && wz.munition == 0 && w.nachladenLeer > 0.0f) {
            wz.chambernAnteil = w.nachladenLeer / (dauer + w.nachladenLeer);
            dauer += w.nachladenLeer;
        }
        wz.laedtNach = true;
        wz.nachladeAnteil = 0.0f;
        wz.nachladeZeit = 0.0f;
        sp.nachladeRest_ = sp.nachladeDauer_ = std::max(dauer, 0.02f);
        sp.nachladeUnterlauf_ = false;
        sp.schussWunsch_ = 0;
        sp.pumpUhr_ = -1.0f;
        wz.pumpAnteil = 0.0f;
        sp.wechselZiel_ = -1;
        s.wechselAnteil = 0.0f;
        s.zielAnteil = 0.0f;

        in.smLaedtSpezial = true;
        in.smLadePlatz = std::clamp(sp.z_.aktiveWaffe, 0, MAX_WAFFEN_PLAETZE - 1);
        in.smLadeKlasse = static_cast<int>(w.klasse);
        sp.melde(EreignisArt::NachladenStart, sp.auge());
        return true;
    }

    static void vollendeSpezialMagazin(Spiel& sp) {
        SpielerZustand& s = sp.z_.spieler;
        FeldNeuSpielerIntern& in = sp.feldNeuSpieler_;
        if (!in.smLaedtSpezial) return;
        const bool gueltig = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.messerAusgeruestet &&
                             !s.ksJuggernaut.anzugAktiv && !sp.z_.waffe.unterlaufAktiv &&
                             sp.z_.aktiveWaffe == in.smLadePlatz &&
                             static_cast<int>(sp.waffe_.klasse) == in.smLadeKlasse;
        brichSpezialNachladenAb(in);
        if (!gueltig) return;

        const WaffenWerte& w = sp.waffe_;
        WaffenZustand& wz = sp.z_.waffe;
        // Volles Gratis-Magazin ohne Reserve-Verbrauch (+1 im Lauf, falls vorher eine Patrone drin war).
        const int voll = w.magazin + ((!w.ohneKammer && sp.nachladenMitPatrone_) ? 1 : 0);
        wz.munition = std::max(wz.munition, voll);
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        wz.chambernAnteil = 0.0f;

        in.smPlatz = std::clamp(sp.z_.aktiveWaffe, 0, MAX_WAFFEN_PLAETZE - 1);
        in.smKlasse = static_cast<int>(w.klasse);
        in.smSchuss = wz.munition;
        in.smMagazineRest = std::max(sp.werte_->spezialMagazin.magazine - 1, 0);
        in.smLetzteMunition = wz.munition;
        in.smNachfuellen = false;
        s.feldNeu.spezialMagazinSchuss = in.smSchuss;

        s.feldLadung = 0.0f; // Feld-Ladung erst beim erfolgreichen Einlegen verbrauchen
        sp.melde(EreignisArt::NachladenEnde, sp.auge());
        sp.melde(EreignisArt::SpezialMagazinGeladen, sp.auge());
        sp.ereignisse_.back().wert = in.smSchuss;
        sp.syncWaffenZustand();
    }

    static bool ladeSpezialMagazin(Spiel& sp) { return starteSpezialNachladen(sp, false); }

    static void clientVorhersage(Spiel& sp, const Eingabe& e) {
        SpielerZustand& s = sp.z_.spieler;
        FeldNeuSpielerIntern& in = sp.feldNeuSpieler_;
        if (in.smLaedtSpezial) {
            const bool gueltig = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.messerAusgeruestet &&
                                 !s.ksJuggernaut.anzugAktiv && !sp.z_.waffe.unterlaufAktiv &&
                                 sp.z_.aktiveWaffe == in.smLadePlatz &&
                                 static_cast<int>(sp.waffe_.klasse) == in.smLadeKlasse &&
                                 sp.z_.waffe.laedtNach && !sp.nachladeUnterlauf_;
            if (!gueltig) brichSpezialNachladenAb(in);
        }
        if (feldArtVon(s) != FeldAusruestungArt::SpezialMagazin) return;
        const bool frei = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && s.empRest <= 0.0f &&
                          s.hebeAufAnteil <= 0.0f && s.granateInHand == 0 && s.messerAnteil <= 0.0f &&
                          s.plattenAnteil <= 0.0f && s.stimAnteil <= 0.0f && !s.ksJuggernaut.anzugAktiv;
        if (!frei || s.feldLadung < 0.999f) return;
        if (!neuGedrueckt(e.tasten, sp.tastenVorher_, TASTE_FELD_AUSRUESTUNG)) return;
        (void)starteSpezialNachladen(sp, true);
    }
};

bool Spiel::feldNeuAktiviere(FeldAusruestungArt art) {
    switch (art) {
    case FeldAusruestungArt::SanitaeterStation:
        return FeldNeuLogik::stelleStationAuf(*this);
    case FeldAusruestungArt::SpezialMagazin:
        return FeldNeuLogik::ladeSpezialMagazin(*this);
    case FeldAusruestungArt::NotfallAdrenalin:
        return false; // passiv: wirkt von selbst beim tödlichen Treffer
    default:
        return false;
    }
}

void Spiel::feldNeuSpielerTakt() {
    SpielerZustand& s = z_.spieler;
    FeldNeuSpieler& f = s.feldNeu;
    FeldNeuSpielerIntern& in = feldNeuSpieler_;

    // Notfall-Adrenalin: Schutz und Aufsteh-Animation laufen herunter.
    if (s.tot || s.ausgeblutet) {
        f.adrenalinSchutzRest = 0.0f;
        f.aufstehAnteil = 0.0f;
    } else {
        f.adrenalinSchutzRest = std::max(f.adrenalinSchutzRest - DT, 0.0f);
        const float aufDauer = std::max(werte_->adrenalin.aufstehDauer, 0.05f);
        f.aufstehAnteil = std::max(f.aufstehAnteil - DT / aufDauer, 0.0f);
    }
    // „Wieder bereit“ melden (nur beim Wechsel auf bereit und nur im Kampf, nicht zu Rundenbeginn).
    const bool bereit = feldArtVon(s) == FeldAusruestungArt::NotfallAdrenalin && s.feldLadung >= 0.999f && !s.tot &&
                        !s.ausgeblutet;
    if (bereit && !in.adrenalinWarBereit && karte_.wellen && z_.wellen.phase == WellenPhase::Kampf) {
        melde(EreignisArt::AdrenalinBereit, s.ort);
    }
    in.adrenalinWarBereit = bereit;

    FeldNeuLogik::pflegeSpezialMagazin(*this);
}

void Spiel::feldNeuWeltTakt() {
    std::vector<SanitaeterStation>& stationen = z_.feldKs.feld.stationen;
    FeldNeuLogik::explosionenTreffenStationen(*this);

    // Stationen altern, gehen aus oder sind zerstört.
    for (SanitaeterStation& st : stationen) {
        const float vorher = st.alter;
        st.alter += DT;
        // Leises Summen, solange die Station steht (Welt-Ereignis für alle).
        if (st.alter < st.dauer && std::floor(st.alter / SANITAETER_SUMM_TAKT) != std::floor(vorher / SANITAETER_SUMM_TAKT)) {
            melde(EreignisArt::SanitaeterHeilt, st.ort, 0.6f);
            ereignisse_.back().wert = -1;
            ereignisse_.back().spieler = -1;
        }
    }
    for (const SanitaeterStation& st : stationen) {
        const bool zerstoert = st.gesundheit < 0.0f;
        if (st.alter < st.dauer && !zerstoert) continue;
        melde(EreignisArt::SanitaeterAus, st.ort);
        ereignisse_.back().wert = zerstoert ? 1 : 0;
        ereignisse_.back().spieler = -1;
    }
    std::erase_if(stationen, [](const SanitaeterStation& st) { return st.alter >= st.dauer || st.gesundheit < 0.0f; });

    // Heilen (auch in der Regenerationspause, im Hardcore und in „Ohne Regeneration“) und HUD-Hinweis „im Ring“.
    if (koopAktiv_) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt) continue;
            FeldNeuLogik::pflegeSpielerImRing(*this, sl.spieler);
            // Am Boden / tot läuft feldNeuSpielerTakt im Koop nicht: Spezialmunition hier sicher beenden (die
            // Am-Boden-Pistole bekommt keinen Bonus, nach dem Aufheben ist normale Munition im Magazin).
            if (sl.spieler.amBodenLiegt || sl.spieler.tot || sl.spieler.ausgeblutet) {
                FeldNeuLogik::leereSpezialMagazin(sl.feldNeu, sl.spieler.feldNeu);
            }
        }
    } else {
        FeldNeuLogik::pflegeSpielerImRing(*this, z_.spieler);
    }
}

void Spiel::feldNeuKugel(KugelWerte& k) {
    FeldNeuSpielerIntern& in = feldNeuSpieler_;
    SpielerZustand& s = z_.spieler;
    if (in.smPlatz < 0 || in.smSchuss <= 0 || in.smNachfuellen) return;
    if (s.messerAusgeruestet || z_.aktiveWaffe != in.smPlatz || static_cast<int>(waffe_.klasse) != in.smKlasse) return;
    if (waffeVorBoden_ >= 100) return; // Am-Boden-Pistole (BODEN_WAFFE_MARKIERUNG in spiel_ping.cpp): kein Bonus
    const SpezialMagazinWerte& sm = werte_->spezialMagazin;
    k.schaden *= std::max(sm.schadenFaktor, 0.0f);
    k.helmDurchschlag = std::max(k.helmDurchschlag, std::clamp(sm.helmDurchschlag, 0.0f, 1.0f));
    k.panzerDurchschlag = std::max(k.panzerDurchschlag, std::clamp(sm.panzerDurchschlag, 0.0f, 1.0f));
    --in.smSchuss;
    s.feldNeu.spezialMagazinSchuss = in.smSchuss;
    // Helle Spezial-Leuchtspur & Knall-Zusatz bei allen (Welt-Ereignis). Richtung = Blick samt Rückstoß.
    melde(EreignisArt::SpezialMagazinSchuss, auge());
    ereignisse_.back().richtung = blickrichtung(s.gier + s.rueckstossGier,
                                                std::clamp(s.neigung + s.rueckstossNeigung, -MAX_NEIGUNG, MAX_NEIGUNG));
    ereignisse_.back().wert = in.smSchuss;
}

bool Spiel::feldNeuVorDownOderTod() {
    SpielerZustand& s = z_.spieler;
    const bool adrenalinBereit = feldArtVon(s) == FeldAusruestungArt::NotfallAdrenalin && s.feldLadung >= 0.999f &&
                                 s.empRest <= 0.0f; // Techniker-EMP stört die Ausrüstung (das Feld-HUD zeigt „EMP“)
    if (!adrenalinBereit) {
        // Der Spieler fällt oder stirbt gleich: Spezialmunition ist damit vorbei (auch für die Am-Boden-Pistole).
        FeldNeuLogik::beendeSpezialMagazin(*this, false);
        return false;
    }
    const AdrenalinWerte& aw = werte_->adrenalin;
    s.feldLadung = 0.0f;
    s.gesundheit = std::clamp(s.gesundheitMax * aw.hpAnteil, 1.0f, std::max(s.gesundheitMax, 1.0f));
    s.feldNeu.adrenalinSchutzRest = std::max(aw.unverwundbar, 0.0f);
    s.feldNeu.aufstehAnteil = aw.aufstehDauer > 0.0f ? 1.0f : 0.0f;
    s.betaebtRest = 0.0f; // Phantom-Betäubung: Das Adrenalin reißt einen heraus
    ausruestungSperre_ = std::max(ausruestungSperre_, std::max(aw.aufstehDauer, 0.0f));
    feldNeuSpieler_.adrenalinWarBereit = false;
    melde(EreignisArt::AdrenalinAufstehen, s.ort);
    ereignisse_.back().wert = static_cast<int>(std::lround(s.gesundheit));
    return true;
}

bool Spiel::feldNeuSchadenAbwehr() const {
    return z_.spieler.feldNeu.adrenalinSchutzRest > 0.0f && !z_.spieler.tot && !z_.spieler.ausgeblutet;
}

bool Spiel::feldNeuLaedtSpezial() const {
    return feldNeuSpieler_.smLaedtSpezial;
}

void Spiel::feldNeuVollendeSpezialMagazin() {
    FeldNeuLogik::vollendeSpezialMagazin(*this);
}

void Spiel::feldNeuClientVorhersage(const Eingabe& e) {
    FeldNeuLogik::clientVorhersage(*this, e);
}

float Spiel::feldNeuAufhebeDauerFaktor(int helfer, int opfer) const {
    if (z_.feldKs.feld.stationen.empty()) return 1.0f;
    auto ortVon = [&](int platz, Vec3* ort) {
        if (platz < 0 || platz >= MAX_KOOP_SPIELER) return false;
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
        if (!sl.belegt) return false;
        *ort = sl.spieler.ort;
        return true;
    };
    // Wie Heilung & HUD: im Radius UND freie Sicht zum Koffer (der Liegende mit tieferem Prüfpunkt).
    Vec3 ort;
    const bool drin = (ortVon(helfer, &ort) && FeldNeuLogik::imRing(*this, ort, false)) ||
                      (ortVon(opfer, &ort) && FeldNeuLogik::imRing(*this, ort, true));
    return drin ? std::clamp(werte_->sanitaeter.aufhebenFaktor, 0.05f, 1.0f) : 1.0f;
}

// ---------------------------------------------------------------------------------------------------------------------
// Netz (Protokoll v14): eigener Spieler im Snapshot, Welt im Paket FeldKsWelt. Format gehört der Gruppe; beide Seiten
// (schreibe/lese) immer zusammen ändern. Tests: tests/test_feld_neu.cpp, tests/test_feld_ks_basis.cpp (Größe).
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t feldNeuMitspielerBits(const FeldNeuSpieler& s) {
    return static_cast<std::uint8_t>((s.spezialMagazinSchuss > 0 ? 1u : 0u) | (s.imHeilRing ? 2u : 0u));
}

bool hatFeldNeuSpieler(const FeldNeuSpieler& s) {
    return s.spezialMagazinSchuss > 0 || s.adrenalinSchutzRest > 0.01f || s.aufstehAnteil > 0.005f || s.imHeilRing;
}

void schreibeFeldNeuSpieler(Schreiber& w, const FeldNeuSpieler& s) {
    const bool sm = s.spezialMagazinSchuss > 0;
    const bool schutz = s.adrenalinSchutzRest > 0.01f;
    const bool auf = s.aufstehAnteil > 0.005f;
    w.u8(static_cast<std::uint8_t>((sm ? 1u : 0u) | (schutz ? 2u : 0u) | (auf ? 4u : 0u) | (s.imHeilRing ? 8u : 0u)));
    if (sm) w.uvar(static_cast<std::uint32_t>(s.spezialMagazinSchuss));
    if (schutz) w.u8(packeZehntel8(s.adrenalinSchutzRest));
    if (auf) w.u8(packeNorm8(s.aufstehAnteil));
}

bool leseFeldNeuSpieler(Leser& r, FeldNeuSpieler& s) {
    s = FeldNeuSpieler{};
    std::uint8_t f = 0;
    if (!r.u8(f)) return false;
    if ((f & 1u) != 0u) {
        std::uint32_t n = 0;
        if (!r.uvar(n)) return false;
        s.spezialMagazinSchuss = static_cast<int>(std::min<std::uint32_t>(n, 100000u));
    }
    if ((f & 2u) != 0u) {
        std::uint8_t z = 0;
        if (!r.u8(z)) return false;
        s.adrenalinSchutzRest = entpackeZehntel8(z);
    }
    if ((f & 4u) != 0u) {
        std::uint8_t a = 0;
        if (!r.u8(a)) return false;
        s.aufstehAnteil = entpackeNorm8(a);
    }
    s.imHeilRing = (f & 8u) != 0u;
    return true;
}

bool hatFeldNeuWelt(const FeldNeuWelt& w) {
    return !w.stationen.empty();
}

void schreibeFeldNeuWelt(Schreiber& w, const FeldNeuWelt& welt) {
    const std::size_t n = std::min(welt.stationen.size(), MAX_SANITAETER_STATIONEN);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const SanitaeterStation& st = welt.stationen[i];
        w.i8(st.besitzer);
        w.ort16(st.ort);
        w.i16(packeWinkel16(st.gier));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(st.alter, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(st.dauer, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(st.gesundheit, 0.0f, 65535.0f)), 0l, 65535l)));
    }
}

bool leseFeldNeuWelt(Leser& r, FeldNeuWelt& welt) {
    welt = FeldNeuWelt{};
    std::uint8_t n = 0;
    if (!r.u8(n) || n > MAX_SANITAETER_STATIONEN) return false;
    welt.stationen.resize(n);
    for (SanitaeterStation& st : welt.stationen) {
        std::int16_t g = 0;
        std::uint16_t alter = 0, dauer = 0, hp = 0;
        if (!r.i8(st.besitzer) || !r.ort16(st.ort) || !r.i16(g) || !r.u16(alter) || !r.u16(dauer) || !r.u16(hp)) return false;
        st.gier = entpackeWinkel16(g);
        st.alter = static_cast<float>(alter) * 0.1f;
        st.dauer = static_cast<float>(dauer) * 0.1f;
        st.gesundheit = static_cast<float>(hp);
    }
    return true;
}

} // namespace milly
