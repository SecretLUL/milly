// Fortschritts-Katalog (config/progress.toml) und alle Enum-Kennungs-/Nachschlagetabellen.
#include "core/values_internal.h"

#include "core/game_state.h" // Medaillen- und Gegner-Kennungen für das Spieler-Profil

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace milly {

namespace {

struct SlotName {
    Slot slot;
    const char* kennung;
    const char* titel;
};
const SlotName SLOTS[SLOT_ANZAHL] = {
    {Slot::Optik, "optik", "Optik"},
    {Slot::Muendung, "muendung", "Mündung"},
    {Slot::Lauf, "lauf", "Lauf"},
    {Slot::Unterlauf, "unterlauf", "Unterlauf"},
    {Slot::Magazin, "magazin", "Magazin"},
    {Slot::Munition, "munition", "Munition"},
    {Slot::Schaft, "schaft", "Schaft"},
    {Slot::Griff, "griff", "Griff"},
    {Slot::Seitenschiene, "seitenschiene", "Seitenschiene"},
    {Slot::Abzug, "abzug", "Abzug"},
    {Slot::UmbauKit, "umbau_kit", "Umbau-Kit"},
    {Slot::Kosmetik, "kosmetik", "Tarnmuster"},
    {Slot::Anhaenger, "anhaenger", "Anhänger"},
};

std::vector<int> leseKurve(const toml::table* t, const std::string& ort, const char* schluessel,
                           std::vector<std::string>& fehler) {
    std::vector<int> kurve;
    const toml::array* liste = t ? (*t)[schluessel].as_array() : nullptr;
    if (!liste || liste->empty()) {
        fehler.push_back(ort + "Die Liste \"" + schluessel + "\" fehlt oder ist leer.");
        return kurve;
    }
    for (const toml::node& n : *liste) {
        const std::optional<std::int64_t> wert = n.value<std::int64_t>();
        if (!wert || *wert <= 0 || *wert > 1000000000) {
            fehler.push_back(ort + "In \"" + schluessel + "\" stehen nur ganze Zahlen über 0.");
            return {};
        }
        if (!kurve.empty() && *wert <= kurve.back()) {
            fehler.push_back(ort + "Die Zahlen in \"" + schluessel + "\" müssen von Level zu Level größer werden.");
            return {};
        }
        kurve.push_back(static_cast<int>(*wert));
    }
    return kurve;
}

std::vector<AufgabenVorlage> leseVorrat(const toml::table& datei, const char* name, std::vector<std::string>& fehler) {
    const std::string d = werte_intern::DATEIEN[6];
    std::vector<AufgabenVorlage> vorrat;
    const toml::array* liste = datei[name].as_array();
    if (!liste) {
        fehler.push_back(d + ": Die Aufgaben [[" + name + "]] fehlen.");
        return vorrat;
    }
    int nummer = 0;
    for (const toml::node& n : *liste) {
        ++nummer;
        const std::string ort = d + ", [[" + name + "]] Nummer " + std::to_string(nummer) + ": ";
        const toml::table* t = n.as_table();
        if (!t) {
            fehler.push_back(ort + "kein Abschnitt.");
            continue;
        }
        AufgabenVorlage v;
        const std::optional<std::string> art = (*t)["aufgabe"].value<std::string>();
        const std::optional<AufgabenArt> a = art ? aufgabeAusKennung(*art) : std::nullopt;
        if (!a) {
            fehler.push_back(ort + "\"aufgabe\" fehlt oder ist unbekannt. Es gibt: kills, kills_waffe, kopfschuesse, messer, "
                                   "granaten, faesser, gepanzerte, stuermer, welle.");
            continue;
        }
        v.art = *a;
        const std::optional<std::int64_t> anzahl = (*t)["anzahl"].value<std::int64_t>();
        if (!anzahl || *anzahl < 1 || *anzahl > 100000) {
            fehler.push_back(ort + "\"anzahl\" fehlt oder liegt nicht zwischen 1 und 100000.");
            continue;
        }
        v.anzahl = static_cast<int>(*anzahl);
        if (const std::optional<std::int64_t> xp = (*t)["xp"].value<std::int64_t>()) v.xp = static_cast<int>(*xp);
        if (v.art == AufgabenArt::KillsWaffe) {
            const std::optional<std::string> waffe = (*t)["waffe"].value<std::string>();
            const std::optional<WaffenKlasse> k = waffe ? waffeAusKennung(*waffe) : std::nullopt;
            if (!k) {
                fehler.push_back(ort + "Bei kills_waffe fehlt \"waffe\" (sturmgewehr, mp, schrotflinte, pistole, scharfschuetze).");
                continue;
            }
            v.waffe = static_cast<int>(*k);
        }
        for (const auto& [schluessel, wert] : *t) {
            (void)wert;
            const std::string s(schluessel.str());
            if (s != "aufgabe" && s != "anzahl" && s != "xp" && s != "waffe") {
                fehler.push_back(ort + "Unbekannter Name \"" + s + "\". Vielleicht ein Tippfehler?");
            }
        }
        vorrat.push_back(v);
    }
    return vorrat;
}

void leseSpielerLevel(const toml::table& datei, const std::string& d, FortschrittWerte& f,
                      std::vector<std::string>& fehler) {
    werte_intern::Abschnitt a(datei, d, "spielerlevel", fehler);
    f.spielerXp = leseKurve(datei["spielerlevel"].as_table(), d + ", [spielerlevel]: ", "xp", fehler);
    a.markiere("xp"); // die Liste prüft leseKurve
    f.waffeAbLevel.fill(1);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Mp)] = a.ganzzahl("mp", 1, 1000);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Schrotflinte)] = a.ganzzahl("schrotflinte", 1, 1000);
    // Sniper-Einschub (Ammar, 22.11.2026: sofort frei). Fehlt der Eintrag, ist die Waffe von Anfang an frei.
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Scharfschuetze)] =
        static_cast<int>(a.optZahl("scharfschuetze", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Lmg)] =
        static_cast<int>(a.optZahl("lmg", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Granatwerfer)] =
        static_cast<int>(a.optZahl("granatwerfer", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Dmr)] =
        static_cast<int>(a.optZahl("dmr", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::SturmgewehrLeise)] =
        static_cast<int>(a.optZahl("sturmgewehr_leise", 1, 1000, 1.0f) + 0.5f);
    // --- waffen-dev: 6 neue Waffen ---
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Deagle)] =
        static_cast<int>(a.optZahl("deagle", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Revolver)] =
        static_cast<int>(a.optZahl("revolver", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Aa12)] =
        static_cast<int>(a.optZahl("aa12", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::P90)] =
        static_cast<int>(a.optZahl("p90", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Vector)] =
        static_cast<int>(a.optZahl("vector", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Armbrust)] =
        static_cast<int>(a.optZahl("armbrust", 1, 1000, 1.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Rpg)] =
        static_cast<int>(a.optZahl("rpg", 1, 1000, 15.0f) + 0.5f);
    f.waffeAbLevel[static_cast<int>(WaffenKlasse::Flammenwerfer)] =
        static_cast<int>(a.optZahl("flammenwerfer", 1, 1000, 16.0f) + 0.5f);
    f.rauchAbLevel = a.ganzzahl("rauchgranate", 1, 1000);
    f.toedlichAbLevel = {1,
                         static_cast<int>(a.optZahl("molotov", 1, 1000, 4.0f) + 0.5f),
                         static_cast<int>(a.optZahl("c4", 1, 1000, 8.0f) + 0.5f),
                         static_cast<int>(a.optZahl("claymore", 1, 1000, 12.0f) + 0.5f)};
    f.taktikAbLevel = {1, f.rauchAbLevel, static_cast<int>(a.optZahl("stim", 1, 1000, 7.0f) + 0.5f)};
    f.feldAbLevel = {1, static_cast<int>(a.optZahl("plattenkiste", 1, 1000, 9.0f) + 0.5f),
                     static_cast<int>(a.optZahl("sanitaeter_station", 1, 1000, 11.0f) + 0.5f),
                     static_cast<int>(a.optZahl("spezial_magazin", 1, 1000, 15.0f) + 0.5f),
                     static_cast<int>(a.optZahl("notfall_adrenalin", 1, 1000, 19.0f) + 0.5f)};
    // Grundgerüst 29.11.2026: Killserien ab Spielerlevel (UAV, Mörserschlag, Kampf-Overdrive von Anfang an).
    f.killstreakAbLevel = {1, 1, 1,
                           static_cast<int>(a.optZahl("stoer_impuls", 1, 1000, 5.0f) + 0.5f),
                           static_cast<int>(a.optZahl("sentry", 1, 1000, 10.0f) + 0.5f),
                           static_cast<int>(a.optZahl("jaeger_drohnen", 1, 1000, 13.0f) + 0.5f),
                           static_cast<int>(a.optZahl("napalm", 1, 1000, 17.0f) + 0.5f),
                           static_cast<int>(a.optZahl("juggernaut_anzug", 1, 1000, 20.0f) + 0.5f)};
    f.perkPlatzAbLevel = {1, a.ganzzahl("perk_platz_2", 1, 1000), a.ganzzahl("perk_platz_3", 1, 1000)};
    a.pruefeUnbekannte();
}

