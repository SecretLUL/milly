// Spieler-Profil (30.11.2026): Charakter-Skins, Accessoires, Profilbilder und Banner.
// Was es gibt, steht in fortschritt.toml ([profil.<id>]); hier steht, wann ein Teil frei ist.
#include "kern/fortschritt.h"

#include <algorithm>
#include <string>

namespace milly {

namespace {

// Was der Spieler für diese Bedingung bisher erreicht hat (ohne Begrenzung auf das Ziel).
int erreicht(const ProfilTeilWerte& p, const Fortschritt& f, int level) {
    const Statistik& s = f.statistik;
    switch (p.bedingung) {
    case ProfilBedingung::Frei: return 0;
    case ProfilBedingung::Spielerlevel: return level;
    case ProfilBedingung::Kills: return s.kills;
    case ProfilBedingung::Kopfschuesse: return s.kopfschuesse;
    case ProfilBedingung::BesteWelle: return s.besteWelle;
    case ProfilBedingung::Runden: return s.runden;
    case ProfilBedingung::SpielzeitStunden:
        return static_cast<int>(std::min(std::max(s.spielzeit, 0.0) / 3600.0, 1000000.0));
    case ProfilBedingung::Medaille:
        return p.medaille >= 0 && p.medaille < MEDAILLEN_ANZAHL ? s.medaillen[static_cast<std::size_t>(p.medaille)] : 0;
    case ProfilBedingung::BossSieg:
        return p.gegner >= 0 && p.gegner < GEGNER_TYPEN ? s.bossSiege[static_cast<std::size_t>(p.gegner)] : 0;
    case ProfilBedingung::WellenBossSiege: {
        // Die vier Wellen-Bosse zusammen; der Endboss VEX hat seine eigene Bedingung (boss_sieg).
        long long summe = 0;
        for (int g = 0; g < GEGNER_TYPEN; ++g) {
            const GegnerTyp typ = static_cast<GegnerTyp>(g);
            if (istBossGegner(typ) && !istEndboss(typ)) summe += s.bossSiege[static_cast<std::size_t>(g)];
        }
        return static_cast<int>(std::min<long long>(summe, 1000000000LL));
    }
    case ProfilBedingung::HardcoreWelle: return s.besteHardcoreWelle;
    case ProfilBedingung::Wiederbelebungen: return s.wiederbelebungen;
    }
    return 0;
}

bool istFrei(const ProfilTeilWerte& p, const Fortschritt& f, int level) {
    return p.bedingung == ProfilBedingung::Frei || erreicht(p, f, level) >= std::max(p.anzahl, 1);
}

// Das Teil nur, wenn es von dieser Art ist (und bei Accessoires in diesem Platz steckt).
const ProfilTeilWerte* teilFuer(const Werte& werte, const std::string& id, ProfilArt art, const ProfilSlot* slot) {
    const ProfilTeilWerte* p = findeProfilTeil(werte, id);
    if (!p || p->art != art) return nullptr;
    if (slot && p->slot != *slot) return nullptr;
    return p;
}

std::string bossName(int gegner) {
    switch (static_cast<GegnerTyp>(gegner)) {
    case GegnerTyp::Juggernaut: return "Juggernaut";
    case GegnerTyp::Pyromane: return "Pyromane";
    case GegnerTyp::Phantom: return "Phantom";
    case GegnerTyp::Techniker: return "Techniker";
    case GegnerTyp::KommandantVex: return "Kommandant VEX";
    default: return "Boss";
    }
}

} // namespace

const ProfilTeilWerte* findeProfilTeil(const Werte& werte, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const ProfilTeilWerte& p : werte.fortschritt.profilTeile) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const ProfilTeilWerte* findeProfilTeilNr(const Werte& werte, ProfilArt art, int nr) {
    if (nr <= 0) return nullptr;
    for (const ProfilTeilWerte& p : werte.fortschritt.profilTeile) {
        if (p.art == art && p.nr == nr) return &p;
    }
    return nullptr;
}

ProfilSperre profilTeilStand(const Werte& werte, const Fortschritt& f, const std::string& id) {
    ProfilSperre sperre;
    const FortschrittWerte& fw = werte.fortschritt;
    if (id.empty()) return sperre; // das Standard-Teil
    const ProfilTeilWerte* p = findeProfilTeil(werte, id);
    if (!p) {
        sperre.frei = false; // unbekannt: nie frei
        sperre.ziel = 1;
        return sperre;
    }
    sperre.bedingung = p->bedingung;
    sperre.gegner = p->gegner;
    sperre.medaille = p->medaille;
    if (p->bedingung == ProfilBedingung::Frei) return sperre;
    sperre.ziel = std::max(p->anzahl, 1);
    const int wert = erreicht(*p, f, spielerLevel(fw, f.spielerXp).level);
    sperre.stand = std::clamp(wert, 0, sperre.ziel);
    sperre.frei = !fw.geladen || wert >= sperre.ziel;
    return sperre;
}

bool profilTeilFrei(const Werte& werte, const Fortschritt& f, const std::string& id) {
    return profilTeilStand(werte, f, id).frei;
}

std::string profilSperrGrund(const Werte& werte, const Fortschritt& f, const std::string& id) {
    const ProfilSperre s = profilTeilStand(werte, f, id);
    if (s.frei) return {};
    const std::string ziel = std::to_string(s.ziel);
    const std::string fortschritt = " (" + std::to_string(s.stand) + " / " + ziel + ")";
    switch (s.bedingung) {
    case ProfilBedingung::Frei: break;
    case ProfilBedingung::Spielerlevel: return "Spielerlevel " + ziel + " erreichen" + fortschritt;
    case ProfilBedingung::Kills: return ziel + " Kills erzielen" + fortschritt;
    case ProfilBedingung::Kopfschuesse: return ziel + " Kopfschuss-Kills erzielen" + fortschritt;
    case ProfilBedingung::BesteWelle: return "Welle " + ziel + " erreichen" + fortschritt;
    case ProfilBedingung::Runden: return ziel + " Runden spielen" + fortschritt;
    case ProfilBedingung::SpielzeitStunden: return ziel + " Stunden spielen" + fortschritt;
    case ProfilBedingung::Medaille:
        return ziel + "× Medaille „" +
               (s.medaille >= 0 && s.medaille < MEDAILLEN_ANZAHL ? medaillenName(static_cast<Medaille>(s.medaille)) : "?") +
               "“ bekommen" + fortschritt;
    case ProfilBedingung::BossSieg: return ziel + "× " + bossName(s.gegner) + " besiegen" + fortschritt;
    case ProfilBedingung::WellenBossSiege: return ziel + " Wellen-Bosse besiegen" + fortschritt;
    case ProfilBedingung::HardcoreWelle: return "Welle " + ziel + " im Hardcore-Modus" + fortschritt;
    case ProfilBedingung::Wiederbelebungen: return ziel + " Mitspieler aufheben" + fortschritt;
    }
    return "gesperrt";
}

Aussehen wirksamesAussehen(const Aussehen& aussehen, const Werte& werte, const Fortschritt* f) {
    Aussehen aus;
    const int level = f ? spielerLevel(werte.fortschritt, f->spielerXp).level : 0;
    auto pruefe = [&](const std::string& id, ProfilArt art, const ProfilSlot* slot) -> std::string {
        const ProfilTeilWerte* p = teilFuer(werte, id, art, slot);
        if (!p) return {};
        if (f && werte.fortschritt.geladen && !istFrei(*p, *f, level)) return {};
        return id;
    };
    const ProfilSlot kopf = ProfilSlot::Kopf, gesicht = ProfilSlot::Gesicht, ruecken = ProfilSlot::Ruecken;
    aus.skin = pruefe(aussehen.skin, ProfilArt::Skin, nullptr);
    aus.kopf = pruefe(aussehen.kopf, ProfilArt::Accessoire, &kopf);
    aus.gesicht = pruefe(aussehen.gesicht, ProfilArt::Accessoire, &gesicht);
    aus.ruecken = pruefe(aussehen.ruecken, ProfilArt::Accessoire, &ruecken);
    aus.bild = pruefe(aussehen.bild, ProfilArt::Bild, nullptr);
    aus.banner = pruefe(aussehen.banner, ProfilArt::Banner, nullptr);
    return aus;
}

AussehenNetz aussehenZuNetz(const Werte& werte, const Aussehen& aussehen, int level) {
    auto nr = [&](const std::string& id, ProfilArt art) -> std::uint8_t {
        const ProfilTeilWerte* p = findeProfilTeil(werte, id);
        return p && p->art == art ? static_cast<std::uint8_t>(std::clamp(p->nr, 0, 255)) : std::uint8_t{0};
    };
    AussehenNetz n;
    n.level = static_cast<std::uint8_t>(std::clamp(level, 0, 255));
    n.skin = nr(aussehen.skin, ProfilArt::Skin);
    n.kopf = nr(aussehen.kopf, ProfilArt::Accessoire);
    n.gesicht = nr(aussehen.gesicht, ProfilArt::Accessoire);
    n.ruecken = nr(aussehen.ruecken, ProfilArt::Accessoire);
    n.bild = nr(aussehen.bild, ProfilArt::Bild);
    n.banner = nr(aussehen.banner, ProfilArt::Banner);
    return n;
}

Aussehen aussehenAusNetz(const Werte& werte, const AussehenNetz& netz) {
    auto id = [&](std::uint8_t nr, ProfilArt art, const ProfilSlot* slot) -> std::string {
        const ProfilTeilWerte* p = findeProfilTeilNr(werte, art, nr);
        if (!p || (slot && p->slot != *slot)) return {};
        return p->id;
    };
    const ProfilSlot kopf = ProfilSlot::Kopf, gesicht = ProfilSlot::Gesicht, ruecken = ProfilSlot::Ruecken;
    Aussehen a;
    a.skin = id(netz.skin, ProfilArt::Skin, nullptr);
    a.kopf = id(netz.kopf, ProfilArt::Accessoire, &kopf);
    a.gesicht = id(netz.gesicht, ProfilArt::Accessoire, &gesicht);
    a.ruecken = id(netz.ruecken, ProfilArt::Accessoire, &ruecken);
    a.bild = id(netz.bild, ProfilArt::Bild, nullptr);
    a.banner = id(netz.banner, ProfilArt::Banner, nullptr);
    return a;
}

std::string neuSchluesselProfil(const std::string& id) {
    return "profil:" + id;
}

std::vector<std::uint8_t> profilFreiListe(const Werte& werte, const Fortschritt& f) {
    const FortschrittWerte& fw = werte.fortschritt;
    std::vector<std::uint8_t> liste(fw.profilTeile.size(), 1);
    if (!fw.geladen) return liste;
    const int level = spielerLevel(fw, f.spielerXp).level;
    for (std::size_t i = 0; i < fw.profilTeile.size(); ++i) {
        liste[i] = istFrei(fw.profilTeile[i], f, level) ? 1 : 0;
    }
    return liste;
}

void bucheProfilNeu(Fortschritt& f, const Werte& werte, const std::vector<std::uint8_t>& vorher,
                    std::vector<FortschrittsMeldung>* meldungen) {
    const FortschrittWerte& fw = werte.fortschritt;
    if (!fw.geladen || vorher.size() != fw.profilTeile.size()) return;
    const int level = spielerLevel(fw, f.spielerXp).level;
    for (std::size_t i = 0; i < fw.profilTeile.size(); ++i) {
        const ProfilTeilWerte& p = fw.profilTeile[i];
        if (vorher[i] || !istFrei(p, f, level)) continue;
        const std::string schluessel = neuSchluesselProfil(p.id);
        if (std::find(f.neu.begin(), f.neu.end(), schluessel) == f.neu.end()) {
            if (f.neu.size() >= 400) f.neu.erase(f.neu.begin());
            f.neu.push_back(schluessel);
        }
        if (meldungen) {
            const char* art = "Profilbild";
            if (p.art == ProfilArt::Skin) art = "Skin";
            else if (p.art == ProfilArt::Accessoire) art = "Accessoire";
            else if (p.art == ProfilArt::Banner) art = "Banner";
            FortschrittsMeldung m;
            m.art = FortschrittsMeldung::Art::Profil;
            m.text = std::string(art) + " „" + p.name + "“ freigeschaltet";
            meldungen->push_back(std::move(m));
        }
    }
}

} // namespace milly
