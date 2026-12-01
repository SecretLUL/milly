// Waffen-Logik der Spielregeln: Inspektion, Loadout/Bau, Waffenwechsel, Schießen,
// Rückstoß, Wackeln/Atem, Kugeln mit Durchschlag und Unterlauf-Waffen.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr float SCHUSS_REICHWEITE = 400.0f;
constexpr int WECHSEL_ZIEL_MESSER = MAX_WAFFEN_PLAETZE; // Sonder-Ziel in wechsleWaffe: Kampfmesser (Taste 4)

// Großzügige Trefferzonen-Toleranz (+12 % an Kopf/Brust/Armen + Hals-Füllung), damit sichtbare
// Silhouetten-Streifschüsse trotz Treffer-Zucken und Bewegung zuverlässig registrieren.
Mat4 trefferQuader(const FigurTeil& teil) {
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

} // namespace

// ---------------------------------------------------------------------------
// Waffe: feuern, Rückstoß, zielen, nachladen, Feuermodi, Unterlauf-Waffen
// ---------------------------------------------------------------------------

// Waffe ansehen (M5a, Taste I, Entscheidung 6): Die Darstellung dreht die Waffe und zeigt sie. Hier läuft nur
// die Zeit. Es hält nichts auf: Schießen, Zielen, Nachladen und alles andere gehen sofort und brechen es ab.
// Es benutzt keinen Zufall und keine Physik, deshalb ändert es den Spielablauf nicht.
void Spiel::bedieneInspektion(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    const WaffenZustand& wz = z_.waffe;
    constexpr std::uint32_t ABBRECHEN = TASTE_FEUERN | TASTE_ZIELEN | TASTE_NACHLADEN | TASTE_SPRINTEN |
                                        TASTE_FEUERMODUS | TASTE_UNTERLAUF | TASTE_MESSER | TASTE_GRANATE |
                                        TASTE_TAKTISCH | TASTE_PLATTE | TASTE_WAFFE_1 | TASTE_WAFFE_2 |
                                        TASTE_WAFFE_3 | TASTE_WAFFE_MESSER | TASTE_WAFFE_WECHSEL |
                                        TASTE_FELD_AUSRUESTUNG | TASTE_STREAK_1 | TASTE_STREAK_2 |
                                        TASTE_STREAK_3 | TASTE_C4_ZUENDEN;
    const bool beschaeftigt = s.tot || s.klettert || wz.laedtNach || s.zielAnteil > 0.05f || s.sprintAnteil > 0.05f ||
                              s.messerAnteil > 0.0f || s.granateInHand != 0 || s.plattenAnteil > 0.0f ||
                              s.wurfAnteil > 0.0f || s.wechselAnteil > 0.0f || wz.pumpAnteil > 0.0f || s.moerserZielt;
    s.inspektionZurueck = std::max(s.inspektionZurueck - DT, 0.0f);
    if (s.inspektion > 0.0f) {
        if ((e.tasten & ABBRECHEN) || beschaeftigt) {
            s.inspektionAbbruch = s.inspektion;
            s.inspektionZurueck = INSPEKTION_ZURUECK;
            s.inspektion = 0.0f;
        } else {
            s.inspektion += DT;
            if (s.inspektion >= INSPEKTION_DAUER) s.inspektion = 0.0f;
        }
    } else if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_INSPIZIEREN) && !beschaeftigt && !(e.tasten & ABBRECHEN)) {
        s.inspektion = DT;
    }
}

int Spiel::unterlaufMagazin() const {
    if (waffe_.unterlauf == UnterlaufArt::Granatwerfer) return werte_->granatwerfer.magazin;
    if (waffe_.unterlauf == UnterlaufArt::Schrotflinte) return werte_->schrot.magazin;
    return 0;
}

// Zustand einer frisch geladenen Waffe (Platz 0 = Primärwaffe, 1 = Sekundärwaffe, 2 = Spezialwaffe).
WaffenZustand Spiel::volleWaffe(int platz) const {
    const WaffenWerte& w = waffen_[static_cast<std::size_t>(std::clamp(platz, 0, MAX_WAFFEN_PLAETZE - 1))];
    WaffenZustand wz;
    wz.klasse = static_cast<int>(w.klasse);
    wz.magazin = wz.munition = w.magazin;
    wz.unterlaufArt = static_cast<int>(w.unterlauf);
    wz.unterlaufMagazin = wz.unterlaufMunition = w.unterlauf == UnterlaufArt::Granatwerfer
                                                     ? werte_->granatwerfer.magazin
                                                     : (w.unterlauf == UnterlaufArt::Schrotflinte ? werte_->schrot.magazin : 0);
    wz.feuermodus = w.automatisch ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
    wz.muendungsfeuerStaerke = w.muendungsfeuerFaktor;
    // Begrenzte Reserve nur im Wellen-Modus (M3); sonst unbegrenzt wie seit M1.
    if (karte_.wellen) {
        const MunitionWerte& m = werte_->munition;
        // Spezial-/Projektilwaffen (M32 GL, Armbrust, RPG-7): Bonus-Munition über Perk „Waffenmeister“ (pro Waffe einstellbar) oder „Munitionsgurt“.
        if (istSpezial(w.klasse) || w.projektil) {
            wz.reserve = wz.reserveMax = w.magazin * w.reserveMagazine + perk_.reserveSpezialFuer(w.klasse) +
                                         (perk_.reserveMagazine > 0 ? w.magazin : 0);
        } else {
            // Perk „Munitionsgurt“ (M4b): mehr Magazine, bei der Schrotflinte einzelne Patronen.
            wz.reserve = wz.reserveMax = w.einzelnNachladen
                                             ? w.magazin * w.reserveMagazine + perk_.reservePatronenSchrot
                                             : w.magazin * (w.reserveMagazine + perk_.reserveMagazine);
        }
        const int unterlauf = w.unterlauf == UnterlaufArt::Granatwerfer
                                  ? m.granatwerferReserve
                                  : (w.unterlauf == UnterlaufArt::Schrotflinte ? m.schrotReserve : 0);
        wz.unterlaufReserve = wz.unterlaufReserveMax = unterlauf;
    } else {
        wz.reserve = wz.reserveMax = -1;
        wz.unterlaufReserve = wz.unterlaufReserveMax = -1;
    }
    return wz;
}

// Alle Waffen voll geladen, die Primärwaffe in der Hand, z. B. nach dem
// Verlassen der Werkbank. Was nur fürs Aussehen zählt, bleibt.
void Spiel::fuelleWaffe() {
    const WaffenZustand alt = z_.waffe;
    z_.aktiveWaffe = 0;
    waffe_ = waffen_[0];
    for (int i = 0; i < MAX_WAFFEN_PLAETZE; ++i) {
        z_.waffenPlaetze[static_cast<std::size_t>(i)] = volleWaffe(i);
    }
    z_.waffe = z_.waffenPlaetze[0];
    z_.waffe.schussNummer = alt.schussNummer;
    z_.waffe.streuungGrad = alt.streuungGrad;
    z_.waffe.muendungsfeuer = alt.muendungsfeuer;
    z_.waffe.laserEnde = alt.laserEnde;
    syncWaffenZustand();
    p_.schussUhr = p_.nachladeRest = 0.0f;
    p_.schussImFeuerstoss = 0;
    p_.schussWunsch = 0;
    p_.nachladeZaehler = 0;
    p_.nachladeZaehlerPlatz.fill(0);
    p_.unterlaufUhr = 0.0f;
    p_.wechselZiel = -1;
    p_.wechselZeit = 0.0f;
    z_.spieler.wechselAnteil = 0.0f;
    z_.spieler.messerAusgeruestet = false;
    z_.spieler.messerStichArt = 0;
    z_.spieler.moerserZielt = false;
    z_.spieler.moerserZielGueltig = false;
    z_.spieler.moerserDachBlockiert = false;
    p_.patronenGeladen = 0;
    p_.pumpUhr = -1.0f;
    p_.sprintSchussPuffer = 0.0f;
    p_.atemWunsch = false;
}

void Spiel::setzeBau(const Bau& bau) {
    Loadout l = loadout_;
    l.bauVon(l.primaer) = bau;
    l.rauch = bau.rauch;
    setzeLoadout(l);
}

void Spiel::setzeLoadout(const Loadout& loadout) {
    loadout_ = loadout;
    bereinige(loadout_, *werte_);
    z_.aktiveWaffe = 0;
    p_.leihwaffeAktiv = false;
    p_.hatLeihZielBau = false;
    p_.leihwaffeLeerUhr = 0.0f;
    p_.leihwaffeWelle = 0;
    z_.spieler.hatLeihwaffe = false;
    z_.spieler.leihwaffePlatz = 255;
    z_.spieler.leihwaffeSaat = 0;
    berechneWaffen();
    z_.spieler.toedlichArt = static_cast<std::uint8_t>(loadout_.toedlich);
    z_.spieler.feldArt = static_cast<std::uint8_t>(loadout_.feld);
    z_.spieler.taktischArt = loadout_.taktik == TaktikArt::Stim
                                 ? GRANATE_STIM
                                 : ((loadout_.taktik == TaktikArt::Rauch || loadout_.rauch) ? GRANATE_RAUCH : GRANATE_BLEND);
    fuelleWaffe();
    // In der Vorbereitung gelten neue Perks sofort (Platten in der Weste, Granaten).
    if (karte_.wellen && z_.wellen.phase == WellenPhase::Vorbereitung) ruesteAus();
}

