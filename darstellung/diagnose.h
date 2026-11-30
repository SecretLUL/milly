// Absturz- & Freeze-Wächter sowie anonymer Diagnose-Upload (M6).
// Header bleibt frei von <windows.h>, damit er problemlos mit raylib.h eingebunden werden kann.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace milly {

struct DiagnoseKonfig {
    std::string berichtOrdner;  // z. B. "ergebnisse" (oder Test-Ausgabeordner)
    std::string ausgangOrdner;  // z. B. "ergebnisse/diagnose_ausgang"
    std::string gesendetOrdner; // z. B. "ergebnisse/diagnose_gesendet"
    std::string apiUrl;         // z. B. "https://milly-api.example.com"
    bool uploadErlaubt = false;
    int freezeSchwelleMs = 8000;
};

void richteDiagnoseEin(const DiagnoseKonfig& konfig);
void setzeDiagnoseUploadErlaubt(bool erlaubt);
void setzeDiagnoseVersion(const std::string& version, const std::string& programmName, unsigned protokoll);
void aktualisiereDiagnoseSystem(const std::string& gpu, const std::string& opengl, const std::string& grafikKurz);

// Lock-free Phasen- und Herzschlag-Tracking für Absturz- & Freeze-Berichte.
// Übergebene const char*-Zeiger müssen statische String-Literale sein.
void waechterPhase(const char* phase);
void waechterHerzschlag(const char* phase, const char* szene, const char* modus, int welle, std::uint64_t takt,
                        int gegner, float frameMs, bool fokus, bool minimiert);
void setzeWaechterLadeModus(bool aktiv);

// Pausiert die Freeze-Erkennung während blockierender Systemdialoge (z. B. MessageBox).
struct WaechterPauseGuard {
    WaechterPauseGuard();
    ~WaechterPauseGuard();
    WaechterPauseGuard(const WaechterPauseGuard&) = delete;
    WaechterPauseGuard& operator=(const WaechterPauseGuard&) = delete;
};

void starteFreezeWaechter();
void stoppeFreezeWaechter();

// Erkennt harte Vor-Sitzungs-Abbrüche ohne SEH anhand von sitzung_aktiv.txt und markiert den aktuellen Start.
void pruefeVorherigeSitzungUndMarkiereStart();
void beendeDiagnoseSitzungSauber();

// Sendet anonyme Berichte aus dem Ausgangsordner an POST /api/diagnose (ohne Bearer-Token).
void sendeAusstehendeDiagnosenAsync();
bool sendeAusstehendeDiagnosenSynchron(const std::string& ausgangOrdner, const std::string& apiUrl);

// Erzeugt einen anonymen Bericht bei ungefangener C++-Ausnahme in millyHaupt.
void meldeAusnahmeBericht(const char* quelle, const char* meldung);

// --- Interne Hilfsfunktionen für darstellung/meldung_win.cpp ---
void fuegeDiagnoseKontextAn(char* ziel, std::size_t groesse);
bool diagnoseUploadErlaubt();
void stelleCrashBerichtInAusgangUndSende(const char* lokalTextDatei);
bool initSymboleEinmalig();
void formatiereAdresseMitSymbol(std::uint64_t adresse, char* ziel, std::size_t groesse);

} // namespace milly