void leseFreischaltungen(const toml::table& datei, const std::string& d, Werte& werte,
                         std::vector<std::string>& fehler) {
    FortschrittWerte& f = werte.fortschritt;
if (const toml::table* frei = datei["freischaltung"].as_table()) {
    for (const auto& [schluessel, wert] : *frei) {
        const std::string waffe(schluessel.str());
        const std::optional<WaffenKlasse> k = waffeAusKennung(waffe);
        const toml::table* t = wert.as_table();
        if (!k || !t) {
            fehler.push_back(d + ": Unbekannter Abschnitt [freischaltung." + waffe + "].");
            continue;
        }
        auto& liste = f.teilAbLevel[static_cast<std::size_t>(*k)];
        for (const auto& [lschluessel, lwert] : *t) {
            const std::string name(lschluessel.str());
            const std::string ort = d + ", [freischaltung." + waffe + "] " + name + ": ";
            const int level = name.rfind("level_", 0) == 0 ? std::atoi(name.c_str() + 6) : 0;
            const toml::array* teile = lwert.as_array();
            if (level < 1 || !teile) {
                fehler.push_back(ort + "Erwartet wird z. B. level_3 = [\"holo\", \"griffband\"].");
                continue;
            }
            for (const toml::node& n : *teile) {
                const std::optional<std::string> id = n.value<std::string>();
                if (!id) continue;
                bool gibt = false;
                for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == *id && at.klasse == *k);
                if (!gibt) {
                    fehler.push_back(ort + "Das Teil \"" + *id + "\" gibt es an dieser Waffe nicht.");
                    continue;
                }
                for (const auto& [vorhanden, l] : liste) {
                    (void)l;
                    if (vorhanden == *id) fehler.push_back(ort + "Das Teil \"" + *id + "\" steht zweimal in der Liste.");
                }
                liste.push_back({*id, level});
            }
        }
    }
} else {
    fehler.push_back(d + ": Die Abschnitte [freischaltung.<waffe>] fehlen.");
}
}

void leseAnhaengerUndSkins(const toml::table& datei, const std::string& d, Werte& werte,
                           std::vector<std::string>& fehler) {
    FortschrittWerte& f = werte.fortschritt;
if (const toml::table* t = datei["anhaenger"].as_table()) {
    for (const auto& [schluessel, wert] : *t) {
        const std::string id(schluessel.str());
        bool gibt = false;
        for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Anhaenger);
        const std::optional<std::int64_t> level = wert.value<std::int64_t>();
        if (!gibt) {
            fehler.push_back(d + ", [anhaenger]: Den Anhänger \"" + id + "\" gibt es nicht in attachments.toml.");
        } else if (!level || *level < 1 || *level > 1000) {
            fehler.push_back(d + ", [anhaenger]: Bei \"" + id + "\" steht das Spielerlevel (eine ganze Zahl ab 1).");
        } else {
            f.anhaengerAbLevel.push_back({id, static_cast<int>(*level)});
        }
    }
    std::stable_sort(f.anhaengerAbLevel.begin(), f.anhaengerAbLevel.end(),
                     [](const auto& a, const auto& b) { return a.second < b.second; });
}
if (const toml::table* t = datei["skins_spielerlevel"].as_table()) {
    for (const auto& [schluessel, wert] : *t) {
        const std::string id(schluessel.str());
        bool gibt = false;
        for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Kosmetik);
        const std::optional<std::int64_t> level = wert.value<std::int64_t>();
        if (!gibt) {
            fehler.push_back(d + ", [skins_spielerlevel]: Das Tarnmuster \"" + id + "\" gibt es nicht in attachments.toml.");
        } else if (!level || *level < 1 || *level > 1000) {
            fehler.push_back(d + ", [skins_spielerlevel]: Bei \"" + id + "\" steht das Spielerlevel (eine ganze Zahl ab 1).");
        } else {
            f.skinAbLevel.push_back({id, static_cast<int>(*level)});
        }
    }
    std::stable_sort(f.skinAbLevel.begin(), f.skinAbLevel.end(),
                     [](const auto& a, const auto& b) { return a.second < b.second; });
}
}

