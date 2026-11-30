#include <doctest/doctest.h>

#include "helpers.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace milly;
using namespace testhilfe;

namespace {

// Findet die Zeile "name = wert" und liefert Anfang des Namens, Anfang und Ende des Werts.
// Die Tests hängen so nicht davon ab, welche Zahlen gerade in den Werte-Dateien stehen.
struct Fundstelle {
    std::size_t name = std::string::npos, wertAnfang = 0, wertEnde = 0;
};
Fundstelle finde(const std::string& text, const std::string& name) {
    std::size_t zeile = 0;
    while (zeile < text.size()) {
        std::size_t ende = text.find('\n', zeile);
        if (ende == std::string::npos) ende = text.size();
        const std::size_t anfang = text.find_first_not_of(" \t", zeile);
        if (anfang != std::string::npos && text.compare(anfang, name.size(), name) == 0) {
            const std::size_t nach = anfang + name.size();
            const std::size_t gleich = text.find_first_not_of(" \t", nach);
            if (gleich < ende && text[gleich] == '=') {
                Fundstelle f;
                f.name = anfang;
                f.wertAnfang = gleich + 1;
                f.wertEnde = std::min(text.find('#', f.wertAnfang), ende);
                while (f.wertEnde > f.wertAnfang && (text[f.wertEnde - 1] == ' ' || text[f.wertEnde - 1] == '\r')) {
                    --f.wertEnde;
                }
                return f;
            }
        }
        zeile = ende + 1;
    }
    return {};
}

std::string setze(std::string text, const std::string& name, const std::string& wert) {
    const Fundstelle f = finde(text, name);
    REQUIRE_MESSAGE(f.name != std::string::npos, "Der Wert fehlt in der Werte-Datei: " << name);
    text.replace(f.wertAnfang, f.wertEnde - f.wertAnfang, " " + wert);
    return text;
}

std::string benenneUm(std::string text, const std::string& name, const std::string& neuerName) {
    const Fundstelle f = finde(text, name);
    REQUIRE_MESSAGE(f.name != std::string::npos, "Der Wert fehlt in der Werte-Datei: " << name);
    text.replace(f.name, name.size(), neuerName);
    return text;
}

struct Dateien {
    std::string spieler = liesDatei("player.toml");
    std::string waffen = liesDatei("weapons.toml");
    std::string gegner = liesDatei("enemies.toml");
    std::string attachments = liesDatei("attachments.toml");
    std::optional<Werte> lade(std::string* fehler) const {
        return ladeWerteAusText(spieler, waffen, gegner, attachments, fehler);
    }
};

} // namespace

TEST_CASE("Werte: die Werte-Dateien des Projekts sind gueltig") {
    std::string fehler;
    const auto werte = ladeWerte(werteOrdner(), &fehler);
    REQUIRE_MESSAGE(werte.has_value(), fehler);
    CHECK(werte->spieler.laufTempo > 0.0f);
    CHECK(werte->spieler.sprintTempo > werte->spieler.laufTempo);
    CHECK(werte->spieler.duckTempo < werte->spieler.laufTempo);
    CHECK(werte->sturmgewehr.magazin > 0);
    CHECK(werte->sturmgewehr.rueckstossMuster.size() >= 4);
    CHECK(werte->soldat.gesundheit > 0.0f);
    CHECK(werte->pruefsumme != 0);
}

TEST_CASE("Werte: der Waffenname kommt aus der Werte-Datei") {
    CHECK_FALSE(ladeTestWerte()->sturmgewehr.name.empty());
    // Wird der Name in der Datei geaendert, aendert er sich im Spiel.
    Dateien d;
    d.waffen = setze(d.waffen, "name", "\"Testgewehr\"");
    std::string fehler;
    const auto geaendert = d.lade(&fehler);
    REQUIRE_MESSAGE(geaendert.has_value(), fehler);
    CHECK(geaendert->sturmgewehr.name == "Testgewehr");
}

TEST_CASE("Werte: ein geaenderter Wert kommt im Spiel an") {
    Dateien d;
    d.waffen = setze(d.waffen, "magazin", "45");
    d.spieler = setze(d.spieler, "lauf_tempo", "6.5");
    d.gegner = setze(d.gegner, "anzahl", "9");
    std::string fehler;
    const auto werte = d.lade(&fehler);
    REQUIRE_MESSAGE(werte.has_value(), fehler);
    CHECK(werte->sturmgewehr.magazin == 45);
    CHECK(werte->spieler.laufTempo == doctest::Approx(6.5f));
    CHECK(werte->soldat.anzahl == 9);
}

