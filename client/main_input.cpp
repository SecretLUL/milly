// Hauptprogramm der Darstellung: Eingabe (Refactoring Phase 6d, aus main.cpp verschoben) – gehaltene und
// neu gedrückte Tasten samt Halten/Umschalten für Zielen, Ducken und Sprinten; dazu das Umsehen mit der
// Maus in jedem Bild (aus spiele()).
#include "client/main_internal.h"

#include "client/settings.h"
#include "client/raw_mouse.h"
#include "client/keys.h"

#include <algorithm>
#include <cmath>

namespace milly::haupt_intern {

// Tasten, die gerade gehalten werden (frei belegbar laut einstellungen.tasten).
std::uint32_t gehalteneTasten(const Einstellungen& e, bool probe, const UmschaltZustand& um) {
    std::uint32_t tasten = 0;
    for (int i = 0; i < AKTION_ANZAHL; ++i) {
        const Aktion ak = static_cast<Aktion>(i);
        const std::uint32_t bit = aktionZuSpielBit(ak);
        if (bit == 0u || ak == Aktion::WaffeWechsel) continue;
        if (ak == Aktion::Zielen && e.zielenUmschalten) {
            if (um.zielen) tasten |= bit;
            continue;
        }
        if (ak == Aktion::Ducken && e.duckenUmschalten) {
            if (um.ducken) tasten |= bit;
            continue;
        }
        if (ak == Aktion::Sprinten && e.sprintenUmschalten) {
            // Im Visier hält die Sprint-Taste den Atem an (dort weiter halten); sonst Umschalten.
            if (um.sprinten || ((tasten & TASTE_ZIELEN) && istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(i)]))) {
                tasten |= bit;
            }
            continue;
        }
        if (istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(i)])) tasten |= bit;
    }
    if (probe && IsKeyDown(KEY_T)) tasten |= TASTE_TESTTON;
    else if (!probe && IsKeyDown(KEY_T) && spielBitsFuerCode(e.tasten, KEY_T) == 0u) tasten |= TASTE_PING;
    return tasten;
}

// Tasten, die seit dem letzten Bild neu gedrückt wurden. So geht auch ein Klick
// nicht verloren, der kürzer ist als ein Takt. Aktualisiert auch den Umschalt-Zustand.
std::uint32_t neuGedrueckteTasten(const Einstellungen& e, bool probe, UmschaltZustand& um) {
    std::uint32_t tasten = 0;
    for (int i = 0; i < AKTION_ANZAHL; ++i) {
        const Aktion ak = static_cast<Aktion>(i);
        const std::uint32_t bit = aktionZuSpielBit(ak);
        if (bit == 0u) continue;
        const bool neu = istTasteCodeNeuGedrueckt(e.tasten[static_cast<std::size_t>(i)]);
        if (ak == Aktion::Zielen && e.zielenUmschalten) {
            if (neu) um.zielen = !um.zielen;
            continue;
        }
        if (ak == Aktion::Ducken && e.duckenUmschalten) {
            if (neu) um.ducken = !um.ducken;
            continue;
        }
        if (ak == Aktion::Sprinten && e.sprintenUmschalten) {
            const bool zielt = e.zielenUmschalten ? um.zielen
                                                  : istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(Aktion::Zielen)]);
            if (neu && !zielt) um.sprinten = !um.sprinten;
            else if (neu && zielt) tasten |= bit; // Atem anhalten im Visier
            continue;
        }
        if (neu) tasten |= bit;
    }
    // Sinnvolles automatisches Lösen der Umschalt-Zustände (FPS-Gefühl):
    if (e.duckenUmschalten && (tasten & TASTE_SPRINGEN)) um.ducken = false;
    if (e.zielenUmschalten &&
        (tasten & (TASTE_NACHLADEN | TASTE_WAFFE_1 | TASTE_WAFFE_2 | TASTE_WAFFE_3 | TASTE_WAFFE_MESSER | TASTE_WAFFE_WECHSEL | TASTE_MESSER))) {
        um.zielen = false;
    }
    if (e.sprintenUmschalten) {
        const bool vor = istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(Aktion::Vor)]);
        const bool zielt = e.zielenUmschalten ? um.zielen
                                              : istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(Aktion::Zielen)]);
        const bool duckt = e.duckenUmschalten ? um.ducken
                                              : istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(Aktion::Ducken)]);
        const bool feuert = istTasteCodeGedrueckt(e.tasten[static_cast<std::size_t>(Aktion::Feuern)]);
        if (!vor || zielt || duckt || feuert) um.sprinten = false;
    }
    if (probe && IsKeyPressed(KEY_T)) tasten |= TASTE_TESTTON;
    else if (!probe && IsKeyPressed(KEY_T) && spielBitsFuerCode(e.tasten, KEY_T) == 0u) tasten |= TASTE_PING;
    return tasten;
}