void leseTarnmuster(const toml::table& datei, const std::string& d, Werte& werte, std::vector<std::string>& fehler) {
    FortschrittWerte& f = werte.fortschritt;
if (const toml::table* tarn = datei["tarnmuster"].as_table()) {
    // In der Reihenfolge der Datei (toml++ sortiert sonst nach Namen).
    std::vector<std::pair<std::uint32_t, std::string>> reihe;
    for (const auto& [schluessel, wert] : *tarn) {
        reihe.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
    }
    std::sort(reihe.begin(), reihe.end());
    for (const auto& [zeile, id] : reihe) {
        (void)zeile;
        const toml::node& wert = *tarn->get(id);
        const std::string ort = d + ", [tarnmuster." + id + "]: ";
        const toml::table* t = wert.as_table();
        bool gibt = false;
        for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Kosmetik);
        if (!t || !gibt) {
            fehler.push_back(ort + "Dieses Tarnmuster gibt es nicht in attachments.toml (Slot kosmetik).");
            continue;
        }
        TarnAufgabe ta;
        ta.teil = id;
        const std::string art = (*t)["aufgabe"].value_or(std::string());
        auto istTarnAufgabeArt = [](AufgabenArt aa) {
            switch (aa) {
            case AufgabenArt::Kills:
            case AufgabenArt::Kopfschuesse:
            case AufgabenArt::Gepanzerte:
            case AufgabenArt::Stuermer:
            case AufgabenArt::Spezialisten:
            case AufgabenArt::Infiltrator:
            case AufgabenArt::Grenadier:
            case AufgabenArt::Sniper:
            case AufgabenArt::Juggernaut:
            case AufgabenArt::Serie:
            case AufgabenArt::InBewegung: return true;
            default: return false;
            }
        };
        if (art == "gold_alle") {
            ta.goldAlle = true;
        } else if (const std::optional<AufgabenArt> aa = aufgabeAusKennung(art); aa && istTarnAufgabeArt(*aa)) {
            ta.art = *aa;
            ta.anzahl = static_cast<int>((*t)["anzahl"].value_or(std::int64_t{0}));
            if (ta.anzahl < 1) fehler.push_back(ort + "\"anzahl\" fehlt oder ist kleiner als 1.");
        } else {
            fehler.push_back(ort + "\"aufgabe\" ist unbekannt für ein Tarnmuster.");
            continue;
        }
        if (const toml::array* nach = (*t)["nach"].as_array()) {
            for (const toml::node& n : *nach) {
                if (const std::optional<std::string> v = n.value<std::string>()) ta.nach.push_back(*v);
            }
        }
        if (ta.goldAlle && ta.nach.empty()) {
            fehler.push_back(ort + "Bei gold_alle steht in \"nach\" mindestens ein Muster, das alle Waffen brauchen.");
        }
        for (const auto& [k2, w2] : *t) {
            (void)w2;
            const std::string s(k2.str());
            if (s != "aufgabe" && s != "anzahl" && s != "nach") fehler.push_back(ort + "Unbekannter Name \"" + s + "\".");
        }
        f.tarnmuster.push_back(ta);
    }
}
}

void leseTrophaeen(const toml::table& datei, const std::string& d, Werte& werte, std::vector<std::string>& fehler) {
    FortschrittWerte& f = werte.fortschritt;
if (const toml::table* troph = datei["trophaeen"].as_table()) {
    std::vector<std::pair<std::uint32_t, std::string>> reihe;
    for (const auto& [schluessel, wert] : *troph) {
        reihe.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
    }
    std::sort(reihe.begin(), reihe.end());
    for (const auto& [zeile, id] : reihe) {
        (void)zeile;
        const toml::table* t = troph->get(id)->as_table();
        const std::string ort = d + ", [trophaeen." + id + "]: ";
        bool gibt = false;
        for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Anhaenger);
        if (!t || !gibt) {
            fehler.push_back(ort + "Diesen Trophäen-Anhänger gibt es nicht in attachments.toml (Slot anhaenger).");
            continue;
        }
        TrophaeenAufgabe ta;
        ta.teil = id;
        const std::string art = (*t)["aufgabe"].value_or(std::string());
        const std::optional<AufgabenArt> aa = aufgabeAusKennung(art);
        if (!aa) {
            fehler.push_back(ort + "\"aufgabe\" fehlt oder ist unbekannt.");
            continue;
        }
        ta.art = *aa;
        ta.anzahl = static_cast<int>((*t)["anzahl"].value_or(std::int64_t{0}));
        if (ta.anzahl < 1) fehler.push_back(ort + "\"anzahl\" fehlt oder ist kleiner als 1.");
        for (const auto& [k2, w2] : *t) {
            (void)w2;
            const std::string s(k2.str());
            if (s != "aufgabe" && s != "anzahl") fehler.push_back(ort + "Unbekannter Name \"" + s + "\".");
        }
        f.trophaeen.push_back(ta);
    }
}
}

