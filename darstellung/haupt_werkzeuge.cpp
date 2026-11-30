// Hauptprogramm der Darstellung: kleine Helfer und Werkzeuge (Refactoring Phase 6d, aus haupt.cpp
// verschoben): Uhrzeit, Einblendungs-Farben, Screenshot speichern, Werkzeug-Aufgaben ohne Spiel
// (Bildvergleich, Aufnahme erzeugen, Symbolbilder, Waffen-Prüfung), verständliche Meldungen zu fehlenden
// Dateien, Fenster-Symbol und der künstliche Freeze für den Test des Freeze-Wächters.
#include "darstellung/haupt_intern.h"

#include "darstellung/diagnose.h"
#include "darstellung/meldung.h"
#include "darstellung/optionen.h"
#include "darstellung/symbole.h"
#include "darstellung/zeichner.h"
#include "kern/bildvergleich.h"
#include "kern/bot.h"
#include "kern/werte.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>

namespace milly::haupt_intern {

void Protokoll::zeile(const char* format, ...) {
    char text[2048];
    va_list argumente;
    va_start(argumente, format);
    std::vsnprintf(text, sizeof text, format, argumente);
    va_end(argumente);
    std::printf("%s\n", text);
    std::fflush(stdout);
    absturzNotiz(text); // die letzten Zeilen stehen im Absturzbericht (M5d, Schritt 17.3)
    inhalt_ += text;
    inhalt_ += '\n';
}

void Protokoll::speichere(const std::string& datei) const {
    std::ofstream aus(datei, std::ios::binary);
    aus << inhalt_;
}

std::string jetztAlsText() {
    const std::time_t jetzt = std::time(nullptr);
    char text[64];
    std::strftime(text, sizeof text, "%d.%m.%Y %H:%M:%S", std::localtime(&jetzt));
    return text;
}

// Heutiges Datum (Uhr des PCs) als Tag-Nummer, für die täglichen Aufgaben (M4b).
int heuteVonUhr() {
    const std::time_t jetzt = std::time(nullptr);
    const std::tm* t = std::localtime(&jetzt);
    return tagNummer(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
}

Color farbeFuer(FortschrittsMeldung::Art art) {
    switch (art) {
    case FortschrittsMeldung::Art::SpielerLevel: return Color{255, 215, 90, 255};
    case FortschrittsMeldung::Art::WaffenLevel: return Color{140, 210, 255, 255};
    case FortschrittsMeldung::Art::Aufgabe: return Color{150, 255, 150, 255};
    case FortschrittsMeldung::Art::Tarnmuster: return Color{235, 175, 255, 255};
    case FortschrittsMeldung::Art::Trophaee: return Color{255, 196, 82, 255};
    case FortschrittsMeldung::Art::Profil: return Color{120, 225, 235, 255};
    }
    return RAYWHITE;
}

bool speichereBild(const Zeichner& zeichner, const std::string& datei) {
    Image bild = zeichner.leseBild();
    const bool ok = ExportImage(bild, datei.c_str());
    UnloadImage(bild);
    return ok;
}

// --- Werkzeug: zwei Screenshots vergleichen ----------------------------------
int vergleicheBildDateien(const Optionen& o) {
    Image a = LoadImage(o.bildA.c_str());
    Image b = LoadImage(o.bildB.c_str());
    if (!a.data || !b.data) {
        std::printf("FEHLER: Bild nicht lesbar: %s\n", !a.data ? o.bildA.c_str() : o.bildB.c_str());
        if (a.data) UnloadImage(a);
        if (b.data) UnloadImage(b);
        return 2;
    }
    ImageFormat(&a, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&b, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const auto* da = static_cast<const std::uint8_t*>(a.data);
    const auto* db = static_cast<const std::uint8_t*>(b.data);
    const std::vector<std::uint8_t> va(da, da + static_cast<std::size_t>(a.width) * a.height * 4);
    const std::vector<std::uint8_t> vb(db, db + static_cast<std::size_t>(b.width) * b.height * 4);
    const BildVergleich v = vergleicheBilder(va, a.width, a.height, vb, b.width, b.height);

    std::printf("Bild A: %s (%d x %d)\n", o.bildA.c_str(), a.width, a.height);
    std::printf("Bild B: %s (%d x %d)\n", o.bildB.c_str(), b.width, b.height);
    if (!v.vergleichbar) {
        std::printf("Ergebnis: VERSCHIEDEN (unterschiedliche Bildgroesse)\n");
    } else {
        std::printf("Abweichende Pixel: %zu von %zu (%.4f %%, erlaubt ist kein einziger)\n", v.abweichend, v.pixel,
                    v.anteilAbweichend * 100.0);
        std::printf("Ergebnis: %s\n", v.gleich() ? "GLEICH" : "VERSCHIEDEN");
    }
    UnloadImage(a);
    UnloadImage(b);
    return v.gleich() ? 0 : 1;
}

// --- Werkzeug: künstliche Aufnahme erzeugen ----------------------------------
int erzeugeAufnahmeDatei(const Optionen& o) {
    Aufnahme aufnahme;
    if (o.szene == "spiel" || o.szene == "schiessstand" || o.szene == "wellen") {
        // Ein Bot, der wirklich kämpft (auf der Testmap gegen Soldaten, im Schießstand gegen Puppen).
        // Er braucht dafür die Werte-Dateien und den Bau der Waffe.
        std::string fehler;
        const auto werte = ladeWerte(o.werteOrdner, &fehler);
        if (!werte) {
            meldeFehler(werteFehlerText(o.werteOrdner, fehler));
            return 2;
        }
        // Ein alter Bau-Text (nur Sturmgewehr) ergibt den Bot wie vor M4; mit "primaer=..." ein
        // ganzes Loadout, und der Bot wechselt dann auch die Waffe (M4).
        Loadout loadout = loadoutAusText(o.bau);
        const int entfernt = bereinige(loadout, *werte);
        if (entfernt > 0) std::printf("HINWEIS: %d Teile aus --bau gibt es nicht; sie wurden weggelassen.\n", entfernt);
        const auto w = std::make_shared<const Werte>(*werte);
        if (o.bau.rfind("primaer=", 0) == 0) {
            aufnahme = erzeugeKampfAufnahme(w, o.saat, o.aufnahmeTakte, o.szene, loadout);
        } else {
            Bau bau = loadout.bauVon(WaffenKlasse::Sturmgewehr);
            bau.rauch = loadout.rauch;
            aufnahme = erzeugeKampfAufnahme(w, o.saat, o.aufnahmeTakte, o.szene, bau);
        }
        std::printf("Loadout: %s\n", aufnahme.bau.c_str());
    } else {
        aufnahme = erzeugeTestAufnahme(o.saat, o.aufnahmeTakte, o.szene);
    }
    const std::filesystem::path datei(o.aufnahmeDatei);
    if (datei.has_parent_path()) std::filesystem::create_directories(datei.parent_path());
    if (!speichere(aufnahme, o.aufnahmeDatei)) {
        std::printf("FEHLER: Aufnahme konnte nicht gespeichert werden: %s\n", o.aufnahmeDatei.c_str());
        return 2;
    }
    std::printf("Aufnahme erzeugt: %s (Szene %s, %zu Takte, Saat %llu)\n", o.aufnahmeDatei.c_str(),
                aufnahme.szene.c_str(), aufnahme.takte.size(), static_cast<unsigned long long>(aufnahme.saat));
    return 0;
}

// --- Verständliche Meldungen statt Absturz (M5d, Schritt 17.3) ---------------------
// Hinweis, der unter jeder Meldung zu fehlenden Dateien steht.
std::string dateiHinweis() {
    return "\n\nMilly braucht die Ordner \"assets\" und \"werte\" vollständig neben der Startdatei. "
           "Hast du das Spiel als ZIP-Datei bekommen: bitte den ganzen Ordner entpacken und nicht direkt aus der "
           "ZIP-Datei starten.";
}

// Fehler in den Werte-Dateien: Der Leser nennt Datei, Zeile und Grund; dazu, was man tun kann.
std::string werteFehlerText(const std::string& ordner, const std::string& fehler) {
    std::error_code ec;
    if (!std::filesystem::is_directory(ordner, ec)) {
        return "Der Ordner \"" + ordner + "\" mit den Werte-Dateien fehlt." + dateiHinweis();
    }
    if (fehler.rfind("Werte-Datei nicht gefunden", 0) == 0) return fehler + "." + dateiHinweis();
    return "In den Werte-Dateien (Ordner \"" + ordner + "\") steckt ein Fehler:\n\n" + fehler +
           "\n\nHast du eine Datei selbst geändert: bitte die Stelle berichtigen oder die Änderung zurücknehmen. "
           "Sonst hilft es, das Spiel neu zu entpacken.";
}

// Prüft vor dem Öffnen des Fensters, ob die mitgelieferten Dateien da sind. Liefert die Meldung oder leer.
std::string fehlendeSpieldateien() {
    auto baueMeldung = [](const std::string& grund, const std::error_code& fehlerEc) {
        std::error_code pfadEc;
        const std::filesystem::path aktueller = std::filesystem::current_path(pfadEc);
        std::string meldung = grund + dateiHinweis();
        if (!pfadEc && !aktueller.empty()) {
            meldung += "\n\nAktueller Ordner: " + aktueller.string();
        }
        if (fehlerEc) {
            meldung += "\nSystem-Hinweis: " + fehlerEc.message() + " (Code " + std::to_string(fehlerEc.value()) + ")";
        }
        return meldung;
    };
    std::error_code ec;
    if (!std::filesystem::is_directory("assets", ec)) {
        return baueMeldung("Der Ordner \"assets\" (Bilder, Klänge, Schriften) fehlt.", ec);
    }
    for (const char* ordner : {"assets/shader", "assets/sounds", "assets/sprachen"}) {
        ec.clear();
        if (!std::filesystem::is_directory(ordner, ec)) {
            return baueMeldung(std::string("Der Ordner \"") + ordner + "\" fehlt.", ec);
        }
    }
    return "";
}

// Fenster-Symbol (M5d, Schritt 17.4): aus assets/milly.svg in den üblichen Größen ausgemalt.
void setzeFensterSymbol() {
    std::vector<Image> bilder;
    for (int groesse : {16, 24, 32, 48, 64}) {
        Image bild = ladeSvgBild("assets/milly.svg", groesse);
        if (bild.data) bilder.push_back(bild);
    }
    if (!bilder.empty()) SetWindowIcons(bilder.data(), static_cast<int>(bilder.size()));
    for (Image& bild : bilder) UnloadImage(bild);
}

// Werkzeug: das Symbol des Programms in mehreren Größen als PNG schreiben (daraus entsteht darstellung/milly.ico).
int schreibeSymbolBilder(const std::string& ordner) {
    std::filesystem::create_directories(ordner);
    int geschrieben = 0;
    for (int groesse : {16, 24, 32, 48, 64, 128, 256}) {
        Image bild = ladeSvgBild("assets/milly.svg", groesse);
        if (!bild.data) continue;
        const std::string datei = ordner + "/milly_" + std::to_string(groesse) + ".png";
        if (ExportImage(bild, datei.c_str())) ++geschrieben;
        UnloadImage(bild);
    }
    std::printf("%d Bilder des Programm-Symbols geschrieben nach %s\n", geschrieben, ordner.c_str());
    return geschrieben == 7 ? 0 : 1;
}

// Werkzeug: automatische 3D-Geometrie- und Skin-Prüfung der Waffenmodelle ohne Fenster (Waffen-Bau-Pipeline).
int pruefeWaffenKommando(const Optionen& o) {
    std::string fehler;
    const std::optional<Werte> werte = ladeWerte(o.werteOrdner, &fehler);
    if (!werte) {
        std::fprintf(stderr, "Werte-Ordner '%s' konnte nicht geladen werden: %s\n", o.werteOrdner.c_str(), fehler.c_str());
        return 2;
    }
    std::vector<WaffenKlasse> liste;
    std::vector<Sonderwaffe> sonder; // Grundgerüst 29.11.2026: Sonderwaffen wie „minigun“
    if (o.pruefeWaffenFilter.empty() || o.pruefeWaffenFilter == "alle") {
        for (int i = 0; i < WAFFEN_ANZAHL; ++i) liste.push_back(static_cast<WaffenKlasse>(i));
        for (int i = 1; i <= SONDERWAFFEN_ANZAHL; ++i) sonder.push_back(static_cast<Sonderwaffe>(i));
    } else if (const std::optional<WaffenKlasse> k = waffeAusKennung(o.pruefeWaffenFilter)) {
        liste.push_back(*k);
    } else if (const std::optional<Sonderwaffe> sw = sonderwaffeAusKennung(o.pruefeWaffenFilter)) {
        sonder.push_back(*sw);
    } else {
        std::fprintf(stderr, "Unbekannte Waffe fuer --pruefe-waffen: '%s'\n", o.pruefeWaffenFilter.c_str());
        return 2;
    }

    int sauberAnzahl = 0;
    for (WaffenKlasse klasse : liste) {
        const WaffenKomplettBefund b = pruefeWaffeKomplett(*werte, klasse);
        const std::string bericht = formatiereWaffenPruefBericht(b);
        std::printf("%s", bericht.c_str());
        if (b.sauber()) ++sauberAnzahl;
    }
    for (Sonderwaffe w : sonder) {
        const WaffenKomplettBefund b = pruefeSonderwaffeKomplett(w);
        const std::string bericht = formatiereWaffenPruefBericht(b);
        std::printf("%s", bericht.c_str());
        if (b.sauber()) ++sauberAnzahl;
    }
    const std::size_t gesamt = liste.size() + sonder.size();
    std::printf("Gesamt: %d/%zu Waffen sauber\n", sauberAnzahl, gesamt);
    return sauberAnzahl == static_cast<int>(gesamt) ? 0 : 1;
}

// Verhindert Inlining, damit der Freeze-Stacktrace im Test eindeutig erkennbar bleibt.
#ifdef _MSC_VER
__declspec(noinline)
#endif
void simuliereTestFreeze() {
    waechterPhase("test_freeze");
    // ~1,8 s blockieren (reicht für 600-ms-Schwelle + 500-ms-Probe-Abstand + Dateischreiben).
    std::this_thread::sleep_for(std::chrono::milliseconds(1800));
}

} // namespace milly::haupt_intern
