#include "kern/bot.h"

#include "kern/karte.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/zufall.h"

#include <algorithm>
#include <cmath>

namespace milly {

// ---------------------------------------------------------------------------
// WellenBot (M3)
// ---------------------------------------------------------------------------

WellenBot::WellenBot(std::uint64_t saat) : zufallsZustand_(saat ^ 0x5EED5EEDull) {}

float WellenBot::zufall() {
    Zufall z(zufallsZustand_);
    zufallsZustand_ = z.naechste();
    return static_cast<float>(zufallsZustand_ >> 40) / 16777216.0f;
}

Eingabe WellenBot::naechste(const Spiel& spiel) {
    const SpielZustand& z = spiel.zustand();
    const SpielerZustand& s = z.spieler;
    const float dt = static_cast<float>(TAKT_DAUER);
    if (!angefangen_) {
        angefangen_ = true;
        gier_ = s.gier;
        letzterOrt_ = s.ort;
    }
    Eingabe e;
    e.gier = gier_;
    e.neigung = neigung_;
    if (s.tot) return e;
    const Vec3 auge = s.ort + Vec3{0.0f, s.augenhoehe, 0.0f};
    const Navigation* nav = spiel.navigation();

    // --- Ziele: sichtbarer Gegner (zum Schießen) und nächster Gegner (zum Hingehen) ---
    int sicht = -1, naechster = -1;
    float sichtEntfernung = 70.0f, naechsteEntfernung = 1.0e9f;
    int sichtbare = 0;
    for (std::size_t i = 0; i < z.soldaten.size(); ++i) {
        const SoldatZustand& g = z.soldaten[i];
        if (!g.lebt) continue;
        const float d = laenge(g.figur.pos - s.ort);
        if (d < naechsteEntfernung) {
            naechsteEntfernung = d;
            naechster = static_cast<int>(i);
        }
        if (d < 70.0f && spiel.sichtbarVomSpieler(g.figur.pos + Vec3{0.0f, 1.25f, 0.0f})) {
            ++sichtbare;
            if (d < sichtEntfernung) {
                sichtEntfernung = d;
                sicht = static_cast<int>(i);
            }
        }
    }

    // Waffe leer (Magazin und Reserve)? Dann zur anderen Waffe (M4); ist auch die
    // leer, bleibt nur das Messer.
    const bool leer = z.waffe.munition == 0 && z.waffe.reserve == 0 && !z.waffe.laedtNach;
    const bool andereHatMunition = z.ruhendeWaffe.munition > 0 || z.ruhendeWaffe.reserve != 0;
    const bool ohneMunition = leer && !andereHatMunition;
    // Beute in der Nähe, die der Bot gebrauchen kann (wie ein Mensch, der Magazine aufsammelt).
    int beute = -1;
    float beuteEntfernung = 25.0f;
    for (std::size_t i = 0; i < z.beute.size(); ++i) {
        const Beute& b = z.beute[i];
        auto braucht = [](const WaffenZustand& w) { return w.reserve >= 0 && w.reserve < w.reserveMax; };
        const bool brauchbar = (b.art == BEUTE_MAGAZIN && (braucht(z.waffe) || braucht(z.ruhendeWaffe))) ||
                               (b.art == BEUTE_PLATTE && s.ersatzPlatten < 5);
        const float d = abstandWaagerecht(b.ort, s.ort);
        if (brauchbar && d < beuteEntfernung && std::fabs(b.ort.y - s.ort.y) < 1.5f) {
            beuteEntfernung = d;
            beute = static_cast<int>(i);
        }
    }

    // --- Wohin gehen? Über die Laufwege zur Beute, zum nächsten Gegner oder herumwandern ---
    Vec3 laufZiel = s.ort;
    bool laufen = false;
    if ((sicht < 0 || ohneMunition) && nav) {
        Vec3 ziel = s.ort;
        if (beute >= 0) {
            ziel = z.beute[static_cast<std::size_t>(beute)].ort;
        } else if (naechster >= 0) {
            ziel = z.soldaten[static_cast<std::size_t>(naechster)].figur.pos;
        } else {
            if (!hatWanderZiel_ || abstandWaagerecht(s.ort, wanderZiel_) < 2.0f) {
                Zufall wahl(zufallsZustand_ + 17);
                zufall();
                if (const auto p = nav->zufallsPunkt(s.ort, 25.0f, wahl)) {
                    wanderZiel_ = *p;
                    hatWanderZiel_ = true;
                }
            }
            ziel = wanderZiel_;
        }
        if (--wegUhr_ <= 0) {
            wegUhr_ = 45;
            weg_ = nav->weg(s.ort, ziel);
        }
        // Nächste Ecke des Wegs, die noch nicht erreicht ist.
        while (!weg_.empty() && abstandWaagerecht(weg_.front(), s.ort) < 0.9f) weg_.erase(weg_.begin());
        if (!weg_.empty()) {
            laufZiel = weg_.front();
            laufen = true;
        }
    }

    // --- Umsehen: Blick dreht sich mit begrenztem Tempo zum Ziel -----------------
    float wunschGier = gier_, wunschNeigung = 0.0f;
    if (sicht >= 0 && !(ohneMunition && laufen && sichtEntfernung > 3.0f)) {
        const Vec3 punkt = z.soldaten[static_cast<std::size_t>(sicht)].figur.pos + Vec3{0.0f, 1.25f, 0.0f};
        const Vec3 d = punkt - auge;
        wunschGier = std::atan2(d.x, d.z) - s.rueckstossGier;
        wunschNeigung = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) - s.rueckstossNeigung;
    } else if (laufen) {
        wunschGier = std::atan2(laufZiel.x - s.ort.x, laufZiel.z - s.ort.z);
    }
    const float drehTempo = 6.0f * dt;
    const float fehltGier = winkelUnterschied(gier_, wunschGier);
    const float fehltNeigung = wunschNeigung - neigung_;
    gier_ += std::clamp(fehltGier, -drehTempo, drehTempo);
    neigung_ = std::clamp(neigung_ + std::clamp(fehltNeigung, -drehTempo, drehTempo), -1.2f, 1.2f);
    e.gier = gier_;
    e.neigung = neigung_;

