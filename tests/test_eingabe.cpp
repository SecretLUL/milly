#include <doctest/doctest.h>

#include "kern/eingabe.h"

#include <cstdio>
#include <filesystem>
#include <string>

using namespace milly;

TEST_CASE("Aufnahme: Text hin und zurueck ergibt exakt dieselbe Aufnahme") {
    Aufnahme a;
    a.szene = "probe";
    a.saat = 123456789012345ull;
    a.takte.push_back({TASTE_VOR | TASTE_SPRINTEN, 0.1f, -0.2f});
    a.takte.push_back({0u, 3.14159274f, 1.0e-7f});
    a.takte.push_back({TASTE_TESTTON, -123.456789f, 0.333333343f});

    std::string fehler;
    const auto b = ausText(alsText(a), &fehler);
    REQUIRE_MESSAGE(b.has_value(), fehler);
    CHECK(*b == a); // bitgenau, auch die Kommazahlen
}

TEST_CASE("Aufnahme: 2000 erzeugte Takte ueberstehen Speichern und Laden bitgenau") {
    const Aufnahme a = erzeugeTestAufnahme(42, 2000);
    REQUIRE(a.takte.size() == 2000);

    const std::filesystem::path datei =
        std::filesystem::temp_directory_path() / "milly_test_aufnahme.txt";
    REQUIRE(speichere(a, datei.string()));
    std::string fehler;
    const auto b = lade(datei.string(), &fehler);
    std::filesystem::remove(datei);
    REQUIRE_MESSAGE(b.has_value(), fehler);
    CHECK(*b == a);
}

TEST_CASE("Aufnahme: gleiche Saat ergibt dieselbe Test-Aufnahme, andere Saat eine andere") {
    CHECK(erzeugeTestAufnahme(7, 600) == erzeugeTestAufnahme(7, 600));
    CHECK_FALSE(erzeugeTestAufnahme(7, 600) == erzeugeTestAufnahme(8, 600));
}

TEST_CASE("Aufnahme: die Test-Aufnahme bewegt sich wirklich") {
    const Aufnahme a = erzeugeTestAufnahme(1, 600);
    bool laeuft = false, dreht = false, ton = false;
    for (const Eingabe& e : a.takte) {
        if (e.tasten & (TASTE_VOR | TASTE_ZURUECK | TASTE_LINKS | TASTE_RECHTS)) laeuft = true;
        if (e.gier != 0.0f) dreht = true;
        if (e.tasten & TASTE_TESTTON) ton = true;
    }
    CHECK(laeuft);
    CHECK(dreht);
    CHECK(ton);
}

TEST_CASE("Aufnahme: der Bot schaut immer nach unten, damit der Boden im Bild ist") {
    // Sonst zeigt ein Test-Screenshot womoeglich nur Himmel und beweist nichts.
    for (std::uint64_t saat : {1ull, 2026ull, 99ull}) {
        const Aufnahme a = erzeugeTestAufnahme(saat, 3000);
        for (const Eingabe& e : a.takte) {
            CHECK(e.neigung <= -0.08f);
            CHECK(e.neigung >= -0.45f);
        }
    }
}

TEST_CASE("Aufnahme: pro Takt kommt genau die aufgenommene Eingabe zurueck") {
    const Aufnahme a = erzeugeTestAufnahme(3, 100);
    for (std::size_t t = 0; t < a.takte.size(); ++t) CHECK(a.fuerTakt(t) == a.takte[t]);
}

TEST_CASE("Aufnahme: nach dem Ende keine Tasten mehr, der Blick bleibt stehen") {
    Aufnahme a;
    a.takte.push_back({TASTE_VOR, 1.0f, 0.5f});
    a.takte.push_back({TASTE_FEUERN, 2.0f, 0.25f});
    const Eingabe e = a.fuerTakt(99);
    CHECK(e.tasten == 0u);
    CHECK(e.gier == 2.0f);
    CHECK(e.neigung == 0.25f);

    const Aufnahme leer;
    CHECK(leer.fuerTakt(0) == Eingabe{});
}

TEST_CASE("Aufnahme: kaputte Dateien werden mit verstaendlichem Fehler abgelehnt") {
    std::string fehler;
    CHECK_FALSE(ausText("irgendein Text", &fehler).has_value());
    CHECK_FALSE(fehler.empty());

    // Abgeschnitten: 3 Takte angekuendigt, nur 1 vorhanden.
    fehler.clear();
    const std::string abgeschnitten =
        "MILLY-AUFNAHME 1\nszene probe\nsaat 1\ntakte_pro_sekunde 60\ntakte 3\n1 0 0\n";
    CHECK_FALSE(ausText(abgeschnitten, &fehler).has_value());
    CHECK(fehler.find("abgeschnitten") != std::string::npos);

    // Falsche Version.
    CHECK_FALSE(ausText("MILLY-AUFNAHME 99\n", &fehler).has_value());

    // Datei gibt es nicht.
    CHECK_FALSE(lade("gibt/es/nicht.txt", &fehler).has_value());
}
