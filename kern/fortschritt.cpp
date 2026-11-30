#include "kern/fortschritt.h"

#include "kern/zufall.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace milly {

// ---------------------------------------------------------------------------
// Kalender
// ---------------------------------------------------------------------------

int tagNummer(int jahr, int monat, int tag) {
    // Tage seit dem 1.1.1970 (Verfahren „days_from_civil“ von Howard Hinnant).
    const int y = jahr - (monat <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (monat + (monat > 2 ? -3 : 9)) + 2) / 5 + tag - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int montagDerWoche(int tag) {
    // Der 1.1.1970 (Tag 0) war ein Donnerstag; Montag = 0 ... Sonntag = 6.
    const int wochentag = ((tag + 3) % 7 + 7) % 7;
    return tag - wochentag;
}

std::string datumText(int tag) {
    const int z = tag + 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int d = doy - (153 * mp + 2) / 5 + 1;
    const int m = mp + (mp < 10 ? 3 : -9);
    const int y = yoe + era * 400 + (m <= 2 ? 1 : 0);
    char text[32];
    std::snprintf(text, sizeof text, "%02d.%02d.%04d", d, m, y);
    return text;
}

// ---------------------------------------------------------------------------
// Level
// ---------------------------------------------------------------------------

namespace {

LevelStand levelAus(const std::vector<int>& kurve, int xp) {
    LevelStand l;
    std::size_t erreicht = 0;
    while (erreicht < kurve.size() && xp >= kurve[erreicht]) ++erreicht;
    l.level = 1 + static_cast<int>(erreicht);
    const int anfang = erreicht == 0 ? 0 : kurve[erreicht - 1];
    l.xpImLevel = xp - anfang;
    if (erreicht < kurve.size()) {
        l.xpFuersLevel = kurve[erreicht] - anfang;
    } else {
        l.hoechstes = true;
        l.xpFuersLevel = 0;
    }
    return l;
}

bool enthaelt(const std::vector<std::string>& liste, const std::string& id) {
    return std::find(liste.begin(), liste.end(), id) != liste.end();
}

const TarnAufgabe* tarnAufgabe(const FortschrittWerte& fw, const std::string& id) {
    for (const TarnAufgabe& t : fw.tarnmuster) {
        if (t.teil == id) return &t;
    }
    return nullptr;
}

std::string teilName(const Werte& werte, WaffenKlasse k, const std::string& id) {
    const AttachmentWerte* a = findeAttachment(werte, id, k);
    return a ? a->name : id;
}

// "A", "A und B", "A, B und C"
std::string aufzaehlung(const std::vector<std::string>& teile) {
    std::string text;
    for (std::size_t i = 0; i < teile.size(); ++i) {
        if (i > 0) text += i + 1 == teile.size() ? " und " : ", ";
        text += teile[i];
    }
    return text;
}

int& tarnStandVon(WaffenFortschritt& wf, const std::string& id) {
    for (auto& [teil, stand] : wf.tarnStand) {
        if (teil == id) return stand;
    }
    wf.tarnStand.push_back({id, 0});
    return wf.tarnStand.back().second;
}

int tarnStand(const WaffenFortschritt& wf, const std::string& id) {
    for (const auto& [teil, stand] : wf.tarnStand) {
        if (teil == id) return stand;
    }
    return 0;
}

} // namespace

LevelStand spielerLevel(const FortschrittWerte& w, int xp) {
    return levelAus(w.spielerXp, xp);
}

LevelStand waffenLevel(const FortschrittWerte& w, int xp) {
    return levelAus(w.waffenXp, xp);
}

int hoechstesSpielerLevel(const FortschrittWerte& w) {
    return 1 + static_cast<int>(w.spielerXp.size());
}

int hoechstesWaffenLevel(const FortschrittWerte& w) {
    return 1 + static_cast<int>(w.waffenXp.size());
}

// ---------------------------------------------------------------------------
// Was ist frei?
// ---------------------------------------------------------------------------

int teilAbSpielerlevel(const Werte& werte, const std::string& id) {
    const FortschrittWerte& fw = werte.fortschritt;
    for (const auto& [teil, level] : fw.anhaengerAbLevel) {
        if (teil == id) return level;
    }
    for (const auto& [teil, level] : fw.skinAbLevel) {
        if (teil == id) return level;
    }
    return 0;
}

int teilAbWaffenlevel(const Werte& werte, WaffenKlasse klasse, const std::string& id) {
    const FortschrittWerte& fw = werte.fortschritt;
    for (const auto& [teil, level] : fw.teilAbLevel[static_cast<std::size_t>(klasse)]) {
        if (teil == id) return level;
    }
    for (const auto& [teil, level] : fw.anhaengerAbLevel) {
        if (teil == id) return 0;
    }
    for (const auto& [teil, level] : fw.skinAbLevel) {
        if (teil == id) return 0;
    }
    for (const TrophaeenAufgabe& ta : fw.trophaeen) {
        if (ta.teil == id) return 0;
    }
    if (tarnAufgabe(fw, id)) return 0;
    return 1;
}

bool teilFrei(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse, const std::string& id) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen || id.empty()) return true;
    for (const auto& [teil, level] : fw.teilAbLevel[static_cast<std::size_t>(klasse)]) {
        if (teil == id) return waffenLevel(fw, f.waffe(klasse).xp).level >= level;
    }
    for (const auto& [teil, level] : fw.anhaengerAbLevel) {
        if (teil == id) return spielerLevel(fw, f.spielerXp).level >= level;
    }
    for (const TrophaeenAufgabe& ta : fw.trophaeen) {
        if (ta.teil == id) return trophaeeFrei(werte, f, id);
    }
    for (const auto& [teil, level] : fw.skinAbLevel) {
        if (teil == id) return spielerLevel(fw, f.spielerXp).level >= level;
    }
    if (tarnAufgabe(fw, id)) return enthaelt(f.waffe(klasse).tarnFrei, id);
    return true;
}

std::string sperrGrund(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse, const std::string& id) {
    if (teilFrei(werte, f, klasse, id)) return {};
    const FortschrittWerte& fw = werte.fortschritt;
    for (const auto& [teil, level] : fw.teilAbLevel[static_cast<std::size_t>(klasse)]) {
        if (teil == id) return "ab Waffenlevel " + std::to_string(level);
    }
    for (const auto& [teil, level] : fw.anhaengerAbLevel) {
        if (teil == id) return "ab Spielerlevel " + std::to_string(level);
    }
    for (const TrophaeenAufgabe& ta : fw.trophaeen) {
        if (ta.teil == id) return trophaeeSperrGrund(werte, f, id);
    }
    for (const auto& [teil, level] : fw.skinAbLevel) {
        if (teil == id) return "ab Spielerlevel " + std::to_string(level);
    }
    if (const TarnAufgabe* t = tarnAufgabe(fw, id)) {
        if (t->goldAlle) {
            int geschafft = 0;
            for (const WaffenFortschritt& wf : f.waffen) {
                bool hatAlle = !t->nach.empty();
                for (const std::string& vorher : t->nach) hatAlle = hatAlle && enthaelt(wf.tarnFrei, vorher);
                geschafft += hatAlle ? 1 : 0;
            }
            std::vector<std::string> namen;
            for (const std::string& vorher : t->nach) namen.push_back(teilName(werte, klasse, vorher));
            return aufzaehlung(namen) + " an allen " + std::to_string(WAFFEN_ANZAHL) +
                   " Waffen (" + std::to_string(geschafft) + "/" + std::to_string(WAFFEN_ANZAHL) + ")";
        }
        const WaffenFortschritt& wf = f.waffe(klasse);
        std::vector<std::string> fehlt;
        for (const std::string& vorher : t->nach) {
            if (!enthaelt(wf.tarnFrei, vorher)) fehlt.push_back(teilName(werte, klasse, vorher));
        }
        std::string was;
        const bool projektilWaffe = werte.grundwaffe(klasse).projektil &&
                                    werte.grundwaffe(klasse).projektilWirkung == ProjektilWirkung::Explosion;
        const std::string zahl = std::to_string(t->anzahl);
        const bool einer = t->anzahl == 1;
        switch (t->art) {
        case AufgabenArt::Kopfschuesse:
            was = zahl + (projektilWaffe ? " Direkttreffer" : (einer ? " Kopfschuss" : " Kopfschüsse"));
            break;
        case AufgabenArt::Gepanzerte: was = zahl + (einer ? " Gepanzerter" : " Gepanzerte"); break;
        case AufgabenArt::Stuermer: was = zahl + " Stürmer"; break;
        case AufgabenArt::Spezialisten: was = zahl + (einer ? " Spezialist" : " Spezialisten"); break;
        case AufgabenArt::Infiltrator: was = zahl + (einer ? " Infiltrator" : " Infiltratoren"); break;
        case AufgabenArt::Grenadier: was = zahl + (einer ? " Grenadier" : " Grenadiere"); break;
        case AufgabenArt::Sniper: was = zahl + " Sniper"; break;
        case AufgabenArt::Juggernaut: was = zahl + (einer ? " Juggernaut" : " Juggernauts"); break;
        case AufgabenArt::Serie: was = zahl + (einer ? " Serie" : " Serien"); break;
        case AufgabenArt::InBewegung: was = zahl + (einer ? " Kill in Bewegung" : " Kills in Bewegung"); break;
        default: was = zahl + (einer ? " Kill" : " Kills"); break;
        }
        if (!t->nach.empty()) was = zahl + " weitere" + was.substr(zahl.size());
        if (!fehlt.empty()) return "erst " + aufzaehlung(fehlt) + ", dann " + was;
        return was + " mit dieser Waffe (" + std::to_string(tarnStand(wf, id)) + "/" + zahl + ")";
    }
    return "gesperrt";
}