    // --- Bewegen ------------------------------------------------------------------
    if (ohneMunition && laufen) {
        // Hin zum Gegner (oder zur Beute); ganz nah stehen bleiben und zustechen.
        if (std::fabs(fehltGier) < 0.6f && !(sicht >= 0 && sichtEntfernung < 1.8f)) e.tasten |= TASTE_VOR;
    } else if (sicht >= 0) {
        // Seitlich ausweichen, ab und zu ducken; zu nah: zurück.
        if (--seiteRest_ <= 0) {
            seiteRest_ = 50 + static_cast<int>(zufall() * 70.0f);
            const float w = zufall();
            seite_ = w < 0.4f ? TASTE_LINKS : (w < 0.8f ? TASTE_RECHTS : 0u);
            if (zufall() < 0.25f) seite_ |= TASTE_DUCKEN;
        }
        e.tasten |= seite_;
        // Abstand passend zur Waffe (M4): Mit der Schrotflinte geht der Bot nah heran,
        // mit kurzer Reichweite (MP) näher als mit dem Sturmgewehr.
        const WaffenWerte& w = spiel.waffe();
        const float nah = w.kugeln > 1 ? 2.5f : 6.0f;
        const float fern = std::min(35.0f, std::max(1.3f * w.reichweiteVoll, 8.0f));
        if (sichtEntfernung < nah) e.tasten |= TASTE_ZURUECK;
        else if (sichtEntfernung > fern) e.tasten |= TASTE_VOR;
    } else if (laufen) {
        if (std::fabs(fehltGier) < 0.6f) e.tasten |= TASTE_VOR;
        if (abstandWaagerecht(laufZiel, s.ort) > 6.0f && naechsteEntfernung > 15.0f) e.tasten |= TASTE_SPRINTEN;
        // Festgefahren? Springen (klettert so auch über Kanten).
        if (laenge(s.bewegt) < 0.5f && (e.tasten & TASTE_VOR)) ++festRest_;
        else festRest_ = 0;
        if (festRest_ > 30) {
            e.tasten |= TASTE_SPRINGEN;
            if (festRest_ > 90) {
                festRest_ = 0;
                weg_.clear();
                wegUhr_ = 0;
            }
        }
    }

