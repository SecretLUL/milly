// Gruppe „geschuetz“ (Welle 2, 29.11.2026): Killserien Selbstschuss-Geschütz (Spieler-Sentry, 7 Kills) und
// Jäger-Drohnen-Schwarm (3 Kamikaze-Drohnen, 8 Kills; auch in Lagerhalle & Büro).
//
// Diese Datei gehört der Gruppe „geschuetz“. Die Andockpunkte:
//   ksGeschuetzAktiviere     kern/spiel_events.cpp, aktiviereNeueKillserie: Taste des Platzes, Platz bereit.
//                            true = Platz verbraucht (Bereit-Bit wird gelöscht).
//   ksGeschuetzWeltTakt      einmal pro Takt im Wellen-Modus (vor bewegeMoerser): zielen, schießen, jagen, explodieren.
//   ksGeschuetzGegnerSchuss  kern/spiel_gegner.cpp, Anfang von gegnerSchiesst: Gegner beschießen das Geschütz.
// Zustand: z_.feldKs.geschuetz (sentries, drohnen; Obergrenzen MAX_SPIELER_SENTRIES / MAX_JAEGER_DROHNEN in
// kern/ks_geschuetz.h), intern ksGeschuetzWelt_ / ksGeschuetzSpieler_. Ziel-Index = Index in z_.soldaten.
// Der Techniker-SentryZustand wird nicht benutzt (dessen 4-Bit-Zielindex zeigt auf Spieler).
// Kills laufen im Kontext des Besitzers (SpielerKontextWechsel) mit KillQuelle::Killstreak: Sie geben Punkte und XP,
// zählen aber nicht für die eigene Serie.
//
// Regeln (Ammar, Welle 2):
//  - Geschütz: vor dem Spieler auf den Boden; kein Platz = nichts verbraucht + HUD-Hinweis. Klappt auf (aufbau_zeit),
//    arbeitet dann `dauer` Sekunden oder `schuss` Schuss. Sucht Gegner in Sichtweite, schwenkt, zielt per Laser,
//    schießt (Wände halten die Kugel auf, Spieler werden nie getroffen). Gegner können es zerstören (hp).
//  - Drohnen: starten versetzt beim Spieler, wählen nach prio_* (HVT > Sniper > Grenadier > Boss > Gruppe) je ein
//    anderes Ziel, fliegen über die Lauffläche (Recast/Detour) mit Flughöhe und Sichtprüfung (drinnen: Türen statt
//    Wände) und explodieren am Ziel. Spieler nehmen keinen Schaden (Eigenschaden-Faktor 0, wie die anderen
//    Spieler-Explosionen; nur Hardcore-Koop mit Friendly Fire trifft wie bei Mörser/C4 auch Mitspieler).
#include "kern/spiel.h"

#include "kern/figuren.h"
#include "kern/netz_bytes.h"
#include "kern/spiel_hilfe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace netzbytes;
using namespace spielhilfe;

namespace {

constexpr Vec3 OBEN{0.0f, 1.0f, 0.0f};

// Wie trefferQuader in spiel.cpp (dieselbe großzügige Toleranz an Kopf, Brust und Armen).
Mat4 ksTrefferQuader(const FigurTeil& teil) {
    switch (teil.art) {
    case TeilArt::Kopf:
        return teil.welt * verschiebung({0.0f, -0.06f, 0.0f}) * skalierung({1.12f, 1.18f, 1.12f});
    case TeilArt::Brust:
        return teil.welt * skalierung({1.12f, 1.08f, 1.12f});
    case TeilArt::OberarmLinks:
    case TeilArt::UnterarmLinks:
    case TeilArt::OberarmRechts:
    case TeilArt::UnterarmRechts:
        return teil.welt * skalierung({1.14f, 1.06f, 1.14f});
    default:
        return teil.welt;
    }
}

// Brustmitte eines Gegners (Zielpunkt für Geschütz und Drohnen).
Vec3 gegnerBrust(const SoldatZustand& g) {
    const float skala = g.typ == GegnerTyp::KommandantVex ? std::max(1.0f, g.figur.fuelle) : 1.0f;
    return g.figur.pos + Vec3{0.0f, (1.15f - 0.45f * std::clamp(g.figur.ducken, 0.0f, 1.0f)) * skala, 0.0f};
}

Vec3 seitlich(Vec3 richtung) {
    Vec3 s = kreuz(richtung, OBEN);
    if (laenge(s) < 1.0e-4f) s = Vec3{1.0f, 0.0f, 0.0f};
    return normiert(s);
}

} // namespace

// Eigene Hilfsfunktionen der Gruppe (voller Zugriff auf Spiel, siehe friend in kern/spiel.h).
struct KsGeschuetzLogik {
    // ---------------------------------------------------------------------------------------------------------------
    // Allgemein
    // ---------------------------------------------------------------------------------------------------------------
    // Spieler eines Platzes (Solo: Platz 0 = z_.spieler; Koop: slots_). nullptr = gibt es nicht (mehr).
    static SpielerZustand* spielerVon(Spiel& s, int platz) {
        if (!s.koopAktiv_) return platz == 0 ? &s.z_.spieler : nullptr;
        if (platz < 0 || platz >= MAX_KOOP_SPIELER) return nullptr;
        Spiel::SpielerSlot& sl = s.slots_[static_cast<std::size_t>(platz)];
        return sl.belegt ? &sl.spieler : nullptr;
    }

    static int eigenerPlatz(const Spiel& s) { return s.koopAktiv_ ? s.aktiverSpieler_ : 0; }

    // Keine Wand zwischen a und b (Rauch zählt hier nicht).
    static bool frei(const Spiel& s, Vec3 a, Vec3 b, bool mitGelaender = false) {
        const Vec3 d = b - a;
        const float l = laenge(d);
        if (l < 0.01f) return true;
        const StrahlTreffer t = s.physik_.strahl(a, d * (1.0f / l), l, mitGelaender);
        return !t.getroffen || t.entfernung >= l - 0.05f;
    }

    // Wie frei, aber für einen Körper mit Radius r (fünf Strahlen: Mitte, links, rechts, oben, unten).
    static bool freiBreit(const Spiel& s, Vec3 a, Vec3 b, float r) {
        if (!frei(s, a, b, true)) return false;
        const Vec3 d = b - a;
        if (laenge(d) < 0.05f) return true;
        const Vec3 dir = normiert(d);
        const Vec3 seite = seitlich(dir);
        const Vec3 hoch = normiert(kreuz(seite, dir));
        return frei(s, a + seite * r, b + seite * r, true) && frei(s, a - seite * r, b - seite * r, true) &&
               frei(s, a + hoch * r, b + hoch * r, true) && frei(s, a - hoch * r, b - hoch * r, true);
    }

    static KsSentryIntern& sentryIntern(Spiel& s, std::uint16_t id) {
        for (KsSentryIntern& si : s.ksGeschuetzWelt_.sentries) {
            if (si.id == id) return si;
        }
        s.ksGeschuetzWelt_.sentries.push_back({});
        s.ksGeschuetzWelt_.sentries.back().id = id;
        return s.ksGeschuetzWelt_.sentries.back();
    }
    static KsDrohneIntern& drohneIntern(Spiel& s, std::uint16_t id) {
        for (KsDrohneIntern& di : s.ksGeschuetzWelt_.drohnen) {
            if (di.id == id) return di;
        }
        s.ksGeschuetzWelt_.drohnen.push_back({});
        s.ksGeschuetzWelt_.drohnen.back().id = id;
        return s.ksGeschuetzWelt_.drohnen.back();
    }
    static void vergissSentry(Spiel& s, std::uint16_t id) {
        std::erase_if(s.ksGeschuetzWelt_.sentries, [id](const KsSentryIntern& si) { return si.id == id; });
    }
    static void vergissDrohne(Spiel& s, std::uint16_t id) {
        std::erase_if(s.ksGeschuetzWelt_.drohnen, [id](const KsDrohneIntern& di) { return di.id == id; });
    }
    static std::uint16_t neueId(Spiel& s) {
        std::uint16_t id = s.ksGeschuetzWelt_.naechsteId++;
        if (s.ksGeschuetzWelt_.naechsteId == 0) s.ksGeschuetzWelt_.naechsteId = 1;
        return id == 0 ? neueId(s) : id;
    }

    // Meldet ein Ereignis für einen bestimmten Spieler-Platz (im Welt-Takt ist aktiverSpieler_ = -1).
    static void meldeFuer(Spiel& s, EreignisArt art, Vec3 ort, std::int8_t platz, float staerke = 1.0f, int wert = 0) {
        s.melde(art, ort, staerke);
        s.ereignisse_.back().spieler = platz;
        s.ereignisse_.back().wert = wert;
    }

    static void setzeHinweis(Spiel& s, std::uint8_t hinweis) {
        s.z_.spieler.ksGeschuetz.hinweis = hinweis;
        s.ksGeschuetzSpieler_.hinweisRest = 2.2f;
    }