bool waffeFrei(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return true;
    return spielerLevel(fw, f.spielerXp).level >= fw.waffeAbLevel[static_cast<std::size_t>(klasse)];
}

bool rauchFrei(const Werte& werte, const Fortschritt& f) {
    return taktikFrei(werte, f, TaktikArt::Rauch);
}

int perkPlaetze(const Werte& werte, const Fortschritt& f) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return PERK_PLAETZE;
    const int level = spielerLevel(fw, f.spielerXp).level;
    int plaetze = 0;
    for (int ab : fw.perkPlatzAbLevel) plaetze += level >= ab ? 1 : 0;
    return plaetze;
}

bool perkPlatzFrei(const Werte& werte, const Fortschritt& f, int platz) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (platz < 0 || platz >= PERK_PLAETZE) return false;
    if (!fw.geladen) return true;
    return spielerLevel(fw, f.spielerXp).level >= fw.perkPlatzAbLevel[static_cast<std::size_t>(platz)];
}

bool perkFrei(const Werte& werte, const Fortschritt& f, const std::string& id) {
    const PerkWerte* p = findePerk(werte, id);
    if (!p) return false;
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return true;
    return spielerLevel(fw, f.spielerXp).level >= p->abSpielerlevel;
}

Loadout wirksamesLoadout(const Loadout& loadout, const Werte& werte, const Fortschritt* f) {
    Loadout l = loadout;
    if (!f || !werte.fortschritt.geladen) {
        bereinige(l, werte);
        return l;
    }
    if (!waffeFrei(werte, *f, l.primaer)) l.primaer = WaffenKlasse::Sturmgewehr;
    if (!waffeFrei(werte, *f, l.sekundaer)) l.sekundaer = WaffenKlasse::Pistole;
    if (!toedlichFrei(werte, *f, l.toedlich)) l.toedlich = ToedlichArt::Splitter;
    if (l.taktik == TaktikArt::Blend && l.rauch) l.taktik = TaktikArt::Rauch;
    if (!taktikFrei(werte, *f, l.taktik)) l.taktik = TaktikArt::Blend;
    l.rauch = (l.taktik == TaktikArt::Rauch);
    if (!feldFrei(werte, *f, l.feld)) l.feld = FeldAusruestungArt::Munitionskiste;
    // Gesperrte Killserien (Grundgerüst 29.11.2026): Der Platz wird ungültig; ordneKillstreaks (in bereinige unten)
    // füllt ihn mit der ersten freien, noch unbenutzten Serie (UAV, Mörser, Overdrive sind immer frei).
    for (KillstreakArt& ks : l.killstreaks) {
        if (!killstreakFrei(werte, *f, ks)) ks = static_cast<KillstreakArt>(KILLSTREAK_ANZAHL);
    }
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        Bau& bau = l.baue[static_cast<std::size_t>(k)];
        for (std::string& teil : bau.teil) {
            if (!teil.empty() && !teilFrei(werte, *f, static_cast<WaffenKlasse>(k), teil)) teil.clear();
        }
    }
    // Perks (M5d, Schritt 16.4): Jeder steht auf seinem Platz; es zählt nur, was frei ist und dessen Platz frei ist.
    ordnePerks(l.perks, werte);
    for (int i = 0; i < PERK_PLAETZE; ++i) {
        std::string& perk = l.perks[static_cast<std::size_t>(i)];
        if (perk.empty()) continue;
        if (!perkPlatzFrei(werte, *f, i) || !perkFrei(werte, *f, perk)) perk.clear();
    }
    // Falls Waffenmeister aktiv ist, aber keine Spezialwaffe frei ist, fällt der Perk-Platz-3-Effekt weg.
    if (perkWirkung(werte, l).dritterWaffenplatz && !waffeFrei(werte, *f, l.spezial)) {
        for (std::string& perk : l.perks) {
            if (const PerkWerte* p = findePerk(werte, perk); p && p->dritterWaffenplatz) perk.clear();
        }
    }
    bereinige(l, werte);
    return l;
}

Bau erzeugeZufallsBau(const Werte& werte, WaffenKlasse klasse, const Fortschritt* f, Zufall& zufall,
                      bool mitKosmetik, float leerAnteil) {
    Bau bau;
    if (f && !waffeFrei(werte, *f, klasse)) return bau;
    const float leerW = std::clamp(leerAnteil, 0.0f, 1.0f);
    const std::vector<const AttachmentWerte*> alle = teileFuer(werte, klasse);

    // Pro Slot alle freigeschalteten Teile sammeln (deterministische Reihenfolge aus attachments.toml).
    std::array<std::vector<const AttachmentWerte*>, SLOT_ANZAHL> freiProSlot;
    for (const AttachmentWerte* a : alle) {
        if (!a) continue;
        if (!mitKosmetik && istKosmetik(a->slot)) continue;
        if (f && !teilFrei(werte, *f, klasse, a->id)) continue;
        freiProSlot[static_cast<std::size_t>(a->slot)].push_back(a);
    }

    int belegt = 0;
    std::vector<int> verfuegbareSlots;
    std::vector<int> verfuegbareTechnikSlots;
    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        const auto& kandidaten = freiProSlot[static_cast<std::size_t>(i)];
        if (kandidaten.empty()) continue;
        const Slot sl = static_cast<Slot>(i);
        verfuegbareSlots.push_back(i);
        if (!istKosmetik(sl)) verfuegbareTechnikSlots.push_back(i);

        // Kosmetik etwas seltener automatisch füllen (Abwechslung, nicht jeder Zufalls-Bau mit Anhänger).
        const float slotLeer = (sl == Slot::Anhaenger) ? std::max(leerW, 0.55f)
                             : (sl == Slot::Kosmetik ? std::max(leerW, 0.35f) : leerW);
        if (zufall.einheit() < slotLeer) continue;
        const std::uint32_t wahl = zufall.ganzzahl(static_cast<std::uint32_t>(kandidaten.size()));
        bau.in(sl) = kandidaten[wahl]->id;
        ++belegt;
    }

    // Falls trotz verfügbarer Teile zufällig alle Slots leer blieben (und leerW < 1), mindestens einen Slot füllen.
    if (belegt == 0 && leerW < 1.0f && !verfuegbareSlots.empty()) {
        const auto& quelle = !verfuegbareTechnikSlots.empty() ? verfuegbareTechnikSlots : verfuegbareSlots;
        const int slotIdx = quelle[zufall.ganzzahl(static_cast<std::uint32_t>(quelle.size()))];
        const auto& kandidaten = freiProSlot[static_cast<std::size_t>(slotIdx)];
        bau.in(static_cast<Slot>(slotIdx)) = kandidaten[zufall.ganzzahl(static_cast<std::uint32_t>(kandidaten.size()))]->id;
    }

    bereinige(bau, werte, klasse);
    return bau;
}