    // --- Kämpfen ------------------------------------------------------------------
    const bool aufZiel = sicht >= 0 && std::fabs(fehltGier) < 0.03f && std::fabs(fehltNeigung) < 0.03f;
    if (sicht >= 0) {
        if (sichtEntfernung > 12.0f) e.tasten |= TASTE_ZIELEN;
        if (aufZiel) e.tasten |= TASTE_FEUERN;
    } else if (z.waffe.munition < z.waffe.magazin / 2 && !z.waffe.laedtNach && z.waffe.reserve != 0) {
        e.tasten |= TASTE_NACHLADEN;
    }
    if (z.waffe.feuermodus != FEUERMODUS_AUTO && (z.wellen.zeit > 0.0f) && (static_cast<int>(z.wellen.zeit * 60.0f) % 8) >= 4) {
        e.tasten &= ~static_cast<std::uint32_t>(TASTE_FEUERN);
    }
    // Messer, wenn ein Gegner ganz nah ist.
    if (messerUhr_ > 0) --messerUhr_;
    if (sicht >= 0 && sichtEntfernung < (ohneMunition ? 2.8f : 2.2f) && messerUhr_ == 0) {
        e.tasten |= TASTE_MESSER;
        messerUhr_ = 50;
    }
    // Granaten: Splitter auf Gegner in mittlerer Entfernung, ab und zu eine taktische.
    if (granatenUhr_ > 0) --granatenUhr_;
    if (taktischUhr_ > 0) --taktischUhr_;
    if (halteGranate_ > 0) {
        --halteGranate_;
        e.tasten = (e.tasten & ~static_cast<std::uint32_t>(TASTE_FEUERN | TASTE_ZIELEN)) | granatenTaste_;
        e.neigung = std::clamp(neigung_ + 0.12f, -1.2f, 1.2f);
    } else if (sicht >= 0 && sichtEntfernung > 9.0f && sichtEntfernung < 25.0f) {
        if (granatenUhr_ == 0 && s.splitterGranaten > 0) {
            granatenTaste_ = TASTE_GRANATE;
            halteGranate_ = 30;
            granatenUhr_ = 1200;
        } else if (taktischUhr_ == 0 && s.taktischeGranaten > 0 && sichtbare >= 2) {
            granatenTaste_ = TASTE_TAKTISCH;
            halteGranate_ = 10;
            taktischUhr_ = 1500;
        }
    }
    // Platten einsetzen, wenn gerade kein Gegner zu sehen ist.
    if (sicht < 0 && s.ersatzPlatten > 0 && s.panzerung <= s.panzerungMax - 49.0f) {
        e.tasten = (e.tasten & ~static_cast<std::uint32_t>(TASTE_SPRINTEN)) | TASTE_PLATTE;
    }
    // Waffenwechsel (M4): leer -> andere Waffe; mit der Pistole in der Hand zurück
    // zur Primärwaffe, sobald sie wieder Munition hat und kein Gegner zu sehen ist.
    if (wechselUhr_ > 0) --wechselUhr_;
    if (wechselUhr_ == 0 && s.wechselAnteil <= 0.0f && halteGranate_ == 0) {
        // Mit der Schrotflinte: weit entfernte Gegner mit der Pistole, nahe wieder mit Schrot.
        const WaffenWerte& primaer = spiel.waffeImPlatz(0);
        const bool schrot = primaer.kugeln > 1;
        const bool pistoleHatMunition = z.aktiveWaffe == 0 ? andereHatMunition : (z.waffe.munition > 0 || z.waffe.reserve != 0);
        const bool weit = schrot && sicht >= 0 && sichtEntfernung > 1.8f * primaer.reichweiteVoll;
        const bool nah = schrot && sicht >= 0 && sichtEntfernung < 1.2f * primaer.reichweiteVoll;
        const bool zurPistole = z.aktiveWaffe == 0 && weit && pistoleHatMunition && !z.waffe.laedtNach;
        const bool zurSchrot = z.aktiveWaffe == 1 && nah && andereHatMunition;
        const bool zurueck = z.aktiveWaffe == 1 && sicht < 0 && andereHatMunition;
        if ((leer && andereHatMunition) || zurueck || zurPistole || zurSchrot) {
            e.tasten |= z.aktiveWaffe == 0 ? TASTE_WAFFE_2 : TASTE_WAFFE_1;
            wechselUhr_ = 40;
        }
    }
    letzterOrt_ = s.ort;
    return e;
}

namespace {
Aufnahme kampfAufnahme(std::shared_ptr<const Werte> werte, std::uint64_t saat, int takte, const std::string& szene,
                       const Loadout& loadout, bool waffenWechsel);
} // namespace

