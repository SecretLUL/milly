// Anonymer Server-Speicher & Anonymisierung für Absturz-, Ausnahme- und Freeze-Berichte.
// Läuft im Spielkern (Windows & Linux) ohne externe Bibliotheken.
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace milly {

// Entfernt persönliche Merkmale (Windows-Benutzerpfade, Online-Kontonamen, Bearer-/Sitzungs-Tokens)
// aus Protokoll- und Diagnosetexten, während technische Daten (Stackframes, GPU, Phase) erhalten bleiben.
std::string anonymisiereDiagnoseText(const std::string& text);

struct DiagnoseEingang {
    std::string typ;     // absturz | freeze | ausnahme | unerwartetes_ende
    std::string version; // Paket-/Build-Stand + Protokoll
    std::string sitzung; // Ephemere Zufalls-ID dieses Programmlaufs
    std::string bericht; // Technischer Diagnosetext
};

class DiagnoseSpeicher {
public:
    explicit DiagnoseSpeicher(std::string basisOrdner, bool rateLimitAktiv = true);

    void setzeBasisOrdner(std::string basisOrdner);
    void setzeRateLimit(bool aktiv);

    // Prüft Eingaben & Rate-Limit, anonymisiert den Text und speichert den Bericht atomar
    // unter <basisOrdner>/diagnose/YYYY-MM-DD_HHMMSS_<typ>_<4hex>.txt (ohne IP zu speichern).
    bool speichereBericht(const DiagnoseEingang& eingang, const std::string& quelleIp,
                          std::string* dateiNameOut = nullptr, std::string* fehlerOut = nullptr,
                          int* httpCodeOut = nullptr);

    std::string diagnoseOrdner() const;

private:
    bool pruefeRateLimit(const std::string& quelleIp, std::int64_t jetzt);
    void rotiereDateien();

    std::string basisOrdner_;
    bool rateLimitAktiv_ = true;

    mutable std::mutex sperre_;
    std::unordered_map<std::string, std::deque<std::int64_t>> ipAnfragen_;
    std::deque<std::int64_t> gesamtAnfragen_;
};

} // namespace milly