void leseProfilTeile(const toml::table& datei, const std::string& d, Werte& werte, std::vector<std::string>& fehler) {
    FortschrittWerte& f = werte.fortschritt;
if (const toml::table* profil = datei["profil"].as_table()) {
    std::vector<std::pair<std::uint32_t, std::string>> reihe;
    for (const auto& [schluessel, wert] : *profil) {
        reihe.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
    }
    std::sort(reihe.begin(), reihe.end());
    for (const auto& [zeile, id] : reihe) {
        (void)zeile;
        const std::string ort = d + ", [profil." + id + "]: ";
        const toml::table* t = profil->get(id)->as_table();
        if (!t) {
            fehler.push_back(ort + "Erwartet wird ein Abschnitt mit art, nr, name und bedingung.");
            continue;
        }
        // Die id steht später in builds.toml in einer Zeile ohne Anführungszeichen-Schutz: nur a-z, 0-9 und _.
        bool idGut = !id.empty() && id.size() <= 40;
        for (const char c : id) idGut = idGut && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
        if (!idGut) {
            fehler.push_back(ort + "Der Name darf nur a-z, 0-9 und _ enthalten (höchstens 40 Zeichen).");
            continue;
        }
        ProfilTeilWerte p;
        p.id = id;
        const std::optional<ProfilArt> art = profilArtAusKennung((*t)["art"].value_or(std::string()));
        if (!art) {
            fehler.push_back(ort + "\"art\" fehlt oder ist unbekannt (skin, accessoire, bild, banner).");
            continue;
        }
        p.art = *art;
        p.nr = static_cast<int>((*t)["nr"].value_or(std::int64_t{0}));
        if (p.nr < 1 || p.nr > 255) fehler.push_back(ort + "\"nr\" fehlt oder liegt nicht zwischen 1 und 255.");
        for (const ProfilTeilWerte& vorhanden : f.profilTeile) {
            if (vorhanden.art == p.art && vorhanden.nr == p.nr) {
                fehler.push_back(ort + "Die Nummer " + std::to_string(p.nr) + " hat schon \"" + vorhanden.id + "\".");
            }
        }
        p.name = (*t)["name"].value_or(std::string());
        if (p.name.empty()) fehler.push_back(ort + "\"name\" fehlt.");
        const std::string slot = (*t)["slot"].value_or(std::string());
        if (p.art == ProfilArt::Accessoire) {
            const std::optional<ProfilSlot> s = profilSlotAusKennung(slot);
            if (!s) fehler.push_back(ort + "\"slot\" fehlt oder ist unbekannt (kopf, gesicht, ruecken).");
            else p.slot = *s;
        } else if (!slot.empty()) {
            fehler.push_back(ort + "\"slot\" gibt es nur bei Accessoires.");
        }
        const std::optional<ProfilBedingung> bed = profilBedingungAusKennung((*t)["bedingung"].value_or(std::string()));
        if (!bed) {
            fehler.push_back(ort + "\"bedingung\" fehlt oder ist unbekannt.");
            continue;
        }
        p.bedingung = *bed;
        p.anzahl = static_cast<int>((*t)["anzahl"].value_or(std::int64_t{0}));
        if (p.bedingung == ProfilBedingung::Frei) {
            p.anzahl = 0;
        } else if (p.anzahl < 1 || p.anzahl > 100000000) {
            fehler.push_back(ort + "\"anzahl\" fehlt oder ist kleiner als 1.");
        }
        const std::string gegner = (*t)["gegner"].value_or(std::string());
        if (p.bedingung == ProfilBedingung::BossSieg) {
            p.gegner = bossAusKennung(gegner);
            if (p.gegner < 0) {
                fehler.push_back(ort + "\"gegner\" fehlt oder ist kein Boss (juggernaut, pyromane, phantom, techniker, vex).");
            }
        } else if (!gegner.empty()) {
            fehler.push_back(ort + "\"gegner\" gibt es nur bei bedingung = \"boss_sieg\".");
        }
        const std::string medaille = (*t)["medaille"].value_or(std::string());
        if (p.bedingung == ProfilBedingung::Medaille) {
            for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
                if (medaille == medaillenKennung(static_cast<Medaille>(m))) p.medaille = m;
            }
            if (p.medaille < 0) fehler.push_back(ort + "\"medaille\" fehlt oder ist unbekannt.");
        } else if (!medaille.empty()) {
            fehler.push_back(ort + "\"medaille\" gibt es nur bei bedingung = \"medaille\".");
        }
        // Hinweise für die Darstellung.
        p.symbol = (*t)["symbol"].value_or(std::string());
        p.datei = (*t)["datei"].value_or(std::string());
        p.muster = (*t)["muster"].value_or(std::string());
        if (!p.muster.empty()) {
            bool gibt = false;
            for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == p.muster && at.slot == Slot::Kosmetik);
            if (p.art != ProfilArt::Banner) fehler.push_back(ort + "\"muster\" gibt es nur bei Bannern.");
            else if (!gibt) fehler.push_back(ort + "Das Tarnmuster \"" + p.muster + "\" gibt es nicht in attachments.toml.");
        }
        if (p.art == ProfilArt::Bild && p.symbol.empty() == p.datei.empty()) {
            fehler.push_back(ort + "Ein Bild braucht genau eins von \"symbol\" oder \"datei\".");
        }
        if (p.art != ProfilArt::Bild && (!p.symbol.empty() || !p.datei.empty())) {
            fehler.push_back(ort + "\"symbol\" und \"datei\" gibt es nur bei Bildern.");
        }
        for (const char c : p.datei) {
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) {
                fehler.push_back(ort + "\"datei\" darf nur a-z, 0-9, _ und . enthalten (liegt in assets/profile).");
                break;
            }
        }
        auto farbeVon = [&](const char* name, std::uint32_t* ziel) {
            const std::string text = (*t)[name].value_or(std::string());
            if (!text.empty() && !werte_intern::leseFarbe(text, ziel)) {
                fehler.push_back(ort + "Die Farbe \"" + text + "\" bei \"" + name + "\" ist nicht lesbar. Beispiel: \"#6B7A4F\".");
            }
        };
        farbeVon("farbe", &p.farbe);
        farbeVon("grund", &p.grund);
        farbeVon("band", &p.band);
        if (p.art != ProfilArt::Skin && !(*t)["band"].value_or(std::string()).empty()) {
            fehler.push_back(ort + "\"band\" gibt es nur bei Skins.");
        }
        // Weibliche Figur (nur Aussehen; die Trefferzonen bleiben gleich) und ihre Haarfarbe.
        const std::string figur = (*t)["figur"].value_or(std::string());
        if (figur == "weiblich") p.weiblich = true;
        else if (!figur.empty() && figur != "maennlich") fehler.push_back(ort + "\"figur\" ist unbekannt (maennlich, weiblich).");
        if (p.art != ProfilArt::Skin && !figur.empty()) fehler.push_back(ort + "\"figur\" gibt es nur bei Skins.");
        farbeVon("haar", &p.haar);
        if (!p.weiblich && !(*t)["haar"].value_or(std::string()).empty()) {
            fehler.push_back(ort + "\"haar\" gibt es nur bei Skins mit figur = \"weiblich\".");
        }
        const std::string rahmen = (*t)["rahmen"].value_or(std::string("grau"));
        if (rahmen == "grau") p.rahmen = ProfilRahmen::Grau;
        else if (rahmen == "bronze") p.rahmen = ProfilRahmen::Bronze;
        else if (rahmen == "silber") p.rahmen = ProfilRahmen::Silber;
        else if (rahmen == "gold") p.rahmen = ProfilRahmen::Gold;
        else fehler.push_back(ort + "\"rahmen\" ist unbekannt (grau, bronze, silber, gold).");
        p.ersetztHelm = (*t)["ersetzt_helm"].value_or(false);
        if (p.ersetztHelm && !(p.art == ProfilArt::Accessoire && p.slot == ProfilSlot::Kopf)) {
            fehler.push_back(ort + "\"ersetzt_helm\" gibt es nur bei Accessoires im Slot kopf.");
        }
        if (const toml::array* palette = (*t)["palette"].as_array()) {
            if (p.art != ProfilArt::Skin) fehler.push_back(ort + "\"palette\" gibt es nur bei Skins.");
            for (const toml::node& n : *palette) {
                std::uint32_t farbe = 0;
                const std::string text = n.value_or(std::string());
                if (!werte_intern::leseFarbe(text, &farbe)) {
                    fehler.push_back(ort + "Die Farbe \"" + text + "\" in \"palette\" ist nicht lesbar.");
                    break;
                }
                p.palette.push_back(farbe);
            }
            if (p.palette.size() > 16) fehler.push_back(ort + "\"palette\" hat höchstens 16 Farben.");
        }
        for (const auto& [k2, w2] : *t) {
            (void)w2;
            const std::string s(k2.str());
            static const char* const BEKANNT[] = {"art", "nr", "name", "slot", "bedingung", "anzahl", "gegner",
                                                  "medaille", "symbol", "datei", "muster", "farbe", "grund",
                                                  "rahmen", "ersetzt_helm", "palette", "band", "figur", "haar"};
            bool bekannt = false;
            for (const char* b : BEKANNT) bekannt = bekannt || s == b;
            if (!bekannt) fehler.push_back(ort + "Unbekannter Name \"" + s + "\".");
        }
        f.profilTeile.push_back(std::move(p));
    }
}
}

} // namespace