// ---------------------------------------------------------------------------
// Waffenwechsel (M4): Taste 1 = Primärwaffe, Taste 2 = Pistole, Mausrad = die
// andere. Die alte Waffe geht nach unten, in der Mitte des Wechsels kommt die
// neue in die Hand und geht nach oben. Ein laufendes Nachladen bricht ab.
// ---------------------------------------------------------------------------

void Spiel::wechsleWaffe(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    // Neuer Wechsel? (Nicht beim Klettern, mit Messer, Granate in der Hand oder beim Plattenwechsel.)
    if (p_.wechselZiel < 0) {
        s.wechselAnteil = 0.0f;
        const int anzahl = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
        const int aktiv = std::clamp(z_.aktiveWaffe, 0, anzahl - 1);
        const int aktuell = s.messerAusgeruestet ? WECHSEL_ZIEL_MESSER : aktiv;
        int wunsch = -1;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_WECHSEL)) {
            if (s.messerAusgeruestet) wunsch = 0;
            else if (aktiv + 1 < anzahl) wunsch = aktiv + 1;
            else wunsch = WECHSEL_ZIEL_MESSER;
        }
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_1)) wunsch = 0;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_2)) wunsch = 1;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_3) && anzahl >= 3) wunsch = 2;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_MESSER)) {
            wunsch = s.messerAusgeruestet ? aktiv : WECHSEL_ZIEL_MESSER;
        }
        if (wunsch < 0 || wunsch == aktuell || s.tot || s.amBodenLiegt || s.ausgeblutet || s.klettert) return;
        if (p_.messerZeit >= 0.0f || s.granateInHand != 0 || s.plattenAnteil > 0.0f || s.moerserZielt) return;

        p_.wechselZiel = wunsch;
        p_.wechselZeit = 0.0f;
        const float ziehen = (wunsch == WECHSEL_ZIEL_MESSER)
                                 ? werte_->messer.ziehen
                                 : waffen_[static_cast<std::size_t>(wunsch)].ziehen;
        p_.wechselDauer = std::max(ziehen, 2.0f * DT);
        p_.wechselGetauscht = false;
        WaffenZustand& wz = z_.waffe;
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        wz.unterlaufAktiv = false;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
        wz.pumpAnteil = 0.0f;
    }

    // Der Wechsel läuft (ab dem Takt, in dem die Taste gedrückt wurde).
    p_.wechselZeit += DT;
    const float halb = 0.5f * p_.wechselDauer;
    if (!p_.wechselGetauscht && p_.wechselZeit >= halb) {
        tauscheWaffe(p_.wechselZiel);
        p_.seitWaffenwechsel = 0.0f;
        p_.wechselGetauscht = true;
        melde(EreignisArt::WaffeZiehen, auge());
    }
    s.wechselAnteil = p_.wechselZeit < halb ? p_.wechselZeit / halb : std::max(1.0f - (p_.wechselZeit - halb) / halb, 0.0f);
    if (p_.wechselZeit >= p_.wechselDauer - 0.5f * DT || s.tot) {
        if (!p_.wechselGetauscht) {
            tauscheWaffe(p_.wechselZiel);
            p_.seitWaffenwechsel = 0.0f;
        }
        p_.wechselZiel = -1;
        s.wechselAnteil = 0.0f;
    }
}

void Spiel::tauscheWaffe(int ziel) {
    const int anzahl = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
    const int aktiv = std::clamp(z_.aktiveWaffe, 0, anzahl - 1);
    if (ziel == WECHSEL_ZIEL_MESSER) {
        p_.nachladeZaehlerPlatz[static_cast<std::size_t>(aktiv)] = p_.nachladeZaehler;
        z_.waffe.laserAn = false;
        z_.waffe.laedtNach = false;
        z_.waffe.nachladeAnteil = 0.0f;
        z_.waffe.unterlaufAktiv = false;
        z_.waffe.muendungsfeuer = 0.0f;
        z_.waffe.pumpAnteil = 0.0f;
        z_.waffe.zweibeinAufgelegt = false;
        z_.waffe.zweibeinAnteil = 0.0f;
        z_.waffenPlaetze[static_cast<std::size_t>(aktiv)] = z_.waffe;
        z_.spieler.messerAusgeruestet = true;
        z_.spieler.zielAnteil = 0.0f;
        z_.spieler.atemHaelt = false;
        syncWaffenZustand();
        p_.schussUhr = p_.nachladeRest = 0.0f;
        p_.schussImFeuerstoss = 0;
        p_.schussWunsch = 0;
        p_.unterlaufUhr = 0.0f;
        p_.patronenGeladen = 0;
        p_.pumpUhr = -1.0f;
        p_.sprintSchussPuffer = 0.0f;
        p_.atemWunsch = false;
        return;
    }
    z_.spieler.messerAusgeruestet = false;
    ziel = std::clamp(ziel, 0, anzahl - 1);
    p_.nachladeZaehlerPlatz[static_cast<std::size_t>(aktiv)] = p_.nachladeZaehler;
    z_.waffe.laserAn = false;
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;
    z_.waffe.unterlaufAktiv = false;
    z_.waffenPlaetze[static_cast<std::size_t>(aktiv)] = z_.waffe;
    z_.aktiveWaffe = ziel;
    waffe_ = waffen_[static_cast<std::size_t>(ziel)];
    z_.waffe = z_.waffenPlaetze[static_cast<std::size_t>(ziel)];
    p_.nachladeZaehler = p_.nachladeZaehlerPlatz[static_cast<std::size_t>(ziel)];
    WaffenZustand& wz = z_.waffe;
    wz.laedtNach = false;
    wz.nachladeAnteil = 0.0f;
    wz.unterlaufAktiv = false;
    wz.muendungsfeuer = 0.0f;
    wz.pumpAnteil = 0.0f;
    wz.zweibeinAufgelegt = false;
    wz.zweibeinAnteil = 0.0f;
    wz.laserAn = false;
    z_.spieler.atemHaelt = false; // Sniper-Einschub
    syncWaffenZustand();
    p_.schussUhr = p_.nachladeRest = 0.0f;
    p_.schussImFeuerstoss = 0;
    p_.schussWunsch = 0;
    p_.unterlaufUhr = 0.0f;
    p_.patronenGeladen = 0;
    p_.pumpUhr = -1.0f;
    p_.sprintSchussPuffer = 0.0f;
    p_.atemWunsch = false;
}

