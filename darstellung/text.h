// Zentrale Texte für Menüs und Meldungen (M5d, Schritt 17.6; vorbereitet für spätere englische Übersetzung).
//
// Alle sichtbaren Menü-Texte liegen in einer Sprachdatei (Standard: assets/sprachen/de.toml) statt verstreut im
// Code. Eine Übersetzung braucht später nur eine neue Datei (z. B. en.toml), ohne Code zu ändern.
//
// Benutzung:
//   T("hauptmenue.spielen", "SPIELEN")                -> const char* (gültig bis zum nächsten ladeTexte())
//   Tf("auswertung.treffer_tip", "{0} von {1}", {a,b}) -> std::string (Platzhalter {0}, {1}, ... frei umstellbar)
#pragma once

#include <initializer_list>
#include <string>
#include <vector>

namespace milly {

// Lädt eine Sprachdatei im TOML-Format ([abschnitt] + schluessel = "Text").
// Liefert true, wenn die Datei gelesen wurde; bei Fehler steht der Grund in *fehler.
bool ladeTexte(const std::string& datei, std::string* fehler = nullptr);

// Anzahl der geladenen Einträge und Pfad der zuletzt geladenen Datei.
int anzahlTexte();
const std::string& geladeneSprachDatei();

// Liefert den Text zum Schlüssel (z. B. "haupt.spielen"). Fehlt der Schlüssel in der geladenen Datei,
// wird er für die Prüfung gemerkt und ersatz zurückgegeben (oder der Schlüssel selbst, wenn ersatz leer ist).
const char* T(const char* schluessel, const char* ersatz = nullptr);

// Wie T(), ersetzt zusätzlich Platzhalter {0}, {1}, {2}, ... durch die angegebenen Texte.
std::string Tf(const char* schluessel, const char* ersatz, std::initializer_list<std::string> werte);

// Übersetzt einen deutschen Anzeige-Text, der NICHT aus der Sprachdatei kommt (Namen und Beschreibungen aus
// werte/*.toml, Texte aus dem Spielkern, feste Texte im Code). Der deutsche Text selbst ist der Schlüssel; die
// Übersetzungen stehen in assets/sprachen/<sprache>_begriffe.toml ("Deutsch" = "English"). Bei Deutsch (keine
// Begriffs-Datei) und bei unbekannten Texten kommt der Text unverändert zurück. Die std::string-Fassung findet
// auch Texte mit Zahlen über ein Muster ("5 Stürmer ausschalten" -> "{0} Stürmer ausschalten").
const char* Tw(const char* deutsch);
std::string Tw(const std::string& deutsch);

// Sprachdatei zur Kennung aus den Einstellungen ("en" oder "de").
std::string sprachDateiFuer(const std::string& kennung);

// Deutsche Texte, die über Tw() angefragt wurden, aber in der Begriffs-Datei fehlten (für Protokoll & Prüfung).
std::vector<std::string> fehlendeBegriffe();

// Schlüssel, die seit dem letzten Laden angefragt wurden, aber in der Sprachdatei fehlten (für Protokoll & Prüfung).
std::vector<std::string> fehlendeTexte();
void leereFehlendeTexte();

} // namespace milly