namespace werte_intern {

void leseFortschritt(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[6];
    FortschrittWerte& f = werte.fortschritt;
    f.geladen = true;
    pruefeAbschnitte(datei, d, {"spielerlevel", "waffenlevel", "freischaltung", "anhaenger", "skins_spielerlevel",
                                "tarnmuster", "trophaeen", "profil", "aufgaben", "taeglich", "woechentlich"},
                     fehler);
    leseSpielerLevel(datei, d, f, fehler);
    {
        Abschnitt a(datei, d, "waffenlevel", fehler);
        f.waffenXp = leseKurve(datei["waffenlevel"].as_table(), d + ", [waffenlevel]: ", "xp", fehler);
        a.markiere("xp");
        a.pruefeUnbekannte();
    }
    leseFreischaltungen(datei, d, werte, fehler);
    leseAnhaengerUndSkins(datei, d, werte, fehler);
    leseTarnmuster(datei, d, werte, fehler);
    leseTrophaeen(datei, d, werte, fehler);
    leseProfilTeile(datei, d, werte, fehler);
    {
        Abschnitt a(datei, d, "aufgaben", fehler);
        f.taeglichAnzahl = a.ganzzahl("taeglich_anzahl", 0, 10);
        f.woechentlichAnzahl = a.ganzzahl("woechentlich_anzahl", 0, 10);
        f.taeglichXp = a.ganzzahl("taeglich_xp", 0, 10000000);
        f.woechentlichXp = a.ganzzahl("woechentlich_xp", 0, 10000000);
        a.pruefeUnbekannte();
    }
    f.taeglich = leseVorrat(datei, "taeglich", fehler);
    f.woechentlich = leseVorrat(datei, "woechentlich", fehler);
}

} // namespace werte_intern

const char* slotKennung(Slot slot) {
    return SLOTS[static_cast<int>(slot)].kennung;
}

const char* slotTitel(Slot slot) {
    return SLOTS[static_cast<int>(slot)].titel;
}

const char* waffenKennung(WaffenKlasse klasse) {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return "sturmgewehr";
    case WaffenKlasse::Mp: return "mp";
    case WaffenKlasse::Schrotflinte: return "schrotflinte";
    case WaffenKlasse::Pistole: return "pistole";
    case WaffenKlasse::Scharfschuetze: return "scharfschuetze";
    case WaffenKlasse::Lmg: return "lmg";
    case WaffenKlasse::Granatwerfer: return "granatwerfer";
    case WaffenKlasse::Dmr: return "dmr";
    case WaffenKlasse::SturmgewehrLeise: return "sturmgewehr_leise";
    case WaffenKlasse::Deagle: return "deagle";
    case WaffenKlasse::Revolver: return "revolver";
    case WaffenKlasse::Aa12: return "aa12";
    case WaffenKlasse::P90: return "p90";
    case WaffenKlasse::Vector: return "vector";
    case WaffenKlasse::Armbrust: return "armbrust";
    case WaffenKlasse::Rpg: return "rpg";
    case WaffenKlasse::Flammenwerfer: return "flammenwerfer";
    }
    return "sturmgewehr";
}

WaffenKategorie waffenKategorie(WaffenKlasse klasse) {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return WaffenKategorie::Sturmgewehre;
    case WaffenKlasse::Mp: return WaffenKategorie::Maschinenpistolen;
    case WaffenKlasse::Schrotflinte: return WaffenKategorie::Schrotflinten;
    case WaffenKlasse::Scharfschuetze: return WaffenKategorie::Scharfschuetzengewehre;
    case WaffenKlasse::Lmg: return WaffenKategorie::Lmgs;
    case WaffenKlasse::Pistole: return WaffenKategorie::Pistolen;
    case WaffenKlasse::Granatwerfer: return WaffenKategorie::Spezialwaffen;
    case WaffenKlasse::Dmr: return WaffenKategorie::Dmr;
    case WaffenKlasse::SturmgewehrLeise: return WaffenKategorie::Sturmgewehre;
    case WaffenKlasse::Deagle: return WaffenKategorie::Pistolen;
    case WaffenKlasse::Revolver: return WaffenKategorie::Pistolen;
    case WaffenKlasse::Aa12: return WaffenKategorie::Schrotflinten;
    case WaffenKlasse::P90: return WaffenKategorie::Maschinenpistolen;
    case WaffenKlasse::Vector: return WaffenKategorie::Maschinenpistolen;
    case WaffenKlasse::Armbrust: return WaffenKategorie::Spezialwaffen;
    case WaffenKlasse::Rpg: return WaffenKategorie::Spezialwaffen;
    case WaffenKlasse::Flammenwerfer: return WaffenKategorie::Spezialwaffen;
    }
    return WaffenKategorie::Sturmgewehre;
}