Aufnahme erzeugeKampfAufnahme(std::shared_ptr<const Werte> werte, std::uint64_t saat, int takte,
                              const std::string& szene, const Bau& bau) {
    return kampfAufnahme(std::move(werte), saat, takte, szene, loadoutMit(bau), false);
}

Aufnahme erzeugeKampfAufnahme(std::shared_ptr<const Werte> werte, std::uint64_t saat, int takte,
                              const std::string& szene, const Loadout& loadout) {
    return kampfAufnahme(std::move(werte), saat, takte, szene, loadout, true);
}

namespace {
// Der Bot für Testmap, Schießstand und Wellen-Modus.
Aufnahme kampfAufnahme(std::shared_ptr<const Werte> werte, std::uint64_t saat, int takte, const std::string& szene,
                       const Loadout& loadout, bool waffenWechsel) {
    if (szene == "wellen") {
        Aufnahme aufnahme;
        aufnahme.szene = "wellen";
        aufnahme.saat = saat;
        aufnahme.wertePruefsumme = werte->pruefsumme;
        aufnahme.takte.reserve(static_cast<std::size_t>(std::max(takte, 0)));
        Spiel spiel(baueKarte(aufnahme.szene), werte, saat, loadout);
        aufnahme.bau = alsText(spiel.loadout());
        WellenBot bot(saat);
        for (int t = 0; t < takte; ++t) {
            const Eingabe e = bot.naechste(spiel);
            aufnahme.takte.push_back(e);
            spiel.schritt(e);
        }
        return aufnahme;
    }
    Aufnahme aufnahme;
    aufnahme.szene = szene == "schiessstand" ? "schiessstand" : "spiel";
    aufnahme.saat = saat;
    aufnahme.wertePruefsumme = werte->pruefsumme;
    aufnahme.takte.reserve(static_cast<std::size_t>(std::max(takte, 0)));

    // Der Bot spielt in einer eigenen Kopie des Spiels mit und sieht deren Zustand.
    // Dieselbe Map, dieselben Werte und dieselbe Saat wie später beim Abspielen.
    Spiel spiel(baueKarte(aufnahme.szene), werte, saat, loadout);
    aufnahme.bau = alsText(spiel.loadout());
    Zufall zufall(saat ^ 0xB07B07ull);
    const float dt = static_cast<float>(TAKT_DAUER);

    float gier = spiel.zustand().spieler.gier, neigung = 0.0f;
    std::uint32_t laufTasten = TASTE_VOR;
    int laufRest = 0;       // Takte, bis der Bot seine Laufrichtung neu wählt
    int sprungRest = 90;    // Takte bis zum nächsten Sprung
    float wanderGier = gier; // wohin er schaut, wenn kein Ziel da ist

    for (int t = 0; t < takte; ++t) {
        const SpielZustand& z = spiel.zustand();
        const SpielerZustand& s = z.spieler;
        const Vec3 auge = s.ort + Vec3{0.0f, s.augenhoehe, 0.0f};

        // --- Ziel wählen: der nächste lebende Soldat in Reichweite -----------
        int ziel = -1;
        float zielEntfernung = 55.0f;
        for (std::size_t i = 0; i < z.soldaten.size(); ++i) {
            if (!z.soldaten[i].lebt) continue;
            const float d = laenge(z.soldaten[i].figur.pos - s.ort);
            if (d < zielEntfernung) {
                zielEntfernung = d;
                ziel = static_cast<int>(i);
            }
        }

        // --- Umsehen: Blick dreht sich mit begrenztem Tempo zum Ziel ----------
        float wunschGier = wanderGier, wunschNeigung = -0.08f;
        if (ziel >= 0) {
            const Vec3 punkt = z.soldaten[static_cast<std::size_t>(ziel)].figur.pos + Vec3{0.0f, 1.28f, 0.0f};
            const Vec3 d = punkt - auge;
            // Den Rückstoß ausgleichen, so wie ein Spieler die Maus nachzieht.
            wunschGier = std::atan2(d.x, d.z) - s.rueckstossGier;
            wunschNeigung = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) - s.rueckstossNeigung;
        }
        const float drehTempo = 5.5f * dt; // Bogenmaß pro Takt
        const float fehltGier = winkelUnterschied(gier, wunschGier);
        const float fehltNeigung = wunschNeigung - neigung;
        gier += std::clamp(fehltGier, -drehTempo, drehTempo);
        neigung = std::clamp(neigung + std::clamp(fehltNeigung, -drehTempo, drehTempo), -1.2f, 1.2f);

        // --- Laufen: alle paar Sekunden eine neue Richtung --------------------
        if (--laufRest <= 0) {
            laufRest = 40 + static_cast<int>(zufall.ganzzahl(120));
            const std::uint32_t wahl = zufall.ganzzahl(8);
            laufTasten = TASTE_VOR;
            if (wahl == 0) laufTasten = TASTE_VOR | TASTE_LINKS;
            if (wahl == 1) laufTasten = TASTE_VOR | TASTE_RECHTS;
            if (wahl == 2) laufTasten = TASTE_LINKS;
            if (wahl == 3) laufTasten = TASTE_RECHTS;
            if (wahl == 4) laufTasten = 0;
            if (zufall.ganzzahl(3) == 0) laufTasten |= TASTE_SPRINTEN;
            wanderGier += zufall.bereich(-1.6f, 1.6f);
        }

        Eingabe e;
        e.gier = gier;
        e.neigung = neigung;
        e.tasten = laufTasten;

        // --- Kämpfen: zielen und feuern, sobald der Blick auf dem Ziel liegt ---
        const bool aufZiel = ziel >= 0 && std::fabs(fehltGier) < 0.03f && std::fabs(fehltNeigung) < 0.03f;
        if (ziel >= 0) {
            e.tasten &= ~static_cast<std::uint32_t>(TASTE_SPRINTEN);
            if (zielEntfernung > 12.0f) e.tasten |= TASTE_ZIELEN;
            if (aufZiel) e.tasten |= TASTE_FEUERN;
            if (zielEntfernung < 8.0f) e.tasten = (e.tasten & ~static_cast<std::uint32_t>(TASTE_VOR)) | TASTE_ZURUECK;
        } else if (z.waffe.munition < z.waffe.magazin / 2 && !z.waffe.laedtNach) {
            e.tasten |= TASTE_NACHLADEN;
        }

        // --- Attachments benutzen: Feuermodus wechseln, Unterlauf-Waffe abfeuern ---
        const bool hatUnterlauf = spiel.waffe().unterlauf != UnterlaufArt::Keine;
        const bool hatFeuermodi = spiel.waffe().feuermodi;
        if (hatFeuermodi && t % 420 == 200) e.tasten |= TASTE_FEUERMODUS;
        if (hatUnterlauf) {
            const int phase = t % 600;
            if (phase == 300 || phase == 420) e.tasten |= TASTE_UNTERLAUF; // 2 Sekunden lang die Unterlauf-Waffe
            if (z.waffe.unterlaufAktiv) {
                // Ein Klick alle 40 Takte (die Unterlauf-Waffe schießt nur bei neuem Tastendruck).
                e.tasten &= ~static_cast<std::uint32_t>(TASTE_FEUERN);
                if (aufZiel && phase % 40 == 10) e.tasten |= TASTE_FEUERN;
            }
        }
        // Einzelfeuer und Feuerstoß brauchen für jeden Schuss einen neuen Klick.
        if (z.waffe.feuermodus != FEUERMODUS_AUTO && (t % 8) >= 4) e.tasten &= ~static_cast<std::uint32_t>(TASTE_FEUERN);
        // Waffenwechsel (M4): mal mit Taste 2 zur Pistole, mal mit dem Mausrad zurück.
        if (waffenWechsel) {
            const int phase = t % 900;
            if (phase == 650) e.tasten |= TASTE_WAFFE_2;
            if (phase == 820) e.tasten |= (t / 900) % 2 == 0 ? TASTE_WAFFE_WECHSEL : TASTE_WAFFE_1;
        }

        // --- Springen, klettern und rutschen, damit alles vorkommt -----------
        if (--sprungRest <= 0) {
            sprungRest = 80 + static_cast<int>(zufall.ganzzahl(200));
            if (zufall.ganzzahl(3) == 0 && (e.tasten & TASTE_SPRINTEN)) e.tasten |= TASTE_DUCKEN; // rutschen
            else e.tasten |= TASTE_SPRINGEN;
        } else if (sprungRest < 12 && ziel < 0) {
            e.tasten |= TASTE_SPRINGEN; // Taste kurz halten: so greift auch das Klettern
        }

        aufnahme.takte.push_back(e);
        spiel.schritt(e);
    }
    return aufnahme;
}

} // namespace

} // namespace milly
