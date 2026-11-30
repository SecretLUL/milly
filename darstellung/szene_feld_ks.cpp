// Grundgerüst 29.11.2026 (Worker „basis“): Verteiler für die Darstellung der neuen Feld-Ausrüstungen & Killserien.
// szenenbild.cpp, haupt.cpp und anzeige.cpp rufen nur diese Funktionen; sie geben an die 4 Gruppen-Dateien weiter
// (szene_feld_neu.cpp, szene_ks_luftschlag.cpp, szene_ks_geschuetz.cpp, szene_ks_juggernaut.cpp).
#include "darstellung/hud_extras.h"
#include "darstellung/szene_extras.h"

namespace milly {

void ergaenzeSzeneFeldKs(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                         Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    ergaenzeSzeneFeldNeu(welt, z, kamera, spielzeit, bild, ohneSchatten);
    ergaenzeSzeneKsLuftschlag(welt, z, kamera, spielzeit, bild, ohneSchatten);
    ergaenzeSzeneKsGeschuetz(welt, z, kamera, spielzeit, bild, ohneSchatten);
    ergaenzeSzeneKsJuggernaut(welt, z, kamera, spielzeit, bild, ohneSchatten);
}

void ergaenzeFeldKsLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    ergaenzeFeldNeuLichter(z, bild, zeitBild);
    ergaenzeKsLuftschlagLichter(z, bild, zeitBild);
    ergaenzeKsGeschuetzLichter(z, bild, zeitBild);
    ergaenzeKsJuggernautLichter(z, bild, zeitBild);
}

bool zeichneErstePersonFeldKs(const Welt& welt, const SpielZustand& zSicht, const SpielZustand& zWelt,
                              const KameraDaten& kamera, double zielZeit, Szenenbild& bild) {
    if (zeichneErstePersonKsLuftschlag(welt, zSicht, zWelt, kamera, zielZeit, bild)) return true;
    return zeichneErstePersonKsJuggernaut(welt, zSicht, kamera, zielZeit, bild);
}

void zeichneHudFeldKs(const HudKontext& ctx) {
    zeichneHudFeldNeu(ctx);
    zeichneHudKsLuftschlag(ctx);
    zeichneHudKsGeschuetz(ctx);
    zeichneHudKsJuggernaut(ctx);
}

bool killserieHudAktiv(KillstreakArt art, const HudKontext& ctx) {
    switch (art) {
    case KillstreakArt::StoerImpuls:
    case KillstreakArt::Napalm:
        return ksLuftschlagHudAktiv(art, ctx);
    case KillstreakArt::SpielerSentry:
    case KillstreakArt::JaegerDrohnen:
        return ksGeschuetzHudAktiv(art, ctx);
    case KillstreakArt::JuggernautAnzug:
        return ksJuggernautHudAktiv(art, ctx);
    default:
        return false;
    }
}

} // namespace milly