const char* kategorieKennung(WaffenKategorie kategorie) {
    switch (kategorie) {
    case WaffenKategorie::Sturmgewehre: return "sturmgewehre";
    case WaffenKategorie::Maschinenpistolen: return "maschinenpistolen";
    case WaffenKategorie::Schrotflinten: return "schrotflinten";
    case WaffenKategorie::Dmr: return "dmrs";
    case WaffenKategorie::Scharfschuetzengewehre: return "scharfschuetzengewehre";
    case WaffenKategorie::Lmgs: return "lmgs";
    case WaffenKategorie::Pistolen: return "pistolen";
    case WaffenKategorie::Spezialwaffen: return "spezialwaffen";
    }
    return "sturmgewehre";
}

const char* kategorieName(WaffenKategorie kategorie) {
    switch (kategorie) {
    case WaffenKategorie::Sturmgewehre: return "Sturmgewehre";
    case WaffenKategorie::Maschinenpistolen: return "Maschinenpistolen";
    case WaffenKategorie::Schrotflinten: return "Schrotflinten";
    case WaffenKategorie::Dmr: return "DMRs";
    case WaffenKategorie::Scharfschuetzengewehre: return "Scharfschützengewehre";
    case WaffenKategorie::Lmgs: return "LMGs";
    case WaffenKategorie::Pistolen: return "Pistolen";
    case WaffenKategorie::Spezialwaffen: return "Spezialwaffen";
    }
    return "";
}

const char* kategorieKurzName(WaffenKategorie kategorie) {
    switch (kategorie) {
    case WaffenKategorie::Sturmgewehre: return "AR";
    case WaffenKategorie::Maschinenpistolen: return "SMG";
    case WaffenKategorie::Schrotflinten: return "SCHROT";
    case WaffenKategorie::Dmr: return "DMR";
    case WaffenKategorie::Scharfschuetzengewehre: return "SNIPER";
    case WaffenKategorie::Lmgs: return "LMG";
    case WaffenKategorie::Pistolen: return "PISTOLE";
    case WaffenKategorie::Spezialwaffen: return "SPEZIAL";
    }
    return "AR";
}

std::optional<WaffenKlasse> waffeAusKennung(const std::string& kennung) {
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        if (kennung == waffenKennung(static_cast<WaffenKlasse>(i))) return static_cast<WaffenKlasse>(i);
    }
    return std::nullopt;
}

const WaffenWerte& Werte::grundwaffe(WaffenKlasse klasse) const {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return sturmgewehr;
    case WaffenKlasse::Mp: return mp;
    case WaffenKlasse::Schrotflinte: return schrotflinte;
    case WaffenKlasse::Pistole: return pistole;
    case WaffenKlasse::Scharfschuetze: return scharfschuetze;
    case WaffenKlasse::Lmg: return lmg;
    case WaffenKlasse::Granatwerfer: return granatwerferWaffe;
    case WaffenKlasse::Dmr: return dmr;
    case WaffenKlasse::SturmgewehrLeise: return sturmgewehrLeise;
    case WaffenKlasse::Deagle: return deagle;
    case WaffenKlasse::Revolver: return revolver;
    case WaffenKlasse::Aa12: return aa12;
    case WaffenKlasse::P90: return p90;
    case WaffenKlasse::Vector: return vector;
    case WaffenKlasse::Armbrust: return armbrust;
    case WaffenKlasse::Rpg: return rpg;
    case WaffenKlasse::Flammenwerfer: return flammenwerfer;
    }
    return sturmgewehr;
}

WaffenWerte& Werte::grundwaffe(WaffenKlasse klasse) {
    return const_cast<WaffenWerte&>(static_cast<const Werte&>(*this).grundwaffe(klasse));
}

std::optional<Slot> slotAusKennung(const std::string& kennung) {
    for (const SlotName& s : SLOTS) {
        if (kennung == s.kennung) return s.slot;
    }
    return std::nullopt;
}


const char* perkPlatzName(int platz) {
    switch (platz) {
    case 0: return "Tempo";
    case 1: return "Ausrüstung";
    case 2: return "Überleben";
    }
    return "";
}

const PerkWerte* findePerk(const Werte& werte, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const PerkWerte& p : werte.perks) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const char* skinKategorieKennung(SkinKategorie k) {
    switch (k) {
    case SkinKategorie::Taktik: return "taktik";
    case SkinKategorie::Design: return "design";
    case SkinKategorie::Metall: return "metall";
    case SkinKategorie::Animiert: return "animiert";
    case SkinKategorie::Reaktiv: return "reaktiv";
    }
    return "taktik";
}

const char* skinKategorieName(SkinKategorie k) {
    switch (k) {
    case SkinKategorie::Taktik: return "Taktik";
    case SkinKategorie::Design: return "Design";
    case SkinKategorie::Metall: return "Metall & Kristall";
    case SkinKategorie::Animiert: return "Animiert";
    case SkinKategorie::Reaktiv: return "Reaktiv";
    }
    return "Taktik";
}

namespace {
struct AufgabenName {
    AufgabenArt art;
    const char* kennung;
};
const AufgabenName AUFGABEN[] = {
    {AufgabenArt::Kills, "kills"},
    {AufgabenArt::KillsWaffe, "kills_waffe"},
    {AufgabenArt::Kopfschuesse, "kopfschuesse"},
    {AufgabenArt::Messer, "messer"},
    {AufgabenArt::Granaten, "granaten"},
    {AufgabenArt::Faesser, "faesser"},
    {AufgabenArt::Gepanzerte, "gepanzerte"},
    {AufgabenArt::Stuermer, "stuermer"},
    {AufgabenArt::Welle, "welle"},
    {AufgabenArt::Spezialisten, "spezialisten"},
    {AufgabenArt::Infiltrator, "infiltrator"},
    {AufgabenArt::Grenadier, "grenadier"},
    {AufgabenArt::Sniper, "sniper"},
    {AufgabenArt::Juggernaut, "juggernaut"},
    {AufgabenArt::Serie, "serie"},
    {AufgabenArt::InBewegung, "in_bewegung"},
    {AufgabenArt::Bomber, "bomber"},
    {AufgabenArt::Schildtraeger, "schildtraeger"},
    {AufgabenArt::HardcoreWelle, "hardcore_welle"},
};
} // namespace

