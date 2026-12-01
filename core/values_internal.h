// Interne TOML-Lesehelfer für core/values.cpp, core/values_enemies.cpp und core/values_catalog.cpp.
#pragma once

#include "core/values.h"

#include <toml++/toml.hpp>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace milly::werte_intern {

inline constexpr int DATEI_ANZAHL = 7;
inline constexpr const char* DATEIEN[DATEI_ANZAHL] = {"player.toml", "weapons.toml", "enemies.toml", "attachments.toml",
                                                      "waves.toml",  "perks.toml",   "progress.toml"};
// progress.toml (Level-Kurven, Freischaltungen, Aufgaben) ändert nichts am Ablauf einer
// Runde und zählt deshalb nicht zur Prüfsumme: Feintunen der XP macht keine Aufnahme ungültig.
inline constexpr int DATEIEN_IN_PRUEFSUMME = 6;

// Liest Werte aus einem Abschnitt und merkt sich, welche Namen benutzt wurden.
// So fallen Tippfehler auf: Ein Name, den das Spiel nicht kennt, ist ein Fehler.
class Abschnitt {
public:
    Abschnitt(const toml::table& datei, const std::string& dateiName, const std::string& name,
              std::vector<std::string>& fehler)
        : dateiName_(dateiName), name_(name), fehler_(fehler) {
        tabelle_ = datei[name].as_table();
        if (!tabelle_) melde("Der Abschnitt [" + name + "] fehlt.");
    }

    float zahl(const char* schluessel, double min, double max) {
        gelesen_.insert(schluessel);
        if (!tabelle_) return 0.0f;
        const std::optional<double> wert = (*tabelle_)[schluessel].value<double>();
        if (!wert) {
            melde(std::string("Der Wert \"") + schluessel + "\" fehlt oder ist keine Zahl.");
            return 0.0f;
        }
        if (*wert < min || *wert > max) {
            std::ostringstream text;
            text << "Der Wert \"" << schluessel << "\" = " << *wert << " liegt außerhalb des erlaubten Bereichs ("
                 << min << " bis " << max << ").";
            melde(text.str());
        }
        return static_cast<float>(*wert);
    }

    int ganzzahl(const char* schluessel, int min, int max) {
        return static_cast<int>(zahl(schluessel, min, max) + 0.5f);
    }

    std::string text(const char* schluessel) {
        gelesen_.insert(schluessel);
        if (!tabelle_) return {};
        const std::optional<std::string> wert = (*tabelle_)[schluessel].value<std::string>();
        if (!wert || wert->empty()) {
            melde(std::string("Der Text \"") + schluessel + "\" fehlt.");
            return {};
        }
        return *wert;
    }

    // Wie zahl(), aber der Wert darf fehlen (dann gilt der Standard).
    float optZahl(const char* schluessel, double min, double max, float standard = 0.0f) {
        gelesen_.insert(schluessel);
        if (!tabelle_ || !tabelle_->contains(schluessel)) return standard;
        return zahl(schluessel, min, max);
    }

    bool optSchalter(const char* schluessel, bool standard = false) {
        gelesen_.insert(schluessel);
        if (!tabelle_ || !tabelle_->contains(schluessel)) return standard;
        const std::optional<bool> wert = (*tabelle_)[schluessel].value<bool>();
        if (!wert) {
            melde(std::string("Der Wert \"") + schluessel + "\" muss true oder false sein.");
            return standard;
        }
        return *wert;
    }

    std::string optText(const char* schluessel) {
        gelesen_.insert(schluessel);
        if (!tabelle_ || !tabelle_->contains(schluessel)) return {};
        const std::optional<std::string> wert = (*tabelle_)[schluessel].value<std::string>();
        if (!wert) {
            melde(std::string("Der Wert \"") + schluessel + "\" muss ein Text in Anführungszeichen sein.");
            return {};
        }
        return *wert;
    }

    void fehler(const std::string& text) { melde(text); }
    // Diesen Namen als bekannt merken (wenn ihn eine eigene Funktion liest).
    void markiere(const char* schluessel) { gelesen_.insert(schluessel); }

    std::vector<RueckstossSchritt> muster(const char* schluessel) {
        gelesen_.insert(schluessel);
        std::vector<RueckstossSchritt> ergebnis;
        if (!tabelle_) return ergebnis;
        const toml::array* liste = (*tabelle_)[schluessel].as_array();
        if (!liste || liste->empty()) {
            melde(std::string("Die Liste \"") + schluessel + "\" fehlt oder ist leer.");
            return ergebnis;
        }
        for (const toml::node& eintrag : *liste) {
            const toml::array* paar = eintrag.as_array();
            std::optional<double> seite, hoch;
            if (paar && paar->size() == 2) {
                seite = (*paar)[0].value<double>();
                hoch = (*paar)[1].value<double>();
            }
            if (!seite || !hoch) {
                melde(std::string("In der Liste \"") + schluessel +
                      "\" muss jeder Eintrag aus zwei Zahlen bestehen: [seitlich, hoch].");
                return {};
            }
            ergebnis.push_back({static_cast<float>(*seite), static_cast<float>(*hoch)});
        }
        return ergebnis;
    }

    // Meldet alle Namen in der Datei, die das Spiel nicht kennt.
    void pruefeUnbekannte() {
        if (!tabelle_) return;
        for (const auto& [schluessel, wert] : *tabelle_) {
            (void)wert;
            const std::string name(schluessel.str());
            if (!gelesen_.count(name)) {
                melde("Unbekannter Name \"" + name + "\". Vielleicht ein Tippfehler?");
            }
        }
    }

private:
    void melde(const std::string& text) { fehler_.push_back(dateiName_ + ", [" + name_ + "]: " + text); }

    const toml::table* tabelle_ = nullptr;
    std::string dateiName_;
    std::string name_;
    std::vector<std::string>& fehler_;
    std::set<std::string> gelesen_;
};

// Meldet Abschnitte in einer Datei, die das Spiel nicht kennt.
inline void pruefeAbschnitte(const toml::table& datei, const std::string& dateiName,
                             std::initializer_list<const char*> bekannte, std::vector<std::string>& fehler) {
    for (const auto& [schluessel, wert] : datei) {
        (void)wert;
        const std::string name(schluessel.str());
        bool bekannt = false;
        for (const char* b : bekannte) bekannt = bekannt || name == b;
        if (!bekannt) fehler.push_back(dateiName + ": Unbekannter Abschnitt [" + name + "].");
    }
}

// Liest eine Farbe wie "#6B7A4F".
inline bool leseFarbe(const std::string& text, std::uint32_t* farbe) {
    if (text.size() != 7 || text[0] != '#') return false;
    std::uint32_t wert = 0;
    for (std::size_t i = 1; i < 7; ++i) {
        const char c = text[i];
        std::uint32_t ziffer = 0;
        if (c >= '0' && c <= '9') ziffer = static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') ziffer = static_cast<std::uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') ziffer = static_cast<std::uint32_t>(c - 'A' + 10);
        else return false;
        wert = wert * 16 + ziffer;
    }
    *farbe = wert;
    return true;
}

void leseGegner(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler);
void leseFortschritt(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler);

} // namespace milly::werte_intern