// ---------------------------------------------------------------------------
// Buchen
// ---------------------------------------------------------------------------

namespace {

// Marke „NEU“ (M5d, Schritt 16.3): merkt sich frisch Freigeschaltetes (höchstens 400 Einträge).
void merkeNeu(Fortschritt& f, const std::string& schluessel) {
    if (schluessel.empty() || enthaelt(f.neu, schluessel)) return;
    if (f.neu.size() >= 400) f.neu.erase(f.neu.begin());
    f.neu.push_back(schluessel);
}

// Was mit diesem Spielerlevel neu frei wird (Namen zum Anzeigen).
std::vector<std::string> neuBeiSpielerlevel(const Werte& werte, int level) {
    const FortschrittWerte& fw = werte.fortschritt;
    std::vector<std::string> neu;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        if (fw.waffeAbLevel[static_cast<std::size_t>(k)] == level) neu.push_back(werte.grundwaffe(static_cast<WaffenKlasse>(k)).name);
    }
    if (fw.rauchAbLevel == level) neu.push_back("Rauchgranate");
    for (int i = 1; i < PERK_PLAETZE; ++i) {
        if (fw.perkPlatzAbLevel[static_cast<std::size_t>(i)] == level) neu.push_back("Perk-Platz " + std::to_string(i + 1));
    }
    for (const PerkWerte& p : werte.perks) {
        if (p.abSpielerlevel == level) neu.push_back("Perk „" + p.name + "“");
    }
    for (const auto& [teil, ab] : fw.anhaengerAbLevel) {
        if (ab == level) neu.push_back(teilName(werte, WaffenKlasse::Sturmgewehr, teil));
    }
    for (const auto& [teil, ab] : fw.skinAbLevel) {
        if (ab == level) neu.push_back(teilName(werte, WaffenKlasse::Sturmgewehr, teil));
    }
    return neu;
}

std::vector<std::string> neuBeiWaffenlevel(const Werte& werte, WaffenKlasse k, int level) {
    std::vector<std::string> neu;
    for (const auto& [teil, ab] : werte.fortschritt.teilAbLevel[static_cast<std::size_t>(k)]) {
        if (ab == level) neu.push_back(teilName(werte, k, teil));
    }
    return neu;
}

void gibSpielerXp(Fortschritt& f, const Werte& werte, int xp, std::vector<FortschrittsMeldung>& meldungen) {
    if (xp <= 0) return;
    const FortschrittWerte& fw = werte.fortschritt;
    const int vorher = spielerLevel(fw, f.spielerXp).level;
    f.spielerXp = static_cast<int>(std::min<long long>(static_cast<long long>(f.spielerXp) + xp, 1000000000LL));
    const int nachher = spielerLevel(fw, f.spielerXp).level;
    for (int level = vorher + 1; level <= nachher; ++level) {
        FortschrittsMeldung m;
        m.art = FortschrittsMeldung::Art::SpielerLevel;
        m.level = level;
        const std::vector<std::string> neu = neuBeiSpielerlevel(werte, level);
        m.text = "Spielerlevel " + std::to_string(level) + (neu.empty() ? "" : " – neu: " + aufzaehlung(neu));
        meldungen.push_back(m);
        // Marke „NEU“ (M5d): Waffen, Perks, Anhänger und Spielerlevel-Skins dieses Levels.
        for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
            if (fw.waffeAbLevel[static_cast<std::size_t>(k)] == level) merkeNeu(f, neuSchluesselWaffe(static_cast<WaffenKlasse>(k)));
        }
        for (const PerkWerte& p : werte.perks) {
            if (p.abSpielerlevel == level) merkeNeu(f, neuSchluesselPerk(p.id));
        }
        for (const auto& [teil, ab] : fw.anhaengerAbLevel) {
            if (ab != level) continue;
            for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
                if (findeAttachment(werte, teil, static_cast<WaffenKlasse>(k))) merkeNeu(f, neuSchluessel(static_cast<WaffenKlasse>(k), teil));
            }
        }
        for (const auto& [teil, ab] : fw.skinAbLevel) {
            if (ab != level) continue;
            for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
                if (findeAttachment(werte, teil, static_cast<WaffenKlasse>(k))) merkeNeu(f, neuSchluessel(static_cast<WaffenKlasse>(k), teil));
            }
        }
    }
}

void gibWaffenXp(Fortschritt& f, const Werte& werte, WaffenKlasse k, int xp, std::vector<FortschrittsMeldung>& meldungen) {
    if (xp <= 0) return;
    const FortschrittWerte& fw = werte.fortschritt;
    WaffenFortschritt& wf = f.waffe(k);
    const int vorher = waffenLevel(fw, wf.xp).level;
    wf.xp = static_cast<int>(std::min<long long>(static_cast<long long>(wf.xp) + xp, 1000000000LL));
    const int nachher = waffenLevel(fw, wf.xp).level;
    for (int level = vorher + 1; level <= nachher; ++level) {
        FortschrittsMeldung m;
        m.art = FortschrittsMeldung::Art::WaffenLevel;
        m.waffe = static_cast<int>(k);
        m.level = level;
        const std::vector<std::string> neu = neuBeiWaffenlevel(werte, k, level);
        m.text = werte.grundwaffe(k).name + " Level " + std::to_string(level) + (neu.empty() ? "" : " – neu: " + aufzaehlung(neu));
        meldungen.push_back(m);
        for (const auto& [teil, ab] : fw.teilAbLevel[static_cast<std::size_t>(k)]) {
            if (ab == level) merkeNeu(f, neuSchluessel(k, teil)); // Marke „NEU“ (M5d)
        }
    }
}

bool istSpezialist(GegnerTyp typ) {
    return istSpezialistGegner(typ);
}

bool tarnZaehlt(AufgabenArt art, const FortschrittsEreignis& e) {
    if (e.art == FortschrittsEreignis::Art::Kill) {
        switch (art) {
        case AufgabenArt::Kills: return true;
        case AufgabenArt::Kopfschuesse: return e.kopf;
        case AufgabenArt::Gepanzerte: return e.gegner == GegnerTyp::Gepanzerter;
        case AufgabenArt::Stuermer: return e.gegner == GegnerTyp::Stuermer;
        case AufgabenArt::Spezialisten: return istSpezialist(e.gegner);
        case AufgabenArt::Infiltrator: return e.gegner == GegnerTyp::Infiltrator;
        case AufgabenArt::Grenadier: return e.gegner == GegnerTyp::Grenadier;
        case AufgabenArt::Sniper: return e.gegner == GegnerTyp::Sniper;
        case AufgabenArt::Juggernaut: return e.gegner == GegnerTyp::Juggernaut;
        default: return false;
        }
    }
    if (e.art == FortschrittsEreignis::Art::Serie) {
        return art == AufgabenArt::Serie && e.serie >= 2;
    }
    if (e.art == FortschrittsEreignis::Art::Medaille) {
        return art == AufgabenArt::InBewegung && e.medaille == Medaille::InBewegung;
    }
    return false;
}