void Spiel::bedieneWaffe(const Eingabe& e) {
    const WaffenWerte& w = waffe_;
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    wz.magazin = w.magazin;
    wz.unterlaufArt = static_cast<int>(w.unterlauf);
    wz.unterlaufMagazin = unterlaufMagazin();
    wz.muendungsfeuerStaerke = w.muendungsfeuerFaktor;
    if (w.unterlauf == UnterlaufArt::Keine) wz.unterlaufAktiv = false;
    // Ohne Feuermodus-Umbau schießt die Waffe so, wie sie gebaut ist: automatisch
    // (Sturmgewehr, MP) oder ein Schuss pro Klick (Pistole, Schrotflinte).
    const int grundModus = w.automatisch ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
    if (!w.feuermodi) wz.feuermodus = grundModus;
    wz.klasse = static_cast<int>(w.klasse);

    const bool feuer = (e.tasten & TASTE_FEUERN) != 0;
    const bool feuerNeu = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERN);
    const bool nachladenNeu = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_NACHLADEN);
    const bool handlungsfaehig = this->handlungsfaehig();

    // Kampfmesser, Mörser-Zielgerät oder Sentry-Aufstell-Modus aktiv: kein Schießen, Nachladen, Zielen oder Laser.
    if (s.messerAusgeruestet || s.moerserZielt || s.ksGeschuetz.sentryVorschau) {
        p_.sprintSchussPuffer = 0.0f;
        p_.atemWunsch = false;
        s.atemHaelt = false;
        s.zielAnteil = naehere(s.zielAnteil, 0.0f, DT / std::max(w.zielzeit, 0.05f));
        if (p_.sprintet && handlungsfaehig) s.sprintAnteil = std::min(s.sprintAnteil + DT / 0.15f, 1.0f);
        else s.sprintAnteil = std::max(s.sprintAnteil - DT / 0.12f, 0.0f);
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        wz.pumpAnteil = 0.0f;
        wz.zweibeinAufgelegt = false;
        wz.zweibeinAnteil = naehere(wz.zweibeinAnteil, 0.0f, DT / 0.18f);
        wz.laserAn = false;
        wz.muendungsfeuer = std::max(wz.muendungsfeuer - DT / 0.05f, 0.0f);
        p_.schussUhr = std::max(p_.schussUhr - DT, 0.0f);
        p_.feuerRuhe += DT;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
        const float faktor = std::exp(-w.rueckstossErholung * DT);
        p_.rueckZielGier *= faktor;
        p_.rueckZielNeigung *= faktor;
        if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
            s.rueckstossGier -= s.wackelGier;
            s.rueckstossNeigung -= s.wackelNeigung;
            s.wackelGier = s.wackelNeigung = 0.0f;
            p_.wackelStaerke = 0.0f;
        }
        const float folge = 1.0f - std::exp(-w.rueckstossTempo * DT);
        s.rueckstossGier += (p_.rueckZielGier - s.rueckstossGier) * folge;
        s.rueckstossNeigung += (p_.rueckZielNeigung - s.rueckstossNeigung) * folge;
        if (s.atemNot > 0.0f) s.atemNot = std::max(s.atemNot - DT, 0.0f);
        else s.atem = std::min(s.atem + DT / ATEM_ERHOLUNG, 1.0f);
        syncWaffenZustand();
        return;
    }

    // --- Feuermodus (Taste V, nur mit Feuermodus-Umbau) -------------------------
    if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERMODUS) && handlungsfaehig && w.feuermodi) {
        // Automatische Waffen: Vollautomatik, Feuerstoß, Einzelfeuer. Sonst (Pistole
        // mit Vollautomatik-Umbau): Einzelfeuer und Dauerfeuer.
        if (w.automatisch) wz.feuermodus = (wz.feuermodus + 1) % 3;
        else wz.feuermodus = wz.feuermodus == FEUERMODUS_EINZEL ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
        p_.schussWunsch = 0;
        melde(EreignisArt::FeuermodusWechsel, auge());
    }
    // --- Unterlauf-Waffe (Taste X, nur mit Granatwerfer oder Unterlauf-Schrotflinte) ---
    if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_UNTERLAUF) && handlungsfaehig && !wz.laedtNach &&
        w.unterlauf != UnterlaufArt::Keine) {
        wz.unterlaufAktiv = !wz.unterlaufAktiv;
        p_.schussWunsch = 0;
        p_.unterlaufUhr = std::max(p_.unterlaufUhr, 0.25f); // kurzer Moment zum Umgreifen
        p_.schussUhr = std::max(p_.schussUhr, 0.25f);
        melde(EreignisArt::UnterlaufWechsel, auge());
    }

    // Im Sprint ist die Waffe gesenkt. Danach dauert es kurz bis zum ersten Schuss.
    if (p_.sprintet && handlungsfaehig) s.sprintAnteil = std::min(s.sprintAnteil + DT / 0.15f, 1.0f);
    else s.sprintAnteil = std::max(s.sprintAnteil - DT / std::max(w.sprintZuSchuss, 0.01f), 0.0f);

    // --- Nachladen (immer die Waffe, die gerade gewählt ist) -------------------
    // Schrotflinte (M4): Patrone für Patrone; die Nachladezeit gilt pro Patrone.
    const bool einzeln = w.einzelnNachladen;
    auto patronenDauer = [&]() {
        const float dauer = w.nachladezeit;
        return p_.patronenGeladen < w.schnellePatronen ? dauer * w.schnellesNachladenFaktor : dauer;
    };
    auto starteNachladen = [&]() {
        float dauer = w.nachladezeit;
        if (wz.unterlaufAktiv) {
            dauer = (w.unterlauf == UnterlaufArt::Granatwerfer ? werte_->granatwerfer.nachladezeit
                                                                : werte_->schrot.nachladezeit) *
                    perk_.nachladeFaktor;
        } else if (einzeln) {
            p_.patronenGeladen = 0;
            dauer = patronenDauer();
        } else {
            // Doppelmagazin: Beim 1., 3., 5. ... Nachladen steckt das zweite Magazin schon daneben.
            ++p_.nachladeZaehler;
            if (p_.nachladeZaehler % 2 == 1) dauer *= w.schnellesNachladenFaktor;
        }
        // Chambern (M5a): Aus leer muss erst eine Patrone ins Patronenlager; das dauert länger. Sonst steckt
        // noch eine im Lauf, und sie zählt mit (+1; nicht bei Revolver-Trommeln wie dem M32 GL).
        wz.chambernAnteil = 0.0f;
        p_.nachladenMitPatrone = !wz.unterlaufAktiv && !w.ohneKammer && wz.munition > 0;
        if (!wz.unterlaufAktiv && wz.munition == 0 && w.nachladenLeer > 0.0f) {
            wz.chambernAnteil = w.nachladenLeer / (dauer + w.nachladenLeer);
            dauer += w.nachladenLeer;
        }
        wz.laedtNach = true;
        wz.nachladeAnteil = 0.0f;
        wz.nachladeZeit = 0.0f;
        p_.nachladeRest = p_.nachladeDauer = std::max(dauer, 0.02f);
        p_.nachladeUnterlauf = wz.unterlaufAktiv;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
        wz.pumpAnteil = 0.0f;
        melde(EreignisArt::NachladenStart, auge());
    };
    // Ein Klick bricht das Nachladen der Schrotflinte ab, wenn schon eine Patrone drin ist (nicht beim [C]-Spezial-Magazin).
    if (wz.laedtNach && einzeln && !p_.nachladeUnterlauf && !feldNeuLaedtSpezial() && feuerNeu && wz.munition > 0) {
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        melde(EreignisArt::NachladenEnde, auge());
    }
    if (wz.laedtNach) wz.nachladeZeit += DT;
    if (wz.laedtNach && einzeln && !p_.nachladeUnterlauf && !feldNeuLaedtSpezial()) {
        p_.nachladeRest -= DT;
        const float anteilVorher = wz.nachladeAnteil;
        wz.nachladeAnteil = std::clamp(1.0f - p_.nachladeRest / p_.nachladeDauer, 0.0f, 1.0f);
        // Chambern der Schrotflinte (M5a): Nach der ersten Patrone aus leer wird einmal gepumpt (ohne Hülse).
        const float pumpMitte = 1.0f - 0.5f * wz.chambernAnteil;
        if (wz.chambernAnteil > 0.0f && anteilVorher < pumpMitte && wz.nachladeAnteil >= pumpMitte) {
            melde(EreignisArt::Pumpen, auge());
            ereignisse_.back().wert = 1; // 1 = Chambern: keine Hülse
        }
        if (s.tot) {
            wz.laedtNach = false;
            wz.nachladeAnteil = 0.0f;
        } else if (p_.nachladeRest <= 0.0f) {
            // Eine Patrone ist drin.
            ++wz.munition;
            if (wz.reserve > 0) --wz.reserve;
            ++p_.patronenGeladen;
            melde(EreignisArt::PatroneRein, auge());
            wz.chambernAnteil = 0.0f;
            // Röhre voll und eine im Lauf (M5a: +1; bei Revolver-Trommel ohne +1).
            const int maxEinzeln = w.magazin + (w.ohneKammer ? 0 : 1);
            if (wz.munition < maxEinzeln && wz.reserve != 0) {
                p_.nachladeRest = p_.nachladeDauer = std::max(patronenDauer(), 0.02f);
                wz.nachladeAnteil = 0.0f;
            } else {
                wz.laedtNach = false;
                wz.nachladeAnteil = 0.0f;
                melde(EreignisArt::NachladenEnde, auge());
            }
        }
    } else if (wz.laedtNach) {
        p_.nachladeRest -= DT;
        const float anteilVorher = wz.nachladeAnteil;
        wz.nachladeAnteil = std::clamp(1.0f - p_.nachladeRest / p_.nachladeDauer, 0.0f, 1.0f);
        // Chambern (M5a): Klang, wenn die Hand den Spannhebel bzw. Schlitten zurückzieht und wenn er vorschnellt
        // (zur selben Zeit wie die Bewegung in der Darstellung).
        if (wz.chambernAnteil > 0.0f && !p_.nachladeUnterlauf) {
            const float ab = 1.0f - wz.chambernAnteil;
            const float zurueck = ab + 0.30f * wz.chambernAnteil, vor = ab + 0.55f * wz.chambernAnteil;
            if (anteilVorher < zurueck && wz.nachladeAnteil >= zurueck) {
                melde(EreignisArt::Durchladen, auge());
                ereignisse_.back().wert = 0;
            }
            if (anteilVorher < vor && wz.nachladeAnteil >= vor) {
                melde(EreignisArt::Durchladen, auge());
                ereignisse_.back().wert = 1;
            }
        }
        if (p_.nachladeRest <= 0.0f || s.tot) {
            wz.laedtNach = false;
            wz.nachladeAnteil = 0.0f;
            if (!s.tot) {
                if (feldNeuLaedtSpezial()) {
                    // [C] Spezial-Magazin (Ammar, 29.11.2026): volles verstärktes Gratis-Magazin einsetzen.
                    feldNeuVollendeSpezialMagazin();
                } else {
                    // Aus der Reserve nachfüllen (-1 = unbegrenzt).
                    if (p_.nachladeUnterlauf) {
                        const int fehlt = wz.unterlaufMagazin - wz.unterlaufMunition;
                        const int nimmt = wz.unterlaufReserve < 0 ? fehlt : std::min(fehlt, wz.unterlaufReserve);
                        wz.unterlaufMunition += nimmt;
                        if (wz.unterlaufReserve >= 0) wz.unterlaufReserve -= nimmt;
                    } else {
                        // Steckte noch eine Patrone im Lauf, zählt sie mit (M5a: z. B. 30 + 1; bei Revolver-Trommel ohne +1).
                        const int fehlt = w.magazin + (!w.ohneKammer && p_.nachladenMitPatrone ? 1 : 0) - wz.munition;
                        const int nimmt = wz.reserve < 0 ? fehlt : std::min(fehlt, wz.reserve);
                        wz.munition += std::max(nimmt, 0);
                        if (wz.reserve >= 0) wz.reserve -= std::max(nimmt, 0);
                    }
                    wz.chambernAnteil = 0.0f;
                    melde(EreignisArt::NachladenEnde, auge());
                }
            }
        }
    }
    // Mit einer Patrone im Lauf passt eine mehr hinein (M5a: +1; bei Revolver-Trommel ohne +1).
    const bool magazinNichtVoll = wz.unterlaufAktiv
                                      ? wz.unterlaufMunition < wz.unterlaufMagazin
                                      : wz.munition < w.magazin + (!w.ohneKammer && (einzeln || wz.munition > 0) ? 1 : 0);
    // Ohne Reserve gibt es nichts nachzuladen (nur im Wellen-Modus).
    const bool reserveDa = wz.unterlaufAktiv ? wz.unterlaufReserve != 0 : wz.reserve != 0;
    // Die Schrotflinte lädt erst nach, wenn fertig gepumpt ist.
    const bool pumpFertig = !w.pumpe || wz.unterlaufAktiv || p_.schussUhr <= 0.0f;
    if (nachladenNeu && handlungsfaehig && !wz.laedtNach && magazinNichtVoll && reserveDa && pumpFertig) starteNachladen();

    // --- Zielen -------------------------------------------------------------
    const bool zielt = (e.tasten & TASTE_ZIELEN) && handlungsfaehig && !wz.laedtNach && s.sprintAnteil < 0.5f;
    s.zielAnteil = naehere(s.zielAnteil, zielt ? 1.0f : 0.0f, DT / w.zielzeit);

    // --- Zweibein: klappt von selbst aus, wenn man geduckt zielt oder beim
    //     Zielen eine Kante direkt vor sich hat (dann liegt die Waffe darauf). ---
    bool aufgelegt = false;
    if (w.zweibein && handlungsfaehig && s.amBoden && !s.rutscht && s.zielAnteil > 0.6f &&
        laenge(waagerecht(s.bewegt)) < 1.0f) {
        if (s.duckAnteil > 0.8f) {
            aufgelegt = true;
        } else {
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const StrahlTreffer auflage = physik_.strahl(auge() + vorn * 0.75f, Vec3{0.0f, -1.0f, 0.0f}, 0.5f, true);
            aufgelegt = auflage.getroffen && auflage.normale.y > 0.7f && auflage.entfernung > 0.05f;
        }
    }
    if (aufgelegt && !wz.zweibeinAufgelegt) melde(EreignisArt::ZweibeinAuf, auge());
    wz.zweibeinAufgelegt = aufgelegt;
    wz.zweibeinAnteil = naehere(wz.zweibeinAnteil, aufgelegt ? 1.0f : 0.0f, DT / 0.18f);

    // --- Streuung -----------------------------------------------------------
    const float tempoAnteil = std::clamp(laenge(waagerecht(s.bewegt)) / werte_->spieler.laufTempo, 0.0f, 1.5f);
    const float huefte = w.streuungHuefte + w.streuungBewegung * tempoAnteil + (s.amBoden ? 0.0f : w.streuungLuft);
    // Engere ADS-Konvergenz: bereits bei 80 % Visier (Quickscope-Einrasten) volle Präzision.
    wz.streuungGrad = mische(huefte, w.streuungZiel, sanft(std::clamp(s.zielAnteil / 0.80f, 0.0f, 1.0f)));
    if (wz.unterlaufAktiv && w.unterlauf == UnterlaufArt::Schrotflinte) wz.streuungGrad = werte_->schrot.streuung;

    // --- Feuern -------------------------------------------------------------
    p_.flammenFeldSperre = std::max(p_.flammenFeldSperre - DT, 0.0f);
    float abstand = 60.0f / w.feuerrate;
    if (wz.feuermodus == FEUERMODUS_FEUERSTOSS) abstand /= std::max(w.feuerstossFeuerrateFaktor, 0.05f);
    const bool schussbereit = handlungsfaehig && !wz.laedtNach && s.sprintAnteil <= 0.001f;
    // Kurzer Sprint-zu-Schuss-Eingabepuffer (~0,10 s), damit schnelle Klicks aus dem Sprint nicht verfallen.
    p_.sprintSchussPuffer = std::max(p_.sprintSchussPuffer - DT, 0.0f);
    if (!handlungsfaehig || wz.laedtNach || s.tot) p_.sprintSchussPuffer = 0.0f;
    else if (feuerNeu && s.sprintAnteil > 0.001f && !wz.unterlaufAktiv) p_.sprintSchussPuffer = 0.10f;

    if (!wz.unterlaufAktiv) {
        // Vollautomatik: solange die Taste gehalten wird. Einzelfeuer: ein Schuss
        // pro Klick. Feuerstoß: drei Schüsse pro Klick, auch wenn man gleich loslässt.
        bool will = feuer || p_.sprintSchussPuffer > 0.0f;
        if (wz.feuermodus != FEUERMODUS_AUTO) {
            const bool darfPuffern = !w.pumpe || p_.schussUhr <= 0.15f;
            if (feuerNeu && p_.schussWunsch == 0 && handlungsfaehig && !wz.laedtNach && darfPuffern) {
                p_.schussWunsch = wz.feuermodus == FEUERMODUS_FEUERSTOSS ? 3 : 1;
            }
            if (!feuer && !schussbereit && p_.sprintSchussPuffer <= 0.0f) p_.schussWunsch = 0; // Klick im Sprint verfällt
            will = p_.schussWunsch > 0;
        }
        p_.schussUhr -= DT;
        if (!(will && schussbereit)) p_.schussUhr = std::max(p_.schussUhr, 0.0f);
        int schuesseJetzt = 0;
        while (will && schussbereit && p_.schussUhr <= 0.0f && wz.munition > 0) {
            // Der Schuss fällt irgendwo innerhalb dieses Takts; der Ton wird entsprechend verzögert.
            ++schuesseJetzt;
            schiesse(std::clamp(p_.schussUhr + DT, 0.0f, DT));
            p_.schussUhr += abstand;
            --wz.munition;
            if (w.klasse == WaffenKlasse::Scharfschuetze && wz.munition == 0) {
                // Leeres Sniper-Magazin: kein sinnloses Leerrepetieren, direkt bereit für zügiges Nachladen.
                p_.pumpUhr = -1.0f;
                wz.pumpAnteil = 0.0f;
                p_.schussUhr = 0.0f;
            }
            p_.sprintSchussPuffer = 0.0f;
            if (wz.feuermodus == FEUERMODUS_AUTO) {
                if (!feuer) will = false;
            } else if (--p_.schussWunsch <= 0) {
                will = false;
            }
        }
        if (wz.munition == 0) {
            p_.schussUhr = std::max(p_.schussUhr, 0.0f);
            p_.schussWunsch = 0;
        }
        p_.feuerRuhe += DT;
        if (handlungsfaehig && wz.munition == 0 && !wz.laedtNach && pumpFertig) {
            const float autoNachladePause = w.klasse == WaffenKlasse::Scharfschuetze ? 0.30f : 0.25f;
            if (feuerNeu && schuesseJetzt == 0) {
                melde(EreignisArt::LeerKlick, auge());
                if (reserveDa) starteNachladen();
            } else if (p_.feuerRuhe > autoNachladePause && reserveDa) {
                starteNachladen(); // leeres Magazin: von selbst nachladen
            }
        }
        // Schrotflinte (M4): nach dem Schuss wird gepumpt. Das dauert so lange wie
        // der Abstand zwischen zwei Schüssen (Feuerrate).
        if (w.pumpe && p_.pumpUhr >= 0.0f) {
            p_.pumpUhr += DT;
            const float phase = p_.pumpUhr / std::max(abstand, DT);
            if (!p_.pumpGemeldet && phase >= 0.2f) {
                p_.pumpGemeldet = true;
                melde(EreignisArt::Pumpen, auge());
            }
            wz.pumpAnteil = phase < 0.2f ? 0.0f : std::sin(PI * std::clamp((phase - 0.2f) / 0.75f, 0.0f, 1.0f));
            if (phase >= 0.95f) {
                p_.pumpUhr = -1.0f;
                wz.pumpAnteil = 0.0f;
            }
        } else {
            wz.pumpAnteil = 0.0f;
        }
    } else {
        // Unterlauf-Waffe: ein Schuss pro Klick.
        p_.schussUhr = std::max(p_.schussUhr - DT, 0.0f);
        p_.unterlaufUhr = std::max(p_.unterlaufUhr - DT, 0.0f);
        bool geschossen = false;
        if (feuerNeu && schussbereit && p_.unterlaufUhr <= 0.0f) {
            if (wz.unterlaufMunition > 0) {
                feuereUnterlauf(0.0f);
                --wz.unterlaufMunition;
                p_.unterlaufUhr = w.unterlauf == UnterlaufArt::Schrotflinte ? werte_->schrot.feuerabstand : 0.3f;
                geschossen = true;
            } else {
                melde(EreignisArt::LeerKlick, auge());
                if (reserveDa) starteNachladen();
            }
        }
        p_.feuerRuhe += DT;
        if (!geschossen && handlungsfaehig && wz.unterlaufMunition == 0 && !wz.laedtNach && p_.feuerRuhe > 0.4f && reserveDa) {
            starteNachladen(); // leer: von selbst nachladen
        }
    }

    // --- Rückstoß: Stoß kommt schnell an und erholt sich dann ---------------
    // (Bei langsam feuernden Waffen wie der Schrotflinte beginnt die Erholung
    // spätestens nach 0,18 s, nicht erst kurz vor dem nächsten Schuss.)
    if (p_.feuerRuhe > std::min(1.6f * abstand, 0.18f)) {
        const float faktor = std::exp(-w.rueckstossErholung * DT);
        p_.rueckZielGier *= faktor;
        p_.rueckZielNeigung *= faktor;
    }
    if (p_.feuerRuhe > 0.30f) p_.schussImFeuerstoss = 0; // das Muster beginnt wieder von vorn
    // Sniper-Einschub: Das Wackeln im Visier steckt in rueckstossGier/-Neigung. Erst herausnehmen, dann dem
    // Rückstoß folgen, dann das neue Wackeln wieder dazu. Ohne Wackeln (alle anderen Waffen) bleibt alles bitgleich.
    if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
        s.rueckstossGier -= s.wackelGier;
        s.rueckstossNeigung -= s.wackelNeigung;
    }
    const float folge = 1.0f - std::exp(-w.rueckstossTempo * DT);
    s.rueckstossGier += (p_.rueckZielGier - s.rueckstossGier) * folge;
    s.rueckstossNeigung += (p_.rueckZielNeigung - s.rueckstossNeigung) * folge;
    bedieneWackeln(e, handlungsfaehig, aufgelegt);
    if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
        s.rueckstossGier += s.wackelGier;
        s.rueckstossNeigung += s.wackelNeigung;
    }

    wz.muendungsfeuer = std::max(wz.muendungsfeuer - DT / 0.05f, 0.0f);

    // --- Laser: Wo trifft der Strahl auf? (Ammar, 23.11.2026: bleibt auch beim Sprinten an; bei EMP aus!) ---
    wz.laserAn = w.laser && !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && s.empRest <= 0.0f &&
                 p_.messerZeit < 0.0f && s.granateInHand == 0 && s.plattenAnteil <= 0.0f && s.wurfAnteil <= 0.0f &&
                 p_.wechselZiel < 0;
    if (wz.laserAn) {
        const Vec3 richtung = blickrichtung(
            s.gier + s.rueckstossGier, std::clamp(s.neigung + s.rueckstossNeigung, -MAX_NEIGUNG, MAX_NEIGUNG));
        const StrahlTreffer treffer = physik_.strahl(auge(), richtung, 150.0f);
        wz.laserEnde = treffer.getroffen ? treffer.ort : auge() + richtung * 150.0f;
        // Steht ein Soldat oder eine Puppe im Strahl, endet der Punkt dort.
        float naechste = treffer.getroffen ? treffer.entfernung : 150.0f;
        for (const SoldatZustand& soldat : z_.soldaten) {
            if (!soldat.lebt) continue;
            const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, 0.9f, 0.0f};
            const float entlang = skalar(mitte - auge(), richtung);
            if (entlang < -2.0f || entlang > naechste + 2.0f || laenge(mitte - (auge() + richtung * entlang)) > 2.0f) continue;
            for (const FigurTeil& teil : berechnePose(soldat.figur)) {
                if (teil.art == TeilArt::Waffe) continue;
                const float d = strahlTrifftQuader(auge(), richtung, teil.welt);
                if (d >= 0.0f && d < naechste) naechste = d;
            }
        }
        wz.laserEnde = auge() + richtung * naechste;
    }
    syncWaffenZustand();
}

