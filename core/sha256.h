// SHA-256-Prüfsumme (für den Selbst-Updater, M5d Schritt 17): selbst geschrieben nach dem öffentlichen Standard
// FIPS 180-4, damit keine neue Bibliothek nötig ist und Windows und Linux dasselbe rechnen.
// Die Tests prüfen sie gegen die bekannten Beispielwerte des Standards.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

using Sha256Wert = std::array<std::uint8_t, 32>;

class Sha256 {
public:
    Sha256();
    void fuege(const void* daten, std::size_t laenge);
    Sha256Wert ende(); // danach nicht weiterbenutzen

private:
    void block(const std::uint8_t* b);
    std::uint32_t h_[8];
    std::uint8_t puffer_[64];
    std::size_t imPuffer_ = 0;
    std::uint64_t gesamt_ = 0;
};

Sha256Wert sha256(const void* daten, std::size_t laenge);
// Prüfsumme und Größe einer Datei. false, wenn sie nicht lesbar ist.
bool sha256Datei(const std::string& pfad, Sha256Wert& wert, std::uint64_t* groesse = nullptr);

// Bytes als kleine Hex-Ziffern und zurück (ausHex: false bei falscher Länge oder fremden Zeichen).
std::string alsHex(const std::uint8_t* daten, std::size_t laenge);
bool ausHex(const std::string& text, std::uint8_t* ziel, std::size_t laenge);

} // namespace milly