// Tarnmuster-Herausforderungen einer Waffe nach einem Kill, einer Serie oder einer Medaille mit ihr.
void bucheTarnmuster(Fortschritt& f, const Werte& werte, WaffenKlasse k, const FortschrittsEreignis& e,
                     std::vector<FortschrittsMeldung>& meldungen) {
    const FortschrittWerte& fw = werte.fortschritt;
    WaffenFortschritt& wf = f.waffe(k);
    for (const TarnAufgabe& t : fw.tarnmuster) {
        if (t.goldAlle || enthaelt(wf.tarnFrei, t.teil)) continue;
        bool bereit = true;
        for (const std::string& vorher : t.nach) bereit = bereit && enthaelt(wf.tarnFrei, vorher);
        if (!bereit) continue;
        if (!tarnZaehlt(t.art, e)) continue;
        int& stand = tarnStandVon(wf, t.teil);
        ++stand;
        if (stand >= t.anzahl) {
            wf.tarnFrei.push_back(t.teil);
            merkeNeu(f, neuSchluessel(k, t.teil));
            FortschrittsMeldung m;
            m.art = FortschrittsMeldung::Art::Tarnmuster;
            m.waffe = static_cast<int>(k);
            m.text = werte.grundwaffe(k).name + ": Tarnmuster „" + teilName(werte, k, t.teil) + "“ freigeschaltet";
            meldungen.push_back(m);
        }
    }
    // Diamant / Dunkle Materie: sobald alle Waffen alle Muster aus "nach" haben, für alle Waffen.
    for (const TarnAufgabe& t : fw.tarnmuster) {
        if (!t.goldAlle || t.nach.empty()) continue;
        bool alle = true, schonFrei = true;
        for (const WaffenFortschritt& w : f.waffen) {
            for (const std::string& vorher : t.nach) alle = alle && enthaelt(w.tarnFrei, vorher);
            schonFrei = schonFrei && enthaelt(w.tarnFrei, t.teil);
        }
        if (!alle || schonFrei) continue;
        for (WaffenFortschritt& w : f.waffen) {
            if (!enthaelt(w.tarnFrei, t.teil)) w.tarnFrei.push_back(t.teil);
        }
        for (int wk = 0; wk < WAFFEN_ANZAHL; ++wk) merkeNeu(f, neuSchluessel(static_cast<WaffenKlasse>(wk), t.teil));
        FortschrittsMeldung m;
        m.art = FortschrittsMeldung::Art::Tarnmuster;
        m.text = "Tarnmuster „" + teilName(werte, k, t.teil) + "“ für alle Waffen freigeschaltet";
        meldungen.push_back(m);
    }
}

bool aufgabeZaehlt(const AufgabeStand& a, const FortschrittsEreignis& e) {
    if (e.art == FortschrittsEreignis::Art::Welle) return a.vorlage.art == AufgabenArt::Welle;
    if (e.art == FortschrittsEreignis::Art::Serie) return a.vorlage.art == AufgabenArt::Serie && e.serie >= 2;
    if (e.art == FortschrittsEreignis::Art::Medaille) {
        return a.vorlage.art == AufgabenArt::InBewegung && e.medaille == Medaille::InBewegung;
    }
    if (e.art != FortschrittsEreignis::Art::Kill) return false;
    switch (a.vorlage.art) {
    case AufgabenArt::Kills: return true;
    case AufgabenArt::KillsWaffe: return e.quelle == KillQuelle::Waffe && e.waffe == a.vorlage.waffe;
    case AufgabenArt::Kopfschuesse: return e.kopf;
    case AufgabenArt::Messer: return e.quelle == KillQuelle::Messer;
    case AufgabenArt::Granaten: return e.quelle == KillQuelle::Granate;
    case AufgabenArt::Faesser: return e.quelle == KillQuelle::Fass;
    case AufgabenArt::Gepanzerte: return e.gegner == GegnerTyp::Gepanzerter;
    case AufgabenArt::Stuermer: return e.gegner == GegnerTyp::Stuermer;
    case AufgabenArt::Spezialisten: return istSpezialist(e.gegner);
    case AufgabenArt::Infiltrator: return e.gegner == GegnerTyp::Infiltrator;
    case AufgabenArt::Grenadier: return e.gegner == GegnerTyp::Grenadier;
    case AufgabenArt::Sniper: return e.gegner == GegnerTyp::Sniper;
    case AufgabenArt::Juggernaut: return e.gegner == GegnerTyp::Juggernaut;
    case AufgabenArt::Bomber: return e.gegner == GegnerTyp::Bomber;
    case AufgabenArt::Schildtraeger: return e.gegner == GegnerTyp::Schildtraeger;
    case AufgabenArt::Welle:
    case AufgabenArt::Serie:
    case AufgabenArt::InBewegung:
    case AufgabenArt::HardcoreWelle: return false;
    }
    return false;
}

void bucheAufgaben(Fortschritt& f, const Werte& werte, const FortschrittsEreignis& e,
                   std::vector<FortschrittsMeldung>& meldungen) {
    for (int woche = 0; woche < 2; ++woche) {
        std::vector<AufgabeStand>& liste = woche ? f.woechentlich : f.taeglich;
        for (AufgabeStand& a : liste) {
            if (a.erledigt || !aufgabeZaehlt(a, e)) continue;
            if (a.vorlage.art == AufgabenArt::Welle) a.stand = std::max(a.stand, e.welle);
            else ++a.stand;
            if (a.stand < a.vorlage.anzahl) continue;
            a.stand = a.vorlage.anzahl;
            a.erledigt = true;
            FortschrittsMeldung m;
            m.art = FortschrittsMeldung::Art::Aufgabe;
            m.xp = aufgabenXp(a, werte, woche == 1);
            m.text = std::string(woche ? "Wöchentliche" : "Tägliche") + " Aufgabe erledigt: " + aufgabenText(a, werte) +
                     " (+" + std::to_string(m.xp) + " XP)";
            meldungen.push_back(m);
            gibSpielerXp(f, werte, m.xp, meldungen);
        }
    }
}

} // namespace

std::vector<FortschrittsMeldung> bucheEreignis(Fortschritt& f, const Werte& werte, const FortschrittsEreignis& e) {
    std::vector<FortschrittsMeldung> meldungen;
    // Spieler-Profil: Was vor dem Buchen schon frei war (der Vergleich danach setzt die Marke „NEU“).
    const std::vector<std::uint8_t> profilVorher = profilFreiListe(werte, f);
    switch (e.art) {
    case FortschrittsEreignis::Art::Kill: {
        ++f.statistik.kills;
        if (e.kopf) ++f.statistik.kopfschuesse;
        gibSpielerXp(f, werte, e.xp, meldungen);
        if (e.quelle == KillQuelle::Waffe && e.waffe >= 0 && e.waffe < WAFFEN_ANZAHL) {
            const WaffenKlasse k = static_cast<WaffenKlasse>(e.waffe);
            ++f.waffe(k).kills;
            if (e.kopf) ++f.waffe(k).kopfKills;
            gibWaffenXp(f, werte, k, e.xp, meldungen);
            bucheTarnmuster(f, werte, k, e, meldungen);
        }
        break;
    }
    case FortschrittsEreignis::Art::Welle:
        f.statistik.besteWelle = std::max(f.statistik.besteWelle, e.welle);
        if (e.hardcore) f.statistik.besteHardcoreWelle = std::max(f.statistik.besteHardcoreWelle, e.welle);
        break;
    // Spieler-Profil (30.11.2026): dauerhafte Zähler, ohne XP.
    case FortschrittsEreignis::Art::BossSieg: {
        const std::size_t g = static_cast<std::size_t>(e.gegner);
        if (istBossGegner(e.gegner) && g < f.statistik.bossSiege.size() && f.statistik.bossSiege[g] < 1000000000) {
            ++f.statistik.bossSiege[g];
        }
        break;
    }
    case FortschrittsEreignis::Art::Wiederbelebung:
        if (f.statistik.wiederbelebungen < 1000000000) ++f.statistik.wiederbelebungen;
        break;
    case FortschrittsEreignis::Art::Zwischenziel:
    case FortschrittsEreignis::Art::TeamBonus:
        gibSpielerXp(f, werte, e.xp, meldungen);
        break;
    // M5a: Serien und Medaillen bringen Bonus-XP nur fürs Spielerlevel und werden gezählt (plus Tarnmuster-Fortschritt).
    case FortschrittsEreignis::Art::Serie:
        f.statistik.besteSerie = std::max(f.statistik.besteSerie, e.serie);
        gibSpielerXp(f, werte, e.xp, meldungen);
        if (e.serie >= 2 && e.quelle == KillQuelle::Waffe && e.waffe >= 0 && e.waffe < WAFFEN_ANZAHL) {
            bucheTarnmuster(f, werte, static_cast<WaffenKlasse>(e.waffe), e, meldungen);
        }
        break;
    case FortschrittsEreignis::Art::Medaille: {
        const std::size_t m = static_cast<std::size_t>(e.medaille);
        if (m < f.statistik.medaillen.size()) ++f.statistik.medaillen[m];
        gibSpielerXp(f, werte, e.xp, meldungen);
        if (e.medaille == Medaille::InBewegung && e.quelle == KillQuelle::Waffe && e.waffe >= 0 && e.waffe < WAFFEN_ANZAHL) {
            bucheTarnmuster(f, werte, static_cast<WaffenKlasse>(e.waffe), e, meldungen);
        }
        break;
    }
    }
    bucheAufgaben(f, werte, e, meldungen);
    bucheTrophaeen(f, werte, e, meldungen);
    bucheProfilNeu(f, werte, profilVorher, &meldungen);
    return meldungen;
}