// Sniper-Einschub (PLAN.md, „Festlegungen für den Sniper-Einschub“, Entscheidung 3): Durchs Visier einer Waffe mit
// `wackeln` schwankt das Bild leicht, im Stehen am meisten, geduckt halb so viel, mit aufgelegtem Zweibein fast
// gar nicht; Laufen verstärkt es. Ein neuer Druck auf Umschalt im Visier hält den Atem an: ATEM_DAUER Sekunden
// fast ruhig, danach ATEM_NOT Sekunden stärkeres Wackeln. Das Wackeln besteht aus festen Schwingungen (keine
// Zufallszahlen) und gilt nur für Waffen mit `wackeln` > 0; für alle anderen bleibt es genau 0.
void Spiel::bedieneWackeln(const Eingabe& e, bool handlungsfaehig, bool aufgelegt) {
    const WaffenWerte& w = waffe_;
    SpielerZustand& s = z_.spieler;
    const bool wackelt = w.wackeln > 0.0f;
    const bool imVisier = wackelt && handlungsfaehig && s.zielAnteil >= 0.45f && !s.tot;

    // Atem anhalten: neuer Druck auf Umschalt beim/im Zielen (ohne aktiven Vorwärtssprint) wird gemerkt,
    // sodass Atem-Anhalten nahtlos greift, sobald das Visier bei 45 % ist; schon vor dem Zielen gehaltenes
    // Umschalt (z. B. vom Sprinten) verbraucht weiter keine Luft.
    const bool sprintTaste = (e.tasten & TASTE_SPRINTEN) != 0;
    const bool zielenTaste = (e.tasten & TASTE_ZIELEN) != 0;
    if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_SPRINTEN) && zielenTaste && !p_.sprintet) {
        p_.atemWunsch = true;
    }
    if (!sprintTaste || !zielenTaste || p_.sprintet || s.tot || !handlungsfaehig) {
        p_.atemWunsch = false;
    }
    if (imVisier && !s.atemHaelt && s.atemNot <= 0.0f && s.atem > 0.2f && p_.atemWunsch) {
        s.atemHaelt = true;
        p_.atemWunsch = false;
        melde(EreignisArt::AtemAnhalten, auge());
    }
    if (s.atemHaelt && (!sprintTaste || !imVisier)) {
        s.atemHaelt = false;
        melde(EreignisArt::AtemAus, auge());
    }
    if (s.atemHaelt) {
        s.atem -= DT / ATEM_DAUER;
        if (s.atem <= 0.0f) {
            s.atem = 0.0f;
            s.atemHaelt = false;
            s.atemNot = ATEM_NOT;
            melde(EreignisArt::AtemAus, auge());
            ereignisse_.back().wert = 1; // 1 = keine Luft mehr: schweres Ausatmen
        }
    } else if (s.atemNot > 0.0f) {
        s.atemNot = std::max(s.atemNot - DT, 0.0f);
    } else {
        s.atem = std::min(s.atem + DT / ATEM_ERHOLUNG, 1.0f);
    }

    // Wie stark es gerade wackeln soll.
    float ziel = 0.0f;
    if (imVisier) {
        float faktor = mische(1.0f, 0.5f, s.duckAnteil);
        const float tempo = std::clamp(laenge(waagerecht(s.bewegt)) / werte_->spieler.laufTempo, 0.0f, 1.5f);
        faktor *= 1.0f + tempo;
        if (aufgelegt) faktor = 0.1f;
        if (s.atemHaelt) faktor *= 0.05f;
        else if (s.atemNot > 0.0f) faktor *= 2.0f;
        ziel = gradZuBogen(w.wackeln) * faktor * sanft(std::clamp((s.zielAnteil - 0.45f) / 0.55f, 0.0f, 1.0f));
    }
    if (!wackelt && p_.wackelStaerke == 0.0f) {
        s.wackelGier = s.wackelNeigung = 0.0f;
        return;
    }
    p_.wackelStaerke += (ziel - p_.wackelStaerke) * (1.0f - std::exp(-6.0f * DT));
    if (ziel == 0.0f && p_.wackelStaerke < 1.0e-6f) p_.wackelStaerke = 0.0f;
    p_.wackelZeit += DT;
    const float t = p_.wackelZeit;
    // Eine langsame, liegende Acht wie bei einem echten Schützen (etwa 0,2 bis 0,5 Schwingungen pro Sekunde).
    s.wackelGier = p_.wackelStaerke * (0.65f * std::sin(1.3f * t) + 0.35f * std::sin(2.9f * t + 1.7f));
    s.wackelNeigung = p_.wackelStaerke * 0.8f * (0.6f * std::sin(1.05f * t + 0.6f) + 0.4f * std::sin(2.3f * t + 2.4f));
    if (p_.wackelStaerke == 0.0f) s.wackelGier = s.wackelNeigung = 0.0f;
}