const char* toedlichKennung(ToedlichArt art) {
    switch (art) {
    case ToedlichArt::Splitter: return "splitter";
    case ToedlichArt::Molotov: return "molotov";
    case ToedlichArt::C4: return "c4";
    case ToedlichArt::Claymore: return "claymore";
    }
    return "splitter";
}

std::optional<ToedlichArt> toedlichAusKennung(const std::string& kennung) {
    for (int i = 0; i < TOEDLICH_ANZAHL; ++i) {
        const ToedlichArt a = static_cast<ToedlichArt>(i);
        if (kennung == toedlichKennung(a)) return a;
    }
    return std::nullopt;
}

const char* taktikKennung(TaktikArt art) {
    switch (art) {
    case TaktikArt::Blend: return "blend";
    case TaktikArt::Rauch: return "rauch";
    case TaktikArt::Stim: return "stim";
    }
    return "blend";
}

std::optional<TaktikArt> taktikAusKennung(const std::string& kennung) {
    for (int i = 0; i < TAKTIK_ANZAHL; ++i) {
        const TaktikArt a = static_cast<TaktikArt>(i);
        if (kennung == taktikKennung(a)) return a;
    }
    return std::nullopt;
}

const char* feldKennung(FeldAusruestungArt art) {
    switch (art) {
    case FeldAusruestungArt::Munitionskiste: return "munition";
    case FeldAusruestungArt::Plattenkiste: return "platten";
    case FeldAusruestungArt::SanitaeterStation: return "sanitaeter_station";
    case FeldAusruestungArt::SpezialMagazin: return "spezial_magazin";
    case FeldAusruestungArt::NotfallAdrenalin: return "notfall_adrenalin";
    }
    return "munition";
}

FeldInfo feldInfo(FeldAusruestungArt art) {
    switch (art) {
    case FeldAusruestungArt::Munitionskiste:
        return {art, "munition", "feld_munition", "ausruestung.munition_kurz", "Munition", "ausruestung.munition_lang",
                "Munitionskiste", "ausruestung.munition_info",
                "Stellt eine Kiste auf, die Munition und Granaten für das Team auffüllt."};
    case FeldAusruestungArt::Plattenkiste:
        return {art, "platten", "feld_platten", "ausruestung.platten_kurz", "Platten", "ausruestung.platten_lang",
                "Plattenkiste", "ausruestung.platten_info",
                "Stellt eine Kiste auf, die Reserve-Panzerplatten für das Team liefert."};
    case FeldAusruestungArt::SanitaeterStation:
        return {art, "sanitaeter_station", "feld_sanitaeter", "ausruestung.sanitaeter_kurz", "Sanitäter",
                "ausruestung.sanitaeter_lang", "Sanitäter-Station", "ausruestung.sanitaeter_info",
                "Koffer mit grünem Heil-Ring: heilt im Ring und beschleunigt das Aufheben."};
    case FeldAusruestungArt::SpezialMagazin:
        return {art, "spezial_magazin", "feld_spezialmagazin", "ausruestung.spezialmagazin_kurz", "Spezial-Mag.",
                "ausruestung.spezialmagazin_lang", "Spezial-Magazin", "ausruestung.spezialmagazin_info",
                "Lädt sofort panzerbrechende Munition: mehr Schaden, voller Helm- und Panzerdurchschlag."};
    case FeldAusruestungArt::NotfallAdrenalin:
        return {art, "notfall_adrenalin", "feld_adrenalin", "ausruestung.adrenalin_kurz", "Adrenalin",
                "ausruestung.adrenalin_lang", "Notfall-Adrenalin", "ausruestung.adrenalin_info",
                "Bei voller Ladung stehst du einmal selbst wieder auf, wenn du fällst – auch im Solo."};
    }
    return feldInfo(FeldAusruestungArt::Munitionskiste);
}

std::optional<FeldAusruestungArt> feldAusKennung(const std::string& kennung) {
    for (int i = 0; i < FELD_ANZAHL; ++i) {
        const FeldAusruestungArt a = static_cast<FeldAusruestungArt>(i);
        if (kennung == feldKennung(a)) return a;
    }
    return std::nullopt;
}

const char* killstreakKennung(KillstreakArt art) {
    switch (art) {
    case KillstreakArt::Uav: return "uav";
    case KillstreakArt::Moerserschlag: return "moerser";
    case KillstreakArt::Overdrive: return "overdrive";
    case KillstreakArt::StoerImpuls: return "stoer_impuls";
    case KillstreakArt::SpielerSentry: return "sentry";
    case KillstreakArt::JaegerDrohnen: return "jaeger_drohnen";
    case KillstreakArt::Napalm: return "napalm";
    case KillstreakArt::JuggernautAnzug: return "juggernaut_anzug";
    }
    return "uav";
}

std::optional<KillstreakArt> killstreakAusKennung(const std::string& kennung) {
    for (int i = 0; i < KILLSTREAK_ANZAHL; ++i) {
        const KillstreakArt a = static_cast<KillstreakArt>(i);
        if (kennung == killstreakKennung(a)) return a;
    }
    if (kennung == "moerserschlag") return KillstreakArt::Moerserschlag;
    return std::nullopt;
}