void bucheRundenEnde(Fortschritt& f, int welle, float sekunden) {
    ++f.statistik.runden;
    f.statistik.besteWelle = std::max(f.statistik.besteWelle, welle);
    f.statistik.spielzeit += std::max(sekunden, 0.0f);
}

void bucheRundenEnde(Fortschritt& f, int welle, float sekunden, const AnzeigeZustand& runde) {
    bucheRundenEnde(f, welle, sekunden);
    f.statistik.laengsterTreffer = std::max(f.statistik.laengsterTreffer, std::min(runde.laengsterTreffer, 100000.0f));
    f.statistik.besteKills = std::max(f.statistik.besteKills, runde.kills);
    for (int k = 0; k < WAFFEN_ANZAHL && k < WAFFEN_ZAEHLER; ++k) {
        WaffenFortschritt& wf = f.waffen[static_cast<std::size_t>(k)];
        const WaffenZaehler& z = runde.waffen[static_cast<std::size_t>(k)];
        wf.schuesse = static_cast<int>(std::min<long long>(static_cast<long long>(wf.schuesse) + std::max(z.schuesse, 0), 1000000000LL));
        wf.treffer = static_cast<int>(std::min<long long>(static_cast<long long>(wf.treffer) + std::max(z.treffer, 0), 1000000000LL));
    }
}

void bucheRundenEnde(Fortschritt& f, const Werte& werte, int welle, float sekunden, const AnzeigeZustand& runde) {
    const std::vector<std::uint8_t> profilVorher = profilFreiListe(werte, f);
    bucheRundenEnde(f, welle, sekunden, runde);
    bucheProfilNeu(f, werte, profilVorher, nullptr);
}

// --- Marke „NEU“ -----------------------------------------------------------------------

std::string neuSchluessel(WaffenKlasse klasse, const std::string& teil) {
    return std::string(waffenKennung(klasse)) + ":" + teil;
}

std::string neuSchluesselPerk(const std::string& id) {
    return "perk:" + id;
}

std::string neuSchluesselWaffe(WaffenKlasse klasse) {
    return std::string("waffe:") + waffenKennung(klasse);
}

bool istNeu(const Fortschritt& f, const std::string& schluessel) {
    return enthaelt(f.neu, schluessel);
}

bool nimmNeu(Fortschritt& f, const std::string& schluessel) {
    const auto ort = std::find(f.neu.begin(), f.neu.end(), schluessel);
    if (ort == f.neu.end()) return false;
    f.neu.erase(ort);
    return true;
}

// --- „Fast geschafft!“ -------------------------------------------------------------------

std::vector<NaechstesZiel> naechsteZiele(const Fortschritt& f, const Werte& werte, std::size_t anzahl) {
    std::vector<NaechstesZiel> ziele;
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return ziele;
    auto nurNoch = [](int fehlt) { return std::string(fehlt <= 10 ? "Nur noch " : "Noch ") + std::to_string(fehlt); };

    // Nächstes Spielerlevel.
    const LevelStand sl = spielerLevel(fw, f.spielerXp);
    if (!sl.hoechstes && sl.xpFuersLevel > 0) {
        NaechstesZiel z;
        z.art = NaechstesZiel::Art::SpielerLevel;
        z.fehlt = sl.xpFuersLevel - sl.xpImLevel;
        z.anteil = static_cast<float>(sl.xpImLevel) / static_cast<float>(sl.xpFuersLevel);
        z.text = std::to_string(z.fehlt) + " XP bis Spielerlevel " + std::to_string(sl.level + 1);
        ziele.push_back(z);
    }
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(k);
        const WaffenFortschritt& wf = f.waffe(klasse);
        // Nur Waffen, mit denen der Spieler schon gespielt hat.
        if (!waffeFrei(werte, f, klasse) || (wf.xp <= 0 && wf.kills <= 0)) continue;
        const std::string name = werte.grundwaffe(klasse).name;
        const LevelStand wl = waffenLevel(fw, wf.xp);
        if (!wl.hoechstes && wl.xpFuersLevel > 0) {
            NaechstesZiel z;
            z.art = NaechstesZiel::Art::WaffenLevel;
            z.waffe = k;
            z.fehlt = wl.xpFuersLevel - wl.xpImLevel;
            z.anteil = static_cast<float>(wl.xpImLevel) / static_cast<float>(wl.xpFuersLevel);
            z.text = std::to_string(z.fehlt) + " XP bis " + name + " Level " + std::to_string(wl.level + 1);
            ziele.push_back(z);
        }
        for (const TarnAufgabe& t : fw.tarnmuster) {
            if (t.goldAlle || t.anzahl <= 0 || enthaelt(wf.tarnFrei, t.teil)) continue;
            bool bereit = true;
            for (const std::string& vorher : t.nach) bereit = bereit && enthaelt(wf.tarnFrei, vorher);
            if (!bereit) continue;
            int stand = 0;
            for (const auto& [id, n] : wf.tarnStand) stand = id == t.teil ? n : stand;
            NaechstesZiel z;
            z.art = NaechstesZiel::Art::Tarnmuster;
            z.waffe = k;
            z.fehlt = std::max(t.anzahl - stand, 1);
            z.anteil = std::clamp(static_cast<float>(stand) / static_cast<float>(t.anzahl), 0.0f, 1.0f);
            const bool einer = z.fehlt == 1;
            const bool projektilWaffe = werte.grundwaffe(klasse).projektil &&
                                    werte.grundwaffe(klasse).projektilWirkung == ProjektilWirkung::Explosion;
            const char* was = einer ? "Kill" : "Kills";
            switch (t.art) {
            case AufgabenArt::Kopfschuesse:
                was = projektilWaffe ? "Direkttreffer" : (einer ? "Kopfschuss" : "Kopfschüsse");
                break;
            case AufgabenArt::Gepanzerte: was = einer ? "Gepanzerter" : "Gepanzerte"; break;
            case AufgabenArt::Stuermer: was = "Stürmer"; break;
            case AufgabenArt::Spezialisten: was = einer ? "Spezialist" : "Spezialisten"; break;
            case AufgabenArt::Infiltrator: was = einer ? "Infiltrator" : "Infiltratoren"; break;
            case AufgabenArt::Grenadier: was = einer ? "Grenadier" : "Grenadiere"; break;
            case AufgabenArt::Sniper: was = "Sniper"; break;
            case AufgabenArt::Juggernaut: was = einer ? "Juggernaut" : "Juggernauts"; break;
            case AufgabenArt::Serie: was = einer ? "Serie" : "Serien"; break;
            case AufgabenArt::InBewegung: was = einer ? "Kill in Bewegung" : "Kills in Bewegung"; break;
            default: break;
            }
            z.text = nurNoch(z.fehlt) + " " + was + " bis " + teilName(werte, klasse, t.teil) + " (" + name + ")";
            ziele.push_back(z);
        }
    }
    // Offene Aufgaben (Welle-Aufgaben zählen pro Runde und stehen deshalb nicht hier).
    for (int woche = 0; woche < 2; ++woche) {
        for (const AufgabeStand& a : woche ? f.woechentlich : f.taeglich) {
            if (a.erledigt || a.vorlage.art == AufgabenArt::Welle || a.vorlage.anzahl <= 0) continue;
            NaechstesZiel z;
            z.art = NaechstesZiel::Art::Aufgabe;
            z.fehlt = std::max(a.vorlage.anzahl - a.stand, 1);
            z.anteil = std::clamp(static_cast<float>(a.stand) / static_cast<float>(a.vorlage.anzahl), 0.0f, 1.0f);
            z.text = nurNoch(z.fehlt) + " für die " + (woche ? "Wochen-Aufgabe" : "Aufgabe von heute") + " „" +
                     aufgabenText(a, werte) + "“ (+" + std::to_string(aufgabenXp(a, werte, woche == 1)) + " XP)";
            ziele.push_back(z);
        }
    }
    std::stable_sort(ziele.begin(), ziele.end(), [](const NaechstesZiel& a, const NaechstesZiel& b) { return a.anteil > b.anteil; });
    if (ziele.size() > anzahl) ziele.resize(anzahl);
    return ziele;
}