// Umsehen: Die Maus wirkt sofort in jedem Bild, nicht erst im nächsten Takt; neu gedrückte Tasten merken.
void aktualisiereUmsehen(AppZustand& a, double laufzeit) {
    if (a.live && !a.overlayOffen()) {
        // Direkt nach dem Sperren des Mauszeigers (Start, Menü zu, Fenster wieder im
        // Vordergrund) springt der Zeiger einmal in die Fenstermitte. Diesen Sprung
        // nicht als Mausbewegung werten.
        if (!IsWindowFocused()) {
            a.mausSperrBilder = 3;
            a.umschalt.leere();
        }
        if (a.istSpiel) {
            const SpielerZustand& spUm = a.welt->zustand().spiel.spieler;
            if (spUm.tot) {
                a.umschalt.leere();
            } else {
                if (spUm.amBodenLiegt) {
                    a.umschalt.ducken = false;
                    a.umschalt.sprinten = false;
                }
                if (spUm.messerAusgeruestet || spUm.moerserZielt) {
                    a.umschalt.zielen = false;
                }
            }
        }
        const Vector2 maus = GetMouseDelta();
        if (a.mausSperrBilder > 0) {
            --a.mausSperrBilder;
        } else {
            float empfindlichkeit = MAUS_GRUNDWERT * a.einstellungen.mausEmpfindlichkeit;
            if (a.istSpiel && a.welt->waffe()) {
                const WaffenWerte& ww = *a.welt->waffe();
                const float zielAnteil = a.welt->zustand().spiel.spieler.zielAnteil;
                const float zoomFaktor = a.einstellungen.zoomFaktor(ww.zoom);
                if (ww.optik == OptikArt::Zielfernrohr || ww.optik == OptikArt::Waermebild) {
                    // Zoom-angepasste Empfindlichkeit (Brennweiten-Verhältnis tan(curFov/2) / tan(hipFov/2)).
                    const float ease = zielAnteil * zielAnteil * (3.0f - 2.0f * zielAnteil);
                    const float basisFov = gradZuBogen(senkrechtesSichtfeld(a.einstellungen.sichtfeld, a.seitenverhaeltnis));
                    const float zoomJetzt = std::pow(std::clamp(ww.zielSichtfeld, 0.05f, 1.0f), ease);
                    const float curFov = std::clamp(basisFov * zoomJetzt, 0.03f, 2.9f);
                    const float fovSkala = std::tan(0.5f * curFov) / std::max(std::tan(0.5f * basisFov), 0.01f);
                    const float zielGesamt = a.einstellungen.zielEmpfindlichkeit * zoomFaktor;
                    empfindlichkeit *= fovSkala * mische(1.0f, zielGesamt, ease);
                } else {
                    const float zielFaktor = ww.zielEmpfindlichkeit * a.einstellungen.zielEmpfindlichkeit * zoomFaktor;
                    empfindlichkeit *= mische(1.0f, zielFaktor, zielAnteil);
                }
            }
            const float yRichtung = a.einstellungen.mausUmkehren ? -1.0f : 1.0f;
            a.liveGier -= maus.x * empfindlichkeit;
            a.liveNeigung = std::clamp(a.liveNeigung - maus.y * empfindlichkeit * yRichtung, -MAX_NEIGUNG, MAX_NEIGUNG);
        }
        const std::uint32_t neuTasten = neuGedrueckteTasten(a.einstellungen, *a.szene == Szene::Probe, a.umschalt);
        if ((neuTasten & TASTE_FEUERN) && !a.clickWinkelGemerkt) {
            a.clickWinkelGemerkt = true;
            a.clickGier = a.liveGier;
            a.clickNeigung = a.liveNeigung;
        }
        a.tastenGemerkt |= neuTasten;

        if (laufzeit >= a.naechsteRohMausAbfrage) {
            a.naechsteRohMausAbfrage = laufzeit + 0.25;
            a.rohMaus = frageRoheMausAb(GetWindowHandle());
            if (a.rohMaus.aktiv()) a.rohMausWarAktiv = true;
            if (!a.rohMausGemeldet && a.rohMaus.aktiv()) {
                a.rohMausGemeldet = true;
                a.protokoll.zeile("Rohe Mausdaten: aktiv (Fenster-Bibliothek: ja, Windows: ja)");
            }
        }
    } else {
        a.umschalt.leere();
    }
}

} // namespace milly::haupt_intern
