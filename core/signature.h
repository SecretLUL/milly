// Digitale Signatur für den Selbst-Updater (M5d, Schritt 17; Ammar, 24.11.2026: „Digitale Signatur“).
//
// Verfahren: ECDSA mit der Kurve P-256 über die SHA-256-Prüfsumme. Gerechnet wird mit den Bordmitteln von Windows
// (CNG, bcrypt.dll), es kommt keine neue Bibliothek dazu. Der geheime Schlüssel liegt nur auf Ammars PC
// (außerhalb des Projektordners); im Spiel steckt nur der öffentliche Schlüssel, mit dem sich prüfen, aber nicht
// unterschreiben lässt.
//
// Unter Linux (der Koop-Server) gibt es das nicht: Der Server reicht Update-Dateien nur weiter, geprüft wird im
// Spiel. Dort melden alle Funktionen „geht nicht“.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace milly {

inline constexpr std::size_t SIGNATUR_BYTES = 64;      // r und s, je 32 Bytes
inline constexpr std::size_t OEFFENTLICH_BYTES = 64;   // X und Y des öffentlichen Schlüssels
inline constexpr std::size_t GEHEIM_BYTES = 96;        // X, Y und die geheime Zahl

using Signatur = std::array<std::uint8_t, SIGNATUR_BYTES>;
using OeffentlicherSchluessel = std::array<std::uint8_t, OEFFENTLICH_BYTES>;
using GeheimerSchluessel = std::array<std::uint8_t, GEHEIM_BYTES>;

// Kann dieses Programm Signaturen prüfen? (Windows: ja, Linux: nein)
bool signaturVerfuegbar();

// Stimmt die Signatur zu diesen Daten und diesem öffentlichen Schlüssel?
bool pruefeSignatur(const std::uint8_t* daten, std::size_t laenge, const std::uint8_t* signatur, std::size_t signaturLaenge,
                    const OeffentlicherSchluessel& oeffentlich);

// Nur für das Veröffentlichen (Ammars PC) und die Tests:
bool erzeugeSchluesselpaar(GeheimerSchluessel& geheim);
bool signiere(const std::uint8_t* daten, std::size_t laenge, const GeheimerSchluessel& geheim, Signatur& signatur);
// Der öffentliche Teil eines geheimen Schlüssels (seine ersten 64 Bytes).
OeffentlicherSchluessel oeffentlicherTeil(const GeheimerSchluessel& geheim);

} // namespace milly
