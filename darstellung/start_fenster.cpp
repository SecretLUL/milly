// Milly.exe: die Startdatei des Spielers (M5d, Schritt 17.4). Ohne Konsolenfenster; Fehler erscheinen als Fenster.
// Ein Doppelklick startet ins Hauptmenü. Startoptionen gehen weiter wie bei milly.exe (siehe milly.exe --hilfe).
#include "darstellung/meldung.h"
#include "darstellung/start.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdlib>
#include <string>
#include <vector>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    milly::setzeFensterProgramm(true);

    // Das Spiel sucht assets\ und werte\ neben sich: in den Ordner der Startdatei wechseln (wichtig bei
    // Verknüpfungen und beim Start aus einem anderen Ordner, auch bei langen Pfaden >= MAX_PATH).
    std::wstring exePfad;
    for (DWORD kap = 512; kap <= 32768; kap *= 2) {
        exePfad.assign(kap, L'\0');
        const DWORD laenge = GetModuleFileNameW(nullptr, exePfad.data(), kap);
        if (laenge == 0) {
            exePfad.clear();
            break;
        }
        if (laenge < kap) {
            exePfad.resize(laenge);
            break;
        }
        exePfad.clear();
    }
    if (!exePfad.empty()) {
        const std::size_t strich = exePfad.find_last_of(L"\\/");
        if (strich != std::wstring::npos) SetCurrentDirectoryW(exePfad.substr(0, strich).c_str());
    }

    std::vector<std::string> texte;
    for (int i = 0; i < __argc; ++i) texte.emplace_back(__argv[i] ? __argv[i] : "");
    if (texte.empty()) texte.emplace_back("Milly.exe");
    // „--nach-update“ und „--warte-pid <PID>“ hängt das Programm selbst an, wenn es sich für/nach einem Update
    // neu startet: Das zählt nicht als eigene Startoption.
    std::size_t eigene = 0;
    for (std::size_t i = 1; i < texte.size(); ++i) {
        if (texte[i] == "--nach-update") continue;
        if (texte[i] == "--warte-pid") {
            if (i + 1 < texte.size()) ++i;
            continue;
        }
        ++eigene;
    }
    if (eigene == 0) {
        // Doppelklick: ins Hauptmenü; die Runde wird mitgeschnitten, Ausgaben landen in ergebnisse\spiel.
        texte.insert(texte.end(), {"--hauptmenue", "--aufnehmen", "--ausgabe", "ergebnisse\\spiel"});
    }
    std::vector<char*> zeiger;
    for (std::string& t : texte) zeiger.push_back(t.data());
    zeiger.push_back(nullptr);
    return millyHaupt(static_cast<int>(texte.size()), zeiger.data());
}