// In welchem Quader der Map liegt die Stelle `entfernung` auf dem Strahl?
// Liefert die Nummer des Quaders und wo der Strahl ein- und austritt, sonst -1.
int Spiel::findeBlock(Vec3 start, Vec3 richtung, float entfernung, float* eintritt, float* austritt) const {
    int bester = -1;
    float besterAbstand = 1.0e9f;
    for (std::size_t i = 0; i < karte_.bloecke.size(); ++i) {
        if (karte_.bloecke[i].art == BlockArt::Gelaender) continue;
        float ein = 0.0f, aus = 0.0f;
        if (!strahlDurchQuader(start, richtung, karte_.bloecke[i].lage(), &ein, &aus)) continue;
        if (ein - 0.01f > entfernung || entfernung + 0.002f > aus) continue;
        const float abstand = std::fabs(ein - entfernung);
        if (abstand < besterAbstand) {
            besterAbstand = abstand;
            bester = static_cast<int>(i);
            *eintritt = ein;
            *austritt = aus;
        }
    }
    return bester;
}

// Schildträger-Trefferzonen TEIL_SCHILD_PLATTE / TEIL_SCHILD_FENSTER kommen aus core/figures.h.

// Verfolgt eine Kugel bis zum ersten Soldaten oder bis zur Wand. Dünne Wände
// werden durchschlagen, wenn der Durchschlag reicht; dahinter zählt der Schaden
// nur noch anteilig. Liefert, wo die Kugel endet.
Vec3 Spiel::verfolgeKugel(Vec3 start, Vec3 richtung, const KugelWerte& k, float versatz) {
    float ab = 0.0f;           // bis hierhin ist die Kugel schon geflogen
    float faktor = 1.0f;       // Schaden nach durchschlagenen Wänden (und durchschossenen Gegnern)
    float rest = k.durchschlag; // so viel Wand schafft sie noch
    bool durchWand = false;    // hat schon eine Wand durchschlagen (Medaille „Wandkill“, M5a)
    // Sniper-Einschub: Gegner, durch die die Kugel schon hindurchgegangen ist (höchstens durchschussGegner).
    std::array<int, 6> durchschossen{};
    int anzahlDurch = 0;
    for (int runde = 0; runde < 4 + k.durchschussGegner; ++runde) {
        const Vec3 von = start + richtung * ab;

        // Welcher Soldat (und welches seiner Teile) liegt als Erstes in der Schussbahn?
        int besterSoldat = -1, bestesTeil = -1;
        float besteEntfernung = SCHUSS_REICHWEITE;
        for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
            const SoldatZustand& soldat = z_.soldaten[i];
            if (!soldat.lebt) continue;
            if (std::find(durchschossen.begin(), durchschossen.begin() + anzahlDurch, static_cast<int>(i)) !=
                durchschossen.begin() + anzahlDurch) {
                continue;
            }
            // Grobe Vorauswahl: Die Schussbahn muss nah an der Figur vorbeiführen (skaliert für 5,5-m-VEX-Giganten).
            const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
            const float vexSkala = istVex ? std::max(1.0f, soldat.figur.fuelle) : 1.0f;
            const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, istVex ? (1.05f * vexSkala) : 0.9f, 0.0f};
            const float breitRadius = istVex ? (2.2f * vexSkala) : 2.0f;
            const float entlang = skalar(mitte - von, richtung);
            if (entlang < -breitRadius || laenge(mitte - (von + richtung * entlang)) > breitRadius) continue;

            const FigurPose pose = berechnePose(soldat.figur);
            // Der Helm des Juggernauts ist ein großer Kasten um den Kopf. Ist er weggeschossen, gibt es dort
            // nichts mehr zu treffen: Dann zählt nur noch der Kopf selbst (wie man ihn sieht).
            const bool helmWeg = soldat.typ == GegnerTyp::Juggernaut && !soldat.helm;
            for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
                if (pose[static_cast<std::size_t>(t)].art == TeilArt::Waffe) continue;
                if (helmWeg && pose[static_cast<std::size_t>(t)].art == TeilArt::Helm) continue;
                float d = strahlTrifftQuader(von, richtung, trefferQuader(pose[static_cast<std::size_t>(t)]));
                if (d < 0.0f) continue;
                d += ab;
                if (d < besteEntfernung) {
                    besteEntfernung = d;
                    besterSoldat = static_cast<int>(i);
                    bestesTeil = t;
                }
            }
            // Schildträger (Breacher): Stahlplatte (4 Rahmen-Quader) + zerstörbares Glas-Sichtfenster.
            // Liegt ein Schild-Treffer vor dem Körper, fängt der Schild die Kugel ab; ist das Fenster zerbrochen,
            // fliegt die Kugel durch den Ausschnitt direkt auf den Kopf.
            if (soldat.typ == GegnerTyp::Schildtraeger) {
                const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
                const Mat4 platten[4] = {sg.platteUnten, sg.platteOben, sg.platteLinks, sg.platteRechts};
                for (const Mat4& p : platten) {
                    float d = strahlTrifftQuader(von, richtung, p);
                    if (d < 0.0f) continue;
                    d += ab;
                    if (d < besteEntfernung) {
                        besteEntfernung = d;
                        besterSoldat = static_cast<int>(i);
                        bestesTeil = TEIL_SCHILD_PLATTE;
                    }
                }
                if (soldat.schildFenster) {
                    float d = strahlTrifftQuader(von, richtung, sg.fenster);
                    if (d >= 0.0f && d + ab < besteEntfernung) {
                        besteEntfernung = d + ab;
                        besterSoldat = static_cast<int>(i);
                        bestesTeil = TEIL_SCHILD_FENSTER;
                    }
                }
            }
            // Pyromane (Phase 1 Boss): Kraftstofftank auf dem Rücken (eigene Schwachstellen-Hitbox).
            if (soldat.typ == GegnerTyp::Pyromane && soldat.tankIntakt) {
                const PyroTankGeometrie tg = berechnePyroTank(soldat.figur);
                const float d = strahlTrifftQuader(von, richtung, tg.quader);
                if (d >= 0.0f && d + ab < besteEntfernung) {
                    besteEntfernung = d + ab;
                    besterSoldat = static_cast<int>(i);
                    bestesTeil = TEIL_PYRO_TANK;
                }
            }
            // Techniker (Phase 1 Boss): schwebende Schutz-Drohne über der Schulter (eigene abschießbare Hitbox).
            if (soldat.typ == GegnerTyp::Techniker && soldat.drohneAktiv) {
                const DrohneGeometrie dg = berechneTechnikerDrohne(soldat.figur);
                const float d = strahlTrifftQuader(von, richtung, dg.quader);
                if (d >= 0.0f && d + ab < besteEntfernung) {
                    besteEntfernung = d + ab;
                    besterSoldat = static_cast<int>(i);
                    bestesTeil = TEIL_TECHNIKER_DROHNE;
                }
            }
            // Kommandant VEX (Phase 2 BIG BOSS): 4 zerstörbare Exo-Module (eigene OBB-Trefferzonen).
            if (istVex) {
                const std::uint8_t maske = vexModulMaskeFuer(i);
                auto pruefeVexModul = [&](std::uint8_t bit, int teilId, const VexModulGeometrie& geom) {
                    if ((maske & bit) == 0) return;
                    const float d = strahlTrifftQuader(von, richtung, geom.quader);
                    if (d >= 0.0f && d + ab < besteEntfernung) {
                        besteEntfernung = d + ab;
                        besterSoldat = static_cast<int>(i);
                        bestesTeil = teilId;
                    }
                };
                pruefeVexModul(0x01u, TEIL_VEX_RAKETENWERFER, berechneVexRaketenwerfer(soldat.figur));
                pruefeVexModul(0x02u, TEIL_VEX_MODUL_LINKS, berechneVexEnergieModul(soldat.figur, true));
                pruefeVexModul(0x04u, TEIL_VEX_MODUL_RECHTS, berechneVexEnergieModul(soldat.figur, false));
                pruefeVexModul(0x08u, TEIL_VEX_PANZERUNG, berechneVexPanzerung(soldat.figur));
            }
        }

        const StrahlTreffer wand = physik_.strahl(von, richtung, SCHUSS_REICHWEITE - ab);
        const float wandEntfernung = wand.getroffen ? ab + wand.entfernung : SCHUSS_REICHWEITE;
        // Hardcore-Koop Friendly Fire: prüfen, ob ein anderer stehender Mitspieler in der Schussbahn liegt.
        int ffPlatz = -1, ffTeil = -1;
        float ffEntfernung = SCHUSS_REICHWEITE;
        if (istFriendlyFireAktiv()) {
            const float dFf = strahlTrifftMitspieler(von, richtung, SCHUSS_REICHWEITE - ab, aktiverSpieler_, &ffPlatz, &ffTeil);
            if (ffPlatz >= 0 && dFf >= 0.0f) ffEntfernung = ab + dFf;
        }
        // Rote Fässer (M3): Ein Treffer zählt, wenn das Fass vor Wand, Gegner und Mitspieler liegt.
        if (!z_.faesser.empty()) {
            int fass = -1;
            const float d = strahlTrifftFass(von, richtung, SCHUSS_REICHWEITE - ab, &fass);
            if (fass >= 0 && ab + d <= wandEntfernung + 0.02f && (besterSoldat < 0 || ab + d < besteEntfernung) &&
                (ffPlatz < 0 || ab + d < ffEntfernung)) {
                const Vec3 ort = start + richtung * (ab + d);
                meldeEinschlag(EreignisArt::Einschlag, ort, {}, richtung, 0.8f, versatz); // Fass: keine Fläche der Map
                schadeFass(static_cast<std::size_t>(fass), k.schaden * faktor);
                return ort;
            }
        }
        // Techniker Sentry Guns (Phase 1 Boss): zerstörbar durch Spieler-Beschuss.
        if (!z_.sentries.empty()) {
            int sentry = -1;
            const float d = strahlTrifftSentry(von, richtung, SCHUSS_REICHWEITE - ab, &sentry);
            if (sentry >= 0 && ab + d <= wandEntfernung + 0.02f && (besterSoldat < 0 || ab + d < besteEntfernung) &&
                (ffPlatz < 0 || ab + d < ffEntfernung)) {
                const Vec3 ort = start + richtung * (ab + d);
                schadeSentry(static_cast<std::size_t>(sentry), k.schaden * faktor, ort, richtung);
                return ort;
            }
        }
        // Hardcore-Koop Friendly Fire: trifft den Mitspieler, falls er vor Wand und Gegner liegt (stoppt die Kugel).
        if (ffPlatz >= 0 && ffEntfernung < wandEntfernung && (besterSoldat < 0 || ffEntfernung < besteEntfernung)) {
            const TeilArt art = static_cast<TeilArt>(ffTeil);
            const bool kopf = art == TeilArt::Kopf || art == TeilArt::Helm;
            const bool koerper = art == TeilArt::Brust || art == TeilArt::Huefte;
            const float zone = kopf ? k.kopfFaktor : (koerper ? k.koerperFaktor : k.gliederFaktor);
            float abfall = 1.0f;
            if (ffEntfernung >= k.reichweiteMin) abfall = k.schadenMinFaktor;
            else if (ffEntfernung > k.reichweiteVoll) {
                abfall = mische(1.0f, k.schadenMinFaktor,
                                (ffEntfernung - k.reichweiteVoll) / std::max(k.reichweiteMin - k.reichweiteVoll, 0.01f));
            }
            const Vec3 trefferOrt = start + richtung * ffEntfernung;
            schadeMitspielerFriendlyFire(ffPlatz, k.schaden * zone * abfall * faktor, start, trefferOrt, kopf);
            return trefferOrt;
        }
        if (besterSoldat >= 0 && besteEntfernung < wandEntfernung) {
            kugelDurchWand_ = durchWand;
            treffeSoldat(static_cast<std::size_t>(besterSoldat), bestesTeil, besteEntfernung, richtung, k, faktor);
            kugelDurchWand_ = false;
            // Stahlplatte/Fenster, Rückentank, Schutz-Drohne & VEX-Module stoppen die Kugel (kein Durchschuss dahinter).
            if (bestesTeil == TEIL_SCHILD_PLATTE || bestesTeil == TEIL_SCHILD_FENSTER ||
                bestesTeil == TEIL_PYRO_TANK || bestesTeil == TEIL_TECHNIKER_DROHNE ||
                (bestesTeil >= TEIL_VEX_RAKETENWERFER && bestesTeil <= TEIL_VEX_PANZERUNG)) {
                return start + richtung * besteEntfernung;
            }
            // Sniper-Einschub: Die Kugel geht durch den Gegner hindurch und fliegt mit weniger Schaden weiter.
            if (anzahlDurch < k.durchschussGegner && anzahlDurch < static_cast<int>(durchschossen.size())) {
                durchschossen[static_cast<std::size_t>(anzahlDurch++)] = besterSoldat;
                faktor *= k.durchschussFaktor;
                ab = besteEntfernung + 0.01f;
                continue;
            }
            return start + richtung * besteEntfernung;
        }
        if (!wand.getroffen) return start + richtung * SCHUSS_REICHWEITE;

        meldeEinschlag(EreignisArt::Einschlag, wand.ort, wand.normale, richtung, 1.0f, versatz);
        float eintritt = 0.0f, austritt = 0.0f;
        const int block = findeBlock(start, richtung, wandEntfernung, &eintritt, &austritt);
        if (block >= 0) {
            const BlockArt art = karte_.bloecke[static_cast<std::size_t>(block)].art;
            if (art == BlockArt::Zielscheibe || art == BlockArt::Zielwand) {
                z_.marken.push_back({wand.ort, wand.normale});
                if (z_.marken.size() > MAX_EINSCHUSSMARKEN) z_.marken.erase(z_.marken.begin());
            }
        }
        const float dicke = austritt - eintritt;
        if (block < 0 || rest <= 0.0f || dicke > rest) return wand.ort;

        // Durchschlagen: hinter der Wand weiterfliegen, mit weniger Schaden.
        // Die Darstellung zeigt dort ein Austrittsloch (M5).
        meldeEinschlag(EreignisArt::Austritt, start + richtung * austritt, {}, richtung, 1.0f, versatz);
        durchWand = true;
        rest -= dicke;
        faktor *= waffe_.durchschlagSchadenFaktor;
        ab = austritt + 0.005f;
    }
    return start + richtung * ab;
}