    static bool hatEigenesGeschuetz(const Spiel& s, int platz) {
        for (const SpielerSentry& se : s.z_.feldKs.geschuetz.sentries) {
            if (se.besitzer == platz) return true;
        }
        return false;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Geschütz aufstellen
    // ---------------------------------------------------------------------------------------------------------------
    // Freier Platz vor dem Spieler (Fuß auf dem Boden) oder leer. Geprüft: fester, flacher Boden etwa auf Fußhöhe,
    // keine Wand zwischen Spieler und Geschütz, Platz für das Geschütz selbst, kein anderes Geschütz zu nah.
    static std::optional<Vec3> sentryPlatz(const Spiel& s, const SpielerZustand& sp) {
        const SpielerSentryWerte& se = s.werte_->killstreaks.sentry;
        const Vec3 vorn{std::sin(sp.gier), 0.0f, std::cos(sp.gier)};
        const Vec3 rechts{-vorn.z, 0.0f, vorn.x};
        const float a = se.aufstellAbstand;
        const std::array<Vec3, 5> versuche = {vorn * a, vorn * (0.75f * a), vorn * (0.8f * a) + rechts * 0.7f,
                                              vorn * (0.8f * a) - rechts * 0.7f, vorn * (1.25f * a)};
        const Vec3 brust = sp.ort + Vec3{0.0f, std::clamp(sp.augenhoehe * 0.75f, 0.6f, 1.25f), 0.0f};
        for (const Vec3& v : versuche) {
            const Vec3 p = sp.ort + v;
            const StrahlTreffer boden =
                s.physik_.strahl(Vec3{p.x, sp.ort.y + 1.1f, p.z}, Vec3{0.0f, -1.0f, 0.0f}, 2.0f, true);
            if (!boden.getroffen || boden.normale.y < 0.8f) continue;
            const Vec3 fuss = boden.ort;
            if (std::fabs(fuss.y - sp.ort.y) > 0.7f) continue;
            const Vec3 kopf = fuss + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f};
            if (!frei(s, brust, kopf, true)) continue;
            // Platz nach oben und zu den Seiten (Radius des Geschützes)
            const Vec3 innen = fuss + Vec3{0.0f, 0.08f, 0.0f};
            if (!frei(s, innen, fuss + Vec3{0.0f, SENTRY_HOEHE + 0.1f, 0.0f}, true)) continue;
            bool passt = true;
            for (int k = 0; k < 4 && passt; ++k) {
                const float w = static_cast<float>(k) * 0.5f * PI + 0.25f * PI;
                const Vec3 r{std::sin(w) * SENTRY_RADIUS, 0.0f, std::cos(w) * SENTRY_RADIUS};
                for (float h : {0.3f, 0.75f}) {
                    const Vec3 m = fuss + Vec3{0.0f, h, 0.0f};
                    if (!frei(s, m, m + r, true)) {
                        passt = false;
                        break;
                    }
                }
            }
            if (!passt) continue;
            for (const SpielerSentry& andere : s.z_.feldKs.geschuetz.sentries) {
                if (abstandWaagerecht(andere.ort, fuss) < 1.1f && std::fabs(andere.ort.y - fuss.y) < 1.0f) passt = false;
            }
            for (const SentryZustand& andere : s.z_.sentries) {
                if (abstandWaagerecht(andere.ort, fuss) < 1.1f && std::fabs(andere.ort.y - fuss.y) < 1.0f) passt = false;
            }
            if (passt) return fuss;
        }
        return std::nullopt;
    }

    static bool stelleSentryAuf(Spiel& s) {
        SpielerZustand& sp = s.z_.spieler;
        const int platz = eigenerPlatz(s);
        if (hatEigenesGeschuetz(s, platz)) {
            setzeHinweis(s, KS_GESCHUETZ_HINWEIS_STEHT_NOCH);
            return false;
        }
        if (s.z_.feldKs.geschuetz.sentries.size() >= MAX_SPIELER_SENTRIES) {
            setzeHinweis(s, KS_GESCHUETZ_HINWEIS_KEIN_PLATZ);
            return false;
        }
        const std::optional<Vec3> fuss = sentryPlatz(s, sp);
        if (!fuss) {
            setzeHinweis(s, KS_GESCHUETZ_HINWEIS_KEIN_PLATZ);
            return false;
        }
        const SpielerSentryWerte& w = s.werte_->killstreaks.sentry;
        SpielerSentry se;
        se.id = neueId(s);
        se.besitzer = static_cast<std::int8_t>(platz);
        se.ort = *fuss;
        se.gier = sp.gier;
        se.neigung = 0.0f;
        se.gesundheit = se.gesundheitMax = w.hp;
        se.munition = w.schuss;
        se.rest = w.dauer;
        se.aufbauAnteil = 0.0f;
        s.z_.feldKs.geschuetz.sentries.push_back(se);
        sentryIntern(s, se.id) = KsSentryIntern{se.id, 0.0f, 0.0f};
        sp.ksGeschuetz.hinweis = KS_GESCHUETZ_HINWEIS_KEINER;
        sp.ksGeschuetz.sentryVorschau = false;
        sp.ksGeschuetz.vorschauFrei = false;
        s.ksGeschuetzSpieler_.hinweisRest = 0.0f;
        meldeFuer(s, EreignisArt::SpielerSentryAufbau, se.ort, se.besitzer);
        return true;
    }

    static constexpr std::array<Taste, KILLSTREAK_PLAETZE> STREAK_TASTEN = {
        TASTE_STREAK_1,
        TASTE_STREAK_2,
        TASTE_STREAK_3,
    };

    static int sentryPlatzIndex(const Spiel& s) {
        for (int p = 0; p < KILLSTREAK_PLAETZE; ++p) {
            if (s.loadout_.killstreaks[static_cast<std::size_t>(p)] == KillstreakArt::SpielerSentry &&
                (s.z_.spieler.streakBereitMaske & static_cast<std::uint8_t>(1u << p)) != 0u) {
                return p;
            }
        }
        return -1;
    }

    static bool beschaeftigt(const Spiel& s, bool client) {
        const SpielerZustand& sp = s.z_.spieler;
        const bool messer = client ? sp.messerAnteil > 0.0f : s.messerZeit_ >= 0.0f;
        return sp.tot || sp.amBodenLiegt || sp.ausgeblutet || sp.empRest > 0.0f || sp.klettert || messer ||
               sp.granateInHand != 0 || sp.plattenAnteil > 0.0f || sp.stimAnteil > 0.0f || sp.hebeAufAnteil > 0.0f ||
               sp.ksJuggernaut.anzugAktiv;
    }

    static void beendeAufstellen(Spiel& s, float sperre) {
        s.z_.spieler.ksGeschuetz.sentryVorschau = false;
        s.z_.spieler.ksGeschuetz.vorschauFrei = false;
        if (sperre > 0.0f) s.ausruestungSperre_ = std::max(s.ausruestungSperre_, sperre);
    }

    static bool starteAufstellen(Spiel& s) {
        SpielerZustand& sp = s.z_.spieler;
        const int platz = eigenerPlatz(s);
        if (hatEigenesGeschuetz(s, platz)) {
            setzeHinweis(s, KS_GESCHUETZ_HINWEIS_STEHT_NOCH);
            return false;
        }
        if (s.z_.feldKs.geschuetz.sentries.size() >= MAX_SPIELER_SENTRIES) {
            setzeHinweis(s, KS_GESCHUETZ_HINWEIS_KEIN_PLATZ);
            return false;
        }
        if (beschaeftigt(s, false)) return false;
        sp.ksGeschuetz.sentryVorschau = true;
        sp.ksGeschuetz.vorschauFrei = sentryPlatz(s, sp).has_value();
        sp.ksGeschuetz.hinweis = KS_GESCHUETZ_HINWEIS_KEINER;
        s.ksGeschuetzSpieler_.hinweisRest = 0.0f;
        s.ksGeschuetzSpieler_.feldLadungVorher = sp.feldLadung;
        sp.zielAnteil = 0.0f;
        s.z_.waffe.laedtNach = false;
        s.z_.waffe.nachladeAnteil = 0.0f;
        s.nachladeRest_ = 0.0f;
        s.wechselZiel_ = -1;
        sp.wechselAnteil = 0.0f;
        s.ausruestungSperre_ = std::max(s.ausruestungSperre_, 2.0f * DT);
        return false; // Platz wird erst bei [LMB] Bestätigung verbraucht (Aufstell-Modus wie Mörser/Napalm)
    }