KillstreakInfo killstreakInfo(KillstreakArt art) {
    switch (art) {
    case KillstreakArt::Uav:
        return {KillstreakArt::Uav, "uav", "werkbank.killstreak_uav_titel", "events.streak_uav_kurz",
                "werkbank.killstreak_uav_kurz_info", "streak_uav", 5, "UAV · Aufklärungsdrohne", "UAV",
                "Markiert Gegner 25 s auf dem Radar", 0x48E8FF};
    case KillstreakArt::Moerserschlag:
        return {KillstreakArt::Moerserschlag, "moerser", "events.streak_moerser_name", "events.streak_moerser_kurz",
                "werkbank.killstreak_moerser_kurz_info", "streak_moerser", 9, "Mörserschlag", "Mörser",
                "5 Artillerie-Salven auf Zielposition", 0xFF8436};
    case KillstreakArt::Overdrive:
        return {KillstreakArt::Overdrive, "overdrive", "events.streak_overdrive_name", "events.streak_overdrive_kurz",
                "werkbank.killstreak_overdrive_kurz_info", "streak_overdrive", 13, "Kampf-Overdrive", "Overdrive",
                "15 s +25 % Schaden, Feuerrate & Tempo", 0xFFD034};
    case KillstreakArt::StoerImpuls:
        return {art, "stoer_impuls", "events.streak_stoerimpuls_name", "events.streak_stoerimpuls_kurz",
                "werkbank.killstreak_stoerimpuls_kurz_info", "streak_stoerimpuls", 6, "Stör-Impuls", "Stör-Impuls",
                "EMP-Überflug: Kurz-Stun, danach ungenauere & langsamere Gegner", 0x60B9EE};
    case KillstreakArt::SpielerSentry:
        return {art, "sentry", "events.streak_sentry_name", "events.streak_sentry_kurz",
                "werkbank.killstreak_sentry_kurz_info", "streak_sentry", 7, "Selbstschuss-Geschütz", "Geschütz",
                "Aufstellbares Geschütz: 45 s oder 120 Schuss", 0x8CE05A};
    case KillstreakArt::JaegerDrohnen:
        return {art, "jaeger_drohnen", "events.streak_drohnen_name", "events.streak_drohnen_kurz",
                "werkbank.killstreak_drohnen_kurz_info", "streak_drohnen", 8, "Jäger-Drohnen-Schwarm", "Drohnen",
                "3 Kamikaze-Drohnen jagen gefährliche Gegner", 0xC08CFF};
    case KillstreakArt::Napalm:
        return {art, "napalm", "events.streak_napalm_name", "events.streak_napalm_kurz",
                "werkbank.killstreak_napalm_kurz_info", "streak_napalm", 10, "Napalm-Schlag", "Napalm",
                "Per Laser gesetzter Brand-Teppich (12 s)", 0xFF5A24};
    case KillstreakArt::JuggernautAnzug:
        return {art, "juggernaut_anzug", "events.streak_juggernaut_name", "events.streak_juggernaut_kurz",
                "werkbank.killstreak_juggernaut_kurz_info", "streak_juggernaut", 15, "Juggernaut-Anzug", "Juggernaut",
                "Minigun (250 Schuss) + dicke Bonus-Panzerung", 0xE23A3A};
    }
    return killstreakInfo(KillstreakArt::Uav);
}

int killstreakKills(const KillstreakWerte& ks, KillstreakArt art) {
    switch (art) {
    case KillstreakArt::Uav: return ks.uavKills;
    case KillstreakArt::Moerserschlag: return ks.moerserKills;
    case KillstreakArt::Overdrive: return ks.overdriveKills;
    case KillstreakArt::StoerImpuls: return ks.stoerImpuls.kills;
    case KillstreakArt::SpielerSentry: return ks.sentry.kills;
    case KillstreakArt::JaegerDrohnen: return ks.drohnen.kills;
    case KillstreakArt::Napalm: return ks.napalm.kills;
    case KillstreakArt::JuggernautAnzug: return ks.juggernaut.kills;
    }
    return ks.uavKills;
}

int killstreakFortschritt(int serie, int benoetigt) {
    if (benoetigt <= 0 || serie <= 0) return 0;
    return serie % benoetigt;
}

const char* killstreakPlatzTaste(int platz) {
    switch (platz) {
    case 0: return "[4]";
    case 1: return "[5]";
    case 2: return "[6]";
    }
    return "";
}

const char* aufgabenKennung(AufgabenArt art) {
    for (const AufgabenName& a : AUFGABEN) {
        if (a.art == art) return a.kennung;
    }
    return "kills";
}

std::optional<AufgabenArt> aufgabeAusKennung(const std::string& kennung) {
    for (const AufgabenName& a : AUFGABEN) {
        if (kennung == a.kennung) return a.art;
    }
    return std::nullopt;
}

// --- Spieler-Profil: Kennungen ---------------------------------------------------------------------------
namespace {
const char* const PROFIL_ART_NAMEN[PROFIL_ARTEN] = {"skin", "accessoire", "bild", "banner"};
const char* const PROFIL_SLOT_NAMEN[PROFIL_SLOTS] = {"kopf", "gesicht", "ruecken"};
const char* const PROFIL_BEDINGUNG_NAMEN[PROFIL_BEDINGUNGEN] = {
    "frei", "spielerlevel", "kills", "kopfschuesse", "beste_welle", "runden", "spielzeit_stunden",
    "medaille", "boss_sieg", "wellen_boss_siege", "hardcore_welle", "wiederbelebungen"};
} // namespace

const char* profilArtKennung(ProfilArt art) {
    const int i = static_cast<int>(art);
    return i >= 0 && i < PROFIL_ARTEN ? PROFIL_ART_NAMEN[i] : "bild";
}

std::optional<ProfilArt> profilArtAusKennung(const std::string& kennung) {
    for (int i = 0; i < PROFIL_ARTEN; ++i) {
        if (kennung == PROFIL_ART_NAMEN[i]) return static_cast<ProfilArt>(i);
    }
    return std::nullopt;
}

std::optional<ProfilSlot> profilSlotAusKennung(const std::string& kennung) {
    for (int i = 0; i < PROFIL_SLOTS; ++i) {
        if (kennung == PROFIL_SLOT_NAMEN[i]) return static_cast<ProfilSlot>(i);
    }
    return std::nullopt;
}

const char* profilBedingungKennung(ProfilBedingung bedingung) {
    const int i = static_cast<int>(bedingung);
    return i >= 0 && i < PROFIL_BEDINGUNGEN ? PROFIL_BEDINGUNG_NAMEN[i] : "frei";
}

std::optional<ProfilBedingung> profilBedingungAusKennung(const std::string& kennung) {
    for (int i = 0; i < PROFIL_BEDINGUNGEN; ++i) {
        if (kennung == PROFIL_BEDINGUNG_NAMEN[i]) return static_cast<ProfilBedingung>(i);
    }
    return std::nullopt;
}

const char* bossKennung(int gegnerTyp) {
    switch (static_cast<GegnerTyp>(gegnerTyp)) {
    case GegnerTyp::Juggernaut: return "juggernaut";
    case GegnerTyp::Pyromane: return "pyromane";
    case GegnerTyp::Phantom: return "phantom";
    case GegnerTyp::Techniker: return "techniker";
    case GegnerTyp::KommandantVex: return "vex";
    default: return nullptr;
    }
}

int bossAusKennung(const std::string& kennung) {
    for (int g = 0; g < GEGNER_TYPEN; ++g) {
        const char* k = bossKennung(g);
        if (k && kennung == k) return g;
    }
    return -1;
}


} // namespace milly
