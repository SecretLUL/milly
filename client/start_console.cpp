// milly.exe: das Programm mit Konsole (Tests, Werkzeuge, Startdateien in tools\start).
// Unter Linux dient dieses Programm zugleich als direkte Startdatei des Spielers (./Milly -> Hauptmenü).
#include "client/start.h"

#ifndef _WIN32
#include <filesystem>
#include <limits.h>
#include <string>
#include <unistd.h>
#include <vector>
#endif

int main(int argc, char** argv) {
#ifndef _WIN32
    // Wenn assets/ und config/ nicht im aktuellen Ordner liegen, neben der Programmdatei suchen
    // (wichtig beim Start über Dateimanager, Desktop-Verknüpfung oder aus einem anderen Ordner).
    std::error_code ec;
    if (!std::filesystem::is_directory("assets", ec) || !std::filesystem::is_directory("config", ec)) {
        char buf[PATH_MAX] = {};
        const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            const std::filesystem::path exeOrdner = std::filesystem::path(buf).parent_path();
            if (std::filesystem::is_directory(exeOrdner / "assets", ec) &&
                std::filesystem::is_directory(exeOrdner / "config", ec)) {
                std::filesystem::current_path(exeOrdner, ec);
            }
        }
    }

    std::vector<std::string> texte;
    for (int i = 0; i < argc; ++i) texte.emplace_back(argv[i] ? argv[i] : "");
    if (texte.empty()) texte.emplace_back("milly");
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
        // Direkter Start ohne Optionen: ins Hauptmenü (wie Milly.exe unter Windows).
        texte.insert(texte.end(), {"--hauptmenue", "--aufnehmen", "--ausgabe", "output/spiel"});
    }
    std::vector<char*> zeiger;
    zeiger.reserve(texte.size() + 1);
    for (std::string& t : texte) zeiger.push_back(t.data());
    zeiger.push_back(nullptr);
    return millyHaupt(static_cast<int>(texte.size()), zeiger.data());
#else
    return millyHaupt(argc, argv);
#endif
}