// ---------------------------------------------------------------------------
// Tägliche und wöchentliche Aufgaben
// ---------------------------------------------------------------------------

namespace {

void zieheAufgaben(std::vector<AufgabeStand>& ziel, const std::vector<AufgabenVorlage>& vorrat, int anzahl, int standardXp,
                   std::uint64_t saat, const Werte& werte, const Fortschritt& f) {
    // Nur Aufgaben, die man mit den freigeschalteten Waffen schaffen kann.
    std::vector<AufgabenVorlage> moeglich;
    for (const AufgabenVorlage& v : vorrat) {
        if (v.art == AufgabenArt::KillsWaffe && !waffeFrei(werte, f, static_cast<WaffenKlasse>(v.waffe))) continue;
        moeglich.push_back(v);
    }
    Zufall zufall(saat);
    // Mischen (Fisher-Yates) und die ersten nehmen: keine Aufgabe doppelt.
    for (std::size_t i = moeglich.size(); i > 1; --i) {
        const std::size_t j = zufall.ganzzahl(static_cast<std::uint32_t>(i));
        std::swap(moeglich[i - 1], moeglich[j]);
    }
    ziel.clear();
    for (std::size_t i = 0; i < moeglich.size() && static_cast<int>(i) < anzahl; ++i) {
        AufgabeStand a;
        a.vorlage = moeglich[i];
        if (a.vorlage.xp <= 0) a.vorlage.xp = standardXp;
        ziel.push_back(a);
    }
}

} // namespace

bool aktualisiereAufgaben(Fortschritt& f, const Werte& werte, int heute) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen) return false;
    bool neu = false;
    if (f.aufgabenTag != heute) {
        zieheAufgaben(f.taeglich, fw.taeglich, fw.taeglichAnzahl, fw.taeglichXp,
                      f.saat ^ (static_cast<std::uint64_t>(heute) * 0x9E3779B97F4A7C15ull), werte, f);
        f.aufgabenTag = heute;
        neu = true;
    }
    const int woche = montagDerWoche(heute);
    if (f.aufgabenWoche != woche) {
        zieheAufgaben(f.woechentlich, fw.woechentlich, fw.woechentlichAnzahl, fw.woechentlichXp,
                      f.saat ^ (static_cast<std::uint64_t>(woche) * 0xC2B2AE3D27D4EB4Full + 0x165667B19E3779F9ull), werte, f);
        f.aufgabenWoche = woche;
        neu = true;
    }
    return neu;
}

std::string aufgabenText(const AufgabeStand& a, const Werte& werte) {
    const int n = a.vorlage.anzahl;
    const std::string zahl = std::to_string(n);
    switch (a.vorlage.art) {
    case AufgabenArt::Kills: return zahl + (n == 1 ? " Kill" : " Kills");
    case AufgabenArt::KillsWaffe: {
        const std::string waffe = a.vorlage.waffe >= 0 && a.vorlage.waffe < WAFFEN_ANZAHL
                                      ? werte.grundwaffe(static_cast<WaffenKlasse>(a.vorlage.waffe)).name
                                      : std::string("?");
        return zahl + (n == 1 ? " Kill" : " Kills") + " mit " + waffe;
    }
    case AufgabenArt::Kopfschuesse: return zahl + (n == 1 ? " Kill mit Kopfschuss" : " Kills mit Kopfschuss");
    case AufgabenArt::Messer: return zahl + (n == 1 ? " Kill" : " Kills") + " mit dem Messer";
    case AufgabenArt::Granaten: return zahl + (n == 1 ? " Kill" : " Kills") + " mit Handgranaten";
    case AufgabenArt::Faesser: return zahl + (n == 1 ? " Kill" : " Kills") + " mit explodierenden Fässern";
    case AufgabenArt::Gepanzerte: return n == 1 ? "1 Gepanzerten ausschalten" : zahl + " Gepanzerte ausschalten";
    case AufgabenArt::Stuermer: return zahl + " Stürmer ausschalten";
    case AufgabenArt::Welle: return "Erreiche Welle " + zahl;
    case AufgabenArt::Spezialisten: return zahl + " Spezialisten ausschalten";
    case AufgabenArt::Infiltrator: return n == 1 ? "1 Infiltrator ausschalten" : zahl + " Infiltratoren ausschalten";
    case AufgabenArt::Grenadier: return n == 1 ? "1 Grenadier ausschalten" : zahl + " Grenadiere ausschalten";
    case AufgabenArt::Sniper: return zahl + " Sniper ausschalten";
    case AufgabenArt::Juggernaut: return n == 1 ? "1 Juggernaut ausschalten" : zahl + " Juggernauts ausschalten";
    case AufgabenArt::Serie: return zahl + (n == 1 ? " Serie" : " Serien");
    case AufgabenArt::InBewegung: return zahl + (n == 1 ? " Kill in Bewegung" : " Kills in Bewegung");
    case AufgabenArt::Bomber: return zahl + " Bomber ausschalten";
    case AufgabenArt::Schildtraeger: return zahl + " Schildträger ausschalten";
    case AufgabenArt::HardcoreWelle: return "Erreiche Welle " + zahl + " (Hardcore)";
    }
    return zahl;
}

int aufgabenXp(const AufgabeStand& a, const Werte& werte, bool woechentlich) {
    if (a.vorlage.xp > 0) return a.vorlage.xp;
    return woechentlich ? werte.fortschritt.woechentlichXp : werte.fortschritt.taeglichXp;
}

// ---------------------------------------------------------------------------
// Datei
// ---------------------------------------------------------------------------