void Spiel::schiesse(float versatz) {
    const WaffenWerte& w = waffe_;
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    p_.trefferImSchuss = false;
    const QuellenWahl quelle(quelle_, {KillQuelle::Waffe, static_cast<int>(w.klasse)});
    const int killsVorher = z_.anzeige.kills; // Medaille „Kollateral“ (M5a)

    // Richtung: Blick plus Rückstoß plus zufällige Streuung im Kegel.
    const float streuung = gradZuBogen(wz.streuungGrad) * std::sqrt(zufall_.einheit());
    const float um = 2.0f * PI * zufall_.einheit();
    const float gier = s.gier + s.rueckstossGier + streuung * std::cos(um);
    const float neigung = std::clamp(s.neigung + s.rueckstossNeigung + streuung * std::sin(um), -MAX_NEIGUNG, MAX_NEIGUNG);
    const Vec3 richtung = blickrichtung(gier, neigung);
    const Vec3 start = auge();
    const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
    const float huefte = 1.0f - sanft(s.zielAnteil);

    if (w.klasse == WaffenKlasse::Flammenwerfer) {
        schiesseFlammenwerfer(start, richtung, versatz);
        if (z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kollateral);
    } else if (w.projektil) {
        // Eigenständige Projektilwaffe: M32 GL (Granate) oder Taktische Armbrust (Bolzen).
        Granate g;
        g.ort = start + richtung * 0.28f;
        const StrahlTreffer wand = physik_.strahl(start, richtung, 0.35f);
        if (wand.getroffen) g.ort = start;
        g.tempo = richtung * w.projektilTempo;
        g.art = w.projektilWirkung == ProjektilWirkung::Explosion ? GRANATE_WERFER : GRANATE_BOLZEN;
        g.waffe = static_cast<int>(w.klasse);
        g.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
        g.schaden = w.schaden;
        g.radius = w.explosionsRadius;
        g.schwerkraft = w.projektilSchwerkraft;
        g.eigenschadenFaktor = w.eigenschadenFaktor;
        g.brandSchaden = w.brandSchadenProSekunde;
        g.brandDauer = w.brandDauer;
        g.schadenGepanzertFaktor = w.schadenGepanzertFaktor;
        g.schadenUngepanzertFaktor = w.schadenUngepanzertFaktor;
        g.bolzenWirkung = static_cast<std::uint8_t>(w.projektilWirkung);
        g.kopfFaktor = w.kopfFaktor;
        g.koerperFaktor = w.koerperFaktor;
        g.gliederFaktor = w.gliederFaktor;
        g.helmDurchschlag = w.helmDurchschlag;
        g.zuender = w.projektilZuender;
        z_.granaten.push_back(g);
    } else {
        KugelWerte k;
        k.schaden = w.schaden;
        k.kopfFaktor = w.kopfFaktor;
        k.koerperFaktor = w.koerperFaktor;
        k.gliederFaktor = w.gliederFaktor;
        k.reichweiteVoll = w.reichweiteVoll;
        k.reichweiteMin = w.reichweiteMin;
        k.schadenMinFaktor = w.schadenMinFaktor;
        k.durchschlag = w.durchschlag;
        k.munitionGilt = true;
        feldNeuKugel(k); // Grundgerüst 29.11.2026 (Gruppe „feld“): Spezial-Magazin
        if (w.kugeln <= 1) {
            k.durchschussGegner = w.durchschussGegner; // Sniper-Einschub
            k.durchschussFaktor = w.durchschussFaktor;
            const Vec3 ende = verfolgeKugel(start, richtung, k, versatz);
            // Leuchtspur ab der Mündung (aus der Hüfte etwas rechts unten).
            if (w.leuchtspur) {
                const Vec3 muendung = start + richtung * 0.9f + rechts * (0.11f * huefte) + Vec3{0.0f, -0.05f - 0.07f * huefte, 0.0f};
                z_.spuren.push_back({muendung, ende, 0.0f, true});
            }
        } else {
            // Schrotflinte (M4): viele Kugeln, die im Kegel um die Schussrichtung auseinandergehen.
            k.wurf = SCHROT_WURF;
            const float kegel = gradZuBogen(w.schrotStreuung);
            for (int i = 0; i < w.kugeln; ++i) {
                const float weit = kegel * std::sqrt(zufall_.einheit());
                const float rund = 2.0f * PI * zufall_.einheit();
                const Vec3 r = blickrichtung(gier + weit * std::cos(rund),
                                             std::clamp(neigung + weit * std::sin(rund), -MAX_NEIGUNG, MAX_NEIGUNG));
                const Vec3 ende = verfolgeKugel(start, r, k, versatz);
                if (w.leuchtspur) {
                    const Vec3 muendung = start + r * 0.9f + rechts * (0.11f * huefte) + Vec3{0.0f, -0.05f - 0.07f * huefte, 0.0f};
                    z_.spuren.push_back({muendung, ende, 0.0f, true});
                }
            }
        }
        if (z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kollateral);
    }
    if (w.pumpe) {
        p_.pumpUhr = 0.0f;
        p_.pumpGemeldet = false;
    }

    // Rückstoß nach dem festen Muster. Mit aufgelegtem Zweibein bleibt fast nichts übrig.
    const std::vector<RueckstossSchritt>& muster = w.rueckstossMuster;
    if (!muster.empty()) {
        const int anzahl = static_cast<int>(muster.size());
        int i = p_.schussImFeuerstoss;
        if (i >= anzahl) {
            const int schleife = std::min(4, anzahl); // die letzten Einträge wiederholen sich
            i = anzahl - schleife + (i - anzahl) % schleife;
        }
        const float faktor = mische(1.0f, w.rueckstossZielFaktor, s.zielAnteil) * (wz.zweibeinAufgelegt ? w.zweibeinFaktor : 1.0f);
        p_.rueckZielNeigung += gradZuBogen(w.rueckstossHoch * muster[static_cast<std::size_t>(i)].hoch) * faktor;
        p_.rueckZielGier -= gradZuBogen(w.rueckstossSeite * muster[static_cast<std::size_t>(i)].seite) * faktor;
    }
    ++p_.schussImFeuerstoss;
    p_.feuerRuhe = 0.0f;

    wz.muendungsfeuer = 1.0f;
    ++wz.schussNummer;
    z_.ansicht.waffenRuck = std::min(z_.ansicht.waffenRuck + 1.0f, 1.6f);
    z_.ansicht.kameraRuck = std::min(z_.ansicht.kameraRuck + w.kameraRuck, 2.5f * std::max(w.kameraRuck, 0.01f));
    z_.ansicht.kameraRolle += ((wz.schussNummer & 1) ? 0.6f : -0.6f) * w.kameraRuck;
    if (w.projektil && w.projektilWirkung == ProjektilWirkung::Explosion) melde(EreignisArt::GranatAbschuss, start, 1.0f, versatz);
    else melde(w.schalldaempfer ? EreignisArt::SchussGedaempft : EreignisArt::Schuss, start, 1.0f, versatz);
    // Gegner hören den Schuss; der Schalldämpfer macht die Hörweite klein (M3).
    geraeusch(s.ort, werte_->wahrnehmung.hoerweiteSchuss * w.lautstaerke, true);
    ++z_.wellen.schuesse;
    // M5d, Schritt 16: Schüsse je Waffe (Statistik; keine Regel).
    if (const int klasse = static_cast<int>(w.klasse); klasse >= 0 && klasse < WAFFEN_ZAEHLER) {
        ++z_.anzeige.waffen[static_cast<std::size_t>(klasse)].schuesse;
    }
}