TEST_CASE("Werte: Tippfehler in einem Namen wird gemeldet") {
    Dateien d;
    d.waffen = benenneUm(d.waffen, "schaden", "schadn");
    std::string fehler;
    CHECK_FALSE(d.lade(&fehler).has_value());
    CHECK(fehler.find("\"schadn\"") != std::string::npos);  // der falsche Name wird genannt
    CHECK(fehler.find("\"schaden\"") != std::string::npos); // und der fehlende richtige
    CHECK(fehler.find("weapons.toml") != std::string::npos);
}

TEST_CASE("Werte: unsinnige Zahlen werden abgelehnt") {
    std::string fehler;
    {
        Dateien d;
        d.waffen = setze(d.waffen, "feuerrate", "-5");
        CHECK_FALSE(d.lade(&fehler).has_value());
        CHECK(fehler.find("feuerrate") != std::string::npos);
    }
    {
        Dateien d; // geduckt groesser als stehend
        d.spieler = setze(d.spieler, "hoehe_geduckt", "1.95");
        d.spieler = setze(d.spieler, "hoehe_stehend", "1.80");
        CHECK_FALSE(d.lade(&fehler).has_value());
        CHECK(fehler.find("hoehe_geduckt") != std::string::npos);
    }
    {
        Dateien d; // Text statt Zahl
        d.gegner = setze(d.gegner, "gesundheit", "\"viel\"");
        CHECK_FALSE(d.lade(&fehler).has_value());
        CHECK(fehler.find("gesundheit") != std::string::npos);
    }
}

TEST_CASE("Werte: kaputte Datei nennt die Zeile") {
    Dateien d;
    d.gegner = "[soldat]\ngesundheit = 100\nlauf_tempo = = 2\n";
    std::string fehler;
    CHECK_FALSE(d.lade(&fehler).has_value());
    CHECK(fehler.find("enemies.toml") != std::string::npos);
    CHECK(fehler.find("Zeile 3") != std::string::npos);
}

TEST_CASE("Werte: fehlerhaftes Rueckstoss-Muster wird abgelehnt") {
    Dateien d;
    d.waffen = setze(d.waffen, "rueckstoss_muster", "[ [0.1],");
    std::string fehler;
    CHECK_FALSE(d.lade(&fehler).has_value());
    CHECK(fehler.find("rueckstoss_muster") != std::string::npos);
}

TEST_CASE("Werte: fehlende Datei wird gemeldet") {
    std::string fehler;
    CHECK_FALSE(ladeWerte("gibt/es/nicht", &fehler).has_value());
    CHECK(fehler.find("player.toml") != std::string::npos);
}

TEST_CASE("Werte: die Pruefsumme aendert sich mit den Werten, nicht mit den Zeilenenden") {
    Dateien d;
    std::string fehler;
    const auto a = d.lade(&fehler);
    REQUIRE_MESSAGE(a.has_value(), fehler);

    Dateien windows = d; // Windows-Zeilenenden
    std::string mitCr;
    for (char c : windows.waffen) {
        if (c == '\r') continue;
        if (c == '\n') mitCr += '\r';
        mitCr += c;
    }
    windows.waffen = mitCr;
    const auto b = windows.lade(&fehler);
    REQUIRE_MESSAGE(b.has_value(), fehler);
    CHECK(a->pruefsumme == b->pruefsumme);

    Dateien anders = d;
    anders.waffen = setze(anders.waffen, "nachladezeit", "9.75");
    const auto c = anders.lade(&fehler);
    REQUIRE_MESSAGE(c.has_value(), fehler);
    CHECK(a->pruefsumme != c->pruefsumme);
}

TEST_CASE("Werte: der Waechter bemerkt eine geaenderte Datei") {
    namespace fs = std::filesystem;
    const fs::path ordner = fs::temp_directory_path() / "milly_test_werte";
    fs::create_directories(ordner);
    for (const char* name : {"player.toml", "weapons.toml", "enemies.toml", "attachments.toml", "waves.toml"}) {
        std::ofstream(ordner / name, std::ios::binary) << liesDatei(name);
    }

    WerteWaechter waechter(ordner.string());
    CHECK_FALSE(waechter.geaendert()); // nichts passiert

    // Datei neu schreiben, mit sicher anderem Zeitstempel.
    std::ofstream(ordner / "weapons.toml", std::ios::binary) << setze(liesDatei("weapons.toml"), "magazin", "31");
    fs::last_write_time(ordner / "weapons.toml", fs::last_write_time(ordner / "weapons.toml") + std::chrono::seconds(5));
    CHECK(waechter.geaendert());
    CHECK_FALSE(waechter.geaendert()); // nur einmal melden

    std::string fehler;
    const auto werte = ladeWerte(ordner.string(), &fehler);
    REQUIRE_MESSAGE(werte.has_value(), fehler);
    CHECK(werte->sturmgewehr.magazin == 31);
    fs::remove_all(ordner);
}