    static bool bedieneAufstellen(Spiel& s, const Eingabe& e) {
        SpielerZustand& sp = s.z_.spieler;
        if (!sp.ksGeschuetz.sentryVorschau) return false;
        const int platz = sentryPlatzIndex(s);
        if (platz < 0 || beschaeftigt(s, false) || hatEigenesGeschuetz(s, eigenerPlatz(s))) {
            beendeAufstellen(s, 0.0f);
            return true;
        }
        const std::uint32_t vorher = s.tastenVorher_;
        // [C] mit voller Feld-Ladung: Aufstell-Modus abbrechen und Feld-Ausrüstung zulassen (wie Mörser/Napalm).
        if (neuGedrueckt(e.tasten, vorher, TASTE_FELD_AUSRUESTUNG) &&
            (sp.feldLadung >= 0.999f || s.ksGeschuetzSpieler_.feldLadungVorher - sp.feldLadung > 0.5f)) {
            beendeAufstellen(s, 0.0f);
            return false;
        }
        // Andere bereite Killserie gedrückt: Aufstell-Modus ohne Verbrauch verlassen und die andere Serie auslösen.
        for (int q = 0; q < KILLSTREAK_PLAETZE; ++q) {
            if (q == platz) continue;
            if ((sp.streakBereitMaske & static_cast<std::uint8_t>(1u << q)) != 0u &&
                neuGedrueckt(e.tasten, vorher, STREAK_TASTEN[static_cast<std::size_t>(q)])) {
                beendeAufstellen(s, 0.0f);
                return false;
            }
        }
        sp.ksGeschuetz.vorschauFrei = sentryPlatz(s, sp).has_value();
        s.ausruestungSperre_ = std::max(s.ausruestungSperre_, 2.0f * DT);
        s.ksGeschuetzSpieler_.feldLadungVorher = sp.feldLadung;

        const bool abbrechen = neuGedrueckt(e.tasten, vorher, TASTE_ZIELEN) ||
                               neuGedrueckt(e.tasten, vorher, STREAK_TASTEN[static_cast<std::size_t>(platz)]) ||
                               neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_1) ||
                               neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_2) ||
                               neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_3) ||
                               neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_WECHSEL) ||
                               neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_MESSER);
        if (abbrechen) {
            beendeAufstellen(s, 0.18f);
            s.melde(EreignisArt::WaffeZiehen, s.auge());
            return true;
        }
        if (neuGedrueckt(e.tasten, vorher, TASTE_FEUERN)) {
            if (stelleSentryAuf(s)) {
                sp.streakBereitMaske = static_cast<std::uint8_t>(sp.streakBereitMaske & ~(1u << platz));
                beendeAufstellen(s, 0.25f);
            } else {
                s.melde(EreignisArt::LeerKlick, s.auge()); // kein Platz: bleibt im Aufstell-Modus, verbraucht nichts
            }
        }
        return true;
    }

    static void clientVorhersage(Spiel& s, const Eingabe& e) {
        SpielerZustand& sp = s.z_.spieler;
        if (sp.ksGeschuetz.sentryVorschau) {
            const int platz = sentryPlatzIndex(s);
            if (platz < 0 || beschaeftigt(s, true) || sp.moerserZielt || sp.ksLuftschlag.napalmZielt) {
                beendeAufstellen(s, 0.0f);
                return;
            }
            const std::uint32_t vorher = s.tastenVorher_;
            if (neuGedrueckt(e.tasten, vorher, TASTE_FELD_AUSRUESTUNG) && sp.feldLadung >= 0.999f) {
                beendeAufstellen(s, 0.0f);
                return;
            }
            for (int q = 0; q < KILLSTREAK_PLAETZE; ++q) {
                if (q != platz && (sp.streakBereitMaske & static_cast<std::uint8_t>(1u << q)) != 0u &&
                    neuGedrueckt(e.tasten, vorher, STREAK_TASTEN[static_cast<std::size_t>(q)])) {
                    beendeAufstellen(s, 0.0f);
                    return;
                }
            }
            sp.ksGeschuetz.vorschauFrei = sentryPlatz(s, sp).has_value();
            s.ausruestungSperre_ = std::max(s.ausruestungSperre_, 2.0f * DT);
            const bool abbrechen = neuGedrueckt(e.tasten, vorher, TASTE_ZIELEN) ||
                                   neuGedrueckt(e.tasten, vorher, STREAK_TASTEN[static_cast<std::size_t>(platz)]) ||
                                   neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_1) ||
                                   neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_2) ||
                                   neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_3) ||
                                   neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_WECHSEL) ||
                                   neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_MESSER);
            if (abbrechen) {
                beendeAufstellen(s, 0.18f);
                return;
            }
            if (neuGedrueckt(e.tasten, vorher, TASTE_FEUERN)) {
                if (sp.ksGeschuetz.vorschauFrei) {
                    beendeAufstellen(s, 0.25f);
                } else {
                    s.melde(EreignisArt::LeerKlick, s.auge());
                }
            }
            return;
        }
        if (sp.moerserZielt || sp.ksLuftschlag.napalmZielt || beschaeftigt(s, true)) return;
        const int platz = sentryPlatzIndex(s);
        if (platz < 0) return;
        if (!neuGedrueckt(e.tasten, s.tastenVorher_, STREAK_TASTEN[static_cast<std::size_t>(platz)])) return;
        if (s.z_.feldKs.geschuetz.sentries.size() >= MAX_SPIELER_SENTRIES) return;
        sp.ksGeschuetz.sentryVorschau = true;
        sp.ksGeschuetz.vorschauFrei = sentryPlatz(s, sp).has_value();
        sp.zielAnteil = 0.0f;
        s.z_.waffe.laedtNach = false;
        s.z_.waffe.nachladeAnteil = 0.0f;
        s.nachladeRest_ = 0.0f;
        s.wechselZiel_ = -1;
        sp.wechselAnteil = 0.0f;
        s.ausruestungSperre_ = std::max(s.ausruestungSperre_, 2.0f * DT);
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Drohnen starten
    // ---------------------------------------------------------------------------------------------------------------
    static bool starteDrohnen(Spiel& s) {
        const JaegerDrohnenWerte& w = s.werte_->killstreaks.drohnen;
        KsGeschuetzWeltIntern& wi = s.ksGeschuetzWelt_;
        const std::size_t belegt = s.z_.feldKs.geschuetz.drohnen.size() + wi.starts.size();
        const int frei = static_cast<int>(MAX_JAEGER_DROHNEN) - static_cast<int>(belegt);
        const int wunsch = std::clamp(w.anzahl, 1, 3);
        if (frei < wunsch) {
            setzeHinweis(s, KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL);
            return false;
        }
        const int n = wunsch;
        for (int i = 0; i < n; ++i) {
            KsDrohnenStart st;
            st.besitzer = static_cast<std::int8_t>(eigenerPlatz(s));
            st.uhr = static_cast<float>(i) * w.startAbstand;
            st.nummer = i;
            wi.starts.push_back(st);
        }
        s.z_.spieler.ksGeschuetz.hinweis = KS_GESCHUETZ_HINWEIS_KEINER;
        s.ksGeschuetzSpieler_.hinweisRest = 0.0f;
        return true;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Welt-Takt
    // ---------------------------------------------------------------------------------------------------------------
    static void takt(Spiel& s) {
        pflegeSpielerAnzeigen(s);
        KsGeschuetzWelt& welt = s.z_.feldKs.geschuetz;
        KsGeschuetzWeltIntern& wi = s.ksGeschuetzWelt_;
        if (welt.sentries.empty() && welt.drohnen.empty() && wi.starts.empty()) {
            wi.sentries.clear();
            wi.drohnen.clear();
            return;
        }
        // Besitzer weg (Koop: Spieler hat den Raum verlassen): seine Geschütze und Drohnen verschwinden.
        std::erase_if(welt.sentries, [&](const SpielerSentry& se) {
            if (spielerVon(s, se.besitzer)) return false;
            vergissSentry(s, se.id);
            return true;
        });
        std::erase_if(welt.drohnen, [&](const JaegerDrohne& d) {
            if (spielerVon(s, d.besitzer)) return false;
            vergissDrohne(s, d.id);
            return true;
        });
        std::erase_if(wi.starts, [&](const KsDrohnenStart& st) { return spielerVon(s, st.besitzer) == nullptr; });

        starteWartendeDrohnen(s);
        for (std::size_t i = 0; i < welt.sentries.size();) {
            if (bewegeSentry(s, i)) {
                ++i;
            } else {
                vergissSentry(s, welt.sentries[i].id);
                welt.sentries.erase(welt.sentries.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
        for (std::size_t i = 0; i < welt.drohnen.size();) {
            if (bewegeDrohne(s, i)) {
                ++i;
            } else {
                vergissDrohne(s, welt.drohnen[i].id);
                welt.drohnen.erase(welt.drohnen.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }

    // Hinweis-Uhr und Aufstell-Vorschau je Spieler (Solo: z_.spieler; Koop: alle Slots, aktiverSpieler_ = -1).
    static void pflegeSpielerAnzeigen(Spiel& s) {
        auto pflege = [&](SpielerZustand& sp, KsGeschuetzSpielerIntern& in, const Loadout& lo, int platz) {
            if (in.hinweisRest > 0.0f) {
                in.hinweisRest -= DT;
                if (in.hinweisRest <= 0.0f) {
                    in.hinweisRest = 0.0f;
                    sp.ksGeschuetz.hinweis = KS_GESCHUETZ_HINWEIS_KEINER;
                }
            }
            // Ammar (29.11.2026): Kein Bodenring solange das Geschütz nur bereit ist! Erst im aktiven Aufstell-Modus
            // (sentryVorschau == true nach Druck der Killserien-Taste) wird die Platzprüfung live aktualisiert.
            if (sp.ksGeschuetz.sentryVorschau) {
                bool bereit = false;
                for (int k = 0; k < KILLSTREAK_PLAETZE; ++k) {
                    if (lo.killstreaks[static_cast<std::size_t>(k)] == KillstreakArt::SpielerSentry &&
                        (sp.streakBereitMaske & (1u << k)) != 0u) {
                        bereit = true;
                    }
                }
                const bool gueltig = bereit && !sp.tot && !sp.amBodenLiegt && !sp.ausgeblutet && sp.empRest <= 0.0f &&
                                     !sp.ksJuggernaut.anzugAktiv && !hatEigenesGeschuetz(s, platz);
                if (!gueltig) {
                    sp.ksGeschuetz.sentryVorschau = false;
                    sp.ksGeschuetz.vorschauFrei = false;
                } else {
                    sp.ksGeschuetz.vorschauFrei = sentryPlatz(s, sp).has_value();
                }
            } else {
                sp.ksGeschuetz.vorschauFrei = false;
            }
        };
        if (!s.koopAktiv_) {
            pflege(s.z_.spieler, s.ksGeschuetzSpieler_, s.loadout_, 0);
            return;
        }
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            Spiel::SpielerSlot& sl = s.slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt) continue;
            pflege(sl.spieler, sl.ksGeschuetz, sl.loadout, p);
        }
    }

    static void starteWartendeDrohnen(Spiel& s) {
        KsGeschuetzWeltIntern& wi = s.ksGeschuetzWelt_;
        KsGeschuetzWelt& welt = s.z_.feldKs.geschuetz;
        for (std::size_t i = 0; i < wi.starts.size();) {
            KsDrohnenStart& st = wi.starts[i];
            st.uhr -= DT;
            if (st.uhr > 0.0f) {
                ++i;
                continue;
            }
            const KsDrohnenStart start = st;
            wi.starts.erase(wi.starts.begin() + static_cast<std::ptrdiff_t>(i));
            const SpielerZustand* sp = spielerVon(s, start.besitzer);
            if (!sp || welt.drohnen.size() >= MAX_JAEGER_DROHNEN) continue;
            const Vec3 vorn{std::sin(sp->gier), 0.0f, std::cos(sp->gier)};
            const Vec3 rechts{-vorn.z, 0.0f, vorn.x};
            const float seite = start.nummer == 0 ? 0.0f : (start.nummer == 1 ? 0.45f : -0.45f);
            const Vec3 schulter = sp->ort + Vec3{0.0f, std::max(sp->augenhoehe - 0.2f, 0.7f), 0.0f};
            Vec3 ort = schulter + rechts * seite;
            if (!frei(s, schulter, ort, true)) ort = schulter;
            JaegerDrohne d;
            d.id = neueId(s);
            d.besitzer = start.besitzer;
            d.ort = ort;
            d.tempo = OBEN * 2.2f + vorn * 2.5f + rechts * (seite * 3.0f); // drinnen nicht gleich an die Decke
            d.phase = JAEGER_PHASE_START;
            welt.drohnen.push_back(d);
            KsDrohneIntern& di = drohneIntern(s, d.id);
            di = KsDrohneIntern{};
            di.id = d.id;
            di.merkOrt = ort;
            di.summUhr = 0.1f * static_cast<float>(start.nummer);
            meldeFuer(s, EreignisArt::JaegerDrohneStart, ort, start.besitzer);
        }
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Geschütz: zielen, schießen, ablaufen, kaputtgehen. false = Geschütz ist weg.
    // ---------------------------------------------------------------------------------------------------------------
    static bool bewegeSentry(Spiel& s, std::size_t i) {
        SpielerSentry& se = s.z_.feldKs.geschuetz.sentries[i];
        KsSentryIntern& si = sentryIntern(s, se.id);
        const SpielerSentryWerte& w = s.werte_->killstreaks.sentry;
        se.muendungsfeuer = std::max(se.muendungsfeuer - DT / 0.06f, 0.0f);

        if (se.gesundheit <= 0.0f) {
            // Von Gegnern zerstört: kleine Explosion (nur Effekt, kein Schaden).
            const Vec3 mitte = se.ort + Vec3{0.0f, 0.55f * SENTRY_HOEHE, 0.0f};
            s.z_.explosionen.push_back({mitte, 2.2f, 0.0f});
            meldeFuer(s, EreignisArt::Explosion, mitte, -1, 2.2f, EXPLOSION_GRANATE);
            meldeFuer(s, EreignisArt::SpielerSentryKaputt, mitte, se.besitzer, 1.0f, 1);
            return false;
        }
        if (se.aufbauAnteil < 1.0f) {
            se.aufbauAnteil = std::min(se.aufbauAnteil + DT / std::max(w.aufbauZeit, 0.05f), 1.0f);
            se.zielGegner = -1;
            return true;
        }
        se.rest -= DT;
        if (se.rest <= 0.0f || se.munition <= 0) {
            se.rest = std::max(se.rest, 0.0f);
            meldeFuer(s, EreignisArt::SpielerSentryKaputt, se.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f},
                      se.besitzer, 1.0f, 2);
            return false;
        }

        const Vec3 muendung = se.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f};
        auto zielTaugt = [&](int idx) {
            if (idx < 0 || static_cast<std::size_t>(idx) >= s.z_.soldaten.size()) return false;
            const SoldatZustand& g = s.z_.soldaten[static_cast<std::size_t>(idx)];
            if (!g.lebt || g.puppe) return false;
            const Vec3 b = gegnerBrust(g);
            return laenge(b - muendung) <= w.reichweite && s.sichtFrei(muendung, b);
        };

        // Ziel: alle 0,25 s neu wählen (das nächste sichtbare), sonst halten, solange es gültig ist.
        si.zielUhr -= DT;
        const bool zielGut = zielTaugt(se.zielGegner);
        if (!zielGut || si.zielUhr <= 0.0f) {
            si.zielUhr = 0.25f;
            int bester = -1;
            float besteD = w.reichweite + 1.0f;
            for (std::size_t k = 0; k < s.z_.soldaten.size(); ++k) {
                const SoldatZustand& g = s.z_.soldaten[k];
                if (!g.lebt || g.puppe) continue;
                float d = laenge(gegnerBrust(g) - muendung);
                if (d > w.reichweite) continue;
                if (static_cast<int>(k) == se.zielGegner) d -= 3.0f; // beim alten Ziel bleiben (kein Zappeln)
                if (d >= besteD) continue;
                if (!s.sichtFrei(muendung, gegnerBrust(g))) continue;
                bester = static_cast<int>(k);
                besteD = d;
            }
            if (bester != se.zielGegner && bester >= 0) {
                meldeFuer(s, EreignisArt::SpielerSentryZiel, muendung, se.besitzer, 1.0f, bester);
            }
            se.zielGegner = static_cast<std::int16_t>(bester);
        }

        if (se.zielGegner < 0) {
            // Ohne Ziel: langsam umherschauen (Wache).
            se.neigung = naehere(se.neigung, 0.0f, 1.2f * DT);
            se.gier += 0.55f * DT * std::sin(0.4f * se.rest);
            si.schussUhr = std::max(si.schussUhr, 0.0f);
            return true;
        }

        const Vec3 zielPunkt = gegnerBrust(s.z_.soldaten[static_cast<std::size_t>(se.zielGegner)]);
        const Vec3 zu = zielPunkt - muendung;
        const float zielGier = std::atan2(zu.x, zu.z);
        const float flach = std::max(laenge(waagerecht(zu)), 0.05f);
        const float zielNeig = std::clamp(std::atan2(zu.y, flach), -0.75f, 0.75f);
        const float dreh = gradZuBogen(w.schwenkTempo) * DT;
        const float fehltGier = winkelUnterschied(se.gier, zielGier);
        se.gier += std::clamp(fehltGier, -dreh, dreh);
        se.neigung = naehere(se.neigung, zielNeig, dreh);
        const bool ausgerichtet = std::fabs(winkelUnterschied(se.gier, zielGier)) < 0.06f &&
                                  std::fabs(se.neigung - zielNeig) < 0.08f;
        if (!ausgerichtet) {
            si.schussUhr = std::max(si.schussUhr, 0.0f);
            return true;
        }
        si.schussUhr -= DT;
        const float abstand = 60.0f / std::max(w.feuerrate, 1.0f);
        while (si.schussUhr <= 0.0f && se.munition > 0) {
            si.schussUhr += abstand;
            schiesseSentry(s, se, muendung);
        }
        return true;
    }

    // Ein Schuss des Geschützes: eigener Strahl (Wand hält ihn auf, Spieler werden nie getroffen).
    static void schiesseSentry(Spiel& s, SpielerSentry& se, Vec3 muendung) {
        const SpielerSentryWerte& w = s.werte_->killstreaks.sentry;
        const float streu = gradZuBogen(w.streuung) * std::sqrt(s.zufall_.einheit());
        const float um = 2.0f * PI * s.zufall_.einheit();
        const Vec3 dir = blickrichtung(se.gier + streu * std::cos(um), se.neigung + streu * std::sin(um));
        const float weite = w.reichweite + 8.0f;
        const StrahlTreffer wand = s.physik_.strahl(muendung, dir, weite);
        const float wandD = wand.getroffen ? wand.entfernung : weite;

        // Erster Gegner (Körperteil oder Schild) auf der Bahn
        int bester = -1, teil = -1;
        bool schild = false;
        float besteD = wandD;
        for (std::size_t k = 0; k < s.z_.soldaten.size(); ++k) {
            const SoldatZustand& g = s.z_.soldaten[k];
            if (!g.lebt || g.puppe) continue;
            const bool vex = g.typ == GegnerTyp::KommandantVex;
            const float skala = vex ? std::max(1.0f, g.figur.fuelle) : 1.0f;
            const Vec3 mitte = g.figur.pos + Vec3{0.0f, 0.95f * skala, 0.0f};
            const float entlang = skalar(mitte - muendung, dir);
            if (entlang < -2.5f * skala || laenge(mitte - (muendung + dir * entlang)) > 2.2f * skala) continue;
            const FigurPose pose = berechnePose(g.figur);
            const bool helmWeg = g.typ == GegnerTyp::Juggernaut && !g.helm;
            for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
                const FigurTeil& ft = pose[static_cast<std::size_t>(t)];
                if (ft.art == TeilArt::Waffe || (helmWeg && ft.art == TeilArt::Helm)) continue;
                const float d = strahlTrifftQuader(muendung, dir, ksTrefferQuader(ft));
                if (d >= 0.0f && d < besteD) {
                    besteD = d;
                    bester = static_cast<int>(k);
                    teil = t;
                    schild = false;
                }
            }
            if (g.typ == GegnerTyp::Schildtraeger) {
                const SchildGeometrie sg = berechneSchild(g.figur, g.schildOffen);
                // Wie verfolgeKugel: Das Glas-Sichtfenster hält nur, solange es ganz ist.
                const std::array<Mat4, 5> teile = {sg.platteUnten, sg.platteOben, sg.platteLinks, sg.platteRechts,
                                                   sg.fenster};
                const std::size_t anzahl = g.schildFenster ? 5u : 4u;
                for (std::size_t m = 0; m < anzahl; ++m) {
                    const float d = strahlTrifftQuader(muendung, dir, teile[m]);
                    if (d >= 0.0f && d < besteD) {
                        besteD = d;
                        bester = static_cast<int>(k);
                        schild = true;
                    }
                }
            }
        }

        const Spiel::SpielerKontextWechsel kontext(s, se.besitzer);
        const Spiel::QuellenWahl quelle(s.quelle_, {KillQuelle::Killstreak, static_cast<int>(KillstreakArt::SpielerSentry)});
        Vec3 ende = muendung + dir * wandD;
        if (bester >= 0 && schild) {
            ende = muendung + dir * besteD;
            s.meldeEinschlag(EreignisArt::Einschlag, ende, dir * -1.0f, dir, 0.7f, 0.0f);
            s.melde(EreignisArt::SchildTreffer, ende);
        } else if (bester >= 0) {
            ende = muendung + dir * besteD;
            treffeGegner(s, static_cast<std::size_t>(bester), teil, ende, dir, w.schaden);
        } else if (wand.getroffen) {
            s.meldeEinschlag(EreignisArt::Einschlag, wand.ort, wand.normale, dir, 0.8f, 0.0f);
        }
        const Vec3 lauf = blickrichtung(se.gier, se.neigung);
        const Vec3 spitze = muendung + lauf * 0.6f;
        s.z_.spuren.push_back({spitze, ende, 0.0f, true});
        --se.munition;
        se.muendungsfeuer = 1.0f;
        s.melde(EreignisArt::SpielerSentrySchuss, spitze);
        s.ereignisse_.back().richtung = dir;
        s.ereignisse_.back().spieler = se.besitzer;
        s.geraeusch(muendung, s.werte_->wahrnehmung.hoerweiteSchuss * 0.75f, true);
    }

    // Schaden einer Geschütz-Kugel (läuft im Kontext des Besitzers mit KillQuelle::Killstreak). Die Rüstung wirkt wie
    // bei einer normalen Kugel ohne Spezialmunition; das Geschütz zielt auf den Körper (keine Kopfschuss-Boni).
    // Treffer-Marken und Treffer-Töne des Besitzers bleiben still; nur ein Kill wird ihm angezeigt.
    static void treffeGegner(Spiel& s, std::size_t nummer, int teil, Vec3 ort, Vec3 dir, float schaden) {
        const SoldatZustand& g = s.z_.soldaten[nummer];
        const TeilArt art = static_cast<TeilArt>(teil);
        const bool kopf = art == TeilArt::Kopf || art == TeilArt::Helm;
        const bool koerper = art == TeilArt::Brust || art == TeilArt::Huefte;
        float schutz = 1.0f;
        bool panzer = false;
        const Werte& w = *s.werte_;
        if (istSchwerGepanzert(g.typ)) {
            const bool jugg = g.typ == GegnerTyp::Juggernaut;
            const float pf = jugg ? w.juggernaut.panzerFaktor : w.gepanzerter.panzerFaktor;
            if (koerper || (kopf && g.helm)) {
                schutz = pf;
                panzer = true;
            } else if (jugg && !kopf) {
                schutz = std::min(w.juggernaut.gliederFaktor, 1.0f);
                panzer = true;
            }
        } else if (g.typ == GegnerTyp::Pyromane && koerper) {
            schutz = w.pyromane.panzerFaktor;
            panzer = true;
        } else if (g.typ == GegnerTyp::KommandantVex) {
            schutz = koerper ? w.kommandantVex.panzerFaktor : (kopf ? 1.0f : std::min(w.kommandantVex.gliederFaktor, 1.0f));
            panzer = !kopf;
        } else if (g.gepanzert && (kopf || koerper)) {
            schutz = w.puppe.panzerFaktor;
            panzer = true;
        }
        const float zone = (kopf || koerper) ? 1.0f : 0.85f;
        // Kopftreffer zählen als Körpertreffer (das Geschütz bekommt keine Kopfschuss-Medaillen und -XP).
        const int teilFuerSchaden = kopf ? static_cast<int>(TeilArt::Brust) : teil;

        AnzeigeZustand& anz = s.z_.anzeige;
        const float marke = anz.trefferMarke;
        const bool markeKopf = anz.trefferMarkeKopf, markeKill = anz.trefferMarkeKill, markePanzer = anz.trefferMarkePanzer;
        const std::size_t evVorher = s.ereignisse_.size();
        // Ammar (Welle 2): „Der Phantom soll sich bei Geschütz-Treffer nicht zum Besitzer teleportieren.“ Ein
        // Kugeltreffer löst in schadeSoldat seinen Teleport-Konter aus; der ist gesperrt, solange teleportSperre > 0.
        // Darum die Sperre nur für diesen einen Treffer setzen und danach unverändert zurückstellen.
        // (Drohnen-Explosionen sind TrefferArt::Explosion und lösen den Konter ohnehin nicht aus.)
        const bool phantom = g.typ == GegnerTyp::Phantom;
        const float sperreVorher = s.soldaten_[nummer].teleportSperre;
        if (phantom) s.soldaten_[nummer].teleportSperre = std::max(sperreVorher, 1.0f);
        s.schadeSoldat(nummer, schaden * zone * schutz, teilFuerSchaden, ort, dir * (KUGEL_STOSS * 0.8f),
                       Spiel::TrefferArt::Kugel, panzer);
        if (phantom) s.soldaten_[nummer].teleportSperre = sperreVorher; // neu holen: der Vektor könnte gewachsen sein
        const bool kill = !s.z_.soldaten[nummer].lebt;
        if (!kill) {
            anz.trefferMarke = marke;
            anz.trefferMarkeKopf = markeKopf;
            anz.trefferMarkeKill = markeKill;
            anz.trefferMarkePanzer = markePanzer;
        }
        // Treffer-Ticks des Besitzers weglassen (er steht oft woanders; der Kill-Ton bleibt).
        for (std::size_t k = s.ereignisse_.size(); k-- > evVorher;) {
            const EreignisArt a = s.ereignisse_[k].art;
            if (a == EreignisArt::TrefferKoerper || a == EreignisArt::TrefferKopf) {
                s.ereignisse_.erase(s.ereignisse_.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Gegner schießen auf ein Geschütz (aus gegnerSchiesst; Kontext = der Spieler, den der Gegner gerade bekämpft).
    // ---------------------------------------------------------------------------------------------------------------
    static bool gegnerSchuss(Spiel& s, std::size_t nummer, float versatz) {
        KsGeschuetzWelt& welt = s.z_.feldKs.geschuetz;
        if (welt.sentries.empty() || nummer >= s.z_.soldaten.size()) return false;
        SoldatZustand& g = s.z_.soldaten[nummer];
        if (g.typ == GegnerTyp::KommandantVex || !g.lebt) return false;
        const SpielerSentryWerte& w = s.werte_->killstreaks.sentry;
        Figur& f = g.figur;
        const FigurPose pose = berechnePose(f);
        const Vec3 muendung = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Waffe)].welt, {0.0f, 0.0f, 0.5f});

        // Nächstes Geschütz vor dem Gegner (höchstens ±60° neben seiner Blickrichtung), in Reichweite und Sicht.
        int bestes = -1;
        float besteD = w.gegnerReichweite;
        for (std::size_t i = 0; i < welt.sentries.size(); ++i) {
            const SpielerSentry& se = welt.sentries[i];
            if (se.gesundheit <= 0.0f) continue;
            const Vec3 mitte = se.ort + Vec3{0.0f, 0.6f * SENTRY_HOEHE, 0.0f};
            const float d = laenge(mitte - muendung);
            if (d >= besteD) continue;
            if (std::fabs(winkelUnterschied(f.richtung, gierZu(f.pos, se.ort))) > gradZuBogen(60.0f)) continue;
            if (!s.sichtFrei(muendung, mitte)) continue;
            bestes = static_cast<int>(i);
            besteD = d;
        }
        if (bestes < 0) return false;

        // Lieber auf den Spieler, wenn der frei zu sehen und nicht weiter weg ist.
        const SpielerZustand& sp = s.z_.spieler;
        const bool spielerDa = !sp.tot && !sp.amBodenLiegt && !sp.ausgeblutet;
        if (spielerDa) {
            const Vec3 brust = sp.ort + Vec3{0.0f, sp.augenhoehe * 0.7f, 0.0f};
            const Vec3 kopf = sp.ort + Vec3{0.0f, sp.augenhoehe, 0.0f};
            const bool spielerSichtbar = s.sichtFrei(muendung, brust) || s.sichtFrei(muendung, kopf);
            if (spielerSichtbar) {
                if (besteD > 0.85f * laenge(brust - muendung)) return false;
                if (s.zufall_.einheit() >= 0.6f) return false;
            }
        }

        SpielerSentry& se = welt.sentries[static_cast<std::size_t>(bestes)];
        const Vec3 mitte = se.ort + Vec3{0.0f, 0.6f * SENTRY_HOEHE, 0.0f};
        f.richtung = gierZu(f.pos, se.ort);

        // Schaden und Klang je Gegnertyp (wie in gegnerSchiesst)
        const Werte& wv = *s.werte_;
        float schaden = wv.soldat.schaden;
        EreignisArt klang = EreignisArt::GegnerSchuss;
        switch (g.typ) {
        case GegnerTyp::Stuermer:
            schaden = wv.stuermer.schaden * static_cast<float>(std::max(wv.stuermer.kugeln, 1)) * 0.5f;
            klang = EreignisArt::GegnerSchrot;
            break;
        case GegnerTyp::Sniper:
            schaden = wv.sniper.schaden;
            klang = EreignisArt::GegnerSniper;
            break;
        case GegnerTyp::Gepanzerter:
            schaden = wv.gepanzerter.schaden;
            klang = EreignisArt::GegnerMg;
            break;
        case GegnerTyp::Juggernaut:
            schaden = wv.juggernaut.schaden;
            klang = EreignisArt::GegnerLmg;
            break;
        case GegnerTyp::Infiltrator:
            schaden = wv.infiltrator.schaden;
            klang = EreignisArt::GegnerMp;
            break;
        case GegnerTyp::Schildtraeger:
            schaden = wv.schildtraeger.schaden;
            klang = EreignisArt::GegnerPistole;
            break;
        case GegnerTyp::Pyromane:
            schaden = wv.pyromane.reserveSchaden;
            klang = EreignisArt::GegnerPistole;
            break;
        case GegnerTyp::Techniker:
            schaden = wv.techniker.schaden;
            break;
        default:
            break;
        }
        const float chance = mische(w.gegnerTrefferNah, w.gegnerTrefferFern,
                                    std::clamp((besteD - 10.0f) / std::max(w.gegnerReichweite - 10.0f, 1.0f), 0.0f, 1.0f));
        Vec3 ende = mitte;
        const Vec3 dir = normiert(mitte - muendung);
        if (s.zufall_.einheit() < chance) {
            se.gesundheit -= schaden;
            ende = mitte + Vec3{s.zufall_.bereich(-0.12f, 0.12f), s.zufall_.bereich(-0.2f, 0.2f), 0.0f};
            s.meldeEinschlag(EreignisArt::Einschlag, ende, dir * -1.0f, dir, 0.7f, versatz);
        } else {
            const Vec3 seite = seitlich(dir);
            const float ab = s.zufall_.bereich(0.4f, 1.0f) * (s.zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f);
            const Vec3 r = normiert(mitte + seite * ab + Vec3{0.0f, s.zufall_.bereich(-0.3f, 0.5f), 0.0f} - muendung);
            const StrahlTreffer t = s.physik_.strahl(muendung, r, 150.0f);
            ende = t.getroffen ? t.ort : muendung + r * 150.0f;
            if (t.getroffen) s.meldeEinschlag(EreignisArt::Einschlag, ende, t.normale, r, 0.6f, versatz);
        }
        s.z_.spuren.push_back({muendung, ende, 0.0f, false});
        s.melde(klang, muendung, 1.0f, versatz);
        return true;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Jäger-Drohnen
    // ---------------------------------------------------------------------------------------------------------------
    static float zielPrioritaet(const Spiel& s, std::size_t k) {
        const JaegerDrohnenWerte& w = s.werte_->killstreaks.drohnen;
        const SoldatZustand& g = s.z_.soldaten[k];
        const WellenZustand& wz = s.z_.wellen;
        float p = 1.0f;
        if (wz.auftragAktiv && wz.auftragArt == MiniAuftragArt::Hvt && wz.auftragZielIndex == static_cast<int>(k)) {
            p = std::max(p, w.prioHvt);
        }
        if (g.typ == GegnerTyp::Sniper) p = std::max(p, w.prioSniper);
        if (g.typ == GegnerTyp::Grenadier) p = std::max(p, w.prioGrenadier);
        if (istBossGegner(g.typ)) p = std::max(p, w.prioBoss);
        int nachbarn = 0;
        for (std::size_t j = 0; j < s.z_.soldaten.size(); ++j) {
            const SoldatZustand& o = s.z_.soldaten[j];
            if (j == k || !o.lebt || o.puppe) continue;
            if (laenge(o.figur.pos - g.figur.pos) <= w.sprengRadius) ++nachbarn;
        }
        if (nachbarn >= 2) p = std::max(p, w.prioGruppe);
        return p;
    }

    // Wählt für Drohne i das wichtigste erreichbare Ziel. Ziele anderer Drohnen kommen erst dran, wenn es kein freies
    // mehr gibt („jede Drohne nimmt möglichst ein anderes Ziel“). -1 = kein Ziel.
    static int waehleZiel(Spiel& s, std::size_t i) {
        const JaegerDrohnenWerte& w = s.werte_->killstreaks.drohnen;
        const KsGeschuetzWelt& welt = s.z_.feldKs.geschuetz;
        const JaegerDrohne& d = welt.drohnen[i];
        struct Kandidat {
            float wert = 0.0f;
            int index = -1;
        };
        std::vector<Kandidat> liste;
        for (std::size_t k = 0; k < s.z_.soldaten.size(); ++k) {
            const SoldatZustand& g = s.z_.soldaten[k];
            if (!g.lebt || g.puppe) continue;
            const float dist = laenge(gegnerBrust(g) - d.ort);
            if (dist > w.suchRadius) continue;
            bool vergeben = false;
            for (std::size_t j = 0; j < welt.drohnen.size(); ++j) {
                if (j != i && welt.drohnen[j].zielGegner == static_cast<int>(k)) vergeben = true;
            }
            const float wert = (vergeben ? 0.0f : 1.0e6f) + zielPrioritaet(s, k) * 1000.0f - dist;
            liste.push_back({wert, static_cast<int>(k)});
        }
        std::sort(liste.begin(), liste.end(), [](const Kandidat& a, const Kandidat& b) {
            return a.wert != b.wert ? a.wert > b.wert : a.index < b.index;
        });
        int geprueft = 0;
        for (const Kandidat& kd : liste) {
            if (++geprueft > 8) break;
            const SoldatZustand& g = s.z_.soldaten[static_cast<std::size_t>(kd.index)];
            if (freiBreit(s, d.ort, gegnerBrust(g), JAEGER_RADIUS)) return kd.index;
            // Über die Lauffläche erreichbar?
            const auto von = s.nav_.naechsterPunkt(d.ort - Vec3{0.0f, w.flugHoehe, 0.0f}, 3.0f, true);
            const auto nach = s.nav_.naechsterPunkt(g.figur.pos, 3.0f, true);
            if (von && nach && !s.nav_.weg(*von, *nach, false, true).empty()) return kd.index;
        }
        return -1;
    }

    // Plant den Weg über die Lauffläche zu `zielBoden` (Ecken ohne Flughöhe).
    static void planeWeg(Spiel& s, const JaegerDrohne& d, KsDrohneIntern& di, Vec3 zielBoden) {
        const float flug = s.werte_->killstreaks.drohnen.flugHoehe;
        di.weg.clear();
        di.wegStufe = 0;
        di.wegZiel = zielBoden;
        di.wegUhr = 0.45f;
        const auto von = s.nav_.naechsterPunkt(d.ort - Vec3{0.0f, flug, 0.0f}, 3.0f, true);
        const auto nach = s.nav_.naechsterPunkt(zielBoden, 3.0f, true);
        if (!von || !nach) return;
        di.weg = s.nav_.weg(*von, *nach, false, true);
        if (di.weg.size() > 1) di.wegStufe = 1; // die erste Ecke ist der Startpunkt selbst
    }

    // Wohin die Drohne als Nächstes fliegt, um `zielPunkt` (Luft) bzw. `zielBoden` (Lauffläche) zu erreichen.
    static Vec3 naechsterWegpunkt(Spiel& s, JaegerDrohne& d, KsDrohneIntern& di, Vec3 zielPunkt, Vec3 zielBoden) {
        if (freiBreit(s, d.ort, zielPunkt, JAEGER_RADIUS)) {
            di.weg.clear();
            return zielPunkt;
        }
        const float flug = s.werte_->killstreaks.drohnen.flugHoehe;
        di.wegUhr -= DT;
        if (di.weg.empty() || di.wegUhr <= 0.0f || laenge(zielBoden - di.wegZiel) > 1.5f) planeWeg(s, d, di, zielBoden);
        if (di.weg.empty()) return zielPunkt; // kein Weg: geradeaus (gleitet an Wänden entlang)
        const Vec3 h{0.0f, flug, 0.0f};
        while (di.wegStufe < di.weg.size()) {
            const Vec3 p = di.weg[di.wegStufe] + h;
            if (abstandWaagerecht(d.ort, p) < 0.6f && std::fabs(d.ort.y - p.y) < 1.4f) {
                ++di.wegStufe;
            } else {
                break;
            }
        }
        if (di.wegStufe >= di.weg.size()) return zielPunkt;
        // Abkürzen: die weiteste Ecke, die man frei sieht (höchstens 4 voraus).
        std::size_t beste = di.wegStufe;
        for (std::size_t k = di.wegStufe + 1; k < di.weg.size() && k <= di.wegStufe + 4; ++k) {
            if (freiBreit(s, d.ort, di.weg[k] + h, JAEGER_RADIUS)) {
                beste = k;
            } else {
                break;
            }
        }
        di.wegStufe = beste;
        return di.weg[beste] + h;
    }

    // Bewegt einen Punkt mit Radius JAEGER_RADIUS und gleitet an Wänden entlang (nie hinein).
    static Vec3 bewegeMitKollision(const Spiel& s, Vec3 ort, Vec3& tempo) {
        Vec3 schritt = tempo * DT;
        for (int versuch = 0; versuch < 3; ++versuch) {
            const float l = laenge(schritt);
            if (l < 1.0e-5f) return ort;
            const Vec3 dir = schritt * (1.0f / l);
            const StrahlTreffer t = s.physik_.strahl(ort, dir, l + JAEGER_RADIUS, true);
            if (!t.getroffen) return ort + schritt;
            const float weg = std::max(t.entfernung - JAEGER_RADIUS, 0.0f);
            ort = ort + dir * weg;
            Vec3 n = t.normale;
            if (laenge(n) < 0.5f) n = dir * -1.0f;
            n = normiert(n);
            Vec3 rest = schritt * (1.0f - weg / l);
            rest = rest - n * skalar(rest, n);
            const float tn = skalar(tempo, n);
            if (tn < 0.0f) tempo = tempo - n * tn;
            schritt = rest;
        }
        return ort;
    }

    static void sprengeDrohne(Spiel& s, const JaegerDrohne& d) {
        const JaegerDrohnenWerte& w = s.werte_->killstreaks.drohnen;
        const Spiel::SpielerKontextWechsel kontext(s, d.besitzer);
        const Spiel::QuellenWahl quelle(s.quelle_, {KillQuelle::Killstreak, static_cast<int>(KillstreakArt::JaegerDrohnen)});
        const std::size_t evVorher = s.ereignisse_.size();
        s.explodiere(d.ort, w.sprengRadius, w.sprengSchaden, 0.0f, false);
        for (std::size_t k = evVorher; k < s.ereignisse_.size(); ++k) {
            if (s.ereignisse_[k].art == EreignisArt::Explosion) {
                s.ereignisse_[k].wert = EXPLOSION_JAEGERDROHNE;
                s.ereignisse_[k].spieler = d.besitzer;
                break;
            }
        }
        meldeFuer(s, EreignisArt::JaegerDrohneExplosion, d.ort, d.besitzer, w.sprengRadius);
    }

    // false = Drohne ist weg (explodiert).
    static bool bewegeDrohne(Spiel& s, std::size_t i) {
        KsGeschuetzWelt& welt = s.z_.feldKs.geschuetz;
        JaegerDrohne& d = welt.drohnen[i];
        KsDrohneIntern& di = drohneIntern(s, d.id);
        const JaegerDrohnenWerte& w = s.werte_->killstreaks.drohnen;
        d.alter += DT;

        // Ziel prüfen (Plätze in z_.soldaten werden wiederverwendet)
        if (d.zielGegner >= 0) {
            const std::size_t k = static_cast<std::size_t>(d.zielGegner);
            if (k >= s.z_.soldaten.size() || !s.z_.soldaten[k].lebt) {
                d.zielGegner = -1;
                di.weg.clear();
                di.suchUhr = 0.0f;
            }
        }
        if (d.alter >= w.lebensdauer) {
            sprengeDrohne(s, d); // Selbstzerstörung
            return false;
        }

        // Zünder: Das Ziel ist nah (zuender_abstand). Andere Gegner zünden sie nur, wenn sie direkt hineinfliegt
        // (sonst verpufft eine Drohne für den Sniper am ersten Soldaten, an dem sie vorbeifliegt).
        for (std::size_t k = 0; k < s.z_.soldaten.size(); ++k) {
            const SoldatZustand& g = s.z_.soldaten[k];
            if (!g.lebt || g.puppe) continue;
            const float extra = g.typ == GegnerTyp::KommandantVex ? 0.6f * std::max(1.0f, g.figur.fuelle) : 0.0f;
            const float zuender = static_cast<int>(k) == d.zielGegner ? w.zuenderAbstand : 0.55f;
            const Vec3 brust = gegnerBrust(g);
            if (laenge(brust - d.ort) <= zuender + extra && frei(s, d.ort, brust)) {
                sprengeDrohne(s, d);
                return false;
            }
        }

        const SpielerZustand* besitzer = spielerVon(s, d.besitzer);
        if (d.phase == JAEGER_PHASE_START) {
            if (d.alter >= 0.45f) d.phase = JAEGER_PHASE_SUCHE;
            d.ort = bewegeMitKollision(s, d.ort, d.tempo);
            d.tempo = d.tempo * (1.0f - 1.5f * DT);
            summen(s, d, di);
            return true;
        }

        if (d.zielGegner < 0) {
            di.suchUhr -= DT;
            if (di.suchUhr <= 0.0f) {
                di.suchUhr = 0.3f;
                const int ziel = waehleZiel(s, i);
                if (ziel >= 0) {
                    d.zielGegner = static_cast<std::int16_t>(ziel);
                    d.phase = JAEGER_PHASE_ANGRIFF;
                    di.weg.clear();
                    di.stauZeit = 0.0f;
                    di.merkOrt = d.ort;
                    di.merkUhr = 0.0f;
                    meldeFuer(s, EreignisArt::JaegerDrohneZiel, d.ort, d.besitzer, 1.0f, ziel);
                }
            }
        }
        if (d.zielGegner < 0) d.phase = JAEGER_PHASE_SUCHE;

        Vec3 wunsch = d.ort;
        float tempoMax = w.tempo;
        if (d.zielGegner >= 0) {
            const SoldatZustand& g = s.z_.soldaten[static_cast<std::size_t>(d.zielGegner)];
            wunsch = naechsterWegpunkt(s, d, di, gegnerBrust(g), g.figur.pos);
        } else if (besitzer) {
            // Ohne Ziel: über dem Besitzer kreisen und weitersuchen.
            const float w0 = static_cast<float>(d.id % 7) * 0.9f + d.alter * 0.9f;
            const Vec3 kreis = besitzer->ort + Vec3{std::sin(w0) * 1.6f, 2.3f, std::cos(w0) * 1.6f};
            const Vec3 ziel = frei(s, besitzer->ort + Vec3{0.0f, 1.2f, 0.0f}, kreis, true)
                                  ? kreis
                                  : besitzer->ort + Vec3{0.0f, std::min(2.0f, besitzer->augenhoehe + 0.3f), 0.0f};
            wunsch = naechsterWegpunkt(s, d, di, ziel, besitzer->ort);
            tempoMax = std::min(w.tempo, 6.0f);
        }

        // Steuern: weich zum Wunsch-Tempo, langsamer kurz vor dem Kreis-Punkt.
        const Vec3 zu = wunsch - d.ort;
        const float l = laenge(zu);
        Vec3 sollTempo{};
        if (l > 0.02f) {
            const float v = d.zielGegner >= 0 ? tempoMax : std::min(tempoMax, 2.5f * l);
            sollTempo = zu * (v / l);
        }
        d.tempo = naehere(d.tempo, sollTempo, 45.0f * DT);
        d.ort = bewegeMitKollision(s, d.ort, d.tempo);

        // Fortschritt: Kommt sie mit Ziel 1 s lang kaum voran, neu planen; nach 4 s: Selbstzerstörung.
        di.merkUhr += DT;
        if (di.merkUhr >= 1.0f) {
            const float bewegt = laenge(d.ort - di.merkOrt);
            if (d.zielGegner >= 0 && bewegt < 0.6f) {
                di.stauZeit += di.merkUhr;
                di.weg.clear();
                d.tempo = d.tempo + OBEN * 2.0f;
            } else {
                di.stauZeit = 0.0f;
            }
            di.merkUhr = 0.0f;
            di.merkOrt = d.ort;
            if (di.stauZeit >= 4.0f) {
                sprengeDrohne(s, d);
                return false;
            }
        }
        summen(s, d, di);
        return true;
    }

    // Propeller-Summen: kein Ton-Takt im Kern, darum ein leises Ereignis alle 0,5 s (alle hören es räumlich).
    static void summen(Spiel& s, const JaegerDrohne& d, KsDrohneIntern& di) {
        di.summUhr -= DT;
        if (di.summUhr > 0.0f) return;
        di.summUhr = 0.5f;
        meldeFuer(s, EreignisArt::JaegerDrohneZiel, d.ort, -1, 0.0f, d.zielGegner);
    }
};

bool Spiel::ksGeschuetzAktiviere(KillstreakArt art, int platz) {
    (void)platz;
    if (!karte_.wellen || z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return false;
    if (art == KillstreakArt::SpielerSentry) return KsGeschuetzLogik::starteAufstellen(*this);
    if (art == KillstreakArt::JaegerDrohnen) return KsGeschuetzLogik::starteDrohnen(*this);
    return false;
}

bool Spiel::ksGeschuetzZielen(const Eingabe& e) {
    if (!karte_.wellen) return false;
    return KsGeschuetzLogik::bedieneAufstellen(*this, e);
}

void Spiel::ksGeschuetzClientVorhersage(const Eingabe& e) {
    if (!karte_.wellen) return;
    KsGeschuetzLogik::clientVorhersage(*this, e);
}

void Spiel::ksGeschuetzWeltTakt() {
    if (!karte_.wellen) return;
    KsGeschuetzLogik::takt(*this);
}

bool Spiel::ksGeschuetzGegnerSchuss(std::size_t gegner, float versatz) {
    return KsGeschuetzLogik::gegnerSchuss(*this, gegner, versatz);
}

// ---------------------------------------------------------------------------------------------------------------------
// Netz (Protokoll v14). Format gehört der Gruppe; schreibe/lese immer zusammen ändern.
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t ksGeschuetzMitspielerBits(const KsGeschuetzSpieler& s) {
    return static_cast<std::uint8_t>(s.sentryVorschau ? 1u : 0u);
}

bool hatKsGeschuetzSpieler(const KsGeschuetzSpieler& s) {
    return s.sentryVorschau || s.vorschauFrei || s.hinweis != KS_GESCHUETZ_HINWEIS_KEINER;
}

void schreibeKsGeschuetzSpieler(Schreiber& w, const KsGeschuetzSpieler& s) {
    w.u8(static_cast<std::uint8_t>((s.sentryVorschau ? 1u : 0u) | (s.vorschauFrei ? 2u : 0u) |
                                   ((static_cast<unsigned>(s.hinweis) & 3u) << 2)));
}

bool leseKsGeschuetzSpieler(Leser& r, KsGeschuetzSpieler& s) {
    s = KsGeschuetzSpieler{};
    std::uint8_t f = 0;
    if (!r.u8(f)) return false;
    s.sentryVorschau = (f & 1u) != 0u;
    s.vorschauFrei = (f & 2u) != 0u;
    s.hinweis = static_cast<std::uint8_t>((f >> 2) & 3u);
    return true;
}

bool hatKsGeschuetzWelt(const KsGeschuetzWelt& w) {
    return !w.sentries.empty() || !w.drohnen.empty();
}

namespace {
std::uint16_t zehntel16(float s) {
    return static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s, 0.0f, 6500.0f) * 10.0f), 0l, 65000l));
}
} // namespace

void schreibeKsGeschuetzWelt(Schreiber& w, const KsGeschuetzWelt& welt) {
    const std::size_t nS = std::min(welt.sentries.size(), MAX_SPIELER_SENTRIES);
    w.u8(static_cast<std::uint8_t>(nS));
    for (std::size_t i = 0; i < nS; ++i) {
        const SpielerSentry& s = welt.sentries[i];
        w.u16(s.id);
        w.i8(s.besitzer);
        w.ort16(s.ort);
        w.i16(packeWinkel16(s.gier));
        w.i16(packeWinkel16(s.neigung));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.gesundheit, 0.0f, 65535.0f)), 0l, 65535l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.gesundheitMax, 0.0f, 65535.0f)), 0l, 65535l)));
        w.uvar(static_cast<std::uint32_t>(std::max(s.munition, 0)));
        w.u16(zehntel16(s.rest));
        w.u8(packeNorm8(s.aufbauAnteil));
        w.i16(s.zielGegner);
        w.u8(packeNorm8(s.muendungsfeuer));
    }
    const std::size_t nD = std::min(welt.drohnen.size(), MAX_JAEGER_DROHNEN);
    w.u8(static_cast<std::uint8_t>(nD));
    for (std::size_t i = 0; i < nD; ++i) {
        const JaegerDrohne& d = welt.drohnen[i];
        w.u16(d.id);
        w.i8(d.besitzer);
        w.ort16(d.ort);
        w.ort16(d.tempo);
        w.i16(d.zielGegner);
        w.u8(d.phase);
        w.u8(packeZehntel8(d.alter));
    }
}