// Schuss aus der Unterlauf-Waffe: Granate (fliegt im Bogen) oder Schrot (viele Kugeln).
void Spiel::feuereUnterlauf(float versatz) {
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    const QuellenWahl quelle(quelle_, {KillQuelle::Waffe, static_cast<int>(waffe_.klasse)});
    const Vec3 start = auge();
    const float gier = s.gier + s.rueckstossGier;
    const float neigung = std::clamp(s.neigung + s.rueckstossNeigung, -MAX_NEIGUNG, MAX_NEIGUNG);
    float ruck = 0.0f;

    if (waffe_.unterlauf == UnterlaufArt::Granatwerfer) {
        const GranatwerferWerte& g = werte_->granatwerfer;
        z_.granaten.push_back({start, blickrichtung(gier, neigung) * g.tempo, 0.0f});
        z_.granaten.back().waffe = static_cast<int>(waffe_.klasse); // Kills zählen für diese Waffe (M4b)
        z_.granaten.back().besitzer = static_cast<std::int8_t>(aktiverSpieler_);
        z_.granaten.back().unterlauf = true;
        ruck = g.rueckstossHoch;
        melde(EreignisArt::GranatAbschuss, start, 1.0f, versatz);
    } else {
        const SchrotWerte& sch = werte_->schrot;
        KugelWerte k;
        k.schaden = sch.schaden;
        k.kopfFaktor = k.koerperFaktor = k.gliederFaktor = 1.0f; // Schrot: jede Kugel zählt gleich
        k.reichweiteVoll = sch.reichweiteVoll;
        k.reichweiteMin = sch.reichweiteMin;
        k.schadenMinFaktor = sch.schadenMinFaktor;
        k.wurf = SCHROT_WURF;
        const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
        const int killsVorher = z_.anzeige.kills; // Medaille „Kollateral“ (M5a)
        schussUnterlauf_ = true;
        for (int i = 0; i < sch.kugeln; ++i) {
            const float streuung = gradZuBogen(sch.streuung) * std::sqrt(zufall_.einheit());
            const float um = 2.0f * PI * zufall_.einheit();
            const Vec3 richtung = blickrichtung(
                gier + streuung * std::cos(um), std::clamp(neigung + streuung * std::sin(um), -MAX_NEIGUNG, MAX_NEIGUNG));
            const Vec3 ende = verfolgeKugel(start, richtung, k, versatz);
            z_.spuren.push_back({start + richtung * 0.9f + rechts * 0.08f + Vec3{0.0f, -0.12f, 0.0f}, ende, 0.0f, true});
        }
        schussUnterlauf_ = false;
        if (z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kollateral);
        ruck = sch.rueckstossHoch;
        wz.muendungsfeuer = 1.0f;
        wz.muendungsfeuerStaerke = 1.0f;
        melde(EreignisArt::SchrotSchuss, start, 1.0f, versatz);
    }

    p_.rueckZielNeigung += gradZuBogen(ruck) * mische(1.0f, waffe_.rueckstossZielFaktor, s.zielAnteil);
    geraeusch(s.ort, werte_->wahrnehmung.hoerweiteSchuss, true);
    p_.feuerRuhe = 0.0f;
    ++wz.schussNummer;
    z_.ansicht.waffenRuck = 1.6f;
    z_.ansicht.kameraRuck = std::min(z_.ansicht.kameraRuck + 2.0f * waffe_.kameraRuck, 3.0f * std::max(waffe_.kameraRuck, 0.01f));
}


} // namespace milly
