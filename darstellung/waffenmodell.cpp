// Zentraler Verteiler für alle 16 Waffenmodelle (1 Datei pro Waffe unter darstellung/waffen/).
#include "darstellung/waffen/bauer.h"

namespace milly {

Vec3 slotAnker(Slot slot, WaffenKlasse klasse) {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return slotAnkerSturmgewehr(slot);
    case WaffenKlasse::Mp: return slotAnkerMp(slot);
    case WaffenKlasse::Schrotflinte: return slotAnkerSchrotflinte(slot);
    case WaffenKlasse::Pistole: return slotAnkerPistole(slot);
    case WaffenKlasse::Scharfschuetze: return slotAnkerScharfschuetze(slot);
    case WaffenKlasse::Lmg: return slotAnkerLmg(slot);
    case WaffenKlasse::Granatwerfer: return slotAnkerGranatwerfer(slot);
    case WaffenKlasse::Dmr: return slotAnkerDmr(slot);
    case WaffenKlasse::SturmgewehrLeise: return slotAnkerSturmgewehrLeise(slot);
    case WaffenKlasse::Deagle: return slotAnkerDeagle(slot);
    case WaffenKlasse::Revolver: return slotAnkerRevolver(slot);
    case WaffenKlasse::Aa12: return slotAnkerAa12(slot);
    case WaffenKlasse::P90: return slotAnkerP90(slot);
    case WaffenKlasse::Vector: return slotAnkerVector(slot);
    case WaffenKlasse::Armbrust: return slotAnkerArmbrust(slot);
    case WaffenKlasse::Rpg: return slotAnkerRpg(slot);
    case WaffenKlasse::Flammenwerfer: return slotAnkerFlammenwerfer(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

void baueWaffenModell(const std::vector<const AttachmentWerte*>& teile, const WaffenHaltung& haltung,
                      WaffenModell& modell, WaffenKlasse klasse) {
    modell.quader.clear();
    modell.hatSeitenschiene = false;
    Teile t;
    for (const AttachmentWerte* a : teile) {
        if (a) t.slot[static_cast<int>(a->slot)] = a;
    }
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: baueSturmgewehr(t, haltung, modell); break;
    case WaffenKlasse::Mp: baueMp(t, haltung, modell); break;
    case WaffenKlasse::Schrotflinte: baueSchrotflinte(t, haltung, modell); break;
    case WaffenKlasse::Pistole: bauePistole(t, haltung, modell); break;
    case WaffenKlasse::Scharfschuetze: baueScharfschuetze(t, haltung, modell); break;
    case WaffenKlasse::Lmg: baueLmg(t, haltung, modell); break;
    case WaffenKlasse::Granatwerfer: baueGranatwerfer(t, haltung, modell); break;
    case WaffenKlasse::Dmr: baueDmr(t, haltung, modell); break;
    case WaffenKlasse::SturmgewehrLeise: baueSturmgewehrLeise(t, haltung, modell); break;
    case WaffenKlasse::Deagle: baueDeagle(t, haltung, modell); break;
    case WaffenKlasse::Revolver: baueRevolver(t, haltung, modell); break;
    case WaffenKlasse::Aa12: baueAa12(t, haltung, modell); break;
    case WaffenKlasse::P90: baueP90(t, haltung, modell); break;
    case WaffenKlasse::Vector: baueVector(t, haltung, modell); break;
    case WaffenKlasse::Armbrust: baueArmbrust(t, haltung, modell); break;
    case WaffenKlasse::Rpg: baueRpg(teile, haltung, modell); break;
    case WaffenKlasse::Flammenwerfer: baueFlammenwerfer(t, haltung, modell); break;
    }
}

InstanzArt tarnMusterZuInstanzArt(TarnMuster muster) {
    switch (muster) {
    case TarnMuster::Keins: return InstanzArt::Normal;
    case TarnMuster::Flecken: return InstanzArt::Flecken;
    case TarnMuster::Streifen: return InstanzArt::Streifen;
    case TarnMuster::Pixel: return InstanzArt::Pixel;
    case TarnMuster::Gold: return InstanzArt::Gold;
    case TarnMuster::Diamant: return InstanzArt::Diamant;
    case TarnMuster::Arktis: return InstanzArt::Arktis;
    case TarnMuster::Carbon: return InstanzArt::Carbon;
    case TarnMuster::Splitter: return InstanzArt::Splitter;
    case TarnMuster::Wabe: return InstanzArt::Wabe;
    case TarnMuster::BlutTiger: return InstanzArt::BlutTiger;
    case TarnMuster::Warnung: return InstanzArt::Warnung;
    case TarnMuster::Topografie: return InstanzArt::Topografie;
    case TarnMuster::Prototyp: return InstanzArt::Prototyp;
    case TarnMuster::Viper: return InstanzArt::Viper;
    case TarnMuster::Marmor: return InstanzArt::Marmor;
    case TarnMuster::Endzeit: return InstanzArt::Endzeit;
    case TarnMuster::Splatter: return InstanzArt::Splatter;
    case TarnMuster::Chrom: return InstanzArt::Chrom;
    case TarnMuster::Kupfer: return InstanzArt::Kupfer;
    case TarnMuster::Damast: return InstanzArt::Damast;
    case TarnMuster::Titan: return InstanzArt::Titan;
    case TarnMuster::Obsidian: return InstanzArt::Obsidian;
    case TarnMuster::Rubin: return InstanzArt::Rubin;
    case TarnMuster::Smaragd: return InstanzArt::Smaragd;
    case TarnMuster::Magma: return InstanzArt::Magma;
    case TarnMuster::Plasma: return InstanzArt::Plasma;
    case TarnMuster::Platine: return InstanzArt::Platine;
    case TarnMuster::Blitz: return InstanzArt::Blitz;
    case TarnMuster::Datenstrom: return InstanzArt::Datenstrom;
    case TarnMuster::Galaxie: return InstanzArt::Galaxie;
    case TarnMuster::Quecksilber: return InstanzArt::Quecksilber;
    case TarnMuster::Biohazard: return InstanzArt::Biohazard;
    case TarnMuster::Hologramm: return InstanzArt::Hologramm;
    case TarnMuster::DunkleMaterie: return InstanzArt::DunkleMaterie;
    case TarnMuster::Ueberhitzt: return InstanzArt::Ueberhitzt;
    case TarnMuster::SerienEnergie: return InstanzArt::SerienEnergie;
    case TarnMuster::Leopard: return InstanzArt::Leopard;
    case TarnMuster::LeopardPink: return InstanzArt::LeopardPink;
    }
    return InstanzArt::Normal;
}

// --- Sonderwaffen (Grundgerüst 29.11.2026) ---
const char* sonderwaffeKennung(Sonderwaffe w) {
    switch (w) {
    case Sonderwaffe::Keine: return "";
    case Sonderwaffe::Minigun: return "minigun";
    }
    return "";
}

std::optional<Sonderwaffe> sonderwaffeAusKennung(const std::string& kennung) {
    for (int i = 1; i <= SONDERWAFFEN_ANZAHL; ++i) {
        const auto w = static_cast<Sonderwaffe>(i);
        if (kennung == sonderwaffeKennung(w)) return w;
    }
    return std::nullopt;
}

void baueSonderwaffe(Sonderwaffe w, const WaffenHaltung& haltung, WaffenModell& modell) {
    switch (w) {
    case Sonderwaffe::Minigun: baueMinigun(haltung, modell); return;
    case Sonderwaffe::Keine: break;
    }
    modell = WaffenModell{};
}

} // namespace milly