namespace {

toml::array aufgabenAlsToml(const std::vector<AufgabeStand>& liste) {
    toml::array a;
    for (const AufgabeStand& s : liste) {
        toml::table t;
        t.insert("aufgabe", aufgabenKennung(s.vorlage.art));
        if (s.vorlage.waffe >= 0 && s.vorlage.waffe < WAFFEN_ANZAHL) {
            t.insert("waffe", waffenKennung(static_cast<WaffenKlasse>(s.vorlage.waffe)));
        }
        t.insert("anzahl", s.vorlage.anzahl);
        t.insert("xp", s.vorlage.xp);
        t.insert("stand", s.stand);
        t.insert("erledigt", s.erledigt);
        a.push_back(std::move(t));
    }
    return a;
}

std::vector<AufgabeStand> aufgabenAusToml(const toml::array* a) {
    std::vector<AufgabeStand> liste;
    if (!a) return liste;
    for (const toml::node& n : *a) {
        const toml::table* t = n.as_table();
        if (!t) continue;
        const std::optional<AufgabenArt> art = aufgabeAusKennung((*t)["aufgabe"].value_or(std::string()));
        if (!art) continue;
        AufgabeStand s;
        s.vorlage.art = *art;
        if (const std::optional<WaffenKlasse> k = waffeAusKennung((*t)["waffe"].value_or(std::string()))) {
            s.vorlage.waffe = static_cast<int>(*k);
        }
        if (s.vorlage.art == AufgabenArt::KillsWaffe && s.vorlage.waffe < 0) continue;
        s.vorlage.anzahl = std::max(1, static_cast<int>((*t)["anzahl"].value_or(std::int64_t{1})));
        s.vorlage.xp = std::max(0, static_cast<int>((*t)["xp"].value_or(std::int64_t{0})));
        s.stand = std::clamp(static_cast<int>((*t)["stand"].value_or(std::int64_t{0})), 0, s.vorlage.anzahl);
        s.erledigt = (*t)["erledigt"].value_or(false);
        liste.push_back(s);
    }
    return liste;
}

template <typename Sicht>
int ganz(const Sicht& n, int standard = 0) {
    const std::int64_t wert = n.value_or(static_cast<std::int64_t>(standard));
    return static_cast<int>(std::clamp<std::int64_t>(wert, 0, 1000000000));
}

} // namespace

std::string alsText(const Fortschritt& f) {
    toml::table t;
    t.insert("version", 1);
    t.insert("spieler_xp", f.spielerXp);
    t.insert("saat", static_cast<std::int64_t>(f.saat & 0x3FFFFFFFFFFFFFFFull));

    toml::table waffen;
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const WaffenFortschritt& wf = f.waffen[static_cast<std::size_t>(k)];
        toml::table w;
        w.insert("xp", wf.xp);
        w.insert("kills", wf.kills);
        w.insert("kopf_kills", wf.kopfKills);
        w.insert("kills_vor_kopfzaehlung", wf.killsVorKopfzaehlung);
        w.insert("schuesse", wf.schuesse);
        w.insert("treffer", wf.treffer);
        toml::array frei;
        for (const std::string& id : wf.tarnFrei) frei.push_back(id);
        w.insert("tarnmuster", std::move(frei));
        toml::table stand;
        for (const auto& [id, n] : wf.tarnStand) stand.insert(id, n);
        w.insert("tarn_stand", std::move(stand));
        waffen.insert(waffenKennung(static_cast<WaffenKlasse>(k)), std::move(w));
    }
    t.insert("waffen", std::move(waffen));

    toml::table aufgaben;
    aufgaben.insert("tag", f.aufgabenTag);
    aufgaben.insert("woche", f.aufgabenWoche);
    aufgaben.insert("taeglich", aufgabenAlsToml(f.taeglich));
    aufgaben.insert("woechentlich", aufgabenAlsToml(f.woechentlich));
    t.insert("aufgaben", std::move(aufgaben));

    toml::table statistik;
    statistik.insert("runden", f.statistik.runden);
    statistik.insert("kills", f.statistik.kills);
    statistik.insert("kopfschuesse", f.statistik.kopfschuesse);
    statistik.insert("beste_welle", f.statistik.besteWelle);
    statistik.insert("spielzeit_sekunden", f.statistik.spielzeit);
    statistik.insert("beste_serie", f.statistik.besteSerie);
    statistik.insert("laengster_treffer", static_cast<double>(f.statistik.laengsterTreffer));
    statistik.insert("beste_kills", f.statistik.besteKills);
    toml::table medaillen;
    for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
        medaillen.insert(medaillenKennung(static_cast<Medaille>(m)), f.statistik.medaillen[static_cast<std::size_t>(m)]);
    }
    statistik.insert("medaillen", std::move(medaillen));
    // Spieler-Profil (30.11.2026): neue Zähler. Nur geschrieben, wenn etwas gezählt wurde – ein Spielstand ohne
    // sie bleibt Zeichen für Zeichen wie vorher.
    if (f.statistik.besteHardcoreWelle > 0) statistik.insert("beste_hardcore_welle", f.statistik.besteHardcoreWelle);
    if (f.statistik.wiederbelebungen > 0) statistik.insert("wiederbelebungen", f.statistik.wiederbelebungen);
    toml::table bossSiege;
    for (int g = 0; g < GEGNER_TYPEN; ++g) {
        const char* kennung = bossKennung(g);
        const int siege = f.statistik.bossSiege[static_cast<std::size_t>(g)];
        if (kennung && siege > 0) bossSiege.insert(kennung, siege);
    }
    if (!bossSiege.empty()) statistik.insert("boss_siege", std::move(bossSiege));
    t.insert("statistik", std::move(statistik));
    // M5d, Schritt 16.3: frisch Freigeschaltetes, das in der Werkbank noch die Marke „NEU“ trägt.
    toml::array neu;
    for (const std::string& schluessel : f.neu) neu.push_back(schluessel);
    t.insert("neu", std::move(neu));
    // Trophäen-Anhänger
    if (!f.trophaeenFrei.empty()) {
        toml::array tf;
        for (const std::string& s : f.trophaeenFrei) tf.push_back(s);
        t.insert("trophaeen_frei", std::move(tf));
    }
    if (!f.trophaeenStand.empty()) {
        toml::table ts;
        for (const auto& [id, n] : f.trophaeenStand) ts.insert(id, n);
        t.insert("trophaeen_stand", std::move(ts));
    }

    std::ostringstream text;
    text << "# Spielstand von Milly (Level, Freischaltungen, Tarnmuster, Aufgaben).\n";
    text << "# Wird vom Spiel geschrieben: nach jeder Welle, am Rundenende und beim Beenden.\n";
    text << "# Die Fassung davor liegt daneben als Sicherung.\n\n";
    text << t << "\n";
    return text.str();
}

