// Track D (Mega-Update v9): Trophäen-Anhänger und Ausrüstungs-Freischaltungen.
#include "kern/fortschritt.h"

#include <algorithm>
#include <string>

namespace milly {

namespace {

bool enthaeltText(const std::vector<std::string>& liste, const std::string& id) {
    return std::find(liste.begin(), liste.end(), id) != liste.end();
}

int& trophaeenStandVon(Fortschritt& f, const std::string& id) {
    for (auto& [tid, stand] : f.trophaeenStand) {
        if (tid == id) return stand;
    }
    f.trophaeenStand.push_back({id, 0});
    return f.trophaeenStand.back().second;
}

int leseTrophaeenStand(const Fortschritt& f, const std::string& id) {
    for (const auto& [tid, stand] : f.trophaeenStand) {
        if (tid == id) return stand;
    }
    return 0;
}

std::string trophaeenAnzeigeName(const Werte& werte, const std::string& id) {
    const AttachmentWerte* a = findeAttachment(werte, id, WaffenKlasse::Sturmgewehr);
    return a ? a->name : id;
}

void merkeTrophaeeNeu(Fortschritt& f, const Werte& werte, const std::string& id) {
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
        if (!findeAttachment(werte, id, klasse)) continue;
        const std::string schluessel = neuSchluessel(klasse, id);
        if (schluessel.empty() || enthaeltText(f.neu, schluessel)) continue;
        if (f.neu.size() >= 400) f.neu.erase(f.neu.begin());
        f.neu.push_back(schluessel);
    }
}

void schalteTrophaeeFrei(Fortschritt& f, const Werte& werte, const TrophaeenAufgabe& ta,
                         std::vector<FortschrittsMeldung>* meldungen) {
    if (enthaeltText(f.trophaeenFrei, ta.teil)) return;
    f.trophaeenFrei.push_back(ta.teil);
    merkeTrophaeeNeu(f, werte, ta.teil);
    if (meldungen) {
        FortschrittsMeldung m;
        m.art = FortschrittsMeldung::Art::Trophaee;
        m.text = "Trophäe „" + trophaeenAnzeigeName(werte, ta.teil) + "“ freigeschaltet";
        meldungen->push_back(std::move(m));
    }
}

bool istSpezialistTyp(GegnerTyp typ) {
    return istSpezialistGegner(typ);
}

} // namespace

bool toedlichFrei(const Werte& werte, const Fortschritt& f, ToedlichArt art) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return true;
    const int idx = static_cast<int>(art);
    if (idx < 0 || idx >= TOEDLICH_ANZAHL) return false;
    return spielerLevel(fw, f.spielerXp).level >= fw.toedlichAbLevel[static_cast<std::size_t>(idx)];
}

bool taktikFrei(const Werte& werte, const Fortschritt& f, TaktikArt art) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return true;
    const int idx = static_cast<int>(art);
    if (idx < 0 || idx >= TAKTIK_ANZAHL) return false;
    return spielerLevel(fw, f.spielerXp).level >= fw.taktikAbLevel[static_cast<std::size_t>(idx)];
}

bool feldFrei(const Werte& werte, const Fortschritt& f, FeldAusruestungArt art) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return true;
    const int idx = static_cast<int>(art);
    if (idx < 0 || idx >= FELD_ANZAHL) return false;
    return spielerLevel(fw, f.spielerXp).level >= fw.feldAbLevel[static_cast<std::size_t>(idx)];
}

bool killstreakFrei(const Werte& werte, const Fortschritt& f, KillstreakArt art) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return true;
    const int idx = static_cast<int>(art);
    if (idx < 0 || idx >= KILLSTREAK_ANZAHL) return false;
    return spielerLevel(fw, f.spielerXp).level >= fw.killstreakAbLevel[static_cast<std::size_t>(idx)];
}

bool trophaeeFrei(const Werte& werte, const Fortschritt& f, const std::string& id) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen || id.empty()) return true;
    return enthaeltText(f.trophaeenFrei, id);
}