bool leseKsGeschuetzWelt(Leser& r, KsGeschuetzWelt& welt) {
    welt = KsGeschuetzWelt{};
    std::uint8_t nS = 0;
    if (!r.u8(nS) || nS > MAX_SPIELER_SENTRIES) return false;
    welt.sentries.resize(nS);
    for (SpielerSentry& s : welt.sentries) {
        std::int16_t g = 0, n = 0;
        std::uint16_t hp = 0, hpMax = 0, rest = 0;
        std::uint32_t mun = 0;
        std::uint8_t aufbau = 0, feuer = 0;
        if (!r.u16(s.id) || !r.i8(s.besitzer) || !r.ort16(s.ort) || !r.i16(g) || !r.i16(n) || !r.u16(hp) ||
            !r.u16(hpMax) || !r.uvar(mun) || !r.u16(rest) || !r.u8(aufbau) || !r.i16(s.zielGegner) || !r.u8(feuer)) {
            return false;
        }
        s.gier = entpackeWinkel16(g);
        s.neigung = entpackeWinkel16(n);
        s.gesundheit = static_cast<float>(hp);
        s.gesundheitMax = static_cast<float>(hpMax);
        s.munition = static_cast<int>(std::min<std::uint32_t>(mun, 100000u));
        s.rest = static_cast<float>(rest) * 0.1f;
        s.aufbauAnteil = entpackeNorm8(aufbau);
        s.muendungsfeuer = entpackeNorm8(feuer);
    }
    std::uint8_t nD = 0;
    if (!r.u8(nD) || nD > MAX_JAEGER_DROHNEN) return false;
    welt.drohnen.resize(nD);
    for (JaegerDrohne& d : welt.drohnen) {
        std::uint8_t alter = 0;
        if (!r.u16(d.id) || !r.i8(d.besitzer) || !r.ort16(d.ort) || !r.ort16(d.tempo) || !r.i16(d.zielGegner) ||
            !r.u8(d.phase) || !r.u8(alter)) {
            return false;
        }
        d.alter = entpackeZehntel8(alter);
    }
    return true;
}

} // namespace milly