bool fortschrittAusText(const std::string& text, Fortschritt* ziel, std::string* fehler) {
    toml::table t;
    try {
        t = toml::parse(text);
    } catch (const toml::parse_error& e) {
        if (fehler) {
            std::ostringstream m;
            m << "Zeile " << e.source().begin.line << ": " << e.description();
            *fehler = m.str();
        }
        return false;
    }
    const std::optional<std::int64_t> version = t["version"].value<std::int64_t>();
    if (!version || *version != 1 || !t["spieler_xp"].value<std::int64_t>()) {
        if (fehler) *fehler = "Kein gültiger Spielstand (version oder spieler_xp fehlt).";
        return false;
    }
    Fortschritt f;
    f.spielerXp = ganz(t["spieler_xp"]);
    f.saat = static_cast<std::uint64_t>(t["saat"].value_or(std::int64_t{1}));
    for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
        const auto w = t["waffen"][waffenKennung(static_cast<WaffenKlasse>(k))];
        WaffenFortschritt& wf = f.waffen[static_cast<std::size_t>(k)];
        wf.xp = ganz(w["xp"]);
        wf.kills = ganz(w["kills"]);
        // M5d, Schritt 16: fehlen in alten Spielständen und beginnen dann bei 0.
        wf.kopfKills = ganz(w["kopf_kills"]);
        // Alter Spielstand: Die bisherigen Kills zählen nicht für die Kopfschuss-Quote (sonst wäre sie zu niedrig).
        wf.killsVorKopfzaehlung = w["kopf_kills"] ? std::min(ganz(w["kills_vor_kopfzaehlung"]), wf.kills) : wf.kills;
        wf.schuesse = ganz(w["schuesse"]);
        wf.treffer = ganz(w["treffer"]);
        if (const toml::array* frei = w["tarnmuster"].as_array()) {
            for (const toml::node& n : *frei) {
                if (const std::optional<std::string> id = n.value<std::string>(); id && !enthaelt(wf.tarnFrei, *id)) {
                    wf.tarnFrei.push_back(*id);
                }
            }
        }
        if (const toml::table* stand = w["tarn_stand"].as_table()) {
            for (const auto& [id, n] : *stand) {
                wf.tarnStand.push_back({std::string(id.str()), static_cast<int>(std::max<std::int64_t>(n.value_or(std::int64_t{0}), 0))});
            }
        }
    }
    f.aufgabenTag = static_cast<int>(t["aufgaben"]["tag"].value_or(std::int64_t{-1}));
    f.aufgabenWoche = static_cast<int>(t["aufgaben"]["woche"].value_or(std::int64_t{-1}));
    f.taeglich = aufgabenAusToml(t["aufgaben"]["taeglich"].as_array());
    f.woechentlich = aufgabenAusToml(t["aufgaben"]["woechentlich"].as_array());
    f.statistik.runden = ganz(t["statistik"]["runden"]);
    f.statistik.kills = ganz(t["statistik"]["kills"]);
    f.statistik.kopfschuesse = ganz(t["statistik"]["kopfschuesse"]);
    f.statistik.besteWelle = ganz(t["statistik"]["beste_welle"]);
    f.statistik.spielzeit = std::max(t["statistik"]["spielzeit_sekunden"].value_or(0.0), 0.0);
    // M5a (fehlt in älteren Spielständen, dann 0).
    f.statistik.besteSerie = ganz(t["statistik"]["beste_serie"]);
    f.statistik.laengsterTreffer =
        static_cast<float>(std::clamp(t["statistik"]["laengster_treffer"].value_or(0.0), 0.0, 100000.0));
    f.statistik.besteKills = ganz(t["statistik"]["beste_kills"]);
    for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
        f.statistik.medaillen[static_cast<std::size_t>(m)] = ganz(t["statistik"]["medaillen"][medaillenKennung(static_cast<Medaille>(m))]);
    }
    // Spieler-Profil (fehlt in älteren Spielständen, dann 0).
    f.statistik.besteHardcoreWelle = ganz(t["statistik"]["beste_hardcore_welle"]);
    f.statistik.wiederbelebungen = ganz(t["statistik"]["wiederbelebungen"]);
    for (int g = 0; g < GEGNER_TYPEN; ++g) {
        if (const char* kennung = bossKennung(g)) {
            f.statistik.bossSiege[static_cast<std::size_t>(g)] = ganz(t["statistik"]["boss_siege"][kennung]);
        }
    }
    if (const toml::array* neu = t["neu"].as_array()) {
        for (const toml::node& n : *neu) {
            const std::optional<std::string> schluessel = n.value<std::string>();
            if (!schluessel || schluessel->empty()) continue;
            constexpr std::string_view pfx = ":trophaee_prestige_stern";
            if (schluessel->size() >= pfx.size() &&
                schluessel->compare(schluessel->size() - pfx.size(), pfx.size(), pfx) == 0) {
                continue;
            }
            if (f.neu.size() < 400 && !enthaelt(f.neu, *schluessel)) f.neu.push_back(*schluessel);
        }
    }
    const toml::array* tf = t["trophaeen_frei"].as_array();
    if (!tf) tf = t["trophaeen"].as_array();
    if (tf) {
        for (const toml::node& n : *tf) {
            const std::optional<std::string> s = n.value<std::string>();
            if (s && !s->empty() && *s != "trophaee_prestige_stern" && f.trophaeenFrei.size() < 200 &&
                !enthaelt(f.trophaeenFrei, *s)) {
                f.trophaeenFrei.push_back(*s);
            }
        }
    }
    if (const toml::table* ts = t["trophaeen_stand"].as_table()) {
        for (const auto& [id, n] : *ts) {
            if (id.str() == "trophaee_prestige_stern") continue;
            f.trophaeenStand.push_back({std::string(id.str()), static_cast<int>(std::max<std::int64_t>(n.value_or(std::int64_t{0}), 0))});
        }
    }
    *ziel = f;
    return true;
}

namespace {

std::string mitZusatz(const std::string& datei, const char* zusatz) {
    const std::string endung = ".toml";
    if (datei.size() > endung.size() && datei.compare(datei.size() - endung.size(), endung.size(), endung) == 0) {
        return datei.substr(0, datei.size() - endung.size()) + "." + zusatz + endung;
    }
    return datei + "." + zusatz;
}

// 0 = Datei fehlt, 1 = gelesen, 2 = kaputt
int liesDatei(const std::string& datei, Fortschritt* f, std::string* fehler) {
    std::error_code ec;
    if (!std::filesystem::exists(datei, ec)) return 0;
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) return 2;
    std::ostringstream inhalt;
    inhalt << ein.rdbuf();
    return fortschrittAusText(inhalt.str(), f, fehler) ? 1 : 2;
}

} // namespace

std::string sicherungVon(const std::string& datei) {
    return mitZusatz(datei, "sicherung");
}

std::string kaputtVon(const std::string& datei) {
    return mitZusatz(datei, "kaputt");
}

LadeErgebnis ladeFortschritt(const std::string& datei) {
    LadeErgebnis e;
    std::string fehler;
    const int haupt = liesDatei(datei, &e.fortschritt, &fehler);
    if (haupt == 1) return e;

    std::string fehlerSicherung;
    const int sicherung = liesDatei(sicherungVon(datei), &e.fortschritt, &fehlerSicherung);
    if (haupt == 2) {
        e.hauptKaputt = true;
        if (sicherung == 1) {
            e.ausSicherung = true;
            e.meldung = "Der Spielstand war beschädigt (" + fehler + "). Die Sicherung wurde geladen; die beschädigte Datei " +
                        "wird beim nächsten Speichern als " + kaputtVon(datei) + " aufgehoben.";
        } else {
            e.neu = true;
            e.fortschritt = Fortschritt{};
            e.meldung = "Der Spielstand war beschädigt (" + fehler + ") und die Sicherung nicht lesbar. Neuer Spielstand; " +
                        "die beschädigte Datei wird als " + kaputtVon(datei) + " aufgehoben.";
        }
        return e;
    }
    // Kein Spielstand: vielleicht ist nur die Sicherung da (z. B. nach einem Absturz beim Speichern).
    if (sicherung == 1) {
        e.ausSicherung = true;
        e.meldung = "Der Spielstand fehlte; die Sicherung wurde geladen.";
    } else {
        e.neu = true;
        e.fortschritt = Fortschritt{};
    }
    return e;
}

bool speichereFortschritt(const Fortschritt& f, const std::string& datei, bool* hauptKaputt, std::string* fehler) {
    namespace fs = std::filesystem;
    const std::string zwischen = mitZusatz(datei, "neu");
    {
        std::ofstream aus(zwischen, std::ios::binary | std::ios::trunc);
        if (!aus) {
            if (fehler) *fehler = "Die Datei " + zwischen + " lässt sich nicht schreiben.";
            return false;
        }
        aus << alsText(f);
        aus.flush();
        if (!aus) {
            if (fehler) *fehler = "Beim Schreiben von " + zwischen + " ging etwas schief.";
            return false;
        }
    }
    std::error_code ec;
    if (fs::exists(datei, ec)) {
        if (hauptKaputt && *hauptKaputt) {
            // Die kaputte Datei nicht zur Sicherung machen (die gute Sicherung bleibt), sondern beiseitelegen.
            fs::remove(kaputtVon(datei), ec);
            fs::rename(datei, kaputtVon(datei), ec);
            if (ec) {
                if (fehler) *fehler = "Der beschädigte Spielstand ließ sich nicht beiseitelegen: " + ec.message();
                return false;
            }
        } else {
            fs::copy_file(datei, sicherungVon(datei), fs::copy_options::overwrite_existing, ec);
            if (ec) {
                if (fehler) *fehler = "Die Sicherung ließ sich nicht schreiben: " + ec.message();
                return false;
            }
        }
    }
    if (hauptKaputt) *hauptKaputt = false;
    fs::rename(zwischen, datei, ec);
    if (ec) {
        ec.clear();
        fs::remove(datei, ec);
        fs::rename(zwischen, datei, ec);
        if (ec) {
            if (fehler) *fehler = "Der Spielstand ließ sich nicht ersetzen: " + ec.message();
            return false;
        }
    }
    return true;
}

} // namespace milly