std::string trophaeeSperrGrund(const Werte& werte, const Fortschritt& f, const std::string& id) {
    if (trophaeeFrei(werte, f, id)) return {};
    for (const TrophaeenAufgabe& ta : werte.fortschritt.trophaeen) {
        if (ta.teil != id) continue;
        const int ziel = std::max(ta.anzahl, 1);
        const int stand = std::clamp(leseTrophaeenStand(f, id), 0, ziel);
        const std::string fortschritt = " (" + std::to_string(stand) + " / " + std::to_string(ziel) + ")";
        switch (ta.art) {
        case AufgabenArt::Juggernaut:
            return std::to_string(ziel) + " Juggernauts ausschalten" + fortschritt;
        case AufgabenArt::Faesser:
            return std::to_string(ziel) + " Fass-Kills erzielen" + fortschritt;
        case AufgabenArt::Sniper:
            return std::to_string(ziel) + " Sniper ausschalten" + fortschritt;
        case AufgabenArt::Bomber:
            return std::to_string(ziel) + " Sprengläufer ausschalten" + fortschritt;
        case AufgabenArt::Schildtraeger:
            return std::to_string(ziel) + " Schildträger ausschalten" + fortschritt;
        case AufgabenArt::HardcoreWelle:
            return "Welle " + std::to_string(ziel) + " im Hardcore-Modus" + fortschritt;
        default:
            return "Trophäen-Aufgabe" + fortschritt;
        }
    }
    return "gesperrt";
}

void bucheTrophaeen(Fortschritt& f, const Werte& werte, const FortschrittsEreignis& e,
                    std::vector<FortschrittsMeldung>& meldungen) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return;
    for (const TrophaeenAufgabe& ta : fw.trophaeen) {
        if (ta.teil.empty() || enthaeltText(f.trophaeenFrei, ta.teil)) continue;
        const int ziel = std::max(ta.anzahl, 1);
        bool geaendert = false;
        int neuerStand = leseTrophaeenStand(f, ta.teil);

        if (ta.art == AufgabenArt::HardcoreWelle) {
            if (e.art == FortschrittsEreignis::Art::Welle && e.hardcore && e.welle > neuerStand) {
                neuerStand = e.welle;
                geaendert = true;
            }
        } else if (ta.art == AufgabenArt::Welle) {
            if (e.art == FortschrittsEreignis::Art::Welle && e.welle > neuerStand) {
                neuerStand = e.welle;
                geaendert = true;
            }
        } else if (e.art == FortschrittsEreignis::Art::Kill) {
            bool zaehlt = false;
            switch (ta.art) {
            case AufgabenArt::Kills: zaehlt = true; break;
            case AufgabenArt::Kopfschuesse: zaehlt = e.kopf; break;
            case AufgabenArt::Messer: zaehlt = e.quelle == KillQuelle::Messer; break;
            case AufgabenArt::Granaten: zaehlt = e.quelle == KillQuelle::Granate; break;
            case AufgabenArt::Faesser: zaehlt = e.quelle == KillQuelle::Fass; break;
            case AufgabenArt::Gepanzerte: zaehlt = e.gegner == GegnerTyp::Gepanzerter; break;
            case AufgabenArt::Stuermer: zaehlt = e.gegner == GegnerTyp::Stuermer; break;
            case AufgabenArt::Spezialisten: zaehlt = istSpezialistTyp(e.gegner); break;
            case AufgabenArt::Infiltrator: zaehlt = e.gegner == GegnerTyp::Infiltrator; break;
            case AufgabenArt::Grenadier: zaehlt = e.gegner == GegnerTyp::Grenadier; break;
            case AufgabenArt::Sniper: zaehlt = e.gegner == GegnerTyp::Sniper; break;
            case AufgabenArt::Juggernaut: zaehlt = e.gegner == GegnerTyp::Juggernaut; break;
            case AufgabenArt::Bomber: zaehlt = e.gegner == GegnerTyp::Bomber; break;
            case AufgabenArt::Schildtraeger: zaehlt = e.gegner == GegnerTyp::Schildtraeger; break;
            default: break;
            }
            if (zaehlt) {
                ++neuerStand;
                geaendert = true;
            }
        } else if (e.art == FortschrittsEreignis::Art::Serie && ta.art == AufgabenArt::Serie && e.serie >= 2) {
            ++neuerStand;
            geaendert = true;
        } else if (e.art == FortschrittsEreignis::Art::Medaille && ta.art == AufgabenArt::InBewegung &&
                   e.medaille == Medaille::InBewegung) {
            ++neuerStand;
            geaendert = true;
        }

        if (!geaendert) continue;
        int& stand = trophaeenStandVon(f, ta.teil);
        stand = std::min(neuerStand, ziel);
        if (stand >= ziel) schalteTrophaeeFrei(f, werte, ta, &meldungen);
    }
}

} // namespace milly
